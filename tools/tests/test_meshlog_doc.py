"""docs/log-format*.md and the example files stay true to tools/meshlog (LOG-FORMAT-01 wave 2)."""

from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tools.meshlog import doc, parse_line, read_log  # noqa: E402
from tools.meshlog.__main__ import main  # noqa: E402
from tools.meshlog.reader import EVENTS, convert_value  # noqa: E402

FORMAT_DOC = ROOT / "docs" / "log-format.md"
EXAMPLES = ROOT / "docs" / "examples" / "log-format"
EXPECTED = [
    json.loads(row)
    for row in (EXAMPLES / "expected.jsonl").read_text(encoding="utf-8").splitlines()
]


def _block(language: str) -> str:
    found = re.findall(
        rf"^```{language}\n(.*?)^```$", FORMAT_DOC.read_text(encoding="utf-8"), re.M | re.S
    )
    assert len(found) == 1, f"one {language} block expected"
    return found[0]


def _lines(name: str) -> list[str]:
    return (EXAMPLES / name).read_text(encoding="utf-8").splitlines()


def _minimal() -> dict:
    space: dict = {}
    exec(compile(_block("python"), str(FORMAT_DOC), "exec"), space)
    return space


def _typed(event: str, values: dict[str, str]) -> dict:
    spec = EVENTS.get(event)
    return {k: convert_value(spec.values.get(k) if spec else None, v) for k, v in values.items()}


def test_event_doc_is_current() -> None:
    assert doc.check(), "run: python3 -m tools.meshlog doc --write"
    assert main(["doc", "--check"]) == 0


def test_check_fails_on_a_stale_file(tmp_path: Path) -> None:
    stale = tmp_path / "events.md"
    assert not doc.check(stale)
    stale.write_text(doc.render() + "extra\n", encoding="utf-8")
    assert not doc.check(stale)
    doc.write(stale)
    assert doc.check(stale)


def test_event_examples_parse() -> None:
    examples = [row for row in doc.render().splitlines() if row.startswith("~1 ")]
    assert len(examples) == len(EVENTS)
    seen = set()
    for row in examples:
        line = parse_line(row)
        assert line.format == "new" and not line.broken, row
        assert set(line.values) <= set(EVENTS[line.event].values), row
        seen.add(line.event)
    assert seen == set(EVENTS)


def test_expected_covers_every_line() -> None:
    want = [(n, i) for n in ("old.log", "new.log") for i in range(1, len(_lines(n)) + 1)]
    assert [(e["file"], e["line"]) for e in EXPECTED] == want


@pytest.mark.parametrize("name", ["old.log", "new.log"])
def test_reader(name: str) -> None:
    for line, want in zip(
        read_log(EXAMPLES / name), (e for e in EXPECTED if e["file"] == name), strict=True
    ):
        got = (line.format, line.event, line.values, line.broken)
        assert got == (want["format"], want["event"], want["values"], want.get("broken", False)), (
            line.raw
        )


@pytest.mark.parametrize("name", ["old.log", "new.log"])
def test_minimal_reader(name: str) -> None:
    parse = _minimal()["parse"]
    for text, want in zip(_lines(name), (e for e in EXPECTED if e["file"] == name), strict=True):
        got = parse(text)
        if want["format"] != "new":
            assert got is None, text
            continue
        assert got["version"] == want.get("version", 1), text
        if got["version"] != 1:
            continue
        assert got["broken"] == want.get("broken", False), text
        assert got.get("event", "") == want["event"], text
        assert _typed(want["event"], got.get("values", {})) == want["values"], text


def test_minimal_reader_counts_like_the_full_one() -> None:
    mine = _minimal()["read"](_lines("new.log"))
    full = [x for x in read_log(EXAMPLES / "new.log") if x.number is not None]
    got = [(x["number"], x["gap"], x["reboot"], x["wall"]) for x in mine if "number" in x]
    assert got == [(x.number, x.gap, x.reboot, x.wall) for x in full]
    assert any(g for _, g, _, _ in got) and any(r for _, _, r, _ in got)


@pytest.mark.skipif(shutil.which("node") is None, reason="node is not installed")
def test_javascript_reader() -> None:
    driver = (
        "const rows = require('fs').readFileSync(0, 'utf8').split('\\n');\n"
        "console.log(JSON.stringify(rows.map(parse)));\n"
    )
    rows = _lines("new.log")
    run = subprocess.run(
        ["node", "-e", _block("js") + driver],
        input="\n".join(rows),
        capture_output=True,
        text=True,
        check=True,
        timeout=60,
    )
    parse = _minimal()["parse"]
    assert json.loads(run.stdout) == [parse(row) for row in rows]


def test_relative_links_resolve() -> None:
    for page in (FORMAT_DOC, doc.DOC):
        for target in re.findall(r"\]\(([^)#:]+)(?:#[^)]*)?\)", page.read_text(encoding="utf-8")):
            assert (page.parent / target).is_file(), f"{page.name}: {target}"
