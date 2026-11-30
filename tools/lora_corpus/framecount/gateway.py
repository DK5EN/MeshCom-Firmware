"""Frame-count levers on gateway- and server-sent traffic (LORA-BYTES-01 wave 4a, document 06a).

Two levers, both modelled on the logged corpus (nothing here changes firmware):

1. ACK aggregation. A gateway answers every heard group or broadcast text with a 12 byte binary ACK
   (MC4) or the 5 byte MC5 ACK of 05a section 5.5. The functions batch the acks of a capture
   stream by a hold timer (the window opens at the first pending ack and closes `window_s`
   later), size the batched frame for MC4 and MC5, and sum the airtime before and after.
2. Time-sync beacons (`{CET}` control texts). The functions summarise count, sources and
   interval, and price three changes: a typed MC5 time frame, a time field inside the gateway HEY,
   and a longer beacon interval.

Everything takes plain tuples, so the unit tests use invented frames. Airtime comes from
`lora_corpus.toa.toa_for` (EU8: SF11, BW 250 kHz, CR 4/6, preamble 8, symbol-rounded). Every
"after" figure is modelled; the "before" figures are measured on the corpus.
"""

from __future__ import annotations

import bisect
import math
from collections import defaultdict
from collections.abc import Iterable, Sequence
from dataclasses import dataclass, field
from typing import NamedTuple

if __package__ in (None, ""):  # pragma: no cover - only when run as a plain script
    import sys
    from pathlib import Path

    sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
    from lora_corpus.encoders.structure import ID_BITS
    from lora_corpus.toa import toa_for
else:
    from ..encoders.structure import ID_BITS
    from ..toa import toa_for

# ------------------------------------------------------------------ constants

MC4_ACK_BYTES = 12  # src/gw_ack_frame.h:19-25
MC5_ACK_BYTES = 5  # 05a section 5.5: type 8, hop 3, originator hash 16, counter 12 (+ retry bits)
MC4_AGG_FIXED = 7  # assumed new MC4 type: type 1, own id 4, flags+hop 1, count 1
MC4_ID_BYTES = 4  # full 32 bit acked id per entry
MC5_ORIG_FIXED_BITS = 8 + 3 + 16 + 4  # type, hop, originator hash, count (05a section 5.5)
MC5_ALL_FIXED_BITS = 8 + 3 + 6  # type, hop, count (up to 63 entries)
MC5_ID_BITS = ID_BITS  # 12 bit counter plus retry bits per acked id
MC5_ALL_ID_BITS = 16 + ID_BITS  # originator hash plus counter per entry
MAX_IDS_ORIG = 15  # 4 bit count
MAX_IDS_ALL = 30

GAP_SAME_FRAME_S = 120.0  # events of one (acked id, own ack id) closer than this are one ack frame
TX_GAP_S = 3600.0  # heard events of one (gateway, msg id) further apart are different frames
GAP_SAME_EPISODE_S = 300.0  # acks of one acked id closer than this belong to one acking episode
RETRY_WAIT_S = 40.0  # src/lora_functions.cpp:3381-3384 (21 ticks of 2 s)
LATENCY_THRESHOLDS_S = (10.0, 30.0, 40.0)

SCOPE_ORIG = "orig"  # one frame per originator and window
SCOPE_ALL = "all"  # one frame per window for every originator
MODEL_SEPARATE = "separate_ackers"  # every acker aggregates on its own
MODEL_SINGLE = "single_acker"  # one acker per capture stream, duplicate ackers collapsed


# ------------------------------------------------------------------ records


class AckEvent(NamedTuple):
    """One heard binary ACK line."""

    stream: int
    ts: float
    own_id: int  # ack frame id (millis() at build time)
    acked_id: int
    hop: int = -1  # remaining hops (low nibble of byte 5); the gateway sends the highest


class AckInstance(NamedTuple):
    """One ack frame as the stream heard it: copies and relay forwards folded into `m`."""

    stream: int
    acked_id: int
    own_id: int
    t: float  # first time heard
    m: int  # events (copies and forwards) heard
    top_m: int = 0  # of those, events at the highest hop value heard: the gateway's own copies


class AckUnit(NamedTuple):
    """One ack an acker would send: what the aggregation batches."""

    stream: int
    slot: int  # acker slot inside the stream (0 for the single-acker model)
    acked_id: int
    t: float
    m: float  # heard events of this ack


class Batch(NamedTuple):
    key: tuple
    members: tuple[AckUnit, ...]
    flush_t: float


class Beacon(NamedTuple):
    """One heard or sent time-sync control frame."""

    stream: int
    ts: float | None
    sent: bool  # TX event (own or relayed) instead of a heard event
    origin: int  # opaque index of the originator, never a call sign
    msg_id: int
    relays: int
    bytes_mc4: int
    bytes_mc5_text: int  # V5 frame with the 24 character text payload
    bytes_mc5_typed: int  # V5 header plus a 32 bit epoch field
    epoch: float | None  # time carried in the payload (UTC seconds)


class Carrier(NamedTuple):
    """One heard gateway HEY: a frame that could carry a time field or ack ids."""

    stream: int
    ts: float | None
    origin: int
    msg_id: int
    bytes_mc4: int
    bytes_mc5: int


# ------------------------------------------------------------------ helpers


def percentile(values: Sequence[float], p: float) -> float:
    """Nearest-rank percentile of a sequence (0 for an empty one)."""
    if not values:
        return 0.0
    s = sorted(values)
    return s[min(len(s) - 1, max(0, math.ceil(p / 100 * len(s)) - 1))]


def share(part: float, whole: float) -> float:
    return round(part / whole, 4) if whole else 0.0


def agg_bytes_mc4(k: int) -> int:
    """MC4 frame carrying `k` acked ids (a single id goes as today's 12 byte ACK)."""
    return MC4_ACK_BYTES if k <= 1 else MC4_AGG_FIXED + MC4_ID_BYTES * k


def agg_bytes_mc5(k: int, scope: str) -> int:
    """MC5 frame carrying `k` acked ids (a single id goes as the 5 byte ACK)."""
    if k <= 1:
        return MC5_ACK_BYTES
    if scope == SCOPE_ORIG:
        return math.ceil((MC5_ORIG_FIXED_BITS + MC5_ID_BITS * k) / 8)
    return math.ceil((MC5_ALL_FIXED_BITS + MC5_ALL_ID_BITS * k) / 8)


def piggy_bytes(k: int, mc5: bool) -> int:
    """Bytes `k` acked ids add to a carrier frame (count field included)."""
    if k <= 0:
        return 0
    if mc5:
        return math.ceil((6 + MC5_ALL_ID_BITS * k) / 8)
    return 1 + MC4_ID_BYTES * k


# ------------------------------------------------------------------ ack model


def ack_instances(events: Iterable[AckEvent], gap_s: float = GAP_SAME_FRAME_S) -> list[AckInstance]:
    """Fold heard ack events into ack frames.

    Events with the same stream, acked id and own ack id are copies (the gateway repeat, relay
    forwards). A gap above `gap_s` starts a new frame: the 10 bit message counter wraps, so one
    acked id returns hours later.
    """
    groups: dict[tuple[int, int, int], list[tuple[float, int]]] = defaultdict(list)
    for e in events:
        groups[(e.stream, e.acked_id, e.own_id)].append((e.ts, e.hop))
    out: list[AckInstance] = []

    def close(stream: int, acked: int, own: int, run: list[tuple[float, int]]) -> None:
        top = max(h for _t, h in run)
        out.append(
            AckInstance(
                stream, acked, own, run[0][0], len(run), sum(1 for _t, h in run if h == top)
            )
        )

    for (stream, acked, own), evs in groups.items():
        evs.sort()
        run = [evs[0]]
        for e in evs[1:]:
            if e[0] - run[-1][0] > gap_s:
                close(stream, acked, own, run)
                run = []
            run.append(e)
        close(stream, acked, own, run)
    out.sort(key=lambda i: (i.stream, i.t, i.acked_id, i.own_id))
    return out


def ack_episodes(
    instances: Iterable[AckInstance], gap_s: float = GAP_SAME_EPISODE_S
) -> list[tuple[int, int, list[AckInstance]]]:
    """Ack frames grouped per acked id and episode: (stream, acked id, frames by arrival).

    Frames of one acked id closer than `gap_s` belong to one episode (every gateway that heard
    the text answers it once); a longer gap is the message counter coming round again.
    """
    by_id: dict[tuple[int, int], list[AckInstance]] = defaultdict(list)
    for i in instances:
        by_id[(i.stream, i.acked_id)].append(i)
    out: list[tuple[int, int, list[AckInstance]]] = []
    for (stream, acked), frames in by_id.items():
        frames.sort(key=lambda i: (i.t, i.own_id))
        episodes: list[list[AckInstance]] = [[frames[0]]]
        for f in frames[1:]:
            if f.t - episodes[-1][-1].t > gap_s:
                episodes.append([])
            episodes[-1].append(f)
        out.extend((stream, acked, ep) for ep in episodes)
    return out


def ack_units(instances: Iterable[AckInstance], model: str) -> list[AckUnit]:
    """Turn ack frames into per-acker acks.

    Several gateways that hear one text each send their own ACK, with their own ack id. The ack
    frame carries no gateway identity, so the acker is not known. `separate_ackers` numbers the
    frames of one acked id by arrival (first, second, ...) and treats frame number n as acker n:
    only acks of the same number can be batched. `single_acker` keeps one unit per acked id (the
    first frame, with the events of all frames added), as if one acker served the stream.
    """
    units: list[AckUnit] = []
    for stream, acked, ep in ack_episodes(instances):
        if model == MODEL_SINGLE:
            units.append(AckUnit(stream, 0, acked, ep[0].t, float(sum(f.m for f in ep))))
        else:
            units.extend(AckUnit(stream, n, acked, f.t, float(f.m)) for n, f in enumerate(ep))
    units.sort(key=lambda u: (u.stream, u.t, u.acked_id))
    return units


POLICY_HOLD = "hold"  # every ack waits for the window to close
POLICY_FIRST_NOW = "first_now"  # the first ack of a window goes out at once, followers are batched


def batch_units(
    units: Iterable[AckUnit],
    window_s: float,
    scope: str,
    max_ids: int,
    policy: str = POLICY_HOLD,
) -> list[Batch]:
    """Hold-timer batching. The window opens at the first pending ack of its key and closes
    `window_s` later; it closes early when it holds `max_ids` acks (flush at the last arrival).

    `first_now`: the ack that would open a window is sent at once as a single frame and the
    acks that follow within `window_s` are batched, so no ack waits longer than `window_s` and
    a lone ack waits not at all.
    """
    groups: dict[tuple, list[AckUnit]] = defaultdict(list)
    for u in units:
        key = (
            (u.stream, u.slot, u.acked_id >> ID_BITS) if scope == SCOPE_ORIG else (u.stream, u.slot)
        )
        groups[key].append(u)
    out: list[Batch] = []
    for key, items in groups.items():
        items.sort(key=lambda u: u.t)
        i = 0
        while i < len(items):
            t0 = items[i].t
            if policy == POLICY_FIRST_NOW:
                out.append(Batch(key, (items[i],), t0))
                i += 1
                if i >= len(items) or items[i].t - t0 > window_s:
                    continue
            j = i + 1
            while j < len(items) and items[j].t - t0 <= window_s and j - i < max_ids:
                j += 1
            members = tuple(items[i:j])
            full = len(members) >= max_ids
            flush = members[-1].t if full else t0 + window_s
            out.append(Batch(key, members, flush))
            i = j
    out.sort(key=lambda b: (b.key[0], b.flush_t))
    return out


@dataclass
class AckTally:
    """Heard-event and airtime sums for one population of ack frames."""

    acks: int = 0  # acked ids (units)
    frames_before: float = 0.0  # heard events today
    frames_after: float = 0.0
    mc4_before_s: float = 0.0
    mc4_after_s: float = 0.0
    mc5_before_s: float = 0.0
    mc5_after_s: float = 0.0
    latencies: list[float] = field(default_factory=list)

    def add(self, other: AckTally) -> None:
        self.acks += other.acks
        self.frames_before += other.frames_before
        self.frames_after += other.frames_after
        self.mc4_before_s += other.mc4_before_s
        self.mc4_after_s += other.mc4_after_s
        self.mc5_before_s += other.mc5_before_s
        self.mc5_after_s += other.mc5_after_s
        self.latencies += other.latencies


MC4_ACK_S = toa_for(MC4_ACK_BYTES)
MC5_ACK_S = toa_for(MC5_ACK_BYTES)


def evaluate_batches(batches: Iterable[Batch], scope: str) -> dict[int, AckTally]:
    """Airtime before and after batching, per stream.

    Before: every ack as it is heard today (`m` events at 12 or 5 bytes). After: one frame per
    batch heard `mean(m)` times (the members' copies and forwards are the same acker and relays,
    so they repeat for the merged frame).
    """
    per: dict[int, AckTally] = defaultdict(AckTally)
    for b in batches:
        t = per[b.key[0]]
        ms = [u.m for u in b.members]
        k = len(ms)
        mean_m = sum(ms) / k
        t.acks += k
        t.frames_before += sum(ms)
        t.frames_after += mean_m
        t.mc4_before_s += sum(ms) * MC4_ACK_S
        t.mc5_before_s += sum(ms) * MC5_ACK_S
        t.mc4_after_s += mean_m * toa_for(agg_bytes_mc4(k))
        t.mc5_after_s += mean_m * toa_for(agg_bytes_mc5(k, scope))
        t.latencies += [b.flush_t - u.t for u in b.members]
    return per


def sum_tallies(per: dict[int, AckTally]) -> AckTally:
    total = AckTally()
    for t in per.values():
        total.add(t)
    return total


def latency_summary(lat: Sequence[float]) -> dict:
    return {
        "mean_s": round(sum(lat) / len(lat), 1) if lat else 0.0,
        "p50_s": round(percentile(lat, 50), 1),
        "p90_s": round(percentile(lat, 90), 1),
        "max_s": round(max(lat), 1) if lat else 0.0,
        **{
            f"share_over_{int(x)}s": share(sum(1 for v in lat if v > x), len(lat))
            for x in LATENCY_THRESHOLDS_S
        },
    }


def tally_summary(t: AckTally, t4_s: float, t5_s: float) -> dict:
    """JSON block for one configuration; `t4_s`/`t5_s` are the total heard airtimes of the mix."""
    s4 = t.mc4_before_s - t.mc4_after_s
    s5 = t.mc5_before_s - t.mc5_after_s
    return {
        "acks": t.acks,
        "frames_before": round(t.frames_before, 1),
        "frames_after": round(t.frames_after, 1),
        "frames_saved_share": share(t.frames_before - t.frames_after, t.frames_before),
        "mc4_ack_airtime_saved_share": share(s4, t.mc4_before_s),
        "mc5_ack_airtime_saved_share": share(s5, t.mc5_before_s),
        "mc4_saved_s": round(s4, 1),
        "mc5_saved_s": round(s5, 1),
        "mc4_saved_of_total_mc4_airtime": share(s4, t4_s),
        "mc5_saved_of_total_mc5_airtime": share(s5, t5_s),
        "latency": latency_summary(t.latencies),
    }


def run_window_sweep(
    instances: Sequence[AckInstance],
    windows: Sequence[float],
    scope: str,
    model: str,
    max_ids: int,
    t4_s: float,
    t5_s: float,
    policy: str = POLICY_HOLD,
) -> dict:
    units = ack_units(instances, model)
    out = {}
    for w in windows:
        total = sum_tallies(evaluate_batches(batch_units(units, w, scope, max_ids, policy), scope))
        out[f"window_{int(w)}s"] = tally_summary(total, t4_s, t5_s)
    return out


def suppression_only(instances: Sequence[AckInstance]) -> dict:
    """Only the first acker answers an acked id; later ackers hear it and stay silent.

    Counts events: the silent ackers' frames and the relay forwards of them disappear.
    """
    eps = ack_episodes(instances)
    before = sum(f.m for _s, _a, ep in eps for f in ep)
    after = sum(ep[0].m for _s, _a, ep in eps)
    sizes = [len(ep) for _s, _a, ep in eps]
    return {
        "acked_id_episodes": len(eps),
        "ack_frames_per_episode_mean": round(sum(sizes) / max(len(sizes), 1), 2),
        "episodes_with_two_or_more_ackers_share": share(
            sum(1 for n in sizes if n >= 2), len(sizes)
        ),
        "events_before": before,
        "events_after": after,
        "events_saved_share": share(before - after, before),
    }


def copy_structure(instances: Sequence[AckInstance]) -> dict:
    """Where the heard events of the ack frames come from.

    Events at the highest hop value of a frame are the gateway's own transmissions (the repeat
    copy of GWACK-01 included); the rest are relay forwards, which carry a lower hop value.
    A capture that only hears a frame through a relay sees the relay's copy as its highest hop
    value, so the own-copy count is a lower bound on the first-hop share.
    """
    n = sum(i.m for i in instances)
    top = sum(i.top_m for i in instances)
    first = len(instances)
    return {
        "events": n,
        "events_at_highest_hop": top,
        "events_below_highest_hop_relay_forwards": n - top,
        "relay_forward_share": share(n - top, n),
        "repeat_copy_events_beyond_the_first_at_highest_hop": top - first,
        "repeat_copy_share_of_events": share(top - first, n),
    }


def concentration(instances: Sequence[AckInstance], top: int = 3) -> dict:
    """How concentrated the acked ids are on a few originators (the aggregation gain lives there)."""
    ids: dict[int, set[tuple[int, int]]] = defaultdict(set)
    for i in instances:
        ids[i.acked_id >> ID_BITS].add((i.stream, i.acked_id))
    counts = sorted((len(v) for v in ids.values()), reverse=True)
    total = sum(counts)
    return {
        "originators": len(counts),
        "stream_acked_ids": total,
        f"top_{top}_originators_share": share(sum(counts[:top]), total),
        "originators_with_one_id_share": share(sum(1 for c in counts if c == 1), len(counts)),
    }


# ------------------------------------------------------------------ piggybacking


def piggyback_wait(units: Iterable[AckUnit], carriers: Iterable[Carrier]) -> list[float]:
    """Seconds from each ack to the next carrier frame heard in the same stream.

    The carrier is a distinct gateway HEY (first time its `(origin, msg_id)` is heard in the
    stream), the proxy of the acking gateway's next own frame. Acks after the last carrier of
    their stream wait forever and are dropped from the list.
    """
    firsts: dict[int, dict[tuple[int, int], float]] = defaultdict(dict)
    for c in carriers:
        if c.ts is None:
            continue
        d = firsts[c.stream]
        key = (c.origin, c.msg_id)
        if key not in d or c.ts < d[key]:
            d[key] = c.ts
    times = {s: sorted(d.values()) for s, d in firsts.items()}
    waits = []
    for u in units:
        ts = times.get(u.stream)
        if not ts:
            continue
        i = bisect.bisect_left(ts, u.t)
        if i < len(ts):
            waits.append(ts[i] - u.t)
    return waits


def piggyback(units: Iterable[AckUnit], carriers: Iterable[Carrier], max_wait_s: float) -> dict:
    """Ack ids ride on the next gateway HEY instead of an own frame.

    An ack is carried when a distinct gateway HEY of the same stream is first heard within
    `max_wait_s` after it; otherwise it goes out as today. Saved: the carried acks' own frames.
    Added: the longer carrier frames, for every heard event of a carrying HEY, symbol-rounded.
    """
    by_stream: dict[int, dict[tuple[int, int], list[Carrier]]] = defaultdict(
        lambda: defaultdict(list)
    )
    for c in carriers:
        if c.ts is not None:
            by_stream[c.stream][(c.origin, c.msg_id)].append(c)
    sched: dict[int, list[tuple[float, tuple[int, int]]]] = {}
    for s, d in by_stream.items():
        sched[s] = sorted(
            (min(e.ts for e in evs if e.ts is not None), key) for key, evs in d.items()
        )
    assigned: dict[tuple[int, tuple[int, int]], list[AckUnit]] = defaultdict(list)
    total = carried = 0
    before4 = before5 = 0.0
    waits: list[float] = []
    for u in units:
        total += 1
        before4 += u.m * MC4_ACK_S
        before5 += u.m * MC5_ACK_S
        times = sched.get(u.stream)
        if not times:
            continue
        i = bisect.bisect_left(times, (u.t, (-1, -1)))
        if i < len(times) and times[i][0] - u.t <= max_wait_s:
            waits.append(times[i][0] - u.t)
            assigned[(u.stream, times[i][1])].append(u)
            carried += 1
    saved4 = saved5 = added4 = added5 = 0.0
    for (s, key), us in assigned.items():
        k = len(us)
        saved4 += sum(u.m for u in us) * MC4_ACK_S
        saved5 += sum(u.m for u in us) * MC5_ACK_S
        for e in by_stream[s][key]:
            added4 += toa_for(e.bytes_mc4 + piggy_bytes(k, False)) - toa_for(e.bytes_mc4)
            added5 += toa_for(e.bytes_mc5 + piggy_bytes(k, True)) - toa_for(e.bytes_mc5)
    return {
        "max_wait_s": max_wait_s,
        "acks": total,
        "acks_carried_share": share(carried, total),
        "wait_p50_s": round(percentile(waits, 50), 1),
        "wait_p90_s": round(percentile(waits, 90), 1),
        "mc4_net_saved_s": saved4 - added4,
        "mc5_net_saved_s": saved5 - added5,
        "mc4_net_saved_of_ack_airtime": share(saved4 - added4, before4),
        "mc5_net_saved_of_ack_airtime": share(saved5 - added5, before5),
    }


# ------------------------------------------------------------------ baseline and ratios


@dataclass(frozen=True)
class Baseline:
    """Heard-event airtime of the whole mix, MC4 and MC5 (V6 reweighted), from 05's summary."""

    t4_s: float
    t5_s: float
    kind_t4_s: dict[str, float]
    kind_t5_s: dict[str, float]

    @property
    def ratio(self) -> float:
        return self.t5_s / self.t4_s

    @property
    def transition(self) -> float:
        return 1 + self.ratio


def baseline_from_structure(summary: dict) -> Baseline:
    """MC4 and MC5 total airtime from `structure_summary.json`.

    MC4 = V0 mean time on air x events per kind. MC5 = V5 per kind x the V6/V5 airtime ratio of
    that kind (05a section 3a), the same reweighting that gives the 0.527.
    """
    heard = summary["populations"]["heard_events"]
    ratios = summary["V6_reweighted"]["per_kind"]
    k4: dict[str, float] = {}
    k5: dict[str, float] = {}
    for kind, block in heard.items():
        if kind == "ALL":
            continue
        n = block["V0"]["n"]
        k4[kind] = n * block["V0"]["mean_toa_ms"] / 1000
        r = ratios.get(kind, {}).get("ratio_v6_over_v5_airtime_cr46", 1.0)
        k5[kind] = n * block["V5"]["mean_toa_ms"] / 1000 * r
    return Baseline(sum(k4.values()), sum(k5.values()), k4, k5)


def ratio_effects(base: Baseline, s4_s: float, s5_s: float) -> dict:
    """What saving `s4_s` MC4 seconds and `s5_s` MC5 seconds do to the two headline ratios.

    The 05 ratios are MC5 airtime over MC4 airtime of the same traffic, and (MC4 + MC5) over MC4.
    `mc5_only` leaves MC4 as logged; `both` applies the lever to the MC4 frames too, which lowers
    the load the transition is measured against only through the numerator, because the
    reference stays today's MC4 airtime.
    """
    t4, t5 = base.t4_s, base.t5_s
    return {
        "saved_share_of_mc4_airtime": share(s4_s, t4),
        "saved_share_of_mc5_airtime": share(s5_s, t5),
        "mc5_over_mc4_mc5_only": round((t5 - s5_s) / t4, 4),
        "mc5_over_mc4_both_levers_on_both": round((t5 - s5_s) / (t4 - s4_s), 4),
        "transition_mc5_only": round((t4 + t5 - s5_s) / t4, 4),
        "transition_both": round((t4 - s4_s + t5 - s5_s) / t4, 4),
        "baseline_mc5_over_mc4": round(t5 / t4, 4),
        "baseline_transition": round(1 + t5 / t4, 4),
    }


# ------------------------------------------------------------------ time sync


def beacon_summary(beacons: Sequence[Beacon]) -> dict:
    """Counts, sources and interval of the time-sync beacons, without any call sign."""
    heard = [b for b in beacons if not b.sent]
    sent = [b for b in beacons if b.sent]
    distinct = {(b.origin, b.msg_id) for b in beacons}
    per_origin: dict[int, set[tuple[int, float | None]]] = defaultdict(set)
    for b in beacons:
        if b.epoch is not None:
            per_origin[b.origin].add((b.msg_id, b.epoch))
    by_origin = sorted(
        ((o, sum(1 for b in beacons if b.origin == o)) for o in per_origin), key=lambda x: -x[1]
    )
    interval: dict[str, dict] = {}
    for rank, (o, _n) in enumerate(by_origin[:4], start=1):
        epochs = sorted({e for _m, e in per_origin[o]})
        gaps = [b - a for a, b in zip(epochs, epochs[1:])]
        if gaps:
            interval[f"source_{rank}"] = {
                "distinct_beacons": len(epochs),
                "gap_p10_s": round(percentile(gaps, 10)),
                "gap_p50_s": round(percentile(gaps, 50)),
                "gap_p90_s": round(percentile(gaps, 90)),
            }
    total_events = sum(n for _o, n in by_origin) or 1
    return {
        "heard_events": len(heard),
        "sent_events": len(sent),
        "distinct_beacons": len(distinct),
        "heard_events_per_distinct_beacon": round(len(beacons) / max(len(distinct), 1), 2),
        "sources": len(by_origin),
        "top_3_sources_share_of_events": share(sum(n for _o, n in by_origin[:3]), total_events),
        "interval_per_source": interval,
        "heard_by_relay_count": {
            str(r): sum(1 for b in heard if b.relays == r)
            for r in sorted({b.relays for b in heard})
        },
    }


def beacon_airtime(beacons: Iterable[Beacon]) -> dict:
    """Heard airtime of the beacons in seconds: MC4 as logged, MC5 as text, MC5 as typed field."""
    t4 = t5t = t5y = 0.0
    n = 0
    for b in beacons:
        if b.sent:
            continue
        n += 1
        t4 += toa_for(b.bytes_mc4)
        t5t += toa_for(b.bytes_mc5_text)
        t5y += toa_for(b.bytes_mc5_typed)
    return {"events": n, "mc4_s": t4, "mc5_text_s": t5t, "mc5_typed_s": t5y}


def slot_coverage(
    beacon_times: Iterable[tuple[int, float | None]],
    carrier_times: Iterable[tuple[int, float | None]],
    slot_s: float = 600.0,
    min_slots: int = 36,
) -> dict:
    """Share of `slot_s` slots in which a node hears at least one beacon, and one carrier.

    Streams with fewer than `min_slots` active slots (6 h at 10 minutes) are left out. A slot
    counts as active when the stream heard any beacon or carrier in it.
    """
    b_slots: dict[int, set[int]] = defaultdict(set)
    c_slots: dict[int, set[int]] = defaultdict(set)
    for s, t in beacon_times:
        if t is not None:
            b_slots[s].add(int(t // slot_s))
    for s, t in carrier_times:
        if t is not None:
            c_slots[s].add(int(t // slot_s))
    active = with_b = with_c = with_any = streams = 0
    for s in set(b_slots) | set(c_slots):
        slots = b_slots[s] | c_slots[s]
        if len(slots) < min_slots:
            continue
        streams += 1
        active += len(slots)
        with_b += len(b_slots[s])
        with_c += len(c_slots[s])
        with_any += len(slots)
    return {
        "streams": streams,
        "active_slots": active,
        "slot_with_beacon_share": share(with_b, active),
        "slot_with_gateway_hey_share": share(with_c, active),
        "slot_with_either_share": share(with_any, active),
    }


def transmissions(carriers: Iterable[Carrier], gap_s: float = TX_GAP_S) -> list[list[Carrier]]:
    """Group heard gateway HEY events into transmissions across capture streams.

    `origin` and `msg_id` are corpus-wide, so one transmission heard by several capture streams
    shares `(origin, msg_id)`. Events of that key further apart than `gap_s` are different
    transmissions (the message counter wraps). Events without a time join the first group of
    their key.
    """
    by_key: dict[tuple[int, int], list[Carrier]] = defaultdict(list)
    for c in carriers:
        by_key[(c.origin, c.msg_id)].append(c)
    groups: list[list[Carrier]] = []
    for evs in by_key.values():
        timed = sorted((e for e in evs if e.ts is not None), key=lambda e: e.ts or 0.0)
        untimed = [e for e in evs if e.ts is None]
        key_groups: list[list[Carrier]] = []
        for e in timed:
            if key_groups and (e.ts or 0.0) - (key_groups[-1][-1].ts or 0.0) <= gap_s:
                key_groups[-1].append(e)
            else:
                key_groups.append([e])
        if not key_groups:
            key_groups.append([])
        key_groups[0].extend(untimed)
        groups.extend(key_groups)
    return groups


def fold_into_carriers(
    carriers: Sequence[Carrier], extra_mc4: int, extra_mc5: int, slot_s: float | None
) -> dict:
    """Airtime a time field adds to gateway HEYs heard in the corpus.

    `slot_s` None: every heard gateway HEY carries the field (upper bound of the cost). A number:
    each gateway puts the field into one HEY per slot, the first one it sends in the slot (first
    time heard in any stream, `transmissions`). The cost is the symbol-rounded airtime of the
    longer frame minus the old one, for every heard event of a carrying transmission in every
    stream: the same frame is heard wherever the stream hears it, and carries the field there.
    """
    groups = transmissions(carriers)
    chosen: list[list[Carrier]]
    if slot_s is None:
        chosen = groups
    else:
        first_in_slot: dict[tuple[int, int], tuple[float, list[Carrier]]] = {}
        for g in groups:
            ts = [e.ts for e in g if e.ts is not None]
            if not ts:
                continue
            t0 = min(ts)
            slot = (g[0].origin, int(t0 // slot_s))
            if slot not in first_in_slot or t0 < first_in_slot[slot][0]:
                first_in_slot[slot] = (t0, g)
        chosen = [v[1] for v in first_in_slot.values()]
    c4 = c5 = 0.0
    n = 0
    for g in chosen:
        for e in g:
            n += 1
            c4 += toa_for(e.bytes_mc4 + extra_mc4) - toa_for(e.bytes_mc4)
            c5 += toa_for(e.bytes_mc5 + extra_mc5) - toa_for(e.bytes_mc5)
    return {"carrying_events": n, "mc4_added_s": c4, "mc5_added_s": c5}


def interval_saving(share_now: float, interval_now_s: float, interval_new_s: float) -> float:
    """Airtime share saved when beacons go from every `interval_now_s` to every `interval_new_s`
    (linear: the beacons per hour fall by the interval ratio, relays follow)."""
    if interval_new_s <= interval_now_s:
        return 0.0
    return share_now * (1 - interval_now_s / interval_new_s)
