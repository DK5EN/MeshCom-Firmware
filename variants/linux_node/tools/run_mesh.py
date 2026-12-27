#!/usr/bin/env python3
"""run_mesh.py: start one simulated air and its nodes, wait, check who received what.

  run_mesh.py TEST.mesh --dir DIR [-D name=value]... [--replay] [--limit SECONDS]

TEST.mesh is one plain text file for the air and for this runner (a line that starts with
'#' is a comment). The air reads the lines that say which node hears which (seed, node,
link: top of air/src/layout.h). The runner reads the lines that begin with one of its five
words (WORDS below) and leaves every other line to the air, which refuses what it does not
know. So every line has one strict reader:

  until 6000                     simulated milliseconds the mesh runs
  run {node_bin} --dir={dir}/{node} --clock=sim:unix:{dir}/{node}.clock --radio=unix:{dir}/{node}.radio
                                 the command of every node; {node} = its name in the file,
                                 {dir} = the run folder (as the node sees it from its own
                                 folder: ..), other {names} come from -D;
                                 quotes as in a shell keep words together
  args A --seed=101              more arguments for one node
  input A --setcall XX0XX-1      one line for that node's standard input (its console); the
                                 node finds all its input lines waiting when it starts
  input A @60000 --mheard        the same, with a time: the node gives that line to its
                                 console at that simulated millisecond of the air's clock;
                                 a node's lines keep their order, the lines behind it wait too
  expect 1 air.log RX B from=A   that many lines of that file in the run folder hold all
  expect 0 air.log RX C from=A   these words (whole words, any order); "2+" = at least 2

The run folder is DIR/run, made new each time; the runner marks it with the file run_mesh.made, and a
DIR/run without that file is not touched and ends this run. Per node X it gets X.in (the input lines),
X.out and X.err (the node's output) and the folder X/ (the node's working folder), beside what the air
writes there (air.log, air.out, air.err, X.radio, X.clock). The air starts in the run folder and
a node in its folder X/, and both name the sockets by relative paths: the path of a Unix
socket holds only 107 characters, and so a long path of DIR does no harm. The nodes are
those of the file's node lines. A node must not end before the air; when the air has ended, a node
ends by itself with exit code 69 (its clock is gone) or is ended, and any other exit code fails the run.

--replay runs the mesh twice in the same folder (the first run is kept as DIR/first, in place
of an older one) and also fails when air.log or any node's output differs between the two
runs. The second run is made in another time zone and on one core, and a node's output is
X.out and X.err: the result of a mesh must depend on neither.

A mesh run stays off the real network, or its result would depend on it: a node that
writes the line "[NET ]...network on" to X.err fails the run.

--limit: the real seconds the simulated clock may stand still (default 300); the air says a line
at each new simulated second. The run as a whole has no limit: its real time depends on the PC.

Exit code: 0 = all held, 1 = a check failed or a program failed, 2 = bad call or file.
"""
import argparse
import ctypes
import fcntl
import os
import random
import re
import shlex
import shutil
import signal
import subprocess
import sys
import time

AIR_START_S = 10    # real seconds the air may take to make its sockets
NODE_END_S = 5      # real seconds a node gets to end by itself after the air ended
MADE = "run_mesh.made"  # an empty file in every folder of a run: only such a folder is ever taken away
NETWORK_ON = "[NET ]...network on"  # a node's word that it uses the PC's network
# First words of the runner's lines in a mesh file; the air skips these lines (kRunnerWords, air/src/layout.cpp).
WORDS = ("until", "run", "args", "input", "expect")
TIMED = re.compile(r"@[0-9]+")  # first word of an input line that has a time
COUNT = re.compile(r"[0-9]+\+?")  # first word of an expect line


class BadFile(Exception):
    pass


def read_test(path):
    """The runner's lines of the mesh file as a dict; BadFile names the line that is wrong."""
    test = {"mesh": os.path.abspath(path), "until": None, "run": None, "args": {}, "input": {}, "expect": []}
    with open(path, encoding="utf-8") as handle:
        for number, raw in enumerate(handle, 1):
            if not raw.strip() or raw.split()[0] not in WORDS:
                continue  # empty, or a line of the air
            try:
                words = raw.split() if raw.split()[0] == "input" else shlex.split(raw)  # a console line as it is
                key, rest = words[0], words[1:]
                if key in ("until", "run") and test[key] is not None:
                    raise BadFile(f"{path}: line {number}: a second '{key}' line")
                if key == "until" and len(rest) == 1:
                    test["until"] = int(rest[0])
                    if test["until"] < 1:  # the air takes 0 as "no end"
                        raise ValueError
                elif key == "run" and rest:
                    test["run"] = rest
                elif key == "args" and len(rest) >= 2:
                    test["args"].setdefault(rest[0], []).extend(rest[1:])
                elif key == "input" and len(rest) >= 2:
                    line = raw.split(None, 2)[2].rstrip("\n")  # as written, quotes and all
                    if rest[1].startswith("@"):  # a time is @ and a whole number, and a text follows it
                        if not (TIMED.fullmatch(rest[1]) and len(rest) >= 3):
                            raise ValueError
                        line = rest[1] + " " + line.split(None, 1)[1]  # the node wants one blank after the time
                    test["input"].setdefault(rest[0], []).append(line)
                elif key == "expect" and len(rest) >= 3 and COUNT.fullmatch(rest[0]):
                    at_least = rest[0].endswith("+")
                    test["expect"].append((int(rest[0].rstrip("+")), at_least, rest[1], rest[2:]))
                else:
                    raise ValueError
            except ValueError:
                raise BadFile(f"{path}: line {number}: not understood: {raw.strip()}") from None
    for key in ("until", "run"):
        if test[key] is None:
            raise BadFile(f"{path}: no '{key}' line")
    return test


def lock(folder, held):
    """Takes the folder's lock to the end of the runner; ends it with `held` when another program has it."""
    try:
        fcntl.flock(os.open(folder, os.O_RDONLY), fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        sys.exit("FAIL " + held)


def take_away(folders):
    """What earlier runs left goes. Anything but a folder with MADE, or an air running in one, ends this run before one goes."""
    folders = [folder for folder in folders if os.path.lexists(folder)]
    for folder in folders:
        if os.path.islink(folder) or not os.path.isfile(os.path.join(folder, MADE)):
            sys.exit(f"FAIL {folder} is no folder with {MADE} (no earlier run, or its removal was cut off): give another --dir")
        lock(folder, f"an air still runs in {folder}")
    for folder in folders:
        shutil.rmtree(folder)


def start(command, folder, **files):
    """Starts the air or a node. The kernel ends it when this runner is gone, however it went (1 = PR_SET_PDEATHSIG)."""
    return subprocess.Popen(command, cwd=folder, preexec_fn=lambda runner=os.getpid(): (
        ctypes.CDLL(None).prctl(1, signal.SIGKILL) == 0 and os.getppid() == runner or os._exit(1)), **files)


def said(run_dir, file_name="air.out"):
    """The lines in that file so far. A line without its end does not count, so nothing waits for one."""
    with open(os.path.join(run_dir, file_name), encoding="utf-8", errors="replace") as out:
        return out.read().split("\n")[:-1]


def run_once(test, air, run_dir, names, limit_s):
    """One run in a new run_dir. Returns the list of failures (texts); empty = it ran."""
    os.makedirs(run_dir)
    open(os.path.join(run_dir, MADE), "x").close()
    failures, nodes = [], {}
    with open(os.path.join(run_dir, "air.err"), "wb") as err, open(os.path.join(run_dir, "air.out"), "wb") as out:
        air_proc = start([air, "--mesh", test["mesh"], "--dir", ".", "--clock", "sim", "--until", str(test["until"])],
                         run_dir, stdout=out, stderr=err)
    try:
        # The air prints "air ready ..." when its sockets are there, or ends with an error.
        deadline = time.monotonic() + AIR_START_S
        while not said(run_dir) and air_proc.poll() is None and time.monotonic() < deadline:
            time.sleep(0.02)
        if not "".join(said(run_dir)[:1]).startswith("air ready"):
            air_proc.kill()  # ended already, or hangs without a word
            air_proc.wait()
            return [f"the air did not start: {' '.join(said(run_dir, 'air.err')) or 'it said nothing'}"]
        node_names = sorted(f[:-len(".radio")] for f in os.listdir(run_dir) if f.endswith(".radio"))
        unknown = [n for n in list(test["args"]) + list(test["input"]) if n not in node_names]
        if unknown:
            return [f"args or input for {unknown[0]}: no such node in the mesh file"]
        for name in node_names:
            values = dict(names, dir="..", node=name)  # the run folder, seen from the node's own folder
            try:
                command = [word.format(**values) for word in test["run"] + test["args"].get(name, [])]
            except (KeyError, IndexError, ValueError) as error:
                return [f"run line: unknown name {error}; give it with -D"]
            os.makedirs(os.path.join(run_dir, name))
            with open(os.path.join(run_dir, name + ".in"), "w", encoding="utf-8") as lines:
                lines.writelines(line + "\n" for line in test["input"].get(name, []))
            with open(os.path.join(run_dir, name + ".in"), "rb") as lines, \
                    open(os.path.join(run_dir, name + ".out"), "wb") as out, \
                    open(os.path.join(run_dir, name + ".err"), "wb") as err:
                try:
                    nodes[name] = start(command, os.path.join(run_dir, name), stdin=lines, stdout=out, stderr=err)
                except OSError as error:
                    return [f"node {name}: cannot start {command[0]}: {error.strerror}"]
        # Wait for the air; a node that ends while the air still runs ends the run at once.
        moved = time.monotonic()  # when the air last said a line: its clock went on
        code, lines = None, []
        while code is None:
            try:
                code = air_proc.wait(timeout=0.5)
            except subprocess.TimeoutExpired:
                ended = [name for name, proc in nodes.items() if proc.poll() is not None]
                # The air prints "air done" before it closes a socket, so a node that ended
                # without that line on the air's output did not end because the run was over.
                if len(now := said(run_dir)) > len(lines):
                    moved, lines = time.monotonic(), now
                if ended and "air done" not in lines:
                    return [f"node {ended[0]} ended before the air (see {run_dir}/{ended[0]}.err)"]
                if time.monotonic() - moved > limit_s:
                    return [f"the simulated clock stood still for {limit_s} real seconds"]
        if code != 0:
            failures.append(f"the air ended with exit code {code} (see {run_dir}/air.err)")
        elif "air done" not in said(run_dir):
            failures.append(f"the air ended without its line 'air done' (see {run_dir}/air.out)")
        return failures
    finally:
        air_proc.kill()  # does nothing when it has ended
        air_proc.wait()
        # A node may end by itself when the air is gone; one that goes on is ended here.
        deadline = time.monotonic() + NODE_END_S
        for name, proc in nodes.items():
            try:
                code = proc.wait(timeout=max(0.0, deadline - time.monotonic()))
                if code != 69:  # 69 = the air's clock is gone (core/src/clock_client.cpp); into the list returned above
                    failures.append(f"node {name} ended with exit code {code} (see {run_dir}/{name}.err)")
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


def check_expectations(test, run_dir):
    """One printed line per expect line. Returns the number that did not hold."""
    failed = 0
    for want, at_least, file_name, words in test["expect"]:
        try:
            with open(os.path.join(run_dir, file_name), encoding="utf-8", errors="replace") as handle:
                found = sum(1 for line in handle if set(words) <= set(line.split()))
        except OSError:
            found = None
        holds = found is not None and (found >= want if at_least else found == want)
        failed += not holds
        seen = "no such file" if found is None else f"found {found}"
        print(f"{'ok  ' if holds else 'FAIL'} expect {want}{'+' if at_least else ''} {file_name} "
              f"{' '.join(words)}   ({seen})")
    return failed


def nodes_on_the_network(run_dir):
    """Names of the nodes whose X.err holds the line NETWORK_ON."""
    return [file_name[:-len(".err")] for file_name in sorted(os.listdir(run_dir))
            if file_name.endswith(".err") and NETWORK_ON in said(run_dir, file_name)]


def first_difference(first_dir, second_dir):
    """Text naming the first line that differs in air.log or a node's output, or None."""
    names = ["air.log"] + sorted(f for f in {*os.listdir(first_dir), *os.listdir(second_dir)}
                                  if f.endswith((".out", ".err")) and not f.startswith("air."))
    for name in names:
        try:
            with open(os.path.join(first_dir, name), "rb") as a, open(os.path.join(second_dir, name), "rb") as b:
                lines_a, lines_b = a.read().split(b"\n"), b.read().split(b"\n")
        except OSError:
            return f"{name}: missing in one of the runs"
        if lines_a != lines_b:
            number = next((i for i, (x, y) in enumerate(zip(lines_a, lines_b)) if x != y),
                          min(len(lines_a), len(lines_b)))
            return f"{name} line {number + 1}"
    return None


def main():
    parser = argparse.ArgumentParser(description="Run a mesh test: one simulated air and its nodes.")
    parser.add_argument("test", help="the mesh test file")
    parser.add_argument("--dir", required=True, help="folder for the run (DIR/run is made new)")
    parser.add_argument("-D", action="append", default=[], metavar="name=value",
                        help="a {name} for the run line; node_bin = the path of the node program; "
                             "{bin}/meshcom-air is the air unless -D air=PATH")
    parser.add_argument("--replay", action="store_true", help="run twice and compare")
    parser.add_argument("--limit", type=int, default=300,
                        help="real seconds the simulated clock may stand still (default 300)")
    args = parser.parse_args()
    names = dict(item.split("=", 1) for item in args.D if "=" in item)
    air = os.path.abspath(names.get("air") or os.path.join(names.get("bin", ""), "meshcom-air"))
    if "node_bin" in names:  # a path seen from here, as the air's: a node starts in its own folder
        names["node_bin"] = os.path.abspath(names["node_bin"])
    try:
        test = read_test(args.test)
    except (OSError, BadFile) as error:
        print(error, file=sys.stderr)
        return 2
    if not os.path.isfile(air):
        print(f"no air program at '{air}': give -D bin=DIR or -D air=PATH", file=sys.stderr)
        return 2
    for number in (signal.SIGTERM, signal.SIGHUP):  # `timeout`, `kill`: end as Ctrl-C does, with air and nodes
        if signal.getsignal(number) != signal.SIG_IGN:
            signal.signal(number, lambda got, _: sys.exit(128 + got))
    base = os.path.abspath(args.dir)
    os.makedirs(base, exist_ok=True)
    lock(base, "another run uses this --dir")
    run_dir, first_dir = os.path.join(base, "run"), os.path.join(base, "first")
    take_away([run_dir, first_dir] if args.replay else [run_dir])
    bad = 0
    for attempt in range(2 if args.replay else 1):
        if attempt == 1:
            os.rename(run_dir, first_dir)
            os.environ["TZ"] = "<+14>-14"  # 14 hours ahead of UTC, in a form that needs no zone files
            os.sched_setaffinity(0, {random.choice(list(os.sched_getaffinity(0)))})  # and one core, any
        started = time.monotonic()
        failures = run_once(test, air, run_dir, names, args.limit)
        took = f"{time.monotonic() - started:.1f} real seconds"
        print(f"run {attempt + 1}: failed after {took}" if failures else
              f"run {attempt + 1}: {test['until'] / 1000:g} simulated seconds in {took}")
        failures += [f"node {name} has the real network on (see {run_dir}/{name}.err)"
                     for name in nodes_on_the_network(run_dir)]
        for text in failures:
            print(f"FAIL {text}")
        bad += len(failures) + check_expectations(test, run_dir)
    if args.replay:
        where = first_difference(first_dir, run_dir)
        print("ok   replay: both runs gave the same air.log and node output" if where is None
              else f"FAIL replay: the two runs differ at {where}")
        bad += where is not None
    print("PASS" if not bad else f"FAIL ({bad})")
    return 1 if bad else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as error:  # a folder that cannot be made, a program that cannot be started
        sys.exit(f"FAIL {error}")
