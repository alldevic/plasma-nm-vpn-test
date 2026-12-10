# The notifications (9.18, 10.2): the updater's popups, read back from a notification server of the session's own
# (pnv-notify-sink) as a desktop's would show them: a degraded connection and a subscription whose updates fail.
import json
import os
import subprocess
import threading
import time

import pytest

from conftest import sh
from editors import driver, user_driver
from test_60_killswitch import connect, names  # noqa: F401
from test_61_routing import BANNER, STORE, routed
from test_67_subscription_merge import merge_env, session  # noqa: F401

pytestmark = pytest.mark.apps


@pytest.fixture
def notes(merge_env):
    if not driver("pnv-notify-sink"):
        pytest.skip("no notification sink (test build)")
    path = os.path.join(merge_env, "notes")
    yield merge_env, [user_driver("pnv-notify-sink"), path], path


def shown(path):
    return [json.loads(line) for line in open(path)] if os.path.exists(path) else []


def test_degraded_connection(names, notes):
    """No list yet: the connection runs as the full tunnel, its banner says so, and the session's updater shows it."""
    state, sink, path = notes
    names.append("pnv-n-degraded")
    sh(f"rm -rf {STORE}")
    routed("pnv-n-degraded", "except-ru")

    def up():
        time.sleep(3)
        connect("pnv-n-degraded")
    t = threading.Thread(target=up)
    t.start()
    session(state, [["wait", 15]], sink=sink)
    t.join()
    # The app name a server gets is the notifyrc's Comment.
    assert {"app": "VPN connections of plasma-nm-vpn", "summary": "pnv-n-degraded", "body": BANNER} in shown(path), \
        shown(path)


def test_failing_subscription(notes):
    """The third failed fetch in a row, as the module's "Update Now" brings them; not the first two."""
    state, sink, path = notes
    url = "https://panel.stand.test/none"
    r = session(state, [["Add", url, "plasma-nm-vpn", "false"], ["wait", 4], ["Update", "@0"], ["wait", 4],
                        ["sh", f"cat {path} 2>/dev/null"], ["Update", "@0"], ["wait", 4]], sink=sink)
    assert "Subscription not updated" not in r[2]["out"], r[2]
    notes_ = shown(path)
    failing = [n for n in notes_ if n["summary"] == "Subscription not updated"]
    assert len(failing) == 1 and failing[0]["body"].startswith("panel.stand.test: "), notes_


@pytest.mark.test_build
def test_a_failed_server_brings_the_offer(notes):
    """11.16: a subscription's connection that fails brings, once, the offer of its next chosen server, named in
    the text; the offer connects nothing by itself."""
    from helpers import daemon_timers
    from test_67_subscription_merge import URL, connections, link, serve
    state, sink, path = notes
    serve([link(443, "good"), link(4999, "dead")])
    r = session(state, [["Add", URL, "plasma-nm-vpn", "false"], ["wait", 4], ["List"]])
    sid = r[0]["out"]
    session(state, [["SetDefaults", sid, json.dumps({"dns": "203.0.113.1"})], ["wait", 2]])
    conns = connections()
    dead, good = conns["Стенд – dead"]["uuid"], conns["Стенд – good"]["uuid"]
    try:
        def up():
            time.sleep(4)
            subprocess.run(["nmcli", "--wait", "30", "connection", "up", dead], capture_output=True)
        t = threading.Thread(target=up)
        t.start()
        with daemon_timers(liveness_timeout=5, cycle_timeout=10):
            session(state, [["wait", 45]], sink=sink)
        t.join()
        offers = [n for n in shown(path) if n["summary"] == "Connection failed"]
        assert len(offers) == 1 and "“good”" in offers[0]["body"], shown(path)
        assert "activated" not in sh(f"nmcli -g GENERAL.STATE connection show {good}", check=False)
    finally:
        for uuid in (dead, good):
            sh(f"nmcli connection delete {uuid}", check=False)


@pytest.mark.test_build
def test_a_failed_auto_brings_the_offer(notes):
    """11.17: "(auto)" failing brings the offer of the next candidate of its protocol, which its action rewrites it
    to; nothing is rewritten before the press."""
    from helpers import daemon_timers
    from test_67_auto import automatic
    from test_67_subscription_merge import URL, link, serve
    state, sink, path = notes
    serve([link(4999, "dead"), link(443, "good")])
    r = session(state, [["Add", URL, "plasma-nm-vpn", "false"], ["wait", 4], ["List"]])
    sid = r[0]["out"]
    session(state, [["SetDefaults", sid, json.dumps({"dns": "203.0.113.1"})], ["wait", 2], ["SetAuto", sid, "true"]])
    a = automatic()
    assert a["data"]["ports"] == "4999", a

    def up():
        time.sleep(4)
        subprocess.run(["nmcli", "--wait", "30", "connection", "up", a["uuid"]], capture_output=True)
    t = threading.Thread(target=up)
    t.start()
    with daemon_timers(liveness_timeout=5, cycle_timeout=10):
        session(state, [["wait", 45]], sink=sink)
    t.join()
    offers = [n for n in shown(path) if n["summary"] == "Connection failed"]
    assert len(offers) == 1 and "“good”" in offers[0]["body"], shown(path)
    assert automatic()["data"]["ports"] == "4999"
