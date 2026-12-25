# AppLink: API contract (v1.1)

**Status:** implemented. v1 of 2026-11-21, v1.1 additions of 2026-12-05 (app wishlist, section 10). Working name "AppLink";
renaming is a find-and-replace.
**Origin:** upstream issue icssw-org/MeshCom-Firmware#1276 (WiFi transport between app and node).
**Payload spec:** `docs/architecture/11-wire-format.md` section 4 (BLE phone protocol). This contract
does not repeat it; it defines only how those frames travel over IP.

## 1. Scope

AppLink carries the existing BLE phone protocol over a WebSocket on the LAN. The app speaks the
same frames it speaks over BLE; only the transport and the login change.

| Platform                                      | AppLink             | Network        | Note                                                       |
| --------------------------------------------- | ------------------- | -------------- | ---------------------------------------------------------- |
| ESP32 (all WiFi boards)                       | yes                 | WiFi STA or AP | 16 lwIP sockets, coexists with ext-UDP, KISS, console      |
| ESP32 with W5500 (T-ETH-Elite, T-Connect Pro) | yes                 | Ethernet       | 8 hardware sockets, coexists                               |
| RAK4631 + RAK13800 (W5100S)                   | yes, **or** ext-UDP | Ethernet       | 4 hardware sockets: AppLink and ext-UDP exclude each other |
| RAK4631 without Ethernet, T114, T-Echo        | no                  | none           | BLE only                                                   |

## 2. Transport

- WebSocket, RFC 6455, unencrypted: `ws://<host>:8002/applink`.
- `<host>` is the node IP. On ESP32 `<CALL>.local` also works where the phone resolves mDNS (the
  node registers `node_call` as its mDNS name). The RAK has no mDNS: IP only.
- Discovery (v1.1, ESP32): whenever the node has a network (AppLink on or off, password set or not), it
  registers the mDNS service `_meshcom._tcp`, port 8002, TXT `call`, `fw`, `hw`, `al`. `al` (additive) says
  whether a login can work: `on` (listening, password set), `nopw` (AppLink on, no password), `off`
  (AppLink off), `down` (on with password, but the listener is not up). Only `on` accepts a login. Older
  apps ignore `al` and may list nodes they cannot log in to. A service browse yields IP and port directly.
  The app should store the IP and connect to it, not to `<CALL>.local` (the node does not answer AAAA
  queries, so a combined name lookup can wait about 5 s on some resolvers).
- ESP32 sets TCP keepalive on the session socket (idle 10 s, interval 5 s, 3 probes). The RAK does not.
- Subprotocol: the client offers `Sec-WebSocket-Protocol: meshcom-applink.1`. The node answers with
  the same value or refuses the upgrade with HTTP 400. A future v2 gets a new subprotocol string.
- No extensions (no `permessage-deflate`). The node ignores `Sec-WebSocket-Extensions`.
- Messages are never fragmented by the node; the node accepts fragmented client messages up to the
  size limits in section 4 and drops the session above them.
- **Text messages** carry control JSON (section 3). **Binary messages** carry phone frames (section 4).
- One session at a time per node (section 6).

Why a WebSocket and not raw TCP or UDP: the app runs in a Capacitor web view, which has WebSocket but
no raw sockets. UDP would need acknowledgements and ordering on top: the node's phone queue only
drops a frame once the transport has taken it, and TCP gives that for free.

## 3. Control messages (text, JSON)

Every control message is one JSON object with a type field `t`. Unknown fields are ignored; an
unknown `t` is ignored by both sides (forward compatibility).

### 3.1 Login (node speaks first)

```
node -> app   {"t":"chal","v":2,"nonce":"<32 hex>","call":"DK5EN-1","fw":"4.35a.11.21","hw":"HELTEC_V3"}
app  -> node  {"t":"auth","mac":"<64 hex>"}
node -> app   {"t":"ok","mtu":257,"caps":["bye","status","resume"],"boot":3141592653}
           or {"t":"err","code":"auth"}      followed by close 4401
```

- `nonce`: 16 random bytes from the hardware RNG, fresh per connection, lower-case hex.
- `mac` = HMAC-SHA256(key = node password, message = `"MCAPPLINK1"` (ASCII, 10 bytes) followed by
  the 16 raw nonce bytes), lower-case hex.
- Node password = `--passwd` (`node_passwd`, at most 14 characters, trailing spaces stripped). The
  same secret protects the net console (2323) and, only with `--kiss auth on` (off by default),
  KISS (8001). The prefix `MCAPPLINK1` keeps an
  AppLink answer from being usable as a console or KISS answer, and the other way round.
- The node compares in constant time.
- `call`, `fw`, `hw` before login let the app show which node it reached. They reveal nothing the
  node does not already announce on air.
- `mtu` in `ok`: the largest binary message the node will send (section 4).
- `caps` in `ok` (v1.1): the optional features this node supports (section 9). Absent = none.
- `boot` in `ok` (v1.1): a random number fixed for one node boot. A different value than at the last session
  means the node rebooted.

### 3.2 Heartbeat

```
node -> app   {"t":"hb"}        every 15 s after "ok"
app  -> node  {"t":"hb"}        answer to each node heartbeat
```

Either side closes the session after 45 s without any message from the peer. Browser WebSocket
APIs cannot send ping frames, so the heartbeat is application level. The node still answers RFC
ping frames with pong.

### 3.3 Session end

```
node -> app   {"t":"bye","reason":"<reason>","back":15,"by":"lan","ip":"192.168.1.20"}
              then close with a code from section 7
```

`bye` is informational; the close code is authoritative. `back`, `by` and `ip` are optional (v1.1).

| `reason`    | Sent when                                                                                    | Close | `back`  |
| ----------- | -------------------------------------------------------------------------------------------- | ----- | ------- |
| `reboot`    | `--reboot`, `--cleanflash`, and the delayed reboot after `--setssid`, `--setpwd`, `--wifiap` | 1001  | 15      |
| `ota`       | reboot into the safeboot updater (`--ota-update`, auto update)                               | 1001  | omitted |
| `deepsleep` | `--deepsleep` (wake by button)                                                               | 1001  | omitted |
| `off`       | `--applink off`                                                                              | 1001  | omitted |
| `passwd`    | `--passwd` cleared                                                                           | 4403  | omitted |
| `takeover`  | a newer login took the session; `by` = `ble` or `lan`, `ip` for `lan`                        | 4409  | omitted |

`back` is the node's estimate in seconds until AppLink accepts connections again. A network loss sends no
`bye` (the socket just dies, close 1006 on the app side): the heartbeat timeout detects it. `--setssid`,
`--setpwd` and `--wifiap` do not drop the link themselves; the reboot they schedule does.

### 3.4 Resume (v1.1, cap `resume`)

Without resume the node drops a data frame once TCP took it; a half-dead link (phone asleep, WLAN gone)
loses it. With resume the app can ask for what it missed after a reconnect.

```
app  -> node  {"t":"resume","boot":3141592653,"last":1234}    after "ok", before the hello
node -> app   {"t":"gap","from":1200,"to":1219}                frames the node no longer has
node -> app   {"t":"sq","n":1235}                              followed by the binary frame 1235
node -> app   <binary frame 1235>
```

- Sequence numbers (`seq`) count the node's data frames (text messages, positions, acks, `MH`: the frames of
  the message ring) from 1 since boot. Config and command answers (the config burst, `--` replies) carry no
  number and are never replayed.
- The app opts in by sending `resume` after `ok` and before the hello; `boot` is the `ok.boot` of the
  session where it received `last`, `last` the highest number it has received without a hole (0/0 on the
  first connect). From then on the node sends `{"t":"sq","n":N}` directly before each data frame.
- If `boot` is not the node's current boot, the node treats `last` as 0 (it rebooted, its numbers started over).
- The node replays the frames after `last` it still has, tagged the same way, then continues with live frames.
  Frames it no longer has are announced with one `gap` message per range. History is the message ring
  (1-3 KB, depending on the board): a gap of minutes is covered, an hour on a busy mesh is not. On the classic
  ESP32 the ring is released during an auto-update BLE pause; afterwards the older range is a gap.
- A frame the node sent before the app's `resume` arrived (untagged) can come again in the replay: the app
  de-duplicates by number (or by message id).
- If the app sees a number jump without a `gap` (a frame lost on the link), it reconnects or sends `resume`
  again with its last number without a hole; a second `resume` restarts the replay.
- Replayed frames may include frames a BLE phone received before the handover (accepted, operator
  2026-12-05).
- Background on iOS: the node cannot notify a sleeping app; the app catches up with `resume` when it opens.

## 4. Phone frames (binary)

One binary message = one phone frame. The bytes are exactly those of one BLE write or one BLE
notify, as specified in `11-wire-format.md` section 4.

### 4.1 App to node

- Same frames as the BLE write: byte 0 = length, byte 1 = message id (`0x10` hello, `0x20` time,
  `0xA0` text or `--` command, `0x95` APRS symbol, `0xF0` save, ...).
- Maximum 300 bytes (`MAX_MSG_LEN_PHONE`). Longer messages close the session (1009).
- Before `ok` any binary message closes the session (4401).

### 4.2 Node to app

- Same bytes as the BLE notify, **including** the two trailing zero bytes the node appends today
  (`ble_phone_frame.h`, send length `blelen + 2`). The app parser expects that shape; AppLink keeps it.
- Maximum 257 bytes. The BLE limit of 244 bytes (MTU 247) does not apply: frames that BLE cuts
  arrive whole over AppLink.
- First byte as on BLE: `0x40` text, position, ack (`0x41` second byte); `0x44` JSON (`DI`, `DG`,
  `DW`, config burst, `MH` heard list); `0x91` legacy, not produced anymore.

### 4.3 Hello and PIN

After `ok` the app sends the same hello as over BLE (`0x10 0x20 0x30`). The node starts the config
burst exactly as after a BLE hello (`11-wire-format.md` 4.2).

The BLE PIN (`--btcode`) does not apply to AppLink: the HMAC login is stronger, and a static PIN
hash would be replayable on a LAN. The node accepts the 4-byte hello and the 36-byte hello with PIN
hash alike and ignores the hash on AppLink.

## 5. Enabling

| Command         | Effect                                                                          |
| --------------- | ------------------------------------------------------------------------------- |
| `--applink on`  | start the server on port 8002, persist. Refused when `--passwd` is empty.       |
| `--applink off` | stop the server, close a session with 1001, persist.                            |
| `--applink`     | status: on/off, port, session peer IP, uptime, frames in and out, auth failures |

- Default: off.
- **RAK4631:** `--applink on` is refused while `--extudp` is on, and `--extudp on` is refused while
  AppLink is on, each with a one-line hint naming the other command.
- Clearing `--passwd` while AppLink is on stops AppLink and says so.
- Status for the app (v1.1): the `SW` JSON (config burst, `--wifiset`) carries `"AL":0|1` (AppLink on) and
  `"ALPW":0|1` (password set) as its last keys on boards with AppLink. `--applink`, `--applink on` and
  `--applink off` sent from the app answer with one JSON frame
  `{"TYP":"AL","ON":0|1,"IP":"<node ip>","PORT":8002,"PW":0|1,"SES":0|1}` (also after a refusal, with the
  resulting state). The node sends `SW` again after its IP changed (new DHCP lease) while a phone session is
  up, so the app can keep the stored IP current.
- The web GUI shows the setting next to ext-UDP (Network page) with the same rules.

## 6. Sessions and the BLE phone

- The node has one phone session. Its owner is either BLE or AppLink, never both: the outgoing
  phone queue is single-consumer.
- **Newest authenticated session wins.** A successful AppLink login closes an active BLE phone
  link (BLE disconnect), and a successful BLE hello closes an active AppLink session (4409). An
  attempt that fails its login changes nothing.
- Queued frames are not lost at a handover: the new owner receives them after its hello.
- **ESP32:** while a session is up the node keeps listening; a second client gets the challenge,
  and only after a successful login replaces the first.
- **RAK4631:** while a session is up the node does **not** listen on 8002 (each listener costs a
  hardware socket). A second client gets connection refused until the first session ends or its
  heartbeat times out (at most 45 s).

## 7. Close codes

| Code | Meaning                                                                          | App reaction                         |
| ---- | -------------------------------------------------------------------------------- | ------------------------------------ |
| 1000 | normal close (app disconnects)                                                   | none                                 |
| 1001 | node going away (reboot, `--applink off`, network change)                        | auto reconnect                       |
| 1009 | message too big                                                                  | log, reconnect                       |
| 4401 | login failed or binary before login                                              | ask for the password, no auto retry  |
| 4403 | AppLink disabled or no password set                                              | show hint, no auto retry             |
| 4408 | login timeout (10 s after `chal`) or heartbeat timeout                           | auto reconnect                       |
| 4409 | session taken over by a newer login (BLE or AppLink); `bye.by` says which (v1.1) | show "taken over", no auto reconnect |
| 4429 | locked out after repeated login failures                                         | show wait time, retry after 60 s     |

## 8. Security

- Login: HMAC challenge-response, the password never crosses the wire.
- Lockout (v1.1): 5 failed logins within 60 s from one IP lock that IP for 60 s (4429); 20 failed logins
  within 60 s from all IPs together lock every IP for 60 s (emergency brake against an attacker who changes
  IPs). A device that guesses wrong no longer locks the real app out. The node tracks 8 IPs.
- No transport encryption. Traffic on the LAN is readable, the same as ext-UDP, KISS and the
  console today, and the payload is amateur radio traffic that is readable on air anyway.
- An attacker on the same LAN who can inject into the TCP stream can hijack an authenticated
  session. Accepted for v1, same as console and KISS. A per-frame MAC would close this and is a v2
  candidate.
- AppLink must not be exposed to the internet. The status output and the web GUI say so.

## 9. Versioning

- The subprotocol string carries the major version. `chal.v` carries the minor version; the app
  accepts any `v >= 1` with the same major.
- Phone frame changes are not AppLink changes: they follow `11-wire-format.md` and apply to BLE
  and AppLink alike.
- Optional features are announced in `ok.caps` (v1.1); the app uses a feature only when the node lists it,
  independent of firmware versions: `bye` (reason list, `back`, `by` in section 3.3), `status` (section 5
  status JSON and IP resend), `resume` (section 3.4).

## 10. Changes in v1.1 (for the app)

All additive; an app built for v1 keeps working (`chal.v` 2 is a minor version, unknown fields are ignored).

| Area        | Change                                                                                     | Section |
| ----------- | ------------------------------------------------------------------------------------------ | ------- |
| Login       | `chal.v` = 2; `ok` carries `caps` and `boot`                                               | 3.1     |
| Session end | `bye` with a fixed `reason` list, optional `back`, `by`, `ip`; 4409 names who took over    | 3.3, 7  |
| Status      | `SW` carries `AL`, `ALPW`; `--applink` answers with an `AL` JSON; `SW` resent on IP change | 5       |
| Discovery   | mDNS `_meshcom._tcp` with TXT `al` (ESP32, with a network); TCP keepalive (ESP32)          | 2       |
| Security    | lockout per IP with a global cap                                                           | 8       |
| Versioning  | `caps` instead of firmware version checks                                                  | 9       |
| Resume      | numbered data frames, `resume` after reconnect, replay from the message ring, `gap`        | 3.4     |
