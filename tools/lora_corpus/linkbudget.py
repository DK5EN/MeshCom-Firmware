"""Link budget of today's relay links for a faster MC5 spreading factor (MC5 concept, decision 11).

Run from the tools folder:

    python3 -m lora_corpus.linkbudget [paths ...] [--out FILE] [--quiet]

(no `-I` with `-m`: isolated mode drops the current directory from `sys.path`), or from the
repository root: `python3 -I tools/lora_corpus/linkbudget.py ...` (script mode, which puts the
tools folder on the path itself).

Source of the SNR values: every relay appends one signal group `count,RSSI,SNR;` to a HEY it
forwards (`src/aprs_functions.cpp`, the `"%d,%.0f,%d;"` group). Report k of a relayed HEY is
therefore the SNR at which relay k received the hop `path[k] -> path[k+1]`. That gives a link
level SNR for every relay in the capture, not only for the capturing nodes: the receive SNR of
the capture itself is printed with a sender by few streams only (counted in `meta`).

A link is a directed pair (sender, receiving relay) with at least MIN_RECEPTIONS receptions; its
value is the median SNR. One spreading factor step costs SF_STEP_DB of sensitivity, so a link is
kept at `steps` steps below SF11 when its median is at or above `floor + steps * SF_STEP_DB`.
Two floors bound the result:

- data floor: the 1st percentile of all receptions, the SNR the SF11 network demonstrably still
  receives at (optimistic bound for the loss);
- datasheet floor: -17.5 dB for SF11 (pessimistic bound: it already rejects links that work
  today, see the `steps = 0` row).

Two more blocks serve the source routing section of the concept (4.9):

- `symmetry`: for links between two relays, how often the reverse direction is in the capture
  too and how far the two directions differ (premise of sending the receipt back on the
  reversed path);
- `personal_messages`: share of personal messages and their text receipts among the heard
  events, and from how many distinct transmitters one message is heard (lower bound of what a
  flood costs).

Output is one JSON with aggregate counters only: no call sign, no position, no text.
"""

from __future__ import annotations

import argparse
import json
import re
import statistics
import sys
from collections import defaultdict, deque
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    __package__ = "lora_corpus"

from .cli import default_roots
from .corpus import discover, iter_corpus
from .parse import DIR_MH, KIND_HEY, KIND_TXT, KIND_TXT_ACK, Frame, dest_kind

DEFAULT_OUT = Path(__file__).resolve().parent / "out" / "linkbudget.json"

MIN_RECEPTIONS = 5  # receptions a link needs before its median counts
SF_STEP_DB = 2.5  # sensitivity lost per spreading factor step (Semtech demodulator SNR limits)
DATASHEET_FLOOR_SF11_DB = -17.5
DATA_FLOOR_PERCENTILE = 0.01
MARGIN_DB = 3.0  # fading margin of the "with margin" rows, an assumption
MAX_TRANSMISSIONS = 5  # origin plus the HEY/text hop budget of 4 relays
GATEWAY_DEST = "HG"

_HEAD_RE = re.compile(r"R(?:(\d+);)?")
_ITEM_RE = re.compile(r"(?:(\d+),)?(\d+),(-?\d+);")


def hey_hops(f: Frame) -> list[tuple[str, str, int]]:
    """(sender, receiving relay, SNR) for every signal report of a relayed HEY, else []."""
    if f.kind != KIND_HEY or len(f.path) < 2:
        return []
    m = _HEAD_RE.match(f.payload)
    if m is None:
        return []
    snrs = [int(it[3]) for it in _ITEM_RE.finditer(f.payload, m.end())]
    if not snrs or len(snrs) > len(f.path) - 1:
        return []
    return [(f.path[k], f.path[k + 1], snr) for k, snr in enumerate(snrs)]


class LinkGraph:
    """Collects hop receptions; one reception per (HEY id, receiving relay, hop index)."""

    def __init__(self) -> None:
        self.links: dict[tuple[str, str], list[int]] = defaultdict(list)
        self.gateways: set[str] = set()
        self.relayed_hey = 0
        self._seen: set[tuple[int, str, int]] = set()

    def add(self, f: Frame) -> None:
        if f.kind != KIND_HEY or not f.path:
            return
        if f.dest == GATEWAY_DEST:
            self.gateways.add(f.path[0])
        hops = hey_hops(f)
        if not hops:
            return
        self.relayed_hey += 1
        for k, (a, b, snr) in enumerate(hops):
            key = (f.msg_id, b, k)
            if key in self._seen:  # the same reception, heard again on another stream or path
                continue
            self._seen.add(key)
            self.links[(a, b)].append(snr)

    def receptions(self) -> list[int]:
        return sorted(v for vs in self.links.values() for v in vs)

    def medians(self, min_receptions: int = MIN_RECEPTIONS) -> dict[tuple[str, str], float]:
        return {
            k: statistics.median(v) for k, v in self.links.items() if len(v) >= min_receptions
        }


class PersonalMessages:
    """Personal messages (text to one call sign) and their text receipts among the heard frames."""

    def __init__(self) -> None:
        self.events = {"message": 0, "receipt": 0}
        self._tx: dict[str, dict[tuple[str, int], set[str]]] = {
            "message": defaultdict(set),
            "receipt": defaultdict(set),
        }
        self._depth: dict[str, dict[tuple[str, int], int]] = {
            "message": defaultdict(int),
            "receipt": defaultdict(int),
        }

    def add(self, f: Frame) -> None:
        if f.kind not in (KIND_TXT, KIND_TXT_ACK) or not f.path:
            return
        if f.kind == KIND_TXT_ACK:
            k = "receipt"
        elif dest_kind(f.dest) == "dm":
            k = "message"
        else:
            return
        key = (f.path[0], f.msg_id)
        self.events[k] += 1
        self._tx[k][key].add(f.path[-1])
        self._depth[k][key] = max(self._depth[k][key], len(f.path) - 1)

    def summary(self, heard_frames: int) -> dict:
        out: dict = {
            "share_of_heard_events_pct": round(
                100.0 * sum(self.events.values()) / heard_frames, 2
            )
            if heard_frames
            else 0.0
        }
        for k in ("message", "receipt"):
            tx = [len(v) for v in self._tx[k].values()]
            depth = list(self._depth[k].values())
            out[k] = {
                "heard_events": self.events[k],
                "distinct": len(tx),
                "mean_distinct_transmitters_heard": round(statistics.mean(tx), 2) if tx else 0.0,
                "median_distinct_transmitters_heard": statistics.median(tx) if tx else 0,
                "mean_relays_in_deepest_copy": round(statistics.mean(depth), 2) if depth else 0.0,
            }
        return out


def symmetry(med: dict[tuple[str, str], float], floor: float) -> dict:
    """Reverse direction of links between two relays; `floor` is the SNR a direction must reach."""
    relays = {b for _a, b in med}
    rr = {k: m for k, m in med.items() if k[0] in relays and k[1] in relays}
    pairs = [(m, med[(b, a)]) for (a, b), m in rr.items() if (b, a) in med]
    diff = sorted(abs(x - y) for x, y in pairs)
    fwd = [(x, y) for x, y in pairs if x >= floor]

    def pct(part: int, whole: int) -> float:
        return round(100.0 * part / whole, 1) if whole else 0.0

    return {
        "relay_to_relay_links": len(rr),
        "reverse_direction_observed_pct": pct(len(pairs), len(rr)),
        "floor_db": floor,
        "reverse_also_at_or_above_floor_pct": pct(sum(1 for _x, y in fwd if y >= floor), len(fwd)),
        "abs_snr_difference_db": {
            "median": statistics.median(diff) if diff else 0,
            "p90": diff[int(0.9 * (len(diff) - 1))] if diff else 0,
        },
    }


def percentile(sorted_values: list[int], p: float) -> int:
    """Nearest-rank percentile of an ascending list."""
    return sorted_values[int(p * (len(sorted_values) - 1))]


def analyse(
    med: dict[tuple[str, str], float],
    weights: dict[tuple[str, str], int],
    gateways: set[str],
    threshold: float,
) -> dict:
    """Connectivity of the link graph when only links with median >= threshold remain."""
    nodes = {n for k in med for n in k}
    senders = {a for a, _b in med}
    relays = {b for _a, b in med}
    out: dict[str, set[str]] = defaultdict(set)
    und: dict[str, set[str]] = defaultdict(set)
    inbound: dict[str, int] = defaultdict(int)
    kept = kept_w = 0
    for (a, b), m in med.items():
        if m >= threshold:
            out[a].add(b)
            und[a].add(b)
            und[b].add(a)
            inbound[b] += 1
            kept += 1
            kept_w += weights[(a, b)]
    isolated = sum(1 for n in nodes if not und[n])
    targets = gateways & relays
    reach = 0
    for n in nodes:
        if n in targets:
            reach += 1
            continue
        dist = {n: 0}
        q = deque([n])
        found = False
        while q and not found:
            x = q.popleft()
            if dist[x] >= MAX_TRANSMISSIONS:
                continue
            for y in out[x]:
                if y not in dist:
                    dist[y] = dist[x] + 1
                    if y in targets:
                        found = True
                        break
                    q.append(y)
        reach += found
    total_w = sum(weights[k] for k in med)

    def pct(part: int, whole: int) -> float:
        return round(100.0 * part / whole, 1) if whole else 0.0

    return {
        "threshold_db": threshold,
        "links_lost_pct": pct(len(med) - kept, len(med)),
        "traffic_on_lost_links_pct": pct(total_w - kept_w, total_w),
        "senders_heard_by_no_relay": sum(1 for n in senders if not out[n]),
        "senders_heard_by_no_relay_pct": pct(sum(1 for n in senders if not out[n]), len(senders)),
        "relays_without_inbound_link": sum(1 for n in relays if not inbound[n]),
        "relays_without_inbound_link_pct": pct(
            sum(1 for n in relays if not inbound[n]), len(relays)
        ),
        "isolated_nodes": isolated,
        "isolated_nodes_pct": pct(isolated, len(nodes)),
        "reach_relaying_gateway_pct": pct(reach, len(nodes)),
    }


def summarise(graph: LinkGraph, meta: dict | None = None) -> dict:
    rec = graph.receptions()
    if not rec:
        return {"meta": dict(meta or {}, hop_receptions=0)}
    med = graph.medians()
    weights = {k: len(graph.links[k]) for k in med}
    data_floor = float(percentile(rec, DATA_FLOOR_PERCENTILE))
    rows = {}
    for name, floor in (("data_floor", data_floor), ("datasheet_floor", DATASHEET_FLOOR_SF11_DB)):
        for steps, sf in ((0, "SF11"), (1, "SF10"), (2, "SF9")):
            thr = floor + steps * SF_STEP_DB
            rows[f"{sf}_{name}"] = analyse(med, weights, graph.gateways, thr)
            rows[f"{sf}_{name}"]["receptions_below_pct"] = round(
                100.0 * sum(1 for v in rec if v < thr) / len(rec), 1
            )
            rows[f"{sf}_{name}_margin"] = analyse(med, weights, graph.gateways, thr + MARGIN_DB)
    nodes = {n for k in med for n in k}
    relays = {b for _a, b in med}
    out_meta = dict(meta or {})
    out_meta.update(
        relayed_hey=graph.relayed_hey,
        hop_receptions=len(rec),
        directed_links_all=len(graph.links),
        links=len(med),
        min_receptions_per_link=MIN_RECEPTIONS,
        nodes=len(nodes),
        senders=len({a for a, _b in med}),
        receiving_relays=len(relays),
        gateways=len(graph.gateways),
        gateways_that_relay=len(graph.gateways & relays),
        sf_step_db=SF_STEP_DB,
        margin_db=MARGIN_DB,
        data_floor_db=data_floor,
        datasheet_floor_sf11_db=DATASHEET_FLOOR_SF11_DB,
    )
    return {
        "meta": out_meta,
        "reception_snr_db": {
            f"p{int(p * 100):02d}": percentile(rec, p) for p in (0.01, 0.05, 0.25, 0.5, 0.75, 0.9)
        }
        | {"min": rec[0], "max": rec[-1]},
        "today": analyse(med, weights, graph.gateways, float("-inf")) | {"threshold_db": None},
        "profiles": rows,
        "symmetry": symmetry(med, data_floor + SF_STEP_DB),
    }


def run(paths: list[Path], quiet: bool = False) -> dict:
    sources = discover(paths)
    graph = LinkGraph()
    personal = PersonalMessages()
    heard = with_snr = 0
    snr_streams: set[int] = set()
    first = last = None
    progress = None if quiet else (lambda msg: print(msg, file=sys.stderr, flush=True))
    for idx, _src, _res, frame, ts, dated in iter_corpus(sources, progress):
        if frame.direction != DIR_MH:
            continue
        heard += 1
        if frame.snr is not None and frame.path:  # binary ACKs print an SNR but name no sender
            with_snr += 1
            snr_streams.add(idx)
        if dated and ts is not None:
            first = ts if first is None else min(first, ts)
            last = ts if last is None else max(last, ts)
        graph.add(frame)
        personal.add(frame)
    meta = {
        "heard_frames": heard,
        "heard_frames_with_receive_snr_and_sender": with_snr,
        "streams_with_receive_snr": len(snr_streams),
        "first_epoch": first,
        "last_epoch": last,
    }
    return summarise(graph, meta) | {"personal_messages": personal.summary(heard)}


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="lora_corpus.linkbudget", description=__doc__)
    ap.add_argument("paths", nargs="*", type=Path, help="log files or folders (default: corpus)")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="JSON summary path")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)
    paths = args.paths or default_roots()
    if not paths:
        ap.error("no log folders found")
    summary = run(paths, args.quiet)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(summary, indent=1) + "\n", encoding="utf-8")
    meta = summary["meta"]
    print(
        f"hop receptions {meta['hop_receptions']}, links {meta.get('links', 0)}, "
        f"data floor {meta.get('data_floor_db')} dB"
    )
    for name, row in summary.get("profiles", {}).items():
        print(
            f"{name:28} links lost {row['links_lost_pct']:5.1f} %  senders unheard "
            f"{row['senders_heard_by_no_relay_pct']:5.1f} %  gateway reach "
            f"{row['reach_relaying_gateway_pct']:5.1f} %"
        )
    print(f"wrote {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
