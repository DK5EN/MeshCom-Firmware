"""Tests for tools/extudp_send.py and extudp_send.ps1. Loopback only."""

from __future__ import annotations

import json
import re
import socket
import sys
from pathlib import Path

import pytest

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))

import extudp_send as es  # noqa: E402


@pytest.fixture
def receiver() -> socket.socket:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))
    sock.settimeout(5)
    return sock


def test_payload() -> None:
    payload = es.build_payload({"press": 1018.5, "hum": 60.0, "temp": 23.3})
    assert payload == b'{"type":"tele","temp":23.3,"hum":60,"press":1018.5}'


def test_range_limits_are_accepted() -> None:
    for name, field in es.FIELDS.items():
        es.build_payload({name: field.min})
        es.build_payload({name: field.max})


@pytest.mark.parametrize(
    "values",
    [
        {},
        {"snow": 1.0},
        {"temp": float("nan")},
        {"temp": float("inf")},
        *({name: field.min - 0.1} for name, field in es.FIELDS.items()),
        *({name: field.max + 0.1} for name, field in es.FIELDS.items()),
    ],
)
def test_rejected(values: dict[str, float]) -> None:
    with pytest.raises(ValueError):
        es.build_payload(values)


def test_wind_and_rain_fields() -> None:
    values = {"wind": 0.0, "gust": 12.5, "wdir": 270, "rain1h": 1, "rain24h": 2000}
    assert es.build_payload(values) == (
        b'{"type":"tele","wind":0,"gust":12.5,"wdir":270,"rain1h":1,"rain24h":2000}'
    )
    ranges = {name: (es.FIELDS[name].min, es.FIELDS[name].max) for name in values}
    assert ranges == {
        "wind": (0, 400),
        "gust": (0, 400),
        "wdir": (0, 360),
        "rain1h": (0, 500),
        "rain24h": (0, 2000),
    }


def test_too_long_is_rejected(monkeypatch: pytest.MonkeyPatch) -> None:
    fields = {f"field_number_{i:02d}": es.Field("", "", 0, 1) for i in range(20)}
    monkeypatch.setattr(es, "FIELDS", fields)
    with pytest.raises(ValueError, match="bytes"):
        es.build_payload(dict.fromkeys(fields, 1.0))


def test_send_tele_loopback(receiver: socket.socket) -> None:
    sent = es.send_tele("127.0.0.1", {"co2": 612}, receiver.getsockname()[1])
    assert receiver.recv(1024) == sent == b'{"type":"tele","co2":612}'


def test_cli_sends(receiver: socket.socket, capsys: pytest.CaptureFixture[str]) -> None:
    port = str(receiver.getsockname()[1])
    argv = ["--host", "127.0.0.1", "--port", port, "--temp", "-5,5", "--hum", "60"]
    assert es.main(argv) == 0
    assert json.loads(receiver.recv(1024)) == {"type": "tele", "temp": -5.5, "hum": 60}
    out = capsys.readouterr().out
    assert f"127.0.0.1:{port}" in out
    assert "no confirmation" in out and "ext.fail" in out


def test_cli_repeat(receiver: socket.socket, monkeypatch: pytest.MonkeyPatch) -> None:
    slept: list[float] = []
    monkeypatch.setattr(es.time, "sleep", slept.append)
    port = str(receiver.getsockname()[1])
    argv = ["--host", "127.0.0.1", "--port", port, "--co2", "700", "--repeat", "3"]
    assert es.main([*argv, "--interval", "90"]) == 0
    assert slept == [90, 90]
    for _ in range(3):
        assert receiver.recv(1024) == b'{"type":"tele","co2":700}'


def test_cli_dry_run_needs_no_host(capsys: pytest.CaptureFixture[str]) -> None:
    assert es.main(["--dry-run", "--temp", "23,3"]) == 0
    assert '{"type":"tele","temp":23.3}' in capsys.readouterr().out


@pytest.mark.parametrize(
    "argv",
    [
        ["--temp", "1"],
        ["--host", "127.0.0.1"],
        ["--dry-run", "--temp", "abc"],
        ["--dry-run", "--press", "1,018.5"],
        ["--dry-run", "--hum", "101"],
        ["--dry-run", "--temp", "nan"],
        ["--dry-run", "--temp", "1", "--port", "70000"],
        ["--dry-run", "--temp", "1", "--repeat", "0"],
        ["--dry-run", "--temp", "1", "--interval", "59"],
        ["--dry-run", "--snow", "1"],
    ],
)
def test_cli_bad_input(argv: list[str]) -> None:
    with pytest.raises(SystemExit) as exc:
        es.main(argv)
    assert exc.value.code == 2


def test_cli_network_error(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    def fail(*_: object) -> bytes:
        raise socket.gaierror("name not found")

    monkeypatch.setattr(es, "send_tele", fail)
    assert es.main(["--host", "node.invalid", "--temp", "1"]) == 1
    err = capsys.readouterr().err
    assert err.count("\n") == 1 and "name not found" in err


def test_ps1_matches_fields() -> None:
    text = (TOOLS / "extudp_send.ps1").read_bytes().decode("ascii")
    rows = re.findall(r"^\s+(\w+)\s*= @\{ Min = (\S+); Max = (\S+) \}", text, re.M)
    ps1 = {name: (float(lo), float(hi)) for name, lo, hi in rows}
    assert ps1 == {n: (f.min, f.max) for n, f in es.FIELDS.items()}
    assert [name for name, _, _ in rows] == list(es.FIELDS)
    params = re.findall(r"^\s+\[object\]\$(\w+)", text, re.M)
    assert [p.lower() for p in params if p != "Port"] == list(es.FIELDS)
