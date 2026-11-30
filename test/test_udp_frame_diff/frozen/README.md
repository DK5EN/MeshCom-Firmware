# Frozen UDP frame handlers (FORMAL-02 differential reference)

Byte copies of the two gateway UDP receive handlers at `fork-dev` 3139a4d6
(git blob ids 1c459480.. for ESP32, 6cc11d2f.. for nRF52). The only edit is the
entry-point rename (`handleUdpFrame_esp32` -> `handleUdpFrame_esp32_frozen`,
`handleUdpFrame_nrf52` -> `handleUdpFrame_nrf52_frozen`, including the one
comment mention), plus WIRE-05 (WIRE-FIX-01, 2026-11-30): the BLE copy of a server text sets
`aprsmsg.msg_app_offline = true;` only while `isPhoneReady == 0` (as OnRxDone does) and restores the
previous value after the encode, instead of the no-op `max_hop | 0x20`. The live handler and both frozen
copies carry the same lines, so the differential keeps comparing everything else. The live handler also has the WIRE-02
`bFitsLora` gate (a frame over 245 bytes before the trailer is not queued for LoRa); the frozen copies do
not. The corpus and the generators stay below that length, so the differential does not see the gap. Do not edit them
otherwise; they are the reference the live handlers
are compared against by `native_udp_frame_diff` until the soak of the
consolidation is over (docs/udp-consolidation-20261127.md, step 5).

| File                         | sha256                                                             |
| ---------------------------- | ------------------------------------------------------------------ |
| `udp_frame_esp32.frozen.cpp` | `d3f315e0538b577e2ed911d2b2b0b88aef678ab9ce7056d5ae31ef7fdb5a1356` |
| `udp_frame_nrf52.frozen.cpp` | `395dda67e48b5f2413b0594600afebe97df8193b0fa2a896ecba45bea9ab64d7` |

Originals (before the rename):

| File                            | sha256                                                             |
| ------------------------------- | ------------------------------------------------------------------ |
| `src/esp32/udp_frame_esp32.cpp` | `36f58a8b7494e929cbaf12d872a290aaadf73ff77d5fd52d8e08118ca934c338` |
| `src/nrf52/udp_frame_nrf52.cpp` | `80a88aaf2fbcee416f497e4f306a69794a209aff14748a8f09d978bf8ec53a18` |

Check: `shasum -a 256 test/test_udp_frame_diff/frozen/*.cpp`.

The frozen files include live headers (`udp_frame.h`, `dedup_functions.h`, ...),
so a header change that alters their meaning shows up in the differential too.
