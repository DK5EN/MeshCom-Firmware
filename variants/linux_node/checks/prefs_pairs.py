"""A line scan of the sources the node is built from: every begin() of a Preferences object has its
end() in the same function.

On the board a put is saved at once; in the Linux node it reaches the disk at end() (store/README.md).
So a begin() that is left open would keep new settings in memory only. In the files the node is built
from MeshCom's code closes each one at the pin; this proof says so again after every move of the pin
and for our own files.

A plain line scan, no parser: a function ends at a line that is just "}" in column 0, which is how
these sources are written. The object names are those of the "Preferences <name>" lines of the scanned
files (an object of one file is used in others), never the text inside begin(). Two findings:
  MISS    no end() of that object after the begin(), up to its next begin() or the function's end
  RETURN  a return between the begin() and the next end() of that object
Not a finding: the return of a failed begin(), written as the firmware writes it, "if (!x.begin(...))"
followed by one statement or by one block in braces.
What a line scan does not see: an end() inside a /* */ comment counts as an end(), and a return is not
found when an end() of that object stands on the same line.
"""
import re
import unittest
from pathlib import Path

import softnode

DECL = re.compile(r"\bPreferences\s+([A-Za-z_]\w*)\s*[;({]")
COMMENT = re.compile(r"//.*$")


def built_sources(node):
    """The .cpp files the node was built from, MeshCom's and ours: one per object file of the build
    (<firmware>/.pio/build/<environment>/src/x.o comes from <firmware>/src/x.cpp)."""
    build = Path(node).parent
    firmware = build.parents[2]
    sources = (firmware / part.relative_to(build).with_suffix(".cpp")
               for folder in ("src", "variants") for part in sorted((build / folder).rglob("*.o")))
    return [source for source in sources if source.exists()]


def guard_end(lines, number):
    """Last line (from 1) of what follows the "if (...)" on line `number`: one statement or one block."""
    if ";" in lines[number - 1] and "{" not in lines[number - 1]:
        return number  # the statement stands on the line of the if
    opener = number - 1 if "{" in lines[number - 1] else number  # index of the line with "{", if any
    if opener < len(lines) and "{" in lines[opener]:
        depth = 0
        for index in range(opener, len(lines)):
            depth += lines[index].count("{") - lines[index].count("}")
            if depth <= 0:
                return index + 1
        return len(lines)
    return number + 1  # one statement on the next line


def scan(lines, names):
    """One file: its findings as (kind, line number, object) and the number of begin() calls seen."""
    found = []
    calls = 0
    open_at = {}  # object -> line of its begin() that has seen no end() yet
    guard_until = {}  # object -> last line of the statement or block after "if (!x.begin("
    begins = {name: re.compile(rf"\b{name}\s*\.\s*begin\s*\(") for name in names}
    guards = {name: re.compile(rf"if\s*\(\s*!\s*{name}\s*\.\s*begin\s*\([^()]*\)\s*\)") for name in names}
    ends = {name: re.compile(rf"\b{name}\s*\.\s*end\s*\(") for name in names}

    def close_function():
        found.extend(("MISS", line, name) for name, line in sorted(open_at.items()))
        open_at.clear()

    for number, line in enumerate(lines, 1):
        for name in names:
            if begins[name].search(line):
                calls += 1
                if name in open_at:
                    found.append(("MISS", open_at[name], name))
                open_at[name] = number
                if guards[name].search(line):
                    guard_until[name] = guard_end(lines, number)
            if ends[name].search(line):
                open_at.pop(name, None)
        if open_at and re.search(r"\breturn\b", line):
            found.extend(("RETURN", number, name) for name in sorted(open_at)
                         if number > guard_until.get(name, 0))
        if line.rstrip() == "}":
            close_function()
    close_function()
    return found, calls


def scan_files(files):
    """All findings of `files` as (kind, file, line number, object) and the begin() calls seen."""
    texts = {file: [COMMENT.sub("", line) for line in file.read_text(errors="replace").splitlines()]
             for file in files}
    names = sorted({found.group(1) for lines in texts.values() for line in lines for found in DECL.finditer(line)})
    findings = []
    calls = 0
    for file, lines in texts.items():
        found, seen = scan(lines, names)
        calls += seen
        findings += [(kind, file, number, name) for kind, number, name in found]
    return findings, calls


class Pairs(softnode.Case):
    def assert_closed(self, files):
        findings, calls = scan_files(files)
        self.assertEqual(findings, [])
        self.assertGreater(calls, 0, "no begin() call seen: these are not the firmware's sources")
        return calls

    def test_every_begin_has_its_end(self):
        files = built_sources(softnode.NODE)
        print(f"prefs_pairs: {len(files)} files, {self.assert_closed(files)} begin() calls seen")

    def test_the_scan_finds_what_it_names(self):
        # Controls on a few written lines: each rule of the scan once, with the case beside it that
        # must stay quiet.
        head = ["Preferences a;", "static Preferences b;"]
        cases = {
            "closed": (["void f() {", "    a.begin(\"x\", false);", "    a.end();", "}"], []),
            "left open at the function's end": (
                ["void f() {", "    a.begin(\"x\", false);", "}", "void g() {", "    a.end();", "}"],
                [("MISS", 4, "a")]),
            "opened again while open": (
                ["void f() {", "    a.begin(\"x\", false);", "    a.begin(\"y\", false);", "    a.end();", "}"],
                [("MISS", 4, "a")]),
            "the end() of another object": (
                ["void f() {", "    a.begin(\"x\", false);", "    b.end();", "}"], [("MISS", 4, "a")]),
            "an end() in a comment": (
                ["void f() {", "    a.begin(\"x\", false);", "    // a.end();", "}"], [("MISS", 4, "a")]),
            "a return before the end()": (
                ["void f() {", "    b.begin(\"x\", false);", "    if (bad) return;", "    b.end();", "}"],
                [("RETURN", 5, "b")]),
            "the return of a failed begin(), one statement": (
                ["void f() {", "    if (!b.begin(\"x\", false))", "        return;", "    b.end();", "}"], []),
            "the return of a failed begin(), a block": (
                ["void f() {", "    if (!b.begin(\"x\", false)) {", "        log();", "        return;", "    }",
                 "    b.end();", "}"], []),
            "a condition that asks more than begin()": (
                ["void f() {", "    if (!b.begin(\"x\", false) || bad) return;", "    b.end();", "}"],
                [("RETURN", 4, "b")]),
            "a return after that block": (
                ["void f() {", "    if (!b.begin(\"x\", false)) {", "        return;", "    }", "    return;",
                 "    b.end();", "}"], [("RETURN", 7, "b")]),
        }
        for title, (body, findings) in cases.items():
            with self.subTest(title):
                file = self.work / "case.cpp"
                file.write_text("\n".join(head + body) + "\n")
                self.assertEqual(scan_files([file])[0], [(kind, file, line, name) for kind, line, name in findings])

    def test_sources_without_a_call_are_not_green(self):
        # Control: a wrong folder (nothing to scan) must not pass as "no finding".
        with self.assertRaises(AssertionError):
            self.assert_closed([])


if __name__ == "__main__":
    unittest.main()
