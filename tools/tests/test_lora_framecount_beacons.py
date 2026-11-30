"""Tests for tools/lora_corpus/framecount/beacons.py (beacon frame-count levers).

Every frame here is invented; call signs are DL0ABC-1 style, positions are not real.
"""

from __future__ import annotations

import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus.framecount import beacons as B  # noqa: E402
from lora_corpus.framecount import run_beacons as R  # noqa: E402
from lora_corpus.parse import (  # noqa: E402
    DIR_MH,
    FIXED_BYTES,
    KIND_HEY,
    KIND_POS,
    KIND_TXT,
    Frame,
)
from lora_corpus.toa import toa_for  # noqa: E402

T0 = 1_800_000_000.0
POS_A = "5223.31N/01323.11E#Test/B=087/A=001640/N3/R=262;2321;/V=3"
POS_A_NEW_BATT = "5223.31N/01323.11E#Test/B=086/A=001640/N3/R=262;2321;/V=3"
POS_MOVED = "5223.41N/01323.11E#Test/B=087/A=001640/N3/R=262;2321;/V=3"  # 0.10 arc min = 185 m
POS_NEAR = "5223.32N/01323.11E#Test/B=087/A=001640/N3/R=262;2321;/V=3"  # one grid step = 18.5 m


def frame(
    kind: str,
    path: tuple[str, ...],
    payload: str,
    msg_id: int = 0x0A1B2C03,
    ts: float | None = T0,
    direction: str = DIR_MH,
) -> Frame:
    ftype = "!" if kind == KIND_POS else "@" if kind == KIND_HEY else ":"
    dest = "*" if kind != KIND_HEY else "H"
    pbytes = len(payload.encode())
    length = FIXED_BYTES + len(",".join(path)) + len(dest) + pbytes
    return Frame(
        direction, "MH-LoRa" if direction == DIR_MH else "TX-LoRa", length, ftype, msg_id,
        kind=kind, hop=2, path=path, dest=dest, payload=payload, payload_bytes=pbytes,
        hw=43, mod=8, country=8, fcs=0x1234, fw=40, fw_sub="a", lasthw=0xAB, len_ok=True,
        abs_ts=ts,
    )  # fmt: skip


def msg(
    ts: float, payload_hash: int = 1, lat_u: int | None = None, lon_u: int | None = None
) -> B.Msg:
    return B.Msg(KIND_POS, "DL0ABC-1", ts, payload_hash, lat_u, lon_u)


def seq(gaps: list[float], **kw) -> list[B.Msg]:
    out, t = [], T0
    for g in [0.0, *gaps]:
        t += g
        out.append(msg(t, **kw))
    return out


def acc(n: int, t4: float, t5: float, t4s: float | None = None, t5s: float | None = None) -> B.Acc:
    return B.Acc(n, t4, t5, t4 if t4s is None else t4s, t5 if t5s is None else t5s)


# ---------------------------------------------------------------- policies


def test_thin_interval_keeps_one_per_gap_with_tolerance() -> None:
    # beacons every 10 minutes, one per 30 minutes wanted: every third survives
    msgs = seq([600.0] * 6)
    assert B.thin_interval(msgs, 1800) == [B.KEEP, B.DROP, B.DROP, B.KEEP, B.DROP, B.DROP, B.KEEP]
    # nodes already slower than the limit lose nothing, also with 5% timing jitter
    slow = seq([1710.0, 1890.0, 1750.0])
    assert B.thin_interval(slow, 1800) == [B.KEEP] * 4


def test_thin_interval_fast_phase_is_kept() -> None:
    # 30 s, 60 s, 120 s ... trickle burst: kept; only gaps at or above 10 min are stretched
    msgs = seq([30.0, 60.0, 120.0, 240.0, 480.0, 900.0, 900.0])
    greedy = B.thin_interval(msgs, 1800)
    kept = B.thin_interval(msgs, 1800, keep_fast_below_s=600.0)
    assert greedy.count(B.KEEP) == 2
    assert kept[:6] == [B.KEEP] * 6
    assert kept.count(B.KEEP) > greedy.count(B.KEEP)


def test_suppress_repeats_heartbeat_halves_a_30_minute_node() -> None:
    msgs = seq([1800.0] * 5)  # identical payloads every 30 minutes
    assert B.suppress_repeats(msgs, 3600, B.same_payload) == [
        B.KEEP, B.DROP, B.KEEP, B.DROP, B.KEEP, B.DROP,
    ]  # fmt: skip
    # a heartbeat equal to the native interval removes nothing
    assert B.suppress_repeats(msgs, 1800, B.same_payload) == [B.KEEP] * 6
    # a heartbeat shorter than the native interval cannot send more often than the node does
    assert B.suppress_repeats(msgs, 900, B.same_payload) == [B.KEEP] * 6


def test_suppress_repeats_sends_on_change_and_compares_with_last_sent() -> None:
    msgs = [msg(T0, 1), msg(T0 + 600, 1), msg(T0 + 1200, 2), msg(T0 + 1800, 2), msg(T0 + 2400, 1)]
    assert B.suppress_repeats(msgs, 3600, B.same_payload) == [
        B.KEEP, B.DROP, B.KEEP, B.DROP, B.KEEP,
    ]  # fmt: skip


def test_same_position_radius() -> None:
    a = msg(T0, lat_u=313380, lon_u=1000)
    near = msg(T0, lat_u=a.lat_u + 1, lon_u=a.lon_u)  # one 0.01 arc minute step
    far = msg(T0, lat_u=a.lat_u + 10, lon_u=a.lon_u)
    unknown = msg(T0)
    assert B.same_position(0.0)(a, msg(T0, lat_u=a.lat_u, lon_u=a.lon_u))
    assert not B.same_position(0.0)(a, near)
    assert B.same_position(25.0)(a, near)
    assert not B.same_position(25.0)(a, far)
    assert not B.same_position(1e9)(a, unknown)


def test_still_here_short_form_and_refresh() -> None:
    msgs = [msg(T0 + i * 1800.0, 1 if i < 5 else 2) for i in range(7)]
    for m in msgs:
        m.short_payload = "x"
    acts = B.still_here(msgs, 3600, B.same_payload)
    assert acts == [B.KEEP, B.SHORT, B.KEEP, B.SHORT, B.KEEP, B.KEEP, B.SHORT]
    # no short form (raw payload): always full
    raw = seq([600.0] * 3)
    assert B.still_here(raw, 3600, B.same_payload) == [B.KEEP] * 4


# ---------------------------------------------------------------- accounting


def test_apply_policy_drop_removes_every_copy_and_short_the_difference() -> None:
    m1 = msg(T0)
    m1.mh = {0: acc(1, 1.0, 0.5), 2: acc(3, 3.0, 1.5)}
    m1.tx = {1: acc(1, 1.0, 0.5)}
    m2 = msg(T0 + 600)
    m2.mh = {0: acc(1, 1.0, 0.5, 0.6, 0.3)}
    by = {"DL0ABC-1": [m1, m2]}
    dropped = B.apply_policy(by, lambda ms: [B.DROP, B.DROP])
    assert (dropped.mh.n, dropped.mh.t4, dropped.mh.t5, dropped.tx.n) == (5, 5.0, 2.5, 1)
    assert dropped.dropped == 2
    short = B.apply_policy(by, lambda ms: [B.KEEP, B.SHORT])
    assert short.mh.n == 0
    assert short.mh.t4 == pytest.approx(0.4)
    assert short.mh.t5 == pytest.approx(0.2)
    assert short.short == 1
    limited = B.apply_policy(by, None, relay_limit=1)  # only the copy with 2 relays goes
    assert (limited.mh.n, limited.mh.t4) == (3, 3.0)
    assert limited.tx.n == 0
    both = B.apply_policy(by, lambda ms: [B.KEEP, B.DROP], relay_limit=1)
    assert both.mh.n == 3 + 1


def test_policy_result_ratios() -> None:
    base = B.Base(t4_mh=1000.0, t4_tx=500.0, r5=0.5, k5={KIND_POS: 0.9}, events_mh=100)
    s = B.Saved(mh=acc(10, 100.0, 80.0), tx=acc(2, 25.0, 20.0), msgs=10, dropped=4)
    out = B.policy_result({KIND_POS: s}, base)
    h = out["heard"]
    assert h["mc4_airtime_saved_share"] == pytest.approx(0.1)
    # MC5 saved 80 s * 0.9 = 72 s of 500 s (0.5 x 1000 s)
    assert h["mc5_airtime_saved_share"] == pytest.approx(0.144, abs=1e-4)
    assert h["mc5_over_mc4_mc5_only"] == pytest.approx(0.5 - 0.072)
    assert h["transition_mc5_only"] == pytest.approx(1.428)
    assert h["mc5_over_mc4_both"] == pytest.approx((0.5 - 0.072) / 0.9, abs=1e-4)
    assert h["transition_both_vs_todays_mc4"] == pytest.approx(0.9 + 0.428)
    assert h["frames_saved_share"] == pytest.approx(0.1)
    assert out["sent"]["mc4_airtime_saved_share"] == pytest.approx(0.05)
    assert out["original_transmissions_dropped_share"] == pytest.approx(0.4)


def test_policy_result_without_savings_is_the_baseline() -> None:
    base = B.Base(t4_mh=1000.0, t4_tx=500.0, r5=0.527, k5={}, events_mh=100)
    out = B.policy_result({KIND_POS: B.Saved()}, base)["heard"]
    assert out["transition_mc5_only"] == pytest.approx(1.527)
    assert out["transition_both_vs_todays_mc4"] == pytest.approx(1.527)
    assert out["mc5_over_mc4_both"] == pytest.approx(0.527)


# ---------------------------------------------------------------- collector


def test_collector_merges_copies_into_one_message_and_splits_counter_wrap() -> None:
    c = B.Collector()
    path = ("DL0ABC-1",)
    c.observe(1, frame(KIND_POS, path, POS_A, ts=T0), T0, True)
    c.observe(2, frame(KIND_POS, path, POS_A, ts=T0 + 3), T0 + 3, True)  # other stream
    c.observe(1, frame(KIND_POS, ("DL0ABC-1", "DL0REL-5"), POS_A, ts=T0 + 9), T0 + 9, True)
    c.observe(1, frame(KIND_POS, path, POS_A, ts=T0 + 86400), T0 + 86400, True)  # same id, a day on
    msgs = [m for lst in c.msgs.values() for m in lst]
    assert len(msgs) == 2
    first = min(msgs, key=lambda m: m.ts)
    assert sum(a.n for a in first.mh.values()) == 3
    assert set(first.mh) == {0, 1}
    assert first.streams == {1: 2, 2: 1}
    assert len(first.paths) == 2


def test_collector_keeps_undated_beacons_out_of_messages_but_in_totals() -> None:
    c = B.Collector()
    f = frame(KIND_POS, ("DL0ABC-1",), POS_A, ts=None)
    c.observe(1, f, 5000.0, False)  # time of day only, file undated
    assert not c.msgs
    assert c.totals[(DIR_MH, KIND_POS)].n == 1
    assert c.undated[(DIR_MH, KIND_POS)].n == 1
    c.observe(1, frame(KIND_POS, ("DL0ABC-1",), POS_A, ts=None), 5000.0, True)  # dated file
    assert len(c.msgs) == 1


def test_collector_short_form_is_shorter_in_mc4_and_mc5() -> None:
    c = B.Collector()
    f = frame(KIND_POS, ("DL0ABC-1",), POS_A)
    c.observe(1, f, T0, True)
    m = next(iter(c.msgs.values()))[0]
    assert m.short_payload == "5223.31N/01323.11E#"
    acc_ = m.mh[0]
    assert acc_.t4s < acc_.t4
    assert acc_.t5s <= acc_.t5
    assert acc_.t4 == pytest.approx(toa_for(f.length))
    short_len = f.length - (f.payload_bytes - len(m.short_payload))
    assert acc_.t4s == pytest.approx(toa_for(short_len))
    assert not m.head_only
    assert not m.tail_free


def test_collector_head_only_and_raw_pos() -> None:
    c = B.Collector()
    c.observe(1, frame(KIND_POS, ("DL0ABC-1",), "5223.31N/01323.11E#", msg_id=1), T0, True)
    c.observe(1, frame(KIND_POS, ("DL0ABC-1",), "garbage payload", msg_id=2), T0 + 1, True)
    msgs = {m.phash: m for lst in c.msgs.values() for m in lst}
    head = msgs[hash("5223.31N/01323.11E#")]
    raw = msgs[hash("garbage payload")]
    assert head.head_only
    assert raw.short_payload is None and raw.lat_u is None
    assert raw.mh[0].t4s == raw.mh[0].t4  # no short form: costs the same


def test_collector_hey_tracks_relay_depth_links_and_other_traffic() -> None:
    c = B.Collector()
    p = ("DL0ABC-1", "DL0REL-5", "DL0REL-6")
    c.observe(1, frame(KIND_HEY, p, "R3;5,118,7;12,99,-9;"), T0, True)
    c.observe(1, frame(KIND_HEY, p[:1], "R3;", msg_id=7), T0 + 1, True)
    assert c.hey_min_relays[(1, "DL0ABC-1")] == 0
    assert c.hey_origin_min_relays["DL0ABC-1"] == 0
    assert len(c.hey_edge_min_index) == 2
    # a text frame over the second link keeps that link alive without HEY
    c.observe(1, frame(KIND_TXT, p, "hello", msg_id=9), T0 + 2, True)
    assert len(c.other_edges) == 2
    loss = B.relay_limit_loss(c, (1,))
    assert loss["totals"]["distinct_hey_links"] == 2
    assert loss["1"]["hey_links_seen_only_deeper_share"] == 0.5
    assert loss["1"]["hey_links_lost_not_seen_in_other_traffic_share"] == 0.0


def test_relay_limit_loss_counts_senders_heard_only_through_relays() -> None:
    c = B.Collector()
    far = ("DL0FAR-1", "DL0REL-5", "DL0REL-6", "DL0REL-7")  # three relays
    near = ("DL0NEA-1",)
    c.observe(1, frame(KIND_HEY, far, "R1;", msg_id=1), T0, True)
    c.observe(1, frame(KIND_HEY, near, "R1;", msg_id=2), T0, True)
    loss = B.relay_limit_loss(c, (1, 3))
    assert loss["1"]["senders_lost_share"] == 0.5
    assert loss["1"]["stream_sender_pairs_lost_share"] == 0.5
    assert loss["3"]["senders_lost_share"] == 0.0


# ---------------------------------------------------------------- measurements


def test_fanout_separates_originals_from_relay_copies() -> None:
    m = B.Msg(KIND_HEY, "DL0ABC-1", T0, 1)
    m.mh = {0: acc(1, 1.0, 0.5), 1: acc(2, 2.0, 1.0), 3: acc(1, 1.5, 0.7)}
    m.paths = {11: 0, 12: 1, 13: 1, 14: 3}
    m.streams = {1: 3, 2: 1}
    f = B.fanout_stats([m, B.Msg(KIND_HEY, "DL0ABC-1", T0, 2)])  # the second has no heard copy
    assert f["messages"] == 1
    assert f["heard_events"] == 4
    assert f["original_event_share"] == 0.25
    assert f["relay_copy_event_share"] == 0.75
    assert f["original_airtime_share"] == pytest.approx(1.0 / 4.5, abs=1e-4)
    assert f["distinct_paths_per_message_mean"] == 4.0
    assert f["distinct_paths_per_message_by_relay_count"]["1"] == 2.0
    assert f["copies_per_message_per_hearing_stream_mean"] == 2.0
    assert f["relay_path_share"] == 0.75  # 3 of the 4 distinct paths have a relay
    assert f["event_share_beyond_4_relays"] == 0.0
    m.mh[5] = acc(1, 3.0, 1.0)
    g = B.fanout_stats([m])
    assert g["event_share_beyond_4_relays"] == 0.2
    assert g["airtime_share_beyond_4_relays"] == pytest.approx(3.0 / 7.5, abs=1e-4)


def test_interval_stats_bins_senders_by_median_gap() -> None:
    quick = [msg(T0 + i * 60.0) for i in range(5)]
    slow = [msg(T0 + i * 1800.0) for i in range(5)]
    few = [msg(T0), msg(T0 + 10)]
    for lst in (quick, slow, few):
        for m in lst:
            m.mh = {0: acc(1, 1.0, 0.5)}
    st = B.interval_stats({"a": quick, "b": slow, "c": few})
    assert st["senders_with_median"] == 2
    assert st["senders_too_few_messages"] == 1
    assert st["sender_share_by_median_gap"]["<120s"] == 0.5
    assert st["sender_share_by_median_gap"]["1200-2400s"] == 0.5
    assert st["median_of_sender_medians_s"] == pytest.approx(930.0)


def test_pos_repeat_stats_counts_identical_payload_and_position() -> None:
    lst = [
        msg(T0, 1, 100, 200),
        msg(T0 + 1800, 1, 100, 200),
        msg(T0 + 3600, 2, 100, 200),  # payload changes, position does not
        msg(T0 + 5400, 3, 100, 600),  # moves
    ]
    st = B.pos_repeat_stats({"a": lst})
    assert st["with_previous_of_same_sender"] == 3
    assert st["identical_payload_share"] == pytest.approx(1 / 3, abs=1e-4)
    assert st["identical_position_share"] == pytest.approx(2 / 3, abs=1e-4)
    assert st["identical_payload_run_length_p90"] == 2


def _pos_msgs(*payloads: str, gap: float = 1800.0) -> list[B.Msg]:
    c = B.Collector()
    for i, p in enumerate(payloads):
        c.observe(1, frame(KIND_POS, ("DL0ABC-1",), p, msg_id=i + 1), T0 + i * gap, True)
    return c.by_origin(KIND_POS)["DL0ABC-1"]


def test_pos_diff_keys_and_same_ignoring() -> None:
    a, b, moved, near = _pos_msgs(POS_A, POS_A_NEW_BATT, POS_MOVED, POS_NEAR)
    assert B.pos_diff_keys(a.parts, b.parts) == {"B"}
    assert B.pos_diff_keys(a.parts, a.parts) == frozenset()
    assert B.same_ignoring(frozenset({"B"}))(a, b)
    assert not B.same_ignoring(frozenset({"A"}))(a, b)
    assert not B.same_ignoring(frozenset({"B"}))(a, moved)  # position differs
    assert B.same_ignoring(frozenset({"B"}), 25.0)(a, near)
    assert not B.same_ignoring(frozenset({"B"}))(a, near)


def test_pos_change_stats_names_the_field_that_changes() -> None:
    lst = _pos_msgs(POS_A, POS_A_NEW_BATT, POS_A_NEW_BATT, POS_MOVED)
    st = B.pos_change_stats({"DL0ABC-1": lst})
    assert st["pairs_with_typed_parts"] == 3
    assert st["same_position_payload_differs"] == 1
    assert st["field_differs_share_of_those"] == {"B": 1.0}
    assert st["combination_share_of_those"] == {"B": 1.0}


def test_distinct_transmissions_count_each_path_once() -> None:
    c = B.Collector()
    p = ("DL0ABC-1", "DL0REL-5")
    for stream in (1, 2, 3):  # one relayed transmission heard by three capture streams
        c.observe(stream, frame(KIND_HEY, p, "R3;5,118,7;"), T0 + stream, True)
    c.observe(1, frame(KIND_HEY, p[:1], "R3;"), T0 + 4, True)
    m = next(iter(c.msgs.values()))[0]
    assert sum(a.n for a in m.mh.values()) == 4
    assert sum(a.n for a in m.dt.values()) == 2
    assert c.dt_totals[KIND_HEY].n == 2
    base = B.base_from(c, 0.5, {})
    assert base.events_mh == 4 and base.events_dt == 2
    saved = B.apply_policy({"DL0ABC-1": [m]}, None, relay_limit=0)
    out = B.policy_result({KIND_HEY: saved}, base)
    assert out["heard"]["frames_saved_share"] == 0.75
    assert out["distinct_transmissions"]["frames_saved_share"] == 0.5


# ---------------------------------------------------------------- end to end


def _line(ts: str, direction: str, f: Frame) -> str:
    tag = "MH-LoRa:" if direction == DIR_MH else "TX-LoRa "
    path = ",".join(f.path)
    return (
        f"{ts} {tag} {f.length:03d} {f.ftype} x{f.msg_id:08X} H02 S0 T0 M01 "
        f"{path}>{f.dest}{f.ftype}{f.payload} HW:43 MOD:8/8 FCS:1234 FW:40:a LH:AB\n"
    )


def test_runner_end_to_end_on_a_synthetic_log(tmp_path: Path) -> None:
    lines = []
    for i in range(6):  # a 30 minute node repeating the identical beacon, each also relayed once
        hh, mm = divmod(i * 30, 60)
        ts = f"2026-11-01 {10 + hh:02d}:{mm:02d}:00"
        mid = 0x0A1B2C00 + i
        lines.append(_line(ts, DIR_MH, frame(KIND_POS, ("DL0ABC-1",), POS_A, msg_id=mid)))
        lines.append(
            _line(ts, DIR_MH, frame(KIND_POS, ("DL0ABC-1", "DL0REL-5"), POS_A, msg_id=mid))
        )
        lines.append(
            _line(ts, DIR_MH, frame(KIND_HEY, ("DL0ABC-1",), "R3;", msg_id=0x0A1B3000 + i))
        )
    log = tmp_path / "capture.log"
    log.write_text("".join(lines))
    out = R.run([log], quiet=True)
    assert out["meta"]["pos_messages"] == 6
    assert out["meta"]["hey_messages"] == 6
    rep = out["pos"]["measured"]["repeats"]
    assert rep["identical_payload_share"] == 1.0
    pol = out["pos"]["policies"]
    sixty = pol["A_identical_payload_suppressed_heartbeat_60min"]["heard"]
    assert sixty["frames_saved_share"] == pytest.approx(
        6 / 18, abs=1e-3
    )  # 3 of 6 beacons, 2 copies each
    assert sixty["mc4_airtime_saved_share"] > 0
    assert pol["A_identical_payload_suppressed_heartbeat_30min"]["heard"]["frames_saved_share"] == 0
    fan = out["pos"]["measured"]["originals_vs_relay_copies"]
    assert fan["original_event_share"] == 0.5
    hey = out["hey"]["policies"]["R_relays_at_most_0"]["heard"]
    assert hey["frames_saved_share"] == 0  # every HEY was heard direct
    short = pol["C_still_here_short_form_identical_payload_full_refresh_60min"]["heard"]
    assert short["frames_saved_share"] == 0  # a short form keeps the frame
    assert short["mc4_airtime_saved_share"] > 0


def test_baseline_ratio_is_the_unrounded_v6_ratio() -> None:
    r5, k5, _ref = R.mc5_scaling()
    assert 0.5273 < r5 < 0.5275  # 0.5274, not the rounded 0.527 of the summary
    assert k5["HEY"] == 1.0


def test_trickle_feedback_bound_prices_the_kept_hey_airtime() -> None:
    near, far = B.Msg(KIND_HEY, "DL0ABC-1", T0, 1), B.Msg(KIND_HEY, "DL0ABC-1", T0 + 900, 2)
    near.mh = {0: acc(1, 1.0, 0.5), 1: acc(1, 2.0, 1.0)}
    far.mh = {2: acc(1, 4.0, 2.0)}
    c = B.Collector()
    c.totals[(DIR_MH, KIND_HEY)] = acc(3, 7.0, 3.5)
    base = B.Base(t4_mh=70.0, t4_tx=0.0, r5=0.5, k5={KIND_HEY: 1.0}, events_mh=3)
    out = R.trickle_feedback_bound(c, {"DL0ABC-1": [near, far]}, base)
    one = out["relays_at_most_1"]
    assert one["kept_share_of_hey_mc4_airtime"] == pytest.approx(3.0 / 7.0, abs=1e-4)
    assert one["kept_mc4_share_of_heard_mc4"] == pytest.approx(3.0 / 70.0, abs=1e-4)
    assert one["extra_transition_mc5_only_if_originals_double"] == pytest.approx(1.5 / 70, abs=1e-4)
    assert one["extra_transition_both_if_originals_double"] == pytest.approx(4.5 / 70, abs=1e-4)
    assert out["relays_at_most_0"]["kept_mc4_share_of_heard_mc4"] == pytest.approx(
        1.0 / 70, abs=1e-4
    )
