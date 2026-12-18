"""Tests for the MC4 -> MC5 pair generator (tools/lora_corpus/mc5_pairs.py) and its golden file.

Golden file: test/golden/mc5/from_mc4.txt, read by test/test_mc5_from_mc4. Every callsign here is invented.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus import mc5_frame as M  # noqa: E402
from lora_corpus import mc5_pairs as P  # noqa: E402

REPO = TOOLS.parent
GOLDEN = REPO / "test" / "golden" / "mc5" / "from_mc4.txt"
PAIRS = [
    ln.split("|") for ln in GOLDEN.read_text().splitlines() if "|" in ln and not ln.startswith("#")
]


def test_golden_file_equals_the_generator() -> None:
    assert GOLDEN.read_text() == P.golden_text(), (
        "run: python3 -m lora_corpus.mc5_pairs golden (in tools/)"
    )


def test_golden_covers_every_reason_and_enough_pairs() -> None:
    assert len(PAIRS) >= 60
    reasons = {b[1:] for _, b in PAIRS if b.startswith("!")}
    assert reasons == set(P.REASONS)
    assert sum(1 for _, b in PAIRS if not b.startswith("!")) >= 40


@pytest.mark.parametrize("pair", [p for p in PAIRS if not p[1].startswith("!")])
def test_converted_side_is_a_valid_mc5_frame(pair: list[str]) -> None:
    data = bytes.fromhex(pair[1])
    assert M.encode(M.decode(data)) == data


def test_reason_words_match_the_cpp_name_table() -> None:
    src = (REPO / "src" / "mc5_from_mc4.cpp").read_text()
    table = re.search(r"names\[MC5_SKIP_COUNT\] = \{(.*?)\};", src, re.S)
    assert table is not None
    words = re.findall(r'"([^"]+)"', table[1])
    assert words == ["?", *P.REASONS]


def test_raw_builder_round_trips_the_wire_layout() -> None:
    f = P.mk(":", "DK5EN-1,QA1ABC", "9999", "hello", hop=3, s=1, m=0, off=1)
    raw = P.build_raw(f)
    assert raw is not None
    assert raw[0:1] == b":" and raw[5] == 0x80 | 0x20 | 3
    assert raw[1:5] == (0x2A3B0045).to_bytes(4, "little")
    assert raw.endswith(b"~") and raw[-4] == 40  # FW, LASTHW, sub, end marker
    assert int.from_bytes(raw[-6:-4], "big") == sum(raw[:-6]) & 0xFFFF


def test_corpus_output_path_inside_the_repo_is_refused() -> None:
    with pytest.raises(SystemExit):
        P.V.check_out_path(REPO / "from_mc4_corpus.txt")


def _conv(payload: str, dest: str = "9999", mid: int = 0x2A3B0045) -> M.Frame:
    return P.V.convert(P.mk(":", "DK5EN-1", dest, payload, mid=mid))


@pytest.mark.parametrize(
    ("payload", "prio", "part", "total", "text"),
    [
        ("[EMCOM] a", 1, None, None, b"a"),
        ("[EMCOM!] a", 2, None, None, b"a"),
        ("(2/3) a", 0, 2, 3, b"a"),
        ("[EMCOM!] (16/16) a", 2, 16, 16, b"a"),
        ("[EMCOM] (1/2)  a", 1, 1, 2, b" a"),
        ("(1/3) (1/3) a", 0, 1, 3, b"(1/3) a"),
        ("(1/3) [EMCOM] a", 0, 1, 3, b"[EMCOM] a"),
        ("[EMCOM] [EMCOM] a", 1, None, None, b"[EMCOM] a"),
    ],
)
def test_markers_are_stripped(
    payload: str, prio: int, part: int | None, total: int | None, text: bytes
) -> None:
    fr = _conv(payload)
    assert (fr["prio"], fr.get("part"), fr.get("total"), fr["text"]) == (prio, part, total, text)
    assert fr["type"] == (0 if part is None else 6)


@pytest.mark.parametrize(
    "payload",
    [
        "(0/3) a", "(4/3) a", "(1/1) a", "(1/17) a", "(01/3) a", "(1/3)a", "(1/3) ", "[emcom] a",
        "[EMCOM]a", "[EMCOM] ", "[EMCOM!] ", "x [EMCOM] a", "x (1/3) a", "[EMCOM!!] a",
    ],
)  # fmt: skip
def test_near_misses_stay_text(payload: str) -> None:
    fr = _conv(payload)
    assert fr["type"] == 0 and fr["prio"] == 0 and fr["text"] == payload.encode()


def test_dm_ack_request_and_counter_limit() -> None:
    fr = _conv("[EMCOM!] (2/3) dm{069", dest="DK5EN-14")
    assert (fr["type"], fr["prio"], fr["ackreq"], fr["text"]) == (6, 2, 1, b"dm")
    fr = _conv("(2/3) {069", dest="DK5EN-14")  # nothing behind the prefix
    assert (fr["type"], fr["ackreq"], fr["text"]) == (0, 1, b"(2/3) ")
    fr = _conv("[EMCOM] (2/3) a", mid=0x2A3B03E8)  # counter 1000: priority only
    assert (fr["type"], fr["prio"], fr["text"]) == (0, 1, b"(2/3) a")


# ---------------------------------------------------------------- remote management (type 24)

TAG = "0123456789abcdef"


def _rm(payload: str, dest: str = "DK5EN-90", mid: int = 0x2A3B0045) -> M.Frame:
    return P.V.convert(P.mk(":", "DK5EN-1", dest, payload, mid=mid))


def test_every_command_converts_with_its_list_number() -> None:
    for no, name in enumerate(M.RM_COMMANDS, 1):
        ctr = 0 if name == "sync" else 40 + no
        for args in ("", "a2 on", "n" * 39):
            text = f"RM1 {ctr} {name}{' ' + args if args else ''} {TAG}"
            fr = _rm(text)
            assert fr["type"] == 24 and fr["cmd"] == no and fr["reply"] == 0 and fr["res"] == 0
            assert (fr["ctr"], fr["text"], fr["tag"]) == (ctr, args.encode(), bytes.fromhex(TAG))
            assert fr["to"] == "call:DK5EN:90" and fr["prio"] == 0 and fr["id"] == 0x2A3B0045


def test_replies_convert_without_a_number() -> None:
    fr = _rm(f"RM1 1 ok rebooting {TAG}")
    assert (fr["type"], fr["reply"], fr["cmd"], fr["res"], fr["text"]) == (
        24,
        1,
        0,
        0,
        b"rebooting",
    )
    fr = _rm(f"RM1 44 err range 0..22 {TAG}")
    assert (fr["reply"], fr["res"], fr["ctr"], fr["text"]) == (1, 1, 44, b"range 0..22")
    assert _rm(f"RM1 3 ok {'x' * 105} {TAG}")["text"] == b"x" * 105
    assert _rm(f"RM1 0 ok ctr=1 v=4.40a {TAG}")["ctr"] == 0


def test_vectors_of_remote_cmd_vectors_json_convert() -> None:
    import json

    vec = json.loads(P.RM_VECTORS.read_text())
    for c in vec["commands"]:
        fr = _rm(c["dm_text"])
        if c["cmd"] in M.RM_COMMANDS:
            assert fr["type"] == 24 and fr["cmd"] == M.RM_COMMANDS.index(c["cmd"]) + 1
            assert fr["text"] == c["args"].encode() and fr["ctr"] == c["ctr"]
            assert fr["tag"] == bytes.fromhex(c["tag"])
        else:
            assert fr["type"] == 0
    for r in vec["replies"]:
        fr = _rm(r["reply_text"])
        assert fr["type"] == 24 and fr["reply"] == 1 and fr["tag"] == bytes.fromhex(r["reply_tag"])


@pytest.mark.parametrize(
    "payload",
    [
        f"RM1 5 dfu {TAG}", f"RM1 5 Reboot {TAG}", f"RM1 05 reboot {TAG}", f"RM1 0 reboot {TAG}",
        f"RM1 4294967296 reboot {TAG}", f"RM1 5a reboot {TAG}", f"RM1  5 reboot {TAG}", f"RM1 5  reboot {TAG}",
        f"RM1 5 setout  a2 on {TAG}", f"RM1 5 setout a2  on {TAG}", f"RM1 5 reboot  {TAG}",
        f"RM1 5 reboot {TAG.upper()}", "RM1 5 reboot 0123456789abcde", "RM1 5 reboot 0123456789abcdef0",
        "RM1 5 reboot", f"RM1 5 ok {TAG}", f"RM1 5 ok  x {TAG}", f"RM1 5 OK x {TAG}",
        f"RM1 5 name {'n' * 40} {TAG}", f"RM1 5 ok {'z' * 106} {TAG}", f"RM1 5 reboot {TAG}{{069",
        f"[EMCOM] RM1 5 reboot {TAG}", f"(1/2) RM1 5 reboot {TAG}", f" RM1 5 reboot {TAG}",
        f"rm1 5 reboot {TAG}", f"RM1 5 name \u00e4 {TAG}",
    ],
)  # fmt: skip
def test_rm_near_misses_stay_type_0_text(payload: str) -> None:
    fr = _rm(payload)
    assert fr["type"] in (0, 6) and "cmd" not in fr


@pytest.mark.parametrize("dest", ["*", "9999", "QB2XYZABC", "QB2XYZ-123"])
def test_rm_to_no_station_stays_text(dest: str) -> None:
    assert _rm(f"RM1 5 reboot {TAG}", dest=dest)["type"] == 0


def test_rm_counter_above_999_changes_nothing() -> None:
    assert _rm(f"RM1 5 reboot {TAG}", mid=0x2A3B03E8)["type"] == 24
