# Relay strategy: "Relay-Prioritäten & Flooding" (HB9VQQ) checked against our plan

**Status:** 2026-12-17, third check (version 1.9). Second check: 2026-12-11. First check: 2026-09-20,
`docs/archive/Relay-Prioritaeten-Verdict.html`.

**Source:** HB9VQQ, [Relay-Prioritäten & Flooding](https://meshcom.hb9vqq.ch/relay-prioritaeten.html), version 1.8 of
21.09.2026, a private analysis published on [meshcom.hb9vqq.ch](https://meshcom.hb9vqq.ch). It is announced for further
publication under the working title "Ist es sinnvoll, dass jeder Knoten weiterleitet?".

## Result

- **The core claim holds, and it is ours too.** Flooding gets cheaper when fewer nodes relay, not when the same
  nodes relay in a different order.
- **The staged proposal (M0, M1, M2) is already built and in the field.** It runs on every release node, shipped since
  `v4.40a.10.28`, and is part of the official firmware (upstream `dev`, merged in #1238).
- **Two of its building blocks are superseded.** Ordering by network importance Σ(1/NC) was replaced by a per-frame
  decision. MPR and a fixed backbone were evaluated and dropped for MeshCom 4.
- **MeshCom 5 goes further.** It ends the flooding of most personal messages instead of trimming it, and it adds
  a compact binary frame and its own radio profile.
- **Our own check of his denser cluster, Florence, confirms our objection to MPR.** On the real, one-directional
  links from the map, an MPR relay set no longer reaches 6 to 11 % of the stations that plain flooding reaches.

## What the article proposes and where it stands

| Article                                                                                                       | Our plan                                                                                                                                                                                                                                | State                                                                                                                                                             |
| ------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **M0:** count only how often a relay could be dropped                                                         | `--nbrrelay count`: per queued relay, which neighbours still need the frame and which depend on this node alone; counters in `--info` and on the web page                                                                               | built                                                                                                                                                             |
| **M1:** drop the own relay after hearing a downstream neighbour repeat it; never if a neighbour hears only me | `--nbrrelay on`: a queued relay is cancelled only when the repeats actually heard cover every neighbour that still needs the frame. A relay that is the only source for any neighbour is never cancelled. Missing knowledge means relay | built, forced on in release builds since `v4.40a.10.28`. Stricter than M1: the veto covers every neighbour nobody else reaches, not only neighbours with one link |
| **M2:** drop parallel redundant relays using a neighbour table learned from traffic                           | neighbour matrix: "who has heard whom" learned passively from paths and HEY reports, edges counted and aged; the coverage check of M1 runs on it                                                                                        | built (MeshCom 5 topology campaign, stages 1 to 3)                                                                                                                |
| **Σ(1/NC)** importance as send order underneath                                                               | ADR 02 (`adr-nc-importance-backoff.md`) had exactly this. Superseded: the reported neighbour count is off by up to a factor of 10, and the field run showed that the wait restart at every received frame dominates any slot order      | superseded by the per-frame decision below                                                                                                                        |
| **MPR** (OLSR multipoint relays)                                                                              | dropped: needs two-hop neighbour lists on air, costs airtime, and decides on links the matrix cannot see (see the Florence check)                                                                                                       | dropped for MeshCom 4; elected relays in cities stay a later concept idea                                                                                         |
| **Fixed backbone** (connected dominating set, as in HAMNET)                                                   | backbone layer on its own channel or SF, and point-to-point link stretches, are roadmap ideas (`mesh-evolution-concept-20261021.md` 4.5, 4.12)                                                                                          | parked, speculative                                                                                                                                               |

### The per-frame decision that replaced Σ(1/NC)

- **Case A, sole provider:** some neighbour gets the frame only from this node. The relay goes out early, is never
  cancelled, and its wait stops restarting after 8 s.
- **Case B, redundant:** every neighbour that needs the frame can get it from someone else. The relay waits 20 s
  longer and is cancelled once the heard repeats cover the need.
- **Why not an importance order:** on our gateway the best-connected neighbour repeated a frame 109 s after the first
  copy (median), because every frame it heard restarted its wait. A slot order of a few hundred milliseconds cannot fix
  that; capping the restart can.
- **Mixed fleet:** a node needs no partner with the same firmware. It also cancels against repeats from old firmware,
  so the gain grows with every updated node.

### Field history of `--nbrrelay on`

- **Early `v4.40a` builds shipped it off.** Mountain nodes, which hear very many neighbours, ran into trouble.
- **Since `v4.40a.10.28` it is forced on** in every release build and cannot be switched off (release lock).
- **The field results since then are clearly positive.** That is why it stays on.

## Florence checked on the map

The article simulates a Florence cluster with 36 nodes and 150 links. We checked the region ourselves with the public
map data of [meshmap.oevsv.at](https://meshmap.oevsv.at) on 2026-12-11.

**Data**

- **Links:** HEY path segments of the last 7 days, Italian call area 5 (Tuscany) only: 187 stations, 1,240 links,
  all in one connected mesh. Median 9 neighbours per station, the three biggest hubs have 57 to 69.
- **Direction:** only 629 of the 1,240 links (51 %) were observed in both directions. Half of the links are one-way
  in the data. Part of that is real radio asymmetry, part is missing reports.
- **Nodes near Florence** (map box around the city, last seen within the day): 73 stations, 15 of them gateways. A third
  report 14 or more neighbours. Firmware: 27 on `4.41a`, 37 on `4.40a`, 9 on `4.35p` or `4.35t`.

**Simulation** (every station as source, a station relays once on its first copy, MPR selection by the OLSR greedy rule)

| Plan built on              | Links used on air    | Hop limit | Flooding: relays / reach | MPR: relays / reach | MPR reaches of flood |
| -------------------------- | -------------------- | --------- | ------------------------ | ------------------- | -------------------- |
| all links, both directions | all, both directions | none      | 186 / 187                | 38 / 187            | 100 %                |
| all links, both directions | real direction only  | none      | 151 / 152                | 33 / 136            | 89 %                 |
| two-way links only         | real direction only  | none      | 152 / 153                | 34 / 144            | 94 %                 |
| all links, both directions | real direction only  | 4         | 143 / 144                | 32 / 131            | 91 %                 |

**What it shows**

- **The saving is real in the model:** MPR cuts relays per message by about 78 %. That matches the article's 73 to 78 %.
- **The full coverage is not.** As soon as the links carry their observed direction, MPR loses 6 to 11 % of the
  stations that flooding still reaches. Planning only on two-way links softens it, but does not remove it.
- **This is the reason for our design.** A relay set chosen in advance decides on links nobody has seen. Our cancel
  decides on a repeat that was actually heard, and keeps relaying whenever knowledge is missing.

**Limits of this check**

- **The links are the union of 7 days, not a snapshot,** so the graph is denser than the mesh at any one moment.
- **HEY reports are thinned in dense areas** (trickle suppression); missing reports look like missing links.
- **The region filter uses the call sign area,** not geography. Foreign stations in the area are left out, and
  Tuscan stations elsewhere are counted.
- **The simulation ignores timing, collisions and the wait restart.** It compares relay sets, not airtime.

## What MeshCom 5 adds

The MeshCom 5 design (`docs/architecture/12-mc5-protokoll.md`, topology concept
`docs/meshcom5-topologie/meshcom5-topologie.html`) goes beyond trimming the flood. Several points are still open operator decisions in that document:

- **Targeted forwarding for personal messages:** the frame carries its route as 2-byte relay hashes, and only the
  named relays forward it. Only the first message to an unknown partner and every failure fall back to flooding.
- **Smaller frames:** a binary frame with 2 bytes per relay in the path instead of the ASCII call sign.
- **Own radio profile with SF10:** more capacity per channel, at a range cost that is measured before the switch.
- **Less beacon traffic (proposed):** HEY forwarded at most one or two relays far, longer HEY and position intervals.
- **Neighbour report from relays too:** today exactly the relays do not report whom they hear.
- **Auto-via for own positions:** designed, deferred until fewer than 20 % of the fleet runs `4.35p` or older.

## Our conclusion

- **No change to our plan.** The article confirms the direction we took in September.
- **Already done:** count first, then cancel only against a heard repeat, never cancel a sole provider.
- **Not pursued:** Σ(1/NC) order, MPR, an automatic backbone for MeshCom 4.
- **Next:** MeshCom 5, with targeted forwarding for personal messages as the next big saving.

## Third check: version 1.9 (2026-12-17)

- **Proposal 1 (relays and gateways report their neighbours too):** adopted as HN-RELAY-01. Every node sends HN now,
  HN stays at 15 min, decoupled from HEY. Added a truncated-report veto (TRUNC-VETO): a truncated HN ('+') also
  vetoes the symmetry assumption when our SNR of X is at least the weakest SNR X listed.
- **Proposal 2:** not adopted. Reasons in the answer document.
- **Proposal 3 (a gateway without server must not announce itself as gateway):** adopted as GWUP-01. After 65 s
  without a server frame the gateway announces "H", back to "HG" on the first server frame, at least 5 min between
  changes.
- **Group 9 (G9-01):** a neighbouring gateway no longer counts as served for a text to group 9, which is radio-only.
  Pinned to group 9, no setting. Gateway hold is now 3 x HEY interval (90 min); HEY trickle maximum 30 min.
- **Status:** implemented on fork-dev, bench pending, one upstream PR later.
- **Details:** [answer to HB9CU](antwort-hb9cu-relay-vorschlaege-20261217.md),
  [campaign](campaign-g9-hn-20261217.md).
