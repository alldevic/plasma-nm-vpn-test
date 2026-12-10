# Flatpak in the applications lists (12.12, design.md, "Decided for 0.6.0", "The Flatpak entry"): flatpak:<app id>
# matches the scopes Flatpak runs the application and its zypak sandboxes in, app-flatpak-<app id>-<instance>.scope,
# exactly, the instance digits only; schema 6. Emulated as test_66_apps emulates units (the CI image has no Flatpak).
# flatpak-spawn --host's commands, in Flatpak's session helper, are forced with a forced Flatpak entry and never go
# directly. The oracle is the uplink.
import os
import subprocess

import pytest

from conftest import sh
from helpers import journal, wait_for
from test_60_killswitch import names  # noqa: F401
from test_61_routing import DIRECT, Uplink, up
from test_66_apps import NEUTRAL, USER, app_slice, owned
from test_66_forced import DIRECT_ANY
from test_67_move import forced_up, through

pytestmark = [pytest.mark.routing, pytest.mark.test_build]

TOOL = "flatpak:org.pnv.Tool"
SCOPES = {"app-flatpak-org.pnv.Tool-3580293683.scope": True, "app-flatpak-org.pnv.Tool-12.scope": True,
          "app-flatpak-org.pnv.Tool-3-77.scope": False, "app-flatpak-org.pnv.Toolbox-12.scope": False,
          "app-org.pnv.Tool-4751.scope": False}
HELPER = "flatpak-session-helper.service"


@pytest.mark.parametrize("scope,taken", list(SCOPES.items()), ids=list(SCOPES))
def test_a_forced_flatpak(names, scope, taken):
    from test_66_forced import run_in
    path = app_slice()
    names.append("pnv-fp-f")
    forced_up("pnv-fp-f", proxied_apps=TOOL, schema="6")
    out = run_in(os.path.join(path, scope), NEUTRAL)
    assert through(out) if taken else DIRECT_ANY in out, out


@pytest.mark.parametrize("scope,taken", list(SCOPES.items()), ids=list(SCOPES))
def test_a_direct_flatpak(names, scope, taken):
    from test_66_apps import run_in
    path = app_slice()
    names.append("pnv-fp-d")
    uuid = owned("pnv-fp-d", "hysteria2", direct_apps=TOOL, schema="6")
    since = up("pnv-fp-d", uuid)
    assert wait_for(lambda: "applications: following" in journal(since, "GLIB_DOMAIN=plasma-nm-vpn"), timeout=10)
    cap = Uplink()
    out = run_in(os.path.join(path, scope), NEUTRAL)
    far, lines = cap.stop()
    if taken:
        assert DIRECT in out, out
    else:
        assert "direct site, you are" in out and DIRECT not in out, out
        assert not far, lines


def test_the_session_helper_is_forced_never_direct(names):
    """flatpak-spawn --host runs its commands in Flatpak's session helper: forced with a forced Flatpak entry; with a
    direct one it follows the mode."""
    from test_66_apps import run_in as direct_run_in
    from test_66_forced import run_in
    path = app_slice()
    helper = os.path.join(path, HELPER)
    # Flatpak's own helper, where it runs, comes back on its next call.
    subprocess.run(["systemctl", "--user", "-M", f"{USER}@", "stop", HELPER], capture_output=True)
    if not wait_for(lambda: not os.path.isdir(helper), timeout=10):
        pytest.skip("Flatpak's own session helper runs here")
    names += ["pnv-fp-h", "pnv-fp-hd"]
    forced_up("pnv-fp-h", proxied_apps=TOOL, schema="6")
    assert through(run_in(helper, NEUTRAL))
    sh("nmcli connection down pnv-fp-h")
    uuid = owned("pnv-fp-hd", "hysteria2", direct_apps=TOOL, schema="6")
    up("pnv-fp-hd", uuid)
    out = direct_run_in(helper, NEUTRAL)
    assert "direct site, you are" in out and DIRECT not in out, out
