# TLA+ models

**Seven models of task, interrupt, peer and multi-node interleavings. Each proves properties of a model written by hand from the
C code named in `../manifest.json`.** Rules, commands and limits: [`../README.md`](../README.md).

> [!WARNING]
> **The committed [`RESULTS.md`](RESULTS.md) is older than the models:** 56 configurations of 2026-11-27, without
> `bletask` and `meshrelay`. Run `./run_tlc.sh --sany-all` first, then `./run_tlc.sh --all`.

## Models

| Model            | Subject                                                            | Configs | Notes                                                                |
| ---------------- | ------------------------------------------------------------------ | ------- | -------------------------------------------------------------------- |
| `bytefifo.tla`   | Byte ring with generation counters, drain reader, history reader   | 11      | `bf_reset`, `bf_detach`, `bf_attach` are not modelled.               |
| `extqueue.tla`   | Two-slot ring between the radio callback and the UDP flush         | 10      | `*_was_*` is the writer before the fix (F2-14).                      |
| `txring.tla`     | TX slot pool: enqueue, claim, finish, sweep, ACK scan              | 14      | Evictor and ACK mutations are judged by `NoSplice`.                  |
| `rxflags.tla`    | ESP32 radio interrupt flags against the loop                       | 8       | Properties include `Listening` and `TxArmed`.                        |
| `netconsole.tla` | Network console: handshake slot with generations, session takeover | 13      | One process per auth task, late steps of a preempted task.           |
| `bletask.tla`    | BLE host or callback task against the main loop, ESP32 and nRF52   | 12      | Write queue and session reset.                                       |
| `meshrelay.tla`  | Relay, dedup and ACK across several nodes with asymmetric links    | 15      | Candidate relay rule against a loud-but-deaf node; decision is open. |

## Configuration names

- `<model>.cfg`, `<model>_<platform>.cfg`: the design as it is in `src/` today. Every property must hold.
- `<model>_today_*.cfg`: a defect of today's code, expected red.
- `<model>_was_*.cfg`: a defect of an earlier design, expected red, kept as the record.
- `<model>_mut_*.cfg`: a deliberately broken design, expected red.
- `<model>_reach_*.cfg`: a reachability witness, expected red.
- Other names are sensitivity runs: a defence is removed and the property must still hold or break as stated in the
  file's first comment.

## Network console finding FORMAL-NETCON-MARK (confirmed and fixed 2026-11-26, #1339)

The slot takeover (F2-10-SLOT) stored the rx mark without checking the generation (`markRx` in `authTask`,
`src/net_console.cpp`). TLC confirmed all three predicted violations on 2026-11-26; the fix of the same day marks
and frees only while the task is the current holder, check and store under `s_hs_mux` (`netConsoleSlotMark`,
`netConsoleSlotMayFree` in `src/net_console_slot.h`, host test `test_net_console_gate`).

- **`netconsole.cfg`** is the code after the fix (`MarkGuard = TRUE`): every property holds, including the three
  below.
- **`netconsole_was_kickmarked.cfg`:** before the fix a preempted task woke late and overwrote the mark of the new
  holder with its own old generation. The new holder then looked silent and a third connection preempted it.
- **`netconsole_was_deadinstall.cfg`:** if that holder was already verified, it installed its shut-down socket as
  the session and closed the previous good session.
- **`netconsole_was_foreignshut.cfg`:** a holder that closed its socket but had not freed the slot yet was
  preempted. `accept()` had already reused the fd number, so `shutdown()` hit the new connection.
- **Reach:** all three needed LAN access to the console port and three connections in a narrow order. None granted
  a session without the password.

## Known gaps

- **`txring`:** the retry of parked own frames is not modelled. The ESP32 configuration has one process, so its
  race properties are empty by assumption (single writer, C-01).
- **`extqueue`:** one writer. The header names two contexts for the radio callback on nRF52.
- **`netconsole`:** the check-then-act window inside the accept path is one atomic step. Deadline arithmetic and a
  failing task creation are not modelled.
- **`rxflags`:** no liveness. `blind` counts packets lost in a restart, no property bounds it.
