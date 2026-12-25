"""webflash.py upload over HTTP: Expect: 100-continue, refusal before the body, proxy route.

2026-12-11: two OTA uploads to DK5EN-98 (classic ESP32 safeboot) went through the shell's HTTP proxy
(an IP target is not exempted by a CIDR no_proxy entry) and failed with a bare "HTTP 502"; the node's own
answer never arrived and the old app was already overwritten. The upload now asks with Expect first, so
a refusal arrives with its reason before any byte of the image, and every non-200 names the route.

Local loopback servers only; no node, no real proxy.
"""
from __future__ import annotations

import socket
import sys
import threading
from pathlib import Path
from typing import Callable

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

import webflash  # noqa: E402


def _read_head(conn: socket.socket) -> tuple[bytes, bytes]:
    buf = b""
    while b"\r\n\r\n" not in buf:
        chunk = conn.recv(4096)
        if not chunk:
            break
        buf += chunk
    head, _, rest = buf.partition(b"\r\n\r\n")
    return head, rest


def _content_length(head: bytes) -> int:
    for ln in head.split(b"\r\n"):
        if ln.lower().startswith(b"content-length:"):
            return int(ln.split(b":", 1)[1])
    return 0


class Server:
    """One-shot loopback HTTP server; `mode` decides how it treats Expect: 100-continue."""

    def __init__(self, mode: str) -> None:
        self.mode = mode
        self.body_bytes = 0
        self.request_line = b""
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(1)
        self.port = self.sock.getsockname()[1]
        threading.Thread(target=self._run, daemon=True).start()

    def _reply(self, conn: socket.socket, status: str, text: bytes) -> None:
        conn.sendall(b"HTTP/1.1 " + status.encode() + b"\r\nServer: fake-safeboot\r\nContent-Length: "
                     + str(len(text)).encode() + b"\r\nConnection: close\r\n\r\n" + text)

    def _run(self) -> None:
        conn, _ = self.sock.accept()
        with conn:
            head, rest = _read_head(conn)
            self.request_line = head.split(b"\r\n", 1)[0]
            n = _content_length(head)
            if self.mode == "refuse":
                self._reply(conn, "400 Bad Request", b"stale_session")
                conn.settimeout(0.5)
                try:
                    while True:
                        chunk = conn.recv(65536)
                        if not chunk:
                            break
                        self.body_bytes += len(chunk)
                except OSError:
                    pass
                self.body_bytes += len(rest)
                return
            if self.mode == "expect":
                conn.sendall(b"HTTP/1.1 100 Continue\r\n\r\n")
            got = len(rest)
            while got < n:
                chunk = conn.recv(65536)
                if not chunk:
                    break
                got += len(chunk)
            self.body_bytes = got
            self._reply(conn, "200 OK", b"OK")


class Proxy:
    """One-shot forward proxy: absolute-form request line in, origin-form to the target; `bad` answers
    502 with an empty body after reading the request, like the failure seen on DK5EN-98."""

    def __init__(self, bad: bool = False) -> None:
        self.bad = bad
        self.seen = b""
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(1)
        self.port = self.sock.getsockname()[1]
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self) -> None:
        conn, _ = self.sock.accept()
        with conn:
            head, rest = _read_head(conn)
            self.seen = head.split(b"\r\n", 1)[0]
            if self.bad:
                conn.sendall(b"HTTP/1.1 502 Bad Gateway\r\nVia: 1.1 fakeproxy\r\nContent-Length: 0\r\n"
                             b"Connection: close\r\n\r\n")
                return
            method, url, ver = self.seen.split(b" ", 2)
            hostport = url.split(b"/")[2]
            path = b"/" + url.split(b"/", 3)[3]
            host, port = hostport.split(b":")
            up = socket.create_connection((host.decode(), int(port)))
            up.sendall(b" ".join((method, path, ver)) + b"\r\n" + head.split(b"\r\n", 1)[1] + b"\r\n\r\n" + rest)

            def pump(a: socket.socket, b: socket.socket) -> None:
                try:
                    while True:
                        d = a.recv(65536)
                        if not d:
                            break
                        b.sendall(d)
                except OSError:
                    pass

            t = threading.Thread(target=pump, args=(conn, up), daemon=True)
            t.start()
            pump(up, conn)
            up.close()


@pytest.fixture
def image(tmp_path: Path) -> Path:
    p = tmp_path / "firmware.bin"
    p.write_bytes(b"\xe9" + bytes(300_000))
    return p


@pytest.fixture
def no_proxy_env(monkeypatch: pytest.MonkeyPatch) -> None:
    # deleting the variables is not enough: urllib on macOS then reads the system proxy settings
    for k in ("http_proxy", "HTTP_PROXY", "https_proxy", "HTTPS_PROXY", "NO_PROXY"):
        monkeypatch.delenv(k, raising=False)
    monkeypatch.setenv("no_proxy", "*")


def _proxy_env(monkeypatch: pytest.MonkeyPatch, port: int) -> None:
    for k in ("https_proxy", "HTTPS_PROXY", "no_proxy", "NO_PROXY", "HTTP_PROXY"):
        monkeypatch.delenv(k, raising=False)
    monkeypatch.setenv("http_proxy", f"http://127.0.0.1:{port}")
    monkeypatch.setenv("no_proxy", "")


def _up(port: int, image: Path, fn: Callable[..., tuple[int, str]] = webflash.upload_multipart) -> tuple[int, str]:
    return fn(f"http://127.0.0.1:{port}/ota/upload", image)


def test_expect_continue_upload_delivers_the_whole_body(no_proxy_env: None, image: Path) -> None:
    srv = Server("expect")
    status, body = _up(srv.port, image)
    assert (status, body) == (200, "OK")
    assert srv.body_bytes > image.stat().st_size


def test_a_refusal_arrives_with_its_reason_before_the_image(no_proxy_env: None, image: Path) -> None:
    srv = Server("refuse")
    status, body = _up(srv.port, image)
    assert status == 400 and body.startswith("stale_session") and "route: direct" in body
    assert srv.body_bytes == 0, "the image went out although the node had refused"


def test_a_server_that_ignores_expect_still_gets_the_body(no_proxy_env: None, image: Path,
                                                          monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(webflash, "EXPECT_WAIT_S", 0.3)
    srv = Server("ignore")
    status, body, _, _ = webflash.upload_multipart_ex(f"http://127.0.0.1:{srv.port}/ota/upload", image,
                                                      expect_wait=0.3)
    assert (status, body) == (200, "OK")
    assert srv.body_bytes > image.stat().st_size


def test_upload_through_a_proxy_works(monkeypatch: pytest.MonkeyPatch, image: Path) -> None:
    srv = Server("expect")
    prx = Proxy()
    _proxy_env(monkeypatch, prx.port)
    status, body = _up(srv.port, image)
    assert (status, body) == (200, "OK")
    assert prx.seen.startswith(f"POST http://127.0.0.1:{srv.port}/ota/upload".encode())


def test_a_refusal_crosses_the_proxy_with_its_reason(monkeypatch: pytest.MonkeyPatch, image: Path) -> None:
    srv = Server("refuse")
    prx = Proxy()
    _proxy_env(monkeypatch, prx.port)
    status, body = _up(srv.port, image)
    assert status == 400 and body.startswith("stale_session")
    assert f"through HTTP proxy http://127.0.0.1:{prx.port}" in body
    assert srv.body_bytes == 0


def test_a_proxy_502_names_the_proxy(monkeypatch: pytest.MonkeyPatch, image: Path) -> None:
    prx = Proxy(bad=True)
    _proxy_env(monkeypatch, prx.port)
    status, body = _up(9, image)
    assert status == 502
    assert f"route: through HTTP proxy http://127.0.0.1:{prx.port}" in body and "via: 1.1 fakeproxy" in body


def test_a_cidr_no_proxy_entry_does_not_exempt_an_ip(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("http_proxy", "http://192.0.2.1:3128")
    monkeypatch.setenv("no_proxy", ".local,192.168.68.0/22")
    assert webflash.proxy_for("http://dk5en-98.local/") is None
    assert webflash.proxy_for("http://192.168.68.65/") == "http://192.0.2.1:3128"
