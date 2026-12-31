"""A stalled network does not hold the radio: two real nodes that hear each other (meshes/real2.mesh),
the air on the real clock, and a name server that takes a question and never answers.

MeshCom asks for a name from its main loop, and while the node waits for it a frame from the radio
waits too. The net part limits that wait, whatever the resolver does (net/src/net_node.cpp).
Here node A asks, node B sends its position at that moment, and the time is taken from B's frame on the
air until A prints it (`--setinfo on`: MeshCom's line for a frame it has taken from its radio)."""
import os
import socket
import subprocess
import time
import unittest
import unittest.mock
from pathlib import Path

import softnode
from air_runner import OURS
from net import NAME_SERVER, in_own_namespace
from page import READY

SECONDS = 6  # a node prints a frame within this time while its name server is silent
# A user's own, longer wait for a name: 8 s. A net part without its limit holds the node that long.
USERS_LIMIT = {"RES_OPTIONS": "timeout:4 attempts:2"}


@unittest.skipUnless(softnode.FULL, "full set only: about a minute for the two cases")
class Stall(softnode.Case):
    def air_lines(self, text):
        return [line for line in (self.work / "air/air.log").read_text().splitlines() if text in line]

    def seconds_until_a_prints_the_frame(self, environment):
        """Node A, started with `environment`, waits for a name; then B sends. Returns the seconds from
        B's frame on the air until A prints it."""
        (self.work / "air").mkdir()
        # The air's folder by a relative name: a socket's path has room for 107 characters.
        with open(self.work / "air.out", "wb") as out:
            air = subprocess.Popen(
                [Path(softnode.AIR) / "meshcom-air", "--mesh", OURS / "meshes/real2.mesh", "--dir", "air",
                 "--clock", "real"], cwd=self.work, stdout=out, stderr=subprocess.STDOUT)
        self.started.append(air)
        self.assertTrue(self.wait_line("air.out", "air ready", 10), (self.work / "air.out").read_text())
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
            server.bind((NAME_SERVER, 53))
            b = self.start("B", "--net_off=1", "--radio=unix:air/B.radio")
            with unittest.mock.patch.dict(os.environ, environment):
                if not environment:
                    os.environ.pop("RES_OPTIONS", None)  # the wait of whoever runs this check does not count
                a = self.start("A", f"--net_addr={softnode.address(1)}", f"--net_port_80={softnode.free_port()}",
                               "--radio=unix:air/A.radio")
            for name in "AB":
                self.assertTrue(self.wait_line(f"{name}.out", READY, 30), name)
            self.say(b, "B", "--setcall XX0AB-1", "--setlat 10.0", "--setlon 20.0", seconds=40)
            self.say(a, "A", "--setcall XX0AA-1", "--setssid linux", "--setpwd linux", "--webserver on", seconds=40)
            # MeshCom starts a node again after these settings: both are back at the air, A is through setup().
            for name in "AB":
                self.assertTrue(self.wait_line("air/air.log", f" UP {name}", 60, count=2), name)
            self.assertTrue(self.wait_line("A.out", READY, 30, count=2))
            self.say(a, "A", "--setinfo on", seconds=40)  # this switch does not outlast a start
            server.setblocking(False)
            try:
                while True:  # the questions of A's start are not the one that is waited for below
                    server.recvfrom(512)
            except BlockingIOError:
                pass
            links_lost = len(self.air_lines(" DOWN A"))
            # An address by name for MeshCom's messages to another program: the main loop asks for it.
            a.stdin.write(b"--extudpip silent.example\n--extudp on\n")
            a.stdin.flush()
            asked_by = time.monotonic() + 20
            try:
                while True:  # A may ask for other names too: wait for the one given above
                    server.settimeout(max(asked_by - time.monotonic(), 0.001))
                    if b"\x06silent\x07example" in server.recvfrom(512)[0]:
                        break
            except TimeoutError:
                self.fail("A did not ask for a name within 20 s")
            sent_before = len(self.air_lines(" TX B "))
            b.stdin.write(b"--sendpos\n")
            b.stdin.flush()
            frame = self.wait_line("air/air.log", " TX B ", 15, count=sent_before + 1)
            sent = time.monotonic()
            self.assertTrue(frame, "B did not send")
            # Bytes 1 to 4 of a frame are its number, lowest first; A prints it as "msg=<number>".
            number = bytes.fromhex(frame.split(" hex=")[1])[4:0:-1].hex().upper()
            self.assertTrue(self.wait_line("A.out", f" msg={number} ", 30),
                            f"A did not print frame {number} within 30 s")
            waited = time.monotonic() - sent
            self.assertEqual(len(self.air_lines(" DOWN A")), links_lost, "A lost the link to its radio")
            return waited

    def test_a_frame_is_printed_within_seconds_while_the_name_server_is_silent(self):
        if not in_own_namespace(self):
            return
        self.assertLess(self.seconds_until_a_prints_the_frame({}), SECONDS, "seconds until A printed B's frame")

    def test_a_users_longer_wait_for_a_name_does_not_hold_it_either(self):
        if not in_own_namespace(self):
            return
        self.assertLess(self.seconds_until_a_prints_the_frame(USERS_LIMIT), SECONDS,
                        "seconds until A printed B's frame")


if __name__ == "__main__":
    unittest.main()
