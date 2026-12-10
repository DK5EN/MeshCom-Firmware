# Campaign P0423-SMALL: reboot messages, dropped-line notice, spectrum text, App Link discovery (2026-12-10)

Resume point for the small fixes from the Heltec V3 reboot report (support desk P-0423). The boot
loop itself was not reproduced on DK5EN-1 (upstream v4.41a and fork v4.41a.12.07, erase and replay
of the reporter's config); it stays open until the second user's log arrives.

## Operator decisions (2026-12-10)

- `--wifiap on` keeps its 5 s timer; the text is fixed to say 5 s.
- The reboot indicator goes into `--info` and the serial message only; web GUI and app later.
- The dropped line during LoRa TX stays dropped (SER-JUNK-01 protects E22 1-2 W nodes); only the
  notice changes.
- One commit on `fork-dev` at the end; build and USB flash of DK5EN-1 approved.

## Wave-start snapshot

- HEAD `2bf5462b`, tree clean.

## Items

| Item | What                                                                                                            | Files                                                                           | State                                                         |
| ---- | --------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------- |
| 1    | Reboot text equals the armed delay (`--wifiap on` said 15 s, armed 5 s)                                         | `src/auto_reboot.h`, `src/command_functions.cpp`, `test/test_auto_reboot/`, env | done; source pins per site, mutation red                      |
| 2    | One "Auto. Reboot" line per command line (`--setssid` + `--setpwd` printed it twice)                            | same                                                                            | done; silent arm no longer swallows a later text (red before) |
| 3    | `--info` shows `...REBOOT pending in N s`                                                                       | same                                                                            | done                                                          |
| 4    | Drop notice asks to resend (`...command dropped while LoRa was transmitting (N byte(s)), please send it again`) | `src/esp32/serial_command_esp32.cpp`, `test/test_serial_command_twin/`          | done, red before, green after                                 |

## Added the same day (operator 2026-12-10)

| Item | What                                                                                                                                                                                                                          | Files                                                                                                          | State                                                   |
| ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------- |
| 5    | Spectrum page called the step the "scan bandwith"; now states the step and the fixed 234 kHz receive filter (one constant `SPS_RX_BW_KHZ` for scan and text, overlap clause only while step < filter)                         | `src/spectral_sweep.h`, `src/spectral_scan.cpp`, `test/test_spectral_sweep/`                                   | done; 3 tests red before                                |
| 6    | App Link LAN search (P-0428): `_meshcom._tcp` is advertised whenever the ESP32 node has a network, TXT `al` = `on`/`nopw`/`off`/`down`; `al` changes update the TXT record in place; a failed mDNS start is retried after 5 s | `src/applink_mdns.h`, `src/esp32/applink_esp32.cpp`, `test/test_applink_conn/`, `docs/applink-api-contract.md` | done; plan rows, retry rule and in-place pin red before |

## Bench DK5EN-1 (Heltec V3, 2026-12-10, 2 dBm, own WiFi)

- Reboot text: `--setssid`+`--setpwd` printed "Auto. Reboot after 15 sec." once, `--info` showed
  `...REBOOT pending in 11 s`, reboot 16.2 s after the command. `--wifiap on` said 5 s and rebooted
  after 6.2 s; `--wifiap off` the same, silent as before.
- Drop notice: a `::{9999}` message, then `--info` every 0.3 s; one line arrived during TX and gave
  `...command dropped while LoRa was transmitting (14 byte(s)), please send it again`.
- Spectrum: `--spectrum`, then `GET /?page=spectrum` shows "in steps of 0.025 MHz ... fixed 234 kHz
  receive filter, so neighbouring columns overlap ...", no "bandwith".
- mDNS (`dns-sd -L DK5EN-1 _meshcom._tcp` every 2 s from the Mac): web server and App Link off
  `al=off`; `--applink on` `al=on`; `--passwd none` `al=nopw`; password back `al=on`;
  `--applink off` `al=off`, each within 2-4 s. `--passwd` and `--applink off` re-registered the
  service (browser Rmv/Add) on the first image; fixed (in-place update), only `--webserver on` still
  gives one Rmv/Add (the web server restarts mDNS).
- Heap, web server and App Link off, fresh boot: 113,768 B free / 102,388 B largest block at 63 s,
  against 120,088 / 106,484 B on v4.41a.12.07 (about 6.3 KB, under the agreed 10 KB limit). With
  the web server on nothing changes (mDNS ran already).
- Not on the bench: `al=down` (needs a listener that cannot start), Ethernet boards, AP-only mode for
  mDNS, the app side.

## Known limits (accepted)

- "Once per line" is "within 1 s of the last announced deadline": two separate lines less than 1 s
  apart that arm the same delay print once; the reboot time equals the one announced.
- Last arm wins, as before: `--setctry X --wifiap off` prints 15 s, the silent 5 s arm of
  `--wifiap off` then reboots after 5 s.
- With `--dfu` armed, `--info` says "REBOOT pending" although the board enters the UF2 bootloader.
- The UDP remote reboot (`src/*/udp_frame_platform_*.cpp`) still sets `rebootAuto` directly.

## Review

- Advisor (Opus, 2026-12-10): APPROVED; two should-fix items (stronger source pins, document the
  1 s rule) applied.

## Gate and bench

- Gate: `tools/regression.sh --changed`, advisor (Opus), full host gate `--stage 1,2`.
- Full host gate `--stage 1,2`: 173 envs, 5,022 Unity cases green; one red step (suite inventory
  stale) fixed by `suite_map.py --write`. After the gate, review rework on
  `src/esp32/applink_esp32.cpp`/`src/applink_mdns.h` (retry, in-place update): `native_applink_conn`
  green, Heltec V3 build green, `regression.sh --changed` before the commit.
- Advisor (Opus) on P-0428 and spectrum: APPROVED with four should-fix items; retry, in-place `al`
  update and the stale comment applied, heap measured on the bench (above).

## Out of scope

- Merging `rebootAuto` with `src/reboot_defer.h` (web config import).
- Reboot countdown in web GUI and app.
- The app reading `al` (app maintainer); an upstream PR for the spectrum text (same bug upstream).
- Upstream PR.
