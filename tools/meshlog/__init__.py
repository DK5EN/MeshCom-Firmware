"""Reader and writer for MeshCom node logs, old grown lines and the new `~1` format.

Contract: docs/campaign-log-format-20261222.md, sections "Format" and "Wave 1: the reader".
"""

from .classic import ClassicTranslator, classic_lines, open_classic
from .reader import Line, parse_line, read_log
from .writer import convert, format_line

__all__ = [
    "ClassicTranslator",
    "Line",
    "classic_lines",
    "convert",
    "format_line",
    "open_classic",
    "parse_line",
    "read_log",
]
