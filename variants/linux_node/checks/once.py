"""Proof on the built node that every text goes out once: nothing may leave a gateway that nobody said. Each row
starts a node its own way, lets one text come in from every side and counts what left for the server and the air. In
row 7 a program hands the texts back, and MeshCom sends most of them once more: when MeshCom stops that,
`copies` gets empty. The rows run at the same time, each in a network namespace of its own (net.py), in the full set
only; the counting has its own check, always.

Every text has a word of its own and is short: port 1799 takes 254 bytes, and a node puts about 180 bytes around a
text it hands out. A longer text could never come back.
"""
import json
import os
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import unittest
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

from gateway import DATA_HEAD, StandIns, until
from net import in_own_namespace, internet_sockets
from page import READY, fetch

import softnode

NODE, FAR, MATE = "XX1NNN-1", "XX9ZZZ-9", "XX1RRR-3"  # the node, a station behind the server, one on the air
SERVED = {"group": "260", "other": "999", "direct": NODE, "else": "XX8ZZZ-8", "all": "*"}  # {word: to} of FAR's texts

# Sends its argument from port 1799 of the other machine to the node.
FROM_1799 = """import socket, sys
program = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
program.bind(("192.0.2.9", 1799))
program.sendto(sys.argv[1].encode(), ("192.0.2.1", 1799))"""


def frame(number, sender, to, text):
    """A text as MeshCom puts it on the air."""
    body = b":" + struct.pack("<I", number) + b"\x05" + f"{sender}>{to}:{text}".encode() + b"\0\x04\x83"
    return body + struct.pack(">H", sum(body) & 0xFFFF) + b"\x29\x04a\x7e"


def word(to, text):
    """A text without the number this node gives one to a call sign, `{204`. A copy keeps the first one's: `(003`."""
    numbered = re.search("[A-Z]", to) and ":ack" not in text
    return re.sub(r"\{\d{3}$", "", text) if numbered else text


def texts(frames):
    """(number, sender, to, word) of each text among the frames."""
    for data in frames:
        call, _, rest = data[6:].partition(b">")
        if data[:1] == b":":
            to, _, text = rest.partition(b"\0")[0].decode(errors="replace").partition(":")
            yield data[1:5], call.split(b",")[0].decode(errors="replace"), to, word(to, text)


def count(up=(), air=(), console="", told=()):
    """How often each text is out, by (where, sender, to, word). "up", at the server: each frame counts. "air": the
    node's own texts, by message number, a repeat is normal there. The others have no sender and are not counted, they
    show that a text got there, for whom and with its number: "shown" and "taken", the node's console on what it hands
    out and what it took over external UDP, "told", what a program beside it got."""
    said = r'ext\.%s .*?\\"dst\\": ?\\"(.*?)\\".*?\\"msg\\": ?\\"(.*?)\\"'
    sets = {"shown": re.findall(said % "tx kind=out", console), "taken": re.findall(said % "rx", console), "told": told}
    return Counter([("up", *text) for _, *text in texts(up)]
                   + [("air", *text) for _, *text in set(texts(air)) if text[0] == NODE]
                   + [(where, "", *text) for where, got in sets.items() for text in set(got)])


def faults(out, wanted):
    """What differs, in words; nothing when all of `wanted` is there and no other text left the node."""
    more = {key: n for key, n in (out - wanted).items() if key[0] in ("up", "air")}
    return "; ".join(f"{what}: {n}" for what, n in (("missing", dict(wanted - out)), ("too much", more)) if n)


class Server(StandIns):
    """The stand-ins, with MeshCom's server answering each KEEP (or the node takes it for gone after 65 s and sends
    held texts again) and able to send a text to the node."""

    def meshcom(self, udp, data, sender):
        self.way = udp, sender
        super().meshcom(udp, data, sender)
        if data.startswith(b"KEEP"):
            udp.sendto(b"BEAT", sender)

    def frames(self):
        return [data[DATA_HEAD:] for data in self.server if data.startswith(b"DATA")]

    def send(self, number, to, text):
        self.way[0].sendto(b"GATE" + frame(number, FAR, to, text), self.way[1])


class Beside:
    """A program that holds port 1799 on 127.0.0.1 and talks to the node from there. With `answers` it sends each
    message back unchanged that is not the node's own. `told` keeps (to, text) of those it got."""

    def __init__(self, case, node, answers):
        self.node, self.answers, self.told = node, answers, []
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        case.addCleanup(self.udp.close)
        self.udp.bind(("127.0.0.1", 1799))
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        while True:
            try:
                data = self.udp.recv(4000)
            except OSError:  # the row is over
                return
            message = json.loads(data)
            if message.get("type") != "msg":
                continue
            self.told.append((message["dst"], message["msg"]))
            if self.answers and message.get("src_type") != "node":
                self.udp.sendto(data, self.node)


# What each row gives texts(). `targets`: the external UDP targets, one after the other on the running node; `listen`:
# on all addresses, on all but with another port for 1799, on an address of its own, or with one for UDP alone, which is
# its target; `program`: what one beside the node does with a text; `copies`: the texts MeshCom sends once more, under
# the node's call.
ROWS = {
    "1 own addresses, radio": {"targets": ("127.0.0.1", "192.0.2.2"), "radio": True},
    "2 other port, program": {"listen": "port", "program": "listens", "radio": True},
    "3 own address, program": {"listen": "address", "program": "listens"},
    "4 other machine": {"targets": ("192.0.2.9",), "radio": True},
    "5 gateway off": {"radio": True, "gateway": False},
    "6 no filter": None,  # no_filter()
    "7 sent back": {"listen": "port", "program": "answers", "copies": ("group", "other", "else", "all")},
    "8 own UDP address": {"listen": "udp", "radio": True},
}


class Counting(unittest.TestCase):
    def test_each_text_counts_where_it_is(self):
        ack = f"{FAR:9}:ack001"
        up = [*[frame(1, NODE, "*", "typed")] * 2, frame(2, NODE, FAR, ack), frame(2, NODE, "*", "typed"),
              frame(3, NODE, "999", "typed"), frame(3, NODE, "*", "typed(broken"), frame(4, MATE, "*", "aired"),
              b"!" + frame(5, NODE, "*", "typed")[1:], frame(8, "", "*", "typed"), frame(9, NODE, "*", "typed{123"),
              frame(10, NODE, FAR, ack + "{123"), frame(11, NODE, FAR, "else(004{204"),
              frame(12, NODE, FAR, "else(004{2041")]
        air = [frame(1, NODE, "*", "typed"), frame(1, NODE, "*", "typed"), frame(6, NODE, "*", "typed"),
               frame(7, FAR, "*", "all")]
        console = "".join(f'I ext.{way} text="{{\\"dst\\":{gap}\\"{to}\\",\\"msg\\":{gap}\\"{text}\\"}}"\n'
                          for way, gap, to, text in (("tx kind=out len=9", "", MATE, "else{004"),
                                                     ("tx kind=out len=9", "", MATE, "else(004{204"),
                                                     ("rx", " ", "*", "typed{1"), ("tx kind=ack len=9", "", "*", "no")))
        out = count(up, air, console, [("*", "typed"), ("*", "typed")])
        self.assertEqual(out, Counter({
            ("up", NODE, "*", "typed"): 3, ("up", NODE, FAR, ack): 1, ("up", NODE, "999", "typed"): 1,
            ("up", NODE, "*", "typed(broken"): 1, ("up", MATE, "*", "aired"): 1, ("air", NODE, "*", "typed"): 2,
            ("up", "", "*", "typed"): 1, ("up", NODE, "*", "typed{123"): 1, ("up", NODE, FAR, ack + "{123"): 1,
            ("up", NODE, FAR, "else(004"): 1, ("up", NODE, FAR, "else(004{2041"): 1, ("shown", "", MATE, "else{004"): 1,
            ("shown", "", MATE, "else(004{204"): 1, ("taken", "", "*", "typed{1"): 1, ("told", "", "*", "typed"): 1}))
        self.assertEqual(faults(out, out), "")
        for to, text in (("*", "typed{2"), ("999", "typed{1")):  # a returned text with another number, for another one
            self.assertIn("missing: ", faults(out, out + Counter([("taken", "", to, text)])))
        self.assertIn("too much: {('up', '', '*', 'typed'): 1}", faults(out, out - Counter([("up", "", "*", "typed")])))
        once = Counter(dict.fromkeys(out, 1)) - Counter([("told", "", "*", "typed")])
        self.assertEqual(faults(out, once),
                         f"too much: { {('up', NODE, '*', 'typed'): 2, ('air', NODE, '*', 'typed'): 1} }")


class Once(softnode.Case):
    beside = None

    def test_every_text_goes_once(self):
        name = os.environ.get("SOFTNODE_ROW")
        if name:
            if in_own_namespace(self):
                self.texts(**ROWS[name]) if ROWS[name] else self.no_filter()
            return
        if not softnode.FULL:
            self.skipTest("takes about a minute: in the full set only")
        with ThreadPoolExecutor(len(ROWS)) as pool:
            for name, done in [(name, pool.submit(self.run_row, name)) for name in ROWS]:
                with self.subTest(row=name):
                    ended = done.result()
                    self.assertEqual(ended.returncode, 0, ended.stderr)

    def run_row(self, name):
        """A row in a namespace of its own: this same test, told by SOFTNODE_ROW which row it is."""
        work = self.work / name.split(",")[0].replace(" ", "-")
        return subprocess.run(
            ["unshare", "-rmn", sys.executable, __file__, self.id().split(".", 1)[1]], capture_output=True, text=True,
            env=dict(os.environ, SOFTNODE_NAMESPACE="1", SOFTNODE_ROW=name, SOFTNODE_WORK=str(work)))

    def out(self):
        log = self.work / "air/air.log"
        air = re.findall(r" TX N #.* hex=(\w+)", log.read_text()) if log.exists() else ()
        return count(self.servers.frames(), map(bytes.fromhex, air), (self.work / "N.out").read_text(errors="replace"),
                     self.beside.told if self.beside else ())

    def wait_for(self, wanted):
        """Back when all of `wanted` is out."""
        end = time.monotonic() + 40
        while wanted - self.out():
            self.assertLess(time.monotonic(), end, faults(self.out(), wanted))
            time.sleep(0.1)

    def exactly(self, wanted):
        """All of `wanted` is out and nothing else. The last text of `wanted` went in behind all that came back: when
        it is out everywhere, they are through."""
        self.wait_for(wanted)
        self.assertEqual(faults(self.out(), wanted), "")

    def network(self, cable=False):
        """A PC in a network: MeshCom shows 192.0.2.1 as the node's own address and refuses it as the target. With
        `cable` the other end is another machine, 192.0.2.9; gives what runs a command there."""
        run, peer = [], ["dummy"]
        if cable:
            there = subprocess.Popen(["unshare", "-n", "sleep", "infinity"])
            self.addCleanup(there.wait)
            self.addCleanup(there.kill)
            until(self, lambda: os.readlink(f"/proc/{there.pid}/ns/net") != os.readlink("/proc/self/ns/net"), 10,
                  "no second network namespace")
            run = ["nsenter", "-t", str(there.pid), "-n"]
            peer = ["veth", "peer", "name", "there", "netns", str(there.pid)]
        commands = [["link", "add", "here", "type", *peer], ["address", "add", "192.0.2.1/24", "dev", "here"],
                    ["address", "add", "192.0.2.2/24", "dev", "here"], ["link", "set", "here", "up"]]
        for command in commands:
            subprocess.run(["ip", *command], check=True)
        if cable:
            for command in (["address", "add", "192.0.2.9/24", "dev", "there"], ["link", "set", "there", "up"]):
                subprocess.run([*run, "ip", *command], check=True)
        return run

    def start_node(self, target, *place, gateway=True):
        """The node under test and its server; back after MeshCom's own restart, a gateway when the server heard it.
        Without a `place` it listens on all addresses; its port for the server is another one, the stand-in has 1990."""
        self.servers = Server(self, softnode.address(9), int(time.time()))
        self.web = softnode.free_port()
        node = self.start("N", f"--net_port_80={self.web}", *(place or [f"--net_port_1990={softnode.free_port()}"]))
        self.seen("N.out", READY, 30)
        self.say(node, "N", f"--setcall {NODE}", "--setgrc 260", "--webserver on", "--setssid linux",
                 "--setpwd linux", f"--extudpip {target}", "--extudp on", *(["--gateway on"] if gateway else []))
        self.seen("N.out", READY, 60, count=2)
        if gateway:
            until(self, lambda: self.servers.nodes, 60, "the server stand-in did not hear the node")
        return node

    def aired(self, mate, text):
        """R says `text` on the air, again when it was lost: a node that sends itself hears nothing, as on a board."""
        ends = re.compile(rf" TX R (#\d+) .*hex=\w*{text.encode().hex()}.*\n(?:.*\n)*?.* (RX|LOST) N \1 ")

        def said():
            return [how for _, how in ends.findall((self.work / "air/air.log").read_text())]

        while "RX" not in (before := said()):
            self.assertLess(len(before), 10, f"N heard none of R's tries of '{text}'")
            self.say(mate, "R", f"::{text}")
            until(self, lambda: len(said()) > len(before), 40, f"R did not send '{text}'")

    def texts(self, targets=("127.0.0.1",), listen="all", radio=False, gateway=True, program=None, copies=()):
        """For each target one text from every side, and behind them the last one."""
        run = self.network(cable="192.0.2.9" in targets)
        here, port, place = "127.0.0.1", 1799, []
        if listen == "port":
            port = softnode.free_port()
            place = [f"--net_port_1990={softnode.free_port()}", f"--net_port_1799={port}"]
        elif listen == "address":
            here = softnode.address(2)
            place = [f"--net_addr={here}"]
        elif listen == "udp":
            place = [f"--net_udp_addr={here}"]
        if radio:
            self.air("node N\nnode R\nlink N R rssi=-90 snr=8\n")
            place = [*(place or [f"--net_port_1990={softnode.free_port()}"]), "--radio=unix:air/N.radio"]
            mate = self.start("R", "--net_off=1", "--radio=unix:air/R.radio")
            self.seen("R.out", READY, 30)
            self.say(mate, "R", "--mesh off", f"--setcall {MATE}")
        if program:
            self.beside = Beside(self, (here, port), program == "answers")
        node = self.start_node(targets[0], *place, gateway=gateway)
        free = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(free.close)

        def program_says(text):
            data = json.dumps({"type": "msg", "dst": "*", "msg": text}).encode()
            if run:
                subprocess.run([*run, sys.executable, "-c", FROM_1799, data], check=True)
            else:
                (self.beside.udp if self.beside else free).sendto(data, (here, port))

        ways = ["up"] * gateway + ["air"] * radio
        hands = ["shown"] + ["told"] * bool(program)

        def got(text, to="*"):
            return [(hand, "", to, text) for hand in hands]

        def sent(text, to="*"):
            return [(way, NODE, to, text) for way in ways]

        wanted = Counter()
        for n, target in enumerate(targets, 1):
            if n > 1:
                self.say(node, "N", f"--extudpip {target}")
            self.seen("N.out", f"ext.state what=send ip={target} ", 30)
            if radio:
                self.aired(mate, f"aired{n}")
                wanted.update(got(f"aired{n}") + [("up", MATE, "*", f"aired{n}")] * gateway)
            for i, (text, to) in enumerate(SERVED.items() if gateway else (), 10 * n):
                call = to.startswith("XX")
                served = f"{text}{n}" + f"{{{i:03d}" * call
                self.servers.send(i, to, served)
                wanted.update(got(served, to) + [("taken", "", to, served)] * (program == "answers"))
                if to == NODE:  # the node acknowledges it
                    wanted.update(sent(f"{FAR:9}:ack{i:03d}", FAR))
                if text in copies:
                    wanted["up", NODE, to, f"{text}{n}" + f"({i:03d}" * call] += 1
            self.say(node, "N", f"::typed{n}")
            status, _, _ = fetch(here, self.web, f"/?sendmessage&tocall=*&message=page{n}")
            self.assertEqual(status, 200, "the page did not take the text")
            program_says(f"program{n}")
            for text in (f"typed{n}", f"page{n}", f"program{n}"):
                wanted.update(got(text) + sent(text))
            self.wait_for(wanted)
            program_says(f"end{n}")
            wanted.update(got(f"end{n}") + sent(f"end{n}"))
            self.exactly(wanted)

    def no_filter(self):
        """The kernel's filter on the port needs the loopback by its name. Without the filter the port stays closed."""
        self.network()
        for command in (["lo", "down"], ["lo", "name", "other"], ["other", "up"]):
            subprocess.run(["ip", "link", "set", *command], check=True)
        node = self.start_node("127.0.0.1")
        self.assertIn("No such device", self.seen("N.err", "cannot open port 1799", 20))
        self.assertNotIn(":1799", " ".join(internet_sockets(node.pid)))
        self.say(node, "N", "::typed", "::end")
        self.exactly(Counter([("up", NODE, "*", "typed"), ("up", NODE, "*", "end")]))


if __name__ == "__main__":
    unittest.main()
