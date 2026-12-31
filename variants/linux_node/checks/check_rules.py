"""The controls of tools/check, tools/size.py and the proofs' shared helper (softnode.py): each rule must
fail on a deliberately broken setup.

  python3 variants/linux_node/checks/check_rules.py
"""
import ast
import contextlib
import fcntl
import importlib.machinery
import importlib.util
import io
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
import unittest.mock
from pathlib import Path

import softnode

TOOLS = Path(__file__).resolve().parents[1] / "tools"


def load(name):
    loader = importlib.machinery.SourceFileLoader(name.replace(".", "_"), str(TOOLS / name))
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
    loader.exec_module(module)
    return module


check, size = load("check"), load("size.py")


class Paths(unittest.TestCase):
    def test_a_file_outside_our_two_places_is_named(self):
        ours = ["variants/linux_node/PIN", "test/test_softnode_core/test_main.cpp"]
        self.assertEqual(check.foreign_paths(ours), [])
        self.assertEqual(check.foreign_paths(ours + ["platformio.ini", "variants/linux_nodes/x"]),
                         ["platformio.ini", "variants/linux_nodes/x"])

    def test_a_path_of_ours_in_meshcoms_tree_is_named(self):
        self.assertEqual(check.taken_paths(["variants/t_deck/platformio.ini", "test/test_compress/a.cpp"]), [])
        self.assertEqual(check.taken_paths(["variants/linux_node/platformio.ini"]),
                         ["variants/linux_node/platformio.ini"])


class ProofHelper(unittest.TestCase):
    def test_a_line_that_is_still_being_written_is_no_line_yet(self):
        with tempfile.TemporaryDirectory() as folder:
            case = softnode.Case()
            case.work = Path(folder)
            (case.work / "node.out").write_text("first line\n[BOOT];ready;12")
            self.assertEqual(case.wait_line("node.out", "first", 0), "first line")
            self.assertIsNone(case.wait_line("node.out", "[BOOT];ready", 0), "the number may get more digits")
            (case.work / "node.out").write_text("first line\n[BOOT];ready;1234\n")
            self.assertEqual(case.wait_line("node.out", "[BOOT];ready", 0), "[BOOT];ready;1234")


class FrameworkCopies(unittest.TestCase):
    def test_a_copy_without_the_board_patch_is_named(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in check.PATCHED_COPIES:
                (Path(folder) / name).write_text("int a; /* MESHCOM-PATCH AE-02 */\n")
            self.assertEqual(check.unpatched_copies(Path(folder)), [])
            (Path(folder) / "WiFiUdp.cpp").write_text("int a; // as the package ships it\n")
            self.assertEqual(check.unpatched_copies(Path(folder)), ["WiFiUdp.cpp"])


def running_in(folder):
    return [p.name for p in Path("/proc").glob("[0-9]*") if os.path.realpath(p / "cwd") == folder]


class BuildScript(unittest.TestCase):
    def test_a_framework_file_that_is_no_longer_copied_is_not_built(self):
        """build.py as PlatformIO runs it for the node, with stand-ins for PlatformIO and the package."""
        text = (TOOLS.parent / "build.py").read_text()
        lists = next(node.value for node in ast.parse(text).body
                     if isinstance(node, ast.Assign) and node.targets[0].id == "FRAMEWORK_FILES")
        with tempfile.TemporaryDirectory() as folder:
            project, build, package = (Path(folder) / name for name in ("project", "build", "package"))
            copy = build / "arduino-esp32"
            for path in [project / "tools/arduino_esp32_patch.py", copy / "Gone.cpp", copy / "build/Gone.cpp.o",
                         *(package / part / name for part, names in ast.literal_eval(lists).items() for name in names)]:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("PATCHES = []\n")
            env = unittest.mock.MagicMock()
            env.__getitem__.return_value = "linux_node"
            env.PioPlatform().get_package_dir.return_value = package
            env.subst.side_effect = lambda words: words.replace("$PROJECT_DIR", str(project)).replace(
                "$BUILD_DIR", str(build))
            exec(compile(text, "build.py", "exec"), {"env": env, "Import": lambda _: None})
            self.assertTrue((copy / "WString.cpp").exists())
            self.assertFalse((copy / "Gone.cpp").exists())
            self.assertTrue((copy / "build/Gone.cpp.o").exists(), "the folder of the object files stays")


class Limit(unittest.TestCase):
    def until(self, good, or_else):
        deadline = time.monotonic() + 10
        while not good():
            self.assertLess(time.monotonic(), deadline, or_else)
            time.sleep(0.05)

    def test_a_program_over_its_limit_is_stopped_with_what_it_started_and_fails_the_check(self):
        def mine(*_):
            pass
        self.addCleanup(signal.signal, signal.SIGTERM, signal.signal(signal.SIGTERM, mine))
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as said:
            run, here = check.Run(Path(folder)), os.path.realpath(folder)
            self.assertTrue(run.command("ends", ["true"], limit=60))
            # The shell starts a second program and waits for it: both run in `folder`, both must go.
            self.assertFalse(run.command("hangs", ["sh", "-c", "sleep 60 & wait"], cwd=folder, limit=1))
            self.assertIn("no end after 1 s", said.getvalue())
            self.until(lambda: not running_in(here), f"still running in {here}")
            self.assertEqual(run.failed, 1)
            self.assertIs(signal.getsignal(signal.SIGTERM), mine, "after a program the handler is not what it was")

    def test_a_check_ended_by_a_signal_takes_its_running_program_and_what_that_started_along(self):
        # The check alone starts from the default: under nohup this test's own SIGHUP is ignored, and so its child's.
        check_alone = ("import signal, sys; from pathlib import Path; sys.path.insert(0, sys.argv[1]);"
                       "signal.signal(signal.SIGHUP, signal.SIG_DFL);"
                       "from check_rules import check; check.Run(Path(sys.argv[2]))"
                       ".command('hangs', ['sh', '-c', 'sleep 60 & wait'], cwd=sys.argv[2], limit=60)")
        for number in (signal.SIGTERM, signal.SIGHUP):
            with self.subTest(signal=number.name), tempfile.TemporaryDirectory() as folder:
                here = os.path.realpath(folder)
                ended = subprocess.Popen([sys.executable, "-c", check_alone, Path(__file__).parent, here],
                                         stdout=subprocess.DEVNULL)
                state = Path(f"/proc/{ended.pid}/stat")
                # Shell and sleep run and the check sleeps: it waits for its program, the signal meets it there.
                self.until(lambda: len(running_in(here)) == 2 and state.read_text().rsplit(")", 1)[1].split()[0] == "S",
                           "the check's program did not start")
                ended.send_signal(number)  # to the check alone; its program is in a session of its own
                self.assertEqual(ended.wait(timeout=10), 128 + number)
                self.until(lambda: not running_in(here), f"left running in {here}")

    def test_a_signal_the_check_was_started_to_ignore_stays_ignored(self):
        # As under nohup. The program itself hangs up on the check that waits for it.
        self.addCleanup(signal.signal, signal.SIGHUP, signal.signal(signal.SIGHUP, signal.SIG_IGN))
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()):
            self.assertTrue(check.Run(Path(folder)).command("hangs up", ["sh", "-c", "kill -HUP $PPID"], limit=60))
        self.assertEqual(signal.getsignal(signal.SIGHUP), signal.SIG_IGN, "the check put back another handler")


class Replay(unittest.TestCase):
    def test_a_replay_leaves_the_folder_where_an_air_still_runs(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()):
            work, firmware = Path(folder), Path(folder) / "firmware"
            (firmware / ".pio/build/linux_air").mkdir(parents=True)
            (firmware / ".pio/build/linux_air/meshcom-air").touch()
            (firmware / "variants").mkdir()
            (firmware / "variants/linux_node").symlink_to(TOOLS.parent)
            held = work / "replay2/run"
            held.mkdir(parents=True)
            (held / "run_mesh.made").touch()
            (held / "air.log").touch()  # of the run before; the runner would make the mark again, not this
            lock = os.open(held, os.O_RDONLY)  # as a running air holds it
            self.addCleanup(os.close, lock)
            fcntl.flock(lock, fcntl.LOCK_EX)
            self.assertFalse(check.replay(check.Run(work), 2, work, firmware))
            self.assertTrue((held / "air.log").exists())
            self.assertIn("an air still runs in", "".join(path.read_text() for path in work.glob("*.log")))


class NothingToRun(unittest.TestCase):
    def test_a_program_that_is_not_on_this_pc_fails_its_step_in_one_line(self):
        handlers = [signal.getsignal(number) for number in (signal.SIGTERM, signal.SIGHUP)]
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as said:
            run = check.Run(Path(folder))
            self.assertFalse(run.command("build", ["softnode-no-such-program", "run"]))
            self.assertEqual(said.getvalue(), "FAIL build\n       no program softnode-no-such-program on this PC\n")
            self.assertEqual((run.failed, os.listdir(folder)), (1, []))
        self.assertEqual([signal.getsignal(number) for number in (signal.SIGTERM, signal.SIGHUP)], handlers)

    def test_a_proof_file_without_the_lines_that_start_it_still_runs_its_tests(self):
        with tempfile.TemporaryDirectory() as folder:
            proofs = Path(folder) / "cut_off.py"
            proofs.write_text("import unittest\nclass A(unittest.TestCase):\n"
                              "    def test_a(self):\n        self.fail()\n")
            done = subprocess.run(check.proofs_command(proofs), cwd=folder, capture_output=True, text=True, timeout=60,
                                  check=False)
            self.assertEqual(done.returncode, 1, done.stderr)
            self.assertIn("FAILED (failures=1)", done.stderr)

    def test_git_started_by_the_check_does_not_ask_at_the_terminal(self):
        with unittest.mock.patch.dict(os.environ):
            os.environ.pop("GIT_TERMINAL_PROMPT", None)
            started_without = load("check")
            said = started_without.git(".", "-c", "alias.said=!echo $GIT_TERMINAL_PROMPT", "said")
        self.assertEqual(said, "0\n")


class Log(unittest.TestCase):
    def test_what_is_wrong_is_in_a_log_file_as_soon_as_the_step_is_over(self):
        with tempfile.TemporaryDirectory() as folder, open(Path(folder) / "log", "w") as log:
            with contextlib.redirect_stdout(log):
                check.Run(Path(folder)).step("a check", ["what is wrong"])
            self.assertIn("what is wrong", (Path(folder) / "log").read_text(), "read while the check still runs")


class Sections(unittest.TestCase):
    THEIRS = ["[platformio]\n[env]\n[esp32]\n[env:native_extradio]\n", "[env:E22-DevKitC]\n"]

    def test_environments_of_our_own_pass(self):
        ours = "[env:linux_node]\nx = 1\n[env:linux_air]\n[env:native_softnode]\n"
        self.assertEqual(check.section_faults(ours, self.THEIRS), [])

    def test_a_section_that_would_change_their_builds_is_named(self):
        for section in ("env", "platformio", "esp32", "env:native_extradio", "env:E22-DevKitC", "linux_base"):
            with self.subTest(section=section):
                self.assertTrue(check.section_faults(f"[env:linux_node]\n[{section}]\n", self.THEIRS))

    def test_a_section_counts_where_platformio_reads_one(self):
        # Seen with `pio project config`: an indented name below a section's name is a section, below an
        # option it is one more line of that option's value.
        self.assertEqual(check.section_faults("[env:linux_node]\n  [env]\nbuild_flags = -DX\n", self.THEIRS),
                         ["[env] is not an environment of ours", "[env] exists in MeshCom's files"])
        self.assertEqual(check.section_faults("[env:linux_node]\nbuild_flags = -DX\n  [env]\n", self.THEIRS), [])
        # [DEFAULT] gives its options to every section, MeshCom's too: Python's reader leaves it out of its list.
        self.assertEqual(check.section_faults("[DEFAULT]\nbuild_flags = -DX\n", self.THEIRS),
                         ["[DEFAULT] is not an environment of ours"])

    def test_an_environment_name_they_took_is_named(self):
        self.assertTrue(check.section_faults("[env:linux_node]\n", self.THEIRS + ["[env:linux_node]\n"]))


class TheirCheckout(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.repo = Path(self.folder.name)
        self.git("init", "--quiet")
        (self.repo / "platformio.ini").write_text("[platformio]\n")
        (self.repo / ".gitignore").write_text(".pio\n")
        self.git("add", ".")
        self.git("-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "theirs")

    def tearDown(self):
        self.folder.cleanup()

    def git(self, *args):
        subprocess.run(["git", "-C", str(self.repo), *args], check=True)

    def write(self, name, text="x\n"):
        (self.repo / name).parent.mkdir(parents=True, exist_ok=True)
        (self.repo / name).write_text(text)

    def test_our_paths_and_the_build_folder_are_no_change(self):
        self.write("variants/linux_node/PIN")
        self.write("test/test_softnode_core/test_main.cpp")
        self.write(".pio/build/x.o")
        self.assertEqual(check.changed_theirs(self.repo), [])

    def test_a_touched_file_of_theirs_is_named(self):
        self.write("platformio.ini", "[platformio]\nchanged = 1\n")
        self.assertEqual(check.changed_theirs(self.repo), [" M platformio.ini"])

    def test_a_new_file_outside_our_places_is_named(self):
        self.write("src/left_behind.cpp")
        self.assertEqual(check.changed_theirs(self.repo), ["?? src/left_behind.cpp"])

    def test_overlay_puts_our_files_there_and_takes_old_ones_away(self):
        with tempfile.TemporaryDirectory() as ours:
            ours = Path(ours)
            (ours / "variants/linux_node").mkdir(parents=True)
            (ours / "variants/linux_node/PIN").write_text("new\n")
            self.write("variants/linux_node/gone.txt")
            self.write("test/test_softnode_old/test_main.cpp")
            check.overlay(ours, self.repo, ["variants/linux_node/PIN"])
            self.assertEqual((self.repo / "variants/linux_node/PIN").read_text(), "new\n")
            self.assertFalse((self.repo / "variants/linux_node/gone.txt").exists())
            self.assertFalse((self.repo / "test/test_softnode_old").exists())
            self.assertTrue((self.repo / "platformio.ini").exists())

    def test_an_old_path_of_ours_that_cannot_be_taken_away_ends_the_check(self):
        self.write("elsewhere/old.cpp")
        (self.repo / "test").mkdir()
        (self.repo / "test/test_softnode_old").symlink_to(self.repo / "elsewhere")  # rmtree() takes no link
        with self.assertRaises(OSError):
            check.overlay(self.repo, self.repo, [])

    def test_a_name_with_a_letter_git_quotes_is_a_file_that_is_there(self):
        self.write("na\u00efve.cpp")
        self.assertEqual(check.missing_theirs(self.repo, check.files_in(self.repo, self.commit("theirs"))), [])

    def test_in_a_checkout_of_meshcom_its_files_are_ours_only_where_they_differ(self):
        # The published form: MeshCom's files and our two places in one checkout.
        with tempfile.TemporaryDirectory() as work:
            joined = Path(work) / "joined"
            subprocess.run(["git", "clone", "--quiet", str(self.repo), str(joined)], check=True)
            (joined / "variants/linux_node").mkdir(parents=True)
            (joined / "variants/linux_node/PIN").write_text("x\n")
            self.assertEqual(check.our_files(joined, self.repo), ["variants/linux_node/PIN"])
            (joined / "platformio.ini").write_text("[platformio]\n# a line of the user's\n")
            (joined / "new.txt").write_text("x\n")
            self.assertEqual(sorted(check.foreign_paths(check.our_files(joined, self.repo))),
                             ["new.txt", "platformio.ini"])
            # A file of theirs that is gone is no file of ours, so it is looked for by name.
            theirs = [".gitignore", "platformio.ini"]
            self.assertEqual(check.missing_theirs(joined, theirs), [])
            (joined / ".gitignore").unlink()
            self.assertEqual(check.missing_theirs(joined, theirs), [".gitignore: this file of MeshCom is missing"])
            (joined / "platformio.ini").unlink()  # with every file of theirs gone it is still a checkout of MeshCom
            self.assertEqual(len(check.missing_theirs(joined, theirs)), 2)
            alone = Path(work) / "ours alone"
            shutil.copytree(joined / "variants", alone / "variants")
            for words in (["init", "--quiet"], ["add", "."],
                          ["-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "ours"]):
                subprocess.run(["git", "-C", str(alone), *words], check=True)
            self.assertEqual(check.missing_theirs(alone, theirs), [])

    def test_a_file_of_theirs_that_became_executable_or_a_link_is_named(self):
        with tempfile.TemporaryDirectory() as work:
            joined = Path(work) / "joined"
            subprocess.run(["git", "clone", "--quiet", str(self.repo), str(joined)], check=True)
            self.assertEqual(check.our_files(joined, self.repo), [])
            (joined / "platformio.ini").chmod(0o755)
            self.assertEqual(check.foreign_paths(check.our_files(joined, self.repo)), ["platformio.ini"])
            (joined / "platformio.ini").chmod(0o644)
            (joined / "variants/linux_node").mkdir(parents=True)
            (joined / "platformio.ini").rename(joined / "variants/linux_node/same")
            (joined / "platformio.ini").symlink_to("variants/linux_node/same")
            self.assertEqual(check.foreign_paths(check.our_files(joined, self.repo)), ["platformio.ini"])

    def test_a_file_deleted_and_not_committed_yet_is_not_ours(self):
        self.write("variants/linux_node/kept")
        self.write("variants/linux_node/na\u00efve")
        self.write("variants/linux_node/deleted")
        self.commit("ours")
        (self.repo / "variants/linux_node/deleted").unlink()
        with tempfile.TemporaryDirectory() as firmware:
            ours = [name for name in check.our_files(self.repo, Path(firmware)) if name.startswith(check.OURS)]
            self.assertEqual(ours, ["variants/linux_node/kept", "variants/linux_node/na\u00efve"])
            check.overlay(self.repo, Path(firmware), ours)  # the step that failed on the missing file
            self.assertEqual(sorted(os.listdir(Path(firmware) / "variants/linux_node")), ["kept", "na\u00efve"])

    def commit(self, message):
        self.git("add", ".")
        self.git("-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", message)
        return subprocess.run(["git", "-C", str(self.repo), "rev-parse", "HEAD"], check=True, capture_output=True,
                              text=True).stdout.strip()

    def test_an_older_clone_gets_a_pin_it_does_not_hold_and_a_failure_is_one_line(self):
        with tempfile.TemporaryDirectory() as work:
            clone, nowhere = Path(work) / "firmware", Path(work) / "nowhere"
            self.write("first.txt")
            first = self.commit("first")
            # Control: a new folder is cloned, and a pin the clone holds already asks nobody.
            self.assertIsNone(check.their_tree(clone, self.repo, first))
            self.assertIsNone(check.their_tree(clone, nowhere, first))
            # The pin moves to a commit made after the clone; the source is a path from where the check runs.
            self.write("second.txt")
            second = self.commit("second")
            self.assertIsNone(check.their_tree(clone, os.path.relpath(self.repo), second))
            self.assertEqual([(clone / name).exists() for name in ("first.txt", "second.txt")], [True, True])
            # A pin nobody holds, a source that is not there, and the same for a new folder: one line that
            # ends with git's own reason.
            for folder, source, pin, verb in ((clone, self.repo.resolve(), "0" * 40, "fetch"),
                                              (clone, nowhere, "1" * 40, "fetch"),
                                              (Path(work) / "new", nowhere, first, "clone")):
                failure = check.their_tree(folder, source, pin)
                start = f"cannot get MeshCom at {pin} from {source} into {folder}: git {verb}: "
                self.assertTrue(failure.startswith(start) and len(failure) > len(start), failure)
                self.assertNotIn("\n", failure)

    def test_started_from_a_git_hook_the_check_leaves_the_users_repository_alone(self):
        def state():
            return [subprocess.run(["git", "-C", str(self.repo), *words], check=True, capture_output=True,
                                   text=True).stdout for words in (("rev-parse", "HEAD"), ("status", "--porcelain"))]

        # self.repo is MeshCom's; the user's repository is a clone of it with a commit of the user's own. In a
        # commit hook git names the user's repository in its own variables, and they win over `git -C`.
        self.write("theirs.txt")
        pin = self.commit("pin")
        with tempfile.TemporaryDirectory() as work:
            users, clone = Path(work) / "users", Path(work) / "firmware"
            subprocess.run(["git", "clone", "--quiet", str(self.repo), str(users)], check=True)
            theirs, self.repo = self.repo, users
            self.write("mine.txt")
            self.commit("the user's own")
            before = state()
            hook = {"GIT_DIR": str(users / ".git"), "GIT_INDEX_FILE": str(users / ".git/index")}
            with unittest.mock.patch.dict(os.environ, hook):
                started_in_the_hook = load("check")
                self.assertIsNone(started_in_the_hook.their_tree(clone, theirs, pin))
            self.assertEqual(state(), before)
            # Control: the check did its work, in its own clone.
            self.assertEqual(subprocess.run(["git", "-C", str(clone), "rev-parse", "HEAD"], check=True,
                                            capture_output=True, text=True).stdout.strip(), pin)
            self.repo = theirs

    def test_a_folder_inside_the_users_repository_gets_a_clone_of_its_own_or_is_refused(self):
        self.write("theirs.txt")
        pin = self.commit("pin")
        with tempfile.TemporaryDirectory() as work:
            users = Path(work) / "users"  # holds the pin too, as a fork of MeshCom does
            subprocess.run(["git", "clone", "--quiet", str(self.repo), str(users)], check=True)
            self.write("later.txt")
            self.commit("MeshCom goes on")
            where = ["git", "-C", str(users), "rev-parse", "--abbrev-ref", "HEAD"]
            before = subprocess.run(where, check=True, capture_output=True, text=True).stdout
            (users / "empty").mkdir()
            self.assertIsNone(check.their_tree(users / "empty", self.repo, pin))
            self.assertEqual(subprocess.run(where, check=True, capture_output=True, text=True).stdout, before)
            self.assertTrue((users / "empty/.git").exists())
            for name, holds in (("filled", "note.txt"), ("broken", ".git")):  # .git: an empty folder, no clone
                (users / name / holds).parent.mkdir(exist_ok=True)
                (users / name / holds).mkdir() if holds == ".git" else (users / name / holds).write_text("x\n")
                failure = check.their_tree(users / name, self.repo, pin)
                self.assertRegex(failure, rf"\Acannot get MeshCom at {pin} from .* into .*/{name}: git clone: .+\Z")
                self.assertEqual(os.listdir(users / name), [holds])
            self.assertEqual(subprocess.run(where, check=True, capture_output=True, text=True).stdout, before)
            self.assertNotEqual(before, "HEAD\n")  # control: the user's repository was on a branch

    def test_the_check_itself_ends_with_that_line_and_starts_nothing(self):
        with tempfile.TemporaryDirectory() as work:
            done = subprocess.run([sys.executable, TOOLS / "check", "quick", "--work", work, "--firmware",
                                   Path(work) / "nowhere"], capture_output=True, text=True, timeout=60, check=False)
            self.assertEqual((done.returncode, done.stdout), (1, ""))
            self.assertRegex(done.stderr, r"\Acheck: cannot get MeshCom at [0-9a-f]{40} from .*: git clone: .+\n\Z")
            self.assertEqual(os.listdir(work), ["softnode-check.lock"])

    def test_a_git_call_that_goes_on_after_the_check_keeps_the_folder_locked(self):
        with tempfile.TemporaryDirectory() as folder:
            work, stand_in, pids = Path(folder) / "work", Path(folder) / "git", Path(folder) / "pids"
            work.mkdir()
            check.claimed(work).close()
            lock = check.claimed(work)  # control: a check that ended leaves the folder free
            stand_in.write_text(f"#!/bin/sh\nsleep 60 >/dev/null 2>&1 &\necho $! >> {pids}\n")  # lives on
            stand_in.chmod(0o755)
            pids.write_text("")
            try:
                with unittest.mock.patch.dict(os.environ, {"PATH": f"{folder}:{os.environ['PATH']}"}):
                    self.assertIsNone(check.their_tree(work / "firmware", self.repo, "0" * 40))
                lock.close()
                with self.assertRaisesRegex(SystemExit, "another check runs"):
                    check.claimed(work)
            finally:
                for pid in pids.read_text().split():
                    os.kill(int(pid), signal.SIGKILL)

    def test_git_is_started_with_the_limit_that_ends_it_at_a_silent_server(self):
        with tempfile.TemporaryDirectory() as folder:
            stand_in, got = Path(folder) / "git", Path(folder) / "got"
            stand_in.write_text(f'#!/bin/sh\necho "$GIT_HTTP_LOW_SPEED_LIMIT $GIT_HTTP_LOW_SPEED_TIME" > {got}\n')
            stand_in.chmod(0o755)
            with unittest.mock.patch.dict(os.environ, {"PATH": f"{folder}:{os.environ['PATH']}"}):
                self.assertIsNone(check.their_tree(Path(folder) / "firmware", self.repo, "0" * 40))
            self.assertEqual(got.read_text(), "1 120\n")

    def test_a_folder_that_is_not_the_checks_own_or_has_a_check_running_is_refused_unchanged(self):
        def started(work):
            done = subprocess.run([sys.executable, TOOLS / "check", "quick", "--work", work, "--firmware",
                                   Path(work) / "nowhere"], capture_output=True, text=True, timeout=60, check=False)
            self.assertEqual((done.returncode, done.stdout), (1, ""))
            return done.stderr

        with tempfile.TemporaryDirectory() as work:
            work = Path(work).resolve()
            (work / "unit").mkdir()  # the name of a folder the check makes new on every run
            (work / "unit/mine.txt").write_text("x\n")
            self.assertEqual(started(work), f"check: {work} is not a work folder of this check (it holds files, "
                             "but no softnode-check.lock): give --work an empty folder or a new name\n")
            self.assertEqual(sorted(str(path.relative_to(work)) for path in work.rglob("*")),
                             ["unit", "unit/mine.txt"])
        with tempfile.TemporaryDirectory() as work:
            work = Path(work).resolve()
            with open(work / "softnode-check.lock", "w") as held:  # as a running check holds it
                fcntl.flock(held, fcntl.LOCK_EX)
                self.assertEqual(started(work), f"check: another check runs in {work}: wait for it, or give --work "
                                 "another folder\n")
            self.assertEqual(os.listdir(work), ["softnode-check.lock"])
            # Control: free again, the same folder is taken, and one that an earlier check left as well.
            (work / "unit").mkdir()
            self.assertRegex(started(work), r"\Acheck: cannot get MeshCom at ")


class UsersGitSettings(unittest.TestCase):
    def test_a_user_who_signs_every_commit_does_not_stop_the_proofs_small_repositories(self):
        with tempfile.TemporaryDirectory() as home:
            (Path(home) / ".gitconfig").write_text("[commit]\n\tgpgsign = true\n[gpg]\n\tprogram = /bin/false\n")
            env = {name: value for name, value in os.environ.items() if name not in ("GIT_CONFIG_GLOBAL",
                                                                                       "XDG_CONFIG_HOME")}
            done = subprocess.run([sys.executable, __file__, "TheirCheckout.test_a_touched_file_of_theirs_is_named"],
                                  env={**env, "HOME": home}, capture_output=True, text=True, timeout=60, check=False)
            self.assertEqual(done.returncode, 0, done.stderr)


class ClockAndRandom(unittest.TestCase):
    def test_only_the_core_may_name_the_pcs_clock(self):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            for part in ("core", "net", "store", "radio"):
                (folder / part).mkdir()
            (folder / "core/sched.cpp").write_text("auto t = std::chrono::steady_clock::now();\n")
            (folder / "net/ok.cpp").write_text("uint64_t t = port_now_us();\n")
            self.assertEqual(check.clock_faults(folder), [])
            (folder / "store/bad.cpp").write_text("int a;\nint fd = open(\"/dev/urandom\", 0);\n")
            self.assertEqual(check.clock_faults(folder), ['store/bad.cpp:2: int fd = open("/dev/urandom", 0);'])
            (folder / "radio/bad.cpp").write_text("timespec_get(&now, TIME_UTC);\nlong a = random();\n"
                                                  "long b = random(10);\nlong c = my_random();\n"
                                                  "long d = random ();\nlong e = clock();\nlong f = a_clock();\n")
            self.assertEqual(check.clock_faults(folder)[1:], [
                "radio/bad.cpp:1: timespec_get(&now, TIME_UTC);", "radio/bad.cpp:2: long a = random();",
                "radio/bad.cpp:5: long d = random ();", "radio/bad.cpp:6: long e = clock();"])


class Options(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        for part in ("net", "store", "radio"):
            (self.folder / part).mkdir()
        self.write("core/src/main.cpp", 'port_conf_known("dir seed serial# "\n                "net_off");\n')
        self.write("core/src/instance.cpp", 'long seed = port_conf_int("seed", 1), off = port_conf_int( "net_off", 0);\n')
        self.write("core/src/serial.cpp", 'open(port_conf(("serial" + std::to_string(_nr)).c_str(), ""));\n')
        self.write("README.md", "|---|\n| `--dir=<folder>` |\n| `--seed=<n>` |\n| `--serial<n>=<path>` |\n"
                                "| `--net_off=<0 or 1>` |\n")

    def tearDown(self):
        shutil.rmtree(self.folder)

    def write(self, name, text):
        path = self.folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def test_a_list_that_names_what_is_read_passes(self):
        self.assertEqual(check.option_faults(self.folder), [])

    def test_an_option_a_part_reads_and_the_list_does_not_name_is_named(self):
        for call in ('port_conf("new_key", "")', 'port_conf ( "new_key", "")'):
            self.write("store/new.cpp", f"int a;\nconst char *v = {call};\n")
            self.assertEqual(check.option_faults(self.folder),
                             ["store/new.cpp: reads new_key, which the list in core/src/main.cpp does not name"], call)

    def test_an_option_read_through_a_variable_is_named_with_its_line(self):
        # The line is the one the rule lets pass in net/src/net_node.cpp: it passes there and nowhere else.
        self.write("store/new.cpp", 'int a;\nlong v = port_conf_int(name, port) + port_conf_int("seed", 0);\n')
        self.assertEqual(check.option_faults(self.folder), [
            'store/new.cpp:2: an option is read by no name in quotes: '
            'long v = port_conf_int(name, port) + port_conf_int("seed", 0);'])

    def test_a_listed_name_nobody_reads_is_named(self):
        self.write("core/src/serial.cpp", "// no serial line\n")
        self.write("core/src/instance.cpp", 'long seed = port_conf_int("seed", 1);\n')
        self.assertEqual(check.option_faults(self.folder), [
            "core/src/main.cpp: the list names net_off, which no part reads",
            "core/src/main.cpp: the list names serial#, which no part reads"])

    def test_a_listed_name_without_a_line_in_the_readme_is_named(self):
        self.write("README.md", "|---|\n| `--dir=<folder>` |\n| `--seeds=<n>` |\n| `--serial1=<path>` |\n"
                                "A node kept offline (`--net_off=1`) has no page.\n")
        self.assertEqual(check.option_faults(self.folder), [
            "README.md: no line for --net_off", "README.md: no line for --seed", "README.md: no line for --serial#"])


class Size(unittest.TestCase):
    def tree(self, folder, files):
        for name, lines in files.items():
            (folder / name).parent.mkdir(parents=True, exist_ok=True)
            (folder / name).write_text("x\n" * lines)
        return size.count(folder)

    def test_lines_are_counted_per_row_without_checks_and_meshes(self):
        with tempfile.TemporaryDirectory() as folder:
            lines, homeless = self.tree(Path(folder), {
                "core/src/a.cpp": 10, "core/include/a.h": 5, "configuration.h": 2, "core/STUBS.md": 99,
                "checks/core/t.py": 99, "meshes/m.py": 99, "air/src/air.cpp": 7,
                "platformio.ini": 3, "build.py": 4, "tools/check": 6, "tools/size.py": 1})
            self.assertEqual((lines["core"], lines["air and cable"], lines["build"], lines["check tools"]),
                             (17, 7, 7, 7))
            self.assertEqual((homeless, size.faults(lines, homeless)), ([], []))

    def test_a_row_over_its_ceiling_is_named(self):
        with tempfile.TemporaryDirectory() as folder:
            lines, homeless = self.tree(Path(folder), {"radio/src/r.cpp": size.ROWS["radio"][0] + 1})
            self.assertEqual(len(size.faults(lines, homeless)), 1)

    def test_the_node_layer_has_a_ceiling_of_its_own(self):
        with tempfile.TemporaryDirectory() as folder:
            rows = {"core/a.cpp": 1855, "net/a.cpp": 825, "store/a.cpp": 550, "radio/a.cpp": 205}
            lines, homeless = self.tree(Path(folder), rows)
            self.assertEqual(size.faults(lines, homeless), [])
            lines, homeless = self.tree(Path(folder), {"build.py": 189})
            self.assertEqual(size.faults(lines, homeless), ["node layer: 3624 lines, ceiling 3623"])

    def test_a_counted_file_in_no_row_is_named(self):
        with tempfile.TemporaryDirectory() as folder:
            lines, homeless = self.tree(Path(folder), {"gateway/new.cpp": 3})
            self.assertEqual(size.faults(lines, homeless), ["gateway/new.cpp: belongs to no row of size.py"])


if __name__ == "__main__":
    unittest.main()
