/* SPDX-License-Identifier: MIT */
/* The rule lists (9.11, design.md, "Decided for 0.3.0"): fetched by a sandboxed fetcher, checked and compiled by a
 * sandboxed checker without network, copied into the store by root, used by the daemons after a manifest check.
 * Nothing here trusts the lists: every parser is strict and bounded. */
#ifndef PNV_LISTS_H
#define PNV_LISTS_H

#include <glib.h>

#include "pnv-profile.h"

#define PNV_LISTS_STORE "/var/cache/plasma-nm-vpn/lists"
#define PNV_LISTS_MANIFEST_VERSION 1
#define PNV_LISTS_MAX_SOURCE (64u << 20) /* bytes of one fetched file */
#define PNV_LISTS_MAX_FILE (64u << 20)   /* bytes of one compiled file */

GQuark pnv_lists_error_quark(void);
#define PNV_LISTS_ERROR pnv_lists_error_quark()

/* The lists, by name: what each one holds and where it comes from. */
typedef struct {
    const char *name;        /* "ru", "blocked" */
    const char *domains;     /* the geosite release's text asset, NULL: none */
    const char *geoip;       /* the geoip release's .dat asset, NULL: none */
    const char *geoip_code;  /* the entry of the .dat */
    gboolean direct;         /* sends traffic past the tunnel (else through it) */
    const char *url;         /* a plain list of prefixes at an address of its own (12.13b), NULL: GitHub's releases */
} PnvListSource;

const PnvListSource *pnv_lists_source(const char *name);
const PnvListSource *pnv_lists_sources(void); /* {NULL}-terminated */

/* A list after parsing: suffixes (A-labels, lowercase, sorted, unique) and normalized prefixes of both families. */
typedef struct {
    GPtrArray *domains;
    GArray *v4; /* PnvCidr4 */
    GArray *v6; /* PnvCidr6 */
    guint idn;     /* Unicode names converted to A-labels */
    guint skipped; /* entries of a kind the lists do not use (regexp:, keyword:) */
} PnvRuleList;

PnvRuleList *pnv_rule_list_new(void);
void pnv_rule_list_free(PnvRuleList *list);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvRuleList, pnv_rule_list_free)

/* Text lines "domain:<name>" or "full:<name>"; a name is a suffix of two labels or more, IDN converted to A-labels,
 * and for a direct list not a public suffix (a proxied one may hold pages.dev or gov.pl: more goes through the
 * tunnel, nothing past it). A full: name becomes a suffix in a proxied list and fails a direct one. regexp: and
 * keyword: lines are skipped and counted; anything else fails the list. */
gboolean pnv_lists_parse_domains(const char *text, gsize length, gboolean direct, PnvRuleList *out, GError **error);
/* A v2ray geoip .dat (GeoIPList protobuf): the CIDRs of the entry whose code is code. */
gboolean pnv_lists_parse_geoip(const guint8 *data, gsize length, const char *code, PnvRuleList *out, GError **error);
/* A .sha256sum file: 64 hex digits, optionally followed by a file name. */
gboolean pnv_lists_parse_sha256sum(const char *text, gsize length, char out[65], GError **error);
/* A GitHub release (the API's JSON): its published_at as unix time and an asset's sha256 digest. */
gboolean pnv_lists_parse_release(const char *text, gsize length, const char *asset, gint64 *published, char sha256[65],
                                 GError **error);

/* The bounds a list must keep, from the package's lists.conf: entry counts and IPv4 coverage, above and below, the
 * broadest prefixes, the change against the last good list, the age. */
typedef struct {
    guint domains_min, domains_max;
    guint v4_min, v4_max, v6_min, v6_max;
    gdouble cover4_min, cover4_max; /* fraction of the IPv4 space */
    guint prefix4_min, prefix6_min;
    gdouble change_max; /* the new count against the last good one: within [1/change_max, change_max] */
    guint age_max_days;
} PnvListCaps;

gboolean pnv_lists_load_caps(const char *path, const char *name, PnvListCaps *caps, GError **error);
/* previous: the last good list's counts (domains, v4, v6), or NULL. */
gboolean pnv_lists_check(const PnvRuleList *list, const PnvListCaps *caps, const guint previous[3], GError **error);
gdouble pnv_lists_cover4(const GArray *v4);

/* The compiled files of a list, written into dir: <name>.<k>.json for k from 1 to pnv_lists_rule_sets() (sing-box
 * source rule-sets of PNV_LISTS_CHUNK domains each, the prefixes in the first, compiled to <name>.<k>.srs by the
 * caller), <name>-site.dat and <name>-ip.dat (xray geosite and geoip, entry "pnv"), <name>.cidr (AmneziaWG: a
 * "pnv-cidr 1" line, then one prefix a line), <name>.names (AmneziaWG's resolver, pnv-names.h). */
#define PNV_LISTS_CHUNK 200000
guint pnv_lists_rule_sets(const PnvRuleList *list);
gboolean pnv_lists_write(const PnvRuleList *list, const char *dir, const char *name, GError **error);

/* manifest.json: per list its publication time, its counts and its files' sha256 and sizes. */
typedef struct {
    char *name;
    gint64 published;
    guint counts[3];
    GHashTable *files; /* file name → "sha256:size" */
} PnvManifestList;

typedef struct {
    GPtrArray *lists; /* PnvManifestList */
} PnvManifest;

PnvManifest *pnv_manifest_new(void);
void pnv_manifest_free(PnvManifest *manifest);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvManifest, pnv_manifest_free)
PnvManifest *pnv_manifest_parse(const char *text, gsize length, GError **error);
char *pnv_manifest_to_string(const PnvManifest *manifest);
PnvManifestList *pnv_manifest_find(const PnvManifest *manifest, const char *name);
/* Adds the files of dir that belong to the list (its name followed by '.' or '-'), hashing them. */
gboolean pnv_manifest_add_list(PnvManifest *manifest, const char *dir, const char *name, gint64 published,
                               const guint counts[3], GError **error);
/* The store's file as the manifest lists it: size and sha256 match; read with O_NOFOLLOW. */
gboolean pnv_manifest_verify_file(const PnvManifest *manifest, const char *dir, const char *list, const char *file,
                                  GError **error);

/* An AmneziaWG set file (pnv_lists_write's <name>.cidr) for the daemon, which writes the nft elements itself. */
gboolean pnv_lists_parse_cidr_file(const char *text, gsize length, guint max, GArray *v4, GArray *v6, GError **error);

#endif
