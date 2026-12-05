# C3 Validation of external input: patterns

Source: `/tmp/audit-research/w2/C3-input-validation.rows.md` (246 primary rows, 0 secondary). Rows have no unique ids (UP-06, PT-01-x, CS-04, EXT-03, WEB-PIN-01 appear in two to three gatherers); where an id is ambiguous the evidence clause says which. Row counts are rows whose primary pattern is this one; rows cited as extra evidence elsewhere are not counted twice. "census" means a live-code observation from `census-numeric`, not a confirmed defect.

---

## Part 1: patterns

### C3-01 Validation at one entry point only; other paths to the same value bypass it
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - LRF-1: ping target checked on console only; JSON import, BLE v1 import, live BLE write, boot load, manual `{ping}` accepted groups; 20% of cluster TX airtime
  - LRF-1b: nRF52 live BLE write called save_settings without sanitize (scout found the bypass)
  - neo-107: web tempoffset wrote float unchecked, bypassing the console range check
  - 220 (rest-2, BLE blob): nRF52 settings blob wrote every field unchecked; boot checked radio params only
  - GW-CALL-01 (plans row): BLE setter skipped checkRegexCall and stored a call every receiver drops
  - DRY-01 test_node_position: serial, BLE 0x70/0x80 and RM each had their own range check; BLE accepted lat 95
- Draft:
  - **One value, several doors, one validator:** a setting is validated where the developer first met it (console command), while the same field is also written by web setparam, config JSON import, BLE settings blob and live BLE write, remote command, a LoRa-borne `{SET}`, and the boot load of stored values. Every door that skips the check turns the check into decoration (MeshCom LRF-1 five paths for the ping target, LRF-1b, neo-107 web temperature offset, 220 BLE blob, GW-CALL-01 BLE call setter, DRY-01 latitude with three private range checks, VIA-01 and EXT-03 console-only list/IP checks, up#1281 pin deny list only on `--windpin`, WX01-C4 web windpin/windcal). *Check:* for each persisted or radio-affecting field, grep every writer of the variable and of its NVS key (not the command name) and list the doors: console, web, BLE (ESP32 and nRF52 separately), JSON import, RM, `{SET}`, EXTUDP, boot load, mc-chat/proxy backends. All must call one shared validator, and the boot load must sanitize again. Add a test that drives every door with one out-of-range value.
  - **Backends must agree, not only the firmware:** limits and filters enforced in the node but not in the proxy, chat backend or GUI produce silent rejects at a different layer (CHARS-01-backends: proxy TX unfiltered, no 150-byte check; R4-allpaths; L-05). *Check:* the rule is written once (table or header) and each sibling implementation is diffed against it.
- Grep: `grep -rnE 'node_[a-z_]+\s*=' src --include='*.cpp' | grep -vE 'node_.*==' ` then group by variable; `grep -rn 'save_settings' src` to find writers that skip a sanitize call
- Flags/tools: native test that feeds the same hostile value through every setter path (golden corpus with 999999, NaN, empty, 300-byte string)

### C3-02 Setter range, import range and boot clamp disagree
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - TS-01: setter accepted any float while JSON restore clamped -50..50; corpus left +999999 C offset
  - 221 (rest-2): config import ranges (postime 0..86400, ptime 0..1800, pingmax 0..100) far wider than setters
  - postime/gpsdebug row (archive-other-2): JSON bounds in config_json.h contradict firmware (minutes vs seconds, 0..2 vs level 3)
  - prodlock-2: `--ptime` fallback `30*60` is seconds, timer multiplies by 60000 (30 h), typo `--ptime 200` disables telemetry
  - TM-32: corrupt flash struct fed out-of-range values to setOutputPower; nRF52 char fields unterminated
  - APRS-0386: atxt storage 39 bytes, web maxlength 25 UTF-16 units, wire cap 25 bytes
- Draft:
  - **Three copies of one range:** the setter, the importer/backup restore and the boot-time sanitizer each carry their own bounds, units and fallbacks, and they drift (TS-01, neo-60, postime/gpsdebug JSON bounds, 221 import ranges wider than setters with old backups still importable, prodlock-2 seconds constant used as minutes, up#497 button GPIO and BT code range wrong, up#866 and up#632 TX-power and coding-rate ranges wrong for one chip, FH-setters/e4edffc8 `--ptime` fallback 30 h instead of 15, up#57 invalid RF power stored and node unreachable, APRS-0386 three different text limits). Symptoms: the value changes silently at next boot, or a restored backup re-creates a state the setter would refuse. *Check:* each bounded setting has one definition (min, max, unit, default, sentinel) used by setter, JSON import, BLE blob, load-time sanitize, the loop that consumes it and the web `min/max/maxlength`. Test: every setter min-1, min, max, max+1 compared against the import and the boot sanitizer; a stored out-of-range value after load must be repaired and logged, not only clamped by the consumer.
  - **Unit in the name, unit in the test:** seconds vs minutes vs 0.25 dBm vs index (prodlock-2, WIFI-TXP-01 in notes). *Check:* constants carry the unit in their name; one test per timer converts the stored value to the real period.
- Flags/tools: native test iterating a table of (setter command, import key, struct field, boot sanitizer) with min-1/max+1 values

### C3-03 Junk coerced, clamped, truncated or silently dropped instead of rejected; sentinel eaten by the clamp
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - gps-F6 / up#1125: out-of-range `--setalt` clamped to 0 and written into config
  - 91 / POSTIME-177: values under 300 raised to 300, else branch set every value from 300 up to 0; no interval settable
  - R3-03: `OneWire_GPIO 99` fallback taken unchecked by the driver on one path, rejected on the other
  - TD-26: 9-char destination not treated as DM, text silently went out as broadcast
  - R3-empty: a message empty after sanitising must be dropped on every path (MCProxy published it empty)
  - rm_text (suites-3): allowlist refuses and never alters
- Draft:
  - **Coercion hides the error:** an out-of-range or unparseable value is replaced by the nearest legal value, 0, a fallback or a truncation, stored, and reported as set (gps-F6, up#1125 altitude to 0, POSTIME-177 clamp then else-branch to 0, TD-26 invalid destination becomes broadcast, 19 rm-M1 password truncated, CHARS-01-backends empty text consumed a message id). A coerced 0 is often itself valid (txpower 0, pin 0, mboxpurge slot 0). *Check:* each setter has the contract "reject with a reason, previous value stands"; grep for `if (x > MAX) x = MAX;` followed by a store and for `else x = 0`. Review R3-empty: text that is empty after sanitising is dropped on every path and consumes no id.
  - **Sentinel inside the clamp range:** a "none/unset" sentinel (0, 99, -1, 255, "none", empty `{}`) outside or at the edge of the declared range is eaten by the range clamp or collides with a legal value (R3-03 pin 99 accepted by the driver while the runtime path rejects <=2, BP-M7 empty `{}` meaning `*`, pt01-getextern `none` sentinel collision, up#1135 power sentinel; notes only: W3-NODEPOWER, W3-SENTINEL-SWEEP where struct defaults lay outside the declared range and boot clamped them). *Check:* list struct defaults and sentinels next to the declared range of every clamped field; each default must pass its own clamp; a pin-number sentinel must be rejected by every consumer.
- Grep: `grep -rnE 'if\s*\([a-zA-Z_]+\s*>\s*[A-Z_0-9]+\)\s*[a-zA-Z_]+\s*=' src`

### C3-04 `sscanf`/`atoi`/`toInt` accepting garbage: no return check, empty as 0, trailing text, negative into unsigned, stale locals
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - D2-07: `--txpower abc` read uninitialised iVar and answered 16711680; first fix `iVar=0` made junk storable
  - F3-20: sscanf return never checked at 42 sites; five write GPIO pin numbers straight into persisted settings
  - WEB-D5: `toInt()` returns 0 for "abc" or empty; `msgstorePurge(0)` drops stored slot 0
  - 87 (census): `strtoul(...,NULL,10)` with no end pointer, "-1" wraps to ULONG_MAX
  - 88 (census): `%u.%u.%u.%u` into unsigned then `(uint8_t)`: "256.0.0.1" becomes 0.0.0.1, "-1" accepted
  - 85 (census): `atoi(args)` on RM arguments accepts "5x" and "" as 0, range check 0..48 passes pin 0
- Draft:
  - **Libc parsers are lenient by contract:** `sscanf`, `atoi`, `atol`, `toInt()`, `strtol` without an end pointer and `strtoul` accept a numeric prefix ("5x" is 5), return 0 for empty or non-numeric text, do not write the output on failure (leaving a stale or uninitialised local that is then range-checked and stored), accept a minus sign into an unsigned conversion (`%u`, `strtoul`: wraps), accept `0x`/leading-0 octal with `%i` or base 0, and overflow silently (F3-20 42 unchecked sites, D2-07, EXT-01 argument-less command reading bytes after the terminator, WEB-D5, WEB-D7 Content-Length "12abc", 56e99fe7 nine web setters, PROD-LOCK-SSCANF, up#1346). A census of the live code counted 32 `atoi/atol`, 20 strtol-family, 48 `toInt`, about 60 integer sscanf of which 13 of 24 judged were lax. *Check:* for every parse site ask five questions: is the return value (field count) compared with the expected count; is the whole string consumed (`%n`, end pointer, trailing-text test); is empty input rejected rather than 0; is a leading `-` rejected for unsigned targets; is the result range-checked against the real domain (and is 0 in the domain). Octal via `%i` and `strtol(...,0)` has no MeshCom instance; grep for it anyway. A fix of the form `int v = 0; sscanf(...)` is wrong when 0 is legal (D2-07 first fix).
- Grep:
  - `grep -rnE '\bsscanf\s*\(' src` (census: 79-85 sites, 43 with unchecked return)
  - `grep -rnE '\b(atoi|atol|atoll)\s*\(' src` (census: 32)
  - `grep -rnE 'toInt\(\)' src` (census: 48)
  - `grep -rnE 'strto(l|ul|ll|ull)\s*\([^,]+,\s*(NULL|nullptr)' src`
  - `grep -rnE '%i' src | grep -E 'scanf'`
- Flags/tools: cppcheck `invalidscanf`; `-Wformat=2` does not flag an ignored scanf result, add `-Wunused-result` via `__attribute__((warn_unused_result))` wrapper

### C3-05 Floating-point input: `nan`, `inf`, exponent, hex float, decimal comma, and the undefined cast that follows
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 14 | Yield: high
- Evidence:
  - up#1346 1.1 / APRS-POS-RANGE-01: `sscanf("%lf")` on air accepts 1e99, inf, nan; `(int)(lat/100.0)` is UB; found by formal check
  - --utcoff (census): `%f` into node_utcoff accepts nan, inf, 1e30; later `(int32_t)(utcoff*3600.0)` UB in three files
  - 35cff994: `-0,5` stored as 0 and reported set; web maxlength 3 did not fit `-0.5`
  - 3139a4d6-nan: NaN/inf loaded from flash would reach the APRS encoder
  - t-deck-pro setup (census): `toDouble()` of "48,26" silently truncates to 48; southern/western values dropped
  - up#1208 1.2: any lat/lon stored (123, 400), NaN not rejected
- Draft:
  - **Float text is a typed attack surface:** `%f/%lf`, `atof`, `strtod`, `toFloat()`, `toDouble()` accept `nan`, `inf`, exponents (`1e99`), hex floats and a numeric prefix; a decimal comma ends the parse ("48,5" reads 48, "-0,5" reads -0 and is stored as 0); no write on failure leaves the old value but the command reports success (--utcoff, --maxv, t-deck setup lat/lon/utc, t-deck-pro setup, scan_text OTA position, WEB-D10, WEB-OFFSET, APRS-EXP-01, 35cff994). A NaN or huge value is then cast to an integer, which is undefined behaviour (`(int)(lat/100.0)`, `(int32_t)(utcoff*3600.0)`, `(int)fval`), and builds with `-Ofast`/`-ffast-math` fold `isnan()` away so the guard silently stops working. Values read back from flash or an old backup need the same test (3139a4d6-nan). *Check:* every float parse reads into a local, checks field count and full consumption, rejects non-finite (bit test, not `isnan`, on `-Ofast` envs: grep `Ofast|ffast-math` in `platformio.ini` and variants), range-checks before any cast, and decides on the decimal comma explicitly (convert `,` to `.` or reject; one shared helper). Test inputs: `nan`, `inf`, `-inf`, `1e99`, `1e-400`, `0x1p3`, `48,5`, `4 2`, empty, `.`, `-`, `5x`.
- Grep:
  - `grep -rn 'sscanf' src | grep -E '%[0-9]*l?[fgeF]'` (census: 17 sites, 11 without range or finite check)
  - `grep -rnE 'atof|strtod|strtof|toFloat\(|toDouble\(' src` (census: 32 hits, 20 live)
  - `grep -rnE 'isnan|isfinite|isinf' src` (census: 13)
  - `grep -rnE 'Ofast|ffast-math' variants platformio.ini`
- Flags/tools: `-Wfloat-conversion`; UBSan `float-cast-overflow` on the native env; host fuzz of the float parsers with the inputs above

### C3-06 A strict central parser exists but only one interface uses it
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - census-numeric note: `num_parse.h` (strict, tested) wired into web setup handlers only; console, T-Deck, T-Deck-Pro, APRS tag decode and RM still use scanf/atoi/atof/toInt
  - 83 (census): strict helpers (settings_store, cmdArgLong, atolSat, rm_sender_policy, num_parse) next to 13 of 24 judged lax sites
  - FORMAL-02-7a test_num_parse: nine web call sites switched; behaviour change pinned against reference models
- Draft:
  - **The hardening helper is not the only door:** a fix introduces a strict full-consume parser (`num_parse.h` `mcParseInt/mcParseDec3`, `cmdArgInt`, `command_setters.h`, `checkViaList`, `pingTargetValid`) and wires it into the interface that produced the bug (web setup), while console, touch-UI setup pages, BLE, APRS tag decode, RM arguments and the older twin keep the lax form (census: `command_setters.h` itself states its family is lax by design; `aprsPosRawInRange` fixed lat/lon while the same loop's FLOAT/INT tag sscanf stayed unchanged). *Check:* after any "strict parser" fix, grep for the old call form (`sscanf`, `atoi`, `toInt`) and list the remaining sites against the helper; each remaining site is either converted or carries a written reason. Hardening a parser can break clients that rely on today's lax answer (WEB-gui-coupling): grep GUI scripts before tightening.
- Grep: `grep -rnE '\b(sscanf|atoi|atol|atof)\s*\(|toInt\(\)|toDouble\(\)' src | grep -v num_parse`

### C3-07 A guard and its executor parse the same input differently (look-alike characters, prefix match, header text, Content-Length, chained commands)
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - CMD-DASH-01 (f4af55b0, up#1292, up#1316 1.6): U+2212 or en/em dash instead of `--` answered "wrong command"; help text itself printed U+2212 (DOC-02-U2212)
  - WEB-D11: setparam value pasted into `--<cmd> <value>` and split on `--`; guard blacklists only `--update/--gpio`, so `setcall=X --reboot` runs a second command
  - WEB-token-in-referer / WEB-D4 / 34fb0a3b: route token anywhere in the header (Referer, query value) reached the wrong handler
  - b55b0fa2: parser and accumulator judged Content-Length differently; value past the 1023-byte window routed with content_length=12
  - D2-10: command match truncated input to candidate length, so `msgid` ran `msg`, `posx` ran `pos`
  - WEB-D7 / FORMAL-02-W6: `toInt()` accepts `12abc`; `indexOf` ends at the first NUL
- Draft:
  - **Guard and executor must use one parse:** a security or routing guard (X-MC guard, command blacklist, route test, auth) inspects the text with one rule while the executor re-parses the same text with another, so an input the guard calls harmless is run as something else. Instances: look-alike characters (U+2212, en/em dash vs ASCII `--`: guard compares bytes, user pasted from a web page or phone keyboard; notes: a look-alike dash also bypassed the X-MC guard), `--` or `&&` smuggled inside a setparam value that the executor splits into a second command (WEB-D11), prefix and substring matching (`symid` prefix without space, `msgid` run as `msg`, `strstr(":sto")` anywhere in a DM, D2-10, DM4-F5), route tokens searched in the whole header instead of the request-line target (WEB-D4, WEB-token-in-referer, 34fb0a3b, 40 `indexOf` branches), two judgements of Content-Length (WEB-D7, b55b0fa2: non-digit, duplicate and over-65535 values accepted by `atol`), scaffold answered 200 for unknown routes (85402a0b), and `equalsIgnoreCase`/`indexOf` that stop at an embedded NUL (FORMAL-02-W6). *Check:* find where the text is inspected and where it is executed; they must share one tokenizer or table (`command_dash.h`, `web_request.h`, `web_route.h`, `commandMatches` exact token). Fold look-alikes before the compare, at every entry, and make the guard over-approximate (refuse anything the executor might read as the forbidden thing). Tests: look-alike dash, `--` inside a value, route token inside Referer and query value, duplicate and signed Content-Length, NUL inside a header line, and a differential test of the old against the new router.
- Grep:
  - `grep -rnE 'indexOf\("(/|\?|&)' src/web*` (census of the old router: 25 `indexOf` branches, 14 `startsWith`)
  - `grep -rnE 'memcmp\(sVar' src`
  - `grep -rnE 'strstr\(' src | grep -E 'sto|ack|rej'`
- Flags/tools: ESBMC/CBMC harness on `web_request.h` with a reference model (done for the head parser); differential corpus test against frozen former code (FORMAL-02-W7b)

### C3-08 Positional parsing by `indexOf`/`substring`: -1 not checked, parameter order assumed, whole buffer searched
- Home: §22.2 REST API Input Validation (also §9.3)
- Status: extends (§22.2 lists structural vs substring JSON parsing; it lacks the `indexOf == -1` and parameter-order cases for query and header strings)
- Rows: 12 | Yield: high
- Evidence:
  - CS-04: `getparam` searched `/setparam/?` and cut from the `=`; whole read half of the web API dead, GUI never noticed
  - WEB-D2: no `=` makes `indexOf` -1, `substring(0,-1)` and `substring(0)` both give the whole string (`--setcall setcall`)
  - WEB-D3: `indexOf(" HTTP/1.1")` -1 becomes UINT_MAX and substring clamps to window end; HTTP/1.0 request swallows header into the message sent on air
  - B11 / 4bed08ab: `&message=` before `&tocall=` swapped the substring bounds; message sent to garbage destination
  - WEB-CR-BLANK-01: lone CR as unterminated last line sets `blank = 1`; open, pinned in tests
  - d090c380: request line with missing or other HTTP version or target not starting `/` was routed
- Draft:
  - **Hand-rolled query and header slicing:** `String::indexOf` returns -1 on a miss, and `substring(a, b)` swaps or clamps its bounds, so a missing delimiter, a different parameter order, a version-less request line or a lone CR does not fail but yields the whole string, the wrong field or a swapped range (CS-04, WEB-D2, WEB-D3, B11/4bed08ab, fba81154 `webserver=webserver`, WEB-CR-BLANK-01, d090c380, 56e99fe7). The error can be silent in both directions: a dead read path (CS-04) or text sent on air with raw CR/LF (WEB-D3). *Check:* every `indexOf`/`find`/`strstr` result is tested for miss before use; fields are read by name from a once-parsed request line, not by position; every parameter order and a missing `=` has a test returning 4xx; HTTP/1.0 and version-less lines are parsed or refused. Prefer one pure parser (`web_request.h`, `web_query.h`) with a reference-model fuzz.
- Grep: `grep -rnE 'indexOf\(|substring\(' src/web_functions.cpp src/web_setup.cpp` (then check each for `-1` handling)
- Flags/tools: byte-by-byte comparison of the pure parser against a reference model, boundary tests at the head cap edges (7/8/9 B)

### C3-09 Untrusted text reaching an interpreting sink: printf format, JSON, HTML, log line, APRS-IS line
- Home: §9.3 Input Validation on Web Endpoints (extends §4.2 for formats, §25.4 for logs)
- Status: extends (§9.3 lists XSS, JSON size limits and command injection as one-liners; M2 covers printf re-parse; JSON assembled with `printf`, double escaping, log-line forging and header-delimiter injection into APRS-IS lines are missing)
- Rows: 10 | Yield: high
- Evidence:
  - JSN-01-WEB: `{"%s":"%s"}` from percent-decoded query input; one quote breaks the response (open HIGH since code-audit-20260508)
  - JSN-01-EXTUDP: `strEsc` escaped, ArduinoJson escaped again; `serializeJson` bounded by `measureJson(doc)+1`, not `sizeof(buffer)`, message reachable by any LoRa peer
  - BP-H3: `[BP];nack;` log line printed raw `msg_text`; embedded LF or a fake `[MC-DBG]` forges markers
  - NET-12 / tz echo: node_call and MCP names unescaped in `value="..."` and `<title>`; `tzParse` accepts `<plaintext>`, echoed into the page
  - APRS-IS review finding 1: a callsign with header delimiters must never reach the line/login builders
  - C18 (quality, field): LoRa text reached `innerHTML` (stored XSS)
- Draft:
  - **Output encoding per sink:** text that arrived over RF, UDP, BLE or a query string is placed into a JSON document, an HTML page, a log line, an APRS-IS login/header, a CSV field or a terminal without the encoding that sink needs. JSON by `printf("{\"%s\":\"%s\"}")` breaks on a quote or backslash (JSN-01, up#1115 1.2); double escaping (strEsc plus serializeJson) shows literal `\"`; HTML echo of a stored value (tz echo `<plaintext>`, node_call in `value=`, LoRa text into `innerHTML`, XSS-0831) executes script on the operator's browser; a log line containing LF or a fake marker forges evidence for the parsers and the analysis tools (BP-H3); a header delimiter in a callsign injects a line into the APRS-IS upstream (review finding 1); `--debug csv` with unescaped semicolons on 15,783 of 25,645 captured lines (C-17). *Check:* list every sink that interpolates external text; each uses a serializer (`serializeJson` streaming, `htmlEscape`) or an allowlist, never string concatenation; the output buffer bound is `sizeof(buffer)`, not the document length; log lines are composed first and the sanitized body is logged. Add a test per sink with `"`, `\`, `<`, `%`, LF, NUL and a fake marker. Review each web page for `innerHTML`/`document.write` of node-supplied fields (see the existing M2 for the printf-format variant).
- Grep:
  - `grep -rnE 'printf\([^"]*"[^"]*\{\\?"%s' src`
  - `grep -rnE 'innerHTML|document\.write' src`
  - `grep -rnE 'value=\\"|<title>' src | grep -v htmlEscape`
  - `grep -rnE 'strEsc|htmlEscape' src`
- Flags/tools: `-Wformat=2 -Wformat-security`; lint that fails on `innerHTML` with non-escaped fields (the fork's lint had several bypass shapes; every bypass found is a must-stay-red test)

### C3-10 Code-point filter and sanitizer disagree between firmware, web UI, proxy and chat backends
- Home: §14.5 APRS Encoding/Decoding Safety
- Status: extends (§14.5 has length bounds but nothing on character sets, control characters, UTF-8 validity or bidi)
- Rows: 15 | Yield: medium
- Evidence:
  - CHR-01 (changelog / up#1115 2.1): control chars, overlong UTF-8, surrogates and bidi/zero-width chars passed through on RX and TX
  - CHR-03: UTF-8-only allowlist deleted legacy Latin-1 umlauts; "Gruesse" arrived as "Gre", an all-umlaut message arrived empty (field)
  - up#1177 / ZWJ-1177: U+200D dropped with the U+200B-200F range, emoji sequences split
  - L-05 / e3d916e8: firmware did not strip bidi isolates U+2066-2069 while MCProxy and mc-chat did
  - RX-13: raw 0x80-0xFF kept, C1 0x9B (CSI) reaches terminals (documented decision)
  - CHARS-01 utf8ascii: every non-ASCII char outside a short list returned 0 and was dropped
- Draft:
  - **Three sanitizers, three answers:** the firmware charset filter, the web GUI, the T-Deck display path, the proxy and the chat backend each accept, fold or strip a different set of code points. Gaps seen: bidi overrides and isolates (U+202A-202E, U+2066-2069), zero-width and format characters (and the opposite error, stripping ZWJ and splitting emoji), C0/C1/DEL and CSI, invalid or overlong UTF-8 and surrogates, legacy single-byte Latin-1/CP1252 bytes that a pure UTF-8 allowlist deletes, an unknown-character fallback that returns 0 and drops it, and a message empty after filtering (CHR-01, CHR-03, 138, ZWJ-1177, 175, 195 R3-codepoints, 199 L-05, 226 RX-13, 165 CHARS-01). *Check:* one code-point table drives every implementation; the filter is applied at both chokepoints (decode on RX, encode on TX) and on each sibling path; invalid sequences are dropped whole, not byte-by-byte; test vectors include a lone 0xFC, an overlong sequence, a surrogate, U+202E, U+2066, U+200B and U+200D inside an emoji sequence. Decide and document what a byte outside valid UTF-8 means (pass through vs drop) per sink; a terminal or strict JSON consumer is a sink (RX-13).
- Flags/tools: native corpus test over all sanitizer implementations (firmware, MCProxy, mc-chat) with the same vectors

### C3-11 NUL and control bytes inside length-delimited or JSON strings truncate the C-string view
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - FwJsonScan / up#1338 / 9696a3ba: a NUL or control byte in `browser_download_url` produced an accepted asset with an empty URL, so the URL used could differ from the one checked
  - PT-01-6: embedded `\u0000` in msg truncated the C-string pipeline; frame shipped shortened with no signal
  - up#1178 (percent decoder): `%00` could cut the C string; control chars now dropped
  - PT-01-3: record without closing `|` absorbed the whole 55-byte window incl. NUL padding
  - FORMAL-02-W6: `indexOf` ends at the first NUL, so a header line with an embedded NUL matches
  - pt01-getextern: NUL truncation pinned by a boundary test at combined maximum lengths
- Draft:
  - **A length-delimited string becomes a C string:** a JSON `\u0000`, a raw 0x00 or control byte in a JSON string value, a `%00` escape, NUL padding in a fixed field, or an embedded NUL in a header line is stored in a buffer that later passes through `strlen`, `strcpy`, `String`, `indexOf` or `printf("%s")`; the string is cut at the NUL while the validator saw the full length, so checked and used values differ (FwJsonScan, up#1338-b, 9696a3ba-nul, PT-01-6, up#1178 `%00`, PT-01-3, FORMAL-02-W6, up#1346 1.3). *Check:* decide per interface that NUL is an error, then enforce it at the decoder: a raw byte below 0x20 inside a JSON string is an error (RFC 8259); decoders reject or drop NUL instead of storing it; where a length is carried, compare `strlen(buf)` with the received length and refuse a mismatch; asset URL and name fields fail closed. Tests: NUL at start, middle, end, and inside an escape of every string field.
- Grep: `grep -rnE 'strlen\(|String\(' src | grep -E 'payload|body|json'` (then check NUL handling); `grep -rn '\\\\u0000\|%00' test`
- Flags/tools: BMC harness with symbolic bytes (fw_assets inductive step proves any length safe and fail-closed on NUL)

### C3-12 Byte length versus character length against a byte-limited frame
- Home: §14.5 APRS Encoding/Decoding Safety (also §4.3)
- Status: extends (§14.5 names "addressee 9 chars, text 67 chars" but not UTF-8 or UI limits counted in characters)
- Rows: 9 | Yield: high
- Evidence:
  - up#1249 2.1 / L-04: T-Deck limit 150 characters (up to 300 bytes); `sendMessage()` rejects over 160 B silently; T-Deck Pro snprintf could split a character
  - up#1178 send_message: fixed 150-byte cut sliced a multi-byte UTF-8 sequence
  - CHR-02-TRUNC: 25-byte comment cap counts bytes, can cut a sequence mid-way
  - APRS-0044: Track frame truncates atxt to 16 bytes, mesh position keeps 25 (unexplained)
  - #358 / up#1115: 48 emoji caused a reboot loop
  - APRS-TXT-02: setter clip 39 bytes splits UTF-8 while wire cap is 25 bytes
- Draft:
  - **Limit counted in the wrong unit:** a byte-limited frame (150-byte message, 25-byte APRS text, 9-byte addressee, 200-byte command buffer) is fed from a UI limit counted in characters or UTF-16 units (`lv_textarea_set_max_length 150`, HTML `maxlength 25`, Python `len()` and `text[:120]`), so national characters (2 to 4 bytes, emoji 4) overflow it; the truncation is then by byte, cutting inside a sequence (up#1249, up#1178, CHR-02-TRUNC, APRS-TXT-02, 167 APRS-0386, L-04, URLDEC-RELATED); and the operator is not told that text is cut on air. Different paths disagree on the cap (APRS-0044 16 vs 25 bytes) and an over-limit input reaches a lower layer that silently rejects (R4-allpaths). *Check:* every input path (web, app, console, T-Deck and T-Deck Pro keyboards, EXTUDP, remote command, message store) enforces the same byte budget as `sendMessage()`, shows the remaining bytes, refuses or truncates at a code-point boundary (`charset_utf8_safe_truncate`), never after a partial sequence; test with 150 two-byte characters, a 4-byte emoji at the cut, and 48 emoji in a row.
- Grep: `grep -rnE 'substring\(0,\s*[0-9]+\)|strncpy|set_max_length|maxlength' src`
- Flags/tools: UTF-8 boundary test at every truncation site (pure helper, tests fail before)

### C3-13 Length or field width taken from the wire and trusted; parser API takes no length
- Home: §4.3 Unbounded Input from External Interfaces
- Status: extends (§4.3 has stale-byte memcpy and VLA bullets; it lacks the API-shape rule "parser receives (ptr,len)" and the underflow of `len-2`)
- Rows: 9 | Yield: high
- Evidence:
  - F3-21 / BUG-07 (two gatherers): `readPhoneCommand` takes no length; every check trusts attacker byte `conf_data[0]/[2]`; `msg_len-2` underflows to 254/255; callers know the real length and discard it
  - CA-INPUT: BLE command data indexed `conf_data[ssid_len+3]` without length validation
  - BUG-10: `handleACK` copies 12 bytes with no `size>=12` gate; stale bytes forge a msg_id that cancels an unrelated retransmit
  - F11 (PR 1114): AX.25 address walk exits on the 10-address cap without extension bit; connected-mode frames misparsed
  - RX-11: `:rej` without `:ack` leaves `iAckPos=-1`, ID read from offset 3
  - TM-39/CONF-01: server CONF frames fixed by a shared TLV parser with strict length checks
- Draft:
  - **The parser trusts a length the sender chose:** a parser is given a buffer without its length, or checks only the first byte, so every bound is derived from attacker bytes (BLE `conf_data[0]/[2]`, `ssid_len+3` indexing, `len-2` underflow to 254/255 then used as a size, a fixed 12-byte ACK copy on any short frame reading leftovers of the previous packet, an address walk that stops at a cap instead of a terminator, a `-1` search result used as an offset, a missing optional byte falling back to the node's own value: c7fe948c). The caller usually knows the real length and drops it. *Check:* the parser signature carries the length (`(ptr,len)`/ByteSpan, like `phone_frame.h`, `ack_rx_core.h`); each fixed-offset read is gated by `size >= offset+width`; subtraction of header bytes is guarded against underflow; 0/1/max/max+1 length tests per command; a "token not found" result stops processing instead of becoming an offset. See M7 and H8 for the framing-width variant.
- Grep: `grep -rnE 'conf_data\[|msg_len\s*-\s*[0-9]|memcpy\([^,]+,[^,]+,\s*[0-9]+\)' src`
- Flags/tools: ESBMC/CBMC harness on the extracted pure parser (done for `phone_frame.h`, `udp_frame.cpp`, `ack_rx_core.h`)

### C3-14 Decoders that are lenient or asymmetric: no upper bound, missing delimiter fallback, any byte accepted as a token, dropped keys
- Home: §14.5 APRS Encoding/Decoding Safety
- Status: extends (§14.5 asks "malformed packets handled gracefully?"; the concrete classes below are not listed)
- Rows: 15 | Yield: high
- Evidence:
  - PT-01-1 (two gatherers): `decodeAPRSPOS` bail-out took any byte as hemisphere; 11-digit fantasy latitudes
  - PT-01-3: `decodeMHeard` case 1 absorbs the 55-byte window incl. NUL padding when the closing `|` is missing
  - audit#87 / CA-FCS (CA-FCS under C3-21): only the minimum frame length checked, no maximum
  - 106 appendHeySignalReport: appended to whatever payload arrived; hostile `@` packet unbounded
  - tdeck-F1,G09: `posrow++` with no cap on SD `/pos.dat` rows; PNG alloc unbounded against SD file size
  - N-32: encoder emits 17 keys, decoder reads 14; `/R= /U= /I=` silently dropped
- Draft:
  - **A decoder that accepts anything shaped roughly right:** missing upper bound (only a minimum frame size, `[0-9]+` unbounded), a state machine that bails out and then takes whatever byte sits at the cut-off as the next token (hemisphere, group byte, type byte overwritten on every scanned byte), a delimiter search without a fallback that swallows the buffer including NUL padding, an append that grows the payload by whatever arrived, a row or allocation count taken from a file or frame with no cap, an encoder/decoder key mismatch that silently drops fields, a tag search with no end anchor. Remote parsers also hit a trailing-data or fixed-buffer limit (tinyxml `strTELE_*`, chunked decoder, KISS deframer, release-list scanner). Rows: PT-01-1/2/3, 16 audit#87, 99, 164, 193 BOF-05 (heartbeat checks only the start of the packet), 231, 232, 234, 235, 236, N-32, PT-01 changelog. *Check:* for each decoder write the hostile-input list: truncated at every byte, overlong, control bytes, embedded NUL, missing delimiter, missing optional field, wrong enum token, count of zero and of max+1; each ends in a defined reject with state preserved (`decodeTinyXML` returns false and keeps state). Assert encoder keys equal decoder keys with a round-trip against literal wire bytes.
- Grep: `grep -rnE 'while\s*\(.*(len|size|count)' src/aprs_functions.cpp src/mheard*`; `grep -rn 'MAX_.*ROW\|posrow' src`
- Flags/tools: boundary tests per decoder; BMC with explicit length (PT-01 suites found real bugs on day one)

### C3-15 Value inside the type range but physically or logically implausible; no plausibility gate
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - GPS-02 (field): spliced RMC with lon 0.0 and date 2015.14.00 committed to settings and clock; `gpsData.valid` written, never read
  - gps-F5: garbage altitude (2.7 m) accepted at seed time
  - B-15: baud detection is bare argmax with no minimum count; floating RX pin reports a phantom baud rate
  - `--settime` (census): month/day 0 or 99 pass; uninitialised `tm_isdst` into `mktime`
  - TM-35 test_ntp_async: client-mode packets and nonsense timestamps must not set the time
  - up#1115 1.7: any byte accepted as hemisphere
- Draft:
  - **Parsed means valid, no more:** sensor or wire text is accepted once it parses (checksum good, digits present) without the cross-field plausibility test: null island, impossible date or month, altitude beyond physical limits, a baud rate chosen from noise with no minimum evidence, a time packet in the wrong mode, a time-sync string with month 0 or 99 (GPS-02, gps-F5, B-15, `--settime` census, TM-35). Such a value is then committed to settings and the clock and survives a reboot. *Check:* each committed sensor or time value passes a pure predicate (`gpsSamplePlausible`, `gpsTimePlausible`, `gpsDatePlausible`) with rejects counted; the gate tests the same sentence that supplies the value, not a neighbouring one; baud or mode detection requires a minimum count of complete valid-checksum frames; value ranges and enum tokens are listed per field.
- Grep: `grep -rnE 'setRTCNow|settimeofday|mktime' src`; `grep -rnE 'node_lat\s*=|node_lon\s*=' src`

### C3-16 Input-driven loop, wait or allocation without cap or deadline
- Home: §4.3 Unbounded Input from External Interfaces
- Status: extends (§4.3 has buffer limits, not time or iteration limits; also see §3.4)
- Rows: 4 | Yield: medium
- Evidence:
  - IDF-4: HTTPClient header lines without length cap or total deadline (update server or MITM); patch AE-01
  - web request parser (prs-2 row 190): no 408 on a stalled head or body, body read without WDT feed, unchained commands and long values accepted
  - up#1135 12: `--analog on` with pin 99 ran `analogReadRaw(99)` every 2 ms, hundreds of log lines per second
  - cbmc/web_request: head cap edges (7/8/9 B), `LINE_TOO_BIG` wipes buffers; `pass_parse_hdr` parked above 15 GB
  - notes (formal-libs, not rows here): MTU yields fragment size 0, loop forever in `tcpip_thread`; floor missing on an attacker-chosen parameter
- Draft:
  - **The input decides how long the loop runs:** a header reader without a per-line cap and total deadline, a body reader that waits for bytes without a watchdog feed, a wire-supplied MTU or length used as divisor or step with no floor (library review: fragment size 0 hangs the lwIP thread), a setting that arms a poll at 2 ms on a pin that cannot work (pin 99). A network thread stuck in an endless loop is a remote DoS; in the Arduino loop it is a watchdog reset. *Check:* every loop or wait driven by external data has a ceiling on iterations and bytes and a deadline (408 with the connection closed); wire-supplied lengths and step sizes are validated against a floor as well as a ceiling; invalid hardware configuration pauses the feature instead of polling. Where the library is prebuilt, use `--wrap` or an object override and verify with `nm` that it is linked.
- Grep: `grep -rnE 'while\s*\(.*(available|read|connected)' src | grep -v millis`; `grep -rn 'HTTP_MAX_LINE\|setTimeout' src`

### C3-17 Remote or unauthenticated trigger without a rate floor or amplification bound
- Home: §7.4 RF Denial of Service Resilience
- Status: extends (§7.4 covers RF DoS in general; the setting that multiplies the network load and unauthenticated triggers that drive TX are missing)
- Rows: 9 | Yield: high
- Evidence:
  - {SET} max_hop (SET-MAXHOP, 92, up#1102 1.17, 22): `sscanf` wrote hop count unchecked; `{SET}44;2;` makes every packet travel 44 hops (7-bit field, relay only decrements)
  - EXT-03 (four rows): Extern-UDP target 255.255.255.255 or subnet broadcast; every heard frame flooded the LAN (field)
  - LRF-1: ping target group 2025 every 60 s, 1529 pings, 8727 ACK forwards = 20% of cluster TX airtime
  - C18 (quality, field): `--sendpos`, button and unauthenticated EXTUDP telemetry had no rate floor, 25,146 beacons in 21 min
  - RX-07: source `*` with text `x{1` makes a victim broadcast `*:ack001` (reflection)
  - 141: `--pingtime` no floor, `--pingmax` unbounded
- Draft:
  - **Amplification parameters and trigger floors:** a field that sets hop count, repeat interval, target address or ping count multiplies airtime, and a trigger reachable without authentication (LoRa `{SET}`, EXTUDP telemetry, a spoofed `*` source, a stored target) fires TX with no floor. Instances: `{SET}44;2;` (92/SET-MAXHOP), broadcast or multicast EXTUDP target (EXT-03), ping target a group (LRF-1: 20% of cluster airtime), beacons from `--sendpos`/button/EXTUDP with no minimum interval (C18, FL-01/FL-02 in notes), reflection through a source that bypasses the callsign check (RX-07), RM request spacing (rm_sender_policy: 10 s spacing, 2 unanswered per 120 s). *Check:* for each numeric setting reachable from a remote frame, compute the worst-case airtime if the maximum is set; every periodic or triggered TX has a minimum interval enforced in the sender (`beaconShotAllowed()`), not in the setter; remote-writable fields are range-checked at the receiving handler and password-gated; broadcast, multicast, `0.0.0.0` and own-IP targets are refused with a reason (`extudp_target_check`). Test: send the largest legal and one illegal value and count frames per minute.
- Grep: `grep -rnE 'sscanf\(.*\{SET\}|max_hop' src/loop_functions.cpp`; `grep -rn 'beaconShotAllowed\|pingTargetValid' src`
- Flags/tools: airtime budget table per setting; INSTRUMENT rate counters in the bench suite

### C3-18 Callsign and address formats: regex, SSID, slash, case, special targets, truncation
- Home: §14.5 APRS Encoding/Decoding Safety
- Status: extends (§14.5: "callsign extraction bounds" only)
- Rows: 15 | Yield: high
- Evidence:
  - UP-06 (three gatherers): call regex `[0-9]+` unbounded, 119-char callsigns pass and reach `MAX_CALL_LEN 20` consumers
  - GW-CALL-01: regex has no `/`, `--setcall SV/OE3WFA` refused; BLE setter stores it and every receiver drops frames from it; `node_call char[10]` leaves no room for SSID
  - up#1149: `-01`, `-1`, `-0`, `-00` treated as different stations; regex must stay lax because it also validates senders
  - VIA-01 / up#1235: `--via` stored `DK8VW-P`; every path became `DK8VW-P,10`, nothing relayed; web setvia reported FAIL for lowercase though the value was taken
  - via-3.3b: membership test by substring `indexOf(node_call)` so `OE1KBC-71` triggers `OE1KBC-7`
  - RX-07 / 304414f1: `*`, `H`, `HG`, `TEST` whitelist also accepted as source callsign
  - TD-26: destination limited to 8 chars cut a call with SSID; 9 chars is a DM
- Draft:
  - **One callsign grammar, many edges:** the regex, the SSID range (0..99, no leading zero), the optional SSID (`-01` vs `-1`), a slash prefix or suffix (`SV/OE3WFA`), lowercase, a 9-character call with SSID, truncation into a short buffer (a truncated call names another station, SNF-D6 in notes), special target calls (`*`, `H`, `HG`, `TEST`) accepted as a source, and substring membership tests (`OE1KBC-71` vs `-7`) each lead to a different decision in a different file. Setter and receiver disagree (GW-CALL-01 BLE vs console; own call vs sender validation up#1149), and a list (`--via`, ping target, APRS-IS call) stored unvalidated breaks every outgoing path (VIA-01) or injects into a line (APRS-IS review). *Check:* list every callsign validator and compare accepted sets by a table test: `A1B`, 119 chars, `-0`, `-00`, `-01`, `-1`, `-99`, `-100`, `-P`, `a/b`, `SV/OE3WFA`, lowercase, `*`, `TEST`, 9 chars, 10 chars; the buffer is large enough for call plus SSID plus terminator; membership tests compare whole tokens; own call is canonicalised (`normalizeOwnCall`) while sender validation stays lax by design; special calls are valid as destinations only.
- Grep: `grep -rnE 'checkRegexCall|checkViaList|normalizeOwnCall|isSpecialTargetCall' src`; `grep -rnE 'indexOf\(node_call|strstr\(.*call' src`
- Flags/tools: shared validator cross-checked against `checkRegexCall` in a native test (ping_target suite)

### C3-19 In-band delimiters in free text collide with the protocol framing
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - m4 / DM-06 / F4 / SNF-3 / CHARS-01-brace: first or last `{` in user text is read as the ack marker; display cut, a garbage NNN acked, hash defined on the wrong string
  - DM4-F5 / F5: `strstr(":sto")` anywhere swallowed a DM containing `:sto`+3 digits
  - CHR-02: APRS separators `{ } : ; , /` in free text could break the frame
  - N-35: `#name` suffix not split from comment; comment cut at first space or 25 bytes
  - up#319: in a multi-command line the call gets a stray `&` prefix, the password a trailing space
  - up#511 / up#56: `#` truncated the web text; SSID beginning with `#` cannot be entered (cause not stated for up#56)
  - F9 / F12: `::text` yields `:::text`; any text whose prefix equals the addressee taken as preformatted
- Draft:
  - **Free text and framing share one alphabet:** the protocol puts markers inside the message text (`{NNN` ack tag, `:ack`/`:rej`/`:sto` tokens, `{ping}`/`{SET}` prefix, `#name`, `/R=` keys, `::` addressee form) and the receiver finds them by first-occurrence or substring search, so user text containing `{`, `:`, `#`, `&` or the marker string changes meaning: display cut at the first `{` ("Code {x} test"), a garbage ack id, a swallowed DM, a bogus ack-map entry, a comment parsed into the name field (m4, DM-06, F4, SNF-3, CHARS-01-brace, 6b94c253, DM4-F5, N-35, CHR-02, up#319, up#511, F9, F12). The rule that works: the marker is recognised only at its fixed position (trailing `{` plus 1..5 digits; tag at byte 9; end-anchored), every parser uses the same predicate (`msg_body.h`, `pnPayloadIsPn`), and the sender neutralises or refuses text that would collide. *Check:* grep every `strstr/strchr/strrchr/indexOf` over message text; for each, ask what happens when the user types the marker; add tests with `{`, `{x}`, `{123`, `x{1`, `:sto123`, `#`, `&` and a leading `::`, on sender, relay and each display (web GUI, T-Deck, OLED, mc-chat).
- Grep: `grep -rnE "strrchr\(.*'\{'|strchr\(.*'\{'|indexOf\(\"\{\"\)|strstr\(.*\":(sto|ack|rej)" src`
- Flags/tools: shared predicate header plus a differential test across LoRa, UDP, KISS and display paths

### C3-20 Percent-decoding: fixed-list decoder, double decode, `%00`, raw UTF-8, `+` vs `%20`
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - up#1178 / URLDEC-1173 / #1173 (three gatherers): decoder knew about 60 codes; Polish, Cyrillic and emoji went on air as literal `%C4%85`
  - same rows: `%25` decoded before later passes, typed `%28` became `(` (double decode); `%00` could cut the C string
  - URLDEC-RELATED: JS `decodeURIComponent` on raw HTML threw on every `%` and froze the panel
  - /rmsend (campaigns-2): decodes `%20` only, not `+` (Python urlencode); not a firmware bug
  - up#511: text with `#` truncated, not URL-encoded before sending (inferred)
- Draft:
  - **Decode once, completely, then validate:** a hand-written decoder with a fixed replacement list leaves unknown escapes literal and sends them on air; replacing `%25` before the other escapes decodes twice; `%00` truncates the string; `+` and `%20` differ between clients; the GUI side (JS `decodeURIComponent` on text with a raw `%`, unencoded `#` or `&` in a parameter) fails the other direction (up#1178, URLDEC-1173, URLDEC-RELATED, up#511, mc.js parameter row WEB-gui-coupling). *Check:* one single-pass decoder (`url_decode.{h,cpp}`) with an explicit policy for `+`, invalid escapes, `%00` and control bytes; the length check runs on the decoded length before copy (M8); validation (charset filter, command guard) runs after the decode, never on the raw text; the GUI encodes every parameter with `encodeURIComponent` and sends `charset=utf-8`. Tests: `%C4%85`, `%25%28`, `%2`, `%zz`, `%00`, `+`, a literal `%` in text.
- Grep: `grep -rnE 'decodeURLPercentCoding|url_percent_decode|decodeURIComponent' src`

### C3-21 Validation or integrity check ordered after the effect
- Home: §26.3 Ordering of Checks Relative to Effects
- Status: extends (§26.3 covers auth/CSRF after body copy; the integrity check after field extraction and the "validate target before running the command" cases are new)
- Rows: 5 | Yield: medium
- Evidence:
  - CA-FCS: fields extracted via String concat before FCS validated; only minimum frame length checked, no maximum
  - WEB-PIN-01 (three gatherers): `mcpout` ran `--setout` on an input pin or bad port before checking; answered returncode 0, now 422
  - 85 (census, filed under C3-04): RM `writeGpio` compares `want` to the stored pin after the command ran
  - A3b/A3c: the generic setparam row applied the beeper after a refused setter
  - 6afba162: `lastCheckEpoch` and `rec.ts` held garbage without a valid clock
- Draft:
  - **Check after use:** the frame checksum is verified after the fields are parsed into Strings, the target port after the command ran, the setter result after the generic row applied the setting, the clock validity after the timestamp was stored (CA-FCS, WEB-PIN-01, A3b/A3c, 6afba162, GPS-02 gate on the wrong sentence). The attacker or noise gets the parse, allocation and side effect before rejection. *Check:* trace each handler in order: length, integrity (FCS/CRC), authentication, syntax, range, target validity, then effect; a refused setter must stop the generic apply. A test that asserts no state changed after a refused request (returncode 422 and unchanged value).

### C3-22 Serial or UART input line: noise and control bytes become commands or TX
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 4 | Yield: medium
- Evidence:
  - SER-JUNK-01 (backlog-2 field, plus 96cd34be, serial_command, release-notes-archive): on E22 1-2 W, PA supply spikes during TX put noise on UART RX; a line starting `::` or `--` ended by CR/LF went out over LoRa or ran as a command (only NUL dropped)
  - B-15: floating RX pin with no pull-up gives a phantom baud rate
  - tinyxml (suites-2): XML from soft-serial can exceed fixed buffers
- Draft:
  - **A hardware line is an untrusted input:** UART RX can carry power-supply noise during TX, floating-pin garbage or foreign tools; a console that executes any line beginning with `::` or `--`, or forwards text to the radio, turns noise into commands and transmissions (SER-JUNK-01: control bytes, invalid UTF-8, input during own TX). *Check:* serial and soft-serial lines pass a guard (`serialLineIsClean`: control bytes, invalid UTF-8, length cap) before dispatch; UART reads are suspended during own TX (`serialTxGateStep`) on boards with a weak PA supply; detection loops (baud, device) require a minimum of full valid frames; soft-serial parsers bound their accumulators.
- Grep: `grep -rn 'checkSerialCommand\|Serial\.read\|serialLineIsClean' src`

### C3-23 Analysis and bench tooling that parses untrusted payload text
- Home: NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4)
- Status: new
- Rows: 4 | Yield: low
- Evidence:
  - TOOL-03 (two gatherers): hop regex `H[0-9]{2}` matched telemetry payload `H19/B=...`, bogus hops
  - TOOL-05: raw firmware bracket timestamp format broke all time-bucketed awk sections
  - C-17: `--debug csv` unparseable on real traffic: 15,783 of 25,645 lines had unescaped payload semicolons
- Draft:
  - **Tool regexes must anchor on structure, not content:** a log analyser that matches `H[0-9]{2}` or splits on `;` reads payload text as structure and produces confident wrong verdicts (TOOL-03, C-17, TOOL-05; notes: CRC_FORENSICS comma split, TOOL-01/02). *Check:* every regex over a log line is anchored on the fixed prefix and field position; the tool is fed a capture whose payload contains the delimiters; each tool has a red-before fixture. A verdict from a tool that misparses is void.

### C3-24 Integer overflow in `count * size` or `len + header` before allocation or copy (classic; no MeshCom instance in this topic)
- Home: §4.4 Integer Overflow in Size Calculations
- Status: extends (only if §4.4 lacks wire-supplied count times element size; check)
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history in this topic; general C/C++/embedded knowledge (the one-byte length wrap is already M7 and C-topic rows)
- Draft:
  - **Wire count times element size:** `n * sizeof(T)` or `count * size` with `n` from a frame, file or BLE write overflows a 16/32-bit type and a small allocation is then filled with `n` elements (SD `/pos.dat` row count and PNG size in tdeck-F1 are the closest MeshCom cases without arithmetic). *Check:* multiplications on external counts use a checked helper (`__builtin_mul_overflow`) or compare `n > MAX/size` first; the allocation size and the copy size come from the same variable.
- Grep: `grep -rnE 'malloc\([^)]*\*|calloc|new\s+\w+\[[^]]*\*' src`
- Flags/tools: UBSan `-fsanitize=signed-integer-overflow,unsigned-integer-overflow` on the native env; `-Walloc-size-larger-than`

### C3-25 Path traversal in file-serving or SD/LittleFS paths built from input (classic; no MeshCom instance)
- Home: §9.3 Input Validation on Web Endpoints (also §22.2)
- Status: extends (§9.3 and §22.2 list "path traversal" without the concrete rule)
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history; general C/C++/embedded knowledge (notes: `mcAppend` all-or-nothing for paths in the census)
- Draft:
  - **Filename from the request:** any path assembled from a query, RM argument or message field (`/maps` tile, log download, file read/delete, mailbox slot) must reject `..`, `/` inside a name, `%2e`/`%2f` after decoding (see C3-20), absolute paths and over-long names, and must be checked after decoding, not before. *Check:* enumerate every `open/remove/rename/exists` on SD, LittleFS, SPIFFS with a non-literal path; each takes an allowlisted name or an integer index.
- Grep: `grep -rnE '(SD|LittleFS|SPIFFS)\.(open|remove|rename|exists|mkdir)\(' src` (census: 36 SD call sites in 10 files)

### C3-26 Regex backtracking and unbounded regex on attacker input (classic; no MeshCom instance beyond the unbounded quantifier)
- Home: §14.5 APRS Encoding/Decoding Safety
- Status: extends
- Rows: 0 | Yield: low
- Evidence: none in MeshCom history as backtracking; the unbounded quantifier in the callsign regex is C3-18 (UP-06); general C/C++/embedded knowledge. The vendored `Regexp.cpp` (Lua-style matcher) was skipped by the census.
- Draft:
  - **Regex over received text:** a Lua-style or backtracking matcher on an attacker-sized string with nested or ambiguous quantifiers runs exponentially in the loop task and trips the watchdog. *Check:* every regex applied to external input is anchored, has bounded quantifiers (`{1,N}`), is applied only after a length cap, and has no nested repetition; prefer a hand-written scanner for fixed wire grammars.
- Grep: `grep -rnE 'Regexp|MatchState|\.Match\(|regex' src --include='*.cpp' | grep -v 'src/Regexp'`

---

## Top patterns

**1. Validation lives at one door, the value has seven.** The ping target was validated by `checkRegexCall` on the console path only; JSON import, the nRF52 BLE v1 import, the live BLE write, boot load and a manual `{ping}` in a message accepted groups and junk, and a field node pinged group 2025 every 60 s: 1529 pings and 8727 ACK forwards, 20% of cluster TX airtime (LRF-1, LRF-1b, neo-107, 220, GW-CALL-01, DRY-01). *Check:* for each persisted or radio-affecting field, grep every writer of the variable and its NVS key, list the doors (console, web, ESP32 and nRF52 BLE, JSON import, RM, `{SET}`, EXTUDP, boot load) and require one shared validator that the boot load also calls; drive every door with one hostile value in a test. → §4.5 (new section "Parsing and Validating Untrusted Input"), C3-01

**2. Libc number parsers read junk as a number.** `--txpower abc` printed 16711680 because `sscanf` never wrote the local; the first fix (`iVar = 0`) made junk storable because 0 is a legal power; `toInt()` of "abc" purged stored message slot 0; `%u` into `(uint8_t)` turned "256.0.0.1" into 0.0.0.1; 42 sscanf sites had no return check and five write GPIO pins straight into persisted settings (D2-07, F3-20, WEB-D5, census). *Check:* every parse site compares the field count, consumes the whole string, rejects empty input and a leading minus for unsigned targets, and range-checks against the real domain; grep `sscanf|atoi|toInt` after every "strict parser" fix because the helper is usually wired into one interface only (C3-06). → new section, C3-04, C3-06

**3. Float text: nan, inf, exponent, decimal comma, then an undefined cast.** `sscanf("%lf")` of an on-air position accepted `1e99` and `nan`, and `(int)(lat/100.0)` is undefined behaviour; `--utcoff` reached `(int32_t)(utcoff*3600.0)` in three files; "-0,5" was stored as 0 and reported as set; `-Ofast` envs fold `isnan()` away (APRS-POS-RANGE-01, --utcoff, 35cff994, 3139a4d6-nan). *Check:* read into a local, require full consumption, reject non-finite by bit test on `-Ofast` envs, range-check before any cast, decide the decimal comma in one helper; test `nan`, `inf`, `1e99`, `48,5`, empty, `5x`. → new section, C3-05

**4. The guard and the executor read the same text differently.** `setcall=X --reboot` ran a second command because the guard blacklisted only `--update/--gpio` while the executor split on `--` (WEB-D11); a Referer or query value containing a route token reached the wrong handler (WEB-token-in-referer, 40 `indexOf` branches); Content-Length was judged twice (b55b0fa2); `msgid` ran `msg` (D2-10); a pasted U+2212 dash answered "wrong command" (CMD-DASH-01). *Check:* find where text is inspected and where it is executed; both use one tokenizer or table, look-alikes are folded before compare at every entry, the guard over-approximates, and a differential test compares old and new router over a corpus. → new section, C3-07, C3-08

**5. Free text and protocol markers share an alphabet.** A `{` in user text cut the display, acked a garbage NNN and broke DM parsing; `strstr(":sto")` swallowed a DM; `#` truncated the web text; separators in `node_atxt` broke the frame (m4, DM-06, DM4-F5, CHARS-01-brace, CHR-02, up#511). *Check:* markers are recognised only at their fixed position (trailing `{`+1..5 digits, tag at byte 9) by one shared predicate; test sender, relay and every display with `{`, `{x}`, `x{1`, `:sto123`, `#`, `&`. → new section, C3-19

**6. Untrusted text reaches an interpreting sink.** `{"%s":"%s"}` from a decoded query broke JSON on one quote (open HIGH since code-audit-20260508); `strEsc` plus ArduinoJson escaped twice and `serializeJson` was bounded by the document, not the buffer, reachable by any LoRa peer; a stored `tzParse` value `<plaintext>` and node_call echoed into `value="..."`; LoRa text reached `innerHTML`; a raw LF in a logged `msg_text` forged `[MC-DBG]` markers (JSN-01-WEB, JSN-01-EXTUDP, tz echo, NET-12, C18, BP-H3). *Check:* list every sink fed with external text; each uses a serializer or escaper; buffer bound is `sizeof(buffer)`; log the sanitized body; one hostile-character test per sink. → §9.3, C3-09

**7. Byte length against character length.** 150-character UI limits (up to 300 bytes) fed a 150-byte frame that `sendMessage()` rejects silently; the 150-byte web cut and the 25-byte APRS text cut sliced multibyte sequences; 48 emoji caused a reboot loop (up#1249, up#1178, CHR-02-TRUNC, #358, APRS-0386). *Check:* every input path enforces the same byte budget as `sendMessage()`, shows remaining bytes and truncates at a code-point boundary; test 150 two-byte characters and 48 emoji. → §14.5, C3-12

**8. A remote setting that multiplies airtime, with no floor on the trigger.** `{SET}44;2;` wrote hop count 44 into every packet; a broadcast Extern-UDP target flooded the LAN; unauthenticated telemetry produced 25,146 beacons in 21 minutes (92/SET-MAXHOP, EXT-03, LRF-1, C18). *Check:* for each remotely writable numeric field compute worst-case airtime at the maximum; enforce a minimum interval in the sender; refuse broadcast, multicast, `0.0.0.0` and own-IP targets. → §7.4, C3-17

---

## Proposed new sections

**NEW SECTION "Parsing and Validating Untrusted Input" (place after §4.4, numbered §4.5 or inserted as §4A)**
- Scope: where and how external text and numbers are accepted: entry-point coverage, ranges, libc parsers, floats, central helpers, guard vs executor, delimiters, percent-decoding, NUL bytes, plausibility, UART lines, tool parsers.
- P-ids: C3-01, C3-02, C3-03, C3-04, C3-05, C3-06, C3-07, C3-11, C3-15, C3-19, C3-20, C3-22, C3-23 (plus C3-24 to C3-26 cross-references).
- Intro: "A value is only validated if every path that can write it passes the same check: console, web, BLE, JSON import, remote command and the boot load of stored values. This section lists the failure classes that appeared when one door was checked and its siblings were not, when the parser accepted more than the executor understood, and when text and framing shared one alphabet."

Patterns placed in existing sections: C3-08 §22.2 (§9.3), C3-09 §9.3, C3-10 §14.5, C3-12 §14.5, C3-13 §4.3, C3-14 §14.5, C3-16 §4.3, C3-17 §7.4, C3-18 §14.5, C3-21 §26.3.

---

## Unassigned

- 145 (from: gitlog-2, 06dc1542/TZ-01) and 218 (from: rest-2, tzRejectReason J60): same defect twice; reject was right, the reported reason class was wrong. Diagnostic-text accuracy, not a validation failure.
- 152 (from: issues-1, up#199): `--txpower 4` crashes a T-Beam 868 (cause not stated); may belong to C3-02 (range) but cannot be placed without a mechanism.
- 156 (from: issues-2, up#570): last character of a web or UDP message not transmitted (cause not stated, "likely off-by-one"); inferred, not placed.
- 186 (from: prs-2, up#1316 1.10): `getparam` for tempoffsetoutdoor returned 422 because the read entry was missing; table drift, not input validation.
- 202 (from: release, APRS-TXT-01..03 up#1293): "APRS text handling defects (cause not stated)"; the specific mechanism is covered by C3-12 and C3-19 rows, so this row adds nothing.
- 209 (from: release, up#1165): `--setcall` with the same callsign wrote and restarted; idempotence, not validation.
- 237 (from: suites-3, up#1076 mcp17_bits): stale input word leaking into the output-pin frame; sensor-state formatting, not external-input validation.
- Spot-check: the row ids UP-06 (three rows), PT-01-1/2/3/6 (two rows each), CS-04 (three), EXT-03 (four), EXT-01 (two), WEB-PIN-01 (three), CMD-DASH-01 (about six), SER-JUNK-01 (four) and JSN-01 (six) are duplicates across gatherers; counts above are by distinct row line, so evidence of "N rows" for a pattern is inflated by about 25 duplicates. Orchestrator may want to quote the class as "one defect, several documents".
- Spot-check: row 28 (archive-other-2) says JSON bounds in config_json.h contradict firmware (0..1440 min vs seconds stored; 0..2 vs valid level 3); row 221 says import ranges (postime 0..86400, ptime 0..1800); the state after the later fix (prodLockNormalise) is described only as "normalise after import".
- Notes without rows in this topic file, used as notes only: W3-NODEPOWER and W3-SENTINEL-SWEEP (sentinel eaten by clamp), FH-SET ({SET} over LoRa not password-gated), AUUX-W1xmc and WEB-GUARD-DASH-01 (look-alike dash bypass of the X-MC guard), lwip#1/#2 (MTU floor), SNF-D6 (truncated callsign), SEC-02 format-string injection (M2 already in the checklist).

---

## Coverage ledger

rows in topic file: 246; assigned: 238; unassigned: 8; patterns: 26 (new 13, extends 13, covered 0). Of the 26, three (C3-24, C3-25, C3-26) are classics with 0 rows. Per-pattern primary rows sum to 238: C3-01 13, 02 15, 03 8, 04 12, 05 14, 06 3, 07 21, 08 12, 09 10, 10 15, 11 8, 12 9, 13 9, 14 15, 15 9, 16 4, 17 9, 18 15, 19 17, 20 7, 21 5, 22 4, 23 4, 24-26 0.
