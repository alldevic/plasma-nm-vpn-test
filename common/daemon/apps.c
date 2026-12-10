/* SPDX-License-Identifier: MIT */
/* The watcher of the applications that go directly (10.19, design.md, "Decided for 0.4.0", "Applications"): the
 * owner's app.slice, opened component by component from /sys/fs/cgroup with O_NOFOLLOW and kept open, watched with
 * inotify through /proc/self/fd, one level deep. A unit whose name matches a listed application, byte for byte, puts
 * its cgroup's id (the directory's inode, a number: never a path) into the session's apps_<uuid> set; it leaves when
 * the directory goes. An overflow rescans. At most PNV_APPS_CAP units are followed, past which new ones follow the
 * mode and the session says so. Without the owner's app.slice (no session of theirs yet, or it ended) the watcher
 * looks again every few seconds. The marking that sends the set's sockets direct is direct.c's (10.20). From 0.5.0
 * (11.9) a second kind, the applications forced through the tunnel (proxied-apps). With them, forced is the default
 * (11.11): the watcher classifies the units it has seen that are not forced, into fcls5_<uuid> (app units, level 5)
 * and fcls4_<uuid> (the manager's other slices, level 4), and everything else of the owner's is forced; so a unit
 * not seen yet, one past the cap and the slice recreated at login are on the safe side. From 0.6.0 (12.11) a scope an
 * application moves itself into takes the kind of the unit it came from (origin.c): forced always, direct only for the
 * process the manager started for that unit; forced wins over direct, by name or by origin. A later session's watcher
 * finds the origin again by the children the process left in the unit (NetworkManager's ProtectControlGroups keeps
 * the cgroups read-only for it, so nothing can be kept on the scope). */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <nftables/libnftables.h>
#include <pwd.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pnv-apps.h"
#include "pnv-banners.h"
#include "session.h"

#define RETRY_S 5
#define EVENTS (IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ONLYDIR | IN_DELETE_SELF)

typedef struct {
    const char *set;    /* the set's prefix */
    GPtrArray *escaped;
    GPtrArray *service; /* a direct entry of a shared name (12.11): its own unit only, never a scope */
    GPtrArray *flatpak; /* app ids (12.12) */
    GPtrArray *ids;     /* the listed id of each escaped entry */
    GHashTable *units;  /* name → inode (guint64) */
} Kind;

/* A scope whose process is still to be seen in it, pinned (12.11). */
typedef struct {
    pid_t pid;
    int pidfd;
    guint kind, tries;
    char *origin;
} Pending;

/* How long a scope waits for its process: 50 × 20 ms. */
#define SETTLE_MS 20
#define SETTLE_TRIES 50

enum { FORCED, DIRECT, KINDS };

struct PnvAppWatch {
    PnvSession *session;
    uid_t uid;
    Kind kinds[KINDS];
    gboolean forced;        /* classify (11.11) */
    GHashTable *classified; /* name → inode (guint64): units in fcls5 */
    GHashTable *moved;      /* name → its origin's kind + 1 (12.11) */
    GHashTable *pending;    /* name → Pending */
    char *manager;
    GPtrArray *unfollowed, *newly_direct; /* listed ids, for the banner (12.13) */
    char *unfollowed_line, *newly_direct_line;
    GPtrArray *listed[KINDS]; /* every listed id, for the status (12.13b) */
    GHashTable *moved_id;     /* name → the listed id of a scope placed by the move */
    char *status_line;
    guint status_timer;
    int slice, inotify;
    guint source, retry, settle;
    gboolean capped;
};

/* The units classified as not forced, at most: past it, new ones stay forced. */
#define CLASSIFIED_CAP 4096

static char *set_name(const char *prefix, const char *uuid)
{
    return g_strdelimit(g_strdup_printf("%s_%s", prefix, uuid), "-", '_');
}

/* With forced applications, a unit the watcher cannot classify (past the cap, no slice yet, the watcher stopped) is
 * forced, and the banner says so (11.13). */
static void unsure(PnvAppWatch *w, gboolean on)
{
    PnvSession *s = w->session;
    const char *banner = on ? PNV_BANNER_FORCED_UNSURE : NULL;

    if (!w->forced || s->apps_banner == banner)
        return;
    s->apps_banner = banner;
    if (s->config_sent)
        pnv_session_send_config(s);
}

static guint entries(const PnvAppWatch *w, guint k)
{
    return w->kinds[k].escaped->len + w->kinds[k].service->len + w->kinds[k].flatpak->len;
}

static guint followed(PnvAppWatch *w)
{
    return g_hash_table_size(w->kinds[FORCED].units) + g_hash_table_size(w->kinds[DIRECT].units);
}

static gboolean nft(PnvSession *s, const char *script)
{
    struct nft_ctx *ctx = nft_ctx_new(NFT_CTX_DEFAULT);
    gboolean ok;

    nft_ctx_buffer_output(ctx);
    nft_ctx_buffer_error(ctx);
    ok = nft_run_cmd_from_buffer(ctx, script) == 0;
    if (!ok)
        pnv_warning(s, "applications: %s", g_strstrip((char *)nft_ctx_get_error_buffer(ctx)));
    nft_ctx_free(ctx);
    return ok;
}

static guint by_name(PnvAppWatch *w, const char *name)
{
    gsize n = strlen(name);

    for (guint k = 0; k < KINDS; k++) {
        for (guint i = 0; i < w->kinds[k].escaped->len; i++)
            if (pnv_app_unit_matches(name, n, w->kinds[k].escaped->pdata[i]))
                return k;
        for (guint i = 0; i < w->kinds[k].service->len; i++)
            if (g_str_has_suffix(name, ".service") && pnv_app_unit_matches(name, n, w->kinds[k].service->pdata[i]))
                return k;
        for (guint i = 0; i < w->kinds[k].flatpak->len; i++)
            if (pnv_flatpak_unit_matches(name, n, w->kinds[k].flatpak->pdata[i]))
                return k;
    }
    /* flatpak-spawn --host's commands run in Flatpak's session helper (12.12): forced with a forced Flatpak entry,
     * never direct. */
    if (w->kinds[FORCED].flatpak->len && g_str_equal(name, "flatpak-session-helper.service"))
        return FORCED;
    return KINDS;
}

/* The kind a unit belongs to, by its name or its origin, forced first; KINDS: none. */
static guint kind_of(PnvAppWatch *w, const char *name)
{
    gpointer moved = g_hash_table_lookup(w->moved, name);

    return MIN(by_name(w, name), moved ? GPOINTER_TO_UINT(moved) - 1 : KINDS);
}

/* The kind a scope inherits from the unit its process came from. */
static guint inherited(PnvAppWatch *w, const char *origin, gboolean main)
{
    guint k = kind_of(w, origin);

    return k == DIRECT && !main ? KINDS : k;
}

static void classify(PnvAppWatch *w, const char *name, guint64 inode)
{
    g_autofree char *set = set_name("fcls5", w->session->uuid), *script = NULL;

    if (!w->forced || g_hash_table_contains(w->classified, name) || g_hash_table_size(w->classified) >= CLASSIFIED_CAP)
        return;
    script = g_strdup_printf("add element inet plasma_nm_vpn %s { %" G_GUINT64_FORMAT " }\n", set, inode);
    if (nft(w->session, script))
        g_hash_table_insert(w->classified, g_strdup(name), g_memdup2(&inode, sizeof inode));
}

static void status_changed(PnvAppWatch *w);

static void add(PnvAppWatch *w, const char *name)
{
    PnvSession *s = w->session;
    guint k = kind_of(w, name);
    g_autofree char *set = NULL, *script = NULL;
    guint cap = PNV_APPS_CAP;
    struct stat st;

    if (g_hash_table_contains(w->pending, name))
        return;
    /* Not forced: classified as soon as seen, the directory itself and no link. */
    if (k != FORCED && fstatat(w->slice, name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode))
        classify(w, name, st.st_ino);

#ifdef PNV_TEST_HOOKS
    /* apps-cap: one unit is followed, so a case reaches the cap. */
    if (pnv_test_hook(s, "apps-cap"))
        cap = 1;
#endif
    if (k == KINDS || g_hash_table_contains(w->kinds[k].units, name))
        return;
    if (followed(w) >= cap) {
        if (!w->capped) {
            w->capped = TRUE;
            pnv_warning(s, "applications: %u followed already, new ones %s", cap,
                        w->forced ? "go through the VPN" : "follow the mode");
            if (w->forced) {
                unsure(w, TRUE);
            } else {
                s->apps_banner = PNV_BANNER_APPS_CAP;
                if (s->config_sent)
                    pnv_session_send_config(s);
            }
        }
        return;
    }
    /* The directory itself, never a link: a unit is a directory systemd made. */
    if (fstatat(w->slice, name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISDIR(st.st_mode))
        return;
    set = set_name(w->kinds[k].set, s->uuid);
    script = g_strdup_printf("add element inet plasma_nm_vpn %s { %" G_GUINT64_FORMAT " }\n", set, (guint64)st.st_ino);
    if (nft(s, script)) {
        g_hash_table_insert(w->kinds[k].units, g_strdup(name), g_memdup2(&(guint64){st.st_ino}, sizeof(guint64)));
        status_changed(w);
    }
}

static void drop(PnvAppWatch *w, const char *name)
{
    guint64 *classified = w->forced ? g_hash_table_lookup(w->classified, name) : NULL;

    g_hash_table_remove(w->moved, name);
    g_hash_table_remove(w->pending, name);
    if (classified) {
        g_autofree char *set = set_name("fcls5", w->session->uuid);
        g_autofree char *script =
            g_strdup_printf("destroy element inet plasma_nm_vpn %s { %" G_GUINT64_FORMAT " }\n", set, *classified);
        nft(w->session, script);
        g_hash_table_remove(w->classified, name);
    }
    for (guint k = 0; k < KINDS; k++) {
        g_autofree char *set = NULL, *script = NULL;
        guint64 *inode = g_hash_table_lookup(w->kinds[k].units, name);

        if (!inode)
            continue;
        set = set_name(w->kinds[k].set, w->session->uuid);
        script = g_strdup_printf("destroy element inet plasma_nm_vpn %s { %" G_GUINT64_FORMAT " }\n", set, *inode);
        nft(w->session, script);
        g_hash_table_remove(w->kinds[k].units, name);
        status_changed(w);
    }
    g_hash_table_remove(w->moved_id, name);
}

static void pending_free(gpointer data)
{
    Pending *p = data;

    close(p->pidfd);
    g_free(p->origin);
    g_free(p);
}

static char **followed_units(PnvAppWatch *w)
{
    GPtrArray *all = g_ptr_array_new();
    GHashTableIter it;
    gpointer name;

    for (guint k = 0; k < KINDS; k++) {
        g_hash_table_iter_init(&it, w->kinds[k].units);
        while (g_hash_table_iter_next(&it, &name, NULL))
            g_ptr_array_add(all, g_strdup(name));
    }
    g_hash_table_iter_init(&it, w->moved);
    while (g_hash_table_iter_next(&it, &name, NULL))
        if (!g_ptr_array_find_with_equal_func(all, name, g_str_equal, NULL))
            g_ptr_array_add(all, g_strdup(name));
    g_ptr_array_add(all, NULL);
    return (char **)g_ptr_array_free(all, FALSE);
}

/* The listed id a unit's name matches in a kind, or NULL. */
static const char *listed_id(PnvAppWatch *w, guint k, const char *unit)
{
    for (guint i = 0; i < w->kinds[k].escaped->len; i++)
        if (pnv_app_unit_matches(unit, strlen(unit), w->kinds[k].escaped->pdata[i]))
            return w->kinds[k].ids->pdata[i];
    return NULL;
}

static char *line(const char *prefix, GPtrArray *ids)
{
    g_autoptr(GString) out = NULL;

    if (!ids->len)
        return NULL;
    out = g_string_new(prefix);
    for (guint i = 0; i < ids->len; i++)
        g_string_append_printf(out, "%s%s", i ? ", " : "", (char *)ids->pdata[i]);
    return g_string_free(g_steal_pointer(&out), FALSE);
}

/* A listed id into the banner's line, once. */
static void name_in(PnvAppWatch *w, GPtrArray *ids, const char *id)
{
    if (!id || g_ptr_array_find_with_equal_func(ids, id, g_str_equal, NULL))
        return;
    g_ptr_array_add(ids, g_strdup(id));
    g_free(w->unfollowed_line);
    g_free(w->newly_direct_line);
    w->unfollowed_line = line(PNV_BANNER_UNFOLLOWED, w->unfollowed);
    w->newly_direct_line = line(PNV_BANNER_NEWLY_DIRECT, w->newly_direct);
    if (w->session->config_sent)
        pnv_session_send_config(w->session);
}

/* Whether a unit of a kind is the listed id's: by its origin, its name, an alias or Flatpak's scope. */
static gboolean unit_is(PnvAppWatch *w, guint k, const char *id, const char *unit)
{
    const char *moved = g_hash_table_lookup(w->moved_id, unit);
    gsize n = strlen(unit);
    g_autofree char *escaped = NULL;

    if (moved)
        return g_str_equal(moved, id);
    if (g_str_has_prefix(id, PNV_FLATPAK))
        return pnv_flatpak_unit_matches(unit, n, id + strlen(PNV_FLATPAK));
    escaped = pnv_app_escape(id);
    if (pnv_app_unit_matches(unit, n, escaped))
        return !(k == DIRECT && pnv_app_shared(id)) || g_str_has_suffix(unit, ".service");
    for (const char *const *a = pnv_app_aliases(id, k == DIRECT, PNV_SCHEMA_VERSION); *a; a++) {
        g_autofree char *alias = pnv_app_escape(*a);
        if (pnv_app_unit_matches(unit, n, alias))
            return TRUE;
    }
    return FALSE;
}

/* Each listed application's status (12.13b): followed, with its units; not running; or cannot be followed. */
static gboolean status_update(gpointer data)
{
    PnvAppWatch *w = data;
    g_autoptr(GString) line = g_string_new(NULL);

    w->status_timer = 0;
    for (guint k = 0; k < KINDS; k++)
        for (guint i = 0; i < w->listed[k]->len; i++) {
            const char *id = w->listed[k]->pdata[i];
            GHashTableIter it;
            gpointer unit;
            guint units = 0;

            g_hash_table_iter_init(&it, w->kinds[k].units);
            while (g_hash_table_iter_next(&it, &unit, NULL))
                units += unit_is(w, k, id, unit);
            g_string_append_printf(line, "%s%s: ", line->len ? "; " : PNV_BANNER_STATUS, id);
            if (!pnv_app_followed(id))
                g_string_append(line, "cannot be followed");
            else if (units)
                g_string_append_printf(line, "followed (%u)", units);
            else
                g_string_append(line, "not running");
        }
    if (g_strcmp0(line->str, w->status_line) != 0 && line->len) {
        g_free(w->status_line);
        w->status_line = g_string_free(g_steal_pointer(&line), FALSE);
        if (w->session->config_sent && w->session->apps == w)
            pnv_session_send_config(w->session);
    }
    return G_SOURCE_REMOVE;
}

/* At most one update a second, as applications start several units at once. */
static void status_changed(PnvAppWatch *w)
{
    if (!w->status_timer)
        w->status_timer = g_timeout_add_seconds(1, status_update, w);
}

static void decide(PnvAppWatch *w, const char *name, guint kind, const char *origin)
{
    const char *id = g_hash_table_lookup(w->moved_id, origin);

    if (!id)
        id = listed_id(w, kind, origin);
    if (id)
        g_hash_table_insert(w->moved_id, g_strdup(name), g_strdup(id));
    g_hash_table_insert(w->moved, g_strdup(name), GUINT_TO_POINTER(kind + 1));
    pnv_message(w->session, "applications: %s came from %s, %s", name, origin,
                kind == FORCED ? "through the VPN" : "directly");
    /* The upgrade's notice (12.13): a direct application followed by the move goes directly for every site, which
     * 0.5.x did not do for it; said once per connection and application. */
    if (kind == DIRECT && by_name(w, name) != DIRECT) {
        const char *id = listed_id(w, DIRECT, origin);
        if (id && !pnv_cache_moved_seen(PNV_CACHE_DIR, w->session->uuid, id))
            name_in(w, w->newly_direct, id);
    }
}

static gboolean settle(gpointer data)
{
    PnvAppWatch *w = data;
    g_autoptr(GPtrArray) done = g_ptr_array_new_with_free_func(g_free);
    GHashTableIter it;
    gpointer name, value;

    g_hash_table_iter_init(&it, w->pending);
    while (g_hash_table_iter_next(&it, &name, &value)) {
        Pending *p = value;
        gboolean alive = pnv_origin_alive(p->pidfd);

        if (alive && pnv_scope_holds(w->slice, name, p->pid))
            decide(w, name, p->kind, p->origin);
        else if (alive && ++p->tries < SETTLE_TRIES)
            continue;
        /* A forced application placed by neither its origin nor its name: said (12.10). */
        else if (p->kind == FORCED && by_name(w, name) != FORCED)
            name_in(w, w->unfollowed, listed_id(w, FORCED, p->origin));
        g_ptr_array_add(done, g_strdup(name));
    }
    for (guint i = 0; i < done->len; i++) {
        g_hash_table_remove(w->pending, done->pdata[i]);
        add(w, done->pdata[i]);
    }
    if (g_hash_table_size(w->pending))
        return G_SOURCE_CONTINUE;
    w->settle = 0;
    return G_SOURCE_REMOVE;
}

/* A scope's origin, read before any nft call: the process moves on (12.11). At a rescan only a scope its process is in
 * already, its origin found by its children. What has none falls back to its name. */
static void probe(PnvAppWatch *w, const char *name, gboolean created)
{
    g_auto(GStrv) followed = NULL;
    PnvOrigin o = {.manager = w->manager, .pidfd = -1};
    pid_t pid;
    guint k;

    if (by_name(w, name) == FORCED || g_hash_table_contains(w->moved, name) ||
        g_hash_table_contains(w->pending, name) || !pnv_scope_pid(name, strlen(name), &pid))
        return;
#ifdef PNV_TEST_HOOKS
    /* apps-no-origin: no scope's origin is found, as when its process is gone (12.11). */
    if (pnv_test_hook(w->session, "apps-no-origin"))
        return;
#endif
    o.followed = followed = followed_units(w);
    if (!pnv_origin_find(&o, w->slice, name))
        goto out;
    k = inherited(w, o.unit, o.main);
    if (k == KINDS || (!o.inside && !created)) {
        if (k == KINDS && kind_of(w, o.unit) == DIRECT)
            pnv_message(w->session, "applications: %s came from %s, not its own process: by its name", name, o.unit);
        goto out;
    }
    if (o.inside) {
        decide(w, name, k, o.unit);
        goto out;
    }
    {
        Pending p = {.pid = o.pid, .pidfd = o.pidfd, .kind = k, .origin = o.unit};
        g_hash_table_insert(w->pending, g_strdup(name), g_memdup2(&p, sizeof p));
    }
    o.pidfd = -1;
    o.unit = NULL;
    if (!w->settle)
        w->settle = g_timeout_add(SETTLE_MS, settle, w);
out:
    if (o.pidfd >= 0)
        close(o.pidfd);
    g_free(o.unit);
}

static void rescan(PnvAppWatch *w)
{
    g_autoptr(GHashTable) present = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_autoptr(GPtrArray) gone = g_ptr_array_new_with_free_func(g_free);
    int fd = openat(w->slice, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *dir = fd >= 0 ? fdopendir(fd) : NULL;
    GHashTableIter it;
    gpointer name;
    struct dirent *e;

    if (!dir) {
        if (fd >= 0)
            close(fd);
        return;
    }
    while ((e = readdir(dir)))
        if (e->d_type == DT_DIR && e->d_name[0] != '.')
            g_hash_table_add(present, g_strdup(e->d_name));
    closedir(dir);
    for (guint k = 0; k < KINDS; k++) {
        g_hash_table_iter_init(&it, w->kinds[k].units);
        while (g_hash_table_iter_next(&it, &name, NULL))
            if (!g_hash_table_contains(present, name))
                g_ptr_array_add(gone, g_strdup(name));
    }
    g_hash_table_iter_init(&it, w->classified);
    while (g_hash_table_iter_next(&it, &name, NULL))
        if (!g_hash_table_contains(present, name) && !g_ptr_array_find_with_equal_func(gone, name, g_str_equal, NULL))
            g_ptr_array_add(gone, g_strdup(name));
    for (guint i = 0; i < gone->len; i++)
        drop(w, gone->pdata[i]);
    /* The units first, then the scopes, whose origins are among them. */
    g_hash_table_iter_init(&it, present);
    while (g_hash_table_iter_next(&it, &name, NULL))
        if (!pnv_scope_pid(name, strlen(name), &(pid_t){0}))
            add(w, name);
    g_hash_table_iter_init(&it, present);
    while (g_hash_table_iter_next(&it, &name, NULL))
        probe(w, name, FALSE);
    g_hash_table_iter_init(&it, present);
    while (g_hash_table_iter_next(&it, &name, NULL))
        add(w, name);
}

static void close_slice(PnvAppWatch *w)
{
    g_clear_handle_id(&w->source, g_source_remove);
    g_clear_handle_id(&w->settle, g_source_remove);
    g_hash_table_remove_all(w->pending);
    if (w->inotify >= 0)
        close(w->inotify);
    if (w->slice >= 0)
        close(w->slice);
    w->inotify = w->slice = -1;
}

static gboolean open_slice(PnvAppWatch *w);

static gboolean retry(gpointer data)
{
    PnvAppWatch *w = data;

    if (!open_slice(w))
        return G_SOURCE_CONTINUE;
    w->retry = 0;
    if (!w->capped && w->slice >= 0)
        unsure(w, FALSE);
    return G_SOURCE_REMOVE;
}

static void lost(PnvAppWatch *w)
{
    GHashTableIter it;
    gpointer name;
    g_autoptr(GPtrArray) all = g_ptr_array_new_with_free_func(g_free);

    close_slice(w);
    for (guint k = 0; k < KINDS; k++) {
        g_hash_table_iter_init(&it, w->kinds[k].units);
        while (g_hash_table_iter_next(&it, &name, NULL))
            g_ptr_array_add(all, g_strdup(name));
    }
    g_hash_table_iter_init(&it, w->classified);
    while (g_hash_table_iter_next(&it, &name, NULL))
        if (!g_ptr_array_find_with_equal_func(all, name, g_str_equal, NULL))
            g_ptr_array_add(all, g_strdup(name));
    for (guint i = 0; i < all->len; i++)
        drop(w, all->pdata[i]);
    g_hash_table_remove_all(w->moved);
    if (!w->retry)
        w->retry = g_timeout_add_seconds(RETRY_S, retry, w);
    unsure(w, TRUE);
}

static gboolean events(int fd, GIOCondition condition G_GNUC_UNUSED, gpointer data)
{
    PnvAppWatch *w = data;
    char buffer[16384] __attribute__((aligned(__alignof__(struct inotify_event))));
    ssize_t n = read(fd, buffer, sizeof buffer);

    if (n <= 0)
        return G_SOURCE_CONTINUE;
    for (char *at = buffer; at < buffer + n;) {
        const struct inotify_event *e = (const struct inotify_event *)at;
        at += sizeof *e + e->len;
        if (e->len && (e->mask & IN_CREATE))
            probe(w, e->name, TRUE);
    }
    for (char *at = buffer; at < buffer + n;) {
        const struct inotify_event *e = (const struct inotify_event *)at;
        at += sizeof *e + e->len;
        if (e->mask & IN_Q_OVERFLOW) {
            rescan(w);
        } else if (e->mask & (IN_DELETE_SELF | IN_IGNORED)) {
            w->source = 0;
            lost(w);
            return G_SOURCE_REMOVE;
        } else if (e->len && (e->mask & (IN_CREATE | IN_MOVED_TO))) {
            add(w, e->name);
        } else if (e->len && (e->mask & (IN_DELETE | IN_MOVED_FROM))) {
            drop(w, e->name);
        }
    }
    return G_SOURCE_CONTINUE;
}

static void classify_manager(PnvAppWatch *w, int manager)
{
    g_autofree char *set = set_name("fcls4", w->session->uuid);
    g_autoptr(GString) script = g_string_new(NULL);
    struct stat st;

    g_string_append_printf(script, "flush set inet plasma_nm_vpn %s\n", set);
    for (const char *const *n = (const char *const[]){"session.slice", "background.slice", "init.scope", NULL}; *n; n++)
        if (fstatat(manager, *n, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode))
            g_string_append_printf(script, "add element inet plasma_nm_vpn %s { %" G_GUINT64_FORMAT " }\n", set,
                                   (guint64)st.st_ino);
    nft(w->session, script->str);
}

/* user.slice/user-<uid>.slice/user@<uid>.service/app.slice, each a directory and no link. */
static gboolean open_slice(PnvAppWatch *w)
{
    g_autofree char *user = g_strdup_printf("user-%u.slice", (guint)w->uid);
    g_autofree char *manager = g_strdup_printf("user@%u.service", (guint)w->uid);
    g_autofree char *proc = NULL;
    const char *parts[] = {"user.slice", user, manager, "app.slice"};
    int fd = open("/sys/fs/cgroup", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);

    for (gsize i = 0; fd >= 0 && i < G_N_ELEMENTS(parts); i++) {
        int next;
        /* In user@<uid>.service: its other children are not forced (11.11), the app.slice's units are classified
         * one by one. */
        if (w->forced && i == G_N_ELEMENTS(parts) - 1)
            classify_manager(w, fd);
        next = openat(fd, parts[i], O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(fd);
        fd = next;
    }
    if (fd < 0)
        return FALSE;
    w->slice = fd;
    w->inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    proc = g_strdup_printf("/proc/self/fd/%d", fd);
    if (w->inotify < 0 || inotify_add_watch(w->inotify, proc, EVENTS) < 0) {
        close_slice(w);
        return FALSE;
    }
    w->source = g_unix_fd_add(w->inotify, G_IO_IN, events, w);
    rescan(w);
#ifdef PNV_TEST_HOOKS
    /* apps-error: the watcher stops after its first scan, as on an error, and is not opened again (11.12). */
    if (pnv_test_hook(w->session, "apps-error")) {
        pnv_message(w->session, "test hook: the watcher stops");
        close_slice(w);
        unsure(w, TRUE);
        return TRUE;
    }
#endif
    pnv_message(w->session, "applications: following %u in the app.slice of uid %u",
                entries(w, FORCED) + entries(w, DIRECT), (guint)w->uid);
    return TRUE;
}

void pnv_app_watch_free(PnvAppWatch *w)
{
    if (!w)
        return;
    g_clear_handle_id(&w->retry, g_source_remove);
    close_slice(w);
    for (guint k = 0; k < KINDS; k++) {
        g_hash_table_unref(w->kinds[k].units);
        g_ptr_array_unref(w->kinds[k].escaped);
        g_ptr_array_unref(w->kinds[k].service);
        g_ptr_array_unref(w->kinds[k].flatpak);
        g_ptr_array_unref(w->kinds[k].ids);
    }
    g_ptr_array_unref(w->unfollowed);
    g_ptr_array_unref(w->newly_direct);
    for (guint k = 0; k < KINDS; k++)
        g_ptr_array_unref(w->listed[k]);
    g_hash_table_unref(w->moved_id);
    g_clear_handle_id(&w->status_timer, g_source_remove);
    g_free(w->status_line);
    g_free(w->unfollowed_line);
    g_free(w->newly_direct_line);
    g_hash_table_unref(w->classified);
    g_hash_table_unref(w->moved);
    g_hash_table_unref(w->pending);
    g_free(w->manager);
    g_free(w);
}

const char *pnv_app_watch_unfollowed(const PnvAppWatch *w)
{
    return w ? w->unfollowed_line : NULL;
}

const char *pnv_app_watch_newly_direct(const PnvAppWatch *w)
{
    return w ? w->newly_direct_line : NULL;
}

const char *pnv_app_watch_status(const PnvAppWatch *w)
{
    return w ? w->status_line : NULL;
}

gboolean pnv_app_watch_direct(const PnvAppWatch *w)
{
    return w && entries(w, DIRECT) > 0;
}

void pnv_apps_remove(const char *uuid)
{
    g_autoptr(GString) script = g_string_new(NULL);
    struct nft_ctx *ctx;

    g_return_if_fail(pnv_uuid_valid(uuid));
    for (const char *const *k = (const char *const[]){"apps", "forced", "fcls5", "fcls4", NULL}; *k; k++) {
        g_autofree char *set = set_name(*k, uuid);
        g_string_append_printf(script, "destroy set inet plasma_nm_vpn %s\n", set);
    }
    ctx = nft_ctx_new(NFT_CTX_DEFAULT);
    nft_ctx_buffer_error(ctx);
    nft_run_cmd_from_buffer(ctx, script->str);
    nft_ctx_free(ctx);
}

static void apps_cleanup(PnvSession *s)
{
    g_clear_pointer(&s->apps, pnv_app_watch_free);
    pnv_apps_remove(s->uuid);
}

/* The one user of connection.permissions, or FALSE: no permissions (for all users) or several. */
gboolean pnv_session_owner(PnvSession *s, uid_t *uid)
{
    NMSettingConnection *c = nm_connection_get_setting_connection(s->connection);
    const char *type = NULL, *item = NULL;
    struct passwd pw, *found = NULL;
    char buffer[4096];

    if (!c || nm_setting_connection_get_num_permissions(c) != 1 ||
        !nm_setting_connection_get_permission(c, 0, &type, &item, NULL) || g_strcmp0(type, "user") != 0 || !item ||
        getpwnam_r(item, &pw, buffer, sizeof buffer, &found) != 0 || !found)
        return FALSE;
    *uid = found->pw_uid;
    return TRUE;
}

void pnv_session_apps_start(PnvSession *s)
{
    const GPtrArray *lists[KINDS] = {[FORCED] = s->forced_wanted ? s->profile->proxied_apps : NULL,
                                     [DIRECT] = s->profile->direct_apps};
    const char *const prefixes[KINDS] = {[FORCED] = "forced", [DIRECT] = "apps"};
    g_autoptr(GString) script = g_string_new("add table inet plasma_nm_vpn\n");
    PnvAppWatch *w;
    uid_t uid;

    if (s->apps || ((!lists[FORCED] || !lists[FORCED]->len) && (!lists[DIRECT] || !lists[DIRECT]->len)))
        return;
    /* The forced applications' owner was checked at Connect (pnv_session_forced_check); the direct ones are only
     * ignored on a connection for all users, as in 0.4.0. */
    if (!pnv_session_owner(s, &uid)) {
        pnv_warning(s, "applications: ignored, the connection is not for one user alone");
        s->apps_banner = PNV_BANNER_APPS_SHARED;
        return;
    }
    for (guint k = 0; k < KINDS; k++) {
        g_autofree char *set = set_name(prefixes[k], s->uuid);
        g_string_append_printf(script,
                               "add set inet plasma_nm_vpn %1$s { type cgroupsv2; size %2$u; }\n"
                               "flush set inet plasma_nm_vpn %1$s\n",
                               set, PNV_APPS_CAP);
    }
    if (s->forced_wanted)
        for (const char *const *k = (const char *const[]){"fcls5", "fcls4", NULL}; *k; k++) {
            g_autofree char *set = set_name(*k, s->uuid);
            g_string_append_printf(script,
                                   "add set inet plasma_nm_vpn %1$s { type cgroupsv2; size %2$u; }\n"
                                   "flush set inet plasma_nm_vpn %1$s\n",
                                   set, CLASSIFIED_CAP);
        }
    if (!nft(s, script->str))
        return;
    w = g_new0(PnvAppWatch, 1);
    w->session = s;
    w->uid = uid;
    w->slice = w->inotify = -1;
    w->forced = s->forced_wanted;
    w->classified = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    w->moved = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    w->moved_id = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    w->unfollowed = g_ptr_array_new_with_free_func(g_free);
    w->newly_direct = g_ptr_array_new_with_free_func(g_free);
    w->pending = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, pending_free);
    w->manager = g_strdup_printf("/user.slice/user-%1$u.slice/user@%1$u.service", (guint)uid);
    for (guint k = 0; k < KINDS; k++) {
        w->kinds[k].set = prefixes[k];
        w->kinds[k].units = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        w->kinds[k].escaped = g_ptr_array_new_with_free_func(g_free);
        w->kinds[k].service = g_ptr_array_new_with_free_func(g_free);
        w->kinds[k].flatpak = g_ptr_array_new_with_free_func(g_free);
        w->kinds[k].ids = g_ptr_array_new_with_free_func(g_free);
        w->listed[k] = g_ptr_array_new_with_free_func(g_free);
        for (guint i = 0; lists[k] && i < lists[k]->len; i++) {
            const char *id = lists[k]->pdata[i];
            g_ptr_array_add(w->listed[k], g_strdup(id));
            if (g_str_has_prefix(id, PNV_FLATPAK)) {
                g_ptr_array_add(w->kinds[k].flatpak, g_strdup(id + strlen(PNV_FLATPAK)));
                continue;
            }
            /* Other browsers move into Chromium's own scope name too (Opera, Brave, Edge, Yandex Browser): a direct
             * list never takes a shared name's scope (0.5.1, 12.11). */
            if (k == DIRECT && pnv_app_shared(id)) {
                g_ptr_array_add(w->kinds[k].service, pnv_app_escape(id));
            } else {
                g_ptr_array_add(w->kinds[k].escaped, pnv_app_escape(id));
                g_ptr_array_add(w->kinds[k].ids, g_strdup(id));
            }
            for (const char *const *a = pnv_app_aliases(id, k == DIRECT, PNV_SCHEMA_VERSION); *a; a++) {
                g_ptr_array_add(w->kinds[k].escaped, pnv_app_escape(*a));
                g_ptr_array_add(w->kinds[k].ids, g_strdup(id));
            }
        }
    }
    /* A profile or lists older than an alias may now name one application both ways: forced wins (12.11). */
    for (guint i = 0; lists[FORCED] && i < lists[FORCED]->len; i++)
        for (guint j = 0; lists[DIRECT] && j < lists[DIRECT]->len; j++)
            if (pnv_app_same(lists[FORCED]->pdata[i], lists[DIRECT]->pdata[j], PNV_SCHEMA_VERSION))
                pnv_message(s, "applications: %s and %s are one application; it goes through the VPN",
                            (char *)lists[FORCED]->pdata[i], (char *)lists[DIRECT]->pdata[j]);
    s->apps = w;
    pnv_session_add_cleanup(s, "applications", apps_cleanup);
    status_changed(w);
    /* Known not to be followed (12.6): said in the banner (12.13). */
    for (guint i = 0; lists[FORCED] && i < lists[FORCED]->len; i++)
        if (!pnv_app_followed(lists[FORCED]->pdata[i]))
            name_in(w, w->unfollowed, lists[FORCED]->pdata[i]);
#ifdef PNV_TEST_HOOKS
    /* apps-delay: the first scan waits, as for a slice not there yet (11.12). */
    if (pnv_test_hook(s, "apps-delay")) {
        pnv_message(s, "test hook: the watcher's first scan waits %u s", RETRY_S);
        w->retry = g_timeout_add_seconds(RETRY_S, retry, w);
        unsure(w, TRUE);
        return;
    }
#endif
    if (!open_slice(w)) {
        unsure(w, TRUE);
        pnv_message(s, "applications: uid %u has no app.slice yet, looking again every %u s", (guint)uid, RETRY_S);
        w->retry = g_timeout_add_seconds(RETRY_S, retry, w);
    }
}
