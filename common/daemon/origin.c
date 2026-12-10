/* SPDX-License-Identifier: MIT */
/* Where a new scope's process came from (12.11, design.md, "Decided for 0.6.0", "Following the move"). An application
 * that moves itself into a scope of its own (app-<name>-<pid>.scope) leaves the unit Plasma started it in, and the
 * scope inherits that unit's kind. systemd moves the process right after it makes the scope's directory, so the
 * watcher often reads it too late (12.11: Chrome in 1 of 3 launches, Opera in none); its children are still in the
 * unit then (in every launch of 12.11's), or its parent is (a launcher script that waits). Only /proc's
 * world-readable files: the daemon runs with NetworkManager's capabilities, without CAP_SYS_PTRACE. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/pidfd.h>
#include <unistd.h>

#include "pnv-apps.h"

gboolean pnv_scope_pid(const char *name, gsize length, pid_t *pid)
{
    const char *end = name + length - 6, *at = end;
    guint64 n = 0;

    /* Flatpak's tail is a random instance, not a pid (12.7). */
    if (length < 12 || memcmp(name, "app-", 4) != 0 || memcmp(end, ".scope", 6) != 0 ||
        (length >= 12 && memcmp(name, "app-flatpak-", 12) == 0))
        return FALSE;
    while (at > name + 4 && g_ascii_isdigit(at[-1]))
        at--;
    if (at == end || at[-1] != '-' || at - 1 <= name + 4 || *at == '0' || end - at > 10)
        return FALSE;
    for (const char *c = at; c < end; c++)
        n = n * 10 + (guint64)(*c - '0');
    if (n > G_MAXINT32)
        return FALSE;
    *pid = (pid_t)n;
    return TRUE;
}

static gboolean read_file(int dir, const char *path, char *buffer, gsize size)
{
    int fd = openat(dir, path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    ssize_t n;

    if (fd < 0)
        return FALSE;
    n = read(fd, buffer, size - 1);
    close(fd);
    if (n <= 0)
        return FALSE;
    buffer[n] = '\0';
    return TRUE;
}

/* A process's unit in the owner's app.slice; "" for the manager's own processes (init.scope); else NULL. */
static char *unit_of(const PnvOrigin *o, pid_t pid)
{
    g_autofree char *path = g_strdup_printf("/proc/%d/cgroup", (int)pid);
    char buffer[1024], *line;

    if (pid <= 0 || !read_file(AT_FDCWD, path, buffer, sizeof buffer) || !g_str_has_prefix(buffer, "0::") ||
        !g_str_has_prefix(buffer + 3, o->manager))
        return NULL;
    line = buffer + 3 + strlen(o->manager);
    line[strcspn(line, "\n")] = '\0';
    if (g_str_equal(line, "/init.scope"))
        return g_strdup("");
    if (!g_str_has_prefix(line, "/app.slice/") || !line[11] || strchr(line + 11, '/'))
        return NULL;
    return g_strdup(line + 11);
}

static pid_t ppid_of(pid_t pid)
{
    g_autofree char *path = g_strdup_printf("/proc/%d/stat", (int)pid);
    char buffer[1024], *end;
    int ppid;

    /* The name in parentheses may hold anything: the fields start after its last ')'. */
    if (!read_file(AT_FDCWD, path, buffer, sizeof buffer) || !(end = strrchr(buffer, ')')) ||
        sscanf(end + 1, " %*c %d", &ppid) != 1)
        return 0;
    return ppid;
}

static gboolean followed(const PnvOrigin *o, const char *unit)
{
    return unit && *unit && o->followed && g_strv_contains((const char *const *)o->followed, unit);
}

/* Whether a unit's cgroup.procs holds a process for which test holds. */
static gboolean any_process(int slice, const char *unit, gboolean (*test)(pid_t, pid_t), pid_t pid)
{
    g_autofree char *path = g_strdup_printf("%s/cgroup.procs", unit);
    g_autofree char *buffer = g_malloc(65536);
    g_auto(GStrv) pids = NULL;

    if (!read_file(slice, path, buffer, 65536))
        return FALSE;
    pids = g_strsplit(buffer, "\n", -1);
    for (char **p = pids; *p; p++)
        if (**p && test(atoi(*p), pid))
            return TRUE;
    return FALSE;
}

static gboolean same(pid_t a, pid_t b)
{
    return a == b;
}

static gboolean child(pid_t a, pid_t parent)
{
    return ppid_of(a) == parent;
}

gboolean pnv_scope_holds(int slice, const char *scope, pid_t pid)
{
    return any_process(slice, scope, same, pid);
}

gboolean pnv_origin_alive(int pidfd)
{
    return poll(&(struct pollfd){.fd = pidfd, .events = POLLIN}, 1, 0) == 0;
}

gboolean pnv_origin_find(PnvOrigin *o, int slice, const char *scope)
{
    g_autofree char *unit = NULL, *parent = NULL;
    pid_t pid;
    int pidfd;

    if (!pnv_scope_pid(scope, strlen(scope), &pid) || (pidfd = pidfd_open(pid, 0)) < 0)
        return FALSE;
    unit = unit_of(o, pid);
    parent = unit_of(o, ppid_of(pid));
    o->inside = g_strcmp0(unit, scope) == 0;
    if (!followed(o, unit))
        g_clear_pointer(&unit, g_free);
    /* Moved already: the unit its children stayed in, else its parent's. */
    for (guint i = 0; o->inside && !unit && o->followed && o->followed[i]; i++)
        if (any_process(slice, o->followed[i], child, pid))
            unit = g_strdup(o->followed[i]);
    if (o->inside && !unit && followed(o, parent))
        unit = g_strdup(parent);
    /* Started by the manager: the unit's own process, the executable Plasma started for it, not one it launched in
     * turn (the owner's rule for direct, 12.10). */
    o->main = parent && !*parent;
    if (!pnv_origin_alive(pidfd))
        g_clear_pointer(&unit, g_free);
    o->pid = pid;
    o->pidfd = -1;
    if (unit && !o->inside)
        o->pidfd = pidfd;
    else
        close(pidfd);
    g_free(o->unit);
    o->unit = g_steal_pointer(&unit);
    return o->unit != NULL;
}
