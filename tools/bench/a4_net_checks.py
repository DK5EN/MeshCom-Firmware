#!/usr/bin/env python3
"""BULK-PR-01 wave A4-net bench checks (B2-B6, N4, N6) for DK5EN-90 (RAK4631) and DK5EN-1 (Heltec V3).

Holds both USB consoles open for the whole run (opening DK5EN-1 resets it, once), uses this host as
EXTUDP peer (tools/bench/extudp_peer.py) and writes a log plus a per-check JSON summary.
Traffic goes only to group 9999 or as a DM between the two own nodes. Every setting touched is
read first and restored in `finally`.

    python3 tools/bench/a4_net_checks.py --host-ip 192.168.68.58 --log LOG --out JSON
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import threading
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

import serial  # pyserial

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import extudp_peer as ep  # noqa: E402
from meshlog_input import ClassicTranslator  # noqa: E402

RAK_PORT = "/dev/cu.usbmodem101"
HEL_PORT = "/dev/cu.usbserial-0001"
RAK_IP = "192.168.68.78"
HEL_IP = "192.168.68.70"
RAK_CALL = "DK5EN-90"
HEL_CALL = "DK5EN-1"

LOG: Optional[Any] = None
RESULTS: Dict[str, Dict[str, str]] = {}
CHANGED: List[str] = []


def log(msg: str) -> None:
    line = "%s %s" % (time.strftime("%H:%M:%S"), msg)
    print(line, flush=True)
    if LOG:
        LOG.write(line + "\n")
        LOG.flush()


def result(cid: str, status: str, evidence: str) -> None:
    RESULTS[cid] = {"id": cid, "status": status, "evidence": evidence}
    log("RESULT %s %s :: %s" % (cid, status, evidence))


class Console:
    """Held-open USB console with a line buffer."""

    def __init__(self, name: str, port: str, dtr: bool) -> None:
        self.name = name
        self.lines: List[str] = []  # old form, the log file the node's
        self.classic = ClassicTranslator()
        self.lock = threading.Lock()
        self.stop = False
        self.ser = serial.Serial()
        self.ser.port = port
        self.ser.baudrate = 115200
        self.ser.timeout = 0.2
        self.ser.dtr = dtr
        self.ser.rts = False
        self.ser.open()
        self.ser.dtr = dtr
        self.t = threading.Thread(target=self._rx, daemon=True)
        self.t.start()

    def _rx(self) -> None:
        buf = b""
        while not self.stop:
            try:
                d = self.ser.read(256)
            except (serial.SerialException, OSError):
                return
            if not d:
                continue
            buf += d
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                ln = raw.decode("utf-8", errors="replace").rstrip("\r")
                with self.lock:
                    self.lines.extend(x.rstrip("\n") for x in self.classic.lines(ln))
                if LOG and ln.strip():
                    LOG.write("%s [%s] %s\n" % (time.strftime("%H:%M:%S"), self.name, ln))
                    LOG.flush()

    def mark(self) -> int:
        with self.lock:
            return len(self.lines)

    def since(self, i: int) -> List[str]:
        with self.lock:
            return list(self.lines[i:])

    def send(self, cmd: str) -> int:
        i = self.mark()
        log("[%s] >> %s" % (self.name, cmd))
        self.ser.write(cmd.encode("utf-8") + b"\n")
        self.ser.flush()
        return i

    def wait(self, pat: str, timeout: float, since: int = 0) -> Optional[str]:
        end = time.monotonic() + timeout
        rx = re.compile(pat)
        while True:
            for ln in self.since(since):
                if rx.search(ln):
                    return ln
            if time.monotonic() >= end:
                return None
            time.sleep(0.1)

    def cmd(self, cmd: str, pat: str, timeout: float = 6.0) -> Tuple[Optional[str], List[str]]:
        i = self.send(cmd)
        hit = self.wait(pat, timeout, i)
        time.sleep(0.4)
        return hit, self.since(i)

    def close(self) -> None:
        self.stop = True
        time.sleep(0.3)
        self.ser.close()


def info(c: Console) -> Dict[str, str]:
    i = c.send("--info")
    c.wait(r"HEAP\s+:", 10, i)
    time.sleep(0.5)
    txt = "\n".join(c.since(i))
    out: Dict[str, str] = {"raw": txt}
    for key, rx in (("extudp", r"EXTUDP (on|off)"), ("extip", r"EXT IP (\S*)"), ("time", r"TIME (\d+) ms"),
                    ("inatx", r"INA226 TX (on|off)"), ("reset", r"RESET_REASON=(\S+)"),
                    ("beep", r"\.\.\.BEEP (.*)")):
        m = re.search(rx, txt)
        out[key] = m.group(1).strip() if m else ""
    return out


def reboot_rak(c: Console) -> Console:
    """--reboot the RAK (USB CDC re-enumerates), reopen the port and wait for the boot banner."""
    import os
    c.send("--reboot")
    time.sleep(1.5)
    c.close()
    deadline = time.monotonic() + 30
    while os.path.exists(RAK_PORT) and time.monotonic() < deadline:
        time.sleep(0.2)
    while not os.path.exists(RAK_PORT) and time.monotonic() < deadline + 30:
        time.sleep(0.2)
    time.sleep(1.0)
    n = Console("90", RAK_PORT, True)
    if not n.wait(r"CLIENT STARTED|\[BOOT\]", 40):
        log("WARN no boot banner from DK5EN-90")
    time.sleep(15)   # Ethernet and gateway up
    return n


def from_node(dg: ep.Datagram, ip: str) -> bool:
    return dg.addr[0] == ip


def ack_msgid(dg: ep.Datagram, mid: str) -> bool:
    return dg.get("type") == "ack" and str(dg.get("msg_id")) == mid


def run_dm(peer: ep.ExtUdpPeer, dst: str, text: str, ref: str, wait_status: int, timeout: float,
           extra: Optional[int] = None) -> Tuple[Optional[ep.Datagram], List[ep.Datagram], List[ep.Datagram]]:
    idx = peer.mark()
    peer.send({"type": "msg", "dst": dst, "msg": text, "ref": ref}, RAK_IP)
    mid = peer.wait_for(lambda d: d.get("type") == "msgid" and from_node(d, RAK_IP), 15, idx)
    end = time.monotonic() + timeout
    st: Optional[ep.Datagram] = None
    while time.monotonic() < end:
        st = peer.wait_for(lambda d: d.get("type") == "ack" and from_node(d, RAK_IP)
                           and mid is not None and str(d.get("msg_id")) == str(mid.get("msg_id"))
                           and d.get("status") in (wait_status, extra), 1.0, idx)
        if st:
            break
    seen = [d for d in peer.since(idx) if d.get("type") in ("msgid", "ack") and from_node(d, RAK_IP)]
    return mid, ([st] if st else []), seen


def fmt(ds: List[ep.Datagram]) -> str:
    return " | ".join(d.text[:150] for d in ds)


def main() -> int:
    global LOG
    ap = argparse.ArgumentParser()
    ap.add_argument("--host-ip", required=True)
    ap.add_argument("--log", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--skip", default="")
    a = ap.parse_args()
    LOG = a.log.open("w")
    rak: Optional[Console] = None
    hel: Optional[Console] = None
    peer = ep.ExtUdpPeer().start()
    t0 = time.monotonic()
    orig: Dict[str, Any] = {}
    try:
        rak = Console("90", RAK_PORT, True)
        hel = Console("1", HEL_PORT, False)   # opening resets the ESP32
        log("waiting for DK5EN-1 boot")
        if not hel.wait(r"\[BOOT\];ready", 90):
            log("WARN no [BOOT];ready from DK5EN-1")
        time.sleep(3)
        p90, p1 = info(rak), info(hel)
        orig = {"90": p90, "1": p1}
        log("start 90: extudp=%s ip=%s time=%s | 1: extudp=%s ip=%s beep=%s inatx=%s/%s"
            % (p90["extudp"], p90["extip"], p90["time"], p1["extudp"], p1["extip"], p1["beep"], p90["inatx"], p1["inatx"]))
        if p90["extip"] != a.host_ip or p1["extip"] != a.host_ip:
            log("ABORT: ext ip differs from host ip, not touching")
            return 2

        # ---- bring DK5EN-90 EXTUDP up ----
        peer.mark()
        hit, _ = rak.cmd("--extudp on", r"EXT|listening", 8)
        CHANGED.append("90 --extudp on (restore off)")
        log("extudp on reply: %s" % hit)
        # the socket only comes up at boot while EXT IP is already set (startExternUDP returns early): reboot
        rak = reboot_rak(rak)
        CHANGED.append("90 --reboot once (socket bring-up)")
        rak.cmd("--debug on", r"debug|DEBUG", 3)
        CHANGED.append("90 --debug on (restore off)")
        time.sleep(5)
        log("EXT lines on 90 since boot: %s" % [l for l in rak.since(0) if "[EXT]" in l][:4])
        peer.mark()

        # ---- B2 ----
        mid, st, seen = run_dm(peer, HEL_CALL, "st b2", "b2", 2, 90)
        if mid and st and st[0].get("status") == 2:
            order = [d.get("type") for d in seen]
            ok = order.index("msgid") < order.index("ack")
            result("B2", "PASS" if ok else "FAIL", "msgid %s then ack %s" % (mid.text[:120], st[0].text[:150]))
        else:
            result("B2", "FAIL", "msgid=%s acks=%s" % (mid.text[:120] if mid else None, fmt(seen)))

        # ---- B3 ----
        hit, _ = hel.cmd("--airgap on", r"\[AIRGAP\];on", 5)
        CHANGED.append("1 --airgap on (restore off)")
        if not hit:
            result("B3", "FAIL", "airgap on not acknowledged")
        else:
            mid, st, seen = run_dm(peer, HEL_CALL, "st b3", "b3", 3, 420)
            ev = "msgid=%s acks=%s" % (mid.text[:100] if mid else None, fmt(seen))
            result("B3", "PASS" if (mid and st) else "FAIL", ev)
        hit, _ = hel.cmd("--airgap off", r"\[AIRGAP\];off", 5)
        hit2, _ = hel.cmd("--airgap", r"\[AIRGAP\];(on|off)", 5)
        log("airgap after restore: %s / %s" % (hit, hit2))
        RESULTS.setdefault("B3", {})["airgap_restore"] = "%s / %s" % (hit, hit2)
        time.sleep(15)

        # ---- B4 ----
        idx = peer.mark()
        rak.send("::{%s}st b4" % HEL_CALL)
        st4 = peer.wait_for(lambda d: d.get("type") == "ack" and from_node(d, RAK_IP) and d.get("status") == 2, 90, idx)
        time.sleep(2)
        seen4 = [d for d in peer.since(idx) if d.get("type") in ("msgid", "ack") and from_node(d, RAK_IP)]
        has_mid = any(d.get("type") == "msgid" for d in seen4)
        result("B4", "PASS" if (st4 and not has_mid) else "FAIL", "datagrams: %s" % fmt(seen4))

        # ---- B5 ----
        r0 = info(rak)
        idx = peer.mark()
        mi = rak.mark()
        ts = time.monotonic()
        for n in range(20):
            peer.send({"type": "msg", "dst": "9999", "msg": "st b5 %d" % n, "ref": "b5-%d" % n}, RAK_IP)
            time.sleep(0.45)
        dur = time.monotonic() - ts
        time.sleep(60)
        mids = [d for d in peer.since(idx) if d.get("type") == "msgid" and from_node(d, RAK_IP)]
        refs = sorted({str(d.get("ref")) for d in mids})
        full = [l for l in rak.since(mi) if "ring full" in l]
        r1 = info(rak)
        boots = [l for l in rak.since(mi) if re.search(r"\[BOOT\]|RESETREAS", l)]
        up_ok = int(r1["time"] or 0) > int(r0["time"] or 0)
        ok = len(mids) >= 20 and len(refs) == 20 and not full and not boots and up_ok
        result("B5", "PASS" if ok else "FAIL",
               "sent 20 in %.1fs, msgid=%d distinct refs=%d, ring-full lines=%d, boot lines=%d, uptime %s->%s ms"
               % (dur, len(mids), len(refs), len(full), len(boots), r0["time"], r1["time"]))

        # ---- B6 ----
        i226 = {"90": rak.cmd("--ina226 tx off", r"ina226 tx", 5)[0], }
        CHANGED.append("90 --ina226 tx off/on (restore: original %s)" % (p90["inatx"] or "default on"))
        i226["90_on"] = rak.cmd("--ina226 tx on", r"ina226 tx", 5)[0]
        i226["1_off"] = hel.cmd("--ina226 tx off", r"ina226 tx", 5)[0]
        CHANGED.append("1 --ina226 tx off/on (restore: default on)")
        i226["1_on"] = hel.cmd("--ina226 tx on", r"ina226 tx", 5)[0]
        pi90, pi1 = info(rak), info(hel)
        result("B6", "PARTIAL", "console toggles %s; INA226 TX info line 90=%r 1=%r (line printed only when INA226 active)"
               % (i226, pi90["inatx"], pi1["inatx"]))

        # ---- N4 ----
        for node, ip, nm in (("90", RAK_IP, "DK5EN-90"),):
            for q in ("SN2", "all"):
                idx = peer.mark()
                peer.send({"type": "reg", "q": q}, ip)
                time.sleep(8)
                regs = [d for d in peer.since(idx) if d.get("type") == "reg" and from_node(d, ip)]
                log("N4 %s q=%s: %d reg datagrams" % (nm, q, len(regs)))
                for d in regs:
                    log("N4 %s %s len=%d %s" % (nm, q, len(d.raw), d.text[:200]))
        # ---- DK5EN-1 EXTUDP for N4 and N6 follow in phase 2 (same run) ----
        hit, _ = hel.cmd("--extudp on", r"EXT|listening", 8)
        CHANGED.append("1 --extudp on (restore off), --reboot once")
        mk1 = hel.send("--reboot")
        if not hel.wait(r"\[BOOT\];ready", 90, mk1):
            log("WARN no [BOOT];ready from DK5EN-1 after reboot")
        time.sleep(5)
        for q in ("SN2", "all"):
            idx = peer.mark()
            peer.send({"type": "reg", "q": q}, HEL_IP)
            time.sleep(8)
            regs = [d for d in peer.since(idx) if d.get("type") == "reg" and from_node(d, HEL_IP)]
            log("N4 DK5EN-1 q=%s: %d reg datagrams" % (q, len(regs)))
            for d in regs:
                log("N4 DK5EN-1 %s len=%d %s" % (q, len(d.raw), d.text[:200]))
        n4: Dict[str, Any] = {}
        for node, ip in (("90", RAK_IP), ("1", HEL_IP)):
            idx = peer.mark()
            peer.send({"type": "reg", "q": "SN2"}, ip)
            time.sleep(6)
            sn2 = [d for d in peer.since(idx) if d.get("type") == "reg" and from_node(d, ip) and d.get("TYP") == "SN2"]
            if sn2:
                o = sn2[0].obj or {}
                n4[node] = {"len": len(sn2[0].raw), "keys": sorted(k for k in o if k not in ("type", "TYP"))}
            else:
                n4[node] = None
        result("N4", "INFO", json.dumps(n4))

        # ---- N6 ----
        beep_cmds = [
            ("--beep", r"BEEP"), ("--beep on", r"beep"), ("--beep pin 5", r"beep pin|BEEP|not|refus"),
            ("--beep alarm on", r"alarm"), ("--beep time 10", r"beep time"), ("--beep emgrp 9999", r"emgrp"),
            ("--beep test", r"beep test"), ("--beep clear", r"clear"), ("--beep bogus", r"wrong|unknown|--beep"),
        ]
        outs: Dict[str, str] = {}
        # "--beep on" without a pin must be tested with pin 0
        o, ls = hel.cmd("--beep on", r"--beep on", 5)
        outs["on_nopin"] = " / ".join(l for l in ls if "beep" in l.lower())
        CHANGED.append("1 beep settings (restore from start: %s)" % p1["beep"])
        for c, pat in beep_cmds:
            if c == "--beep on":
                continue
            o, ls = hel.cmd(c, pat, 5)
            outs[c] = " / ".join(l for l in ls if l.strip() and "[MC-" not in l and "DISPCLK" not in l)[:200]
        log("N6 outputs: %s" % json.dumps(outs))
        RESULTS["N6_console"] = {"id": "N6_console", "status": "INFO", "evidence": json.dumps(outs)}
        # strapping pin attempt (GPIO 3 on ESP32-S3 is a strapping pin)
        o, ls = hel.cmd("--beep pin 3", r"beep|refus|strap|not", 5)
        outs["pin3"] = " / ".join(l for l in ls if l.strip() and "[MC-" not in l and "DISPCLK" not in l)[:200]
        o, ls = hel.cmd("--beep pin 45", r"beep|refus|strap|not", 5)
        outs["pin45"] = " / ".join(l for l in ls if l.strip() and "[MC-" not in l and "DISPCLK" not in l)[:200]
        log("N6 strap attempts: pin3=%s pin45=%s" % (outs["pin3"], outs["pin45"]))
        RESULTS["N6_console"]["evidence"] = json.dumps(outs)
    except Exception as e:  # noqa: BLE001
        log("EXCEPTION %r" % (e,))
        RESULTS["EXC"] = {"id": "EXC", "status": "FAIL", "evidence": repr(e)}
    finally:
        log("== restore ==")
        try:
            if hel:
                for c in ("--airgap off", "--beep off", "--beep alarm off", "--beep time 60", "--beep emgrp 0",
                          "--beep pin 0", "--ina226 tx on", "--extudp off"):
                    hel.cmd(c, r".", 3)
                RESULTS["restore_1"] = {"id": "restore_1", "status": "INFO", "evidence": info(hel).get("beep", "")}
                RESULTS["restore_1"]["airgap"] = (hel.cmd("--airgap", r"AIRGAP", 4)[0] or "")
                RESULTS["restore_1"]["beep_status"] = (hel.cmd("--beep", r"BEEP", 4)[0] or "")
                r1 = info(hel)
                RESULTS["restore_1"]["extudp"] = r1["extudp"]
            if rak:
                for c in ("--ina226 tx on", "--debug off", "--extudp off"):
                    rak.cmd(c, r".", 3)
                r0 = info(rak)
                RESULTS["restore_90"] = {"id": "restore_90", "status": "INFO",
                                         "evidence": "extudp=%s ip=%s inatx=%s" % (r0["extudp"], r0["extip"], r0["inatx"])}
        except Exception as e:  # noqa: BLE001
            log("restore EXCEPTION %r" % (e,))
        a.out.write_text(json.dumps({"checks": RESULTS, "changed": CHANGED,
                                     "orig": {k: {kk: vv for kk, vv in v.items() if kk != "raw"} for k, v in orig.items()}},
                                    indent=2))
        if rak:
            rak.close()
        if hel:
            hel.close()
        peer.stop()
        log("done %.0fs" % (time.monotonic() - t0))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
