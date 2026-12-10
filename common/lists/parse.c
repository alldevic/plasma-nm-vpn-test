/* SPDX-License-Identifier: MIT */
/* The list parsers (9.11): strict and bounded, for data fetched from a third party. */
#include <arpa/inet.h>
#include <json-glib/json-glib.h>
#include <libpsl.h>
#include <string.h>

#include "pnv-lists.h"

G_DEFINE_QUARK(pnv-lists-error-quark, pnv_lists_error)

#define MAX_LINE 300
#define MAX_ENTRIES 8000000

static const PnvListSource sources[] = {
    /* "All except Russian sites": the Russian IPs; .ru, .su and .рф are the mode's own. */
    {"ru", NULL, "geoip.dat", "RU", TRUE},
    /* "Only blocked sites": the full blocked domains and the blocked IPs. */
    {"blocked", "ru-blocked-all.txt", "ru-blocked.dat", "RU-BLOCKED", FALSE},
    /* Telegram's own networks, which the lists dialog copies into a list (12.13b): not a mode's. */
    {"telegram", NULL, NULL, NULL, FALSE, "https://core.telegram.org/resources/cidr.txt"},
    {NULL},
};

const PnvListSource *pnv_lists_sources(void)
{
    return sources;
}

const PnvListSource *pnv_lists_source(const char *name)
{
    for (const PnvListSource *s = sources; s->name; s++)
        if (g_strcmp0(s->name, name) == 0)
            return s;
    return NULL;
}

PnvRuleList *pnv_rule_list_new(void)
{
    PnvRuleList *list = g_new0(PnvRuleList, 1);

    list->domains = g_ptr_array_new_with_free_func(g_free);
    list->v4 = g_array_new(FALSE, FALSE, sizeof(PnvCidr4));
    list->v6 = g_array_new(FALSE, FALSE, sizeof(PnvCidr6));
    return list;
}

void pnv_rule_list_free(PnvRuleList *list)
{
    if (!list)
        return;
    g_ptr_array_unref(list->domains);
    g_array_unref(list->v4);
    g_array_unref(list->v6);
    g_free(list);
}

static gboolean fail(GError **error, const char *fmt, ...) G_GNUC_PRINTF(2, 3);

static gboolean fail(GError **error, const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    if (error)
        *error = g_error_new_valist(PNV_LISTS_ERROR, 0, fmt, args);
    va_end(args);
    return FALSE;
}

static psl_ctx_t *psl(void)
{
    static psl_ctx_t *ctx;

    /* The system's list (publicsuffix), else the one built into libpsl. */
    if (!ctx)
        ctx = psl_latest(NULL);
    return ctx ? ctx : (psl_ctx_t *)psl_builtin();
}

/* Two labels or more of [a-z0-9-], none longer than 63 or starting or ending with '-', 253 at most. */
static gboolean valid_name(const char *name)
{
    gsize length = strlen(name), label = 0;
    guint labels = 1;

    if (length == 0 || length > 253 || name[0] == '.' || name[length - 1] == '.')
        return FALSE;
    for (gsize i = 0; i < length; i++) {
        char c = name[i];
        if (c == '.') {
            if (label == 0 || name[i - 1] == '-')
                return FALSE;
            labels++;
            label = 0;
            continue;
        }
        if (!(g_ascii_islower(c) || g_ascii_isdigit(c) || c == '-') || (c == '-' && label == 0) || ++label > 63)
            return FALSE;
    }
    return labels >= 2 && name[length - 1] != '-';
}

static int compare_strings(gconstpointer a, gconstpointer b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

gboolean pnv_lists_parse_domains(const char *text, gsize length, gboolean direct, PnvRuleList *out, GError **error)
{
    gsize line_no = 0;

    for (const char *p = text, *end = text + length; p < end;) {
        const char *eol = memchr(p, '\n', end - p);
        gsize n = (eol ? eol : end) - p;
        g_autofree char *line = NULL, *ascii = NULL;
        const char *name;

        line_no++;
        if (n > MAX_LINE)
            return fail(error, "line %zu is longer than %d bytes", line_no, MAX_LINE);
        line = g_strndup(p, n);
        p = eol ? eol + 1 : end;
        g_strstrip(line);
        if (!*line || *line == '#')
            continue;
        if (strlen(line) != strnlen(line, n) || !g_utf8_validate(line, -1, NULL))
            return fail(error, "line %zu is not UTF-8 text", line_no);
        if (g_str_has_prefix(line, "regexp:") || g_str_has_prefix(line, "keyword:")) {
            out->skipped++;
            continue;
        }
        if (g_str_has_prefix(line, "domain:"))
            name = line + 7;
        else if (g_str_has_prefix(line, "full:") && !direct)
            name = line + 5; /* kept as a suffix: broader only sends more through the tunnel */
        else if (g_str_has_prefix(line, "full:"))
            return fail(error, "line %zu is an exact name, which a direct list does not take", line_no);
        else
            return fail(error, "line %zu is not a domain entry", line_no);
        /* An attribute (@ads) after the name: not used by these lists. */
        if (strpbrk(name, " \t:@"))
            return fail(error, "line %zu has more than a name", line_no);
        if (!g_str_is_ascii(name)) {
            ascii = g_hostname_to_ascii(name);
            if (!ascii)
                return fail(error, "line %zu is not a valid international name", line_no);
            out->idn++;
            name = ascii;
        }
        if (!valid_name(name))
            return fail(error, "line %zu is not a name of two labels or more", line_no);
        if (direct && psl_is_public_suffix2(psl(), name, PSL_TYPE_ANY | PSL_TYPE_NO_STAR_RULE))
            return fail(error, "line %zu is a public suffix", line_no);
        if (out->domains->len >= MAX_ENTRIES)
            return fail(error, "more than %d entries", MAX_ENTRIES);
        g_ptr_array_add(out->domains, g_strdup(name));
    }
    g_ptr_array_sort(out->domains, compare_strings);
    for (guint i = 1; i < out->domains->len;)
        if (strcmp(out->domains->pdata[i - 1], out->domains->pdata[i]) == 0)
            g_ptr_array_remove_index(out->domains, i);
        else
            i++;
    return TRUE;
}

/* Protobuf, as far as GeoIPList needs: varints and length-delimited fields. */
typedef struct {
    const guint8 *p, *end;
} Reader;

static gboolean varint(Reader *r, guint64 *out)
{
    *out = 0;
    for (guint shift = 0; shift < 64; shift += 7) {
        if (r->p >= r->end)
            return FALSE;
        guint8 b = *r->p++;
        *out |= (guint64)(b & 0x7f) << shift;
        if (!(b & 0x80))
            return TRUE;
    }
    return FALSE;
}

/* The next field: its number, and its payload for length-delimited ones or its value for varints. */
static gboolean field(Reader *r, guint *number, Reader *payload, guint64 *value)
{
    guint64 key, length;

    if (!varint(r, &key) || key >> 3 == 0 || key >> 3 > G_MAXUINT)
        return FALSE;
    *number = key >> 3;
    switch (key & 7) {
    case 0:
        payload->p = payload->end = NULL;
        return varint(r, value);
    case 2:
        if (!varint(r, &length) || length > (guint64)(r->end - r->p))
            return FALSE;
        payload->p = r->p;
        payload->end = r->p + length;
        r->p += length;
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean cidr(Reader *r, PnvRuleList *out)
{
    Reader ip = {0}, payload;
    guint64 prefix = G_MAXUINT64, value;
    guint number;

    while (r->p < r->end) {
        if (!field(r, &number, &payload, &value))
            return FALSE;
        if (number == 1 && payload.p)
            ip = payload;
        else if (number == 2 && !payload.p)
            prefix = value;
    }
    if (ip.end - ip.p == 4 && prefix <= 32) {
        PnvCidr4 c = {.prefix = prefix};
        guint32 address;
        memcpy(&address, ip.p, 4);
        c.address = ntohl(address) & (prefix ? ~0u << (32 - prefix) : 0);
        g_array_append_val(out->v4, c);
        return TRUE;
    }
    if (ip.end - ip.p == 16 && prefix <= 128) {
        PnvCidr6 c = {.prefix = prefix};
        memcpy(c.address, ip.p, 16);
        for (guint bit = prefix; bit < 128; bit++)
            c.address[bit / 8] &= ~(0x80 >> (bit % 8));
        g_array_append_val(out->v6, c);
        return TRUE;
    }
    return FALSE;
}

gboolean pnv_lists_parse_geoip(const guint8 *data, gsize length, const char *code, PnvRuleList *out, GError **error)
{
    Reader list = {data, data + length}, entry;
    guint64 value;
    guint number, found = 0;

    while (list.p < list.end) {
        if (!field(&list, &number, &entry, &value))
            return fail(error, "the geoip file is not a GeoIPList");
        if (number != 1 || !entry.p)
            continue;
        Reader e = entry, payload;
        gboolean match = FALSE;
        /* The code first: CIDRs are parsed only for the wanted entry. */
        while (e.p < e.end) {
            if (!field(&e, &number, &payload, &value))
                return fail(error, "the geoip file has a malformed entry");
            if (number == 1 && payload.p)
                match = (gsize)(payload.end - payload.p) == strlen(code) &&
                        g_ascii_strncasecmp((const char *)payload.p, code, strlen(code)) == 0;
            if (number == 3 && !payload.p && value)
                return fail(error, "the geoip entry %s is a reverse match", code);
        }
        if (!match)
            continue;
        if (found++)
            return fail(error, "the geoip file has entry %s twice", code);
        e = entry;
        while (e.p < e.end) {
            if (!field(&e, &number, &payload, &value))
                return fail(error, "the geoip file has a malformed entry");
            if (number == 2 && payload.p && !cidr(&payload, out))
                return fail(error, "the geoip entry %s has a malformed prefix", code);
            if (out->v4->len + out->v6->len > MAX_ENTRIES)
                return fail(error, "more than %d entries", MAX_ENTRIES);
        }
    }
    if (!found)
        return fail(error, "the geoip file has no entry %s", code);
    return TRUE;
}

gboolean pnv_lists_parse_sha256sum(const char *text, gsize length, char out[65], GError **error)
{
    if (length < 64)
        return fail(error, "the sha256sum file is too short");
    for (int i = 0; i < 64; i++) {
        if (!g_ascii_isxdigit(text[i]))
            return fail(error, "the sha256sum file does not start with 64 hex digits");
        out[i] = g_ascii_tolower(text[i]);
    }
    out[64] = '\0';
    if (length > 64 && !g_ascii_isspace(text[64]))
        return fail(error, "the sha256sum file has more than 64 hex digits");
    return TRUE;
}

gboolean pnv_lists_parse_release(const char *text, gsize length, const char *asset, gint64 *published, char sha256[65],
                                 GError **error)
{
    g_autoptr(JsonParser) parser = json_parser_new();
    g_autoptr(GDateTime) when = NULL;
    JsonObject *root;
    JsonArray *assets;
    const char *date;

    if (length > (1u << 20) || !json_parser_load_from_data(parser, text, length, NULL) ||
        !JSON_NODE_HOLDS_OBJECT(json_parser_get_root(parser)))
        return fail(error, "the release is not a JSON object");
    root = json_node_get_object(json_parser_get_root(parser));
    date = json_object_get_string_member_with_default(root, "published_at", NULL);
    if (!date || !(when = g_date_time_new_from_iso8601(date, NULL)))
        return fail(error, "the release has no publication date");
    *published = g_date_time_to_unix(when);
    if (!asset)
        return TRUE;
    assets = json_object_get_array_member(root, "assets");
    for (guint i = 0; assets && i < json_array_get_length(assets); i++) {
        JsonNode *node = json_array_get_element(assets, i);
        JsonObject *a = JSON_NODE_HOLDS_OBJECT(node) ? json_node_get_object(node) : NULL;
        const char *digest = a ? json_object_get_string_member_with_default(a, "digest", NULL) : NULL;

        if (!a || g_strcmp0(json_object_get_string_member_with_default(a, "name", NULL), asset) != 0)
            continue;
        if (!digest || !g_str_has_prefix(digest, "sha256:"))
            return fail(error, "the release has no sha256 for %s", asset);
        return pnv_lists_parse_sha256sum(digest + 7, strlen(digest + 7), sha256, error);
    }
    return fail(error, "the release has no asset %s", asset);
}
