"""Proofs of the mesh runner and the one mesh file, on real nodes: the good mesh passes twice alike,
and every control is meshes/real2.mesh with one thing broken, which the runner must find and name.
A check starts nothing but the runner, which ends a run whose clock stands still; one starts the air alone."""
import fcntl
import os
import re
import signal
import subprocess
import sys
import time
import unittest
import unittest.mock
from pathlib import Path

import softnode

OURS = Path(__file__).resolve().parents[1]
REAL2 = (OURS / "meshes/real2.mesh").read_text(encoding="utf-8")


def changed(old, new, text=REAL2):
    """The mesh text with its one `old` replaced by `new`."""
    assert text.count(old) == 1, old
    return text.replace(old, new)


def line_of(text, line):
    """The 1-based number of the one line of the mesh text that reads `line`."""
    return text.split("\n").index(line) + 1


class Mesh(softnode.Case):
    """What every proof on a mesh file needs: the runner on a mesh text."""

    def run_mesh(self, text, *more, node=None, folder="mesh"):
        """The runner on `text` as the mesh file self.work/test.mesh, with self.work/`folder` as its --dir.
        Returns (exit code, all it printed)."""
        (self.work / "test.mesh").write_text(text, encoding="utf-8")
        done = subprocess.run(
            [sys.executable, OURS / "tools/run_mesh.py", self.work / "test.mesh", "--dir", self.work / folder,
             "-D", f"bin={softnode.AIR}", "-D", f"node_bin={node or softnode.NODE}", "-D", "seed=1",
             "--limit", "120", *more], capture_output=True, text=True)
        return done.returncode, done.stdout + done.stderr


class Runner(Mesh):
    def wrapper(self, first_lines, arguments):
        """A program that does `first_lines` (shell) and then becomes the node with `arguments`."""
        return self.program("node-wrapper", f"{first_lines}\nexec '{softnode.NODE}' {arguments}")

    def program(self, name, lines):
        """A shell program with these lines."""
        path = self.work / name
        path.write_text(f"#!/bin/sh\n{lines}\n", encoding="utf-8")
        path.chmod(0o755)
        return path

    def test_the_good_mesh_passes_twice_alike(self):
        code, said = self.run_mesh(REAL2, "--replay")
        self.assertEqual(code, 0, said)
        self.assertIn("ok   replay: both runs gave the same air.log and node output", said)
        self.assertEqual(said.count(" simulated seconds in "), 2, said)  # each run says how long it took

    def test_a_node_that_restarts_before_the_clock_wrap_comes_back_into_the_mesh(self):
        # Node A starts 10 s before the time at which a node restarts by itself (checks/core.py): in the air's
        # time it goes on, its own clock starts at 0. Its radio comes up after that only: MeshCom's client
        # takes a first start with millis() above 2^31 for one that has to wait.
        text = changed("expect 2 air.log UP A\n", "expect 1 air.log UP A\n"
                       "expect 1 A.err node: restart before the 32-bit clock wrap\n",
                       changed("--seed={seed}01", f"--seed={{seed}}01 --clock_start_ms={2**32 - 3610 * 1000}"))
        code, said = self.run_mesh(text, "--replay")
        self.assertEqual(code, 0, said)

    def test_a_run_folder_with_a_long_path_passes(self):
        folder = "/".join(["a-folder-with-a-long-name-0123456789"] * 4)
        self.assertGreater(len(str(self.work / folder / "run/A.radio")), 107, "longer than a socket's path may be")
        code, said = self.run_mesh(REAL2, folder=folder)
        self.assertEqual(code, 0, said)

    def test_a_node_program_named_from_the_callers_folder_starts(self):
        code, said = self.run_mesh(REAL2, node=os.path.relpath(softnode.NODE))  # a node starts in its own folder
        self.assertEqual(code, 0, said)

    def test_the_air_started_alone_says_why_it_cannot_make_a_socket(self):
        (self.work / "test.mesh").write_text(REAL2, encoding="utf-8")
        long = "/".join(["a-folder-with-a-long-name-0123456789"] * 4)
        (self.work / long).mkdir(parents=True)
        (self.work / "taken/A.radio").mkdir(parents=True)  # a folder where the socket would be
        # Folders as seen from self.work: how deep that lies must not decide which reason comes.
        reasons = ((long, "its path is longer than 107 characters"), ("taken", "Address already in use"))
        for folder, why in reasons:
            with self.subTest(why):
                done = subprocess.run(
                    [Path(softnode.AIR) / "meshcom-air", "--mesh", "test.mesh", "--dir", folder,
                     "--clock", "sim", "--until", "1"], capture_output=True, text=True, timeout=60, cwd=self.work)
                self.assertEqual(done.returncode, 2, done.stderr)
                self.assertIn(f"cannot make the socket {folder}/A.radio: {why}", done.stderr)

    def test_the_air_started_alone_says_which_file_it_cannot_write_or_read(self):
        (self.work / "test.mesh").write_text("node A\n", encoding="utf-8")
        (self.work / "air/A.port").mkdir(parents=True)  # a folder where the port file would be
        (self.work / "folder.mesh").mkdir()
        reasons = (("test.mesh", "air: cannot write air/A.port"), ("folder.mesh", "air: folder.mesh: cannot read"))
        for mesh, why in reasons:
            with self.subTest(why):
                done = subprocess.run(
                    [Path(softnode.AIR) / "meshcom-air", "--mesh", mesh, "--dir", "air", "--clock", "real",
                     "--until", "1000"], capture_output=True, text=True, timeout=60, cwd=self.work)
                self.assertEqual(done.returncode, 2, done.stderr)
                self.assertIn(why, done.stderr)
                self.assertNotIn("air ready", done.stdout)

    def test_a_second_air_in_the_folder_is_refused_and_the_first_still_answers(self):
        self.air("node A\nnode B\nlink A B\n")
        log = self.work / "air/air.log"
        log.write_text("the first air's log\n", encoding="utf-8")  # no node is up: the air itself wrote no line yet
        second = subprocess.run(
            [Path(softnode.AIR) / "meshcom-air", "--mesh", "air.mesh", "--dir", "air", "--clock", "real",
             "--until", "1000"], capture_output=True, text=True, timeout=60, cwd=self.work)
        self.assertEqual(second.returncode, 2, second.stderr)
        self.assertIn("air: air: another air runs in this folder", second.stderr)
        self.assertEqual(log.read_text(encoding="utf-8"), "the first air's log\n")
        # Asked from self.work as a node does: the whole path of the socket may be too long for a socket.
        asked = subprocess.run(
            [sys.executable, "-c", "import socket; socket.socket(socket.AF_UNIX).connect('air/A.radio')"],
            capture_output=True, text=True, timeout=60, cwd=self.work)
        self.assertEqual(asked.returncode, 0, asked.stderr)

    def test_an_air_that_cannot_write_its_log_fails_the_run(self):
        air = self.work / "air-wrapper"  # the air with its log on a device that takes no byte
        air.write_text(f"#!/bin/sh\nexec '{softnode.AIR}/meshcom-air' \"$@\" --log /dev/full\n", encoding="utf-8")
        air.chmod(0o755)
        code, said = self.run_mesh(REAL2, "-D", f"air={air}")
        self.assertEqual(code, 1, said)
        self.assertIn("the air ended with exit code 2", said)
        self.assertIn("cannot write the log", (self.work / "mesh/run/air.err").read_text(encoding="utf-8"))

    def test_a_run_folder_that_cannot_be_made_is_said_in_one_line(self):
        (self.work / "a-file").write_text("", encoding="utf-8")
        code, said = self.run_mesh(REAL2, folder="a-file/below")
        self.assertEqual(code, 1, said)
        self.assertRegex(said, r"\AFAIL .*a-file/below.*\n\Z")  # and no traceback

    def test_a_folder_that_another_run_uses_is_refused_unchanged(self):
        # Without this the first run would judge the second one's files.
        (self.work / "mesh/run").mkdir(parents=True)
        (self.work / "mesh/run/air.log").write_text("the first run's\n", encoding="utf-8")
        first = os.open(self.work / "mesh", os.O_RDONLY)
        self.addCleanup(os.close, first)
        fcntl.flock(first, fcntl.LOCK_EX)
        self.assertEqual(self.run_mesh(REAL2), (1, "FAIL another run uses this --dir\n"))
        self.assertEqual((self.work / "mesh/run/air.log").read_text(encoding="utf-8"), "the first run's\n")

    def test_a_folder_that_no_run_left_is_refused_unchanged(self):
        # The user's own DIR/run or DIR/first; it may hold the log of an air that was started by hand.
        for name in ("run", "first"):
            with self.subTest(name):
                log = self.work / name / name / "air.err"
                log.parent.mkdir(parents=True)
                log.write_text("the user's\n", encoding="utf-8")
                code, said = self.run_mesh(REAL2, "--replay", folder=name)
                self.assertEqual((code, said), (1, f"FAIL {log.parent} is no folder with run_mesh.made (no earlier "
                                                   "run, or its removal was cut off): give another --dir\n"))
                self.assertEqual(log.read_text(encoding="utf-8"), "the user's\n")

    def test_an_earlier_run_stays_when_a_file_or_a_link_is_in_the_other_place(self):
        for ours, other in (("run", "first"), ("first", "run")):
            for kind in ("file", "link"):
                with self.subTest(kind, place=other):
                    base = self.work / f"{other}-{kind}"
                    (base / ours).mkdir(parents=True)
                    (base / ours / "run_mesh.made").touch()
                    (base / other).symlink_to(ours) if kind == "link" else (base / other).write_text("the user's")
                    self.assertEqual(self.run_mesh(REAL2, "--replay", folder=base.name), (
                        1, f"FAIL {base / other} is no folder with run_mesh.made (no earlier run, or its removal was "
                           "cut off): give another --dir\n"))
                    self.assertTrue((base / ours / "run_mesh.made").exists())

    def test_a_folder_where_an_air_still_runs_is_refused_unchanged(self):
        # Whichever of the two folders the air has, the other one stays too.
        made = [self.work / "mesh" / name / "run_mesh.made" for name in ("run", "first")]
        for file in made:
            file.parent.mkdir(parents=True)
            file.touch()
        for file in made:
            with self.subTest(file.parent.name):
                air = os.open(file.parent, os.O_RDONLY)  # an air holds its folder so
                fcntl.flock(air, fcntl.LOCK_EX)
                said = self.run_mesh(REAL2, "--replay")
                os.close(air)
                self.assertEqual(said, (1, f"FAIL an air still runs in {file.parent}\n"))
                self.assertEqual([file.exists() for file in made], [True, True])

    def gone(self, pid):
        """Back when the program with that process id is no more; fails after 10 s."""
        end = time.monotonic() + 10
        with self.assertRaises(ProcessLookupError, msg=f"process {pid} goes on"):
            while time.monotonic() < end:
                os.kill(pid, 0)
                time.sleep(0.02)

    def test_a_runner_ended_by_a_signal_leaves_no_air_and_no_node(self):
        (self.work / "test.mesh").write_text(REAL2, encoding="utf-8")
        node = self.wrapper("echo $$ > pid", '"$@"')
        air = self.program("air", f"echo $$ > pid; exec '{softnode.AIR}/meshcom-air' \"$@\"")
        cases = (  # the run's folder, the signal sent, whether the runner was started ignoring it, its exit code
            ("term", signal.SIGTERM, False, 128 + signal.SIGTERM),
            ("hup", signal.SIGHUP, False, 128 + signal.SIGHUP),
            ("kill", signal.SIGKILL, False, -signal.SIGKILL),  # the runner itself can end nothing any more
            ("nohup", signal.SIGHUP, True, 0))  # as under `nohup`: the run goes on to its end and passes
        for folder, number, ignored, code in cases:
            with self.subTest(folder):
                runner = subprocess.Popen(
                    [sys.executable, OURS / "tools/run_mesh.py", self.work / "test.mesh", "--dir", self.work / folder,
                     "-D", f"air={air}", "-D", f"node_bin={node}", "-D", "seed=1", "--limit", "120"],
                    stdout=subprocess.DEVNULL,
                    preexec_fn=(lambda: signal.signal(number, signal.SIG_IGN)) if ignored else None)
                self.started.append(runner)
                self.seen(f"{folder}/run/air.log", " UP B", 30)
                runner.send_signal(number)
                self.assertEqual(runner.wait(timeout=150), code)
                for file in ("pid", "A/pid", "B/pid"):  # the air's and the nodes'
                    self.gone(int((self.work / folder / "run" / file).read_text()))

    def test_a_signal_while_the_runner_ends_its_nodes_leaves_none(self):
        # The air is over at once, the node goes on: the runner waits 5 s for it when the signal comes.
        node = self.program("goes-on", "echo $$ > pid; exec sleep 600")
        (self.work / "test.mesh").write_text("seed 1\nnode A\nuntil 100\nrun {node_bin}\n", encoding="utf-8")
        air = self.program("air", "echo $$ > pid; touch A.radio; echo air ready; sleep 1; echo air done")
        runner = subprocess.Popen(
            [sys.executable, OURS / "tools/run_mesh.py", self.work / "test.mesh", "--dir", self.work / "mesh",
             "-D", f"air={air}", "-D", f"node_bin={node}"], stdout=subprocess.DEVNULL)
        self.started.append(runner)
        self.seen("mesh/run/air.out", "air done", 30)
        self.gone(int((self.work / "mesh/run/pid").read_text()))  # the runner has seen the air's end and waits for the node
        pid = int((self.work / "mesh/run/A/pid").read_text())
        os.kill(pid, 0)  # raises when the node is gone already: then this shows nothing
        runner.send_signal(signal.SIGTERM)
        self.assertEqual(runner.wait(timeout=30), 128 + signal.SIGTERM)
        self.gone(pid)

    def test_a_program_whose_runner_is_gone_at_its_start_does_not_run(self):
        # The kernel ends a program with its runner from the moment the program asks for that. A runner that went
        # before that moment is played here by another process id for the runner. Control: the same call as it is.
        with unittest.mock.patch.object(sys, "path", [str(OURS / "tools"), *sys.path]):
            import run_mesh
        with unittest.mock.patch("os.getpid", return_value=1):
            self.assertEqual(run_mesh.start(["touch", "orphan"], self.work).wait(10), 1)
        self.assertEqual(run_mesh.start(["touch", "child"], self.work).wait(10), 0)
        self.assertEqual([(self.work / name).exists() for name in ("orphan", "child")], [False, True])

    def test_a_run_that_ended_too_early_fails(self):
        # The air of this check says nothing wrong. A node that ends in the last moment, by a crash or as if all
        # were well, and an air that ends before it says that the run is over. Control: the same air and a node
        # that ends as nodes do when the air's clock is gone.
        text = "seed 1\nnode A\nuntil 100\nrun {node_bin}\n"
        done, short = "echo air ready; echo air done", "echo air ready"
        for name, air, code, words in (("good", done, 69, None), ("crash", done, 42, "node A ended with exit code 42"),
                                       ("zero", done, 0, "node A ended with exit code 0"),
                                       ("short", short, 69, "the air ended without its line 'air done'")):
            with self.subTest(name):
                got, said = self.run_mesh(text, "-D", f"air={self.program('air', 'touch A.radio; ' + air)}",
                                          node=self.program("node", f"exit {code}"), folder=name)
                self.assertEqual(got, 1 if words else 0, said)
                self.assertIn(f"FAIL {words}" if words else "PASS", said)

    def test_a_wrong_line_fails_the_run_and_names_file_and_line(self):
        wrong = (  # the good line, what stands there instead (its last line is the wrong one), who refuses it, how
            ("expect 2 air.log UP A", "expekt 2 air.log UP A", "air", "unknown word 'expekt'"),
            ("link A B rssi=-90 snr=8", "lnk A B rssi=-90 snr=8", "air", "unknown word 'lnk'"),
            ("link A B rssi=-90 snr=8", "link A C rssi=-90 snr=8", "air", "link names the unknown node C"),
            ("node B start=7300", "node B start=soon", "air", "node wants"),
            ("until 300000", "until soon", "runner", "not understood"),
            ("until 300000", "until 0", "runner", "not understood"),
            ("input A --setinfo on", "input A @soon --setinfo on", "runner", "not understood"),
            ("input A --setinfo on", "input A @60000", "runner", "not understood"),
            ("expect 2 air.log UP A", "expect -2 air.log UP A", "runner", "not understood"),
            ("expect 2 air.log UP A", "expect 2++ air.log UP A", "runner", "not understood"),
            ("until 300000", "until 300000\nuntil 5", "runner", "a second 'until' line"),
            ("args A --seed={seed}01", "args A --seed={seed}01\nrun true", "runner", "a second 'run' line"),
        )
        for good, bad, who, words in wrong:
            with self.subTest(bad):
                text = changed(good + "\n", bad + "\n")
                code, said = self.run_mesh(text)
                self.assertEqual(code, 1 if who == "air" else 2, said)
                self.assertIn(f"test.mesh: line {line_of(text, bad.split(chr(10))[-1])}: ", said)
                self.assertIn(words, said)

    def test_an_input_line_with_a_time_reaches_the_nodes_input_with_one_blank(self):
        text = changed("input A --setinfo on\n", "input A --setinfo on\ninput A @1000\t  --setinfo on\n")
        code, said = self.run_mesh(changed("until 300000", "until 20000", text))
        self.assertNotEqual(code, 2, said)
        self.assertNotIn("not understood", said)
        self.assertIn("\n@1000 --setinfo on\n", (self.work / "mesh/run/A.in").read_text(encoding="utf-8"))

    def test_an_input_line_reaches_the_nodes_input_as_written(self):
        # No shell reads a console line: one quote alone is no mistake, and blanks inside stay.
        line = "::don't \"wait\"  now"
        text = changed("input A --setinfo on\n", f"input A --setinfo on\ninput A {line}\n")
        code, said = self.run_mesh(changed("until 300000", "until 20000", text))
        self.assertNotEqual(code, 2, said)
        self.assertNotIn("not understood", said)
        self.assertIn(f"\n{line}\n", (self.work / "mesh/run/A.in").read_text(encoding="utf-8"))

    def test_a_removed_link_fails_the_expect_lines(self):
        code, said = self.run_mesh(changed("link A B rssi=-90 snr=8\n", ""))
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL expect 3+ air.log RX A from=B   (found 0)", said)

    def test_a_text_crosses_two_hops_and_its_ack_comes_back(self):
        # meshes/real5.mesh, a line of five: N1's text to N3 goes over N2 and N3's ACK comes back over N2.
        text = (OURS / "meshes/real5.mesh").read_text(encoding="utf-8")
        over_n2 = ('expect 1 N3.out rx.pkt via=rf2 src=XX0AA-1 path=XX0AB-1 dst=XX0AC-1 text="hello over two',
                   'expect 1 N1.out rx.pkt via=rf2 src=XX0AC-1 path=XX0AB-1 dst=XX0AA-1 text="XX0AA-1')
        code, said = self.run_mesh(text)
        self.assertEqual(code, 0, said)
        for line in over_n2:
            self.assertIn(f"ok   {line}   (found 1)", said)
        # The answer is the ACK of this very text: it names the number that N1 gave the text.
        shown = {node: (self.work / f"mesh/run/{node}.out").read_text(errors="replace") for node in ("N1", "N3")}
        over = r'rx\.pkt via=rf2 .* src={} path=XX0AB-1 dst={} .* text="{}"'
        number = re.search(over.format("XX0AA-1", "XX0AC-1", r"hello over two hops\{(\d+)"), shown["N3"]).group(1)
        answers = re.findall(over.format("XX0AC-1", "XX0AA-1", r"XX0AA-1 +:(\w+)"), shown["N1"])
        self.assertEqual(answers, [f"ack{number}"])
        # Control: without the link between N2 and N3 neither line is there.
        code, said = self.run_mesh(changed("link N2 N3 rssi=-95 snr=5\n", "", text))
        self.assertEqual(code, 1, said)
        for line in over_n2:
            self.assertIn(f"FAIL {line}   (found 0)", said)

    def test_a_node_that_ends_fails_the_run(self):
        # The node refuses an argument that is no --key=value and ends at once.
        code, said = self.run_mesh(changed("args A --seed={seed}01\n", "args A --seed={seed}01 not-an-option\n"))
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL node A ended before the air", said)
        self.assertIn("run 1: failed after ", said)  # and not how many simulated seconds: it did not run them
        self.assertNotIn(" simulated seconds in ", said)

    def test_a_node_that_ends_halfway_through_the_run_fails_it(self):
        # A stand-in node that follows the clock to 50 of 100 ms and ends with an error: the air waits for it.
        node = self.work / "ends"
        node.write_text(f"#!{sys.executable}\n" + """import socket, sys
lines = socket.socket(socket.AF_UNIX)
lines.connect(sys.argv[1])
lines = lines.makefile("rw")
lines.readline()
lines.write("WAIT 50000\\n")
lines.flush()
lines.readline()
sys.exit(1)
""", encoding="utf-8")
        node.chmod(0o755)
        code, said = self.run_mesh("seed 1\nnode A\nuntil 100\nrun {node_bin} {dir}/{node}.clock\n", node=node)
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL node A ended before the air", said)

    def follow_the_clock(self, pause_s, step_us):
        """20 simulated seconds with a stand-in node that only answers the clock, under a limit of 3 s."""
        node = self.work / "stand-in"
        node.write_text(f"#!{sys.executable}\n" + f"""import socket, sys, time
clock = socket.socket(socket.AF_UNIX)
clock.connect(sys.argv[1])
lines = clock.makefile("rw")
while go := lines.readline():
    time.sleep({pause_s})
    lines.write("WAIT %d\\n" % (int(go.split()[1]) + {step_us}))
    lines.flush()
sys.exit(69)  # as a node does when the air's clock is gone
""", encoding="utf-8")
        node.chmod(0o755)
        return self.run_mesh("seed 1\nnode A\nuntil 20000\nrun {node_bin} {dir}/{node}.clock\n", "--limit", "3",
                             node=node)

    def test_a_clock_that_stands_still_ends_the_run_at_the_limit(self):
        # The stand-in asks for the same time again and again: the air's own 30 s for one step never end this run.
        code, said = self.follow_the_clock(pause_s=0, step_us=0)
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL the simulated clock stood still for 3 real seconds", said)

    def test_a_slow_run_whose_clock_goes_on_passes_a_limit_shorter_than_the_run(self):
        # A stand-in node that only follows the clock (air/src/main.cpp: GO <now> <free>, WAIT <until>) and
        # takes 0.2 real seconds for each simulated second: 20 simulated seconds take 4 s and more, the
        # limit is 3 s without a step of the clock.
        started = time.monotonic()
        code, said = self.follow_the_clock(pause_s=0.2, step_us=1000000)
        self.assertEqual(code, 0, said)
        self.assertGreater(time.monotonic() - started, 3)

    @unittest.skipUnless(softnode.FULL, "full set only: waits the 10 s the runner gives an air to start")
    def test_an_air_that_hangs_and_takes_no_sigterm_is_ended_by_the_runner(self):
        # A stand-in air that hangs before its "air ready" line, in it, after it and in a later line.
        stood_still = "FAIL the simulated clock stood still for 3 real seconds"
        for first, words in (("", "FAIL the air did not start: it said nothing"),
                             ("printf 'air ready'", "FAIL the air did not start: it said nothing"),
                             ("echo air ready", stood_still),
                             ("echo air ready; printf half", stood_still)):
            with self.subTest(first):
                air = self.work / "stand-in-air"
                air.write_text(f"#!/bin/sh\ntrap '' TERM\n{first}\nexec sleep 600\n", encoding="utf-8")
                air.chmod(0o755)
                code, said = self.run_mesh("seed 1\nnode A\nuntil 20000\nrun true\n", "--limit", "3",
                                           "-D", f"air={air}")
                self.assertEqual(code, 1, said)
                self.assertIn(words, said)

    @unittest.skipUnless(softnode.FULL, "full set only: waits the 30 s the air gives a node")
    def test_a_node_that_never_comes_to_the_clock_ends_the_air_by_its_own_rule(self):
        # The air gives a node 30 real seconds for one step and ends with its exit code 3: sooner than the
        # limit of 60 s, which only ends this check when that rule is broken.
        code, said = self.run_mesh(REAL2, "--limit", "60", node=self.wrapper("exec sleep 600", ""))
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL the air ended with exit code 3", said)
        self.assertNotIn("stood still", said)
        self.assertIn("air: no WAIT from A within 30 s (not connected)",
                      (self.work / "mesh/run/air.err").read_text(encoding="utf-8"))

    def test_a_node_on_the_real_network_fails_the_run(self):
        # The wrapper only says the line a node says when its network is on; no connection is made.
        node = self.wrapper("echo '[NET ]...network on' >&2", '"$@"')
        code, said = self.run_mesh(changed("until 300000", "until 30000"), node=node)
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL node A has the real network on", said)

    def test_nodes_with_another_seed_each_run_fail_the_replay(self):
        # The wrapper gives each node its process id as seed: the two runs of --replay get other seeds.
        node = self.wrapper("", '"$@" --seed=$$')
        text = changed("args A --seed={seed}01\n", "", changed("args B --seed={seed}02\n", ""))
        code, said = self.run_mesh(changed("until 300000", "until 60000", text), "--replay", node=node)
        self.assertEqual(code, 1, said)
        self.assertIn("FAIL replay: the two runs differ", said)
        sent = [[line for line in (self.work / "mesh" / run / "air.log").read_text().splitlines() if " TX " in line]
                for run in ("first", "run")]
        self.assertTrue(sent[0] and sent[1], "both runs must have sent frames")
        self.assertNotEqual(sent[0], sent[1], "the frames and their times must differ, not only a printed seed")

    def test_a_difference_in_a_nodes_output_alone_fails_the_replay(self):
        # The wrapper prints its process id on the node's standard output, or it writes a file more in the second
        # run, which has another time zone: air.log stays the same.
        for first_line, where in (("echo $$", "A.out line 1"),
                                  ('[ "$TZ" != "<+14>-14" ] || echo > ../C.out', "C.out: missing in one of the runs")):
            with self.subTest(first_line), unittest.mock.patch.dict(os.environ, TZ="UTC0"):
                code, said = self.run_mesh(changed("until 300000", "until 20000"), "--replay",
                                           node=self.wrapper(first_line, '"$@"'))
                self.assertEqual(code, 1, said)
                self.assertIn(f"FAIL replay: the two runs differ at {where}", said)

    def test_the_second_run_of_a_replay_has_another_time_zone_and_one_core(self):
        # Each wrapper prints one of the two on one of the node's outputs; the last one shows that a
        # node's error output is compared too. The first run is in UTC, whatever the PC's zone.
        cores = "grep Cpus_allowed: /proc/self/status"  # nproc also follows OpenMP's settings
        for first_line, file in (("date +%Z", "A.out"), (cores, "A.out"), ("date +%Z >&2", "A.err")):
            with self.subTest(first_line):
                if first_line == cores and len(os.sched_getaffinity(0)) == 1:
                    self.skipTest("this process may use one core only: both runs have one")
                with unittest.mock.patch.dict(os.environ, TZ="UTC0"):
                    code, said = self.run_mesh(changed("until 300000", "until 20000"), "--replay",
                                               node=self.wrapper(first_line, '"$@"'))
                self.assertEqual(code, 1, said)
                self.assertIn(f"FAIL replay: the two runs differ at {file} line 1", said)


if __name__ == "__main__":
    unittest.main()
