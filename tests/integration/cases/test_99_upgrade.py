# The upgrade job (8.2): the guest starts with the published release (run.sh --old-debs), each case connects with
# its daemon and then upgrades to the build under test with the session up. The old daemon keeps running through
# the upgrade and must keep its session working with the new binaries and data files (design.md, "Packages",
# item "Removal and upgrades"). No test build: the real timers of both releases apply.
import glob
import os
import subprocess
import time

import pytest

from conftest import sh
from helpers import (core_pid, cursor, fetch, isolated, journal, lists_mirror, no_traces, ok, run_dir_exists,
                     serve_lists, tun_exists, units, wait_for)
from test_60_killswitch import (PROTOCOLS, SERVERS, connect, daemon_of, direct, entry, guard, kill_switch, make, names,  # noqa: F401
                                succeeded)
from test_32_network import hy2
from test_61_routing import DIRECT, STORE, Uplink, routed, routing_up
from test_62_routing_xray import routed as routed_xray
from test_70_blocks import N, dead_server, gave_up  # noqa: F401
from test_92_network import gateway_device, reconnected

pytestmark = pytest.mark.upgrade
session_up = pytest.mark.session_up

OLD_DEBS = "/root/old-debs"
NEW_DEBS = "/root/debs"
MARK = "pnv-cores-2"
DIRECT_MARK = "pnv-direct-1"


def dpkg_install(debs):
    files = [glob.glob(f"{debs}/plasma-nm-vpn-{p}_*.deb")[0] for p in ("common", "sb", "amneziawg", "xray")]
    # dpkg, not apt: the files themselves, never a package of the same version from a configured repository.
    return subprocess.run(["dpkg", "-i", *files], capture_output=True, text=True, timeout=300)


def install(debs):
    r = dpkg_install(debs)
    assert r.returncode == 0, r.stdout + r.stderr


def version():
    return sh("dpkg-query -W -f='${Version}' plasma-nm-vpn-common")


def version_of_old():
    """The published release's version, from its package file."""
    deb = glob.glob(f"{OLD_DEBS}/plasma-nm-vpn-common_*.deb")[0]
    return sh(f"dpkg-deb -f {deb} Version").strip()


def same_series():
    """The published release's data series (major.minor) is this one's: its series directory stays."""
    return version_of_old().split(".")[:2] == version().split(".")[:2]


def before_050():
    """A release before the previous series: upgrades from it only with its connections down (12.1)."""
    return version_of_old().startswith(("0.1.", "0.2.", "0.3.", "0.4."))


@pytest.fixture
def release(request):
    """The published release installed; returns the upgrade to the build under test. From a release before 0.5.0
    the upgrade is refused while one of its sessions is up (12.1), so the cases that upgrade under one run from 0.5.x
    only."""
    if before_050() and "session_up" in request.keywords:
        pytest.skip("releases before 0.5.0 upgrade only with their connections down (12.1)")
    install(OLD_DEBS)
    old = version()

    def upgrade():
        install(NEW_DEBS)
        assert version() != old
    yield upgrade


def connected_old(name, protocol="hysteria2", **fields):
    """A kill switch profile up with the published release's daemon; its UUID and the daemon's PID."""
    # The published release's daemon checks the profile: keyfile() refuses what its schema lacks.
    uuid = make(protocol, name, release=version(), **fields)
    since = cursor()
    assert connect(name).returncode == 0 and succeeded(since, uuid)
    return uuid, daemon_of(uuid)


# A service type each published release lacks: none since 0.4.0.
NEW_SERVICE = {}


def working():
    return "pnv stand: internet" in fetch("http://203.0.113.1/")


@session_up
@pytest.mark.parametrize("protocol", PROTOCOLS)
def test_old_session_survives_a_core_crash(names, release, protocol):
    names.append("pnv-u-crash")
    uuid, daemon = connected_old("pnv-u-crash", protocol)
    release()
    since = cursor()
    sh(f"kill -9 {core_pid(uuid)}")
    assert wait_for(lambda: f"[{uuid}] reconnected" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=60)
    assert daemon_of(uuid) == daemon and working()


def parents_up():
    for name in ("stand", "stand-wifi"):
        sh(f"nmcli --wait 30 connection up {name}", check=False)


@session_up
def test_old_session_survives_a_parent_change(names, release):
    if not ok("nmcli -g GENERAL.STATE connection show stand-wifi"):
        pytest.skip("no Wi-Fi on the bench (mac80211_hwsim)")
    parents_up()
    names.append("pnv-u-parent")
    uuid, daemon = connected_old("pnv-u-parent", server="198.51.100.1")
    release()
    try:
        since = cursor()
        sh("nmcli device disconnect stand-cli")
        assert reconnected(since, uuid, timeout=60) is not None
        assert gateway_device() == "wlan0" and daemon_of(uuid) == daemon and working()
    finally:
        parents_up()


@session_up
def test_old_session_gives_up_and_keeps_the_block(names, release, dead_server):
    """With the real timers: detection takes about three minutes, then the two-minute cycle."""
    names.append("pnv-u-dead")
    uuid, _ = connected_old("pnv-u-dead", server="198.51.100.1")
    release()
    since = cursor()
    dead_server()
    assert gave_up(since, uuid, timeout=480)
    assert wait_for(lambda: not units(uuid), timeout=30) and kill_switch(uuid) and entry(uuid) and not direct()


@session_up
def test_old_daemon_killed_after_the_upgrade(names, release):
    """The old guard unit's ExecStop runs the new plasma-nm-vpn-guard on the old session's run directory."""
    names.append("pnv-u-gone")
    uuid, daemon = connected_old("pnv-u-gone", server="198.51.100.1")
    release()
    since = cursor()
    sh(f"kill -9 {daemon}")
    assert wait_for(lambda: not units(uuid), timeout=30)
    assert "cleaning up after it" in journal(since)
    assert kill_switch(uuid) and not guard(uuid) and not tun_exists(uuid) and not run_dir_exists(uuid)
    assert entry(uuid) and not direct()


@session_up
def test_nm_restart_with_the_old_daemon(names, release):
    names.append("pnv-u-nm")
    uuid, _ = connected_old("pnv-u-nm", server="198.51.100.1")
    release()
    sh("systemctl restart NetworkManager")
    assert wait_for(lambda: not units(uuid), timeout=30)
    assert kill_switch(uuid) and entry(uuid) and not direct()
    wait_for(lambda: ok("nmcli -t general status"), timeout=30)
    since = cursor()
    assert connect("pnv-u-nm").returncode == 0 and succeeded(since, uuid)
    assert wait_for(lambda: not entry(uuid), timeout=10) and working()


def test_block_of_the_old_release_is_taken_over(names, release):
    names.append("pnv-u-block")
    uuid, daemon = connected_old("pnv-u-block", server="198.51.100.1")
    sh(f"kill -9 {daemon}")
    assert wait_for(lambda: not units(uuid), timeout=30) and kill_switch(uuid) and entry(uuid)
    release()
    since = cursor()
    assert connect("pnv-u-block").returncode == 0 and succeeded(since, uuid)
    assert wait_for(lambda: not entry(uuid), timeout=10) and working()
    assert MARK in sh(f"nft list chain inet plasma_nm_vpn ks-out-{uuid}")
    assert isolated(uuid, core_pid(uuid))


@session_up
def test_old_and_new_sessions_side_by_side(names, release):
    """Both with the kill switch; a core crash of the old one then. The old daemon restarts its core as the shared
    user plasma-nm-vpn, the new session's core is isolated (8.10): each release's chains let the other's core
    through, and the old xray starts through the new TUN helper."""
    names += ["pnv-u-old", "pnv-u-new"]
    old, daemon = connected_old("pnv-u-old", server="198.51.100.1")
    release()
    new = make("vless", "pnv-u-new")
    sh("nmcli connection modify pnv-u-new ipv4.never-default yes")
    since = cursor()
    assert connect("pnv-u-new").returncode == 0 and succeeded(since, new)
    since = cursor()
    sh(f"kill -9 {core_pid(old)}")
    assert wait_for(lambda: f"[{old}] reconnected" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=60)
    assert daemon_of(old) == daemon and working()
    assert sh("nmcli -g GENERAL.STATE connection show pnv-u-new").strip() == "activated"
    assert isolated(old, core_pid(old)) and isolated(new, core_pid(new))


@session_up
def test_new_core_reaches_an_ipv6_server_past_an_old_guard(names, release):
    """The old session's guard chain rejects IPv6 that does not leave through a pnv-* TUN; a core of this release
    reaching its server over IPv6 needs this release's exemption in it (8.1). Meaningful once cores run as
    different users (8.11): until then the old rule exempts both."""
    names += ["pnv-u-guard", "pnv-u-v6"]
    old, _ = connected_old("pnv-u-guard", server="198.51.100.1")
    release()
    new = make("hysteria2", "pnv-u-v6", server="srv6.stand.test")
    sh("nmcli connection modify pnv-u-v6 ipv4.never-default yes")
    since = cursor()
    assert connect("pnv-u-v6").returncode == 0 and succeeded(since, new)
    assert MARK in sh(f"nft list chain inet plasma_nm_vpn guard-out-{old}")


@session_up
def test_new_service_type_right_after_the_upgrade(names, release):
    """A service type the published release lacks (Trojan over 0.2.0, 9.16a): NM picks up its .name as the package
    installs it, and its profile connects at once, next to a session of the old daemon."""
    protocol = NEW_SERVICE.get(version_of_old())
    if not protocol:
        pytest.skip(f"no service type is new since {version_of_old()}")
    names += ["pnv-u-old6", "pnv-u-new6"]
    old, daemon = connected_old("pnv-u-old6", server="198.51.100.1")
    release()
    uuid = make(protocol, "pnv-u-new6")
    sh("nmcli connection modify pnv-u-new6 ipv4.never-default yes")
    since = cursor()
    assert connect("pnv-u-new6").returncode == 0 and succeeded(since, uuid)
    assert isolated(uuid, core_pid(uuid))
    assert daemon_of(old) == daemon and working()


@session_up
def test_nothing_of_the_old_release_after_reconnecting(names, release):
    names.append("pnv-u-again")
    uuid, _ = connected_old("pnv-u-again", server="198.51.100.1")
    release()
    sh("nmcli connection down pnv-u-again")
    assert no_traces(uuid, server_ips=SERVERS) == []
    since = cursor()
    assert connect("pnv-u-again").returncode == 0 and succeeded(since, uuid)
    started = journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    assert f"{version()} on " in started, started
    assert isolated(uuid, core_pid(uuid))
    assert sh(f"ip -d link show pnv-{uuid[:8]}").count(" user ") == 0, "the TUN of the old scheme has an owner"
    time.sleep(1)
    assert working()


def own_dns(uuid):
    """A query of the session's core straight to the ISP's resolver."""
    cg = f"/sys/fs/cgroup/system.slice/plasma-nm-vpn-core-{uuid}.service/cgroup.procs"
    return sh(f"sh -c 'echo $$ > {cg}; exec dig +short +time=2 +tries=1 @192.0.2.1 ya.ru' 2>&1 || true")


@session_up
@pytest.mark.routing
@pytest.mark.parametrize("core", ["sing-box", "xray"])
def test_old_session_beside_a_routing_session(names, release, core):
    """9.12, 9.13: the old release's chains let every core through, so the split of a routing session is its own
    rules and set. The old core's restart, the old session's give-up and its daemon's kill -9 leave them alone."""
    names += ["pnv-u-awg", "pnv-u-route"]
    old, daemon = connected_old("pnv-u-awg", "amneziawg")
    release()
    with lists_mirror():
        new = (routed if core == "sing-box" else routed_xray)("pnv-u-route", "except-ru")
        routing_up("pnv-u-route", new, "except-ru")
    tun = f"pnv-{new[:8]}"

    def direct_through_new():
        return DIRECT in sh(f"curl -s -m 5 --interface {tun} http://5.255.255.77/", check=False)
    assert wait_for(direct_through_new, timeout=20)
    rules = sh(f"nft -s list chain inet plasma_nm_vpn guard-out-{new}")
    since = cursor()
    sh(f"kill -9 {core_pid(old)}")
    assert wait_for(lambda: f"[{old}] reconnected" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=60)
    assert daemon_of(old) == daemon
    out = own_dns(new)
    assert "5.255.255.99" not in out and "198.51.100" not in out, out
    # Only the old session's AmneziaWG port stops answering: it gives up with the real timers and keeps its block.
    since = cursor()
    sh(f"{N} add table inet tst-dead && {N} add chain inet tst-dead input '{{ type filter hook input priority -10; }}' "
       f"&& {N} add rule inet tst-dead input udp dport 51820 drop")
    try:
        assert gave_up(since, old, timeout=480)
        assert wait_for(lambda: not units(old), timeout=30) and kill_switch(old) and entry(old)
        assert sh(f"nft -s list chain inet plasma_nm_vpn guard-out-{new}") == rules
        assert direct_through_new() and "5.255.255.99" not in own_dns(new)
        since = cursor()
        sh(f"kill -9 {daemon}", check=False)
        time.sleep(2)
        assert sh(f"nft -s list chain inet plasma_nm_vpn guard-out-{new}") == rules
        assert ok(f"nft list set inet plasma_nm_vpn cores_{new.replace('-', '_')}")
        assert direct_through_new() and "5.255.255.99" not in own_dns(new)
    finally:
        sh(f"{N} destroy table inet tst-dead", check=False)
    sh("nmcli connection down pnv-u-route")
    assert no_traces(new, server_ips=SERVERS) == []


@session_up
@pytest.mark.routing
def test_old_session_beside_an_awg_routing_session(names, release):
    """9.14: AmneziaWG's direct traffic passes the old release's chains only by the shared exemption, which the new
    daemon adds to them and adds again after the old daemon replaces them (its core's restart); the old session's
    give-up and its daemon's kill -9 leave the new marking alone."""
    from test_63_routing_awg import RU_SITE, marking, routed as routed_awg, rules
    names += ["pnv-u-old7", "pnv-u-awgr"]
    old, daemon = connected_old("pnv-u-old7", server="198.51.100.1")
    release()
    with lists_mirror():
        new = routed_awg("pnv-u-awgr", "except-ru")
        routing_up("pnv-u-awgr", new, "except-ru")

    def exempted(chains=("guard-out", "ks-out")):
        return all(DIRECT_MARK in sh(f"nft list chain inet plasma_nm_vpn {c}-{old}", check=False) for c in chains)
    assert exempted() and DIRECT in fetch(RU_SITE)
    found, slot = marking(new)
    since = cursor()
    sh(f"kill -9 {core_pid(old)}")
    assert wait_for(lambda: f"[{old}] reconnected" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=60)
    assert wait_for(exempted, timeout=30) and DIRECT in fetch(RU_SITE)
    # Only the old session's Hysteria2 port stops answering: it gives up with the real timers and keeps its block.
    since = cursor()
    sh(f"{N} add table inet tst-dead && {N} add chain inet tst-dead input '{{ type filter hook input priority -10; }}' "
       f"&& {N} add rule inet tst-dead input udp dport 443 drop")
    try:
        assert gave_up(since, old, timeout=480)
        assert wait_for(lambda: not units(old), timeout=30) and kill_switch(old) and entry(old)
        # The give-up took the old guard away; its block stays, exempted.
        assert wait_for(lambda: exempted(("ks-out",)), timeout=30) and DIRECT in fetch(RU_SITE)
        sh(f"kill -9 {daemon}", check=False)
        time.sleep(2)
        assert marking(new) == (found, slot) and len(rules()) == 2
        assert DIRECT in fetch(RU_SITE)
    finally:
        sh(f"{N} destroy table inet tst-dead", check=False)
    sh("nmcli connection down pnv-u-awgr")
    assert no_traces(new, server_ips=SERVERS) == []


def test_upgrade_from_an_older_series_waits_for_its_sessions(names):
    """12.1: upgrades with connections up are supported from 0.5.x only, so every package's preinst refuses while a
    daemon of an older release runs; with its connections down the upgrade goes through."""
    if not before_050():
        pytest.skip("from a release before 0.5.0 only")
    install(OLD_DEBS)
    old = version()
    names.append("pnv-u-old")
    uuid, daemon = connected_old("pnv-u-old", server="198.51.100.1")
    r = dpkg_install(NEW_DEBS)
    assert r.returncode and "Disconnect it, then upgrade again." in r.stderr, r.stderr
    assert version() == old and daemon_of(uuid) == daemon and working()
    sh("nmcli connection down pnv-u-old")
    assert wait_for(lambda: not ok("pgrep -f '^/usr/lib/plasma-nm-vpn/plasma-nm-vpn-service-'"), timeout=30)
    install(NEW_DEBS)
    assert version() != old
    since = cursor()
    assert connect("pnv-u-old").returncode == 0 and succeeded(since, uuid)
    assert isolated(uuid, core_pid(uuid)) and working()


@session_up
def test_old_routing_session_after_the_upgrade(names, release):
    """10.1: an upgrade to another series takes the published release's series directory (nothing is frozen,
    compat/README.md). Its sing-box session takes a newer list as sing-box reloads it, checked by this release's
    fetcher; after a core crash it goes entirely through the tunnel, without its lists.conf: never more traffic
    direct. A release of the same series keeps the directory, so the session routes by the newer list again."""
    names.append("pnv-u-route3")
    try:
        with lists_mirror():
            uuid = hy2("pnv-u-route3", data={"schema": "3", "routing": "blocked"}, release=version())
            routing_up("pnv-u-route3", uuid, "blocked")
            daemon = daemon_of(uuid)
            release()
            assert DIRECT in fetch("http://other.stand.test/", timeout=5)
            serve_lists("good2")
            assert "blocked: installed" in sh("/usr/lib/plasma-nm-vpn/plasma-nm-vpn-lists update blocked", timeout=600)
            assert wait_for(lambda: "you are 192.0.2.2" not in fetch("http://other.stand.test/", timeout=5), timeout=20)
            assert daemon_of(uuid) == daemon
            since = cursor()
            sh(f"kill -9 {core_pid(uuid)}")
            assert wait_for(lambda: f"[{uuid}] reconnected" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=60)
            if same_series():
                assert "routing: blocked, list blocked" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
                assert "you are 192.0.2.2" not in fetch("http://other.stand.test/", timeout=5)
                return
            assert "all traffic through the tunnel for now" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
            cap = Uplink()
            for site in ("other.stand.test", "ya.ru"):
                assert "you are 192.0.2.2" not in fetch(f"http://{site}/", timeout=5), site
            far, lines = cap.stop()
            assert not far, lines
    finally:
        # good2 stays the newest publication: the next cases get the good lists again.
        sh(f"rm -rf {STORE}")


@session_up
def test_old_session_beside_an_application_path(names, release):
    """10.20: an application of a new session goes directly past the published release's chains, by the shared
    exemption, as AmneziaWG's direct traffic does (9.14); the old session's daemon's kill -9 leaves it alone."""
    from test_66_apps import NEUTRAL, UNIT, app_slice, owned, run_in
    path = app_slice()
    names += ["pnv-u-old8", "pnv-u-apps"]
    old, daemon = connected_old("pnv-u-old8", server="198.51.100.1")
    release()
    new = owned("pnv-u-apps", "hysteria2", server="srv.stand.test")
    since = cursor()
    assert connect("pnv-u-apps").returncode == 0 and succeeded(since, new)
    assert DIRECT_MARK in sh(f"nft list chain inet plasma_nm_vpn guard-out-{old}")
    assert DIRECT in run_in(os.path.join(path, UNIT), NEUTRAL)
    sh(f"kill -9 {daemon}", check=False)
    assert wait_for(lambda: not units(old), timeout=30)
    assert DIRECT in run_in(os.path.join(path, UNIT), NEUTRAL)
    sh("nmcli connection down pnv-u-apps")
    sh(f"plasma-nm-vpn-guard --clear {old}")
    assert no_traces(new, server_ips=SERVERS) == []


def series():
    return sorted(d for d in os.listdir("/usr/share/plasma-nm-vpn") if d[0].isdigit())


def test_downgrade_to_the_published_release(names):
    """12.1, design.md, "Downgrade to 0.5.0": a profile of this release that uses nothing new connects with the
    published release's daemon after a downgrade, and nothing of this release outlives it. The milestones that add
    keys add their rows' checks here."""
    if not version_of_old().startswith("0.5."):
        pytest.skip("downgrades are checked to 0.5.x")
    install(NEW_DEBS)
    names += ["pnv-u-down", "pnv-u-down6", "pnv-u-downfp"]
    uuid = make("hysteria2", "pnv-u-down")
    # A forced entry only 0.6.0 follows (by the move or a new alias) takes schema 6 (12.11).
    make("hysteria2", "pnv-u-down6", kill_switch="no", schema="6", routing="blocked", proxied_apps="opera")
    # A Flatpak entry, direct here, takes schema 6 too (12.12).
    make("hysteria2", "pnv-u-downfp", kill_switch="no", schema="6", direct_apps="flatpak:org.chromium.Chromium")
    since = cursor()
    assert connect("pnv-u-down").returncode == 0 and succeeded(since, uuid)
    sh("nmcli connection down pnv-u-down")
    install(OLD_DEBS)
    assert version() == version_of_old()
    assert series() == [".".join(version().split(".")[:2])], series()
    since = cursor()
    assert connect("pnv-u-down").returncode == 0 and succeeded(since, uuid)
    assert f"{version()} on " in journal(since, "GLIB_DOMAIN=plasma-nm-vpn") and working()
    sh("nmcli connection down pnv-u-down")
    for name in ("pnv-u-down6", "pnv-u-downfp"):
        since = cursor()
        assert connect(name).returncode != 0
        assert "schema is newer than this version knows" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), name


def test_downgrade_takes_the_forced_path_down(names):
    """11.19: 0.4.x has no forced path and could not remove one. A downgrade disconnects a connection that sends
    applications through the VPN, as its user would, and takes away the forced block a dead daemon left; that
    session's kill switch block stays."""
    if not version_of_old().startswith("0.4."):
        pytest.skip("the forced path taken down on a downgrade to 0.4.x only")
    from test_66_forced_life import blocked, up_forced
    install(NEW_DEBS)
    names += ["pnv-u-forced", "pnv-u-left"]
    up = up_forced("pnv-u-forced")
    left = up_forced("pnv-u-left", **{"kill-switch": "yes"})
    sh(f"kill -9 {daemon_of(left)}")
    assert wait_for(lambda: blocked(left), timeout=40)
    r = dpkg_install(OLD_DEBS)
    assert r.returncode == 0, r.stdout + r.stderr
    assert f"disconnecting {up}" in r.stderr, r.stderr
    assert sh("nmcli -g GENERAL.STATE connection show pnv-u-forced", check=False).strip() == ""
    chains = sh("nft list chains inet plasma_nm_vpn")
    assert not [c for c in ("fx-all", f"fx-{up}", f"fxd-{up}", f"fbt-{left}", f"fbd-{left}") if f"chain {c} " in chains]
    assert "forced_ifs" not in sh("nft list sets inet plasma_nm_vpn")
    assert not ok(f"ip link show pnv-{up[:8]}f") and "0x52" not in sh("ip rule; ip -6 rule")
    assert f"chain ks-out-{left} " in chains
    sh(f"plasma-nm-vpn-guard --clear {left}")
