"""Tests for tools/lora_corpus: parser, ToA formula, deduplication, statistics.

Every log line here is invented; call signs use the DK5EN / DL0ABC style test patterns and the
texts are made up.
"""

from __future__ import annotations

import json
import sys
import zipfile
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus import cli  # noqa: E402
from lora_corpus.corpus import DayTracker, discover, iter_corpus  # noqa: E402
from lora_corpus.parse import (  # noqa: E402
    FIXED_BYTES,
    KIND_ACK,
    KIND_AT_OTHER,
    KIND_BAD,
    KIND_CTRL,
    KIND_HEY,
    KIND_MALFORMED,
    KIND_POS,
    KIND_RXERR,
    KIND_TXT,
    KIND_TXT_ACK,
    Frame,
    parse_line,
    parse_stamp,
)
from lora_corpus.stats import (  # noqa: E402
    CorpusStats,
    PosStats,
    hist_summary,
    is_emoji,
    percentile,
)
from lora_corpus.toa import (  # noqa: E402
    MC_PREAMBLE,
    MC_PREAMBLE_FALLBACK,
    TOA_S,
    TOA_S_P32,
    lora_toa_s,
    toa_for,
)

TRAILER = "HW:43 MOD:8/8 FCS:15BC FW:40:a LH:AB"


def make_len(path: str, dest: str, payload: str) -> int:
    return FIXED_BYTES + len(path) + len(dest) + len(payload.encode("utf-8"))


def line(
    tag: str,
    ftype: str,
    path: str,
    dest: str,
    payload: str,
    msg_id: str = "D21E20C9",
    stamp: str = "2026-11-15 00:04:55.281  00:04:54",
    hop: str = "04",
) -> str:
    n = make_len(path, dest, payload)
    return (
        f"{stamp} {tag} {n:03d} {ftype} x{msg_id} H{hop} S1 T0 M01 "
        f"{path}>{dest}{ftype}{payload} {TRAILER}"
    )


# ----------------------------------------------------------------- ToA


def test_toa_reference_sf7_bw125() -> None:
    # Semtech calculator: SF7 BW125 CR4/5 preamble 8, 10 byte payload, explicit header, CRC.
    assert lora_toa_s(10, sf=7, bw_hz=125_000, cr_den=5, preamble=8) == pytest.approx(0.041216)


def test_toa_reference_sf12_ldro() -> None:
    # SF12 BW125 enables low data rate optimisation: 991.232 ms for 10 bytes at CR4/5, preamble 8.
    assert lora_toa_s(10, sf=12, bw_hz=125_000, cr_den=5, preamble=8) == pytest.approx(0.991232)


def test_toa_preamble_32_matches_firmware_comment() -> None:
    # src/configuration_global.h:461: "SF11 BW250 CR6 255 Bytes, Preamble 32: ToA ~2,7s"
    assert lora_toa_s(255, preamble=MC_PREAMBLE_FALLBACK) == pytest.approx(2.67264)
    assert toa_for(255, TOA_S_P32) == pytest.approx(2.67264)


def test_toa_fleet_profile_is_eu8_preamble_8() -> None:
    # src/country_profile.cpp:90 "EU8 (preamble 8)": 8 + 4.25 + 290 symbols of 8.192 ms.
    assert MC_PREAMBLE == 8 and MC_PREAMBLE_FALLBACK == 32
    assert lora_toa_s(255) == pytest.approx(302.25 * 0.008192)
    assert toa_for(255) == pytest.approx(2.47603, abs=1e-4)
    assert toa_for(900) == toa_for(255)
    # the preamble is the only difference between the two tables: 24 symbols
    assert TOA_S_P32[100] - TOA_S[100] == pytest.approx(24 * 0.008192)


def test_toa_steps_and_fixed_cost() -> None:
    # No payload still costs the preamble and header: (8 + 4.25 + 8) symbols of 8.192 ms.
    assert TOA_S[0] == pytest.approx(20.25 * 0.008192)
    assert TOA_S_P32[0] == pytest.approx(44.25 * 0.008192)
    # Every step is a whole number of 6 symbol blocks.
    steps = {round((TOA_S[n + 1] - TOA_S[n]) / 0.008192) for n in range(255)}
    assert steps == {0, 6}


def test_toa_rejects_bad_coding_rate() -> None:
    with pytest.raises(ValueError):
        lora_toa_s(10, cr_den=4)


# ----------------------------------------------------------------- parser


def test_parse_text_frame() -> None:
    f = parse_line(line("TX-LoRa ", "<", "DL0ABC-1,DK5EN-98", "*", "hello").replace("<", ":"))
    assert f is not None
    assert (f.direction, f.kind, f.ftype) == ("TX", KIND_TXT, ":")
    assert f.path == ("DL0ABC-1", "DK5EN-98")
    assert f.dest == "*"
    assert f.payload == "hello"
    assert f.msg_id == 0xD21E20C9
    assert f.hop == 4 and f.flag_s == 1
    assert (f.hw, f.mod, f.country, f.fcs, f.fw, f.fw_sub, f.lasthw) == (
        43, 8, 8, 0x15BC, 40, "a", 0xAB,
    )
    assert f.len_ok
    assert f.length == FIXED_BYTES + len("DL0ABC-1,DK5EN-98") + 1 + 5
    assert f.origin == "DL0ABC-1" and f.relays == 1


def test_length_reconstruction_counts_utf8_bytes() -> None:
    f = parse_line(line("MH-LoRa", ":", "DL0ABC-1", "262", "grüße \U0001f600"))
    assert f is not None and f.len_ok
    assert f.payload_bytes == len("grüße ".encode()) + 4


def test_length_mismatch_is_flagged_not_dropped() -> None:
    text = line("MH-LoRa", ":", "DL0ABC-1", "*", "abc").replace(" 02", " 99", 1)
    text = text.replace("MH-LoRa 0", "MH-LoRa 1")
    f = parse_line(text)
    assert f is not None and not f.len_ok and f.kind == KIND_TXT


def test_parse_position_frame() -> None:
    payload = "4801.05N\\01147.19E-Test#DK5EN/B=100/A=001759/N3/R=262;20;"
    f = parse_line(line("MH-LoRa:", "!", "DL0ABC-1,DL0ABC-2", "*", payload))
    assert f is not None and f.kind == KIND_POS and f.len_ok
    assert f.payload == payload


def test_parse_hey_frame_and_other_at() -> None:
    f = parse_line(line("TX-LoRa ", "@", "DK5EN-98", "HG", "R3;"))
    assert f is not None and f.kind == KIND_HEY and f.dest == "HG"
    g = parse_line(line("TX-LoRa ", "@", "DK5EN-98", "WX", "12.5;"))
    assert g is not None and g.kind == KIND_AT_OTHER


def test_parse_text_subkinds() -> None:
    ack = parse_line(line("MH-LoRa", ":", "DL0ABC-1", "DK5EN-98", "DK5EN-98 :ack063"))
    assert ack is not None and ack.kind == KIND_TXT_ACK
    for payload in ("{CET}2026-11-15 00:04:55", "{SET}4;2;", "{ping}", "RM1 0 sync abcd"):
        c = parse_line(line("MH-LoRa", ":", "DL0ABC-1", "*", payload))
        assert c is not None and c.kind == KIND_CTRL, payload
    chat = parse_line(line("MH-LoRa", ":", "DL0ABC-1", "DK5EN-98", "see you {063"))
    assert chat is not None and chat.kind == KIND_TXT


def test_parse_binary_ack_12_and_7() -> None:
    f = parse_line("13:28:36 TX-Lora  012 A x001453FA H83 xF83120B4 01 00")
    assert f is not None and f.kind == KIND_ACK and f.direction == "TX"
    assert (f.length, f.msg_id, f.hop, f.acked_id, f.ack_level) == (12, 0x1453FA, 3, 0xF83120B4, 1)
    assert f.tod == 13 * 3600 + 28 * 60 + 36
    g = parse_line("2026-10-31 06:31:10.548  06:31:09 [LOG] 007 A x7DD601F8 H80 01 RSSI:-1 SNR:2")
    assert g is not None and g.kind == KIND_ACK and g.length == 7 and g.direction == "MH"
    assert g.rssi == -1 and g.snr == 2


def test_parse_log_format_with_rssi_trailer() -> None:
    f = parse_line(
        "2026-10-31 06:31:08.000  06:31:07 [LOG] 047 @ xEA37512E H03 S0 T0 M01 "
        f"DL0ABC-13,DL0ABC-14>H@R8;92,6; {TRAILER} RSSI:-111 SNR:-5 DUP:n OWN:- t=84925"
    )
    assert f is not None and f.direction == "MH" and f.kind == KIND_HEY
    assert f.payload == "R8;92,6;" and (f.rssi, f.snr) == (-111, -5)


def test_parse_bad_and_error_lines() -> None:
    bad = parse_line(
        "2026-10-31 11:04:55.941  11:04:55 [LOG] 000 . x00000000 H02 S0 T0 M00 >. "
        "HW:09 MOD:8/8 FCS:0000 FW:40:a LH:89 RSSI:-98 SNR:-7 DUP:d OWN:- t=15768513"
    )
    assert bad is not None and bad.kind == KIND_BAD
    err = parse_line("00:00:00 [LOG] ERR rssi=-102 snr=-19 len=0 ferr=0 t=15556")
    assert err is not None and err.kind == KIND_RXERR


def test_parse_ignores_non_frame_lines() -> None:
    for text in (
        "2026-09-02 23:45:32.685  23:45:31 [LOG] TX x1AE1E0D4 @ H02 prio=5 src=o len=30 t=1",
        "[20690.14h.39m.34s.631] [LoRa]...Received packet: RSSI: -85 dBm",
        "2026-10-31 10:03:20.505  [MC-TEST] RX_FRAME len=108 hex=4041",
        "plain text",
        "",
    ):
        assert parse_line(text) is None


def test_parse_malformed_addressing() -> None:
    f = parse_line(line("MH-LoRa", ":", "OE3ÿþ-1", "*", "x"))
    assert f is not None and f.kind == KIND_MALFORMED
    g = parse_line("MH-LoRa 050 : xD21E20C9 H04 S1 T0 M01 no-trailer-here")
    assert g is not None and g.kind == KIND_MALFORMED


def test_payload_may_contain_trailer_lookalike() -> None:
    f = parse_line(line("TX-LoRa ", ":", "DL0ABC-1", "*", "x HW:1 MOD:2/3 y"))
    assert f is not None and f.payload == "x HW:1 MOD:2/3 y" and f.len_ok


# ----------------------------------------------------------------- stamps


def test_stamp_formats() -> None:
    abs_ts, tod = parse_stamp("2026-11-15 00:04:55.281  00:04:54 ")
    assert abs_ts == pytest.approx(1794701095.281) and tod == 295
    # bracket stamp = days since epoch (20690 = 2026-08-26) plus UTC h/m/s/ms
    abs_ts, tod = parse_stamp("[20690.14h.39m.34s.631] 16:39:33 ")
    assert abs_ts == pytest.approx(20690 * 86400 + 14 * 3600 + 39 * 60 + 34.631)
    assert parse_stamp("18:01:34 ") == (None, 18 * 3600 + 60 + 34)
    assert parse_stamp("00:00:00 ") == (None, None)  # unset clock
    assert parse_stamp("no time") == (None, None)


def test_day_tracker_rolls_over_midnight_only() -> None:
    t = DayTracker(base_epoch=86400 * 100)
    a = t.stamp(23 * 3600 + 59 * 60)
    b = t.stamp(60)
    assert b - a == 120  # rolled over
    c = t.stamp(13 * 3600)  # normal rise
    assert c > b
    u = DayTracker(base_epoch=None)
    u.stamp(13 * 3600 + 10)
    u.stamp(13 * 3600 + 5)  # a small step back is not a rollover
    assert u.day == 0 and not u.dated


# ----------------------------------------------------------------- corpus walk and dedupe


def write_log(path: Path, lines: list[str]) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return path


def collect(paths: list[Path]) -> list[Frame]:
    return [f for _i, _s, _r, f, _ts, _d in iter_corpus(discover(paths))]


def test_dedupe_identical_files_and_union(tmp_path: Path) -> None:
    l1 = line("MH-LoRa", ":", "DL0ABC-1", "*", "one", msg_id="00000001")
    l2 = line("MH-LoRa", "!", "DL0ABC-2", "*", "4801.05N/01147.19E-", msg_id="00000002")
    write_log(tmp_path / "a" / "combined.log", [l1, l2, l2])
    write_log(tmp_path / "b" / "copy.log", [l1, l2, l2])  # same capture again
    write_log(tmp_path / "c" / "more.log", [l2, l2, l2])  # one more real occurrence than before
    frames = collect([tmp_path])
    assert len(frames) == 4  # l1 once, l2 three times
    assert sum(1 for f in frames if f.kind == KIND_TXT) == 1


def test_dedupe_inside_zip_and_zip_members_not_extracted(tmp_path: Path) -> None:
    l1 = line("TX-LoRa ", ":", "DL0ABC-1", "*", "zipped", msg_id="00000003")
    plain = write_log(tmp_path / "x" / "cap.log", [l1])
    with zipfile.ZipFile(tmp_path / "x" / "cap.zip", "w") as zf:
        zf.writestr("../evil.log", plain.read_text())
    frames = collect([tmp_path / "x"])
    assert len(frames) == 1
    assert not (tmp_path / "evil.log").exists()


def test_heard_direction_rules(tmp_path: Path) -> None:
    tx = line("TX-LoRa ", ":", "DK5EN-98", "*", "sent", msg_id="00000010")
    mh = line("MH-LoRa", ":", "DL0ABC-1", "*", "heard", msg_id="00000011")
    # the [LOG] copy of an MH-LoRa line must not be counted twice; [LOG] acks are kept
    log_text = line("[LOG]", ":", "DL0ABC-1", "*", "heard", msg_id="00000011") + " RSSI:-80 SNR:3"
    log_ack = "2026-11-15 00:05:00.000  00:04:59 [LOG] 012 A x00000012 H80 x00000011 01 00"
    both = write_log(tmp_path / "both.log", [tx, mh, log_text, log_ack])
    only_log = write_log(
        tmp_path / "old.log",
        [line("[LOG]", ":", "DL0ABC-2", "*", "old", msg_id="00000020") + " RSSI:-80 SNR:3"],
    )
    got = collect([both])
    assert sorted((f.direction, f.kind) for f in got) == [
        ("MH", KIND_ACK), ("MH", KIND_TXT), ("TX", KIND_TXT),
    ]
    got_old = collect([only_log])
    assert [(f.direction, f.kind) for f in got_old] == [("MH", KIND_TXT)]


def test_rx_lora2_is_ignored(tmp_path: Path) -> None:
    mh = line("MH-LoRa", ":", "DL0ABC-1", "*", "heard", msg_id="00000030")
    rx2 = line("RX-LoRa2", ":", "DL0ABC-1", "*", "heard", msg_id="00000030")
    assert len(collect([write_log(tmp_path / "r.log", [mh, rx2])])) == 1


def test_putty_header_dates_time_only_lines(tmp_path: Path) -> None:
    hdr = "=~=~=~=~=~=~=~=~=~=~=~= PuTTY log 2026.10.30 17:01:12 =~=~=~=~=~=~=~=~=~=~=~="
    a = line("MH-LoRa", ":", "DL0ABC-1", "*", "a", msg_id="00000040", stamp="23:59:00")
    b = line("MH-LoRa", ":", "DL0ABC-1", "*", "b", msg_id="00000041", stamp="00:01:00")
    write_log(tmp_path / "putty.log", [hdr, a, b])
    src = discover([tmp_path])
    got = [(f, ts, d) for _i, _s, _r, f, ts, d in iter_corpus(src)]
    assert [d for _f, _t, d in got] == [True, True]
    t1, t2 = got[0][1], got[1][1]
    assert t1 is not None and t2 is not None and t2 - t1 == 120
    # 2026-10-30 23:59:00 UTC
    assert t1 == pytest.approx(1793318400 + 23 * 3600 + 59 * 60)


def test_dated_copy_wins_over_dateless_copy(tmp_path: Path) -> None:
    hdr = "=~=~=~= PuTTY log 2026.10.30 17:01:12 =~=~=~="
    s = "18:01:34"
    ln = line("MH-LoRa", ":", "DL0ABC-1", "*", "a", msg_id="00000050", stamp=s)
    write_log(tmp_path / "a_dateless.log", [ln])
    write_log(tmp_path / "z_dated.log", [hdr, ln])
    src = discover([tmp_path])
    got = [(ts, d) for _i, _s, _r, _f, ts, d in iter_corpus(src)]
    assert len(got) == 1 and got[0][1] is True


# ----------------------------------------------------------------- statistics


def test_hist_summary_and_percentile() -> None:
    from collections import Counter

    h = Counter({10: 50, 20: 40, 100: 9, 255: 1})
    s = hist_summary(h)
    assert (s["n"], s["min"], s["p50"], s["p90"], s["p99"], s["max"]) == (100, 10, 10, 20, 100, 255)
    assert percentile(Counter(), 50) == 0


def test_is_emoji() -> None:
    assert is_emoji("\U0001f600") and is_emoji("☀")
    assert not is_emoji("a") and not is_emoji("ü")


def feed(stats: CorpusStats, texts: list[str]) -> None:
    for t in texts:
        f = parse_line(t)
        assert f is not None
        stats.add(0, f, f.abs_ts, True)


def test_breakdown_and_shares() -> None:
    st = CorpusStats()
    feed(
        st,
        [
            line("TX-LoRa ", ":", "DL0ABC-1,DL0ABC-2", "*", "hi", msg_id="00000001"),
            line("MH-LoRa", "!", "DL0ABC-3", "*", "4801.05N/01147.19E-", msg_id="00000002"),
            "2026-11-15 00:04:55.281  00:04:54 MH-Lora 012 A x00000003 H83 x00000001 01 00".replace(
                "MH-Lora", "MH-LoRa"
            ),
        ],
    )
    s = st.summary()
    txt = s["populations"]["TX/events"]["by_kind"]["TXT"]
    assert txt["frames"] == 1
    br = txt["breakdown_mean_bytes"]
    assert br["path"] == len("DL0ABC-1,DL0ABC-2") and br["dest"] == 1 and br["payload"] == 2
    assert br["header_type_id_flags"] + br["separators"] + br["trailer_hw_mod_fcs_fw_lh"] == 17
    assert sum(br.values()) == pytest.approx(txt["breakdown_mean_frame_bytes"])
    assert txt["length_matches_reconstruction"] == 1.0
    mh = s["populations"]["MH/events"]
    assert mh["by_kind"]["ACK"]["length_bytes"]["p50"] == 12
    byte_share = sum(v["bytes_share"] for v in mh["by_kind"].values() if v is not mh["by_kind"].get("TEXT_ALL"))
    assert byte_share == pytest.approx(1.0, abs=1e-3)
    assert s["meta"]["distinct_callsigns"] == 3
    assert s["airtime_model"]["preamble_symbols"] == 8
    assert s["airtime_model"]["check_255_bytes_s"] == pytest.approx(2.476, abs=1e-3)
    sens = s["airtime_sensitivity_preamble_32"]
    assert sens["preamble_symbols"] == 32
    assert sens["check_255_bytes_s"] == pytest.approx(2.673, abs=1e-3)


def test_distinct_messages_vs_events() -> None:
    st = CorpusStats()
    same = line("MH-LoRa", ":", "DL0ABC-1", "*", "dup", msg_id="00000009")
    relay = line("MH-LoRa", ":", "DL0ABC-1,DL0ABC-5", "*", "dup", msg_id="00000009")
    other = line("MH-LoRa", ":", "DL0ABC-1", "*", "new", msg_id="0000000A")
    feed(st, [same, same, relay, other])
    s = st.summary()
    assert s["meta"]["distinct_messages"]["MH"] == 2
    assert s["populations"]["MH/events"]["frames"] == 4
    assert s["populations"]["MH/messages"]["frames"] == 2


def test_text_payload_statistics() -> None:
    st = CorpusStats()
    feed(
        st,
        [
            line("MH-LoRa", ":", "DL0ABC-1", "*", "plain ascii", msg_id="00000001"),
            line("MH-LoRa", ":", "DL0ABC-1", "DK5EN-98", "grüße {012", msg_id="00000002"),
            line("MH-LoRa", ":", "DL0ABC-1", "262", "hi \U0001f600", msg_id="00000003"),
        ],
    )
    t = st.summary()["populations"]["MH/messages"]["text_payload"]
    assert t["frames"] == 3
    assert t["ascii_only_frame_share"] == pytest.approx(1 / 3, abs=1e-3)
    assert t["emoji_frame_share"] == pytest.approx(1 / 3, abs=1e-3)
    assert t["ack_request_suffix_share"] == pytest.approx(1 / 3, abs=1e-3)
    assert t["dm_ack_request_share"] == 1.0
    assert t["payload_bytes"]["max"] == len("grüße {012".encode())
    assert "\U0001f600" not in json.dumps(t)  # the aggregate carries no text


def test_position_field_split() -> None:
    ps = PosStats()
    for payload in (
        "4825.35N\\01147.19E-Marzling#Werner/B=096/A=001877/N2/R=20;262;",
        "4825.35N/01147.19E>/B=100",
        "4825.35N/01147.19E#",
        "garbage",
    ):
        f = parse_line(line("MH-LoRa", "!", "DL0ABC-1", "*", payload))
        assert f is not None
        ps.add(f)
    s = ps.summary()
    assert s["frames"] == 4
    assert s["payload_parse_ok_share"] == 0.75
    assert s["frames_with_tail"] == pytest.approx(2 / 3, abs=1e-3)
    assert s["frames_with_name"] == pytest.approx(1 / 3, abs=1e-3)
    assert ps.head_bytes == 3 * 19
    assert ps.key_bytes["A"] == len("/A=001877") and ps.key_bytes["N"] == len("/N2")
    assert ps.key_n["B"] == 2 and ps.key_n["R"] == 1
    assert ps.name_bytes == len("#Werner")
    assert ps.atxt_bytes == len("Marzling")


def test_repeats_and_hey_stats() -> None:
    st = CorpusStats()
    feed(
        st,
        [
            line("MH-LoRa", "!", "DL0ABC-1", "*", "4801.05N/01147.19E-", msg_id="00000001"),
            line("MH-LoRa", "!", "DL0ABC-1", "*", "4801.05N/01147.19E-", msg_id="00000002"),
            line("MH-LoRa", "!", "DL0ABC-1", "*", "4801.06N/01147.19E-", msg_id="00000003"),
            line("MH-LoRa", "@", "DL0ABC-1,DL0ABC-2", "H", "R2;5,100,3;", msg_id="00000004"),
        ],
    )
    m = st.summary()["populations"]["MH/messages"]
    r = m["repeats"]["POS"]
    assert r["messages"] == 3
    assert r["same_payload_as_previous_from_origin_share"] == pytest.approx(1 / 3, abs=1e-3)
    assert r["distinct_payloads"] == 2
    hey = m["hey_payload"]
    assert hey["frames"] == 1 and hey["signal_reports_per_frame"]["max"] == 1


def test_airtime_per_capture_day() -> None:
    st = CorpusStats()
    stamp = "2026-11-15 10:00:00.000  10:00:00"
    feed(
        st,
        [
            line("TX-LoRa ", ":", "DK5EN-98", "*", "x" * 100, msg_id="00000001", stamp=stamp),
            line("MH-LoRa", ":", "DL0ABC-1", "*", "y" * 50, msg_id="00000002", stamp=stamp),
        ],
    )
    s = st.summary()["airtime_per_capture_day"]
    # both frames sit in one active hour: airtime per day = airtime * 24
    tx_len = make_len("DK5EN-98", "*", "x" * 100)
    assert s["TX"]["airtime_s_per_capture_day"] == pytest.approx(toa_for(tx_len) * 24, abs=0.1)
    assert s["TX"]["active_capture_hours"] == 1
    p32 = st.summary()["airtime_sensitivity_preamble_32"]["per_capture_day"]["TX"]
    assert p32["airtime_s_per_capture_day"] == pytest.approx(
        toa_for(tx_len, TOA_S_P32) * 24, abs=0.1
    )


# ----------------------------------------------------------------- command line


def test_cli_writes_aggregate_only_json(tmp_path: Path) -> None:
    secret_text = "geheimer Text von DL0ABC-77"
    write_log(
        tmp_path / "in" / "c.log",
        [
            line("MH-LoRa", ":", "DL0ABC-77", "DK5EN-98", secret_text, msg_id="00000001"),
            line("TX-LoRa ", "!", "DK5EN-98", "*", "4801.05N/01147.19E-", msg_id="00000002"),
        ],
    )
    out = tmp_path / "out" / "s.json"
    rc = cli.main(["--quiet", "--out", str(out), str(tmp_path / "in")])
    assert rc == 0
    raw = out.read_text()
    data = json.loads(raw)
    assert data["meta"]["distinct_messages"] == {"TX": 1, "MH": 1}
    assert "geheimer" not in raw and "DL0ABC-77" not in raw  # no texts, no foreign call signs
    assert str(tmp_path) not in raw  # no file names


def test_control_sub_kinds_and_callsign_shape() -> None:
    st = CorpusStats()
    feed(
        st,
        [
            line("MH-LoRa", ":", "DL0ABC-33", "*", "{CET}2026-11-15 00:04:55", msg_id="00000001"),
            line("MH-LoRa", ":", "DL0ABC-33,DL0ABC-4", "*", "{CET}2026-11-15 00:05:55", msg_id="00000002"),
            line("MH-LoRa", ":", "DL0ABC-1", "DK5EN-98", "{ping}", msg_id="00000003"),
        ],
    )
    m = st.summary()["populations"]["MH/messages"]
    ctrl = m["control_text"]
    assert ctrl["time_sync_CET"]["share_of_control_frames"] == pytest.approx(2 / 3, abs=1e-3)
    assert ctrl["ping_pong"]["mean_payload_bytes"] == 6
    o = m["overall"]
    assert o["callsign_with_ssid_share"] == 1.0
    assert o["callsign_base_length"]["max"] == 6
    # path calls: DL0ABC-33 x2 (9), DL0ABC-4 (8), DL0ABC-1 (8); DK5EN-98 is a destination
    assert o["callsign_length_histogram"] == {"8": 2, "9": 2}
