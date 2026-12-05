# F1 hardware and platform: failure patterns (wave 2)

Source: /tmp/audit-research/w2/F1-hardware-platform.rows.md (414 primary rows, 153 secondary). Row references use the id column; "row N" means line N of that file; rows without an id are written as "(no id, from <gatherer>, L<line>)". Each row is assigned to exactly one pattern ("Members"); evidence may cite rows of other patterns.

## Part 1: patterns

### F1-01 Single-owner bus convention with no lock: one new task, timer or callback breaks it
- Home: §6.2 I2C Bus Hanging (add a "bus ownership" bullet) and §3.1
- Status: new (§6.2 has no ownership check)
- Rows: 4 | Yield: high
- Evidence:
  - census-A1: 64 Wire calls in 10 files, no mutex or timeout, safety rests on "only the loop task calls Wire"
  - census-A17: vendor-derived tasks (T-Deck-Pro, T5) have I2C users in LVGL timer context, not fully traced
  - SENS-07: no I2C contention found only because every sensor read runs in the loop task
  - BMX-REFUTED: claimed RM-exec race refuted because rmDrain() runs in the loop task
  - census-A2: T-Deck keyboard poll is the one second user (LVGL or loop), judged single context
- Draft:
  - **Bus ownership by convention:** a shared I2C bus (`Wire`, `Wire1`) with no mutex is safe only while exactly one execution context touches it. List every context that can reach `Wire*`: loop task, FreeRTOS tasks (`xTaskCreate*`), timers and the nRF52 timer-service task, `attachInterrupt` handlers, BLE/WiFi/UDP callbacks, LVGL timers, and web handlers that run on another core (MeshCom: 64 Wire calls in 10 files, 9 users judged, all loop context, 0 hazardous today; census-A1, SENS-07, BMX-REFUTED). The finding is not a race today but a convention nobody enforces: one new task or one command handler called from a callback breaks it silently. *Check:* build the table sensor/driver x calling context from `xTaskCreate|attachInterrupt|xTimerCreate` call graphs and from every callback registered by a library; every row with two contexts needs one `i2c_lock` mutex (with timeout) around the whole transaction, not per call. If the convention is kept, write it in the bus header and add an INSTRUMENT assert on task identity in the sensor entry points. Re-verify "it is only the loop" claims against the actual caller of each handler before reporting a race (BMX-REFUTED).
- Grep:
  - `grep -rlE '\b(Wire1?|TwoWire)\b' src   # 45 files incl. web assets at snapshot`
  - `grep -rnE 'Wire1?\.(begin|setClock|setTimeOut|setTimeout|beginTransmission|requestFrom|endTransmission)' src   # 64 hits`
  - `grep -rnEi 'mutex|xSemaphore|SemaphoreHandle' src   # no I2C mutex`
  - `grep -rnE 'xTaskCreate|attachInterrupt|xTimerCreate' src   # 19 hits: the non-loop contexts`
- Flags/tools: Thread Sanitizer is unavailable on target; use host tests with a stubbed `Wire` that records the calling task id.
- Members: census-A1; census-A17; SENS-07; BMX-REFUTED

### F1-02 Multi-step peripheral transaction split across calls, and peripheral mode state that outlives an MCU reset
- Home: §6.2 I2C Bus Hanging
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - census-A11: display probe is begin/write/endTransmission(false)/requestFrom plus a stray endTransmission()
  - census-A2: getKey() and kbdRawMode()/kbdRawRead() are each unprotected two-step transactions
  - kbd-F2: ESP32 reset mid-hold leaves keyboard MCU in raw mode, 1-byte reads return bitmasks
  - kbd-F1: old keyboard firmware answers 5-byte request with zeros; requestFrom returns 5 or 0
  - CDC-02: SD and keyboard I2C stayed failed across soft resets until USB power cycle
- Draft:
  - **Split transaction and unreset peripheral state:** a register read built from `beginTransmission/write/endTransmission(false)` then `requestFrom` is only safe if nothing else can use the bus between the two halves; a trailing `endTransmission()` with no matching begin, or an ignored `requestFrom` count, shows the shape was not thought through (census-A11, census-A2, kbd-F1). A peripheral that keeps a mode (keyboard raw mode, display, PMU rail, sensor config) across an MCU reset gives a firmware that boots into the wrong protocol (kbd-F2) or a bus that stays dead until power cycle (CDC-02). *Check:* for every multi-call transaction, name the lock that spans it (see F1-01) and check the `requestFrom` count against the expected length (reject 0 and partial). At boot send an explicit known-state command to every stateful peripheral (key mode, config register) and re-init it on the first failed read; do not assume power-on defaults after a soft reset or watchdog reset. Add a boot burst test: reset the MCU while the peripheral is mid-operation and require recovery without a power cycle.
- Grep:
  - `grep -rnE 'endTransmission\((false|0)\)' src`
  - `grep -rnE 'requestFrom' src   # check count against expected length`
- Members: kbd-F1; K1,K2,K3,K5,K7; census-A2; census-A11; CDC-02; kbd-F2; TD-10

### F1-03 Bus transactions from an ISR or a radio callback
- Home: §6.1 SPI Bus Contention and §5.1 ISR Context Violations (also B.1 SPI-01)
- Status: covered
- Rows: 1 | Yield: medium
- Evidence:
  - CA-SPI-isr: startRadioReceive (SPI Radio.Rx) invoked from OnRxDone ISR path on nRF52
  - up#806: DIO1 ISR OnRxDone calls Radio.Rx() while W5100S CS is active, bus corrupted
- Members: CA-SPI-isr

### F1-04 Driver re-initialises or tears down a shared bus
- Home: §6.2 I2C Bus Hanging
- Status: new
- Rows: 4 | Yield: high
- Evidence:
  - census-A5: 16 Wire.end()/Wire.begin(sda,scl) pairs in six drivers; display, PMU, RTC share the bus on Supreme
  - census-A7: XPowersLib calls Wire.end() on failed PMU init and the failure branch just returns
  - census-A8: Heltec OLED on Wire1 at 400 kHz, sensors on Wire; Supreme has all on one Wire
  - up#51: BME280 and --showI2C scanner do not work on Heltec V3 (OLED on software I2C suspected)
- Draft:
  - **Shared-bus teardown by a driver:** any driver that calls `Wire.end(); Wire.begin(sda,scl)` before each read, or a library that calls `Wire.end()` on its own failure path, resets clock, pin routing and the state of every other device on that controller (MeshCom: 16 pairs in bmx280, bmp390, sht21, aht20, rtc, i2c_scanner; XPowersLib releases the PMU and ends the bus on failed init, census-A5, census-A7). *Check:* grep every `Wire*.end`, `Wire*.begin`, `setPins`, `setClock`, `setBusClock`; for each, name all other devices on that controller and what they lose. Put the reset in one helper (`i2cBusResetIfNeeded()`), call it only on a detected fault (failed transaction), never per read, and re-apply bus clock afterwards. After a library's failed init, assert the bus is usable again (re-`begin` in the failure branch).
- Grep:
  - `grep -rnE 'Wire1?\.(begin|end|setClock|setTimeOut)\b|&Wire' src --include='*.cpp' --include='*.h'   # 16 end/begin pairs plus 6 pin-setup sites`
- Members: census-A5; census-A7; census-A8; (no id, from workflow-notes, L567)

### F1-05 Display constructor or driver changes pins and clock of a shared bus
- Home: §6.2 I2C Bus Hanging and §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - TM-09: u8g2 ctor with explicit pins (18,17) pinMode(OUTPUT)s pads Wire owns; begin() hangs; two nodes boot-looped
  - TM-09b: u8g2 sets 400 kHz before each SH1106 transfer while sensor path runs 100 kHz
  - up#1140 3: Supreme hung in u8g2->begin() after #1135 moved the OLED to hardware I2C
  - census-A9: 0 remaining sites with explicit pins on HW_I2C
  - M/bench-marker-pitfalls (row in file): U8g2 _2ND_HW_I2C sends nothing unless U8X8_HAVE_2ND_HW_I2C is defined
- Draft:
  - **Display library reconfigures the shared bus:** a graphics library constructed with explicit clock/data pins calls `pinMode(OUTPUT)` on pads the I2C controller already owns, detaching them (the second `Wire.begin` is a no-op on a running bus) and `begin()` hangs (MeshCom T-Beam Supreme: TM-09, two nodes boot-looped on 4.35t). The same library sets its own clock (400 kHz) on a bus whose sensors run 100 kHz (TM-09b); a second-controller class that is only compiled with a define sends nothing and logs a NULL TX buffer. *Check:* for every display constructor on an I2C or SPI bus, assert it is built without pins and without its own begin when the bus is already started; read the library's `GPIO_AND_DELAY_INIT` for `pinMode`. Pin one bus clock per bus in one place and make it the lowest common denominator of all devices on it. Test the display init on every board that shares the bus with a PMU, RTC or sensor, not only on the bench board.
- Grep:
  - `grep -rnE 'U8G2_[A-Z0-9_]*HW_I2C\(' src   # constructors: expect U8X8_PIN_NONE only`
  - `grep -rnE 'setBusClock|U8X8_HAVE_2ND_HW_I2C' src variants platformio.ini`
- Members: census-A9; TM-09; TM-09b; TM-09-followup; up#1140 3; TM-09 (point 220)

### F1-06 Board-guard list for a bus workaround copied into many files and drifting
- Home: §17.6 Duplicate and Divergent Implementations (DRY Safety) and §20.5 Compile-Time Configuration Drift
- Status: extends (§17.6 has no hardware-guard instance)
- Rows: 5 | Yield: medium
- Evidence:
  - DRY-25: bus-reset guard written as board lists in nine places in four files; E22_S3 omitted in two
  - DRY-25b: after the audit verdict two sites became plain #ifdef BOARD_TBEAM_V3, E22_S3 lost the workaround again
  - census-A6: rtc_functions.cpp still repeats the board list at 4 sites instead of MC_I2C_NEEDS_BUS_RESET
  - ADC-POLARITY: #if defined(BOARD_HELTEC_V31)||... names a macro defined nowhere
- Draft:
  - **Hardware workaround guarded by a pasted board list:** one workaround (I2C bus reset, ADC polarity, PSRAM fix) guarded by `#if defined(BOARD_A) || defined(BOARD_B)` in several files drifts: a board added to one copy is missing in the next, and the board that missed it hangs (MeshCom E22_S3 bus hang, DRY-25; regression after the verdict, DRY-25b; four copies remained in rtc_functions, census-A6). A guard testing a macro no variant defines is dead code in every image (ADC-POLARITY). *Check:* grep the board list literal and require one named capability macro (`MC_I2C_NEEDS_BUS_RESET`) in `configuration_global.h`; for every `defined(BOARD_*)` macro in a condition, confirm some variant or build flag defines it; add a host test that evaluates the macro for every board env.
- Grep:
  - `grep -rnE 'defined\(BOARD_TBEAM_V3\)|BOARD_E22_S3' src   # compare against MC_I2C_NEEDS_BUS_RESET users`
  - `grep -rnE 'MC_I2C_NEEDS_BUS_RESET' src`
- Members: census-A6; DRY-25; DRY-25b

### F1-07 No bus timeout and no stuck-SDA recovery: one hung slave freezes the loop
- Home: §6.2 I2C Bus Hanging
- Status: extends (§6.2 names the risk, not the check)
- Rows: 3 | Yield: high
- Evidence:
  - census-A4: Wire.setTimeOut/setClock/SDA-stuck recovery 0 sites; no 9-clock sequence
  - B-12: --showi2c took 12.6 s on a hung bus
  - up#339: --showI2C on E22 S3 without module hangs the firmware, reboot required
  - CDC-02: after rapid reset bursts SD and keyboard I2C failed until power cycle; one blind attempt, no bus clear
- Draft:
  - **Hung bus never recovered:** with no transaction timeout and no clock-out recovery, a slave holding SDA low (reset mid-byte, brown-out) blocks the calling task and every later sensor read (MeshCom: `setTimeOut` 0 hits, the only recovery is `Wire.end(); Wire.begin()` on two boards, which does not clear a stuck slave; census-A4, B-12, up#339). *Check:* every I2C bus has a transaction timeout (`Wire.setTimeOut`) and a recovery routine that clocks SCL up to 9 times, issues STOP, then re-inits; the scanner command is bounded (per-address timeout, task-watchdog feed). Test with SDA shorted to ground for 1 s and require the loop gap to stay below the watchdog budget and the bus to return.
- Grep:
  - `grep -rnE 'setTimeOut|setTimeout' src   # expect > 0 hits per bus`
  - `grep -rnE 'i2c_scanner|showi2c' src`
- Members: census-A4; B-12; up#339

### F1-08 Unbounded wait on a peripheral or socket that can be absent or reset
- Home: §3.4 Watchdog Timer Starvation and §6 (add a bullet)
- Status: extends (§3.4 lacks peripheral-reset waits)
- Rows: 15 | Yield: high
- Evidence:
  - ETH-06 / up#1287: socketSendUDP waits forever for SEND_OK after W5100S hardware reset; loop dead 52 h
  - N-20: Ethernet.begin() 10 s and W5100S socket SPI reads on a node without link freeze loop 8-120 s
  - NB-03: ACL-full retry loop in esp_nimble_hci.c waits one tick, loop itself still unbounded
  - up#485: RAK with Ethernet board and no cable blocks serial input
  - ETH-06xAppLink: W5100S reset and DHCP in one loop pass so the app layer kept a stale socket index
- Draft:
  - **Unbounded wait on a peripheral that was reset or never fitted:** a library loop that waits for a status bit (`SEND_OK`, ready flag, `while(!Serial1)`) hangs forever when the chip was reset underneath it, has no link, or is not on the board; SPI reads of an absent chip return garbage that makes status loops never finish (MeshCom RAK W5100S: 52 h dead loop, ETH-06; 8-120 s freezes without cable, N-20; BLE ACL-full loop, NB-03). *Check:* grep vendored libraries (`*socket*.cpp`, `*hci*.c`, `readUBX`) for `while`/`for(;;)` waits without a deadline and patch them with a bounded deadline (3 s used here); put a presence/link check before every blocking init; after a hardware reset of a chip, drop every cached handle (socket index, latched flag) before the next transaction. Heartbeat breadcrumb first: "serial dead but USB enumerated" is a frozen loop until proved otherwise (N-21).
- Grep:
  - `grep -rnE 'while *\(! *Serial[0-9]?\)' src   # no timeout (inert on Adafruit core)`
  - `grep -rnE 'socketSendUDP|Ethernet\.begin' src lib tools/w5100s_patch.py`
- Members: #485; N-20; N-21; RAK-NOETH-WRONG; e8188e3c; up#485; up#1287; ETH-04-F2; ETH-06xAppLink; NB-03; ETH-06; up#1183; (no id, from workflow-notes, L569)

### F1-09 Blocking delay, software bus or settle wait inside the main loop
- Home: §3.6 Over-Polling and Busy-Delay Loops
- Status: extends (§3.6 lacks sensor and display instances)
- Rows: 18 | Yield: high
- Evidence:
  - SENS-06: CCS811 delay(500) on every not-available read stalls RX, TX ring, web, BLE; setup 10 x delay(500)
  - TM-09/TM-22: bit-banged software-I2C OLED stalled the loop 570-579 ms per frame
  - BATT-01: read_batt() delay(100) for divider settling blocked the loop every ~500 ms
  - TM-52: OLED update ~570 ms per call on Supreme at 100 kHz
  - TD-05: full_refresh non-DMA pushColors blocked ~45 ms of SPI per invalidation
- Draft:
  - **Blocking peripheral wait on the loop task:** sensor drivers with `delay()` per not-ready read, a divider settle `delay(100)`, a software-I2C display, or a non-DMA full-frame push each cost tens to hundreds of ms of loop time, during which radio RX, TX ring service, web and BLE stall (MeshCom: CCS811 500 ms/miss and 5.5 s in setup, also reachable at runtime through `--811 on`; OLED 570-579 ms; battery 100 ms; SENS-06, TM-09, BATT-01, TD-05). *Check:* grep `delay(` outside `setup()` and in every sensor/display file; replace by a deadline poll (`millis()` based, wrap-safe) or a two-phase arm/read state machine (the battery arm/read split is the model); require hardware I2C with a dirty-flag frame skip; measure loop gap with the instrument build and set a budget per context. Runtime commands that call a setup routine from the loop (`--811 on`) inherit its blocking time.
- Grep:
  - `grep -rnE '\bdelay\(' src/*.cpp | grep -v setup   # review each hit in sensor and display files`
  - `grep -rnE '_SW_I2C|SoftwareWire' src`
- Members: TM-22; SENS-06; TM-52; BATT-01; TM-09/TM-10; TD-05; TM-09; TM-09/22/10/27; SENS-06a; SENS-06b; f15807db; up#789; (no id, from prs-2, L535); TM-09-V3 (point 203)

### F1-10 A bus ACK, a name or a config flag taken as chip identity
- Home: §6.2 I2C Bus Hanging and §20.3
- Status: extends (§6.2 mentions address conflicts only)
- Rows: 10 | Yield: high
- Evidence:
  - N-27: I2C ACK at 0x76 taken as BME680; BME280 board spammed "Failed to complete reading" forever
  - C17: ACK as identity, baud argmax, floating divider as battery, gpsData.valid written never read (x9)
  - up#458: SSD1306 vs SH1106 detection reads undocumented status bits, wrong driver on clones
  - up#227: T-Beam without OLED: probe error ignored, display type 3F / SH1106 reported anyway
  - C-10: detect hardware only on positive proof (begin() return, id register), never on absence of an error
- Draft:
  - **ACK is not identity:** `beginTransmission/endTransmission == 0` proves something answers at the address; BME280, BMP280 and BME680 share 0x76/0x77, OLED controllers share 0x3C, so a bare ACK selects the wrong driver and the node reports a sensor that fails every cycle (MeshCom N-27: `bme.begin()` return discarded; display auto-detect from undocumented status bits, up#458; absent OLED reported as SH1106, up#227). *Check:* detection requires positive evidence: chip-ID register read and compared to the datasheet value, `begin()` return checked, a valid first sample, or RAM read-back for displays. Set the `found` flag only from that result, switch the sensor off at runtime on failure, and test with each look-alike chip fitted and with none fitted.
- Grep:
  - `grep -rnE 'bme680_found|\.begin\(0x7[67]\)|begin_I2C' src`
- Members: N-27; up#1102 6.3 N-27; C17; C-10; up#458; up#227

### F1-11 Address conflicts and wrong address constants between optional sensors
- Home: §6.2 I2C Bus Hanging
- Status: extends (§6.2 asks for "address conflict verification", gives no method)
- Rows: 2 | Yield: low
- Evidence:
  - census-A10: BMP390 hard-coded 0x77 unguarded vs BME280 at 0x77; INA226 0x40 and LTR390 0x53 hard-coded
  - up#557: bmx280.cpp used a wrong I2C address constant for BME280
  - up#479: BMP390 not detected at 0x76 with SDO=GND
- Draft:
  - **Fixed addresses for optional devices:** drivers with hard-coded addresses (`begin_I2C(0x77)`, `INA226 INA0(0x40)`) cannot coexist with another device at that address, and runtime refusal exists for only one pair (BME680 vs BME280/BMP280 when both flags are set; census-A10). A wrong constant is silent (up#557). *Check:* build the address table of all optional drivers x all address options (SDO strap, ADDR pin) and require a runtime refusal for every collision pair and a configurable address where the chip has strap pins; unit-test the table against datasheet addresses.
- Members: census-A10; up#557

### F1-12 Return codes of bus transactions and vendor calls ignored
- Home: §25.1 Error Handling Completeness and §6.2
- Status: extends (§25.1 lacks bus returns)
- Rows: 14 | Yield: high
- Evidence:
  - census-A3: about 20 txn sites, 14 judged, 10 ignore the code; a dead slave reads as 0xFF data
  - census-silent (row 479): readRegister returns Wire.read() = -1 -> 0xFF on NACK; 26 endTransmission and 9 requestFrom sites, 8 of 13 ignore the result
  - INA226-CAL-01 / up#1326: setMaxCurrentShunt refuses imax x shunt > 81.9 mV, return ignored, reads 0 mA
  - b4c41385-bat: failed BQ27220 read 0xFFFF could count as a cell present
  - BAT-04-rework: current above 4095.5 mA (failed I2C read) must leave ma_valid false
- Draft:
  - **Unchecked transaction result becomes data:** `Wire.endTransmission()` and `requestFrom()` results dropped, and `Wire.read()` returning -1 cast to `uint8_t` (0xFF) on a NACK, feed garbage into calibration and measurements (MeshCom bmx280 register helpers: 8 of 13 judged sites ignore the result; census-A3). Library setters that refuse silently (INA226 calibration above 81.9 mV full scale) leave the chip uncalibrated and the node reports 0 mA (INA226-CAL-01); a sentinel read value (0xFFFF, 4095.5 mA) counted as valid (b4c41385-bat, BAT-04-rework). *Check:* every bus call result is tested; helpers return a status plus value, never the value alone; sentinel raw values map to `invalid`, not to a number; library calls that can refuse (`setMaxCurrentShunt`, `begin`) have their return checked and the rejection logged with the parameters. `ltr390.cpp:17-34` is the in-tree model.
- Grep:
  - `grep -rnE 'endTransmission|requestFrom' src   # about 45 lines, judge each`
  - `grep -rnE '^\s*Wire1?\.endTransmission\(' src   # statement form = result dropped`
- Flags/tools: cppcheck `unusedReturnValue`; `-Wunused-result` with `[[nodiscard]]` on local bus helpers.
- Members: census-A3; INA226-HELTEC-01; 55fe0174; b4c41385-bat; up#1272; INA226-CAL-01; INA226-CAL-CAUSE; INA226-HELTEC-01 (up#1272); (no id, from census-silent, L479); up#1326; up#1328 INA226-CAL-01

### F1-13 Failed sensor read turned into data: fall-through, NaN to 0, stale value returned as fresh
- Home: §26.2 Stub and No-Op Handlers That Report Success and §25.1
- Status: extends (§26.2 covers handlers, not sensor loops)
- Rows: 5 | Yield: high
- Evidence:
  - row 480: loopBMX280 falls through on hasValue() false and reads getTemperature() anyway
  - row 481: NaN temperature/pressure/humidity replaced by 0.0, BMP280 reports humidity 0.0
  - row 482: AHT20 getEvent() result unused; SHT21 failure keeps previous value and returns true; DS18 CRC error returns true (3 of 6 sensor loops hazardous)
  - row 483: BMP390 failure prints only under bWXDEBUG, function returns false but old values stay
  - up#653: OneWire value -2.19 C reported as error (inferred, negative value handled as error)
- Draft:
  - **Failed read becomes a plausible value:** a sensor loop that falls through after a retry counter, maps NaN to 0.0, keeps the previous value and returns true, or logs only under a debug flag, sends stale or zero data in the WX frame, and downstream code testing `== 0` cannot tell a fault from a reading (census-silent rows for BMx280, AHT20, SHT21, DS18, BMP390; up#653 shows the inverse, a legitimate negative value treated as an error). *Check:* each sensor loop returns a validity bit, the consumer carries `valid`/`age` beside the value, NaN and out-of-range raw values map to `invalid` never to 0, errors count and log without a debug flag, and the beacon omits the field when invalid. Test: stub the driver to fail and assert the frame lacks the field.
- Members: up#653; (no id, from census-silent, L480); (no id, from census-silent, L481); (no id, from census-silent, L482); (no id, from census-silent, L483)

### F1-14 Sensor enabled but absent (or config-derived presence) reported as working and persisted
- Home: §26.2 Stub and No-Op Handlers That Report Success
- Status: extends (§26.2 lacks presence-from-config)
- Rows: 19 | Yield: high
- Evidence:
  - DHT-PROBE-01 / up#1302: DHT reported found from the library constructor name; no sensor says found then error
  - SENS-01/02: BME280 enabled via --bmp reported humidity as not fitted; presence taken from flag, not chip
  - SENS-04 / 2ade9625-dht: dht_found only for "DHT11" (DHT22 never read); block-local DHT objects never reached begin()
  - SENS-03: RM sens ignores DHT and DS18B20; DHT-DS18: ds18 one_found set right after begin(), not the CRC-valid flag
  - row 344 HARDEN-W1/W2: RM sens reported undetected sensors
- Draft:
  - **Presence derived from configuration or a static name, not from a read:** a `found` flag set from a constructor string compare, from `begin()` on a bus that has no traffic, from the enable flag, or from a flag set at the wrong moment, makes the node report (and persist) sensors that are absent, and withhold sensors that are fitted (MeshCom DHT, DS18B20, BMx280; DHT-PROBE-01, SENS-01/02/03/04, DHT-DS18). Compile-time or block-local objects built before settings load run on the compile-time pin (2ade9625-dht). *Check:* `found = enabled && probe_ok` where `probe_ok` is a real read that passed CRC/range; probe a bounded number of times (3 here) and then stop; the remote status command (`sens`, `--info`) reads the same flag the driver uses. Build sensor objects after settings load. Test matrix: sensor absent, sensor present, wrong sensor family at the same address.
- Members: SENS-04; DHT-PROBE-01; SENS-01; SENS-01/02; SENS-03; 1830d8ed-dht; 2ade9625-dht; b8aa4354; up#1302; DHT-DS18; up#1277 2.5; up#1316 1.15 (#1302); DHT-PROBE-01 (up#1302); HARDEN-W1/W2; DHT22-PIN

### F1-15 Shared SPI bus guarded by an advisory flag (check-then-act), RAK4631 radio plus Ethernet
- Home: §6.1 SPI Bus Contention Between Devices (replaces the "is the flag sufficient?" question) and B.1 SPI-02
- Status: extends
- Rows: 9 | Yield: high
- Evidence:
  - F2-19: bSPI_ETH_Active test and startRadioReceive() not atomic; timer task (prio 2) can preempt mid W5100S transaction
  - census-A12: 4 radio-side sites judged, 4 advisory, 0 locks; direct W5100 register access wrapped only in two files
  - up#806: LoRa ISR crashed during Ethernet access on shared SPI bus; guard is the advisory flag
  - F2-19b: bPendingRadioRx test-and-clear is a read-modify-write across contexts
  - up#777: no mutex between loop Radio.Standby/StartCad/Rx and the radio background task; critical-section fix later harmful (N-16)
- Draft:
  - **Advisory flag instead of a lock:** a `volatile bool bSPI_ETH_Active` set around Ethernet transactions and tested by the radio callback is a time-of-check/time-of-use race (test, then `startRadioReceive()`), the justification "the LORA task has higher priority" is void when both tasks have equal priority, and the timer-service task (priority 2) can preempt into the window (MeshCom RAK4631, F2-19, census-A12, up#806). The pending-flag test-and-clear is a second unprotected read-modify-write (F2-19b). *Check:* for every shared SPI bus list all devices, all contexts (loop, LORA task, timer task, ISR, callbacks) and which call sites take the lock; require one `SemaphoreHandle_t spiBusMutex` (with timeout and a counter on timeout) around each whole transaction sequence, with the radio callback deferring work to a flag consumed in the loop. A flag that is only read, never a lock, is a finding. Do not close it with `taskENTER_CRITICAL` around radio calls (N-16: it froze the tick that `SX126xWaitOnBusy` needs).
- Grep:
  - `grep -rnE 'SPI\.(begin|end|beginTransaction)|SPIClass|bSPI_ETH_Active|bPendingRadioRx' src   # 12 SPI.begin, 3 beginTransaction (eth_mss), 1 flag`
- Members: census-A12; F2-19; F2-19b; RXSTALL-W4; up#806; up#777

### F1-16 Bus mutex exists but covers only some users; binary semaphore used as a mutex
- Home: §6.1 SPI Bus Contention Between Devices and B.1 SPI-02/SPI-03
- Status: extends (B.1 states the rule; no per-call-site coverage check)
- Rows: 15 | Yield: high
- Evidence:
  - census-A13: xSemaphore guards disp_flush and audio SD reads, ~33 other SD.* calls take no mutex; 4 hazardous
  - TDECK-SD-NOLOCK: tdeck_debug.h admits the sdmap read path takes no xSemaphore
  - C4,G15 / tdeck-C4: raw digitalWrite(SD_CS) outside any bus lock mid-read; binary semaphore with portMAX_DELAY
  - TM-01 / TM-01b: SPI2 mutex chosen for priority inheritance; mutex created after the audio task could use it, NULL check added
  - row 377: disp_flush DMA - endWrite() may deassert CS while DMA still clocks data (unverified, highest risk)
- Draft:
  - **Mutex coverage gaps:** a bus lock that protects the display flush and one audio path while about 33 SD calls, the radio and raw chip-select writes bypass it protects nothing (MeshCom T-Deck SPI2 = TFT + SD + LoRa; census-A13, TDECK-SD-NOLOCK, C4). A binary semaphore has no priority inheritance or recursion (C4, rows 557, 573); a lock created after its first user needs a NULL check (TM-01b); DMA flush may release CS before the transfer ends (row 377, unverified). *Check:* grep every access to every device on the bus (`SD\.`, `tft.`, `Radio.`, raw `digitalWrite(*_CS)`) and tabulate which take the lock; the lock is a recursive mutex, created before the first task starts, held for the whole multi-transaction sequence (B.1 SPI-03), with a timeout. Hold the guard in a wrapper type so a new SD call cannot compile without it.
- Grep:
  - `grep -rnE '\bSD\.(open|exists|remove|rename|mkdir|begin)' src   # 36 sites in 10 files, mutex in 3 files`
  - `grep -rnE 'digitalWrite\((SD|SDCARD|TFT|LORA)[A-Z_]*CS' src`
- Members: census-A13; census-A14; TM-01; TM-01b; TDECK-SD-NOLOCK; (no id, from rest-2, L377); C4,G15; TM-05; RACE-09; tdeck-C4; DMA-01; (no id, from rest-2, L557); (no id, from rest-2, L558); lvgl-spi-bus

### F1-17 A device library reprograms the shared bus registers and the next device loses its first transaction
- Home: §6.1 SPI Bus Contention Between Devices ("SPI bus reconfiguration by different libraries")
- Status: extends
- Rows: 9 | Yield: medium
- Evidence:
  - TDECK-SPI2 / TM-07: SD library leaves GPSPI2.clock at 800 kHz divider; first TFT flush after SD access lost (3/4 lost)
  - up#1115 8.10: same register, hidden by full_refresh=1; message path SD.exists() then flush 100 ms later: 0/30 bubbles shown
  - census-A15: no per-device SPISettings on ESP32; TFT_eSPI, SD and RadioLib each program SPI2 registers
  - TM-05/07 and SPITRACE-GPSPI2: NOP throw-away transaction re-arms the bus, cause register named, fix is mitigation
- Draft:
  - **Bus settings are global state:** TFT_eSPI programs the SPI2 clock once, the SD library then writes its own divider, and the first display transfer afterwards is lost without any error (MeshCom T-Deck: 0/30 bubbles displayed after `SD.exists()`; two review passes blamed LVGL; TM-05, TM-07, TDECK-SPI2). A NOP-transaction mitigation hides it; hiding it by `full_refresh=1` made it invisible earlier (8.10). *Check:* for every pair of libraries on one bus, read which registers each writes and whether it re-applies its settings per transaction (`SPI.beginTransaction(SPISettings(...))`); require per-device settings at each transaction or a re-arm helper called after every foreign access. Test: access device A, then device B immediately, 30 repetitions, assert B's output (screen CRC at the flush path, not a readback; TM-41 shows the panel does not drive MISO).
- Grep:
  - `grep -rnE 'GPSPI2|--flushfix|beginTransaction|SPISettings' src`
- Members: TM-07; census-A15; TDECK-SPI2; TM-05/07; up#1115 8.10; (no id, from rca-2, L333); SPITRACE-GPSPI2; TD-05

### F1-18 One UART serving two functions, or two parsers on the same pins
- Home: §6.1 SPI Bus Contention (extend scope to UART) or NEW SECTION "Shared bus and port ownership"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - census-A16: Serial1 is both GPS port and, on nRF52, the SOFTSER port; 6 UART users judged, 1 hazardous
  - GPS-SKY-pro2: WZ_GPS_Init opens UART1 on pins 43/44 already used by Serial2 (gps_task); two parsers feed one TinyGPSPlus
  - GPS-SKY-Pro / f815bdd0: loop-side tdeck_set_gps(false) suspended gps_task every 3 s; table needs a spinlock because the task is suspended from outside
- Draft:
  - **Two owners for one UART:** enabling a second function (SOFTSER, a runtime `--gps on`) on a UART or pin pair already owned by a task reconfigures the port under the first (MeshCom nRF52 Serial1; T-Deck Pro UART1 vs Serial2 with two parsers writing one global GPS object; census-A16, GPS-SKY-pro2). Suspending a task from outside while it holds a mutex hangs the mutex (f815bdd0). *Check:* a table UART x function x task; every runtime enable path (`--gps on`, `--softser`) refuses when the port or pins are claimed; one parser per global data object; never `vTaskSuspend` a task that can hold a lock, use a spinlock for tables read from another context.
- Grep:
  - `grep -rnE 'Serial[0-9]\.(begin|end)|HardwareSerial|SoftwareSerial' src`
- Members: GPS-SKY-pro2; census-A16; GPS-SKY-Pro; f815bdd0; GPS skyplot (T-Deck Pro)

### F1-19 Console and native USB CDC blocking, truncating or resetting the board
- Home: NEW SECTION "USB, console and serial-port behaviour" (place after §12) or §3.6
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - CDC-01: HWCDC TX timeout rises to 100 ms on first host read; cable pulled, every print blocks 100 ms; loop gaps to 1812 ms
  - CDC-02: resizing TX buffer after begin() left tx_ring_buf NULL while the ISR runs; reboot loop on port open (9 of 30)
  - UART-TXBUF / OR-STAT: UART-bridge boards had a 0 B TX buffer; OnRxDone spent ~91 % printing at 115200 baud
  - S3 native-USB log: TX ring holds first ~256 B before host connects, then drops; "logs from boot" can be minutes late
  - G1-USB-REENUM: T-Deck native USB re-enumerated 63 times in 80 s, lost over half the [GW];rx lines
- Draft:
  - **Console output blocks or loses data:** a UART console with no TX ring blocks every print at the baud rate (87 us/byte at 115200: OnRxDone p50 77.9 ms -> 4.4 ms with a 2 KB ring); native USB CDC raises its TX timeout to 100 ms once a host reads and never lowers it, so a pulled cable freezes the loop on every print (MeshCom T-Deck cursor stalls; CDC-01); resizing the ring after `begin()` races the ISR (CDC-02); before a host attaches the ring holds only the first ~256 bytes. *Check:* console `setTxTimeoutMs(0)` and `setTxBufferSize()` once before the first `begin()`; no print path on a hot context without a bounded wait (nRF52: 20 ms on full FIFO); logs taken over USB are not evidence for what happened at boot or during re-enumeration, take the network console or open the port first and then reboot; measure `OnRxDone` time with debug flags off.
- Grep:
  - `grep -rnE 'setTxTimeoutMs|setTxBufferSize|CONSOLE_UART_TXBUF|HWCDC' src platformio.ini`
- Members: CDC-01; G1-USB-REENUM; up#104; up#1135 10 CDC-01; up#1135 10 CDC-02; (no id, from workflow-notes, L404); e0d5b1c9/OR-STAT; (no id, from rca-1, L538); (no id, from rca-1, L539); UART-TXBUF

### F1-20 Producer faster than the poll: UART drained on a slow timer into a small ring
- Home: §3.5 Queue Overflow and Lost Messages and §4.3 Unbounded Input from External Interfaces
- Status: extends (§3.5 covers queues, not UART RX rings)
- Rows: 9 | Yield: high
- Evidence:
  - GPS-01: 256 B ring drained every 3 s at ~140 B/s: ~165 B lost per cycle, sentences spliced; ~1/256 pass the 8-bit NMEA checksum
  - up#1125: UART read loop ran only every gps_refresh_intervall (up to 60 s): jumping fixes in km
  - up#455/464/465: stale 64 bytes of old data, fixed 1 s read window
  - GPS-01 fix: WZ_GPS_Feed() every loop pass, evaluation on its own timer; larger buffer rejected for RAM
- Draft:
  - **Slow drain of a fast byte stream:** a hardware RX ring (256 B Arduino default) drained on the evaluation interval (3 s up to 60 s) while the module sends 140 B/s overflows every cycle; spliced fragments pass an 8-bit checksum about 1 time in 256 and are committed as a real fix (MeshCom GPS-01: lon 0, Date 2015.14.00). *Check:* compute bytes/s x poll interval against ring size for every UART peripheral; split feed (every loop pass, no work) from evaluate (timer); validate sentences by full-frame checks plus plausibility (see F1-45), count discarded bytes, and expose the counter.
- Grep:
  - `grep -rnE 'setRxBufferSize|GPS_REFRESH_INTERVAL|WZ_GPS_Feed|available\(\)' src/gps_functions.cpp src/esp32`
- Members: GPS-01; GPS-uart; up#455; up#801; up#1125; GPS-01..04

### F1-21 Blocking baud scan or probe without watchdog feed; persisted enable makes it a boot loop
- Home: §3.4 Watchdog Timer Starvation and §13.1 Watchdog Configuration
- Status: extends
- Rows: 13 | Yield: high
- Evidence:
  - N-25: --gps on baud scan 8 x 1500 ms with no wdt feed, loopTask on TWDT 5 s: boot loop; --gps on persisted before crashing
  - up#1102 5.3: WZ_GPS_Init runs from a watched task and blocks without feeding: 12 s
  - N-26: RAK GPS detection failure not recorded, SetupUBLOX runs into the void (~9 s boot cost), two unbounded while(!Serial1)
  - B-9: readUBX sliding 500 ms idle timeout reset per byte is unbounded against a streaming module
  - row 493: scan stops at first valid sentence, 38400 first: 12,000 ms -> 321 ms
- Draft:
  - **Long probe on a watched task:** a hardware autodetect (baud scan over 8 rates x 1.5 s, UBX handshake) with no feed and no early exit exceeds the task watchdog, and because the enable flag was saved before the probe ran, every boot repeats it (MeshCom N-25: any node with `--gps on` boot-looped, USB reflash only; N-26; up#1102 5.3). *Check:* list every blocking probe reachable from `setup()`, a command handler or the loop with its worst-case duration; each feeds the watchdog or yields, stops at the first valid result, remembers a negative result, and is bounded by a total deadline; persist the enable flag only after the probe succeeded (or store a boot-attempt counter and fall back). Arm the task watchdog at the end of setup, not before the longest probe.
- Grep:
  - `grep -rnE 'detectBaudrate|GPSprobe|SetupUBLOX|WaitPause|readUBX' src`
  - `grep -rnE 'esp_task_wdt_(add|reset)|feedWatchdog|watchdog_feed' src`
- Members: N-25; N-26; N-GPS-NRF; B-9; CA-gpsbusy; TM-16b; 83; up#1102 5.3; TM-16/TM-11

### F1-22 Autodetect on noise or absence: argmax with no minimum, UART re-begin keeps the first setting
- Home: §25.1 Error Handling Completeness and §26.2
- Status: extends
- Rows: 10 | Yield: high
- Evidence:
  - B-15: baud detection bare argmax with no minimum; floating RX pin with no pull-up reports a phantom baud (one noise byte)
  - up#875: with no GPS attached 38400 baud is "detected" and GPSDEBUG lines are printed
  - N-25b: dead ISR variant; gps_functions.cpp:24 unconditionally overwrote GPS_BAUDRATE_SOFTCHECK on all boards
  - dec799a6: Adafruit Uart::begin() keeps the first baud so the 38400 probe never ran without Serial1.end()
  - N-25-A8: defensive GPSSerial.end() before re-detect commented out on T114/T-Echo, tolerance unknown
- Draft:
  - **Detection without positive evidence:** choosing the rate with the most characters accepts noise on a floating RX pin; the rule is a complete checksum-valid sentence (MeshCom B-15, up#875). Re-detect loops that call `begin(baud)` again without `end()` stay on the first baud on some cores (nRF52 Adafruit core, dec799a6). A hard-coded `#define` overwritten unconditionally makes the second branch unreachable on every board (N-25b). *Check:* each autodetect needs (a) a minimum evidence rule, (b) a negative-result path that reports `no device`, (c) `end()` before each `begin()`, (d) a bench test with the RX pin floating and with the device absent; B-15 was proven only as "no phantom baud" because the free RX pin read zero characters, not as "survives noise".
- Members: N-25-A8; #875; B-15; dec799a6; up#875; up#1102 5.4-5.6 B-15; N-25b; L76K-BAUD; (no id, from tools-tests, L398)

### F1-23 Peripheral wiring and module configuration wrong per board: swapped TX/RX, unpowered module, wrong port
- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: extends (§20.3 asks for hardware detection; no pin-by-pin check against schematic)
- Rows: 17 | Yield: high
- Evidence:
  - GPSV4-01: Heltec V4 GNSS never worked: RX/TX swapped, kit unpowered, sensor I2C on GNSS PPS/RESET lines
  - GPS-06 / up#837: T-Deck GPS RX/TX swapped by upstream a672d18b; self-wired modules silent (no NMEA on 8 baud rates)
  - Heltec V2 GPS on GPIO 3 (UART0 RX) blocks USB serial input; moved to 12/13
  - up#456 / up#531: u-blox config set the wrong port; GPS output function for the wrong UART
  - D4-PCAS03: t-deck-pro PCAS03 sentence checksum *26 where XOR is *02 (inert, call commented out)
- Draft:
  - **Wiring defined once, checked never:** UART RX/TX swapped, a module with its own enable/wake/reset pins never powered, the sensor bus routed to the module's PPS/RESET lines, a module pin on the console UART, or a vendor sentence with a hand-typed checksum all produce "module silent" with no error (MeshCom Heltec V4 GNSS, T-Deck, Heltec V2; GPSV4-01, GPS-06, up#456, D4-PCAS03). Unpowered modules also get back-fed through TX/RESET (GPSV4-01). *Check:* per board, take each pin from the vendor schematic or reference firmware, not from a neighbour board; assert module power-enable and reset are driven, and the module is released on `--gps off` and deep sleep; compute sentence checksums in code, never literal; keep a fallback scan on the old pin order when a pin swap ships (GPS-06).
- Members: (no id, from archive-other-2, L34); GPSV4-01; GPS-06; D4-PCAS03; 88efc017; up#456; up#531; up#562; up#1125; up#1277 1.5; GPSV4-CAUSE; up#837

### F1-24 Variant cloned from the nearest board keeps wrong pins, polarities and macros
- Home: §20.3 Firmware/Hardware Compatibility Matrix and §20.5 Compile-Time Configuration Drift
- Status: extends
- Rows: 21 | Yield: high
- Evidence:
  - GPIO-06 / d1ec388e-gpio06: T-Deck Pro keyboard INT 46 copied from T-Deck clashes with BOARD_LORA_EN 46, correct is 15
  - GPIO-09 / 90ece48c: eight T-Deck pin copies inside the T-Deck Pro variant; #error guard added
  - up#327: E22-DevKitC-1-N16R8 config had VEXT, battery and LoRa pins of other boards, duplicate I2C pin define
  - LED-13/15/16: BOARD_LED 38 bit-bangs the WS2812 line; T-Echo LED macros on touch pin and power enable; T114 fake LED
  - up#647: Heltec V2.1 Wire.setPins block commented out, I2C OLED autodetect fails (error 263)
- Draft:
  - **Board variant is a copy, so every wrong value is inherited:** a new variant created from the closest board keeps its pin numbers, enable lines, polarity, ADC factor and macros; the result is two functions on one pin (keyboard IRQ on the radio-enable line), a LED macro that drives a power-enable or touch pad, a pin that is PSRAM data on the R8 module, or a missing `Wire.setPins` (MeshCom T-Deck Pro, T-Echo, T114, E22-S3, Heltec V4; GPIO-06, GPIO-09, LED-13/15/16, up#327, up#647). Hand-maintained `configuration.h` files had no pin-conflict check in the build (row 431). *Check:* for each variant, diff against its clone source and justify every shared value; run a pin-uniqueness `static_assert` table (`pin_board.cpp`) that fails when two roles share a GPIO; treat every `BOARD_*` pin that equals a radio, flash, PSRAM, strap or USB pin as a finding. Build every env, including the ones nobody has on the bench (T5 never compiled, LORA_DIO1 undefined with only `#warning`).
- Grep:
  - `grep -rnE '#warning' src variants   # fatal under -Werror`
  - `grep -rnE 'static_assert' src/pin_board.cpp   # pin-conflict table`
- Flags/tools: static_assert on pin tables; `-Werror` on `#warning`.
- Members: GPIO-06; LED-13; LED-15; LED-16; d1ec388e-gpio06; up#51; up#108; up#354; up#647; up#1235 3.1; up#1235 2.5; up#1277 1.6; LED-13/15/16/17; (no id, from archive-other-2, L431); GPIO-09; WX01-C3; T5-01; LED-17; 90ece48c-gpio09; up#327

### F1-25 Sensor value scaling, units, offsets and driver parameters wrong
- Home: §19.1 Implicit Narrowing Conversions (or §25.2 Magic Numbers) and §26.2
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - up#469: BMP280 plus AHT20: 64-bit pressure 100x too large (Pa vs hPa)
  - up#478: BMP390 altitude 1652 m at start (true 270 m) until the sensor settles
  - TEMP-OFFSET / 45d6ef14: temperature offsets had no effect on AHT20, ignored by SHT21, BME680 offset unimplemented
  - WX-01: LTR390 MEAS_RATE, resolution range and wfac wrong; UVI = counts / (2300 x gain scale)
  - up#279: analog input reads 0.00 V and freezes the OneWire value until both are toggled
- Draft:
  - **Driver arithmetic not checked against the datasheet:** unit mix-ups (Pa vs hPa), settle time ignored, a configured offset applied in some drivers only, wrong gain/resolution tables, a sensor with a start-up transient reported at once (MeshCom BMP280/AHT20, BMP390, LTR390; up#469, up#478, TEMP-OFFSET, WX-01). *Check:* each driver has a pure conversion function with hand-computed datasheet vectors (`test_ltr390_calc` model); configured offsets are applied in one shared helper, with a test per sensor; sensors with a settle time suppress output until stable; each unit is in the variable name.
- Members: WX-01; 45d6ef14; up#469; up#478; up#279; WX-01 / up#999; TEMP-OFFSET

### F1-26 User-settable pin accepted without a reserved-pin policy (radio, flash, crystal, strapping, USB, PSRAM)
- Home: §16.1 Atomic Configuration Updates / §4.3 (input validation) and §20.3
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - RAK-PIN-01: --button gpio 1 took the 32 kHz crystal pin; FreeRTOS tick died in first delay(); reflash kept it (bricked)
  - GPIO-01: pin setters accepted radio, flash, display, GPS pins; wxWindPinOk accepts strapping pins, test asserts 12 allowed
  - GPIO-03/04: T5 and RAK4631 radio pins and T-Deck Pro BOARD_LORA_EN 46 not reserved HARD
  - GPIO-01-release: gpio release on any pin with master off reached LoRa CS / UART / flash pins
  - ea425785-F10: strapping pins accepted for the beeper at load
- Draft:
  - **Pin assignment from user input, no board map:** every console, web, RM and BLE setter that stores a GPIO (button, 1-Wire, analog, anemometer, beeper, relay) must go through one policy that knows, per board, the HARD pins (radio CS/IRQ/RST, flash, PSRAM, crystal, USB, console UART, power-enable) and the strapping pins, and refuses them; without it one command bricks the node and a persisted bad pin survives reflash (MeshCom RAK4631 crystal pin: RAK-PIN-01; GPIO-01, GPIO-03/04). Stored values are re-validated at load (repair, not trust). *Check:* grep every `--*gpio`/`pin` setter and the web/RM equivalents and confirm each calls the policy (a nRF52 path had none); the reserved lists live in one translation unit (an ODR/macro leak of a pin header refused WisBlock pins on RAK, GPIO-01-ODR); `static_assert` the tables; a release/free operation touches hardware only for a pin it holds.
- Grep:
  - `grep -rnE 'pinCanAssign|pin_policy|mcPinReservedNrf52840|kHard' src`
  - `grep -rnE '\-\-(button|onewire|analog|windpin|owgpio|beeper)[ a-z]*gpio|node_.*gpio' src`
- Members: GPIO-03; GPIO-04; RAK-PIN-01; GPIO-01-release; GPIO-05; GPIO-02; GPIO-03/04; ea425785-F10; 6419ac6b; 29112ca7; 62fa55c4; 4809fb6e; GPIO-01; - test_pin_policy; WX-01/GPIO-01; GPIO-01-ODR; GPIO-01-alias; up#1281 1.2; GPIO-01 Part B

### F1-27 One pad, two owners: LED, OneWire, I2C and radio lines on the same GPIO
- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - LED-04 / FH-LED: T-Beam GPIO4 is both BOARD_LED and OneWire/DHT; heartbeat toggled it every 2 s and boot forced it OUTPUT
  - LED-13: T-ETH-Elite BOARD_LED 1 is MODEM_RI; S3 DevKitC LED 38 is the NeoPixel data line
  - row 387 board_led: LED heartbeat must yield while OneWire owns the pin
  - GPSV4-01: sensor I2C placed on GNSS PPS/RESET lines (GPIO 41/42)
- Draft:
  - **Compile-time exclusion of a shared pad is not enough:** a pad used by a status LED on one board and by a sensor bus on the same board (T-Beam GPIO4) is driven by whichever code runs last; `--board led on` wrote the pad while OneWire owned it (MeshCom LED-04, FH-LED). *Check:* for each pad assigned to two roles, a run-time guard (`boardLedPinFree()`) at every write, a user-visible refusal (`err pinbusy`), and a unit test with both features enabled; a pad with no LED fitted is never reported free.
- Members: FH-LED; LED-04; 55ad3b42; LED-04/LED-11

### F1-28 Pin sentinel values: 0, 99, ULONG_MAX and "unset" read as a real pin or a real value
- Home: §19.3 Enum and Boolean Type Safety and §2.5 Null Pointer Dereference (add sentinel class)
- Status: extends
- Rows: 7 | Yield: medium
- Evidence:
  - up#386 / up#392: analogcheck default GPIO99 read a non-ADC pin: Guru Meditation StoreProhibited / boot loop; guard lost again in a later merge
  - ADC-01: "Pin 99 is not ADC pin!" log storm with unset GPIO
  - GPIO-01 (365): button on GPIO 0 shown as none
  - a229ec7d-gpio0: weather-button gate never saw the E290 GPIO 0 analog pin through pinBoardEffective()
  - GPS-SKY-AGE: TinyGPS++ age() returns ULONG_MAX without fix, printed 4294967 s
- Draft:
  - **Sentinel collides with a legal value:** GPIO 0 is a real pin (BOOT, analog on E290) and 99 or -1 is the unset marker; code that tests `pin > 0`, `pin < 99` or `#if defined(ANALOG_PIN)` mis-handles one end (MeshCom analogcheck on pin 99 crashed with StoreProhibited, then regressed in a merge; E290 GPIO 0 invisible to the button gate). Library "invalid" sentinels (`age() == ULONG_MAX`) printed as numbers (GPS-SKY-AGE). *Check:* one `PIN_NONE` constant and one `pinIsValid()` helper per board; every `analogRead*`/`pinMode` call is behind it; regression test with pin = 0, 99 and the board's last valid pin; formatters test the library's invalid value before dividing.
- Grep:
  - `grep -rnE 'ANALOG_PIN|>= *99|<= *0 *\|\|' src`
  - `grep -rnE '\.age\(\)' src`
- Members: GPS-SKY-AGE; a229ec7d-gpio0; up#386; up#392; BULK-A1-E290; BULK-A3b-rework; ADC-01 (point 188)

### F1-29 Floating ADC divider without a cell: no-battery detection, hysteresis and hot-plug
- Home: §26.2 Stub and No-Op Handlers That Report Success and §20.3
- Status: new
- Rows: 19 | Yield: high
- Evidence:
  - BAT-01: floating VBAT divider read 3716-4886 mV, 1.17 V jumps, shown and beaconed (/B=) as jumping percent
  - BAT-03: 100 ms divider window (red-LED fix) regressed detection; node on USB claimed 100 % in 95 of 104 beacons
  - BAT-05: re-arm needed 10 samples (~5.5 min); cell hot-plugged into running node read 0 V
  - BAT-LED / BAT-01 release row: Heltec divider always on, red LED lit 30 s without battery
  - row 119: threshold 300 mV set on one Heltec V3; V4/Stick/E213/Wireless Paper unmeasured
- Draft:
  - **Battery measurement without a battery:** with the cell absent, a divider input floats (or a charger output sawtooths 3.6-4.9 V), a single read lands at a random phase and reports a plausible voltage, so the node says 100 % and beacons it (MeshCom Heltec V3: 95 of 104 beacons, BAT-03). Fixing one symptom (LED lit by an always-on divider) broke the detector (fix-of-fix). *Check:* the detector uses a spread over N reads (8 reads 2 ms apart, spread over a measured limit = absent), absent/present streaks with hysteresis, re-arm on hot-plug in minutes not hours; the 'no battery' state is a separate field, never 0 % or 100 %; the threshold is measured per board family (record n boards) and the test replays the captured sawtooth. Bench with USB attached never exercises battery-boot paths: also run on cell only.
- Members: BAT-03; BAT-05; BAT-NOISE; BAT-02; BAT-01; BAT-05b; BAT-LED; BAT-01/02; e7258f98-bat; up#1115 5.1 BAT-01/02; BAT-01/TM-38; BATT-03; (no id, from campaigns-2, L470)

### F1-30 ADC chain constants wrong: divider factor, attenuation, polarity, calibration, copied from another board
- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - up#1124/up#1116/up#1119: Wireless Stick V3 ADC_MULTIPLIER 4.9245 copied from Vision Master E213, real 4.13; node said no battery
  - up#926: ADC attenuation 11 dB (~4.3 V) too low for an 8.4 V pack on T-Beam 1W
  - ADC-POLARITY: #if defined(BOARD_HELTEC_V31) names a macro defined nowhere, all V3 driven active-HIGH; polarity now measured at boot
  - up#480: analogReadMilliVolts has no eFuse calibration on S3, returns 0..1100 mV; analogReadRaw 12 bit
  - up#380: E22 S3 divider factor does not match 47k+10k (5.7)
- Draft:
  - **Battery ADC constants not derived from the schematic:** the divider ratio, attenuation, control-pin polarity and the S3 calibration are board facts; copying a neighbour's value gives a reading outside the plausibility band and the node silently drops `/B=` (MeshCom Stick V3, E22 S3, T-Beam 1W). *Check:* for each board, compute `V_adc_max = V_batt_max / ratio` against the attenuation range; keep the factor, attenuation, control pin and polarity in the variant with a schematic reference; where a probe decides polarity, measure at boot with a margin test (900 vs 1-4 counts) and treat an equal-noisy pair as a fixed divider (up#1116); test a plausibility rejection counter so a wrong constant is visible.
- Members: up#1124; up#43; up#926; up#1116; up#1124/up#1116; ADC-POLARITY; up#1119; up#480; up#380

### F1-31 Low-battery and undervoltage guard: wrong scale, disabled globally, or no guard
- Home: §13.2 Crash Recovery and Logging (add power-fail bullet) or NEW SECTION "Power, battery and sleep"
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - up#1053: low-voltage deepsleep off for all boards after one board scaling error (2S pack vs 4.2 V BAT_MAX_VOLTAGE)
  - TBEAM1W-UVLO-01 / 20f945bd: 2S pack discharged below 6.62 V, deep-discharge damage; latch must survive resets
  - up#662: remote solar node stuck in unrecoverable brown-out state, no low-voltage hysteresis
  - AU-R-09: battery floor 3600 mV checked only for auto-download; manual apply reboots without voltage check
  - F8-13: battery-triggered deep sleep with two diverging battery implementations and no threshold test
- Draft:
  - **Guard disabled instead of corrected:** one board's scaling error (a 2S pack judged against the 4.2 V curve) made the node deep-sleep on a full battery; the "fix" disabled the guard for every board and left no deep-discharge protection (MeshCom T-Beam 1W: up#1053, TBEAM1W-UVLO-01). A guard also needs the reverse path: the sag during TX must not trigger it (debounce 60 s, settled EMA only), USB (reading 0 mV or below 5000 mV) must never keep the node asleep, the latch survives resets, timer-wake recovery re-checks. *Check:* each board declares cell count and thresholds; the guard is opt-in per board with a unit test per band; every action that reboots or erases (OTA apply, flash write) checks the voltage floor on every entry path, not only the automatic one; deep discharge below the cell limit is a finding.
- Members: up#1053; TBEAM1W-UVLO-01; 20f945bd; up#1152; TBEAM1W-PWR-02/UVLO-01; up#662; #1053 / TBEAM1W-UVLO-01; F8-13; AU-R-09

### F1-32 RF output power units, PA tuning and supply-dependent output
- Home: §7.4 RF Denial of Service Resilience (or new "RF front-end" bullet in §20.3)
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - TBEAM1W-PWR-02: PA compresses and folds back with supply: P1dB at setting 15 on USB, ~18 at 7.2 V; 22 reduces output
  - TBEAM1W-PWR-01 / up#1301: boot sets the PA without RadioLib paOptTable, runtime path uses it: output differs before/after first radio command
  - up#907: setOutputPower(power) with default optimize flag uses a PA LUT; real power differs
  - up#883: firmware limits SX1262 to 2..22 dBm, chip allows -9..22
  - T-Deck configuration.h CURRENT_LIMIT 240: SX1262 OCP range 0-140 mA, RADIOLIB_ERR_INVALID_CURRENT_LIMIT, endless boot loop
- Draft:
  - **Power setting is not output power:** the dBm value passed to the radio driver is mapped through chip- and board-specific tables; a PA compresses and folds back with a weak supply, boot and runtime paths using different tables give two outputs for one setting, and a config constant outside the chip's range hangs boot (MeshCom T-Beam 1W, T-Deck; TBEAM1W-PWR-01/02, up#1301, up#907). *Check:* one `rfApplyOutputPower()` for boot and runtime; per-board cap by supply band with hysteresis and the stored setting never rewritten by the cap; every radio config constant checked against the datasheet range with the return code of each RadioLib call handled; measure output on the bench at each supply band and record the monotonic curve.
- Grep:
  - `grep -rnE 'setOutputPower|setCurrentLimit|CURRENT_LIMIT|paOptTable' src variants`
- Members: (no id, from archive-other-2, L33); TBEAM1W-PWR-02; TBEAM1W-PWR-01; 3f622b24; up#883; up#907; up#1301; up#1316 1.14 (#1301)

### F1-33 Deep-sleep wake source: floating or held pin, missing pull-up, strapping pin
- Home: NEW SECTION "Power, battery and sleep" (place after §12)
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - DS-03: long press fires at 800 ms with button held; ext1 ANY_LOW already true at sleep entry; reboot (RESET_REASON=5)
  - SLEEP-PULLUP-01 / up#1341: wake pin armed with no pull-up unless --button on; floating pin wakes at once
  - sleep_wake_pull.h: GPIO12 (MTDI strapping) must not get the pull-up held through sleep; can select 1.8 V flash I/O
  - up#1140: with --button off the pin floats LOW on RAK WB_IO6, release wait burned its full 10 s bound
  - identity-guard-dtr: DTR on CP2102 is GPIO0, held DTR was a PRG long press; DK5EN-1 found in deep sleep
- Draft:
  - **Wake source that is already true:** arming a GPIO as wake-on-LOW while the button is still held (a long-press handler fires while the finger is down), or while the pin floats because the input was never configured (`--button off`), wakes the chip immediately: the node reboots instead of sleeping (MeshCom DS-03, SLEEP-PULLUP-01). A pull-up applied to a strapping pin and held through sleep can break the next boot (GPIO12). *Check:* before entering sleep wait for release with a bound and debounce (10 s + 100 ms used), gate every pin read on the feature flag, set `INPUT_PULLUP` plus the RTC pull-up before arming unless an external pull-up exists, exclude strapping pins, and test a wake cycle per board with the button held and with the feature off. Bench tools that hold DTR/RTS can press the same pin (identity-guard-dtr).
- Grep:
  - `grep -rnE 'esp_sleep_enable_ext[01]_wakeup|esp32WaitButtonRelease|rtc_gpio_pullup_en|systemOff' src`
- Members: HELTEC-LONGPRESS; up#1341 SLEEP-PULLUP-01; DS-03; SLEEP-PULLUP-01; d917867c-1341; up#992; up#1341; up#1140 1; up#1346 1.9 (#1341); #1341

### F1-34 GPIO hold survives wake, or is missing: peripheral rails and chip selects latched in the wrong state
- Home: NEW SECTION "Power, battery and sleep"
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - DS-02: gpio_hold_en(PIN_LORA_NSS) before deep sleep, no gpio_hold_dis() on boot: SX1262 CS never LOW, radio dead until power cycle
  - up#1135 1 / point 199: held TDECK_POWERON, backlight, RADIO_LDO_EN stayed LOW after wake: T-Deck without SD/keyboard/LoRa
  - HV4-VEXT-01: Vext GPIO36 (non-RTC pad) set HIGH before sleep but never held (needs gpio_deep_sleep_hold_en)
  - 33f3d446-fan: FAN_CTRL GPIO41 latched at pre-sleep level, fan stayed on; GPS_EN GPIO16 neither driven low nor held
  - GPSV4-01: deep sleep back-fed the unpowered GNSS kit via TX 38 and reset 42
- Draft:
  - **Hold state across the sleep/wake boundary:** `gpio_hold_en()` survives the wake reset and nothing released it, so a chip select or power-enable stayed latched and the radio, SD or keyboard died until power was removed (MeshCom Wireless Paper/E213 NSS, T-Deck POWERON; DS-02, point 199); the opposite error, a rail on a non-RTC pad not held, leaves the peripheral powered or floating through sleep (Heltec V4 Vext, T-Beam 1W fan; HV4-VEXT-01, 33f3d446). *Check:* every `gpio_hold_en` / `gpio_deep_sleep_hold_en` has a matching release before the pin is reconfigured at boot; per pad, state in the board table whether it is an RTC pad (hold works) or digital (only deep_sleep_hold); list outputs at sleep entry (fans, GPS enable, LDO, PA) and force each to its off level before holding; bench the wake cycle and measure sleep current. Field reports with a timer wake that worked pre-fix show the hold probably never survived: do not claim a verified fix without a wake-cycle test.
- Grep:
  - `grep -rnE 'gpio_hold_(en|dis)|gpio_deep_sleep_hold_(en|dis)' src`
- Members: HV4-VEXT-01; DS-02; GPSV4-01; GPSV4-vext; 199; 33f3d446-fan; up#1135 1; POINT-200; DS-HOLD (point 199); DS-02 (point 200)

### F1-35 Deep-sleep entry leaves radio, display, PMU rails, LED or beeper active
- Home: NEW SECTION "Power, battery and sleep"
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - DS-01 / up#962: --deepsleep with no wake source on non-eink boards; LoRa in RX, OLED lit, T-Beam PMU rails on
  - DS-NRF (point 198): RAK4631 --deepsleep no-op (esp call excluded); T114 soft-off with live BLE/radio/USB; Uart::end() on a never-begun port spins forever
  - LED-01: RM chgled override survived --deepsleep: steady LED all sleep, battery drain
  - bulk-F5 / BULK-A3c-rework: deep-sleep branch skipped beepSleep(); fix first placed after loraToSleep()
  - up#1135: Wireless Tracker rail-off guard tested a macro no variant defines
- Draft:
  - **Incomplete power-down:** a sleep command that calls the SoC sleep primitive without quiescing peripherals draws mA to tens of mA (MeshCom DS-01: radio in RX, OLED lit, PMU rails on), a platform branch can be a no-op (RAK4631), a `Serial1.end()` on a never-begun port hangs, and a runtime override (LED, beeper) outlives the sleep. *Check:* one `enterDeepSleep()` per MCU family with an ordered list: radio to sleep, display off, PMU rails off, user outputs to off level (LED, beeper, fan), UART drained and closed only if begun, wake source armed (F1-33), holds applied (F1-34); every board has a row in a table (done / not applicable); bench sleep current per board, and `--info` after wake shows the reason.
- Members: up#962; up#962-nrf52; DS-01; BULK-A3c-rework; BULK-A3c-a4; LED-01; LED-12; 198; bulk-F5; up#1135 1 (issue #962); up#1135 1; DS-01 (point 197, up#962); DS-NRF (point 198)

### F1-36 I2C electrical classics: missing pull-ups, clock stretching, level shifting
- Home: §6.2 I2C Bus Hanging
- Status: extends (§6.2 names clock stretching only)
- Rows: 0 | Yield: low
- Evidence:
  - none in MeshCom history; general C/C++/embedded knowledge
- Draft:
  - **I2C electrical basics (no MeshCom instance):** a bus without external pull-ups works on a bench breakout and fails on a custom board; a 3.3 V master with a 5 V sensor needs a level shifter; a slave that stretches the clock (BME680, CCS811, some touch controllers) needs a clock-stretch timeout on the master, and ESP32 hardware I2C has a limited stretch window. *Check:* confirm pull-up values and presence in the schematic for each bus, the pull-up voltage rail against every device's maximum, and set the stretch timeout (`Wire.setTimeOut`) beyond the slowest device; test with a slow-slave stub.
- Members: none (classic, no rows)

### F1-37 nRF52 task model: equal-priority tasks, tiny stacks, filesystem writes in the timer task
- Home: §12.1 nRF52840 SoftDevice Constraints (add "task model") and §2.3 Stack Overflow in FreeRTOS Tasks
- Status: extends
- Rows: 9 | Yield: high
- Evidence:
  - N-16: LORA and loop tasks (prio 1) swap at any instruction; shared multi-step state unprotected; taskENTER_CRITICAL froze the tick that SX126xWaitOnBusy needs
  - C13 / N-22: nRF52 loop task 4 KB / timer task 1 KB; sendMessage under checkSerialCommand reached watermark 0, reboot 2-4 s later
  - workflow note: writing LittleFS/InternalFS from the timer-service task causes a boot loop (reproduced)
  - dm-store-F5: ACK path believed to run in a 1 kB timer task; actually a 16 kB _lora_task, stale comment remains
  - ETH-06b: no hardware watchdog on nRF52
- Draft:
  - **nRF52 execution contexts differ from ESP32:** the loop and LORA tasks share priority 1 and preempt each other at any instruction (so "the LORA task has higher priority" is false); the loop stack is 4 KB and the timer-service task 1 KB; filesystem and flash writes from the timer task boot-loop the board; there is no armed hardware watchdog; `taskENTER_CRITICAL` around radio waits freezes the tick (MeshCom N-16, C13, N-22). Comments about contexts go stale in both directions (dm-store-F5). *Check:* for every function reached from `OnRxDone`, timer callbacks and BLE callbacks, record the actual task and its stack size (read the task creation, not the comment); big locals under `NRF52_SERIES` are static, `-Wvla`, `-fstack-usage` plus a stack-watermark gate; critical sections contain no waits, allocations or prints (use `vTaskSuspendAll`/single writer); flash and FS access only from the loop task.
- Grep:
  - `grep -rnE 'xTaskCreate|taskENTER_CRITICAL|vTaskSuspendAll|save_settings\(' src/nrf52 src/lora_functions.cpp`
  - `grep -rnE 'ARDUINO_LOOP_STACK_SIZE|configMINIMAL_STACK_SIZE|configTIMER_TASK_STACK_DEPTH' platformio.ini variants`
- Flags/tools: Compile with -fstack-usage and a stack-budget script; INSTRUMENT builds with stack_hwm.
- Members: dm-store-F5; N-16; ETH-06b; C13; P-05; ETH-03 / ETH-02b; (no id, from workflow-notes, L401); (no id, from workflow-notes, L402)

### F1-38 nRF52 toolchain semantics: newlib-nano printf and -Ofast (-ffast-math)
- Home: §25.3 Compiler Warnings and §19.1
- Status: new
- Rows: 2 | Yield: medium
- Evidence:
  - workflow note: newlib-nano printf: %lld/%llu print literal ld/lu; a settings store wrote every number as ld and lost config one reboot later
  - workflow note: nRF52 -Ofast = -ffast-math: isnan()/v!=v folds to false; NaN sentinel unusable
- Draft:
  - **Platform libc and optimiser differ from the host:** newlib-nano has no 64-bit `printf` (`%lld` prints `ld`), `uint32_t` is `long unsigned` so `%u` fails `-Werror=format` on nRF52 only, and `-Ofast` implies `-ffast-math`, which folds `isnan()` and `v != v` to false (MeshCom: a settings store wrote every number as literal `ld` and lost configuration one reboot later). *Check:* no 64-bit printf formats; use `PRIu32`; no NaN sentinels, use a finite out-of-range value plus a range check; run the host tests with `-O2 -ffast-math`; build one nRF52 env for every new printf line.
- Grep:
  - `grep -rnE '%l?ll[du]|isnan\(|!= *\w+\)' src | head`
  - `python3 tools/nano_printf_lint.py   # in-tree lint`
- Flags/tools: -Wformat; nano_printf_lint.py; host env with -ffast-math.
- Members: (no id, from workflow-notes, L407); (no id, from workflow-notes, L408)

### F1-39 nRF52 internal flash and LittleFS: erase page cache, rename onto existing, torn write
- Home: §12.2 nRF52840 Flash Write Safety
- Status: extends (§12.2 mentions power-loss protection only)
- Rows: 5 | Yield: high
- Evidence:
  - rm-storage-missed1: Adafruit core erases through a 4 kB RAM page cache so a power cut blanks up to 32 neighbouring 128 B blocks, possibly both slots and the directory
  - neo-16/17: writeFileAtomic() LittleFS rename reported failure although the move completed; retry failed on missing source
  - rm_hwm: shared temp-then-rename helper failed its rename onto an existing small file on every save on RAK4631
  - N-12: flash_reset() did not invalidate init_flash_done; size check formatted and rebooted; two incompatible settings layouts
  - DS: RM counter persisted before command execution (1cab9347)
- Draft:
  - **Flash filesystem guarantees are weaker than assumed:** erase through a RAM page cache voids littlefs' torn-write guarantee; `rename` onto an existing file fails or reports a false negative on this core; a format-on-size-mismatch loses settings (MeshCom nRF52 RM counter files, settings, N-12). *Check:* design every persistent record so that "both copies invalid" is a safe state (fail closed, read-back after write, two slot files written in place, load takes the max); verify an actual rename/overwrite on the target core in a test; after a reported failure check the file content before retrying; never format automatically on a size check without a backup path.
- Grep:
  - `grep -rnE 'LittleFS|InternalFS|writeFileAtomic|lfs_rename' src`
- Members: rm-storage-missed1; N-12; neo-16/17; 1cab9347; (no id, from rest-1, L370)

### F1-40 nRF52 bootloader and DFU hand-off: SoftDevice calls from the wrong context
- Home: §12.1 nRF52840 SoftDevice Constraints
- Status: extends
- Rows: 5 | Yield: medium
- Evidence:
  - N-19: --dfu hung between app and bootloader; reset_mcu() in the Adafruit core runs sd_softdevice_disable() first
  - RAK-DFU-01: 1200-baud touch calls enterSerialDfu() (serial only), double reset re-enumerates as application
  - up#1102 4.11: from the loop task the board hung with CPU stopped; fix: GPREGRET via sd_power_gpregret_set plus NVIC_SystemReset after Serial.flush()+delay(300)
- Draft:
  - **Reset into the bootloader through the library path hangs:** the core's `reset_mcu()` disables the SoftDevice first and hangs when called from the loop task; the documented path is `sd_power_gpregret_set` then `NVIC_SystemReset` after flushing the serial port (MeshCom `--dfu`, N-19). The 1200-baud touch reaches a serial-only DFU, not UF2 (RAK-DFU-01). *Check:* every SoftDevice call (`sd_*`) names the context it is allowed in; the reset path uses the SoftDevice-documented sequence; a bench test per board enters the bootloader from the console and from the 1200-baud touch.
- Grep:
  - `grep -rnE 'sd_softdevice_disable|sd_power_gpregret|NVIC_SystemReset|enterUf2Dfu|enterSerialDfu' src`
- Members: N-19; RAK-DFU-01; up#1102 4.11 N-19

### F1-41 ESP32 link-region budgets: IRAM, DRAM and flash headroom vanish per board
- Home: §2.1 Heap Fragmentation / §18.3 Build Warning Audit (add link-region check) and §20.5
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - R2-linkregions / P-03: one strtok_r (122 B) overflowed IRAM on ttgo_tbeam while PlatformIO printed a low RAM percentage; strptime costs 2265 B
  - MEM-04: ttgo_tbeam IRAM headroom 4972 B, E22 4028 B (below a 4096 B watch line)
  - iram-is-not-ours: src/ 0.0 % of iram0_0_seg but one libc call pulled 124 B in; -mfix-esp32-psram-cache-issue linked 4.4 kB
  - F4-8: ttgo_tbeam iram0 28 B free; a runtime board-descriptor refactor would remove dead-code elimination those boards depend on
  - P-07 / DM-14: RAK at 81-96 % flash; BOARD_FLASH_MAX_PCT=95 in the gate
- Draft:
  - **Link-region exhaustion hides behind the aggregate RAM figure:** a classic-ESP32 env can have 20-30 B of IRAM free while the tool reports a low RAM percentage; one new libc call (`strtok_r`, `strptime`) or a PSRAM-cache workaround flag moves the image over the limit (MeshCom ttgo_tbeam, E22-DevKitC; R2-linkregions). The development board (Heltec V3, ~213 kB free) hides the regression. *Check:* read `iram0_0_seg` / `dram0_0_seg` / flash from `firmware.map` for every env in the gate and fail below a watch line (4096 B); keep a per-board free-bytes table; prefer `strchr`-style code over libc parsers on classic ESP32; review any change that turns compile-time board constants into runtime descriptors.
- Grep:
  - `pio run -e <env> -t size ; grep -E 'iram0_0_seg|dram0_0_seg' .pio/build/<env>/firmware.map`
- Flags/tools: ram_snapshot gate; BOARD_FLASH_MAX_PCT.
- Members: MEM-04-THEORY; DM-14; MEM-04; R2-linkregions; P-03; P-07; F4-8; (no id, from workflow-notes, L413)

### F1-42 Premise stated for one platform and used for the other: ESP32 and nRF52 twins diverge
- Home: §17.6 Duplicate and Divergent Implementations (DRY Safety) and §12.3 ESP32 Dual-Core Safety
- Status: extends (§17.6 has no platform-premise check)
- Rows: 13 | Yield: high
- Evidence:
  - CSMA-03 / CSMA-03b: nRF52 CAD asynchronous, TX decision in a later loop pass doubles the blind window vs ESP32 blocking scanChannel()
  - up#791: OnHeaderDetect does not fire reliably on nRF52, so rx airtime always 0 ms
  - up#790: node_bw/node_cr sent raw over BLE; nRF52 SX126x library uses index encoding
  - PING-NRF-01 / PONG-RX-01: nRF52 ping loop never reads the ping budget
  - RAK-NETMODE-01: --info printed Mode:WiFi on RAK on LAN (node_netmode nothing sets on nRF52)
- Draft:
  - **Platform twin with a different premise:** the ESP32 radio path is synchronous and the nRF52 path asynchronous (CAD result read in a later pass), the nRF52 library encodes bandwidth as an index, a header interrupt that fires on ESP32 does not on nRF52, and a status field set by ESP32 code is never set on nRF52 (MeshCom CSMA-03, up#790, up#791, RAK-NETMODE-01, PING-NRF-01). *Check:* for each user-visible value and each radio-timing step, find both implementations and the library under each and compare units, encoding and timing; a fix landing on one platform needs the twin edit or a documented "not applicable"; extract the decision into a shared pure header with one test run for both; the bench pair of two ESP32-S3 nodes cannot observe nRF52-only behaviour, add the RAK to the test.
- Members: TXM-03; RTC-06; CSMA-03; CSMA-03b; PING-NRF-01; RAK-NETMODE-01; GPS-10; CONF-ESP32; GPS-11-gaps; up#790; up#791; PONG-RX-01; (no id, from rca-1, L322)

### F1-43 Serial-port open, DTR/RTS and boot-strap lines reset or mode-switch the board
- Home: NEW SECTION "USB, console and serial-port behaviour"
- Status: new
- Rows: 18 | Yield: medium
- Evidence:
  - TD-17: every reset seen on a native-USB S3 was USB_UART_CHIP_RESET from opening the port with DTR low
  - WF-02 / flasher.js:563: listen() left native S3 at DTR1/RTS0 (download flag armed); any reset boots the ROM
  - identity-guard-dtr: DTR held on Heltec CP2102 is GPIO0 = PRG long press; node found in deep sleep
  - TRK-02: web flash then TRACK on; CP2102 auto-reset pulling GPIO0 low hypothesis, 80 replays 0 events (not reproduced)
  - BENCH-PITFALLS: RAK4631 silent unless dtr=True and re-enumerates on --reboot; T-Deck Plus resets on every port open
- Draft:
  - **Control lines are not passive:** opening a serial port resets ESP32 boards, native-USB S3 enters the ROM when DTR/RTS are left at 1/0, CP2102 DTR drives GPIO0 (a user button), and RAK4631 stays silent without DTR (MeshCom bench and web flasher: TD-17, WF-02, identity-guard-dtr). A hypothesis that a tool presses a button (TRK-02) needs a replay count before it is accepted. *Check:* tools set DTR/RTS explicitly per port type and leave DTR0/RTS0 on exit; `lsof` before opening; one holder per port; a bench harness waits for a boot marker and runs identity probes once; use the network console for long logs; any user-visible "button" GPIO is checked for being a bridge-driven strap.
- Members: (no id, from archive-other-2, L30); WF-01; WF-02; TRK-02; e0cc524a/WF-03; 3f446720/WF-01,02; BENCH-PITFALLS; (no id, from rca-1, L319); identity-guard-dtr; TD-17; (no id, from campaigns-2, L466); (no id, from campaigns-2, L468); f56b1f80/WF-05; 0968cccf; cl-serial-open-reboot; rak-flash-port

### F1-44 PMU and charger state: chip variants, ADC enables, failed-read sentinels
- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - BAT-04-w0a: plan assumed AXP192 battery-current ADC enabled; enableBattVoltageMeasure ran only in the AXP2101 branch
  - BAT-04-rework: enabling VBUS ADC would make a cell-less T-Beam stop showing "USB"; currents above 4095.5 mA must leave ma_valid false
  - BAT-04 (test): AXP192-only static_cast must sit behind getChipModel()==AXP192; AXP2101 has no battery-current ADC
  - CHG-01: upstream bCHARGE_LED defaults false and setChargeLedOn(false) at every boot so AXP192 T-Beams go dark
  - row 566: T-Beam image on a v1.2 board answers PMU id 12 whatever its radio; alias table can point at the Supreme
- Draft:
  - **PMU family differences:** AXP192 and AXP2101 differ in which ADC channels exist and which must be enabled; code written for one reads zero or garbage on the other, a failed read can look like a valid maximum, and enabling a channel changes another feature's detection (cell-less T-Beam showed no "USB"). *Check:* a table PMU chip x feature (voltage, current, VBUS, charge state) with the enable call per branch; read the chip id and guard each static_cast/branch behind it; every sentinel raw value maps to `invalid`; pure classification helper (`batt_charge.h`) with tests over all flag combinations; a hardware-less flasher/identify tool must not infer the board from the PMU id alone.
- Members: BAT-04-w0a; BAT-04-rework; BAT-04b; CHG-01; BAT-04; (no id, from tools-tests, L566)

### F1-45 GPS-derived values accepted without plausibility, filtering or sign discipline
- Home: §4.3 Unbounded Input from External Interfaces and §26.2
- Status: extends
- Rows: 19 | Yield: high
- Evidence:
  - GPS-02/03: gate let a spliced NMEA line with valid checksum through (null island, impossible date); altitude raw with metres of noise
  - GPS-11 / GPS-11-bench: raw fix multipath noise 10-40 m moved the on-air cell many times an hour; HDOP only as a hard gate, never a weight
  - GPS-07: altitude gate 15 m / 10 rejects reseeded 20 times in 1.9 h, each time onto the outlier
  - up#1125 / GPS-04: QNH base latched on an outlier or on 0 before any fix: sea-level pressure permanently wrong
  - 99186bd2 / up#1279: lat/lon magnitude and hemisphere letter treated as signed: 87.6W went out as 87.6E
- Draft:
  - **Trust in a receiver's output:** NMEA values committed after a checksum alone, altitude and position used raw, a filter whose reseed rule locks onto an outlier, a barometer reference latched at the first (possibly zero) altitude, and a magnitude plus hemisphere pair read as signed (MeshCom GPS-02/03/07/11, GPS-04, up#1279). *Check:* a plausibility gate (null island, calendar, altitude range, impossible speed) before settings and clock are touched, with counters; HDOP as a weight in a Kalman filter with zero-velocity update and a tested gate/reseed ratio; a reference latch only after convergence; one signed-degree representation across ESP32, nRF52 and T-Deck Pro paths; host tests with a captured burst (a model with only stationary noise missed constellation-change bursts).
- Members: (no id, from archive-other-2, L25); GPS-11; GPS-11-bench; up#1125; GPS-08; GPS-08 (point 204); GPS-07 (point 205); GPS-02 / GPS-03; GPS skyplot; GPS-02; GPS-03; GPS-04; GPS-07; GPS-02..04; 99186bd2; GPS-05b/GPS-09 (point 206)

### F1-46 Radio chip command timing and state hand-over: status read, scan, re-begin, RX restart
- Home: §7.4 RF Denial of Service Resilience (or new §6.3 "Radio chip protocol")
- Status: new
- Rows: 23 | Yield: medium
- Evidence:
  - SPECTRUM-TDECKPLUS-01 / 62a9d5eb: reading the status register right after spectralScanStart() stalls the patched scan; wait 10 ms before every read
  - e4b8bcd6-radio / B8-RADIO-RESTORE: scan radio.begin() dropped TCXO 1.8 V, RX boosted gain and 140 mA limit until reboot; RX never re-armed
  - LRF-5 / LRF-5b: OE3XIA deaf silences 17.4 % of capture; ~4.8 s watchdog re-issues Radio.Rx() without Standby; nRF52 GetOperatingMode returns driver cached mode
  - RX-01: SX127x RX restart ran undeferred while a packet was on air; defer logic polls SX126x IRQ masks only
  - QRT-F9b / RX_IRQ_STALE_EARLY: RSSI < -126 dBm guard is dead; noise floor is -107 to -111 dBm
- Draft:
  - **Radio chip is a state machine with undocumented timing:** a status read immediately after a command can stall the chip, a second `begin()` resets configuration set in setup (TCXO voltage, RX gain, current limit), re-arming RX without `Standby` first may never recover, and a library that reports the cached mode hides the stuck state (MeshCom SX126x/SX127x). Threshold constants copied from a datasheet (RSSI -126 dBm) can be unreachable at real sites. *Check:* after any command that changes mode, check the documented minimum wait; keep chip settings in one `loraChipBegin()`/`loraApplyChipExtras()` shared by setup and every re-begin; every hand-over (scan, spectrum, TX) restores and re-arms and verifies with `startReceive` return; read the chip status register (not the cached mode) in diagnostics; calibrate thresholds against logged noise floors; test the SX127x and SX126x branches separately.
- Grep:
  - `grep -rnE 'begin\(|startReceive|spectralScan|setStandby|loraChipBegin' src/esp32 src/lora_*.cpp`
- Members: SPECTRUM-TDECKPLUS-01; RX-01; LRF-5; LRF-5b; SYNC-NRF-01; 62a9d5eb; e4b8bcd6-radio; d7848735/M5; 34ea128e/RX-01; QRT-F9b; (no id, from rca-2, L332); B8-RADIO-RESTORE; RX-DEAF-01; LRF-W1c/W2; RX-DEAF-01/02; SILENT-FREEZE-RAK; B8-pins

### F1-47 Peripheral init failure is silent, single-shot or leaves the boot running without the device
- Home: §25.1 Error Handling Completeness and §13.2 Crash Recovery (graceful degradation)
- Status: extends
- Rows: 9 | Yield: medium
- Evidence:
  - TM-33a / up#64: GT911 touch begin() single attempt, no reset line: one failure leaves touch dead for the session; retry 5 x 100 ms
  - up#664: T-Beam SX1276 init fails code -2, radio mute and deaf, boot prints "All settings successfully changed"
  - up#1163: E22 400M30S init code -2 from SPI pin assignment; same banner
  - up#330: E22 S3 without LoRa module: boot crash when radio.begin() runs with no radio
  - PSRAM: psramInit fails silently on one T-Beam V1.2 while another reports 4,191,863 B
- Draft:
  - **Init failure is not surfaced:** a one-shot `begin()` with no retry, a radio init error followed by a success banner, a missing chip that crashes the boot, and a PSRAM that exists on one board of a model and not on the next (MeshCom T-Deck touch, T-Beam SX1276, E22 S3; TM-33a, up#664, up#1163). Variants of one model differ (TOUCH_INT is pulled low on T-Deck, high on T-Deck Plus, up#64). *Check:* every `begin()`/`init` return is tested, retried where the device has no reset line, and reported in the boot summary and `--info`; the firmware continues in a defined degraded mode (no radio: no TX functions); `psramFound()` guards any PSRAM use; tests for each model variant, not just the bench unit.
- Members: (no id, from archive-other-1, L18); TM-33a / #64; TM-33a; up#64; up#330; up#664; up#1115 8.2 TM-33a; up#1163

### F1-48 GPIO polarity and boot-time output state: active-low LEDs, glitches before the stored level is applied
- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 8 | Yield: low
- Evidence:
  - up#1203: pinMode(OUTPUT) before the stored relay state is loaded; relay glitches at boot while WiFi connect blocks
  - up#1194 / 27d78acb: T-Beam LED (pin 4, low active) on after boot despite off command; polarity not handled
  - LED-POL / ca985372: RM wrote HIGH/LOW hard-coded; active-low shared pad inverts led on
  - up#1182: display OFF command does not drive TFT backlight GPIO 21
  - OI-W3: NeoPixel-only steady mode gave one dark frame per second
- Draft:
  - **Output level at boot and polarity:** `pinMode(OUTPUT)` with the default latch level glitches a relay, an active-low LED stays lit on a board whose polarity was assumed, and a command that sets a level literally inverts on active-low pads (MeshCom T-Beam LED, relay; up#1203, up#1194, LED-POL). *Check:* preload the stored level with `digitalWrite` before `pinMode(OUTPUT)`, do it first in setup; every output goes through a logical-state helper using `*_ACTIVE_LOW` with an `#error` on other values; test each board polarity in the host suite (`test_board_led`) and on hardware at cold boot.
- Members: OI-W3; 55ad3b42; 27d78acb; up#1182; up#1194; up#1203; LED-POL; ca985372/LED-POL

### F1-49 Input polling and debouncing: edges lost between polls, reed contact bounce, button handlers
- Home: §5.1 ISR Context Violations / §3.6 Over-Polling
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - TM-18: trackball GPIO polled every 10 ms lost ~75 % of movement; fix four CHANGE interrupts in IRAM
  - WX-01 / WX01-W1: PCNT glitch filter tops out ~12.8 us but reed bounce lasts 0.1-2 ms; GPIO ISR with 3 ms software debouncer
  - TD-20: harness "lost step" was the screen clamp; mouse_read consumes max 8 edges per read and drops the rest
  - up#583/589/590: OneButton ported with PressLong commented out, interrupt-driven ticks; Display button no function
  - T114-KEYS: keys not polled often enough, bootloader after wake
- Draft:
  - **Input sampling matches neither the signal nor the library contract:** polling a level at 10 ms collapses edges (odd count -> one step, even -> none), a hardware glitch filter that tops out at microseconds cannot debounce a millisecond reed contact, and a button library needs `tick()` at its expected rate (MeshCom TM-18, WX-01, up#583). A bench harness can blame the console for a clamp in the input model (TD-20). *Check:* count edges in an IRAM interrupt with a wrap-safe software debounce and a documented maximum per read; test with a pulse generator at the maximum rate; confirm library tick rate and that disabling a feature detaches every handler (BTN-OFF-01).
- Members: TM-18; WX01-W1; WX-01; up#583; up#1115 8.3 TM-18; T114-KEYS; TD-20 (bench); TD-20; 45732840-btn; 30a28709/TD-20 bench

### F1-50 Brown-out, ESD or reset glitch leaves a peripheral in an unknown state with no re-init
- Home: §13.2 Crash Recovery and Logging
- Status: extends
- Rows: 0 | Yield: low
- Evidence:
  - none in MeshCom history; general C/C++/embedded knowledge
- Draft:
  - **Peripheral state not rebuilt after a glitch (no dedicated MeshCom instance):** a supply dip, ESD event or reset during a flash write can leave a radio, display, PMU or SD card in an unknown mode while the MCU continues; without a periodic sanity read the node is silently deaf. *Check:* every peripheral has a cheap health read (chip id, status register) polled at a low rate with a re-init on failure and a counter; the boot sequence resets peripherals through their reset pins, not only the MCU; flash writes keep the brown-out detector armed and checked (see F1-39 for the recovery design).
- Members: none (classic, no rows)

### F1-51 Supply transients and brown-out handling: noise on the UART, spikes during TX, no reaction to the detector
- Home: §13.2 Crash Recovery and Logging and NEW SECTION "Power, battery and sleep"
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - SER-JUNK-01: PA supply spikes during TX put noise on UART RX; a line starting with :: or -- went out over LoRa or ran as command
  - E22-01: brown-out detector enabled but nothing in src reacts; supply-borne bit flips can corrupt build buffers
  - E22-01 (68): frame integrity under supply spikes / RF ingress (concept only)
  - #962/#1053/#926: modules on a slowly rising solar supply do not restart
- Draft:
  - **Supply quality is part of the input surface:** on E22 1-2 W boards PA supply spikes during TX inject bytes into the console UART; a line that starts with `::` or `--` and ends in CR/LF was transmitted or executed. The brown-out detector is enabled but nothing reacts. *Check:* console parsers reject non-printable and junk lines and the ESP32 does not read the UART while LoRa TX is in progress (`serialLineIsClean()`, `serialTxGateStep`); brown-out handler logs a reason and puts outputs in a safe state; verify cold start on a slowly rising supply (solar) with a lab supply ramp.
- Members: #962,#1053,#926; E22-01; SER-JUNK-01

### F1-52 Persisted hardware setting outlives the hardware or the pin policy that made it valid
- Home: §16.2 NVS/Flash Persistence Safety and §20.1 Settings Schema Versioning
- Status: extends
- Rows: 5 | Yield: high
- Evidence:
  - RAK-PIN-01: --button gpio 1 stored; FreeRTOS tick died in first delay() of setup; reflash kept it (settings in InternalFS)
  - N-23: --extudp on with gateway+webserver off bricked the node every boot; W5100S init only under gateway||webserver
  - N-25: --gps on persisted before the baud scan crashed: permanent boot loop
  - RAK-PIN-01-CAUSE: crystal and reset pins refused at console and repaired at load
  - e7a6fbeb: nRF52/RAK pin setters had no check
- Draft:
  - **A bad setting is persisted before it is proved:** a console command saves the new value and then applies it; when applying hangs or resets (crystal pin, GPS scan, Ethernet init without its precondition) every boot repeats the failure and a reflash keeps the setting (MeshCom RAK4631: RAK-PIN-01, N-23, N-25). When debugging a brick, suspect the SAVED configuration before the new code. *Check:* validate before save; save a "pending" marker, clear it after the first successful boot phase, and fall back to defaults after N unclean boots; on load re-validate every hardware setting against the current pin policy and repair; a factory reset path reachable without a working console.
- Members: RAK-PIN-01; N-23; e7a6fbeb; RAK-PIN-01-CAUSE

### F1-53 Hardware path never exercised: bench unit hides the board family, the test instrument is invalid
- Home: §18.1 Unit Test Coverage and §18.4 Tests That Cannot Fail
- Status: extends
- Rows: 6 | Yield: medium
- Evidence:
  - row 119: no-cell threshold rests on one Heltec V3; V4/Stick/E213/Wireless Paper unmeasured
  - B-15 bench: free GPS_RX pin read zero chars, so the noise-phantom trigger was never produced
  - L76K-UNTESTED: supreme image has L76K, both bench modules u-blox; L76K branch untested
  - TM-41: panel does not drive MISO so tft.readRect() returns a constant; screencrc an invalid instrument
  - gps11-model-gap: host tests modelled only stationary noise; missed constellation-change bursts
- Draft:
  - **Green on the wrong hardware:** a threshold measured on one board family, a bench module of the wrong type, a trigger the bench cannot produce, a read-back from a device that does not drive MISO, a statistical model lacking the real noise class (MeshCom BAT-03 threshold, L76K, TM-41, GPS-11). Hardware-only changes are labelled "not benched" (V4 GNSS, T-Deck Pro). *Check:* for every hardware-dependent claim list which boards the evidence covers and carry the rest as open items in the release notes; a test that depends on a physical trigger records that the trigger fired; instruments are validated by a known-bad case; record the hardware matrix with each bench verdict.
- Members: (no id, from archive-other-1, L21); ETH-03-LESSON; (no id, from campaigns-2, L119); L76K-UNTESTED; TM-41; gps11-model-gap

### F1-54 ESP32 SDK and framework constraints violated by a new feature
- Home: §24.1 ESP-IDF / ESP32 CVEs to Check (add platform-constraint class) or §20.4 Library API Drift
- Status: new
- Rows: 7 | Yield: low
- Evidence:
  - WIFI-PS-01: IDF aborts (RESET_REASON=4 PANIC) on WIFI_PS_NONE while the BT controller runs
  - AU-D11: IDF 4.4 staging in ota_0 tail: esp_partition_erase_range on the running app partition aborts (region_protected)
  - up#1238 1.2: ESP32-S3 with DIO bootloader could not hand over to Safeboot; T-Beam 1W stuck in Safeboot
  - OTA-LOWHEAP-01: classic ESP32 has BLE pause and restart rescue paths; S3 has neither
  - GPSV4-02: IDF 4.4.7 has no eFuse field to tell S3R2 from S3R8, no runtime guard possible
- Draft:
  - **SDK rule discovered at run time:** the IDF aborts on one WiFi power-save mode while Bluetooth runs, protects the running app partition from erase, requires a QIO bootloader for the Safeboot hand-over, and lacks an eFuse field to tell PSRAM variants apart (MeshCom WIFI-PS-01, AU-D11, up#1238, GPSV4-02). Rescue paths exist on classic ESP32 and not on S3. *Check:* a feasibility bench item per new low-level feature (erase, partition write, power-save, radio coexistence) before the plan is final (the W0 item for AU-D11 was skipped); refuse the unsafe combination in the command handler; state per MCU family which rescue paths exist.
- Members: 9e4d8781/WIFI-PS-01; up#584; au-ux#4; GPSV4-02; up#1238 1.2; OTA-LOWHEAP-01; AU-D11

### F1-55 Field reboot or crash undiagnosable: no reset reason, no core dump space, unexplained cold start
- Home: §13.2 Crash Recovery and Logging
- Status: extends (§13.2 asks for crash dump and boot reason; here the dump partition is too small)
- Rows: 3 | Yield: medium
- Evidence:
  - TM-51: field reboot undiagnosable without reset cause; fix: print RESET_REASON raw at boot
  - CDC-02 core dump: 4 KB partition can never hold an ELF dump; every crash logs "Not enough space to save core dump"
  - REBOOT-98: production gateway cold-start reboot after 30 s console silence, no panic or watchdog text; cause unknown
- Draft:
  - **Crash evidence missing:** a core-dump partition smaller than one ELF dump produces "not enough space" on every crash, so no post-mortem exists; the reset reason is not printed on boot; an unexplained cold start leaves no trace (MeshCom TM-51, CDC-02, REBOOT-98). *Check:* size the core-dump partition for the real image (or log a compact backtrace instead), print `esp_reset_reason()` in the boot banner and persist a reset-reason counter, and keep a heartbeat breadcrumb that survives to the next boot.
- Members: REBOOT-98; TM-51; CDC-02

### F1-56 Periodic bus write gated by an inverted or per-pass timer
- Home: §17.5 millis() Wraparound Safety and §3.6
- Status: extends
- Rows: 4 | Yield: medium
- Evidence:
  - RTC-3 / 9242f693 / up#1207: "only every minute" gate was `< 60000` (inverted): an I2C RTC write with Wire.end/begin on every loop pass while GPS/NTP valid
  - RTC-3 (rca-2): same inverted test at esp32_main.cpp:3037,3119
  - RTC-3 fix: rtcRefreshDue() wrap-safe once a minute; nRF52 never wrote GPS/NTP back until the same gate
- Draft:
  - **Throttle written the wrong way round:** `if (millis() - t < 60000)` instead of `>=` turned a once-per-minute RTC write (with a bus re-init on some boards) into a write on every loop pass (MeshCom RTC-3). A once-per-boot block can also hold the periodic write. *Check:* every periodic bus write uses one wrap-safe `due(now, last, interval)` helper with a first-run trigger and a unit test for the first call, the boundary and wraparound; count bus transactions per minute in the instrument build and compare to the design.
- Members: RTC-3; 9242f693/RTC-3; up#1207 RTC-3

## Top patterns

**Colliding I2C access rests on one convention, not on a lock.** MeshCom has 64 `Wire` calls in 10 files, no mutex, no `setTimeOut`, no recovery; every user was judged loop-context, so zero hazards today, but the only guard is "only the loop task calls Wire". What breaks it: a new `xTaskCreate`, a timer or timer-service callback, a BLE/UDP/web callback that calls a sensor or the RTC, an LVGL timer (T-Deck keyboard, T-Deck Pro touch and gauge), or a second core. Split transactions make the break worse: `getKey()` and `kbdRawRead()` are two-step reads, and the display probe is `endTransmission(false)` then `requestFrom`. *Check:* table driver x calling context from the task/timer/callback registrations, one `i2c_lock` around whole transactions for every row with two contexts, an INSTRUMENT task-identity assert otherwise. -> §6.2 (F1-01, F1-02)

**A driver or display library that touches the shared bus changes it for everyone.** On the T-Beam Supreme the u8g2 constructor with explicit pins did `pinMode(OUTPUT)` on pads `Wire` owned and `begin()` hung, boot-looping two nodes; u8g2 sets 400 kHz on a bus whose sensors run 100 kHz; 16 `Wire.end(); Wire.begin()` pairs reset the bus before every sensor read; XPowersLib ends the bus on failed PMU init. *Check:* grep every `Wire*.end/begin/setPins/setClock` and every display constructor; construct displays without pins, one clock per bus, bus reset only on a detected fault through one helper. -> §6.2 (F1-04, F1-05, F1-06)

**A shared SPI bus guarded by a flag or a partial mutex is not guarded.** RAK4631 SX1262 and W5100S: a `volatile` flag, TOCTOU, equal-priority tasks, timer task preempts mid transaction. T-Deck SPI2 (TFT + SD + LoRa): the mutex covers the flush and audio reads while about 33 other SD calls and raw `digitalWrite(SD_CS)` bypass it, and the SD library leaves the SPI2 clock divider so the next TFT flush is lost (0/30 bubbles). *Check:* per bus a table device x context x lock; one recursive mutex, created before the first user, around whole sequences; re-arm bus settings after every foreign access. -> §6.1 (F1-15, F1-16, F1-17)

**Bus ACK, a constructor name or a config flag is not hardware identity.** BME280 at 0x76 was reported as BME680 and failed every cycle (N-27); DHT "found" came from the library's static name; RM `sens` reported humidity from the enable flag; INA226 calibration refused silently and read 0 mA; `endTransmission`/`requestFrom` results are ignored at about 10 of 14 judged sites so a dead slave reads as 0xFF. *Check:* positive evidence only (chip-ID register, valid CRC read, `begin()` return), every bus result tested, sentinel raw values map to `invalid`, absent/present/wrong-chip test matrix. -> §26.2, §25.1 (F1-10, F1-12, F1-13, F1-14)

**Deep sleep is entered with a wake condition that is already true, a hold nobody releases, and peripherals still powered.** Long press fires at 800 ms with the button held while the same pin is armed as ext1 wake: reboot instead of sleep (DS-03); a floating wake pin without pull-up (#1341) while GPIO12 must not get one; `gpio_hold_en` on the radio chip select survived the wake and the radio stayed dead (DS-02); T-Deck rails stayed low; the fan stayed on; RAK4631 `--deepsleep` was a no-op. *Check:* wait for release, pull-up before arming except strapping pins, hold/release pairs, ordered power-down list per MCU, a wake-cycle bench per board with current measured. -> new §"Power, battery and sleep" (F1-33, F1-34, F1-35)

**A user-settable pin with no board policy bricks the node, and the brick persists.** `--button gpio 1` on RAK4631 took the 32 kHz crystal pin: tick dead in the first `delay()`, console and web dead, reflash kept the stored setting. Strapping pins were accepted (GPIO12) and the test asserted it. Same family: `--gps on` persisted before a scan that boot-looped (N-25), `--extudp on` without its precondition (N-23). *Check:* every pin setter goes through one per-board reserved-pin policy, stored values re-validated and repaired at load, a pending-config marker with fallback after N unclean boots. -> §16.2 (F1-26, F1-52, F1-21)

**Battery code that trusts one ADC sample or a board constant.** With no cell the divider floats or a charger sawtooths 3.6-4.9 V and 95 of 104 beacons claimed 100 %; detection fixes regressed each other (LED window vs detector); a scale error on a 2S pack led to disabling the low-voltage guard for every board, then to a deep-discharged pack (T-Beam 1W). *Check:* spread-checked reads with hysteresis, a separate "no battery" state, per-board cell count and thresholds, thresholds measured per board family, guard opt-in per board with a test per band. -> new §"Power, battery and sleep" (F1-29, F1-30, F1-31)

**Blocking probes and waits on the loop task: GPS baud scan, CCS811, OLED, W5100S.** The GPS scan ran 12 s without a watchdog feed and, because `--gps on` was persisted first, boot-looped; `socketSendUDP` waited forever after a W5100S reset and the loop was dead 52 h; CCS811 `delay(500)` per miss stalled RX. *Check:* list every blocking call reachable from setup, handlers and the loop with worst-case time; deadline polls, early exit, negative-result memory, watchdog armed after setup, vendored library loops patched with a deadline. -> §3.4, §3.6 (F1-08, F1-09, F1-21)

## Proposed new sections

- **Power, battery and sleep** (place after §12 as §12.5, or as a new §27): battery measurement, undervoltage guards, deep-sleep entry, wake sources and GPIO hold. P-ids: F1-29, F1-30, F1-31, F1-33, F1-34, F1-35, F1-44, F1-51. Intro: Power code fails at the boundaries nobody exercises on the bench: no cell fitted, a button held while sleeping, a latched pad after wake, a pack below its cell limit. Each check below is a wake-cycle or absent-hardware test per board.
- **USB, console and serial-port behaviour** (place after §12): native CDC, console TX buffering, DTR/RTS side effects of tools. P-ids: F1-19, F1-43. Intro: The console is an execution context: a print can block the loop for 100 ms, a port open can reset the board and a log taken over USB can start minutes after boot. Audit the path from `Serial.print` to the host and the tools that open the port.
- **Shared bus and port ownership** (optional, merge of §6.1/§6.2 and UART): P-ids F1-01, F1-02, F1-04 to F1-07, F1-15 to F1-18 if the orchestrator prefers one section with a bus ownership table instead of editing §6.1 and §6.2 separately. Intro: Every bus and port has a table of devices, contexts and the lock that spans a whole transaction. Findings are rows of that table without a lock, without a timeout or with a second reconfiguring owner.
- **Board bring-up and pin policy** (place after §20.3): P-ids F1-23, F1-24, F1-26, F1-27, F1-28, F1-48. Intro: A board is a pin table, a polarity table and a power table; copying the nearest variant copies its errors. Check each variant against the schematic and with a pin-uniqueness `static_assert`.


## Part 4: Unassigned

- 732238bd (from: gitlog-1): tools/hmac_connect.py Windows thread-kill; not hardware
- ee7a8e56 (from: gitlog-1): PowerShell variable collision in a host tool; not hardware
- up#267 (from: issues-1): cause not stated (T-Deck Plus dashboard outdated)
- up#333 (from: issues-1): cause not stated (gpio isr service not installed)
- up#1083 (from: issues-2): cause not stated (touch UI slow after tens of minutes)
- ETH-04-F3 (from: issues-2): DHCP xid not seeded: RNG topic, belongs to security/net
- au-ux#1 (from: plans): AU web GUI reboot before response: OTA/web topic
- (no id, from prs-2, L307) (from: prs-2): framework patch script bug, cause not stated
- HMAC-WIN-01 (from: release): host tool ends uncleanly: tooling
- F1 (from: rest-1): msgstoreLoop call site missing on S3: protocol/store topic
- (no id, from rest-2, L378) (from: rest-2): T114 passive piezo design note, no defect
- up#1327 (from: suites-2): GPS interval fallback helper: config topic
- (no id, from workflow-notes, L403) (from: workflow-notes): T-Beam WiFi station start silent: net topic
- (no id, from workflow-notes, L409) (from: workflow-notes): nRF52 BLE settings characteristic never exists: BLE topic
- (no id, from workflow-notes, L415) (from: workflow-notes): stale buffer in --extudpip: input topic
- (no id, from archive-other-2, L433) (from: archive-other-2 (2nd)): SD card contents/macOS AppleDouble files: workflow
- HMAC-WIN-01 (from: campaigns-2 (2nd)): host tool receive thread: tooling
- (no id, from campaigns-2, L469) (from: campaigns-2 (2nd)): router port cause for DHCP: not firmware
- RM-NVS-01 (from: catalogue (2nd)): NVS save failure, cause unconfirmed: persistence topic
- 9242f693/RTC-1 (from: gitlog-2 (2nd)): UTC vs local RTC write: time topic (RTC-1)
- 9242f693/RTC-2 (from: gitlog-2 (2nd)): offset applied twice on nRF52 RTC: time topic (RTC-2)
- GPS-AUTOSYM-01..03,POSINFO-NEXT-01,POSINFO-LAG-01 (up#1295,#1315) (from: release (2nd)): cause not stated (GPS auto symbol)
- GPS-AUTOSYM-NEXT (from: release (2nd)): nRF52 autosymbol restore / NEXT wrap: type/counter topic

Spot-check candidates (rows that look wrong, contradictory or unverifiable):
- DS-02 rows (CHANGELOG-stability, rca-2 gpio-hold row, Wireless Paper journal row): the gatherers say the hold probably never survived, the fix is "probably a no-op in practice"; the J3.8p row says the radio was dead until power cycle. Both are cited; claim is "guard", not "confirmed field failure".
- up#1135 / HV4-VEXT-01 / GPSV4-01 rows say fix "untested on hardware" or "no current measurement": pattern text states them as designs, not verified fixes.
- LED-13/15/16: found by review only, field confirmation open.
- TM-09 rows: two gatherers agree on the u8g2 pinMode mechanism; the 400 kHz hang vs NACK question is undecided (row TM-09b).
- census-A5 clock reset to 100 kHz is marked (inferred); census-A7 and census-A16 effects are (inferred).
- Duplicate ids across gatherers (GPS-01, BAT-03, DS-01..03, SPECTRUM-TDECKPLUS-01, N-25, N-27) are counted once per row, not once per defect: pattern Row counts overstate distinct defects.
- Stick V3 ADC multiplier appears as up#1116, up#1119, up#1123/1124: one defect under several ids (fix 4.13).

## Part 5: Coverage ledger

rows in topic file: 567 (414 primary, 153 secondary); assigned: 544; unassigned: 23; patterns: 56 (new 25, extends 30, covered 1; of which 2 classic patterns with Rows: 0)