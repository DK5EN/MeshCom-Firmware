#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["markdown-it-py>=3"]
# ///
"""Compare the translated manuals in docs/i18n/<lang>/ with the English originals.

    uv run tools/manual_i18n_check.py [lang ...]      # default: every language directory

English: docs/USER_MANUAL.md and docs/handbook/*.md. A translation keeps the file names, the order of headings,
tables and lists, every inline code span, every command in a code block, every number and every link. A link with
an anchor must point at the same heading as in English. Text between the translation-note markers is not compared.
Exit code 1 if anything differs. Language quality is not checked.
"""

from __future__ import annotations

import re
import sys
import unicodedata
from collections import Counter
from pathlib import Path

from markdown_it import MarkdownIt

DOCS = Path(__file__).resolve().parent.parent / "docs"
I18N = DOCS / "i18n"
NOTE = re.compile(r"<!-- translation-note -->.*?<!-- /translation-note -->\n*", re.S)
MD = MarkdownIt("commonmark").enable("table")
SKIP_LINKS = {DOCS / "BENUTZERHANDBUCH.md"}


def sources() -> list[Path]:
    return [DOCS / "USER_MANUAL.md", *sorted((DOCS / "handbook").glob("*.md"))]


def slug(text: str, seen: Counter[str]) -> str:
    """The anchor GitHub makes from a heading."""
    keep = (c for c in text.strip().lower() if c in " -_" or unicodedata.category(c)[0] in "LMN")
    s = "".join(keep).replace(" ", "-")
    seen[s] += 1
    return s if seen[s] == 1 else f"{s}-{seen[s] - 1}"


class Doc:
    def __init__(self, path: Path, home: Path) -> None:
        self.raw = path.read_text(encoding="utf-8")
        self.load(path, home, NOTE.sub("", self.raw))

    def load(self, path: Path, home: Path, text: str) -> None:
        self.path, self.home = path, home
        self.headings: list[str] = []
        self.anchors: list[str] = []
        self.structure: list[str] = []
        self.code: Counter[str] = Counter()
        self.fences: list[list[str]] = []
        self.links: list[str] = []
        self.strong = 0
        self.stray: list[str] = []
        plain: list[str] = []
        seen: Counter[str] = Counter()
        tokens = MD.parse(text)
        for i, t in enumerate(tokens):
            if t.type == "heading_open":
                inline = tokens[i + 1]
                title = "".join(c.content for c in inline.children or [] if c.type in ("text", "code_inline"))
                self.headings.append(t.tag)
                self.anchors.append(slug(title, seen))
            if t.type in ("heading_open", "tr_open", "td_open", "th_open", "bullet_list_open", "ordered_list_open",
                          "list_item_open", "blockquote_open", "fence", "paragraph_open"):
                self.structure.append(t.tag or t.type)
            if t.type == "fence":
                self.fences.append(re.findall(r"(?<!\S)(?:--[\w-]+|https?://\S+)", t.content))
                plain.append(t.content)
            for c in t.children or []:
                if c.type == "code_inline":
                    self.code[c.content] += 1
                elif c.type == "strong_open":
                    self.strong += 1
                elif c.type == "link_open":
                    self.links.append(str(c.attrs["href"]))
                elif c.type == "text":
                    plain.append(c.content)
                    if "**" in c.content:
                        self.stray.append(c.content[:60])
        self.numbers = Counter(re.findall(r"\d+", unicodedata.normalize("NFKC", " ".join(plain))))


def link_key(doc: Doc, href: str, docs: dict[Path, Doc]) -> str:
    """A link as 'file relative to the manual root # heading index', the same in every language."""
    if re.match(r"[a-z]+:", href):
        return href
    from urllib.parse import unquote

    file, _, anchor = unquote(href).partition("#")
    target = (doc.path.parent / file).resolve() if file else doc.path
    if target in SKIP_LINKS:
        return "german-manual"
    if not target.exists():
        return f"MISSING FILE {href}"
    name = target.relative_to(doc.home) if target in docs else target.relative_to(DOCS.parent)
    if not anchor:
        return str(name)
    if target not in docs or anchor not in docs[target].anchors:
        return f"MISSING ANCHOR {href}"
    return f"{name}#{docs[target].anchors.index(anchor)}"


def diff(a: Counter[str], b: Counter[str]) -> str:
    parts = []
    if a - b:
        parts.append("missing " + ", ".join(f"{k!r} x{v}" for k, v in list((a - b).items())[:12]))
    if b - a:
        parts.append("extra " + ", ".join(f"{k!r} x{v}" for k, v in list((b - a).items())[:12]))
    return "; ".join(parts)


def compare(e: Doc, t: Doc) -> list[str]:
    """Differences between two pages except links; '@' stands for the page name."""
    out: list[str] = []
    if e.headings != t.headings:
        out.append("FAIL @: " + f"headings: {len(e.headings)} in English, {len(t.headings)} here, or another level")
    elif e.structure != t.structure:
        k = next((i for i, (x, y) in enumerate(zip(e.structure, t.structure)) if x != y), min(len(e.structure), len(t.structure)))
        n = e.structure[:k].count("h1") + sum(s in ("h2", "h3", "h4") for s in e.structure[:k])
        out.append("FAIL @: " + f"structure differs below heading no. {n} ({t.anchors[n - 1] if n else 'top'}): "
                  f"English {e.structure[k:k + 4]}, here {t.structure[k:k + 4]}")
    if e.code != t.code:
        out.append("FAIL @: " + "inline code: " + diff(e.code, t.code))
    if e.fences != t.fences:
        out.append("FAIL @: " + "commands or addresses in code blocks differ")
    if e.strong != t.strong:
        out.append("FAIL @: " + f"bold texts: {e.strong} in English, {t.strong} here")
    if t.stray:
        out.append("FAIL @: " + f"** shown as text, bold does not render: {t.stray[:3]}")
    if e.numbers - t.numbers:
        out.append("FAIL @: " + "numbers " + diff(e.numbers, t.numbers))
    elif t.numbers - e.numbers:
        out.append(f"note @: numbers {diff(e.numbers, t.numbers)}")
    return out


def check(lang: str) -> int:
    home = I18N / lang
    en = {p: Doc(p, DOCS) for p in sources()}
    tr = {q: Doc(q, home) for p in en if (q := home / p.relative_to(DOCS)).exists()}
    bad = 0

    def fail(file: Path, msg: str) -> None:
        nonlocal bad
        bad += 1
        print(f"FAIL {lang}/{file}: {msg}")

    for p, e in en.items():
        rel = p.relative_to(DOCS)
        t = tr.get(home / rel)
        if t is None:
            fail(rel, "not translated")
            continue
        for line in compare(e, t):
            print(line.replace("@", f"{lang}/{rel}", 1))
            bad += line.startswith("FAIL")
        le = Counter(link_key(e, h, en) for h in e.links)
        lt = Counter(link_key(t, h, tr) for h in t.links)
        if le != lt:
            fail(rel, "links: " + diff(le, lt))
        if "<!-- translation-note -->" not in t.raw and rel.name in ("USER_MANUAL.md", "README.md"):
            fail(rel, "translation note missing")
    print(f"{lang}: {len(tr)} of {len(en)} files, {bad} problem(s)")
    return bad


def main() -> int:
    langs = sys.argv[1:] or sorted(d.name for d in I18N.iterdir() if d.is_dir())
    return 1 if sum(check(lang) for lang in langs) else 0


if __name__ == "__main__":
    sys.exit(main())
