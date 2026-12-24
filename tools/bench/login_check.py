#!/usr/bin/env python3
"""Login check of a bench node against the real firmware: net console (2323) and, with --kiss, KISS (8001).

    python3 tools/bench/login_check.py --host 192.0.2.10 --call DK5EN-1 [--kiss]

Wrong, short, long and non-hex answers must be refused, the right one accepted (upper-case hex and both line ends
too). No host test runs the compare itself. The node needs a password, for --kiss also "--kiss auth on". The password
comes from tools/mc_console.py (MC_PW_<CALL> in .env) and is never printed. A running console session is replaced.
"""

from __future__ import annotations

import argparse
import hashlib
import hmac
import socket
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import mc_console  # noqa: E402

KISS_PORT = 8001


def answers(good: str) -> list[tuple[str, str, bool]]:
    """(case, line to send, must be accepted) for the right answer `good` (64 hex digits)."""
    flipped = good[:-1] + ("0" if good[-1] != "0" else "1")
    return [
        ("wrong last digit", flipped + "\n", False),
        ("wrong first digit", ("0" if good[0] != "0" else "1") + good[1:] + "\n", False),
        ("empty", "\n", False),
        ("one byte short", good[:62] + "\n", False),
        ("one digit short", good[:63] + "\n", False),
        ("not hex", "z" * 64 + "\n", False),
        ("last pair not hex", good[:62] + "zz\n", False),
        ("right", good + "\n", True),
        ("right, upper case", good.upper() + "\n", True),
        ("right, CR LF", good + "\r\n", True),
    ]


def attempt(host: str, port: int, key: bytes, case: int, timeout: float = 8.0) -> tuple[str, bool, bool, str]:
    """One connection with answer number `case`; returns (case, expected, accepted, first reply line)."""
    with socket.create_connection((host, port), timeout) as s:
        s.settimeout(timeout)
        line = b""
        while not line.endswith(b"\n"):
            c = s.recv(1)
            if not c:
                raise ConnectionError("closed before the nonce")
            line += c
        if not line.startswith(b"NONCE: "):
            raise ConnectionError(f"no nonce (node without a password?): {line[:20]!r}")
        nonce = bytes.fromhex(line[7:].strip().decode())
        name, send, expect = answers(hmac.new(key, nonce, hashlib.sha256).hexdigest())[case]
        s.sendall(send.encode())
        reply = b""
        try:
            while b"\n" not in reply:
                d = s.recv(64)
                if not d:
                    break
                reply += d
        except (TimeoutError, ConnectionResetError):
            pass
    first = reply.split(b"\r\n")[0].decode("latin-1")
    return name, expect, first == "OK", first


def run(host: str, port: int, key: bytes, label: str) -> int:
    bad = 0
    for i in range(len(answers("0" * 64))):
        name, expect, got, first = attempt(host, port, key, i)
        ok = got == expect and (expect or first == "FAIL")
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {label:8} {name:20} -> {first or '(closed)'}")
        time.sleep(1.0)
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", required=True)
    ap.add_argument("--call", required=True)
    ap.add_argument("--kiss", action="store_true", help="check the KISS port too")
    a = ap.parse_args()
    if a.call.upper() == "DK5EN-98":
        ap.error("DK5EN-98 is the production gateway")
    password = mc_console.password_for(a.call)
    if not password:
        ap.error(f"no password for {a.call} in .env")
    key = mc_console._fw_key(password)
    bad = run(a.host, mc_console.PORT, key, "console")
    if a.kiss:
        bad += run(a.host, KISS_PORT, key, "kiss")
    print("PASS" if bad == 0 else f"{bad} case(s) failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
