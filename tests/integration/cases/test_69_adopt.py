# Adoption at Connect and the banner (12.13, design.md, "Decided for 0.6.0"): a listed application's connection made
# before Connect ends when the forced session comes up, its next packet tagged into a path that knows no such flow, and
# nothing of it reaches the uplink after; the connection's banner names a forced application that is not followed
# (Telegram, D-Bus-activated; one whose scope could be placed neither by its origin nor by its name), and, once per
# connection, a direct one the move now sends directly for every site.
import os
import subprocess
import time

import pytest

from conftest import sh
from helpers import journal, lists_mirror, wait_for
from test_60_killswitch import names  # noqa: F401
from test_61_routing import banner, routing_up, up
from test_66_apps import UNIT, USER, app_slice, owned
from test_66_forced import forced
from test_67_move import SOURCE, app, forced_up  # noqa: F401

pytestmark = [pytest.mark.routing, pytest.mark.test_build]

UNFOLLOWED = "Not followed, so they follow the routing mode: "
NEWLY_DIRECT = "Followed into a unit of another name, so they now go directly for every site: "
# A request's headers, one a second: the bench's server waits for the end of them.
CLIENT = r"""
import socket, time
s = socket.create_connection(("198.51.100.77", 80), timeout=5)
s.send(b"GET / HTTP/1.1\r\nHost: x\r\n")
print("port", s.getsockname()[1], flush=True)
for i in range(60):
    time.sleep(1)
    try:
        s.send(b"X-N: %d\r\n" % i)
    except OSError as e:
        print("error", e, flush=True)
        break
"""


def packets(seconds, port):
    r = subprocess.run(["timeout", str(seconds), "tcpdump", "-n", "-q", "-l", "-i", "stand-cli",
                        f"host 198.51.100.77 and port {port}"], capture_output=True, text=True)
    return len([line for line in r.stdout.splitlines() if line.strip()])


def test_a_running_application_is_adopted(names):
    path = os.path.join(app_slice(), UNIT)
    os.makedirs(path, exist_ok=True)
    names.append("pnv-a-adopt")
    uuid = forced("pnv-a-adopt")
    out = f"/tmp/pnv-adopt-{os.getpid()}.log"
    client = subprocess.Popen(["sh", "-c", f'echo $$ > "{path}/cgroup.procs" && exec setpriv --reuid={USER} '
                               f'--regid={USER} --clear-groups python3 -I -c \'{CLIENT}\''],
                              stdout=open(out, "w"), text=True)
    try:
        assert wait_for(lambda: "port " in open(out).read(), timeout=10)
        port = open(out).read().split()[1]
        assert packets(3, port) > 0
        with lists_mirror():
            routing_up("pnv-a-adopt", uuid, "blocked")
        time.sleep(3)
        assert packets(5, port) == 0
        assert wait_for(lambda: "error" in open(out).read(), timeout=10), open(out).read()
    finally:
        client.kill()
        client.wait()
        sh("nmcli connection down pnv-a-adopt", check=False)
        if os.path.isdir(path):
            os.rmdir(path)
        os.unlink(out)


def test_the_banner_names_telegram(names):
    app_slice()
    names.append("pnv-a-tg")
    forced_up("pnv-a-tg", proxied_apps="pnv-probe, org.telegram.desktop")
    assert UNFOLLOWED + "org.telegram.desktop" in banner("pnv-a-tg")


def test_the_banner_names_one_placed_by_neither(names, app):
    """The scope appears, its process never moves into it: after a second it falls back to its name, unlisted, and
    the banner names the application it came from."""
    app_slice()
    names.append("pnv-a-n")
    forced_up("pnv-a-n")
    a = app()
    os.mkdir(a.scope)
    assert wait_for(lambda: UNFOLLOWED + "pnv-probe" in banner("pnv-a-n"), timeout=10), banner("pnv-a-n")


def test_newly_direct_is_said_once(names, app):
    app_slice()
    names.append("pnv-a-d")
    uuid = owned("pnv-a-d", "hysteria2")
    since = up("pnv-a-d", uuid)
    assert wait_for(lambda: "applications: following" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    a = app()
    a.move()
    assert wait_for(lambda: NEWLY_DIRECT + "pnv-probe" in banner("pnv-a-d"), timeout=10), banner("pnv-a-d")
    sh("nmcli connection down pnv-a-d")
    since = up("pnv-a-d", uuid)
    assert wait_for(lambda: f"app-pnvmover-{a.pid}.scope came from {SOURCE}" in journal(
        since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    assert NEWLY_DIRECT not in banner("pnv-a-d")


STATUS = "Applications: "


def test_each_application_s_status(names):
    """12.13b: the details say each listed application's status, as its units come and go."""
    path = app_slice()
    names.append("pnv-a-st")
    forced_up("pnv-a-st", proxied_apps="pnv-probe, org.kde.dolphin, org.telegram.desktop")
    line = lambda: next((x for x in banner("pnv-a-st").replace("\\n", "\n").split("\n") if x.startswith(STATUS)), "")
    assert wait_for(lambda: "pnv-probe: not running" in line(), timeout=10), banner("pnv-a-st")
    assert "org.kde.dolphin: not running" in line() and "org.telegram.desktop: cannot be followed" in line()
    unit = os.path.join(path, UNIT)
    os.mkdir(unit)
    try:
        assert wait_for(lambda: "pnv-probe: followed (1)" in line(), timeout=10), line()
    finally:
        os.rmdir(unit)
    assert wait_for(lambda: "pnv-probe: not running" in line(), timeout=10), line()


def test_telegram_s_networks_are_fetched(names):
    """12.13b: the lists timer fetches Telegram's cidr.txt with the rule lists, through the session, into the store
    the lists dialog reads."""
    store = "/var/cache/plasma-nm-vpn/lists/telegram.cidr"
    names.append("pnv-a-tgn")
    sh(f"rm -f {store}")
    uuid = forced("pnv-a-tgn")
    with lists_mirror():
        routing_up("pnv-a-tgn", uuid, "blocked")
        sh("systemctl start plasma-nm-vpn-lists.service")
    lines = open(store).read().splitlines()
    assert lines[0] == "pnv-cidr 1" and "149.154.160.0/20" in lines and "2a0a:f280::/32" in lines, lines
    assert len(lines) == 15, lines
