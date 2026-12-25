"""tools/nbrsnap.py on the ROW layout without <meshneed> (firmware before 2026-09-21)."""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def _run(log: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(ROOT / "tools" / "nbrsnap.py"), str(log)],
        capture_output=True,
        text=True,
        timeout=60,
    )


def test_the_24h_sample_with_the_old_row_layout_is_read() -> None:
    run = _run(ROOT / "tools" / "testdata" / "nbr" / "nbr_sample_24h.log")
    assert run.returncode == 0, run.stderr
    assert "eigen: DK5EN-98" in run.stdout
    assert "DK5EN-93" in run.stdout


def test_old_and_new_rows_and_a_cut_one(tmp_path: Path) -> None:
    stamp = "2026-09-20 00:00:06.000  "
    lines = [
        "[NBR]|ME|1|DK5EN-91|:|-90|1|5",
        "[NBR]|SNAP|1|DK5EN-98|3|21|1",
        "[NBR]|ROW|1|0|DK5EN-98|1|0|0|UNK",  # no <meshneed>
        "[NBR]|ROW|1|1|DK5EN-91|5|0|1|EXCL|NEED",
        "[NBR]|ROW|1",  # cut off: never an error
        "[NBR]|ENDSNAP|1",
    ]
    log = tmp_path / "rows.log"
    log.write_text("".join(f"{stamp}{line}\n" for line in lines), encoding="utf-8")
    run = _run(log)
    assert run.returncode == 0, run.stderr
    assert "Schnappschuesse: 1" in run.stdout
    assert "DK5EN-91   n= 1 {'NEED': 1}" in run.stdout
