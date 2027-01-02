# MeshCom on Linux: a guide for users

`README.md` is the page of this folder's own files. This page is for someone who wants to run a node.
Every command here was run as it stands, on an x86-64 PC, unless its part says otherwise.

## 1. What it is and what it is not
`meshcom-node` is MeshCom's own firmware, built as a normal Linux program: the same console commands, the
same web page, the same settings. Its radio is another program: a bridge to a
real radio, or `meshcom-air`, a simulated air for many nodes on one PC.

Not in it:
- Display, Bluetooth, battery, sensors, buttons.
- Firmware update from the node's own page. The program is updated like any PC program.
- WiFi settings and the node's own access point. The PC owns the network; the WiFi name a node stores is a
  placeholder (part 3).
- Radio physics beyond loss, delay, collisions and "the stronger frame wins". No fading, no noise.
- Windows and macOS. Boards that are not ESP32.

## 2. Build
Needs GCC, PlatformIO, git, and the development files of Mbed TLS and OpenSSL. In a checkout of MeshCom that
holds this folder:

    pio run -e linux_node -e linux_air

The programs are then `.pio/build/linux_node/meshcom-node` and `.pio/build/linux_air/meshcom-air`.
Raspberry Pi: the same command built both programs for aarch64 (Debian 13, in emulation). Built, not started
on a Pi by us.

The commands of this guide name the node as `meshcom-node`. For that, once in every terminal you use, in the
checkout's folder:

    PATH=$PWD/.pio/build/linux_node:$PATH

## 3. First start
One node is one process with one folder. The folder is made when it is missing:

    meshcom-node --dir=n1 --net_addr=127.0.0.1 --net_port_80=8080

The node's console is this terminal; each command of this guide that starts a program keeps its terminal, so
give each a terminal of its own. The node's page is then at `http://127.0.0.1:8080/`. A normal user cannot open
port 80, so `--net_port_80=<port>` gives the page another port.

The page is there without a line typed. On a board it needs a WiFi name and the web server switched on, both
typed in once; a node with a network stores the WiFi name `linux` as a placeholder and switches the web
server on by itself. A new node has the call sign `XX0XXX-00`. Type the first settings on the console:

    --setcall XX0AA-1
    --webpwd my-page-password

After `--setcall` the node restarts by itself; it was ready again, the page too, 16 s after the line.
`--webpwd` is the password the page asks for. `--info` shows the settings.

Without `--net_addr` the node takes its ports on every address of the PC, so the page can be opened from the
home network. `--net_addr=127.0.0.1` keeps it on this PC; a gateway then needs one option more (part 8).
`--webserver off` switches the page off, at once and for the starts after it; `--webserver on` brings it back,
also at once.

A node with a network and a call sign sends its first beacon about 30 s after the start. When its page or its
gateway is on, it looks up MeshCom's server and a time server by name at its start. A folder that holds the
WiFi name and is started with `--net_off=1` was ready 20 s after the start, a new folder after 2 s.

## 4. One node with a real radio
The node has no radio chip. It talks to `meshcom-loraham-bridge`, which talks to the radio. The bridge is a
program of its own; the file `PIN` has the address of its repository. The bridge sets the power ceiling:
`--max-power` is needed, and a node that asks for more is refused.

Run by us with the bridge's built-in fake radio:

    meshcom-loraham-bridge --port 7000 --max-power 17
    meshcom-node --dir=n2 --net_addr=127.0.0.2 --net_port_80=8080 --radio=tcp:127.0.0.1:7000

The node says `[RADIO] air or bridge at tcp:127.0.0.1:7000, no password`, the bridge
`XR configured: power 14 dBm (--max-power 17 dBm)`. With `--max-power 5` the bridge says
`XR CONFIGURE refused: power 14 dBm is above --max-power 5 dBm` and the node sends nothing.

With a password, the same file on both sides (the password is never on a command line):

    meshcom-loraham-bridge --port 7000 --max-power 17 --password-file pw
    meshcom-node --dir=n2 --net_addr=127.0.0.2 --net_port_80=8080 --radio=tcp:127.0.0.1:7000 --radio_password_file=pw

With a real radio the bridge is started with `--backend loraham` and reaches the radio through the LoRaHAM
daemon on the same PC. Not run by us with a real radio yet.

A node without a radio address, neither as `--radio=` nor as a line `radio=` in its `node.conf`, has no radio
at all, as in part 3, and says
`[RADIO] no radio= given: this node has no radio, frames for the radio are dropped`. What MeshCom makes for
the radio is dropped; a gateway (part 8) still passes texts between its user and MeshCom's server. A direct
message that nobody answers is then not sent again and not marked as failed.
Give no radio address when there is no bridge: with one and nothing answering there the frames wait, and
once a text of the user leaves 16 or more waiting, MeshCom refuses the next texts until fewer than 16 wait.

## 5. Many nodes on one PC
One folder and one address each. Addresses 127.0.0.1, 127.0.0.2 and so on need no setup:

    meshcom-node --dir=n1 --net_addr=127.0.0.1 --net_port_80=8080
    meshcom-node --dir=n2 --net_addr=127.0.0.2 --net_port_80=8080

A node on a 127.x address cannot reach MeshCom's server or a time server outside the PC, unless it is started
with `--net_udp_addr=0.0.0.0` or the PC's own address there (part 8). Name lookups and an APRS-IS server it does
reach. A node started without `--net_addr` while others run cannot open its ports; it says so and runs on
without them. A second node on a folder that is in use ends at once (part 13). One node took 6 to 8 MB of
memory; an idle one had 4 threads.

Measured next to an emulator node (MeshCom's ESP32 build in QEMU, not part of this tree): 5 and 20 nodes of
each kind on a simulated air with a real clock, no server in reach, on a PC with 32 threads of which the runs
could use 8:

| | Linux node | Emulator node |
|---|---|---|
| Start until the page answers (median) | 3.1 s, with 5 and with 20 nodes | 4.2 s with 5 nodes, from a prepared node image |
| Memory per node, with a GPS feeder beside it | 11 MB | 93 to 95 MB |
| Share of one core per idle node | 1.2 to 1.3 % | 36 % with 5 nodes, at least 37 % with 20 |
| A page of the node | 0.006 to 0.007 s | 0.014 to 0.038 s with 5 nodes |
| A direct message to the next node | 1.0 to 1.5 s | 1.1 to 1.6 s |

Twenty Linux nodes together took 216 MB and, idle, 26 % of one core. Twenty emulator nodes needed more than
the 8 threads, so no start or page time is given for them. A message takes about the same on both kinds: it
is time on air and the firmware's own waits.

## 6. A simulated mesh
A mesh is one text file: the nodes, which of them hear each other and how well, what each node is told on its
console, and what the run must show. `meshes/` has examples. One command, given in the checkout's folder,
runs the air and all nodes on a simulated clock:

    python3 variants/linux_node/tools/run_mesh.py variants/linux_node/meshes/real2.mesh --dir mesh2 -D bin=.pio/build/linux_air -D node_bin=.pio/build/linux_node/meshcom-node -D seed=1 --replay

`--replay` runs the mesh a second time and compares: the same seed
gives the same run, frame for frame. Five simulated minutes of two nodes, run twice, took 2 to 21 s here. The
run's files are in `mesh2/run`: `air.log` has every frame, `<node>.out` each node's console. Another `-D
seed=` gives another run.

A real board or a real radio joins a simulated air through a cable (`meshcom-air-cable`); the head of
`meshes/cable2.mesh` has the two commands. Such a mesh runs in real time. Not run for this guide.

## 7. GPS
`--serial1=<path>` is the firmware's GPS port: a device, a FIFO, or a file that grows. The sentences must
arrive in time; a recording that lies whole in a file gives no fix and has to be played:

    mkfifo gps.fifo
    meshcom-node --dir=g1 --net_off=1 --serial1=gps.fifo
    while true; do cat rec.nmea; sleep 1; done > gps.fifo

`rec.nmea` held one GGA and one RMC sentence. With `--gps on` and `--gpsdebug on` typed on the console the node
said `gps.fix fix=yes sats=7 hdop=1.2` in a line of its log, and `--pos` showed the position. The same worked
with a file that grows (`--serial1=gps.log`, the loop with `>> gps.log`). Of a file the node reads what is added
after it has first opened it; each search goes on where the file was read last, but not more than 64 KB before
its end. A file or FIFO is as fast as the program that writes it: while the node reads a lot that came at once,
its console, page and radio wait. A device (`--serial1=/dev/ttyUSB0`): not run for this guide.

A device may come after the node's start, and it may be unplugged and come back: the node tries its name once a
second. It says `lost, opening it again`, and `opened` with the first byte that comes then. Name a receiver by
its link in `/dev/serial/by-id/`, because its `/dev/ttyUSB` number can change. This was run with a feed that
went away and came back, not with a real receiver.

MeshCom looks for the receiver's speed itself, from 1200 to 115200 baud, and sets an L76K or a u-blox to 38400 baud,
as on a board. This was run with made-up receivers on a terminal line. A receiver that comes back at another speed than
before is not read until you type `--gps reset`.

The search runs when GPS is switched on and at each start with GPS on. Without a receiver it takes 13 s, and the
node's console, page and radio wait for its end. In a run with one text each way none was lost: the one that came in
that time was shown after the search, the one typed then was sent after it. A board's receiver is wired and there
when it starts; here a USB receiver, a file or a FIFO can begin to speak later. Then the node says `--gps reset` to
itself, and the search runs again; it does so at most once in 10 minutes. Until then a receiver that was not found
needs `--gps reset` by hand. MeshCom closes its port for a moment in a search, and that can end a program that
writes to a FIFO: when the node gets nothing from a FIFO, start the feed again.

On the simulated clock there is no GPS.

## 8. Gateway
With `--gateway on` the node contacts what a board contacts: MeshCom's server (UDP port 1990) and a time server
(NTP), both found by name through the PC's name server, and an APRS-IS server when one is set. While a name
server does not answer, the whole node waits, 3 s at most per try. A gateway needs an address that reaches the
network: start it without `--net_addr`, or with the PC's own address. Then the page can be opened from the home
network, too. To keep the page on this PC and have a gateway:

    meshcom-node --dir=n1 --net_addr=127.0.0.1 --net_udp_addr=0.0.0.0 --net_port_80=8080

A second such node on the same PC needs a port of its own for the server, for example `--net_port_1990=1991`.
MeshCom takes the page's address, 127.0.0.1, for the node's: `--setnet auto` then chooses the Internet server
also on a PC in HAMNET (44.x), and `--setnet hamnet` sets the other.

When MeshCom's server answers that the call sign is not registered, `--info` says `REGISTRATION: failed` until
you give the node another call sign. By MeshCom's source a board's radio is then off. This node no longer takes
a text from the radio, but it still sends: a text typed on the console or on the page goes out on its air or
bridge. If that is not wanted, start it without `--radio` and without a line `radio=` in its `node.conf`.

**A program beside the node.** With `--extudpip <address>` and then `--extudp on`, both typed on the node's
console, MeshCom tells one program what it gets, as JSON, and takes texts from it, and from any other sender that
reaches the port, as the user's own; both use UDP port 1799. A program on another machine needs nothing else. A
node started without `--net_addr` has the port on all addresses of its PC, and then no program there can open it.
So for a program on the node's own PC start the node with another port:

    meshcom-node --dir=n1 --net_port_80=8080 --net_port_1799=1800

and type `--extudpip 127.0.0.1` and `--extudp on` on its console. The program listens on port 1799 and sends to
127.0.0.1, port 1800. If it can send to port 1799 only, start the node with `--net_addr=<the PC's own address>`
instead: the program then listens on 127.0.0.1, not on all addresses, and sends to the node's address.

The gateway with its page on this PC only, above, has 127.0.0.1 as its own address, and MeshCom refuses that as the
target. Start it with `--net_port_1799=1800`, too, and type `--extudpip 127.0.0.2`: the program listens on 127.0.0.2,
port 1799, and sends to 127.0.0.1, port 1800.

On a PC without a network 127.0.0.1 is the node's own address as well. There start the node with
`--net_addr=127.0.0.2` instead of `--net_port_1799`: the program listens on 127.0.0.1, port 1799, and sends to
127.0.0.2, port 1799.

With neither option the one that starts first has the port. If it is the node, the program cannot open it, and
what the node sends to this PC is dropped. If it is the program, the node says `cannot open port 1799` once and
tells the program nothing; when the port is free again, it says `opened port 1799`. An older build does not drop
what it sends to this PC: it takes the texts back in and sends them out as the user's own, again and again, until
`--extudp off` is typed.

**Who can send through port 1799.** Once `--extudp on` is typed, everybody who can reach the port can send texts
in your name, as on a board: there is no password. Close it in the PC's firewall for all but your program, or,
if the node is no gateway and the program runs on this PC, keep the node on this PC with `--net_addr=127.0.0.2`
or `--net_udp_addr=127.0.0.1`. With `--net_addr=127.0.0.2` the program sends to that address, not to 127.0.0.1.

**Do not send back what a node hands out.** A text that comes in on port 1799 is sent as the user's own, as on a
board:
- A program must not send back what it received, neither unchanged nor written anew: each text can go out again
  under this node's call, and when the node's own texts come back too, again and again.
- Do not give a MeshCom node as the `--extudpip` of another one, in either direction: the one that gets the texts
  can send them on under its own call, once or without end. An older board whose target is 255.255.255.255 can reach
  other nodes on the same network; give it the address of its program.
- In a container that publishes port 1799, do not give the host's address as `--extudpip`: the node can get its
  own texts back and send them again without end.

To try it without a real server: `checks/gateway.py` starts stand-ins for all of them in a network of its own,
from which no packet reaches a real server, lets a text go from the radio to the server and back, and has a
gateway without a radio take 20 texts in a row. `checks/once.py`, started the same way, counts that every text
leaves once for the server and once for the air, with and without a program beside the node; its row 7 holds the
copies of a program that sends back what it received. On the air it counts the node's own texts, and a repeat of
the same one is normal; for the program and the console it shows that a text got there, not how often. In the
checkout's folder, about 3 minutes:

    SOFTNODE_NODE=$PWD/.pio/build/linux_node/meshcom-node SOFTNODE_AIR=$PWD/.pio/build/linux_air SOFTNODE_SET=full SOFTNODE_WORK=$PWD/gateway-try python3 variants/linux_node/checks/gateway.py

`gateway-try` is a folder for the run's files; the command makes it.

## 9. Settings
They are in the node's folder, in `nvs/`, one text file per group (`Credentials.txt` has most of them), one
line per setting:

    str node_call XX0AA-1

The files are written whole and renamed into place, so a power cut leaves the old or the new file, never half
of one. They can be read and edited while the node is stopped. The last line of a file, `end <number of
settings>`, must fit: changing a value needs nothing more, but after a line was added or taken out the number
has to be corrected, or the node does not start (part 13). Backup: stop the node, copy the folder.

    cp -a n1 n1.backup

A node started on the copy had the same call sign and settings. The folder holds the passwords as plain text
and the node's hardware address: a backup is as secret as the node, and copy and original should not run at
the same time. Options of the start itself can also stand in
`<folder>/node.conf`, one `<option>=<value>` per line.

## 10. Running for long
Five nodes in a chain, with the simulated air of part 6 in real time, ran on one PC for seven days, from
24 to 31 Dec 2026, without a real radio, in a network of their own with no way out. Every full hour each node
was read and one message went from the first node to the fifth, over four hops. The numbers are the readings
after 24 hours, after 72 hours and after the seven days.

This run was on the version of 24 Dec 2026, an earlier one than this guide describes. A second run, on
the version of 26 Dec 2026, also an earlier one, was stopped by us on 31 Dec 2026, after almost five days. Until
then no node had ended, all 118 hourly messages were received (two took 43.3 and 44.0 s, the others 3.6 to
4.2 s) and each node's own memory was the same in all 118 readings. A third run started on 31 Dec 2026, with
MeshCom of that day (c009a430). In its first 24 hours no node ended, all 24 hourly messages were received (each
in 3.6 to 3.7 s), and a sixth node, one without a radio, took all 480 texts typed on its console.

| | After 24 hours | After 72 hours | After 7 days |
|---|---|---|---|
| Nodes that ended, restarts | 0, 0 | 0, 0 | 0, 0 |
| Hourly messages over four hops | 24 of 24 received | 72 of 72 received | 168 of 168 received |
| Time of such a message | 3.7 s the middle value, 4.5 s the slowest | 3.6 to 4.5 s for 71 of them, 44.6 s for one | at most 4.5 s for 167 of them, 44.6 s for one |
| Slowest start page | 0.06 s | 0.06 s | 0.07 s |
| Share of one core per node, on the last day | 1.1 to 1.2 % | 1.1 % | 1.0 % |
| Memory per node (VmRSS), middle value of the last day | 5.4 to 5.6 MB | 4.6 to 4.7 MB | 4.4 to 4.6 MB |
| The node's own memory, swapped part included | 0.43 MB | 0.43 MB | 0.43 MB |
| Output per node and day | 138 kB | 141 kB | 141 kB |

The lower memory numbers after 72 hours and after seven days are no saving: VmRSS also counts pages of the
program and its libraries, and Linux drops them and loads them again as it needs them. The node's own memory
is the number that would show growth: in each node it was the same after 24 hours, after 72 hours and after
seven days, to the kilobyte.

One message took 44.6 s. On the air its relay met a frame of another node, so the next node heard neither;
the first node sent the message again after 40.6 s, and it arrived 4 s later. That is MeshCom's own repeat,
and frames that meet are part of radio. Seven start pages in the seven days took longer than 0.02 s, the
slowest 0.07 s; the cause was not measured.

**Logs.** The node's log is its console output; whoever starts the node decides where it goes. In this run
it went to one file per node, and that file was all that grew in the node's folder: 138 to 141 kB a day,
1.0 MB in the seven days, about 51 MB a year, with one message an hour. MeshCom as it is pinned now writes
its log lines in another form: 165 kB a day for each node of the third run. Nothing limits that file. Do not leave
the output in a pipe that nobody reads: when the pipe is full the node waits, and the hang guard ends it.

**The hang guard.** A node whose running task has not let go, nor fed MeshCom's watchdog, for 60 seconds in
a row writes `node: task <name> has not let go for <n> s` and ends with exit code 70 (`--hang_s=<n>` sets
the seconds, 0 switches the guard off; a node on the simulated clock has no guard). The line is left out
when the node's error output is a full pipe. The node is not started again by itself: a node that has to
run for long is started by something that restarts it, such as systemd with `Restart=`; that was not run
for this guide. A unit with `RestrictAddressFamilies=` has to name `AF_NETLINK` there, too: otherwise a node
without `--net_addr` takes 127.0.0.1 for its own address, even on a PC with a network. In the seven
days the guard ended no node.

**After 49.7 days** the 32-bit millisecond clock of the firmware would start again at 0. One hour before
that the node writes `node: restart before the 32-bit clock wrap` and restarts by itself; a board does not
make this restart. The long runs do not reach it; `checks/core.py` does, with a clock that starts ten seconds
before the restart.

**After 365 days** MeshCom stops receiving on the radio. By MeshCom's source a board stops sending too. This
node does not: it sends through an external radio, and MeshCom's stop for sending is not on that path. A text
typed on the console and the node's own beacons still go out, and a gateway (part 8) passes a typed text to
MeshCom's server. The page and the network go on, but the page takes no new message, also none for MeshCom's
server. The days count from the day the program was built to the date the node got from a time server or from
GPS; a node that gets its date from neither does not expire. With fewer than 30 days left `--info` and the
page's info part say `FW expires in <n> d - update`, after the 365 days `FW expired - update`. What to do: build
the node anew, from this source or a newer one: `pio run -e linux_node -t clean`, then the build of part 2; the
days start again with that build. Without the clean step a second build compiles nothing and keeps the old day.
The rule is MeshCom's (`src/fw_expiry.h` there; 90 days for a build made with `MC_AU_DEV_CHANNEL=1` in its
environment). Run with two nodes on the simulated air and the date stored in one node's settings moved forward
by hand: by 0, 340 and 365 days. Not run: a node that reaches the day while it runs.

**Not proven.** Seven days do not show growth that starts later, and can miss a fault that comes less often
than once in seven days. The runs also do not show a Raspberry Pi, a real radio, a gateway node over days
and a mesh with more traffic.

## 11. Differences to a board
| What | On Linux | What it costs |
|---|---|---|
| Radio | none in the node; frames go to the air or the bridge, without a radio address they are dropped | the firmware's own channel check is not run; without a radio an unanswered direct message is not marked as failed |
| WiFi, access point, static IP | accepted, set up no network; the stored WiFi name is a placeholder (part 3) | the WiFi fields connect nothing; signal values read 0. MeshCom's WiFi switch off (setup page or `--wifi off`) takes the node's page away, also after a restart; the radio goes on, `--wifi on` on the console brings the page back |
| `<call>.local` | not announced | the node is reached by address or by the PC's name |
| Firmware update | not there | the update commands refuse; the page still shows its update part, its button "Check now" is answered "failed" |
| Display, sensors, pins, battery | answer "not there" | no display, no button, battery shows 0 |
| Bluetooth | off | no phone app over Bluetooth; page and network ports stay |
| Watchdog | a node that hangs for 60 s ends with exit 70 | it is not restarted by itself; whoever starts it restarts it |
| Uptime | the node restarts itself after about 49.7 days | one restart a board does not make |
| Memory and storage figures | nominal numbers | they say nothing about the PC; the disk is the limit |
| Gateway watchdog | off | a dead gateway is not noticed by the node itself |
| GPS on the simulated clock | none | a simulated mesh has no position or date from GPS |

The whole lists: `core/STUBS.md`, `net/STUBS.md`, `radio/STUBS.md`, `store/STUBS.md`.

## 12. Moving to a newer MeshCom
The file `PIN` names the commit of MeshCom this folder was checked with. A newer MeshCom that uses an ESP32
name this folder does not have yet fails the build with that name; the answer is one line. One trial move to
MeshCom's newest commit of that day (two commits on) broke nothing, needed no new line and took about 20
minutes; that is the routine alone. The first real move, 83 commits and eight days on, met a MeshCom that
writes every line of its log in a new form: it needed one such line, one line in the list of files that are
built, and the new log lines in the proofs and mesh files of this folder that quote MeshCom's log. A node
folder of the older build was started by the newer one and back: call sign and settings stayed.
The steps are in `README.md`.

## 13. When it does not start
The node says why in one line and ends. The most common lines:

| Line | Exit | Meaning |
|---|---|---|
| `node: --dir is missing: every node needs its own folder` | 64 | start it with `--dir=<folder>` |
| `node: unknown option: <name> (command line or node.conf). The options: ...` | 64 | a mistyped option, on the command line or in `node.conf` |
| `node: cannot read <folder>/node.conf: <reason>` | 64 | `node.conf` is there and cannot be read, for example a folder in its place |
| `node: a line of node.conf is too long` | 64 | a line of `node.conf` has more than 1022 characters, a comment line too |
| `[RADIO] radio= must be unix:<path> or tcp:<ipv4>:<port>; not starting` | 64 | a wrong `--radio` value |
| `[NET ]...radio=tcp: needs the network: set net_off=0, or use radio=unix:<path>; not starting` | 64 | a `tcp:` radio while the network is off (`net_off=1`) |
| `[RADIO] radio=tcp: needs the real clock; with --clock=sim use radio=unix:<path>; not starting` | 64 | a `tcp:` radio with a simulated clock (`--clock=sim`) |
| `[RADIO] cannot open radio_password_file; not starting` | 64 | the file named by `--radio_password_file` is missing or unreadable |
| `node: <folder> is in use by another node (or cannot be written)` | 73 | two nodes on one folder |
| `node: <folder>/mac: no hardware address can be read from it` | 73 | the file `mac` cannot be read or does not hold 6 bytes; the node leaves it as it is. Without the file the node makes a new address |
| `saved settings: <file> line <n>: the end line does not match the number of keys. The node does not start and changed nothing; repair or remove that file.` | 78 | a settings file edited by hand whose `end` line does not fit (part 9) |
| `saved settings: <path>: <reason>. The node does not start; check the permissions and the disk.` | 78 | a settings file, or the folder `nvs` that holds them, cannot be made, opened or read, for example because this user may not read it |

These lines come while the node runs on:

| Line | Meaning |
|---|---|
| `[NET ]...cannot open port 80 (asked 80) on <address>: Permission denied` | a normal user needs `--net_port_80=<port>` |
| `[NET ]...cannot open port 8080 (asked 80) on 0.0.0.0: Address already in use` | another node has the port: give each node its `--net_addr` |
| `node: serial1: lost, opening it again` | the device at `--serial1` is gone; `node: serial1: opened` follows when it is back and sends |
| `node: serial1=<path>: cannot be set to <speed> baud` | the device at `--serial1` does not take the speed the firmware asks for; the node reads it at the speed it has |

On the web page:

| What you see | Meaning |
|---|---|
| a text stays in its field after Send | the login may be gone, for example because the node was restarted: if a page password is set, log in again |
| `QRT NOT SENT` and the text in the message list | the queue for sending is full: wait a moment and send again. Do not give `--radio=` when nothing answers at that address |
