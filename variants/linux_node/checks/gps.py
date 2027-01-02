#!/usr/bin/env python3
"""Proofs of the firmware's GPS port on the built node (`--serial1=<port>`): a fix, the position and the date
come from a pty, from a FIFO and from a file that is appended to; sentences with a wrong checksum give no fix.
No GPS receiver, no radio, no network. Real time: the firmware's GPS logic runs once a second.

Run by tools/check; by hand: SOFTNODE_NODE=<meshcom-node> SOFTNODE_WORK=<folder> python3 gps.py
"""
import os
import select
import subprocess
import termios
import threading
import time
import unittest

import page
import softnode

QUESTION = b"$PCAS06,0*1B\r\n"  # what the firmware asks a GPS module at its start, to learn its type
NO_FIX = "gps.fix fix=no"  # the firmware's line after `--gpsdebug on` while it has no fix
FIX = "gps.fix fix=yes sats=8 hdop=0.9"  # the same line with the fix that feed() gives


def sentence(text, wrong=0):
    checksum = 0
    for letter in text:
        checksum ^= ord(letter)
    return f"${text}*{(checksum + wrong) & 255:02X}\r\n"


def pair(second, wrong=0, place="5231.200,N,01324.600,E"):
    """One second of a receiver at 52.52 N 13.41 E, 35 m, or at `place`, on 2031-05-06: a date no PC clock gives."""
    return (sentence(f"GPGGA,1234{second:02d}.00,{place},1,08,0.9,35.0,M,46.9,M,,", wrong)
            + sentence(f"GPRMC,1234{second:02d}.00,A,{place},0.0,0.0,060531,,,A", wrong)).encode()


class Gps(softnode.Case):
    def port(self, kind):
        """A GPS port of this kind: (the path for --serial1, what the feed writes to: the pty's other side
        or the path, which the feed opens, so until then nobody is at the other side of the FIFO)."""
        if kind == "pty":
            # Left as the kernel made it (echo on, line ends translated): a node that does not set its
            # line raw then gets its own question back and echoes the feed.
            feed, line = os.openpty()
            self.addCleanup(os.close, feed)
            self.addCleanup(os.close, line)
            return os.ttyname(line), feed
        path = self.work / f"{kind}.nmea"
        if kind == "fifo":
            os.mkfifo(path)
        else:
            path.touch()
        return path, path

    def open_feed(self, path):
        """Without a node that reads it, opening a FIFO this way fails; it does not wait."""
        return os.open(path, os.O_WRONLY | os.O_APPEND | os.O_NONBLOCK)

    def gps_node(self, name, kind):
        path, feed = self.port(kind)
        return self.gps_node_at(name, path), feed

    def gps_node_at(self, name, path):
        node = self.start(name, "--net_off=1", f"--serial1={path}")
        self.seen(f"{name}.out", page.READY, 30)
        self.say(node, name, "--gps on", "--gpsdebug on")
        return node

    def feed(self, to):
        """Write one pair a second to `to`, for a minute or until the test ends. A feed that breaks fails its test."""
        if not isinstance(to, int):
            to = self.open_feed(to)
            self.addCleanup(os.close, to)
        stop = threading.Event()
        broken = []

        def write():
            for second in range(60):
                try:
                    if os.write(to, pair(second)) != len(pair(second)):
                        broken.append(f"second {second}: written in part")
                except OSError as why:
                    broken.append(f"second {second}: {why}")
                if broken or stop.wait(1):
                    return
        thread = threading.Thread(target=write, daemon=True)
        thread.start()

        def end():  # before `to` is closed: the thread no longer writes to it
            stop.set()
            thread.join(5)
            self.assertFalse(thread.is_alive(), "the feed hangs in a write")
            self.assertEqual(broken, [])
        self.addCleanup(end)

    def no_gps_yet(self, node, name):
        """The node says "fix=no" twice more, has never had a fix, and its position page has neither a place
        nor a GPS date."""
        self.seen(f"{name}.out", NO_FIX, 30, count=self.count(f"{name}.out", NO_FIX) + 2)
        self.say(node, name, "--pos")
        self.assertIn("[CPU]", self.seen(f"{name}.out", "...DATE: ", 10))  # the date line names its source
        self.assertEqual(self.count(f"{name}.out", "...LAT: 0.0000 N"), 1)
        self.assertEqual(self.count(f"{name}.out", "gps.fix fix=yes"), 0)

    def test_a_fix_from_a_pty_a_fifo_and_a_file_that_is_appended_to(self):
        kinds = ("pty", "fifo", "file")
        nodes = {kind: self.gps_node(kind, kind) for kind in kinds}
        os.close(self.open_feed(nodes["fifo"][1]))  # a feed that came and went again; the next one is read too
        for kind, (node, _) in nodes.items():  # control: no feed, no fix
            self.no_gps_yet(node, kind)
        for _, feed in nodes.values():
            self.feed(feed)
        for kind, (node, _) in nodes.items():
            with self.subTest(kind):
                self.seen(f"{kind}.out", FIX, 30)
                self.seen(f"{kind}.out", " lat=52.520000 lon=13.410000 alt=35.0", 30)
                self.say(node, kind, "--pos")
                self.seen(f"{kind}.out", "...LAT: 52.5200 N", 10)
                date = self.seen(f"{kind}.out", "...DATE: ", 10, count=2)  # the first is the control's
                self.assertIn("...DATE: 2031.05.06 ", date)
                self.assertIn("[GPS]", date)
        for kind in ("fifo", "file"):  # a fifo or a file that has nothing for now is not a receiver that went away
            self.assertNotIn("node: serial1", (self.work / f"{kind}.err").read_text())
        # The line goes both ways: the pty's other side got the firmware's question and nothing else.
        side = nodes["pty"][1]
        # The line has the speed this build gives MeshCom's GPS (GPS_BAUDRATE_SETFIX in platformio.ini); a
        # new pty has 38400, and its other side shows what the node set.
        self.assertEqual(termios.tcgetattr(side)[4:6], [termios.B9600] * 2)
        self.assertEqual(os.read(side, 4096) if select.select([side], [], [], 0)[0] else b"", QUESTION)
        # A FIFO is a feed to read only: opened for writing too it would hand the node its own question
        # back, and the firmware's line of what it read as the answer would show it.
        self.assertNotIn("$PCAS06", self.seen("fifo.out", "gps.fail why=unknown text=", 10))

    def test_a_port_that_cannot_be_opened_is_named(self):
        # Nobody looked at the result of the open: the console had only the firmware's line on an unknown
        # GPS module, which reads like a wrong receiver. The node goes on without the port.
        gone = self.start("gone", "--net_off=1", f"--serial1={self.work / 'nothing'}")
        self.seen("gone.out", page.READY, 30)
        self.say(gone, "gone", "--gps on")
        self.seen("gone.err", f"node: serial1={self.work / 'nothing'}: No such file or directory", 20)
        self.say(gone, "gone", "--info")
        self.assertIsNone(gone.poll(), "the node ended")
        # Control: a port that is there gives no such line.
        there = self.gps_node("there", "fifo")[0]
        self.say(there, "there", "--info")
        self.assertNotIn("node: serial1=", (self.work / "there.err").read_text())

    def test_a_receiver_that_comes_late_or_was_unplugged_is_read_again(self):
        link = self.work / "receiver"  # as /dev/serial/by-id/...: the name stays, what it points to changes
        node = self.gps_node_at("node", link)
        null = self.gps_node_at("null", "/dev/null")

        def plugged_in():
            """The receiver's side of a line, when the node has opened it."""
            feed, line = os.openpty()
            name = os.ttyname(line)
            link.symlink_to(name)
            fds, end = f"/proc/{node.pid}/fd", time.monotonic() + 20
            while name not in subprocess.run(["ls", "-l", fds], capture_output=True, text=True).stdout:
                self.assertLess(time.monotonic(), end, "the node did not open the line")
                time.sleep(0.1)
            os.close(line)
            return feed

        def unplugged(feed):
            link.unlink()
            os.close(feed)

        for n in range(3):  # one that is gone again each time before it says anything is as good as not there
            unplugged(plugged_in())
        for n, (place, shown) in enumerate((("5231.200,N,01324.600,E", " lat=52.520000 lon=13.410000 "),
                                            ("4812.000,N,01622.200,E", " lat=48.200000 lon=16.370000 ")), 1):
            feed = plugged_in()
            for second in range(30):
                os.write(feed, pair(second, place=place))
                if shown in (self.work / "node.out").read_text(errors="replace"):
                    break
                time.sleep(1)
            self.seen("node.out", shown, 1)
            unplugged(feed)
            self.seen("node.err", "node: serial1: lost, opening it again", 20, count=n)
            time.sleep(3)  # away for some tries
        said = [line for line in (self.work / "node.err").read_text().splitlines() if "serial1" in line]
        self.assertEqual(said, [f"node: serial1={link}: No such file or directory"]
                         + ["node: serial1: opened", "node: serial1: lost, opening it again"] * 2)
        self.say(null, "null", "--info")
        self.assertNotIn("node: serial1", (self.work / "null.err").read_text())

    def test_sentences_with_a_wrong_checksum_give_no_fix(self):
        node, feed = self.gps_node("node", "pty")
        for second in range(10):  # written here, not by a thread: a feed that breaks fails the test
            bad = pair(second, wrong=1)
            self.assertEqual(os.write(feed, bad), len(bad))
            time.sleep(1)
        self.no_gps_yet(node, "node")
        # Control: the same sentences with the right checksum, on the same node.
        self.feed(feed)
        self.seen("node.out", FIX, 30)


if __name__ == "__main__":
    unittest.main()
