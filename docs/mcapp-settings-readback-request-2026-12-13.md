# McApp request: read-back of node settings over BLE / App Link (2026-12-13)

**To:** firmware coding agent. **From:** McApp / webapp side.
**Firmware surveyed:** branch `fork-dev`, commit `a97a5689 feat(alt): shared altitude/QNH building block (ALT-QNH wave 6a)`.
**Line numbers** are from the working tree of 2026-12-13, which carries uncommitted ALT-QNH edits in `command_functions.cpp`, `meshcom_settings.h` and `loop_functions.cpp`; if a line drifts, find it by the symbol or command name next to it.
**Webapp surveyed:** `/Users/martinwerner/WebDev/webapp` (cards in `src/components/bluetooth/node-settings/`). McApp backend (`ble_service`) passes registers through unchanged, nothing to fix there.

## 1. Purpose

McApp's Node Admin page wants every node setting shown with its current value. A setting without read-back is shown as an On/Off switch or an empty input with a "sent" marker, and the operator cannot tell what the node actually holds.
This document lists, per setting, what the firmware already reports to a phone (register frame `D{...}` with a `TYP`, or a command reply back over BLE / App Link), and requests the missing read-back.

Legend: `cf` = `src/command_functions.cpp`, `ms` = `src/meshcom_settings.h`, `lf` = `src/loop_functions.cpp`. "Serial only" means the reply goes through `printfdeb()`/`printdeb()` (serial and net console, `src/printfdeb_functions.cpp`) or `Serial.printf()` and no `if(ble)` branch exists. Webapp paths are relative to `/Users/martinwerner/WebDev/webapp/src/components/bluetooth/` unless they start with `utils/`.
Method: every register builder was read (`cf:318-330` AL, `cf:9000-10115` the rest), a key counts as readable only when it is emitted by a builder that `sendBleJsonRegister()` sends to the phone (not `--info` serial text, not the web UI).

## 2. Findings per setting

54 settings checked: **22 readable today and used by the webapp, 0 readable but ignored, 32 not readable.** Details:

### 2.1 NodeRadioAdvancedCard

| Setting               | Firmware variable (file:line)                                                                  | Readable today?                                                                               | Webapp reads it?                                                                                        | Request                  |
| --------------------- | ---------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------- | ------------------------ |
| Relay noise on/off    | `node_relaynoise` (`ms:193`, default true); set `cf:5264`, `cf:5272`                           | no. Reply is `printdeb` (serial only); the state is only in serial `--info` (`cf:9437-9439`). | n/a (`NodeRadioAdvancedCard.vue:167` says "does not report")                                            | R1 `SN3.RNOISE`          |
| Boosted RX gain       | `bBOOSTEDGAIN` (`lf:521`); set `cf:4435`, `cf:4456` (both set `bInfo`, so `I` is re-sent)      | yes: `I.BOOST` (`cf:9255`)                                                                    | tile yes (`utils/bleToggleActions/baseToggles.ts:73-76`); the advanced card only tests presence (`:57`) | none firmware; webapp W1 |
| Frequency, BW, SF, CR | `node_freq`, `node_bw`, `node_sf`, `node_cr` (normalised in `sendNodeSetting`, `cf:9916-9946`) | yes: `SN.MQRG`, `SN.MBW`, `SN.MSF`, `SN.MCR` (`cf:9964-9967`)                                 | yes (`NodeRadioAdvancedCard.vue:51-54`, `NodeRadioCard.vue`)                                            | none                     |

The `Boost Gain` tile is driven by `I.BOOST` (`utils/bleToggleActions/baseToggles.ts:75`).

### 2.2 NodeAprsWeatherCard (ESP32)

| Setting         | Firmware variable (file:line)                                             | Readable today?                                                                              | Webapp reads it?                                | Request      |
| --------------- | ------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------- | ----------------------------------------------- | ------------ |
| Reports on/off  | `bAPRSWX` (`lf:457`) / `node_aprswx` (`ms:254`); toggle rows `cf:857-858` | no. `TG_DIRTY_NODE` re-sends SN/SN1/SN2, none carries it; refusal text `printfdeb` `cf:1421` | no key exists (`NodeAprsWeatherCard.vue:21,97`) | R4 `AW.ON`   |
| Interval (min)  | `node_aprswxint` (`ms:255`); set `cf:3407`                                | no (`printfdeb` in the rung)                                                                 | n/a                                             | R4 `AW.INT`  |
| WX call         | `node_aprswxcall` (`ms:256`); set `cf:3426`                               | no (`printfdeb`, e.g. `cf:3445-3459`)                                                        | n/a                                             | R4 `AW.CALL` |
| Server          | `node_aprsisserver` (`ms:257`); set `cf:3470`                             | no                                                                                           | n/a                                             | R4 `AW.SRV`  |
| Port            | `node_aprsisport` (`ms:258`); set `cf:3490`                               | no                                                                                           | n/a                                             | R4 `AW.PORT` |
| Passcode is-set | `node_aprsispass` (`ms:259`); set `cf:3509`; value never printed (`***`)  | no                                                                                           | n/a                                             | R4 `AW.PSET` |

The bare `--aprswx` status (`cf:3360-3368`) prints all of this, with the passcode as `***`, on serial only.

### 2.3 NodeBeeperCard (ESP32, T114)

| Setting           | Firmware variable (file:line)                           | Readable today?                                                                                       | Webapp reads it?                                                              | Request      |
| ----------------- | ------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------- | ------------ |
| Beeper on/off     | `node_beep` (`ms:181`); set `cf:5283`, `cf:5298`        | yes: `SN2.BEEP` (`cf:10051`), T114 also `SN1.BEEP` (`cf:10007`); the setters call `sendNodeSetting()` | yes (`NodeBeeperCard.vue:27-31`, `utils/bleToggleActions/phoneToggles.ts:50`) | none         |
| Pin               | `node_beep_pin` (`ms:268`); set `cf:5310`               | no (`printfdeb`); serial `--info` only (`cf:9426-9429`)                                               | n/a (`NodeBeeperCard.vue:33,90`)                                              | R6 `BP.PIN`  |
| LED pin           | `node_beep_led` (`ms:269`); set `cf:5337`               | no                                                                                                    | n/a                                                                           | R6 `BP.LED`  |
| Polarity high/low | `node_beep_pol` (`ms:270`); set `cf:5364`               | no                                                                                                    | n/a                                                                           | R6 `BP.POL`  |
| Alarm on/off      | `node_beep_alarm` (`ms:183`); set `cf:5388`, `cf:5396`  | no (`printdeb`)                                                                                       | n/a                                                                           | R6 `BP.ALM`  |
| Alarm time (s)    | `node_beep_time` (`ms:184`); set `cf:5405`              | no                                                                                                    | n/a                                                                           | R6 `BP.TIME` |
| Emergency group   | `node_beep_emgrp` (`ms:185`); set `cf:5424`             | no                                                                                                    | n/a                                                                           | R6 `BP.EMG`  |
| Tone (Hz, ms)     | none: `--beeptest <Hz> [ms]` (`cf:5459`) plays one tone | not a stored setting, nothing to read back                                                            | n/a                                                                           | none         |

The bare `--beep` (`cf:5471`) prints on/alarm/time/emgrp on serial only.

### 2.4 NodePowerCard

| Setting              | Firmware variable (file:line)                                                   | Readable today?                                              | Webapp reads it?                 | Request        |
| -------------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------ | -------------------------------- | -------------- |
| Max voltage          | `node_maxv` (`ms:94`); set `cf:1667` (sets `bInfo`, `I` re-sent)                | yes: `I.MAXV` (`cf:9243`)                                    | yes (`NodePowerCard.vue:38,104`) | none           |
| Sleep on low battery | `node_lowbattsleep` (`ms:266`); set `cf:3172` (only `BAT_UVLO_SUPPORT` + ESP32) | no (`printfdeb` `cf:3188`); serial `--info` only (`cf:9442`) | n/a (`NodePowerCard.vue:43,153`) | R1 `SN3.LBSLP` |

### 2.5 NodeRemoteMgmtCard

| Setting                | Firmware variable (file:line)                                                            | Readable today?                                                                                                      | Webapp reads it?                                                             | Request                     |
| ---------------------- | ---------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------- | --------------------------- |
| Remote mgmt on/off     | `node_rm` (`ms:224`); set `cf:6614` (reply `Serial.printf("[RM];..")` `cf:6634`)         | no (serial only)                                                                                                     | n/a (`NodeRemoteMgmtCard.vue:171`)                                           | R1 `SN3.RM`                 |
| Strict security        | `node_rmstrict` (`ms:226`); set `cf:6657` (reply `cf:6677`)                              | no (serial only)                                                                                                     | n/a                                                                          | R1 `SN3.RMSTR`              |
| Block list (blockcall) | `s_csv` (`src/blocked_calls.cpp:36`, up to 16 calls of 9 chars); set/show `cf:6285-6313` | no (reply `Serial.printf("[BLOCK];list;..")` `cf:6310`, serial only)                                                 | n/a (`NodeRemoteMgmtCard.vue:209` "write-only")                              | R9 `BL.LIST`                |
| Node password is-set   | `node_passwd` (`ms:123`); set `cf:4777`                                                  | only on `HAS_APPLINK` boards: `AL.PW` (`cf:326`), `SW.ALPW` (`cf:9830`). Not on T114, T-Echo, RAK4631 without W5100S | yes (`NodeRemoteMgmtCard.vue:43`, via `AL.PW ?? SW.ALPW`; unknown elsewhere) | R1 `SN3.NPSET` (all boards) |

### 2.6 NodeStoreNodeCard and BtAdvancedActions (store node mode, store notice), ENABLE_MSGSTORE boards

| Setting                 | Firmware variable (file:line)                                                               | Readable today?                                                              | Webapp reads it?                                                   | Request       |
| ----------------------- | ------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------- | ------------------------------------------------------------------ | ------------- |
| Mode off/own/list/heard | `s_mode` (`src/msgstore.cpp:33`, `msgstoreMode()` `:288`); set `cf:6456-6477`               | no. `storePrintState()` (`cf:557-562`) is `Serial.printf("[STORE];mode;..")` | n/a (`NodeStoreNodeCard.vue:18,87`, `BtAdvancedActions.vue:46-70`) | R7 `ST.MODE`  |
| Call list               | `s_list` (`src/msgstore.cpp:36`, `msgstoreListCsv()` `:291`, up to 16 calls); set `cf:6325` | no (`Serial.printf("[STORE];list;..")` `cf:6376`, `cf:6383`)                 | n/a                                                                | R8 `STL.LIST` |
| Hold time (h)           | `s_hold_h` (`src/msgstore.cpp:35`, `:290`); set `cf:6388`                                   | no (`storePrintState`)                                                       | n/a                                                                | R7 `ST.TIME`  |
| Slots                   | `s_slots` (`src/msgstore.cpp:34`, `:289`); set `cf:6421`                                    | no (`storePrintState`)                                                       | n/a                                                                | R7 `ST.SLOTS` |
| Store notice            | `s_notice_on` (`src/msgstore.cpp:37`, `msgstoreNotice()` `:1035`); set `cf:6484`            | no (`Serial.printf("[STORE];notice;..")` `cf:6504`, `cf:6511`)               | n/a                                                                | R7 `ST.NOTE`  |

Serial `--info` also prints the line (`cf:9497-9499`); that is not a phone path.

### 2.7 NodeFirmwareUpdateCard (ESP32)

| Setting                | Firmware variable (file:line)                                                                            | Readable today?                                                                      | Webapp reads it?                         | Request       |
| ---------------------- | -------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------ | ---------------------------------------- | ------------- |
| Automatic updates mode | `node_autoupd` (`ms:229`); set `cf:6701` (reply `Serial.printf("[AU];mode;..")` `cf:6748`)               | no (serial only). Values are `notify` and `auto`; `off` was removed (`cf:6709-6714`) | n/a (`NodeFirmwareUpdateCard.vue:34,79`) | R5 `AU.MODE`  |
| Delay days (0-7)       | `node_audelay` (`ms:235`); set by `auSchedCommand` (`cf:993-1043`), printed by `auSchedPrint` (`cf:956`) | no (serial only)                                                                     | n/a                                      | R5 `AU.DELAY` |
| Check day              | `node_auday` (`ms:236`); same rung                                                                       | no                                                                                   | n/a                                      | R5 `AU.DAY`   |
| Check time             | `node_autime` (`ms:237`, minute of day); same rung                                                       | no                                                                                   | n/a                                      | R5 `AU.TIME`  |
| Channel prod/dev       | `node_updchan` (`ms:231`); set `cf:6765` (reply `cf:6790`)                                               | no (serial only)                                                                     | n/a                                      | R5 `AU.CHAN`  |

### 2.8 NodeWindUvPowerSensorCard

| Setting                  | Firmware variable (file:line)                                                      | Readable today?                                                                          | Webapp reads it?                          | Request        |
| ------------------------ | ---------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------- | ----------------------------------------- | -------------- |
| Wind pin                 | `node_wind_pin` (`ms:250`); set `cf:3283`                                          | yes: `S1.WINDP` (`cf:9796`)                                                              | yes (`NodeWindUvPowerSensorCard.vue:44`)  | none           |
| Wind calibration         | `node_wind_cal` (`ms:251`); set `cf:3328`                                          | yes: `S1.WINDC` (`cf:9797`)                                                              | yes (`NodeWindUvPowerSensorCard.vue:47`)  | none           |
| 1-Wire GPIO              | `node_owgpio` (`ms:104`); set `cf:3644`                                            | yes: `SE.OWPIN` (`cf:9762`)                                                              | yes (`NodeWindUvPowerSensorCard.vue:60`)  | none           |
| DHT type (11/22)         | `node_dht_type` (`ms:105`); set `cf:3693` (sets `bSensSetting`, SE and S1 re-sent) | no: neither SE nor S1 carries it; reply `printfdeb` `cf:3714`; serial `--info` `cf:9124` | n/a (`NodeWindUvPowerSensorCard.vue:169`) | R1 `SN3.DHT`   |
| Swap temperature sensors | `node_temp_swap` (`ms:106`); set `cf:3581` (sets `bSensSetting`)                   | no: same; `printfdeb` `cf:3591`; serial `--info` `cf:9130`                               | n/a                                       | R1 `SN3.TSWAP` |

### 2.9 NodeNetworkCredentialsCard, NodeWifiCard, NodeApplinkCard

| Setting                        | Firmware variable (file:line)                                                                 | Readable today?                                                                                        | Webapp reads it?                                                     | Request         |
| ------------------------------ | --------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ | -------------------------------------------------------------------- | --------------- |
| Access point on/off            | `bWIFIAP` (`lf:508`); set `cf:5700`, `cf:5726`                                                | yes: `SW.AP` (`cf:9824`)                                                                               | yes (`NodeWifiCard.vue:52`; the credentials card shows buttons only) | none; webapp W2 |
| Own IP / GW / mask / DNS / NTP | `node_ownip`, `node_owngw`, `node_ownms`, `node_owndns`, `node_ownntp` (`ms:127-129,163,166`) | yes: `S2.OWNIP`, `OWNGW`, `OWNMS`, `OWNDNS`, `OWNNTP` (`cf:9838-9842`)                                 | yes (`NodeWifiCard.vue:53-57`)                                       | none            |
| Gateway server                 | `node_gwsrv` (`ms:156`)                                                                       | yes: `SN2.GWS` (`cf:10034`), `SN.GWS` (`cf:9977`)                                                      | yes (`NodeNetworkCredentialsCard.vue:53`, `SN2.GWS ?? SN.GWS`)       | none            |
| WiFi password is-set           | `node_pwd` (`ms:136`); set `cf:5615`                                                          | no: `swdoc["PW"]` is commented out on purpose (`cf:9814`, `cf:9820`); serial `--info` prints it masked | n/a (`NodeNetworkCredentialsCard.vue:113` "never reports")           | R2 `SW.WPSET`   |
| App Link on/off                | `bAPPLINK`; `--applink` (`cf:4047-4102`)                                                      | yes: `AL.ON` (`cf:323`), `SW.AL` (`cf:9829`); `AL` is sent on `--applink [on/off]` only                | yes (`NodeApplinkCard.vue:56`, `NodeWifiCard.vue:59`)                | none            |
| App Link debug on/off          | `bAPPLINKDEBUG` (`lf:939`, runtime only, never in flash); toggle rows `cf:790-791`            | no. `TG_BLE_ECHO` only echoes the command text back (`cf:790-791`), no value                           | n/a                                                                  | R3 `AL.DBG`     |
| Web GUI password is-set        | `node_webpwd` (`ms:131`); set `cf:4140`                                                       | yes: `SN1.WSPWD` (`cf:9999`) carries the value itself (deliberate, `src/mask_secret.h:14-16`)          | yes (`NodeWifiCard.vue:71`, via `secretState`)                       | none            |
| App Link password is-set       | `node_passwd` (`ms:123`)                                                                      | yes: `AL.PW` (`cf:326`), `SW.ALPW` (`cf:9830`), `HAS_APPLINK` boards (where App Link exists)           | yes (`NodeApplinkCard.vue:47`, `NodeWifiCard.vue:70`)                | none            |

### 2.10 NodeViaCard, NodeGpsCard

| Setting               | Firmware variable (file:line)                                                                                        | Readable today?                                                                                                                                                   | Webapp reads it?                                                           | Request          |
| --------------------- | -------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------- | ---------------- |
| Via on/off (and path) | `bVIA`, `node_via` (`ms:174`); toggle rows (`--via on/off`) answer with SN+SN1                                       | yes: `SN1.VIA` (`cf:9997`), `SN1.VIACALL` (`cf:9998`)                                                                                                             | yes (`NodeViaCard.vue` SN1 watcher)                                        | none             |
| GPS beacon interval   | `node_postime` (`ms:122`); set `cf:1700` (answer is `addBLECommandBack(msg_text)`, an echo of the command, no value) | the stored setting: no. `G.RATE` (`cf:9898`) is `posinfo_interval`, the CURRENT interval, which smart beaconing overwrites (`src/esp32/esp32_main.cpp:5439-5445`) | `G.RATE` yes (`NodeGpsCard.vue:107`), deliberately not used as the setting | R1 `SN3.POSTIME` |

### 2.11 Other "not reported" notes in the webapp

`grep -rn "not report\|write-only\|Write-only\|serial console" src/components/bluetooth` found no control beyond the rows above. `--ina226 tx` (`BtQuickActions.vue:91` comment) is stale: `S1.226TX` has been sent since EXTUDP-STATUS-01 (`cf:9783`) and the webapp reads it (`NodeSensorCard.vue:46-47`).

## 3. Requests, grouped by register

### 3.0 Rules for every request below

- A key is **absent** when the build lacks the feature (same `#if` as its setter rung); it is never emitted with a default. The webapp treats an absent key as "unknown", so old firmware keeps working unchanged.
- Secrets only as is-set booleans. Names avoid the EXTUDP secret filter substrings (`src/ext_reg.h:~115-135`: `PW`, `PASS`, `KEY`, `SECRET`, `TOKEN`, `AUTH`, `HMAC`, `CRED`, `BPIN`, suffix `CODE`), otherwise EXTUDP strips them; all proposed names pass.
- Booleans are JSON `true`/`false` (like `SN`), integers plain, enums as the command word the setter accepts.
- New keys go **last** in the builder: `bleJsonFrameFailSoft()` (`src/ble_json_frame.h:44-60`) drops trailing members first, so a frame is never cut mid-value any more.
- Pin the worst case in `test_command_setters` with `ble_doc_worst_json()` (`test/test_command_setters/test_command_setters.cpp:2335`), add every new `TYP` to `EXT_REG_TABLE` (`src/ext_reg.h:49-54`) and review the key audit test.
- Byte counts below are JSON bytes, `,"KEY":value` = 1 + len(KEY) + 2 + 1 + value width, string values at their buffer maximum, booleans as `false` (5), headroom = 244 - worst frame.

### 3.1 Registers that exist (headroom measured from the builders)

| Register | Worst case (this doc, string maxima)     | Firmware test metric / comment                                  | Headroom | Verdict                               |
| -------- | ---------------------------------------- | --------------------------------------------------------------- | -------- | ------------------------------------- |
| `I`      | over 244                                 | "at the length limit" (`cf:9260`); typical 223                  | none     | do not touch                          |
| `SN`     | over 244                                 | worst 252 (`cf:10016` comment, `test_command_setters.cpp:2562`) | none     | do not touch                          |
| `SN1`    | over 244 (VIACALL 39 + WSPWD 19 + TZ 39) | worst 252 without LEDNF (`cf:9983-9984`)                        | none     | do not touch                          |
| `SN2`    | 145                                      | pinned 145 (`test_command_setters.cpp:3091`)                    | 99       | room for 84 bytes, see R1 alternative |
| `SE`     | 241                                      | pinned (`cf:9785`)                                              | 3        | do not touch                          |
| `S1`     | 208                                      | metric 239 (`cf:9785-9788` "199, 219 with WINDC")               | 5 to 36  | too tight for DHT + TSWAP (23)        |
| `SW`     | 175                                      | metric 165                                                      | 69       | room for `WPSET` (14)                 |
| `S2`     | 243 (NTP and UDP host 39 chars each)     | metric 168                                                      | 1 to 76  | do not touch                          |
| `AL`     | 69                                       | metric 100                                                      | 175      | room for `DBG` (8)                    |
| `G`      | at the limit                             | metric 235, but `DATE` is ~21 chars, counted as 11              | ~0       | do not touch                          |

Measured typical sizes of the automatic connect burst (JSON bytes plus type byte, real nodes 2026-09-29, `test/test_ble_phone_harness/test_ble_phone_harness.cpp:246-249`): 1905 for the 15 frames of the Heltec profile; `RING_BYTES_PHONECOM` is 3072 (`src/configuration_global.h:348,362,371,392`), one frame per 300 ms drain window. `SN2` (+111 to 145) and `IS2` (+51) are not in that table. Hence only R1 joins the automatic burst; R4 to R9 are answered on demand (see 3.4).

### 3.2 R1 `SN3` (new register, all boards): small switches that today answer on serial only

Send right after `SN2` from `sendNodeSetting()` (`cf:10055`, after `sendBleJsonRegister(nsetdoc2)`), same P5 rule as SN2, so every `--nodeset`, setting change and the connect burst carries it (also the EXTUDP `reg` path, `EXT_REG_TABLE` `{"SN3","--nodeset"}`).

| Key       | Type | Source                                                                                                                                      | Guard                                      | Bytes |
| --------- | ---- | ------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------ | ----- |
| `RNOISE`  | bool | `node_relaynoise` (`ms:193`)                                                                                                                | all boards                                 | 15    |
| `RM`      | bool | `node_rm != 0` (`ms:224`)                                                                                                                   | all boards                                 | 11    |
| `RMSTR`   | bool | `node_rmstrict != 0` (`ms:226`)                                                                                                             | all boards                                 | 14    |
| `NPSET`   | bool | `node_passwd` non-blank after the strip rule of `applinkPasswordSet()` (`cf:269-277`, move that function out of `#if defined(HAS_APPLINK)`) | all boards                                 | 14    |
| `POSTIME` | int  | `node_postime` (`ms:122`), 0 = firmware default, 300..86400 otherwise                                                                       | all boards                                 | 16    |
| `LBSLP`   | bool | `node_lowbattsleep != 0` (`ms:266`)                                                                                                         | `BAT_UVLO_SUPPORT` and ESP32, as `cf:3172` | 14    |
| `DHT`     | int  | `node_dht_type` (`ms:105`), 11 or 22                                                                                                        | same `#if` as the `--dht` rung (`cf:3693`) | 9     |
| `TSWAP`   | bool | `node_temp_swap != 0` (`ms:106`)                                                                                                            | all boards (rung `cf:3581`)                | 14    |

Worst case frame: `{"TYP":"SN3"}` 13 + 107 = **120 bytes, headroom 124**.
Handlers that must now answer a phone with a fresh `SN3` (today they end in `printfdeb`/`Serial.printf`/`bSensSetting`): `--relaynoise` (`cf:5264`, `cf:5272`: add `if(ble) sendNodeSetting();` as `--beep on` does at `cf:5293-5294`), `--remotemgmt` (`cf:6614`), `--rmstrictsecurity` (`cf:6657`), `--lowbattsleep` (`cf:3172`), `--postime` (`cf:1700`), `--passwd` (`cf:4777`), `--dht` (`cf:3693`) and `--tempswap` (`cf:3581`; both currently raise `bSensSetting` only, add `bNodeSetting = true`).

**Alternative without a new register:** put the first six keys (`RNOISE RM RMSTR NPSET POSTIME LBSLP`, +84) into `SN2`: worst case 145 + 84 = 229, headroom 15 (`test_a3b_sn2_register_keys_guards_and_budget`, `test_command_setters.cpp:3080`, must be re-pinned). `DHT` and `TSWAP` (+23) would then go to `S1`, which leaves 13 honest bytes and breaks its pinned test metric, so SN3 is the cleaner choice.

### 3.3 Additions to existing registers

| Id  | Register | Key     | Type    | Source                        | Bytes | New worst / headroom | Notes                                                                                                                                                         |
| --- | -------- | ------- | ------- | ----------------------------- | ----- | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| R2  | `SW`     | `WPSET` | bool    | `node_pwd[0] != 0` (`ms:136`) | 14    | 189 / 55             | after `SUB`, before the `AL`/`ALPW` tail (`cf:9824-9831`); the deliberate absence of `PW` (`cf:9814`) stays, this is only is-set                              |
| R3  | `AL`     | `DBG`   | int 0/1 | `bAPPLINKDEBUG` (`lf:939`)    | 8     | 77 / 167             | `sendApplinkJson` (`cf:319-329`), last key; the webapp already re-reads `AL` after the toggle (`NodeApplinkCard.vue:63-77`); runtime flag, false after reboot |

Also make `--applinkdebug on/off` (rows `cf:790-791`) answer a phone with `sendApplinkJson()` like `--applink on/off` does (`cf:4068`, `cf:4088`), or accept that the webapp re-queries `--applink`.

### 3.4 New on-demand registers (not in the connect burst)

Trigger for all of them: `if(ble)` send the register (a) when the **bare** query command runs (it exists today and prints serial text only) and (b) after each setter. Precedent: `--applink` answers with `sendApplinkJson()` (`cf:4093-4102`). They are not added to `config_cmds` (`src/esp32/esp32_main.cpp:360`) so the connect burst does not grow; the webapp queries them when the card opens. Add each `TYP` to `EXT_REG_TABLE` with the bare command.

**R4 `AW`: APRS-IS weather (ESP32 only), bare command `--aprswx` (`cf:3360`)**

| Key    | Type   | Source                                                      | Bytes |
| ------ | ------ | ----------------------------------------------------------- | ----- |
| `ON`   | bool   | `bAPRSWX` (`lf:457`)                                        | 11    |
| `INT`  | int    | `node_aprswxint` (`ms:255`), 5..1440                        | 11    |
| `CALL` | string | `node_aprswxcall` (`ms:256`), `""` = not set, up to 9 chars | 19    |
| `SRV`  | string | `node_aprsisserver` (`ms:257`), up to 39 chars              | 48    |
| `PORT` | int    | `node_aprsisport` (`ms:258`)                                | 13    |
| `PSET` | bool   | `node_aprsispass[0] != 0` (`ms:259`), never the value       | 13    |

Worst frame **127, headroom 117**. Setters to hook: `cf:857-858` (toggle rows: `post` hook or tail), `cf:3407`, `cf:3426`, `cf:3470`, `cf:3490`, `cf:3509`. Optional later: `FLD` = `node_aprswxfld` (`ms:261`, 40 chars, +48 bytes, still 69 spare).

**R5 `AU`: firmware update schedule (ESP32 only), bare commands `--autoupdate` (`cf:6757`), `--autoupdate status` (`cf:1038-1043`), `--updchan` (`cf:6806`)**

| Key     | Type   | Source                                                                     | Bytes |
| ------- | ------ | -------------------------------------------------------------------------- | ----- |
| `MODE`  | string | `notify` or `auto` from `node_autoupd == 2` (same expression as `cf:1041`) | 16    |
| `DELAY` | int    | `node_audelay` (`ms:235`), 0..7                                            | 10    |
| `DAY`   | string | `off`, `mon`..`sun` from `node_auday` (`ms:236`, table in `auSchedPrint`)  | 12    |
| `TIME`  | string | `HH:MM` from `node_autime` (`ms:237`)                                      | 15    |
| `CHAN`  | string | `prod` or `dev` from `node_updchan` (`ms:231`)                             | 14    |

Worst frame **79, headroom 165** (room for the optional update state `AVAIL`/`STAGED` tags of `fwNetGetStatus`, `cf:9484`, not requested now). Setters: `cf:6701-6755` (including `auSchedCommand`), `cf:6765-6800`.

**R6 `BP`: beeper details (T114 and ESP32 except T-Deck), bare command `--beep` (`cf:5471`)**

| Key    | Type   | Source                                          | Guard      | Bytes |
| ------ | ------ | ----------------------------------------------- | ---------- | ----- |
| `PIN`  | int    | `node_beep_pin` (`ms:268`), 0 = none            | ESP32 only | 9     |
| `LED`  | int    | `node_beep_led` (`ms:269`), 0 = none            | ESP32 only | 9     |
| `POL`  | string | `high` or `low` from `node_beep_pol` (`ms:270`) | ESP32 only | 13    |
| `ALM`  | bool   | `node_beep_alarm` (`ms:183`)                    | both       | 12    |
| `TIME` | int    | `node_beep_time` (`ms:184`), 10..3600 s         | both       | 12    |
| `EMG`  | int    | `node_beep_emgrp` (`ms:185`), 0 = none          | both       | 12    |

Worst frame **79, headroom 165**. `BEEP` stays in `SN1`/`SN2`, not duplicated. Setters: `cf:5310-5440`.
**This amends decision 12 V12 / plan `BLE-SN-01` S3** ("pin, LED and polarity not in the BLE registers", `docs/campaign-bulk-pr-01-20261205.md:230`, `docs/plan-ble-sn2-01-20261205.md:25,92`), which P6 already amended once for `BEEP`. **Operator decision 2026-12-13 (DK5EN): approved, build `BP`** as specified here; this supersedes V12 for pin, LED and polarity. The values are not secrets, McApp just cannot show them otherwise.

**R7 `ST`: store node (ENABLE_MSGSTORE boards), bare command `--store` (`cf:6590`)**

| Key     | Type   | Source                                                                                      | Bytes |
| ------- | ------ | ------------------------------------------------------------------------------------------- | ----- |
| `MODE`  | string | `msgstoreModeName(msgstoreMode())`: `off` `own` `list` `heard` (`src/msgstore.cpp:288-298`) | 15    |
| `SLOTS` | int    | `msgstoreSlots()` (`src/msgstore.cpp:289`), 1..50                                           | 11    |
| `TIME`  | int    | `msgstoreHoldHours()` (`src/msgstore.cpp:290`), 1..168                                      | 11    |
| `NOTE`  | bool   | `msgstoreNotice()` (`src/msgstore.cpp:1035`)                                                | 13    |

Worst frame **62, headroom 182**. One hook covers most setters: `storePrintState()` (`cf:557-562`, called from `cf:589`, `cf:6409`, `cf:6416`, and the slots rung); `--storenotice` (`cf:6484-6511`) prints its own line and needs its own call.

**R8 `STL`: store call list, bare command `--storecall` (`cf:6381`)**

| Key    | Type   | Source                                                                                     | Bytes |
| ------ | ------ | ------------------------------------------------------------------------------------------ | ----- |
| `LIST` | string | `msgstoreListCsv()` (`src/msgstore.cpp:291`), CSV, up to 16 entries of 9 chars = 159 chars | 169   |

Worst frame `{"TYP":"STL"}` 13 + 169 = **182, headroom 62**. A separate register because list plus R7 would pass 244. Setter: `cf:6325-6379`.

**R9 `BL`: call block list (BLK-01, all boards), bare and set command `--blockcall` (`cf:6285-6313`)**

| Key    | Type   | Source                                                                                                                           | Bytes |
| ------ | ------ | -------------------------------------------------------------------------------------------------------------------------------- | ----- |
| `LIST` | string | `blockListGet()` (`src/blocked_calls.cpp:36` `s_csv`), CSV, up to `BLOCKLIST_MAX` 16 entries of 9 chars = 159 chars, `""` = none | 169   |

Worst frame `{"TYP":"BL"}` 12 + 169 = **181, headroom 63**. Hook next to `Serial.printf("[BLOCK];list;..")` (`cf:6310`). The McApp Node Admin write rules (full write, 39-char cap) are enforced on the McApp side; this only gives the attached node's list.

**Burst cost if R4-R9 were sent automatically:** worst 127 + 79 + 79 + 62 + 182 + 181 = 710 bytes and six more 300 ms windows on every connect, on top of SN2 and R1, against a ring of 3072 that already holds ~1900. Hence on demand.

## 4. Alternative where a register is not practical: command reply over BLE with the new value

`cmdRefusePhone()` (`cf:1131-1141`) already sends a text as a `response` frame (`addBLECommandBack`, `src/loop_functions.cpp:1103-1126`, source path `response`, `msg_app_offline` set so no chat notification) while `s_cmdFromPhone` is true (`cf:1127`). The same call can carry the success line:

- Where a machine-readable serial line exists, send that exact text to the phone as well: `[RM];on|off` (`cf:6634`, `cf:6644`), `[RM];strict=on|off` (`cf:6677`, `cf:6684`), `[STORE];mode;own;slots;N;time;H;notice;on` (`cf:559`), `[STORE];list;CSV` (`cf:6376`, `cf:6383`), `[STORE];notice;on` (`cf:6504`, `cf:6511`), `[BLOCK];list;CSV` (`cf:6310`), `[AU];mode;auto` (`cf:6748`, `cf:6759`), `[AU];chan;prod` (`cf:6790`, `cf:6808`), `[AU];sched;delay;D;day;X;time;HH:MM` (`auSchedPrint`).
- Where only free text exists (`--aprswx`, `--aprswxint`, `--aprsis ...`, `--beep ...`, `--relaynoise`, `--lowbattsleep`, `--dht`, `--tempswap`), add one `[KEY];value` line in the same style, never the passcode.
- Limits: no read on connect (only after the app sends the command or a setter runs), values changed by serial or another phone are not pushed, free-text parsing on McApp's side, frames travel the message ring and not the com ring. Acceptable for R4 to R9 if the registers are refused; R1 should stay a register (it rides the existing `--nodeset` flow at no extra cost).

## 5. Webapp-only fixes (the firmware already sends the key)

| Id  | Where                                                                                         | What                                                                                                                                                          |
| --- | --------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1  | `NodeRadioAdvancedCard.vue:57,170-172`                                                        | Boosted RX gain only tests that `I.BOOST` exists and shows two buttons; show the current state (`I.BOOST`, `cf:9255`), as the `Boost Gain` tile already does. |
| W2  | `NodeNetworkCredentialsCard.vue` (access point buttons), value shown in `NodeWifiCard.vue:52` | Show `SW.AP` (`cf:9824`) next to the on/off buttons and pre-fill own IP / GW / mask / DNS / NTP from `S2.OWN*` (`cf:9838-9842`).                              |
| W3  | no consumer                                                                                   | `SN2.POSPRE` (`cf:10053`, position precision enum) is sent and ignored, and the webapp has no `--posprec` control. Not one of the listed settings.            |
| W4  | no consumer                                                                                   | `G.DIST`, `G.DIRn`, `G.DIRo` (`cf:9900-9902`) are sent and ignored. Not one of the listed settings.                                                           |

## 6. Notes for the implementer

- `SN1.WSPWD` and `I.BPIN` travel in clear text over BLE / App Link by design (`src/mask_secret.h:14-16`); McApp masks them before they reach any store or log. If the firmware ever wants to stop that, add `WSPWDSET` first (add first, remove later, the BLE-SN-01 rule) and tell McApp.
- `--autoupdate off` no longer exists (`cf:6709-6714`), so `AU.MODE` is `notify` or `auto` only; the webapp card offers `notify` only (`NodeFirmwareUpdateCard.vue`).
- McApp's own register decoding keeps unknown keys, so new keys and new `TYP`s need no McApp release; the webapp cards will switch from "sent" markers to values as soon as a key appears.
- Precedent for this kind of change and its hand-off note: `BLE-FB-01` (`docs/BACKLOG.md:291`, `docs/app-handoff-ble-led-wind-20261202.md`). A short app hand-off note listing the final key names would let the webapp land in the same release.
