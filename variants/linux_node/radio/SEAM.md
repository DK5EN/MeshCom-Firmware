# The radio seam

**One seam for simulated air, bridge and real radio: the node speaks MeshCom's own external-radio protocol
(XR version 0x01, firmware/lib/external_radio_protocol) as a client over one byte stream.** On the other end
is the air, or our bridge (meshcom-loraham-bridge, real radio through the LoRaHAM daemon). The node cannot
tell them apart.

## The reason
XR is the only radio seam that already exists in MeshCom's own tree (merged, with their tests). The node
needs no new radio code and none of their files changes; XR carries what an air needs (the radio setting per
node for time on air, RSSI/SNR per received frame, a TX result including "channel busy"); and our bridge
already ends it on a real radio. UDP (proposed in their discussion 1216) would be a second, new radio backend
in their files, or a fake LoRa chip below RadioLib, plus own framing and ordering, for the same job: loss and
delay are made by the air, not by the transport.

## What the node side is
- Their `src/esp32/external_radio_glue.cpp` and `lib/external_radio_{protocol,tcp,txq}`: compiled unchanged.
- Ours, `port_radio` (about 170 lines): where this node's air or bridge is.
  - `radio=unix:<path>`: the air for replay. A write to a Unix socket is in the peer's queue when send()
    returns, so the air sees every frame of a step before it moves the clock. (Tried first: TCP plus
    "wait until the send queue is empty". air measured 40-90 ms real time per write on loopback, delayed
    ACK. Dropped.)
  - `radio=tcp:<ipv4>:<port>`: the bridge, or the air in real time, or another host. Refused with a simulated
    clock (`--clock=sim`, exit 64): a real radio may be there, and simulated time runs ahead of real time.
  - `radio_password_file=<path>`: optional, the bridge's own file rule.
  - no `radio=`: the node has no radio. MeshCom still makes each frame for one and lets it wait; after each
    pass of `loop()` `port_radio_loop()` gives the next waiting frame back to MeshCom as not sent, so it is
    dropped and its place is free. (Their glue retries its connection quietly.)
- How, without changing their file: the glue has host and port fixed at build time and opens a TCP socket.
  `port_radio.h` (force-included) gives it a placeholder address, 0.0.0.1 port 1; the program is linked with
  `-Wl,--wrap=connect` and `port_radio.cpp` sends that one connection to the node's real target. Every other
  connect() of the program passes through untouched. `port_radio_init()` runs once in main() before setup().
- The air's clock rule (top of air/src/main.cpp): after the node wrote to the radio socket it tells
  the air's clock before its own time moves. The glue calls `send()` itself, so the program is also linked
  with `-Wl,--wrap=send`: after each write on the glue's socket ours calls the core's
  `port_clock_radio_wrote()`. Every other send() passes through untouched. Ours knows the glue's socket by
  its number, from the glue's newest connect. The glue closes it without telling: until it connects again,
  a write that succeeds on another socket with that number is taken for a radio write, and the clock is
  told. With the network off (the default on simulated time) an internet socket the node asks for is a Unix
  socket that nothing connects.
- Their weak `externalRadioNetworkReady()` (means Wi-Fi) is answered by ours: always true.
- Their send() has no MSG_NOSIGNAL (lwIP needs none): the core ignores SIGPIPE for every part (`core/include/port.h`).

## What the other side must do (air, bridge)
- One listener per node; HELLO carries no node id.
- Only the server sends PING. The node's timeouts (connect 5 s, handshake 3 s, config 5 s, TX result 8 s,
  reconnect 1-30 s) all run on millis(), so on the node's one clock.
- One TX in flight per node; the server holds TX_RESULT back for the time on air.

## Timing against the emulator
The bridge's own times (a PING every 15 s, 10 s for the answer) hold a quiet link and a node that gets no
turn for 6 s. Nothing of the emulator's allowances is needed. The limit is the answer time: a node held for
16 s lost its link ("pong-timeout") in 2 of 5 tries, each time a PING fell into the first 6 s of the hold,
and linked again by itself. Whoever wants longer holds covered starts the bridge with a longer answer time
(`--pong-timeout-ms 20000` holds a 16 s hold; checked).

## Limits
- Their start line always says "auth=password": the glue gets a password pointer from us also when the
  password is empty. The bridge's line shows the truth ("auth=open").
- With XR the firmware's own channel access (CAD, listen before talk through RadioLib) is not run; the air
  or the bridge says "busy". Relays, duplicates, ACKs and the store node sit above it and are covered.
- The log line of their glue shows the placeholder ("bridge 0.0.0.1:1"); the real target is in our line
  `[RADIO] air or bridge at ...`.

## Smallest change in their file that would remove our trick (listed, NOT made)
`external_radio_glue.cpp`: take host/port (and password) from a weak function like the weak
`externalRadioNetworkReady()` already there, and accept a Unix socket path as host. About 15 lines. Then the
placeholder, the wrap of connect() and `port_radio_init()` go away. A second weak function called after each
write (or the write itself behind a weak function) would remove the wrap of send() too.

## Proof
`test/test_softnode_radio` (unit check, no node): the forms of `radio=` that are taken and refused, the password
file's rule, that only the glue's connection goes to the bridge, and that the air's clock is told after a write
to the air and not after a write to another socket that is open beside it.

`checks/gateway.py` (full set), a node with no `radio=`: its user's 20 texts in a row all reach the server
and none is refused, while the control with a radio address where nothing answers is refused; and with texts
from the server waiting as well the node still takes its own and gets the answer to a direct message.

`checks/radio.py`, all on the built node, no radio used:
- always (`tools/check quick`): a `radio=` value of the wrong form ends the node with 64, a missing Unix
  socket or a bridge that is not there does not.
- with the bridge binary (`tools/check full --bridge <binary>`, bridge 609fcabca = v0.4.0, its fake radio): a
  new node links, a power set on it (9 dBm, not its default) reaches the bridge, and one that allows less
  refuses it; a position report
  and a text go out and the bridge's answer reaches the firmware (its `tx.ext` line), nothing goes out without a call
  sign and no answer comes at a bridge that refused the node; a node that started before its bridge links when
  the bridge comes, and again after the bridge was started again; the keepalive cases above; the password
  file, right and wrong; MeshCom's page still answers while the radio is linked.
- with a loraham-pi-control checkout too (`--lhpc <checkout>`): the bridge's real backend against
  simulated LoRaHAM daemons (`checks/radio/fake_daemon.py` starts LHPC's own stand-in, one per node, wired
  like one channel). A frame travels daemon -> bridge -> glue -> firmware: a node repeats a position report
  it is handed and lists its sender with the daemon's RSSI; two nodes behind two bridges hear each other,
  with the wire off they do not, and the firmware gets the RSSI and SNR the daemon gave.

The Unix socket path with an answering air is proven by the air's meshes, not here. The meshes do not notice a
missing clock message: every time in air.log shifts, in both runs of a replay alike.
