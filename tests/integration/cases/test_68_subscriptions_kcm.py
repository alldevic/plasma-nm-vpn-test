# The subscriptions module (9.20): the installed System Settings module, driven offscreen as the ordinary user pnv in
# a session bus of its own. Nothing starts the updater: D-Bus starts it for the module, as on a desktop.
import json
import subprocess

import pytest

from conftest import sh
from editors import driver, form, user_driver
from test_67_subscription_merge import URL, connections, link, merge_env, serve  # noqa: F401

pytestmark = pytest.mark.apps


def kcm(state, steps, env=()):
    # The updater D-Bus started holds the session's output open: it goes when the module does.
    r = subprocess.run(["sudo", "-u", "pnv", "env", f"XDG_STATE_HOME={state}", "PNV_UPDATER_DELAY=3600", *env,
                        "QT_QPA_PLATFORM=offscreen", "dbus-run-session", "--", "sh", "-c",
                        '"$0" "$1"; r=$?; pkill -x plasma-nm-vpn-u; exit $r', user_driver("pnv-kcm-form"), json.dumps(steps)],
                       capture_output=True, text=True, timeout=300)
    assert r.returncode == 0, r.stderr
    return [json.loads(line) for line in r.stdout.splitlines() if line.startswith("{")]


@pytest.fixture
def kcm_env(merge_env):
    if not driver("pnv-kcm-form"):
        pytest.skip("no module test driver (test build with the editors)")
    yield merge_env


def test_added_in_the_module(kcm_env):
    state = kcm_env
    serve([link(20000 + i, f"S{i}") for i in range(12)] + ["vmess://e30="])
    first, chosen = kcm(state, [["add", URL], ["wait", 6], ["state"],
                                ["check", ["S0", "S1", "S11"]], ["wait", 3],
                                ["defaults", {"routing": "except-ru", "kill-switch": True, "dns": "203.0.113.1"}],
                                ["wait", 3], ["state"]])
    assert first["subscriptions"] == 1 and first["title"] == "Стенд", first
    assert "Работы 10.12" in first["announce"] and "t.me" in first["links"], first
    assert "elsewhere.example" in first["otherUrls"], first
    assert first["usable"].startswith("12 of 13") or first["usable"].startswith("12 из 13"), first
    rows = {row[0]: row for row in first["servers"]}
    assert sum(1 for row in first["servers"] if row[3]) == 10, first["servers"]
    assert any(not row[3] and row[2].startswith(("Skipped", "Пропущен")) for row in first["servers"]), first["servers"]
    assert rows["S0"][1] == "Hysteria2", rows

    conns = connections()
    assert sorted(conns) == ["Стенд – S0", "Стенд – S1", "Стенд – S11"], sorted(conns)
    s0 = conns["Стенд – S0"]["data"]
    assert s0["routing"] == "except-ru" and s0["kill-switch"] == "yes" and s0["dns"] == "203.0.113.1", s0
    assert [row[0] for row in chosen["servers"] if row[3]] == ["S0", "S1", "S11"], chosen["servers"]

    (gone,) = kcm(state, [["wait", 2], ["remove", True], ["wait", 2], ["state"]])
    assert gone["subscriptions"] == 0, gone
    assert connections() == {}


def test_editor_points_to_the_module(kcm_env):
    r = form("org.freedesktop.NetworkManager.pnv.hysteria2", "new", "pnv-i-sub", f"importText={URL}", "click=importButton")
    assert "VPN Subscriptions" in r.get("import", ""), r
    assert not r["valid"] and "pnv-i-sub" not in sh("nmcli -g NAME connection show"), r


def test_happ_link_refused(kcm_env):
    (shown,) = kcm(kcm_env, [["add", "happ://crypt4/abc"], ["state"]])
    assert shown["subscriptions"] == 0 and "Happ" in shown["problem"], shown


def test_older_updater_asks_to_log_out(kcm_env):
    """10.1: the session still runs the previous release's updater after an upgrade; the module calls nothing of it
    and asks to log in again."""
    (shown,) = kcm(kcm_env, [["add", URL], ["wait", 2], ["state"]], env=["PNV_KCM_OLDER_UPDATER=1"])
    assert shown["subscriptions"] == 0 and "Log out and back in" in shown["problem"], shown


def test_the_automatic_choice_in_the_module(kcm_env):
    """11.17: turned on, the module shows the "(auto)" connection's server and, with no connection of the user's
    up, why the choice waits."""
    serve([link(443, "S0"), link(4999, "S1")])
    (shown,) = kcm(kcm_env, [["add", URL], ["wait", 6], ["auto"], ["wait", 3], ["state"]])
    note = shown.get("autoNote", "")
    assert shown["auto"] and ("waits for a connection of yours" in note or "ждёт вашего подключения" in note), shown
    rows = {row[0]: row for row in shown["servers"]}
    assert rows["S0"][2].startswith(("Automatic choice", "Автоматический выбор")), rows
    assert any(name.endswith(("(auto)", "(авто)")) for name in connections()), connections()
