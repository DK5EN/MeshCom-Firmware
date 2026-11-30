# LORA-BYTES-01 / 06: fewer frames, the synthesis

Campaign [LORA-BYTES-01](../../campaign-lora-bytes-01-20261129.md), wave 4a. Merges
[06a gateway and server traffic](06a-framecount-gateway.md) and
[06b node beacons](06b-framecount-beacons.md). Research only, no firmware change.

## 1. Bottom line

**Sending fewer frames does more for the transition than any encoding: with fewer HEY relays,
a 60 minute HEY interval, POS beacons only on a changed position and a 30 minute time beacon, MC4
plus MC5 together need about 0.70 to 0.79 of today's MC4 airtime.** That figure needs the "both" column: every MC4 sender and relay updated,
plus a trickle fix (section 4). These levers do not make MC5 smaller than MC4. They lower the
total load, and most of them also work on MC4 frames, which is where the transition hurts.

- **Two yardsticks, kept apart.** The encoding gain is MC5/MC4 (0.5274, target at most 0.40). The
  frame-count gain is the transition load against today's MC4 airtime (1.5274, target at most
  1.4). A lever applied to both formats is not credited to the encoding target.
- **Base.** All numbers are shares of the 613,495 heard events of 05 (MC4 555,493 s, MC5 V6
  292,969 s). They describe channel load at the capture sites, not every node's own TX.

## 2. Levers ranked

Transition load = (MC4 + MC5 airtime) / today's MC4 airtime. "MC5 only" means only MC5 frames
follow the new rule; "both" means MC4 senders or relays change too.

| Lever                                                | Who changes            | MC4 / MC5 air saved | Transition MC5 only / both | Source        |
| ---------------------------------------------------- | ---------------------- | ------------------: | -------------------------: | ------------- |
| HEY relayed at most once                             | relays (all on a path) |       30.5% / 27.1% |              1.384 / 1.080 | 06b section 4 |
| same, if trickle doubles the original HEYs (ceiling) | relays + trickle fix   |       25.2% / 21.2% |         1.42 (note) / 1.16 | 06b section 6 |
| HEY interval 60 min, fast phase kept                 | sender firmware        |       13.8% / 12.9% |              1.460 / 1.321 | 06b section 4 |
| POS: unchanged position not resent, 60 min heartbeat | sender firmware        |       14.9% / 14.4% |              1.452 / 1.302 | 06b section 3 |
| POS: identical payload not resent, 60 min heartbeat  | sender firmware        |         6.3% / 6.2% |              1.495 / 1.431 | 06b section 3 |
| Time beacon every 30 min instead of 10               | server setting         |         7.2% / 8.7% |              1.482 / 1.410 | 06a time sync |
| Typed MC5 time frame and 30 min interval             | server + MC5           |        7.2% / 10.2% |              1.474 / 1.402 | 06a time sync |
| Time field in one gateway HEY per 10 min slot        | gateway + MC5          |        8.9% / 11.9% |      1.4645 / (1.375) note | 06a time sync |
| One gateway acks a text, the others stay silent      | gateway firmware       |         2.5% / 3.3% |              1.510 / 1.485 | 06a ACK       |
| ACK aggregation, 30 s window                         | gateway firmware       |   0.8-1.0% / 0.8-1% |  1.523-1.522 / 1.515-1.512 | 06a ACK       |

Note: the MC5-only ceiling of 1.42 assumes the trickle counts only capped MC5 HEYs; if it still
hears the uncapped MC4 relay copies, 1.384 stands (06b section 4). The "both" value of the time
field in HEY holds only after every MC4 receiver is updated.
Dropping the MC4 time beacons earlier strands every MC4 node without its own clock.

## 3. Combining levers

- **Savings add only across disjoint frame kinds.** POS, HEY, time beacons and ACKs are disjoint,
  so 06b's mixes add POS and HEY directly (06b section 5).
- **Two levers compete for the same carrier.** Time-in-HEY and ACK piggyback ride on gateway HEYs.
  The HEY relay cap and a longer HEY interval thin exactly those, and the 94.3% slot coverage of
  gateway HEYs was measured at today's HEY rate. With the HEY levers in place, the typed time frame
  with a 30 minute interval is the safer time-sync choice.
- **Moderate mix** (POS identical payload at 60 min, HEY 30 min, relay at most 2): transition
  1.376 (MC5 only) or 1.056 (both).
- **Strong mix** (POS unchanged position at 60 min, HEY 60 min, relay at most 1): 1.296 or 0.821;
  about 0.91 if the trickle doubles the original HEYs. With the 30 minute time beacon on top
  (disjoint kind, transition minus 0.118 for both formats, minus 0.046 for MC5 only) the strong
  mix lands at about 0.70, about 0.79 at the trickle ceiling.
- **Without the POS lever** (HEY 60 min, relay at most 1, time beacon 30 min) the "both" load is
  about 0.93 modelled and about 1.0 at the trickle ceiling; MC5 only about 1.33.

## 4. What this costs

- **HEY relay cap:** at most 1 relay hides 49.6% of senders from the HEY view (16.6% heard in no
  other traffic) and 18.3% of HEY-visible links; at most 2 hides 25.7% and 2.9%. Topology and the
  neighbour map lose detail. It needs every relay on a path updated, and the trickle counter
  (`src/lora_functions.cpp:1815-1817`) should count only direct HEYs.
- **Longer intervals:** a new or moved node shows up later on map and neighbour lists;
  `NBR_GW_HOLD_MIN` (`src/nbr_matrix.h:98`, 45 min) has to follow a longer HEY interval.
- **ACK aggregation:** above about 40 s the originator may retransmit before the batched ack
  arrives, unless it already heard a relay copy (`src/lora_functions.cpp:3457-3470`).

## 5. Limits

- Modelled on logs, not simulated: no feedback of the mesh on changed behaviour except the trickle
  bound. The relay depth is a lower bound where relays run `--shortpath`.
- Acks are concentrated in five overlapping captures; the 5.1% ack share is a property of those
  sites.
- Server and web staleness rules for HEY and POS are not in this repository and are untested.
