/* SPDX-License-Identifier: MIT */
/* The degraded states in a session's Config banner (9.4): fixed English lines the root daemon writes, and the user's
 * updater, the notifier, translates (common/updater). A line it does not know is shown as it is. */
#ifndef PNV_BANNERS_H
#define PNV_BANNERS_H

#define PNV_BANNER_IPV6_OFF "IPv6 is off for this connection: the VPN server does not reach IPv6."
#define PNV_BANNER_ROUTING_FULL "Routing is off for now: the list is not ready, so all traffic goes through the VPN."
/* AmneziaWG's domain rules (10.17, design.md, "Decided for 0.4.0", the degraded states). */
#define PNV_BANNER_RESOLVER_DOWN                                                                                      \
    "Domain rules are off for now: all traffic goes through the VPN, with the profile's DNS."
#define PNV_BANNER_NO_QUERIES                                                                                         \
    "Domain rules see no DNS queries: sites an application resolves by itself follow the address lists only."
/* Applications that go directly (10.19). */
#define PNV_BANNER_APPS_SHARED "Applications in your lists are ignored: this connection is for all users."
#define PNV_BANNER_APPS_CAP "Too many applications to follow: new ones follow the routing mode."
/* 11.13: with applications forced through the VPN, a unit the watcher cannot classify is forced. */
#define PNV_BANNER_FORCED_UNSURE                                                                                      \
    "For now it is not possible to tell applications apart: every application you started goes through the VPN, even " \
    "to sites that normally go directly."
/* 11.20: a give-up or the daemon's death under the kill switch keeps the forced applications blocked; the kill
 * switch's banner and a notification say so (no session is left to carry a banner). */
#define PNV_BANNER_FORCED_BLOCKED                                                                                     \
    "Applications you send through the VPN stay blocked until you connect again or press Clear."
/* 12.13: lines that name applications, their ids after the fixed text. */
#define PNV_BANNER_UNFOLLOWED "Not followed, so they follow the routing mode: "
#define PNV_BANNER_NEWLY_DIRECT "Followed into a unit of another name, so they now go directly for every site: "
/* 12.13b: each listed application's status, "<id>: followed (<units>)", "<id>: not running" or "<id>: cannot be
 * followed", "; " between them; not a degraded state, so no notification. */
#define PNV_BANNER_STATUS "Applications: "
#define PNV_BANNER_SET_FULL "Too many addresses for the domain rules: all traffic goes through the VPN until you reconnect."

#endif
