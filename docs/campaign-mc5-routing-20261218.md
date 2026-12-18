# MC5-ROUTE-01: personal messages follow a learned path instead of flooding

Status: plan, not started (2026-12-18). No code yet.
Needs: MC5-PIGGY-01 wave 5 (MeshCom 5 reception as a full node), and wave 3 before the RAK4631 takes part
([campaign-mc5-piggyback-20261218.md](campaign-mc5-piggyback-20261218.md)).
Design: [12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) section 4.9. Frame: [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md).
Where this plan differs from section 4.9, this plan counts.

## Goal

The first personal message to a station floods as today. The ACK tells the sender which path it took. Later messages carry that path as a
list of 16 bit relay hashes, and only the listed relays forward it. Every failure falls back to flooding.

**For now every MeshCom 5 frame follows its MeshCom 4 twin** (operator, 2026-12-18). Switching MeshCom 4 off is months away. The MeshCom 4 twin
floods as today, only the MeshCom 5 copy is targeted. So this campaign proves the mechanism; it does not save airtime yet.

"Targeted" below means: the frame carries the "targeted" bit and the whole path. The hop field says how many relays are still to come.

## Rules (operator, 2026-12-18)

1. **Radio:** a relay forwards a targeted frame only when its own hash is at index `relay count - hop`. It lowers the hop by 1 and leaves the
   path unchanged. No relay skips ahead, also when it hears an earlier sender directly: the path is followed as learned.
2. **Known message id:** every node records the id as today. One exception to "id known, do not forward": targeted frame, it is my turn, and I
   have not forwarded it yet. Reason: in A, R1, R2, B the relay R2 may hear A directly before R1 has transmitted.
3. **Only once:** one free bit in byte 4 of the existing id table (`ringBufferLoraRX`) records "already forwarded". No extra list, no extra RAM.
   `checkServerRx()` compares that byte with 1 today and must test the server bit only.
4. **Server:** the hash decides about radio only. Every gateway uploads every personal message and text ACK it hears, once per id, whether its
   hash matches or not. The server is the backbone.
5. **No ACK:** one targeted attempt per message. The existing repeat after about 40 s floods, and the path is learned again.
6. **No server change.**
7. **Always both frames:** MeshCom 4 first, MeshCom 5 copy after it, for the sender and for every relay. Nothing is sent in MeshCom 5 alone.

What this means per node:

| Node heard                                 | It transmits                                                                                |
| ------------------------------------------ | ------------------------------------------------------------------------------------------- |
| the targeted MeshCom 5 frame, its turn     | MeshCom 4 frame with the relays passed plus itself, then the targeted copy with hop lowered |
| the targeted MeshCom 5 frame, not its turn | nothing, in both formats                                                                    |
| the MeshCom 4 twin (listens for MeshCom 4) | as today: floods it, and its MeshCom 5 copy is a flooded one, because MeshCom 4 has no path |

A path relay that hears such a flooded copy before its turn forwards that one. Any forward sets the "already forwarded" bit, so it does not
transmit a second time. The message then continues flooded.

No loop is possible: each forward lowers the hop, the hop selects the relay, and the bit from rule 3 stops a second copy, for example
when two nodes share a hash.

## Learning the path

Changed 2026-12-18 after reading the MeshCore source (operator decision): the first ACK floods and carries the forward path. Before, it was to go
back over the reversed path, but only 59 % of the relay links in our captures are also confirmed in the other direction. Each
direction now uses a path that a frame has really travelled in that direction. Nothing is reversed.

1. A floods a message with ACK request. Each relay appends its hash.
2. B floods the ACK. Its MeshCom 5 copy is a "path ACK": the ACK plus the path the message took from A to B (first copy received).
3. A stores the path to B from the body of the path ACK. The hashes the path ACK collected on its way are the path from B to A; A keeps them too.
4. A sends the next message to B targeted and adds the path from B to A to it. B stores it.
5. From then on messages and ACKs go targeted in both directions.

- **ACK rule for B:** path to A known: ACK targeted. Not known, or the message is a repeat: path ACK, flooded.
  On a repeat B also forgets its path to A, because its ACK may not have arrived.
- **How often A adds the return path:** until an ACK from B arrives targeted. If B has restarted and floods a path ACK again, A adds it again.
  If it does not fit into the frame, the message goes without it.
- **Why not in a frame of its own:** it would have no MeshCom 4 twin (rule 7). Inside the next message it has one and costs no extra frame.
- A path ACK whose id is already known is still read for its path, because a plain ACK copy built by a relay may arrive first.
- An empty path is valid: direct neighbour, no relay transmits.
- A path is stored only when the server flag is not set. Through the server there is no radio path, those messages keep flooding.
- Stations with the track flag get no stored path.

**New frame types**, from the reserved range 16 to 31, so relays that do not know them still forward them:

| Type | Name                  | Body                                              | MeshCom 4 twin   |
| ---- | --------------------- | ------------------------------------------------- | ---------------- |
| 16   | path ACK              | as type 4, then relay count and 2 bytes per relay | text ACK         |
| 17   | text with return path | as type 0, then relay count and 2 bytes per relay | personal message |

The exact bit layout goes into [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md) in wave 1, before any code.

**Path table** (RAM, at the sender):

| Value                                | Start value                          | Basis                                                                                            |
| ------------------------------------ | ------------------------------------ | ------------------------------------------------------------------------------------------------ |
| Partners                             | 16, longest unused out first         | 1 of 108 senders in our captures had more; MeshCore keeps 100 to 350                             |
| Lifetime                             | 48 h, refreshed by each targeted ACK | the same path was seen again in 70 % of cases after 12 h, 68 % after 48 h; MeshCore has no limit |
| Flooding after two failures in a row | 60 min                               | 66 % of follow-up messages come within an hour; MeshCore has no such pause                       |

Size: about 80 bytes per partner with both paths, 1.3 KB (estimate). The captures have gaps (662 personal messages), so the figures are a guide.

**Failure counter and pause** (operator, 2026-12-18):

- A targeted message that was acknowledged resets the counter.
- Learning the **same** path again changes nothing: counter and pause stay. Otherwise the same bad path is learned after every flood and
  the next message fails again, as MeshCore users report.
- Learning a **different** path (other relays or another order) clears both, and the new path is used at once. Meshtastic resets its counter the same way.
- To compare, the last failed path stays in the table during the pause, marked as not usable.

## What the gateway must deliver to the server

- The frame in MeshCom 4 format with the unchanged 32 bit id.
- Types 16 and 17 as the ordinary text ACK and personal message, without the added path.
- Only relays already passed: the first `relay count - hop` entries. A targeted frame lists the whole path.
- Never firmware version 0, see the correction in the MC5-PIGGY-01 plan.
- A message heard by radio and then received from the server is not transmitted again. The existing id check does this, because overheard ids are recorded too.

Known cost: the gateway the server has stored for B floods the message if it did not hear it itself. This is as today.

## Waves

| Wave | Content                                                                                                                                                                                                                                                                                      | Acceptance                                                                                |
| ---- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| 1    | Bit layout of types 16 and 17 in the format sheet. New `src/mc5_route.h/.cpp`, no Arduino: relay decision, both new bodies, path table, learning, fallback. Host simulation with virtual nodes and the real codec                                                                            | all host cases below                                                                      |
| 2    | Receive side: targeted frames take the relay decision before the normal duplicate check; "already forwarded" bit; gateway upload with the passed relays only                                                                                                                                 | host tests; flooded frames behave as before                                               |
| 3    | Send side: the copy made in `doTX()` becomes targeted. Sender: path from the table, first attempt only. Relay: a small list of waiting targeted frames, by id. The send queue stays MeshCom 4 only and does not change. Switch `--mc5route on/off`, RAM only, default off, bench builds only | host tests: twin unchanged, copy targeted, repeat flooded; release images keep their size |
| 4    | Bench hooks in `src/test_inject.*`: feed a MeshCom 5 frame into the receive path, transmit a given MeshCom 5 frame, ignore a list of neighbours (today `rxdrop` takes one callsign, MeshCom 4 only)                                                                                          | each hook shown once on an ESP32 and on the RAK4631                                       |
| 5    | Bench: forged frames, then the real chain                                                                                                                                                                                                                                                    | tables below                                                                              |
| 6    | Full gate, docs, update of section 4.9                                                                                                                                                                                                                                                       | gate green                                                                                |

The path is attached at the moment the MeshCom 5 copy is made, so the send sequence of MC5-PIGGY-01 is used as it is.

## Tests

**Host simulation (wave 1 and 2).** Chains of 1 to 16 hops, and:

| Case                                           | Expected                                                                          |
| ---------------------------------------------- | --------------------------------------------------------------------------------- |
| R2 hears A first, then R1, then R1 again       | R2 transmits exactly once, after R1                                               |
| Own hash later or earlier in the path          | silent                                                                            |
| Hop 0, or own hash not in the path             | silent                                                                            |
| Two nodes with the same hash                   | each transmits at most once, B shows the message once                             |
| Relay dead, frame lost                         | no ACK, repeat floods, new path learned                                           |
| ACK lost                                       | repeat floods, B shows the message once and acknowledges again                    |
| One-way link: path A to B differs from B to A  | both directions learned separately, then targeted both ways                       |
| Plain ACK copy arrives before the path ACK     | ACK counted once, path still learned                                              |
| B restarted, path to A lost                    | B floods a path ACK, A adds the return path again                                 |
| Return path does not fit into the frame        | message goes without it, nothing cut off                                          |
| Path always fails                              | two failures, then 60 min flooding, although the path is learned again in between |
| Two failures, then the same path is learned    | counter and pause stay, messages flood until the 60 min are over                  |
| Two failures, then a different path is learned | counter and pause cleared, next message targeted over the new path                |
| B hears A directly although the path is long   | shown once, acknowledged once                                                     |
| Gateway overhears                              | one upload, silent on radio, path holds only the relays passed                    |
| Gateway on the path                            | one upload and one transmission                                                   |
| Same message then arrives from the server      | not transmitted again by a gateway that knows the id                              |
| Random and damaged frames                      | no crash, no transmission                                                         |

**Forged frames on the bench (wave 5).** Path `85F5, 9B48`, salt 0.

| Hop in the frame       | Must transmit | All others |
| ---------------------- | ------------- | ---------- |
| 2                      | DK5EN-1       | silent     |
| 1                      | DK5EN-14      | silent     |
| 0                      | nobody        | silent     |
| 2, path foreign hashes | nobody        | silent     |

Hashes, salt 0: DK5EN-1 `85F5`, DK5EN-14 `9B48`, DK5EN-90 `5D64`, DK5EN-92 `62BE`. All different. Frames are addressed to an own node only.

**Real chain (wave 5).** A, R1, R2, B: three hops on four boards, all listening for MeshCom 5. Each node ignores every node that is not its neighbour
in the chain, in both formats, so each needs the list hook from wave 4. Other stations may repeat the MeshCom 4 twins; nodes listening for MeshCom 5 do not hear them. The boards change places so that each is relay once.

| Run | Action                                               | Pass                                                                                           |
| --- | ---------------------------------------------------- | ---------------------------------------------------------------------------------------------- |
| 1   | first message                                        | message and path ACK flood, A stores the path R1, R2                                           |
| 1b  | second message                                       | targeted with return path, B stores it, ACK comes back targeted                                |
| 2   | 10 more messages, listed relays only                 | at least 9 acknowledged on the targeted attempt, R1 and R2 transmit once each (twin plus copy) |
| 3   | R2 also hears A                                      | as run 2, R2 still transmits only after R1                                                     |
| 4   | R1 ignores A                                         | repeat floods; B shows the message once if another way exists                                  |
| 5   | R1 restarted                                         | stored path still works, no state in the relay                                                 |
| 6   | RAK4631 as gateway, once on the path, once beside it | one upload per message in both cases                                                           |

For run 4 the chain needs a second way, for example R2 hears A again. Bench rules as always: 2 dBm, own nodes, DK5EN-98 is not touched.

## Not in version 1

- Flooding onwards from a relay whose next relay is dead. Nodes that overheard the targeted frame already know the id and would not forward it.
- Targeted path to a gateway. The last relay cannot tell whether it should forward to B or only upload, and the gateway ACK carries no path.
- Targeted last stretch from the server side gateway to B.
- Salt change when two neighbours share a hash. Until then both transmit once.
- MeshCom 5 frames without a MeshCom 4 twin, and with them the airtime gain. That comes when MeshCom 4 is switched off.

## Open points

- Start values agreed by the operator (2026-12-18), to be adjusted after the bench: 16 partners, 48 h, 60 min.
- The wait for an ACK is a fixed 40 s or so. MeshCore scales it with message length and hops. The bench shows whether a shorter wait works.
- B takes the first copy. A direct but weak reception gives an empty path that may fail often; run 2 shows whether a better choice is needed.
