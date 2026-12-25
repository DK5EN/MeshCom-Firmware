"""Tests for tools/lora_corpus/linkbudget.py (link budget of relay links from HEY signal reports).

Every frame here is invented; call signs are DL0ABC-1 style.
"""

from __future__ import annotations

import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus import linkbudget as L  # noqa: E402
from lora_corpus.parse import DIR_MH, KIND_HEY, KIND_POS, KIND_TXT, KIND_TXT_ACK, Frame  # noqa: E402

A, B, C, G = "DL0ABC-1", "DL0ABC-2", "DL0ABC-3", "DL0ABC-10"


def hey(path: tuple[str, ...], payload: str, msg_id: int = 1, dest: str = "H") -> Frame:
    return Frame(DIR_MH, "MH-LoRa", 60, "@", msg_id, kind=KIND_HEY, path=path, dest=dest,
                 payload=payload)


def test_hey_hops_maps_report_k_to_hop_k() -> None:
    f = hey((A, B, C), "R5;3,110,-12;4,95,3;")
    assert L.hey_hops(f) == [(A, B, -12), (B, C, 3)]


def test_hey_hops_report_without_neighbour_count() -> None:
    assert L.hey_hops(hey((A, B), "R110,-7;")) == [(A, B, -7)]


def test_hey_hops_rejects_unrelayed_other_kinds_and_surplus_reports() -> None:
    assert L.hey_hops(hey((A,), "R5;")) == []
    assert L.hey_hops(hey((A, B), "R5;3,110,-12;4,95,3;")) == []  # two reports, one relay
    pos = Frame(DIR_MH, "MH-LoRa", 60, "!", 1, kind=KIND_POS, path=(A, B), payload="R1,90,-3;")
    assert L.hey_hops(pos) == []


def test_graph_counts_a_reception_once() -> None:
    g = L.LinkGraph()
    g.add(hey((A, B), "R5;3,110,-12;", msg_id=7))
    g.add(hey((A, B), "R5;3,110,-12;", msg_id=7))  # same frame on a second capture stream
    g.add(hey((A, B, C), "R5;3,110,-12;4,95,3;", msg_id=7))  # heard again one hop later
    assert g.links[(A, B)] == [-12]
    assert g.links[(B, C)] == [3]
    g.add(hey((A, B), "R5;3,112,-14;", msg_id=8))
    assert g.links[(A, B)] == [-12, -14]


def test_graph_marks_gateways_from_hg_origin() -> None:
    g = L.LinkGraph()
    g.add(hey((G,), "R9;", dest="HG"))
    g.add(hey((A,), "R2;"))
    assert g.gateways == {G}


def test_analyse_drops_links_below_threshold() -> None:
    med = {(A, B): -18.0, (B, G): -5.0, (C, G): -19.0}
    weights = {(A, B): 10, (B, G): 30, (C, G): 10}
    today = L.analyse(med, weights, {G}, float("-inf"))
    assert today["links_lost_pct"] == 0.0
    assert today["reach_relaying_gateway_pct"] == 100.0
    faster = L.analyse(med, weights, {G}, -17.5)
    assert faster["links_lost_pct"] == 66.7
    assert faster["traffic_on_lost_links_pct"] == 40.0
    assert faster["senders_heard_by_no_relay"] == 2  # A and C
    assert faster["isolated_nodes"] == 2
    assert faster["reach_relaying_gateway_pct"] == 50.0  # B and the gateway itself


def test_analyse_respects_the_hop_budget() -> None:
    chain = [f"DL0XYZ-{i}" for i in range(1, 8)] + [G]  # seven hops to the gateway
    med = {(a, b): 0.0 for a, b in zip(chain, chain[1:])}
    res = L.analyse(med, {k: 1 for k in med}, {G}, -99.0)
    # the gateway and the five nodes within MAX_TRANSMISSIONS reach it, the two farthest do not
    assert res["reach_relaying_gateway_pct"] == round(100.0 * 6 / 8, 1)


def test_summarise_floors_and_steps() -> None:
    g = L.LinkGraph()
    mid = 0
    for snr_ab, snr_bg in [(-20, -4)] * 5 + [(-18, -4)] * 95 + [(-16, -4)] * 100:
        mid += 1
        g.add(hey((A, B, G), f"R5;3,110,{snr_ab};4,95,{snr_bg};", msg_id=mid))
    g.add(hey((G,), "R9;", dest="HG", msg_id=9999))
    s = L.summarise(g)
    assert s["meta"]["hop_receptions"] == 400
    assert s["meta"]["links"] == 2
    assert s["meta"]["data_floor_db"] == -20.0  # 1st percentile
    p = s["profiles"]
    assert p["SF11_data_floor"]["links_lost_pct"] == 0.0
    # median of A->B is -17: kept one step up (-17.5), lost two steps up (-15.0)
    assert p["SF10_data_floor"]["links_lost_pct"] == 0.0
    assert p["SF9_data_floor"]["links_lost_pct"] == 50.0
    assert p["SF9_data_floor"]["senders_heard_by_no_relay"] == 1
    assert p["SF10_datasheet_floor"]["threshold_db"] == -15.0
    assert p["SF10_data_floor"]["receptions_below_pct"] == 25.0


def test_summarise_empty_graph() -> None:
    assert L.summarise(L.LinkGraph())["meta"]["hop_receptions"] == 0


def test_symmetry_counts_only_links_between_relays() -> None:
    # A and B relay for each other, C only sends: C->B has no reverse and no relay at its start
    med = {(A, B): -5.0, (B, A): -16.0, (C, B): -3.0, (B, G): -4.0, (G, B): -19.0}
    s = L.symmetry(med, -17.5)
    assert s["relay_to_relay_links"] == 4  # C is not a receiving relay
    assert s["reverse_direction_observed_pct"] == 100.0
    # forward at or above the floor: A->B, B->A, B->G; their reverse is above it for the first two
    assert s["reverse_also_at_or_above_floor_pct"] == 66.7
    assert s["abs_snr_difference_db"]["median"] == 13.0


def txt(kind: str, path: tuple[str, ...], dest: str, msg_id: int) -> Frame:
    return Frame(DIR_MH, "MH-LoRa", 60, ":", msg_id, kind=kind, path=path, dest=dest, payload="x")


def test_personal_messages_share_and_transmitters() -> None:
    pm = L.PersonalMessages()
    pm.add(txt(KIND_TXT, (A,), C, 1))  # heard directly
    pm.add(txt(KIND_TXT, (A, B), C, 1))  # and again from relay B
    pm.add(txt(KIND_TXT, (A, B, G), C, 1))  # and from relay G, two relays deep
    pm.add(txt(KIND_TXT, (A, B), "262", 2))  # group text: not personal
    pm.add(txt(KIND_TXT, (A, B), "*", 3))  # broadcast: not personal
    pm.add(txt(KIND_TXT_ACK, (C, B), A, 9))
    s = pm.summary(heard_frames=100)
    assert s["share_of_heard_events_pct"] == 4.0
    assert s["message"] == {
        "heard_events": 3,
        "distinct": 1,
        "mean_distinct_transmitters_heard": 3.0,
        "median_distinct_transmitters_heard": 3,
        "mean_relays_in_deepest_copy": 2.0,
    }
    assert s["receipt"]["distinct"] == 1
    assert pm.summary(0)["share_of_heard_events_pct"] == 0.0
