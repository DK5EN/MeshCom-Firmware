"""Proofs of the radio connection on the built node. No radio is used in any of them.

Always: the start settings of the radio part. With a bridge binary (SOFTNODE_BRIDGE, checks/softnode.py):
the node against the real meshcom-loraham-bridge and its built-in fake radio. With a loraham-pi-control
checkout too (SOFTNODE_LHPC): the bridge's real backend against simulated LoRaHAM daemons
(radio/fake_daemon.py), so that a frame travels daemon -> bridge -> MeshCom's glue -> firmware.
"""
import os
import re
import signal
import subprocess
import sys
import time
import unittest
from pathlib import Path

import softnode
from page import fetch

READY = "sys.ready has_ip="  # the firmware's line when its start is through
LINKED = "XR configured: power"  # the bridge's line when a node's radio setting is accepted
FROM_A = " src=XX0AAA-1 path= dst=* "  # in the firmware's line on a frame: made by A, passed on by nobody, to all
LHPC = os.environ.get("SOFTNODE_LHPC", "")
# A position report as MeshCom puts it on the air: XX0AAA-1 at 10.0 N 20.0 E (sent by a node of this build).
FRAME_OF_A = "21c990fcd9525858304141412d313e2a21313030302e30304e2f30323030302e303045232f4e310027880b3c29a7617e"


class Bridges(softnode.Case):
    """What a proof with bridges, simulated daemons and nodes behind them needs; no test of its own, so
    another proof file can take it without running the tests below a second time."""

    def program(self, name, command, stdin=subprocess.DEVNULL):
        """Start a program that is not a node; its output goes to self.work/<name>.out. It is asked to
        end when the test ends (SIGTERM, after 5 s SIGKILL), so that it can take its sockets along."""
        with open(self.work / f"{name}.out", "ab") as out:
            process = subprocess.Popen([str(word) for word in command], stdin=stdin, stdout=out,
                                       stderr=subprocess.STDOUT, cwd=self.work)
        self.started.append(process)
        self.addCleanup(self.end, process)
        return process

    def end(self, process):
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

    def need(self, given, missing):
        """Without what a check needs, the quick set skips it and the full set fails."""
        if not given:
            (self.fail if softnode.FULL else self.skipTest)(missing)

    def bridge(self, name, *options, ceiling=17, port=0):
        """Start a bridge (fake radio unless `options` say otherwise); returns the TCP port it listens on."""
        self.need(softnode.BRIDGE, "no bridge binary: run tools/check full --bridge <binary>")
        self.program(name, [softnode.BRIDGE, "--port", port, "--max-power", ceiling, *options])
        line = self.seen(f"{name}.out", "listening on 127.0.0.1:", 5)
        return int(re.search(r"127\.0\.0\.1:(\d+)", line).group(1))

    def daemons(self, *names):
        """Start one simulated LoRaHAM daemon per name, wired to each other; returns the process and
        per name the bridge options that lead to its sockets."""
        self.need(LHPC, "no loraham-pi-control checkout: `check full --lhpc <checkout>`, by hand SOFTNODE_LHPC")
        starter = Path(__file__).parent / "radio/fake_daemon.py"
        process = self.program("daemons", [sys.executable, starter, LHPC, *names], stdin=subprocess.PIPE)
        self.seen("daemons.out", "ready", 20)
        sockets = {}
        for line in (self.work / "daemons.out").read_text().splitlines():
            if line.startswith("sockets "):
                _, name, data, conf = line.split()
                sockets[name] = (data, conf)
        return process, {name: ("--backend", "loraham", "--data-socket", data, "--conf-socket", conf)
                         for name, (data, conf) in sockets.items()}

    def node(self, name, number, port, *more):
        """Start node <name> on this run's <number>-th address with its radio at the bridge on `port`."""
        return self.start(name, f"--net_addr={softnode.address(number)}", f"--radio=tcp:127.0.0.1:{port}", *more)

    def named(self, name, number, port, bridge, call):
        """A node with call sign and position, linked to `bridge` again after the restart the firmware
        makes by itself once it has them."""
        node = self.node(name, number, port)
        self.seen(f"{name}.out", READY, 30)
        self.say(node, name, f"--setcall {call}", "--setlat 10.0", "--setlon 20.0")
        self.seen(f"{name}.out", READY, 40, count=2)
        self.seen(f"{bridge}.out", LINKED, 20, count=2)
        self.say(node, name, "--loradebug on")
        return node


class Radio(Bridges):
    # --- the start settings: no bridge needed ---

    def test_radio_settings_that_cannot_work(self):
        # The other wrong forms and the password file's rule: test/test_softnode_radio. Socket names without
        # a folder: a Unix socket's path holds 107 bytes, and the folder of a run can be longer than that.
        alone = self.start("alone", "--net_off=1", "--radio=unix:nobody.sock")
        self.seen("alone.out", READY, 30)
        self.assertIsNone(alone.poll())
        self.assertIn("[RADIO] air or bridge at unix:nobody.sock, no password", (self.work / "alone.out").read_text())
        wrong = self.start("wrong", "--net_off=1", "--radio=udp:127.0.0.1:7000", stdin=subprocess.DEVNULL)
        self.assertEqual(wrong.wait(timeout=20), 64)
        self.assertIn("[RADIO] radio= must be unix:<path> or tcp:<ipv4>:<port>; not starting",
                      (self.work / "wrong.err").read_text())
        # A real radio may be behind tcp: a node on simulated time does not go there, not even with net_off=0.
        ahead = self.start("ahead", "--clock=sim", "--net_off=0", f"--radio=tcp:127.0.0.1:{softnode.free_port()}",
                           stdin=subprocess.DEVNULL)
        self.assertEqual(ahead.wait(timeout=20), 64)
        self.assertIn("[RADIO] radio=tcp: needs the real clock; with --clock=sim use radio=unix:<path>; not starting",
                      (self.work / "ahead.err").read_text())
        # Controls: on the same clock a Unix socket is taken; tcp: on the real clock is `quiet` below.
        replay = self.start("replay", "--clock=sim", "--radio=unix:nobody.sock")
        self.seen("replay.out", READY, 30)
        self.assertIsNone(replay.poll())
        # Control: the refusal is about the form of the value, not about who answers there: a value of
        # the right form with nobody listening does not end the node.
        quiet = self.node("quiet", 1, softnode.free_port())
        self.seen("quiet.out", READY, 30)
        self.assertIsNone(quiet.poll())

    # --- against the real bridge and its fake radio ---

    def test_a_new_node_links_with_the_power_of_its_settings(self):
        port = self.bridge("bridge")
        node = self.node("new", 1, port)
        default = int(re.search(r"power (\d+) dBm", self.seen("bridge.out", LINKED, 30)).group(1))
        self.seen("new.out", f"[RADIO] air or bridge at tcp:127.0.0.1:{port}, no password", 5)
        # The power that this test sets, and no other, reaches the bridge.
        power = 9
        self.assertNotEqual(power, default)
        self.say(node, "new", f"--txpower {power}")
        self.seen("bridge.out", f"{LINKED} {power} dBm", 20)
        node.kill()
        node.wait()
        # The same node again, at a bridge that allows one dBm less: it is refused, and both values are named.
        self.start("low", f"--radio=tcp:127.0.0.1:{self.bridge('strict', ceiling=power - 1)}",
                   f"--net_addr={softnode.address(1)}", folder="new")
        self.seen("strict.out", f"XR CONFIGURE refused: power {power} dBm is above --max-power {power - 1} dBm", 30)
        self.assertEqual(self.count("strict.out", LINKED), 0)

    def test_position_and_text_go_out_and_the_radio_answer_comes_back(self):
        port = self.bridge("bridge")
        new = self.node("new", 1, port)
        self.seen("bridge.out", LINKED, 30)  # a node that is not at its bridge would be silent as well
        # Control first: without a call sign the firmware sends nothing. It says so, and with the lines on
        # (as on A below) it shows a text of its user as a frame and no frame given to the bridge.
        self.seen("new.out", "tx.fail what=refuse why=unconfigured", 30)
        self.say(new, "new", "--loradebug on", "::hello without a call")
        self.seen("new.out", 'text="hello without a call"', 10)
        self.assertIsNone(self.wait_line("new.out", "tx.ext state=", 10), "a node without a call sign sent")
        new.kill()
        node = self.named("A", 2, self.bridge("bridgeA"), "bridgeA", "XX0AAA-1")  # linked twice: once per start
        # The firmware's lines on a frame it gave the bridge (tx.ext): "pending" when it went there, then
        # "done" for a position, which is sent once, and "sent" for a text, which it keeps to send again.
        for line, shown, state in (("--sendpos", "1000.00N/02000.00E", "done"),
                                   ("::hello from linux", "hello from linux", "sent")):
            self.say(node, "A", line)
            # The answer to this very frame, by its id and number: the node's own first frames get answers too.
            made = self.seen("A.out", f'text="{shown}', 10)
            frame = re.search(r"tx\.pkt .* msg=([0-9A-F]{8}) .* src=XX0AAA-1 path= dst=\* ", made).group(1)
            given = re.search(r"(slot=\d+) .*(token=\d+)", self.seen("A.out", f" msg={frame} token=", 10))
            self.seen("A.out", "tx.ext state={} {} {}".format(state, *given.groups()), 15)
        # Control: the same node at a bridge that allows one dBm less than its power still makes its
        # frame, and no answer comes for it: nothing went to a radio.
        power = int(re.search(r"power (\d+) dBm", self.seen("bridgeA.out", LINKED, 1)).group(1))
        node.kill()
        node.wait()
        strict = self.bridge("strict", ceiling=power - 1)
        low = self.start("low", f"--net_addr={softnode.address(2)}", f"--radio=tcp:127.0.0.1:{strict}", folder="A")
        self.seen("strict.out", "XR CONFIGURE refused", 40)
        self.say(low, "low", "--loradebug on", "::hello to nobody")
        self.assertIn(FROM_A, self.seen("low.out", 'text="hello to nobody"', 10))
        self.assertIsNone(self.wait_line("low.out", "tx.ext state=", 10), "a refused node got a radio answer")
        self.assertEqual(self.count("strict.out", LINKED), 0)

    def test_a_node_without_bridge_runs_and_links_when_the_bridge_comes(self):
        port = softnode.free_port()
        node = self.node("early", 1, port)
        self.seen("early.out", READY, 30)
        self.assertIsNone(node.poll())
        self.assertEqual(self.bridge("late", port=port), port)
        self.seen("late.out", LINKED, 60)
        # The bridge ends and starts again on its port: the node runs on and links again.
        self.end(self.started[-1])
        self.assertEqual(self.bridge("again", port=port), port)
        self.seen("again.out", LINKED, 60)
        self.assertIsNone(node.poll())

    def test_the_keepalive_holds_a_quiet_and_a_held_node(self):
        # The bridge sends a PING every 15 s and waits 10 s for the answer. A node that gets no turn
        # (SIGSTOP) answers late: 6 s is inside the answer time whenever the PING comes. The two other
        # bridges send a PING every 5 s and every 3 s, so one falls into the first seconds of a 16 s
        # hold: with 20 s for the answer the link stays, with the bridge's own 10 s it is lost 3 s
        # before the hold ends (the control).
        cases = (("steady", (), 6, False),
                 ("roomy", ("--ping-interval-ms", 5000, "--pong-timeout-ms", 20000), 16, False),
                 ("strict", ("--ping-interval-ms", 3000, "--pong-timeout-ms", 10000), 16, True))
        nodes = {name: self.node(f"{name}-node", number, self.bridge(name, *options))
                 for number, (name, options, _, _) in enumerate(cases, 1)}
        for name in nodes:
            self.seen(f"{name}.out", LINKED, 30)
        time.sleep(60)  # the measured thing: the links while nothing is sent
        for node in nodes.values():
            node.send_signal(signal.SIGSTOP)
        held = 0
        for seconds in (6, 16):  # the measured thing: nodes that get no turn
            time.sleep(seconds - held)
            held = seconds
            for name, _, hold, _ in cases:
                if hold == seconds:
                    nodes[name].send_signal(signal.SIGCONT)
        time.sleep(10)  # 26 s after the stop: past every answer time that began during a hold
        for name, _, _, lost in cases:
            if lost:
                self.assertEqual(self.count(f"{name}.out", "XR client disconnected: pong-timeout"), 1, name)
                self.seen(f"{name}.out", LINKED, 60, count=2)
            else:
                self.assertEqual(self.count(f"{name}.out", "XR client connected"), 1, name)
                self.assertEqual(self.count(f"{name}.out", "XR client disconnected"), 0, name)

    def test_password_file(self):
        (self.work / "right").write_text("proof password\n")
        (self.work / "other").write_text("another password\n")
        port = self.bridge("bridge", "--password-file", self.work / "right")
        self.node("right-node", 1, port, f"--radio_password_file={self.work / 'right'}")
        self.seen("bridge.out", LINKED, 30)
        # Control: the same bridge, a node with another password.
        port = self.bridge("guarded", "--password-file", self.work / "right")
        self.node("other-node", 2, port, f"--radio_password_file={self.work / 'other'}")
        self.seen("guarded.out", "XR client disconnected: auth-failed", 30)
        self.assertEqual(self.count("guarded.out", LINKED), 0)

    def test_the_page_answers_while_the_radio_is_linked(self):
        # The radio part sits in every send() of the program; the page's own must pass. (The page makes no
        # connect(); that only the glue's goes to the bridge is a unit check, test/test_softnode_radio.)
        web = softnode.free_port()
        self.node("new", 1, self.bridge("bridge"), f"--net_port_80={web}")
        self.seen("bridge.out", LINKED, 30)
        self.seen("new.out", READY, 30)
        status, page, _ = fetch(softnode.address(1), web, "/")
        self.assertEqual(status, 200)
        self.assertTrue("<html" in page and page.rstrip().endswith("</html>"), "the page did not arrive whole")
        self.assertEqual(self.count("bridge.out", "XR client disconnected"), 0)

    # --- against the bridge's real backend and simulated daemons ---

    def test_the_simulated_daemon_carries_frames_both_ways(self):
        daemons, options = self.daemons("B")
        node = self.named("B", 1, self.bridge("bridge", *options["B"]), "bridge", "XX0BBB-2")
        self.say(node, "B", "--sendpos")
        sent = self.seen("daemons.out", "tx B 21", 15)  # 0x21 = "!", a position report
        self.assertIn(b"XX0BBB-2>".hex(), sent)
        daemons.stdin.write(f"rx B {FRAME_OF_A} -77 4\n".encode())
        daemons.stdin.flush()
        # The firmware repeats a position report it hears, with its own call added to the path.
        self.seen("daemons.out", b"XX0AAA-1,XX0BBB-2>".hex(), 15)
        self.say(node, "B", "--mheard")
        self.assertIn("rssi=-77dBm", self.seen("B.out", "[MH] call=XX0AAA-1 ", 10))
        # Control: a bridge whose daemon is not there says so and gives the node no radio.
        nowhere = ("--backend", "loraham", "--data-socket", "d.sock", "--conf-socket", "c.sock")
        self.node("deaf", 2, self.bridge("lonely", *nowhere))
        self.seen("lonely.out", "[loraham] cannot start daemon connect", 30)
        self.assertEqual(self.count("lonely.out", LINKED), 0)

    def test_two_nodes_hear_each_other_through_two_bridges(self):
        daemons, options = self.daemons("A", "B")
        a = self.named("A", 1, self.bridge("bridgeA", *options["A"]), "bridgeA", "XX0AAA-1")
        b = self.named("B", 2, self.bridge("bridgeB", *options["B"]), "bridgeB", "XX0BBB-2")

        def wire(setting):
            daemons.stdin.write(f"wire {setting}\n".encode())
            daemons.stdin.flush()
            self.seen("daemons.out", f"wire {setting}", 10)

        def message_id(line):
            """The id of a frame the daemon printed, as the firmware prints it."""
            return "msg=" + bytes.fromhex(line.split()[2][2:10])[::-1].hex().upper()

        def heard(count):
            """B's heard list entry of A, the `count`-th time it is asked for."""
            self.say(b, "B", "--mheard")
            return self.seen("B.out", "[MH] call=XX0AAA-1 ", 10, count=count)

        # Control first: with the wire off a position report of A leaves A's bridge and goes nowhere.
        wire("off")
        before = self.count("daemons.out", "tx A 21")  # 0x21 = "!", a position report
        self.say(a, "A", "--sendpos")
        lost = self.seen("daemons.out", "tx A 21", 15, count=before + 1)
        wire("-77 4")
        self.say(a, "A", "::hello from A")
        self.assertIn(FROM_A, self.seen("B.out", 'text="hello from A"', 20))
        self.seen("B.out", "rssi=-77 snr=4 hex=3A", 5)
        self.assertIn("rssi=-77dBm", heard(1))
        shown = (self.work / "B.out").read_text(errors="replace")
        self.assertIn(message_id(self.seen("daemons.out", b"hello from A".hex(), 5)), shown)  # control: the text's
        self.assertNotIn(message_id(lost), shown)
        # Control: the figures are the daemon's, not constants: the next frame comes with other ones.
        wire("-101 -3")
        self.say(a, "A", "::again from A")
        self.assertIn(FROM_A, self.seen("B.out", 'text="again from A"', 20))
        self.seen("B.out", "rssi=-101 snr=-3 hex=3A", 5)
        self.assertIn("rssi=-101dBm", heard(2))  # the heard list keeps an SNR of its own making


if __name__ == "__main__":
    unittest.main()
