#!/usr/bin/env python3
"""Search-order gate for the console command table: no row may be unreachable.

commandAction() matches a line against the on/off table first, then against the command table rows, family by
family in the order of CMD_FAMILIES (src/command_functions.cpp). The first match wins, so a row is dead when
everything that would reach it is caught earlier. The matching rule (src/command_match.h) is an EXACT TOKEN
match, except for a name ending in a space, which takes the rest of the line:

    an exact-token name shadows its own argument form and every longer name after a space.

"heap" matches the input "heap 5", so a "heap" row searched before "heap " makes the latter unreachable. The
same goes for two rows with the exact same name (`setowndns ` once existed twice). A plain text prefix does not
shadow: "softser app" never matches "softser app0".

Also reported: a row list that is not in CMD_FAMILIES, a row after a list's end row, a row in no list, and a
dispatcher that no longer searches in this order.

Exempt are only pairs that can never meet: guards that exclude each other (one holds the negation of the
other's condition, ESP32 vs nRF52, two named board pairs), and the NRF52_NO_ETH refusal rows that stand in
front of the real setown* rows on purpose.

  python3 test/golden/command_ladder_lint.py
  python3 test/golden/command_ladder_lint.py --self-test

Exit 0 when every row can be reached, 1 otherwise or if no rows are found.
"""
import argparse
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import List, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract_commands import Command, dispatch, dispatcher_ok, exclusive, texts  # noqa: E402

# This firmware builds for exactly two mutually exclusive architecture
# families -- nRF52 (RAK4631, guarded by NRF52_SERIES) and ESP32 (Heltec,
# T-Beam, T-Deck, ...), see this repo's CLAUDE.md Hardware & Flashing
# section -- and never both in the same binary. A rung name guarded by one
# of these and repeated, verbatim, guarded by the other cannot collide at
# runtime: at most one copy is ever compiled in. That is the ONLY
# preprocessor split this script trusts as proof of exclusivity (see
# exempt()) -- it is not a general #if/#else solver, just a
# narrow, evidenced carve-out for a pattern that is actually in the tree
# today ("udplog on"/"udplog off" in cmd_network.cpp).
ARCH_GUARDS = frozenset({"defined(NRF52_SERIES)", "defined(ESP32)"})
BOARD_EXCLUSIVE_GUARDS = (
    ("defined(HAS_TFT_114)", "defined(BOARD_T_DECK) || defined(BOARD_T_DECK_PLUS)"),
    # NOTIFY-01: the beeper's bare "beep" status row and the T-Deck's "beep" (use --mute) row
    ("defined(BOARD_HELTEC_T114) || (defined(ESP32) && !defined(BOARD_T_DECK) && !defined(BOARD_T_DECK_PLUS))",
     "defined(BOARD_T_DECK) || defined(BOARD_T_DECK_PLUS)"),
)


@dataclass
class Violation:
    earlier: Command
    later: Command

    def message(self) -> str:
        a, b = self.earlier, self.later
        what = "has the same name" if a.name.lower() == b.name.lower() else "also matches its input"
        return (f'{b.file}:{b.line}: "{b.name}" ({b.kind}) is never reached: {a.file}:{a.line} "{a.name}" '
                f'({a.kind}) is searched first and {what}. Move the longer name ahead, or remove the duplicate.')


def shadows(shorter: str, longer: str) -> bool:
    """True when a rung named `shorter` would also match the input `longer`
    under src/command_match.h's commandMatches(): case-insensitive, and
    either `shorter` is an argument form (ends in a space) that `longer`
    starts with, or `longer` continues `shorter` with a space/CR/LF (an
    exact token ends there). Mirrors the C rule literally, like
    toggle_table_lint.py's commands_matches()."""
    s, l = shorter.lower(), longer.lower()
    if len(l) <= len(s) or not l.startswith(s):
        return False
    if s.endswith(" "):
        return True
    return l[len(s)] in (" ", "\r", "\n")


def exempt(a: Command, b: Command) -> bool:
    """True when the earlier row `a` cannot take `b`'s input in any build where `b` should answer."""
    if exclusive(a.levels, b.levels):
        return True
    arch_a, arch_b = set(a.levels) & ARCH_GUARDS, set(b.levels) & ARCH_GUARDS
    if len(arch_a) == 1 and len(arch_b) == 1 and arch_a != arch_b:
        return True
    # T114-DARK-01: "theme" exists twice on purpose -- the T-Deck row and the T114 row. A board is either a
    # T-Deck or a T114 (HAS_TFT_114 is defined by variants/heltec_t114 only), never both.
    if any((x in a.levels and y in b.levels) or (y in a.levels and x in b.levels) for x, y in BOARD_EXCLUSIVE_GUARDS):
        return True
    # NRF52_NO_ETH: the refusal row stands in front of the real setown* row on purpose.
    return (a.fn == "cmdSetownNoEthernet" and b.fn != a.fn and a.name == b.name
            and a.levels == ("defined(NRF52_NO_ETH)",))


def find_violations(commands: List[Command]) -> Tuple[List[Violation], int]:
    """Every pair in search order. Returns (violations, correctly-ordered prefix pairs)."""
    violations: List[Violation] = []
    correct = 0
    for i, a in enumerate(commands):
        for b in commands[i + 1:]:
            if a.name.lower() == b.name.lower() or shadows(a.name, b.name):
                if not exempt(a, b):
                    violations.append(Violation(a, b))
            elif shadows(b.name, a.name):
                correct += 1
    return violations, correct


def analyze(dispatcher: str, files: dict) -> Tuple[List[Command], List[Violation], int, List[str]]:
    """(commands in search order, violations, correct pairs, structural problems)."""
    commands, problems = dispatch(dispatcher, files)
    if not commands:
        problems.append("no command rows found -- the extraction stopped matching, this check is now void")
    violations, correct = find_violations(commands)
    return commands, violations, correct, problems


def _fixture(*rows: str, families: str = "CMD_ROWS_X", toggles: str = "") -> Tuple[str, dict]:
    """A dispatcher and one family file holding `rows` in this order ("#..." lines go in as they are)."""
    body = "".join(r + "\n" if r.startswith(("#", "/", "*", " ")) else f'    {{"{r}", cmdX}},\n' for r in rows)
    text = f"{toggles}extern const CmdRow CMD_ROWS_X[] = {{\n{body}    {{nullptr, nullptr}}\n}};\n"
    return ("static const CmdRow *const CMD_FAMILIES[] = {\n    %s,\n};\n" % families), {"src/commands/x.cpp": text}


def self_test() -> int:
    ok = True

    def expect(name: str, fixture: Tuple[str, dict], violations: int, problems: int = 0) -> None:
        nonlocal ok
        _, v, _, p = analyze(*fixture)
        good = len(v) == violations and (len(p) > 0) == (problems > 0)
        print(f"  {'ok ' if good else 'FAIL'} {name}: {[x.message() for x in v]} {p}")
        ok = ok and good

    toggle = '    { "--x on", &b, nullptr, 0, 0, nullptr, TG_DIRTY_NONE, 0 },\n'
    expect("argument form before the exact token", _fixture("heap ", "heap"), 0)
    expect("exact token before its argument form", _fixture("heap", "heap "), 1)
    expect("argument form before a longer exact name", _fixture("setname ", "setname reset"), 1)
    expect("a text prefix without a space is not a shadow", _fixture("softser app", "softser app0", "nbr", "nbrreset"), 0)
    expect("a commented-out row is not searched", _fixture("/*", "heap", "*/", "heap "), 0)
    expect("exact duplicate", _fixture("setowndns ", "setowndns "), 1)
    expect("duplicate under exclusive architectures",
           _fixture("#if defined(NRF52_SERIES)", "udplog on", "#endif", "#if defined(ESP32)", "udplog on", "#endif"), 0)
    expect("duplicate under a guard and its negation", _fixture("#if defined(A)", "w", "#endif", "#if !defined(A)", "w", "#endif"), 0)
    expect("duplicate in the two arms of one #if", _fixture("#if defined(A)", "w", "#else", "w", "#endif"), 0)
    expect("duplicate under unrelated guards", _fixture("#if defined(A)", "w", "#endif", "#if defined(B)", "w", "#endif"), 1)
    expect("guarded row in front of an unguarded one", _fixture("#if defined(NRF52_NO_ETH)", "setownip ", "#endif", "setownip "), 1)
    expect("a row behind a switch of the same name", _fixture("x on", toggles=toggle), 1)
    expect("an argument form behind a switch", _fixture("x on ", toggles=toggle), 1)
    expect("a longer name behind a switch", _fixture("x onward", toggles=toggle), 0)
    two = ("static const CmdRow *const CMD_FAMILIES[] = {\n    CMD_ROWS_B, CMD_ROWS_A,\n};\n",
           {"src/commands/a.cpp": 'extern const CmdRow CMD_ROWS_A[] = {\n    {"bl mode ", cmdX},\n    {nullptr, nullptr}\n};\n',
            "src/commands/b.cpp": 'extern const CmdRow CMD_ROWS_B[] = {\n    {"bl", cmdY},\n    {nullptr, nullptr}\n};\n'})
    expect("the order is CMD_FAMILIES, across files", two, 1)
    expect("a list outside CMD_FAMILIES", _fixture("heap", families="CMD_ROWS_Y"), 0, problems=1)
    expect("a row after the end row", _fixture("heap", "    {nullptr, nullptr},", "late"), 0, problems=1)
    expect("no rows at all", _fixture(), 0, problems=1)

    # the finding names both places
    _, v, _, _ = analyze(*_fixture("heap", "heap "))
    named = len(v) == 1 and (v[0].earlier.line, v[0].later.line) == (2, 3)
    print(f"  {'ok ' if named else 'FAIL'} finding names both lines")
    ok = ok and named

    good = "if(!cmdRunToggle(ctx, end))\n{ row = cmdFind(msg_text + 2); }\n"
    broken = not dispatcher_ok("row = cmdFind(msg_text + 2);\n" + good)
    print(f"  {'ok ' if broken and dispatcher_ok(texts()[0]) else 'FAIL'} a changed dispatcher is noticed")
    ok = ok and broken and dispatcher_ok(texts()[0])

    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()

    dispatcher, files = texts()
    commands, violations, correct, problems = analyze(dispatcher, files)
    if not dispatcher_ok(dispatcher):
        problems.append("commandAction() no longer searches the switches first and then the first matching row; "
                        "this gate's order is void")
    print(f"{len(commands)} command(s), {len({c.name for c in commands})} distinct name(s), "
          f"{len(violations) + correct} prefix pair(s) found ({correct} correctly ordered, "
          f"{len(violations)} violation(s))")
    for p in problems:
        print(f"VIOLATION {p}")
    for v in violations:
        print(f"VIOLATION {v.message()}")
    if violations or problems:
        print(f"\n{len(violations)} unreachable row(s), {len(problems)} structural problem(s)")
        return 1

    print("command order: clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
