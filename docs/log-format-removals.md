# LOG-FORMAT-01: log lines to be removed

State: `abe5babd`, 2026-12-23, approved by the operator. 485 of 2272 log calls. They go when the firmware switches to the new format.
The verdict for every call, kept ones included, is in `log-format-sorting.tsv`.

## src/aprs_functions.cpp (3)

| Id    | Line | Old text                              | Why it can go                                                      |
| ----- | ---- | ------------------------------------- | ------------------------------------------------------------------ |
| L0006 | 106  | [INFO]...Check GRC %i for own-node    | group filter chatter; a shown or ignored message tells the outcome |
| L0007 | 126  | [INFO]...GRC %i used on own-node      | group filter chatter; a shown or ignored message tells the outcome |
| L0008 | 135  | [INFO]...GRC not used for own-node %s | group filter chatter; a shown or ignored message tells the outcome |

## src/batt_function_old.cpp (23)

| Id    | Line | Old text                                                               | Why it can go                                             |
| ----- | ---- | ---------------------------------------------------------------------- | --------------------------------------------------------- |
| L0028 | 195  | [EFUS]...Two Point: Supported                                          | eFuse calibration trivia, function marked not tested      |
| L0029 | 197  | [EFUS]...Two Point: NOT supported                                      | eFuse calibration trivia, function marked not tested      |
| L0030 | 201  | [EFUS]...Vref: Supported                                               | eFuse calibration trivia, function marked not tested      |
| L0031 | 203  | [EFUS]...Vref: NOT supported                                           | eFuse calibration trivia, function marked not tested      |
| L0032 | 207  | [EFUS]...Two Point: Supported                                          | eFuse calibration trivia, function marked not tested      |
| L0033 | 209  | [EFUS]...Cannot retrieve eFuse Two Point calibration values. Default c | eFuse calibration trivia, function marked not tested      |
| L0034 | 214  | [EFUS]...Two Point: Supported                                          | eFuse calibration trivia, function marked not tested      |
| L0035 | 216  | [EFUS]...Two Point: NOT supported                                      | eFuse calibration trivia, function marked not tested      |
| L0036 | 220  | [EFUS]...Vref: Supported                                               | eFuse calibration trivia, function marked not tested      |
| L0037 | 222  | [EFUS]...Vref: NOT supported                                           | eFuse calibration trivia, function marked not tested      |
| L0038 | 233  | [ADC ]...Characterized using Two Point Value                           | ADC calibration source, long stable                       |
| L0039 | 235  | [ADC ]...Characterized using eFuse Vref                                | ADC calibration source, long stable                       |
| L0040 | 237  | [ADC ]...Characterized using Default Vref                              | ADC calibration source, long stable                       |
| L0042 | 325  | [INIT]...init_batt                                                     | Init step banner or says nothing is done                  |
| L0043 | 484  | [readBatteryVoltage] ADC :                                             | Raw ADC values; periodic BATT line carries raw and spread |
| L0044 | 485  | &lt;analogValue>                                                       | Raw ADC values; periodic BATT line carries raw and spread |
| L0045 | 486  | [readBatteryVoltage] Float :                                           | Raw ADC values; periodic BATT line carries raw and spread |
| L0046 | 487  | %.3f                                                                   | Raw ADC values; periodic BATT line carries raw and spread |
| L0047 | 488  | [readBatteryVoltage] milliVolts :                                      | Raw ADC values; periodic BATT line carries raw and spread |
| L0048 | 489  | &lt;voltage>                                                           | Raw ADC values; periodic BATT line carries raw and spread |
| L0049 | 490  | [readBatteryVoltage] window spread mV :                                | Raw ADC values; periodic BATT line carries raw and spread |
| L0050 | 491  | %.0f                                                                   | Raw ADC values; periodic BATT line carries raw and spread |
| L0051 | 589  | ADC analog value = &lt;%i>                                             | Raw ADC values; periodic BATT line carries raw and spread |

## src/batt_functions.cpp (2)

| Id    | Line | Old text                | Why it can go                            |
| ----- | ---- | ----------------------- | ---------------------------------------- |
| L0058 | 51   | [INIT]...efuse not used | Init step banner or says nothing is done |
| L0069 | 601  | [INIT]...init_batt      | Init step banner or says nothing is done |

## src/bme680.cpp (3)

| Id    | Line | Old text                                 | Why it can go                                     |
| ----- | ---- | ---------------------------------------- | ------------------------------------------------- |
| L0072 | 43   | bBME680ON:%i                             | Echo of a setting                                 |
| L0075 | 66   | [INIT]...BME680 sensor not found at 0x76 | Probe miss at one address; not-found line follows |
| L0077 | 74   | [INIT]...BME680 sensor not found at 0x77 | Probe miss at one address; not-found line follows |

## src/bmx280.cpp (2)

| Id    | Line | Old text                        | Why it can go                           |
| ----- | ---- | ------------------------------- | --------------------------------------- |
| L0112 | 123  | bBMPON:%i bBMEON:%i             | dump of two enable flags                |
| L0114 | 175  | [INIT]...setupBMX280 - I2C:%02X | init step; wx.sensor or wx.fail follows |

## src/clock.cpp (5)

| Id    | Line | Old text                                            | Why it can go                                |
| ----- | ---- | --------------------------------------------------- | -------------------------------------------- |
| L0130 | 124  | [clock] clock %02u:%02u:%02u                        | Not compiled, TEST and SETTEST commented out |
| L0131 | 164  | [clock] now %lu -> then %lu                         | Not compiled, TEST and SETTEST commented out |
| L0132 | 385  | [clock] new date/time: %04u/%02u/%02u %2u:%02u:%02u | Not compiled, TEST and SETTEST commented out |
| L0133 | 450  | [clock] new date/time: %04u/%02u/%02u %2u:%02u:%02u | Not compiled, TEST and SETTEST commented out |
| L0134 | 467  | [clock] set clock %02u:%02u:%02u (%lu -> %lu)       | Not compiled, TEST and SETTEST commented out |

## src/esp32/esp32_audio.cpp (12)

| Id    | Line | Old text                                                                 | Why it can go                                          |
| ----- | ---- | ------------------------------------------------------------------------ | ------------------------------------------------------ |
| L0185 | 76   | [AUDIO];info;%s                                                          | library info chatter; only the generic parser knows it |
| L0187 | 92   | [AUDIO]..initializing                                                    | audio init and core number chatter, long stable        |
| L0188 | 103  | [AUDIO]..I2S driver released until the first sound                       | audio init and core number chatter, long stable        |
| L0192 | 152  | [AUDIO]..muted                                                           | muted is a user setting, visible in --info             |
| L0194 | 405  | [AUDIO]..muted                                                           | muted is a user setting, visible in --info             |
| L0195 | 426  | [AUDIO]..playing CW start                                                | CW start repeats the audio.play line                   |
| L0196 | 452  | [AUDIO]..muted                                                           | muted is a user setting, visible in --info             |
| L0204 | 582  | [AUDIO]..play_function running on core                                   | audio init and core number chatter, long stable        |
| L0205 | 583  | &lt;xPortGetCoreID()>                                                    | audio init and core number chatter, long stable        |
| L0206 | 638  | [AUDIO];dbg;tone skipped                                                 | experiment mode leftover, tone deliberately skipped    |
| L0209 | 653  | [AUDIO];dbg;tone skipped                                                 | experiment mode leftover, tone deliberately skipped    |
| L0210 | 682  | &lt;mute ? "[AUDIO]..muting and disabling hardware" : "[AUDIO]..unmuting | mute toggle is the user command just typed             |

## src/esp32/esp32_eth.cpp (4)

| Id    | Line | Old text                   | Why it can go                                       |
| ----- | ---- | -------------------------- | --------------------------------------------------- |
| L0213 | 13   | [ETH] init                 | init announcement, outcome follows                  |
| L0217 | 58   | [ETH] node_hasIPaddress=%d | flag echo and mode announcement, visible in IP line |
| L0218 | 65   | [ETH] DHCP mode            | flag echo and mode announcement, visible in IP line |
| L0222 | 123  | [ETH] init FIX-IP          | init announcement, outcome follows                  |

## src/esp32/esp32_flash.cpp (2)

| Id    | Line | Old text                               | Why it can go                                      |
| ----- | ---- | -------------------------------------- | -------------------------------------------------- |
| L0236 | 574  | [INIT]...init_flash                    | step marker; load result visible in sys.boot       |
| L0237 | 759  | [INIT]...FLASH #entries %i bevor clear | free-entry count before wipe, developer diagnostic |

## src/esp32/esp32_functions.cpp (1)

| Id    | Line | Old text                         | Why it can go                |
| ----- | ---- | -------------------------------- | ---------------------------- |
| L0246 | 191  | [INIT]...Auto detecting display: | announcement only, no result |

## src/esp32/esp32_main.cpp (34)

| Id    | Line | Old text                                                               | Why it can go                                       |
| ----- | ---- | ---------------------------------------------------------------------- | --------------------------------------------------- |
| L0259 | 740  | [BLE ]...advertising deferred until the network phase settled (BENCH_B | bench experiment notice                             |
| L0260 | 743  | [BLE ]...Waiting a client connection to notify...                      | waiting notice, normal state                        |
| L0288 | 1445 | &lt;F("[LoRa]...DIO2 RF switch enabled")>                              | success, chip setup visible in radio.config         |
| L0290 | 1456 | &lt;F("[LoRa]...TCXO DIO3 = 1.8V (Wireless Paper / E213)")>            | success, chip setup visible in radio.config         |
| L0298 | 1787 | The PSRAM is correctly initialized                                     | PSRAM ok shown by boot line psram size              |
| L0300 | 1795 | &lt;F("[INIT]...Enabling Vext for OLED power")>                        | power and reset pin steps, long stable              |
| L0301 | 1801 | &lt;F("[INIT]...Resetting OLED display")>                              | power and reset pin steps, long stable              |
| L0302 | 1810 | [INIT]...Enabling ADC_PIN                                              | power and reset pin steps, long stable              |
| L0303 | 1851 | &lt;"">                                                                | empty lines                                         |
| L0304 | 1852 | &lt;"">                                                                | empty lines                                         |
| L0305 | 1853 | ============                                                           | banner separators                                   |
| L0307 | 1855 | ============                                                           | banner separators                                   |
| L0323 | 2180 | [INIT]...WEBServer starting...                                         | web server start follows from AP mode               |
| L0324 | 2264 | [INIT]...NEOPIXEL set                                                  | init step, no result                                |
| L0337 | 2580 | &lt;F(" Initializing ... ")>                                           | step announcement                                   |
| L0338 | 2583 | &lt;F(" Initializing ... ")>                                           | step announcement                                   |
| L0339 | 2645 | &lt;F("success")>                                                      | success, visible as radio.config without failure    |
| L0360 | 2824 | &lt;F("[LoRa]...Starting to listen ... ")>                             | step announcement                                   |
| L0361 | 2828 | &lt;F("success")>                                                      | success, visible as radio.config without failure    |
| L0366 | 2861 | &lt;F("[LoRa]...Starting to listen ... ")>                             | step announcement                                   |
| L0367 | 2869 | success                                                                | success, visible as radio.config without failure    |
| L0372 | 2899 | &lt;F("[LoRa]...Starting to listen ... ")>                             | step announcement                                   |
| L0373 | 2903 | success                                                                | success, visible as radio.config without failure    |
| L0378 | 2927 | &lt;F("[E220] Starting to listen ... ")>                               | step announcement                                   |
| L0379 | 2931 | success!                                                               | success, visible as radio.config without failure    |
| L0384 | 2949 | &lt;F("[LoRa]...All settings successfully changed")>                   | success summary; radio.config and failures cover it |
| L0393 | 3043 | ==============                                                         | banner separators                                   |
| L0395 | 3045 | ==============                                                         | banner separators                                   |
| L0473 | 4679 | [CHECK] radio.scanChannel() / 1                                        | scan call trace before result line                  |
| L0474 | 4694 | [CHECK] T_ETH_ELITE BUG please fixit                                   | developer leftover bug note on one board            |
| L0477 | 4721 | [CHECK] radio.scanChannel() / 2                                        | scan call trace before result line                  |
| L0489 | 5119 | receiveflag                                                            | flag trace; rx.state and tx.done cover it           |
| L0490 | 5124 | transmittedFlag                                                        | flag trace; rx.state and tx.done cover it           |
| L0516 | 5791 | [LOOP] hasMsgFromPhone                                                 | flag trace before command handling                  |

## src/esp32/esp32_pmu.cpp (20)

| Id    | Line | Old text                                                               | Why it can go                                             |
| ----- | ---- | ---------------------------------------------------------------------- | --------------------------------------------------------- |
| L0572 | 67   | [INIT]...Start check AXP                                               | start announcement                                        |
| L0574 | 81   | [INIT]...AXP2101 PMU init succeeded, using AXP2101 PMU                 | success messages, chip shown by batt.pmu                  |
| L0576 | 96   | [INIT]...AXP192 PMU init succeeded, using AXP192 PMU                   | success messages, chip shown by batt.pmu                  |
| L0579 | 151  | [INIT]...AXP192 PMU init succeeded, using AXP192 PMU                   | success messages, chip shown by batt.pmu                  |
| L0582 | 273  | ====================================================================== | rail voltage table, developer dump of fixed configuration |
| L0583 | 275  | DC1 : %s Voltage:%u mV                                                 | rail voltage table, developer dump of fixed configuration |
| L0584 | 279  | DC2 : %s Voltage:%u mV                                                 | rail voltage table, developer dump of fixed configuration |
| L0585 | 283  | DC3 : %s Voltage:%u mV                                                 | rail voltage table, developer dump of fixed configuration |
| L0586 | 287  | DC4 : %s Voltage:%u mV                                                 | rail voltage table, developer dump of fixed configuration |
| L0587 | 291  | LDO2 : %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0588 | 295  | LDO3 : %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0589 | 299  | ALDO1: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0590 | 303  | ALDO2: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0591 | 307  | ALDO3: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0592 | 311  | ALDO4: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0593 | 315  | BLDO1: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0594 | 319  | BLDO2: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0595 | 323  | VBACK: %s Voltage:%u mV                                                | rail voltage table, developer dump of fixed configuration |
| L0596 | 326  | ====================================================================== | rail voltage table, developer dump of fixed configuration |
| L0597 | 332  | [INIT]...All AXP2101 started                                           | success messages, chip shown by batt.pmu                  |

## src/esp32/esp32_sleep.cpp (1)

| Id    | Line | Old text                                        | Why it can go                          |
| ----- | ---- | ----------------------------------------------- | -------------------------------------- |
| L0601 | 257  | &lt;F("[INIT]...Disbling Vext for OLED power")> | power and reset pin steps, long stable |

## src/esp32/lowpower_relay.cpp (1)

| Id    | Line | Old text      | Why it can go                            |
| ----- | ---- | ------------- | ---------------------------------------- |
| L0620 | 184  | Low power: %s | repeats shares of the stat line in prose |

## src/esp32/pa_control.cpp (1)

| Id    | Line | Old text                                 | Why it can go        |
| ----- | ---- | ---------------------------------------- | -------------------- |
| L0622 | 24   | [PA ]...Heltec V4 PA control initialized | init success message |

## src/extudp_functions.cpp (6)

| Id    | Line | Old text                 | Why it can go                                  |
| ----- | ---- | ------------------------ | ---------------------------------------------- |
| L0633 | 212  | [EXT] resolving %s ...   | progress note; success or failure line follows |
| L0635 | 232  | [ETH] starting ETHClass2 | starting note; eth.state with IP follows       |
| L0640 | 347  | WiFI is open             | "WiFi is open" decoration                      |
| L0665 | 1214 | %s                       | fallback dump of JSON when no target is set    |
| L0666 | 1215 | %s                       | fallback dump of JSON when no target is set    |
| L0670 | 1323 | %.*s                     | fallback dump of ack JSON without target       |

## src/gps_functions.cpp (21)

| Id    | Line | Old text                                       | Why it can go                                     |
| ----- | ---- | ---------------------------------------------- | ------------------------------------------------- |
| L0678 | 439  | [GPS ]...%lu baud --> %i chars%s               | Per-baud scan counts; result line reports outcome |
| L0683 | 551  | [GPS ]...UBX_CFG_PRT %li                       | UBLOX configuration step chatter                  |
| L0684 | 574  | [GPS ]...Sende UBX_CFG_RATE                    | UBLOX configuration step chatter                  |
| L0685 | 593  | [GPS ]...Sende UBX_MON_VER                     | UBLOX configuration step chatter                  |
| L0686 | 618  | [GPS ]...Sende UBX_CFG_CFG                     | UBLOX configuration step chatter                  |
| L0687 | 673  | [GPS ]...wait                                  | UBLOX configuration step chatter                  |
| L0688 | 714  | [GPS ]...UBLOX changed to %li baud             | UBLOX configuration step chatter                  |
| L0689 | 748  | [GPS ]...UBLOX Flash save                      | UBLOX configuration step chatter                  |
| L0690 | 749  | [GPS ]...UBLOX config finished                 | UBLOX configuration step chatter                  |
| L0692 | 776  | [GPS ]>>> $PCAS04,D,D,9*10                     | GPS command echo chatter                          |
| L0693 | 780  | [GPS ]>>> $PCAS02,1000*2E                      | GPS command echo chatter                          |
| L0694 | 784  | [GPS ]>>> $PCAS11,0*1D                         | GPS command echo chatter                          |
| L0695 | 790  | [GPS ]>>> $PCAS03,1,0,0,1,1,0,0,0,0,0,,,0,0*03 | GPS command echo chatter                          |
| L0696 | 793  | [GPS ]>>> $PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0*02 | GPS command echo chatter                          |
| L0697 | 796  | [GPS ]...L76K config finished                  | GPS command echo chatter                          |
| L0698 | 815  | [GPS ]...L76K set to 38400 baud & Flash saved  | GPS command echo chatter                          |
| L0701 | 841  | [GPS ]...Try to init L76K/UBLOX                | GPS probe step chatter                            |
| L0702 | 845  | [GPS ]...clear NMEA-Buffer                     | GPS probe step chatter                            |
| L0706 | 880  | [GPS ]>>> $PCAS06,0*1B                         | GPS probe step chatter                            |
| L0708 | 887  | check Input                                    | GPS probe step chatter                            |
| L0719 | 1254 | [GPS ]...igps: %i                              | Interval value on every GPS loop                  |

## src/i2c_scanner.cpp (1)

| Id    | Line | Old text                 | Why it can go          |
| ----- | ---- | ------------------------ | ---------------------- |
| L0726 | 24   | [I2C ]...Scanner started | scanner started banner |

## src/kiss_functions.cpp (1)

| Id    | Line | Old text                     | Why it can go                                   |
| ----- | ---- | ---------------------------- | ----------------------------------------------- |
| L0809 | 626  | [KISS]...auth challenge sent | handshake step; authenticated or closed follows |

## src/loop_functions.cpp (16)

| Id    | Line | Old text                                                      | Why it can go                                                |
| ----- | ---- | ------------------------------------------------------------- | ------------------------------------------------------------ |
| L0823 | 1146 | %s checkOwnTx:%08X own_msg_id:%08X &lt;%02X%02X%02X%02X> %02X | own-echo lookup; rx.pkt OWN flag and ring.stop msg= cover it |
| L0824 | 1196 | %s Insert own_msg_id:%08X &lt;%02X%02X%02X%02X>               | tx.pkt already shows the id; MCProxy treats it as noise      |
| L0846 | 3751 | %s [ANALOG]...GPIO%i SET                                      | confirms a pin was set; nothing to act on                    |
| L0862 | 4546 | &lt;"">                                                       | empty line                                                   |
| L0865 | 4656 | &lt;"">                                                       | empty line                                                   |
| L0870 | 5028 | COMMAND:%s                                                    | echo of the command just typed                               |
| L0871 | 5083 | SendMessage in:%s                                             | text in and out; tx.pkt shows the sent text                  |
| L0872 | 5153 | SendMessage out:%s                                            | text in and out; tx.pkt shows the sent text                  |
| L0880 | 5401 | &lt;"">                                                       | empty line                                                   |
| L0882 | 5454 | einfügen retid:%i status:%02X lng;%02X msg-id: %c-%08X        | ring.add already carries slot, status, id                    |
| L0885 | 5673 | &lt;"">                                                       | empty line                                                   |
| L0892 | 6443 | &lt;"">                                                       | empty line                                                   |
| L0894 | 6532 | &lt;"">                                                       | empty line                                                   |
| L0895 | 6614 | &lt;"">                                                       | empty line                                                   |
| L0897 | 6738 | &lt;"">                                                       | empty line                                                   |
| L0901 | 7261 | &lt;"">                                                       | empty line                                                   |

## src/lora_functions.cpp (34)

| Id    | Line | Old text                                                      | Why it can go                                              |
| ----- | ---- | ------------------------------------------------------------- | ---------------------------------------------------------- |
| L0924 | 688  | %s checkOwnTx:%08X own_msg_id:%08X &lt;%02X%02X%02X%02X> %02X | repeat own-echo lookup; msg.ack carries the id             |
| L0925 | 713  | %s                                                            | time prefix piece                                          |
| L0929 | 746  | (empty line)                                                  | newline only                                               |
| L0932 | 1070 | [MC-DBG] RX_BUF_SWITCH buf=%d                                 | ISR buffer bookkeeping                                     |
| L0934 | 1097 | [MC-DBG] RX_RESTART_EARLY src=OnRxDone                        | ISR buffer bookkeeping                                     |
| L0945 | 1891 | (empty line)                                                  | newline only                                               |
| L0946 | 1956 | %s                                                            | heard-to-phone repeats the rx.pkt just printed             |
| L0947 | 1957 | HEARD from &lt;%s> to Phone %02X %02X%02X%02X%02X %02X %02X   | heard-to-phone repeats the rx.pkt just printed             |
| L0949 | 2117 | (empty line)                                                  | newline and time pieces                                    |
| L0950 | 2118 | %s                                                            | newline and time pieces                                    |
| L0951 | 2119 | [PING] from:%s to:%s via:%s                                   | rx.pkt already shows the ping/pong with path               |
| L0952 | 2134 | (empty line)                                                  | newline and time pieces                                    |
| L0953 | 2135 | %s                                                            | newline and time pieces                                    |
| L0954 | 2136 | [PONG] from:%s to:%s via:%s                                   | rx.pkt already shows the ping/pong with path               |
| L0955 | 2173 | (empty line)                                                  | newline and time pieces                                    |
| L0956 | 2174 | %s                                                            | newline and time pieces                                    |
| L0959 | 2232 | (empty line)                                                  | newline and time pieces                                    |
| L0960 | 2233 | %s                                                            | newline and time pieces                                    |
| L0962 | 2252 | (empty line)                                                  | newline and time pieces                                    |
| L0964 | 2303 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0965 | 2322 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0966 | 2419 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0967 | 2429 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0968 | 2447 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0969 | 2462 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0970 | 2504 | [MESHx]...SRC-PATH:%s ... DST-PATH:%s TEXT:%s                 | path and text repeated from rx.pkt                         |
| L0971 | 2540 | (empty line)                                                  | newline and time pieces                                    |
| L0972 | 2560 | %s                                                            | newline and time pieces                                    |
| L0981 | 2937 | (empty line)                                                  | newline only                                               |
| L0986 | 3032 | [MC-DBG] RX_BUF_RELEASE buf=%d                                | ISR buffer bookkeeping                                     |
| L1001 | 3519 | &lt;getTimeString()>                                          | time prefix piece                                          |
| L1013 | 3920 | %c                                                            | raw frame characters; id already logged, tx.pkt shows text |
| L1014 | 3922 | (empty line)                                                  | raw frame characters; id already logged, tx.pkt shows text |
| L1029 | 4332 | OnPreambleDetect                                              | preamble callback chatter                                  |

## src/lora_setchip.cpp (1)

| Id    | Line | Old text                 | Why it can go                                    |
| ----- | ---- | ------------------------ | ------------------------------------------------ |
| L1035 | 184  | ...POWER (FLASH): %i dBm | stored power; radio.config shows the applied one |

## src/main.cpp (1)

| Id    | Line | Old text                           | Why it can go        |
| ----- | ---- | ---------------------------------- | -------------------- |
| L1056 | 39   | The PSRAM is correctly initialized | PSRAM success banner |

## src/net_console.cpp (3)

| Id    | Line | Old text                                             | Why it can go                     |
| ----- | ---- | ---------------------------------------------------- | --------------------------------- |
| L1115 | 235  | [CON ]...s_password:&lt;_**> lng:%i resoBuf:&lt;**_> | password length leftover          |
| L1119 | 426  | [CON ]...HMAC console init.                          | init note; started line follows   |
| L1125 | 542  | [CON ]...accept() fd=%d free=%u                      | accept trace; auth result follows |

## src/nrf52/gateway_service_nrf52.cpp (2)

| Id    | Line | Old text                            | Why it can go                      |
| ----- | ---- | ----------------------------------- | ---------------------------------- |
| L1146 | 96   | LOOP GATEWAY actions UDP received   | loop step chatter, developer trace |
| L1148 | 168  | LOOP GATEWAY last_upd_timer actions | loop step chatter, developer trace |

## src/nrf52/nrf52_functions.cpp (4)

| Id    | Line | Old text                                   | Why it can go                |
| ----- | ---- | ------------------------------------------ | ---------------------------- |
| L1187 | 25   | &lt;F("[INIT]...Auto detecting display:")> | announcement only, no result |
| L1188 | 187  | [DISP]...board init                        | e-paper init step markers    |
| L1189 | 191  | [DISP]...setup Display                     | e-paper init step markers    |
| L1190 | 215  | [DISP]...start                             | e-paper init step markers    |

## src/nrf52/nrf52_main.cpp (33)

| Id    | Line | Old text                                                      | Why it can go                                           |
| ----- | ---- | ------------------------------------------------------------- | ------------------------------------------------------- |
| L1192 | 728  | =====================================                         | banner separators                                       |
| L1202 | 1091 | =====================================                         | banner separators                                       |
| L1203 | 1100 | GPS: trying %lu baud                                          | baud probing chatter; result in gps.module              |
| L1205 | 1152 | Adafruit LPS33 check                                          | check announcement                                      |
| L1208 | 1193 | [INIT]...Adafruit SHTC3 check                                 | check announcement                                      |
| L1211 | 1217 | [INIT]...BLE init                                             | printed after BLE init, ble.state shows it              |
| L1222 | 1433 | =====================================                         | banner separators                                       |
| L1223 | 1448 | [init] ETH FIX-IP init                                        | init announcement, eth lines report outcome             |
| L1224 | 1455 | [init] ETH DHCP init                                          | init announcement, eth lines report outcome             |
| L1225 | 1466 | =====================================                         | banner separators                                       |
| L1227 | 1468 | =====================================                         | banner separators                                       |
| L1228 | 1485 | ==================================                            | banner separators                                       |
| L1230 | 1487 | ==================================                            | banner separators                                       |
| L1261 | 2376 | gKeyNum == 1                                                  | developer leftover gKeyNum == 1                         |
| L1281 | 2497 | Right button pressed                                          | button trace, developer leftover                        |
| L1285 | 2772 | &lt;getTimeString()>                                          | periodic check announcement, DHCP events report results |
| L1286 | 2773 | [MAIN] checkDHCP                                              | periodic check announcement, DHCP events report results |
| L1308 | 3327 | &lt;"">                                                       | empty line                                              |
| L1309 | 3434 | [GPS ]...wait                                                 | UBX handshake chatter                                   |
| L1310 | 3471 | [GPS ]...Sende UBX_MON_VER                                    | UBX handshake chatter                                   |
| L1311 | 3484 | [GPS ]...Sende UBX_SET_GNSS                                   | UBX handshake chatter                                   |
| L1312 | 3552 | [GPS ]...Try to init L76K/UBLOX                               | init announcement                                       |
| L1313 | 3557 | [GPS ]...clear NMEA-Buffer                                    | UBX handshake chatter                                   |
| L1317 | 3592 | [GPS ]>>> $PCAS06,0*1B                                        | GPS command chatter                                     |
| L1318 | 3598 | [GPS ]&lt;&lt;&lt; %s ...                                     | raw reply echo and marker; version under gpsdebug       |
| L1319 | 3599 | check Input                                                   | raw reply echo and marker; version under gpsdebug       |
| L1324 | 3651 | [GPS ]>>> $PCAS04,D,D,9*10                                    | GPS command chatter                                     |
| L1325 | 3655 | [GPS ]>>> $PCAS02,1000*2E                                     | GPS command chatter                                     |
| L1326 | 3659 | [GPS ]>>> $PCAS11,0*1D                                        | GPS command chatter                                     |
| L1327 | 3663 | [GPS ]>>> $PCAS03,1,0,0,0,1,0,0,0,0,0,,,0,0*02                | GPS command chatter                                     |
| L1328 | 3665 | [GPS ]...L76K config finished                                 | GPS command chatter                                     |
| L1329 | 3671 | -----------check GPS-----------                               | GPS check separator                                     |
| L1331 | 3753 | INT: LAT:%lf%c LON:%lf%c ALT:%i (%i-%02i-%02i %02i:%02i:%02i) | position and time repeated from gps.fix                 |

## src/nrf52/nrf_eth.cpp (1)

| Id    | Line | Old text            | Why it can go     |
| ----- | ---- | ------------------- | ----------------- |
| L1368 | 867  | Initialize Ethernet | init announcement |

## src/nrf52/settings_store_nrf52.cpp (3)

| Id    | Line | Old text                                 | Why it can go                                 |
| ----- | ---- | ---------------------------------------- | --------------------------------------------- |
| L1400 | 143  | [SETST];save;encoded;bytes=%ld           | normal save success; test reads none of these |
| L1401 | 168  | [SETST];save;skipped_unchanged;bytes=%ld | normal save success; test reads none of these |
| L1407 | 297  | [SETST];save;ok;bytes=%u                 | normal save success; test reads none of these |

## src/onebutton_functions.cpp (8)

| Id    | Line | Old text                                        | Why it can go                                     |
| ----- | ---- | ----------------------------------------------- | ------------------------------------------------- |
| L1434 | 150  | BUTTON single press last:%i pointer:%i lines:%i | Page pointer developer values                     |
| L1435 | 277  | [WPBROWSE];slot;%d;rank;%d;live;%d              | Page pointer developer values                     |
| L1436 | 355  | &lt;pageTextLong1>                              | Reprints message text already logged at reception |
| L1437 | 364  | &lt;echoUtf8>                                   | Reprints message text already logged at reception |
| L1438 | 366  | &lt;pageTextLong2>                              | Reprints message text already logged at reception |
| L1450 | 596  | [WXB]...weather page opened                     | Weather page open and close trace                 |
| L1451 | 601  | [WXB]...weather page replaced by a new screen   | Weather page open and close trace                 |
| L1452 | 607  | [WXB]...weather page closed                     | Weather page open and close trace                 |

## src/onewire_functions.cpp (14)

| Id    | Line | Old text                         | Why it can go                |
| ----- | ---- | -------------------------------- | ---------------------------- |
| L1469 | 200  | &lt;addr[i]>>4, HEX>             | PrintBytes() is never called |
| L1470 | 201  | &lt;addr[i]&0x0f, HEX>           | PrintBytes() is never called |
| L1471 | 204  | &lt;>                            | PrintBytes() is never called |
| L1474 | 283  | ROM =                            | ROM and scratchpad hex dump  |
| L1475 | 287  | &lt;addr[i], HEX>                | ROM and scratchpad hex dump  |
| L1477 | 302  | &lt;>                            | ROM and scratchpad hex dump  |
| L1482 | 349  | Data =                           | ROM and scratchpad hex dump  |
| L1483 | 350  | &lt;present, HEX>                | ROM and scratchpad hex dump  |
| L1484 | 351  | (empty line)                     | ROM and scratchpad hex dump  |
| L1485 | 360  | &lt;data[i], HEX>                | ROM and scratchpad hex dump  |
| L1486 | 361  | (empty line)                     | ROM and scratchpad hex dump  |
| L1487 | 369  | CRC=                             | ROM and scratchpad hex dump  |
| L1488 | 370  | &lt;OneWire::crc8(data, 8), HEX> | ROM and scratchpad hex dump  |
| L1489 | 371  | &lt;>                            | ROM and scratchpad hex dump  |

## src/phone_commands.cpp (6)

| Id    | Line | Old text                                   | Why it can go                         |
| ----- | ---- | ------------------------------------------ | ------------------------------------- |
| L1500 | 201  | ToPhone Busy Flag ble_busy_flag gesetzt    | busy flag chatter                     |
| L1503 | 292  | ComToPhone Busy Flag ble_busy_flag gesetzt | busy flag chatter                     |
| L1508 | 487  | &lt;>                                      | blank line after hex dump             |
| L1518 | 680  | helper_string:                             | temporary string dump                 |
| L1519 | 681  | &lt;helper_string>                         | temporary string dump                 |
| L1522 | 779  | Text from phone: %s                        | phone text; tx.pkt shows it when sent |

## src/rm_runtime.cpp (1)

| Id    | Line | Old text          | Why it can go                    |
| ----- | ---- | ----------------- | -------------------------------- |
| L1531 | 583  | [RM];init;hwm;%lu | boot counter; rm.sync reports it |

## src/rtc_functions.cpp (1)

| Id    | Line | Old text         | Why it can go                            |
| ----- | ---- | ---------------- | ---------------------------------------- |
| L1554 | 70   | [INIT]...RTC set | Success message, nothing is actually set |

## src/softser_functions.cpp (4)

| Id    | Line | Old text                                    | Why it can go |
| ----- | ---- | ------------------------------------------- | ------------- |
| L1573 | 209  | decode String.............................. | Banner        |
| L1575 | 211  | decode String.............................. | Banner        |
| L1578 | 274  | ------------Buffer filled-----------        | Banner        |
| L1580 | 276  | ------------Buffer filled-----------        | Banner        |

## src/t-deck-pro/bq27220.cpp (8)

| Id    | Line | Old text                                              | Why it can go                                                                |
| ----- | ---- | ----------------------------------------------------- | ---------------------------------------------------------------------------- |
| L1601 | 100  | (%d) Data at 0x%04x(%zu): 0x%08lx!=0x%08lx            | Vendor driver; expected mismatch before provisioning, outcome line covers it |
| L1603 | 129  | (%d) Failed to get operation status, retries left %lu | Vendor driver; per-retry repeat, timeout after loop is reported              |
| L1607 | 194  | (%d) Failed to get operation status, retries left %lu | Vendor driver; per-retry repeat, timeout after loop is reported              |
| L1611 | 238  | (%d) Checking chosen profile                          | Vendor driver; step chatter before each check                                |
| L1614 | 252  | (%d) Checking data memory                             | Vendor driver; step chatter before each check                                |
| L1620 | 301  | Failed to get operation status, retries left %lu      | Vendor driver; per-retry repeat, timeout after loop is reported              |
| L1622 | 311  | (%d) Cycles left: %lu                                 | Vendor driver; success countdown value nobody needs                          |
| L1629 | 401  | Failed to get operation status, retries left %lu      | Vendor driver; per-retry repeat, timeout after loop is reported              |

## src/t-deck-pro/peri_gps.cpp (2)

| Id    | Line | Old text               | Why it can go                              |
| ----- | ---- | ---------------------- | ------------------------------------------ |
| L1635 | 60   | [GPS ] GSV on (VALSET) | Step chatter after successful connect      |
| L1636 | 67   | GPS Task Create...!    | Task start message, GPS lines show it runs |

## src/t-deck-pro/peri_gyroscope.cpp (1)

| Id    | Line | Old text                          | Why it can go                                   |
| ----- | ---- | --------------------------------- | ----------------------------------------------- |
| L1670 | 48   | &lt;bhy.getSensorName(sensor_id)> | Prints sensor name on every magnetometer sample |

## src/t-deck-pro/peri_ltr553.cpp (1)

| Id    | Line | Old text                    | Why it can go                             |
| ----- | ---- | --------------------------- | ----------------------------------------- |
| L1675 | 17   | Init LTR553 Sensor success! | Success message; failure has its own line |

## src/t-deck-pro/tdeck_pro.cpp (14)

| Id    | Line | Old text                           | Why it can go                                  |
| ----- | ---- | ---------------------------------- | ---------------------------------------------- |
| L1676 | 120  | flush_timer_cb:%d, %s              | Developer flush counter on e-paper refresh     |
| L1681 | 261  | getInputCurrentLimit: %d mA        | Echo of fixed charger constants set just above |
| L1682 | 278  | getChargerConstantCurr: %d mA      | Echo of fixed charger constants set just above |
| L1687 | 395  | [%d] Execution error               | Function is never called (unused attribute)    |
| L1688 | 408  | Listing spiffs directory: %s       | Boot listing of flash files, nobody needs it   |
| L1691 | 423  | DIR :                              | Boot listing of flash files, nobody needs it   |
| L1692 | 424  | &lt;file.name()>                   | Boot listing of flash files, nobody needs it   |
| L1693 | 429  | FILE:                              | Boot listing of flash files, nobody needs it   |
| L1694 | 430  | &lt;file.name()>                   | Boot listing of flash files, nobody needs it   |
| L1695 | 431  | \tSIZE:                            | Boot listing of flash files, nobody needs it   |
| L1696 | 432  | &lt;file.size()>                   | Boot listing of flash files, nobody needs it   |
| L1697 | 471  | ------------- I2C -------------    | Banner                                         |
| L1704 | 494  | ------------- SPIFFS ------------- | Banner                                         |
| L1706 | 503  | ------------- PERI -------------   | Banner                                         |

## src/t-deck-pro/ui_deckpro.cpp (3)

| Id    | Line | Old text       | Why it can go                                     |
| ----- | ---- | -------------- | ------------------------------------------------- |
| L1709 | 1802 | NOW SEND:%s/%s | Echo of typed message text; TX path logs the send |
| L1710 | 1829 | %s %i          | Echo of typed message text; TX path logs the send |
| L1715 | 2547 | SAVE SETUP     | Stub function saves nothing                       |

## src/t-deck-pro/ui_deckpro_port.cpp (5)

| Id    | Line | Old text              | Why it can go                                              |
| ----- | ---- | --------------------- | ---------------------------------------------------------- |
| L1716 | 161  | SD Card Size: %lluMB  | SD sizes reprinted on each screen query; boot reports them |
| L1717 | 164  | SD Card Total: %lluMB | SD sizes reprinted on each screen query; boot reports them |
| L1718 | 167  | SD Card Used: %lluMB  | SD sizes reprinted on each screen query; boot reports them |
| L1722 | 469  | info                  | Audio library info chatter                                 |
| L1723 | 469  | &lt;info>             | Audio library info chatter                                 |

## src/t-deck/event_functions.cpp (30)

| Id    | Line | Old text                                                    | Why it can go                                        |
| ----- | ---- | ----------------------------------------------------------- | ---------------------------------------------------- |
| L1724 | 99   | DROPDOWN_APRS:%s                                            | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1725 | 223  | DROPDOWN_MAPSELECT:%s                                       | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1726 | 228  | node_mapselect:%i                                           | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1727 | 250  | node_map:%i strMap:%s isel:%i                               | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1728 | 272  | DROPDOWN_COUNTRY:%s                                         | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1729 | 277  | node_country:%i                                             | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1730 | 297  | node_country:%i strCountry:%s isel:%i                       | Compiled out, DO_DEBUG is 0; dropdown developer dump |
| L1731 | 338  | [TDECK]...btn_event_handler - btn_wifi pressed              | Button trace; the command it runs shows the effect   |
| L1732 | 349  | [TDECK]...btn_event_handler - btn_gps pressed               | Button trace; the command it runs shows the effect   |
| L1733 | 366  | [TDECK]...btn_event_handler - btn_soundon pressed           | Button trace; the command it runs shows the effect   |
| L1734 | 388  | [TDECK]...btn_event_handler - btn_track pressed             | Button trace; the command it runs shows the effect   |
| L1735 | 406  | [TDECK]...btn_event_handler - btn_wifiap pressed            | Button trace; the command it runs shows the effect   |
| L1737 | 430  | [TDECK]...btn_event_handler - btn_webserver pressed         | Button trace; the command it runs shows the effect   |
| L1738 | 446  | [TDECK]...btn_event_handler - btn_mesh pressed              | Button trace; the command it runs shows the effect   |
| L1739 | 462  | [TDECK]...btn_event_handler - btn_noallmsg pressed          | Button trace; the command it runs shows the effect   |
| L1740 | 478  | [TDECK]...btn_event_handler - btn_persist_to_flash pressed  | Button trace; the command it runs shows the effect   |
| L1741 | 488  | [TDECK]...btn_event_handler - btn_persist_to_SD pressed     | Button trace; the command it runs shows the effect   |
| L1742 | 500  | [TDECK]...btn_event_handler - btn_persist_immediate pressed | Button trace; the command it runs shows the effect   |
| L1744 | 576  | [TDECK]...changing call from '%s' to '%s'                   | Change is made by a command that reports it          |
| L1745 | 659  | [TDECK]...changing name from '%s' to '%s'                   | Change is made by a command that reports it          |
| L1746 | 671  | [TDECK]...changing comment from '%s' to '%s'                | Change is made by a command that reports it          |
| L1747 | 683  | [TDECK]...changing SSID from '%s' to '%s'                   | Change is made by a command that reports it          |
| L1748 | 698  | [TDECK]...changing Wifi password                            | Change is made by a command that reports it          |
| L1749 | 791  | Setup Toggled                                               | Developer click traces                               |
| L1750 | 807  | Clicked                                                     | Developer click traces                               |
| L1751 | 809  | &lt;lv_textarea_get_text(text_input)>                       | Echoes typed text, may be private                    |
| L1752 | 857  | Toggled                                                     | Developer click traces                               |
| L1753 | 910  | clear Clicked                                               | Developer click traces                               |
| L1754 | 929  | up Clicked                                                  | Developer click traces                               |
| L1755 | 969  | sendpos Clicked                                             | Developer click traces                               |

## src/t-deck/lv_obj_functions.cpp (19)

| Id    | Line | Old text                                                                | Why it can go                         |
| ----- | ---- | ----------------------------------------------------------------------- | ------------------------------------- |
| L1756 | 528  | [TDECK]...standby_button_event - pressed                                | Button, backlight or sleep step trace |
| L1757 | 552  | [TDECK]...kbl_button_event - pressed                                    | Button, backlight or sleep step trace |
| L1758 | 561  | [TDECK]...tab_kbl: turn on keyboard backlight                           | Button, backlight or sleep step trace |
| L1759 | 569  | [TDECK]...tab_kbl: turn off keyboard backlight                          | Button, backlight or sleep step trace |
| L1760 | 2235 | [ MAP ]...check add call: %s                                            | Per-station map point developer trace |
| L1761 | 2316 | [ MAP ]...%-10.10s point:%2i node_lat:%.4lf node_lon:%.4lf &lt;%3i/%3i) | Per-station map point developer trace |
| L1765 | 2617 | [TDECK]...tft_on: called                                                | Button, backlight or sleep step trace |
| L1767 | 2635 | [TDECK]...tft_on: Timer updated to %lu                                  | Timer value developer trace           |
| L1768 | 2659 | [TDECK]...tft_off: sending sleep commands                               | Button, backlight or sleep step trace |
| L1770 | 2670 | [TDECK]...tft_off: turn off keyboard backlight                          | Button, backlight or sleep step trace |
| L1773 | 3349 | [TDECK]...Not persisting to SD                                          | Says a disabled feature is disabled   |
| L1774 | 4183 | [TDECK]...not persisting to flash                                       | Says a disabled feature is disabled   |
| L1779 | 4546 | [ MAP ]...add position point call:%s                                    | Per-position developer trace          |
| L1780 | 4624 | [TDECK]...POS not persisting to SD                                      | Says a disabled feature is disabled   |
| L1781 | 4635 | [TDECK]...POS persisting to SD                                          | Periodic success of position save     |
| L1782 | 4739 | [TDECK]...POS not persisting from SD                                    | Says a disabled feature is disabled   |
| L1784 | 4845 | [POSVIEW]...pos_next_push:%i                                            | Table row bookkeeping developer trace |
| L1785 | 4852 | [POSVIEW]...moving row %i to %i (%s)                                    | Table row bookkeeping developer trace |
| L1786 | 5026 | [TDECK]...msg_focus_and_alert: Called                                   | Table row bookkeeping developer trace |

## src/t-deck/tdeck_helpers.cpp (5)

| Id    | Line | Old text                                           | Why it can go         |
| ----- | ---- | -------------------------------------------------- | --------------------- |
| L1833 | 226  | [TDECK]...setBrightness: %d (current: %d)          | Brightness step trace |
| L1834 | 241  | [TDECK]...setBrightness: Turning OFF               | Brightness step trace |
| L1835 | 259  | [TDECK]...setBrightness: Waking up from 0          | Brightness step trace |
| L1836 | 271  | [TDECK]...setBrightness: Initializing TFT (Wakeup) | Brightness step trace |
| L1837 | 293  | [TDECK]...setBrightness: Syncing KBL to %d         | Brightness step trace |

## src/t-deck/tdeck_main.cpp (24)

| Id    | Line | Old text                                                               | Why it can go                                          |
| ----- | ---- | ---------------------------------------------------------------------- | ------------------------------------------------------ |
| L1842 | 140  | [INIT]...initTDeck                                                     | Init step banner                                       |
| L1843 | 218  | [INIT]...TFT: OK                                                       | Library gives no failure signal, always OK             |
| L1844 | 241  | [INIT]...touch: %s after %d attempts                                   | Repeats touch, sd, kb fields of the boot summary       |
| L1848 | 273  | [INIT]...Touch:                                                        | Repeats touch, sd, kb fields of the boot summary       |
| L1849 | 274  | &lt;bTouchDected == true ? "OK" : "ERROR">                             | Repeats touch, sd, kb fields of the boot summary       |
| L1850 | 279  | [INIT]...SDCard:                                                       | Repeats touch, sd, kb fields of the boot summary       |
| L1851 | 280  | &lt;bSDDected == true ? "OK" : "ERROR">                                | Repeats touch, sd, kb fields of the boot summary       |
| L1852 | 292  | [INIT]...Keyboard:                                                     | Repeats touch, sd, kb fields of the boot summary       |
| L1853 | 293  | &lt;kbDected == true ? "OK" : "ERROR">                                 | Repeats touch, sd, kb fields of the boot summary       |
| L1856 | 341  | [BOOT];audio;queued;%s                                                 | Only says queued; parser accepts file, cw or none      |
| L1868 | 445  | I2C device found at address 0x                                         | scanDevices() is never called                          |
| L1869 | 448  | 0                                                                      | scanDevices() is never called                          |
| L1870 | 450  | &lt;addr, HEX>                                                         | scanDevices() is never called                          |
| L1871 | 451  | !                                                                      | scanDevices() is never called                          |
| L1872 | 455  | Unknow error at address 0x                                             | scanDevices() is never called                          |
| L1873 | 458  | 0                                                                      | scanDevices() is never called                          |
| L1874 | 460  | &lt;addr, HEX>                                                         | scanDevices() is never called                          |
| L1875 | 466  | No I2C devices found                                                   | scanDevices() is never called                          |
| L1880 | 503  | &lt;LVGL_Arduino>                                                      | Library version banner                                 |
| L1881 | 504  | [INIT]...using LVGL_Arduino_Display_LIB                                | Library version banner                                 |
| L1883 | 572  | [INIT]...Keyboard registered                                           | Success message                                        |
| L1885 | 609  | [BUS];sd_cs;%d;lora_cs;%d;tft_cs;%d;tft_dc;%d;spi2_clock;%08lx;spi2_us | Finished flush-loss experiment trace; no tool reads it |
| L1889 | 680  | [FLUSH];ms;%lu;area;%d;%d;%d;%d;px;%lu;sleeping;%d;bl;%u;crc;%08lx;crc | Finished flush-loss experiment trace; no tool reads it |
| L1904 | 1217 | [KBD];rawprobe;%02x %02x %02x %02x %02x;key;%02x;support;%d            | Raw keyboard probe frame, feature is proven            |

## src/t-deck/tdeck_sdmap.cpp (2)

| Id    | Line | Old text                                              | Why it can go                            |
| ----- | ---- | ----------------------------------------------------- | ---------------------------------------- |
| L1916 | 298  | [ SDMAP ]...kein gespeicherter Kartenzustand (NVS %s) | Normal on first boot, nothing stored     |
| L1918 | 317  | [ SDMAP ]...Kartenzustand geladen: zoom %d            | Zoom value repeats in the map build line |

## src/t5-epaper/nvs_param.cpp (3)

| Id    | Line | Old text        | Why it can go                               |
| ----- | ---- | --------------- | ------------------------------------------- |
| L1932 | 25   | nvsInit         | Vendor demo defaults on first boot, T5 only |
| L1933 | 52   | blacklight = %d | Vendor demo defaults on first boot, T5 only |
| L1934 | 53   | eps_vcom = %d   | Vendor demo defaults on first boot, T5 only |

## src/t5-epaper/peri_gps.cpp (1)

| Id    | Line | Old text            | Why it can go                              |
| ----- | ---- | ------------------- | ------------------------------------------ |
| L1936 | 61   | GPS Task Create...! | Task start message, GPS lines show it runs |

## src/t5-epaper/peri_lora.cpp (9)

| Id    | Line | Old text                                     | Why it can go                |
| ----- | ---- | -------------------------------------------- | ---------------------------- |
| L1970 | 51   | &lt;F("[SX1262] Initializing ... ")>         | Init step or success message |
| L1971 | 55   | &lt;F("success!")>                           | Init step or success message |
| L1985 | 164  | &lt;F("All settings succesfully changed!")>  | Init step or success message |
| L1986 | 180  | &lt;F("[SX1262] recv task start ... ")>      | Init step or success message |
| L1987 | 194  | &lt;F("[LORA] Sending first packet ... ")>   | T5 LoRa test screen chatter  |
| L1988 | 199  | &lt;F("[LORA] Starting to listen ... ")>     | T5 LoRa test screen chatter  |
| L1989 | 202  | &lt;F("success!")>                           | T5 LoRa test screen chatter  |
| L1992 | 262  | &lt;F("transmission finished!")>             | T5 LoRa test screen chatter  |
| L1995 | 269  | &lt;F("[Lora] Sending another packet ... ")> | T5 LoRa test screen chatter  |

## src/t5-epaper/t5epaper_main.cpp (4)

| Id    | Line | Old text                      | Why it can go                                  |
| ----- | ---- | ----------------------------- | ---------------------------------------------- |
| L2000 | 327  | Init GT911 Sensor success!    | Success message; failure has its own line      |
| L2001 | 331  | Home button pressed!          | Button press trace                             |
| L2003 | 506  | getInputCurrentLimit: %d mA   | Echo of fixed charger constants set just above |
| L2004 | 523  | getChargerConstantCurr: %d mA | Echo of fixed charger constants set just above |

## src/t5-epaper/ui.cpp (6)

| Id    | Line | Old text                                         | Why it can go                                      |
| ----- | ---- | ------------------------------------------------ | -------------------------------------------------- |
| L2012 | 327  | [gesture] curr=%d, sum=%d, dir=%d                | Gesture developer trace                            |
| L2013 | 1881 | WiFi is connected do not need to configure WiFi. | Screen shows it or another line repeats it         |
| L2015 | 1892 | return smart Config has Start;                   | Screen shows it or another line repeats it         |
| L2018 | 1910 | Connect timeout!                                 | Same moment as the Time Out line                   |
| L2020 | 1927 | WiFi has connected!                              | Screen shows it or another line repeats it         |
| L2022 | 1929 | PSW:%s\r                                         | prints a stored secret; must not appear in any log |

## src/t5-epaper/ui_port.cpp (3)

| Id    | Line | Old text              | Why it can go                                              |
| ----- | ---- | --------------------- | ---------------------------------------------------------- |
| L2024 | 193  | SD Card Size: %lluMB  | SD sizes reprinted on each screen query; boot reports them |
| L2025 | 196  | SD Card Total: %lluMB | SD sizes reprinted on each screen query; boot reports them |
| L2026 | 199  | SD Card Used: %lluMB  | SD sizes reprinted on each screen query; boot reports them |

## src/tft_display_functions.cpp (1)

| Id    | Line | Old text                              | Why it can go         |
| ----- | ---- | ------------------------------------- | --------------------- |
| L2051 | 57   | [TFT];sprite;free;%u;free;%lu;blk;%lu | sprite free heap note |

## src/tinyxml_functions.cpp (24)

| Id    | Line | Old text                                       | Why it can go                                  |
| ----- | ---- | ---------------------------------------------- | ---------------------------------------------- |
| L2053 | 102  | decodeTinyXML started....                      | started note                                   |
| L2055 | 127  | Station...%s                                   | step-by-step XML walk; result kept in ext.tele |
| L2056 | 130  | Station Name...%s                              | step-by-step XML walk; result kept in ext.tele |
| L2057 | 133  | Station timezone...%s                          | step-by-step XML walk; result kept in ext.tele |
| L2058 | 135  | while ChannelData:                             | step-by-step XML walk; result kept in ext.tele |
| L2059 | 139  | &lt;station->ChildElementCount("ChannelData")> | step-by-step XML walk; result kept in ext.tele |
| L2060 | 146  | (empty line)                                   | step-by-step XML walk; result kept in ext.tele |
| L2061 | 162  | &lt;strChannelId>                              | step-by-step XML walk; result kept in ext.tele |
| L2062 | 163  | (empty line)                                   | step-by-step XML walk; result kept in ext.tele |
| L2063 | 164  | &lt;channel->Attribute("name")>                | step-by-step XML walk; result kept in ext.tele |
| L2064 | 165  | (empty line)                                   | step-by-step XML walk; result kept in ext.tele |
| L2065 | 172  | &lt;channel->Attribute("unit")>                | step-by-step XML walk; result kept in ext.tele |
| L2066 | 176  | while values:                                  | step-by-step XML walk; result kept in ext.tele |
| L2067 | 179  | &lt;channel->ChildElementCount("Values")>      | step-by-step XML walk; result kept in ext.tele |
| L2068 | 187  | while VT:                                      | step-by-step XML walk; result kept in ext.tele |
| L2069 | 190  | &lt;values->ChildElementCount("VT")>           | step-by-step XML walk; result kept in ext.tele |
| L2070 | 199  | VAL:                                           | step-by-step XML walk; result kept in ext.tele |
| L2071 | 200  | &lt;vt->Attribute("t")>                        | step-by-step XML walk; result kept in ext.tele |
| L2072 | 201  | (empty line)                                   | step-by-step XML walk; result kept in ext.tele |
| L2074 | 228  | &lt;val>                                       | step-by-step XML walk; result kept in ext.tele |
| L2075 | 241  | next Values                                    | step-by-step XML walk; result kept in ext.tele |
| L2076 | 247  | next ChannelData                               | step-by-step XML walk; result kept in ext.tele |
| L2077 | 252  | next StationData                               | step-by-step XML walk; result kept in ext.tele |
| L2078 | 257  | next StationDataList                           | step-by-step XML walk; result kept in ext.tele |

## src/udp_frame.cpp (8)

| Id    | Line | Old text                               | Why it can go                              |
| ----- | ---- | -------------------------------------- | ------------------------------------------ |
| L2102 | 315  | &lt;"">                                | empty line                                 |
| L2109 | 603  | OWN-TX-CHECK-UDP msg_id:%08X check:%i  | lookup trace; gw.pkt res shows the outcome |
| L2113 | 659  | RX-UDP addBLEOutBuffer                 | internal hand-off to phone queue           |
| L2114 | 687  | &lt;getTimeString()>                   | time prefix piece                          |
| L2120 | 734  | [CONF] lat received (not applied): %ld | values received but deliberately unused    |
| L2121 | 736  | [CONF] lon received (not applied): %ld | values received but deliberately unused    |
| L2122 | 738  | [CONF] alt received (not applied): %ld | values received but deliberately unused    |
| L2125 | 776  | &lt;getTimeString()>                   | time prefix piece                          |

## src/udp_functions.cpp (11)

| Id    | Line | Old text                                         | Why it can go                                    |
| ----- | ---- | ------------------------------------------------ | ------------------------------------------------ |
| L2146 | 547  | [WIFI];policy;driver_default                     | says nothing was changed                         |
| L2152 | 714  | [NET] Ethernet mode                              | ethernet mode is a setting, printed on each call |
| L2154 | 734  | [WIFI]...meshcom_settings.node_hasIPaddress=true | variable dumps                                   |
| L2155 | 753  | [WIFI]...bWIFIAP=true                            | variable dumps                                   |
| L2157 | 775  | [WIFI]...bWIFIAP=false                           | variable dumps                                   |
| L2159 | 785  | [WIFI]...WiFi full radio reset                   | reset step; scan and join lines follow           |
| L2162 | 860  | &lt;"">                                          | blank line and progress dots                     |
| L2164 | 883  | s                                                | blank line and progress dots                     |
| L2167 | 899  | .                                                | blank line and progress dots                     |
| L2175 | 1178 | [WIFI];probe;armed;ms;%lu                        | probe armed note; failures are logged            |
| L2179 | 1210 | %s [WIFI]..WiFi connected                        | repeats "still connected"                        |

## src/ui_common/gps_protocol.cpp (7)

| Id    | Line | Old text                       | Why it can go                                        |
| ----- | ---- | ------------------------------ | ---------------------------------------------------- |
| L2206 | 90   | Try to init L76K . Wait stop . | Progress dots of module probe                        |
| L2207 | 92   | .                              | Progress dots of module probe                        |
| L2209 | 99   | &lt;>                          | Progress dots of module probe                        |
| L2212 | 147  | Get ack successes!             | UBX acknowledge chatter; connect failure is reported |
| L2213 | 151  | Get ack successes!             | UBX acknowledge chatter; connect failure is reported |
| L2214 | 155  | Get ack successes!             | UBX acknowledge chatter; connect failure is reported |
| L2215 | 162  | Get ack successes!             | UBX acknowledge chatter; connect failure is reported |

## src/via_functions.cpp (6)

| Id    | Line | Old text                                                           | Why it can go                                       |
| ----- | ---- | ------------------------------------------------------------------ | --------------------------------------------------- |
| L2216 | 92   | [MESH]...&lt;%s>...Payload&lt;%s>                                  | mesh decision trace; relay.queue res states outcome |
| L2217 | 98   | [MESH]...ping received, return MESH=false                          | mesh decision trace; relay.queue res states outcome |
| L2218 | 106  | [MESH]...own call detected, return MESH=false                      | mesh decision trace; relay.queue res states outcome |
| L2219 | 115  | %s MESH : &lt;no via info>return MESH=%s                           | relay.queue states outcome; MCProxy treats as noise |
| L2220 | 124  | [MESH]...&lt;with via info no match>...return MESH=false           | mesh decision trace; relay.queue res states outcome |
| L2221 | 129  | %s MESH : &lt;with via info and match own-call>...return MESH=true | relay.queue states outcome                          |

## src/web_functions/web_functions.cpp (13)

| Id    | Line | Old text                                                               | Why it can go                  |
| ----- | ---- | ---------------------------------------------------------------------- | ------------------------------ |
| L2231 | 167  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2233 | 180  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2234 | 181  | [Web]...mDNS responder started                                         | mDNS success                   |
| L2235 | 205  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2237 | 229  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2244 | 849  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2246 | 856  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2249 | 908  | &lt;getTimeString()>                                                   | time prefix piece              |
| L2250 | 911  | WEBServer no session IP:&lt;%s> show LOGIN                             | login page shown to a visitor  |
| L2253 | 1108 | &lt;"">                                                                | blank line                     |
| L2254 | 2599 | phoneRing frames:%u unread:%u                                          | phone buffer and message dumps |
| L2255 | 2609 | frame len:%u [0]:%02X                                                  | phone buffer and message dumps |
| L2256 | 2648 | aprsmsg.msg_source_call:%s, aprsmsg.msg_gateway_call:%s, aprsmsg.msg_d | phone buffer and message dumps |
