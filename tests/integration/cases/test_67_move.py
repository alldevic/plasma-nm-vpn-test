# Following the move (12.11, design.md, "Decided for 0.6.0"): an application started in a listed unit, as KIO starts
# one (a transient app-<id>@<instance>.service of the owner's manager), moves its main process into a scope of
# another name, as Chromium-based browsers and Signal do; the scope takes the kind of the unit it came from. The
# process is moved as systemd moves it, right after the scope's directory appears (the watcher then finds it by the
# children it left behind) or a while after (it is found in the unit, then seen in the scope). Through the VPN
# always; directly only for the process the manager started, not one it launched in turn. Forced wins over direct.
# The next session's watcher finds the origin again by the children. The oracle is the uplink: the neutral site, which the mode sends direct, reached through the server or not.
import os
import subprocess
import time

import pytest

from conftest import sh
from helpers import journal, lists_mirror, wait_for
from test_60_killswitch import names  # noqa: F401
from test_61_routing import DIRECT, Uplink, routing_up, up
from test_66_apps import NEUTRAL, USER, app_slice, owned
from test_66_forced import DIRECT_ANY, forced

pytestmark = [pytest.mark.routing, pytest.mark.test_build]

SOURCE = "app-pnv\\x2dprobe@pnvmove.service"
APP = "/tmp/pnv-move-app.py"
# The application: a child that stays in the unit (a browser's zygote), then its own request once it is in a scope.
APP_CODE = r"""
import os, sys, time, urllib.request
print("pid", os.getpid(), flush=True)
if os.fork() == 0:
    time.sleep(300)
    os._exit(0)
while not open("/proc/self/cgroup").read().strip().endswith(".scope"):
    time.sleep(0.05)
time.sleep(2)
for _ in range(int(sys.argv[2])):
    try:
        print(urllib.request.urlopen(sys.argv[1], timeout=5).read().decode().strip(), flush=True)
    except Exception as e:
        print("error", e, flush=True)
    time.sleep(1)
time.sleep(300)
"""


class App:
    """The application, started by the owner's manager in SOURCE; wrapped: by a shell that stays its parent."""

    def __init__(self, wrapped=False, requests=1):
        self.out = f"/tmp/pnv-move-{os.getpid()}-{time.monotonic_ns()}.out"
        with open(APP, "w") as f:
            f.write(APP_CODE)
        os.chmod(APP, 0o644)
        command = ["python3", "-I", APP, NEUTRAL, str(requests)]
        if wrapped:
            command = ["sh", "-c", " ".join(command) + "; true"]
        sh(f"systemd-run --user -M {USER}@ --quiet --slice=app.slice --unit='{SOURCE}' "
           f"-p CollectMode=inactive-or-failed -p StandardOutput=file:{self.out} -- "
           + " ".join(f"'{c}'" for c in command))
        assert wait_for(lambda: os.path.exists(self.out) and "pid " in open(self.out).read(), timeout=10)
        self.pid = int(open(self.out).read().split()[1])
        self.scope = os.path.join(app_slice(), f"app-pnvmover-{self.pid}.scope")

    def move(self, late=0.0):
        """As systemd does: the scope's directory, then the process into it."""
        os.mkdir(self.scope)
        time.sleep(late)
        with open(os.path.join(self.scope, "cgroup.procs"), "w") as f:
            f.write(str(self.pid))

    def answers(self, n=1):
        assert wait_for(lambda: len(open(self.out).read().splitlines()) > n, timeout=30), open(self.out).read()
        return open(self.out).read().splitlines()[1:n + 1]

    def stop(self):
        subprocess.run(["systemctl", "--user", "-M", f"{USER}@", "stop", SOURCE], capture_output=True)
        subprocess.run(["kill", "-9", str(self.pid)], capture_output=True)
        if os.path.isdir(self.scope):
            assert wait_for(lambda: not open(os.path.join(self.scope, "cgroup.procs")).read().strip(), timeout=10)
            os.rmdir(self.scope)
        subprocess.run(["rm", "-f", self.out], capture_output=True)


@pytest.fixture
def app():
    apps = []

    def start(**kw):
        apps.append(App(**kw))
        return apps[-1]
    yield start
    for a in apps:
        a.stop()


def forced_up(name, **data):
    uuid = forced(name, mode="blocked", **data)
    with lists_mirror():
        since = routing_up(name, uuid, "blocked")
    return uuid, since


def through(answer):
    return "direct site" in answer and DIRECT_ANY not in answer


@pytest.mark.parametrize("late", [0.0, 0.3], ids=["moved-at-once", "moved-late"])
def test_a_moved_scope_is_forced(names, app, late):
    app_slice()
    names.append("pnv-m-f")
    uuid, since = forced_up("pnv-m-f")
    a = app()
    cap = Uplink()
    a.move(late)
    answer = a.answers()[0]
    far, lines = cap.stop()
    assert through(answer), answer
    assert not far, lines
    assert f"app-pnvmover-{a.pid}.scope came from {SOURCE}, through the VPN" in journal(since,
                                                                                      "GLIB_DOMAIN=plasma-nm-vpn")


@pytest.mark.parametrize("wrapped", [False, True], ids=["main", "launched-in-turn"])
def test_forced_whatever_launched_it(names, app, wrapped):
    """A process the unit's own process launched in turn (a browser opened from a forced messenger) is forced too."""
    app_slice()
    names.append("pnv-m-w")
    forced_up("pnv-m-w")
    a = app(wrapped=wrapped)
    a.move()
    assert through(a.answers()[0])


@pytest.mark.parametrize("wrapped", [False, True], ids=["main", "launched-in-turn"])
def test_direct_only_for_the_unit_s_own_process(names, app, wrapped):
    """Direct only for the process the manager started for the unit (the owner's rule, 12.10): one it launched in turn
    follows the mode, here the tunnel."""
    app_slice()
    names.append("pnv-m-d")
    uuid = owned("pnv-m-d", "hysteria2")
    since = up("pnv-m-d", uuid)
    assert wait_for(lambda: "applications: following" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    a = app(wrapped=wrapped)
    a.move()
    answer = a.answers()[0]
    if wrapped:
        assert "direct site, you are" in answer and DIRECT not in answer, answer
        assert "not its own process: by its name" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn")
    else:
        assert DIRECT in answer, answer


def test_forced_wins_over_a_direct_name(names, app):
    """The scope's own name is listed direct; it came from a forced unit: forced."""
    app_slice()
    names.append("pnv-m-w2")
    forced_up("pnv-m-w2", **{"direct-apps": "pnvmover"})
    a = app()
    a.move()
    assert through(a.answers()[0])


@pytest.mark.test_build
def test_without_an_origin_by_its_name(names, app):
    """The negative control (the test hook finds no origin): the scope is classified by its name and follows the mode;
    the leak the move rule closes shows."""
    app_slice()
    names.append("pnv-m-n")
    forced_up("pnv-m-n", **{"pnv-test-hook": "apps-no-origin"})
    a = app()
    cap = Uplink()
    a.move()
    answer = a.answers()[0]
    far, _ = cap.stop()
    assert DIRECT_ANY in answer, answer
    assert far


def test_the_next_session_knows_it(names, app):
    """The application keeps running across a reconnect: the next session's watcher finds the scope's origin by the
    children the process left in the unit."""
    app_slice()
    names.append("pnv-m-n2")
    forced_up("pnv-m-n2")
    a = app(requests=60)
    a.move()
    assert through(a.answers()[0])
    sh("nmcli connection down pnv-m-n2")
    uuid, since = forced_up("pnv-m-n2")
    assert wait_for(lambda: f"app-pnvmover-{a.pid}.scope came from {SOURCE}" in journal(
        since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    n = len(open(a.out).read().splitlines())
    cap = Uplink()
    time.sleep(4)
    far, lines = cap.stop()
    last = open(a.out).read().splitlines()[n:]
    assert last and all(through(x) for x in last), last
    assert not far, lines


# The alias table (schema.c), the fallback by name: a process moved into the scope from outside any unit.
FORCED_ALIASES = [("opera", "app-org.chromium.Chromium-4721.scope", True),
                  ("signal-desktop", "app-signal-4722.scope", True),
                  ("google-chrome", "app-com.google.Chrome-4723.scope", True),
                  ("vivaldi-stable", "app-com.vivaldi.Vivaldi-4724.scope", True),
                  ("firefox-esr", "app-org.chromium.Chromium-4725.scope", False)]


@pytest.mark.parametrize("listed,scope,taken", FORCED_ALIASES, ids=[f"{a[0]}" + ("" if a[2] else "-negative")
                                                                    for a in FORCED_ALIASES])
def test_a_forced_alias(names, listed, scope, taken):
    from test_66_forced import run_in
    path = app_slice()
    names.append("pnv-m-a")
    forced_up("pnv-m-a", proxied_apps=listed, schema="6")
    out = run_in(os.path.join(path, scope), NEUTRAL)
    assert through(out) if taken else DIRECT_ANY in out, out


@pytest.mark.parametrize("listed,scope,taken", [("google-chrome", "app-com.google.Chrome-4731.scope", True),
                                                ("opera", "app-org.chromium.Chromium-4732.scope", False),
                                                ("signal-desktop", "app-signal-4733.scope", False)],
                         ids=["own-name", "shared-name", "signal"])
def test_a_direct_alias_only_by_its_own_name(names, listed, scope, taken):
    """A direct list takes an application's own scope name, never a shared one (0.5.1): there the process follows the
    mode, here the tunnel."""
    from test_66_apps import run_in
    path = app_slice()
    names.append("pnv-m-da")
    uuid = owned("pnv-m-da", "hysteria2", direct_apps=listed)
    since = up("pnv-m-da", uuid)
    assert wait_for(lambda: "applications: following" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    out = run_in(os.path.join(path, scope), NEUTRAL)
    assert DIRECT in out if taken else ("direct site, you are" in out and DIRECT not in out), out


def test_two_ids_sharing_an_alias(names):
    """Opera forced and Chromium direct: Chromium's own unit goes directly, the scope both move into is forced."""
    from test_66_apps import run_in as direct_run_in
    from test_66_forced import run_in
    path = app_slice()
    names.append("pnv-m-two")
    forced_up("pnv-m-two", proxied_apps="opera", schema="6", **{"direct-apps": "chromium"})
    assert DIRECT_ANY in direct_run_in(os.path.join(path, "app-chromium@pnvtwo.service"), NEUTRAL)
    assert through(run_in(os.path.join(path, "app-org.chromium.Chromium-4741.scope"), NEUTRAL))
