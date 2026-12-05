# D1 Mesh protocol behaviour: patterns

Source: `/tmp/audit-research/w2/D1-mesh-protocol.rows.md` (649 primary rows, 0 secondary). Row counts are primary assignments (each row counted once); a row may be cited as evidence in a second pattern. "Census" rows: none in this topic.

## Part 1: patterns

### D1-01 Overheard copy taken as proof of delivery, or matched before it is validated

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 9 | Yield: high
- Evidence:
  - P1-pn (echo of own msg_id aborts PN retry before decode; last hop may have failed)
  - up#1168 (retry ended at first heard echo, lost behind first relay)
  - SNF-xor (echo ended retry too early; only destination ACK may)
  - RX-03 (random bytes matching a pending msg_id set slot DONE)
  - LB-retx (official releases drop a retry on any frame with matching bytes 1-4)
  - 304414f1-ack (echo scan ran before decode; stats counted undecoded frames)
- Draft:
  - **An overheard echo or relay copy is not an acknowledgement:** in a flooding mesh a node hears its own frame come back from the first relay and is tempted to stop retrying. The echo proves hop 1 only, not the destination; a chain A-R1-R2-B with the last hop lost loses the message while retries remain (P1-pn, up#1168, SNF-xor, PN-P1). Stop the retry ladder only on an end-to-end acknowledgement from the addressee; use the echo only to restart the wait or to release a slot after its own first transmission. *Check:* for every site that clears a pending-retry slot, list the evidence it accepts (echo, relay ACK, gateway ACK, destination ACK) and require destination evidence for unicast; write a test with a four-node chain whose last hop drops every frame.
  - **Matching a received frame against own-id tables before decode and validation:** the own-frame scan runs on raw bytes, so a corrupt or foreign frame whose id bytes collide with a pending id marks the slot done (RX-03, 304414f1-ack); old firmware matches bytes 1-4 of any frame, so a new frame form whose bytes collide suppresses an old node's retry (LB-retx, MC4-relay-ack). *Check:* the scan runs after the frame has passed the length, FCS and type checks, and only for the sender it is expected from; for any new on-air form, run a host test that its id bytes cannot equal an id an old node holds.
- Grep:
  ```
  findAndStopRingSlot|checkOwnTx|own_msg_id
  ACK_RECEIVED|ACK_SKIP_READY
  ```
- Flags/tools: none (needs a multi-node simulation or TLA+ model of the retry ladder)

### D1-02 Echo release or ignore decided without looking at the slot's transmit state

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 20 | Yield: high
- Evidence:
  - TXP-01 (own group text freed by gateway echo; 45 of 103 never sent)
  - TXP-01 (backlog-1 row: 50 of 118 own texts never on air)
  - QRT-F1 (echo ignored on READY slot; one message aired 7 times)
  - up#802 (ACK deleted a not-yet-sent READY slot when remote gateway was faster)
  - up#1238 1.4 (echo frees copy, no repeat after heard, QRT no repeats)
  - BLK-01-effects (own frames echoed by a blocked relay do not release the slot)
- Draft:
  - **Echo handling keyed on slot state: both wrong answers occur:** a queued slot that has not yet transmitted must not be released by an echo or ACK (another gateway put the server copy on air first, so the originating node never transmitted: TXP-01, up#802); a slot that has transmitted must be released by an echo (otherwise the ladder repeats: QRT-F1, qrt-1). The two failures come from the same predicate with the status test on the wrong side (`ACK_SKIP_READY`). Exclude frames whose source is the own call from release-before-first-TX, and release at the retry threshold if heard. *Check:* build the truth table slot status {READY, SENT, DONE, INFLIGHT} x event {echo, destination ACK, foreign copy of same id, server copy} and have a test per cell; assert every own text is transmitted at least once.
  - **The race behind it:** a gateway uploads its own text to the server before its own LoRa turn, other gateways queue the server copy and win channel access (head start, not priority) (TXP-01 proposal rows). *Check:* order the server upload after the own radio TX, or make the release rule independent of who transmitted first.
- Grep:
  ```
  pnFrameIsReleasableGroupText|ACK_SKIP_READY
  RING_STATUS_READY|RING_STATUS_DONE
  ```

### D1-03 An acknowledgement on one path or id does not stop all retry state

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - dm-s1-F2 (server ack arms never stopped ladder; up to 8 more attempts)
  - dm-s1-F5 (ring stop by first_id left queued attempt 3..9 slots)
  - P4-pn (ACK via server only set status, LoRa retry continued)
  - RM-CLIENT-STOP (client RM1 never stopped though target answered)
  - d751f4aa (8-entry stopped set evicted live entries; copies 2-4 sent)
  - PN-RETRY-M1 (queued retry copy went out despite ACK)
- Draft:
  - **Stop logic that covers only some ingress paths, ids or slot states:** a mesh node has several ways to learn of delivery (LoRa ACK, server ACK on ESP32 and on the nRF52 Ethernet twin, gateway binary ACK, reply to a command) and several pending objects per message (first slot, fresh-id attempt slots, a queued copy, an outbox entry). A stop that handles one combination leaves extra transmissions or a false "failed" (dm-s1-F2, dm-s1-F5, P4-pn, RM-CLIENT-STOP, 6d058a5f, PN-RETRY-M1). A stop that misses a READY or in-flight slot must be remembered and applied at enqueue, in a table sized at least as large as the ring (d751f4aa). *Check:* matrix ACK-source x retry-object kind; one unconditional stop call per ingress arm, grep that every `:ack` arm calls the same helper on both platforms; test an ACK that arrives before the first TX and one that arrives while a copy is queued.
- Grep:
  ```
  findAndStopRingSlot|dmOutboxOnAck|rm1StoppedForget
  ```

### D1-04 Delivery status definitions blur (queued, on air, heard, gateway-acknowledged, delivered)

- Home: NEW SECTION "Delivery Status and ACK Semantics" (place after §15.4)
- Status: new
- Rows: 28 | Yield: high
- Evidence:
  - ACK-01 (gateway sent heard/ACK status for foreign ids; about 150 false send_success per day)
  - T9 (store-node 0x41 custody ACK stops sender ladder, shows delivered)
  - DM-17 (`:rej` counted as ack and RTT sample)
  - DM-18 (`:rej` reads id from wrong offset, stops wrong slot)
  - BP-07/08/09 (dropped message looked sent in chat; uplink ran regardless)
  - soak0928-1 (ACK via server not counted; RTT from later LoRa ACK)
  - dm-s21 ack-status (UDP peer ACK sites push status 0x01 instead of 0x02)
- Draft:
  - **Status levels share one word:** "sent" can mean enqueued, transmitted, echoed by a relay, acknowledged by a gateway, acknowledged by the addressee, or custody taken by a store node. When two levels use the same ACK frame or the same bit, an unrelated event upgrades the status (custody ACK read as delivery: T9, dm-1 T9; `:rej` read as ACK: DM-17, DM-18; gateway ACK for ids the gateway merely forwarded: ACK-01, up#1135 2). *Check:* write the status lattice (ranks, who may raise each, which frame proves each); status writes are monotone in one conditional write so out-of-order frames cannot downgrade; every ACK parser checks the sender is the addressee and the frame kind (ACK vs REJ); statuses reported to the user are never derived from an ack that the node itself caused.
  - **Every surface and every ingress twin must apply the same mapping:** BLE frame, EXTUDP peer, web chat and server ACK twin built different status values or skipped the mirror (dm-s21, EXTUDP-STATUS-01, UDP-05, P13). *Check:* source-pin test per `buildAckPhoneFrame` site; user-visible "not sent" and "dropped" are distinct from "queued" (BP-07).
  - **No outcome counter exists:** DM-05 (no measurement of sent, echo, gateway ACK, peer ACK, gave up); give-up is logged only (RETRANSMIT_GIVEUP). *Check:* one counter per terminal state, and a user-visible failed state.
- Grep:
  ```
  buildAckPhoneFrame|ackMsgIdFromNode|dmStatNoteAck
  RETRANSMIT_GIVEUP
  ```

### D1-05 Retry reuses the message id and is dropped by relays' dedup

- Home: §15.4 Deduplication Safety
- Status: extends (the section does not mention retries colliding with dedup)
- Rows: 8 | Yield: high
- Evidence:
  - dm-repeat (every node that heard attempt 1, incl. destination, drops repeats)
  - via-3.5 (retry timer 40 s fires before measured 1-4 min round trip)
  - up#1168 (loss behind first relay never recovered)
  - dm-4 (ARQ repairs only first-hop loss, never a lost ACK)
  - DM-01 (re-flood dies in dedup ring of every node that heard original)
  - P2-pn (retry only repairs first-hop loss)
- Draft:
  - **A retransmission that carries the flood-suppression key is suppressed by the flood:** with msg_id-only dedup, every relay and the addressee that heard attempt 1 discards attempts 2..n, so the retry repairs only loss on the first hop, wastes airtime, and (when the ACK was the lost frame) can never repair delivery because the duplicate is also dropped without re-ACK. The same id is used for two jobs: loop suppression and transport sequence (dm-repeat, via-3.5, DM-01, P2-pn, dm-4). *Check:* trace one retry through a relay's dedup gate and the destination's; if the identical id is dropped, the retry design is void. Require a retry key distinct from the dedup key (counter bits, fresh id with stable logical number) and a retry timer longer than the measured round trip (quiet 1 min, loaded 4 min).
- Grep:
  ```
  is_new_packet|MAX_RETRANSMIT|updateRetransmissionStatus
  ```

### D1-06 Fresh-id or coded retry: ACK no longer matches, server and old nodes count copies, dedup window shrinks

- Home: §15.4 Deduplication Safety
- Status: new
- Rows: 20 | Yield: high
- Evidence:
  - dm-5 T1 (fresh id per retry breaks ACK-to-ring match; ladder runs after delivery)
  - M2 (latest-only outbox misses ACK for earlier attempt)
  - dm-s1-F3 (every attempt re-uploaded to server as new message; up to nine copies)
  - dm-store-F6 (fresh ids raise distinct-id rate, shrink safe window)
  - up#1168 lesson (commented-out mask would change first send on 3/4 of nodes)
  - PN-RETRY-DEDUP (old receivers show copy up to 4 times; server must mask)
  - mcapp routing (repeats with other id bypass dedup, hit content throttle)
- Draft:
  - **Changing the id per attempt moves the cost elsewhere:** (a) the ACK arrives for an id the outbox no longer holds, so every minted id per slot must be kept and matched (M2, dm-5 T1); (b) each fresh id is a new entry in every relay's count-based dedup ring, shrinking the window for unrelated traffic (dm-store-F6, T11); (c) a server or gateway that dedups by id sees nine messages and injects them in every region (dm-s1-F3, flood amplification row udp_functions.cpp:483-497); (d) older nodes and downstream apps show up to four copies unless they dedup on the masked core id (PN-RETRY-DEDUP, PN-05); (e) bit-coding schemes break on arithmetic detail (step-wise XOR cycles 01,11,00 so the third retry equals the original, test_pn_retry). *Check:* for a retry scheme list every consumer of the id (relay dedup, destination dedup, own-id table, server, apps, store nodes) and test each with original, retry 1..n and a retry mixed with old firmware; measure dedup-ring turnover before and after on production traces; cap total attempts (dm-store-F2: about 1170 frames per DM per day without a cap).
- Grep:
  ```
  pnOwnTxLookupId|dmOutboxLastIdForNnn|msg_id & 0xFFFFF3FF
  ```

### D1-07 A mask or compare rule applied at some compare sites only

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - up#1176 (three own-id lookups used the received XOR id; retry ACK lost)
  - HANDLEACK-1176 (same fold missing in upstream)
  - up#1168 pn-xor row (masking checkOwnTx would treat foreign repeat as own echo)
  - pn-xor collision (bit 10-11 mask on non-PN traffic misclassifies server ids)
  - app dedup (masked compare without time window merges messages after wrap)
  - bulk-F1 (retry-cap key drops `{nn`; fifth new "73" refused)
  - up#756 (group match by prefix: 208 matches 20)
- Draft:
  - **A normalisation (mask, fold, prefix, key reduction) is applied at some compare sites and not others:** the id fold from a retry copy back to the original id was applied to the ring lookup but not to the ACK matcher, the gateway server-echo check and the own-send table, so the ACK for a retry matched nothing (up#1176, HANDLEACK-1176); a mask that is right for personal messages is wrong for server-generated ids that run through all low bits (pn xor collision rows); a key that drops one field merges distinct messages (bulk-F1, kiss_rate retry-cap key); prefix compare accepts siblings (up#756, up#1157 indexOf). *Check:* when a compare rule changes, grep every comparison of that field (ring, ACK, UDP echo, store, server, app, rate limiter) and list which fold each applies; one shared function per identity; mask only the traffic class it was designed for; any masked compare needs a time window.
- Grep:
  ```
  msg_id\s*&\s*0x|checkOwnTx|indexOf\(
  ```

### D1-08 Message id wrap, reuse and clock-derived collisions

- Home: §15.3 Sequence Number and Window Safety
- Status: extends (the section covers HDLC mod-8/128 sequences, not a 10-bit mesh message counter shared by all frame types)
- Rows: 17 | Yield: high
- Evidence:
  - m5 (one counter for all frame types wraps within 24 h; 1000 ids in 50 s)
  - K-05 (counter 0..999, not 1023, because ACK suffix `{NNN` is `%03i`)
  - DEDUP-LAP-01 (id skips 100 per boot; wontfix; repeats hit neighbours' ring)
  - PONG-RX-01 (id replayed inside 100-slot window; ping dropped as duplicate)
  - GWACK-01 (two `millis()` reads: same ms gives same id; distinct id gives second frame)
  - BP-E5 (two BP frames in one ms collide in app dedup)
  - msgid_counter (restart at 0 after reboot replays ids neighbours still hold)
- Draft:
  - **Narrow, shared, restart-prone id counter:** a 10-bit counter incremented by every frame type, clamped at 999, restarting from stored state at boot, makes ids repeat within minutes on a busy node and again after a reboot, so legitimate frames are dropped as duplicates (m5, PONG-RX-01, DEDUP-LAP-01, 1368 reappearing ids and 867 wrap spans in adr-nc-importance-backoff). Persisting every increment costs a flash write per frame (test_msgid_counter: persist a high-water mark, advance at load). *Check:* compute the wrap period at the worst measured send rate and compare it with the dedup window; list every frame type that draws from the counter; check boot-time rewind after settings reset, downgrade and failed write-back.
  - **Id derived from the clock:** `millis()` as id gives equal ids for two frames in one millisecond, and 0 at rollover (CQ-02, BP-E5, GWACK-01, dm_outbox fork-main). Two copies that must be identical must come from one clock read and a byte copy; two frames that must be distinct need a monotonic allocator. *Check:* grep `msg_id\s*=.*millis`; decide per site whether same-id or distinct-id is the contract and test with the clock frozen.
- Grep:
  ```
  msg_id\s*=.*millis\(|node_msgid|msg_counter\s*=
  ```

### D1-09 Dedup window sized by entry count, so unrelated traffic rotates entries out

- Home: §15.4 Deduplication Safety
- Status: extends (section asks about ring wrap and "time-based expiry", not about the window being load-dependent against two opposite bounds)
- Rows: 12 | Yield: high
- Evidence:
  - dedup ring size 100 (changelog row 98: 112 returners, 1 genuine duplicate, 96 id reuse)
  - tx-pool-dedup-concept (count ring window 18-32 min at 70 slots; corridor 39.6..48.5 min)
  - adr-nc-importance-backoff (60 slots rotate in 14 min; ACK relayed 46x, accepted 52x)
  - RX-04 (key only msg_id: pre-sent future ids censor a station; replay after 70-100 frames)
  - CET-AGE-01 (ring has no time component; stale copy passes as first copy)
  - rm-protocol-10-11 (reboot clears RAM replay cache; relayed copies count as rejects)
- Draft:
  - **Count-based dedup has two failure bounds and a load-dependent window:** the ring must outlive the longest packet life in the mesh (measured 39.6 min on a loaded site: late copies are accepted and relayed again as "zombies") and must be shorter than the shortest id reuse (48.5 min: a larger ring drops legitimate messages). A fixed count gives windows of 18-52 min depending on traffic and board class (70, 100, 60 slots by RAM class, 63 % of the fleet below the corridor). Raising the count does not fix it. *Check:* compute window = slots / arrival rate for peak and median traffic per board class; require time-aged entries (about 45 min) with equal behaviour on every board; replay a production trace through the real ring (test_dedup_replay); check what survives a reboot (RAM ring, replay caches) and whether the key includes the source (RX-04: key on id plus source call).
  - **Fresh ids and gateway frames change the arrival rate:** see D1-06 and D1-10.
- Grep:
  ```
  MAX_DEDUP_RING|ringBufferLoraRX|is_new_packet
  ```
- Flags/tools: trace-replay test against the real ring; model check of window vs id-reuse bounds

### D1-10 Gateway/UDP ingress skips the dedup and own-frame checks the radio path applies

- Home: §15.4 Deduplication Safety
- Status: new
- Rows: 35 | Yield: high
- Evidence:
  - TM-31 / up#1115 4.3 (dedup gate read after own ring insert; 0 of 30 radiated)
  - up#783 Bug 2 (UDP path checked only 30-entry own table; feedback loop)
  - QRT-F7 (own message reflected by server after table wrap re-sent 311 s later)
  - UDP-04 (duplicate server position took second dedup slot, newid overcounted)
  - TXP-02 (own-call PN over UDP not in dedup ring; LoRa copy uploaded again)
  - RM-DUP (command on RF and server path ran rmCheck twice)
  - dm-s21-F5 / S&F wave 4 (server twins lack ping/pong exclusion; sibling tick missing)
- Draft:
  - **Parallel ingress paths drift:** the same frame can arrive over LoRa, over the server UDP path on ESP32, over its hand-copied nRF52 twin, and over a second server leg. Each path needs the same gates in the same order: duplicate check before any insert (inserting first makes every frame a duplicate of itself: TM-31, TM-31-SELFDEDUP), the full dedup ring and not only the short own-send table (up#783, QRT-F7), own-call and own-source checks, ring registration for frames the gateway consumes (TXP-02, e7258f98), counters gated on "is new" (UDP-04), and the same type exclusions (dm-s21-F5, dm-s0-F2). A frame arriving on two paths (RF and server) must not execute a side effect twice (RM-DUP, CR-03). *Check:* build a table paths x gates (dedup gate, own-call, hop, filters, counters, ring insert) and diff the columns; run one twin test feeding the same frame through each path in the state the platform really has (gateway flag set, not the test default); write a regression with a frame that arrives on both paths.
  - **Gateway multiplicity:** with several gateways in range each injects every server frame under the same id; each dedups separately, so server texts cost 3.8 copies and own messages 6.4 (qrt multi-gateway site row). *Check:* state the injection policy (one gateway per site, overhear cancel, NBR gate) and verify it for server-injected slots (see D1-27).
- Grep:
  ```
  bUdpMsgIsNew|addLoraRxBuffer|stat_newid|checkOwnTx|is_new_packet
  ```
- Flags/tools: twin tests per platform; source pins for call sites

### D1-11 Hop-count handling: flag bits in the hop field, no clamp, gateway path skips the check

- Home: §14.4 MeshCom Protocol Safety (the hop-counter bullet)
- Status: extends (the section asks whether max_hop is enforced; not about masking, underflow or the gateway leg)
- Rows: 12 | Yield: high
- Evidence:
  - maxhop-wrap (0x20 ORed into max_hop; guard passes at nibble 0; borrow gives 15 hops)
  - befund-maxhop-unterlauf (17 wraps in 10 days in three field builds)
  - IDEE-04 (hop nibble 8-15 relayed as is; limit checked only for ACKs)
  - up#741 (UDP-to-LoRa path never checks or decrements max_hop; loops between gateways)
  - up#1311 (old firmware frames with hop 8-15 keep circling)
  - K-08 (#1148 let hop counter run to 15; loops over 7 relays)
  - RX-05 (attacker sets nibble 15; no clamp to local max)
- Draft:
  - **The hop field is a 4-bit counter that other code ORs flags into:** `max_hop |= 0x20` for an app-offline flag made the guard `max_hop > 0` true at nibble 0, and the decrement borrowed 0x20-1=0x1F, which encodes as 15 hops (maxhop-wrap). *Check:* every guard on a packed field masks the field it tests (`(max_hop & 0x0F) > 0`); flags live in their own bool; clamp the received nibble to the local maximum before the decrement (IDEE-04, RX-05, relayHopNext); unit-test hop 0, 1, 7, 8, 15 and a flag bit set.
  - **Gateway leg:** when a gateway feeds a server frame to RF it does not decrement or check the hop (up#741, up#742 closed, PR 1148 later says gateways deliberately do not decrement), so a message crosses more relays than the sender allowed and loops between gateways (own call twice in the path). *Check:* decide and document whether the server leg consumes a hop; test a frame with hop 0 coming from the server; verify loop detection also covers the injected path. Also check default hop budget against the longest expected chain (max_hop_text 4 is exactly a 5-node chain).
- Grep:
  ```
  max_hop|MAX_HOP_LIMIT|relayHopNext|rly_hop
  ```

### D1-12 Gateway-injected frames pollute neighbour, topology and routing state

- Home: NEW SECTION "Gateway and Server Bridge Safety" (place after §15.4)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - nbr_matrix column 0 (gateway echo made sender a direct neighbour in 44 of 46 snapshots)
  - nbr_matrix text edges (79 edges in 34 h, all ending at injecting gateways)
  - dm-store-T8 (path length 1 from server traffic: phantom neighbours)
  - RM-GWRELAY (rule keyed on server flag dropped every relayed command)
  - DM3-F2 (`!msg_server` gate excluded every gateway-touched DM from store)
  - up#785 (relay's RSSI/SNR overwrote the original sender's entry)
- Draft:
  - **The on-air "server" bit cannot tell injection from relay:** a gateway puts server frames on RF with path `<server path>,<gateway>`, and also sets the bit on every frame it relays. Any state derived from RF reception (neighbour matrix, heard-directly flags, path-length-1 tests, link edges) that ingests such a frame records receptions that never happened (nbr matrix rows, dm-store-T8), and any rule that trusts the bit as "came by server" or "RF only" misfires (RM-GWRELAY, DM3-F2, 4 RF hooks). Relayed frames also carry the relay's signal values, not the sender's (up#785). *Check:* for each consumer of RX-derived state list which frames can reach it that were not received by radio; write column/row only on the receive step; test with the path X,GW,Y shape; do not rely on the bit for security or topology decisions; record the last hop only for text frames from the server.
- Grep:
  ```
  msg_server|nbrNoteFrame|updateHeyPath|mheardLine
  ```

### D1-13 Gateway upload copy: first-copy-wins consumers, anonymous receiver, own echo not uploaded

- Home: NEW SECTION "Gateway and Server Bridge Safety" (place after §15.4)
- Status: new
- Rows: 23 | Yield: medium
- Evidence:
  - GW-01 (bare self-upload arrives 3-8 s before enriched copies; first-copy consumer keeps it)
  - HEY-UP-01 (upload carried signal report but not receiver; 44 % had no receiver)
  - DEF-GWLINK (gateway-to-gateway links never reached feed)
  - up#1208 2.1 / b243af16 (own-HEY echo went to own-echo branch, never uploaded)
  - heardIcheck (gateway forwarding foreign HEY also calls insertOwnTx; gate by origin)
  - via-7 (uploader no longer named in one-element-path HEY frames)
- Draft:
  - **The upload copy is a different frame from the relay copy and has its own invariants:** a consumer that keeps the first record per id loses data when a bare copy beats the enriched copies (GW-01); an upload without the uploader's call yields reports with no receiver, so no link edge can be formed (HEY-UP-01, via-7, DEF-GWLINK); an own-echo branch that recognises the frame but uploads nothing hides the gateway's own neighbourhood (b243af16, hey_echo_upload); mutating the shared path before the relay branch triggers own-call loop detection and stops relaying (HEY-UP-01 constraint). *Check:* encode the upload from a local copy; list for each upload branch which fields the consumer needs (receiver, signal report, path >= 2 elements); gate "echo of own frame" on origin (source == own call), not on `heardIcheck >= 0`; test that no frame uploads twice and none is missed.
- Grep:
  ```
  addNodeData|encodeHeyUpload|appendUploaderToPath|heyEchoShouldUpload
  ```

### D1-14 Routing claims that the relay behaviour refutes: via, path table, symmetry

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - dm-store-F1 (design said via makes retry directed; every relay overwrites the path)
  - via-3.3 (multi-hop VIA list dies at first relay; floods from hop 2)
  - via-3.1 (PATH table keeps shortest path of 12 h, RAM only, never read by TX)
  - via-3.2 (5-12 dB RSSI/SNR asymmetry between directions of one pair)
  - via-3.4 (source-route chain sums queue latencies, flood takes the minimum)
  - MC5-6 (server frame kept destination path with via from another region)
- Draft:
  - **A source-route or reverse-path design that the relays do not honour:** if each relay rewrites the destination path from its own configuration, a via list is a corridor property and a single point of failure, not a directed route; a path learned from HEY frames is one direction, the shortest of 12 h, and not fresher information; reversing a path assumes link symmetry that measurements deny. *Check:* before accepting a routing feature, trace the frame through two relay hops in the code and confirm the field survives; check that route state is read by the TX logic at all; check asymmetric links and that stale entries age out; compare source-route latency (sum) with flood latency (minimum).
- Grep:
  ```
  checkVia|checkMesh|msg_destination_path|updateHeyPath
  ```

### D1-15 A mesh-off switch covers the relay path but not other transmit origins

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - up#1157 2 (via branch returned hard true; node relayed despite `--mesh off`)
  - 45e411d4 (`--mesh off` not honoured on via paths; indexOf prefix hit)
  - BL-01 (policy per traffic row undocumented; gateway DM-ACK and custody still send)
  - RX-01-GUARD (relay guard covers relay path only; SendAckMessage reaches ring ungated)
  - test_mesh_policy_sites (source-pin: two relay gates, always-sent sites do not read the flag)
- Draft:
  - **A switch that disables forwarding must be defined per traffic class:** relay of foreign frames, own sends, gateway ACKs, store-node deliveries, nbr reports. Branches that return true unconditionally (own call in path) or that sit outside the guarded function keep the node on air (up#1157, 45e411d4, RX-01-GUARD, BL-01). *Check:* list every transmit origin and state whether the switch covers it; centralise in one predicate (`meshTxAllowed(class, mesh_on)`) and pin the call sites with a source test; verify with a bench node that nothing foreign is transmitted when off; token-wise compare of the call, never `indexOf`.
- Grep:
  ```
  bMESH|meshTxAllowed|checkMesh
  ```

### D1-16 Fixed-size own-id table shared by all own frames evicts entries still needed

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - own_msg_id[MAX_RING][5] (20-deep displacement ring; late ACK finds entry displaced)
  - ackticks-1 (delivery tick reverts within 14-85 min when slot rotates)
  - WEB-04 (echo after slot rotated out treated as foreign and uploaded twice)
  - QRT-F7 (gateway wraps the 20-entry table in about 10 min with forwarded server messages)
  - d751f4aa (stopped-set of 8 round-robin evicted live entries)
  - kiss ackmapPut (injects never consumed evict live DM mappings from 8 slots)
- Draft:
  - **State kept in a small round-robin table that unrelated traffic rotates:** the own-id table is written by texts, ACKs, positions, HEY, gateway forwards and beacons (beacons write inline, bypassing the insert helper, so a call-site grep of the helper misses them). Any later decision keyed on it (echo recognition, ACK match, delivery tick, own-origin gate, dedup of reflected server copies) silently fails once the entry rotates out, and decisions that treat "not found" as "foreign" misfire (WEB-04, QRT-F7). *Check:* compute the rotation time at worst-case traffic against the longest latency that reads it (measured round trips 1-4 min, up to 40 min); keep durable per-message state in a table with age, destination and its own capacity; size any "stopped" or "pending" set at least equal to the ring and `static_assert` it; treat "not found" as unknown, not foreign, where a second check exists (source call == own call).
- Grep:
  ```
  own_msg_id|insertOwnTx|MAX_RING|ackmapPut
  ```

### D1-17 Own transmissions not registered in the dedup ring: echoes counted as new

- Home: §15.4 Deduplication Safety
- Status: extends
- Rows: 8 | Yield: low
- Evidence:
  - DEDUP-OWN-01 (own position/HEY not in ring; 301 of 3142 NEW were echoes)
  - rca-dedup-double-new (own beacon, HEY, ping, pong, nbr, telemetry bypass the ring)
  - a9071cc7 (delivery's fresh id registered nowhere; returning copy counted new)
  - SNF-ECHO-01 test_msgstore_echo_sites (id must enter ring after successful enqueue)
- Draft:
  - **Registration asymmetry between frame kinds:** texts and ACKs enter the ring when sent, beacons and frames built by helper functions do not, so every relay echo is accepted once as new, counters DUP/NEW skew, and a frame the node itself created (store delivery) re-enters through another gateway as foreign (DEDUP-OWN-01, a9071cc7, glueDeliver). *Check:* list every frame builder and mark whether it registers its id in dedup and own-id tables; register after successful enqueue (not before: a failed enqueue would suppress the retry); where the decision is "documentation only" (rule 6.14), filter `OWN:e` in analysis.
- Grep:
  ```
  addLoraRxBuffer|insertOwnTx|RX_DEDUP_NEW
  ```

### D1-18 Counters and log fields that drift from what they claim to count

- Home: NEW SECTION "Delivery Status and ACK Semantics" (place after §15.4)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - setlog-F2 (gateway-injected frames never counted as newid; window formula wrong)
  - LOGAN-dup (DUP:d logged without STAT dup; diff 43 vs tolerance 12)
  - 507403c4 R0 (39 of 43 mismatches: echoes taking own-msg_id branch with no count)
  - F1-F4 (ack/rtt counted more than once per DM; att counted non-own TX)
  - RM1 txq double count (total added to per-priority counts; 10 vs 5)
  - 429aea68 (dedup balance not summed per reboot segment)
  - d6b1dcd4 (path split at every comma; 73 % of dumps called COLLISION)
- Draft:
  - **A counter or log token is attached to a branch, not to the event:** counters incremented in only one of several branches that handle the same event (own-echo, injected, new, duplicate), or by an event wider than the name, make later measurements void and false firmware defects appear (setlog-F2, LOGAN-dup, 507403c4, F1-F4, 304414f1-ack counted undecoded frames). Analysis tools that mis-parse the format fabricate defects (d6b1dcd4, 429aea68, TOOL-01/02). *Check:* for each derived formula (dedup window, delivery rate) list every branch that must feed its inputs and test the balance identity (NEW + DUP = RX) on a replay; tool changes need red-before/green-after fixtures; a measurement taken with a broken instrument is void.
- Grep:
  ```
  setlogCountDedup|stat_newid|dmStatNoteAck
  ```

### D1-19 TX ring depth and capacity computed from index distance, not occupied slots

- Home: §3.5 Queue Overflow and Lost Messages
- Status: extends (the section asks what happens when the ring is full, not whether "full" and "depth" are computed correctly)
- Rows: 13 | Yield: high
- Evidence:
  - BP-02 (depth iWrite-iRead counted freed holes: queued=19 with 3-4 real)
  - DJ8MEH-RCA (QRT episode ran 8 min on phantom depth)
  - qrt-4 (11 of 19 RING_DROP_NEW at 11 or fewer occupied slots)
  - TXP-HOLE (dead capacity behind a parked slot)
  - 2ce8872e / W1b (nRF52 evict-and-refill race; parked text ran CAD each cycle)
  - up#1238 1.4 (one waiting frame blocked slots behind it)
- Draft:
  - **A ring with a fixed write pointer and a parked head slot:** an entry waiting for an ACK (or starved at low priority) pins the read pointer; slots freed behind it are dead capacity, the ring reports "full" with half the slots free and drops new frames, and index distance reports a phantom backlog that triggers back-pressure for minutes (BP-02, qrt-4, TXP-HOLE). *Check:* depth and fullness count occupied slots, never `iWrite - iRead`; prefer a slot pool (free = length 0, claim with INFLIGHT status); tests: park a SENT head, free the ones behind, enqueue, assert acceptance and a true depth; add a drop counter per priority.
- Grep:
  ```
  txRingDepth|iWrite\s*-\s*iRead|RING_DROP_NEW|advanceIReadPastEmpty
  ```

### D1-20 Ring and slot state machines where length, status and index disagree

- Home: §3.5 Queue Overflow and Lost Messages
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - getNextTxSlot (checked length only; one msg_id sent 179 times)
  - up#793 (binary ACK set DONE but not len=0; 12 of 28 messages doubled on RAK)
  - up#714 BUG-01a (doTX freed every slot; retransmit mechanism dead)
  - up#714 BUG-01b (scan limited to iRead..iWrite; retransmit slots behind iRead)
  - 1f5521d9 (retry enqueued copy then freed original; full pool lost message)
  - MHD-01 (`bf_used()` throttle latches after first wrap; reverse mistake evicts new frames)
- Draft:
  - **Three fields, three owners:** `length`, `status` and the read/write index each decide whether a slot is live, sendable or free; a path that updates two of them leaves a state another reader interprets differently: a DONE slot with length > 0 is sent again (up#793, getNextTxSlot, 179 sends), a slot freed after TX leaves nothing to retransmit (up#714), a scan bounded by the indices misses slots behind the read pointer, a retry that enqueues before freeing loses the message when the pool is full (1f5521d9, txRingRearmRetry). *Check:* write the slot state diagram, every transition updates length, status and ownership in one critical section; scan the whole table; "claim" operations use a snapshot taken at enqueue (nRF52 race with the LoRa task); property test: no message transmitted twice after ACK, none lost with free capacity; a monotonic throttle predicate counts unread, not used (MHD-01).
- Grep:
  ```
  getNextTxSlot|RING_STATUS_|ringBuffer\[.*\]\[0\]\s*=\s*0|txRingRearmRetry
  ```
- Flags/tools: TLA+ model of the pool (txring model: dead sweep skip, redundant write order found)

### D1-21 Full TX queue and overloaded gateway feed: drop policy loses send-once frames

- Home: §3.5 Queue Overflow and Lost Messages
- Status: extends
- Rows: 14 | Yield: high
- Evidence:
  - RM-LOSTREPLY-01 (reply meets ring of prio-1 ACKs; dropped; sender noanswer after 171 s)
  - TM-31-RING (gateway fed faster than radiated; latency 78-310 s, then drops)
  - TM-31 / #568 (packet at shortest 4 s inter-arrival gap was the one dropped)
  - F5-9 (relay and own traffic share one drop-oldest ring; flood evicts own queued messages)
  - up#1337 (gateway UDP output sent twice; losses not counted)
  - RING_OVERFLOW logged only under debug
- Draft:
  - **A full queue with no eviction victim drops the newest frame, which is often the important one:** an own command reply or a user text meets a ring full of equal-priority ACKs and is dropped for good without any retry or server fallback (RM-LOSTREPLY-01, a91d0e1d). Allow the send-once own frame to displace the oldest lower-value entry (never a client's frame), and report the drop to the sender. *Check:* write the policy table priority x incoming priority x full (tail-drop, head-drop, evict) and test with a flood (test_txring_flood); every drop increments a counter and is visible outside debug builds.
  - **Gateway ingress faster than the radio can drain:** SF11/BW250 radiates one frame in seconds; 7 UDP messages in 45 s overran it (TM-31, TM-31-RING). *Check:* bound the injection rate or queue with its own backlog and drop-oldest policy; pace replay after server outage; count dropped frames.
- Grep:
  ```
  RING_DROP_NEW|RING_DROP_PRIO|RING_OVERFLOW|addTxRingEntry
  ```

### D1-22 TX priority class derived from a status field read at enqueue, and own frames classed as relays

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 18 | Yield: high
- Evidence:
  - P15 (own no-retry messages enqueued DONE classified relay prio; status fix-up raced doTX)
  - ab0a9045 (RM1 reply with status 0xFF read as relay; 4 of 9 replies lost)
  - LRF-2 (own position/WX/HEY at prio 4/5; 34 of 49 WX lost to TTL)
  - QRT-F8 (any DONE text slot classed relay prio 3; server DMs evicted first)
  - ab0a9045 dmTextNoRetransmit (did not match `{mcp}`; remote-control frame got full ladder)
  - KISS-prio6 (new priority class: unknown priority returns TTL 0 and relay CSMA values)
- Draft:
  - **Classification at enqueue reads state that is written afterwards or that means something else:** `0xFF` status marks "fire and forget" and is read as relay; own beacons share the relay class and starve behind busy traffic (age floors skip them); a new priority class that no table knows gets TTL 0 and relay timing (P15, ab0a9045, LRF-2, up#1247 1.2, KISS-prio6). *Check:* classification takes explicit origin (own, relay, server, client) and kind, is stored inside the same lock as the enqueue, and has a total switch over priorities (TTL, CSMA window, stats arrays [n], tools parsing p1..p5); replay real traffic through the classifier (test_txprio_replay); a predicate that lists "no-retransmit" commands must match every rewritten form (`{MCP}` vs `{mcp}`).
- Grep:
  ```
  getMessagePriority|addTxRingEntryOnce|dmTextNoRetransmit|MSG_PRIO_
  ```

### D1-23 Queued frames without maximum age, and wall-clock content that ages in queues

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 17 | Yield: medium
- Evidence:
  - TXP W0 ({CET} beacons sat 305-440 s; evicted by user messages)
  - BP-03 (starved prio-5 HEY pinned ring front for 10 min)
  - qrt-6,7,8 (server text sent after 437 s; no maximum age)
  - CET-restamp (beacon ages through server leg and queues; receiver lags 0.8-6.9 s)
  - {CET} time beacon (receiver without trusted clock takes the payload as is)
  - CET-SCATTER-01 (LoRa beacons could set clock ahead of NTP/GPS)
- Draft:
  - **No TTL per priority:** only one priority had an age limit, so stale beacons, ACKs and server texts left after minutes or never, and a starved entry pins capacity (BP-03, TXP W0, qrt-6; fix: TTL by class, rollover-safe, atomic under the ring lock). *Check:* every class has a maximum queue age (relay, position, ACK, server text, background); own send-once messages never age; test with a millis rollover.
  - **Content with an embedded time or deadline:** a time beacon carries its creation time; every queue it passes adds age, and a receiver without a trusted clock adopts the stale value (CET-restamp, CET-SCATTER-01, D2). *Check:* restamp at radio start from a trusted clock, accept only from a trusted rank, allow a beacon only to advance the clock; use monotonic time and subtraction, not comparison (`DM outbox expiry`).
- Grep:
  ```
  txRingAgeBackground|txring_ttl|CET_AGE
  ```

### D1-24 Channel-access hold re-armed by every received frame (starvation); back-off keyed to the wrong counter

- Home: §7.4 RF Denial of Service Resilience
- Status: extends (the section asks only whether CSMA exists and how retry/backoff behaves under load)
- Rows: 28 | Yield: high
- Evidence:
  - QRT-G (316 interruptions; head frame waited 60 s; counter measured the wrong thing)
  - QRT-ROOT (hold 3.0/4.5/5.5 s vs median gap 2.7 s; 41 % RX load sent 0.0 %)
  - ACK-AGE-01 (relay ACKs waited median 6 s, max 24.8 s; 20 s age floor only)
  - up#710 BUG#1-3 (OnHeaderDetect reset TX counters on every preamble)
  - NBR stage 2 case B (+20 s re-added on every re-arm; head blocking; 149 relays dropped)
  - nbr-wichtigkeit (each frame heard during backoff adds 6-9 s; best-connected node relays last, 109 s)
  - CSMA-01 (timeout armed at RX end before reply exists)
- Draft:
  - **Every reception, including CRC errors and deferrals, restarts the full hold:** on a busy channel with frames 2.7-3.7 s apart, a 3.0-5.5 s hold almost never completes; the queue fills, relays go stale, ACKs wait 6-25 s and the node transmits nothing for minutes (QRT-ROOT, ACK-AGE-01, up#1311). The escalation counter (`cad_attempt`) rises only on CAD busy, not on "never allowed to try", so it never escalates (QRT-G, qrt-9, QRT-F9a). The best-connected node, which should relay first, waits longest because each overheard frame extends its wait (nbr-wichtigkeit, 109 s median). *Check:* compute P(hold completes) from the measured inter-arrival distribution per class; require an age-escalated floor per priority (ACK earlier than text, never after own TX) and a pull-forward when a higher-priority frame is queued; the back-off counter must count what it is named for (starved re-arms, not busy CADs); a header-detect or RX callback must not reset TX state; log the real attempt value (`cad=` was always 0).
  - **Re-arm adds instead of replacing:** a case-B relay's +20 s was added on every re-arm and a held relay blocked everything behind it (NBR stage 2 case B). *Check:* one-time deadline from enqueue with a cap, skip held entries when selecting the next slot.
- Grep:
  ```
  csma_reset|csma_compute_timeout|cad_attempt|CSMA_AGE_STAGE|iReceiveTimeOutTime
  ```
- Flags/tools: replay of a captured trace through the CSMA model; TLA+ meshrelay

### D1-25 CSMA window armed once and not recomputed; stale armed priority and stale CAD result

- Home: §7.4 RF Denial of Service Resilience
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - CSMA-01 (RM1 reply enqueued 600 ms later; 7 of 9 first CADs busy)
  - CSMA-05 (armed priority persists across idle re-anchor; relay path jitter 0)
  - 68ee6dcf-csma (stale nRF52 CAD result used; busy back-off overwrites armed prio)
  - TXP-01 CSMA window (queuing a higher-priority frame does not shorten the window)
  - up#1311 (nRF52 CAD result 60-97 ms old when frame sent)
- Draft:
  - **Timing state computed from the queue head at one moment:** the window is fixed when armed, so a higher-priority frame enqueued later waits for the remainder; conversely, a priority armed earlier survives an idle re-anchor and a later low-priority frame inherits the short wait (CSMA-01, CSMA-05, TXP-01 CSMA window). A CAD result used at TX time that is 60-97 ms old is not a channel check (68ee6dcf). *Check:* re-arm on enqueue as `min(remaining, class window)`; reset armed state on every re-anchor; re-check CAD immediately before TX; test through the public enqueue function, not the internals.
- Grep:
  ```
  csma_timeout|csma_reset|StartCad|scanChannel
  ```

### D1-26 Channel access blind window: slot size below sense-to-TX time, frame lost on a busy CAD

- Home: §7.4 RF Denial of Service Resilience
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - CSMA-02 (slot 35 ms; measured blind window CAD start to TX 51/64/105 ms)
  - CAD-RXLOSS-01 (node loses the frame that makes its own CAD busy; RAK 7-11 of ~40)
  - CAD-4.35n (send gate fixed 4.5 s, no random; neighbours collided)
  - LB-hold (post-RX hold 0.1-1.5 s, below the longest frame)
  - CSMA age floor (aged prio-3 relay at 100-275 ms beats another node's fresh prio-1; hidden pair)
- Draft:
  - **Hidden-node and simultaneous-sense collisions come from timing constants:** two nodes whose random slots differ by less than the real sense-to-TX window both see "free" and transmit; a fixed timer without jitter makes neighbours ready at the same instant; a post-RX hold shorter than the longest frame lets a node transmit into the tail of a long frame; a node whose queue is non-empty and whose CAD reports busy drops to idle instead of receiving the frame it detected. *Check:* measure CAD start to TX per board and compare with the slot size; verify jitter on every path including relays (jitter 0 in CSMA-05); on busy CAD switch to RX; check that an aged low-class frame cannot pre-empt a fresh high-class frame of another node under saturation (replay and measure).
- Grep:
  ```
  CSMA_SLOT_SIZE|CAD_BUSY|CAD_DONE|StartCad
  ```

### D1-27 Overhear-cancel and suppress logic covers some slot kinds, not others

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 24 | Yield: high
- Evidence:
  - GWRX-01 (server slot DONE/kind g matched no scan; 21 % of src=g TX redundant)
  - GWRX-01b / 0281dce4 (fix made every server slot a sole-provider veto)
  - ACK-CANCEL-01 (queued relay ACK not cancelled when neighbour forwards first)
  - ACKCANCEL-2 (cancel-on-any-copy loses hidden originator behind relay B)
  - asymmetric-nodes Q2 (case-A relays never cancelled: 0 vs 67740; 24.1 % redundant)
  - LRF-4 ({CET} server slots always sole provider; 666/666 NEEDs)
  - up#216 (every gateway re-meshes the {CET} time signal)
- Draft:
  - **Suppression covers relay slots only:** the cancel scans filter on slot kind and status (`RING_KIND_RELAY`, not DONE/READY), so ACK forwards (kind OTHER), gateway-injected frames (status DONE, source 'g'), case-A relays and own beacons escape and the node transmits what a neighbour already sent (GWRX-01, ACK-CANCEL-01, LRF-3, asymmetric-nodes Q2, up#216). The naive remedy over-cancels: cancelling on any overheard id cuts off a hidden branch behind a bridge and lets an attacker silence a gateway by replaying the id first (GWRX-01 rejected (a), ACKCANCEL-2, late-dedup bridge scenario). *Check:* matrix of slot kind x scan (echo release, NBR cancel, dedup release, age sweep); every kind is covered or deliberately excluded with a rationale; cancel only on evidence that the uncovered set is empty (count equal-hop copies, veto when the sender's own neighbour set is non-empty); first ship in count-only mode and measure.
- Grep:
  ```
  RING_KIND_RELAY|RING_KIND_OTHER|nbrServerNeed|nbrCoverMask
  ```
- Flags/tools: TLA+ meshrelay (RedundantRelayBound)

### D1-28 Relay order ignores link quality: a loud-but-deaf node relays first

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - RELAY-ORDER-01 (first copy at one site 96 %, 25 % CRC errors, 24 % redundant relays)
  - asymmetric-nodes (noise floor -104 dBm node relays frames at SNR -17 as fast as any)
  - meshrelay (TLA+ properties DeafNotFirst and RedundantRelayBound fail today)
  - adr-nc-importance-backoff (small leaves send first; hub that could reach 12 sends last)
  - plan-relay-noise-hold (hold grows ~1.5 s per 10 dB noise via median of RSSI-SNR)
  - tools/berglog_sim (yielding station must cap hop budget at 1)
- Draft:
  - **Back-off order is priority then FIFO with the same window for all nodes:** nothing makes the best-placed node relay first or keeps a node with a high noise floor (heard widely, hears little) from relaying first and creating redundant copies and collisions. *Check:* look for any RSSI/SNR/noise or neighbour-count input in the relay hold; model the policy (TLA+ or simulation) with an asymmetric pair and assert properties "deaf node does not relay first", "redundant relays bounded"; a penalty must not starve the node (case-B lesson: cap per re-arm); an importance input (NC) is an unauthenticated self-report and counts who the node hears, not who hears it.
- Grep:
  ```
  relay_noise|nbrRelayNeed|getNetImportance
  ```
- Flags/tools: TLA+ meshrelay model; discrete-event simulation of relay policies

### D1-29 Neighbour and coverage inference from weak evidence drives relay cancel

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 28 | Yield: medium
- Evidence:
  - nbr wave 4 (72 of 96 CANCEL? rested on assumptions about one node)
  - SOAK0928-F5 (single stray path-token hit dropped a station from need)
  - SOAK0928-F6 (gateway flag set once, cleared only by row reset)
  - MC5-4 (one-sided MHeard count overstated neighbours)
  - nbr table pressure (43 of 46 snapshots full; 2 direct neighbours evicted)
  - nbr-matrix-two-verdicts (two verdicts answer opposite questions; compared as equal)
  - soak-F2 (flag flaps 126/122 times; foreign HG HEYs up to 199 min apart)
- Draft:
  - **A cancel decision is only as safe as the matrix behind it:** single hits, assumed neighbours, one-sided counts, a flag that never expires, evicted direct rows and mixed verdicts each make "everyone covered" false, so a needed relay is cancelled and the net splits. Unsafe direction = cancelling; safe direction = relaying extra (soak-F2). *Check:* require an evidence threshold (share of strongest edge, N hits, symmetry SNR) before an edge counts; every flag has refresh and expiry; evict non-direct rows first; keep the two verdicts typed separately (`<verdict>` vs `<meshneed>`); test with host replay of a captured night against the matrix (test_topo_shadow); document which direction each error costs.
- Grep:
  ```
  NBR_SHARE_PCT|NBR_FLAG_GW|nbrPlanRow|HatF
  ```

### D1-30 Feedback loops: the node's own output fed back as input

- Home: §7.4 RF Denial of Service Resilience
- Status: new
- Rows: 11 | Yield: high
- Evidence:
  - BP-11 (client fed node's own "QRT NOT SENT - " back; five prefixes, nine frames in 3 s)
  - F1 (KISS client ack sent as message; sender retries; junk acked: amplification)
  - dm-s0-F2 (relayed `{pong}{msgid}` copies parsed as DM; spurious `:ack` frames)
  - HEY-STORM (single stations 21 sendHey/s for 5-10 min; each call writes flash)
  - m6 (nothing acks an ACK: retransmit burns 3 TX)
  - sender L2 retries row (every attempt calls `save_settings()`)
- Draft:
  - **Any text the node emits can come back as a command:** a notice, nack, ACK or status string that a client, bridge, EXTUDP or KISS application reflects is parsed as new input, and the node re-prefixes or re-ACKs it; two nodes can ping-pong (BP-11, KISS F1, dm-s0-F2, EXTUDP getExtern accepting the nack shape). *Check:* every self-generated frame has a recogniser applied on every ingress (BLE, serial, EXTUDP, KISS, web) that drops the exact shape without sending; exclusions (ping/pong/ack) are one shared predicate, not copies; protocol design states what terminates every acknowledgement chain (nothing acks an ACK).
  - **A flash write or a beacon inside the send path multiplies a runaway:** each `sendHey()` did a `save_settings()` flash write plus ring entry plus UDP upload; each ack path stored a settings blob (HEY-STORM, M6, sender L2 retries, 27 flash writes per stored message per day). *Check:* no persistent write on a per-frame path (lazy persist, high-water mark); the runaway is rate-limited upstream (D1-32).
- Grep:
  ```
  bpIsOwnWording|save_settings\(\)|sendHey\(
  ```

### D1-31 Frame-type discriminator accepts too much

- Home: §14.4 MeshCom Protocol Safety
- Status: extends (section lists parser bounds, not type discrimination)
- Rows: 9 | Yield: high
- Evidence:
  - handleACK 0x41 (any text fragment starting with 'A' was an ACK; 5.7 % of 8741 field frames)
  - up#1102 1.11 (fragment queued prio 1, evicted heartbeat, flooded: source of ACK storms)
  - test_ack_phone_frame (foreign-id attribution; fallback layout on invalid char)
  - K-06 (ACK tolerance: old nodes relay ACKs truncated to 12 B)
  - up#1328 QA-RX-07 (frame with special destination as sender accepted)
  - up#1115 RX-01/TX-01 (unconfigured callsign XX0XXX relayed over four hops)
- Draft:
  - **Type decided by the first byte:** `payload[0] == 0x41` and a minimum length is also true for the first byte of any text or position fragment; each false ACK took a priority-1 slot, was entered in dedup and relayed. Validate a type with every field the form defines (a discriminator byte, hop range, length) and count rejects (ACK_REJECT). Likewise reject sources that cannot be real senders (special destinations `*`, `H`, `HG`, `TEST`; factory-default callsign) at RX and again at TX/relay. *Check:* run a corpus of real field frames (including CRC-failed ones) through each type predicate; list how many false positives; do not reject legitimate old-node forms (truncated ACK tail, bytes 10/11).
- Grep:
  ```
  isPlausibleAckFrame|isUnconfiguredCall|payload\[0\]\s*==\s*0x41
  ```

### D1-32 Triggered transmissions without a rate floor or airtime budget

- Home: §7.4 RF Denial of Service Resilience
- Status: extends (the section names abnormal traffic rate detection; no rule about floors on trigger paths)
- Rows: 24 | Yield: high
- Evidence:
  - FL-01 (unauthenticated EXTUDP datagrams drove ~20 beacons/s; 25146 frames in 21 min)
  - FL-02 (`--sendhey` command path unbounded)
  - HEY-STORM (single stations ~21 sendHey/s for 5-10 min; trigger not established)
  - KISS-RATE-01 (KISS injection 8/s with full priority and hop budget)
  - up#1247 1.1 (auto-ping to group every 60 s; 41 % of cluster transmissions)
  - instant beacon fix-of-fix (periodic beacon followed 1 s later; track cadence 30 s)
  - #1219 (WX companion frame doubles airtime; reverted)
- Draft:
  - **Every path that can trigger a transmission needs its own minimum interval:** the scheduler had a floor (trickle, 30 min cadence) but the command path, button, unauthenticated datagram handler and bridge did not (FL-01, FL-02, KISS-RATE-01), and a fix that gated one path missed its sibling (posinfo EXTUDP telemetry, instant beacon). Auto-ping validated only in one setter allowed group targets, so every foreign gateway ACKed (up#1247 1.1, PING-GROUP-ACK, LRF-W1a). *Check:* enumerate triggers of each beacon type (timer, button, console, BLE, JSON import, EXTUDP, KISS, server) and prove a floor at the shared sink function; validate stored settings at every entry (boot, BLE write, import) with one predicate; every new on-air frame states frames per hour per node (default and worst case), minimum interval and relay multiplication (REVIEW R4); for a regulated band note the duty-cycle comment is not enforcement (F8-9); set a token-bucket per source on relays (RX-05, F5-9).
- Grep:
  ```
  beaconShotAllowed|sendHeyShot|pingTargetValid|posinfoAutoSpacingOk
  ```

### D1-33 One dedup verdict gates display, relay and ACK; re-ACK needs its own rate limit

- Home: §15.4 Deduplication Safety
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - dm-8 T5,T6 (duplicate DM drops the re-ACK; ACK repeats have no stop condition)
  - P3-pn (duplicate PN dropped, not re-acked; lost ACK never repaired)
  - SNF-1 (re-ack rate limited 30 s; shown and forwarded once)
  - test_reack_limiter (unbounded re-ACK lets replayed frame become a storm)
  - ACK repeats stage 2.2 (blind bounded repeats rejected: nothing acks an ACK)
- Draft:
  - **Split the dedup verdict by consumer:** a duplicate copy must not be displayed or relayed twice, but a duplicate addressed to this node must still be re-ACKed, otherwise a lost ACK is never repaired. The re-ACK needs its own limiter keyed (source, number) with a window shorter than the retry interval (30 s; 60 s would swallow a 40 s retransmit) and seeded by the original ACK, otherwise a replayed frame becomes a re-ACK storm (test_reack_limiter). *Check:* three outputs from one gate (display, relay, ACK) are decided separately; test with duplicate-for-me, duplicate-for-other and replay; ACK repeats are bounded and have a stop condition.
- Grep:
  ```
  reack_limiter|SendAckMessage|dmDedupCheck
  ```

### D1-34 RX-window and half-duplex races: receiver deaf after TX or during processing

- Home: §15.1 Protocol State Machine Completeness (timer interactions) or NEW SECTION "Mesh Flooding, Relay and Channel Access"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - up#710 BUG#1-3 (RX restarted only after ~780 lines of processing; receive timeout discards pending packets)
  - up#728 (nRF52 `Radio.Rx()` at end of OnRxDone; same blind window)
  - DOC-01-RXLOSS (ESP32 ISR sets flag only; radio re-armed from loop; nRF52 SPI shared with W5100S)
  - RX-STALL-1229 (16 of 44 packets lost during web stalls)
  - up#1247 2.1 (intermittent deaf phases, 17 % of time, cause not stated; diagnostics only)
  - RX-01 (RX_TIMEOUT_FIRE restart undeferred; SX127x has no preamble IRQ)
- Draft:
  - **The receiver is deaf whenever the loop is busy or the RX restart is late:** re-arming reception from the main loop after a heavy handler, from a different task on a shared SPI bus, or with a platform-specific latch (SX126x IRQ masks that SX127x lacks) loses frames that look like channel loss. Measure packets lost per second of stall. *Check:* re-arm RX first in the done callback (copy the payload, then process); park received frames while a blocking send runs (RX_PARK_SLOTS); verify each IRQ/latch that the restart logic reads exists on every radio family and is cleared on every platform; add an RX-silence tracker with a priority order of end reasons.
- Grep:
  ```
  startReceive|Radio\.Rx\(|receiveFlag|RX_TIMEOUT_FIRE
  ```

### D1-35 Old nodes in the field mis-relay a new frame form

- Home: §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 9 | Yield: high
- Evidence:
  - K-03 (destination with `#` dropped by nodes under 4.36 and not relayed)
  - F-03 (old nodes are not only deaf, they are relay holes)
  - K-04 (version cutoff at 4.35p would hit 35 % of network, ~380 gateways)
  - K-07 (new notices as text falling through old parsers: `:stoNNN`)
  - IDEE-04 (old firmware keeps a hop error; old nodes still relay at airtime cost)
  - M4 (probe displayed as junk DM on old firmware)
  - up#1179 (compressed track frame without WIDE1-1 never repeated by standard digipeaters)
- Draft:
  - **A new on-air form must be tested against the oldest relays still in use:** relays re-encode frames, so in-band markers outside the id are stripped; a destination or source field outside the old callsign pattern is dropped, not relayed, which splits the net into islands; a new ACK length breaks old matchers; a new notice shows as chat noise (K-03, F-03, K-06, K-07, M4). Version cutoffs without numbers hit unknown shares of the fleet, and an unauthenticated version byte can be spoofed (K-04, hey-storm guard row). *Check:* for every new frame form run a host test and a bench test with the oldest supported image as sender, relay and receiver; list parsers (display, relay, ACK, standard APRS digipeaters) it falls through; behaviour guard first, version guard a release later; refuse flag-day changes.
- Grep:
  ```
  isUnconfiguredCall|WIDE1-1|node_fw_version|aprs_functions.cpp.*4\.35
  ```

### D1-36 Store-and-forward: own delivery returns as a new frame and reopens the slot

- Home: NEW SECTION "Store-and-Forward Node Safety" (place after §15.4)
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - SNF-ECHO-01 (28 copies of one DM in 7 h; own delivery returned via another gateway)
  - SNF-ACK-01 (ACK before store copy; late copy opened new slot; delivered twice)
  - up#1257 1.1 (same-text copy reset clock; hold never expired)
  - up#1257 1.2 (delivery's fresh id not in dedup ring)
  - SNF-GW (nRF52 store called from LORA task and loop task without critical section)
  - DM3-F6 (peer's hop-0 delivery seeds an entry on every listening store node)
- Draft:
  - **Store state machines must treat copies as no-ops after delivery:** a copy that arrives later by another gateway, a server echo, a retry or a peer store node's delivery looks like a new send and restarts the hold clock, skips the cooldown, or opens a new slot (SNF-ECHO-01, up#1257, SNF-ACK-01). Defences: a tombstone of (sender, acker, number) for an hour (32 entries); the delivery id enters the dedup ring after the enqueue succeeds; a path that already contains the own call is never stored; peer-delivery signature test runs before the store hook; copies during cooldown or ladder change nothing. Two store nodes with overlapping sets and nodes that do not hear each other can still deliver twice (SNF-ECHO-01b, up#1186 gaps). *Check:* event table {first copy, retry copy, echo of own delivery, peer delivery, ACK before copy, late copy after expiry} x slot state; test each; protect the table with the same lock on both tasks.
- Grep:
  ```
  msgstoreStore|msgstoreOnAck|glueDeliver|mboxPathHasCall
  ```

### D1-37 Store node holds and replays traffic of automated service stations or unscoped classes

- Home: NEW SECTION "Store-and-Forward Node Safety" (place after §15.4)
- Status: new
- Rows: 11 | Yield: medium
- Evidence:
  - WLNK-1 (stored Winlink replies replayed hourly; stale login challenges locked the operator)
  - 4d135b47 (ack form `ack<digits>` unknown to mboxClassify)
  - dm-store-F3 (verdict dropped four mandatory coordination caps; runaway amplifier)
  - dm-9 T12 (mailbox dedup on (source, NNN) over 24 h merges unrelated messages)
  - dm-store-F12 (replay of stale DM to server; wrong clock; group parsing as DM)
  - SNF-GW-01 (RM1 commands must never be stored)
- Draft:
  - **Custody service without class filters:** a store node that keeps everything near it replays automated challenge/response traffic, commands and ack forms it does not parse. Define which classes may be held (user DMs only; never service callsigns, RM1 commands, acks, group text), apply the rule at every ingress, bound deliveries per source (1 per 10 min, 3 maximum, 20 per hour) and compare payload, not only (source, number), over a window shorter than the id wrap. *Check:* enumerate sender/receiver classes and automatic replies; test replays after an hour; test that a store-and-gateway node does not replay stale DMs to the server.
- Grep:
  ```
  mboxIsServiceCall|mboxClassify|MBOX_ACK
  ```

### D1-38 Retry ladders: no total cap, timers shorter than path latency, retries bypass back-pressure

- Home: §7.4 RF Denial of Service Resilience
- Status: extends (the section lists "retry/backoff behavior under load" with no detail)
- Rows: 11 | Yield: medium
- Evidence:
  - dm-store-F2 (no total cap: about 1170 frames per DM per 24 h)
  - QRT-F2 (retries bypassed back-pressure; evicted 7 entries incl. 4 server texts)
  - M1 (5-min probe window contradicts median 30 s per hop, p99 286 s)
  - up#708 b3 (no retransmit limit; ring permanently full, endless repeats)
  - TXP-03 (`::{TEST}` is a PN to a callsign: nobody ACKs; 4 sends per text)
  - own-DM ladder on gateway (DMs already on the server still run full RF ladder)
- Draft:
  - **A retry mechanism needs an end, a clock and a gate:** a maximum number of attempts per message per day, intervals sized to the measured end-to-end latency (median 30 s per hop, 1-4 min round trip, p99 286 s), a check that the destination can ever answer (a group or a station that never ACKs gets the whole ladder), a skip when the message already reached its destination by another path, and the same back-pressure gate as new sends (QRT-F2, qrt-2). *Check:* for each retry loop write the worst-case frames per message and per node per day; test retry while the queue is refusing; test retry for a destination that never ACKs.
- Grep:
  ```
  MAX_RETRANSMIT|bp_state.refusing|RETRANSMIT_GIVEUP
  ```

### D1-39 Back-pressure signal derived from load that is not the sender's: false and sticky refusal

- Home: §7.4 RF Denial of Service Resilience
- Status: new
- Rows: 16 | Yield: medium
- Evidence:
  - BP-05 (old QRS rule depth > 1 sat on relay baseline depth 1-4; false QRS/QRV pairs)
  - 167 (idle gateway at depth 4 gave first typed message a QRS)
  - BP-04 (relay node rarely reaches depth 0; kept refusing after backlog drained)
  - QRT-M1 (refused 7 min 57 s, 6 min 57 s of it with 15 free slots)
  - QRT-F10 (KISS and RM untagged callers count toward back-pressure)
  - BP-10 (three regressions of the fix, incl. nRF52 loop-stack buffer)
- Draft:
  - **Hysteresis without a floor of your own traffic:** a refusal state keyed to total queue depth (relay, ACK, beacon, own) punishes the user for load they did not create, and one that closes only at depth 0 stays latched on a relay with steady traffic. Count the sender's own messages; open at a threshold well above the base load; close below a lower threshold after a quiet hold; exempt or tag internal producers (KISS, RM); keep it a pure state machine with injected time (test_backpressure). *Check:* replay baseline relay load and assert no notice; drive a user burst and assert one QRS, one QRT, one QRV per episode; a ring failure that is not congestion must not produce a congestion notice (bp-notice-invalid).
- Grep:
  ```
  QRS_MIN_USER_MSGS|QRV_HOLD_MS|bpEmitNack|onSend
  ```

### D1-40 "Server reached" and liveness state fed by events that do not prove it

- Home: NEW SECTION "Gateway and Server Bridge Safety" (place after §15.4)
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - up#1324 / GW-SRV-1324 (ISP down, WiFi up: flag set; neighbours skipped upload; nodes vanished)
  - UDP-03 (non-GATE/CONF/BEAT datagram refreshed heartbeat watchdog)
  - up#1233 (any LAN datagram kept watchdog fresh; warnings suppressed)
  - 6e2116e0 (existing timers cannot answer "is server reached")
  - DR-03 (nRF52 lacks warn stage; latch must clear in four live branches)
  - BF-hold (held text replayed once per BEAT loss; refuse list for RM1/ack/ping)
  - up#1324 black hole (gateway whose uplink is down stops forwarding RF frames)
- Draft:
  - **A boolean means "server reached" and is set by "has an IP address":** the gateway then marks relayed RF frames "already on the server", neighbour gateways skip upload, and nodes vanish from the map while the phone shows "server reached" (up#1324). *Check:* each liveness or reach flag is stamped only by the frame types that prove it (real server frames within a window) and every consumer (RF flag, phone ACK, watchdog, log) uses the same function (`gwLinkServerAlive`); a datagram with no source filter must not refresh a watchdog; latch variables are cleared in every branch that proves life; boot ordering guard; outage hold ring refuses non-text classes and replays paced.
- Grep:
  ```
  gwLinkServerAlive|hb_warn_logged|last_upd_timer|node_hasIPaddress
  ```

### D1-41 Gateway/UDP path skips routing and filter checks that the radio path applies

- Home: NEW SECTION "Gateway and Server Bridge Safety" (place after §15.4)
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - up#1290 / GW-DM-01 (third-party DMs and acks from server reached phone link)
  - GW-GROUP-01 (shape test CheckGroup accepts any group; foreign groups reached phone)
  - CHR-01-RELAYBYPASS (raw pre-decode bytes forwarded, bypassing decode-time filter)
  - PM-01-LEAK (queueExtern for every frame before destination extracted)
  - gateway GATE injection (injects PNs for foreign callsigns; no destination-known filter)
  - up#1316 1.4 (country-prefixed callsign rejected without reason)
- Draft:
  - **The server path forwards what the radio path would filter:** frames handed to the phone, EXTUDP clients, display or relay as raw wire bytes before the decode-time filter, or by a branch condition that tests the shape of a field rather than whether it is for this node. *Check:* one shared routing helper (`gw_phone_route.h`) for both paths and both platforms; deliver paths are rebuilt from the filtered struct while relay stays byte-identical; filters apply before any consumer including EXTUDP and uploads; test foreign group, foreign DM with `:ack` and `:rej`, prefixed call, `--nomsgall`.
- Grep:
  ```
  bBLELoopOut|CheckOwnGroup|CheckGroup|nopmother|queueExtern
  ```

### D1-42 Trickle and suppression counters that count relay copies or foreign origin

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 6 | Yield: low
- Evidence:
  - HEY-trickle (counts relay copies; capping relays at 1 makes nodes send more originals)
  - RX-06 (two fresh HEY per interval suppress own HEY on all non-gateway nodes)
  - F6 (suppression starved a gateway's own HEY)
  - HEY trickle design (interval doubles on SEND too; 6-17 HEYs in first hour)
  - BPF11 (own trickle HEY up to 480 s ages out in the queue)
- Draft:
  - **A Trickle-style suppression counter must count the right events:** counting every received beacon, including relay copies of the same origin and anything an attacker sends, lets two foreign frames silence the node, and a mitigation elsewhere (cap relays) flips the sign of the feedback. Gateways need a maximum silence. *Check:* what increments the consistent counter (origin, distinct, relay copy); a hard ceiling on silence of own beacon; the doubling interval has an upper and lower clamp (unbounded self-doubling or missing lower clamp is a permanent storm).
- Grep:
  ```
  trickle_consistent_count|TRICKLE_IMAX_S|hey_policy
  ```

### D1-43 Distance-vector or route-table state that counts to infinity (classic; no instance)

- Home: NEW SECTION "Mesh Flooding, Relay and Channel Access" (place after §15.4)
- Status: new
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history; general C/C++/embedded knowledge
- Draft:
  - **Learned routes that are refreshed by their own advertisements:** in a mesh that learns next hops or path metrics from overheard frames, two nodes that each advertise a route through the other keep increasing the metric after the destination disappears, and traffic loops until a hop or age limit stops it. MeshCom floods, so the closest instances are the PATH table (via-3.1: shortest path of 12 h, RAM only, not read by TX) and loop detection by own call in path (RELAY_LOOP_BLOCKED). *Check:* if a project adds learned routing, require a hop-count ceiling, entry age that is reset only by a fresh originating advertisement, split horizon, and a test that removes the destination node and asserts the metric is dropped within a bounded time.

## Part 2: Top patterns

**Echo release frees an own text that was never transmitted (TXP-01).** A gateway uploaded its own group text to the server and queued it for LoRa; another gateway put the server copy on air first, the first node heard it as an "echo", released the READY slot and never transmitted: 45 of 103 (and 50 of 118) own texts never left the originating gateway. The mirror failure (QRT-F1) ignored echoes on READY slots, so one message aired 7 times. *Check:* truth table slot state x event; every own text is transmitted at least once; release only after own first TX; exclude frames with own source. → §14.4 (D1-02)

**A retry that carries its own suppression key, or a fresh id the ACK no longer matches (dm-repeat, dm-5 T1, up#1176).** Same-id retries are dropped by every relay and the destination's dedup; fresh ids shrink the count-based dedup window, multiply server uploads and break ACK matching unless every minted id is kept. The fold from a retry id back to the original was applied at some compare sites only (HANDLEACK-1176). *Check:* trace one retry through relay dedup, destination, own-id table, server and apps; grep every compare of the id for the same normalisation; cap attempts. → §15.4 (D1-05, D1-06, D1-07)

**A count-sized dedup ring has two opposite bounds (dedup ring size 100).** Packet life up to 39.6 min, shortest id reuse 48.5 min, ring window 18-52 min by load and board class: late copies re-enter as "zombies", a larger ring drops legitimate messages (214 of 217 "returners" were id reuse). *Check:* window = slots / arrival rate per board class at peak; time-aged entries; replay a field trace through the real ring; key on id plus source. → §15.4 (D1-09, D1-08)

**Channel-access hold re-armed by every received frame (QRT-ROOT, ACK-AGE-01).** Hold 3.0-5.5 s against median gap 2.7 s: a hilltop node at 41 % RX load sent 0.0 % with 16-19 of 20 slots queued; relay ACKs waited median 6 s and max 24.8 s; the escalation counter only counted CAD busy, never "never allowed to try". *Check:* P(hold completes) from the measured gap distribution; age-escalated floor per priority; count starved re-arms. → §7.4 (D1-24)

**The gateway/UDP path skips what the radio path checks (TM-31, up#783, up#741, up#1290).** Dedup read after the frame's own insert (0 of 30 radiated), only a 30-entry own table consulted (server echo looped), no hop decrement (loops between gateways), foreign DMs handed to the phone. *Check:* table paths x gates, twin test in the platform's real state, regression with a frame arriving on both paths. → new section Gateway and Server Bridge Safety (D1-10, D1-11, D1-41)

**A hop field with flags ORed in (maxhop-wrap).** `max_hop |= 0x20` passed the guard at nibble 0 and borrowed to 15 hops; 17 wraps in 10 days. *Check:* guards mask what they test, flags in their own bool, clamp before decrement, test hop 0/1/7/8/15 with flag set. → §14.4 (D1-11)

**Storms come from untriggered paths and from the node's own words (HEY-STORM, FL-01, BP-11, ACK 0x41).** 25,146 position frames in 21 min from an unauthenticated EXTUDP datagram; a 'A'-initial text fragment accepted as ACK, queued prio 1, flooded (5.7 % of 8741 frames); the node's own "QRT NOT SENT - " notice re-fed by clients, stacking five prefixes; HEY storms with a flash write in each call. *Check:* floor at the shared sink of every beacon type; exact-shape recogniser for own wording on all ingresses; type predicate validated on a field corpus; no flash write per frame. → §7.4 (D1-30, D1-31, D1-32)

**"Server reached" fed by "has an IP" (up#1324).** ISP down, WiFi up: the gateway flagged relayed RF frames as already on the server, neighbours skipped upload, nodes vanished from the map and the phone showed "server reached". The same family: a watchdog refreshed by any LAN datagram (up#1233). *Check:* each liveness flag stamped only by frames that prove it, one function for all consumers. → new section Gateway and Server Bridge Safety (D1-40)

## Part 3: Proposed new sections

- **Mesh Flooding, Relay and Channel Access** (place after §15.4). Scope: how a store-and-forward or flooding mesh decides whether, when and in which order to transmit and relay. P-ids: D1-14, D1-22, D1-23, D1-27, D1-28, D1-29, D1-34 (alternative home §15.1), D1-42, D1-43. Intro: Every relay decision either adds a copy to a shared half-duplex channel or removes the only path to a node, so the failure is rarely a crash and almost always a distribution (airtime, order, latency). Audit each hold, cancel, class and ordering rule against the measured arrival rate and against the topology it assumes.
- **Delivery Status and ACK Semantics** (place after §15.4). Scope: what each status and acknowledgement proves, and which paths update which state. P-ids: D1-04, D1-18. Intro: A node reports "sent", "heard", "gateway-acknowledged" and "delivered" from different frames on different paths, and users act on them. Write the status lattice, then check every writer, every ingress twin and every counter against it.
- **Gateway and Server Bridge Safety** (place after §15.4). Scope: frames and state crossing between RF and a server or UDP side. P-ids: D1-12, D1-13, D1-40, D1-41 (also D1-10, D1-11 by cross reference). Intro: A gateway is a second ingress and a second egress with its own copy of every check. Drift between the RF and server paths, and flags that mean "touched by a gateway", account for a large share of the field failures.
- **Store-and-Forward Node Safety** (place after §15.4). Scope: custody, mailbox and replay of messages for absent stations. P-ids: D1-36, D1-37. Intro: A store node turns every delivered copy, echo and retry into a possible second delivery. State the event table against slot state and the classes that may be held.
- Existing sections extended without a new section: §15.4 (D1-05, D1-06, D1-07, D1-09, D1-10, D1-17, D1-33), §15.3 (D1-08), §14.4 (D1-01, D1-02, D1-03, D1-11, D1-15, D1-16, D1-31, D1-35), §3.5 (D1-19, D1-20, D1-21), §7.4 (D1-24, D1-25, D1-26, D1-30, D1-32, D1-38, D1-39).

## Part 4: Unassigned

- 30 rm-M2 (from: archive-defects-2): sender-side observability of RM lockout; belongs to a remote-command topic.
- 85 RM-STRIKE (from: backlog-1): strike counted before tag check; security topic.
- 119 CTY-02 (from: backlog-1): fix reverted because the upstream premise was false; workflow lesson.
- 123 OPT-D16 (from: backlog-1): mHeard list ordering; display.
- 126 TM-45 (from: backlog-journal-1): NTP reply not harvested on non-gateway nodes; time topic.
- 138 OPT-D5, 139 OPT-D6 (from: backlog-journal-2): audit premises rejected at review; refuted claims.
- 140 EXT-01 (from: backlog-journal-2): EXTUDP socket reset on empty buffer; network topic.
- 142 DM-15, 143 PN-03 (from: backlog-journal-3): nit and display only.
- 147 ETH-06xAppLink (from: campaigns-1): W5100S socket ownership; hardware bus.
- 174 POSINFO-LAG-01 (campaigns-2), 181 POSINFO-LAG-01 (from: campaigns-2): beacon timing trigger never fired; timer logic, not mesh protocol. Duplicate ids (two gatherers).
- 177 HMAC-WIN-01 (from: campaigns-2): host tool on Windows; wrong topic (tagged PROTO-MESH).
- 180 RX-DEAF-01 (from: campaigns-2): "details not stated"; RX window topic (see D1-34) but cannot be used as evidence.
- 191 TLM-03 (from: campaigns-2), 257 328e858a, 510 TLM-03: telemetry timer never sent; config topic.
- 243 NB-07a (from: formal-repo): NimBLE prepare writes; BLE topic.
- 267 1635ba56/BLK-01 (from: gitlog-2): blocked-call list race; concurrency topic.
- 308 up#217 (from: issues-1): cause not stated; unverifiable.
- 321 N-36 (from: issues-2): softAP start gate; wifi topic.
- 355 ACKCANCEL-3 (from: plans): settings bit availability; config topic.
- 410 F-11, 417 K-09 (from: quality): region/frequency rules; platform topic.
- 583 wave-plan practice (from: rest-2): workflow.
- 585 F4-6 (from: review-dir-1): seeded-CSMA test flaky by construction; test topic.
- 639 FLASH_STRUCT_VERSION, 647 bench-airgap, 648 extudp-instrument, 651 LAST-PONG-01, 652 PROD-LOCK-PING: config, bench or ping-budget topics.
- Spot-check list: (a) 164/239 LB-retx and MC4-relay-ack describe the same claim from two gatherers (campaigns-1, formal-libs); both counted in D1-01. (b) 364 up#742 says PR "closed, not merged" and cites "PR 1148 states gateways deliberately do not decrement", while 311 up#741 reports the missing decrement as a bug; the hop policy on the server leg is contradictory between rows (D1-11 states both). (c) 224 (dedup ring "stay at 100") versus 522, 458, 560, 637 (ring too short at 60/70 slots): consistent only if the size is per board class; check. (d) 11 maxhop-wrap says "OR is masked out in encode so it never worked" while 563 says UDP paths still OR it and 17 wraps occurred; confirm which build range is affected. (e) 128 FL-01 and 600 (beacon_rate.h row) describe one incident; each counted once in D1-32. (f) Rows contain station callsigns and site names; they are omitted from the Draft text.

## Part 5: Coverage ledger

rows in topic file: 649; assigned: 617; unassigned: 32; patterns: 43 (new 32, extends 11, covered 0). Rows: 0 for D1-43 (classic, no instance).
