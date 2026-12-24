"""The GPS sky view on the host (test/ui_sky/run.sh): real drawing code and LVGL under AddressSanitizer."""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


@pytest.mark.skipif(shutil.which("clang++") is None, reason="needs clang++")
def test_ui_sky():
    r = subprocess.run(["bash", "test/ui_sky/run.sh"], cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "PASS ui_sky" in r.stdout
