"""tools/safeboot_inputs.py: which Safeboot image an upload needs, when it is outdated, what a built one must contain."""

import re
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
import safeboot_inputs as sbi  # noqa: E402

ENV = "esp32-safeboot"


def write(root: Path, rel: str, text: str) -> None:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)


@pytest.fixture
def tree(tmp_path):
    write(tmp_path, "platformio.ini",
          "[env]\nx = 1\n\n[env:esp32-safeboot]\nboard = a\nboard_build.partitions = p.csv\n\n[env:app]\ny = 1\n")
    write(tmp_path, "p.csv", "nvs")
    write(tmp_path, "src/safeboot/main.cpp", '#include "../shared.h"\n#include <Arduino.h>\n')
    write(tmp_path, "src/safeboot/safeboot_ver.h", '#define SAFEBOOT_MARKER "MCSB;ver;003"\n')
    write(tmp_path, "src/shared.h", '  #  include "deep.h"\n')
    write(tmp_path, "src/deep.h", "1")
    write(tmp_path, "src/other.cpp", "1")
    for s in sbi.SEEDS:
        write(tmp_path, f"src/{s}", "1")
    return tmp_path


def build(tree: Path) -> Path:
    b = tree / ".pio/build"
    write(b, f"{ENV}/safeboot.bin", "image")
    write(b, f"{ENV}/{sbi.STAMP}", sbi.input_hash(tree, ENV) + "\n")
    return b


def test_image_of():
    assert sbi.image_of("esptool 0x10000 $PROJECT_BUILD_DIR/esp32-safeboot/safeboot.bin 0xC0000 x") == (
        "esp32-safeboot", "safeboot.bin")
    assert sbi.image_of("0x10000 /a b/esp32-S3-safeboot/safeboot-s3.bin") == ("esp32-S3-safeboot", "safeboot-s3.bin")
    assert sbi.image_of("nrfutil dfu") is None
    assert sbi.image_of(None) is None


def test_current_until_an_input_changes(tree):
    b = build(tree)
    assert sbi.is_current(tree, b, ENV, "safeboot.bin")
    write(tree, "src/other.cpp", "2")  # not part of Safeboot
    write(tree, "platformio.ini", (tree / "platformio.ini").read_text().replace("y = 1", "y = 2"))
    assert sbi.is_current(tree, b, ENV, "safeboot.bin")


@pytest.mark.parametrize("rel", ["src/safeboot/main.cpp", "src/deep.h", "src/settings_schema.cpp", "p.csv"])
def test_changed_input_is_outdated(tree, rel):
    b = build(tree)
    (tree / rel).write_text((tree / rel).read_text() + "\n// changed\n")
    assert not sbi.is_current(tree, b, ENV, "safeboot.bin")


def test_changed_env_section_or_new_file_is_outdated(tree):
    b = build(tree)
    write(tree, "src/safeboot/new.h", "1")
    assert not sbi.is_current(tree, b, ENV, "safeboot.bin")
    b = build(tree)
    write(tree, "platformio.ini", (tree / "platformio.ini").read_text().replace("board = a", "board = b"))
    assert not sbi.is_current(tree, b, ENV, "safeboot.bin")


@pytest.mark.parametrize("gone", ["safeboot.bin", sbi.STAMP])
def test_missing_image_or_stamp_is_outdated(tree, gone):
    b = build(tree)
    (b / ENV / gone).unlink()
    assert not sbi.is_current(tree, b, ENV, "safeboot.bin")


def test_marker_check(tree):
    img = tree / "i.bin"
    img.write_bytes(b"x" * 100 + b"MCSB;ver;003" + b"y" * 100)
    sbi.check_marker(tree, img)
    img.write_bytes(b"MCSB;ver;002")
    with pytest.raises(ValueError, match="missing"):
        sbi.check_marker(tree, img)
    img.write_bytes(b"x" * (sbi.MARKER_WITHIN + 1) + b"MCSB;ver;003")
    with pytest.raises(ValueError, match="must be within"):
        sbi.check_marker(tree, img)


def test_repo_inputs_match_the_build(tree):
    """The seeds are what platformio.ini compiles, and the include walk finds the shared headers."""
    ini = (REPO / "platformio.ini").read_text()
    for env in ("esp32-safeboot", "esp32-S3-safeboot"):
        section = sbi.ini_section(ini, f"env:{env}")
        built = re.findall(r"^\s*\+<([^>]+)>", section.split("build_src_filter", 1)[1], re.M)
        assert sorted(built) == sorted(["safeboot/*", *sbi.SEEDS])
        assert re.search(r"^board_build\.partitions = ", section, re.M)
    names = {f.relative_to(REPO).as_posix() for f in sbi.source_files(REPO)}
    assert {"src/safeboot/ota.html", "src/configuration_global.h", "src/esp32/netif_mtu.h", "src/mc_board_id.h"} <= names


def test_images_are_not_in_the_repository():
    for name in ("safeboot.bin", "safeboot-s3.bin"):
        assert f"\n/{name}\n" in (REPO / ".gitignore").read_text()
