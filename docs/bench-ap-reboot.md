# The AP-reboot recovery test (operator runbook)

The bench nodes run unattended for about a quarter of an hour while **you** power-cycle the access
points. Pass condition: every node re-associates on its own, has an IP again, the time is valid
again and the link to the central server is back, with no reboot, no command and no manual touch.

This is the network case no soak covers: `--wifidrop` drops the link driver-side while the AP stays
up; here the AP itself is gone for tens of seconds, so DHCP lease, DNS, ARP and the server socket all
have to come back. If an access point carries the RAK4631's LAN cable, the RAK loses its Ethernet
link in the same moment, which is part of the test.

There is no scripted runner; the run is recorded by hand. Nodes are listed in
`tools/bench/fleet.json`.

## Record over USB serial

The bench nodes are normally reached over the network (console port 2323), but that console cannot
witness this test: it goes away with the access points, and so does the Mac's own WLAN. Put the nodes
under test on USB and record each port with `tools/bench/serial_capture.py`:

```sh
python3 tools/bench/serial_capture.py <port> <outfile>            # ESP32
python3 tools/bench/serial_capture.py <port> <outfile> --dtr      # RAK4631 and native USB
```

Each run needs one process per port, and no other client on it (`lsof <port>`). Opening a port
reboots an ESP32 once; that first boot is expected.

## Before you start

1. Turn the ESP32 nodes into gateways (`--gateway on`). A node with the gateway off sends no keep
   alive, so the server link cannot be checked. The RAK is a gateway already.
2. Confirm that the RAK's LAN cable is on one of the access points you are about to cycle.
3. Let every node settle for at least 3 minutes and check in the log that each is online and has
   received from the server. What a node did not show before the outage cannot be asked of it after.

## The run

Power-cycle the access points: off for ten to twenty seconds, then on. Do not touch the nodes, do not
open a serial monitor, do not send anything. Wait 10 minutes, then stop the captures.

## Reading the result

The log lines are described in [log-format-events.md](log-format-events.md). For each node, after the
outage:

| What must come back | Event                                                                 |
| ------------------- | --------------------------------------------------------------------- |
| link and IP         | `wifi.state` (connected, got IP); RAK: `eth.state`                    |
| server link         | `gw.rx` (needs `--debug`), `gw.keep` (needs `--loradebug`)            |
| time                | `clock.ntp` or `clock.fail`, only if a refresh fell due in the window |

A node **fails** if a marker it showed before the outage does not come back, if it reboots
(`sys.boot`, or a reset banner), or if it needed a command. An NTP refresh is due only every
15 minutes and never while the node has a GPS fix; to assert it, wait longer.

Also read every `stall` line over 500 ms and any WiFi watchdog step (reconnect, then radio reset). On
a healthy AP reboot the driver's own reconnect should get there first.
