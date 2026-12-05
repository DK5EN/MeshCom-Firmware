# B2 timing: delays, blocking calls, watchdog, clock and time arithmetic, wasted work

Census numbers used below come from the `census-structure` rows: 287 delay sites in `src/` (`delay(` 235, `vTaskDelay(` 29, `delayMicroseconds(` 23); the top `delay()` arguments are 100 ms x51, 1000 x20, 2 x16, 250 x15, 10 x15, 1 x15, 500 x13, 50 x13, 200 x11, 300 x9, 5 x9. Census rows are live-code observations, not confirmed defects.

## Part 1: patterns

### B2-01 delay() with no stated source (guess, leftover, stand-in for an event)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - census (146): `--help` printer, `delay(100)` after nearly every block, about 14 sites, 1.4 s per `--help`
  - B-11: `--help` is 26 x delay(100) = 2.6 s, 5.2 s on a stalled CDC
  - census (148): `digitalWrite(RADIO_CTRL,HIGH); delay(2);` after RX restart, 2 ms is a guess
  - census (152): 100/150/200/250/1000 ms pauses between GPS UBX config steps, 22 sites
  - census (156): `delay(300)` x6 around SPI setPins/end/begin, probably RAK sample leftover
  - CMD-DELAY: 28 `delay(N); printlndeb; delay(N)` triples in command output
- Draft:
  - **Every `delay()` needs a stated source:** a delay is justified only by a datasheet or a measured failure threshold written next to a named constant. A bare round number (100, 250, 300, 1000 ms) is a stand-in for an event the code could wait for (TX buffer free, modem answered, pin settled) or a leftover from vendor sample code. In MeshCom 51 of 287 delay sites are `delay(100)`, 13 of those in the `--help` printer, so 100 is the project's default guess (census; help printer B-11, CMD-DELAY; GPS setup and RAK init census 152/156; RF-switch settle on every RX restart census 148; up#473). *Check:* list every `delay`, `vTaskDelay`, `delayMicroseconds` with `grep`; for each, require a comment or constant naming the cause and, for waits on a device, replace it by a bounded poll of the ready condition. A delay without a source is a finding; ask which event it replaces and which task runs it.
- Grep: `grep -rnE '\b(delay|vTaskDelay|delayMicroseconds)\(' src` (census: 287 hits)
- Flags/tools: none; a lint rule that requires a named constant argument for `delay()` outside `setup()` is the cheap guard.

### B2-02 Settle time: named constant with the measured threshold, and not on the loop path
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 15 | Yield: medium
- Evidence:
  - census (154): bq27220 `delayMicroseconds(BQ27220_*_DELAY_US)` x18, comments quote "Fails at ~120us"
  - census (153): battery divider `delay(100)` commented "needs about 100 ms to settle"
  - BATT-01: `read_batt` delay(100) for ADC divider every ~500 ms, loop stood still 1/5 of the time
  - up#1102 6.7: same delay measured 100617 us per pass, fixed by delaying only on real OFF-to-ON
  - SPECTRUM-TDECKPLUS-01: status read right after scan start stalls SX1262, 10 ms wait fixes
  - census (155): display reset and VEXT power-up pauses are datasheet-style, boot only
- Draft:
  - **Justified settle times look like this, and still must not sit in the loop:** a physical settle (ADC divider, display reset, SX1262 status after scan start) is correct only as a named constant with the failure threshold in the comment (bq27220, `SPECTRAL_POLL_MS` 10 ms), and the call that needs it must not block the main loop for it. The Heltec battery read blocked the loop 100 ms every 500 ms until the settle was spread over two calls or a scheduler with ARM/READ states (BATT-01, 6.7, 518); the old copy `batt_function_old.cpp` still delays (census 153). *Check:* for each remaining settle delay record the task it runs on and its call frequency; a settle on a path that runs per loop pass becomes a state machine (arm, return, read next pass). When a delay is added to fix a device race (SPECTRUM-TDECKPLUS-01), document the race, not just the number.
- Grep: `grep -rnE 'delayMicroseconds\(|SETTLE|settle' src`

### B2-03 Fixed loop-pass delay makes event results stale
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - CSMA-03: nRF52 loop ends each pass with delay(100); CAD result 60-97 ms old at TX
  - b3b2bf0b-csma03: fix polls at 1 ms while CAD runs or a result is pending
  - up#1280 1.1: "channel free" result already 60-97 ms old when the frame went out
  - CSMA-03 (threshold row): 5000 us age limit sits below the 60 ms floor, fires 45 of 45
- Draft:
  - **A state machine that advances one step per loop pass inherits the pass time as latency:** with a 100 ms loop delay, a finished CAD ("channel free") is consumed on the next pass and is 60-97 ms old when TX is decided; a freshness check set below that floor fires on every sample and measures loop slowness instead of the channel (CSMA-03, b3b2bf0b, up#1280). *Check:* for every multi-step radio or protocol sequence, compute the minimum age between the step that produces a result and the step that consumes it; shorten the loop delay while such a sequence is pending (`csmaLoopDelayMs`) or run the next step in the same pass. Verify a threshold against the measured distribution (min, p99), not against the intended value.
- Grep: `grep -nE 'delay\((100|50)\)' src/nrf52/nrf52_main.cpp src/esp32/esp32_main.cpp`

### B2-04 Delay before reboot, or a slow action inside a request handler
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - B9: web config upload `delay(2000)` before restart inside the handler, answer blocked
  - 9b7c7735: reboot_defer deadline serviced by the main loop, 2 s kept for TCP resend
  - census (147): `delay(2000)` before reboot, `delay(3000)`, `delay(2000)` before OTA lookup
  - up#805: flash write inside the HTTP handler stopped the web UI on RAK4631
  - FORMAL-02-9h B9: test_reboot_defer, source pins check both main loops service it
- Draft:
  - **Reboot and flash work are scheduled by deadline, not slept:** a `delay(2000)` before `ESP.restart()` inside a handler blocks the loop task with no watchdog feed and prevents the answer from leaving (WEB-delay2000, B9, 9b7c7735; console paths `--reboot` 2000, 3000, OTA lookup 2000, census 147; flash write in the HTTP handler up#805). The 2 s is legitimate as TCP resend time but belongs in a deadline checked by the main loop (`reboot_defer`, wrap-safe), and a second arm keeps the earlier deadline. *Check:* grep `delay(` within 10 lines of `restart|reboot|esp_restart|NVIC_SystemReset`; every hit becomes an armed deadline serviced from the loop, with a test that both main loops call the service function.
- Grep: `grep -nE -B10 'ESP\.restart|esp_restart|NVIC_SystemReset' src/*.cpp | grep -E 'delay\('`

### B2-05 Blocking work inside callbacks (UI read_cb, BLE write callback, RX handler, timer task)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - UP-02: delay(40) twice per position beacon on the LoRa RX path, 30 x 80 ms in refresh_map
  - G05: SD open, PNG decode and delay() about 870 ms inside LVGL indev read_cb
  - touchpad_read (row 407): tft.init 400-450 ms of delay() in read_cb, wake latency 530-610 ms
  - F2-12b / NET-13: delay(1000) inside the nRF52 BLE write callback blocks the shared callback task
  - lvgl-blocking-callbacks: LVGL timers are non-preemptive, re-entrant lv_task_handler is a silent no-op
  - F2-18: dozens of blocking printfdeb calls in a priority-2 task under loradebug
- Draft:
  - **A callback that sleeps or does I/O stalls everything that shares its task:** LVGL read/event callbacks freeze all UI timers; the nRF52 Bluefruit callback task serves disconnect and write events; the LoRa RX handler delays frame processing. MeshCom had `delay(40)` x2 per beacon in `add_map_point` (UP-02, found upstream), SD+PNG+delay in the input read callback (G05), `tft.init()` delays in `touchpad_read` (row 407), and `delay(1000)` in the BLE settings-write callback (F2-12b, NET-13). *Check:* for every function registered as a callback (`lv_*_set_cb`, `setWriteCallback`, `attachInterrupt`, timer or `OnRxDone` handlers) trace the call tree for `delay`, SD, `tft.init`, flash, `printfdeb` and network; the fix is a flag or queue consumed in the loop or a worker task, never a shorter delay. Repeat for each platform that runs the handler inline.
- Grep: `grep -nE 'lv_.*_set_(cb|read_cb)|setWriteCallback|OnRxDone|attachInterrupt' src -r`, then inspect the called bodies for `delay\(`.

### B2-06 Sleeping or blocking inside a critical section or while holding a lock
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 2 | Yield: medium
- Evidence:
  - N-16: Radio.Send under taskENTER_CRITICAL reaches delay(1)/vTaskDelay with tick frozen
  - F2-3: SX126xWaitOnBusy loops 1000 spins with BASEPRI masked, about 1 ms interrupts off per SPI payload
- Draft:
  - **No blocking call inside `taskENTER_CRITICAL` or under a mutex another task needs:** radio library helpers (`SX126xWaitOnBusy`) call `delay(1)` internally; inside a critical section the tick is frozen, the wait spins up to 1000 times and may corrupt scheduler lists (N-16, F2-3, fixed with `vTaskSuspendAll`). *Check:* for every `taskENTER_CRITICAL`, `portENTER_CRITICAL`, `noInterrupts()` and held mutex, list the callees to library depth; any `delay`, `vTaskDelay`, SPI wait, heap allocation or print is a finding. Move the operation into the task that owns the radio or use a mutex plus bounded wait.
- Grep: `grep -nE 'taskENTER_CRITICAL|portENTER_CRITICAL|noInterrupts' -r src`
- Flags/tools: FreeRTOS `configASSERT` for blocking calls in critical sections.

### B2-07 Blocking network call on the loop task (DNS, NTP, WiFi scan, Ethernet begin, esp_wifi_* getters)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 42 | Yield: high
- Evidence:
  - TM-20 / DNS-31S: hostByName up to 16 s + 15 s on the loop task, RX, serial, BLE stand still
  - TM-35: stock NTPClient forceUpdate blocks up to 1 s (nRF52 1.6 s) and drains the shared socket
  - HEARTBEAT-WIFI: `esp_wifi_get_mode()` waits for the WiFi task during scan, 2.9 s + 1.1 s gap
  - N-20: `Ethernet.begin(mac,10000)` with no cable blocks minutes, loop frozen 8-120 s
  - TM-16 / TM-20-SCAN: synchronous `scanNetworks()` 3-5 s, result discarded
  - census (486): no blocking connect/hostByName/WiFi.begin wait on the loop task remains
- Draft:
  - **Network waits on the loop task freeze radio RX, serial, BLE and the watchdog:** DNS (`WiFi.hostByName` two calls, up to 31 s each, no log line), stock NTP clients, synchronous `scanNetworks`, `Ethernet.begin` with a 10 s timeout and no link check, `esp_wifi_get_mode()` while the driver scans, and the 10 x 1 s `WiFiClient::write` retry. Each looked like "node hangs sometimes" (TM-20, TM-34, TM-35, TM-44, N-20, TM-16, up#94). Fixes: lwIP `dns_gethostbyname` callback in the tcpip thread with a cache and retry, async NTP harvested by the receive path, link check before begin, state from `STA_START/STA_STOP` events. A removed delay can change behaviour: without the boot delays the station stopped hearing all AP beacons before selecting an AP (TM-20-SIDE). *Check:* grep the allow-list of blocking APIs (`delay`, `scanNetworks`, `hostByName`, `WiFi.getMode`, `esp_wifi_get_`, `forceUpdate`, `Ethernet.begin`, `connect(`) in every function reachable from `loop()` and from commands executed in `loop()` (a runtime command such as `--811 on` reuses setup code); require that each names its task and upper bound. After the fix, re-measure with a gap marker (B2-16) and check the side effect of the removed wait. MeshCom census (486) found none left on the loop task; keep that as an enforced rule.
- Grep: `grep -rnE 'hostByName|scanNetworks|forceUpdate|Ethernet\.begin|WiFi\.getMode|esp_wifi_get_|\.connect\(' src`
- Flags/tools: loop-gap instrument (`[INSTR-LOOP]`) with a section name per loop block.

### B2-08 Unbounded waits in third-party libraries and sockets without timeout
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - ETH-06: RAK13800-W5100S `socketSendUDP` waits for SEND_OK forever, loop froze 52 h
  - up#1224: Ethernet `socketSend()` waits without timeout, fixed by writing only `availableForWrite()` bytes
  - NB-05: `while(!m_synced)` without timeout holds the BLE lifecycle lock
  - NB-07: stop counter never reset after a timed-out stop, every later pause waits an extra 2 s
  - up#1135 1: `Uart::end()` hangs forever if the port was never begun
  - TM-50: logger kept a half-open TCP socket 2.4 h, recv timeouts never reconnected
- Draft:
  - **Vendored libraries carry their own unbounded loops:** W5100S socket send/receive, NimBLE `ble_hci_rx_acl` retry and sync wait, nRF52 `Uart::end()`, Arduino HTTPClient header read without total deadline. After a hardware reset the chip never raises the event the loop waits for, and the whole node freezes while other tasks keep running (ETH-06 52 h, N-20, NB-F5, IDF-4). Related: timeout state that survives a failed attempt makes every later wait longer (NB-07), and a TCP session without keepalive or stall watchdog sits silent after the peer vanished (TM-50). *Check:* for each library on the loop path list every `while`, `for(;;)` and wait on a status register; patch a deadline in (the repo patches via `tools/*_patch.py`), reset counters on timeout, set `SO_KEEPALIVE` and a stall timer on long sessions, and build a fault-injection test (cable pulled, chip reset, peer vanished).
- Grep: `grep -rnE 'while *\(! *[a-z_>.-]*(synced|available|connected)|socketSend|SEND_OK' src .pio/libdeps lib 2>/dev/null`
- Flags/tools: fault-injection soak, library patch tests (`tools/tests/test_nimble_patch.py`).

### B2-09 Web send path blocks on a slow browser (TCP write retry, no feed, head and body readers)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 24 | Yield: high
- Evidence:
  - WEB-WDT-01: write to slow browser retries 10 x select(1 s), TASK_WDT reboot at 2.5 s reply delay
  - soak0928-3: 884 `web_client.print` sites never feed WDT, TASK_WDT 42 s after boot
  - cc48f720: matrix page one TCP write per cell, 128 rows need about 5.2 s, field reboots
  - up#1224: full lwIP window (5760 B) from a slow browser blocks `write()` over 5 s
  - TDECK-LAG-01: web send blocks loop avg 15.8 ms/pass, max 8.0 s, 103 stalls over 250 ms
  - WEB-D13: head up to 2 s and body 4 s read with `yield()` but no WDT feed
- Draft:
  - **A web server that runs inside the loop task and writes in many small pieces lets one slow browser freeze the node:** about 1100 `print()` calls each issue a TCP send that may wait 10 x 1 s on a full window, while the task watchdog is 5 s (WEB-WDT-01, BL-04, up#1217, soak0928-3, up#1224). Large pages (47-row neighbour table, 128-row matrix, MHeard 79 KB) need a feed per record (cc48f720). Fix: a bounded send buffer (1400 B) with stall abort (2 s without progress) and total budget (15 s), `MSG_DONTWAIT`, a watchdog feed per row, and head/body readers that feed and answer 408 (B10). A stall window must start at send start, not before the page is computed (webTxSendLoop fix-of-fix); a stall cut can truncate a page with HTTP 200 (WEB-TX-01). *Check:* trace every web handler to the socket: no direct `client.print` without the bounded buffer; the loop must stay responsive with a client that reads one byte per second; write the slow-client test (delayed reply, trickle reader) and check `RESET_REASON`/`LAST_LOOP_SECTION=web` after it. Also check page-build work inside the handler (fallback page on unknown path, WEB-D12).
- Grep: `grep -rnE 'web_client\.(print|println|write)|client\.(print|write)\(' src | wc -l` (census rows: 884 to 1113 call sites)
- Flags/tools: slow-client harness, task WDT with `LAST_LOOP_SECTION` breadcrumb in RTC_NOINIT.

### B2-10 A blocked loop loses the one-deep radio receive buffer
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - WEB-RX-01 (5fdd4b8d): web send blocked up to 15 s, 16 of 44 frames lost with a trickling client
  - RX-STALL-1229: packets arriving while loop stopped after a completed RX were lost
  - WEB-nrf52-park: park and WDT feed exist only under `#if ESP32`, nRF52 unverified
  - m2: single-variable receipt mailbox overwritten while the loop blocks
- Draft:
  - **When the ISR only sets a flag and the chip holds one packet, every loop stall is packet loss:** the SX126x keeps a single frame; a second one overwrites the first while the loop is stopped (35.6 percentage points extra loss during web stalls). The fix splits `checkRX` into read and process and parks packets in a 4-slot ring read from the blocking path (5fdd4b8d); the same shape applies to a one-slot mailbox that a blocked loop cannot drain (m2). *Check:* find where each blocking wait could be entered while RX is armed and confirm the packet is read off the chip from that wait path; compare every platform (the nRF52 branch had no park hook); measure loss with a reference receiver during a forced stall.
- Grep: `grep -rnE 'receiveFlag|RX_PARK|park' src`

### B2-11 Idle timeout re-armed by every byte, no absolute deadline
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - NET-10 / F5-8: 30 s SO_RCVTIMEO per recv, one byte per 29 s holds the handshake slot about 34 min
  - 7ed7bce5: total 10 s deadline, SO_RCVTIMEO set to the remaining budget before each recv
  - B-9: `readUBX` 500 ms idle timeout reset per byte is unbounded against a streaming module
  - NET-07: header line without LF grows during a 2 s window, each connection blocks the loop 2 s
  - IDF-4: HTTPClient header lines without length cap or total deadline
  - up#1339: silent peer held the net console login slot, now at most 3 s
- Draft:
  - **A per-read timeout is not a deadline:** each received byte restarts the timer, so a slow-drip client, a streaming GPS module or a half-open peer holds a single-slot resource indefinitely (net console handshake about 34 min, `readUBX`, web head/body, HTTP headers). *Check:* every wait loop and every `SO_RCVTIMEO`/`setTimeout` also needs an absolute deadline taken at entry, and the per-recv timeout is set to the remaining budget (7ed7bce5); single-slot gates (handshake, login, body buffer) get a total time budget and a length cap. Test with a one-byte-per-interval client.
- Grep: `grep -rnE 'SO_RCVTIMEO|setTimeout\(|setRxTimeout|readUBX' src`

### B2-12 Console or debug output blocks at baud rate (zero TX buffer, full FIFO, USB-CDC timeout)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 23 | Yield: high
- Evidence:
  - e0d5b1c9 / UART-TXBUF: 0 B TX buffer, every print blocks at 115200 baud, OnRxDone p50 77.9 ms
  - 8a1b2564: 1024 B ring still blocked (p99 54.7 ms), 2048 B gives p99 18.0 ms, p50 4.4 ms
  - PRINTFDEB-CDC / N-20b: `Adafruit_USBD_CDC::write()` blocks forever on a full FIFO, kills timer-task output too
  - CDC-01: HWCDC raises TX timeout to 100 ms on first host read and never lowers it
  - 6ebf78ad: producer waiting on a full ring blocked loopTask over 5 s, TASK_WDT reset
  - extser-blocking-write: HardwareSerial write blocks on full FIFO, 500 B at 115200 about 45 ms
- Draft:
  - **Every print is a blocking write unless the TX path is buffered and drop-on-full:** at 115200 baud a byte costs 87 us, so a 1.5 kB debug dump in the RX handler takes over 100 ms; 91 % of `OnRxDone` time on UART-console ESP32 boards was print time. nRF52 `Adafruit_USBD_CDC::write()` spins while DTR is set and the FIFO does not drain; ESP32-S3 HWCDC holds a 100 ms timeout once a host has read. Fixes: a TX ring set before `begin()` (2048 B; 1024 B was not enough for frames printing up to about 1.2 kB), `setTxTimeoutMs(0)` plus a 4 kB ring, bounded 20 ms wait then drop with a counter, `uart_wait_tx_done()` before deep sleep, and the instrumentation producer must feed the watchdog while waiting (6ebf78ad). A security fix such as `printf("%s",temp)` can add a malloc per line (C14). *Check:* for each console sink (UART, USB-CDC, TCP console, BLE) find the TX buffer size and the behaviour on full (block, drop, count); log volume per frame times byte time must stay below the handler budget; check the rate of lines per loop pass (TM-21 printed 125 lines/s). Test with the host cable pulled.
- Grep: `grep -rnE 'setTxBufferSize|setTxTimeoutMs|CONSOLE_UART_TXBUF|availableForWrite|Serial\.(print|write)' src | head`
- Flags/tools: `onrx_stats` histogram (p50/p99 of OnRxDone), `--loradebug` off baseline.

### B2-13 Debug output perturbs the timing it measures
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 2 | Yield: medium
- Evidence:
  - ONRXDONE_WARN_MS: counter readable only with loradebug, which adds 46 % of bytes
  - --loradebug (row 328): silently persists bDisplayInfo/bDisplayRetx, about doubles per-frame output
  - TM-30 (row 107): suspected printfdeb burst in a command handler behind a touch delay
- Draft:
  - **A measurement that needs debug output measures the debug output:** the OnRxDone time counter was visible only with `--loradebug`, which adds 46 % more bytes; a 50 ms warn threshold flagged 70-91 % of frames on UART boards because the threshold means print time there. *Check:* a timing instrument must be readable with logging off (STAT counters, histograms), its threshold is per sink, and enabling a debug flag must not persist other flags. State the logging configuration beside every timing number.
- Grep: `grep -rnE 'ONRXDONE_WARN_MS|bLORADEBUG' src`

### B2-14 Slow bus transfer on the loop path (software I2C OLED, full-screen SPI flush, SD in the UI path)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - TM-09/10: OLED on `_1_SW_I2C`, full 8-page redraw per message, 579 ms loop stall per frame
  - TM-52: display update about 570 ms on T-Beam Supreme, `setBusClock(400000)` guarded to Heltec only
  - TM-09-TBEAM3: hardware-I2C fix with explicit pins hung in `u8g2->begin()` on 4.35t field nodes
  - TD-05: `full_refresh=1`, single buffer, non-DMA push of 153600 B at 27 MHz about 45 ms per invalidation
  - TM-09b: u8g2 sets 400 kHz before every SH1106 transfer while the sensor path runs 100 kHz
  - TM-22: SSD1306 on `_1_HW_I2C` page mode, 8 transfers per frame
- Draft:
  - **Display and sensor transfers are the largest silent loop stall:** bit-banged I2C costs about 570-580 ms per frame (four times a minute is enough to hide LoRa frames), a full-screen non-DMA SPI push costs 45 ms per invalidation on a bus shared with SD and LoRa, and a clock set per driver for a shared bus is a trap. Fixes: hardware I2C with a full-frame buffer, CRC-32 skip of unchanged frames, partial refresh, 100 kHz on a shared bus (TM-09, TM-22, TD-05, TM-09b). A hardware-I2C change that passes on one board can hang `begin()` on another (TM-09-TBEAM3). *Check:* for each display driver (per board env) read the constructor (`SW_I2C` suffix), bus clock and buffer mode; compute bytes per frame over bus rate; measure the `display_tick` gap with the loop instrument on every board that uses it; confirm the same bus clock is used by all devices on it.
- Grep: `grep -rnE '_SW_I2C|_1_HW_I2C|setBusClock|setClock\(|full_refresh' src`

### B2-15 Flash or NVS write on every event (message id, config frame, HEY)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - CQ-05: `save_settings()` per originated frame, about 170000 NVS writes in a storm
  - sendHey (row 47): about 8,200 writes in 6.5 min at 21 HEY/s, flash wear
  - F7: each injected KISS frame triggers a 131-key NVS rewrite, blocks loop and RX
  - 304414f1: each `{SET}` frame triggered a flash save, now 10 min rate limit with pending flag
  - QA-RX-02: `deferred_save.h`, 600 s window, unsigned subtraction survives rollover
  - SendAckMessage (row 394): all eight `node_msgid++` sites save, nRF52 rewrites whole struct
- Draft:
  - **Persisting a counter or a remotely triggered setting on every event wears flash and blocks the loop:** `node_msgid++` followed by `save_settings()` at eight sites cost 1.5 kB writes per frame on nRF52 and about 20 NVS puts on ESP32; a remote `{SET}` or injected KISS frame could write flash per frame. Fix: persist per step (block persistence in `msgid_counter`), deferred save with a 600 s window and a pending flag, ACK ids from `millis()` with no flash write. A justification of "runs in the 1 kB timer task" was false (RX runs in a 16 kB task). *Check:* grep `save_settings(` and every NVS `put`/`commit` and classify the caller: per-event, per-frame or remote-triggered callers need a rate limit, a lazy-persist rule and a boot offset covering the unsaved window; write a test that counts writes over a long run.
- Grep: `grep -rnE 'save_settings\(|nvs_commit|prefs\.put' src`

### B2-16 Blocking gap is not found without a measured gap marker
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - C08: loop-task blockers (WDT-01, BATT-01, TM-20, TM-35, TM-09 ...) found by instrument loop gaps
  - TM-34: hostByName up to 31 s with no log line, instrument reports only aggregate `max_us`
  - TD-lvgl-stall: multi-second gaps 2.7-3.4 s observed, not investigated
  - G05-G06: suspected 870 ms and 2 s stalls only estimated, never measured
  - N-21: apparent USB-CDC RX death was a frozen loop task, check loop heartbeat first
  - H-12 / C-04: review rule, blocking calls name task and bound
- Draft:
  - **Blocking gaps are invisible in code review and in aggregate maxima:** a `max_us` hides which section blocked; a stall estimated from reading code (870 ms, 2 s) was never confirmed; a dead serial RX turned out to be a frozen loop while timer-task output kept streaming. *Check:* the loop carries named sections with a per-section gap marker (`[INSTR-LOOP]`, `LAST_LOOP_SECTION`), a scoped stall timer logs the single call that exceeded a limit (`[WIFI];stall`), and every performance claim cites a measured gap from a build with the marker. Keep an allow-list of blocking APIs and require each new blocker in a diff to name its task and upper bound (REVIEW H-12, review-fork C-04).
- Flags/tools: instrument build (`--instr`), RTC_NOINIT breadcrumb with section and `millis()`.

### B2-17 Per-frame heap churn on the RX hot path (Arduino String, JsonDocument, getValue copies)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - R3-09: `getTimeString()` returns String at 75 call sites, 56-112 B churn per RX frame
  - R2-04: callsign and path as Arduino String, about 14 malloc/free per RX frame (estimate)
  - R2-01: mheard pipe-text entry parsed three ways, 11 getValue String allocs, heap traffic caused failing BLE connects
  - f79edaed-stab04: String copies in `decodeAPRSPOS`, `aprsExtractTag`, relay loop detection
  - R3-15: JsonDocument allocated per EXTUDP datagram, about 600-1000 B transient
  - COMMANDCHECK-COPY: about 297 prefix checks each copy msg into a 100-byte buffer
- Draft:
  - **Hot paths pay heap and copy cost per frame:** Arduino `String` has no small-string optimisation (every non-empty string mallocs), so log lines with `getTimeString()`, by-value `String` parameters and per-datagram JSON documents fragment the heap and starve other consumers (NimBLE mbufs). Fix: stack buffers sized `MC_PAYLOAD_LEN+3`, `const String&` or `char*` overloads, struct records instead of text codecs, exact-match command variant. *Check:* in every function called from `OnRxDone`, `checkRX`, the relay and ring paths, list `String`, `new`, `malloc`, `JsonDocument` and by-value `String` parameters; count allocations per frame with a heap trace and give the per-frame budget.
- Grep: `grep -rnE 'String +[a-zA-Z_]+\(String [a-z]|getTimeString\(\)|JsonDocument ' src | wc -l`

### B2-18 Watchdog armed without an inventory of existing long blocks
- Home: §13.1 Watchdog Configuration (extend §3.4 cross-reference)
- Status: extends (§13.1 asks only whether a watchdog exists and what the timeout is; it lacks the rule to inventory blocking work before arming)
- Rows: 16 | Yield: high
- Evidence:
  - N-25-C3: commit 4c21cb49 armed TWDT at top of setup, 14+ unfed blocks became panic reboots
  - B-5: Ethernet DHCP wait 50 x delay(200) = 11 s each boot without DHCP
  - B-7: USB-CDC wait 5000 ms in setup, battery boot on CDC-on-boot variants, bench with USB never exercises it
  - N-17: WiFi scan and mode delays before first feed boot-looped a gateway Heltec V3
  - B-13: N-17 fix missed the AP branch, which returns before the added feeds
  - C-15: review rule, inventory of blocking work before a new feed or scope
- Draft:
  - **Arming a watchdog turns every old block into a reboot:** `esp_task_wdt_add(NULL)` on the first line of `esp32setup()` made 14+ pre-existing long blocks (WiFi bring-up, DHCP 11 s, GPS baud scan 12-16 s, USB-CDC wait 5 s, `--help`, `--showi2c` 12.6 s on a hung bus, E-Ink busy) fatal; the first fix (N-17) fed at four points and missed the AP branch (B-13). Conversely, feeding inside unbounded loops converts a reboot into a silent freeze, so bound the loops first. Hardware paths that the bench never exercises (battery boot without USB) are where the first field loop appears. *Check:* before arming or widening a task watchdog, grep every `delay`, `while`, library wait and driver init on the watched task and compute its worst case; arm at the end of `setup()`; wrap the feed in one helper (`watchdog_feed.h`) used by every long init; test each boot variant (no USB, no cable, no DNS, no GPS).
- Grep: `grep -rnE 'esp_task_wdt_(add|reset|init)|meshcom_wdt_feed|rtc_wdt|wdt_(enable|reset)' src`
- Flags/tools: boot test matrix per build env; reset-reason logging at boot (STAB-03).

### B2-19 Watchdog never fed, fed in the wrong place, or shorter than a legal job
- Home: §13.1 Watchdog Configuration
- Status: extends (§13.1/STAB-02 name registration; they lack the feed-site, long-test-render and legal-job-longer-than-timeout cases)
- Rows: 9 | Yield: medium
- Evidence:
  - audit#66: no task watchdog on the main loop, total loop hang undetected
  - C08-WDT: one loop iteration with a long sequence trips the watchdog although delay() is called
  - TM-41: `--disptest` runs inside one loop pass, node aborted at frame 61 (fed per frame after fix)
  - au-ux#17-20: 10-minute AU watchdog shorter than a legal about 36 min job
  - up#778: RAK4630 radio watchdog misbehaved with an empty TX queue (cause not stated)
  - 6ebf78ad: instrument producer waiting on a full ring did not feed
- Draft:
  - **Where and when the feed happens defines what the watchdog protects:** `delay()` does not feed the ESP32 task watchdog (stated once in `esp32_main.cpp` and relied on by an unsupervised setup); a diagnostic that runs synchronously in one loop pass never feeds (`--disptest`, `--tdshot`); a feed from the poll cadence hides a stuck state machine; a job watchdog (AU 10 min) shorter than the legal job aborts a valid run. *Check:* for every `esp_task_wdt_add` list the feed sites and the longest path between two feeds; check that a feed is not in a path that executes while the guarded work is stuck; check job-level timers against the maximum legal duration; verify each watchdog fires on a forced hang in a test (suspend the task).
- Grep: `grep -rnE 'esp_task_wdt_add|esp_task_wdt_reset|meshcom_wdt_feed' src`
- Flags/tools: `CONFIG_ESP_TASK_WDT_PANIC`, `LAST_LOOP_SECTION` breadcrumb.

### B2-20 Flash erase or long CPU0 operation starves the idle task
- Home: §3.4 Watchdog Timer Starvation
- Status: extends (§3.4 lists long operations without yield; lacks the "1-tick yield does not let IDLE run" and flash-erase cases)
- Rows: 6 | Yield: high
- Evidence:
  - AU-29: 19 x 64 KB erase holds CPU0 in ipc0 260-900 ms per block, IDLE0 starved 5.6 s, about 4 resets in 11 installs
  - 03a30cac: fix is a 20 ms sleep per block plus a bounded wait for the idle hook
  - AU-29-CAUSE: also in official 11.21 and 11.22
  - up#1328: erase held CPU0 up to 900 ms per block, idle task starved over 5 s
- Draft:
  - **Yielding for one tick does not let the idle task run when each step holds a core for hundreds of milliseconds:** the staging erase of 64 KB blocks keeps CPU0 in the ipc0 task with caches off for 260-900 ms and left only 2-3 ms between blocks, so IDLE0 starved past the 5 s task watchdog in about 4 of 11 installs; `CONFIG_SPI_FLASH_YIELD_DURING_ERASE` cannot split a block. The crash was stochastic, so a bisect over "good/bad" commits was sampling noise. *Check:* for any flash erase/write loop or long crypto, measure the per-step hold and the gap between steps, sleep long enough (20 ms) and wait bounded for the idle hook, log erase timing, and run about 10 installs per image before attributing a regression.
- Grep: `grep -rnE 'esp_partition_erase|spi_flash_erase|Update\.(begin|write)' src`

### B2-21 Timeout in the wrong unit, 1-tick yields and retry delays
- Home: §3.4 Watchdog Timer Starvation
- Status: extends (§3.4 mentions `delay(0)`; lacks the tick-versus-millisecond unit and retry-delay cases)
- Rows: 7 | Yield: medium
- Evidence:
  - NB-03: ACL-full retry `vTaskDelay(1)` spins the VHCI task, fixed to `pdMS_TO_TICKS(10)`
  - e4886037 / AU-04..06: TLS handshake timeout unit wrong
  - ETH-05: `initethfixIP()` waited 2.5 s where the PHY needs about 4 s, fixed to 8 s
  - PROD-LOCK-PTIME: `--ptime` fallback `30*60` commented minutes, timer multiplies by `1000*60`, 200 becomes 1800 min
  - up#228: reporter suspects the wait for IP is too short (cause not stated)
- Draft:
  - **A wait is wrong either in unit or in length:** `vTaskDelay(1)` is one tick (1-10 ms depending on `configTICK_RATE_HZ`) and works as neither a yield nor a retry interval; a TLS handshake timeout passed in the wrong unit failed AU downloads; a PHY wait of 2.5 s against a 4 s need left the IP unset; a seconds constant commented as minutes multiplied twice stored 30 h from a typo and re-applied it at every boot (PROD-LOCK-PTIME). `delay(0)` and `vTaskDelay(0)` are not guaranteed to feed or yield on every platform (§3.4). *Check:* for each wait or timeout argument, write the unit next to the constant and use `pdMS_TO_TICKS`; for each retry loop require a bounded count or deadline; for each hardware wait compare against the datasheet or a measured worst case on the board; clamp operator-supplied intervals to a documented range.
- Grep: `grep -rnE 'vTaskDelay\((0|1)\)|delay\(0\)|taskYIELD\(\)|portTICK_PERIOD_MS' src`

### B2-22 A persisted setting turns a long block into a permanent boot loop
- Home: §13.1 Watchdog Configuration
- Status: new
- Rows: 5 | Yield: high
- Evidence:
  - N-25: `--gps on` persisted before the baud scan crashed, one command bricks the node, USB reflash only
  - N-25 (catalogue): task watchdog subscribed at setup start, GPS scan about 16 s unfed
  - STAB-01: `startExternUDP` hostByName with DNS unreachable reboots at every boot
  - N-25 (changelog): release 08.21 deleted because of it
- Draft:
  - **A flag saved before the risky init runs makes a crash permanent:** `--gps on` was written to NVS, then the GPS baud scan blocked 12-16 s with the watchdog armed; every boot repeated it and the node was unreachable except by USB reflash (release 08.21 withdrawn). The same shape applies to `--extudp on` with no DNS. *Check:* for each setting that starts a slow or hardware-dependent init at boot, require one of: persist after the init succeeds, a boot-attempt counter that disables the feature after N watchdog resets (STAB-03 safe mode), or a recovery path reachable without USB. Test by setting each flag with the hardware absent and with the network down.
- Grep: `grep -rnE 'esp_reset_reason|boot.*count|safe.?mode' src`

### B2-23 Busy-wait or trap loop without timeout or yield
- Home: §3.4 Watchdog Timer Starvation (and B.5 STAB-05)
- Status: extends (§3.4/STAB-05 say every loop must yield; lacks the grep split "bounded by millis() versus only digitalRead/available" and the error-trap case)
- Rows: 15 | Yield: medium
- Evidence:
  - B-6: E-Ink `while(digitalRead(busy)==HIGH) yield();` no deadline, runs every received message
  - census (164): eleven `while (true);` error traps in `peri_lora.cpp`, plus `while(1)` elsewhere
  - census (157): `while(!digitalRead(TDECK_BOOT_PIN)) {println; delay(500);}` stalls setup forever
  - up#789 / doTX false path: endless CAD scan loop 100-200 ms cycle, radio never in RX, up to 51 s silence
  - up#1140 1: unconfigured button pin floats LOW, release wait took 12.6 s
  - B-2: spectrum page polls status with no timeout, reachable from the web UI
- Draft:
  - **Every wait loop needs a deadline, an exit on error and a yield:** E-Ink BUSY waits, `while(!Serial1)`, button release waits and spectrum status polls had no deadline; `while(true);` error traps after a bad radio call hang the board without a diagnostic or reboot; a state machine that returns false without arming RX spins CAD scans forever (doTX path). The census split is useful: all 40 `while(...millis()...)` loops carry a bound, the suspects are loops that contain only `digitalRead`/`available`. *Check:* grep `while\s*\(` and `for\s*\(\s*;\s*;` and classify each: deadline present, yield present, exit on error present; error traps become logged reboots (so the boot-loop guard B2-22 applies); for a state machine check that every return path re-arms the next state.
- Grep:
  - `grep -rnE 'while *\((true|1)\) *;|while *\(! *digitalRead|while *\(digitalRead' src`
  - `grep -rnE 'while *\(.*millis' src` (census: 40 hits, all bounded)

### B2-24 Polling tail or zero-timeout take where an event exists
- Home: §3.6 Over-Polling and Busy-Delay Loops
- Status: extends (§3.6 covers semaphore take with zero timeout in a task; lacks the Arduino `loop()` tail `delay(5)`, the "delay as sleep" and the PWR-01 current angle)
- Rows: 4 | Yield: medium
- Evidence:
  - census (149): unconditional `delay(5)` at the end of every `esp32loop` pass, loop capped near 200 Hz
  - census (167): zero-timeout takes in 9 places, all followed by the 5 ms tail
  - census (150): `delay(1000)`/`delay(60000)` in the main loop under `bDEEP_SLEEP`
  - PWR-01: RAK loop `delay(1)` polls, CPU may not sleep, no current measured
- Draft:
  - **The Arduino `loop()` tail delay is the same defect as §3.6 on the loop task:** RX is IRQ flag based, yet every pass ends in `delay(5)` ("save power for IDLE"), caps the rate near 200 Hz and adds up to 5 ms latency to everything on the loop task; `xQueueReceive(bleQueue,&item,0)` and mutex try-locks are polled at that rate. A `delay(60000)` inside the main loop for deep sleep blocks button and BLE servicing for a minute per pass. *Check:* grep zero-timeout takes (`xSemaphoreTake(...,0)`, `xQueueReceive(...,0)`) and loop-tail delays (census: 9 and 1); replace with a task notification or queue set with a bounded timeout, and for sleep use the platform sleep API with a wake source instead of `delay`; measure current (PWR-01) before and after.
- Grep:
  - `grep -rnE 'xSemaphoreTake\([^,]+,\s*0\s*\)|xQueueReceive\([^,]+,[^,]+,\s*0\s*\)' src` (census: 9 hits)
  - `grep -nE 'delay\((1|5)\)' src/esp32/esp32_main.cpp src/nrf52/nrf52_main.cpp`

### B2-25 Poll interval slower than the producer fills the buffer
- Home: §3.6 Over-Polling and Busy-Delay Loops (mirror case: polling too rarely)
- Status: extends (§3.6 covers polling too often; lacks the inverse "drain slower than producer")
- Rows: 7 | Yield: high
- Evidence:
  - GPS-01 (C24): GPS UART drained every 3 s, about 140 B/s into a 256 B ring, about 165 B lost per cycle
  - GPS-01..04: spliced sentences pass the 8-bit checksum 1 in 256, corrupt fix lon 0.000000 committed
  - up#1125: UART read loop ran only every `gps_refresh_intervall` (up to 60 s), jumping fixes
  - census (151): CSMA wait sliced into 10 ms steps because a 250 B GPS ring overflowed in 100 ms (upstream #1266)
  - T114-KEYS: keys polled not often enough
- Draft:
  - **A drain slower than the producer loses data silently, and checksums let corrupt data through:** polling GPS every 3 s (or up to 60 s) against 140 B/s into a 256 B ring lost 165 B per cycle; spliced sentences pass an 8-bit NMEA checksum about 1 in 256 and a null-island fix was committed. Fixes: drain every loop pass (`WZ_GPS_Feed`) and evaluate on a timer, larger RX buffer where possible, plausibility gates. The same coupling shows when a long `delay` has to be sliced to keep a ring alive (census 151). *Check:* for each buffered source compute rate x poll period against ring size and assert it (`rate*period <= ring`); find every long delay or block that runs on the task that drains the ring; add a test for the corrupted-sentence case.
- Grep: `grep -rnE 'setRxBufferSize|WZ_GPS_Feed|GPS_REFRESH_INTERVAL|gps_refresh_intervall' src`

### B2-26 millis() additive deadline comparison breaks at the 49.7-day wrap
- Home: §17.5 millis() Wraparound Safety
- Status: covered (only new evidence; the section already carries the confirmed field failure)
- Rows: 28 | Yield: high
- Evidence:
  - audit#68: `(timer + interval) < millis()` at about 33-70 sites, confirmed field failure, node froze
  - HEY-STORM-3.2: latches true once the sum wraps, block fires every pass, `heyinfo_timer = millis()` cannot recover
  - hey-storm (row 336): after millis wrap a node sent 14,557 HEY frames in one hour (overflow inferred from telemetry gap)
  - #1111: RAK4631 telemetry stops after about 2 months, millis rollover
  - F7-M1: 36 absolute-deadline assignments `X=millis()+N` and 17 comparisons `millis()>X`
  - STAB-05 (row 420) and G16: last remaining timestamp-vs-timestamp and `last+30000 > millis()` compares
  - DM3-F3 / F3: five raw `next_ms` compares in `msgstore`, wrap tests at 0xFFFFFFF0

### B2-27 Time arithmetic across widths, tasks and test shims
- Home: §17.5 millis() Wraparound Safety
- Status: extends (§17.5 covers the subtraction idiom; lacks 64-bit native shim and `time_t`, cross-task read order, and gaps of 2^31 or more)
- Rows: 7 | Yield: medium
- Evidence:
  - BPF8: `millis()-enqueue > LIMIT` without uint32 cast, native `unsigned long` is 64 bit, false drop on wrap
  - F7-M2: `time_t timeout=millis()` is 64-bit on arm-none-eabi, delta not mod 2^32
  - TM-46 / up#1162: loop read `millis()` before the chunk timestamp landed, delta underflowed, healthy OTA aborted
  - TIME-02: forward gap >= 2^31 ms read as backwards, battery filter frozen about 24.8 days
  - EXTUDP register (row 428): a paused "all" run stalls after 24.8 days unless reset
- Draft:
  - **The subtraction idiom still fails when the types, tasks or shims differ:** a native test shim with a 64-bit `unsigned long` hides the wrap and makes a hardware wrap a false drop (BPF8); a `time_t` variable holding `millis()` is 64-bit on ARM; a cross-task delta whose second timestamp lands later than the reader's `now` underflows to about 2^32 and aborts a healthy transfer (TM-46); signed compares misread gaps of 2^31 ms or more (24.8 days). *Check:* every time variable is `uint32_t` and every difference is cast `(uint32_t)(now-t)` or `(int32_t)(now-t)` by intent; for timestamps written by another task, read `now` after the stamp or tolerate negative deltas; run each time-based suite with `now` near `0xFFFFF000` and near 2^31, and with the shim `millis()` returning a true 32-bit value.
- Grep: `grep -rnE 'time_t +[a-z_]+ *= *millis|\(int\)\s*millis|unsigned long +[a-z_]+ *= *millis' src`
- Flags/tools: `-Wconversion`, `-Wsign-compare`; native tests at wrap (`test_millis_rollover`).

### B2-28 "Never"/"last seen = 0" initialisation read as a recent timestamp
- Home: §17.5 millis() Wraparound Safety
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - GPS-AUTOSYM-03: timestamps start at 0 so `(millis()-ts)<120000` is true for 120 s after boot, car symbol chosen
  - CET-AGE-LOG-01: sweep called with `now_ms=0`, age printed 4294448 s
  - up#1295: NEXT countdown unsigned subtraction wraps at six places
  - ETH-04 F2: HW-reset gap must survive wrap and the first reset at time zero
  - RTC-3 (row 401): refresh gate needs `timer==0` first-run trigger as well as the wrap-safe compare
- Draft:
  - **A timestamp initialised to 0 means "just happened" for the first interval after boot, and a missing `now` becomes a huge age:** `last = 0` with `(millis()-last) < window` is true during the first window; `age = 0 - enqueue_time` underflows; an unsigned countdown wraps when the target has passed. MeshCom's good idiom is `millis()|1` as "never written" sentinel plus an explicit `seen` flag. *Check:* for every static timestamp, ask what the compare returns at boot and at `now=0`; use a separate valid flag or the `|1` sentinel; clamp countdowns (`max(0,..)` on a signed difference); add tests with first event at time zero.
- Grep: `grep -rnE 'static +(unsigned long|uint32_t) +[a-z_]*(ts|time|last)[a-z_]* *= *0' src`

### B2-29 Narrow time and counter fields wrap before the system does
- Home: §17.5 millis() Wraparound Safety (and §19.1 length/counter width)
- Status: new
- Rows: 7 | Yield: high
- Evidence:
  - TIME-01 / neo-121: `(uint16_t)(millis()/60000)` jumps 6046 to 0 at wrap, next sweep wiped the neighbour matrix, 39 sites
  - nbr-M2: 16-bit minute stamps wrap after about 45 days, ghost cell "fresh" again
  - BP-M8: `bpNextMsgId` returns 0 once at the 49.7-day rollover
  - dm-s0-F5: never-acked entry stays used across the NNN wrap (about 1000 frames), stale sent time
  - MC5-W1 test_nbr_matrix: sweep must clear a ghost cell before it can wrap fresh again
- Draft:
  - **A narrow time field has two wrap points and the narrow wrap is rarely the one tested:** 2^32 ms is not a multiple of 65536 minutes, so a 16-bit minute stamp jumps at the millis wrap (6046 to 0) and the next sweep deleted every row; a 16-bit stamp also wraps by itself after 45 days and makes stale cells fresh; a counter derived from `millis()` returns 0 once; a 10-bit message counter wraps after about 1000 frames and reuses stale slots. *Check:* for each stored time or counter field give its width, wrap period and the arithmetic used to compare; require one helper (`uptimeMin16()`) and a sweep that clears entries older than half the range; test the millis wrap and the field wrap independently, plus "ghost" entries.
- Grep: `grep -rnE '\(uint16_t\)\s*\(?millis|uint16_t [a-zA-Z_]*(min|stamp|ts)' src`

### B2-30 Wall-clock ageing on a node without valid time, and two clock domains
- Home: NEW SECTION "17.7 Clock, time zone and DST" (place after §17.5)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - NC-01 / NC-01-CAUSE: `mktime` on unset fields gives -1, every entry stale, NCNT 0 announced; same in three 12 h prunes
  - NC-02: wall-clock aging sites in via, web mheard and path prunes not converted by NC-01
  - ck-NOTSET / 4d0d1756: GPS-clock node never sets system clock, `time()` counts uptime, two stamps in two domains
  - AU-22: epoch from local or unset clock, `ck=` wrong before the clock was set
  - up#144: web mheard dates all 01.01.2023 (time not set)
  - mheard (row 50): "last hour" neighbour count was a 12 h wall clock until 2026-08-31, 690 of about 1,440 nodes window-unknown
- Draft:
  - **Age and interval logic must run on a monotonic clock, not on wall time that may be unset, stepped or in another domain:** without NTP/GPS `getUnixClock()` returns garbage, and `epoch + window` wrapped so every MHeard entry looked expired (NC-01, nine sites over three rounds); a node whose time comes from GPS never sets the system clock, so `time()` counts uptime and an age built from two stamps mixes domains (4d0d1756). *Check:* grep `getUnixClock|time\(|mktime|localtime` in every ageing, expiry and prune path; ageing uses `millis()` stamps with the subtraction idiom; wall time is used only for display and for schedules after a validity flag is true; each stamp stored beside its domain; when wall-clock ageing must stay, show the firmware version with the value so older nodes are identifiable (row 50). Write a test with no clock set.
- Grep: `grep -rnE 'getUnixClock|mktime|localtime|time\(NULL\)|time\(nullptr\)' src`

### B2-31 Clock source arbitration: stale or scattered sources step the clock backwards
- Home: NEW SECTION "17.7 Clock, time zone and DST" (place after §17.5)
- Status: new
- Rows: 27 | Yield: high
- Evidence:
  - CET-AGE-01 (e7c4bd32): a second server stream delivers `{CET}` 20-115 s stale, clock stepped back up to 114 s
  - b08c5ea5 / CET-SCATTER-01: beacons of one origin carry different ages, clock stepped 2-6 s both ways, 10 of 11 sets
  - 885fa3b3: no source rank, `{CET}` could step the clock after NTP/GPS; rank NTP>GPS>phone>RTC>`{CET}`
  - GPS-NTP-FLICKER: GPS time without fix overrode valid NTP, display flickered :12 :13 :12
  - up#1340: relayed beacon carries first sender's time, every hop makes it older, restamp before TX
  - CLK-01-F4: RTC boards never take `{CET}` (`!bRTCON` gate)
- Draft:
  - **Every clock setter needs a rank, a freshness gate and a step guard:** MeshCom took time from NTP, GPS (with and without fix), phone, RTC and `{CET}` beacons, with inconsistent gates. Consequences: backward steps of up to 116 s, 2-6 s scatter per beacon from different gateways, display flicker when two sources differ by 1 s, and a relayed beacon that ages at every hop. Fix: one funnel `Clock::SetClock()`, a rank (`time_rank.h`), forward-only filter with quorum for a step back, holdover timers (1 h/6 h), age gate on both TX and acceptance, restamp before TX. *Check:* list every caller of the clock setter; for each give source, validity gate, freshness limit and whether it may step backwards; confirm one funnel; run a bench replay with beacons of different ages and count backward steps (target 0); add the gate on the receive side, not only on forwarding. Also check the transit age when judging clock accuracy from beacons (CLK-01-CETage).
- Grep: `grep -rnE 'setCurrentTime|SetClock\(|CLK_SRC|cetStepAllowed' src`

### B2-32 Time source consumer not wired: NTP request sent, reply never read
- Home: NEW SECTION "17.7 Clock, time zone and DST" (place after §17.5)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - TM-45: NTP reply consumed only in the gateway block, non-gateway node sent a request every 60 s and got 0 of 545 replies in 9.1 h
  - GWNET-F3: ESP32 pumps NTP only without a GPS fix, gateway with fix gets no NTP
  - NTP-01 / TM-NTP-POLL: `setUpdateInterval(1 h)` is dead because the caller forces `requestNow()` every 15 min
  - up#405: after normal start NTP fails after 15 min (cause not stated)
  - up#963: clock jumps after NTP "no update possible", recurred after closure
- Draft:
  - **A request path without a reply path, or a configured cadence that a caller overrides, leaves the node without time:** the NTP answer was harvested only under `--gateway on`, so a node without gateway and GPS never had a valid clock and sent 545 unanswered requests; a configured one hour interval was dead because the caller reset the due time every 15 minutes. *Check:* for each request/response pair confirm that every build and mode that sends also consumes (reply counters: sent, ok, timeout), that conditions gating the request match those gating the reply, and that the interval constant is the only owner of the cadence. Log request/ok/timeout counts and add a soak check "node without gateway and GPS gets time".
- Grep: `grep -rnE 'ntpHarvestReply|tryConsume|requestNow|setUpdateInterval|NtpAsync' src`

### B2-33 Clock set or timestamp built from unvalidated input
- Home: NEW SECTION "17.7 Clock, time zone and DST" (place after §17.5)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - gps-F1: spliced RMC with damaged time term parses as h=0 m=18 or h=99, only `year>2023` guards `setCurrentTime`
  - RX-08: `{CET}` only checks `Year>2023`; month, day, hour unvalidated; `tm_isdst` uninitialised
  - mh_phone: MH frame without a clock, age > 0 could wrap to a plausible date; topo.dat saved without a clock
  - MC5-W4 test_mh_phone: no frame built without a clock or with epoch 0
  - FORMAL-01 mbedTLS #1: certificate date check without valid RTC, floor from build date wins over a wrong old clock
- Draft:
  - **Setting the clock or stamping data from one unvalidated field poisons everything downstream:** a year check passes damaged `h/m/s`; a broadcast sets the clock without checking month, day or hour; an MH frame, a saved topology file and a TLS date check use a clock that may not be set. *Check:* every clock setter validates the full calendar (ranges of every field, not just the year) and rejects `epoch 0`; every consumer of "now" has a defined result for "no clock" (encode as unknown, drop the frame, fail closed for certificates); store UTC epochs, not local time (topo.dat).
- Grep: `grep -rnE 'Year *> *20|year *> *202|isdst' src`

### B2-34 Time zone, DST and RTC offset arithmetic (offset applied twice, local written as UTC)
- Home: NEW SECTION "17.7 Clock, time zone and DST" (place after §17.5)
- Status: new
- Rows: 27 | Yield: high
- Evidence:
  - RTC-1: ESP32 wrote node-local time into the UTC RTC, offset +2 shows UTC+4 after losing GPS/NTP
  - RTC-2: nRF52 applied `node_utcoff` twice reading the RTC, hidden by default offset 0
  - TZ-01: fixed float `node_utcoff` changed by hand at DST, ESP32 default +2 wrong five months a year
  - bcf8f083: DST switch required a new time source; XML station offset overwrote a rule's offset
  - clock.cpp libc TZ (row 403): setting libc TZ would apply the offset twice, own `tz_rule` parser
  - mheard UTC offset: `(60*60+24)` used instead of 3600, float offset cast to int lost half hours
  - AU-R-10: version tag has no year, node dated 04.20 sees release 10.25 as older
- Draft:
  - **Keep one convention (RTC and stored epochs in UTC, offset applied once on display) and one writer for the offset:** local time written into a UTC RTC and an offset added again on read gave UTC+4 for +2 nodes (RTC-1/RTC-2, hidden by default offset 0, no bench node has an RTC chip so only host-tested); a fixed offset needs manual change at each DST switch (TZ-01); several writers of `node_utcoff` overwrite a rule-derived offset; float offsets lose half hours when cast to int; a release tag without year compares wrong across the year. *Check:* grep every RTC write and read and confirm UTC both ways; test with offset +2 and -5.5 and with offset change at DST (re-anchor per wall-clock minute, `tzReanchor`); enumerate writers of the offset variable and give each a rule; keep host `localtime_r` out of firmware if it would double-apply; check `localtime` vs `localtime_r` reentrancy (RACE-08); logs carry the zone and a DST marker (meshlogger); compare dates with a year.
- Grep: `grep -rnE 'node_utcoff|setRTCNow|localtime\(|node_tz' src`

### B2-35 Inverted, reset-every-pass or never-armed timers
- Home: NEW SECTION "17.8 Timers, holds and rate limits" (place after §17.7)
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - RTC-3: "once per minute" gate was `< 60000`, inverted: I2C RTC write every loop pass
  - RTC-3 (row 401): a naive `>= 60000` fix would never run because the NTP write sat in a once-per-boot block with timer 0
  - POSINFO-LAG-01 / up#1315: idle pass refreshed `posinfo_timer_min` every pass, every beacon 30 s late, first-fix beacon never sent
  - POS-30S-FLOOR: cadence = interval + 30 s, also TRACK 20 s
  - 40c1c47d: neighbour-count trigger never fired
- Draft:
  - **A timer must be stamped on the event it measures, not refreshed on every idle pass, and its comparison must have the right direction:** `posinfo_timer_min = millis()` in the else branch of every pass started the 30 s spacing only when the beacon became due; `< 60000` instead of `>= 60000` wrote the RTC on every pass while data was valid and never on nRF52. A mechanical fix of one half can disable the other (timer starts at 0). *Check:* for each timer ask who writes the stamp, on which branch and how often; grep `= millis()` assignments outside the event branch; test the sequence "idle for N passes, then event" and "first event after boot"; state the expected cadence (interval, not interval + floor) and assert it in a host test with a simulated old and new behaviour.
- Grep: `grep -nE '_timer[a-z_]* *= *millis\(\)' src/esp32/esp32_main.cpp src/nrf52/nrf52_main.cpp`

### B2-36 Clock tick counts the planned second instead of the elapsed time
- Home: NEW SECTION "17.8 Timers, holds and rate limits" (place after §17.7)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - CLK-01-F3: each tick counted exactly 1 s, free-running clock lost 11-17 s/h, a 3 s blocked pass counted 1 s
  - 68ee6dcf: `clockTickStep` counts elapsed whole seconds and carries the remainder
  - up#1277 1.1: OLED clock ran 1-2 min slow then jumped; redraw only at second 0/15/30/45
  - CLK-01-F2: clock line drawn only when `node_date_second` is 0/15/30/45, a pass that misses the second skips a quarter
- Draft:
  - **Counting ticks loses every late tick; sampling a second by equality misses it:** a software clock that adds one second per call drifts by the sum of loop latency (11-17 s/h here), and a redraw gated on an exact second value is skipped when the pass misses it. *Check:* any software clock, countdown or periodic action computes elapsed time from the monotonic clock and carries the remainder (`clockTickAdvance`); gates use `>=` against the last action, not `==` on a sampled value; test with a blocked pass of several seconds and with 3600 late ticks.
- Grep: `grep -rnE 'clockTick|CheckEvent|node_date_second *%' src`

### B2-37 Hold or rate limit re-armed by every event (starvation) or shorter than the path latency
- Home: NEW SECTION "17.8 Timers, holds and rate limits" (place after §17.7)
- Status: new
- Rows: 20 | Yield: high
- Evidence:
  - QRT-ROOT: CSMA hold restarts after every received frame (incl. CRC errors), one node at 41-43 % RX load sent 0.0 % with 16-19/20 queued
  - QRT-G: every received frame re-arms the hold at the same attempt, 316 interruptions, head frame waited 60 s
  - ACK-AGE-01 / up#1311: relay ACK waited median 6.1 s, max 24.8 s, only the 20 s age floor ended it
  - up#1247 1.2: own beacons at priority 4/5, one node lost 34 of 49 own WX beacons to TTL
  - de6a7caa: replayed RM sync stamped the command rate limiter, genuine commands blocked 10 s
  - TXP-01: CSMA window fixed at arm time, higher-priority enqueue does not shorten it
  - M1 / RM-Q-01: retry timer or fixed 10 s lock shorter than the multi-hop answer latency
- Draft:
  - **A timer that every event restarts never fires on a busy channel, and an attacker or noise source can hold it:** each received frame (even CRC errors) re-armed the full CSMA hold without raising the attempt counter, so busy nodes sent 0 % while the median frame gap (2.7 s) was shorter than the hold (4.5 s); a replayed RM sync stamped the command limiter; own beacons queued at relay priority lost to TTL. Fixes: an age floor per priority (stage 1 at 6 s for ACKs, 20 s, 60 s), shorten the running timer when a higher-priority entry is enqueued, a separate limiter for unauthenticated sync, honest counters. The opposite fault is a retry or lock timer shorter than the path latency (median 30 s, p99 286 s per hop): it produces duplicates, not deliveries. *Check:* for each hold, backoff, limiter and TTL list every event that re-arms it, whether the re-arm preserves progress (attempt count, age), and the maximum total wait; compute the starvation bound against the measured event rate; test with a continuous event stream and check that the head item is eventually served; compare retry timers with the measured latency distribution.
- Grep: `grep -rnE 'csma_reset|csma_timeout|iReceiveTimeOutTime|CSMA_AGE_STAGE' src`

### B2-38 Filter and hysteresis constants tied to call cadence instead of elapsed time
- Home: NEW SECTION "17.8 Timers, holds and rate limits" (place after §17.7)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - neo-119 / row 49: fork-neo branches ran battery check at 30 s instead of 500 ms, EMA constant 10 s became 10 min
  - neo regression (test): EMA with fixed alpha, dt-based EMA required
  - neo-89: slowing `BattTimeWait` to 30 s would delay the T-Beam-1W fan hysteresis up to 30 s
  - gps-F2: altitude Kalman adds Q per update, nRF52 1 s vs ESP32 3 s gives 136 s vs 408 s time constant
  - GPS-11-gap: a gap over 30 s re-seeded FIXED; the reject timer counted a full gap
- Draft:
  - **Per-call smoothing and counters change meaning when the call rate changes:** an EMA with fixed alpha, a Kalman Q added per update and "N consecutive absent reads" scale with the cadence; a comment "behaviour-identical" was true for nRF52 only, and a timer block shared with fan hysteresis could not be slowed. *Check:* whenever a call period changes (or differs per platform) list every filter, hysteresis, counter and timeout fed from it; require dt-based updates (alpha from elapsed time, `Q*dt`), cap a single gap (`POS_KF_DT_MAX_MS`), and a test that gives the same value at the same wall time regardless of call rate.
- Grep: `grep -rnE 'loopInterval_|BattTimeWait|FanTimeWait|ALT_KF|ema' src`

### B2-39 Exhaustive scan or diagnostic probe on the boot path for a debug-only result
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - TM-16: `SetupUBLOX` read MON_VER only for a debug line (500 ms timeout plus 1000 ms WaitPause)
  - 83 (GPS detection): scanned all eight baud rates, 12000 ms; stop at first valid sentence, 38400 first: 321 ms
  - TM-16/TM-20-SCAN: WiFi `scanNetworks` 3-5 s before `begin()` though the result was discarded
  - N-26: `SetupUBLOX` called unconditionally into the void, about 9 s boot cost
  - up#1102 B-15: baud scan chose argmax with no minimum, 9600 first though modules run at 38400
- Draft:
  - **A probe that always runs to its timeout, or a scan that tries every option, is pure boot latency:** MON_VER always ran into its 500 ms timeout for a debug line (GPS init 3503 ms to 899 ms after gating on `iGPSDEBUG>=2`), baud detection tried all eight rates (12 s, 321 ms after early exit), and a result-discarding WiFi scan cost 3-5 s. *Check:* for every boot-time probe and scan ask whether the result is used, whether it can stop at the first valid answer, whether the likely option goes first (by hit probability) and whether a minimum evidence threshold exists; gate debug-only probes on the debug level.
- Grep: `grep -rnE 'detectBaudrate|SetupUBLOX|readUBXbin|MON_VER|scanNetworks' src`

### B2-40 Work repeated on every loop pass or for unchanged state
- Home: §26.4 Do-Work-Only-When-Needed (Fan-out Short-Circuits)
- Status: extends (§26.4 covers fan-out with zero consumers; lacks per-pass repetition for unchanged state, redraws, logs and decode caches)
- Rows: 15 | Yield: medium
- Evidence:
  - WEB-STOP-01: without IP `startWebserver` called `stopWebserver` every pass (`MDNS.end()`, log line)
  - TM-21: with `--debug` and no IP, "[WEB] no ip set" at about 125 lines/s
  - TM-08: header labels rewritten every 500 ms unconditionally, 36.9 invalidations/s idle, 7.0/s with change gate
  - TM-04: `SD.exists()` on SPI2 per incoming message, moved to the audio task under the bus mutex
  - TD-09: each map build decoded every PNG tile (344-566 ms), 12-slot LRU cache gives 32 ms
  - WEB-D12: unknown path or method answers 200 with a full scaffold page (4.5-7 kB heap peak)
  - neo-heapMon: heap monitor polled every 60 s only to suppress a print
- Draft:
  - **Unchanged state must not be redone:** a stop function called every pass, a status line printed every pass, a label written every 500 ms, a tile decoded per redraw, a full page built for a favicon request, a heap poll whose result is discarded. Each costs loop time, bus time or heap, and each shows as "idle load". *Check:* for every periodic block ask "what changed since the last pass"; add a change gate (`label_set_if_changed`, `webStopShouldAct()`), cache decoded results, print once per state change, and reject early (404/405) before building a page; verify with an idle invalidation or call counter (before/after number in the commit).
- Grep: `grep -rnE 'lv_label_set_text|MDNS\.end|stopWebserver|SD\.exists' src`

### B2-41 Fan-out and queueing short-circuit on zero consumers
- Home: §26.4 Do-Work-Only-When-Needed (Fan-out Short-Circuits)
- Status: covered (only new evidence)
- Rows: 1 | Yield: low
- Evidence:
  - F14: `queueKiss()` also queues HEY frames that `buildAx25` discards; HEY evicts text/position from the 2 slots

### B2-42 Self-triggered or injected sends without a rate floor
- Home: NEW SECTION "17.8 Timers, holds and rate limits" (place after §17.7)
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - FL-01/FL-02: 25,146 position frames in 21 minutes from one node, fixed by 30 s floor on shot paths
  - TRK-01: track mode drives beacon cadence to 10 s on a channel with about 1 packet per 8 s
  - PING-NRF-01: nRF52 pinged without budget, now budget after `--ping start`
- Draft:
  - **Every path that can originate a frame needs a floor, not only the periodic one:** shot paths (`--sendpos`, button, EXTUDP, `--sendhey`) bypassed the beacon timer and one node sent 25,146 position frames in 21 minutes; a cadence option can exceed the channel capacity unless the UI warns. *Check:* enumerate every call site of the send function and give each a minimum spacing and a total budget; test the worst case (command in a loop, button held, injected frames).
- Grep: `grep -rnE 'sendPosition\(|sendHey\(|posinfo_shot|SendPing|sendPing' src`

### B2-43 Busy-wait spin in an event sink (addMessage and boot status messages)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - G06: `addMessage` busy-wait of 2 s (`lv_task_handler + delay(5)`) on WiFi/GPS events, 8 s at boot
  - TM-15: eight boot status messages block 2 s each, node not receive-ready for 16 s, CLIENT STARTED 17.8 s
  - BP-M6: 100 ms spin per rejected message, blocking sinks run per episode
  - T-Deck boot row: device ignores serial about 11 s after CLIENT STARTED
- Draft:
  - **A status message that waits "so the user can read it" blocks the node per event:** each of eight boot messages spun for 2 s and each rejected message for 100 ms. Fix: pump the UI for 100 ms (boot 17.8 s to 4.6 s) or show the message from a timer. *Check:* grep `addMessage(` and sink functions for `delay`/spin loops; a user-visible hold time belongs to the UI timer, never to the caller; measure time to first RX after boot.
- Grep: `grep -rnE 'lv_task_handler\(\);\s*delay|addMessage\(' src`

### B2-44 Long synchronous feature work on the loop task (audio, spectrum sweep, sensor wait, map composite, diagnostics)
- Home: NEW SECTION "3.7 Unnecessary delays and blocking calls" (place after §3.6)
- Status: new
- Rows: 28 | Yield: high
- Evidence:
  - TM-01: `play_cw()` blocks loopTask about 1.1 s per message (1552 ms freeze per acked message), audio task and queue gives 23 ms
  - TM-02: audio task created at priority 50 (clamped to 24), above WiFi/BT and lwIP, fixed to priority 3
  - WEB-D1 / B8: spectrum sweep in the HTTP handler, 70-80 steps, over 4 s with radio in FSK, new `uint16_t[33]` per step never freed
  - SENS-06a/b: CCS811 `delay(500)` per miss, up to 10 x 500 ms in setup reached via `--811 on` from the loop
  - TD-14: each map recomposition (SD read plus PNG decode, 470-750 ms) blocks the loop, composed twice per tab pick
  - TD-34 / TM-41: `--disptest` runs synchronously in `commandAction`, drops the console
- Draft:
  - **Features that take 0.5-5 s run as a task, a queue consumer or a polled state machine, never inline:** tone generation, spectrum sweeps, sensor ready waits, map composition, and diagnostic runs each froze LoRa RX/TX, serial, web and BLE for the duration, and a runtime command reused setup code with its multi-second waits (`--811 on`). Task priority matters: a priority-50 audio task outranked WiFi and BT; a handler that starts a sweep must also release what it allocates. A source-pin test (no `delay(` in the driver) and a pure poll helper (`mcu811_poll.h`, `spectral_sweep`) keep the fix in place. *Check:* list every feature with a duration above one loop budget (about 20 ms) and confirm its execution context; give each worker task a priority below the network stack; require a state machine polled once per pass with a per-step timeout and an explicit user action to start; protect a shared bus with a mutex (SPI2).
- Grep: `grep -rnE 'xTaskCreate(Pinned)?|play_cw|spectralScan|loopMCU811|sdmap_refresh' src`

### B2-45 32-bit `time_t` epoch overflow in 2038
- Home: §17.5 millis() Wraparound Safety (new bullet "epoch" for the calendar clock)
- Status: new
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history; general C/C++/embedded knowledge
- Draft:
  - **Calendar time stored in a signed 32-bit `time_t` or `int32_t` overflows on 2038-01-19:** toolchains differ (`time_t` is 64 bit on ESP-IDF 5, may be 32 bit on older newlib builds and in on-air or flash formats that store epoch seconds). *Check:* grep stored and on-air epoch fields and `time_t` casts; check the width in each protocol and settings layout; test with epoch 2^31 and with dates in 2040 (certificate and AU schedule checks, `fw_tls_time.h`).
- Grep: `grep -rnE 'int32_t.*(epoch|time)|\(long\) *time|\(int\) *time' src`

## Part 2: Top patterns

**1. A delay with no stated source is a finding, and a delay on the loop path is a lost-frame risk.** 287 delay sites exist in `src/`; 51 are `delay(100)`, 13 of them in the `--help` printer, the project's default guess (census). The same guess shows up as 2 ms after every RX restart, 100-1000 ms between GPS config steps, and `delay(2000)` before reboot inside a web handler (B9) or console command. *Check:* list every `delay`/`vTaskDelay`/`delayMicroseconds`, require a named constant with the device event it waits for, replace waits on a device with a bounded poll, and move reboot and flash work to a deadline serviced from the loop. → §3.7 (B2-01, B2-02, B2-03, B2-04)

**2. Blocking calls on the loop task freeze radio RX, serial, BLE and the watchdog at once.** `WiFi.hostByName` two times up to 31 s, stock NTP `forceUpdate` (1 s, nRF52 1.6 s), `scanNetworks` 3-5 s, `Ethernet.begin(…,10000)` with no cable (minutes), `esp_wifi_get_mode()` during a scan, software I2C OLED 579 ms per frame, tone generation 1.1 s per message, CCS811 `delay(500)`. Each looked like "node hangs sometimes". *Check:* from `loop()` and every command reachable in `loop()` grep the allow-list of blocking APIs, require task and upper bound for each, and measure with a gap marker that names the section. → §3.7 (B2-07, B2-14, B2-16, B2-44)

**3. A web server in the loop task lets one slow browser reboot the node and drop frames.** About 1100 small `print()` calls each issue a TCP write that waits up to 10 x 1 s on a full window, with a 5 s task watchdog; field TASK_WDT reboots followed (WEB-WDT-01, cc48f720, soak0928-3). While the loop waited, the SX126x single-packet buffer was overwritten: 16 of 44 frames lost (WEB-RX-01). *Check:* all web output goes through the bounded buffer (2 s stall, 15 s budget), every long page loop feeds per row, and head/body readers carry total deadlines; test with a trickle-reading client and compare against a reference receiver. → §3.7 (B2-09, B2-10, B2-11)

**4. Arming a watchdog without an inventory of long blocks turns old blocks into boot loops, and a persisted flag makes the loop permanent.** The task watchdog on the first line of `esp32setup()` made 14+ pre-existing blocks fatal (GPS baud scan 12-16 s, DHCP 11 s, USB-CDC wait 5 s, WiFi bring-up); `--gps on` was saved before the scan, so every boot crashed and only a USB reflash helped (N-25, release withdrawn). *Check:* inventory every block on the watched task before arming, arm at the end of setup, feed through one helper, persist risky flags only after the init succeeds or guard them with a boot-attempt counter, and test each boot variant (no USB, no network, no GPS). → §13.1 (B2-18, B2-19, B2-22)

**5. Console output blocks at baud rate.** UART console boards had a 0 B TX buffer: every print blocked at 115200 baud (87 us/B), `OnRxDone` median 77.9 ms with 91 % of it print time; 1024 B still blocked (p99 54.7 ms), 2048 B gives p50 4.4 ms. nRF52 `Adafruit_USBD_CDC::write()` blocks forever on a full FIFO and silences the timer task too. *Check:* for every console sink record TX buffer size and full-buffer behaviour (block, drop, count), multiply log volume per frame by byte time, and test with the host cable pulled. → §3.7 (B2-12, B2-13)

**6. Wall-clock ageing breaks on nodes without time, and clock sources fight each other.** `getUnixClock()` with no NTP/GPS returned garbage, every MHeard entry looked expired and NCNT stayed 0 (NC-01, nine sites, three rounds); with a clock, `{CET}`, GPS (with and without fix), NTP, phone and RTC stepped it back by up to 116 s or 2-6 s per beacon. RTC offsets were applied twice (RTC-1/2). *Check:* ageing runs on `millis()` stamps, every clock setter goes through one funnel with a rank, freshness gate and step guard, RTC stores UTC only, and each setter validates all calendar fields. → §17.7 (B2-30, B2-31, B2-33, B2-34)

**7. Timers must be stamped on the event, compared in the right direction and survive the wrap.** `(start+timeout) < millis()` at 33-70 sites froze nodes after about 49 days (audit#68); a 16-bit minute stamp jumps at the millis wrap and wiped the neighbour matrix (TIME-01); `< 60000` instead of `>= 60000` wrote the RTC every pass; refreshing `posinfo_timer_min` every idle pass made every beacon 30 s late; a 64-bit native shim hides the wrap. *Check:* every difference is `(uint32_t)(now-t)`, every stored time field has width and wrap period stated, each timer has one stamping site on the event branch, and every time-based suite runs near 0xFFFFF000 and with a 32-bit shim. → §17.5, §17.8 (B2-26, B2-27, B2-29, B2-35)

**8. A hold that every event re-arms is starvation.** Every received frame (CRC errors included) restarted the full CSMA hold at the same attempt, so a node at 41-43 % RX load sent 0.0 % and relay ACKs waited median 6.1 s, max 24.8 s until the 20 s age floor. *Check:* for each hold, backoff, rate limiter and TTL list every event that re-arms it and whether progress (attempt, age) survives; add an age floor, test with a continuous event stream, and compare retry timers with the measured path latency. → §17.8 (B2-37)

## Part 3: Proposed new sections

### NEW SECTION "3.7 Unnecessary delays and blocking calls" (after §3.6)
- Scope: `delay()` without source, settle times, blocking calls and waits on the loop task or in callbacks, web send path, console printing, slow buses, boot probes, synchronous feature work, gap markers.
- P-ids: B2-01 to B2-17, B2-39, B2-43, B2-44.
- Intro: Starvation (§3.4) and over-polling (§3.6) describe the watchdog and the CPU; this section covers the third cost of a time call, the latency it adds to everything else on the same task. Every delay, wait and blocking library call on the loop task, in a callback or under a lock must name its cause, its task and its upper bound, and be visible in a measured gap marker.

### NEW SECTION "17.7 Clock, time zone and DST" (after §17.5)
- Scope: wall clock validity, clock source arbitration, NTP wiring, time zone, DST, RTC offsets, ageing on monotonic time.
- P-ids: B2-30, B2-31, B2-32, B2-33, B2-34, B2-45.
- Intro: The wall clock is a separate and weaker resource than `millis()`: it may be unset, stepped, written from several sources and shifted by an offset. Audit every consumer of wall time for "no clock", every setter for rank and validation, and every conversion for exactly one offset application.

### NEW SECTION "17.8 Timers, holds and rate limits" (after §17.7)
- Scope: timer stamping, inverted compares, elapsed-time clocks, holds and limiters re-armed by events, rate floors, cadence-bound filters.
- P-ids: B2-35, B2-36, B2-37, B2-38, B2-42.
- Intro: A timer defect rarely fails a unit test because the state it needs (idle passes, a continuous event stream, a changed cadence) is not set up. For every timer and limiter name the stamping site, the re-arm events and the worst-case wait, and test with an event stream that never stops.

## Part 4: Unassigned

Format: `id (from: gatherer): reason`. Row line numbers in the topic file are in brackets where an id repeats.

- m8 (archive-defects-1) [line 6]: protocol and statistics issue (fresh msg_id per L2 attempt inflates server statistics), not timing.
- setlog-F7 (archive-defects-2): ring-depth sampling order, race rather than timing.
- hey/h counter row (archive-other-1, "-"): reading note on counters, no defect.
- static frame rings 20 x 246-260 B (archive-other-2, "-"): memory sizing, not timing.
- BLE TX latency 5 s (archive-other-2, "-"): CSMA backoff by design, no defect.
- BL-03 (backlog-1): tuning constant of the altitude filter (reseed count), not a timing pattern.
- GPS-11 (backlog-1) and GPS-11 (release): filter feature, no timing mechanism.
- WEB-GZ-01 (backlog-1 and backlog-2): effect on a single-threaded server unmeasured, design note.
- BUILD-PAR-01 (backlog-2): build workflow, not firmware timing.
- R4-02/03 (backlog-journal-3): RAM saving estimate.
- AUUX-13 / au-ux#13-14 (campaigns-1, plans): schedule design gap (no night path), scheduling not arithmetic; could be added to B2-35 if the orchestrator wants it.
- IMPL-W3 (campaigns-1): mixed bag (instrument print overflow, `--timesrc cet` blocked, tdshot WDT); one clause belongs to B2-19, cannot be isolated.
- full host gate 696 s (campaigns-2): test-gate speed, not firmware.
- N-13 (changelog): atomics removal, not timing.
- DR-03 (changelog): heartbeat monitor warn stage, logging gap.
- F-12 (gitlog-2) and UTIL-255 (release): channel utilisation billed from fixed 255 B, a unit/measurement defect, not time.
- c3c87b45 (gitlog-2): RM sender counters; tagged TIME-CLOCK but content is state handling.
- fork#1 (prs-2): feature (backlight persistence).
- MC-SPECTRAL (quality): compile-scope note.
- GWRX-01 (rca-1): priority class of DONE slots, queueing rule.
- RM-1189 (release): duplicate command tables.
- DEDUP-RING-100 (release): ring sizing decision.
- TDECKPRO-GPS (release): loop suspends the GPS task every 3 s; task control, not timing.
- EXTUDP port decision (rest-1): security note.
- printfdeb stack (rest-2 row 405): stack sizing.
- LVGL draw buffer (rest-2 row 408): DMA placement.
- DRY-05/FL-01 hmac (review-dir-2), DRY-R03/R04 (review-dir-2): code size and duplication.
- Stage 0.4 dm_stats (suites-2), F2-14 ack ring (suites-2), OR-STAT (suites-3), TD-15 test_pos_persist (suites-3): test-suite rows with no timing mechanism.
- TM-17, F1-F4, TM-31, NB-01-orig, WEB-NAV-01, echo-release row, F7-6 (all secondary): protocol or UI, timing only as a tag.
- Spot-check requests:
  - Row 126 IMPL-W3 and row 262 (au-ux#13-14) mix two issues; check the split.
  - Rows 57, 175 and 384 (TM-45) and 365 (NTP-0831) are the same defect from four gatherers; counted separately because each row is a row.
  - Row 336 (millis overflow HEY storm) says the overflow is inferred from a telemetry gap, not observed; it is used as evidence only together with HEY-STORM-3.2.
  - Row 76 (AU-14) and row 245 (up#778) have causes not stated or not confirmed; they are not cited as evidence.
  - Rows 486 and 487 are census rows (2nd): counted under B2-07 and cited as census.

## Part 5: Coverage ledger

rows in topic file: 555; assigned: 512; unassigned: 43; patterns: 45 (new 34, extends 9, covered 2)
