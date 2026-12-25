# 08 — Defect catalogue

Only what is still open, the risks that were accepted, and the claims that were disproved. Checked against the source on
2026-12-25 by reading the code; no bench run. Closed entries with their history: see branch fork-dev. Work planning is in
[`../BACKLOG.md`](../BACKLOG.md). Findings from the 2026-07-12 code audit keep their IDs (`DRY-`, `SIMP-`, `ALT-`,
`STATE-`).

**RF** means reachable by any station in radio range, without authentication.

## 1. Open defects and limits

| ID               | Sev.   | Finding                                                                                                                                                                                                                                                                                                             | State, next step                                                                                                                  |
| ---------------- | ------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| RM-NVS-01        | Medium | E22 field report: "remember password" in the Remote Control web page fails (`store`, `rmNodesSave()` false). Suspected full NVS partition, not proven.                                                                                                                                                              | Diagnostics are in (`--info` NVS line, `rm.fail what=nodes` log line with the NVS fill level). Waiting for the reporter's log.    |
| N-22 (rest)      | Medium | The nRF52 loop task has 4 KB stack (Adafruit core). Lowest measured free stack: 276 B, on the gateway path UDP to LoRa (bench, 2026-08-30). A few hundred bytes more on the message path overflow it again.                                                                                                         | Not re-measured since. Measure again after any change that deepens the message path ([`../stack-budget.md`](../stack-budget.md)). |
| N-25 (rest)      | Low    | Two waits have no upper bound: the e-paper BUSY wait (`BaseDisplay::wait()`, and the LCMEN2R13EFC1 driver) and `readUBX()` / `readUBXbin()` in `src/gps_functions.cpp`, whose timeout restarts on every byte while the watchdog is fed.                                                                             | Open.                                                                                                                             |
| N-20 (rest)      | Low    | RAK13800 W5100S library: wait loops without their own deadline can still hold the loop task when the link drops in the middle of a socket operation. Bounded since: the UDP send (3 s, `tools/w5100s_patch.py`) and the socket index guards. Not seen in the fault-injection soak.                                  | Open, library.                                                                                                                    |
| ETH-06 (rest)    | Low    | nRF52 runs without a hardware watchdog, so a hung loop task stays hung. Feeding it across DHCP, flash and DFU needs its own design.                                                                                                                                                                                 | Open, design.                                                                                                                     |
| N-23 (rest)      | Low    | RAK4631: with gateway and web server off, `--extudp on` does nothing and says nothing. `nrf52setup()` initialises Ethernet only for `bGATEWAY \|\| bWEBSERVER`.                                                                                                                                                     | Operator decision. Do not widen the condition without a check that the Ethernet hardware is present: that was the N-23 brick.     |
| N-26             | Low    | RAK GPS: a failed detection is only logged (`gps.fail why=no_answer`); `SetupUBLOX()` still runs on every boot (deliberate, see the comment in `src/nrf52/nrf52_main.cpp`), about 2 s lost on a board without GPS. `nrf52_main.cpp` also carries its own copy of `sendUBXCommand()`, `WaitPause()`, `SetupUBLOX()`. | Open, the duplicate is the real cost.                                                                                             |
| LIVE-06 (rest)   | Low    | I2C has timeouts and checked reads (`src/i2c_bus.h`), but no lock and no stuck-bus recovery.                                                                                                                                                                                                                        | Left out on purpose, BACKLOG `LIVE-I2C-01`.                                                                                       |
| T5-RX-TASK       | Low    | T5-ePaper only: `lora_task` (`src/t5-epaper/peri_lora.cpp`) calls `checkRX()` from its own high-priority task, so `OnRxDone()` runs beside the loop task. The ESP32 code assumes a single task there and takes no locks ([09](09-concurrency-map.md)). Found by reading, not observed.                              | Open. The env is not in `default_envs`.                                                                                           |
| UP-06            | Low    | `checkRegexCall()` (`src/regex_functions.cpp`) does not limit the length of a call sign. No overflow: `aprsPathCopy()` cuts the fields to 20 characters first, so an over-long call is accepted in its cut form.                                                                                                    | Open, upstream code.                                                                                                              |
| HEY-UP-01 (rest) | Low    | A relay with a HEY payload that is already full adds its call to the path but no report group (`OnRxDone()`).                                                                                                                                                                                                       | Open.                                                                                                                             |
| UP-05            | Low    | The BLE register `I` is close to the 244-byte limit (`BLE_JSON_PAYLOAD_MAX`); a further key is dropped by `bleJsonFrameFailSoft()`.                                                                                                                                                                                 | Watch. Add new keys to `IS1` / `IS2`. Size not re-measured.                                                                       |
| TRK-02           | -      | Field report "TRACK was on after the web flash" (Heltec V3). Not reproduced: the flasher never holds the button line while the app runs.                                                                                                                                                                            | Open on evidence.                                                                                                                 |
| LED-14           | Low    | Heltec Wireless Tracker: no `BOARD_LED` in the variant.                                                                                                                                                                                                                                                             | Open.                                                                                                                             |
| LED-17           | Low    | Heltec V4R8 (LED on GPIO46, octal PSRAM on GPIO35) is not supported; `heltec_wifi_lora_32_V4` is the V3 layout.                                                                                                                                                                                                     | Open, needs its own env.                                                                                                          |

## 2. Structural debt

No defect by itself, but each one has caused defects. All are upstream topics: propose a plan first.

| ID       | What                                                                                                                                                |
| -------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| DRY-20   | Two live battery implementations: `src/batt_functions.cpp` (`USE_NEW_BATT`) and `src/batt_function_old.cpp` (all other boards). Fix both.           |
| DRY-23   | The `msg_id` expression `((_GW_ID & 0x3FFFFF) << 10) \| counter` is repeated in the send functions of `src/loop_functions.cpp`; there is no helper. |
| SIMP-27  | `src/loop_functions.cpp` mixes several subsystems in one translation unit.                                                                          |
| STATE-28 | Boolean globals mirror the `node_sset` bits. Loading is shared (`settingsToFlags()`), the two sources of truth remain.                              |
| ALT-31   | The TX ring keeps the retransmit state in one byte (status values, ageing counter, flag bit) plus the parallel array `retryCount[]`.                |

## 3. Accepted risks

Operator decisions. Reopen only when the reason no longer holds.

- **Passwords in clear text on the node's own interfaces** (CMD-SECRET-01, 2026-12-23). The WiFi password is readable on
  the setup page and through its read function, and both are open while no web password is set. `--setcont on` and
  `--bledebug on` print typed commands with their values, `--info` shows the Bluetooth PIN. A log recorded with one of
  them on can contain passwords: read it before passing it on. To close the setup page, set a web password (`--webpwd`).
- **`{MCP}` remote command** (RF): the password check is correct (`src/mcp_password.h`), but the password travels in
  clear text and a frame can be replayed.
- **`{SET}` is not authenticated** (RF). In production builds it can only set the text hop limit within 1..6; the
  position hop limit is ignored (`src/prod_lock.h`).
- **BLE link without pairing or encryption.** The app is gated by the PIN in the hello message; with `bt_code` 0 the
  hello is open. Turning on bonding would cut off the existing apps; that decision belongs upstream.
- **Licences** (N-11): the fork is GPL-3.0 (`LICENSE`), MeshCom itself MIT (`LICENSE-MIT`). The upstream MIT firmware
  links GPL libraries and contains GPL parts; see [`../../THIRD-PARTY-LICENSES.md`](../../THIRD-PARTY-LICENSES.md).
- **Web responses are cut after 15 s** (`src/web_functions/web_txbuf.h`), so that a slow browser cannot trip the task watchdog.
- **No tests in CI.** CI builds and publishes only; the host gate runs locally (`tools/regression.sh`).

## 4. Test oracles

Referenced by the decoder tests. A change to the APRS decoder is checked by three means: a snapshot comparison of the
decoded corpus (`test/test_aprs_corpus/`, the diff of `golden.txt` is the review artefact), a capture path for accepted
frames (`src/capture_functions.cpp`, harvested with `tools/logharvest.py`), and frames written by hand from the format
description (`test/test_aprs_spec/`, `test/test_aprs_decode/`). Only the last one can find a bug that the decoder already
had.

## 5. Disproved claims — do not investigate again

| Claim                                                                                     | Why it is wrong                                                                                                                                                                 |
| ----------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `OnRxDone()` runs in interrupt context                                                    | ESP32: it runs in the loop task, the radio ISRs only set flags. nRF52: it runs in a task, see [`09-concurrency-map.md`](09-concurrency-map.md).                                 |
| The nRF52 SX126x `LORA` task has priority 2 and preempts `loop()`                         | The library macro `TASK_PRIO_NORMAL` is 1, the same as the loop task, and time slicing is off. The real priority-2 path is the FreeRTOS timer service task with its 1 KB stack. |
| The `BOARD_E22_S3` guard is a build error                                                 | PlatformIO strips the quotes of the `-D` value, the environments build.                                                                                                         |
| `snprintf(val, 160, ...)` in `src/extudp_functions.cpp` overflows                         | The buffer is large enough and the destination and message lengths are capped above it.                                                                                         |
| `MAX_APRS_FRAME_SIZE` 340 against 255-byte parser buffers is exploitable                  | No caller can supply more than 255 bytes. Latent, not live.                                                                                                                     |
| `-Wall -Wextra` produces an unmanageable warning backlog                                  | A handful of warnings in `src/`; the targets build with `-Werror` today.                                                                                                        |
| `sendNodeSetting()` writes kHz and 4/x denominators into the nRF52 index fields (WIRE-06) | All nRF52 variants define `LORA_CR` 2 and `LORA_BANDWIDTH` 1 (index values) in their `configuration.h`, which wins over the fallbacks in `src/configuration_default.h`.         |
| An `OTHER` datagram on the gateway port could prevent the server recovery (UDP-03)        | It only silenced the two warning lines; recovery runs without an IP or WiFi, where no datagram arrives. Fixed anyway.                                                           |
| The BLE `bleBuffer` overflows with the `MH` JSON today                                    | Worst case stayed below the buffer; the bound is checked by a helper now.                                                                                                       |
