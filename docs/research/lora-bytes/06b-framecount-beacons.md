# LORA-BYTES-01 / 06b: frame count, node beacons (POS and HEY)

Campaign [LORA-BYTES-01](../../campaign-lora-bytes-01-20261129.md), wave 4a. Follow-up to
[05 section 4](05-experiment.md). Research only, no firmware change. Code
`tools/lora_corpus/framecount/{beacons,run_beacons}.py`, about 43 s for the whole corpus: from
`tools/` run `python3 -m lora_corpus.framecount.run_beacons` (not with `-I`, which drops the
working directory from the import path), or from the repository root
`python3 -I tools/lora_corpus/framecount/run_beacons.py`. Aggregate output
`tools/lora_corpus/out/framecount_beacons.json`, tests `tools/tests/test_lora_framecount_beacons.py`.
Radio profile EU8 (SF11, BW 250 kHz, CR 4/6, preamble 8); airtime is symbol-rounded and counted on
the 613,495 heard events of 05, with the same baseline as 06a (MC5/MC4 0.5274, transition 1.5274).

## 1. Bottom line

- **HEY relay copies are the big lever, POS repeats a small one.** 94.7% of heard HEY frames
  (94.0% of the distinct HEY paths, so not a multi-stream artefact) are relay copies. As modelled,
  letting a HEY travel at most 1 relay saves 30.5% of heard MC4 airtime (27.1% of MC5) and takes
  the transition load from 1.53 to 1.08 of today's MC4 airtime when MC4 and MC5 both follow the
  rule (1.38 if only MC5 does). **These relay-cap figures are upper bounds** (section 6): the
  firmware's trickle counts relay copies, so a capped mesh suppresses fewer own HEYs; if the
  original HEYs doubled, the transition would be about 1.16 (both) and 1.42 (MC5 only).
  Suppressing POS beacons that repeat the previous payload, with a 60 minute heartbeat, saves
  6.3% (MC4) and 6.2% (MC5); ignoring sensor changes at an unchanged position, 14.9% and 14.4%.
- **Two gains, kept apart.** The encoding gain is MC5 over MC4 (0.5274 today). The frame-count
  gain is the transition load against today's MC4 airtime. A frame-count lever applied to both
  formats leaves the MC5/MC4 ratio at 0.53 to 0.55 (the HEY relay rule even raises it: MC4 relay
  copies are long, 18 B per hop against 4.7 B), so it is not credited to the MC5 encoding
  criterion of [00](00-problem-goal-criteria.md) (MC5 at most 40% of MC4); it counts only against
  the transition criterion (at most 1.4).
- **The result describes channel load at the capture sites.** Only 0.166 direct paths per HEY
  means most original HEYs are out of earshot of the capture nodes and arrive as relay copies.

## 2. Key facts (measured on the corpus unless marked)

| Fact                                                                  | Value                                          | JSON key                                 |
| --------------------------------------------------------------------- | ---------------------------------------------- | ---------------------------------------- |
| POS / HEY share of heard MC4 airtime                                  | 35.6% / 35.7%                                  | `meta.heard_mc4_airtime_share`           |
| Baseline MC5/MC4 (V6 reweighted), transition                          | 0.5274, 1.5274                                 | `meta.mc5_over_mc4_v6`                   |
| POS, share of heard events that are relay copies (events / airtime)   | 91.9% / 92.5%                                  | `pos.measured.originals_vs_relay_copies` |
| HEY, share of heard events that are relay copies (events / airtime)   | 94.7% / 97.2%                                  | `hey.measured.originals_vs_relay_copies` |
| HEY, share of distinct paths that carry a relay                       | 94.0%                                          | `relay_path_share`                       |
| Heard copies of one message (mean, median, p90): POS / HEY            | 3.18, 2, 8 / 3.68, 2, 8                        | same                                     |
| POS beacon identical to the sender's previous one: payload / position | 38.0% / 86.5% (05a: 33.2% / 87.3%, file order) | `pos.measured.repeats`                   |
| POS messages from fixed senders (all positions within 100 m)          | 80.6% of messages, 79.1% of POS airtime        | `pos.measured.repeats`                   |

Same position but different payload is 49.6% of consecutive POS pairs, and it is sensor and
housekeeping data: of those pairs, temperature differs in 40.6%, humidity 38.6%, pressure 33.9%,
battery 28.9%, neighbour count 25.5%, altitude 17.2%; battery alone 20.9%, neighbour count alone
11.6%, altitude alone 9.3% (`pos.measured.changes_at_identical_position`).

Beacon messages: POS 49,357 from 570 senders, HEY 62,100 from 704 (`meta`). The V5 mean airtime of
the heard POS and HEY events equals 05a (671.7 and 426.8 ms, `v5_check_against_05a`).

### How originals are separated from relay copies

- A **message** is one original transmission: the key (sender, message id, frame type) with all
  copies within 600 s (a longer gap is a counter wrap or a reboot and starts a new message).
  Every copy heard by any of the 70 capture streams, direct or relayed, is attached to it.
- An **original** is a copy heard with no relay in its path; a **relay copy** has at least one.
  The number of distinct paths of a message is a lower bound for the transmissions it caused
  (each distinct path ends at a different transmitter).
- A policy decides per **message** and removes all its copies, so savings carry the fan-out the
  corpus shows. Heard events count a transmission once per capture stream that heard it; section
  6 cross-checks with **distinct transmissions** (each path once) and **sent frames** (own TX).

## 3. Lever 1: POS beacons

### Method

Per sender, the messages in time order. A beacon is dropped when it matches the last beacon that
was sent and less than the heartbeat has passed (10% tolerance for timing jitter, so a 30 minute
node under a 30 minute heartbeat loses nothing). Policies (modelled on observed sequences):

- **A** identical payload suppressed; **D** identical position and only battery, neighbour
  count or altitude differ; **B** identical position (every telemetry change ignored); **B25**
  position within 25 m.
- **Stretch when stationary** is B with the heartbeat as the new stationary interval.
- **C still here**: no frame is removed; a beacon that matches the last full one goes out as a
  short form (position and symbols, no comment, no tail), with a full refresh after 60 or 120
  minutes. Short form MC4: the logged frame with the payload cut to the 19 B head; MC5: V5 encoding of that frame.

MC5 airtime is V5 scaled to V6 with the POS ratio 0.956 (05a). "MC5 only" leaves MC4 beacons
untouched; "both" applies the policy to the MC4 frame and its MC5 twin.

### Result

Shares of the heard total. Frames: all heard frames. Transmissions: original POS transmissions
dropped, as share of POS messages.

| Policy                                  |  Transm. dropped | Frames saved | MC4 air saved | MC5 air saved | MC5/MC4 MC5 only | Transition MC5 only | MC5/MC4 both | Transition both |
| --------------------------------------- | ---------------: | -----------: | ------------: | ------------: | ---------------: | ------------------: | -----------: | --------------: |
| A identical payload, heartbeat 60       |            19.9% |         4.7% |          6.3% |          6.2% |            0.495 |               1.495 |        0.528 |           1.431 |
| A identical payload, heartbeat 120      |            26.7% |         6.4% |          8.5% |          8.4% |            0.483 |               1.483 |        0.528 |           1.398 |
| D housekeeping ignored, heartbeat 60    |            28.7% |         6.7% |          8.8% |          8.6% |            0.482 |               1.482 |        0.528 |           1.394 |
| D housekeeping ignored, heartbeat 120   |            40.0% |         9.6% |         12.5% |         12.3% |            0.463 |               1.463 |        0.529 |           1.338 |
| B identical position, heartbeat 60      |            39.5% |        10.6% |         14.9% |         14.4% |            0.452 |               1.452 |        0.531 |           1.302 |
| B identical position, heartbeat 120     |            56.3% |        15.5% |         21.9% |         21.0% |            0.417 |               1.417 |        0.533 |           1.198 |
| C short form, same position, refresh 60 | 0% (39.5% short) |           0% |          6.6% |          5.8% |            0.497 |               1.497 |        0.532 |           1.431 |

JSON: `pos.policies.<name>`. Not shown: A at 30 minutes saves 3.0% (MC4) and A at 15 only 1.9% (only
senders faster than 15 min gain); B25 (within 25 m) at 60 minutes 15.7% and 15.1%; C with identical
payload and refresh 60 minutes 2.5% and 2.4%. Baseline: MC5/MC4 0.5274, transition 1.5274.

- **The saving is bounded by who beacons how often.** 70% of POS airtime is from nodes on the 30
  minute rate: a 30 minute heartbeat removes nothing from them, 60 minutes every second beacon,
  120 minutes three of four.
- **The short form is a poor deal.** One short frame saves 42.7% of a POS frame's airtime in MC4
  and 38.8% in MC5 (`pos.measured.short_form_airtime_saved_per_beacon`), and keeps the frame
  count. Short forms for 39.5% of the beacons yield 6.6% (MC4) and 5.8% (MC5), against 14.9% and
  14.4% for dropping the same beacons.
- **Effect on the ratios.** MC5 only: ratio 0.42 to 0.50, transition 1.42 to 1.50, none reaches
  1.4. Both: the ratio stays at 0.528 to 0.533 (both frames shrink alike) and the transition falls
  to 1.30 (B, 60 min) or 1.34 (D, 120 min); against the reduced MC4 it stays 1.53.

### What is lost

- **Policy A loses no content.** Unchanged payloads carry nothing new; what goes is the
  cadence: a receiver sees the sender up to the heartbeat later than today.
- **B and B25 lose telemetry freshness** (temperature, humidity, pressure, battery, altitude
  changes) up to the heartbeat; D loses only battery, neighbour count and altitude steps. Nodes
  that push sensor values (EXTUDP telemetry, `src/extudp_functions.cpp:470-480`) send a changed
  payload and are not touched by A.
- **Each dropped POS drops about 3.2 heard copies**; links that only POS paths show are seen less
  often (not quantified).
- **The short form has a receiver problem.** `initAPRSPOS()` starts every field at 0 and each
  `/X=` block overwrites only what is present (`src/aprs_functions.cpp:511-533`, `:550-575`): an
  MC4 receiver shows battery 0 and altitude 0 for a head-only beacon, and the corpus has none
  (`pos.measured.repeats.head_only_share_of_messages` 0.0%). In MC5 the presence bitmap makes the
  absence explicit, but the gateway, which turns MC5 into the MC4 JSON (Q9), would have to
  remember the last full beacon.
- **Server and web consumers:** how long a silent sender stays on the map, and what a missing
  beacon does there, is not in this repository. Open question, section 7.

### MC4 applicability

A, B, B25, D are **sender logic only**: no frame or receiver change, every updated MC4 node
benefits at once. During the transition the node drops the MC4 beacon and its MC5 twin together
(the "both" column): MC4 saves 6 to 22% of the heard total, MC5 the same share. The short form
needs a new MC4 frame variety and receiver handling; not recommended for MC4.

### Firmware touch points (current tree)

| Behaviour                                                         | Where                                                                                                                                       |
| ----------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------- |
| Default interval 30 min; `--postime` 0 = default, 300 s to 24 h   | `src/configuration_global.h:308`; `src/esp32/esp32_main.cpp:1991-1994`; `src/command_functions.cpp:1501-1515`; `src/prod_lock.h:35-36`      |
| Beacon due, 60 s spacing, `sendPosition()` call                   | `src/posinfo_timer.h:11-14`; `src/esp32/esp32_main.cpp:5237-5283`, `src/nrf52/nrf52_main.cpp:2319-2368`; `src/beacon_rate.h` (60 s minimum) |
| Stationary or TRACK off: interval is 30 min already               | `src/loop_functions.cpp:6893-6898` (TRACK off), `:6942-6955` (speed under 1 m/s, under 100 m), `:6962-6972` (WiFi, ESP32)                   |
| Moving, TRACK on: 10 to 20 s, one-shots by distance and turn      | `src/loop_functions.cpp:6979-6991`, `:6998-7027`                                                                                            |
| TRACK with fix goes to APRS, not to the mesh, except every 30 min | `src/loop_functions.cpp:5862-5866`, `:5889`, `:5897`                                                                                        |

Not a touch point yet: the firmware keeps the time of the last own beacon (`:5853`, `lastOwnPosTx`)
but not its payload or position, which a repeat policy needs. POS relays 2 hops
(`src/aprs_functions.cpp:139`). 70% of POS airtime is from nodes on the 30 minute rate and 79% from
fixed senders: the firmware already stretches stationary nodes to 30 minutes; the lever is a longer
stationary interval or content-aware repeats, not smart beaconing.

## 4. Lever 2: HEY beacons

### Method and measurement

- **Interval.** Per sender, the median gap between consecutive HEY messages: 55.5% of HEY airtime
  is from senders at 10 to 20 minutes (trickle maximum 15 min), 12% at 5 to 10, 7% at 2 to 5,
  13% at 20 to 40, 6% at 40 to 90, 4% above 90, 2% below 2 (`hey.measured.intervals`). Median of sender medians 1,818 s. 33%
  of gaps exceed 1.6 times the sender's median, from missed receptions and trickle suppression.
- **Longer interval (I).** One HEY per 30 or 60 minutes per sender (10% tolerance), "greedy" on
  the observed sequence. Greedy also thins the fast phase after a topology change (30 s
  doubling, `TRICKLE_IMIN_S`); the "fast phase kept" variant keeps every message that follows a gap under
  10 minutes and stretches only the long gaps, which is what a larger `TRICKLE_IMAX_S` does.
- **Relay rule (R).** A copy that went through more than N relays does not exist (hop budget N
  at the sender, or a relay that does not forward when the path already has N relays). The
  firmware default is 4 (`src/configuration_global.h:406`); the corpus has 0.9% of the heard HEY
  events (1.4% of their airtime) beyond 4. Corpus relay depth is a lower bound (section 6).
- **Fan-out.** Heard HEY events by relay count 0 to 4: 5.3%, 16.7%, 25.1%, 27.7%, 24.3%; by
  airtime 2.8%, 12.0%, 22.6%, 30.2%, 31.1% (copies grow per hop). Distinct paths per HEY
  (`distinct_paths_per_message_by_relay_count`): 0.166 direct, 0.522 / 0.728 / 0.73 / 0.605 at
  depth 1 to 4, that is 2.6 relay paths against 0.166 direct ones (2.77 per HEY, 94.0% with a
  relay): at least 2.6 relay transmissions per original that is heard at all. A stream that hears
  a HEY hears 2.22 copies of it. With 0.166 direct paths per HEY, most originals are out of
  earshot of the capture nodes: the figures describe channel load at the capture sites.

### Result

| Policy                             | Transm. dropped | Frames saved | MC4 air saved | MC5 air saved | MC5/MC4 MC5 only | Transition MC5 only | MC5/MC4 both | Transition both |
| ---------------------------------- | --------------: | -----------: | ------------: | ------------: | ---------------: | ------------------: | -----------: | --------------: |
| I 30 min, greedy                   |           50.7% |        18.8% |         17.8% |         16.7% |            0.440 |               1.440 |        0.535 |           1.261 |
| I 30 min, fast phase kept          |           23.2% |         8.9% |          8.6% |          8.0% |            0.485 |               1.485 |        0.531 |           1.400 |
| I 60 min, greedy                   |           65.0% |        24.4% |         23.2% |         21.7% |            0.413 |               1.413 |        0.538 |           1.181 |
| I 60 min, fast phase kept          |           37.3% |        14.4% |         13.8% |         12.9% |            0.460 |               1.460 |        0.533 |           1.322 |
| R at most 3 relays                 |               0 |         9.3% |         11.6% |          9.2% |            0.479 |               1.479 |        0.542 |           1.363 |
| R at most 2 relays                 |               0 |        19.6% |         22.4% |         19.1% |            0.427 |               1.427 |        0.550 |           1.203 |
| R at most 1 relay ("relayed once") |               0 |        28.9% |         30.5% |         27.1% |            0.384 |               1.384 |        0.553 |           1.080 |
| R no relay ("HEY not relayed")     |               0 |        35.1% |         34.7% |         31.8% |            0.360 |               1.360 |        0.551 |           1.012 |
| I 30 fast kept + R at most 2       |           23.2% |        23.9% |         25.7% |         22.5% |            0.409 |               1.409 |        0.549 |           1.152 |
| I 60 fast kept + R at most 1       |           37.3% |        32.1% |         32.5% |         29.5% |            0.372 |               1.372 |        0.551 |           1.047 |

JSON: `hey.policies.<name>`. Baseline 0.5274 and 1.5274. **Every R row ignores the trickle
feedback and is an upper bound** (section 6: if the original HEYs double, R at most 1 loses 5.3
points of MC4 airtime and R at most 3 would raise the load).

- **The relay rule dwarfs the interval.** 97% of HEY airtime is relay copies, and the long ones:
  the copies with 3 or 4 relays alone are 61% of HEY airtime. Stretching the interval to an hour
  (fast phase kept) saves about half as much as capping at 1 relay.
- **MC5 only, the relay rule alone reaches the 1.4 target on paper** (R at most 1: 1.384); no
  interval or POS policy does. With the trickle feedback bound of section 6 it is 1.42 at the
  ceiling, so the claim does not stand without the firmware fix. The 1.42 assumes a trickle that
  counts only capped MC5 HEYs; a dual-format node has one trickle, and if it still hears the uncapped
  MC4 relay copies there is no feedback (1.384 stands), while if it counts only capped frames its MC4
  originals double too (about +0.36). **Both**, R at most 3 already
  gets 1.363.
- **The ratio rises** (0.5274 to 0.55) because the removed MC4 copies are long (18 B per relay
  hop against 4.7 B in V5); the absolute load, not the ratio, is what falls.

### What is lost

- **Relay rule, sender coverage.** The senders a capture stream only hears through more than N
  relays vanish from its HEY neighbour view (`hey.measured.relay_limit_loss`):

  | N relays | (stream, sender) pairs lost | Senders lost | ... and never heard in other traffic | HEY links seen only deeper | ... and in no other traffic |
  | -------: | --------------------------: | -----------: | -----------------------------------: | -------------------------: | --------------------------: |
  |        0 |                       89.8% |        78.0% |                                19.0% |                     100.0% |                       29.9% |
  |        1 |                       65.7% |        49.6% |                                16.6% |                      18.3% |                        6.3% |
  |        2 |                       34.3% |        25.7% |                                13.5% |                       2.9% |                        1.0% |
  |        3 |                       13.6% |        10.2% |                                 5.5% |                       0.3% |                       0.03% |

  N = 2 keeps 97% of the HEY-visible links and loses 13.5% of the senders as far as any frame goes
  (the others stay visible through POS or text); N = 1 loses 17% of the senders and 18% of the
  links. Which of these a user or the server needs is a product decision.

- **Per-hop signal reports** (one appended per relay, `src/lora_functions.cpp:2587-2588`): multi-hop
  link quality is gone beyond N. **Direct neighbours are kept**: the neighbour matrix is fed from
  the last hop of every frame (`:1649-1655`).
- **Interval, gateway flag and report validity.** A node learns "sender is a gateway" from the
  HG HEY and lets it lapse after `NBR_GW_HOLD_MIN` = 45 min (`src/nbr_matrix.h:98`), three trickle
  maxima; reports count as fresh 60 min and valid 45 min (`:203`, `:211`). A larger
  `TRICKLE_IMAX_S` needs those windows scaled; the gateway rule "one HG per Imax"
  (`src/hey_policy.h:30-38`) follows it. Discovery stays fast with the fast phase kept: a topology
  change restarts the trickle at 30 s (`src/esp32/esp32_main.cpp:5319-5331`).
- **Server and web consumers** of HEY (gateways upload every HEY copy,
  `src/lora_functions.cpp:2435`): not in this repository, open question.

### MC4 applicability

Both levers work on MC4 frames, and HEY is where MC4 pays most: an MC4 relay copy grows 18.4 B and
164 ms per hop against 4.7 B and 38 ms in V5 (05a section 5.5).

- The **relay rule** can sit on the **relay side**, which also acts on HEYs of old senders: gateways
  already cap ':' and '!' by path length (`src/lora_functions.cpp:2407-2418`), the line for '@' is
  commented out (`:2420`). At the **sender** it is a separate HEY hop budget (HEY takes
  `max_hop_text`, `src/aprs_functions.cpp:140-141`), which only updated senders follow. A
  relay-side cap reads `msg_last_path_cnt` (commas of the received path plus 1,
  `src/aprs_functions.cpp:231`) and needs **every relay on a path updated**: one old relay in the
  chain keeps forwarding. With `--shortpath` (`bSHORTPATH`, default off, `src/lora_functions.cpp:2568-2573`)
  a relay rewrites the path to the source call and itself, so a node behind such a relay sees a path
  count of 2 at any depth and cannot cap on depth.
- The **interval** is sender side: `TRICKLE_IMAX_S` (`src/configuration_global.h:538`);
  `HEYINFO_INTERVAL` (`:309`) is defined but unused.
- MC4 and MC5 relays can follow different rules; that is the "MC5 only" column.

### Firmware touch points (current tree)

| Behaviour                                                                                              | Where                                                                                                                                                                                                                                                   |
| ------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Trickle: 30 s, doubling, 15 min maximum, suppress after 2 consistent HEYs; `sendHey()` is `R<n>;` only | `src/configuration_global.h:537-539`; `src/esp32/esp32_main.cpp:5312-5354`, `src/nrf52/nrf52_main.cpp:2396-2425`; `src/loop_functions.cpp:6286-6291`; `src/hey_policy.h:30-38`; count `src/lora_functions.cpp:1817`; `src/loop_functions.cpp:6305-6376` |
| HEY hop budget = `max_hop_text`, default 4                                                             | `src/aprs_functions.cpp:140-141`; `src/configuration_global.h:406`                                                                                                                                                                                      |
| Relay guard, hop decrement, path append, report append, fit check                                      | `src/lora_functions.cpp:2515`, `:2523`, `:2568-2586`, `:2587-2588`, `:2591`                                                                                                                                                                             |
| Opt-in neighbour-aware relay suppression (`--nbrrelay`), default off                                   | `src/loop_functions.cpp:396`; `src/lora_functions.cpp:2564`; `src/command_functions.cpp:693-694`                                                                                                                                                        |

## 5. Both levers together

Disjoint kinds, savings add (`combined.*`). Moderate: POS A at 60 + HEY 30 min fast phase kept +
R at most 2. Strong: POS B at 60 + HEY 60 min fast phase kept + R at most 1.

| Mix      | Frames saved | MC4 air saved | MC5 air saved | MC5 only: ratio / transition | Both: ratio / transition |
| -------- | -----------: | ------------: | ------------: | ---------------------------: | -----------------------: |
| Moderate |        28.6% |         32.0% |         28.7% |                0.376 / 1.376 |            0.552 / 1.056 |
| Strong   |        42.7% |         47.5% |         43.9% |                0.296 / 1.296 |            0.564 / 0.821 |

The strong mix puts MC4 and MC5 together at 82% of today's MC4 airtime, at the price of the
losses in sections 3 and 4. It is an upper bound: it assumes every node follows the rule and
carries the trickle caveat of section 6 (with doubled original HEYs the strong mix is about 0.91).

**Overlap with 06a.** The levers of 06a and 06b add only where the frame kinds are disjoint (ACK,
control text against POS, HEY). The 06a ideas that ride on the gateway HEY (time folded into it,
ACK piggyback) use frames that the relay cap and a longer HEY interval remove or thin, so they do
not add on top of these HEY levers.

## 6. Limits of the evidence

- **Heard events overweight what many streams hear.** Three weights for the same decisions
  (MC4 airtime saved, as share of the MC4 total of that population):

  | Policy                    | Heard events | Distinct transmissions | Sent by capture nodes |
  | ------------------------- | -----------: | ---------------------: | --------------------: |
  | POS A, heartbeat 60       |         6.3% |                   6.1% |                  4.5% |
  | POS B, heartbeat 60       |        14.9% |                  14.5% |                 13.6% |
  | HEY I 60, fast phase kept |        13.8% |                  15.3% |                 17.1% |
  | HEY R at most 1           |        30.5% |                  32.9% |                 36.8% |
  | Strong mix                |        47.5% |                  50.2% |                 53.4% |

  The weights agree to a few points; the capture nodes' own TX favour HEY (43.5% of their
  airtime). The MC5 total of distinct transmissions and of TX is not measured, so only the MC4
  side is cross-checked.

- **The corpus is what our receivers heard.** Transmissions nobody here heard are absent; coverage
  of the 70 streams is uneven (largest stream 20%, 02 section 2). Depth of relay copies depends on
  where the capture nodes stand.
- **Missed beacons.** 26% of POS gaps and 33% of HEY gaps exceed 1.6 times the sender's median.
  A missed beacon makes the sender look slower, so POS suppression is more likely under- than
  overestimated; the greedy HEY thinning is the opposite (it also thins gaps the node really
  had), hence the "fast phase kept" rows.
- **Modelled, not simulated, and the HEY relay cap is overestimated.** Policies run on observed
  sequences: full adoption by every node (a partial roll-out saves proportionally less, not
  measured), no feedback. The feedback has the wrong sign for the relay cap: the firmware counts
  every received HEY, relay copies included (`trickle_consistent_count`,
  `src/lora_functions.cpp:1815-1817`), and `heyShouldSuppress` (`src/hey_policy.h:30-38`, K = 2)
  suppresses the own HEY on that count. A cap at 1 relay removes 78% of the heard HEY events
  (28.9% of all frames, HEY is 37.0% of them), so nodes suppress less and send more original
  HEYs. Bound (`hey.trickle_feedback_bound`): the originals with at most 1 relay are 14.7% of the
  heard HEY airtime (5.3% of the MC4 airtime of all kinds, 3.2% in MC5 units). If the number of
  original HEYs doubled, a rough airtime-weighted ceiling (55% of HEY airtime is from senders already at the 10
  to 20 minute trickle maximum; senders at 40 minutes and more, 10% of HEY airtime, could rise more than twofold, about 1.9x weighted), R at most 1 saves 25.2% of MC4 (30.5% modelled) and 21.2% of MC5
  (27.1%), and the transition is 1.16 for both formats (1.08 modelled) and 1.42 for MC5 only (1.38
  modelled, above the 1.4 target; MC5-only assumption as in section 4). R at most 2 falls to 9.0% of MC4, R at most 3 would raise
  the load (11.6% saved against 24.1% added). Fix option: count only direct HEYs (no relay in the
  path) for the trickle; a **firmware dependency** of this lever, not measured here.
- **Corpus relay depth is a lower bound.** With `--shortpath` a relay writes `<source>,<self>`
  (`src/lora_functions.cpp:2568-2573`), so `Frame.relays` (`tools/lora_corpus/parse.py:132`, path
  length minus 1) reads 1 relay at any depth. The R savings are understated on that account
  (default is off; how many relays use it is not in the corpus). The same holds for the
  relay-side cap in section 4: `msg_last_path_cnt` cannot see the depth behind such a relay, and
  every relay on a path must carry the rule.
- **Firmware versions** are mixed over the 84 days and the corpus does not say which sent a frame.
- **MC5 side** is V5 scaled with 0.956 (POS) and 1.0 (HEY) from 05a; the short form uses the same
  factor. Four beacon events have no usable time (2 heard HEY, 1 sent HEY, 1 sent POS); they stay in
  the totals and are never dropped.
- **Server, app and web behaviour** (staleness limits, what a missing beacon does to the map) is
  outside this repository; nothing above assumes it.

## 7. Open questions for the operator

1. What do the server and the web map do with a node silent for 60 or 120 minutes (dim, hide,
   delete)? That sets the largest POS heartbeat.
2. Is a lost telemetry step acceptable (B), or only content-free repeats (A, D)?
3. Which HEY consumers need coverage beyond one or two relays (server topology, gateway flag,
   topology views)? That sets N.
4. Relay rule on the relay side (acts on old senders, needs a relay roll-out) or at the sender?
5. Is the trickle fix (count only direct HEYs) acceptable? Without it the relay cap saves much
   less than modelled, and a cap at 3 relays saves nothing.
