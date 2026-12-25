"""Tests for tools/bench/applink_client.py against a local fake AppLink node."""

from __future__ import annotations

import argparse
import base64
import hashlib
import hmac
import importlib.util
import io
import json
import socket
import struct
import threading
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("applink_client",
                                              ROOT / "tools" / "bench" / "applink_client.py")
assert spec and spec.loader
ac = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ac)

NONCE = bytes(range(16))
FRAME_A = bytes([0x40, 0x3A]) + b"DK5EN-1>*:hi" + b"\x00\x00"
FRAME_B = bytes([0x44]) + b'D{"TYP":"DI","x":1}' + b"\x00\x00"


def _frame(opcode: int, payload: bytes) -> bytes:
    assert len(payload) < 126
    return bytes([0x80 | opcode, len(payload)]) + payload


class FakeNode(threading.Thread):
    """Contract node side, one connection. mode: ok | lock | disabled | v2bye."""

    def __init__(self, password: str = "secret", mode: str = "ok") -> None:
        super().__init__(daemon=True)
        self.password = password
        self.mode = mode
        self.srv = socket.socket()
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(1)
        self.port = self.srv.getsockname()[1]
        self.buf = b""
        self.got_binary: list[bytes] = []
        self.hb_answers = 0
        self.close_code: int | None = None
        self.subprotocol = ""
        self.script: list[tuple[int, bytes]] | None = None  # replaces FRAME_A/B when set
        self.caps = ""

    def _need(self, n: int) -> bytes:
        while len(self.buf) < n:
            chunk = self.conn.recv(4096)
            if not chunk:
                raise EOFError
            self.buf += chunk
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def _read(self) -> tuple[int, bytes]:
        b0, b1 = self._need(2)
        n = b1 & 0x7F
        assert b1 & 0x80, "client frames must be masked"
        if n == 126:
            (n,) = struct.unpack(">H", self._need(2))
        mask = self._need(4)
        data = bytes(b ^ mask[i % 4] for i, b in enumerate(self._need(n)))
        return b0 & 0x0F, data

    def _close(self, code: int) -> None:
        self.conn.sendall(_frame(0x8, struct.pack(">H", code)))

    def run(self) -> None:
        self.srv.settimeout(10)
        try:
            self.conn, _ = self.srv.accept()
            self.conn.settimeout(10)
            while b"\r\n\r\n" not in self.buf:
                self.buf += self.conn.recv(4096)
            head, _, self.buf = self.buf.partition(b"\r\n\r\n")
            hdr = {ln.split(":", 1)[0].strip().lower(): ln.split(":", 1)[1].strip()
                   for ln in head.decode().split("\r\n")[1:]}
            self.subprotocol = hdr["sec-websocket-protocol"]
            accept = base64.b64encode(hashlib.sha1(
                (hdr["sec-websocket-key"] + ac.WS_GUID).encode()).digest()).decode()
            self.conn.sendall(
                ("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                 f"Connection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n"
                 f"Sec-WebSocket-Protocol: {ac.SUBPROTOCOL}\r\n\r\n").encode())
            if self.mode == "disabled":
                self._close(4403)
                return
            chal = {"t": "chal", "v": 2 if self.mode == "v2bye" else 1, "nonce": NONCE.hex(), "call": "DK5EN-1",
                    "fw": "4.35a.11.21", "hw": "HELTEC_V3"}
            self.conn.sendall(_frame(0x1, json.dumps(chal).encode()))
            _, auth = self._read()
            mac = json.loads(auth)["mac"]
            want = hmac.new(self.password.encode(), ac.MAC_PREFIX + NONCE,
                            hashlib.sha256).hexdigest()
            if not hmac.compare_digest(mac, want):
                self.conn.sendall(_frame(0x1, b'{"t":"err","code":"auth"}'))
                self._close(4429 if self.mode == "lock" else 4401)
                return
            ok = b'{"t":"ok","mtu":257}'
            if self.mode == "v2bye":
                ok = b'{"t":"ok","mtu":257,"caps":["resume","sw"],"boot":7}'
            if self.caps:
                ok = b'{"t":"ok","mtu":257,"caps":[' + self.caps.encode() + b'],"boot":7}'
            self.conn.sendall(_frame(0x1, ok))
            self.conn.sendall(_frame(0x1, b'{"t":"hb"}'))
            while True:  # the client sends its binary frames first, then answers the hb
                op, data = self._read()
                if op == 0x1 and json.loads(data).get("t") == "hb":
                    self.hb_answers += 1
                    break
                self.got_binary.append(data)
            if self.mode == "v2bye":
                self.conn.sendall(_frame(
                    0x1, b'{"t":"bye","reason":"takeover","back":30,"by":"DK5EN-2",'
                         b'"ip":"192.0.2.7"}'))
                self._close(4409)
                return
            for op, data in self.script or [(0x2, FRAME_A), (0x2, FRAME_B)]:
                self.conn.sendall(_frame(op, data))
            self._close(1000)
            self.conn.settimeout(1)
            try:
                while True:
                    op, data = self._read()
                    if op == 0x2:
                        self.got_binary.append(data)
            except (EOFError, OSError):
                pass
        except (EOFError, OSError, AssertionError):
            pass
        finally:
            self.srv.close()


def _args(port: int, **kw) -> argparse.Namespace:
    base = dict(host="127.0.0.1", port=port, hello=False, pin_hash=False, pin_env="X",
                time=False, cmd=[], capture=3.0, out=None, json=False,
                resume_state=None)
    base.update(kw)
    return argparse.Namespace(**base)


def _run(password: str = "secret", node_mode: str = "ok", node_pw: str = "secret",
         **kw) -> tuple[int, str, FakeNode]:
    node = FakeNode(node_pw, node_mode)
    node.start()
    buf = io.StringIO()
    code = ac.run(_args(node.port, **kw), password, out=buf)
    node.join(5)
    return code, buf.getvalue(), node


def test_mac_vector() -> None:
    assert ac.compute_mac("secret", NONCE) == \
        "d9682ef87ae8fab2245f1e213ad150c0c66f4d4eeae96883339c22f3f1e9a4c0"


def test_trailing_spaces_stripped() -> None:
    assert ac.compute_mac("secret   ", NONCE) == ac.compute_mac("secret", NONCE)


def test_frame_builders() -> None:
    assert ac.build_hello() == bytes([4, 0x10, 0x20, 0x30])
    assert ac.build_time(1767225600) == bytes([6, 0x20]) + struct.pack("<i", 1767225600)
    assert ac.build_cmd("--info") == bytes([8, 0xA0]) + b"--info"
    assert len(ac.build_hello("123456")) == 36


def test_decode() -> None:
    assert "DK5EN-1>*:hi" in ac.decode_frame(FRAME_A)
    assert ac.decode_frame(FRAME_B).endswith('{"TYP":"DI","x":1}')


def test_happy_path_capture(tmp_path: Path) -> None:
    out = tmp_path / "cap.bin"
    code, text, node = _run(out=str(out), hello=True)
    assert code == 0
    assert "call=DK5EN-1 fw=4.35a.11.21 hw=HELTEC_V3" in text
    assert "mtu=257" in text
    assert FRAME_A.hex() in text and FRAME_B.hex() in text
    assert "DK5EN-1>*:hi" in text and '{"TYP":"DI","x":1}' in text
    assert node.subprotocol == ac.SUBPROTOCOL
    blob = out.read_bytes()
    expected = b"".join(struct.pack("<H", len(f)) + f for f in (FRAME_A, FRAME_B))
    assert blob == expected
    rows = Path(str(out) + ".txt").read_text().splitlines()
    assert len(rows) == 2 and rows[0].endswith(FRAME_A.hex())
    assert node.hb_answers == 1 and node.got_binary == [ac.build_hello()]


def test_heartbeat_answered() -> None:
    code, _, node = _run()
    assert code == 0
    assert node.hb_answers == 1


def test_commands_sent() -> None:
    code, _, node = _run(cmd=["--info"], time=True, hello=True)
    assert code == 0
    assert node.hb_answers == 1
    assert len(node.got_binary) == 3
    assert node.got_binary[0] == ac.build_hello()
    assert node.got_binary[1][:2] == bytes([6, 0x20])
    assert node.got_binary[2] == ac.build_cmd("--info")


def test_wrong_password_exit_2() -> None:
    code, text, _ = _run(password="wrong")
    assert code == 2
    assert "4401" in text


def test_lockout_exit_3() -> None:
    code, text, _ = _run(password="wrong", node_mode="lock")
    assert code == 3
    assert "4429" in text


def test_disabled_exit_4() -> None:
    code, text, _ = _run(node_mode="disabled")
    assert code == 4
    assert "4403" in text


def test_trailing_space_password_logs_in() -> None:
    code, text, _ = _run(password="secret  ")
    assert code == 0
    assert "login ok" in text


def test_json_output() -> None:
    code, text, _ = _run(json=True)
    assert code == 0
    rx = [json.loads(ln) for ln in text.splitlines() if ln.startswith("{")]
    assert [r["hex"] for r in rx if r["dir"] == "rx"] == [FRAME_A.hex(), FRAME_B.hex()]


def test_parse_ok_caps_and_boot() -> None:
    ok = ac.parse_ok({"t": "ok", "mtu": 257, "caps": ["resume", "sw"], "boot": 3})
    assert ok["caps"] == ["resume", "sw"] and ok["boot"] == 3
    old = ac.parse_ok({"t": "ok", "mtu": 257})
    assert old["caps"] == [] and old["boot"] is None
    odd = ac.parse_ok({"caps": "x", "boot": "3"})
    assert odd["caps"] == [] and odd["boot"] is None


def test_chal_any_minor_accepted_zero_rejected() -> None:
    assert ac.parse_chal({"v": 1})["v"] == 1
    assert ac.parse_chal({"v": 2})["v"] == 2
    assert ac.parse_chal({"v": 3})["v"] == 3  # contract 9: newer minor, same major
    assert ac.parse_chal({})["v"] == 1
    with pytest.raises(ac.AppLinkError):
        ac.parse_chal({"v": 0})


def test_parse_bye_optional_fields() -> None:
    assert ac.parse_bye({"t": "bye", "reason": "idle"}) == {
        "reason": "idle", "back": None, "by": None, "ip": None}
    full = ac.parse_bye({"reason": "takeover", "back": 30, "by": "DK5EN-2", "ip": "192.0.2.7"})
    assert full == {"reason": "takeover", "back": 30, "by": "DK5EN-2", "ip": "192.0.2.7"}


def test_decode_phone_json_al_and_sw() -> None:
    sw = bytes([0x44]) + b'D{"TYP":"SW","AL":1,"ALPW":0}' + b"\x00\x00"
    al = bytes([0x44]) + b'D{"TYP":"AL","ON":1,"IP":"192.0.2.9","PORT":8002,"PW":1,"SES":2}\x00'
    assert ac.decode_phone_json(sw) == {"TYP": "SW", "AL": 1, "ALPW": 0}
    got = ac.decode_phone_json(al)
    assert got and got["IP"] == "192.0.2.9" and got["PORT"] == 8002 and got["SES"] == 2
    assert ac.decode_phone_json(FRAME_B) is None          # other TYP
    assert ac.decode_phone_json(FRAME_A) is None          # not 0x44
    assert ac.decode_phone_json(b"") is None
    assert ac.decode_phone_json(bytes([0x44]) + b"D{broken\x00") is None


def test_v2_session_ok_fields_and_bye_on_close() -> None:
    code, text, _ = _run(node_mode="v2bye")
    assert "caps=resume,sw boot=7" in text
    assert "closed by node: 4409" in text
    assert "'reason': 'takeover'" in text and "'back': 30" in text
    assert "'by': 'DK5EN-2'" in text and "'ip': '192.0.2.7'" in text
    assert code == 5


def test_closed_carries_bye() -> None:
    node = FakeNode("secret", "v2bye")
    node.start()
    ws = ac.WsClient("127.0.0.1", node.port)
    ac.login(ws, "secret", io.StringIO())
    with pytest.raises(ac.Closed) as ei:
        for _ in range(10):
            ws.recv(2.0)
            ws.send_text('{"t":"hb"}')
    assert ei.value.bye and ei.value.bye["reason"] == "takeover" and ei.value.bye["back"] == 30
    node.join(5)


# ---------------------------------------------------------------- resume


def _sq(n: int) -> tuple[int, bytes]:
    return 0x1, json.dumps({"t": "sq", "n": n}, separators=(",", ":")).encode()


def _gap(a: int, b: int) -> tuple[int, bytes]:
    return 0x1, json.dumps({"t": "gap", "from": a, "to": b}, separators=(",", ":")).encode()


def _data(tag: int) -> tuple[int, bytes]:
    return 0x2, bytes([0x40, 0x3A]) + f"m{tag}".encode() + b"\x00\x00"


def _resume_run(tmp_path: Path, script, state: dict | None = None, caps: str = '"resume"',
                **kw) -> tuple[int, str, FakeNode, Path]:
    path = tmp_path / "state.json"
    if state is not None:
        path.write_text(json.dumps(state))
    node = FakeNode("secret", "ok")
    node.script, node.caps = script, caps
    node.start()
    buf = io.StringIO()
    code = ac.run(_args(node.port, resume_state=str(path), **kw), "secret", out=buf)
    node.join(5)
    return code, buf.getvalue(), node, path


def test_resume_sent_before_hello_with_stored_values(tmp_path: Path) -> None:
    _, text, node, _ = _resume_run(tmp_path, [], {"boot": 7, "last": 41}, hello=True)
    assert node.got_binary[0] == b'{"t":"resume","boot":7,"last":41}'
    assert node.got_binary[1] == ac.build_hello()
    assert "resume sent: boot=7 last=41" in text


def test_resume_zero_when_state_file_missing(tmp_path: Path) -> None:
    _, _, node, _ = _resume_run(tmp_path, [], None)
    assert node.got_binary[0] == b'{"t":"resume","boot":0,"last":0}'


def test_resume_not_sent_without_cap_or_option(tmp_path: Path) -> None:
    _, text, node, path = _resume_run(tmp_path, [], {"boot": 7, "last": 3}, caps='"sw"')
    assert node.got_binary == [] and "resume" not in text
    code, text, node = _run(hello=True)  # no option at all
    assert node.got_binary == [ac.build_hello()] and "resume" not in text


def test_resume_sq_associates_with_next_binary_and_dedups(tmp_path: Path) -> None:
    script = [_sq(5), _data(5), _sq(6), _data(6), _sq(6), _data(6), _data(99)]
    _, text, _, path = _resume_run(tmp_path, script, {"boot": 7, "last": 4})
    assert text.count("m5") == 1 and text.count("m6") == 1 and "m99" in text
    assert "tagged=3 duplicates=1 gaps=0 holes=0 boot=7 last=6" in text
    assert json.loads(path.read_text()) == {"boot": 7, "last": 6}


def test_resume_gap_accounting_advances_last(tmp_path: Path) -> None:
    script = [_gap(5, 9), _sq(10), _data(10)]
    _, text, _, path = _resume_run(tmp_path, script, {"boot": 7, "last": 4})
    assert "gaps=5 holes=0" in text and "last=10" in text
    assert json.loads(path.read_text())["last"] == 10


def test_resume_hole_keeps_last(tmp_path: Path) -> None:
    script = [_sq(5), _data(5), _sq(8), _data(8), _sq(9), _data(9)]
    _, text, _, path = _resume_run(tmp_path, script, {"boot": 7, "last": 4})
    assert "holes=2" in text and "last=5" in text and "HOLE 6..7" in text
    assert "m8" in text and "m9" in text  # still delivered
    assert json.loads(path.read_text()) == {"boot": 7, "last": 5}


def test_resume_late_fill_of_hole_advances(tmp_path: Path) -> None:
    t = ac.ResumeTracker()
    for n in (1, 3):
        t.on_text({"t": "sq", "n": n})
        assert t.on_binary()
    assert t.last == 1 and t.holes == 1
    t.on_text({"t": "sq", "n": 2})
    assert t.on_binary() and t.last == 3


def test_resume_boot_change_accepted(tmp_path: Path) -> None:
    script = [_sq(1), _data(1)]
    _, text, node, path = _resume_run(tmp_path, script, {"boot": 3, "last": 50})
    assert node.got_binary[0] == b'{"t":"resume","boot":3,"last":50}'
    assert "m1" in text and "duplicates=0" in text
    assert json.loads(path.read_text()) == {"boot": 7, "last": 1}


def test_state_file_roundtrip_and_atomic(tmp_path: Path, monkeypatch) -> None:
    path = str(tmp_path / "s.json")
    assert ac.load_resume_state(path) == (0, 0)
    ac.save_resume_state(path, 9, 12)
    assert ac.load_resume_state(path) == (9, 12)
    assert not (tmp_path / "s.json.tmp").exists()
    calls: list[tuple[str, str]] = []
    real = ac.os.replace
    monkeypatch.setattr(ac.os, "replace", lambda a, b: (calls.append((a, b)), real(a, b)))
    ac.save_resume_state(path, 9, 13)
    assert calls == [(path + ".tmp", path)]
    (tmp_path / "bad.json").write_text("{nope")
    assert ac.load_resume_state(str(tmp_path / "bad.json")) == (0, 0)
