"""Corpus driver for the beacon frame-count levers (LORA-BYTES-01 wave 4a, document 06b).

Run from the tools folder:

    python3 -m lora_corpus.framecount.run_beacons [paths ...] [--out FILE] [--quiet] [--limit N]

(no `-I` with `-m`: isolated mode drops the current directory from `sys.path`), or from the
repository root: `python3 -I tools/lora_corpus/framecount/run_beacons.py ...` (script mode, which
puts the tools folder on the path itself).

One pass over the corpus folds every POS and HEY event into beacon messages (one original
transmission with all heard copies), then models each policy per sender in time order and sums
the airtime it removes. MC5 airtime is the V5 structure encoder scaled to V6 with the per-kind
ratio of `out/structure_summary.json`. Output is one JSON with aggregate counters only: no call
sign, no position, no text.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
    __package__ = "lora_corpus.framecount"

from ..cli import default_roots
from ..corpus import discover, iter_corpus
from ..parse import DIR_MH, KIND_HEY, KIND_POS
from . import beacons as B
from .gateway import baseline_from_structure

DEFAULT_OUT = Path(__file__).resolve().parent.parent / "out" / "framecount_beacons.json"
STRUCTURE_SUMMARY = Path(__file__).resolve().parent.parent / "out" / "structure_summary.json"

HEARTBEATS_S = (900, 1800, 3600, 7200)
HEY_GAPS_S = (1800, 3600)
HEY_RELAY_LIMITS = (0, 1, 2, 3)
HEY_FAST_PHASE_S = 600  # trickle gaps below this (Imin 30 s doubling up to Imax 900 s) stay
POS_NEAR_M = 25.0
HOUSEKEEPING = frozenset({"B", "N", "A"})  # battery, neighbour count, altitude: no sensor value
HEY_HOP_BUDGET = 4  # firmware default HEY hop budget (max_hop_text, configuration_global.h:406)


def mc5_scaling(path: Path = STRUCTURE_SUMMARY) -> tuple[float, dict[str, float], dict]:
    """Unrounded V6 over MC4 airtime ratio, per-kind V6/V5 ratio and V5 reference means of 05a."""
    d = json.loads(path.read_text())
    v6 = d["V6_reweighted"]
    # unrounded ratio (0.5274), the one 06a uses; the summary's own field is rounded to 0.527
    r5 = baseline_from_structure(d).ratio
    k5 = {k: v["ratio_v6_over_v5_airtime_cr46"] for k, v in v6["per_kind"].items()}
    ref = {
        kind: d["populations"]["heard_events"][kind]["V5"]["mean_toa_ms"]
        for kind in (KIND_POS, KIND_HEY)
    }
    return r5, k5, ref


def collect(paths: list[Path], quiet: bool, limit: int) -> tuple[B.Collector, int]:
    sources = discover(paths)
    progress = None if quiet else (lambda msg: print(msg, file=sys.stderr, flush=True))
    c = B.Collector()
    heard = 0
    for stream, _src, _res, f, ts, dated in iter_corpus(sources, progress):
        if f.direction == DIR_MH:
            heard += 1
            if limit and heard > limit:
                break
        c.observe(stream, f, ts, dated)
    return c, len(sources)


def pos_policies(by_origin: dict, base: B.Base) -> dict:
    out: dict = {}

    def run(name: str, pol) -> None:
        out[name] = B.policy_result({KIND_POS: B.apply_policy(by_origin, pol)}, base)

    for h in HEARTBEATS_S:
        m = h // 60
        run(
            f"A_identical_payload_suppressed_heartbeat_{m}min",
            lambda ms, h=h: B.suppress_repeats(ms, h, B.same_payload),
        )
    for h in HEARTBEATS_S:
        m = h // 60
        run(
            f"B_identical_position_suppressed_heartbeat_{m}min",
            lambda ms, h=h: B.suppress_repeats(ms, h, B.same_position(0.0)),
        )
    for h in HEARTBEATS_S:
        m = h // 60
        run(
            f"B25_position_within_25m_suppressed_heartbeat_{m}min",
            lambda ms, h=h: B.suppress_repeats(ms, h, B.same_position(POS_NEAR_M)),
        )
    for h in (1800, 3600, 7200):
        m = h // 60
        run(
            f"D_position_identical_battery_neighbours_altitude_ignored_heartbeat_{m}min",
            lambda ms, h=h: B.suppress_repeats(ms, h, B.same_ignoring(HOUSEKEEPING)),
        )
    for h in (3600, 7200):
        m = h // 60
        run(
            f"C_still_here_short_form_identical_payload_full_refresh_{m}min",
            lambda ms, h=h: B.still_here(ms, h, B.same_payload),
        )
    for h in (3600, 7200):
        m = h // 60
        run(
            f"C_still_here_short_form_identical_position_full_refresh_{m}min",
            lambda ms, h=h: B.still_here(ms, h, B.same_position(0.0)),
        )
    return out


def hey_policies(by_origin: dict, base: B.Base) -> dict:
    out: dict = {}

    def run(name: str, pol, limit: int | None = None) -> None:
        out[name] = B.policy_result({KIND_HEY: B.apply_policy(by_origin, pol, limit)}, base)

    for g in HEY_GAPS_S:
        m = g // 60
        run(f"I_interval_{m}min_greedy", lambda ms, g=g: B.thin_interval(ms, g))
        run(
            f"I_interval_{m}min_fast_phase_kept",
            lambda ms, g=g: B.thin_interval(ms, g, keep_fast_below_s=HEY_FAST_PHASE_S),
        )
    for n in HEY_RELAY_LIMITS:
        run(f"R_relays_at_most_{n}", None, n)
    for g in HEY_GAPS_S:
        for n in (1, 2):
            m = g // 60
            run(
                f"IR_interval_{m}min_fast_phase_kept_relays_at_most_{n}",
                lambda ms, g=g: B.thin_interval(ms, g, keep_fast_below_s=HEY_FAST_PHASE_S),
                n,
            )
    return out


def trickle_feedback_bound(c: B.Collector, hey_by: dict, base: B.Base) -> dict:
    """Airtime the relay rule keeps, which more original HEYs would multiply.

    The firmware counts every received HEY, relay copies included, for the trickle suppression
    (`trickle_consistent_count`, lora_functions.cpp:1815-1817). A relay cap removes most heard
    HEYs, so nodes suppress less and send more originals; the modelled savings ignore that. If
    the number of original HEYs doubles, every copy the rule keeps doubles: the kept airtime is
    the added load. Aggregate shares only; `kept_*_share_of_heard_mc4` are shares of the heard
    MC4 airtime of all kinds, like every other share in the file.
    """
    tot = c.totals[(DIR_MH, KIND_HEY)]
    k5 = base.k5.get(KIND_HEY, 1.0)
    out: dict = {}
    for n in HEY_RELAY_LIMITS:
        sv = B.apply_policy(hey_by, None, n)
        kept4 = tot.t4 - sv.mh.t4
        kept5 = (tot.t5 - sv.mh.t5) * k5
        out[f"relays_at_most_{n}"] = {
            "kept_share_of_hey_mc4_airtime": B._share(kept4, tot.t4),
            "kept_mc4_share_of_heard_mc4": B._share(kept4, base.t4_mh),
            "kept_mc5_share_of_heard_mc4": B._share(kept5, base.t4_mh),
            "extra_transition_mc5_only_if_originals_double": B._share(kept5, base.t4_mh),
            "extra_transition_both_if_originals_double": B._share(kept4 + kept5, base.t4_mh),
        }
    return out


def combined(pos_by: dict, hey_by: dict, base: B.Base) -> dict:
    def both(pos_pol, hey_pol, hey_limit):
        return B.policy_result(
            {
                KIND_POS: B.apply_policy(pos_by, pos_pol),
                KIND_HEY: B.apply_policy(hey_by, hey_pol, hey_limit),
            },
            base,
        )

    fast = lambda g: lambda ms: B.thin_interval(ms, g, keep_fast_below_s=HEY_FAST_PHASE_S)  # noqa: E731
    return {
        "moderate_pos_identical_payload_60min_hey_interval_30min_relays_at_most_2": both(
            lambda ms: B.suppress_repeats(ms, 3600, B.same_payload), fast(1800), 2
        ),
        "strong_pos_identical_position_60min_hey_interval_60min_relays_at_most_1": both(
            lambda ms: B.suppress_repeats(ms, 3600, B.same_position(0.0)), fast(3600), 1
        ),
        "pos_identical_payload_60min_only": both(
            lambda ms: B.suppress_repeats(ms, 3600, B.same_payload), None, None
        ),
        "hey_relays_at_most_1_only": both(None, None, 1),
    }


def short_form_saving(c: B.Collector) -> dict:
    """Airtime a head-only POS saves against the full frame, over all heard POS events."""
    a = c.totals[(DIR_MH, KIND_POS)]
    return {
        "mc4": round(1 - a.t4s / a.t4, 4) if a.t4 else 0.0,
        "mc5_v5": round(1 - a.t5s / a.t5, 4) if a.t5 else 0.0,
    }


def run(paths: list[Path], quiet: bool = False, limit: int = 0) -> dict:
    t0 = time.time()
    r5, k5, v5_ref = mc5_scaling()
    c, n_sources = collect(paths, quiet, limit)
    base = B.base_from(c, r5, k5)
    pos_by = c.by_origin(KIND_POS)
    hey_by = c.by_origin(KIND_HEY)

    # check against 05a: the V5 mean airtime of the heard POS / HEY events of this pass
    check = {}
    for kind in (KIND_POS, KIND_HEY):
        a = c.totals.get((DIR_MH, kind))
        if a and a.n:
            check[kind] = {
                "events": a.n,
                "v5_mean_toa_ms_this_run": round(1000 * a.t5 / a.n, 1),
                "v5_mean_toa_ms_structure_summary": v5_ref[kind],
            }

    pos_msgs = [m for lst in pos_by.values() for m in lst]
    hey_msgs = [m for lst in hey_by.values() for m in lst]
    t4 = {
        k: sum(a.t4 for (d, kk), a in c.totals.items() if d == DIR_MH and kk == k)
        for k in (KIND_POS, KIND_HEY)
    }
    summary = {
        "meta": {
            "sources": n_sources,
            "heard_events_all_kinds": base.events_mh,
            "pos_messages": len(pos_msgs),
            "hey_messages": len(hey_msgs),
            "pos_senders": len(pos_by),
            "hey_senders": len(hey_by),
            "message_cluster_s": B.CLUSTER_S,
            "policy_time_tolerance": B.TOL,
            "mc5_over_mc4_v6": r5,
            "v6_over_v5_airtime_per_kind": {k: k5.get(k) for k in (KIND_POS, KIND_HEY)},
            "firmware_hey_hop_budget_default": HEY_HOP_BUDGET,
            "heard_mc4_airtime_share": {k: B._share(v, base.t4_mh) for k, v in t4.items()},
            "runtime_s": round(time.time() - t0, 1),
        },
        "traffic_totals": B.totals_summary(c),
        "v5_check_against_05a": check,
        "pos": {
            "measured": {
                "repeats": B.pos_repeat_stats(pos_by),
                "intervals": B.interval_stats(pos_by),
                "changes_at_identical_position": B.pos_change_stats(pos_by),
                "originals_vs_relay_copies": B.fanout_stats(pos_msgs),
                "short_form_airtime_saved_per_beacon": short_form_saving(c),
            },
            "policies": pos_policies(pos_by, base),
        },
        "hey": {
            "measured": {
                "intervals": B.interval_stats(hey_by),
                "originals_vs_relay_copies": B.fanout_stats(hey_msgs),
                "relay_limit_loss": B.relay_limit_loss(c, HEY_RELAY_LIMITS),
            },
            "policies": hey_policies(hey_by, base),
            "trickle_feedback_bound": trickle_feedback_bound(c, hey_by, base),
        },
        "combined": combined(pos_by, hey_by, base),
    }
    summary["meta"]["runtime_s"] = round(time.time() - t0, 1)
    return summary


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="run_beacons", description=__doc__)
    ap.add_argument(
        "paths", nargs="*", type=Path, help="log files or folders (default: logs/, ~/meshlog)"
    )
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--limit", type=int, default=0, help="stop after N heard frames (testing)")
    args = ap.parse_args(argv)
    paths = args.paths or default_roots()
    if not paths:
        ap.error("no log folders found")
    summary = run(paths, args.quiet, args.limit)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(summary, indent=1) + "\n")
    print(f"wrote {args.out}; runtime {summary['meta']['runtime_s']} s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
