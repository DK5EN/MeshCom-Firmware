#!/usr/bin/env python3
"""Bench test A of MC5-PIGGY-01: every MeshCom 4 send is followed by a MeshCom 5 copy; one node listens for MeshCom 5.

Senders write ``--count`` messages to group 9999 in turn through their web API. The listener is set to ``--listen 5``, all
other nodes stay on 4. A copy counts as received when the listener logs exactly the bytes the sender logged.

    mc5_piggyback.py --label A1 --listener DK5EN-14 --esp DK5EN-1=192.168.68.70 --esp DK5EN-14=192.168.68.77 \\
        --count 20 [--gap 30] [--copies off] [--rak-port /dev/cu.usbmodem1101 --rak-host 192.168.68.78]
    mc5_piggyback.py --analyse DIR
    mc5_piggyback.py --self-test

Safety: identity guard on every node first (own callsign, at most 2 dBm), text only to group 9999. ``--listen 4``,
``--mc5tx on`` and the previous ``--setlog`` and the gateway role (off during the run) are restored, also after an error.
Exit 0 = run done, 1 = refused or failed.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import time
from pathlib import Path

from syncword_ab import (
    _SETLOG,
    NODE_OF,
    RAK_CALL,
    Capture,
    NetCapture,
    SerialCapture,
    ask,
    load_logs,
    parse_rx,
    parse_tx,
    send_group,
)

_MC5_TX = re.compile(
    r"\[MC5\];tx;id;([0-9A-F]{8});len4;(\d+);len5;(\d+);wait;(\d+);hex;([0-9a-f]+)"
)
_MC5_RX = re.compile(
    r"\[MC5\];rx;id;([0-9A-F]{8});len;(\d+);rssi;(-?\d+);snr;(-?\d+);hex;([0-9a-f]+)"
)
_MC5_SKIP = re.compile(r"\[MC5\];skip;id;([0-9A-F]{8});why;(\w+)")

Logs = dict[str, list[tuple[float, str]]]


def analyse_logs(
    logs: Logs, windows: dict[str, tuple[float, float]], listener: str
) -> list[dict[str, object]]:
    """One row per sender: own messages sent, copies sent, copies received byte for byte, MeshCom 4 delivery."""
    ears = [c for c in listener.split(",") if c in logs]
    heard = {c: {m[5] for _, ln in logs[c] if (m := _MC5_RX.search(ln))} for c in ears}
    rows: list[dict[str, object]] = []
    for snd, (t0, t1) in windows.items():
        lines = [ln for t, ln in logs.get(snd, []) if t0 <= t <= t1]
        own = {i for ln in lines if (i := parse_tx(ln))}
        copies = [m for ln in lines if (m := _MC5_TX.search(ln))]
        mine = [m for m in copies if m[1] in own]
        skips: dict[str, int] = {}
        for ln in lines:
            if m := _MC5_SKIP.search(ln):
                skips[m[2]] = skips.get(m[2], 0) + 1
        mc4: dict[str, int] = {}
        for rcv, rl in logs.items():
            if rcv != snd and rcv not in ears:
                got = {r[0] for _, ln in rl if (r := parse_rx(ln)) and r[1] == snd and r[2]}
                mc4[rcv] = len(own & got)
        waits = sorted(int(m[4]) for m in copies)
        rows.append(
            {
                "sender": snd,
                "own": len(own),
                "own_copies": len(mine),
                "all_copies": len(copies),
                "all_copies_rx": {
                    c: sum(m[5] in heard[c] for m in copies) for c in ears if c != snd
                },
                "missing": {
                    c: [m[1] for m in copies if m[5] not in heard[c]] for c in ears if c != snd
                },
                "skips": skips,
                "wait_ms": [waits[0], waits[-1]] if waits else None,
                "len4": sum(int(m[2]) for m in mine),
                "len5": sum(int(m[3]) for m in mine),
                "mc4_direct": mc4,
            }
        )
    return rows


def analyse(d: Path) -> int:
    meta = json.loads((d / "run.json").read_text())
    windows = {k: (v[0], v[1]) for k, v in meta["windows"].items()}
    logs = load_logs(d)
    rows = analyse_logs(logs, windows, meta["listener"])
    (d / "result.json").write_text(json.dumps(rows, indent=1))
    bad = {c: sum("[MC5];rxbad" in ln for _, ln in rows) for c, rows in logs.items()}
    err = {c: sum("[LOG] ERR" in ln for _, ln in rows) for c, rows in logs.items()}
    print(
        f"run {meta['label']}: listener {meta['listener']}, sync {meta.get('sync', '56')}, gap {meta['gap']} ms, "
        f"undecodable {bad}, receive errors {err}"
    )
    for r in rows:
        print(json.dumps(r))
    return 0


def confirmed(c: Capture, name: str, value: object, tries: int = 8) -> bool:
    """Set ``--<name> <value>`` until the node answers with the value: it refuses a change while it is sending.

    Run S67-old (2026-12-18): DK5EN-1 refused ``--mc5sync 67`` unnoticed and nobody could hear its copies.
    """
    want = re.compile(rf"\[MC5\];{name};{value}(?![0-9A-Za-z])")
    return any(want.search(ask(c, f"--{name} {value}", 2)) for _ in range(tries))


def applied(c: Capture, cmd: str) -> bool:
    """One restore command; the settings a sending node refuses are repeated until it confirms them."""
    name, _, value = cmd.removeprefix("--").partition(" ")
    if name in ("listen", "mc5sync", "mc5gap"):
        return confirmed(c, name, value)
    ask(c, cmd, 1)
    return True


def gateway_restored(c: Capture) -> bool:
    """The RAK lost the last command when the port was closed 1 s after it: read the role back, try three times."""
    for _ in range(3):
        try:
            if re.search(r"/ Gateway\s+on\b", ask(c, "--info", 6)):
                return True
            ask(c, "--gateway on", 4)
        except Exception as e:  # noqa: BLE001 - reported by the caller as not restored
            print(f"{c}: {e}", file=sys.stderr)
    return False


def run(a: argparse.Namespace) -> int:
    from identity_guard import IdentityError, require

    out = Path(a.out) / a.label
    out.mkdir(parents=True, exist_ok=True)
    caps: dict[str, Capture] = {}
    hosts: dict[str, str] = {}
    restore: dict[str, list[str]] = {}
    windows: dict[str, tuple[float, float]] = {}
    for spec in a.esp:
        call, host = spec.split("=", 1)
        hosts[call] = host
        caps[call] = NetCapture(call, host, out / f"{call}.log")
    if a.rak_port:
        hosts[RAK_CALL] = a.rak_host
        caps[RAK_CALL] = SerialCapture(RAK_CALL, a.rak_port, out / f"{RAK_CALL}.log")
    ears = [] if a.listener == "none" else a.listener.split(",")
    senders = a.senders.split(",") if a.senders else [c for c in caps if c not in ears]
    if unknown := [c for c in ears + senders if c not in caps]:
        print(f"not among the nodes: {unknown}", file=sys.stderr)
        return 1
    try:
        for c in caps.values():
            c.start()
        time.sleep(2)
        for call, c in caps.items():
            info = ask(c, "--info", 5)
            try:
                require(info, NODE_OF[call], offline_ok=call == RAK_CALL)
            except IdentityError as e:
                print(f"{call}: identity guard refused: {e}", file=sys.stderr)
                return 1
            m = _SETLOG.search(info)
            restore[call] = [
                f"--setlog {m.group(1) if m else 'off'}",
                "--listen 4",
                "--mc5tx on",
                "--mc5sync 56",
                "--mc5gap 30",
            ]
            if a.gateway == "off" and re.search(r"Gateway\s+on\b", info):
                restore[call].append("--gateway on")
                ask(c, "--gateway off", 2)
            if call in ears and re.search(r"LORADEBUG\s+off\b", info):
                restore[call].append("--loradebug off")
                ask(c, "--loradebug on", 1)
            for cmd in (
                "--setlog on",
                f"--mc5tx {a.copies}",
            ):
                ask(c, cmd, 1)
            want = 5 if call in ears else 4
            for name, value in (("mc5gap", a.gap), ("mc5sync", a.sync), ("listen", want)):
                if not confirmed(c, name, value):
                    print(f"{call}: --{name} {value} not confirmed", file=sys.stderr)
                    return 1
        for snd in senders:
            t0 = time.time()
            for i in range(a.count):
                res = send_group(hosts[snd], f"MC5 test {a.label} {snd} {i + 1}/{a.count}")
                if res != "ok":
                    print(f"{snd}: send {i + 1}: {res}", file=sys.stderr)
                time.sleep(a.spacing)
            time.sleep(a.tail)
            windows[snd] = (t0, time.time())
            print(f"{snd}: done", flush=True)
        for c in caps.values():
            ask(c, "--mc5", 2)
        meta = {
            "label": a.label,
            "listener": a.listener,
            "gap": a.gap,
            "copies": a.copies,
            "sync": a.sync,
            "windows": windows,
        }
        (out / "run.json").write_text(json.dumps(meta, indent=1))
    finally:
        for call, cmds in restore.items():
            for cmd in cmds:
                try:
                    if not applied(caps[call], cmd):
                        print(f"{call}: restore '{cmd}' not confirmed", file=sys.stderr)
                except Exception as e:  # noqa: BLE001 - report and restore the others
                    print(f"{call}: restore '{cmd}' failed: {e}", file=sys.stderr)
            if "--gateway on" in cmds and not gateway_restored(caps[call]):
                print(f"{call}: GATEWAY ROLE NOT RESTORED, switch it on by hand", file=sys.stderr)
        for c in caps.values():
            c.close()
    return analyse(out)


def self_test() -> int:
    own = "[LOG] TX xEA25A2BA : H02 prio=5 src=o wait=10 q=1 cad=0 len=54 t=0"
    tx = "[MC5];tx;id;EA25A2BA;len4;54;len5;30;wait;31;hex;80aabb"
    other = "[MC5];tx;id;EA25A2BB;len4;90;len5;40;wait;40;hex;81cc"
    rx = "[MC5];rx;id;EA25A2BA;len;30;rssi;-40;snr;9;hex;80aabb"
    skip = "[MC5];skip;id;EA25A2BC;why;late"
    mc4 = (
        "[LOG] 029 : xEA25A2BA H02 S0 T0 M01 DK5EN-1>{9999}x; HW:43 RSSI:-43 SNR:6 DUP:n OWN:- t=1"
    )
    logs: Logs = {
        "DK5EN-1": [(1.0, own), (2.0, tx), (3.0, other), (4.0, skip)],
        "DK5EN-14": [(2.5, rx)],
        "DK5EN-92": [(1.5, mc4)],
    }
    r = analyse_logs(logs, {"DK5EN-1": (0.0, 10.0)}, "DK5EN-14")[0]
    assert (r["own"], r["own_copies"], r["all_copies"]) == (1, 1, 2), r
    assert r["all_copies_rx"] == {"DK5EN-14": 1}, r
    assert r["missing"] == {"DK5EN-14": ["EA25A2BB"]}, r
    assert r["skips"] == {"late": 1} and r["wait_ms"] == [31, 40], r
    assert r["mc4_direct"] == {"DK5EN-92": 1}, r
    print("mc5_piggyback self-test ok")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    ap.add_argument("--label")
    ap.add_argument("--listener", default="none", help="callsign, or several with commas")
    ap.add_argument(
        "--senders", help="callsigns with commas; default: every node that does not listen for 5"
    )
    ap.add_argument("--esp", action="append", default=[], metavar="CALL=HOST")
    ap.add_argument("--rak-port")
    ap.add_argument("--rak-host")
    ap.add_argument("--count", type=int, default=20)
    ap.add_argument("--spacing", type=float, default=12.0)
    ap.add_argument("--tail", type=float, default=20.0)
    ap.add_argument("--gap", type=int, default=30)
    ap.add_argument(
        "--sync", choices=["67", "73", "55", "56"], default="56", help="sync word (hex)"
    )
    ap.add_argument(
        "--gateway",
        choices=["off", "keep"],
        default="off",
        help="role of gateway nodes during the run",
    )
    ap.add_argument("--copies", choices=["on", "off"], default="on")
    ap.add_argument("--out", default="tools/bench/runs/harness/mc5-piggy-20261218")
    ap.add_argument("--analyse", metavar="DIR")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.analyse:
        return analyse(Path(a.analyse))
    if not a.label or not a.esp or bool(a.rak_port) != bool(a.rak_host):
        ap.error("--label and --esp are required, --rak-port and --rak-host only together")
    return run(a)


if __name__ == "__main__":
    sys.exit(main())
