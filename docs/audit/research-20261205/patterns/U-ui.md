# Topic U (display and user interface): failure patterns

Row ids are not unique in the row file (TD-13, TD-15, TD-35, UP-03, AU-26 repeat across gatherers); evidence cites the id plus the gatherer where it matters.

## Part 1: patterns

### U-01 Display driver, constructor, init order or board config wrong per board
- Home: NEW SECTION "Display, UI and Operator Feedback" (place after §26)
- Status: new (the checklist mentions board-specific peripherals and negative `#if` chains only in general terms)
- Rows: 15 | Yield: high
- Evidence:
  - up#52: T-Beam falls into the `#else` that builds an SH1106 driver for an SSD1306 panel
  - up#433: BOARD_TBEAM_V3 `u8g2_1`/`u8g2_2` assignment swapped versus all other boards
  - DISP-01: probe contract 2 = SSD1306 on ESP32 but 1 on nRF52, early returns tuned to the inversion
  - up#487: `initDisplay()` before flash read leaves some Heltec V3 clones dark
  - up#168: chip auto-detect reads undocumented status bits, wrong driver on clones
  - lvgl-dead-lv-conf: `lv_conf.h` under `src/` never compiled, analysis read the wrong config
- Draft:
  - **Display driver and constructor chosen by a shared `#if`/`#elif` chain or a probe:** two boards with different panels (SSD1306 vs SH1106, different resolution, SW vs HW I2C) share one branch, or the two driver objects are assigned crosswise, or an empirical chip probe returns a plausible type when no panel is attached (up#52, up#433, up#227, up#329, up#406, DISP-01, DISP-01-TBEAM1W with the comment "SH1106 aber stimmt 1 wirklich?", up#168). Symptoms are two columns of random pixels at the edge (up#52, up#831) or a dark panel. *Check:* for every board list driver class, panel size, bus (SW/HW I2C, SPI), reset pin and address in one table and compare it with the `#if` chain; reject any board whose entry carries a doubt comment; the probe must report "none" when I2C fails and must use the same return convention on every platform (add a twin test as for the country tables).
  - **Init order and library capability flags:** the display is initialised before the settings it depends on are loaded (up#487), a constructor variant is slow or silent on the target core (SW-I2C OLED update 570 ms on T-Beam Supreme, up#394, TM-52), or the library class needs a build flag that arduino-esp32 never defines, so `_2ND_HW_I2C` sends nothing (U8g2 workflow row, fix `-D U8X8_HAVE_2ND_HW_I2C=1`). *Check:* read setup order top to bottom and list every `initDisplay`/`begin` against the settings it reads; for each second-bus display confirm the capability macro in the variant and time one full frame push on the bench.
  - **Configuration file that is not the one compiled:** a second `lv_conf.h`, `platformio.ini` section or variant header exists but the include path resolves to another one (lvgl-dead-lv-conf), or an env never builds so its display glue rots (T5-01, `-Werror` blockers with no hardware). *Check:* read the include path from the resolved project config (`pio project config`), not from the file tree; delete or mark dead copies.
- Grep: `U8G2_SSD1306|U8G2_SH1106|U8X8_HAVE_2ND_HW_I2C|initDisplay\(|esp32_isSSD1306`
- Flags/tools: `pio project config` include path check; host twin test for probe return contract.

### U-02 UI toolkit contract: thread, blocking callback, task priority, buffer placement
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new (the checklist covers SPI sharing and display-from-ISR in §7/B.1, not toolkit rules)
- Rows: 13 | Yield: high
- Evidence:
  - lvgl-blocking-callbacks: `tft.init()` (400-450 ms of `delay()`) in `read_cb` freezes UI 0.5 s
  - lvgl-cw-freeze: missing sound file falls back to a synchronous 1100 ms tone on the UI task
  - lvgl-audio-priority: audio task at priority 50 clamps to 24 against loop task at 1, UI starved
  - TM-15: 2 s busy-wait per boot message, 16 s boot; fix 100 ms UI pump
  - lvgl-one-task: LVGL 8.3 has no locking, every `lv_*` call must run on one task
  - lvgl-assert-silent: `LV_USE_LOG 0` plus `while(1)` assert handler makes an assert a silent hang
- Draft:
  - **Blocking or re-entrant work inside a UI-toolkit callback or on the UI task:** timers and read callbacks are non-preemptive, so a `delay()`, SD read, panel re-init, synchronous tone or I/O fallback in `read_cb`, an event callback or the loop task freezes input and redraw for its duration (lvgl-blocking-callbacks, lvgl-cw-freeze, TM-15, TM-52, up#1131, P1: 36 ms non-DMA flush holding the SPI semaphore shared with SD and radio). A re-entrant `lv_task_handler()` is a silent no-op. *Check:* for each callback registered with the toolkit list every call that can wait (delay, SD, I2C, TLS, semaphore take); move it to a worker and hand the result back by flag; measure the loop gap per UI action.
  - **One owner task for the toolkit; priorities against the UI task:** a second task touching `lv_*` without a mutex around all calls including the timer handler corrupts the object tree (lvgl-one-task); a helper task at a priority above the UI task starves it for the whole job, and priorities above `configMAX_PRIORITIES-1` clamp silently (lvgl-audio-priority, CDC-01: HWCDC print stalls only with the cable pulled). *Check:* grep every `lv_` call site for its task; list task priorities in one table and confirm the clamp.
  - **Silent toolkit failure modes and buffer placement:** assert handler as `while(1)` with logging compiled out turns a NULL callback into a hang (lvgl-assert-silent); the flush buffer given in bytes where pixels are expected (G07, about 150 KB overflow in partial mode); a DMA buffer in PSRAM gets a hidden bounce copy; widgets grow unbounded while the model is capped (lvgl-draw-buffer). *Check:* put the UI task on the watchdog in panic mode, enable the toolkit log in debug builds, and check every buffer length unit at the call site.
- Grep: `lv_task_handler|lv_timer_handler|lv_tick_inc|xTaskCreate.*[Aa]udio|LV_USE_LOG|LV_ASSERT_HANDLER`
- Flags/tools: TWDT panic on the UI task; loop-gap marker in logs.

### U-03 Missing invalidation, stale widget or placeholder never cleared
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - tdeck-handover (row "LVGL widgets"): switching to partial refresh made incoming messages and map invisible
  - lvgl-full-refresh-masks: `full_refresh=1` masks missing invalidations; `tft_on()` invalidates nothing
  - TD-24: "No messages" hint stays above the first bubble of a conversation created by a received message
  - PING-HOLD-02: message page not redrawn after a ping frame expires
  - up#407: Heltec V3 node list shows next node's data appended (missing clear, inferred)
- Draft:
  - **Redraw contract relied on whole-screen repaint:** the GUI works only because the whole screen is repainted several times per second; the first partial refresh, wake from sleep, tab switch or a held frame expiring exposes every widget that never announced its dirty area (partial-refresh row, lvgl-full-refresh-masks, tft_on wake, PING-HOLD-02, up#407). Label `set_text` does not diff, and an invalidation raised during rendering is dropped silently (LVGL invalidation row). *Check:* run the UI with partial refresh and compare the shadow buffer after each state change (new message, wake, tab switch, hold expiry); every state change must end in an explicit invalidate or page redraw; do not "fix" a missing invalidate by setting `full_refresh=1`.
  - **Empty-state placeholder or temporary frame not removed on the first real item:** a "No messages" hint, a boot logo shrink or a status page is cleared on one code path only (TD-24 in three rows, boot-logo restore on `msg_tabs_clear_all` and the empty branch). *Check:* for every placeholder, list all paths that add the first item (receive, send, restore from storage) and assert the placeholder is gone after each.
- Flags/tools: shadow-buffer comparison (see U-16).

### U-04 Input event state machines: edge versus level, animation re-entrancy, key repeat, long press, focus
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - TD-13: trackball push button fed through level branch, pulse on press and release, two clicks
  - TD-12: second touch during `LV_ANIM_ON` scroll kills the animation, screen frozen half-way
  - TD-10: keyboard MCU gives one char per matrix transition, no release event, held key types once
  - kbd-F5: touch moves focus mid-hold, held key keeps typing into the touched object
  - TD-14: tab bar bubbles VALUE_CHANGED to tabview so callback and map rebuild run twice
  - up#1241: Enter does not submit login (not a form element)
- Draft:
  - **One physical action delivered as two events, or one event handled twice:** a button read through the same level-compare branch as a direction axis emits PRESSED and RELEASED pulses (TD-13); a bubbled child event reaches the parent callback twice (TD-14, 470-750 ms rebuild each); a second touch during an animated tab switch focuses another widget and the scroll replacement computes zero (TD-12, 3f6a35d5, `LV_DIR_NONE`). *Check:* for every input device list which edge generates the event; for every handler registered on a container ask whether a child can bubble the same code; make state-changing UI calls with animation off unless the animation path is host-tested; add a dedupe guard to expensive rebuilds.
  - **Key repeat and hold state machines:** hardware that reports no release or no repeat (TD-10, kbd_repeat.h with invalid raw frames: more than 3 bits, all-zero, all-0xFF, bit 7) needs an explicit state machine; a held key must be bound to the object focused at arm time and end when focus changes (kbd-F5); a touch or key controller initialised once without retry disables input for the session (TM-33a: `touch.begin(Wire)` single attempt). *Check:* model arm, repeat, release, focus change and invalid frame as a pure header with tests; list every init that can fail once and confirm a retry or an error indicator.
  - **Web input that bypasses native form semantics:** a login field and button in a `div` without `<form>` ignores Enter, and an unclosed `</button` hid the problem (up#1241, up#1245). *Check:* every submit control sits in a real form with a submit button; test Enter and click in two engines.
- Grep: `LV_ANIM_ON|lv_tabview_set_act|LV_EVENT_VALUE_CHANGED|mouse_read|keypad_read`
- Flags/tools: host unit test of the pure state machine with raw-frame fixtures.

### U-05 UI shows the stored or intended value where the effective value differs
- Home: §26.1 Persist vs. Apply
- Status: extends (§26.1 covers write-without-apply; it lacks the read side: the display shows a value that is not what runs)
- Rows: 22 | Yield: high
- Evidence:
  - #690/TM-33c: SET>WIFI switch bound to stored intent `node_wifion`, shows OFF while connected
  - NET-01: setup boxes prefilled with effective IP values while buttons write stored `node_own*`
  - WEB-01: info page prints the NTP override, not the server in use
  - RAK-NETMODE-01: `--info` shows stored `node_netmode`, which nothing sets on nRF52
  - up#835: web shows TX power 8 while setting stores 12
  - GWNET-F1: `in use: hamnet` while the server row takes the Internet path
  - bug-static-ip row: GUI reads rendered pages, not `/getparam/`, so GUI and API disagree unseen
- Draft:
  - **Display binds to the wrong state variable:** each readout needs a defined source: stored setting, effective value after fallback, or live state. Violations: a switch showing the stored intent while the live link differs (#690, TM-33c), a prefilled box showing effective values while the button writes the stored one (NET-01), an info row printing the override instead of the value used (WEB-01, GWNET-F1, up#1258 server status OFF on web but ON on console, up#1270 USB shown permanently), `--info` printing a field no code sets on this platform (RAK-NETMODE-01) or a dead factor (`factor 0.0000`, BATT-INFO-LINE), battery "0.000V (100%)" without a battery (WEB-01/02), clamped values shown unclamped (up#835). *Check:* for every readout name the variable, say whether it is stored, effective or live, and trace who writes it; compare console `--info`, web page, REST getparam and BLE for the same key and require one helper (RAK-NETMODE-01, getEffectiveNtpServer). A "not fitted" or "no value" state needs its own representation, never 0 or off (LED-08/09/10, app BLE handoff row).
  - **Two implementations of one readout:** the console sweep used a different range and bypassed the busy check that the web scan applies (SPECTRUM-CONSOLE-01); the web GUI reads rendered pages while the API reads the settings (bug-static-ip row, CS-04). *Check:* every command reachable from two surfaces calls one function; add a lint or source pin that rejects a second hard-coded branch.
- Grep: `node_netmode|getEffective|inputValue|node_wifion`

### U-06 Local state change not pushed to the app or web page; stale view after the change
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 15 | Yield: medium
- Evidence:
  - up#138 family: settings changed locally are not pushed to BLE app (four reports, from pattern note)
  - TD-ICON/f515aaa1-icon: BLE icon stays white after phone disconnect, no live link state
  - BLE-IOS-HELTEC-01: iOS app lists node under stale callsign from cached GAP name
  - AU-26: web card shows old tag "Installing v4.40a.11.06" while installing .11.08
  - AUUX-F2: stale remembered Install click overlays "Install failed" on a freshly staged image
  - SPEC-AUTO-JS (10850593): button shows "Stop" after series end until slow reload
- Draft:
  - **State changed on the device but no event reaches the viewer:** a local button, console command or link loss changes a setting, but the app or page is told nothing, or the icon has no live-state input (TD-ICON, TD-34, TD-32: BLE off from phone undoable on Pro without UI toggle, up#1277 BLE icon grey unless connected). Caching clients keep the old identity (BLE-IOS-HELTEC-01). *Check:* for every settable state list the writers (button, console, web, REST, remote) and the notifiers (BLE status, SSE, header icon); each writer must trigger the same notifier; icons derive from live state and are touched only on change.
  - **Page-side remembered state outlives the object it described:** a card keeps the old tag, a remembered click applies to another tag, a progress bar hangs at 95% when the node returns on firmware without the status endpoint, a series-end flag is not reset, open cards collapse on every reload (AU-26, AUUX-F1, AUUX-F2, SPEC-AUTO-JS, WEB-CARD-01, up#1349). *Check:* each client-side flag is keyed by the object it refers to (tag, request id) and cleared on completion, failure and reload; re-read server state at click time; test the "node came back with older firmware" case.
- Flags/tools: jsdom or Playwright test with stubbed XHR for each state transition.

### U-07 Failure not surfaced: input cleared or action confirmed although the operation failed
- Home: §26.2 Stub and No-Op Handlers That Report Success
- Status: extends (§26.2 covers handlers that report success; it lacks the UI side: field cleared, tab switched, sound played on refusal)
- Rows: 12 | Yield: high
- Evidence:
  - BP-09: T-Deck cleared input and switched tab on refusal; web JS cleared fields without reading response
  - 217 / up#1144 / WEB-GROUP-217: ok handler wipes group number, next message goes to `*` as broadcast
  - BP-H1: tab switch suppressed so the QRT acknowledgement lands where the operator is not looking
  - up#838: same text sent twice is not sent the second time (dedup applied to user input)
  - ADC-01: unset GPIO 99 silently substituted, `analogReadRaw(99)` every 2 ms
  - TD-21-REPLY: reply from a callsign or group tab goes to `*`
- Draft:
  - **UI clears input or confirms on a path that did not check the result:** `sendMessage` returned void, so the caller could not react and cleared the field; the web handler cleared the destination after every send, including a numeric group, so the next message became a broadcast (BP-09, 217, up#1144, TD-21-REPLY). Counter-case: suppressing the visible reaction hides the refusal (BP-H1), and dedup meant for relays is applied to what the user typed (up#838). Silent substitution of an invalid pin or config is the same class (ADC-01, TRK-01 no warning at enable that a 10 s beacon cadence closes a cell). *Check:* every send/apply function returns a typed result; the UI clears input only on `ok`, shows the refusal text where the operator looks, and never resets a destination that the user did not type; add a stubbed-XHR test for refuse and for success.
- Grep: `sendMessage\(|\.value\s*=\s*['"]['"]|getElementById\('sendcall'\)`

### U-08 Web form range, wiring or comparison differs from the firmware setter
- Home: §22.2 REST API Input Validation
- Status: extends (§22.2 validates server side; it lacks the client/server contract: field limits, command strings the parser accepts, read-back comparison)
- Rows: 9 | Yield: medium
- Evidence:
  - up#1153 / producer-match-lint: web Voltage switch sent bare `--volt` for 2.5 months, parser wanted `volt on|off`
  - up#1201: `maxlength="3"` made -0.5 and the prefilled -0.50 impossible to enter
  - up#1281 1.3: lat/lon read-back compared float with parsed value, "Value could not be set" almost always
  - up#1149: `strcmp` of typed against normalised callsign gave a false failure
  - up#1115 6.4 WEB-04: sendpos from web setup switched `--nomsgall` (copy-paste of block above)
- Draft:
  - **Client emits what the parser does not accept, or the limits disagree:** every command string a web or app producer builds must hit a parser rung compiled on every board where the producer exists (producer-match-lint, up#1153); input `maxlength`/`min`/`max` must cover everything the setter accepts, including sign and decimals (up#1201); a button copy-pasted from its neighbour keeps the neighbour's action (WEB-04). *Check:* generate the list of producer strings from the page source and run each through the real command parser in a host test; compare every field's HTML limits with the setter's range.
  - **False "could not be set" after a successful write:** the read-back compares different representations (float vs double, typed vs normalised, lowercase vs stored form, hostname vs resolved IP) (up#1281, up#1149, up#637 small-display, up#1157 boot line empty for a hostname). *Check:* compare in the type and form the setter stores; test with the boundary and the unnormalised input.
- Grep: `maxlength=|webSetup_setParam|--volt|--proz`
- Flags/tools: `test/golden/producer_match_lint.py` style lint.

### U-09 Status indicator whose meaning blurs (queued, sent, heard, acknowledged, installed)
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - ackticks-C: client ack matcher strips SSIDs and ignores the addressee, overheard ack marks our DM delivered
  - ackticks-2: received branch prints the check too, foreign relayed frames show a tick
  - TD-11 (two rows): T-Deck bubble has no delivery indicator; `msg_id` low 10 bits repeat after about 1000 own messages
  - QRT-F11: back-pressure "QUIET" shown at 19/20 queued because the state moves only on own typed messages
  - M3: ack for a retry references a `msg_id` the app never saw, DM stays unconfirmed forever
  - c4689942: button labelled Install although it only downloads and stages
- Draft:
  - **One glyph for several protocol states:** a tick, a "QUIET" label or an "Install" button stands for an event the firmware did not observe: ack matching without checking addressee or SSID (ackticks-C, ackticks-2), custody acknowledgement shown as delivery (M3, rm-protocol-4 with no timeout and no state for no answer), a counter named "blocked" that increments on every 2 s tick (DM3-F7), "ready again" text that is false below the release level (QRT-M1), back-pressure state that reflects only own traffic (QRT-F11), an Install button that downloads (c4689942), "Safeboot" or "no MeshCom reply" for a port that kept the tail of an earlier session (WF-03, WF-05 f56b1f80, flasher F1). *Check:* write the state list (queued, on air, heard by a relay, acknowledged by the addressee, applied) and map each to exactly one glyph; each transition is driven by an event that identifies message id and peer; an unknown or timed-out state has its own display; ids that wrap (10 bits, TD-11) are scoped by peer.
  - **A command sent before the previous answer arrived:** several reads fired on a fixed lock without waiting, so later answers over several hops are lost (RM-Q-01, 13b714ee). *Check:* a request state machine per control with a timeout and a "no answer" state.
- Flags/tools: golden-string host test for the status selector (au_ui_state.h style).

### U-10 Shared ring consumed or polluted by another reader or by unrelated traffic
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - WEB-MSG-190 / up#1135 4: page reads only the window between phone and write cursor, empty within 100 ms with an app connected
  - WEB-06 / 196: gateway `{CET}` time beacon rendered as broadcast, turned tabs green on every beacon
  - FH-histclear: every update check clears web message history because it reads the phone ring
  - up#1169: rx-log page printed the oldest line last and empty slots first
- Draft:
  - **The web and display views share a ring with the phone drain and with system frames:** the page reads the cursor window that the connected app empties (WEB-MSG-190, up#1135 4), a consumer that reads the phone ring destroys the web history (FH-histclear), and non-message frames (`{CET}`, notices) rotate the ring and light unread badges or push the own message's status out (WEB-06, 196, QRT-F11). *Check:* list every reader and writer of each ring and its cursor; each consumer needs its own cursor or a read-only scan oldest first; system frames get a type filter before display; test a ring with the app connected and with wrap (up#1169 order and empty slots).

### U-11 Setting applied on one display family or one UI surface only
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - #690 / TM-33b: `--display off` drove only the U8g2 path, T-Deck backlight never touched
  - #1182 / up#1186: Tracker TFT backlight re-lit by every `displayTFT()` regardless of `bDisplayIsOff`
  - #1314 msgwake: round 1 OLED blink, e-paper double refresh, Wireless Paper first click; round 2 more sibling paths; T-Deck wake site needed its own gate
  - TDECK-VOLT-01 / up#1312: `bDisplayVolt` read only on OLED/TFT paths, T-Deck header ignores `--volt`
  - up#1321: T114 with display off and msgwake off still lights on ping/pong
  - R1-display: a display change must name each family it touches and does not
- Draft:
  - **A guard or option implemented at one display site, with sibling families bypassing it:** MeshCom has OLED (u8g2), e-paper (GFX), T114 TFT and LVGL boards (T-Deck, Pro, T5), each with its own draw and wake sites. A display-off, backlight, message-wake, voltage-label or contrast option is wired into the first family and the rest ignore it (#690, TM-33b, #1182, #1314, up#1321, TD-16 `tft_on()` testing `node_keyboardlock` and setting backlight 150 each wake, TDECK-VOLT-01, T5_EPAPER and T-Deck Pro bypass msgwake, themeNightSync lag with auto backlight off). *Check:* list every draw and wake entry point per family (grep each `sendDisplay*`, `tft_on`, `displayTFT` overload) and mark which consult the option; the option lives in one shared helper (batt_label.h, page_ring.h) used by all, with a source pin on each site; a review states which families it touches and which it does not (REVIEW R3 render rule).
  - **Wake and sleep leave display state undefined:** early return when a hold or option is set lets the clear step skip so the last image stays (962-display), `--display off` persisted and stayed off after wake, wake path invalidates nothing (see U-03), backlight depends on a flag that has no relation (TD-16). *Check:* walk sleep, wake, display-off and hold in a state table per board; test that each exit re-draws and re-lights from stored settings.
- Grep: `bDisplayIsOff|bDisplayVolt|tft_on\(|tft_off\(|bDispStoreOnly|msgwake`

### U-12 Hidden persisted state silently disables input; device looks dead
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - TD-keylock / TD-19 / TD-16b: persisted keyboard lock (SYM+K) disabled touch, keys and wake, looked like crashes; no clear command
  - workflow-notes row: web `/config` export lacks the flag, so backup comparison cannot see it
  - HL-01/HL-02: `node_wifion` assigned only in the GUI handler, `--setssid`/`--setpwd` not enough
- Draft:
  - **A flag that gates input or a subsystem is persisted, has no on-screen indicator, no reset command and is missing from the export:** the operator sees a dead panel (TD-keylock, TD-19, TD-16b, 30 s panel timeout read as a crash); a network enable flag set only in one GUI handler leaves the console path inert (HL-01/02, `startNetwork()` refuses silently). *Check:* for each persisted bool that gates input list its indicator, its clear command, its presence in the config export and in `--info`; reject a flag whose only writer is a widget handler.

### U-13 Truncation, charset and font coverage: byte versus glyph, fold per display family
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - CHARS-01 (several rows): Polish and other letters dropped; T-Deck fonts ASCII only; each display family handled the same bytes differently
  - CHARS-01-12pt / e3d916e8: 12pt pages 0x20..0x7E silently drop the degree sign, GFX skips out-of-range bytes
  - CHARS-01-cp437: `text_fold` assumes `setCp437(true)`, otherwise 0xB0..0xFF shift by one
  - L-02: `mc_font_latin_12.c` generated with `--lcd` while `LV_USE_FONT_SUBPX 0`, every glyph U+00A0-U+017F draws a gap
  - up#1178: `decodeURIComponent` throws on a bare `%` ("100% sicher"), message panel stalled
  - up#358: about 48 emoji from the web UI cause continuous reboots (cause not stated)
- Draft:
  - **Text converted per display family with different rules, or drawn with a font that lacks the glyph:** received text is arbitrary UTF-8; each family folds it differently (utf8ascii in three copies, OLED mixing `drawStr` and `drawUTF8` with byte-wise wrap that splits multibyte characters, GFX fonts that skip out-of-range bytes, built-in Montserrat with no glyph above 0x7F that draws boxes with logging off) (CHARS-01, CHARS-01-fold, CHARS-01-12pt, up#1249 1.1-1.5, lvgl-utf8-fonts, 6eda5f8a). *Check:* one fold module on every draw path, bounded output, invalid or cut sequences replaced once per maximal subpart, ZWJ, combining marks, variation selectors and bidi isolates (U+2066..2069) absorbed, per-font conversion (degree sign to "degC" on a 12pt page), glyph table sorted for binary search; test exhaustively on host.
  - **Generated font and library flags that make glyphs blank:** a sub-pixel font under a config without sub-pixel support renders every glyph as a gap (L-02, CHARS-01 T-Deck Latin fonts, pytest forbids sub-pixel fonts), and a library call assumed `setCp437(true)` (CHARS-01-cp437). *Check:* a lint comparing font build flags with the `lv_conf` option; a render test per claimed language (PL, DE, FR, ES, PT).
  - **Counts in bytes versus characters, and cuts through a character:** the web counter counted characters not bytes (WEB-CHARCOUNT-1173); a body ending in `{2026` is hidden as an ACK marker (CHARS-01-tradeoff, accepted); an emoji-heavy send reboots the node (up#358); URL decoding of a bare `%` throws (up#1178). *Check:* every limit is in bytes on the wire and the UI counter uses the same unit; test emoji, bare `%`, `{NNN` suffixes and a cut at each multibyte boundary.
- Grep: `utf8ascii|text_fold|drawUTF8|setCp437|LV_USE_FONT_SUBPX|decodeURIComponent`
- Flags/tools: exhaustive host test of the fold table; font-flag lint.

### U-14 Layout, size and rendering assumptions: clamped or cut content, platform-dependent web rendering
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 27 | Yield: medium
- Evidence:
  - TD-27 / TD-28 / TD-29 / TD-33: callsign column too narrow, one-line field 30 px high scrolls vertically, GPS page font cut off, Path column cut off
  - map_ta 256 vs visible 172 px: tab area smaller than the tile, zoom looked like wandering
  - rm-status-reply: reply limited to 63 chars, worst case 56, only some keys fit
  - WEB-NAV-01 / up#1286: shown scrollbar eats up to 15 of 42-60 px; hidden scrollbar made buttons 60 px vs 45 px
  - WEB-NBR-SCROLL-01 / 2e295b9e: WebKit 0.1-0.5 px wider table draws a scroll bar; first workaround failed
  - CR-06: removed `word-break` widens a table past a 360 px viewport; jsdom cannot see layout
  - SPECTRUM-AUTOSCALE-01: fixed -11..-139 dBm axis leaves a noise floor in 3 to 4 of 33 rows
- Draft:
  - **Fixed geometry assumed for variable content:** a column, field, tile, axis range or reply buffer is sized for the typical value; the longest callsign with SSID wraps (TD-27), a text area clips the line height (TD-28), a viewport is smaller than the map tile (map_ta, UP-03 note), a plot axis covers the whole range so real data fills 10 percent (SPECTRUM-AUTOSCALE-01), a one-line status string has a hard length so fields are dropped (rm-status-reply, up#637 font too big after update). *Check:* feed the longest and shortest realistic values (callsign-SSID of 9+ characters, 3-digit group, negative decimals, no sensor) and the smallest panel of every board family; compute widths in the code that draws, not by eye; autoscale axes to measured data.
  - **Web layout that depends on the browser, OS or scrollbar mode:** a visible vs overlay scrollbar changes available width (WEB-NAV-01, up#1286, WEB-NBR-SCROLL-01, WEB-NAV-03/04: an `img` icon sized by an svg-only rule grew to 54 px, WEB-GRID-01), text clipped by height caps (up#1208 2.4), and unit tests that cannot see layout (CR-06, jsdom). REVIEW R3 requires an empty cache in two engines, with classic scrollbars, and on a board with few sockets (up#1285, R3-webbrowsers: nRF52 Ethernet rejects parallel asset requests). *Check:* open the page in Chromium and WebKit with always-visible scrollbars; measure with `scrollWidth` instead of guessing; test a narrow viewport.
- Flags/tools: Playwright in Chromium and WebKit; screenshot comparison per board family.

### U-15 Units, sign, hemisphere and coordinate geometry shown wrong
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 11 | Yield: medium
- Evidence:
  - 4c905ea0/TD-15: hemisphere letters swapped (lat tested 'W', lon tested 'S'), southern and western stations drawn mirrored
  - UP-03 (three rows): map x scaled by 320, y by 256 with 1.25x zoom, markers wrong at every zoom
  - up#1206: LAT/LON shown as `4816.82N` (NMEA ddmm) instead of decimal degrees
  - up#1318: mA and mW values labelled A and W, stray `<` in the vBUS label
  - up#1286 (pong id): pong ID went on air with a minus sign
  - RF-09: Poland `track_freq 434.855f` placed in the nRF52 Hz column
- Draft:
  - **Unit, sign or hemisphere lost between the model and the glyph:** a magnitude plus a hemisphere char is tested against the wrong letter (TD-15 in two rows, up#1279 note), NMEA ddmm is printed as degrees (up#1206), a milliampere value gets the ampere label (up#1318), an unsigned id prints as signed (pong id) and a table keyed in MHz holds Hz (RF-09); marker projection uses unrelated magic scale constants for each axis (UP-03). *Check:* for each displayed number write unit, sign convention and range next to the format string; test the four hemispheres with the exact boundary (0, 180), a fixed north and a southern station on the map, and compare against a reference render; scale both axes from one viewport struct.
- Grep: `'[NSEW]'|%u.*id|vBUS|mA|mW`

### U-16 Display test instruments that pass on a dead device
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - T-Deck `--screencrc` row: `tft.readRect` returns a constant (MISO not driven), readback evidence void
  - test_screen_shadow: shadow of flushed buffers must clip overhang and ignore NULL areas
  - L-01: CHARS-01 reported "done" several times while T-Deck, E290 and serial paths were still broken
  - R3-render: "looks good on the T-Deck" covers the T-Deck only
  - TD-20: "lost" trackball steps were harness-clamped steps
  - lvgl-instrument-misleads: `MEM_MONITOR` dead code, `PERF_MONITOR` ignores partial repaints
- Draft:
  - **Instrument cannot observe the thing it certifies:** a panel readback on a bus whose MISO is not driven returns a constant (screencrc); a "done" without a per-family render check (L-01, R3-render); a harness without a model of the device's clamp reads clamped input as loss (TD-20); built-in monitors that are compiled out or blind to partial repaint (lvgl-instrument-misleads); contrast judged on the 8-bit palette instead of the quantised RGB565 panel (TD-THEME-01, DISP-PAT-01, b37b800b). *Check:* feed the instrument a known-bad frame (blank, constant, wrong CRC) and require a red verdict; for each claimed display family require a photo, a flushed-buffer CRC or a host render; judge colour on the panel's quantised steps; fix the instrument before judging the firmware.
- Flags/tools: shadow buffer (`screen_shadow.h`), `--framedump`, contrast test on quantised values.

### U-17 Message page ring and one-button paging model
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - DISP-PAGE-01: browse walk ends at absolute slot 5, boot pointers 0 and 0 give index -1 (OOB)
  - up#1294 / up#1316 1.8: OLED and web count a different number of messages; click in the last 5 s lost; `--button off` needs a restart
  - DISP-PAGE-03: Wireless Paper first press redraws the newest message, no counter
  - test_page_ring: out-of-range pointer must show the status page, never an index
- Draft:
  - **Page browsing derived from an absolute ring slot with no empty or boot case:** the walk depends on ring position, the pointer starts at 0 with a last pointer of 0, and web and OLED count differently (DISP-PAGE-01..03, up#1294, up#1316 1.8, wpBrowseClick). *Check:* one pure helper (`page_ring.h`) owns the model: empty ring, boot pointer, out-of-range pointer, pageMax-1 browsable, live counter; host test boot, wrap and 5 s display-off edge; a `--button off` takes effect at once.

### U-18 Held frame, clock and ping display state machine
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 17 | Yield: medium
- Evidence:
  - PING-HOLD-01: ping/pong frames held `pingtime` and repeated, clock frozen 158 s
  - CLK-PING-01 (two reworks): configured ping froze the clock; boards whose `DisplayPong` draws nothing must keep the clock
  - CLK-01-F1 / CLK-01-W2draft: clock pass overwrote the sender header on the message page (fix-of-fix)
  - IMPL-W2: refactor removed the 15 s redraw gate of the track page
  - f515aaa1-disp / CLK-01: shown time ran backwards by seconds after a clock step
  - TRACK-PING-01: track page stays frozen until ping time ends
- Draft:
  - **Periodic redraw and held frames share one page without a defined owner:** a held ping or pong frame, a text-message hold and a per-second clock pass compete for the same lines; a hold that repeats every ping interval freezes the clock for minutes (PING-HOLD-01, CLK-PING-01, TRACK-PING-01), the clock line overwrites the message sender header (CLK-01-F1, CLK-01-W2draft), a refactor drops a gate (IMPL-W2), a board that draws no pong still skips the clock (CLK-PING-01b), shown time moves backwards after a step (CLK-01, f515aaa1-disp). *Check:* write the owner table (page type, hold source, deadline, who may redraw) as a pure function, test per board family that draws or does not draw a held frame, and pin the wiring by source text; the shown time is monotonic across clock steps and DST.
- Grep: `pageHold|DisplayOffWait|bHeldFrameDrawn|sendDisplayClockLine|dispClk`
- Flags/tools: `display_clock_gate.h` host suite.

### U-19 Page, row or control not gated by the capability that provides it
- Home: §9.3 Input Validation on Web Endpoints (web part) | NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 13 | Yield: medium
- Evidence:
  - up#1186: dead switches on the info page for features not built
  - WEB-WX-01 / P-0394: WX table lists five sensors, a node with only AHT20 showed every sensor "off" beside live values
  - up#411: new web interface lost OTA update, WLAN settings and command line (regression)
  - BULK-A1-E290: weather-button gate never saw the analog pin through `pinBoardEffective()`
  - WXPAGE-01 / bulk-F6: E290 BOOT page: gate precedence, foreign draw leaves page state set
  - LED-08/09/10: BLE sends BLED/CHGLED as false on unfitted boards, "off" and "not fitted" look alike
- Draft:
  - **UI element exists whether or not the feature is compiled in, or the feature exists without its element:** switches for unbuilt functions (up#1186), table rows only for the sensors the author knew (WEB-WX-01, P-0394), five T-Deck commands advertised on every board (DOC-02), a page reachable only through a hidden button (TD-NAV-01), a rewrite that dropped the OTA and command line pages (up#411), a not-fitted device reported as off (LED-10). *Check:* generate controls from the same `ENABLE_*`/`HAS_*` macros as the code; for each board diff the list of `--info` sensors against the web rows; require a "not fitted" value distinct from off; keep a web-feature parity list across a UI rewrite.
  - **Board-specific overlay page and its gate:** a one-button page on a board whose button pin is also a strap or analog pin needs a gate with defined precedence (no board, display off, pin clash) and must end when a foreign draw arrives (WXPAGE-01, BULK-A1-E290, BULK-A3b-rework: the E290 gate forced the analog check on and disarmed every stock E290, bulk-F6). *Check:* host-test the gate and the state machine with millis wrap; verify the pin resolution through the effective-pin function.
- Grep: `#if.*ENABLE_|HAS_[A-Z]+|pinBoardEffective`

### U-20 UI model state deleted by a memory trimmer or never restored after reboot
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - TD-35 (six rows): heap-floor trim deleted a tab it had emptied; public tab vanished; with WiFi the T-Deck runs at 25-41 KB free below the 40 KB floor
  - TD-15 (RCA): map markers RAM-only, fed only by POSITION, persistence saves the POS table text
  - TD-20 note: persisted_msgs retained state (see memory topic)
- Draft:
  - **Trimmer removes structure instead of content:** a low-heap trim deletes a conversation tab it emptied, and when the floor is always below the limit every new message trims again (TD-35). *Check:* the trim drops payload (bubbles) only; structure is removed by a count cap or by the user; test with free heap permanently below the floor.
  - **A view that exists only from live traffic:** the map shows only stations that beaconed since boot; markers are RAM-only and the persisted table has 1 km precision text (TD-15 RCA, loadPosPersistence). *Check:* for each list or map list its sources and ask what a reboot leaves; HEY frames carrying a position must also feed it.

### U-21 HTML assembled from print fragments: duplicate ids, unclosed tags, injected text
- Home: §9.3 Input Validation on Web Endpoints
- Status: extends (§9.3 names XSS; it lacks structural breakage of generated markup and the id/for collisions that selectors depend on)
- Rows: 8 | Yield: medium
- Evidence:
  - up#996: NTP, gateway and DNS inputs share one id `owngw`, NTP setter reads the wrong field
  - WEB-DUP-01 / up#1281 2.1: two elements with `id="extudp"`, `getElementById` finds only the first
  - nav row (tools-tests): base64 data-URI icon printed over several calls, inserting a button between them lands inside an open `<img src>`
  - WEB-INA-01 / P-0391: stray `<` in "vBUS<:"
  - fd899435: duplicate ids in the RM stepper, false error on position
- Draft:
  - **Markup built by concatenating print calls without a structural check:** duplicate ids defeat `getElementById` and `label for=` (up#996, WEB-DUP-01, up#998, fd899435, label for= clicked the Auto button), a split data URI breaks when anything is inserted (nav row), a stray `<` or an unclosed tag corrupts the visible label or the DOM (WEB-INA-01, up#1245). Values coming from over-the-air fields must be HTML-escaped at every sink (see §9.3; MeshCom history has stored-XSS findings in other rows, not in this topic). *Check:* run an HTML parser over every generated page in a host test: ids unique, tags balanced, `for` targets exist; a source lint on the nav structure; escape every field that originates off-device.
- Grep: `id=\\"|getElementById\(|print\(F\(".*<(img|button|div)`
- Flags/tools: HTML id-uniqueness invariant in jsdom (as added for RM stepper ids).

### U-22 Help text, console output and command surface that do not match behaviour
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 8 | Yield: low
- Evidence:
  - N-28: help promises `--bmx off` but it cannot switch off the BME680
  - GPS-08: help says `--setpress 999.9`, handler parses no argument and latches current QFE
  - DOC-02: `--help` about 60 commands short, one line unusable (U+2212 minus), five lies
  - up#705: help prints `--analocheck` instead of `--analog check`
  - F8-17: bench doc listed `--format` as destructive and `--spiffs reset` as available
  - F2: dump lines lacked line ends
- Draft:
  - **Help and docs are hand-written parallel copies of the command parser:** commands missing, wrong names, non-ASCII minus signs that fail on paste, arguments advertised but ignored, destructive or unreachable commands mislabelled (N-28, GPS-08, DOC-02, up#705, F8-17, up#1115 7.2). *Check:* generate the command reference from the parser table and fail the build on a command without help text; grep help strings for non-ASCII; call each command with its documented example and compare the effect; ensure every diagnostic dump ends in a line break and is bounded (nvs_diag formatter, F2).
- Grep: `[^\x00-\x7F]` over `--help` strings

### U-23 Web page view or background poll has side effects
- Home: NEW SECTION "Display, UI and Operator Feedback"
- Status: new
- Rows: 2 | Yield: low
- Evidence:
  - BR-webclock: clock re-sync fetched the current page; on the spectrum page it would start a radio scan
  - WEB-SPECTRUM-LEAK-01: each sweep step leaked a 33-entry array, about 5 KB per page view
- Draft:
  - **A GET or poll that does work:** a page fetch or periodic refresh starts a scan or allocates per view; two rows only, both caught in review or by a source pin. *Check:* every GET handler and every JS poll URL is side-effect free and allocation-neutral; the clock re-sync uses a fixed light page (`?page=info`); free the arrays returned by the sweep callers.

## Top patterns

**1. Display driver, constructor and init order wrong per board.** The T-Beam falls into the `#else` that builds an SH1106 driver for an SSD1306 panel (up#52), `u8g2_1`/`u8g2_2` are swapped for one board (up#433), the probe contract is inverted between ESP32 and nRF52 (DISP-01), and `initDisplay()` before the flash read leaves Heltec V3 clones dark (up#487). *Check:* one table per board of driver, size, bus, address and reset pin, compared with every `#if` chain; list init against the settings it reads; the include path from `pio project config`. → §New section "Display, UI and Operator Feedback" (U-01)

**2. The UI shows the stored or intended value, not the effective one.** The SET>WIFI switch shows `node_wifion` while connected (#690), setup boxes show effective IPs while the buttons write stored ones (NET-01), `--info` prints a netmode nothing sets on nRF52 (RAK-NETMODE-01), and the web prints TX power 8 for a stored 12 (up#835). *Check:* name the source variable of every readout (stored, effective or live) and require one helper for console, web, REST and BLE; "not fitted" is its own value. → §26.1 (U-05)

**3. Input cleared and action confirmed although the operation failed.** `sendMessage` returned void, the T-Deck cleared its input and switched tab on refusal, and the web handler wiped the group number so the next message went to `*` (BP-09, 217, up#1144). *Check:* every send returns a typed result; the UI clears input only on ok and never resets a destination the user did not type; a stubbed-XHR test for refusal. → §26.2 (U-07)

**4. Status glyphs that mean several things.** Overheard acks marked a DM delivered because the client matcher ignored the addressee (ackticks-C), the queue card read "QUIET" at 19/20 queued (QRT-F11), and "Install" only downloaded (c4689942). *Check:* map queued, on air, heard, acknowledged and applied to separate glyphs, each driven by an event that names message id and peer, with timeout and "no answer" states. → §New section (U-09)

**5. One option, several display families.** `--display off` drove only the U8g2 path (#690, TM-33b), the Tracker TFT re-lit itself (#1182), msgwake needed two advisor rounds to cover every sibling (#1314), and the T-Deck header ignored `--volt` (TDECK-VOLT-01). *Check:* list every draw and wake entry point per family, mark which consult each option, move the decision into one shared helper with a source pin per site. → §New section (U-11)

**6. UI toolkit calls from the wrong context.** `tft.init()` with 400 ms of `delay()` inside `read_cb` freezes the UI (lvgl-blocking-callbacks), a missing sound file runs a 1100 ms synchronous tone on the loop task (lvgl-cw-freeze), and a priority-50 audio task clamps to 24 and starves the UI (lvgl-audio-priority). *Check:* list every wait inside a registered callback, give the toolkit one owner task, tabulate priorities, put the UI task on the watchdog. → §New section (U-02)

**7. Text drawn with a font or fold that does not cover it.** Polish letters dropped, 12pt pages silently skip the degree sign, a sub-pixel font under `LV_USE_FONT_SUBPX 0` renders gaps, and each family folded the same bytes differently (CHARS-01, CHARS-01-12pt, L-02). *Check:* one fold module on every path, per-font conversion, a font-flag lint, an exhaustive host test and a render per claimed language. → §New section (U-13)

**8. Missing invalidation hidden by full repaint.** The T-Deck GUI relied on whole-screen repaints; partial refresh made new messages and the map invisible, and `tft_on()` invalidates nothing after wake (lvgl-full-refresh-masks). *Check:* run the UI in partial mode and compare the flushed buffer after every state change. → §New section (U-03)

## Proposed new sections

- **"Display, UI and Operator Feedback"** (place after §26). Scope: display drivers and init, UI toolkit threading, redraw, input state machines, readouts and status glyphs, charset, layout, test instruments for displays. P-ids: U-01, U-02, U-03, U-04, U-06, U-09, U-10, U-11, U-12, U-13, U-14, U-15, U-16, U-17, U-18, U-19 (display part), U-20, U-22, U-23. Intro: "A display or web page is the only evidence an operator has of what the firmware does, so a wrong glyph is a functional defect, not polish. Audit each readout for its data source, each draw path for its task and each display family for the same rule."
- Existing homes: U-05 extends §26.1, U-07 extends §26.2, U-08 extends §22.2, U-21 extends §9.3; U-19 web part belongs to §9.3 and the board-overlay part to the new section.

## Unassigned

- Cosmetic, 24 rows: nav icon and cog sizes, disabled-button contrast, dark-theme colours, light-theme button shadow, grid layout of one card, label typos (swapped APRS labels), legend trailing spaces, key-lock glyph over the BT icon, E290 periodic full refresh preference, RM page UI-01..09 consistency, T114 dark palette (rows 16, 32, 40, 41, 44, 81, 102, 104, 107, 108, 132, 137, 156, 157, 183, 193, 231, 235, 257, 260, 271, 276, 285, 302 by file line).
- CA-webclient (from: archive-defects-1): `web_client.stop()` without resetting `web_header`, session table cleared by a broken millis pattern; open at audit time; belongs to the web or memory topic.
- OI-W1 (from: campaigns-1): advisor sent back two LVGL ordering/layout bugs, no mechanism stated.
- WEB-LOAD-01 / WEB-NAV-01 (from: campaigns-2): "details not stated".
- GPS-AUTOSYM-01..03 and DISP-PAGE-01..03,BTN-OFF-01,... (from: release, two rows): cause not stated.
- GPS-03/F6 (from: rest-1): TinyGPS++ accessor clears the updated flag; GPS topic.
- AU #1187 (from: suites-2): web admit and shed policy during update; belongs to the OTA topic.
- Spot-check: TD-13 and TD-12 and TD-14 each appear in four to five rows from different gatherers (same defect, counted separately); UP-03 appears three times, TD-35 six times, WEB-NAV-01 and TD-36 five times, so row counts overstate distinct defects. TD-23 (daylight.h) and the TD-15 hemisphere row (4c905ea0) pair with a "dead hemisphere flip" row (campaign-upstream-fold) that may refer to different code. Row 185 (up#996, tag INPUT-VALID) and the second TM-33b row are listed under the same defects as others.

## Coverage ledger

rows in topic file: 332; assigned: 301; unassigned: 31 (cosmetic 24, other 7); patterns: 23 (new 19, extends 4, covered 0)
