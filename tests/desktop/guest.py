"""guest.py COMMAND...: the desktop checks' steps that need root, on the guest, with the integration cases' helpers.
  prompt PROTOCOL NAME   a bench profile whose first secret is asked every time; prints {uuid, key, secret,
                         secrets: all of them as nmcli's vpn.secrets value}
  link PROTOCOL          a share link to the bench's server (trojan, shadowsocks, hysteria2)
  make PROTOCOL NAME     a bench profile without kill switch; prints its UUID
  lists on|off           the bench's mirror as the rule lists' source (as the routing cases have it), or not
  routed NAME MODE       wait for the session to route by MODE's list, then ask the bench's oracle; prints "ok"
  panel N                the bench panel's /sub/dyn with N Hysteria2 servers (S0...; the port-hopping range)
  offer-panel            the bench panel's /sub/dyn with a server that answers nothing ("dead") and one that works
  offer-names            a server through the port-hopping range ("first") and one on 443 ("good"), both by the bench's
                         name srv.stand.test, so that a block stops the name
  port-dead PORT|off     the bench stops answering on UDP PORT (before the hopping range's DNAT), or answers again
  internet NAME          prints "ok" once NAME is activated and the bench internet answers through it
  browser MODE           Chromium against the bench through a Hysteria2 session in MODE with the user's list
                         through the VPN holding ya.ru; prints where its flows went, as JSON
  listed NAME            a Hysteria2 profile in "blocked" using the user's list "Через VPN" (ya.ru); prints its UUID
  block NAME             a Hysteria2 session with the kill switch (and the local network allowed: ssh comes from
                         QEMU's private network) whose daemon is killed after success: its block stays
  unblock NAME           the block cleared, the profile gone
  delete NAME...         the profiles go
  apps NAME              a Hysteria2 session for pnv alone with Chromium (desktop id) going directly; captures of the
                         neutral site's flows on the uplink and in the tunnel start; prints its UUID
  apps-check NAME        where those flows went, the units of the user's Chromium and whether the session's set has
                         them, and where a shell's request (no application) goes, as JSON; then the session and
                         Chromium go
  degraded NAME          a session routing by a list that is not there: it runs as the full tunnel and says so
  forced NAME APP        a Hysteria2 session for pnv alone in "only blocked sites" sending APP (desktop id) through the
                         VPN; captures of the neutral site's flows on the uplink and on the forced TUN start; prints its
                         UUID
  forced-check NAME      where those flows went, and where a terminal's program (a scope of Konsole's) goes, as JSON;
                         then the session and Chromium go
  forced-probe           a program of a listed application's unit (Chromium's) asks the neutral site, as pnv, with a
                         capture of the uplink: prints {direct, uplink}
  relogin                every session of pnv's ends and sddm, restarted, logs it in again, so that its user manager and
                         app.slice are new (run detached: ssh goes with them); waits for Plasma
  browser-oracle DESKTOP forced|direct
                         a session for pnv alone listing the browser DESKTOP (its desktop id) through the VPN in “only
                         blocked sites”, or directly in the full tunnel; the browser opens the neutral site as from a
                         link (xdg-open); prints where its flows went (uplink, tunnel) and its processes' units, as JSON
  forced-block NAME      the same session with the kill switch, its daemon killed after success: the applications stay
                         blocked with it; prints its UUID
Run as root from tests/integration/cases (PYTHONPATH=.:..)."""
import base64
import configparser
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

from conftest import sh
from helpers import fetch, serve_lists, wait_for
from test_32_network import bench_secrets
from test_60_killswitch import make

PATH = "/etc/NetworkManager/system-connections/{}.nmconnection"


def prompt(protocol, name):
    uuid = make(protocol, name, kill_switch="no")
    path = PATH.format(name)
    keyfile = configparser.RawConfigParser(interpolation=None)
    keyfile.optionxform = str
    keyfile.read(path)
    secrets = dict(keyfile["vpn-secrets"].items())
    key, secret = next(iter(secrets.items()))
    keyfile.remove_option("vpn-secrets", key)
    keyfile["vpn"][f"{key}-flags"] = "2"
    with open(path, "w") as f:
        keyfile.write(f, space_around_delimiters=False)
    os.chmod(path, 0o600)
    sh(f"nmcli connection load {path}")
    print(json.dumps({"uuid": uuid, "key": key, "secret": secret,
                      "secrets": ", ".join(f"{k}={v}" for k, v in secrets.items())}))


def link(protocol):
    s = bench_secrets()
    return {
        "trojan": f"trojan://{s['TROJAN_PASSWORD']}@198.51.100.1:8449?security=tls&type=tcp&sni=srv.stand.test"
                  "&allowInsecure=1#Bench",
        "shadowsocks": "ss://" + base64.urlsafe_b64encode(f"chacha20-ietf-poly1305:{s['SS_AEAD_PASSWORD']}".encode())
                       .decode().rstrip("=") + "@198.51.100.1:8454#Bench",
        "hysteria2": f"hy2://{s['HY2_PASSWORD']}@198.51.100.1:443?obfs=salamander&obfs-password={s['HY2_OBFS']}"
                     "&sni=srv.stand.test&insecure=1#Bench",
    }[protocol]


POLICY = "/etc/chromium/policies/managed/pnv-doh.json"


def captured(interface, expr, seconds, payload=False):
    return subprocess.Popen(["timeout", str(seconds), "tcpdump", "-n", "-l", "-q", *(["-A"] if payload else []),
                             "-i", interface, expr],
                            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)


def chromium(profile, *args):
    return subprocess.run(["sudo", "-u", "pnv", "env", "HOME=/home/pnv", "timeout", "25", "chromium", "--headless=new",
                           "--disable-gpu", f"--user-data-dir={profile}", *args], capture_output=True, text=True)


NEUTRAL = "198.51.100.77"
CAPTURES = {"uplink": "/tmp/pnv-apps-uplink", "tunnel": "/tmp/pnv-apps-tunnel"}


def apps(name):
    from test_32_network import hy2
    uuid = hy2(name, data={"schema": "4", "direct-apps": "chromium"})
    sh(f"nmcli connection modify {name} connection.permissions user:pnv")
    sh(f"nmcli --wait 40 connection up {name}")
    for where, interface in (("uplink", "stand-cli"), ("tunnel", "pnv-" + uuid[:8])):
        with open(CAPTURES[where], "w") as out:
            subprocess.Popen(["timeout", "180", "tcpdump", "-n", "-l", "-q", "-i", interface, f"host {NEUTRAL}"],
                             stdout=out, stderr=subprocess.DEVNULL, start_new_session=True)
    time.sleep(1)
    print(uuid)


def apps_check(name):
    from test_61_routing import DIRECT
    uuid = sh(f"nmcli -g connection.uuid connection show {name}").strip()
    try:
        sh(f"pkill -f 'tcpdump -n -l -q -i .* host {NEUTRAL}'", check=False)
        time.sleep(0.5)
        flows = {where: sum(f"{NEUTRAL}.80" in line or f"{NEUTRAL}.443" in line for line in open(path))
                 for where, path in CAPTURES.items()}
        # Chromium moves its browser process into a scope of its own app id; its network service, which all its
        # connections go through, stays in the unit Plasma started.
        units = {}
        for pid in sh("pgrep -u pnv -x chromium", check=False).split():
            try:
                unit = open(f"/proc/{pid}/cgroup").read().strip().rsplit("/", 1)[1]
                network = "NetworkService" in open(f"/proc/{pid}/cmdline").read()
            except OSError:
                continue
            units[unit] = units.get(unit, False) or network
        listed = sh(f"nft list set inet plasma_nm_vpn apps_{uuid.replace('-', '_')}", check=False)
        shell = DIRECT in fetch(f"http://{NEUTRAL}/", timeout=5)
        print(json.dumps({"units": sorted(units), "network service": [u for u, n in units.items() if n],
                          "in the set": [u for u in units if f'app.slice/{u}"' in listed], **flows,
                          "shell direct": shell}))
    finally:
        sh("pkill -u pnv -x chromium", check=False)
        sh(f"nmcli -w 10 connection down {name}", check=False)
        sh(f"nmcli connection delete {name}", check=False)


def forced(name, app):
    from helpers import lists_mirror
    from test_61_routing import routing_up
    from test_66_forced import forced as forced_profile, forced_tun
    uuid = forced_profile(name, proxied_apps=app)
    with lists_mirror():
        routing_up(name, uuid, "blocked")
    for where, interface in (("uplink", "stand-cli"), ("tunnel", forced_tun(uuid))):
        with open(CAPTURES[where], "w") as out:
            subprocess.Popen(["timeout", "180", "tcpdump", "-n", "-l", "-q", "-i", interface, f"host {NEUTRAL}"],
                             stdout=out, stderr=subprocess.DEVNULL, start_new_session=True)
    time.sleep(1)
    print(uuid)


def forced_check(name):
    from test_61_routing import DIRECT
    try:
        sh(f"pkill -f 'tcpdump -n -l -q -i .* host {NEUTRAL}'", check=False)
        time.sleep(0.5)
        flows = {where: sum(f"{NEUTRAL}.80" in line or f"{NEUTRAL}.443" in line for line in open(path))
                 for where, path in CAPTURES.items()}
        # A program started in Konsole runs in Konsole's scope, which no list holds: once the watcher has seen it,
        # it follows the mode.
        terminal = subprocess.run(["sudo", "-u", "pnv", "env", "XDG_RUNTIME_DIR=/run/user/1000",
                                   "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus", "systemd-run", "--user",
                                   "--scope", "--quiet", f"--unit=app-org.kde.konsole-{os.getpid()}.scope", "sh", "-c",
                                   f"sleep 2; curl -s -m 5 http://{NEUTRAL}/"],
                                  capture_output=True, text=True, timeout=30).stdout
        print(json.dumps({**flows, "terminal direct": DIRECT in terminal}))
    finally:
        sh("pkill -u pnv -x chromium", check=False)
        sh(f"nmcli -w 10 connection down {name}", check=False)
        sh(f"nmcli connection delete {name}", check=False)


def forced_probe():
    from test_61_routing import DIRECT
    cap = captured("stand-cli", f"host {NEUTRAL}", 15)
    time.sleep(1)
    out = subprocess.run(["sudo", "-u", "pnv", "env", "XDG_RUNTIME_DIR=/run/user/1000",
                          "DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus", "systemd-run", "--user", "--scope",
                          "--quiet", f"--unit=app-chromium-{os.getpid()}.scope", "curl", "-s", "-m", "5",
                          f"http://{NEUTRAL}/"], capture_output=True, text=True, timeout=30).stdout
    cap.terminate()
    lines = cap.communicate()[0].splitlines()
    print(json.dumps({"direct": DIRECT in out, "answered": "direct site" in out,
                      "uplink": sum(f"{NEUTRAL}.80" in line for line in lines)}))


def relogin():
    sh("loginctl terminate-user pnv", check=False)
    wait_for(lambda: not os.path.exists("/run/user/1000/bus"), 60)
    # sddm logs pnv in again only when it starts.
    sh("systemctl restart sddm")
    wait_for(lambda: sh("pgrep -u pnv -x plasmashell", check=False).strip() != "", 120)
    time.sleep(10)


def browser_oracle(desktop, kind):
    from helpers import lists_mirror
    from test_61_routing import routing_up, up
    from test_66_forced import forced as forced_profile, forced_tun
    name, app = "pnv-d-oracle", desktop.removesuffix(".desktop")
    if kind == "forced":
        uuid = forced_profile(name, proxied_apps=app)
        with lists_mirror():
            routing_up(name, uuid, "blocked")
        tunnel = forced_tun(uuid)
    else:
        from test_32_network import hy2
        uuid = hy2(name, data={"schema": "4", "direct-apps": app})
        sh(f"nmcli connection modify {name} connection.permissions user:pnv")
        up(name, uuid)
        tunnel = "pnv-" + uuid[:8]
    caps = {where: captured(iface, f"host {NEUTRAL}", 40) for where, iface in (("uplink", "stand-cli"), ("tunnel", tunnel))}
    time.sleep(1)
    try:
        sockets = {}
        browse = subprocess.Popen(["bash", "/tmp/browse.sh", desktop])
        end = time.time() + 18
        while time.time() < end:
            for line in sh("ss -tanp --cgroup", check=False).splitlines():
                if f"{NEUTRAL}:80" in line and "cgroup:" in line:
                    cg = (line.split("cgroup:")[1].split() or ["?"])[0].rsplit("/", 1)[-1]
                    sockets[cg] = sockets.get(cg, 0) + 1
            time.sleep(0.3)
        browse.wait(timeout=60)
        units = {}
        for pid in sh("pgrep -u pnv", check=False).split():
            try:
                exe = os.readlink(f"/proc/{pid}/exe")
                unit = open(f"/proc/{pid}/cgroup").read().strip().rsplit("/", 1)[1]
            except OSError:
                continue
            if exe.startswith(("/opt/", "/usr/lib/x86_64-linux-gnu/opera")):
                units[unit] = units.get(unit, 0) + 1
    finally:
        for n in ("chrome", "yandex_browser", "brave", "vivaldi-bin", "opera", "msedge"):
            sh(f"pkill -x {n}", check=False)
        for c in caps.values():
            c.terminate()
        flows = {where: sum(f"{NEUTRAL}.80" in line for line in c.communicate()[0].splitlines())
                 for where, c in caps.items()}
        sh(f"nmcli -w 10 connection down {name}", check=False)
        sh(f"nmcli connection delete {name}", check=False)
    print(json.dumps({"app": app, "kind": kind, **flows, "units": units, "sockets to the site": sockets}))


def forced_block(name):
    from helpers import lists_mirror, units
    from test_60_killswitch import daemon_of
    from test_61_routing import routing_up
    from test_66_forced import forced as forced_profile
    uuid = forced_profile(name, proxied_apps="chromium", **{"kill-switch": "yes", "allow-lan": "yes"})
    with lists_mirror():
        routing_up(name, uuid, "blocked")
    sh(f"kill -9 {daemon_of(uuid)}")
    wait_for(lambda: not units(uuid), 30)
    print(uuid)


def degraded(name):
    from test_61_routing import STORE, routed
    sh(f"rm -rf {STORE}")
    routed(name, "except-ru")
    sh(f"nmcli --wait 40 connection up {name}")


def browser(mode):
    """Chromium through a Hysteria2 session in MODE whose user's list sends ya.ru through the VPN. ya.ru's address
    (5.255.255.77) is Russian and in no blocked list, so only its name, sniffed from Chromium's QUIC Initial (post-
    quantum, so it spans packets), takes it through the VPN in either mode. Then the browser's own DoH, to 1.1.1.1 by
    policy, for a name the bench DNS does not know. Last ECH: the bench's HTTPS record gives ech.stand.test (an
    address blocked by the list, reached only through the VPN) the outer name ech-public.ru, which is all a sniff
    sees: "except-ru" sends it directly, "blocked" by its address through the VPN."""
    import test_61_routing
    name = "pnv-b-" + mode
    uuid = test_61_routing.routed(name, mode, proxied_domains="ya.ru")
    try:
        test_61_routing.routing_up(name, uuid, mode)
        flows = "(udp port 443 or tcp port 443) and not host 198.51.100.1"
        out = {}
        for check in ("quic", "doh", "ech"):
            cli, inside = captured("stand-cli", flows, 40), captured("pnv-" + uuid[:8], flows, 40, check == "ech")
            time.sleep(1)
            profile = tempfile.mkdtemp(prefix="pnv-chromium-", dir="/tmp")
            shutil.chown(profile, "pnv", "pnv")
            if check == "quic":
                # Its IPv4 address: the session has no IPv6, whose flows are refused before any sniff.
                chromium(profile, "--enable-quic", "--origin-to-force-quic-on=ya.ru:443",
                         "--host-resolver-rules=MAP ya.ru 5.255.255.77", "--dump-dom", "https://ya.ru/")
            elif check == "ech":
                chromium(profile, "--dump-dom", "https://ech.stand.test/")
            else:
                os.makedirs(os.path.dirname(POLICY), exist_ok=True)
                with open(POLICY, "w") as f:
                    json.dump({"DnsOverHttpsMode": "secure", "DnsOverHttpsTemplates": "https://1.1.1.1/dns-query"}, f)
                try:
                    chromium(profile, "--dump-dom", "https://doh-check.stand.test/")
                finally:
                    os.remove(POLICY)
            for where, p in (("direct", cli), ("tunnel", inside)):
                p.terminate()
                lines = p.communicate()[0].splitlines()
                target = {"quic": "5.255.255.77.443: UDP", "doh": "1.1.1.1.443: tcp", "ech": "203.0.113.1.443: tcp"}[check]
                hits = [l for l in lines if target in l]
                if check == "ech" and where == "tunnel":
                    out["ech outer name"] = any("ech-public.ru" in l for l in lines)
                    out["ech inner name in clear"] = any("ech.stand.test" in l for l in lines)
                out[f"{check} {where}"] = len(hits)
                if check == "quic" and where == "tunnel":
                    out["quic first lengths"] = [int(l.rsplit(" ", 1)[1]) for l in hits[:3]]
        print(json.dumps(out))
    finally:
        sh(f"nmcli -w 10 connection down {name}", check=False)
        sh(f"nmcli connection delete {name}", check=False)


if sys.argv[1] == "prompt":
    prompt(sys.argv[2], sys.argv[3])
elif sys.argv[1] == "link":
    print(link(sys.argv[2]))
elif sys.argv[1] == "make":
    print(make(sys.argv[2], sys.argv[3], kill_switch="no"))
elif sys.argv[1] == "lists":
    conf = "/etc/plasma-nm-vpn/plasma-nm-vpn.conf"
    if sys.argv[2] == "on":
        sh(f"mkdir -p /etc/plasma-nm-vpn && printf '[lists]\\napi=https://lists.stand.test\\n"
           f"download=https://lists.stand.test\\nca-file=/run/pnv-stand/lists.crt\\n' > {conf}")
        serve_lists("good")
    else:
        sh(f"rm -f {conf}")
elif sys.argv[1] == "routed":
    from test_61_routing import DIRECT
    name, mode = sys.argv[2], sys.argv[3]
    uuid = sh(f"nmcli -g connection.uuid connection show {name}").strip()
    list_ = "ru" if mode == "except-ru" else "blocked"
    if not wait_for(lambda: f"[{uuid}] routing: {mode}, list {list_}" in sh("journalctl --sync; journalctl -b --no-pager -o cat GLIB_DOMAIN=plasma-nm-vpn"),
                    timeout=180):
        sys.exit("no routing by the list")
    wait_for(lambda: sh(f"nmcli -g GENERAL.STATE connection show {name}").strip() == "activated", timeout=30)
    # "blocked" with the user's list through the VPN holding ya.ru (as run writes it): ya.ru through the server,
    # other.stand.test (a Russian address, in no list) directly.
    ya, other = fetch("http://ya.ru/", timeout=5), fetch("http://other.stand.test/", timeout=5)
    if mode == "blocked" and not (DIRECT not in ya and DIRECT in other):
        sys.exit(f"not routed: ya.ru {ya!r}, other.stand.test {other!r}")
    if mode == "except-ru" and not DIRECT in ya:
        sys.exit(f"not routed: ya.ru {ya!r}")
    print("ok")
elif sys.argv[1] == "panel":
    from test_67_subscription_merge import link, serve
    serve([link(20000 + i, f"S{i}") for i in range(int(sys.argv[2]))])
elif sys.argv[1] == "offer-panel":
    from test_67_subscription_merge import link, serve
    serve([link(4999, "dead"), link(443, "good")])
elif sys.argv[1] == "offer-names":
    from test_67_subscription_merge import link, serve
    serve([link(20001, "first").replace("198.51.100.1", "srv.stand.test"),
           link(443, "good").replace("198.51.100.1", "srv.stand.test")])
elif sys.argv[1] == "port-dead":
    n = "ip netns exec stand nft"
    sh(f"{n} destroy table inet tst-port", check=False)
    if sys.argv[2] != "off":
        sh(f"{n} add table inet tst-port && {n} add chain inet tst-port pre '{{ type filter hook prerouting priority -200; }}' "
           f"&& {n} add rule inet tst-port pre udp dport {sys.argv[2]} drop")
elif sys.argv[1] == "internet":
    up = wait_for(lambda: sh(f"nmcli -g GENERAL.STATE connection show '{sys.argv[2]}'").strip() == "activated", 40)
    print("ok" if up and "pnv stand: internet" in fetch("http://stand.test/", timeout=5) else "no internet")
elif sys.argv[1] == "browser":
    browser(sys.argv[2])
elif sys.argv[1] == "listed":
    import test_61_routing
    print(test_61_routing.routed(sys.argv[2], "blocked", proxied_domains="ya.ru", routing_lists="Через VPN"))
elif sys.argv[1] == "block":
    from test_60_killswitch import connect, daemon_of, entry
    uuid = make("hysteria2", sys.argv[2], kill_switch="yes", allow_lan="yes")
    connect(sys.argv[2])
    sh(f"kill -9 {daemon_of(uuid)}")
    print(uuid if wait_for(lambda: entry(uuid), timeout=20) else "no block")
elif sys.argv[1] == "unblock":
    uuid = sh(f"nmcli -g connection.uuid connection show {sys.argv[2]}").strip()
    sh(f"plasma-nm-vpn-guard --clear {uuid}", check=False)
    sh(f"nmcli connection delete {sys.argv[2]}", check=False)
elif sys.argv[1] == "apps":
    apps(sys.argv[2])
elif sys.argv[1] == "apps-check":
    apps_check(sys.argv[2])
elif sys.argv[1] == "forced":
    forced(sys.argv[2], sys.argv[3])
elif sys.argv[1] == "forced-check":
    forced_check(sys.argv[2])
elif sys.argv[1] == "forced-probe":
    forced_probe()
elif sys.argv[1] == "relogin":
    relogin()
elif sys.argv[1] == "browser-oracle":
    browser_oracle(sys.argv[2], sys.argv[3])
elif sys.argv[1] == "forced-block":
    forced_block(sys.argv[2])
elif sys.argv[1] == "degraded":
    degraded(sys.argv[2])
elif sys.argv[1] == "delete":
    for name in sys.argv[2:]:
        sh(f"nmcli connection delete {name}", check=False)
