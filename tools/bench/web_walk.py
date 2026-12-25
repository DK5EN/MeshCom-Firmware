#!/usr/bin/env python3
"""Walk through the whole web GUI of a node in a real browser and look for defects.

Opens every page of the navigation, opens every card, every <details> and every dialog that a button opens, reads every
dropdown, and takes screenshots (light and dark, desktop and phone width). Read only: every request that could change or
send something is stopped in the browser (BLOCKED below) and counted, it never reaches the node.

  uv run --no-project --with playwright tools/bench/web_walk.py --out DIR dk5en-1.local [more hosts]

Exit code 1 when a page has a finding (script error, HTTP error, empty dropdown, text wider than the page, missing icon).
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

from playwright.sync_api import Page, Route, sync_playwright

BLOCKED = re.compile(r"/(setparam|callfunction|rm(passwd|webpwd|send|cmd|exec)|config|logout|update|sendmessage)\b|[?&]sendmessage", re.I)
VIEWS = {"desktop": (1280, 900), "phone": (390, 844)}

PROBE = """() => {
  const vis = e => { const r = e.getBoundingClientRect(); return r.width > 0 && r.height > 0; };
  const L = document.querySelector('#content_layer') || document.body, W = document.documentElement.clientWidth;
  const name = e => (e.id || e.className || e.tagName) + ': ' + (e.textContent || '').trim().slice(0, 40);
  const clipped = (e, top) => { for (let p = e.parentElement; p && p !== top; p = p.parentElement) { const o = getComputedStyle(p).overflowX; if (o === 'auto' || o === 'scroll' || o === 'hidden') return true; } return false; };
  return {
    selects: [...L.querySelectorAll('select')].map(s => ({id: s.id, shown: vis(s), value: s.value,
      label: (L.querySelector('label[for="' + s.id + '"]') || {textContent: s.getAttribute('aria-label') || ''}).textContent.trim(),
      options: [...s.options].map(o => o.textContent.trim())})),
    cards: [...L.querySelectorAll('.cardlabel')].map(c => c.textContent.trim()),
    pageWider: document.documentElement.scrollWidth - W,
    outside: [...L.querySelectorAll('*')].filter(e => vis(e) && e.getBoundingClientRect().right > W + 1 && !clipped(e)).slice(0, 5).map(name),
    overCard: [...L.querySelectorAll('.cardlayout *')].filter(e => vis(e) && !e.classList.contains('cardtoggle') && !e.closest('.cardtoggle')
      && e.getBoundingClientRect().right > e.closest('.cardlayout').getBoundingClientRect().right + 1 && !clipped(e, e.closest('.cardlayout'))).slice(0, 5).map(name),
    noIcon: [...document.querySelectorAll('i.ic, img')].filter(e => vis(e) && (e.tagName === 'IMG' ? !e.naturalWidth
      : ![getComputedStyle(e).maskImage, getComputedStyle(e).webkitMaskImage, getComputedStyle(e).backgroundImage].some(v => v && v !== 'none'))).map(name),
    noName: [...L.querySelectorAll('input:not([type=hidden]),select,textarea')].filter(e => vis(e) && !(e.labels && e.labels.length) && !e.getAttribute('aria-label') && !e.getAttribute('aria-labelledby') && !e.title && !e.placeholder).map(e => e.id || e.name || e.outerHTML.slice(0, 60)),
    chars: L.innerText.length,
  };
}"""


def walk(page: Page, host: str, out: Path, theme: str, view: str, shots: bool) -> dict[str, Any]:
    errors: list[str] = []
    blocked: list[str] = []

    def guard(route: Route) -> None:
        url = route.request.url
        if route.request.method != "GET" or BLOCKED.search(url):
            blocked.append(f"{route.request.method} {url.split(host, 1)[-1][:80]}")
            route.abort()
        else:
            route.continue_()

    page.route("**/*", guard)
    page.on("pageerror", lambda e: errors.append(f"script: {e}"))
    page.on("response", lambda r: errors.append(f"HTTP {r.status} {r.url}") if r.status >= 400 else None)
    page.add_init_script(f"localStorage.setItem('mcTheme','{theme}')")
    page.goto(f"http://{host}/", timeout=60000)
    page.wait_for_selector(".nav_button", state="attached", timeout=60000)
    page.wait_for_timeout(2500)
    names: list[str] = page.evaluate(
        """() => [...document.querySelectorAll('.nav_button')].map(b => (b.getAttribute('onclick') || '').match(/^loadPage\\('([a-z]+)'/)).filter(Boolean).map(m => m[1])"""
    )
    pages: dict[str, Any] = {}
    for name in names:
        errors.clear()
        page.evaluate("n => document.querySelector(`.nav_button[onclick^=\"loadPage('${n}'\"]`).click()", name)
        page.wait_for_timeout(1500)
        page.wait_for_load_state("networkidle", timeout=30000) if name not in ("spectrum", "rxlog", "info") else page.wait_for_timeout(4000)
        page.evaluate(
            """() => { document.querySelectorAll('#content_layer .collapsablecard:not(.cardopen) .cardtoggle').forEach(b => b.click());
                       document.querySelectorAll('#content_layer details').forEach(d => d.open = true); }"""
        )
        page.wait_for_timeout(700)
        got = page.evaluate(PROBE)
        shut = page.evaluate("() => document.querySelectorAll('#content_layer .collapsablecard:not(.cardopen)').length")
        if shots:
            page.screenshot(path=str(out / f"{host.split('.')[0] if host[0] != '1' else host}-{view}-{theme}-{name}.png"), full_page=True)
        bad = list(errors)
        if shut:
            bad.append(f"{shut} cards did not open")
        if got["pageWider"] > 1:
            bad.append(f"page is {got['pageWider']} px wider than the window: {got['outside']}")
        bad += [f"over the edge of its card: {n}" for n in got["overCard"]]
        bad += [f"no icon: {n}" for n in got["noIcon"]]
        bad += [f"field without a name: {n}" for n in got["noName"]]
        for s in got["selects"]:
            if not s["options"] or any(o == "" for o in s["options"]):
                bad.append(f"dropdown {s['id']}: empty list or empty entry")
            if len(set(s["options"])) != len(s["options"]):
                bad.append(f"dropdown {s['id']}: double entry")
        raw = page.evaluate("() => { const t = document.querySelector('#content_layer').innerHTML; return [...t].filter(c => (c < ' ' && !'\\n\\r\\t'.includes(c)) || c === '\\ufffd').length; }")
        if raw:
            bad.append(f"{raw} damaged characters in the page")
        if got["chars"] < 20:
            bad.append("page is empty")
        pages[name] = {"findings": bad, "cards": got["cards"], "dropdowns": {s["id"]: s for s in got["selects"]}}
    return {"pages": pages, "blocked": blocked}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("hosts", nargs="+")
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--quick", action="store_true", help="desktop light only")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    found = 0
    with sync_playwright() as p:
        browser = p.chromium.launch()
        for host in a.hosts:
            res: dict[str, Any] = {}
            for view, theme in [("desktop", "light")] if a.quick else [("desktop", "light"), ("desktop", "dark"), ("phone", "light"), ("phone", "dark")]:
                w, h = VIEWS[view]
                ctx = browser.new_context(viewport={"width": w, "height": h}, color_scheme=theme)  # type: ignore[arg-type]
                r = walk(ctx.new_page(), host, a.out, theme, view, True)
                ctx.close()
                res[f"{view}-{theme}"] = r
                if not r["pages"]:
                    found += 1
                    print(f"{host} {view} {theme}: no page found", flush=True)
                for name, pg in r["pages"].items():
                    for f in pg["findings"]:
                        found += 1
                        print(f"{host} {view} {theme} {name}: {f}", flush=True)
                n = sum(len(x["dropdowns"]) for x in r["pages"].values())
                c = sum(len(x["cards"]) for x in r["pages"].values())
                print(f"{host} {view} {theme}: {len(r['pages'])} pages, {c} cards, {n} dropdowns, {len(r['blocked'])} requests stopped", flush=True)
            (a.out / f"{host}.json").write_text(json.dumps(res, indent=1, ensure_ascii=False))
        browser.close()
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
