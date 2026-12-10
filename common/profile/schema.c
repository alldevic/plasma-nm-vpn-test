/* SPDX-License-Identifier: MIT */
/* Schema 4: the vpn.data and vpn.secrets keys of each service type (design.md, "Profile data schema"). A schema 1
 * profile parses as in 0.1.0: no keys added since, IPv4 only. Schema 3 adds VLESS's transport and flow (9.10) and
 * the routing keys (9.12); schema 4 VLESS's security, TLS and transports other than XHTTP and TCP (10.8). */
#include <stddef.h>
#include <string.h>

#include "pnv-profile.h"

typedef enum {
    T_UINT,
    T_BOOL,
    T_HOST,
    T_SNI,
    T_PORTS,
    T_OBFS,
    T_ALPN,
    T_SHA256_HEX,
    T_IP_LIST,
    T_SECRET,
    T_EXTRA,
    T_PORT,
    T_KEY32,
    T_CIDR_LIST,
    T_AWG_PARAM,
    T_ENUM_LIST,
    T_B64URL32,
    T_SHORT_ID,
    T_URL_PATH,
    T_VLESS_ENCRYPTION,
    T_UUID,
    T_KEEPALIVE,
    T_CHOICE, /* one of choices */
    T_DOMAIN_LIST,
    T_SUBNET_LIST,
    T_NAME_LIST,
    T_APP_LIST,
    T_GRPC_SERVICE,
} FieldType;

typedef struct {
    const char *key;
    FieldType type;
    gsize offset;
    gboolean required;
    guint min, max; /* T_UINT bounds; T_SECRET maximum length; T_IP_LIST, T_CIDR_LIST maximum entries, and for
                     * T_CIDR_LIST the IPv4 entries required */
    const char *list; /* T_EXTRA, T_ENUM_LIST: the prefix of their entries in the protocol's lists */
    gsize offset6;    /* T_IP_LIST, T_CIDR_LIST: where the IPv6 entries go (schema 2) */
    guint since;      /* the schema that added the key; 0: schema 1 */
    const char *const *choices; /* T_CHOICE: the values, NULL-terminated */
    const char *const *later;   /* T_CHOICE: values a later schema added, from later_since on */
    guint later_since;
} Field;

#define AT(member) offsetof(PnvProfile, member)

#define ROUTING_MAX 2000

static const Field common_fields[] = {
    {"server", T_HOST, AT(server), TRUE},
    {"dns", T_IP_LIST, AT(dns), FALSE, 0, 8, .offset6 = AT(dns6)},
    {"kill-switch", T_BOOL, AT(kill_switch)},
    {"allow-lan", T_BOOL, AT(allow_lan)},
    {"mtu", T_UINT, AT(mtu), FALSE, 1280, 9000},
    {"extra", T_EXTRA, AT(extra), .list = "extra/"},
    /* Routing (schema 3, 9.12): the mode, the user's subnets, the names of the lists they came from. */
    {"routing", T_CHOICE, AT(routing), .since = 3, .choices = (const char *const[]){"except-ru", "blocked", NULL}},
    {"direct-subnets", T_SUBNET_LIST, AT(direct4), FALSE, 0, ROUTING_MAX, .offset6 = AT(direct6), .since = 3},
    {"proxied-subnets", T_SUBNET_LIST, AT(proxied4), FALSE, 0, ROUTING_MAX, .offset6 = AT(proxied6), .since = 3},
    {"routing-lists", T_NAME_LIST, AT(routing_lists), FALSE, 0, 32, .since = 3},
    /* Applications that go directly (10.19): only on a connection for one user, which the daemon checks. */
    {"direct-apps", T_APP_LIST, AT(direct_apps), FALSE, 0, 256, .since = 4},
    /* Applications forced through the tunnel in a split mode (11.9): never one that also goes directly. */
    {"proxied-apps", T_APP_LIST, AT(proxied_apps), FALSE, 0, 256, .since = 5},
    {NULL},
};

/* The proxies' routing by name (schema 3, 9.12); AmneziaWG's from schema 4 (10.15), by its session resolver's
 * answers, and before that by address only. */
static const Field routing_domain_fields[] = {
    {"direct-domains", T_DOMAIN_LIST, AT(direct_domains), FALSE, 0, ROUTING_MAX, .since = 3},
    {"proxied-domains", T_DOMAIN_LIST, AT(proxied_domains), FALSE, 0, ROUTING_MAX, .since = 3},
    {NULL},
};

static const Field awg_domain_fields[] = {
    {"direct-domains", T_DOMAIN_LIST, AT(direct_domains), FALSE, 0, ROUTING_MAX, .since = 4},
    {"proxied-domains", T_DOMAIN_LIST, AT(proxied_domains), FALSE, 0, ROUTING_MAX, .since = 4},
    {NULL},
};

static const Field hysteria2_fields[] = {
    {"ports", T_PORTS, AT(hysteria2.ports), TRUE},
    {"hop-interval", T_UINT, AT(hysteria2.hop_interval), FALSE, 5, 3600},
    {"obfs", T_OBFS, AT(hysteria2.obfs_salamander)},
    {"tls-sni", T_SNI, AT(hysteria2.tls_sni)},
    {"tls-alpn", T_ALPN, AT(hysteria2.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(hysteria2.tls_insecure)},
    {"tls-pin-sha256", T_SHA256_HEX, AT(hysteria2.tls_pin_sha256)},
    {"up-mbps", T_UINT, AT(hysteria2.up_mbps), FALSE, 1, 100000},
    {"down-mbps", T_UINT, AT(hysteria2.down_mbps), FALSE, 1, 100000},
    {"ipv6", T_BOOL, AT(ipv6), .since = 2},
    {NULL},
};

static const Field hysteria2_secret_fields[] = {
    {"password", T_SECRET, AT(hysteria2.password), FALSE, 1, 1024},
    {"obfs-password", T_SECRET, AT(hysteria2.obfs_password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret hysteria2_secrets[] = {
    {"password", "Password", NULL},
    {"obfs-password", "Obfuscation password", "obfs"},
    {NULL},
};

static const Field amneziawg_fields[] = {
    {"port", T_PORT, AT(amneziawg.port), TRUE},
    {"address", T_CIDR_LIST, AT(amneziawg.address), TRUE, 1, 8, .offset6 = AT(amneziawg.address6)},
    {"peer-public-key", T_KEY32, AT(amneziawg.peer_public_key), TRUE},
    {"allowed-ips", T_CIDR_LIST, AT(amneziawg.allowed_ips), TRUE, 0, 64, .offset6 = AT(amneziawg.allowed_ips6)},
    {"keepalive", T_KEEPALIVE, AT(amneziawg.keepalive)},
    {NULL},
};

static const Field amneziawg_secret_fields[] = {
    {"private-key", T_KEY32, AT(amneziawg.private_key)},
    {"preshared-key", T_KEY32, AT(amneziawg.preshared_key)},
    {"awg-headerprotectionkey", T_KEY32, AT(amneziawg.header_protection_key)},
    {NULL},
};

static const PnvSecret amneziawg_secrets[] = {
    {"private-key", "Private key", NULL, FALSE},
    {"preshared-key", "Preshared key", NULL, TRUE},
    {"awg-headerprotectionkey", "Header protection key", NULL, TRUE},
    {NULL},
};

static const Field vless_fields[] = {
    {"port", T_PORT, AT(vless.port), TRUE},
    {"encryption", T_VLESS_ENCRYPTION, AT(vless.encryption)},
    {"reality-pbk", T_B64URL32, AT(vless.reality_pbk)},
    {"reality-sid", T_SHORT_ID, AT(vless.reality_sid)},
    {"reality-spx", T_URL_PATH, AT(vless.reality_spx)},
    {"tls-sni", T_SNI, AT(vless.tls_sni), TRUE},
    {"tls-fingerprint", T_ENUM_LIST, AT(vless.tls_fingerprint), .list = "tls-fingerprint/"},
    {"tls-alpn", T_ALPN, AT(vless.tls_alpn), .since = 4},
    /* xray trusts only its own roots and cannot skip the check: a server without a public certificate is pinned. */
    {"tls-pin-sha256", T_SHA256_HEX, AT(vless.tls_pin_sha256), .since = 4},
    {"xhttp-mode", T_ENUM_LIST, AT(vless.xhttp_mode), .list = "xhttp-mode/"},
    {"xhttp-path", T_URL_PATH, AT(vless.xhttp_path)},
    {"xhttp-host", T_SNI, AT(vless.xhttp_host)},
    {"xhttp-extra", T_EXTRA, AT(vless.xhttp_extra), .list = "xhttp-extra/"},
    /* VLESS over TCP (9.10): xray's "raw" transport, with Reality and optionally XTLS Vision. */
    {"transport", T_CHOICE, AT(vless.transport), .since = 3, .choices = (const char *const[]){"xhttp", "raw", NULL},
     .later = (const char *const[]){"ws", "grpc", "httpupgrade", NULL}, .later_since = 4},
    {"flow", T_CHOICE, AT(vless.flow), .since = 3,
     .choices = (const char *const[]){"xtls-rprx-vision", "xtls-rprx-vision-udp443", NULL}},
    /* 10.8: TLS beside Reality, and xray's WebSocket, gRPC and HTTPUpgrade. */
    {"security", T_CHOICE, AT(vless.security), .since = 4, .choices = (const char *const[]){"reality", "tls", NULL}},
    {"ws-path", T_URL_PATH, AT(vless.ws_path), .since = 4},
    {"ws-host", T_SNI, AT(vless.ws_host), .since = 4},
    {"grpc-service", T_GRPC_SERVICE, AT(vless.grpc_service), .since = 4},
    {"httpupgrade-path", T_URL_PATH, AT(vless.hu_path), .since = 4},
    {"httpupgrade-host", T_SNI, AT(vless.hu_host), .since = 4},
    {"ipv6", T_BOOL, AT(ipv6), .since = 2},
    {NULL},
};

static const Field vless_secret_fields[] = {
    {"uuid", T_UUID, AT(vless.uuid)},
    {NULL},
};

static const PnvSecret vless_secrets[] = {
    {"uuid", "User ID (UUID)", NULL, FALSE},
    {NULL},
};

/* TUIC (8.13): a protocol of schema 2, so every key is. */
static const Field tuic_fields[] = {
    {"port", T_PORT, AT(tuic.port), TRUE},
    {"tls-sni", T_SNI, AT(tuic.tls_sni)},
    {"tls-alpn", T_ALPN, AT(tuic.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(tuic.tls_insecure)},
    {"congestion-control", T_ENUM_LIST, AT(tuic.congestion_control), .list = "congestion-control/"},
    {"udp-relay-mode", T_ENUM_LIST, AT(tuic.udp_relay_mode), .list = "udp-relay-mode/"},
    {"zero-rtt", T_BOOL, AT(tuic.zero_rtt)},
    {"heartbeat", T_UINT, AT(tuic.heartbeat), FALSE, 1, 3600},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field tuic_secret_fields[] = {
    {"uuid", T_UUID, AT(tuic.uuid)},
    {"password", T_SECRET, AT(tuic.password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret tuic_secrets[] = {
    {"uuid", "User ID (UUID)", NULL, FALSE},
    {"password", "Password", NULL, TRUE},
    {NULL},
};

/* AnyTLS (8.14): a protocol of schema 2. */
static const Field anytls_fields[] = {
    {"port", T_PORT, AT(anytls.port)},
    {"tls-sni", T_SNI, AT(anytls.tls_sni)},
    {"tls-alpn", T_ALPN, AT(anytls.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(anytls.tls_insecure)},
    {"tls-fingerprint", T_ENUM_LIST, AT(anytls.tls_fingerprint), .list = "tls-fingerprint/"},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field anytls_secret_fields[] = {
    {"password", T_SECRET, AT(anytls.password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret anytls_secrets[] = {
    {"password", "Password", NULL, FALSE},
    {NULL},
};

/* ShadowTLS (8.15): a protocol of schema 2. */
static const Field shadowtls_fields[] = {
    {"port", T_PORT, AT(shadowtls.port), TRUE},
    {"shadowtls-version", T_UINT, AT(shadowtls.version), FALSE, 2, 3},
    {"tls-sni", T_SNI, AT(shadowtls.tls_sni), TRUE},
    {"tls-alpn", T_ALPN, AT(shadowtls.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(shadowtls.tls_insecure)},
    {"tls-fingerprint", T_ENUM_LIST, AT(shadowtls.tls_fingerprint), .list = "tls-fingerprint/"},
    {"ss-method", T_ENUM_LIST, AT(shadowtls.ss_method), .list = "ss-method/"},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field shadowtls_secret_fields[] = {
    {"password", T_SECRET, AT(shadowtls.password), FALSE, 1, 1024},
    {"ss-password", T_SECRET, AT(shadowtls.ss_password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret shadowtls_secrets[] = {
    {"password", "ShadowTLS password", NULL, FALSE},
    {"ss-password", "Shadowsocks password", NULL, FALSE},
    {NULL},
};

/* awg-<parameter> keys, checked against the list entry "awg/awg-<parameter> <config key> <type>". */
static const Field awg_param = {NULL, T_AWG_PARAM, AT(amneziawg.params)};

typedef struct {
    const char *service;
    const Field *fields;
    const Field *secret_fields;
    const PnvSecret *secrets;
    const char *param_prefix; /* data keys with this prefix are allowlisted parameters */
    gboolean proxy;           /* a proxy core: its liveness check queries the first IPv4 DNS server */
    guint since;              /* the schema that added the service type; 0: schema 1. Its profiles never have less. */
    /* Rules across fields, after the fields passed; NULL: none. */
    gboolean (*check)(const PnvProfile *profile, const PnvList *lists, PnvProblem *problem);
} Protocol;

static gboolean fail(PnvProblem *p, PnvCode code, const char *key, const char *detail, gint64 min, gint64 max);

/* A Shadowsocks 2022 method takes a base64 key of the length its list entry gives (8.15); sing-box would refuse
 * another length only when the core starts. */
static gboolean shadowtls_check(const PnvProfile *profile, const PnvList *lists, PnvProblem *p)
{
    const PnvShadowtls *s = &profile->shadowtls;
    g_autofree char *entry = g_strconcat("ss-method/", s->ss_method, NULL);
    const char *const *fields = pnv_list_fields(lists, entry);
    guint length;

    if (!s->ss_password || !fields || !fields[0])
        return TRUE;
    if (!pnv_parse_uint("ss-password", fields[0], 1, 64, &length, NULL))
        return fail(p, PNV_E_LIST_ENTRY, NULL, "ss-method", 0, 0);
    return pnv_parse_base64("ss-password", s->ss_password, length, NULL, p);
}

/* Trojan (9.16a): the keys of one transport only with it; Reality needs its key and the cover name. */
static const Field trojan_fields[] = {
    {"port", T_PORT, AT(trojan.port)},
    {"tls-sni", T_SNI, AT(trojan.tls_sni)},
    {"tls-alpn", T_ALPN, AT(trojan.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(trojan.tls_insecure)},
    {"tls-fingerprint", T_ENUM_LIST, AT(trojan.tls_fingerprint), .list = "tls-fingerprint/"},
    {"reality-pbk", T_B64URL32, AT(trojan.reality_pbk)},
    {"reality-sid", T_SHORT_ID, AT(trojan.reality_sid)},
    {"transport", T_CHOICE, AT(trojan.transport), .choices = (const char *const[]){"tcp", "ws", "grpc", NULL}},
    {"ws-path", T_URL_PATH, AT(trojan.ws_path)},
    {"ws-host", T_SNI, AT(trojan.ws_host)},
    {"grpc-service", T_GRPC_SERVICE, AT(trojan.grpc_service)},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field trojan_secret_fields[] = {
    {"password", T_SECRET, AT(trojan.password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret trojan_secrets[] = {
    {"password", "Password", NULL, FALSE},
    {NULL},
};

static gboolean trojan_check(const PnvProfile *profile, const PnvList *lists G_GNUC_UNUSED, PnvProblem *p)
{
    const PnvTrojan *t = &profile->trojan;
    gboolean ws = g_str_equal(t->transport, "ws"), grpc = g_str_equal(t->transport, "grpc");

    if (!ws && (t->ws_host || !g_str_equal(t->ws_path, "/")))
        return fail(p, PNV_E_NOT_FOR_TRANSPORT, t->ws_host ? "ws-host" : "ws-path", NULL, 0, 0);
    if (!grpc && t->grpc_service)
        return fail(p, PNV_E_NOT_FOR_TRANSPORT, "grpc-service", NULL, 0, 0);
    if (t->reality_sid && !t->reality_pbk)
        return fail(p, PNV_E_MISSING, "reality-pbk", NULL, 0, 0);
    if (t->reality_pbk && !t->tls_sni)
        return fail(p, PNV_E_MISSING, "tls-sni", NULL, 0, 0);
    return TRUE;
}

/* VMess (10.10): a schema 4 service type on sing-box; the keys of one transport only with it, the TLS keys only with
 * TLS. The ciphers none and zero are not in the choice: VMess without TLS is encrypted by its own cipher only. */
static const Field vmess_fields[] = {
    {"port", T_PORT, AT(vmess.port), TRUE},
    {"cipher", T_CHOICE, AT(vmess.cipher), .choices = (const char *const[]){"auto", "aes-128-gcm", "chacha20-poly1305", NULL}},
    {"security", T_CHOICE, AT(vmess.security), .choices = (const char *const[]){"tls", NULL}},
    {"tls-sni", T_SNI, AT(vmess.tls_sni)},
    {"tls-alpn", T_ALPN, AT(vmess.tls_alpn)},
    {"tls-insecure", T_BOOL, AT(vmess.tls_insecure)},
    {"tls-fingerprint", T_ENUM_LIST, AT(vmess.tls_fingerprint), .list = "tls-fingerprint/"},
    {"transport", T_CHOICE, AT(vmess.transport), .choices = (const char *const[]){"tcp", "ws", "grpc", "httpupgrade", NULL}},
    {"ws-path", T_URL_PATH, AT(vmess.ws_path)},
    {"ws-host", T_SNI, AT(vmess.ws_host)},
    {"grpc-service", T_GRPC_SERVICE, AT(vmess.grpc_service)},
    {"httpupgrade-path", T_URL_PATH, AT(vmess.hu_path)},
    {"httpupgrade-host", T_SNI, AT(vmess.hu_host)},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field vmess_secret_fields[] = {
    {"uuid", T_UUID, AT(vmess.uuid)},
    {NULL},
};

static const PnvSecret vmess_secrets[] = {
    {"uuid", "User ID (UUID)", NULL, FALSE},
    {NULL},
};

static gboolean vmess_check(const PnvProfile *profile, const PnvList *lists G_GNUC_UNUSED, PnvProblem *p)
{
    const PnvVmess *v = &profile->vmess;
    const char *t = v->transport, *stray = NULL;

    if (!g_str_equal(t, "ws") && (v->ws_host || !g_str_equal(v->ws_path, "/")))
        stray = v->ws_host ? "ws-host" : "ws-path";
    else if (!g_str_equal(t, "grpc") && v->grpc_service)
        stray = "grpc-service";
    else if (!g_str_equal(t, "httpupgrade") && (v->hu_host || !g_str_equal(v->hu_path, "/")))
        stray = v->hu_host ? "httpupgrade-host" : "httpupgrade-path";
    if (stray)
        return fail(p, PNV_E_NOT_FOR_TRANSPORT, stray, NULL, 0, 0);
    if (!v->security && (v->tls_sni || v->tls_alpn || v->tls_insecure))
        return fail(p, PNV_E_NOT_FOR_SECURITY, v->tls_sni ? "tls-sni" : v->tls_alpn ? "tls-alpn" : "tls-insecure", NULL,
                    0, 0);
    return TRUE;
}

/* Shadowsocks (9.16b). */
static const Field shadowsocks_fields[] = {
    {"port", T_PORT, AT(shadowsocks.port), TRUE},
    {"ss-method", T_ENUM_LIST, AT(shadowsocks.method), TRUE, .list = "ss-method/"},
    {"udp-over-tcp", T_BOOL, AT(shadowsocks.udp_over_tcp)},
    {"ipv6", T_BOOL, AT(ipv6)},
    {NULL},
};

static const Field shadowsocks_secret_fields[] = {
    {"password", T_SECRET, AT(shadowsocks.password), FALSE, 1, 1024},
    {NULL},
};

static const PnvSecret shadowsocks_secrets[] = {
    {"password", "Password", NULL, FALSE},
    {NULL},
};

/* A 2022 method's key is base64 of the length its list entry names; an AEAD method takes any password. */
static gboolean ss_key_check(const char *method, const char *key, const char *secret, const PnvList *lists, PnvProblem *p)
{
    g_autofree char *entry = g_strconcat("ss-method/", method, NULL);
    const char *const *fields = pnv_list_fields(lists, entry);
    guint length;

    if (!secret || !fields || !fields[0])
        return TRUE;
    if (!pnv_parse_uint(key, fields[0], 1, 64, &length, NULL))
        return fail(p, PNV_E_LIST_ENTRY, NULL, "ss-method", 0, 0);
    return pnv_parse_base64(key, secret, length, NULL, p);
}

static gboolean shadowsocks_check(const PnvProfile *profile, const PnvList *lists, PnvProblem *p)
{
    return ss_key_check(profile->shadowsocks.method, "password", profile->shadowsocks.password, lists, p);
}

/* The keys of a transport only with it, flow only with raw (9.10, 10.8); the defaults of xhttp-mode and of the
 * paths count as unset. Reality over raw, XHTTP and gRPC, as xray has it; TLS over every transport but raw, which
 * 10.4 did not take. */
static gboolean vless_check(const PnvProfile *profile, const PnvList *lists G_GNUC_UNUSED, PnvProblem *p)
{
    const PnvVless *v = &profile->vless;
    const char *t = v->transport, *stray = NULL;

    if (!g_str_equal(t, "xhttp") &&
        (v->xhttp_host || v->xhttp_extra || !g_str_equal(v->xhttp_path, "/") || !g_str_equal(v->xhttp_mode, "auto")))
        stray = v->xhttp_host ? "xhttp-host" : v->xhttp_extra ? "xhttp-extra"
                : !g_str_equal(v->xhttp_path, "/") ? "xhttp-path" : "xhttp-mode";
    else if (!g_str_equal(t, "raw") && v->flow)
        stray = "flow";
    else if (!g_str_equal(t, "ws") && (v->ws_host || !g_str_equal(v->ws_path, "/")))
        stray = v->ws_host ? "ws-host" : "ws-path";
    else if (!g_str_equal(t, "grpc") && v->grpc_service)
        stray = "grpc-service";
    else if (!g_str_equal(t, "httpupgrade") && (v->hu_host || !g_str_equal(v->hu_path, "/")))
        stray = v->hu_host ? "httpupgrade-host" : "httpupgrade-path";
    if (stray)
        return fail(p, PNV_E_NOT_FOR_TRANSPORT, stray, NULL, 0, 0);
    if (g_str_equal(v->security, "reality")) {
        if (g_str_equal(t, "ws") || g_str_equal(t, "httpupgrade") || v->tls_alpn || v->tls_pin_sha256)
            return fail(p, PNV_E_NOT_FOR_SECURITY,
                        v->tls_alpn ? "tls-alpn" : v->tls_pin_sha256 ? "tls-pin-sha256" : "transport", NULL, 0, 0);
        return v->reality_pbk || fail(p, PNV_E_MISSING, "reality-pbk", NULL, 0, 0);
    }
    if (g_str_equal(t, "raw") || v->reality_pbk || v->reality_sid || v->reality_spx)
        return fail(p, PNV_E_NOT_FOR_SECURITY,
                    v->reality_pbk ? "reality-pbk" : v->reality_sid ? "reality-sid"
                    : v->reality_spx ? "reality-spx" : "transport",
                    NULL, 0, 0);
    return TRUE;
}

static const Protocol protocols[] = {
    {PNV_SERVICE_HYSTERIA2, hysteria2_fields, hysteria2_secret_fields, hysteria2_secrets, NULL, TRUE},
    {PNV_SERVICE_AMNEZIAWG, amneziawg_fields, amneziawg_secret_fields, amneziawg_secrets, "awg-", FALSE},
    {PNV_SERVICE_VLESS, vless_fields, vless_secret_fields, vless_secrets, NULL, TRUE, 0, vless_check},
    {PNV_SERVICE_TUIC, tuic_fields, tuic_secret_fields, tuic_secrets, NULL, TRUE, 2},
    {PNV_SERVICE_ANYTLS, anytls_fields, anytls_secret_fields, anytls_secrets, NULL, TRUE, 2},
    {PNV_SERVICE_SHADOWTLS, shadowtls_fields, shadowtls_secret_fields, shadowtls_secrets, NULL, TRUE, 2,
     shadowtls_check},
    {PNV_SERVICE_TROJAN, trojan_fields, trojan_secret_fields, trojan_secrets, NULL, TRUE, 3, trojan_check},
    {PNV_SERVICE_VMESS, vmess_fields, vmess_secret_fields, vmess_secrets, NULL, TRUE, 4, vmess_check},
    {PNV_SERVICE_SHADOWSOCKS, shadowsocks_fields, shadowsocks_secret_fields, shadowsocks_secrets, NULL, TRUE, 3,
     shadowsocks_check},
};

static gboolean fail(PnvProblem *p, PnvCode code, const char *key, const char *detail, gint64 min, gint64 max)
{
    if (p) {
        pnv_problem_clear(p);
        *p = (PnvProblem){code, g_strdup(key), g_strdup(detail), -1, min, max};
    }
    return FALSE;
}

static const Field *domain_fields(const Protocol *protocol)
{
    return protocol->proxy ? routing_domain_fields : awg_domain_fields;
}

static const Protocol *find_protocol(const char *service)
{
    for (gsize i = 0; i < G_N_ELEMENTS(protocols); i++)
        if (g_strcmp0(protocols[i].service, service) == 0)
            return &protocols[i];
    return NULL;
}

const PnvSecret *pnv_service_secrets(const char *service)
{
    const Protocol *protocol = find_protocol(service);
    return protocol ? protocol->secrets : NULL;
}

char **pnv_service_keys(const char *service)
{
    const Protocol *protocol = find_protocol(service);
    g_autoptr(GStrvBuilder) keys = g_strv_builder_new();

    if (!protocol)
        return NULL;
    for (const Field *const *fields = (const Field *const[]){common_fields, protocol->fields, protocol->secret_fields,
                                                               domain_fields(protocol), NULL};
         *fields; fields++)
        for (const Field *f = *fields; f->key; f++)
            g_strv_builder_add(keys, f->key);
    return g_strv_builder_end(keys);
}

static const Field *find_in(const Field *fields, const char *key)
{
    for (const Field *f = fields; f->key; f++)
        if (strcmp(f->key, key) == 0)
            return f;
    return NULL;
}

static const Field *find_data_field(const Protocol *protocol, const char *key, const PnvList *allowlist)
{
    const Field *f = find_in(common_fields, key);

    if (!f)
        f = find_in(protocol->fields, key);
    if (!f)
        f = find_in(domain_fields(protocol), key);
    if (!f && protocol->param_prefix && g_str_has_prefix(key, protocol->param_prefix)) {
        g_autofree char *entry = g_strconcat("awg/", key, NULL);
        if (pnv_list_contains(allowlist, entry))
            f = &awg_param;
    }
    return f;
}

static void param_free(gpointer data)
{
    PnvAwgParam *param = data;
    g_free(param->key);
    g_free(param->value);
    g_free(param);
}

/* N or N-M within 0..max, N <= M. */
static gboolean parse_range(const char *key, const char *value, guint max, PnvProblem *p)
{
    g_auto(GStrv) ends = g_strsplit(value, "-", 3);
    guint lo, hi;

    if (!ends[0] || (ends[1] && ends[2]))
        return fail(p, PNV_E_BAD_NUMBER, key, NULL, 0, max);
    if (!pnv_parse_uint(key, ends[0], 0, max, &lo, p) || (ends[1] && !pnv_parse_uint(key, ends[1], 0, max, &hi, p)))
        return FALSE;
    if (ends[1] && hi < lo)
        return fail(p, PNV_E_BAD_PORT_RANGE, key, NULL, 0, max);
    return TRUE;
}

/* An X25519 public key as Xray writes it: base64url without padding, 43 characters. */
static gboolean check_b64url32(const char *key, const char *value, PnvProblem *p)
{
    g_autofree char *std = g_strdup(value);
    g_autofree char *padded = NULL;

    if (strlen(value) != 43)
        return fail(p, PNV_E_BAD_LENGTH, key, NULL, 32, 32);
    for (char *c = std; *c; c++) {
        if (*c == '-')
            *c = '+';
        else if (*c == '_')
            *c = '/';
        else if (*c == '+' || *c == '/')
            return fail(p, PNV_E_BAD_BASE64, key, NULL, 0, 0);
    }
    padded = g_strconcat(std, "=", NULL);
    return pnv_parse_base64(key, padded, 32, NULL, p);
}

static gboolean valid_uuid(const char *s)
{
    static const char shape[] = "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx";

    if (strlen(s) != sizeof shape - 1)
        return FALSE;
    for (gsize i = 0; shape[i]; i++)
        if (shape[i] == '-' ? s[i] != '-' : !g_ascii_isxdigit(s[i]))
            return FALSE;
    return TRUE;
}

/* Types of the AmneziaWG allowlist (amneziawg-tools v3.1 src/config.c and type.c). */
static gboolean check_param(const char *key, const char *type, const char *value, PnvProblem *p)
{
    guint n;

    if (g_strcmp0(type, "uint16") == 0)
        return pnv_parse_uint(key, value, 0, 65535, &n, p);
    if (g_strcmp0(type, "u16range") == 0)
        return parse_range(key, value, 65535, p);
    if (g_strcmp0(type, "u32range") == 0)
        return parse_range(key, value, G_MAXUINT32, p);
    if (g_strcmp0(type, "onoff") == 0)
        return g_str_equal(value, "on") || g_str_equal(value, "off") ? TRUE : fail(p, PNV_E_BAD_ENUM, key, NULL, 0, 0);
    if (g_strcmp0(type, "chain") == 0) {
        /* Tag chains like <b 0x...><r 16>: printable ASCII, parsed by amneziawg-go; no '#', which starts a
         * comment in the awg config, and no '=' or '[', which would read as another key or section. */
        for (const char *c = value; *c; c++)
            if ((guchar)*c < 0x20 || (guchar)*c > 0x7e || strchr("#=[]", *c))
                return fail(p, PNV_E_BAD_CHAIN, key, NULL, 0, 0);
        return TRUE;
    }
    return fail(p, PNV_E_LIST_ENTRY, key, NULL, 0, 0);
}

/* "<secret>-flags": NM's NMSettingSecretFlags, 0–7. */
static const Field *flags_of(const Protocol *protocol, const char *key)
{
    g_autofree char *base = g_str_has_suffix(key, "-flags") ? g_strndup(key, strlen(key) - 6) : NULL;
    return base ? find_in(protocol->secret_fields, base) : NULL;
}

/* Validates one value (already known not to be empty) and stores it in the profile. */
static gboolean apply(const Field *f, const char *key, const char *value, const PnvList *allowlist,
                      PnvProfile *profile, PnvProblem *p)
{
    void *at = (char *)profile + f->offset, *at6 = (char *)profile + f->offset6;
    gsize max = f->type == T_EXTRA ? 8192
                : f->type == T_SECRET ? f->max
                : f->type == T_AWG_PARAM || f->type == T_VLESS_ENCRYPTION ? 4096 /* ML-KEM-768 keys: ~1.6 KB */
                : f->type == T_DOMAIN_LIST || f->type == T_SUBNET_LIST ? 65536 /* 2000 entries (9.12) */
                : f->type == T_NAME_LIST ? 4096
                : f->type == T_APP_LIST ? 65536
                : 255;

    if (!pnv_check_string(key, value, max, p))
        return FALSE;
    switch (f->type) {
    case T_UINT:
        return pnv_parse_uint(key, value, f->min, f->max, at, p);
    case T_KEEPALIVE: {
        /* Seconds, 0 for off; a range (AmneziaWG 3.1, picked anew by amneziawg-go) needs schema 2 (8.18). */
        guint n;
        if (profile->schema < 2 ? !pnv_parse_uint(key, value, 0, 65535, &n, p) : !parse_range(key, value, 65535, p))
            return FALSE;
        g_free(*(char **)at);
        *(char **)at = g_str_equal(value, "0") ? NULL : g_strdup(value);
        return TRUE;
    }
    case T_BOOL:
        return pnv_parse_bool(key, value, at, p);
    case T_HOST:
        if (!pnv_check_host(key, value, p))
            return FALSE;
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_SNI:
        /* A name, never an address literal: TLS sends no SNI for those. */
        if (!pnv_check_host(key, value, p))
            return FALSE;
        if (g_hostname_is_ip_address(value))
            return fail(p, PNV_E_BAD_HOST, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_PORTS:
        g_clear_pointer((GArray **)at, g_array_unref);
        return pnv_parse_ports(key, value, at, p);
    case T_OBFS:
        if (strcmp(value, "salamander") != 0)
            return fail(p, PNV_E_BAD_ENUM, key, NULL, 0, 0);
        *(gboolean *)at = TRUE;
        return TRUE;
    case T_ALPN:
        g_clear_pointer((GPtrArray **)at, g_ptr_array_unref);
        return pnv_parse_alpn(key, value, at, p);
    case T_SHA256_HEX:
        g_clear_pointer((GBytes **)at, g_bytes_unref);
        return pnv_parse_hex(key, value, 32, at, p);
    case T_IP_LIST:
        g_clear_pointer((GPtrArray **)at, g_ptr_array_unref);
        if (profile->schema < 2)
            return pnv_parse_ip4_list(key, value, f->max, at, p);
        g_clear_pointer((GPtrArray **)at6, g_ptr_array_unref);
        return pnv_parse_ip_list(key, value, f->max, at, at6, p);
    case T_SECRET:
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_EXTRA:
        g_clear_pointer((JsonObject **)at, json_object_unref);
        return pnv_parse_extra(key, value, allowlist, f->list, at, p);
    case T_PORT:
        return pnv_parse_port(key, value, at, p);
    case T_KEY32:
        if (!pnv_parse_base64(key, value, 32, NULL, p))
            return FALSE;
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_CIDR_LIST: {
        guint skipped;
        g_clear_pointer((GArray **)at, g_array_unref);
        if (profile->schema < 2) {
            if (!pnv_parse_cidr_list_v4(key, value, f->max, at, &skipped, p))
                return FALSE;
            profile->amneziawg.skipped_ipv6 += skipped;
        } else {
            g_clear_pointer((GArray **)at6, g_array_unref);
            if (!pnv_parse_cidr_list(key, value, f->max, at, at6, p))
                return FALSE;
        }
        if ((*(GArray **)at)->len < f->min || (!(*(GArray **)at)->len && !*(GArray **)at6))
            return fail(p, PNV_E_MISSING, key, NULL, 0, 0);
        return TRUE;
    }
    case T_DOMAIN_LIST:
        g_clear_pointer((GPtrArray **)at, g_ptr_array_unref);
        return pnv_parse_domain_list(key, value, f->max, at, p);
    case T_NAME_LIST:
        g_clear_pointer((GPtrArray **)at, g_ptr_array_unref);
        return pnv_parse_name_list(key, value, f->max, at, p);
    case T_APP_LIST:
        g_clear_pointer((GPtrArray **)at, g_ptr_array_unref);
        if (!pnv_parse_app_list(key, value, f->max, at, p))
            return FALSE;
        /* A Flatpak entry from schema 6 (12.12). */
        for (guint i = 0; profile->schema < 6 && i < (*(GPtrArray **)at)->len; i++)
            if (g_str_has_prefix((*(GPtrArray **)at)->pdata[i], PNV_FLATPAK)) {
                fail(p, PNV_E_BAD_APP, key, NULL, 0, 0);
                if (p)
                    p->position = i;
                return FALSE;
            }
        return TRUE;
    case T_SUBNET_LIST:
        g_clear_pointer((GArray **)at, g_array_unref);
        g_clear_pointer((GArray **)at6, g_array_unref);
        return pnv_parse_subnet_list(key, value, f->max, at, at6, p);
    case T_CHOICE:
        if (!g_strv_contains(f->choices, value) &&
            !(f->later && g_strv_contains(f->later, value) && profile->schema >= f->later_since))
            return fail(p, PNV_E_BAD_ENUM, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_ENUM_LIST: {
        g_autofree char *entry = g_strconcat(f->list, value, NULL);
        if (!pnv_list_contains(allowlist, entry))
            return fail(p, PNV_E_BAD_ENUM, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    }
    case T_B64URL32:
        if (!check_b64url32(key, value, p))
            return FALSE;
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_SHORT_ID:
        if (strlen(value) > 16 || strlen(value) % 2 || strspn(value, "0123456789abcdefABCDEF") != strlen(value))
            return fail(p, PNV_E_BAD_HEX, key, NULL, 0, 16);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_GRPC_SERVICE:
        /* A gRPC service name: printable ASCII without spaces, not a path. */
        if (value[0] == '/' || strlen(value) > 256)
            return fail(p, PNV_E_BAD_GRPC_SERVICE, key, NULL, 0, 0);
        for (const char *c = value; *c; c++)
            if ((guchar)*c <= 0x20 || (guchar)*c > 0x7e)
                return fail(p, PNV_E_BAD_GRPC_SERVICE, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_URL_PATH:
        /* An HTTP path: starts with '/', printable ASCII without spaces. */
        if (value[0] != '/')
            return fail(p, PNV_E_BAD_PATH, key, NULL, 0, 0);
        for (const char *c = value; *c; c++)
            if ((guchar)*c <= 0x20 || (guchar)*c > 0x7e)
                return fail(p, PNV_E_BAD_PATH, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_VLESS_ENCRYPTION:
        /* "none", or the client string of VLESS Encryption: mlkem768x25519plus.<mode>.<rtt>[.<padding>...].<key> */
        if (!g_str_equal(value, "none") && !(g_str_has_prefix(value, "mlkem768x25519plus.") &&
                                             strspn(value, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                                                           "0123456789._-") == strlen(value)))
            return fail(p, PNV_E_BAD_ENCRYPTION, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_UUID:
        if (!valid_uuid(value))
            return fail(p, PNV_E_BAD_HEX, key, NULL, 0, 0);
        g_free(*(char **)at);
        *(char **)at = g_strdup(value);
        return TRUE;
    case T_AWG_PARAM: {
        g_autofree char *entry = g_strconcat("awg/", key, NULL);
        const char *const *fields = pnv_list_fields(allowlist, entry);
        PnvAwgParam *param;

        if (!fields || !fields[0] || !fields[1])
            return fail(p, PNV_E_UNKNOWN_KEY, key, NULL, 0, 0);
        if (!check_param(key, fields[1], value, p))
            return FALSE;
        if (!*(GPtrArray **)at)
            *(GPtrArray **)at = g_ptr_array_new_with_free_func(param_free);
        param = g_new(PnvAwgParam, 1);
        *param = (PnvAwgParam){g_strdup(fields[0]), g_strdup(value)};
        g_ptr_array_add(*(GPtrArray **)at, param);
        return TRUE;
    }
    }
    g_assert_not_reached();
}

static PnvProfile *profile_new(const char *service)
{
    PnvProfile *profile = g_new0(PnvProfile, 1);

    profile->service = service;
    profile->schema = PNV_SCHEMA_VERSION;
    profile->allow_lan = TRUE;
    profile->hysteria2.hop_interval = 30;
    profile->vless.encryption = g_strdup("none");
    profile->vless.tls_fingerprint = g_strdup("chrome");
    profile->vless.xhttp_mode = g_strdup("auto");
    profile->vless.xhttp_path = g_strdup("/");
    profile->vless.transport = g_strdup("xhttp");
    profile->vless.security = g_strdup("reality");
    profile->vless.ws_path = g_strdup("/");
    profile->vless.hu_path = g_strdup("/");
    profile->tuic.congestion_control = g_strdup("cubic");
    profile->tuic.udp_relay_mode = g_strdup("native");
    profile->anytls.port = 443;
    profile->anytls.tls_fingerprint = g_strdup("chrome");
    profile->vmess.cipher = g_strdup("auto");
    profile->vmess.tls_fingerprint = g_strdup("chrome");
    profile->vmess.transport = g_strdup("tcp");
    profile->vmess.ws_path = g_strdup("/");
    profile->vmess.hu_path = g_strdup("/");
    profile->trojan.port = 443;
    profile->trojan.tls_fingerprint = g_strdup("chrome");
    profile->trojan.transport = g_strdup("tcp");
    profile->trojan.ws_path = g_strdup("/");
    profile->shadowtls.version = 3;
    profile->shadowtls.tls_fingerprint = g_strdup("chrome");
    profile->shadowtls.ss_method = g_strdup("2022-blake3-aes-128-gcm");
    return profile;
}

/* Secrets are wiped before they are freed. */
static void wipe(char *secret)
{
    if (secret)
        explicit_bzero(secret, strlen(secret));
    g_free(secret);
}

void pnv_profile_free(PnvProfile *profile)
{
    if (!profile)
        return;
    g_free(profile->server);
    g_clear_pointer(&profile->dns, g_ptr_array_unref);
    g_clear_pointer(&profile->dns6, g_ptr_array_unref);
    g_clear_pointer(&profile->extra, json_object_unref);
    g_clear_pointer(&profile->hysteria2.ports, g_array_unref);
    g_free(profile->hysteria2.tls_sni);
    g_clear_pointer(&profile->hysteria2.tls_alpn, g_ptr_array_unref);
    g_clear_pointer(&profile->hysteria2.tls_pin_sha256, g_bytes_unref);
    wipe(profile->hysteria2.password);
    wipe(profile->hysteria2.obfs_password);
    g_clear_pointer(&profile->amneziawg.address, g_array_unref);
    g_clear_pointer(&profile->amneziawg.address6, g_array_unref);
    g_free(profile->amneziawg.peer_public_key);
    g_clear_pointer(&profile->amneziawg.allowed_ips, g_array_unref);
    g_clear_pointer(&profile->amneziawg.allowed_ips6, g_array_unref);
    g_clear_pointer(&profile->amneziawg.params, g_ptr_array_unref);
    g_free(profile->amneziawg.keepalive);
    wipe(profile->amneziawg.private_key);
    wipe(profile->amneziawg.preshared_key);
    wipe(profile->amneziawg.header_protection_key);
    g_free(profile->vless.encryption);
    g_free(profile->vless.reality_pbk);
    g_free(profile->vless.reality_sid);
    g_free(profile->vless.reality_spx);
    g_free(profile->vless.tls_sni);
    g_free(profile->vless.tls_fingerprint);
    g_free(profile->vless.transport);
    g_free(profile->vless.flow);
    g_free(profile->vless.security);
    g_clear_pointer(&profile->vless.tls_alpn, g_ptr_array_unref);
    g_clear_pointer(&profile->vless.tls_pin_sha256, g_bytes_unref);
    g_free(profile->vless.ws_path);
    g_free(profile->vless.ws_host);
    g_free(profile->vless.grpc_service);
    g_free(profile->vless.hu_path);
    g_free(profile->vless.hu_host);
    g_free(profile->routing);
    g_clear_pointer(&profile->direct_domains, g_ptr_array_unref);
    g_clear_pointer(&profile->proxied_apps, g_ptr_array_unref);
    g_clear_pointer(&profile->proxied_domains, g_ptr_array_unref);
    g_clear_pointer(&profile->routing_lists, g_ptr_array_unref);
    g_clear_pointer(&profile->direct_apps, g_ptr_array_unref);
    g_clear_pointer(&profile->direct4, g_array_unref);
    g_clear_pointer(&profile->direct6, g_array_unref);
    g_clear_pointer(&profile->proxied4, g_array_unref);
    g_clear_pointer(&profile->proxied6, g_array_unref);
    g_free(profile->vless.xhttp_mode);
    g_free(profile->vless.xhttp_path);
    g_free(profile->vless.xhttp_host);
    g_clear_pointer(&profile->vless.xhttp_extra, json_object_unref);
    wipe(profile->vless.uuid);
    g_free(profile->tuic.tls_sni);
    g_clear_pointer(&profile->tuic.tls_alpn, g_ptr_array_unref);
    g_free(profile->tuic.congestion_control);
    g_free(profile->tuic.udp_relay_mode);
    wipe(profile->tuic.uuid);
    wipe(profile->tuic.password);
    g_free(profile->anytls.tls_sni);
    g_clear_pointer(&profile->anytls.tls_alpn, g_ptr_array_unref);
    g_free(profile->anytls.tls_fingerprint);
    wipe(profile->anytls.password);
    g_free(profile->shadowtls.tls_sni);
    g_clear_pointer(&profile->shadowtls.tls_alpn, g_ptr_array_unref);
    g_free(profile->shadowtls.tls_fingerprint);
    g_free(profile->shadowtls.ss_method);
    wipe(profile->shadowtls.password);
    wipe(profile->shadowtls.ss_password);
    g_free(profile->vmess.cipher);
    g_free(profile->vmess.security);
    g_free(profile->vmess.tls_sni);
    g_clear_pointer(&profile->vmess.tls_alpn, g_ptr_array_unref);
    g_free(profile->vmess.tls_fingerprint);
    g_free(profile->vmess.transport);
    g_free(profile->vmess.ws_path);
    g_free(profile->vmess.ws_host);
    g_free(profile->vmess.grpc_service);
    g_free(profile->vmess.hu_path);
    g_free(profile->vmess.hu_host);
    wipe(profile->vmess.uuid);
    g_free(profile->trojan.tls_sni);
    g_clear_pointer(&profile->trojan.tls_alpn, g_ptr_array_unref);
    g_free(profile->trojan.tls_fingerprint);
    g_free(profile->trojan.reality_pbk);
    g_free(profile->trojan.reality_sid);
    g_free(profile->trojan.transport);
    g_free(profile->trojan.ws_path);
    g_free(profile->trojan.ws_host);
    g_free(profile->trojan.grpc_service);
    wipe(profile->trojan.password);
    g_free(profile->shadowsocks.method);
    wipe(profile->shadowsocks.password);
    g_free(profile);
}

static gint compare_keys(gconstpointer a, gconstpointer b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* The keys in a fixed order, so that the first problem reported does not depend on hashing. */
static GPtrArray *sorted_keys(GHashTable *table)
{
    GPtrArray *keys = g_ptr_array_new();
    GHashTableIter iter;
    gpointer key;

    if (table) {
        g_hash_table_iter_init(&iter, table);
        while (g_hash_table_iter_next(&iter, &key, NULL))
            g_ptr_array_add(keys, key);
    }
    g_ptr_array_sort(keys, compare_keys);
    return keys;
}

static gboolean check_schema(GHashTable *data, guint *schema, PnvProblem *p)
{
    const char *value = data ? g_hash_table_lookup(data, "schema") : NULL;

    /* Without the key: schema 1, as profiles written by hand for 0.1.0. */
    *schema = 1;
    if (!value || !*value)
        return TRUE;
    if (!pnv_check_string("schema", value, 16, p) || !pnv_parse_uint("schema", value, 1, G_MAXINT, schema, p))
        return FALSE;
    if (*schema > PNV_SCHEMA_VERSION)
        return fail(p, PNV_E_SCHEMA_TOO_NEW, "schema", NULL, 1, PNV_SCHEMA_VERSION);
    return TRUE;
}

/* The liveness check of a proxy queries the first IPv4 DNS server (design.md, "IPv6 inside the tunnel"). */
static gboolean check_dns(const Protocol *protocol, const PnvProfile *profile, PnvProblem *p)
{
    if (protocol->proxy && profile->dns6 && !profile->dns)
        return fail(p, PNV_E_DNS_NO_IP4, "dns", NULL, 0, 0);
    return TRUE;
}

/* An application goes one way (11.9): one in both lists is refused, not resolved by precedence. */
/* The applications whose main process moves itself out of the unit Plasma starts it in, into a scope of another name
 * (11.11, 12.6, checked in the VM). A shared name, one other programs move into too (Chromium's own, which Opera,
 * Brave, Edge and Yandex Browser take), only forces: in a direct list it would send them around the VPN (0.5.1).
 * since: the schema a forced entry needs (6 where only 0.6.0 follows it, 12.10); added: the schema the alias came
 * with, so that a profile older than it is not refused for an overlap it makes (12.11). */
static const struct {
    const char *id;
    const char *const alias[2];
    gboolean shared;
    guint since, added;
} moves[] = {
    {"chromium", {"org.chromium.Chromium", NULL}, TRUE, 5, 5},
    {"opera", {"org.chromium.Chromium", NULL}, TRUE, 6, 6},
    {"signal-desktop", {"signal", NULL}, TRUE, 6, 6},
    {"google-chrome", {"com.google.Chrome", NULL}, FALSE, 5, 6},
    {"vivaldi-stable", {"com.vivaldi.Vivaldi", NULL}, FALSE, 5, 6},
};

/* Started through the session bus (DBusActivatable), so it runs in the bus's own unit with every other activated
 * service (12.6): Telegram's builds from Debian, Flathub and its site (which adds "._<hash>" to its id). */
static const char *const unfollowed[] = {"org.telegram.desktop", NULL};

const char *const *pnv_app_aliases(const char *desktop_id, gboolean direct, guint schema)
{
    static const char *const none[] = {NULL};

    for (gsize i = 0; i < G_N_ELEMENTS(moves); i++)
        if (g_str_equal(moves[i].id, desktop_id) && !(direct && moves[i].shared) && moves[i].added <= schema)
            return moves[i].alias;
    return none;
}

gboolean pnv_app_shared(const char *name)
{
    for (gsize i = 0; i < G_N_ELEMENTS(moves); i++)
        if (moves[i].shared && g_str_equal(moves[i].alias[0], name))
            return TRUE;
    return FALSE;
}

guint pnv_app_since(const char *desktop_id)
{
    for (gsize i = 0; i < G_N_ELEMENTS(moves); i++)
        if (g_str_equal(moves[i].id, desktop_id))
            return moves[i].since;
    return 5;
}

gboolean pnv_app_followed(const char *desktop_id)
{
    if (g_str_has_prefix(desktop_id, PNV_FLATPAK))
        desktop_id += strlen(PNV_FLATPAK);
    for (const char *const *u = unfollowed; *u; u++)
        if (g_str_equal(desktop_id, *u) ||
            (g_str_has_prefix(desktop_id, *u) && g_str_has_prefix(desktop_id + strlen(*u), "._")))
            return FALSE;
    return TRUE;
}

gboolean pnv_app_same(const char *forced, const char *direct, guint schema)
{
    const char *const *f = pnv_app_aliases(forced, FALSE, schema), *const *d = pnv_app_aliases(direct, TRUE, schema);

    return g_str_equal(forced, direct) || g_strv_contains(f, direct) || g_strv_contains(d, forced) ||
           (*f && g_strv_contains(d, *f));
}

static gboolean check_apps(const PnvProfile *profile, PnvProblem *p)
{
    if (!profile->direct_apps || !profile->proxied_apps)
        return TRUE;
    for (guint i = 0; i < profile->proxied_apps->len; i++)
        for (guint j = 0; j < profile->direct_apps->len; j++)
            if (pnv_app_same(profile->proxied_apps->pdata[i], profile->direct_apps->pdata[j], profile->schema))
                return fail(p, PNV_E_APP_BOTH, "proxied-apps", profile->proxied_apps->pdata[i], 0, 0);
    return TRUE;
}

/* Required fields are pointers (set means not NULL) or ports (set means not 0). */
static gboolean check_required(const Field *fields, PnvProfile *profile, PnvProblem *p)
{
    for (const Field *f = fields; f->key; f++) {
        void *at = (char *)profile + f->offset;
        if (f->required && (f->type == T_PORT ? *(guint16 *)at == 0 : *(void **)at == NULL))
            return fail(p, PNV_E_MISSING, f->key, NULL, 0, 0);
    }
    return TRUE;
}

static PnvProfile *parse(const char *service, GHashTable *data, GHashTable *secrets,
                         const PnvList *allowlist, PnvProblem *p, gboolean need_secrets)
{
    const Protocol *protocol = find_protocol(service);
    g_autoptr(PnvProfile) profile = NULL;
    g_autoptr(GPtrArray) data_keys = NULL, secret_keys = NULL;
    guint schema;

    if (!protocol) {
        fail(p, PNV_E_UNKNOWN_SERVICE, NULL, service, 0, 0);
        return NULL;
    }
    if (!check_schema(data, &schema, p))
        return NULL;
    schema = MAX(schema, protocol->since);
    profile = profile_new(protocol->service);
    profile->schema = schema;
    data_keys = sorted_keys(data);
    for (guint i = 0; i < data_keys->len; i++) {
        const char *key = data_keys->pdata[i], *value = g_hash_table_lookup(data, key);
        const Field *f;
        guint flags;

        if (strcmp(key, "schema") == 0)
            continue;
        if (flags_of(protocol, key)) {
            if (!pnv_check_string(key, value, 16, p))
                return NULL;
            if (!pnv_parse_uint(key, value, 0, 7, &flags, NULL)) {
                fail(p, PNV_E_BAD_FLAGS, key, NULL, 0, 7);
                return NULL;
            }
            continue;
        }
        f = find_data_field(protocol, key, allowlist);
        if (f && !protocol->proxy && f->since > schema && find_in(awg_domain_fields, key)) {
            fail(p, PNV_E_ADDRESSES_ONLY, key, NULL, 0, 0);
            return NULL;
        }
        if (!f || f->since > schema) {
            fail(p, PNV_E_UNKNOWN_KEY, key, NULL, 0, 0);
            return NULL;
        }
        if (*value && !apply(f, key, value, allowlist, profile, p))
            return NULL;
    }
    secret_keys = sorted_keys(secrets);
    for (guint i = 0; i < secret_keys->len; i++) {
        const char *key = secret_keys->pdata[i], *value = g_hash_table_lookup(secrets, key);
        const Field *f = find_in(protocol->secret_fields, key);

        if (!f) {
            fail(p, PNV_E_UNKNOWN_SECRET, key, NULL, 0, 0);
            return NULL;
        }
        if (*value && !apply(f, key, value, NULL, profile, p))
            return NULL;
    }
    if (!check_required(common_fields, profile, p) || !check_required(protocol->fields, profile, p) ||
        !check_dns(protocol, profile, p) || !check_apps(profile, p) ||
        (protocol->check && !protocol->check(profile, allowlist, p)))
        return NULL;
    for (const PnvSecret *s = protocol->secrets; s->key; s++) {
        const char *when = s->when && data ? g_hash_table_lookup(data, s->when) : NULL;
        const Field *f = find_in(protocol->secret_fields, s->key);

        if (need_secrets && !s->optional && (!s->when || (when && *when)) && !*(char **)((char *)profile + f->offset)) {
            fail(p, PNV_E_MISSING, s->key, NULL, 0, 0);
            return NULL;
        }
    }
    return g_steal_pointer(&profile);
}

PnvProfile *pnv_profile_parse(const char *service, GHashTable *data, GHashTable *secrets, const PnvList *allowlist,
                              PnvProblem *p)
{
    return parse(service, data, secrets, allowlist, p, TRUE);
}

gboolean pnv_profile_check(const char *service, GHashTable *data, GHashTable *secrets, const PnvList *allowlist,
                           PnvProblem *p)
{
    g_autoptr(PnvProfile) profile = parse(service, data, secrets, allowlist, p, FALSE);
    return profile != NULL;
}

gboolean pnv_check_field(const char *service, const char *key, const char *value, const PnvList *allowlist,
                         PnvProblem *p)
{
    const Protocol *protocol = find_protocol(service);
    g_autoptr(PnvProfile) scratch = NULL;
    const Field *f;
    guint n;

    if (!protocol)
        return fail(p, PNV_E_UNKNOWN_SERVICE, NULL, service, 0, 0);
    if (strcmp(key, "schema") == 0)
        return pnv_check_string(key, value, 16, p) && pnv_parse_uint(key, value, 1, PNV_SCHEMA_VERSION, &n, p);
    f = find_data_field(protocol, key, allowlist);
    if (!f)
        f = find_in(protocol->secret_fields, key);
    if (!f)
        return fail(p, PNV_E_UNKNOWN_KEY, key, NULL, 0, 0);
    if (!*value)
        return f->required ? fail(p, PNV_E_MISSING, key, NULL, 0, 0) : TRUE;
    scratch = profile_new(protocol->service);
    return apply(f, key, value, allowlist, scratch, p) && check_dns(protocol, scratch, p);
}

guint pnv_profile_schema_needed(const char *service, GHashTable *data)
{
    const Protocol *protocol = find_protocol(service);
    GHashTableIter iter;
    gpointer key, value;
    guint needed;

    if (!protocol)
        return PNV_SCHEMA_VERSION;
    needed = MAX(1, protocol->since);
    g_hash_table_iter_init(&iter, data);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        const Field *f = find_in(common_fields, key);

        if (!f)
            f = find_in(protocol->fields, key);
        if (!f)
            f = find_in(domain_fields(protocol), key);
        if (!f)
            continue;
        needed = MAX(needed, f->since);
        if ((f->type == T_IP_LIST || f->type == T_CIDR_LIST) && strchr(value, ':'))
            needed = MAX(needed, 2);
        if (f->type == T_KEEPALIVE && strchr(value, '-'))
            needed = MAX(needed, 2);
        if (f->type == T_CHOICE && f->later && g_strv_contains(f->later, value))
            needed = MAX(needed, f->later_since);
        if (f->type == T_APP_LIST) {
            g_auto(GStrv) ids = g_strsplit(value, ",", -1);
            for (char **id = ids; *id; id++) {
                if (g_str_has_prefix(g_strstrip(*id), PNV_FLATPAK))
                    needed = MAX(needed, 6);
                else if (g_str_equal(key, "proxied-apps"))
                    needed = MAX(needed, pnv_app_since(*id));
            }
        }
    }
    return needed;
}
