# The updater (9.18): the user's subscriptions over the session bus, fetched through plasma-nm-vpn-fetch from the
# bench's panel. Run as the ordinary user pnv in a session bus of its own, with a state directory of the test's.
import json
import os
import shutil
import subprocess
import tempfile

import pytest

from conftest import sh
from helpers import cursor, journal
from test_32_network import hy2
from test_60_killswitch import daemon_of, kill_switch, names, units  # noqa: F401
from test_61_routing import up
from helpers import wait_for

pytestmark = pytest.mark.apps

UPDATER = "/usr/lib/plasma-nm-vpn/plasma-nm-vpn-updater"
# One session: the updater started, the calls made one after another, each result a JSON line.
SESSION = r"""
import json, subprocess, sys, time
updater = subprocess.Popen([sys.argv[1]])
time.sleep(1.5)
SIGNATURES = {"Add": "ssb", "Remove": "sb", "Update": "s", "List": "", "Servers": "s", "ImportResponse": "ss",
              "SetHwid": "sb", "ResetHwid": "s", "SetAgent": "ss"}
def call(method, *args):
    sig = SIGNATURES[method]
    r = subprocess.run(["busctl", "--user", "--json=short", "call", "io.github.alldevic.PlasmaNmVpn", "/Subscriptions",
                        "io.github.alldevic.PlasmaNmVpn.Subscriptions", method, *([sig, *args] if sig else [])],
                       capture_output=True, text=True)
    data = json.loads(r.stdout)["data"] if r.stdout.strip() else []
    return {"out": data[0] if data else None, "err": r.stderr.strip()}
results = []
for step in json.loads(sys.stdin.read()):
    if step[0] == "wait":
        time.sleep(step[1])
        continue
    results.append(call(*step))
updater.terminate()
print(json.dumps(results))
"""


@pytest.fixture
def state():
    """pytest's own directories are root's alone: pnv's state goes into one of its own."""
    d = tempfile.mkdtemp(prefix="pnv-updater-", dir="/tmp")
    shutil.chown(d, "pnv", "pnv")
    yield d
    shutil.rmtree(d, ignore_errors=True)


@pytest.fixture(autouse=True, scope="module")
def socket_unit():
    sh("systemctl daemon-reload && systemctl start plasma-nm-vpn-fetch.socket")


def session(state, steps):
    r = subprocess.run(["sudo", "-u", "pnv", "env", f"XDG_STATE_HOME={state}", "PNV_UPDATER_DELAY=3600",
                        "dbus-run-session", "--", "python3", "-I", "-c", SESSION, UPDATER],
                       input=json.dumps(steps), capture_output=True, text=True, timeout=180)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout.strip().splitlines()[-1])


def value(result):
    return json.loads(result["out"])


def sub_id(result):
    return result["out"]


def listing(state, steps_before, wait=4):
    """Adds by the steps, waits for the fetches and returns List()'s subscriptions."""
    results = session(state, steps_before + [["wait", wait], ["List"]])
    return results, value(results[-1])


def test_add_fetch_and_state(state):
    since = cursor()
    results, subs = listing(state, [["Add", "https://panel.stand.test/sub/token-abc123", "plasma-nm-vpn", "false"]])
    s = subs[0]
    assert s["title"] == "Стенд" and s["last-error"] == "", s
    assert s["servers"] == 4 and s["skipped"] == 1, s
    assert s["total"] == 10737418240 and s["update-hours"] == 6 and s["announce"] == "Работы 10.12"
    assert s["other-urls"] == ["https://elsewhere.example/sub/x"] and "url" not in s
    path = f"{state}/plasma-nm-vpn/subscriptions.json"
    assert oct(os.stat(path).st_mode & 0o777) == "0o600"
    assert "token-abc123" in open(path).read()
    assert "token-abc123" not in journal(since)


def test_refused_addresses(state):
    results = session(state, [["Add", "happ://crypt2/AAAA", "plasma-nm-vpn", "false"],
                              ["Add", "http://panel.stand.test/sub/good", "plasma-nm-vpn", "false"]])
    assert "Happ" in results[0]["err"] and "http://" in results[1]["err"], results


def test_hwid_turned_on(state):
    results, subs = listing(state, [["Add", "https://panel.stand.test/sub/hwid", "plasma-nm-vpn", "false"]])
    assert "HWID" in subs[0]["last-error"] and subs[0]["servers"] == 0, subs
    sid = sub_id(results[0])
    results, subs = listing(state, [["SetHwid", sid, "true"], ["Update", sid]])
    assert subs[0]["last-error"] == "" and subs[0]["servers"] == 4, subs


def test_formats_by_agent(state):
    _, subs = listing(state, [["Add", "https://panel.stand.test/sub/good", "clash.meta", "false"]])
    assert subs[0]["servers"] == 1 and subs[0]["routing-ignored"], subs


def test_unreachable_first_add_then_a_saved_response(state):
    """No VPN up and the panel blocked directly: the message says so; a saved response fills the subscription."""
    results, subs = listing(state, [["Add", "https://blocked-panel.stand.test/sub/x", "plasma-nm-vpn", "false"]])
    assert "Connect a VPN" in subs[0]["last-error"], subs
    body = subprocess.run(["curl", "-s", "https://panel.stand.test/sub/good"], capture_output=True, text=True).stdout
    sid = sub_id(results[0])
    _, subs = listing(state, [["ImportResponse", sid, body]], wait=1)
    assert subs[0]["servers"] == 4 and subs[0]["last-error"] == "", subs


def test_blocked_by_a_kill_switch(state, names):
    names.append("pnv-u-block")
    uuid = hy2("pnv-u-block", data={"schema": "3", "kill-switch": "yes"})
    up("pnv-u-block", uuid)
    sh(f"kill -9 {daemon_of(uuid)}")
    assert wait_for(lambda: not units(uuid), timeout=20) and kill_switch(uuid)
    try:
        _, subs = listing(state, [["Add", "https://panel.stand.test/sub/good", "plasma-nm-vpn", "false"]])
        assert "kill switch block" in subs[0]["last-error"], subs
    finally:
        sh(f"plasma-nm-vpn-guard --clear {uuid}")
