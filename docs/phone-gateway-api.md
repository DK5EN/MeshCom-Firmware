# Gateway over the phone: interface between node and app

State 2026-12-25: **draft 3, built in the firmware and tested on a Heltec V3 with a Python relay. The app side is open: [phone-gateway-app.md](phone-gateway-app.md).** Campaign RM-PORT-01, wave 3 (`docs/campaign-rm-port.md`).

**A node without its own network uses the internet connection of the phone. The phone is a plain relay: it carries finished UDP
datagrams between the node and the MeshCom server and never looks inside.**

## 1. Who does what

| Task                                                     | Node | App |
| -------------------------------------------------------- | ---- | --- |
| Build and read the server frames, register, KEEP, replay | yes  | no  |
| Choose the server (name or address, port)                | yes  | no  |
| Look up the server name, own the UDP socket              | no   | yes |
| Decide whether the relay may run                         | yes  | yes |

- The server sees an ordinary gateway behind a router. It answers to the address and port the datagram came from.
- When the phone changes its network, that address changes. The node sends a KEEP when the app reports a new connection, at most one
  per 10 s for this reason. **The server can take up to about 2 min to accept a call sign from a new address.** Until then no frame
  arrives; that is no error, and the node sends no new OPEN for it.
- Only one way sends KEEP at a time, the own network or the relay. Two at once would compete for the same call sign.
- Clock time does not come over the relay. The node takes it from the phone (frame `0x20`), as today, and ignores `{CET}` texts from
  the relay.
- The server needs no change: tested 2026-12-25 against a running server (Heltec V3, WiFi off). It answered 60 s after the change of the
  address.

## 2. When it runs

All of these must hold, otherwise the node sends nothing of this:

1. `--gateway on` and `--gwphone on`. The second switch is new and off by default.
2. A Bluetooth code is set **and this session has proven it**. The node remembers that per session; a session that logged in while
   the code was 0 does not count. With code 0 the node refuses `--gwphone on`, a stored "on" stays without effect, and a running
   relay is closed when the code is set to 0. Any change of the code ends the relay and the proof until the next login.
3. The session is a Bluetooth session. A session over the local network does not relay.
4. The app has announced that it can relay (HELLO below). An app that does not know this never sees a new frame.
5. The node has no living way of its own:
   - No address of its own (WiFi off or not joined, no cable, no such hardware): OPEN at once.
   - Address, but no server frame over it for 3 min: OPEN.

The own way goes on until the app reports STATE 0. A server frame over it before that ends the attempt with CLOSE.

**Way back:** while the relay is open and the node has an address of its own, it asks a time server (NTP) there every 10 min, for the first time 10 min after STATE 0. An
answer proves that this way reaches the internet; the node then sends CLOSE and uses its own way again. If the server stays silent
there for another 3 min, the relay opens again and the pause until the next check doubles, up to 60 min.

"No server frame" is measured per way. A frame from the relay does not count as life of the own network.

## 3. Frames

Same transport and direction rules as the other phone frames. Type byte `0x47`. Numbers with more than one byte are little
endian. A frame is at most 244 bytes and never longer than MTU minus 3.

- App to node: `[length][0x47][op][fields]`
- Node to app: `[0x47][length][op][fields]`
- `length` counts the whole frame. Bytes behind it are ignored. A frame that claims more than was received is dropped.
- One Bluetooth notification or write carries exactly one frame, byte for byte. The node adds no `0x40` in front and no padding.
- An unknown op, or a session number that is not the current one, is ignored without an answer.

### 3.1 App to node

| Op     | Name  | Fields                                                    | When                                            |
| ------ | ----- | --------------------------------------------------------- | ----------------------------------------------- |
| `0x01` | HELLO | version u8 = 1                                            | after login, then every 60 s until OPEN arrives |
| `0x02` | STATE | session u8, state u8, server IPv4 4 bytes (network order) | after OPEN, and on every change, never repeated |
| `0x03` | DOWN  | session u8, number u8, part u8, data                      | for each datagram from the server               |
| `0x04` | BYE   | none                                                      | the user switched the relay off in the app      |

`state`: 0 = open, 1 = no internet, 2 = name not found, 3 = socket error. The address is information only and may be 0.0.0.0,
for example on a mobile network with IPv6 only. The node treats an unknown HELLO version as version 1.
A HELLO while a relay is open changes nothing. Every accepted login clears HELLO, session and half-received datagrams of the one before.

### 3.2 Node to app

| Op     | Name  | Fields                                                    | When                                                     |
| ------ | ----- | --------------------------------------------------------- | -------------------------------------------------------- |
| `0x81` | OPEN  | session u8, port u16, name length u8, name (ASCII, 1..63) | HELLO seen and section 2 fulfilled                       |
| `0x82` | CLOSE | session u8, reason u8                                     | relay ends: 0 = switched off, 1 = own network, 2 = reset |
| `0x83` | UP    | session u8, number u8, part u8, data                      | for each datagram to the server                          |

- `session` starts at a random value and goes up by one with every OPEN, 1 to 255, never 0. A new OPEN replaces the old session. It can come without a CLOSE before it.
- `name` can be a host name or a dotted IPv4 address.
- The node waits 10 s for STATE, counted from the moment the Bluetooth link took OPEN, then sends a new OPEN; the wait doubles up
  to 5 min. After a state other than 0 the app reports again by itself when the connection works.
- **UP only after STATE 0 of the current session.** After STATE 1 to 3 the node sends nothing and starts no timer; it waits for the
  next STATE.
- **Every OPEN means a fresh start:** the app closes the old socket, looks the name up again and opens a socket on a new local
  port. OPEN, CLOSE and a lost connection discard all parts on both sides; `number` starts at 0 again. After STATE 0 the node sends a
  new OPEN after 3 min without a server frame, then after 6, 12 and at most every 15 min. This replaces the
  port change and the new name lookup of today's WiFi path.
- At the first STATE 0 after a login the node empties its queue of unsent frames, so that no old position goes out late. Texts are kept
  on boards with the hold buffer; T114 and T-Echo have none and lose them. A later STATE 0 leaves the queue alone.
- T114, T-Echo and FakeTec have no own way to the server. While the relay is not open they queue nothing for it, and telemetry goes out
  over LoRa instead.

## 4. Splitting a datagram

- Datagrams to the server are at most 291 bytes, from the server at most 255.
- `part` = index in the upper four bits, count in the lower four. Index 0 to count-1, count 1 to 4.
- All parts but the last have the same size, and all parts carry the same `number`. The number goes up by one per datagram and
  direction, 0 to 255, then 0.
- Parts are sent in order and one directly after the other. The receiver holds one datagram: another number, a gap, or 10 s without the next part drops what it
  has. Nothing is repeated: a lost datagram is lost, as with UDP.
- Index 0 with another number starts a new datagram. A count of 0 or above 4, an index not below the count, or a count that changes
  within one datagram drops it.
- Longer than allowed in total: dropped and counted.
- The relay needs an MTU of at least 100. Below that the node sends no OPEN.

Examples, session 7, all numbers checked by hand and by the host test:

| Frame                                 | Bytes                                             |
| ------------------------------------- | ------------------------------------------------- |
| HELLO                                 | `04 47 01 01`                                     |
| OPEN, port 1990, name `192.0.2.1`     | `47 10 81 07 C6 07 09 31 39 32 2E 30 2E 32 2E 31` |
| STATE open, server 192.0.2.1          | `09 47 02 07 00 C0 00 02 01`                      |
| UP, datagram of 4 bytes `01 02 03 04` | `47 0A 83 07 00 01 01 02 03 04`                   |
| UP, 291 bytes at MTU 247, first part  | `47 F4 83 07 01 02` and 238 bytes                 |
| UP, 291 bytes at MTU 247, second part | `47 3B 83 07 01 12` and 53 bytes                  |
| DOWN, datagram of 3 bytes `0A 0B 0C`  | `09 47 03 07 00 01 0A 0B 0C`                      |
| CLOSE, own network                    | `47 05 82 07 01`                                  |

## 5. What the app has to do

1. After login send HELLO, if the user switched the relay on.
2. On OPEN: close an old socket, look the name up with the system resolver (also when it is an IPv4 address: on IPv6-only mobile
   networks the resolver translates it), open one UDP socket on a new local port, answer with STATE. Keep that port until the
   next OPEN. Show the user the destination, because the node chooses it.
3. On UP: join the parts, send the datagram unchanged. Send in the order received.
4. On a datagram: accept it only from the server address and port, split it, send DOWN. One datagram after the other, at most 4
   frames without a pause of 300 ms, because the node queues 5, **and at most 5 datagrams per second**. More are lost.
5. On a change of the phone's network: open a new socket, look the name up again, send STATE 0 again.
6. On CLOSE, logout or lost Bluetooth: close the socket.

The web view of the app has no UDP. A native plugin is needed on both systems.

**Background:** the node wakes the app about every 30 s with its KEEP. Whether that is enough for the way from the server to the
node on iOS has to be measured in the app.

## 6. Protection of the node

- The DOWN frames pass the same checks as datagrams from the server, `handleUdpFrame()` is the only entrance. A frame it rejects is
  only dropped: it never resets the UDP socket, WiFi or DHCP of the node.
- At most 5 datagrams per second from the app, with a burst of 5; more are dropped and counted.
- The node names the destination. The app has no frame that could change it.
- The gateway registration state is never changed over the relay: such a reply is ignored there and nothing is stored (operator
  decision 2026-12-25). Over WiFi and Ethernet nothing changes, and a state stored earlier stays in force.
- Server frames that change the node (CONF: new name, restart; `{SET}` texts: hop limit) are ignored over the relay. A phone is easier to take over than the
  way to the server.
- Someone who knows the Bluetooth code, or has recorded one login, can bring frames onto the air this way. They can do that today with
  a text message; the relay adds the sender's call sign being free to choose, and forged direct messages and acknowledgements to the
  user of the node. That is why the code is required and the switch is off by default.
- The node acknowledges a text as "server reached" only while server frames arrive (65 s rule of today), not because a phone is
  connected.

## 7. Open

- **Boards:** all ESP32 boards, T114, T-Echo and FakeTec. **Not on the RAK4631:** the relay needs about 5.2 KB of flash there and would
  exceed the 95 % limit (95.4 %). T114, T-Echo and FakeTec are built, not tested on a device.
- Measured on the bench with a Python relay in place of the app. The real app, and iOS in the background, are not tested.
- The transport to the server is not encrypted, as today over WiFi and Ethernet.
