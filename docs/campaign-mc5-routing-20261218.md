# MC5-ROUTE-01: personal messages follow a learned path instead of flooding

Status: plan, not started (2026-12-18). No code yet.
Needs: MC5-PIGGY-01 wave 5 (MeshCom 5 reception as a full node), and wave 3 before the RAK4631 takes part
([campaign-mc5-piggyback-20261218.md](campaign-mc5-piggyback-20261218.md)).
Design: [12-mc5-protokoll.md](architecture/12-mc5-protokoll.md) section 4.9. Frame: [13-mc5-frame-format.md](architecture/13-mc5-frame-format.md).
Where this plan differs from section 4.9, this plan counts.

## Goal

The first personal message to a station floods as today. The sender learns the path from the ACK. Later messages carry that path as a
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

1. A floods a message with ACK request. Each relay appends its hash.
2. B takes the path of the first copy, reverses it and sends the text ACK targeted. B keeps the reversed path for A as unconfirmed.
3. A receives the targeted ACK, reverses its path and stores it for B. A path collected by a flooded ACK is not used: it proves the wrong direction.
4. An empty path is valid: B is a direct neighbour and no relay transmits.

- A repeat of a message B already has is acknowledged again, this time flooded.
- A path is stored only when the server flag is not set. Through the server there is no radio path, those messages keep flooding.
- Stations with the track flag get no stored path.
- Table in RAM at the sender: 16 partners, about 48 bytes each, oldest out first. Lifetime 12 h, refreshed by each ACK.
- Two failed targeted attempts in a row to the same partner: flood for 60 min.

## What the gateway must deliver to the server

- The frame in MeshCom 4 format with the unchanged 32 bit id.
- Only relays already passed: the first `relay count - hop` entries. A targeted frame lists the whole path.
- Never firmware version 0, see the correction in the MC5-PIGGY-01 plan.
- A message heard by radio and then received from the server is not transmitted again. The existing id check does this, because overheard ids are recorded too.

Known cost: the gateway the server has stored for B floods the message if it did not hear it itself. This is as today.

## Waves

| Wave | Content                                                                                                                                                                                                                                                                                      | Acceptance                                                                                |
| ---- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------- |
| 1    | New `src/mc5_route.h/.cpp`, no Arduino: relay decision, path table, learning, fallback. Host simulation with virtual nodes and the real codec                                                                                                                                                | all host cases below                                                                      |
| 2    | Receive side: targeted frames take the relay decision before the normal duplicate check; "already forwarded" bit; gateway upload with the passed relays only                                                                                                                                 | host tests; flooded frames behave as before                                               |
| 3    | Send side: the copy made in `doTX()` becomes targeted. Sender: path from the table, first attempt only. Relay: a small list of waiting targeted frames, by id. The send queue stays MeshCom 4 only and does not change. Switch `--mc5route on/off`, RAM only, default off, bench builds only | host tests: twin unchanged, copy targeted, repeat flooded; release images keep their size |
| 4    | Bench hooks in `src/test_inject.*`: feed a MeshCom 5 frame into the receive path, transmit a given MeshCom 5 frame, ignore a list of neighbours (today `rxdrop` takes one callsign, MeshCom 4 only)                                                                                          | each hook shown once on an ESP32 and on the RAK4631                                       |
| 5    | Bench: forged frames, then the real chain                                                                                                                                                                                                                                                    | tables below                                                                              |
| 6    | Full gate, docs, update of section 4.9                                                                                                                                                                                                                                                       | gate green                                                                                |

The path is attached at the moment the MeshCom 5 copy is made, so the send sequence of MC5-PIGGY-01 is used as it is.

## Tests

**Host simulation (wave 1 and 2).** Chains of 1 to 16 hops, and:

| Case                                         | Expected                                                       |
| -------------------------------------------- | -------------------------------------------------------------- |
| R2 hears A first, then R1, then R1 again     | R2 transmits exactly once, after R1                            |
| Own hash later or earlier in the path        | silent                                                         |
| Hop 0, or own hash not in the path           | silent                                                         |
| Two nodes with the same hash                 | each transmits at most once, B shows the message once          |
| Relay dead, frame lost                       | no ACK, repeat floods, new path learned                        |
| ACK lost                                     | repeat floods, B shows the message once and acknowledges again |
| B hears A directly although the path is long | shown once, acknowledged once                                  |
| Gateway overhears                            | one upload, silent on radio, path holds only the relays passed |
| Gateway on the path                          | one upload and one transmission                                |
| Same message then arrives from the server    | not transmitted again by a gateway that knows the id           |
| Random and damaged frames                    | no crash, no transmission                                      |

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
| 1   | first message                                        | floods, ACK targeted, A stores the path R1, R2                                                 |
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

- Start values agreed by the operator (2026-12-18), to be adjusted after the bench: 16 partners, 12 h, 60 min.
- B takes the first copy. A direct but weak reception gives an empty path that may fail often; run 2 shows whether a better choice is needed.
