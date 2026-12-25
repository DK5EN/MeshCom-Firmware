#!/usr/bin/env python3
"""MC5-FORMAT-01 bench: long text, EMCOM queue order, remote management (type 24) and further position values.

Blocks (--block, `all` runs them in this order):
  long       2, 3 and 5 part texts (umlauts, emoji) and one `[EMCOM] ` text, from each node in turn to group 9999;
             one receiver listens for MeshCom 5, one for MeshCom 4, the fourth node stays plain (listen 4)
  longrelay  the same with one relay in between (--mesh on for the relay only)
  longdm     a 3 part direct message to an own node: every part is ACKed
  gap        `(1/3) aaa `, a short text, `(3/3) ccc` as three separate messages: all arrive unchanged
  emcom      6 ordinary texts, then `[EMCOM!] ` and `[EMCOM] ` as fast as the web allows: TX order; then 6 EMCOM
             texts from another node: `[EMC];cap` at the 6th, which is still sent (14 messages in all)
  rm         `status` and `txq` as remote management to own nodes (password from MC_PW_<CALL> in .env): the copy
             on air has type 24 and the reply reaches the sender
  pos        every node gets a known set of sensor values over the console (`--inject sens`, INSTRUMENT builds) and sends
             one position (`--sendpos`) per phase (classic frame, builder frame, zeros); every value is compared with what
             the receivers got: the MeshCom 4 tag in the text, the MeshCom 5 field or further value (PASS/PARTIAL/FAIL per
             value); the injection is switched off again and `--posvalues` restored at the end

Receivers are judged from the message page (`/?getmessages`, pieces joined by the JOIN RULE of src/long_text.h)
and from the console capture. Missing parts are counted (PARTIAL), a wrong byte, order or marker is a FAIL.

Traffic: group 9999 or a direct message to an own bench node (DK5EN-1, -14, -90, -92), checked in check_dest().
Needs MC5_ENABLED + INSTRUMENT builds (the `pos` block also `--inject sens`). All settings are restored, also after an error; the gateway role stays off
during the run. TX power is checked by the identity guard (at most 2 dBm).

Usage: mc5_format.py --label F1 --block long --esp DK5EN-1=HOST --esp DK5EN-14=HOST --esp DK5EN-92=HOST \\
           --rak-port PORT --rak-host HOST [--spacing 12] [--sync 56] [--out DIR]
       mc5_format.py --estimate [--block B] | --analyse DIR | --self-test
Exit 0 = run done, no FAIL; 1 = refused, failed or a FAIL verdict.
"""

from __future__ import annotations

import argparse
import html
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import NamedTuple

from mc5_mesh import _DMACK, GROUP, OWN, RAK, TB, TD, V3
from mc5_piggyback import _MC5_RX
from syncword_ab import (
    DEFAULT_OUT,
    NODE_OF,
    RAK_CALL,
    Capture,
    NetCapture,
    SerialCapture,
    ask,
    load_logs,
)

BLOCKS = ("long", "longrelay", "longdm", "gap", "emcom", "rm", "pos")
GET_MAX = 700  # encoded bytes of a text that still goes as GET (the request line holds 1023)
Lines = list[tuple[float, str]]


# ---------------------------------------------------------------- traffic guard and send


def check_dest(dest: str) -> str:
    """The one place that decides where a test message may go: group 9999 or an own bench node."""
    if dest != GROUP and dest not in OWN:
        raise ValueError(f"refused: destination {dest!r}")
    return dest


def send_text(host: str, dest: str, text: str, timeout: float = 20.0) -> str:
    """GET /?sendmessage for a short text, POST /sendmessage (body `&tocall=..&message=..`) for a long one."""
    check_dest(dest)
    if not text:
        raise ValueError("refused: empty text")
    q = f"&tocall={urllib.parse.quote(dest)}&message={urllib.parse.quote(text)}"
    if len(q) <= GET_MAX:
        req = urllib.request.Request(f"http://{host}/?sendmessage{q}", headers={"X-MC": "1"})
    else:
        req = urllib.request.Request(
            f"http://{host}/sendmessage",
            data=q.encode(),
            headers={"X-MC": "1", "Content-Type": "application/x-www-form-urlencoded"},
            method="POST",
        )
    with urllib.request.urlopen(req, timeout=timeout) as r:
        body = r.read(300).decode("utf-8", "replace")
    return "ok" if "sendmessage ok" in body else body.strip()[:80]


def fetch(url: str, timeout: float = 20.0) -> str:
    req = urllib.request.Request(url, headers={"X-MC": "1"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read(400_000).decode("utf-8", "replace")


# ---------------------------------------------------------------- test texts


def make_text(tag: str, nbytes: int, emcom: str = "") -> str:
    """Text of about nbytes with umlauts and an emoji; a stamp `<tag.k>` every few words keeps pieces unique."""
    words = [
        "Grüße",
        "aus",
        "dem",
        "Büro",
        "Öl",
        "Äpfel",
        "ß-Test",
        "😀",
        "wetter",
        "gut",
        "und",
        "kalt",
    ]
    out = f"{emcom}{tag} "
    k = 0
    while len(out.encode()) < nbytes:
        k += 1
        out += f"<{tag}.{k:02d}> " + " ".join(words[(k + j) % len(words)] for j in range(3)) + " "
    return out.rstrip()


LONG_TEXTS = (("2p", 190, ""), ("3p", 330, ""), ("5p", 560, ""), ("3pE", 330, "[EMCOM] "))
PART_COUNT = {"2p": 2, "3p": 3, "5p": 5, "3pE": 3}


# ---------------------------------------------------------------- parsing


class Msg(NamedTuple):
    id: int
    src: str
    to: str
    text: str
    ts: float = 0.0


_PAGE = re.compile(
    r'<div class="message message-(?:send|received)" data-id="(\d+)" data-dst="[^"]*" data-src="([^"]*)"'
    r' data-to="([^"]*)" data-ts="\d+"><div>.*?<p class="font-normal">(.*?)</p></div></div>',
    re.S,
)
_CAP_RX = re.compile(
    r"\[LOG\]\s+\d+\s+\S\s+x([0-9A-F]{8})\s+H\d\d\s.*?\s([A-Z0-9]+-\d+)((?:,[A-Z0-9-]+)*)>([^:\s]+):(.*) HW:\d+"
)
_CAP_TX = re.compile(
    r"TX-LoRa\s+\d+\s+\S\s+x([0-9A-F]{8})\s.*?\s([A-Z0-9]+-\d+)(?:,[A-Z0-9-]+)*>([^:\s]+):(.*) HW:\d+"
)
_LT = re.compile(r"\[LT\];tx;first;(\d+);parts;(\d+)")
_LT_ERR = re.compile(r"\[LT\];tx;err;")
_PART = re.compile(r"^(\[EMCOM!?\] )?\((\d{1,2})/(\d{1,2})\) (.*)$", re.S)
_ACKSUF = re.compile(r"\{\d{1,3}$")
_MORE = re.compile(r"\[MC5\];rx;more;([A-Z0-9]+(?:-\d+)?)((?:;\d+=-?\d+)+)")
_CAP_LINE = re.compile(r"\[EMC\];cap;([A-Z0-9-]+)")
_RM_LINE = re.compile(r"\[RM\];(ok|fail|refused|reject);?(\w*)")


def parse_page(page: str) -> list[Msg]:
    return [
        Msg(int(m[1]), html.unescape(m[2]), html.unescape(m[3]), html.unescape(m[4]))
        for m in _PAGE.finditer(page)
    ]


def parse_capture(lines: Lines) -> list[Msg]:
    """First sight of each received frame (RX [LOG] line): id, originator, destination, text without `{NNN`."""
    seen: dict[int, Msg] = {}
    for ts, ln in lines:
        if m := _CAP_RX.search(ln):
            i = int(m[1], 16)
            seen.setdefault(i, Msg(i, m[2], m[4], _ACKSUF.sub("", m[5]), ts))
    return list(seen.values())


def parse_tx(lines: Lines) -> list[Msg]:
    """Own frames at TX start, in air order (TX-LoRa line), first line per id."""
    seen: dict[int, Msg] = {}
    for ts, ln in lines:
        if m := _CAP_TX.search(ln):
            i = int(m[1], 16)
            seen.setdefault(i, Msg(i, m[2], m[3], _ACKSUF.sub("", m[4]), ts))
    return list(seen.values())


def split_marker(text: str) -> tuple[str, str]:
    for mk in ("[EMCOM!] ", "[EMCOM] "):
        if text.startswith(mk):
            return mk, text[len(mk) :]
    return "", text


def ctr(i: int) -> int:
    return i & 0x3FF


# ---------------------------------------------------------------- verdicts


def verdict(v: str, **kw: object) -> dict[str, object]:
    return {"verdict": v, **kw}


def eval_long(view: list[Msg], sender: str, text: str, first: int, parts: int) -> dict[str, object]:
    """One receiver's view of one long text. `first` = id of part 1 (`[LT];tx;first`), `parts` = how many were sent.

    Parts are found by sender and counter (id & 0x3FF, consecutive from part 1); the join is the JOIN RULE.
    PARTIAL (counted) when parts are missing, FAIL on a wrong number, marker, order or byte.
    """
    marker, body = split_marker(text)
    found: dict[int, Msg] = {}
    for i in range(parts):
        want = (ctr(first) + i) % 1000
        for m in view:
            if m.src == sender and ctr(m.id) == want and _PART.match(m.text):
                found[i] = m  # the latest wins
    pieces: list[str] = []
    for i, m in sorted(found.items()):
        g = _PART.match(m.text)
        assert g is not None
        if int(g[2]) != i + 1 or int(g[3]) != parts:
            return verdict(
                "FAIL",
                why=f"order: counter of part {i + 1} carries ({g[2]}/{g[3]})",
                parts=parts,
                got=len(found),
            )
        if (g[1] or "") != marker:
            return verdict("FAIL", why=f"marker on part {i + 1}", parts=parts, got=len(found))
        pieces.append(g[4])
    missing = parts - len(found)
    if missing:
        return verdict(
            "PARTIAL",
            why=f"{missing} of {parts} parts missing",
            parts=parts,
            got=len(found),
            missing=missing,
        )
    joined = "".join(pieces)
    if joined != body:
        at = next(
            (k for k, (a, b) in enumerate(zip(joined, body)) if a != b), min(len(joined), len(body))
        )
        return verdict(
            "FAIL",
            why=f"bytes differ at character {at} ({len(joined)} vs {len(body)})",
            parts=parts,
            got=parts,
        )
    return verdict("PASS", parts=parts, got=parts)


def lt_first(lines: Lines, t0: float, t1: float) -> tuple[int, int] | None:
    for ts, ln in lines:
        if t0 <= ts <= t1 and (m := _LT.search(ln)):
            return int(m[1]), int(m[2])
    return None


def eval_gap(view: list[Msg], sender: str, sent: list[str], tx: list[Msg]) -> dict[str, object]:
    """The three typed messages arrive unchanged: matched by the id the sender gave each text."""
    ids = []
    for t in sent:
        hit = [m for m in tx if m.text == t]
        if not hit:
            return verdict("FAIL", why="sender did not put the text on air unchanged", got=0)
        ids.append(hit[0].id)
    got = 0
    for i, t in zip(ids, sent):
        m = next((x for x in view if x.id == i and x.src == sender), None)
        if m is None:
            continue
        if m.text != t:
            return verdict("FAIL", why=f"text changed on receive (id counter {ctr(i)})", got=got)
        got += 1
    fits = ctr(ids[1]) == (ctr(ids[0]) + 1) % 1000 and ctr(ids[2]) == (ctr(ids[0]) + 2) % 1000
    if got < 3:
        return verdict("PARTIAL", why=f"{3 - got} of 3 missing", got=got, counters_fit=fits)
    return verdict("PASS", got=3, counters_fit=fits)


def eval_dm_acks(lines: Lines, t0: float, t1: float, first: int, parts: int) -> dict[str, object]:
    """Every part of a direct message gets its own ACK at the sender (`[RETX] DM-ACK ... msg-id:`)."""
    acked = {ctr(int(m[1], 16)) for ts, ln in lines if t0 <= ts <= t1 and (m := _DMACK.search(ln))}
    want = {(ctr(first) + i) % 1000 for i in range(parts)}
    n = len(acked & want)
    return verdict(
        "PASS" if n == parts else "PARTIAL",
        why="" if n == parts else f"{parts - n} of {parts} ACKs missing",
        acks=n,
        parts=parts,
    )


def eval_order(tx: list[Msg], sends: list[dict[str, object]]) -> dict[str, object]:
    """Queue order: urgent, then EMCOM, before every ordinary text that was still waiting when urgent was queued."""
    kind_of = {str(s["text"]): str(s["kind"]) for s in sends}
    air = [(m, kind_of[m.text]) for m in tx if m.text in kind_of]
    seq = " ".join(k for _, k in air)
    urgent = next((s for s in sends if s["kind"] == "u"), None)
    if urgent is None or len(air) < len(sends):
        return verdict("FAIL", why=f"only {len(air)} of {len(sends)} texts on air", sequence=seq)
    t_q = float(urgent["t1"])  # type: ignore[arg-type]
    kinds = [k for _, k in air]
    iu, ie = kinds.index("u"), kinds.index("e")
    waiting = [i for i, (m, k) in enumerate(air) if k == "o" and m.ts > t_q]
    if not waiting:
        return verdict(
            "INCONCLUSIVE", why="every ordinary text left before EMCOM was queued", sequence=seq
        )
    if iu > ie:
        return verdict("FAIL", why="EMCOM before urgent", sequence=seq, waiting=len(waiting))
    late = [i for i in waiting if i < ie]
    if late:
        return verdict(
            "FAIL",
            why=f"{len(late)} waiting ordinary text(s) before EMCOM",
            sequence=seq,
            waiting=len(waiting),
        )
    return verdict("PASS", sequence=seq, waiting=len(waiting))


def eval_cap(
    lines: Lines, call: str, sends: list[dict[str, object]], tx: list[Msg]
) -> dict[str, object]:
    """The cap line shows up at the 6th EMCOM text of one sender, which is sent all the same."""
    caps = [ts for ts, ln in lines if (m := _CAP_LINE.search(ln)) and m[1] == call]
    sent6 = any(m.text == sends[-1]["text"] for m in tx)
    if not caps:
        return verdict("FAIL", why="no [EMC];cap line", cap_lines=0, sixth_sent=sent6)
    at = sum(float(s["t0"]) - 0.3 <= caps[0] for s in sends)  # type: ignore[arg-type]
    if at != len(sends):
        return verdict(
            "FAIL",
            why=f"cap line at message {at}, wanted {len(sends)} (window from an earlier run?)",
            cap_lines=len(caps),
            sixth_sent=sent6,
        )
    if not sent6:
        return verdict("FAIL", why="6th text not sent", cap_lines=len(caps), sixth_sent=False)
    return verdict("PASS", cap_lines=len(caps), cap_at=at, sixth_sent=True)


def rx_frames(lines: Lines, t0: float, t1: float) -> list[tuple[float, dict]]:
    """Decoded MeshCom 5 frames of the `[MC5];rx;...;hex;` lines (tools/lora_corpus/mc5_frame.py)."""
    from lora_corpus import mc5_frame

    out = []
    for ts, ln in lines:
        if t0 <= ts <= t1 and (m := _MC5_RX.search(ln)):
            try:
                out.append((ts, mc5_frame.decode(bytes.fromhex(m[5]))))
            except (ValueError, mc5_frame.FrameError):
                continue
    return out


def eval_rm(logs: dict[str, Lines], ev: dict[str, object]) -> dict[str, object]:
    """Command seen on air as type 24 (not a reply, counter matches), reply type 24 back at the sender."""
    snd, tgt, n = str(ev["sender"]), str(ev["target"]), int(ev["ctr"])  # type: ignore[call-overload]
    t0, t1 = float(ev["t0"]), float(ev["t1"])  # type: ignore[arg-type]

    def hit(call: str, reply: bool) -> bool:
        return any(
            f.get("type") == 24 and bool(f.get("reply")) == reply and f.get("ctr") == n
            for _, f in rx_frames(logs.get(call, []), t0, t1)
        )

    cmd_air = any(hit(c, False) for c in logs if c != snd)
    reply_air = hit(snd, True)
    text_reply = any(
        t0 <= ts <= t1 and re.search(rf"RM1 {n} (ok|err)\b", ln) for ts, ln in logs.get(snd, [])
    )
    tl = [
        m[1] + (":" + m[2] if m[2] else "")
        for ts, ln in logs.get(tgt, [])
        if t0 <= ts <= t1 and (m := _RM_LINE.search(ln))
    ]
    ok = cmd_air and (reply_air or text_reply)
    return verdict(
        "PASS" if ok else "FAIL",
        why=""
        if ok
        else ("no type 24 command on air" if not cmd_air else "no reply at the sender"),
        cmd_type24=cmd_air,
        reply_type24=reply_air,
        reply_seen=reply_air or text_reply,
        target=tl[:3],
    )


SCALE = {1: 0.1, 2: 0.1, 3: 1, 4: 0.1, 5: 0.1, 6: 1, 7: 1, 8: 0.01, 9: 0.1, 10: 0.001}


def shown_on_page(x: float, page_text: str) -> bool:
    """The value, written with 0 to 3 decimals, stands on the node's own page."""
    return any(f"{x:.{d}f}" in page_text for d in (0, 1, 2, 3))


def eval_pos(
    logs: dict[str, Lines], sender: str, t0: float, t1: float, page_text: str = ""
) -> dict[str, object]:
    """Further values of the sender's position per receiver; page_text = what the node's own pages show."""
    per: dict[str, dict[int, int]] = {}
    for call, lines in logs.items():
        if call == sender:
            continue
        for ts, ln in lines:
            if t0 <= ts <= t1 and (m := _MORE.search(ln)) and m[1] == sender:
                per[call] = {
                    int(a): int(b) for a, b in (kv.split("=") for kv in m[2].strip(";").split(";"))
                }
    nums = sorted({n for v in per.values() for n in v})
    same = all(v == next(iter(per.values())) for v in per.values()) if per else True
    vals = {n: next(v[n] for v in per.values() if n in v) for n in nums}
    shown = {}
    for n, v in vals.items():
        x = v * SCALE.get(n, 1)
        shown[n] = (shown_on_page(x, page_text) if page_text else None) if n in SCALE else None
    return verdict(
        "PASS" if per and same else ("FAIL" if per else "NODATA"),
        why="" if same else "receivers disagree",
        rx=sorted(per),
        numbers=nums,
        values=vals,
        on_own_page=shown,
    )


# ---------------------------------------------------------------- injected sensor values (`--inject sens`)


class Sens(NamedTuple):
    name: str  # name of `--inject sens <name>=<value>`
    mc4: str  # tag letter of the MeshCom 4 text ("" = no tag)
    mc4_res: float  # resolution of the tag as the firmware prints it
    mc5: str  # key of the fixed field of the MeshCom 5 frame ("" = none)
    mc5_res: float  # unit of that field
    extra: int  # number of the further value (0 = none)
    extra_res: float  # unit of the further value


# Units: docs/architecture/13-mc5-frame-format.md (fields table and "Further values"), tags: src/pos_values.h posValTag().
SENSORS = (
    Sens("temp", "T", 0.1, "T", 0.1, 0, 0),
    Sens("temp2", "O", 0.1, "O", 0.1, 0, 0),
    Sens("hum", "H", 0.1, "H", 0.1, 0, 0),
    Sens("press", "P", 0.1, "P", 0.1, 0, 0),
    Sens("qfe", "F", 1.0, "F", 1.0, 0, 0),
    Sens("qnh", "Q", 0.1, "Q", 0.1, 0, 0),
    Sens("gas", "G", 0.1, "G", 0.1, 0, 0),
    Sens("co2", "C", 1.0, "C", 1.0, 0, 0),
    Sens("uv", "S", 0.1, "S", 0.1, 0, 0),
    Sens("vbus", "U", 0.01, "U", 0.01, 0, 0),
    Sens("vcurrent", "I", 0.1, "I", 0.1, 0, 0),
    Sens("wind", "", 0, "", 0, 1, 0.1),
    Sens("gust", "", 0, "", 0, 2, 0.1),
    Sens("power", "", 0, "", 0, 7, 1.0),
    Sens("shunt", "", 0, "", 0, 8, 0.01),
    Sens("ntc", "", 0, "", 0, 9, 0.1),
    Sens("analog", "", 0, "", 0, 10, 0.001),
)
SENS_BY_NAME = {s.name: s for s in SENSORS}
# --posvalues of each phase: the classic frame carries P H T O F Q G C, the builder frame the selected values only
PHASE_POSVALUES = {"classic": "off", "zero": "off", "builder": "vbus,vcurrent,uvindex,temp,hum"}
PHASES = ("classic", "zero", "builder")
_TAG = re.compile(r"/([A-Z])=(-?\d+(?:\.\d+)?)")
_POSTEXT = re.compile(r"^[!=@]?\d{4}\.\d{2}[NS].\d{5}\.\d{2}[EW]")
_INJ = re.compile(r"\[INJ\];sens;([a-z0-9]+);(\S+)")
_PV = re.compile(r"--posvalues (\S+)")


def inject_sets(k: int) -> dict[str, dict[str, float]]:
    """Known values per phase for the k-th sender; every sender gets other numbers so a mix-up shows."""

    def r(x: float) -> float:
        return round(x, 3)

    return {
        "classic": {
            "temp": r(20.5 + k),
            "temp2": r(-3.5 - k),
            "hum": r(40.5 + k),
            "press": r(1010.2 + k),
            "qfe": r(120 + k),
            "qnh": r(1020.1 + k),
            "gas": r(100.4 + k),
            "co2": r(450 + k),
            "wind": r(12.3 + k),
            "gust": r(25.6 + k),
            "power": r(1200 + 10 * k),
            "shunt": r(-12.34 - 0.5 * k),
            "ntc": r(-5.2 - k),
            "analog": r(3.301 + 0.1 * k),
        },
        "builder": {
            "vbus": r(12.34 + 0.5 * k),
            "vcurrent": r(-250.5 - k),
            "uv": r(7.5 - 0.5 * k),
            "temp": r(20.5 + k),
            "hum": r(40.5 + k),
        },
        # a legitimate 0: temperatures are readings, and an injected 0 counts as delivered for every further value
        "zero": {
            "temp": 0.0,
            "temp2": 0.0,
            "wind": 0.0,
            "gust": 0.0,
            "power": 0.0,
            "shunt": 0.0,
            "ntc": 0.0,
            "analog": 0.0,
        },
    }


def inject_commands(vals: dict[str, float]) -> list[str]:
    """`--inject sens a=1 b=2 ...`, four pairs per console line."""
    items = [f"{n}={v:g}" for n, v in vals.items()]
    return [f"--inject sens {' '.join(items[i : i + 4])}" for i in range(0, len(items), 4)]


def injected_ok(reply: str, vals: dict[str, float]) -> list[str]:
    """Names of `vals` the node did not confirm with `[INJ];sens;<name>;<value>` (an `err` line confirms nothing)."""
    got = {m[1]: m[2] for m in _INJ.finditer(reply)}
    bad = []
    for n, v in vals.items():
        try:
            if abs(float(got[n]) - v) > 1e-4 * max(1.0, abs(v)):
                bad.append(n)
        except (KeyError, ValueError):
            bad.append(n)
    return bad


def parse_posvalues(reply: str) -> str | None:
    """`--posvalues off (classic frame)` or `--posvalues temp,hum (up to ...)`: the argument that restores it."""
    m = _PV.search(reply)
    return m[1] if m else None


def mc4_tags(text: str) -> dict[str, float] | None:
    """The `/X=value` tags of a position text, None when the text is not a position."""
    if not _POSTEXT.match(text):
        return None
    return {m[1]: float(m[2]) for m in _TAG.finditer(text)}


def same(got: float, want: float, res: float) -> bool:
    """Equal within half the resolution of the field (the value is rounded to it)."""
    return abs(got - want) <= res / 2 + 1e-9


def pos_places(
    logs: dict[str, Lines], sender: str, t0: float, t1: float, r5: str
) -> dict[str, list[dict[str, float]]]:
    """What was seen of the sender's position: tx (own MeshCom 4 text), rx4 (text at the listen 4 nodes), rx5 (frames at
    the listen 5 node: fixed fields by key, further values as `x<number>`). Each entry is one frame."""
    out: dict[str, list[dict[str, float]]] = {"tx": [], "rx4": [], "rx5": []}
    for m in parse_tx([(t, ln) for t, ln in logs.get(sender, []) if t0 - 1 <= t <= t1 + 5]):
        if m.src == sender and (tags := mc4_tags(m.text)) is not None:
            out["tx"].append(tags)
    for call, lines in logs.items():
        if call == sender or call == r5:
            continue
        for m in parse_capture([(t, ln) for t, ln in lines if t0 - 1 <= t <= t1 + 5]):
            if m.src == sender and (tags := mc4_tags(m.text)) is not None:
                out["rx4"].append(tags)
    for _, f in rx_frames(logs.get(r5, []), t0, t1 + 5):
        if f.get("type") == 1 and f"{f['call']}-{f['ssid']}" == sender:
            row: dict[str, float] = {
                k: float(v) for k, v in f["fields"].items() if isinstance(v, int)
            }
            row.update({f"x{n}": float(v) for n, v in f["extra"]})
            out["rx5"].append(row)
    return out


def eval_value(
    places: dict[str, list[dict[str, float]]], s: Sens, want: float
) -> dict[str, object]:
    """One injected value: PASS (every place that carries it agrees, MeshCom 4 and 5), PARTIAL (nothing wrong, but a place
    had no frame), FAIL (a frame carries another value or lacks it)."""
    seen: dict[str, str] = {}
    wrong: list[str] = []

    def judge(
        place: str, frames: list[dict[str, float]], key: str, unit: float, res: float
    ) -> None:
        if not frames:
            seen[place] = "no frame"
            return
        for fr in frames:
            if key not in fr:
                wrong.append(f"{place}: no {key}")
                seen[place] = "missing"
            elif not same(fr[key] * unit, want, res):
                wrong.append(f"{place}: {fr[key] * unit:g}")
                seen[place] = f"{fr[key] * unit:g}"
        seen.setdefault(place, "ok")

    if s.mc4:
        judge("tx", places["tx"], s.mc4, 1.0, s.mc4_res)
        judge("rx4", places["rx4"], s.mc4, 1.0, s.mc4_res)
        judge("rx5", places["rx5"], s.mc5, s.mc5_res, s.mc5_res)
    else:
        judge("rx5", places["rx5"], f"x{s.extra}", s.extra_res, s.extra_res)
    ok = [p for p, v in seen.items() if v == "ok"]
    gaps = [p for p, v in seen.items() if v == "no frame"]
    if wrong:
        v, why = "FAIL", "; ".join(wrong)
    elif not ok:
        v, why = "PARTIAL", "no frame heard"
    elif gaps:
        v, why = "PARTIAL", "no frame at " + ", ".join(gaps)
    else:
        v, why = "PASS", ""
    return {"name": s.name, "want": want, "verdict": v, "why": why, "places": seen}


def eval_pos_inject(
    logs: dict[str, Lines],
    sender: str,
    t0: float,
    t1: float,
    r5: str,
    inject: dict[str, float],
    confirmed_ok: bool = True,
    page_text: str = "",
) -> dict[str, object]:
    """Verdict of one sender and phase, per injected value and as a whole (the worst value counts)."""
    if not confirmed_ok:
        return verdict("FAIL", why="injection not confirmed by the node", detail=[])
    places = pos_places(logs, sender, t0, t1, r5)
    detail = [eval_value(places, SENS_BY_NAME[n], v) for n, v in inject.items()]
    if page_text:
        for d in detail:
            s = SENS_BY_NAME[str(d["name"])]
            d["on_own_page"] = shown_on_page(float(d["want"]), page_text) if s.extra else None  # type: ignore[arg-type]
    if not any(places.values()):
        return verdict(
            "FAIL", why="no frame of the sender heard", frames={k: 0 for k in places}, detail=detail
        )
    vs = {str(d["verdict"]) for d in detail}
    worst = "FAIL" if "FAIL" in vs else ("PARTIAL" if "PARTIAL" in vs else "PASS")
    bad = [f"{d['name']} {d['verdict']}" for d in detail if d["verdict"] != "PASS"]
    return verdict(
        worst,
        why=", ".join(bad),
        frames={k: len(v) for k, v in places.items()},
        detail=detail,
    )


# ---------------------------------------------------------------- analysis of a run directory


def views(
    d: Path, ev: dict[str, object], logs: dict[str, Lines], call: str
) -> list[tuple[str, list[Msg]]]:
    out = []
    pf = d / "pages" / f"{int(ev['idx']):02d}-{call}.html"  # type: ignore[call-overload]
    if pf.exists():
        out.append(("web", parse_page(pf.read_text(encoding="utf-8", errors="replace"))))
    out.append(
        (
            "capture",
            parse_capture(
                [
                    (t, ln)
                    for t, ln in logs.get(call, [])
                    if float(ev["t0"]) - 1 <= t <= float(ev["t1"]) + 5
                ]
            ),
        )
    )  # type: ignore[arg-type]
    return out


def analyse_event(
    d: Path, ev: dict[str, object], logs: dict[str, Lines]
) -> list[dict[str, object]]:
    kind, snd = str(ev["kind"]), str(ev.get("sender", ""))
    t0, t1 = float(ev["t0"]), float(ev["t1"])  # type: ignore[arg-type]
    rows: list[dict[str, object]] = []
    base = {"block": ev["block"], "case": ev["case"], "from": snd}
    if kind in ("long", "longdm"):
        lt = lt_first(logs.get(snd, []), t0, t1)
        if lt is None:
            err = any(t0 <= t <= t1 and _LT_ERR.search(ln) for t, ln in logs.get(snd, []))
            return [
                {
                    **base,
                    "to": "-",
                    "verdict": "FAIL",
                    "why": "sender: [LT];tx;err" if err else "sender: no [LT];tx;first line",
                }
            ]
        first, parts = lt
        if kind == "longdm":
            rows.append(
                {
                    **base,
                    "to": ev["dest"],
                    "mode": "acks",
                    **eval_dm_acks(logs.get(snd, []), t0, t1, first, parts),
                }
            )
        rcv = [str(ev["dest"])] if kind == "longdm" else list(ev["listen"])  # type: ignore[call-overload]
        for call in rcv:
            for src, view in views(d, ev, logs, call):
                mode = f"L{ev['listen'][call]} {src}"  # type: ignore[index]
                rows.append(
                    {
                        **base,
                        "to": call,
                        "mode": mode,
                        **eval_long(view, snd, str(ev["text"]), first, parts),
                    }
                )
        for r in rows:
            r.setdefault("sent_parts", parts)
    elif kind == "gap":
        tx = parse_tx([(t, ln) for t, ln in logs.get(snd, []) if t0 - 1 <= t <= t1 + 5])
        for call in ev["listen"]:  # type: ignore[attr-defined]
            for src, view in views(d, ev, logs, call):
                rows.append(
                    {
                        **base,
                        "to": call,
                        "mode": f"L{ev['listen'][call]} {src}",
                        **eval_gap(view, snd, list(ev["texts"]), tx),
                    }
                )  # type: ignore[call-overload,arg-type]
    elif kind == "order":
        tx = parse_tx([(t, ln) for t, ln in logs.get(snd, []) if t0 - 1 <= t <= t1 + 5])
        rows.append({**base, "to": "air", "mode": "order", **eval_order(tx, list(ev["sends"]))})  # type: ignore[arg-type]
    elif kind == "cap":
        tx = parse_tx([(t, ln) for t, ln in logs.get(snd, []) if t0 - 1 <= t <= t1 + 5])
        win = [(t, ln) for t, ln in logs.get(snd, []) if t0 - 1 <= t <= t1 + 5]
        rows.append(
            {**base, "to": "air", "mode": "cap", **eval_cap(win, snd, list(ev["sends"]), tx)}
        )  # type: ignore[arg-type]
    elif kind == "skip":
        rows.append(
            {
                **base,
                "to": ev["target"],
                "mode": "-",
                "verdict": "SKIP",
                "why": "no password for the target",
            }
        )
    elif kind == "rm":
        rows.append({**base, "to": ev["target"], "mode": str(ev["cmd"]), **eval_rm(logs, ev)})
    elif kind == "pos" and "inject" in ev:
        page = ""
        pf = d / "pages" / f"{int(ev['idx']):02d}-{snd}.html"  # type: ignore[call-overload]
        if pf.exists():
            page = re.sub(r"<[^>]+>", " ", pf.read_text(encoding="utf-8", errors="replace"))
        rows.append(
            {
                **base,
                "to": "all",
                "mode": str(ev["phase"]),
                **eval_pos_inject(
                    logs,
                    snd,
                    t0,
                    t1,
                    str(ev["r5"]),
                    dict(ev["inject"]),  # type: ignore[call-overload]
                    bool(ev.get("confirmed", True)),
                    page,
                ),
            }
        )
    elif kind == "pos":
        page = ""
        pf = d / "pages" / f"{int(ev['idx']):02d}-{snd}.html"  # type: ignore[call-overload]
        if pf.exists():
            page = re.sub(r"<[^>]+>", " ", pf.read_text(encoding="utf-8", errors="replace"))
        rows.append({**base, "to": "all", "mode": "more", **eval_pos(logs, snd, t0, t1, page)})
    return rows


def table(rows: list[dict[str, object]]) -> str:
    cols = ("case", "from", "to", "mode", "verdict", "why")
    data = [[str(r.get(c, "")) for c in cols] for r in rows]
    w = (
        [max(len(c), *(len(x[i]) for x in data)) for i, c in enumerate(cols)]
        if data
        else [len(c) for c in cols]
    )

    def fmt(row: list[str] | tuple[str, ...]) -> str:
        return "  ".join(v.ljust(w[i]) for i, v in enumerate(row)).rstrip()

    return "\n".join([fmt(cols), *map(fmt, data)])


def analyse(d: Path) -> int:
    meta = json.loads((d / "run.json").read_text())
    logs = load_logs(d)
    rows: list[dict[str, object]] = []
    for ev in meta["events"]:
        rows += analyse_event(d, ev, logs)
    (d / "result.json").write_text(json.dumps(rows, indent=1, ensure_ascii=False))
    for b in dict.fromkeys(str(r["block"]) for r in rows):
        sub = [r for r in rows if r["block"] == b]
        print(
            f"\n== {b}: "
            + ", ".join(
                f"{v} {sum(r['verdict'] == v for r in sub)}"
                for v in sorted({str(r["verdict"]) for r in sub})
            )
        )
        print(table(sub))
        for r in sub:
            if r["block"] == "pos" and "detail" in r:
                for d in r["detail"]:  # type: ignore[attr-defined]
                    print(
                        f"  {r['from']} {r['mode']}: {d['name']} want {d['want']:g} {d['verdict']} "
                        f"{d['places']}" + (f" ({d['why']})" if d["why"] else "")
                    )
            elif r["block"] == "pos":
                print(
                    f"  {r['from']}: numbers {r['numbers']} values {r['values']} on own page {r['on_own_page']}"
                )
    for ev in meta["events"]:
        if ev.get("url"):
            print(f"\nmessage page of {ev['receiver']} for the gap text: {ev['url']}")
    return 1 if any(r["verdict"] == "FAIL" for r in rows) else 0


# ---------------------------------------------------------------- the run


@dataclass
class Ctx:
    a: argparse.Namespace
    caps: dict[str, Capture]
    hosts: dict[str, str]
    out: Path
    events: list[dict[str, object]]

    def save(self) -> None:
        meta = {
            "label": self.a.label,
            "sync": self.a.sync,
            "spacing": self.a.spacing,
            "events": self.events,
        }
        (self.out / "run.json").write_text(json.dumps(meta, indent=1, ensure_ascii=False))

    def add(self, **ev: object) -> dict[str, object]:
        ev["idx"] = len(self.events)
        self.events.append(ev)
        return ev

    def send(self, snd: str, dest: str, text: str) -> str:
        try:
            res = send_text(self.hosts[snd], dest, text)
        except OSError as e:
            res = f"error: {e}"
        if res != "ok":
            print(f"{snd}: send: {res}", file=sys.stderr)
        return res

    def pages(self, ev: dict[str, object], calls: list[str]) -> None:
        (self.out / "pages").mkdir(exist_ok=True)
        for call in calls:
            try:
                page = fetch(f"http://{self.hosts[call]}/?getmessages")
            except OSError as e:
                print(f"{call}: message page not available ({e}); capture only", file=sys.stderr)
                continue
            (self.out / "pages" / f"{int(ev['idx']):02d}-{call}.html").write_text(
                page, encoding="utf-8"
            )  # type: ignore[call-overload]

    def configure(self, listen5: set[str], relay: str | None = None) -> bool:
        from mc5_piggyback import confirmed

        ok = True
        for call, c in self.caps.items():
            ask(c, f"--mesh {'on' if call == relay else 'off'}", 1)
            ask(c, "--mc5tx on", 1)
            if not confirmed(c, "listen", 5 if call in listen5 else 4):
                print(f"{call}: listen not confirmed", file=sys.stderr)
                ok = False
        return ok


def node_groups(info: str) -> list[str]:
    """The groups a node has set, from the "GC-1:9 GC-2:20" line of --info."""
    return [g for g in re.findall(r"\bGC-\d:(\d+)", info) if g != "0"]


def ring(snd: str) -> tuple[str, str, str]:
    """(listen 5 receiver, listen 4 receiver, plain node) for a sender: the next nodes in OWN order."""
    i = OWN.index(snd)
    return OWN[(i + 1) % 4], OWN[(i + 2) % 4], OWN[(i + 3) % 4]


def run_long(cx: Ctx, cases: list[tuple[str, str | None]]) -> None:
    """cases: (sender, relay). Four texts per case, receivers one in each format."""
    block = "longrelay" if cases[0][1] else "long"
    for snd, relay in cases:
        if relay:
            rest = [c for c in OWN if c not in (snd, relay)]
            r5, r4 = rest[0], rest[1]
        else:
            r5, r4, _ = ring(snd)
        if not cx.configure({r5}, relay):
            continue
        for name, nbytes, mk in LONG_TEXTS:
            tag = f"{cx.a.label} {snd[-2:].lstrip('-')}{name}"
            text = make_text(tag, nbytes, mk)
            ev = cx.add(
                block=block,
                kind="long",
                case=f"{snd} {name}" + (f" via {relay}" if relay else ""),
                sender=snd,
                dest=GROUP,
                text=text,
                listen={r5: 5, r4: 4},
                relay=relay,
                t0=time.time(),
            )
            ev["res"] = cx.send(snd, GROUP, text)
            time.sleep(cx.a.spacing * PART_COUNT[name])
            ev["t1"] = time.time()
            cx.pages(ev, [r5, r4])
            cx.save()
            print(f"{ev['case']}: done", flush=True)


def run_longdm(cx: Ctx) -> None:
    for snd, dst, l5 in ((V3, TD, {TD}), (TB, RAK, set())):
        if not cx.configure(l5):
            continue
        text = make_text(f"{cx.a.label} dm{snd[-2:].lstrip('-')}", 330)
        ev = cx.add(
            block="longdm",
            kind="longdm",
            case=f"{snd} to {dst}",
            sender=snd,
            dest=check_dest(dst),
            text=text,
            listen={dst: 5 if dst in l5 else 4},
            t0=time.time(),
        )
        ev["res"] = cx.send(snd, dst, text)
        time.sleep(cx.a.spacing * 3 + 20)
        ev["t1"] = time.time()
        cx.pages(ev, [dst])
        cx.save()
        print(f"{ev['case']}: done", flush=True)


def run_gap(cx: Ctx) -> None:
    snd = V3
    r5, r4, _ = ring(snd)
    if not cx.configure({r5}):
        return
    # no space at the end: the web GUI trims a typed text. Sent close together, so no frame of the node itself takes a counter.
    texts = ["(1/3) aaa", f"{cx.a.label} gap short", "(3/3) ccc"]
    ev = cx.add(
        block="gap",
        kind="gap",
        case=f"{snd} gap",
        sender=snd,
        dest=GROUP,
        texts=texts,
        listen={r5: 5, r4: 4},
        receiver=r5,
        t0=time.time(),
    )
    for t in texts:
        cx.send(snd, GROUP, t)
        time.sleep(1.0)
    time.sleep(cx.a.tail)
    ev["t1"] = time.time()
    cx.pages(ev, [r5, r4])
    ev["url"] = f"http://{cx.hosts[r5]}/ (Messages)"
    cx.save()
    print(f"gap: done; look at the gap text on {ev['url']}", flush=True)


def burst(cx: Ctx, snd: str, items: list[tuple[str, str]]) -> list[dict[str, object]]:
    """Queue (kind, text) items back to back, no spacing; per item the host time before and after the request."""
    sends = []
    for kind, text in items:
        s: dict[str, object] = {"kind": kind, "text": text, "t0": time.time()}
        s["res"] = cx.send(snd, GROUP, text)
        s["t1"] = time.time()
        sends.append(s)
    return sends


def run_emcom(cx: Ctx) -> None:
    lab = cx.a.label
    if not cx.configure(set()):
        return
    n1, n2 = cx.a.emcom_node, cx.a.cap_node
    items = [("o", f"{lab} Q{k}/6") for k in range(1, 7)] + [
        ("u", f"[EMCOM!] {lab} Qu"),
        ("e", f"[EMCOM] {lab} Qe"),
    ]
    ev = cx.add(
        block="emcom", kind="order", case=f"{n1} order", sender=n1, dest=GROUP, t0=time.time()
    )
    ev["sends"] = burst(cx, n1, items)
    time.sleep(cx.a.spacing * 8 + 30)
    ev["t1"] = time.time()
    cx.save()
    ev = cx.add(block="emcom", kind="cap", case=f"{n2} cap", sender=n2, dest=GROUP, t0=time.time())
    ev["sends"] = burst(cx, n2, [("e", f"[EMCOM] {lab} C{k}/6") for k in range(1, 7)])
    time.sleep(cx.a.spacing * 6 + 30)
    ev["t1"] = time.time()
    cx.save()
    print("emcom: done", flush=True)


def rm_password(call: str) -> str:
    import mc_console

    return mc_console.password_for(call) or os.environ.get("RM_PASSWD", "")


def send_quiet(cap: Capture, line: str) -> None:
    """Send a console line without writing it (it holds a tag) to the capture log."""
    cap.logf.write(f"{time.time():.3f} >> <RM1 command withheld>\n")
    if isinstance(cap, NetCapture):
        cap.con.send(line)
    elif isinstance(cap, SerialCapture):
        assert cap.ser is not None
        cap.ser.write((line + "\n").encode())
        cap.ser.flush()


def run_rm(cx: Ctx) -> None:
    import remote_cmd

    snd = cx.a.rm_from
    if not cx.configure(set(OWN)):
        return
    base = int(time.time())
    for tgt in (c for c in OWN if c != snd):
        pw = rm_password(tgt)
        if not pw:
            print(
                f"rm: SKIP {tgt}: no password (MC_PW_{tgt.replace('-', '_')} in .env)",
                file=sys.stderr,
            )
            cx.add(
                block="rm",
                kind="skip",
                case=f"{snd} to {tgt}",
                sender=snd,
                target=tgt,
                t0=time.time(),
                t1=time.time(),
            )
            continue
        for n, cmd in enumerate(("status", "txq")):
            check_dest(tgt)
            c = base + len(cx.events) * 2 + n
            line = "::{%s}%s" % (tgt, remote_cmd.build_command(tgt, snd, c, cmd, "", pw))
            ev = cx.add(
                block="rm",
                kind="rm",
                case=f"{snd} to {tgt}",
                sender=snd,
                target=tgt,
                cmd=cmd,
                ctr=c,
                t0=time.time(),
            )
            send_quiet(cx.caps[snd], line)
            deadline = time.time() + cx.a.rm_wait
            while time.time() < deadline:  # the reply, at most rm_wait seconds
                time.sleep(1)
                ev["t1"] = time.time()
                if eval_rm({k: v.lines for k, v in cx.caps.items()}, ev)["reply_seen"]:
                    break
            ev["t1"] = time.time()
            cx.save()
            time.sleep(cx.a.spacing)
    print("rm: done", flush=True)


def injection_off(c: Capture) -> bool:
    """`--inject sens off` until the node answers `[INJ];sens;all;off` (three tries)."""
    return any("[INJ];sens;all;off" in ask(c, "--inject sens off", 2) for _ in range(3))


POS_FREQ = "434.4000"  # the pos block runs here, apart from the MeshCom channel


def node_freq(info: str) -> str | None:
    m = re.search(r"\.\.\.FREQ (\d+\.\d+) MHz", info)
    return m[1] if m else None


def set_freq(c: Capture, mhz: str, tries: int = 4) -> bool:
    """`--txfreq`, read back over `--info`: the answer line alone can get lost."""
    for _ in range(tries):
        ask(c, f"--txfreq {mhz}", 3)
        got = node_freq(ask(c, "--info", 5))
        if got is not None and abs(float(got) - float(mhz)) < 0.001:
            return True
    return False


def run_pos(cx: Ctx) -> None:
    """Per sender and phase: `--posvalues`, a clean `--inject sens off`, the known values, `--sendpos`. The receivers are
    the next nodes in OWN order (ring(): one listens for MeshCom 5, the others for MeshCom 4)."""
    for snd in OWN:
        r5, _, _ = ring(snd)
        if not cx.configure({r5}):
            continue
        cap = cx.caps[snd]
        sets = inject_sets(OWN.index(snd))
        for phase in PHASES:
            vals = sets[phase]
            ask(cap, f"--posvalues {PHASE_POSVALUES[phase]}", 1.5)
            ask(cap, "--inject sens off", 1.5)
            bad: list[str] = list(vals)
            # a console line can get lost: ask again until every value is confirmed
            for _ in range(3):
                reply = "".join(ask(cap, line, 1.5) for line in inject_commands(vals))
                bad = injected_ok(reply, vals)
                if not bad:
                    break
            ev = cx.add(
                block="pos",
                kind="pos",
                case=f"{snd} {phase}",
                sender=snd,
                phase=phase,
                inject=vals,
                r5=r5,
                confirmed=not bad,
                t0=time.time(),
            )
            if bad:
                print(f"{snd}: {phase}: injection not confirmed for {bad}", file=sys.stderr)
                ev["t1"] = time.time()
                cx.save()
                continue
            ask(cap, "--sendpos", 1)
            time.sleep(cx.a.spacing)
            ev["t1"] = time.time()
            if snd != RAK and phase == "classic":
                for p in ("wx", "position"):
                    try:
                        (cx.out / "pages").mkdir(exist_ok=True)
                        with open(
                            cx.out / "pages" / f"{int(ev['idx']):02d}-{snd}.html",
                            "a",
                            encoding="utf-8",
                        ) as f:  # type: ignore[call-overload]
                            f.write(fetch(f"http://{cx.hosts[snd]}/?page={p}"))
                    except OSError as e:
                        print(f"{snd}: page {p}: {e}", file=sys.stderr)
            cx.save()
        ask(cap, "--inject sens off", 1.5)
    print("pos: done", flush=True)


def estimate(block: str, spacing: float, tail: float) -> int:
    """Seconds, from spacing and counts: setup and restore about 90 s, a node configuration 16 s, page fetches 4 s."""
    cfg = 16
    long_case = cfg + spacing * sum(PART_COUNT.values()) + 4 * 2
    t = {
        "long": 4 * long_case + tail,
        "longrelay": 2 * long_case + tail,
        "longdm": 2 * (cfg + spacing * 3 + 20 + 4),
        "gap": cfg + spacing * 3 + tail + 8,
        "emcom": cfg + (spacing * 8 + 30) + (spacing * 6 + 30),
        "rm": cfg + 6 * (spacing + 25),
        "pos": cfg + 4 * (len(PHASES) * (spacing + 12) + 8),
    }
    return int(sum(t.values()) if block == "all" else t[block]) + 90


def run(a: argparse.Namespace) -> int:
    from identity_guard import IdentityError, require
    from mc5_piggyback import applied, confirmed, gateway_restored

    out = Path(a.out) / a.label
    out.mkdir(parents=True, exist_ok=True)
    hosts = dict(s.split("=", 1) for s in a.esp) | {RAK_CALL: a.rak_host}
    if set(hosts) != set(OWN):
        print(f"all four nodes are needed: {OWN}", file=sys.stderr)
        return 1
    for c in (a.emcom_node, a.cap_node, a.rm_from):
        check_dest(c)
    if a.emcom_node == a.cap_node:
        print(
            "--emcom-node and --cap-node must differ (the cap counts 5 messages per sender)",
            file=sys.stderr,
        )
        return 1
    caps: dict[str, Capture] = {
        k: NetCapture(k, h, out / f"{k}.log") for k, h in hosts.items() if k != RAK_CALL
    }
    caps[RAK_CALL] = SerialCapture(RAK_CALL, a.rak_port, out / f"{RAK_CALL}.log")
    restore: dict[str, list[str]] = {}
    freqs: dict[str, str] = {}
    cx = Ctx(a, caps, hosts, out, [])
    rc = 0
    try:
        for c in caps.values():
            c.start()
        time.sleep(2)
        for call, c in caps.items():
            info = ask(c, "--info", 5)
            try:
                require(info, NODE_OF[call], offline_ok=call == RAK_CALL)
            except IdentityError as e:
                print(f"{call}: identity guard refused: {e}", file=sys.stderr)
                return 1
            mesh = re.search(r"\bMESH (on|off)", info)
            if not mesh:
                print(f"{call}: no MESH state in --info", file=sys.stderr)
                return 1
            restore[call] = [
                "--listen 4",
                "--mc5tx on",
                "--mc5sync 67",
                f"--mesh {mesh[1]}",
                "--loradebug off",
            ]
            if re.search(r"Gateway\s+on\b", info) or call == RAK:
                restore[call].append("--gateway on")
            if re.search(r"Gateway\s+on\b", info):
                ask(c, "--gateway off", 2)
            groups = node_groups(info)
            if GROUP not in groups:  # the message page shows only the groups the node has set
                restore[call].append(f"--setgrc {';'.join(groups)}")
                ask(c, f"--setgrc {';'.join([*groups, GROUP][-6:])}", 2)
            if a.block in (
                "pos",
                "all",
            ):  # injection and the position value list are RAM / flash state to give back
                pv = parse_posvalues(ask(c, "--posvalues", 3))
                if pv is None:
                    print(f"{call}: no --posvalues state to restore", file=sys.stderr)
                    return 1
                restore[call].insert(0, "--inject sens off")
                restore[call].append(f"--posvalues {pv}")
                # positions go to everybody: invented values must not reach foreign nodes and gateways
                mhz = node_freq(info)
                if mhz is None:
                    print(f"{call}: no frequency in --info", file=sys.stderr)
                    return 1
                freqs[call] = mhz
                if not set_freq(c, POS_FREQ):
                    print(f"{call}: --txfreq {POS_FREQ} not confirmed", file=sys.stderr)
                    return 1
            if a.block in ("rm", "all") and re.search(r"\.\.\.RM: off", info):
                restore[call].append("--remotemgmt off")
                ask(c, "--remotemgmt on", 2)
            for cmd in ("--setlog on", "--loradebug on"):
                ask(c, cmd, 1)
            for name, value in (("mc5gap", 30), ("mc5sync", a.sync)):
                if not confirmed(c, name, value):
                    print(f"{call}: --{name} {value} not confirmed", file=sys.stderr)
                    return 1
        for b in BLOCKS if a.block == "all" else [a.block]:
            if b == "long":
                run_long(cx, [(s, None) for s in OWN])
            elif b == "longrelay":
                run_long(cx, [(V3, TD), (TB, V3)])
            elif b == "longdm":
                run_longdm(cx)
            elif b == "gap":
                run_gap(cx)
            elif b == "emcom":
                run_emcom(cx)
            elif b == "rm":
                run_rm(cx)
            elif b == "pos":
                run_pos(cx)
        time.sleep(2)
    finally:
        cx.save()
        for call, cmds in restore.items():
            for cmd in cmds:
                try:
                    if cmd == "--inject sens off":
                        if not injection_off(caps[call]):
                            print(f"{call}: INJECTION NOT SWITCHED OFF", file=sys.stderr)
                    elif not applied(caps[call], cmd):
                        print(f"{call}: restore '{cmd}' not confirmed", file=sys.stderr)
                except Exception as e:  # noqa: BLE001 - report and restore the others
                    print(f"{call}: restore '{cmd}' failed: {e}", file=sys.stderr)
            if "--gateway on" in cmds and not gateway_restored(caps[call]):
                print(f"{call}: GATEWAY ROLE NOT RESTORED", file=sys.stderr)
        if freqs:
            time.sleep(15)  # nothing with an invented value may still wait for its turn to be sent
        for call, mhz in freqs.items():
            if not set_freq(caps[call], mhz):
                print(
                    f"{call}: FREQUENCY NOT RESTORED, set --txfreq {mhz} by hand", file=sys.stderr
                )
        for c in caps.values():
            c.close()
    return analyse(out) or rc


# ---------------------------------------------------------------- self test


def canned_page(msgs: list[tuple[int, str, str, str]]) -> str:
    return "".join(
        f'<div class="message message-received" data-id="{i}" data-dst="{to}" data-src="{s}" data-to="{to}" data-ts="1"><div>'
        f'<p class="font-small font-bold">x</p><p class="font-normal">{html.escape(t)}</p></div></div>'
        for i, s, to, t in msgs
    )


def cut_parts(text: str, n: int, first: int, sender: str = V3) -> list[tuple[int, str, str, str]]:
    mk, body = split_marker(text)
    step = -(-len(body) // n)
    return [
        (first + i, sender, GROUP, f"{mk}({i + 1}/{n}) {body[i * step : (i + 1) * step]}")
        for i in range(n)
    ]


def self_test() -> int:
    text = make_text("T 1", 330)
    assert "ß" in text and "😀" in text and "Büro" in text
    first = (7 << 12) | 998  # the counters wrap 998, 999, 0
    good = cut_parts(text, 3, first)
    assert [ctr(m[0]) for m in good[:2]] == [998, 999], good
    good[2] = (first + 2 - 1000, *good[2][1:])  # counter 0 after 999: same node part, low bits wrap
    pv = parse_page(canned_page(good))
    assert len(pv) == 3 and pv[1].text.startswith("(2/3) "), pv
    assert eval_long(pv, V3, text, first, 3)["verdict"] == "PASS"
    assert eval_long(pv[:1] + pv[2:], V3, text, first, 3) == {
        "verdict": "PARTIAL",
        "why": "1 of 3 parts missing",
        "parts": 3,
        "got": 2,
        "missing": 1,
    }
    bad = list(pv)
    bad[1] = bad[1]._replace(text=bad[1].text.replace("e", "f", 1))
    assert eval_long(bad, V3, text, first, 3)["verdict"] == "FAIL"
    swap = [pv[1]._replace(id=first), pv[0]._replace(id=first + 1), pv[2]]
    assert "order" in str(eval_long(swap, V3, text, first, 3)["why"])
    etext = make_text("T 2", 330, "[EMCOM] ")
    ep = [Msg(i, s, t, x) for i, s, t, x in cut_parts(etext, 3, 50)]
    assert eval_long(ep, V3, etext, 50, 3)["verdict"] == "PASS"
    assert (
        eval_long([m._replace(text=m.text.removeprefix("[EMCOM] ")) for m in ep], V3, etext, 50, 3)[
            "verdict"
        ]
        == "FAIL"
    )
    for dest in ("*", "", "TEST", "9", "DK5EN-98", "OE1XAR-1"):
        try:
            send_text("127.0.0.1:1", dest, "x")
        except ValueError:
            continue
        raise AssertionError(f"destination {dest!r} not refused")
    print("mc5_format self-test ok")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--label")
    ap.add_argument("--block", choices=[*BLOCKS, "all"], default="all")
    ap.add_argument("--esp", action="append", default=[], metavar="CALL=HOST")
    ap.add_argument("--rak-port")
    ap.add_argument("--rak-host")
    ap.add_argument("--sync", choices=["67", "73", "55", "56"], default="67")
    ap.add_argument("--spacing", type=float, default=12.0)
    ap.add_argument("--tail", type=float, default=40.0)
    ap.add_argument("--rm-wait", type=float, default=45.0, help="seconds to wait for an RM reply")
    ap.add_argument("--rm-from", default=V3, help="node that sends the RM commands")
    ap.add_argument("--emcom-node", default=V3, help="node of the queue order test")
    ap.add_argument(
        "--cap-node", default=TB, help="node of the EMCOM cap test (fresh 10 minute window)"
    )
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("--analyse", metavar="DIR")
    ap.add_argument("--estimate", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.analyse:
        return analyse(Path(a.analyse))
    if a.estimate:
        for b in [*BLOCKS, "all"] if a.block == "all" else [a.block]:
            print(f"{b}: about {estimate(b, a.spacing, a.tail) // 60} min")
        return 0
    if not (a.label and a.rak_port and a.rak_host):
        ap.error("--label, --rak-port and --rak-host are required")
    return run(a)


if __name__ == "__main__":
    sys.exit(main())
