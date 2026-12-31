"""Proof of the gateway part on the built node, with every server a stand-in inside this test: MeshCom's
server (UDP), a time server (NTP), an APRS-IS server and the name server that names them. The test runs in a
network namespace of its own (net.py), which has a loopback and nothing else: whatever a node does here, no
packet reaches a real server.
"""
import os
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import unittest

from net import NAME_SERVER, in_own_namespace
from page import PASSWORD, READY, fetch, login

import softnode

NAMES = {"meshcom.oevsv.at", "pool.ntp.org"}  # MeshCom's server and time server of its default country row
NTP_TO_UNIX = 2208988800  # NTP counts seconds from 1900
DATA_HEAD = 36  # a node's DATA datagram: this head, then the frame; the server passes it on as GATE + frame
TELE = b'{"type":"tele","temp":21.5,"hum":55,"press":1013.2}'  # MeshCom's external UDP: values for a report


# Sends a text for all from port 1799 to the node at 192.0.2.1.
PROGRAM = """import socket
program = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
program.bind(("192.0.2.9", 1799))
program.sendto(b'{"type":"msg","dst":"*","msg":"from afar"}', ("192.0.2.1", 1799))"""


def until(case, sign, seconds, why):
    """Waits until sign() is true, never for a fixed time; fails with `why` after `seconds`."""
    end = time.monotonic() + seconds
    while not sign():
        case.assertLess(time.monotonic(), end, why)
        time.sleep(0.1)


class StandIns:
    """The servers of the proof on one address. Each keeps what it gets; `relay` and `ntp` switch an answer on or
    off. The time server says nothing at first, then always `day`."""

    def __init__(self, case, address, day):
        self.address, self.day, self.relay, self.ntp = address, day, True, False
        self.names, self.server, self.aprs, self.radio = set(), [], bytearray(), bytearray()
        self.nodes = set()
        for where, answer in (((NAME_SERVER, 53), self.name), ((address, 1990), self.meshcom),
                              ((address, 123), self.time)):
            udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            case.addCleanup(udp.close)
            udp.bind(where)
            threading.Thread(target=self.datagrams, args=(udp, answer), daemon=True).start()
        for port, kept, banner in ((14580, self.aprs, b"# stand-in\r\n"), (0, self.radio, b"")):
            listener = socket.create_server((address, port))
            case.addCleanup(listener.close)
            threading.Thread(target=self.connections, args=(listener, kept, banner), daemon=True).start()
        self.radio_port = listener.getsockname()[1]

    @staticmethod
    def datagrams(udp, answer):
        while True:
            try:
                answer(udp, *udp.recvfrom(2000))
            except OSError:  # the test is over
                return

    @staticmethod
    def connections(listener, kept, banner):
        """Keeps what comes. With a banner it speaks as an APRS-IS server: first, and again after the login
        line; MeshCom's client waits for both. The radio's listener says nothing."""
        def read(connection):
            try:
                with connection:
                    connection.sendall(banner)
                    came = b""
                    while data := connection.recv(2000):
                        kept.extend(data)
                        logged_in, came = b"\n" in came, came + data
                        if banner and not logged_in and b"\n" in came:  # the login is the first line
                            connection.sendall(b"# logresp XX1AAA-13 verified, server STAND-IN\r\n")
            except OSError:  # the node was ended
                pass
        while True:
            try:
                threading.Thread(target=read, args=(listener.accept()[0],), daemon=True).start()
            except OSError:
                return

    def name(self, udp, question, sender):
        """Every question for an address gets the stand-ins' own; the names asked are kept."""
        end, labels = 12, []
        while question[end]:
            labels.append(question[end + 1:end + 1 + question[end]].decode())
            end += 1 + question[end]
        self.names.add(".".join(labels))
        address = struct.unpack(">H", question[end + 1:end + 3])[0] == 1
        udp.sendto(question[:2] + b"\x81\x80" + question[4:6] + (b"\0\1" if address else b"\0\0") + bytes(4)
                   + question[12:end + 5]
                   + (b"\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4" + socket.inet_aton(self.address) if address else b""), sender)

    def meshcom(self, udp, data, sender):
        self.nodes.add(sender)
        self.server.append(data)
        if data.startswith(b"DATA") and self.relay:
            for node in self.nodes - {sender}:
                udp.sendto(b"GATE" + data[DATA_HEAD:], node)

    def time(self, udp, question, sender):
        stamp = struct.pack(">II", self.day + NTP_TO_UNIX, 0)
        if self.ntp:
            udp.sendto(b"\x24\x01\x06\xec" + bytes(8) + b"LOCL" + stamp + question[40:48] + stamp + stamp, sender)


class Gateway(softnode.Case):
    def test_two_gateway_nodes_talk_to_stand_ins_only(self):
        if not in_own_namespace(self):
            return
        a, b, web = softnode.address(1), softnode.address(2), softnode.free_port()
        # The time server's answer: noon UTC two days ahead, so its date is neither the PC's nor moved by a
        # time zone or a slow run.
        day = (int(time.time()) // 86400 + 2) * 86400 + 43200
        servers = StandIns(self, softnode.address(9), day)
        s = servers.address
        # A has a radio on TCP (a listener that says nothing) and reports weather to APRS-IS; B has no radio.
        nodes = {"A": self.start("A", f"--net_addr={a}", f"--net_port_80={web}",
                                 f"--radio=tcp:{s}:{servers.radio_port}"),
                 "B": self.start("B", f"--net_addr={b}", f"--net_port_80={web}")}
        for name, call in (("A", "XX1AAA-1"), ("B", "XX1BBB-2")):
            self.assertTrue(self.wait_line(f"{name}.out", READY, 30), f"node {name} did not start")
            self.say(nodes[name], name, f"--setcall {call}", "--gateway on", f"--webpwd {PASSWORD}",
                "--setssid linux", "--setpwd linux", "--webserver on")
        self.say(nodes["A"], "A", f"--aprsis server {s}", "--aprsis pass 12345", "--aprswxcall XX1AAA-13",
            "--aprswx on", "--setlat 48.2", "--setlon 16.3", f"--extudpip {s}", "--extudp on")
        for name in nodes:  # MeshCom restarts the node by itself after the WiFi settings
            self.assertTrue(self.wait_line(f"{name}.out", READY, 60, count=2), f"node {name} did not restart")

        # G4: the node's date is the time server's. Control first: while the time server says nothing the
        # node says so and shows another date; MeshCom asks again by itself, and then gets its answer.
        date = time.strftime("%Y-%m-%d", time.gmtime(day))
        self.assertTrue(self.wait_line("B.out", "[NTP];timeout", 30), "control: no word about a silent time server")
        status, before, _ = fetch(b, web, "/")
        self.assertTrue(status == 200 and "</html>" in before, "control: B's page does not answer")
        self.assertNotIn(date, before, "control: B shows the time server's date before its answer")
        servers.ntp = True
        said = self.wait_line("B.out", "[NTP];ok;epoch;", 90)
        self.assertTrue(said, "B got no time")
        self.assertLess(abs(int(said.split(";")[3]) - day), 60)
        self.assertIn(date, fetch(b, web, "/")[1], "B's page does not show the time server's date")

        def at_server(kind, text):
            return any(d.startswith(kind) and text in d for d in servers.server)

        # G1, G2: the names are asked here, and each node reports to the server found under its name.
        until(self, lambda: at_server(b"KEEP", b"XX1AAA-1") and at_server(b"KEEP", b"XX1BBB-2"), 60,
              "the server stand-in did not get both nodes' KEEP")
        self.assertEqual(servers.names, NAMES)

        # G3: B shows a message of A that the server passed on. B has no radio, so the server is the only
        # way. Control: a message the server got and kept is not on the same page.
        servers.relay = False
        self.say(nodes["A"], "A", "::gateway proof kept")
        until(self, lambda: at_server(b"DATA", b"XX1AAA-1>*:gateway proof kept"), 20,
              "A's first message did not reach the server")
        servers.relay = True
        self.say(nodes["A"], "A", "::gateway proof passed on")
        session = login(b, web, PASSWORD)[1]
        page = [""]

        def passed_on():
            page[0] = fetch(b, web, "/?page=messages", session)[1]
            return "gateway proof passed on" in page[0]
        until(self, passed_on, 20, "B's message page does not show the message the server passed on")
        self.assertNotIn("gateway proof kept", page[0], "control: B shows a message the server kept")

        # G5: A's weather report goes to APRS-IS, a second outward connection beside the radio's. The values
        # come as from a program beside the node; the datagram is sent until the node says it took one.
        beside = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(beside.close)
        beside.bind((s, 1799))
        servers.radio.clear()  # what comes from here on is of a connection after the node's own restart
        until(self, lambda: beside.sendto(TELE, (a, 1799)) and self.wait_line("A.out", "[EXT] tele accepted", 1),
              30, "A did not take the weather values")
        self.say(nodes["A"], "A", "--sendaprswx")
        until(self, lambda: b"user XX1AAA-13 pass 12345" in servers.aprs
              and re.search(rb"XX1AAA-13>APRS\S*t071h55\r\n", servers.aprs), 30,  # TELE: 21.5 C are 71 F, 55 %
              "the APRS-IS stand-in did not get A's login and a whole report with the values sent")
        self.assertNotIn(b"user ", servers.radio, "the APRS-IS login went to the radio's listener")
        until(self, lambda: b"XR" in servers.radio, 30, "A does not come to its radio beside APRS-IS")

    @unittest.skipUnless(softnode.FULL, "takes about half a minute: in the full set only")
    def test_gateway_passes_on_between_radio_and_server(self):
        """G is a gateway with a radio, R has a radio and no network, B is a gateway without a radio.
        R does not repeat (--mesh off): a repeating R answers G's HEY in the moment G sends B's text,
        and R then loses that text."""
        if not in_own_namespace(self):
            return
        self.air("node G\nnode R\nlink G R rssi=-90 snr=8\n")
        servers = StandIns(self, softnode.address(9), int(time.time()))
        g, b, web = softnode.address(1), softnode.address(2), softnode.free_port()
        nodes = {"G": self.start("G", f"--net_addr={g}", f"--net_port_80={web}", "--radio=unix:air/G.radio"),
                 "B": self.start("B", f"--net_addr={b}", f"--net_port_80={web}"),
                 "R": self.start("R", "--net_off=1", "--radio=unix:air/R.radio")}
        for name in nodes:
            self.seen(f"{name}.out", READY, 30)
        for name, call in (("G", "XX1GGG-1"), ("B", "XX1BBB-2")):
            self.say(nodes[name], name, f"--setcall {call}", "--gateway on", "--setssid linux", "--setpwd linux")
        for name in "GB":  # MeshCom restarts a node by itself after these settings
            self.seen(f"{name}.out", READY, 60, count=2)
        until(self, lambda: len(servers.nodes) == 2, 60, "the server stand-in did not hear from both gateways")
        # R gets its call when G is back. R says HEY when it starts again, and G repeats that at once. R
        # speaks when this is over: a text sent in the moment of G's repeat is lost for G.
        self.say(nodes["R"], "R", "--mesh off", "--setcall XX1RRR-3")
        self.seen("R.out", READY, 60, count=2)
        self.say(nodes["R"], "R", "--setinfo on")  # R prints the texts it hears
        until(self, lambda: self.heard("R", b"XX1RRR-3,XX1GGG-1>H"), 30, "R did not hear G repeat its HEY")

        def at_server(call, text):
            return any(d.startswith(b"DATA") and call in d and text in d for d in servers.server)

        # Radio -> server: R has no network, so its text can reach the server only over the air and G.
        self.assertFalse(at_server(b"XX1RRR-3", b"heard on the radio"), "control: the server has R's text before R said it")
        self.say(nodes["R"], "R", "::heard on the radio")
        until(self, lambda: at_server(b"XX1RRR-3", b"heard on the radio"), 30, "R's text did not reach the server")
        self.assertTrue(self.heard("G", b"XX1RRR-3>*:heard on the radio"), "G did not hear R's text on the air")

        # Server -> radio: B has no radio, so its text can reach R only over the server and G's radio.
        # Control: a text the server keeps is not shown by R when the next one, passed on, has arrived.
        servers.relay = False
        self.say(nodes["B"], "B", "::kept by the server")
        until(self, lambda: at_server(b"XX1BBB-2", b"kept by the server"), 20, "B's first text did not reach the server")
        servers.relay = True
        self.say(nodes["B"], "B", "::passed on to the radio")
        self.seen("R.out", "passed on to the radio", 30)
        self.assertEqual(self.count("R.out", "kept by the server"), 0, "control: R shows a text the server kept")
        self.assertTrue(self.heard("R", b"passed on to the radio"), "R did not hear B's text on the air")

    def gateways(self, servers, target=None, everywhere="", quiet="", **arguments):
        """Gateway nodes, each named by one letter: started with its arguments, given a call sign, back
        after MeshCom's own restart and heard by the server stand-in. With the EXT port on, a node prints
        the texts it gets and what it tells a program beside it: at `target`, the stand-in's address if none is
        named. A node named in `everywhere` listens on all addresses of the PC, as one started without
        --net_addr does; its port for the server is another one, the stand-in has 1990. A node named in `quiet`
        has no external UDP."""
        nodes = {}
        for n, (name, more) in enumerate(arguments.items(), 1):
            place = (f"--net_port_1990={softnode.free_port()}" if name in everywhere
                     else f"--net_addr={softnode.address(n)}")
            nodes[name] = self.start(name, place, f"--net_port_80={softnode.free_port()}", *more)
        for name in nodes:
            self.seen(f"{name}.out", READY, 30)
            self.say(nodes[name], name, f"--setcall XX1{name * 3}-1", "--gateway on", "--setssid linux",
                     "--setpwd linux",
                     *(() if name in quiet else (f"--extudpip {target or servers.address}", "--extudp on")))
        for name in nodes:
            self.seen(f"{name}.out", READY, 60, count=2)
        until(self, lambda: len(servers.nodes) == len(nodes), 60, "the server stand-in did not hear every gateway")
        return nodes

    def own_texts(self, servers, node, name, texts):
        """The node's user types the texts, each when the one before is at the server."""
        for text in texts:
            self.say(node, name, f"::{text}")
            until(self, lambda: any(d.startswith(b"DATA") and text.encode() in d for d in servers.server), 20,
                  f"{name}'s text '{text}' did not reach the server")

    @unittest.skipUnless(softnode.FULL, "takes about half a minute: in the full set only")
    def test_node_without_a_radio_keeps_taking_its_own_texts(self):
        """MeshCom keeps each frame for the radio in a queue; once a text of the user leaves 16 or more
        waiting there it refuses his next texts, and a refused text does not go to the server either. N has
        no radio. Control D: a radio address is given where nothing answers, so D's frames wait and its
        user is refused."""
        if not in_own_namespace(self):
            return
        servers = StandIns(self, softnode.address(9), int(time.time()))
        servers.relay = False
        nodes = self.gateways(servers, N=(), D=("--radio=unix:air/D.radio",))
        self.own_texts(servers, nodes["N"], "N", [f"kept free {n:02d}" for n in range(1, 21)])
        self.assertEqual(self.count("N.out", "[BP];refuse"), 0, "N refused a text of its user")
        self.say(nodes["D"], "D", *(f"::held {n:02d}" for n in range(1, 21)), seconds=60)
        self.assertGreater(self.count("D.out", "[BP];refuse"), 0, "control: D refused none of 20 texts")

    @unittest.skipUnless(softnode.FULL, "takes under a minute: in the full set only")
    def test_node_without_a_radio_takes_texts_from_the_server(self):
        """A and C are gateways without a radio; the server passes the texts of each on to the other, and
        MeshCom queues those for the radio as well. 20 texts of C are as many frames at A as its queue
        holds. Then A writes to C alone: C's answer comes over the server."""
        if not in_own_namespace(self):
            return
        servers = StandIns(self, softnode.address(9), int(time.time()))
        nodes = self.gateways(servers, A=(), C=())
        for n in range(1, 21):
            self.own_texts(servers, nodes["C"], "C", [f"from the server {n:02d}"])
            self.seen("A.out", f"from the server {n:02d}", 20)
        self.own_texts(servers, nodes["A"], "A", [f"own after them {n}" for n in range(1, 4)])
        self.assertEqual(self.count("A.out", "[BP];refuse"), 0, "A refused a text of its user")
        # MeshCom tells the program beside A what became of a message: status 1 is "heard", status 2 the
        # answer of the one it was for. Control: nobody has the first message's call sign. Both reach the
        # server, and 10 s after C's answer that one is still the only answer.
        for to, text in (("XX1ZZZ-9", "to nobody"), ("XX1CCC-1", "to C alone")):
            self.say(nodes["A"], "A", f"::{{{to}}}{text}")
            until(self, lambda: any(d.startswith(b"DATA") and text.encode() in d for d in servers.server), 20,
                  f"A's message '{text}' did not reach the server")
        self.seen("A.out", '"status":2,"from":"XX1CCC-1"', 30)
        time.sleep(10)
        self.assertEqual(self.count("A.out", '"status":2'), 1, "control: more than C's one answer")

    def two_addresses(self):
        """Gives the test's own network two addresses beside loopback, as a PC on a network has: MeshCom shows
        the first as the node's own, and an external UDP target may be any but that one."""
        subprocess.run(["ip", "link", "add", "here", "type", "dummy"], check=True)
        for command in (["address", "add", "192.0.2.1/24"], ["address", "add", "192.0.2.2/24"], ["link", "set", "up"]):
            subprocess.run(["ip", *command, "dev", "here"], check=True)
        return "192.0.2.1", "192.0.2.2"

    def ups(self, servers, name, text):
        """How many datagrams at the server hold `text` as a text of the node `name`."""
        return sum(d.startswith(b"DATA") and f"XX1{name * 3}-1>*:{text}".encode() in d for d in servers.server)

    def program_says(self, servers, program, place, name, text):
        """The program sends the node `name` at `place` a text for all; back when the server has it."""
        program.sendto(b'{"type":"msg","dst":"*","msg":"%s"}' % text.encode(), place)
        until(self, lambda: self.ups(servers, name, text), 20, f"{name} did not send the program's text '{text}'")

    @unittest.skipUnless(softnode.FULL, "takes under a minute: in the full set only")
    def test_node_does_not_take_its_own_external_udp_for_a_users_text(self):
        """L listens on all addresses of the PC and its external UDP target is one of them, so each text it
        tells the program comes back to L. MeshCom takes a text on that port for one of the user and sends it
        to the server. A real program's text comes after the node's own ones in the same port's queue: when
        it is at the server, L is done with those before it."""
        if not in_own_namespace(self):
            return
        second = self.two_addresses()[1]
        servers = StandIns(self, softnode.address(9), int(time.time()))
        nodes = self.gateways(servers, target="127.0.0.1", everywhere="L", quiet="B", L=(), B=())
        program = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(program.close)
        for target in ("127.0.0.1", second):
            if target == second:
                self.say(nodes["L"], "L", f"--extudpip {target}")
            self.seen("L.out", f"now sending   to IP {target}", 20)
            self.own_texts(servers, nodes["L"], "L", [f"typed at {target}"])
            self.own_texts(servers, nodes["B"], "B", [f"received at {target}"])
            self.seen("L.out", f'"msg":"received at {target}"', 20)
            self.program_says(servers, program, ("127.0.0.1", 1799), "L", f"program at {target}")
            self.assertEqual([self.ups(servers, name, f"{text} at {target}") for name, text in
                              (("L", "typed"), ("L", "received"), ("B", "received"), ("L", "program"))], [1, 0, 1, 1])

    def other_machine(self):
        """Another machine, 192.0.2.9 on a cable to this one (192.0.2.1): a network namespace of its own. Gives what
        runs a command there."""
        there = subprocess.Popen(["unshare", "-n", "sleep", "infinity"])
        self.addCleanup(there.wait)
        self.addCleanup(there.kill)
        until(self, lambda: os.readlink(f"/proc/{there.pid}/ns/net") != os.readlink("/proc/self/ns/net"), 10,
              "no second network namespace")
        run = ["nsenter", "-t", str(there.pid), "-n"]
        for command in (["ip", "link", "add", "here", "type", "veth", "peer", "name", "there", "netns", str(there.pid)],
                        ["ip", "address", "add", "192.0.2.1/24", "dev", "here"], ["ip", "link", "set", "here", "up"],
                        [*run, "ip", "address", "add", "192.0.2.9/24", "dev", "there"],
                        [*run, "ip", "link", "set", "there", "up"]):
            subprocess.run(command, check=True)
        return run

    @unittest.skipUnless(softnode.FULL, "takes under a minute: in the full set only")
    def test_a_program_on_another_machine_has_the_external_udp_port(self):
        """L listens on all addresses of the PC. The program is on another machine and sends from port 1799, as one with
        one socket for both ways does: L's own port, but not L."""
        if not in_own_namespace(self):
            return
        run = self.other_machine()
        servers = StandIns(self, softnode.address(9), int(time.time()))
        nodes = self.gateways(servers, target="192.0.2.9", everywhere="L", L=())
        self.seen("L.out", "now sending   to IP 192.0.2.9", 20)
        subprocess.run([*run, sys.executable, "-c", PROGRAM], check=True)
        until(self, lambda: self.ups(servers, "L", "from afar"), 20, "L did not send the other machine's text")

    @unittest.skipUnless(softnode.FULL, "takes under a minute: in the full set only")
    def test_a_program_beside_the_node_has_the_external_udp_port(self):
        """The two ways of the guide to have a program on the node's PC: P's port is another one, A has an
        address of its own. The program has 127.0.0.1:1799 and sends from that port, too."""
        if not in_own_namespace(self):
            return
        self.two_addresses()
        servers = StandIns(self, softnode.address(9), int(time.time()))
        servers.relay = False
        port = softnode.free_port()
        program = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(program.close)
        program.bind(("127.0.0.1", 1799))
        program.settimeout(20)
        nodes = self.gateways(servers, target="127.0.0.1", everywhere="P", P=(f"--net_port_1799={port}",), A=())
        for name, place in (("P", ("127.0.0.1", port)), ("A", (softnode.address(2), 1799))):
            self.own_texts(servers, nodes[name], name, [f"typed at {name}"])
            until(self, lambda: f'"msg":"typed at {name}"'.encode() in program.recv(2000), 20,
                  f"the program did not get {name}'s text")
            for text in (f"program to {name}", f"again to {name}"):
                self.program_says(servers, program, place, name, text)
            self.assertEqual([self.ups(servers, name, f"{text} {name}") for text in
                              ("typed at", "program to", "again to")], [1, 1, 1])


if __name__ == "__main__":
    unittest.main()
