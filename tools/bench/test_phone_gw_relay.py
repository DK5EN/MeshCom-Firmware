#!/usr/bin/env python3
"""Offline tests of phone_gw_relay.py: the frames of docs/phone-gateway-api.md, join, loss and the relay against a
loopback UDP server. No Bluetooth (bleak is imported only inside run()).

    python3 tools/bench/test_phone_gw_relay.py
"""

from __future__ import annotations

import asyncio
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import phone_gw_relay as pg

UP4 = bytes.fromhex("470a830700010102 0304".replace(" ", ""))
OPEN = bytes.fromhex("47108107c60709") + b"192.0.2.1"


class Frames(unittest.TestCase):
    def test_interface_examples(self) -> None:
        self.assertEqual(pg.build_hello(), bytes.fromhex("04470101"))
        self.assertEqual(pg.build_state(7, 0, "192.0.2.1"), bytes.fromhex("094702070 0c0000201".replace(" ", "")))
        self.assertEqual(pg.build_down(7, 0, b"\x0a\x0b\x0c", 247), [bytes.fromhex("0947030700010a0b0c")])
        self.assertEqual(pg.parse_node_frame(OPEN), pg.Open(7, 1990, "192.0.2.1"))
        self.assertEqual(pg.parse_node_frame(UP4), pg.Up(7, 0, 0, 1, b"\x01\x02\x03\x04"))
        self.assertEqual(pg.parse_node_frame(bytes.fromhex("4705820701")), pg.Close(7, 1))

    def test_bad_node_frames(self) -> None:
        for bad in (b"", b"\x47\x02\x82", OPEN[:-1], bytes([0x40]) + UP4, bytes.fromhex("470783070005aa")):
            self.assertIsNone(pg.parse_node_frame(bad), bad.hex())

    def test_split_down_sizes(self) -> None:
        data = bytes(range(255))
        for mtu, parts in ((100, 3), (185, 2), (247, 2)):
            frames = pg.build_down(1, 0, data, mtu)
            self.assertEqual(len(frames), parts)
            self.assertTrue(all(len(f) <= min(244, mtu - 3) and f[0] == len(f) for f in frames))
            self.assertEqual(b"".join(f[6:] for f in frames), data)
        self.assertEqual(pg.build_down(1, 0, bytes(256), 247), [])
        self.assertEqual(pg.build_down(1, 0, b"", 247), [])


class Join(unittest.TestCase):
    def up(self, number: int, index: int, count: int, data: bytes = b"x") -> pg.Up:
        return pg.Up(1, number, index, count, data)

    def test_join_and_drops(self) -> None:
        j = pg.Joiner()
        self.assertIsNone(j.feed(self.up(1, 0, 2, b"a"), 0))
        self.assertEqual(j.feed(self.up(1, 1, 2, b"b"), 1), b"ab")
        self.assertIsNone(j.feed(self.up(2, 0, 3), 0))
        self.assertIsNone(j.feed(self.up(2, 2, 3), 0))  # gap
        self.assertIsNone(j.feed(self.up(3, 0, 2), 0))
        self.assertIsNone(j.feed(self.up(4, 1, 2), 0))  # foreign number
        self.assertIsNone(j.feed(self.up(5, 0, 2), 0))
        self.assertIsNone(j.feed(self.up(5, 1, 2), 10))  # too late
        self.assertEqual(j.dropped, 3)

    def test_loss(self) -> None:
        loss = pg.Loss(3)
        self.assertEqual([loss.take() for _ in range(6)], [False, False, True, False, False, True])
        self.assertFalse(pg.Loss(0).take())

    def test_code_from_environment_only(self) -> None:
        self.assertEqual(pg.read_code({pg.CODE_ENV: "123456"}), 123456)
        for bad in ("", "0", "12345", "abcdef"):
            with self.assertRaises(SystemExit) as ctx:
                pg.read_code({pg.CODE_ENV: bad})
            self.assertNotIn(bad or "abcdef", str(ctx.exception))


class Loopback(unittest.IsolatedAsyncioTestCase):
    async def test_open_up_down_close(self) -> None:
        got: list[bytes] = []

        class Server(asyncio.DatagramProtocol):
            def connection_made(self, transport) -> None:
                self.transport = transport

            def datagram_received(self, data: bytes, addr) -> None:
                got.append(data)
                self.transport.sendto(b"BEAT", addr)

        loop = asyncio.get_running_loop()
        server, _ = await loop.create_datagram_endpoint(Server, local_addr=("127.0.0.1", 0))
        port = server.get_extra_info("sockname")[1]
        written: list[bytes] = []
        log: list[str] = []

        async def write(frame: bytes) -> None:
            written.append(frame)

        relay = pg.Relay(pg.parser().parse_args([]), write, 247, log.append)
        name = b"127.0.0.1"
        opening = bytes([pg.GW, 7 + len(name), pg.OP_OPEN, 9]) + port.to_bytes(2, "little") + bytes([len(name)]) + name
        down = asyncio.create_task(relay.carry_down())
        try:
            await relay.handle(opening)
            self.assertEqual(written, [pg.build_state(9, 0, "127.0.0.1")])
            await relay.handle(bytes.fromhex("470a830900010102 0304".replace(" ", "")))
            for _ in range(100):
                if len(written) > 1:
                    break
                await asyncio.sleep(0.02)
            self.assertEqual(got, [b"\x01\x02\x03\x04"])
            self.assertEqual(written[1], bytes([10, pg.GW, pg.OP_DOWN, 9, 0, 1]) + b"BEAT")
            # another session is not relayed
            await relay.handle(UP4)
            await asyncio.sleep(0.05)
            self.assertEqual(len(got), 1)
            await relay.handle(bytes([pg.GW, 5, pg.OP_CLOSE, 9, 0]))
            self.assertIsNone(relay.transport)
        finally:
            down.cancel()
            relay.close_socket()
            server.close()


if __name__ == "__main__":
    unittest.main()
