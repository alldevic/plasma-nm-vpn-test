# Shared by the daemon cases: profiles, the journal, the units and resources of a profile.
import contextlib
import os
import subprocess
import time

from conftest import sh

SERVICE = "org.freedesktop.NetworkManager.pnv.hysteria2"
UNKNOWN = "org.freedesktop.NetworkManager.pnv.test-unknown"
PASSWORD = "s3cret-never-logged"
DAEMON = "/usr/lib/plasma-nm-vpn/plasma-nm-vpn-service-"
# The ICMPv6 a block and the guard let out: neighbour discovery (types 133-137) and MLD (to multicast, behind a
# hop-by-hop header). Captures exclude only these, so that any other ICMPv6, an IPv6 ping among it, shows (8.7).
ND_MLD = "((icmp6 and ip6[40] >= 133 and ip6[40] <= 137) or (ip6[6] == 0 and ip6 dst net ff00::/8))"


def data_dir():
    """The data of the installed release series (/usr/share/plasma-nm-vpn/<major>.<minor>)."""
    version = subprocess.run(["dpkg-query", "-W", "-f=${Version}", "plasma-nm-vpn-common"], capture_output=True,
                             text=True, check=True).stdout
    return "/usr/share/plasma-nm-vpn/" + ".".join(version.split(".")[:2])


def ok(cmd):
    return subprocess.run(cmd, shell=True, capture_output=True, timeout=60).returncode == 0


def cursor():
    return sh("journalctl -n 0 --show-cursor --no-pager").splitlines()[-1].removeprefix("-- cursor: ")


def journal(after, *args):
    """The journal since the cursor; --sync first, so that every message written before the call is in it."""
    sh("journalctl --sync", timeout=30)
    return sh(f"journalctl --after-cursor '{after}' --no-pager -o cat {' '.join(args)}", timeout=30)


def wait_for(predicate, timeout=20):
    for _ in range(timeout * 4):
        if predicate():
            return True
        time.sleep(0.25)
    return False


def profile(name, service=SERVICE, data="server=198.51.100.1, ports=443", flags=0, uuid=None, password=None):
    sh(f"nmcli connection delete {name}", check=False)
    extra = f" connection.uuid {uuid}" if uuid else ""
    extra += f" vpn.secrets 'password={password}'" if password else ""
    sh(f"nmcli connection add type vpn con-name {name} autoconnect no vpn-type {service} "
       f"vpn.data '{data}, password-flags={flags}'{extra}")
    return name


# systemd's range for DynamicUser= (61184–65519).
DYNAMIC_UIDS = range(61184, 65520)


def isolated(uuid, pid):
    """The core runs as its profile's own dynamic user, not as the 0.1.0 shared one (8.10)."""
    unit = f"plasma-nm-vpn-core-{uuid}.service"
    return (sh(f"systemctl show -p User --value {unit}").strip() == f"pnv-{uuid[:8]}"
            and sh(f"systemctl show -p DynamicUser --value {unit}").strip() == "yes"
            and int(sh(f"stat -c %u /proc/{pid}")) in DYNAMIC_UIDS)


def core_processes():
    """Cores still running as the shared user of 0.1.0 or as a dynamic user (the bench's own run as root)."""
    out = sh("ps -eo uid=,comm= || true")
    return [l for l in out.splitlines() if l.split()[1:] and l.split()[1] in ("sing-box", "xray", "amneziawg-go")
            and (int(l.split()[0]) in DYNAMIC_UIDS or l.split()[0] == sh("id -u plasma-nm-vpn").strip())]


def uuid_of(name):
    return sh(f"nmcli -g connection.uuid connection show {name}").strip()


def up(name, *args):
    """nmcli connection up in the background."""
    return subprocess.Popen(["nmcli", "connection", "up", name, *args], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)


def daemon_pid():
    return sh(f"pgrep -f '^{DAEMON}' || true").split()


def units(uuid):
    """The units of a profile systemd still knows, with their ActiveState."""
    out = sh(f"systemctl list-units --all --no-legend --plain 'plasma-nm-vpn-*-{uuid}.*'", check=False)
    return {line.split()[0]: line.split()[2] for line in out.splitlines() if line.strip()}


def scope_pids(uuid):
    cg = sh(f"systemctl show -p ControlGroup --value plasma-nm-vpn-daemon-{uuid}.scope", check=False).strip()
    if not cg:
        return []
    return sh(f"cat /sys/fs/cgroup{cg}/cgroup.procs", check=False).split()


def tun(uuid):
    return f"pnv-{uuid[:8]}"


def tun_exists(uuid):
    return ok(f"ip link show {tun(uuid)}")


def run_dir_exists(uuid):
    return ok(f"test -d /run/plasma-nm-vpn/{uuid}")


def core_pid(uuid):
    """The core's PID, from its unit (the bench runs a sing-box of its own)."""
    pid = sh(f"systemctl show -p MainPID --value plasma-nm-vpn-core-{uuid}.service", check=False).strip()
    return pid if pid not in ("", "0") else None


def gone(uuid):
    """Nothing of the profile's session is left: no unit (so no core process), TUN or run directory."""
    return not units(uuid) and not tun_exists(uuid) and not run_dir_exists(uuid)


# The newest schema each published release reads (8.5): its daemon refuses a newer one. A release adds itself here
# in its release commit.
RELEASE_SCHEMA = {"0.1.0": 1, "0.2.0": 2, "0.3.0": 3, "0.4.0": 4, "0.4.1": 4, "0.5.0": 5, "0.5.1": 5}


# Service types added in schema 2: their profiles never have less (8.13).
SCHEMA2_SERVICES = ("org.freedesktop.NetworkManager.pnv.tuic", "org.freedesktop.NetworkManager.pnv.anytls",
                    "org.freedesktop.NetworkManager.pnv.shadowtls")


def schema_needed(data, service=SERVICE):
    """The oldest schema that holds the data, as the editors write it (pnv_profile_schema_needed)."""
    if service in SCHEMA2_SERVICES or "ipv6" in data or any(":" in data.get(k, "") for k in ("dns", "address",
                                                                                             "allowed-ips")):
        return 2
    if "-" in data.get("keepalive", ""):
        return 2
    return 1


def keyfile(name, data, secrets=None, never_default=False, uuid=None, service=SERVICE, release=None):
    """A test .nmconnection (0600) in system-connections, loaded with nmcli; returns its UUID. release: the published
    release whose daemon must read the profile (the upgrade cases, 8.2)."""
    import uuid as uuidlib
    schema = schema_needed(data, service)
    if release:
        assert schema <= RELEASE_SCHEMA[release], f"{name}: schema {schema} is too new for {release}"
    if schema > 1:
        data = {"schema": str(schema), **data}
    sh(f"nmcli connection delete {name}", check=False)
    uuid = uuid or str(uuidlib.uuid4())
    lines = ["[connection]", f"id={name}", f"uuid={uuid}", "type=vpn", "autoconnect=false", "",
             "[vpn]", f"service-type={service}", "persistent=true"]
    lines += [f"{k}={v}" for k, v in data.items()]
    lines += [f"{k}-flags=0" for k in (secrets or {})]
    if secrets:
        lines += ["", "[vpn-secrets]"] + [f"{k}={v}" for k, v in secrets.items()]
    lines += ["", "[ipv4]", "method=auto"] + (["never-default=true"] if never_default else []) + [""]
    path = f"/etc/NetworkManager/system-connections/{name}.nmconnection"
    with open(path, "w") as f:
        f.write("\n".join(lines))
    os.chmod(path, 0o600)
    sh(f"nmcli connection load {path}")
    return uuid


def no_traces(uuid, server_ips=("198.51.100.1", "2001:db8:100::1"), timeout=20):
    """Nothing of the session is left (2.7). Waits for the daemon to exit first."""
    def clean():
        problems = []
        if [p for p in scope_pids(uuid) if p in daemon_pid()] or daemon_pid():
            problems.append("daemon process")
        if sh("ip -br link show | grep -c '^pnv-' || true").strip() != "0":
            problems.append("pnv-* interface")
        routes = sh("ip route; ip -6 route")
        if " dev pnv-" in routes:
            problems.append("route via pnv-*")
        if "oif pnv-" in sh("ip -6 rule"):
            problems.append("IPv6 rule for pnv-*")
        # AmneziaWG's direct marking (9.14): its rules lead to the session's table.
        if "fwmark 0x5" in sh("ip rule; ip -6 rule"):
            problems.append("direct rules")
        for ip in server_ips:
            if any(l.startswith(f"{ip} ") for l in routes.splitlines()):
                problems.append(f"host route to {ip}")
        table = sh("nft list table inet plasma_nm_vpn 2>/dev/null || true")
        if uuid in table or f"test-{uuid[:8]}" in table:
            problems.append("chains")
        if uuid.replace("-", "_") in table:
            problems.append("the core's own set")
        # The lists' units (9.11), the fetch service (9.18) and the probes (11.18) belong to no session.
        if [u for u in sh("systemctl list-units --all --no-legend --plain 'plasma-nm-vpn-*' || true").splitlines()
                if u.strip() and not u.startswith(("plasma-nm-vpn-lists", "plasma-nm-vpn-fetch", "plasma-nm-vpn-probe"))]:
            problems.append("units")
        if core_processes():
            problems.append("core processes")
        if run_dir_exists(uuid):
            problems.append("run directory")
        return problems
    wait_for(lambda: not clean(), timeout=timeout)
    return clean()


def ip4_dns(tun_name):
    """IP4.DNS of the tunnel device; NM may list the device a moment after the activation returns."""
    wait_for(lambda: ok(f"nmcli -g GENERAL.DEVICE device show {tun_name}"), timeout=10)
    return sh(f"nmcli -g IP4.DNS device show {tun_name}").strip()


def fetch(url, timeout=15):
    """The page at url through the tunnel; retried, since resolved applies a new link's DNS a moment later."""
    out = []

    def get():
        r = subprocess.run(["curl", "-s", "-m", "5", url], capture_output=True, text=True)
        out[:] = [r.stdout]
        return r.returncode == 0
    wait_for(get, timeout=timeout)
    return out[0] if out else ""


@contextlib.contextmanager
def daemon_timers(**values):
    """The test build's timers for the cases inside (core.c, timer()): liveness_timeout, liveness_interval and
    cycle_timeout in seconds, so that a case waits seconds for a give-up instead of minutes."""
    paths = {f"/run/pnv-test-{key.replace('_', '-')}": value for key, value in values.items()}
    for path, value in paths.items():
        with open(path, "w") as f:
            f.write(f"{value}\n")
    try:
        yield
    finally:
        for path in paths:
            if os.path.exists(path):
                os.remove(path)


def serve_lists(mode):
    """What the bench's lists mirror serves: good, good2, corrupt, truncated, ... (stand/lists-mirror)."""
    sh(f"echo {mode} > /run/pnv-stand/lists-mode")


@contextlib.contextmanager
def lists_mirror():
    """The bench's mirror as the lists' source, serving its good lists; the configuration file put back after."""
    conf = "/etc/plasma-nm-vpn/plasma-nm-vpn.conf"
    had = os.path.exists(conf)
    if had:
        sh(f"cp {conf} /tmp/pnv-lists-conf.bak")
    sh(f"mkdir -p /etc/plasma-nm-vpn && printf '[lists]\\napi=https://lists.stand.test\\n"
       f"download=https://lists.stand.test\\ntelegram=https://lists.stand.test/resources/cidr.txt\\n"
       f"ca-file=/run/pnv-stand/lists.crt\\n' >> {conf}")
    serve_lists("good")
    try:
        yield
    finally:
        serve_lists("good")
        sh(f"cp /tmp/pnv-lists-conf.bak {conf}" if had else f"rm -f {conf}")
