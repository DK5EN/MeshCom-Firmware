#!/usr/bin/env python3
"""Relay latency and DM ACK latency baseline (BULK-PR-01 N5, plan-relay-noise-hold-01 W5).

Two net consoles (single client each): a sender and a relay node. Both get `--loradebug on`
(restored to off at the end). The sender alternates a DM to the relay node (own node) and a
group-9999 text, one per --interval seconds (>= 10).

(a) relay latency: on the relay node `RING_WRITE ... src=rx_relay` opens a msg id, the matching
    `RING_TX_READ ... msg_id=<id> ... lat=<N>ms` gives the value (RELAYED frames only).
(b) ACK latency of the DM: host time from sending the console command to the sender's
    `[RETX] DM-ACK for retid:N stop retransmit msg-id:<id>` (id from the sender's NEW-TXT line);
    the extra `tx_to_ack_ms` counts from the sender's own `TX-LoRa` line.

Traffic: only `::{9999}` or `::{<relay call>}`; the relay call must be an own bench node.
Usage: relay_latency_bench.py --sender-host H --sender-call C --relay-host H --relay-call C
       --count N --out summary.json [--log raw.log] [--interval 30]
"""
from __future__ import annotations

import argparse
import json
import queue
import re
import statistics
import sys
import threading
import time
from pathlib import Path
from typing import Optional

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import mc_console  # noqa: E402
from meshlog_input import ClassicTranslator  # noqa: E402

OWN_CALLS = ("DK5EN-1", "DK5EN-14", "DK5EN-90", "DK5EN-92")
RELAY_WR_RE = re.compile(r"RING_WRITE slot=\d+ type=\w+ status=\w+ len=\d+ msg_id=([0-9A-F]{8}) queued=\S+ src=rx_relay")
TXREAD_RE = re.compile(r"RING_TX_READ slot=\d+ prio=\d+ type=\w+ status=\w+ len=\d+ msg_id=([0-9A-F]{8}) retry=(\d+) queued=\S+ lat=(\d+)ms")
NEWTXT_RE = re.compile(r"NEW-TXT\s+\d+ : x([0-9A-F]{8}) .*?\{(\d+)\}?")
TXLORA_RE = re.compile(r"TX-LoRa\s+\d+ : x([0-9A-F]{8}) ")
DMACK_RE = re.compile(r"\[RETX\] DM-ACK for retid:\d+ stop retransmit msg-id:([0-9A-F]{8})")


class Reader(threading.Thread):
    """Line-splits one console stream, stamps each line with host monotonic time.

    Queued per line: time, stream, the line as sent, the line in the old form (None without one).
    """

    def __init__(self, con: mc_console.Console, name: str,
                 out: "queue.Queue[tuple[float, str, str, str | None]]") -> None:
        super().__init__(daemon=True)
        self.con, self.name, self.out = con, name, out
        self.classic = ClassicTranslator()
        self.stop = False

    def run(self) -> None:
        buf = b""
        assert self.con.sock is not None
        while not self.stop:
            try:
                d = self.con.sock.recv(4096)
            except OSError:
                continue
            if not d:
                return
            buf += d
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode(errors="replace").rstrip("\r")
                self.out.put((time.monotonic(), self.name, text, self.classic.feed(text)))


def stats(vals: list[float]) -> dict:
    if not vals:
        return {"n": 0}
    s = sorted(vals)
    p90 = s[min(len(s) - 1, int(round(0.9 * (len(s) - 1))))]
    return {"n": len(s), "median": statistics.median(s), "p90": p90, "min": s[0], "max": s[-1]}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sender-host", required=True)
    ap.add_argument("--sender-call", required=True)
    ap.add_argument("--relay-host", required=True)
    ap.add_argument("--relay-call", required=True)
    ap.add_argument("--count", type=int, default=10, help="DM samples and group sends")
    ap.add_argument("--interval", type=float, default=30.0, help="seconds between test messages (>= 10)")
    ap.add_argument("--extra-wait", type=float, default=60.0, help="seconds to keep listening after the last send")
    ap.add_argument("--out", required=True)
    ap.add_argument("--log", default=None)
    a = ap.parse_args()
    if a.interval < 10 or a.relay_call not in OWN_CALLS or a.sender_call not in OWN_CALLS:
        ap.error("interval >= 10 s and both calls must be own bench nodes")
    log_path = Path(a.log) if a.log else Path(a.out).with_suffix(".log")
    log_path.parent.mkdir(parents=True, exist_ok=True)

    q: "queue.Queue[tuple[float, str, str, str | None]]" = queue.Queue()
    snd = mc_console.Console(a.sender_host, call=a.sender_call)
    rly = mc_console.Console(a.relay_host, call=a.relay_call)
    snd.connect()
    rly.connect()
    readers = [Reader(snd, "S", q), Reader(rly, "R", q)]
    for r in readers:
        r.start()

    relay_open: set[str] = set()
    relay_lat: list[dict] = []
    dm: dict[str, dict] = {}       # msg id -> record
    pending: Optional[dict] = None  # DM sent, id not yet seen
    group_sent = 0

    def drain(lf) -> None:
        nonlocal pending
        while True:
            try:
                t, who, raw, line = q.get_nowait()
            except queue.Empty:
                return
            lf.write(f"{t:.3f} {who} {raw}\n")
            if line is None:
                continue
            if who == "R":
                m = RELAY_WR_RE.search(line)
                if m:
                    relay_open.add(m.group(1))
                m = TXREAD_RE.search(line)
                if m and m.group(1) in relay_open:
                    relay_open.discard(m.group(1))
                    relay_lat.append({"msg_id": m.group(1), "retry": int(m.group(2)), "lat_ms": int(m.group(3))})
            else:
                m = NEWTXT_RE.search(line)
                if m and pending is not None and f">{a.relay_call}:" in line:
                    pending["id"] = m.group(1)
                    dm[m.group(1)] = pending
                    pending = None
                m = TXLORA_RE.search(line)
                if m and m.group(1) in dm and "tx_t" not in dm[m.group(1)]:
                    dm[m.group(1)]["tx_t"] = t
                m = DMACK_RE.search(line)
                if m and m.group(1) in dm and "ack_t" not in dm[m.group(1)]:
                    dm[m.group(1)]["ack_t"] = t

    def wait(lf, secs: float) -> None:
        end = time.monotonic() + secs
        while time.monotonic() < end:
            drain(lf)
            time.sleep(0.1)

    with log_path.open("w") as lf:
        try:
            snd.send("--loradebug on")
            rly.send("--loradebug on")
            wait(lf, 3)
            for i in range(a.count * 2):
                stamp = f"{i:06d}"
                if i % 2 == 0:
                    pending = {"send_t": time.monotonic()}
                    snd.send(f"::{{{a.relay_call}}}LAT {i // 2 + 1}/{a.count} {stamp}")
                else:
                    snd.send(f"::{{9999}}LAT grp {i // 2 + 1}/{a.count} {stamp}")
                    group_sent += 1
                wait(lf, a.interval)
            wait(lf, a.extra_wait)
        finally:
            for c in (snd, rly):
                try:
                    c.send("--loradebug off")
                except OSError as e:
                    print(f"WARN: could not restore loradebug off: {e}", file=sys.stderr)
            wait(lf, 2)
            for r in readers:
                r.stop = True
            snd.close()
            rly.close()

    ack_ms = [(r["ack_t"] - r["send_t"]) * 1000 for r in dm.values() if "ack_t" in r]
    tx_ack_ms = [(r["ack_t"] - r["tx_t"]) * 1000 for r in dm.values() if "ack_t" in r and "tx_t" in r]
    summary = {
        "sender": a.sender_call, "relay": a.relay_call, "dm_sent": a.count, "group_sent": group_sent,
        "relay_lat_ms": stats([float(r["lat_ms"]) for r in relay_lat]),
        "relay_samples": relay_lat,
        "dm_ack_ms": stats(ack_ms), "dm_tx_to_ack_ms": stats(tx_ack_ms),
        "dm_samples": [{"msg_id": k, **{kk: round(vv, 3) for kk, vv in v.items() if kk != "id"}} for k, v in dm.items()],
        "loradebug_restored": "off on both nodes",
    }
    Path(a.out).write_text(json.dumps(summary, indent=1) + "\n")
    print(json.dumps({k: summary[k] for k in ("relay_lat_ms", "dm_ack_ms", "dm_tx_to_ack_ms")}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
