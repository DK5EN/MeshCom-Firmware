#!/usr/bin/env python3
"""Send external sensor values to a MeshCom node over UDP ({"type":"tele"}).

Single file, standard library only, Python 3.9+. The node must have
--extudpip set and --extudp on. Every accepted datagram with a beacon value
makes the node transmit a position beacon on the radio; wind and rain alone
do not (they are not in the beacon).

Protocol: docs/ext_udp_telemetry.md

Example:
    python3 extudp_send.py --host 192.168.1.50 --temp 23.3 --hum 60 --press 1018.5
"""

from __future__ import annotations

import argparse
import json
import math
import socket
import sys
import time
from collections.abc import Mapping, Sequence
from typing import NamedTuple

PORT = 1799
MAX_PAYLOAD = 254  # the node reads at most this many bytes
MIN_INTERVAL = 60  # the node spaces automatic beacons by 60 s


class Field(NamedTuple):
    unit: str
    help: str
    min: float
    max: float


# The only place that names the fields (extudp_send.ps1 is checked against it).
FIELDS: dict[str, Field] = {
    "temp": Field("C", "temperature", -55, 125),
    "hum": Field("%", "relative humidity", 0, 100),
    "press": Field("hPa", "station pressure (QFE)", 300, 1100),
    "temp2": Field("C", "second temperature", -55, 125),
    "qnh": Field("hPa", "sea level pressure (QNH)", 850, 1100),
    "gasres": Field("kOhm", "gas resistance", 0, 9999.9),
    "co2": Field("ppm", "CO2, 0 removes the value from the beacon", 0, 8192),
    "wind": Field("km/h", "wind speed", 0, 400),
    "gust": Field("km/h", "wind gust", 0, 400),
    "wdir": Field("deg", "wind direction", 0, 360),
    "rain1h": Field("mm", "rain in the last hour", 0, 500),
    "rain24h": Field("mm", "rain in the last 24 hours", 0, 2000),
}


def build_payload(values: Mapping[str, float]) -> bytes:
    """Return the JSON datagram for the values; ValueError if anything is off."""
    unknown = sorted(set(values) - set(FIELDS))
    if unknown:
        raise ValueError(f"unknown field: {', '.join(unknown)}")
    if not values:
        raise ValueError("no values given")
    message: dict[str, object] = {"type": "tele"}
    for name, field in FIELDS.items():
        if name not in values:
            continue
        value = float(values[name])
        if not math.isfinite(value):
            raise ValueError(f"{name}: not a finite number")
        if not field.min <= value <= field.max:
            raise ValueError(
                f"{name}: {value:g} is outside {field.min:g}..{field.max:g} {field.unit}"
            )
        message[name] = int(value) if value.is_integer() else value
    payload = json.dumps(message, separators=(",", ":")).encode("ascii")
    if len(payload) > MAX_PAYLOAD:
        raise ValueError(f"datagram has {len(payload)} bytes, the node reads {MAX_PAYLOAD}")
    return payload


def send_tele(host: str, values: Mapping[str, float], port: int = PORT) -> bytes:
    """Send one datagram (fire and forget) and return the bytes sent."""
    payload = build_payload(values)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.sendto(payload, (host, port))
    return payload


def _number(text: str) -> float:
    """float() that also takes a decimal comma ("23,3")."""
    if text.count(",") == 1 and "." not in text:
        text = text.replace(",", ".")
    try:
        return float(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not a number: {text!r}") from None


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="extudp_send.py",
        description="Send external sensor values to a MeshCom node over UDP.",
        allow_abbrev=False,
    )
    parser.add_argument("--host", help="node IP address or name")
    parser.add_argument("--port", type=int, default=PORT, help=f"default {PORT}")
    for name, field in FIELDS.items():
        text = f"{field.help}, {field.min:g}..{field.max:g} {field.unit}"
        parser.add_argument(f"--{name}", type=_number, help=text.replace("%", "%%"))
    parser.add_argument("--dry-run", action="store_true", help="print, do not send")
    parser.add_argument("--repeat", type=int, default=1, help="send N times")
    parser.add_argument(
        "--interval",
        type=int,
        default=MIN_INTERVAL,
        help=f"seconds between repeats, at least {MIN_INTERVAL}",
    )
    return parser


def _join_negative(argv: Sequence[str]) -> list[str]:
    """argparse reads "-5,5" as an option, so glue it to its field option."""
    options = {f"--{name}" for name in FIELDS}
    joined: list[str] = []
    for arg in argv:
        if joined and joined[-1] in options and arg[:1] == "-" and arg[1:2].isdigit():
            joined[-1] += "=" + arg
        else:
            joined.append(arg)
    return joined


def main(argv: Sequence[str] | None = None) -> int:
    parser = _parser()
    args = parser.parse_args(_join_negative(sys.argv[1:] if argv is None else argv))
    if not args.host and not args.dry_run:
        parser.error("--host is required (except with --dry-run)")
    if not 1 <= args.port <= 65535:
        parser.error("--port must be 1..65535")
    if args.repeat < 1:
        parser.error("--repeat must be at least 1")
    if args.interval < MIN_INTERVAL:
        parser.error(f"--interval must be at least {MIN_INTERVAL} seconds")
    values = {n: getattr(args, n) for n in FIELDS if getattr(args, n) is not None}
    try:
        payload = build_payload(values)
    except ValueError as exc:
        parser.error(str(exc))

    text = payload.decode("ascii")
    target = f"{args.host or '<no host>'}:{args.port}"
    if args.dry_run:
        print(f"dry run, not sent to {target}: {text}")
        return 0
    try:
        for count in range(1, args.repeat + 1):
            if count > 1:
                time.sleep(args.interval)
            send_tele(args.host, values, args.port)
            print(f"sent {count}/{args.repeat} to {target}: {text}", flush=True)
    except (OSError, UnicodeError) as exc:
        print(f"network error: cannot send to {target}: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("stopped", file=sys.stderr)
        return 0
    print(
        "UDP gives no confirmation. Check the node's serial log: "
        "'ext.tele' = accepted, 'ext.fail' = refused; nothing = not received."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
