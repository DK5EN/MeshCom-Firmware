"""softnode.py: what the proofs in checks/*.py share: the built programs, a folder, start, wait, end.

tools/check runs every checks/*.py as a unittest file and says where things are, in the environment:
  SOFTNODE_NODE    the built meshcom-node
  SOFTNODE_AIR     the folder with meshcom-air and meshcom-air-cable
  SOFTNODE_WORK    a folder for this run alone; each proof file gets its own folder below it
  SOFTNODE_BRIDGE  a meshcom-loraham-bridge binary: `check full --bridge <binary>`
  SOFTNODE_LHPC    a loraham-pi-control checkout: `check full --lhpc <checkout>`
  SOFTNODE_SET     quick or full: a long proof runs in full only (@unittest.skipUnless(softnode.FULL, ...))
  SOFTNODE_EMULATOR  yours to set: a program that starts one emulator node; without it interop.py is skipped

A proof file uses it like this:

    import softnode

    class Page(softnode.Case):
        def test_the_page_answers(self):
            node = self.start("A", f"--net_addr={softnode.address(1)}")
            self.assertTrue(self.wait_line("A.out", "sys.ready has_ip=", 30))

Every program a test starts is ended when the test ends, whatever happened in it.
"""
import itertools
import os
import re
import shutil
import socket
import subprocess
import sys
import time
import unittest
from pathlib import Path

# A proof file started alone from a git hook: git's own variables would turn the git calls of a proof to the
# user's repository (tools/check drops them the same way before it starts one).
for _name in subprocess.run(["git", "rev-parse", "--local-env-vars"], check=True, capture_output=True,
                            text=True).stdout.split():
    os.environ.pop(_name, None)
os.environ["GIT_CONFIG_GLOBAL"] = os.devnull  # the proofs' small repositories: no signing, no hooks of the user

NODE = os.environ.get("SOFTNODE_NODE", "")
AIR = os.environ.get("SOFTNODE_AIR", "")
BRIDGE = os.environ.get("SOFTNODE_BRIDGE", "")
FULL = os.environ.get("SOFTNODE_SET") == "full"
STOPS = itertools.count(1)  # numbers the last line of every say()


def address(n):
    """The n-th loopback address of this run (n = 1..254): no two runs on one PC share one, so two
    windows can run the same proof at the same time and every node keeps the firmware's own ports."""
    pid = os.getpid()
    return f"127.{1 + pid // 256 % 254}.{pid % 256}.{n}"


def free_port():
    """A TCP port nobody listens on right now, for a stand-in server of a proof."""
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class Case(unittest.TestCase):
    """A test with its own empty folder self.work and programs that end with it."""

    def setUp(self):
        base = Path(os.environ.get("SOFTNODE_WORK") or self.skipTest("SOFTNODE_WORK is not set: run tools/check"))
        self.work = base.resolve() / Path(sys.modules[type(self).__module__].__file__).stem / self._testMethodName
        shutil.rmtree(self.work, ignore_errors=True)
        self.work.mkdir(parents=True)
        self.started = []
        self.addCleanup(self.end_all)

    def start(self, name, *arguments, program=None, folder=None, stdin=subprocess.PIPE, zone=None):
        """Start a node (or `program`) with the folder self.work/<folder or name>; its output goes to
        self.work/<name>.out and <name>.err. Returns the process; write console lines to its stdin.
        `zone` is the time zone the PC seems to have for it (TZ)."""
        with open(self.work / f"{name}.out", "ab") as out, open(self.work / f"{name}.err", "ab") as err:
            process = subprocess.Popen(
                [str(program or NODE), f"--dir={self.work / (folder or name)}", *map(str, arguments)],
                stdin=stdin, stdout=out, stderr=err, cwd=self.work, env=dict(os.environ, TZ=zone) if zone else None)
        self.started.append(process)
        return process

    def air(self, mesh):
        """Starts the simulated air on the real clock with the mesh text `mesh`; back when it is ready. A
        node X of the mesh finds its radio at unix:air/X.radio, and over TCP at the address in air/X.port.
        The air writes what it carries to air/air.log."""
        (self.work / "air").mkdir()
        (self.work / "air.mesh").write_text(mesh)
        with open(self.work / "air.out", "ab") as out:
            self.started.append(subprocess.Popen(
                [Path(AIR) / "meshcom-air", "--mesh", "air.mesh", "--dir", "air", "--clock", "real"],
                stdout=out, stderr=subprocess.STDOUT, cwd=self.work))
        self.seen("air.out", "air ready", 10)

    def heard(self, node, text):
        """Whether the node `node` of the mesh got a frame that holds the bytes `text` from the air. air.log
        names a frame by its number: `TX G #4 ... hex=<the frame>`, `RX R #4 from=G ...`."""
        log = (self.work / "air/air.log").read_text()
        return any(f" RX {node} {number} " in log
                   for number in re.findall(rf" TX \w+ (#\d+) .*hex=\w*{text.hex()}", log))

    def wait_line(self, file, text, seconds, count=1):
        """The `count`-th line of self.work/<file> that holds `text`, or None when `seconds` have passed.
        Waits for the line, never for a fixed time. A last line without its line end is not a line yet:
        the program may still be writing it."""
        end = time.monotonic() + seconds
        while True:
            try:
                whole = (self.work / file).read_text(errors="replace").rpartition("\n")[0]
                lines = [line for line in whole.splitlines() if text in line]
                if len(lines) >= count:
                    return lines[count - 1]
            except FileNotFoundError:
                pass
            if time.monotonic() > end:
                return None
            time.sleep(0.1)

    def seen(self, file, text, seconds, count=1):
        """wait_line() that fails the test, with what it waited for, when `seconds` pass without the line."""
        line = self.wait_line(file, text, seconds, count=count)
        self.assertTrue(line, f"{file}: no line with {text!r} within {seconds} s (wanted {count} of them)")
        return line

    def count(self, file, text):
        """How often self.work/<file> holds `text` right now."""
        return (self.work / file).read_text(errors="replace").count(text)

    def say(self, node, name, *lines, seconds=20):
        """Console lines to the started node `name`; back when the node has run them all, fails after
        `seconds`. MeshCom reads its console letter by letter and runs line after line. Its echo is no
        sign that a line has run: the node's other output falls between the letters. So a last line
        follows that MeshCom does not know, and its answer to that one, a whole line of its own, is
        waited for."""
        stop = f"--proof-stop-{next(STOPS):03d}"
        node.stdin.write("".join(f"{line}\n" for line in (*lines, stop)).encode())
        node.stdin.flush()
        self.seen(f"{name}.out", f"...wrong command {stop}", seconds)

    def end_all(self):
        for process in self.started:
            if process.poll() is None:
                process.kill()
            process.wait()
            if process.stdin:
                process.stdin.close()
