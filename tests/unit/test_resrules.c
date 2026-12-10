/* SPDX-License-Identifier: MIT */
/* Root's rules for the session resolver's records (10.15): the record's form, the names under a listed one, the
 * ranges never added, direct only for a direct name and never at an address the tunnel holds, proxied freely. */
#include <arpa/inet.h>
#include <string.h>

#include "pnv-apps.h"
#include "pnv-resrules.h"

static PnvResRecord record(const char *name, const char *const *addresses)
{
    PnvResRecord r = {.version = PNV_RESLINK_VERSION, .name_length = strlen(name)};

    memcpy(r.name, name, r.name_length);
    for (; *addresses; addresses++, r.count++) {
        PnvResAddress *a = &r.addresses[r.count];
        a->family = strchr(*addresses, ':') ? AF_INET6 : AF_INET;
        a->ttl = 300;
        inet_pton(a->family, *addresses, a->address);
    }
    return r;
}

static void test_parse(void)
{
    PnvResRecord r = record("www.bank.example", (const char *const[]){"192.0.2.7", "2001:db8::7", NULL}), out;
    PnvResRecord bad;

    g_assert_true(pnv_reslink_parse(&r, sizeof r, &out));
    g_assert_cmpuint(out.count, ==, 2);
    g_assert_false(pnv_reslink_parse(&r, sizeof r - 1, &out));
    bad = r;
    bad.version = 2;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.count = 0;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.count = PNV_RESLINK_MAX_ADDRESSES + 1;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.name[3] = 'W';
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.name_length = 0;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.addresses[1].family = 99;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.addresses[0].ttl = 30;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.flags = PNV_RESLINK_BLOCKED;
    g_assert_true(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad.flags = 2;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
    bad = r;
    bad.reserved[1] = 1;
    g_assert_false(pnv_reslink_parse(&bad, sizeof bad, &out));
}

static void test_under(void)
{
    g_autoptr(GPtrArray) listed = g_ptr_array_new();

    g_ptr_array_add(listed, "bank.example");
    g_assert_true(pnv_res_name_under("bank.example", 12, listed));
    g_assert_true(pnv_res_name_under("www.bank.example", 16, listed));
    g_assert_false(pnv_res_name_under("evilbank.example", 16, listed));
    g_assert_false(pnv_res_name_under("example", 7, listed));
    g_assert_false(pnv_res_name_under("bank.example.evil", 17, listed));
}

static void test_decide(void)
{
    g_autoptr(PnvResRules) rules = pnv_res_rules_new();
    PnvCidr4 held = {0xcb007100, 24}; /* 203.0.113.0/24 through the tunnel by the list */
    PnvResRecord direct = record("www.bank.example", (const char *const[]){"192.0.2.7", "203.0.113.5", "10.0.0.1",
                                                                          "198.18.0.9", "::ffff:5.255.255.77",
                                                                          "64:ff9b::5ffff4d", "2002:5ff:ff4d::1",
                                                                          "198.51.100.1", "2001:db8::7", NULL});
    PnvResRecord blocked = record("cdn.blocked.example", (const char *const[]){"192.0.2.8", "100.64.1.1", NULL});
    PnvResRecord other = record("ya.ru", (const char *const[]){"192.0.2.8", "5.255.255.77", NULL});
    PnvResRecord again = record("bank.example", (const char *const[]){"192.0.2.8", NULL});
    const gint64 now = 1000 * G_USEC_PER_SEC;

    g_ptr_array_add(rules->direct_names, g_strdup("bank.example"));
    g_ptr_array_add(rules->proxied_names, g_strdup("blocked.example"));
    g_array_append_val(rules->proxied4, held);
    g_assert_true(pnv_res_rules_never(rules, "198.51.100.1"));
    g_assert_false(pnv_res_rules_never(rules, "server.example"));

    g_assert_cmpint(pnv_res_decide(rules, &direct, 0, now), ==, PNV_RES_DIRECT);
    g_assert_cmpint(pnv_res_decide(rules, &direct, 1, now), ==, PNV_RES_HELD);
    for (guint i = 2; i < 8; i++)
        g_assert_cmpint(pnv_res_decide(rules, &direct, i, now), ==, PNV_RES_NEVER);
    g_assert_cmpint(pnv_res_decide(rules, &direct, 8, now), ==, PNV_RES_DIRECT);

    /* Proxied freely, and remembered: a direct name at that address stays in the tunnel until it expires. */
    g_assert_cmpint(pnv_res_decide(rules, &blocked, 0, now), ==, PNV_RES_PROXIED);
    g_assert_cmpint(pnv_res_decide(rules, &blocked, 1, now), ==, PNV_RES_NEVER);
    g_assert_cmpint(pnv_res_decide(rules, &again, 0, now), ==, PNV_RES_HELD);
    g_assert_cmpint(pnv_res_decide(rules, &again, 0, now + 361 * G_USEC_PER_SEC), ==, PNV_RES_DIRECT);

    /* A name nobody listed: the IP lists decide, whatever its suffix. */
    g_assert_cmpint(pnv_res_decide(rules, &other, 0, now), ==, PNV_RES_LISTS);
    g_assert_cmpint(pnv_res_decide(rules, &other, 1, now), ==, PNV_RES_LISTS);
    /* The resolver's word that the name is in the blocked list: proxied, never direct. */
    other.flags = PNV_RESLINK_BLOCKED;
    g_assert_cmpint(pnv_res_decide(rules, &other, 1, now), ==, PNV_RES_PROXIED);
    direct.flags = PNV_RESLINK_BLOCKED;
    g_assert_cmpint(pnv_res_decide(rules, &direct, 0, now), ==, PNV_RES_PROXIED);
}

/* A browser's own resolver (10.27): the known DoH names go through the tunnel, whatever the user listed. */
static void test_doh(void)
{
    g_autoptr(PnvResRules) rules = pnv_res_rules_new();
    PnvResRecord doh = record("cloudflare-dns.com", (const char *const[]){"192.0.2.9", NULL});
    g_autoptr(GArray) doh4 = NULL, doh6 = NULL;

    g_ptr_array_add(rules->direct_names, g_strdup("cloudflare-dns.com"));
    g_assert_cmpint(pnv_res_decide(rules, &doh, 0, 0), ==, PNV_RES_PROXIED);
    pnv_doh_prefixes(&doh4, &doh6);
    g_assert_nonnull(doh4);
    g_assert_nonnull(doh6);
    g_assert_cmpuint(doh4->len + doh6->len, ==, g_strv_length((char **)pnv_doh_ips));
    g_assert_cmpuint(g_array_index(doh4, PnvCidr4, 0).address, ==, 0x01010101);
}

/* The application matcher (10.19): KIO's and autostart's services, scopes, byte for byte; never a lookalike. */
static void test_apps(void)
{
    g_autofree char *esr = pnv_app_escape("firefox-esr"), *dolphin = pnv_app_escape("org.kde.dolphin");
    const struct {
        const char *unit, *escaped;
        gboolean match;
    } cases[] = {
        {"app-firefox\\x2desr@3f2a9c.service", esr, TRUE},
        {"app-firefox\\x2desr@autostart.service", esr, TRUE},
        {"app-firefox\\x2desr-4711.scope", esr, TRUE},
        {"app-org.kde.dolphin@0b1.service", dolphin, TRUE},
        {"app-firefox-esr@3f2a9c.service", esr, FALSE},
        {"app-firefox\\x2desr\\x2dnightly@1.service", esr, FALSE},
        {"app-firefox\\x2desr@.service", esr, FALSE},
        {"app-firefox\\x2desr-47a1.scope", esr, FALSE},
        {"app-firefox\\x2desr-.scope", esr, FALSE},
        {"app-flatpak-org.kde.dolphin-4711.scope", dolphin, FALSE},
        {"app-org.kde.dolphin@1.slice", dolphin, FALSE},
        {"app-org.kde.dolphin", dolphin, FALSE},
    };

    g_assert_cmpstr(esr, ==, "firefox\\x2desr");
    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
        g_assert_true(pnv_app_unit_matches(cases[i].unit, strlen(cases[i].unit), cases[i].escaped) == cases[i].match);
    /* Aliases (11.11): Chromium's own scope; none for others. A shared name only forces (0.5.1, 12.11). */
    {
        const char *const *a = pnv_app_aliases("chromium", FALSE, PNV_SCHEMA_VERSION);
        g_autofree char *alias = pnv_app_escape(a[0]);
        g_assert_cmpstr(a[0], ==, "org.chromium.Chromium");
        g_assert_null(a[1]);
        g_assert_true(pnv_app_unit_matches("app-org.chromium.Chromium-495498.scope", 38, alias));
        g_assert_null(pnv_app_aliases("firefox-esr", FALSE, PNV_SCHEMA_VERSION)[0]);
        g_assert_null(pnv_app_aliases("chromium", TRUE, PNV_SCHEMA_VERSION)[0]);
        g_assert_null(pnv_app_aliases("opera", TRUE, PNV_SCHEMA_VERSION)[0]);
        g_assert_cmpstr(pnv_app_aliases("opera", FALSE, 6)[0], ==, "org.chromium.Chromium");
        g_assert_null(pnv_app_aliases("opera", FALSE, 5)[0]);
        g_assert_cmpstr(pnv_app_aliases("google-chrome", TRUE, 6)[0], ==, "com.google.Chrome");
        g_assert_cmpstr(pnv_app_aliases("signal-desktop", FALSE, 6)[0], ==, "signal");
        g_assert_null(pnv_app_aliases("signal-desktop", TRUE, 6)[0]);
        g_assert_true(pnv_app_shared("org.chromium.Chromium"));
        g_assert_true(pnv_app_shared("signal"));
        g_assert_false(pnv_app_shared("com.google.Chrome"));
    }
    /* No direct expansion takes a shared name; one unit, one way (12.11). */
    {
        static const char *const ids[] = {"chromium", "opera", "signal-desktop", "google-chrome", "vivaldi-stable",
                                          "brave-browser", "microsoft-edge", "org.chromium.Chromium", NULL};
        for (const char *const *a = ids; *a; a++) {
            for (const char *const *x = pnv_app_aliases(*a, TRUE, PNV_SCHEMA_VERSION); *x; x++)
                g_assert_false(pnv_app_shared(*x));
            for (const char *const *b = ids; *b; b++)
                g_assert_true(pnv_app_same(*a, *b, PNV_SCHEMA_VERSION) ==
                              (g_str_equal(*a, *b) || (g_str_equal(*b, "org.chromium.Chromium") &&
                                                       (g_str_equal(*a, "chromium") || g_str_equal(*a, "opera")))));
        }
        g_assert_false(pnv_app_same("opera", "org.chromium.Chromium", 5));
        g_assert_true(pnv_app_same("chromium", "org.chromium.Chromium", 5));
        g_assert_true(pnv_app_same("com.google.Chrome", "google-chrome", 6));
    }
    /* Telegram is started through the session bus: not followed (12.6). */
    g_assert_false(pnv_app_followed("org.telegram.desktop"));
    g_assert_false(pnv_app_followed("org.telegram.desktop._3e485da34fc040f9218e3891ecde1e6c"));
    g_assert_true(pnv_app_followed("org.telegram.desktopx"));
    g_assert_true(pnv_app_followed("signal-desktop"));
}

/* Flatpak's scopes (12.12): the exact id, a dash, digits only. */
static void test_flatpak(void)
{
    static const struct {
        const char *unit, *id;
        gboolean match;
    } cases[] = {
        {"app-flatpak-org.chromium.Chromium-3580293683.scope", "org.chromium.Chromium", TRUE},
        {"app-flatpak-org.x.Tool-007.scope", "org.x.Tool", TRUE},
        {"app-flatpak-org.x.Tool-3-77.scope", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Tool-3-77.scope", "org.x.Tool-3", TRUE},
        {"app-flatpak-org.x.Tool-.scope", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Tool.scope", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Toolbox-12.scope", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Tool-12.service", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Tool@12.service", "org.x.Tool", FALSE},
        {"app-org.x.Tool-12.scope", "org.x.Tool", FALSE},
        {"app-flatpak-org.x.Tool-12a.scope", "org.x.Tool", FALSE},
    };

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
        g_assert_true(pnv_flatpak_unit_matches(cases[i].unit, strlen(cases[i].unit), cases[i].id) == cases[i].match);
    g_assert_false(pnv_app_followed("flatpak:org.telegram.desktop"));
    g_assert_true(pnv_app_followed("flatpak:im.riot.Riot"));
}

/* A scope's pid (12.11): app-<name>-<pid>.scope, not Flatpak's random instance. */
static void test_scope_pid(void)
{
    static const struct {
        const char *name;
        pid_t pid; /* 0: none */
    } cases[] = {
        {"app-org.chromium.Chromium-495498.scope", 495498},
        {"app-signal-1.scope", 1},
        {"app-element\\x2ddesktop-256109.scope", 256109},
        {"app-x-2147483647.scope", 2147483647},
        {"app-x-2147483648.scope", 0},
        {"app-x-99999999999.scope", 0},
        {"app-x-0.scope", 0},
        {"app-x-012.scope", 0},
        {"app--12.scope", 0},
        {"app-12.scope", 0},
        {"app-x-.scope", 0},
        {"app-x-12.service", 0},
        {"app-x-12a.scope", 0},
        {"app-flatpak-org.chromium.Chromium-2156412441.scope", 0},
        {"app-x@12.scope", 0},
        {"session-12.scope", 0},
    };

    for (gsize i = 0; i < G_N_ELEMENTS(cases); i++) {
        pid_t pid = 0;
        gboolean found = pnv_scope_pid(cases[i].name, strlen(cases[i].name), &pid);
        g_assert_true(found == (cases[i].pid != 0));
        if (found)
            g_assert_cmpint(pid, ==, cases[i].pid);
    }
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/resrules/parse", test_parse);
    g_test_add_func("/resrules/under", test_under);
    g_test_add_func("/resrules/decide", test_decide);
    g_test_add_func("/resrules/doh", test_doh);
    g_test_add_func("/resrules/apps", test_apps);
    g_test_add_func("/resrules/scope-pid", test_scope_pid);
    g_test_add_func("/resrules/flatpak", test_flatpak);
    return g_test_run();
}
