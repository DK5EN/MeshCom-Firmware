# Architecture documents

How the firmware is built and what to watch when changing it. Each document answers one question.

| #   | Document                                                       | Answers                                                                                    |
| --- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------ |
| 01  | [System overview](01-system-overview.md)                       | How the code is laid out, how the builds and board variants work, which libraries it uses. |
| 08  | [Defect catalogue](08-defect-catalogue.md)                     | What is open, which risks are accepted, which claims were disproved.                       |
| 09  | [Concurrency map](09-concurrency-map.md)                       | Which task or interrupt touches which state.                                               |
| 10  | [Buffer inventory](10-buffer-inventory.md)                     | Where data from outside lands and what keeps it inside the buffer.                         |
| 11  | [Wire format](11-wire-format.md) ([HTML](11-wire-format.html)) | The bytes of LoRa, server UDP, external UDP and BLE.                                       |
| 12  | [MeshCom 5 protocol (German)](12-mc5-protokoll.md)             | Concept and reasons for MeshCom 5.                                                         |
| 13  | [MeshCom 5 frame format](13-mc5-frame-format.md)               | Bit-exact format; valid where it differs from 12.                                          |
| 14  | [Console commands](14-command-table.md)                        | How a command line runs and how to add one.                                                |
| 15  | [Position and altitude filter](15-position-filter.md)          | How GPS fixes become the sent position.                                                    |

The numbers 02 to 07 are not used: their documents are on branch fork-dev.
