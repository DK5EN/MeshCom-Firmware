# Campaign RM-PORT-01: five ideas from the RM mod

State 2026-12-25: waves 1 to 5 are built, reviewed and checked on the bench as far as noted below. **Open: the app side of
the gateway over the phone, checks on a phone (upload, wrong password, return to the home network), and boards that were
not on the bench.** Push, release, wiki and upstream PRs need their own approval.

The [RM mod 4.41a-rm11](https://github.com/kocelll/meshcom-kocel) publishes binaries and a README, no source. We take the
idea only, write our own code from the behaviour we want, and name the source of the idea. The binaries are not taken
apart, and no claim from its README counts as fact until it is measured here.

## Rules for this campaign

Each rule comes from a contribution that was reworked, refused or reverted. A change that breaks one goes back.

| No. | Rule                                                                                                                                                                                                                        | Case                                               |
| --- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------- |
| 1   | **One code path for all boards.** Decision logic in a pure header with a host test; boards differ only by a capability or a pin in the variant. No `#if BOARD_X` in shared logic. Every env is listed: gets it, or why not. | #1220 (one board, one sensor), #1351               |
| 2   | **A change for one board must not reach another.** Compare strings and sizes of RAK4631, Heltec V3 and T-Beam images before and after.                                                                                      | #1351 (every RAK4631 called itself FakeTec)        |
| 3   | **Off means off after the update.** New settings get their own key; a settings bit is used only after `git log -S` shows it was never used.                                                                                 | #1219, #1227 (old bit switched the feature on)     |
| 4   | **No new transmission without the user switching it on**, with its own minimum interval.                                                                                                                                    | #1219, #1227                                       |
| 5   | **"OK" only after the effect.** A reply, a log line or a page says what the other side confirmed, not what was queued.                                                                                                      | #1227 (`tx;ok` before the server had answered)     |
| 6   | **Nothing blocks the main loop.** Every call that can wait names its limit in its real unit. No waiting in Bluetooth, radio or timer callbacks.                                                                             | #1227 (`setTimeout(20)` meant 20 seconds)          |
| 7   | **Switched off costs nothing.** Buffers are allocated on first use; RAM and IRAM regions come from the link map of the tightest boards, not from the summary line.                                                          | #1227 (about 500 B on every ESP32)                 |
| 8   | **The Bluetooth settings frames are full** (244 bytes). New settings go to the web page and console first; the worst case is a test.                                                                                        | #1219, #1227                                       |
| 9   | **Input is checked at every door:** console, web, Bluetooth, JSON import, remote management, stored value at boot.                                                                                                          | #1269 (callsign broke the header)                  |
| 10  | **Architecture first.** A new way into the server or a new protocol is agreed before code.                                                                                                                                  | #1227 (refused for this reason)                    |
| 11  | **No stray files, no reformatting, no copied number.** Figures come from the build of the final commit; "tested" names board and date.                                                                                      | #1351 (24,000 lines for about 150 lines of change) |

On top, for every wave: `REVIEW.md` R1 to R4 and the F- and H-rules, and the internal audit checklist. The brief names the
checks that apply, the advisor goes through them one by one, and a deviation is written down with its reason.

## Built

| Wave | What                                                                                                                                                                                                  |
| ---- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1    | Update mode pauses the search for the home network while an upload or a page is active; portal page (`src/safeboot/`)                                                                                 |
| 2    | E22 note: the TX power setting is the drive of the radio chip, not the power at the antenna (`LORA_MODULE_PA_HINT`)                                                                                   |
| 3    | Gateway over the phone, firmware side, `--gwphone on\|off`, default off ([phone-gateway-api.md](phone-gateway-api.md), [phone-gateway-app.md](phone-gateway-app.md), `tools/bench/phone_gw_relay.py`) |
| 4    | State of the own message on the OLED (`src/tx_status_page.*`, `HAS_TX_STATUS_PAGE`, off on the RAK4631)                                                                                               |
| 5    | `--beep dm\|group\|alarm on\|off` and a melody per kind, also on the web page                                                                                                                         |

No alarm by message text (EMC, SOS): any station could trigger it; the emergency group covers the need. The notification
switches are not for the T-Deck family and not in the JSON export.

## Checked on the bench (2026-12-25)

- **Update mode, cause:** with the old Safeboot a Heltec V3 took 202 s for an upload while it searched for its home network,
  19 s without the search. With the new Safeboot: update over WiFi in 37 s (Heltec V3) and 43 s (T-Beam); on an iPhone the
  portal window opens by itself and the search pauses while the update page is open.
- **E22 hint:** host test only (`tools/tests/test_e22_power_hint.py`); no E22 on the bench.
- **Gateway over the phone:** all ESP32 boards, T114, T-Echo, FakeTec; left out on the RAK4631 (95.4 % flash, limit 95 %).
  Heltec V3 with WiFi off and the Python relay, group text and direct messages both ways. T-Beam as an ordinary WiFi
  gateway as before.
- **OLED send state:** Heltec V3 shows sent and ACK, then the main page; a dark display stays dark.
- **Notification:** commands checked on Heltec V3 and T-Beam, the sound itself not.
- **Flash:** unused parts of the ESP-IDF libraries are left out (`src/esp32/idf_override/idf_unused.c`), which gave 44 KB
  back in the update area; a panic still prints its backtrace and restarts (Heltec V3).

## Open

The operator approved publishing the new Safeboot with `v4.41a.12.26` on 2026-12-25. Phone checks still open:

- Upload from a phone over the node's own network with the new Safeboot; the pause during an upload is only host-tested.
- Wrong password of the home network, and a home network that comes back.
- Three uploads each on Heltec V3 and T-Beam with the home network absent, each under 40 s.
- Android (no device); older versions may close the portal window after the connection check succeeds.
- The update page lost one of its three test buttons; the final layout is not checked on a phone.

App side and unchecked boards:

- The app: the relay is not built there. Not tested: the real app, iOS in the background.
- Not tested on a device: T114, T-Echo, FakeTec; the way back from the relay to WiFi (host test only); phone away for
  5 minutes; a DM to a switched-off call on the OLED; melody on a T114.
- Known limit: a replayed text is lost for the server when Bluetooth drops twice in a row while it is on its way.

## Budgets

- RAK4631 never above 95 %. T-Beam SX1262/SX1268: at least 6 KB stay free in the update area.
- New settings get their own key; `FLASH_STRUCT_VERSION` stays, an older firmware ignores them.
- Bench rules: server TT only, 2 dBm, group 9999 or direct messages between own nodes.
