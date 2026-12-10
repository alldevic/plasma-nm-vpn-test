# Applications forced through the VPN, their life cycle (11.12, design.md, "Decided for 0.5.0", the life-cycle
# table): like the kill switch's. The user's own disconnect releases them; a give-up, the daemon's death and NM
# restarting keep the owner's whole traffic off the tunnel only with the kill switch on (fbt/fbd chains), until
# Clear or a successful connect; without it they are released. Before the watcher has classified a unit, the
# owner's process is forced.
import os

import pytest

from conftest import sh
from helpers import core_pid, cursor, daemon_timers, lists_mirror, ok, units, wait_for
from test_60_killswitch import connect, daemon_of, kill_switch, names, succeeded  # noqa: F401
from test_61_routing import Uplink, banner, routing_up
from test_66_apps import NEUTRAL, UNIT, app_slice
from test_66_forced import DIRECT_ANY, forced, run_in
from test_70_blocks import N, dead_server, gave_up  # noqa: F401

pytestmark = [pytest.mark.apps, pytest.mark.test_build]

OTHER = "app-org.kde.konsole-4713.scope"
UNSURE = "For now it is not possible to tell applications apart"


def blocked(uuid):
    return ok(f"nft list chain inet plasma_nm_vpn fbd-{uuid}")


def forced_listed(uuid):
    import configparser
    status = configparser.ConfigParser()
    status.read("/run/plasma-nm-vpn/guard-status")
    return status.has_section(uuid) and status[uuid].get("forced") == "true"


def up_forced(name, **data):
    uuid = forced(name, **data)
    with lists_mirror():
        routing_up(name, uuid, "blocked")
    return uuid


def held(path):
    """The forced application's request goes nowhere: no answer, nothing on the uplink."""
    cap = Uplink()
    out = run_in(os.path.join(path, UNIT), NEUTRAL)
    far, lines = cap.stop()
    return "direct site" not in out and "198.51.100.77" not in far


@pytest.mark.parametrize("ks", ["yes", "no"])
def test_a_give_up(names, dead_server, ks):
    path = app_slice()
    names.append("pnv-fl-gu")
    uuid = up_forced("pnv-fl-gu", **{"kill-switch": ks})
    since = cursor()
    dead_server()
    with daemon_timers(liveness_timeout=5, cycle_timeout=10):
        sh(f"kill -9 {core_pid(uuid)}")
        assert gave_up(since, uuid, timeout=90)
    assert wait_for(lambda: not units(uuid), timeout=30)
    if ks == "yes":
        assert kill_switch(uuid) and blocked(uuid) and held(path)
        # The kill switch's banner says the applications stay blocked too (11.20).
        assert forced_listed(uuid)
        sh(f"plasma-nm-vpn-guard --clear {uuid}")
        assert not kill_switch(uuid) and not blocked(uuid)
    else:
        assert not blocked(uuid)
    assert DIRECT_ANY in sh(f"curl -s -m 5 {NEUTRAL}", check=False)


@pytest.mark.parametrize("how", ["kill -9", "NM restart"])
def test_the_daemon_gone_with_the_kill_switch(names, how):
    path = app_slice()
    names.append("pnv-fl-kd")
    uuid = up_forced("pnv-fl-kd", **{"kill-switch": "yes"})
    if how == "kill -9":
        sh(f"kill -9 {daemon_of(uuid)}")
    else:
        sh("systemctl restart NetworkManager")
    assert wait_for(lambda: not units(uuid), timeout=40)
    assert kill_switch(uuid) and blocked(uuid) and held(path) and forced_listed(uuid)
    sh(f"plasma-nm-vpn-guard --clear {uuid}")
    assert not blocked(uuid)


def test_a_successful_connect_takes_the_block_over(names, dead_server):
    """Connect under the inherited block: at success the forced block goes, the session's own chains stand."""
    path = app_slice()
    names.append("pnv-fl-in")
    uuid = up_forced("pnv-fl-in", **{"kill-switch": "yes"})
    sh(f"kill -9 {daemon_of(uuid)}")
    assert wait_for(lambda: not units(uuid), timeout=30) and blocked(uuid)
    since = cursor()
    assert connect("pnv-fl-in").returncode == 0 and succeeded(since, uuid)
    assert wait_for(lambda: not blocked(uuid), timeout=20)
    assert ok(f"nft list chain inet plasma_nm_vpn fx-{uuid}")
    assert "direct site" in run_in(os.path.join(path, UNIT), NEUTRAL)


def test_the_user_s_disconnect_releases_them(names):
    names.append("pnv-fl-dc")
    uuid = up_forced("pnv-fl-dc", **{"kill-switch": "yes"})
    sh("nmcli connection down pnv-fl-dc")
    assert wait_for(lambda: not units(uuid), timeout=30)
    assert not blocked(uuid) and not ok(f"nft list chain inet plasma_nm_vpn fxd-{uuid}")
    assert DIRECT_ANY in run_in(os.path.join(app_slice(), UNIT), NEUTRAL)


def test_a_first_connect_that_never_succeeds_leaves_nothing(names, dead_server):
    names.append("pnv-fl-ns")
    uuid = forced("pnv-fl-ns", **{"kill-switch": "yes"})
    dead_server()
    since = cursor()
    with daemon_timers(liveness_timeout=5, cycle_timeout=10):
        # NM reports the VPN activated before the liveness check, which then fails: a give-up before success.
        connect("pnv-fl-ns")
        assert gave_up(since, uuid, timeout=90)
    assert wait_for(lambda: not units(uuid), timeout=30)
    assert not blocked(uuid) and not kill_switch(uuid)
    assert not ok(f"nft list chain inet plasma_nm_vpn fxd-{uuid}") and "0x52" not in sh("ip rule")


@pytest.mark.parametrize("hook", ["apps-delay", "apps-error"])
def test_an_unclassified_unit_is_forced(names, hook):
    """Before the watcher's first scan, or after it stopped, a unit it has not classified is forced: the owner's
    process there goes through the VPN, never direct."""
    path = app_slice()
    names.append("pnv-fl-wh")
    uuid = forced("pnv-fl-wh", **{"pnv-test-hook": hook})
    with lists_mirror():
        routing_up("pnv-fl-wh", uuid, "blocked")
    out = run_in(os.path.join(path, OTHER), NEUTRAL)
    assert "direct site" in out and DIRECT_ANY not in out, out
    # The banner says so (11.13) while the watcher cannot classify; after the delayed first scan it goes.
    if hook == "apps-error":
        assert UNSURE in banner("pnv-fl-wh")
    else:
        assert wait_for(lambda: UNSURE not in banner("pnv-fl-wh"), timeout=15)


def test_a_reconnect_keeps_the_forced_path(names):
    path = app_slice()
    names.append("pnv-fl-rc")
    uuid = up_forced("pnv-fl-rc")
    since = cursor()
    sh(f"kill -9 {core_pid(uuid)}")
    assert wait_for(lambda: f"[{uuid}] reconnected" in sh(f"journalctl -o cat --after-cursor='{since}' "
                                                          "GLIB_DOMAIN=plasma-nm-vpn", check=False), timeout=60)
    assert ok(f"nft list chain inet plasma_nm_vpn fxd-{uuid}")
    out = run_in(os.path.join(path, UNIT), NEUTRAL)
    assert "direct site" in out and DIRECT_ANY not in out, out


def test_the_profile_deleted_releases_them(names):
    names.append("pnv-fl-del")
    uuid = up_forced("pnv-fl-del", **{"kill-switch": "yes"})
    sh("nmcli connection delete pnv-fl-del")
    assert wait_for(lambda: not units(uuid), timeout=30)
    assert not blocked(uuid) and not kill_switch(uuid)
    assert not ok(f"nft list chain inet plasma_nm_vpn fxd-{uuid}")
