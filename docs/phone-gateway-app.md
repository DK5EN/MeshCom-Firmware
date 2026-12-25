# Gateway over the phone: what the app has to add

State 2026-12-25, for the maintainer of the phone app. The firmware side is built and was tested on a Heltec V3 against a real
MeshCom server, with a Python program in the place of the app.

**The app lends the node its internet connection. It carries finished UDP datagrams between the node and the server, in both
directions, and never has to understand them.** A node without WiFi can then work as a gateway while the phone is near.

The full contract with every rule is [phone-gateway-api.md](phone-gateway-api.md). This page is the short way to a first version.

## What you need

- A native UDP socket. The web view has none, so a plugin is needed on iOS and on Android.
- A switch in the app, off by default: "Use the phone's internet for the node".
- The login with a Bluetooth code. A node with code 0 never starts the relay.
- A Bluetooth MTU of at least 100. More is better: up to 247 is used.

On the node the user switches on `--gateway on` and `--gwphone on`. An older firmware ignores the new frames.

## The seven frames

Type byte `0x47`. Numbers with two bytes are little endian. The direction decides the order of the first two bytes:

- App to node: `[length][0x47][op]...`
- Node to app: `[0x47][length][op]...`

`length` counts the whole frame. One write or notification is one frame.

| Direction   | Op     | Name  | Fields                                              |
| ----------- | ------ | ----- | --------------------------------------------------- |
| app to node | `0x01` | HELLO | version = 1                                         |
| app to node | `0x02` | STATE | session, state, IPv4 address of the server, 4 bytes |
| app to node | `0x03` | DOWN  | session, number, part, data                         |
| app to node | `0x04` | BYE   | none                                                |
| node to app | `0x81` | OPEN  | session, port (2 bytes), name length, name          |
| node to app | `0x82` | CLOSE | session, reason                                     |
| node to app | `0x83` | UP    | session, number, part, data                         |

## One session, step by step

Example with session 7 and the server `192.0.2.1`, port 1990.

1. The app logs in as today, then says that it can relay: `04 47 01 01`. Repeat this every 60 s until an OPEN arrives. The node
   may take its time: it asks only when it has no working network of its own.
2. The node asks for a connection: `47 10 81 07 C6 07 09 31 39 32 2E 30 2E 32 2E 31`. That is session 7, port `C6 07` = 1990, 9
   characters, `192.0.2.1`.
3. The app closes an old socket, looks the name up, opens a UDP socket on a **new** local port and reports it open:
   `09 47 02 07 00 C0 00 02 01`. Do it within 10 s, otherwise the node asks again with a new session number.
4. The node sends its first datagram at once, for example `47 0A 83 07 00 01 01 02 03 04`. The app sends the bytes `01 02 03 04` to the
   server, unchanged.
5. The server answers with `0A 0B 0C`. The app passes it on: `09 47 03 07 00 01 0A 0B 0C`.
6. The node ends it: `47 05 82 07 01`. The app closes the socket and starts again at step 1. Reason 0 = switched off, 1 = the node has
   its own network again, 2 = new login or code changed.

If it does not work, STATE carries the reason: 1 = no internet, 2 = name not found, 3 = socket error. Report again by yourself when
it works. **Send STATE only when something changed, never as a repeated sign of life:** for the node each STATE 0 means "new connection".

## Datagrams in parts

A datagram to the server has up to 291 bytes, a Bluetooth frame up to 244. The byte `part` holds the index in the upper four bits and
the count in the lower four: `01` = the only part, `02` and `12` = first and second of two.

```text
UP received:
  index 0          -> forget what is there, start with this number and count
  the next index   -> same number, same count, append
  anything else    -> drop everything, wait for index 0
  all parts there  -> send one datagram
  10 s without the next part -> drop
```

- For DOWN, split at `min(244, MTU - 3) - 6` data bytes. All parts of one datagram carry the same number; the number goes up by one per
  datagram and starts at 0 after every OPEN.
- Send the parts of one datagram directly one after the other, and never mix two datagrams.
- Nothing is repeated. A lost part costs the datagram, as with UDP.

## Limits you must keep

- At most 5 datagrams per second to the node, and at most 4 frames without a pause of 300 ms. The node drops more.
- Accept datagrams only from the address and port of the server. Drop everything longer than 255 bytes.
- Ignore frames with another session number and unknown ops, without an answer.
- After OPEN, CLOSE, logout or a lost connection, forget all parts and close the socket.
- When the phone changes between WiFi and mobile data: new socket, new name lookup, STATE 0 again. **The server may need up to about
  2 min until it answers a new address.** That is normal.

## What the user should see

- Whether the relay runs, and to which server. The node chooses the server, so show the name from OPEN.
- That the phone uses its data connection for this: about one small datagram per received radio message, plus one every 30 s.

## Background operation

The node sends something at least every 30 s while the relay runs, and each Bluetooth notification wakes the app for a moment. On
Android a foreground service is the safe way. **Not known: whether iOS keeps the UDP socket usable long enough in the background to
receive the server's answers.** Please measure this first, because it decides whether the feature is useful with the phone in the pocket.

## Trying it without the app

`tools/bench/phone_gw_relay.py` does everything described here and is the reference in about 400 lines of Python. It can also lose parts on
purpose (`--drop-up`, `--drop-down`), stop answering for a while (`--silence-after`) and log in a second time (`--second-login`). The
Bluetooth code comes from the environment variable `MESHCOM_BT_CODE`.

`--gwphone` on the node's console shows the state: closed, waiting for the app, refused by the app, open.

## Checklist for a first version

- [ ] Relay switch, off by default; without it no HELLO.
- [ ] HELLO after login and every 60 s; STATE after OPEN and on a change only.
- [ ] A text sent from the node arrives in the network, a text from the network arrives on the node.
- [ ] A datagram of 291 bytes arrives whole.
- [ ] Phone changes from WiFi to mobile data: traffic comes back by itself.
- [ ] Bluetooth lost and back: login, HELLO, new OPEN.
- [ ] Screen off for 30 min on iOS and Android: count the lost datagrams.
