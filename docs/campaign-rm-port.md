# Campaign RM-PORT-01: five ideas from the RM mod

State 2026-12-25: **approved by the operator. Wave 1: done, two phone checks open (see there). Wave 2: done (wiki text published 2026-12-25, hint on the setup page). Wave 3a: interface draft 3 after a second review, registration state over the relay decided 2026-12-25. Waves 3 to 5: built, reviewed and bench-tested together, results below; the app side of wave 3 is open.** Local commits on `fork-dev` and flashing of DK5EN-1, -90 and -92 are covered; push, release, wiki and upstream PRs are not. Base `21dc33f4b`.

| Idea                   | Decision 2026-12-25                                                                    | Wave |
| ---------------------- | -------------------------------------------------------------------------------------- | ---- |
| Update mode and WiFi   | reproduced, fix it, and add a portal page                                              | 1    |
| E22 power limit        | documentation only, no limit in the firmware                                           | 2    |
| Send state on the OLED | build it, behind a compiler flag that is off for the RAK4631                           | 4    |
| Gateway over the phone | build the firmware now, then a Markdown for the app maintainer with what the app needs | 3    |
| Notification per kind  | switches and melodies                                                                  | 5    |

The [RM mod 4.41a-rm11](https://github.com/kocelll/meshcom-kocel) publishes binaries and a README, no source. We take the
idea only, write our own code from the behaviour we want, and name the source of the idea. The binaries are not taken apart,
and no claim from its README counts as fact until it is measured here.

After a compaction: re-read `~/.claude/skills/orchestrate-waves/SKILL.md` and the reference for the next step first.

## What the code shows today

| Topic                | Today                                                                                                                                                                                                                          |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Update mode and WiFi | `src/safeboot/main.cpp`: auto-reconnect stays on after the own network opened (line 273), plus a join every 20 s (line 1008). Reproduced 2026-12-25 (wave 0). Same code upstream.                                              |
| Way to the field     | Auto Update writes only the application. A new Safeboot reaches a node only by the web flasher or a cable. Room: `safeboot.bin` 691,888 of 720,896 bytes.                                                                      |
| E22 modules          | `TX_POWER_MAX` is 22 on all E22 builds, whatever module is soldered on. The value is the drive of the radio chip, not the power at the antenna. Three places set it: `lora_setchip.cpp:138`, `:631` and `esp32_main.cpp:2732`. |
| Own text on the OLED | Not shown when sent. The states exist (`src/own_msg_status.*`: heard, ACK, failed, held). `ownMsgStatusSet()` is the common point; three late-ACK calls bypass `setOwnMsgStatus()`.                                            |
| Notification         | `src/beep_core.h` already has: DM as Morse callsign, own tone for groups, alarm with repeat, emergency group, buzzer pin, LED pin, end by button. Missing: a switch per kind, a choice of melody.                              |
| Gateway              | `handleUdpFrame()` is one handler for both platforms; sending is behind `UdpDrainPort`. About 25 places ask for an IP address. nRF52 boards without Ethernet compile the path empty.                                           |
| Flash                | RAK4631: 2,952 bytes left to the 95 % limit. T-Beam SX1262 and SX1268: 8 KB left in the update area. T114, T-Echo, FakeTec: about 280 KB free.                                                                                 |

## Rules for this campaign

Each rule comes from a contribution that was reworked, refused or reverted. A wave that breaks one goes back.

| No. | Rule                                                                                                                                                                                                                              | Case                                               |
| --- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------- |
| 1   | **One code path for all boards.** Decision logic in a pure header with a host test; boards differ only by a capability or a pin in the variant. No `#if BOARD_X` in shared logic. Each wave lists every env: gets it, or why not. | #1220 (one board, one sensor), #1351               |
| 2   | **A change for one board must not reach another.** Compare strings and sizes of RAK4631, Heltec V3 and T-Beam images before and after.                                                                                            | #1351 (every RAK4631 called itself FakeTec)        |
| 3   | **Off means off after the update.** New settings get their own key; a settings bit is used only after `git log -S` shows it was never used.                                                                                       | #1219, #1227 (old bit switched the feature on)     |
| 4   | **No new transmission without the user switching it on**, with its own minimum interval.                                                                                                                                          | #1219, #1227                                       |
| 5   | **"OK" only after the effect.** A reply, a log line or a page says what the other side confirmed, not what was queued.                                                                                                            | #1227 (`tx;ok` before the server had answered)     |
| 6   | **Nothing blocks the main loop.** Every call that can wait names its limit in its real unit. No waiting in Bluetooth, radio or timer callbacks.                                                                                   | #1227 (`setTimeout(20)` meant 20 seconds)          |
| 7   | **Switched off costs nothing.** Buffers are allocated on first use; RAM and IRAM regions come from the link map of the tightest boards, not from the summary line.                                                                | #1227 (about 500 B on every ESP32)                 |
| 8   | **The Bluetooth settings frames are full** (244 bytes). New settings go to the web page and console first; the worst case is a test.                                                                                              | #1219, #1227                                       |
| 9   | **Input is checked at every door:** console, web, Bluetooth, JSON import, remote management, stored value at boot.                                                                                                                | #1269 (callsign broke the header)                  |
| 10  | **Architecture first.** A new way into the server or a new protocol is agreed before code.                                                                                                                                        | #1227 (refused for this reason)                    |
| 11  | **No stray files, no reformatting, no copied number.** Figures come from the build of the final commit; "tested" names board and date.                                                                                            | #1351 (24,000 lines for about 150 lines of change) |

On top, for every wave: `REVIEW.md` R1 to R4 and the F- and H-rules, and the internal audit checklist. The brief names the
checks that apply, the advisor goes through them one by one, and a deviation is written down with its reason.

## Waves

One wave after the other. Each one: writer, cheap checks, advisor (Opus, medium), a second reviewer with real and hostile
input for waves 1 and 3, red/green proof by the orchestrator, device check, commit on `fork-dev`. Full gate at the end of
wave 5. No push, no release, no upstream PR without a new approval.

### Wave 0: reproduce and measure

- Heltec V3 (DK5EN-1) in update mode, home network absent, then with a wrong password: serial log, upload from a phone.
- **Result 2026-12-25 (DK5EN-1, Safeboot 3, iPhone, `heltec_wifi_lora_32_V3.bin` 1,955,952 B), one upload each:** confirmed.
  - Home network absent: a search every 2.9 s without a pause, 68 during the upload. Upload 202 s, about 10 kB/s, stalls up
    to 3.1 s, first WiFi connect from the phone failed. The upload completed; no abort seen.
  - Own network only (`--wifiap on`, no search): 19 s, about 110 kB/s, no stall over 1.2 s.
  - No portal page opens on the phone; the user has to know `192.168.4.1`.
  - Not tested: wrong password, Android, T-Beam. They move to the acceptance of wave 1.
- Open: where the flash goes on RAK4631 and T-Beam SX1262. Waves 3, 4 and 5 compete for 2,952 bytes on the RAK4631.
  Order when it does not fit: phone gateway, send state, notification. The operator is asked before a board loses one.

### Wave 1: update mode keeps its own network

- The search for the home network pauses while an upload runs, or while a page of the update mode was requested in the last
  60 s, with an upper limit. A phone that is merely connected does not pause it: the network is open, and a remembered phone
  would otherwise block the way home for good.
- Auto-reconnect stays on until the own network opens after 25 s, is then replaced by the timed search, and returns once the
  node has an address. Search and join never overlap.
- Portal page: the node answers the connection check of the phone (DNS plus the check addresses of iOS and Android), so the
  phone opens a page by itself. These automatic requests do not count as "a page was requested" above.
- File upload inside the portal window is tested on iOS and Android first. Where it does not work, the page only says: open
  `http://192.168.4.1` in the browser.
- `safeboot.bin` has 29,008 bytes left. If both do not fit, the fix of the search goes first.
- Changes the recorded decision "the search keeps running for the whole window" in `docs/safeboot-ota-contract.md`.
- **Accepted when:** three full uploads each on Heltec V3 and T-Beam with the home network absent, each under 40 s; a home network that comes
  back is still joined; the wrong-password case; an Android phone with mobile data on.
- Publishing the new Safeboot images needs its own approval.

**Result, 2026-12-25.** Code in `src/safeboot/wifi_join_gate.h`, `portal.h` and `main.cpp`, tests in `test/test_safeboot_join`.

- **Cause, measured on a Heltec V3 with an iPhone and the old Safeboot:** 202 s for an upload while the node searched for its
  home network (68 attempts), 19 s without the search.
- **Heltec V3, iPhone:** the portal window opens by itself, its Safari button opens the update page in Safari, and the search
  pauses while that page is open. The page then lost one of its three test buttons; the final layout is not checked on a phone.
- **Home network:** update with the new Safeboot over WiFi in 37 s (Heltec V3) and 43 s (T-Beam).
- **Open before the images are published:** an upload from a phone over the node's own network with the new Safeboot. The
  pause during an upload is only host-tested so far. The three uploads per board from the acceptance list were not done.
- **Not tested, operator decision 2026-12-25:** Android (no device); older versions may close the window after the check
  succeeds. Also open: a wrong password, and a home network that comes back.

### Wave 2: note on E22 modules, documentation only

- Wiki and setup page: the TX power setting is the drive of the radio chip, not the power at the antenna. Owners of an M33S
  should set 9 dBm themselves. The figure comes from
  [Meshtastic users](https://github.com/meshtastic/firmware/discussions/3948) for the 900 MHz version, not from the
  manufacturer, and is marked as such.
- No limit, no new setting. The hint on the setup page appears on E22 builds only.
- **Result 2026-12-25:** `LORA_MODULE_PA_HINT` in the `configuration.h` of the six E22 boards, text in `web_page_setup.cpp`, test
  `tools/tests/test_e22_power_hint.py`. Not seen on a device: there is no E22 on the bench.

### Wave 3: gateway over the phone, firmware side

**Design: the phone is a plain relay for UDP datagrams.** The node keeps everything it does today: it builds the frames,
registers, sends the KEEP and watches the server. It hands each finished datagram to the phone over Bluetooth, the phone sends
it to the address the node names, and carries the answers back. The server sees an ordinary gateway behind a router.
Assumption to confirm in step 3a against the server source: no server change needed, also when the phone changes its network.

- **3a, interface:** `docs/phone-gateway-api.md`, reviewed by the advisor before code. Two new frame types, numbers checked
  against `phone_frame.h` and the app source. A datagram up to 291 bytes is split, because a Bluetooth packet carries at most 244. The app
  says in its hello that it can relay; without that the node sends it nothing, so today's app keeps working.
- **3b, shared core and ESP32:** a third way next to WiFi and Ethernet behind `UdpDrainPort`, and `handleUdpFrame()` for the way
  back. One helper "is there a way to the server" replaces the scattered checks for an IP address, only where the server is meant.
- **3c, nRF52 without Ethernet:** T114, T-Echo and FakeTec compile the gateway path for the first time. RAK4631 gets it if it
  fits.
- **3d, Markdown for the app maintainer:** what the app has to build, frame by frame, with byte examples, behaviour in the
  background, and the Python relay below as a working reference.
- Setting `--gwphone on|off`, own key, **default off**. An own network with a living server always goes first; it counts as dead after 3 min of silence.
- Security: only after the login of the phone with a Bluetooth code; with code 0 the switch is refused with a message. Frames
  from the phone pass the same checks as from the server, with a rate limit. The node names the destination, never the phone.
- Phone away: the node stops announcing itself as a gateway after 65 s of server silence, as today. Texts are held where the
  board has the hold buffer.
- **Tested without the app:** a Python relay on the Mac plays the phone (`tools/bench/`), real traffic to server TT, group 9999
  and direct messages between own nodes only.
- **Accepted when:** Heltec V3 with WiFi off and RAK4631 without network cable each carry a DM both ways; phone away for 5 minutes and back; split
  frames, lost halves and foreign bytes do no harm; `--gwphone off` behaves byte for byte as before.
- **Not provable here:** behaviour of the real app, above all whether iOS keeps the relay alive in the background. T114, T-Echo
  and FakeTec are not on the bench and are marked "not tested on hardware".

**Result, 2026-12-25.** Code in `src/phone_gw_core.h` and `src/phone_gw.{h,cpp}`, contract in `docs/phone-gateway-api.md`, text for the app
maintainer in `docs/phone-gateway-app.md`, relay in `tools/bench/phone_gw_relay.py`.

- **Boards:** all ESP32 boards, T114, T-Echo, FakeTec. **Left out on the RAK4631:** 95.4 % flash with it, the limit is 95 %.
- **Heltec V3 (DK5EN-1), WiFi off, Python relay, server TT:** group text and direct messages arrived in both directions, no restart.
- **T-Beam (DK5EN-92), ordinary WiFi gateway:** KEEP, BEAT and texts both ways as before.
- **Two independent reviews**, all blocking findings fixed. The second one found that the loop call was missing on the boards without
  Ethernet; `tools/tests/test_phone_gw_nrf52_wiring.py` holds that now.
- **Registration state:** not taken over the relay (operator).
- **Not tested:** the real app, iOS in the background, T114, T-Echo and FakeTec on a device, the way back from the relay to WiFi on a
  device (host test only), phone away for 5 minutes on a device.
- **Known limit:** a replayed text is lost for the server when Bluetooth drops twice in a row while it is on its way.

### Wave 4: state of the own message on the OLED

- After sending a text: recipient, text, state. DMs up to ACK, failed or held; groups end at "heard".
- One page for all u8g2 OLED boards, drawn from the main loop only. It never wakes a dark display. Not for replies of remote
  management, pings or automatic texts.
- **Not on the RAK4631** (operator 2026-12-25: it has no display as sold). One capability define in the variant, no board name in
  shared code. The existing support for the plug-in OLED module stays.
- **Accepted when:** Heltec V3 and T-Beam: DM to DK5EN-90 shows sent, heard, ACK; DM to an own call that is switched off
  shows no ACK; `--display off` stays dark.

**Result, 2026-12-25.** `src/tx_status_page.{h,cpp}`, switch `HAS_TX_STATUS_PAGE`, off on the RAK4631. Heltec V3: sent, ACK, main page
again after 8 s; a dark display stays dark. A message or ping that arrives before the ACK replaces the page. Not run: a DM to a
switched-off call on a device.

### Wave 5: notification per kind

- One switch each for DM, group and alarm, and a choice of melody, as an extension of `--beep`. Defaults keep today's
  behaviour; melody 0 is today's tone. Melodies are our own. The LED is an output for all kinds, as today.
- **No alarm by message text (EMC, SOS):** any station could trigger it. The emergency group covers the need.
- Not for the T-Deck family, which has its own sound settings.
- **Accepted when:** Heltec V3 with an LED on a free pin, each kind on and off; old settings behave as before. Melody on a
  T114 by a tester.

**Result, 2026-12-25.** `--beep dm|group|alarm on|off` and a melody per kind, also on the web page. While the alarm is on, a DM uses the
alarm melody. The settings are not in the JSON export. Commands checked on Heltec V3 and T-Beam, the sound itself was not.

## Files and owners

| Wave | Writer               | Exclusive files                                                                                                                                                                                                           |
| ---- | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 0    | orchestrator         | none, measurements only                                                                                                                                                                                                   |
| 1    | implementer (Sonnet) | `src/safeboot/main.cpp`, new `src/safeboot/wifi_join_gate.h`, `test/test_safeboot_join`                                                                                                                                   |
| 2    | orchestrator         | wiki page, hint on the setup page                                                                                                                                                                                         |
| 3a   | orchestrator         | `docs/phone-gateway-api.md`                                                                                                                                                                                               |
| 3b   | implementer (Sonnet) | new `src/phone_gw.{h,cpp}`, `src/phone_frame.h`, `src/phone_commands.cpp`, `src/udp_drain.{h,cpp}`, `src/gw_link_status.*`, `test/test_phone_gw`, `tools/bench/phone_gw_relay.py`                                         |
| 3c   | implementer (Sonnet) | `src/nrf52/gateway_service_nrf52.cpp`, `src/nrf52/udp_frame_platform_nrf52.cpp`                                                                                                                                           |
| 3d   | orchestrator         | `docs/phone-gateway-app.md`                                                                                                                                                                                               |
| 4    | implementer (Sonnet) | new `src/tx_status_page.{h,cpp}`, `src/own_msg_status.{h,cpp}`, `test/test_tx_status_page`                                                                                                                                |
| 5    | implementer (Sonnet) | `src/beep_core.h`, `src/beep.{h,cpp}`, `src/commands/cmd_display.cpp`, `test/test_beep_core`, `test/test_beep_dispatch`                                                                                                   |
| all  | orchestrator         | `loop_functions.cpp`, `esp32_main.cpp`, `nrf52_main.cpp`, `lora_functions.cpp`, settings schema and JSON, web pages, `cmd_help.cpp`, `rm_*.cpp`, `platformio.ini`, golden files and settings tests, Safeboot images, docs |

Writers deliver changes to shared files as a listed patch. Rework goes to a fresh writer at high effort.

## Budgets

- RAK4631 never above 95 %. T-Beam SX1262/SX1268: at least 6 KB stay free in the update area after wave 5.
- **Result 2026-12-25:** the three features need 21 KB of the update area on the T-Beam SX1262, 13 KB more than was free. Leaving unused
  parts of the ESP-IDF libraries out (`src/esp32/idf_override/idf_unused.c`) gave 44 KB back: SX1262 31 KB free, SX1268 30, T-Beam 47,
  E22_XML 52. Static RAM is about 6 KB lower. A panic still prints its backtrace and restarts the node (Heltec V3).
- Static RAM: at most 512 bytes per board for waves 1, 4 and 5 together. Wave 3 allocates its buffers on first use only.
- What does not fit is left out on that board and named.

## Risks

- **Wave 1** changes the last way into a node with a broken application. DK5EN-1 and DK5EN-92 get it by cable first.
- **Wave 3** is the largest. The app maintainer may not build the other half; the operator accepted this on 2026-12-25. The gateway
  path is touched on every board, so the ordinary WiFi and Ethernet gateway is part of its acceptance.
- **Settings:** new keys, `FLASH_STRUCT_VERSION` stays, an older firmware ignores them.
- **Bench:** the T-Beam has to be on USB for wave 1. DK5EN-91 runs a log for days and is not touched.
- **Bench rules:** server TT only, 2 dBm, group 9999 or direct messages between own nodes.
