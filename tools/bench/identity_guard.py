#!/usr/bin/env python3
"""Refuse bench tests on a node that has no valid identity.

Operator rules (2026-09-26, after two bench nodes ran a whole campaign as
XX0XXX without WiFi):

- no test on a node whose callsign is XX0XXX or empty -- such a node never
  transmits, so every TX-side result from it is void;
- the callsign must be the one registered for that node in fleet.json, so no
  two nodes share an SSID;
- bench TX power at most ``max_txpower_dbm`` (2 dBm);
- an ESP32 node needs a WiFi IP, a set clock and the web server -- without
  WiFi there is no NTP and no web server, and the web and clock paths go
  untested. Narrow waiver (operator 2026-11-08, CLK-01 S4): offline_ok=True /
  --offline-ok waives ONLY these three ESP32 checks (reported as "offline waiver");
  callsign, SSID/fleet match and TX power are still enforced.

Library use (harnesses call this before the first test step)::

    from identity_guard import require
    require(info_text, "t-beam-92")          # raises IdentityError

CLI::

    identity_guard.py --node t-beam-92 --host 192.168.68.73   # 2323, password MC_PW_DK5EN_92 from .env
    identity_guard.py --node rak-90 --port /dev/cu.usbmodem1101
    identity_guard.py --node t-beam-92 --info-file info.txt
    identity_guard.py --self-test

Exit status 0 = node fit for tests, 1 = refused (reasons printed), 2 = usage.
stdlib + pyserial (only for --port).
"""

from __future__ import annotations

import argparse
import hashlib
import hmac
import json
import re
import socket
import sys
import threading
import time
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from meshlog_input import classic_view  # noqa: E402
import mc_console  # noqa: E402
FLEET_FILE = HERE / "fleet.json"
TESTDATA = HERE / "testdata" / "identity"

TT_HOSTS = ("89.185.97.35", "44.143.8.141")  # src/gw_servers.cpp, row TT
BENCH_SERVERS = ("TT", "LB")  # MeshCom test server, or a lab server of our own (--gateway lab)
PLACEHOLDER_CALLS = {"XX0XXX", ""}


class IdentityError(RuntimeError):
    """The node is not fit for tests; str() lists every reason."""


@dataclass
class NodeInfo:
    call: str | None
    txpower_dbm: int | None
    webserver: bool | None
    has_ip: bool | None
    ip: str | None
    clock_year: int | None
    clock_source: str | None
    gateway: bool | None = None
    gw_server: str | None = None
    gw_peer: str | None = None
    waived: list[str] = field(default_factory=list)  # checks waived by offline_ok: wifi, web, clock


def parse_info(text: str) -> NodeInfo:
    """Pull the identity fields out of a ``--info`` reply (serial or 2323)."""
    text = text.replace("\r", "")

    def last(pattern: str) -> re.Match[str] | None:
        found = list(re.finditer(pattern, text))
        return found[-1] if found else None

    m_call = last(r"\.\.\.Call: <([^>]*)>")
    m_src = last(r"UTC-OFF [-0-9.]+ \[([^\]]*)\]")
    m_pwr = last(r"TXPWR (-?\d+) dBm")
    m_web = last(r"\.\.\.Webserver\s+(on|off)")
    m_hasip = last(r"\.\.\.hasIpAddress: (yes|no)")
    m_ip = last(r"\.\.\.IP address\s*: ([0-9.]+)")
    m_gw = last(r"/ Gateway\s+(on|off)\b")
    m_srv = last(r"\.\.\.GW server\s*: (\S+)")
    m_peer = last(r"\.\.\.Server\s*: (?:Internet|Hamnet) ([^\s,]+)")
    m_upd = last(r"\.\.\.UPDATE: (\d{4})-")
    return NodeInfo(
        call=m_call.group(1).strip() if m_call else None,
        txpower_dbm=int(m_pwr.group(1)) if m_pwr else None,
        webserver=(m_web.group(1) == "on") if m_web else None,
        has_ip=(m_hasip.group(1) == "yes") if m_hasip else None,
        ip=m_ip.group(1) if m_ip else None,
        clock_year=int(m_upd.group(1)) if m_upd else None,
        clock_source=m_src.group(1) if m_src else None,
        gateway=(m_gw.group(1) == "on") if m_gw else None,
        gw_server=m_srv.group(1) if m_srv else None,
        gw_peer=m_peer.group(1) if m_peer else None,
    )


def load_fleet(path: Path = FLEET_FILE) -> dict:
    return json.loads(path.read_text())


def check(info: NodeInfo, node: str, fleet: dict, offline_ok: bool = False,
          waived: list[str] | None = None) -> list[str]:
    """Every reason why ``node`` must not be tested; empty list = fit.

    ``offline_ok`` waives only the ESP32 wifi/web/clock checks; the names of the
    waived checks that would have refused are appended to ``waived``.
    """
    def wave(name: str, reason: str) -> None:
        if offline_ok:
            if waived is not None:
                waived.append(name)
        else:
            reasons.append(reason)

    reasons: list[str] = []
    entry = fleet["nodes"].get(node)
    if entry is None:
        return [f"node '{node}' is not registered in fleet.json"]

    base = (info.call or "").split("-")[0]
    if info.call is None:
        reasons.append("no '...Call: <...>' line in --info (no reply, or wrong port)")
    elif base in PLACEHOLDER_CALLS:
        reasons.append(f"callsign is the placeholder '{info.call}': the node never transmits")
    elif info.call != entry["call"]:
        reasons.append(f"callsign is {info.call}, fleet.json says {entry['call']} for {node}")

    limit = fleet["max_txpower_dbm"]
    if info.txpower_dbm is None:
        reasons.append("no TXPWR in --info")
    elif info.txpower_dbm > limit:
        reasons.append(f"TX power {info.txpower_dbm} dBm above the bench limit of {limit} dBm")

    # Operator rule 2026-12-18: bench traffic never reaches a live server. The server line is printed only with the gateway role on.
    if info.gateway and info.gw_server not in BENCH_SERVERS:
        reasons.append(f"gateway on server {info.gw_server}, bench nodes use TT (--gateway srv TT)")

    elif info.gateway and info.gw_server == "TT" and info.gw_peer and info.gw_peer not in TT_HOSTS:
        reasons.append(f"set to TT but still connected to {info.gw_peer}: restart the node")

    if entry["family"] == "esp32":
        if not info.has_ip:
            wave("wifi", "no WiFi IP (hasIpAddress not yes): no NTP, no web server, no net console")
        if not info.webserver:
            wave("web", "web server off")
        if info.clock_year is None or info.clock_year < 2025:
            wave("clock", f"clock not set (UPDATE year {info.clock_year}, source {info.clock_source})")
    return reasons


def require(info_text: str, node: str, fleet: dict | None = None, offline_ok: bool = False) -> NodeInfo:
    """Raise IdentityError unless ``node`` is fit for tests.

    ``offline_ok`` waives the ESP32 wifi/web/clock checks only (CLK-01 S4); the
    waived ones are listed in the returned ``NodeInfo.waived``.
    """
    info = parse_info(info_text)
    reasons = check(info, node, fleet if fleet is not None else load_fleet(), offline_ok, info.waived)
    if reasons:
        raise IdentityError(f"{node}: refused -- " + "; ".join(reasons))
    return info


def require_node(node: str, port: str | None = None, fleet: dict | None = None,
                 offline_ok: bool = False) -> NodeInfo:
    """Read ``--info`` from ``node`` and raise IdentityError unless it is fit.

    For harnesses that do not speak the text console themselves (BLE): uses
    ``port`` (serial) when given, else the node's registered net-console host.
    """
    fleet = fleet if fleet is not None else load_fleet()
    entry = fleet["nodes"].get(node)
    if entry is None:
        raise IdentityError(f"{node}: refused -- node '{node}' is not registered in fleet.json")
    if port:
        text = read_info_serial(port)
    elif entry.get("host"):
        text = read_info_net(entry["host"], call=entry.get("call"))
    else:
        raise IdentityError(f"{node}: refused -- no console path: pass --guard-port (fleet.json has no host)")
    return require(text, node, fleet, offline_ok=offline_ok)


def add_guard_args(ap: argparse.ArgumentParser) -> None:
    """The standard --node / --guard-port / --no-identity-guard arguments."""
    ap.add_argument("--node", default=None, help="fleet.json node name (identity guard, mandatory)")
    ap.add_argument("--guard-port", default=None, help="serial port for the identity check (default: fleet host, 2323)")
    ap.add_argument("--no-identity-guard", action="store_true", help="skip the guard -- only for setting up a node's identity")


def enforce(ap: argparse.ArgumentParser, args: argparse.Namespace) -> None:
    """Exit via ap.error()/SystemExit unless the node passes (or the guard is waived)."""
    if args.no_identity_guard:
        return
    if not args.node:
        ap.error("--node NAME is required (fleet.json) unless --no-identity-guard is given for identity setup")
    try:
        info = require_node(args.node, args.guard_port)
    except (IdentityError, OSError) as exc:
        print(exc, file=sys.stderr)
        raise SystemExit(1)
    print(f"identity guard: {args.node} ok -- {info.call}, {info.txpower_dbm} dBm")


def fleet_problems(fleet: dict) -> list[str]:
    """Registry consistency: bench SSIDs unique and recorded as taken."""
    problems: list[str] = []
    seen: dict[str, str] = {}
    for name, entry in fleet["nodes"].items():
        call = entry["call"]
        if call.split("-")[0] in PLACEHOLDER_CALLS:
            problems.append(f"{name}: placeholder callsign {call}")
        if call in seen:
            problems.append(f"{name} and {seen[call]} share {call}")
        seen[call] = name
        ssid = call.rsplit("-", 1)[-1] if "-" in call else ""
        if ssid not in fleet["taken_ssids"]:
            problems.append(f"{name}: SSID {ssid} missing from taken_ssids")
    return problems


def read_info_net(host: str, timeout: float = 4.0, password: str | None = None, port: int = 2323,
                  call: str | None = None) -> str:
    """--info over the net console (login and password lookup: tools/mc_console.py).

    `call` is the callsign the caller expects at `host`; its password comes from
    .env. A wrong password usually means another node now holds the address."""
    try:
        return mc_console.read_info(host, call=call, port=port, timeout=timeout, password=password)
    except mc_console.LoginError as exc:
        raise IdentityError(f"{host}: {exc}" + (f" (or {host} is no longer {call})" if call else "")) from None


def serial_dtr_for(port: str) -> bool:
    """True for native-USB ports (usbmodem), False for USB-UART bridges."""
    return "usbmodem" in port


def read_info_serial(port: str, timeout: float = 5.0, boot_wait: float = 45.0) -> str:
    import serial  # pyserial, only needed here

    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    # DTR per port family (same rule as rak_harness.dtr_for): nRF52/S3 native
    # USB (/dev/cu.usbmodem*) stays mute without DTR and does not reset on
    # open; a CP2102/CH9102 bridge (/dev/cu.usbserial*) wires DTR to GPIO0, so
    # DTR held high for the whole read is a PRG-button long press -- on the
    # Heltec V3 that is the DS-03 deep-sleep gesture. Bench runs 3 and 4 on
    # 2026-10-03 found DK5EN-1 asleep after this guard had "pressed" the button.
    s.dtr, s.rts = serial_dtr_for(port), False
    s.open()
    out = b""
    # A USB-UART bridge resets the ESP32 on open no matter what DTR/RTS say
    # (bench-fleet-ports). Asking --info 1.5 s later hits the boot and reports
    # "no IP, clock INIT" (runs 3-5 on 2026-10-03). So: if boot output shows
    # up, wait for [BOOT];ready (up to boot_wait s) and settle 2 s; a node
    # that did not reboot answers nothing in the first 3 s and is asked at once.
    end = time.time() + 3.0
    while time.time() < end:
        out += s.read(4096)
    # classic_view: boot lines may come in the new log format (LOG-FORMAT-01)
    seen = classic_view(out)
    if b"CLIENT" in seen or b"[BOOT]" in seen or b"rst:" in seen:
        end = time.time() + boot_wait
        while time.time() < end and b"[BOOT];ready" not in classic_view(out):
            out += s.read(4096)
        # [BOOT];ready;ms;N;ip;0 means the main loop runs but WiFi has no
        # address yet; the ESP32 guard needs the IP, so give the join up to
        # 30 s more (the T-Beam needs ~20 s after a reboot).
        seen = classic_view(out)
        if b"[BOOT];ready" in seen and b";ip;0" in seen.split(b"[BOOT];ready", 1)[1][:40]:
            end = time.time() + 30.0
            while time.time() < end:
                seen = classic_view(out)
                if b"got_ip" in seen or b"IP address" in seen:
                    break
                out += s.read(4096)
        settle = time.time() + 2.0
        while time.time() < settle:
            out += s.read(4096)
    for ch in b"--info":
        s.write(bytes([ch]))
        time.sleep(0.02)
    s.write(b"\n")
    end = time.time() + timeout
    while time.time() < end:
        out += s.read(4096)
    s.close()
    return out.decode(errors="replace")


def self_test() -> int:
    assert serial_dtr_for("/dev/cu.usbmodem1101") is True
    assert serial_dtr_for("/dev/cu.usbserial-0001") is False
    fleet = load_fleet()
    failures: list[str] = []

    def expect(label: str, got: object, want: object) -> None:
        if got != want:
            failures.append(f"{label}: got {got!r}, want {want!r}")

    expect("fleet consistent", fleet_problems(fleet), [])

    # a password-protected console: NONCE, HMAC answer, OK, then the --info reply
    def fake_console(pw: str) -> tuple[int, threading.Thread]:
        srv = socket.socket()
        srv.bind(("127.0.0.1", 0))
        srv.listen(1)

        def serve() -> None:
            c, _ = srv.accept()
            nonce = bytes(range(16))
            c.sendall(b"NONCE: " + nonce.hex().encode() + b"\r\n")
            got = c.recv(128).strip()
            ok = hmac.compare_digest(got, hmac.new(pw.encode(), nonce, hashlib.sha256).hexdigest().encode())
            c.sendall(b"OK\r\n" if ok else b"FAIL\r\n")
            if ok and b"--info" in c.recv(64):
                c.sendall(b"call: DK5EN-92\r\n")
            c.close()
            srv.close()

        t = threading.Thread(target=serve, daemon=True)
        t.start()
        return srv.getsockname()[1], t

    port, t = fake_console("bench")
    expect("hmac console login", "DK5EN-92" in read_info_net("127.0.0.1", timeout=1.0, password="bench", port=port), True)
    t.join(3)
    port, t = fake_console("bench")
    try:
        read_info_net("127.0.0.1", timeout=1.0, password="", port=port)
        failures.append("read_info_net() did not refuse a NONCE without a password")
    except IdentityError:
        pass
    t.join(3)

    bad = (TESTDATA / "tbeam_xx0xxx_info.txt").read_text()
    info = parse_info(bad)
    expect("placeholder call parsed", info.call, "XX0XXX-00")
    reasons = check(info, "t-beam-92", fleet)
    expect("placeholder refused", any("placeholder" in r for r in reasons), True)
    expect("20 dBm refused", any("TX power 20 dBm" in r for r in reasons), True)
    expect("no WiFi refused", any("no WiFi IP" in r for r in reasons), True)
    try:
        require(bad, "t-beam-92", fleet)
        failures.append("require() accepted an XX0XXX node")
    except IdentityError:
        pass

    good = (TESTDATA / "tbeam_ok_info.txt").read_text()
    expect("configured T-Beam fit", check(parse_info(good), "t-beam-92", fleet), [])
    expect(
        "right node, wrong registry entry",
        check(parse_info(good), "t-deck-14", fleet),
        ["callsign is DK5EN-92, fleet.json says DK5EN-14 for t-deck-14"],
    )

    def gw(server: str) -> list[str]:
        text = re.sub(r"Gateway\s+off", "Gateway on", good) + server
        return check(parse_info(text), "t-beam-92", fleet)

    expect("gateway on the test server", gw("\n...GW server    : TT\n"), [])
    old = gw("\n...GW server    : TT\n...Server       : Internet meshcom.oevsv.at, connected (last rx 2 s)\n")
    expect("TT set but still on the live server refused", len(old), 1)
    expect("gateway on a live server refused", len(gw("\n...GW server    : OE\n")), 1)
    expect("gateway with unknown server refused", len(gw("")), 1)

    rak = (TESTDATA / "rak_ok_info.txt").read_text()
    expect("nRF52 fit without WiFi", check(parse_info(rak), "rak-90", fleet), [])
    expect("unregistered node", check(parse_info(rak), "heltec-7", fleet), ["node 'heltec-7' is not registered in fleet.json"])

    dup = json.loads(json.dumps(fleet))
    dup["nodes"]["t-deck-14"]["call"] = "DK5EN-92"
    expect("duplicate SSID caught", any("share DK5EN-92" in p for p in fleet_problems(dup)), True)

    if failures:
        print(f"SELF-TEST FAILED ({len(failures)}):")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("self-test passed")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="refuse tests on nodes without a valid identity")
    ap.add_argument("--node", help="fleet.json node name, e.g. t-beam-92")
    src = ap.add_mutually_exclusive_group()
    src.add_argument("--host", help="read --info over the 2323 net console")
    src.add_argument("--port", help="read --info over serial (DTR on)")
    src.add_argument("--info-file", type=Path, help="check a saved --info reply")
    ap.add_argument("--offline-ok", action="store_true",
                    help="S4 only: accept an ESP32 node without WiFi/web/clock; callsign and TX power are still checked")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if not a.node or not (a.host or a.port or a.info_file):
        ap.error("--node and one of --host/--port/--info-file are required")
    fleet = load_fleet()
    problems = fleet_problems(fleet)
    if problems:
        print("fleet.json inconsistent: " + "; ".join(problems))
        return 1
    if a.host:
        try:
            text = read_info_net(a.host, call=fleet["nodes"].get(a.node, {}).get("call"))
        except IdentityError as exc:
            print(exc)
            return 1
    elif a.port:
        text = read_info_serial(a.port)
    else:
        text = a.info_file.read_text()
    try:
        info = require(text, a.node, fleet, offline_ok=a.offline_ok)
    except IdentityError as exc:
        print(exc)
        return 1
    waiver = f" (offline waiver: {', '.join(info.waived)})" if info.waived else ""
    print(
        f"{a.node}: ok{waiver} -- {info.call}, {info.txpower_dbm} dBm, "
        f"ip {info.ip or '-'}, web {'on' if info.webserver else 'off'}, clock {info.clock_source}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
