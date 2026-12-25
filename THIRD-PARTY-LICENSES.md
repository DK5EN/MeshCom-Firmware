# Licenses in this firmware

State 2026-12-25, taken from the license files, file headers and library manifests in this source tree and in the
libraries PlatformIO downloads. It is an inventory, not legal advice. Corrections are welcome as an issue.

## In short

- **This fork (changes by DK5EN):** GNU General Public License, version 3, see [`LICENSE`](LICENSE). It applies to
  versions published with this file. Earlier versions were published under MIT and stay usable under MIT.
- **MeshCom by icssw.org and its contributors:** MIT, see [`LICENSE-MIT`](LICENSE-MIT). That code stays under MIT; take it
  from the [official repository](https://github.com/icssw-org/MeshCom-Firmware).
- **Parts by others:** their own licenses, listed below. Several are GPL-3.0, on every ESP32 board.
- **If you pass on a firmware built from this fork,** changed or not, you must also offer the complete matching source code,
  including your changes, under GPL-3.0.
- **Changes DK5EN sends to the official MeshCom** as a pull request are under MIT there.

## Additional permission (GPL-3.0, section 7)

MeshCom cannot run without closed parts of the chip makers. For the code DK5EN holds the copyright to, this permission is added:

> You may combine this code with the WiFi, Bluetooth and radio libraries that Espressif ships in binary form with ESP-IDF
> and Arduino-ESP32, and with the Nordic SoftDevice, and pass on the result, without having to provide the source code
> of those closed parts. All other terms of GPL-3.0 stay in force.

It covers only DK5EN's code. It cannot speak for the authors of the other GPL parts below.

## GPL-3.0 parts

| Part                                                                              | Author                             | License                                        | Used on                                        |
| --------------------------------------------------------------------------------- | ---------------------------------- | ---------------------------------------------- | ---------------------------------------------- |
| `src/safeboot/main.cpp` (update mode)                                             | Mathieu Carbou                     | GPL-3.0-or-later                               | every ESP32 board (Safeboot image)             |
| `lib/kiss_ax25` (KISS interface)                                                  | Ralf Altenbrand (DH1FR)            | GPL-3.0-or-later (`library.json`)              | every ESP32 board                              |
| `lib/external_radio_protocol`, `lib/external_radio_tcp`, `lib/external_radio_txq` | makrohard                          | GPL-3.0-or-later (`library.json`)              | builds with `EXTERNAL_RADIO` only              |
| `lib/ESP32-audioI2S`                                                              | Wolle (schreibfaul1), esphome fork | GPL-3.0                                        | T-Deck, T-Deck Plus, T-Deck Pro                |
| `lib/GxEPD2`                                                                      | Jean-Marc Zingg                    | GPL-3.0                                        | T-Deck Pro and e-paper boards                  |
| GxEPD                                                                             | Jean-Marc Zingg                    | GPL-3.0                                        | T-Echo                                         |
| `src/GFX_Root`, `src/Fonts`                                                       | Jean-Marc Zingg, Adafruit          | GPL-3.0 and BSD (license files in the folders) | e-paper boards (Vision Master, Wireless Paper) |

## LGPL parts

| Part                                                     | Author                                           | License                                             |
| -------------------------------------------------------- | ------------------------------------------------ | --------------------------------------------------- |
| Arduino core for ESP32                                   | Espressif and contributors                       | LGPL-2.1                                            |
| Arduino core for nRF52                                   | Arduino, Sandeep Mistry, Adafruit                | LGPL-2.1-or-later                                   |
| `src/esp32/mc_tls/McTlsClient.*` (from WiFiClientSecure) | Adrian McEwen, Hristo Gochkov, Evandro Copercini | LGPL-2.1-or-later                                   |
| `variants/wiscore_rak4631`, `heltec_t114`, `t_echo`      | Arduino, Sandeep Mistry, Adafruit                | LGPL-2.1-or-later                                   |
| AsyncTCP, ESPAsyncWebServer (Safeboot)                   | ESP32Async                                       | LGPL-3.0                                            |
| `lib/epdiy` (T5 e-paper)                                 | Valentin Roland and contributors                 | LGPL-3.0                                            |
| `lib/TinyGSM` (T-Deck Pro)                               | Volodymyr Shymanskyy                             | LGPL-3.0                                            |
| Adafruit NeoPixel                                        | Adafruit                                         | LGPL-3.0                                            |
| BMx280MI                                                 | Gregor Christandl                                | LGPL-2.1-or-later                                   |
| TinyGPSPlus                                              | Mikal Hart                                       | LGPL-2.1-or-later                                   |
| ESP32Ping                                                | Marian Craciunescu                               | LGPL-2.1                                            |
| EspSoftwareSerial, ghostl                                | Peter Lerup, Dirk O. Kaar                        | LGPL-2.1-or-later                                   |
| ETHClass2 (T-Connect Pro)                                | LilyGo, Espressif                                | LGPL-2.1                                            |
| RAK13800-W5100S (Ethernet on RAK4631)                    | Arduino, RAKwireless                             | LGPL-2.1 (file); the manifest says GPL-2.0-or-later |

## Permissive parts

| License       | Parts                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                        |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Apache-2.0    | ESP-IDF with `src/esp32/idf_override` (Espressif), mbedTLS with `src/esp32/mc_tls/mc_ssl_client.*` (ARM), NimBLE-Arduino, Adafruit Unified Sensor                                                                                                                                                                                                                                                                                                                                                            |
| MIT           | RadioLib (Jan Gromes), SX126x-Arduino (Bernd Giesecke), ArduinoJson (Benoit Blanchon), `lib/lvgl` (LVGL Kft), `lib/AceButton` (Brian T. Park), `lib/XPowersLib` and SensorLib (Lewis He), INA226 (Rob Tillaart), RTClib, Adafruit BusIO, CCS811 and DHT (Adafruit), Adafruit ST7735/ST7789, SparkFun u-blox GNSS (SparkFun), NTPClient (Fabrice Weinberg), WisBlock-API parts in `src/nrf52` (RAKwireless), `src/clock.*` (Dirk Ohme), `tools/safeboot.py` (Mathieu Carbou), T-Deck Pro board files (LilyGo) |
| BSD           | U8g2 (Oliver Kraus), `lib/TFT_eSPI` (Bodmer, Adafruit), OneButton (Matthias Hertel), arduino-sht (Sensirion), Adafruit GFX, SSD1306, SH110X, AHTX0, BME680, BMP3XX (with Bosch code), LPS2X, SHTC3, MCP23017, `lib/Adafruit TCA8418`                                                                                                                                                                                                                                                                         |
| zlib          | `lib/tinyxml2` (Lee Thomason)                                                                                                                                                                                                                                                                                                                                                                                                                                                                                |
| OneWire terms | OneWire (Jim Studt, Paul Stoffregen and others), MIT-like, in the file header                                                                                                                                                                                                                                                                                                                                                                                                                                |
| OFL-1.1       | Montserrat fonts in `src/t-deck/fonts` and LVGL                                                                                                                                                                                                                                                                                                                                                                                                                                                              |
| CC BY-SA 3.0  | GPS, menu and settings icons by [WPZOOM](https://www.wpzoom.com)                                                                                                                                                                                                                                                                                                                                                                                                                                             |

## Closed parts of the chip makers

- **Espressif:** WiFi, Bluetooth controller and radio calibration come as binary libraries with ESP-IDF.
- **Nordic:** the SoftDevice (Bluetooth on nRF52) comes as a binary under Nordic's own license, for Nordic chips only.

## Not settled

- **`src/Displays`, `src/Platforms`, `src/heltec-eink-modules.h`:** taken from
  [heltec-eink-modules](https://github.com/todd-herbert/heltec-eink-modules) by Todd Herbert. No license file was found there.
- **`lib/es7210`:** Espressif's own MIT text, which allows use on Espressif products only. In the source tree, not used by the firmware.
- **Arduino_GFX (T-Connect Pro):** no license file in the downloaded package, and GitHub does not recognise one.
- **`src/t-deck-pro/ui_deckpro*.h`:** header says "GX.Duan, All Rights Reserved" without a license.
- **`lib/Timeout`:** no author and no license in the files.
- **`data/*.mp3` (sounds for the T-Deck):** origin and license are not recorded.

These parts came in through the official MeshCom or a board vendor. The GPL statement above does not cover them.

## Where the license texts are

In the folder of each part: `lib/<name>/`, the file header, or `.pio/libdeps/<board>/<name>/` after a build.
Versions are pinned in [`platformio.ini`](platformio.ini) and `variants/*/platformio.ini`.
