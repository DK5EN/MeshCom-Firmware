"""Proofs of how the air ends: at --until nothing that was due by then is missing, a log that cannot be
written ends the run at once, and only the files the air made go with it.

The mesh's nodes are stand-ins here (Radio below): the air alone is proven, and a frame is sent when the
proof wants it."""
import contextlib
import os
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

# The clock of a program goes on 24.9 days when the file "jump" is there; it stops itself when it has read "stop!".
JUMP = """#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
ssize_t recv(int fd, void *to, size_t size, int flags) {
    ssize_t n = ((ssize_t (*)(int, void *, size_t, int))dlsym(RTLD_NEXT, "recv"))(fd, to, size, flags);
    if (n > 0 && memmem(to, n, "stop!", 5)) raise(SIGSTOP);
    return n;
}
int clock_gettime(clockid_t id, struct timespec *t) {
    int rc = ((int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, "clock_gettime"))(id, t);
    if (access("jump", F_OK) == 0) t->tv_sec += 2147484;
    return rc;
}
"""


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
    def jump(self):
        """The environment that gives a program the clock of JUMP."""
        (self.work / "jump.c").write_text(JUMP)
        subprocess.run(["cc", "-shared", "-fPIC", "-o", "jump.so", "jump.c"], cwd=self.work, check=True)
        return dict(os.environ, LD_PRELOAD=str(self.work / "jump.so"))

    def stands(self, air):
        self.assertTrue(os.WIFSTOPPED(os.waitpid(air.pid, os.WUNTRACED)[1]), "the air ended")

    def start_air(self, mesh, *options, env=None):
        """The air on the PC's clock in self.work/air; back when it is ready."""
        (self.work / "air").mkdir(exist_ok=True)
        (self.work / "air.mesh").write_text(mesh)
        with open(self.work / "air.out", "wb") as out:
            air = subprocess.Popen([AIR, "--mesh", "air.mesh", "--dir", "air", *options], stdout=out,
                                   stderr=subprocess.STDOUT, cwd=self.work, env=env)
        self.started.append(air)
        self.seen("air.out", "air ready", 10)
        return air

    def radio(self, name):
        radio = Radio(self.work / f"air/{name}.port")
        self.addCleanup(radio.line.close)
        return radio

    def test_a_frame_due_before_the_end_arrives_however_late_the_air_wakes_up(self):
        air = self.start_air("node A\nnode B\nnode C\nlink A > B delay=4000\nlink B > A delay=8000\n", "--until", "8000")
        started = time.monotonic()
        a, b, c = self.radio("A"), self.radio("B"), self.radio("C")
        self.seen("air/air.log", " UP C ", 5)
        for radio in (a, b):
            radio.tell(radio.SEND, b"x" * 20, number=1)
        for name in "AB":
            self.seen("air/air.log", f" TX {name} #", 5)
        air.send_signal(signal.SIGSTOP)  # the PC is busy or asleep from before the arrival to after the end
        self.stands(air)
        self.assertNotIn(" RX B ", (self.work / "air/air.log").read_text(), "stopped too late to prove anything")
        time.sleep(max(0, started + 9 - time.monotonic()))
        c.tell(c.SEND, b"late", number=1)
        air.send_signal(signal.SIGCONT)
        self.assertEqual(air.wait(10), 0)
        log = (self.work / "air/air.log").read_text()
        self.assertRegex(log, " RX B #[12] from=A ")
        self.assertNotIn(" RX A ", log, "due after the end")
        self.assertNotIn(" TX C ", log, "sent after the end")

    def test_a_frame_sent_after_the_end_is_not_taken_when_the_air_stood_still_between_two_radios(self):
        air = self.start_air("node A\nnode B\n", "--until", "60000", env=self.jump())
        a, b = self.radio("A"), self.radio("B")
        a.tell(a.SEND, b"stop!", number=1)
        self.stands(air)  # A's line is read, B's comes next
        (self.work / "jump").touch()  # the end has passed
        b.tell(b.SEND, b"late", number=1)
        air.send_signal(signal.SIGCONT)
        self.assertEqual(air.wait(10), 0)
        log = (self.work / "air/air.log").read_text()
        self.assertIn(" TX A ", log)
        self.assertNotIn(" TX B ", log, "sent after the end")

    def test_a_log_that_cannot_be_written_ends_a_run_without_an_end(self):
        air = self.start_air("node A\n", "--log", "/dev/full")
        self.radio("A")  # its setting makes the first line of the log
        self.assertEqual(air.wait(10), 2)
        self.assertIn("air: cannot write the log\n", (self.work / "air.out").read_text())

    def test_only_what_the_air_made_goes_with_it(self):
        # A start that fails at the second node; the files beside it are the user's.
        air = self.work / "air"
        air.mkdir()
        users = {name: f"the user's {name}" for name in (".radio", ".port", ".clock", "A.clock", "B.radio", "C.radio")}
        for name, text in users.items():
            (air / name).write_text(text)
        (self.work / "air.mesh").write_text("node A\nnode B\nnode C\n")
        call = [AIR, "--mesh", "air.mesh", "--dir", "air", "--until", "1"]
        done = subprocess.run(call, capture_output=True, text=True, timeout=60, cwd=self.work, check=False)
        self.assertEqual(done.stderr, "air: cannot make the socket air/B.radio: Address already in use\n")
        self.assertEqual(done.returncode, 2)
        self.assertEqual({path.name: path.read_text() for path in air.iterdir()}, users | {"air.log": ""})

    def test_a_file_or_link_of_the_user_at_the_place_of_a_port_file_stays(self):
        (self.work / "air.mesh").write_text("node A\n")
        for kind in ("file", "link", "dead-link"):
            with self.subTest(kind):
                port, target = self.work / kind / "A.port", self.work / f"{kind}.txt"
                port.parent.mkdir()
                text = "the user's" if kind == "file" else "127.0.0.1:1\n"  # a link may lead to another air's file
                if kind != "dead-link":
                    (port if kind == "file" else target).write_text(text)
                if kind != "file":
                    port.symlink_to(target)
                call = [AIR, "--mesh", "air.mesh", "--dir", kind, "--until", "1"]
                done = subprocess.run(call, capture_output=True, text=True, timeout=60, cwd=self.work, check=False)
                self.assertEqual((done.stderr, done.returncode), (f"air: cannot write {kind}/A.port: File exists\n", 2))
                self.assertEqual(sorted(path.name for path in port.parent.iterdir()), ["A.port", "air.log"])
                if kind != "file":
                    self.assertEqual(os.readlink(port), str(target))
                if kind != "dead-link":
                    self.assertEqual(port.read_text(), text)

    def test_a_link_of_the_user_to_another_socket_stays(self):
        (self.work / "air").mkdir()
        (self.work / "air/A.radio").symlink_to("../other")
        (self.work / "air.mesh").write_text("node A\n")
        call = [AIR, "--mesh", "air.mesh", "--dir", "air", "--until", "1"]
        with contextlib.chdir(self.work), socket.socket(socket.AF_UNIX) as other:
            other.bind("other")
            done = subprocess.run(call, capture_output=True, text=True, timeout=60, check=False)
        self.assertEqual((done.stderr, done.returncode),
                         ("air: cannot make the socket air/A.radio: Address already in use\n", 2))
        self.assertEqual(os.readlink(self.work / "air/A.radio"), "../other")

    def test_a_socket_that_a_killed_air_left_is_taken_over_and_removed_at_the_end(self):
        self.start_air("node A\n").kill()
        self.started[-1].wait()
        self.assertTrue((self.work / "air/A.radio").is_socket())
        self.assertEqual(self.start_air("node A\n", "--until", "1").wait(10), 0)
        self.assertEqual([path.name for path in (self.work / "air").iterdir()], ["air.log"])

    def test_a_cable_that_was_never_busy_still_carries_after_25_days(self):
        # The cable's clock jumps while it runs, past half of the milliseconds that a uint32_t holds: a retry
        # time that was never set must not count then.
        self.start_air("node A\nnode X\nnode Y\nnode B\nlink A X\nlink Y B\n")
        a, b = self.radio("A"), self.radio("B")
        sides = [(self.work / f"air/{name}.port").read_text().strip() for name in "XY"]
        with open(self.work / "cable.out", "wb") as out:
            self.started.append(subprocess.Popen(
                [Path(softnode.AIR) / "meshcom-air-cable", "--a", sides[0], "--b", sides[1]], cwd=self.work,
                stdout=out, stderr=subprocess.STDOUT, env=self.jump()))
        for side in "ab":
            self.seen("cable.out", f" {side} UP", 10)
        (self.work / "jump").touch()
        a.tell(a.SEND, b"from A", number=1)
        self.assertRegex(self.seen("cable.out", " a>b SENT len=6", 10), "^2147[0-9]{6} ", "the clock did not jump")
        b.tell(b.SEND, b"from B..", number=1)
        self.seen("cable.out", " b>a SENT len=8", 10)

    def test_a_time_to_run_that_does_not_fit_is_refused(self):
        (self.work / "air.mesh").write_text("node A\n")
        # 2**61 ms are 0 us in 64 bits: that would be a run without an end. Taken are 15 digits.
        for until, code in ((str(2**61), 2), ("0" * 15 + "1", 2), ("0" * 14 + "1", 0)):
            with self.subTest(until):
                call = [AIR, "--mesh", "air.mesh", "--dir", ".", "--until", until]
                done = subprocess.run(call, capture_output=True, text=True, timeout=10, cwd=self.work, check=False)
                self.assertEqual(done.returncode, code, done.stderr)


if __name__ == "__main__":
    unittest.main()
