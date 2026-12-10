/* SPDX-License-Identifier: MIT */
/* appmatch (10.19): a unit name a user's processes chose, against a listed desktop id or Flatpak id (12.12); the pid a
 * scope's name ends with (12.11). The input is the id, a NUL, then the unit name. */
#include <string.h>

#include "pnv-apps.h"

int LLVMFuzzerTestOneInput(const guint8 *bytes, size_t size);

int LLVMFuzzerTestOneInput(const guint8 *bytes, size_t size)
{
    const guint8 *nul = memchr(bytes, 0, size);
    g_autofree char *id = NULL, *escaped = NULL;
    const char *unit;
    gsize length;
    pid_t pid = 0;

    if (!nul)
        return 0;
    id = g_strndup((const char *)bytes, nul - bytes);
    escaped = pnv_app_escape(id);
    g_assert(!strchr(escaped, '-'));
    unit = (const char *)nul + 1;
    length = size - (nul - bytes) - 1;
    if (pnv_app_unit_matches(unit, length, escaped))
        g_assert(length > 4 + strlen(escaped) && memcmp(unit, "app-", 4) == 0);
    if (pnv_flatpak_unit_matches(unit, length, id))
        g_assert(length > 12 + strlen(id) + 7 && memcmp(unit, "app-flatpak-", 12) == 0 &&
                 g_ascii_isdigit(unit[length - 7]));
    if (pnv_scope_pid(unit, length, &pid))
        g_assert(pid > 0 && length > 12 && memcmp(unit, "app-", 4) == 0 &&
                 memcmp(unit + length - 6, ".scope", 6) == 0 && memcmp(unit, "app-flatpak-", 12) != 0);
    return 0;
}
