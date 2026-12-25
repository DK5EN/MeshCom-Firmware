#!/usr/bin/env python3
"""Compare two EXTUDP captures of the same node, before and after a change.

Like `ble_golden.py --compare` and `compare_udp.py`: the surface carries live
traffic that never repeats, so a raw diff says "differs" on a firmware that did
not change.

**What is comparable: node-originated `msg` datagrams.** Those are the node's
responses to the corpus, one per accepted entry, deterministic in destination,
body and order.

**What is not:**

| Class                          | Why it cannot be compared                           |
| ------------------------------ | --------------------------------------------------- |
| `"src_type":"lora"`            | frames heard on the air and forwarded; live traffic |
| node `"type":"pos"` / `"tele"` | periodic beacons on their own timers                |
| the `{NNN` suffix on a body    | the node's outgoing message counter                 |
| `msg_id` itself                | reassigned per capture by `normalize.py` over every |
|                                | frame in the file, the live ones included           |

`"type":"ack"` lines arrive asynchronously, so only their number is compared.

**Whole payload.** With a `--record` capture (`extudp_peer.py --record`, the
`extudp-received.jsonl` sibling) the full JSON of each response is compared, and
datagrams from another source than the node under test (the one that sent the
most) are dropped first: several nodes can deliver into the same host port.
Without the sibling that filter is skipped with a note, and a line that does not
parse as a whole JSON object is compared on `dst`/`msg` only, also with a note.

  python3 test/golden/compare_extudp.py <before>/extudp <after>/extudp
  python3 test/golden/compare_extudp.py --self-test

Exit 0 when the corpus responses match, 1 otherwise.
"""
import argparse
import json
import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

COUNTER = re.compile(r"\{\d+$")

_ACK_LINE = re.compile(r'"type":"ack"')

# normalize.py substitutes some JSON values with bare `<TOKEN>` text -- e.g.
# `"rssi":<RF>` -- which reads fine to a human but is not valid JSON (a bare
# `<` is not a legal value). Every committed golden already looks like this,
# so the whole-payload comparison below would fail to parse EVERY normalized
# record without this: quoting the token first lets it parse as the string
# "<RF>", which both sides of any comparison carry identically (they went
# through the same normalizer), so no real difference is hidden by doing so.
_BARE_PLACEHOLDER = re.compile(r"(?<=[:,\[])<([A-Za-z0-9]+)>(?=[,\]}])")


def _mask_counter(body: str) -> str:
    return COUNTER.sub("{<CNT>", body)


def _extract_object(line: str) -> Optional[Dict[str, Any]]:
    """The JSON object embedded in one captured line, or None if incomplete.

    A line carries a non-JSON prefix (time, source address, byte count) and may
    be cut off mid-object. `json.JSONDecoder.raw_decode` either finds one
    complete object starting at the first `{`, or it does not.
    """
    quoted = _BARE_PLACEHOLDER.sub(r'"<\1>"', line)
    start = quoted.find("{")
    if start == -1:
        return None
    try:
        obj, _ = json.JSONDecoder().raw_decode(quoted, start)
    except ValueError:
        return None
    return obj if isinstance(obj, dict) else None


def _check_ack_lines(a_text: str, b_text: str) -> List[str]:
    """Both captures must hold the same number of `"type":"ack"` lines.

    Read from the raw capture text: an ack line carries no `"src_type"`, so it
    is never among the `msg` records.
    """
    a_count, b_count = (len(_ACK_LINE.findall(t)) for t in (a_text, b_text))
    if a_count == b_count:
        return []
    return [f"ack line count differs: {a_count} vs {b_count}"]


def _prepare(obj: Dict[str, Any]) -> Dict[str, Any]:
    """`obj` with the always-volatile fields normalized out (see docstring)."""
    out = dict(obj)
    out.pop("msg_id", None)
    if isinstance(out.get("msg"), str):
        out["msg"] = _mask_counter(out["msg"])
    return out


@dataclass
class Rec:
    """One node `msg` datagram, at whatever fidelity the capture allows.

    `dst`/`body` are always present. `obj` is the full
    payload, msg_id-stripped and counter-masked, when the line parsed whole;
    None when it did not (a truncated line) -- callers must
    skip the whole-payload check for that record, not fail it.
    """

    dst: str
    body: str
    obj: Optional[Dict[str, Any]]


def _record_from_line(line: str) -> Optional[Rec]:
    if '"src_type":"node"' not in line or '"type":"msg"' not in line:
        return None
    dst = re.search(r'"dst":"([^"]*)"', line)
    body = re.search(r'"msg":"([^"]*)"', line)
    masked_body = _mask_counter(body.group(1)) if body else ""
    obj = _extract_object(line)
    return Rec(dst.group(1) if dst else "?", masked_body,
               _prepare(obj) if obj is not None else None)


def _records_from_text(path: Path) -> List[Rec]:
    """The node's own `msg` datagrams, in order, from a console-style capture."""
    out: List[Rec] = []
    for line in path.read_text().splitlines():
        rec = _record_from_line(line)
        if rec is not None:
            out.append(rec)
    return out


def _records_from_jsonl(path: Path) -> Tuple[List[Rec], int]:
    """The same, from a `--record` capture: complete lines, foreign-filtered.

    Returns (records, foreign_count). The address that sent the most datagrams
    is the node under test; the others are dropped.
    """
    entries: List[Dict[str, Any]] = []
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        try:
            entries.append(json.loads(line))
        except ValueError:
            continue

    counts: Dict[str, int] = {}
    for e in entries:
        counts[e.get("addr", "?")] = counts.get(e.get("addr", "?"), 0) + 1
    primary = max(counts, key=lambda a: counts[a]) if counts else None
    foreign = sum(1 for e in entries if e.get("addr") != primary)

    out: List[Rec] = []
    for e in entries:
        if e.get("addr") != primary:
            continue
        rec = _record_from_line(e.get("text", ""))
        if rec is not None:
            out.append(rec)
    return out, foreign


def load_records(txt_path: Path) -> Tuple[List[Rec], Optional[int]]:
    """Records for one capture dir, preferring a `--record` JSONL sibling.

    Returns (records, foreign_count). foreign_count is None when there is no
    sibling, so datagrams from other nodes could not be told apart.
    """
    jsonl = txt_path.with_suffix(".jsonl")
    if jsonl.exists():
        return _records_from_jsonl(jsonl)
    return _records_from_text(txt_path), None


def volatile_counts(path: Path) -> Tuple[int, int]:
    text = path.read_text()
    lora = text.count('"src_type":"lora"')
    beacons = sum(1 for l in text.splitlines()
                  if '"src_type":"node"' in l
                  and ('"type":"pos"' in l or '"type":"tele"' in l))
    return lora, beacons


def compare(a_dir: Path, b_dir: Path) -> List[str]:
    a_f, b_f = a_dir / "extudp-received.txt", b_dir / "extudp-received.txt"
    for p in (a_f, b_f):
        if not p.exists():
            return [f"missing capture: {p}"]

    a, a_foreign = load_records(a_f)
    b, b_foreign = load_records(b_f)
    problems: List[str] = []

    if len(a) != len(b):
        problems.append(
            f"corpus response count differs: {len(a)} vs {len(b)}")

    skipped = 0
    for i, (x, y) in enumerate(zip(a, b)):
        if (x.dst, x.body) != (y.dst, y.body):
            problems.append(
                f"corpus response {i} differs:\n"
                f"    A dst={x.dst!r} msg={x.body!r}\n"
                f"    B dst={y.dst!r} msg={y.body!r}")
        elif x.obj is None or y.obj is None:
            skipped += 1
        elif x.obj != y.obj:
            problems.append(
                f"corpus response {i} matches on dst/msg but differs "
                f"elsewhere in the payload:\n"
                f"    A {x.obj!r}\n"
                f"    B {y.obj!r}")
        if len(problems) >= 6:
            problems.append("    (further differences not listed)")
            break

    al, ab = volatile_counts(a_f)
    bl, bb = volatile_counts(b_f)
    print(f"A {len(a)} corpus responses, {al} relayed, {ab} beacons")
    print(f"B {len(b)} corpus responses, {bl} relayed, {bb} beacons")
    if (al, ab) != (bl, bb):
        print("note: relayed/beacon counts differ -- not a failure, both are "
              "live traffic and timers")

    problems.extend(_check_ack_lines(a_f.read_text(), b_f.read_text()))

    if skipped:
        print(f"note: {skipped} response(s) matched on dst/msg but could not "
              f"be checked further -- the line is cut off before "
              f"the closing brace")
    if not problems:
        print(f"corpus responses identical ({len(a)})")

    for name, foreign in (("A", a_foreign), ("B", b_foreign)):
        if foreign is None:
            print(f"note: {name} has no --record capture alongside it -- "
                  f"datagrams of other nodes cannot be told apart")
        elif foreign:
            print(f"note: {name} filtered {foreign} datagram(s) from a "
                  f"source other than the node under test before any "
                  f"comparison ran -- shared EXTUDP port, not a "
                  f"firmware difference")

    # check what the node actually emitted, never the corpus text
    for name, recs in (("A", a), ("B", b)):
        star = [r for r in recs if r.dst == "*"]
        if star:
            problems.append(
                f"BROADCAST in {name}: {len(star)} response(s) addressed to "
                f"'*' -- bench traffic goes to group 9/9999 or a direct "
                f"contact, never '*'")
    return problems


def self_test() -> int:
    import tempfile
    ok = True
    node = lambda t, dst, msg, extra="": (
        f'<ADDR>  150 {{"src_type":"node","type":"{t}",'
        f'"src":"DK5EN-92","dst":"{dst}","msg":"{msg}"{extra}}}')
    lora = ('<ADDR>  152 {"src_type":"lora","type":"msg",'
            '"src":"DK5EN-92,DK5EN-98","dst":"9999","msg":"an alle"}')
    beacon = ('<ADDR>  258 {"src_type":"node","type":"pos",'
              '"src":"DK5EN-92","msg":""}')

    base = "\n".join([node("msg", "DK5EN-1", "Test 1 2 3{674"),
                      node("msg", "9999", "an alle"), beacon, lora]) + "\n"
    # same responses, different live traffic and no beacon: must pass
    quiet = "\n".join([node("msg", "DK5EN-1", "Test 1 2 3{881"),
                       node("msg", "9999", "an alle")]) + "\n"
    # a response body changed: must fail
    changed = base.replace('"an alle"', '"etwas anderes"')
    # a response missing: must fail
    missing = "\n".join([node("msg", "DK5EN-1", "Test 1 2 3{674"), lora]) + "\n"
    # a broadcast: must fail
    broadcast = base.replace('"dst":"9999"', '"dst":"*"')

    # same dst/msg, but B's line is cut mid-object: must still pass
    full_line = node("msg", "DK5EN-1", "Test 1 2 3{674")
    cut_at = full_line.index('"msg":"Test 1 2 3{674"') + len('"msg":"Test 1 2 3{674"')
    truncated_line = full_line[:cut_at]   # no msg_id/firmware/closing brace
    truncated = "\n".join([truncated_line, node("msg", "9999", "an alle")]) + "\n"

    # dst/msg identical, fw_sub differs: must fail
    fw_t = node("msg", "DK5EN-1", "Test 1 2 3{674", extra=',"fw_sub":"t"')
    fw_s = node("msg", "DK5EN-1", "Test 1 2 3{674", extra=',"fw_sub":"s"')
    field_base = "\n".join([fw_t, node("msg", "9999", "an alle")]) + "\n"
    field_diff = "\n".join([fw_s, node("msg", "9999", "an alle")]) + "\n"

    with tempfile.TemporaryDirectory() as d:
        def mk(name, text):
            p = Path(d) / name
            p.mkdir()
            (p / "extudp-received.txt").write_text(text)
            return p

        def mk_jsonl(name, txt_text, jsonl_entries):
            p = mk(name, txt_text)
            lines = [json.dumps(e) for e in jsonl_entries]
            (p / "extudp-received.jsonl").write_text(
                "\n".join(lines) + ("\n" if lines else ""))
            return p

        a = mk("a", base)
        for name, text, want_ok in (("quiet-run", quiet, True),
                                    ("changed-body", changed, False),
                                    ("missing-response", missing, False),
                                    ("broadcast", broadcast, False)):
            problems = compare(a, mk(name, text))
            good = (not problems) if want_ok else bool(problems)
            print(f"  {'ok ' if good else 'FAIL'} {name}: {len(problems)} "
                  f"problem(s), expected {'none' if want_ok else 'some'}")
            ok = ok and good

        # truncated-vs-full must not produce a false difference
        problems = compare(mk("trunc-a", base), mk("trunc-b", truncated))
        good = not problems
        print(f"  {'ok ' if good else 'FAIL'} truncated-vs-full: "
              f"{len(problems)} problem(s), expected none")
        ok = ok and good

        # widened whole-payload comparison must catch a field that
        # dst/msg alone would have missed
        problems = compare(mk("field-a", field_base), mk("field-b", field_diff))
        good = bool(problems)
        print(f"  {'ok ' if good else 'FAIL'} widened-field-diff: "
              f"{len(problems)} problem(s), expected some")
        ok = ok and good

        # a --record sibling lets compare() detect and drop a foreign
        # node's datagrams -- including one addressed to "*", which would
        # otherwise trip the BROADCAST guard for traffic that was never ours
        clean_entries = [
            {"addr": "10.0.0.5", "text": node("msg", "DK5EN-1", "Test 1 2 3{674")},
            {"addr": "10.0.0.5", "text": node("msg", "9999", "an alle")},
        ]
        contaminated_entries = clean_entries + [
            {"addr": "10.0.0.9", "text": node("msg", "OTHER-1", "fremd{1")},
            {"addr": "10.0.0.9", "text": node("msg", "*", "fremd broadcast{2")},
        ]
        clean = mk_jsonl("clean", base, clean_entries)
        contaminated = mk_jsonl("contaminated", base, contaminated_entries)
        problems = compare(clean, contaminated)
        good = not problems
        print(f"  {'ok ' if good else 'FAIL'} foreign-datagrams: "
              f"{len(problems)} problem(s), expected none (foreign traffic "
              f"filtered before comparison)")
        ok = ok and good

        # ack lines: the count must match, in both directions
        ack = '<ADDR>   90 {"type":"ack","msg_id":"1A2B3C4D","status":1,"via":"lora"}'
        with_ack = base + ack + "\n"
        for name, left, right, want_ok in (("ack-same-on-both", with_ack, with_ack, True),
                                           ("ack-extra", base, with_ack, False),
                                           ("ack-missing", with_ack, base, False)):
            problems = compare(mk(name + "-a", left), mk(name + "-b", right))
            good = (not problems) if want_ok else bool(problems)
            print(f"  {'ok ' if good else 'FAIL'} {name}: {len(problems)} "
                  f"problem(s), expected {'none' if want_ok else 'some'}")
            ok = ok and good

    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a", nargs="?", type=Path)
    ap.add_argument("b", nargs="?", type=Path)
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()

    if args.self_test:
        return self_test()
    if not args.a or not args.b:
        ap.error("need two capture directories, or --self-test")

    problems = compare(args.a, args.b)
    for p in problems:
        print(f"DIFFERENCE {p}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
