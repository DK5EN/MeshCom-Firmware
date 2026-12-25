# Bench OTA regression

Proves that a WiFi-capable node can be re-flashed over the air, unattended,
and comes back the same node it was: reachable, same hardware, WLAN rejoined,
settings unchanged, no crash loop. It covers the ESP32 bench boards; the
RAK4631 has no WiFi and stays on its UF2/DFU path.

Tools:

- `tools/webflash.py` — the OTA client library + CLI (safeboot trigger, poll,
  upload, poll). `flash()` is importable and returns a structured
  `OtaResult`; no `sys.exit()` anywhere below `main()`.
- `tools/bench/ota_regression.py` — holds one USB serial session open for the
  whole run, drives `webflash.flash()` against the node's HTTP server, and
  cross-checks the result against what the node itself prints on serial.
- `tools/bench/test_ota_regression.py` — the state machine and its
  assertions against an injectable fake serial port and fake HTTP node, no
  hardware required (`python3 -m unittest tools/bench/test_ota_regression.py`).

## Bench fleet

The nodes, their board env, USB serial number and last seen address are in `tools/bench/fleet.json`.
The OTA regression runs on the ESP32 nodes (`heltec-1` DK5EN-1, `t-deck-14` DK5EN-14, `t-beam-92`
DK5EN-92; also `t-lora-91`). Addresses come from DHCP with a short lease: confirm them with
`tools/bench/identity_guard.py` before use. Bench nodes are normally reached over the network, but
this script holds a USB serial session as its witness, so the node under test must be on USB for the
run. Find the port by the USB serial number, not by its name.

The OTA endpoint (`/callfunction/?otaupdate`) does not exist with the web server off; `--info` prints
`...Webserver on/off`. Enable it once if needed (it persists):

```
python3 tools/bench/serial_session.py <port> --wait-boot "--webserver on"
```

## Running it

```bash
python3 tools/bench/ota_regression.py \
    --port <port> --env ttgo_tbeam --node t-beam-92 \
    --ip <address>                          # or --host dk5en-92.local

# re-derive a verdict from a previous run's serial.log, no hardware
python3 tools/bench/ota_regression.py --parse-only <serial.log>
```

`--node` names the entry in `fleet.json` for the identity guard. Firmware defaults to
`.pio/build/<env>/firmware.bin`; override with `--bin PATH`. `--settings-check` turns a settings drift
across the flash from a warning into a hard failure (off by default, see below). Each run writes
`serial.log`, `summary.json` and `summary.txt` into its run directory and exits 0 (PASS) or 1 (FAIL).

## What is asserted

1. **Reachable and identified** — `webflash.node_info()` against `/` reports
   the hardware string the env expects (`webflash.ENV_HARDWARE`) before anything is triggered. A mismatch aborts
   before safeboot is ever entered (`--force` skips this).
2. **Safeboot round trip** — `/callfunction/?otaupdate`, poll `/update`,
   `/ota/start?mode=fr&hash=<md5>`, `POST /ota/upload`. The md5 sent to
   `/ota/start` is what the firmware's own `Update.setMD5()` verifies the
   upload against (`src/safeboot/ElegantOTA.cpp`) — a corrupted or
   mismatched upload is rejected before it ever reaches flash, so an
   `ota.ok` result already proves that exact image was written.
3. **A real reboot, witnessed on serial, not just HTTP** — the serial log
   must show safeboot's own `"OTA update finished successfully!"`, then the
   app's ready line and got-IP line (the script translates the new log format back
   to the old wording with `tools/meshlog`). This is
   checked independently of what the HTTP poll saw, so a cached or stale
   HTTP response can't be mistaken for a genuine reboot.
4. **WLAN rejoined** — post-flash `--wifistat` reports a non-`0.0.0.0`
   `localip`.
5. **Hardware unchanged** — post-flash `--info` reports the same hardware
   string as the pre-flash snapshot and the env's expectation.
6. **Settings survived the flash** — a pre/post snapshot taken purely over
   serial (`--info`, `--maxhop`, `--lora`, `--wifistat`; a channel the OTA
   itself never touches) is diffed on callsign, webserver flag, maxhop
   text/pos, LoRa frequency/power/BW/SF/CR, and WLAN SSID. Settings live in a
   separate NVS partition the app-image OTA does not overwrite, so this is
   expected to hold — the check exists to catch a regression in that
   assumption, not because drift is likely. Off by default a mismatch is a
   `WARN`; `--settings-check` makes it a hard `FAIL`.
7. **No crash loop** — at most 2 `rst:0x` resets after the OTA trigger
   (app→safeboot, safeboot→app are both expected and legitimate resets); a
   3rd is flagged as a possible boot loop.

### On the "build fingerprint"

A bench run typically re-flashes the _exact bytes already running_ — there
is no second, differently-built image sitting around, and building one here
is out of scope (`pio run` races the other envs mid-wave). "The version and
build date/time read the same before and after" is therefore the _expected_
outcome, not a failure: what the run actually proves is the full
safeboot → upload → verify → reboot round trip completing and the node
landing back in the same state it left, evidenced by the serial reboot
markers and the settings snapshot — not a version bump. `summary.json`
records `ota_md5` (the hash the upload was verified against) and the parsed
`build` field of `--info` in both `before` and `after` so a run against a
genuinely different image (a real firmware update) shows the same fields
changing meaningfully.

## Truncated upload must not switch partitions (manual)

No run of this check is recorded. It is the bench proof for the fail-closed completion gate in
`src/safeboot/ElegantOTA.cpp` (`_ota_image_valid`, false from `/ota/start`,
set true only after `Update.end(true)` plus `Update.isFinished()`).

Board: a **4 MB single-slot** ESP32 — the Heltec V3 (`DK5EN-1`) or the
T-Beam (`DK5EN-92`). The 16 MB T-Deck is the wrong instrument here: its
bootloader's slot validation masks the defect.

Procedure:

1. Hold a USB serial session open on the node (`tools/meshlogger.py` or the
   harness's own session) for the whole run.
2. Trigger safeboot and start an upload exactly as `webflash.flash()` does —
   `/callfunction/?otaupdate`, poll `/update`, `/ota/start?mode=fr&hash=<md5>`,
   then `POST /ota/upload`.
3. **Kill the upload mid-transfer** — close the TCP connection at roughly
   50 % of the body, before the last chunk. `curl --limit-rate` plus a
   `SIGKILL`, or a socket write that stops and closes, both do it.

Assertions:

- The POST completes with **HTTP 400**, body `Upload incomplete: image never
verified` (or the `Update` error string if one was set).
- Serial shows `[SAFEBOOT];ota;abort;reason;incomplete_upload` and **no**
  `[SAFEBOOT];ota;verify;result;ok`.
- Serial shows `[SAFEBOOT];ota;end;result;error` — **not** `success`, so
  `setBootPartition_APP()` never runs.
- The node stays in safeboot and recovers via the 180 s fallback, not by
  booting a half-written app image.

Control arm: the same run without the kill must still produce
`[SAFEBOOT];ota;verify;result;ok`, `result;success` and a normal reboot — the
gate must not have broken the good path.

## `--parse-only`

Re-derives the verdict from an existing `serial.log` with no hardware or
network: it splits the log on the last `"OTA update finished successfully!"`
line into a before/after half, parses each half's settings snapshot the same
way the live run does, and checks `[BOOT];ready`, WLAN reassociation, reset
count and the settings diff. Useful to re-score a run after tuning the
diff/timeout logic, or to inspect a log saved from a run interrupted before
it wrote `summary.json`.

The state machine and its assertions are covered without hardware by
`tools/bench/test_ota_regression.py`.
