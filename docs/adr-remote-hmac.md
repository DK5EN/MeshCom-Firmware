# ADR: Authenticated remote management over LoRa (RM1, HMAC-SHA256)

**Status:** Accepted, implemented (issue #1189)
**Date:** 2026-10-05, updated 2026-12-25
**Wire format:** `docs/architecture/11-wire-format.md`, section "RM1 command DM"
**Commands, replies and sender rules:** [`rm1-commands.md`](rm1-commands.md)

## Context

No command that arrives over LoRa is authenticated today. Any node in range can send a text frame,
and the firmware acts on a small set of control payloads by shape alone (`{SET}`, `{CET}`, `{ping}`).
The one remote-switching precedent, `{MCP}` (finding N-01, password check fixed 2026-12-23), carries a password in the clear
inside the frame and a 3-digit check derived from the frame's own message id. Anyone who hears a
single frame can replay it. It is a weak precedent and is not extended.

Operators of unattended nodes (mountain sites, solar relays) need a way to reboot, query and toggle
a node over the mesh when the internet path and the BLE/WiFi surfaces are not available. The
requirements:

- authenticated: only a holder of a shared secret can cause an effect,
- replay-safe without a clock (a RAK without Ethernet and a Heltec without GPS or RTC may have none),
- a closed, small command set that cannot reach credentials or flash wipe (firmware update only
  through `upd`, see Allowlist),
- runs on ESP32 and nRF52, in the loop task only (no crypto, no printf and no flash write in RX context
  on nRF52),
- legal as amateur radio traffic: the frames stay readable.

## Decision

RM1 is a direct message (DM) to the exact own call with a plaintext command and a 64-bit
authentication tag.

- **Tag:** the first 8 bytes of HMAC-SHA256(K, canonical string), sent as 16 lower-case hex
  characters.
- **Key:** `K = SHA-256(node_passwd with trailing spaces stripped)`. `node_passwd` is `char[15]`, at
  most 14 characters, space padded.
- **Counter:** a decimal counter 1..4294967295 in every command, strictly greater than the node's
  persisted high-water mark. Counter 0 is reserved for `sync`.
- **Allowlist:** closed and compiled in (below). Everything else is rejected, whatever the tag.
- **Plaintext plus tag:** command and reply are readable on the air. The tag authenticates, it does
  not encrypt. This is deliberate and follows amateur-radio law: no encryption, no obscured meaning.
  Every public description of RM must state this.
- **Where accepted:** DM to the exact own call, never group or broadcast.
  Accepted over LoRa and from the server side of a gateway, see "Path and transport". `RM1 ` DMs are excluded from store-node custody
  (`mboxClassify`), so they never occupy a mailbox slot.
- **Enable:** `--remotemgmt on|off` (default off) and a non-empty `node_passwd`. Otherwise an `RM1 ` DM is
  ordinary text, shown and forwarded like any other DM.
- **Execution:** the receive hook (`rmTryQueue` in `lora_functions.cpp`) only copies the text into a
  2-slot queue (`rm_queue.h`, cross-task lock, drop newest). `rmDrain()` in the loop task parses,
  verifies, executes through a fixed table of literal console strings (never the received text), and
  sends a tagged reply DM. Replies (`RM1 <ctr> ok|err ...`) are recognised by `rmIsReply()` and shown
  to the operator, never queued as commands.

### Wire format

```
command  RM1 <ctr> <cmd>[ <args>] <tag>
reply    RM1 <ctr> ok <status> <rtag>   |   RM1 <ctr> err <reason> <rtag>

canonical (command) = "RM1|"  dst "|" src "|" ctr "|" cmd [" " args]
canonical (reply)   = "RM1R|" dst "|" src "|" ctr "|" result
```

`dst` is the managed node's full call as configured, `src` is the sender call from the frame. Binding
`dst` stops replay against a sibling node that shares the password; binding `src` ties the reply
address. The reply tag lets the operator's client verify that the node answered. Examples and test
vectors are in `docs/architecture/11-wire-format.md` and `tools/tests/remote_cmd_vectors.json`
(48 command, 39 reply and 17 refusal vectors, reproduced by the C++ host test).

### Allowlist

`reboot`, `status`, `sendpos`, `sendtrack`, `sync` (no arguments); `gps`, `track`, `display`,
`led`, `gateway`, `mesh` (`on|off`; `led` on a board without an LED pin replies `err unsupported`, and `err pinbusy` while OneWire/DHT
owns the shared pad (T-Beam GPIO4), `off` included; its state is never persisted and is off after boot); `txpower <n>` (0 to the board maximum); `setout <a0..a7|b0..b7>
<on|off>`; `chgled [auto|on|off]` (PMU charge LED, `err unsupported` without an AXP chip; the bare form reads the effective
mode as `ok chgled=<mode>[ rm]`, `rm` marking an active override; an override is not persisted, deep sleep and the next console
write restore the stored mode, and the BLE `CHGLED` key keeps reporting the stored value during an override);
`net` (no arguments, read-only network summary); `upd` (read) / `upd check` / `upd go <tag>` (auto-update, `err unsupported`
without it). The extended read and write commands (`radio`, `sens`, `txq`, `mbox`, `maxhop`, `mh`, `name`, `atxt`, `pos`)
and the rest are described in the command reference, `docs/rm1-commands.md`. Never reachable, whatever the tag: `cleanflash`, `ota-update`, `dfu`, `deepsleep`,
`setcall`, `passwd`, `webpwd`, `btcode`, `setssid`, `setpwd`, `wifiset`, `updrepo`, `updchan`,
`autoupdate`, `rm`, `stor`, and any argument containing `--`, `;`, `{` or `%`. `updchan` is refused
as a command name; builds with `MC_AU_DEV_CHANNEL` (the fork releases) set the update channel with
`upd chan prod|dev`.

### Verdicts and markers

`rmCheck()` returns one verdict per command. All rejects are silent on the air (no oracle, no reply
storm); the node prints a serial marker `[RM];reject;<verdict>` and counts it for `--info`
(`RM: on strict=off ok= rej=`). The per-sender lockout and the receiver rate limits
only arm with `--rmstrictsecurity on` (`node_rmstrict`, default off); with the flag off only the correctness
checks (format, allowlist, HMAC tag, replay counter) reject, and nothing is counted as a strike.

| Verdict    | Meaning                                                                                                                            | Reply        | Counts for lockout    |
| ---------- | ---------------------------------------------------------------------------------------------------------------------------------- | ------------ | --------------------- |
| `ok`       | valid tag, counter above the mark, allowlisted, rate ok: execute                                                                   | tagged reply | no                    |
| `cached`   | same counter and same tag as the last accepted command within 10 min                                                               | cached reply | no                    |
| `sync`     | valid `sync`: `ok ctr=<hwm> v=<version>`, never moves the mark                                                                     | tagged reply | no                    |
| `format`   | syntax error: a parse failure in `rmDrain()` (statistic only) or inside `rmCheck()`                                                | none         | parse: no, check: yes |
| `tag`      | HMAC mismatch                                                                                                                      | none         | yes                   |
| `replay`   | valid tag, counter at or below the mark and not the cached command                                                                 | none         | no                    |
| `refused`  | valid tag, but not on the allowlist, bad arguments or forbidden characters: answered `err blocked` / `err range`, counter consumed | tagged reply | no                    |
| `blocked`  | a `sync` with a valid tag that carries arguments                                                                                   | none         | yes                   |
| `rate`     | valid tag, but less than 10 s since the last accepted command or `sync`                                                            | none         | no                    |
| `lockout`  | RM1 locked for 5 min                                                                                                               | none         | no                    |
| `disabled` | empty `node_passwd` (the hook already drops `RM1` DMs when `--remotemgmt` is off)                                                  | none         | no                    |

Other markers: `[RM];ok;ctr;<n>` and `[RM];fail;ctr;<n>` (command accepted, execution succeeded or
not), `[RM];cached;ctr;<n>[;suppressed]`, `[RM];sync;ctr;<hwm>`, `[RM];reboot`,
`[RM];init;hwm;<n>`, `[RM];hwm_save;failed`.

### Rate limit and lockout

Both limiters and the lockout are active only with strict security on (`node_rmstrict`, default off).

- At most one accepted command per 10 s (`RM_RATE_MS`). `sync` has its own limiter of 60 s and neither sets nor
  obeys the command limiter (a captured `sync` would otherwise block commands with every replay). Without strict
  security the node still answers at most one `sync` and one cached reply per 10 s, as an airtime guard.
- After 3 counted rejects within 90 s the node ignores RM1 for 5 min (`RM_REJ_LIMIT`,
  `RM_REJ_WINDOW_MS`, `RM_LOCKOUT_MS`).
- **The lockout is per sender** callsign-SSID, whatever path the frame took (6 senders tracked). One sender's wrong
  frames never lock another, so junk under foreign calls cannot block the operator. The callsign is not
  authenticated: frames sent under the operator's own call still lock that call. The lockout therefore does not
  throttle key guessing (a guesser changes the call); the 64-bit tag does not need it.
- **A valid tag with a stale counter is rejected but not counted.** A valid tag is not a guess; counting it locked
  out a right-key sender whose frames arrived out of order, and let anyone lock a node by replaying one frame.
  `/rmstatus` `lock` means "at least one sender is locked".
- **Rate rejects do not count.** A rate reject needs a valid tag, so it is not an attack signal.
- **Parse failures do not count.** A text that does not parse never reaches `rmCheck()`; `rmDrain()`
  only bumps a statistic.
- **Accepted denial of service:** with strict security on, three junk DMs per 5 min under the operator's own call,
  to the exact own call and with well-formed `RM1` syntax, keep RM unavailable for that call. RM fails closed. The
  operator waits or uses console, web or Bluetooth.

### Replay handling

- The counter must exceed the persisted high-water mark. A captured frame is useless after execution.
  A command that got no reply may never have reached the node and then stays valid until the node
  accepts a higher counter: after "no answer" send any newer command, for example `status`. A `sync`
  does not do that.
- **Lost-reply recovery:** the same counter with the same valid tag within 10 min (`RM_CACHE_MS`)
  re-sends the cached reply and does not execute again. The cache is RAM only. At most one cached
  reply per 10 s, so a sniffed valid frame re-injected inside the window cannot turn the node into a
  reply amplifier (suppressed replies print `[RM];cached;ctr;<n>;suppressed`).
- **Mesh relay copies:** the cache and the dedup ring are RAM. A relayed copy of an already executed
  command that arrives after a reboot (typically after a `reboot` command) finds the counter at or
  below the mark and is a `replay` reject.
- **Counter loss on the sender:** `sync` (counter 0) returns the node's mark; the operator's client
  stores the counter per target.

### Counter persistence

The mark is written to flash **before** the command executes, so a command that crashes or reboots
the node cannot stay replayable. It lives outside the settings record and outside the config JSON:
a settings restore, a config import or a BLE settings write can never rewind it.

- **ESP32:** Preferences namespace `Counters`, key `rm_hwm` (UInt), next to `node_msgid`. The
  namespace is deliberately not cleared by `clear_flash()`.
- **nRF52:** two slot files `/rm_hwm.a` and `/rm_hwm.b` in InternalFS, decimal plus LF. Each save
  removes and rewrites the slot that holds the smaller value, so the other slot always keeps the
  previous mark; load takes the maximum of the readable slots. **No rename:** the shared
  temp-then-rename helper (`writeFileAtomic`) failed its rename onto an existing small file on every
  save on the RAK4631 (bench 2026-10-05, `rename_failed_twice`), while an in-place write with
  read-back verification is reliable. A torn write lacks the trailing LF and is ignored on load, so
  it loses at most the newest mark, and the command whose mark did not reach flash is not executed.
- **Failed save fails closed:** the node replies `err storage` and does not execute. The sender
  retries with a higher counter.
- **After a flash wipe change `node_passwd`.** A chip erase or an nRF52 filesystem format resets the
  mark to 0; frames captured earlier would be valid again under the old key. A new password
  invalidates them.

## Consequences

- **`node_passwd` is the key.** It is shared with the net console (TCP 2323) and the KISS
  challenge-response, and it is exported in clear in the config JSON (operator decision 2026-08-30).
  Whoever reads a config export can send RM1 commands. This is accepted and goes into the release
  notes. A separate RM key would need a new setting and a separate provisioning path.
- The tag is 64 bits and the counter 32. Online guessing at LoRa rates is not feasible; offline guessing of a weak `node_passwd` from one captured
  frame is. The password should be long and random. There is no key stretching: the key is a single
  SHA-256 of the password.
- The sender's `src` is spoofable. The tag binds it, so a spoofed `src` needs the key anyway; who may
  send is "any call holding the key".
- Same-key replies are unencrypted and contain the node status (`status` shows version, uptime,
  battery, heap, gateway and mesh flags).
- Crypto is the portable `src/hmac_sha256.h` (no mbedtls, no allocation, FIPS 180-4 and RFC 4231
  tests) on both platforms. The three existing mbedtls sites (console, KISS, external radio glue)
  are untouched.
- Not covered: commands that change credentials.

## Path and transport

- A command is accepted over LoRa, with or without the server flag, and from the server side of a gateway node
  (`rm_rx_gate.h`). The tag and the counter authenticate it wherever it travelled. A rule keyed on the server flag
  does not work: a gateway sets it on every frame it relays over RF. A frame that arrives on both paths runs once
  and may get the cached reply a second time. Wrong-key frames can reach a node from the internet side too.
- An `RM1 ` DM has no `{NNN` suffix and gets no DM acknowledgement, whatever its origin. A command is repeated on
  the 40 s ladder until the reply is heard, a reply goes on air once (`src/loop_functions.cpp`).
- Commands and replies are readable on the public server and in the mcmap archive, including `mh`, route and count
  replies. `pos` answers only while a position is set; `pos 0 0 0` clears it and stops the beacon.
- Names and APRS texts set remotely are checked against an allowlist that refuses and never alters, and all node
  pages escape settings and over-the-air text.
- A command result has at most 108 characters, its arguments at most 39. Every reply passes `rmSanitizeResult()`.
  There is no capability token in the `sync` reply.
- **The sender's budget** (2 unanswered commands, 10 once a reply under the current key verified) falls back to 2
  after two sends in a row without a verified reply: a target with a new password answers nothing.

## Alternatives rejected

- **TOTP (RFC 6238, an earlier proposal).** Needs a trustworthy clock; the target nodes may have none
  (no GPS, no RTC, no NTP), and a wrong clock silently locks the operator out. A 6-digit code is
  guessable inside a 30 s window; a shared secret in Base32 needs a separate provisioning path
  (QR, web field, NVS keys). No sender state means no replay protection inside the window. Also
  never implemented. A counter plus HMAC needs no clock and binds the code to the exact command.
- **Extending `{MCP}`.** Password in the clear in the frame, check derived from the frame's own id,
  replayable. The check itself is fixed since 2026-12-23 (N-01), these limits remain.
- **Encrypted commands.** Not permitted in amateur radio.
- **Not counting unauthenticated rejects.** Removes the DoS surface and the brute-force limit
  together. Rejected.
