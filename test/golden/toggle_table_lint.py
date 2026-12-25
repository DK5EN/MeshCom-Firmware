#!/usr/bin/env python3
"""Structural checks for `COMMAND_TOGGLES[]`, the D2-06 toggle table.

``src/command_toggles.h`` explains why 70 of the ladder's 107 `--<name> on` /
`--<name> off` rungs were hoisted into a data table (``toggleApply()``): each
one did nothing but a fixed subset of "set a flag, mask a persisted register,
run a post hook, save, echo, notify BLE" -- 953 source lines collapsing into
one struct array. That collapse only stays safe if the table itself keeps a
handful of invariants the compiler cannot check, because ``ToggleRow`` is
just a bag of a pointer, two ``uint32_t``s and a couple of bitfields -- C++
lets every one of the mistakes below compile cleanly and misbehave at
runtime, months later, on whichever board happens to exercise that row.

WHAT EACH CHECK IS FOR
-----------------------
1. **Name shape.** ``toggleApply()`` calls ``commandMatches(msg, row.name+2)``
   -- the leading "--" is a fixed offset, not parsed, so a name missing it
   corrupts every row after it by mis-indexing. The trailing "on"/"off" is
   the table's whole reason to exist: this is an on/off toggle table, not a
   general command table, and a row that is not one of those two words is a
   sign an argument-form rung was hoisted somewhere it cannot work (argument
   forms are prefix matches with no "on"/"off" -- ``toggleApply()`` has no
   code path for them at all).

   Three-state switches are the one exception (2026-09-25): a row may end in
   another lowercase word -- ``--nbrrelay count`` --
   when the same base also has an "on" and an "off" row. Such a row is still
   an exact token (no trailing space, no argument), so ``toggleApply()``
   handles it like any other row; what the rule keeps out is a lone word row
   with no on/off siblings, which is the argument-form mistake in disguise.

2. **No duplicate names.** ``toggleApply()`` returns on the first match
   (D2-10's exact-token loop over the array); a later row with the same name
   is silently unreachable dead code, exactly the ``setowndns`` bug that
   ``command_ladder_lint.py`` found in the hand-written ladder this table was
   carved out of.

3. **No cross-row shadowing.** D2-06's own docstring claims hoisting the
   table ahead of the remaining hand-written ladder was checked "mechanically
   in both directions". This is the mechanical check, generalised to catch
   the SAME failure mode happening again entirely inside the table: an
   argument-form row (name ending in a space) is a prefix match under
   ``commandMatches()``, so if one were ever added here it could swallow
   another row's exact-token name the same way the old prefix-matching
   ladder swallowed ``--softser app0`` under ``--softser app``. The table
   holds no argument-form rows today, so this currently proves a negative;
   it is here so the day one is added, the lint -- not a bench run -- is
   what notices.

4. **No switch that is also a command table row.** ``COMMAND_TOGGLES`` is
   searched BEFORE the command table rows (``commandAction()``). If a name
   exists in both places, the switch always wins and the row is dead code that
   nobody will ever see execute. Exempt: a row whose ``#if`` guard excludes
   the switch's (the "not supported on this board" answers).

5. **Mask/register pairing.** ``toggleApply()`` applies the mask
   unconditionally whenever ``row.sset`` is non-null:
   ``*sset = (*sset & and_mask) | or_mask``. A non-null ``sset`` with a
   trivial mask (``0xFFFFFFFF``, ``0x00000000``) touches a persisted
   register and changes nothing -- the pointer was very likely meant to
   carry a real bit and the bit got left off in transcription. A null
   ``sset`` with a non-trivial mask is worse: the mask is simply discarded
   (there is no register to apply it to), so whoever wrote that row believed
   a bit was being persisted and it never was.

6. **TG_FLAG_TRUE needs a flag.** ``toggleApply()`` only ever writes
   ``*row.flag`` when ``row.flag`` is non-null; ``TG_FLAG_TRUE`` on a
   ``nullptr`` flag is opt-bits noise that documents an intent the row
   cannot carry out.

7. **On/off pair complementarity (WARNING, not a hard failure).** For a
   base name with both an "on" and an "off" row sharing one register, the
   check is: the bit ``on`` sets is one ``off`` clears
   (``off.and_mask & on.or_mask == 0``) and ``off`` sets nothing of its own
   (``off.or_mask == 0``). This is deliberately a warning, not an exit-1
   failure, and deliberately this loose, not "``off.and_mask`` is exactly
   ``~on.or_mask``" -- because of two things ``command_toggles.h`` documents
   on purpose:

   - ``mesh on`` / ``mesh off``: the stored bit means "mesh OFF", so ``on``
     CLEARS it (``or_mask == 0``) and ``off`` SETS it
     (``off.or_mask == 0x0020``) -- the one row in the table where "on" and
     "off" are semantically inverted from their bit's name. This DOES trip
     the check above (``off.or_mask != 0``) and is the one warning the real
     tree produces today.
   - ``button off`` (``0x7FEF``), ``setcont off`` (``0x3FFF``),
     ``shortpath off`` (``0x7BFF``), ``setlog off`` (``0x7FFB``): each ANDs
     off a SECOND bit (bit 15 in every case) as a side effect that has
     nothing to do with the row's own bit -- see ``command_toggles.h``'s
     "WHY THE MASK IS A PAIR" section. Because the check above only asks
     whether ``off`` clears AT LEAST the bit ``on`` set, not EXACTLY that
     bit and no other, these four pass cleanly and warn about nothing.
     They are named here so a future reader tempted to tighten the check to
     "exactly that bit" (which would newly flag all four as violations)
     knows that extra bit is intentional and the loose check is correct as
     it stands -- do not tighten it.

8. **Phone answer.** Over BLE a row answers the phone in exactly one of two
   ways: a settings JSON (a ``TG_DIRTY_*`` class other than
   ``TG_DIRTY_NONE`` sets ``bNodeSetting``/..., and ``commandAction()``'s
   tail sends ``SN``/``SE``/...) or a text echo (``TG_BLE_ECHO``,
   ``addBLECommandBack()``), which the app shows as a chat line. Both on one
   row means the phone gets the JSON plus a stray chat line -- a hard
   failure. Rows in ``SETTINGS_ANSWER`` are pinned to their JSON class
   because upstream changed their rung from the text echo to the JSON and a
   hoisted table row does not follow such an upstream change by itself:
   ``--via on``/``--via off`` answer with ``sendNodeSetting()`` (SN + SN1)
   since upstream d93c05a0/31ef8648, and the 2026-09-25 upstream merge
   silently dropped that fix here until this check pinned it. The pinned
   rows must also NOT carry ``TG_BRETURN`` (check 9 says why); the caller
   sends ``sendNodeSetting()`` itself for a ``TG_DIRTY_NODE`` row without it.

9. **A switch must not run a table row too.** ``TG_BRETURN`` means "go on to
   the reply tail". In the if/else chain before CMD-TABLE-01 such input also
   ran later branches (bench 2026-09-25: ``--via on`` stored "ON" as the via
   call). Now ``commandAction()`` searches the rows only when no switch
   matched; while it does not, every ``TG_BRETURN`` row whose text a table row
   matches under ``commandMatches()`` is a failure, as is the missing gate.

    python3 test/golden/toggle_table_lint.py
    python3 test/golden/toggle_table_lint.py --self-test

Exit 0 when every hard check (1-6, 8, 9) passes, 1 when any fails. Check 7's
findings are printed as warnings and never affect the exit code.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOGGLES = REPO / "src" / "commands" / "cmd_toggles.cpp"

sys.path.insert(0, str(Path(__file__).resolve().parent))
import command_source  # noqa: E402  (see sys.path above)
from extract_commands import dispatcher_ok, exclusive, sites, texts  # noqa: E402

TABLE_START = "const ToggleRow COMMAND_TOGGLES[]"

NAME_RE = re.compile(r"^[a-z0-9_]+(?: [a-z0-9_]+)* (on|off)$")
# check 1's three-state exception: "<base> <word>" with <base> on / <base> off rows
STATE_RE = re.compile(r"^([a-z0-9_]+(?: [a-z0-9_]+)*) ([a-z0-9_]+)$")
ROW_RE = re.compile(r'^\s*\{\s*"([^"]*)"\s*,\s*(.*)\}\s*,?\s*$')
GUARD_OPEN_RE = re.compile(r"^\s*#\s*(if|ifdef|ifndef)\b(.*)$")
GUARD_ELIF_RE = re.compile(r"^\s*#\s*(elif|else)\b(.*)$")
GUARD_END_RE = re.compile(r"^\s*#\s*endif\b(.*)$")

# opt bits, mirrored from command_toggles.h (kept as raw text, not imported --
# this lint runs on the host with no compiler, so it greps the same integers
# the header #defines rather than parsing the C preprocessor).
TG_FLAG_TRUE = re.compile(r"\bTG_FLAG_TRUE\b")

TRIVIAL_AND = 0xFFFFFFFF
TRIVIAL_OR = 0x00000000

# Check 8: rows whose answer to the phone is a settings JSON by upstream's
# rung, pinned to that dirty class (see the module docstring).
TG_BLE_ECHO = re.compile(r"\bTG_BLE_ECHO\b")
TG_BRETURN = re.compile(r"\bTG_BRETURN\b")
# A handler that starts with commandMatchesBare(ctx.msg+2, "x") is the bare status form: it
# matches only the line "x" itself and so cannot prefix-catch "x on" (upstream #1288).
ROW_BARE_RE = re.compile(r'commandMatchesBare\(\s*ctx\.msg\s*\+\s*2\s*,\s*"([^"]+)"\s*\)')
SETTINGS_ANSWER = {
    "via on": "TG_DIRTY_NODE",
    "via off": "TG_DIRTY_NODE",
}


class Row:
    __slots__ = (
        "name", "flag", "sset", "and_mask", "or_mask", "post", "dirty",
        "opt", "guard", "lineno", "raw",
    )

    def __init__(self, name, flag, sset, and_mask, or_mask, post, dirty,
                 opt, guard, lineno, raw):
        self.name = name
        self.flag = flag
        self.sset = sset
        self.and_mask = and_mask
        self.or_mask = or_mask
        self.post = post
        self.dirty = dirty
        self.opt = opt
        self.guard = guard
        self.lineno = lineno
        self.raw = raw

    @property
    def bare(self) -> str:
        """The name with its leading '--' stripped, e.g. 'debug on'."""
        return self.name[2:] if self.name.startswith("--") else self.name

    @property
    def base(self) -> str:
        """The bare name with a trailing ' on' / ' off' stripped."""
        b = self.bare
        for suffix in (" on", " off"):
            if b.endswith(suffix):
                return b[: -len(suffix)]
        return b

    def where(self) -> str:
        loc = "line %d" % self.lineno
        return "%s (guard: %s)" % (loc, self.guard) if self.guard else loc


def _parse_int(text: str) -> int:
    return int(text.strip(), 0)


def extract_table_text(text: str) -> str:
    """The COMMAND_TOGGLES[] initializer, braces and #if guards included."""
    start = text.index(TABLE_START)
    end = text.index("\n};", start) + len("\n};")
    return text[start:end]


def parse_rows(table_text: str, start_lineno: int = 1) -> list[Row]:
    """Every row in the table, in source order, guard included.

    Rows are always single physical lines in this table (verified against
    the real file), so this is a line-by-line scan rather than a brace-aware
    parser. A `#if`/`#ifdef`/`#ifndef` ... `#endif` stack is tracked purely
    so each row can report which guard it lives under -- guards are NOT used
    to filter rows out: a row disabled on this board must still obey every
    invariant below, because it is live on some other board.
    """
    rows: list[Row] = []
    guard_stack: list[str] = []

    for i, line in enumerate(table_text.splitlines(), start=start_lineno):
        m = GUARD_OPEN_RE.match(line)
        if m:
            guard_stack.append(line.strip())
            continue
        m = GUARD_ELIF_RE.match(line)
        if m and guard_stack:
            guard_stack[-1] = line.strip()
            continue
        m = GUARD_END_RE.match(line)
        if m and guard_stack:
            guard_stack.pop()
            continue

        m = ROW_RE.match(line)
        if not m:
            continue

        name = m.group(1)
        fields = [p.strip() for p in m.group(2).split(",")]
        if len(fields) != 7:
            # Not a data row (e.g. it matched inside a comment) -- skip
            # rather than crash; the row-count check at the bottom of
            # main() will notice if this silently drops real rows.
            continue

        flag, sset, and_mask, or_mask, post, dirty, opt = fields
        rows.append(Row(
            name=name,
            flag=flag,
            sset=sset,
            and_mask=_parse_int(and_mask),
            or_mask=_parse_int(or_mask),
            post=post,
            dirty=dirty,
            opt=opt,
            guard=" && ".join(guard_stack),
            lineno=i,
            raw=line.strip(),
        ))

    return rows


def commands_matches(msg: str, command: str) -> bool:
    """Python mirror of commandMatches() in src/command_match.h.

    `command` ending in a space is the argument form (prefix match);
    otherwise the match must end exactly at end-of-string, a space, CR or
    LF. Both sides here are already "--"-stripped table names, so CR/LF
    never occur in practice -- kept for a literal, not approximate, mirror.
    """
    clen = len(command)
    if len(msg) < clen:
        return False
    if msg[:clen].lower() != command.lower():
        return False
    if clen > 0 and command[-1] == " ":
        return True
    tail = msg[clen:clen + 1]
    return tail in ("", " ", "\r", "\n")


# ---------------------------------------------------------------------------
# checks


def check_name_shape(rows: list[Row]) -> list[str]:
    out = []
    bares = {row.bare for row in rows}
    for row in rows:
        if not row.name.startswith("--"):
            out.append('%s: name %r does not start with "--"' % (row.where(), row.name))
            continue
        if NAME_RE.match(row.bare):
            continue
        m = STATE_RE.match(row.bare)
        if m and (m.group(1) + " on") in bares and (m.group(1) + " off") in bares:
            continue    # three-state switch, see check 1 in the docstring
        if True:
            out.append(
                '%s: name %r (bare %r) does not match "<lowercase tokens> (on|off)" '
                'and is no third state of a base that has both an on and an off row'
                % (row.where(), row.name, row.bare)
            )
    return out


def check_duplicates(rows: list[Row]) -> list[str]:
    seen: dict[str, Row] = {}
    out = []
    for row in rows:
        prior = seen.get(row.name)
        if prior is not None:
            out.append(
                "%s: duplicate name %r, first seen at %s"
                % (row.where(), row.name, prior.where())
            )
        else:
            seen[row.name] = row
    return out


def check_shadowing(rows: list[Row]) -> list[str]:
    out = []
    for i, a in enumerate(rows):
        for j, b in enumerate(rows):
            if i == j:
                continue
            if commands_matches(a.bare, b.bare):
                out.append(
                    "%s: name %r is shadowed by %r at %s under the D2-10 "
                    "exact-token rule"
                    % (a.where(), a.name, b.name, b.where())
                )
    return out


def check_table_overlap(rows: list[Row], commands_text: str) -> list[str]:
    out = []
    found = sites(commands_text)
    switches = {c.name: c.levels for c in sites("\n".join(
        line for row in rows for line in ([row.guard, row.raw, "#endif"] if row.guard else [row.raw])))}
    for row in rows:
        for c in found:
            if c.kind == "table" and c.name == row.bare and not exclusive(switches.get(row.bare, ()), c.levels):
                out.append(
                    '%s: %r also has a command table row {"%s", %s} -- the switch always wins, the '
                    "table row is dead" % (row.where(), row.name, row.bare, c.fn)
                )
    return out


def check_mask_register_pairing(rows: list[Row]) -> list[str]:
    out = []
    for row in rows:
        trivial = row.and_mask == TRIVIAL_AND and row.or_mask == TRIVIAL_OR
        if row.sset == "nullptr":
            if not trivial:
                out.append(
                    "%s: sset is nullptr but mask is non-trivial "
                    "(and=0x%08X or=0x%08X) -- discarded, no register to apply it to"
                    % (row.where(), row.and_mask, row.or_mask)
                )
        else:
            if trivial:
                out.append(
                    "%s: sset is %s but mask is the trivial no-op "
                    "(and=0xFFFFFFFF or=0x00000000) -- register with no mask"
                    % (row.where(), row.sset)
                )
    return out


def check_flag_true_needs_flag(rows: list[Row]) -> list[str]:
    out = []
    for row in rows:
        if TG_FLAG_TRUE.search(row.opt) and row.flag == "nullptr":
            out.append(
                "%s: TG_FLAG_TRUE set but flag is nullptr" % row.where()
            )
    return out


def check_phone_answer(rows: list[Row], require_pinned: bool) -> list[str]:
    out = []
    for row in rows:
        if TG_BLE_ECHO.search(row.opt) and row.dirty != "TG_DIRTY_NONE":
            out.append(
                "%s: TG_BLE_ECHO together with %s -- the phone gets the "
                "settings JSON and a stray text echo" % (row.where(), row.dirty)
            )
    by_name = {row.bare: row for row in rows}
    for name, dirty in sorted(SETTINGS_ANSWER.items()):
        row = by_name.get(name)
        if row is None:
            # Only the real table must carry the pinned rows; synthetic
            # self-test tables usually hold other rows.
            if require_pinned:
                out.append("'--%s': pinned phone answer, but no such row" % name)
            continue
        if row.dirty != dirty or TG_BLE_ECHO.search(row.opt) or TG_BRETURN.search(row.opt):
            out.append(
                "%s: must answer the phone with a settings JSON (%s, no "
                "TG_BLE_ECHO, no TG_BRETURN), has %s / %s" % (row.where(), dirty, row.dirty, row.opt)
            )
    return out


def check_breturn_fallthrough(rows: list[Row], commands_text: str) -> list[str]:
    """A TG_BRETURN switch must not go on to run a table row as well."""
    if dispatcher_ok(commands_text):
        return []   # commandAction() searches the rows only when no switch matched
    out = []
    bare = {n.lower() for n in ROW_BARE_RE.findall(commands_text)}
    names = sorted({c.name for c in sites(commands_text) if c.kind == "table"})
    for row in rows:
        if not TG_BRETURN.search(row.opt):
            continue
        for name in names:
            # A bare-status row only answers its own line: it catches a switch only
            # when the switch's whole text IS the row name.
            hit = row.bare.lower() == name.lower() if name.lower() in bare else commands_matches(row.bare, name)
            if hit:
                out.append(
                    "%s: TG_BRETURN lets %r run on into the command table, where the row "
                    "%r matches it too" % (row.where(), row.name, name)
                )
    return out


def check_pair_complementarity(rows: list[Row]) -> list[str]:
    """WARNING-only: see check 7 in the module docstring for why."""
    by_base: dict[str, dict[str, Row]] = {}
    for row in rows:
        b = row.bare
        if b.endswith(" on"):
            by_base.setdefault(row.base, {})["on"] = row
        elif b.endswith(" off"):
            by_base.setdefault(row.base, {})["off"] = row

    out = []
    for base, pair in sorted(by_base.items()):
        on, off = pair.get("on"), pair.get("off")
        if on is None or off is None:
            continue
        if on.sset == "nullptr" or off.sset == "nullptr":
            continue
        if on.sset != off.sset:
            continue
        ok = (off.and_mask & on.or_mask) == 0 and off.or_mask == 0
        if not ok:
            out.append(
                "%s / %s: '%s' pair is not bit-complementary "
                "(on.or_mask=0x%08X off.and_mask=0x%08X off.or_mask=0x%08X)"
                % (on.where(), off.where(), base, on.or_mask, off.and_mask, off.or_mask)
            )
    return out


def run_checks(table_text: str, commands_text: str, start_lineno: int = 1,
               require_pinned: bool = False):
    """Returns (rows, hard_failures, warnings)."""
    rows = parse_rows(table_text, start_lineno=start_lineno)
    hard = []
    hard += check_name_shape(rows)
    hard += check_duplicates(rows)
    hard += check_shadowing(rows)
    hard += check_table_overlap(rows, commands_text)
    hard += check_mask_register_pairing(rows)
    hard += check_flag_true_needs_flag(rows)
    hard += check_phone_answer(rows, require_pinned)
    hard += check_breturn_fallthrough(rows, commands_text)
    warnings = check_pair_complementarity(rows)
    return rows, hard, warnings


# ---------------------------------------------------------------------------
# self-test

GOOD_ROW_TMPL = (
    '    {{ "--{name}", {flag}, {sset}, {and_mask}, {or_mask}, nullptr, '
    "TG_DIRTY_NONE, {opt} }},\n"
)


def make_table(rows_text: str) -> str:
    return "const ToggleRow COMMAND_TOGGLES[] =\n{\n" + rows_text + "};\n"


def self_test() -> int:
    ok = True

    def expect(name: str, cond: bool) -> None:
        nonlocal ok
        print(("  ok  " if cond else "SELF-TEST FAIL: ") + name)
        ok = ok and cond

    def messages(table_text: str, commands_text: str = ""):
        _, hard, warn = run_checks(table_text, commands_text)
        return hard, warn

    clean_pair = (
        GOOD_ROW_TMPL.format(
            name="debug on", flag="&bDEBUG", sset="&meshcom_settings.node_sset",
            and_mask="0xFFFFFFFF", or_mask="0x0008", opt="TG_SAVE | TG_FLAG_TRUE",
        )
        + GOOD_ROW_TMPL.format(
            name="debug off", flag="&bDEBUG", sset="&meshcom_settings.node_sset",
            and_mask="0xFFFFFFF7", or_mask="0x00000000", opt="TG_SAVE",
        )
    )

    # -- a clean table passes every check ------------------------------
    hard, warn = messages(make_table(clean_pair))
    expect("a clean on/off pair has no hard failures", hard == [])
    expect("a clean on/off pair has no complementarity warning", warn == [])

    # -- check 1: name shape --------------------------------------------
    bad_name = GOOD_ROW_TMPL.format(
        name="Debug on", flag="&bDEBUG", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(bad_name))
    expect("uppercase name is reported", any("Debug on" in h for h in hard))

    no_on_off = GOOD_ROW_TMPL.format(
        name="debug toggle", flag="&bDEBUG", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(no_on_off))
    expect("a name not ending in on/off is reported", any("debug toggle" in h for h in hard))

    # -- check 2: duplicates ---------------------------------------------
    dup = GOOD_ROW_TMPL.format(
        name="debug on", flag="&bDEBUG", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
    ) * 2
    hard, _ = messages(make_table(dup))
    expect("a duplicate row name is reported", any("duplicate name" in h for h in hard))

    # -- check 3: shadowing (argument-form row swallowing another) ------
    shadow = (
        GOOD_ROW_TMPL.format(
            name="setlog ", flag="nullptr", sset="nullptr",
            and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="0",
        )
        + GOOD_ROW_TMPL.format(
            name="setlog on", flag="&bDisplayLog", sset="nullptr",
            and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
        )
    )
    hard, _ = messages(make_table(shadow))
    expect("an argument-form row shadowing a later on/off row is reported",
           any("shadowed" in h for h in hard))
    # ("setlog " itself does not satisfy NAME_RE, so this table also trips
    # check 1 -- that is fine, both are real defects in this synthetic row.)

    # -- check 4: switch and table row -------------------------------------
    overlap_table = make_table(GOOD_ROW_TMPL.format(
        name="gateway on", flag="&bGATEWAY", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
    ))
    hard, _ = messages(overlap_table, '    {"gateway on", cmdGatewayOn},\n')
    expect("a name that also has a command table row is reported",
           any("table row is dead" in h for h in hard))

    hard, _ = messages(overlap_table, '    {"gateway off", cmdGatewayOff},\n')
    expect("a table row for a DIFFERENT name does not false-positive",
           not any("table row is dead" in h for h in hard))
    guarded_row = '#if !defined(ESP32)\n    {"gateway on", cmdNo},\n#endif\n'
    hard, _ = messages(overlap_table, guarded_row)
    expect("an unguarded switch next to a guarded row of the same name is reported",
           any("table row is dead" in h for h in hard))
    guarded_switch = make_table("#if defined(ESP32)\n" + GOOD_ROW_TMPL.format(
        name="gateway on", flag="&bGATEWAY", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE") + "#endif\n")
    hard, _ = messages(guarded_switch, guarded_row)
    expect("a switch and a row that no build holds together are not reported",
           not any("table row is dead" in h for h in hard))

    # -- check 5: mask/register pairing -----------------------------------
    mask_no_register = GOOD_ROW_TMPL.format(
        name="foo on", flag="&bFOO", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x0001", opt="TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(mask_no_register))
    expect("a non-trivial mask with sset=nullptr is reported",
           any("discarded, no register" in h for h in hard))

    register_no_mask = GOOD_ROW_TMPL.format(
        name="foo on", flag="&bFOO", sset="&meshcom_settings.node_sset",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(register_no_mask))
    expect("a real register with a trivial no-op mask is reported",
           any("register with no mask" in h for h in hard))

    # -- check 6: TG_FLAG_TRUE needs a flag ---------------------------------
    flag_true_null = GOOD_ROW_TMPL.format(
        name="foo on", flag="nullptr", sset="&meshcom_settings.node_sset",
        and_mask="0xFFFFFFFF", or_mask="0x0001", opt="TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(flag_true_null))
    expect("TG_FLAG_TRUE with flag=nullptr is reported",
           any("TG_FLAG_TRUE set but flag is nullptr" in h for h in hard))

    # -- check 7: pair complementarity (warnings only) ----------------------
    broken_pair = (
        GOOD_ROW_TMPL.format(
            name="foo on", flag="&bFOO", sset="&meshcom_settings.node_sset",
            and_mask="0xFFFFFFFF", or_mask="0x0001", opt="TG_FLAG_TRUE",
        )
        + GOOD_ROW_TMPL.format(
            name="foo off", flag="&bFOO", sset="&meshcom_settings.node_sset",
            and_mask="0xFFFFFFFD", or_mask="0x00000000", opt="0",
        )
    )
    hard, warn = messages(make_table(broken_pair))
    expect("a non-complementary on/off pair is a WARNING, not a hard failure",
           hard == [] and any("not bit-complementary" in w for w in warn))

    # 'mesh' is the one pair that DOES trip the check (off.or_mask != 0);
    # it must WARN, never silently pass and never hard-fail.
    mesh_pair = (
        GOOD_ROW_TMPL.format(
            name="mesh on", flag="&bMESH", sset="&meshcom_settings.node_sset2",
            and_mask="0xFFFFFFDF", or_mask="0x00000000", opt="TG_SAVE | TG_FLAG_TRUE",
        )
        + GOOD_ROW_TMPL.format(
            name="mesh off", flag="&bMESH", sset="&meshcom_settings.node_sset2",
            and_mask="0xFFFFFFFF", or_mask="0x0020", opt="TG_SAVE",
        )
    )
    hard, warn = messages(make_table(mesh_pair))
    expect("the documented 'mesh on/off' inversion warns and does not hard-fail",
           hard == [] and any("mesh" in w for w in warn))

    button_pair = (
        GOOD_ROW_TMPL.format(
            name="button on", flag="&bButtonCheck", sset="&meshcom_settings.node_sset",
            and_mask="0xFFFFFFFF", or_mask="0x0010", opt="TG_SAVE | TG_FLAG_TRUE",
        )
        + GOOD_ROW_TMPL.format(
            name="button off", flag="&bButtonCheck", sset="&meshcom_settings.node_sset",
            and_mask="0x7FEF", or_mask="0x00000000", opt="TG_SAVE",
        )
    )
    hard, warn = messages(make_table(button_pair))
    expect("the documented 'button off' second-bit AND-mask clears the target "
           "bit too, so it passes cleanly with no hard failure and no warning",
           hard == [] and warn == [])

    # -- check 1: three-state exception ------------------------------------
    def row(name, opt="TG_SAVE"):
        return GOOD_ROW_TMPL.format(name=name, flag="&bFOO", sset="nullptr",
                                    and_mask="0xFFFFFFFF", or_mask="0x00000000", opt=opt)
    tri = row("foo on", "TG_FLAG_TRUE") + row("foo off") + row("foo count", "TG_FLAG_TRUE")
    hard, _ = messages(make_table(tri))
    expect("a third state next to on and off rows passes check 1",
           not any("does not match" in h for h in hard))
    lone = row("foo count", "TG_FLAG_TRUE")
    hard, _ = messages(make_table(lone))
    expect("a lone third-state word without on/off rows fails check 1",
           any("foo count" in h and "does not match" in h for h in hard))
    half = row("foo on", "TG_FLAG_TRUE") + row("foo auto")
    hard, _ = messages(make_table(half))
    expect("a third state with only an on row fails check 1",
           any("foo auto" in h for h in hard))
    argform = row("foo on", "TG_FLAG_TRUE") + row("foo off") + row("foo ")
    hard, _ = messages(make_table(argform))
    expect("an argument form next to on/off rows still fails check 1",
           any("'foo '" in h and "does not match" in h for h in hard))
    # -- check 8: phone answer ----------------------------------------------
    def via_rows(dirty: str, opt_on: str, opt_off: str) -> str:
        return (
            '    { "--via on", &bVIA, &meshcom_settings.node_sset2, 0xFFFFFFFF, '
            '0x4000, nullptr, %s, %s },\n' % (dirty, opt_on)
            + '    { "--via off", &bVIA, &meshcom_settings.node_sset2, 0xFFFFBFFF, '
            '0x00000000, nullptr, %s, %s },\n' % (dirty, opt_off)
        )

    good_via = via_rows("TG_DIRTY_NODE", "TG_SAVE | TG_FLAG_TRUE", "TG_SAVE")
    hard, _ = messages(make_table(good_via))
    expect("'--via on/off' answering with the node-settings JSON passes",
           not any("phone" in h or "JSON" in h for h in hard))

    # The pre-merge rows: text echo instead of SN + SN1.
    old_via = via_rows("TG_DIRTY_NONE", "TG_SAVE | TG_FLAG_TRUE | TG_BLE_ECHO",
                       "TG_SAVE | TG_BLE_ECHO")
    hard, _ = messages(make_table(old_via))
    expect("'--via on/off' with a text echo instead of the JSON is reported",
           sum("must answer the phone" in h for h in hard) == 2)

    # The first merge fix: JSON answer, but through TG_BRETURN (check 9's bug).
    breturn_via = via_rows("TG_DIRTY_NODE", "TG_SAVE | TG_BRETURN | TG_FLAG_TRUE",
                           "TG_SAVE | TG_BRETURN")
    hard, _ = messages(make_table(breturn_via))
    expect("'--via on/off' with TG_BRETURN is reported",
           sum("must answer the phone" in h for h in hard) == 2)

    # -- check 9: TG_BRETURN a switch must not run a row --------------------
    table = '    {"via ", cmdVia},\n'
    hard, _ = messages(make_table(breturn_via), table)
    expect("without the dispatch gate, a TG_BRETURN switch caught by an argument row is reported",
           sum("run on into the command table" in h for h in hard) == 2)
    hard, _ = messages(make_table(good_via), table)
    expect("the same switches without TG_BRETURN are not reported by check 9",
           not any("run on into the command table" in h for h in hard))
    dispatcher = texts()[0]
    hard, _ = messages(make_table(breturn_via), dispatcher + table)
    expect("behind the real dispatcher no switch runs on into a row",
           not any("run on into the command table" in h for h in hard))
    ungated = dispatcher.replace("if(!cmdRunToggle(ctx, end))", "cmdRunToggle(ctx, end);")
    hard, _ = messages(make_table(breturn_via), ungated + table)
    expect("a dispatcher that searches the rows after a switch is reported",
           ungated != dispatcher and sum("run on into the command table" in h for h in hard) == 2)
    gw = GOOD_ROW_TMPL.format(
        name="gateway on", flag="&bGATEWAY", sset="&meshcom_settings.node_sset",
        and_mask="0xFFFFFFFF", or_mask="0x1000", opt="TG_SAVE | TG_BRETURN | TG_FLAG_TRUE",
    )
    hard, _ = messages(make_table(gw), table + '    {"gateway pos", cmdGatewayPos},\n')
    expect("a row that is a different command does not trip check 9",
           not any("run on into the command table" in h for h in hard))
    # #1288: the status row. A plain "aprswx" row next to TG_BRETURN switches fails,
    # one whose handler checks commandMatchesBare does not (it only answers the bare line).
    aw = lambda opt, nm: GOOD_ROW_TMPL.format(
        name=nm, flag="&bAPRSWX", sset="&meshcom_settings.node_aprswx",
        and_mask="0xFFFFFFFF", or_mask="0x0001", opt=opt)
    aw_rows = aw("TG_SAVE | TG_BRETURN | TG_FLAG_TRUE", "aprswx on")
    status = '    {"aprswx", cmdAprswx},\n'
    hard, _ = messages(make_table(aw_rows), status)
    expect("#1288: a plain status row 'aprswx' next to a TG_BRETURN switch is reported",
           any("run on into the command table" in h for h in hard))
    hard, _ = messages(make_table(aw_rows), status + 'if(!commandMatchesBare(ctx.msg+2, "aprswx"))\n')
    expect("#1288: a bare 'aprswx' status row is not reported",
           not any("run on into the command table" in h for h in hard))
    hard, _ = messages(make_table(aw_rows), '    {"aprswx on", cmdX},\nif(commandMatchesBare(ctx.msg+2, "aprswx on"))\n')
    expect("#1288: a bare row equal to the switch's own text is still reported",
           any("run on into the command table" in h for h in hard))
    # A bare exact-token row DOES catch "gateway on" (a space ends the token).
    hard, _ = messages(make_table(gw), '    {"gateway", cmdGateway},\n')
    expect("an exact-token row with the switch's base name trips check 9",
           any("run on into the command table" in h for h in hard))

    both = GOOD_ROW_TMPL.replace("TG_DIRTY_NONE", "TG_DIRTY_NODE").format(
        name="foo on", flag="&bFOO", sset="nullptr",
        and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE | TG_BLE_ECHO",
    )
    hard, _ = messages(make_table(both))
    expect("TG_BLE_ECHO together with a settings dirty class is reported",
           any("stray text echo" in h for h in hard))

    expect("the real-table mode reports missing pinned '--via' rows",
           any("no such row" in h
               for h in check_phone_answer(parse_rows(make_table(clean_pair)), True)))
    expect("the synthetic-table mode does not require the pinned rows",
           check_phone_answer(parse_rows(make_table(clean_pair)), False) == [])

    # -- guards are recorded but never used to skip rows --------------------
    guarded = (
        "#if defined(ENABLE_FOO)\n"
        + GOOD_ROW_TMPL.format(
            name="Debug on", flag="&bDEBUG", sset="nullptr",
            and_mask="0xFFFFFFFF", or_mask="0x00000000", opt="TG_FLAG_TRUE",
        )
        + "#endif\n"
    )
    rows, hard, _ = run_checks(make_table(guarded), "")
    expect("a row inside a disabled #if guard is still checked",
           len(rows) == 1 and any("Debug on" in h for h in hard))
    expect("the row records its guard for reporting",
           rows[0].guard == "#if defined(ENABLE_FOO)")

    # -- the real tree ------------------------------------------------------
    real_text = command_source.source()
    real_table = extract_table_text(TOGGLES.read_text())
    real_rows, real_hard, real_warn = run_checks(real_table, real_text,
                                                 require_pinned=True)
    expect(
        "the real tree has 92 rows and no hard failures (%d rows, %d hard, %d warn)"
        % (len(real_rows), len(real_hard), len(real_warn)),
        len(real_rows) == 92 and real_hard == [] and dispatcher_ok(texts()[0]),   # 92 since --applinkdebug on/off (APPLINK-LOG-01); 90 since --msgwake on/off (T114-DARK-01); 88 since --aprswx (#1269)
    )
    if real_hard:
        for h in real_hard:
            print("    " + h)

    return 0 if ok else 1


def main(argv: list[str]) -> int:
    if "--self-test" in argv:
        return self_test()

    text = TOGGLES.read_text()
    table_text = extract_table_text(text)
    start_lineno = text.count("\n", 0, text.index(TABLE_START)) + 1
    rows, hard, warnings = run_checks(table_text, command_source.source(), start_lineno=start_lineno,
                                      require_pinned=True)
    if not dispatcher_ok(texts()[0]):
        hard.append("commandAction() no longer searches the switches first and the rows only when none matched")

    if warnings:
        print("toggle table lint: %d pair-complementarity warning(s) "
              "(expected -- see this file's docstring, check 7):" % len(warnings))
        for w in warnings:
            print("  WARN  " + w)

    if hard:
        print("toggle table lint: %d hard failure(s) in COMMAND_TOGGLES[]:" % len(hard))
        for h in hard:
            print("  FAIL  " + h)
        return 1

    print("toggle table lint: %d row(s) checked, 0 hard failures, "
          "%d warning(s)" % (len(rows), len(warnings)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
