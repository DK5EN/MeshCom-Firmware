"""Tests for tools/dup_check.py, the gate against new copies of code."""

from __future__ import annotations

import importlib.util
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("dup_check", ROOT / "tools" / "dup_check.py")
assert spec and spec.loader
dc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dc)

PAIR = ("src/a.cpp", "src/b.cpp")


def block(count: int, prefix: str = "v") -> str:
    return "".join(f"int {prefix}{i} = {i};\n" for i in range(count))


def tree(root: Path, **sources: str) -> None:
    (root / "src").mkdir(exist_ok=True)
    (root / "tools").mkdir(exist_ok=True)
    for name, text in sources.items():
        (root / "src" / f"{name}.cpp").write_text(text, encoding="utf-8")


def allow(root: Path, lines: int) -> Path:
    path = root / dc.ALLOW
    path.write_text(f"# head\n{PAIR[0]}\t{PAIR[1]}\t{lines}\thardware\n", encoding="utf-8")
    return path


def run(root: Path, *args: str) -> int:
    return dc.main(["--root", str(root), *args])


def test_new_copy_across_files(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    tree(tmp_path, a=block(12), b="int other;\n" + block(12))
    assert run(tmp_path) == 1
    out = capsys.readouterr().out
    assert "src/a.cpp:1 src/b.cpp:2 12 lines" in out
    assert "one shared file" in out


def test_comments_and_whitespace_do_not_hide_a_copy(tmp_path: Path) -> None:
    changed = "#include <x.h>\n/* head\n*/\n" + "".join(
        f"{{\n\n\tint   v{i}  =\t{i}; // {i}\n}}\n" for i in range(10))
    tree(tmp_path, a=block(10), b=changed)
    _, totals = dc.scan(dc.load(tmp_path))
    assert totals == {PAIR: 10}


def test_nine_lines_are_no_copy(tmp_path: Path) -> None:
    tree(tmp_path, a=block(9), b=block(9))
    assert run(tmp_path) == 0


def test_copy_inside_one_file_is_found_once(tmp_path: Path) -> None:
    tree(tmp_path, a=block(15) + "int between;\n" + block(15))
    runs, totals = dc.scan(dc.load(tmp_path))
    assert runs == [("src/a.cpp", 1, "src/a.cpp", 17, 15)]
    assert totals == {("src/a.cpp", "src/a.cpp"): 15}


@pytest.mark.parametrize("allowed, code", [
    (12, 0), (12 - dc.SLACK, 0), (12 + dc.SLACK, 0),  # a fix in both halves
    (11 - dc.SLACK, 1), (13 + dc.SLACK, 1), (0, 1)])
def test_allowlist_has_a_small_slack(tmp_path: Path, allowed: int, code: int) -> None:
    tree(tmp_path, a=block(12), b=block(12))
    allow(tmp_path, allowed)
    assert run(tmp_path) == code


def test_too_generous_entry_names_the_number(
        tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    tree(tmp_path, a=block(12), b=block(12))
    allow(tmp_path, 20)
    assert run(tmp_path) == 1
    assert "write 12" in capsys.readouterr().out


def test_pairs_are_string_sorted(tmp_path: Path) -> None:
    for folder in ("t-deck", "t-deck-pro"):
        (tmp_path / "src" / folder).mkdir(parents=True)
        (tmp_path / "src" / folder / "x.cpp").write_text(block(10), encoding="utf-8")
    _, totals = dc.scan(dc.load(tmp_path))
    assert list(totals) == [("src/t-deck-pro/x.cpp", "src/t-deck/x.cpp")]


def test_comment_markers_inside_strings_survive() -> None:
    lines = dc.normalise('a("//x"); b("/*"); // gone\nc(\'"\'); n = 1\'000; /* gone */\nd();\n')
    assert [text for _, text in lines] == [
        'a("//x"); b("/*");', 'c(\'"\'); n = 1\'000;', "d();"]


def test_write_only_lowers(tmp_path: Path) -> None:
    tree(tmp_path, a=block(12), b=block(12), c=block(12, "w"), d=block(12, "w"))
    path = allow(tmp_path, 30)
    assert run(tmp_path, "--write") == 1  # c/d stays unlisted
    text = path.read_text(encoding="utf-8")
    assert f"{PAIR[0]}\t{PAIR[1]}\t12\thardware" in text
    assert "src/c.cpp" not in text

    allow(tmp_path, 10)
    assert run(tmp_path, "--write") == 1  # c/d again
    assert "\t10\thardware" in path.read_text(encoding="utf-8")
