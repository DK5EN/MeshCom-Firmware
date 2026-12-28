#!/usr/bin/env python3
"""Generate and publish the MeshCom web flasher for GitHub Pages.

The generator never carries a hand-maintained list of flash offsets or chip
families. Both are derived from the tree:

  * offsets and the per-board part list come from the effective
    ``upload_command`` of the environment (``platformio.ini`` and the variant
    files), i.e. from the exact esptool invocation the project itself uses;
  * the chip family comes from ``build.mcu`` in the board JSON.

Only the human-facing display names are a table, and they live here, once.

Usage:
    uv run tools/pages_flasher.py stage   --version v4.41a.12.25
    uv run tools/pages_flasher.py publish --version v4.41a.12.25 [--push]
    uv run tools/pages_flasher.py check   --version v4.41a.12.25

--keep defaults to 1: the flasher offers only the newest release.
"""

from __future__ import annotations

import argparse
import configparser
import datetime as _dt
import glob
import hashlib
import json
import os
import re
import shutil
import ssl
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# The 35 release environments, minus the two safeboot helper envs, which are
# inputs rather than boards. Mirrors the Fallback appendix of
# .claude/commands/release-firmware.md; t5_epaper and esp32-external-radio are
# deliberately absent.
RELEASE_ENVS = [
    "E22-DevKitC",
    "E22_1262-DevKitC",
    "E22_1262_S3-DevKitC-1-N16R8",
    "E22_1268_S3-DevKitC-1-N16R8",
    "EoRa-S3-400TB",
    "E22_XML-DevKitC",
    "esp32-loraprs-e22",
    "esp32-loraprs-ra01",
    "heltec_wifi_lora_32_V2",
    "heltec_wifi_lora_32_V3",
    "heltec_wifi_lora_32_V4",
    "heltec_wireless_stick",
    "heltec_wireless_tracker",
    "LilyGo_T-Beam-1W",
    "T-ETH-ELITE_1262",
    "LilyGo_T3_S3_V1_3",
    "ttgo-lora32-v21",
    "ttgo_tbeam",
    "ttgo_tbeam_supreme",
    "ttgo_tbeam_SX1262",
    "ttgo_tbeam_SX1268",
    "LilyGo_T_Connect_Pro",
    "t_deck",
    "t_deck_plus",
    "t_deck_pro",
    "vision-master-e213",
    "vision-master-e290",
    "vision-master-e290-otp",
    "wireless-paper",
    "heltec_t114",
    "t_echo",
    "wiscore_rak4631",
    "faketec_v4",
]

# env -> (vendor group, board name). The radio chip is NOT in here: it is
# derived from the variant's configuration.h and appended by radio_label().
DISPLAY = {
    "heltec_wifi_lora_32_V2": ("Heltec", "WiFi LoRa 32 V2"),
    "heltec_wifi_lora_32_V3": ("Heltec", "WiFi LoRa 32 V3"),
    "heltec_wifi_lora_32_V4": ("Heltec", "WiFi LoRa 32 V4"),
    "heltec_wireless_stick": ("Heltec", "Wireless Stick V3"),
    "heltec_wireless_tracker": ("Heltec", "Wireless Tracker"),
    "vision-master-e213": ("Heltec", "Vision Master E213"),
    "vision-master-e290": ("Heltec", "Vision Master E290"),
    "vision-master-e290-otp": ("Heltec", "Vision Master E290"),
    "wireless-paper": ("Heltec", "Wireless Paper"),
    "heltec_t114": ("Heltec", "Mesh Node T114"),
    "ttgo_tbeam": ("LilyGo", "T-Beam"),
    "ttgo_tbeam_SX1262": ("LilyGo", "T-Beam"),
    "ttgo_tbeam_SX1268": ("LilyGo", "T-Beam"),
    "ttgo_tbeam_supreme": ("LilyGo", "T-Beam Supreme"),
    "LilyGo_T-Beam-1W": ("LilyGo", "T-Beam 1 W"),
    "LilyGo_T3_S3_V1_3": ("LilyGo", "T3-S3 V1.3"),
    "LilyGo_T_Connect_Pro": ("LilyGo", "T-Connect Pro"),
    "T-ETH-ELITE_1262": ("LilyGo", "T-ETH-Elite"),
    "ttgo-lora32-v21": ("LilyGo", "TTGO LoRa32 V2.1"),
    "t_deck": ("LilyGo", "T-Deck"),
    "t_deck_plus": ("LilyGo", "T-Deck Plus"),
    "t_deck_pro": ("LilyGo", "T-Deck Pro"),
    "t_echo": ("LilyGo", "T-Echo"),
    "wiscore_rak4631": ("RAKwireless", "WisBlock RAK4631"),
    "faketec_v4": ("DIY", "FakeTec v4 (nRF52840 + HT-RA62)"),
    "E22-DevKitC": ("DevKit", "ESP32 DevKitC + E22"),
    "E22_1262-DevKitC": ("DevKit", "ESP32 DevKitC + E22-900M22S"),
    "E22_XML-DevKitC": ("DevKit", "ESP32 DevKitC + E22 (XML)"),
    "E22_1262_S3-DevKitC-1-N16R8": ("DevKit", "ESP32-S3 DevKitC-1 + E22-900M30S"),
    "E22_1268_S3-DevKitC-1-N16R8": ("DevKit", "ESP32-S3 DevKitC-1 + E22-400M30S"),
    "EoRa-S3-400TB": ("Ebyte", "EoRa-S3-400TB"),
    "esp32-loraprs-e22": ("DevKit", "LoRa-APRS ESP32 + E22"),
    "esp32-loraprs-ra01": ("DevKit", "LoRa-APRS ESP32 + RA-01"),
}

# Images built from one variant directory run on the same board and report the
# same hardware ID; nothing the page can read tells them apart. Each gets the
# marking the user checks on the board instead. Every env of such a group needs
# one (same_board_groups() refuses otherwise). The E290 panels differ in their
# refresh waveform only; the marking is on the display's flex cable
# (variants/vision-master-e290/platformio.ini).
VARIANT_LABEL = {
    "vision-master-e290": "Displaykabel 15-22243",
    "vision-master-e290-otp": "Displaykabel FPC-7519revb",
}

# Which RadioLib class each variant define actually instantiates. Ground truth
# is the `extern SX12xx radio;` blocks in src/lora_functions.cpp and
# src/lora_setchip.cpp -- not the define's name, which does not always match
# (SX126X declares an SX1268, SX126x_V3 declares nothing on its own).
RADIO_DEFINE_TO_CHIP = {
    "SX127X": "SX1278",
    "SX1262X": "SX1262",
    "SX126X": "SX1268",
    "SX1262_E22": "SX1262",
    "SX1268_E22": "SX1268",
    "USING_SX1262": "SX1262",
    "SX1262_V3": "SX1262",
    "SX1262_V4": "SX1262",
    "SX1262_E290": "SX1262",
    "SX1262_WIRELESS_PAPER": "SX1262",
    "BOARD_E220": "LLCC68",
}

# SX1276/77/78/79 are one piece of silicon sold for different frequency bands;
# the firmware drives all four through RadioLib's SX1278 class, so a single
# image covers every one of them. The SX126x parts really are different chips.
CHIP_LABEL = {
    "SX1278": "SX1276/77/78/79",
    "SX1262": "SX1262",
    "SX1268": "SX1268",
    "LLCC68": "LLCC68",
}

# The nRF52 boards take the SX126x-RAK4630 driver (src/nrf52/nrf52_main.cpp),
# which has no variant define to read.
NRF52_CHIP = "SX1262"

_VARIANT_INCLUDE = re.compile(r"-I\s*variants/(\S+)")


def variant_dir(cfg, env: str) -> str:
    """The variants/ subdirectory an env compiles against.

    Read from the env's `-I variants/<dir>` build flag, the include that makes
    its configuration.h the one the firmware sees. Most envs write
    ${this.__env__}; an env that extends another and shares its variant (the
    E290 OTP image) names the directory outright.
    """
    flags = resolve(cfg, env, "build_flags") or ""
    dirs = {d.replace("${this.__env__}", env) for d in _VARIANT_INCLUDE.findall(flags)}
    if len(dirs) > 1:
        raise SystemExit(f"{env}: build_flags include several variant dirs {sorted(dirs)}")
    return dirs.pop() if dirs else env


def variant_header(cfg, env: str, repo: Path = REPO) -> Path:
    """variants/<dir>/configuration.h of an env; refuses when it is missing."""
    d = variant_dir(cfg, env)
    cfg_h = repo / "variants" / d / "configuration.h"
    if not cfg_h.is_file():
        raise SystemExit(f"{env}: no variants/{d}/configuration.h")
    return cfg_h


def radio_chip(cfg, env: str, family: str, repo: Path = REPO) -> str:
    """The RadioLib class this env's firmware instantiates."""
    if family == "NRF52":
        return NRF52_CHIP
    cfg_h = variant_header(cfg, env, repo)
    found = set()
    for line in cfg_h.read_text(errors="replace").splitlines():
        parts = line.strip().split()
        if len(parts) >= 2 and parts[0] == "#define" and parts[1] in RADIO_DEFINE_TO_CHIP:
            found.add(RADIO_DEFINE_TO_CHIP[parts[1]])
    if len(found) != 1:
        raise SystemExit(f"{env}: radio defines resolve to {sorted(found) or 'nothing'}")
    return found.pop()


MCU_FAMILY = {
    "esp32": "ESP32",
    "esp32s2": "ESP32-S2",
    "esp32s3": "ESP32-S3",
    "esp32c3": "ESP32-C3",
    "esp32c6": "ESP32-C6",
    "nrf52840": "NRF52",
    "nrf52832": "NRF52",
}

UF2_FAMILY_ID = "0xADA52840"


# --------------------------------------------------------------------------
# board detection data (detect.json)
# --------------------------------------------------------------------------

_DEFINE_INT = re.compile(r"^\s*#define\s+(\w+)\s+(\d+)\b")
_MODUL_HARDWARE = re.compile(r"^\s*#define\s+MODUL_HARDWARE\s+(\w+)\b")
_PMU_DEFINE = re.compile(r"^\s*#define\s+XPOWERS_CHIP_(AXP192|AXP2101)\b")


def hardware_ids(repo: Path = REPO) -> dict[str, int]:
    """The `//Hardware Types` table of src/configuration_global.h, name -> ID."""
    ids = {}
    text = (repo / "src" / "configuration_global.h").read_text(errors="replace")
    in_table = False
    for line in text.splitlines():
        if line.strip() == "//Hardware Types":
            in_table = True
            continue
        if in_table:
            m = _DEFINE_INT.match(line)
            if m:
                ids[m.group(1)] = int(m.group(2))
            elif line.strip():
                break
    if not ids:
        raise SystemExit("no //Hardware Types table in src/configuration_global.h")
    return ids


def modul_hardware(cfg, env: str, repo: Path = REPO) -> str:
    """The MODUL_HARDWARE symbol of a variant, e.g. HELTEC_V3."""
    cfg_h = variant_header(cfg, env, repo)
    for line in cfg_h.read_text(errors="replace").splitlines():
        m = _MODUL_HARDWARE.match(line)
        if m:
            return m.group(1)
    raise SystemExit(f"{env}: no MODUL_HARDWARE in {cfg_h.relative_to(repo)}")


def reports_axp2101_id(cfg, env: str, repo: Path = REPO) -> bool:
    """True if this image reports TBEAM_AXP2101 once it finds an AXP2101.

    Mirrors src/esp32/esp32_pmu.cpp: the PMU code is compiled for variants
    that define XPOWERS_CHIP_AXP192/AXP2101, and it overwrites BOARD_HARDWARE
    with TBEAM_AXP2101 unless BOARD_TBEAM_V3 (the Supreme) is set. Every
    T-Beam image run on a v1.2 board therefore answers with that one ID.
    """
    cfg_h = variant_header(cfg, env, repo)
    has_pmu = any(_PMU_DEFINE.match(line) for line in
                  cfg_h.read_text(errors="replace").splitlines())
    flags = resolve(cfg, env, "build_flags") or ""
    return has_pmu and "BOARD_TBEAM_V3" not in flags


def same_board_groups(cfg, envs) -> list[list[str]]:
    """Envs that share a variant directory, i.e. images for one board.

    Detection cannot choose between them, so each member must carry a
    VARIANT_LABEL the user can match against the board.
    """
    by_dir: dict[str, list[str]] = {}
    for env in envs:
        by_dir.setdefault(variant_dir(cfg, env), []).append(env)
    groups = [g for g in by_dir.values() if len(g) > 1]
    for g in groups:
        missing = [env for env in g if env not in VARIANT_LABEL]
        if missing:
            raise SystemExit(
                f"{', '.join(g)} share variants/{variant_dir(cfg, g[0])} but "
                f"{', '.join(missing)} has no VARIANT_LABEL -- the page could not tell them apart"
            )
    return groups


def detect_table(repo: Path = REPO, envs=None) -> dict:
    """What the page needs to map a node's --info answer onto release boards.

    Hardware IDs are on-air identities and never change meaning, so one table
    from the current tree serves every release the page lists.
    """
    envs = envs or RELEASE_ENVS
    cfg = load_config(repo)
    ids = hardware_ids(repo)
    boards = {}
    axp = []
    for env in envs:
        family = chip_family(cfg, env, repo)
        sym = modul_hardware(cfg, env, repo)
        # a variant may write the bare ID (faketec_v4: 62) instead of the table symbol
        hwid = int(sym) if sym.isdigit() else ids.get(sym)
        if hwid is None or hwid not in ids.values():
            raise SystemExit(f"{env}: MODUL_HARDWARE {sym} is not in the Hardware Types table")
        boards[env] = {"hwid": hwid, "radio": radio_chip(cfg, env, family, repo),
                       "chipFamily": family}
        if env in VARIANT_LABEL:
            boards[env]["variant"] = VARIANT_LABEL[env]
        if family != "NRF52" and reports_axp2101_id(cfg, env, repo):
            axp.append(env)
    aliases = {}
    if axp:
        aliases[str(ids["TBEAM_AXP2101"])] = axp
    return {"boards": boards, "aliases": aliases, "sameBoard": same_board_groups(cfg, envs)}


def write_detect(pages_root: Path, repo: Path = REPO) -> None:
    (pages_root / "detect.json").write_text(json.dumps(detect_table(repo), indent=2) + "\n")


# --------------------------------------------------------------------------
# platformio.ini
# --------------------------------------------------------------------------


def load_config(repo: Path = REPO) -> configparser.RawConfigParser:
    """Read platformio.ini plus every variant file, the way PlatformIO does."""
    cfg = configparser.RawConfigParser(strict=False)
    files = [repo / "platformio.ini"] + sorted(
        Path(p) for p in glob.glob(str(repo / "variants" / "*" / "platformio.ini"))
    )
    for f in files:
        with open(f, encoding="utf-8") as fh:
            cfg.read_file(fh, source=str(f))
    return cfg


def resolve(cfg: configparser.RawConfigParser, env: str, key: str) -> str | None:
    """Value of `key` for `env:<env>`, following the `extends` chain."""
    section = f"env:{env}"
    seen: set[str] = set()
    while section and section not in seen:
        seen.add(section)
        if not cfg.has_section(section):
            return None
        if cfg.has_option(section, key):
            return cfg.get(section, key)
        parent = cfg.get(section, "extends", fallback=None)
        if not parent:
            return None
        section = parent.strip()
    return None


def board_json(board: str, repo: Path = REPO) -> dict:
    local = repo / "boards" / f"{board}.json"
    if local.is_file():
        return json.loads(local.read_text())
    home = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    for cand in sorted(home.glob(f"platforms/*/boards/{board}.json")):
        return json.loads(cand.read_text())
    raise SystemExit(f"board JSON not found for {board!r}")


def chip_family(cfg, env: str, repo: Path = REPO) -> str:
    board = resolve(cfg, env, "board")
    if not board:
        raise SystemExit(f"{env}: no board in platformio.ini")
    mcu = board_json(board.strip(), repo).get("build", {}).get("mcu", "")
    if mcu not in MCU_FAMILY:
        raise SystemExit(f"{env}: unknown mcu {mcu!r} (board {board})")
    return MCU_FAMILY[mcu]


# --------------------------------------------------------------------------
# flash layout
# --------------------------------------------------------------------------

_WRITE_FLASH = re.compile(r"write_flash\s+(.*)$")


def parse_upload_command(cmd: str) -> list[tuple[int, str]]:
    """The (offset, file token) pairs of an esptool `write_flash` invocation."""
    m = _WRITE_FLASH.search(cmd.replace("\n", " "))
    if not m:
        raise ValueError("no write_flash in upload_command")
    tokens = m.group(1).split()
    pairs = []
    i = 0
    while i + 1 < len(tokens):
        off, path = tokens[i], tokens[i + 1]
        if not off.lower().startswith("0x"):
            raise ValueError(f"expected an offset, got {off!r}")
        pairs.append((int(off, 16), path))
        i += 2
    if i != len(tokens):
        raise ValueError("odd number of write_flash arguments")
    return pairs


def resolve_token(token: str, env: str, repo: Path, build_dir: Path) -> Path:
    """Map an upload_command file token onto a file in the tree."""
    t = token.replace("${platformio.build_dir}", str(build_dir))
    t = t.replace("${this.__env__}", env)
    t = t.replace("$PROJECT_BUILD_DIR", str(build_dir))
    t = t.replace("$BUILD_DIR", str(build_dir / env))
    p = Path(t)
    return p if p.is_absolute() else repo / p


def _size(tok: str) -> int:
    tok = tok.strip().lower()
    mult = 1
    if tok.endswith("k"):
        mult, tok = 1024, tok[:-1]
    elif tok.endswith("m"):
        mult, tok = 1024 * 1024, tok[:-1]
    return int(tok, 0) * mult


def parse_partition_csv(text: str) -> list[dict]:
    """Rows of an ESP-IDF partition CSV: name, type, subtype, offset, size."""
    rows = []
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        f = [c.strip() for c in line.split(",")]
        if len(f) < 5 or not f[3]:
            raise ValueError(f"unusable partition row: {line!r}")
        rows.append(
            {
                "name": f[0],
                "type": f[1].lower(),
                "subtype": f[2].lower(),
                "offset": _size(f[3]),
                "size": _size(f[4]),
            }
        )
    return rows


def partition_table(cfg, env: str, repo: Path = REPO) -> tuple[str, list[dict]]:
    """(csv name, rows) the env builds with: board_build.partitions, else the
    board JSON default. Unknown file is an error, never a silent pass."""
    name = resolve(cfg, env, "board_build.partitions")
    if not name:
        board = resolve(cfg, env, "board")
        bj = board_json(board.strip(), repo) if board else {}
        b = bj.get("build", {})
        name = b.get("partitions") or b.get("arduino", {}).get("partitions")
    if not name:
        raise SystemExit(f"{env}: no partition table (board_build.partitions or board JSON)")
    name = name.split(";", 1)[0].strip()
    cands = [repo / name]
    home = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio"))
    cands += sorted(home.glob(f"packages/framework-arduinoespressif32*/tools/partitions/{name}"))
    for c in cands:
        if c.is_file():
            try:
                return name, parse_partition_csv(c.read_text())
            except ValueError as e:
                raise SystemExit(f"{env}: {c}: {e}") from None
    raise SystemExit(f"{env}: partition table {name!r} not found")


def check_partition_layout(cfg, env: str, parts, repo: Path = REPO) -> None:
    """Fail when the manifest writes an app image where the env's partition
    table has no matching app partition (Safeboot booting as app0, ...)."""
    name, rows = partition_table(cfg, env, repo)
    apps = {r["offset"]: r for r in rows if r["type"] == "app"}
    for offset, _src, out_name in parts:
        if out_name.startswith("safeboot"):
            want = "factory"
        elif out_name == "firmware.bin":
            want = "ota_0"
        else:
            continue
        row = apps.get(offset)
        if row is None or row["subtype"] != want:
            have = f"{row['name']}/{row['subtype']}" if row else "no app partition"
            raise SystemExit(
                f"{env}: manifest writes {out_name} at {offset:#x}, but {name} has "
                f"{have} there (needs an app/{want} partition) -- "
                f"fix board_build.partitions or the upload_command"
            )


# esptool image header, byte 3 high nibble: the flash size the second-stage
# bootloader hands to the app. The app aborts at boot when it is larger than the
# chip (IDF: "Detected size(4096k) smaller than the size in the binary image
# header(8192k). Probe failed."). The web flasher writes with flashSize "keep",
# so the header ships as built.
FLASH_SIZE_CODE = {"1MB": 0, "2MB": 1, "4MB": 2, "8MB": 3, "16MB": 4, "32MB": 5,
                   "64MB": 6, "128MB": 7}


def configured_flash_size(cfg, env: str, repo: Path = REPO) -> str:
    """board_upload.flash_size of the env, else upload.flash_size of the board JSON."""
    size = resolve(cfg, env, "board_upload.flash_size")
    if not size:
        board = resolve(cfg, env, "board")
        size = board_json(board.strip(), repo).get("upload", {}).get("flash_size") if board else None
    if not size:
        raise SystemExit(f"{env}: no flash size (board_upload.flash_size or board JSON)")
    size = size.split(";", 1)[0].strip().upper()
    if size not in FLASH_SIZE_CODE:
        raise SystemExit(f"{env}: unknown flash size {size!r}")
    return size


def check_bootloader_flash_size(cfg, env: str, path: Path, repo: Path = REPO) -> None:
    """Refuse a bootloader whose header flash size is not the board's.

    The shared upstream bootloader-s3.bin is built for the Heltec V3 (8 MB);
    written to the 4 MB T3-S3 it leaves the app in an abort/boot loop.
    """
    head = Path(path).read_bytes()[:4]
    if len(head) < 4 or head[0] != 0xE9:
        raise SystemExit(f"{env}: {path} is not an ESP32 image (byte 0 != 0xE9)")
    want = configured_flash_size(cfg, env, repo)
    code = head[3] >> 4
    have = next((k for k, v in FLASH_SIZE_CODE.items() if v == code), f"code {code}")
    if have != want:
        raise SystemExit(
            f"{env}: {path} header says {have} flash, the board has {want} -- "
            f"ship the env's own bootloader, never a shared one"
        )


def esp_parts(cfg, env: str, family: str, repo: Path, build_dir: Path):
    """Ordered (offset, source path, published name) for one ESP32 board."""
    cmd = resolve(cfg, env, "upload_command")
    if not cmd:
        # t_deck_pro keeps its upload_command commented out. Fall back to the
        # family default, which is what the commented line says anyway.
        boot = "0x0000" if family != "ESP32" else "0x1000"
        sb = "esp32-S3-safeboot/safeboot-s3.bin" if family != "ESP32" else "esp32-safeboot/safeboot.bin"
        cmd = (
            f"write_flash {boot} $BUILD_DIR/bootloader.bin 0xE000 otadata.bin "
            f"0x8000 $BUILD_DIR/partitions.bin 0x10000 $PROJECT_BUILD_DIR/{sb} "
            f"0xC0000 $BUILD_DIR/firmware.bin"
        )
    out = []
    for offset, token in parse_upload_command(cmd):
        src = resolve_token(token, env, repo, build_dir)
        out.append((offset, src, src.name))
    # esptool takes the pairs in any order; the manifest lists them the way the
    # image is laid out, so a reader can check it against the partition table.
    out.sort(key=lambda t: t[0])
    check_partition_layout(cfg, env, out, repo)
    return out


# --------------------------------------------------------------------------
# release assets (--from-release)
# --------------------------------------------------------------------------

# CI renames a few assets (.github/workflows/meshcom-ci.yml, "mv" step). Every
# other env ships as <env>.<ext>. Single source for the flasher.
RELEASE_ASSET_NAME = {
    "LilyGo_T-Beam-1W": "T-Beam-1W",
    "LilyGo_T3_S3_V1_3": "T3_S3_V13",
    "LilyGo_T_Connect_Pro": "t_connect_pro",
}


def release_asset(release_dir: Path, env: str, ext: str) -> Path:
    """The CI release asset of one board; refuses when it is missing."""
    p = release_dir / f"{RELEASE_ASSET_NAME.get(env, env)}.{ext}"
    if not p.is_file():
        raise SystemExit(f"{env}: release asset {p} missing -- never ship a partial board")
    return p


def release_app_image(release_dir: Path, env: str) -> Path:
    """The ESP32 app image of the release; must be an ESP image (magic 0xE9)."""
    return _esp_image(env, release_asset(release_dir, env, "bin"))


def release_safeboot(release_dir: Path, env: str, name: str) -> Path:
    """safeboot.bin or safeboot-s3.bin of the release; must be an ESP image."""
    p = release_dir / name
    if not p.is_file():
        raise SystemExit(f"{env}: release asset {p} missing -- never ship a partial board")
    return _esp_image(env, p)


def _esp_image(env: str, p: Path) -> Path:
    with p.open("rb") as f:
        first = f.read(1)
    if first != b"\xe9":
        raise SystemExit(f"{env}: release asset {p} is not an ESP32 app image (byte 0 != 0xE9)")
    return p


# --------------------------------------------------------------------------
# board marker (WF-05): mc_board_id_t at 0x120 of every ESP32 app image
# --------------------------------------------------------------------------

MARKER_OFFSET = 0x120
MARKER_SIZE = 128
MARKER_MAGIC = b"MCBOARD1"
MARKER_FORMAT = 1
APP_DESC_OFFSET = 0x20
APP_DESC_MAGIC = 0xABCD5432


def read_board_marker(path: Path) -> dict | None:
    """Parse the marker of an ESP32 app image.

    Returns None when the image carries no valid magic at the fixed offset.
    Raises SystemExit when the file is not an ESP32 app image at all.
    """
    data = Path(path).read_bytes()[: MARKER_OFFSET + MARKER_SIZE]
    if data[:1] != b"\xe9":
        raise SystemExit(f"{path}: not an ESP32 app image (byte 0 != 0xE9)")
    desc = data[APP_DESC_OFFSET : APP_DESC_OFFSET + 4]
    if int.from_bytes(desc, "little") != APP_DESC_MAGIC or len(desc) < 4:
        raise SystemExit(f"{path}: no esp_app_desc_t magic 0xABCD5432 at 0x20 (not an app image)")
    blob = data[MARKER_OFFSET : MARKER_OFFSET + MARKER_SIZE]
    if len(blob) < MARKER_SIZE or blob[:8] != MARKER_MAGIC:
        return None
    return {
        "format": int.from_bytes(blob[8:10], "little"),
        "hwid": int.from_bytes(blob[10:12], "little"),
        "env": blob[12:44].split(b"\0", 1)[0].decode("ascii", "replace"),
        "tag": blob[44:68].split(b"\0", 1)[0].decode("ascii", "replace"),
    }


def check_board_marker(env: str, fw_path: Path) -> dict:
    """Refuse an ESP32 app image whose marker is absent, foreign or for another env."""
    m = read_board_marker(fw_path)
    if m is None:
        raise SystemExit(
            f"{env}: {fw_path} carries no MCBOARD1 marker at 0x120 -- "
            f"rebuild with the board-id marker, never ship an unidentifiable image"
        )
    if m["format"] != MARKER_FORMAT:
        raise SystemExit(
            f"{env}: {fw_path} marker format {m['format']} unsupported (want {MARKER_FORMAT})"
        )
    if m["env"] != env:
        raise SystemExit(
            f"{env}: {fw_path} marker names env '{m['env']}', not '{env}' -- wrong image staged"
        )
    return m


# --------------------------------------------------------------------------
# staging
# --------------------------------------------------------------------------


def uf2_from_hex(hex_path: Path, out: Path) -> None:
    conv = (
        Path.home()
        / ".platformio/packages/framework-arduinoadafruitnrf52/tools/uf2conv/uf2conv.py"
    )
    if not conv.is_file():
        raise SystemExit(f"uf2conv.py missing: {conv}")
    subprocess.run(
        [sys.executable, str(conv), str(hex_path), "-c", "-f", UF2_FAMILY_ID, "-o", str(out)],
        check=True,
        capture_output=True,
    )


def stage_board(cfg, env: str, version: str, dest: Path, repo: Path, build_dir: Path,
                release_dir: Path | None = None) -> dict:
    """Write one board folder. Returns its releases.json entry.

    With release_dir the app image (ESP32 firmware.bin, nRF52 uf2 and zip) and
    Safeboot come from the CI release assets; everything else from the local build.
    """
    family = chip_family(cfg, env, repo)
    radio = CHIP_LABEL[radio_chip(cfg, env, family, repo)]
    group, name = DISPLAY[env]
    variant = VARIANT_LABEL.get(env)
    dest.mkdir(parents=True, exist_ok=True)

    if family == "NRF52" and release_dir is not None:
        uf2 = release_asset(release_dir, env, "uf2")
        pkg = release_asset(release_dir, env, "zip")
        shutil.copy2(uf2, dest / "firmware.uf2")
        shutil.copy2(pkg, dest / "firmware.zip")
        builds = [
            {
                "chipFamily": "NRF52",
                "parts": [{"path": "firmware.uf2"}, {"path": "firmware.zip"}],
            }
        ]
    elif family == "NRF52":
        hexf = build_dir / env / "firmware.hex"
        if not hexf.is_file():
            raise SystemExit(f"{env}: {hexf} missing -- build it, never ship a partial board")
        # The DFU package (adafruit-nrfutil zip) is PlatformIO's own output; it
        # ships byte-identical next to the UF2 for the serial-DFU path.
        pkg = build_dir / env / "firmware.zip"
        if not pkg.is_file():
            raise SystemExit(f"{env}: {pkg} missing -- build it, never ship a partial board")
        uf2_from_hex(hexf, dest / "firmware.uf2")
        shutil.copy2(pkg, dest / "firmware.zip")
        builds = [
            {
                "chipFamily": "NRF52",
                "parts": [{"path": "firmware.uf2"}, {"path": "firmware.zip"}],
            }
        ]
    else:
        parts = []
        for offset, src, name_out in esp_parts(cfg, env, family, repo, build_dir):
            if release_dir is not None and name_out == "firmware.bin":
                src = release_app_image(release_dir, env)
            elif release_dir is not None and name_out.startswith("safeboot"):
                src = release_safeboot(release_dir, env, name_out)
            if not src.is_file():
                raise SystemExit(f"{env}: {src} missing -- build it, never ship a partial board")
            if name_out == "firmware.bin":
                check_board_marker(env, src)
            elif name_out == "bootloader.bin":
                check_bootloader_flash_size(cfg, env, src, repo)
            shutil.copy2(src, dest / name_out)
            parts.append({"path": name_out, "offset": offset})
        builds = [{"chipFamily": family, "parts": parts}]

    title = f"{name}, {variant}" if variant else name
    manifest = {
        "name": f"MeshCom {group} {title} ({radio})",
        "version": version,
        "new_install_prompt_erase": True,
        "new_install_improv_wait_time": 0,
        "builds": builds,
    }
    (dest / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    entry = {
        "env": env,
        "group": group,
        "name": name,
        "radio": radio,
        "chipFamily": family,
    }
    if variant:
        entry["variant"] = variant
    return entry


def stage(version: str, out: Path, repo: Path = REPO, envs=None,
          release_dir: Path | None = None) -> list[dict]:
    build_dir = repo / ".pio" / "build"
    envs = envs or RELEASE_ENVS
    cfg = load_config(repo)
    boards = []
    for env in envs:
        boards.append(stage_board(cfg, env, version, out / version / env, repo, build_dir,
                                  release_dir))
    return boards


def update_releases(pages_root: Path, version: str, boards: list[dict], keep: int,
                    date: str | None = None) -> dict:
    rj = pages_root / "releases.json"
    data = json.loads(rj.read_text()) if rj.is_file() else {"releases": []}
    data["releases"] = [r for r in data["releases"] if r["version"] != version]
    data["releases"].insert(
        0,
        {
            "version": version,
            "date": date or _dt.date.today().isoformat(),
            "notes": f"https://github.com/DK5EN/MeshCom-Firmware/releases/tag/{version}",
            "boards": boards,
        },
    )
    pruned = [r["version"] for r in data["releases"][keep:]]
    data["releases"] = data["releases"][:keep]
    rj.write_text(json.dumps(data, indent=2) + "\n")
    return {"pruned": pruned, "kept": [r["version"] for r in data["releases"]]}


def copy_page(pages_root: Path, repo: Path = REPO) -> None:
    src = repo / "pages" / "flash"
    for item in ("index.html", "flasher.js", "detect.js", "identity.js", "romread.js",
                 "VERSION"):
        if (src / item).is_file():
            shutil.copy2(src / item, pages_root / item)
    ewt = pages_root / "esp-web-tools"
    if ewt.exists():
        shutil.rmtree(ewt)
    shutil.copytree(src / "esp-web-tools", ewt)


def du(path: Path) -> str:
    total = sum(f.stat().st_size for f in path.rglob("*") if f.is_file())
    return f"{total / 1e6:.1f} MB"


# --------------------------------------------------------------------------
# commands
# --------------------------------------------------------------------------


def _release_dir(args) -> Path | None:
    d = getattr(args, "from_release", None)
    if not d:
        return None
    p = Path(d).resolve()
    if not p.is_dir():
        raise SystemExit(f"--from-release {p} is not a directory")
    return p


def cmd_stage(args) -> int:
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    boards = stage(args.version, out, REPO, args.envs, _release_dir(args))
    copy_page(out)
    write_detect(out)
    info = update_releases(out, args.version, boards, args.keep, args.date)
    print(f"staged {len(boards)} boards into {out}/{args.version} ({du(out)})")
    print(f"releases kept: {', '.join(info['kept'])}")
    return 0


def cmd_publish(args) -> int:
    with tempfile.TemporaryDirectory() as tmp:
        wt = Path(tmp) / "gh-pages"
        subprocess.run(
            ["git", "worktree", "add", "--detach", str(wt), "origin/gh-pages"],
            cwd=REPO, check=True, capture_output=True,
        )
        try:
            subprocess.run(["git", "checkout", "-B", "gh-pages"], cwd=wt, check=True,
                           capture_output=True)
            root = wt / "flash"
            root.mkdir(exist_ok=True)
            target = root / args.version
            if target.exists():
                shutil.rmtree(target)
            boards = stage(args.version, root, REPO, args.envs, _release_dir(args))
            copy_page(root)
            write_detect(root)
            info = update_releases(root, args.version, boards, args.keep, args.date)
            for old in info["pruned"]:
                if (root / old).is_dir():
                    shutil.rmtree(root / old)
            subprocess.run(["git", "add", "--", "flash"], cwd=wt, check=True)
            msg = f"flash: web flasher {args.version} ({len(boards)} boards)"
            subprocess.run(["git", "commit", "-m", msg], cwd=wt, check=True)
            sha = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=wt,
                                 check=True, capture_output=True, text=True).stdout.strip()
            print(f"committed {sha} on gh-pages: {msg}")
            print(f"flash/ is {du(root)}, releases: {', '.join(info['kept'])}")
            if info["pruned"]:
                print(f"pruned: {', '.join(info['pruned'])}")
            if args.push:
                subprocess.run(["git", "push", "origin", "gh-pages"], cwd=wt, check=True)
                print("pushed")
            else:
                # `checkout -B gh-pages` above put the worktree ON the branch, so
                # the commit already moved it. Forcing it again from REPO would
                # fail: the branch is checked out in the worktree.
                print("not pushed (--push withheld); local gh-pages holds the commit")
            print("https://dk5en.github.io/MeshCom-Firmware/flash/")
        finally:
            subprocess.run(["git", "worktree", "remove", "--force", str(wt)],
                           cwd=REPO, capture_output=True)
    return 0


def _https_context() -> ssl.SSLContext:
    """A context with a usable CA store.

    PlatformIO's bundled interpreter is first on PATH in this checkout and
    ships no root certificates, so the plain default context fails every
    HTTPS fetch with CERTIFICATE_VERIFY_FAILED. certifi is the fallback.
    """
    ctx = ssl.create_default_context()
    if ctx.cert_store_stats()["x509_ca"]:
        return ctx
    try:
        import certifi
    except ImportError:
        raise SystemExit(
            "no CA certificates: run this with a different interpreter "
            "(/usr/bin/python3) or install certifi"
        ) from None
    return ssl.create_default_context(cafile=certifi.where())


def _get(url: str) -> bytes:
    with urllib.request.urlopen(url, context=_https_context()) as r:
        return r.read()


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def cmd_check(args) -> int:
    base = args.base_url.rstrip("/")
    build_dir = REPO / ".pio" / "build"
    cfg = load_config(REPO)
    release_dir = _release_dir(args)
    bad = 0
    releases = json.loads(_get(f"{base}/releases.json"))["releases"]
    rel = next((x for x in releases if x["version"] == args.version), None)
    if rel is None:
        print(f"FAIL releases.json has no {args.version}")
        return 1
    for b in rel["boards"]:
        env = b["env"]
        url = f"{base}/{args.version}/{env}"
        manifest = json.loads(_get(f"{url}/manifest.json"))
        for part in manifest["builds"][0]["parts"]:
            remote = _get(f"{url}/{part['path']}")
            if part["path"] == "firmware.uf2":
                with tempfile.TemporaryDirectory() as t:
                    local_p = Path(t) / "firmware.uf2"
                    if release_dir is not None:
                        local = release_asset(release_dir, env, "uf2").read_bytes()
                    else:
                        uf2_from_hex(build_dir / env / "firmware.hex", local_p)
                        local = local_p.read_bytes()
            elif part["path"] == "firmware.zip":
                if release_dir is not None:
                    local = release_asset(release_dir, env, "zip").read_bytes()
                else:
                    local = (build_dir / env / "firmware.zip").read_bytes()
            elif release_dir is not None and part["path"] == "firmware.bin":
                local = release_app_image(release_dir, env).read_bytes()
            elif release_dir is not None and part["path"].startswith("safeboot"):
                local = release_safeboot(release_dir, env, part["path"]).read_bytes()
            else:
                fam = manifest["builds"][0]["chipFamily"]
                srcs = {n: s for _, s, n in esp_parts(cfg, env, fam, REPO, build_dir)}
                local = srcs[part["path"]].read_bytes()
            if sha256(remote) != sha256(local):
                print(f"FAIL {env}/{part['path']} sha mismatch")
                bad += 1
    print(f"checked {len(rel['boards'])} boards, {bad} mismatches")
    return 1 if bad else 0


def main(argv=None) -> int:
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--version", required=True)
    common.add_argument("--keep", type=int, default=1,
                        help="release folders kept on gh-pages (default 1: only the newest)")
    common.add_argument("--envs", nargs="*", default=None)
    common.add_argument("--date", type=lambda v: _dt.date.fromisoformat(v).isoformat(),
                        default=None, help="release date shown in the flasher (YYYY-MM-DD, default today)")

    common.add_argument("--from-release", metavar="DIR", default=None,
                        help="directory of downloaded CI release assets; app images come "
                        "and Safeboot from there, bootloader/partitions/otadata from the local build")

    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("stage", parents=[common])
    s.add_argument("--out", required=True)
    s.set_defaults(fn=cmd_stage)
    p = sub.add_parser("publish", parents=[common])
    p.add_argument("--push", action="store_true")
    p.set_defaults(fn=cmd_publish)
    c = sub.add_parser("check", parents=[common])
    c.add_argument("--base-url", default="https://dk5en.github.io/MeshCom-Firmware/flash")
    c.set_defaults(fn=cmd_check)
    args = ap.parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    raise SystemExit(main())
