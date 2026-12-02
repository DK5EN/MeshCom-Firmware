# Concept: cancel a queued relay ACK when a neighbour forwards it first (ACK-CANCEL-01)

**Today a relay forwards every binary gateway ACK even when a neighbour has already forwarded it. Cancelling is unsafe in the cheap forms: a hidden-node originator loses its gateway ACK for good (it has already heard its text echoed and stops retrying), and "ahead" copies make even a counted rule fire in a two-relay cell. Recommended is stage 1 only: count-only, with equal-hop copies counted apart from ahead copies, the sole-provider veto (E_self) computed but not acted on, and the originator-side outcome counters that price the loss. Stage 2 (active cancel) is not approvable until the redesign in section 5 is simulated and field data exists. The saving is small (at most 6.3 s of airtime per day at the production gateway).**

Status 2026-12-02: concept, reworked after an adversarial review (section 7). No code changed. Backlog item `ACK-CANCEL-01` (variant B of the ACK-AGE-01 RCA, [rca-ack-relay-wait-20261114.md](rca-ack-relay-wait-20261114.md)).

## Key facts

- **What is not cancelled:** the binary gateway ACK (0x41, 12 bytes) that a relay re-queues as `rx_ack_fwd`. Its ring slot is `RING_KIND_OTHER`, so the neighbour-heard cancel never looks at it (`src/lora_functions.cpp:673`, `src/txring_functions.h:52`, kind filter `src/lora_functions.cpp:1381` and `:1443`; the backlog row cites `:1437`, the line has moved by 6).
- **What is already cancelled, and it is on in the field:** a relayed text frame, including the DM ACK `:ackNNN` (an ordinary text), when `--nbrrelay on` and the relayer is known (`src/lora_functions.cpp:2636-2638`, `:1443-1469`). The code default is off (`src/loop_functions.cpp:396-397`), but every non-INSTRUMENT build forces `--nbrrelay on` (`node_sset4` 0x1800) at boot (`src/prod_lock.h:49`, `:184`, called from `src/esp32/esp32_flash.cpp:265`). So production already cancels relayed `:ackNNN`, with a sole-provider veto (`src/lora_functions.cpp:1386-1388`) and the rule "nothing suppressed on suspicion" (`:2628-2630`). INSTRUMENT builds keep the tuning values.
- **Why the binary ACK is structurally excluded:** the neighbour cancel needs the relayer's callsign (`msg_source_last`) from the frame path to compute who is covered (`:1349-1352`, `:1361`). The 0x41 frame has no path: bytes are type, own id, hop byte, acked id, flag, 0 (`src/ack_functions.h:13-20`). In addition `handleACK()` consumes the frame before the neighbour block is reached (`src/lora_functions.cpp:1033`), and the block only accepts payload types `:`, `!`, `@` (`:1350`).
- **The veto does not need the relayer:** `nbrExclusiveDirect()` (E_self, `src/nbr_matrix.h:842-847`) returns the neighbours we hear directly that no other directly heard neighbour hears, that is, the nodes only we serve. It needs our own matrix, not the sender of the heard copy. That is the part of the existing cancel that carries over to the 0x41 frame.
- **Where a hook would sit:** a heard copy of a queued ACK is a dedup duplicate (`v.isNew == false`, `src/ack_rx_core.h:99-101`), and the duplicate case does nothing today (`:119-131`; the forward branch is `src/lora_functions.cpp:665-680`).
- **Cost of a redundant copy:** 313 ms of airtime at the default radio (SF11, BW 250, CR 4/6, preamble 8), computed; 510 ms at preamble 32 (`docs/campaign-gwack01-20261024.md:34`). Larger than the airtime is the side effect: every received frame restarts every other node's 3 s CSMA wait (RCA, "Mechanismus").
- **Cost of a wrong cancel is a lost confirmation, not a resend:** the gateway 0x41 exists only for group, `*`, `WLNK-1` and `APRS2SOTA` texts (`src/lora_functions.cpp:2338`), never for an own PN (`src/pn_retry.h:145-177`; a PN is confirmed by the `:ackNNN` text). An own text is released by any heard relay echo of itself (`:1094-1104`, release `:1186-1197`; status 0x01 "heard" at `:1774-1778`), and a group text with status 0x01 or 0x02 stops its 40 s repeats ("already heard, stop", `:3502-3516`). In the hidden-node topology the originator hears a relay of its own text, stops retrying, and the gateway tick is missing for good (status stays 0x01). Details in section 2.
- **Wire cost of every option below:** 0 bytes. The frame is not changed; only the decision to send is.
- **Size of the prize:** the saving at the production gateway is small (upper bound 6.3 s of airtime per day, see section 2), so the item ships beyond count-only only if stage 1 shows real redundancy and the originator-side outcome counters show no loss.

## 1. The problem, precisely

### 1.1 Which queued frames are cancelled by a heard neighbour copy

| Frame in our queue                                       | Slot kind                                           | Cancelled by heard copy?                            | Where                                                           |
| -------------------------------------------------------- | --------------------------------------------------- | --------------------------------------------------- | --------------------------------------------------------------- |
| Relayed text, group or DM, `!`, `@`                      | `RING_KIND_RELAY` if `--nbrrelay` and relayer known | Yes, when `--nbrrelay on` and the need mask empties | `src/lora_functions.cpp:1443-1469`, kind set at `:2636-2638`    |
| Relayed `:ackNNN` (DM ACK, text)                         | same as relayed text                                | Yes, same condition (on in production builds)       | same; ACK-class only for TTL and age (`src/txring_ttl.h:20-45`) |
| Relayed binary ACK 0x41 (`rx_ack_fwd`)                   | `RING_KIND_OTHER`, status `DONE`                    | **No**                                              | `src/lora_functions.cpp:673`                                    |
| Gateway's own ACK pair (`rx_dm_ack_gw`, `rx_dm_ack_new`) | `RING_KIND_OTHER` (default kind)                    | No, and must stay so (deliberate repeat)            | `src/lora_functions.cpp:2349`, `:2360`                          |
| Own texts, own DM, HEY, position                         | not relays                                          | No (other mechanisms: ladder, echo release)         | `src/lora_functions.cpp:1097-1139`                              |

Other releases of a queued slot exist but do not match an ACK: the RX-OK release only frees slots that are not `DONE` and not `READY` (`:1097`), and a forwarded ACK is `DONE`.

### 1.2 Why the ACK path is excluded today

1. **No relayer identity on the wire.** The 0x41 frame carries no path and no source, so the neighbour matrix (listeners of the relayer) cannot be consulted for the relayer. Verified in the frame layout (`src/ack_functions.h:13-20`) and by `printBuffer_ack`'s own comment "ACK-Frames tragen keinen Pfad" (`src/lora_functions.cpp:613`).
2. **No need mask.** `addTxRingEntry(..., "rx_ack_fwd", 0)` passes neither kind nor masks (`:673`), so `ringNeed`/`ringAlone` are empty and `ringKind` is 0.
3. **Control flow.** `handleACK()` returns true for every plausible ACK (`:687`, call site `:1033`) before the neighbour block (`:1349`) runs, and for a duplicate it has no branch at all (`src/ack_rx_core.h:119-131`).

The exclusion is a gap in the design, not a decision: the NBR concept never covered a frame without a path (assumption; the concept text was not re-read for this item). The veto side of the neighbour cancel (E_self) does not depend on the path and can be reused (key facts).

### 1.3 What a heard copy looks like to us

A copy of the same ACK id carries a hop byte (`frame[5] & 0x7F`, remaining hops). From the code:

- Our queued copy has the received hop value minus 1 (`src/lora_functions.cpp:671`).
- A sibling relay that received the same upstream copy sends the same value (equal to ours): "equal".
- A copy with a smaller value took more hops than ours: "ahead". This says nothing about where its sender sits. It may be a node on another branch that reached the ACK through a different, longer path, and its audience may not overlap ours at all (counter-example in section 3.2). "Ahead" is not "nearer the originator".
- The gateway's own second copy carries the original, undecremented value (`src/gw_ack_frame.h:40`, `:58`), so it is **larger** than ours ("upstream repeat"). It has the same id, so it hits the same dedup duplicate path.

The hop value is the only free classifier we have. Only the equal class is evidence that the sender had the same upstream view as we do. That a relay on older firmware decrements the same way is an assumption (not checked).

## 2. What today's behaviour costs

Marked C = computed, M = measured, A = assumption.

- **Airtime per redundant ACK:** 313 ms (C). Formula: Semtech LoRa time on air, SF11, BW 250 kHz, CR 4/6, preamble 8, explicit header, CRC on, 12 bytes: 12.25 + 26 symbols at 8.192 ms. Check: the same formula gives 2476 ms for 255 bytes, the figure the radio library booked in the field (`src/esp32/esp32_main.cpp:6007-6010`). With the 3-byte appendix (15 bytes) it is the same 313 ms. At preamble 32 it is 510 ms (campaign GWACK-01).
- **Extra copies per ACK:** in a cell where `n` relayers all hear the gateway, `n` copies are sent today and one is needed; `n - 1` are avoidable at best (C, assumes all `n` hear each other and nobody is hidden). Example n = 3: 0.63 s per ACK.
- **Frequency:** at the production gateway 20 relay ACKs in 23.4 h (M, SOAK-1108, RCA "Zahlen aus dem Log"), 17 in 14.2 h (M, `docs/ackage-auswertung-20261115.md`). Upper bound if every one were redundant: 20 x 0.313 s = 6.3 s per day, 0.007 % of the day (C). The gateway is one node; the saving accrues in every cell on the ACK path, not only there. Count-only data therefore arrives at about 20 events per day per node (see the gate arithmetic in section 5).
- **Side effect on the channel (M, mechanism; A, size):** each sent copy is a received frame for all neighbours and restarts their 3.0-3.35 s wait (RCA). In the soak a frame every 3.4-3.7 s kept ACKs waiting 6-25 s at 9-19 % utilisation (RCA, `all.log:230278-230384`). One avoidable copy therefore costs more waiting than airtime. The size of that effect per copy is not measured.
- **Interaction with the wait:** the cancel opportunity is the time the ACK sits in the queue. ACK-AGE-01 shortened the tail (age stage 1 at 6 s, `src/configuration_global.h:447-448`; measured median 3.26 s, max 13.6 s, 17 ACKs). The base wait of 3.0-3.35 s still exceeds the 313 ms airtime of a sibling copy, so a sibling copy is typically heard inside the base wait (C: jitter span 350 ms, 10 slots of 35 ms, `src/configuration_global.h:434`, `:526`, `:533`; the CAD busy path defers the later sender). Long waits (the old 25 s) offered more cancel chances; the shorter tail offers fewer.
- **Evidence that the copy is heard while queued:** one case in the RCA: `578B35E1` heard twice from neighbours and still sent after 24.8 s (M, n = 1, RCA lines 66-69). The rate over all ACKs is unknown; the count-only stage measures it.
- **What a wrongly cancelled gateway ACK costs (corrected):** the earlier draft assumed "40 s and a resend". That holds only if the originator heard nothing of its text. The originator stops its repeats as soon as it has heard any relay echo of its own text (own status 0x01, `src/lora_functions.cpp:1774-1778`; stop at `:3502-3516`; echo release of the slot `:1186-1197`). In the topology where a wrong cancel hurts (the originator hears only the relay whose ACK copy was cancelled, section 3.1), that same relay also echoed the originator's text, so the originator already holds 0x01 and does not repeat. The gateway tick never arrives; the status stays "heard". No retry, no second chance. The cost is a permanent loss of the confirmation, not a delay and not airtime. An airtime break-even against avoided copies is therefore not meaningful: 313 ms per avoided copy is traded against a probability of losing the confirmation of an own text. The stage-2 gate has to be stated in that unit: the share of own texts that end "heard" versus "ACK" at originators (section 5, acceptance 7).
- **Which texts carry this risk:** only texts that get a gateway 0x41 (group, `*`, `WLNK-1`, `APRS2SOTA`, `src/lora_functions.cpp:2338`). A DM is confirmed by the `:ackNNN` text, which the existing cancel already covers (and already vetoes with E_self).
- **Per-copy loss on the air is already high, and suppression removes the diversity that covers it:** listeners miss about 25 % of gateway ACKs per copy on the bench, 6 % with two copies (M, `docs/campaign-gwack01-20261024.md:16`). If the originator can hear `n` relay copies and each is lost independently with `p = 0.25`, the miss rate today is `0.25^n` (n = 3: 1.6 %), under `k = 2` it is about `0.25^2` (6.3 %), a loss of about 4.7 percentage points of confirmations in a fully overlapping cell (C, assumes independent loss and that the originator hears all relays; the field loss rate is not measured). Suppression trades redundancy against exactly this protection.

## 3. The risk: a heard copy may reach only part of the mesh

The heard copy was sent by a neighbour. Nodes that hear us may not hear that neighbour. Cancelling our copy loses the ACK for the originator exactly when the originator (or the next relay toward it) hears us and not the neighbour.

### 3.1 Hidden node behind a relay

```
        G  (gateway, sends the ACK, two copies with the same id)
       / \
      A   B      A and B hear G and hear each other
              \
               O   the originator hears B only (A is out of its range)
```

1. G sends the ACK. A and B both receive it and queue a forward, both with the same hold of 3.0-3.35 s.
2. A's jitter draw is shorter. A transmits first. B hears A's copy (same id, same hop value) while its own copy is queued.
3. Policy "cancel on any heard copy": B drops its queued copy. O hears neither G nor A. The ACK is lost for O. O had heard B's echo of its text, so it holds status 0x01 and does not repeat (section 2): the loss is final. The race is lost with a chance of about 50 % per text if the jitter is symmetric (assumption).
4. Today: B transmits as well (its wait restarts at A's frame, then it fires about 3 s later) and O gets the ACK. The redundant copy of B is the only thing that carries it.

The same shape appears at every hop of a longer path (B's neighbour C is the node that hears B only). The hidden node need not be the originator.

### 3.2 Why counting "ahead" copies breaks even a two-relay cell

The first draft counted a heard copy when `hop_heard <= hop_queued` (equal or ahead) and set `k = 2`. Counter-example in a cell that has only two relays that serve the originator:

- G; A and B hear G and each other; C hears A and B but not G; O hears only B.
- A wins the jitter and sends (hop h-1). B hears it (equal, count 1) and restarts its hold at A's frame (`src/lora_functions.cpp:1048-1049`). C hears A's frame, queues its own forward (hop h-2) and holds 3.0-3.35 s from the same instant.
- B's restarted hold and C's fresh hold fall into the same 3.0-3.35 s window. If C's draw is shorter, B hears C's copy: hop h-2 is smaller than B's queued h-1, so under the first draft it is "ahead" and counts as B's second copy. B reaches `k = 2` and cancels. O hears nothing.
- Estimate (A, reasoning only, no simulation yet): C's draw is shorter in about half of the rounds, so up to about 50 % of the rounds lose the ACK at O when losses are ignored (the reviewer's estimate with loss and jitter overlap is about 20 %). Today the figure is 0 %.

C is not a sibling of B. It is a node that has relayed A's copy; B's audience (O) is not C's. So "ahead" copies must never count towards `k`. Only equal-hop copies are siblings with the same upstream view. Ahead copies are logged separately in count mode (section 5) so the field data shows how often they occur and what the first draft would have done.

### 3.3 The gateway's own repeat

A second, code-derived failure of cancel-on-any-copy: the gateway repeats its ACK with the same id and the undecremented hop value (`src/gw_ack_frame.h:40`, `:58`; spacing 3 to 16 s in the log, RCA "Warum 12 s dazwischen"). A relay that hears that repeat while its first-copy forward is still queued would cancel on the gateway's own repeat, with no neighbour having forwarded anything. Any scheme must not count copies with a larger hop value.

### 3.4 What a 0-byte scheme can and cannot prove

No 0-byte scheme can prove from our own reception that a neighbour's copy reached the nodes we cover: the frame has no sender field, so we do not know who sent the copy. What we do know is who only we serve: E_self from our own matrix. The rule that follows is the one the existing cancel already uses: **never cancel when E_self is non-empty or the matrix is empty (no knowledge).** In the two-relay diagram B has O as an exclusive direct neighbour and keeps its copy, whatever it heard. The residual risk is a link the matrix does not know (stale or asymmetric: B hears O's text but O never produced a row, or `--nbrsym` assumes a link that does not hold). That is why stage 2 stays gated on field data and simulation, not only on the veto.

## 4. Options

All options send 0 additional bytes and change no frame field.

### Option A: cancel on the first heard copy with the same id

- **Mechanism:** in `handleACK()`, on a duplicate id, release the queued `rx_ack_fwd` slot with that id (same three writes as the existing cancel: status stays `DONE`, `retryCount = 0`, `len = 0`, `src/lora_functions.cpp:1465-1467`).
- **Saves:** up to `n - 1` copies per ACK; the maximum of the family.
- **Failure mode:** hidden node (section 3.1) at probability up to 50 % per text in the two-relay topology, final for the originator; and cancel on the gateway's own repeat (hop value larger), which would turn off relays whenever the repeat comes first. Needs a slot-kind guard so the gateway's own pair is never touched.
- **Blast radius:** `src/lora_functions.cpp` (`handleACK`, one scan), `src/txring_functions.h` (new kind constant), `src/ack_rx_core.h` (verdict flag), tests `test/test_ack_rx_core`.
- **Verdict:** rejected; the failure is a design property, not a tuning question.

### Option B: cancel only on a copy that is ahead (fewer remaining hops than ours)

- **Mechanism:** as A, but the heard copy must have `hop_heard < hop_queued`.
- **Saves:** little (a node that already relayed a sibling's copy fires about when ours does).
- **Failure mode:** an ahead copy comes from a node that took more hops and may serve other nodes than we do (section 3.2). It is not evidence of coverage. The first draft kept B as "the ahead rule inside C"; that was wrong.
- **Verdict:** rejected. Ahead copies are counted and logged only, never used.

### Option C: counted suppression of equal-hop copies with the E_self veto (recommended direction, redesigned)

- **Mechanism:** each queued `rx_ack_fwd` slot gets a counter. A heard copy of the same id increments it only if `hop_heard == hop_queued` (sibling with the same upstream view). Ahead copies (`<`) and upstream copies (`>`, the gateway repeat) never count; they are only logged. When the counter reaches `k` **and** the veto allows it, the slot is released. The veto: never cancel when E_self (`nbrExclusiveDirect()`) is non-empty, nor when it returns -1 (nothing heard directly yet) or the matrix is empty. `k = 2` initially (the fork's HEY uses `TRICKLE_K 2`, `src/configuration_global.h:542`; here the counter is per ACK instead of per interval, and the interval is the queue wait).
- **Replaces:** the first draft's "last-hop guard" with a recent-id table fed from the text receive path. E_self needs no new table and no change in the text path.
- **Slot guard:** only slots written by the `rx_ack_fwd` path get the new kind (for example `RING_KIND_ACKFWD = 0x02`, no clash with `RING_KIND_RELAY` 0x01 and `RING_KIND_COUNTED` 0x80, `src/txring_functions.h:52-54`). The gateway's own pair keeps kind 0 and is never cancelled. `ringSource` cannot tell them apart (every `rx_*` label maps to `'r'`, `src/setlog_lines.h:176`). Every reader of `ringKind` compares against `RING_KIND_RELAY` after masking (`src/lora_functions.cpp:1381`, `:4106`, `src/txring_functions.cpp:383`), so a new kind does not change CSMA or the neighbour cancel; a test pins that.
- **Saves:** nothing in a two-relay cell (a lone sibling copy does not reach `k = 2`), and nothing at a relay that is the sole provider for a neighbour (veto). Savings remain in cells with three or more mutually hearing relays whose neighbourhoods overlap (copies sent drop from `n` to about `k`; design target, not measured). The veto shrinks the saving further, which is why stage 1 counts "would cancel" before and after the veto.
- **Failure mode:** (1) loss diversity: the originator's miss rate rises from `0.25^n` to about `0.25^2` at the measured bench loss (section 2); (2) an unknown or asymmetric link that E_self cannot see (section 3.4). Both are measurable only against a baseline, not eliminated.
- **On-air cost:** 0 bytes. RAM: `uint8_t ackHeard[MAX_RING]` for the equal count and the same for the ahead count (20 bytes each on boards with `MAX_RING 20`, 10 on the smallest, `src/configuration_global.h:341`, `:355`, `:364`, `:381`).
- **Count-only mode (stage 1):** same decision, no release. Counters and log lines modelled on `--nbrrelay count` (`stat_nbr_cancel_possible`, `src/lora_functions.cpp:1475`, `src/command_functions.cpp:695-697`). Needs no new setting (section 5).
- **Host-testable:** yes: pure decision function (like `ackRxDecide()`, `src/ack_rx_core.h`) plus a multi-node simulator (section 5).
- **Blast radius, stage 1:** `src/ack_rx_core.h` (verdict: classify duplicate by hop value), new pure header (for example `src/ack_cancel.h`: classification, counter rule, veto), `src/lora_functions.cpp` (`handleACK`: pass kind at `:673`, scan on duplicate; heard/ACK outcome counters at the own-status writes `:656` and `:1777`), `src/txring_functions.h` (kind constant), `src/loop_functions.cpp` and `src/loop_functions_extern.h` (counters), `src/command_functions.cpp` (counter output next to the `stat_nbr_*` line, about `:8594`), tests `test/test_ack_rx_core`, new `test/test_ack_cancel`, `docs/test-suite-inventory.md` via `tools/suite_map.py --write`.
- **Blast radius, stage 2 (additional):** a persisted switch. This touches `src/command_functions.cpp` (command row), `docs/settings-registers.md`, and, if the switch lives in `node_sset4`, `src/prod_lock.h` (`PRODLOCK_SSET4_*` masks, `:48-50`, `:184`), `docs/production-locked-settings.md` and `test/test_prod_lock/test_main.cpp` (the expected `node_sset4` values at `:34`, `:101`, `:132`, `:150`). See open question 2 for the register choice.

### Option D: keep as is, tune only the hold

- **Mechanism:** nothing new. ACK-AGE-01 already cut the tail (`CSMA_AGE_STAGE1_ACK_MS` 6 s). Further tuning is a constant (shorter age floor, or none).
- **Saves:** no copies; it only lowers delay.
- **Failure mode:** none new. Redundant copies stay; the channel keeps carrying them.
- **Host-testable:** yes, `test_csma_timing`.
- **Blast radius:** `src/configuration_global.h` only.
- **Verdict:** the zero-risk baseline; the right answer if stage 1 shows that redundancy is rare or that the veto removes most of the saving.

### Option E: bound the number of ACK ids forwarded per acked text (deferred, count first)

A group text that several gateways hear on LoRa produces one ACK pair per gateway, each with its own id from the gateway's uptime in ms (`src/lora_functions.cpp:2284-2285`, `:2346`, `:561-565`). Gateways forward each other's ACKs (`checkServerRx`, `src/dedup_functions.cpp:69-74`), and the originator matches on bytes 6-9 only (the acked id). So with `g` gateways and `n` relays one text can cause up to `g x n` relay copies, not `n`. The one recorded case: 4 ACK ids for one group text at DK5EN-98, queued 3.4 s apart, sent 8.4 to 13.6 s after reception (`docs/ackage-auswertung-20261115.md`, "Das Bündel um 22:53").

- **Mechanism:** a relay forwards at most `m` distinct ACK ids per acked id (bytes 6-9), keyed on a small table (4-byte acked id and a count; 20 entries about 100 bytes, A).
- **Saves (C, from the one case):** `m = 1` would have avoided 3 of 4 sends at that node, 3 x 0.313 s = 0.94 s of airtime, and the queueing of ACKs behind each other (the wait of the last ACK of 13.6 s). With `g` gateways and `n` relays in a cell: `(g - m) x n x 0.313 s` per text. One case is not a rate.
- **Costs:** loses gateway attribution when `m` is below `g` (`docs/ack-wer-hat-quittiert.md`: the originator learns which gateways acked); removes the same loss diversity as in section 2 (`m = 2` keeps two ids); needs the new table in the ACK path; a different id is a different frame, so it needs no hop classifier but is also not covered by the E_self veto question (which relay serves which node is the same problem).
- **Decision:** not rejected, not specified. Stage 1 counts distinct ACK ids per acked id (a cheap counter in the same duplicate path) so the share of texts with `m > 1` and their `g` become known. Then open `ACK-CANCEL-02` or drop it.

### Comparison

| Option | Saves                        | Main failure                        | Needs               | Risk to originator         |
| ------ | ---------------------------- | ----------------------------------- | ------------------- | -------------------------- |
| A      | most                         | hidden node, gateway repeat cancels | slot kind           | high, final                |
| B      | least                        | ahead copy serves other nodes       | slot kind           | medium, not evidence       |
| C      | in overlapping cells, n >= 3 | loss diversity, unknown link        | kind, count, E_self | low-medium, measured first |
| D      | nothing (delay only)         | none new                            | nothing             | none                       |
| E      | per gateway beyond `m`       | attribution, diversity              | id table            | low, attribution lost      |

## 5. Recommendation: stage 1 count-only, stage 2 only after a redesign and field data

**Stage 1 (ship on `fork-dev`):** option C in count-only mode. The decision runs, nothing is released. It records:

- duplicates of a queued `rx_ack_fwd` by class: equal, ahead, upstream (gateway repeat);
- "would cancel" (equal count reached `k`), and of those how many the veto (E_self non-empty or matrix empty) would have blocked;
- distinct ACK ids per acked id (option E);
- at originators, the outcome of own gateway-acked texts: ended "heard" (0x01, repeats stopped) versus ended "ACK" (0x02). This is the cost-side counter; without it count-only data prices only the saving.

No new setting is needed for stage 1: counting is inert, runs wherever `bNBRRELAY` is on (every non-INSTRUMENT build, `src/prod_lock.h:49`; INSTRUMENT builds after `--nbrrelay count`) and the counters are RAM-only. Any step on the production gateway DK5EN-98 (flashing it with the count-only build, reading its counters) needs the operator's explicit OK on each occasion; so does using it as the third copy in a bench test. Field stage 1 runs on other production-side nodes first.

**Stage 2 (active cancel) is not approved.** It needs: the redesign above implemented as a simulation first; the stage 1 field data; a persisted switch (open question 2); the operator's explicit decision. If stage 1 shows that a queued ACK is rarely heard twice at equal hop, or the veto blocks most would-cancels, close the item as "won't implement" and keep option D.

### Acceptance criteria

1. **Zero bytes:** in the simulator every transmitted frame is byte-identical to the baseline frame for the same input; only the set of transmissions differs.
2. **Count-only is inert:** with count-only active, the ring trace (writes, releases, send order) is identical to the baseline for every simulated and replayed scenario, and the new slot kind changes no CSMA hold (differential test against `test_csma_timing` inputs).
3. **Never cancel:** the gateway's own pair copies; a slot that is not `DONE` (including `INFLIGHT` and `EXT_PENDING`); a slot whose id differs; a count below `k`; any copy with `hop_heard != hop_queued` (ahead and upstream never count); any decision with E_self non-empty or the matrix empty.
4. **Cancel only with the same lock discipline as the existing neighbour cancel:** the slot is re-checked under the ring lock on RAK4630 before the three writes (`src/lora_functions.cpp:1439-1483` is the pattern).
5. **Delivery is stated as a delta against baseline at a stated loss rate, not as "100 %":** the simulator runs every topology at per-copy loss `p = 0` and at `p = 0.25` (the bench figure), once for today and once for the policy, and reports the originator's ACK rate for both and their difference in percentage points. At `p = 0` the difference must be 0 in every topology, the two-relay cell and the section 3.2 counter-example included. At `p = 0.25` the difference is reported per topology (expected about 4.7 points for a fully overlapping cell with `n = 3`, section 2); the acceptable value is set by the operator (open question 1). The mean number of relay copies for fully overlapping cells with `n >= 3` is reported next to it (target at most `k + 1`, assumption).
6. **Hidden-node topologies** are part of the test set: the section 3.1 diagram, the section 3.2 counter-example, a chain with a branch at each hop, the gateway-repeat race. The expected rates (with and without the E_self veto) are written into a golden file; the test fails on any change. It documents the risk; it does not prove it small.
7. **Stage 2 gate (field), stated at the originator:** over a window of the operator's choosing, the share of own gateway-acked texts that end "heard" instead of "ACK" with the policy on is not higher than in the baseline window for the same stations by more than the threshold of open question 1. The stage 1 would-cancel rate (after the veto) must be high enough to matter.

Sample size for that gate (C, normal approximation): at about 20 events per day per node (RCA "Zahlen aus dem Log"), a would-cancel share near 30 % is known to about 10 points after one day at one node and to about 9 points (95 %) after about 100 events, five days at one node. A rare outcome such as 2 % known to 1 point needs about 780 events: about 40 node-days, so 20 days on two nodes. A percentage threshold on the saving side therefore takes weeks, and the originator-side comparison needs the same order of volume (about 100 own texts per arm to see a difference of 10 points). Stage 2 is a weeks-long field decision, not a bench decision.

### Test plan

1. **Host unit:** new `test/test_ack_cancel` for the decision function (table of hop relations: equal, ahead, upstream, id mismatch, kind mismatch, count 0..k, `DONE` vs other status, E_self empty / non-empty / -1, matrix empty); extend `test/test_ack_rx_core` so the differential test pins that the existing verdict fields are unchanged; a test that the new kind leaves every `ringKind` reader unchanged.
2. **Host simulator:** a small discrete-event model in the same suite: nodes with an adjacency matrix (who hears whom), the real hold arithmetic (`csmaTimeoutPrio`, `src/csma_timing.h`, including the hold restart on every received frame), a per-copy loss probability, the gateway's two copies, an own-status model at the originator (heard stops the repeats), and the proposed decision. Topologies: the cell with `n` = 2..6 fully overlapping; the section 3.1 diagram; the section 3.2 counter-example; a chain with a branch at each hop; the gateway-repeat race. For each, 1000 seeded runs at `p = 0` and `p = 0.25`, report delivery rate to the originator, its delta against today, and mean copies, for options A, B (and the first-draft "equal or ahead" rule, to reproduce the section 3.2 loss), C and today. The simulator tests the policy against an assumed radio, not the radio.
3. **Replay (optional):** feed a recorded `all.log` ACK sequence through the decision function (pattern of `test/test_ack_replay`) to count would-cancels on real traffic; the soak logs live in the scratchpad, not in the repository (RCA, last section), so this needs a log copied into `test/` fixtures first.
4. **Bench, own nodes only, count-only first:** extend `tools/bench/gwack_bench.py` with a phase for `ackcancel`. The script allows groups `9` and `9999` (`tools/bench/gwack_bench.py:44`); the new phase pins group 9999 and refuses `9`. Bench nodes DK5EN-1, -14, -90, -92 only (`tools/bench/fleet.json`, four nodes); never DK5EN-98. Direct messages to an own node, never broadcast, TX power at most 2 dBm, `tools/bench/identity_guard.py` first, `lsof` on the port first. Needs INSTRUMENT builds. What four nodes can and cannot show:
   - **Equal-hop duplicate counting** (the count-only data path): needs a gateway, two relays and a sender, so three or four nodes; the second gateway copy and a relay's forward make the duplicates. This works on the bench.
   - **k = 2 firing** needs three equal-hop copies heard by one relay (gateway plus two relays, or the gateway's two copies plus one relay); four own nodes can reach that only with one of them as gateway on the mock server. If the bench cannot give three, the active path is exercised in the simulator, not on the air; it must not use DK5EN-98 as a third copy without the operator's explicit OK on that occasion.
   - **A hidden node cannot be made with `--airgap`:** `--airgap` is all-or-nothing in time for one node (deaf and mute, `docs/bench-airgap.md:7-10`), it cannot make a node hear B and not A at the same moment. A spatially hidden originator needs attenuators or physical separation (open question 4). Otherwise the hidden-node case is declared host-only (simulator, acceptance 5 and 6), and stage 2 rests on field data.
5. **Field:** stage 1 count-only on two or more production-side nodes, not DK5EN-98 unless the operator gives an explicit OK for that occasion.

### What stays unproven without a field test

- The real hidden-node rate: how often a relay's only path to the originator or next hop is the relay whose ACK would be cancelled, and how often E_self fails to see it (stale or asymmetric link). The simulator uses assumed topologies; the bench has all nodes in range of each other.
- The rate at which a queued ACK is heard twice at equal hop in the field (one data point exists, n = 1, for any hop).
- The field loss rate per copy (the 25 % is a bench figure); it sets the size of the diversity loss.
- Whether `k = 2` is the right threshold; whether SNR of the heard copy should enter the rule (a strong copy suggests overlapping coverage, an unproven assumption).
- Behaviour on nRF52 (same code path, different RX/TX timing and CAD handling, RCA "Plattformen"); whether relays on other firmware versions decrement the hop byte the same way.
- Effect on channel utilisation at a loaded cell: the benefit is expected there, the only soak at load was before ACK-AGE-01.

## 6. Out of scope, seen on the way

- **Multi-id ACK bundles** are now option E above (count first). Whether to open `ACK-CANCEL-02` for a bound on ids per acked text depends on the stage 1 counts.
- **Stale line numbers:** `docs/BACKLOG.md` (ACK-CANCEL-01 and ACK-AGE-01 rows) and the RCA cite `src/lora_functions.cpp:1437` and `:1375`; on the current tree the checks are at `:1443` and `:1381`.
- **Stale statement:** `docs/tx-pool-dedup-concept-20261021.md` section 3.1 says the second gateway ACK copy has a fresh id; since GWACK-01 both copies carry one id (`src/gw_ack_frame.h:58`).
- **Stale row:** `docs/settings-registers.md:230` calls `0x4000` of `node_sset4` the last free bit; `src/board_led.h:69` already uses it (`BOARD_LED_STEADY_BIT`).

## 7. Review 2026-12-02

An adversarial review gave: approve with changes for count-only; stage 2 not approvable until findings 1-4 are fixed. Each finding was checked against the tree before the text changed. None was disputed; one carries a qualification.

| #   | Finding                                              | Result                                                                                                                                                                                                                                                                                                                             |
| --- | ---------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1   | Cost model: own text stops on any heard echo         | Applied. Verified: gateway 0x41 only for group, `*`, `WLNK-1`, `APRS2SOTA` (`:2338`); heard echo sets 0x01 (`:1774-1778`) and stops the repeats (`:3502-3516`, release `:1186-1197`); no 0x41 for an own PN (`src/pn_retry.h:145-177`). Section 2 and key facts rewritten; break-even replaced by the originator-side outcome gate |
| 2   | "Ahead" copies fire k = 2 in a two-relay cell        | Applied (section 3.2, option C, acceptance 3). Verified: hold restart on every received frame (`:1048-1049`), our queued hop is received minus 1 (`:671`). The 20 % is the reviewer's estimate; own reasoning gives up to about 50 % without loss; the simulator settles it. Option B rejected                                     |
| 3   | Suppression removes diversity against per-copy loss  | Applied (section 2, acceptance 5): `0.25^n` against about `0.25^2`; criterion now a delta against baseline at `p = 0` and `p = 0.25`                                                                                                                                                                                               |
| 4   | Simpler guard: E_self veto                           | Applied. `nbrExclusiveDirect()` at `src/nbr_matrix.h:842-847`; existing sole-provider veto `:1386-1388`, rule `:2628-2630`. Replaces the recent-id table; residual risk (stale or asymmetric links) stated in 3.4                                                                                                                  |
| 5   | Bench cannot make k = 2 or a hidden node             | Applied (test plan 4): four nodes in `tools/bench/fleet.json`; `--airgap` is all-or-nothing in time (`docs/bench-airgap.md:7-10`); attenuators or declare hidden-node host-only; DK5EN-98 only with explicit OK                                                                                                                    |
| 6   | Production forces `--nbrrelay on`; no free sset4 bit | Applied. `src/prod_lock.h:49`, `:184`, `src/esp32/esp32_flash.cpp:265` verified; open question 6 removed (answered). Qualification: not only `0x0100`/`0x0200` are gone, `0x4000` is taken too (`src/board_led.h:69`) while `docs/settings-registers.md:230` still calls it free (section 6). Blast radius extended                |
| 7   | Multi-id ACK bundles                                 | Applied as option E with a quantification (`(g - m) x n x 0.313 s` per text; the one recorded case 3 of 4 sends, 0.94 s); stage 1 counts distinct ids per acked id                                                                                                                                                                 |
| 8   | Count-only volume; DK5EN-98 needs OK                 | Applied: sample-size arithmetic in section 5; explicit OK stated in sections 5 and the test plan                                                                                                                                                                                                                                   |
| 9   | "Ahead" means more hops, not nearer                  | Applied (1.3, 3.2)                                                                                                                                                                                                                                                                                                                 |
| 10  | `gwack_bench.py:44` allows group `9`                 | Applied: the new phase pins 9999 (`tools/bench/gwack_bench.py:44` verified: `ALLOWED_GROUPS = ("9", "9999")`)                                                                                                                                                                                                                      |
| -   | Line ref `command_functions.cpp:694-696`             | Corrected to `:695-697` (verified: `--nbrrelay off`, `count`, `on` rows)                                                                                                                                                                                                                                                           |

## 8. Open questions for the operator

1. **How much loss of gateway confirmations is acceptable for how much saving?** The saving is at most 6.3 s of airtime per day at the production gateway (section 2); the price is a permanent missing gateway tick for some own texts (about 4.7 points in a fully overlapping three-relay cell at the bench loss rate, more in hidden-node cells). Give the threshold for the stage 2 gate as a limit on the increase of the "heard instead of ACK" share (for example "at most 2 points") and as a minimum would-cancel share after the veto (for example "at least 30 %").
2. **Where does a persisted stage 2 switch live?** `node_sset4` has no free bit (`0x0100`/`0x0200` retired and cleared on load, `src/prod_lock.h:48`; `0x4000` taken by the board LED, `src/board_led.h:69`; `0x8000` planned and cleared by `--setlog off`); `node_sset3` is full (`src/applink.h:29-35`); `node_sset2` carries AppLink; and a three-state `off|count|on` needs two bits. Options: (a) no switch for stage 1 (recommended, counting is inert); for stage 2 ride on the existing `--nbrrelay on`, which production forces on at boot, so a release would switch it on everywhere with no staged rollout; (b) one bit in another register after a free-bit audit (bits above 15 do not survive the config import); (c) an ESP32 NVS key, which leaves nRF52 without a switch unless it gets its own storage path (not checked here). Recommendation: decide only when stage 2 is on the table.
3. **Start with `k = 2`, or be more careful with `k = 3`?** Larger `k` saves less and keeps more diversity (miss rate about `0.25^3`). Decide after the stage 1 equal-hop counts.
4. **Can the bench make a real hidden node (attenuators, shielding, physical separation), or is the hidden-node case declared host-only?** Four nodes and `--airgap` cannot do it (test plan 4). Without it stage 2 rests on the simulator and the field.
5. **Which bench node may act as gateway for the binary ACK test (mock server), and is a third copy source needed?** DK5EN-98 stays excluded unless you give an explicit OK on the occasion.
6. **Is option E (bound on ACK ids per acked text) a separate item you want opened now, or only after the stage 1 counts?** Recommendation: after.
