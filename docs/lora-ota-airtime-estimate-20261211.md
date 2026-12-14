# Firmware distribution over LoRa: airtime estimate (2026-12-11)

## Bottom line

- Distributing all current `.autoupdate` images one after another over an update group takes
  about **35 days** of fully occupied channel, without any packet loss. That is about 29 hours per
  image.
- Delta updates cut this to **about one fifth to one third**: 5 to 12 days for the full set,
  4 to 10 hours per image.
- Over LoRa this is only practical for single boards, not for the whole image set.

## 1. Image volume

| Source                              | `.autoupdate` images | Total                      |
| ----------------------------------- | -------------------- | -------------------------- |
| Upstream `icssw-org` release v4.41a | 29                   | 36,500,473 bytes (36.5 MB) |
| Fork `DK5EN` release v4.41a.12.10   | 28                   | 36,564,649 bytes (36.6 MB) |

- Per image 1.21 MB (`wireless-paper`) to 1.66 MB (`t_deck`, `t_deck_plus`).
- The `.autoupdate` files are zlib streams (header `78 da`); xz does not shrink them further.

## 2. Assumptions

- **Radio:** MeshCom defaults from `src/configuration_default.h`: SF11, 250 kHz, CR 4/6,
  preamble 8, explicit header, CRC on, no LDRO, 433.175 MHz (amateur band, no legal duty-cycle
  limit). Symbol time 8.192 ms.
- **Payload:** 149 bytes of binary image data per packet.
- **Hash:** 32 bytes (SHA-256) per packet, on top of the payload.
- **Protocol overhead** (frame layout from `REVIEW.md` R4):
  - 6 bytes header (type, `msg_id`, flag/hop byte)
  - source path 10 bytes at origin, plus 10 bytes per relay (`,<CALL>`)
  - destination group 5 bytes (number plus terminator)
  - trailer 9 bytes (`0x00`, HW id, MOD byte, 2-byte FCS, 4-byte trailer)
- **Frame size per transmission:** 211, 221, 231, 241, 251 bytes. The last one fits under the
  255-byte frame limit, and header plus payload (242 bytes) stays under the silent clamp at 245.
- **Duty cycle from 4 hops:** 4 hops mean 5 transmissions per packet (origin plus 4 relays). They
  are assumed to occupy the channel one after another, no spatial reuse.
- **CSMA:** about 0.2 s per transmission (mean random jitter plus one CAD slot, derived from
  `CSMA_SLOTS_0` and `CSMA_SLOT_SIZE` in `src/configuration_global.h`; not measured).

## 3. Full images

Airtime per transmission (Semtech formula): 2.08, 2.18, 2.23, 2.33, 2.43 s, together 11.25 s per
packet. With CSMA gaps 12.25 s per packet. Effective goodput about 12 bytes/s (0.1 kbit/s).

36.56 MB / 149 bytes = 245,401 packets.

| Variant                    | Total | Avg per image | `t_deck` (largest) |
| -------------------------- | ----- | ------------- | ------------------ |
| Airtime only, 32-byte hash | 32 d  | 27 h          | 35 h               |
| With CSMA, 32-byte hash    | 35 d  | 30 h          | 38 h               |
| With CSMA, 16-byte hash    | 33 d  | 28 h          | 36 h               |

A shorter hash saves only about 6 %. Preamble, path and the fivefold relaying dominate.

## 4. Delta updates

### Method

- Raw app binaries (`*.bin`) of four boards (`heltec_wifi_lora_32_V3`, `ttgo_tbeam`,
  `E22-DevKitC`, `t_deck`) from three upstream releases: v4.40a.11.14, v4.40a.11.22, v4.41a.
- Deltas built with [`detools`](https://github.com/eerimoq/detools) (sequential patch, made for
  microcontrollers), in two compressions:
  - `heatshrink`: tiny RAM footprint, realistic on ESP32.
  - `lzma`: smaller deltas, but much more RAM; whether it fits on ESP32 was not checked.
- Reference: the target binary compressed with zlib level 9 (same format as `.autoupdate`).

### Measured delta size

| Jump                                  | Board     | Full (zlib) | Delta heatshrink | Delta lzma | lzma/full |
| ------------------------------------- | --------- | ----------- | ---------------- | ---------- | --------- |
| 4.40a.11.14 → 11.22 (maintenance)     | Heltec V3 | 1,180,497   | 257,156          | 189,207    | 0.160     |
|                                       | T-Beam    | 1,240,686   | 258,510          | 189,768    | 0.153     |
|                                       | E22       | 1,236,772   | 256,287          | 187,944    | 0.152     |
|                                       | T-Deck    | 1,588,536   | 306,010          | 220,029    | 0.139     |
| 4.40a.11.22 → 4.41a (feature release) | Heltec V3 | 1,238,120   | 450,322          | 340,209    | 0.275     |
|                                       | T-Beam    | 1,296,834   | 450,423          | 342,000    | 0.264     |
|                                       | E22       | 1,294,024   | 454,130          | 345,083    | 0.267     |
|                                       | T-Deck    | 1,652,598   | 525,033          | 391,362    | 0.237     |

Rounded ratios used below: maintenance 21 % (heatshrink) / 15 % (lzma), feature release
36 % / 26 %.

### Distribution time (same radio assumptions, 12.25 s per 149-byte packet)

| Variant                 | Volume  | All 29 images | Avg per image | Heltec V3 |
| ----------------------- | ------- | ------------- | ------------- | --------- |
| Full image              | 36.5 MB | 35 d          | 29 h          | 28 h      |
| Maintenance, heatshrink | 7.7 MB  | 7.3 d         | 6 h           | 5.9 h     |
| Maintenance, lzma       | 5.5 MB  | 5.2 d         | 4.3 h         | 4.3 h     |
| Feature, heatshrink     | 13.1 MB | 12.5 d        | 10 h          | 10.3 h    |
| Feature, lzma           | 9.5 MB  | 9.0 d         | 7.5 h         | 7.8 h     |

## 5. What delta updates require

- **Exactly known source version.** A delta applies to one source binary only. With mixed
  firmware versions in the field, every (source version, board) pair needs its own delta; each
  additional source version multiplies the volume.
- **Released binaries as the base.** ESP32 builds are not byte-reproducible, so the delta must be
  built against the binary actually released, not a rebuild.
- **On the device:** the patch is applied from the running OTA partition into the other one; the
  ESP32 has room for that. nRF52 was not looked at.
- **Build tweaks** (stable linker layout, no changing date or version strings in the binary) would
  shrink deltas further. Not measured.

## 6. Not included

- **Packet loss.** Group messages carry no ACK. Missing packets need re-requests or FEC; a few
  percent loss extends the time noticeably, and a delta is useless until every packet arrived.
- **Other traffic.** Positions, texts and beacons share the channel. 100 % channel load by an
  update is not acceptable in operation.
- **Spatial reuse.** If distant hops may transmit at the same time, it gets faster, at best by
  about a factor of 2, assuming a chain without hidden-node collisions.

## 7. Comparison: MeshCore FUOTA

Source: [marcelverdult.github.io/meshcore_fuota](https://marcelverdult.github.io/meshcore_fuota/einfach.html),
pages `einfach`, `index`, `funk`, `sicherheit`, `kosten`, `tests`, read 2026-12-11. The firmware
source is closed; nothing below was checked against code.

### Verdict

The architecture is right and better than the flood model in sections 3 and 4. Its short times
come from small nRF52 images (about 300 KB) and a pinned toolchain. Applied to MeshCom's ESP32
deltas, the same scheme takes weeks per hop. Measured and calculated figures on the site do not
fully match.

### What it does well

- **Delta, not full image:** bsdiff against the archived release binary. Small release patches are
  10 to 35 KB. Confirms section 4: full images over LoRa are not practical.
- **Pull, not push:** each receiver requests exactly the missing fragments per block with a 2-byte
  bitmask. That solves the packet-loss problem left open in section 6, without FEC.
- **Hop-by-hop store and forward:** a node pulls from its neighbour, verifies every 4 KB page
  against the signed manifest, and only then offers it on. No fivefold relay cost per packet as in
  section 3; each extra hop costs about one page of delay.
- **Signing and rollback:** Ed25519-signed manifest, SHA-256 over source, target and patch, an
  8-byte hash per page. The new image is built in a second slot and confirmed only after a healthy
  test boot; otherwise rollback after 3 attempts.
- **Channel courtesy:** fixed 0.3 % airtime budget per node, lowest TX priority. Section 3 assumed
  100 % channel load, which is not acceptable in operation.

### Weak points and inconsistencies

- **Measured vs calculated:** 9 h 21 min measured for 145 fragments. At SF8 and 0.3 % about 15 h
  would be expected, at SF7 about 8.6 h. The measurement likely ran with a different radio setting
  than the SF8 mesh calculation next to it; the site does not say.
- **No real multi-hop field test:** no complete update has crossed a normal repeater yet. The
  Hamburg model ignores collisions, hidden nodes, normal traffic and packet loss.
- **Security gaps:** the Stage-0 loader checks no signature; the release image ships without an
  admin password; closed source, so the signature check cannot be verified independently.
- **Toolchain dependency:** a compiler change inflated a 32.6 KB patch to 219 KB.
- **Smaller errors:** the ticket is stated as 108 bytes but its fields sum to 104; 138 and 145
  packets are given for the same release; as-of dates predate the events described; the factory
  duty cycle of 10 % vs the fixed 0.3 % update budget is not explained.

### Applied to MeshCom (measured ESP32 deltas, Heltec V3)

Per hop, hop-by-hop transfer, MeshCom radio settings (SF11, 250 kHz), 149-byte payload, 2.08 s per
packet:

| Release type            | Delta  | Packets | Airtime | At 0.3 % | At 1 % |
| ----------------------- | ------ | ------- | ------- | -------- | ------ |
| Maintenance, lzma       | 189 KB | 1,270   | 44 min  | ~10 d    | ~3 d   |
| Maintenance, heatshrink | 257 KB | 1,726   | 60 min  | ~14 d    | ~4 d   |
| Feature, heatshrink     | 450 KB | 3,023   | 105 min | ~24 d    | ~7 d   |

- **Why MeshCom is slower:** ESP32 deltas are 10 to 20 times larger than their nRF52 patches
  (1.8 MB images instead of 300 KB, builds not reproducible, version strings in the binary).
- **Radio mode is a small part of it:** the same 211-byte frame takes 2.08 s at SF11/250 kHz with
  CR 4/6 and 1.85 s at SF8/62.5 kHz with CR 4/8, the European MeshCore preset "EU/UK (Narrow)".
  MeshCom is about 10 % slower per byte there, not half as fast.
- **Faster MeshCore modes:** with CR 4/5 the frame takes 1.19 s at SF8 (MeshCom about half as fast)
  and 0.67 s at SF7 (MeshCom about a third as fast). Preset values:
  [meshcoreeurope.org](https://meshcoreeurope.org/en/get-started/), read 2026-12-14; times from the
  formula in section 8.
- **Where it could fit:** the RAK4631 (nRF52). MeshCom's RAK image size was not checked.
- **Prerequisites for ESP32:** reproducible builds with a pinned toolchain and a stable layout
  first, then measure the deltas again.
- **New infrastructure:** MeshCom has no per-node keys and no signing chain today. Signing is
  allowed in amateur radio, encryption is not.

## 8. Reproduce

```sh
mkdir -p /tmp/delta-up && cd /tmp/delta-up
for t in v4.40a.11.14 v4.40a.11.22 v4.41a; do
  mkdir -p $t
  gh release download $t -R icssw-org/MeshCom-Firmware -D $t \
    -p 'heltec_wifi_lora_32_V3.bin' -p 't_deck.bin' -p 'ttgo_tbeam.bin' -p 'E22-DevKitC.bin'
done
```

Delta script (keep it outside the download directory, run with
`uv run --with detools python -I d.py /tmp/delta-up`):

```python
import io, sys, zlib, detools

base = sys.argv[1]
pairs = [("v4.40a.11.14", "v4.40a.11.22"), ("v4.40a.11.22", "v4.41a")]
boards = ["heltec_wifi_lora_32_V3", "ttgo_tbeam", "E22-DevKitC", "t_deck"]
for a, b in pairs:
    for bd in boards:
        src = open(f"{base}/{a}/{bd}.bin", "rb").read()
        dst = open(f"{base}/{b}/{bd}.bin", "rb").read()
        out = {}
        for comp in ("heatshrink", "lzma"):
            p = io.BytesIO()
            detools.create_patch(io.BytesIO(src), io.BytesIO(dst), p, compression=comp)
            out[comp] = len(p.getvalue())
        z = len(zlib.compress(dst, 9))
        print(f"{a}->{b} {bd}: full_zlib={z} heatshrink={out['heatshrink']} lzma={out['lzma']}")
```

LoRa time on air per frame of `pl` bytes (SF11, BW 250 kHz, CR 4/6, preamble 8, explicit header,
CRC on, no LDRO):

```python
import math

def toa(pl, sf=11, bw=250e3, cr=2, pre=8):
    ts = 2**sf / bw
    n = 8 + max(math.ceil((8 * pl - 4 * sf + 28 + 16) / (4 * sf)) * (cr + 4), 0)
    return (pre + 4.25) * ts + n * ts
```
