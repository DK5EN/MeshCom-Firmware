# 01 — System overview

How the firmware is put together, how the board variants are built, and what it depends on. Values as of 2026-12-25,
read from the source and `platformio.ini`.

## 1. Shape of the code

Procedural firmware with one clear packet pipeline and no enforced module boundaries. Files share state through global
variables (`src/loop_functions_extern.h` alone declares about 300), and hardware differences are resolved with
`#if defined(BOARD_...)` inside application code. The practical consequence: a change in a shared file can affect any
board, so build the boards it touches and run the host gate (`tools/regression.sh`).

```mermaid
flowchart TD
    RF["LoRa radio<br/>SX126x / SX127x"] -->|flag / library task| RX["OnRxDone()<br/>lora_functions.cpp"]
    RX --> DEDUP{"is_new_packet()<br/>dedup_functions.cpp"}
    DEDUP -->|duplicate| DROP["duplicate handling"]
    DEDUP -->|new| DEC["decodeAPRS() / decodeAPRSPOS()<br/>aprs_functions.cpp"]
    DEC --> NBR["nbrNoteFrame() / nbrNoteDirect()<br/>nbr_matrix.cpp"]
    DEC --> ROUTE{"own? hop budget? priority"}

    ROUTE --> DISP["display<br/>loop_functions.cpp, board UIs"]
    ROUTE --> BLE["addBLEOutBuffer()<br/>phone ring"]
    ROUTE --> UDP["addNodeData() / addUdpOutBuffer()<br/>MeshCom server"]
    ROUTE --> FWD["TX ring<br/>txring_functions.cpp"]

    FWD --> CSMA["getNextTxSlot()<br/>CSMA / CAD wait"]
    CSMA --> TX["doTX()<br/>lora_functions.cpp"]
    TX --> RF

    PHONE["phone app (BLE, AppLink)"] --> PC["readPhoneCommand()<br/>phone_commands.cpp"]
    SER["serial / net console"] --> CMD["commandAction()<br/>command table, src/commands/"]
    WEB["web UI"] --> WS["webSetup_setParam()<br/>web_functions/web_setup.cpp"]
    PC --> CMD
    CMD --> SET["meshcom_settings<br/>persisted by key"]
    WS --> SET
    CMD --> FWD
```

Everything else (sensors, displays, GPS, battery, web server) hangs off `esp32loop()` / `nrf52loop()` as polled blocks
with `millis()` intervals.

| Layer          | Location                                                                                   | Notes                                                                          |
| -------------- | ------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------ |
| Entry point    | `src/main.cpp`                                                                             | Thin dispatch to `esp32setup()`/`esp32loop()` or `nrf52setup()`/`nrf52loop()`. |
| Scheduler      | `src/esp32/esp32_main.cpp`, `src/nrf52/nrf52_main.cpp`, `loop_actions_common.cpp`          | Two loops; shared periodic actions are in `loop_actions_*`.                    |
| Radio          | `lora_functions.cpp`, `lora_setchip.cpp`, `txring_functions.cpp`                           | RX/TX handling, CAD/CSMA, retransmission, country profiles.                    |
| Wire format    | `aprs_functions.cpp`, `aprs_structures.h`                                                  | Encode/decode; the interface to the live network ([11](11-wire-format.md)).    |
| Application    | `loop_functions.cpp`, `nbr_matrix.cpp`, `nbr_views.cpp`, `via_functions.cpp`               | Position, messages, telemetry, neighbour matrix.                               |
| Configuration  | `src/commands/` ([14](14-command-table.md)), `phone_commands.cpp`, `web_functions/`        | One command table, BLE/AppLink commands, web setup.                            |
| Server link    | `udp_functions.cpp`, `udp_frame.cpp`, `extudp_functions.cpp`, `nrf52/nrf_eth.cpp`          | Shared frame handling in `udp_frame.cpp`, platform parts beside it.            |
| Sensors and IO | `aht20`, `bme680`, `bmp390`, `bmx280`, `ina226`, `onewire_functions`, `gps_functions`, ... | Mostly self-contained.                                                         |
| Display / UI   | `src/Displays/`, `src/t-deck/`, `src/t-deck-pro/`, `src/t5-epaper/`, `src/ui_common/`      | Several independent UI stacks.                                                 |
| Boards         | `variants/<board>/configuration.h` and `platformio.ini`                                    | Pins, board macros, per-board libraries.                                       |
| Bootloader app | `src/safeboot/`                                                                            | Own firmware image and own toolchain (section 3).                              |

Two radio libraries: ESP32 uses RadioLib, nRF52 uses SX126x-Arduino, with no common interface. The real difference
between the platforms is the threading model, not the API: see [09](09-concurrency-map.md). Buffers and their bounds:
[10](10-buffer-inventory.md).

## 2. Build and variants

```
platformio.ini                       shared sections and default_envs
  extra_configs = variants/*/platformio.ini
variants/<board>/platformio.ini      [env:<board>], extends = esp32_s3 | esp32_classic | nrf52_base
variants/<board>/configuration.h     pins, hardware flags
```

Each board environment sets `-D BOARD_<X>` and `-I variants/<env>`, so `#include <configuration.h>` resolves to the
board's header. Values a header does not set come from `src/configuration_default.h`.

- 38 board environments; `default_envs` holds 35 (2 safeboot images and 33 firmware targets). Not in it:
  `t5_epaper`, `vision-master-e213-preview`, `esp32-external-radio`. The `native*` environments are the host tests.
- Shared sections: `[libs]`, `[esp32libs]`, `[nrf52libs]`, `[common]` (RadioLib feature excludes), `[esp32]` with
  `[esp32_s3]` and `[esp32_classic]`, `[nrf52_base]`, `[upload_settings]`.
- `build_src_filter` / `src_filter` removes whole subtrees per platform (`[esp32]` drops `nrf52/`, `Displays/`,
  `t-deck*/`, `t5-epaper/`, `safeboot/`, ...); boards that need a subtree add it again. Displays are therefore chosen by
  three mechanisms: source filter, `lib_ignore` and `#ifdef`.
- `[nrf52_base]` carries `-D BOARD_RAK4630` and the `wiscore_rak4631` variant sources for all four nRF52 boards
  (`wiscore_rak4631`, `heltec_t114`, `t_echo`, `faketec_v4`). This is on purpose; changing it needs hardware tests on
  all of them.
- Board identity exists twice: as a `BOARD_*` macro and as a number (`src/configuration_global.h`) sent over the air.
- The firmware targets build with `-Werror` for `src/`.

### Platforms and Arduino cores

| Environments                                                 | Platform                      | Arduino core            |
| ------------------------------------------------------------ | ----------------------------- | ----------------------- |
| ESP32 default (`[esp32]`)                                    | `espressif32@^6.13.0`         | 2.0.17 (ESP-IDF 4.4)    |
| `vision-master-e213`, `vision-master-e290`, `wireless-paper` | `espressif32@^6.6.0`          | resolves to newest 6.x  |
| `t_deck`, `t_deck_plus`                                      | `espressif32@6.6.0`           | 2.0.14 (TFT_eSPI issue) |
| `t_deck_pro`, `t5_epaper`                                    | `espressif32@6.5.0`           | 2.0.14                  |
| `esp32-safeboot`, `esp32-S3-safeboot`                        | Tasmota platform `2026.02.30` | 3.1.10 (ESP-IDF 5)      |
| nRF52                                                        | `nordicnrf52@10.12.0`         | Adafruit nRF52          |

So there are two ESP32 toolchains side by side: the application on Arduino 2.0.x, the safeboot bootloader on 3.x. A
platform bump on the four boards pinned to 2.0.14 is a real core update, not a formality.

## 3. Dependencies

### Libraries from the registry or git

| Library                                    | Version                                      |
| ------------------------------------------ | -------------------------------------------- |
| `jgromes/RadioLib`                         | 7.6.0; `t_deck_pro` and `t5_epaper` on 7.1.2 |
| `h2zero/NimBLE-Arduino`                    | 2.2.3 (patched at build time)                |
| `beegee-tokyo/SX126x-Arduino`              | ^2.0.32                                      |
| `icssw-org/RAK13800-W5100S`                | pinned commit (patched at build time)        |
| `bblanchon/ArduinoJson`                    | ^7.4.3 (one variant ^7.4.1)                  |
| `olikraus/U8g2`                            | ^2.36.5                                      |
| `lewisxhe/SensorLib`                       | ^0.2.6                                       |
| `ESP32Async/AsyncTCP`, `ESPAsyncWebServer` | 3.6.1, 3.12.1 (safeboot only)                |
| `NTPClient`, `INA226`, SparkFun GNSS       | git, not pinned                              |

### Libraries checked in under `lib/`

PlatformIO does not update these: lvgl 8.3.11, TFT_eSPI 2.5.22, GxEPD2 1.5.5, XPowersLib 0.2.4, SensorLibTDECkpro
0.2.1 (declares the name `SensorLib`, the same as the registry library), ESP32-audioI2S 2.1.0, TinyGSM 0.11.7,
tinyxml2 11.0.0, epdiy 2.0.0, AceButton 1.3.3, Adafruit TCA8418 1.0.2, es7210, Timeout, and the project's own
`external_radio_*` and `kiss_ax25`. Licences: [`../../THIRD-PARTY-LICENSES.md`](../../THIRD-PARTY-LICENSES.md).

### Patches on top of third-party code

| What                                  | How                                                                         |
| ------------------------------------- | --------------------------------------------------------------------------- |
| NimBLE-Arduino 2.2.3 fixes            | `tools/nimble_patch.py` (pre-build)                                         |
| RAK13800-W5100S                       | `tools/w5100s_patch.py` (pre-build)                                         |
| arduino-esp32 2.0.17 (2.0.14 in part) | `tools/arduino_esp32_patch.py`; changes the global PlatformIO package store |
| lwIP MTU guard                        | `tools/lwip_wrap.py` with `src/esp32/lwip_mtu_guard.cpp`                    |
| mDNS and DHCP server of ESP-IDF 4.4   | `src/esp32/idf_override/` replaces `mdns.c` and `dhcpserver.c`              |

### Decisions — do not propose again

- **No migration off arduino-esp32 2.0.17.** It would need a regression of the whole fleet on hardware. Exposure in the
  prebuilt ESP-IDF libraries is handled by targeted mitigations (the table above).
- **No NimBLE version bump.** Single fixes are backported through `tools/nimble_patch.py`.
- **No password on the node's own WiFi access point** (setup mode and safeboot).
- **No Secure Boot and no image signature.** A downloaded firmware image is checked only by the SHA-256 from the release
  description, fetched over TLS.
- **lvgl stays on version 8.** Version 9 would mean rewriting the T-Deck UI.

### Updating a dependency

1. One library per change, its own commit.
2. RAM and flash before and after (`tools/ram_snapshot.py` covers a few targets only); the classic ESP32 boards without
   PSRAM have the least headroom.
3. Build every board that uses it.
4. Radio libraries: test on air once per chip family (SX1262, SX1268, SX127x). Bring `t_deck_pro` and `t5_epaper` onto
   the common RadioLib version before raising it.
5. Re-check the patch scripts: they refuse or skip text they do not know.
