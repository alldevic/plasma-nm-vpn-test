/* SPDX-License-Identifier: MIT */
/* Profile schema and validation, shared by the daemons, the editors and the import parsers: GLib and json-glib
 * only. Everything in a profile is untrusted; a profile either passes in full and becomes a PnvProfile, or is
 * rejected with a PnvProblem. */
#ifndef PNV_PROFILE_H
#define PNV_PROFILE_H

#include <json-glib/json-glib.h>

G_BEGIN_DECLS

#define PNV_SCHEMA_VERSION 6

#define PNV_SERVICE_HYSTERIA2 "org.freedesktop.NetworkManager.pnv.hysteria2"
#define PNV_SERVICE_AMNEZIAWG "org.freedesktop.NetworkManager.pnv.amneziawg"
#define PNV_SERVICE_VLESS "org.freedesktop.NetworkManager.pnv.vless"
#define PNV_SERVICE_TUIC "org.freedesktop.NetworkManager.pnv.tuic"
#define PNV_SERVICE_ANYTLS "org.freedesktop.NetworkManager.pnv.anytls"
#define PNV_SERVICE_TROJAN "org.freedesktop.NetworkManager.pnv.trojan"
#define PNV_SERVICE_SHADOWSOCKS "org.freedesktop.NetworkManager.pnv.shadowsocks"
#define PNV_SERVICE_VMESS "org.freedesktop.NetworkManager.pnv.vmess"
#define PNV_SERVICE_SHADOWTLS "org.freedesktop.NetworkManager.pnv.shadowtls"

/* Stable message codes: the daemon renders them for the journal, the editors through ki18n. Append only. */
typedef enum {
    PNV_OK = 0,
    PNV_E_UNKNOWN_SERVICE,    /* detail: the service type */
    PNV_E_SCHEMA_TOO_NEW,     /* max: the newest known schema */
    PNV_E_UNKNOWN_KEY,        /* key */
    PNV_E_UNKNOWN_SECRET,     /* key */
    PNV_E_MISSING,            /* key */
    PNV_E_NOT_UTF8,           /* key, position */
    PNV_E_CONTROL_CHAR,       /* key, position */
    PNV_E_TOO_LONG,           /* key, max */
    PNV_E_EMPTY,              /* key */
    PNV_E_BAD_HOST,           /* key, position */
    PNV_E_BAD_PORT,           /* key, min, max */
    PNV_E_BAD_PORTS,          /* key, position */
    PNV_E_BAD_PORT_RANGE,     /* key, position: start greater than end */
    PNV_E_BAD_NUMBER,         /* key */
    PNV_E_OUT_OF_RANGE,       /* key, min, max */
    PNV_E_BAD_BOOL,           /* key */
    PNV_E_BAD_ENUM,           /* key */
    PNV_E_BAD_BASE64,         /* key, position */
    PNV_E_BAD_HEX,            /* key, position */
    PNV_E_BAD_LENGTH,         /* key, min = max = the expected decoded length in bytes */
    PNV_E_BAD_IP,             /* key, position: the list index */
    PNV_E_BAD_CIDR,           /* key, position: the list index */
    PNV_E_TOO_MANY,           /* key, max */
    PNV_E_BAD_ALPN,           /* key, position: the list index */
    PNV_E_BAD_FLAGS,          /* key: the <key>-flags entry */
    PNV_E_BAD_JSON,           /* key */
    PNV_E_JSON_NOT_OBJECT,    /* key */
    PNV_E_JSON_TOO_DEEP,      /* key, max */
    PNV_E_EXTRA_FORBIDDEN,    /* key, detail: the JSON path */
    PNV_E_EXTRA_NOT_ALLOWED,  /* key, detail: the JSON path */
    PNV_E_EXTRA_BAD_VALUE,    /* key, detail: the JSON path */
    PNV_E_LIST_FILE,          /* detail: the file; the loader could not read it */
    PNV_E_LIST_ENTRY,         /* detail: the file, position: the line */
    PNV_E_BAD_PATH,           /* key: not an HTTP path (6.4) */
    PNV_E_BAD_ENCRYPTION,     /* key: neither none nor a VLESS Encryption key (6.4) */
    PNV_E_BAD_CHAIN,          /* key: a character an AmneziaWG tag chain cannot hold (6.4) */
    /* The import parsers (6.6): errors, then warnings. */
    PNV_E_IMPORT_FORMAT,      /* none of the formats pnv_import() reads */
    PNV_E_IMPORT_TOO_LARGE,   /* max: the limit in bytes */
    PNV_E_IMPORT_UNSUPPORTED, /* detail: the feature (gecko, ech, hysteria2+realm, pinSHA256) */
    PNV_E_IMPORT_BAD_LINK,    /* detail: the part of the link (scheme, host, port, path, query, encoding) */
    PNV_E_IMPORT_NOT_REALITY, /* key: type or security; a vless:// link's transport or security not taken (6.6, 10.8) */
    PNV_E_IMPORT_PEERS,       /* a .conf with more than one [Peer] */
    PNV_E_IMPORT_BAD_LINE,    /* position: the line of the .conf */
    PNV_E_IMPORT_DUPLICATE,   /* key: given twice */
    PNV_W_DROPPED,            /* key: a parameter neither in the form nor on the extra allowlist, dropped */
    PNV_W_WG_QUICK,           /* key: a wg-quick key (hook, Table, SaveConfig), dropped */
    PNV_W_EXTRA_ADDRESS,      /* key, position: an entry after the first of its family, dropped (Ip4Config and
                               * Ip6Config hold one each) */
    PNV_W_IPV6,               /* key, position: an IPv6 entry, dropped; not issued since 0.2.0 (8.8) */
    PNV_W_DNS_NAME,           /* key, position: a DNS entry that is not an IP address (a search domain), dropped */
    PNV_W_TO_EXTRA,           /* key: a parameter the form lacks, carried into extra by the allowlist (6.7) */
    /* The export (6.8). */
    PNV_W_EXPORT_LOST,        /* key: a field the format does not carry */
    PNV_W_EXPORT_NO_SECRET,   /* key: a secret asked every time, so not in the profile to export */
    /* The validators, added in 0.2.0. */
    PNV_E_DNS_NO_IP4,         /* key: a proxy profile's DNS servers include no IPv4 one, which the liveness check needs */
    /* The import parsers, added in 0.2.0: AmneziaVPN's vpn:// (8.18). */
    PNV_E_IMPORT_FORMAT_VERSION, /* max: the newest format_version known */
    PNV_E_IMPORT_NO_CONTAINER,   /* detail: the link's containers, none of them supported, comma-separated */
    PNV_E_IMPORT_OTHER_SERVICE,  /* detail: the service type of the link's only usable container */
    PNV_W_CONTAINER_SKIPPED,     /* detail: a container of the link that was not imported */
    PNV_E_IMPORT_FULL_ACCESS,    /* a link with the server's credentials, or no client config (8.19) */
    PNV_E_IMPORT_API_KEY,        /* an AmneziaVPN subscription key, usable only through Amnezia's gateway (8.19) */
    PNV_E_IMPORT_BACKUP,         /* an AmneziaVPN backup or a list of servers (8.19) */
    /* Client JSON (8.20). */
    PNV_E_IMPORT_CHAIN,          /* detail: the outbound the chain goes on to; longer than the profile holds */
    PNV_E_IMPORT_SEVERAL,        /* detail: the outbound (urltest) that picks among several servers */
    PNV_W_OUTBOUND_SKIPPED,      /* detail: a proxy outbound of the config that was not imported */
    /* The validators, added in 0.3.0. */
    PNV_E_NOT_FOR_TRANSPORT,     /* key: a VLESS key the profile's transport does not use (9.10) */
    PNV_E_BAD_DOMAIN,            /* key, position: not a name of two labels or more in A-labels (9.12) */
    PNV_E_PUBLIC_SUFFIX,         /* key, position: a public suffix (9.12) */
    PNV_E_WHOLE_FAMILY,          /* key, position: 0.0.0.0/0 or ::/0 (9.12) */
    PNV_E_ADDRESSES_ONLY,        /* key: a domain key in an AmneziaWG profile, which routes by address (9.14) */
    PNV_E_BAD_GRPC_SERVICE,      /* key: not a gRPC service name (9.16a) */
    /* The import parsers, added in 0.3.0. */
    PNV_W_ROUTING_NOT_IMPORTED,  /* the config's own routing rules: the profile takes the user's mode (9.15) */
    PNV_E_SUB_ENCRYPTED,         /* an age-encrypted subscription (stage 10) */
    PNV_E_SUB_HAPP,              /* only Happ's own links (happ://, encrypted with Happ's key) */
    /* The validators, added in 0.4.0. */
    PNV_E_NOT_FOR_SECURITY,      /* key: a VLESS key or transport the profile's security (Reality or TLS) does not take (10.8) */
    PNV_E_BAD_APP,               /* key, position: not a desktop id (10.19) */
    /* The import parsers, added in 0.4.0. */
    PNV_E_IMPORT_INSECURE,       /* key: a VLESS server's certificate not checked, which xray 26 no longer allows (10.8) */
    /* The validators, added in 0.5.0. */
    PNV_E_APP_BOTH,              /* key, detail: an application in direct-apps and proxied-apps (11.9) */
} PnvCode;

/* The codes are grouped by origin, each group a range: the validators (2.2), the import parsers (6.6), the
 * export (6.8) and the validators added later. */
#define PNV_CODES_VALIDATOR_FIRST PNV_E_UNKNOWN_SERVICE
#define PNV_CODES_VALIDATOR_LAST PNV_E_BAD_CHAIN
#define PNV_CODES_PARSER_FIRST PNV_E_IMPORT_FORMAT
#define PNV_CODES_PARSER_LAST PNV_W_TO_EXTRA
#define PNV_CODES_EXPORT_FIRST PNV_W_EXPORT_LOST
#define PNV_CODES_EXPORT_LAST PNV_W_EXPORT_NO_SECRET
#define PNV_CODES_VALIDATOR2_FIRST PNV_E_DNS_NO_IP4
#define PNV_CODES_VALIDATOR2_LAST PNV_E_DNS_NO_IP4
#define PNV_CODES_PARSER2_FIRST PNV_E_IMPORT_FORMAT_VERSION
#define PNV_CODES_PARSER2_LAST PNV_W_OUTBOUND_SKIPPED
#define PNV_CODES_VALIDATOR3_FIRST PNV_E_NOT_FOR_TRANSPORT
#define PNV_CODES_VALIDATOR3_LAST PNV_E_BAD_GRPC_SERVICE
#define PNV_CODES_PARSER3_FIRST PNV_W_ROUTING_NOT_IMPORTED
#define PNV_CODES_PARSER3_LAST PNV_E_SUB_HAPP
#define PNV_CODES_VALIDATOR4_FIRST PNV_E_NOT_FOR_SECURITY
#define PNV_CODES_VALIDATOR4_LAST PNV_E_BAD_APP
#define PNV_CODES_PARSER4_FIRST PNV_E_IMPORT_INSECURE
#define PNV_CODES_PARSER4_LAST PNV_E_IMPORT_INSECURE
#define PNV_CODES_VALIDATOR5_FIRST PNV_E_APP_BOTH
#define PNV_CODES_VALIDATOR5_LAST PNV_E_APP_BOTH
#define PNV_CODES_LAST PNV_CODES_VALIDATOR5_LAST

/* Never carries a value from the profile: only key names, JSON paths, positions and limits. */
typedef struct {
    PnvCode code;
    char *key;
    char *detail;
    gint64 position;
    gint64 min, max;
} PnvProblem;

void pnv_problem_clear(PnvProblem *problem);
G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(PnvProblem, pnv_problem_clear)
/* A stable name ("unknown-key") and an English sentence for the journal. */
const char *pnv_code_name(PnvCode code);
char *pnv_problem_describe(const PnvProblem *problem);

/* Lists as data (allowlists, value lists for the forms): one entry per line with optional fields, '#'
 * comments. */
typedef struct PnvList {
    GPtrArray *entries; /* in file order */
    GHashTable *set;
} PnvList;

PnvList *pnv_list_load(const char *path, PnvProblem *problem);
PnvList *pnv_list_parse(const char *text, const char *name, PnvProblem *problem);
gboolean pnv_list_contains(const PnvList *list, const char *entry);
/* The fields after the entry, NULL-terminated; NULL if the entry is not in the list. */
const char *const *pnv_list_fields(const PnvList *list, const char *entry);
void pnv_list_free(PnvList *list);
/* A protocol's lists are merged into one, each file under its prefix ("extra/", "awg/", "tls-fingerprint/"); the
 * schema fields look up their values under their own prefix. */
PnvList *pnv_list_new(void);
void pnv_list_merge(PnvList *into, const PnvList *from, const char *prefix);
gboolean pnv_list_merge_file(PnvList *into, const char *path, const char *prefix, PnvProblem *problem);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvList, pnv_list_free)

typedef struct {
    guint16 first, last;
} PnvPortRange;

typedef struct {
    guint32 address; /* host byte order */
    guint8 prefix;
} PnvCidr4;

typedef struct {
    guint8 address[16]; /* network byte order */
    guint8 prefix;
} PnvCidr6;

typedef struct {
    GArray *ports; /* PnvPortRange; one entry with first == last for a single port */
    guint hop_interval;
    gboolean obfs_salamander;
    char *tls_sni;
    GPtrArray *tls_alpn;
    gboolean tls_insecure;
    GBytes *tls_pin_sha256;
    guint up_mbps, down_mbps; /* 0: not set */
    char *password;
    char *obfs_password;
} PnvHysteria2;

/* An AmneziaWG parameter from the allowlist: its key in the awg config and the checked value. */
typedef struct {
    char *key;
    char *value;
} PnvAwgParam;

typedef struct {
    guint16 port;
    GArray *address;  /* PnvCidr4; the first one is the TUN address */
    GArray *address6; /* PnvCidr6 (schema 2); the first one is the TUN address; NULL: none */
    char *peer_public_key;
    GArray *allowed_ips;  /* PnvCidr4, normalized; empty when there are only IPv6 entries */
    GArray *allowed_ips6; /* PnvCidr6, normalized (schema 2); NULL: none */
    char *keepalive;     /* seconds or a range "N-M" (schema 2); NULL: off */
    GPtrArray *params;   /* PnvAwgParam, in key order */
    char *private_key;
    char *preshared_key;
    char *header_protection_key;
    guint skipped_ipv6; /* IPv6 entries dropped from address and allowed-ips (schema 1) */
} PnvAmneziawg;

typedef struct {
    guint16 port;
    char *encryption; /* "none" or a VLESS Encryption (ML-KEM) client string */
    char *reality_pbk;
    char *reality_sid; /* NULL: empty */
    char *reality_spx;
    char *tls_sni;
    char *tls_fingerprint;
    char *xhttp_mode;
    char *xhttp_path;
    char *xhttp_host; /* NULL: the server name */
    JsonObject *xhttp_extra;
    char *transport;  /* "xhttp" or "raw" (schema 3); "ws", "grpc" or "httpupgrade" (schema 4) */
    char *flow;       /* raw only: xtls-rprx-vision or xtls-rprx-vision-udp443; NULL: none (schema 3) */
    char *security;   /* "reality", or "tls" for every transport but raw (schema 4) */
    GPtrArray *tls_alpn; /* TLS only; NULL: xray's default (schema 4) */
    GBytes *tls_pin_sha256; /* TLS only: the server certificate's SHA-256, which xray then trusts (schema 4) */
    char *ws_path, *ws_host; /* ws: path, default "/"; Host, NULL: the server name (schema 4) */
    char *grpc_service;      /* grpc: NULL: xray's default (schema 4) */
    char *hu_path, *hu_host; /* httpupgrade, as ws (schema 4) */
    char *uuid;
} PnvVless;

/* TUIC v5 (0.2.0, 8.13). */
typedef struct {
    guint16 port;
    char *tls_sni;
    GPtrArray *tls_alpn; /* NULL: h3 */
    gboolean tls_insecure;
    char *congestion_control; /* cubic, new_reno or bbr */
    char *udp_relay_mode;     /* native, quic or stream (sing-box's udp_over_stream) */
    gboolean zero_rtt;
    guint heartbeat; /* seconds; 0: the core's default */
    char *uuid;
    char *password;
} PnvTuic;

/* AnyTLS (0.2.0, 8.14): TLS over TCP with a uTLS fingerprint. */
typedef struct {
    guint16 port; /* 443 when not set */
    char *tls_sni;
    GPtrArray *tls_alpn;
    gboolean tls_insecure;
    char *tls_fingerprint;
    char *password;
} PnvAnytls;

/* Trojan (0.3.0, 9.16a): over TCP, WebSocket or gRPC, with TLS or, with reality_pbk, Reality; uTLS always on. */
typedef struct {
    guint16 port; /* 443 when not set */
    char *tls_sni;
    GPtrArray *tls_alpn;
    gboolean tls_insecure;
    char *tls_fingerprint;
    char *reality_pbk, *reality_sid;
    char *transport; /* tcp, ws or grpc */
    char *ws_path, *ws_host;
    char *grpc_service;
    char *password;
} PnvTrojan;

/* VMess (0.4.0, 10.10) on sing-box: AEAD only (alterId 0), over TCP, WebSocket, gRPC or HTTPUpgrade, with TLS or
 * none; uTLS with TLS. */
typedef struct {
    guint16 port;
    char *cipher;   /* auto (written as aes-128-gcm), aes-128-gcm or chacha20-poly1305 */
    char *security; /* NULL: none; "tls" */
    char *tls_sni;
    GPtrArray *tls_alpn;
    gboolean tls_insecure;
    char *tls_fingerprint;
    char *transport; /* tcp, ws, grpc or httpupgrade */
    char *ws_path, *ws_host;
    char *grpc_service;
    char *hu_path, *hu_host;
    char *uuid;
} PnvVmess;

/* Shadowsocks (0.3.0, 9.16b): the 2022 and AEAD methods of ShadowTLS's list, no plugins. */
typedef struct {
    guint16 port;
    char *method;
    gboolean udp_over_tcp;
    char *password; /* for a 2022 method a base64 key of the method's length */
} PnvShadowsocks;

/* ShadowTLS v3 (v2 accepted) over Shadowsocks, UDP over TCP always on (0.2.0, 8.15). */
typedef struct {
    guint16 port;
    guint version; /* 3 by default, or 2 */
    char *tls_sni;  /* the cover domain */
    GPtrArray *tls_alpn;
    gboolean tls_insecure;
    char *tls_fingerprint;
    char *ss_method;
    char *password;    /* ShadowTLS */
    char *ss_password; /* Shadowsocks; for a 2022 method a base64 key of the method's length */
} PnvShadowtls;

typedef struct {
    const char *service;
    guint schema;
    char *server;
    GPtrArray *dns;  /* IPv4 literals; NULL: none */
    GPtrArray *dns6; /* IPv6 literals (schema 2); NULL: none */
    gboolean ipv6;   /* the proxies: IPv6 through the tunnel (schema 2) */
    /* Routing (schema 3, 9.12): NULL for all through the tunnel, "except-ru" or "blocked"; the user's entries, which
     * win over the lists, proxied over direct; the names of the user's lists they came from. */
    char *routing;
    GPtrArray *direct_domains, *proxied_domains; /* A-labels; NULL: none; the proxies only */
    GArray *direct4, *direct6, *proxied4, *proxied6; /* PnvCidr4, PnvCidr6; NULL: none */
    GPtrArray *routing_lists;
    GPtrArray *direct_apps; /* desktop ids, unescaped (schema 4, 10.19); NULL: none */
    GPtrArray *proxied_apps; /* desktop ids forced through the tunnel (schema 5, 11.9); NULL: none */
    gboolean kill_switch;
    gboolean allow_lan;
    guint mtu; /* 0: not set */
    JsonObject *extra; /* NULL: not set */
    PnvHysteria2 hysteria2;
    PnvAmneziawg amneziawg;
    PnvVless vless;
    PnvTuic tuic;
    PnvAnytls anytls;
    PnvShadowtls shadowtls;
    PnvTrojan trojan;
    PnvShadowsocks shadowsocks;
    PnvVmess vmess;
} PnvProfile;

/* The secrets of a service type, for need_secrets and the auth dialog. A secret with `when` is needed only if
 * that vpn.data key is set and not empty; an optional one only if the profile has its <key>-flags (and they do
 * not say NOT_REQUIRED). */
typedef struct {
    const char *key;
    const char *label;
    const char *when;
    gboolean optional;
} PnvSecret;

const PnvSecret *pnv_service_secrets(const char *service); /* NULL-terminated; NULL for unknown types */
/* The fixed data and secret keys of a service type (not AmneziaWG's allowlisted parameters); NULL for unknown types.
 * Free with g_strfreev. */
char **pnv_service_keys(const char *service);

/* vpn.data and vpn.secrets (string → string) → profile. The lists are the core version's, merged under their
 * prefixes (pnv_list_merge); NULL rejects everything that needs them. */
PnvProfile *pnv_profile_parse(const char *service, GHashTable *data, GHashTable *secrets,
                              const PnvList *allowlist, PnvProblem *problem);
/* The same checks without requiring the secrets: an imported link may come without them. */
gboolean pnv_profile_check(const char *service, GHashTable *data, GHashTable *secrets, const PnvList *allowlist,
                           PnvProblem *problem);
void pnv_profile_free(PnvProfile *profile);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvProfile, pnv_profile_free)

/* The oldest schema that holds this vpn.data, for a save to write (8.5): 2 if it has a key schema 1 lacks or an
 * IPv6 entry in dns, address or allowed-ips, else 1, which the 0.1.0 daemon still reads. */
guint pnv_profile_schema_needed(const char *service, GHashTable *data);

/* The ids an application's own scopes carry when its main process moves itself out of the unit Plasma started it in
 * (11.11, 12.11): Chromium's browser process goes to app-org.chromium.Chromium-<pid>.scope. For a direct list only an
 * application's own name, never a shared one; at a schema, the aliases it knew. NULL-terminated, empty for most. */
const char *const *pnv_app_aliases(const char *desktop_id, gboolean direct, guint schema);
/* A scope name other programs move into too: never direct. */
gboolean pnv_app_shared(const char *name);
/* The schema a forced entry needs: 6 for one only 0.6.0 follows. */
guint pnv_app_since(const char *desktop_id);
/* FALSE for an application that cannot be followed as Plasma starts it (Telegram, 12.6): it follows the mode. */
gboolean pnv_app_followed(const char *desktop_id);
/* The same application forced and direct: their ids, aliases included, meet (the lists are checked after the
 * aliases, 11.18; per kind, 12.11). */
gboolean pnv_app_same(const char *forced, const char *direct, guint schema);

/* One field on its own, as the editor forms check it (against the current schema). */
gboolean pnv_check_field(const char *service, const char *key, const char *value, const PnvList *extra_allowed,
                         PnvProblem *problem);

/* The validators themselves; on failure they fill problem (with key) and return FALSE. */
gboolean pnv_check_string(const char *key, const char *value, gsize max, PnvProblem *problem);
gboolean pnv_check_host(const char *key, const char *value, PnvProblem *problem);
gboolean pnv_parse_port(const char *key, const char *value, guint16 *port, PnvProblem *problem);
gboolean pnv_parse_ports(const char *key, const char *value, GArray **ranges, PnvProblem *problem);
gboolean pnv_parse_uint(const char *key, const char *value, guint min, guint max, guint *out, PnvProblem *problem);
gboolean pnv_parse_bool(const char *key, const char *value, gboolean *out, PnvProblem *problem);
gboolean pnv_parse_base64(const char *key, const char *value, gsize length, GBytes **out, PnvProblem *problem);
gboolean pnv_parse_hex(const char *key, const char *value, gsize length, GBytes **out, PnvProblem *problem);
gboolean pnv_parse_ip4_list(const char *key, const char *value, guint max, GPtrArray **out, PnvProblem *problem);
/* Both families; max counts all entries. An output stays NULL when its family has none. */
gboolean pnv_parse_ip_list(const char *key, const char *value, guint max, GPtrArray **out4, GPtrArray **out6,
                           PnvProblem *problem);
/* Like pnv_parse_cidr4_list, but valid IPv6 entries are skipped and counted instead of rejected. */
gboolean pnv_parse_cidr_list_v4(const char *key, const char *value, guint max, GArray **out, guint *skipped6,
                                PnvProblem *problem);
/* Routing entries (9.12): names in A-labels of two labels or more, not public suffixes; prefixes of both families,
 * never a whole one; the names of the user's lists (UTF-8 without commas). At most max entries each. */
gboolean pnv_parse_domain_list(const char *key, const char *value, guint max, GPtrArray **out, PnvProblem *problem);
gboolean pnv_parse_subnet_list(const char *key, const char *value, guint max, GArray **out4, GArray **out6,
                               PnvProblem *problem);
gboolean pnv_parse_name_list(const char *key, const char *value, guint max, GPtrArray **out, PnvProblem *problem);
/* Applications (10.19): desktop ids as their .desktop files are named, without the suffix: [A-Za-z0-9._-], 1–255
 * bytes, not starting with '.' or '-'. At most max, each once. */
/* "(auto)"'s marker in its VPN setting's user-name, then the subscription's id (12.14): display only. */
#define PNV_AUTO_MARKER "pnv-auto:"
/* A Flatpak application in an applications list (12.12): flatpak:<app id>, schema 6. */
#define PNV_FLATPAK "flatpak:"
gboolean pnv_flatpak_id_valid(const char *id);
gboolean pnv_parse_app_list(const char *key, const char *value, guint max, GPtrArray **out, PnvProblem *problem);
/* Known DoH and DoT endpoints, by name and by address: always through the tunnel in every routing mode, so that a
 * browser's own resolver never goes direct (9.5; AmneziaWG from 10.27). NULL-terminated. */
extern const char *const pnv_doh_names[];
extern const char *const pnv_doh_ips[];
/* pnv_doh_ips as prefixes of both families. */
void pnv_doh_prefixes(GArray **out4, GArray **out6);
/* Normalizes 0.0.0.0/1 + 128.0.0.0/1 to 0.0.0.0/0 and drops duplicates. */
gboolean pnv_parse_cidr4_list(const char *key, const char *value, guint max, GArray **out, PnvProblem *problem);
/* Both families, each normalized the same way (::/1 + 8000::/1 to ::/0); max counts all entries. out4 is always
 * set, out6 only when there are IPv6 entries. */
gboolean pnv_parse_cidr_list(const char *key, const char *value, guint max, GArray **out4, GArray **out6,
                             PnvProblem *problem);
gboolean pnv_parse_alpn(const char *key, const char *value, GPtrArray **out, PnvProblem *problem);
/* Member paths are looked up as prefix + path; an entry "a.*" allows any member name directly under a. */
gboolean pnv_parse_extra(const char *key, const char *value, const PnvList *allowed, const char *prefix, JsonObject **out,
                         PnvProblem *problem);

/* Import (6.6, 8.17, 8.18, 8.20): a hysteria2://, hy2://, vless://, tuic:// or anytls:// link, an AmneziaWG .conf,
 * AmneziaVPN's vpn:// (or its JSON pasted as is), or an xray or sing-box client config → the profile's fields. The result passes the validators above;
 * what does not fit is dropped with a warning, never silently. The link's #fragment is ignored: plasma-nm names the
 * connection from its own field. */
#define PNV_IMPORT_MAX_SIZE (64 * 1024)
/* pnv_import_service() for vpn:// and for client JSON: the service comes from the container or outbound
 * pnv_import() picks. */
#define PNV_IMPORT_AMNEZIA "vpn://"
#define PNV_IMPORT_JSON "json"

typedef struct {
    const char *service; /* PNV_SERVICE_* */
    GHashTable *data;    /* vpn.data, char * → char * */
    GHashTable *secrets; /* vpn.secrets; a link without secrets leaves them out */
    GArray *warnings;    /* PnvProblem, in input order */
} PnvImport;

/* The service a text imports as, by its form alone, or PNV_IMPORT_AMNEZIA or PNV_IMPORT_JSON; NULL if it is none of
 * the formats. */
const char *pnv_import_service(const char *text);
/* prefer: the open editor's service, or NULL. A vpn:// container of that service is taken first; a link whose
 * only usable container is of another service fails with PNV_E_IMPORT_OTHER_SERVICE. lists: the target service's
 * lists merged under their prefixes, as its daemon loads them. */
PnvImport *pnv_import(const char *text, const char *prefer, const PnvList *lists, PnvProblem *problem);
void pnv_import_free(PnvImport *import);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvImport, pnv_import_free)

/* Export (6.8, 8.17): the profile as a hysteria2://, vless://, tuic:// or anytls:// link or an AmneziaWG .conf, which
 * pnv_import() reads back.
 * secrets NULL: none are written. warnings (PnvProblem) names each set field the format does not carry and each
 * secret asked every time; flags keys and schema are the profile's own and not reported. lists: for the AmneziaWG
 * parameter names. */
char *pnv_export(const char *service, GHashTable *data, GHashTable *secrets, const PnvList *lists, GArray *warnings);

/* Subscriptions (9.16): a provider's response read into profiles by the import rules. Never taken from it: DNS,
 * routes (an AmneziaWG server must carry 0.0.0.0/0), rules, scripts, paths. */
#define PNV_SUB_MAX_SIZE (5 * 1024 * 1024)
#define PNV_SUB_MAX_SERVERS 500

typedef enum {
    PNV_SKIP_PROTOCOL,      /* what: the link scheme or outbound type, not one of ours */
    PNV_SKIP_UNSUPPORTED,   /* what: the import's refusal: its detail, or its code name with the key (a transport) */
    PNV_SKIP_NOT_INSTALLED, /* what: the service, whose package is not installed */
    PNV_SKIP_NOT_DEFAULT,   /* an AmneziaWG server without 0.0.0.0/0 in allowed-ips */
    PNV_SKIP_HAPP,          /* a happ:// link */
    PNV_SKIP_LIMIT,         /* past PNV_SUB_MAX_SERVERS */
} PnvSkipReason;

typedef struct {
    PnvSkipReason reason;
    char *what;
    char *remark;
} PnvSubSkipped;

typedef struct {
    char *remark;       /* the provider's name for it, plain text; may be empty */
    char *identity;     /* service, host, port and credential, hashed: what a merge matches first (9.19) */
    PnvImport *import;  /* validated; no dns */
} PnvSubServer;

typedef struct {
    GPtrArray *servers;       /* PnvSubServer, in the response's order */
    GArray *skipped;          /* PnvSubSkipped */
    gboolean routing_ignored; /* the response carried routing rules, which are not taken */
    /* The headers (HTTP ones over #name: lines), plain text, cleaned and cut; NULL when absent. */
    char *title, *web_page, *support, *announce;
    gboolean has_usage;
    guint64 upload, download, total;
    gint64 expire;            /* seconds since the epoch, 0: none */
    guint update_hours;       /* clamped to 1–168, 0: none */
} PnvSubscription;

/* The lists of a service as its daemon loads them, NULL when its package is not installed; for PNV_IMPORT_AMNEZIA
 * those of both services a vpn:// key may become, as an editor's import passes them. */
typedef const PnvList *(*PnvSubLists)(const char *service, gpointer data);

/* headers: name, value pairs, NULL-terminated, names in any case. NULL with the problem for a response refused as a
 * whole (too large, not UTF-8, encrypted, no format); otherwise the servers and the skipped ones, possibly none. */
PnvSubscription *pnv_subscription_parse(const char *body, gsize length, const char *const *headers, PnvSubLists lists,
                                        gpointer data, PnvProblem *problem);
void pnv_subscription_free(PnvSubscription *subscription);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvSubscription, pnv_subscription_free)

/* The user's lists file and its export (9.15, 10.13): {"version": 1, "lists": [{"name", "purpose": "direct" or
 * "proxied", "domains": [...], "subnets": [...]}]}; version 2 (10.21) lets a direct list hold "apps" too, desktop
 * ids checked as direct-apps. An imported file is parsed strictly: at most
 * PNV_USER_LISTS_MAX_SIZE bytes, nested at most 4 deep before it is parsed at all, no other keys, names as the dialog
 * takes them, each once, and the entries of every list checked as direct-domains and direct-subnets are, so a public
 * suffix is never a name. A later version is refused as newer. Version 3 (11.14) lets a proxied list hold "apps", version
 * 4 (12.12) a Flatpak entry in them. */
#define PNV_USER_LISTS_VERSION 4
#define PNV_USER_LISTS_MAX_SIZE (4u << 20)
#define PNV_USER_LISTS_MAX 256

typedef enum {
    PNV_USER_LISTS_OK,
    PNV_USER_LISTS_TOO_LARGE,
    PNV_USER_LISTS_TOO_DEEP,
    PNV_USER_LISTS_NOT_JSON,
    PNV_USER_LISTS_NOT_LISTS, /* not this format: wrong types, other keys, no version */
    PNV_USER_LISTS_NEWER,
    PNV_USER_LISTS_TOO_MANY,
    PNV_USER_LISTS_BAD_NAME,  /* empty, over 64 characters or with a comma */
    PNV_USER_LISTS_SAME_NAME,
    PNV_USER_LISTS_BAD_ENTRY, /* the validators' problem says which */
    PNV_USER_LISTS_APP_BOTH,  /* an application in a direct and a proxied list (11.14) */
} PnvUserListsError;

typedef struct {
    char *name;
    gboolean direct;
    GStrv domains, subnets, apps;
} PnvUserList;

/* Where a file was refused: the error, the list's index, and for a bad entry the validators' problem. */
typedef struct {
    PnvUserListsError error;
    guint list;
    PnvProblem problem;
} PnvUserListsVerdict;

void pnv_user_lists_verdict_clear(PnvUserListsVerdict *verdict);
G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(PnvUserListsVerdict, pnv_user_lists_verdict_clear)
/* PnvUserList, in the file's order; NULL when refused. */
GPtrArray *pnv_user_lists_parse(const char *text, gsize length, PnvUserListsVerdict *verdict);

/* What the direct lists' subnets reach together: the fraction of the IPv4 space, and the broadest prefix of each
 * family (33 and 129 when there is none). Entries that do not parse are skipped. */
void pnv_user_lists_reach(const char *const *subnets, gdouble *cover4, guint *prefix4, guint *prefix6);

G_END_DECLS

#endif
