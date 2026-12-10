# Applications that go directly (10.19, 10.20): the watcher of the owner's app.slice and the direct path for every
# core. On a connection for one user, a unit named as a listed application's, emulated here by creating its cgroup
# and moving a process into it, puts its cgroup's id into the session's apps_ set, and its sockets go directly,
# whatever the mode; the others follow the mode. Another user's unit of the same name, a connection for all users
# (which says so in its banner) and a kill switch block leave the application in the tunnel or blocked. Nothing of it
# stays after the session, a kill -9 of the daemon included. Past the watcher's cap, new applications follow the mode.
import os
import subprocess

import pytest

from conftest import sh
from helpers import fetch, journal, lists_mirror, no_traces, units, wait_for
from test_32_network import hy2
from test_60_killswitch import SERVERS, daemon_of, kill_switch, make, make6, names  # noqa: F401
from test_61_routing import DIRECT, Uplink, banner, routed, routing_up, up

NEUTRAL = "http://198.51.100.77/"
# A site reachable directly and through the server over IPv6 (9.12); it answers with the client's address.
SITE6 = "http://[2a02:6b8::77]/"
DIRECT6 = "direct site, you are 2001:db8:1::2"
UNIT = "app-pnv\\x2dprobe@pnvcase.service"

pytestmark = pytest.mark.routing

USER = "pnv"
SHARED = "Applications in your lists are ignored: this connection is for all users."
CAPPED = "Too many applications to follow: new ones follow the routing mode."


def app_slice():
    uid = int(sh(f"id -u {USER}").strip())
    path = f"/sys/fs/cgroup/user.slice/user-{uid}.slice/user@{uid}.service/app.slice"
    if not os.path.isdir(path):
        pytest.skip(f"no session of {USER}")
    return path


def elements(uuid):
    return sh(f"nft list set inet plasma_nm_vpn apps_{uuid.replace('-', '_')}", check=False)


def profile(name, owner=True):
    uuid = hy2(name, data={"schema": "4", "direct-apps": "pnv-probe, org.kde.dolphin"})
    if owner:
        subprocess.run(["nmcli", "connection", "modify", name, "connection.permissions", f"user:{USER}"], check=True)
    return uuid


def test_the_watcher_follows_listed_units(names):
    path = app_slice()
    names.append("pnv-p-apps")
    uuid = profile("pnv-p-apps")
    since = up("pnv-p-apps", uuid)
    assert wait_for(lambda: "applications: following 2" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    units = {"app-pnv\\x2dprobe@pnvtest1.service": True, "app-pnv\\x2dprobe-4711.scope": True,
             "app-pnv-probe@pnvtest2.service": False, "app-org.kde.konsole@pnvtest3.service": False}
    try:
        for unit in units:
            os.mkdir(os.path.join(path, unit))
        # The set takes ids; nft lists them as the cgroups' paths.
        for unit, listed in units.items():
            if listed:
                assert wait_for(lambda: f"app.slice/{unit}\"" in elements(uuid), timeout=5), (unit, elements(uuid))
            else:
                assert f"app.slice/{unit}\"" not in elements(uuid), unit
        gone = "app-pnv\\x2dprobe@pnvtest1.service"
        os.rmdir(os.path.join(path, gone))
        assert wait_for(lambda: f"app.slice/{gone}\"" not in elements(uuid), timeout=5)
    finally:
        for unit in units:
            if os.path.isdir(os.path.join(path, unit)):
                os.rmdir(os.path.join(path, unit))
    sh("nmcli connection down pnv-p-apps")
    assert wait_for(lambda: f"apps_{uuid.replace('-', '_')}" not in sh("nft list sets inet plasma_nm_vpn"), timeout=10)


def test_a_connection_for_all_users_ignores_them(names):
    app_slice()
    names.append("pnv-p-shared")
    uuid = profile("pnv-p-shared", owner=False)
    since = up("pnv-p-shared", uuid)
    assert "applications: ignored" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    assert SHARED in banner("pnv-p-shared")
    assert f"apps_{uuid.replace('-', '_')}" not in sh("nft list sets inet plasma_nm_vpn")


@pytest.mark.test_build
def test_past_the_cap_new_ones_follow_the_mode(names):
    """The watcher follows at most PNV_APPS_CAP units (the test hook makes it one): the next listed unit stays out of
    the set, follows the mode, and the banner says so."""
    path = app_slice()
    names.append("pnv-p-cap")
    uuid = hy2("pnv-p-cap", data={"schema": "4", "direct-apps": "pnv-probe", "pnv-test-hook": "apps-cap"})
    subprocess.run(["nmcli", "connection", "modify", "pnv-p-cap", "connection.permissions", f"user:{USER}"], check=True)
    since = up("pnv-p-cap", uuid)
    first, second = "app-pnv\\x2dprobe@pnvcap1.service", "app-pnv\\x2dprobe@pnvcap2.service"
    try:
        os.mkdir(os.path.join(path, first))
        assert wait_for(lambda: f"app.slice/{first}\"" in elements(uuid), timeout=5), elements(uuid)
        os.mkdir(os.path.join(path, second))
        assert wait_for(lambda: "new ones follow the mode" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=5)
        assert f"app.slice/{second}\"" not in elements(uuid)
        assert CAPPED in banner("pnv-p-cap")
    finally:
        for unit in (first, second):
            if os.path.isdir(os.path.join(path, unit)):
                os.rmdir(os.path.join(path, unit))


def run_in(cgroup, url):
    """curl from a process moved into the cgroup first, as an application's would be."""
    os.makedirs(cgroup, exist_ok=True)
    try:
        r = subprocess.run(["sh", "-c", f'echo $$ > "{cgroup}/cgroup.procs" && exec curl -g -s -m 5 {url}'],
                           capture_output=True, text=True)
        return r.stdout
    finally:
        os.rmdir(cgroup)


def owned(name, protocol, six=False, **fields):
    fields.setdefault("direct_apps", "pnv-probe")
    fields.setdefault("schema", "4")
    uuid = (make6 if six else make)(protocol, name, kill_switch="no", **fields)
    subprocess.run(["nmcli", "connection", "modify", name, "connection.permissions", f"user:{USER}"], check=True)
    return uuid


def through(out):
    return "direct site, you are" in out and DIRECT not in out


@pytest.mark.parametrize("protocol", ["hysteria2", "vless", "amneziawg"])
def test_a_listed_application_goes_direct(names, protocol):
    path = app_slice()
    names.append("pnv-p-direct")
    uuid = owned("pnv-p-direct", protocol)
    since = up("pnv-p-direct", uuid)
    assert wait_for(lambda: "applications: " in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    cap = Uplink()
    assert DIRECT in run_in(os.path.join(path, UNIT), NEUTRAL)
    # The "internet" answers only through a tunnel (xray's bench server does not reach the neutral site).
    assert "pnv stand: internet" in fetch("http://203.0.113.1/", timeout=10)
    far, lines = cap.stop()
    assert far <= {"198.51.100.77"}, lines
    # The same name outside the owner's app.slice is not the application.
    assert "pnv stand: internet" in run_in(f"/sys/fs/cgroup/system.slice/{UNIT}", "http://203.0.113.1/")
    sh("nmcli connection down pnv-p-direct")
    assert no_traces(uuid, server_ips=SERVERS) == []


def test_an_alias_never_goes_direct(names):
    """0.5.1: a direct list's Chromium goes direct by the unit Plasma starts it in, never by the scope name its browser
    process moves to, which Opera, Brave, Edge and Yandex Browser take too: a process there follows the mode."""
    path = app_slice()
    names.append("pnv-p-alias")
    uuid = owned("pnv-p-alias", "hysteria2", direct_apps="chromium")
    since = up("pnv-p-alias", uuid)
    assert wait_for(lambda: "applications: " in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    assert DIRECT in run_in(os.path.join(path, "app-chromium@pnvcase.service"), NEUTRAL)
    cap = Uplink()
    assert through(run_in(os.path.join(path, "app-org.chromium.Chromium-4713.scope"), NEUTRAL))
    far, lines = cap.stop()
    assert not far, lines
    sh("nmcli connection down pnv-p-alias")
    assert no_traces(uuid, server_ips=SERVERS) == []


@pytest.mark.parametrize("protocol", ["hysteria2", "vless", "amneziawg"])
def test_an_application_s_ipv6_goes_direct_with_the_session_s(names, protocol):
    """11.2, 0.4.0's unchecked case: a session that carries IPv6 marks a listed application's IPv6 too (10.20)."""
    path = app_slice()
    names.append("pnv-p-six")
    uuid = owned("pnv-p-six", protocol, six=True)
    since = up("pnv-p-six", uuid)
    assert wait_for(lambda: "applications: " in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    assert "direct site" in sh(f"curl -g -s -m 5 {SITE6}", check=False)
    assert DIRECT6 not in sh(f"curl -g -s -m 5 {SITE6}", check=False)
    cap = Uplink()
    assert DIRECT6 in run_in(os.path.join(path, UNIT), SITE6)
    far, lines = cap.stop()
    assert far <= {"2a02:6b8::77"}, lines
    sh("nmcli connection down pnv-p-six")
    assert no_traces(uuid, server_ips=SERVERS) == []


@pytest.mark.parametrize("protocol", ["hysteria2", "vless", "amneziawg"])
def test_an_application_s_ipv6_is_rejected_without_the_session_s(names, protocol):
    """11.2: in a session without IPv6 a listed application's IPv6 is rejected off the tunnel like any other."""
    path = app_slice()
    names.append("pnv-p-no6")
    uuid = owned("pnv-p-no6", protocol)
    since = up("pnv-p-no6", uuid)
    assert wait_for(lambda: "applications: " in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    cap = Uplink()
    assert DIRECT in run_in(os.path.join(path, UNIT), NEUTRAL)
    assert "direct site" not in run_in(os.path.join(path, UNIT), SITE6)
    far, lines = cap.stop()
    assert far <= {"198.51.100.77"}, lines


def test_direct_in_only_blocked_sites(names):
    path = app_slice()
    names.append("pnv-p-blocked")
    uuid = routed("pnv-p-blocked", "blocked", schema="4", direct_apps="pnv-probe")
    subprocess.run(["nmcli", "connection", "modify", "pnv-p-blocked", "connection.permissions", f"user:{USER}"],
                   check=True)
    with lists_mirror():
        routing_up("pnv-p-blocked", uuid, "blocked")
    # The blocked site goes through the tunnel by the mode; the application's request goes direct, where the bench's
    # "internet" answers nothing.
    assert "pnv stand: internet" in sh("curl -s -m 5 http://203.0.113.1/", check=False)
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), "http://203.0.113.1/")
    far, lines = cap.stop()
    assert "pnv stand" not in out and "203.0.113.1" in far, lines


def test_ignored_on_a_connection_for_all_users(names):
    path = app_slice()
    names.append("pnv-p-all")
    uuid = make("hysteria2", "pnv-p-all", kill_switch="no", schema="4", direct_apps="pnv-probe")
    up("pnv-p-all", uuid)
    assert SHARED in banner("pnv-p-all")
    assert through(run_in(os.path.join(path, UNIT), NEUTRAL))


def test_the_block_stops_it(names):
    """A kill -9 of the daemon: the kill switch's block holds the application too, and the session's marking,
    rules, table and set are gone."""
    path = app_slice()
    names.append("pnv-p-block")
    uuid = owned("pnv-p-block", "hysteria2")
    sh(f"nmcli connection modify pnv-p-block +vpn.data kill-switch=yes")
    up("pnv-p-block", uuid)
    assert DIRECT in run_in(os.path.join(path, UNIT), NEUTRAL)
    sh(f"kill -9 {daemon_of(uuid)}")
    assert wait_for(lambda: not units(uuid), timeout=20) and kill_switch(uuid)
    assert "fwmark 0x5" not in sh("ip rule")
    assert f"apps_{uuid.replace('-', '_')}" not in sh("nft list sets inet plasma_nm_vpn")
    assert "direct site" not in run_in(os.path.join(path, UNIT), NEUTRAL)
    sh(f"plasma-nm-vpn-guard --clear {uuid}")
    assert no_traces(uuid, server_ips=SERVERS) == []
