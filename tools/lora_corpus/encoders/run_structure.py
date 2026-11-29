"""Corpus driver for the MC5 structure encoder (LORA-BYTES-01, document 05a).

Run from the repository root:

    python3 -I tools/lora_corpus/encoders/run_structure.py [paths ...] [--out FILE] [--quiet]

Streams every logged frame, encodes the heard frames with each cumulative variant, decodes the
bytes again and compares with the projection of the original frame. Output is one JSON file with
aggregate counters only: no message text and no call sign.
"""

from __future__ import annotations

import argparse
import json
import math
import pickle
import random
import sys
import zlib
from collections import Counter
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent.parent))
    from lora_corpus.cli import default_roots
    from lora_corpus.corpus import discover, iter_corpus
    from lora_corpus.encoders import structure as S
    from lora_corpus.encoders import text as T
    from lora_corpus.parse import (
        DIR_MH,
        KIND_ACK,
        KIND_AT_OTHER,
        KIND_BAD,
        KIND_CTRL,
        KIND_HEY,
        KIND_MALFORMED,
        KIND_OTHER,
        KIND_POS,
        KIND_RXERR,
        KIND_TXT,
        KIND_TXT_ACK,
        Frame,
        dest_kind,
    )
    from lora_corpus.stats import hist_summary
    from lora_corpus.toa import MC_BW_HZ, MC_PREAMBLE, MC_SF, lora_toa_s, toa_for
else:
    from .. import cli as _cli
    from ..corpus import discover, iter_corpus
    from ..parse import (
        DIR_MH,
        KIND_ACK,
        KIND_AT_OTHER,
        KIND_BAD,
        KIND_CTRL,
        KIND_HEY,
        KIND_MALFORMED,
        KIND_OTHER,
        KIND_POS,
        KIND_RXERR,
        KIND_TXT,
        KIND_TXT_ACK,
        Frame,
        dest_kind,
    )
    from ..stats import hist_summary
    from ..toa import MC_BW_HZ, MC_PREAMBLE, MC_SF, lora_toa_s, toa_for
    from . import structure as S
    from . import text as T

    default_roots = _cli.default_roots

REPO = Path(__file__).resolve().parent.parent.parent.parent
DEFAULT_OUT = Path(__file__).resolve().parent.parent / "out" / "structure_summary.json"

SKIP_KINDS = (KIND_RXERR, KIND_MALFORMED, KIND_BAD, KIND_OTHER)
KINDS = (KIND_TXT, KIND_TXT_ACK, KIND_CTRL, KIND_POS, KIND_HEY, KIND_ACK, KIND_AT_OTHER)
T_SYM = (2**MC_SF) / MC_BW_HZ
PREAMBLE_SYMBOLS = MC_PREAMBLE + 4.25
TOA_CR5: tuple[float, ...] = tuple(lora_toa_s(n, cr_den=5) for n in range(256))

# (config, kinds it is run for; None = all kinds)
EXTRA = (
    (S.Config("V4g", True, "h16", "grid"), (KIND_POS,)),
    (S.Config("V4q24", True, "h16", "q24"), (KIND_POS,)),
    (S.Config("V5-full", True, "full", "q22", True), None),
    (S.Config("V5-count", True, "count", "q22", True), None),
    (S.Config("V5-h8", True, "h8", "q22", True), None),
    (S.Config("V5-nodev", True, "h16", "q22", True, False), None),
    (S.Config("V5-keepmod", True, "h16", "q22", True, True, False, True), None),
)
GROUP_ACK_WINDOWS_S = (10, 60)
DEFAULT_MODELS = Path("/tmp/lorabytes-scratch/models")
TEXT_MODEL = "cm_o2_1024ctx"
SPLIT = "sender"  # models trained on the train senders of run_text.split_msgs(how="sender")
TEST_POPS = ("heard_events_test_senders", "distinct_test_senders")
MIN_TEST_EVENTS = 100  # V6 per-kind ratio needs at least this many test-sender events
Q5_SEED = 5
Q5_DROP = 0.3


def is_test_sender(f: Frame, node_calls: dict[int, str] | None = None) -> bool:
    """Same rule as run_text.split_msgs(how='sender'): crc32(base call) % 4 == 0 is test.

    Gateway acks carry no sender; they go with the originator of the acked id: the call of its
    node part (`node_calls`, built from the data frames of the same run), the node part itself
    when no call is known.
    """
    node = f.acked_id >> S.ID_BITS
    key = f.origin or (node_calls or {}).get(node) or str(node)
    return zlib.crc32(key.split("-")[0].encode()) % 4 == 0


def load_text_models(models_dir: Path) -> dict[str, T.StoredWrapper] | None:
    """Sender-split TRAIN models with the 1 byte stored fallback; None when not available."""
    out: dict[str, T.StoredWrapper] = {}
    for dom in S.TEXT_DOMAINS:
        path = models_dir / f"{SPLIT}-{dom}-{TEXT_MODEL}.pkl"
        if not path.exists():
            return None
        out[dom] = T.StoredWrapper(pickle.loads(path.read_bytes()))
    return out

GRID_M = 111_320.0 / S.GRID_UNITS_PER_DEG  # metres per 0.01 arc minute along a meridian


def _share(a: int | float, b: int | float) -> float:
    return round(a / b, 4) if b else 0.0


def _entropy(c: Counter) -> float:
    n = sum(c.values())
    return -sum(v / n * math.log2(v / n) for v in c.values()) if n else 0.0


class Score:
    """Length histogram and text-byte total for one (config, kind, population)."""

    __slots__ = ("hist", "text")

    def __init__(self) -> None:
        self.hist: Counter[int] = Counter()
        self.text = 0

    def add(self, length: int, text: int) -> None:
        self.hist[length] += 1
        self.text += text

    def totals(self) -> tuple[int, int, float, float]:
        n = sum(self.hist.values())
        b = sum(k * v for k, v in self.hist.items())
        t6 = sum(toa_for(k) * v for k, v in self.hist.items())
        t5 = sum(toa_for(k, TOA_CR5) * v for k, v in self.hist.items())
        return n, b, t6, t5


def _score_row(sc: Score, base: Score) -> dict:
    n, b, t6, t5 = sc.totals()
    n0, b0, t60, _ = base.totals()
    if not n:
        return {"n": 0}
    return {
        "n": n,
        "mean_bytes": round(b / n, 2),
        "mean_symbols": round(t6 / n / T_SYM, 1),
        "mean_toa_ms": round(t6 / n * 1000, 1),
        "mean_toa_ms_cr45": round(t5 / n * 1000, 1),
        "text_bytes_mean": round(sc.text / n, 2),
        "saving_bytes_pct": round(100 * (1 - b / b0), 1) if b0 else 0.0,
        "saving_toa_pct": round(100 * (1 - t6 / t60), 1) if t60 else 0.0,
        "saving_toa_pct_cr45": round(100 * (1 - t5 / t60), 1) if t60 else 0.0,
        "transition_ratio": round((t60 + t6) / t60, 3) if t60 else 0.0,
        "transition_ratio_cr45": round((t60 + t5) / t60, 3) if t60 else 0.0,
        "post_transition_ratio": round(t6 / t60, 3) if t60 else 0.0,
        "post_transition_ratio_cr45": round(t5 / t60, 3) if t60 else 0.0,
    }


class Analysis:
    """Side measurements that are not a variant: callsigns, ids, path hashes, positions, acks."""

    def __init__(self) -> None:
        self.call_occ: Counter[str] = Counter()
        self.path_tuples: Counter[tuple[str, ...]] = Counter()
        self.relay_hist: Counter[int] = Counter()
        # msg id
        self.id_events = 0
        self.id_wide = 0
        self.id_node_first: dict[str, int] = {}
        self.id_node_miss = Counter()
        self.id_node_events = Counter()
        self.id_node_origins: dict[str, set[int]] = {}
        # trailer
        self.trailer_first: dict[str, tuple[int, int, str]] = {}
        self.trailer_events = 0
        self.trailer_split: Counter[tuple[str, str]] = Counter()
        self.trailer_same = 0
        self.lasthw_self = 0
        self.mod_hist: Counter[int] = Counter()
        self.ack_level: Counter[int] = Counter()
        self.hop_plus_relays: Counter[tuple[str, int]] = Counter()
        # position
        self.pos_last: dict[str, tuple[int, int, str]] = {}
        self.pos_with_prev = 0
        self.pos_n = 0
        self.pos_same_payload = 0
        self.pos_dist: Counter[str] = Counter()
        self.pos_delta_len: list[tuple[int, int]] = []  # (V4 length, saved bits) per POS
        self.pos_bitmaps: Counter[int] = Counter()
        self.pos_sym_default = 0
        self.pos_parsed = 0
        self.pos_bits_sum: Counter[str] = Counter()
        self.pos_field_presence: Counter[str] = Counter()
        self.pos_lat_abs = 0.0
        self.pos_err_m: dict[str, list[float]] = {"q22": [0.0, 0.0, 0.0], "q24": [0.0, 0.0, 0.0]}
        self.pos_comment_bytes = 0
        # hey
        self.hey_n = 0
        self.hey_binary = 0
        self.hey_reports = 0
        self.hey_reports_eq_relays = 0
        self.hey_with_n = 0
        # relays -> [events, V5 bytes, V5 toa, V0 bytes, V0 toa]
        self.hey_hop: dict[int, list[float]] = {}
        # ack aggregation
        self.ack_events = 0
        self.ack_with_ts = 0
        self.ack_buckets: dict[int, dict[tuple[int, int, int], set[int]]] = {
            w: {} for w in GROUP_ACK_WINDOWS_S
        }
        self.ack_ids: set[int] = set()

    # -------------------------------------------------------------- every frame

    def observe_any(self, f: Frame) -> None:
        for c in f.path:
            self.call_occ[c] += 1
        if f.dest and dest_kind(f.dest) == "dm":
            self.call_occ[f.dest] += 1

    # -------------------------------------------------------------- heard events

    def observe_event(self, f: Frame) -> None:
        if f.kind == KIND_ACK:
            self.ack_level[f.ack_level] += 1
            return
        self.relay_hist[f.relays] += 1
        self.path_tuples[f.path] += 1
        self.id_events += 1
        wide = (f.msg_id & 0x3FF) > S.COUNTER_MAX
        self.id_wide += wide
        node = f.msg_id >> S.ID_BITS
        first = self.id_node_first.setdefault(f.origin, node)
        grp = "ctrl" if f.kind == KIND_CTRL else "other"
        self.id_node_events[grp] += 1
        if node != first:
            self.id_node_miss[grp] += 1
        self.id_node_origins.setdefault(f.origin, set()).add(node)
        self.trailer_events += 1
        tr = (f.hw, f.fw, f.fw_sub)
        first_tr = self.trailer_first.setdefault(f.origin, tr)
        if first_tr == tr:
            self.trailer_same += 1
        grp = "direct" if f.relays == 0 else "relayed"
        self.trailer_split[(grp, "n")] += 1
        self.trailer_split[(grp, "hw_same")] += first_tr[0] == f.hw
        self.trailer_split[(grp, "hw_fw_sub_same")] += first_tr == tr
        self.trailer_split[(grp, "lasthw_is_sender")] += f.lasthw == (0x80 | f.hw)
        self.lasthw_self += f.lasthw == (0x80 | f.hw)
        self.mod_hist[f.mod] += 1
        self.hop_plus_relays[(f.kind, f.hop + f.relays)] += 1

    # -------------------------------------------------------------- distinct messages

    def observe_pos(self, f: Frame, v4_len: int, codec: S.Codec) -> None:
        self.pos_n += 1
        parts = S.pos_parse(f.payload)
        if parts is None or S.pos_render(parts) != f.payload:
            return
        self.pos_parsed += 1
        self.pos_lat_abs += abs(parts.lat_u) / S.GRID_UNITS_PER_DEG
        self.pos_sym_default += parts.tbl == "/" and parts.sym == "#"
        self.pos_comment_bytes += len(S.pb(parts.atxt)) + len(S.pb(parts.name or ""))
        present = 0
        for k in S.TAIL_ORDER:
            has = codec._has(parts, k)
            present = (present << 1) | int(has)
            self.pos_field_presence[k] += has
        self.pos_bitmaps[present] += 1
        bits = codec._pos_bits(parts)
        if bits is not None:
            total = sum(n for _, n in bits)
            sym = 1 if parts.tbl == "/" and parts.sym == "#" else 17
            fixed = bits[0][1] + bits[1][1]
            self.pos_bits_sum["latlon"] += fixed
            self.pos_bits_sum["symbols"] += sym
            self.pos_bits_sum["lengths_and_bitmap"] += 10 + len(S.TAIL_ORDER)
            self.pos_bits_sum["typed_fields"] += total - fixed - sym - 10 - len(S.TAIL_ORDER)
            self.pos_bits_sum["n"] += 1
        lat = parts.lat_u / S.GRID_UNITS_PER_DEG
        lon = parts.lon_u / S.GRID_UNITS_PER_DEG
        cosl = math.cos(math.radians(lat))
        for name, (bl, bo) in (("q22", S.POS_Q22_BITS), ("q24", S.POS_Q24_BITS)):
            ql = S.dequantize(S.quantize(lat, 180.0, bl), 180.0, bl)
            qo = S.dequantize(S.quantize(lon, 360.0, bo), 360.0, bo)
            e = math.hypot((ql - lat) * 111_320.0, (qo - lon) * 111_320.0 * cosl)
            st = self.pos_err_m[name]
            st[0] = max(st[0], e)
            st[1] += e
            st[2] += 1
        prev = self.pos_last.get(f.origin)
        saved = 0
        if prev is not None:
            self.pos_with_prev += 1
            self.pos_same_payload += prev[2] == f.payload
            du, dv = parts.lat_u - prev[0], parts.lon_u - prev[1]
            dist = math.hypot(du * GRID_M, dv * GRID_M * cosl)
            if dist == 0:
                self.pos_dist["identical_position"] += 1
            if dist <= 5:
                self.pos_dist["within_5m"] += 1
            if dist <= 25:
                self.pos_dist["within_25m"] += 1
            if dist <= 100:
                self.pos_dist["within_100m"] += 1
            # Delta against the previous beacon, V4 position of 45 bit: mode 2 bit; "same" has
            # no more, "small" adds 2 x 4 bit offsets in 0.01 arc minute units, "full" adds 2 bit.
            if du == 0 and dv == 0:
                saved = sum(S.POS_Q22_BITS) - 2
            elif abs(du) <= 7 and abs(dv) <= 8:
                saved = sum(S.POS_Q22_BITS) - 10
            else:
                saved = -2
        self.pos_last[f.origin] = (parts.lat_u, parts.lon_u, f.payload)
        self.pos_delta_len.append((v4_len, saved))

    def observe_hey(self, f: Frame, codec: S.Codec) -> None:
        self.hey_n += 1
        items = codec._hey_items(f.payload)
        if items is not None:
            self.hey_binary += 1
            n, rep = items
            self.hey_with_n += n is not None
            self.hey_reports += len(rep)
            self.hey_reports_eq_relays += len(rep) == f.relays

    def observe_hey_length(self, f: Frame, v5_len: int) -> None:
        row = self.hey_hop.setdefault(f.relays, [0, 0.0, 0.0, 0.0, 0.0])
        row[0] += 1
        row[1] += v5_len
        row[2] += toa_for(v5_len)
        row[3] += f.length
        row[4] += toa_for(f.length)

    def hey_hop_summary(self) -> dict:
        rows = {}
        for r, (n, b5, t5, b0, t0) in sorted(self.hey_hop.items()):
            rows[str(r)] = {
                "events": int(n),
                "v5_bytes_mean": round(b5 / n, 2),
                "v5_toa_ms_mean": round(t5 / n * 1000, 1),
                "mc4_bytes_mean": round(b0 / n, 2),
                "mc4_toa_ms_mean": round(t0 / n * 1000, 1),
            }
        big = {r: v for r, v in self.hey_hop.items() if v[0] >= 50}
        w = sum(v[0] for v in big.values())
        xm = sum(r * v[0] for r, v in big.items()) / w if w else 0.0

        def slope(col: int) -> float:
            ym = sum(v[col] for v in big.values()) / w if w else 0.0
            num = sum((r - xm) * (v[col] - ym * v[0]) for r, v in big.items())
            den = sum(v[0] * (r - xm) ** 2 for r, v in big.items())
            return num / den if den else 0.0

        return {
            "by_relay_count": rows,
            "fit_relay_counts_with_50_or_more_events": sorted(big),
            "growth_per_relay_v5_bytes": round(slope(1), 2),
            "growth_per_relay_v5_toa_ms": round(slope(2) * 1000, 1),
            "growth_per_relay_mc4_bytes": round(slope(3), 2),
            "growth_per_relay_mc4_toa_ms": round(slope(4) * 1000, 1),
            "v5_bits_per_relay_by_layout": {"hash": 16, "report_with_count": 22, "report_without": 15},
            "note": "weighted least squares of the per-relay-count mean over heard HEY events",
        }

    def observe_ack(self, f: Frame, ts: float | None, stream: int) -> None:
        self.ack_events += 1
        self.ack_ids.add(f.acked_id)
        if ts is None:
            return
        self.ack_with_ts += 1
        for w, buckets in self.ack_buckets.items():
            buckets.setdefault((stream, f.acked_id >> S.ID_BITS, int(ts // w)), set()).add(f.acked_id)

    # -------------------------------------------------------------- summaries

    def call_summary(self) -> dict:
        calls = self.call_occ
        occ = sum(calls.values())
        base_len: Counter[int] = Counter()
        base_len_set: Counter[int] = Counter()
        reasons: Counter[str] = Counter()
        reasons_set: Counter[str] = Counter()
        ssid: Counter[str] = Counter()
        chars: Counter[str] = Counter()
        for c, n in calls.items():
            base, _, sfx = c.partition("-")
            base_len[len(base)] += n
            base_len_set[len(base)] += 1
            r = S.call_escape_reason(c)
            if r:
                reasons[r] += n
                reasons_set[r] += 1
            ssid["none" if not sfx else "leading_zero" if sfx != str(int(sfx)) else "plain"] += n
            for ch in base:
                chars["digit" if ch.isdigit() else "upper" if ch.isupper() else "lower"] += n
        ssids = [int(c.partition("-")[2]) for c in calls if "-" in c and c.partition("-")[2].isdigit()]
        esc = sum(reasons.values())
        return {
            "distinct_calls": len(calls),
            "occurrences": occ,
            "base_call_length_occurrences": {str(k): v for k, v in sorted(base_len.items())},
            "base_call_length_distinct": {str(k): v for k, v in sorted(base_len_set.items())},
            "ssid_form_occurrences": dict(ssid),
            "ssid_max": max(ssids) if ssids else 0,
            "char_class_share": {k: _share(v, sum(chars.values())) for k, v in chars.items()},
            "b37_6_ssid7_escape_share_occurrences": _share(esc, occ),
            "b37_6_ssid7_escape_share_distinct": _share(sum(reasons_set.values()), len(calls)),
            "escape_reason_occurrences": dict(reasons),
            "escape_reason_distinct": dict(reasons_set),
            "bits": {
                "ascii_mean": round(sum((len(c) + 1) * 8 * n for c, n in calls.items()) / occ, 1),
                "b37_ssid7_packed": 40,
                "b37_ssid7_mean_with_escape": round(
                    40 + sum(n * (len(c) * 8 + 5 - 32 - 7) for c, n in calls.items()
                             if S.call_escape_reason(c)) / occ, 1),
            },
        }

    def id_summary(self) -> dict:
        multi = sum(1 for s in self.id_node_origins.values() if len(s) > 1)
        return {
            "events": self.id_events,
            "counter_over_999_share": _share(self.id_wide, self.id_events),
            "bits_in_frame": {"counter": 10, "retry_bits_10_11": 2, "wide_escape_total": 33},
            "origins": len(self.id_node_origins),
            "origins_with_more_than_one_node_part": multi,
            "node_part_differs_from_first_seen_share": {
                g: _share(self.id_node_miss[g], self.id_node_events[g]) for g in ("ctrl", "other")
            },
        }

    def trailer_summary(self) -> dict:
        n = max(self.trailer_events, 1)
        top = self.mod_hist.most_common(1)
        hp: dict[str, dict[str, float]] = {}
        by_kind: dict[str, Counter[int]] = {}
        for (k, v), c in self.hop_plus_relays.items():
            by_kind.setdefault(k, Counter())[v] += c
        for k, c in by_kind.items():
            tot = sum(c.values())
            hp[k] = {
                "modal_sum": c.most_common(1)[0][0],
                "modal_sum_share": _share(c.most_common(1)[0][1], tot),
            }
        return {
            "events": self.trailer_events,
            "hw_fw_sub_equals_first_seen_of_origin": _share(self.trailer_same, n),
            "lasthw_equals_0x80_or_hw_share": _share(self.lasthw_self, n),
            "by_path": {
                g: {
                    k: _share(self.trailer_split[(g, k)], self.trailer_split[(g, "n")])
                    for k in ("hw_same", "hw_fw_sub_same", "lasthw_is_sender")
                }
                for g in ("direct", "relayed")
            },
            "mod_modal_share": _share(top[0][1], n) if top else 0.0,
            "distinct_mod_values": len(self.mod_hist),
            "hop_plus_relays_modal_per_kind": hp,
            "ack_level_not_1_share": _share(
                sum(v for k, v in self.ack_level.items() if k != 1), sum(self.ack_level.values())
            ),
        }

    def path_summary(self) -> dict:
        calls = list(self.call_occ)
        n = len(calls)
        out: dict = {
            "relay_count_hist": {str(k): v for k, v in sorted(self.relay_hist.items())},
            "relay_count_summary": hist_summary(self.relay_hist),
            "distinct_call_set": n,
        }
        for bits in (8, 16):
            h = {c: S.call_hash(c, bits) for c in calls}
            cnt = Counter(h.values())
            colliding = sum(1 for c in calls if cnt[h[c]] > 1)
            pairs = sum(v * (v - 1) // 2 for v in cnt.values())
            expected_pairs = n * (n - 1) / 2 / 2**bits
            in_path = 0
            false_other = 0.0
            multi_events = 0
            for path, w in self.path_tuples.items():
                uniq = set(path)
                if len(path) < 2:
                    continue
                multi_events += w
                hs = {h[c] for c in uniq}
                if len(hs) < len(uniq):
                    in_path += w
                match = sum(cnt[x] for x in hs) - len(uniq)
                false_other += w * match / max(n - len(uniq), 1)
            out[f"h{bits}"] = {
                "calls_sharing_a_hash_share": _share(colliding, n),
                "colliding_pairs": pairs,
                "expected_pairs_birthday": round(expected_pairs, 2),
                "path_events_with_two_calls_same_hash_share": _share(in_path, multi_events),
                "false_loop_hit_probability_other_relay": round(false_other / multi_events, 5)
                if multi_events
                else 0.0,
            }
        return out

    def pos_summary(self, v4_hist: Counter[int]) -> dict:
        n = max(self.pos_parsed, 1)
        prev = max(self.pos_with_prev, 1)
        bm = self.pos_bitmaps
        tot = sum(bm.values())
        cover = {}
        for k in (1, 5, 20, 50):
            cover[str(k)] = _share(sum(v for _, v in bm.most_common(k)), tot)
        d_sum = {"same": 0, "small": 0, "full": 0}
        saved_toa = 0.0
        base_toa = 0.0
        for length, saved in self.pos_delta_len:
            base_toa += toa_for(length)
            if saved > 0:
                d_sum["same" if saved > 40 else "small"] += 1
            else:
                d_sum["full"] += 1
            new_len = max(math.ceil((8 * length - saved) / 8), 1)
            saved_toa += toa_for(length) - toa_for(new_len)
        nd = max(len(self.pos_delta_len), 1)
        bsum = max(self.pos_bits_sum["n"], 1)
        return {
            "distinct_messages": self.pos_n,
            "typed_parse_and_render_ok_share": _share(self.pos_parsed, self.pos_n),
            "mean_abs_latitude_deg": round(self.pos_lat_abs / n, 2),
            "default_symbol_share": _share(self.pos_sym_default, n),
            "comment_text_bytes_mean": round(self.pos_comment_bytes / n, 2),
            "field_presence_share": {k: _share(v, n) for k, v in self.pos_field_presence.items()},
            "bitmap_distinct_combinations": len(bm),
            "bitmap_top_k_coverage": cover,
            "bitmap_entropy_bits": round(_entropy(bm), 2),
            "v4_bits_mean": {k: round(v / bsum, 1) for k, v in self.pos_bits_sum.items() if k != "n"},
            "quantization_error_m": {
                k: {"max": round(v[0], 2), "mean": round(v[1] / max(v[2], 1), 2)}
                for k, v in self.pos_err_m.items()
            },
            "delta_vs_previous_beacon": {
                "pos_with_previous_beacon_of_same_sender_share": _share(self.pos_with_prev, self.pos_n),
                "identical_payload_share_of_those": _share(self.pos_same_payload, prev),
                "identical_position_share_of_those": _share(self.pos_dist["identical_position"], prev),
                "within_5m_share_of_those": _share(self.pos_dist["within_5m"], prev),
                "within_25m_share_of_those": _share(self.pos_dist["within_25m"], prev),
                "within_100m_share_of_those": _share(self.pos_dist["within_100m"], prev),
                "estimate_modes_same_small_full": {k: _share(v, nd) for k, v in d_sum.items()},
                "estimate_airtime_saving_vs_v4_pct": round(100 * saved_toa / base_toa, 1)
                if base_toa
                else 0.0,
                "note": "optimistic: every beacon has an anchor, no loss, file order",
            },
        }

    def hey_summary(self) -> dict:
        return {
            "frames": self.hey_n,
            "typed_report_share": _share(self.hey_binary, self.hey_n),
            "with_neighbour_count_R_n_share": _share(self.hey_with_n, self.hey_binary),
            "reports_per_frame_mean": round(self.hey_reports / max(self.hey_binary, 1), 2),
            "reports_equal_relay_count_share": _share(
                self.hey_reports_eq_relays, self.hey_binary
            ),
        }

    def ack_summary(self, ack_len: int, ack_toa: float) -> dict:
        out: dict = {
            "ack_events": self.ack_events,
            "distinct_acked_ids": len(self.ack_ids),
            "events_per_acked_id": round(self.ack_events / max(len(self.ack_ids), 1), 2),
            "events_with_timestamp_share": _share(self.ack_with_ts, self.ack_events),
            "note": "events count every capture stream that heard the ack; windows count "
            "distinct acked ids per originator node part and window",
        }
        for w, buckets in self.ack_buckets.items():
            ks = [len(v) for v in buckets.values()]
            ids = sum(ks)
            agg_toa = 0.0
            for k in ks:
                left = k
                while left:
                    take = min(left, 15)
                    # type 8, hop 3, originator hash 16, count 4, then 12 bit counter per id;
                    # a lone id (or any chunk the single acks would beat) goes as single ack
                    agg_toa += min(
                        toa_for(math.ceil((8 + 3 + 16 + 4 + 12 * take) / 8)), take * ack_toa
                    )
                    left -= take
            single = ids * ack_toa
            out[f"window_{w}s"] = {
                "buckets_originator_x_window": len(ks),
                "acks_per_bucket_mean": round(ids / max(len(ks), 1), 2),
                "buckets_with_2_or_more_share": _share(sum(1 for k in ks if k >= 2), len(ks)),
                "ack_airtime_saving_vs_v5_single_pct": round(100 * (1 - agg_toa / single), 1)
                if single
                else 0.0,
                "frames_saved_share": _share(ids - len(ks), ids),
            }
        out["v5_single_ack_bytes"] = ack_len
        return out


def run(
    paths: list[Path], quiet: bool = False, limit: int = 0, models_dir: Path | None = DEFAULT_MODELS
) -> dict:
    sources = discover(paths)
    progress = None if quiet else (lambda msg: print(msg, file=sys.stderr, flush=True))
    configs: list[tuple[S.Config, tuple[str, ...] | None]] = [(c, None) for c in S.VARIANTS]
    configs += list(EXTRA)
    models = load_text_models(models_dir) if models_dir else None
    node_calls: dict[int, str] = {}  # node part of a message id -> originator call (ack identity)
    node_votes: dict[int, Counter[str]] = {}
    codecs = [(c, S.Codec(c, node_calls=node_calls), kinds) for c, kinds in configs]
    if models:
        configs.append((S.V6, None))
        codecs.append((S.V6, S.Codec(S.V6, models, node_calls), None))
    scores: dict[tuple[str, str, str], Score] = {}

    def score(cfg: str, kind: str, pop: str) -> Score:
        return scores.setdefault((cfg, kind, pop), Score())

    tallies = {c.name: Counter() for c, _ in configs}
    passthrough = {c.name: Counter() for c, _ in configs}
    fails = {c.name: Counter() for c, _ in configs}
    checked = {c.name: 0 for c, _ in configs}
    fail_fields = {c.name: Counter() for c, _ in configs}
    seen: set[tuple[str, int, str]] = set()
    an = Analysis()
    codec_v4 = next(cd for c, cd, _ in codecs if c.name == "V4")
    codec_v5 = next(cd for c, cd, _ in codecs if c.name == "V5")
    frames = 0
    kind_events: Counter[str] = Counter()
    q5_frames: list[tuple[bytes, int]] = []  # (V5 bytes, hash of the expected decode)
    deferred_acks: list[tuple[Frame, bool]] = []  # (ack, first heard)

    def encode_all(f: Frame, pops: tuple[str, ...], test: bool) -> int:
        """Encode `f` with every config, check the round trip, score it. Returns the V4 length."""
        v4_len = 0
        for cfg, codec, kinds in codecs:
            if kinds is not None and f.kind not in kinds:
                continue
            if cfg.text_codec and not test:
                continue
            name = cfg.name
            try:
                data, text = codec.encode(f, tallies[name])
            except S.Unrepresentable as exc:
                passthrough[name][str(exc)] += 1
                data, text = None, f.payload_bytes
                length = f.length + 1
            else:
                length = f.length if data is None else len(data)
                if data is None:
                    text = 0
                    passthrough[name]["unchanged_ack"] += 1
            if data is not None:
                checked[name] += 1
                try:
                    dec = codec.decode(data)
                    exp = codec.expected(f)
                except S.Mc5Error as exc:
                    fails[name][f.kind] += 1
                    fail_fields[name][f"error:{exc}"] += 1
                else:
                    if dec != exp:
                        fails[name][f.kind] += 1
                        for fld in dec.__dataclass_fields__:
                            if getattr(dec, fld) != getattr(exp, fld):
                                fail_fields[name][fld] += 1
                    if name == "V5":
                        q5_frames.append((data, hash(repr(exp))))
            for pop in pops:
                if cfg.text_codec and pop not in TEST_POPS:
                    continue
                score(name, f.kind, pop).add(length, text)
            if name == "V4":
                v4_len = length
            if name == "V5" and f.kind == KIND_HEY:
                an.observe_hey_length(f, length)
        return v4_len

    for stream, _src, _res, f, ts, _dated in iter_corpus(sources, progress):
        if f.kind in SKIP_KINDS:
            continue
        an.observe_any(f)
        if f.direction != DIR_MH:
            continue
        frames += 1
        if limit and frames > limit:
            break
        key = (f.origin, f.msg_id, f.ftype)
        distinct = key not in seen
        seen.add(key)
        kind_events[f.kind] += 1
        an.observe_event(f)
        if f.kind == KIND_ACK:
            an.observe_ack(f, ts, stream)
            # the ack names its originator only by the node part of the acked id: split, score
            # and encode it after the pass, when the node part -> call table is complete
            deferred_acks.append((f, distinct))
            continue
        pops, test = populations(f, distinct, is_test_sender(f))
        for pop in pops:
            score("V0", f.kind, pop).add(f.length, f.payload_bytes)
        if f.kind == KIND_HEY:
            an.observe_hey(f, codec_v5)
        if f.kind != KIND_CTRL:
            node_votes.setdefault(f.msg_id >> S.ID_BITS, Counter())[f.origin] += 1
        v4_len = encode_all(f, pops, test)
        if distinct and f.kind == KIND_POS:
            an.observe_pos(f, v4_len, codec_v4)

    node_calls.update({n: c.most_common(1)[0][0] for n, c in node_votes.items()})
    for f, distinct in deferred_acks:
        pops, test = populations(f, distinct, is_test_sender(f, node_calls))
        for pop in pops:
            score("V0", f.kind, pop).add(f.length, f.payload_bytes)
        encode_all(f, pops, test)

    extra = {
        "ack_identity": ack_identity(an.ack_ids, node_votes, codec_v5),
        "q5_stateless": q5_check(q5_frames),
    }
    return summarize(scores, an, tallies, passthrough, fails, checked, fail_fields, kind_events,
                     configs, extra)


def populations(f: Frame, distinct: bool, test: bool) -> tuple[tuple[str, ...], bool]:
    """Population names a heard frame is scored in, and whether it is a test-sender frame."""
    pops = ("heard_events", "distinct") if distinct else ("heard_events",)
    if test:
        pops = (*pops, *(TEST_POPS if distinct else TEST_POPS[:1]))
    return pops, test


def ack_identity(
    acked_ids: set[int], node_votes: dict[int, Counter[str]], codec: S.Codec
) -> dict:
    """How well the 12 bit counter alone and counter plus originator hash tell acks apart.

    Over the distinct acked ids of the corpus: an id is "confusable" when another acked id from a
    different originator node part has the same key, so a node waiting for the one would take the
    other for its own ack.
    """
    ids = [a for a in acked_ids if (a & 0x3FF) <= S.COUNTER_MAX]
    old: dict[int, set[int]] = {}
    new: dict[tuple[int, int], set[int]] = {}
    for a in ids:
        old.setdefault(a & 0xFFF, set()).add(a >> S.ID_BITS)
        new.setdefault((codec.ack_orig_hash(a), a & 0xFFF), set()).add(a >> S.ID_BITS)
    nodes = {a >> S.ID_BITS for a in ids}
    return {
        "distinct_acked_ids_narrow_form": len(ids),
        "distinct_originator_node_parts": len(nodes),
        "counter_12_bit_only_confusable_share": _share(
            sum(1 for a in ids if len(old[a & 0xFFF]) > 1), len(ids)
        ),
        "counter_plus_originator_hash_confusable_share": _share(
            sum(1 for a in ids if len(new[(codec.ack_orig_hash(a), a & 0xFFF)]) > 1), len(ids)
        ),
        "node_part_without_known_originator_share": _share(
            sum(1 for n in nodes if n not in node_votes), len(nodes)
        ),
        "node_part_with_more_than_one_originator_share": _share(
            sum(1 for n in nodes if len(node_votes.get(n, ())) > 1), len(nodes)
        ),
        "note": "originator call of an ack = most frequent originator of non-control frames with "
        "the same node part in this run; unknown node parts hash a stand-in string",
    }


def q5_check(frames: list[tuple[bytes, int]]) -> dict:
    """Criterion Q5: every V5 frame decodes alone, in random order, with 30% of frames dropped.

    Decoded once through a fresh decoder per frame (no shared state at all) and once through one
    shared decoder in the shuffled order; both must reproduce the projection of the original.
    """
    rng = random.Random(Q5_SEED)
    order = list(range(len(frames)))
    rng.shuffle(order)
    kept = [i for i in order if rng.random() >= Q5_DROP]
    shared = S.Codec(S.V5)
    fresh_fail = shared_fail = 0
    for i in kept:
        data, want = frames[i]
        if hash(repr(S.Codec(S.V5).decode(data))) != want:
            fresh_fail += 1
        if hash(repr(shared.decode(data))) != want:
            shared_fail += 1
    return {
        "variant": "V5",
        "frames_encoded": len(frames),
        "frames_kept_after_dropping": len(kept),
        "dropped_share": _share(len(frames) - len(kept), len(frames)),
        "seed": Q5_SEED,
        "order": "random shuffle",
        "failures_fresh_decoder_per_frame": fresh_fail,
        "failures_shared_decoder": shared_fail,
    }


def summarize(
    scores: dict[tuple[str, str, str], Score],
    an: Analysis,
    tallies: dict[str, Counter],
    passthrough: dict[str, Counter],
    fails: dict[str, Counter],
    checked: dict[str, int],
    fail_fields: dict[str, Counter],
    kind_events: Counter,
    configs: list[tuple[S.Config, tuple[str, ...] | None]],
    extra: dict | None = None,
) -> dict:
    names = ["V0"] + [c.name for c, _ in configs]
    result: dict = {
        "meta": {
            "population": "heard frames (MH events) and distinct messages (first heard frame "
            "per origin, msg id, type)",
            "airtime": f"SF{MC_SF} BW{MC_BW_HZ // 1000} CR4/6 preamble {MC_PREAMBLE}, explicit "
            "header, CRC on; CR 4/5 columns give MC5 at CR 4/5 against MC4 at CR 4/6",
            "symbols": "all symbols on air including preamble (ToA / symbol time)",
            "transition_ratio": "(MC4 airtime + MC5 airtime) / MC4 airtime",
            "variants": {c.name: c.__dict__ for c, _ in configs},
            "heard_event_counts": dict(kind_events),
        },
        "populations": {},
    }
    pos_only = {c.name for c, kinds in configs if kinds is not None}
    for pop in ("heard_events", "distinct", *TEST_POPS):
        kinds_out: dict = {}
        base_all = Score()
        for k in KINDS:
            s0 = scores.get(("V0", k, pop))
            if s0 is not None:
                base_all.hist.update(s0.hist)
                base_all.text += s0.text
        for kind in (*KINDS, "ALL"):
            row: dict = {}
            for nm in names:
                if kind == "ALL":
                    if nm in pos_only:
                        continue
                    sc = Score()
                    for k in KINDS:
                        s = scores.get((nm, k, pop))
                        if s is not None:
                            sc.hist.update(s.hist)
                            sc.text += s.text
                    if not sc.hist:
                        continue
                    base = base_all
                else:
                    sc = scores.get((nm, kind, pop))
                    if sc is None:
                        continue
                    base = scores.get(("V0", kind, pop)) or Score()
                row[nm] = _score_row(sc, base)
            kinds_out[kind] = row
        result["populations"][pop] = kinds_out
    result["roundtrip"] = {
        nm: {
            "frames_checked": checked[nm],
            "failures": sum(fails[nm].values()),
            "failures_by_kind": dict(fails[nm]),
            "failing_fields": dict(fail_fields[nm]),
            "passthrough_or_unchanged": dict(passthrough[nm]),
            "escape_and_fallback_counters": dict(tallies[nm]),
        }
        for nm in names[1:]
    }
    v5_hist = scores.get(("V4", KIND_POS, "distinct"))
    result["callsigns"] = an.call_summary()
    result["msg_id"] = an.id_summary()
    result["trailer_fields"] = an.trailer_summary()
    result["path"] = an.path_summary()
    result["pos"] = an.pos_summary(v5_hist.hist if v5_hist else Counter())
    result["hey"] = an.hey_summary()
    v5_ack = scores.get(("V5", KIND_ACK, "heard_events"))
    ack_len = v5_ack.hist.most_common(1)[0][0] if v5_ack and v5_ack.hist else 5
    result["ack_aggregation"] = an.ack_summary(ack_len, toa_for(ack_len))
    result["ack_single"] = {
        "v5_bytes": ack_len,
        "v5_toa_ms": round(toa_for(ack_len) * 1000, 1),
        "toa_ms_at_3_bytes_without_originator": round(toa_for(3) * 1000, 1),
        "toa_ms_at_6_bytes_wide_form": round(toa_for(6) * 1000, 1),
    }
    result["hey_hop_growth"] = an.hey_hop_summary()
    result["V6_reweighted"] = v6_reweighted(scores, result["populations"])
    result["deltas_vs_v5"] = {
        pop: {
            "V5-keepmod": _delta(result["populations"][pop]["ALL"], "V5-keepmod"),
            "V5-nodev": _delta(result["populations"][pop]["ALL"], "V5-nodev"),
        }
        for pop in ("heard_events", "distinct")
    }
    result.update(extra or {})
    result["position_resolution"] = {
        f"{bl}/{bo}": {
            "total_bits": bl + bo,
            "lat_step_m": round(S.quant_step_m(bl, 180.0), 2),
            "lon_step_m_equator": round(S.quant_step_m(bo, 360.0), 2),
        }
        for bl, bo in (S.POS_GRID_BITS, S.POS_Q22_BITS, S.POS_Q24_BITS)
    }
    result["position_resolution"]["note"] = (
        "21/22 is the 0.01 arc minute grid of MC4 itself (18.5 m): lossless. 22/23 and 24/25 "
        "only matter once the GPS source is finer than MC4 prints."
    )
    return result


def _delta(rows: dict, name: str) -> dict:
    """Variant `name` minus V5 on the ALL row (positive = costs more)."""
    a, b = rows.get(name), rows.get("V5")
    if not a or not b:
        return {}
    return {
        "mean_bytes": round(a["mean_bytes"] - b["mean_bytes"], 2),
        "mean_toa_ms": round(a["mean_toa_ms"] - b["mean_toa_ms"], 1),
        "airtime_saved_points": round(a["saving_toa_pct"] - b["saving_toa_pct"], 1),
        "bytes_saved_points": round(a["saving_bytes_pct"] - b["saving_bytes_pct"], 1),
        "transition_ratio": round(a["transition_ratio"] - b["transition_ratio"], 3),
    }


def v6_reweighted(scores: dict[tuple[str, str, str], Score], pops: dict) -> dict:
    """V6 on the full-corpus heard-event mix.

    V6 only runs on the test senders, whose kind mix differs from the corpus. Per kind, the V6/V5
    ratio measured on the test subset (bytes, airtime at CR 4/6 and 4/5) is applied to the
    full-corpus V5 total of that kind; the kinds are summed with the full-corpus weights. A kind
    with fewer than MIN_TEST_EVENTS test events keeps ratio 1.0 (= V5).
    """
    full, test = "heard_events", "heard_events_test_senders"
    if not any(key[0] == "V6" for key in scores):
        return {}
    tot = {"n": 0, "b0": 0, "t60": 0.0, "b": 0.0, "t6": 0.0, "t5": 0.0}
    per_kind: dict = {}
    for k in KINDS:
        s0, s5 = scores.get(("V0", k, full)), scores.get(("V5", k, full))
        if s0 is None or s5 is None:
            continue
        n, b5, t65, t55 = s5.totals()
        _, b0, t60, _ = s0.totals()
        v5t, v6t = scores.get(("V5", k, test)), scores.get(("V6", k, test))
        n_test = sum(v6t.hist.values()) if v6t else 0
        r_b = r_6 = r_5 = 1.0
        source = "1.0 (V5), fewer than %d test events" % MIN_TEST_EVENTS
        if v5t and v6t and n_test >= MIN_TEST_EVENTS:
            _, bt5, tt65, tt55 = v5t.totals()
            _, bt6, tt66, tt56 = v6t.totals()
            r_b, r_6, r_5 = bt6 / bt5, tt66 / tt65, tt56 / tt55
            source = "test-sender subset"
        per_kind[k] = {
            "heard_events_full_corpus": n,
            "heard_events_test_senders": n_test,
            "ratio_v6_over_v5_bytes": round(r_b, 4),
            "ratio_v6_over_v5_airtime_cr46": round(r_6, 4),
            "ratio_v6_over_v5_airtime_cr45": round(r_5, 4),
            "ratio_source": source,
        }
        tot["n"] += n
        tot["b0"] += b0
        tot["t60"] += t60
        tot["b"] += b5 * r_b
        tot["t6"] += t65 * r_6
        tot["t5"] += t55 * r_5
    n = max(tot["n"], 1)
    t60 = tot["t60"] or 1.0
    return {
        "method": "full-corpus V5 per kind x V6/V5 ratio measured on the test-sender subset, "
        "summed with full-corpus kind weights",
        "min_test_events": MIN_TEST_EVENTS,
        "per_kind": per_kind,
        "ALL": {
            "events": tot["n"],
            "mean_bytes": round(tot["b"] / n, 2),
            "mean_toa_ms": round(tot["t6"] / n * 1000, 1),
            "mean_toa_ms_cr45": round(tot["t5"] / n * 1000, 1),
            "saving_bytes_pct": round(100 * (1 - tot["b"] / tot["b0"]), 1),
            "saving_toa_pct": round(100 * (1 - tot["t6"] / t60), 1),
            "saving_toa_pct_cr45": round(100 * (1 - tot["t5"] / t60), 1),
            "post_transition_ratio": round(tot["t6"] / t60, 3),
            "post_transition_ratio_cr45": round(tot["t5"] / t60, 3),
            "transition_ratio": round((t60 + tot["t6"]) / t60, 3),
            "transition_ratio_cr45": round((t60 + tot["t5"]) / t60, 3),
        },
        "V5_full_corpus_reference": {
            key: pops[full]["ALL"]["V5"][key]
            for key in (
                "mean_bytes", "mean_toa_ms", "mean_toa_ms_cr45", "saving_bytes_pct",
                "saving_toa_pct", "saving_toa_pct_cr45", "post_transition_ratio",
                "post_transition_ratio_cr45", "transition_ratio", "transition_ratio_cr45",
            )
        },  # fmt: skip
    }


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="run_structure", description=__doc__)
    ap.add_argument("paths", nargs="*", type=Path, help="log files or folders (default: logs/, ~/meshlog)")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--models", type=Path, default=DEFAULT_MODELS, help="trained text models (V6)")
    ap.add_argument("--limit", type=int, default=0, help="stop after N heard frames (testing)")
    args = ap.parse_args(argv)
    paths = args.paths or default_roots()
    if not paths:
        ap.error("no log folders found")
    summary = run(paths, args.quiet, args.limit, args.models)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(summary, indent=1, sort_keys=False) + "\n")
    fails = sum(v["failures"] for v in summary["roundtrip"].values())
    q5 = summary["q5_stateless"]
    q5_fails = q5["failures_fresh_decoder_per_frame"] + q5["failures_shared_decoder"]
    print(f"wrote {args.out}; round-trip failures: {fails}; Q5 failures: {q5_fails}")
    if summary["V6_reweighted"]:
        print("V6 reweighted:", json.dumps(summary["V6_reweighted"]["ALL"]))
    for nm, row in summary["populations"]["heard_events"]["ALL"].items():
        print(
            f"{nm:9s} mean {row['mean_bytes']:6.1f} B  toa {row['mean_toa_ms']:7.1f} ms  "
            f"save bytes {row['saving_bytes_pct']:5.1f}%  airtime {row['saving_toa_pct']:5.1f}%  "
            f"transition {row['transition_ratio']:.3f}"
        )
    for nm, row in summary["populations"]["heard_events_test_senders"]["ALL"].items():
        print(
            f"test senders {nm:9s} mean {row['mean_bytes']:6.1f} B  toa {row['mean_toa_ms']:7.1f} ms  "
            f"save bytes {row['saving_bytes_pct']:5.1f}%  airtime {row['saving_toa_pct']:5.1f}%  "
            f"transition {row['transition_ratio']:.3f}  post {row['post_transition_ratio']:.3f}"
        )
    return 0 if fails == 0 and q5_fails == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
