# RELAY-ORDER-01 option B: relay hold grows with the node's own receiver noise - implementation plan

**Status:** planned 2026-12-05, not started. Run with `/orchestrate-waves`. Backlog row `RELAY-ORDER-01`, campaign
`docs/campaign-bulk-pr-01-20261205.md` decision 13 (option B only). Code facts checked against `fork-dev` `83a251c0`.

**Operator decisions 2026-12-05 (campaign BULK-PR-01, row 20):** P1-P7 and P9 confirmed. P8 changed: runtime switch
`--relaynoise on/off`, default on, new bool setting (no settings-layout version change), shown in `--info`.

## 1. Goal

A loud-but-deaf node (high receiver noise, normal TX power) no longer relays first. Each node estimates its own
receiver noise from the frames it decodes and adds a hold to its relays that grows with that noise: about 1.5 s per
10 dB above a quiet node at -118 dBm. A quiet node relays as today. Relays only; ACKs and own messages never wait
longer. No wire change, ESP32 and nRF52.

## 2. Decisions

Settled (operator decision 13 and decision 2, 2026-12-05):

| Id  | Decision                                                                                                                               |
| --- | -------------------------------------------------------------------------------------------------------------------------------------- |
| S1  | Option B only: the model's candidate `Cand=1` (`specs/tla/meshrelay.tla:62`), `Pen(n) = max(0, Noise[n] - NoiseRef) div PenDiv` ticks. |
| S2  | Noise = RSSI minus SNR of received frames. No estimate, no penalty.                                                                    |
| S3  | Relays only. Never ACKs (#1311, ACK-AGE-01 must not get worse), never own messages.                                                    |
| S4  | No cancel of a queued relay on a heard copy (option `Cand=2` rejected; ACKs are never cancelled, decision 2).                          |
| S5  | No wire change.                                                                                                                        |
| S6  | Accepted: with B alone duplicate relays stay unbounded (the model's `RedundantRelayBound` still fails).                                |
| S7  | Formal runs (TLC/BMC) are operator-only and local; this plan runs none. The model mapping gets a note.                                 |

Proposals of this plan (numbers marked **proposal**); the operator confirms or changes them in W0:

| Id  | Question               | Proposal                                                                                                                                                                                                                                                                                                                                                                                                                              |
| --- | ---------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| P1  | Penalty formula        | `pen_ms = min(RELAY_NOISE_CAP_MS, ((max(0, est - RELAY_NOISE_REF_DBM)) / RELAY_NOISE_DIV_DB) * RELAY_NOISE_TICK_MS)`, integer division as in the model. REF **-118 dBm**, DIV **10 dB**, TICK **1500 ms** (model: 1 tick about 1.5 s, `meshrelay.tla:6`).                                                                                                                                                                             |
| P2  | Cap                    | **4500 ms** (3 ticks, reached at -88 dBm) = `CSMA_PRIO_BASE_3` 4500, the relay hold itself: a deaf node waits at most twice a normal relay hold. Above that, the age floor (20 s) takes over anyway (P6), and a longer hold only ages relays toward `RING_TTL_RELAY_MS` 300 s.                                                                                                                                                        |
| P3  | Resulting holds        | -118..-109 dBm: 0 ms. -108..-99: 1500 ms (DB0TAW-14, median -104). -98..-89: 3000 ms (PA nodes -90..-92). -88 and above: 4500 ms (PA node -85).                                                                                                                                                                                                                                                                                       |
| P4  | Estimator              | **Running median of the last 16 accepted samples** (`RELAY_NOISE_N 16`), valid from **8** samples (`RELAY_NOISE_MIN_N 8`). Median, as the measurement doc used it (`docs/asymmetric-nodes-20261127.md:54`): robust against single strong or odd frames without tuning an EWMA constant. Valid only while the newest sample is younger than **30 min** (`RELAY_NOISE_STALE_MS`); stale or too few samples = no estimate = no penalty.  |
| P5  | Sample filter          | Only decoded frames (`OnRxDone()`; CRC errors never reach it). Sample = `rssi - snr`. **Drop the sample when SNR >= +5 dB**: the SX126x SNR saturates at +5/+6 dB, there RSSI - SNR follows the signal, not the noise (doc: DB0KH-11 "(-98)", sibling DB0TAW-13 "(-45)"). Negative SNR is used as is (all 34 senders gave a flat -102..-105 at DB0TAW-14). Drop implausible samples outside -135..-60 dBm.                            |
| P6  | Precedence             | (1) rapid-fire attempts (`attempt >= CSMA_MAX_ATTEMPTS`) unchanged, no penalty. (2) today's hold of the slot (priority table, NBR case A base or short search, case B base or rest hold). (3) plus `pen_ms` if the slot is an RF relay. (4) age floor `min()` for re-arms after a received frame (stage 1 at 20 s, stage 2 at 60 s) as today. The case-B one-time deadline (`txringInCaseBHold()`, 20 s from enqueue) is not touched. |
| P7  | NBR case A             | The penalty also applies to case A (base 3500 and the 150 ms short search after 8 s). Reason: DB0TAW-14 classes 99.997 % of its relays as case A (`asymmetric-nodes-20261127.md` BLUF); exempting case A would leave the measured node unchanged. The 20 s age floor bounds the extra wait.                                                                                                                                           |
| P8  | Switch                 | No setting (no settings-layout change). Compile-time `-D RELAY_NOISE_CAP_MS=0` turns it off. Open for the operator: a runtime `--relaynoise on/off` would need a settings bit.                                                                                                                                                                                                                                                        |
| P9  | Which slots are relays | Only entries enqueued with label `"rx_relay"` (`lora_functions.cpp:2636`). Not `rx_ack_fwd` (relayed ACKs), not `udp_rx` (gateway text from the server, no competing RF relay), not own sends. Defensive: never a frame `txRingFrameIsAck()` reports as ACK, never `MSG_PRIO_CRITICAL`.                                                                                                                                               |

## 3. Code facts

| Fact                                                                                                                                                                               | Where                                                                                                                                                              |
| ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Model: `Pen(n)` added to the relay hold at enqueue and on every re-arm after a received frame (`Rearm`), only for relay entries (`e.rel`)                                          | `specs/tla/meshrelay.tla:62`, `:139-140`, `:149`; candidate cfg `meshrelay_cand_delay.cfg` (NoiseRef -118, PenDiv 10, Cand 1)                                      |
| Every decoded frame enters `OnRxDone(payload, size, rssi, snr)` on both platforms (nRF52: LORA task, ESP32: loop task)                                                             | `src/lora_functions.cpp:875`                                                                                                                                       |
| Relay enqueue with label `"rx_relay"`, kind `RING_KIND_RELAY` only with `--nbrrelay` and known matrix, else `RING_KIND_OTHER`                                                      | `lora_functions.cpp:2636-2638`                                                                                                                                     |
| Relayed ACKs are a different enqueue (`"rx_ack_fwd"`)                                                                                                                              | `lora_functions.cpp:673`                                                                                                                                           |
| Relayed text is classified `MSG_PRIO_NORMAL` (TEXT + DONE), relayed position 4, HEY 5, every ACK 1                                                                                 | `classifyFrame()`, `src/txring_functions.cpp:127-196`                                                                                                              |
| Slot kind byte: `RING_KIND_RELAY` 0x01, `RING_KIND_COUNTED` 0x80, compared after `& 0x7F` (no free bit that existing compares would ignore)                                        | `src/txring_functions.h:47-54`                                                                                                                                     |
| Enqueue core classifies by frame, status and source label; own-beacon precedent for a label discriminator                                                                          | `addTxRingEntryCore()` `txring_functions.cpp:860`, `:912`; `txRingSourceIsOwnBeacon()` `src/txring_ttl.h:57`                                                       |
| TX order: lowest priority number, FIFO in a class; case-B held slots step aside                                                                                                    | `getNextTxSlot()`, `txring_functions.cpp:232`                                                                                                                      |
| Hold of the slot at the ring head: rapid-fire early return, case A/B under `--nbrrelay on`, else the priority table                                                                | `csma_compute_timeout_slot_nofloor()`, `lora_functions.cpp:4094`                                                                                                   |
| Age floor after a received frame (prio 1-3, `min()`), ACKs reach stage 1 earlier (ACK-AGE-01)                                                                                      | `csma_compute_timeout_slot()`, `lora_functions.cpp:4138`; `csmaApplyAgeFloorEx()` `src/csma_timing.h:106`; `CSMA_AGE_STAGE1_MS` 20000 `configuration_global.h:442` |
| Post-TX re-arm never uses the floor                                                                                                                                                | `csma_reset()`, `lora_functions.cpp:4177-4186`                                                                                                                     |
| Shorten-only re-arm when a higher-priority entry is enqueued during a wait (CSMA-01), no slot context                                                                              | `csmaRearmOnEnqueue(prio)`, `txring_functions.cpp:762`; called `:1123`, `:1259`                                                                                    |
| Idle re-anchor arms the ceiling of all classes                                                                                                                                     | `csmaIdleCeilingMs()`, `csma_timing.h:149`; `src/esp32/esp32_main.cpp:4513`; `src/nrf52/nrf52_main.cpp:2021`                                                       |
| CSMA re-arms after RX in the board loops                                                                                                                                           | `esp32_main.cpp:4225`, `:4365`, `:6310`; CAD busy `:4486`, `nrf52_main.cpp:1981`                                                                                   |
| NBR case A/B: base 3500, short search 150 ms after 8 s; case B one-time 20 s hold, short search after 60 s                                                                         | `configuration_global.h:621-628`; `txringInCaseBHold()` `txring_functions.cpp:392`, `txringCaseBackoffSlot()` `:404`                                               |
| Relay base 4500 ms, slot 35 ms, TTL relay 300 s                                                                                                                                    | `configuration_global.h:528`, `:434`, `:519`                                                                                                                       |
| `--info` NBRRELAY line (place for the noise line)                                                                                                                                  | `src/command_functions.cpp:8668`, inside `if(bInfo)` `:8535`                                                                                                       |
| Measurements: DB0TAW-14 noise median -104 dBm (p10/p90 -105/-98), flat over 34 senders; SNR ceiling +5/+6 dB                                                                       | `docs/asymmetric-nodes-20261127.md:49-100`                                                                                                                         |
| Drift manifest hashes `getNextTxSlot`, `csmaSlotsForPrio`, `csmaTimeoutPrio`, `csmaRearm`, `csmaShouldRearm` (meshrelay) and `addTxRingEntryCore` (txring); gate runs drift always | `specs/manifest.json:13`, `:237-275`; `tools/regression.sh:365`                                                                                                    |
| CSMA arithmetic tests                                                                                                                                                              | `test/test_csma_timing` in `[env:native]` (`platformio.ini:231`); `test/test_txring` in `[env:native_aprs]` (`:343`)                                               |

## 4. Design

- **Pure logic in a header** `src/relay_noise.h` (no Arduino, native-testable):
  - `struct RelayNoise { int16_t s[RELAY_NOISE_N]; uint8_t n, w; uint32_t last_ms; int16_t median; }`.
  - `bool relayNoiseSampleOk(int16_t rssi, int8_t snr)` (P5); `void relayNoisePush(RelayNoise&, int16_t rssi, int8_t snr, uint32_t now_ms)`
    (filter, ring write, median of a sorted copy of at most 16 values, published as one `int16_t`).
  - `bool relayNoiseEstimate(const RelayNoise&, uint32_t now_ms, int16_t *est)` (P4: min samples, staleness).
  - `uint32_t relayNoisePenaltyMs(bool have_est, int16_t est)` (P1, P2).
  - `uint32_t relayNoiseApply(uint32_t today_ms, bool is_rf_relay, bool is_ack, int attempt, uint32_t pen_ms)` (P6 steps
    1-3; step 4 stays in the caller as today).
  - Constants with `#ifndef` defaults: `RELAY_NOISE_REF_DBM -118`, `RELAY_NOISE_DIV_DB 10`, `RELAY_NOISE_TICK_MS 1500`,
    `RELAY_NOISE_CAP_MS 4500`, `RELAY_NOISE_N 16`, `RELAY_NOISE_MIN_N 8`, `RELAY_NOISE_SNR_MAX_DB 4`,
    `RELAY_NOISE_STALE_MS 1800000`, plausibility -135..-60.
- **Marking RF relay slots** (W2): `bool ringRxRelay[MAX_RING]` next to `ringKind[]`, set inside
  `addTxRingEntryCore()` under the existing lock from `txRingSourceIsRxRelay(source)` (`"rx_relay"` only, new helper
  in `txring_ttl.h`), cleared for every other enqueue. A separate array, because the kind byte has no bit that the
  existing `& 0x7F` compares would ignore, and because a flag set after the enqueue (outside the lock) races `doTX()`
  on nRF52.
- **Noise samples** (W3): one-line hook in `OnRxDone()` (both platforms): `relayNoiseOnRx(rssi, snr)`; on nRF52 the
  push runs in a critical section (LORA task writes, loop reads), the reader takes the published median only.
- **Hold** (W3), single place `csma_compute_timeout_slot_nofloor()` (`lora_functions.cpp:4094`), after today's value
  is computed and before the return: `relayNoiseApply(today, ringRxRelay[slot], is_ack, attempt, pen)`. Because both
  `csma_compute_timeout_slot()` (with floor) and `csma_reset()`/`csma_compute_timeout_nofloor()` (post-TX, CAD busy)
  go through it, every arm path gets the same rule, and the floor `min()` comes after it (P6 step 4).
- **Shorten-only re-arm** (W2): `csmaRearmOnEnqueue(prio, extra_ms)`; the enqueue core passes the penalty for an RF
  relay slot, so a relay enqueued during a lower-priority wait is not shortened past its penalty.
- **Idle ceiling** (W3): the two idle re-anchors (`esp32_main.cpp:4513`, `nrf52_main.cpp:2021`) arm
  `csmaIdleCeilingMs(attempt) + current penalty`, otherwise the shorten-only first enqueue would cut a relay's penalty
  down to the ceiling. Other classes are unaffected: their first enqueue shortens to their own class wait.
- **Visibility:** `--info` line after NBRRELAY: `...RELAYNOISE est -104 dBm (16 frames, 12 s ago) pen 1500 ms` or
  `...RELAYNOISE no estimate (3 frames)`. Under `bLORADEBUG` one line per armed relay with a penalty:
  `[MC-DBG] RELAY_NOISE slot=%d est=%d pen=%lu hold=%lu`. INSTRUMENT builds: penalty histogram per 5 min in
  `src/instrument.*` (fork-only, one-line hook).
- **Model mapping note** (W4, text only): `specs/manifest.json` meshrelay `review_depth` and `specs/tla/RESULTS.md`
  get a line "Cand=1 implemented as `relay_noise.h` + hook in `csma_compute_timeout_slot_nofloor()`; tick = 1500 ms,
  cap 3 ticks not in the model; NBR case A/B still not modelled". No TLC/BMC run.
- **Out of scope:** cancel on heard copy, any change to ACK holds, `udp_rx`, a runtime switch (P8), case-B deadline.

## 5. Waves

File ownership is exclusive per wave. One `pio` process at a time (`piolock.sh`).

### W0 - operator, before coding

- Confirm P1-P9 (REF -118, 1500 ms per 10 dB, cap 4500 ms, median of 16, min 8, stale 30 min, SNR >= +5 dropped,
  case A included, no runtime switch).

### W1 - pure logic and tests (one writer)

| Owner | Files                                                                                                                                                                                              |
| ----- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W1-A  | `src/relay_noise.h` (new), `test/test_relay_noise/test_relay_noise.cpp` (new), `platformio.ini` (new env `native_relay_noise` only), `test/golden/native/variant-ini-effective.json` (regenerated) |

Brief: section 4 "pure logic". Tests at least: no estimate below 8 samples; median of an odd/even window; SNR +5
dropped, +4 used, -15 used; out-of-range samples dropped; one -40 outlier does not move the median; stale after 30 min
(wrap-safe); penalty table P3 at -118, -109, -108, -99, -98, -89, -88, -60 and the cap; `RELAY_NOISE_CAP_MS 0` gives 0;
`relayNoiseApply()` adds only for an RF relay, never for an ACK, never at `attempt >= CSMA_MAX_ATTEMPTS`.
Gate: `pio test -e native_relay_noise` through the lock, `tools/regression.sh --changed`.

### W2 - TX pool marking (one writer, after W1)

| Owner | Files                                                                                                        |
| ----- | ------------------------------------------------------------------------------------------------------------ |
| W2-A  | `src/txring_functions.cpp`, `src/txring_functions.h`, `src/txring_ttl.h`, `test/test_txring/test_txring.cpp` |

Brief: `ringRxRelay[]`, `txRingSourceIsRxRelay()`, `csmaRearmOnEnqueue(prio, extra_ms)` with the penalty getter as a
function pointer or extern provided by W3 (stub returning 0 in the native build). Tests (env `native_aprs`): flag set
for `rx_relay`, clear for `rx_ack_fwd`, `udp_rx`, `user_msg`, own beacon; a reused slot loses the flag; re-arm with
extra never shortens below class wait + extra; `getNextTxSlot()` order unchanged. Gate: `pio test -e native_aprs`,
`--changed`; orchestrator reads the `addTxRingEntryCore` diff, then `specs/drift.py --accept txring`.

### W3 - integration both platforms (one writer, after W2)

| Owner | Files                                                                                                                                                                                                                                                                                                    |
| ----- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| W3-A  | `src/lora_functions.cpp` (`OnRxDone()` hook, `csma_compute_timeout_slot_nofloor()`, the estimator instance and getter), `src/esp32/esp32_main.cpp` and `src/nrf52/nrf52_main.cpp` (idle ceiling lines only), `src/command_functions.cpp` (`--info` line only), `src/instrument.*` (histogram, fork-only) |

Brief: section 4 "Noise samples", "Hold", "Idle ceiling", "Visibility". No change to `getNextTxSlot()` or the hashed
functions in `csma_timing.h`. Gate: `tools/regression.sh --changed` (two ESP32 and three nRF52 board builds), RAM/flash
against the previous commit.

### W4 - docs, model note, full gate (orchestrator)

- `python3 tools/suite_map.py --write`; BACKLOG `RELAY-ORDER-01` (option B in, cancel rejected, duplicates accepted);
  `docs/RESUME.md`; model mapping note (section 4); this plan's status line.
- Advisor review (`/fable-review`) of W2+W3: no path adds the penalty to an ACK or an own frame; floor still `min()`s
  after the penalty; nRF52 critical section; idle-ceiling interaction.
- Full host gate `tools/regression.sh --stage 1,2`.

### W5 - bench (ESP32 and RAK4631, after a build)

- `/bench`; `identity_guard.py`; TX at most 2 dBm; traffic to group 9999 only; never DK5EN-98.
- Measure on the previous commit first (relay latency `RING_TX_READ lat=` and ACK latency of a DM to an own node).
- Quiet bench nodes: `--info` shows an estimate near the bench floor and pen 0; relay latency unchanged.
- Forced penalty: an INSTRUMENT build with `-D RELAY_NOISE_REF_DBM=-140` on one relay node: relay latency up by the
  expected ticks, the relayed ACK and the node's own DM ACK latency unchanged (ACK-AGE-01 numbers).
- Field proof on a deaf node (e.g. DB0TAW-14) only with its operator's consent; that is the operator's call.

## 6. Acceptance

- Native suites green, full host gate green, both platforms build, advisor finds no blocking issue.
- Bench: penalty 0 on quiet nodes; forced penalty visible in relay latency only; ACK and own-message latency within the
  noise of the previous-commit measurement.
- No LoRa frame changes byte-wise.

## 7. Risks

| Risk                                                                                                                          | Handling                                                                                                      |
| ----------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| Quiet reference depends on bandwidth and module (BW 250 thermal floor is about -120 dBm before the noise figure)              | REF is `-D` overridable; W5 records the bench floor; field values (-104 vs -118) match the model's assumption |
| Per-re-arm penalty on a busy channel makes a deaf node wait for the 20 s age floor (the case-B lesson: re-armed holds starve) | Intended "deaf goes last"; bounded by the floor (20 s, 60 s) and the relay TTL 300 s; INSTRUMENT histogram    |
| A deaf node's relays get dropped more often (TTL), reducing coverage it alone provides                                        | Cap 4500 ms; the floor at 20 s; case A keeps its base before the penalty                                      |
| Duplicate relays stay unbounded                                                                                               | Accepted by the operator (S6)                                                                                 |
| Estimator skewed by co-located strong stations                                                                                | SNR ceiling filter and median; `--info` shows the estimate for field checks                                   |
| Drift check red on `addTxRingEntryCore`                                                                                       | Expected; read diff, `drift.py --accept txring`; meshrelay hashes untouched by design                         |
| nRF52 race between LORA task push and loop read                                                                               | Critical section around the push; reader takes one published `int16_t`                                        |
