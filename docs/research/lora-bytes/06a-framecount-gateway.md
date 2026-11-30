# LORA-BYTES-01 / 06a: fewer frames on gateway and server traffic

Campaign [LORA-BYTES-01](../../campaign-lora-bytes-01-20261129.md), wave 4a. Follows
[05 experiment](05-experiment.md) section 4. Research only, no firmware change. Aggregate output:
`tools/lora_corpus/out/framecount_gateway.json` (key paths below are relative to it), code in
`tools/lora_corpus/framecount/{gateway,run_gateway}.py`, run with
`python3 -I tools/lora_corpus/framecount/run_gateway.py` from the repository root, or
`python3 -m lora_corpus.framecount.run_gateway` from `tools/` (without `-I`, which drops the
working directory from the import path; about 30 s).

## BLUF

**Time-sync beacons are the bigger target: 10.8% of heard MC4 airtime and 13.1% of heard MC5
airtime (V5), against 5.1% and 6.6% for gateway ACKs.** A typed MC5 time frame plus a 30 minute
beacon interval takes the transition ratio from 1.53 to 1.40 (1.47 if only MC5 gets the change).
Folding the time into gateway HEYs reaches 1.46 to 1.47 for MC5 only; its better "both" figure
(1.375 to 1.381) holds only after every MC4 receiver is updated, because dropping the MC4 beacons
strands MC4 nodes without a clock. ACK aggregation inside the 40 s retry timer (window 30 s or
less) takes the ratio only to 1.515, because acks are rare in the mix and 60 s windows (1.50) make
originators that heard no relay copy retransmit.

## Key facts

- Basis: heard events of the full corpus as in 05 (613,495 frames). MC4 total 555,493 s, MC5 (V6
  reweighted) 292,969 s, ratio 0.5274, transition 1.5274 (`meta.baseline_*`). All "share of total"
  figures use these two totals.
- Binary ACKs: 90,093 heard events, 28,230 s, **5.08%** of heard MC4 airtime
  (`ack.measured`). 98% of them come from six capture streams; five are overlapping captures of
  up to 26 hours (2026-10-31 to 11-01), where acks are **23 to 41%** of the heard airtime of the site. The one
  14 day capture with acks has 2.1%. The corpus-wide 5.1% is a property of those sites.
- An ack frame is heard 4.65 times (`events_per_ack_frame`): 70.6% of events are relay forwards,
  7.9% are the gateway's repeat copy, the rest the first copy (`ack.measured.event_structure`).
  A text is answered by 2.34 ack frames on average (several gateways, or one gateway with
  distinct ack ids), 59% of texts by two or more (`ack.suppression_only`). Acked ids sit on few originators: the top three have 85%.
- Time sync: 71,818 heard beacons, 11,354 distinct, from four server-side sources (three carry
  99.8%), 100% with firmware field 0 (server-originated). Each source sends every 606 s (p50),
  two sources interleave at 303 s; a capture hears 14.95 distinct beacons per active hour and
  each beacon 7.4 times (`time_sync.measured`).
- Both levers cut frames, not bytes: the 166 ms frame floor is what they remove.

## 1. ACK aggregation

### Current firmware behaviour

| What                                                                                                                                 | Where                                                                          |
| ------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------ |
| Gateway acks a heard group, `*`, `WLNK-1` or `APRS2SOTA` text; no ack for `{ping}`, `{pong}`, `{MCP}`, `{SET}`, `{CET}`              | `src/lora_functions.cpp:2191-2240`, `2302-2336`                                |
| Two identical 12 byte frames, one id (GWACK-01), queued with tags `rx_dm_ack_gw` and `rx_dm_ack_new`                                 | `src/gw_ack_frame.h:34-62`, `src/lora_functions.cpp:2342-2356`                 |
| Relay forwards an ack once per ack id, hop byte minus one, only the first 12 (or 15) bytes                                           | `src/lora_functions.cpp:666-669`, `src/ack_rx_core.h:91-92`                    |
| Originator matches on bytes 6-9 (acked id) and stops the retransmit ring slot                                                        | `src/lora_functions.cpp:566-572`, `656`                                        |
| Retransmit: one tick per 2 s, fires at 21 ticks (about 40 s), at most 3 more copies; stops once the own text was heard back or acked | `src/loop_scheduler.h:148`, `src/lora_functions.cpp:3343`, `3383`, `3458-3470` |
| Ack ring TTL 90 s                                                                                                                    | `src/configuration_global.h:512-513`                                           |

Two consequences for any aggregation. A held ack must reach the originator before the retry
timer, so the usable window is below about 40 s minus the flood time. And a deployed MC4 relay
copies only `12 + appendix` bytes of a 0x41 frame (`ack_rx_core.h:91-92`), so extra acked ids
cannot ride behind the 12 bytes: a longer ack needs a new frame type (what an MC4 node does with an
unknown type is open item Q3 of 00, not audited here).

### Method (modelled; the before-side is measured)

Heard ack events per capture stream are folded into ack frames (same acked id and ack id, gap under
120 s), then into acks per acker (an acked id answered by several gateways gives several units;
the frame carries no gateway identity, so two bounds): `separate_ackers` batches only acks of the
same arrival number, `single_acker` collapses duplicate ackers into one. A hold timer opens at the
first pending ack of its key and flushes `w` seconds later (early when the frame is full). Key per
originator (MC5 frame 31 bit header plus 12 bit per id, max 15) or for all originators in one frame
(17 bit plus 28 bit per id, max 30). MC4 aggregated frame: assumed new type, 7 B plus 4 B per id.
A single id stays a 12 B (MC4) or 5 B (MC5) ack. An aggregated frame is heard as often as its
members are heard today. Latency is flush time minus the time the ack was first heard.

### Result: hold timer, windows 5 to 60 s

`ack.aggregation`, `hold__orig__separate_ackers__max15` (conservative) and
`hold__all__single_acker__max30` (upper bound). Saved share of ack airtime is MC4 / MC5.

| Window |  Frames saved |   Ack airtime saved MC4 / MC5 |    Of total airtime MC4 / MC5 | MC5 / today's MC4 (MC5 only) |     Transition, MC5 only / both | Latency mean, acks over 40 s |
| ------ | ------------: | ----------------------------: | ----------------------------: | ---------------------------: | ------------------------------: | ---------------------------: |
| 5 s    |   3.4 to 4.6% |     3.3 to 4.5% / 2.6 to 3.6% | 0.17 to 0.23% / 0.17 to 0.24% |             0.5265 to 0.5262 | 1.527 to 1.526 / 1.525 to 1.524 |                    4.9 s, 0% |
| 10 s   |   6.1 to 8.0% |     6.1 to 7.9% / 4.8 to 6.3% | 0.31 to 0.40% / 0.32 to 0.41% |             0.5257 to 0.5252 | 1.526 to 1.525 / 1.523 to 1.521 |                    9.7 s, 0% |
| 30 s   | 15.6 to 19.6% | 15.4 to 19.2% / 12.4 to 15.2% | 0.78 to 0.97% / 0.82 to 1.00% |             0.5231 to 0.5221 | 1.523 to 1.522 / 1.515 to 1.512 |                   27.8 s, 0% |
| 60 s   | 33.0 to 42.3% | 32.0 to 40.8% / 26.8 to 32.7% | 1.63 to 2.07% / 1.77 to 2.17% |             0.5180 to 0.5160 | 1.518 to 1.516 / 1.502 to 1.495 |            49.8 s, 78 to 66% |

Reading: the MC5/MC4 ratio on matching traffic stays 0.527 (both sides shrink alike, column
`mc5_over_mc4_both_levers_on_both` 0.5266 to 0.5274); the column above is MC5 against today's
unchanged MC4. The transition ratio is where it shows: at most 1.51 to 1.52 for windows that fit
the retry timer. This is lower than the 51% at 60 s of 05a section 5.5: that
run counts an acked id again in every fixed window in which any copy was heard (20,580 id-window
pairs for 8,268 ack episodes here), which inflates the merge. `max_ids_sweep_separate_ackers`: a cap
of 4 ids per frame already gives over 99% of the 60 s saving (0.329 against 0.330 of frames); 2 ids
give 0.286.

Where it pays: at the five ack-dense captures the 30 s window saves 14.5 to 21.3% of the ack
airtime, which is 3.5 to 7.8% of the site's airtime (`per_stream_orig_separate_hold`); at the
long capture it saves 0.3% of ack airtime. The gain scales with ack density, not with traffic.

### Policy matters: lone acks

Most windows hold one ack, so a hold timer delays every lone ack by the full window (mean latency
27.8 s at 30 s). Sending the first ack of a window at once and batching only the followers
(`first_now`) removes that latency but also most of the saving: 1.5% of frames at 30 s, 6.3% at
60 s (0.08% and 0.31% of total airtime, `first_now__orig__separate_ackers__max15`). Aggregation
only pays if originators accept the wait.

### Other ack levers (same basis)

| Lever                                                    |        Events saved | Of total airtime MC4 / MC5 | Transition MC5 only / both | Source                                                 |
| -------------------------------------------------------- | ------------------: | -------------------------: | -------------------------: | ------------------------------------------------------ |
| One acker per text (other gateways stay silent)          |               50.0% |              2.54% / 3.31% |              1.510 / 1.485 | `ack.suppression_only`                                 |
| Drop the gateway's repeat copy                           |                7.9% |              0.40% / 0.52% |              1.525 / 1.521 | `event_structure.ratio_effects_if_repeat_copy_dropped` |
| Ack ids ride on the next gateway HEY, wait up to 30 s    | 26% of acks carried |              1.20% / 1.55% |              1.519 / 1.507 | `ack.piggyback_on_gateway_hey.max_wait_30s`            |
| Same, wait up to 40 s                                    |         33% carried |              1.54% / 1.98% |              1.517 / 1.502 | `...max_wait_40s`                                      |
| Transition only: ack the MC4 copy only, no MC5 ack frame |    100% of MC5 acks |                  0 / 6.61% |            1.4925 / 1.4925 | `ack.transition_ack_in_one_format_only`                |

Piggybacking proxy: the next distinct gateway HEY (dest `HG`) heard in the stream stands in for the
acking gateway's next own frame. That is optimistic, since one stream hears many gateways: the
wait to that HEY is p50 66.5 s and p90 237 s, only 34% of acks are within 40 s. The real own-HEY wait
is longer (trickle up to 15 min, `src/configuration_global.h:537-539`). Treat the row as an upper
bound, for two named reasons: the wait proxy is optimistic, and the carrier is charged per stream
(only that stream's heard events of the chosen HEY pay for the longer frame, while the same
transmission is heard, and lengthened, in every other stream that hears it; the fold-in model of
section 2 charges across streams, this row does not). The carrier grows by 4 B (MC4) or 3.5 B (MC5)
per id, already priced in.

### What is lost

- **Latency.** Every ack waits up to the window (hold policy). Above about 40 s an originator
  that has not heard a relay copy of its own group text by then retransmits it (the ring slot
  stops once the text was heard back or acked, `src/lora_functions.cpp:3458-3470`): one extra
  text frame (about 1 s) costs more than the ack saving. 66 to 78% of acks in a 60 s window
  exceed 40 s, but only the originators with no heard-back copy retransmit, and the corpus does
  not show how many that are; this weakens the 60 s penalty, it does not remove it. With a 30 s
  window and several relay hops it is marginal.
- **Reliability.** The repeat copy and the several ackers are redundancy: bench per-copy listener
  miss about 25%, 6% with two copies (GWACK-01, `docs/campaign-gwack01-20261024.md` section 1).
  Suppression and single copy remove it.
- **Information.** None for aggregation: ids stay exact (MC5 hash 16 bit plus counter, 05a 5.5).
  Suppression loses the per-gateway ack (who acked is not on air today either).

### MC4 applicability

An MC4 aggregated ack needs a new frame type on gateways and on every originator that wants it,
and a deployed MC4 relay would treat the type as unknown (open, Q3). It pays in absolute seconds
(12 B costs 313 ms against 215 ms for the 5 B MC5 ack) but not in share (above, MC4 and MC5 saved
shares are alike). The two levers that need no new frame are suppression and the repeat copy
(both gateway-side behaviour only). During the transition, acking the MC4 copy only is the largest
single change here: it removes the MC5 ack stream (6.6% of MC5 airtime) at once, and needs the
originator to link its MC5 and MC4 copies by message id (assumption, not checked).

## 2. Time-sync beacons

### Current firmware behaviour

- **No node generates `{CET}`.** `grep` finds the string only in receive, filter and relay code.
  The beacon is a server text frame, injected by gateways from UDP
  (`src/udp_frame.cpp:629` to `gwUdpRxEnqueue`, `src/gw_udp_ring.h:31-45`), broadcast `*`, heard after 1 to 3
  relays (`time_sync.measured.heard_by_relay_count`).
- Gateways and relays drop a beacon older than `CET_MAX_AGE_S` 150 s, a half of the combined
  interval of two server sources (`src/cet_age.h:16`, `docs/campaign-tx-pool.md` D1); relays
  forward it as plain text (`src/lora_functions.cpp:2628-2634`).
- A node sets its clock only if no better source is live: NTP over GPS over RTC; nodes with one
  ignore the beacon (`src/loop_functions.cpp:3136-3216`, `src/time_rank.h:118`). The payload is
  UTC although named `{CET}` (`:3148-3151`). Only nodes without a trusted clock need beacons.
- Beacons are not acked (`lora_functions.cpp:2224-2240`).

### Measured on the corpus

| Quantity                                                    | Value                                             | Key                               |
| ----------------------------------------------------------- | ------------------------------------------------- | --------------------------------- |
| Heard MC4 airtime                                           | 60,041 s = 10.81% of total, 91.3% of control text | `measured.share_*`                |
| MC5 as V5 text frame (38.6 B mean)                          | 38,219 s = 13.05% of MC5 total                    | `share_of_heard_airtime_mc5_text` |
| MC5 with a 32 bit epoch (18.6 B mean)                       | 25,475 s, 42.4% of the MC4 airtime                | `mc5_over_mc4_typed_form`         |
| 10 minute slots that hear a beacon / a gateway HEY / either | 99.5% / 94.3% / 100% (40 streams of 6 h or more)  | `coverage_10min_slots`            |
| Gateway HEY (dest `HG`) heard events                        | 120,940, 45,385 distinct, 75.5 B MC4, 25.6 B MC5  | `gateway_hey`                     |

The V5 text frame saves only 36% against MC4 (ratio 0.64), because the 24 character payload stays
text; that is why beacons weigh more in MC5 (13.1%) than in MC4 (10.8%).

### Levers (modelled; heard-event basis, `time_sync.levers`)

| Lever                                                 | Saved of total MC4 / MC5 | MC5 / MC4 (baseline 0.5274), MC5 only / both | Transition (1.5274), MC5 only / both |
| ----------------------------------------------------- | -----------------------: | -------------------------------------------: | -----------------------------------: |
| Typed MC5 time frame (4 B epoch instead of 24 B text) |                0 / 4.35% |                              0.5045 / 0.5045 |                      1.5045 / 1.5045 |
| Interval 20 min per source (today about 10 min)       |              5.4% / 6.5% |                              0.4930 / 0.5212 |                        1.493 / 1.439 |
| Interval 30 min                                       |              7.2% / 8.7% |                              0.4815 / 0.5189 |                        1.482 / 1.410 |
| Interval 60 min                                       |             9.0% / 10.9% |                              0.4701 / 0.5166 |                        1.470 / 1.380 |
| Typed MC5 frame and 30 min interval                   |             7.2% / 10.2% |                              0.4739 / 0.5107 |                        1.474 / 1.402 |
| Time field in every gateway HEY, beacons dropped      |             8.5% / 11.6% |                            0.4661 / (0.5093) |                      1.466 / (1.381) |
| Time field in one HEY per gateway and 10 min slot     |             8.9% / 11.9% |                            0.4645 / (0.5102) |                     1.4645 / (1.375) |

In the two fold-in rows the "both" value in parentheses holds only after every MC4 receiver reads
the HEY field. Dropping the MC4 `{CET}` beacons strands every MC4 node that has no NTP, GPS or RTC,
which is the population the transition exists for. During the transition only the MC5-only column
applies (MC5 beacons dropped, MC4 beacons and MC4 HEYs unchanged). The interval rows keep the MC4
beacons, only rarer, so their "both" column is valid at once (the interval is a server setting).

Assumptions. Intervals scale linearly (beacons per hour, relays follow). The HEY field is 12 B of
MC4 text (for example `T1764500000;`) and 4 B in MC5 (the presence bit fits the HEY flags);
cost is the symbol-rounded airtime of the longer HEY for every heard event of a carrier, in every
capture stream that hears it. All 120,940 events for "every gateway HEY" (+12,983 s MC4, +4,192 s
MC5). "One per gateway and slot": each of the 311 gateways heard puts the field into the first HEY
it sends in a 10 minute slot, found across streams (`G.transmissions`: same gateway and message id,
events under 1 h apart; 35,737 transmissions, 20.7% heard in two or more streams); that charges
96,303 events (+10,330 s MC4, +3,276 s MC5). An earlier run chose one carrier per stream and slot
and charged only that stream's events (19,494 events): a lower bound no protocol reaches, since the
same transmission is heard and lengthened in other streams and every gateway needs its own
carrier. Gateways are assumed to have a trusted clock when they stamp; the corpus cannot show that.
The ratio "both" is MC5 over MC4 with the lever on both sides; it moves little because both
shrink, the transition column is the one that counts.

E1 (this document) and E2 levers add up only where the frame kinds are disjoint. Fold-into-HEY and
the ACK piggyback ride on gateway HEYs, which E2's HEY relay cap and longer HEY interval remove or
thin; the 94.3% gateway-HEY slot coverage was measured at today's HEY depth and rate, so with
those E2 levers fold-in may become unviable.

### What is lost

- **Typed frame:** nothing but readability; MC4 text stays for MC4 nodes.
- **Longer interval:** a node that boots without a clock waits up to one interval for the first
  sync (10 to 30 min); drift between syncs (crystal, tens of ppm: seconds per day) is irrelevant
  for display and timestamps. The 150 s age gate stays valid.
- **Fold into HEY, MC4 side:** dropping the MC4 beacons strands every MC4 node without NTP, GPS
  or RTC until its firmware reads the HEY field, so the MC4 beacons must stay for the whole
  transition. Only the MC5 beacon can go early.
- **Fold into HEY:** sync interval becomes the HEY interval (trickle, up to 15 min) and depends on
  a gateway being in range (94% of slots hear one, against 99.5% for beacons); no single
  authoritative source, so a gateway with a wrong clock would poison its HEYs unless it only stamps
  when its clock rank is NTP or GPS (as in `docs/concept-cet-restamp-01-20261116.md`). In MC4
  text the extra 12 B shrink the room for relay report groups: the HEY payload cap is
  `HEY_PATH_PAYLOAD_MAX` 106 characters (`src/configuration_global.h:414-420`,
  `src/aprs_functions.cpp:1176`), one group of 14 less at the far hops.

### MC4 applicability

The interval is a server setting, outside this repository: it works on MC4 today without a
firmware change, the MC4 beacons stay, and it pays most during the transition (the "both" column,
1.41 at 30 min). The typed frame is MC5 only. The HEY field in MC4 needs a receiver change (the one
HEY parser read here, `nbrParseHeyReportedCount`, `src/lora_functions.cpp:761-785`, only reads the
first `;` field, other consumers (server, app) were not audited), and it is the reason the "both"
column of the fold-in rows is not valid in the transition: the MC4 `{CET}` beacons can be dropped
only after all MC4 receivers are updated. For the transition only the MC5-only column of those rows
applies (1.4645 to 1.466, against 1.474 for the typed frame with a 30 min interval, which needs
neither gateway coverage nor an MC4 receiver change).

## 3. Limits of the evidence

- The ack sample is five overlapping 26 hour captures of one day plus small streams: 1,861
  distinct acked ids, 160 originators, the top three have 85%. Another site, season or firmware
  may differ widely; the 30 s result scales with local ack density (0.3% to 21% of ack airtime).
- Ack frames carry no gateway identity and no path: the acker count is inferred from distinct ack
  ids per acked id, so the two bounds bracket the truth.
- Ack timing uses the first time an ack is heard in a stream as the time the gateway heard the
  text. The model has no radio loss, no queueing delay and no collision effect (fewer frames
  would also lower collisions), and no retry traffic caused by delay.
- The retry timer is read from code (21 ticks of 2 s, the code comment says 20); the flood time
  of the ack back to the originator was not measured.
- Beacon figures rest on one corpus with three active server sources; a different server schedule
  changes the base share. Interval scaling is linear by assumption.
- The V6 baseline keeps control text at V5 (no held-out events, 05 section 2), so the 0.5274 holds
  beacons at their text form.

## 4. Open questions

- What does a deployed MC4 node do with an unknown first byte (Q3)? It decides whether a new MC4
  aggregated ack type can be used before MC4 nodes are updated.
- Which retry timer would originators need to allow a 60 s window?
- How many gateways really ack the same text, and does the originator profit from the second
  ack (coverage) or only the relays flood it?
