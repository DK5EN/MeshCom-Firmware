# 09 — Concurrency map

Which code runs in which task or interrupt, which state crosses between them, and how it is protected. Use it to put a
lock or an atomic exactly where there is concurrent access, and nowhere else. Source read on 2026-12-25; priorities of
library tasks were read from the library sources of the pinned platforms, not measured.

## 1. Execution contexts

### 1.1 ESP32 (reference: Heltec WiFi LoRa 32 V3, ESP32-S3, two cores)

| Context                                                  | Core       | Priority  | Stack     | What runs there                                                           |
| -------------------------------------------------------- | ---------- | --------- | --------- | ------------------------------------------------------------------------- |
| `loopTask` (`esp32loop()`)                               | 1          | 1         | 12288 B   | Almost everything: radio RX/TX, commands, web server, AppLink, KISS, UDP. |
| DIO1 ISR (`setFlagReceive`, `setFlagSent`)               | 1          | ISR       | ISR stack | Sets flags only.                                                          |
| NimBLE host task                                         | 0          | library   | 3072 B    | BLE server callbacks: connect, disconnect, `onWrite`.                     |
| `con_auth`                                               | 1          | 1         | 3072 B    | Net console login (`net_console.cpp`).                                    |
| `fwnet`                                                  | 0 or 1     | 1         | 10-12 KB  | Firmware update network jobs (`esp32/fw_update_net.cpp`).                 |
| lwIP `tcpip_task`, WiFi                                  | 0          | 18 and up | IDF       | Network stack; DNS callbacks (`esp32/mc_dns.h`).                          |
| Arduino event task                                       | 1          | framework | -         | `WiFi.onEvent` logging.                                                   |
| `audio` (T-Deck)                                         | 1          | 3         | 16 KB     | Sound playback.                                                           |
| `lora_task` (T5-ePaper only)                             | not pinned | 23        | 6 KB      | `checkRX()` and with it `OnRxDone()`.                                     |
| `gps_task` (T5-ePaper, T-Deck Pro), `a7682` (T-Deck Pro) | not pinned | 24 / 20   | 3 KB      | GPS UART, modem.                                                          |

The web server, AppLink and KISS over TCP have no task of their own; they are polled from `loopTask`. Instrumentation
builds add two tasks (`instr_probe`, `httrace`). The safeboot image is separate and shares no state.

### 1.2 nRF52 (RAK4631, T114, T-Echo, FakeTec; one core)

FreeRTOS with preemption and **time slicing off**. That does not mean equal-priority tasks only switch when the running
one yields: a task of equal or higher priority that wakes from a timed wait forces a switch, and every switch takes the
next ready task of the top priority. `loop()` can therefore lose the CPU to the `LORA` task at any instruction.

| Context                         | Priority | Stack | What runs there                                                            |
| ------------------------------- | -------- | ----- | -------------------------------------------------------------------------- |
| loop task (`nrf52loop()`)       | 1        | 4 KB  | Commands, scheduler, UDP, Ethernet, web server.                            |
| `LORA` task (SX126x-Arduino)    | 1        | 16 KB | Radio callbacks: `OnRxDone`, `OnTxDone`, `OnCadDone`.                      |
| FreeRTOS timer service          | 2        | 1 KB  | Radio timeout callbacks (TX timeout; RX timeout only with an armed timer). |
| Bluefruit callback task         | 2        | 3 KB  | BLE connect, disconnect, RX and settings callbacks.                        |
| SoftDevice tasks (`BLE`, `SOC`) | 3        | -     | SoftDevice events.                                                         |
| DIO1 ISR, button ISR            | ISR      | -     | DIO1 only wakes the `LORA` task.                                           |

The `LORA` task has priority 1, not 2: the library's macro `TASK_PRIO_NORMAL` is 1 and wins over the core's enum value.
All nRF52 variants set `RX_TIMEOUT_VALUE 0`, so `OnRxDone` does not arrive through the timer task.

## 2. The asymmetry

**ESP32: the LoRa path is single-context.** `checkRX()` and `OnTxDone()` are called from `esp32loop()`, the ISR only
sets flags, the NimBLE task hands phone frames over through a queue. Rings, CSMA state and the neighbour matrix need no
lock there. The exception is T5-ePaper, where `OnRxDone()` runs in its own high-priority task (section 4).

**nRF52: the same code is concurrent.** `OnRxDone()` runs in the `LORA` task while `loop()` works on the same rings. A
sequence without a yield is not protected (section 1.2), and `Serial.printf` yields when the USB buffer is full. Atomic
indices do not help: filling a slot and advancing the index must happen under one lock.

So every "make it atomic" change has to be judged per MCU family.

## 3. Shared state and its protection

| State                                     | Writers and readers     | Protection                                                                             |
| ----------------------------------------- | ----------------------- | -------------------------------------------------------------------------------------- |
| Radio event flags (ESP32)                 | DIO1 ISR, loop          | `std::atomic<bool>` (`receiveFlag`, `transmittedFlag`, `bEnableInterrupt*`).           |
| TX ring                                   | loop, nRF52 `LORA` task | `addTxRingEntry()` does slot choice, copy and index under a critical section on nRF52. |
| Phone rings (`phoneRing`, `phoneComRing`) | loop, nRF52 `LORA` task | Byte FIFO with its own lock on both platforms (`byte_fifo.cpp`).                       |
| Server upload ring                        | loop, nRF52 `LORA` task | Byte FIFO; generation and frame read and removed under one lock (`udp_drain.cpp`).     |
| Deferred ExtUDP send ring                 | radio callback, loop    | `ext_queue_core.h`: a busy slot is checked before it is touched (F2-14).               |
| Deferred display update                   | radio callback, loop    | Critical section on nRF52; nothing on ESP32 (same task).                               |
| CAD flags (nRF52)                         | `LORA` task, loop       | Atomics plus a critical section on both sides.                                         |
| BLE phone frames                          | BLE task, loop          | `bleQueue`; each item carries the session generation, stale items are dropped.         |
| BLE settings image (nRF52)                | BLE task, loop          | Staged with a sequence counter (`nrf52/ble_settings_stage.h`), applied by the loop.    |
| Neighbour matrix                          | `LORA` task, loop       | `NBR_LOCK()` (section 6).                                                              |
| Message store                             | radio callback, loop    | `MSGSTORE_LOCK()` (`msgstore_lock.h`).                                                 |
| Remote-management queue                   | radio callback, loop    | `RMQ_LOCK()` (`rm_queue.h`).                                                           |
| Net console socket                        | `con_auth`, loop        | Mutex; one handshake slot (`net_console.cpp`).                                         |
| Firmware update job state                 | `fwnet`, loop           | Spinlock (`esp32/fw_update_net.cpp`).                                                  |

## 4. Open points

- **T5-ePaper:** `lora_task` (priority 23, not pinned) runs `OnRxDone()`, so the "ESP32 is single-context" assumption
  behind all the no-op locks does not hold on this board. It is not in `default_envs`.
- **ESP32 BLE session flags:** `onConnect` / `onDisconnect` reset the session flags and set `deviceConnected` from the
  NimBLE task on the other core; these are plain or `volatile` variables.
- **nRF52 loop stack:** 4 KB, see N-22 in [08](08-defect-catalogue.md).

## 5. Patterns

Copy this shape for state shared with a callback (CAD flags in `nrf52/nrf52_main.cpp`):

1. Lock, copy **all** related fields into locals, clear them, unlock. A group is snapshotted as a group; per-field
   atomics would not give that.
2. Between lock and unlock only loads and stores: no allocation, driver call, logging or blocking.
3. Do the work on the copy, outside the lock.

The second good pattern is `bleQueue`: a small queue of a plain struct, non-blocking on both ends, that turns a
cross-task producer into a single-task consumer.

Do not repeat:

- making a ring index atomic as the fix for a buffer with two writers;
- `Radio.Send()` or anything with `delay()` inside `taskENTER_CRITICAL()` (use `vTaskSuspendAll()`: the tick keeps
  running);
- adding a lock on ESP32 for data that only `loopTask` touches.

## 6. The neighbour matrix (`nbr_matrix.h` / `.cpp`)

The single source for MHeard, path and neighbour data.

- **Lock:** `NBR_LOCK()` / `NBR_UNLOCK()` is `vTaskSuspendAll()` / `xTaskResumeAll()` on nRF52 (no task switch,
  interrupts stay on, nestable) and empty on ESP32 and in host builds. It covers both the equal-priority switch and
  preemption by a priority-2 task.
- **Contract:** every public function takes the lock, calls one internal function, releases, and only then logs. No
  logging, float formatting or call into another public function under the lock.
- **Granularity:** functions that walk the whole matrix (`nbrCheck()`, the log snapshot) lock per row, never for the
  whole sweep.
- **Deferred log (nRF52, `NBR_DEFER_LOG`):** relay decision lines are collected in a static buffer under the lock and
  printed after it; a generation counter detects a row layout change in between; a full buffer drops and counts.
- **Writers:** `OnRxDone()`, own beacons and the minute sweep in the loop, `--nbrreset`, and at boot `topoUiBoot()` on
  the boards with a neighbour table UI.
- **Readers:** MHeard and path views (`nbr_views.cpp`, web pages, commands, phone `MH` frames in `mh_phone.cpp`), the
  T-Deck tables, and remote management. The TX ring uses masks computed earlier and takes no lock.
- **Tests:** `test/test_nbr_matrix`, `test/test_nbr_views` (which also covers the deferred log path).

## 7. Rules

1. New state shared between contexts gets a row in section 3.
2. A new task on ESP32 that reaches the rings, the matrix or the phone path makes every "single-context" statement above
   wrong: re-check them.
3. On nRF52 treat radio callbacks as preemptive against `loop()`.
4. A callback hands over work; it does not do it.
