"""Proof on the built node that every text goes out once: nothing may leave a gateway that nobody said. Each row starts
a node its own way, lets one text come in from every side and counts what came out at every side. The M rows hold
MeshCom's own copies of today (something hands texts back to port 1799); they turn red when MeshCom changes, and say
what to do then. The rows run at the same time, each in a network namespace of its own (net.py), in the full set only;
the counting has its own check, always.

Every text has a word of its own and is short: port 1799 takes 254 bytes, and a node puts up to 183 bytes around a
text it hands out. A longer text could never come back, and the M rows would read 0 for that reason.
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
CHANGED = ("The texts came back and the node sent no copy: MeshCom has changed this. Expect none here and change the "
           "sentence in GUIDE.md part 8.\n")

# Sends its argument from port 1799 of the other machine to the node.
FROM_1799 = """import socket, sys
program = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
program.bind(("192.0.2.9", 1799))
program.sendto(sys.argv[1].encode(), ("192.0.2.1", 1799))"""

# What a container host does to a published port: new address in, new sender out.
REWRITE = """table ip published {
  chain out { type nat hook output priority -100; udp dport 1799 ip daddr 192.0.2.99 counter dnat to 192.0.2.1:1799; }
  chain behind { type nat hook postrouting priority 100; udp dport 1799 ip daddr 192.0.2.1 snat to 192.0.2.2:40000; }
}"""


def frame(number, sender, to, text):
    """A text as MeshCom puts it on the air."""
    body = b":" + struct.pack("<I", number) + b"\x05" + f"{sender}>{to}:{text}".encode() + b"\0\x04\x83"
    return body + struct.pack(">H", sum(body) & 0xFFFF) + b"\x29\x04a\x7e"


def word(text):
    """A text without the number MeshCom gives a direct one: `{003`, or `(003{204` in a copy."""
    return "ack" if re.fullmatch(r"\S+ *:ack\d+", text) else re.split("[({]", text)[0]


def texts(frames):
    """(number, sender, word) of each text among the frames."""
    for data in frames:
        call, _, rest = data[6:].partition(b">")
        if data[:1] == b":":
            text = rest.partition(b":")[2].partition(b"\0")[0].decode(errors="replace")
            yield data[1:5], call.split(b",")[0].decode(errors="replace"), word(text)


def count(up=(), air=(), console="", told=(), back=()):
    """How often each text is out, by (where, sender, word). "up", at the server: each frame counts. "air": the node's
    own texts, by message number, a repeat is normal there. The others have no sender and show that a text got there:
    "shown", the node's console on what it hands out over external UDP, "told" and "back", what a program beside it
    got and sent back."""
    sets = {"shown": re.findall(r'\[EXT\] Out:.*?"msg":"(.*?)"', console), "told": told, "back": back}
    return Counter([("up", sender, w) for _, sender, w in texts(up)]
                   + [("air", sender, w) for _, sender, w in set(texts(air)) if sender == NODE]
                   + [(where, "", w) for where, got in sets.items() for w in {word(text) for text in got}])


def faults(out, wanted):
    """What differs, in words; nothing when all of `wanted` is there and no other text left the node."""
    more = {key: n for key, n in (out - wanted).items() if key[1]}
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
    message back unchanged that is not the node's own. `told` keeps the texts it got, `back` those it sent back."""

    def __init__(self, case, node, answers):
        self.node, self.answers, self.told, self.back = node, answers, [], []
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
            self.told.append(message["msg"])
            if self.answers and message.get("src_type") != "node":
                self.udp.sendto(data, self.node)
                self.back.append(message["msg"])


# Each row's function and how it is told. `targets`: the external UDP targets, one after the other on the running node;
# `listen`: on all addresses, on all but with another port for 1799, or on an address of its own; `program`: what one
# beside the node does with a text; `copies`: the texts MeshCom sends once more today, under the node's call.
ROWS = {
    "1 own addresses, radio": ("texts", {"targets": ("127.0.0.1", "192.0.2.2"), "radio": True}),
    "2 other port, program": ("texts", {"listen": "port", "program": "listens", "radio": True}),
    "3 own address, program": ("texts", {"listen": "address", "program": "listens"}),
    "4 other machine": ("texts", {"targets": ("192.0.2.9",), "radio": True}),
    "5 gateway off": ("texts", {"radio": True, "gateway": False}),
    "6 no filter": ("no_filter", {}),
    "M1 sent back": ("texts", {"listen": "port", "program": "answers", "copies": ("group", "other", "else", "all")}),
    "M2 as in a container": ("container", {}),
    "M3 second node": ("second_node", {}),
}


class Counting(unittest.TestCase):
    def test_each_text_counts_where_it_is(self):
        ack = f"{FAR:9}:ack001"
        up = [*[frame(1, NODE, "*", "typed")] * 2, frame(2, NODE, FAR, ack), frame(2, NODE, "*", "typed"),
              frame(3, NODE, "*", "untyped"), frame(4, MATE, "*", "aired"), b"!" + frame(5, NODE, "*", "typed")[1:]]
        air = [frame(1, NODE, "*", "typed"), frame(1, NODE, "*", "typed"), frame(6, NODE, "*", "typed"),
               frame(7, FAR, "*", "all")]
        console = '[EXT] Out:{"msg":"else{004"}\n[EXT] Out:{"msg":"else(004{204"}\n[EXT] Inc:{"msg":"typed"}\n'
        out = count(up, air, console, ["typed", "typed"], ["all"])
        self.assertEqual(out, Counter({
            ("up", NODE, "typed"): 3, ("up", NODE, "ack"): 1, ("up", NODE, "untyped"): 1, ("up", MATE, "aired"): 1,
            ("air", NODE, "typed"): 2, ("shown", "", "else"): 1, ("told", "", "typed"): 1, ("back", "", "all"): 1}))
        self.assertEqual(faults(out, out), "")
        self.assertIn("missing: {('back', '', 'end'): 1}", faults(out, out + Counter([("back", "", "end")])))
        once = Counter(dict.fromkeys(out, 1)) - Counter([("told", "", "typed")])
        self.assertEqual(faults(out, once), f"too much: { {('up', NODE, 'typed'): 2, ('air', NODE, 'typed'): 1} }")


class Once(softnode.Case):
    beside = None

    def test_every_text_goes_once(self):
        name = os.environ.get("SOFTNODE_ROW")
        if name:
            if in_own_namespace(self):
                way, how = ROWS[name]
                getattr(self, way)(**how)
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
                     *((self.beside.told, self.beside.back) if self.beside else ()))

    def wait_for(self, wanted, why=""):
        """Back when all of `wanted` is out."""
        end = time.monotonic() + 40
        while wanted - self.out():
            self.assertLess(time.monotonic(), end, why + faults(self.out(), wanted))
            time.sleep(0.1)

    def exactly(self, wanted, copies=()):
        """All of `wanted` is out and, beside the copies MeshCom makes today, nothing else. The last text of `wanted`
        went in behind all that came back: when it is out everywhere, they are through."""
        self.wait_for(wanted)
        out = self.out()
        changed = copies and not faults(out, wanted)
        self.assertEqual(faults(out, wanted + Counter(copies)), "", CHANGED if changed else "")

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

    def start_mate(self):
        """R, a node on the air without a network."""
        mate = self.start("R", "--net_off=1", "--radio=unix:air/R.radio")
        self.seen("R.out", READY, 30)
        self.say(mate, "R", "--mesh off", f"--setcall {MATE}")
        return mate

    def aired(self, mate, node, text):
        """R says `text` on the air, again when it was lost: a node that sends itself hears nothing, as on a board."""
        ends = re.compile(rf" TX R (#\d+) .*hex=\w*{text.encode().hex()}.*\n(?:.*\n)*?.* (RX|LOST) {node} \1 ")

        def said():
            return [how for _, how in ends.findall((self.work / "air/air.log").read_text())]

        while "RX" not in (before := said()):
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
        if radio:
            self.air("node N\nnode R\nlink N R rssi=-90 snr=8\n")
            place = [*(place or [f"--net_port_1990={softnode.free_port()}"]), "--radio=unix:air/N.radio"]
            mate = self.start_mate()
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
        wanted = Counter()
        for n, target in enumerate(targets, 1):
            if n > 1:
                self.say(node, "N", f"--extudpip {target}")
            self.seen("N.out", f"now sending   to IP {target}", 30)
            if radio:
                self.aired(mate, "N", f"aired{n}")
                wanted.update([("shown", "", f"aired{n}"), *[("told", "", f"aired{n}")] * bool(program),
                               *[("up", MATE, f"aired{n}")] * gateway])
            served = SERVED if gateway else {}
            for i, (text, to) in enumerate(served.items(), 10 * n):
                self.servers.send(i, to, f"{text}{n}" + (f"{{{i:03d}" if to.startswith("XX") else ""))
                wanted.update((hand, "", f"{text}{n}") for hand in hands + ["back"] * (program == "answers"))
            if gateway:  # the node acknowledges the direct one
                wanted.update((way, NODE, "ack") for way in ways)
            self.say(node, "N", f"::typed{n}")
            status, _, _ = fetch(here, self.web, f"/?sendmessage&tocall=*&message=page{n}")
            self.assertEqual(status, 200, "the page did not take the text")
            program_says(f"program{n}")
            for text in ("typed", "page", "program"):
                wanted.update([*((way, NODE, f"{text}{n}") for way in ways), *((h, "", f"{text}{n}") for h in hands)])
            self.wait_for(wanted)
            program_says(f"end{n}")
            wanted.update([*((way, NODE, f"end{n}") for way in ways), *((h, "", f"end{n}") for h in hands)])
            self.exactly(wanted, [("up", NODE, f"{text}{n}") for text in copies])

    def no_filter(self):
        """The kernel's filter on the port needs the loopback by its name. Without the filter the port stays closed."""
        self.network()
        for command in (["lo", "down"], ["lo", "name", "other"], ["other", "up"]):
            subprocess.run(["ip", "link", "set", *command], check=True)
        node = self.start_node("127.0.0.1")
        self.assertIn("No such device", self.seen("N.err", "cannot open port 1799", 20))
        self.assertNotIn(":1799", " ".join(internet_sockets(node.pid)))
        self.say(node, "N", "::typed", "::end")
        self.exactly(Counter([("up", NODE, "typed"), ("up", NODE, "end")]))

    def container(self):
        """Port 1799 published as a container host does it: what the node sends to 192.0.2.99 comes back to it from
        another address and port, so for the kernel it is a stranger's. Today that has no end: 20 stand for it.
        Once it has an end, a last text behind "typed" and `exactly` do for this row too."""
        self.network()
        subprocess.run(["ip", "route", "add", "192.0.2.99", "dev", "here"], check=True)
        subprocess.run(["nft", "-f", "-"], input=REWRITE, text=True, check=True)
        node = self.start_node("192.0.2.99")
        self.seen("N.out", "now sending   to IP 192.0.2.99", 30)
        self.say(node, "N", "::typed")
        self.wait_for(Counter({("up", NODE, "typed"): 1}))
        until(self, lambda: "packets 0 " not in subprocess.run(["nft", "list", "ruleset"], capture_output=True,
              text=True, check=True).stdout, 20, "nothing came back")
        self.wait_for(Counter({("up", NODE, "typed"): 2}), CHANGED)
        self.wait_for(Counter({("up", NODE, "typed"): 20}))

    def second_node(self):
        """G, a node on another machine, hears R on the air and has this node as its external UDP target."""
        run = self.network(cable=True)
        self.start_node("192.0.2.8")  # nobody: with G as its target the copies would have no end
        self.air("node G\nnode R\nlink G R rssi=-90 snr=8\n")
        mate = self.start_mate()
        (self.work / "there").write_text(f"#!/bin/sh\nexec {' '.join(run)} {softnode.NODE} \"$@\"\n")
        (self.work / "there").chmod(0o755)
        second = self.start("G", "--radio=unix:air/G.radio", program=self.work / "there")
        self.seen("G.out", READY, 30)
        self.say(second, "G", "--setcall XX1GGG-1", "--setssid linux", "--setpwd linux", "--extudpip 192.0.2.1",
                 "--extudp on")
        self.seen("G.out", "now sending   to IP 192.0.2.1", 60)
        self.aired(mate, "G", "aired")
        self.assertIn('"msg":"aired"', self.seen("G.out", "[EXT] Out:", 30))
        self.say(second, "G")  # G's loop has gone on: the text has left G
        free = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(free.close)
        free.sendto(b'{"type":"msg","dst":"*","msg":"end"}', ("127.0.0.1", 1799))
        self.exactly(Counter([("up", NODE, "end"), ("shown", "", "end")]), [("up", NODE, "aired")])


if __name__ == "__main__":
    unittest.main()
