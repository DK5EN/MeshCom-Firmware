# Safeboot OTA: interface contract (2026-09-13)

Binding for the safeboot campaign: firmware (`src/safeboot/`), the OTA page (`src/safeboot/ota.html`),
the OTA client (`tools/webflash.py`) and the abort bench (`tools/bench/ota_abort.py`) are built
against this document in parallel. Change it here first, then everywhere.

## Decisions (operator, 2026-09-13)

- WLAN: STA join as today (driver-selected AP, PMF-off config, auto-reconnect). **AP is not
  started at boot.** If no join after 25 s, `WIFI_AP_STA` is entered: the open AP (SSID = call sign,
  192.168.4.1) comes up and the STA goes on searching. A join that
  succeeds later leaves an already running AP on (no client is dropped); a join within 25 s means
  the AP never appears.
- **Search while the AP is up (changed 2026-12-25, `src/safeboot/wifi_join_gate.h`).** Auto-reconnect is off then and one join
  attempt runs every 20 s. Reason: one radio serves both; with a search every 3 s an upload over the AP took 202 s instead of
  19 s (Heltec V3, iPhone). The search pauses during an upload that came in over the AP, without limit, and while a page was
  requested over the AP within the last 60 s, for 5 min at most in a row. A phone that is only connected does not pause it. An
  upload over the home network that loses the link rejoins as quickly as before. With an address, auto-reconnect is on again.
- **Portal (2026-12-25, `src/safeboot/portal.h`).** While the AP is up the node answers every DNS name with its own address.
  Connectivity checks lead to a small page (`GET /portal`) that tells the user to open `http://192.168.4.1` in the browser. Apple
  checks get that page directly with status 200, the others a 302 to `/portal`. A check succeeds only after the page was shown to
  that client in a browser window, because iOS leaves the network otherwise; the iPhone's own probe follows redirects and does not
  count. The node forgets a client when it hands out its address again. `/portal` does not pause the search, `/update` does.
  Clients on the home network are served as before.
- AP stays open (no password). Fallback-to-app window stays 180 s.
- Scan results: RSSI, channel, auth mode. There is no SNR in the ESP32 scan API.
- Page language: English.
- **Single app slot (bench finding 2026-09-13, Heltec V3 kill50):** both partition tables
  (`partitions-4MB-safeboot.csv`, `partitions-16MB-safeboot.csv`) have exactly one app partition
  (`ota_0`). An upload writes into that slot from the first chunk on, so once an upload has
  started there is **no way back into the previous firmware**; `esp_ota_set_boot_partition(ota_0)`
  refuses the half-written image (`ESP_ERR_OTA_VALIDATE_FAILED`) and the bootloader boots
  safeboot again. Therefore: the safeboot checks the app image at boot and after every abort
  (`app_valid`), the fallback-to-app timer runs only while `app_valid` is true, and with
  `app_valid` false the node stays in safeboot (no reboot loop) until a complete upload succeeds.
  The page says so; `/ota/cancel` answers `409 app_invalid`.

## `GET /ota/info` -> `application/json`

```json
{
  "call": "DK5EN-93",
  "hostname": "DK5EN-93",
  "mdns": "DK5EN-93.local",
  "mode": "sta",
  "uptime_ms": 12345,
  "sta": {
    "configured": true,
    "ssid": "ORBI63",
    "connected": true,
    "bssid": "5A:AF:97:2E:2B:8B",
    "ip": "192.168.1.98",
    "rssi": -43,
    "channel": 6,
    "auth": "WPA2_WPA3_PSK",
    "last_disconnect_reason": 0,
    "join_attempts": 1
  },
  "ap": { "active": false, "ssid": "DK5EN-93", "ip": "192.168.4.1" },
  "scan": {
    "age_ms": 4200,
    "in_progress": false,
    "aps": [
      {
        "ssid": "ORBI63",
        "bssid": "5A:AF:97:2E:2B:8B",
        "rssi": -43,
        "channel": 6,
        "auth": "WPA2_WPA3_PSK",
        "connected": true
      }
    ]
  }
}
```

- `mode`: `"sta"` (STA only, AP not started), `"ap_sta"` (AP started after the 25 s), `"ap"`
  (no SSID configured or `--wifiap on`: AP only, as today).
- `sta.configured` false when the SSID is `none`; then the whole `sta` block carries empty strings / 0.
- `auth` strings follow `wifi_auth_mode_t` names without the `WIFI_AUTH_` prefix:
  `OPEN`, `WEP`, `WPA_PSK`, `WPA2_PSK`, `WPA_WPA2_PSK`, `WPA2_ENTERPRISE`, `WPA3_PSK`,
  `WPA2_WPA3_PSK`, `WAPI_PSK`, `OWE`, `WPA3_ENT_192`, `UNKNOWN`.
- `last_disconnect_reason`: the numeric `wifi_err_reason_t` of the most recent
  `ARDUINO_EVENT_WIFI_STA_DISCONNECTED`, 0 when none.
- `scan.aps` sorted by RSSI descending, at most 20 entries, only the entries with the configured
  SSID first is NOT required (the page sorts/marks). `connected` is true for the BSSID the STA is
  associated with. `age_ms` is the time since the scan finished; `in_progress` true while a
  rescan runs (then `aps` is the previous result).

## `GET /ota/state` -> `application/json`

```json
{
  "state": "aborted",
  "reason": "incomplete_upload",
  "generation": 3,
  "received": 1048576,
  "total": 2182465,
  "image_valid": false,
  "app_valid": false,
  "fallback_in_ms": -1,
  "uptime_ms": 98000,
  "heap_free": 98304,
  "heap_block": 61440
}
```

- `state`: `idle` | `receiving` | `verifying` | `done` | `aborted` | `applying` (AU, 2026-10-05: Safeboot
  inflates a staged `.autoupdate` from the end of `ota_0` at boot; while applying, `fallback_in_ms` is -1,
  cancel and `/ota/start` are refused). A failed apply is reported afterwards as `aborted` with
  reason `apply_failed`.
- `reason`: empty in `idle`/`receiving`/`done`; on `aborted` one of `stale_session`,
  `write_failed`, `client_disconnected`, `stalled`, `incomplete_upload`, `md5_mismatch`,
  `not_bootable` (Updater could not enable/boot-check the written image, or the written image fails the SB-06 identity check at upload verify: `why;hdr|chip|segs|desc`), `activate_failed`
  (the boot partition switch rejected the image), `update_error` (any other `Update.end()`
  failure), `begin_failed`, `inflate_failed` (a `.autoupdate` upload whose zlib stream could not be
  unpacked: bad header, corrupt data or adler32 mismatch); `verifying` is the window between the last chunk and the `Update.end()` verdict.
- `received`/`total`: bytes of the current or last session; `total` 0 when unknown. For a `.autoupdate`
  upload `received` counts the received (compressed) bytes.
- `app_valid`: true when the app partition holds a complete, verified image that also passes the identity checks below (checked at boot and
  re-checked after every abort). False after an aborted upload has written into the single app
  slot: the node then stays in safeboot until a full upload succeeds. It becomes true again after a
  successful upload (state `done`) and is re-checked when the partition switch is applied.
- `heap_free`, `heap_block`: free heap and largest free block in bytes, diagnostics only (bench: proves
  the 44 KB inflate block of a `.autoupdate` upload is released again); may be absent on older Safeboot.
- `fallback_in_ms`: remaining time of the 180 s fallback-to-app window; `-1` while an upload is
  in progress (the window is suspended, the stall watchdog applies instead) and `-1` while
  `app_valid` is false (no fallback possible). `done` means the
  reboot into the app is scheduled.
- The last `aborted`/`done` record stays visible until the next `/ota/start`.

## `GET /ota/scan` -> `text/plain`

Starts an async rescan. `200 OK` when started, `409 busy` while an upload is in progress or a
scan or a join attempt is already running, `409 no_sta` when the STA is not configured. Results appear in
`/ota/info.scan` when `in_progress` returns to false.

## Existing endpoints, unchanged

`GET /update` (page), `GET /ota/start?mode=fr|fs&hash=<md5>`, `POST /ota/upload` (multipart),
`GET /ota/cancel` (`409 app_invalid` when `app_valid` is false). `/ota/upload` answers `200 OK` only when the image was verified, otherwise
`400` with the abort reason text; `/ota/cancel` answers `400` while an upload is in progress.

## Upload formats: `.bin` and `.autoupdate` (since 2026-10-05)

`POST /ota/upload` takes either a raw ESP image (`.bin`) or the same image as a zlib stream
(`.autoupdate`, what the Auto Update stages). No new endpoint, no change to `/ota/start`, no dependence on
the file name: the node decides from the **first byte of the upload body**.

- `0x78` (zlib CMF byte) -> zlib path: the body is inflated on the fly (ROM `tinfl`, 32 KB circular
  dictionary, malloc'ed at the first chunk and freed on done, a data or write error, a
  superseding `/ota/start` and disconnect; after a stall abort it is released at the next chunk) and every produced span goes to `Update.write()`.
- anything else, in particular `0xE9` (ESP image magic) -> raw path, unchanged.
- `hash=` in `/ota/start` is the MD5 of the **inflated image** (the bytes `Update.write()` sees), also
  for a `.zz` upload. The web page computes it with `DecompressionStream('deflate')` + SparkMD5 and
  uploads the compressed file unchanged; a browser without `DecompressionStream` is told to use the
  `.bin` file.
- `inflate_failed` (HTTP 400): bad zlib header, corrupt stream or adler32 mismatch; the rest of that
  request is ignored. A short `Update.write()` stays `write_failed`; a body that ends before the zlib
  stream does (truncated `.zz`) is `incomplete_upload` and `Update.end()` is not called. Once the
  stream is complete, the usual `Update.end(true)` verdict follows (`md5_mismatch`, `not_bootable`,
  `activate_failed`). Bytes after the end of the zlib stream are ignored. A heap shortage for the
  44 KB inflate state aborts with `update_error`.

## Serial markers (unchanged names, complete list)

`[SAFEBOOT];wifi;pmf_off;rc;<n>`, `[SAFEBOOT];wifi;retry;reason;no_connect_12s`,
`[SAFEBOOT];wifi;ap_sta;reason;join_timeout_25s` (replaces `fallback_ap`),
`[SAFEBOOT];wifi;event;<connected|disconnected|got_ip>;reason;<n>`,
`[SAFEBOOT];wifi;search;paused;why;<upload|page>`, `[SAFEBOOT];wifi;search;resumed` (only on a change),
`[SAFEBOOT];portal;dns;<ok|failed>` (once, when the AP comes up),
`[SAFEBOOT];ota;start`, `[SAFEBOOT];ota;abort;reason;<r>`, `[SAFEBOOT];ota;rearm;reason;<r>`,
`[SAFEBOOT];ota;format;<raw|zlib>` (once per upload, when the first body byte is sniffed),
`[SAFEBOOT];ota;verify;result;<ok|unfinished|invalid>` (`invalid`: the identity check refused the image),
`[SAFEBOOT];boot;pointer;safeboot;rc;<n>` (boot pointer put back on Safeboot after such a refusal),
`[SAFEBOOT];ota;slot;erased;rc;<n>` (first 4 KB sector of `ota_0` erased after a refusal),
`[SAFEBOOT];ota;end;result;<success|error>`,
`[SAFEBOOT];fallback;reason;<timeout|cancel>`, `[SAFEBOOT];app;image;<valid|invalid>;rc;<n>` (at boot,
at upload verify and after every abort). When `esp_image_verify()` succeeded but an identity check rejects the image, the line is
`[SAFEBOOT];app;image;invalid;rc;0;why;<hdr|chip|segs|desc>`; the `valid` line and a plain verify failure
(no `why`) are unchanged.

**App image identity checks (SB-06, `src/safeboot/app_check.h`):** after `esp_image_verify()` succeeds,
`checkAppImageValid()` additionally requires (in this order, first failure is reported): `hdr` the image
header is readable from flash; `chip` the header `chip_id` equals the running chip (ESP32 0x0000, ESP32-S3
0x0009); `segs` header `segment_count` is 1..16 (`ESP_IMAGE_MAX_SEGMENTS`); `desc` the `esp_app_desc_t` is
readable and its `magic_word` is `0xABCD5432`. Chip and segment count are also checked inside
`esp_image_verify()`; the repeat only gives a readable reason. Header and desc are read from flash (the former `SAFEBOOT_APP_VALID_VIA_SET_BOOT_PARTITION` fallback path
was removed, SB-07). No SHA-256 by design. No `project_name` check (operator decision 2026-11-07): every Arduino-ESP32 build carries the generic
`arduino-lib-builder`, so the check would not tell MeshCom from other Arduino images, and a framework switch
that changes the name would make every Safeboot in the field refuse every new app.

**Upload verify (SB-06-DESC):** `Update.end(true)` has already moved the boot pointer to `ota_0` and
`esp_image_verify()` accepts any structurally valid image (the release `bootloader.bin` has no app desc).
So the completion handler runs `checkAppImageValid()` before `onVerified()`. The check itself prints
`app;image;invalid;rc;0;why;<...>` first. On refusal the handler then does the following: the boot pointer goes back to the Safeboot partition (`boot;pointer;safeboot`), the first 4 KB sector of
`ota_0` is erased (`ota;slot;erased`; the slot can then never boot, even if the pointer write failed, and a
later upload writes from offset 0 and re-creates it), `app_valid` is cleared in the same critical section as
`onVerified(false, not_bootable)` (so a cancel in the window before the Abort is drained is refused), and
`ota;verify;result;invalid` is printed. When the Abort is drained, the boot check prints a second
`app;image;invalid;rc;<n>` line without `why`. A refused route to `ota_0` logs `fallback;result;app_invalid;rc;259`
(259 = `ESP_ERR_INVALID_STATE`, chosen to tell it apart from `rc;-1`, no partition). Every route to `ota_0`
(`SwitchPartition`, timeout/cancel `RebootToApp`) goes through `setBootPartition_APP()`, which re-runs the
check and returns false (no restart) when it fails.

## State machine (host-testable, `src/safeboot/ota_state.h`)

Pure C++ (no Arduino), driven by events with an injected clock in ms:
`onStart(gen, total)`, `onChunk(len, now)`, `onFinal(verified_ok, now)`, `onDisconnect(gen, now)`,
`onCancel(now)`, `tick(now)`, `setAppValid(bool)` (false: tick never emits the timeout reboot,
`fallback_in_ms` is -1, cancel is refused). Outputs: current `/ota/state` record, and actions the caller
must perform (`abort(reason)`, `switch_partition`, `reboot_to_app`). Constants: stall 30 000 ms,
fallback 180 000 ms. Signed deltas everywhere (the TM-46 cross-task race).

## Staged apply (Auto Update, #1187, since 2026-10-05)

Before WiFi starts, Safeboot reads NVS `fwstage`/`rec` (FWS2, 112 B, written by the app). If present:
CRC32 of the staged `.autoupdate` at `ota_0 + off` (before any erase), erase `[0, roundup4K(ilen))`, inflate
with the ROM `tinfl` into `ota_0`, `esp_image_verify`, set boot, drop the record (keep `last`), restart.
Markers: `[SAFEBOOT];apply;start;tag;..;zlen;..;ilen;..;try;N`, `[SAFEBOOT];apply;ok;bytes;..;ms;..`,
`[SAFEBOOT];apply;fail;<reason>`, `[SAFEBOOT];apply;retry;restart;try;N`. Power-type failures keep the
record and restart (at most 3 tries, NVS `fwstage`/`tries`); deterministic failures drop it and `last`.
Any entry into Safeboot (also a manual `--ota-update` for a web upload) applies a staged record first. A web upload (`/ota/start`) then drops the record (keep `last`), even if the upload later fails.

## Capability version (AU-12, since 2026-10-05)

The Safeboot image's `esp_app_desc_t` is blank, so its capability version travels as one marker literal in
the image: `MCSB;ver;NNN` (3 digits), emitted by `src/safeboot/main.cpp` from `SAFEBOOT_MARKER` in
`src/safeboot/safeboot_ver.h`, plus the boot line `[SAFEBOOT];ver;N`. The app scans the `safeboot` factory
partition once per boot (`fwNetSafebootVersion()`, 256 B chunks) and derives:

| Version | Meaning                                                                                   |
| ------- | ----------------------------------------------------------------------------------------- |
| -1      | no `safeboot` partition, or unreadable                                                    |
| 0       | no marker and not AU-aware (older than the staged-apply image): too old                   |
| 1       | no marker, but the strings `FWS2`, `fwstage` and `nocap` are all present (first AU image) |
| N >= 2  | marker found; N is the Safeboot capability version (current: 3)                           |

`AU_SAFEBOOT_MIN` (currently 1) is the lowest version auto update runs on. Raise `SAFEBOOT_VERSION` whenever
Safeboot gains behaviour the app relies on, and `AU_SAFEBOOT_MIN` in the same change if the app needs it; a
Safeboot newer than the app knows is accepted. While `fwNetSafebootCapable()` is false (version below the
minimum, or the handover-failure flag `nocap` set): `--autoupdate auto` is refused
(`[ERR];autoupdate;safeboot_too_old`), a stored auto mode drops to notify at boot
(`[AU];refuse;safeboot_too_old;mode;notify`), the automatic handover is blocked, the web dropdown is greyed
out with a footnote ("flash once with the web flasher"), and `--update status` ends in
`;safeboot;old;sbver;N;sbneed;M`. Notify, off and `--update apply` stay available. A manual `--ota-update` (console, web button) is not
refused on an old Safeboot: it prints `[AU];ota-update;note;safeboot_too_old;ver;N;need;M;nocap;0|1;proceeding` and reboots
into Safeboot anyway (OTA-SAFEBOOT-01, operator decision: warn and proceed, no override word). The warning
appears when the web status says "old" (version below the minimum or `nocap` set after a failed handover) and goes to the
serial console only: the web button and BLE do not show it. Two edge cases differ from the web status: an unreadable
Safeboot (version -1) proceeds without the warning (the reboot reports the missing partition), and a DIO bootloader
with `nocap` set warns "old" while the web says "dio". OTA and auto update never replace Safeboot; only the web flasher does.

## Rules for builds and updates

- **Every ESP32-S3 board is built with `flash_mode` `qio`.** Behind a DIO bootloader the IDF 5 Safeboot misreads
  NVS and `ota_0`, and the settings are lost; the app itself runs fine, so nothing else shows it. A node with a DIO
  bootloader is repaired by one run of the web flasher (v4.40a.10.20 or newer). `--update status` ends in `boot;qio`
  or `boot;dio`; with `dio` the firmware refuses auto update and `--ota-update`
  (`[ERR];safeboot;bootloader_dio;renew with the web flasher`).
- **An update through the app, the web page or Auto Update never replaces Safeboot.** A new Safeboot needs the full
  web flash.
- **nRF52: the Bluetooth firmware update (DFU) needs no login.** Anyone within Bluetooth range can use it. Risk
  accepted on 2026-11-07.

## Memory rules for Auto Update (ESP32)

- No TLS buffers are reserved while the node is idle. A check or download job takes them and releases them.
- mbedTLS is the prebuilt one: the input and the output record buffer are 16 717 bytes each. A download needs
  about 70 KB of internal heap on a board without PSRAM. The free-heap floors before TLS are in `src/fw_update.h`
  (`fwGateMinFree()`) and `src/esp32/fw_update_net.cpp` (`FWNET_MIN_IFREE_PSRAM`, `FWNET_MIN_BLOCK`).
- Certificate chain verification stays on. The checksum of the image comes from the verified api.github.com
  connection.
- On an ESP32 without PSRAM the trial unpack of the staged image can lack memory. It is then run on the next boot,
  before WiFi and Bluetooth start, and the handover follows.
- On the ESP32-S3 only the Bluetooth host stack (NimBLE) is stopped to free memory, never the radio controller
  (stopping and restarting it crashes), and only after a linked phone was disconnected.
- CI fails when the static RAM of a board environment grows by more than 1 KB over its baseline
  (`tools/resource_watch.py`).
