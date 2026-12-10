# The merge (9.19): the bench panel's servers into connections of the ordinary user pnv, kept in step across the
# panel's changes while the user's own changes stay. The updater runs as pnv in a session bus of its own; a polkit
# rule gives pnv what an active Plasma session has (settings.modify.own, as 9.8 found).
import json
import os
import shutil
import subprocess
import tempfile
import time

import pytest

from conftest import sh
from editors import user_driver
from test_32_network import bench_secrets

pytestmark = pytest.mark.apps

UPDATER = "/usr/lib/plasma-nm-vpn/plasma-nm-vpn-updater"
RULE = "/etc/polkit-1/rules.d/90-pnv-test-own.rules"
DYN = "/run/pnv-stand/panel-dyn"
URL = "https://panel.stand.test/sub/dyn"
SIGNATURES = {"Add": "ssb", "Update": "s", "List": "", "Servers": "s", "SetDefaults": "ss", "SetChosen": "ss",
              "ManagedBy": "sss", "Detach": "sss", "Remove": "sb", "Measure": "s", "SetAuto": "sb"}
SESSION = r"""
import json, os, subprocess, sys, time
# The session's notification server first, when given (10.2).
sink = subprocess.Popen(sys.argv[2:4]) if len(sys.argv) > 3 else None
time.sleep(0.5 if sink else 0)
updater = subprocess.Popen([sys.argv[1]])
time.sleep(1.5)
out = []
for step in json.loads(sys.stdin.read()):
    if step[0] == "wait":
        time.sleep(step[1])
    elif step[0] == "sh":
        r = subprocess.run(step[1], shell=True, capture_output=True, text=True)
        out.append({"out": r.stdout, "err": r.stderr})
    else:
        method, sig, *args = step
        # "@N": what step N returned.
        args = [out[int(a[1:])]["out"] if a.startswith("@") and a[1:].isdigit() else a for a in args]
        r = subprocess.run(["busctl", "--user", "--json=short", "call", "io.github.alldevic.PlasmaNmVpn", "/Subscriptions",
                            "io.github.alldevic.PlasmaNmVpn.Subscriptions", method, *([sig, *args] if sig else [])],
                           capture_output=True, text=True)
        data = json.loads(r.stdout)["data"] if r.stdout.strip() else []
        out.append({"out": data[0] if data else None, "err": r.stderr.strip()})
for p in (updater, sink):
    if p:
        p.terminate()
        p.wait()
print(json.dumps(out))
"""


def link(port, remark, insecure=True):
    s = bench_secrets()
    return (f"hy2://{s['HY2_PASSWORD']}@198.51.100.1:{port}?obfs=salamander&obfs-password={s['HY2_OBFS']}"
            f"&sni=srv.stand.test{'&insecure=1' if insecure else ''}#{remark}")


def serve(links, expire=None):
    with open(DYN, "w") as f:
        f.write("\n".join(links) + "\n")
    if expire is None:
        if os.path.exists(DYN + "-expire"):
            os.remove(DYN + "-expire")
    else:
        with open(DYN + "-expire", "w") as f:
            f.write(str(expire))


@pytest.fixture
def merge_env():
    with open(RULE, "w") as f:
        f.write('polkit.addRule(function(action, subject) {\n'
                '  if (subject.user == "pnv" && action.id == "org.freedesktop.NetworkManager.settings.modify.own")\n'
                '    return polkit.Result.YES;\n});\n')
    sh("systemctl daemon-reload && systemctl start plasma-nm-vpn-fetch.socket")
    state = tempfile.mkdtemp(prefix="pnv-merge-", dir="/tmp")
    shutil.chown(state, "pnv", "pnv")
    time.sleep(1)
    yield state
    for uuid in sh("nmcli -g UUID,TYPE connection show | awk -F: '$2 == \"vpn\" {print $1}'").split():
        sh(f"nmcli connection delete {uuid}", check=False)
    os.remove(RULE)
    shutil.rmtree(state, ignore_errors=True)
    for f in (DYN, DYN + "-expire"):
        if os.path.exists(f):
            os.remove(f)


def session(state, steps, sink=()):
    """sink: the notification server and its file (test_69)."""
    expanded = [s if s[0] in ("wait", "sh") else [s[0], SIGNATURES[s[0]], *s[1:]] for s in steps]
    r = subprocess.run(["sudo", "-u", "pnv", "env", f"XDG_STATE_HOME={state}", "PNV_UPDATER_DELAY=3600",
                        "XDG_RUNTIME_DIR=/run/user/1000",
                        "dbus-run-session", "--", "python3", "-I", "-c", SESSION, UPDATER, *sink],
                       input=json.dumps(expanded), capture_output=True, text=True, timeout=300)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout.strip().splitlines()[-1])


def connections():
    """The VPN connections by name: their vpn.data and the user they belong to."""
    out = {}
    for line in sh("nmcli -g NAME,UUID,TYPE connection show").splitlines():
        name, uuid, kind = line.rsplit(":", 2)
        if kind != "vpn":
            continue
        name = name.replace("\\:", ":")
        permissions = sh(f"nmcli -g connection.permissions connection show {uuid}").strip().replace("\\:", ":")
        if permissions != "user:pnv":
            continue
        data = sh(f"nmcli -g vpn.data connection show {uuid}").strip()
        out[name] = {"uuid": uuid, "data": dict(kv.split(" = ", 1) for kv in data.split(", ") if " = " in kv),
                     "permissions": permissions,
                     "autoconnect": sh(f"nmcli -g connection.autoconnect connection show {uuid}").strip()}
    return out


def test_connections_follow_the_panel(merge_env):
    state = merge_env
    serve([link(20000 + i, f"S{i}", insecure=i != 2) for i in range(12)])
    r = session(state, [["Add", URL, "plasma-nm-vpn", "false"], ["wait", 4],
                        ["List"]])
    sid = r[0]["out"]
    r = session(state, [["SetDefaults", sid, json.dumps({"kill-switch": True, "dns": "203.0.113.1"})], ["wait", 2]])
    conns = connections()
    assert len(conns) == 10, conns
    s0 = conns["Стенд – S0"]
    assert s0["permissions"] == "user:pnv" and s0["autoconnect"] == "no", s0
    assert s0["data"]["kill-switch"] == "yes" and s0["data"]["dns"] == "203.0.113.1", s0
    assert "tls-insecure" not in conns["Стенд – S2"]["data"]

    # The user's changes; the panel's: a port, a relaxed TLS check, a server gone, a server new.
    sh(f"nmcli connection modify {s0['uuid']} connection.id Mine +vpn.data dns=9.9.9.9")
    sh(f"nmcli connection delete {conns['Стенд – S4']['uuid']}")
    links = [link(20000 + i, f"S{i}") for i in range(12) if i != 3]
    links[1] = link(20021, "S1")
    serve(links + [link(20012, "S12")])
    r = session(state, [["Update", sid], ["wait", 3], ["Update", sid], ["wait", 3], ["Update", sid], ["wait", 3],
                        ["Servers", sid]])
    servers = json.loads(r[-1]["out"])
    conns = connections()
    assert conns["Mine"]["data"]["dns"] == "9.9.9.9" and conns["Mine"]["data"]["kill-switch"] == "yes", conns["Mine"]
    assert conns["Стенд – S1"]["data"]["ports"] == "20021"
    assert "tls-insecure" not in conns["Стенд – S2"]["data"]
    assert {"uuid": conns["Стенд – S2"]["uuid"], "key": "tls-insecure"} in servers["notices"]
    assert "Стенд – S3" not in conns and "Стенд – S4" not in conns and "Стенд – S12" not in conns, sorted(conns)
    assert [s["remark"] for s in servers["servers"] if s["new"]] == ["S12"]

    # An expired subscription keeps its connections.
    serve(links, expire=int(time.time()) - 86400)
    r = session(state, [["Update", sid], ["wait", 3], ["List"]])
    assert json.loads(r[-1]["out"])[0]["expire"] > 0
    assert len(connections()) == len(conns)


def test_managed_in_the_editor_and_detached(merge_env):
    state = merge_env
    serve([link(20000, "S0")])
    r = session(state, [["Add", URL, "plasma-nm-vpn", "false"], ["wait", 4]])
    uuid = connections()["Стенд – S0"]["uuid"]
    form = f"QT_QPA_PLATFORM=offscreen {user_driver()} org.freedesktop.NetworkManager.pnv.hysteria2 edit {uuid}"
    r = session(state, [["sh", form], ["ManagedBy", "org.freedesktop.NetworkManager.pnv.hysteria2", "198.51.100.1", "20000"],
                        ["Detach", "org.freedesktop.NetworkManager.pnv.hysteria2", "198.51.100.1", "20000"],
                        ["ManagedBy", "org.freedesktop.NetworkManager.pnv.hysteria2", "198.51.100.1", "20000"],
                        ["Update", r[0]["out"]], ["wait", 3]])
    shown = json.loads([l for l in r[0]["out"].splitlines() if l.startswith("{")][-1])
    assert "Стенд" in shown.get("managed", ""), shown
    assert "Стенд" in r[1]["out"] and r[3]["out"] == "", r
    # Detached: a plain connection, never managed again.
    assert "Стенд – S0" in connections()
