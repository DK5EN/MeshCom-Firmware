# Campaign WEBUI-EXT / APRSWX (2026-12-13)

Concept: `~/Desktop/konzept-webui-external-interfaces-aprs-wetter-20261213.md` (operator, all decisions made).

## Wave-start snapshot

- HEAD `37d4ab46404a53081005ebeda4f9fb3454892bf6`, `git status --short` clean.

## Waves

| Wave | Content                                                    | State                                                                         |
| ---- | ---------------------------------------------------------- | ----------------------------------------------------------------------------- |
| 1    | B.8 0 °C treated as "no temperature" (APRS-IS, /T= /O=)    | done 118080fe                                                                 |
| 3    | Part A: External Interfaces card, `*****` placeholders     | done a8ae3c8a                                                                 |
| 2    | B.5 fields setting, B.7 refusal with reason, B.6 preview   | done 24bd929f                                                                 |
| 4    | Part B web: telemetry and APRS-IS weather cards on WX page | done 9b168dd4                                                                 |
| 5    | Build Heltec V3, OTA DK5EN-1, Chrome check; APRS-IS bench  | DK5EN-1 flashed and checked at 1280 px; APRS-IS send, 390 px, RAK/T-Beam open |

Order: 1 then 2 (aprs_wx_format, aprs_is_client), 3 then 4 (web_page_setup.cpp, mc.js). 2 and 4 run in
parallel, coupled only by the contract below.

## Contract between wave 2 (firmware) and wave 4 (web)

- `GET /aprswxpreview` (behind web login), JSON:
  `{"on":bool,"fields":"wind,gust,t:main,hum,b:qnh","line":"<exact upload line or empty>","text":"<plain text>","missing":"<first refusal reason or empty>","last":{"t":"HH:MM or empty","result":"sent|skipped: no IP|failed: login|..."}}`.
  Never the passcode, never the login line.
- Web setter `aprswxfields` (same path as other setup setters): `returnValue` = stored list, `why` on refusal.
- Setter `aprswx` and function `sendaprswx` set `why` from `aprsWxRefuseWhy()`.
- Field words: `wind`, `gust`, `t:main`, `t:second`, `hum`, `b:qnh`, `b:station`. Default `wind,gust,t:main,hum,b:qnh`.

## Orchestrator-owned files

`src/web_functions/web_assets.h` (regenerate via `python3 tools/gen_web_assets.py`), `test/golden/native/variant-ini-effective.json`,
`docs/test-suite-inventory.md`, this doc.

## Follow-ups (not dropped)

- T114 receive side: `src/nrf52/t114_pos_list.cpp:62` hides 0.0 C when no hum/press; the parser default in
  `aprs_functions.cpp:538` is 0.0, so a received `/T=0.0` disappears on the T114 list. Needs a NAN parser default.
- `webgui_rm_test.js` UCH-15 (RM channel button CSS) fails on HEAD 37d4ab46 already; pre-existing.
- Info page row title "Remote Admin" (`web_page_info.cpp:223`) kept: it reports RM status, not the card.
- Invalid imported `node_aprswxfld` falls back to the default list silently (`aprs_wx_fields.h:149`); add a boot log line or canonicalise on import.
- B.7 Wi-Fi check refuses an ESP32 that is online only over Ethernet (per spec; operator note).
- Sensor switched off at runtime keeps its last value flagged as a reading until reboot (old `!= 0` gate sent stale non-zero too).
- DHT and BMX both on: a failed DHT read clears `node_temp_ok` until the next BMX read.
- WX call DK5EN-13 for the APRS-IS bench test: `tools/bench/fleet.json` lists SSID 13 as smokeping dl_hamnet. Operator to pick a free SSID.
- Webflash and Chrome check 2026-12-13 on DK5EN-1 (build Dec 13 10:12:23): preview endpoint, configurator, External Interfaces
  card render; BME280 23.2 C / 40 % / 958.8 hPa. QNH equals QFE because the node altitude is 0 m with GPS attached (pre-existing).
- Open before release: real APRS-IS sends with an operator-set WX call and passcode, 390 px and dark mode check, DK5EN-90 (RAK)
  and DK5EN-92 (T-Beam) visual check, full gate `--stage 1,2`, release notes.
- Advisor should-fix deferred: `awxSave` uses a 600 ms timer instead of chaining on setvalue(); a refused save shows
  "Sent; the node has not confirmed" after the reload.

## Wave 6: altitude and QNH (ALT-QNH, operator decisions 2026-12-13)

RCA: QNH and "Altitude asl" use a BMx280 base altitude latched once at GPS filter convergence (`bmx280.cpp:351`,
`gps_functions.cpp:1259`); never re-latched, so 489 m (snapshot) vs 495 m (`node_alt`). Until convergence the latch is blocked
(`baroBaseLatchAllowed`), so QNH = QFE and asl 0 m after every boot, also on air. `baroBaseRelatch()` never resets the base
pressure. BMP390 QNH is always about 1013.25 hPa (`bmp390.cpp:100,137`); BME680 uses `node_alt` directly.

Decisions:

- `node_alt == -1` means "not set"; every other value (0 m and negative included) is a real altitude.
- Migration: on the first boot of the new firmware a stored 0 becomes -1, once (ESP32: NVS marker key; nRF52: marker without
  a settings layout change, verify how before coding, stop and ask if impossible).
- QNH is computed by one shared function from QFE, temperature and the current `node_alt`, for BMx280, BME680 and BMP390 on
  ESP32 and nRF52. No altitude (-1): QNH is "no value"; not sent in the LoRa frame nor as APRS-IS `b` (station pressure fallback
  of wave 2 removed).
- A stored altitude is used at once after boot, also while the GPS has no fix or has not settled.
- GPS refines a typed value (today's filter seeding); QNH follows the GPS value once settled.
- GPS altitude to NVS: store once when the altitude filter settles, then only when it moves more than 5 m, at most once per hour.
  The incidental store with other settings stops (save_settings keeps the last stored altitude, not the live GPS value).
- Typed altitude (web, `--setalt`) is stored and pushed into the pressure sensor reference at once.
- Re-latching always resets the base pressure together with the base altitude.
- Altitude asl on the WX page: `node_alt` on GPS nodes; barometric value only on nodes without GPS; "not set" when -1.
- Unknown altitude: no `/A=` tag, Position and WX page show "not set".

### Wave 6b contract (three writers)

- `meshcom_settings.node_alt` = the STORED altitude only (typed, or GPS stored by `altStoreDue`); `ALT_UNSET` (-1) = not set.
- `int nodeAltNow(void)` (gps_functions.h, all boards): settled live GPS altitude when there is one, else `node_alt`.
- `void nodeAltLiveSet(int alt_m, bool settled)` (gps_functions.h): for GPS paths outside gps_functions.cpp (T-Deck Pro, nRF52 EMA).
- `void bmxBaseSet(float alt_m)` (bmx280.h) and `void bme680BaseSet(float alt_m)` (bme680.h): set the base altitude AND reset
  the base pressure (re-anchored on the next read). `baroBaseRelatch()` calls them.
- `node_press_asl == 0.0f` = QNH unknown (computed by `qnhFromQfe(..., nodeAltNow())`, NAN -> 0).
- 6b-1a GPS/storage, 6b-1b pressure drivers, 6b-2 consumers; files disjoint.

### Wave 6b status (2026-12-13)

- Done: one QNH formula (`qnhFromQfe`, nodeAltNow()) on BMx280, BME680, BMP390 and RAK LPS22; `node_alt` = stored altitude
  only (typed, or GPS via `altStoreDue`); `/F=` base-anchored on every sensor (`baroAltFromBase`); unknown altitude ->
  no `/A=`, `/Q=`, `/F=`, APRS-IS `b`; pages "not set"; one-time 0 -> -1 migration (ESP32 NVS key `alt_mig`, nRF52 file
  `/alt_mig`); RM pos accepts -1000..40000 and -1, reports `-` for unknown.
- Two advisor rework rounds (RAK include, relatch runaway, boot base latch, RAK/T-Deck Pro store, BLE range, RM,
  EMA reset and rounding, TRACK no store, settle dead band, legacy marker).
- Gate `--changed` green except the known pre-existing UCH-15 in `tools/webgui_rm_test.js`; T-Deck Pro and T-Deck Plus
  built separately.
- Open (operator): config import of an old export with altitude 0 stays a real 0 m (exports carry no version that tells
  them apart). Follow-ups: BLE position JSON now sends `"ALT": -1` when unset (phone app owner); phone GPS mode sending
  0 = real 0 m; `docs/rm1-commands.md` (de, en) altitude `-` and -1; tidy sendPosition alt arguments (ignored now).
- 6c done (b61857bb): DK5EN-1 webflashed twice. Boot 1: QNH 1013.9 hPa with the first pressure reading (~50 s after
  boot) from the stored 493 m; WX "Altitude asl" = Position "Altitude" = 493 m. Boot 2: GPS settled at 486 m, stored
  (input field 486), QNH 1013.1, both pages 486 m. Before the first reading the WX page now says "waiting for the first
  reading" (was QFE 0.0 and "altitude unknown"). RAK, T-Beam, T-Beam-1W, T-Echo, T114 build in the gate.
- Open: DK5EN-90 (RAK) flash and check, operator OK pending; full gate `--stage 1,2`; old-export question above.
