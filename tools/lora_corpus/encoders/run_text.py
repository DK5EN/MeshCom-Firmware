"""Experiment 05b driver: measure short-text compression on the frame corpus.

    uv run --with unishox2-py3 --with zstandard python -I tools/lora_corpus/encoders/run_text.py \
        [--smaz-lib /tmp/lorabytes-scratch/libsmaz.dylib] [--out tools/lora_corpus/out/text_summary.json]

Trained tables are derived from other operators' messages; they go to --models-dir (default
/tmp/lorabytes-scratch/models) and never into the repository. The JSON summary holds aggregates only.
"""

from __future__ import annotations

import argparse
import json
import pickle
import re
import sys
import zlib
from collections import defaultdict
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent.parent
sys.path.insert(0, str(TOOLS))

from lora_corpus import parse, stats, toa  # noqa: E402
from lora_corpus.cli import default_roots  # noqa: E402
from lora_corpus.corpus import discover, iter_corpus  # noqa: E402
from lora_corpus.encoders import text as T  # noqa: E402

SCRATCH = Path("/tmp/lorabytes-scratch")
DEFAULT_OUT = HERE.parent / "out" / "text_summary.json"
T_SYM_S = (2**toa.MC_SF) / toa.MC_BW_HZ
DOMAINS = ("chat", "chat_core", "pos_comment", "ctrl")
HEADERS = (0, 10, 20)  # bytes of frame overhead assumed around the payload in the airtime view
_ACKREQ_RE = re.compile(rb"\{\d{2,3}$")


@dataclass(slots=True)
class Msg:
    domain: str
    sender: str
    day: int | None
    frame_len: int
    data: bytes


def collect(roots: list[Path], quiet: bool) -> list[Msg]:
    """Distinct messages per (origin, msg_id, kind), as bytes of the text part."""
    seen: set[tuple[str, int, str]] = set()
    out: list[Msg] = []
    progress = None if quiet else (lambda m: print(m, file=sys.stderr, flush=True))
    for _i, _src, _res, f, ts, dated in iter_corpus(discover(roots), progress):
        if f.kind not in (parse.KIND_TXT, parse.KIND_CTRL, parse.KIND_POS):
            continue
        key = (f.origin, f.msg_id, f.kind)
        if key in seen:
            continue
        seen.add(key)
        day = int(ts // 86400) if dated and ts is not None else None
        raw = f.payload.encode("utf-8", "surrogateescape")
        if f.kind == parse.KIND_TXT:
            if raw:
                out.append(Msg("chat", f.origin, day, f.length, raw))
                core = _ACKREQ_RE.sub(b"", raw)
                if core:
                    out.append(Msg("chat_core", f.origin, day, f.length, core))
        elif f.kind == parse.KIND_CTRL:
            if raw:
                out.append(Msg("ctrl", f.origin, day, f.length, raw))
        else:
            m = stats.POS_HEAD_RE.match(f.payload)
            if m is None:
                continue
            rest = f.payload[m.end() :]
            t = stats.TAIL_START_RE.search(rest)
            comment = rest if t is None else rest[: t.start()]
            h = comment.rfind("#")
            atxt = comment if h < 0 else comment[:h]
            b = atxt.encode("utf-8", "surrogateescape")
            if b:
                out.append(Msg("pos_comment", f.origin, day, f.length, b))
    return out


def split_msgs(msgs: list[Msg], how: str) -> tuple[list[Msg], list[Msg]]:
    """Disjoint train/test: by day (every 4th distinct day is test) or by sender (crc of base call)."""
    if how == "day":
        dated = [m for m in msgs if m.day is not None]
        days = sorted({m.day for m in dated if m.day is not None})
        test_days = set(days[3::4])
        return [m for m in dated if m.day not in test_days], [m for m in dated if m.day in test_days]
    if how == "sender":
        def is_test(m: Msg) -> bool:
            return zlib.crc32(m.sender.split("-")[0].encode()) % 4 == 0

        return [m for m in msgs if not is_test(m)], [m for m in msgs if is_test(m)]
    raise ValueError(how)


@dataclass
class Acc:
    n: int = 0
    raw: int = 0
    pure: int = 0
    fb: int = 0
    chars: int = 0
    sum_save_fb: float = 0.0
    sum_save_pure: float = 0.0
    expand: int = 0
    fail: int = 0
    air: dict[str, list[float]] = field(default_factory=lambda: defaultdict(lambda: [0.0, 0.0, 0.0]))

    def add(self, n: int, pure: int, fb: int, chars: int) -> None:
        self.n += 1
        self.raw += n
        self.pure += pure
        self.fb += fb
        self.chars += chars
        self.sum_save_fb += 1 - fb / n
        self.sum_save_pure += 1 - pure / n
        self.expand += pure > n

    def js(self) -> dict[str, Any]:
        if not self.n:
            return {"n": 0}
        return {
            "n": self.n,
            "raw_bytes": self.raw,
            "pure_bytes": self.pure,
            "fb_bytes": self.fb,
            "saving_pct_mean_fb": round(100 * self.sum_save_fb / self.n, 2),
            "saving_pct_mean_pure": round(100 * self.sum_save_pure / self.n, 2),
            "saving_pct_bytes_fb": round(100 * (1 - self.fb / self.raw), 2),
            "expand_share_pct": round(100 * self.expand / self.n, 2),
            "bits_per_char_fb": round(8 * self.fb / max(self.chars, 1), 3),
            "roundtrip_fail": self.fail,
        }


@dataclass
class MethodResult:
    name: str
    table_bytes: int
    overall: Acc = field(default_factory=Acc)
    gt20: Acc = field(default_factory=Acc)
    buckets: dict[str, Acc] = field(default_factory=lambda: defaultdict(Acc))
    classes: dict[str, Acc] = field(default_factory=lambda: defaultdict(Acc))
    # airtime: key -> [ms before, ms after, messages saving at least one symbol step]
    air: dict[str, list[float]] = field(default_factory=lambda: defaultdict(lambda: [0.0, 0.0, 0.0]))
    transcoded: int = 0

    def js(self) -> dict[str, Any]:
        air = {}
        for k, (a, b, steps) in self.air.items():
            nmsg = max(self.overall.n, 1)
            air[k] = {
                "toa_saving_pct": round(100 * (1 - b / a), 2) if a else 0.0,
                "ms_saved_per_msg": round((a - b) / nmsg * 1000, 2),
                "symbols_saved_per_msg": round((a - b) / nmsg / T_SYM_S, 2),
                "share_msgs_saving_airtime_pct": round(100 * steps / nmsg, 2),
            }
        out: dict[str, Any] = {
            "table_bytes": self.table_bytes,
            "overall": self.overall.js(),
            "gt20_bytes": self.gt20.js(),
            "buckets": {k: self.buckets[k].js() for k, _, _ in T.BUCKETS if k in self.buckets},
            "classes": {k: v.js() for k, v in sorted(self.classes.items())},
            "airtime": air,
        }
        if self.transcoded:
            out["messages_needing_latin1_detour"] = self.transcoded
        return out


def evaluate(codec: Any, test: list[Msg], wrapper: T.StoredWrapper | None) -> MethodResult:
    res = MethodResult(codec.name, codec.table_bytes)
    for m in test:
        data = m.data
        n = len(data)
        failed = False
        try:
            if hasattr(codec, "roundtrip"):
                blob, back = codec.roundtrip(data)
            else:
                blob = codec.encode(data)
                back = codec.decode(blob)
            failed = back != data
            if wrapper is not None:
                wb = wrapper.encode(data)
                failed = failed or wrapper.decode(wb) != data or len(wb) > n + 1
        except Exception as exc:  # recorded as a round trip failure, shown in the count
            print(f"round trip error {codec.name}: {type(exc).__name__}", file=sys.stderr)
            failed = True
            blob = data
        pure = len(blob)
        fb = min(pure, n)
        chars = T.char_count(data)
        cls = T.classify(data)
        for acc in (res.overall, res.buckets[T.bucket_of(n)], res.classes[cls]):
            acc.add(n, pure, fb, chars)
            acc.fail += failed
        if n > 20:
            res.gt20.add(n, pure, fb, chars)
            res.gt20.fail += failed
        saved = n - fb
        lens = {"logged": (m.frame_len, max(m.frame_len - saved, 0))}
        for h in HEADERS:
            lens[f"header_{h}B"] = (h + n, h + fb)
        for k, (before, after) in lens.items():
            a = toa.toa_for(before)
            b = toa.toa_for(after)
            cell = res.air[k]
            cell[0] += a
            cell[1] += b
            cell[2] += b < a - 1e-9
    res.transcoded = getattr(codec, "transcoded", 0)
    if hasattr(codec, "transcoded"):
        codec.transcoded = 0
    return res


def run_domain(
    msgs: list[Msg], how: str, domain: str, smaz_lib: str | None, models_dir: Path | None
) -> dict[str, Any]:
    train_m, test_m = split_msgs([m for m in msgs if m.domain == domain], how)
    info: dict[str, Any] = {
        "train_msgs": len(train_m),
        "test_msgs": len(test_m),
        "train_bytes": sum(len(m.data) for m in train_m),
        "test_bytes": sum(len(m.data) for m in test_m),
    }
    if len(train_m) < 20 or len(test_m) < 5:
        info["skipped"] = "too few messages"
        return info
    train = [m.data for m in train_m]
    seen = set(train)
    info["test_payload_equal_to_train_pct"] = round(100 * sum(m.data in seen for m in test_m) / len(test_m), 2)
    methods: dict[str, Any] = {}
    novel_msgs = [m for m in test_m if m.data not in seen]
    info["test_msgs_novel_payload"] = len(novel_msgs)
    novel: dict[str, Any] = {}
    errors: dict[str, str] = {}

    def run(codec: Any, wrap: bool) -> None:
        w = T.StoredWrapper(codec) if wrap else None
        methods[codec.name] = evaluate(codec, test_m, w).js()
        if novel_msgs:
            r = evaluate(codec, novel_msgs, w).js()
            novel[codec.name] = {"overall": r["overall"], "gt20_bytes": r["gt20_bytes"]}
        print(f"  {how}/{domain}/{codec.name}: {methods[codec.name]['overall']['saving_pct_mean_fb']}%", file=sys.stderr)

    run(T.IdentityCodec(), False)
    try:
        run(T.Unishox2Codec(), False)
    except ImportError:
        errors["unishox2"] = "package not installed"
    if smaz_lib:
        run(T.SmazCodec(smaz_lib), False)
    else:
        errors["smaz"] = "no --smaz-lib"
    errors["shoco"] = "no python package or source available in this environment"
    try:
        for size in (1024, 4096, 16384):
            try:
                d = T.ZstdCodec.train_dict(train, size)
            except Exception as exc:
                errors[f"zstd_dict{size // 1024}k"] = f"{type(exc).__name__}: {exc}"
                continue
            run(T.ZstdCodec(f"zstd_dict{size // 1024}k_default", d, False), False)
            run(T.ZstdCodec(f"zstd_dict{size // 1024}k_minimal", d, True), False)
    except ImportError:
        errors["zstd"] = "package not installed"

    own: list[T.BitCodec] = [T.HuffTokenCodec.train("huffman_bytes", train)]
    own += [T.HuffTokenCodec.train(f"word{n}", train, n_words=n) for n in (256, 1024, 4096)]
    own += [T.CmCodec.train(f"cm_o2_{k}ctx", train, max_o2=k) for k in (0, 256, 1024, 4096)]
    for c in own:
        run(c, True)
        if models_dir is not None:
            models_dir.mkdir(parents=True, exist_ok=True)
            with open(models_dir / f"{how}-{domain}-{c.name}.pkl", "wb") as fh:
                pickle.dump(c, fh)
    info["methods"] = methods
    info["methods_novel_payloads_only"] = novel
    info["unavailable"] = errors
    return info


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("paths", nargs="*", type=Path)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--cache", type=Path, default=SCRATCH / "cache" / "text_msgs.pkl")
    ap.add_argument("--models-dir", type=Path, default=SCRATCH / "models")
    ap.add_argument("--smaz-lib", default=None, help="shared library built from smaz.c")
    ap.add_argument("--domains", default=",".join(DOMAINS))
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)

    if args.cache.exists():
        msgs = pickle.loads(args.cache.read_bytes())
    else:
        roots = args.paths or default_roots()
        if not roots:
            ap.error("no log folders found")
        msgs = collect(roots, args.quiet)
        args.cache.parent.mkdir(parents=True, exist_ok=True)
        args.cache.write_bytes(pickle.dumps(msgs))
    summary: dict[str, Any] = {
        "meta": {
            "messages": {d: sum(m.domain == d for m in msgs) for d in DOMAINS},
            "undated": {d: sum(m.domain == d and m.day is None for m in msgs) for d in DOMAINS},
            "split_day": "every 4th distinct day is test (undated messages excluded)",
            "split_sender": "crc32(base call) % 4 == 0 is test",
            "fallback_note": "fb sizes = min(pure, n): the stored flag is assumed to live in the MC5 header",
            "buckets": [b[0] for b in T.BUCKETS],
            "toa_profile": "SF11 BW250 CR4/6 preamble 8",
        },
        "splits": {},
    }
    for how in ("day", "sender"):
        summary["splits"][how] = {}
        for domain in args.domains.split(","):
            print(f"{how}/{domain}", file=sys.stderr)
            summary["splits"][how][domain] = run_domain(msgs, how, domain, args.smaz_lib, args.models_dir)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(summary, indent=1) + "\n", encoding="utf-8")
    print(f"wrote {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
