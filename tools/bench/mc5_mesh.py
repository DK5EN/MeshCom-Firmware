#!/usr/bin/env python3
"""MC5-PIGGY-01 blocks C and D: relay, direct messages and ACK with nodes that listen for MeshCom 4 or 5.

Every case sets per node: listen 4|5, relaying (--mesh) on for at most one node, copies on|off. Then one or two
nodes send. Relay cases have one receiver in each format, so one case proves both. Blocks: relay, dm, gateway.
Block gateway: the RAK4631 is the only bench gateway, on the test server TT, test messages to group 9.

Traffic: group 9999 or a direct message to an own bench node; group 9 in block gateway (operator, 2026-12-18). Needs MC5_ENABLED + INSTRUMENT builds.
All settings are restored, also after an error; the gateway role stays off during the run.
Usage: mc5_mesh.py --label C --block relay --esp CALL=HOST ... --rak-port P --rak-host H [--count 6]
       mc5_mesh.py --analyse DIR | --self-test
Exit 0 = run done, 1 = refused or failed.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import time
import urllib.parse
import urllib.request
from dataclasses import asdict, dataclass, field
from pathlib import Path

from mc5_piggyback import applied, confirmed, gateway_restored
from syncword_ab import (
    NODE_OF,
    RAK_CALL,
    Capture,
    NetCapture,
    SerialCapture,
    ask,
    load_logs,
)

V3, TD, TB, RAK = "DK5EN-1", "DK5EN-14", "DK5EN-92", "DK5EN-90"
OWN = (V3, TD, TB, RAK)
GROUP = "9999"
GW_GROUP = "9"

_RX = re.compile(
    r"\[LOG\]\s+\d+\s+:\s+x([0-9A-F]{8})\s+H(\d\d).*?\s([A-Z0-9]+-\d+(?:,[A-Z0-9-]+)*)>.*DUP:([nd])"
)
_TX = re.compile(r"\[LOG\]\s+TX\s+x([0-9A-F]{8})\s+:\s+H(\d\d)\s.*?src=(\w)")
_M5TX = re.compile(r"\[MC5\];tx;id;([0-9A-F]{8});len4;(\d+)")
_M5RX = re.compile(r"\[MC5\];rx4;id;([0-9A-F]{8});res;handed;len4;(\d+);relays;(\d+)")
_DMACK = re.compile(r"\[RETX\] DM-ACK for retid:\d+ stop retransmit msg-id:([0-9A-F]{8})")

_UP = re.compile(r"TX-UDP\s+\d+ : x([0-9A-F]{8})\s")
_ACKTX = re.compile(r"TX-Lora\s+012 A x([0-9A-F]{8}) H\w\w x([0-9A-F]{8})")
_ACKRX = re.compile(r"\[LOG\]\s+012 A x([0-9A-F]{8}) H\w\w x([0-9A-F]{8})")

Lines = list[tuple[float, str]]


@dataclass
class Case:
    name: str
    listen5: list[str]
    sends: list[tuple[str, str]]  # (sender, destination)
    relay: str | None = None
    copies: bool = True
    t0: float = 0.0
    t1: float = 0.0
    sent: dict[str, int] = field(default_factory=dict)


RELAY_CASES = [
    Case(f"C{n}-{r}", l5 + ([r] if n == "34" else []), [(s, GROUP)], r, n == "34")
    for r, s, l5 in ((V3, TD, [RAK]), (TD, V3, [RAK]), (TB, V3, [RAK]), (RAK, V3, [TD]))
    for n in ("12", "34")
]
DM_CASES = [
    Case("D1", [], [(V3, TD), (TB, RAK)], V3),
    Case("D2", [TD, RAK], [(V3, TD), (TB, RAK)], V3),
    Case("D3", [TD, RAK], [(TD, V3), (RAK, TB)], V3),
    Case("D4a", list(OWN), [(V3, RAK), (TD, TB)], V3),
    Case("D4b", list(OWN), [(RAK, V3), (TB, TD)], V3),
]


GW_CASES = [
    Case("E4", [], [(V3, GW_GROUP), (TB, GW_GROUP)]),
    Case("E5", [RAK, TD], [(V3, GW_GROUP), (TD, GW_GROUP)]),
]
BLOCKS = {"relay": RELAY_CASES, "dm": DM_CASES, "gateway": GW_CASES}


def send(host: str, dest: str, text: str, gateway: bool = False) -> str:
    if dest != GROUP and dest not in OWN and not (gateway and dest == GW_GROUP):
        raise ValueError(f"refused: destination {dest!r}")
    q = f"sendmessage&tocall={urllib.parse.quote(dest)}&message={urllib.parse.quote(text)}"
    req = urllib.request.Request(f"http://{host}/?{q}", headers={"X-MC": "1"})
    with urllib.request.urlopen(req, timeout=15) as r:
        body = r.read(300).decode("utf-8", "replace")
    return "ok" if "sendmessage ok" in body else body.strip()[:80]


def own_ids(lines: Lines, mark: str) -> list[str]:
    """Ids of the test messages this node put on air, by the test text in its own TX-LoRa line."""
    pat = re.compile(r"TX-LoRa\s+\d+ : x([0-9A-F]{8}) .*" + re.escape(mark) + " ")
    return list(dict.fromkeys(m[1] for _, ln in lines if (m := pat.search(ln))))


def relay_row(logs: dict[str, Lines], c: Case, label: str) -> dict[str, object]:
    snd, rel = c.sends[0][0], c.relay or ""
    ids = own_ids(logs[snd], f"{label} {c.name} {snd}")
    heard: set[str] = set()
    sent4: dict[str, int] = {}
    sent5: dict[str, int] = {}
    twice: list[str] = []
    hop: list[str] = []
    for _, ln in logs[rel]:
        if (m := _RX.search(ln)) and m[1] in ids and m[3] == snd:
            heard.add(m[1])
        if (m := _TX.search(ln)) and m[1] in ids and m[3] == "r":
            twice += [m[1]] if m[1] in sent4 else []
            sent4[m[1]] = int(m[2])
        if (m := _M5TX.search(ln)) and m[1] in ids and int(m[2]) > 12:
            sent5[m[1]] = sent5.get(m[1], 0) + 1
    row: dict[str, object] = {
        "case": c.name,
        "sent": len(ids),
        "relay_heard": len(heard),
        "relay_sent_mc4": len(sent4),
        "relay_sent_mc5": len(sent5),
        "relay_twice": twice + [i for i, n in sent5.items() if n > 1],
    }
    for call in OWN:
        if call in (snd, rel):
            continue
        new: dict[str, int] = {}
        direct, via = set(), set()
        for _, ln in logs[call]:
            if not (m := _RX.search(ln)) or m[1] not in ids:
                continue
            new[m[1]] = new.get(m[1], 0) + (m[4] == "n")
            if m[3] == snd:
                direct.add(m[1])
            elif m[3] == f"{snd},{rel}":
                via.add(m[1])
                if m[1] in sent4 and int(m[2]) != sent4[m[1]]:
                    hop.append(m[1])
        row[f"{call} L{5 if call in c.listen5 else 4}"] = {
            "direct": len(direct),
            "via_relay": f"{len(via & set(sent4))}/{len(sent4)}",
            "new_not_once": [i for i, n in new.items() if n != 1],
        }
    row["hop_wrong"] = hop
    return row


def dm_rows(logs: dict[str, Lines], c: Case, label: str) -> list[dict[str, object]]:
    rows = []
    for snd, dst in c.sends:
        ids = own_ids(logs[snd], f"{label} {c.name} {snd}")
        acked = {m[1] for _, ln in logs[snd] if (m := _DMACK.search(ln))}
        tx: dict[str, int] = {}
        for _, ln in logs[snd]:
            if (m := _TX.search(ln)) and m[1] in ids:
                tx[m[1]] = tx.get(m[1], 0) + 1
        new: dict[str, int] = {}
        for _, ln in logs[dst]:
            if (m := _RX.search(ln)) and m[1] in ids:
                new[m[1]] = new.get(m[1], 0) + (m[4] == "n")
        rows.append(
            {
                "case": c.name,
                "from": f"{snd} L{5 if snd in c.listen5 else 4}",
                "to": f"{dst} L{5 if dst in c.listen5 else 4}",
                "sent": len(ids),
                "arrived": len(new),
                "acked": len(acked & set(ids)),
                "on_air": sorted(tx.values()),
                "new_not_once": [i for i, n in new.items() if n != 1],
                "not_acked": [i for i in ids if i not in acked],
            }
        )
    return rows


def gw_rows(logs: dict[str, Lines], c: Case, label: str) -> list[dict[str, object]]:
    """Per sender: heard and uploaded by the RAK (once each), its gateway ACK on air and back at the sender."""
    rows = []
    for snd, _ in c.sends:
        ids = own_ids(logs[snd], f"{label} {c.name} {snd}")
        heard: set[str] = set()
        up: dict[str, int] = {}
        ack: dict[str, str] = {}
        for _, ln in logs[RAK]:
            if (m := _RX.search(ln)) and m[1] in ids:
                heard.add(m[1])
            if (m := _UP.search(ln)) and m[1] in ids:
                up[m[1]] = up.get(m[1], 0) + 1
            if (m := _ACKTX.search(ln)) and m[2] in ids:
                ack[m[2]] = m[1]
        back = {m[2] for _, ln in logs[snd] if (m := _ACKRX.search(ln)) and ack.get(m[2]) == m[1]}
        rows.append(
            {
                "case": c.name,
                "from": f"{snd} L{5 if snd in c.listen5 else 4}",
                "gateway": f"{RAK} L{5 if RAK in c.listen5 else 4}",
                "sent": len(ids),
                "gateway_heard": len(heard),
                "uploaded": len(up),
                "uploaded_twice": [i for i, n in up.items() if n > 1],
                "ack_on_air": len(ack),
                "ack_at_sender": len(back),
                "no_ack": [i for i in ids if i not in back],
            }
        )
    return rows


def analyse(d: Path) -> int:
    meta = json.loads((d / "run.json").read_text())
    logs = load_logs(d)
    rows: list[dict[str, object]] = []
    for cd in meta["cases"]:
        c = Case(**cd)
        cut = {k: [(t, ln) for t, ln in v if c.t0 <= t <= c.t1] for k, v in logs.items()}
        if c.name.startswith("C"):
            rows.append(relay_row(cut, c, meta["label"]))
        elif c.name.startswith("E"):
            rows += gw_rows(cut, c, meta["label"])
        else:
            rows += dm_rows(cut, c, meta["label"])
    (d / "result.json").write_text(json.dumps(rows, indent=1))
    for r in rows:
        print(json.dumps(r))
    return 0


def run(a: argparse.Namespace) -> int:
    from identity_guard import IdentityError, require

    out = Path(a.out) / a.label
    out.mkdir(parents=True, exist_ok=True)
    hosts = dict(s.split("=", 1) for s in a.esp) | {RAK_CALL: a.rak_host}
    if set(hosts) != set(OWN):
        print(f"all four nodes are needed: {OWN}", file=sys.stderr)
        return 1
    caps: dict[str, Capture] = {
        k: NetCapture(k, h, out / f"{k}.log") for k, h in hosts.items() if k != RAK_CALL
    }
    caps[RAK_CALL] = SerialCapture(RAK_CALL, a.rak_port, out / f"{RAK_CALL}.log")
    restore: dict[str, list[str]] = {}
    done: list[Case] = []
    rc = 0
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
            mesh = re.search(r"\bMESH (on|off)", info)
            if not mesh:
                print(f"{call}: no MESH state in --info", file=sys.stderr)
                return 1
            restore[call] = [
                "--listen 4",
                "--mc5tx on",
                "--mc5sync 56",
                f"--mesh {mesh[1]}",
                "--loradebug off",
            ]
            was_on = bool(re.search(r"Gateway\s+on\b", info))
            if (
                was_on or call == RAK
            ):  # the RAK is a gateway by setting; a lost command once left it off
                restore[call].append("--gateway on")
            if a.block == "gateway" and call == RAK:
                if not re.search(
                    r"GW server\s*: TT\b", ask(c, "--gateway on", 3) + ask(c, "--info", 6)
                ):
                    print(f"{call}: gateway not on server TT", file=sys.stderr)
                    return 1
            elif was_on:
                ask(c, "--gateway off", 2)
            for cmd in ("--setlog on", "--loradebug on"):
                ask(c, cmd, 1)
            for name, value in (("mc5gap", 30), ("mc5sync", a.sync)):
                if not confirmed(c, name, value):
                    print(f"{call}: --{name} {value} not confirmed", file=sys.stderr)
                    return 1
        for case in BLOCKS[a.block]:
            for call, c in caps.items():
                ask(c, f"--mesh {'on' if call == case.relay else 'off'}", 1)
                ask(c, f"--mc5tx {'on' if case.copies or call == case.relay else 'off'}", 1)
                if not confirmed(c, "listen", 5 if call in case.listen5 else 4):
                    print(f"{case.name} {call}: listen not confirmed", file=sys.stderr)
                    rc = 1
            case.t0 = time.time()
            for i in range(a.count):
                for snd, dst in case.sends:
                    text = f"{a.label} {case.name} {snd} {i + 1}/{a.count}"
                    res = send(hosts[snd], dst, text, a.block == "gateway")
                    if res != "ok":
                        print(f"{case.name} {snd}: send {i + 1}: {res}", file=sys.stderr)
                    time.sleep(a.spacing)
            time.sleep(a.tail)
            case.t1 = time.time()
            done.append(case)
            meta = {"label": a.label, "sync": a.sync, "cases": [asdict(x) for x in done]}
            (out / "run.json").write_text(json.dumps(meta, indent=1))
            print(f"{case.name}: done", flush=True)
        for c in caps.values():
            ask(c, "--mc5", 2)
    finally:
        for call, cmds in restore.items():
            for cmd in cmds:
                try:
                    if not applied(caps[call], cmd):
                        print(f"{call}: restore '{cmd}' not confirmed", file=sys.stderr)
                except Exception as e:  # noqa: BLE001 - report and restore the others
                    print(f"{call}: restore '{cmd}' failed: {e}", file=sys.stderr)
            if "--gateway on" in cmds and not gateway_restored(caps[call]):
                print(f"{call}: GATEWAY ROLE NOT RESTORED", file=sys.stderr)
        for c in caps.values():
            c.close()
    return analyse(out) or rc


def self_test() -> int:
    i = "B59783B1"
    tail = "HW:46 RSSI:-60 SNR:6 DUP:%s OWN:- t=1"
    orig = f"[LOG] 059 : x{i} H04 S0 T0 M00 {TD}>9999:L C34-{V3} {TD} 1/1 " + tail
    rel = f"[LOG] 067 : x{i} H03 S0 T0 M01 {TD},{V3}>9999:L C34-{V3} {TD} 1/1 " + tail
    logs: dict[str, Lines] = {
        TD: [(1, f"21:20 TX-LoRa  059 : x{i} H04 S0 T0 M00 {TD}>9999:L C34-{V3} {TD} 1/1 HW:46")],
        V3: [
            (2, orig % "n"),
            (3, f"[LOG] TX x{i} : H03 prio=3 src=r wait=1"),
            (4, f"[MC5];tx;id;{i};len4;67;len5;40;wait;37;hex;80"),
            (5, f"[MC5];tx;id;{i};len4;12;len5;6;wait;37;hex;85"),
        ],
        TB: [(2, orig % "n"), (4, rel % "d")],
        RAK: [(2, orig % "n"), (4, rel % "n")],
    }
    r = relay_row(logs, Case(f"C34-{V3}", [RAK, V3], [(TD, GROUP)], V3), "L")
    want = (1, 1, 1, 1, [], [])
    keys = ("sent", "relay_heard", "relay_sent_mc4", "relay_sent_mc5", "relay_twice", "hop_wrong")
    assert tuple(r[k] for k in keys) == want, r
    assert r[f"{TB} L4"] == {"direct": 1, "via_relay": "1/1", "new_not_once": []}, r
    assert r[f"{RAK} L5"]["new_not_once"] == [i], r  # type: ignore[index]
    dm: dict[str, Lines] = {
        TD: [
            (1, f"TX-LoRa  059 : x{i} H04 S0 T0 M00 {TD}>{V3}:L D3 {TD} 1/1{{001 HW:46"),
            (1, f"[LOG] TX x{i} : H04 prio=1 src=o wait=1"),
            (3, f"[RETX] DM-ACK for retid:3 stop retransmit msg-id:{i}"),
        ],
        V3: [(2, orig % "n")],
    }
    d = dm_rows(dm, Case("D3", [TD], [(TD, V3)]), "L")[0]
    assert (d["sent"], d["arrived"], d["acked"], d["on_air"]) == (1, 1, 1, [1]), d
    gl: dict[str, Lines] = {
        V3: [
            (1, f"TX-LoRa  059 : x{i} H04 S0 T0 M00 {V3}>9:L E5 {V3} 1/1 HW:43"),
            (4, f"[LOG] 012 A x90D29081 H84 x{i} 01 00 RSSI:-60"),
        ],
        RAK: [
            (2, orig % "n"),
            (2, f"21:20:20 TX-UDP   059 : x{i} H04 S0"),
            (3, f"21:20:21 TX-Lora  012 A x90D29081 H84 x{i} 01 00"),
        ],
    }
    g = gw_rows(gl, Case("E5", [RAK], [(V3, GW_GROUP)]), "L")[0]
    keys = ("sent", "gateway_heard", "uploaded", "ack_on_air", "ack_at_sender", "uploaded_twice")
    assert tuple(g[k] for k in keys) == (1, 1, 1, 1, 1, []), g
    for bad in ("*", "", "TEST", "9"):
        try:
            send("127.0.0.1:1", bad, "x")
        except ValueError:
            continue
        raise AssertionError(f"destination {bad!r} not refused")
    print("mc5_mesh self-test ok")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--label")
    ap.add_argument("--block", choices=list(BLOCKS), default="relay")
    ap.add_argument("--esp", action="append", default=[], metavar="CALL=HOST")
    ap.add_argument("--rak-port")
    ap.add_argument("--rak-host")
    ap.add_argument("--sync", choices=["67", "73", "55", "56"], default="73")
    ap.add_argument("--count", type=int, default=6)
    ap.add_argument("--spacing", type=float, default=12.0)
    ap.add_argument("--tail", type=float, default=40.0)
    ap.add_argument("--out", default="tools/bench/runs/harness/mc5-piggy-20261218")
    ap.add_argument("--analyse", metavar="DIR")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if a.analyse:
        return analyse(Path(a.analyse))
    if not (a.label and a.rak_port and a.rak_host):
        ap.error("--label, --rak-port and --rak-host are required")
    return run(a)


if __name__ == "__main__":
    sys.exit(main())
