# Applications forced through the VPN (11.9–11.13, design.md, "Decided for 0.5.0"): on a connection for one user in a
# split mode, a unit of a listed application, emulated as test_66_apps does, puts its cgroup into forced_<uuid>; its
# sockets get the forced mark and leave by the forced path alone (sing-box: a TUN of its own whose inbound's only
# route is the proxy), whatever the mode would send direct. The oracle is the uplink: nothing of the application's
# flows on it. A connection for all users, a never-default one and a core without the path refuse the profile.
import os
import subprocess

import pytest

from conftest import sh
from helpers import cursor, journal, lists_mirror, no_traces, ok, wait_for
from test_32_network import hy2
from test_50_xray import vless
from test_63_routing_awg import routed as awg_routed
from test_60_killswitch import SERVERS, connect, daemon_of, names  # noqa: F401
from test_61_routing import Uplink, routing_up
from test_66_apps import NEUTRAL, UNIT, USER, app_slice

pytestmark = [pytest.mark.apps, pytest.mark.test_build]


# A site the mode sends direct that the protocol's bench server reaches: the neutral one for sing-box in "only blocked
# sites"; a Russian one in "all except Russian sites" for xray, whose bench server reaches no neutral site.
RU = "http://5.255.255.77/"
CORES = {"hysteria2": ("blocked", NEUTRAL), "vless": ("except-ru", RU), "amneziawg": ("except-ru", RU)}
DIRECT_ANY = "you are 192.0.2.2"


def run_in(cgroup, url):
    """curl as the owner from a process moved into the cgroup first, as an application's would be: the forced path
    takes the owner's sockets alone (11.11)."""
    os.makedirs(cgroup, exist_ok=True)
    try:
        r = subprocess.run(["sh", "-c", f'echo $$ > "{cgroup}/cgroup.procs" && exec setpriv --reuid={USER} '
                                        f'--regid={USER} --clear-groups curl -g -s -m 5 {url}'],
                           capture_output=True, text=True)
        return r.stdout
    finally:
        os.rmdir(cgroup)


def forced(name, mode="blocked", owner=True, protocol="hysteria2", proxied_apps="pnv-probe", **data):
    fields = {"schema": "5", "routing": mode, "proxied-apps": proxied_apps, **data}
    if protocol == "amneziawg":
        uuid = awg_routed(name, mode, **{k.replace("-", "_"): v for k, v in fields.items() if k != "routing"})
    else:
        uuid = hy2(name, data=fields) if protocol == "hysteria2" else vless(name, **fields)
    if owner:
        subprocess.run(["nmcli", "connection", "modify", name, "connection.permissions", f"user:{USER}"], check=True)
    return uuid


def forced_tun(uuid):
    return f"pnv-{uuid[:8]}f"


@pytest.mark.parametrize("protocol", list(CORES))
def test_a_forced_application_goes_through_the_proxy(names, protocol):
    path = app_slice()
    mode, site = CORES[protocol]
    names.append("pnv-f-sb")
    uuid = forced("pnv-f-sb", mode=mode, protocol=protocol)
    with lists_mirror():
        since = routing_up("pnv-f-sb", uuid, mode)
    # sing-box by a TUN of its own; xray by the main TUN with a source of its own (11.10); AmneziaWG by its tunnel.
    path_ = {"hysteria2": forced_tun(uuid), "vless": f"pnv-{uuid[:8]} at 198.1",
             "amneziawg": f"pnv-{uuid[:8]} at its tunnel"}[protocol]
    assert f"[{uuid}] applications through the VPN: 1, by {path_}" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    # The site is direct by the mode; the forced application reaches it from the server's side.
    assert DIRECT_ANY in sh(f"curl -s -m 5 {site}", check=False)
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), site)
    far, lines = cap.stop()
    assert "direct site" in out and DIRECT_ANY not in out, out
    assert not far, lines
    # Forced by default (11.11): the owner's process in a unit the watcher has not classified goes the same way;
    # another user's, root's here, follows the mode.
    assert DIRECT_ANY not in run_in(f"/sys/fs/cgroup/system.slice/{UNIT}", site)
    assert DIRECT_ANY in sh(f"curl -s -m 5 {site}", check=False)
    sh("nmcli connection down pnv-f-sb")
    assert wait_for(lambda: not ok(f"ip link show {forced_tun(uuid)}") and "0x52" not in sh("ip rule; ip -6 rule"),
                    timeout=20)
    assert no_traces(uuid, server_ips=SERVERS) == []


@pytest.mark.parametrize("why", ["all users", "never-default"])
def test_refused_where_it_cannot_hold(names, why):
    names.append("pnv-f-no")
    uuid = forced("pnv-f-no", owner=why != "all users")
    if why == "never-default":
        sh("nmcli connection modify pnv-f-no ipv4.never-default yes")
    since = cursor()
    assert connect("pnv-f-no").returncode != 0
    assert "applications through the VPN refused" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    assert not ok(f"ip link show {forced_tun(uuid)}")


def test_nothing_to_force_in_the_full_tunnel(names):
    names.append("pnv-f-full")
    uuid = hy2("pnv-f-full", data={"schema": "5", "proxied-apps": "pnv-probe"})
    subprocess.run(["nmcli", "connection", "modify", "pnv-f-full", "connection.permissions", f"user:{USER}"], check=True)
    since = cursor()
    assert connect("pnv-f-full").returncode == 0
    assert "the list changes nothing" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    assert not ok(f"ip link show {forced_tun(uuid)}")


def test_nothing_left_after_the_daemon_dies(names):
    """Without the kill switch a kill -9 of the daemon leaves nothing of the forced path (--daemon-gone)."""
    app_slice()
    names.append("pnv-f-kill")
    uuid = forced("pnv-f-kill", **{"kill-switch": "no"})
    with lists_mirror():
        routing_up("pnv-f-kill", uuid, "blocked")
    assert ok(f"ip link show {forced_tun(uuid)}")
    sh(f"kill -9 {daemon_of(uuid)}")
    assert wait_for(lambda: not ok(f"ip link show {forced_tun(uuid)}"), timeout=30)
    assert wait_for(lambda: "0x52" not in sh("ip rule; ip -6 rule"), timeout=10)
    assert f"forced_{uuid.replace('-', '_')}" not in sh("nft list sets inet plasma_nm_vpn", check=False)


def test_the_drop_holds_where_the_marking_fails(names):
    """11.11: with the jump to the predicate gone, as a bug would, AmneziaWG's lists mark the forced application's
    flow direct; the tag and the drop on postrouting stop it, and nothing reaches the uplink."""
    path = app_slice()
    names.append("pnv-f-bs")
    uuid = forced("pnv-f-bs", mode="except-ru", protocol="amneziawg")
    with lists_mirror():
        routing_up("pnv-f-bs", uuid, "except-ru")
    jump = [line for line in sh(f"nft -a list chain inet plasma_nm_vpn rt-{uuid}").splitlines() if "jump fx-" in line]
    sh(f"nft delete rule inet plasma_nm_vpn rt-{uuid} handle {jump[0].split('handle ')[1].strip()}")
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), RU)
    far, lines = cap.stop()
    assert "direct site" not in out, out
    assert "5.255.255.77" not in far, lines
    assert "packets 0 " not in sh(f"nft list chain inet plasma_nm_vpn fxd-{uuid} | grep 'counter.*drop$' | tail -1")


def test_a_clobbering_mark_does_not_clear_the_tag(names):
    """11.8's review: another program setting the mark after ours (a route chain later in mangle) sends the flow
    direct; the flow's ct tag still drops it on postrouting."""
    path = app_slice()
    names.append("pnv-f-cl")
    uuid = forced("pnv-f-cl", mode="except-ru", protocol="amneziawg")
    with lists_mirror():
        routing_up("pnv-f-cl", uuid, "except-ru")
    slot_mark = sh(f"nft list chain inet plasma_nm_vpn nat-{uuid}").split("== ")[1].split()[0]
    sh("nft add table inet tst-clobber && nft add chain inet tst-clobber o "
       "'{ type route hook output priority mangle + 20; }' && "
       f"nft add rule inet tst-clobber o ip daddr 5.255.255.77 meta mark set {slot_mark}")
    try:
        cap = Uplink()
        out = run_in(os.path.join(path, UNIT), RU)
        far, lines = cap.stop()
        assert "direct site" not in out, out
        assert "5.255.255.77" not in far, lines
    finally:
        sh("nft delete table inet tst-clobber", check=False)


@pytest.mark.parametrize("protocol", list(CORES))
def test_names_and_ipv6_stay_off_the_uplink(names, protocol):
    """11.11: the forced application's own DNS query to the ISP's resolver, and its IPv6 in a session without it,
    reach nothing on the uplink, for each core."""
    path = app_slice()
    mode, _ = CORES[protocol]
    names.append("pnv-f-dns")
    uuid = forced("pnv-f-dns", mode=mode, protocol=protocol)
    with lists_mirror():
        routing_up("pnv-f-dns", uuid, mode)
    cgroup = os.path.join(path, UNIT)
    cap = Uplink()
    os.makedirs(cgroup, exist_ok=True)
    try:
        for command in ("dig +time=2 +tries=1 @192.0.2.1 ya.ru", "curl -6 -g -s -m 4 http://[2a02:6b8::77]/"):
            subprocess.run(["sh", "-c", f'echo $$ > "{cgroup}/cgroup.procs" && exec setpriv --reuid={USER} '
                                        f'--regid={USER} --clear-groups {command}'], capture_output=True, text=True)
    finally:
        os.rmdir(cgroup)
    far, lines = cap.stop()
    assert not [line for line in lines if "192.0.2.1.53" in line or "2a02:6b8::77" in line], lines


def test_an_alias_scope_is_forced_and_a_classified_one_is_not(names):
    """11.11: Chromium's browser process moves itself into app-org.chromium.Chromium-<pid>.scope, which the listed
    id "chromium" covers; a scope the watcher has classified as not listed follows the mode."""
    path = app_slice()
    names.append("pnv-f-al")
    uuid = forced("pnv-f-al", mode="except-ru", protocol="amneziawg", proxied_apps="chromium")
    with lists_mirror():
        routing_up("pnv-f-al", uuid, "except-ru")
    assert "you are 100.64.0.2" in run_in(os.path.join(path, "app-org.chromium.Chromium-4711.scope"), RU)
    other = os.path.join(path, "app-org.kde.konsole-4712.scope")
    os.makedirs(other)
    try:
        inode = str(os.stat(other).st_ino)
        assert wait_for(lambda: inode in sh(f"nft list set inet plasma_nm_vpn fcls5_{uuid.replace('-', '_')}"),
                        timeout=5) or "app.slice/app-org.kde.konsole-4712.scope" in sh(
            f"nft list set inet plasma_nm_vpn fcls5_{uuid.replace('-', '_')}")
        assert DIRECT_ANY in run_in(other, RU)
    finally:
        if os.path.isdir(other):
            os.rmdir(other)


def test_another_session_s_direct_marking_never_takes_it(names):
    """11.13: beside a forced sing-box session, an AmneziaWG session in "all except Russian sites" would mark a
    Russian site direct; every route chain jumps to fx-all first, so the forced application leaves by its own
    session's forced path, neither direct nor through the other tunnel."""
    path = app_slice()
    names += ["pnv-f-two-a", "pnv-f-two-b"]
    a = forced("pnv-f-two-a")
    b = awg_routed("pnv-f-two-b", "except-ru")
    subprocess.run(["nmcli", "connection", "modify", "pnv-f-two-b", "connection.permissions", f"user:{USER}"],
                   check=True)
    with lists_mirror():
        routing_up("pnv-f-two-a", a, "blocked")
        routing_up("pnv-f-two-b", b, "except-ru")
    assert DIRECT_ANY in sh(f"curl -s -m 5 {RU}", check=False)
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), RU)
    far, lines = cap.stop()
    assert "direct site" in out and DIRECT_ANY not in out and "100.64.0.2" not in out, out
    assert "5.255.255.77" not in far, lines


def test_awg_keeps_its_forced_path_through_the_first_list(names):
    """11.18: AmneziaWG connected with no list yet takes its lists' marking off when it connects, and again when the
    list comes and it reconnects; its forced path stays through both: the application still reaches a site the mode
    sends direct only through the tunnel."""
    from test_61_routing import STORE
    path = app_slice()
    names.append("pnv-f-first")
    sh(f"rm -rf {STORE}")
    uuid = forced("pnv-f-first", mode="except-ru", protocol="amneziawg")
    with lists_mirror():
        routing_up("pnv-f-first", uuid, "except-ru")
    assert f"fx-{uuid}" in sh("nft list chains inet plasma_nm_vpn")
    assert DIRECT_ANY in sh(f"curl -s -m 5 {RU}", check=False)
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), RU)
    far, lines = cap.stop()
    assert "direct site" in out and DIRECT_ANY not in out, out
    assert not far, lines
