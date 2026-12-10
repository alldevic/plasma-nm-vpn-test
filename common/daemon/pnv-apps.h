/* SPDX-License-Identifier: MIT */
/* Applications that go directly (10.19, design.md, "Decided for 0.4.0", "Applications"): the units Plasma and
 * systemd start them in under the owner's app.slice, matched by the escaped desktop id, byte for byte, never
 * unescaped. The matcher is pure, for the watcher, the unit tests and the fuzz target. */
#ifndef PNV_APPS_H
#define PNV_APPS_H

#include <glib.h>
#include <sys/types.h>

#include "pnv-profile.h"

/* A desktop id as systemd writes it into a unit name: '-' as \x2d (pnv_parse_app_list allows no other character
 * systemd escapes). */
char *pnv_app_escape(const char *desktop_id);
/* app-<escaped>@<instance>.service (KIO's, autostart's) or app-<escaped>-<digits>.scope. */
gboolean pnv_app_unit_matches(const char *unit, gsize length, const char *escaped);

/* app-flatpak-<app id>-<instance>.scope, the id as Flatpak writes it (unescaped), the instance digits only (12.12):
 * a Flatpak application's scopes, its zypak sandboxes' too. */
gboolean pnv_flatpak_unit_matches(const char *unit, gsize length, const char *app_id);

/* A new scope's origin (12.11, origin.c). manager: the owner's user@<uid>.service as /proc/<pid>/cgroup names it;
 * followed: the units of the owner's app.slice that have a kind. Found: unit, the one the scope's process came from;
 * main, the process is the one the manager started for it; inside, the process is in the scope already, else
 * pidfd pins it until it is (-1 when inside). */
typedef struct {
    const char *manager;
    char **followed;
    char *unit;
    gboolean main, inside;
    pid_t pid;
    int pidfd;
} PnvOrigin;

/* app-<name>-<pid>.scope, not Flatpak's: its pid. */
gboolean pnv_scope_pid(const char *name, gsize length, pid_t *pid);
gboolean pnv_origin_find(PnvOrigin *origin, int slice, const char *scope);
gboolean pnv_origin_alive(int pidfd);
gboolean pnv_scope_holds(int slice, const char *scope, pid_t pid);

#endif
