"""Proofs with MeshCom's own, unchanged web page on the built node: two nodes on one PC, each with its own
folder and address. The page, the login, saving a setting and sending a message, each with a control that
must fail. The nodes sit on this run's own loopback addresses, so nothing of them reaches a server outside
the PC; only two name lookups do (MeshCom's server and its time server).
"""
import hashlib
import hmac
import http.client
import shutil
import unittest

import softnode

READY = "sys.ready has_ip="  # the firmware's line when its start is through; a new node opens its page a moment later
PASSWORD = "proof-pw"


def fetch(address, port, path, cookie=""):
    """One GET: (status, text, the cookie the answer sets). Status 0 when nothing listens there."""
    connection = http.client.HTTPConnection(address, port, timeout=10)
    try:
        connection.request("GET", path, headers={"Cookie": cookie} if cookie else {})
        answer = connection.getresponse()
        text = answer.read().decode(errors="replace")
        return answer.status, text, (answer.getheader("Set-Cookie") or "").split(";")[0]
    except ConnectionRefusedError:
        return 0, "", ""
    finally:
        connection.close()


def login(address, port, password):
    """MeshCom's login: the page gives a nonce, the browser answers with its HMAC under the password.
    Returns (status, session cookie)."""
    nonce = fetch(address, port, "/?loginnonce")[1].strip()
    answer = hmac.new(password.encode(), nonce.encode(), hashlib.sha256).hexdigest()
    status, _, cookie = fetch(address, port, f"/?login={nonce}.{answer}")
    return status, cookie


def net_lines(case, name):
    """Every line the net part itself wrote for the node `name` of a test."""
    return [line for line in (case.work / f"{name}.err").read_text().splitlines() if line.startswith("[NET ]")]


class Page(softnode.Case):
    def test_page_login_setting_and_message(self):
        a, b, web = softnode.address(1), softnode.address(2), softnode.free_port()
        calls = {"A": "XX1AAA-1", "B": "XX1BBB-2"}
        nodes = {name: self.start(name, f"--net_addr={address}", f"--net_port_80={web}")
                 for name, address in (("A", a), ("B", b))}
        # A new node serves its page at once: MeshCom's first-start state (no call sign yet) is access
        # point mode with the web server on. Once it has a call sign, MeshCom wants what a board wants:
        # a WiFi name (any text of three letters or more; the PC is already on its network) and the web
        # server switched on.
        for name, node in nodes.items():
            self.assertTrue(self.wait_line(f"{name}.out", READY, 30), f"node {name} did not start")
            self.say(node, name, f"--setcall {calls[name]}", "--setssid linux", "--setpwd linux", "--webserver on")
        # MeshCom restarts the node by itself 15 s after the WiFi settings.
        for name in nodes:
            self.assertTrue(self.wait_line(f"{name}.out", READY, 40, count=2),
                            f"node {name} did not restart itself after the WiFi settings")

        # 1 the page itself
        status, page, _ = fetch(a, web, "/")
        self.assertEqual(status, 200)
        self.assertTrue("<html" in page and "XX1AAA-1 - Meshcom" in page, "not MeshCom's page of node A")
        self.assertTrue(page.rstrip().endswith("</html>"), "the page did not arrive whole")
        self.assertTrue("XX1BBB-2 - Meshcom" in fetch(b, web, "/")[1], "node B does not show its own page")
        self.assertEqual(fetch(a, web, "/mc.css")[0], 200, "style sheet")
        self.assertEqual(fetch(softnode.address(3), web, "/")[0], 0, "control: a third address answers")

        # 2 login
        self.say(nodes["A"], "A", f"--webpwd {PASSWORD}")
        self.assertEqual(fetch(a, web, "/getparam/?setcall")[0], 401, "control: a value without a login")
        self.assertEqual(login(a, web, "wrong-pw")[0], 403, "control: a wrong password")
        status, session = login(a, web, PASSWORD)
        self.assertEqual(status, 200)
        self.assertTrue(session.startswith("mcs"), f"no session cookie: {session!r}")
        self.assertIn('"setcall":"XX1AAA-1"', fetch(a, web, "/getparam/?setcall", session)[1])

        # 3 save a setting, read it back, the other node keeps its own, still there after a restart
        self.assertIn('"returncode":0', fetch(a, web, "/setparam/?utcoffset=1.5", session)[1])
        self.assertIn('"utcoffset":"1.5"', fetch(a, web, "/getparam/?utcoffset", session)[1])
        self.assertEqual(fetch(a, web, "/setparam/?nosuchname=1", session)[0], 422, "control: an unknown setting")
        self.assertIn('"utcoffset":"1.0"', fetch(b, web, "/getparam/?utcoffset")[1],
                      "control: node B does not keep its own value")
        nodes["A"].kill()
        nodes["A"].wait()
        shutil.copytree(self.work / "A", self.work / "twin")  # for part 5
        nodes["A"] = self.start("A-again", f"--net_addr={a}", f"--net_port_80={web}", folder="A")
        self.assertTrue(self.wait_line("A-again.out", READY, 30), "node A did not start again")
        status, session = login(a, web, PASSWORD)
        self.assertEqual(status, 200, "the password did not survive the restart")
        self.assertIn('"utcoffset":"1.5"', fetch(a, web, "/getparam/?utcoffset", session)[1])

        # 4 send a message. "sendmessage ok" means the node has taken it: the page's own script asks for
        # the list right after it, so does this proof.
        sent = fetch(a, web, "/?sendmessage&tocall=XX1BBB-2&message=page%20proof%2042", session)[1]
        self.assertIn("sendmessage ok", sent)
        self.assertEqual(fetch(a, web, "/?sendmessage&tocall=XX1BBB-2&message=no%20login")[0], 401,
                         "control: a message without a login")
        messages = fetch(a, web, "/?page=messages", session)[1]
        self.assertTrue("page proof 42" in messages, "the message is not in the page's own message list")
        self.assertFalse("no login" in messages, "control: the message without a login is in the list")

        # 5 a node with a call sign listens for the mesh on UDP 1990. A second node started by mistake
        # with A's settings on A's address (here on another web port) is told so; without that line it
        # would take A's UDP port over without a word. Control: no node of this proof got such a line.
        self.start("twin", f"--net_addr={a}", f"--net_port_80={softnode.free_port()}")
        self.assertTrue(self.wait_line("twin.out", READY, 30), "the twin of node A did not start")
        self.assertTrue(
            self.wait_line("twin.err", f"cannot open port 1990 (asked 1990) on {a}: Address already in use", 10),
            "the twin of node A took A's UDP port without a word")
        for name in ("A", "A-again", "B"):
            self.assertFalse("cannot open port" in "".join(net_lines(self, name)), f"node {name} lost a port")


@unittest.skipUnless(softnode.FULL, "full set only")
class TenNodes(softnode.Case):
    def test_ten_nodes_show_ten_pages(self):
        web = softnode.free_port()
        places = {f"N{n}": (softnode.address(n), f"XX1TEN-{n}") for n in range(1, 11)}
        nodes = {name: self.start(name, f"--net_addr={address}", f"--net_port_80={web}")
                 for name, (address, _) in places.items()}
        for name, (_, call) in places.items():
            self.assertTrue(self.wait_line(f"{name}.out", READY, 60), f"node {name} did not start")
            self.say(nodes[name], name, f"--setcall {call}")
        for name, (address, call) in places.items():
            self.assertTrue(f"{call} - Meshcom" in fetch(address, web, "/")[1],
                            f"node {name} does not show its own page")
        # Control: an eleventh node on the first one's place says so in one line and does not disturb it.
        first, call = places["N1"]
        self.start("N11", f"--net_addr={first}", f"--net_port_80={web}")
        self.assertTrue(self.wait_line("N11.out", READY, 60), "the eleventh node did not start")
        self.assertTrue(self.wait_line("N11.err", "cannot open port", 10), "the eleventh node said nothing")
        self.assertEqual(net_lines(self, "N11"), [
            "[NET ]...network on", f"[NET ]...cannot open port {web} (asked 80) on {first}: Address already in use"])
        self.assertTrue(f"{call} - Meshcom" in fetch(first, web, "/")[1],
                        "node N1 lost its page to the eleventh")
        # None of the ten met a taken port, of another node or of its own.
        for name in places:
            self.assertEqual(net_lines(self, name), ["[NET ]...network on"])


if __name__ == "__main__":
    unittest.main()
