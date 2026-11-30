"""Frame-count levers on node beacons (LORA-BYTES-01, wave 4a, document 06b).

Two beacon kinds are 62% of heard frames and 71% of heard airtime: POS (position beacon, '!')
and HEY (neighbour beacon, '@' to H or HG). This module measures, on the heard-event corpus, how
much airtime fewer beacon frames would save, for MC4 as logged and for MC5 (the V5 structure
encoder of `encoders/structure.py`, scaled to V6 with the per-kind ratio of 05a).

Pipeline: `Collector.observe` folds every logged POS or HEY event into a *message* (origin, msg id,
frame type, time cluster). A message is one original transmission with all heard copies attached
(relay copies and copies heard by several capture streams). A policy then decides per message of
one sender, in time order, whether the sender would still have transmitted it. Dropping a message
removes every heard copy of it, relay copies included.

The functions here are pure and have no I/O; `run_beacons.py` drives them over the corpus.
"""

from __future__ import annotations

import math
import statistics
from collections import Counter
from collections.abc import Callable, Iterable
from dataclasses import dataclass, field, replace

from ..encoders import structure as S
from ..encoders.run_structure import GRID_M, SKIP_KINDS
from ..parse import DIR_MH, DIR_TX, KIND_HEY, KIND_POS, Frame
from ..toa import toa_for

# Frames of one (origin, msg id, type) key closer than this are one message (relay copies and
# several capture streams); farther apart they are a counter wrap or a reboot, a new message.
CLUSTER_S = 600.0
# Policies compare the elapsed time with `limit * (1 - TOL)`: beacons of a 30 minute node are
# not exactly 1800 s apart (60 s minimum spacing, clock jitter between capture streams).
TOL = 0.10

KEEP, DROP, SHORT = 0, 1, 2

INTERVAL_BINS_S = (120, 300, 600, 1200, 2400, 5400)
BEACON_KINDS = (KIND_POS, KIND_HEY)


@dataclass(slots=True)
class Acc:
    """Sums over logged events: count and time on air in seconds."""

    n: int = 0
    t4: float = 0.0  # MC4 as logged
    t5: float = 0.0  # MC5 V5
    t4s: float = 0.0  # MC4 short form (POS only, else equal to t4)
    t5s: float = 0.0  # MC5 short form (POS only, else equal to t5)

    def add(self, t4: float, t5: float, t4s: float, t5s: float) -> None:
        self.n += 1
        self.t4 += t4
        self.t5 += t5
        self.t4s += t4s
        self.t5s += t5s

    def merge(self, o: Acc) -> None:
        self.n += o.n
        self.t4 += o.t4
        self.t5 += o.t5
        self.t4s += o.t4s
        self.t5s += o.t5s


@dataclass(slots=True)
class Msg:
    """One original transmission of a beacon with every heard copy attached."""

    kind: str
    origin: str
    ts: float
    phash: int
    lat_u: int | None = None
    lon_u: int | None = None
    parts: S.PosParts | None = None  # POS: typed parts, None for raw text
    short_payload: str | None = None  # POS: head only (position and symbols)
    short_pb: int = 0
    head_only: bool = False  # POS: payload already is the head
    tail_free: bool = False  # POS: no typed tail fields
    mh: dict[int, Acc] = field(default_factory=dict)  # heard copies by relay count
    tx: dict[int, Acc] = field(default_factory=dict)  # copies the capture nodes sent
    dt: dict[int, Acc] = field(default_factory=dict)  # one copy per distinct path (transmission)
    paths: dict[int, int] = field(default_factory=dict)  # distinct path hash -> relay count
    streams: Counter = field(default_factory=Counter)  # capture stream -> heard copies


@dataclass(slots=True)
class Saved:
    """What a policy removes from one kind, per population."""

    mh: Acc = field(default_factory=Acc)
    tx: Acc = field(default_factory=Acc)
    dt: Acc = field(default_factory=Acc)
    msgs: int = 0
    dropped: int = 0
    short: int = 0


def pos_forms(payload: str) -> tuple[S.PosParts, str, bool, bool] | None:
    """(typed parts, head-only payload, already head only, no typed tail) or None for raw text.

    Reuses `structure.pos_parse` / `pos_render`; a POS that does not round trip through the typed
    layout has no short form. The head-only payload keeps position and symbols and drops the
    comment text and every tail field.
    """
    parts = S.pos_parse(payload)
    if parts is None or S.pos_render(parts) != payload:
        return None
    tail_free = not (parts.fields or parts.groups or parts.d_bits or parts.y) and parts.vcode < 0
    head = replace(parts, atxt="", name=None, fields={}, vcode=-1, groups=(), d_bits="", y=False)
    short = S.pos_render(head)
    return parts, short, short == payload, tail_free


@dataclass
class Collector:
    """Folds logged frames into beacon messages and keeps the traffic totals."""

    codec: S.Codec = field(default_factory=lambda: S.Codec(S.V5))
    msgs: dict[tuple, list[Msg]] = field(default_factory=dict)
    totals: dict[tuple[str, str], Acc] = field(default_factory=dict)  # (direction, kind)
    undated: dict[tuple[str, str], Acc] = field(default_factory=dict)  # beacons without usable time
    hey_min_relays: dict[tuple[int, str], int] = field(default_factory=dict)  # (stream, origin)
    hey_origin_min_relays: dict[str, int] = field(default_factory=dict)
    hey_edge_min_index: dict[int, int] = field(default_factory=dict)
    other_edges: set[int] = field(default_factory=set)
    other_origins: set[int] = field(default_factory=set)  # senders heard in any non-HEY frame
    dt_seen: set[int] = field(default_factory=set)  # transmission keys of the non-beacon kinds
    dt_totals: dict[str, Acc] = field(default_factory=dict)  # distinct transmissions per kind
    events: int = 0

    # ------------------------------------------------------------------ lengths

    def lengths(self, f: Frame, msg: Msg | None) -> tuple[int, int, int, int]:
        """(MC4 bytes, MC5 V5 bytes, MC4 short bytes, MC5 V5 short bytes) of one logged frame."""
        len4 = f.length
        len5 = self._mc5_len(f)
        if f.kind == KIND_POS and msg is not None and msg.short_payload is not None:
            sf = replace(
                f,
                payload=msg.short_payload,
                payload_bytes=msg.short_pb,
                length=f.length - (f.payload_bytes - msg.short_pb),
            )
            return len4, len5, sf.length, self._mc5_len(sf)
        return len4, len5, len4, len5

    def _mc5_len(self, f: Frame) -> int:
        try:
            data, _text = self.codec.encode(f, Counter())
        except S.Unrepresentable:
            return f.length + 1  # passthrough, same rule as run_structure.encode_all
        return f.length if data is None else len(data)

    # ------------------------------------------------------------------ intake

    def observe(self, stream: int, f: Frame, ts: float | None, dated: bool) -> None:
        """Fold one frame of the corpus pass. Kinds other than POS and HEY only feed the totals."""
        if f.kind in SKIP_KINDS:
            return
        heard = f.direction == DIR_MH
        self.events += heard
        if f.kind not in BEACON_KINDS:
            self._total(f.direction, f.kind).add(toa_for(f.length), 0.0, 0.0, 0.0)
            if heard:
                self._note_other(f)
                key = hash((f.kind, f.origin, f.msg_id, f.ftype, f.path, f.acked_id))
                if key not in self.dt_seen:
                    self.dt_seen.add(key)
                    self.dt_totals.setdefault(f.kind, Acc()).add(toa_for(f.length), 0.0, 0.0, 0.0)
            return
        usable = ts if ts is not None and (f.abs_ts is not None or dated) else None
        msg = self._attach(f, usable) if usable is not None else None
        len4, len5, len4s, len5s = self.lengths(f, msg)
        t = (toa_for(len4), toa_for(len5), toa_for(len4s), toa_for(len5s))
        self._total(f.direction, f.kind).add(*t)
        if msg is None:
            self.undated.setdefault((f.direction, f.kind), Acc()).add(*t)
            if heard:
                self.dt_totals.setdefault(f.kind, Acc()).add(*t)
            return
        side = msg.mh if heard else msg.tx
        side.setdefault(f.relays, Acc()).add(*t)
        if heard:
            msg.streams[stream] += 1
            ph = hash(f.path)
            if ph not in msg.paths:  # first time anywhere this transmission is heard
                msg.dt.setdefault(f.relays, Acc()).add(*t)
                self.dt_totals.setdefault(f.kind, Acc()).add(*t)
            msg.paths[ph] = f.relays
            if f.kind == KIND_HEY:
                self._note_hey(stream, f)
            else:
                self._note_other(f)

    def _total(self, direction: str, kind: str) -> Acc:
        return self.totals.setdefault((direction, kind), Acc())

    def _note_other(self, f: Frame) -> None:
        self.other_origins.add(hash(f.origin))
        for i in range(len(f.path) - 1):
            self.other_edges.add(hash((f.path[i], f.path[i + 1])))

    def _note_hey(self, stream: int, f: Frame) -> None:
        r = f.relays
        k = (stream, f.origin)
        self.hey_min_relays[k] = min(self.hey_min_relays.get(k, r), r)
        self.hey_origin_min_relays[f.origin] = min(self.hey_origin_min_relays.get(f.origin, r), r)
        for i in range(len(f.path) - 1):
            e = hash((f.path[i], f.path[i + 1]))
            self.hey_edge_min_index[e] = min(self.hey_edge_min_index.get(e, i), i)

    def _attach(self, f: Frame, ts: float) -> Msg:
        key = (f.origin, f.msg_id, f.ftype)
        bucket = self.msgs.setdefault(key, [])
        for m in bucket:
            if abs(m.ts - ts) <= CLUSTER_S:
                m.ts = min(m.ts, ts)
                return m
        m = Msg(f.kind, f.origin, ts, hash(f.payload))
        if f.kind == KIND_POS:
            forms = pos_forms(f.payload)
            if forms is not None:
                m.parts, m.short_payload, m.head_only, m.tail_free = forms
                m.lat_u, m.lon_u = m.parts.lat_u, m.parts.lon_u
                m.short_pb = len(S.pb(m.short_payload))
        bucket.append(m)
        return m

    # ------------------------------------------------------------------ views

    def by_origin(self, kind: str) -> dict[str, list[Msg]]:
        """Messages of one kind per sender, sorted by time."""
        out: dict[str, list[Msg]] = {}
        for bucket in self.msgs.values():
            for m in bucket:
                if m.kind == kind:
                    out.setdefault(m.origin, []).append(m)
        for lst in out.values():
            lst.sort(key=lambda m: m.ts)
        return out


# ---------------------------------------------------------------------- policies
# A policy maps the time-ordered messages of ONE sender to one action per message.


def thin_interval(
    msgs: list[Msg], gap_s: float, tol: float = TOL, keep_fast_below_s: float | None = None
) -> list[int]:
    """Longer beacon interval: send at most one message per `gap_s` (greedy on the observed ones).

    `keep_fast_below_s`: a message whose previous observed message is closer than this is kept
    (the fast phase of a trickle after a topology change is not stretched, only the long gaps).
    """
    out: list[int] = []
    last_kept: float | None = None
    prev: float | None = None
    for m in msgs:
        keep = last_kept is None or m.ts - last_kept >= gap_s * (1 - tol)
        if (
            not keep
            and keep_fast_below_s is not None
            and prev is not None
            and m.ts - prev < keep_fast_below_s
        ):
            keep = True
        out.append(KEEP if keep else DROP)
        if keep:
            last_kept = m.ts
        prev = m.ts
    return out


def same_payload(a: Msg, b: Msg) -> bool:
    return a.phash == b.phash


def same_position(radius_m: float) -> Callable[[Msg, Msg], bool]:
    """Both positions known and at most `radius_m` apart (0: the identical 0.01 arc minute cell)."""

    def pred(a: Msg, b: Msg) -> bool:
        d = pos_distance_m(a, b)
        return d is not None and d <= radius_m

    return pred


def pos_distance_m(a: Msg, b: Msg) -> float | None:
    if a.lat_u is None or b.lat_u is None or a.lon_u is None or b.lon_u is None:
        return None
    cosl = math.cos(math.radians(a.lat_u / S.GRID_UNITS_PER_DEG))
    return math.hypot((a.lat_u - b.lat_u) * GRID_M, (a.lon_u - b.lon_u) * GRID_M * cosl)


def suppress_repeats(
    msgs: list[Msg], heartbeat_s: float, same: Callable[[Msg, Msg], bool], tol: float = TOL
) -> list[int]:
    """Do not send a message that is `same` as the last SENT one, unless `heartbeat_s` has elapsed."""
    out: list[int] = []
    last: Msg | None = None
    for m in msgs:
        if last is not None and same(m, last) and m.ts - last.ts < heartbeat_s * (1 - tol):
            out.append(DROP)
            continue
        out.append(KEEP)
        last = m
    return out


def still_here(
    msgs: list[Msg], refresh_s: float, same: Callable[[Msg, Msg], bool], tol: float = TOL
) -> list[int]:
    """Send the short form instead of a message that is `same` as the last FULL one.

    A full message goes out when something changed or `refresh_s` has elapsed since the last one.
    A message without a short form (raw POS text) is sent in full.
    """
    out: list[int] = []
    last: Msg | None = None
    for m in msgs:
        if (
            last is not None
            and m.short_payload is not None
            and same(m, last)
            and m.ts - last.ts < refresh_s * (1 - tol)
        ):
            out.append(SHORT)
            continue
        out.append(KEEP)
        last = m
    return out


def apply_policy(
    by_origin: dict[str, list[Msg]],
    policy: Callable[[list[Msg]], list[int]] | None,
    relay_limit: int | None = None,
) -> Saved:
    """Sum what `policy` (and an optional relay limit for the kept messages) removes.

    `relay_limit` N: a copy that went through more than N relays never exists (a hop budget of
    N, or a relay rule that does not forward beyond it).
    """
    saved = Saved()
    for msgs in by_origin.values():
        actions = policy(msgs) if policy is not None else [KEEP] * len(msgs)
        for m, a in zip(msgs, actions, strict=True):
            saved.msgs += 1
            for side, dst in ((m.mh, saved.mh), (m.tx, saved.tx), (m.dt, saved.dt)):
                for relays, acc in side.items():
                    if a == DROP:
                        dst.merge(acc)
                    elif a == SHORT:
                        dst.t4 += acc.t4 - acc.t4s
                        dst.t5 += acc.t5 - acc.t5s
                    elif relay_limit is not None and relays > relay_limit:
                        dst.merge(acc)
            saved.dropped += a == DROP
            saved.short += a == SHORT
    return saved


# ---------------------------------------------------------------------- measurements


def interval_stats(by_origin: dict[str, list[Msg]], min_msgs: int = 3) -> dict:
    """Per sender median gap between consecutive messages, as distributions.

    Weighted three ways: senders, messages and heard MC4 airtime (all copies). Senders with fewer
    than `min_msgs` messages have no median and are counted apart.
    """
    labels = _bin_labels()
    senders = Counter()
    msgs_by_bin = Counter()
    t4_by_bin = Counter()
    medians: list[float] = []
    short_senders = 0
    gaps_total = gaps_over = 0
    for lst in by_origin.values():
        if len(lst) < min_msgs:
            short_senders += 1
            continue
        gaps = [b.ts - a.ts for a, b in zip(lst, lst[1:], strict=False)]
        med = statistics.median(gaps)
        medians.append(med)
        b = _bin(med)
        senders[labels[b]] += 1
        msgs_by_bin[labels[b]] += len(lst)
        t4_by_bin[labels[b]] += sum(a.t4 for m in lst for a in m.mh.values())
        gaps_total += len(gaps)
        gaps_over += sum(g > 1.6 * med for g in gaps)
    n = sum(senders.values())
    nm = sum(msgs_by_bin.values())
    nt = sum(t4_by_bin.values())
    return {
        "senders_with_median": n,
        "senders_too_few_messages": short_senders,
        "median_of_sender_medians_s": round(statistics.median(medians), 1) if medians else None,
        "sender_share_by_median_gap": {k: _share(senders[k], n) for k in labels},
        "message_share_by_median_gap": {k: _share(msgs_by_bin[k], nm) for k in labels},
        "heard_mc4_airtime_share_by_median_gap": {k: _share(t4_by_bin[k], nt) for k in labels},
        "gaps_over_1p6_median_share": _share(gaps_over, gaps_total),
    }


def _bin_labels() -> list[str]:
    edges = INTERVAL_BINS_S
    out = [f"<{edges[0]}s"]
    out += [f"{a}-{b}s" for a, b in zip(edges, edges[1:], strict=False)]
    out.append(f">={edges[-1]}s")
    return out


def _bin(v: float) -> int:
    for i, e in enumerate(INTERVAL_BINS_S):
        if v < e:
            return i
    return len(INTERVAL_BINS_S)


def pos_repeat_stats(by_origin: dict[str, list[Msg]]) -> dict:
    """How often a beacon repeats the sender's previous one (time-ordered union of all streams)."""
    n = prev = same_p = same_pos = within25 = 0
    tail_free = head_only = parsed = 0
    runs: Counter[int] = Counter()
    fixed_msgs = fixed_t4 = all_t4 = 0.0
    fixed_senders = senders_pos = 0
    for lst in by_origin.values():
        t4 = sum(a.t4 for m in lst for a in m.mh.values())
        all_t4 += t4
        run = 1
        pts = [m for m in lst if m.lat_u is not None]
        if len(pts) >= 3:
            senders_pos += 1
            if all((pos_distance_m(pts[0], m) or 0.0) <= 100 for m in pts):
                fixed_senders += 1
                fixed_msgs += len(lst)
                fixed_t4 += t4
        for i, m in enumerate(lst):
            n += 1
            parsed += m.lat_u is not None
            tail_free += m.tail_free
            head_only += m.head_only
            if i == 0:
                continue
            p = lst[i - 1]
            prev += 1
            same_p += m.phash == p.phash
            d = pos_distance_m(m, p)
            same_pos += d == 0
            within25 += d is not None and d <= 25
            if m.phash == p.phash:
                run += 1
            else:
                runs[run] += 1
                run = 1
        runs[run] += 1
    return {
        "messages": n,
        "senders": len(by_origin),
        "with_previous_of_same_sender": prev,
        "identical_payload_share": _share(same_p, prev),
        "identical_position_share": _share(same_pos, prev),
        "within_25m_share": _share(within25, prev),
        "parsed_position_share": _share(parsed, n),
        "tail_free_share_of_messages": _share(tail_free, n),
        "head_only_share_of_messages": _share(head_only, n),
        "fixed_senders_within_100m_share_of_senders_with_3_positions": _share(
            fixed_senders, senders_pos
        ),
        "fixed_senders_message_share": _share(fixed_msgs, n),
        "fixed_senders_heard_mc4_airtime_share": _share(fixed_t4, all_t4),
        "identical_payload_run_length_mean": round(
            sum(k * v for k, v in runs.items()) / max(sum(runs.values()), 1), 2
        ),
        "identical_payload_run_length_p90": _hist_q(runs, 0.9),
    }


def pos_diff_keys(a: S.PosParts, b: S.PosParts) -> frozenset[str]:
    """Tail fields (letters) and 'text' / 'symbol' that differ between two beacons; not the position."""
    keys = {k for k in set(a.fields) | set(b.fields) if a.fields.get(k) != b.fields.get(k)}
    if (a.tbl, a.sym) != (b.tbl, b.sym):
        keys.add("symbol")
    if (a.atxt, a.name) != (b.atxt, b.name):
        keys.add("text")
    if a.groups != b.groups:
        keys.add("R")
    if a.d_bits != b.d_bits:
        keys.add("D")
    if a.y != b.y:
        keys.add("Y")
    if a.vcode != b.vcode:
        keys.add("V")
    return frozenset(keys)


def same_ignoring(ignore: frozenset[str], radius_m: float = 0.0) -> Callable[[Msg, Msg], bool]:
    """Position within `radius_m` and every difference limited to the `ignore` tail fields."""
    near = same_position(radius_m)

    def pred(a: Msg, b: Msg) -> bool:
        if a.parts is None or b.parts is None or not near(a, b):
            return False
        return pos_diff_keys(a.parts, b.parts) <= ignore

    return pred


def pos_change_stats(by_origin: dict[str, list[Msg]], top: int = 8) -> dict:
    """What differs between consecutive beacons of one sender at the identical position."""
    pairs = same_pos_diff = 0
    involved: Counter[str] = Counter()
    combos: Counter[str] = Counter()
    for lst in by_origin.values():
        for p, m in zip(lst, lst[1:], strict=False):
            if p.parts is None or m.parts is None:
                continue
            pairs += 1
            if pos_distance_m(m, p) != 0 or m.phash == p.phash:
                continue
            same_pos_diff += 1
            keys = pos_diff_keys(p.parts, m.parts)
            involved.update(keys)
            combos["+".join(sorted(keys)) or "none"] += 1
    return {
        "pairs_with_typed_parts": pairs,
        "same_position_payload_differs": same_pos_diff,
        "same_position_payload_differs_share_of_pairs": _share(same_pos_diff, pairs),
        "field_differs_share_of_those": {
            k: _share(v, same_pos_diff) for k, v in involved.most_common(top)
        },
        "combination_share_of_those": {
            k: _share(v, same_pos_diff) for k, v in combos.most_common(top)
        },
    }


def _hist_q(h: Counter[int], q: float) -> int:
    total = sum(h.values())
    acc = 0
    for k in sorted(h):
        acc += h[k]
        if acc >= q * total:
            return k
    return 0


def fanout_stats(msgs: Iterable[Msg]) -> dict:
    """Originals against relay copies, and how many copies of one message are heard.

    Original = a frame heard with no relay in its path (the sender's own transmission). Relay
    copy = a frame with at least one relay. The number of distinct paths of a message is a lower
    bound for the transmissions it caused (each distinct path ends in a different transmitter).
    """
    n_msgs = 0
    by_relays: dict[int, Acc] = {}
    events: list[int] = []
    paths: list[int] = []
    per_stream: list[float] = []
    depth_paths: Counter[int] = Counter()
    for m in msgs:
        if not m.mh:
            continue
        n_msgs += 1
        for r, a in m.mh.items():
            by_relays.setdefault(r, Acc()).merge(a)
        events.append(sum(a.n for a in m.mh.values()))
        paths.append(len(m.paths))
        per_stream.append(sum(m.streams.values()) / max(len(m.streams), 1))
        depth_paths.update(m.paths.values())
    tot_n = sum(a.n for a in by_relays.values())
    tot_t4 = sum(a.t4 for a in by_relays.values())
    rel = [a for r, a in by_relays.items() if r > 0]
    return {
        "messages": n_msgs,
        "heard_events": tot_n,
        "events_per_message_mean": round(sum(events) / max(n_msgs, 1), 2),
        "events_per_message_median": statistics.median(events) if events else 0,
        "events_per_message_p90": _q(events, 0.9),
        "distinct_paths_per_message_mean": round(sum(paths) / max(n_msgs, 1), 2),
        "distinct_paths_per_message_median": statistics.median(paths) if paths else 0,
        "distinct_paths_per_message_p90": _q(paths, 0.9),
        "distinct_paths_per_message_by_relay_count": {
            str(r): round(v / max(n_msgs, 1), 3) for r, v in sorted(depth_paths.items())
        },
        "relay_path_share": _share(
            sum(v for r, v in depth_paths.items() if r > 0), sum(depth_paths.values())
        ),
        "event_share_beyond_4_relays": _share(
            sum(a.n for r, a in by_relays.items() if r > 4), tot_n
        ),
        "airtime_share_beyond_4_relays": _share(
            sum(a.t4 for r, a in by_relays.items() if r > 4), tot_t4
        ),
        "copies_per_message_per_hearing_stream_mean": round(
            sum(per_stream) / max(len(per_stream), 1), 2
        ),
        "original_event_share": _share(by_relays.get(0, Acc()).n, tot_n),
        "relay_copy_event_share": _share(sum(a.n for a in rel), tot_n),
        "original_airtime_share": _share(by_relays.get(0, Acc()).t4, tot_t4),
        "relay_copy_airtime_share": _share(sum(a.t4 for a in rel), tot_t4),
        "event_share_by_relay_count": {
            str(r): _share(by_relays[r].n, tot_n) for r in sorted(by_relays)
        },
        "airtime_share_by_relay_count": {
            str(r): _share(by_relays[r].t4, tot_t4) for r in sorted(by_relays)
        },
    }


def _q(vals: list[int], q: float) -> int:
    if not vals:
        return 0
    s = sorted(vals)
    return s[min(len(s) - 1, int(q * len(s)))]


def relay_limit_loss(c: Collector, limits: Iterable[int]) -> dict:
    """What the receivers stop seeing when HEY copies beyond N relays do not exist.

    - stream pairs: (capture stream, sender) pairs whose every HEY came through more than N
      relays; those senders vanish from that stream's neighbour view.
    - senders: the same over the whole corpus.
    - edges: relay-to-relay or sender-to-relay links seen only at path depth N or deeper in HEY
      and in no other traffic (POS and text paths keep their own links).
    """
    out = {}
    pairs = list(c.hey_min_relays.values())
    origins = list(c.hey_origin_min_relays.values())
    edges = c.hey_edge_min_index
    for n in limits:
        lost_pairs = sum(1 for r in pairs if r > n)
        lost_orig = sum(1 for r in origins if r > n)
        lost_orig_hidden = sum(
            1
            for o, r in c.hey_origin_min_relays.items()
            if r > n and hash(o) not in c.other_origins
        )
        lost_edges = [e for e, i in edges.items() if i >= n]
        lost_only_hey = sum(1 for e in lost_edges if e not in c.other_edges)
        out[str(n)] = {
            "stream_sender_pairs_lost_share": _share(lost_pairs, len(pairs)),
            "senders_lost_share": _share(lost_orig, len(origins)),
            "senders_lost_and_never_heard_in_other_traffic_share": _share(
                lost_orig_hidden, len(origins)
            ),
            "hey_links_seen_only_deeper_share": _share(len(lost_edges), len(edges)),
            "hey_links_lost_not_seen_in_other_traffic_share": _share(lost_only_hey, len(edges)),
        }
    out["totals"] = {
        "stream_sender_pairs": len(pairs),
        "senders": len(origins),
        "distinct_hey_links": len(edges),
    }
    return out


# ---------------------------------------------------------------------- shares


@dataclass(slots=True)
class Base:
    """Totals the shares refer to (heard events of all kinds) and the MC5 scaling."""

    t4_mh: float  # MC4 airtime of every heard event
    t4_tx: float  # MC4 airtime of every sent event
    r5: float  # MC5 (V6) airtime over MC4 airtime, 0.5274 for the full corpus (05)
    k5: dict[str, float]  # per kind V6/V5 airtime ratio (POS 0.956, HEY 1.0)
    events_mh: int
    t4_dt: float = 0.0  # MC4 airtime of every distinct transmission heard (path-distinct, once)
    events_dt: int = 0

    @property
    def t5_mh(self) -> float:
        return self.r5 * self.t4_mh


def policy_result(saved: dict[str, Saved], base: Base) -> dict:
    """Shares and ratios of one policy applied to the kinds in `saved`."""
    out: dict = {}
    for tag, pick, t4_tot in (
        ("heard", lambda s: s.mh, base.t4_mh),
        ("sent", lambda s: s.tx, base.t4_tx),
    ):
        s4 = sum(pick(s).t4 for s in saved.values()) / t4_tot if t4_tot else 0.0
        a5 = (
            sum(pick(s).t5 * base.k5.get(k, 1.0) for k, s in saved.items()) / t4_tot
            if t4_tot
            else 0.0
        )
        out[tag] = _levers(s4, a5, base.r5)
        if tag == "heard":
            out[tag]["frames_saved_share"] = _share(
                sum(s.mh.n for s in saved.values()), base.events_mh
            )
    out["distinct_transmissions"] = {
        "frames_saved_share": _share(sum(s.dt.n for s in saved.values()), base.events_dt),
        "mc4_airtime_saved_share": _share(sum(s.dt.t4 for s in saved.values()), base.t4_dt),
    }
    msgs = sum(s.msgs for s in saved.values())
    out["original_transmissions_dropped_share"] = _share(
        sum(s.dropped for s in saved.values()), msgs
    )
    out["original_transmissions_short_share"] = _share(sum(s.short for s in saved.values()), msgs)
    return out


def _levers(s4: float, a5: float, r5: float) -> dict:
    """`s4`: MC4 airtime saved as share of MC4 total. `a5`: MC5 airtime saved in MC4-total units."""
    s5 = a5 / r5 if r5 else 0.0
    ratio_both = (r5 - a5) / (1 - s4) if s4 < 1 else 0.0
    return {
        "mc4_airtime_saved_share": round(s4, 4),
        "mc5_airtime_saved_share": round(s5, 4),
        "mc5_over_mc4_mc5_only": round(r5 - a5, 4),
        "transition_mc5_only": round(1 + r5 - a5, 4),
        "mc5_over_mc4_both": round(ratio_both, 4),
        "transition_both_vs_todays_mc4": round(1 - s4 + r5 - a5, 4),
        "transition_both_vs_new_mc4": round(1 + ratio_both, 4),
    }


def _share(a: float, b: float) -> float:
    return round(a / b, 4) if b else 0.0


def totals_summary(c: Collector) -> dict:
    """Event counts and MC4 airtime per direction and kind (aggregate numbers only)."""
    out: dict = {}
    for (d, k), a in sorted(c.totals.items()):
        out.setdefault(d, {})[k] = {"events": a.n, "mc4_airtime_s": round(a.t4, 1)}
    und: dict = {}
    for (d, k), a in sorted(c.undated.items()):
        und.setdefault(d, {})[k] = a.n
    out["beacon_events_without_usable_time"] = und
    return out


def base_from(c: Collector, r5: float, k5: dict[str, float]) -> Base:
    mh = sum(a.t4 for (d, _k), a in c.totals.items() if d == DIR_MH)
    tx = sum(a.t4 for (d, _k), a in c.totals.items() if d == DIR_TX)
    n = sum(a.n for (d, _k), a in c.totals.items() if d == DIR_MH)
    dt = c.dt_totals.values()
    return Base(mh, tx, r5, k5, n, sum(a.t4 for a in dt), sum(a.n for a in dt))
