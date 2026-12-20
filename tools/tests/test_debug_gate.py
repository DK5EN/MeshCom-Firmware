"""IMAGE-SLIM-01 wave 2: src/debug_gate.h in its states, and the lint that keeps raw reads out."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
CXX = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")

PROBE = '#include "debug_gate.h"\nint gate_probe[] = { DBG_GEN, DBG_BLE, DBG_WX, DEBUG_GATE_COMPILED_OUT };\n'

# defines -> (expansion of DBG_*, DEBUG_GATE_COMPILED_OUT)
STATES = {
    "native": ([], "(bDEBUG),(bBLEDEBUG),(bWXDEBUG),0"),
    "esp32": (["-DESP32"], "(bDEBUG),(bBLEDEBUG),(bWXDEBUG),0"),
    "nrf52_normal": (["-DNRF52_SERIES"], "(false),(false),(false),1"),
    "nrf52_instrument": (["-DNRF52_SERIES", "-DINSTRUMENT_ENABLED=1"], "(bDEBUG),(bBLEDEBUG),(bWXDEBUG),0"),
    # the platform guard of instrument.h forces INSTRUMENT_ENABLED to 0 off ESP32/nRF52
    "native_instrument_flag": (["-DINSTRUMENT_ENABLED=1"], "(bDEBUG),(bBLEDEBUG),(bWXDEBUG),0"),
}


@pytest.mark.skipif(CXX is None, reason="no host C++ compiler")
@pytest.mark.parametrize("state", sorted(STATES))
def test_header_expansion(state, tmp_path):
    defs, expected = STATES[state]
    (tmp_path / "Arduino.h").write_text("#pragma once\n#include <stdint.h>\n#include <stddef.h>\n")
    (tmp_path / "probe.cpp").write_text(PROBE)
    out = subprocess.run([CXX, "-std=c++17", "-E", "-P", *defs, f"-I{ROOT / 'src'}", f"-I{tmp_path}",
                          str(tmp_path / "probe.cpp")], capture_output=True, text=True, check=True).stdout
    line = next(ln for ln in out.splitlines() if "gate_probe" in ln)
    got = line.split("{", 1)[1].split("}", 1)[0].replace(" ", "")
    assert got == expected


def test_lint_clean_and_selftest():
    for args in (["--self-test"], []):
        r = subprocess.run(["python3", str(ROOT / "test/golden/debug_gate_lint.py"), *args],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stdout + r.stderr


def test_lint_catches_raw_read(tmp_path):
    import importlib.util
    spec = importlib.util.spec_from_file_location("debug_gate_lint", ROOT / "test/golden/debug_gate_lint.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    assert mod.scan_text("x.cpp", "if(bBLEDEBUG) Serial.println(1);")
    assert not mod.scan_text("x.cpp", "if(DBG_BLE) Serial.println(1);")
