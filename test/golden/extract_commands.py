#!/usr/bin/env python3
"""Extract the console commands in the order commandAction() searches them.

A line is matched against the on/off table (`COMMAND_TOGGLES`) first, then against the rows of the command table:
the lists named in `CMD_FAMILIES` (src/command_functions.cpp) in that order, each list top to bottom. The first
match wins (src/command_match.h), so this order is behaviour. The names come from `command_source.py`'s patterns;
this module adds the search order and the `#if` guard of every row.

Outputs, written to stdout or a directory:

    ladder-order.txt    one `<index> <file>:<line> <name>` row per table row, in search order
    inner-checks.txt    the commandMatches() calls inside the handlers
    shadowed.txt        every (earlier, later) pair where earlier is a text prefix of later

    python3 test/golden/extract_commands.py --list
    python3 test/golden/extract_commands.py --shadowed
    python3 test/golden/extract_commands.py --out test/golden/corpus/commands/
    python3 test/golden/extract_commands.py --self-test

The file names are kept from the if/else chain this table replaced (CMD-TABLE-01).

**Preprocessor guards are recorded, not evaluated.** A name that appears twice under *different* `#if`
conditions lands in `guarded-duplicates.txt` for a human to confirm; `duplicates.txt` holds only same-guard
repeats.

No third-party dependencies: stdlib + type hints only.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Dict, Iterable, List, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]

sys.path.insert(0, str(Path(__file__).resolve().parent))
import command_source  # noqa: E402  (see sys.path above)

DISPATCHER = "src/command_functions.cpp"

# commandMatches(ctx.msg+2, "name"): a handler asking again which of the names it serves was typed.
_CALL_RE = re.compile(
    r'command(?:Check|Matches|MatchesBare)\(\s*ctx\.msg\s*\+\s*\d+\s*,\s*(?:\(\s*char\s*\*\s*\)\s*)?"((?:[^"\\]|\\.)*)"'
)
_LIST_RE = re.compile(r"\bCmdRow\s+(CMD_ROWS_\w+)\s*\[\]\s*=\s*\{(.*?)^\};", re.S | re.M)
_ROW_FN_RE = re.compile(r'"\s*,\s*(cmd\w+)\s*\}')
_FAMILIES_RE = re.compile(r"\bCMD_FAMILIES\s*\[\]\s*=\s*\{(.*?)\};", re.S)

# Handlers that only answer "not supported on this board" (or refuse): the row stands in for a command another
# build has, it is not the command itself.
STUBS = frozenset({"cmdAprswxNotSupported", "cmdSetownNoEthernet", "cmdUvNotInBuild", "cmdWindNotInBuild"})

# What the order above rests on: rows are searched only when no switch matched, a matched switch never says
# "not mine", and the first matching row wins.
_DISPATCH_RES = (
    re.compile(r"if\(!cmdRunToggle\(ctx, end\)\)\s*\{[^{}]*cmdFind\(msg_text \+ 2\)"),
    re.compile(r"if\(!tgact\.matched\)\s*return false;"),
    re.compile(r"if\(commandMatches\(text, row->name\)\)\s*return row;"),
)


def dispatcher_ok(text: str) -> bool:
    """True while commandAction() searches the way dispatch() models it."""
    code = blank_comments(text)
    return (all(r.search(code) for r in _DISPATCH_RES)
            and _toggle_refusals(code) == 1 and code.count("cmdFind(msg_text") == 1)


def _toggle_refusals(code: str) -> int:
    m = re.search(r"static bool cmdRunToggle\b.*?^\}", code, re.S | re.M)
    return m.group(0).count("return false;") if m else 0


@dataclass(frozen=True)
class Command:
    index: int
    line: int
    name: str          # as written; no leading "--", msg_text+2 skipped it
    guard: str = ""    # the enclosing #if conditions, innermost last, " && "-joined
    kind: str = "table"    # "table" (a command table row), "toggle" (COMMAND_TOGGLES) or "inner"
    file: str = ""         # repository relative
    fn: str = ""           # the handler of a table row
    levels: Tuple[str, ...] = ()   # the guard conditions one by one, outermost first

    @property
    def token(self) -> str:
        """The command word without the argument separator."""
        return self.name.rstrip()

    @property
    def takes_arg(self) -> bool:
        """A trailing space in the literal means the branch expects a value."""
        return self.name.endswith(" ")


_CPP_IF_RE = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b\s*(.*)$")


def _guard_levels(lines: List[str]) -> List[Tuple[str, ...]]:
    """Per line (1-based, index 0 unused): the enclosing #if conditions.

    Deliberately shallow -- it records the condition *text*, it does not
    evaluate it. That is enough for the one thing it is needed for: telling
    apart two sites that can both compile into the same image from two that
    sit in different arms of the same `#if`, which is why the ESP32 and nRF52
    copies of `udplog on` are not a duplicate.
    """
    out: List[Tuple[str, ...]] = [()]
    stack: List[str] = []
    for text in lines:
        m = _CPP_IF_RE.match(text)
        if m:
            kind, cond = m.group(1), m.group(2).strip()
            if kind in ("if", "ifdef", "ifndef"):
                prefix = {"ifdef": "defined ", "ifndef": "!defined "}.get(kind, "")
                stack.append(prefix + cond)
            elif kind == "elif":
                if stack:
                    stack[-1] = "elif " + cond
            elif kind == "else":
                if stack:
                    stack[-1] = "!(" + stack[-1] + ")"
            elif kind == "endif":
                if stack:
                    stack.pop()
        out.append(tuple(stack))
    return out


def _join(levels: Tuple[str, ...]) -> str:
    # Each level is parenthesised before joining. Without that, a nested `#if` whose own condition has a
    # top-level `||` loses its grouping: `#if INSTRUMENT_ENABLED` around `#if ESP32 || NRF52` joined flat
    # says the command is present on any nRF52 build (command_name_scan.py, `srvip `, 2026-09-11).
    return " && ".join(f"({c})" for c in levels)


def _guard_stack(lines: List[str]) -> List[str]:
    """Per line (1-based): the enclosing #if conditions as one expression."""
    return [_join(levels) for levels in _guard_levels(lines)]


def blank_comments(text: str) -> str:
    """Replace C comments with spaces, keeping every line and column.

    Without this the scan counts commented-out branches as live commands. The
    very first entry it used to report, `"compress "` at :288, sits inside a
    `/* TEST ... */` block: the node answers `...wrong command --compress`,
    which is how it was found -- by driving the generated script at real
    hardware, not by reading. The audit's D2-01/04 names ~55 lines of
    commented-out branches, so it was never going to be the only one.

    String literals are respected, or a command containing `//` would truncate
    the rest of the file.
    """
    out = list(text)
    i, n = 0, len(text)
    state = "code"
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "code":
            if c == '"':
                state = "string"
            elif c == "'":
                state = "char"
            elif c == "/" and nxt == "*":
                state = "block"
                out[i] = out[i + 1] = " "
                i += 2
                continue
            elif c == "/" and nxt == "/":
                while i < n and text[i] != "\n":
                    out[i] = " "
                    i += 1
                continue
        elif state == "string":
            if c == "\\":
                i += 2
                continue
            if c == '"':
                state = "code"
        elif state == "char":
            if c == "\\":
                i += 2
                continue
            if c == "'":
                state = "code"
        elif state == "block":
            if c == "*" and nxt == "/":
                out[i] = out[i + 1] = " "
                i += 2
                state = "code"
                continue
            if c != "\n":
                out[i] = " "
        i += 1
    return "".join(out)


def exclusive(a: Tuple[str, ...], b: Tuple[str, ...]) -> bool:
    """True when two guard stacks cannot both be compiled in: one holds the plain negation of a level of the other."""
    def norm(c: str) -> str:
        return re.sub(r"\s+", "", re.sub(r"\bdefined\s+(\w+)", r"defined(\1)", c))

    na, nb = {norm(c) for c in a}, {norm(c) for c in b}
    return any(x == "!" + y or x == f"!({y})" for p, q in ((na, nb), (nb, na)) for x in p for y in q)


def sites(text: str, file: str = "") -> List[Command]:
    """Every switch row and command table row in `text`, in source order."""
    lines = blank_comments(text).split("\n")
    levels = _guard_levels(lines)
    out: List[Command] = []
    for lineno, line in enumerate(lines, 1):
        if m := command_source._TOGGLE.match(line):
            kind, fn = "toggle", ""
        elif m := command_source._ROW.match(line):
            kind, fn = "table", _ROW_FN_RE.search(line).group(1)
        else:
            continue
        lv = levels[lineno]
        out.append(Command(len(out), lineno, m.group(1), _join(lv), kind, file, fn, lv))
    return out


def dispatch(dispatcher: str, files: Dict[str, str]) -> Tuple[List[Command], List[str]]:
    """(the commands in search order, what makes a row invisible to commandAction() or to this reader)."""
    problems: List[str] = []
    m = _FAMILIES_RE.search(blank_comments(dispatcher))
    families = re.findall(r"CMD_ROWS_\w+", m.group(1)) if m else []
    if not families:
        problems.append("CMD_FAMILIES not found in the dispatcher")
    toggles: List[Command] = []
    lists: Dict[str, List[Command]] = {}
    listed_lines: set[Tuple[str, int]] = set()
    for rel, text in files.items():
        found = sites(text, rel)
        toggles += [c for c in found if c.kind == "toggle"]
        code = blank_comments(text)
        for block in _LIST_RE.finditer(code):
            first = code.count("\n", 0, block.start(2)) + 1
            last = code.count("\n", 0, block.end(2)) + 1
            body = block.group(2).split("\n")
            end = next((first + i for i, ln in enumerate(body) if "nullptr" in ln), last)
            rows = [c for c in found if c.kind == "table" and first <= c.line <= last]
            listed_lines |= {(rel, c.line) for c in rows}
            for i, ln in enumerate(body):
                entries = ln.count("{")
                if entries and "nullptr" not in ln and (entries > 1 or not any(c.line == first + i for c in rows)):
                    problems.append(f"{rel}:{first + i}: unreadable row in {block.group(1)}: {ln.strip()}")
            problems += [f'{rel}:{c.line}: "{c.name}" stands after the end row of {block.group(1)}, '
                         "cmdFind() never gets there" for c in rows if c.line > end]
            if block.group(1) in lists:
                problems.append(f"{rel}: {block.group(1)} is defined twice")
            lists[block.group(1)] = [c for c in rows if c.line <= end]
        problems += [f'{rel}:{c.line}: row "{c.name}" is in no CMD_ROWS_* list'
                     for c in found if c.kind == "table" and (rel, c.line) not in listed_lines]
    problems += [f"{name} is not in CMD_FAMILIES: its rows are never searched" for name in lists if name not in families]
    problems += [f"{name} is in CMD_FAMILIES but not defined" for name in families if name not in lists]
    ordered = toggles + [c for name in families for c in lists.get(name, [])]
    return [replace(c, index=i) for i, c in enumerate(ordered)], problems


def texts(root: Path = REPO_ROOT) -> Tuple[str, Dict[str, str]]:
    """The dispatcher and every command file (command_source.source_files()) of the tree at `root`."""
    rels = [str(f.relative_to(command_source.ROOT)) for f in command_source.source_files()]
    files = {rel: (root / rel).read_text(errors="replace") for rel in rels}
    return files[DISPATCHER], files


def extract(root: Path = REPO_ROOT, *, inner: bool = False) -> List[Command]:
    """The command table rows in search order (the switches are toggle_table_lint.py's).

    With `inner=True` the commandMatches() calls inside the handlers instead.
    """
    dispatcher, files = texts(root)
    if inner:
        out: List[Command] = []
        for rel, text in files.items():
            lines = blank_comments(text).split("\n")
            levels = _guard_levels(lines)
            for lineno, line in enumerate(lines, 1):
                for m in _CALL_RE.finditer(line):
                    lv = levels[lineno]
                    out.append(Command(len(out), lineno, m.group(1), _join(lv), "inner", rel, "", lv))
        return out
    rows = [c for c in dispatch(dispatcher, files)[0] if c.kind == "table"]
    return [replace(c, index=i) for i, c in enumerate(rows)]


def shadowed_pairs(commands: Iterable[Command]) -> List[Tuple[Command, Command]]:
    """(earlier, later) where the earlier test swallows the later name.

    Compared on the **raw literal**, trailing space included, because that is
    what `commandCheck()` compares: it truncates the input to
    `strlen(command)` and then does a full case-insensitive compare of that
    many bytes. So `"softser app"` (11 bytes, no trailing space) does swallow
    `"softser app0"` -- the first 11 bytes are equal -- while
    `"softser fixpegel "` does **not** swallow `"softser fixpegel2 "`: byte 16
    is a space in the command and a '2' in the input, and the compare fails.

    Stripping the trailing space before comparing, which an earlier version of
    this tool did, reports that second pair as a defect. It is not one.
    """
    out: List[Tuple[Command, Command]] = []
    ordered = list(commands)
    for i, earlier in enumerate(ordered):
        for later in ordered[i + 1:]:
            if later.name != earlier.name and later.name.startswith(earlier.name):
                out.append((earlier, later))
    return out


def duplicate_names(commands: Iterable[Command]) -> List[Tuple[Command, Command]]:
    """The identical literal tested twice; the second site is unreachable
    (defect 2, `setowndns `).

    Again the raw literal, not the token: `"passwd "` and `"passwd"` are two
    different commands by design -- the bare form falls through to its own
    branch precisely because the lengths differ.
    """
    seen: dict[str, Command] = {}
    out: List[Tuple[Command, Command]] = []
    for cmd in commands:
        if cmd.name in seen:
            first = seen[cmd.name]
            # Two sites under different #if conditions are the platform split,
            # not a dead branch: the ESP32 and nRF52 copies of `udplog on`
            # never compile into the same image. Reported separately by
            # `guarded_duplicates()` rather than dropped, because "different
            # guard text" is not a proof of mutual exclusion.
            if first.guard == cmd.guard:
                out.append((first, cmd))
        else:
            seen[cmd.name] = cmd
    return out


def guarded_duplicates(commands: Iterable[Command]) -> List[Tuple[Command, Command]]:
    """Same literal, different enclosing #if: for a human to confirm."""
    seen: dict[str, Command] = {}
    out: List[Tuple[Command, Command]] = []
    for cmd in commands:
        if cmd.name in seen and seen[cmd.name].guard != cmd.guard:
            out.append((seen[cmd.name], cmd))
        elif cmd.name not in seen:
            seen[cmd.name] = cmd
    return out


def render_order(commands: List[Command]) -> str:
    return "".join(f"{c.index:4d} {c.file}:{c.line} {c.name!r}\n" for c in commands)


def render_shadowed(pairs: List[Tuple[Command, Command]]) -> str:
    return "".join(
        f"{a.name!r} ({a.file}:{a.line}) shadows {b.name!r} ({b.file}:{b.line})\n"
        for a, b in pairs
    )


# Two rows, one live and one commented out, in the table's own shape. Small on purpose: it pins the property,
# not the tree.
_FIXTURE_DISPATCH = "static const CmdRow *const CMD_FAMILIES[] = {\n    CMD_ROWS_B, CMD_ROWS_A,\n};\n"
_FIXTURE = {
    "src/commands/a.cpp": """extern const CmdRow CMD_ROWS_A[] = {
    /* TEST
    {"ghost ", cmdGhost},
    */
    {"live ", cmdLive},
    {nullptr, nullptr}
};
""",
    "src/commands/b.cpp": """extern const CmdRow CMD_ROWS_B[] = {
    {"first", cmdFirst},
    {nullptr, nullptr}
};
""",
}


def _self_test() -> int:
    failures = 0
    commands = extract()

    # A commented-out row must never be counted, and the order is the one of CMD_FAMILIES, not the file names.
    # Proven against a FIXTURE: a gate must not need dead code in the tree to prove it ignores it.
    found, problems = dispatch(_FIXTURE_DISPATCH, _FIXTURE)
    if [c.name for c in found] != ["first", "live "] or problems:
        failures += 1
        print(f"FAIL: fixture: got {[c.name for c in found]} {problems}")
    for label, src, families in (
        ("a list nobody searches", _FIXTURE, "static const CmdRow *const CMD_FAMILIES[] = {\n    CMD_ROWS_A,\n};\n"),
        ("a row after the end row", {"src/commands/a.cpp": _FIXTURE["src/commands/a.cpp"].replace(
            "    {nullptr, nullptr}\n", '    {nullptr, nullptr},\n    {"late", cmdLate},\n')},
         "static const CmdRow *const CMD_FAMILIES[] = {\n    CMD_ROWS_A,\n};\n"),
        ("two rows on one line", {"src/commands/a.cpp": _FIXTURE["src/commands/a.cpp"].replace(
            '{"live ", cmdLive},', '{"live ", cmdLive}, {"more", cmdMore},')},
         "static const CmdRow *const CMD_FAMILIES[] = {\n    CMD_ROWS_A,\n};\n"),
    ):
        if not dispatch(families, src)[1]:
            failures += 1
            print(f"FAIL: {label} is not reported")

    blanked = blank_comments('a = "/* not a comment */"; /* real */ b;')
    if '"/* not a comment */"' not in blanked or "real" in blanked:
        failures += 1
        print(f"FAIL: comment stripping: {blanked!r}")
    if len(blank_comments("x /* a\nb */ y")) != len("x /* a\nb */ y"):
        failures += 1
        print("FAIL: comment stripping changed the length")

    # Sanity floor: the extractor must still be finding essentially the whole table. The switches are counted by
    # test/golden/toggle_table_lint.py.
    if len(commands) < 230:
        failures += 1
        print(f"FAIL: only {len(commands)} table rows found")

    # The search order must hold every row and switch the one reader of names knows, and nothing is invisible.
    dispatcher, files = texts()
    ordered, problems = dispatch(dispatcher, files)
    if problems:
        failures += 1
        print("FAIL: " + "; ".join(problems))
    known = sorted((c.name, c.kind) for c in command_source.commands())
    if sorted((c.name, c.kind) for c in ordered) != known:
        failures += 1
        print(f"FAIL: {len(ordered)} commands in search order, command_source.py knows {len(known)}")
    if not dispatcher_ok(dispatcher):
        failures += 1
        print("FAIL: commandAction() no longer searches switches first, then the first matching row")

    # Every commandMatches() call with a name in the handlers is an inner check, none is a table row.
    inner = extract(inner=True)
    live = sum(len(_CALL_RE.findall(blank_comments(t))) for t in files.values())
    total = sum(len(_CALL_RE.findall(t)) for t in files.values())
    if not inner or len(inner) != live:
        failures += 1
        print(f"FAIL: {len(inner)} inner checks != {live} live calls")
    if live > total:
        failures += 1
        print(f"FAIL: blanking invented calls ({live} of {total})")

    # An inner disambiguation must not be reported as a table duplicate: `operatorname ` is the canonical shape.
    if any(a.token == "operatorname" for a, _ in duplicate_names(commands)):
        failures += 1
        print("FAIL: inner disambiguation counted as a duplicate")

    # Audit defect 2 was FIXED 2026-09-12 (wave 1): the unreachable second
    # `setowndns ` rung is gone, and the auto-reboot check it alone carried was
    # moved into the live block -- `--setowndns` was the only one of the five
    # `setown*` commands without it. This assertion used to require the
    # duplicate to be PRESENT, exactly as the `softser app0` one below did:
    # right while the defect stands, wrong once it is fixed. Inverted rather
    # than deleted, so the fix cannot silently regress. The standing gate
    # against the whole class is test/golden/command_ladder_lint.py, which
    # gained exact-duplicate detection in the same wave -- it could not see
    # this defect before, because it collapsed repeated rung names to their
    # first occurrence.
    dups = duplicate_names(commands)
    if any(a.name == "setowndns " for a, _ in dups):
        failures += 1
        print("FAIL: --setowndns duplicate is back -- audit defect 2 regressed")

    shadows = shadowed_pairs(commands)
    # Audit defect 3 was FIXED 2026-09-12: the `softser app0` rung now sits
    # ahead of `softser app` in the ladder, so the longer name is reached and
    # its `iNextTelemetry = 0` runs. This assertion used to require the
    # shadowing to be PRESENT -- it was pinning a known defect, which is the
    # right thing to do while the defect stands and the wrong thing after it is
    # fixed. Inverted rather than deleted, so the fix cannot silently regress.
    # The standing gate against the whole class is
    # test/golden/command_ladder_lint.py.
    if any(b.name == "softser app0" for _, b in shadows):
        failures += 1
        print("FAIL: softser app0 is shadowed again -- audit defect 3 regressed")

    # The near-miss that must NOT be reported: byte 16 differs.
    if any(b.name == "softser fixpegel2 " for _, b in shadows):
        failures += 1
        print("FAIL: softser fixpegel2 reported as shadowed; it is not")

    # Deliberate arg/bare pairs must not be reported as duplicates.
    for token in ("passwd", "maxhop", "heap"):
        if any(a.name.rstrip() == token for a, _ in dups):
            failures += 1
            print(f"FAIL: {token!r} arg/bare pair counted as a duplicate")

    # The platform split must land in the guarded bucket, not the defect one.
    if any(a.name.startswith("udplog") for a, _ in dups):
        failures += 1
        print("FAIL: the ESP32/nRF52 udplog pair counted as a dead duplicate")
    if not any(a.name == "udplog on" for a, _ in guarded_duplicates(commands)):
        failures += 1
        print("FAIL: the ESP32/nRF52 udplog pair was not reported as guarded")

    # Nested guards must keep their grouping, or a consumer that evaluates the text gets the wrong answer.
    nested = sites('#if INSTRUMENT_ENABLED\n#if defined(A) || defined(B)\n    {"x", cmdX},\n#endif\n#endif\n')
    if [c.guard for c in nested] != ["(INSTRUMENT_ENABLED) && (defined(A) || defined(B))"]:
        failures += 1
        print(f"FAIL: nested guard lost its parenthesisation: {[c.guard for c in nested]}")
    srvip = [c for c in commands if c.name.strip() == "srvip"]
    if not srvip:
        failures += 1
        print("FAIL: srvip not found")
    elif not srvip[0].guard.startswith("(INSTRUMENT_ENABLED"):
        failures += 1
        print(f"FAIL: srvip is not behind INSTRUMENT_ENABLED: {srvip[0].guard}")

    # BULK-PR-01 decision 16 Q4: the lab gateway is instrumentation, so its setter exists only in an
    # INSTRUMENT_ENABLED image (makes the upstream cut mechanical).
    gwlab = [c for c in commands if c.name.strip() == "gateway lab"]
    if not gwlab:
        failures += 1
        print("FAIL: gateway lab not found")
    elif "INSTRUMENT_ENABLED" not in gwlab[0].guard:
        failures += 1
        print(f"FAIL: gateway lab is not behind INSTRUMENT_ENABLED: {gwlab[0].guard!r}")

    # Inside one list the order is the file order, which is what makes "first match wins" deterministic.
    for rel in files:
        lines = [c.line for c in commands if c.file == rel]
        if lines != sorted(lines):
            failures += 1
            print(f"FAIL: {rel}: extracted order is not source order")

    print(f"extract_commands.py self-test: {len(commands)} sites, "
          f"{len(shadows)} shadowed pairs, {len(dups)} duplicates -- "
          + ("ok" if failures == 0 else f"{failures} failure(s)"))
    return 1 if failures else 0


def main(argv: Iterable[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", type=Path, default=REPO_ROOT, help="tree to read")
    ap.add_argument("--list", action="store_true", help="print the rows in search order")
    ap.add_argument("--shadowed", action="store_true", help="print shadowed pairs")
    ap.add_argument("--duplicates", action="store_true", help="print duplicate names")
    ap.add_argument("--guarded", action="store_true",
                    help="print same-name pairs that sit under different #if guards")
    ap.add_argument("--inner", action="store_true",
                    help="print the inner disambiguation calls instead of the rows")
    ap.add_argument("--out", type=Path, default=None, help="write the fixtures here")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(list(argv) if argv is not None else None)

    if args.self_test:
        return _self_test()

    commands = extract(args.root, inner=args.inner)
    if args.list:
        sys.stdout.write(render_order(commands))
    if args.shadowed:
        sys.stdout.write(render_shadowed(shadowed_pairs(commands)))
    if args.duplicates:
        sys.stdout.write(render_shadowed(duplicate_names(commands)))
    if args.guarded:
        sys.stdout.write(render_shadowed(guarded_duplicates(commands)))
    if args.out:
        args.out.mkdir(parents=True, exist_ok=True)
        (args.out / "ladder-order.txt").write_text(render_order(commands))
        (args.out / "shadowed.txt").write_text(render_shadowed(shadowed_pairs(commands)))
        (args.out / "duplicates.txt").write_text(render_shadowed(duplicate_names(commands)))
        (args.out / "guarded-duplicates.txt").write_text(
            render_shadowed(guarded_duplicates(commands)))
        (args.out / "inner-checks.txt").write_text(render_order(extract(args.root, inner=True)))
        print(f"{len(commands)} commands written to {args.out}", file=sys.stderr)
    if not (args.list or args.shadowed or args.duplicates or args.guarded or args.out):
        ap.error("nothing to do: pass --list, --shadowed, --duplicates, --guarded or --out")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
