"""LFS-RENAME-01: the firmware's writeFileAtomic() on the real LittleFS of the nRF52 core, for many folder layouts."""

from __future__ import annotations

import re
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]
LFS = Path.home() / ".platformio/packages/framework-arduinoadafruitnrf52/libraries/Adafruit_LittleFS/src/littlefs"
STORE = REPO / "src/nrf52/settings_store_nrf52.cpp"
SUITE = REPO / "test/test_nrf52_settings_paths"
CALL = "\t\tfsCleanMovedAgain();\n"

pytestmark = pytest.mark.skipif(not LFS.is_dir() or not shutil.which("c++"), reason="nRF52 core or C++ compiler missing")


def run(tmp: Path, store: Path) -> dict[str, int]:
    objs = []
    for name in ("lfs", "lfs_util"):
        objs.append(str(tmp / f"{name}.o"))
        subprocess.run(["cc", "-w", "-c", f"-I{LFS}", str(LFS / f"{name}.c"), "-o", objs[-1]], check=True)
    inc = [REPO / "test/lfs_real/stubs", LFS, SUITE / "mlog", REPO / "src", REPO / "src/nrf52", SUITE / "stubs", REPO / "test/support"]
    exe = tmp / "sim"
    subprocess.run(
        ["c++", "-w", "-std=gnu++17", "-DNATIVE_BUILD=1", "-DNRF52_SERIES", "-DTX_POWER_MIN=2", "-DTX_POWER_MAX=22"]
        + [f"-I{i}" for i in inc]
        + ["-include", str(SUITE / "stubs/nrf52/WisBlock-API.h"), str(REPO / "test/lfs_real/main.cpp"), str(store)]
        + [str(REPO / "src/settings_store.cpp"), str(REPO / "src/settings_schema.cpp"), *objs, "-o", str(exe)],
        check=True,
    )
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True, timeout=120).stdout
    line = next(ln for ln in out.splitlines() if ln.startswith("layouts="))
    return {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", line)}


def test_no_save_is_lost_when_the_folder_grows(tmp_path: Path) -> None:
    r = run(tmp_path, STORE)
    assert r["false_renames"] > 100  # the library fault was really hit
    assert (r["lost"], r["damaged"], r["leftovers"]) == (0, 0, 0)
    assert r["max_used"] < 60  # of 224 blocks: nothing piles up


def test_without_the_cleanup_saves_are_lost(tmp_path: Path) -> None:
    src = STORE.read_text()
    assert src.count(CALL) == 1
    mutant = tmp_path / "store.cpp"
    mutant.write_text(src.replace(CALL, ""))
    assert run(tmp_path, mutant)["lost"] > 1000
