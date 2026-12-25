"""LOG-FORMAT-01: every mlog() call in src/ matches tools/meshlog/events.tsv, is written by the
firmware formatter as the reader expects it and comes back as the old line it replaced.

One file only, for whoever is converting it (safe to run several at once):

    MLOG_CHECK_FILE=src/udp_functions.cpp uv run --quiet --with pytest pytest -q \
        tools/tests/test_meshlog_calls.py

(several files: separated by commas). Two lists belong to the check and grow with the conversion:
tools/meshlog/words.tsv (the words why=, res=, what= and state= may take, per event) and
tools/meshlog/call_exceptions.tsv (what differs on purpose: file, check, call, reason; call is the
whole format string, for the checks "row" and "left" the id of the row in docs/log-format-sorting.tsv).

A file counts as converted as soon as it holds one mlog() call or is named in MLOG_CHECK_FILE.
"""

from __future__ import annotations

import csv
import os
import re
import shutil
import subprocess
import sys
from collections.abc import Iterator
from dataclasses import dataclass
from functools import lru_cache
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tools.meshlog import classic, parse_line  # noqa: E402
from tools.meshlog.reader import EVENTS  # noqa: E402

ONLY = [p.strip() for p in os.environ.get("MLOG_CHECK_FILE", "").split(",") if p.strip()]

_STRING = r'"(?:\\.|[^"\\\n])*"'
_TOKEN = re.compile(rf"//[^\n]*|/\*.*?\*/|{_STRING}|'(?:\\.|[^'\\\n])*'", re.S)
_CALL = re.compile(r"(?<![\w.])mlog\s*\(")

#: what src/mesh_log_format.h prints as printf would: zero padding only, %s precision, %f
_CONVERSION = re.compile(r"%(?:0+(?:\*|\d+)?)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z)?([diuxXcsf%])")
#: any printf conversion, to find those the formatter would not print
_ANY_CONVERSION = re.compile(r"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d*))?(?:hh|h|ll|l|z|j|t|L|q)?(.)?")

#: the conversions a value of a type may be written with
_ALLOWED = {
    "int": "diu",
    "hex": "xXs",
    "float": "fdiu",
    "word": "scdiuxX",
    "text": "s",
    "list": "sdiuxXc",
}
#: written as text on purpose: the firmware also says "na" there
_TEXT_NUMBERS = {("clock.cet", "age_s")}
#: the arguments a %s may take for a hex value: a buffer hexLower() filled (or its tail), or
#: hexLine() of mc5_radio.cpp; both write hex digits only
_HEX_TEXT = re.compile(r"hex(?: \+ \d+)?|hexLine\(.*\)")
#: values that are words from a fixed set
_FIXED_WORDS = ("why", "res", "what", "state")

# ---------------------------------------------------------------- the two lists


def _table(name: str) -> list[dict[str, str]]:
    with open(ROOT / "tools" / "meshlog" / name, encoding="utf-8") as fh:
        rows = (r for r in fh if r.strip() and not r.startswith("#"))
        return list(csv.DictReader(rows, delimiter="\t", quoting=csv.QUOTE_NONE))


@lru_cache(maxsize=1)
def _words() -> dict[tuple[str, str], list[str]]:
    out: dict[tuple[str, str], list[str]] = {}
    for row in _table("words.tsv"):
        out.setdefault((row["event"], row["name"]), []).extend(row["words"].split())
    return out


@lru_cache(maxsize=1)
def _exceptions() -> list[dict[str, str]]:
    return _table("call_exceptions.tsv")


# ---------------------------------------------------------------- reading the source


@dataclass
class Call:
    path: str
    line: int
    level: str
    fmt: str | None
    args: list[str]
    gates: frozenset[str]

    @property
    def where(self) -> str:
        return f"{self.path}:{self.line}"

    @property
    def event(self) -> str:
        return (self.fmt or "").partition(" ")[0]

    def excepted(self, check: str) -> bool:
        return any(
            e["file"] == self.path and e["check"] == check and e["call"] == self.fmt
            for e in _exceptions()
        )


#: switch names as they stand in conditions -> the name the gate check uses
_GATES = {
    name: name
    for name in (
        "bDEBUG bLORADEBUG bBLEDEBUG iGPSDEBUG bWXDEBUG bDisplayInfo bDisplayRetx bDisplayCont "
        "bDisplayLog bDisplayVia bSOFTSERDEBUG bAPPLINKDEBUG bOledLog bUDPLOG bNBRDEBUG "
        "bTDECKDEBUG LORA_ISR_DEBUG"
    ).split()
} | {
    "DBG_WX": "bWXDEBUG",
    "bGPSDEBUG": "iGPSDEBUG",
    "rly_debug": "bLORADEBUG",
    "INSTRUMENT_ENABLED": "INSTRUMENT",
}


def _gates_in(condition: str) -> set[str]:
    """Switches a condition needs to be on (a negated one does not count)."""
    return {
        _GATES[m[2]]
        for m in re.finditer(r"(!\s*)?\b([A-Za-z_]\w*)\b", condition)
        if m[2] in _GATES and not m[1]
    }


def _blank(text: str) -> str:
    """Comments removed, strings kept."""
    return _TOKEN.sub(
        lambda m: " " + "\n" * m[0].count("\n") if m[0].startswith("/") else m[0], text
    )


def _closing(code: str, start: int) -> int:
    """Index of the bracket that closes the one at `start`; `code` holds no strings."""
    depth = 0
    for i in range(start, len(code)):
        depth += (code[i] == "(") - (code[i] == ")")
        if depth == 0:
            return i
    return len(code) - 1


def _enclosing_gates(bare: str, calls: list[int]) -> list[frozenset[str]]:
    """For each position in `calls`: the switches of the `if`, `else if` and `#if` around it."""
    token = re.compile(r"^[ \t]*#[ \t]*(\w+)([^\n]*)|\bif\s*\(|\belse\b|[{};]", re.M)
    out: list[frozenset[str]] = []
    blocks: list[set[str]] = []  # one per open brace
    pre: list[set[str]] = []  # one per open #if
    pending: set[str] = set()  # of an `if` whose body has not started
    pos = 0
    for at in calls:
        while (m := token.search(bare, pos)) and m.start() < at:
            pos = m.end()
            if m[1] is not None:
                if m[1] in ("if", "ifdef", "ifndef"):
                    pre.append(set() if m[1] == "ifndef" else _gates_in(m[2]))
                elif m[1] in ("else", "elif") and pre:
                    pre[-1] = _gates_in(m[2])
                elif m[1] == "endif" and pre:
                    pre.pop()
            elif m[0].startswith("if"):
                end = _closing(bare, m.end() - 1)
                pending = pending | _gates_in(bare[m.end() : end])
                pos = end + 1
            elif m[0] == "{":
                blocks.append(pending)
                pending = set()
            elif m[0] == "}":
                if blocks:
                    blocks.pop()
                pending = set()
            elif m[0] == ";":
                pending = set()
        out.append(frozenset().union(pending, *blocks, *pre))
    return out


def _split_args(text: str) -> list[str]:
    """Top-level comma split of what follows the format string."""
    out, depth, start = [], 0, 0
    masked = re.sub(rf"{_STRING}|'(?:\\.|[^'\\\n])*'", lambda m: "_" * len(m[0]), text)
    for i, c in enumerate(masked):
        depth += (c in "([{") - (c in ")]}")
        if c == "," and depth == 0:
            out.append(text[start:i])
            start = i + 1
    out.append(text[start:])
    return [a.strip() for a in out if a.strip()]


def _scan(source: str, path: str = "") -> list[Call]:
    code = _blank(source)
    bare = re.sub(
        rf"{_STRING}|'(?:\\.|[^'\\\n])*'",
        lambda m: '"' + " " * (len(m[0]) - 2) + '"',
        code,
    )
    found = [
        c for c in _CALL.finditer(bare) if not re.search(r"void\s+$", bare[: c.start()][-20:])
    ]  # the others are declaration and definition
    out = []
    for call, gates in zip(found, _enclosing_gates(bare, [c.start() for c in found]), strict=True):
        end = _closing(bare, call.end() - 1)
        rest = re.sub(r"(?m)^[ \t]*#.*$", " ", code[call.end() : end])  # #if inside a call
        head = re.match(r"\s*'([A-Z])'\s*,\s*((?:%s\s*)+)(?:,|$)" % _STRING, rest)
        line = bare.count("\n", 0, call.start()) + 1
        if not head:
            out.append(Call(path, line, "", None, [], gates))
            continue
        fmt = "".join(s[1:-1] for s in re.findall(_STRING, head[2])).replace('\\"', '"')
        out.append(Call(path, line, head[1], fmt, _split_args(rest[head.end() :]), gates))
    return out


def _calls(source: str) -> Iterator[tuple[int, str, str | None]]:
    """(line, level, format or None if it is not a literal) of every mlog() call."""
    for call in _scan(source):
        yield call.line, call.level, call.fmt


def _sources() -> list[Path]:
    if ONLY:
        return [(ROOT / p).resolve() for p in ONLY]
    return sorted(p for p in (ROOT / "src").rglob("*") if p.suffix in (".c", ".cpp", ".h", ".hpp"))


@lru_cache(maxsize=1)
def _found() -> tuple[Call, ...]:
    out: list[Call] = []
    for path in _sources():
        text = path.read_text(encoding="utf-8", errors="replace")
        if "mlog" in text:
            out += _scan(text, str(path.relative_to(ROOT)))
    return tuple(out)


def _all_calls() -> list[tuple[str, str, str | None]]:
    return [(c.where, c.level, c.fmt) for c in _found()]


# ---------------------------------------------------------------- checks on the source


@lru_cache(maxsize=1)
def _sorting() -> list[dict[str, str]]:
    with open(ROOT / "docs" / "log-format-sorting.tsv", encoding="utf-8") as fh:
        return list(csv.DictReader(fh, delimiter="\t", quoting=csv.QUOTE_NONE))


def _levels() -> dict[str, set[str]]:
    """The list's level of an event, plus those the operator's sorting list gives its calls."""
    out = {name: {event.level} for name, event in EVENTS.items()}
    for row in _sorting():
        if row["new_event"] in out and row["level"]:
            out[row["new_event"]].add(row["level"])
    return out


def _values(fmt: str) -> list[tuple[str, str, str]]:
    """(name, "=" or "", value part) of the format; a quoted value, if any, last."""
    body = fmt.partition(" ")[2]
    quoted = re.search(r'(?:^| )(\w+)="([^"]*)"$', body)
    if quoted:
        body = body[: quoted.start()]
    pairs = [p.partition("=") for p in body.split(" ")] if body else []
    if quoted:
        pairs.append((quoted[1], "=", quoted[2]))
    return pairs


def _conversions(part: str) -> list[re.Match[str]]:
    return [m for m in _CONVERSION.finditer(part) if m[1] != "%"]


def _problems(
    level: str, fmt: str, levels: dict[str, set[str]], args: list[str] | None = None
) -> list[str]:
    event = fmt.partition(" ")[0]
    unknown = [m[0] for m in _ANY_CONVERSION.finditer(fmt) if not _CONVERSION.match(fmt, m.start())]
    bad = [
        f"{event}: {c!r} is not printed by the formatter as written (no blank padding, no flags, "
        "no other conversions)"
        for c in unknown
    ]
    bad += [
        f"{event}: {m[0]!r}: width only for numbers"
        for m in _CONVERSION.finditer(fmt)
        if m[1] in "scf" and re.match(r"%0*[1-9*]", m[0])
    ]
    if event not in EVENTS:
        return [*bad, f"unknown event {event}"]
    if level not in levels[event]:
        bad.append(f"{event}: level {level}, expected one of {sorted(levels[event])}")
    pairs = _values(fmt)
    if any('"' in value or '"' in name for name, _, value in pairs[:-1]):
        bad.append(f"{event}: the quoted value must be the last one")
    kinds = EVENTS[event].values
    index = 0
    for name, eq, value in pairs:
        used = _conversions(value)
        taken = []
        for conversion in used:
            index += conversion[0].count("*")
            taken.append(index)
            index += 1
        if not eq or name not in kinds:
            bad.append(f"{event}: {name!r} is not a value of this event")
            continue
        if (event, name) not in _TEXT_NUMBERS and any(
            c[1] not in _ALLOWED[kinds[name]] for c in used
        ):
            bad.append(f"{event}: {name}:{kinds[name]} written with {[c[1] for c in used]}")
        if kinds[name] == "hex" and args and len(used) == 1 and used[0][1] == "s":
            expression = args[taken[0]] if taken[0] < len(args) else ""
            if not _HEX_TEXT.fullmatch(expression):
                bad.append(
                    f"{event}: {name}:hex written with %s of {expression!r}, not of hex text"
                )
        if name in _FIXED_WORDS:
            allowed = _words().get((event, name), [])
            words = [value] if not used else []
            if args and len(used) == 1 and used[0][1] == "s" and taken[0] < len(args):
                words += [s[1:-1] for s in re.findall(_STRING, args[taken[0]])]
            for word in words:
                if word not in allowed:
                    bad.append(f"{event}: {name}={word} is not in tools/meshlog/words.tsv")
    if len(pairs) != len({p[0] for p in pairs}):
        bad.append(f"{event}: a name twice")
    return bad


def _name_parts(expression: str) -> set[str]:
    """The last identifier of an argument, whole and its last part: `(int)err_snr` -> err_snr, snr."""
    idents = re.findall(r"[A-Za-z_]\w*", re.sub(_STRING, " ", expression))
    if not idents:
        return set()
    parts = re.findall(r"[A-Z]?[a-z0-9]+|[A-Z]+(?![a-z])", idents[-1])
    return {idents[-1].lower(), *(p.lower() for p in parts[-1:])}


def _swapped(fmt: str, args: list[str]) -> list[str]:
    """A value fed by a variable that is named after another value of the same line, while that
    one is not fed by a variable of its own name."""
    fed: dict[str, str] = {}
    index = 0
    for name, _, value in _values(fmt):
        for conversion in _conversions(value):
            index += conversion[0].count("*")
            if index < len(args):
                fed[name] = args[index]
            index += 1
    out = []
    for name, expression in fed.items():
        parts = _name_parts(expression)
        for other in sorted(parts & fed.keys() - {name}):
            if name not in parts and other not in _name_parts(fed[other]):
                out.append(f"{name}= is fed from {expression!r}, named like {other}=")
    return out


# ---------------------------------------------------------------- through the real formatter

_NUMBERS = {
    "slot": 1, "len": 40, "prio": 3, "rssi": -97, "snr": 6, "ferr": -24, "hop": 2, "rc": 0,
    "rank": 1, "timing_prio": 2, "queued": 1, "size": 20, "q": 1, "retry": 1, "port": 1990,
}  # fmt: skip
_TEXTS = {
    "path": "DK5EN-91,DK5EN-92", "src": "DK5EN-91", "dst": "9999", "ip": "44.1.2.3", "host": "srv.example",
    "age_s": "12", "text": "hello world", "ssid": "My Net", "phy": "bgn", "site": "disconnect",
    "task": "loopTask", "what": "link", "kind": "aprs", "res": "tx", "net": "inet", "ntp": "ntp.example",
    "why": "cet", "utc": "12:00:00", "by": "DK5EN-91", "server": "OE", "from": "IDLE", "to": "RX_LISTEN",
}  # fmt: skip
_CHARS = {"type": "':'", "src": "'r'"}


def _arguments(fmt: str, given: dict[str, str | int] | None = None) -> list[str]:
    """Plausible C expressions for the conversions of a format; `given` sets values by name."""
    event, out = fmt.partition(" ")[0], []
    for name, _, value in _values(fmt):
        for m in _conversions(value):
            out += ["5"] * m[0].count("*")
            kind = m[1]
            typed = EVENTS[event].values.get(name) if event in EVENTS else None
            size = re.search(r"(hh|h|ll|l|z)?.$", m[0])[1]
            cast = {"l": "(long)", "ll": "(long long)", "z": "(size_t)"}.get(size or "", "(int)")
            # a text value fits only %s and %c; elsewhere the plain sample stands
            if given and name in given and (kind in "sc" or isinstance(given[name], int)):
                value_ = given[name]
                if kind == "s":
                    out.append(_c_string(str(value_)))
                elif kind == "c":
                    out.append(f"'{value_}'")
                else:
                    out.append(
                        f"{cast.replace('(int)', '(unsigned)' if kind in 'xX' else '(int)')}{value_}"
                    )
            elif kind == "s" and typed == "hex":
                out.append('"1a2b"')
            elif kind == "s":
                word = (_words().get((event, name)) or [_TEXTS.get(name, name)])[0]
                out.append(f'"{word}"')
            elif kind == "c":
                out.append(_CHARS.get(name, "'x'"))
            elif kind == "f":
                out.append(f"(double){_NUMBERS.get(name, 7)}.5")
            elif kind in "xX":
                out.append(f"{cast.replace('(int)', '(unsigned)')}0x1A")
            else:
                out.append(f"{cast}{_NUMBERS.get(name, 7)}")
    return out


_HARNESS = r"""
#include <cstdio>
#include "mesh_log_format.h"
static void line(char level, const char *fmt, ...)
{
    char buf[MLOG_LINE_MAX];
    va_list ap;
    va_start(ap, fmt);
    const size_t n = mlogFormatLine(buf, sizeof(buf), 3812407, 5121, level, fmt, ap);
    va_end(ap);
    fwrite(buf, 1, n, stdout);
}
int main()
{
"""


def _compile_and_run(folder: Path, body: str) -> bytes:
    (folder / "h.cpp").write_text(_HARNESS + body + "}\n", encoding="utf-8")
    exe = folder / "h"
    subprocess.run(
        [
            "c++",
            "-std=c++17",
            "-w",
            "-I",
            str(ROOT / "src"),
            str(folder / "h.cpp"),
            "-o",
            str(exe),
        ],
        check=True,
        timeout=120,
    )
    return subprocess.run([str(exe)], capture_output=True, check=True, timeout=60).stdout


def _c_string(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _written(calls: list[Call], folder: Path) -> list[str]:
    """One formatted line per call, from the firmware's own formatter."""
    body = "".join(
        f"    line('{c.level}', {', '.join([_c_string(c.fmt), *_arguments(c.fmt)])});\n"
        for c in calls
    )
    rows = _compile_and_run(folder, body).split(b"\n")
    assert rows.pop() == b"" and len(rows) == len(calls)
    return [r.decode("utf-8", errors="replace") for r in rows]


# ---------------------------------------------------------------- against the replaced lines

#: the event of a call that is not in the sorting list -> the events its old lines are listed under
_SORTED_AS = {
    "tx.debug": ("tx.start", "tx.done", "tx.fail"),
    "rx.debug": ("rx.drop", "rx.pkt"),
    "radio.state": ("tx.done", "tx.fail", "tx.start"),
}
#: old lines that are printed from a buffer
_BUFFERS = {
    "<buf>": r"\[LOG\] ", "<line>": r"\[LOG\] ", "<setlog_buf>": r"\[LOG\] ", "<err_buf>": r"\[LOG\] ",
    "<l>": r"\[GW\];hold;",
}  # fmt: skip
_PRINTF = re.compile(r"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z)?[diouxXfFeEgGcsp]")


@lru_cache(maxsize=None)
def _wording(old_text: str) -> re.Pattern[str] | None:
    if old_text in _BUFFERS:
        return re.compile(_BUFFERS[old_text])
    text = old_text.replace("\\n", "").replace("\\t", "\t").replace('\\"', '"').strip()
    text = re.sub(r"^%s[ ;]*", "", text)  # the node time
    pieces = [p.replace("%%", "%") for p in _PRINTF.split(text)]
    if len("".join(pieces).strip()) < 5 or text.startswith("<"):
        return None
    return re.compile(r".*?".join(re.escape(p) for p in pieces))


@lru_cache(maxsize=None)
def _replaced(path: str, event: str | None = None) -> tuple[dict[str, str], ...]:
    """The lines of this file the conversion replaces, of this event or of all."""
    events = None if event is None else (event, *_SORTED_AS.get(event, ()))
    return tuple(
        r
        for r in _sorting()
        if r["file"] == path
        and r["verdict"] in ("keep", "merge")
        and (events is None or r["new_event"] in events)
    )


def _has_old_line(event: str) -> bool:
    return event in ("rx.pkt", "tx.pkt", "nbr.rec") or event in classic._rows()


@pytest.fixture(scope="module", autouse=True)
def _no_placeholders() -> Iterator[None]:
    """A value the call does not write must be missed here, not filled in by the translation."""
    with pytest.MonkeyPatch.context() as patch:
        patch.setattr(classic, "_placeholder", lambda name, kind: None)
        classic._partial.cache_clear()
        yield
    classic._partial.cache_clear()


def _old(line: str) -> list[str]:
    body = classic.old_text(parse_line(line), "12:00:00")
    return (
        [] if body is None else [re.sub(r"^12:00:00[ ;]", "", x).strip() for x in body.split("\n")]
    )


def _matching(call: Call, old: list[str]) -> list[dict[str, str]]:
    """The replaced lines that read like the translation: of the call's event, else of any (the
    list files a few lines under a neighbouring event)."""
    for event in (call.event, None):
        rows = [
            r
            for r in _replaced(call.path, event)
            if (rx := _wording(r["old_text"])) and any(rx.match(x) for x in old)
        ]
        if rows:
            return rows
    return []


def _wording_problems(call: Call, old: list[str]) -> list[str]:
    if not _has_old_line(call.event):
        return []
    if not old:
        return [f"{call.event}: comes back as nothing (a value its old line needs is missing?)"]
    if _matching(call, old):
        return []
    listed = sorted({r["old_text"] for r in _replaced(call.path, call.event)})[:4]
    return [f"{call.event}: comes back as {old[0]!r}; the sorting list has {listed} for this file"]


def _gate_of(text: str) -> set[str] | None:
    """The switches a sorting-list gate stands for, empty for "always", None if it cannot say."""
    if not text or text.startswith("caller") or text == "?":
        return None
    if "->" in text:
        text = text.split("->")[1]
    if text.startswith("always"):
        return set()
    text = (
        text.replace("--debug", "bDEBUG")
        .replace("--bledebug", "bBLEDEBUG")
        .replace("--gpsdebug", "iGPSDEBUG")
    )
    text = (
        text.replace("--wxdebug", "bWXDEBUG")
        .replace("--udplog", "bUDPLOG")
        .replace("--applinkdebug", "bAPPLINKDEBUG")
    )
    text = re.sub(r"\bdebug\b", "bDEBUG", text).replace("INSTRUMENT", "INSTRUMENT_ENABLED")
    return _gates_in(text) or None


def _gate_problems(call: Call, old: list[str]) -> list[str]:
    rows = _matching(call, old) or list(_replaced(call.path, call.event))
    gates = [_gate_of(r["gate"]) for r in rows]
    if not rows or any(g is None for g in gates):
        return []
    have = call.gates - {"INSTRUMENT"}
    expected = [g - {"INSTRUMENT"} for g in gates]
    if have in expected or have == set().union(*expected):
        return []
    want = " or ".join(sorted({str(sorted(g) or "no switch") for g in expected}))
    return [f"{call.event}: behind {sorted(have) or 'no switch'}, the sorting list says {want}"]


def _level_problems(call: Call, old: list[str]) -> list[str]:
    rows = _matching(call, old)
    want = {r["level"] or EVENTS[call.event].level for r in rows if r["new_event"] == call.event}
    if not want or call.level in want:
        return []
    return [f"{call.event}: level {call.level}, the sorting list says {sorted(want)}"]


def _word_problems(call: Call) -> list[str]:
    """A fixed word that comes out of a variable: somebody has to look at what it can hold."""
    out, index = [], 0
    for name, _, value in _values(call.fmt):
        for conversion in _conversions(value):
            index += conversion[0].count("*")
            if name in _FIXED_WORDS and conversion[1] == "s" and index < len(call.args):
                if not re.search(_STRING, call.args[index]):
                    out.append(f"{call.event}: {name}= is the variable {call.args[index]!r}")
            index += 1
    return out


# ---------------------------------------------------------------- every old line, every value

#: the commit the sorting list was made from
SORTED_AT = "ebe1434d"


@lru_cache(maxsize=None)
def _old_source(path: str) -> tuple[str, str] | None:
    """The file before the conversion: (code without comments, the same with blanked strings)."""
    run = subprocess.run(["git", "show", f"{SORTED_AT}:{path}"], cwd=ROOT, capture_output=True)
    if run.returncode:
        return None
    code = _blank(run.stdout.decode("utf-8", errors="replace"))
    return code, re.sub(_STRING, lambda m: '"' + " " * (len(m[0]) - 2) + '"', code)


def _old_args(row: dict[str, str]) -> list[str] | None:
    """The arguments behind the format string of the old call of a row."""
    source = _old_source(row["file"])
    if source is None:
        return None
    code, bare = source
    start = 0
    for _ in range(int(row["line"]) - 1):
        start = bare.index("\n", start) + 1
    call = re.compile(r"\b(?:Serial\s*\.\s*printf|printfdeb)\s*\(").search(bare, start)
    if not call or "\n" in bare[start : call.start()]:
        return None
    rest = code[call.end() : _closing(bare, call.end() - 1)]
    head = re.match(r"\s*(?:%s\s*)+(?:,|$)" % _STRING, rest)
    return _split_args(rest[head.end() :]) if head else None


def _plain(expression: str) -> str:
    """An argument without casts, blanks and outer brackets."""
    text = re.sub(
        r"\(\s*(?:const\s+)?(?:unsigned|signed|long|int|short|char|double|float|u?int\d+_t|size_t|\s)+\**\s*\)",
        "",
        expression,
    )
    text = re.sub(r"\s+", "", text)
    while text.startswith("(") and _closing(text, 0) == len(text) - 1:
        text = text[1:-1]
    return text


def _groups(old_text: str) -> re.Pattern[str] | None:
    """The old wording with one group per conversion."""
    text = old_text.replace("\\n", "").replace("\\t", "\t").replace('\\"', '"').strip()
    if old_text in _BUFFERS or text.startswith(("<", "%s")):
        return None
    pieces = [re.escape(p.replace("%%", "%")) for p in _PRINTF.split(text)]
    return re.compile("(.*?)".join(pieces) + "$")


def _traced(calls: list[Call], folder: Path) -> list[tuple[str, dict[int, str]]]:
    """Every call with a value of its own per numeric argument: (line, argument -> value)."""
    body, marks = "", []
    for call in calls:
        exprs, mark, index = _arguments(call.fmt), {}, 0
        for _, _, value in _values(call.fmt):
            for m in _conversions(value):
                index += m[0].count("*")
                if m[1] in "diuxX":
                    number = 17 + index
                    exprs[index] = re.sub(r"(\))?-?\w+$", rf"\g<1>{number}", exprs[index])
                    mark[index] = f"{number:x}" if m[1] in "xX" else str(number)
                index += 1
        body += f"    line('{call.level}', {', '.join([_c_string(call.fmt), *exprs])});\n"
        marks.append(mark)
    rows = _compile_and_run(folder, body).split(b"\n")[:-1]
    return [(r.decode("utf-8", errors="replace"), m) for r, m in zip(rows, marks, strict=True)]


def _moved(call: Call, line: str, mark: dict[int, str]) -> list[str]:
    """Values that come back in the place another argument of the old call had."""
    out = []
    old = _old(line)
    for row in _matching(call, old):
        args, rx = _old_args(row), _groups(row["old_text"])
        hit = next((m for x in old if rx and (m := rx.match(x))), None)
        if not args or not hit or len(args) != len(hit.groups()):
            continue
        plain = [_plain(a) for a in args]
        for index, value in mark.items():
            if index >= len(call.args):
                continue
            mine = _plain(call.args[index])
            at = [k for k, g in enumerate(hit.groups()) if g.lower().lstrip("0") == value]
            if mine in plain and at and all(plain[k] != mine for k in at):
                out.append(f"{call.event}: {mine!r} stands where {row['id']} had {plain[at[0]]!r}")
    return out


def _converted() -> list[str]:
    if ONLY:
        return ONLY
    return sorted({c.path for c in _found()})


def _row_excepted(row: dict[str, str], check: str) -> bool:
    return any(
        e["file"] == row["file"] and e["check"] == check and e["call"] == row["id"]
        for e in _exceptions()
    )


def _unmatched_rows(formatted: list[tuple[Call, str]], path: str) -> list[dict[str, str]]:
    """keep and merge rows no call replaces. Rows of one wording need as many calls."""
    claims: dict[str, list[int]] = {}
    for call, line in formatted:
        if call.path == path:
            for row in _matching(call, _old(line)):
                claims.setdefault(row["id"], []).append(call.line)
    same: dict[str, list[dict[str, str]]] = {}
    for row in _replaced(path):
        same.setdefault(
            row["old_text"] if row["old_text"] not in _BUFFERS else row["id"], []
        ).append(row)
    out = []
    for rows in same.values():
        calls = {n for row in rows for n in claims.get(row["id"], [])}
        out += rows[len(calls) :]
    return out


def _left_rows(path: str) -> list[dict[str, str]]:
    """Rows (keep, merge, drop) whose old text still stands in the file."""
    text = (ROOT / path).read_text(encoding="utf-8", errors="replace")
    texts = {
        "".join(s[1:-1] for s in re.findall(_STRING, m[0]))
        for m in re.finditer(r"(?:%s\s*)+" % _STRING, _blank(text))
    }
    other = {r["old_text"] for r in _sorting() if r["file"] == path and r["verdict"] == "notlog"}
    return [
        r
        for r in _sorting()
        if r["file"] == path
        and r["verdict"] in ("keep", "merge", "drop")
        and len(re.sub(r"\\.|%\S+|\W", "", r["old_text"])) >= 4
        and r["old_text"] in texts - other
    ]


# ---------------------------------------------------------------- the tests


def _report(bad: list[str]) -> None:
    assert not bad, f"{len(bad)} problem(s):\n" + "\n".join(bad)


def _literal_calls() -> list[Call]:
    return [c for c in _found() if c.fmt is not None]


@pytest.mark.skipif(bool(ONLY), reason="one file is checked")
def test_there_are_calls() -> None:
    assert len(_all_calls()) > 100


def test_every_call_matches_the_event_list() -> None:
    levels = _levels()
    bad = []
    for call in _found():
        if call.fmt is None:
            bad.append(f"{call.where}: level and format must be literals")
            continue
        bad += [f"{call.where}: {p}" for p in _problems(call.level, call.fmt, levels, call.args)]
    _report(bad)


def test_every_call_has_as_many_arguments_as_conversions() -> None:
    bad = []
    for call in _literal_calls():
        want = len(_arguments(call.fmt))
        if len(call.args) != want and not any("#" in a for a in call.args):
            bad.append(
                f"{call.where}: {call.event}: {want} conversions, {len(call.args)} arguments"
            )
    _report(bad)


def test_no_value_is_fed_from_a_variable_of_another_name() -> None:
    _report(
        [
            f"{c.where}: {c.event}: {p}"
            for c in _literal_calls()
            if not c.excepted("swap")
            for p in _swapped(c.fmt, c.args)
        ]
    )


@pytest.fixture(scope="module")
def formatted(tmp_path_factory: pytest.TempPathFactory) -> list[tuple[Call, str]]:
    if shutil.which("c++") is None:
        pytest.skip("no host C++ compiler")
    levels = _levels()
    # a call that fails the source check above may not compile here
    calls = [c for c in _literal_calls() if not _problems(c.level, c.fmt, levels, c.args)]
    return list(zip(calls, _written(calls, tmp_path_factory.mktemp("mlog")), strict=True))


def test_the_reader_reads_every_call(formatted: list[tuple[Call, str]]) -> None:
    bad = []
    for call, text in formatted:
        line = parse_line(text)
        names = {name for name, _, _ in _values(call.fmt)}
        if (
            line.format != "new"
            or line.broken
            or line.event != call.event
            or set(line.values) != names
            or any(
                EVENTS[call.event].values[n] == "hex" and not re.fullmatch("[0-9A-Fa-f]*", v)
                for n, v in line.values.items()
            )
        ):
            bad.append(
                f"{call.where}: {call.event}: read as {line.event} {line.values} from {text!r}"
            )
    _report(bad)


def test_every_call_comes_back_as_the_line_it_replaced(
    formatted: list[tuple[Call, str]],
) -> None:
    _report(
        [
            f"{c.where}: {p}"
            for c, text in formatted
            if not c.excepted("wording")
            for p in _wording_problems(c, _old(text))
        ]
    )


def test_every_call_is_behind_the_switch_of_the_line_it_replaced(
    formatted: list[tuple[Call, str]],
) -> None:
    _report(
        [
            f"{c.where}: {p}"
            for c, text in formatted
            if not c.excepted("gate")
            for p in _gate_problems(c, _old(text))
        ]
    )


def test_every_call_has_the_level_of_the_line_it_replaced(
    formatted: list[tuple[Call, str]],
) -> None:
    _report(
        [
            f"{c.where}: {p}"
            for c, text in formatted
            if not c.excepted("level")
            for p in _level_problems(c, _old(text))
        ]
    )


def test_no_fixed_word_hides_in_a_variable() -> None:
    _report(
        [
            f"{c.where}: {p}"
            for c in _literal_calls()
            if not c.excepted("word")
            for p in _word_problems(c)
        ]
    )


def test_every_old_line_has_a_call(formatted: list[tuple[Call, str]]) -> None:
    _report(
        [
            f"{path}: {r['id']} (line {r['line']} at {SORTED_AT}, {r['new_event']}): no call for {r['old_text']!r}"
            for path in _converted()
            for r in _unmatched_rows(formatted, path)
            if not _row_excepted(r, "row")
        ]
    )


def test_no_old_line_is_left() -> None:
    _report(
        [
            f"{path}: {r['id']} ({r['verdict']}): {r['old_text']!r} is still there"
            for path in _converted()
            for r in _left_rows(path)
            if not _row_excepted(r, "left")
        ]
    )


@pytest.fixture(scope="module")
def traced(formatted: list[tuple[Call, str]], tmp_path_factory: pytest.TempPathFactory) -> dict:
    calls = [c for c, _ in formatted if len(c.args) == len(_arguments(c.fmt))]
    return dict(
        zip(
            [(c.path, c.line, c.fmt) for c in calls],
            [
                (c, *x)
                for c, x in zip(calls, _traced(calls, tmp_path_factory.mktemp("t")), strict=True)
            ],
            strict=True,
        )
    )


def test_every_value_stands_where_the_old_call_had_it(traced: dict) -> None:
    if _old_source("src/lora_functions.cpp") is None:
        pytest.skip(f"no git history back to {SORTED_AT}")
    _report(
        [
            f"{c.where}: {p}"
            for c, line, mark in traced.values()
            if not c.excepted("moved")
            for p in _moved(c, line, mark)
        ]
    )


def test_every_exception_is_still_needed(formatted: list[tuple[Call, str]]) -> None:
    checks = {
        "swap": lambda c, t: _swapped(c.fmt, c.args),
        "wording": lambda c, t: _wording_problems(c, _old(t)),
        "gate": lambda c, t: _gate_problems(c, _old(t)),
        "level": lambda c, t: _level_problems(c, _old(t)),
        "word": lambda c, t: _word_problems(c),
        "moved": lambda c, t: True,
    }
    bad = []
    for entry in _exceptions():
        if ONLY and entry["file"] not in ONLY:
            continue
        if entry["check"] in ("row", "left") and entry["reason"].strip():
            path = entry["file"]
            rows = _unmatched_rows(formatted, path) if entry["check"] == "row" else _left_rows(path)
            if entry["call"] not in {r["id"] for r in rows}:
                bad.append(
                    f"call_exceptions.tsv: {path} {entry['check']} {entry['call']}: not needed"
                )
            continue
        hit = [(c, t) for c, t in formatted if c.path == entry["file"] and entry["call"] == c.fmt]
        if not entry["reason"].strip() or entry["check"] not in checks:
            bad.append(
                f"call_exceptions.tsv: {entry}: a check ({', '.join(checks)}, row, left) and a reason"
            )
        elif not any(checks[entry["check"]](c, t) for c, t in hit):
            bad.append(
                f"call_exceptions.tsv: {entry['file']} {entry['check']} {entry['call']!r}: not needed"
            )
    _report(bad)


@pytest.mark.skipif(bool(ONLY), reason="one file is checked")
def test_the_words_of_the_old_line_table_are_listed() -> None:
    bad = []
    for event, rows in classic._rows().items():
        for row in rows:
            for name, word in row.pattern.fixed.items():
                if name in _FIXED_WORDS and word not in _words().get((event, name), []):
                    bad.append(f"words.tsv: {event} {name} lacks {word} (old_lines.tsv)")
    _report(sorted(set(bad)))


# ---------------------------------------------------------------- the check checks


@pytest.mark.parametrize(
    "source",
    [
        "mlog('I', fmt, 1);",
        "mlog('I', \"no.such a=1\");",
        "mlog('I', \"rx.done nope=%d\", 1);",
        'mlog(\'D\', "rx.done took_ms=%s", "x");',
        'mlog(\'I\', "gw.keep text=\\"%s\\" ok=1", t);',
        "mlog('D', \"rx.done took_ms=%6lu\", ms);",
        "mlog('D', \"rx.done took_ms=%-5d\", ms);",
        "mlog('D', \"rx.done took_ms=%+d\", ms);",
        "mlog('D', \"rx.done took_ms=%p\", p);",
        "mlog('D', \"rx.done rssi=%g\", r);",
        "mlog('D', \"ring.add src=%5s\", s);",
        "mlog('D', \"rx.drop why=no_such_word\");",
        "mlog('D', \"rx.debug what=crc_payload len=%d hex=%s\", n, payload);",
        'mlog(\'D\', "rx.drop why=%s", bad ? "crc" : "no_such_word");',
    ],
)
def test_the_check_sees_a_wrong_call(source: str) -> None:
    [call] = _scan(source)
    assert call.fmt is None or _problems(call.level, call.fmt, _levels(), call.args)


def test_the_check_accepts_the_conversions_the_formatter_knows() -> None:
    [call] = _scan(
        "mlog('D', \"rx.done rssi=%.1f snr=%02d ferr=%0*ld slow=%.*s\", a, b, 4, c, 2, s);"
    )
    assert _problems(call.level, call.fmt, _levels(), call.args) == []


def test_the_check_sees_swapped_arguments() -> None:
    [call] = _scan("mlog('D', \"rx.drop why=crc rssi=%d snr=%d\", (int)err_snr, (int)err_rssi);")
    assert len(_swapped(call.fmt, call.args)) == 2
    [call] = _scan("mlog('D', \"rx.drop why=crc rssi=%d snr=%d\", (int)err_rssi, (int)m.snr);")
    assert _swapped(call.fmt, call.args) == []


@pytest.mark.parametrize(
    ("source", "want"),
    [
        ("if(bLORADEBUG)\n mlog('D', \"a.b\");", {"bLORADEBUG"}),
        ("if(x && !bDEBUG) { mlog('D', \"a.b\"); }", set()),
        (
            "if(bDisplayLog || rly_debug) {\n if(y) z();\n mlog('D', \"a.b\");\n}",
            {"bDisplayLog", "bLORADEBUG"},
        ),
        ("if(bDEBUG) z();\n mlog('D', \"a.b\");", set()),
        (
            "#if LORA_ISR_DEBUG\n if(bLORADEBUG) { mlog('D', \"a.b\"); }\n#endif",
            {"LORA_ISR_DEBUG", "bLORADEBUG"},
        ),
        ("if(bDEBUG) { z(); } else { mlog('D', \"a.b\"); }", set()),
        ('s = "if(bDEBUG) {"; // if(bDEBUG) {\n mlog(\'D\', "a.b");', set()),
    ],
)
def test_the_check_sees_the_switches_around_a_call(source: str, want: set[str]) -> None:
    [call] = _scan(source)
    assert call.gates == want


LORA = "src/lora_functions.cpp"
RETX = "src/retx_status.cpp"


@pytest.mark.skipif(bool(ONLY), reason="one file is checked")
def test_the_check_sees_a_line_without_a_call(
    formatted: list[tuple[Call, str]],
) -> None:
    def open_rows(skip: str, file: str = LORA) -> set[str]:
        rest = [(c, x) for c, x in formatted if not c.fmt.startswith(skip)]
        return {r["id"] for r in _unmatched_rows(rest, file) if not _row_excepted(r, "row")}

    assert open_rows("no such call") == set()
    assert open_rows("msg.held") == {"L0961"}
    assert "L1005" in open_rows("ring.stop why=pn_ack", RETX)  # another call says the same event


def test_the_check_sees_a_wrong_level_and_a_word_in_a_variable() -> None:
    line = _old("~1 1.000 1 W msg.held by=DK5EN-91 num=3")
    fmt = "msg.held by=%s num=%u"
    assert _level_problems(Call(LORA, 1, "D", fmt, [], frozenset()), line)
    assert _level_problems(Call(LORA, 1, "I", fmt, [], frozenset()), line) == []
    [call] = _scan("mlog('I', \"wifi.state what=%s\", tag);")
    assert _word_problems(call)
    [call] = _scan('mlog(\'I\', "wifi.state what=%s", up ? "link" : "stat");')
    assert _word_problems(call) == []


@pytest.mark.parametrize(
    ("args", "bad"),
    [("(int)slot, (int)est, pen, res", 0), ("(int)est, (int)slot, pen, res", 2)],
)
def test_the_check_sees_a_value_in_the_wrong_place(args: str, bad: int, tmp_path: Path) -> None:
    if shutil.which("c++") is None or _old_source(LORA) is None:
        pytest.skip("needs a host compiler and the git history")
    fmt = "radio.csma what=noise slot=%d est=%d pen=%lu hold=%lu"
    call = Call(LORA, 1, "D", fmt, _split_args(args), frozenset())
    [(line, mark)] = _traced([call], tmp_path)
    assert len(_moved(call, line, mark)) == bad


def test_the_check_sees_a_lost_and_a_changed_wording() -> None:
    def call(path: str, fmt: str) -> Call:
        return Call(path, 1, "D", fmt, [], frozenset())

    lost = call("src/lora_functions.cpp", "rx.drop why=crc")
    assert "nothing" in _wording_problems(lost, _old("~1 1.000 1 D rx.drop why=crc"))[0]
    other = call("src/lora_functions.cpp", "rx.drop why=busy slot=%d")
    assert _wording_problems(other, ["[MC-DBG] CHECKRX zero_length"])
    fine = "~1 1.000 1 D rx.drop why=busy slot=1"
    assert _wording_problems(other, _old(fine)) == []
    assert _gate_problems(other, _old(fine))  # the list says LORA_ISR_DEBUG, the call has no switch


_HOSTILE = r"""
    const char *hostile = "say \"hi\" \\ \t\r\n~1 9.000 1 E sys.reset \xc2\x85\xe2\x80\xa8 \xc3\x84";
    char longer[900];
    for(int i = 0; i < 300; i++)
        memcpy(longer + 3 * i, "\xc3\x84\"", 3);
    longer[899] = 0;
    line('W', "rx.drop why=bad_type len=%d text=\"%s\"", 61, hostile);
    line('W', "rx.drop why=blocked path=%s dropped=%lu", hostile, 3ul);
    line('W', "rx.drop why=bad_type len=%d text=\"%s\"", 61, longer);
    line('W', "rx.drop why=bad_type text=\"%s\"", "{MCP}pw");
"""


@pytest.mark.skipif(shutil.which("c++") is None, reason="no host C++ compiler")
def test_the_reader_reads_hostile_text(tmp_path: Path) -> None:
    rows = _compile_and_run(tmp_path, _HOSTILE).split(b"\n")
    assert rows.pop() == b"" and len(rows) == 4
    assert all(len(r) + 1 <= 600 for r in rows)
    lines = [parse_line(r.decode("utf-8")) for r in rows]
    for line in lines:
        assert line.format == "new" and not line.broken, line
        assert (line.uptime, line.number, line.event) == (3812.407, 5121, "rx.drop")
    text = 'say "hi" \\ \t\r\n~1 9.000 1 E sys.reset \x85\u2028 Ä'
    assert lines[0].values == {"why": "bad_type", "len": 61, "text": text}
    assert set(lines[1].values) == {"why", "path", "dropped"}
    assert lines[2].values["text"].endswith("...")
    assert lines[3].values["text"] == "{MCP}***"
