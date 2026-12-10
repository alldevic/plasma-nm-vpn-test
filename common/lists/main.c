/* SPDX-License-Identifier: MIT */
/* plasma-nm-vpn-lists (9.11): update (root) picks a session that is up, has fetch (plasma-nm-vpn-lists-fetch.service,
 * a dynamic user with network) and check (plasma-nm-vpn-lists-check.service, the same user without network) run, and
 * copies what check wrote into the store. The lists go only through a tunnel of ours, never directly. */
#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pnv-fetch.h"
#include "pnv-lists.h"

#define CONF "/etc/plasma-nm-vpn/plasma-nm-vpn.conf"
#define RUN_DIR "/run/plasma-nm-vpn"
#define ROUTE "/run/plasma-nm-vpn-lists/route"
#define WORK "/var/lib/private/plasma-nm-vpn-lists"
#define CAPS PNV_SHARE_DIR "/lists.conf"
#define SING_BOX "/usr/lib/plasma-nm-vpn/bin/sing-box"
#define PLAIN_MAX (64u << 10)

static char *conf(const char *key, const char *fallback)
{
    g_autoptr(GKeyFile) file = g_key_file_new();
    char *value;

    if (g_key_file_load_from_file(file, CONF, G_KEY_FILE_NONE, NULL) &&
        (value = g_key_file_get_string(file, "lists", key, NULL)))
        return value;
    return g_strdup(fallback);
}

static gboolean safe_list_name(const char *name)
{
    return pnv_lists_source(name) != NULL;
}

/* The lists the sessions that are up use (their state's lists key, written by the daemons from 9.12 on). */
static GStrv needed_lists(void)
{
    g_autoptr(GDir) dir = g_dir_open(RUN_DIR, 0, NULL);
    g_autoptr(GStrvBuilder) out = g_strv_builder_new();
    g_autoptr(GHashTable) seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    const char *uuid;

    while (dir && (uuid = g_dir_read_name(dir))) {
        g_autofree char *path = g_build_filename(RUN_DIR, uuid, "state", NULL);
        g_autoptr(GKeyFile) state = g_key_file_new();
        g_auto(GStrv) lists = NULL;

        if (strlen(uuid) != 36 || !g_key_file_load_from_file(state, path, G_KEY_FILE_NONE, NULL))
            continue;
        lists = g_key_file_get_string_list(state, "session", "lists", NULL, NULL);
        for (char **l = lists; l && *l; l++)
            if (safe_list_name(*l) && g_hash_table_add(seen, g_strdup(*l)))
                g_strv_builder_add(out, *l);
    }
    /* Telegram's networks along with the rule lists, for the lists dialog (12.13b). */
    if (g_hash_table_size(seen) && !g_hash_table_contains(seen, "telegram"))
        g_strv_builder_add(out, "telegram");
    return g_strv_builder_end(out);
}

/* The fetch path of a session that is up: a proxy core's fetch inbound, or an AmneziaWG TUN. */
static char *pick_route(void)
{
    g_autofree char *proxy = NULL, *interface = NULL;

    if (!pnv_fetch_route(&proxy, &interface))
        return NULL;
    return proxy ? g_strdup_printf("proxy=%s\n", proxy) : g_strdup_printf("interface=%s\n", interface);
}

static gboolean systemctl_start(const char *unit, GError **error)
{
    const char *argv[] = {"systemctl", "start", unit, NULL};
    int status;

    return g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, error) &&
           g_spawn_check_wait_status(status, error);
}

/* One file of check's output into the store: O_NOFOLLOW, a regular file under the size cap, hashed while copied;
 * written as a temporary file and renamed. Returns its "sha256:size". */
static char *install_file(int from_dir, const char *name, GError **error)
{
    g_autoptr(GChecksum) sum = g_checksum_new(G_CHECKSUM_SHA256);
    g_autofree char *tmp = g_strdup_printf("%s/.%s.new", PNV_LISTS_STORE, name);
    g_autofree char *dest = g_build_filename(PNV_LISTS_STORE, name, NULL);
    int in = openat(from_dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NOCTTY), out = -1;
    struct stat st;
    gsize size = 0;
    guint8 buf[65536];
    ssize_t n = 0;

    if (in < 0 || fstat(in, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > PNV_LISTS_MAX_FILE) {
        g_set_error(error, PNV_LISTS_ERROR, 0, "%s is not a regular file under the size cap", name);
        goto out;
    }
    out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (out < 0) {
        g_set_error(error, PNV_LISTS_ERROR, 0, "%s: %s", tmp, g_strerror(errno));
        goto out;
    }
    while ((n = read(in, buf, sizeof buf)) > 0) {
        size += n;
        if (size > PNV_LISTS_MAX_FILE || write(out, buf, n) != n)
            break;
        g_checksum_update(sum, buf, n);
    }
    if (n != 0 || fsync(out) != 0 || close(out) != 0) {
        out = -1;
        g_set_error(error, PNV_LISTS_ERROR, 0, "%s could not be copied", name);
        goto out;
    }
    out = -1;
    if (g_rename(tmp, dest) != 0) {
        g_set_error(error, PNV_LISTS_ERROR, 0, "%s: %s", dest, g_strerror(errno));
        goto out;
    }
    close(in);
    return g_strdup_printf("%s:%zu", g_checksum_get_string(sum), size);
out:
    if (in >= 0)
        close(in);
    if (out >= 0)
        close(out);
    unlink(tmp);
    return NULL;
}

static PnvManifest *store_manifest(void)
{
    g_autofree char *text = NULL;
    gsize length;
    PnvManifest *m;

    if (g_file_get_contents(PNV_LISTS_STORE "/manifest.json", &text, &length, NULL) &&
        (m = pnv_manifest_parse(text, length, NULL)))
        return m;
    return pnv_manifest_new();
}

/* check's output of one list: meta (published, counts) and its files, into the store and its manifest. */
static gboolean install_list(PnvManifest *manifest, const char *name, GError **error)
{
    g_autofree char *dir = g_build_filename(WORK, "out", name, NULL);
    g_autofree char *meta_path = g_build_filename(dir, "meta", NULL);
    g_autoptr(GKeyFile) meta = g_key_file_new();
    g_autoptr(GDir) d = NULL;
    PnvManifestList *l = g_new0(PnvManifestList, 1);
    const char *file;
    int dirfd;

    l->name = g_strdup(name);
    l->files = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    if (!g_key_file_load_from_file(meta, meta_path, G_KEY_FILE_NONE, error) ||
        !(d = g_dir_open(dir, 0, error)) || (dirfd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) {
        g_hash_table_unref(l->files);
        g_free(l->name);
        g_free(l);
        return FALSE;
    }
    l->published = g_key_file_get_int64(meta, "list", "published", NULL);
    for (int c = 0; c < 3; c++) {
        static const char *keys[] = {"domains", "ipv4", "ipv6"};
        l->counts[c] = g_key_file_get_integer(meta, "list", keys[c], NULL);
    }
    while ((file = g_dir_read_name(d))) {
        gsize length = strlen(name);
        char *entry;

        if (strncmp(file, name, length) != 0 || (file[length] != '.' && file[length] != '-') ||
            g_str_has_suffix(file, ".json") || strspn(file, "abcdefghijklmnopqrstuvwxyz0123456789-.") != strlen(file))
            continue;
        if (!(entry = install_file(dirfd, file, error))) {
            close(dirfd);
            return FALSE;
        }
        g_hash_table_insert(l->files, g_strdup(file), entry);
    }
    close(dirfd);
    for (guint i = 0; i < manifest->lists->len; i++)
        if (g_str_equal(((PnvManifestList *)manifest->lists->pdata[i])->name, name))
            g_ptr_array_remove_index(manifest->lists, i);
    g_ptr_array_add(manifest->lists, l);
    return TRUE;
}

/* One pass through the route: fetched, checked, and what changed installed into the store. */
static int update_through(char **lists, const char *route)
{
    g_autofree char *wanted = g_strjoinv(" ", lists), *text = NULL;
    g_autoptr(GError) error = NULL;
    g_autoptr(PnvManifest) manifest = NULL;
    guint installed = 0;

    g_mkdir_with_parents("/run/plasma-nm-vpn-lists", 0700);
    text = g_strdup_printf("%slists=%s\n", route, wanted);
    if (!g_file_set_contents_full(ROUTE, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error) ||
        !systemctl_start("plasma-nm-vpn-lists-fetch.service", &error) ||
        !systemctl_start("plasma-nm-vpn-lists-check.service", &error)) {
        unlink(ROUTE);
        g_printerr("%s\n", error->message);
        return 1;
    }
    unlink(ROUTE);
    g_mkdir_with_parents(PNV_LISTS_STORE, 0755);
    manifest = store_manifest();
    for (char **l = lists; *l; l++) {
        g_autofree char *meta = g_build_filename(WORK, "out", *l, "meta", NULL);
        if (!g_file_test(meta, G_FILE_TEST_IS_REGULAR))
            continue; /* unchanged, or refused: check said why */
        if (!install_list(manifest, *l, &error)) {
            g_printerr("%s: %s\n", *l, error->message);
            return 1;
        }
        g_print("%s: installed\n", *l);
        installed++;
    }
    /* The store changes only with a list installed. */
    if (!installed)
        return 0;
    g_free(text);
    text = pnv_manifest_to_string(manifest);
    if (!g_file_set_contents_full(PNV_LISTS_STORE "/manifest.json", text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0644,
                                  &error)) {
        g_printerr("%s\n", error->message);
        return 1;
    }
    return 0;
}

static gboolean all_stored(char **lists)
{
    g_autoptr(PnvManifest) manifest = store_manifest();

    for (char **l = lists; *l; l++)
        if (!pnv_manifest_find(manifest, *l))
            return FALSE;
    return TRUE;
}

static int update(char **named)
{
    g_autofree char *route = pick_route(), *again = NULL;
    g_auto(GStrv) found = NULL;
    char **lists = named;
    int rc;

    if (!lists || !*lists)
        lists = found = needed_lists();
    if (!*lists) {
        g_print("no session uses a list\n");
        return 0;
    }
    for (char **l = lists; *l; l++)
        if (!safe_list_name(*l)) {
            g_printerr("unknown list %s\n", *l);
            return 2;
        }
    if (!route) {
        g_print("no tunnel of ours is up: the lists are fetched only through one\n");
        return 0;
    }
    rc = update_through(lists, route);
    /* The session whose tunnel carried the fetch went meanwhile, and a list is still missing: once more through
     * another, for the lists the sessions now up use (10.17). A session's own request while this one ran joined it. */
    if (rc || all_stored(lists) || !(again = pick_route()) || g_str_equal(again, route))
        return rc;
    if (!named || !*named) {
        g_strfreev(found);
        lists = found = needed_lists();
        if (!*lists)
            return 0;
    }
    g_print("the tunnel went during the fetch: once more through another\n");
    return update_through(lists, again);
}

/* A fetch again after a transport failure, three times at most: sing-box resets its connections once it sees the
 * default route move into the TUN, a second after the session is up, when the update starts (9.12). A refusal by
 * pnv-fetch's rules is not retried. */
static gboolean fetch_retry(const char *url, const PnvFetchPath *path, gsize max, const char *out, GError **error)
{
    for (int attempt = 1;; attempt++) {
        g_clear_error(error);
        if (pnv_fetch(url, path, max, out, error))
            return TRUE;
        if (attempt == 3 || strstr((*error)->message, "refused") || strstr((*error)->message, "larger than"))
            return FALSE;
        g_usleep(2 * G_USEC_PER_SEC);
    }
}

/* The fetcher: the route from its credential, each list's release JSON, assets and sha256 files into raw/<list>. */
static int fetch(void)
{
    const char *creds = g_getenv("CREDENTIALS_DIRECTORY"), *state = g_getenv("STATE_DIRECTORY");
    g_autofree char *route_path = creds ? g_build_filename(creds, "route", NULL) : NULL, *text = NULL;
    g_autofree char *api = conf("api", "https://api.github.com"), *download = conf("download", "https://github.com");
    g_autofree char *geosite = conf("geosite", "runetfreedom/russia-blocked-geosite");
    g_autofree char *geoip = conf("geoip", "runetfreedom/russia-blocked-geoip");
    g_autofree char *ca = conf("ca-file", NULL);
    g_auto(GStrv) lines = NULL, lists = NULL;
    PnvFetchPath path = {.ca_file = ca};
    int failed = 0;

    if (!state || !route_path || !g_file_get_contents(route_path, &text, NULL, NULL)) {
        g_printerr("no route credential or state directory\n");
        return 1;
    }
    {
        g_autofree char *raw = g_build_filename(state, "raw", NULL);
        const char *argv[] = {"rm", "-rf", "--", raw, NULL};
        g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
    }
    lines = g_strsplit(text, "\n", -1);
    for (char **l = lines; *l; l++) {
        if (g_str_has_prefix(*l, "proxy="))
            path.proxy = *l + 6;
        else if (g_str_has_prefix(*l, "interface="))
            path.interface = *l + 10;
        else if (g_str_has_prefix(*l, "lists="))
            lists = g_strsplit(*l + 6, " ", -1);
    }
    for (char **name = lists; name && *name; name++) {
        const PnvListSource *s = pnv_lists_source(*name);
        g_autofree char *dir = g_build_filename(state, "raw", *name, NULL);
        struct {
            const char *repo, *asset, *sum;
        } parts[] = {{geosite, s ? s->domains : NULL, NULL}, {geoip, s ? s->geoip : NULL, ".sha256sum"}};

        if (!s)
            continue;
        g_mkdir_with_parents(dir, 0700);
        if (s->url) {
            g_autoptr(GError) error = NULL;
            g_autofree char *url = conf(s->name, s->url), *out = g_build_filename(dir, "cidr.txt", NULL);
            if (!fetch_retry(url, &path, PLAIN_MAX, out, &error)) {
                g_printerr("%s: %s\n", s->name, error->message);
                failed++;
            }
            continue;
        }
        for (gsize i = 0; i < G_N_ELEMENTS(parts); i++) {
            g_autoptr(GError) error = NULL;
            g_autofree char *release_url = NULL, *release_out = NULL, *asset_url = NULL, *asset_out = NULL;
            g_autofree char *sum_url = NULL, *sum_out = NULL;

            if (!parts[i].asset)
                continue;
            release_url = g_strdup_printf("%s/repos/%s/releases/latest", api, parts[i].repo);
            release_out = g_strdup_printf("%s/%s.release.json", dir, parts[i].asset);
            asset_url = g_strdup_printf("%s/%s/releases/latest/download/%s", download, parts[i].repo, parts[i].asset);
            asset_out = g_build_filename(dir, parts[i].asset, NULL);
            if (!fetch_retry(release_url, &path, 1u << 20, release_out, &error) ||
                !fetch_retry(asset_url, &path, PNV_LISTS_MAX_SOURCE, asset_out, &error)) {
                g_printerr("%s: %s\n", parts[i].asset, error->message);
                failed++;
                continue;
            }
            if (parts[i].sum) {
                sum_url = g_strconcat(asset_url, parts[i].sum, NULL);
                sum_out = g_strconcat(asset_out, parts[i].sum, NULL);
                if (!fetch_retry(sum_url, &path, 4096, sum_out, &error)) {
                    g_printerr("%s: %s\n", parts[i].asset, error->message);
                    failed++;
                }
            }
        }
    }
    /* A list that failed is left for check to refuse; the others go on. */
    if (failed)
        g_printerr("%d fetches failed\n", failed);
    return 0;
}

static gboolean read_file(const char *path, gsize max, char **text, gsize *length, GError **error)
{
    struct stat st;

    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode) || (gsize)st.st_size > max) {
        g_set_error(error, PNV_LISTS_ERROR, 0, "%s is missing or too large", path);
        return FALSE;
    }
    return g_file_get_contents(path, text, length, error);
}

static gboolean sha256_matches(const char *data, gsize length, const char *want)
{
    g_autofree char *got = g_compute_checksum_for_data(G_CHECKSUM_SHA256, (const guchar *)data, length);
    return g_str_equal(got, want);
}

/* A plain list of prefixes (12.13b): one per line, as the compiled .cidr holds them; published when fetched. */
static gboolean parse_plain(const char *raw, PnvRuleList *list, gint64 *published, GError **error)
{
    g_autofree char *path = g_build_filename(raw, "cidr.txt", NULL), *data = NULL;
    g_autoptr(GString) text = g_string_new("pnv-cidr 1\n");
    g_auto(GStrv) lines = NULL;
    gsize length;
    struct stat st;

    if (!read_file(path, PLAIN_MAX, &data, &length, error) || stat(path, &st) != 0)
        return FALSE;
    if (!g_utf8_validate(data, length, NULL) || memchr(data, '\0', length))
        return g_set_error(error, PNV_LISTS_ERROR, 0, "cidr.txt is not text"), FALSE;
    lines = g_strsplit(data, "\n", -1);
    for (char **l = lines; *l; l++)
        if (*g_strstrip(*l))
            g_string_append_printf(text, "%s\n", *l);
    *published = st.st_mtime;
    return pnv_lists_parse_cidr_file(text->str, text->len, 4096, list->v4, list->v6, error);
}

/* One list: verified, parsed, bounded and compiled into out/<name>; nothing written when it is refused or as old as
 * the stored one. */
static gboolean check_list(const char *state, const char *name, GError **error)
{
    const PnvListSource *s = pnv_lists_source(name);
    g_autofree char *raw = g_build_filename(state, "raw", name, NULL), *out = g_build_filename(state, "out", name, NULL);
    g_autofree char *names = g_strconcat(name, ".names", NULL);
    g_autoptr(PnvRuleList) list = pnv_rule_list_new();
    g_autoptr(PnvManifest) stored = store_manifest();
    PnvManifestList *previous = pnv_manifest_find(stored, name);
    PnvListCaps caps = {0};
    gint64 published = 0, now = g_get_real_time() / G_USEC_PER_SEC;
    g_autoptr(GKeyFile) meta = g_key_file_new();
    g_autofree char *meta_text = NULL;
    const char *assets[] = {s->domains, s->geoip};

    if (!pnv_lists_load_caps(CAPS, name, &caps, error))
        return FALSE;
    if (s->url && !parse_plain(raw, list, &published, error))
        return FALSE;
    for (gsize i = 0; i < G_N_ELEMENTS(assets); i++) {
        g_autofree char *rel_path = NULL, *rel = NULL, *data_path = NULL, *data = NULL;
        g_autofree char *sum_path = NULL, *sum = NULL;
        gsize rel_len, data_len, sum_len;
        char want[65], file_sum[65];
        gint64 when;

        if (!assets[i])
            continue;
        rel_path = g_strdup_printf("%s/%s.release.json", raw, assets[i]);
        data_path = g_build_filename(raw, assets[i], NULL);
        if (!read_file(rel_path, 1u << 20, &rel, &rel_len, error) ||
            !pnv_lists_parse_release(rel, rel_len, assets[i], &when, want, error) ||
            !read_file(data_path, PNV_LISTS_MAX_SOURCE, &data, &data_len, error))
            return FALSE;
        /* The API's digest, and for geoip the release's own .sha256sum, must both match. */
        if (!sha256_matches(data, data_len, want))
            return g_set_error(error, PNV_LISTS_ERROR, 0, "%s does not match its sha256", assets[i]), FALSE;
        if (i == 1) {
            sum_path = g_strconcat(data_path, ".sha256sum", NULL);
            if (!read_file(sum_path, 4096, &sum, &sum_len, error) ||
                !pnv_lists_parse_sha256sum(sum, sum_len, file_sum, error))
                return FALSE;
            if (!g_str_equal(file_sum, want))
                return g_set_error(error, PNV_LISTS_ERROR, 0, "%s's sha256sum file disagrees", assets[i]), FALSE;
        }
        published = MAX(published, when);
        if (i == 0 ? !pnv_lists_parse_domains(data, data_len, s->direct, list, error)
                   : !pnv_lists_parse_geoip((const guint8 *)data, data_len, s->geoip_code, list, error))
            return FALSE;
    }
    if (published > now + 3600)
        return g_set_error(error, PNV_LISTS_ERROR, 0, "published in the future"), FALSE;
    if (now - published > (gint64)caps.age_max_days * 86400)
        return g_set_error(error, PNV_LISTS_ERROR, 0, "older than %u days", caps.age_max_days), FALSE;
    if (previous && published < previous->published)
        return g_set_error(error, PNV_LISTS_ERROR, 0, "older than the stored list (a rollback)"), FALSE;
    /* A store from before 0.4.0 lacks the compiled names (10.16): the same publication is compiled again. */
    if (previous && published == previous->published && (!s->domains || g_hash_table_contains(previous->files, names))) {
        g_print("%s: unchanged\n", name);
        return TRUE;
    }
    if (!pnv_lists_check(list, &caps, previous ? previous->counts : NULL, error))
        return FALSE;
    g_mkdir_with_parents(out, 0700);
    if (!pnv_lists_write(list, out, name, error))
        return FALSE;
    /* sing-box's binary rule-sets, from the sources our parser wrote (9.11), when sing-box is installed. */
    for (guint k = 1; k <= pnv_lists_rule_sets(list) && g_file_test(SING_BOX, G_FILE_TEST_IS_EXECUTABLE); k++) {
        g_autofree char *json = g_strdup_printf("%s/%s.%u.json", out, name, k);
        g_autofree char *srs = g_strdup_printf("%s/%s.%u.srs", out, name, k);
        const char *argv[] = {SING_BOX, "rule-set", "compile", "-o", srs, json, NULL};
        int status;
        if (!g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_STDOUT_TO_DEV_NULL, NULL, NULL, NULL, NULL, &status, error) ||
            !g_spawn_check_wait_status(status, error))
            return FALSE;
    }
    g_key_file_set_int64(meta, "list", "published", published);
    g_key_file_set_integer(meta, "list", "domains", list->domains->len);
    g_key_file_set_integer(meta, "list", "ipv4", list->v4->len);
    g_key_file_set_integer(meta, "list", "ipv6", list->v6->len);
    meta_text = g_key_file_to_data(meta, NULL, NULL);
    g_print("%s: %u domains (%u converted from Unicode, %u skipped), %u IPv4 and %u IPv6 prefixes\n", name,
            list->domains->len, list->idn, list->skipped, list->v4->len, list->v6->len);
    {
        g_autofree char *meta_path = g_build_filename(out, "meta", NULL);
        return g_file_set_contents(meta_path, meta_text, -1, error);
    }
}

static int check(void)
{
    const char *state = g_getenv("STATE_DIRECTORY");
    g_autofree char *raw = state ? g_build_filename(state, "raw", NULL) : NULL;
    g_autofree char *out = state ? g_build_filename(state, "out", NULL) : NULL;
    g_autoptr(GDir) dir = raw ? g_dir_open(raw, 0, NULL) : NULL;
    const char *name;
    int failed = 0;

    if (!dir) {
        g_printerr("nothing fetched\n");
        return 1;
    }
    /* A fresh output each time: the root copier installs whatever has a meta file. */
    if (out) {
        const char *argv[] = {"rm", "-rf", "--", out, NULL};
        g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
    }
    while ((name = g_dir_read_name(dir))) {
        g_autoptr(GError) error = NULL;
        if (!safe_list_name(name))
            continue;
        if (!check_list(state, name, &error)) {
            g_printerr("%s: refused: %s\n", name, error->message);
            failed++;
        }
    }
    /* A refused list keeps the last good one in the store; the journal has the reason. */
    if (failed)
        g_printerr("%d lists refused\n", failed);
    return 0;
}

int main(int argc, char **argv)
{
    umask(022);
    if (argc >= 2 && g_str_equal(argv[1], "update"))
        return update(argv + 2);
    if (argc == 2 && g_str_equal(argv[1], "fetch"))
        return fetch();
    if (argc == 2 && g_str_equal(argv[1], "check"))
        return check();
    g_printerr("usage: plasma-nm-vpn-lists update LIST... | fetch | check\n");
    return 2;
}
