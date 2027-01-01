# Guide: Sending external sensor values via the extudp interface

Practical step-by-step guide for using the `"type":"tele"` UDP telegram from
an external client application. The full protocol reference (field names,
limits, error codes) is in [`ext_udp_telemetry.md`](ext_udp_telemetry.md) —
this guide only covers the practical steps up to the first working test.

**Important to understand:** The values are **not** sent as a standalone
telemetry packet — they are written directly into the node's sensor variables
and flow automatically into the next position beacon, exactly like a node
with real sensor hardware. They are therefore **indistinguishable from real
sensor data** to any monitor/dashboard.

---

## 1. Prerequisites

- The node runs firmware that includes `handleExternTelemetry()` in
  `src/extudp_functions.cpp`.
- The node and the computer running the client application are on **the
  same WiFi/LAN**.
- UDP port `1799` is not blocked by a firewall between the two.
- A value that a detected sensor of the node measures itself is refused; the others are taken
  (see [`ext_udp_telemetry.md`, section 3](ext_udp_telemetry.md#3-limitations-please-note-in-client-implementations)).

---

## 2. One-time configuration on the node

The extern-UDP interface is **off** by default. It must be enabled once via
the node's console (serial, BLE, or the corresponding fields in the official
MeshCom app):

```
--extudpip <IP-address-or-name-of-your-client>
--extudp on
```

A DNS name works on ESP32 boards (at most 39 characters). The RAK4631 with Ethernet
needs an IP address. The name is looked up when the connection opens: if its address
changes later, set `--extudpip` again or restart the node.

Example, if the computer running the client application has the IP
`192.168.1.43`:

```
--extudpip 192.168.1.43
--extudp on
```

**Important:** `--extudp on` fails ("Please set --extudpip first") if no
target was set beforehand with `--extudpip`. The target also must not be identical to
the node's own IP.

> This configuration is **independent** of the actual `"tele"` feature — it's
> the same extudp setup a client presumably already uses for sending messages
> (`"type":"msg"`) and receiving the node's own `"type":"pos"`/`"type":"tele"`
> output. If that's already set up on your end, you can skip step 2.

Unlike an earlier version of this extension, `--gateway`/`--track` play **no**
role here — the position beacon always goes out over LoRa regardless of those
settings.

---

## 3. Sending the telegram

A simple UDP packet (no TCP, no connection needed) to `<node-IP>:1799` with
the following JSON payload — all fields optional, only the ones present are
applied:

```json
{ "type": "tele", "temp": 23.3, "hum": 60, "press": 1018.5 }
```

| Field    | Content                           |
| -------- | --------------------------------- |
| `type`   | always `"tele"`                   |
| `temp`   | temperature in °C                 |
| `hum`    | relative humidity in %            |
| `press`  | air pressure (QFE) in hPa         |
| `temp2`  | 2nd temperature sensor (optional) |
| `qnh`    | sea-level air pressure (optional) |
| `gasres` | gas resistance (optional)         |
| `co2`    | CO2 reading (optional)            |

`gasres` and `co2` go into the beacon without the node's own BME680 / MCU811 switched on.

Wind and rain: `wind`, `gust` (km/h), `wdir` (degrees), `rain1h`, `rain24h` (mm). They are not in
the position beacon; they feed the telemetry channels and the APRS-IS weather report and expire
after 2 hours. `null` removes one. Ranges: see
[`ext_udp_telemetry.md`, section 1](ext_udp_telemetry.md#wind-and-rain).

**Important:** values must be sent as JSON **numbers** (`"temp":23.3`), not
as strings (`"temp":"23.3"`) — ArduinoJson on the node side does not
automatically convert strings to numbers; a string value would silently
become `0.0`.

### Ready-made scripts

Both take the values as parameters, check them and build the datagram. A decimal comma works too; in PowerShell put it in quotes (`"23,3"`).

- `tools/extudp_send.py`: Python 3.9 or newer, one file, no packages to install
- `tools/extudp_send.ps1`: Windows PowerShell 5.1 or PowerShell 7

```
python3 extudp_send.py --host 192.168.1.50 --temp 23.3 --hum 60 --press 1018.5
.\extudp_send.ps1 -NodeHost 192.168.1.50 -Temp 23.3 -Hum 60 -Press 1018.5
```

`--dry-run` / `-DryRun` shows the datagram without sending it. For tests the Python script repeats
the datagram: `--repeat 5 --interval 120` (at least 60 s, each one makes the node transmit).

### Example in C#

```csharp
using System.Net.Sockets;
using System.Text;

var payload = "{\"type\":\"tele\",\"temp\":23.3,\"hum\":60,\"press\":1018.5}";
var bytes = Encoding.ASCII.GetBytes(payload);

using var client = new UdpClient();
client.Send(bytes, bytes.Length, nodeIpAddress, 1799);
```

---

## 4. Verifying it arrived

On the node (watching the serial console):

```
ext.tele temp=23.3 hum=60.0 press=1018.5 temp2=0.0 qnh=0.0 gasres=0.0 co2=0.0
```

Right after that, the node triggers an immediate position beacon (not for wind and rain alone). Shortly
after, the station should appear in the monitor/dashboard with the new
values — exactly like a station with real sensor hardware (e.g.
`/T=23.3/H=60.0/P=1018.5` in the position comment).

If instead this message appears in the log, see
[`ext_udp_telemetry.md`, section 4](ext_udp_telemetry.md#4-error-cases-log-messages-on-the-node)
for the exact cause:

- `ext.fail what=tele why=real_sensor text="temp,hum"` (the named values were refused, the others were taken)
- `ext.fail what=tele why=no_field`

---

## 5. Quick summary

1. One-time: set `--extudpip <IP or name>` + `--extudp on` on the node.
2. From the client: send a UDP packet with the `"type":"tele"` JSON to
   `<node-IP>:1799` (only the known fields: `temp`, `hum`, `press`, `temp2`,
   `qnh`, `gasres`, `co2`, `wind`, `gust`, `wdir`, `rain1h`, `rain24h`, as JSON numbers, not strings).
3. The node logs `ext.tele temp=23.3 hum=60.0 …`, sets the sensor variables, and
   immediately sends a position beacon with the new values (wind and rain: no beacon).
4. The values stay set permanently (not just once) and flow into every
   subsequent beacon until overwritten or the node restarts.
5. A value that a detected sensor of the node measures itself is refused; all other values are taken.

---

## 6. Reading the node configuration (register query)

Besides sending values, a client can read the node settings. Send one datagram to `<node-IP>:1799`:

```json
{ "type": "reg", "q": "SN" }
```

`q` is a register name (`TM`, `W`, `IO`, `I`, `IS1`, `IS2`, `G`, `SE`, `S1`, `SW`, `S2`, `SN`,
`SN1`, `AN`, `SA`, `CONFFIN`) or `all`. The node answers to the IP set with `--extudpip`, not to
the sender, with the register as JSON, for example:

```json
{
  "type": "reg",
  "TYP": "SN1",
  "VIA": true,
  "VIACALL": "OE1KFR-12",
  "ASYM": false
}
```

- `all` sends every register, one datagram each, and ends with `{"type":"reg","q":"all","done":true}`.
- An unknown name gives `{"type":"reg","err":"unknown"}`, a register this build does not have gives
  `{"type":"reg","err":"unavailable"}`.
- At most one query per second is accepted; more is dropped without an answer.
- PINs and passwords (`BPIN`, `WSPWD`, anything with `PWD`/`PASS`/`KEY`/`SECRET`/`TOKEN` in the
  name) are never included.

Details: `docs/ext_udp_telemetry.md` section 8.

---

## Known client implementations

- **MeshComWebDesk** implements this interface: each row in its telemetry
  mapping table has a "Role" selector (`temp`/`humidity`/`pressure`/`temp2`/
  `qnh`/`gasres`/`co2`) that picks the target field for the `"tele"` telegram.
