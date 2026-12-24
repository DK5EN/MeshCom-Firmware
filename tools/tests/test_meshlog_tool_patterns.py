"""LOG-FORMAT-01: what our tools search in a log is still there.

Every `mlog()` call in src/ is formatted by the firmware's own formatter with plausible values,
translated back as the tools do it, and searched with the patterns of the tools. `FOUND` names the
pattern, the tool that holds it, the event that writes the line now and a line of the old firmware.
`GONE` names the patterns no converted call can produce any more, with the reason.

The table is kept by hand: a tool that gets a new marker on a log line gets a row here. Answers to
commands are not written through mlog() and are not in it.
"""

from __future__ import annotations

import importlib
import re
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

import pytest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools"
for path in (ROOT, TOOLS, TOOLS / "tests"):
    sys.path.insert(0, str(path))

import test_meshlog_calls as calls  # noqa: E402

from tools.meshlog import classic  # noqa: E402


class Row(NamedTuple):
    tool: str  # file below tools/
    pattern: str  # as written there
    events: str  # blank-separated events that can write the line
    old: str  # a line of the firmware before LOG-FORMAT-01
    given: dict = {}  # values this case needs, by name
    literal: bool = False  # the tool searches the text itself, not a regular expression
    module: str = ""  # pattern is the name of a compiled expression of this module


class Gone(NamedTuple):
    tool: str
    pattern: str
    old: str
    reason: str
    literal: bool = False
    module: str = ""


_ID = "1A2B3C4D"
_PKT = {"type": ":", "src": "DK5EN-90", "path": "DK5EN-90", "dst": "9999"}
_LOG = {"via": "log", **_PKT}

FOUND: list[Row] = [
    # ---- boot, reset, readiness
    Row("bench/dtr_replay.py", r"\[BOOT\];ready", "sys.ready", "[BOOT];ready;ms;9000;ip;0"),
    Row("bench/gw_net_matrix.py", r"\[BOOT\];ready", "sys.ready", "[BOOT];ready;ms;9000;ip;0"),
    Row("bench/a4_net_checks.py", r"CLIENT STARTED|\[BOOT\]", "sys.ready", "CLIENT STARTED"),
    Row("bench/toggle_soak.py", r"\[BOOT\][; ]ready|CLIENT STARTED", "sys.ready", "CLIENT STARTED"),
    Row(
        "bench/toggle_soak.py",
        r"RESET_REASON=|RESETREAS=|rst:0x|CLIENT SETUP|\[BOOT\] RESET",
        "sys.boot",
        "[BOOT] RESETREAS=0x4",
    ),
    Row(
        "bench/rm_strict_bench.py",
        "[BOOT];ready",
        "sys.ready",
        "[BOOT];ready;ms;9000;ip;0",
        literal=True,
    ),
    Row(
        "bench/identity_guard.py",
        "[BOOT];ready",
        "sys.ready",
        "[BOOT];ready;ms;9000;ip;0",
        literal=True,
    ),
    Row("bench/au_gate_burst.py", r"RESET_REASON=", "sys.boot", "[BOOT] RESET_REASON=4 PANIC"),
    Row("bench/dtr_replay.py", r"RESET_REASON", "sys.boot", "[BOOT] RESET_REASON=4 PANIC"),
    Row("soakstatus.py", r"\[BOOT\] RESET_REASON=", "sys.boot", "[BOOT] RESET_REASON=4 PANIC"),
    Row("soakstatus.py", r"^CLIENT SETUP$", "sys.boot", "CLIENT SETUP"),
    Row(
        "bench/gwbench/gwguard.py",
        r"(?:\[BOOT\]|\.\.\.BOOT)\s+RESET_REASON=|\[BOOT\];loopstack;",
        "sys.boot",
        "[BOOT] RESET_REASON=4 PANIC",
    ),
    Row(
        "bench/ota_regression.py",
        r"\[BOOT\];ready;ms;(?P<ms>\d+);ip;(?P<ip>\d+)",
        "sys.ready",
        "[BOOT];ready;ms;9000;ip;0",
    ),
    Row(
        "bench/ota_regression.py",
        r"\[WIFI\];event;got_ip;ms;(?P<ms>\d+)",
        "wifi.state",
        "[WIFI];event;got_ip;ms;9000",
    ),
    Row(
        "reclaim_eval.py",
        r"\[INIT\]\.\.\.build (?P<build>[^\n]+)",
        "sys.boot",
        "2026-10-12 10:00:00 [INIT]...build Oct 12 2026 / 10:00:00",
    ),
    Row(
        "bench/tdeck_cdc_portopen.py",
        "RESET_REASON=4",
        "sys.boot",
        "[BOOT] RESET_REASON=4 PANIC",
        {"reset": 4},
        literal=True,
    ),
    Row(
        "bench/tdeck_cdc_portopen.py",
        "[BOOT];init;sd;0;",
        "sys.boot",
        "[BOOT];init;sd;0;touch;1",
        {"sd": 0},
        literal=True,
    ),
    Row(
        "bench/tdeck_cdc_portopen.py",
        ";kb;0;",
        "sys.boot",
        "[BOOT];init;sd;1;touch;1;touch_tries;1;kb;0;",
        {"kb": 0},
        literal=True,
    ),
    # ---- injected keys (the key code is not written any more)
    Row(
        "bench/tdeck_harness.py",
        r"\[KEY\];(?:27|\?);ms;\d+;src;inject",
        "ui.key",
        "[KEY];27;ms;1;src;inject",
    ),
    Row(
        "bench/tdeck_harness.py",
        r"\[KEY\];(?:78|\?);ms;\d+;src;inject",
        "ui.key",
        "[KEY];78;ms;1;src;inject",
    ),
    # ---- heap, loop, instrumentation
    Row("bench/heap_idle.py", r"\[HEAP\]", "sys.heap", "[HEAP];10:00:00;1;2;3;(mon)"),
    Row("bench/heap_idle.py", r"\[PSRM\]", "sys.heap", "[PSRM];10:00:00;4;(mon)"),
    Row(
        "berglog.py",
        r"(?P<a>\d+)[; ](?P<b>\d+)[; ](?P<c>\d+)[; ]",
        "sys.heap",
        "[HEAP];10:00:00;1;2;3;(mon)",
    ),
    Row(
        "berglog.py",
        r"^\[INSTR-LOOP\] gap ms (?P<gap>\d+) in (?P<section>\S+) ",
        "instr.loop_gap",
        "[INSTR-LOOP] gap ms 500 in web section_ms 400 sections_ms 450",
    ),
    Row(
        "bench/ota_lowheap_trigger.py",
        "[INSTR-HEAP]",
        "instr.heap",
        "[INSTR-HEAP];up_s;1;ifree;2",
        literal=True,
    ),
    Row(
        "bench/heaptimeline.py",
        r"\[(INSTR-[A-Z]+|AU)\](.*)$",
        "instr.heap_step",
        "[INSTR-STEP];t_ms;1;dir;down",
    ),
    Row(
        "bench/onrx_matrix.py",
        r"\[INS\] ONRX\s+(\S.*)$",
        "instr.onrx",
        "[INS] ONRX seq=1 total_us=2",
    ),
    Row(
        "bench/onrx_matrix.py",
        r"\[INS\] (?:ONRX_READY|UARTTXBUF)",
        "instr.onrx_ready",
        "[INS] ONRX_READY",
    ),
    Row(
        "bench/onrx_matrix.py",
        r"\[INS\] UARTTXBUF\s+(\S.*)$",
        "instr.onrx_ready",
        "[INS] UARTTXBUF bytes=4096 ok=1",
    ),
    Row(
        "bench/clock_drift.py",
        r"\[(CLOCK|DISPCLK|OLEDSHOT|TDSHOT|CET)\][;\s]+(.*)$",
        "instr.clock_stat",
        "[CLOCK];stat;epoch;1;ms;2",
    ),
    Row(
        "bench/clock_drift.py",
        r"\[(CLOCK|DISPCLK|OLEDSHOT|TDSHOT|CET)\][;\s]+(.*)$",
        "clock.cet",
        "[CET];tx;age_s;1",
    ),
    Row(
        "bench/clock_drift.py",
        r"\[(CLOCK|DISPCLK|OLEDSHOT|TDSHOT|CET)\][;\s]+(.*)$",
        "instr.disp_clock",
        "[DISPCLK];skip;why",
    ),
    Row("bench/oled_harness.py", r"\[OLED\];frame", "disp.frame", "[OLED];frame;us;1"),
    Row("bench/oled_harness.py", r"\[OLED\];skip", "disp.frame", "[OLED];skip;n;1", {"skip": 1}),
    # ---- network
    Row(
        "soakstatus.py",
        r"\[WIFI\];\w+;down;",
        "wifi.state",
        "[WIFI];sta;down;sta;1",
        {"to": "down"},
    ),
    Row("soakstatus.py", r"\[GW\];keep;tx;ok;", "gw.keep", "[GW];keep;tx;ok;1;ms;2"),
    Row(
        "bench/gw_net_matrix.py",
        r"\[GW\];keep;tx;ok;1;ms;(\d+)",
        "gw.keep",
        "[GW];keep;tx;ok;1;ms;2",
        {"ok": 1},
    ),
    Row(
        "bench/gw_net_matrix.py",
        r"\[GW\];srv;(\w+);host;([^;\s]+);path;(\w+);ms;(\d+)",
        "gw.server",
        "[GW];srv;a;host;h.example;path;wifi;ms;1",
    ),
    Row(
        "bench/gw_net_matrix.py",
        r"\[GW\];rx;type;(BEAT|CONF)",
        "gw.rx",
        "[GW];rx;type;BEAT;len;1;ms;2",
        {"kind": "BEAT"},
    ),
    Row(
        "bench/gw_net_matrix.py",
        r"\[NTP\];ok;epoch;(\d+);rtt;(\d+)",
        "clock.ntp",
        "[NTP];ok;epoch;1;rtt;2",
    ),
    Row(
        "bench/gw_net_matrix.py",
        r"\[NTP\];(timeout|txfail|kod)",
        "clock.fail",
        "[NTP];timeout;ip;x",
        {"what": "ntp"},
    ),
    Row(
        "berglog.py",
        r"^\[NTP\];ok;epoch;(?P<epoch>\d+);rtt;(?P<rtt>\d+)",
        "clock.ntp",
        "[NTP];ok;epoch;1;rtt;2",
    ),
    Row(
        "serial_monitor.py",
        r"TimeClient no (?:update|force update) possible",
        "clock.ntp",
        "TimeClient no update possible --> CPU-Mode",
    ),
    Row(
        "serial_monitor.py",
        r"TimeClient now \(UTC\)",
        "clock.ntp",
        "TimeClient now (UTC): 10:00:00",
    ),
    Row(
        "serial_monitor.py", r"\[UDP\] Heartbeat timeout", "udp.fail", "[UDP] Heartbeat timeout 90s"
    ),
    Row(
        "serial_monitor.py",
        r"\[WIFI-DBG\]\s+(.*)",
        "udp.fail udp.state",
        "[WIFI-DBG] resetMeshComUDP: WiFi disconnected",
    ),
    Row(
        "serial_monitor.py",
        r"resetMeshComUDP",
        "udp.fail udp.state",
        "[WIFI-DBG] resetMeshComUDP: WiFi disconnected",
    ),
    Row(
        "bench/web_stall_client.py",
        r"\[WEB\];tx;(abort|done);(.*)$",
        "web.tx",
        "[WEB];tx;done;sent;1;ms;2;flushes;3",
    ),
    Row(
        "bench/web_stall_client.py",
        r"\[WEB\];tx;(abort|done);(.*)$",
        "web.fail",
        "[WEB];tx;abort;stall;sent;1;ms;2;errno;3",
    ),
    Row("bench/eth03_probe.py", "[EXT] Inc:", "ext.rx", "[EXT] Inc: {x}", literal=True),
    Row(
        "bench/eth03_probe.py",
        r"\[EXT\];rx;len;\d+;stack_hwm;(\d+);",
        "ext.rx",
        "[EXT];rx;len;1;stack_hwm;2;ms;3",
    ),
    Row("bench/eth03_probe.py", "RESETREAS=", "sys.boot", "[BOOT] RESETREAS=0x4", literal=True),
    # ---- remote management
    Row("bench/rm_strict_bench.py", "[RM];reject;", "rm.reject", "[RM];reject;tag", literal=True),
    Row("bench/rm_strict_bench.py", "reject;tag", "rm.reject", "[RM];reject;tag", literal=True),
    Row(
        "bench/rm_strict_bench.py",
        "reject;lockout",
        "rm.reject",
        "[RM];reject;lockout",
        literal=True,
    ),
    Row(
        "bench/rm_strict_bench.py",
        "reject;disabled",
        "rm.reject",
        "[RM];reject;disabled",
        literal=True,
    ),
    # ---- packet lines
    Row("nbrhopcheck.py", r"\[LOG\] +\d+ ", "rx.pkt", "[LOG] 060 : x1A2B3C4D", _LOG),
    Row(
        "soakstatus.py",
        r"\[LOG\]\s+\d+\s+\S+\s+x[0-9A-Fa-f]{8}\b",
        "rx.pkt",
        "[LOG] 060 : x1A2B3C4D",
        _LOG,
    ),
    Row(
        "nbrrelay.py",
        r"\[LOG\] (\d{3}) ([:!@]) x([0-9A-F]{8}) H(\d\d) S\d T\d M\d\d (\S+?)>(\S*?)(?:[:!@])?.*?DUP:(\w) OWN:(\S+) t=(\d+)",
        "rx.pkt",
        "[LOG] 060 : x1A2B3C4D H02 S0 T0 M00 DK5EN-90>9999:hi HW:43 MOD:3/8 FCS:1A FW:35:p LH:43 -90/5 DUP:n OWN:- t=1",
        {**_LOG, "hop": 2, "mesh": 0, "srv": 0, "track": 0},
    ),
    Row(
        "bench/own_echo_bench.py",
        r"\[LOG\] \S+ : x([0-9A-F]{8}) (?:\S+ ){4}([^\s>]+)>([^\s:]+):(.*)",
        "rx.pkt",
        "[LOG] 060 : x1A2B3C4D H02 S0 T0 M00 DK5EN-90>9999:hi HW:43",
        _LOG,
    ),
    Row(
        "bench/mc5_mesh.py",
        r"\[LOG\]\s+012 A x([0-9A-F]{8}) H\w\w x([0-9A-F]{8})",
        "rx.pkt",
        "[LOG] 012 A x1A2B3C4D H05 x1A2B3C4D 01 02",
        {"via": "log", "type": "A"},
    ),
    Row(
        "bench/oled_harness.py",
        r"\[LOG\] (?:\d{3} @|RLY|TX) |MH-LoRa|RX-LoRa|TX-LoRa",
        "rx.pkt",
        "MH-LoRa: x",
        {"via": "mh", **_PKT},
    ),
    Row(
        "bench/tdeck_harness.py",
        r"TX-LoRa|RX-LoRa|MH-LoRa|OnTXDone|\[LOG\] (?:\d{3} @|RLY|TX) ",
        "tx.pkt",
        "TX-LoRa: x",
        {"via": "rf", **_PKT},
    ),
    Row(
        "soakstatus.py",
        r"\b(NEW-TXT|TX-LoRa\d?|TX-UDP)\b",
        "tx.pkt",
        "TX-LoRa: x",
        {"via": "rf", **_PKT},
    ),
    Row("soakstatus.py", r"\bRX-UDP\b", "rx.pkt", "RX-UDP: x", {"via": "udp", **_PKT}),
    Row(
        "bench/mc5_mesh.py",
        r"\[LOG\]\s+TX\s+x([0-9A-F]{8})\s+:\s+H(\d\d)\s.*?src=(\w)",
        "tx.start",
        "[LOG] TX x1A2B3C4D : H02 prio=1 src=o wait=1 q=1 cad=0 len=9 t=1",
        {"type": ":", "hop": 2},
    ),
    Row(
        "nbrrelay.py",
        r"\[LOG\] TX x([0-9A-F]{8}) ([:!@]) H(\d\d) prio=(\d) src=(\w) wait=(\d+) q=(\d+) cad=(\d+) len=(\d+) t=(\d+)",
        "tx.start",
        "[LOG] TX x1A2B3C4D : H02 prio=1 src=o wait=1 q=1 cad=0 len=9 t=1",
        {"type": ":", "hop": 2, "prio": 1},
    ),
    Row(
        "nbrrelay.py",
        r"\[LOG\] RLY x([0-9A-F]{8}) ([:!@]) H(\d\d) q=(\w+) prio=(-?\d+) slot=(-?\d+)",
        "relay.queue",
        "[LOG] RLY x1A2B3C4D : H02 q=ok prio=1 slot=2",
        {"type": ":", "hop": 2},
    ),
    Row(
        "soakstatus.py",
        r"\[LOG\] TX x(?P<msgid>[0-9A-Fa-f]{8})\b.*?\bsrc=(?P<src>[org])\b",
        "tx.start",
        "[LOG] TX x1A2B3C4D : H02 prio=1 src=o",
        {"src": "o"},
    ),
    Row("soakstatus.py", r"\[LOG\] ERR ", "rx.drop", "[LOG] ERR rssi=-90 snr=1 len=9 ferr=0 t=1"),
    Row(
        "soakstatus.py",
        r"\[LOG\] STAT util=(?P<util>\d+) rx=(?P<rx>\d+) tx=(?P<tx>\d+) ",
        "ring.stat",
        "[LOG] STAT util=1 rx=2 tx=3 newid=4",
    ),
    Row(
        "reclaim_eval.py",
        r"drop=(?P<drop>[\d/]+) .*?heap=(?P<heap>\d+) .*?up=(?P<up>\d+)",
        "ring.stat",
        "drop=0/0 ifree=1 heap=2 q=0 up=3",
    ),
    Row(
        "berglog.py",
        r"\[LOG\] GWU x(?P<msgid>[0-9A-Fa-f]{8}) (?P<type>\S) ",
        "gw.pkt",
        "10:00:00 [LOG] GWU x1A2B3C4D : H02 t=1",
        {"type": ":"},
    ),
    # ---- berglog.py: its expressions are built from parts, so they are taken from the module
    Row(
        "berglog.py",
        "RE_APRS",
        "rx.pkt",
        "10:00:00 [LOG] 060 : x1A2B3C4D H02 S0 T0 M00 DK5EN-90>9999:hi HW:43 MOD:3/8 FCS:11E7 FW:35:p LH:43",
        {**_LOG, "hop": 2, "mesh": 0, "srv": 0, "track": 0, "mod": 3, "dupflag": "n", "own": "-"},
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_ACK12",
        "rx.pkt",
        "10:00:00 [LOG] 012 A x1A2B3C4D H05 x1A2B3C4D 01 02",
        {"via": "log", "type": "A", "dupflag": "n", "own": "-"},
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_ACK7",
        "rx.pkt",
        "10:00:00 [LOG] 007 A x1A2B3C4D H05 01",
        {"via": "log", "type": "A", "dupflag": "n", "own": "-"},
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_TX",
        "tx.start",
        "10:00:00 [LOG] TX x1A2B3C4D : H02 prio=1 src=o wait=1 q=1 cad=0 len=9 t=1",
        {"type": ":", "hop": 2, "src": "o"},
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_RLY",
        "relay.queue",
        "10:00:00 [LOG] RLY x1A2B3C4D : H02 q=ok prio=1 slot=2",
        {"type": ":", "hop": 2},
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_ERR",
        "rx.drop",
        "10:00:00 [LOG] ERR rssi=-90 snr=1 len=9 ferr=0 t=1",
        module="berglog",
    ),
    Row(
        "berglog.py",
        "RE_GWU",
        "gw.pkt",
        "10:00:00 [LOG] GWU x1A2B3C4D : H02 t=1",
        {"type": ":", "hop": 2},
        module="berglog",
    ),
    # ---- ring, dedup, acks, radio
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] RX_DEDUP_NEW msg_id=([0-9A-F]{8})",
        "rx.dedup",
        "[MC-DBG] RX_DEDUP_NEW msg_id=1A2B3C4D",
        {"what": "new"},
    ),
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] RX_DEDUP_DUP msg_id=([0-9A-F]{8}) slot=(\d+)",
        "rx.dedup",
        "[MC-DBG] RX_DEDUP_DUP msg_id=1A2B3C4D slot=1",
        {"what": "dup"},
    ),
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] RX_DEDUP_ADD msg_id=([0-9A-F]{8}) srv=(\d) slot=(\d+)/(\d+)",
        "rx.dedup",
        "[MC-DBG] RX_DEDUP_ADD msg_id=1A2B3C4D srv=0 slot=1/2",
        {"what": "add", "srv": 0},
    ),
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] RING_WRITE slot=(\d+) type=([0-9A-F]{2}) status=([0-9A-F]{2}) ",
        "ring.add",
        "[MC-DBG] RING_WRITE slot=1 type=3A status=01 len=4",
        {"type": ":"},
    ),
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] RING_PRIO slot=(\d+) prio=(\d+)",
        "ring.add",
        "[MC-DBG] RING_PRIO slot=1 prio=2",
    ),
    Row(
        "traceharvest.py",
        r"\[MC-DBG\] ACK_RECEIVED retid=(\d+) msg_id=([0-9A-F]{8})",
        "ring.debug",
        "[MC-DBG] ACK_RECEIVED retid=1 msg_id=1A2B3C4D",
        {"why": "ack"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+ACK_RECEIVED\s+retid=(\d+)\s+msg_id=([0-9A-Fa-f]+)",
        "ring.debug",
        "[MC-DBG] ACK_RECEIVED retid=1 msg_id=1A2B3C4D",
        {"why": "ack"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+RETRANSMIT_GIVEUP",
        "ring.stop",
        "[MC-DBG] RETRANSMIT_GIVEUP retries=3 msg_id=1A2B3C4D",
        {"why": "giveup"},
    ),
    Row(
        "soakstatus.py",
        r"\[MC-DBG\] RETRANSMIT_GIVEUP_DM msg_id=(?P<msgid>[0-9A-Fa-f]{8}) dest=(?P<dest>\S+)",
        "ring.stop",
        "[MC-DBG] RETRANSMIT_GIVEUP_DM msg_id=1A2B3C4D dest=DK5EN-1",
        {"why": "giveup", "what": "dm"},
    ),
    Row(
        "soakstatus.py",
        r"\[RETX\] DM-ACK for retid:(?P<retid>\d+) stop retransmit msg-id:(?P<msgid>[0-9A-Fa-f]{8})",
        "ring.stop",
        "[RETX] DM-ACK for retid:1 stop retransmit msg-id:1A2B3C4D",
        {"why": "dm_ack"},
    ),
    Row(
        "bench/mc5_mesh.py",
        r"\[RETX\] DM-ACK for retid:\d+ stop retransmit msg-id:([0-9A-F]{8})",
        "ring.stop",
        "[RETX] DM-ACK for retid:1 stop retransmit msg-id:1A2B3C4D",
        {"why": "dm_ack"},
    ),
    Row(
        "bench/relay_latency_bench.py",
        r"\[RETX\] DM-ACK for retid:\d+ stop retransmit msg-id:([0-9A-F]{8})",
        "ring.stop",
        "[RETX] DM-ACK for retid:1 stop retransmit msg-id:1A2B3C4D",
        {"why": "dm_ack"},
    ),
    Row(
        "bench/own_echo_bench.py",
        r"\[RETX\] echo on READY slot, released retid:(\d+)(?: msg-id:([0-9A-F]{8}))?",
        "ring.stop",
        "[RETX] echo on READY slot, released retid:1 msg-id:1A2B3C4D",
        {"why": "echo"},
    ),
    Row(
        "soakstatus.py",
        r"\[RETX\] PNRETRY k=(?P<k>\d+) msg-id:(?P<msgid>[0-9A-Fa-f]{8})",
        "ring.retx",
        "[RETX] PNRETRY k=1 msg-id:1A2B3C4D",
        {"kind": "PNRETRY"},
    ),
    Row(
        "soakstatus.py",
        r"\[RETX\] PN echo, wait restarted retid:\d+",
        "ring.retx",
        "[RETX] PN echo, wait restarted retid:1",
        {"state": "wait"},
    ),
    Row(
        "soakstatus.py",
        r"\[RETX\] PN already acked, stop retid:(?P<retid>\d+) msg-id:(?P<msgid>[0-9A-Fa-f]{8})",
        "ring.stop",
        "[RETX] PN already acked, stop retid:1 msg-id:1A2B3C4D",
    ),
    Row(
        "soakstatus.py",
        r"\[RETX\] server ACK for retid:(?P<retid>\d+) stop retransmit msg-id:(?P<msgid>[0-9A-Fa-f]{8})",
        "ring.stop",
        "[RETX] server ACK for retid:1 stop retransmit msg-id:1A2B3C4D",
    ),
    Row(
        "soakstatus.py",
        r"\[UDP-MSGID\]\s*ack_msg_id:(?P<msgid>[0-9A-Fa-f]{8})\b.*?\bACK\W*02",
        "msg.ack",
        "[UDP-MSGID] ack_msg_id:1A2B3C4D ACK...02",
        {"by": "udp", "status": 2},
    ),
    Row(
        "soakstatus.py",
        r"\[ACK-MSGID\]\s*ack_msg_id:(?P<msgid>[0-9A-Fa-f]{8})\b",
        "msg.ack",
        "[ACK-MSGID] ack_msg_id:1A2B3C4D",
    ),
    Row(
        "soakstatus.py",
        r"\[RX\] PNREPEAT msg-id:(?P<msgid>[0-9A-Fa-f]{8})",
        "rx.drop",
        "[RX] PNREPEAT msg-id:1A2B3C4D",
        {"why": "pn_repeat"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-SM\]\s+(\w+)\s*->\s*(\w+)\s+rc=(-?\d+)",
        "rx.state radio.state tx.gate radio.cad",
        "[MC-SM] RX_LISTEN -> RX_PROCESS rc=0",
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+CAD_SCAN\s+result=(-?\d+)",
        "radio.cad",
        "[MC-DBG] CAD_SCAN result=0",
        {"res": "scan"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+CAD_FALSE_POSITIVE",
        "radio.cad",
        "[MC-DBG] CAD_FALSE_POSITIVE",
        {"res": "false_positive"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+RING_STATUS\s+queued=(\d+)\s+pending=(\d+)\s+retrying=(\d+)\s+done=(\d+)",
        "ring.state",
        "[MC-DBG] RING_STATUS queued=1 pending=2 retrying=3 done=4",
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+RING_OVERFLOW\s+buf=(\w+)",
        "ring.drop",
        "[MC-DBG] RING_OVERFLOW buf=udp lost=1",
        {"why": "full"},
    ),
    Row(
        "reclaim_eval.py",
        r"RING_OVERFLOW buf=(?P<buf>\w+)(?: lost=(?P<lost>\d+))?",
        "ring.drop",
        "a b RING_OVERFLOW buf=udp lost=1",
        {"why": "full"},
    ),
    Row(
        "reclaim_eval.py",
        r"BLEtoPhone RingBuff added .* lost=(?P<lost>-?\d+)",
        "ble.stat",
        "a b <x>BLEtoPhone RingBuff added len=1 unread=2 lost=3",
        {"ring": "to_phone"},
    ),
    Row(
        "serial_monitor.py",
        r"\[MC-DBG\]\s+CHANNEL_UTIL\s+rx=(\d+)ms\s+tx=(\d+)ms\s+util=(\d+)%",
        "radio.util",
        "[MC-DBG] CHANNEL_UTIL rx=1ms tx=2ms util=3%",
    ),
    Row(
        "logharvest.py",
        r"CRC_PAYLOAD\[(\d+)\]:\s+((?:[0-9A-F]{2} ?)+)",
        "rx.debug",
        "[MC-DBG] CRC_PAYLOAD[2]: 1A 2B",
        {"what": "crc_payload", "hex": "1A2B"},
    ),
    Row(
        "logharvest.py",
        r"\[MC-TEST\] (RX|TX)_FRAME len=(\d+)(?: rssi=(-?\d+) snr=(-?\d+))? hex=([0-9A-F]+)",
        "instr.frame",
        "[MC-TEST] RX_FRAME len=2 rssi=-90 snr=1 hex=1A2B",
        {"hex": "1A2B"},
    ),
    Row(
        "logharvest.py",
        r"\[MC-TEST\] CAPTURE_DROPPED n=(\d+)",
        "instr.frame",
        "[MC-TEST] CAPTURE_DROPPED n=1",
        {"why": "dropped"},
    ),
    # ---- position filter
    Row(
        "gps/pos_kf_eval.py",
        r"\[POSINFO\]\.\.\.one-shot set - distance > ",
        "pos.shot",
        "[POSINFO]...one-shot set - distance > 50.0m (61.0)",
        {"why": "distance"},
    ),
    # ---- MC5 frames
    Row(
        "bench/mc5_mesh.py",
        r"\[MC5\];tx;id;([0-9A-F]{8});len4;(\d+)",
        "mc5.tx",
        "[MC5];tx;id;1A2B3C4D;len4;9",
    ),
    Row(
        "bench/mc5_mesh.py",
        r"\[MC5\];rx4;id;([0-9A-F]{8});res;handed;len4;(\d+);relays;(\d+)",
        "mc5.rx",
        "[MC5];rx4;id;1A2B3C4D;res;handed;len4;9;relays;1",
        {"res": "handed"},
    ),
    Row(
        "bench/mc5_piggyback.py",
        r"\[MC5\];skip;id;([0-9A-F]{8});why;(\w+)",
        "mc5.drop",
        "[MC5];skip;id;1A2B3C4D;why;x",
        {"what": "skip"},
    ),
]

GONE: list[Gone] = [
    Gone(
        "berglog.py",
        "[BEAT] Heartbeat from server",
        " [BEAT] Heartbeat from server",
        "merged into gw.rx kind=BEAT, read as the [GW];rx;type;BEAT line",
        literal=True,
    ),
    Gone("berglog.py", "LOOP GATEWAY", "LOOP GATEWAY actions UDP received", "removed, no event"),
    Gone(
        "bench/dtr_replay.py",
        "BUTTON single",
        "BUTTON single press last:7",
        "removed, SingleClick stays",
    ),
    Gone(
        "bench/own_echo_bench.py",
        r"checkOwnTx:([0-9A-F]{8}) own_msg_id",
        "checkOwnTx:0000001A own_msg_id:0000001A",
        "removed; the echo line carries msg-id now",
    ),
    Gone(
        "logreport/health/node_baseline.py",
        "OWN-TX-CHECK-UDP",
        "OWN-TX-CHECK-UDP msg_id:0000001A check:7",
        "removed, no event",
    ),
    Gone(
        "logreport/timesignal/extract_cet.py",
        "OWN-TX-CHECK",
        "OWN-TX-CHECK-UDP msg_id:0000001A check:7",
        "removed, no event",
    ),
    Gone(
        "logreport/health/node_baseline.py",
        "...POWER",
        "...POWER (FLASH): 7 dBm",
        "removed, no event",
        literal=True,
    ),
    Gone(
        "bench/tdeck_harness.py",
        r"\[ MAP \]\.\.\.check add call: (\S+)",
        "[ MAP ]...check add call: x",
        "removed; map_persist_check is inconclusive without it",
    ),
    Gone(
        "bench/tdeck_cdc_portopen.py",
        "SDCard: ERROR",
        "SDCard: ERROR",
        "removed; sys.boot sd=0 is read too",
    ),
    Gone(
        "bench/tdeck_cdc_portopen.py",
        "Keyboard: ERROR",
        "Keyboard: ERROR",
        "removed; sys.boot kb=0 is read too",
    ),
    Gone(
        "bench/tdeck_harness.py",
        "POS not persisting",
        "[TDECK]...POS not persisting to SD",
        "removed, no event",
    ),
]


# ---------------------------------------------------------------- the lines of the firmware now


def _word_variants(call: calls.Call, given: dict) -> list[list[str]]:
    """The arguments of one call: once plain, once per other word of every `%s` word value."""
    base = calls._arguments(call.fmt, given)
    out = [base]
    index = 0
    for name, _, value in calls._values(call.fmt):
        for match in calls._conversions(value):
            index += match[0].count("*")
            if match[1] == "s" and name in calls._FIXED_WORDS and name not in given:
                words = set(calls._words().get((call.event, name), []))
                if index < len(call.args):
                    words |= {s[1:-1] for s in re.findall(calls._STRING, call.args[index])}
                for word in sorted(words):
                    variant = list(base)
                    variant[index] = calls._c_string(word)
                    out.append(variant)
            index += 1
    return out


def _cases() -> list[tuple[str, tuple]]:
    """(event, sorted given values): every combination the table and the plain run need."""
    out = {(event, ()) for event in calls.EVENTS}
    for row in FOUND:
        for event in row.events.split():
            out.add((event, tuple(sorted(row.given.items()))))
    return sorted(out, key=repr)


@pytest.fixture(scope="module")
def printed(tmp_path_factory: pytest.TempPathFactory) -> dict:
    """(event, given) -> (lines as sent, lines as the tools read them)."""
    by_event: dict[str, list[calls.Call]] = {}
    for call in calls._literal_calls():
        by_event.setdefault(call.event, []).append(call)
    body, meta = [], []
    for case in _cases():
        event, given = case
        for call in by_event.get(event, ()):
            for args in _word_variants(call, dict(given)):
                body.append(
                    f"    line('{call.level}', {', '.join([calls._c_string(call.fmt), *args])});\n"
                )
                meta.append(case)
    rows = calls._compile_and_run(tmp_path_factory.mktemp("fmt"), "".join(body)).split(b"\n")
    assert rows.pop() == b"" and len(rows) == len(meta)
    out: dict = {}
    for case, row in zip(meta, rows):
        raw = row.decode("utf-8", errors="replace")
        sent, read = out.setdefault(case, ([], []))
        sent.append(raw)
        read += [x.rstrip("\n") for x in classic.ClassicTranslator(Counter()).lines(raw)]
    return out


def _found_in(row: Row | Gone, lines: list[str]) -> bool:
    if row.literal:
        return any(row.pattern in line for line in lines)
    if row.module:
        regex = getattr(importlib.import_module(row.module), row.pattern)
    else:
        regex = re.compile(row.pattern)
    return any(regex.search(line) for line in lines)


def _in_tool(tool: str, pattern: str) -> bool:
    source = (TOOLS / tool).read_text(encoding="utf-8")
    forms = (pattern, pattern.replace("\\", "\\\\"), pattern.replace('"', '\\"'))
    return any(form in source for form in forms)


def test_the_table_is_about_the_tools_as_they_are() -> None:
    bad = [
        f"{r.tool}: {r.pattern!r} is not in the file"
        for r in FOUND
        if not _in_tool(r.tool, r.pattern)
    ]
    bad += [
        f"{g.tool}: {g.pattern!r} is not in the file"
        for g in GONE
        if not _in_tool(g.tool, g.pattern)
    ]
    bad += [
        f"{r.tool}: {r.pattern!r} does not match its old line {r.old!r}"
        for r in [*FOUND, *GONE]
        if not _found_in(r, [r.old])
    ]
    assert not bad, "\n".join(bad)


def test_every_pattern_still_finds_its_line(printed: dict) -> None:
    lost = []
    for row in FOUND:
        lines = [
            line
            for event in row.events.split()
            for line in printed.get((event, tuple(sorted(row.given.items()))), ([], []))[1]
        ]
        if not _found_in(row, lines):
            lost.append(f"{row.tool}: {row.pattern!r} ({row.events}), e.g. {lines[:2]}")
    assert not lost, f"{len(lost)} of {len(FOUND)}:\n" + "\n".join(lost)


def test_what_is_listed_as_gone_is_gone(printed: dict) -> None:
    lines = [line for _, read in printed.values() for line in read]
    back = [f"{g.tool}: {g.pattern!r}" for g in GONE if _found_in(g, lines)]
    assert not back, "written again, take off GONE: " + ", ".join(back)
