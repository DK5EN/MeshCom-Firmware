"""tools/settings_dump_lint.py and the masking in test/golden/backup_nodes.py.

All values here are invented.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "test" / "golden"))

import backup_nodes  # noqa: E402
import settings_dump_lint  # noqa: E402

INVENTED = "invented-value"
# Spelled out on purpose: a key lost from the firmware's table must turn red.
CREDENTIALS = ("node_passwd", "node_webpwd", "node_lpwd", "node_pwd", "bt_code",
               "node_aprsispas")


def export(**settings: str) -> dict:
    base = {"node_call": "DK5EN-93", "node_name": "x", "node_bpin": "12"}
    return {"meshcom_config": {"layout": 1, "settings": {**base, **settings}}}


def run(tmp_path: Path, text: str, capsys: pytest.CaptureFixture[str]) -> tuple[int, str]:
    (tmp_path / "anything.dat").write_text(text)
    rc = settings_dump_lint.main([str(tmp_path)])
    out = capsys.readouterr().out
    assert INVENTED not in out
    return rc, out


@pytest.mark.parametrize("key", CREDENTIALS)
def test_unmasked_field_is_red(tmp_path, capsys, key):
    rc, out = run(tmp_path, json.dumps(export(**{key: INVENTED})), capsys)
    assert rc == 1
    assert out.strip().endswith(f"anything.dat: {key}")


def test_kept_checksum_is_red(tmp_path, capsys):
    doc = export(node_lpwd="<masked>")
    doc["meshcom_config"]["crc32"] = "0badc0de"
    rc, out = run(tmp_path, json.dumps(doc), capsys)
    assert rc == 1
    assert out.strip().endswith("anything.dat: crc32")


def test_export_inside_other_text_is_red(tmp_path, capsys):
    text = "HTTP/1.1 200 OK\n\n" + json.dumps(export(node_webpwd=INVENTED)) + "\n"
    assert run(tmp_path, text, capsys)[0] == 1


def test_persist_dump_is_red(tmp_path, capsys):
    text = f"boot log\nnode_call=DK5EN-93\nnode_name=x\nnode_lpwd={INVENTED}\n"
    rc, out = run(tmp_path, text, capsys)
    assert rc == 1
    assert out.strip().endswith("anything.dat: node_lpwd")


def test_masked_export_and_dump_are_green(tmp_path, capsys):
    doc = export(node_lpwd="<masked>", node_pwd="", bt_code="0")
    doc["meshcom_config"]["crc32"] = "<masked>"
    assert run(tmp_path, json.dumps(doc), capsys)[0] == 0
    dump = "node_call=DK5EN-93\nnode_name=x\nnode_lpwd=***\nnode_pwd=\nbt_code=0\n"
    assert run(tmp_path, dump, capsys)[0] == 0


def test_tracked_tree_is_green():
    assert settings_dump_lint.main([]) == 0


def test_mask_covers_every_credential_and_drops_the_checksum():
    doc = export(**{k: INVENTED for k in CREDENTIALS})
    doc["meshcom_config"]["crc32"] = "0badc0de"
    out = backup_nodes.mask(doc)
    assert INVENTED not in json.dumps(out)
    assert "crc32" not in out["meshcom_config"]
    assert out["meshcom_config"]["settings"]["node_bpin"] == "12"


@pytest.mark.parametrize("crc, refused", [("0badc0de", True), ("<masked>", False), (None, False)])
def test_verify_masked_refuses_a_real_checksum(tmp_path, crc, refused):
    doc = backup_nodes.mask(export(node_lpwd=INVENTED))
    if crc:
        doc["meshcom_config"]["crc32"] = crc
    (tmp_path / "settings-base.json").write_text(json.dumps(doc))
    assert bool(backup_nodes.verify_masked(tmp_path)) is refused
