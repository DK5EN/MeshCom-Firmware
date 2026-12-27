"""Proofs of tools/fetch_pin.py, on a small git repository made in the test's folder: no network."""
import os
import subprocess
import sys
import unittest
import unittest.mock
from pathlib import Path

import softnode

FETCH = Path(__file__).resolve().parents[1] / "tools/fetch_pin.py"


class Fetch(softnode.Case):
    def setUp(self):
        """self.source = a repository with two commits of a.txt ("one", then "two"): self.first, self.tip."""
        super().setUp()
        self.source = self.work / "source"
        self.source.mkdir()
        git = ["git", "-C", self.source, "-c", "user.name=check", "-c", "user.email=check@example.invalid"]
        subprocess.run([*git, "init", "-q"], check=True)
        for text in ("one", "two"):
            (self.source / "a.txt").write_text(text, encoding="utf-8")
            subprocess.run([*git, "add", "a.txt"], check=True)
            subprocess.run([*git, "commit", "-q", "-m", text], check=True)
        ids = subprocess.run([*git, "rev-parse", "HEAD~1", "HEAD"], check=True, capture_output=True, text=True)
        self.first, self.tip = ids.stdout.split()

    def fetch(self, address, commit, folder="got"):
        """One call of the helper. Returns (exit code, what it printed)."""
        done = subprocess.run([sys.executable, FETCH, address, commit, self.work / folder],
                              capture_output=True, text=True, timeout=60, check=False)
        return done.returncode, done.stdout + done.stderr

    def test_the_files_of_the_commit_arrive_and_the_second_call_needs_no_source(self):
        self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
        self.assertEqual((self.work / "got/a.txt").read_text(encoding="utf-8"), "two")
        self.source.rename(self.work / "gone")
        self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
        # Control: without what the first call left, the same call needs the source and says so.
        code, said = self.fetch(self.source, self.tip, folder="other")
        self.assertEqual(code, 1, said)

    def test_a_folder_that_holds_another_commit_gets_the_asked_one(self):
        for commit, text in ((self.first, "one"), (self.tip, "two"), (self.first, "one")):
            self.assertEqual(self.fetch(self.source, commit), (0, ""))
            self.assertEqual((self.work / "got/a.txt").read_text(encoding="utf-8"), text)

    def test_a_folder_with_a_changed_missing_or_added_file_is_made_new(self):
        got = self.work / "got"

        def ignored():  # a file that a rule of the folder's own repository hides from a plain `git status`
            (got / ".git/info").mkdir(exist_ok=True)
            (got / ".git/info/exclude").write_text("b.txt\n", encoding="utf-8")
            (got / "b.txt").write_text("mine", encoding="utf-8")

        def unreadable():  # git cannot say what changed
            (got / "a.txt").write_text("mine", encoding="utf-8")
            (got / ".git/index").write_bytes(b"no index")

        spoiled = {"changed": lambda: (got / "a.txt").write_text("mine", encoding="utf-8"),
                   "missing": lambda: (got / "a.txt").unlink(),
                   "added": lambda: (got / "b.txt").write_text("mine", encoding="utf-8"),
                   "added and ignored": ignored, "changed, no index": unreadable}
        for how, spoil in spoiled.items():
            with self.subTest(how):
                self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
                spoil()
                self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
                self.assertEqual({path.name: path.read_text(encoding="utf-8") for path in got.iterdir()
                                  if path.is_file()}, {"a.txt": "two"})

    def test_an_added_file_is_seen_when_the_users_git_settings_hide_untracked_files(self):
        settings = self.work / "gitconfig"
        settings.write_text("[status]\n\tshowUntrackedFiles = no\n", encoding="utf-8")
        with unittest.mock.patch.dict(os.environ, {"GIT_CONFIG_GLOBAL": str(settings)}):
            self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
            (self.work / "got/b.txt").write_text("mine", encoding="utf-8")
            self.assertEqual(self.fetch(self.source, self.tip), (0, ""))
        self.assertEqual([path.name for path in (self.work / "got").iterdir() if path.is_file()], ["a.txt"])

    def test_a_call_from_a_git_hook_leaves_the_hooks_repository_alone(self):
        # In a hook git names the repository it works on in these two variables.
        state = [["git", "-C", self.source, *words] for words in (["rev-parse", "HEAD"], ["status", "--porcelain"])]
        before = [subprocess.check_output(words, text=True) for words in state]
        hook = {"GIT_DIR": str(self.source / ".git"), "GIT_INDEX_FILE": str(self.source / ".git/index")}
        with unittest.mock.patch.dict(os.environ, hook):
            self.assertEqual(self.fetch(self.source, self.first), (0, ""))
        self.assertEqual((self.work / "got/a.txt").read_text(encoding="utf-8"), "one")
        self.assertEqual([subprocess.check_output(words, text=True) for words in state], before)

    def test_a_failure_is_one_line_with_address_and_reason_and_leaves_nothing_that_looks_done(self):
        wrong = (  # address, commit, words of the reason
            (self.source, "0" * 40, f"from {self.source}: fatal: "),
            (self.work / "none", self.tip, f"from {self.work / 'none'}: fatal: "),
            (self.source, "master", "'master' is not a full commit id"),
        )
        for number, (address, commit, words) in enumerate(wrong):
            with self.subTest(words):
                folder = f"got{number}"
                code, said = self.fetch(address, commit, folder)
                self.assertEqual(code, 1, said)
                self.assertTrue(said.startswith("setup failed: ") and said.count("\n") == 1, said)
                self.assertIn(words, said)
                self.assertFalse((self.work / folder / "a.txt").exists(), "a file after a failed call")
                self.assertEqual(self.fetch(self.source, self.tip, folder), (0, ""), "the good call after it")
                self.assertEqual((self.work / folder / "a.txt").read_text(encoding="utf-8"), "two")


if __name__ == "__main__":
    unittest.main()
