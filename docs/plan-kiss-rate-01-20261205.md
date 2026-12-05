# KISS-RATE-01: firmware regulation of KISS-injected traffic - implementation plan

**Status:** planned 2026-12-05, not started. Run with `/orchestrate-waves`. Backlog row `KISS-RATE-01`, campaign
`docs/campaign-bulk-pr-01-20261205.md` decision 5 ("design approved as written in the backlog row; implement").
**Source:** IK5XMK, 03.12.2026, upstream issue #1344 ("KISS Direct RF Mode", closed by him), MeshCom-5 concept 4.7
(`docs/architecture/12-mc5-protokoll.md:378`, the regulation point at `:493-495`). Code facts checked against
`fork-dev` `83a251c0`.

**Operator decisions 2026-12-05 (campaign BULK-PR-01, row 18):** P1-P9 confirmed as written.

## 1. Goal

A KISS client can no longer flood the mesh. The firmware, not the client, regulates every frame injected over KISS/TCP:
own lower priority class, minimum interval, airtime budget per window, retry cap, pause while the node's own user
messages wait. Works on MeshCom 4 without any change to the LoRa frame format. KISS ACKs keep flowing. ESP32 only (KISS
is compiled for ESP32 only, `src/kiss_functions.cpp:16`).

## 2. Decisions

Settled (backlog row, operator decision 5, 2026-12-05):

| Id  | Decision                                                                                                    |
| --- | ----------------------------------------------------------------------------------------------------------- |
| S1  | Regulation lives in the firmware, not in the client.                                                        |
| S2  | Five elements: own lower priority class, minimum interval, airtime budget per window, retry cap, pause.     |
| S3  | No format change on the air; MC4 compatible.                                                                |
| S4  | Not in scope: KISS "Direct RF" (hop 0 + server flag, rejected in MC5 4.7), a separate KISS frequency (4.7). |

Proposals of this plan (numbers marked **proposal**); the operator confirms or changes them in W0:

| Id  | Question                          | Proposal                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| --- | --------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| P1  | Priority class                    | New `MSG_PRIO_KISS 6`, below HEY (5). `getNextTxSlot()` already picks the lowest number first, so a KISS frame goes on air only when no own, relay, ACK, position or HEY frame is sendable. A full pool evicts KISS first (worst priority). CSMA timing: the `default:` branch of `csmaSlotsForPrio()`/`csmaTimeoutPrio()` (relay base 4500 ms, 10 slots); no new CSMA table entry (keeps the hashed model functions unchanged, section 3). No age floor (floor is prio 1-3 only).                                                                                                                                                                                           |
| P2  | Minimum interval                  | **10 s** between two accepted KISS message/position injections (`KISS_MIN_INTERVAL_MS 10000`). Reason: one frame occupies the local channel for about own airtime (about 1 s, `docs/kiss_tcp_protocol.md:167`), the first relay hold of the neighbours (`CSMA_PRIO_BASE_3` 4500 ms + up to 10 x `CSMA_SLOT_SIZE` 35 ms), their airtime (about 1 s) and the ACK window (`CSMA_AGE_ACK_WINDOW_MS` 2850 ms): 1 + 4.85 + 1 + 2.85 = about 9.7 s. The next KISS frame starts after the first hop has cleared.                                                                                                                                                                     |
| P3  | Airtime budget and window         | **15 s of own airtime per 300 s window** (5 %), sliding by the window start like `kissInjectRateOk()`. Window = `PRIO_STAT_INTERVAL_S` 300 (`configuration_global.h:631`), the interval the node already reports per-priority statistics in. Reason: measured channel use at a busy site is a median 38 % (p90 54 %, `docs/asymmetric-nodes-20261127.md`, Q1), and every KISS frame is multiplied by the relays of the full hop budget, so 5 % own airtime becomes a multiple of that on the channel. With about 1 s frames: the interval allows 30 frames per window, the budget 15; the interval binds bursts, the budget binds sustained transfers (#1344 file transfer). |
| P4  | Airtime estimate                  | `lora_time_on_air_ms(len)` (`src/lora_functions.cpp:4121`, real modem settings) on an upper-bound length: info-field length + source call + 16 bytes header/path overhead. Checked before the enqueue, charged on accept (TXRES OK). A frame later aged out of the pool stays charged (conservative).                                                                                                                                                                                                                                                                                                                                                                        |
| P5  | Retry cap                         | Firmware retries off for KISS frames: a KISS text is one-shot (stored DONE, like `addTxRingEntryOnce()`), because an APRS client retries itself with its `{nn` and the ack map (`kissAckmapPut`, `kiss_functions.cpp:355`) already routes the ACK back. Client retransmissions are capped: a frame with the same key (hash of addressee + full text incl. `{nn`) is accepted at most **3** more times within **600 s** (`KISS_RETRY_MAX 3`, `KISS_RETRY_WINDOW_MS 600000`); 3 = the PN retry ladder of own DMs (`src/pn_retry.h:10`, k = 1..3). Table of 8 keys, oldest evicted. Applies to groups too (no `{nn` needed, the text is the key).                               |
| P6  | Pause                             | Refuse new KISS message/position frames while (a) an own user message waits for air (pool slot prio 1 or 2, status READY or DONE, not an ACK, not a KISS frame; parked SENT entries waiting for their ACK do not count), or (b) the pool depth is at or above `BackPressure::QRS_MIN_DEPTH` 5 (`src/backpressure.h:257`, "queue genuinely builds"), or (c) `bpCurrentState()` is not QUIET (`loop_functions.cpp:4609`). KISS sends are untagged (`ORIGIN_NONE`), so BP-01 never refuses them today and never counts them as user messages; this check closes that gap without a new `MsgOrigin`. No buffering in the node: the client retries.                               |
| P7  | KISS ACKs (`:ackNN`, `:rejNN`)    | Exempt from P1-P6: they keep prio 1 (`classifyFrame()` returns CRITICAL for ACK frames first) and only pass the existing 8/s cap. Reason: an ACK answers a DM the node received, its rate is bounded by received traffic, not by the client; delaying it makes the remote sender retry (decision 2: ACKs are cheap and never cancelled).                                                                                                                                                                                                                                                                                                                                     |
| P8  | What the client sees when refused | New TX-result codes on private port 15 (section 4). Optional 2-byte LE "retry after, s" on 0x05/0x06/0x07 (P8 is the only client-visible format change; port 15 is fork KISS protocol, not LoRa).                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| P9  | Visibility                        | `--kiss` status gets a second line (`...KISS rate: accepted n, refused interval/budget/busy/retry n/n/n/n, airtime used x of 15 s`); one `[KISS] TX throttled: <reason>` console line under `bLORADEBUG`, at most one per 10 s.                                                                                                                                                                                                                                                                                                                                                                                                                                              |

## 3. Code facts

| Fact                                                                                                                                                                                                             | Where                                                                                                                         |
| ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| Only rate control today: fixed window, 8 injections per second, before the payload is parsed (applies to ACKs too)                                                                                               | `KISS_INJECT_MAX_PER_SEC`, `src/kiss_functions.cpp:53`; `kissInjectRateOk()` `:194`, called `:268`                            |
| TX-result codes 0x01-0x05 on KISS port 15 (`KISS_TYPE_TXRES` 0xF0)                                                                                                                                               | `kiss_functions.cpp:44-51`; documented `docs/kiss_tcp_protocol.md:170-191`                                                    |
| Message inject goes through `sendMessage(out, len, srcCall, &mid)`; non-OK result (refused, dropped) is reported to the client as `0x04 BADFRAME`, a wrong reason                                                | `kiss_functions.cpp:349`, `:380`                                                                                              |
| ACK/rej inject goes through `SendAckMessage(addr, ackNum, srcCall)`, enqueued with label `"beacon"` via `addTxRingEntryOnce()`, prio 1                                                                           | `kiss_functions.cpp:335`; `src/loop_functions.cpp:6254`, enqueue `:6318`                                                      |
| Position inject: `sendInjectedPosition()` enqueues DONE with label `"kiss_pos"` (prio 4, deliberately not an own beacon)                                                                                         | `kiss_functions.cpp:372`; `loop_functions.cpp:5513`, `:5561`; `src/txring_ttl.h:51`                                           |
| `sendMessage()`: a KISS text uses label `"user_msg"`, DMs get the retry ladder (status READY) unless `dmTextSendOnce()`; `src_override` marks the KISS caller                                                    | `loop_functions.cpp:4939`, `:5236`, `:5357-5361`                                                                              |
| BP-01 refuses only tagged callers; KISS never calls `setMsgOrigin()`, so it is `ORIGIN_NONE` and never refused                                                                                                   | `loop_functions.cpp:5193`; `setMsgOrigin()` `:4666`; callers e.g. `src/extudp_functions.cpp:603`                              |
| Priority classes 1-5, lower number = higher priority                                                                                                                                                             | `src/configuration_global.h:495-499`                                                                                          |
| Pool selection: lowest priority number, then FIFO by enqueue time                                                                                                                                                | `getNextTxSlot()`, `src/txring_functions.cpp:232`                                                                             |
| New entry is classified inside the enqueue core from frame + status + source label (own-beacon precedent: the label is the discriminator)                                                                        | `addTxRingEntryCore()` `txring_functions.cpp:860`, `classifyFrame(...)` `:912`; `txRingSourceIsOwnBeacon()` `txring_ttl.h:57` |
| TTL per priority; unknown priorities return 0 (= never age), so a new class needs its own case                                                                                                                   | `txRingTtlMs()`, `txring_ttl.h:69`; `RING_BG_MAX_AGE_MS` 180 s `configuration_global.h:508`                                   |
| CSMA base/slots per class; unknown priority falls to the relay values (4500 ms, 10 slots)                                                                                                                        | `csmaSlotsForPrio()` `src/csma_timing.h:28`, `csmaTimeoutPrio()` `:43`                                                        |
| Per-priority statistics arrays are `[6]` and every write is guarded `prio >= 1 && prio <= 5`; tools parse `p1..p5` (`tools/loganalyse.sh`, `tools/webgui_queue_test.js`)                                         | `loop_functions.cpp:974-977`; guards `txring_functions.cpp:645`, `:1054`, `:1068`, `lora_functions.cpp:3004`                  |
| Pool depth and BP state readable from outside                                                                                                                                                                    | `txRingDepth()` `txring_functions.cpp:493`; `bpCurrentState()` `loop_functions.cpp:4609`                                      |
| Own airtime of a frame length on the running modem                                                                                                                                                               | `lora_time_on_air_ms()`, `lora_functions.cpp:4121`                                                                            |
| Drift manifest hashes `addTxRingEntryCore` (model `txring`) and `getNextTxSlot`, `csmaSlotsForPrio`, `csmaTimeoutPrio`, `csmaRearm`, `csmaShouldRearm` (model `meshrelay`); the gate runs the drift check always | `specs/manifest.json:13`, `:237-275`; `tools/regression.sh:365`; accept with `specs/drift.py --accept <model>`                |
| `--kiss` status command                                                                                                                                                                                          | `src/command_functions.cpp:3740`                                                                                              |
| Existing host tests: AX.25/KISS parsing                                                                                                                                                                          | `test/test_kiss_ax25` in `[env:native_extradio]` (`platformio.ini:2346`)                                                      |

## 4. Design

- **Pure logic in a header** `src/kiss_rate.h` (no Arduino, native-testable):
  - `struct KissRate` holds: last accept time, window start, airtime used in the window, retry table (8 x {key hash,
    first_ms, count}), counters per refusal reason.
  - `KissRateVerdict kissRateAdmit(KissRate&, now_ms, airtime_ms, key_hash, bool user_waiting, int depth, int bp_state)`
    returns `KR_OK`, `KR_INTERVAL`, `KR_BUDGET`, `KR_BUSY`, `KR_RETRYCAP` and the wait in seconds where one is known.
    Order of checks: busy (P6) first (the user wins), then retry cap, interval, budget. A refused frame changes no
    state except its counter. `kissRateCharge(KissRate&, now_ms, airtime_ms, key_hash)` books an accepted frame.
  - All times wrap-safe (`(uint32_t)(now - t)`), constants `-D` overridable, `KISS_RATE_ENABLE 0` compiles the gate
    out.
- **Priority class** (W2): `MSG_PRIO_KISS 6` in `configuration_global.h`; `txRingSourceIsKiss(source)` in
  `txring_ttl.h` (`"kiss_msg"`, `"kiss_pos"`); `addTxRingEntryCore()` overrides the classified priority to
  `MSG_PRIO_KISS` for a KISS label unless the frame is an ACK (`txRingFrameIsAck()`); `txRingTtlMs()` gets
  `MSG_PRIO_KISS -> RING_TTL_KISS_MS` (180000, as `RING_BG_MAX_AGE_MS`, in every status). Statistics arrays and the
  `p1..p5` lines stay as they are (guards already skip 6); KISS has its own counters (P9).
  `bool txRingUserWaiting(void)` (P6 a) next to `txRingDepth()`.
- **sendMessage()** (W3): with `src_override` set, label `"kiss_msg"` and one-shot (stored DONE, classified READY,
  i.e. `addTxRingEntryOnce()`), never the RM eviction path (already excluded `:5358`).
- **KISS glue** (W3) in `handleInboundAx25()`: existing 8/s cap stays first. After parsing, for message (non-ACK) and
  position frames: estimate airtime (P4), compute the key (P5), call `kissRateAdmit()`. On refusal answer the code below
  and return before `sendMessage()`. On accept call `sendMessage()`/`sendInjectedPosition()`; on success
  `kissRateCharge()` and TXRES OK; map `BP_SEND_REFUSED`/`BP_SEND_DROPPED` to 0x06 and `BP_SEND_INVALID` to 0x04
  (fixes the wrong 0x04 for a full pool).
- **TX-result codes** (port 15, `docs/kiss_tcp_protocol.md`):

  | Code | Name            | When                                                                  |
  | ---- | --------------- | --------------------------------------------------------------------- |
  | 0x05 | rate limit      | unchanged meaning extended: 8/s cap or the 10 s minimum interval (P2) |
  | 0x06 | busy (new)      | pause (P6) or the pool refused/dropped the frame                      |
  | 0x07 | budget (new)    | airtime budget of the window used up (P3)                             |
  | 0x08 | retry cap (new) | same frame seen more than 1 + 3 times in 600 s (P5)                   |

  0x05/0x06/0x07 may carry `[wait_s: 2 B LE]` (P8). A standard KISS client ignores port 15: it sees nothing, the frame
  is silently not sent, its own APRS retry tries again later. The `--kiss` line and the debug line make it visible on
  the node.

- **Out of scope:** hop limit for KISS frames (not in the approved row), KISS RX side, MC5 file transfer, EXTUDP
  injection (has BP-01 tagging already).

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`).

### W0 - operator, before coding

- Confirm or change P1-P9 (numbers: 10 s interval, 15 s per 300 s, 3 retries in 600 s, prio 6, TTL 180 s).
- Decide P8 (extra `wait_s` bytes on reject frames) yes/no.

### W1 - pure logic and tests (one writer)

| Owner | Files                                                                                                                                                                                      |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| W1-A  | `src/kiss_rate.h` (new), `test/test_kiss_rate/test_kiss_rate.cpp` (new), `platformio.ini` (new env `native_kiss_rate` only), `test/golden/native/variant-ini-effective.json` (regenerated) |

Brief: section 4 "pure logic". Tests at least: first frame OK; second inside 10 s -> INTERVAL with the right wait; at
exactly 10 s OK; budget exhausted -> BUDGET, window roll restores it; busy beats every other verdict; retry key 4 copies
OK, 5th RETRYCAP, after 600 s OK again; table eviction of the oldest key; refused frames change no state; `millis()`
wrap inside interval and window. Gate: `pio test -e native_kiss_rate` through the lock, `tools/regression.sh --changed`.

### W2 - TX pool class (one writer, after W1)

| Owner | Files                                                                                                                                                                                 |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W2-A  | `src/configuration_global.h` (`MSG_PRIO_KISS`, `RING_TTL_KISS_MS` only), `src/txring_ttl.h`, `src/txring_functions.cpp`, `src/txring_functions.h`, `test/test_txring/test_txring.cpp` |

Brief: section 4 "priority class". Tests (env `native_aprs`): `kiss_msg` text and `kiss_pos` position classify 6; a
`kiss_msg` ACK frame stays 1; `getNextTxSlot()` picks HEY (5) before KISS (6); full pool evicts KISS before HEY; KISS
TTL 180 s in READY and DONE; `txRingUserWaiting()` true for an own READY DM and an own DONE group text, false for ACK,
relay, KISS, parked SENT. The existing `kiss_pos` test (`test_txring.cpp:1411`, expects 4) changes to 6 on purpose.
Gate: `pio test -e native_aprs`, `--changed`; orchestrator reads the `addTxRingEntryCore` diff, then
`specs/drift.py --accept txring`.

### W3 - KISS integration (one writer, after W2)

| Owner | Files                                                                                                                                                                   |
| ----- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W3-A  | `src/kiss_functions.cpp`, `src/loop_functions.cpp` (`sendMessage()` label/one-shot only), `src/command_functions.cpp` (`--kiss` line only), `docs/kiss_tcp_protocol.md` |

Brief: section 4 "sendMessage", "KISS glue", TX-result table, P9. Gate: `pio run -e heltec_wifi_lora_32_V3` and
`-e ttgo_tbeam` (logs to `tools/bench/runs/harness/`), RAM/flash against the previous commit, `--changed`.

### W4 - docs and full gate (orchestrator)

- `python3 tools/suite_map.py --write`; BACKLOG `KISS-RATE-01`, `docs/RESUME.md`, this plan's status line; note in
  `docs/architecture/12-mc5-protokoll.md` 4.7 that the regulation exists.
- Advisor review of W2+W3 (`/fable-review`): ACK exemption, no path that sends a KISS frame without `kissRateAdmit()`,
  pause cannot block own traffic, eviction order.
- Full host gate `tools/regression.sh --stage 1,2`.

### W5 - bench (ESP32 bench node, after a build)

- `/bench` first; `identity_guard.py`; TX at most 2 dBm; traffic only to group 9999 or a DM to an own node.
- With a script client (`docs/kiss_tcp_test.md`): 20 frames in 1 s (expect 1 OK, the rest 0x05); 1 frame per 10 s
  until 0x07; same `{nn` 5 times (5th 0x08); a console DM typed while two KISS frames wait (KISS refused 0x06, the DM
  goes on air first); a KISS `:ackNN` during a pause (accepted). Summaries into `tools/bench/runs/harness/`.

## 6. Acceptance

- Native suites green, both ESP32 gate boards build, full host gate green, advisor finds no blocking issue.
- No LoRa frame changes byte-wise; only priority, timing and admission of KISS frames change.
- Bench: every refusal reason reproduced with the expected port-15 code; own messages never wait behind KISS frames;
  KISS ACKs never refused except by the 8/s cap.

## 7. Risks

| Risk                                                                                  | Handling                                                                                                             |
| ------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| Existing KISS users (APRS clients, #1344 tool) see fewer frames accepted              | Intended; release note with the numbers; `-D` overrides; client retries cover silent refusals                        |
| KISS DMs lose the firmware retry ladder                                               | APRS clients retry with `{nn`; documented in `kiss_tcp_protocol.md`; retry cap allows 3 repeats                      |
| Prio 6 starves on a busy node until the 180 s TTL drops it                            | Intended ("lowest class"); the frame was answered OK at enqueue, so the drop is silent: counted in the `--kiss` line |
| A new priority value reaches code that assumes 1..5                                   | Every per-priority array write is guarded today (section 3); W2 test covers TTL and selection; advisor check         |
| Drift check turns red on `addTxRingEntryCore`                                         | Expected; read diff, `drift.py --accept txring` (bookkeeping, no TLC/BMC run)                                        |
| Clients that parse port 15 strictly break on new codes or the optional `wait_s` bytes | Codes are new values of the same byte; P8 is optional and an operator decision                                       |
| Airtime estimate off (length guessed before encoding)                                 | Upper bound by construction; bench W5 compares the booked airtime with the `[MC-STAT]` TX time                       |
