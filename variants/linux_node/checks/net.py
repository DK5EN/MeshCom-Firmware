"""Proofs of the net part on the built node: each node listens on its own address and ports and says so
when a place is taken, an early-closing browser cannot end it, one that reads nothing does not hold it, a silent
name server holds it for seconds only, and one line says whether its network is on.
What needs no whole node is a unit check: test/test_softnode_net and test/test_softnode_net_off.
"""
import http.client
import os
import re
import signal
import socket
import subprocess
import sys
import time
import unittest
import unittest.mock
from pathlib import Path

from page import READY, fetch, net_lines

import softnode

EXTERNAL_UDP = 1799  # MeshCom's port for messages to and from a program beside the node
NAME_SERVER = "127.0.0.1"  # whom the C library asks for a name inside in_own_namespace()
MAIN_PAGE = "/"  # about 25 kB; of MeshCom's pages and scripts none measured larger


def ignores_sigpipe(status):
    """From the text of /proc/<pid>/status: does that process ignore SIGPIPE (signal 13)?"""
    return bool(int(re.search(r"^SigIgn:\s*(\w+)", status, re.MULTILINE).group(1), 16) >> 12 & 1)


def internet_sockets(pid):
    """What `ss` lists for a process: "<tcp or udp> <local address:port>" per internet socket."""
    listed = subprocess.run(["ss", "-Hantup"], capture_output=True, text=True, check=True).stdout
    return sorted(f"{words[0]} {words[4]}" for words in map(str.split, listed.splitlines())
                  if f"pid={pid}," in words[-1])


def in_own_namespace(case):
    """Lets a test run in a user, mount and network namespace of its own: no root, nothing of the PC is
    changed. False in the test as it was started: that one has run itself again inside the namespace and
    has taken over the result. True inside: there is no network but an own loopback, and the C library
    asks NAME_SERVER for a name, where nobody listens unless the test does."""
    if not os.environ.get("SOFTNODE_NAMESPACE"):
        inside = subprocess.run(
            ["unshare", "-rmn", sys.executable, sys.modules[type(case).__module__].__file__,
             case.id().split(".", 1)[1]],
            env=dict(os.environ, SOFTNODE_NAMESPACE="1"), capture_output=True, text=True)
        case.assertEqual(inside.returncode, 0, "not green in its own namespace (unshare -rmn; user "
                         f"namespaces may be switched off on this PC):\n{inside.stdout}{inside.stderr}")
        return False
    (case.work / "resolv.conf").write_text(f"nameserver {NAME_SERVER}\n")
    (case.work / "nsswitch.conf").write_text("hosts: files dns\n")
    for command in (["ip", "link", "set", "lo", "up"],
                    ["mount", "--bind", case.work / "resolv.conf", "/etc/resolv.conf"],
                    ["mount", "--bind", case.work / "nsswitch.conf", "/etc/nsswitch.conf"]):
        subprocess.run(command, check=True)
    return True


class Net(softnode.Case):
    def node(self, name, address, web, *arguments, folder=None, page=True):
        """Starts a node and waits for its ready line; with `page` also until its web server has opened its
        port. On a new node that is after the ready line: MeshCom starts the web server in its main loop."""
        node = self.start(name, f"--net_addr={address}", f"--net_port_80={web}", *arguments, folder=folder)
        self.assertTrue(self.wait_line(f"{name}.out", READY, 30), f"node {name} did not start")
        end = time.monotonic() + 10
        while page and fetch(address, web, "/")[0] == 0:
            self.assertLess(time.monotonic(), end, f"node {name} did not open its page")
            time.sleep(0.1)
        return node

    def test_two_nodes_keep_the_firmwares_port_each_on_its_own_address(self):
        a, b, web = softnode.address(1), softnode.address(2), softnode.free_port()
        # A web server of the PC that listens on all addresses also answers on a node's: asked before a node runs.
        port_80_is_the_pcs = fetch(a, 80, "/")[0] != 0
        for name, address, call in (("A", a, "XX1AAA-1"), ("B", b, "XX1BBB-2")):
            self.say(self.node(name, address, web), name, f"--setcall {call}")
        self.assertTrue("XX1AAA-1 - Meshcom" in fetch(a, web, "/")[1], "node A does not show its own page")
        self.assertTrue("XX1BBB-2 - Meshcom" in fetch(b, web, "/")[1], "node B does not show its own page")
        # Controls: the firmware's own port 80 and an address of no node stay silent.
        if port_80_is_the_pcs:
            print("not shown on this PC: a web server of the PC answers on port 80 of every address")
        else:
            self.assertEqual(fetch(a, 80, "/")[0], 0, "control: port 80 answers, the port setting is not used")
        self.assertEqual(fetch(softnode.address(3), web, "/")[0], 0, "control: a third address answers")
        # Control: a third node on node A's place says so in one line (the firmware does not look at the
        # result and runs on without a page), and node A is not disturbed.
        self.node("C", a, web, page=False)
        self.assertTrue(self.wait_line("C.err", "cannot open port", 10), "the third node said nothing")
        self.assertEqual(net_lines(self, "C"), [
            "[NET ]...network on", f"[NET ]...cannot open port {web} (asked 80) on {a}: Address already in use"])
        self.assertEqual(net_lines(self, "A"), ["[NET ]...network on"])
        self.assertTrue("XX1AAA-1 - Meshcom" in fetch(a, web, "/")[1], "node A lost its page to the third node")

    def test_the_node_ignores_sigpipe(self):
        # The firmware sends without MSG_NOSIGNAL (its network stack has no signals). With the signal
        # ignored, a browser that closes early ends that one transfer, not the node.
        a, web = softnode.address(1), softnode.free_port()
        node = self.node("A", a, web)
        self.assertTrue(ignores_sigpipe(Path(f"/proc/{node.pid}/status").read_text()))
        # Control: a program this file starts does not ignore it, so the node did not inherit the setting.
        other = subprocess.run(["cat", "/proc/self/status"], capture_output=True, text=True, check=True)
        self.assertFalse(ignores_sigpipe(other.stdout))
        # What it is for, shown once (no proof by itself: whether the node meets the closed connection in
        # the middle of its answer is a matter of timing).
        with socket.create_connection((a, web), timeout=10) as browser:
            browser.sendall(b"GET / HTTP/1.1\r\n\r\n")
        self.assertEqual(fetch(a, web, "/")[0], 200, "the node does not answer after a browser closed early")

    def test_one_line_says_whether_the_network_is_on(self):
        # A simulated clock means a replay: the network is off unless the run says net_off=0. Other parts
        # match these lines whole (the mesh runner fails a replay whose node says "on"), and a node that is
        # off says nothing else: no "cannot open port" for the ports it does not open.
        web = softnode.free_port()
        said = {}
        for n, (name, arguments) in enumerate({
                "replay": ["--clock=sim"], "replay-on": ["--clock=sim", "--net_off=0"],
                "real": [], "real-off": ["--net_off=1"]}.items(), start=1):
            self.node(name, softnode.address(n), web, *arguments, page=name in ("replay-on", "real"))
            said[name] = net_lines(self, name)
        self.assertEqual(said["replay"], ["[NET ]...network off"])
        self.assertEqual(said["real-off"], ["[NET ]...network off"])
        self.assertEqual(said["replay-on"], ["[NET ]...network on"])
        self.assertEqual(said["real"], ["[NET ]...network on"])

    def test_a_node_with_the_network_off_shows_no_address_of_the_pc(self):
        # Without --net_addr a node takes the PC's address as its own, and the firmware prints it at the
        # start. With the network off the node does not ask the PC: the line holds 127.0.0.1, so a
        # replay's output is the same on every PC. Without that rule this is red on a PC that has a
        # network.
        for name, arguments in (("replay", ["--clock=sim"]), ("real-off", ["--net_off=1"])):
            self.start(name, *arguments)
            line = self.wait_line(f"{name}.out", "wifi.state to=ap ip=", 30)
            self.assertIsNotNone(line, f"node {name}: the firmware's line with the node's address is missing")
            self.assertEqual(line.split("ip=")[-1], "127.0.0.1", name)

    def test_a_replay_node_opens_no_connection(self):
        # One folder, started twice under a simulated clock. First with net_off=0, the control: the node
        # gets what a user sets (call sign, WiFi name, web server, MeshCom's external UDP towards a
        # listener of this test) and uses the network. Then as a replay starts it, without net_off: the
        # same settings, and nothing of it is on the network.
        a, target, web = softnode.address(1), softnode.address(2), softnode.free_port()
        listener = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(listener.close)
        listener.bind((target, EXTERNAL_UDP))
        listener.settimeout(10)

        on = self.node("on", a, web, "--clock=sim", "--net_off=0", folder="node")
        self.say(on, "on", "--setcall XX1AAA-1", f"--extudpip {target}", "--extudp on", "--setssid linux",
            "--setpwd linux", "--webserver on")
        # MeshCom restarts the node by itself after the WiFi settings.
        self.assertTrue(self.wait_line("on.out", READY, 60, count=2), "the node did not restart itself")
        self.assertEqual(fetch(a, web, "/")[0], 200, "control: no page with the network on")
        self.assertEqual(net_lines(self, "on"), ["[NET ]...network on"] * 2)  # one per start
        self.assertIn(f"tcp {a}:{web}", internet_sockets(on.pid))
        self.assertIn(f"udp {a}:{EXTERNAL_UDP}", internet_sockets(on.pid))
        self.say(on, "on", "::replay proof 1")
        self.assertIn(b"replay proof 1", listener.recvfrom(2000)[0], "control: the listener got something else")
        on.kill()
        on.wait()

        off = self.node("off", a, web, "--clock=sim", folder="node", page=False)
        self.assertEqual(net_lines(self, "off"), ["[NET ]...network off"])
        self.assertEqual(fetch(a, web, "/")[0], 0, "a replay node answers on its web port")
        self.assertEqual(internet_sockets(off.pid), [])
        # say() returns when the node has taken the message, and what a node sends on this PC is in the
        # listener's queue at once: nothing is waited for.
        self.say(off, "off", "::replay proof 2")
        listener.setblocking(False)
        with self.assertRaises(BlockingIOError, msg="a replay node sent to the listener"):
            listener.recvfrom(2000)

    def test_a_radio_over_tcp_with_the_network_off_ends_the_node_with_its_reason(self):
        # A stand-in radio listens on TCP. A node with its network off cannot reach it: the node
        # says so in one line that names the setting, and ends as for any setting that cannot work (64).
        # Control: the same node with its network on comes to the radio and stays up.
        radio = socket.create_server((softnode.address(2), 0))
        self.addCleanup(radio.close)
        target = "--radio=tcp:%s:%d" % radio.getsockname()

        off = self.start("off", f"--net_addr={softnode.address(1)}", "--net_off=1", target)
        # The line comes at the node's first network call, the end right after it.
        self.assertTrue(self.wait_line("off.err", "not starting", 30), "the node did not say why it cannot start")
        self.assertEqual(off.wait(timeout=10), 64)
        self.assertEqual(net_lines(self, "off"), ["[NET ]...network off", "[NET ]...radio=tcp: needs the "
                         "network: set net_off=0, or use radio=unix:<path>; not starting"])
        radio.setblocking(False)
        with self.assertRaises(BlockingIOError, msg="a node with the network off came to the radio"):
            radio.accept()

        on = self.node("on", softnode.address(1), softnode.free_port(), target)
        radio.settimeout(30)
        radio.accept()[0].close()
        self.assertIsNone(on.poll(), "control: the node ended with the network on")
        self.assertEqual(net_lines(self, "on"), ["[NET ]...network on"])

    def test_a_net_addr_that_is_no_address_ends_the_start_with_its_name(self):
        # Such a text counted as "not set": the page listened on every address of the PC, without a word.
        # Control: every other node of this file starts with an address.
        for name, option, text in (("name", "net_addr", "localhost"), ("short", "net_addr", "127.0.0"),
                                   ("empty", "net_addr", ""), ("udp", "net_udp_addr", "any")):
            node = self.start(name, f"--{option}={text}", f"--net_port_80={softnode.free_port()}")
            self.assertEqual(node.wait(timeout=30), 64, text)
            self.assertEqual(net_lines(self, name), ["[NET ]...network on", f"[NET ]...{option}={text}: "
                             "not an IPv4 address (as 127.0.0.1); not starting"])
            self.assertNotIn(READY, (self.work / f"{name}.out").read_text(errors="replace"), text)

    def test_a_port_setting_that_is_no_port_ends_the_node_with_its_name(self):
        # Such a number was dropped for the firmware's own port, without a word. The line comes where the
        # firmware opens the port: for the page that is in its main loop.
        for name, text in (("high", "80800"), ("zero", "0")):
            node = self.start(name, f"--net_addr={softnode.address(1)}", f"--net_port_80={text}")
            self.assertEqual(node.wait(timeout=30), 64, text)
            self.assertEqual(net_lines(self, name), ["[NET ]...network on", f"[NET ]...net_port_80={text}: "
                             "not a port (1 to 65535); the node ends"])

    @unittest.skipUnless(softnode.FULL, "full set only: waits of about a minute")
    def test_a_silent_name_server_holds_the_node_for_seconds_only(self):
        # A node with a call sign, a WiFi name and the web server on looks up MeshCom's server, then the
        # time server, through the PC's resolver, and the whole node waits for it, 3 s at most (net_node.cpp).
        # Here the name server takes the node's question and never answers ("silent"), or it says that the
        # answer is too long for a datagram and then nothing on the connection that the C library makes for
        # it ("long"): no option of the library limits that wait.
        if not in_own_namespace(self):
            return
        a, web = softnode.address(1), softnode.free_port()
        for name in ("silent", "long"):
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server, \
                    socket.create_server((NAME_SERVER, 53)) as longer:
                server.bind((NAME_SERVER, 53))
                server.settimeout(60)
                longer.settimeout(5)
                with unittest.mock.patch.dict(os.environ):
                    os.environ.pop("RES_OPTIONS", None)  # the one of whoever runs this check
                    node = self.node(name, a, web)
                # MeshCom restarts the node by itself after the WiFi settings; then it asks.
                self.say(node, name, "--setcall XX1AAA-1", "--setssid linux", "--setpwd linux", "--webserver on")
                question, resolver = server.recvfrom(512)
                if name == "silent":
                    # One second per name server and no second try: the next question is for the next name.
                    server.settimeout(4)
                    self.assertNotEqual(server.recvfrom(512)[0][12:], question[12:], "the same name again")
                else:
                    server.sendto(question[:2] + b"\x83\x80" + question[4:], resolver)  # "truncated"
                    connection = longer.accept()[0]
                    self.addCleanup(connection.close)
                    connection.settimeout(5)
                    asks = connection.makefile("rb")  # read(n) goes on until all n bytes are there
                    self.assertEqual(asks.read(int.from_bytes(asks.read(2), "big")), question)
                asked = time.monotonic()
                self.say(node, name, seconds=60)
                self.assertLess(time.monotonic() - asked, 6, "a silent name server holds the node too long")
                if name == "long":
                    # Control: the lookup is not over, the C library still waits on its connection.
                    connection.setblocking(False)
                    with self.assertRaises(BlockingIOError):
                        connection.recv(512)
                node.kill()
                node.wait()
        # The same folder with the network off asks for no name. Control: with it on, it did above.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
            server.bind((NAME_SERVER, 53))
            self.say(self.node("off", a, web, "--net_off=1", folder="silent", page=False), "off")
            server.setblocking(False)
            with self.assertRaises(BlockingIOError, msg="a node with the network off asked for a name"):
                server.recvfrom(512)

    @unittest.skipUnless(softnode.FULL, "full set only")
    def test_a_browser_that_reads_nothing_does_not_hold_the_node(self):
        # A local browser that reads nothing, one normal page. On one PC the kernel takes a whole page from
        # the node while the browser reads nothing (measured: more than a megabyte), so the node goes on at
        # once, and the late reader gets a whole page too. The time runs from the request; the console
        # line goes out when the page's first byte is there, so the node is at the page when it is asked.
        a, web = softnode.address(1), softnode.free_port()
        node = self.node("A", a, web)

        def is_whole(status, page):
            self.assertTrue(status == 200 and "- Meshcom" in page and page.rstrip().endswith("</html>"), "no whole page")
        is_whole(*fetch(a, web, MAIN_PAGE)[:2])
        browser = http.client.HTTPConnection(a, web, timeout=10)
        self.addCleanup(browser.close)
        asked = time.monotonic()
        browser.request("GET", MAIN_PAGE)
        browser.sock.recv(1, socket.MSG_PEEK)  # looked at, not taken: the browser still has read nothing
        self.say(node, "A")
        # MeshCom's own send holds a node for 3 s at least when a page does not go out.
        self.assertLess(time.monotonic() - asked, 2.5, "the node waited for a browser that reads nothing")
        # Control: a node that does stand still (stopped by a signal) gives no answer in a second.
        node.send_signal(signal.SIGSTOP)
        with self.assertRaises(AssertionError, msg="control: a stopped node answered its console"):
            self.say(node, "A", seconds=1)
        node.send_signal(signal.SIGCONT)
        late = browser.getresponse()
        is_whole(late.status, late.read().decode(errors="replace"))


if __name__ == "__main__":
    unittest.main()
