"""Corpus driver for the gateway frame-count levers (LORA-BYTES-01 wave 4a, document 06a).

Run from `tools/`:

    python3 -m lora_corpus.framecount.run_gateway [paths ...] [--out FILE] [--quiet]

or from the repository root: `python3 -I tools/lora_corpus/framecount/run_gateway.py`.

One pass over the corpus collects the heard binary ACKs, the time-sync beacons and the gateway
HEYs as plain tuples, then `gateway.py` models the two levers. The baseline airtime of the whole
mix comes from `out/structure_summary.json` (document 05), so the ratios are the same ones as in
05. The output holds aggregate counters only: no call sign, no message text.
"""

from __future__ import annotations

import argparse
import dataclasses
import json
import re
import sys
from calendar import timegm
from collections import Counter, defaultdict
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
    from lora_corpus.cli import default_roots
    from lora_corpus.corpus import discover, iter_corpus
    from lora_corpus.encoders import structure as S
    from lora_corpus.framecount import gateway as G
    from lora_corpus.parse import (
        DIR_MH,
        DIR_TX,
        KIND_ACK,
        KIND_BAD,
        KIND_CTRL,
        KIND_HEY,
        KIND_MALFORMED,
        KIND_OTHER,
        KIND_RXERR,
        Frame,
    )
    from lora_corpus.stats import ctrl_sub
    from lora_corpus.toa import toa_for
else:
    from .. import cli as _cli
    from ..corpus import discover, iter_corpus
    from ..encoders import structure as S
    from ..parse import (
        DIR_MH,
        DIR_TX,
        KIND_ACK,
        KIND_BAD,
        KIND_CTRL,
        KIND_HEY,
        KIND_MALFORMED,
        KIND_OTHER,
        KIND_RXERR,
        Frame,
    )
    from ..stats import ctrl_sub
    from ..toa import toa_for
    from . import gateway as G

    default_roots = _cli.default_roots

OUT_DIR = Path(__file__).resolve().parent.parent / "out"
DEFAULT_OUT = OUT_DIR / "framecount_gateway.json"
STRUCTURE_JSON = OUT_DIR / "structure_summary.json"

SKIP_KINDS = (KIND_RXERR, KIND_MALFORMED, KIND_BAD, KIND_OTHER)  # as in run_structure
CET_SUB = "time_sync_CET"
CET_RE = re.compile(r"\{CET\}(\d{4})-(\d{2})-(\d{2}) (\d{2}):(\d{2}):(\d{2})$")
WINDOWS = (5, 10, 30, 60)
MAX_IDS_SWEEP = (2, 4, 8, 15, 30)
MAIN_WINDOW = 60
BEACON_INTERVALS_MIN = (10, 20, 30, 60)  # per source; today about 10
INTERVAL_NOW_S = 600.0
EPOCH_BYTES = 4  # 32 bit seconds
HEY_TIME_TEXT_BYTES = 12  # MC4 text field such as "T1764500000;"
PIGGY_WAITS_S = (10.0, 30.0, 40.0)
BIG_ACK_STREAM = 5000  # streams with at least this many ack events get a per-stream line


def cet_epoch(payload: str) -> float | None:
    m = CET_RE.match(payload)
    if m is None:
        return None
    y, mo, d, h, mi, s = (int(x) for x in m.groups())
    try:
        return float(timegm((y, mo, d, h, mi, s)))
    except (ValueError, OverflowError):
        return None


def v5_length(codec: S.Codec, f: Frame) -> int:
    """V5 length of a frame; a frame the layout cannot hold goes unchanged plus the type byte."""
    try:
        data, _text = codec.encode(f, Counter())
    except S.Mc5Error:
        return f.length + 1
    return f.length if data is None else len(data)


def typed_time_length(codec: S.Codec, f: Frame) -> int:
    """V5 header and destination of a beacon with an empty payload, plus a 32 bit epoch."""
    empty = dataclasses.replace(f, payload="", payload_bytes=0)
    return v5_length(codec, empty) + EPOCH_BYTES


class Collector:
    """Everything one pass over the corpus keeps."""

    def __init__(self) -> None:
        self.codec = S.Codec(S.V5, node_calls={})
        self.origin_ids: dict[str, int] = {}
        self.acks: list[G.AckEvent] = []
        self.beacons: list[G.Beacon] = []
        self.carriers: list[G.Carrier] = []
        self.kind_n: Counter[str] = Counter()
        self.kind_s: dict[str, float] = defaultdict(float)
        self.stream_s: dict[int, float] = defaultdict(float)
        self.stream_ack_s: dict[int, float] = defaultdict(float)
        self.stream_ack_n: Counter[int] = Counter()
        self.stream_cet_s: dict[int, float] = defaultdict(float)
        self.stream_t: dict[int, list[float]] = {}
        self.ack_no_ts = 0
        self.beacon_fw0 = 0

    def origin(self, call: str) -> int:
        return self.origin_ids.setdefault(call, len(self.origin_ids))

    def add(self, stream: int, f: Frame, ts: float | None) -> None:
        if f.kind in SKIP_KINDS:
            return
        if f.kind == KIND_CTRL and ctrl_sub(f.payload) == CET_SUB:
            self.beacon_fw0 += int(f.fw == 0)
            self.beacons.append(
                G.Beacon(
                    stream,
                    ts,
                    f.direction == DIR_TX,
                    self.origin(f.origin),
                    f.msg_id,
                    f.relays,
                    f.length,
                    v5_length(self.codec, f),
                    typed_time_length(self.codec, f),
                    cet_epoch(f.payload),
                )
            )
        if f.direction != DIR_MH:
            return
        toa = toa_for(f.length)
        self.kind_n[f.kind] += 1
        self.kind_s[f.kind] += toa
        self.stream_s[stream] += toa
        if ts is not None:
            span = self.stream_t.setdefault(stream, [ts, ts])
            span[0], span[1] = min(span[0], ts), max(span[1], ts)
        if f.kind == KIND_ACK:
            self.stream_ack_s[stream] += toa
            self.stream_ack_n[stream] += 1
            if ts is None:
                self.ack_no_ts += 1
            else:
                self.acks.append(G.AckEvent(stream, ts, f.msg_id, f.acked_id, f.hop))
        elif f.kind == KIND_CTRL and ctrl_sub(f.payload) == CET_SUB:
            self.stream_cet_s[stream] += toa
        elif f.kind == KIND_HEY and f.dest == "HG":
            self.carriers.append(
                G.Carrier(
                    stream, ts, self.origin(f.origin), f.msg_id, f.length, v5_length(self.codec, f)
                )
            )


def collect(paths: list[Path], quiet: bool, limit: int = 0) -> tuple[Collector, int, int]:
    sources = discover(paths)
    progress = None if quiet else (lambda msg: print(msg, file=sys.stderr, flush=True))
    col = Collector()
    frames = 0
    for stream, _src, _res, f, ts, _dated in iter_corpus(sources, progress):
        frames += 1
        if limit and frames > limit:
            break
        col.add(stream, f, ts)
    return col, len(sources), frames


# ------------------------------------------------------------------ ack section


def ack_section(col: Collector, base: G.Baseline) -> dict:
    inst = G.ack_instances(col.acks)
    ack_events = len(col.acks)
    t4, t5 = base.t4_s, base.t5_s
    out: dict = {
        "measured": {
            "heard_ack_events": ack_events,
            "ack_events_without_timestamp": col.ack_no_ts,
            "ack_frames_distinct_per_stream": len(inst),
            "events_per_ack_frame": round(ack_events / max(len(inst), 1), 2),
            "heard_airtime_s_mc4": round(col.kind_s[KIND_ACK], 1),
            "share_of_heard_airtime_mc4": G.share(col.kind_s[KIND_ACK], sum(col.kind_s.values())),
            "streams_with_acks": len(col.stream_ack_n),
            "streams_with_5000_or_more_ack_events": sum(
                1 for n in col.stream_ack_n.values() if n >= BIG_ACK_STREAM
            ),
            "share_of_ack_events_in_streams_with_5000_or_more": G.share(
                sum(n for n in col.stream_ack_n.values() if n >= BIG_ACK_STREAM), ack_events
            ),
            "concentration": G.concentration(inst),
            "event_structure": G.copy_structure(inst),
            "ack_airtime_share_in_big_ack_streams": _stream_shares(col),
            "mc4_ack_toa_s": round(G.MC4_ACK_S, 4),
            "mc5_ack_toa_s": round(G.MC5_ACK_S, 4),
        },
        "frame_sizes_bytes": {
            "mc4_single": G.MC4_ACK_BYTES,
            "mc5_single": G.MC5_ACK_BYTES,
            "mc4_aggregated_by_ids": {str(k): G.agg_bytes_mc4(k) for k in (2, 4, 8, 15, 30)},
            "mc5_per_originator_by_ids": {
                str(k): G.agg_bytes_mc5(k, G.SCOPE_ORIG) for k in (2, 4, 8, 15)
            },
            "mc5_all_originators_by_ids": {
                str(k): G.agg_bytes_mc5(k, G.SCOPE_ALL) for k in (2, 4, 8, 15, 30)
            },
            "toa_ms_by_bytes": {
                str(n): round(toa_for(n) * 1000, 1) for n in (5, 12, 15, 24, 31, 47, 67, 127)
            },
        },
        "suppression_only": G.suppression_only(inst),
    }
    sup = out["suppression_only"]
    sup_s = sup["events_before"] - sup["events_after"]
    sup["ratio_effects"] = G.ratio_effects(base, sup_s * G.MC4_ACK_S, sup_s * G.MC5_ACK_S)
    copies = out["measured"]["event_structure"]
    rep = copies["repeat_copy_events_beyond_the_first_at_highest_hop"]
    copies["ratio_effects_if_repeat_copy_dropped"] = G.ratio_effects(
        base, rep * G.MC4_ACK_S, rep * G.MC5_ACK_S
    )
    agg: dict = {}
    for policy in (G.POLICY_HOLD, G.POLICY_FIRST_NOW):
        for scope, max_ids in ((G.SCOPE_ORIG, G.MAX_IDS_ORIG), (G.SCOPE_ALL, G.MAX_IDS_ALL)):
            for model in (G.MODEL_SEPARATE, G.MODEL_SINGLE):
                sweep = G.run_window_sweep(inst, WINDOWS, scope, model, max_ids, t4, t5, policy)
                for block in sweep.values():
                    block["ratio_effects"] = G.ratio_effects(
                        base, block["mc4_saved_s"], block["mc5_saved_s"]
                    )
                agg[f"{policy}__{scope}__{model}__max{max_ids}"] = sweep
    out["aggregation"] = agg
    sweep_ids: dict = {}
    for scope in (G.SCOPE_ORIG, G.SCOPE_ALL):
        units = G.ack_units(inst, G.MODEL_SEPARATE)
        for k in MAX_IDS_SWEEP:
            tl = G.sum_tallies(
                G.evaluate_batches(G.batch_units(units, MAIN_WINDOW, scope, k), scope)
            )
            sweep_ids[f"{scope}__window_{MAIN_WINDOW}s__max{k}"] = G.tally_summary(tl, t4, t5)
    out["max_ids_sweep_separate_ackers"] = sweep_ids
    # per-originator windows, stream by stream (the capture sites that hear acks)
    units = G.ack_units(inst, G.MODEL_SEPARATE)
    big = sorted(s for s, n in col.stream_ack_n.items() if n >= BIG_ACK_STREAM)
    per_stream: dict = {}
    for w in (10, 30, MAIN_WINDOW):
        per = G.evaluate_batches(
            G.batch_units(units, w, G.SCOPE_ORIG, G.MAX_IDS_ORIG), G.SCOPE_ORIG
        )
        per_stream[f"window_{w}s"] = {
            f"stream_{i}": {
                "ack_events": col.stream_ack_n[s],
                "ack_share_of_stream_airtime_mc4": G.share(col.stream_ack_s[s], col.stream_s[s]),
                "mc4_saved_of_stream_airtime": G.share(
                    per[s].mc4_before_s - per[s].mc4_after_s, col.stream_s[s]
                ),
                "ack_airtime_saved_share_mc4": G.share(
                    per[s].mc4_before_s - per[s].mc4_after_s, per[s].mc4_before_s
                ),
                "ack_airtime_saved_share_mc5": G.share(
                    per[s].mc5_before_s - per[s].mc5_after_s, per[s].mc5_before_s
                ),
            }
            for i, s in enumerate(big)
            if s in per
        }
    out["per_stream_orig_separate_hold"] = per_stream
    # piggybacking on the next gateway HEY
    waits = G.piggyback_wait(G.ack_units(inst, G.MODEL_SINGLE), col.carriers)
    out["piggyback_on_gateway_hey"] = {
        "proxy": "next distinct gateway HEY (dest HG) heard in the same stream stands in for the "
        "acking gateway's next own frame",
        "bound": "upper bound on the saving: the carrier is chosen per stream and only that "
        "stream's heard events of the chosen HEY are charged for the longer frame, while the same "
        "transmission is heard, and lengthened, in every other stream that hears it",
        "wait_to_next_carrier_s": {
            "p50": round(G.percentile(waits, 50), 1),
            "p90": round(G.percentile(waits, 90), 1),
            **{
                f"share_within_{int(x)}s": G.share(sum(1 for w in waits if w <= x), len(waits))
                for x in PIGGY_WAITS_S
            },
        },
        **{
            f"max_wait_{int(x)}s": G.piggyback(G.ack_units(inst, G.MODEL_SINGLE), col.carriers, x)
            for x in PIGGY_WAITS_S
        },
    }
    for blk in out["piggyback_on_gateway_hey"].values():
        if isinstance(blk, dict) and "mc4_net_saved_s" in blk:
            blk["ratio_effects"] = G.ratio_effects(
                base, blk["mc4_net_saved_s"], blk["mc5_net_saved_s"]
            )
    out["transition_ack_in_one_format_only"] = {
        "note": "during the transition the gateway acks the MC4 copy of a text only; the MC5 ack "
        "frames of the pair are not sent",
        "mc5_ack_airtime_s": round(base.kind_t5_s.get("ACK", 0.0), 1),
        "ratio_effects": G.ratio_effects(base, 0.0, base.kind_t5_s.get("ACK", 0.0)),
    }
    return out


def _stream_shares(col: Collector) -> dict:
    sh = [
        G.share(col.stream_ack_s[s], col.stream_s[s])
        for s, n in col.stream_ack_n.items()
        if n >= BIG_ACK_STREAM and col.stream_s[s]
    ]
    return {
        "min": round(min(sh), 4) if sh else 0.0,
        "median": round(G.percentile(sh, 50), 4) if sh else 0.0,
        "max": round(max(sh), 4) if sh else 0.0,
    }


# ------------------------------------------------------------------ time-sync section


def _beacons_per_hour(heard: list[G.Beacon]) -> float:
    """Distinct beacons heard per stream and active hour (hours in which the stream heard one)."""
    distinct: set[tuple[int, int, int]] = set()
    hours: set[tuple[int, int]] = set()
    for b in heard:
        if b.ts is None:
            continue
        distinct.add((b.stream, b.origin, b.msg_id))
        hours.add((b.stream, int(b.ts // 3600)))
    return round(len(distinct) / max(len(hours), 1), 2)


def time_section(col: Collector, base: G.Baseline) -> dict:
    heard = [b for b in col.beacons if not b.sent]
    air = G.beacon_airtime(col.beacons)
    t4, t5 = base.t4_s, base.t5_s
    summary = G.beacon_summary(col.beacons)
    ctrl_t4 = base.kind_t4_s.get("CTRL", 0.0)
    out: dict = {
        "measured": {
            **summary,
            "originator_firmware_field_zero_share": G.share(col.beacon_fw0, len(col.beacons)),
            "distinct_heard_beacons_per_stream_hour": _beacons_per_hour(heard),
            "heard_airtime_s_mc4": round(air["mc4_s"], 1),
            "share_of_heard_airtime_mc4": G.share(air["mc4_s"], t4),
            "share_of_control_text_airtime_mc4": G.share(air["mc4_s"], ctrl_t4),
            "mean_bytes_mc4": round(sum(b.bytes_mc4 for b in heard) / max(len(heard), 1), 1),
            "mean_bytes_mc5_text": round(
                sum(b.bytes_mc5_text for b in heard) / max(len(heard), 1), 1
            ),
            "mean_bytes_mc5_typed": round(
                sum(b.bytes_mc5_typed for b in heard) / max(len(heard), 1), 1
            ),
            "heard_airtime_s_mc5_text": round(air["mc5_text_s"], 1),
            "share_of_heard_airtime_mc5_text": G.share(air["mc5_text_s"], t5),
            "heard_airtime_s_mc5_typed": round(air["mc5_typed_s"], 1),
            "mc5_over_mc4_text_form": G.share(air["mc5_text_s"], air["mc4_s"]),
            "mc5_over_mc4_typed_form": G.share(air["mc5_typed_s"], air["mc4_s"]),
        },
    }
    levers: dict = {}

    def lever(name: str, s4: float, s5: float, note: str) -> None:
        levers[name] = {
            "note": note,
            "mc4_saved_s": round(s4, 1),
            "mc5_saved_s": round(s5, 1),
            "ratio_effects": G.ratio_effects(base, s4, s5),
        }

    lever(
        "typed_mc5_frame",
        0.0,
        air["mc5_text_s"] - air["mc5_typed_s"],
        "MC5 beacon carries a 32 bit epoch instead of the 24 character text; MC4 unchanged",
    )
    for minutes in BEACON_INTERVALS_MIN[1:]:
        f = 1 - INTERVAL_NOW_S / (minutes * 60)
        lever(
            f"interval_{minutes}min_both",
            air["mc4_s"] * f,
            air["mc5_text_s"] * f,
            f"every source sends every {minutes} min instead of about 10 (linear model); no frame change",
        )
    lever(
        "typed_mc5_frame_and_interval_30min",
        air["mc4_s"] * (1 - INTERVAL_NOW_S / 1800),
        air["mc5_text_s"] - air["mc5_typed_s"] * (INTERVAL_NOW_S / 1800),
        "typed MC5 frame and a 30 minute interval on both sides",
    )
    carriers = col.carriers
    for tag, slot in (("all_gateway_hey", None), ("one_hey_per_gateway_and_10min_slot", 600.0)):
        c = G.fold_into_carriers(carriers, HEY_TIME_TEXT_BYTES, EPOCH_BYTES, slot)
        lever(
            f"fold_into_{tag}",
            air["mc4_s"] - c["mc4_added_s"],
            air["mc5_text_s"] - c["mc5_added_s"],
            f"beacon frames dropped; the gateway HEY gets a time field "
            f"({HEY_TIME_TEXT_BYTES} B text in MC4, {EPOCH_BYTES} B epoch in MC5); "
            f"{c['carrying_events']} carrying HEY events, added {c['mc4_added_s']:.0f} s MC4 / "
            f"{c['mc5_added_s']:.0f} s MC5",
        )
        levers[f"fold_into_{tag}"]["drops_mc4_beacons"] = True
        levers[f"fold_into_{tag}"]["transition_both_valid"] = (
            "only after every MC4 receiver reads the HEY field: dropping the MC4 beacons strands "
            "MC4 nodes without NTP, GPS or RTC; during the transition only transition_mc5_only applies"
        )
        levers[f"fold_into_{tag}"]["carrying_hey_events"] = c["carrying_events"]
        levers[f"fold_into_{tag}"]["added_s_mc4"] = round(c["mc4_added_s"], 1)
        levers[f"fold_into_{tag}"]["added_s_mc5"] = round(c["mc5_added_s"], 1)
    out["levers"] = levers
    tx = G.transmissions(carriers)
    out["coverage_10min_slots"] = G.slot_coverage(
        [(b.stream, b.ts) for b in heard], [(c.stream, c.ts) for c in carriers]
    )
    out["gateway_hey"] = {
        "heard_events": len(carriers),
        "distinct": len({(c.stream, c.origin, c.msg_id) for c in carriers}),
        "transmissions_across_streams": len(tx),
        "transmissions_heard_in_2_or_more_streams_share": G.share(
            sum(1 for g in tx if len({e.stream for e in g}) > 1), len(tx)
        ),
        "events_without_timestamp": sum(1 for c in carriers if c.ts is None),
        "gateways": len({c.origin for c in carriers}),
        "mean_bytes_mc4": round(sum(c.bytes_mc4 for c in carriers) / max(len(carriers), 1), 1),
        "mean_bytes_mc5": round(sum(c.bytes_mc5 for c in carriers) / max(len(carriers), 1), 1),
    }
    return out


# ------------------------------------------------------------------ driver


def run(
    paths: list[Path], quiet: bool = False, limit: int = 0, structure: Path = STRUCTURE_JSON
) -> dict:
    base = G.baseline_from_structure(json.loads(structure.read_text(encoding="utf-8")))
    col, n_sources, n_frames = collect(paths, quiet, limit)
    heard_total = sum(col.kind_s.values())
    return {
        "meta": {
            "campaign": "LORA-BYTES-01 wave 4a",
            "document": "docs/research/lora-bytes/06a-framecount-gateway.md",
            "radio": "EU8 SF11 BW250 CR4/6 preamble 8, symbol-rounded time on air",
            "population": "heard frames (MH events) of the full corpus, as in 05",
            "sources_scanned": n_sources,
            "frame_lines_read": n_frames,
            "heard_events": sum(col.kind_n.values()),
            "heard_airtime_s_mc4_recomputed": round(heard_total, 1),
            "baseline_from": "tools/lora_corpus/out/structure_summary.json",
            "baseline_t4_s": round(base.t4_s, 1),
            "baseline_t5_s_v6": round(base.t5_s, 1),
            "baseline_mc5_over_mc4_v6": round(base.ratio, 4),
            "baseline_transition_v6": round(base.transition, 4),
            "baseline_ack_t4_s": round(base.kind_t4_s.get("ACK", 0.0), 1),
            "baseline_ack_t5_s": round(base.kind_t5_s.get("ACK", 0.0), 1),
            "baseline_ctrl_t4_s": round(base.kind_t4_s.get("CTRL", 0.0), 1),
            "baseline_ctrl_t5_s": round(base.kind_t5_s.get("CTRL", 0.0), 1),
            "assumptions": [
                "aggregation windows are hold timers: the window opens at the first pending ack and closes after w seconds",
                "the first time an ack is heard in a stream stands in for the time the gateway heard the text",
                "an aggregated frame is heard as often as its members are heard today (mean of the members)",
                "ack frames carry no gateway identity: 'separate_ackers' batches only acks of the same arrival number, 'single_acker' collapses duplicate ackers",
                "MC4 aggregated frame is a new frame type: 7 bytes plus 4 per acked id; MC5 sizes follow 05a section 5.5",
                "beacon intervals scale linearly; relays follow the sender",
            ],
        },
        "ack": ack_section(col, base),
        "time_sync": time_section(col, base),
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="run_gateway", description=__doc__)
    ap.add_argument(
        "paths", nargs="*", type=Path, help="log files or folders (default: logs/ and ~/meshlog)"
    )
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--structure", type=Path, default=STRUCTURE_JSON)
    ap.add_argument("--limit", type=int, default=0, help="stop after this many frame lines (debug)")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)
    paths = args.paths or default_roots()
    if not paths:
        ap.error("no log folders found")
    result = run(paths, args.quiet, args.limit, args.structure)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=1) + "\n", encoding="utf-8")
    ack = result["ack"]["measured"]
    print(
        f"ack events {ack['heard_ack_events']}, share of heard airtime {ack['share_of_heard_airtime_mc4']:.4f}; "
        f"beacons heard {result['time_sync']['measured']['heard_events']}; wrote {args.out}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
