# T-ETH Elite: LoRa chip not found, no display (ETH-ELITE-01)

**Cause not found yet. The code has one real defect (GPIO16 is used twice), but that defect does not explain the report. A startup log from the board is needed.**

Status 2026-12-20, checked at `ba8a9558` and upstream `7d03c848` (tag `v4.41a.12.20.P`). Everything here comes from reading code and git history. We do not own this board; nothing was built or run for it.

## Report

- tgreader incident P-0469, 2026-12-20: T-ETH Elite with SX1262 shield, flashed from Visual Studio. The LoRa chip is not recognized and the display stays dark.
- About 20 minutes earlier the pre-release `v4.41a.12.20.P` was reported as OK on a T-ETH Elite, with the note that the display shows "4.35p".
- Also reported: trouble after a reboot with the web server on.

## Finding 1: GPIO16 is assigned twice (confirmed in the code)

**Fixed in the code on 2026-12-24 (`ETH_RST_PIN -1`), not tested on hardware: no board here.** The report itself stays open.

`variants/T-ETH-ELITE_1262/configuration.h` sets `ETH_RST_PIN 16` and `RADIO_BUSY_PIN 16`. LilyGO's pin list (`examples/ETHOTA/utilities.h` in LilyGO-T-ETH-Series) and Meshtastic's `t-eth-elite` variant both have `ETH_RST_PIN -1` and BUSY on 16.

- **Path:** `EspETH::initethDHCP()` (`src/esp32/esp32_eth.cpp`) passes the pin to `ETH.begin()`. ETHClass2 hands it to the W5500 driver as `reset_gpio_num`. The driver makes it an output, pulses it low and leaves it high (read in ESP-IDF v4.4.7; the version in our framework package was not compared).
- **Expected effect (not tested):** once Ethernet has started, the LoRa chip looks permanently busy and its commands time out.
- **May explain:** the trouble after a reboot with the web server on, and the hanging channel scan. The scan is bypassed on this board (`cad_result = RADIOLIB_CHANNEL_FREE`, "BUG please fixit" in `esp32_main.cpp`), so it sends without listening first.
- **Does not explain:** the chip missing at startup, because `loraChipBegin()` runs before `startNetwork()`; nor the dark display, which is on I2C 17/18.

## Finding 2: our LoRa startup is stricter (possible amplifier)

Since `e4b8bcd6` (2026-11-27; upstream with the bulk PR `e5f21e43`, 2026-12-05) an error from `setDio2AsRfSwitch()` or `setTCXO(1.8)` counts as a failed chip, and LoRa stays off. Before, both results were ignored. The log would show `failed, code <n>`. It cannot affect the display.

## Finding 3: the "OK" test may have run old firmware (open)

The source of `v4.41a.12.20.P` reports 4.41a, and no 4.35p display text was found in it. If the display really showed 4.35p, the board still ran old firmware. The Visual Studio build would then be the first real test of current code, and any change between 4.35p and 4.41a could be the cause, ours included. The published image itself was not downloaded or inspected.

## History of this board

| Commit     | Date       | Author         | Change                                                               |
| ---------- | ---------- | -------------- | -------------------------------------------------------------------- |
| `5e7a9a5b` | 2026-03-09 | Piero Andreini | Ethernet support, `ETH_RST_PIN 16`                                   |
| `ed4ed3bb` | 2026-04-01 | Kurt           | `RADIO_BUSY_PIN 16`; the same commit bypasses the channel scan       |
| `6fd68840` | 2026-09-17 | dk5en          | sensor flags moved to `configuration_default.h`, this board opts out |
| `e4edffc8` | 2026-10-18 | dk5en          | `BOARD_LED` 1 -> 38, matches LilyGO                                  |
| `e4b8bcd6` | 2026-11-27 | dk5en          | `loraChipBegin()`: setup errors count as chip failure (finding 2)    |
| `64a9a9c9` | 2026-12-20 | Rainer Fritz   | 16 MB partition table; the app still starts at 768K (0xC0000)        |

The radio, Ethernet and I2C pins have not changed since April.

## Ruled out

- **PR #1440 as the difference between the two builds:** it is contained in `v4.41a.12.20.P` (`git merge-base --is-ancestor c1cdf53f`). The tag was also the head of upstream `dev` at the time of the report, so a clean, current checkout has the same source.
- **I2C bus restart on the default pins 8/9 (the LoRa IRQ and MISO lines):** the restart is compiled only for T-Beam Supreme and E22-S3 (`MC_I2C_NEEDS_BUS_RESET`) and names its pins. `u8g2->begin()` calls `Wire.begin()` without pins, which should do nothing on a running bus (stated in our code comments, not checked in the framework).
- **Upload offsets:** the `esp32_s3` upload command writes the app to 0xC0000, which fits both partition tables.

## Still needed

1. Full startup log of the Visual Studio build: lines `[LoRa]...`, `[INIT]...Display ...`, `[ETH]`.
2. `--info` (version and build date) after installing the pre-release on the same board.
3. Whether the local source tree has changes of its own.
4. Whether the shield is seated and powered: LoRa and display failing together would fit that too.

## Next steps

1. Set `ETH_RST_PIN` to `-1`, with a host test that no board uses one GPIO for both Ethernet reset and LoRa. Check that `pin_board.cpp` (`WX_RES(ETH_RST_PIN)`) accepts -1. Upstream has the same defect.
2. Decide on finding 2 only after the log.
3. When LoRa is proven to work with Ethernet running, remove the channel scan bypass.
