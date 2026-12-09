# UI checklist

The manual check of the plasma-nm editors (milestone 6.9). Run it in a desktop session of the test VM with the three core packages (or a matching build) installed. After installing a newer build, restart System Settings and kded6 (or the session): a running one keeps the widget library it loaded, and an editor that needs newer symbols then fails to load there (design.md, “Editors”).

Mark each item with the date and build it passed on. Items marked “automated” also run in CI. There the editors are driven offscreen through `tests/integration/tools/editor-form.cpp`, and the widgets through the QtTest suites in `tests/unit/widgets` and `tests/unit/editors`.

Passed on 2026-11-28 with the build at commit `a8786d6` (6.8) in the local VM (Debian forky, Plasma 6, plasma-nm 6.7.4).

## Adding a profile

- [x] System Settings → Wi-Fi & Networking → “+” lists “Hysteria2”, “VLESS” (“VLESS XHTTP Reality” until 0.3.0) and “AmneziaWG”, each with “(plasma-nm-vpn)” as its description; each opens a form on a tab “VPN (hysteria2|vless|amneziawg)”.
- [x] An empty form cannot be saved, and the problems under each block are sentences (“Server: required”, “Port: required”), never codes. Automated: every code has a rendered message (`test-blocks`), and invalid fields give readable messages (`test-*-editor`).
- [x] Keyboard: Tab moves through the fields in order, and the form scrolls to the focused field (a whole VLESS profile was entered this way).

## Secrets

- [x] The secret fields (Hysteria2 password and obfuscation password, VLESS UUID, AmneziaWG private, preshared and header protection keys) show bullets, with the eye to reveal. Automated: `test-*-editor`.
- [x] The default storage is “Store password for this user only (encrypted)” where a keychain exists (KWallet in the VM).
- [x] Stored for all users: connects from the applet without a prompt (all three protocols).
- [x] Stored for this user: entered in the editor and saved, the secret goes to KWallet and not to the system profile; the applet connects without a prompt (Hysteria2, VLESS). A secret typed at the connect prompt is not kept in the keychain: that is plasma-nm's behaviour (design.md).
- [x] Asked every time: connecting from the applet opens kded6's “VPN secrets (…) dialog” with our prompt. It asks only for what is neither stored nor not required: Hysteria2 password and obfuscation password, VLESS UUID, AmneziaWG private key alone.
- [x] Optional secrets offer “This password is not required”; left empty, they are saved as not required, and the connection starts without a prompt. Automated: `test_96_awg_editor.py`, `test_94_hysteria2_editor.py`.
- [x] VLESS “Encryption” is `none` for a new profile; an ML-KEM value is shown and saved as is. Automated: `test-vless-editor`, `test_95_vless_editor.py`.

## Kill switch

- [x] “The kill switch applies only when all traffic goes through the VPN” is shown next to the checkbox in all three editors. From 0.2.0 it adds “It blocks IPv4 and IPv6 alike.” Automated: `test-hysteria2-editor`.
- [x] AmneziaWG: without `0.0.0.0/0` in Allowed IPs the checkbox is disabled with “Allowed IPs do not include 0.0.0.0/0, so not all traffic goes through the VPN”. It follows the field as it is edited. Automated: `test-awg-editor`.
- [x] With a block left (the daemon killed after success), the form shows “Kill switch block active” with the profile name, the reason and the time. Without a block there is no banner.
- [x] “Clear” asks for administrator credentials (“Authentication is required to remove a kill switch block that cuts this computer off the network”). Cancelled, the block and the banner stay, with “The block was not cleared: authentication was refused or failed.” With the password, the chains and the `guard-status` entry are gone and so is the banner.
- [x] “Clear All” skips a profile that is connected or connecting, which stays listed as such. Automated: `test_93_banner.py`.

## IPv6 (0.2.0)

The 0.2.0 items are met by the automated tests each names (decided 2026-12-02, 8.21): nobody went through them on a desktop. What only a Plasma session shows, kded6's prompt and the keychain, stays open below; the shared code behind it is unchanged since it was checked by hand in 0.1.0.

- [x] Hysteria2 and VLESS: “Send IPv6 through the VPN” under “Protection”, off for a new profile and for a profile of 0.1.0, with the hint about servers without IPv6 egress below it. AmneziaWG has no such checkbox. Automated: `test-hysteria2-editor`, `test-awg-editor`.
- [x] Checked and saved, the profile connects from the applet and an IPv6-only site loads through the tunnel; unchecked, the profile is saved without `ipv6` (schema 1) and behaves as in 0.1.0. Automated: `test_94_hysteria2_editor.py`, `test_55_ipv6.py`.
- [x] DNS servers of both families are accepted; IPv6 servers alone are refused with “add at least one IPv4 server” for Hysteria2 and VLESS, accepted for AmneziaWG. Automated: `test-hysteria2-editor`, `test-profile`.
- [x] AmneziaWG: Address takes one IPv4 address and at most one IPv6 one; Allowed IPs takes both families, `::/1, 8000::/1` saved as `::/0`. With `::/0` but not `0.0.0.0/0` the kill switch checkbox is disabled with the reason naming `::/0`. Automated: `test-awg-editor`, `test_96_awg_editor.py`.
- [x] An AmneziaWG `.conf` with IPv6 entries is imported without warnings about them and connects with IPv6 through the tunnel; “Export…” writes them back. Automated: `test_97_import.py`, `test-export`.
- [x] The strings are translated (Russian). Automated: `test-editor-plugins` (every text of the six forms and prompts, and every problem message, under `ru_RU.UTF-8`).

## New protocols (0.2.0)

- [x] “+” lists “TUIC”, “AnyTLS” and “ShadowTLS”, each with “(plasma-nm-vpn)” as its description (Russian: “VPN-соединение … (plasma-nm-vpn)”); each opens its form. Automated: `test-editor-plugins` (the six modules loaded as plasma-nm loads them, their Russian descriptions, each form and prompt created).
- [x] TUIC: Server, Authentication (UUID, password), TLS with `h3` as the ALPN placeholder, “TUIC” (congestion control, UDP relay mode, heartbeat, 0-RTT with its warning shown only when checked), Protection with IPv6, Advanced. Automated: `test-sb-editors`, `test_98_sb_editors.py`.
- [x] AnyTLS: Server with 443 as the port placeholder, Authentication, TLS with the sing-box fingerprints (“Default” first), Protection with IPv6, Advanced. Automated: `test-sb-editors`.
- [x] ShadowTLS: Server, “ShadowTLS” (version, password, TLS with the cover site as the SNI placeholder and the fingerprints), “Shadowsocks” (method, password, the note that the server must be sing-box); a 32-byte key with a 16-byte method is refused in the form. No “Export…”. Automated: `test-sb-editors`.
- [x] A `vpn://` link from AmneziaVPN with an AmneziaWG container (8.18) pasted into the AmneziaWG form fills it, DNS included; in another form it names “AmneziaWG”. A link with several containers lists the ones not imported. Automated: `test-import`, `test-awg-editor`, `test_97_import.py`.
- [x] A `vpn://` link with an Xray XHTTP Reality container (8.19) fills the VLESS form, and the extra XHTTP settings show in “Additional XHTTP parameters”. A full-access link, a subscription key and a backup are refused with their own messages. Automated: `test-import`, `test_97_import.py`.
- [x] An xray or sing-box client config pasted into “Paste a link or a configuration here” (8.20) fills the editor of its default outbound: VLESS, Hysteria2, TUIC, AnyTLS, and ShadowTLS, whose group is “Import” with no “Export…”. The other servers are listed as not imported; a chain, a `urltest` and sing-box VLESS are refused with their messages. Automated: `test-import`, `test-sb-editors`, `test_97_import.py`.
- [x] TUIC and AnyTLS have “Import and Export” (8.17): a `tuic://` link from v2rayN or Throne and an `anytls://` link fill their forms, and “Export…” lists the kill switch, IPv6 and `extra` as not carried. A `tuic://` link pasted into the AnyTLS form names “TUIC”. Automated: `test-sb-editors`, `test-import-widget`, `test-import`, `test-export`.
- [ ] With “Ask for this password every time”, kded6's prompt asks for that type's secrets, and a secret stored “for this user only” goes to the keychain. Not checked in 0.2.0 (desktop only). The prompt's form is (`test-sb-editors`, `test-editor-plugins`), and a profile of each type made in its form connects (`test_98_sb_editors.py`, through NetworkManager as the applet does).
- [x] The strings are translated (Russian). Automated: `test-editor-plugins` (every text of the six forms and prompts, and every problem message, under `ru_RU.UTF-8`).

## Routing (0.3.0)

The 0.3.0 items are met by the automated tests each names; what only a Plasma session shows stays open for 9.22's desktop checks.

- [x] Every editor has “Routing” after “Protection”: the mode, named by outcome (“All traffic through the VPN”, “All except Russian sites”, “Only blocked sites”), with a line on what the provider sees; the state of the mode's list (date, size, source and license, or not downloaded yet, or too old); “Your lists” with “Edit Lists…”; the hints that the mode needs a connection carrying all traffic and that a connection for all users shows its list entries to them. AmneziaWG adds that it matches addresses only. Automated: `test-routing-block`, `test-editor-plugins`.
- [x] A profile made in its form with a mode and the user's lists saves them expanded (schema 3) and routes as its mode says; AmneziaWG saves the lists' subnets only. Automated: `test_64_routing_editors.py`.
- [x] Entries a profile holds that the user's lists do not explain (a subscription's, set by hand, another user's list) stay, and the group counts them; a list the user does not have stays checked and cannot be unchecked. Automated: `test-routing-block`.
- [x] The list dialog refuses a name with a comma or over 64 characters, a duplicate name, a single-label or public-suffix domain, `0.0.0.0/0` or `::/0`, with sentences, and never overwrites a file it cannot read. Saving a changed list offers to update the connections that use it; they keep their stored secrets. Automated: `test-routing-block`, `test_64_routing_editors.py`.
- [x] Import of a client configuration with routing rules says they are not imported; “Export…” lists the mode and the lists as not carried. Automated: `test-import`, `test-export`.
- [x] The strings are translated (Russian). Automated: `test-editor-plugins`.
- [x] Accessibility, on the desktop: the mode, the lists and “Edit Lists…” are reached with Tab in order, after “DNS servers”; the mode and the lists are labelled (“Mode:”, “Your lists:”) and the list widget named (“Your lists used by this connection”) as a screen reader reads them through AT-SPI; a list is checked with Space; the dialog's fields are labelled through their buddies. Automated: `tests/desktop/run a11y`, `routing` (9.22).
- [x] On the desktop: “Edit Lists…” opens the dialog over the editor; after a save the question about the connections that use a changed list names them, and “Yes” updates them. Automated: `tests/desktop/run lists` (9.22).

## Trojan (0.3.0)

- [x] “+” lists “Trojan” with “(plasma-nm-vpn)”; its form has Server (443 as the port placeholder), Authentication, Transport (TCP, WebSocket with path and host, gRPC with its service; only the chosen one's fields enabled), TLS with the fingerprints and the Reality key and short ID, Protection, Routing, Advanced, “Import and Export”. Automated: `test-editor-plugins`, `test_98_sb_editors.py`.
- [x] A `trojan://` link from Marzban, Remnawave, 3x-ui or Hiddify fills the form; one over another transport or without TLS is refused with its message; “Export…” writes the link back. Automated: `test-import`, `test-export`, `test-subscription`.
- [x] A profile of each transport, and with Reality, made in the form connects. Automated: `test_98_sb_editors.py`, `test_38_trojan.py`.

## VLESS over TLS and the other transports, VMess (0.4.0)

- [x] The VLESS form's “Security” has Reality (key, short ID, spider path) or TLS (ALPN, certificate SHA-256, the note that the certificate is always checked); “Transport” has XHTTP, TCP, WebSocket, gRPC and HTTPUpgrade, each with its fields only; Reality over WebSocket or HTTPUpgrade, and TLS over TCP, are refused at the transport. Automated: `test-vless-editor`, `test-editor-plugins`; on the desktop: `forms04` (10.24).
- [x] “+” lists “VMess”; its form has Server, Authentication (UUID, cipher), Transport (TCP, WebSocket, gRPC, HTTPUpgrade), TLS (none, with the note, or TLS with the shared block), Protection, Routing, Advanced, “Import and Export”. Automated: `test-sb-editors`, `test-editor-plugins`; on the desktop: `forms04` (10.24).
- [ ] A `vless://` link with `security=tls` and a `vmess://` link fill the forms; `allowInsecure` on a VLESS link is refused with its message. Automated: `test-import`, `test_52_vless_transports.py`.

## AmneziaWG's domain rules (0.4.0)

- [x] AmneziaWG's “Routing” says that domains count by the system's DNS and that a browser's own DoH goes by addresses; a list's domains are saved (schema 4), and the lists dialog's note says the same. Automated: `test-routing-block`; on the desktop: `forms04` (10.24).
- [ ] A profile made in its form with a direct domain routes that name directly. Automated: `test_64_routing_editors.py`, `test_65_resolver.py`.
- [ ] The banners of the domain rules (the resolver down, a set full, no queries) read as written and are translated. Automated: `test_65_resolver.py`; checked with `msgfmt --statistics` (all translated).

## Applications that go directly (0.4.0)

- [x] The lists dialog's “Applications” for a direct list: the installed applications with names and icons, type to search, Space to choose, each read with its state; a removed application stays as “(not installed)”; a browser is warned about; a list through the VPN refuses applications. Automated: `test-routing-block`; on the desktop: `apps` (10.24).
- [ ] The Routing group's hint on “All users may connect” and precedence; a connection for all users says in its banner that the applications are ignored. Automated: `test-routing-block`, `test_66_apps.py`.
- [ ] A profile made in its form with an application's list, for one user, sends the application directly. Automated: `test_64_routing_editors.py`, `test_66_apps.py`.

## Latency (0.4.0)

- [x] “VPN Subscriptions” has “Measure Latency” and its sentence (through a VPN of yours when one is up, directly otherwise, nothing switches by itself); the “Latency” column, before the state so that it shows without scrolling, shows milliseconds, “Measuring…”, “No answer” or “Not measured” for AmneziaWG, and sorts by milliseconds, the unknown last. Automated: `test_59_latency.py` (the updater's results); on the desktop: `latency` (10.24).

## Applications through the VPN (0.5.0)

- [x] The lists dialog's picker in a list through the VPN, by keyboard: Tab through the dialog in its order, Space checks an application, read with its state; a Flatpak application is offered as “(Flatpak, cannot be chosen)” with why in its tooltip, and cannot be checked; Save writes a version 3 file. Automated: `test-routing-block`, `test_64_routing_editors.py`; on the desktop: `pickers` (11.20).
- [x] An application launched from Plasma (Chromium, from the task manager, whose browser process moves into a scope of its own) in a list through the VPN on a connection for one user in “only blocked sites” reaches a site the mode sends directly only through the VPN, nothing of it on the uplink; a program started in Konsole's scope follows the mode. Automated: `test_66_forced.py`; on the desktop: `forced` (11.20).
- [x] After a forced connection's daemon dies under its kill switch, a notification and the kill switch's banner in Settings say that the applications sent through the VPN stay blocked until a connection or Clear. Automated: `test-banner`, `test_66_forced_life.py`; on the desktop: `forced_wait` (11.20).
- [x] Logout and login with a connection that sends an application through the VPN up: after every session of the user ends and the user logs in again, a listed application's unit in the new `app.slice` still goes only through the VPN. On the desktop: `forced_relogin` (11.23; 11.12 left the row to the desktop).
- [ ] Chromium-based browsers from their vendors (Google Chrome, Yandex Browser, …) and Electron applications, each forced, by an uplink capture: not checked (11.20's results).

## The offer and the automatic choice (0.5.0)

- [x] A server whose connection is up says “In use”; a subscription's connection that fails brings one “Connection failed” notification naming the next server, which nothing connects by itself, and whose Connect, pressed in Plasma's popup, connects it; under a block, by a name, Clear and Connect clears it and connects. Automated: `test_69_notifications.py` (the notification); on the desktop: `choice`, `offer` (11.21), `offer_clear` (12.3).
- [x] “Choose the server automatically”, off by default, makes “<subscription> (auto)”; its sentence says what it changes and that it measures only through a connection of yours; with none up it says the choice waits; turning it off asks before it removes the connection; the server held says “Automatic choice”; read by a screen reader with its sentence. Automated: `test_68_subscriptions_kcm.py`, `test_67_auto.py`; on the desktop: `choice` (11.21).
- [x] “(auto)” opened in its editor: the “Managed by” line names the subscription. Known and in the README: an editor cannot tell which connection it edits (plasma-nm gives it the VPN setting alone), so Detach there detaches the subscription's connection to the same server, not “(auto)” (11.17, 11.21).

## The lists' export and import (0.4.0)

- [x] “Your Routing Lists” has “Import…” and “Export…”; an exported file (mode 0600) reads back as the same lists, and importing it again changes nothing. Automated: `test-routing-block`; on the desktop: `export` (10.24).
- [x] Import shows what it changes (lists new, removed, going the other way; entries added and removed; the IPv4 share and the broadest prefixes the direct lists then send past the VPN, against the Russian list's bounds) and offers to replace; past the bounds, “Import” is enabled only with “Send these addresses past the VPN” checked. Nothing is saved before “Save”. Automated: `test-routing-block`; on the desktop: `export` (10.24).
- [ ] A file that is not an export, too large, too deep, from a newer version, with a duplicate or bad name or a public suffix is refused with its sentence under the form. Automated: `test-profile`, `test-routing-block`, fuzz target `user-lists`.
- [ ] The strings are translated (Russian). Checked with `msgfmt --statistics` (all translated).

## Shadowsocks (0.3.0)

- [x] “+” lists “Shadowsocks”; its form has Server, “Shadowsocks” (method from the package's list, password, UDP over TCP with its hint), Protection, Routing, Advanced, “Import and Export”; a 2022 key of the wrong length is refused in the form. Automated: `test-editor-plugins`, `test_98_sb_editors.py`.
- [x] An `ss://` link in SIP002 (base64 or plain userinfo) or the older all-base64 form fills the form; a link with a plugin is refused by name; “Export…” writes the link back. Automated: `test-import`, `test-export`.
- [x] A profile of each method family made in the form connects. Automated: `test_98_sb_editors.py`, `test_39_shadowsocks.py`.

## Import and export

- [x] A link pasted into “Import and Export” and imported fills the form. The paste field is emptied, and “Imported, with these changes:” lists what was dropped (VLESS with `pcs`). The profile then saves and connects from the applet.
- [x] An error keeps the pasted text, and a link for another protocol names the entry to use. Automated: `test-import-widget`, `test_97_import.py`.
- [x] Importing into a form with a server or a secret asks first; declining changes nothing. Automated: `test-hysteria2-editor`.
- [x] “Open File…” imports an AmneziaWG `.conf`, and the dropped wg-quick keys and addresses are listed. Automated: `test_97_import.py`.
- [x] “Export…”: “Include secrets” is off by default, with the note on the clipboard history; the fields the format cannot carry are listed. A file with secrets is created with mode 0600. Automated: `test-export-dialog`, `test_97_import.py`.

## Saving

- [x] A new profile and a re-saved one have `vpn.persistent=yes` (all three protocols). Automated: `test_94`–`test_96`.

## plasma-nm's own import and export

- [x] “+” → “Import VPN connection…” loads every VPN plugin for the file filter, ours included: no dialog, D-Bus call or log message from them.
- [x] `.ovpn` goes to plasma-nm's OpenVPN plugin. In the VM, without `network-manager-openvpn`, it ends with “NetworkManager is missing support for OpenVPN”, as it would without our packages.
- [x] A WireGuard `.conf` is imported as a WireGuard connection.
- [x] An AmneziaWG `.conf` does not make a profile of our type. WireGuard's import rejects its AmneziaWG keys, and the file then goes to the OpenVPN plugin (which also claims `.conf`), ending with the same OpenVPN message. The README says to import it in our AmneziaWG editor (7.1).
- [x] The connection list's “Export selected connection” is disabled for our profiles (no file name is suggested): no dialog, no crash. The README says to use “Export…” in the editor (7.1).

## Observations for 7.2

- In a 1280-pixel window, the editor page scrolls sideways. This is plasma-nm's own layout: every tab, the stock ones included, is centred between 600 and 800 pixels (`wrapWithPreferredWidth` in plasma-nm 6.7), and the System Settings panel is narrower. Resolved in 7.2 on our side: the editor asks plasma-nm for its content's width (up to 800 pixels), so the dialog shows the form without scrolling sideways.
- The banner's buttons share one row, and a bare UUID (a block of a deleted profile) or a long name made it wider than the tab, even in a maximized window. Resolved in 7.2: the name on a button is shortened in the middle; the list above keeps it whole.

## Subscriptions (0.3.0)

- [x] System Settings lists “VPN Subscriptions” under “Network”, found by “subscription” and “подписка”. Automated: `systemsettings --list` in the VM (9.20 Results).
- [x] An address added in the module becomes a subscription whose state shows its title, traffic, expiry, last update, announcement, links with their domain, and the provider's other address as not followed; its servers are listed, ten checked, the skipped one with its reason, “12 of 13 servers usable”. Checking servers and applying “New connections” changes the connections in `nmcli`; removing with the connections removes them. A `happ://` link is refused with its sentence. Automated: `test_68_subscriptions_kcm.py`.
- [x] An `https://` address pasted into an editor's import field imports nothing and offers “Open VPN Subscriptions”. Automated: `test_68_subscriptions_kcm.py`.
- [x] The strings are translated (Russian). Checked with `msgfmt --statistics` (all translated).
- [x] Accessibility, on the desktop: the subscription list, the address field, Add and Remove…, the groups and the server list are reached with Tab in order, with no stop of the scroll area between them; servers are checked with Space; the lists and fields have names or labels (“Subscriptions”, “Address of a subscription to add”, “Your lists for new connections”, “Filter the servers”, “Servers of the subscription”) and the controls of each group carry its title, as AT-SPI gives them to a screen reader. Automated: `tests/desktop/run a11y`, `subscription` (9.22).
- [x] On the desktop: “Open VPN Subscriptions” in an editor opens System Settings on the module with the address filled in; the Remove… question names the subscription and offers both choices. Automated: `tests/desktop/run open_module` (9.22).
- [x] On the desktop, as the user: an address added in the module makes ten connections at once and shows “12 of 12 servers usable”; two more checked make twelve, and the applet connects the last of them through the bench (more than the largest panel fixture's eight usable servers); removal with the connections takes them all. Automated: `tests/desktop/run subscription` (9.22).

## Desktop checks (0.3.0)

Scripted in the VM's Plasma session by `tests/desktop/run` (9.22; design.md, “Testing”), with the build of 0.3.0 and plasma-nm 6.7.4, on 2026-12-03. These close the 0.2.0 acceptance's “Not checked” items.

- [x] kded6's prompt for every type (Hysteria2, TUIC, AnyTLS, ShadowTLS, Trojan, Shadowsocks, VLESS, AmneziaWG): a secret asked every time is typed into “VPN secrets (…)” and the profile connects from the applet. `prompts`.
- [x] The keychain for every type: a secret the user saves “for this user only” is in KWallet (`{uuid};vpn` in “Network Management”), not in the profile, and the applet connects with no prompt. `keychain`.
- [x] “+” lists all eight types; a Trojan and a Shadowsocks profile are made in their forms from a pasted link and connect from the applet. `create`.
- [x] #6 with plasma-nm 6.7.4: right after a profile with a secret “for this user only” is saved, kded6 may ask for it once (both new profiles in the last runs, one of the two in earlier ones); after `systemctl --user restart plasma-kded6`, README's workaround, it connects with no prompt. Recorded as known, not as a failure. `create`.
- [x] The routing group end to end: a Trojan profile made in its form with “Only blocked sites” and the user's list through the VPN routes as the bench's oracle says once connected from the applet. `routing`.
- [x] The applet's entries: every profile the checks make is found in the applet by its name (its search field) and connected from its row.
- [x] A browser against the bench, in both modes (`browser`): Chromium 156's QUIC Initial (post-quantum, three 1250-byte packets) is sniffed, so ya.ru goes through the VPN by the user's list where its Russian address alone would send it directly; Chromium's own DoH (1.1.1.1, by policy) goes through the VPN; ECH (the bench's HTTPS record) is routed by its outer name, ech-public.ru: directly in “All except Russian sites”, by the blocked address through the VPN in “Only blocked sites”; the inner name never appears in the clear.
- [x] The block banner on the desktop: with a block left by a killed daemon, a form opened from System Settings shows “Kill switch block active” naming the blocked profile. plasma-nm's applet itself shows no banner of ours. `banner`.

## Desktop checks (0.4.0)

Scripted in the VM's Plasma session by `tests/desktop/run` (10.24), with the build of 10.24 and plasma-nm 6.7.4, on 2026-12-07: 60 of 60 items, #6 known as before; with 10.25's checks, 64 of 64. The modules are started with the Plasma session's environment, so the file dialogs are KDE's.

- [x] The checks of 0.3.0 above pass again with 0.4.0's build (`prompts`, `keychain`, `create`, `routing`, `lists`, `subscription`, `open_module`, `a11y`, `banner`, `browser`); #6 is recorded as known, as before.
- [x] The new forms: AmneziaWG's hint on domains by the system's DNS, VLESS's TLS fields (certificate SHA-256, ALPN) once “Security” is TLS, VMess's groups and fields. `forms04`.
- [x] The lists dialog's Tab order: the lists, Add, Remove, Name, Goes, Domains, Addresses and subnets, the applications' search and list, Import…, Export…, Save, Cancel, each named or labelled; Tab leaves the multi-line fields (before 10.24 it typed a tab there and kept the focus, as in the other multi-line fields of the forms). `apps`.
- [x] The applications: Dolphin found by the search and checked with Space, read back checked; Chromium brings the browser warning; Save writes a version 2 file with the desktop id. `apps`.
- [x] Export… through KDE's file dialog writes a 0600 file of the lists; Import… of it, once its list is removed, shows the preview (“… is new and goes directly”), and the preview's Import then Save bring the list back. `export`.
- [x] “Measure Latency” fills the “Latency” column with milliseconds, which show without scrolling (before 10.24 the column came after the state and lay past the table's edge); the sentence is shown. In the subscriptions module Tab reaches “Measure Latency” after “Use the Checked Servers”. `latency`, `a11y`.
- [x] A browser launched from Plasma (10.25): Chromium clicked in the task manager, on a connection for pnv alone whose applications hold Chromium, runs in a unit of its own (`app-chromium@….service`, its network service there; Chromium moves only its browser process into `app-org.chromium.Chromium-<pid>.scope`), which the session's set holds; the bench's neutral site typed into it loads directly by the uplink capture, nothing of it in the tunnel, while a shell's request goes through the tunnel. `apps_browser`.
- [x] The notifications in the session (10.25): a connection routing by a list that is not there and a subscription whose third fetch in a row fails (not the first two) reach plasmashell's notification server, read by a dbus-monitor (“VPN connections of plasma-nm-vpn”, the connection's name and the banner's sentence; “Subscription not updated”, “panel.stand.test: …”); AT-SPI finds the popup, and one screenshot shows it beside plasma-nm's own. `notifications`.
