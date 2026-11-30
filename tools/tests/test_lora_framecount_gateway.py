"""Tests for tools/lora_corpus/framecount/gateway.py and run_gateway.py (LORA-BYTES-01 wave 4a).

Every frame, id and call sign here is invented (DL0ABC-1 style, example ids).
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus.encoders.structure import ID_BITS  # noqa: E402
from lora_corpus.framecount import gateway as G  # noqa: E402
from lora_corpus.framecount import run_gateway as R  # noqa: E402
from lora_corpus.parse import KIND_ACK, KIND_CTRL, parse_line  # noqa: E402
from lora_corpus.toa import toa_for  # noqa: E402


def aid(node: int, counter: int) -> int:
    """Acked message id of an invented originator node part and counter."""
    return (node << ID_BITS) | counter


def ev(t: float, acked: int, own: int = 1, stream: int = 0) -> G.AckEvent:
    return G.AckEvent(stream, t, own, acked)


# ---------------------------------------------------------------- sizes


def test_frame_sizes_follow_the_documented_layouts():
    assert G.agg_bytes_mc4(1) == 12
    assert G.agg_bytes_mc4(2) == 7 + 8
    assert G.agg_bytes_mc4(15) == 7 + 60
    assert G.agg_bytes_mc5(1, G.SCOPE_ORIG) == 5
    # type 8, hop 3, hash 16, count 4 = 31 bits, then 12 bits per id
    assert G.agg_bytes_mc5(2, G.SCOPE_ORIG) == math.ceil((31 + 24) / 8) == 7
    assert G.agg_bytes_mc5(15, G.SCOPE_ORIG) == math.ceil((31 + 180) / 8)
    # one frame for all originators: 17 bits, then 28 bits per id
    assert G.agg_bytes_mc5(2, G.SCOPE_ALL) == math.ceil((17 + 56) / 8) == 10
    assert G.piggy_bytes(0, True) == 0
    assert G.piggy_bytes(2, False) == 1 + 8


def test_single_ack_airtime_matches_05a():
    # 05a section 5.5: 3 B, 4 B and 5 B ack all cost one 6-symbol block
    assert G.MC5_ACK_S == pytest.approx(0.215, abs=1e-3)
    assert G.MC4_ACK_S == pytest.approx(0.3133, abs=1e-3)


# ---------------------------------------------------------------- instances and units


def test_copies_of_one_ack_frame_fold_into_one_instance():
    a = aid(7, 5)
    inst = G.ack_instances([ev(0, a), ev(8.7, a), ev(10.7, a)])
    assert len(inst) == 1
    assert inst[0].m == 3 and inst[0].t == 0


def test_counter_wrap_starts_a_new_instance():
    a = aid(7, 5)
    inst = G.ack_instances([ev(0, a), ev(3, a), ev(5000, a)])
    assert [(i.t, i.m) for i in inst] == [(0, 2), (5000, 1)]


def test_second_acker_is_a_second_unit_or_collapses():
    a = aid(7, 5)
    events = [ev(0, a, own=100), ev(1, a, own=100), ev(4, a, own=200)]
    inst = G.ack_instances(events)
    sep = G.ack_units(inst, G.MODEL_SEPARATE)
    one = G.ack_units(inst, G.MODEL_SINGLE)
    assert [(u.slot, u.m) for u in sep] == [(0, 2.0), (1, 1.0)]
    assert [(u.slot, u.m) for u in one] == [(0, 3.0)]


def test_suppression_keeps_only_the_first_acker():
    a, b = aid(7, 5), aid(7, 6)
    events = [ev(0, a, own=1), ev(1, a, own=1), ev(4, a, own=2), ev(50, b, own=3)]
    s = G.suppression_only(G.ack_instances(events))
    assert s["acked_id_episodes"] == 2
    assert s["events_before"] == 4 and s["events_after"] == 3
    assert s["episodes_with_two_or_more_ackers_share"] == 0.5


# ---------------------------------------------------------------- batching


def units_for(times_and_ids: list[tuple[float, int]], m: float = 1.0) -> list[G.AckUnit]:
    return [G.AckUnit(0, 0, a, t, m) for t, a in times_and_ids]


def test_window_opens_at_first_ack_and_closes_after_w():
    a = [aid(7, c) for c in range(4)]
    units = units_for([(0, a[0]), (4, a[1]), (9, a[2]), (11, a[3])])
    batches = G.batch_units(units, 10, G.SCOPE_ORIG, 15)
    assert [len(b.members) for b in batches] == [3, 1]
    assert batches[0].flush_t == 10
    assert batches[1].flush_t == 21
    lat = [b.flush_t - u.t for b in batches for u in b.members]
    assert lat == [10, 6, 1, 10]


def test_full_window_flushes_early_at_the_last_arrival():
    units = units_for([(0, aid(7, 1)), (1, aid(7, 2)), (2, aid(7, 3))])
    batches = G.batch_units(units, 60, G.SCOPE_ORIG, 2)
    assert [len(b.members) for b in batches] == [2, 1]
    assert batches[0].flush_t == 1


def test_per_originator_scope_keeps_originators_apart():
    units = units_for([(0, aid(7, 1)), (1, aid(8, 1)), (2, aid(7, 2))])
    per_orig = G.batch_units(units, 30, G.SCOPE_ORIG, 15)
    all_orig = G.batch_units(units, 30, G.SCOPE_ALL, 30)
    assert sorted(len(b.members) for b in per_orig) == [1, 2]
    assert [len(b.members) for b in all_orig] == [3]


def test_streams_and_acker_slots_never_merge():
    units = [
        G.AckUnit(0, 0, aid(7, 1), 0, 1.0),
        G.AckUnit(1, 0, aid(7, 2), 1, 1.0),
        G.AckUnit(0, 1, aid(7, 3), 2, 1.0),
    ]
    assert len(G.batch_units(units, 60, G.SCOPE_ORIG, 15)) == 3


# ---------------------------------------------------------------- airtime


def test_lone_ack_has_no_saving_and_a_pair_saves_frames():
    one = G.batch_units(units_for([(0, aid(7, 1))], m=4.0), 10, G.SCOPE_ORIG, 15)
    t = G.sum_tallies(G.evaluate_batches(one, G.SCOPE_ORIG))
    assert t.mc4_before_s == pytest.approx(t.mc4_after_s)
    assert t.mc5_before_s == pytest.approx(t.mc5_after_s)

    two = G.batch_units(units_for([(0, aid(7, 1)), (3, aid(7, 2))], m=4.0), 10, G.SCOPE_ORIG, 15)
    t = G.sum_tallies(G.evaluate_batches(two, G.SCOPE_ORIG))
    assert t.frames_before == 8 and t.frames_after == 4
    assert t.mc4_before_s == pytest.approx(8 * toa_for(12))
    assert t.mc4_after_s == pytest.approx(4 * toa_for(15))
    assert t.mc5_after_s == pytest.approx(4 * toa_for(7))
    assert t.latencies == [10, 7]


def test_mc5_pair_costs_more_than_one_block_so_saving_is_below_half():
    # 05a: a 5 B ack and a 3 B ack are one block; a 7 B pair frame is two blocks
    two = G.batch_units(units_for([(0, aid(7, 1)), (3, aid(7, 2))]), 10, G.SCOPE_ORIG, 15)
    t = G.sum_tallies(G.evaluate_batches(two, G.SCOPE_ORIG))
    saved = 1 - t.mc5_after_s / t.mc5_before_s
    assert 0.0 < saved < 0.5


def test_window_sweep_saving_never_falls_with_a_longer_window():
    ids = [(i * 3.0, aid(7, i)) for i in range(40)]
    inst = G.ack_instances([ev(t, a, own=i + 1) for i, (t, a) in enumerate(ids)])
    out = G.run_window_sweep(inst, (5, 10, 30, 60), G.SCOPE_ORIG, G.MODEL_SINGLE, 15, 1000.0, 500.0)
    saved = [out[f"window_{w}s"]["mc4_saved_s"] for w in (5, 10, 30, 60)]
    assert saved == sorted(saved)
    assert out["window_5s"]["latency"]["max_s"] <= 5
    assert out["window_60s"]["latency"]["share_over_40s"] > 0


def test_concentration_counts_originators():
    inst = G.ack_instances(
        [ev(0, aid(1, 1)), ev(1, aid(1, 2), 2), ev(2, aid(2, 1), 3), ev(3, aid(3, 1), 4)]
    )
    c = G.concentration(inst, top=1)
    assert c["originators"] == 3
    assert c["top_1_originators_share"] == 0.5
    assert c["originators_with_one_id_share"] == round(2 / 3, 4)


# ---------------------------------------------------------------- piggyback


def test_piggyback_carries_acks_that_meet_a_carrier_in_time():
    carriers = [G.Carrier(0, 100.0, 1, 11, 60, 30), G.Carrier(0, 100.5, 1, 11, 60, 30)]
    units = units_for([(90, aid(7, 1)), (95, aid(7, 2)), (10, aid(7, 3)), (101, aid(7, 4))])
    r = G.piggyback(units, carriers, 40.0)
    assert r["acks"] == 4
    assert (
        r["acks_carried_share"] == 0.5
    )  # the ack at t=10 waits 90 s, the one at t=101 has no later carrier
    assert r["mc4_net_saved_s"] > 0
    # two repeats of the carrier heard: the added airtime is counted for both events
    waits = G.piggyback_wait(units, carriers)
    assert sorted(waits) == [5.0, 10.0, 90.0]


def test_piggyback_without_carriers_changes_nothing():
    r = G.piggyback(units_for([(0, aid(7, 1))]), [], 40.0)
    assert r["acks_carried_share"] == 0.0 and r["mc4_net_saved_s"] == 0.0


# ---------------------------------------------------------------- baseline and ratios


def structure_stub() -> dict:
    def kind(n, v0, v5):
        return {"V0": {"n": n, "mean_toa_ms": v0}, "V5": {"n": n, "mean_toa_ms": v5}}

    return {
        "populations": {
            "heard_events": {
                "ACK": kind(100, 300.0, 200.0),
                "POS": kind(100, 1000.0, 500.0),
                "ALL": kind(200, 650.0, 350.0),
            }
        },
        "V6_reweighted": {"per_kind": {"POS": {"ratio_v6_over_v5_airtime_cr46": 0.9}}},
    }


def test_baseline_reweights_by_kind():
    b = G.baseline_from_structure(structure_stub())
    assert b.kind_t4_s == {"ACK": 30.0, "POS": 100.0}
    assert b.kind_t5_s["ACK"] == pytest.approx(20.0)
    assert b.kind_t5_s["POS"] == pytest.approx(45.0)
    assert b.ratio == pytest.approx(65 / 130)
    assert b.transition == pytest.approx(1 + 65 / 130)


def test_ratio_effects_mc5_only_and_both():
    b = G.baseline_from_structure(structure_stub())
    r = G.ratio_effects(b, s4_s=10.0, s5_s=5.0)
    assert r["baseline_mc5_over_mc4"] == 0.5
    assert r["mc5_over_mc4_mc5_only"] == pytest.approx((65 - 5) / 130, abs=1e-4)
    assert r["mc5_over_mc4_both_levers_on_both"] == pytest.approx(60 / 120, abs=1e-4)
    assert r["transition_mc5_only"] == pytest.approx((130 + 60) / 130, abs=1e-4)
    assert r["transition_both"] == pytest.approx((120 + 60) / 130, abs=1e-4)
    assert r["saved_share_of_mc4_airtime"] == round(10 / 130, 4)


# ---------------------------------------------------------------- time sync


def beacon(origin: int, msg_id: int, epoch: float, sent: bool = False, relays: int = 1) -> G.Beacon:
    return G.Beacon(0, epoch, sent, origin, msg_id, relays, 70, 36, 14, epoch)


def test_beacon_summary_counts_sources_and_interval():
    bs = []
    for i in range(5):  # source 1: every 600 s, heard twice each
        bs += [beacon(1, i, 1000.0 + 600 * i), beacon(1, i, 1000.0 + 600 * i, relays=2)]
    bs += [beacon(2, 90, 1300.0), beacon(2, 91, 1900.0, sent=True)]
    s = G.beacon_summary(bs)
    assert s["heard_events"] == 11 and s["sent_events"] == 1
    assert s["distinct_beacons"] == 7
    assert s["sources"] == 2
    assert s["interval_per_source"]["source_1"]["gap_p50_s"] == 600
    assert s["heard_by_relay_count"] == {"1": 6, "2": 5}


def test_beacon_airtime_counts_heard_events_only():
    bs = [beacon(1, 1, 0.0), beacon(1, 2, 600.0), beacon(1, 3, 1200.0, sent=True)]
    a = G.beacon_airtime(bs)
    assert a["events"] == 2
    assert a["mc4_s"] == pytest.approx(2 * toa_for(70))
    assert a["mc5_typed_s"] < a["mc5_text_s"] < a["mc4_s"]


def test_fold_into_carriers_all_versus_one_per_slot():
    cs = []
    for i in range(6):  # six distinct HEYs of one gateway in one 10 minute slot, each heard 3 times
        cs += [G.Carrier(0, 10.0 * i + j, 1, 100 + i, 58, 24) for j in range(3)]
    everyone = G.fold_into_carriers(cs, 12, 4, None)
    coordinated = G.fold_into_carriers(cs, 12, 4, 600.0)
    assert everyone["carrying_events"] == 18
    assert coordinated["carrying_events"] == 3
    assert everyone["mc4_added_s"] == pytest.approx(6 * coordinated["mc4_added_s"])
    assert everyone["mc5_added_s"] >= 0


def test_fold_in_charges_the_chosen_hey_in_every_stream_that_hears_it():
    """Two gateways, one slot, two capture streams hearing the same transmissions.

    Gateway 1 sends HEYs X (msg 100) and X2 (msg 101), gateway 2 sends Z (msg 200). The protocol
    puts the field into the first HEY of each gateway in the slot: X and Z. Every heard event of
    X and Z is charged, in both streams: X is heard 2 + 1 times, Z 1 + 1 times.
    """
    cs = [
        G.Carrier(0, 10.0, 1, 100, 58, 24),
        G.Carrier(0, 11.0, 1, 100, 58, 24),
        G.Carrier(1, 12.0, 1, 100, 58, 24),
        G.Carrier(0, 20.0, 2, 200, 58, 24),
        G.Carrier(1, 21.0, 2, 200, 58, 24),
        G.Carrier(0, 30.0, 1, 101, 58, 24),
        G.Carrier(1, 31.0, 1, 101, 58, 24),
    ]
    r = G.fold_into_carriers(cs, 12, 4, 600.0)
    assert r["carrying_events"] == 5
    assert r["mc4_added_s"] == pytest.approx(5 * (toa_for(70) - toa_for(58)))


def test_fold_in_splits_a_reused_message_id_into_separate_transmissions():
    """The same (gateway, msg id) heard a day apart is two transmissions, two slots."""
    cs = [G.Carrier(0, 10.0, 1, 100, 58, 24), G.Carrier(1, 90000.0, 1, 100, 58, 24)]
    assert G.fold_into_carriers(cs, 12, 4, 600.0)["carrying_events"] == 2


def test_slot_coverage_ignores_short_streams():
    beacons = [(0, 600.0 * i + 1) for i in range(40)]
    carriers = [(0, 600.0 * i + 2) for i in range(0, 40, 2)]
    short = [(1, 5.0)]
    cov = G.slot_coverage(beacons + short, carriers)
    assert cov["streams"] == 1
    assert cov["slot_with_beacon_share"] == 1.0
    assert cov["slot_with_gateway_hey_share"] == 0.5
    assert cov["slot_with_either_share"] == 1.0


def test_interval_saving_is_linear_in_the_beacon_rate():
    assert G.interval_saving(0.10, 600, 1800) == pytest.approx(0.10 * (1 - 1 / 3))
    assert G.interval_saving(0.10, 600, 300) == 0.0


# ---------------------------------------------------------------- runner helpers


def test_cet_epoch_parses_the_payload_time():
    assert R.cet_epoch("{CET}2026-11-15 12:00:00") == 1794744000.0
    assert R.cet_epoch("{CET}<") is None
    assert R.cet_epoch("{CET}2026-13-45 99:00:00") is None


def test_collector_picks_acks_and_beacons_from_log_lines():
    ack = parse_line("2026-10-31 07:00:01 [LOG] 012 A x001453FA H83 xF83120B4 01 00")
    cet = parse_line(
        "2026-10-31 07:00:05 MH-LoRa 062 : xD21E20C9 H02 S1 T0 M01 DL0ABC-1,DL0REL-2>*:"
        "{CET}2026-10-31 07:00:00 HW:03 MOD:8/8 FCS:15BC FW:40:a LH:AB"
    )
    assert ack is not None and ack.kind == KIND_ACK
    assert cet is not None and cet.kind == KIND_CTRL
    col = R.Collector()
    col.add(3, ack, ack.abs_ts)
    col.add(3, cet, cet.abs_ts)
    assert [a.acked_id for a in col.acks] == [0xF83120B4]
    assert len(col.beacons) == 1
    b = col.beacons[0]
    assert not b.sent and b.bytes_mc4 == cet.length
    assert b.bytes_mc5_typed < b.bytes_mc5_text < b.bytes_mc4
    assert b.epoch is not None
    assert col.stream_ack_n[3] == 1
    assert "DL0ABC" not in repr(col.beacons)  # origins are opaque indices


# ---------------------------------------------------------------- policy and event structure


def test_first_now_sends_the_first_ack_at_once_and_batches_followers():
    a = [aid(7, c) for c in range(4)]
    units = units_for([(0, a[0]), (4, a[1]), (9, a[2]), (30, a[3])])
    hold = G.batch_units(units, 10, G.SCOPE_ORIG, 15, G.POLICY_HOLD)
    now = G.batch_units(units, 10, G.SCOPE_ORIG, 15, G.POLICY_FIRST_NOW)
    assert [len(b.members) for b in hold] == [3, 1]
    assert [len(b.members) for b in now] == [1, 2, 1]
    lat_now = [b.flush_t - u.t for b in now for u in b.members]
    assert lat_now == [0, 6, 1, 0]
    # the lone ack at t=30 waits for nothing under first_now and the full window under hold
    assert max(b.flush_t - u.t for b in hold for u in b.members) == 10


def test_first_now_saves_less_than_hold_on_the_same_acks():
    ids = [(i * 3.0, aid(7, i)) for i in range(30)]
    inst = G.ack_instances([ev(t, a, own=i + 1) for i, (t, a) in enumerate(ids)])
    args = (inst, (30,), G.SCOPE_ORIG, G.MODEL_SINGLE, 15, 1000.0, 500.0)
    hold = G.run_window_sweep(*args, G.POLICY_HOLD)["window_30s"]
    now = G.run_window_sweep(*args, G.POLICY_FIRST_NOW)["window_30s"]
    assert 0 < now["mc4_saved_s"] < hold["mc4_saved_s"]
    assert now["latency"]["max_s"] <= 30 and now["latency"]["p50_s"] < hold["latency"]["p50_s"]


def test_copy_structure_separates_gateway_copies_from_relay_forwards():
    a = aid(7, 1)
    events = [
        G.AckEvent(0, 0.0, 9, a, 4),  # gateway copy
        G.AckEvent(0, 0.5, 9, a, 4),  # repeat copy, same hop
        G.AckEvent(0, 3.0, 9, a, 3),  # relay forward
        G.AckEvent(0, 6.0, 9, a, 2),  # second relay forward
    ]
    inst = G.ack_instances(events)
    assert inst[0].m == 4 and inst[0].top_m == 2
    c = G.copy_structure(inst)
    assert c["events_at_highest_hop"] == 2
    assert c["relay_forward_share"] == 0.5
    assert c["repeat_copy_share_of_events"] == 0.25
