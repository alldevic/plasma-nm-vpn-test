/* SPDX-License-Identifier: MIT */
/* The user's lists file as an import reads it (10.13): a file from another machine or another person, so nothing
 * in it is taken that the lists dialog would not take. */
#include <string.h>

#include "pnv-profile.h"

#define MAX_DEPTH 4

void pnv_user_lists_verdict_clear(PnvUserListsVerdict *verdict)
{
    pnv_problem_clear(&verdict->problem);
}

static void user_list_free(gpointer data)
{
    PnvUserList *list = data;

    g_free(list->name);
    g_strfreev(list->domains);
    g_strfreev(list->subnets);
    g_strfreev(list->apps);
    g_free(list);
}

static GPtrArray *refuse(PnvUserListsVerdict *verdict, PnvUserListsError error, guint list)
{
    verdict->error = error;
    verdict->list = list;
    return NULL;
}

/* Brackets outside strings, counted before a parser sees them. */
static gboolean shallow(const char *text, gsize length)
{
    guint depth = 0;
    gboolean string = FALSE;

    for (gsize i = 0; i < length; i++) {
        char c = text[i];
        if (string) {
            if (c == '\\')
                i++;
            else if (c == '"')
                string = FALSE;
        } else if (c == '"') {
            string = TRUE;
        } else if (c == '[' || c == '{') {
            if (++depth > MAX_DEPTH)
                return FALSE;
        } else if ((c == ']' || c == '}') && depth) {
            depth--;
        }
    }
    return TRUE;
}

static const char *string_member(JsonObject *object, const char *name)
{
    JsonNode *node = object ? json_object_get_member(object, name) : NULL;

    return node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING
               ? json_node_get_string(node)
               : NULL;
}

static gboolean only_members(JsonObject *object, const char *const *allowed)
{
    g_autoptr(GList) members = json_object_get_members(object);

    for (GList *m = members; m; m = m->next)
        if (!g_strv_contains(allowed, m->data))
            return FALSE;
    return TRUE;
}

/* An array of strings without separators, which the dialog shows one a line and the validators split at commas. */
static GStrv entries(JsonNode *node)
{
    g_autoptr(GStrvBuilder) out = g_strv_builder_new();
    JsonArray *array;

    if (!node)
        return g_strv_builder_end(out);
    if (!JSON_NODE_HOLDS_ARRAY(node))
        return NULL;
    array = json_node_get_array(node);
    for (guint i = 0; i < json_array_get_length(array); i++) {
        JsonNode *item = json_array_get_element(array, i);
        const char *s;
        if (!JSON_NODE_HOLDS_VALUE(item) || json_node_get_value_type(item) != G_TYPE_STRING)
            return NULL;
        s = json_node_get_string(item);
        if (!*s || strpbrk(s, ", \t\r\n"))
            return NULL;
        g_strv_builder_add(out, s);
    }
    return g_strv_builder_end(out);
}

static gboolean valid_entries(const char *key, GStrv items, PnvProblem *problem)
{
    g_autofree char *value = g_strjoinv(", ", items);

    return pnv_check_field(PNV_SERVICE_HYSTERIA2, key, value, NULL, problem);
}

GPtrArray *pnv_user_lists_parse(const char *text, gsize length, PnvUserListsVerdict *verdict)
{
    static const char *const root_keys[] = {"version", "lists", NULL};
    static const char *const list_keys[] = {"name", "purpose", "domains", "subnets", "apps", NULL};
    g_autoptr(JsonParser) parser = json_parser_new();
    g_autoptr(GPtrArray) lists = g_ptr_array_new_with_free_func(user_list_free);
    JsonObject *root;
    JsonNode *version, *array;
    gboolean applications, forced, flatpak;

    memset(verdict, 0, sizeof *verdict);
    if (length > PNV_USER_LISTS_MAX_SIZE)
        return refuse(verdict, PNV_USER_LISTS_TOO_LARGE, 0);
    if (!shallow(text, length))
        return refuse(verdict, PNV_USER_LISTS_TOO_DEEP, 0);
    if (!g_utf8_validate_len(text, length, NULL) || !json_parser_load_from_data(parser, text, length, NULL))
        return refuse(verdict, PNV_USER_LISTS_NOT_JSON, 0);
    if (!JSON_NODE_HOLDS_OBJECT(json_parser_get_root(parser)))
        return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, 0);
    root = json_node_get_object(json_parser_get_root(parser));
    version = json_object_get_member(root, "version");
    if (!version || !JSON_NODE_HOLDS_VALUE(version) || json_node_get_value_type(version) != G_TYPE_INT64 ||
        json_node_get_int(version) < 1)
        return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, 0);
    if (json_node_get_int(version) > PNV_USER_LISTS_VERSION)
        return refuse(verdict, PNV_USER_LISTS_NEWER, 0);
    applications = json_node_get_int(version) >= 2;
    forced = json_node_get_int(version) >= 3;
    flatpak = json_node_get_int(version) >= 4;
    array = json_object_get_member(root, "lists");
    if (!only_members(root, root_keys) || !array || !JSON_NODE_HOLDS_ARRAY(array))
        return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, 0);
    if (json_array_get_length(json_node_get_array(array)) > PNV_USER_LISTS_MAX)
        return refuse(verdict, PNV_USER_LISTS_TOO_MANY, 0);

    for (guint i = 0; i < json_array_get_length(json_node_get_array(array)); i++) {
        JsonNode *node = json_array_get_element(json_node_get_array(array), i);
        JsonObject *o = JSON_NODE_HOLDS_OBJECT(node) ? json_node_get_object(node) : NULL;
        const char *name = string_member(o, "name"), *purpose = string_member(o, "purpose");
        PnvUserList *list;

        if (!o || !only_members(o, list_keys) || !name || !purpose ||
            (strcmp(purpose, "direct") != 0 && strcmp(purpose, "proxied") != 0))
            return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, i);
        if (!*name || strchr(name, ',') || g_utf8_strlen(name, -1) > 64)
            return refuse(verdict, PNV_USER_LISTS_BAD_NAME, i);
        for (guint k = 0; k < lists->len; k++)
            if (strcmp(((PnvUserList *)lists->pdata[k])->name, name) == 0)
                return refuse(verdict, PNV_USER_LISTS_SAME_NAME, i);
        list = g_new0(PnvUserList, 1);
        g_ptr_array_add(lists, list);
        list->name = g_strdup(name);
        list->direct = strcmp(purpose, "direct") == 0;
        list->domains = entries(json_object_get_member(o, "domains"));
        list->subnets = entries(json_object_get_member(o, "subnets"));
        list->apps = entries(json_object_get_member(o, "apps"));
        /* Applications from version 2 in a direct list (10.21), from version 3 in a proxied one too (11.14). */
        if (!list->domains || !list->subnets || !list->apps ||
            (list->apps[0] && (!applications || (!list->direct && !forced))))
            return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, i);
        for (char **a = list->apps; !flatpak && a && *a; a++)
            if (g_str_has_prefix(*a, PNV_FLATPAK))
                return refuse(verdict, PNV_USER_LISTS_NOT_LISTS, i);
        if (!valid_entries("direct-domains", list->domains, &verdict->problem) ||
            !valid_entries("direct-subnets", list->subnets, &verdict->problem) ||
            !valid_entries("direct-apps", list->apps, &verdict->problem))
            return refuse(verdict, PNV_USER_LISTS_BAD_ENTRY, i);
        /* One application goes one way. With 0.5.0's aliases: an overlap the new ones make is the dialog's to refuse
         * at a save, and a session's to settle, forced winning (12.11). */
        for (guint k = 0; k < lists->len - 1; k++) {
            const PnvUserList *other = lists->pdata[k];
            if (other->direct != list->direct)
                for (char **a = list->apps; *a; a++)
                    for (char **b = other->apps; *b; b++)
                        if (list->direct ? pnv_app_same(*b, *a, 5) : pnv_app_same(*a, *b, 5))
                            return refuse(verdict, PNV_USER_LISTS_APP_BOTH, i);
        }
    }
    return g_steal_pointer(&lists);
}

static int by_address(gconstpointer a, gconstpointer b)
{
    const PnvCidr4 *x = a, *y = b;
    return x->address != y->address ? (x->address < y->address ? -1 : 1) : (int)x->prefix - (int)y->prefix;
}

void pnv_user_lists_reach(const char *const *subnets, gdouble *cover4, guint *prefix4, guint *prefix6)
{
    g_autoptr(GArray) all = g_array_new(FALSE, FALSE, sizeof(PnvCidr4));
    guint64 covered = 0, end = 0;

    *prefix4 = 33;
    *prefix6 = 129;
    for (; subnets && *subnets; subnets++) {
        g_autoptr(GArray) v4 = NULL;
        g_autoptr(GArray) v6 = NULL;
        g_auto(PnvProblem) problem = {0};

        if (!pnv_parse_subnet_list("direct-subnets", *subnets, 1, &v4, &v6, &problem))
            continue;
        for (guint i = 0; v4 && i < v4->len; i++) {
            g_array_append_val(all, g_array_index(v4, PnvCidr4, i));
            *prefix4 = MIN(*prefix4, g_array_index(v4, PnvCidr4, i).prefix);
        }
        for (guint i = 0; v6 && i < v6->len; i++)
            *prefix6 = MIN(*prefix6, g_array_index(v6, PnvCidr6, i).prefix);
    }
    /* Sorted by start, overlaps counted once. */
    g_array_sort(all, by_address);
    for (guint i = 0; i < all->len; i++) {
        const PnvCidr4 *c = &g_array_index(all, PnvCidr4, i);
        guint64 first = c->address & (c->prefix ? ~0u << (32 - c->prefix) : 0), last = first + (1ull << (32 - c->prefix));
        if (last <= end)
            continue;
        covered += last - MAX(first, end);
        end = last;
    }
    *cover4 = covered / 4294967296.0;
}
