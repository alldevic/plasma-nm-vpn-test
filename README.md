# plasma-nm-vpn

[Русская версия](README.ru.md)

NetworkManager VPN plugins and KDE Plasma editors for nine censorship-resistant protocols, with a kill switch, IPv6
through the tunnel, routing that sends Russian or only blocked sites, or applications you choose, around the VPN, and
provider subscriptions:

| Protocol | Package | Core |
|----------|---------|------|
| Hysteria2 (Salamander obfuscation, port hopping) | `plasma-nm-vpn-sb` | sing-box |
| TUIC v5 | `plasma-nm-vpn-sb` | sing-box |
| AnyTLS | `plasma-nm-vpn-sb` | sing-box |
| ShadowTLS v3 with Shadowsocks | `plasma-nm-vpn-sb` | sing-box |
| Trojan over TCP, WebSocket or gRPC, with TLS or Reality | `plasma-nm-vpn-sb` | sing-box |
| Shadowsocks (2022 and AEAD methods) | `plasma-nm-vpn-sb` | sing-box |
| VMess over TCP, WebSocket, gRPC or HTTPUpgrade, with TLS or without | `plasma-nm-vpn-sb` | sing-box |
| VLESS with Reality over XHTTP (with VLESS Encryption), TCP with Vision or gRPC; with TLS over XHTTP, WebSocket, gRPC or HTTPUpgrade | `plasma-nm-vpn-xray` | Xray |
| AmneziaWG 3.1 | `plasma-nm-vpn-amneziawg` | amneziawg-go and awg |

`plasma-nm-vpn` installs all three packages; `plasma-nm-vpn-common` holds what they share. Profiles are created and connected
from Plasma's network settings and applet, like any other VPN.

**Platform:** Debian forky (testing) with KDE Plasma 6, amd64. Debian sid works too. Other distributions and
architectures are not supported.

## Installation

Download `plasma-nm-vpn-archive-keyring_*_all.deb` from the
[latest release](https://github.com/alldevic/plasma-nm-vpn/releases/latest). It adds the project's signing key and
apt source. Then:

```
sudo apt install ./plasma-nm-vpn-archive-keyring_*_all.deb
sudo apt update
sudo apt install plasma-nm-vpn
```

To install only some protocols, install their packages instead of `plasma-nm-vpn`, for example
`sudo apt install plasma-nm-vpn-sb`.

Log out and back in (or reboot) after installing. Plasma's settings and its secret agent load the editors when they
start.

The apt repository lives in the release assets. For about two minutes after a new release, `apt update` may fail once
with “Hash Sum mismatch” (GitHub caches its redirects); run it again. If `apt update` keeps reporting a signature
error for this repository, remove the stale partial file and retry:

```
sudo rm /var/lib/apt/lists/partial/*plasma-nm-vpn*
```

### Updating

`sudo apt update && sudo apt upgrade` updates the packages, cores included. **Log out and back in after an update.**
System Settings and Plasma's secret agent (kded6) keep the editors they loaded. Until they restart, a VPN entry may be
missing from the settings and the password prompt may not appear. Connections that are up keep running through an
update.

**From 0.1.0 to 0.2.0**, log out and back in *before you edit a profile*: an editor of 0.1.0 that is still loaded does
not know the new settings and drops them when it saves. Profiles of 0.1.0 work unchanged. If you go back to 0.1.0, it
refuses the profiles that use something new (IPv6, the new protocols, an AmneziaWG keepalive range such as `25-35`)
with “The profile is from a newer version of plasma-nm-vpn”; the others keep working.

**From 0.2.0 to 0.3.0**, likewise log out and back in before you edit a profile. Profiles of 0.2.0 work unchanged and
send all traffic through the VPN until you choose a routing mode. Going back to 0.2.0 refuses the profiles that use
something of 0.3.0 (a routing mode or your lists, Trojan, Shadowsocks, VLESS over TCP, and every connection a
subscription made) with the same message; remove the subscriptions first (System Settings → VPN Subscriptions), as
0.2.0 does not know them.

**To 0.4.0** from 0.3.0 or 0.2.0, likewise log out and back in before you edit a profile or a subscription; until then
System Settings → VPN Subscriptions asks you to. **From 0.1.0**, disconnect every plasma-nm-vpn connection first: while
one is up, the upgrade stops with “Disconnect it, then upgrade again”. Profiles of 0.3.0 work unchanged, with one
change: AmneziaWG connections with a routing mode now also route by the names in the lists (see Routing). The VPN type
“VLESS XHTTP Reality” is now called “VLESS”.

Going back to 0.3.0 refuses, with the same message, VMess, VLESS over TLS, gRPC, WebSocket or HTTPUpgrade, AmneziaWG
profiles that carry domains of your lists, and every profile with applications in its lists; your lists file, once it
holds applications, too. The rest connects as before; AmneziaWG routes by addresses only again. **Do not edit
connections in 0.3.0's editors**: they drop the settings of 0.4.0 they do not know, and a name or an application you
sent one way would then follow the mode.

**To 0.5.0** from 0.4.x, likewise log out and back in before you edit a profile, your lists or a subscription.
**From 0.3.0 or older**, disconnect every plasma-nm-vpn connection first: while one is up, the upgrade stops with
“Disconnect it, then upgrade again”. Profiles of 0.4.x work unchanged.

Going back to 0.4.x refuses, with the same message, every profile that sends applications through the VPN; your lists
file, once a list through the VPN holds applications, too. **Disconnect such connections before you go back**: the
downgrade disconnects them itself if you do not, and their applications then follow the mode. A block left for those
applications goes with them; the kill switch's block stays, and Clear removes it as before. The automatic server
choice stops: “(auto)” stays a plain connection to its last server. Do not edit connections in 0.4.x's editors.

## Creating a profile

System Settings → Wi-Fi & Networking (or the network applet → Configure) → **+** → pick **Hysteria2**, **TUIC**,
**AnyTLS**, **ShadowTLS**, **Trojan**, **Shadowsocks**, **VMess**, **VLESS** or **AmneziaWG** under “VPN connections” → fill in its
tab, **VPN (hysteria2)**, **VPN (tuic)**, **VPN (anytls)**, **VPN (shadowtls)**, **VPN (trojan)**, **VPN (shadowsocks)**, **VPN (vmess)**, **VPN (vless)** or **VPN (amneziawg)** →
**Save**. Connect from the network applet.

**Certificates of VLESS over TLS.** Xray checks a server's certificate against its own list of public authorities
(Mozilla's), not the system's, and cannot skip the check. A server with a certificate of a public authority (Let's
Encrypt and the like) needs nothing. A server with a certificate of its own needs that certificate's SHA-256 in
**Certificate SHA-256** (a link's `pcs` fills it); a link that turns the check off (`allowInsecure=1`) is refused. VMess
runs on sing-box, which can skip the check (**Do not verify the server certificate**, as a provider may set it): then
anyone on the path can pose as the server.

**ShadowTLS** needs a server running sing-box: UDP (DNS included) goes over Shadowsocks' UDP over TCP, which other
Shadowsocks servers do not offer. With another server the connection does not pass its check and gives up.

The form checks every field as you type and explains what is wrong under the field's group; **Save** stays disabled
until the form is valid.

**Secrets** (password, UUID, keys) have the usual Plasma storage choices:

- “Store password for this user only (encrypted)”, the default when a keychain (KWallet) is available. Enter the secret
  in the editor and save. A secret typed only at the connect prompt is not kept: Plasma asks again next time.
- “Store password for all users (not encrypted)”: kept in the system's connection file, readable by root only.
- “Ask for this password every time”: the applet asks on each connect.
- “This password is not required”, for optional secrets (the Hysteria2 obfuscation password, the AmneziaWG preshared
  and header protection keys).

On Debian forky and sid (plasma-nm 6.7.4), the applet may ask for a password that is already stored, for example
right after you save a new profile. This is a plasma-nm bug, fixed upstream in 6.7.5
([#6](https://github.com/alldevic/plasma-nm-vpn/issues/6)). Log out and back in, or run
`systemctl --user restart plasma-kded6`; the stored password is not lost.

**DNS:** set the DNS servers of your VPN provider in **Protection**. If the field is empty and all traffic goes
through the VPN, 1.1.1.1 (Cloudflare) and 9.9.9.9 (Quad9) are used. A proxy profile needs at least one IPv4 DNS server.

### IPv6

- Hysteria2, TUIC, AnyTLS, ShadowTLS, Trojan, Shadowsocks and VLESS: check **Send IPv6 through the VPN** in **Protection**. The server must
  have IPv6 connectivity itself. From 0.3.0 the connection checks it: through the tunnel it asks a DNS server over
  IPv6 (your first IPv6 DNS server, otherwise Cloudflare's and then Quad9's) and remembers the answer for a day. If the
  server cannot reach IPv6, the connection goes on with IPv4 only and says so, instead of leaving IPv6 sites hanging.
  Unchecked, IPv6 is blocked while all traffic goes through the VPN, so it cannot go around the tunnel.
- AmneziaWG: IPv6 goes through the tunnel when the profile has an IPv6 **Address** and `::/0` (or IPv6 subnets) in
  **Allowed IPs**. `::/0` without an IPv6 address carries no IPv6, which is how AmneziaVPN configs usually come.
- Profiles imported in 0.1.0 lost their IPv6 entries on import. Import the link or file again to get them.

### Import and export

Every editor has an **Import and Export** group at the top (ShadowTLS: **Import** only):

- Paste into the field and press **Import**, or press **Open File…**:
  - links: `hysteria2://` or `hy2://`, `tuic://`, `anytls://`, `trojan://`, `ss://`, `vmess://` (v2rayN's), `vless://`;
  - an AmneziaWG `.conf`;
  - a `vpn://` key from AmneziaVPN (“Share” → connection) with an AmneziaWG or an Xray (XHTTP with Reality)
    protocol;
  - an xray or sing-box client configuration (JSON). This is the only way to import ShadowTLS, which has no link
    format.

  The form is filled in. Anything the form has no field for is listed: dropped, or carried into **Additional
  parameters** where the core supports it. Check the fields, set the DNS if you want, and save. A link or
  configuration for another protocol tells you which VPN type to add instead. From a configuration with several
  servers, the one it uses by default is imported and the others are listed.
- **Export…** gives the profile back as a link or a `.conf`, to copy or to save to a file. Secrets are left out unless
  you check **Include secrets**. A file with secrets is readable by you only. A link copied with its secrets may stay
  in the clipboard history. Fields the format cannot carry (the kill switch, for example) are listed.

Not supported, and import says so:

- Hysteria2 links with `obfs=gecko`, `pinSHA256` or `ech`, `hysteria2+realm://`; TUIC v4 links; AnyTLS with Reality; Trojan
  over another transport than TCP, WebSocket or gRPC, or without TLS; Shadowsocks with a plugin or a method
  other than the 2022 and AEAD ones;
  VMess with `alterId` other than 0, the `none` or `zero` cipher, TCP's HTTP header or another transport than TCP,
  WebSocket, gRPC or HTTPUpgrade; `vless://` links and Xray protocols with another transport, Reality over WebSocket
  or HTTPUpgrade, TLS over TCP, TLS without a certificate check (`allowInsecure`), or several pinned certificates;
  AmneziaWG files with more than one `[Peer]`. VLESS over TLS, gRPC, WebSocket and HTTPUpgrade, and VMess, import
  since 0.4.0.
- From AmneziaVPN: keys with full access to a server (share a connection instead), subscription keys of Amnezia's own
  service, backups.
- In configurations: sing-box VLESS over XHTTP (sing-box has none), a server picked automatically among
  several (`urltest`), a chain through another proxy or a fragmenting outbound (`dialerProxy`, `detour`). A
  configuration's routing rules are not imported (see Routing).

Use the field in our editors, not Plasma's **Import VPN connection…**. Plasma's import works with files only, and it
gives a `.conf` to WireGuard or OpenVPN. An AmneziaWG `.conf` fails there (“NetworkManager is missing support for
OpenVPN”) and never becomes an AmneziaWG profile. Plasma's **Export selected connection** is disabled for our
profiles; use **Export…** in the editor.

## Routing

**Routing** in each editor picks what goes through the VPN:

- **All traffic through the VPN**: as before; your provider sees only the connection to the VPN server.
- **All except Russian sites**: `.ru`, `.su` and `.рф` sites and Russian addresses go directly, everything else
  through the VPN. Your provider sees which Russian sites you open.
- **Only blocked sites**: sites blocked in Russia go through the VPN, everything else directly. Services that block
  Russian users themselves (OpenAI, Claude, Spotify, Netflix and others) are part of it while the list carries them;
  for a service the list lacks, add it to a list of your own.

The modes use [runetfreedom](https://github.com/runetfreedom)'s lists (GPL-3.0), downloaded every six hours through
the VPN itself, never directly, and checked before use; the group shows the list's date and size. Until a list is
there, or when it is older than 30 days, the connection goes entirely through the VPN and says so. A mode applies
only while the connection carries all traffic (not with “Use only for resources on this connection” on the IPv4
tab). AmneziaWG has no core that sees names, so a connection runs a small resolver of its own on the tunnel: the
system asks it, it asks the profile's DNS servers through the VPN, and the addresses of a name in your lists or in
the blocked list go the way that name goes, for as long as the answer is valid. Since 0.4.0 this applies to existing
AmneziaWG connections in both modes without any change: a blocked service at a Russian address now goes through the
VPN, and the domains of your lists count. Only what applications ask the system's DNS counts: a browser with its own
DNS over HTTPS reaches sites by their addresses only (Firefox turns its DoH off for such a network by itself). A
connection without DNS servers in its profile routes by addresses only.

**Your lists** (**Edit Lists…**) are named lists of domains (each with its subdomains) and addresses or subnets that
go either directly or through the VPN, in both modes and before the downloaded lists. They are kept in
`~/.config/plasma-nm-vpn/routing-lists.json`, readable by you only; a profile holds a copy of the lists it uses. After
you change a list, the editor offers to update the connections that use it. A connection available to all users
lets them read the entries it holds.

**Applications** can go directly too: in a list that goes directly, check them under **Applications** (type to
search, Space to choose). An application goes directly before any list or mode, in every mode, also with “All
traffic through the VPN”; its DNS queries still go through the VPN. This works only on a connection for you alone:
plasma-nm makes new connections for all users, so on the connection's **General** tab uncheck **All users may
connect** (connections of a subscription are yours already); a connection for all users ignores the applications and
says so. An application counts when Plasma starts it from its menu, a launcher or autostart (in its own unit,
`app-<id>@….service` or `app-<id>-<pid>.scope`), a Flatpak by its sandbox (from 0.6.0); a program started from a
terminal and a D-Bus-activated service (Telegram, every build) follow the mode. A browser in such a list sends every site past the VPN, and the window warns about it. An
application that is not installed any more stays in the list, marked so, until you uncheck it. This is a convenience,
not a security boundary: any program of yours can name its unit as a listed application's, so it sends only your
own traffic past the VPN, never another user's.

**Applications through the VPN** (from 0.5.0): in a list that goes **Through the VPN**, the applications you check go
only through the VPN while the connection routes by “All except Russian sites” or “Only blocked sites”, to every site,
a Russian or a direct one included, and their own DNS queries too; with “All traffic through the VPN” they change
nothing. Order: an application through the VPN wins over everything, then a direct application, then your lists'
entries, then the downloaded lists and the mode. One application cannot be in a direct and a through-the-VPN list. They
need a connection for you alone that carries all traffic: a connection for all users, or one with “Use only for
resources on this connection”, refuses to connect while it holds them, rather than let them go direct. While it
connects, after a failure with the kill switch on, and whenever the connection cannot tell your applications apart
(its details say so), your programs go through the VPN or nowhere; **your own Disconnect, or a failure without the
kill switch, lets them go directly**. Only applications Plasma started count, as above: a program from a terminal, a
D-Bus service follow the mode, and with such a list any other program of yours that Plasma did not start in an
application's own unit (a login over ssh, for example) goes through the VPN too. Browsers built on Chromium and
Electron applications move into a unit of another name; from 0.6.0 the list follows the move. Nothing is forced before the first Connect after you log in.
Some Russian banks and services refuse foreign addresses: keep them out of such a list.

**Flatpak applications** (from 0.6.0) are offered in the lists marked “(Flatpak)” and followed by their sandbox. A
Flatpak opens links in your own browser, which follows its own setting. One allowed to start programs outside its
sandbox (`flatpak-spawn --host`; Flathub shows the permission as “talk to org.freedesktop.Flatpak”) can leave it: with
such an application through the VPN, those programs go through the VPN too; in a direct list they follow the mode.
Sending a Flatpak through the VPN does not contain it.

To move your lists to another machine, use **Export…** and **Import…** in the same window. Import adds the file's
lists to yours: a list of the same name gets the file's entries, and one that goes the other way is added under a new
name, so no list changes its direction unnoticed; check **Replace your lists** to take the file's lists instead. Before
anything changes, the window shows what the file adds and removes and how much of the internet your direct lists then
send past the VPN. If that is more than the downloaded Russian list may send, it asks you to confirm. A file that is
not an export, too large, from a newer version, or that holds a public suffix such as `co.uk`, is refused with the
reason. Nothing is saved until you press **Save**.

Import does not take over a provider's routing rules from a configuration and says so; **Export…** lists the mode as
not carried.

The lists are third-party data, not part of the packages: they are downloaded at run time from runetfreedom's GitHub
releases ([geoip](https://github.com/runetfreedom/russia-blocked-geoip), whose blocked lists come from
antifilter.download and re:filter, and [geosite](https://github.com/runetfreedom/russia-blocked-geosite)), checked
against their published hashes and sane bounds, and kept in `/var/cache/plasma-nm-vpn`. A list that fails a check is
refused and the last good one stays.

**Which way did traffic go?** Open an IP-echo site inside Russia (for example [2ip.ru](https://2ip.ru) or
[yandex.ru/internet](https://yandex.ru/internet)) and one outside (for example [ifconfig.me](https://ifconfig.me)).
In “All except Russian sites” the Russian one shows your own address and the other the VPN server's; in “Only blocked
sites” both show your own address unless the site is in the blocked list or in one of your lists through the VPN.

## Subscriptions

**System Settings → VPN Subscriptions** takes a provider's subscription address (`https://` only) and makes
connections of its servers, for you alone: the first ten at the first add, then those you check. It fetches the
subscription again as the provider asks (daily without that), through a VPN of this computer whenever one is up,
directly only when none is. The provider's changes reach the connections; yours (name, DNS, mode, kill switch and the
rest) stay, and a weaker TLS check, a changed key or fewer routes are never taken silently. The module shows the
traffic left, the expiry, each skipped server with the reason, and **New connections**, the settings the connections
get. A subscription link pasted into an editor's import field leads there. Happ's own `happ://` links and encrypted
subscriptions are refused, since only Happ can read them; ask the provider for the `https://` address.

- **Choosing servers**: check the servers you want and press **Use the Checked Servers**; the filter finds them by name
  or protocol. Servers the provider adds later are marked new and are not made into connections by themselves. A
  server whose protocol is not supported, or whose package is not installed, is listed with the reason. A server
  whose certificate the provider set not to be checked is marked “Certificate not checked”.
- **Updates** run in your Plasma session, so only while you are logged in, and through a VPN of this computer whenever
  one is up. Each connection a subscription made shows “Managed by the subscription …” in its editor; **Detach** makes
  it an ordinary profile that updates no longer touch.
- **Device ID (HWID)**: some providers limit the devices of a subscription. **Send a device ID (HWID)** sends a random
  ID made for that subscription (never one derived from this computer); it is off by default.
- **Never taken from a subscription**: DNS servers, the kill switch and the local-network setting, IPv6, routes and
  routing rules, scripts and file paths. A weaker TLS check (`insecure`), a changed Reality key or pinned certificate
  and fewer routes are held back and shown under **Servers** until you check them with the provider.
- **Why the provider's routing is not used**: it comes in each client's own format, often for other countries, and
  would let the provider decide what bypasses the VPN. Choose the mode under **New connections** instead.
- **Latency**: **Measure Latency** times a short query through each server (a core started for it alone, with
  credentials of that query only), shown in the **Latency** column, which sorts by it; its tooltip says when and which
  way. While a connection of yours to a server other than AmneziaWG is up, in any mode, the measurement goes through
  it and can reach nothing else (from 0.5.0; 0.4.1 refused while a connection routed by a mode); Hysteria2 and TUIC
  servers only through a connection other than VLESS, as Xray carries no UDP for it. With none up it goes
  directly, and your provider sees which servers you test, which is why it runs only when you press the button. While
  only an AmneziaWG connection, or another user's, routes by a mode, nothing is measured, as the probes would go past
  it. AmneziaWG servers are not measured. The result is for you to choose with: nothing switches servers by itself
  unless you turn on the automatic choice.
- **The server in use and the offer** (from 0.5.0): the server whose connection is up says **In use**. When a
  subscription's connection fails (not when you disconnect it), a notification offers the next of the servers you
  chose, with the same mode, lists, kill switch and local-network setting, ranked by its last successful connection
  and then its latency: press **Connect** to use it; nothing connects by itself, the offer comes once in ten minutes
  per connection and expires with them. Under the failed connection's kill switch block the offer connects at once
  when the server has an address, or asks to **Clear and Connect** when it has a name, as a blocked computer cannot
  look one up; Clear also lets applications you send through the VPN go directly until the new connection is up.
- **The automatic choice** (from 0.5.0, off by default): **Choose the server automatically** makes one connection,
  “<subscription> (auto)”, from the best of the servers you checked, and from then on the updater rewrites its server
  to the best of those of the same protocol. Every three hours they are measured, only through a connection of yours
  to a server other than AmneziaWG, never directly; with none up, or under a kill switch block, the choice waits and
  the module says so. Ranked by a successful connection in the last week, then by latency; it switches only when the
  other server is clearly better (a quarter faster and 30 ms or more), or its own server failed, left the
  subscription or was unchecked. Its mode, lists, applications, kill switch, local-network and IPv6 settings and its
  name stay yours; the server, its keys and credentials are the updater's, and your edits of them are overwritten.
  It is never rewritten while it is connecting, connected or blocked, and your other connections are never changed.
  When “(auto)” itself fails, the offer names the next server and its **Connect** rewrites it first. Turning the
  choice off asks before it removes the connection; deleting the connection turns the choice off. AmneziaWG servers
  are ranked by their last successful connection only. “(auto)”'s editor says it is the subscription's automatic
  choice, without **Detach** (from 0.6.0; in 0.5.x it looked like the connection made from the same server, and its
  Detach detached that one): to keep one server, turn the choice off.
- The subscription's address works like a password. It is kept in `~/.local/state/plasma-nm-vpn/subscriptions.json`,
  readable by you only, and never written to a log or to the connections.

## How to

**Send one application around the VPN.** Open the connection, and on its **General** tab uncheck **All users may
connect** (a subscription's connections are yours already). In **Routing**, press **Edit Lists…**, add a list that goes
**Directly** (or pick one), find the application under **Applications** and check it with Space, then **Save** and let
the editor update the connections that use the list. Check the list under **Your lists** if it is new, save, and
reconnect. Start the application from Plasma's menu, after quitting it if it was running.

**A messenger through the VPN in “Only blocked sites”.** As for one application around the VPN, but in a list that
goes **Through the VPN**: check the messenger there, save, let the editor update the connections, check the list under
**Your lists**, save and reconnect, then start the messenger from Plasma's menu. Every connection it makes then goes
through the VPN, even where “Only blocked sites” would send it directly. The connection's details say each listed
application's status: “followed” with the number of its units, “not running”, or “cannot be followed”. **Telegram**
(Debian's, telegram.org's and Flathub's) cannot be followed: Plasma starts it through D-Bus, where its traffic cannot be
told apart, and the lists show it so. From 0.6.0, **Add Telegram's Networks to This List** under the applications puts
Telegram's published networks into the list instead (fetched with the routing lists from core.telegram.org, its date
shown); the button offers an update when they change. In 0.5.x, Signal and Opera are not followed either (they move
into a unit of another name); 0.6.0 follows them. A browser in the same list checks only the list, not the messenger:
`cat /proc/<pid>/cgroup` for the messenger's process must show a unit named after it (`app-…`), not `dbus.service`.

**My messenger has no internet.** Applications through the VPN go nowhere while the connection is not up: connect it.
After a failure with the kill switch on they stay blocked until you connect again or press **Clear** in the
connection's form. If the connection refuses to connect, its journal says why (Diagnostics): it is for all users or
used only for resources on it.

**An application that does not go through the VPN.** As for one that does not follow its setting (below): started
by Plasma, from its menu entry, after quitting it. A browser built on Chromium other than Chromium itself may move its
window into a unit of another name: `cat /proc/<pid>/cgroup` for its window's process shows it; tell us the name.

**A separate Firefox for the VPN.** Firefox's profiles let one copy go through the VPN while your usual one follows
the mode: create a menu entry (System Settings → Menu Editor, or a `.desktop` file in `~/.local/share/applications`)
named, for example, `firefox-vpn`, running `firefox -P vpn --no-remote`, and put that entry in a list through the VPN.

**No internet with AmneziaWG.** A connection with a routing mode, or with domains in your lists, answers the system's
DNS itself and asks the profile's **DNS servers** through the VPN. They must answer from the VPN server's side: a DNS
server on your home network or one the server cannot reach leaves every name unanswered. Set servers that work through
the VPN (the provider's, or 1.1.1.1 and 9.9.9.9), save and reconnect. If the connection's details say “Domain rules are
off for now”, its resolver failed and the connection goes entirely through the VPN with the profile's DNS; reconnect,
and see the journal (Diagnostics).

**An application that does not follow its setting.**

- The connection must be for you alone; otherwise its details say “Applications in your lists are ignored”.
- The application must be started by Plasma (menu, launcher, autostart). `cat /proc/<pid>/cgroup` ends in
  `app-<id>@….service`, `app-<id>-<number>.scope` or, for a Flatpak, `app-flatpak-<id>-<number>.scope` for one that
  is; a program started from a terminal and a D-Bus-activated service follow the mode. A new window of an application that was already running usually joins
  that instance, wherever it was started: quit it and start it from the menu.
- `<id>` is its menu entry's name without `.desktop`, which the list must hold: an entry the list shows as “(not
  installed)” no longer matches.

**Your lists on another computer.** **Edit Lists…** → **Export…** saves them to a file (readable by you only); on the
other computer, **Edit Lists…** → **Import…** shows what the file changes before anything is saved (see Routing).

**The VLESS entry.** “VLESS XHTTP Reality” in **+** is called “VLESS” since 0.4.0, as it now takes TLS and other
transports too. Existing profiles are unchanged; guides with the old name mean this entry.

## Kill switch

**Block traffic outside the VPN (kill switch)** in **Protection** keeps traffic from leaving past the tunnel when it
drops. While the VPN reconnects, after a network change or after sleep, nothing goes out directly. If the connection
cannot be restored, the block stays until you clear it.

- It applies only when all traffic goes through the VPN. With “Use only for resources on this connection” in the
  IPv4 tab, it is ignored (the journal says so). In AmneziaWG it is unavailable unless **Allowed IPs** contain
  `0.0.0.0/0`.
- **Allow the local network while blocked** (on by default) keeps your LAN (192.168.x.x, 10.x.x.x, IPv6 link-local
  and unique local addresses and so on) reachable during a block. DNS to LAN addresses is blocked anyway, so a blocked machine does not ask the router for
  names.
- Disconnecting yourself, or deleting the profile, always removes the block.
- It does not protect against other users of this computer: anyone allowed to change the network (an administrator,
  or a user that polkit lets edit connections) can change routes or connections and so send traffic around the
  tunnel.

### No internet after a VPN failure

If the VPN gave up with the kill switch on, or its service crashed, the block remains on purpose. Open the profile in
the settings: the **Kill switch block active** banner lists every blocked profile.

- **Clear** removes that profile's block after asking for the administrator password.
- **Clear All** removes every block except those of connections that are up or connecting.
- Connecting the profile again also works: once the new connection succeeds, it takes the block over.

From a terminal: `plasma-nm-vpn-guard --clear <uuid>` clears one profile (the UUID is in
`nmcli -g connection.uuid connection show <name>`); `plasma-nm-vpn-guard --clear` clears all blocks except those of
connections that are up or connecting. Both ask for the administrator password. Rebooting also clears all blocks.

If the server changed its IP address: under a block, the VPN can only reach the address it last used. Clear the block
first, then connect, so that the new address is looked up.

## Diagnostics

- The daemon: `journalctl -t plasma-nm-vpn-service-sb` (or `-service-xray`, `-service-awg`);
- the core of a connection: `journalctl -u plasma-nm-vpn-core-<uuid>.service`;
- AmneziaWG's resolver of a connection: `journalctl -u 'plasma-nm-vpn-resolver-<uuid>.*'`;
- NetworkManager: `journalctl -u NetworkManager`.

Secrets never appear in these logs.

Each core runs in its own sandbox as a user of its own (`pnv-` and 8 hex digits of the profile's UUID), so one
connection's core cannot read another's configuration or secrets.

## Network access

Every request the packages make, and its path:

- To the VPN server, directly. Over the tunnel, once a minute, a check that it works: a DNS query to the profile's
  first DNS server (to 1.1.1.1 if the profile sets no DNS and does not route all traffic).
- With **Send IPv6 through the VPN**: a DNS query over IPv6 through the tunnel when connecting, at most once a day per
  server (see IPv6).
- The routing lists: every six hours, and when a connection needs a list it does not have, the GitHub API and
  downloads of runetfreedom's releases (the blocked names for AmneziaWG among them), always through a VPN connection
  that is up, never directly.
- AmneziaWG with a routing mode or domains in your lists: the system's DNS queries, answered by the connection's own
  resolver, which asks the profile's DNS servers through the tunnel. It asks nothing by itself.
- **Measure Latency** in VPN Subscriptions, only when you press it: a connection to each server and a DNS query
  through it, through a VPN connection of yours when one is up, directly when none is; refused while only a connection
  you cannot measure through routes by a mode.
- **The automatic server choice** in VPN Subscriptions, only when you turn it on: every three hours the same
  measurement of the servers of its protocol, only through a VPN connection of yours, never directly; it waits while
  none is up.
- Subscriptions: the provider's address, through a VPN connection whenever one is up, directly only when none is;
  with the User-Agent you chose and, if you turned it on, the device ID. A redirect to another site gets neither.

No telemetry, no update checks.

## Removing

`sudo apt remove plasma-nm-vpn-sb` (or another core package) first disconnects that protocol's connections.
Removing `plasma-nm-vpn-common` also removes the kill switch firewall rules and any block left. The system user
`plasma-nm-vpn` (0.1.0's cores ran as it; AmneziaWG cores share its group) stays after `purge`. Profiles stay in NetworkManager until you delete them.
Removing it also stops the lists' timer and the subscriptions updater in every user's session; `purge` deletes the
downloaded rule lists. AmneziaWG's resolver, the applications' watcher and the latency probes live only as long as a
connection or a measurement does and keep nothing on disk. What stays in each user's home, to delete by hand if you wish:
`~/.config/plasma-nm-vpn/` (your routing lists) and `~/.local/state/plasma-nm-vpn/` (the subscriptions, with their
addresses). The connections a subscription made are ordinary profiles of that user and stay too.

## Not yet

Deferred to later versions (the [plan](docs/plan.md)'s stage 12), and why:

- **System-wide subscriptions**, for connections of all users: they need an updater running as root on untrusted
  provider data, a larger attack surface than a user's own, and on Debian members of `netdev` and `sudo` may read and
  edit such connections.
- **Encrypted (age) subscriptions**: Debian has no C library for age yet, and no provider is known to serve them.
- **The AmneziaWG kernel module**: its known bugs are still open upstream, it measured no faster than amneziawg-go,
  and once installed any user can load it (docs/design.md).
- **VLESS over TCP with TLS** (without Reality): no panel we tested offers it.
- **Applications through the VPN on a connection for all users**: it would decide for every user's programs; such a
  connection refuses the list.

## Licenses

The project is MIT (see [`LICENSE`](LICENSE)). The built editors link against plasma-nm's internal library, which is
GPL, so a built editor together with it forms a combined work under the GPL. The sources here remain MIT.

The packages ship these cores unchanged:

| Core | License | Sources |
|------|---------|---------|
| [sing-box](https://github.com/SagerNet/sing-box) 1.14.8 | GPL-3.0-or-later, with the additional term: “In addition, no derivative work may use the name or imply association with this application without prior consent” | `sing-box-*-source.tar.xz` (with the Go dependencies) in each release's assets |
| [Xray](https://github.com/XTLS/Xray-core) 26.11.9 | MPL-2.0 | [XTLS/Xray-core](https://github.com/XTLS/Xray-core/tree/v26.11.9) |
| [amneziawg-go](https://github.com/amnezia-vpn/amneziawg-go) 3.1.20261116 | MIT | [amnezia-vpn/amneziawg-go](https://github.com/amnezia-vpn/amneziawg-go) |
| awg from [amneziawg-tools](https://github.com/amnezia-vpn/amneziawg-tools) 3.1.20260812 | GPL-2.0 | `amneziawg-tools-*-source.tar.xz` in each release's assets |

This project is not associated with sing-box. That is why its package is named `plasma-nm-vpn-sb` and none of its
identifiers contains the name. Each package carries its core's license in `/usr/share/doc/<package>/`. The versions
above are those pinned in [`cores/`](cores/); the release notes list them for each release.

The plasma-nm headers in [`third_party/plasma-nm/`](third_party/plasma-nm/) are `LGPL-2.1-only OR LGPL-3.0-only OR
LicenseRef-KDE-Accepted-LGPL`, with their texts there.

## Security

See [`SECURITY.md`](SECURITY.md). The daemons run as root, so please report vulnerabilities privately.

## Development

The design and the plan are in [`docs/`](docs/).

Build dependencies on forky: `build-essential cmake pkgconf libnm-dev libglib2.0-dev libjson-glib-dev
libcurl4-openssl-dev libpsl-dev libyaml-dev` and, for the editors, the updater and the System Settings module,
`qt6-base-dev extra-cmake-modules libkf6coreaddons-dev libkf6widgetsaddons-dev libkf6i18n-dev
libkf6networkmanagerqt-dev libkf6notifications-dev libkf6kcmutils-dev plasma-nm`.

```
cmake -B build && cmake --build build && ctest --test-dir build
```

Installing into `/usr` needs `-DCMAKE_INSTALL_PREFIX=/usr -DKDE_INSTALL_USE_QT_SYS_PATHS=ON`, so that the editors land
in Qt's plugin directory.

The cores are pinned in [`cores/`](cores/); `scripts/fetch-cores` downloads or builds them and checks every hash
(it needs network access, Go, git, curl and unzip). Then the package build itself runs offline:

```
scripts/fetch-cores cores-staging
dpkg-buildpackage -b -us -uc
```

Translations: `scripts/extract-messages` updates `po/plasma-nm-vpn.pot` and merges it into `po/<lang>/plasma-nm-vpn.po`.
