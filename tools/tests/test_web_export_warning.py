"""The config export card names every secret the exported file contains (setup page of the web GUI)."""

import re
from pathlib import Path

SRC = Path(__file__).resolve().parents[2] / "src"

# export key -> words of the warning on the setup page
WORDS = {
    "node_lpwd": "WiFi password",
    "node_webpwd": "web password",
    "node_passwd": "node password",
    "node_pwd": "MeshCom server password",
    "bt_code": "BT code",
}


def exported_secrets() -> set[str]:
    mask = (SRC / "settings_dump_mask.h").read_text()
    table = re.search(r"kSettingsDumpSecretKeys\[\] = \{(.*?)\};", mask, re.S)
    assert table
    secrets = set(re.findall(r'"(\w+)"', table.group(1)))
    exported = set(re.findall(r'X\("(\w+)"', (SRC / "config_json.h").read_text()))
    return secrets & exported


def test_warning_names_every_exported_secret() -> None:
    page = (SRC / "web_functions" / "web_page_setup.cpp").read_text()
    warning = re.search(r"The file contains secrets in clear text(.*?)Keep it like", page)
    assert warning
    keys = exported_secrets()
    assert keys == set(WORDS), "new or removed secret in the export: update the warning and this table"
    missing = [k for k in sorted(keys) if WORDS[k] not in warning.group(1)]
    assert not missing
