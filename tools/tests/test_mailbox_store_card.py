"""WEB-UI-02 wave 2 (task E): the store node settings live on the mailbox page only.
The mailbox page source carries every store param; the setup page source carries none."""

import os
from pathlib import Path

ROOT = Path(os.environ.get("MC_TEST_ROOT", Path(__file__).resolve().parents[2]))
MAILBOX = "src/web_functions/web_page_mailbox.cpp"
SETUP = "src/web_functions/web_page_setup.cpp"
# Element ids / names as they appear in the page source (the handlers in web_setup.cpp are unchanged).
MARKERS = (
    'id=\\"storemode\\"',
    'name=\\"storemode\\"',
    "setvalue('store',",
    '"storecall"',
    '"storetime"',
    '"storeslots"',
    '"storenotice"',
    'cardlabel\\">Store node<',
)


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def test_mailbox_page_carries_every_store_param() -> None:
    src = _read(MAILBOX)
    missing = [m for m in MARKERS if m not in src]
    assert not missing, f"mailbox page lacks {missing}"


def test_store_card_sits_above_the_status_chips_and_inside_the_guard() -> None:
    src = _read(MAILBOX)
    assert src.index("#if defined(ENABLE_MSGSTORE)") < src.index('cardlabel\\">Store node<')
    assert src.index('cardlabel\\">Store node<') < src.index('class=\\"mbx-toolbar\\"')
    assert src.count('cardlabel\\">Store node<') == 1


def test_setup_page_carries_no_store_param() -> None:
    # Passes only once writer A (WEB-UI-02 wave 2, task A) has removed the block from web_page_setup.cpp.
    src = _read(SETUP)
    left = [m for m in MARKERS if m in src]
    assert not left, f"setup page still carries {left}"


def test_store_card_toggle_has_a_name_and_a_state() -> None:
    # WEB-UI-02 (BITV 4.1.2): the toggle has no text; mc.js keeps aria-expanded in sync
    src = _read(MAILBOX)
    assert 'cardtoggle\\" aria-label=\\"Open/close Store node\\" aria-expanded=\\"false\\"' in src


def test_message_table_scrolls_inside_the_page() -> None:
    """WEB-UI-02 Chrome check: the ten-column table overflowed the page by 53 px at 674 px."""
    src = _read(MAILBOX)
    assert 'class=\\"tblscroll\\"><table>' in src and "</table></div>" in src
    css = _read("src/web_functions/web/mc.css")
    assert ".tblscroll {overflow-x:auto;" in css
