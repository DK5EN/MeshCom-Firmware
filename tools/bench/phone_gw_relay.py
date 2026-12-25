#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["bleak>=0.22"]
# ///
"""Bench stand-in for the app: the gateway over the phone (docs/phone-gateway-api.md).

Logs in to a node over Bluetooth like the app, sends HELLO, and relays the node's datagrams to the MeshCom server it
names over a real UDP socket, and the answers back. The reference for the app maintainer, and the bench test.

    MESHCOM_BT_CODE=... uv run tools/bench/phone_gw_relay.py --node heltec-1 --name DK5EN-1 --duration 600
    ... --drop-up 5 --drop-down 7        lose every 5th part to the server, every 7th part to the node
    ... --silence-after 60 --silence-for 240   no server answers for 4 minutes, then again
    ... --second-login 120               a second login on the same link after 2 minutes
    ... --state 1                        report "no internet" instead of opening the socket

The Bluetooth code comes from the environment (MESHCOM_BT_CODE) and is never printed. Nothing of the ordinary phone
frames is printed either: the registers of the node carry the code and the web password.
"""

from __future__ import annotations

import argparse
import asyncio
import os
import socket
import struct
import sys
import time
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

GW = 0x47
OP_HELLO, OP_STATE, OP_DOWN, OP_BYE = 0x01, 0x02, 0x03, 0x04
OP_OPEN, OP_CLOSE, OP_UP = 0x81, 0x82, 0x83
FRAME_MAX = 244
UP_MAX = 291
DOWN_MAX = 255
PARTS_MAX = 4
PART_TIMEOUT_S = 10.0
STATE_OPEN, STATE_NO_NET, STATE_NO_NAME, STATE_SOCKET = 0, 1, 2, 3
CODE_ENV = "MESHCOM_BT_CODE"
HELLO_EVERY_S = 60.0
DOWN_PAUSE_S = 0.3  # after each datagram: below 4 frames in a row and below 5 datagrams per second


# --------------------------------------------------------------- frames (pure)


def build_hello() -> bytes:
    return bytes([4, GW, OP_HELLO, 1])


def build_bye() -> bytes:
    return bytes([3, GW, OP_BYE])


def build_state(session: int, state: int, ip4: str = "0.0.0.0") -> bytes:
    return bytes([9, GW, OP_STATE, session, state]) + socket.inet_aton(ip4)


def build_down(session: int, number: int, data: bytes, mtu: int) -> list[bytes]:
    """The DOWN frames of one server datagram; empty when it cannot be carried."""
    if not data or len(data) > DOWN_MAX:
        return []
    chunk = min(FRAME_MAX, mtu - 3) - 6
    if chunk <= 0:
        return []
    count = (len(data) + chunk - 1) // chunk
    if count > PARTS_MAX:
        return []
    frames = []
    for i in range(count):
        part = data[i * chunk : (i + 1) * chunk]
        frames.append(bytes([6 + len(part), GW, OP_DOWN, session, number, (i << 4) | count]) + part)
    return frames


@dataclass(frozen=True)
class Open:
    session: int
    port: int
    name: str


@dataclass(frozen=True)
class Close:
    session: int
    reason: int


@dataclass(frozen=True)
class Up:
    session: int
    number: int
    index: int
    count: int
    data: bytes


def parse_node_frame(frame: bytes) -> Open | Close | Up | None:
    """Node to app: [0x47][length][op][fields]. None for anything else, also a lying length."""
    if len(frame) < 3 or frame[0] != GW or frame[1] < 3 or frame[1] > len(frame):
        return None
    f = frame[: frame[1]]
    op = f[2]
    if op == OP_OPEN and len(f) >= 7:
        session, port, nlen = f[3], struct.unpack_from("<H", f, 4)[0], f[6]
        name = f[7 : 7 + nlen]
        if not 1 <= nlen <= 63 or len(name) != nlen or not name.isascii():
            return None
        return Open(session, port, name.decode("ascii"))
    if op == OP_CLOSE and len(f) >= 5:
        return Close(f[3], f[4])
    if op == OP_UP and len(f) > 6:
        index, count = f[5] >> 4, f[5] & 0x0F
        if not 1 <= count <= PARTS_MAX or index >= count:
            return None
        return Up(f[3], f[4], index, count, bytes(f[6:]))
    return None


class Joiner:
    """One datagram at a time: another number, a gap or 10 s without the next part drops it."""

    def __init__(self) -> None:
        self.reset()
        self.dropped = 0

    def reset(self) -> None:
        self._parts: list[bytes] = []
        self._number = -1
        self._count = 0
        self._last = 0.0

    def _drop(self) -> None:
        if self._parts:
            self.dropped += 1
        self.reset()

    def feed(self, up: Up, now: float) -> bytes | None:
        if self._parts and now - self._last >= PART_TIMEOUT_S:
            self._drop()
        if up.index == 0:
            self._drop()
            self._number, self._count = up.number, up.count
        elif not self._parts or (up.number, up.count, up.index) != (self._number, self._count, len(self._parts)):
            self._drop()
            return None
        self._parts.append(up.data)
        self._last = now
        if len(self._parts) < self._count:
            return None
        whole = b"".join(self._parts)
        self.reset()
        if len(whole) > UP_MAX:
            self.dropped += 1
            return None
        return whole


class Loss:
    """Every n-th frame is lost; 0 loses none."""

    def __init__(self, every: int) -> None:
        self.every, self.seen, self.lost = every, 0, 0

    def take(self) -> bool:
        if not self.every:
            return False
        self.seen += 1
        if self.seen % self.every:
            return False
        self.lost += 1
        return True


# --------------------------------------------------------------- relay


class Udp(asyncio.DatagramProtocol):
    def __init__(self, on_datagram: Callable[[bytes], None]) -> None:
        self.on_datagram = on_datagram

    def datagram_received(self, data: bytes, addr: object) -> None:
        # the socket is connected, so only the server's address and port arrive here
        self.on_datagram(data)

    def error_received(self, exc: Exception) -> None:
        print(f"{stamp()} udp error: {exc}")


def stamp() -> str:
    return time.strftime("%H:%M:%S")


class Relay:
    """What the app does between the two links. `write` sends one frame to the node."""

    def __init__(self, args: argparse.Namespace, write, mtu: int, emit: Callable[[str], None] = print) -> None:
        self.args, self.write, self.mtu, self._emit = args, write, mtu, emit
        self.session = 0
        self.number = 0
        self.opened = False
        self.join = Joiner()
        self.lose_up = Loss(args.drop_up)
        self.lose_down = Loss(args.drop_down)
        self.inbox: asyncio.Queue[bytes] = asyncio.Queue()
        self.down: asyncio.Queue[tuple[int, bytes]] = asyncio.Queue()
        self.transport: asyncio.DatagramTransport | None = None
        self.started = time.monotonic()
        self.n_up = self.n_down = 0

    def log(self, text: str) -> None:
        self._emit(f"{stamp()} {text}")

    def on_notify(self, data: bytes) -> None:
        if data[:1] == bytes([GW]):
            self.inbox.put_nowait(bytes(data))

    def silent(self) -> bool:
        a = self.args
        age = time.monotonic() - self.started
        return a.silence_after is not None and a.silence_after <= age < a.silence_after + a.silence_for

    def close_socket(self) -> None:
        if self.transport is not None:
            self.transport.close()
            self.transport = None
        self.join.reset()
        self.number = 0

    async def open_socket(self, frame: Open) -> None:
        self.close_socket()
        self.session, self.opened = frame.session, True
        self.log(f"OPEN session {frame.session}: {frame.name} port {frame.port}")
        state, ip = self.args.state, "0.0.0.0"
        if state == STATE_OPEN:
            loop = asyncio.get_running_loop()
            try:
                info = await loop.getaddrinfo(frame.name, frame.port, type=socket.SOCK_DGRAM)
            except socket.gaierror:
                state = STATE_NO_NAME
            else:
                family, _, _, _, addr = info[0]
                try:
                    session = frame.session
                    self.transport, _ = await loop.create_datagram_endpoint(
                        lambda: Udp(lambda d: self.down.put_nowait((session, d))), remote_addr=addr[:2], family=family
                    )
                    ip = addr[0] if family == socket.AF_INET else ip
                except OSError:
                    state = STATE_SOCKET
        await self.write(build_state(frame.session, state, ip))
        self.log(f"STATE {state}")

    async def handle(self, raw: bytes) -> None:
        frame = parse_node_frame(raw)
        if frame is None:
            self.log(f"unreadable 0x47 frame, {len(raw)} bytes")
        elif isinstance(frame, Open):
            await self.open_socket(frame)
        elif isinstance(frame, Close):
            self.log(f"CLOSE session {frame.session} reason {frame.reason}")
            self.opened = False
            self.close_socket()
        elif frame.session == self.session:
            if self.lose_up.take():
                self.log(f"UP {frame.number} part {frame.index + 1}/{frame.count} lost on purpose")
                return
            whole = self.join.feed(frame, time.monotonic())
            if whole is not None and self.transport is not None:
                self.n_up += 1
                self.transport.sendto(whole)
                self.log(f"UP   {len(whole):3d} bytes {whole[:4]!r}")

    async def carry_down(self) -> None:
        while True:
            session, data = await self.down.get()
            if session != self.session or not self.opened or self.silent():
                continue
            frames = build_down(session, self.number, data, self.mtu)
            if not frames:
                self.log(f"DOWN {len(data)} bytes cannot be carried")
                continue
            self.number = (self.number + 1) & 0xFF
            self.n_down += 1
            self.log(f"DOWN {len(data):3d} bytes {data[:4]!r}")
            for f in frames:
                if self.lose_down.take():
                    self.log("DOWN part lost on purpose")
                    continue
                await self.write(f)
            await asyncio.sleep(DOWN_PAUSE_S)


async def run(args: argparse.Namespace, code: int) -> int:
    from ble_golden import build_hello as build_login, build_timesync
    from ble_stress import bleak_connector

    async with bleak_connector(args, lambda s: print(f"{stamp()} {s}"))() as link:
        relay = Relay(args, lambda f: link.write(f, True), link.mtu or 23)
        link.set_notify(relay.on_notify)

        async def login() -> None:
            await link.write(build_login(code), True)
            await link.write(build_timesync(int(time.time())), True)
            await asyncio.sleep(1.0)
            await link.write(build_hello(), True)

        await asyncio.sleep(2.0)  # the node needs a moment after the connect
        relay.log(f"login, mtu {relay.mtu}")
        await login()
        down = asyncio.create_task(relay.carry_down())
        end = time.monotonic() + args.duration
        hello_at = time.monotonic()
        second = None if args.second_login is None else time.monotonic() + args.second_login
        try:
            while time.monotonic() < end and link.is_connected:
                try:
                    await relay.handle(await asyncio.wait_for(relay.inbox.get(), 0.5))
                except asyncio.TimeoutError:
                    pass
                now = time.monotonic()
                if second is not None and now >= second:
                    second = None
                    relay.log("second login")
                    relay.opened = False
                    relay.close_socket()
                    await login()
                if not relay.opened and now - hello_at >= HELLO_EVERY_S:
                    hello_at = now
                    await link.write(build_hello(), True)
            if link.is_connected:
                await link.write(build_bye(), True)
        finally:
            down.cancel()
            relay.close_socket()
        relay.log(
            f"end: {relay.n_up} datagrams up, {relay.n_down} down, joins dropped {relay.join.dropped}, "
            f"parts lost on purpose up {relay.lose_up.lost} down {relay.lose_down.lost}"
        )
    return 0


def parser() -> argparse.ArgumentParser:
    from identity_guard import add_guard_args

    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    add_guard_args(ap)
    ap.add_argument("--name", help="callsign the node advertises, e.g. DK5EN-1")
    ap.add_argument("--address", help="CoreBluetooth UUID instead of --name")
    ap.add_argument("--scan-seconds", type=float, default=20.0)
    ap.add_argument("--duration", type=float, default=600.0, help="seconds to relay (default 600)")
    ap.add_argument("--drop-up", type=int, default=0, help="lose every n-th part to the server")
    ap.add_argument("--drop-down", type=int, default=0, help="lose every n-th part to the node")
    ap.add_argument("--silence-after", type=float, default=None, help="stop carrying server answers after s seconds")
    ap.add_argument("--silence-for", type=float, default=240.0, help="length of the silence (default 240)")
    ap.add_argument("--second-login", type=float, default=None, help="log in again after s seconds")
    ap.add_argument("--state", type=int, choices=(0, 1, 2, 3), default=0, help="STATE to report (0 = open the socket)")
    return ap


def read_code(environ: dict[str, str]) -> int:
    raw = environ.get(CODE_ENV, "")
    if not (raw.isdigit() and 100000 <= int(raw) <= 999999):
        raise SystemExit(f"set {CODE_ENV} to the node's six-digit Bluetooth code (the relay needs a proven code)")
    return int(raw)


def main() -> int:
    from identity_guard import enforce

    ap = parser()
    args = ap.parse_args()
    if not (args.name or args.address):
        ap.error("--name or --address is required")
    code = read_code(dict(os.environ))
    enforce(ap, args)
    try:
        return asyncio.run(run(args, code))
    except KeyboardInterrupt:
        return 130


if __name__ == "__main__":
    sys.exit(main())
