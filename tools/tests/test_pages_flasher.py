"""Tests for tools/pages_flasher.py.

Run: uv run --with pytest pytest tools/tests/test_pages_flasher.py
"""

import json
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import pages_flasher as pf  # noqa: E402

REPO = pf.REPO


@pytest.fixture(scope="module")
def cfg():
    return pf.load_config(REPO)


def marker_image(env: str, payload: bytes = b"", *, magic: bytes = b"MCBOARD1", fmt: int = 1,
                 first: int = 0xE9, desc: bool = True, marker: bool = True) -> bytes:
    """A synthetic ESP32 app image: 0xE9, esp_app_desc_t magic at 0x20, marker at 0x120."""
    img = bytearray(0x120 + 128)
    img[0] = first
    if desc:
        img[0x20:0x24] = (0xABCD5432).to_bytes(4, "little")
    if marker:
        blob = (magic + fmt.to_bytes(2, "little") + (7).to_bytes(2, "little")
                + env.encode().ljust(32, b"\0") + b"v4.40a.10.20".ljust(24, b"\0"))
        img[0x120:0x120 + len(blob)] = blob
    return bytes(img) + payload


def boot_image(env: str, size: str | None = None) -> bytes:
    """A synthetic bootloader: esptool header (DIO, flash size of the env) + identity."""
    size = size or pf.configured_flash_size(pf.load_config(REPO), env)
    head = bytes([0xE9, 0x03, 0x02, (pf.FLASH_SIZE_CODE[size] << 4) | 0x0F])
    return head + f"{env}/bootloader.bin".encode()


def fake_file(env: str, name: str) -> bytes:
    data = f"{env}/{name}".encode()
    if name == "firmware.bin":
        return marker_image(env, data)
    if name == "bootloader.bin" and pf.chip_family(pf.load_config(REPO), env) != "NRF52":
        return boot_image(env)
    return data


SAFEBOOT_DIRS = {"safeboot.bin": "esp32-safeboot", "safeboot-s3.bin": "esp32-S3-safeboot"}


def fake_build(tmp_path: Path, envs) -> Path:
    """A .pio/build stand-in whose every file carries its own identity."""
    build = tmp_path / "build"
    for env in envs:
        d = build / env
        d.mkdir(parents=True)
        for name in ("bootloader.bin", "partitions.bin", "firmware.bin"):
            (d / name).write_bytes(fake_file(env, name))
    for name, d in SAFEBOOT_DIRS.items():
        (build / d).mkdir(exist_ok=True)
        (build / d / name).write_bytes(b"\xe9local-" + name.encode())
    return build


# --------------------------------------------------------------------------
# upload_command parsing
# --------------------------------------------------------------------------


def test_parse_upload_command_pairs():
    cmd = (
        'esptool --port "$UPLOAD_PORT" -b 921600 write_flash '
        "0x0000 $BUILD_DIR/bootloader.bin 0xE000 otadata.bin "
        "0x8000 $BUILD_DIR/partitions.bin 0x10000 safeboot-s3.bin "
        "0xC0000 $BUILD_DIR/firmware.bin"
    )
    assert pf.parse_upload_command(cmd) == [
        (0x0, "$BUILD_DIR/bootloader.bin"),
        (0xE000, "otadata.bin"),
        (0x8000, "$BUILD_DIR/partitions.bin"),
        (0x10000, "safeboot-s3.bin"),
        (0xC0000, "$BUILD_DIR/firmware.bin"),
    ]


def test_parse_upload_command_rejects_odd_arguments():
    with pytest.raises(ValueError):
        pf.parse_upload_command("write_flash 0x0 a.bin 0x1000")


def test_parse_upload_command_rejects_missing_write_flash():
    with pytest.raises(ValueError):
        pf.parse_upload_command("esptool erase_flash")


def test_resolve_token_forms(tmp_path):
    build = tmp_path / "build"
    for token in ("$BUILD_DIR/firmware.bin",
                  "${platformio.build_dir}/${this.__env__}/firmware.bin"):
        got = pf.resolve_token(token, "t_deck", REPO, build)
        assert got == build / "t_deck" / "firmware.bin"
    assert pf.resolve_token("otadata.bin", "t_deck", REPO, build) == REPO / "otadata.bin"
    assert (pf.resolve_token("$PROJECT_BUILD_DIR/esp32-safeboot/safeboot.bin", "t_deck", REPO, build)
            == build / "esp32-safeboot" / "safeboot.bin")


def test_every_board_takes_safeboot_from_the_build_folder(cfg, tmp_path):
    """The images are not in git: a path into the repository would ship a stale leftover or nothing."""
    for env in pf.RELEASE_ENVS:
        family = pf.chip_family(cfg, env, REPO)
        if family == "NRF52":
            continue
        name = "safeboot.bin" if family == "ESP32" else "safeboot-s3.bin"
        got = [src for _, src, n in pf.esp_parts(cfg, env, family, REPO, tmp_path) if n.startswith("safeboot")]
        assert got == [tmp_path / SAFEBOOT_DIRS[name] / name], env


# --------------------------------------------------------------------------
# chip family and layout, derived from the real tree
# --------------------------------------------------------------------------


@pytest.mark.parametrize(
    "env,family",
    [
        ("heltec_wifi_lora_32_V3", "ESP32-S3"),
        ("ttgo_tbeam_SX1262", "ESP32"),
        ("wiscore_rak4631", "NRF52"),
    ],
)
def test_chip_family_from_board_json(cfg, env, family):
    assert pf.chip_family(cfg, env, REPO) == family


def test_every_release_env_resolves(cfg):
    for env in pf.RELEASE_ENVS:
        assert pf.chip_family(cfg, env, REPO) in pf.MCU_FAMILY.values()
        assert env in pf.DISPLAY, f"{env} has no display name"


def test_bootloader_offset_differs_by_family(cfg, tmp_path):
    build = tmp_path / "build"
    s3 = pf.esp_parts(cfg, "heltec_wifi_lora_32_V3", "ESP32-S3", REPO, build)
    classic = pf.esp_parts(cfg, "ttgo_tbeam_SX1262", "ESP32", REPO, build)
    assert [o for o, _, _ in s3] == [0x0, 0x8000, 0xE000, 0x10000, 0xC0000]
    assert [o for o, _, _ in classic] == [0x1000, 0x8000, 0xE000, 0x10000, 0xC0000]
    assert [n for _, _, n in s3][3] == "safeboot-s3.bin"
    assert [n for _, _, n in classic][3] == "safeboot.bin"


def test_t_deck_pro_falls_back_to_family_default(cfg, tmp_path):
    # Its upload_command is commented out in the variant file.
    assert pf.resolve(cfg, "t_deck_pro", "upload_command") is None
    parts = pf.esp_parts(cfg, "t_deck_pro", "ESP32-S3", REPO, tmp_path)
    assert [o for o, _, _ in parts] == [0x0, 0x8000, 0xE000, 0x10000, 0xC0000]


# --------------------------------------------------------------------------
# radio chip, derived from the variant header
# --------------------------------------------------------------------------


@pytest.mark.parametrize(
    "env,chip",
    [
        ("ttgo_tbeam", "SX1278"),            # SX127X
        ("ttgo_tbeam_SX1262", "SX1262"),     # SX1262X
        ("ttgo_tbeam_SX1268", "SX1268"),     # SX126X -> declares an SX1268
        ("E22-DevKitC", "SX1268"),           # SX126X, NOT an SX1262
        ("E22_1262_S3-DevKitC-1-N16R8", "SX1262"),  # SX126x_V3 + SX1262_E22
        ("E22_1268_S3-DevKitC-1-N16R8", "SX1268"),  # SX126x_V3 + SX1268_E22
        ("heltec_wifi_lora_32_V3", "SX1262"),  # SX1262_V3
        ("wireless-paper", "SX1262"),          # two defines, one chip
        ("wiscore_rak4631", "SX1262"),         # nRF52, no variant define
        ("vision-master-e290-otp", "SX1262"),  # shares variants/vision-master-e290
    ],
)
def test_radio_chip_from_variant_header(env, chip, cfg):
    assert pf.radio_chip(cfg, env, pf.chip_family(cfg, env, REPO), REPO) == chip


def test_every_release_env_yields_exactly_one_radio(cfg):
    for env in pf.RELEASE_ENVS:
        chip = pf.radio_chip(cfg, env, pf.chip_family(cfg, env, REPO), REPO)
        assert chip in pf.CHIP_LABEL


def test_sx127x_family_is_labelled_as_one_part():
    """SX1276/77/78/79 are one piece of silicon; one image covers all four."""
    assert pf.CHIP_LABEL["SX1278"] == "SX1276/77/78/79"
    assert pf.CHIP_LABEL["SX1262"] == "SX1262"
    assert pf.CHIP_LABEL["SX1268"] == "SX1268"


def test_display_names_carry_no_chip_text():
    """The chip belongs to radio_chip(), not to the hand-maintained table."""
    for env, (_group, name) in pf.DISPLAY.items():
        assert "SX12" not in name.upper(), f"{env}: chip text in the display name"


def test_boards_sharing_a_name_are_told_apart_by_radio_or_variant(cfg):
    labels = {}
    for env in pf.RELEASE_ENVS:
        group, name = pf.DISPLAY[env]
        radio = pf.CHIP_LABEL[pf.radio_chip(cfg, env, pf.chip_family(cfg, env, REPO), REPO)]
        key = (group, name, radio, pf.VARIANT_LABEL.get(env))
        assert key not in labels, f"{env} and {labels.get(key)} render identically"
        labels[key] = env


# --------------------------------------------------------------------------
# variant directory (PF-01: an env may build from another env's variant)
# --------------------------------------------------------------------------


@pytest.mark.parametrize(
    "env,vdir",
    [
        ("heltec_wifi_lora_32_V3", "heltec_wifi_lora_32_V3"),  # ${this.__env__}
        ("vision-master-e213", "vision-master-e213"),          # named outright
        ("vision-master-e290-otp", "vision-master-e290"),      # extends, shares the variant
    ],
)
def test_variant_dir_from_the_include_flag(cfg, env, vdir):
    assert pf.variant_dir(cfg, env) == vdir


def test_every_release_env_has_a_variant_header(cfg):
    for env in pf.RELEASE_ENVS:
        assert pf.variant_header(cfg, env, REPO).is_file(), env


def test_otp_image_is_a_release_board():
    """PF-01: CI releases vision-master-e290-otp.bin; the flasher must offer it."""
    assert "vision-master-e290-otp" in pf.RELEASE_ENVS
    ci = (REPO / ".github" / "workflows" / "meshcom-ci.yml").read_text()
    assert "vision-master-e290-otp/vision-master-e290-otp.bin" in ci


def test_same_board_groups_are_the_e290_images(cfg):
    assert pf.same_board_groups(cfg, pf.RELEASE_ENVS) == [
        ["vision-master-e290", "vision-master-e290-otp"]
    ]


def test_same_board_group_without_a_label_is_refused(cfg, monkeypatch):
    monkeypatch.setattr(pf, "VARIANT_LABEL", {"vision-master-e290": "Displaykabel 15-22243"})
    with pytest.raises(SystemExit, match="vision-master-e290-otp has no VARIANT_LABEL"):
        pf.same_board_groups(cfg, pf.RELEASE_ENVS)


def test_variant_labels_only_for_release_envs():
    assert set(pf.VARIANT_LABEL) <= set(pf.RELEASE_ENVS)


# --------------------------------------------------------------------------
# detect.json: hardware IDs for the "Board erkennen" button
# --------------------------------------------------------------------------


def test_hardware_ids_from_the_global_table():
    ids = pf.hardware_ids(REPO)
    assert ids["TBEAM"] == 4
    assert ids["RAK4631"] == 9
    assert ids["TBEAM_AXP2101"] == 12
    assert ids["HELTEC_V3"] == 43


def test_every_release_env_has_a_hardware_id():
    table = pf.detect_table(REPO)
    assert sorted(table["boards"]) == sorted(pf.RELEASE_ENVS)
    for env, b in table["boards"].items():
        assert isinstance(b["hwid"], int), env
        assert b["radio"] in pf.CHIP_LABEL, env
        assert b["chipFamily"] in pf.MCU_FAMILY.values(), env


@pytest.mark.parametrize(
    "env,hwid",
    [
        ("heltec_wifi_lora_32_V3", 43),
        ("wiscore_rak4631", 9),
        ("ttgo_tbeam", 4),
        ("ttgo_tbeam_SX1262", 45),
        ("ttgo_tbeam_SX1268", 5),
        ("ttgo_tbeam_supreme", 47),
        ("t_deck_plus", 46),
        ("faketec_v4", 62),   # MODUL_HARDWARE is the bare number, not a table symbol
    ],
)
def test_hardware_id_per_env(env, hwid):
    assert pf.detect_table(REPO)["boards"][env]["hwid"] == hwid


def test_both_e290_images_share_one_hardware_id_and_carry_their_panel():
    table = pf.detect_table(REPO)
    stock = table["boards"]["vision-master-e290"]
    otp = table["boards"]["vision-master-e290-otp"]
    assert stock["hwid"] == otp["hwid"]
    assert stock["variant"] == "Displaykabel 15-22243"
    assert otp["variant"] == "Displaykabel FPC-7519revb"
    assert "variant" not in table["boards"]["heltec_wifi_lora_32_V3"]
    assert table["sameBoard"] == [["vision-master-e290", "vision-master-e290-otp"]]


def test_axp2101_id_covers_the_tbeam_images_but_not_the_supreme():
    """A T-Beam image on a v1.2 board answers 12 whatever its radio.

    The Supreme has an AXP2101 too, but BOARD_TBEAM_V3 keeps its own ID.
    """
    aliases = pf.detect_table(REPO)["aliases"]
    assert sorted(aliases["12"]) == ["ttgo_tbeam", "ttgo_tbeam_SX1262", "ttgo_tbeam_SX1268"]


def test_axp2101_override_still_in_the_firmware():
    """reports_axp2101_id() mirrors this block; if it moves, the alias is stale."""
    src = (REPO / "src" / "esp32" / "esp32_pmu.cpp").read_text()
    assert "#ifndef BOARD_TBEAM_V3\n            BOARD_HARDWARE = TBEAM_AXP2101;" in src


def test_write_detect_lands_next_to_releases_json(tmp_path):
    pf.write_detect(tmp_path, REPO)
    data = json.loads((tmp_path / "detect.json").read_text())
    assert data["boards"]["wiscore_rak4631"]["chipFamily"] == "NRF52"


# --------------------------------------------------------------------------
# staging
# --------------------------------------------------------------------------


def test_manifest_for_s3_classic_and_nrf52(cfg, tmp_path, monkeypatch):
    envs = ["heltec_wifi_lora_32_V3", "ttgo_tbeam_SX1262", "wiscore_rak4631"]
    build = fake_build(tmp_path, envs)
    (build / "wiscore_rak4631" / "firmware.hex").write_bytes(b":00000001FF\n")
    (build / "wiscore_rak4631" / "firmware.zip").write_bytes(b"PK-dfu-package")
    monkeypatch.setattr(
        pf, "uf2_from_hex", lambda h, o: Path(o).write_bytes(b"UF2\n")
    )
    out = tmp_path / "flash"
    for env in envs:
        pf.stage_board(cfg, env, "v1", out / "v1" / env, REPO, build)

    s3 = json.loads((out / "v1" / "heltec_wifi_lora_32_V3" / "manifest.json").read_text())
    assert s3["builds"][0]["chipFamily"] == "ESP32-S3"
    assert s3["builds"][0]["parts"][0] == {"path": "bootloader.bin", "offset": 0}
    assert s3["new_install_prompt_erase"] is True
    assert s3["version"] == "v1"

    classic = json.loads((out / "v1" / "ttgo_tbeam_SX1262" / "manifest.json").read_text())
    assert classic["builds"][0]["chipFamily"] == "ESP32"
    assert classic["builds"][0]["parts"][0] == {"path": "bootloader.bin", "offset": 4096}

    nrf = json.loads((out / "v1" / "wiscore_rak4631" / "manifest.json").read_text())
    assert nrf["builds"][0] == {
        "chipFamily": "NRF52",
        "parts": [{"path": "firmware.uf2"}, {"path": "firmware.zip"}],
    }
    assert (out / "v1" / "wiscore_rak4631" / "firmware.uf2").exists()
    assert (out / "v1" / "wiscore_rak4631" / "firmware.zip").read_bytes() == b"PK-dfu-package"


def test_board_folder_is_self_contained_per_env(cfg, tmp_path):
    """Each board gets ITS OWN bootloader and partition table, never a shared one.

    This is what keeps the 16 MB T-Deck table out of the 4 MB Heltec folder.
    """
    envs = ["t_deck", "heltec_wifi_lora_32_V3"]
    build = fake_build(tmp_path, envs)
    out = tmp_path / "flash"
    for env in envs:
        pf.stage_board(cfg, env, "v1", out / "v1" / env, REPO, build)
    for env in envs:
        for name in ("bootloader.bin", "partitions.bin", "firmware.bin"):
            assert (out / "v1" / env / name).read_bytes() == fake_file(env, name)


@pytest.mark.parametrize("env,size", [("LilyGo_T3_S3_V1_3", "4MB"),
                                      ("heltec_wifi_lora_32_V3", "8MB"),
                                      ("LilyGo_T_Connect_Pro", "16MB"),
                                      ("ttgo_tbeam", "4MB")])
def test_configured_flash_size(cfg, env, size):
    assert pf.configured_flash_size(cfg, env) == size


def test_every_esp_release_env_has_a_flash_size(cfg):
    for env in pf.RELEASE_ENVS:
        if pf.chip_family(cfg, env) != "NRF52":
            assert pf.configured_flash_size(cfg, env) in pf.FLASH_SIZE_CODE


def test_shared_8mb_bootloader_is_refused_for_the_4mb_t3_s3(cfg, tmp_path):
    """Field bug 2026-11-07: the upstream flasher wrote bootloader-s3.bin (built
    for the Heltec V3, 8 MB header) to a 4 MB T3-S3; the app abort-looped."""
    env = "LilyGo_T3_S3_V1_3"
    build = fake_build(tmp_path, [env])
    (build / env / "bootloader.bin").write_bytes(boot_image(env, "8MB"))
    with pytest.raises(SystemExit, match="header says 8MB flash, the board has 4MB"):
        pf.stage_board(cfg, env, "v1", tmp_path / "out", REPO, build)


def test_bootloader_that_is_no_esp_image_is_refused(cfg, tmp_path):
    env = "heltec_wifi_lora_32_V3"
    build = fake_build(tmp_path, [env])
    (build / env / "bootloader.bin").write_bytes(b"not an image")
    with pytest.raises(SystemExit, match="not an ESP32 image"):
        pf.stage_board(cfg, env, "v1", tmp_path / "out", REPO, build)


def test_missing_artifact_refuses_to_ship_a_partial_board(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    (build / "t_deck" / "partitions.bin").unlink()
    with pytest.raises(SystemExit):
        pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out", REPO, build)


def test_nrf52_without_dfu_package_refuses_to_ship_a_partial_board(cfg, tmp_path, monkeypatch):
    build = fake_build(tmp_path, ["wiscore_rak4631"])
    (build / "wiscore_rak4631" / "firmware.hex").write_bytes(b":00000001FF\n")
    monkeypatch.setattr(
        pf, "uf2_from_hex", lambda h, o: Path(o).write_bytes(b"UF2\n")
    )
    with pytest.raises(SystemExit, match="firmware.zip missing"):
        pf.stage_board(cfg, "wiscore_rak4631", "v1", tmp_path / "out", REPO, build)


def test_check_compares_the_dfu_package_by_sha(tmp_path, monkeypatch, capsys):
    env = "wiscore_rak4631"
    build = fake_build(tmp_path, [env])
    (build / env / "firmware.zip").write_bytes(b"PK-local")
    served = {
        "releases.json": json.dumps({"releases": [{"version": "v1", "boards": [{"env": env}]}]}),
        f"v1/{env}/manifest.json": json.dumps(
            {"builds": [{"chipFamily": "NRF52",
                         "parts": [{"path": "firmware.uf2"}, {"path": "firmware.zip"}]}]}
        ),
        f"v1/{env}/firmware.uf2": b"UF2\n",
        f"v1/{env}/firmware.zip": b"PK-local",
    }

    def get(url):
        data = served[url.removeprefix("http://x/")]
        return data.encode() if isinstance(data, str) else data

    monkeypatch.setattr(pf, "REPO", tmp_path)
    (tmp_path / ".pio").mkdir()
    build.rename(tmp_path / ".pio" / "build")
    monkeypatch.setattr(pf, "load_config", lambda repo: None)
    monkeypatch.setattr(pf, "_get", get)
    monkeypatch.setattr(pf, "uf2_from_hex", lambda h, o: Path(o).write_bytes(b"UF2\n"))
    args = pf.argparse.Namespace(base_url="http://x", version="v1")
    assert pf.cmd_check(args) == 0

    served[f"v1/{env}/firmware.zip"] = b"PK-stale"
    assert pf.cmd_check(args) == 1
    assert f"FAIL {env}/firmware.zip sha mismatch" in capsys.readouterr().out


# --------------------------------------------------------------------------
# --from-release
# --------------------------------------------------------------------------


def fake_release(tmp_path: Path, assets: dict) -> Path:
    d = tmp_path / "release"
    d.mkdir()
    for name in SAFEBOOT_DIRS:
        (d / name).write_bytes(b"\xe9CI-" + name.encode())
    for name, data in assets.items():
        (d / name).write_bytes(data)
    return d


def test_release_app_comes_from_release_support_from_build(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    rel = fake_release(tmp_path, {"t_deck.bin": marker_image("t_deck", b"CI-app")})
    out = tmp_path / "out"
    pf.stage_board(cfg, "t_deck", "v1", out, REPO, build, rel)
    assert (out / "firmware.bin").read_bytes() == marker_image("t_deck", b"CI-app")
    assert (out / "safeboot-s3.bin").read_bytes() == b"\xe9CI-safeboot-s3.bin"
    assert (out / "bootloader.bin").read_bytes() == boot_image("t_deck")
    assert (out / "partitions.bin").read_bytes() == b"t_deck/partitions.bin"
    (rel / "safeboot-s3.bin").unlink()
    with pytest.raises(SystemExit, match="safeboot-s3.bin missing"):
        pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out2", REPO, build, rel)


@pytest.mark.parametrize(
    "env,asset",
    [("LilyGo_T-Beam-1W", "T-Beam-1W.bin"), ("LilyGo_T3_S3_V1_3", "T3_S3_V13.bin"),
     ("LilyGo_T_Connect_Pro", "t_connect_pro.bin")],
)
def test_release_rename_map(cfg, tmp_path, env, asset):
    build = fake_build(tmp_path, [env])
    rel = fake_release(tmp_path, {asset: marker_image(env, asset.encode())})
    out = tmp_path / "out"
    pf.stage_board(cfg, env, "v1", out, REPO, build, rel)
    assert (out / "firmware.bin").read_bytes() == marker_image(env, asset.encode())


def test_otp_image_stages_with_its_panel_label(cfg, tmp_path):
    env = "vision-master-e290-otp"
    build = fake_build(tmp_path, [env])
    rel = fake_release(tmp_path, {f"{env}.bin": marker_image(env, b"CI-otp")})
    out = tmp_path / "out"
    entry = pf.stage_board(cfg, env, "v1", out, REPO, build, rel)
    assert entry["variant"] == "Displaykabel FPC-7519revb"
    assert entry["name"] == "Vision Master E290"
    manifest = json.loads((out / "manifest.json").read_text())
    assert manifest["name"] == "MeshCom Heltec Vision Master E290, Displaykabel FPC-7519revb (SX1262)"
    assert (out / "firmware.bin").read_bytes() == marker_image(env, b"CI-otp")
    assert [p["offset"] for p in manifest["builds"][0]["parts"]] == [0x0, 0x8000, 0xE000, 0x10000, 0xC0000]


def test_board_without_variant_has_no_variant_key(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    entry = pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out", REPO, build)
    assert "variant" not in entry


def test_release_missing_asset_refused(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    rel = fake_release(tmp_path, {"other.bin": b"\xe9"})
    with pytest.raises(SystemExit, match="release asset .* missing"):
        pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out", REPO, build, rel)


def test_release_non_esp_image_refused(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    rel = fake_release(tmp_path, {"t_deck.bin": b"\x00not-esp"})
    with pytest.raises(SystemExit, match="0xE9"):
        pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out", REPO, build, rel)


def test_release_nrf52_takes_uf2_and_zip_from_release(cfg, tmp_path):
    env = "wiscore_rak4631"
    build = fake_build(tmp_path, [env])  # no hex/zip locally
    rel = fake_release(tmp_path, {f"{env}.uf2": b"UF2-ci", f"{env}.zip": b"PK-ci"})
    out = tmp_path / "out"
    pf.stage_board(cfg, env, "v1", out, REPO, build, rel)
    assert (out / "firmware.uf2").read_bytes() == b"UF2-ci"
    assert (out / "firmware.zip").read_bytes() == b"PK-ci"
    (rel / f"{env}.zip").unlink()
    with pytest.raises(SystemExit, match="missing"):
        pf.stage_board(cfg, env, "v1", tmp_path / "out2", REPO, build, rel)


def test_check_from_release_compares_against_release_bytes(tmp_path, monkeypatch, capsys):
    env = "t_deck"
    build = fake_build(tmp_path, [env])  # local firmware.bin differs on purpose
    rel = fake_release(tmp_path, {f"{env}.bin": b"\xe9CI-app"})
    served = {
        "releases.json": json.dumps({"releases": [{"version": "v1", "boards": [{"env": env}]}]}),
        f"v1/{env}/manifest.json": json.dumps(
            {"builds": [{"chipFamily": "ESP32-S3",
                         "parts": [{"path": "bootloader.bin"}, {"path": "firmware.bin"},
                                   {"path": "safeboot-s3.bin"}]}]}
        ),
        f"v1/{env}/bootloader.bin": fake_file(env, "bootloader.bin"),
        f"v1/{env}/firmware.bin": b"\xe9CI-app",
        f"v1/{env}/safeboot-s3.bin": b"\xe9CI-safeboot-s3.bin",
    }
    monkeypatch.setattr(pf, "REPO", tmp_path)
    (tmp_path / ".pio").mkdir()
    build.rename(tmp_path / ".pio" / "build")
    monkeypatch.setattr(pf, "load_config", lambda repo: None)
    monkeypatch.setattr(pf, "_get", lambda url: served[url.removeprefix("http://x/")])
    monkeypatch.setattr(pf, "esp_parts", lambda cfg, e, f, r, b: [
        (0, b / e / "bootloader.bin", "bootloader.bin"),
        (0xC0000, b / e / "firmware.bin", "firmware.bin")])
    args = pf.argparse.Namespace(base_url="http://x", version="v1", from_release=str(rel))
    assert pf.cmd_check(args) == 0

    served[f"v1/{env}/firmware.bin"] = f"{env}/firmware.bin".encode()  # local-build bytes
    assert pf.cmd_check(args) == 1
    assert f"FAIL {env}/firmware.bin sha mismatch" in capsys.readouterr().out


# --------------------------------------------------------------------------
# releases.json and pruning
# --------------------------------------------------------------------------


def test_prune_keeps_newest_n(tmp_path):
    root = tmp_path
    for v in ("v3", "v2", "v1"):
        info = pf.update_releases(root, v, [{"env": "x", "group": "g", "name": "n",
                                             "chipFamily": "ESP32"}], keep=3)
    assert info["kept"] == ["v1", "v2", "v3"]
    assert info["pruned"] == []

    info = pf.update_releases(root, "v4", [], keep=3)
    assert info["kept"] == ["v4", "v1", "v2"]
    assert info["pruned"] == ["v3"]
    assert [r["version"] for r in json.loads((root / "releases.json").read_text())["releases"]] \
        == ["v4", "v1", "v2"]


def test_release_date_can_be_set(tmp_path):
    pf.update_releases(tmp_path, "v1", [], keep=3, date="2026-09-27")
    pf.update_releases(tmp_path, "v2", [], keep=3)
    rel = {r["version"]: r["date"] for r in
           json.loads((tmp_path / "releases.json").read_text())["releases"]}
    assert rel["v1"] == "2026-09-27"
    assert rel["v2"] == pf._dt.date.today().isoformat()


def test_date_flag_rejects_a_malformed_date():
    with pytest.raises(SystemExit):
        pf.main(["stage", "--version", "v1", "--out", "x", "--date", "27.09.2026"])


def test_republishing_a_version_does_not_duplicate_it(tmp_path):
    pf.update_releases(tmp_path, "v1", [], keep=3)
    info = pf.update_releases(tmp_path, "v1", [], keep=3)
    assert info["kept"] == ["v1"]


# --------------------------------------------------------------------------
# partition table cross-check
# --------------------------------------------------------------------------

SAFEBOOT_CSV = """\
# Name, Type, SubType, Offset, Size
nvs      ,data ,nvs      ,36K     ,20K    ,
otadata  ,data ,ota      ,56K     ,8K     ,
safeboot ,app  ,factory  ,64K     ,704K   ,
app      ,app  ,ota_0    ,768K    ,12288K ,
"""
DEFAULT16_CSV = """\
nvs,data,nvs,0x9000,0x5000,
otadata,data,ota,0xe000,0x2000,
app0,app,ota_0,0x10000,0x640000,
app1,app,ota_1,0x650000,0x640000,
"""
PARTS = [
    (0x10000, Path("safeboot-s3.bin"), "safeboot-s3.bin"),
    (0xC0000, Path("firmware.bin"), "firmware.bin"),
]


def test_parse_partition_csv_suffixes_and_hex():
    rows = pf.parse_partition_csv(DEFAULT16_CSV + SAFEBOOT_CSV)
    assert rows[0]["offset"] == 0x9000 and rows[2]["size"] == 0x640000
    assert [r["offset"] for r in rows[-2:]] == [0x10000, 0xC0000]
    assert rows[-1]["size"] == 12288 * 1024


def _cfg_with(tmp_path, csv_text):
    (tmp_path / "t.csv").write_text(csv_text)
    c = pf.load_config(REPO)
    c.add_section("env:fake")
    c.set("env:fake", "board_build.partitions", "t.csv")
    return c


def test_layout_check_passes_for_safeboot_table(tmp_path):
    pf.check_partition_layout(_cfg_with(tmp_path, SAFEBOOT_CSV), "fake", PARTS, tmp_path)


def test_layout_check_refuses_default_table(tmp_path):
    with pytest.raises(SystemExit, match="safeboot-s3.bin at 0x10000"):
        pf.check_partition_layout(_cfg_with(tmp_path, DEFAULT16_CSV), "fake", PARTS, tmp_path)


def test_layout_check_refuses_missing_table(tmp_path):
    c = _cfg_with(tmp_path, SAFEBOOT_CSV)
    c.set("env:fake", "board_build.partitions", "nope.csv")
    with pytest.raises(SystemExit, match="not found"):
        pf.check_partition_layout(c, "fake", PARTS, tmp_path)


def test_t_deck_pro_partition_table_matches_manifest(cfg, tmp_path):
    # Regression: default_16MB.csv put app0 at 0x10000 where the manifest
    # writes Safeboot, so the published image never booted MeshCom.
    parts = pf.esp_parts(cfg, "t_deck_pro", "ESP32-S3", REPO, tmp_path)
    pf.check_partition_layout(cfg, "t_deck_pro", parts, REPO)
    name, _ = pf.partition_table(cfg, "t_deck_pro", REPO)
    assert name == "partitions-16MB-safeboot.csv"


def test_every_release_env_layout_matches_manifest(cfg, tmp_path):
    for env in pf.RELEASE_ENVS:
        fam = pf.chip_family(cfg, env, REPO)
        if fam != "NRF52":
            pf.esp_parts(cfg, env, fam, REPO, tmp_path)


# --------------------------------------------------------------------------
# board marker (WF-05): every ESP32 firmware.bin names the env it is staged for
# --------------------------------------------------------------------------


def _stage_with_app(cfg, tmp_path, env, image):
    build = fake_build(tmp_path, [env])
    (build / env / "firmware.bin").write_bytes(image)
    pf.stage_board(cfg, env, "v1", tmp_path / "out", REPO, build)


def test_marker_correct_passes(cfg, tmp_path):
    _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck"))
    p = tmp_path / "ok.bin"
    p.write_bytes(marker_image("t_deck"))
    m = pf.read_board_marker(p)
    assert m["env"] == "t_deck" and m["format"] == 1 and m["hwid"] == 7
    assert m["tag"] == "v4.40a.10.20"


def test_marker_missing_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="MCBOARD1"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck", marker=False))


def test_marker_wrong_magic_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="MCBOARD1"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck", magic=b"MCBOARD2"))


def test_marker_env_mismatch_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="heltec_wifi_lora_32_V3"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("heltec_wifi_lora_32_V3"))


def test_marker_wrong_format_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="format"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck", fmt=2))


def test_marker_non_image_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="0xE9"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck", first=0x00))


def test_marker_truncated_image_fails(cfg, tmp_path):
    with pytest.raises(SystemExit, match="MCBOARD1"):
        _stage_with_app(cfg, tmp_path, "t_deck", marker_image("t_deck")[:0x80])


def test_marker_checked_on_release_image_too(cfg, tmp_path):
    build = fake_build(tmp_path, ["t_deck"])
    rel = fake_release(tmp_path, {"t_deck.bin": marker_image("other_env")})
    with pytest.raises(SystemExit, match="other_env"):
        pf.stage_board(cfg, "t_deck", "v1", tmp_path / "out", REPO, build, rel)


def test_copy_page_publishes_identity_and_romread(tmp_path):
    repo = tmp_path / "repo"
    src = repo / "pages" / "flash"
    (src / "esp-web-tools").mkdir(parents=True)
    for n in ("index.html", "flasher.js", "detect.js", "identity.js", "romread.js", "VERSION"):
        (src / n).write_text(n)
    root = tmp_path / "root"
    root.mkdir()
    pf.copy_page(root, repo)
    assert (root / "identity.js").read_text() == "identity.js"
    assert (root / "romread.js").read_text() == "romread.js"
    (src / "romread.js").unlink()
    root2 = tmp_path / "root2"
    root2.mkdir()
    pf.copy_page(root2, repo)
    assert not (root2 / "romread.js").exists()
