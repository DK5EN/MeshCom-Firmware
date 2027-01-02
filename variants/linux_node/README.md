# MeshCom as a Linux program

This folder builds MeshCom's own firmware sources, unchanged, as a normal Linux program (`meshcom-node`),
and a simulated air (`meshcom-air`) on which many such nodes form a mesh on one PC. No display, no Bluetooth.
Everything of it lies in `variants/linux_node/` and `test/test_softnode_*/`; no other file of MeshCom is
changed, and no environment here is in `default_envs`.
How to run a node, for users: `GUIDE.md`.

## Build
In a checkout of MeshCom that holds these two paths:

    pio run -e linux_node -e linux_air     # .pio/build/linux_node/meshcom-node, .pio/build/linux_air/meshcom-air
    pio test -e native_softnode            # the unit checks

Needs GCC, PlatformIO, git, and the development files of Mbed TLS and OpenSSL (libcrypto). The first build of
the air or of the unit checks fetches our bridge's sources at the commit in `PIN` (`air/LICENCES.md`).
Built on x86-64 and on aarch64 (Debian 13 userland, in emulation; not on a Raspberry Pi yet). On aarch64
the unit checks and a mesh of two nodes ran, not the whole of `tools/check`.

## Start a node
    meshcom-node --dir=<folder> [--<option>=<value> ...]

One node is one process with its own folder; a second node needs a second folder. An option can also be a
line `<option>=<value>` of `<folder>/node.conf`; the command line wins. A name that is not in this table
ends the start with exit 64 and the name. That holds for `node.conf` too: a line that no part read was
taken without a word before, now it ends the start.

| Option | Part | Meaning |
|---|---|---|
| `--dir=<folder>` | core | The node's folder, made when it is missing. Needed, on the command line. |
| `--seed=<n>` | core | Start of the node's random numbers. Default: from the PC's random source; 1 under a simulated clock. |
| `--clock=<kind>` | core | `real` (default) follows the PC's clock. `sim` is simulated time: it moves when the node waits, and 1 us per reading of the clock. `sim:unix:<path>` is simulated time that moves only as far as the simulated air at that socket allows. |
| `--epoch=<s>` | core | The date a simulated clock starts at, in seconds since 1970, 0 to 4294967295. Default 1767225600 (2026-01-01T00:00:00Z). |
| `--clock_start_ms=<n>` | core | The node's clock starts at n milliseconds (0 to 4294967295), not at 0 (default). It is there for the checks; a node that restarts starts at 0 again. |
| `--hang_s=<n>` | core | Default 60, 0 = off; real clock only. A node whose running task has not let go, nor fed MeshCom's watchdog, for n seconds in a row writes `node: task <name> has not let go for <n> s` and ends with exit 70. The line is left out when the node's error output is a full pipe. |
| `--loop_step_us=<n>` | core | Microseconds one pass of the firmware's `loop()` costs the node, 0 to 4294967295. Default 1000. |
| `--serial<n>=<path>` | core | What `Serial1` or `Serial2` is connected to: a device, a FIFO or a file (`core/STUBS.md`). Default: nothing. |
| `--net_addr=<ipv4>` | net | The node's own address. Default: every address of the PC (`net/include/net_node.h`). A text that is no IPv4 address (`localhost`) ends the start. |
| `--net_udp_addr=<ipv4>` | net | The address of the node's UDP sockets (MeshCom's server, time server, external UDP) when it is not to be `--net_addr`; 0.0.0.0 = every address of the PC. With `--net_addr=127.0.0.1` the page stays on this PC and a gateway works. Default: as `--net_addr`. |
| `--net_port_<port>=<n>` | net | The node listens on port n where the firmware asks for `<port>`. A number outside 1 to 65535 ends the node when it opens that port. |
| `--net_off=<0 or 1>` | net | 1 keeps the node offline. Default 0; 1 under a simulated clock. |
| `--radio=<where>` | radio | The air or the bridge: `unix:<path>` or `tcp:<ipv4>:<port>` (`radio/SEAM.md`). Default: no radio, frames for the radio are dropped. |
| `--radio_password_file=<path>` | radio | The file with the bridge's password. Default: no password. |

`core/include/port.h` lists what every part gets from the core.

The console is the node's standard input and output. A console line `@<ms> <text>` (a whole number, one
blank) is held until the node's clock shows `<ms>` milliseconds; then the firmware reads `<text>` as if it
was typed. Lines behind a held line wait too, and a line whose time is over is read at once. `<ms>` counts
in the air's clock when the node has one (`--clock=sim:unix:`), else it is what `millis()` shows. Under a
simulated clock such lines need a file as standard input (`< lines.txt`): from a pipe or a terminal the
same input would not give the same run, and the node ends with exit 70 at the first such line. A node
that restarts reads on where it stopped and reads a line it held at that moment again; from a pipe or a
terminal that line is lost.

On a board MeshCom's web page needs a WiFi name and the web server switched on, both typed in once. A PC
is on its network already: an online node that finds no WiFi name in its settings when it starts (a new
folder, `--setssid none`, or the second start after `--cleanflash`) stores the name `linux` and switches
the web server on, so the page is there without a line typed. The name is a placeholder. `--webserver
off` switches the page off, and it stays off as long as a WiFi name is stored. A node kept offline
(`net_off`) stores no name and switches no web server on: it has no page.

With the WiFi name MeshCom treats the node as a board in a WiFi. It sends the first beacon of such a
node about 30 s after the start, not at the start as on an offline node: it does so on a board whose
WiFi is connected before its start is over. While the page is on, three more things hold. The page
listens on every address of the PC unless `--net_addr` is set. The node looks up MeshCom's server
(`meshcom.oevsv.at`) and a time server (`pool.ntp.org`) by itself and asks for the time. And a start
offline (`--net_off=1`, or a simulated clock) takes about 20 s longer: MeshCom waits that long for its
WiFi.

## The parts
| Folder | What it is |
|---|---|
| `core/` | the Arduino, FreeRTOS and ESP32 names MeshCom calls; the node's folder, clock, seed and tasks |
| `net/` | network and web page on Linux sockets, address and ports per node |
| `store/` | saved settings and files in the node's folder |
| `radio/` | the node's side of the radio line (MeshCom's external-radio backend); `radio/SEAM.md` |
| `air/` | the simulated air and the cable to a real bridge |
| `tools/` | `check`, `size.py`, `run_mesh.py`, which runs a mesh from one text file of `meshes/`, and `fetch_pin.py`, which fetches a pinned commit for the build |
| `checks/` | the proofs `tools/check` runs |
| `platformio.ini`, `build.py`, `configuration.h` | the three environments, what they need beyond the ini, the board profile |

What is faked or missing and what that costs a user: the `STUBS.md` of each part. Licences of what is used
unchanged: the `LICENCES.md` of each part. Our own files: MIT, as MeshCom.

## Check
    variants/linux_node/tools/check quick      # on every commit
    variants/linux_node/tools/check full --bridge <binary> --lhpc <checkout>    # on every move of the pin

The check clones MeshCom at the commit the file `PIN` names, copies this repository's two paths over it,
builds there and runs the proofs. It fails when a path of ours exists in MeshCom's tree, when our
`platformio.ini` names a section that is not an environment of ours, when a size ceiling is passed
(`tools/size.py`), or when a file of MeshCom differs after build and proofs. It runs the same in a checkout
of MeshCom that holds the two paths: there a file of MeshCom that differs from the pin fails it at the
start. Its work folder (`--work`, default `~/.cache/meshcom-softnode`) is its own: one check runs in it at a
time, and a folder that holds files and was not left by a check is refused. `tools/check --help` has the rest.

One proof of `full` needs MeshCom as it runs on a board: `checks/interop.py` lets a Linux node and an emulator
node (MeshCom's ESP32 build in QEMU) send each other a message over the simulated air. The emulator is not part
of this tree. With `SOFTNODE_EMULATOR=<program that starts one emulator node>` in the environment the proof
runs. Without it the proof is skipped and its line still starts with "ok"; the reason is in its log,
`proofs-of-interop.log`. The file's first lines say how the program is called.

## Moving the pin
New commit in `PIN`, build, add a stand-in for each new ESP32 name MeshCom uses (with its cost in the part's
`STUBS.md`), compare `lib_deps` in `platformio.ini` with MeshCom's `[libs]` and `[esp32libs]`, then
`tools/check full`. A proof or a mesh file that quotes a line of MeshCom's log fails when MeshCom changed that
line: give it the new text. A proof that a line does not come passes with a text MeshCom no longer writes:
look at each of those by hand.
Row 7 of `checks/once.py` expects the texts MeshCom sends once more today; when MeshCom stops that, take them out of
the row's `copies`, and what part 8 of the guide says about it out of the guide.
