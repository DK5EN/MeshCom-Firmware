"""Tests for tools/build_envs.py: the Tasmota (safeboot) envs never share a pio process with
another env, because their platform overwrites the CA bundle variables of that process."""

from __future__ import annotations

import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))

import build_envs as be  # noqa: E402


def _envs_of(cmd: list[str]) -> list[str]:
    return [cmd[i + 1] for i, a in enumerate(cmd) if a == "-e"]


def test_real_ini_finds_both_safeboot_envs() -> None:
    cp = be.read_ini(be.REPO / "platformio.ini")
    assert be.tasmota_envs(cp) == {"esp32-safeboot", "esp32-S3-safeboot"}


def test_real_default_envs_split_with_safeboot_alone_and_last() -> None:
    cp = be.read_ini(be.REPO / "platformio.ini")
    envs = be.default_envs(cp)
    tas = be.tasmota_envs(cp)
    calls = be.plan(envs, tas, [])
    assert len(calls) == 2
    first, last = _envs_of(calls[0]), _envs_of(calls[1])
    assert set(last) == tas
    assert not set(first) & tas
    # Nothing is lost or duplicated.
    assert sorted(first + last) == sorted(envs)


def test_plan_keeps_order_and_passes_extra_args() -> None:
    calls = be.plan(["sb", "a", "b"], {"sb"}, ["-t", "clean"])
    assert calls == [
        ["pio", "run", "-e", "a", "-e", "b", "-t", "clean"],
        ["pio", "run", "-e", "sb", "-t", "clean"],
    ]


def test_plan_single_group_when_only_one_kind() -> None:
    assert be.plan(["a"], {"sb"}, []) == [["pio", "run", "-e", "a"]]
    assert be.plan(["sb"], {"sb"}, []) == [["pio", "run", "-e", "sb"]]


def test_default_envs_ignores_comments_and_blanks() -> None:
    cp = be.configparser.ConfigParser(
        interpolation=None, inline_comment_prefixes=(";",), strict=False
    )
    cp.read_string("[platformio]\ndefault_envs =\n\tsb\n\n\t;off\n\ta ; note\n")
    assert be.default_envs(cp) == ["sb", "a"]


def test_dry_run_runs_nothing(capsys) -> None:
    assert be.main(["--dry-run"]) == 0
    out = capsys.readouterr().out.splitlines()
    assert len(out) == 2
    assert "esp32-safeboot" in out[1] and "esp32-S3-safeboot" in out[1]
    assert "safeboot" not in out[0]
