/* SPDX-License-Identifier: MIT */
/* The rule lists' parsers, bounds, compiled files and manifest (9.11). */
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "pnv-lists.h"
#include "pnv-names.h"

static void domains_fail(const char *text, gboolean direct, const char *why)
{
    g_autoptr(PnvRuleList) l = pnv_rule_list_new();
    g_autoptr(GError) error = NULL;

    g_assert_false(pnv_lists_parse_domains(text, strlen(text), direct, l, &error));
    if (!strstr(error->message, why))
        g_error("%s: %s, want %s", text, error->message, why);
}

static void test_domains(void)
{
    const char *text = "# comment\n\ndomain:b.example\nfull:a.example\nregexp:.*\nkeyword:x\ndomain:b.example\n"
                       "domain:кремль.рф\ndomain:pages.dev\n";
    g_autoptr(PnvRuleList) l = pnv_rule_list_new();
    g_autoptr(GError) error = NULL;

    g_assert_true(pnv_lists_parse_domains(text, strlen(text), FALSE, l, &error));
    g_assert_no_error(error);
    g_assert_cmpuint(l->domains->len, ==, 4);
    g_assert_cmpstr(l->domains->pdata[0], ==, "a.example");
    g_assert_cmpstr(l->domains->pdata[3], ==, "xn--e1ajeds9e.xn--p1ai");
    g_assert_cmpuint(l->skipped, ==, 2);
    g_assert_cmpuint(l->idn, ==, 1);
    /* A public suffix only in a list that sends traffic past the tunnel. */
    domains_fail("domain:pages.dev\n", TRUE, "public suffix");
    domains_fail("full:a.example\n", TRUE, "exact name");
    domains_fail("domain:com\n", FALSE, "two labels");
    domains_fail("domain:a..example\n", FALSE, "two labels");
    domains_fail("domain:-a.example\n", FALSE, "two labels");
    domains_fail("domain:A.example\n", FALSE, "two labels");
    domains_fail("domain:a.example @ads\n", FALSE, "more than a name");
    domains_fail("ip:1.2.3.4\n", FALSE, "not a domain entry");
    domains_fail("domain:a.example\001\n", FALSE, "two labels");
    {
        g_autofree char *long_line = g_strnfill(400, 'a');
        domains_fail(long_line, FALSE, "longer than");
    }
}

/* The writers' geoip round trip, and malformed files. */
static void test_geoip_and_cidr_file(void)
{
    g_autofree char *dir = g_dir_make_tmp("pnv-lists-XXXXXX", NULL);
    g_autoptr(PnvRuleList) l = pnv_rule_list_new(), back = pnv_rule_list_new();
    g_autoptr(GArray) v4 = g_array_new(FALSE, FALSE, sizeof(PnvCidr4)), v6 = g_array_new(FALSE, FALSE, sizeof(PnvCidr6));
    g_autoptr(GError) error = NULL;
    g_autofree char *ip_path = g_build_filename(dir, "x-ip.dat", NULL), *cidr_path = g_build_filename(dir, "x.cidr", NULL);
    g_autofree char *ip = NULL, *cidr = NULL;
    gsize ip_len, cidr_len;
    PnvCidr4 a = {0x05000000, 16};
    PnvCidr6 b = {{0x2a, 0x02}, 32};
    const guint8 bad[] = {0x0a, 0x05, 0x0a, 0x02, 'R', 'U', 0x12};

    g_array_append_val(l->v4, a);
    g_array_append_val(l->v6, b);
    g_ptr_array_add(l->domains, g_strdup("a.example"));
    g_assert_true(pnv_lists_write(l, dir, "x", &error));
    g_assert_true(g_file_get_contents(ip_path, &ip, &ip_len, NULL));
    g_assert_true(pnv_lists_parse_geoip((const guint8 *)ip, ip_len, "pnv", back, &error));
    g_assert_no_error(error);
    g_assert_cmpuint(back->v4->len, ==, 1);
    g_assert_cmpuint(g_array_index(back->v4, PnvCidr4, 0).address, ==, 0x05000000);
    g_assert_cmpuint(back->v6->len, ==, 1);
    g_assert_false(pnv_lists_parse_geoip((const guint8 *)ip, ip_len, "RU", back, NULL));
    g_assert_false(pnv_lists_parse_geoip(bad, sizeof bad, "RU", back, NULL));
    g_assert_true(g_file_get_contents(cidr_path, &cidr, &cidr_len, NULL));
    g_assert_cmpstr(cidr, ==, "pnv-cidr 1\n5.0.0.0/16\n2a02::/32\n");
    g_assert_true(pnv_lists_parse_cidr_file(cidr, cidr_len, 10, v4, v6, &error));
    g_assert_cmpuint(v4->len, ==, 1);
    g_assert_cmpuint(v6->len, ==, 1);
    g_assert_false(pnv_lists_parse_cidr_file(cidr, cidr_len, 1, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 1\n5.0.0.1/16\n", 22, 10, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 1\n0.0.0.0/0\n", 21, 10, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 1\n::/0\n", 16, 10, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 1\n2a02:6b8::1/32\n", 26, 10, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 2\n", 11, 10, v4, v6, NULL));
    g_assert_false(pnv_lists_parse_cidr_file("pnv-cidr 1\n5.0.0.0/16", 21, 10, v4, v6, NULL));
    {
        const char *names[] = {"x.1.json", "x-site.dat", "x-ip.dat", "x.cidr"};
        for (gsize i = 0; i < G_N_ELEMENTS(names); i++) {
            g_autofree char *p = g_build_filename(dir, names[i], NULL);
            g_unlink(p);
        }
    }
    g_rmdir(dir);
}

static void test_sha256_and_release(void)
{
    const char *sum = "D677A03E1605B250B5158CD147FF9DCAE08AB3C2713FCC2FDE8FAC8CF35B4921  geoip.dat\n";
    const char *release = "{\"published_at\": \"2026-12-02T06:42:51Z\", \"assets\": [{\"name\": \"geoip.dat\", "
                          "\"digest\": \"sha256:d677a03e1605b250b5158cd147ff9dcae08ab3c2713fcc2fde8fac8cf35b4921\"}, "
                          "{\"name\": \"x\"}]}";
    char out[65];
    gint64 published;

    g_assert_true(pnv_lists_parse_sha256sum(sum, strlen(sum), out, NULL));
    g_assert_cmpstr(out, ==, "d677a03e1605b250b5158cd147ff9dcae08ab3c2713fcc2fde8fac8cf35b4921");
    g_assert_false(pnv_lists_parse_sha256sum("d677", 4, out, NULL));
    g_assert_false(pnv_lists_parse_sha256sum(sum + 1, strlen(sum) - 1, out, NULL));
    g_assert_true(pnv_lists_parse_release(release, strlen(release), "geoip.dat", &published, out, NULL));
    g_assert_cmpint(published, ==, 1796193771);
    g_assert_false(pnv_lists_parse_release(release, strlen(release), "x", &published, out, NULL));
    g_assert_false(pnv_lists_parse_release(release, strlen(release), "none", &published, out, NULL));
    g_assert_false(pnv_lists_parse_release("[]", 2, NULL, &published, out, NULL));
}

static PnvListCaps caps(void)
{
    return (PnvListCaps){.domains_max = 10, .v4_min = 1, .v4_max = 10, .v6_max = 10, .cover4_min = 0,
                         .cover4_max = 0.001, .prefix4_min = 8, .prefix6_min = 19, .change_max = 1.5,
                         .age_max_days = 30};
}

static gboolean check_one(PnvCidr4 c, const guint previous[3], GError **error)
{
    g_autoptr(PnvRuleList) l = pnv_rule_list_new();
    PnvListCaps k = caps();

    g_array_append_val(l->v4, c);
    return pnv_lists_check(l, &k, previous, error);
}

static void test_check(void)
{
    g_autoptr(PnvRuleList) nested = pnv_rule_list_new();
    PnvCidr4 inner = {0x05010000, 16}, outer = {0x05000000, 8};
    PnvListCaps k = caps();
    const guint previous[3] = {0, 1, 0}, many[3] = {0, 4, 0};

    g_assert_true(check_one((PnvCidr4){0x05000000, 16}, previous, NULL));
    g_assert_false(check_one((PnvCidr4){0x00000000, 0}, NULL, NULL));
    g_assert_false(check_one((PnvCidr4){0x0a000000, 8}, NULL, NULL));
    g_assert_false(check_one((PnvCidr4){0x0a010000, 16}, NULL, NULL));
    g_assert_false(check_one((PnvCidr4){0xc6120000, 16}, NULL, NULL));
    g_assert_false(check_one((PnvCidr4){0x05000000, 9}, NULL, NULL)); /* 0.2 % of the space, above 0.1 % */
    g_assert_false(check_one((PnvCidr4){0x05000000, 16}, many, NULL)); /* a quarter of the last good count */
    /* A prefix held by another is dropped before counting. */
    g_array_append_val(nested->v4, inner);
    g_array_append_val(nested->v4, outer);
    k.cover4_max = 1;
    g_assert_true(pnv_lists_check(nested, &k, NULL, NULL));
    g_assert_cmpuint(nested->v4->len, ==, 1);
}

static void test_manifest(void)
{
    g_autofree char *dir = g_dir_make_tmp("pnv-lists-XXXXXX", NULL);
    g_autofree char *file = g_build_filename(dir, "ru.cidr", NULL), *other = g_build_filename(dir, "other.cidr", NULL);
    g_autoptr(PnvManifest) m = pnv_manifest_new(), back = NULL;
    g_autoptr(GError) error = NULL;
    g_autofree char *text = NULL;
    const guint counts[3] = {0, 1, 0};

    g_assert_true(g_file_set_contents(file, "pnv-cidr 1\n5.0.0.0/16\n", -1, NULL));
    g_assert_true(g_file_set_contents(other, "x", -1, NULL));
    g_assert_true(pnv_manifest_add_list(m, dir, "ru", 1796193771, counts, &error));
    text = pnv_manifest_to_string(m);
    back = pnv_manifest_parse(text, strlen(text), &error);
    g_assert_no_error(error);
    g_assert_cmpuint(g_hash_table_size(pnv_manifest_find(back, "ru")->files), ==, 1);
    g_assert_true(pnv_manifest_verify_file(back, dir, "ru", "ru.cidr", &error));
    g_assert_true(g_file_set_contents(file, "pnv-cidr 1\n6.0.0.0/16\n", -1, NULL));
    g_assert_false(pnv_manifest_verify_file(back, dir, "ru", "ru.cidr", NULL));
    g_assert_false(pnv_manifest_verify_file(back, dir, "ru", "other.cidr", NULL));
    /* A symlink is not followed. */
    g_unlink(file);
    g_assert_true(symlink(other, file) == 0);
    g_assert_false(pnv_manifest_verify_file(back, dir, "ru", "ru.cidr", NULL));
    g_assert_null(pnv_manifest_parse("{\"version\": 2, \"lists\": {}}", 28, NULL));
    g_assert_null(pnv_manifest_parse("{\"version\": 1, \"lists\": {\"../x\": {}}}", 37, NULL));
    g_unlink(file);
    g_unlink(other);
    g_rmdir(dir);
}

/* The compiled names (10.16): the name and its parents of two labels or more, nothing else; malformed files refused. */
static void test_names(void)
{
    g_autoptr(GPtrArray) names = g_ptr_array_new();
    g_autoptr(GBytes) file = NULL;
    g_autofree guint8 *copy = NULL;
    const guint64 *hashes;
    guint64 count, first;
    gconstpointer data;
    gsize size;

    g_ptr_array_add(names, "blocked-svc.stand.test");
    g_ptr_array_add(names, "xn--80adxhks.xn--p1ai");
    g_ptr_array_add(names, "blocked-svc.stand.test");
    file = pnv_names_compile(names);
    data = g_bytes_get_data(file, &size);
    copy = g_memdup2(data, size);
    g_assert_cmpuint(size, ==, PNV_NAMES_HEADER + 2 * 8);
    g_assert_true(pnv_names_check(copy, size, &hashes, &count));
    g_assert_cmpuint(count, ==, 2);
    g_assert_true(pnv_names_match(hashes, count, "blocked-svc.stand.test", 22));
    g_assert_true(pnv_names_match(hashes, count, "cdn.blocked-svc.stand.test", 26));
    g_assert_true(pnv_names_match(hashes, count, "a.b.xn--80adxhks.xn--p1ai", 25));
    g_assert_false(pnv_names_match(hashes, count, "stand.test", 10));
    g_assert_false(pnv_names_match(hashes, count, "notblocked-svc.stand.test", 25));
    g_assert_false(pnv_names_match(hashes, count, "test", 4));
    g_assert_cmpuint(pnv_names_hash("", 0), ==, 0xcbf29ce484222325ull);

    g_assert_false(pnv_names_check(copy, size - 1, &hashes, &count));
    memcpy(&first, copy + PNV_NAMES_HEADER, 8);
    memcpy(copy + PNV_NAMES_HEADER, copy + PNV_NAMES_HEADER + 8, 8);
    g_assert_false(pnv_names_check(copy, size, &hashes, &count));
    memcpy(copy + PNV_NAMES_HEADER, &first, 8);
    copy[8] = 2;
    g_assert_false(pnv_names_check(copy, size, &hashes, &count));
    copy[8] = 1;
    copy[0] = 'X';
    g_assert_false(pnv_names_check(copy, size, &hashes, &count));
}

/* Telegram's networks (12.13b): its cidr.txt as published passes the package's own bounds; a broad prefix does not. */
static void test_telegram(void)
{
    static const char good[] = "pnv-cidr 1\n91.108.56.0/22\n91.108.4.0/22\n91.108.8.0/22\n91.108.16.0/22\n"
                               "91.108.12.0/22\n149.154.160.0/20\n91.105.192.0/23\n91.108.20.0/22\n185.76.151.0/24\n"
                               "2001:b28:f23d::/48\n2001:b28:f23f::/48\n2001:67c:4e8::/48\n2001:b28:f23c::/48\n"
                               "2a0a:f280::/32\n";
    g_autoptr(PnvRuleList) l = pnv_rule_list_new(), broad = pnv_rule_list_new();
    PnvListCaps caps = {0};
    g_autoptr(GError) error = NULL;

    g_assert_nonnull(pnv_lists_source("telegram")->url);
    g_assert_true(pnv_lists_load_caps(PNV_SOURCE_DIR "/common/data/lists.conf", "telegram", &caps, &error));
    g_assert_true(pnv_lists_parse_cidr_file(good, strlen(good), 4096, l->v4, l->v6, &error));
    g_assert_true(pnv_lists_check(l, &caps, NULL, &error));
    g_assert_cmpuint(l->v4->len, ==, 9);
    g_assert_cmpuint(l->v6->len, ==, 5);
    g_assert_true(pnv_lists_parse_cidr_file("pnv-cidr 1\n91.0.0.0/8\n91.108.4.0/22\n149.154.160.0/20\n", 53, 4096,
                                            broad->v4, broad->v6, &error));
    g_assert_false(pnv_lists_check(broad, &caps, NULL, NULL));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/lists/domains", test_domains);
    g_test_add_func("/lists/geoip-and-cidr-file", test_geoip_and_cidr_file);
    g_test_add_func("/lists/sha256-and-release", test_sha256_and_release);
    g_test_add_func("/lists/check", test_check);
    g_test_add_func("/lists/manifest", test_manifest);
    g_test_add_func("/lists/names", test_names);
    g_test_add_func("/lists/telegram", test_telegram);
    return g_test_run();
}
