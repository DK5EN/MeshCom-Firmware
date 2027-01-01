#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["markdown-it-py>=3"]
# ///
"""Check and link the translated pages of the fork wiki (default: ~/WebDev/MeshCom-Firmware.wiki).

    uv run tools/wiki_i18n.py check [lang ...] [--pages A,B]   # compare with the English pages
    uv run tools/wiki_i18n.py link                             # links, language row, English commit (all pages)
    uv run tools/wiki_i18n.py stale                            # English pages changed since their translation

A translation is <lang>/<Page>-<lang>.md; GitHub needs unique page names. Translators keep every link target in English.
`link` points links to the translated page and heading, writes the language row on top of every user page and notes the
English commit. It can run again at any time. Language quality is not checked.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

import manual_i18n_check as m

PAGES = """Home Getting-Started Flashing-and-Updates Troubleshooting App-and-Bluetooth-Help Position-Map-and-Telemetry
Messages-and-Mesh Gateway-and-Server Web-Page-Network-and-Remote-Access Radio-Range-and-Antennas Range-and-Link-Budget
How-the-Mesh-Works Power-and-Hardware Saving-Power Solar-Nodes Sensors-and-Alarms Settings-and-Add-ons
Display-and-T-Deck Command-Overview""".split()
LANGS = {"de": "Deutsch", "it": "Italiano", "fr": "Français", "pl": "Polski", "es": "Español", "pt": "Português",
         "el": "Ελληνικά", "ja": "日本語"}
# shown under the language row of a translated page; {en} is the English page
NOTES = {
    "de": "Mit KI aus dem Englischen übersetzt, noch nicht gegengelesen. Im Zweifel gilt die [englische Seite]({en}).",
    "it": "Tradotto con l'IA dall'inglese, non ancora controllato da un madrelingua. In caso di dubbio vale la [pagina inglese]({en}).",
    "fr": "Traduit de l'anglais par IA, pas encore relu par une personne de langue maternelle. En cas de doute, la [page anglaise]({en}) fait foi.",
    "pl": "Przetłumaczone z angielskiego przez AI, jeszcze niesprawdzone przez rodzimego użytkownika języka. W razie wątpliwości obowiązuje [strona angielska]({en}).",
    "es": "Traducido del inglés con IA, todavía sin revisar por un hablante nativo. En caso de duda vale la [página en inglés]({en}).",
    "pt": "Traduzido do inglês com IA, ainda não revisto por um falante nativo. Em caso de dúvida, vale a [página em inglês]({en}).",
    "el": "Μετάφραση από τα αγγλικά με τεχνητή νοημοσύνη, δεν έχει ελεγχθεί ακόμη από φυσικό ομιλητή. Σε περίπτωση αμφιβολίας ισχύει η [αγγλική σελίδα]({en}).",
    "ja": "英語からAIで翻訳したもので、日本語を母語とする人の確認はまだ受けていません。疑問があるときは[英語のページ]({en})を正としてください。"
    "周波数、出力、規則はヨーロッパを基準にしています。日本で送信する前に、ご自分の免許の内容とバンドプランを必ず確認してください。",
}
ROW = re.compile(r"<!-- languages -->.*?<!-- /languages -->\n*", re.S)
SOURCE = re.compile(r"\n*<!-- source ([0-9a-f]+) -->\n*")
LINK = re.compile(r"(\]\()([A-Za-z][\w-]*)?(#[^)\s]+)?(\))")


class Wiki:
    def __init__(self, root: Path) -> None:
        self.root = root
        self.en = {p.stem: self.doc(p) for p in sorted(root.glob("*.md")) if not p.stem.startswith("_")}
        self.tr = {(lang, p): self.doc(f) for lang in LANGS for p in PAGES if (f := self.path(lang, p)).exists()}

    def path(self, lang: str, page: str) -> Path:
        return self.root / lang / f"{page}-{lang}.md"

    def doc(self, path: Path) -> m.Doc:
        d = m.Doc.__new__(m.Doc)
        text = SOURCE.sub("\n", ROW.sub("", path.read_text(encoding="utf-8")))
        d.load(path, self.root, text)
        return d

    def split(self, lang: str, href: str, page: str) -> tuple[str, int] | None:
        """Page and heading index of a wiki link, None for other links. Index -1: no anchor, -2: not found."""
        if re.match(r"[a-z]+:", href) or href.startswith("images/"):
            return None
        from urllib.parse import unquote

        name, _, anchor = unquote(href).partition("#")
        doc: m.Doc | None
        if not name:
            name, doc = page, self.tr.get((lang, page)) if lang else self.en[page]
            if doc and anchor not in doc.anchors:
                doc = self.en[page]
        elif lang and name.endswith(f"-{lang}"):
            name = name.removesuffix(f"-{lang}")
            doc = self.tr.get((lang, name))
        else:
            doc = self.en.get(name)
        if doc is None:
            return name, -2
        return name, (doc.anchors.index(anchor) if anchor in doc.anchors else -2) if anchor else -1

    def key(self, lang: str, href: str, page: str) -> str:
        s = self.split(lang, href, page)
        return href if s is None else f"{s[0]}#{s[1] if s[1] != -2 else 'MISSING ' + href}"


def check(w: Wiki, lang: str, pages: list[str]) -> int:
    bad = 0
    for page in pages:
        t = w.tr.get((lang, page))
        if t is None:
            print(f"FAIL {lang}/{page}: not translated")
            bad += 1
            continue
        e = w.en[page]
        for line in m.compare(e, t):
            print(line.replace("@", f"{lang}/{page}", 1))
            bad += line.startswith("FAIL")
        a, b = (Counter(w.key(x, h, page) for h in d.links) for x, d in (("", e), (lang, t)))
        if a != b:
            print(f"FAIL {lang}/{page}: links: {m.diff(a, b)}")
            bad += 1
    print(f"{lang}: {len(pages)} page(s), {bad} problem(s)")
    return bad


def language_row(w: Wiki, lang: str, page: str) -> str:
    cells = ["**English**" if not lang else f"[English]({page})"]
    cells += [f"**{n}**" if x == lang else f"[{n}]({page}-{x})" for x, n in LANGS.items() if (x, page) in w.tr]
    note = f"> {NOTES[lang].format(en=page)}\n\n" if lang else ""
    return f"<!-- languages -->\n\n{' · '.join(cells)}\n\n{note}<!-- /languages -->\n\n"


def link(w: Wiki) -> None:
    sha = subprocess.run(["git", "-C", str(w.root), "rev-parse", "--short=9", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    for (lang, page), d in w.tr.items():
        raw = d.path.read_text(encoding="utf-8")

        def target(g: re.Match[str], lang: str = lang, page: str = page) -> str:
            href = (g[2] or "") + (g[3] or "")
            s = w.split(lang, href, page) if href else None
            if s is None or s[1] == -2 or (lang, s[0]) not in w.tr:
                return g[0]
            name = "" if g[2] is None else f"{s[0]}-{lang}"
            return f"]({name}{'#' + w.tr[lang, s[0]].anchors[s[1]] if s[1] >= 0 else ''})"

        body = SOURCE.sub("\n", ROW.sub("", raw)).strip("\n")
        old = SOURCE.search(raw)
        body = re.sub(r"(`+[^`]*`+)|" + LINK.pattern,
                      lambda g: g[0] if g[1] else target(re.match(LINK, g[0])), body)  # type: ignore[arg-type]
        d.path.write_text(f"{language_row(w, lang, page)}{body}\n\n<!-- source {old[1] if old else sha} -->\n", encoding="utf-8")
    for page in PAGES:
        p = w.en[page].path
        body = ROW.sub("", p.read_text(encoding="utf-8"))
        p.write_text((language_row(w, "", page) if any((x, page) in w.tr for x in LANGS) else "") + body, encoding="utf-8")
    print(f"{len(w.tr)} translated pages linked")


def stale(w: Wiki) -> int:
    n = 0
    for (lang, page), d in w.tr.items():
        g = SOURCE.search(d.path.read_text(encoding="utf-8"))
        if not g:
            print(f"{lang}/{page}: no source commit, run `link`")
            n += 1
            continue
        old = subprocess.run(["git", "-C", str(w.root), "show", f"{g[1]}:{page}.md"], capture_output=True, text=True).stdout
        if ROW.sub("", old).strip() != ROW.sub("", w.en[page].path.read_text(encoding="utf-8")).strip():
            print(f"{lang}/{page}: English changed since {g[1]}")
            n += 1
    print(f"{n} stale page(s)")
    return n


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["check", "link", "stale"])
    ap.add_argument("langs", nargs="*")
    ap.add_argument("--pages", default=",".join(PAGES))
    ap.add_argument("--wiki", type=Path, default=Path.home() / "WebDev/MeshCom-Firmware.wiki")
    a = ap.parse_args()
    w = Wiki(a.wiki.resolve())
    if a.cmd == "link":
        link(w)
        return 0
    if a.cmd == "stale":
        return 1 if stale(w) else 0
    return 1 if sum(check(w, lang, a.pages.split(",")) for lang in a.langs or LANGS) else 0


if __name__ == "__main__":
    sys.exit(main())
