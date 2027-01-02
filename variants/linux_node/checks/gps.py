#!/usr/bin/env python3
"""Proofs of the firmware's GPS port on the built node (`--serial1=<port>`): a fix, the position and the date
come from a pty, from a FIFO and from what is appended to a file, also when they start long after the node;
a receiver that MeshCom sets to another speed is read at that speed; sentences with a wrong checksum give no fix;
a long file of something else does not hold up the node.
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

SEARCH = "gps.detect what=pins"  # MeshCom starts to look for a receiver, at one speed after the other
NO_RECEIVER = "gps.fail what=detect"  # the end of a search that found none
FIX = "gps.fix fix=yes sats=8 hdop=0.9"  # the firmware's line after `--gpsdebug on`, with the fix that feed() gives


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
            path.write_bytes(pair(0, place="4812.000,N,01622.200,E") * 100)  # from before the node's start: no news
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
        self.say(node, name, "--gps on", "--gpsdebug on", seconds=40)  # the console waits for the search, 13 s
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
        """The node has looked for a receiver, has never had a fix, and its position page has neither a place
        nor a GPS date."""
        self.seen(f"{name}.out", NO_RECEIVER, 30)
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
        # A FIFO opened for writing too would hand the node its own question back, and the firmware's line of
        # what it read as the answer would show it.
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

    def test_a_receiver_that_is_told_another_speed_is_read_then_and_after_a_restart(self):
        # A made-up L76K at 9600 baud: it answers MeshCom's question for its type, goes on at 38400 baud when it is
        # told to, and keeps that. At another speed than its own it hears nothing, and what it sends is no text. Its
        # place is another one at 38400 baud: a fix from before does not count.
        side, line = os.openpty()
        self.addCleanup(os.close, side)
        self.addCleanup(os.close, line)
        speed = termios.B9600
        for name in ("first", "second"):
            node = self.start(name, "--net_off=1", f"--serial1={os.ttyname(line)}")
            self.seen(f"{name}.out", page.READY, 30)
            termios.tcflush(line, termios.TCIFLUSH)  # a real line keeps nothing for a node that has ended
            node.stdin.write(b"--gps on\n--gpsdebug on\n")
            node.stdin.flush()
            self.seen(f"{name}.out", SEARCH, 20)
            heard, end, due = b"", time.monotonic() + 40, 0
            while not self.count(f"{name}.out", " lat=48.200000 lon=16.370000 "):
                self.assertLess(time.monotonic(), end, f"{name}: no fix")
                same = termios.tcgetattr(side)[5] == speed
                if select.select([side], [], [], 0.05)[0]:
                    heard = heard + os.read(side, 4096) if same else b""
                if b"$PCAS06,0*1B" in heard:
                    os.write(side, sentence("GPTXT,01,01,02,SW=TEST").encode())
                    heard = b""
                if b"$PCAS01,3*1F" in heard:
                    speed, heard = termios.B38400, b""
                if time.monotonic() > due:
                    due = time.monotonic() + 1
                    place = "4812.000,N,01622.200,E" if speed == termios.B38400 else "5231.200,N,01324.600,E"
                    os.write(side, pair(int(end - due), place=place) if same else b"\x80\xf8" * 20)
            self.assertEqual(speed, termios.B38400, "the receiver was not told another speed")
            node.terminate()
            node.wait(10)

    def test_sentences_with_a_wrong_checksum_give_no_fix(self):
        node, feed = self.gps_node("node", "pty")
        # A feed that says something makes the node look again, but only once in 10 minutes.
        for second in range(60):  # written here, not by a thread: a feed that breaks fails the test
            bad = pair(second, wrong=1)
            self.assertEqual(os.write(feed, bad), len(bad))
            time.sleep(1)
            if self.count("node.out", NO_RECEIVER) == 2 and second > 17:
                break
        self.no_gps_yet(node, "node")
        self.assertEqual(self.count("node.out", SEARCH), 2)
        # A pause changes nothing: a stray byte now and then would keep the node searching.
        time.sleep(11)
        os.write(feed, pair(0, wrong=1))
        time.sleep(2)
        self.assertEqual(self.count("node.out", SEARCH), 2)
        # Control: the same sentences with the right checksum, on the same node, when the user asks for the search.
        self.feed(feed)
        self.say(node, "node", "--gps reset", seconds=40)
        self.seen("node.out", FIX, 40)

    def test_what_comes_at_once_into_a_file_is_enough_to_find_the_receiver(self):
        # Nothing follows while MeshCom looks again. It asks the receiver for its type then and drops what waits, as
        # on a board: the fix is from the sentences that come after that, without another search. Of 1 GB only the end is read.
        node, feed = self.gps_node("node", "file")
        self.no_gps_yet(node, "node")
        os.truncate(feed, 1 << 30)  # zeros that take no room on the disk
        with open(feed, "ab") as to:
            to.write(b"".join(pair(second) for second in range(30)))
        self.seen("node.out", "gps.detect what=baud", 30)
        self.feed(feed)
        self.seen("node.out", FIX, 30)
        self.assertEqual(self.count("node.out", SEARCH), 2)

    def test_a_long_file_does_not_hold_up_the_node(self):
        # Without a receiver in it the file is read on after the search, a little in each round of the node's loop:
        # all of it at once would take minutes, and the console, the page and the radio would wait.
        node, feed = self.gps_node("node", "file")
        self.seen("node.out", NO_RECEIVER, 30)
        os.truncate(feed, 1 << 30)  # 1 GB of zeros that take no room on the disk
        self.seen("node.out", SEARCH, 5, count=2)
        self.seen("node.out", NO_RECEIVER, 30, count=2)
        for _ in range(3):
            self.say(node, "node", "--info", seconds=5)


if __name__ == "__main__":
    unittest.main()
