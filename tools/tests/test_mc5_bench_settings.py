"""A node refuses --mc5sync, --mc5gap and --listen while it is sending: the bench scripts must notice and repeat."""

from __future__ import annotations

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bench"))
import mc5_piggyback as P


class Node:
    """Refuses the first ``busy`` commands like a sending node."""

    def __init__(self, busy: int) -> None:
        self.busy, self.sent = busy, []

    def ask(self, _cap: object, cmd: str, _wait: float = 0) -> str:
        self.sent.append(cmd)
        name, value = cmd[2:].split(" ")
        self.busy -= 1
        return f"{cmd}\n[MC5];{name};" + ("refused;sending\n" if self.busy >= 0 else f"{value}\n")


@pytest.mark.parametrize(("busy", "ok", "asked"), [(0, True, 1), (3, True, 4), (99, False, 8)])
def test_repeats_until_confirmed(
    monkeypatch: pytest.MonkeyPatch, busy: int, ok: bool, asked: int
) -> None:
    node = Node(busy)
    monkeypatch.setattr(P, "ask", node.ask)
    assert P.confirmed(None, "mc5sync", "67") is ok  # type: ignore[arg-type]
    assert len(node.sent) == asked


def test_other_value_is_no_confirmation(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(P, "ask", lambda *_: "[MC5];mc5gap;300\n")
    assert not P.confirmed(None, "mc5gap", 30)  # type: ignore[arg-type]


def test_restore_repeats_listen(monkeypatch: pytest.MonkeyPatch) -> None:
    node = Node(2)
    monkeypatch.setattr(P, "ask", node.ask)
    assert P.applied(None, "--listen 4")  # type: ignore[arg-type]
    assert node.sent == ["--listen 4"] * 3
