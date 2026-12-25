# Bench run runbook: full regression on the bench fleet

Stage 3 of `tools/regression.sh` runs `tools/bench/bench_suite.py`, the entry point for the whole
bench run. This document says what it needs, what it does not cover and what to check by hand. Running
it unattended on a schedule is not built.

## 1. Prerequisites

| Item         | Requirement                                                                                          |
| ------------ | ---------------------------------------------------------------------------------------------------- |
| Host         | macOS with this repository, PlatformIO (`pio`), Python 3 with `pyserial`, `uv`                       |
| Nodes        | `tools/bench/fleet.json`: callsign, board env, USB serial, last seen address                         |
| Access       | ESP32 nodes over the network (console port 2323, password from `.env`); the RAK4631 over USB serial  |
| USB          | `bench_suite.py` and the harnesses hold a serial port: nodes under these tools are attached by USB   |
| Port hygiene | no other client on a port (`lsof <port>`), Chrome Web Serial closed                                  |
| Identity     | `tools/bench/identity_guard.py` before any test; addresses are DHCP leases and go stale within hours |

Facts that bite: opening a serial port **reboots every ESP32** node; the RAK4631 does not reboot but
stays silent unless DTR is asserted. Ports are matched by USB serial number, never by port name.

Rules: test traffic only to group `9999` or as a direct message to an own node, never a broadcast,
never a foreign callsign, TX power at most 2 dBm. DK5EN-98 is the production gateway and never a bench
node. (Some harnesses, among them `tdeck_harness.py` and `oled_harness.py`, still use `TEST` as destination, which is a personal message to
a station of that name, not a group.)

## 2. Running it

```sh
python3 tools/bench/bench_suite.py --dry-run     # plan only
python3 tools/bench/bench_suite.py               # harness + OTA on what is attached
python3 tools/bench/bench_suite.py --flash       # build and flash every attached node first
python3 tools/bench/bench_suite.py --extudp --deepsleep --soak-seconds 120
```

Steps run one after another. Every step is a subprocess with its own log under `--out`, the result is
`bench-summary.json`, and any failed step gives exit 1. Nodes that are not attached are skipped and
reported, not failed. Per node it prepares the bench settings, runs the board harness and the web GUI
badge test, runs the OTA regression on the WiFi boards, and at the end a LoRa exchange between all
attached nodes (`mesh_exchange.py`). `--no-prepare`, `--no-badge`, `--no-mesh`, `--no-ota` switch
steps off.

Any `Guru Meditation`, unexpected `rst:0x`, `Backtrace:` or `abort()` in a raw log is a failure
whatever the harness verdict says.

Flashing by hand (ESP32 app image at `0xC0000`, RAK4631 by serial DFU) and per-board details are in
the variant `platformio.ini` files.

## 3. Checks by hand

- Eye: T-Deck map and message bubbles, OLED pages show content.
- Ear: message tone and start tone are audible.
- AP-reboot recovery: [bench-ap-reboot.md](bench-ap-reboot.md) (the Mac loses its own WLAN).
- OTA on one node: [bench-ota-regression.md](bench-ota-regression.md).
- EXTUDP: [bench-extudp-regression.md](bench-extudp-regression.md) (not part of the default run).
- T-Deck display: [tdeck-display-test.md](tdeck-display-test.md).
- Taking a node off the air without powering it down: [bench-airgap.md](bench-airgap.md).

Power draw is not measured on the bench; field testers measure it.

## 4. Wired setup instead of over the air

For tests that need a repeatable RSSI and isolation from the live mesh, connect two boards by cable:

```
[board A] --SMA-- [30-40 dB attenuator] --SMA-- [board B]
     |                                              |
    USB                                            USB
     \______________ host (harness) _______________/
```

Start around 40 dB and adjust by the reported RSSI: well above the SX1262 sensitivity floor, far below
saturation. Never connect two transmitters without attenuation. Without an attenuator: minimum
`--txpower`, antennas off, boards a few metres apart, a bench frequency; note in the run record which
mode was used.

**Frequency check.** `--txfreq` accepts 430 to 439 MHz and 869.4 to 869.65 MHz, with half the bandwidth
kept clear at each edge. Set a bench frequency inside 430-439 MHz, clearly away from the MeshCom
channel, on **both** nodes and verify it with `--lora` before every run. A test that silently ran on the
production frequency is worse than no test. Operating a transmitter needs an amateur radio licence.

## 5. Run record

Keep per run: branch and commit, date and time, the summary and per-harness JSON, the raw logs, the
operator checks. A run whose log shows harness errors is void: fix the tool and repeat.
