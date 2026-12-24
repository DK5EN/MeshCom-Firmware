# Campaign WIRE-FIX-01: firmware fixes from LORA-BYTES-01

**Started 2026-11-30 on `fork-dev` (base `0521a346`). Fixes the three firmware findings of LORA-BYTES-01
(`docs/campaign-lora-bytes-01-20261129.md`, section "Escalations"; `docs/research/lora-bytes/01-protocol-baseline.md`
sections 7 and 8, E1/E2/E4).**

## Resume here

- **State:** done 2026-11-30. All waves committed; full host gate `--stage 1,2` PASS (145 envs, 4,509/4,509 Unity cases,
  pytest 2,281 passed, 3 skipped).
- **Next step:** none in this campaign. Follow-ups: WIRE-06; WIRE-07 is fixed since 2026-12-24 (operator decisions), WIRE-BENCH-01 (bench), upstream
  PR via `/submit-pr`.
- **Mechanics:** `/orchestrate-waves`; one `pio` at a time; advisor (fresh Opus) before every behavioural commit; commit per
  wave on `fork-dev`, explicit paths; no push, no upstream PR (later `/submit-pr`).

## Operator decisions (2026-11-30)

- Sender reserve: **yes**, hop count of the frame x 10 bytes (9-char call plus separator per relay).
- Phone path: rejected text gets the existing node feedback to the phone plus a console line; if no clean channel
  exists, back to the operator before building one.
- HEY upload copy to the server (`lora_functions.cpp` ~2449) gets the same 254 rule: included.
- Bench test: later, in `docs/BACKLOG.md` (hardware offline). Not part of this campaign.

## Rules

- Maximum frame is 254 bytes (encoder trailer ends at 254; ring slot 260, radio clamp 254). Relay and HEY upload copy
  forward up to 254 unchanged (no 253 clamp).
- A relay never changes the payload. If the re-encoded frame (own call appended, HEY report appended) no longer fits,
  the relay does not relay it (`toolong`, `RELAY_TOO_LONG` debug line).
- The sender rejects a text whose frame plus `hops x 10` bytes exceeds the encoder budget, with a visible error.
  Cost: default 4 hops = 40 bytes; text max about 168 bytes with a 9-char destination (148 at 6 hops). Web GUI cap
  149 is not affected at the default.
- Frames below the limits are byte-identical before and after (golden test, wave 0).

## Waves

| Wave | Agent                      | Exclusive files                                                                                                                                | Content                                                                          | Status          |
| ---- | -------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- | --------------- |
| 0    | implementer, Sonnet medium | `test/test_wire_golden/`, `platformio.ini`                                                                                                     | Byte-identity golden over TXT, POS, HEY, ACK, relayed 1x and 4x, on unfixed code | done `ab942c05` |
| 1b   | implementer, Sonnet high   | `docs/architecture/11-wire-format.md`, `src/configuration_default.h` (comment)                                                                 | Item 3: C1-C10 re-verified and fixed; CR comment                                 | done `402e28ce` |
| 1a   | implementer, Sonnet medium | `src/lora_functions.cpp`, `src/udp_frame.cpp`, `src/aprs_functions.{cpp,h}`, `src/frame_budget.h`, `test/test_frame_budget/`, `platformio.ini` | Item 1, relay half of item 2 (incl. gateway server-to-LoRa re-encode), WIRE-05   | done `6ce07aa5` |
| 2    | implementer, Sonnet medium | `src/loop_functions.cpp` + feedback site, `src/frame_budget.h`, `test/test_frame_budget/`                                                      | Sender reserve and visible error                                                 | done `9cd95435` |
| 3    | orchestrator               | campaign docs, `RESUME.md`, LORA-BYTES-01 escalations, `08-defect-catalogue.md`                                                                | Full gate `--stage 1,2`, report                                                  | done            |

Defect IDs (planned): WIRE-01 relay drops end marker, WIRE-02 silent payload tail cut per hop, WIRE-03 doc 11 drift,
WIRE-04 CR comment.

## Recon for wave 2 (2026-11-30)

- `sendMessage()` (`src/loop_functions.cpp`) already rejects texts over 160 bytes (after %-decoding), silently
  (`printfdeb`, `BP_SEND_INVALID`). With that cap the frame is at most 6 + 10 (call `>`) + 10 (dest `:`) + 160 = 186
  bytes before the trailer, so the hop reserve bites only at 6+ hops or long `VIA,DEST` destinations. Cost at the
  default 4 hops: 0 bytes.
- The check goes before `finalizeAndSendAPRS()` (it bumps `node_msgid`). Phone feedback: `bpNoticeToPhone(text, dst)`,
  static in the same file; only for BLE origin. Serial callers ignore the return code (console line instead).
- Gateway server-to-LoRa re-encode (`src/udp_frame.cpp` ~368) has no payload check: same relay rule (skip, never cut).
- Positions, HEY, telemetry originate elsewhere (`sendPosition`, `sendHey`, `sendTelemetry`); bounded in length.

## Results per wave

- **Wave 0:** `test/test_wire_golden` in `native_aprs_fuzz`: TXT group, TXT DM, POS, HEY `H`, HEY `HG`, text ACK,
  each pinned at origin, after 1 and after 4 relays (28-98 bytes), plus the binary gateway ACK. Relay step mirrors
  `OnRxDone()` (hop nibble, LASTHW, MOD, long path, HEY report); FW bytes pinned to 40/'a'. Not mirrored: `checkVia`,
  gateway `msg_server`, short path. 2/2 pass on the unfixed code.
- **Wave 1b:** doc 11 C1-C10 fixed (anchors now function names; 254 max; ACK level 0x01; `[11]` appendix length;
  LASTHW bit 7; `msg_app_offline`; path 119; `HN`; `VIA,DEST`; MOD of the last hop), plus `ack%04i` for `WLNK-1`.
  CR comment fixed (denominator scale; nRF52 stores the index). Doc 11 keeps a corpus example with third-party
  calls (section 1.6) and line anchors in sections 2-4; not touched.

- **Wave 1a:** WIRE-01 (relay and HEY upload copy forward up to 254 bytes), WIRE-02 relay half (`aprsFrameFits()` in
  `src/aprs_functions.cpp`; relay skips with `toolong`; gateway server-to-LoRa frame not queued when too long), WIRE-05
  (marker only while no phone is connected, also in the two frozen differential copies). Tests `test_frame_budget`
  (native_aprs_fuzz), `test_udp_app_offline` (native_udp_frame_twin); `toolong` in the log guide and `loganalyse.sh`.
  Deviation: no `src/frame_budget.h`, the helper sits in `aprs_functions.cpp`. Advisor: rework (WIRE-05 was
  unconditional, weak tests), then APPROVED. Gate `--changed` PASS (4,506/4,507, 1 skipped). Decoder on the 253-byte cut
  frame: accepted, payload intact, only `msg_len` 253.

- **Wave 2:** WIRE-02 sender half. `sendMessage()` refuses a text whose frame plus `hops x MC_HOP_PATH_RESERVE` (10)
  bytes, plus 4 for the DM `{NNN`, exceeds 245, before any side effect (msg id, DM statistics, ring); console line
  `[MC] text too long ...`, notice "Text too long, not sent (max N)" via `bpDeliver()` on the transport the text came
  from (phone/web when connected, EXTUDP, T-Deck screen). The existing 160-byte gate got the same visible error. Cost:
  0 bytes at the default 4 hops (the 160 cap binds); a 160-byte text to a 9-char call fails from 6 hops (DM: max 145 at
  7 hops). Test `test_frame_budget` (boundary 186 + 59 fits, + 60 not; source pins). Advisor: rework (notice only to
  BLE, not via `bpDeliver()`), applied by the orchestrator, re-check APPROVED. Accepted: the QRT refuse block runs before
  the fit check; the RM1 reserve is 4 bytes conservative. Gate `--changed` PASS (774/774 in 20 envs, 5 board links).

## Escalations (found in this campaign, not fixed)

- **WIRE-05:** `src/udp_frame.cpp` ~536 sets `max_hop |= 0x20` for the BLE copy of a server frame, but
  `encodeStartAPRS()` masks `max_hop & 0x0F` and takes bit 5 only from `msg_app_offline`: the marker never reaches the
  phone. Fix: `aprsmsg.msg_app_offline = true;`. Operator 2026-11-30: fix in wave 1a, with regression test.
- **WIRE-07 (advisor, wave 1a; pre-existing, fixed 2026-12-24, see the defect catalogue):** the server upload copy is cut for long frames:
  `addNodeData()` (`src/udp_functions.cpp` ~1633) puts a 36-byte DATA header in front of the frame and
  `addUdpOutBuffer()` (~1480) clamps to 255, so every LoRa frame over 219 bytes reaches the server without trailer and
  FCS. `encodeHeyUpload()` can also still hit the 245 cut. Operator decision (server side involved).
- **Note:** `msgstore_glue.cpp` ~123 (mailbox delivery) re-encodes with a rebuilt path; not a relay, not checked.
- **WIRE-06:** `sendNodeSetting()` (`src/command_functions.cpp` ~9099) writes `LORA_CR` (denominator 6) and
  `LORA_BANDWIDTH` (250 kHz) into `node_cr`/`node_bw` when they are 0; on nRF52 these hold indices. Latent (unset
  settings only).
