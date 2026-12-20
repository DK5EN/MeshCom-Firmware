"""Wiring of the targeted forwarding (MC5-ROUTE-01) in OnRxDone() and the copy phase: what the host test of the pure module cannot see."""

import os
import re
from pathlib import Path

SRC = Path(os.environ.get("MC5_SRC_DIR") or Path(__file__).resolve().parents[2] / "src")
LORA = (SRC / "lora_functions.cpp").read_text(encoding="utf-8")
RADIO = (SRC / "mc5_radio.cpp").read_text(encoding="utf-8")


def body(text: str, head: str) -> str:
    start = text.index(head)
    return text[start : text.index("\n}\n", start)]


ONRX = body(LORA, "void OnRxDone(")


def test_last_relay_of_a_path_is_no_mailbox_delivery() -> None:
    cond = ONRX[ONRX.index("bool bMboxPeerDelivery =") :]
    assert "mc5Rt == MC5_RR_NORMAL" in cond[: cond.index(";")]


def test_waiting_relay_is_kept_before_the_neighbour_rules_can_cancel_it() -> None:
    keep = ONRX.index("ringKeepForPath(payload + 1)")
    assert "g_mc5.rxMyTurn &&" in ONRX[keep - 60 : keep]
    assert keep < ONRX.index("nbrCopyMask(")
    assert "ringKind[i] = RING_KIND_OTHER;" in body(LORA, "static bool ringKeepForPath(")
    # and no second entry of the same id goes into the queue
    assert "mc5Relayed = mc5Queued || relayKnownTargeted(aprsmsg);" in ONRX


def test_every_end_of_a_converted_frame_reports_whether_it_was_relayed() -> None:
    tail = ONRX[ONRX.index("if(handleACK(payload, size, rssi, snr))") :]
    tail = tail[tail.index("memcpy(RcvBuffer, payload, size);") :]
    hey = tail.index(
        "NbrDirectInfo hn_direct_info"
    )  # neighbour reports ('@') never come from mc5RouteRx()
    for m in re.finditer(r"\breturn;", tail):
        if 0 < m.start() - hey < 1500:
            continue
        assert "mc5RouteRxEnd(" in tail[max(0, m.start() - 900) : m.start()], tail[
            m.start() - 200 : m.start()
        ]
    assert "mc5RouteRxEnd(mc5Relayed);" in tail


def test_blocked_relays_teach_nothing() -> None:
    rx = body(RADIO, "static bool mc5RouteRx(Mc5Frame &f)")
    cond = rx[: rx.index("mc5RouteOnRx(")]
    assert "!isBlockedCall(who) && !mc4RelayBlocked(f.relay, f.relayCount, csv)" in cond


def test_a_copy_that_never_went_out_is_no_failure_of_the_path() -> None:
    start = body(RADIO, "void mc5OnMc4TxStarted(")
    assert start.index("routeDropped(g_mc5.copyId)") < start.index("g_mc5.copyRouted = false;")
    assert start.index("routeDropped(g_mc5.copyId)") < start.index("if(!g_mc5.copies")
    assert "g_mc5.copyRouted = false;" in body(RADIO, "void mc5LogTx(")
    assert "routeDropped(g_mc5.copyId)" in body(RADIO, "void mc5LogSkip(")
