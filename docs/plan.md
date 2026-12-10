# Work plan: stages and milestones

Revised 7 December 2026 (stage 11 laid out for version 0.5.0 and revised after two rounds of three reviews and a holistic one; stage 10 laid out for version 0.4.0 and revised after two rounds of three reviews; stage 9 laid out on 2 December 2026 and revised after two rounds of three reviews). Based on [design.md](design.md). Each milestone is described in detail in a separate file in the [milestones/](milestones/) directory.

- **Durations** are working days of a single developer; no milestone is longer than 2 days.
- **Every milestone** ends with a verifiable result (the “Done when” column). If a milestone does not fit its duration, it is split rather than stretched.
- **Network experiments** are done only in the test VM, in CI or on a separate hardware test machine, not on the work machine.
- **Files** are named `SS.MM-slug.md`, the stage and milestone numbers padded to two digits so that they list in order (`08.10` after `08.09`); the text keeps the plain numbers (8.10).
- **Order:** stages go one after another, and so do the milestones within a stage, unless stated otherwise. The backend order (Hysteria2 → AmneziaWG → xray) and the rule “UI only after the tunnels come up reliably via nmcli” come from the design.

## Summary

| Stage | Content | Milestones | Days |
|------|------------|-----|------|
| 0 | Test bench and prototypes: remove the remaining technical risks | 8 | 11 |
| 1 | Infrastructure: repository, packages, release pipeline, CI | 5 | 9 |
| 2 | Shared library and Hysteria2 via nmcli | 7 | 14 |
| 3 | AmneziaWG via nmcli | 2 | 4 |
| 4 | VLESS XHTTP Reality via nmcli | 2 | 4 |
| 5 | Kill switch, inherited block, block status, liveness check, reconnection, network changes and sleep | 8 | 15 |
| 6 | plasma-nm editors, kill switch banner, import and export | 9 | 16 |
| 7 | MVP release | 3 | 5 |
| **MVP** | | **44** | **≈ 78 days (≈ 15.5 weeks)** |
| 8 | Version 0.2.0: IPv6 inside the tunnel, per-core isolation, TUIC, AnyTLS, ShadowTLS, AmneziaVPN `vpn://` and client JSON import | 24 | 42 |
| 9 | Version 0.3.0: rule-based routing, subscriptions, VLESS over TCP with Vision, the probe of the server's IPv6 egress, sing-box 1.14.7; prototypes of the desktop checks and of the AmneziaWG kernel module | 28 | 46 (planned 41 + 3 slack; 9.16a and 9.16b added 5 days) |
| 10 | Version 0.4.0: more protocols for subscriptions (VMess, VLESS over more transports), domain rules for AmneziaWG, direct routing by application, latency on demand, export and import of the user's lists; then 0.4.1: Measure refused during a split session, sing-box 1.14.8 | 31 | 43 (+4 slack) |
| 11 | Version 0.5.0: applications forced through the VPN in a split mode, an automatic server choice with an offer of the next server after a failure, Measure through the session, a CI layout | 24 | 35 (+4 slack) | 46 (+4 slack; 35 before the 11.8 gate) 
| 12 | Later: system-wide and age-encrypted subscriptions, the AmneziaWG kernel module, VLESS over TCP with TLS | — | estimated after 0.5.0 |

## Stage 0. Test bench and prototypes

The goal is to verify everything the design rests on before writing any product code. Prototype code is thrown away; only the conclusions carry over into the product, and `design.md` is updated based on the results of the stage. Two exceptions: the server bench scripts from 0.3 become the product test bench, and the plugin prototype from 0.7 serves as a temporary payload for the CI test (1.4) and is removed in 2.7.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [0.2 Test VM](milestones/00.02-test-vm.md) | 1 | A VM with Debian forky and KDE Plasma 6 (libvirt/QEMU), a snapshot of the clean state | The VM reverts to the snapshot with a single command |
| [0.3 Server bench](milestones/00.03-server-bench.md) | 2 | Scripts that bring up servers in a network namespace: hysteria2 on sing-box, VLESS XHTTP Reality on xray, AmneziaWG on amneziawg-go; veth to the “client” side | Each server is brought up and stopped by a script; a manually run client reaches it |
| [0.4 Cores without root](milestones/00.04-cores-without-root.md) | 2 | sing-box, xray and amneziawg-go started via `systemd-run` as an unprivileged user in a sandbox; for amneziawg-go, `/run/amneziawg` via tmpfiles.d and `awg setconf` as root | All three cores attach to a daemon-created persistent TUN and pass traffic to the bench; a core restart keeps the interface and its routes |
| [0.5 Core lifetime](milestones/00.05-core-lifetime.md) | 1 | The process moves itself into a transient scope; a core unit and a guard unit (`Type=oneshot`, `RemainAfterExit=yes`, root `ExecStop`, core `After=` guard) with `BindsTo=` on the scope, created over D-Bus with `LoadCredential=` | `kill -9` of the “daemon” stops the core first, then the guard unit's `ExecStop` runs as root; the config is read from credentials |
| [0.6 xray TUN](milestones/00.06-xray-tun.md) | 1 | xray ≥ v26.10.21: TUN inbound, `sockopt.interface`, default route through the TUN, attaching to a daemon-created persistent TUN | No loop; TCP and UDP (DNS) pass through VLESS XHTTP |
| [0.7 Minimal NM plugin](milestones/00.07-minimal-nm-plugin.md) | 2 | A daemon on `NMVpnServicePlugin` with `.name` and a D-Bus policy; starts sing-box in a unit with the scope from 0.5 and hands over Config (`TUNDEV`, `gateway`, `CAN_PERSIST`) and `Ip4Config`; the `STARTING` cycle → handing over the configuration again | `nmcli connection up` brings up the tunnel; after `STARTING` the connection returns to ACTIVATED with updated routes and DNS; moving the daemon out of the NetworkManager cgroup does not interfere with NM; the deactivation reasons for `down`, re-activation and an NM restart are recorded |
| [0.8 Minimal editor](milestones/00.08-minimal-editor.md) | 1 | An empty `VpnUiPlugin` outside the plasma-nm tree, built against headers from tag 6.7.4 | The entry is visible in the “Add VPN” list, the form opens, the profile is saved |
| [0.9 Flat repository](milestones/00.09-flat-apt-repo.md) | 1 | A test GitHub repository: draft release, assets with `+` in the name, a signed `InRelease` | `apt update` and `apt install` succeed in the VM; the asset naming rules are confirmed |

**Stage outcome:** all “Verify on a prototype (stage 0)” items in `design.md` are closed or reworked in the design, except the `/dev/vhost-vsock` item, which milestone 1.4 closes.

## Stage 1. Infrastructure

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [1.1 Repository skeleton](milestones/01.01-repo-skeleton.md) | 2 | Directory layout, CMake for the daemons (C) and editors (C++), LICENSE (MIT), README and `SECURITY.md` stubs, vendored plasma-nm headers; CI builds everything in a forky container; actions pinned by SHA, minimal token permissions | Empty daemon and editor build in CI on every PR |
| [1.2 Packages](milestones/01.02-packages.md) | 2 | `debian/` for `plasma-nm-vpn-common`, the three core packages, the metapackage and `plasma-nm-vpn-archive-keyring`; repackaging of sing-box and xray with sha256 verification against `.dgst` and the `digest` from the API; building amneziawg-go and `awg` from tags | CI produces all .deb files; they install in the VM and are removed without leftovers (except the system user `plasma-nm-vpn`, as is customary in Debian) |
| [1.3 Release pipeline](milestones/01.03-release-pipeline.md) | 2 | Signing in a GitHub Environment with manual approval, a flat repository in the release assets, attestations, publication of the GPL core sources | A test release in the test repository from 0.9 (with the test key) installs in the VM via `plasma-nm-vpn-archive-keyring` and `apt install plasma-nm-vpn` |
| [1.4 Integration test bench in CI](milestones/01.04-ci-integration-bench.md) | 2 | A forky VM under KVM on a GitHub runner (or a privileged container with systemd) and the server bench from 0.3 | The test “the 0.7 prototype brings up a tunnel via nmcli” passes in CI |
| [1.5 Upstream watch](milestones/01.05-upstream-watch.md) | 1 | A scheduled CI job: compares the plugin headers with plasma-nm in sid and tracks new versions of sing-box, xray, amneziawg-go and amneziawg-tools | An issue is created automatically when the headers diverge or a new core version appears |

## Stage 2. Shared library and Hysteria2

The largest stage: this is where everything the other cores later reuse gets built.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [2.1 Daemon skeleton](milestones/02.01-daemon-skeleton.md) | 2 | The `plasma-nm-vpn-common` library: a class on `NMVpnServicePlugin`, `--bus-name`, protocol detection from `vpn.service-type`, a shared `need_secrets` mechanism, states, `Failure` with an `NM_VPN_PLUGIN_FAILURE_*` code (the reason goes to the journal), logging; `.name` (`org.freedesktop.NetworkManager.pnv.hysteria2`) and the D-Bus policy | The daemon registers, accepts `Connect`/`Disconnect`, requests missing secrets and reports errors correctly |
| [2.2 Schema and field validation](milestones/02.02-profile-schema-validation.md) | 2 | Profile schema (`schema=1`), validators (hosts, ports, base64, lengths, control characters), allowlists as data; unit tests and a fuzzing harness | Known vectors in the tests (newlines, paths in `extra`) are rejected; fuzzing runs on a schedule |
| [2.3 Core launch](milestones/02.03-core-launch.md) | 2 | On `Connect`: orphan cleanup (inactive units only; waiting for a still-active previous instance; TUN name collision check), the daemon scope, the guard unit, the transient core unit (user, capabilities, sandbox, `LoadCredential=`, `BindsTo=`, `CollectMode=inactive-or-failed`), waiting for the TUN via netlink with a timeout, synchronous stop | The core starts and stops; `kill -9` of the daemon leaves no processes and no TUN; re-activating a profile does not kill its live previous instance |
| [2.4 Network parameters](milestones/02.04-network-parameters.md) | 2 | Resolving the server (IPv4 preferred, 5 s timeout) and the cache in `/var/lib/plasma-nm-vpn/<uuid>` (server value + IP, written only after success, `m:90d`), the persistent TUN, a /30 subnet from 198.18.0.0/15 under a lock, Config (`TUNDEV`, `gateway`, `CAN_PERSIST`), `Ip4Config` (address; DNS defaults 1.1.1.1 and 9.9.9.9 only for default-route tunnels, /32 routes for explicit DNS with never-default), binding to the VPN's parent device | NM sets the address on the TUN, the route to the gateway and DNS |
| [2.5 sing-box config](milestones/02.05-singbox-config.md) | 2 | A Hysteria2 config generator (port hopping, Salamander, TLS) for the pinned sing-box version 1.14.x, the secrets `password` and `obfs-password`, allowlisted `extra`, golden tests | Golden tests pass; `sing-box check` accepts the generated config |
| [2.6 DNS and IPv6 guard](milestones/02.06-dns-ipv6-guard.md) | 2 | Table `inet plasma_nm_vpn` with per-UUID chains on the `output` and `forward` hooks: reject IPv6 and DNS that bypass the tunnel when it carries the default route; loopback and core traffic are not affected; chains installed only after the guard unit runs; ICMPv6 ND allowed to any address; removal on `Disconnect`, and by `plasma-nm-vpn-guard --daemon-gone` from the guard unit if the daemon crashed | In the VM, a capture on the physical interface shows no DNS and no IPv6 while the tunnel is up |
| [2.7 Hysteria2 integration tests](milestones/02.07-hysteria2-tests.md) | 2 | CI tests: connection, traffic, DNS and IPv6 leaks, cleanup after `Disconnect` and after `kill -9` of the daemon, `kill -9` of the core before success (give-up), known attack vectors via the profile (newlines, paths in `extra`) through `nmcli`; removing the 0.7 prototype from CI | The suite is green in CI |

**Stage outcome:** Hysteria2 works via `.nmconnection` and `nmcli`.

## Stage 3. AmneziaWG

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [3.1 AmneziaWG daemon](milestones/03.01-awg-daemon.md) | 2 | Generating the config for `awg setconf` from profile fields, an allowlist of AWG 3.1 parameters (data), the secrets `private-key`, `preshared-key`, `awg-headerprotectionkey`, running amneziawg-go in a unit, `ReadWritePaths=/run/amneziawg`, a minimal `Ip4Config` (the first IPv4 from `address`), a handshake check after activation | The tunnel to the bench comes up, the handshake succeeds |
| [3.2 Routes and tests](milestones/03.02-awg-routes-tests.md) | 2 | `AllowedIPs` → routes in `Ip4Config` per the AmneziaWG rules in `design.md`, DNS (with defaults) and MTU; integration tests modeled on 2.7 | The suite is green in CI |

## Stage 4. VLESS XHTTP Reality

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [4.1 xray config](milestones/04.01-xray-config.md) | 2 | Generator: VLESS (with `encryption`), XHTTP, Reality, TUN inbound, `sockopt.interface`; allowlists for `extra` and `xhttp-extra`; golden tests | Golden tests pass; `xray run -test` accepts the config |
| [4.2 xray daemon and tests](milestones/04.02-xray-daemon-tests.md) | 2 | A daemon on the shared library, the `uuid` secret, integration tests, including UDP (DNS) through the tunnel | The suite is green in CI |

## Stage 5. Resilience

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [5.1 Kill switch chains](milestones/05.01-kill-switch.md) | 2 | Per-UUID kill switch chains (only for default-route tunnels; exceptions: loopback, all our `pnv-*` tunnels, DHCP, DHCPv6, ND to any address, MLD, core traffic, local networks with `allow-lan=yes`; DNS rejected to every non-tunnel destination incl. the LAN); success marker; explicit disconnect via `USER_DISCONNECTED`/`CONNECTION_REMOVED`, give-up flag, fail closed after success, a session that never succeeded removes its chains; the kill switch part of `--daemon-gone` | After success, `kill -9` of the daemon lets no traffic out directly; a session that never reached success (a core that fails to start, a daemon held before ACTIVATED by a test-build hook) leaves no chains; a kill switch profile and a second connection pass traffic through each other's tunnels; an NM restart keeps the block; DNS to the LAN router is rejected while blocked |
| [5.2 Inherited block and takeover](milestones/05.02-inherited-takeover.md) | 2 | The “inherited block” marker: an attempt on leftover chains installs none of its own, works under them, swaps them atomically on success (or removes them if the profile no longer qualifies), keeps them on failure and on explicit disconnect; the cache rules for such attempts; re-activation (takeover) detected via libnm or the takeover marker, as found in 0.7 | Leftover chains survive a failed attempt and an explicit disconnect; a successful attempt replaces them; a normal re-activation keeps the kill switch without a window and without a banner |
| [5.3 Block status and clearing](milestones/05.03-block-status.md) | 1 | `/run/plasma-nm-vpn/guard-status` (format fixed here), entries written by the daemon and by `--daemon-gone`; `plasma-nm-vpn-guard --clear [<uuid>]` that re-executes itself via `pkexec`, and its polkit action | `guard-status` reflects blocks, including after a daemon crash; `--clear` from a regular user asks for administrator credentials and removes the chains; a reboot leaves nothing |
| [5.4 Liveness check](milestones/05.04-liveness-check.md) | 2 | A DNS query through the TUN to the profile's first DNS server for sing-box and xray, the handshake (and its age) for AmneziaWG; the success marker only after the check; a periodic check every 60 s, three failures in a row → reconnect cycle (until 5.5: give-up) | A wrong password or a dead server → give-up, no kill switch chains left; a server stopped while connected is detected within about three minutes (five to six for AmneziaWG) |
| [5.5 Reconnection](milestones/05.05-reconnect.md) | 2 | Tracking the parent device via libnm and sleep via logind, the cycle `STARTING` → recreating the core unit on the persistent TUN with the per-core post-start step (`awg setconf` for AmneziaWG) → handing over Config and `Ip4Config` again → liveness check, retries from step 1 or 2; waiting for a device within the cycle timeout (value fixed here); give-up via `nm_vpn_service_plugin_failure`; a crashed core after success goes through the same cycle | In the VM, the tunnel recovers after a parent device change and after an S3 suspend; with `kill-switch=no` no IPv4 leaves directly during the cycle; with the server stopped, the cycle gives up after the timeout |
| [5.6 Kill switch tests](milestones/05.06-kill-switch-tests.md) | 2 | Updating the 2.7/3.2/4.2 core-kill suites (after success → recovery); integration tests: kill switch after success on a daemon crash, a failed first connection leaves no block, NM restart keeps the block, profile deletion, DNS to the LAN rejected while blocked, ND with the kill switch and an IPv6-only server | The suite is green in CI |
| [5.7 Block and connection tests](milestones/05.07-block-connection-tests.md) | 2 | Integration tests: an inherited block survives a failed attempt and an explicit disconnect, re-activation (takeover), `--clear` with and without UUID, liveness detection (wrong password, stopped server), two simultaneous connections including a never-default one whose liveness check to 1.1.1.1 does not take over the other's DNS | The suite is green in CI |
| [5.8 Network change and sleep tests](milestones/05.08-network-sleep-tests.md) | 2 | Integration tests on a bench with two parent devices (emulated Wi-Fi and veth): parent device change, sleep (S3 suspend woken by `rtcwake`), core crash after success → recovery; measuring the recovery time over several runs | The suite is green in CI; the acceptable recovery time is recorded in the MVP acceptance criteria |

## Stage 6. plasma-nm editors

The parsers from milestone 6.6 do not depend on the editors and can be written earlier, once 4.1 is done (they use the allowlists of 2.5, 3.1 and 4.1), in parallel with stage 5. The import UI (6.7) and the later milestones require the finished editors from 6.3–6.5.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [6.1 Shared widgets](milestones/06.01-shared-widgets.md) | 2 | Shared form blocks in `plasma-nm-vpn-common` (server, TLS, authentication, protection, advanced) using the 2.2 validator library (allowlists included), rendering the validator message codes via ki18n (6.7 adds the parser codes, 6.8 the export codes), strings via ki18n, metadata with `X-NetworkManager-Services` | The widgets build and are covered by simple tests |
| [6.2 Kill switch banner](milestones/06.02-kill-switch-banner.md) | 1 | A shared widget in `plasma-nm-vpn-common`: reads `guard-status`, lists all active blocks with profile names (via NetworkManagerQt), “Clear” runs `plasma-nm-vpn-guard` (pkexec), refreshes | The “Kill switch block active” banner appears while a block exists and disappears after “Clear” |
| [6.3 Hysteria2 editor](milestones/06.03-hysteria2-editor.md) | 2 | The form, secrets via `PasswordField` with flags (“Not required” for `obfs-password`), `vpn.persistent=yes` on every save, the banner from 6.2 | A profile created in plasma-nm connects from the applet |
| [6.4 VLESS XHTTP Reality editor](milestones/06.04-vless-editor.md) | 2 | The same for VLESS, with its own Reality and XHTTP blocks and the value lists (fingerprints, XHTTP modes) from the 4.1 data | The same |
| [6.5 AmneziaWG editor](milestones/06.05-awg-editor.md) | 2 | Interface and Peer, an allowlist-based parameter table, `HeaderProtectionKey` as a secret (“Not required” for optional secrets) | The same |
| [6.6 Import parsers](milestones/06.06-import-parsers.md) | 2 | Parsers for `hysteria2://`/`hy2://`, `vless://`, `.conf` with all the AmneziaWG rules (dropping wg-quick keys, `dns` left empty when the `.conf` has none); message codes added to the shared C list (rendered later in 6.7); unit tests including attack vectors; fuzz targets in CI | All parser tests pass; fuzzing runs on a schedule |
| [6.7 Import UI](milestones/06.07-import-ui.md) | 2 | A “Paste link or config” field and an “Open file” button, the list of unsupported or dropped parameters, wiring into the three editors with confirmation before replacing filled-in fields | Links and `.conf` files from the bench fill in the forms of all three editors |
| [6.8 Export](milestones/06.08-export.md) | 2 | An “Export” button in the editors, generators for the same formats, export message codes with their ki18n entries, secrets only by explicit choice (file with mode 0600 or the clipboard) | Export → import preserves every field the format carries |
| [6.9 UI check](milestones/06.09-ui-check.md) | 1 | A check that plasma-nm's stock “Import VPN connection” and “Export” load our plugin without side effects and that it declines; the manual UI checklist, including the banner | The checklist is passed |

## Stage 7. MVP release

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [7.1 Documentation and translation](milestones/07.01-docs-translation.md) | 2 | README in English and Russian with installation instructions (including restarting the session after an upgrade and the “No internet after a VPN failure” section), core license information and the vendored LGPL headers, UI translation and `Name[ru]`/`Description[ru]` in the metadata | A person with no context installs the packages in a clean VM following the README (from the test repository) |
| [7.2 Acceptance](milestones/07.02-acceptance.md) | 2 | Running all MVP acceptance criteria from `design.md` on a clean VM installed from the test repository; Wi-Fi ↔ Ethernet switching on the hardware test machine (over ssh), if it is available; fixes | All criteria are met, except installation from the public repository, which is checked in 7.3 |
| [7.3 Publication](milestones/07.03-publication.md) | 1 | Release 0.1.0 under the package names settled in 7.1 | The release is published, installation from the public repository works |

## Stage 8. Version 0.2.0

Laid out on 29 November 2026, after the 0.1.0 release, and revised after two reviews the same day. The scope is the phase 2 items that do not wait on open design questions: IPv6 inside the tunnel, per-core isolation, TUIC, AnyTLS, ShadowTLS, and import of AmneziaVPN `vpn://` links and client JSON configs. Rule-based routing, subscriptions and the AmneziaWG kernel module move to stage 9.

Order and reasons:

- **Upgrade safety first (8.1, 8.2).** A session of 0.1.0 running during the upgrade keeps using our data files, binaries and chains, so every later change must keep it working, and CI must prove it.
- **Prototypes before code.** The two items with the most unknowns start with a prototype in the manner of stage 0: IPv6 (8.3, 8.4) and isolation (8.9). Each ends with a go/no-go recorded in design.md.
- **IPv6 before the new protocols**, so they are built with it.
- **Isolation before the new protocols**, so they are written against the new core units. If 8.9 is a no-go without a fallback, 8.10 and 8.11 are dropped and 8.12 follows 8.8 directly.

The acceptance criteria are in design.md, “Acceptance criteria for 0.2.0”.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [8.1 Upgrade compatibility](milestones/08.01-upgrade-compatibility.md) | 2 | The rule that a release keeps what a running session of the previous one uses readable and safe; data loaded once per session; chains of both releases exempt cores of both; the guard, helpers and templates compatible; the widget library's soname per release | Unit and golden tests of the compatibility rules pass |
| [8.2 Upgrade job in CI](milestones/08.02-upgrade-ci.md) | 2 | A CI job on a fresh VM (`upgrade.yml`): the published release's packages, a connection up, an upgrade to the packages under test, then the old session's failure paths; run when a tag is released, before signing, and by hand | An upgrade from 0.1.0 with a connection up survives a core crash, a parent change, a give-up, a `kill -9` of the old daemon and an NM restart |
| [8.3 IPv6 prototype: cores](milestones/08.03-ipv6-prototype-cores.md) | 2 | Bench IPv6 egress; sing-box with a ULA /64, xray in fd mode, amneziawg-go with IPv6 `AllowedIPs`, by hand; a server over IPv6 with the IPv6 default route through the tunnel | IPv6 TCP, UDP and ping pass through each core, or the reason is recorded |
| [8.4 IPv6 prototype: NetworkManager](milestones/08.04-ipv6-prototype-nm.md) | 2 | `HAS_IP6` and `Ip6Config`; the reconnect cycle and stepping aside; `ipv6.method` of plasma-nm profiles; IPv6 DNS priority; address selection | The rules for 8.5–8.8 and the go/no-go are in design.md |
| [8.5 IPv6 schema and pool](milestones/08.05-ipv6-schema-pool.md) | 2 | Schema 2, DNS by family with at least one IPv4 server, MTU of at least 1280 with IPv6; the ULA prefix and per-profile /64 | Unit tests of the schema, validator and pool pass |
| [8.6 IPv6 in the daemons](milestones/08.06-ipv6-daemons.md) | 2 | The templates, `Ip6Config` and `HAS_IP6`, IPv6 DNS only in `Ip6Config`; the reconnect cycle and stepping aside; cleanup | `nmcli connection up` of each protocol with IPv6 on → IPv6 reaches the bench through the tunnel |
| [8.7 IPv6 leak protection](milestones/08.07-ipv6-leak-protection.md) | 2 | The guard and kill switch checked with IPv6 through the tunnel; `allow-lan` for IPv6; captures that exclude only ND and MLD; a CI budget | CI green: nothing leaks with IPv6 on or off |
| [8.8 IPv6 in the editors and import](milestones/08.08-ipv6-editors-import.md) | 1 | “IPv6 through the VPN” for the proxy editors; AmneziaWG IPv6 fields, import and export; the UI checklist | A `.conf` with IPv6 entries is imported, saved and connected with IPv6 through the tunnel |
| [8.9 Isolation prototype](milestones/08.09-isolation-prototype.md) | 2 | `DynamicUser=` core units; the exemption by an `NFTSet=` set; a TUN with no owner; `/run/amneziawg`; cross-core access before and after; old and new sessions side by side | Go or no-go with the fallback, recorded in design.md |
| [8.10 Isolation: core units](milestones/08.10-isolation-units.md) | 2 | The chosen scheme, exemption, TUN and xray's helper in the daemons and rules | The integration suite is green with isolated cores |
| [8.11 Isolation: AmneziaWG, packaging, upgrade](milestones/08.11-isolation-packaging.md) | 2 | `/run/amneziawg`; sysusers and tmpfiles; the guard for both schemes; cross-core and upgrade cases | Cross-core access fails in CI; the upgrade job passes with isolation |
| [8.12 sing-box package for several protocols](milestones/08.12-sb-multi-protocol.md) | 2 | The generator places `extra` by outbound tag; golden naming; a sing-box fingerprint list; packaging for several service types; the CI budget for new protocols | The Hysteria2 suites pass unchanged on the reworked package |
| [8.13 TUIC daemon](milestones/08.13-tuic-daemon.md) | 2 | TUIC keys, template, allowlist, tests; a TUIC server on the bench | `nmcli connection up` → traffic and DNS through TUIC to the bench |
| [8.14 AnyTLS daemon](milestones/08.14-anytls-daemon.md) | 1 | The same for AnyTLS | The same |
| [8.15 ShadowTLS daemon](milestones/08.15-shadowtls-daemon.md) | 2 | ShadowTLS v3 over Shadowsocks: the two-outbound chain, UDP over TCP required, the method list | The same, UDP (DNS) and the liveness check included |
| [8.16 Editors for the new protocols](milestones/08.16-new-editors.md) | 2 | Three editors from the shared blocks; metadata, translations, the UI checklist | A profile of each created in plasma-nm connects from the applet |
| [8.17 Links for the new protocols](milestones/08.17-new-links.md) | 2 | Import and export of `tuic://` and `anytls://`; fuzz targets | Export → import keeps every field the format carries |
| [8.18 `vpn://`: decoding and AmneziaWG](milestones/08.18-vpn-link-awg.md) | 2 | Decoding, the two-level JSON with limits, the container choice, the AmneziaWG mapping; fixtures built from the client's source | AmneziaWG `vpn://` links fill the editor |
| [8.19 `vpn://`: Xray, refusals, fuzzing](milestones/08.19-vpn-link-xray.md) | 1 | The Xray mapping, the refusals, a fuzz target | Xray links fill the VLESS editor; full-access links and API keys are refused |
| [8.20 Client JSON import](milestones/08.20-client-json-import.md) | 2 | xray client JSON and sing-box client JSON, with cycle and depth limits | A config of each kind fills the right editor |
| [8.21 Documentation and release rehearsal](milestones/08.21-docs-rehearsal-0.2.md) | 1 | A second-release rehearsal in the test repository; README; the Russian catalog; design.md | A person upgrades and installs 0.2.0 from the test repository following the README |
| [8.22 Acceptance: protocols, IPv6, import](milestones/08.22-acceptance-protocols.md) | 2 | The criteria for the six protocols, IPv6 and import on a clean VM from the test repository | These items of the record are met |
| [8.23 Acceptance: upgrade, isolation, UI](milestones/08.23-acceptance-upgrade.md) | 1 | The upgrade from the published 0.1.0, isolation, the UI checklist | The acceptance record is complete |
| [8.24 Publication of 0.2.0](milestones/08.24-publication-0.2.md) | 1 | Release 0.2.0; installation and upgrade checks | The release is published; installation and `apt upgrade` from 0.1.0 work on clean VMs |

**Stage outcome:** release 0.2.0.

## Stage 9. Version 0.3.0

Laid out on 2 December 2026, after the 0.2.0 release, and revised the same day after two rounds of three independent reviews (security, feasibility, users; then consistency, security, feasibility with users). The scope is the rest of phase 2 that the research made ready: rule-based routing, subscriptions with background updates (user-owned), VLESS over TCP with Vision (the main protocol of the panels subscriptions come from), the probe of the server's IPv6 egress, sing-box 1.14.7 ([#7](https://github.com/alldevic/plasma-nm-vpn/issues/7)); and prototypes of the desktop checks (for what 0.2.0 left unchecked) and of the AmneziaWG kernel module (for stage 10).

The decisions are in design.md, “Decided for 0.3.0”.

Order and reasons:

- **The core update and upgrade safety first (9.1, 9.2)**: routing is written against sing-box 1.14.7, and sessions of 0.2.0 and 0.1.0 must survive the upgrade.
- **The desktop prototype early (9.3)**, so that its go or no-go is known before UI work; no milestone but 9.22 depends on it: the editors and the module are tested through offscreen drivers.
- **Criteria before prototypes (9.4)**: the leak criteria for split traffic, the amended Goals and threat model, and the decisions the prototypes share (forced-proxy fetches, how degraded states are shown, the CI layout).
- **Prototypes before code (9.5–9.8)**, each ending with a go or no-go in design.md.
- **VLESS Vision (9.10) before subscriptions**, and **routing (9.11–9.15) before subscriptions (9.16–9.20)**, so that subscription profiles get both from the start.
- **The kernel module prototype (9.23) last**: it serves stage 10.
- **Slack**: three days, spent first on acceptance (9.25).

No-go branches:

- 9.5 no-go: no routing in 0.3.0 (9.6, 9.7, 9.11–9.15, the exemption split and the lists' parts of 9.21 move to stage 10); subscriptions go ahead: `pnv-fetch` (9.11's first task) moves into 9.18, and 9.19 drops the mode and the lists from the subscription's defaults.
- 9.6 no-go: 9.13 moves; 9.7 no-go: 9.14 moves and 9.11 drops the AmneziaWG sets.
- 9.8 no-go: its fallback design if it has one, otherwise 9.16–9.20 and the subscription parts of 9.21 and 9.22 move, and 0.3.0 ships routing and Vision.
- 9.3 no-go: 9.22 moves, and the 0.2.0 “Not checked” items stay.
- 9.23 is cut or no-go: nothing else changes.

If the stage runs late, cut in this order: 9.23, then 9.22, then 9.17, then 9.7 and 9.14 (with 9.11's AmneziaWG sets).

The acceptance criteria are in design.md, “Acceptance criteria for 0.3.0” (written in 9.4).

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [9.1 sing-box 1.14.7](milestones/09.01-sing-box-1.14.7.md) | 1 | The pin and golden configs ([#7](https://github.com/alldevic/plasma-nm-vpn/issues/7)); 0.2.0's golden configs kept for `check-golden`; the rootless checks; whether 0.2.x releases go out early | CI green on 1.14.7; #7 closed |
| [9.2 Upgrade compatibility](milestones/09.02-upgrade-compat-0.3.md) | 1 | Upgrades from 0.2.0 and 0.1.0: data loaded once per session verified, nft templates only grow, the 0.1.0 exemption kept; the upgrade job from both | `upgrade.yml` green from 0.1.0 and 0.2.0 |
| [9.3 Prototype: desktop checks](milestones/09.03-desktop-prototype.md) | 1 | Plasma in the VM logged in by script; one check of kded6's prompt; AT-SPI against QEMU input and screenshots; a local release check | Go or no-go, recorded in design.md |
| [9.4 Threat model and criteria for 0.3.0](milestones/09.04-threat-model-0.3.md) | 1 | Goals, threat model, the leak oracle as an allowlist, forced-proxy fetches, one mechanism for degraded states, the CI layout, the 0.3.0 criteria | design.md has them |
| [9.5 Prototype: routing in sing-box](milestones/09.05-routing-prototype-sing-box.md) | 2 | Direct traffic bound to the parent device; the nft exemption split per profile; generator invariants per mode with a JSON-walking test; fetches by source; a first connect without lists; the rule-set format; the IPv6 probe's send path; a list mirror on the bench | Go or no-go with the design, recorded in design.md |
| [9.6 Prototype: routing in xray](milestones/09.06-routing-prototype-xray.md) | 1 | The same for xray without capabilities; lists applied at reconnect | Go or no-go, recorded in design.md |
| [9.7 Prototype: routing for AmneziaWG](milestones/09.07-awg-routing-prototype.md) | 2 | An nft set and a mark at the real lists' size; the exemption in older chains; two profiles; upgrades | Go or no-go, recorded in design.md |
| [9.8 Prototype: subscriptions](milestones/09.08-subscriptions-prototype.md) | 2 | An updater in the Plasma session (or a user service); user-owned connections and their lifecycle; the fetch path; `pnv-fetch`; libraries; the marker | Go or no-go with the design, recorded in design.md |
| [9.9 The server's IPv6 egress](milestones/09.09-ipv6-probe.md) | 1 | A query to the profile's IPv6 DNS server through the tunnel before `Config`; IPv4-only without an answer; on reconnect too | The reason shown; under 1 s added; in CI |
| [9.10 VLESS over TCP with Vision](milestones/09.10-vless-vision.md) | 2 | Transport raw with Reality and `xtls-rprx-vision` in the profile, generator, editor, import and export; the bench | A Vision link connects to the bench; CI green |
| [9.11 Rule lists](milestones/09.11-rule-lists.md) | 2 | `pnv-fetch`; text lists fetched and checked in a sandbox, compiled by us; caps and freshness; root only copies and renames; through the tunnel only | Lists update in the VM through the tunnel; a broken, hostile or rolled-back list is never used |
| [9.12 Routing in sing-box](milestones/09.12-routing-sing-box.md) | 2 | Schema 3; validation of the keys; the generator and the nft split; cases in the routing job; upgrade cases | Each mode routes as it says with no leak, within the budget |
| [9.13 Routing in xray](milestones/09.13-routing-xray.md) | 2 | The same for VLESS (XHTTP and Vision) | The same |
| [9.14 Routing for AmneziaWG](milestones/09.14-routing-awg.md) | 2 | IP lists by 9.7's design; cleanup; upgrade cases | The same, for IP lists; setup under 2 s |
| [9.15 Routing in the editors](milestones/09.15-routing-editors.md) | 2 | The “Routing” group; the user's named lists expanded into profiles; the lists' state and degraded states | A profile made in its form routes as its mode says |
| [9.16 Subscription parser](milestones/09.16-subscription-parser.md) | 2 | Share links, sing-box and xray JSON; headers; limits; identity; what is never taken; fuzzing; the usable share of each panel's servers | Fixtures parse; untrusted input refused or dropped; the share recorded |
| [9.16a Trojan](milestones/09.16a-trojan.md) | 3 | Trojan in sing-box over TCP, WebSocket and gRPC, with TLS or Reality: service, keys, generator, links, editor, bench (decided 2026-12-03 from 9.16's share) | Each transport connects with no leak; the panels' Trojan servers parse |
| [9.16b Shadowsocks](milestones/09.16b-shadowsocks.md) | 2 | Shadowsocks 2022 and AEAD in sing-box, the same parts | Each method family connects with no leak; the panels' Shadowsocks servers parse |
| [9.17 Clash and Mihomo subscriptions](milestones/09.17-subscription-yaml.md) | 1 | `proxies:` of YAML through the same mapping | Fixtures parse |
| [9.18 Subscription fetch](milestones/09.18-subscription-fetch.md) | 2 | `pnv-fetch` for subscriptions; the path; HWID; state; notifications; a blocked panel; the bench panel as a CI fixture | Fetches through the tunnel and directly; the trust rules hold |
| [9.19 Subscription merge](milestones/09.19-subscription-merge.md) | 2 | The user picks servers; create and update in place; the user's choices and the leak keys kept; tombstones; “Managed by” | The bench panel's changes keep the chosen connections in step |
| [9.20 Subscriptions in System Settings](milestones/09.20-subscriptions-kcm.md) | 2 | The module: add, defaults, servers, state, traffic and expiry; plain-text provider text; search keywords | A subscription added through its driver lists its chosen connections in `nmcli` |
| [9.21 Packaging](milestones/09.21-packaging-0.3.md) | 1 | The lists' unit and timer, the updater, the KCM, dependencies, the soname; removal | Packages install, upgrade and remove cleanly; test_80 covers the new parts |
| [9.22 Desktop checks](milestones/09.22-desktop-checks.md) | 2 | On 9.3's go: kded6's prompt, the keychain, the applet, the routing group and the module, by scripts | The 0.2.0 “Not checked” items and the new UI pass |
| [9.23 Prototype: AmneziaWG kernel module](milestones/09.23-awg-kmod-prototype.md) | 1 | DKMS build in the VM, a handshake with amneziawg-go, the known bugs, autoload, a measurement | Go or no-go for stage 10, recorded in design.md |
| [9.24 Documentation and release rehearsal](milestones/09.24-docs-rehearsal-0.3.md) | 1 | README in both languages, the catalog, design.md; a rehearsal from 0.1.0 and 0.2.0 | The rehearsal passes; README, catalog and design.md complete |
| [9.25 Acceptance](milestones/09.25-acceptance-0.3.md) | 2 | The 0.3.0 criteria with the method of each | `docs/acceptance-0.3.0.md` complete |
| [9.26 Publication of 0.3.0](milestones/09.26-publication-0.3.md) | 1 | Release 0.3.0; installation and upgrade checks | Published; installation and `apt upgrade` from 0.2.x and 0.1.0 work |

**Stage outcome:** release 0.3.0.

## Stage 10. Version 0.4.0

Laid out on 4 December 2026, after the 0.3.0 release, and revised the same day after two rounds of three independent reviews (security, feasibility, users; then consistency, security, feasibility with users) and a third, holistic one. The owner chose the stage's candidates; after the reviews the same day, four of them moved to stage 11. These were system-wide subscriptions, whose connections members of `netdev` and `sudo` may read and edit on Debian, and age-encrypted subscriptions, which no known panel serves. They also included the automatic server choice and forcing an application through the VPN, the two parts that fail open most easily. 9.23's no-go moved the AmneziaWG kernel module. Kept: VMess and VLESS over more transports for subscriptions, domain rules for AmneziaWG, direct routing by application, latency on demand, and export and import of the user's lists. Upgrades are supported from 0.3.0 and 0.2.0, and from 0.1.0 with no 0.1.0 session up: the apt source follows the latest release, so 0.1.0 installations go straight to 0.4.0, and a `preinst` refuses while a 0.1.0 session is up, since 0.1.0's files are dropped as `compat/README.md` promised (decided 2026-12-04).

The decisions go to design.md, “Decided for 0.4.0” (started in 10.3).

Order and reasons:

- **Upgrade safety and 0.3.0's leftovers first (10.1, 10.2)**, with room made in CI (the main suite already takes about 25 of its 30 minutes a job) and fuzzers runnable in the dev VM.
- **Criteria before prototypes (10.3)**: DNS-filled sets, applications as cgroups and latency probes each change the threat model; the first review found that the draft's DNS design let any `.ru` name send any address direct.
- **Prototypes before code (10.4–10.7)**, each ending with a go, a partial go or a no-go in design.md, within its days.
- **A re-plan gate at the end of 10.7**: the prototypes' estimates are summed and the gate passes only if they fit the stage's 40 days, the slack kept for acceptance; if not, the owner cuts by the cut order before any code.
- **Protocols (10.8–10.12) first among the features**: a third of the panels' servers are still unusable, which users meet first. VLESS comes before VMess, whose xray settings, if 10.4 puts it on xray, build on VLESS's; each is split into its core and its editor and bench, as Trojan took three days in 9.16a.
- **The lists' export (10.13)** next: cheap, independent and never cut.
- **Domain rules for AmneziaWG (10.14–10.18), then applications (10.19–10.21), then latency (10.22)**, so that the cut order drops from the end.
- **CI checkpoints** after 10.12 and after the last of 10.14–10.21 kept: the batch is pushed when the owner decides, and all suites run on it.
- **Each feature's README section is written in its milestone**; 10.25 completes and checks them.
- **Slack**: four days, spent first on acceptance (10.27).

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [10.1 Upgrade and downgrade compatibility](milestones/10.01-upgrade-compat-0.4.md) | 1 | 0.4.0~dev; upgrades from 0.3.0 and 0.2.0, and from 0.1.0 with a `preinst` refusing while its session is up; templates only grow; new behaviour only in new keys; a downgrade table; the module beside an older updater | `upgrade.yml` green from 0.3.0, 0.2.0 and 0.1.0 (refused with a session); the downgrade table started. |
| [10.2 0.3.0's leftovers and the CI budget](milestones/10.02-leftovers-0.3.md) | 1 | Purge without stopping others' amneziawg-go; the entry named “VLESS”; notifications read back; a CI layout for 0.4.0; fuzzers in the dev VM | Each leftover closed; the CI layout leaves room for 0.4.0's suites; the fuzzers run locally. |
| [10.3 Threat model and criteria for 0.4.0](milestones/10.03-threat-model-0.4.md) | 2 | The Goals amended; “Decided for 0.4.0” started; the threat model; rules for DNS-filled sets, applications and probes; the new degraded states; the criteria with their oracles | design.md has the threat model, the rules, “Decided for 0.4.0” started and the criteria for 0.4.0. |
| [10.4 Prototype: more protocols for subscriptions](milestones/10.04-protocols-prototype.md) | 1 | VMess and VLESS over WebSocket, gRPC, HTTPUpgrade, XHTTP and TLS: core, keys, refusals, insecure TLS with a warning, a 3-point share rule | Go or no-go per protocol and transport, with the core, the keys, the share and an estimate of 10.8–10.12, recorded in design.md. |
| [10.5 Prototype: domain rules for AmneziaWG](milestones/10.05-awg-domains-prototype.md) | 2 | A sandboxed resolver; root decides by the name asked; the ranges never added; a conntrack mark; compiled names; the oracle cases | Go, a partial go (proxied names only: the blocked list and the user's proxied names, no direct set filled from DNS) or no-go, with an estimate of 10.14–10.18, recorded in design.md. |
| [10.6 Prototype: direct routing by application](milestones/10.06-per-app-prototype.md) | 2 | The root watcher of the owner's app scopes; a mark and a per-session table for every core; applications in the user's lists, direct only | Go or no-go, with an estimate of 10.19–10.21, recorded in design.md. |
| [10.7 Prototype: latency on demand, and the re-plan gate](milestones/10.07-latency-prototype.md) | 1 | Latency on demand over an authenticated path; the re-plan gate | Go or no-go for the measurement, recorded in design.md; the gate passed or the cuts made. |
| [10.8 VLESS over more transports: the core](milestones/10.08-vless-transports-core.md) | 2 | On 10.4's go: keys, validators, generator, links, client JSON, fuzzing | Unit tests and fuzzing green; golden configs checked. |
| [10.9 VLESS over more transports: the editor and the bench](milestones/10.09-vless-transports-editor.md) | 2 | The Transport and TLS groups; bench inbounds; a case per transport, certificates refused, attack vectors | Each transport 10.4 took connects with no leak, in the VM. |
| [10.10 VMess: the core](milestones/10.10-vmess-core.md) | 2 | On 10.4's go: keys, validators, generator, links, client JSON, fuzzing | Unit tests and fuzzing green; golden configs checked. |
| [10.11 VMess: the editor and the bench](milestones/10.11-vmess-editor.md) | 1 | The editor and its translations; the bench; the protocol cases | VMess over each transport 10.4 took connects with no leak, in the VM. |
| [10.12 Subscriptions take the new protocols](milestones/10.12-subscription-protocols.md) | 1 | The parser and the Clash mapping; the share measured again; the first CI checkpoint | The fixtures parse; the share recorded; CI green at the checkpoint. |
| [10.13 Export and import of the user's lists](milestones/10.13-lists-export.md) | 1 | A versioned file; merge by default; what changes shown; broad direct entries confirmed; fuzzing | A list exported and imported round-trips; hostile files are refused or confirmed with sentences. |
| [10.14 Domain rules for AmneziaWG: the resolver](milestones/10.14-awg-domains-resolver.md) | 2 | On 10.5's go: the resolver's unit, sandbox and fallback; fuzzing of answers | Unit tests and fuzzing green; a session's resolver answers through the tunnel in the VM. |
| [10.15 Domain rules for AmneziaWG: the root side and the sets](milestones/10.15-awg-domains-sets.md) | 1 | The socket and its checks; the sets and the conntrack mark; NM's DNS in both modes | A session fills its sets from answers, and refuses what the rules refuse, in the VM. |
| [10.16 Domain rules for AmneziaWG: the compiled names](milestones/10.16-awg-domains-names.md) | 1 | The blocked list's names compiled for the resolver; the store's upgrade | The resolver matches the compiled names in the VM; fuzzing green. |
| [10.17 Domain rules for AmneziaWG: cleanup and the cases](milestones/10.17-awg-domains-cases.md) | 2 | Cleanup on every path; the oracle cases; the new degraded states | Each mode routes by domains as 10.5 decided, with no leak; the oracle cases pass. |
| [10.18 Domain rules for AmneziaWG: the editor](milestones/10.18-awg-domains-editor.md) | 1 | Domain entries for AmneziaWG; existing profiles; the README section | A profile made in its form routes by domains. |
| [10.19 Direct routing by application: the watcher](milestones/10.19-per-app-watcher.md) | 1 | On 10.6's go: keys, the ownership check, the hardened watcher, fuzzing | Unit tests and fuzzing green; the watcher tracks emulated scopes in the VM. |
| [10.20 Direct routing by application: the mark and the table](milestones/10.20-per-app-direct.md) | 2 | Marks and tables for every core; the kill switch; cleanup; the cases | Listed applications go directly, the others as the mode; no leak; in the VM. |
| [10.21 Direct routing by application: the lists dialog and the editor](milestones/10.21-per-app-lists.md) | 2 | The picker in the lists dialog, the hints, a `version: 2` lists file, the README section; the second CI checkpoint | A profile made in its form routes a listed application directly; CI green at the checkpoint. |
| [10.22 Latency on demand](milestones/10.22-latency.md) | 1 | On 10.7's go: the button, the column, the cases | The measurement follows the bench's servers; nothing leaves directly that the user did not ask for. |
| [10.23 Packaging](milestones/10.23-packaging-0.4.md) | 1 | The resolver and the watcher; dependencies; removal; test_80 | Packages install, upgrade and remove cleanly; test_80 covers the new parts. |
| [10.24 Desktop checks: the new UI](milestones/10.24-desktop-checks-0.4.md) | 2 | The new forms and dialogs by the scripts | The new UI's items pass by the scripts, recorded in `tests/ui-checklist.md`. |
| [10.25 Desktop checks: the browser and the notifications](milestones/10.25-desktop-checks-browser.md) | 1 | A browser launched from Plasma; the notification popups | The items pass by the scripts, recorded in `tests/ui-checklist.md`. |
| [10.26 Documentation and release rehearsal](milestones/10.26-docs-rehearsal-0.4.md) | 1 | README and release notes in both languages, the catalog, design.md, SECURITY.md; a rehearsal from 0.3.0 and 0.2.0 | The rehearsal passes; README, release notes, catalog and design.md complete. |
| [10.27 Acceptance](milestones/10.27-acceptance-0.4.md) | 2 | The 0.4.0 criteria with the method of each | `docs/acceptance-0.4.0.md` complete. |
| [10.28 Publication of 0.4.0](milestones/10.28-publication-0.4.md) | 1 | Release 0.4.0; installation and upgrade checks | The release is published; installation and `apt upgrade` from 0.3.x, 0.2.x and 0.1.0 work on clean VMs. |

**Stage outcome:** release 0.4.0.

No-go branches:

- 10.4 no-go for a protocol or transport: its milestones drop it; 10.12 takes what remains. A VLESS transport xray deprecates would need a new sing-box service, a branch decided there.
- 10.5 partial go: proxied names only (the blocked list and the user's proxied names), no direct set filled from DNS; no-go (also when undecided in its days): 10.14–10.18 move to stage 11.
- 10.6 no-go: 10.19–10.21 move to stage 11; the lists keep domains and subnets.
- 10.7 no-go: 10.22 moves to stage 11.

If the stage runs late, cut in this order: 10.22, then 10.19–10.21, then 10.14–10.18. The lists' export (10.13) stays.

The re-plan gate (10.7, 2026-12-04): all four prototypes went (10.4 with VLESS over TCP with TLS left out), and their estimates kept the plan's days: 10.8–10.12 8, 10.14–10.18 7, 10.19–10.21 5, 10.22 1, with half a day of CI fixes counted at each checkpoint. The stage fits its 40 days with the four days of slack kept for acceptance: passed, nothing cut.

The acceptance criteria are in design.md, “Acceptance criteria for 0.4.0” (written in 10.3).

**After the release: 0.4.1** (decided by the owner, 2026-12-08). The plan's holistic review of 0.5.0 found that 0.4.0's Measure sends its probes directly while a connection of ours routes by a mode (a probe follows the routing table, and a split session sends a server's address direct). The owner chose a release of its own for it, with sing-box 1.14.8 (#8) taken out of 0.5.0's 11.2; the fix refuses to measure during such a session, and 0.5.0 measures through the session (11.15).

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [10.29 Measure refused during a split session](milestones/10.29-measure-split-session.md) | 1 | The updater refuses to measure while a connection of ours routes by a mode and carries the default route; the module says why; the README corrected; a case | Measure refuses during a split session and measures through a full tunnel, in the VM. |
| [10.30 sing-box 1.14.8](milestones/10.30-sing-box-1.14.8.md) | 1 | The pin and its golden configs; the 0.4 checks of the core as its dynamic user; the suites | The core passes its suites; #8 closed. |
| [10.31 Publication of 0.4.1](milestones/10.31-publication-0.4.1.md) | 1 | `debian/changelog` 0.4.1; CI; the release notes; a rehearsal in the test repository; the tag on master, `sign` approved by the owner; checks from the public repository | The release is published; `apt upgrade` from 0.4.0 works on a clean VM. |

## Stage 11. Version 0.5.0

Laid out on 7 December 2026, after the 0.4.0 release, and revised after two rounds of three independent reviews (security, feasibility, users; then consistency, security, feasibility with users) and a third, holistic one. The owner chose the stage's features from stage 11's candidates: applications forced through the VPN in a split mode, an automatic server choice for a subscription, and system-wide subscriptions. The first round put the three at about 48–50 days; the owner moved system-wide subscriptions to stage 12, with the reviews' findings kept there, and added to the choice an offer of the next server when one fails. The second round found the forced path under-specified (the proxy cores' own direct outbound, its life cycle, uncertainty, DNS) and put the stage at 34 days; the owner accepted 34 days and four of slack, a forced application's life cycle like the kill switch's, and Flatpak supported if it can be matched reliably, marked unsupported otherwise (2026-12-08). The holistic review found that the reject must be defined by the forced path rather than by the session's TUN (a proxy core's split session sends unmarked traffic through its main TUN to the direct outbound), and that 0.4.0's Measure sends its probes directly while a split session is up; the owner first chose to fix Measure in 0.5.0 (11.15), which added a day, then released a fix of its own as 0.4.1 (10.29: Measure refused during a split session); 11.15 measures through the session instead. sing-box 1.14.8 (#8) was planned for this stage; the owner then released it with 0.4.1 (10.30). Left for later as well: age-encrypted subscriptions (no known panel serves them) and the AmneziaWG kernel module (upstream #222 and #227 still open).

The decisions go to design.md, “Decided for 0.5.0” (started in 11.4).

Order and reasons:

- **Upgrade safety, 0.4.0's leftovers and the CI layout first (11.1–11.3)**: the downgrade table to 0.4.0 and its rule before any new key, new keys at schema 5 so that 0.4.0 refuses them, each key's row added by the milestone that adds the key; the case 0.4.0's acceptance left unchecked (an application's IPv6); the packages built once per run and shared, each integration job within 30 minutes start to end (decided by the owner, 2026-12-07).
- **Criteria before prototypes (11.4)**: an application that must go through the tunnel fails open wherever 0.4.0's matching is unsure and wherever a proxy core's own direct outbound can reach it, and a choice that switches servers can be steered or probe directly. A life-cycle table (every state from boot to reboot: whether a forced application is rejected off the tunnel, how widely, who removes it), the precedence of applications, lists and modes, and the candidates' rules are written before any code.
- **Prototypes before code (11.5–11.7)**: the forced path inside the proxy cores, the forced path in the kernel (the reject, uncertainty, AmneziaWG, DNS), and the choice with the offer; each ends with a go, a partial go or a no-go in design.md, within its days.
- **A design review and the re-plan gate (11.8)**: an independent review of 11.4–11.7 before any feature code; the prototypes' estimates summed, passing only at 35 days or fewer with the four days of slack kept for acceptance; otherwise the owner cuts by the cut order before any code.
- **Applications through the VPN (11.9–11.14) first among the features**: they build on 0.4.0's watcher, marks and lists, and users of “only blocked sites” ask for them most. sing-box, xray, AmneziaWG with the reject and DNS, the failure paths by the life-cycle table, sessions and precedence, then the dialog.
- **Measurement through a session (11.15) first among the choice's parts**: it lets Measure work during a split session, which 0.4.1 refuses, and the offer and the choice build on it.
- **The offer and the server in use (11.16) before the background choice (11.17)**, so that the first cut drops the background choice alone.
- **CI checkpoints** at the end of 11.14 and of 11.17, half a day of fixes counted inside each: the batch is pushed when the owner decides, all suites run on it, and each job stays within 30 minutes.
- **An independent security review of the code (11.18)** before packaging and the desktop checks, its fixes charged to the slack and CI run again.
- **Each feature's README section is written in its milestone**; 11.22 completes and checks them.
- **Slack**: four days, spent first on the security review's fixes and on acceptance (11.23).

The re-plan gate (11.8, 2026-12-09): the three prototypes went; their estimates and three independent reviews of the design put the stage at about 46 days, not 35. The owner kept every feature (the forced path, Measure through a session, the offer and the background choice) and the four days of slack after them; the milestones' days below are the new estimates.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [11.1 Upgrade and downgrade compatibility](milestones/11.01-upgrade-compat-0.5.md) | 1 | 0.5.0~dev; the releases upgrades are supported from (asked of the owner); templates only grow; new keys at schema 5; the downgrade table to 0.4.0 and its rule | `upgrade.yml` green from each supported release; the downgrade table and its rule started. |
| [11.2 An application's IPv6](milestones/11.02-core-ipv6-apps.md) | 1 | A direct application in sessions with and without IPv6; the cores' pins checked against upstream once more | The IPv6 cases pass. |
| [11.3 The CI layout](milestones/11.03-ci-layout-0.5.md) | 1 | The packages and the test build made once per run and shared; design.md's budget rule; the layout measured with room for 0.5.0's suites | Each integration job within 30 minutes start to end, measured in CI. |
| [11.4 Threat model and criteria for 0.5.0](milestones/11.04-threat-model-0.5.md) | 2 | The Goals amended; “Decided for 0.5.0” started; the life-cycle table; the precedence table; the reject's scope and exemptions; refusals; the candidates' rules; the offer's rules; the new degraded states; the criteria with their oracles | design.md has the threat model, the tables, “Decided for 0.5.0” started and the criteria for 0.5.0. |
| [11.5 Prototype: the forced path in the proxy cores](milestones/11.05-forced-proxy-cores-prototype.md) | 2 | For sing-box and xray, a forced inbound reached by the application's mark whose only route is the proxy, its DNS remote only; no path from it to the direct outbound | Go or no-go per core, with an estimate of 11.9–11.10, recorded in design.md. |
| [11.6 Prototype: the forced path in the kernel](milestones/11.06-forced-kernel-prototype.md) | 2 | The reject in a chain of its own, passing only the forced path (`lo` and the allowed local network exempt); on uncertainty the owner's `app.slice` steered through the tunnel, the reject as backstop; applications that leave their unit; first packets; AmneziaWG's path; DNS; Flatpak; the life cycle; the test hooks prototyped | Go or no-go, with an estimate of 11.11–11.14, recorded in design.md. |
| [11.7 Prototype: the choice and the offer](milestones/11.07-choice-offer-prototype.md) | 1 | The model, chosen with the owner; probes through the session's proxy outbound only; ranking; a rewrite as one validated set; blocks; the offer's text, action and limits | Go or no-go for the choice and for the offer, with an estimate of 11.16–11.17, recorded in design.md. |
| [11.8 Design review and the re-plan gate](milestones/11.08-design-review-gate-0.5.md) | 1 | An independent review of 11.4–11.7 before any feature code; the re-plan gate | Each finding taken into design.md or recorded with its reason; the gate passed or the cuts made. |
| [11.9 Applications through the VPN: sing-box](milestones/11.09-forced-sing-box.md) | 3 | On 11.5's go: the key at schema 5 (named with the owner) and its validator; the watcher's second set; sing-box's forced inbound; golden configs; fuzzing; its downgrade row and case | Unit tests, golden configs and fuzzing green; a listed application goes only through sing-box's proxy, by a capture of the core's egress, in the VM. |
| [11.10 Applications through the VPN: xray](milestones/11.10-forced-xray.md) | 1.5 | xray's forced inbound; golden configs; the bench's xray server reaching the neutral site | The same for xray. |
| [11.11 Applications through the VPN: AmneziaWG, the reject and DNS](milestones/11.11-forced-awg-reject-dns.md) | 3.5 | AmneziaWG's path; the reject for every core with its exemptions; the names a listed application asks; IPv6 | No packet or name of a listed application off the tunnel in a session, for each core, by the bench's oracle. |
| [11.12 Applications through the VPN: the failure paths](milestones/11.12-forced-failures.md) | 3.5 | Every row of the life-cycle table, with test hooks for the watcher's overflow, error and delay and an absent slice | Each row behaves as the table says, by the bench's oracle. |
| [11.13 Applications through the VPN: sessions, precedence and refusals](milestones/11.13-forced-sessions.md) | 1.5 | Two sessions; precedence; a connection for all users and a core without the path refused; the degraded states read back; cleanup | The cases pass; the banners read back in both languages. |
| [11.14 Applications through the VPN: the lists dialog and the editor](milestones/11.14-forced-lists.md) | 3 | Applications in lists through the VPN; the lists file's version 3, its parser and fuzzing; the hints; Flatpak as 11.6 decided; the README section; the first CI checkpoint | A profile made in its form sends a listed application only through the tunnel in a split mode; CI green at the checkpoint, each job within 30 minutes. |
| [11.15 Measurement through a session](milestones/11.15-measurement-through-session.md) | 3 | Measure through the proxy outbound of a session the user owns, never by the routing table, replacing 0.4.1's refusal during a split session; a second server address on the bench; the last measurement and the last success kept; the README | No probe on the uplink in either split mode with a session up, for each core, by an uplink capture. |
| [11.16 The offer and the server in use](milestones/11.16-offer-server-in-use.md) | 2.5 | On 11.7's go: the last measurement and the last success; the server in use in the module; the offer after a failure; its downgrade row; the README section | A failed server brings the offer by the rules of 11.4; the module shows the server in use. |
| [11.17 The background choice](milestones/11.17-background-choice.md) | 3 | On 11.7's go: the choice, off by default, through the proxy outbound only; candidates; hysteresis; never a connection in use, activating or blocked; races; its switch, strings and README section; the second CI checkpoint | The choice follows the bench's servers, probes nothing directly in either split mode and never touches a connection in use; CI green at the checkpoint. |
| [11.18 Security review](milestones/11.18-security-review-0.5.md) | 1 | An independent review of the code of 11.9–11.17 against 11.4 | Each finding fixed (on the slack, CI run again) or recorded with its reason. |
| [11.19 Packaging](milestones/11.19-packaging-0.5.md) | 1.5 | New parts and dependencies; removal; test_80 with no test hook in the release build; test_99's upgrade cases | Packages install, upgrade and remove cleanly; test_80 covers the new parts. |
| [11.20 Desktop checks: applications through the VPN](milestones/11.20-desktop-forced.md) | 2 | The lists dialog's two pickers by keyboard; an application launched from Plasma only through the VPN in “only blocked sites”; a terminal's program following the mode; what a user sees while it waits | The items pass by the scripts, recorded in `tests/ui-checklist.md`. |
| [11.21 Desktop checks: the offer and the choice](milestones/11.21-desktop-offer-choice.md) | 1 | The server in use and the choice in the module; the offer's notification and its action | The items pass by the scripts, recorded in `tests/ui-checklist.md`. |
| [11.22 Documentation and release rehearsal](milestones/11.22-docs-rehearsal-0.5.md) | 1 | README and release notes in both languages, the catalog, design.md, SECURITY.md; a rehearsal from 0.4.0 and the older supported releases | The rehearsal passes; README, release notes, catalog and design.md complete. |
| [11.23 Acceptance](milestones/11.23-acceptance-0.5.md) | 2 | The 0.5.0 criteria with the method of each | `docs/acceptance-0.5.0.md` complete. |
| [11.24 Publication of 0.5.0](milestones/11.24-publication-0.5.md) | 1 | Release 0.5.0; installation and upgrade checks | The release is published; installation and `apt upgrade` from each supported release work on clean VMs. |

**Stage outcome:** release 0.5.0.

No-go branches:

- 11.5 no-go for a proxy core: that core refuses a profile with applications through the VPN at Connect, and its editor says so; the kernel's reject alone never makes it safe, as the core's own direct outbound passes it.
- 11.6 no-go: the forced path has no safe ground for any core; 11.9–11.14 move to stage 12.
- 11.7 no-go for the choice: 11.17 moves to stage 12. No-go for the offer: 11.16 keeps the server in use and the last measurement only.

If the stage runs late, cut in this order: 11.17, then 11.16, then the forced path of one core after another (xray, then sing-box, then AmneziaWG). 11.1–11.3 and 11.15 stay. Each of these ships whole or not at all: the background choice, the offer, and the forced path of a core.

The acceptance criteria will be in design.md, “Acceptance criteria for 0.5.0” (written in 11.4).

## Stage 12. Version 0.6.0

Laid out on 9 December 2026, after the 0.5.0 release, and revised after three independent reviews of the draft (security, feasibility, users). The owner chose the stage's features (2026-12-09): the Chromium-based browsers users install from their vendors, Electron applications and Telegram followed as reliably as Chromium is; Flatpak applications in the applications lists (marked not available in 0.5.0); a listed application already running at Connect adopted, not left direct; the connection's banner naming a listed application that cannot be followed; “(auto)” told apart in its editor; 0.5.0's acceptance left-overs; the owner's interface remarks last among the features; the blocked candidates only re-checked. System-wide subscriptions were weighed and dropped (a root updater on untrusted data, connections for all users without applications, offer or choice, their secrets readable by `netdev` and `sudo` members, and no request for them). Upgrades with connections up from 0.5.x only. The owner set no budget; the reviews put the stage at about 32.5 days and 3 of slack. It runs as stage 11 did: questions first, then autonomous; the owner pushes the main repository.

The decisions go to design.md, “Decided for 0.6.0” (started in 12.4).

Order and reasons:

- **Upgrade safety, the blockers and 0.5.0's left-over first (12.1–12.3)**: 0.6.0~dev and `preinst` refusing an upgrade from before 0.5.0 while a session is up (its message says to disconnect first); the scaffolding of schema 6 and the downgrade table to 0.5.0, whose rules 12.4 decides; what blocks age subscriptions, the AmneziaWG kernel module and VLESS over TCP with TLS, each taken in only on the owner's word and re-summed at the gate; Clear and Connect pressed on the desktop under a block, early, as a bug there would be a 0.5.1.
- **Criteria before provisioning and prototypes (12.4)**, from the reviews: an alias applies to a forced list always, to a direct list only if one application alone produces that scope name (otherwise it would send other programs around the VPN); “the same application in both lists” is the intersection of the expanded sets, and a unit name never matches two listed ids; aliases are package data, never a profile's or the lists file's; a Flatpak entry is its own kind, matched against Flatpak's scope names exactly, and a forced one needs schema 6 so that 0.5.0 refuses the profile instead of following the mode; a direct entry needs no bump; a 0.5.0 profile that the new aliases make overlap keeps working, forced winning, said in the journal; who can name units (only the owner's processes; an application names its own scope; a Flatpak with the session bus can leave its scope: forcing a Flatpak is not containment); the oracles look at sockets (each socket keeps the cgroup it was made in), at destinations the mode sends directly, over UDP and QUIC, WebRTC and the application's own DoH, by every launch path, with a negative control; a listed application running at Connect adopted, its old flows reset; the banner's rule; the upgrade's behaviour change named once at the first Connect.
- **The VM provisioned once (12.5)**: the bench down while the VM fetches the vendors' packages and Flathub's runtimes, then a snapshot of its own (“apps”); the versions recorded. These licences keep them out of CI: their checks are the VM's and are re-run at each release.
- **Prototypes before code (12.6–12.9)**: the vendors' browsers, Electron and Telegram; Flatpak and its helpers (`flatpak-portal`, `flatpak-spawn`, zypak, the portals); adopting a running application at Connect; where the editor can learn that it edits “(auto)”. Each ends with a go, a partial go per application, or a no-go in design.md.
- **A design review and the gate (12.10)**, with a security reviewer who sees the prototypes' raw captures and per-socket cgroups; the estimate summed against the plan's.
- **The features (12.11–12.14)**, with a CI checkpoint after them (12.15); **the owner's interface remarks (12.16)** last among the features, so that the security review, the desktop checks and the catalog cover them, then a second checkpoint.
- **Security review, packaging, desktop checks, documents, rehearsal, acceptance and publication (12.18–12.23)** as in stage 11; the security review also reads 12.1's maintainer scripts and the alias table.

| Milestone | Days | What gets done | Done when |
|------|------|-------------|---------------|
| [12.1 Upgrade and downgrade compatibility](milestones/12.01-upgrade-compat-0.6.md) | 1 | 0.6.0~dev; upgrades from 0.5.x with sessions up, older ones refused while a session is up with “disconnect, then upgrade”; schema 6's scaffolding; the downgrade table to 0.5.0 started | `upgrade.yml` green from 0.5.0, the refusal from 0.4.1 checked; the table started. |
| [12.2 The blockers, checked](milestones/12.02-blockers.md) | 0.5 | age in Debian and a panel serving it; amneziawg upstream #222 and #227; a panel offering VLESS over TCP with TLS | Each blocker's state in design.md; an unblocked one proposed to the owner. |
| [12.3 Clear and Connect on the desktop](milestones/12.03-clear-and-connect.md) | 0.5 | The offer under a block pressed by the script; a fix released as 0.5.1 if it fails | It passes by the script. |
| [12.4 Criteria for 0.6.0](milestones/12.04-criteria-0.6.md) | 1.5 | “Decided for 0.6.0”: the aliases' asymmetry and the intersection rule; the Flatpak entry's kind and schema 6; overlap after the upgrade; who names units; socket-based oracles with a negative control; adoption at Connect; the banner; the upgrade's notice; the criteria | design.md has them. |
| [12.5 The VM provisioned](milestones/12.05-vm-apps.md) | 1 | The bench down; Google Chrome, Yandex Browser, Brave, Vivaldi, Opera, Microsoft Edge, Discord, Signal, Element, VS Code and Telegram from their vendors' packages; Debian's Telegram; Flatpak with Flathub's Telegram, Chromium and an Electron application; versions recorded; snapshot “apps” | The snapshot holds every application, each launching. |
| [12.6 Prototype: the vendors' browsers, Electron and Telegram](milestones/12.06-vendors-prototype.md) | 3.5 | Each launched by every path (KIO, `xdg-open`, a link from another application, the portal, session restore, a second instance, its channels): the unit of every socket, the scopes it moves to, its helpers; forced and direct by an uplink capture to directly-routed destinations over TCP, QUIC and WebRTC, with the alias removed as control; whether the watcher can follow a move rather than a name | Per application: followed as is, by an alias (direct too only if its scope name is its own), or not followable; recorded with an estimate of 12.11. |
| [12.7 Prototype: Flatpak](milestones/12.07-flatpak-prototype.md) | 2.5 | KIO's unit around a Flatpak launch; Flatpak's scope names and escaping; user and system installs; every socket's unit, `flatpak-portal`'s spawns and zypak's sandboxes included; `flatpak-spawn --host`; the sandbox's DNS; a Flatpak update while it runs | Go, partial go per application, or no-go, with an estimate of 12.12, in design.md. |
| [12.8 Prototype: a running application adopted at Connect](milestones/12.08-adopt-prototype.md) | 1 | A listed application already running when a forced session starts: its units forced at once, its old flows reset (conntrack and its sockets), what Telegram, a browser and an Electron application do then | Go or no-go with its method and an estimate of 12.13. |
| [12.9 Prototype: “(auto)” in its editor](milestones/12.09-auto-editor-prototype.md) | 0.5 | Where the editor can learn it edits “(auto)” without a `vpn.data` key 0.5.0 refuses (a VPN setting property, the updater's state, NM's id), kept by a save in 0.6.0's editor and harmless to 0.5.0's | One way chosen with the owner, with its downgrade row. |
| [12.10 Design review and the gate](milestones/12.10-design-review-gate-0.6.md) | 1 | An independent review of 12.4–12.9 with their raw captures; the estimate summed; the cut order: Electron, then Flatpak's Chromium-based applications, then 12.16 | Each finding taken or recorded; the gate passed or the owner cuts. |
| [12.11 Aliases and the vendors' applications](milestones/12.11-aliases.md) | 2.5 | On 12.6: the alias table with the direct rule, the intersection check in the profile and the lists, the picker's note for what cannot be followed (what happens instead: the mode), cases with emulated units and the negative control, `test-resrules` | Each application of 12.6's go forced and direct as Chromium is, by the cases; no unit matches two listed ids. |
| [12.12 Flatpak in the applications lists](milestones/12.12-flatpak.md) | 4 | On 12.7: the matcher for Flatpak's scopes, the picker offering them, the entry's kind and schema 6, the lists file's version, `fuzz_appmatch` extended with seeds, emulated `app-flatpak-…` scopes in the cases (no Flatpak in the CI image), the downgrade row and test_99 case, the README | A listed Flatpak application forced and direct by the bench's oracle; 0.5.0 refuses a forced Flatpak profile. |
| [12.13 Adoption at Connect and the banner](milestones/12.13-adopt-banner.md) | 2 | On 12.8: a running listed application adopted; the banner and a notification naming a listed application that runs outside its unit or is known not followable, from the same table, also for imported lists; the upgrade's notice at the first Connect | The cases pass; the banner reads back in both languages. |
| [12.13b Telegram's networks and the applications' status](milestones/12.13b-telegram-networks-status.md) | 2.5 | The owner's choices at the gate: a list of Telegram's published networks offered when Telegram is checked (third-party data, its source and date, kept up to date like the lists); each listed application's status in the connection's details (followed, not running, cannot be followed) | Checking Telegram offers its networks, and Telegram goes through the VPN by them; the details read back each application's status. |
| [12.14 “(auto)” in its editor](milestones/12.14-auto-editor.md) | 1 | On 12.9: the editor says it edits “(auto)”, offers no Detach, and points to turning the choice off; the README's known limitation removed | The editor of “(auto)” says what it is, by the desktop script. |
| [12.15 CI checkpoint](milestones/12.15-ci-checkpoint-1.md) | 0.5 | The batch pushed when the owner decides; every suite; fixes | CI green, each job within 30 minutes. |
| [12.16 The owner's interface remarks](milestones/12.16-owner-remarks.md) | 2 | The owner's remarks (collected before the gate, estimated there), each done with the owner's decision, its strings translated, its desktop check updated | Each remark done or answered with its reason. |
| [12.17 CI checkpoint](milestones/12.17-ci-checkpoint-2.md) | 0.5 | As 12.15 | CI green. |
| [12.18 Security review](milestones/12.18-security-review-0.6.md) | 1.5 | An independent review of 12.1's scripts and 12.11–12.16's code, the alias table included | Each finding fixed or recorded with its reason. |
| [12.19 Packaging](milestones/12.19-packaging-0.6.md) | 0.5 | New parts; test_80; test_99's upgrade and downgrade cases | Packages install, upgrade and remove cleanly. |
| [12.20 Desktop checks](milestones/12.20-desktop-0.6.md) | 1.5 | The pickers with Flatpak and the vendors' applications by keyboard; one of each kind forced from Plasma; the banner; a new user following “A messenger through the VPN” from a fresh install | The items pass by the scripts, in `tests/ui-checklist.md`. |
| [12.21 Documentation and release rehearsal](milestones/12.21-docs-rehearsal-0.6.md) | 1 | README in both languages in step; release notes with the table of checked applications, what changes for existing lists, reconnect and restart after upgrading, Flatpak's limits, going back to 0.5.x; the catalog; SECURITY.md; a rehearsal from 0.5.0 and the refusal from 0.4.1 | The rehearsal passes; the documents complete. |
| [12.22 Acceptance](milestones/12.22-acceptance-0.6.md) | 1.5 | The 0.6.0 criteria with the method of each | `docs/acceptance-0.6.0.md` complete. |
| [12.23 Publication of 0.6.0](milestones/12.23-publication-0.6.md) | 1 | Release 0.6.0; installation and upgrade checks | The release is published; installation and `apt upgrade` from 0.5.0 work on clean VMs. |

**Stage outcome:** release 0.6.0. 32.5 days of milestones and 3 of slack as planned; after the gate (12.10) about 35 with the owner's additions (12.13b), the slack spent on the prototypes' rest.

No-go branches:

- 12.6 for an application: it stays as 0.5.0 has it (followed only if its units carry its id); the picker and the banner say it may not be followed.
- 12.7 no-go: Flatpak stays not available, with a clearer reason; 12.12 is dropped. A partial go keeps only the applications whose every socket stays in their scope.
- 12.8 no-go: a listed application running at Connect is named in the banner and a notification, asking for a restart.
- 12.9 with no safe place for the marker: the README's note stays.

If the stage runs late, cut in this order: Electron's applications, then Flatpak's Chromium-based ones, then 12.16. Each application ships followed in both directions or marked, never half.

The acceptance criteria will be in design.md, “Acceptance criteria for 0.6.0” (written in 12.4).

## Stage 13. Later

Estimated after 0.6.0.

| Milestone candidate | Estimate | Depends on |
|-----------------|----------------|------------|
| System-wide subscriptions (dropped from 0.6.0 by the owner, 2026-12-09: no request, and the cost below), from the 0.5.0 reviews (2026-12-07): a sandboxed system updater whose fetches go only through a tunnel unless the administrator allows direct ones; the parser apart from an unprivileged NM writer that touches only its own connections, never asks for secrets and has no network; a compromised writer and `netdev` members in the threat model; root checking at Connect a digest of the whole connection the writer made (NM's own keys included) and the writer restoring on NM's `Updated`; polkit `auth_admin`; the address and the device ID never in NM's data or a log; applications ignored on these connections and said so; moving a user's subscription to a system one; “Managed by” and Detach in the editors through polkit; non-administrators read-only; the module; cases with two users and attacks on the system bus; a CI job of their own; an independent security review | 6–7 milestones, about 15 days | 0.5.0 |
| age-encrypted subscriptions (the format on OpenSSL's primitives with the C2SP test vectors, or the `age` tool) | 2 milestones | a provider that serves them |
| The AmneziaWG kernel module as an opt-in backend | 2–3 milestones | 9.23's conditions: #222 and #227 fixed upstream, a measured gain |
| VLESS over TCP with TLS (10.4's no-go) | 1–2 milestones | a panel that offers it |
