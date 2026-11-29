# LORA-BYTES-01 / 00: problem, goal, success criteria

Campaign [LORA-BYTES-01](../../campaign-lora-bytes-01-20261129.md). Evidence: [01 protocol
baseline](01-protocol-baseline.md), [02 corpus statistics](02-corpus-stats.md), [04 outside
research](04-research.md). Numbers below are from those documents; the corpus covers 721,054 frame
events from at least six capture stations over 84.5 days (2026-08-23 to 2026-11-15).

Radio profile for every airtime figure: EU8, SF11, BW 250 kHz, CR 4/6, preamble 8, explicit
header, CRC on. One byte costs 8.85 ms on average; airtime moves in steps of 6 symbols (49 ms)
per 5.5 bytes; an empty frame still costs 166 ms.

## 1. Problem

MeshCom 4 (MC4) spends most of its airtime on bytes that carry no user information, and the
channel is shared by every node in range.

1. **Half the bytes are envelope.** 53% of all heard bytes are not payload. Path, destination
   and trailer alone are 41%; the fixed 17-byte envelope is 21% (02 section 4).
2. **The path grows with every hop.** Each relay appends its call sign as ASCII, 9.4 bytes per
   hop; a HEY grows by about 18.5 bytes per hop (call plus signal report). A 29-byte HEY reaches
   97 bytes after four relays (01 section 2.3, 02 section 1).
3. **Machine traffic dominates.** HEY, POS and binary ACK are 77% of heard frames; HEY (36%)
   and POS (34%) take 70% of heard airtime. Chat text is about 11% of airtime (02 section 3).
4. **Numbers travel as text.** Positions, altitude, battery and sensor values are ASCII digits:
   50% of POS payload characters are digits, and the `/X=` comment tail is 53% of the POS
   payload, 40 bytes on average (02 section 1).
5. **Redundant and constant fields go on air every time.**
   - The ack request `{NNN`, the ack reply `:ackNNN` and the low 10 bits of msg_id are one
     counter, sent three times.
   - 22 of the 32 msg_id bits are constant per node.
   - HW, MOD, FW, FW sub and LASTHW (5 bytes) are constant per node.
   - The 2-byte FCS duplicates the LoRa PHY CRC, which is on.
   - A DM text-ack is a 58-byte frame with a 16-byte payload, 9 bytes of which repeat the
     destination call (01 sections 3, 5).
6. **Repeats.** 33% of POS messages repeat the sender's previous payload byte for byte (02
   section 1).
7. **The channel is already loaded.** A capture node hears the channel busy 10.8% of the time
   on average over capture days, up to 24.3% at the busiest capture station (02 section 7);
   every saved byte is airtime other nodes can use
   and lowers the collision probability, which grows with frame duration.
8. **The transition doubles the cost first.** Operator decision 2026-11-29: for 12 to 18
   months MC4 and MC5 frames are sent one after the other. During that time every MC5 byte is
   airtime on top of today's load. An MC5 frame that is only modestly smaller than MC4 would
   nearly double the load for more than a year.
9. **Size limits bite silently.** The frame limit is 254 bytes; near the limit a growing path
   pushes the encoder clamp into the payload and the end of a text is lost per hop without
   notice (01 section 8, escalation E2).

## 2. Goal

Define an MC5 on-air format that carries the same information as MC4 (TXT, POS, HEY, ACK and the
control texts) in a fraction of the airtime, so that

- **during the transition**, MC4 plus MC5 together stay well below twice today's load, and
- **after the transition**, the channel carries the same traffic with clearly less airtime,
  leaving room for more nodes, more hops or more robust modulation.

Proposed numeric targets (for the operator to confirm once [05 experiment](05-experiment.md) is
in; they are the yardstick, not a promise):

| Metric, heard-traffic mix, symbol-rounded ToA           | Target          |
| ------------------------------------------------------- | --------------- |
| MC5 airtime per message as a share of MC4               | at most 40%     |
| Transition load (MC4 + MC5) as a multiple of MC4 alone  | at most 1.4     |
| HEY, POS, ACK: MC5 airtime as a share of MC4, each      | at most 40%     |
| Chat text frame (median payload 43 B): MC5 share of MC4 | at most 60%     |
| Path cost per relay hop                                 | at most 2 bytes |

Text compression is a secondary goal: chat is about 11% of airtime, so even 50% text saving moves
the total by about 5%. Structure (envelope, path, POS fields, HEY, ACK) is where the airtime is.

## 3. Qualitative success criteria

Each criterion says how to check it. The format is a success when all of them hold; a criterion
that fails is a reason to revise the format, not to waive the criterion.

| #   | Criterion                                                                                                                                                                                                                                      | How to check                                                                                                                                                     |
| --- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Q1  | **No user-visible information lost.** Text, sender, destination, position, altitude, battery, sensor values and ack status arrive as today. Any deliberate reduction (position resolution, path detail) is named and accepted by the operator. | Lossless round trip of every corpus message through MC5 encode and decode; a field-by-field list of what MC5 drops or quantizes, each with its reason.           |
| Q2  | **Airtime counted in symbols, against the real mix.** Savings are measured as symbol-rounded ToA on the heard-traffic mix, not as bytes on a hand-picked example.                                                                              | The corpus tool (`tools/lora_corpus/`) reports MC4 and MC5 ToA per kind and overall; the targets in section 2 are checked on its output.                         |
| Q3  | **Safe coexistence with MC4.** An MC4 node that receives an MC5 frame drops it without side effects (no crash, no relay, no display garbage, no ack). An MC5 node keeps understanding MC4.                                                     | Code audit of the MC4 receive path for an unknown first byte, plus a bench test with an MC4 image receiving MC5 frames (group 9999, 2 dBm, own nodes only).      |
| Q4  | **Versioned and extensible.** A version/type field and a defined way to add optional fields, so MC5.1 does not need another transition.                                                                                                        | The specification names the version byte, the presence mechanism for optional fields and the rule for unknown fields; a test vector with an unknown field.       |
| Q5  | **Stateless reception, robust against loss.** A single frame decodes on its own; no frame depends on an earlier one being received. Optional state (call sign tables, deltas) only ever saves bytes and degrades to full information.          | Decoder test: every frame of the corpus decodes in random order and with 30% of frames dropped; delta or hash shortcuts always have a full-information fallback. |
| Q6  | **Every call sign and every character still works.** Country prefixes, long SSIDs, umlauts, emoji and Latin-1 text from old nodes are carried, with an escape where the compact form does not fit.                                             | Corpus share that needs the escape, and a test vector per edge case (longest call, `/` in call, emoji, Latin-1 umlaut).                                          |
| Q7  | **Fits the smallest node.** Encoder and decoder, including any code tables, fit nRF52 (RAK4631) and ESP32 without PSRAM in flash and RAM, with CPU time negligible against airtime.                                                            | Build size delta of both platforms (one `pio` process); a microbenchmark of encode and decode per frame.                                                         |
| Q8  | **Mesh functions keep working.** Dedup, hop limit, relay, ack, gateway upload, neighbour and topology display still have the information they need, even if the path is compressed.                                                            | Per function, the field it reads in MC4 and where it comes from in MC5; the host test suites for dedup, ack and topology pass on MC5 input.                      |
| Q9  | **Server, app and web stay unchanged.** The gateway turns MC5 into the same UDP/JSON as today, so the server, the phone app and the web GUI need no change for the transition.                                                                 | Golden test: MC5 frame in, the same server UDP and EXTUDP JSON out as for the MC4 frame of the same message.                                                     |
| Q10 | **Specified and testable.** A written byte-level specification with reference vectors, a reference encoder/decoder on the host, and the corpus as regression input.                                                                            | The specification exists in `docs/architecture/`, reference vectors are in the test suite, and the round trip over the corpus runs in the host gate.             |
| Q11 | **No new silent truncation.** Length limits are enforced at the sender with a visible error, never by cutting at a relay.                                                                                                                      | Test vectors at the maximum length; a relay never changes the payload.                                                                                           |
| Q12 | **Worth the transition.** The airtime saved after the transition clearly outweighs the extra airtime during it.                                                                                                                                | Break-even estimate from the measured ratios: extra airtime during 12 to 18 months against the saving per month afterwards.                                      |

## 4. Out of scope for this campaign

- Changing SF, bandwidth or channel plan. CR 4/5 for MC5 frames appears only as a sensitivity
  figure; it needs bench measurements of the packet error rate.
- Security (signatures, HMAC on air). The format must leave room for it (Q4), the design is a
  separate topic.
- Routing changes (next-hop routing instead of flooding). Path compression is in scope, a new
  routing algorithm is not.
- Firmware implementation. This campaign ends with the evidence and a recommendation.
