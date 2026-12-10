# The subscriptions' fetch (9.18): plasma-nm-vpn-fetch on its socket, asked by an ordinary user, against the bench's
# panel (stand/panel). Through a tunnel whenever one is up, directly only when none is; HTTPS to public hosts only;
# the caller's headers never to another origin; the URL never in the journal.
import json
import subprocess

import pytest

from conftest import sh
from helpers import cursor, journal, wait_for
from test_32_network import hy2
from test_60_killswitch import daemon_of, kill_switch, names, succeeded, units  # noqa: F401
from test_61_routing import up

pytestmark = pytest.mark.apps

SOCKET = "/run/plasma-nm-vpn-fetch.sock"
CLIENT = r"""
import json, socket, sys
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.sendall(sys.stdin.buffer.read() + b"\n")
data = b""
while chunk := s.recv(65536):
    data += chunk
line, _, body = data.partition(b"\n")
answer = json.loads(line)
answer["body"] = body.decode(errors="replace")
print(json.dumps(answer))
"""


@pytest.fixture(autouse=True, scope="module")
def socket_unit():
    sh("systemctl daemon-reload && systemctl start plasma-nm-vpn-fetch.socket")


def ask(url, headers=(), user="pnv"):
    request = json.dumps({"url": url, "headers": [list(h) for h in headers]})
    # On stdin: sudo logs its command line, and the URL is a secret.
    r = subprocess.run(["sudo", "-u", user, "python3", "-I", "-c", CLIENT, SOCKET], input=request, capture_output=True,
                       text=True, timeout=60)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout)


def panel_log(since):
    return sh(f"cat /run/pnv-stand/panel.log | tail -n +{since}")


def log_lines():
    return int(sh("wc -l < /run/pnv-stand/panel.log").strip()) + 1


def test_directly_without_a_tunnel():
    start = log_lines()
    a = ask("https://panel.stand.test/sub/good")
    assert a["status"] == 200 and a["path"] == "direct", a
    assert a["headers"]["profile-update-interval"] == "6"
    assert a["headers"]["profile-update-url"] == "https://elsewhere.example/sub/x"
    assert "from 192.0.2.2:" in panel_log(start)


def test_through_the_tunnel_only(names):
    """With a session up the fetch takes it, to the panel's tunnel-only address, and never goes direct."""
    names.append("pnv-f-tun")
    uuid = hy2("pnv-f-tun", data={"schema": "3"})
    up("pnv-f-tun", uuid)
    start = log_lines()
    a = ask("https://panel.stand.test/sub/good", [("User-Agent", "sing-box 1.14")])
    assert a["status"] == 200 and a["path"] == "tunnel", a
    assert json.loads(a["body"])["outbounds"][0]["type"] == "trojan"
    # The server's side asked, never the client's own address.
    log = panel_log(start)
    assert "GET /sub/good" in log and "from 192.0.2.2:" not in log, log


def test_formats_by_user_agent():
    links = ask("https://panel.stand.test/sub/good")["body"]
    yaml = ask("https://panel.stand.test/sub/good", [("User-Agent", "clash.meta/1.19")])["body"]
    assert "://" not in links and yaml.startswith("proxies:")


def test_hwid():
    """A panel with a device limit answers 404 without an HWID: the updater explains it and offers to turn it on."""
    missing = ask("https://panel.stand.test/sub/hwid")
    assert missing["status"] == 404 and missing["headers"]["x-hwid-not-supported"] == "true", missing
    given = ask("https://panel.stand.test/sub/hwid", [("x-hwid", "a1b2c3"), ("x-device-os", "Linux")])
    assert given["status"] == 200 and given["headers"]["x-hwid-active"] == "true", given


def test_headers_stay_with_their_origin():
    a = ask("https://panel.stand.test/to-other", [("x-hwid", "a1b2c3"), ("User-Agent", "token-agent/1")])
    echoed = json.loads(a["body"])
    assert a["status"] == 200 and echoed["host"] == "other.panel.stand.test"
    assert "x-hwid" not in echoed and "token-agent" not in echoed["user-agent"], echoed


@pytest.mark.parametrize("url,headers,reason", [
    ("http://panel.stand.test/sub/good", (), "refused"),
    ("https://127.0.0.1/", (), "refused"),
    ("https://panel.stand.test/to-private", (), "refused"),
    ("https://panel.stand.test/big", (), "too-large"),
    ("https://panel.stand.test/sub/good", (("Cookie", "x"),), "request"),
    ("https://panel.stand.test/sub/good", (("x-hwid", "a\nb"),), "request"),
])
def test_refused(url, headers, reason):
    a = ask(url, headers)
    assert a.get("reason") == reason, a


def test_blocked_without_a_tunnel(names):
    """Under a kill switch block with no session up there is no way out: the updater offers to clear the block."""
    names.append("pnv-f-block")
    uuid = hy2("pnv-f-block", data={"schema": "3", "kill-switch": "yes"})
    up("pnv-f-block", uuid)
    sh(f"kill -9 {daemon_of(uuid)}")
    assert wait_for(lambda: not units(uuid), timeout=20) and kill_switch(uuid)
    try:
        assert ask("https://panel.stand.test/sub/good").get("reason") == "blocked"
    finally:
        sh(f"plasma-nm-vpn-guard --clear {uuid}")


def test_the_url_is_never_logged():
    since = cursor()
    ask("https://panel.stand.test/sub/secret-token-123")
    log = journal(since)
    assert "fetched directly: status" in log
    assert "secret-token-123" not in log
