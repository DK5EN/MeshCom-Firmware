# Client integration: delivery status over Extern-UDP (`msgid` and `ack`)

For McApp, MCProxy, mc-chat and anyone consuming the node's Extern-UDP JSON (port 1799).
Firmware state: `v4.40a.12.05` (fork), upstream `dev` since PR #1386 (2026-12-05). Plan:
`docs/plan-extudp-status-01-20261205.md` (EXTUDP-STATUS-01). Checked against the code on
`fork-dev` `d3ae8e02` (2026-12-06).

**An Extern-UDP client now gets, for every own message, the same five delivery states the phone
app gets over BLE, and one `msgid` reply per accepted `msg` datagram. Clients must accept status 3
and 4 and handle the `msgid` type; nothing changes on the firmware side.**

## 1. Key facts

- **Two outbound types:** `msgid` is new; `ack` existed, but only with status 1 and 2 and only for
  acks that came via the server.
- **No new status values:** 0 heard by a node, 1 gateway/server has it, 2 destination acked, 3
  given up, 4 held by a store node. Same values as the BLE 0x41 status byte (`src/ack_attribution.h`).
- **Every own message:** texts sent from Extern-UDP, web, phone and console. Only texts from a KISS
  client do not get the "gateway passed it to the server" status 1.
- **Matching by `msg_id`:** eight upper-case hex characters, formatted the same in `msgid` and `ack`.
- **Order:** `msgid` always precedes every `ack` of the same id. There is no order guarantee between
  two `ack` datagrams.
- **UDP, no retransmit:** any datagram may be lost; a client must cope with jumps (sent, then 2).
- **Destination:** the address set with `--extudpip`, port 1799; never the sender of an inbound datagram.
- **Nothing goes on air.** ESP32 and nRF52 with Ethernet; boards without a UDP socket send nothing.

## 2. Datagrams

### 2.1 Inbound `msg` (client to node), optional `ref`

```json
{ "type": "msg", "dst": "9999", "msg": "Hello group", "ref": "c-0017" }
```

| Key    | Required | Rule                                                                                                  |
| ------ | -------- | ----------------------------------------------------------------------------------------------------- |
| `type` | yes      | `"msg"`                                                                                               |
| `dst`  | yes      | 1..9 characters: group (`9999`), callsign with SSID for a DM, `*` for all                             |
| `msg`  | yes      | 1..150 characters, no NUL                                                                             |
| `ref`  | no (new) | Client's own id, `[A-Za-z0-9_-]`, 1..16 characters; otherwise left out of the reply, without an error |

Older firmware ignores `ref`, so a client can always send it.

### 2.2 Outbound `msgid` (accepted)

```json
{ "type": "msgid", "msg_id": "91A435F4", "dst": "DK5EN-1", "ref": "b2" }
```

- Sent exactly once when `sendMessage()` returns `BP_SEND_OK`: the message is queued, not yet sent.
- `dst` is echoed when it matches `[A-Za-z0-9_*-]`, 1..9 characters; `ref` when it passes the rule in
  2.1. A field that fails its rule is left out, never cut or escaped.
- Not sent for a refused message (2.4), an invalid datagram (console line only), or firmware before
  `v4.40a.12.05`.

### 2.3 Outbound `ack` (one state)

```json
{
  "type": "ack",
  "msg_id": "91A435F4",
  "status": 2,
  "from": "DK5EN-1",
  "via": "udp"
}
```

| Key      | Always | Content                                                                             |
| -------- | ------ | ----------------------------------------------------------------------------------- |
| `msg_id` | yes    | eight upper-case hex characters, as in `msgid`                                      |
| `status` | yes    | 0..4, table in section 3                                                            |
| `from`   | no     | callsign, `[A-Z0-9-]`, at most 10 characters; omitted when unknown or invalid       |
| `via`    | almost | `lora` or `udp`: how the node learned of the event; may be empty, do not rely on it |

### 2.4 Refusal (unchanged, BP-01)

A message refused under load is answered with a text from the node's own callsign, `msg` starting
with `QRT NOT SENT - ` or `QTA NOT SENT - ` plus the start of the refused text:

```json
{
  "src_type": "lora",
  "type": "msg",
  "src": "DK5EN-90",
  "dst": "DK5EN-1",
  "msg": "QRT NOT SENT - Hello",
  "msg_id": "0001A3F2",
  "firmware": 40,
  "fw_sub": "a",
  "rssi": 0,
  "snr": 0
}
```

Its `msg_id` belongs to the notice, not to the refused message; only the text identifies it.

## 3. Status values

| Status | Meaning                  | When                                                                                                                                   | `from`                                                      | `via`         | Final                      |
| ------ | ------------------------ | -------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------- | ------------- | -------------------------- |
| 0      | heard by a node          | a relay repeated the own message and the node heard the echo; first time only, every echo with `--ackinfo on`                          | relay callsign                                              | `lora`        | no                         |
| 1      | gateway or server has it | a gateway acked over LoRa; or the own gateway hears its `*` message back; or the own gateway with a live server passed a group text on | absent for a gateway ack over LoRa; else own or acking call | `lora`, `udp` | for group messages, yes    |
| 2      | destination acked        | the DM destination sent `:ack` over LoRa or the server                                                                                 | destination                                                 | `lora`, `udp` | yes                        |
| 3      | given up                 | the DM retry ladder ran out without an ack; not after 2 or 4                                                                           | destination                                                 | `lora`        | yes, unless a late 2 comes |
| 4      | held by a store node     | a store node reports it holds the DM for an absent destination                                                                         | store node                                                  | `lora`, `udp` | no, 2 may follow           |

## 4. Client rules

Keep the highest rank seen per message and ignore anything of equal or lower rank. That covers
loss, reordering and repeats.

| Rank | Client state           | Set by         |
| ---- | ---------------------- | -------------- |
| 0    | handed over, no id yet | own `msg` send |
| 1    | accepted               | `msgid`        |
| 2    | heard                  | `ack` status 0 |
| 3    | gateway/server         | `ack` status 1 |
| 4    | held                   | `ack` status 4 |
| 5    | given up               | `ack` status 3 |
| 6    | delivered              | `ack` status 2 |

- **Upward only.** An equal rank may add a `from` (several relays at status 0).
- **2 beats everything,** also after 3: a held DM can be delivered hours later.
- **Matching:** before `msgid` by `ref`, afterwards only by `msg_id`, compared case-insensitively.
- **Unknown `msg_id`:** ignore (or file under "other sender on this node"); never an error.
- **One `ref` per message.** Two open messages with the same `ref` cannot be told apart.
- **No `msgid` within 5 s:** show the message as unconfirmed (refused, lost, or older firmware).
  The 5 s are a recommendation; the node answers in the same pass in which it reads the datagram.
- **Lifetime:** keep state as long as the message is shown. The low 10 bits of `msg_id` count up per
  node, so the same id returns after 1024 messages.
- **Older firmware:** no `msgid`, only status 1 and 2 with `via udp`. The client keeps working,
  without matching to its own message.

### 4.1 Reference sketch (Python)

```python
from dataclasses import dataclass, field

RANK_BY_STATUS: dict[int, int] = {0: 2, 1: 3, 4: 4, 3: 5, 2: 6}
RANK_ACCEPTED = 1


@dataclass
class Outgoing:
    ref: str
    dst: str
    rank: int = 0
    msg_id: str | None = None
    status: int | None = None
    heard_by: set[str] = field(default_factory=set)


class Tracker:
    def __init__(self) -> None:
        self.by_ref: dict[str, Outgoing] = {}
        self.by_id: dict[str, Outgoing] = {}

    def sent(self, ref: str, dst: str) -> None:
        self.by_ref[ref] = Outgoing(ref=ref, dst=dst)

    def on_msgid(self, d: dict) -> None:
        o = self.by_ref.get(d.get("ref", ""))
        if o is None:
            return  # not ours, or ref fell to the gate
        o.msg_id = d["msg_id"].upper()
        o.rank = max(o.rank, RANK_ACCEPTED)
        self.by_id[o.msg_id] = o

    def on_ack(self, d: dict) -> None:
        status = d.get("status")
        if status not in RANK_BY_STATUS:
            return  # log it, never crash
        o = self.by_id.get(str(d.get("msg_id", "")).upper())
        if o is None:
            return  # web/app/console message or foreign id
        rank = RANK_BY_STATUS[status]
        if "from" in d and rank == RANK_BY_STATUS[0]:
            o.heard_by.add(d["from"])
        if rank > o.rank:
            o.rank, o.status = rank, status
```

### 4.2 Client test cases

| No  | Input, in this order                                         | Expected                                       |
| --- | ------------------------------------------------------------ | ---------------------------------------------- |
| T1  | send `ref r1`, `msgid` with `ref r1`, `ack` 0, 1, 2          | delivered, `heard_by` holds the relay          |
| T2  | `msgid`, `ack` 2, then `ack` 1                               | stays delivered                                |
| T3  | `msgid`, `ack` 3, hours later `ack` 2                        | delivered                                      |
| T4  | `msgid`, `ack` 4 with the store node in `from`, then `ack` 2 | held, then delivered                           |
| T5  | `ack` with an unknown `msg_id`                               | no change, no error                            |
| T6  | `ack` with `status` 7 or without `status`                    | dropped and logged                             |
| T7  | send, no `msgid` within 5 s                                  | unconfirmed; a late `msgid` still lifts it     |
| T8  | `msgid` with a lower-case `msg_id`, `ack` upper-case         | matched                                        |
| T9  | text `QRT NOT SENT - ...` instead of `msgid`                 | shown as refused, not counted as a new message |
| T10 | `msgid` without the `ref` echo (the `ref` contained a space) | matched by `dst` or unconfirmed; never a crash |

Live check: `tools/bench/extudp_peer.py` sends one datagram to port 1799 and records the replies as
JSON lines. Test traffic only to group `9999` or as a DM to an own callsign.

## 5. Known behaviour and gaps

**Bench (2026-12-05, DK5EN-90 RAK4631 with Ethernet to DK5EN-1 Heltec V3,
`tools/bench/runs/harness/a4-net-20261205.json`):** `msgid` then status 2 (B2); status 2 for DMs sent
from web and console, without `msgid` (B4); 20 messages in 9 s gave 16 `msgid`, 4 refused under load
with the refusal text, no ring overflow, no reset (B5).

**Not on the bench:** every `via lora` path (both bench nodes are gateways, all acks came via the
server); status 0 (B1, needs a relay path without a gateway); status 3 (B3, the DM still went via the
server with the radio off); status 4 (no store node, native tests only).

**Accepted behaviour a client must know:**

- A `:rej` from the destination arrives as status 2, over LoRa and over the server.
- A server `:ack` that arrives after the node dropped the message from its open list is reported as 1,
  not 2.
- A gateway reports server acks for messages it only relayed as status 1; hence "ignore unknown ids".
- Four slots per side buffer the states until the next main-loop pass; a full ring drops and prints
  `[EXT] radio|loop ack ring full ...` on the console.
- Like every Extern-UDP datagram: no authentication, no sender check.
- McApp: `normalize_extudp_ack` accepts `status` 0..2 only (since 2026-09-05, per
  `docs/ack-wer-hat-quittiert.md` §6.3) and logs a datagram without `msg` at DEBUG. It needs 3, 4 and
  the `msgid` type (external follow-up, not part of this repo).

## 6. Where the firmware produces it

| Site | Status | Event                                                | Where                         | Path       |
| ---- | ------ | ---------------------------------------------------- | ----------------------------- | ---------- |
| A1   | 1      | binary 0x41 ACK from a gateway over LoRa             | `src/lora_functions.cpp:650`  | radio ring |
| A2   | 0      | own text heard back from a relay                     | `src/lora_functions.cpp:1810` | radio ring |
| A3   | 2      | destination `:ack`/`:rej` over LoRa                  | `src/lora_functions.cpp:2027` | radio ring |
| A4   | 4      | store node `:stoNNN` over LoRa                       | `src/lora_functions.cpp:2086` | radio ring |
| A5   | 1      | gateway hears its own `*` message back               | `src/lora_functions.cpp:2389` | radio ring |
| A6   | 3      | retry ladder gave up on an own DM                    | `src/lora_functions.cpp:3662` | loop ring  |
| A7   | 1/2    | server `:ack`/`:rej` text frame                      | `src/udp_frame.cpp:474`       | direct     |
| A8   | 4      | store node `:stoNNN` via the server                  | `src/udp_frame.cpp:501`       | loop ring  |
| A9   | 1      | gateway with live server passed an own group text on | `src/loop_functions.cpp:5530` | loop ring  |

- Rings: `src/extern_ack_queue.h`, one producer each (radio ring from `OnRxDone()`, on nRF52 the LoRa
  task; loop ring from the main loop), drained by `externAckFlush()` at the start of
  `flushExternQueue()` (`src/extudp_functions.cpp:558`, `:1479`). No socket call from the LoRa task
  (W6b, SPI clash with the W5100S on the RAK).
- `msgid`: `getExtern()` passes `&newMsgId` to `sendMessage()` and sends directly on `BP_SEND_OK`
  (`src/extudp_functions.cpp:705-714`), before any ring is drained: hence the order guarantee.
- Builders: `buildExternAckJson()`, `buildExternMsgIdJson()` (`src/udp_frame.h:113`, `:191`), pure,
  no ArduinoJson.
- A new peer: `resetExternUDP()` discards queued states so they never reach the next client.
- Tests: `test_extudp_ack_mirror` (source pin per site: status, `via`, ring), `test_getextern`
  (`msgid`, refusal, ordering), `test_ext_queue` (rings), `test_udp_frame_twin` (builders).
