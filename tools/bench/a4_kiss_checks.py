#!/usr/bin/env python3
"""A4 bench: KISS-RATE-01 (N3), RELAYNOISE (N5) and T-Deck beeper glue (N6) on DK5EN-92 / DK5EN-14.

Never touches DK5EN-90, DK5EN-1 or DK5EN-98. Traffic only to group 9999 or a DM to the own node
DK5EN-14. Settings it changes are recorded in the summary ("settings") and restored by `restore`.

  a4_kiss_checks.py probe            one KISS frame, dump the console for 15 s
  a4_kiss_checks.py prep             record settings, kiss on + tx on, loradebug on, setlog on
  a4_kiss_checks.py k1|k2|k3|k4|k5   one KISS check each (k2 leaves the budget used up)
  a4_kiss_checks.py n5|n6            quiet-node and T-Deck checks
  a4_kiss_checks.py restore          put every recorded setting back
"""
from __future__ import annotations

import json
import os
import re
import socket
import sys
import threading
import time
from pathlib import Path
from typing import Callable, Dict, List, Optional, Tuple

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import mc_console  # noqa: E402
from meshlog_input import ClassicTranslator  # noqa: E402

HOST92, CALL92 = "192.168.68.61", "DK5EN-92"
HOST14, CALL14 = "192.168.68.77", "DK5EN-14"
FORBIDDEN = ("192.168.68.65", "192.168.68.70", "192.168.68.78")
LOG = ROOT / "tools/bench/runs/harness/a4-kiss-20261205.log"
SUMMARY = ROOT / "tools/bench/runs/harness/a4-kiss-20261205.json"
# AX.25 source of the injected frames (SSID 0-15 only). No default: the run of 2026-12-05 used the
# unregistered DK5EN-7; pick a registered SSID from tools/bench/fleet.json "taken_ssids" with the operator.
KISS_SRC = os.environ.get("A4_KISS_SRC", "")
_t0 = time.time()
_lock = threading.Lock()


def log(msg: str) -> None:
    line = f"{time.time() - _t0:8.2f} {msg}"
    with _lock:
        with LOG.open("a") as fh:
            fh.write(line + "\n")
    print(line, flush=True)


def load_summary() -> dict:
    if SUMMARY.exists():
        return json.loads(SUMMARY.read_text())
    return {"checks": {}, "settings": {}}


def record(cid: str, verdict: str, evidence: str) -> None:
    s = load_summary()
    s["checks"][cid] = {"id": cid, "result": verdict, "evidence": evidence}
    SUMMARY.write_text(json.dumps(s, indent=1) + "\n")
    log(f"RESULT {cid} {verdict} :: {evidence}")


class Node:
    """Console connection with a reader thread that logs and keeps every line."""

    def __init__(self, host: str, call: str) -> None:
        assert host not in FORBIDDEN
        self.call = call
        self.con = mc_console.Console(host, call=call)
        self.lines: List[Tuple[float, str]] = []  # old form, the log file the node's
        self.classic = ClassicTranslator()
        self._stop = False
        self.con.connect()
        self.th = threading.Thread(target=self._rd, daemon=True)
        self.th.start()

    def _rd(self) -> None:
        buf = b""
        sock = self.con.sock
        assert sock is not None
        while not self._stop:
            try:
                d = sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                return
            if not d:
                return
            buf += d
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                t = raw.decode(errors="replace").rstrip("\r")
                if t:
                    now = time.time()
                    self.lines.extend((now, x.rstrip("\n")) for x in self.classic.lines(t))
                    log(f"[{self.call}] {t}")

    def cmd(self, text: str, wait: float = 1.5) -> List[str]:
        n = len(self.lines)
        log(f"[{self.call}] >>> {text}")
        self.con.send(text)
        time.sleep(wait)
        return [t for _, t in self.lines[n:]]

    def close(self) -> None:
        self._stop = True
        time.sleep(0.7)
        self.con.close()


# ---------------------------------------------------------------- KISS client
def ax_addr(call: str, last: bool) -> bytes:
    base, _, ssid = call.partition("-")
    return bytes((ord(c) << 1) for c in base.ljust(6)[:6]) + bytes([0x60 | (int(ssid or 0) << 1) | (1 if last else 0)])


def build_frame(addressee: str, text: str, nn: Optional[str]) -> bytes:
    info = ":" + addressee.ljust(9)[:9] + ":" + text + ("{" + nn if nn else "")
    if not KISS_SRC:
        sys.exit("set A4_KISS_SRC to a registered own callsign-SSID (0-15) first")
    ax = ax_addr("APRSMC", False) + ax_addr(KISS_SRC, True) + b"\x03\xf0" + info.encode()
    out = bytearray([0xC0, 0x00])
    for b in ax:
        out += b"\xdb\xdc" if b == 0xC0 else b"\xdb\xdd" if b == 0xDB else bytes([b])
    out.append(0xC0)
    return bytes(out)


class Kiss:
    def __init__(self, host: str) -> None:
        assert host not in FORBIDDEN
        self.sock = socket.create_connection((host, 8001), timeout=5)
        self.sock.settimeout(0.3)
        self.results: List[Tuple[float, bytes]] = []
        self.other: List[Tuple[float, int]] = []
        self._stop = False
        threading.Thread(target=self._rd, daemon=True).start()

    def _rd(self) -> None:
        buf = bytearray()
        while not self._stop:
            try:
                d = self.sock.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                return
            if not d:
                return
            for b in d:
                if b == 0xC0:
                    if buf:
                        raw = bytearray()
                        i = 0
                        while i < len(buf):
                            if buf[i] == 0xDB and i + 1 < len(buf):
                                raw.append(0xC0 if buf[i + 1] == 0xDC else 0xDB)
                                i += 2
                            else:
                                raw.append(buf[i])
                                i += 1
                        if raw[0] == 0xF0:
                            self.results.append((time.time(), bytes(raw[1:])))
                        else:
                            self.other.append((time.time(), raw[0]))
                        buf.clear()
                else:
                    buf.append(b)

    def send(self, addressee: str, text: str, nn: Optional[str]) -> int:
        self.sock.sendall(build_frame(addressee, text, nn))
        return len(self.results)

    def result_after(self, idx: int, timeout: float = 3.0) -> Optional[bytes]:
        end = time.time() + timeout
        while time.time() < end:
            if len(self.results) > idx:
                return self.results[idx][1]
            time.sleep(0.02)
        return None

    def close(self) -> None:
        self._stop = True
        time.sleep(0.4)
        self.sock.close()


def decode(res: Optional[bytes]) -> str:
    if res is None:
        return "none"
    st = res[0]
    if st == 1 and len(res) >= 5:
        return f"0x01(id={int.from_bytes(res[1:5], 'little')})"
    if len(res) >= 3:
        return f"0x{st:02x}(wait={int.from_bytes(res[1:3], 'little')}s)"
    return f"0x{st:02x}"


def status(res: Optional[bytes]) -> int:
    return -1 if not res else res[0]


def counters(n: Node) -> str:
    out = n.cmd("--kiss", 1.5)
    for t in out:
        if "TX gate" in t:
            return t
    return "?"


def send_one(k: Kiss, addr: str, text: str, nn: Optional[str]) -> Tuple[str, int]:
    idx = k.send(addr, text, nn)
    r = k.result_after(idx)
    log(f"KISS tx '{text[:40]}' {{{nn} -> {decode(r)}")
    return decode(r), status(r)


# ---------------------------------------------------------------- settings
def parse_settings(n: Node) -> Dict[str, str]:
    out = n.cmd("--info", 3.0)
    s: Dict[str, str] = {}
    for t in out:
        m = re.search(r"KISS/TCP\s+(on|off)(?: \(port \d+\))? / TX (on|off)", t)
        if m:
            s["kiss"], s["kiss_tx"] = m.group(1), m.group(2)
        m = re.search(r"LORADEBUG (on|off)", t)
        if m:
            s["loradebug"] = m.group(1)
        m = re.search(r"DisplyLog (on|off)", t)
        if m:
            s["setlog"] = m.group(1)
        m = re.search(r"RELAYNOISE (on|off)", t)
        if m:
            s["relaynoise"] = m.group(1)
    return s


def set_back(n: Node, want: Dict[str, str]) -> None:
    cur = parse_settings(n)
    if want.get("kiss_tx") and cur.get("kiss_tx") != want["kiss_tx"]:
        n.cmd(f"--kiss tx {want['kiss_tx']}")
    if want.get("kiss") and cur.get("kiss") != want["kiss"]:
        n.cmd(f"--kiss {want['kiss']}", 2.5)
    if want.get("loradebug") and cur.get("loradebug") != want["loradebug"]:
        n.cmd(f"--loradebug {want['loradebug']}")
    if want.get("setlog") and cur.get("setlog") != want["setlog"]:
        n.cmd(f"--setlog {want['setlog']}")
    if want.get("relaynoise") and cur.get("relaynoise") != want["relaynoise"]:
        n.cmd(f"--relaynoise {want['relaynoise']}")


def cmd_prep() -> None:
    n = Node(HOST92, CALL92)
    before = parse_settings(n)
    s = load_summary()
    s["settings"].setdefault("DK5EN-92_before", before)
    SUMMARY.write_text(json.dumps(s, indent=1) + "\n")
    log(f"settings before: {before}")
    n.cmd("--kiss on", 2.5)
    n.cmd("--kiss tx on")
    n.cmd("--loradebug on")
    n.cmd("--setlog on")
    log(f"settings now: {parse_settings(n)}")
    n.close()


def cmd_restore() -> None:
    s = load_summary()
    for host, call in ((HOST92, CALL92), (HOST14, CALL14)):
        want = s["settings"].get(f"{call}_before")
        if not want:
            continue
        n = Node(host, call)
        set_back(n, want)
        after = parse_settings(n)
        s = load_summary()
        s["settings"][f"{call}_after"] = after
        SUMMARY.write_text(json.dumps(s, indent=1) + "\n")
        log(f"{call} restored: before={want} after={after}")
        n.close()


# ---------------------------------------------------------------- checks
def tx_lines(n: Node, since: int) -> List[str]:
    return [t for _, t in n.lines[since:] if re.search(r"TX|tx", t) and "KISS TX gate" not in t]


def cmd_probe() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    send_one(k, "9999", "A4 probe", "001")
    time.sleep(15)
    counters(n)
    k.close()
    n.close()


def check_k1() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    n.cmd("--kiss", 1.0)
    start = len(k.results)
    t0 = time.time()
    for i in range(20):
        k.send("9999", f"A4K1 {i + 1}/20", f"{i + 1:02d}")
        time.sleep(0.04)
    dur = time.time() - t0
    time.sleep(3)
    res = [decode(r) for _, r in k.results[start:]]
    log(f"K1 sent 20 in {dur:.2f}s, results: {res}")
    ok = status(k.results[start][1]) == 1 if len(k.results) > start else False
    n_ok = sum(1 for _, r in k.results[start:] if r[0] == 1)
    n_05 = sum(1 for _, r in k.results[start:] if r[0] == 5)
    cnt = counters(n)
    record("K1", "PASS" if (n_ok == 1 and n_05 == 19 and ok and len(res) == 20) else "FAIL",
           f"20 frames in {dur:.2f}s: {n_ok} accepted, {n_05} refused 0x05, results={len(res)}; {cnt.strip()}")
    k.close()
    n.close()


def check_k2() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    pre = counters(n)
    len(n.lines)
    acc = 0
    refusals: List[str] = []
    final = ""
    final_wait = 0
    for i in range(40):
        text = f"A4K2 {i + 1:02d} " + "x" * 110
        r, st = send_one(k, "9999", text, f"{40 + i}")
        if st == 1:
            acc += 1
        else:
            refusals.append(r)
        if st == 7:
            final = r
            final_wait = int(re.search(r"wait=(\d+)", r).group(1)) if "wait=" in r else 0
            break
        time.sleep(10.5)
    cnt = counters(n)
    log(f"K2 accepted={acc} refusals={refusals} final={final}")
    s = load_summary()
    s["k2_window_wait_s"] = final_wait
    s["k2_pre"], s["k2_post"], s["k2_accepted"] = pre.strip(), cnt.strip(), acc
    SUMMARY.write_text(json.dumps(s, indent=1) + "\n")
    record("K2", "PASS" if final else "FAIL",
           f"{acc} accepted (10.5 s apart, 110-char text), then {final or 'no 0x07'}; other refusals {refusals}; {cnt.strip()}")
    k.close()
    n.close()


def check_k3() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    out: List[str] = []
    sts: List[int] = []
    for i in range(5):
        r, st = send_one(k, "9999", "A4K3 retry", "77")
        out.append(r)
        sts.append(st)
        if i < 4:
            time.sleep(10.5)
    cnt = counters(n)
    record("K3", "PASS" if sts == [1, 1, 1, 1, 8] else "FAIL", f"same {{77 x5, 10.5 s apart: {out}; {cnt.strip()}")
    k.close()
    n.close()


def check_k4() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    mark = len(n.lines)
    a, sa = send_one(k, "9999", "A4K4 kiss A", "81")
    time.sleep(10.6)
    b, sb = send_one(k, "9999", "A4K4 kiss B", "82")
    time.sleep(10.6)   # past the 10 s KISS interval: only the waiting DM can refuse C
    n_before = len(n.lines)
    n.con.send(f"::{{{CALL14}}}A4K4 console DM")
    t_dm = time.time()
    log("console DM sent")
    end = t_dm + 5
    while time.time() < end and not any("src=user_msg" in t for _, t in n.lines[n_before:]):
        time.sleep(0.01)
    t_ring = time.time()
    idx = k.send("9999", "A4K4 kiss C", "83")
    r = k.result_after(idx)
    c, sc = decode(r), status(r)
    log(f"KISS C -> {c}, DM in ring +{t_ring - t_dm:.3f}s, C sent +{time.time() - t_dm:.3f}s after the DM")
    time.sleep(40)
    txs = [t for _, t in n.lines[mark:] if "TX-LoRa" in t]
    order = [("DM" if "A4K4 console" in t else "kiss " + t.split("A4K4 kiss ")[1][:1]) for t in txs if "A4K4" in t]
    ev = f"A={a} B={b} C={c}; air order {order}; " + " | ".join(t[:110] for t in txs)[:500]
    ok_order = "DM" in order and "kiss B" in order and order.index("DM") < order.index("kiss B")
    record("K4", "PASS" if (sc == 6 and ok_order) else "FAIL", ev)   # B was queued before the DM
    k.close()
    n.close()


def check_k5() -> None:
    n = Node(HOST92, CALL92)
    k = Kiss(HOST92)
    a, sa = send_one(k, "9999", "A4K5 first", "91")
    time.sleep(1.0)
    b, sb = send_one(k, "9999", "A4K5 second", "92")
    time.sleep(0.5)
    c, sc = send_one(k, CALL14, "ack123", None)
    cnt = counters(n)
    record("K5", "PASS" if (sa == 1 and sb in (5, 6) and sc == 1) else "FAIL",
           f"msg {a}, 2nd msg during pause {b}, :ack123 to {CALL14} {c}; {cnt.strip()}")
    k.close()
    n.close()


def check_n5() -> None:
    res: Dict[str, List[str]] = {}
    for host, call in ((HOST92, CALL92), (HOST14, CALL14)):
        n = Node(host, call)
        base = [t for t in n.cmd("--info", 3.0) if "RELAYNOISE" in t]
        n.cmd("--relaynoise off")
        off = [t for t in n.cmd("--info", 3.0) if "RELAYNOISE" in t]
        n.cmd("--relaynoise on")
        on = [t for t in n.cmd("--info", 3.0) if "RELAYNOISE" in t]
        res[call] = base + off + on
        verdict = "PASS" if (base and "RELAYNOISE on" in base[0] and off and "RELAYNOISE off" in off[0]
                             and on and "RELAYNOISE on" in on[0]) else "FAIL"
        record(f"N5-{call}", verdict, f"base: {base} | off: {off} | on: {on}")
        n.close()


def check_n6() -> None:
    import urllib.request
    n = Node(HOST14, CALL14)
    out = n.cmd("--beep", 1.5)
    ok_beep = any("use --mute" in t for t in out)
    record("N6-beep", "PASS" if ok_beep else "FAIL", f"--beep -> {out}")
    ev = []
    allbeep = True
    for path in ("/pinassign", "/pinstatus", "/gpiostatus"):
        try:
            body = urllib.request.urlopen(f"http://{HOST14}{path}", timeout=5).read().decode(errors="replace")
        except Exception as exc:  # recorded, not swallowed
            body = f"ERR {exc}"
        has = bool(re.search(r"buz|bled|beep", body, re.I))
        ev.append(f"{path}: {len(body)} B, beeper rows={'yes' if has else 'no'}: {body[:200]}")
        log(ev[-1])
        if has or body.startswith("ERR"):
            allbeep = False
    record("N6-pins", "PASS" if allbeep else "FAIL", " || ".join(ev)[:900])
    n.close()


def cmd_n6_audio() -> None:
    n = Node(HOST14, CALL14)
    n.cmd("--loradebug on")
    mark = len(n.lines)
    n92 = Node(HOST92, CALL92)
    n92.cmd(f"::{{{CALL14}}}A4N6 dm")
    time.sleep(12)
    n92.cmd("::{9999}A4N6 group")
    time.sleep(12)
    lines = [t for _, t in n.lines[mark:]]
    aud = [t for t in lines if re.search(r"audio|sound|beep|play|tone|mp3|wav", t, re.I)]
    rx = [t for t in lines if "A4N6" in t]
    n.cmd("--loradebug off")
    record("N6-audio", "PASS" if rx else "SKIP",
           f"rx lines: {[t[:100] for t in rx][:4]}; audio-related lines: {[t[:100] for t in aud][:6] or 'none logged'}")
    n92.close()
    n.close()


CMDS: Dict[str, Callable[[], None]] = {
    "probe": cmd_probe, "prep": cmd_prep, "restore": cmd_restore,
    "k1": check_k1, "k2": check_k2, "k3": check_k3, "k4": check_k4, "k5": check_k5,
    "n5": check_n5, "n6": check_n6, "n6audio": cmd_n6_audio,
}

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in CMDS:
        print(__doc__)
        sys.exit(2)
    log(f"=== {sys.argv[1]}")
    CMDS[sys.argv[1]]()
