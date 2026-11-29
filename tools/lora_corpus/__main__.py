"""Command line entry: python3 -I tools/lora_corpus [paths ...]

Runs from a checkout without installing: the directory is executable and puts its parent on
sys.path itself.
"""

from __future__ import annotations

import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
    from lora_corpus.cli import main
else:
    from .cli import main

if __name__ == "__main__":
    raise SystemExit(main())
