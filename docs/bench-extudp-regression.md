# EXTUDP bench regression — both directions, on real hardware

Tests the EXTUDP transport (`src/extudp_functions.cpp`, JSON over UDP `1799` / `EXTERN_PORT`) on
real hardware.

The assertion that matters is **liveness**. Datagrams arriving is the easy half;
what must not happen is the node dying while they do.

---

## 1. Where the pieces live

| Piece                                   | What it is                                                                                                      |
| --------------------------------------- | --------------------------------------------------------------------------------------------------------------- |
| `tools/bench/extudp_peer.py`            | the host end of the link: binds UDP 1799, timestamps every datagram, parses the JSON, detects heartbeat gaps    |
| `tools/bench/test_extudp_peer.py`       | its unit tests — loopback sockets only, no hardware (`python3 -m unittest tools/bench/test_extudp_peer.py`)     |
| `tools/bench/rak_harness.py`            | scenario `extudp`: drives the node over serial, asserts both directions, liveness and the soak tail             |
| `test/test_getextern/`                  | the cheap half, natively: `getExtern()` parsing incl. the boundary and transport-size vectors (`native_extern`) |
| `src/extudp_functions.cpp` (instrument) | two fork-only log lines `ext.rx` / `ext.tx` with the loop-task stack watermark                                  |

A run writes a summary JSON (`--out`) plus the raw console log
`rak_run_<stamp>.log` (and `.log.peer` for the LoRa peer node). The harness talks to the node over
USB serial; the nodes are listed in `tools/bench/fleet.json`.

---

The `[EXT]` console lines quoted below are the old wording: the harness translates the node's new log
lines back to it.

---

## 2. How to run it

Cheap half first — no hardware, no node:

```sh
pio test -e native_extern                       # getExtern() parser + boundaries
python3 -m unittest tools/bench/test_extudp_peer.py
```

Then the hardware probe. Run it from `tools/bench/runs/` so the logs land there:

```sh
# RAK4631 DK5EN-90, with the Heltec DK5EN-1 as LoRa source
python3 ../rak_harness.py --scenario extudp \
    --port <rak-port> --peer-port <heltec-port> \
    --soak-seconds 600 --out extudp_rak.json

# Heltec V3 DK5EN-1 as the ESP32 control (same shared code, different platform)
python3 ../rak_harness.py --scenario extudp \
    --port <heltec-port> --soak-seconds 120 --out extudp_heltec.json
```

The session handles both port families itself: `--dtr auto` (the default) turns
DTR **on** for `/dev/cu.usbmodem*` (the RAK's own CDC stays silent without it and
does not reset when opened) and **off** for a USB-UART bridge (which resets the
node on open — the harness then waits out the boot before the first command).
`--dtr on|off` overrides.

`extudp` is deliberately **not** part of `--scenario all`: it reconfigures the
node, may reboot it and carries a ten-minute soak tail by default, so it is asked
for by name.

Useful knobs: `--host-ip` (skip the auto-detection), `--ext-port`,
`--ext-start-timeout`, `--ext-trigger-timeout`, `--soak-seconds`,
`--soak-interval`.

**The node is left exactly as it was found.** The harness reads
`...EXTUDP on/off ...EXT IP x` and `--debug` before it changes anything and
writes all three back at the end, then re-reads `--info` to confirm
(`restore.matches_pre` in the summary). One caveat: `--extudpip none` _clears_
the field, so a node found holding the literal string `none` comes back with an
empty field — the same state to the firmware (`strlen < 7` disables the socket),
which is why the check normalises `none` / empty / the stray byte a cleared
buffer prints.

---

## 3. What is asserted

**Bring-up.** `--extudpip <host>` (host address auto-detected), `--extudp on`,
then wait for the `now listening` line — or, for a node already pointed at this
host, a datagram from it, because `startExternUDP()` prints its banner once and
then returns early while `hasExternIPaddress` is true. Only if neither shows up
does the harness reboot the node (order trap: gateway/Ethernet first, which
is exactly what the boot path does). The liveness baseline is taken **after**
that optional reboot, so the uptime and boot-line checks below cover the test
itself and nothing else.

**Send direction (node → host).** One trigger at a time, each asserting a
well-formed JSON datagram at the host **and** the matching `[EXT] Out:` console
line:

| Trigger          | Fired by                          | Expected datagram                                      |
| ---------------- | --------------------------------- | ------------------------------------------------------ |
| `sendpos`        | `--sendpos`                       | `src_type:"node"`, `type:"pos"`                        |
| `own_msg`        | `::{TEST}tm43 <n>` on the console | `src_type:"node"`, the marker text in `msg`            |
| `lora_from_peer` | `::{TEST}…` on `--peer-port`      | `src_type:"lora"`, `src` = the peer's call, the marker |

A trigger that logs `[EXT] Out:` but produces **no** datagram fails the run —
the node rate-limits the "send now" beacon to one
per 30 s; a `sendpos` that hits `[POS];shot;suppressed` is retried once after the
floor instead of being reported as a transport failure.

`sendpos` is reported as **SKIP** on a node whose own position is 0/0 with GPS
off (`--pos`): `PositionToAPRS()` returns an empty payload and `sendPosition()`
returns before it ever reaches `sendExtern()`, so the trigger cannot reach the
EXTUDP path on that node at all. That is a property of the node's configuration,
not of EXTUDP — which is why the position path is asserted on the control node
instead.

**Receive direction (host → node).**

- `{"type":"msg","dst":"TEST","msg":…}` → `[EXT] Inc:` on the console, then the
  node's own frame comes back out on the same socket (`sendMessage()` →
  `sendExtern(…,"node",…)`, `loop_functions.cpp:3798`). That echo is the proof
  the datagram reached the send path and is visible from the host, not only on
  the console; `[BP];notice` (ring depth), `RING_WRITE` and `OnTXDone` are
  collected as supporting console evidence.
- `{"type":"tele",…}` → either `[EXT] tele accepted:` with the push beacon that
  follows (or the rate-limit suppression line, which equally proves `sendPosition()`
  was reached), **or** the documented refusal — the `tele ignored` line a node
  with real sensor hardware (a BME280 here) must print instead. That refusal is
  a pass in its own right.

**Rejection vectors.** All seven of `extudp_peer.rejection_vectors()` — broken
JSON, missing `dst`, missing `msg`, `dst` 10 chars, `msg` 151 chars, a datagram
truncated mid-JSON, and one of the full `UDP_TX_BUF_SIZE` (255 B). Each must be
seen (`[EXT] Inc:`) and logged with a reason; UDP is lossy, so a vector that
never arrived is retried once — a vector that _arrived_ and was not logged is the
failure. **The 255-byte vector is deliberately sent last** (see section 4).

**Liveness — the part that catches the reported bug.**

- uptime strictly increasing from the baseline to the end of the run,
- no `[BOOT]` / `RESETREAS=` line after the baseline,
- no `HardFault` / assert / watchdog hit (the harness's `CRASH` regex),
- the console still echoing at the end,
- **and the UDP socket still alive**: one rejected probe datagram after the
  vector barrage must still show up as `[EXT] Inc:`. A node can be perfectly
  alive on the console with its inbound path dead — section 4 is exactly that case.

**Soak tail.** `--soak-seconds` (default 600) of traffic in both directions,
every `--soak-interval` (3 s). Every fourth datagram is a real message (the deep
path: `getExtern()` → `sendMessage()` → TX ring → `sendExtern()`), the others are
malformed and stop inside the parser — that keeps the inbound path under constant
load without putting a LoRa frame on the air every three seconds. `--sendpos`
runs once per rate-limit window. Afterwards: the same liveness check, the number of
inbound datagrams the node actually picked up, and the heartbeat sequence-gap
check. With `-D MC_TEST_HOOKS` the node emits a 500 ms sequence-numbered
heartbeat (`extudp_functions.cpp`) and a gap in `seq` dates a stall to the
millisecond; stock builds do **not** define `MC_TEST_HOOKS`, so `heartbeats: 0`
is expected and only a _gap_ is a failure.

---

---

## 4. Oversized datagrams

`getExternUDP()` reads at most 254 bytes. On ESP32 an unread rest keeps `WiFiUDP` from fetching any
further packet, so the function drops the rest (`UdpExtern.flush()`) and logs it. The oversized
datagram still fails as truncated JSON; the point is that the socket survives it. `EthernetUDP` on the
RAK discards the rest itself. The order of `rejection_vectors()` is pinned by a unit test for this
reason.

## 5. Stack headroom

The `ext.rx` and `ext.tx` lines carry `stack_hwm`, the lifetime minimum of free stack of the task that
runs the loop (words on nRF52, bytes on ESP32). It never rises; the moment it drops is the moment a
new deepest path was taken. The nRF52 loop task has 4 KB, and the gateway UDP-to-LoRa path and the
EXTUDP paths both come within a few hundred bytes of it. Re-measure after any change to either path.

## 6. Native coverage

`test/test_getextern` (`pio test -e native_extern`) carries the parser half, including the
`dst` and `msg` length limits, the 254- and 255-byte datagrams, truncated JSON and missing keys, so
hardware time is spent only on transport and stack.
