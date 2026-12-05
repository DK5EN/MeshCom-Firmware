# Patterns: S state machines and configuration (wave 2)

Row references in this file use the row ids as printed in the row file. Several ids occur more than once (TRK-03, RX-DEAF-01, N-12, B1, GPS-08, BTN-OFF-01); where the id alone is ambiguous the source tag is added.

## Part 1: patterns

### S-01 Early return or ordering skips teardown, hook or reset
- Home: §26.3 Ordering of Checks Relative to Effects
- Status: extends (§26.3 covers auth before effect; it lacks "early exit skips the bookkeeping the normal exit performs" and "a state reset placed behind an unrelated early return")
- Rows: 11 | Yield: high
- Evidence: dm-s0-F1 (airgap early return left is_receiving set; node TX-mute); c7cb2c1d/ONRX-01 (early exits skipped timing stats); GPS-AUTOSYM-02 (stationary return ran before the autosymbol block); DISP-PAGE-02 (display-off ignored while browse hold active); BP-M4 (bpEmitNack bypassed the episode latch); ea425785-F5 (power-off tones after radio sleep)
- Draft:
  - **Early return that skips the teardown, hook or reset the normal path performs:** an `if (...) return;` placed above bookkeeping (receive-complete flags, CAD abort, timeout refresh, statistics, a mode pick, a hold-state clear) leaves that bookkeeping undone for every input that takes the early exit (MeshCom dm-s0-F1: the `--airgap` return in `OnRxDone` left `is_receiving` set and the channel-utilisation start stale; c7cb2c1d/ONRX-01: ACK and HN-report exits did not update the timing histogram; GPS-AUTOSYM-02: stationary return preceded the autosymbol expiry; DISP-PAGE-02: `sendDisplayHead()` returned while `pageHold > 0` before the off branch; BP-M4: `bpEmitNack` bypassed the latch that delivers the QRV all-clear). *Check:* for every function with more than one exit, list what the last exit does (clear flags, re-arm timer, release slot, record stat) and confirm each earlier exit does the same or is hooked before the first return. A new early exit gets a test that asserts the post-state, not only the return value.
  - **Wrong order of effect and prerequisite:** the effect is applied before the step that makes it safe or before the state it depends on (power-off tones played after the radio went to sleep, ea425785-F5; a refused or failed setter that still ran the "apply" call and ended a running alarm, ea425785-F4; H-09/C-06: echo, ring insert or reboot before the gating decision). *Check:* a function that can refuse returns a result and the caller reads it; side effects sit after the decision.
- Grep: `return;` preceded by `if (` within 20 lines above a `= false;`/`= 0;` reset in the same function (manual pass over multi-exit callbacks: OnRxDone, handleACK, setSMartBeaconing, sendDisplayHead)

### S-02 Latch or busy flag set in an IRQ, poll or error path with no guaranteed clear
- Home: §15.1 Protocol State Machine Completeness
- Status: extends (§15.1 asks about unhandled states; it lacks "a flag that gates RX or TX is set on one path and cleared only on another")
- Rows: 27 | Yield: high
- Evidence: RX-DEAF-01 (TX-gate IRQ poll set is_receiving; only a read cleared it; deaf until reboot); RX-DEAF-02 (nRF52 restart left flag set with no timer; TX blocked 16.6 s); SILENT-FREEZE-RAK (CAD flags stayed set; node froze after about 14 h); CAD-SPINLOOP (doTX false path; radio never in RX, up to 51 s silent); up#1238 2.2 (stuck receiving flag, receiver deaf); HEY-STORM-3.3 (interval halved to 0 stays 0)
- Draft:
  - **A flag that gates RX or TX is set on one path and cleared on another:** the "receiving", "CAD running", "TX active" or "busy" flag is set in an IRQ callback or in a polling shortcut (a TX-gate poll that copied the nRF52 header-detect line), and the only clear sits in a function that returns early while the flag is set, or in a completion callback that never fires after a restart or abort. The node then stays deaf or mute until reboot, often with the other direction still working (MeshCom RX-DEAF-01/02 in four sources, up#1238 2.2; SILENT-FREEZE-RAK: `OnRxDone` during a running CAD was aborted by `Radio.Rx()` and the machine waited for an `OnCadDone` that never came; up#708: the RX-timeout path restarted receive before the pending flag was read). *Check:* for each such flag list every setter and every clearer; every restart, timeout, abort and error exit of the machine must clear it (inside one critical section with the timer re-arm), and a flag set in a poll path must not be set at all if the callback owns it. Add a watchdog on the flag age (set for more than N seconds forces a reset) and a test that drives set, then each exit, then asserts clear.
  - **Idle or spin state with nothing to do:** a state that can be entered with an empty work set and no exit timer (doTX returned false for a retransmit slot, so the CAD scan repeated every 100 to 200 ms and the radio never listened: CAD-SPINLOOP, up#789; an interval that can reach 0 and never recovers: HEY-STORM-3.3; a front drop that nothing advances: BPF6; a ring slot orphaned by an eviction that only checked index collision: N-24; a retry slot kept occupied after the ACK: up#714; `while(true);` after a radio init error: CA-WHILETRUE, audit#58, fixed with `esp_restart()` on ESP32). *Check:* every function that returns "nothing to do" must be followed by a path that returns the radio to RX and restarts the CSMA timer; every unrecoverable init error ends in a reset or a reported degraded mode, never in a bare loop.
- Grep: `is_receiving|tx_is_active|bCAD|cad_running` (every write site, then every clear site); `while *\( *true *\) *;|while *\(1\) *;`
- Flags/tools: TLA+ or a small host model of the flag with every restart path (MeshCom found RX-DEAF class this way on the bench; `up#789` as regression)

### S-03 Error, abort or stop path leaves state half set; per-run flags not reset
- Home: §15.1 Protocol State Machine Completeness
- Status: extends (adds reset-on-every-exit, one verdict per run, and re-entrancy of one-shot UI actions)
- Rows: 46 | Yield: high
- Evidence: PING-FAIL-REPEAT-01 (stale bPingSend re-reported an unanswered ping on every tick); NB-05 (failed esp_nimble_hci_init left controller enabled; every retry failed); NB-07 (stop counter never reset; every later stop waited 2 s); BP-M5 (nested sendMessage overwrote freshly latched episode origin); D2-06-INA226 (failed begin zeroed four floats, then saved); RM-UPDCHAN-STALE (stale update line after channel switch)
- Draft:
  - **Per-run, per-episode or per-attempt flag not reset at start, stop, refusal and failure:** the flag of the previous run survives into the next because only the success path clears it (MeshCom bPingSend: `--ping stop`/`start`, a refused ring send, TRACK, an invalid target each left it set, so the next run reported a false PONG FAILED or the same ping failed on every slot: P7, PING-STOP-01, PING-FAIL-REPEAT-01, up#1280 1.2/1.5, b4ae98e4; stale check result after a console channel switch: RM-UPDCHAN-STALE, 636e681b; a hold-since or armed state not cleared in `reset()`/`configure()`: BPF13; a probe counter never reset after a successful arm: kbd-F3; a tile index left set on failure so the refresh never retries: G11; a status page state never released by a draw: ea425785-F6). *Check:* for each state variable list the paths that start, stop, refuse and fail an operation; each must either write the variable or document why not. Clear before the first guard of a new run, but after a refusal that must still report (clearing before `sendPing()` would wipe the PONG FAILED frame, b4ae98e4).
  - **Failed init does not undo what it brought up:** a multi-step bring-up (controller init, host init, sync wait) returns on the first failure without unwinding the steps already done, so every retry fails with INVALID_STATE, and an unbounded wait holds the lifetime lock (nimble#4/NB-05, nimble#8/NB-07, mbedtls#7 `setkey` not resetting `gcm_state`). The same applies to state reached by an error branch: ETH-05 (static node fell back to DHCP after a TX-error streak), SPECTRUM-RESTORE-01 (after a scan only five parameters were restored; TCXO, boosted gain and current limit stayed lost), ea425785-F4 and bulk-F4 (refused pin setter ended a running alarm), D2-06-INA226 (`setupINA226()` zeroes persisted floats on failure and the caller saved afterwards). *Check:* every `init()` has a symmetric unwind; every failure branch is walked for "what did this call already change"; a function that can fail must not mutate persisted or live state before its last failure point.
  - **Re-entrant or repeated trigger:** a nested call re-enters the sender and overwrites a global latch the outer call set (BP-M5), a second click sends a second `updapply` (AU-26-CAUSE), a fixed 10 s timer replaces waiting for the answer so later answers are lost (RM-Q-01), a synchronous console command drops the connection (TD-34). *Check:* globals carrying routing state are copied into locals and reset before the call that can re-enter; every user action that starts a long operation has a busy guard and re-reads state at the trigger.
- Grep: `bPingSend|pingFinalArm`; `\.end\(\)|_init\(` followed by early `return` within the same function (manual: look for bring-up without unwind)

### S-04 Feature gated on the wrong or an unrelated precondition, or nested inside another feature's block
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 28 | Yield: high
- Evidence: F3 (kissStop inside the service-guard block; --kiss off never closed port 8001); ETH-02 (DHCP acquisition retry lived inside if(bGATEWAY)); D1-10-BRADIO (scheduler call inside if(bRadio); six of seven jobs stop on radio-less nodes); TLM-03 (periodic timer called sendTelemetry with an id that returns unless soft-serial is on); N-36 (empty SSID abort before the AP branch); up#1327 (GPS on with no module resets postime)
- Draft:
  - **A service or teardown nested in an unrelated feature block:** the call that must run for every configuration sits inside `if (featureA)` (MeshCom: `kissStop()` inside the service guard so `--kiss off` on a KISS-only node never closed the unauthenticated port, F3; DHCP re-acquisition only inside `if(bGATEWAY)`, ETH-02; `loopSchedulerRun()` inside `if(bRadio)` and the T5 `#else` arm, D1-10-BRADIO/neo-68; startNetwork's empty-SSID abort ahead of the `bWIFIAP` branch so a fresh node never started the AP, N-36; GPS-on-without-module fallback that ignored `--postime`, up#1327/d917867c; `addBLEOutBuffer` dropping messages when no phone and no webserver, so no catch-up). *Check:* for each service start/stop/retry call, find the enclosing conditions and ask whether each condition is a precondition of this service or of a neighbour. Draw the call tree of the main loop and list the jobs that stop when radio, GPS, gateway, network or phone is absent.
  - **Gating on a value that is always or never true on that path:** the guard reads a constant, a compile-time id, a flag another board owns or a state the path cannot reach (TLM-03: `SOFTSER_APP_ID` is 1 so the node-own telemetry branch is unreachable; BP-L1: refusal state entered only after the latch that already implies it, so `onRefuse()` was dead code; HL-01: the `node_wifion` gate is T-Deck-only so a serially provisioned T-Deck never joins WLAN; UDP-01-SILENT: EXTUDP on with gateway and webserver off never initialises the W5100S; UDP-05: echo to the phone ring only under `hasMsgFromPhone`; up#850: send-position does nothing on a gateway without GPS; ea425785-F2: own one-shot DMs did not pause KISS). *Check:* for every feature switch, find the one line that makes the feature run and read its full condition; test the feature in the minimal configuration (no GPS, no radio, no network, gateway off). Dead branches: grep for `#define` ids and flags that are only ever assigned one value.
- Grep: `if *\(.*\) *\{[^}]*Stop\(|stop[A-Z][a-z]*\(\)` inside feature guards (manual); `SOFTSER_APP_ID`; `hasMsgFromPhone`

### S-05 State kept in a shared or bounded ring that unrelated traffic rotates out
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 14 | Yield: high
- Evidence: dm-s1-F1 (outbox ack stop nested in checkOwnTx; own_msg_id[20] rotated, ladder kept sending); N-37/WEB-04 (delivery ticks read from 20-slot ring every own frame rotates); up#1147 (config frames and MHeard written into 20-slot ring; app got CONFFIN without I frame); WM-01 (web page followed the phone's BLE read cursor in the shared ring); dm-s0-F6 (late echo wrote HEARD over give-up); webgui-ack-ticks (late ACK on recycled slot never reached table)
- Draft:
  - **Durable state stored in a short ring shared with high-rate traffic:** per-message status (delivered, failed, held) lives in a 20-slot ring that positions, ACKs, pongs and gateway forwards also take, so after about 20 frames the entry is gone and the status is lost or a hook gated on "is the entry still there" stops firing (MeshCom N-37/8c905df4: ticks vanish; dm-s1-F1/T2-F1: `dmOutboxOnAck` sat behind `checkOwnTx(first_id) >= 0`, so the retry ladder kept transmitting after the ack and gave up with a failed frame; web late ACK on a recycled slot, webgui-ack-ticks; WM-01: web and BLE consumers sharing one read cursor). Fix shape: a dedicated table with monotone status rank (an ack never downgrades to heard, dm-s0-F6, test_monoton_*), hooks that do not depend on the ring entry. *Check:* for each ring, name every producer and consumer and the rate of each; any consumer whose correctness needs an entry to live longer than the ring's turnover time at peak rate is a finding. Status setters go through one writer (nine sites in WEB-04).
  - **Bounded table without eviction policy or with one that strands entries:** a table that never evicts and is filled before the policy decision (CR-04: proof book of 8 filled by every typed destination), a capacity change that strands live entries (DM3-F8: lowering `--storeslots` hides entries from expiry), a matrix at capacity (nbr: 72 EVICT events, verdicts invalid), overflow that wraps only the write pointer (up#1147), and "accepted limitation" rows F6/F7 (holder table not cleared on eviction; replace never re-arms notice). *Check:* each bounded table has a documented eviction rule, a drop counter and a test at capacity plus one.
- Flags/tools: native test that feeds N+1 unrelated frames between a send and its ack

### S-06 Stale session state across reconnects and re-keys
- Home: §15.2 Session Pool Management
- Status: extends (§15.2 covers pool slots; it lacks per-session flags inherited by the next peer and queue items from session k applied in k+1)
- Rows: 8 | Yield: high
- Evidence: BLE-STALE-01 (item queued in connection k applied in k+1; found by TLA+); BLC-01 (new central inherited isPhoneReady and skipped hello and PIN check); 9696a3ba-netcon (silent handshake holder locked out new connections); TD-21b/ace935c6 (round straddling a gateway change never collected)
- Draft:
  - **Per-session state survives the session:** a reset is done only on a loop-observed edge, so a disconnect and reconnect between two loop passes lets the next central inherit `isPhoneReady`, per-session flags and queued items (MeshCom BLC-01/d3e2d385: new central skipped hello and PIN check, a security impact; BLE-STALE-01: old hello set `isPhoneReady` for the new central, a queue reset alone does not fix it; fix: a session generation stamped into each item and checked before use). The same class in a watchdog: a liveness round pending across a gateway change, a callback from an abandoned session (TD-21b/ace935c6). A single-slot handshake with no holder timeout is a lockout (9696a3ba-netcon, F2-10). *Check:* reset session state in the connect callback (not on a polled edge); stamp queue items and async results with a generation and drop mismatches; every single-slot or handshake resource has a holder timeout; model the connect/disconnect/send interleavings.
- Flags/tools: TLA+ model of the connect, disconnect and queue interleavings (found BLE-STALE-01 and netcon lockout)

### S-07 Supervisor, heartbeat or verdict armed only after the first event or only at the next tick
- Home: §13.1 Watchdog Configuration
- Status: extends (§13.1 covers feeding; it lacks supervisors that never arm, or that only log)
- Rows: 9 | Yield: medium
- Evidence: BL-07 (heartbeat watchdog arms only after the first BEAT; 8.5 h silent); TD-21 (checkWifiPing never acted while WL_CONNECTED; 47 min dead IP path); up#1230 (HB watchdog with link up only logs and resets its timer); LAST-PONG-01 (fail check ran at the next send tick; the last ping got no verdict)
- Draft:
  - **Supervisor that cannot fire in the failure it exists for:** the watchdog arms on the first success (a node that never receives a BEAT never warns, BL-07), keys on a state the failure does not change (`WL_CONNECTED` while the IP path is dead, TD-21), or on trigger only logs and re-arms without a recovery action (up#1230: no socket restart, DNS re-resolve or failover). A verdict evaluated only on the next send tick never fires after the last send (LAST-PONG-01, PING-FAIL-REPEAT-01, up#1280 1.4: one more check one interval after the last send). *Check:* arm every supervisor at boot with a deadline; model "the event never comes"; each trigger has an action with an escalation (reconnect, reset, restart) and a counter; test the final-element case (last ping, last retry).

### S-08 Level-triggered action in the loop where an edge or one-shot was meant
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 4 | Yield: medium
- Evidence: up#787 (conffin sent on every loop pass while queues had data); WEB-STOP-01 (stopWebserver called every loop pass without an IP; also upstream); kissSetup retry (retry every loop iteration with a log line each)
- Draft:
  - **Loop body repeats an action that should fire once per edge:** a condition true for many passes drives a send, a stop or a retry each pass (MeshCom `--conffin` on every pass while `iPhoneState > 3`, up#787, app showed missing registers; `stopWebserver()` per pass without an IP, WEB-STOP-01, log flood; `kissSetup()` retry per iteration on a persistent bind failure: socket churn and log flood). *Check:* for each action in the main loop ask "what is the edge"; use a sent-once flag cleared on the opposite edge, or a backoff with a one-shot log; confirm the flag is cleared on every exit of the episode (S-03).

### S-09 Boot and re-init order: init-once guards, shared handles, restore not re-run
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 10 | Yield: high
- Evidence: bce95db5/neo-19 (save_settings inside init_flash's open Preferences handle; half of ESP32 settings reset every boot); N-23 (persisted EXTUDP on started on an uninitialised W5100S; permanent boot brick); TM-17 (UDP started only inside doWiFiConnect; a later got_ip nobody reacted to); kbd-F2 (reset mid-hold left keyboard controller in raw mode); TD-15 (POS table restored, map marker arrays empty)
- Draft:
  - **Boot sequence depends on an order nobody enforces:** a function called inside an open shared handle closes it for the caller (`sanitize_loaded_settings()` calling `save_settings()` inside `init_flash`'s Preferences handle: `end()` closed it early and every later getter returned its default, so about half of ESP32 settings were clobbered every boot; the suite ran with `MC_SAFEBOOT` where the function compiled out: bce95db5, neo-19, D1-04 W3). A peripheral left in a mode by the previous boot (kbd-F2: raw key mode after reset mid-hold) needs an explicit init write. A restore that rebuilds only part of the state (TD-15: table restored, marker arrays empty) or an event nobody listens to after the boot window (TM-17: late got_ip). *Check:* list each init step with its inputs; a function called during init must not call the persistence API that owns the handle; every persisted switch that starts hardware at boot (N-23: `--extudp on`; N-25: `--gps on` under an early watchdog) is checked against "hardware not initialised" and "init failed" so a persisted flag cannot become a boot loop. Event-driven handling for events that can arrive after the boot give-up.
- Grep: `Preferences.*(begin|end)`; `g_flash_load_in_progress`

### S-10 Reference value latched once from an unreliable first sample, never re-latched or persisted
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 9 | Yield: medium
- Evidence: GPS-04 (QNH latched at first fix; boot outlier costs about 7 hPa for the session); gps-F3 (latch runs at 60 s before TTFF; node that never fixes reports QFE as QNH); GPS-08 (fBasePress set only by --setpress and not persisted; altitude 0 after every boot); nbr-L3 (own position set once from settings; moving node never updates row 0)
- Draft:
  - **A value sampled once at boot becomes the reference for the whole uptime:** the latch point is too early (before first fix, before filter convergence) or happens once and never again, and the manual setter is the only other writer (MeshCom GPS-04/gps-F3: barometric QNH from the first GPS altitude sample; GPS-08/GPS-05b: base pressure had one writer, `--setpress`, so barometric altitude was 0 on every node that never typed it; nbr-L3: own position copied from settings once). Persisting is not automatically right either: a stored reference becomes a stale anchor after a long power-off (GPS-08 decision: self-latch from current QFE, not persisted). *Check:* for each "base"/"reference"/"home" variable list writers and the latch condition; require a quality gate (fix valid, filter converged), a re-latch rule and a defined value when the gate never opens.

### S-11 Estimator and hysteresis state reset by unrelated events or tuned to the test corpus
- Home: NEW SECTION "Latches, gating and reset: state lifecycle" (place after §15.4)
- Status: new
- Rows: 7 | Yield: low
- Evidence: GPS-11-manual (every Setup save reset the filter even when the position was unchanged); GPS-11-motion (false still/moving trigger; episodes up to 69 min); ALT_KF constants (gate 15 / reseed 10 delivered nothing on the field corpus); gps-F4 (GGA fix quality 0 re-committed stale altitude); kbd-F4 (fast key transition bound key A to key B bits)
- Draft:
  - **Filter or hysteresis state reset or fed by the wrong event:** a setter that resets the filter without comparing the value (compare-before-reset, GPS-11-manual), a measurement update on a sentence that carried no new data (gps-F4: use `isUpdated()`), a latch that depends on a speed sample taken at a different cadence (GPS-AUTOSYM-01 hoisted read, GPS-AUTOSYM-02/03), constants validated on one corpus (ALT_KF gate/reseed). *Check:* every reset has a trigger that changes the underlying value; every update is gated on fresh data; thresholds are checked against a recorded field corpus, and "never re-seeds" is rejected for a moving node.

### S-12 Persist versus apply: stored but not applied, or applied but not persisted
- Home: §26.1 Persist vs. Apply
- Status: extends (§26.1 covers write-stops-at-NVS; add: applied-but-not-persisted, detach/teardown on "off", reboot-only settings with no notice)
- Rows: 15 | Yield: high
- Evidence: BTN-OFF-01 (--button off kept handlers attached until reboot); EXT-02 (--extudp off then on left the socket untouched); GPIO-02 (setter set iButtonPin to old stored value); INS-04b / up#1141 (T-Deck SYM+M muted but did not save); P4 (--ping stop did not save; series resumed after reboot on nRF52); DISP-PAGE-02 (display off not applied during hold); DM3-F8 (lowering slots strands entries)
- Draft:
  - **Apply and persist are two steps and one is missing:** "off" toggles set the flag but do not tear down what "on" built (MeshCom BTN-OFF-01: OneButton handlers stayed attached; EXT-02: UDP socket not re-opened; GPIO-02: setter re-initialised the button on the old stored pin and pin 0 became a live button; up#362: new GPIO only after reboot with no notice). The reverse: a UI shortcut or a mode toggle applies at runtime and never saves (INS-04b/up#1141 SYM+M mute, TD-23 backlight level, up#620 display always on, up#1273 country not saved, P4). A setter that changes a bound without migrating live state strands it (DM3-F8). The BLE or web mirror is not refreshed after a toggle (40c1c47d-1288: rows lost `TG_BRETURN`). *Check:* a table with one row per setting: setter, persist call, apply hook, teardown hook for off, notify hook to BLE/web, "reboot required" message. GUI handlers call the same command function as the console (H-07; C-11), never set state directly.

### S-13 Dead or ineffective settings
- Home: §26.2 Stub and No-Op Handlers That Report Success
- Status: extends (§26.2 covers handlers; add settings whose consumer ignores them or never reaches them)
- Rows: 9 | Yield: medium
- Evidence: --pingtime (accepts 15..29, sender fires only above 29; stored, never fires, silences HEY); spectrum settings (--spec* have no effect; web page overwrites them); RAK-DNS-P0154 (--setowndns stored, never read); up#390 (BATTERY_REFRESH_INTERVAL unused); T-Deck persist switches (bodies under macros defined nowhere); CS-01 (max_hop_text overwritten every boot)
- Draft:
  - **Setting accepted, stored and exported, with no consumer or a consumer with a different floor:** the setter range is wider than what the loop acts on (pingtime 15..29 never pings yet silences HEY and the neighbour report), the macro behind the consumer is defined nowhere (T-Deck "persist to flash/SD" bodies inside `#ifdef T_DECK_SPIFFS`), the consumer hard-codes the value (RAK static-IP blocks hard-coded DNS; both copies in `initethfixIP` and `nrfStaticReapplyNoReset`; battery interval hard-coded 20000 ms), or the boot path overwrites it (max_hop_text was reset to the compile default by both platforms every boot until CS-01). *Check:* for each setting grep for readers beyond the setter, export and UI; a setting with no reader is dead. Compare setter minimum with the consumer's threshold. Search `#ifdef` names used in conditions but never defined.
- Grep: `grep -rn "<setting_name>"` and require at least one reader outside `command_functions`, schema and web

### S-14 Many write paths to one setting; gate or validation on one of them
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 18 | Yield: high
- Evidence: PROD-LOCK-BYPASS (console gate is not the only door: {SET}, JSON import, nRF52 BLE blob, boot load, web page); PROD-LOCK-SET (unauthenticated broadcast {SET} sets persistent hop limits fleet-wide); 6d7eb0ff/R1 (live BLE settings write bypasses sanitize); 2c1108e2-tz (import accepted a tz that tzParse rejects); up#695 (web switch named useextudp, command is extudp); WIFI-PS-01 (--wifips none caused panic with BT running)
- Draft:
  - **One setting, several write paths, one gate:** a setting can be written by the console command, a remote LoRa `{SET}`, JSON import, the BLE blob, the web page, the boot load and a GUI handler; the production lock, range check, sanitiser or "refused while X" test sits on one of them (MeshCom PROD-LOCK-BYPASS: nRF52 BLE blob unchecked, import ranges wide; PROD-LOCK-SET: an unauthenticated broadcast `{SET}` set max_hop_text and position hops on every node in range, with 0 silencing and 7 flooding; 6d7eb0ff/R1: sanitize missing on the live BLE write; L-13: nRF52 BLE save without sanitize while ESP32 sanitizer skipped `node_pingcall`; 2c1108e2: import accepted a TZ the parser rejects; up#695: web parameter name does not match the command; WIFI-PS-01; c22cb3d2: web getparam read the wrong member; GPIO-01-import: `node_wind_pin` and the master switch not in import). *Check:* enumerate the entry points from a table (grep `save_settings`, import, BLE write, `{SET}`, web setup, boot load); for each setting confirm that every entry applies the same validator, ideally one normaliser (`prodLockNormalise()` before every `save_settings()` and at boot) and a test that feeds each door. R3-settings: a change to one surface names the others.
- Grep: `save_settings\(\)` (every call site must sit behind a validated path); `memcpy\(&meshcom_settings`

### S-15 A setting change, restore or write has a wider effect than it names
- Home: §16.1 Atomic Configuration Updates
- Status: extends (§16.1 covers validate-before-apply; add whole-image writes that carry live state, and side effects of a single setter)
- Rows: 6 | Yield: high
- Evidence: W3c-F1 (BLE settings write copied node_msgid; app wrote back an older image; ids handed out twice); nrf52_ble applyPendingBleSettings (memcpy of scratch replaced the live counter); up#1186 (whole phone image over running settings; counter ran backwards); CS-03 (restore must never switch remote management, rmstrict or auto-update); rm-passwd-rekey (changing node_passwd re-keys console 2323 and KISS)
- Draft:
  - **Whole-image write overwrites live state it does not own:** a BLE settings blob, a config import or a restore is `memcpy`'d over the struct, so fields that are runtime or security state (message counter, security switches, remote management, auto-update) are replaced with the sender's stale copy (MeshCom W3c-F1/up#1186/applyPendingBleSettings: `node_msgid` rewound and ids replayed into neighbour dedup rings; CS-03: restore keeps live security fields). *Check:* a whole-struct write path lists the fields it must skip (counters, bonds, passwords, security switches) and tests that a stale image does not change them. Copy field by field through the schema, not `memcpy`.

### S-16 Runtime or derived value written into a persisted setting, or a persisted setting overwritten by runtime
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends
- Rows: 8 | Yield: medium
- Evidence: P10 (node_pingduration overwritten with delta; goes to flash on nRF52); TBEAM1W-PWR-02 (boot writes the clamped value back into node_power; a voltage cap would persist 16 as the user's setting); PROD-LOCK-SPEC (web spectrum page overwrites node_spec* every request and persists); GPS-03 (node_alt is one raw GPS sample; --setalt overwritten by next fix); W3-PERSIST-AUDIT (8 runtime fields persisted, wearing flash); --loradebug (also sets and persists two display flags)
- Draft:
  - **The persisted setting and the live value share one variable:** a runtime clamp, a derived reading or a page default is stored into the member that holds the user's choice, then reaches flash on the next save (MeshCom P10: duration overwritten by a delta; TBEAM1W-PWR-02: voltage cap must stay runtime-only; PROD-LOCK-SPEC: web page wrote 432/434 or 863/870 into `node_spec*`; PT-01: a station-reported UTC offset overwrote the node's timezone; GPS-03: raw altitude overwrote `--setalt`; the `--loradebug on` command silently persisted `bDisplayInfo`/`bDisplayRetx`). The opposite: runtime values persisted anyway (live sensor readings and counters: W3-PERSIST-AUDIT, D1-04: 8 fields). *Check:* every assignment to a persisted member outside a setter is a finding; use a separate effective variable; list persisted fields that change without a user action.
- Grep: assignments to persisted members outside setters: `meshcom_settings\.node_[a-z_]* *=[^=]` outside `command_functions`, `config_json`, `*_flash`

### S-17 Persisted counters and ids: write on every event wears flash, never persisting replays ids
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends (§16.2 lacks wear in hot paths and counter high-water design)
- Rows: 19 | Yield: high
- Evidence: dm-store-F5b (each send re-reads the struct and rewrites it; about 20 NVS puts per send); W3-MSGID (node_msgid dropped from the schema; ids restart at 0 and replay into neighbour dedup); W3-MSGID-HWM (persist at multiples of the step only; crash in first 100 frames reuses ids); F8-2e (memcmp dirty-check spans volatile fields; most save_settings sites erase and rewrite); W3-SKIPIFSAME (skip-if-unchanged guard dropped); up#1328 QA-RX-02 ({SET} hop limit written every frame)
- Draft:
  - **Persist-per-event wears flash; persist-never replays ids:** every `node_msgid++` followed by `save_settings()` (8 sites; nRF52 remove and rewrite, ESP32 about 20 puts), every ACK or ping probe, a hop limit from a received frame written per frame, a dirty check over volatile fields (F8-2e), WiFi `persistent=true` writing NVS twice per cycle (TM-34), a `--save`-per-test workflow (F7-9). The opposite error: "not exported" read as "not persisted", so the counter restarts at 0 every boot and replays msg_ids into neighbours' dedup rings (W3-MSGID, w3-3). Correct shape: a high-water mark written at multiples of N, advanced one step and written back at load (neo-18, W3-MSGID-HWM, msgid-highwater), a rate limit for received values (first change at once, then at most every 10 min), skip-if-unchanged over the encoded bytes only, and a property test over every crash point. *Check:* grep `save_settings\(\)` in hot paths and in RX handlers; compute writes per day at peak rate; confirm every id or sequence counter survives reboot and crash; ids that need no persistence mint from `millis()`.
- Grep: `node_msgid *\+\+|node_msgid *=` ; `save_settings\(\)` in `loop_functions.cpp`/`lora_functions.cpp` RX paths

### S-18 Settings version gate: a date-based or bumped version wipes every node
- Home: §20.1 Settings Schema Versioning
- Status: extends (§20.1 covers the missing read-side gate; add the opposite, a gate that fires too often)
- Rows: 15 | Yield: high
- Evidence: 88 / neo-11 / FLASH-VER-RESET (reset compared FLASH_VERSION, the release date; every update erased callsign, WLAN, settings); dm-store-F7 and B1 (a new field forces a bump and clear_flash on every updating node); K-16 (the fleet-wipe button); REL-0822-NOTE (binary wiped at each date jump until the fix); GPS-09 (rejected fix: adding fBasePress would bump the version)
- Draft:
  - **The version that triggers the wipe is not the layout version:** `clear_flash()` runs when `node_fversion != FLASH_VERSION` and `FLASH_VERSION` is a release date, so every release wiped callsign, WiFi credentials and sensors of every updating node although no layout changed (MeshCom 88, up#1102 7.1, neo-11, FLASH-VER-RESET, 08.22 release). Fix: a separate layout generation (`FLASH_STRUCT_VERSION`) plus a grandfathered legacy value. A design that adds a field to the struct and bumps the version wipes the fleet again (B1, dm-store-F7, T13, GPS-09: use own NVS keys or an append-only keyed store, never a bump). *Check:* find what the reset compares and what changes per release; any new persisted field is added without changing the layout version (own key plus default); an upgrade test from the last release must keep callsign and WLAN (a wipe in the upgrade test is a FAIL, K-16).
- Grep: `FLASH_VERSION|FLASH_STRUCT_VERSION|node_fversion`

### S-19 Raw struct blob: reorder, size or layout drift undetected; no version, CRC or migration; twin layouts
- Home: §20.1 Settings Schema Versioning
- Status: extends (§20.1 mentions version gate and CRC; add padding-neutral reorder, two hand-written structs, frozen compat structs, String members)
- Rows: 15 | Yield: high
- Evidence: D1-04 (nRF52 persists a raw C struct; a size check does not catch padding-neutral reordering); N-12 (two incompatible settings layouts, 2008 vs 1968 B); W3-BLE (phone app writes a raw image with no version field; length is the whole negotiation); D1-04-COMPAT (tidying unsigned int to uint32_t would silently reinterpret non-migrated nodes); CQ-08 (no static_assert on sizeof); neo-97 (a String member would persist a heap pointer)
- Draft:
  - **On-disk or on-wire format is the in-memory struct:** a raw `sizeof` read and write means a field reorder, a type change with the same size or a String member silently misreads or persists a pointer (MeshCom D1-04/CONF-struct-blob: only two marker bytes, `FLASH_STRUCT_VERSION` and a size check guard it; D1-04-COMPAT: the compat struct is an on-disk format that must not be tidied; neo-97: String fields in a schema walk; W3-BLE: BLE image negotiated by length only; R3-12: `double` to `float` in arrays redeclared by hand as `extern` in two files links silently at the wrong width, and a raw `/mheard.dat` changes layout; CA-NVS/audit#91: init flag is a boolean, not a schema version). Fix: a keyed record codec with per-key defaults, a frozen versioned struct for external images with `static_assert` on size and offsets (131 offsets in `s_ble_settings_v1`), migration fixtures per release tag (FORMAL-02-W1), and a reorder test that must give identical results (test_settings_roundtrip). *Check:* grep every `fwrite`/`memcpy` of a settings struct; require a version field, a CRC or length check, `static_assert(sizeof(...))` and a reorder test; confirm both platform structs are one definition or a tested twin (OPT-D8: 14 ESP32-only fields).
- Grep: `sizeof\(meshcom_settings\)|sizeof\(s_meshcom` ; `extern .*mheard`
- Flags/tools: `static_assert(sizeof/offsetof)`; round-trip test with reordered members; a lint comparing every extern declaration to its definition

### S-20 New field and member names are the persistence contract
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 15 | Yield: medium
- Evidence: F-06/K-14 (renaming a member or key silently resets the value; keys at most 15 characters); F8-2d (getString without default overwrote node_call with an empty string on first boot); K-15 (new field = four places); W3-PERSIST-ONLY (25 NVS-only keys invisible to GET /config.json); W7-II-TYPO (ENABLE_MCU811 typo for MC811 nobody tests); D1-04 (a "not in flash" divider stale); DR-12/DR-13 (struct written twice and drifted by 23 rows)
- Draft:
  - **A name is the contract; a typo or rename is a silent fallback to default:** ESP32 NVS keys, X-macro members and JSON keys: a renamed or mistyped key falls back to default with no error (K-14: 4 key/member mismatches; four JSON keys bound to the other member, `node_ssid` is `node_ossid`), `getString()` without a default overwrites the in-class default (F8-2d), a member that is neither in the schema nor on the "deliberately not persisted" list never persists (DR-13), a stale "not in flash" comment (D1-04, CS-01/409) misleads reviewers, a macro typo (ENABLE_MCU811, W7-II-TYPO) is never tested. Persist-only keys are invisible to the export/diff used in upgrade proofs (W3-PERSIST-ONLY: 12 of 17 had no read-back). *Check:* one schema row per member (K-15: member with default, schema row, store default equal to struct default, member-gate test); lints on key length, duplicate key or member, and "every PERSIST field covered or exempted"; a read-back probe for every persist-only row; `#ifdef` names checked against definitions.
- Grep: `getString\(`/`getInt\(` without a default argument; `ENABLE_[A-Z0-9_]+` names that appear in only one file
- Flags/tools: `static_assert` on 15-character key limit; settings_schema_lint, test_settings_members (member-level fail-closed gate by offsetof/sizeof)

### S-21 Sentinel collides with a valid value, or a clamp eats the sentinel
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 17 | Yield: high
- Evidence: W3-NODEPOWER / neo-12 (CFG_POWER_NOT_SET -20 outside the valid range; decode clamps it to board minimum); w3-4 (max_hop_text default 0 clamped to 1 before sanitize; node pinned to one hop instead of four); up#1132 / TXP-RAK-180 (two unset markers, 0 and -20; RAK sent -20 dBm); up#891/up#895 (TX power at or below 0 stored but reset to default at boot); R3-03 (OneWire_GPIO 99 as default); RTC-3 (refresh gate lacked the never-written = 0 sentinel)
- Draft:
  - **In-band sentinel for "unset" meets a range check or a second sentinel:** the escape value lies outside the declared range, so a clamp at decode or a load-time check replaces it (MeshCom node_power -20 clamped to the board minimum, W3-NODEPOWER, neo-12; max_hop_text 0 clamped to 1, w3-4; `txpower <= 0` is a valid user value but the load check treats it as unset and resets it, up#891/up#895), two markers mean "unset" in different layers (0 and -20: up#1132, TXP-RAK-180, resolve_tx_power handles both), a magic pin 99 skips the validity test (R3-03, up#1186), a code carved out of a `default:` case (neo-44: `--setctry 7` MAN reset to EU), `-1` as unknown clock (AU-22 `ck=`), a never-written 0 (RTC-3), a zeroed struct meaning enabled (test_zeroed_struct_is_enabled), and an in-band ring sentinel (C-12). *Check:* for every setting with a default outside its range (grep `CFG_ESC`, `NOT_SET`, `= -1`, `= 99`) trace every decoder, clamp and sanitiser; require a separate "is set" flag or an escape value the range includes; test the factory-fresh node on both platforms and the sentinel round trip. Sweep rule: list rows whose struct default is outside the declared range.
- Grep: `NOT_SET|CFG_ESC|has_esc`; float sentinel finder from the census: `grep -rnE '\b(f[A-Za-z0-9_]*|node_[a-z_]*|[a-z_]*lat|[a-z_]*lon|[a-z]*temp[a-z]*)\s*(==|!=)\s*-?[0-9]+\.[0-9]*f?\b' src` (31 hits per census)

### S-22 Default or first-boot constant with a special meaning wrong, or never re-applied after update
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 20 | Yield: high
- Evidence: TRK-03 (T-Beam first-boot 0x0035; comment says GPS but 0x0020 is TRACK; since V4.21); HL-02 (struct default node_wifion true, NVS load default false; virgin node boots with WLAN off); up#1152 (node_maxv default 4.2 V on a 2S 8.1 V pack; BAT-01 rejects the pack every boot); b426a5c1-EA (default row, unknown codes, MAN and fresh settings used a 32-symbol preamble); up#715 (contrast 0 on a fresh node; display dark); TRACK persisted default (updates never re-apply defaults)
- Draft:
  - **Default wrong or inconsistent between struct, loader and platform:** the first-boot value, the struct default and the loader's missing-key default differ (HL-02: true vs false; AUUX-22-25: mode default must be `MC_PLATFORM_DEFAULT` because the COMMON block reaches nRF52; up#340: default EU instead of EU8; up#715: contrast 0; up#940/up#1152: battery maximum for 1S on 2S boards; RF-EU-RETIRE-01/b426a5c1: default preamble 32) or the constant does not mean what its comment says (TRK-03: three sites, tested at bit level since). A default placed in `init_flash()` runs every boot and overwrites the user (default TZ moved to the clear branch, 614f1b36). A corrected default does not repair nodes that already stored the old one (TRACK in NVS on T-Beams first booted on V4.21..V4.29c; stale bits: F-12). *Check:* for each default, compare the struct initialiser, the loader fallback, the nRF52 and ESP32 values and any "first boot" mask; decode masks bit by bit against the names; ask what the node does after the update before anyone types a command (F-12) and whether a migration is needed for nodes holding the old default; run a factory-fresh test on every board class.
- Grep: `FIRST_BOOT|first.*boot|node_sset *\|=`

### S-23 Setter unit or range differs from consumer, import, sanitizer or platform
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 13 | Yield: high
- Evidence: up#1353 / 7424f241 (WiFi TX power default 60 in 0.25 dBm unit times 4 cast to int8_t is -16; ESP-IDF rejected it; error unchecked); CJ-01 (postime bounded 0..1440 but setter stores seconds; import rejects the file; test value 30 hid it); OPT-D14 (freq MHz vs Hz, bw kHz vs index, cr 4/N vs index on two platforms); CS-01 (import range wider than the boot clamp; an imported value silently reset next boot); WIRE-06 (sendNodeSetting writes LORA_CR 6 and BW 250 where nRF52 stores indices); up#1186 (--postime 3600 did not survive reboot on RAK)
- Draft:
  - **The same setting has two units, ranges or scales on different paths:** setter, schema, import, boot clamp and consumer each carry their own bounds (CJ-01: minutes vs seconds; DOC-04-VALID/CS-01: import accepts `node_bw` 0..500, sanitiser only {0,125,250,500}; up#1186: setter bounds disagreed with schema; SETTER-FIXES: `--ptime` fallback 15 min was 30 h; 7424f241: 0.25 dBm unit times 4 then a cast to `int8_t`), or platform twins keep the same key in different units (OPT-D14/D3-05/WIRE-04/WIRE-06: `node_cr` index on nRF52, denominator on ESP32; UK coderate 4/5 vs 4/6, up#1349). Fix shape: schema ranges are the setter limits, one apply helper that clamps and casts last, error logged. *Check:* for every numeric setting write a table setter range, import range, sanitiser range, consumer unit and type; test with a value at each bound and above the narrowest type (a test value of 30 hid a bound of 1440); check `esp_err_t` results of the apply call.

### S-24 Flag bits reused, mis-masked or reinterpreted across builds
- Home: §20.1 Settings Schema Versioning
- Status: extends (add bit recycling, masks wider than the field, 16-bit clamp on import, downgrade behaviour)
- Rows: 14 | Yield: high
- Evidence: AppLink-staleBits (reused bits sset2 0x0010/0x2000: old nodes boot with AppLink on); CHG-02 (sset3 bit 0x0001 was bMHONLY; all 16 bits taken; decode clamps to 0..65535 so a bit above 15 becomes 65535 on downgrade); NBR bit layout (same sset4 bits meant KISS/TCP on one branch and NBR on another); CMD-BMX (--bmx off mask 0x7FEF cleared NOPMOTHER 0x8000 and saved it); NBR-migr (old NBR bits reread as KISS bits: KISS on, TX on, no auth); K-12 (a settings bit is never free)
- Draft:
  - **A "free" settings bit is not free:** old nodes keep the bit set in flash, so a default-off feature on a recycled bit is on after update (MeshCom K-12/F-04: 0x2000 was `--checkmesh`; 0x0010 was `bGPSDEBUG` for 2.5 years; sset3 0x0001 was `bMHONLY`; AppLink on after update if `--passwd` set; T114 starts dark from 4.35p with checkmesh on; CHG-01/CHG-02), the same bits mean different things on two branches so a node moving between builds reinterprets them (NBR bit layout; NBR-migr and sset4 migration removal: a KISS/TCP node with TX on and no authentication, KISS-OLD-MATRIX), a 16-bit mask clears a neighbour (CMD-BMX 0x7FEF cleared 0x8000, `--gateway pos`/`--netconsole off` masks 0x7EFF/0x6FFF cleared the marker bit 15), a clamp turns a bit above 15 into all flags on after downgrade (CHG-02). *Check:* before using a bit run `git log -S"0x2000"` over the history; check every `&= ~mask` literal against the field width; markers stay inside the import range; new features take a keyed member rather than a bit (WX-01: sset2/3/4 have no free bit); a security-relevant bit never takes the default of an old meaning; migrations that flip a feature on get an `#error` tripwire.
- Grep: `node_sset[0-9]* *(&=|\|=)` with a literal mask; `0x7[0-9A-F]{3}`

### S-25 Shadow bool mirrors a persisted bit; boot restore missing on one platform
- Home: §16.3 Settings Concurrency
- Status: covered (only new evidence; M6 and §16.3 carry the pattern)
- Rows: 8 | Yield: medium
- Evidence: STATE-28 (~94 update sites; bGATEWAY forced false at boot without clearing 0x1000); GPS-AUTOSYM-01 (nRF52 boot did not restore the sset3 0x1000 autosymbol bit; ESP32 did); GW-02 (--wifiap on clears bGATEWAY without heyGatewayChanged); 1830d8ed-autosym (nRF52 restore block lacked the bit; same class for bWXDEBUG, bINA226ON); test_sset3_restore (pinned by source text)
- Note for the orchestrator: the catalogue marks the concrete STATE-28 example as REFUTED (--info contradicts flash) while the epic stays open; keep M6 as it stands and add GPS-AUTOSYM-01 (restore block missing on one platform) as the confirmed instance.

### S-26 Platform twins diverge in code, fields or defaults
- Home: §17.6 Duplicate and Divergent Implementations (DRY Safety)
- Status: covered (only new evidence)
- Rows: 7 | Yield: medium
- Evidence: PING-NRF-01 / b3b2bf0b (nRF52 ping loop ran endless without --ping start; fixed with shared ping_budget.h); TM-39 / CTY-01 (nRF52 internet path lacked the per-country case and fell to the OE default); OPT-D8 (nRF52 struct lacks 14 ESP32-only persisted fields); up#1280 (RAK4631/T114/T-Echo ignored --ping stop and --pingmax); D3-05 (country table: values legitimately differ; golden files per platform)

### S-27 Load-time validation: stored values trusted (corruption, out of range, NaN, wrong bound)
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends (§16.2 asks for CRC and fall-back to defaults; add plausibility on load and per-field sanitisers)
- Rows: 12 | Yield: high
- Evidence: TM-32 / up#57,#661 (any stored node_power/freq/bw/sf/cr except the sentinel went to the radio; value 1 bricked a node on every interface, RAK recovery by erasing flash); up#1115 1.10 (nRF52 raw struct without terminator: strlen over-read); SENS-05 (DHT type 15 loaded, outside {11,22}); G10 (active map set clamped to compile-time count, not discovered count); W3 nan/inf (NaN accepted); CS-01 (hop limit 0 from a missing key)
- Draft:
  - **The load path checks structure, not content:** a marker, size or CRC passes, then out-of-range values reach the radio (TM-32: power 1, frequency, bw, sf, cr), a numeric field with an unterminated string is read with `strlen` (up#1115: `sanitize_cstring` over 35 fields), a missing key yields 0 and the node sends with hop limit 0 (CS-01/test_settings_sanitize), NaN or inf passes a float field (settings-migration), an enumerated field takes a value outside its set (SENS-05: sanitiser not called on load; G10: persisted `node_map` 3 with two sets builds path "/0/0/0.png"). A brown-out can corrupt settings and crash the node (up#661). *Check:* every load path calls a sanitiser that knows range, enum set, NUL termination and finite-ness per field, and pin and radio parameters are repaired only when electrically unusable (test_pin_policy); fall back to the sentinel, not to a clamp edge; add a test that loads a deliberately corrupt blob. Check the clamp bound is the runtime count, not a compile-time one.
- Flags/tools: fuzz the settings loader; round-trip proof jobs (finite check); `sanitize_*` called from every load path (ESP32 NVS does not use `decode()`)

### S-28 Save result ignored, silent overflow, partial decode accepted
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends (§16.2 asks for write-error checks; add silent buffer overflow in encode, debug-gated diagnostics, accept-on-partial)
- Rows: 11 | Yield: high
- Evidence: OPT-07 / w3-1 (worst case 4036 B of a 4096 B buffer; encode all-or-nothing; 234 save_settings call sites ignore the return; DO_DEBUG 0 hides the message); W3-OVERFLOW-UNREACH (branch declared unreachable from a defaults-only worst case, later disproven); W3-DECODE-ACCEPT (truncated store leaves defaults and reports a normal read); W3-sanitize-masks (boot sanitiser masked the loss of integer fields); RM-NVS-01 (RM node save fails on E22, silent); ESP32-BLE-QUEUE-CREATE (xQueueCreate result unchecked)
- Draft:
  - **A persist step can fail and nobody hears about it:** `save_settings()` has 234 call sites and none reads the result, encode overflows silently when a buffer is sized on a defaults-only estimate (the measured worst case strings full and doubles at `%.17g` was 4036 B of 4096; cap raised to 8192), diagnostics compile out with `DO_DEBUG 0`, a decoder "never fails as a whole" so a truncated store reads as a success and is then written back over everything (W3-DECODE-ACCEPT: accept only if fields_set > 0 and node_call non-empty), a repair step restores the visible fields so the loss is masked (W3-sanitize-masks: compare the full export, not the sanitised subset), the NVS partition fills (RM-NVS-01: about half full, node blob needs about 5 entries). *Check:* every persist call returns a result and the loud path (log with raw `Serial.printf`, status line, `--info` NVS usage) is not behind a debug macro; size buffers on a measured worst case with every field at maximum; any decoder reports a count and a minimum sanity gate; check the result of `xQueueCreate`, `begin()`, `esp_err_t` apply calls.
- Grep: `^\s*save_settings\(\)\s*;` (return ignored); `xQueueCreate\(` without a following null test

### S-29 Atomic write: temp-and-rename failing, no commit marker, two-slot validity
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends (adds commit-marker and rename false-negative lessons; no power-loss row exists beyond RM store)
- Rows: 8 | Yield: medium
- Evidence: rm-storage-4 (temp-then-rename onto an existing small file failed on every save on one board); lfs-rename-false-negative / W3-RENAME-FN (lfs_rename reported failure after performing the move; retry failed on the missing source); W3-RENAME-FAILED (rename failure still occurring; free space hypothesis); rm-storage-3 (validity by trailing LF; order by numeric max); RM-contract-C1 (two-slot selection, every single bit flip rejected, real power cut not covered)
- Draft:
  - **Atomic update depends on a primitive that fails or lies:** write-temp-then-rename onto an existing small file failed on every save on LittleFS (rm-storage-4: remove-write-flush-close-readback chosen), `lfs_rename()` reported failure after performing the move, so the retry failed on the missing source and logged a false migration failure (W3-RENAME-FN/lfs-rename-false-negative: verify destination bytes on failure and skip the retry), validity inferred from a trailing newline (rm-storage-3: use magic, version, sequence, CRC32). *Check:* the store has a commit marker (magic, sequence, CRC) written last; the reader picks the newest valid copy; on a primitive failure verify the effect before retrying; test with a fault injector at every write step (a fake FS that matches the real append semantics) and measure free space against the metadata the rename needs.

### S-30 Text format written by one libc and unreadable by the parser (printf length modifier)
- Home: NEW SECTION "Settings write paths, defaults and persistence formats" (place after §16)
- Status: new
- Rows: 1 | Yield: high
- Evidence: W3-NANO-PRINTF (newlib-nano without `_WANT_IO_LONG_LONG` emitted "ld"/"lu" for every integer field; encode returned the right count; loss surfaced one reboot later; host libc and -Wformat cannot see it)
- Draft:
  - **A persisted text format emitted with a length modifier the target libc lacks:** `%lld`/`%llu` on nRF52 newlib-nano printed the conversion tail literally, so every integer field was stored as `ld` or `lu`; the write and rename succeeded, RAM stayed correct, and the loss appeared at the next boot (MeshCom W3-NANO-PRINTF). Host tests and `-Wformat` pass because the host libc supports the modifier. *Check:* a persisted or wire text encoder uses a plain decimal encoder, not printf, for 64-bit values; a byte-pinning test compares the encoded bytes against a golden file on the target libc; a lint rejects `%ll`/`%z`/`%j` and `%f` in firmware that links nano (nano_printf_lint.py in the fork); a boot-time read-back after the first save.
- Grep: `%ll[du]|%l?l?[ux]|%z[ud]|%j[ud]` in encoder files; `printf.*%f` on newlib-nano targets

### S-31 Persisted value outlives what it describes, or crosses a downgrade
- Home: §20.1 Settings Schema Versioning
- Status: extends (adds downgrade-reconfigure-upgrade, stale companion files, state written outside settings)
- Rows: 12 | Yield: high
- Evidence: W3c-F2 (downgrade, reconfigure, upgrade rewound the msg counter: stale counters file older than the legacy blob was taken); W3-KEYED-WINS (stale keyed-store file from a dev image next to a newer legacy blob wins on downgrade-to-official then upgrade); P1 (finished ping series left pingtime persisted; silenced own HEY across reboots); GWRX-srvip (--srvip RAM-only but --gateway on persisted; a reboot brought up a gateway on the real server); F-13/up#1285 (an "already installed" lock survives a downgrade and blocks the same release); timezones (stored DST rule strings go stale)
- Draft:
  - **State that survives longer than its meaning:** a flag or counter persisted without the thing that gave it meaning (P1: pingtime persisted while the series count was 0; GWRX-srvip: gateway-on persisted but server address RAM-only; an update-guard or counter written outside settings and not cleared by a flasher downgrade: F-13, up#1285), two stores that can disagree after downgrade-reconfigure-upgrade (W3c-F2/W3-KEYED-WINS: record the blob's CRC and force migration when it changed; W3c-F3-4: "no CRC recorded" must mean "dev image"), a rule string that politics invalidates (timezones.md). *Check:* for every persisted flag ask "what clears it" and "what if its companion is not persisted"; build the matrix upgrade, downgrade, reconfigure, upgrade across the last two layouts, and assert the monotone counters never go backwards; state written outside settings is handled by older and newer firmware (REVIEW.md F-13).

### S-32 State kept in plain RAM is lost on reset
- Home: §13.2 Crash Recovery and Logging
- Status: extends
- Rows: 5 | Yield: medium
- Evidence: 33f3d446 (T-Beam 1W "seen charged" flag in plain RAM; after auto-update, WDT or panic reset the UVLO guard stayed disarmed for the whole uptime; fixed with RTC_NOINIT plus magic); M7 (RAM-only DM outbox lost on any reboot with no FAILED notice); INS-05 / loop breadcrumb (breadcrumb must validate, report once, clear on deliberate reboot)
- Draft:
  - **State needed across a reset sits in plain RAM, or survives where it should not:** a guard flag lost on WDT, panic, auto-update or button wake (33f3d446: RTC_NOINIT with a magic value, cleared only on power-on), an outbox with a delivered/failed/open promise lost on any reboot (M7: soften the guarantee or give a boot notice), a breadcrumb that reports a section after a deliberate reboot (INS-05: clear before `ESP.restart()`; validate the magic; report once). *Check:* for each guard or promise ask which reset types it must survive; use RTC memory with a magic and validity check; deliberate reboots clear the post-mortem record.

### S-33 Boot and OTA verdict machines: effect before check, verdict not latched, status shown stale
- Home: §10.2 OTA Rollback Protection
- Status: extends
- Rows: 5 | Yield: medium
- Evidence: SB-07 (identity rejection came after esp_ota_set_boot_partition succeeded; boot pointer not undone); TM-49 (partition switch after a partial image; late disconnect retracted an earned verdict); AU-21-rev1 (TLS heap failure not using a download attempt; retry every 10 min forever); safeboot ota_state.h (app_valid refreshed only at boot; box stays beside "Update installed"); au-ux#5-9 (status priority hides a staged image)
- Draft:
  - **The OTA and boot state machine commits before it has checked:** the boot pointer is switched and only then is the image identity rejected (SB-07: dead path removed; TM-49: switch only after verification), a late stale-generation disconnect retracts a verdict already earned (TM-49: latch the verdict, ignore stale generation), a failure class consumes no attempt so a retry loops forever (AU-21-rev1: `lowheap_tls` token consumes an attempt), and the status shows a stale validity next to a success message (safeboot ota_state.h, au-ux#5-9). *Check:* order is verify, then commit, then report; every failure token states whether it consumes an attempt and maps to a GUI state; the completion handler fails closed (an incomplete upload is reported as incomplete, not as a client disconnect); refresh derived status after every transition.

### S-34 Factory reset and wipe: too wide, too narrow or a no-op
- Home: §16.2 NVS/Flash Persistence Safety
- Status: extends (§16.2 says factory reset must clear all NVS; add the over-wipe side and a reset that is a no-op)
- Rows: 10 | Yield: high
- Evidence: neo-14 / W3-FLASHRESET-FORMAT (nRF52 `flash_reset()` called `InternalFS.format()`, deleting every BLE bond and unpairing every phone; downgrade safety net comment false); N-12 / F8-2c (`--cleanflash` a no-op on nRF52: `init_flash_done` early return, old RAM copy written back while the log said cleared); F8-2b (clear_flash runs but init_flash is not re-run; stale RAM copy saved); rm-storage-6 (saved node keys must wipe with settings, not with counters); RM1 counter (high-water mark must not be cleared by clear_flash; change the password after a wipe)
- Draft:
  - **Reset scope wrong in either direction:** a reset that formats the whole filesystem erases bonds, keyed store, counters (neo-14, w3-2: remove own files instead, format only as fallback), a reset that logs "cleared" and writes the old RAM copy back because the init-once flag stays set (N-12, F8-2b/c, up#1102 4.9), saved secrets that survive a settings wipe or counters that must survive it (rm-storage-6; RM1 counter high-water mark: replayed frames become valid again after a chip erase unless the password changes), message counters kept by decision so ids are not replayed (W3c-F3-4). *Check:* list every store (settings, keyed store, counters, bonds, RM nodes, caches, update state) and state per store whether `--cleanflash`, a version mismatch and a downgrade wipe it; after a reset force a re-read from flash and assert the RAM state equals defaults; test the reset on both platforms.

### S-35 One flag, key or field serves two meanings
- Home: §19.3 Enum and Boolean Type Safety
- Status: extends
- Rows: 5 | Yield: low
- Evidence: ALT-35 (bDisplayDirty conflated "display dirty" with "button pressed"); ea425785-F1 (KISS retry-cap key lacked the client message number; distinct messages shared a bucket); up#1115 4.8 BP-02/BP-03 (queued= used index distance as depth; phantom queued=19 drove an 8-minute refusal episode); up#1213 (node_hamnet_only bool could not express four modes; --setinet on wrote 0); CR-02 (replay high-water mark shared by all senders; a stale low mark never re-syncs)
- Draft:
  - **A state variable describes two things or two entities:** one bool for display dirty and button press, one cap bucket for distinct messages, a ring index distance read as occupancy (the txring invariant: index distance is not depth, C-12), one boolean for a four-way mode, one replay mark for all senders. *Check:* for each flag list its readers and what each means by it; per-sender or per-message keys include the id; counts come from occupied slots, not index arithmetic.

### S-36 Timer or counter updated on one branch only
- Home: §17.5 millis() Wraparound Safety
- Status: extends
- Rows: 3 | Yield: medium
- Evidence: up#298 (BattTimeWait = millis() inside the tx_is_active block, so the interval ties to TX state); up#778 (nRF52 main loop lacked the else branch: iReceiveTimeOutTime never set, RX_TIMEOUT_FIRE never fires; stalled SX1262 silent 46 s; ESP32 had it); CLK-01-F1F3 (free-running clock lost ticks; frozen on non-main pages)
- Draft:
  - **A timestamp or deadline refreshed in only one branch:** the update sits inside the branch of an unrelated condition (up#298: `BattTimeWait` inside `tx_is_active`; up#778: no `else` setting `iReceiveTimeOutTime` when the TX queue is empty, copied from ESP32 only afterwards). *Check:* for each timer, list the branches of its block and confirm the refresh runs on every one, outside conditions that are not its trigger; compare with the platform twin (S-26).

### S-37 UI shows the stored value where the effective value differs (or the reverse)
- Home: §26.1 Persist vs. Apply
- Status: extends
- Rows: 6 | Yield: medium
- Evidence: RAK-NETMODE-P0163 (--info prints "NETWORK Mode:WiFi" on RAK Ethernet because node_netmode is printed); ESP32-ETH-DNS (web DNS field shows active, not own value; static branch selected by node_ownip alone); test_batt_info (legacy path never read fBattFaktor; --info showed factor 0.0000); up#166 (absent BMx280 stored on and reported "on" in --wx); SENS-01 (humidity presence decided from config flags, not detected chip); up#1133 (--gateway srv dl ignored outside HAMNET; by design, operator trap)
- Draft:
  - **Status text reads the configuration, not the running state:** `--info`, the web page and the app echo the stored setting (netmode, DNS, battery factor, sensor enable flag) while the effective value comes from another variable or from detection (RAK netmode printed WiFi on Ethernet; BMP on stored for an absent chip reported "on" and rescanned every boot, up#166/up#232; SENS-01: flags only select the I2C address). *Check:* for each status field name the source of the shown value and the source the consumer uses; show both when a precedence rule exists (stored vs effective); tests assert the status for the unset and fallback case.

## Part 2: Top patterns

**1. A latch set in an IRQ or poll path with no clear on every exit leaves the node deaf or mute until reboot.** RX-DEAF-01 copied an nRF52 `OnHeaderDetect` line into the ESP32 TX-gate poll: the poll set `is_receiving`, `checkRXRead` returned while it was set, and only a successful read cleared it, so one hit kept the node deaf (TX still worked). RX-DEAF-02, SILENT-FREEZE-RAK (CAD flags stuck, 14 h freeze) and CAD-SPINLOOP (doTX false, 51 s silence) are the same shape. *Check:* for each busy/receiving/CAD flag list every setter and every clearer; restart, timeout, abort and error exits must clear it with the timer re-arm in one critical section; add a flag-age watchdog. -> S-02 (§15.1)

**2. The version that wipes the settings is not the layout version.** `clear_flash()` compared `FLASH_VERSION`, a release date, so every update erased callsign, WLAN and sensors of every node although no struct changed (88, neo-11, FLASH-VER-RESET); designs that add a field and bump the version repeat it (B1, dm-store-F7). *Check:* find what the reset compares; new fields get their own keys with defaults; an upgrade test from the last release must keep callsign and WLAN. -> S-18 (§20.1)

**3. One setting, many doors, one gate.** The production lock covered the console command only; LoRa `{SET}` (unauthenticated broadcast: hop limits to 0..7 on every node), config import, the nRF52 BLE blob, the boot load and the web spectrum page wrote settings directly (PROD-LOCK-BYPASS, PROD-LOCK-SET, 6d7eb0ff/R1). *Check:* enumerate every writer of each setting and confirm one normaliser runs before every `save_settings()` and at boot, with a test per door. -> S-14 (new section)

**4. A startup default or sentinel collides with a valid value.** The unset TX power -20 sat outside the valid range, so decode clamped a factory-fresh RAK to the board minimum; a second marker 0 meant unset elsewhere; `txpower <= 0` valid for the user was reset at boot (W3-NODEPOWER, up#1132, up#891/895); max_hop_text 0 clamped to 1 (w3-4). *Check:* list settings whose default lies outside the declared range; trace every clamp and sanitiser; test the factory-fresh node on both platforms. -> S-21 (new section)

**5. Durable state in a short shared ring, or a hook nested in the lookup that ages out.** Delivery ticks and the outbox ack stop were tied to `own_msg_id[20]`, which every own frame rotates: ticks vanished, and the ladder kept transmitting after an ack and reported a failure (N-37/WEB-04, dm-s1-F1). *Check:* for each ring list producers and rates; no correctness-bearing state in a ring whose turnover at peak rate is shorter than the state's lifetime; hooks do not depend on the entry. -> S-05 (new section)

**6. Persist per event wears flash; persist never replays ids.** Every `node_msgid++` called `save_settings()` (about 20 NVS puts or a full remove and rewrite per send); dropping the counter from the schema made ids restart at 0 and replay into neighbour dedup rings (dm-store-F5b, W3-MSGID, W3-MSGID-HWM). *Check:* high-water mark every N, advance and write back at load, crash-point test; no `save_settings()` in RX or per-frame paths. -> S-17 (§16.2)

**7. A feature nested in an unrelated guard silently never runs.** `kissStop()` inside the service guard kept an unauthenticated port open; the scheduler inside `if(bRadio)` stopped six of seven jobs on radio-less nodes; DHCP retry inside `if(bGATEWAY)` (F3, D1-10-BRADIO, ETH-02). *Check:* for each start/stop/retry call read the enclosing conditions; test each feature in the minimal configuration. -> S-04 (new section)

**8. A persist call whose failure nobody hears.** 234 `save_settings()` call sites ignore the return; encode overflow at 98.5 percent of the buffer silently reverted settings at reboot, with diagnostics behind `DO_DEBUG 0`; a boot sanitiser then hid the loss (OPT-07/w3-1, W3-sanitize-masks). A `%lld` printed "ld" on nano-newlib and only the next boot noticed (W3-NANO-PRINTF). *Check:* persist results are read and reported on a loud path; byte-pin the encoded format on the target libc. -> S-28, S-30

## Part 3: Proposed new sections

- **"Latches, gating and reset: state lifecycle"** (place after §15.4). Scope: how flags, latches, one-shots and init order go wrong in the main loop and the boot sequence. P-ids: S-04, S-05, S-08, S-09, S-10, S-11. Intro: Most state-machine bugs in the MeshCom history were not missing switch cases but state that is set on one path and not cleared on another, a service nested in an unrelated block, or an order of init steps nobody enforced. Audit each flag by listing every setter and clearer, and each service by reading the conditions that enclose its start, stop and retry calls.
- **"Settings write paths, defaults and persistence formats"** (place after §16). Scope: what happens between the user typing a value and the node reading it back after an update. P-ids: S-14, S-20, S-21, S-22, S-23, S-30. Intro: A setting has many writers, a default, a unit, a range, a name that is also its storage key and a stored format. The bugs sit where two of these disagree, and none shows in a green test run on one board with a fresh flash.
- Existing sections extended without a new one: §15.1 (S-02, S-03), §15.2 (S-06), §13.1 (S-07), §16.1 (S-15), §16.2 (S-16, S-17, S-27 to S-29, S-34), §16.3 (S-25), §20.1 (S-18, S-19, S-24, S-31), §26.1 (S-12, S-37), §26.2 (S-13), §26.3 (S-01), §17.5 (S-36), §17.6 (S-26), §19.3 (S-35), §10.2 (S-33), §13.2 (S-32).

## Part 4: Unassigned

- Rows that do not fit a state or settings pattern:
- 63 `regression-offene-punkte-20261003` (from: archive-other-2): EXT-UDP restore sent `--extudpip` with an empty argument and the firmware read stale buffer content past the terminator; this is argument parsing (input topic), not settings lifecycle.
- 159 LOGAN-window (from: campaigns-1): log-analysis tool model, not firmware.
- 160 BOARD_HAS_PSRAM removal (from: campaigns-2): closed as by design; build-flag topic.
- 179 N-09 (from: catalogue): `while(true);` hangs re-verified as dead code inside a block comment, severity withdrawn; contradicts audit#58 and CA-WHILETRUE (from: archive-defects-1/2) for the ESP32 radio init sites (the t-deck-pro file is the dead one); spot-check.
- 194 DOC-02 (from: changelog): help parity and a U+2212 paste trap; documentation and input topic.
- 262 up#155 (from: issues-1): abort() while serial console connected, cause not stated.
- 265 up#257 (from: issues-1): boot loop after a day, cause not stated.
- 267 up#339 (from: issues-1): `--showI2C` hangs without module, cause not stated.
- 273 up#582 (from: issues-2): RAK4631 hang after the first message, cause not stated.
- 335 up#1277 offen (from: prs-2): T-Deck Plus freeze on SEND POS, cause not proven.
- 345 up#1328 RAM-WSP-01 (from: prs-2): memory (parameter table to flash); wrongly tagged CONFIG-PERSIST.
- 372 node_utcoff / no TZ rule (from: rca-2): missing feature (DST), design finding; the timezone setting side is partly in S-31.
- 410 lv_conf.h dead (from: rest-2): build-config drift topic.
- 434 GPIO-01 Part B test (from: suites-2): describes a spec for a pure state machine, no defect.
- Spot-check list: 189 and 411 STATE-28 (catalogue says the concrete --info contradiction was REFUTED; the other row says open); 259, 260 (up#62, up#118, causes inferred: stale settings after upgrade); 444, 445 (found: bench (inferred)); 224 (cause partly inferred); 40 and 229 and 7424f241 (the same WIFI-TXP-01 defect reported by three gatherers, counted separately); 5 and 43 (B1 twice), 24 and 297 and 400 (the same FLASH_STRUCT_VERSION-wipe lesson in three documents); 64 and 103 (TM-17 twice with two different mechanisms); 148 and 72 (BL-07 twice).

## Part 5: Coverage ledger

rows in topic file: 464; assigned: 450; unassigned: 14; patterns: 37 (new 12, extends 23, covered 2)
