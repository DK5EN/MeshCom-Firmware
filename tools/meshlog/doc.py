"""Generate docs/log-format-events.md from events.tsv.

The example line of an event is built by `writer.format_line`. Its words come from the old line
of the same event (`old_lines.tsv`), so they are words the firmware really uses; numbers, call
signs and addresses are invented.
"""

from __future__ import annotations

from pathlib import Path

from . import reader
from .reader import EVENTS, Event, Value, convert_value
from .writer import format_line

DOC = Path(__file__).resolve().parents[2] / "docs" / "log-format-events.md"
EXAMPLE_VALUES = 6

#: first part of an event name -> heading
AREAS = {
    "app": "Phone app connection",
    "au": "Automatic firmware update",
    "audio": "Sound",
    "batt": "Battery and power chip",
    "ble": "Bluetooth",
    "clock": "Time",
    "disp": "Display",
    "eth": "Ethernet",
    "ext": "External UDP interface and APRS upload",
    "flash": "Settings memory",
    "gps": "GPS receiver",
    "gw": "Gateway",
    "hey": "HEY beacon",
    "io": "Inputs, outputs and consoles",
    "instr": "Frame capture",
    "kiss": "KISS server (a protocol for radio modem programs)",
    "mc5": "MeshCom 5 frames",
    "msg": "Messages",
    "nbr": "Neighbour table",
    "pos": "Position beacon",
    "radio": "Radio chip and channel",
    "relay": "Relaying",
    "ring": "Send queue",
    "rm": "Remote management",
    "rx": "Reception",
    "sd": "SD card",
    "store": "Stored data",
    "sys": "System",
    "tx": "Transmission",
    "udp": "UDP network traffic",
    "ui": "Buttons, keys, touch screen and map",
    "web": "Web interface",
    "wifi": "Wi-Fi",
    "wx": "Weather sensors",
}

#: the `gate` column of events.tsv (a name in the firmware source) -> what an operator does
SWITCHES = {
    "always": "none, always written",
    "--debug": "`--debug on`",
    "bDEBUG": "`--debug on`",
    "--bledebug": "`--bledebug on`",
    "bBLEDEBUG": "`--bledebug on`",
    "--gpsdebug": "`--gpsdebug on`",
    "iGPSDEBUG": "`--gpsdebug on`",
    "bLORADEBUG": "`--loradebug on`",
    "bAPPLINKDEBUG": "`--applinkdebug on`",
    "bNBRDEBUG": "`--nbrdebug on`",
    "bWXDEBUG": "`--wxdebug on`",
    "bUDPLOG": "`--udplog on`",
    "bOledLog": "`--oledlog on`",
    "bTDECKDEBUG": "the keyboard debug switch of T-Deck devices",
    "--debug or bTDECKDEBUG": "`--debug on`; key repeat: the keyboard debug switch of T-Deck devices",
    "bDisplayCont": "`--setcont on`",
    "bDisplayCont->always": "none, always written (the old line needed `--setcont on`)",
    "bDisplayInfo": "`--setinfo on` (`--loradebug on` sets it too)",
    "caller (bDisplayInfo)": "decided where the line is written, mostly `--setinfo on`",
    "bDisplayLog": "`--setlog on`",
    "!bDisplayLog": "written while `--setlog` is off",
    "bDisplayRetx": "`--setretx on` (`--loradebug on` sets it too)",
    "INSTRUMENT": "bench firmware only",
    "MC_DIAG capture": "`--loradebug on` (received), `--txcapture on` (sent); not in the E22_XML-DevKitC build",
}

#: value name -> invented sample
SAMPLES = {
    "addr": "02:00:00:00:00:01",
    "bssid": "02:00:00:00:00:02",
    "board": "rak4631",
    "call": "DK5EN-90",
    "cause": "POWERON",
    "chip": "SX1262",
    "client": "DK5EN-91",
    "dest": "192.0.2.1",
    "dst": "9999",
    "dns": "192.0.2.1",
    "gw": "192.0.2.1",
    "host": "example.org",
    "ip": "192.0.2.10",
    "lat": "48.0000",
    "lon": "11.0000",
    "mask": "255.255.255.0",
    "msg": "E9F11102",
    "path": "DK5EN-92",
    "peer": "192.0.2.20",
    "src": "DK5EN-91",
    "ssid": "ExampleNet",
    "ssn": "DK5EN-92",
    "stn": "DK5EN-92",
    "ref": "DK5EN-93",
    "relayer": "DK5EN-92",
    "server": "example",
    "text": "example text",
    "utc": "2026-12-23T11:00:00Z",
    "local": "2026-12-23T12:00:00",
    "ver": "4.40a",
    "type": "!",
    "file": "beep.wav",
    "len": "64",
    "rssi": "-112",
    "snr": "-7",
    "port": "1234",
    "heap": "101234",
    "free": "101234",
    "min": "88100",
    "max_alloc": "65524",
    "took_ms": "120",
    "slot": "3",
    "gpio": "12",
    "chan": "6",
}
BY_KIND = {"int": "3", "num": "4.5", "float": "4.5", "hex": "1A2B", "dump": "01AF"}
BY_TYPE = {"x2": "64", "byte": "!", "char": "a", "slug": "sx1262", "cdate": "2026-12-23"}

#: events whose example the old lines cannot give
HANDWRITTEN: dict[str, dict[str, str]] = {
    "sys.clock": {"time": "2026-12-23T12:00:00", "src": "ntp"},
    "sys.boot": {"reset": "1", "cause": "POWERON", "call": "DK5EN-90", "ver": "4.40a"},
    "sys.heap": {"free": "101234", "min": "88100", "max_alloc": "65524", "tag": "mon"},
    "radio.osc": {
        "what": "probe",
        "n": "1",
        "mode": "xtal",
        "mv": "0",
        "rc": "0",
        "err": "0",
        "cal_us": "3600",
        "res": "ok",
    },
    "radio.osc_fail": {
        "what": "select",
        "mode": "tcxo",
        "mv": "1600",
        "by": "auto",
        "why": "both_fail",
        "rc": "-707",
    },
    "radio.osc_tx": {
        "mode": "xtal",
        "mv": "0",
        "len": "118",
        "dbm": "22",
        "err": "0",
        "temp": "41.5",
        "vbat": "4.05",
    },
    "relay.queue": {
        "msg": "E9F11102",
        "type": "!",
        "hop": "02",
        "res": "tx",
        "prio": "3",
        "slot": "3",
    },
    "rx.pkt": {
        "via": "rf",
        "len": "64",
        "type": "!",
        "msg": "E9F11102",
        "hop": "02",
        "src": "DK5EN-91",
        "path": "DK5EN-92",
        "dst": "*",
        "rssi": "-112",
        "snr": "-7",
        "text": "4800.00N/01100.00E-Test",
    },
    "tx.pkt": {
        "via": "rf",
        "len": "30",
        "type": "@",
        "msg": "E9F11103",
        "hop": "04",
        "src": "DK5EN-90",
        "dst": "HG",
        "text": "R6;",
    },
    "nbr.rec": {
        "kind": "EDGE",
        "up": "3812",
        "src": "DK5EN-91",
        "dst": "DK5EN-92",
        "rssi": "-101",
        "cnt": "3",
    },
}


def _sample(name: str, placeholder: str | None, kind: str) -> str | None:
    """None where only a meaningless word could be made up: the example leaves the value out."""
    if placeholder in BY_TYPE and name not in SAMPLES:
        return BY_TYPE[placeholder]
    if name in SAMPLES:
        return SAMPLES[name]
    return BY_KIND.get(placeholder or kind, BY_KIND.get(kind))


def _from_old(event: Event, patterns: list[reader.OldPattern]) -> dict[str, str]:
    """Raw values of the old line that says the most about this event."""

    def parts(pat: reader.OldPattern) -> list[tuple[str, str | None]]:
        return [
            (name, kind)
            for _, name, kind in reader._split_pattern(pat.pattern)
            if name and name != "*" and name in event.values
        ]

    rows = [p for p in patterns if p.event == event.name and p.regex is not None]
    if not rows:
        names = list(event.values)[:EXAMPLE_VALUES]
        made = {n: _sample(n, None, event.values[n]) for n in names}
        return {n: v for n, v in made.items() if v is not None}
    best = max(rows, key=lambda p: (bool(p.fixed), min(len(parts(p)), EXAMPLE_VALUES), p.weight))
    out = {k: v for k, v in best.fixed.items() if k in event.values}
    for name, placeholder in parts(best):
        if len(out) >= EXAMPLE_VALUES:
            break
        sample = _sample(name, placeholder, event.values[name])
        if sample is not None:
            out.setdefault(name, sample)
    return out


def example(event: Event, number: int, patterns: list[reader.OldPattern]) -> str:
    raw = HANDWRITTEN.get(event.name) or _from_old(event, patterns)
    values: dict[str, Value] = {k: convert_value(event.values.get(k), v) for k, v in raw.items()}
    return format_line(event.name, values, 3812.407, number)


def _entry(event: Event, number: int, patterns: list[reader.OldPattern]) -> list[str]:
    if event.gate not in SWITCHES:
        raise ValueError(f"{event.name}: no description for switch {event.gate!r} in doc.py")
    values = ", ".join(f"`{name}` {kind}" for name, kind in event.values.items())
    return [
        f"### `{event.name}`",
        "",
        event.meaning,
        "",
        f"- Level: {event.level}",
        f"- Core: {'yes' if event.core else 'no'}",
        f"- Switch: {SWITCHES[event.gate]}",
        f"- Values: {values or 'none'}",
        "",
        "```text",
        example(event, number, patterns),
        "```",
        "",
    ]


def render() -> str:
    patterns = reader.load_patterns()
    bench: list[Event] = []
    areas: dict[str, list[Event]] = {}
    for name in sorted(EVENTS):
        event = EVENTS[name]
        if event.gate.startswith("INSTRUMENT"):
            bench.append(event)
            continue
        area = name.split(".")[0]
        if area not in AREAS:
            raise ValueError(f"{name}: no heading for area {area!r} in doc.py")
        areas.setdefault(area, []).append(event)

    out = [
        "# Log events",
        "",
        "Generated from `tools/meshlog/events.tsv`. Do not edit. Write it again with",
        "`python3 -m tools.meshlog doc --write`.",
        "",
        "How a line is built and how to read it: [log-format.md](log-format.md).",
        "",
        f"{len(EVENTS)} events, {len(bench)} of them only in bench firmware (a measurement build).",
        "",
        "- Level: `E` error, `W` warning, `I` event, `D` debug.",
        "- Core: `yes` if the promise of stability covers the event",
        "  ([log-format.md](log-format.md), section 7).",
        "- Switch: the console command that must be on before the node writes the line.",
        "- Values: name and type. A line carries only the values that apply, so any of them can",
        "  be missing.",
        "- Types: `int` whole number, `float` number with or without a decimal point, `word` text",
        "  without blanks, `text` free text, `hex` hexadecimal digits (keep it as a string),",
        "  `list` words separated by commas.",
        "- A name ending in `_ms` is in milliseconds, one ending in `_s` in seconds.",
        "- No event repeats the time of the line: the milliseconds since the start are the uptime",
        "  in its head.",
        "- The example lines are invented. Their running numbers have no meaning.",
        "",
    ]
    number = 0
    groups = [(f"{AREAS[a]} (`{a}`)", areas[a]) for a in sorted(areas)]
    groups.append(("Bench firmware only", bench))
    for title, events in groups:
        out += [f"## {title}", ""]
        for event in events:
            number += 1
            out += _entry(event, number, patterns)
    return "\n".join(out).rstrip("\n") + "\n"


def write(path: Path = DOC) -> None:
    path.write_text(render(), encoding="utf-8")


def check(path: Path = DOC) -> bool:
    return path.is_file() and path.read_text(encoding="utf-8") == render()
