"""The T-Deck Pro screens on the host (test/deckpro_ui/run.sh): real UI code and LVGL under AddressSanitizer."""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


@pytest.mark.skipif(shutil.which("clang++") is None, reason="needs clang++")
def test_deckpro_screens():
    r = subprocess.run(["bash", "test/deckpro_ui/run.sh"], cwd=ROOT, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout + r.stderr
    assert "PASS send_then_send" in r.stdout
