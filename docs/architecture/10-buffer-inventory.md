# 10 — Buffer inventory

Where data from outside lands, how large the array is, and what keeps a write inside it. Sizes read from the source on
2026-12-25.

## Threat model

| Input                        | Entry point                                  | Authenticated                               |
| ---------------------------- | -------------------------------------------- | ------------------------------------------- |
| LoRa                         | `OnRxDone()` to `decodeAPRS()`               | No; the callsign is self-stated.            |
| UDP, gateway server          | `udp_functions.cpp`, `nrf52/nrf_eth.cpp`     | No.                                         |
| UDP, external JSON port 1799 | `getExtern()` in `extudp_functions.cpp`      | No.                                         |
| BLE and AppLink              | `readPhoneCommand()` in `phone_commands.cpp` | PIN hello.                                  |
| Web, net console, serial     | web pages, `serial_command.cpp`              | Web and console passwords; serial is local. |

LoRa weighs most: one frame reaches every node in range and is relayed, and it leaves no usable trace.

## 1. Size constants

### 1.1 The same on every board

| Constant               | Value      | Declared in              | Used for                                            |
| ---------------------- | ---------- | ------------------------ | --------------------------------------------------- |
| `UDP_TX_BUF_SIZE`      | 255        | `configuration_global.h` | One LoRa frame; most buffers derive from it.        |
| `UDP_CONF_BUFF_SIZE`   | 255        | `configuration_global.h` | nRF52 Ethernet `CONF` record.                       |
| `UDP_DATA_HDR_LEN`     | 36         | `udp_drain.h`            | Header of a server `DATA` datagram.                 |
| `MAX_MSG_LEN_PHONE`    | 300        | `configuration_global.h` | Phone frames.                                       |
| `BLE_JSON_PAYLOAD_MAX` | 244        | `configuration_global.h` | Largest JSON payload to the phone.                  |
| `MAX_APRS_FRAME_SIZE`  | 340        | `aprs_functions.cpp`     | Upper gate in `decodeAPRS()` (see the note in 2.1). |
| `MC_PATH_LEN`          | 121        | `aprs_structures.h`      | Source path field.                                  |
| `MC_PAYLOAD_LEN`       | 256        | `aprs_structures.h`      | Payload field.                                      |
| `MC_CALL_LEN_Z`        | 21         | `aprs_structures.h`      | Callsign with terminator.                           |
| `LT_SEND_MAX`          | 700 or 160 | `long_text_send.h`       | Longest long text (build dependent).                |
| `MAX_EXTERN_QUEUE`     | 2          | `extudp_functions.cpp`   | Deferred external UDP frames.                       |

### 1.2 Per board class

The ladder is in `configuration_global.h`. Every branch must set all six constants, or the build fails.

| Constant              | S3 and nRF52 | Classic ESP32 | `ENABLE_XML` |
| --------------------- | ------------ | ------------- | ------------ |
| `MAX_RING`            | 20           | 20            | 20           |
| `MAX_DEDUP_RING`      | 100          | 70            | 60           |
| `MAX_LOG`             | 10           | 20            | 20           |
| `RING_BYTES_PHONE`    | 3072         | 2048          | 2048         |
| `RING_BYTES_PHONECOM` | 3072         | 3072          | 3072         |
| `RING_BYTES_UDP`      | 3072         | 2048          | 2048         |
| `UDP_HOLD_BYTES`      | 6144         | 1024          | 1024         |

"S3 and nRF52" is `CONFIG_IDF_TARGET_ESP32S3` or `BOARD_RAK4630`, which `[nrf52_base]` sets for all four nRF52 boards.
It also sets `ENABLE_MSGSTORE`. A fourth branch for `ENABLE_TBEAM` exists for developer tests; no env defines it.

### 1.3 Neighbour matrix

| Constant         | Classic and `ENABLE_XML` | S3 and nRF52 | `ENABLE_TBEAM` |
| ---------------- | ------------------------ | ------------ | -------------- |
| `NBR_MAX_ROWS`   | 64                       | 128          | 32             |
| `NBR_MAX_EDGES`  | 256                      | 512          | 128            |
| `NBR_EXT_SLOTS`  | 48                       | 64           | 16             |
| `NBR_HZ_ENTRIES` | 48                       | 112          | 16             |

## 2. Buffer inventory

### 2.1 Radio and packet path

| Buffer                 | File                   | Size                       | What bounds it                                          |
| ---------------------- | ---------------------- | -------------------------- | ------------------------------------------------------- |
| `rxPayloadCopy`        | `lora_functions.cpp`   | 2 x 255                    | `OnRxDone()` caps the length to 255 (nRF52).            |
| `RcvBuffer`            | `loop_functions.cpp`   | 510                        | Frame length from the radio, at most 255.               |
| `lora_tx_buffer`       | `lora_functions.cpp`   | 265                        | Send length at most 255.                                |
| `ringBuffer` (TX)      | `loop_functions.cpp`   | `MAX_RING` x 260           | `addTxRingEntry()`.                                     |
| `ringBufferLoraRX`     | `dedup_functions.cpp`  | `MAX_DEDUP_RING` x 5       | Wrapped index.                                          |
| `own_msg_id`           | `loop_functions.cpp`   | `MAX_RING` x 5             | Wrapped index.                                          |
| `cConcat1` and others  | `aprs_functions.cpp`   | 255 on the stack           | `aprsPathScan()` / `aprsPayloadScan()` take the size.   |
| `print_buff` (ACK out) | `lora_functions.cpp`   | `ACK_WIRE_MAX_LEN` = 15    | Length comes from the validated ACK view.               |
| `udpOutStore`          | `loop_functions.cpp`   | `RING_BYTES_UDP`           | Byte ring (`byte_fifo.cpp`).                            |
| `udpSnapshot`          | `udp_drain.cpp`        | 319                        | `bf_peek_gen()` takes the size.                         |
| `incomingPacket`       | `udp_functions.cpp`    | 255                        | Read is capped at 254, so the terminator fits.          |
| `inc_udp_buffer`       | `nrf52/nrf_eth.cpp`    | 260                        | Read is capped at 255.                                  |
| `incomingExtPacket`    | `extudp_functions.cpp` | `LT_SEND_MAX + 128` or 255 | Read is capped at size minus 1.                         |
| `externQueue[].buffer` | `extudp_functions.cpp` | 2 x 264                    | Clamped in `queueExtern()`; rule in `ext_queue_core.h`. |

`decodeAPRS()` accepts up to 340 bytes while its field buffers hold 255; every copy is bounded by the destination, so
the larger gate is harmless but misleading.

### 2.2 Phone path

| Buffer                                      | File                 | Size                | What bounds it                                                |
| ------------------------------------------- | -------------------- | ------------------- | ------------------------------------------------------------- |
| `BleQueueItem.data`                         | `ble_session.h`      | 300                 | Length stored with the item; oversized writes are dropped.    |
| `phoneStore`, `phoneComStore`               | `loop_functions.cpp` | `RING_BYTES_PHONE*` | `blePhonePush()` clamps the length (251/255 and 245).         |
| Drain buffers (`ComToPhoneBuff` and others) | `phone_commands.cpp` | 300                 | `bf_iter_next()` / `blePhoneDrainOne()` take the size.        |
| `textbuff_phone`                            | `phone_commands.cpp` | 300                 | The frame decoder (`phone_frame.h`) bounds the data length.   |
| `bleBuffer` (MH JSON)                       | `mh_phone.cpp`       | 300                 | `bleJsonFrameFailSoft()` drops fields instead of overflowing. |

All phone commands are parsed by `phone_frame.h`: it checks the declared length against the received length, and each
command gets a bounded, terminated copy.

### 2.3 Console and commands

| Buffer                        | File                    | Size    | What bounds it                             |
| ----------------------------- | ----------------------- | ------- | ------------------------------------------ |
| `strText`                     | `serial_command.cpp`    | 600     | One slot kept for the terminator.          |
| `msg_text` (global)           | `loop_functions.cpp`    | 600     | `snprintf`.                                |
| Command argument copies       | `commands/*.cpp`        | 300     | `cmdArgCopyTrim()` / `snprintf`.           |
| `print_buff` / `msg_buffer`   | `command_functions.cpp` | 350/300 | JSON goes through `sendBleJsonRegister()`. |
| `msg_text_check` / `_checked` | `loop_functions.cpp`    | 200     | URL decoder checks both indexes.           |
| `message_text` (web)          | `web_functions/*.cpp`   | 200     | `snprintf`.                                |
| `s_password`                  | `net_console.cpp`       | 15      | -                                          |

`printfdeb()` uses 600 + 300 bytes of stack per call and allocates from the heap when a line is longer than 600 bytes.
It is called in the receive path.

### 2.4 Neighbour matrix

`NbrMatrix` (`nbr_matrix.h`) is one static structure with fixed-width rows and edges, no `String` and no allocation.
Indexes go through checked accessors, and the struct sizes are pinned by `static_assert` in `nbr_matrix.cpp`. The
T-Deck save buffer for `/topo.dat` is allocated with `nbrSaveSize()` and freed after the write.

## 3. What keeps writes inside their buffers

- Parsers with an explicit length, each with its own host test: `phone_frame.h`, `udp_frame.cpp`, `conf_frame.h`,
  `kiss_frame.h`, the APRS scan functions, `num_parse.h`.
- Byte rings (`byte_fifo.h`) instead of fixed slots for the phone and server output.
- `-Wformat=2 -Werror` for `src/` on ESP32 and nRF52 builds.
- AddressSanitizer and UndefinedBehaviorSanitizer in the `native`, `native_aprs` and `native_parsers` envs, and a fuzz
  suite for the APRS decoder (`test/test_aprs_fuzz`).

Rules for new code:

1. A parser takes pointer and length. Never rely on a terminator in data from outside.
2. A write is bounded by `sizeof` of the destination, not by a number or by the size of the source.
3. Check `len >= n` before `len - n`.
4. A length stored in one byte is clamped before it is stored.
5. No variable length arrays on lengths that come from outside.
