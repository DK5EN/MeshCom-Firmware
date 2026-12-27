"""Proofs of how the air ends: at --until nothing that was due by then is missing, and a log that cannot
be written ends the run at once.

The mesh's nodes are stand-ins here (Radio below): the air alone is proven, and a frame is sent when the
proof wants it."""
import signal
import socket
import struct
import subprocess
import time
import unittest
from pathlib import Path

import softnode

AIR = Path(softnode.AIR) / "meshcom-air"
# MeshCom's usual setting as the radio protocol carries it (lib/external_radio_protocol, RadioConfig).
SETTING = struct.pack(">IIBBHHbBB", 433175000, 250000, 11, 6, 0x2B, 8, 10, 1, 0)


class Radio:
    """A node's radio line without the node: linked to the air and its setting accepted."""
    HELLO, CONFIGURE, SEND = 1, 6, 9

    def __init__(self, port_file):
        host, port = port_file.read_text().strip().split(":")
        self.line = socket.create_connection((host, int(port)), timeout=10)
        self.tell(self.HELLO, b"\x01")
        self.line.recv(512)  # its answer: go on
        self.tell(self.CONFIGURE, SETTING)
        self.line.recv(512)

    def tell(self, kind, body, number=0):
        self.line.sendall(struct.pack(">2sBBHH", b"XR", 1, kind, len(body), number) + body)


class End(softnode.Case):
    def start_air(self, mesh, *options):
        """The air on the PC's clock in self.work/air; back when it is ready."""
        (self.work / "air").mkdir(exist_ok=True)
        (self.work / "air.mesh").write_text(mesh)
        with open(self.work / "air.out", "wb") as out:
            air = subprocess.Popen([AIR, "--mesh", "air.mesh", "--dir", "air", *options], stdout=out,
                                   stderr=subprocess.STDOUT, cwd=self.work)
        self.started.append(air)
        self.seen("air.out", "air ready", 10)
        return air

    def radio(self, name):
        radio = Radio(self.work / f"air/{name}.port")
        self.addCleanup(radio.line.close)
        return radio

    def test_a_frame_due_before_the_end_arrives_however_late_the_air_wakes_up(self):
        started = time.monotonic()
        air = self.start_air("node A\nnode B\nlink A B delay=4000\n", "--until", "8000")
        a, _ = self.radio("A"), self.radio("B")
        self.seen("air/air.log", " UP B ", 5)
        a.tell(a.SEND, b"x" * 20, number=1)
        self.seen("air/air.log", " TX A #1 ", 5)
        air.send_signal(signal.SIGSTOP)  # the PC is busy or asleep from before the arrival to after the end
        self.assertNotIn(" RX B ", (self.work / "air/air.log").read_text(), "stopped too late to prove anything")
        time.sleep(max(0, started + 9 - time.monotonic()))
        air.send_signal(signal.SIGCONT)
        self.assertEqual(air.wait(10), 0)
        self.assertIn(" RX B #1 from=A ", (self.work / "air/air.log").read_text())

    def test_a_log_that_cannot_be_written_ends_a_run_without_an_end(self):
        air = self.start_air("node A\n", "--log", "/dev/full")
        self.radio("A")  # its setting makes the first line of the log
        self.assertEqual(air.wait(10), 2)
        self.assertIn("air: cannot write the log\n", (self.work / "air.out").read_text())

if __name__ == "__main__":
    unittest.main()
