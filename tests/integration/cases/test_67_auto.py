# The automatic choice (11.17): the subscription's "(auto)" connection follows the bench's best server, by probes
# through a session of the user's only (none directly, in either split mode), and is never rewritten while it is up.
import json
import os
import subprocess
import time

import pytest

from conftest import sh
from test_60_killswitch import names  # noqa: F401
from test_61_routing import Uplink, routed, routing_up
from test_67_subscription_merge import URL, connections, link, merge_env, serve, session  # noqa: F401

pytestmark = pytest.mark.apps

CONTROL = "/etc/polkit-1/rules.d/90-pnv-test-control.rules"


def second(port, remark):
    """A server at the bench's second address, which only a probe dials."""
    return link(port, remark).replace("198.51.100.1", "198.51.100.2")


def automatic():
    found = [c for name, c in connections().items() if name.endswith(("(auto)", "(авто)"))]
    assert len(found) <= 1, found
    return found[0] if found else None


def added(state, links):
    serve(links)
    r = session(state, [["Add", URL, "plasma-nm-vpn", "false"], ["wait", 4]])
    return r[0]["out"]


@pytest.mark.parametrize("mode", ["blocked", "except-ru"])
def test_the_choice_follows_the_bench(merge_env, names, mode):
    """Turned on, "(auto)" takes the first checked server, which is dead; the round right away measures both through
    the user's split session, and the connection is rewritten to the one that answers; the uplink shows no probe."""
    from helpers import lists_mirror
    names.append("pnv-a-via")
    uuid = routed("pnv-a-via", mode)
    subprocess.run(["nmcli", "connection", "modify", "pnv-a-via", "connection.permissions", "user:pnv"], check=True)
    with lists_mirror():
        routing_up("pnv-a-via", uuid, mode)
    sid = added(merge_env, [second(4999, "dead"), second(443, "good")])
    cap = Uplink()
    r = session(merge_env, [["SetAuto", sid, "true"], ["wait", 20], ["List"]])
    far, lines = cap.stop()
    assert not r[0]["err"], r[0]
    choice = json.loads(r[1]["out"])[0]["auto"]
    assert choice["on"] and not choice["paused"], choice
    a = automatic()
    assert a and a["data"]["ports"] == "443" and a["uuid"] == choice["uuid"], a
    assert a["data"]["server"] == "198.51.100.2"
    assert "198.51.100.2" not in far, lines
    # The user's other connections are never touched.
    assert {n for n in connections() if n.startswith("Стенд –")} == {"Стенд – dead", "Стенд – good"}


def test_the_choice_pauses_without_a_session(merge_env):
    """No session of the user's: nothing is probed, the module is told why; turned off, "(auto)" goes."""
    sid = added(merge_env, [second(4999, "dead"), second(443, "good")])
    cap = Uplink()
    r = session(merge_env, [["SetAuto", sid, "true"], ["wait", 15], ["List"], ["Servers", sid]])
    far, lines = cap.stop()
    choice = json.loads(r[1]["out"])[0]["auto"]
    assert choice["on"] and choice["paused"], choice
    assert not any("latency" in s for s in json.loads(r[2]["out"])["servers"]), r[2]
    assert automatic()["data"]["ports"] == "4999"
    assert "198.51.100.2" not in far, lines
    r = session(merge_env, [["SetAuto", sid, "false"], ["List"]])
    assert not json.loads(r[1]["out"])[0]["auto"]["on"]
    assert automatic() is None


def test_never_rewritten_while_up(merge_env):
    """"(auto)" up, in a split mode, its server unchecked: it stays as it is until it is down, then follows."""
    from helpers import lists_mirror
    sid = added(merge_env, [link(443, "good"), link(4999, "other")])
    identities = [s["identity"] for s in json.loads(session(merge_env, [["Servers", sid]])[0]["out"])["servers"]]
    session(merge_env, [["SetDefaults", sid, json.dumps({"routing": "blocked", "dns": "203.0.113.1"})], ["wait", 2],
                        ["SetAuto", sid, "true"], ["wait", 2]])
    a = automatic()
    assert a["data"]["ports"] == "443", a
    with lists_mirror():
        routing_up(a["uuid"], a["uuid"], "blocked")
    session(merge_env, [["SetChosen", sid, json.dumps([identities[1]])], ["wait", 2]])
    assert automatic()["data"]["ports"] == "443"
    assert sh(f"nmcli -g GENERAL.STATE connection show {a['uuid']}").strip() == "activated"
    sh(f"nmcli connection down {a['uuid']}")
    session(merge_env, [["SetChosen", sid, json.dumps([identities[1]])], ["wait", 2]])
    b = automatic()
    assert b["uuid"] == a["uuid"] and b["data"]["ports"] == "4999", b
    assert b["data"]["routing"] == "blocked" and b["data"]["dns"] == "203.0.113.1", b


@pytest.mark.test_build
def test_never_rewritten_while_activating(merge_env):
    """A rewrite asked for while "(auto)" is still coming up (held by the test build's hook) is refused: the
    activation keeps the set it started with."""
    sid = added(merge_env, [link(4999, "dead"), link(443, "good")])
    identities = [s["identity"] for s in json.loads(session(merge_env, [["Servers", sid]])[0]["out"])["servers"]]
    session(merge_env, [["SetDefaults", sid, json.dumps({"dns": "203.0.113.1"})], ["wait", 2],
                        ["SetAuto", sid, "true"], ["wait", 2]])
    a = automatic()
    assert a["data"]["ports"] == "4999", a
    sh(f"nmcli connection modify {a['uuid']} +vpn.data pnv-test-hook=hold-before-config")
    # The activation from within the updater's session, as the user, so that it starts right before the rewrite.
    with open(CONTROL, "w") as f:
        f.write('polkit.addRule(function(action, subject) {\n'
                '  if (subject.user == "pnv" && action.id == "org.freedesktop.NetworkManager.network-control")\n'
                '    return polkit.Result.YES;\n});\n')
    try:
        time.sleep(1)
        r = session(merge_env, [["sh", f"nmcli connection up {a['uuid']} >/dev/null 2>&1 &"], ["wait", 1],
                                ["sh", f"nmcli -g GENERAL.STATE connection show {a['uuid']}"],
                                ["SetChosen", sid, json.dumps([identities[1]])], ["wait", 2]])
    finally:
        os.remove(CONTROL)
        sh(f"nmcli connection down {a['uuid']}", check=False)
    assert "activating" in r[1]["out"], r[1]
    assert automatic()["data"]["ports"] == "4999"
