/* SPDX-License-Identifier: MIT */
#ifndef PNV_DAEMON_H
#define PNV_DAEMON_H

#include <NetworkManager.h>
#include <json-glib/json-glib.h>
#include <net/if.h>

#include "pnv-profile.h"

/* One daemon process serves one VPN connection (supports-multiple-connections=true). */
typedef struct PnvSession PnvSession;

typedef void (*PnvCleanup)(PnvSession *session);
typedef void (*PnvProbeDone)(PnvSession *session, gboolean ok, const char *reason);

/* A list file and the prefix its entries get in the merged list (pnv_list_merge). */
typedef struct {
    const char *prefix;
    const char *path;
} PnvListFile;

typedef struct {
    const char *service;           /* vpn.service-type, e.g. org.freedesktop.NetworkManager.pnv.hysteria2 */
    const char *name;              /* for the journal */
    const PnvListFile *lists;      /* the core version's list files, {NULL}-terminated; NULL: none */
    guint default_mtu;             /* without mtu in the profile; 0: 1400 */
    /* The profile brings its own TUN address (AmneziaWG); without this, a /30 from the pool. */
    gboolean (*tun_address)(PnvSession *session, guint32 *address, guint *prefix);
    /* The liveness probe; without it, a DNS query through the TUN. first: the check right after ACTIVATED. */
    void (*probe)(PnvSession *session, gboolean first, guint timeout_s, PnvProbeDone done);
    /* The tunnel's own routes (AmneziaWG allowed-ips); without this the tunnel carries everything. */
    const GArray *(*routes)(PnvSession *session);
    /* IPv6 from the profile's own fields (AmneziaWG: the first IPv6 address, if allowed-ips has IPv6 entries), and
     * its IPv6 routes; FALSE: no IPv6. Without this, IPv6 when the profile opts in (ipv6), with a ULA /64 from the
     * pool and all IPv6 through the tunnel (8.6). */
    gboolean (*tun_address6)(PnvSession *session, PnvCidr6 *address, const GArray **routes);
    /* Called once the run directory, the guard unit and the TUN exist: generates the config and calls
     * pnv_session_start_core(). An error fails the connection. */
    gboolean (*connect)(PnvSession *session, GError **error);
    /* The data files connect() reads through pnv_data_file()/pnv_data_json(), NULL-terminated or NULL: loaded at
     * Connect, so the reconnect cycle uses the copies the session started with. */
    const char *const *data_files;
    /* A newer list of the session's mode is in the store, verified (its files, as pnv_session_rule_sets() gives
     * them): applied in place. Without this, a list waits for the next core start. */
    void (*lists_changed)(PnvSession *session, const char *const *paths);
    /* The blocked list's compiled names in either mode, for AmneziaWG's session resolver (10.16). */
    gboolean names;
    /* Applications forced through the tunnel (11.9): the proxy core takes a forced TUN; FALSE: proxied-apps
     * refused at Connect. forced_source: instead, the forced traffic enters the main TUN with a source address of
     * its own, which the core routes to the proxy first (xray, which takes one TUN descriptor, 11.10). */
    gboolean forced, forced_source;
    /* AmneziaWG (11.11): the tunnel is the forced path; the forced traffic is only left unmarked. */
    gboolean forced_unmarked;
    /* The fetch inbound relays UDP per association, so a QUIC probe may go through it (11.18). */
    gboolean fetch_udp;
    /* Latency on demand (10.22): the core's config with the server, at server_ip, as its only outbound and a SOCKS
     * inbound on 127.0.0.1:port for user and password, and the core in PNV_CORE_DIR that runs it ("run -c FILE");
     * NULL: not measured (AmneziaWG). */
    char *(*probe_config)(const PnvProfile *profile, const char *server_ip, guint port, const char *user,
                          const char *password, GError **error);
    const char *probe_core;
} PnvProtocol;

/* <daemon> --probe (probe.c, 10.22): one server's latency, as the user; the result on stdout as JSON. */
int pnv_daemon_probe(const PnvProtocol *const *table);
/* A session's config without its TUN inbound: the probe keeps the fetch inbound and the proxy. */
char *pnv_probe_strip(const char *config, GError **error);
/* "." SOA over TCP through a SOCKS5 proxy URL; TRUE on an answer (probe6.c). */
gboolean pnv_dns_query_via(const char *proxy, const char *target, guint timeout_s, GError **error);

/* Needed (its `when` key is set; an optional one has <key>-flags), not in vpn.secrets, and its <key>-flags do
 * not say NOT_REQUIRED. */
gboolean pnv_secret_needed(NMSettingVpn *s_vpn, const PnvSecret *secret);

#define PNV_RUN_DIR "/run/plasma-nm-vpn"
#define PNV_CORE_DIR "/usr/lib/plasma-nm-vpn/bin"
#define PNV_GUARD "/usr/bin/plasma-nm-vpn-guard"
#define PNV_RESOLVER "/usr/lib/plasma-nm-vpn/plasma-nm-vpn-resolver"
#define PNV_CORE_USER "plasma-nm-vpn" /* the group of the AmneziaWG cores; the cores' user in 0.1.0 */
#define PNV_CACHE_DIR "/var/lib/plasma-nm-vpn"
#define PNV_CONF "/etc/plasma-nm-vpn/plasma-nm-vpn.conf"
#define PNV_DATA_DIR "/usr/share/plasma-nm-vpn"

/* Data files (data.c), read once per process and kept for the session. */
const char *pnv_data_file(const char *path, GError **error);
JsonNode *pnv_data_json(const char *path, GError **error); /* a new copy of the parsed file */
gboolean pnv_data_load(const char *const *paths, GError **error);
gboolean pnv_data_check_version(GError **error);

/* nftables (nft.c): the DNS and IPv6 guard of a default-route tunnel. */
gboolean pnv_nft_run(const char *script, GError **error);
gboolean pnv_nft_load(GError **error); /* the templates, once per session */
/* The session's own core in the split (9.12): its server and whether the session carries IPv6; NULL: no split (a
 * block installed without a session). */
typedef struct {
    const char *server_ip;
    gboolean ipv6;
} PnvOwnCore;

gboolean pnv_guard_install(const char *uuid, const PnvOwnCore *own, GError **error);
void pnv_guard_remove(const char *uuid);
gboolean pnv_killswitch_install(const char *uuid, gboolean allow_lan, const PnvOwnCore *own, GError **error);
void pnv_killswitch_remove(const char *uuid);
/* The forced applications' block (11.12): the owner's whole traffic tagged and dropped off the tunnel while the kill
 * switch's block stands after a session that forced them. */
gboolean pnv_forced_block_install(const char *uuid, guint uid, gboolean allow_lan, GError **error);
void pnv_forced_block_remove(const char *uuid);
gboolean pnv_forced_block_present(const char *uuid);
gboolean pnv_killswitch_present(const char *uuid);
gboolean pnv_temp_block_install(const char *uuid, gboolean allow_lan, const PnvOwnCore *own, GError **error);
void pnv_temp_block_remove(const char *uuid);
GStrv pnv_killswitch_list(void); /* the UUIDs that have kill switch chains */
/* Creates the cores set if it is missing, and gives every chain of ours that lacks this release's core exemption
 * the exemption, as its first rule. */
gboolean pnv_nft_exempt_cores(GError **error);
extern const char pnv_cores_rule[]; /* the exemption rule, as the templates carry it */
/* The cgroup of a core unit in the cores set (8.10): systemd adds it through NFTSet=; added here if it is not. */
gboolean pnv_nft_core_exempt(const char *unit, GError **error);
/* The guard and block chains of any release, output and forward, without a rule of that comment. */
GStrv pnv_nft_chains_without(const char *mark, GError **error);

/* AmneziaWG's direct path (direct.c, 9.14): the marking, its rules and table and NAT for the list's .cidr file and
 * the profile's own subnets; reload replaces the sets only. Removal by UUID and run directory (its slot), for the
 * session's end, --daemon-gone and orphans. The shared exemption "pnv-direct-1" added to chains without it. */
gboolean pnv_session_direct_install(PnvSession *session, const char *list, GError **error);
gboolean pnv_session_direct_reload(PnvSession *session, const char *list, GError **error);
void pnv_session_direct_remove(PnvSession *session); /* the full tunnel for this core start */
/* The applications' direct path where no lists' marking holds it (10.20). */
gboolean pnv_session_direct_apps(PnvSession *session, GError **error);
void pnv_direct_remove(const char *uuid, const char *run_dir);
gboolean pnv_nft_exempt_direct(GError **error);

/* AmneziaWG's session resolver (resolver.c, 10.14): its address on the TUN, its socket and service units and
 * root's end of its link, for each core start; servers are the profile's DNS servers it forwards to. When systemd
 * gives up restarting it, the session goes to the full tunnel. Removal by UUID and run directory, for the session's
 * end, --daemon-gone and orphans. */
gboolean pnv_session_resolver_start(PnvSession *session, const char *const *servers, GError **error);

/* Applications that go directly (apps.c, 10.19): the watcher of the owner's app.slice filling apps_<uuid>, started
 * once a core runs, only on a connection for one user; removal by UUID for --daemon-gone and orphans. */
#define PNV_APPS_CAP 1024
typedef struct PnvAppWatch PnvAppWatch;
void pnv_session_apps_start(PnvSession *session);
void pnv_app_watch_free(PnvAppWatch *watch);
void pnv_apps_remove(const char *uuid);
/* The watcher follows direct applications (it may follow only forced ones, 11.9). */
gboolean pnv_app_watch_direct(const PnvAppWatch *watch);
/* The banner's lines naming applications (12.13), or NULL: forced ones that are not followed; direct ones followed
 * into a unit of another name for the first time on this connection. */
const char *pnv_app_watch_unfollowed(const PnvAppWatch *watch);
const char *pnv_app_watch_newly_direct(const PnvAppWatch *watch);
/* Each listed application's status for the connection's details (12.13b); the notifier does not show it. */
const char *pnv_app_watch_status(const PnvAppWatch *watch);
/* The one user of connection.permissions; FALSE for a connection for all users or several. */
gboolean pnv_session_owner(PnvSession *session, uid_t *uid);
void pnv_session_forced_block_keep(PnvSession *session);
/* Applications forced through the tunnel (11.9): proxied-apps checked at Connect, refused on a connection for all
 * users, a never-default one or a core without the forced path, and ignored in the full tunnel; then the forced
 * TUN, its rules and the marking (direct.c), before the core starts. */
gboolean pnv_session_forced_check(PnvSession *session, GError **error);
gboolean pnv_session_forced_refresh(PnvSession *session, GError **error);
gboolean pnv_session_forced_start(PnvSession *session, GError **error);
void pnv_tun_forced_name(const char *uuid, char name[IFNAMSIZ]);
/* The blocked list's compiled names, verified against the manifest, and their publication; NULL while there are
 * none (routing.c). The resolver starts again when they arrive or a newer publication does. */
char *pnv_session_names(PnvSession *session, gint64 *published);
void pnv_session_resolver_refresh(PnvSession *session);
/* The resolver serves this core start: NM's DNS for the session is its address. */
gboolean pnv_session_resolver_up(PnvSession *session);
/* The prefixes of the list that go through the tunnel changed (a reload): what a direct name may not take. */
void pnv_session_resolver_held(PnvSession *session, const GArray *list4, const GArray *list6);
void pnv_resolver_remove(const char *uuid, const char *run_dir);

/* guard-status (status.c): reason is gave-up, daemon-gone or inherited. */
void pnv_status_block(const char *uuid, const char *reason);
void pnv_status_clear(const char *uuid);
GStrv pnv_status_list(void);

/* The server IP (server.c) and the TUN subnet (pool.c). */
char *pnv_pick_server_ip(GList *v4, GList *v6);
char *pnv_resolve_server(GResolver *resolver, const char *name, guint timeout_ms, GError **error);
char *pnv_cache_read(const char *dir, const char *uuid, const char *server);
gboolean pnv_cache_write(const char *dir, const char *uuid, const char *server, const char *ip, GError **error);
/* The same file's [ipv6] group: the last probe of the profile's server (server.c, 9.9). */
gboolean pnv_cache_ipv6_read(const char *dir, const char *uuid, const char *server, gboolean *egress, gint64 *checked);
gboolean pnv_cache_ipv6_write(const char *dir, const char *uuid, const char *server, gboolean egress, gint64 checked);
/* The same file's [applications] moved: the direct entries said once to go directly by the move (12.13). TRUE if id
 * was said already; else it is recorded. */
gboolean pnv_cache_moved_seen(const char *dir, const char *uuid, const char *id);
gboolean pnv_pool_reserve(const char *uuid, const char *run_dir, guint32 *network, GError **error);
/* The same, in the run directory's file named file ("subnet", or "subnet-forced" for the forced TUN, 11.9). */
gboolean pnv_pool_reserve_as(const char *uuid, const char *run_dir, const char *file, guint32 *network,
                             GError **error);
/* The ULA /64 of a profile (8.5): from the machine's /48 (fd + the Global ID) or the [tun] pool6 override, searched
 * from a position derived from the UUID, skipping /64s that overlap an address, a non-default route or another
 * profile's reservation. Reserved in the run directory's subnet6 file, released with it. */
gboolean pnv_pool6_reserve(const char *uuid, const char *run_dir, PnvCidr6 *network, GError **error);
/* The parts, for the tests: the Global ID from a machine ID (32 hex digits), as sd_id128_get_machine_app_specific()
 * derives it; an override (one prefix from /32 to /64); the first free /64 from start; the reservations under root. */
gboolean pnv_ula_global_id(const char *machine_id, guint8 out[5]);
gboolean pnv_pool6_parse(const char *value, PnvCidr6 *out);
gboolean pnv_pool6_pick(const PnvCidr6 *pool, guint32 start, const GArray *used, PnvCidr6 *out);
void pnv_pool6_reserved(const char *root, const char *uuid, GArray *used);
char *pnv_default_route_device(void);

/* The liveness check (liveness.c). */
#define PNV_LIVENESS_INTERVAL 60 /* s between periodic checks */
#define PNV_LIVENESS_TIMEOUT 15  /* s for one check, compiled in; the test build may override it */
#define PNV_LIVENESS_FAILURES 3  /* in a row: the tunnel is dead */

typedef enum {
    PNV_LIVENESS_OK,
    PNV_LIVENESS_FAILED,
    PNV_LIVENESS_DEAD,
} PnvLivenessAction;

PnvLivenessAction pnv_liveness_record(guint *failures, gboolean passed);
guint pnv_awg_age_threshold(guint rekey_after_time);
guint pnv_awg_detection_bound(guint rekey_after_time);
void pnv_dns_probe(PnvSession *session, const char *target, guint timeout_s, PnvProbeDone done);

/* The server's IPv6 egress (probe6.c, 9.9): a profile's last result counts while fresh. */
#define PNV_IPV6_FRESH_S (24 * 3600)
#define PNV_IPV6_ATTEMPTS 2

typedef enum {
    PNV_IPV6_UNKNOWN,
    PNV_IPV6_YES,
    PNV_IPV6_NO,
} PnvIpv6Cache;

typedef void (*PnvIpv6Done)(gboolean egress, const char *reason, gpointer data);
/* The degraded state in the Config's banner (9.4). */
#include "pnv-banners.h"


PnvIpv6Cache pnv_ipv6_cache_state(gboolean found, gboolean egress, gint64 checked, gint64 now);
/* Asks the profile's IPv6 DNS servers (dns6; NULL or empty: Cloudflare, then Quad9) through the SOCKS5 inbound on
 * 127.0.0.1:port; done runs on the main loop. */
void pnv_ipv6_probe(const GPtrArray *dns6, guint port, const char *user, const char *password, PnvIpv6Done done,
                    gpointer data);

/* Ip4Config (ip4plan.c): routes (PnvCidr4) never include 0.0.0.0/0; never_default asks NM not to route the
 * default through the tunnel; dns are IPv4 literals. dns6: the session's IPv6 DNS servers go into the Ip6Config,
 * so the default servers are not needed (8.6). */
typedef struct {
    gboolean default_route;
    gboolean never_default;
    GArray *routes;
    GPtrArray *dns;
} PnvIp4Plan;

PnvIp4Plan *pnv_ip4_plan(const GArray *routes, gboolean never_default_setting, const GPtrArray *dns, gboolean dns6);
void pnv_ip4_plan_free(PnvIp4Plan *plan);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvIp4Plan, pnv_ip4_plan_free)

/* Ip6Config (8.6): routes (PnvCidr6) never include ::/0. The IPv6 never-default follows the IPv4 setting and is
 * sent whenever the default does not go into the tunnel: plasma-nm has no IPv6 tab to set it. The DNS servers only
 * with the default in the tunnel (design.md, "IPv6 inside the tunnel"); dns_dropped: some were left out. */
typedef struct {
    gboolean default_route;
    gboolean never_default;
    GArray *routes;
    GPtrArray *dns;
    gboolean dns_dropped;
} PnvIp6Plan;

PnvIp6Plan *pnv_ip6_plan(const GArray *routes, gboolean never_default_setting, const GPtrArray *dns);
void pnv_ip6_plan_free(PnvIp6Plan *plan);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(PnvIp6Plan, pnv_ip6_plan_free)

/* systemd (units.c). Unit names: plasma-nm-vpn-{daemon,guard,core}-<uuid>.{scope,service}. */
GDBusConnection *pnv_bus(void);
char *pnv_unit_name(const char *kind, const char *uuid);
char *pnv_unit_path(const char *name);
gboolean pnv_unit_start(const char *name, GVariantBuilder *props, GError **error);
/* With an auxiliary unit started in the same job: a socket unit's service. */
gboolean pnv_unit_start_with(const char *name, GVariantBuilder *props, const char *aux, GVariantBuilder *aux_props,
                             GError **error);
void pnv_unit_stop(const char *name);
void pnv_unit_reset_failed(const char *name);
char *pnv_unit_state(const char *name);
gboolean pnv_unit_down(const char *name); /* inactive, failed or gone */
gboolean pnv_unit_wait_down(const char *name, guint timeout_ms);
void pnv_prop(GVariantBuilder *b, const char *name, GVariant *value);
GVariant *pnv_command(const char *const *argv);

/* The persistent TUN (tun.c). */
void pnv_tun_name(const char *uuid, char name[IFNAMSIZ]);
gboolean pnv_tun_exists(const char *name);
gboolean pnv_tun_create(const char *name, guint mtu, GError **error);
void pnv_tun_delete(const char *name);
/* sing-box's IPv6 rules for the TUN (`oif <name>`, 8.3) and their routes through it: a killed core leaves them,
 * and the next start fails. */
void pnv_tun_flush_rules(const char *name);
int pnv_tun_carrier(const char *name);

/* The run directory and --daemon-gone (rundir.c). */
gboolean pnv_uuid_valid(const char *uuid);
char *pnv_run_dir(const char *uuid);
void pnv_run_dir_remove(const char *path);
char *pnv_uapi_socket(const char *tun); /* /run/amneziawg/<tun>.sock */
gboolean pnv_state_get(const char *run_dir, const char *marker);
gboolean pnv_state_set(const char *run_dir, const char *marker, gboolean value);
char *pnv_state_get_string(const char *run_dir, const char *key);
gboolean pnv_state_set_string(const char *run_dir, const char *key, const char *value);
gboolean pnv_daemon_gone(const char *uuid);
char *pnv_tun_owner(const char *uuid);

/* The core unit, one description for all cores (core.c). The argument "${CREDENTIALS_DIRECTORY}/config.json"
 * names the config, which systemd expands at launch. */
typedef struct {
    const char *binary;                  /* in PNV_CORE_DIR, or an absolute path (the TUN helper) */
    const char *const *args;
    guint64 capabilities;                /* ambient and bounding set */
    const char *const *read_write_paths; /* NULL-terminated, or NULL */
    const char *group;                   /* a supplementary group (AmneziaWG: plasma-nm-vpn for /run/amneziawg) */
    const char *const *environment;      /* NAME=value, NULL-terminated, or NULL */
} PnvCore;

/* config may be NULL for a core configured otherwise (AmneziaWG over UAPI): no LoadCredential= then. */

/* Writes the config, starts the core unit and waits until it has attached to the TUN. */
gboolean pnv_session_start_core(PnvSession *session, const PnvCore *core, const char *config, GError **error);
const char *pnv_session_tun(PnvSession *session);
const char *pnv_session_server_ip(PnvSession *session);
const char *pnv_session_tun_cidr(PnvSession *session);
/* The forced TUN and its address (11.9); NULL without applications forced through the tunnel. */
const char *pnv_session_forced_tun(PnvSession *session);
const char *pnv_session_forced_cidr(PnvSession *session);
const char *pnv_session_forced_source(PnvSession *session);
const char *pnv_session_tun6_cidr(PnvSession *session); /* NULL: no IPv6 in this session */
const char *pnv_session_parent(PnvSession *session); /* the parent device's interface, NULL if none */
guint pnv_session_mtu(PnvSession *session);
/* The paths of the stored list's files with the extension the core takes (".srs"), verified against the manifest;
 * NULL: no routing in this core start (no mode, never-default, or the full tunnel while the list is not usable). */
const char *const *pnv_session_rule_sets(PnvSession *session, const char *ext);
/* The fetch inbound (9.9): its port on 127.0.0.1, 0 if the core has none; the user and the password. */
guint pnv_session_fetch_port(PnvSession *session);
const char *pnv_session_fetch_password(PnvSession *session);
#define PNV_FETCH_USER "pnv"

/* The daemon's main(): --bus-name, --debug, the plugin on the bus, the main loop. */
int pnv_daemon_main(int argc, char **argv, const PnvProtocol *const *protocols);

const char *pnv_version(void);

NMConnection *pnv_session_connection(PnvSession *session);
const char *pnv_session_uuid(PnvSession *session);
const PnvProfile *pnv_session_profile(PnvSession *session);

/* Registers a cleanup step, once per name; disconnect runs the steps synchronously, last registered first. */
void pnv_session_add_cleanup(PnvSession *session, const char *name, PnvCleanup step);

/* Gives up: logs the reason (never secrets) and reports the failure code to NM, which then stops the
 * connection and calls disconnect. */
void pnv_give_up(PnvSession *session, NMVpnPluginFailure code, const char *fmt, ...) G_GNUC_PRINTF(3, 4);

/* Journal messages carry the profile UUID. */
void pnv_log(PnvSession *session, GLogLevelFlags level, const char *fmt, ...) G_GNUC_PRINTF(3, 4);
#define pnv_message(session, ...) pnv_log(session, G_LOG_LEVEL_MESSAGE, __VA_ARGS__)
#define pnv_warning(session, ...) pnv_log(session, G_LOG_LEVEL_WARNING, __VA_ARGS__)
#define pnv_debug(session, ...)   pnv_log(session, G_LOG_LEVEL_DEBUG, __VA_ARGS__)

#endif
