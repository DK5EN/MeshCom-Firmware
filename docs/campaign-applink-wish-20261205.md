# Campaign AppLink wishlist (2026-12-05): resume point

Source: wishlist from the app side (`applink-firmware-vorschlaege.html`, 2026-12-05). `/orchestrate-waves` run on
`fork-dev`, all waves in one go (operator 2026-12-05). Contract: `docs/applink-api-contract.md` (v1 -> v1.1, additive).

## Status

- Done: W0-W3 (commits "applink-wish W1", "applink-wish W2", bench and docs). Contract v1.1 goes to the app
  maintainer (operator handover). Open: see "Open after the campaign".

## Operator decisions (2026-12-05)

- Dropped: `--applink exclusive` (people would lock themselves out); separate `--applinkpwd` (no flash/RAM).
- Accepted: status fields, IP resend, mDNS service, `bye` reasons, 4409 with `by`, lockout per IP plus global cap,
  `caps` in `ok`, TCP keepalive, resume.
- Start now, contract changes go to the app maintainer afterwards (operator hands over).
- Resume history = the existing phone ring history (no extra RAM); covers minutes, not an hour.
- mDNS: AppLink starts mDNS itself on ESP32 when the web server does not run.
- Replaying history frames a BLE phone already received is accepted (app dedups by message id).
- Status fields `AL`/`ALPW` go into `SW`, into `S2` only if `SW` would exceed the BLE frame limit.
- Shared tree: LIVE-HAZ-01 waits for this campaign. Its LIVE-05 site in `src/esp32/applink_esp32.cpp` (unchecked
  `mcRandomFill`) is fixed here in W1-I2; `net_console.cpp` and `kiss_functions.cpp` stay with LIVE-HAZ-01.

## Design

- Resume: no ack-based discard. Data-ring frames carry a sequence number derived from a push counter in `byte_fifo`
  (`seq` of a frame = its push index). With `caps` `resume` negotiated, the node sends `{"t":"sq","n":N}` before each
  data-ring binary message. `{"t":"resume","boot":B,"last":N}` from the app replays history frames with seq > N
  (paced over loop passes), then the live drain continues; frames already evicted -> `{"t":"gap","from":a,"to":b}`.
  `ok` carries `boot` (random per boot) so the app detects a counter reset. Command-ring frames carry no seq.
- `bye`: fixed reasons `reboot`, `ota`, `wifi-change`, `passwd`, `deepsleep`, `off`, `takeover`; optional `back`
  (seconds) and `by` (`ble`/`lan`, plus `ip` for lan).
- Lockout: 5 fails/60 s per IP (table of 8, LRU), 20 fails/60 s global; 60 s lock.
- `ok`: `caps` list, `boot`; `chal.v` = 2.

## W0 findings

- `SW` worst case by array capacity is 255/282 B (fail-soft trims to 244); realistic (32-char SSID, IPv4 <= 15 chars)
  about 160 B, about 176 B with `AL`/`ALPW`: fields go into `SW`, pinned by a harness test.
- `--setssid`/`--wifiap` only set flags (applied at reboot): no own bye, the reboot bye covers them.
- RAK W5100S: the Ethernet library has no keepalive accessor: keepalive ESP32 only, the RAK relies on the 45 s
  heartbeat.
- ESP32 AppLink uses a raw lwIP fd (`applink_esp32.cpp:288`): keepalive via setsockopt.
- mDNS runs only inside `startWebserver`/`stopWebserver` (`web_functions.cpp:240-330`).
- Drain: `blePhoneDrainOne` (`ble_phone_drain.h:155`), callers `phone_commands.cpp:166` (phoneRing), `:231`
  (phoneComRing). History walk exists: `bf_iter_begin/bf_iter_next` (web GUI, `web_functions.cpp:3568`).
- W1 split: W1a = I1 + I3 + I4 in parallel; W1b = I2 alone (needs I1's API). Board links in W1a may fail on the
  missing `applinkCloseEx` until W1b.

## W1 result

- Engine: `alConnCloseEx`, bye `back`/`by`/`ip`, `ok` `caps` + `boot`, `chal.v` 2, lockout per IP (8 slots, locked
  slots evicted last) plus global cap 20; `AlLockout` 284 B.
- Glue: `applinkCloseEx` (ESP32 waits 100 ms after closing an authenticated session so the bye leaves before a
  restart), keepalive (ESP32), LIVE-05 nonce check, mDNS `_meshcom._tcp`, boot id.
- Sites: reboot x2, safeboot, deepsleep, rebootAuto (ESP32, nRF52; `--dfu` sends `ota`), 4409 by ble/lan.
- Status: `SW` `AL`/`ALPW` (145 B pinned, worst case <= 244 B tested), `AL` JSON on `--applink` from the app,
  `SW` resend on IP change (`src/ip_change_notify.h`, also for a phone up before the first lease).
- Advisor: 2 rework rounds (bye lost before restart, first-lease resend, eviction of locked IPs, `--dfu` reason,
  mDNS hook placement, bye pins, ext_reg key audit), all fixed with fail-before tests.
- Open nits (not fixed): a full lock list is pruned only by auth attempts (49.7-day wrap can show a false lock
  of up to 60 s, same class as before); `--applink off` sent over AppLink queues the `AL` JSON for the next
  owner; `ok` buffer bound test goes into W2 (caps grows).
- RAK keepalive not possible (library); RAK relies on the heartbeat.

## W2 result

- `byte_fifo`: `pushed` counter (never reset), `bf_seq_oldest/tail/next`, `bf_peek_gen_seq`, `bf_read_seq`; formal
  drift of `bf_push2` (one counter increment, write-only for the model's invariants) reviewed and accepted.
- Drain: one body `blePhoneDrainCore` for `blePhoneDrainOne` (BLE, unchanged) and `blePhoneDrainOneSeq` (AppLink);
  `blePhoneCellToWire` shared by drain and replay (replayed bytes = live bytes, harness test).
- Engine: `resume`/`sq`/`gap`, replay paced in `alPump`, cap `resume` only with history callbacks; `live_next`:
  a numbered frame after an unread eviction starts a replay/gap for the skipped range; numbered frames wait with
  DOWN (no retry counted) during a replay or on a full buffer; command frames (seq 0) are never held back.
- Glue: history = `phoneRing` (scratch in the on-demand `AlMem`, no static RAM); `applinkSendFrameSeq`.
- Client: `--resume-state`, dedup, gap/hole accounting.
- Advisor: 2 rounds (command frames refused during replay, frames lost without gap, 556 B static RAM, weak test,
  BUSY on full buffer), all fixed with fail-before tests.

## W3 result (bench, `tools/bench/runs/harness/bench-20261205-applink-wish.summary`)

- Login v2 with caps and boot, `SW` `AL`/`ALPW` and the `AL` JSON, mDNS service with TXT, `bye reboot back 15`:
  pass on DK5EN-1; login, `SW`, resume on DK5EN-90.
- Resume: exact replay of the claimed range on both platforms; half-dead link (client frozen, killed): without
  resume 0 of 2 DMs reach the app, with resume 2 of 2, no gap, no hole, no duplicate.
- Heap, classic ESP32 (DK5EN-92): AppLink on costs about 6 KB while on, a session adds nothing measurable; min
  heap unchanged.

## Open after the campaign

- Follow-up APPLINK-LOG-01 (2026-12-06): serial log for login, lockout and takeover behind `--applinkdebug`; see
  BACKLOG.
- App side: contract v1.1 (section 10 lists the changes) to the app maintainer.
- Upstream PR for AppLink (with v1.1) not cut yet.
- LIVE-05 AppLink site carries a failure counter in its log line; LIVE-HAZ-01 decision D4 says "no counter" for
  its own sites. Keep or drop: operator.
- Nits left: a full lockout list is pruned only by auth attempts (49.7-day wrap, false lock up to 60 s);
  `--applink off` sent over AppLink queues the `AL` JSON for the next owner; `bf_read_seq` is O(n) per call
  under the ring lock (replay O(n^2) over 1-3 KB).
- Sender observation: three text frames in the same millisecond from the app side -> only the last goes on air
  (pre-existing, not AppLink-specific).

## Waves

| Wave | Content                                                                | State |
| ---- | ---------------------------------------------------------------------- | ----- |
| W0   | recon (2 scouts)                                                       | done  |
| W1   | status/IP/mDNS, bye, 4409 by, per-IP lockout, caps, keepalive, LIVE-05 | done  |
| W2a  | byte_fifo seq + history API, resume protocol in the engine             | done  |
| W2b  | glue wiring (history = phoneRing, sink gets seq), Python client        | done  |
| W3   | bench DK5EN-1 (WiFi), DK5EN-90 (Ethernet), DK5EN-92 heap               | done  |

## Resume steps

Read this file, `git log --oneline -5`, then continue with the first open wave. `pio` only through
`/tmp/applink-wish/piolock.sh`.
