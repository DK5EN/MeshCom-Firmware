#!/usr/bin/env python3
"""Write test/golden/mc5_link/vectors.txt: example frames of the app API sheet for both link codecs
(C++ src/mc5_link.cpp and McApp).

One frame per line: kind;name;frame as hex;field=value;...   kind is in (app to node), out (node to app) or bad (app to node, must be
refused; the last field is the error). Numbers are decimal, text and bytes are hex with the prefix x. Written straight from the
contract with struct, on purpose without using either codec.
"""

import struct
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / "test/golden/mc5_link/vectors.txt"
DIG = bytes(range(0xA0, 0xA8))


def s8(b: bytes) -> bytes:
    return bytes([len(b)]) + b


def app(op: int, body: bytes = b"") -> bytes:
    return bytes([len(body) + 3, 0x4D, op]) + body


def node(op: int, body: bytes = b"") -> bytes:
    return bytes([0x4D, len(body) + 3, op]) + body


def line(kind: str, name: str, frame: bytes, /, **fields: object) -> str:
    parts = [kind, name, frame.hex()]
    for key, val in fields.items():
        parts.append(f"{key}=x{val.hex()}" if isinstance(val, bytes) else f"{key}={val}")
    return ";".join(parts)


def vectors() -> list[str]:
    u16 = lambda v: struct.pack("<H", v)  # noqa: E731
    u32 = lambda v: struct.pack("<I", v)  # noqa: E731
    b180, text = bytes(range(180)), "Wasser steigt, Brücke gesperrt".encode()
    proof = bytes(range(1, 9)) + b"\x01" + bytes(range(10, 10 + 12 + 64))
    key = bytes(range(101))
    have = bytes([0xFF, 0x80]) + bytes(30)
    v = [
        line("in", "QUERY", app(1)),
        line("in", "QUERY", app(1) + b"\x00\x00"),
        line(
            "in",
            "SEND_TEXT",
            app(2, u16(513) + b"\x02" + s8(b"20") + b"\x00" + text),
            ref=513,
            prio=2,
            dest=b"20",
            more=0,
            data=text,
        ),
        line(
            "in",
            "SEND_TEXT",
            app(2, u16(0) + b"\x00" + s8(b"*") + b"\x01" + b"a"),
            ref=0,
            prio=0,
            dest=b"*",
            more=1,
            data=b"a",
        ),
        line(
            "in",
            "SEND_TEXT",
            app(2, u16(9) + b"\x00" + s8(b"20") + b"\x07" + b"d"),
            ref=9,
            prio=0,
            dest=b"20",
            more=1,
            piece=3,
            data=b"d",
        ),
        line(
            "in",
            "SEND_TEXT",
            app(2, u16(7) + b"\x01" + s8(b"DK5EN-99") + b"\x00"),
            ref=7,
            prio=1,
            dest=b"DK5EN-99",
            more=0,
            data=b"",
        ),
        line(
            "in",
            "TX_START",
            app(
                3,
                u16(0x1234)
                + b"\x01\x02"
                + u32(25000)
                + DIG
                + s8(b"DK5EN-14")
                + s8("Lage Süd.webp".encode()),
            ),
            ref=0x1234,
            kind=1,
            format=2,
            size=25000,
            digest=DIG,
            dest=b"DK5EN-14",
            name="Lage Süd.webp".encode(),
        ),
        line(
            "in",
            "TX_START",
            app(3, u16(65535) + b"\x02\x10" + u32(1) + DIG + s8(b"DK5EN") + s8(b"")),
            ref=65535,
            kind=2,
            format=16,
            size=1,
            digest=DIG,
            dest=b"DK5EN",
            name=b"",
        ),
        line("in", "TX_DATA", app(4, u16(1) + b"\x00" + b180), ref=1, index=0, data=b180),
        line("in", "TX_DATA", app(4, u16(1) + b"\xfe" + b"\x7f"), ref=1, index=254, data=b"\x7f"),
        line("in", "CANCEL", app(5, u16(300) + b"\x01"), ref=300, dir=1),
        line("in", "RX_ACK", app(6, u16(300) + b"\x8a"), ref=300, index=138),
        line("in", "RX_DONE", app(7, u16(300) + b"\x00"), ref=300, result=0),
        line("in", "PROOF_TX", app(8, u16(9) + proof), ref=9, data=proof),
        line("in", "KEY_TX", app(9, u16(10) + key), ref=10, data=key),
        line("in", "RX_HAVE", app(10, u16(300) + have), ref=300, data=have),
        line(
            "out",
            "STATE",
            node(
                0x81,
                b"\x01\x05"
                + u32(31)
                + b"\xb4"
                + u16(2400)
                + u32(25000)
                + u32(9000)
                + u32(25000)
                + u16(0)
                + u16(300)
                + s8(b"DK5EN-1"),
            ),
            listen=5,
            features=31,
            textMax=2400,
            txXid=0,
            rxXid=300,
            call=b"DK5EN-1",
        ),
        line(
            "out",
            "SENT",
            node(0x82, u16(513) + b"\x00\x03" + u32(0xDEADBEEF)),
            ref=513,
            result=0,
            parts=3,
            id=0xDEADBEEF,
        ),
        line(
            "out", "TX_NEED", node(0x83, u16(0x1234) + b"\x10\x02"), xid=0x1234, index=16, count=2
        ),
        line(
            "out",
            "TX_STATE",
            node(0x84, u16(0x1234) + b"\x02\x00\x10\x8b"),
            xid=0x1234,
            state=2,
            reason=0,
            done=16,
            total=139,
        ),
        line(
            "out",
            "RX_OFFER",
            node(
                0x85,
                u16(300)
                + s8(b"DK5EN-90")
                + b"\x01\x01"
                + u32(25000)
                + b"\xb4"
                + DIG
                + s8(b"a.jpg"),
            ),
            xid=300,
            **{"from": b"DK5EN-90"},
            kind=1,
            format=1,
            size=25000,
            blockLen=180,
            digest=DIG,
            name=b"a.jpg",
        ),
        line(
            "out", "RX_DATA", node(0x86, u16(300) + b"\x8a" + b180), xid=300, index=138, data=b180
        ),
        line(
            "out",
            "RX_STATE",
            node(0x87, u16(300) + b"\x06\x05\x8b\x8b"),
            xid=300,
            state=6,
            reason=5,
            done=139,
            total=139,
        ),
        line(
            "out",
            "PROOF_RX",
            node(0x88, s8(b"DK5EN-90") + proof),
            **{"from": b"DK5EN-90"},
            data=proof,
        ),
        line("out", "KEY_RX", node(0x89, s8(b"DK5EN-90") + key), **{"from": b"DK5EN-90"}, data=key),
        line(
            "out", "ERROR", node(0x8A, b"\x03" + u16(0x1234) + b"\x09"), op=3, ref=0x1234, reason=9
        ),
    ]
    bad = {
        "length": [
            b"",
            b"\x03\x4d",
            b"\x04\x4d\x01",
            app(5, u16(1)),
            app(4, u16(1) + b"\x00"),
            app(4, u16(1) + b"\x00" + bytes(181)),
            app(10, u16(1) + bytes(31)),
            app(2, u16(1) + b"\x00\x05DK"),
            app(8, u16(1)),
        ],
        "range": [
            app(6, u16(0) + b"\x00"),
            app(6, u16(1) + b"\xff"),
            app(5, u16(1) + b"\x02"),
            app(7, u16(1) + b"\x02"),
            app(2, u16(1) + b"\x03" + s8(b"*") + b"\x00x"),
            app(2, u16(1) + b"\x00" + s8(b"") + b"\x00x"),
            app(2, u16(1) + b"\x00" + s8(b"*") + b"\x01"),
            app(3, u16(1) + b"\x04\x00" + u32(1) + DIG + s8(b"DK5EN") + s8(b"")),
            app(3, u16(1) + b"\x01\x00" + u32(0) + DIG + s8(b"DK5EN") + s8(b"")),
            app(3, u16(1) + b"\x01\x00" + u32(1) + DIG + s8(b"DK5EN") + s8(bytes(41))),
        ],
        "type": [b"\x03\xa0\x01", app(0x0B), app(0x00), app(0x81)],
    }
    for err, frames in bad.items():
        v += [f"bad;-;{f.hex()};{err}" for f in frames]
    return v


def main() -> int:
    text = "\n".join(vectors()) + "\n"
    if "--check" in sys.argv:
        return 0 if OUT.read_text() == text else 1
    OUT.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
