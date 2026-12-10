# Package removal (2.7): removing the core package brings its connections down and leaves no trace; removing
# plasma-nm-vpn-common leaves no table behind, and (9.21) no unit, no updater in a user's session, and after purge
# no rule lists. The packages are installed again afterwards.
import glob
import subprocess

import pytest

from conftest import sh
from helpers import data_dir, no_traces, ok, units, wait_for
from test_32_network import connect
from test_60_killswitch import make

pytestmark = [pytest.mark.system, pytest.mark.packages]

DEBS = "/root/debs"


@pytest.fixture
def reinstall():
    yield
    # Removing common takes every core package with it: all of them come back, as prepare installed them.
    debs = [glob.glob(f"{DEBS}/plasma-nm-vpn-{p}_*.deb")[0] for p in ("common", "sb", "amneziawg", "xray")]
    sh(f"apt-get -o DPkg::Lock::Timeout=300 install -y -q {' '.join(debs)}", timeout=600)
    for name in sh("nmcli -g NAME connection show").split():
        if name.startswith("pnv-p-remove"):
            sh(f"nmcli connection delete {name}", check=False)


def services(core):
    """The service types the core package declares (its data file services, 8.12)."""
    return [l for l in open(f"{data_dir()}/{core}/services").read().splitlines() if l and not l.startswith("#")]


def test_remove_the_core_package_then_common(reinstall):
    """A connection of every service type of plasma-nm-vpn-sb is up; removing the package brings each down."""
    uuids = {}
    for i, service in enumerate(services("sb")):
        name = f"pnv-p-remove{i}"
        uuids[name] = make(service.rsplit(".", 1)[1], name, kill_switch="no")
        sh(f"nmcli connection modify {name} ipv4.never-default {'no' if i == 0 else 'yes'}")
        assert connect(name).returncode == 0
        assert units(uuids[name])
    out = sh("apt-get -o DPkg::Lock::Timeout=300 remove -y -q plasma-nm-vpn-sb 2>&1", timeout=600)
    for name, uuid in uuids.items():
        assert uuid in out.split("brought down", 1)[1].split(",", 1)[0], out
        assert sh(f"nmcli -g GENERAL.STATE connection show {name}").strip() == ""
        assert no_traces(uuid) == []
    sh("nft add table inet plasma_nm_vpn && nft add chain inet plasma_nm_vpn tst-left")
    sh("touch /run/plasma-nm-vpn/guard-status")
    sh("apt-get -o DPkg::Lock::Timeout=300 remove -y -q plasma-nm-vpn-common", timeout=600)
    assert sh("nft list table inet plasma_nm_vpn 2>&1 || true").count("chain") == 0
    assert not wait_for(lambda: sh("test -e /run/plasma-nm-vpn/guard-status && echo yes || true").strip(), timeout=1)


def test_purge_amneziawg_with_its_resolver_up(reinstall):
    """10.23: an AmneziaWG routing session runs its resolver; purging the package brings it down and leaves no unit,
    set or address of the resolver, and none of its mount points in /run."""
    from helpers import lists_mirror
    from test_61_routing import routing_up
    from test_63_routing_awg import routed
    with lists_mirror():
        uuid = routed("pnv-p-remove-awg", "except-ru")
        routing_up("pnv-p-remove-awg", uuid, "except-ru")
    assert wait_for(lambda: [u for u in units(uuid) if "resolver" in u], timeout=20)
    sh("apt-get -o DPkg::Lock::Timeout=300 purge -y -q plasma-nm-vpn-amneziawg", timeout=600)
    assert no_traces(uuid, server_ips=("198.51.100.1",)) == []
    assert uuid.replace("-", "_") not in sh("nft list sets inet plasma_nm_vpn 2>/dev/null || true")
    assert not ok("test -e /run/plasma-nm-vpn-resolver")


COMMON_UNITS = ["plasma-nm-vpn-lists.timer", "plasma-nm-vpn-fetch.socket",
                # Each proxy core's probe socket (11.18), from its package.
                "plasma-nm-vpn-probe-sb.socket", "plasma-nm-vpn-probe-xray.socket"]
STORE = "/var/cache/plasma-nm-vpn"


def test_purge_common(reinstall):
    """The timer and the sockets run from installation; purge stops the updater of another user's session and leaves
    no unit and no rule lists."""
    for unit in COMMON_UNITS:
        assert sh(f"systemctl is-enabled {unit}").strip() == "enabled", unit
        assert sh(f"systemctl is-active {unit}").strip() == "active", unit
    sh(f"cp -a {STORE} /root/store-saved", check=False)
    updater = subprocess.Popen(["sudo", "-u", "pnv", "env", "PNV_UPDATER_DELAY=3600", "dbus-run-session", "--",
                                "/usr/lib/plasma-nm-vpn/plasma-nm-vpn-updater"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        assert wait_for(lambda: sh("pgrep -u pnv -x plasma-nm-vpn-u || true").strip())
        sh("apt-get -o DPkg::Lock::Timeout=300 purge -y -q plasma-nm-vpn-common", timeout=600)
        assert wait_for(lambda: updater.poll() is not None, timeout=10)
        # The bench's own amneziawg-go keeps its socket in /run/amneziawg: another AmneziaWG on the machine (10.2).
        assert ok("test -S /run/amneziawg/awg-srv.sock") and ok("ip netns exec stand ip link show awg-srv")
        assert sh("systemctl list-unit-files 'plasma-nm-vpn*' --no-legend || true").strip() == ""
        assert sh("systemctl list-units 'plasma-nm-vpn*' --all --no-legend || true").strip() == ""
        assert sh(f"ls -d {STORE} /var/lib/private/plasma-nm-vpn-lists /var/lib/plasma-nm-vpn-lists "
                  "/run/plasma-nm-vpn-fetch.sock /run/plasma-nm-vpn-probe-sb.sock /run/plasma-nm-vpn-probe-xray.sock "
                  "/usr/share/dbus-1/services/io.github.alldevic.PlasmaNmVpn.service "
                  "2>/dev/null || true").strip() == ""
    finally:
        if updater.poll() is None:
            updater.kill()
        sh(f"rm -rf {STORE} && mv /root/store-saved {STORE}", check=False)
