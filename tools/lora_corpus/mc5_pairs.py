"""MC4 raw frame -> MC5 frame pairs for src/mc5_from_mc4.cpp (campaign MC5-PIGGY-01, wave 1).

  python3 -m lora_corpus.mc5_pairs golden [--path F]   # writes test/golden/mc5/from_mc4.txt
  python3 -m lora_corpus.mc5_pairs corpus --out F      # local captures; F outside the repo, mode 600; counts only

Run from the tools directory. Line format of both files:
  <mc4 frame hex>|<mc5 frame hex>        expected result
  <mc4 frame hex>|!<reason>              expected refusal, a word of mc5SkipName()

The expected side is the Python converter (mc5_vectors.convert) with its reasons renamed, except where the C++ code
differs on purpose: LoRa APRS track frames, strict position tails, raw frames the log cannot carry (hand_pairs).
Golden callsigns are DK5EN-x and Q-prefix ones, texts are invented. Corpus output prints counts, never frame content.
"""

from __future__ import annotations

import argparse
import dataclasses
import hashlib
import json
import os
import sys
from collections import Counter
from pathlib import Path
from typing import Any

if __package__ in (None, ""):  # run as a script
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from lora_corpus import mc5_frame as M  # noqa: E402
from lora_corpus import mc5_vectors as V  # noqa: E402
from lora_corpus.cli import default_roots  # noqa: E402
from lora_corpus.corpus import discover, iter_corpus  # noqa: E402
from lora_corpus.parse import (  # noqa: E402
    DIR_TX,
    KIND_ACK,
    Frame,
)

GOLDEN = V.REPO / "test" / "golden" / "mc5" / "from_mc4.txt"

REASONS = (
    "frame", "aprs", "ack_legacy", "hop", "sender", "relays", "relay_call", "dest", "group", "text_len", "pos_dest",
    "pos_form", "pos_symbol", "pos_text", "pos_rev", "hey_form", "hey_dev", "hn_form", "hn_relayed", "hn_call",
    "at_other", "encode",
)  # fmt: skip
RENAME = {
    "no_mc4_frame": "frame", "no_path": "frame", "sender_call": "sender", "relays_above_15": "relays",
    "hop_above_7": "hop", "relay_call": "relay_call", "dest_call": "dest", "dest_form": "dest", "group_range": "group",
    "group_form": "group", "text_length": "text_len", "pos_dest": "pos_dest", "pos_unparsable": "pos_form",
    "pos_symbol": "pos_symbol", "pos_text_length": "pos_text", "pos_not_reversible": "pos_rev", "hey_form": "hey_form",
    "hey_devinfo": "hey_dev", "hn_form": "hn_form", "hn_relayed": "hn_relayed", "hn_call": "hn_call",
    "at_other": "at_other", "ack_legacy": "ack_legacy", "encode": "encode",
}  # fmt: skip


def _le32(v: int) -> bytes:
    return (v & 0xFFFFFFFF).to_bytes(4, "little")


def _b(s: str) -> bytes:
    return s.encode("utf-8", "surrogateescape")


def build_raw(f: Frame) -> bytes | None:
    """The MC4 frame as it went on air (src/aprs_functions.cpp encodeAPRS), or None when the log cannot give it."""
    if f.ftype == "A":
        if f.kind != KIND_ACK or f.hop > 15:
            return None
        flags = 0x80 | f.hop  # gateway acks carry the server flag
        if f.acked_id < 0:  # 7 bytes: type, id, flags, level
            return b"A" + _le32(f.msg_id) + bytes([flags, f.ack_level & 0xFF])
        return (
            b"A"
            + _le32(f.msg_id)
            + bytes([flags])
            + _le32(f.acked_id)
            + bytes([f.ack_level & 0xFF, 0])
        )
    if f.ftype not in (":", "!", "@") or not f.path or f.hw < 0 or f.hop > 15:
        return None
    sub = _b(f.fw_sub)
    if len(sub) != 1 or f.flag_m not in (0, 1) or f.flag_s not in (0, 1) or f.flag_t not in (0, 1):
        return None
    if not (
        0 <= f.hw <= 255
        and 0 <= f.mod <= 15
        and 0 <= f.country <= 15
        and 0 <= f.fw <= 255
        and 0 <= f.lasthw <= 255
    ):
        return None
    t = f.ftype.encode()
    flags = (
        f.flag_s << 7 | f.flag_t << 6 | int(bool(f.msg_app_offline)) << 5 | f.flag_m << 4 | f.hop
    )
    head = (
        t
        + _le32(f.msg_id)
        + bytes([flags])
        + _b(",".join(f.path))
        + b">"
        + _b(f.dest)
        + t
        + _b(f.payload)
        + b"\0"
    )
    head += bytes([f.hw, f.mod | f.country << 4])
    fcs = sum(head) & 0xFFFF
    return head + fcs.to_bytes(2, "big") + bytes([f.fw, f.lasthw]) + sub + b"~"


def expected(f: Frame) -> str:
    """MC5 hex, or "!reason" (a word of REASONS)."""
    try:
        fr = V.convert(f)
    except V.NotConvertible as exc:
        return "!" + RENAME[str(exc).split(":")[0]]
    return M.encode(fr).hex().upper()


# ---------------------------------------------------------------- golden pairs


def mk(
    ftype: str, path: str, dest: str, payload: str, mid: int = 0x2A3B0045, hop: int = 4, *, s: int = 0, t: int = 0,
    m: int = 1, off: int = 0, hw: int = 43, fw: int = 40, sub: str = "a", lasthw: int | None = None,
) -> Frame:  # fmt: skip
    p = tuple(path.split(","))
    f = Frame(DIR_TX, "TX-LoRa", 0, ftype, mid, kind=V.kind_of(ftype, p, dest, payload), hop=hop)
    f.flag_s, f.flag_t, f.flag_m, f.msg_app_offline = s, t, m, off
    f.path, f.dest, f.payload = p, dest, payload
    f.hw, f.mod, f.country, f.fw, f.fw_sub = hw, 8, 8, fw, sub
    f.lasthw = 0x80 | hw if lasthw is None else lasthw
    return f


def ack(mid: int, acked: int, hop: int = 0) -> Frame:
    f = Frame(DIR_TX, "TX-Lora", 12, "A", mid, kind=KIND_ACK, hop=hop)
    f.acked_id, f.ack_level = acked, 1
    return f


def ack7(mid: int) -> Frame:
    f = Frame(DIR_TX, "TX-Lora", 7, "A", mid, kind=KIND_ACK)
    f.ack_level = 1
    return f


POS = "4825.35N/01147.19E-"  # head with symbol table '/' and symbol '-'


def _pos(tail: str, head: str = POS, **kw: int) -> Frame:
    return mk("!", "DK5EN-1", "*", head + tail, hop=2, **kw)


RM_VECTORS = V.REPO / "tools" / "tests" / "remote_cmd_vectors.json"
_TAG = "0123456789abcdef"
# example arguments per command (docs/rm1-commands.md); "" is the form without arguments, a command with none lists only that
RM_ARGS: dict[str, tuple[str, ...]] = {
    "gps": ("on",), "track": ("off",), "display": ("on",), "led": ("flash",), "gateway": ("off",), "mesh": ("on",),
    "txpower": ("14",), "setout": ("a2 on",), "chgled": ("auto",), "name": ("DK5EN-99",), "atxt": ("MeshCom Garten",),
    "pos": ("48.40812 11.73812 492",), "mh": ("5", "DK5EN-98"), "upd": ("check", "go v4.41a", "chan dev"),
    "blockcall": ("none", "DK5EN-1,DK5EN-2"), "pins": ("ow 12",), "gpio": ("13 on", "0 in"),
}  # fmt: skip


def rm_frames() -> list[Frame]:
    """Remote management: every command of the list with and without arguments, the vectors of remote_cmd_vectors.json
    (commands and replies), the longest reply, and the near misses that stay type 0 text."""
    fr: list[Frame] = []
    a = fr.append

    def cmd(text: str, dest: str = "DK5EN-90", **kw: Any) -> None:
        a(mk(":", "DK5EN-1", dest, text, mid=0x2A3B0045, hop=2, **kw))

    def rep(text: str, **kw: Any) -> None:
        a(mk(":", "DK5EN-90", "DK5EN-1", text, mid=0x2A3B0046, hop=3, **kw))

    for i, name in enumerate(M.RM_COMMANDS):
        ctr = 0 if name == "sync" else 7 + i
        cmd(f"RM1 {ctr} {name} {_TAG}")
        for args in RM_ARGS.get(name, ()):
            cmd(f"RM1 {ctr} {name} {args} {_TAG}")
    vec = json.loads(RM_VECTORS.read_text())
    for c in vec["commands"]:
        cmd(c["dm_text"])
    for r in vec["replies"]:
        rep(r["reply_text"])
    rep(f"RM1 12 ok {'x' * 105} {_TAG}")  # longest result text
    rep(f"RM1 12 err {'y' * 105} {_TAG}")
    rep(f"RM1 12 ok {'z' * 106} {_TAG}")  # one over
    cmd(f"RM1 4294967295 status {_TAG}")
    cmd(f"RM1 12 name {'n' * 39} {_TAG}")  # longest arguments
    cmd(f"RM1 12 name {'n' * 40} {_TAG}")  # one over
    rep(f"RM1 0 ok ctr=1 v=4.40a {_TAG}")
    rep(f"RM1 1 ok a {_TAG}")
    # near misses: all of them stay type 0 text
    for text in (
        f"RM1 5 dfu {_TAG}",  # unknown command
        f"RM1 5 Reboot {_TAG}",
        f"RM1 05 reboot {_TAG}",  # leading zero
        f"RM1 00 sync {_TAG}",
        f"RM1 0 reboot {_TAG}",  # counter 0 only for sync
        f"RM1 0 status {_TAG}",
        f"RM1 4294967296 reboot {_TAG}",
        f"RM1 +5 reboot {_TAG}",
        f"RM1 5a reboot {_TAG}",
        f"RM1  5 reboot {_TAG}",  # double spaces
        f"RM1 5  reboot {_TAG}",
        f"RM1 5 setout  a2 on {_TAG}",
        f"RM1 5 setout a2  on {_TAG}",
        f"RM1 5 setout a2 on  {_TAG}",
        f"RM1 5 reboot  {_TAG}",
        f"RM1 5 reboot {_TAG.upper()}",  # upper-case hex
        "RM1 5 reboot 0123456789abcdeF",
        "RM1 5 reboot 0123456789abcde",  # 15 and 17 hex digits
        "RM1 5 reboot 0123456789abcdef0",
        "RM1 5 reboot 0123456789abcdeg",
        "RM1 5 reboot",  # no tag
        "RM1 5 reboot ",
        f"RM1 5 reboot {_TAG} ",
        f" RM1 5 reboot {_TAG}",
        f"rm1 5 reboot {_TAG}",
        f"RM1 5 reboot{_TAG}",
        f"RM1 5 ok {_TAG}",  # a reply needs a result text
        f"RM1 5 err {_TAG}",
        f"RM1 5 ok  x {_TAG}",
        f"RM1 5 ok x  {_TAG}",
        f"RM1 5 OK x {_TAG}",
        f"RM1 5 status x{{069 {_TAG}",
        f"RM1 5 name \xe4 {_TAG}",  # not ASCII
        f"[EMCOM] RM1 5 reboot {_TAG}",
        f"(1/2) RM1 5 reboot {_TAG}",
        f"RM1 5 reboot {_TAG}{{069",  # ACK request tail
    ):
        cmd(text)
    cmd(f"RM1 5 reboot {_TAG}", dest="*")  # not to a station
    cmd(f"RM1 5 reboot {_TAG}", dest="9999")
    cmd(f"RM1 5 reboot {_TAG}", dest="QB2XYZABC")  # service name
    cmd(f"RM1 5 reboot {_TAG}", dest="QB2XYZ-123")
    cmd(f"RM1 5 reboot {_TAG}", dest="QB2XYZ-07")
    cmd(f"RM1 5 reboot {_TAG}", dest="QB2XYZ")  # a station without ssid is fine
    a(
        mk(
            ":",
            "DK5EN-1,QA1ABC,Q0ABC-9",
            "DK5EN-90",
            f"RM1 5 reboot {_TAG}",
            mid=0x2A3B0100,
            hop=5,
            s=1,
        )
    )  # relayed
    a(
        mk(":", "DK5EN-1", "DK5EN-90", f"RM1 5 reboot {_TAG}", mid=0x2A3B03E8)
    )  # counter above 999 changes nothing
    return fr


def golden_frames() -> list[Frame]:
    """Frames whose expected side is the Python converter."""
    fr: list[Frame] = []
    a = fr.append
    # text: destinations
    a(mk(":", "DK5EN-1", "9999", "hello group"))
    a(mk(":", "DK5EN-1", "*", "cq cq de DK5EN-1 test", hop=2, s=1))
    a(mk(":", "DK5EN-1", "20", "short"))
    a(mk(":", "DK5EN-1", "131071", "last group"))
    a(mk(":", "DK5EN-1", "1", "first group"))
    a(mk(":", "DK5EN-1", "DK5EN-14", "direct message"))
    a(mk(":", "DK5EN-1", "QB2XYZ", "no ssid on the destination"))
    a(mk(":", "DK5EN-1", "QB2XYZ-0", "ssid zero"))
    a(mk(":", "DK5EN-1", "QB2XYZ-07", "ssid with leading zero"))
    a(mk(":", "DK5EN-1", "QB2XYZABC", "service name above six characters"))
    a(mk(":", "DK5EN-1", "QB2XYZ-123", "service name with a three digit ssid"))
    # text: ack request, ids, flags, path
    a(mk(":", "DK5EN-1", "DK5EN-14", "please confirm{069", mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "DK5EN-14", "wrong counter{046", mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "QB2XYZ", "service ack request{999", mid=0x2A3B03E7))
    a(mk(":", "DK5EN-1", "*", "broadcast with brace{069", mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "DK5EN-14", "closing brace{045}", mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "*", "wide id counter 1005", mid=0x2A3B03ED))
    a(mk(":", "DK5EN-1", "DK5EN-14", "wide id, no ack request{005", mid=0x2A3B03ED))
    a(mk(":", "DK5EN-1", "*", "retry bits in the id", mid=0x2A3B0C45))
    a(mk(":", "DK5EN-1", "*", "every id bit set", mid=0xFFFFFFFF))
    a(mk(":", "DK5EN-1", "*", "id zero", mid=0))
    a(mk(":", "DK5EN-1", "DK5EN-14", "retry bits and ack request{069", mid=0x2A3B0C45))
    a(mk(":", "DK5EN-1", "DK5EN-14", "counter 1000 is no ack request{000", mid=0x2A3B03E8))
    a(
        mk(
            ":",
            "DK5EN-1,QA1ABC,DK5EN-92,DK5EN-90",
            "*",
            "relayed three times",
            hop=1,
            s=1,
            t=1,
            m=0,
            off=1,
        )
    )
    a(mk(":", "DK5EN-1,QA1ABC", "9999", "one relay", hop=7, m=0))
    a(mk(":", "DK5EN-1", "*", "", hop=0))
    a(mk(":", "DK5EN-1", "*", "x" * 195))
    a(
        mk(
            ":",
            "DK5EN-1",
            "*",
            "the quick brown fox jumps over the lazy dog and the cat sat on the mat today " * 2,
        )
    )
    a(mk(":", "DK5EN-1", "*", "{ping}", hop=0))
    a(mk(":", "DK5EN-1", "*", "{CET}2026-12-18 12:00:00", hop=0))
    a(mk(":", "DK5EN-1", "*", "Gr\u00fc\u00dfe aus M\u00fcnchen \u2603"))
    # text: via list in the destination, only the part after the last comma counts
    a(mk(":", "DK5EN-1", "DB0XYZ-1,DK5EN-14", "via direct message{069", mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "DB0XYZ,9999", "via group"))
    a(mk(":", "DK5EN-1", "DB0XYZ,DK5EN-92,*", "two vias, broadcast"))
    a(mk(":", "DK5EN-1", "DB0XYZ,QB2XYZABC", "via, service name"))
    a(mk(":", "DK5EN-14", "DB0XYZ,DK5EN-1", "DK5EN-1  :ack045"))
    a(mk(":", "DK5EN-1", "DB0XYZ,dk5en-14", "via, lower case destination"))
    a(mk(":", "DK5EN-1", "DB0XYZ,", "via, empty destination"))
    a(mk(":", "DK5EN-1", ",DK5EN-14", "empty via"))
    # text ack
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-1  :ack045", mid=0x2A3B0010))
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-1  :rej045"))
    a(mk(":", "DK5EN-14", "QB2XYZ", "QB2XYZ   :ack000"))
    a(mk(":", "DK5EN-14", "QB2XYZABC", "QB2XYZABC:ack999"))
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-1 :ack045"))  # wrong padding: plain text
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-1  :ack0045"))
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-9  :ack045"))  # 16 bytes, wrong call: plain text
    a(mk(":", "DK5EN-14", "DK5EN-1", "XK5EN-1  :ack045"))  # 16 bytes, first character differs
    a(mk(":", "DK5EN-14", "DK5EN-1", "DK5EN-1   :ack04"))  # 16 bytes, padding in the wrong place
    a(mk(":", "DK5EN-14", "9999", "DK5EN-1  :ack045"))  # group destination: plain text
    a(mk(":", "DK5EN-14", "RM1", "RM1      :ack001"))  # control text prefix: plain text
    # text refusals
    a(mk(":", "DK5EN-1", "0042", "leading zeros"))
    a(mk(":", "DK5EN-1", "0", "group zero"))
    a(mk(":", "DK5EN-1", "131072", "group too large"))
    a(mk(":", "DK5EN-1", "dk5en-14", "lower case destination"))
    a(mk(":", "DK5EN-1", "*", "x" * 196))
    a(mk(":", "dk5en-1", "*", "lower case sender"))
    a(mk(":", "DK5EN-100", "*", "three digit sender ssid"))
    a(mk(":", "DK5EN-1,qa1abc", "*", "lower case relay"))
    a(
        mk(
            ":",
            "DK5EN-1," + ",".join(f"QA{i:02d}AB" for i in range(15)),
            "*",
            "fifteen relays",
            hop=0,
        )
    )
    a(
        mk(
            ":",
            "DK5EN-1," + ",".join(f"QA{i:02d}AB" for i in range(16)),
            "*",
            "sixteen relays",
            hop=0,
        )
    )
    a(mk(":", "DK5EN-1", "*", "hop eight, clamped to seven", hop=8))
    a(mk(":", "DK5EN-1,QA1ABC", "9999", "hop fifteen, clamped to seven", hop=15, m=0))
    a(mk(":", "D", "*", "path with a one letter call"))
    # position: head, symbols, comment, name
    a(_pos(""))
    a(_pos("", head="0000.00N/00000.00E-"))
    a(_pos("", head="9000.00S\\18000.00W>"))
    a(_pos("", head="4825.35S/01147.19W!"))
    a(_pos("", head="9000.01N/01147.19E-"))
    a(_pos("", head="4825.35N/18000.01E-"))
    a(_pos("", head="4899.99N/01199.99E-"))
    a(_pos("", head="4825.35N/01147.19E "))
    a(_pos("", head="4825.35N/01147.19E\x7f"))
    a(_pos("test comment"))
    a(_pos("a" * 31))
    a(_pos("a" * 32))
    a(_pos("Werner#DK5EN"))
    a(_pos("#Name"))
    a(_pos("#"))  # empty name: not reversible
    a(_pos("one#two#three"))
    a(_pos("#" + "n" * 31))
    a(_pos("#" + "n" * 32))
    a(mk("!", "DK5EN-1", "9999", POS + "x", hop=2))
    # position: every field, missing versus zero
    a(_pos("/B=000"))
    a(_pos("/B=100"))
    a(_pos("/B=7"))
    a(_pos("/B=127"))
    a(_pos("/B=128"))
    a(_pos("/B=-1"))
    a(_pos("/A=000000"))
    a(_pos("/A=001234"))
    a(_pos("/A=-4000"))
    a(_pos("/A=258143"))
    a(_pos("/A=258144"))
    a(_pos("/N5"))
    a(_pos("/N0"))
    a(_pos("/N=7"))
    a(_pos("/N127"))
    a(_pos("/N128"))
    a(_pos("/P=0.0"))
    a(_pos("/P=1013.2"))
    a(_pos("/P=1638.3"))
    a(_pos("/P=1638.4"))
    a(_pos("/H=0.0"))
    a(_pos("/H=55.5"))
    a(_pos("/H=102.3"))
    a(_pos("/T=0.0"))
    a(_pos("/T=-12.5"))
    a(_pos("/T=-0.0"))
    a(_pos("/T=21.5"))
    a(_pos("/T=-55.0"))
    a(_pos("/T=-55.1"))
    a(_pos("/T=354.5"))
    a(_pos("/T=354.6"))
    a(_pos("/O=0.0"))
    a(_pos("/O=19.9"))
    a(_pos("/F=0"))
    a(_pos("/F=-500"))
    a(_pos("/F=15883"))
    a(_pos("/F=15884"))
    a(_pos("/Q=0.0"))
    a(_pos("/Q=1015.0"))
    a(_pos("/G=0.0"))
    a(_pos("/G=12.5/V=3"))
    a(_pos("/G=13107.1"))
    a(_pos("/G=13107.2"))
    a(_pos("/C=0"))
    a(_pos("/C=420/V=2"))
    a(_pos("/C=65535"))
    a(_pos("/C=65536"))
    a(_pos("/U=0.00"))
    a(_pos("/U=5.12/I=100.5/V=5"))
    a(_pos("/U=5.1"))
    a(_pos("/U=5.123"))
    a(_pos("/I=0.0"))
    a(_pos("/I=-20.5"))
    a(_pos("/I=26214.3"))
    a(_pos("/I=26214.4"))
    a(_pos("/R=9999;"))
    a(_pos("/R=1;2;3;4;5;6;"))
    a(_pos("/R=1;2;3;4;5;6;7;"))
    a(_pos("/R=0;"))
    a(_pos("/R=131071;"))
    a(_pos("/R=131072;"))
    a(_pos("/R=9999"))
    a(_pos("/R="))
    a(_pos("/D=00000000"))
    a(_pos("/D=10100101"))
    a(_pos("/D=1010010"))
    a(_pos("/D=10100102"))
    a(_pos("/Y=1"))
    a(_pos("/S=0.0"))
    a(_pos("/S=5.3"))
    a(_pos("/S=25.5"))
    a(_pos("/S=25.6"))
    a(_pos("/S=5.30"))
    a(_pos("/S=-1.0"))
    a(_pos("/S=5.3/S=1.0"))
    a(_pos("/B=090/S=5.3/T=21.5"))
    a(_pos("Werner#DK5EN/S=11.2"))
    a(mk("!", "DK5EN-1", "DB0XYZ,*", POS + "/B=090", hop=2))
    a(mk("!", "DK5EN-1", "DB0XYZ,9999", POS, hop=2))
    a(_pos("/Y=0"))
    a(_pos("/V=2"))
    a(_pos("/V=3"))
    a(_pos("/V=5"))
    a(_pos("/V=4"))
    a(_pos("/V=1/G=1.0"))
    a(_pos("/S=5"))
    a(_pos("/S="))
    a(_pos("/Z=1"))
    a(
        _pos(
            "/B=090/A=000321/P=1013.2/H=55.5/T=21.5/O=19.9/F=312/Q=1015.0/G=0.5/C=420/U=5.12/I=100.5"
        )
    )
    a(_pos("/R=9999;20;/D=00000011/Y=1/V=5/U=5.00", s=1, off=1))
    a(_pos("/T=21.5/B=090/A=000321"))  # sender order is not kept
    a(_pos("/B=090/B=091"))
    a(_pos("Werner#DK5EN/B=090/T=21.5", mid=0x2A3B03ED))
    a(_pos("/T=21.5/B=100/T=1.0"))
    # HEY and HN
    a(mk("@", "DK5EN-1", "H", "R"))
    a(mk("@", "DK5EN-1", "H", "R0;", hop=0))
    a(mk("@", "DK5EN-1", "HG", "R12;5,118,7;", hop=0))
    a(mk("@", "DK5EN-1", "H", "R5;118,7;"))
    a(mk("@", "DK5EN-1", "H", "R127;3,0,-32;120,31;7,255,0;"))
    a(mk("@", "DK5EN-1", "H", "R5;3,120,-7;", hop=1, s=1))
    a(mk("@", "DK5EN-1", "H", "R5;" + "118,7;" * 15))
    a(mk("@", "DK5EN-1", "H", "R5;" + "118,7;" * 16))
    a(mk("@", "DK5EN-1", "H", "R5;118,7;", sub="#", hw=9, fw=41))
    a(mk("@", "DK5EN-1", "H", "R5;118,7;", sub=" "))
    a(mk("@", "DK5EN-1", "H", "R5;118,7;", sub="\x7f"))
    a(mk("@", "DK5EN-1", "H", "R05;"))
    a(mk("@", "DK5EN-1", "H", "R128;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,32;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,-33;"))
    a(mk("@", "DK5EN-1", "H", "R5;256,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;128,118,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,-0;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,7"))
    a(mk("@", "DK5EN-1", "H", "R5;,118,7;"))
    a(mk("@", "DK5EN-1", "H", "hello"))
    a(mk("@", "DK5EN-1", "H", ""))
    a(mk("@", "DK5EN-1", "H", "R5; 118,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;10, 5,5;"))
    a(mk("@", "DK5EN-1", "H", "R5;10,  5, -5;"))
    a(mk("@", "DK5EN-1", "H", "R  5;  118, 7;"))
    a(mk("@", "DK5EN-1", "H", "R 118,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;1 8,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,- 7;"))
    a(mk("@", "DK5EN-1", "H", "R5;118,7; "))
    a(mk("@", "DK5EN-1", "H", "R5 ;118,7;"))
    a(mk("@", "DK5EN-1", "H", "R5;0,118,7;"))  # count 0 is a known count
    a(mk("@", "DK5EN-1", "H", "R5;0,118,7;0,90,-3;"))
    a(
        mk("@", "DK5EN-1,QA1ABC", "H", "R5;118,7;3,100,2;", hop=2, hw=43, lasthw=0x80 | 9)
    )  # relayed, other LASTHW
    a(mk("@", "DK5EN-1,QA1ABC", "HG", "R5;118,7;", hop=2, hw=9, lasthw=0x80 | 43))
    a(mk("@", "DK5EN-1", "H", "R5;118,7;", hop=12, hw=0, fw=0))
    a(mk("@", "DK5EN-1", "DB0XYZ,H", "R5;118,7;"))
    a(mk("@", "DK5EN-1", "DB0XYZ,HG", "R5;118,7;"))
    a(mk("@", "DK5EN-1", "XY", "R5;"))
    a(mk("@", "DK5EN-1", "ABCD", "R5;"))
    a(mk("@", "DK5EN-1", "HN", "R12;N0;", hop=0))
    a(mk("@", "DK5EN-1", "DB0XYZ,HN", "R12;N0;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N2;DK5EN-14,5;QA1ABC,-7;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N2+;DK5EN-14,5;QA1ABC-3,-7;", hop=0, mid=0x2A3B03ED))
    a(mk("@", "DK5EN-1", "HN", "R3;N2;DK5EN-14,5;DK5EN-14,6;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R8;N8;" + "".join(f"QA{i}AB,{i};" for i in range(8)), hop=0))
    a(mk("@", "DK5EN-1", "HN", "R9;N9;" + "".join(f"QA{i}AB,{i};" for i in range(9)), hop=0))
    a(mk("@", "DK5EN-1", "HN", "R3;N2;DK5EN-14,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R128;N0;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;dk5en-14,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,128;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,-128;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,-129;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,5", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,5;extra", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N2;DK5EN-14,98,5;QA1ABC,116,-7;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N2;DK5EN-14,98,5;QA1ABC,-7;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,256,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,0098,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,-98,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N1;DK5EN-14,3,98,5;", hop=0))
    a(mk("@", "DK5EN-1", "HN", "R12;N0;", hop=1))
    a(mk("@", "DK5EN-1,QA1ABC", "HN", "R12;N0;", hop=0))
    a(mk("@", "dk5en-1", "HN", "R12;N0;", hop=0))
    # gateway ACK
    a(ack(0x11223344, 0x2A3B0045, hop=0))
    a(ack(0x11223344, 0x2A3B0045, hop=3))
    a(ack(0x11223344, 0x0012300A, hop=7))
    a(ack(0x11223344, 0x0ABCD045, hop=0))
    a(ack(0x11223344, 0x2A3B03E7, hop=0))
    a(ack(0x11223344, 0x2A3B03E8, hop=1))
    a(ack(0x11223344, 0xFFFFFFFF, hop=7))
    a(ack(0xFFFFFFFF, 0, hop=0))
    a(ack(0x11223344, 0x2A3B0045, hop=8))
    a(ack(0x11223344, 0x2A3B0045, hop=15))
    a(ack7(0x11223344))
    # text: priority marker and text part prefix (MeshCom 4 form), then near misses that stay plain text
    for pay in (
        "[EMCOM] help",
        "[EMCOM!] help now",
        "(2/3) middle part",
        "[EMCOM] (1/2) first",
        "[EMCOM!] (16/16) last",
    ):
        a(mk(":", "DK5EN-1", "9999", pay))
        a(mk(":", "DK5EN-1", "*", pay))
    for pay in ("[EMCOM] help{069", "[EMCOM!] (2/3) both{069", "(2/3) part{069"):
        a(mk(":", "DK5EN-1", "DK5EN-14", pay, mid=0x2A3B0045))
        a(mk(":", "DK5EN-1", "QB2XYZ", pay, mid=0x2A3B0045))
    a(mk(":", "DK5EN-1", "9999", "(10/12) two digits each"))
    a(mk(":", "DK5EN-1", "9999", "(2/3) " + "x" * 195))
    a(mk(":", "DK5EN-1", "9999", "[EMCOM!] (16/16) " + "x" * 195))
    a(mk(":", "DK5EN-1", "9999", "(2/3) " + "x" * 196))
    a(mk(":", "DK5EN-1", "9999", "[EMCOM] " + "x" * 195))
    a(mk(":", "DK5EN-1", "9999", "(2/3) counter above 999", mid=0x2A3B03E8))
    a(mk(":", "DK5EN-1", "9999", "[EMCOM] counter above 999", mid=0x2A3B03E8))
    a(mk(":", "DK5EN-1", "9999", "(2/3) counter 999", mid=0x2A3B03E7))
    for pay in (
        "(0/3) zero",
        "(4/3) past the end",
        "(1/1) single",
        "(1/17) too many",
        "(01/3) leading zero",
        "(1/03) leading zero",
        "(1/3)x no space",
        "(1/3)  two spaces",
        "(1/3) ",
        "(1/3)",
        "(1/",
        "(a/3) letter",
        "(1/3 ) space",
        "( 1/3) space",
        "(100/3) three digits",
        "(1/3) (1/3) twice",
        "[emcom] lower case",
        "[EMCOM]x no space",
        "[EMCOM]  two spaces",
        "[EMCOM] ",
        "[EMCOM!]",
        "[EMCOM!] ",
        "[EMCOM!!] two",
        "[EMCOM ] x",
        "[EMCOM]",
        "EMCOM] x",
        " [EMCOM] x",
        "x [EMCOM] x",
        "x (1/3) x",
        "(1/3) [EMCOM] marker behind prefix",
        "[EMCOM] [EMCOM] twice",
        "[EMCOM] (1/3) ",
        "{ping}",
        "{CET}",
        "RM1 x",
        "[EMCOM] RM1 x",
    ):
        a(mk(":", "DK5EN-1", "9999", pay))
    for pay in ("[EMCOM] {069", "(2/3) {069", "[EMCOM!] (2/3) {069", "[EMCOM] ", "(1/1) x{069"):
        a(mk(":", "DK5EN-1", "DK5EN-14", pay, mid=0x2A3B0045))
    a(mk(":", "DK5EN-1,QA1ABC", "9999", "[EMCOM!] (3/3) relayed", hop=2, s=1))
    return fr


def _raw_pairs(lines: list[tuple[str, str]]) -> list[str]:
    return [f"{h}|{r}" for h, r in lines]


# Raw frames the log format cannot carry, and frames the C++ code refuses although Python converts them.
def hand_pairs() -> list[tuple[str, str]]:
    base = build_raw(mk(":", "DK5EN-1", "*", "hello"))
    pos = mk("!", "DK5EN-1", "*", POS, hop=2)
    assert base is not None
    out: list[tuple[str, str]] = []

    def raw(frame: Frame, payload: str, why: str) -> None:
        g = dataclasses.replace(frame, payload=payload)
        r = build_raw(g)
        assert r is not None
        out.append((r.hex().upper(), "!" + why))

    for tail in ("/B=090junk", "/B=090/xyz/T=1.0", "/N5abc", "/B=090 ", "/T=1.0/Nx", "/B=090/"):
        raw(pos, POS + tail, "pos_form")  # Python skips what it cannot read; the C++ code refuses
    hey = mk("@", "DK5EN-1", "H", "R5;118,7;", sub="#")
    for odd in ("~", "\0"):  # receivers read both back as '#'
        r = build_raw(dataclasses.replace(hey, fw_sub=odd))
        assert r is not None
        out.append((r.hex().upper(), expected(hey)))
    out.append(("3C" + base.hex().upper()[2:], "!aprs"))  # LoRa APRS track frame
    out.append(("42" + base.hex().upper()[2:], "!frame"))
    out.append((base.hex().upper()[:12], "!frame"))
    out.append(("41", "!frame"))
    out.append(("41" + "00" * 10, "!frame"))
    out.append(
        ("41" + "00" * 13, "!frame")
    )  # 14 bytes, no server flag: handleACK() does not take it
    a12 = ack(0x11223344, 0x2A3B0045, hop=3)
    raw12 = build_raw(a12)
    assert raw12 is not None
    want = expected(a12)
    for tail in (
        "01",
        "0102",
        "010203",
        "01020304FF",
        "00" * 40,
    ):  # 13, 14, 15 and more bytes: same ACK
        out.append((raw12.hex().upper() + tail, want))
    out.append(
        (raw12[:11].hex().upper() + "03" + "A1B2C3", want)
    )  # 15 bytes with the 3 byte appendix, byte 11 = 3
    out.append(
        (raw12[:11].hex().upper() + "03", want)
    )  # appendix announced, not there: a 12 byte ACK
    out.append((raw12[:11].hex().upper() + "0399", want))
    out.append(
        (raw12[:5].hex().upper() + f"{raw12[5] & 0x7F:02X}" + raw12[6:].hex().upper(), "!frame")
    )  # no server flag
    out.append(
        (raw12[:5].hex().upper() + f"{raw12[5] | 0x10:02X}" + raw12[6:].hex().upper(), "!hop")
    )  # bit 4 set
    out.append(
        (
            raw12[:5].hex().upper() + f"{raw12[5] | 0x40:02X}" + raw12[6:].hex().upper() + "010203",
            "!hop",
        )
    )
    out.append((base.hex().upper().replace("3E", "20", 1), "!frame"))  # no '>'
    out.append((base[: base.index(0)].hex().upper(), "!frame"))  # no payload terminator
    return out


def golden_text() -> str:
    body: list[str] = []
    for f in golden_frames() + rm_frames():
        r = build_raw(f)
        assert r is not None, f
        body.append(f"{r.hex().upper()}|{expected(f)}")
    body += _raw_pairs(hand_pairs())
    head = (
        "# MeshCom 4 -> MeshCom 5 pairs for src/mc5_from_mc4.cpp, generated by tools/lora_corpus/mc5_pairs.py golden. Do not edit by hand.\n"
        "# Lines: '<mc4 hex>|<mc5 hex>' or '<mc4 hex>|!<reason>' (word of mc5SkipName).\n"
        "# Callsigns are DK5EN-x and Q-prefix ones, texts are invented.\n"
    )
    return head + "\n".join(body) + "\n"


# ---------------------------------------------------------------- corpus


def run_corpus(roots: list[Path], out: Path, max_lines: int) -> str:
    """Write one pair line per distinct frame to `out` (mode 600), return counts only."""
    seen: set[bytes] = set()
    counts: Counter[str] = Counter()
    fd = os.open(out, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as fh:
        for _i, _src, _res, f, _ts, _dated in iter_corpus(discover(roots)):
            counts["frames"] += 1
            raw = build_raw(f)
            if raw is None:
                counts["unbuildable"] += 1
                continue
            key = hashlib.blake2b(raw, digest_size=12).digest()
            if key in seen:
                counts["duplicate"] += 1
                continue
            if len(seen) >= max_lines:
                counts["over_cap"] += 1
                continue
            seen.add(key)
            try:
                res = expected(f)
            except Exception as exc:  # noqa: BLE001 - counted by class, the message may hold data
                counts[f"internal {type(exc).__name__}"] += 1
                continue
            fh.write(f"{raw.hex().upper()}|{res}\n")
            counts["written"] += 1
    os.chmod(out, 0o600)
    return "\n".join(f"{k}: {v}" for k, v in sorted(counts.items()))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("golden", help="write test/golden/mc5/from_mc4.txt")
    g.add_argument("--path", type=Path, default=GOLDEN)
    c = sub.add_parser(
        "corpus", help="local captures to pair lines outside the repo; prints counts only"
    )
    c.add_argument("paths", nargs="*", type=Path, help="default: logs/ and ~/meshlog")
    c.add_argument("--out", type=Path, required=True)
    c.add_argument("--max", type=int, default=5_000_000, help="distinct frame cap")
    a = ap.parse_args(argv)
    if a.cmd == "golden":
        a.path.write_text(golden_text())
        return 0
    print(run_corpus(a.paths or default_roots(), V.check_out_path(a.out), a.max))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
