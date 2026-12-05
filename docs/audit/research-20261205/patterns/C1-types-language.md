# C1 types, floating point and C/C++ language traps: pattern draft

Input: /tmp/audit-research/w2/C1-types-language.rows.md. Evidence cites row ids; `[row N]` in Unassigned and the spot-check list is the line number in the row file (rows without an id have `-`). Census rows are live-code observations, not confirmed defects. Row counts count rows, not distinct defects (several gatherers report the same defect).

## Part 1: patterns

### C1-01 NaN enters from a sensor or parser and is never rejected before it is stored, averaged or emitted
- Home: §19 Type Safety: NEW subsection 19.6 "Floating-point hazards" (place after §19.5)
- Status: new
- Rows: 19 | Yield: high
- Evidence: N-32: all eight NaN guards tested cpress, not their own buffer; SETTINGS-NAN-01: nan/inf in stored or imported setting loaded as is; bmx280 (census): sensor NaN replaced by 0.0 and reported as valid reading; census-numeric (sensor drivers): isnan/isfinite in 2 of 6 drivers; 13 sites in src; MC5-11: unknown neighbour position displayed as nan; up#1142: encoder wrote NaN values on air
- Draft:
  - **NaN has entry points and no exit guard:** NaN enters from a failed sensor read, a `sscanf`/`atof` of text ("nan"), a stored or imported settings value, a division, or an "unknown" encoded as NaN. Comparisons with NaN are false, so range checks written as `x > MAX` pass it; one NaN in an average, a Kalman state or an exponential filter poisons every later output. It then goes on air (`/H=nan` in the APRS frame, N-32/N-34/APRS-NAN-214/up#1142), is saved to flash (SETTINGS-NAN-01, 3139a4d6-nan), appears in JSON and HTML forms as `nan` (census, web_setup), or is silently turned into a plausible `0.0` (bmx280 census row). *Check:* list every producer of a float (sensor driver read, parser, settings load, import) and every sink (APRS/UDP encoder, settings save, JSON, display); each producer needs one `isfinite` plus range test at the boundary, and the sink must refuse rather than print `nan`. Do not substitute 0.0 for NaN: carry an explicit validity flag or an out-of-range sentinel (see C1-10). Census: only 2 of 6 sensor drivers check (13 `isnan`/`isfinite` sites in src).
  - **Copy-pasted guards test the wrong variable:** a guard repeated per tag compared the first buffer in all eight copies (N-32, N-34, up#1142 3, APRS-NAN-214, test_pos_tag_nan); the test suite passed because only the first tag was ever fed NaN. *Check:* for any repeated guard, diff the copies for the variable they test; the test must inject NaN into each input separately (a mutation of one guard must turn one case red). Fix pattern: one helper taking the buffer (`posTagIsNan()`) plus a per-input native suite.
- Grep:
  - grep -rnE "isnan|isfinite|!= *[a-z_]+\)" src --include=*.cpp --include=*.h   # guards present
  - grep -rnE "\b(atof|strtod|strtof|toFloat\(|toDouble\()" src   # float producers (census: 32 hits, 20 live)
- Flags/tools: native test with NaN/inf/-0.0 per input; cppcheck/clang-tidy bugprone-narrowing; model checker property "no NaN reaches encoder"

### C1-02 Fast-math build folds isnan/isfinite to false, so a plain NaN guard is void on that target
- Home: §19 Type Safety: NEW subsection 19.6 "Floating-point hazards"; also §B.9 Compile-Time Safety (build flags)
- Status: new
- Rows: 9 | Yield: high
- Evidence: MC5-isnan: isnan()/isfinite() compiled away on nRF52 under -Ofast; (unnumbered, campaigns-2): isnan folds to false, unknown positions printed as nan; census -Ofast: guards using plain isfinite remain at settings_store, config_json, pos_filter; up#1186: RAK4631 -Ofast eliminated NaN checks, flash 96 %; BF-fastmath: native env built -O2 -ffast-math to mirror nRF52; MC5-W3: unknown-position detection pinned under fast-math
- Draft:
  - **`-Ofast`/`-ffast-math` makes the compiler assume no NaN or infinity:** `isnan(x)`, `isfinite(x)`, `x != x` and bit-pattern tests may be folded to constants, so every NaN guard in code built with the flag is void, and the host test (built `-O2`) stays green. MeshCom hit it on nRF52 (framework default `-Ofast`): unknown neighbour positions printed as `lat=N nan` (bench 2026-09-26, MC5-isnan); RAK4631 was moved to `-Os` (up#1186). Siblings (bmx280, onewire, config_json `isfinite`, settings_store, pos_filter) were left. *Check:* read the effective flags of every env (`pio project config`, `-Ofast`, `-ffast-math`, `-ffinite-math-only`, vendor `build_flags`/`build_unflags`); for each env carrying them, either remove the flag or list every NaN/inf guard and replace it by a finite out-of-range sentinel (`NBR_POS_NONE = 999.0f`) or an integer bit test on the IEEE pattern.
  - **Host test must mirror the target math flags:** a native env without the flag cannot see the folding. *Check:* keep one native env built `-O2 -ffast-math` that runs the NaN-guard suites (BF-fastmath, MC5-W3), and a lint that fails when an env enables fast-math while a guard still uses plain `isnan`/`isfinite`.
- Grep:
  - grep -rnE "Ofast|ffast-math|ffinite-math-only" platformio.ini variants/
  - grep -rnE "isnan|isfinite" src   # every hit is void on a fast-math env
- Flags/tools: -Wfloat-equal does not help; build with `-fno-fast-math` or `-Os`; check `pio project config` per env

### C1-03 Text-to-number parse accepts exponent, inf, nan, hex or octal, ignores the return value, and the result feeds an unchecked float-to-int cast
- Home: §4.3 Unbounded Input from External Interfaces (add bullet) and §19 NEW 19.6 "Floating-point hazards"
- Status: new
- Rows: 27 | Yield: high
- Evidence: APRS-POS-RANGE-01: sscanf %lf accepts 1e99, then (int)(lon/100.0) is UB; census-numeric /X= tags: sscanf %f/%d/%i on OTA tag, return ignored, octal; --utcoff, --maxv (census): sscanf %f no range or finite check; 11 of 14 sites lack it; F3-20: 42 unchecked sscanf, failed match leaves stale iVar written to settings; WEB-D10: sscanf accepts trailing text, inf, nan, hex floats; RX-12: 8-bit bitstring 00000101 parsed as float 101.0
- Draft:
  - **Parser wider than the field grammar:** `sscanf("%lf")`, `atof`, `strtod`, `toFloat()` accept `1e99`, `inf`, `nan`, hex floats and trailing text; `%i` reads `010` as octal 8; `atoi`/`toInt()` return 0 for garbage; `strtoul` wraps `-1`; `%u` for an IP octet accepts 256 and -1. The decoded value then reaches `(int)(x / 100.0)` (undefined behaviour when out of range, found by the bounded model checker, APRS-POS-RANGE-01, up#1342/#1346) or a persisted setting (--utcoff, --maxv, T-Deck setup page). 43 of 79 `sscanf` sites ignore the return, leaving an uninitialised or stale target (F3-20, census-numeric). *Check:* for every text-to-number site on external input (RF, BLE, web, console, settings import): require end-pointer full-consume, the return count, a finite test and a range test before the cast; reject over-range instead of clamping. Strict helpers exist (`num_parse.h`, `cmdArgInt`, `aprsPosRawInRange`) but cover only the web setup handlers; grep for the old form.
  - **Float-to-integer cast is undefined outside the target range:** `(int)NaN`, `(int)1e20`, `uint8_t d = log(x)+1` with negative or -inf, `int alt = readAltitude()` with pressure 0. *Check:* every `(int)`/`(uint8_t)` cast of a double needs a visible range test dominating it (`-2e11 < x < 2e11` pattern, where NaN fails both compares) and a case with NaN, inf, 1e99 and the extreme in-range value. **Output side:** `%g/%e` and `dtostrf` can emit exponent form; the census found 7 live `%g` sites, all round-trip text or logs, none on wire or display: re-run that grep when a new formatter appears.
- Grep:
  - grep -rnE "\bsscanf\s*\(" src   # census: 79-85 sites; unchecked: grep -rnE "^\s*sscanf" src (43)
  - grep -rn sscanf src | grep -E "%[0-9]*l?[fgeF]"   # float variant, 17 sites
  - grep -rnE "atoi|atol|atoll|strtol|strtoul|toInt\(\)" src
  - grep -rnE "%[0-9.]*[geGE]" src   # exponent output
- Flags/tools: -Wconversion, -Wfloat-conversion; UBSan `-fsanitize=float-cast-overflow` in native envs; CBMC/ESBMC range property on decode functions

### C1-04 Decimal comma and locale: "48,5" reads as 48 or 0 and is reported as set
- Home: §4.3 Unbounded Input from External Interfaces (add bullet) and §19 NEW 19.6
- Status: new
- Rows: 8 | Yield: medium
- Evidence: 35cff994: -0,5 stored as 0 and reported as set (comma stopped sscanf); web_coord (census): atof, "12,5" reads 12, "abc" reads 0; t-deck-pro setup (census): toDouble of "48,26" truncated, southern/western dropped; t-deck setup page (census): sscanf %lf, "48,5" reads 48; aac9f65a: under de_DE BSD awk parsed 1.5 as 1; census pos_pipeline r4(): snprintf then sscanf round-trip, locale-dependent point
- Draft:
  - **Comma as decimal separator on input, locale on output:** European operators type `48,5` or `-0,5`; `sscanf`, `atof` and `strtod` stop at the comma and silently return 48 or -0, and the setter answers success (35cff994). Only the web paths normalise (`cmdDecimalComma`, `num_parse.h`); touch UIs, console and `web_coord.h` do not (census-numeric). The mirror case is tooling: awk/printf under a `de_DE` locale parse or print `1.5` as 1 or `1,5` (aac9f65a); rounding by `snprintf("%.4lf")` and `sscanf` back is locale-dependent. *Check:* enter `48,5`, `-0,5`, `1e2`, `abc`, empty and `48.5abc` into every numeric field of every UI (web, console, BLE app, T-Deck, T-Deck-Pro); each must be either accepted with the right value or rejected with an error, never stored as a prefix. Scripts set `LC_ALL=C`.
- Grep:
  - grep -rnE "\b(atof|strtod|strtof|toFloat\(|toDouble\()" src   # then check each for end pointer or comma handling

### C1-05 Float or double compared with == (or read back through a narrower type)
- Home: §19 Type Safety: NEW subsection 19.6 "Floating-point hazards"
- Status: new
- Rows: 7 | Yield: medium
- Evidence: up#1150: nRF52 compared double node_lat with toFloat(), 49.997 "could not be set"; WEB-LATLON-01: float equality compare, non-float-exact coordinates rejected; P-0124: read-back compared as float, fix compares 1e-7 degree integers; census sentinel compares: x == 0.0 at 17 sites; DRY-01 test_node_position: Unity double asserts compiled out, pass vacuously; test_settings_store: doubles must round-trip bit-exactly, bit-compare used
- Draft:
  - **Equality on floating point, or equality across two widths:** a setter stores a `double`, then verifies by comparing against the parsed `float` (`49.997` is `49.9970016f`): the node answers "Value could not be set" on nRF52 only, and negative values failed without `fabs` (up#1150, WEB-LATLON-01, P-0124, 91fbbd4f). `x == 0.0` as "unknown" has the same root (C1-10). *Check:* grep every `==`/`!=` with a float or double operand (finder in Grep); allowed forms are an explicit tolerance (`fabs(a-b) < 1e-7`), integer scaling, or a bit compare. In tests, make sure the double assertion actually runs: Unity double asserts can be compiled out and then pass vacuously (DRY-01 test_node_position); use a helper that compares through `TEST_ASSERT_TRUE`.
- Grep:
  - grep -rnE "\b(f[A-Za-z0-9_]*|node_[a-z_]*|[a-z_]*lat|[a-z_]*lon|[a-z]*temp[a-z]*)\s*(==|!=)\s*-?[0-9]+\.[0-9]*f?\b" src   # census: 31 hits
- Flags/tools: -Wfloat-equal (noisy, use as audit lens, not -Werror)

### C1-06 A float carries packed multi-field values or more digits than its mantissa holds; double narrowed to float
- Home: §19.1 Implicit Narrowing Conversions (add bullet)
- Status: new
- Rows: 5 | Yield: medium
- Evidence: census batt/analog: --batt factor 99xxx.xxx has 8 digits, float has about 7; census node_analog_alpha: integer part = interval and show time, fraction = alpha; R3-12: mheardLat/Lon double to float, 0.85 m error, last digit differs for 0.15 %; R2-01-ROUND: binary scaling cannot reproduce decimal printf rounding
- Draft:
  - **One float used as a container, or a double stored in a float:** a settings value packs several fields into one float (`--batt factor 99xxx.xxx`, `node_analog_alpha` with interval in the integer part and alpha in the fraction, extracted by `alpha - (int)alpha`); a float has about 7 significant digits, so the fraction is lost, and negative or >99 values give nonsense. Coordinates stored as `float` lose about 1 m (R3-12: 0.85 m error, last printed digit differs for 0.15 % of coordinates), and the type change also altered an on-disk layout and a hand-written `extern` (C1-19). Decimal rounding cannot be reproduced by binary scaling (R2-01-ROUND: `(long)(x*10+0.5)` and `nearbyint` differ from `%.1lf`). *Check:* any float with an integer part and a fraction that mean different things, or more than 7 significant digits, is a defect: split into two integers or a string. Coordinates are `double` or scaled `int32` (1e-7 degrees). Round once by formatting, parse once, never both on the same value.
- Flags/tools: -Wdouble-promotion, -Wfloat-conversion

### C1-07 Integer arithmetic where the fraction matters: int quantisation, integer division, integer abs, int-to-float cast of offsets
- Home: §19.1 Implicit Narrowing Conversions (add bullet)
- Status: new
- Rows: 11 | Yield: medium
- Evidence: GPS-09: barometric altitude in whole metres doubled the short-term deviation; up#1268: alpha = res[i]/spec_samples integer division always 0; FORMAL-02-B8: old page divided two integers, shading lost; adr-nc (note): integer division truncates each summand, error -9 % to -49 %; mheard UTC offset: float offset cast to int lost half hours; census abs() on doubles: 10 sites, int overload would turn 48.9 into 48
- Draft:
  - **Fraction lost by the operand types:** `int` quantises a sensor value (1 m altitude is about 0.12 hPa, so Allan deviation doubled, GPS-09), `res[i] / spec_samples` of two integers is 0 for every ratio below 1 (FORMAL-02-B8, up#1268), integer division truncates each summand so the error is systematically negative, `(int)(offset*3600.0)` is right but `(int)offset` drops half-hour zones, `abs(lat)` resolves to the integer overload on some cores (census, inferred; neighbouring code uses `fabs`), and `log(abs(v))` with natural log and an unsigned cast is wrong and UB (dead code). *Check:* for each `/` with two integer operands, `abs(` on a double and each `(int)` of a measurement, ask what the smallest meaningful step is and whether the result is compared or accumulated; use `float` accessors on filter paths, `fabs`, or multiply before dividing; keep persisted struct field types unchanged when only the in-RAM path needs float (GPS-09).
- Grep:
  - grep -rnE "\babs\(" src   # on doubles use fabs (census: 10 sites)
- Flags/tools: -Wconversion, -Wfloat-conversion, -Wbad-function-cast

### C1-08 The same settings key holds different units on different platforms (MHz vs Hz, kHz vs index)
- Home: §19 Type Safety: NEW subsection 19.7 "Units, signs and sentinels" (place after 19.6); cross-ref §14.4 and §16
- Status: new
- Rows: 14 | Yield: high
- Evidence: RF-01/02/03/05/06 (neo): node_freq/bw/cr units differ per board, write sites forgot to convert; RF-03: manual-mode validation in ESP32 units always fails on nRF52, resets defaults; RF-04: guard band /100.0 instead of /1000.0 overwrote every operator-set 868 frequency; RF-09/neo-45: Poland track_freq literal 434.855 read as Hz on nRF52; 14259b14: RM radio reply on nRF52 printed f=999.999 cr=2; OPT-D14: same key names and types, different units on two platforms
- Draft:
  - **Same key, same C type, different unit per platform:** `node_freq` is MHz on ESP32 and Hz on nRF52, `node_bw` is kHz versus a 0..2 index, `node_cr` the denominator versus an index 1..4 (OPT-D14). Every write site, validator, display and remote-management reply must convert; each one that forgot became a bug: `--txbw` stored kHz into the nRF52 enum (RF-01), the country validator compared nRF52 values with ESP32 literals so every `--setcountry 7` reset the radio (RF-03), a guard band `/100.0` instead of `/1000.0` silently overwrote operator-set 868 MHz (RF-04), a shared table row carried 434.855 into a Hz field (neo-45, 2f055125/RF-09, up#1207 RF-09), and the RM reply printed `f=999.999` (14259b14). Compiles and passes host tests because both types are numeric. *Check:* list every setting whose meaning is board-dependent; make it one canonical unit in storage plus pure convert functions (`radio_units`), forbid raw reads by lint, and add a twin test per platform with the real literals of every table row; sentinels in the same column (999) must be outside every platform's legal range.
- Grep:
  - grep -rnE "node_(freq|bw|cr|track_freq)\b" src   # every site must go through the converter

### C1-09 Unit or scale confusion in a setting, default, API argument or measured value
- Home: §19 Type Safety: NEW subsection 19.7 "Units, signs and sentinels"
- Status: new
- Rows: 26 | Yield: high
- Evidence: WIFI-TXP-01/up#1353/up#1355: default 60 in old 0.25 dBm unit, x4 cast int8_t = -16; PROD-LOCK-PTIME: TELEMETRY_INTERVAL is seconds, commented minutes, 1800 min = 30 h; TD-25: input cap counts characters, UTF-8 reaches 300 bytes, sendMessage drops >160; TLM-04: key "qfe" carries pressure altitude in m for relayed nodes, hPa for own sensor; G07/G08: draw-buffer size passed in bytes, API expects pixels (latent 150 kB overflow); up#1206: LAT/LON shown as NMEA ddmm instead of decimal degrees
- Draft:
  - **A number crosses a unit or scale boundary unconverted:** dBm vs quarter-dBm (default 60 times 4, cast to `int8_t` is -16, `esp_wifi_set_max_tx_power` accepts only [8, 84], return value unchecked, so a fresh node silently never applied its power: WIFI-TXP-01, WIFI-TXP-01, up#432, up#1353, up#1355, 7424f241), seconds vs minutes in a fallback (--ptime 30 h, PROD-LOCK-PTIME), bytes vs pixels (G07, G07/G08, up#1115 8.7 G07), characters vs bytes (TD-25, e6b74074/TD-25, R4-bytes, CHR-02-TRUNC), Pa vs hPa (up#469), NMEA ddmm vs degrees (up#1206), metres vs hPa in one JSON key chosen by `src_type` (TLM-04, up#1130, up#1135 7 TLM-04), timezone -03:30 read as -3.30 (up#1115 1.7 PT-01). *Check:* for every API call that takes a physical quantity, read the vendor header for its unit and valid range and check every call site, the default, the migration of stored old-unit values, and the return code; names carry the unit (`_dbm`, `_ms`, `_bytes`); one JSON key means one quantity. For text limits, count bytes and cut on a code-point boundary (`msg_input_budget.h`); HTML `maxlength`, `lv_textarea_set_max_length`, `String::length()`, Python `len()` and JS `.length` count different things.

### C1-10 Sentinel value collides with valid data (0 or -1 or 999 as "unknown", flag as number)
- Home: §19.3 Enum and Boolean Type Safety (add bullet) and §19 NEW 19.7 "Units, signs and sentinels"
- Status: new
- Rows: 28 | Yield: high
- Evidence: census sentinel compares: lat == 0.0 rejects equator and prime meridian; node_temp != 0 hides 0 degC; WX-01: absent sensor sends stored 0.0, empty window must report no value; up#1102 6.6: /B= only if percent > 0, empty battery indistinguishable from no battery; 189a3c5b: BUTTON_PIN 0 used as "no pin", Pins page wrong on 13 variants; RF-08: 999 track_freq sentinel reaches radio.setFrequency, safe only by RadioLib range checks; #1132: two "not set" sentinels (0 and -20) for TX power; valid negative setting must pass
- Draft:
  - **"Unknown" encoded inside the value domain:** `0.0` for position or temperature (equator, prime meridian, 0 degC are valid: census 17 `== 0.0` sites, 96; bmx280 NaN turned into 0.0 (census); absent sensor sends the stored default 0.0, 73), pin `0` for "no pin" while GPIO0 is a real button (189a3c5b), `-1` or `0xFFFFFFFF` ages shown as 4294967 s (23e5dbd5, b6d0da94-cet, CET-AGE-LOG-01), `0` meaning "never" in a time stamp that starts at 0 so a window is true for 120 s after boot (GPS-AUTOSYM-03), `0` TX power or UTC offset 0 treated as unset and reset on reboot (up#891, up#895, up#264), clamp floor 1 on a field where raw 0 is valid (dm-store-F8), `msg == "none"` doubling as no-payload (PT-01-4), `999` frequency sentinel reaching the radio driver (RF-08), battery 0 % indistinguishable from no battery (up#1102 6.6, up#1116-b). *Check:* for each field, write down the legal range and prove the sentinel lies outside it for every board and platform (sweep rows whose struct default lies outside the declared range, not fields a sanitizer names: W3-SENTINEL-SWEEP); prefer a separate validity flag next to the value; two sentinels for one meaning (#1132) must both be handled; a value read through a "no data" path must not flow into averages or APRS tags.
- Grep:
  - grep -rnE "\b(f[A-Za-z0-9_]*|node_[a-z_]*|[a-z_]*lat|[a-z_]*lon|[a-z]*temp[a-z]*)\s*(==|!=)\s*-?[0-9]+\.[0-9]*f?\b" src   # float == sentinel finder, census 31 hits
  - grep -rnE "(==|!=)\s*(0|-1|999|99)\b" src   # then judge each against the field range

### C1-11 Hemisphere and sign confusion: magnitude plus letter vs signed degrees
- Home: §19 Type Safety: NEW subsection 19.7 "Units, signs and sentinels"; cross-ref §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 18 | Yield: high
- Evidence: up#1279/up#1284: 87.6 W went out as 87.6 E, aprs.fi showed Chicago in China; up#1284 1.3: eight readers of own position mixed magnitude and signed, 10 km shown as ~7000 km; G03/TD-15/TD-HEMI: lat tested for W and lon for S, both branches dead, south/west mirrored; up#1284 1.2: RAK GPS branch stored signed value next to letter, nodeSignedLat negated twice; R1-tworeps (REVIEW.md): one value stored in two forms, read via single accessor; t-deck-pro setup (census): ltemp > 0 && < 90.1 drops southern/western values
- Draft:
  - **One quantity in two representations:** the settings hold a magnitude with the hemisphere in a separate `node_lat_c`/`node_lon_c`, while callers (`setSMartBeaconing`, course, distance, TRACK turn beacon, T-Deck map) expect signed degrees; one platform (RAK GPS) stored the signed value next to the letter. Result: western and southern stations beaconed and plotted in the opposite hemisphere, distances computed between a magnitude and a signed neighbour (up#1279, up#1284 1.1-1.3, 99186bd2, up#1284, R1-tworeps, TRACK-WS-01). The T-Deck variant tested the wrong letter (`lat_c == 'W'`, `lon_c == 'S'`), so both branches were dead and the compiler said nothing (G03, TD-15, TD-HEMI, up#1207 TD-15, 13d28041, 4c905ea0/TD-15). *Check:* find every storage of the quantity and every reader; there must be exactly one accessor (`nodeSignedLat()/Lon()`), every reader lists the form it expects, and a test places a node at each of the four quadrants and the zero lines. Setters that validate `> 0` break hemispheres. Check each letter literal against the encoder (lat is N/S, lon is E/W).
- Grep:
  - grep -rnE "node_lat_c|node_lon_c|nodeSigned(Lat|Lon)" src   # every reader: magnitude or signed?
  - grep -rnE "(lat|lon)_c *[!=]= *'[NSEW]'" src   # letter matches the axis

### C1-12 Length or count held in a narrower type than the value: uint8_t/int8_t/16-bit field wraps, and unsigned arithmetic on it underflows into a huge memcpy
- Home: §19.1 Implicit Narrowing Conversions and §4.4 Integer Overflow in Size Calculations (extends: M7)
- Status: extends
- Rows: 51 | Yield: high
- Evidence: N-04/F3-2: len+4 in one byte wraps for 252..255, blelen-4 becomes SIZE_MAX memcpy via one RF frame; BUG-07: msg_len-2 into uint8_t, 0/1 wraps to 254/255, remote BLE; T3-1: uint16 frame length into int8_t, frames over 127 B arrive negative; T3-2: uint8_t(sizeof(RcvBuffer)) truncates 510 to 254, clears half the buffer; up#1343/APP-TEXTLEN-01: app writes setUint8(txt_len+2), 254+ bytes cut off; UP-01: 13 BLE register builders, blelen+2 overflowed silently, frames dropped at 253+
- Draft:
  - **Narrower than the payload, then arithmetic on it:** `uint8_t blelen = len + 4` (252..255 wraps to 0..3), `blelen + 2` written back (254/255 to 0/1, frame lost without a log line on ESP32 while nRF52 promotes to int and hides it), `txt_msg_len_phone = msg_len - 2` with no `>= 2` gate, `uint16 -> int8_t` parameter (T3-1), `uint8_t(sizeof(buf))` (T3-2), `uint16 json_len` into a one-byte frame field, and mobile-app code with the same shape (up#1343, APP-TEXTLEN-01). The consumer then does `memcpy(dst, src, blelen - 4)`, the unsigned subtraction promotes to `size_t` and copies about 4 GB: one 255-byte RF frame hard-faults the node (N-04, F3-2, up#1102 1.5 N-04). The visible limit also differed from the effective one: builders checked 298 while the real clamp was 245/244 and the SN JSON silently lost trailing fields (CHANGELOG-stability 104, neo-128, BLE-SN-01). *Check:* for every length/count prefix: width >= max payload (`static_assert(MAX <= 255 - header)`), the clamp reserves the header bytes (`len > CAP - header`), every `len - k` is preceded by `len >= k`, and the consumer rejects `blelen < trailer`. Prefer one framing helper that takes `(ptr, len)` and `uint16_t`/`size_t` (R1-02, R1-02/N-04; `readPhoneCommand` had no length parameter, F3-21/BUG-07). Worst-case-document test at 0, 1, MAX-1, MAX, MAX+1. Mobile-app and server code that writes the byte is in scope.
  - **Truncating cast that can only lose data:** `(uint8_t)lora_tx_msg_len` where the source is 16-bit (CA-nrfeth, T3-7), `uint8_t len = strlen(s)` (3 sites, census), `uint16_t ilng = strlen+strlen+2`. *Check:* grep `\(uint8_t\)`/`\(uint16_t\)` casts of lengths; each needs a bound proven by a named constant. Attacker-sized sums `a + b > MAX` need the overflow-safe form `a > MAX - b` (T3-9); the project fixed this with a `ByteSpan has()` helper.
- Grep:
  - grep -rnE "uint8_t\s+\w*(len|size|cnt)\w*\s*=" src
  - grep -rnE "\((uint8_t|uint16_t|int8_t)\)\s*\w*(len|size)" src
  - grep -rnE "blelen\s*[-+]\s*[0-9]" src
  - grep -rnE "uint8_t\s*\(\s*sizeof" src
- Flags/tools: -Wconversion (425 warnings in the code-quality-2.0 run, row 494), -Wsign-conversion; CBMC bound on every frame builder

### C1-13 Narrow counter, time stamp or serial wraps; host unsigned long is 8 bytes, target 4
- Home: §19.1 Implicit Narrowing Conversions (add bullet); cross-ref time-handling section
- Status: extends
- Rows: 17 | Yield: medium
- Evidence: stat_latency_max / cee174b7: uint16 latency max clamped at 65535; nbr-M2 / TIME-01 / neo-121: 16-bit minute stamps wrap after 45 days, matrix wiped at millis wrap; e34ca88b: 16-bit serial compare goes stale after about 11 days; UDP-zerocount: uint8 counter safe only because len <= 255, caller-dependent; AUD-F6: native millis shim 8-byte unsigned long cannot wrap, rollover test passed vacuously; BPF8: millis()-enqueue without uint32 cast, native 64-bit wrap yields huge difference
- Draft:
  - **A counter, stamp or serial narrower than its observation window:** `uint16_t` latency maximum saturates (cee174b7), `(uint16_t)(millis()/60000)` jumps from 6046 to 0 at the 49.7-day wrap because 2^32 ms is not a multiple of 65536 min (TIME-01, neo-121, nbr-M2), a 16-bit serial compare goes stale (e34ca88b), a `uint8_t` zero counter is proven only by the caller's bound (UDP-zerocount), `time_t timeout = millis()` is 64-bit on arm-none-eabi (F7-M2), `MAX_MHEARD` saturation turns a count into a lower bound (C-11). Host tests hide it: native `unsigned long` is 8 bytes, so a shim clock cannot wrap and the rollover case passed by truncating the asserts (AUD-F6, BPF8). *Check:* for each counter ask how long the system runs and how fast it increments; widen to `uint32_t` or sweep before wrap; compare time as `(uint32_t)(now - start)`; the native `millis()` shim returns `uint32_t`; test with the clock set to 2^32-100.
- Grep:
  - grep -rnE "\(uint16_t\)\s*\(?millis" src
  - grep -rnE "unsigned long" src/meshcom_settings.h   # 4 B target, 8 B host

### C1-14 Signed/unsigned mix in bounds checks and subtraction: -1 into unsigned, strlen()-1, uint8_t minus constant promoted then widened
- Home: §19.2 Signed/Unsigned Comparison Mismatch (extends)
- Status: extends
- Rows: 29 | Yield: high
- Evidence: T3-4: uint8_t minus constant promoted to int then converted to size_t at memcpy loses the sign; T3-5: int vs size_t compares; -Wsign-compare does not fire after promotion; N-25-A2: return -1 from unsigned long function wraps, [GPS_ERR] branch unreachable; F3-14/QA-CMD-01: strlen(_owner_c)-1 on empty string, index SIZE_MAX, reachable over BLE; POSINFO-NEXT-01: unsigned remaining-time subtraction shows 4,294,967 s at six sites; WEB-D3: indexOf -1 becomes UINT_MAX, request line swallows header, raw CR/LF on air
- Draft:
  - **-1 or a negative difference lands in an unsigned type:** a function returning `unsigned long` that does `return -1` (N-25-A2, A-1..A-4, N-25b); `strlen(s) - 1` or `indexOf()` = -1 used as index or length (F3-14, QA-CMD-01, WEB-D3; RX-11 `iAckPos = -1`; NET-09 `web_ip_passwd_time[-1]`); `uint8_t - constant` promoted to `int` and then converted to `size_t` (T3-4); `int` against `size_t` compares where a negative length takes the clamp branch (T3-5, T3-5/T3-6); `strtoul("-1")` wrapping to ULONG_MAX; `uint32 free = sbrk` underflow (up#816); an unsigned `due - now` shown as 4294967 s (POSINFO-NEXT-01, GPS-AUTOSYM-NEXT, POSINFO-NEXT-01 test_posinfo_next, up#1295); a stall watchdog whose unsigned delta wrapped because another task stored a newer value (TM-46, TM-46-RACE). `-Wsign-compare` (in `-Wall`) does not fire after promotion; only `-Wsign-conversion` does (T3-5). *Check:* for each subtraction of unsigned operands ask whether it can go negative and clamp or compare first (`posinfo_next.h` pattern); every `-1`/`indexOf`/`snprintf`/`read` return is tested for `< 0` before it is stored in an unsigned or used as index; negative sentinel returns are signed types.
- Grep:
  - grep -rnE "strlen\([^)]*\)\s*-\s*1" src
  - grep -rnE "indexOf\([^)]*\)" src   # result stored unsigned or used as index without >= 0
  - grep -rnE "return\s+-1" src   # in functions returning unsigned
- Flags/tools: -Wsign-conversion, -Wsign-compare, -Wtype-limits (already in -Wall -Wextra for src/, census-B4); UBSan `-fsanitize=implicit-conversion` (clang, host)

### C1-15 char signedness: bytes >= 0x80 become negative on ARM, not on every host
- Home: §19 Type Safety: NEW subsection 19.8 "Platform and ABI differences" (place after 19.7)
- Status: new
- Rows: 3 | Yield: medium
- Evidence: T3-6: RF bytes stored as signed char, >=0x80 negative into String/Regexp, URL decoder yields negative values; T3-5/T3-6 (review-dir-1): signed char >=0x80 in URL decode and payload goes negative, correct by luck; census char signedness: 35 is*/to* calls, 12 judged, 0 hazardous in project code; Regexp.cpp vendored not judged
- Draft:
  - **`char` is signed on the x86 host and unsigned on ARM (arm-none-eabi gcc, nRF52); confirm the default of the Xtensa toolchain instead of assuming it:** RF bytes stored in `char` become negative at 0x80 and above, `- '0'` branches yield negative numbers, `isalpha(c)` with a negative value is undefined, `c >= 0` is always true on ARM; behaviour differs between host tests and target (T3-6, T3-5/T3-6). Census: all project `is*()/to*()` calls cast through `unsigned char` (clean); the vendored `Regexp.cpp` was not judged. *Check:* every byte from RF, BLE, UDP or file is `uint8_t`/`unsigned char`; `ctype` calls get an unsigned argument; comparisons of `char` with values above 127 and `char` in a `switch` are rewritten; run the host suite once with `-funsigned-char` and once with `-fsigned-char` over the parser suites.
- Grep:
  - grep -rnE "\b(isalpha|isdigit|isalnum|isspace|isupper|islower|toupper|tolower|isprint)\s*\(" src   # arg must be unsigned char
  - grep -rnE "\bchar\s+\w+\s*=\s*\w*(buf|payload|data)\w*\[" src
- Flags/tools: -funsigned-char / -fsigned-char test builds; -Wchar-subscripts, -Wtype-limits

### C1-16 printf behaviour and integer width differ between host libc and target libc (newlib-nano %lld, unsigned long, uint32_t)
- Home: §4.2 Format String Vulnerabilities (add bullet) and §25.3 Compiler Warnings; §18 test strategy cross-ref
- Status: new
- Rows: 10 | Yield: high
- Evidence: neo-15/W3-newlib-nano: settings_store %lld/%llu on nRF52 newlib-nano printed ld/lu literally, every number lost at next reboot; W3-NANO-PRINTF: encode returned right count, write succeeded, RAM read fine, loss one reboot later; W3-host-libc-blind: host libc formats %lld correctly, round-trips under pio test, -Wformat cannot flag it; C02 (code-quality-2.0): unsigned long is 4 B on target, 8 B on native host; nRF52 uint32_t printf: uint32_t is long unsigned int, %08X needs casts; meshcom_settings.h census: unsigned long in 11+ members, 4 B target, 8 B host
- Draft:
  - **Host libc is a different implementation from the target libc:** newlib-nano `printf` without `_WANT_IO_LONG_LONG` emits `ld`/`lu` for `%lld`/`%llu`; the settings store wrote a well-formed file with `ld` in every number, the node looked healthy from RAM and lost its whole configuration one reboot later, while the native suite (glibc/macOS libc) and `-Wformat` stayed green (neo-15, W3-newlib-nano, W3-NANO-PRINTF, W3-host-libc-blind). `%f` needs `-u _printf_float` and `%f` scanf `-u _scanf_float` on newlib-nano (WEB-D10, not verified on nRF52). `unsigned long` is 4 bytes on target and 8 on host, `uint32_t` is `long unsigned int` on nRF52 so `%u` needs a cast (C02, neo-21); libm results differ between glibc and macOS (PF-T1, 2c1108e2-pf). *Check:* lint the nRF52 and nano sources for `%ll`, `%j`, `%q`, `%z`, `%f` without the link flag (`nano_printf_lint.py` rule set); assert the emitted bytes in a test, not only a round trip; use fixed-width types with `PRIu32` casts or `(unsigned long)`; add a target-side smoke test (print `%lld` once at boot in INSTRUMENT builds) for every libc-dependent construct.
- Grep:
  - grep -rnE "%[0-9.]*(ll|j|q|z|t)[diuxXo]" src   # forbidden in nRF52 sources
  - grep -rnE "\bunsigned long\b" src | head   # width 4 B target, 8 B host
- Flags/tools: -Wformat=2 (already in build_src_flags), -Wformat-signedness; lint over linked set

### C1-17 printf specifier and argument mismatch: wrong width, String object for %s, extra arguments, signed specifier on an unsigned id
- Home: §4.2 Format String Vulnerabilities and §25.3 Compiler Warnings (extends)
- Status: extends
- Rows: 21 | Yield: medium
- Evidence: 9283e6a3/PONG-SIGN-01: 32-bit msg_id printed with %03i, top-bit ids went on air negative; up#438: printf argument list does not match format, reporter says it crashes; up#430/up#429: printf %s receives a String object instead of c_str(), UB; CPP-W03: %u vs int, %li vs unsigned long, %llu vs unsigned long; N-30: %% branch wrote the pair then fell through, util=18%% on air-side logs; census printf: 0 raw sprintf in core src, src/ builds -Wformat=2 -Werror
- Draft:
  - **Specifier does not match the argument:** `%03i` of a 32-bit unsigned id prints a negative number when the top bit is set (the `{pong}{-427409305}` frame and a display that reads positional characters 14..16, 9283e6a3, PONG-SIGN-01, up#1286 1.2, PONG-RX-01, PONG-SIGN-CAUSE, test_pong_format; do not simply change to `%u`, which shifts the digit window, PONG-RX-01), `%s` given an Arduino `String`, extra or misordered arguments (up#430, up#438, up#451), `%lu` for a 32-bit value, `printlndeb(IPAddress)` binding to the `int` overload (up#1102 4.13), literal `%` unescaped or doubled by a rewrite loop (N-30, test_printfdeb_format, up#991). *Check:* build `src/` with `-Wformat=2 -Werror` (the project does; the census printf row found no live mismatch) and also the environments and test targets that do not inherit the flag; for every format that goes on air or into persisted text, a test pins the emitted bytes for the extreme values (0, INT_MAX, UINT_MAX, top bit set, negative).
- Grep:
  - grep -rnE "printf\s*\([^\"]" src   # non-literal format
  - grep -rnE "%0?[0-9]*[iu]\b" src | grep -i "msg_id\|id"
- Flags/tools: -Wformat=2 -Wformat-signedness -Werror=format-security on every env incl. t5-epaper and native

### C1-18 Non-literal format string and double-emit of an already formatted buffer
- Home: §4.2 Format String Vulnerabilities
- Status: covered
- Rows: 10 | Yield: high
- Evidence: SEC-02/F7-8/F6-3: Serial.printf(temp) re-parses received payload as format string, 672 of 25645 log lines contain %; BF-wformat2: -Wformat=2 would have flagged SEC-02 at once; up#1207 T5-01: data string passed as format string to lv_label_set_text_fmt; H-05 (REVIEW.md): never Serial.printf(buf) with mesh text. new evidence ids: 277, 334, 365, 403, 457, 472, 474, 477, 498 (223 for the T5-01 variant)

### C1-19 Struct layout, sizeof and on-disk formats differ across platforms and host; redeclared extern or ODR types disagree
- Home: §19.4 Struct Packing and Alignment (extends) and §20.1 Settings Schema Versioning
- Status: extends
- Rows: 13 | Yield: medium
- Evidence: neo-22b: host compiler lays struct out as 2008 bytes vs ARM 2000, golden proves bytes only against host; F4/AUD-F4: BOARD_HARDWARE uint8_t in four test TUs, extern int elsewhere, ODR violation; 283e3d56: inline reserved-pin lists differ per translation unit (ODR), RAK4631 refused WisBlock pins; MHEARD-EXTERN/R3-12: arrays re-declared by hand as extern, a missed one links silently at wrong width; D1-04-COMPAT: compat struct is an on-disk format, tidying unsigned int to uint32_t reinterprets bytes; census persisted layout: only MsgStoreFileV2 still raw sizeof(struct) to flash
- Draft:
  - **Layout is a property of compiler, ABI and declaration site:** a struct that is 2008 bytes on the host and 2000 on ARM (double alignment shifts offsets by 4) means a host golden proves nothing about the target (neo-22b); a hand-written `extern` or a test-local definition with a different type links without error (`extern int BOARD_HARDWARE` against `uint8_t`, F4/AUD-F4, F4, AUD-F4; `extern` mheard arrays at wrong width, MHEARD-EXTERN, R3-12; a hand declaration of `save_settings` with the wrong type, b4c41385-decl); header-inline tables differ per TU (283e3d56); a struct written raw to flash changes meaning when someone tidies a member type (D1-04-COMPAT, neo-21) or a member width (`char` slot with no room for the NUL, W3-CFGCHR). Padding in `memcmp`/hashed structs: census found one whole-struct compare, zeroed first. *Check:* every struct that is persisted, sent or compared has `static_assert(sizeof(S) == N)` and `offsetof` asserts, checked under the target compiler (contract under `#ifndef NATIVE_BUILD` if the host differs); declare every global once in a header that its definition includes; run the extern lint; on-disk structs carry a version and a size check on load, and must not be "tidied".
- Grep:
  - grep -rnE "^\s*extern\s+[A-Za-z_ ]+\s+\w+(\[[^]]*\])?\s*;" src --include=*.cpp   # extern in .cpp: must come from a header
  - grep -rnE "memcmp\([^,]+,[^,]+,\s*sizeof" src   # struct compare: padding
- Flags/tools: -Wodr with -flto; `static_assert(sizeof/offsetof)`; carve_extern_lint.py (10 files, 52 externs)

### C1-20 Unaligned access, type-punning casts and aliasing on strict-alignment cores
- Home: §19.4 Struct Packing and Alignment (extends)
- Status: extends
- Rows: 9 | Yield: low
- Evidence: bq27220 (census): *(uint32_t*)&buffer[2] reads 32 bit at odd offset on ESP32-S3, 3 sites, 1 hazardous; nrf_eth getMyMac (census): *(uint64_t*)NRF_FICR->DEVICEADDR, word aligned only, works (inferred); esp32_flash / config_json (census): *(float*)field via schema offsets, guarded by offsetof static_assert; census RX frame parsing: no (struct x*)buf over RX frames, wire fields read byte-wise; WEB-WDT-risk: CommonWebClient created by static_cast from WiFiClient, any added member is UB; CONF-endianness: claim of big-endian coordinates refuted, both MCUs little-endian
- Draft:
  - **Casting a byte pointer to a wider type:** `*(uint32_t*)&buf[2]` traps on Xtensa and Cortex-M0, may split into two loads on M4 (bq27220, inferred), violates strict aliasing at -O2, and `static_cast` of a base object to a derived class that adds members is undefined (WEB-WDT-risk). Census: RX frame parsing reads bytes and shifts (clean), schema-driven field casts are guarded by `static_assert(offsetof)`. Byte order: build multi-byte fields by shifts (`vGet16`), document the byte order once (TS-01), and do not claim a swap is missing without checking the MCU (CONF-endianness refuted). *Check:* grep casts of `buf`/`payload`/`data`/`frame` to `uint16_t*`/`uint32_t*`/struct pointers; replace by `memcpy` into a local or shifts; every remaining cast has an alignment argument written next to it.
- Grep:
  - grep -rnE "\*\s*\(\s*(u?int(16|32|64)_t|float|double)\s*\*\s*\)" src
  - grep -rnE "\(\s*(struct\s+\w+|\w+_t)\s*\*\s*\)\s*(buf|data|payload|frame)" src
- Flags/tools: -Wcast-align=strict, -Wstrict-aliasing=2, UBSan `-fsanitize=alignment` in native envs

### C1-21 Flag bits OR-ed into a numeric field (max_hop nibble)
- Home: §19.3 Enum and Boolean Type Safety (add bullet) and §14.4 MeshCom Protocol Safety
- Status: new
- Rows: 7 | Yield: high
- Evidence: up#1148: max_hop |= 0x20 into 4-bit hop nibble, guard max_hop>0 passes at budget 0, frame leaves with 15 hops; befund-maxhop-unterlauf: 17 wraps in 10 days on unattended relays; UDP paths still OR the flag; setlog-F3: hop byte printed with 0x20 app-offline flag, parser sees H23 for hop 3; 6ce07aa5-W05: app-offline flag set regardless of phone state, masked by encoder (latent); maxhop.h relayHopNext: relay decrement did not clamp 8-15 (inferred cause)
- Draft:
  - **Status flag stored in the bits of a counter:** `max_hop |= 0x20` puts the "app was offline" flag next to the 4-bit hop count; every reader that tests or decrements the field without masking sees a different number: `max_hop > 0` passes at hop budget 0 and the decrement borrows from the flag, so group/broadcast frames went on air with 15 hops (up#1148, 17 events, 5 unattended relays), the debug log printed `H23` for hop 3 (setlog-F3), the UDP twins still OR it (befund-maxhop-unterlauf), and a decrement without clamp of values 8..15 had the same effect. *Check:* for each packed byte, write the bit map once (mask constants, `HOP_MASK 0x0F`); every read of the numeric part masks; the flag lives in a separate bool or in a bit that no numeric reader sees; add a test that sets the flag at hop 0 and at hop max and runs the relay decision and the printer.
- Grep:
  - grep -rnE "max_hop\s*(\|=|&=|-=|\+\+|--)" src
  - grep -rnE "max_hop" src | grep -v "0x0F\|MAX_HOP"   # unmasked readers

### C1-22 Bit mask wider or narrower than the bit intended: 16-bit masks clear bit 15, `|=` where `&= ~mask` was meant, wrong bit chosen
- Home: §19.3 Enum and Boolean Type Safety (add bullet) and §20.1 Settings Schema Versioning
- Status: new
- Rows: 15 | Yield: high
- Evidence: up#1207 1.2 / bfb427a2 / K-13: --bme/--bmp/--bmx off masked sset3 with 0x7FEF, cleared NOPMOTHER 0x8000 and every bit above 16; a4da854c/CHG-01/02: --gateway pos and --netconsole off cleared bit 15 with 16-bit masks; up#441: analog filter off, analogcheck off, board led off used |= instead of &= ~mask; 37d7e3ac/TRK-03: first-boot mask 0x0035 set bDisplayTrack 0x20 while comment promised GPS 0x40; D2-05: three spellings of bit clear coexist, & 0x7Fxx also clears bit 15; mh_hw: & 0x7F stripped the MSB that carried "last sending"
- Draft:
  - **Mask arithmetic on a persisted bitfield word:** `x = x & 0x7FEF` clears bit 4 and every bit above 15 on a 32-bit word and bit 15 on a 16-bit one (NOPMOTHER cleared by `--bme off`, bfb427a2, up#1207 1.2, K-13, CMD-BMX; sset2 bit 15 by `--gateway pos`, a4da854c/CHG-01/02, a4da854c, up#1207 1.3, F-05); `|=` written for an "off" command sets more bits (up#441); a first-boot constant that sets a neighbouring bit (37d7e3ac/TRK-03, up#1238 2.4); an inverted command table column (D2-06b); a mask that strips a flag the reader needs (MH-01); a downgrade clamps bits above 15 to 65535 and enables every flag (a4da854c). Also `node_sset*` declared `int` where `uint16_t` is assumed. *Check:* every clear is `&= ~(MASK)` with a named constant that touches exactly the intended bit; grep `& 0x7F..`/`& 0xFF..` literals on settings words; a regression test scans the real command rungs and asserts the cleared bit set equals the intended one; each new mask names every bit it touches (F-05, REVIEW.md); stored words carry a migration for bits that change meaning (retired flag bits stay reserved).
- Grep:
  - grep -rnE "node_sset[0-9]*\s*=\s*node_sset[0-9]*\s*&\s*0x" src
  - grep -rnE "node_sset[0-9]*\s*&=\s*0x" src   # must be &= ~
  - grep -rnE "&\s*0x7[Ff]" src

### C1-23 Bool or enum built from an unchecked byte, or one state variable carrying two meanings (polarity, "off" vs "not fitted", negative logic)
- Home: §19.3 Enum and Boolean Type Safety (extends)
- Status: extends
- Rows: 8 | Yield: medium
- Evidence: LED-11: `bool bLED = BOARD_LED_ACTIVE_LOW` mixes logical lit state with pin level; LED-POL / ca985372: RM wrote HIGH/LOW hard-coded, active-low shared pin inverts led on; LED-10: BLED/CHGLED sent false on boards without the hardware, off conflated with not fitted; up#139: DISP true/false sent inverted, negative logic; up#541: --setout ON/OFF although pin level depends on wiring polarity, renamed high/low; up#1102 1.15 N-06: MCP port name byte 0xFF gives index 215, 1<<t_io UB from 32, write 3.4 kB past array
- Draft:
  - **Boolean or index that does not mean one thing:** a `bool` initialised from a board polarity macro mixes "lit" with "pin level" (LED-11, LED-POL, ca985372/LED-POL); `false` sent for hardware that is not fitted (LED-10: omit the key); `ON/OFF` commands on a pin whose level depends on wiring (up#541); a JSON flag with inverted logic (up#139); and an enum or table index built from an unchecked received byte (MCP port `0xFF` becomes index 215, up#1102 1.15 N-06). *Check:* separate logical state from electrical level and convert in one function with a compile-time check of the polarity macro (`#error` on other values); tri-state values (on, off, not present) are an enum or an omitted key, never a bool; every index derived from external bytes is range-checked against the array length (`< N`, not `<= N`) before use; every `switch` on an enum has a `default` that logs.
- Grep:
  - grep -rnE "bool\s+\w+\s*=\s*\w*(ACTIVE|LOW|HIGH)\w*" src
  - grep -rnE "\bswitch\s*\(" src   # default branch present
- Flags/tools: -Wswitch-enum, -Wcovered-switch-default (clang); cross-ref §B.9 COMP-04

### C1-24 `#if` on a bare macro or a misspelled macro: the preprocessor evaluates an unknown name as 0
- Home: §20.5 Compile-Time Configuration Drift and §B.9 Compile-Time Safety (extends)
- Status: extends
- Rows: 9 | Yield: high
- Evidence: N-10 / DRY-25: `#if defined(A) || (BOARD_E22_S3)` evaluates product-name macro as 0-0-0-1-0 = -1, true by accident; 28 BOARD_ macros; up#474: `#if CONFIG_IDF_TARGET_xxx` on valued macros, must be #if defined; CHG-03: typo XPOWERS_CHOP_AXP2101 so AXP2101 boards skip boot init; C07-DEFINED / R2-guards: scanner rule and review rule for defined(); census-B4 platformio.ini: -Wundef not enabled anywhere
- Draft:
  - **An undefined or non-numeric macro in an `#if` is silently 0 (or arithmetic on name parts):** PlatformIO strips the quotes of `-D BOARD_X=name`, so `#if (BOARD_X)` evaluates `esp32-s3-devkitc-1-n16r8` as `0-0-0-1-0 = -1` (true) in 12 guards across five sensor files; change one digit and the I2C workaround vanishes silently (N-10, up#1102 6.1 N-10, DRY-25, C07-DEFINED). A misspelled `XPOWERS_CHOP_AXP2101` compiled to nothing and left Supreme boards without init (CHG-03); `#if CONFIG_IDF_TARGET_x` on valued macros (up#474). *Check:* every `#if` on a board or feature macro uses `defined(X)`; board identity is a `-D X=1` flag with the name in a separate macro; enable `-Wundef` (it flags exactly this); a CI job greps `^\s*#\s*if\s+\(?\s*BOARD_`; for each new guard, check that an env without the flag compiles to the same code (R2-guards, P-04).
- Grep:
  - grep -rnE "^\s*#\s*if\s+\(?\s*(BOARD_|CONFIG_IDF)" src variants
  - grep -rnE "#\s*if.*\|\|\s*\(\s*[A-Z_0-9]+\s*\)" src
- Flags/tools: -Wundef (not enabled; census-B4), `pio project metadata` to verify macros per env

### C1-25 Statements that compile but do something else: assignment in condition, `>` for `->`, fall-through, misleading indentation, missing return, silent overload change
- Home: §25.3 Compiler Warnings and §B.9 Compile-Time Safety (extends)
- Status: extends
- Rows: 17 | Yield: medium
- Evidence: up#1207 T5-01 / 9d82ab5d: `if(e->code = LV_EVENT_CLICKED)` assignment; line_full_format j uninitialised; -Wall -Wextra found four defects at once; 87e3bcd9 / QA-AU-15: `_server>sendHeader(...)` is a comparison, hidden in a branch excluded on Safeboot; CPP-E05: missing return on a non-void path, UB; R2-04-UTF8: changed field type silently moved three calls to a different utf8ascii overload; neo-40: String==String content compares would become pointer compares on char[], always false; HEAP_TEST-ILLFORMED: double + const char* ill-formed, survives only inside an #ifdef no build defines
- Draft:
  - **Code the compiler accepts and no one reads:** assignment instead of comparison in an `if` (up#1207 T5-01, T5-01, 9d82ab5d/T5-01), `>` typed for `->` (87e3bcd9-typo, QA-AU-15), switch fall-through (up#277), misleading indentation (up#286), missing return (CPP-E05), an `std::atomic<int>` swap that breaks 50 uses and was reverted (up#781), an overload that changes when a field type changes (R2-04-UTF8, up#1102 4.13), `String==` becoming pointer compare when the field becomes `char[]` (neo-40), `-Wclobbered` after `setjmp` (WAVE0.2-a, up#290). The worst sit in branches no build compiles: `#ifdef HEAP_TEST` (HEAP_TEST-ILLFORMED), the Safeboot sync branch (QA-AU-15), `#if` arms of other boards. *Check:* build every env with `-Wall -Wextra -Werror` (src/ already does; t5-epaper only after 9d82ab5d), add `-Wduplicated-cond -Wduplicated-branches -Wlogical-op -Wimplicit-fallthrough`; for every branch no env compiles, compile it once by force (`-DHEAP_TEST`) or delete it; after a type change, re-check every overload and operator that takes the field; use `-Werror=parentheses`.
- Grep:
  - grep -rnE "if\s*\([^=!<>]*[^=!<>]=[^=][^)]*\)" src   # candidate assignment in condition (verify by compiler)
- Flags/tools: -Wparentheses, -Wimplicit-fallthrough, -Wmisleading-indentation, -Wreturn-type, -Wduplicated-cond, -Wlogical-op (last three not enabled, census-B4)

### C1-26 sizeof of the wrong object, or a bound that limits the source instead of the room (strncat/strncpy/serializeJson)
- Home: §4.4 Integer Overflow in Size Calculations and §25.2 Magic Numbers and Buffer Size Constants (extends)
- Status: extends
- Rows: 7 | Yield: medium
- Evidence: ping-sizeof: node_pingcall copy bound uses sizeof(node_call), harmless only while both are char[10]; F3-25: 20 strncat(dst, src, sizeof(dst)-1) bound the source, 107-132 B into char[100]; T3-2: uint8_t(sizeof(RcvBuffer)) truncates 510 to 254; F3-18: serializeJson bound is measureJson(doc) not sizeof(dest), 13 sites; F3-22: strncpy with n == sizeof(dest) leaves cMH unterminated; up#361: memset of msg_buffer with fixed size instead of sizeof (inferred)
- Draft:
  - **The bound names the wrong thing:** `sizeof(other_array)` as copy limit (ping-sizeof), `strncat(dst, src, sizeof(dst)-1)` limits the appended length, not the room left (F3-25), `strncpy(d, s, sizeof(d))` leaves no terminator (F3-22), `serializeJson` bounded by `measureJson` instead of the destination (F3-18), `memset(buf, 0, 300)` literal (up#361), `uint8_t(sizeof(buf))` (T3-2). *Check:* every bound expression is `sizeof(*the destination itself*)` minus what is already used (`sizeof(d) - strlen(d) - 1`) or one `snprintf` with its return checked; the size lives in one named constant with a `static_assert(sizeof(a) == sizeof(b))` where two arrays must agree; `sizeof` of an array parameter is a pointer size (see C1-28).
- Grep:
  - grep -rnE "strncat\s*\([^,]+,[^,]+,\s*sizeof" src
  - grep -rnE "strncpy\s*\([^,]+,[^,]+,\s*sizeof\([^)]*\)\s*\)" src
  - grep -rnE "memset\s*\([^,]+,[^,]+,\s*[0-9]+\s*\)" src
- Flags/tools: -Wstringop-truncation, -Wsizeof-pointer-memaccess, -Wformat-truncation=2

### C1-27 Classic C undefined behaviour with no MeshCom instance: integer promotion, signed overflow, shifts by width or of negatives, abs(INT_MIN), division and modulo by zero
- Home: §19.1 Implicit Narrowing Conversions (add bullet) and §4.4 Integer Overflow in Size Calculations
- Status: new
- Rows: 3 (classic; evidence below is a partial instance, not a census) | Yield: medium
- Evidence: T3-4: uint8_t minus constant promoted to int, sign lost at memcpy (promotion instance); up#1102 1.15 N-06: 1<<t_io is UB from 32 (shift instance); LTR390 calc (test_ltr390_calc): invalid gain/resolution gives 0 instead of divide by zero (guarded)
- Draft:
  - **(Classics; one or two MeshCom instances each, no systematic census.)** (a) *Integer promotion:* `uint8_t`/`uint16_t` operands are promoted to `int`, so `a - b` is negative, `~mask` of a `uint8_t` is a negative `int`, and `(uint8_t)x << 24` overflows `int` (T3-4). (b) *Signed overflow is UB:* `int` sums of attacker lengths or `millis()` differences held in `int` may be optimised away; use unsigned or checked builtins (`__builtin_add_overflow`). (c) *Shifts:* `1 << n` with `n >= 32` or negative, and `1 << 31` on `int`, are UB (N-06: `1<<t_io` from 32); use `1UL <<` and bound `n`. (d) *`abs(INT_MIN)`, `-INT_MIN`* stay negative; (e) *division and modulo by zero* on integers are UB in C and either trap or return 0 on Cortex-M depending on DIV_0_TRP; floats give inf and feed C1-01 (WX-01 / up#999 guards a zero gain). *Check:* for each divisor and modulus that comes from a setting, sensor or frame, confirm a non-zero guard dominates it; grep shifts whose count is not a constant; build native suites with `-fsanitize=undefined,integer`.
- Grep:
  - grep -rnE "<<\s*[a-z_]+\b" src   # non-constant shift count
  - grep -rnE "[^/]/\s*[a-z_]+\b|%\s*[a-z_]+\b" src   # divisor/modulus from a variable
- Flags/tools: -fsanitize=undefined (shift, signed-integer-overflow, integer-divide-by-zero), -Wshift-count-overflow, -Wshift-negative-value

### C1-28 Classic C/C++ traps with no systematic MeshCom instance: macro arguments with side effects and missing parentheses, operator precedence, bit-field order, sizeof of an array parameter, static initialisation order, implicit bool conversion of pointers
- Home: §B.9 Compile-Time Safety and §19.3 Enum and Boolean Type Safety (add bullets)
- Status: new
- Rows: 2 (classic; evidence below is a partial instance, not a census) | Yield: low
- Evidence: EXTRACT-CMDS-PRECEDENCE: nested #if levels joined with flat && lost precedence (generated logic); census-B6: static-init order, 7 sites judged, 0 hazardous (clean class)
- Draft:
  - **(Classics; kept so the checklist has no hole.)** (a) *Macros:* function-like macros evaluate arguments twice (`MIN(a, i++)`) and need parentheses around every parameter and the whole body; prefer `static inline`/`constexpr`. (b) *Precedence:* `a & b == c` parses as `a & (b == c)`; `x << 2 + 1`; `||` mixed with `&&` without parentheses (a tooling instance: nested `#if` levels joined flat lost the parenthesisation, EXTRACT-CMDS-PRECEDENCE). (c) *Bit-fields:* order, packing and signedness are implementation-defined; never overlay a wire format with a bit-field. (d) *`sizeof` of an array parameter* is the pointer size; pass the length. (e) *Static initialisation order:* a global object whose constructor reads another global, `Serial` or `Wire` before `setup()`; the census found 7 constructed globals, all taking constants only (census-B6, clean). (f) *Implicit bool of pointers and integers:* `if (p)` on a handle that may be -1 or 0 is a different test; compare explicitly. *Check:* grep each class once; document the result as clean when none is found.
- Grep:
  - grep -rnE "#define\s+\w+\([^)]*\)\s+[^(]" src   # function-like macro without outer parentheses
  - grep -rnE ":\s*[0-9]+\s*;" src --include=*.h   # bit-fields
- Flags/tools: -Wparentheses, -Wsizeof-array-argument, -Wsizeof-pointer-div; clang-tidy bugprone-macro-parentheses, bugprone-sizeof-expression

### C1-29 Buffer-size constants not tied to the field they describe; snprintf output needs more than the target holds
- Home: §25.2 Magic Numbers and Buffer Size Constants (extends)
- Status: extends
- Rows: 13 | Yield: medium
- Evidence: BUF-CONST: MAX_CALL_LEN 20 and LONGNAME_MAXLEN 20 referenced nowhere while real field is node_call[10]; PT-01-5: dst (<=9) and msg (<=150) checked separately but snprintf needs 162, last 3 chars vanish; up#1103 / FWDATE: char cfwdate[20] for DATE TIME needs 21, seconds cut; 2522dccb: fwAssetName buffers 40 B too small for the longest env name; INCLUDE-ORDER-MAXMHEARD: header included before board macro, mheard table 50 slots instead of 80; neo-83: memcpy of 21 bytes after snprintf filled 20, uninitialised byte stored in settings
- Draft:
  - **Constants that do not constrain anything:** `MAX_CALL_LEN 20` is referenced nowhere while the real field is `char[10]` declared three times, size constants live in three headers with no `static_assert` in compiled code (BUF-CONST); a header read before the board macro is set picks the wrong `MAX_MHEARD` branch (INCLUDE-ORDER-MAXMHEARD); each part of a format is bounded separately but their sum is not (`":{%s}%s"` needs 162, PT-01-5), a `char[20]` for a 20-char string plus NUL (up#1103), a suffix longer than the budget for the longest env (2522dccb), a `memcpy` of 21 bytes after 20 were written (NEO-83, neo-83, neo-21), and a settings buffer sized from a worst case with numerics left at defaults (4036 of 4096 B, silent all-or-nothing encode, OPT-07). *Check:* one `buffer_sizes.h` with `static_assert(sizeof(field) == CONST)` for every declaration of the same field; compute the worst case with every string at capacity and every number at its widest (`%.17g` is about 24 chars); `snprintf` return is compared with the buffer size and the failure is surfaced; unit tests use the longest board/env name and the maximum UTF-8 expansion.
- Grep:
  - grep -rnE "char\s+\w+\[(10|20|40|64)\]" src   # compare with the named constant for the same field
  - grep -rnE "snprintf\s*\(" src | grep -v "sizeof"   # literal size
- Flags/tools: -Wformat-truncation=2, -Wstringop-overflow, -Warray-bounds; `static_assert` in buffer_sizes.h

## Top patterns

**1. A one-byte length field narrower than the payload, then unsigned arithmetic on it, ends in a four-gigabyte memcpy.** `addBLEOutBuffer` stored `len + 4` in a `uint8_t`; for a 252..255 byte LoRa text the value wraps to 0..3, the consumer does `memcpy(dst, src, blelen - 4)`, the unsigned subtraction widens to `SIZE_MAX` and one RF frame hard-faults the node (N-04, F3-2). The same shape recurs at `msg_len - 2` (BUG-07), `uint16 -> int8_t` (T3-1), `uint8_t(sizeof(buf))` (T3-2), 13 BLE register builders (UP-01) and in the mobile app (up#1343); the visible limit (298) differed from the effective one (245/244). *Check:* every length or count prefix is at least as wide as its maximum payload, the clamp reserves the header bytes, every `len - k` is preceded by `len >= k`, and there is a worst-case test at 0, 1, MAX-1, MAX, MAX+1. → §19.1, §4.4 (C1-12)

**2. The host libc is not the target libc.** `%lld` on nRF52 newlib-nano printed `ld` for every settings number; the file was well formed, RAM looked fine, and the whole configuration was lost one reboot later, while the native suite and `-Wformat` stayed green (neo-15, W3-NANO-PRINTF, W3-host-libc-blind). Struct layout (2008 vs 2000 bytes, neo-22b), `unsigned long` width (4 vs 8 bytes, AUD-F6: the native millis shim could not wrap) and char signedness fail the same way. *Check:* lint nRF52 sources for `%ll %j %q`, assert emitted bytes in tests rather than round trips, `static_assert(sizeof/offsetof)` under the target compiler, keep the shim clock `uint32_t`. → §4.2, §19.4 (C1-16, C1-19, C1-13, C1-15)

**3. Fast-math folds NaN guards away.** nRF52 builds with `-Ofast`, so `isnan()`/`isfinite()`/`x != x` are constants and unknown positions printed as `lat=N nan` (MC5-isnan, bench 2026-09-26); RAK4631 had to move to `-Os` (up#1186). Plain `isfinite` guards remain in settings_store, config_json and pos_filter. *Check:* read the effective flags of every env; where `-Ofast`/`-ffast-math` is present replace each NaN test with a finite out-of-range sentinel or an IEEE bit test, and keep a native env built `-O2 -ffast-math` to run the NaN suites. → §19 (NEW 19.6), §B.9 (C1-02)

**4. NaN has entry points and no exit guard.** Seven of eight NaN guards in `PositionToAPRS()` compared `cpress` instead of their own buffer, so `/H=nan` went on air (N-32, N-34); nan/inf in a stored or imported setting was loaded as is and a NaN coordinate reached the encoder (SETTINGS-NAN-01); a BMx280 NaN was turned into 0.0 and reported as a valid reading (census); only 2 of 6 sensor drivers check at all. *Check:* one `isfinite` plus range test at every float producer (sensor, parser, settings load/import), refusal rather than substitution at every sink (APRS, JSON, flash), and a native test that injects NaN into each input separately. → §19 (NEW 19.6) (C1-01)

**5. A text parser wider than the field grammar, feeding an unchecked cast.** `sscanf("%lf")` accepted `1e99`, `inf` and `nan`; `(int)(lon / 100.0)` is undefined behaviour out of range; the bounded model checker found it (APRS-POS-RANGE-01, up#1342). Siblings are open: `/X=` float and int tags (`%i` reads `010` as 8), `--utcoff`, `--maxv`, the T-Deck setup page (11 of 14 judged float-scanf sites lack a range or finite check), and "48,5" reads as 48 outside the web handlers. *Check:* for every text-to-number site on external input require full-consume, the return count, a finite test and a range test before any cast, and enter `48,5`, `1e2`, `nan`, `abc` into every UI. → §4.3, §19 (NEW 19.6) (C1-03, C1-04)

**6. One quantity stored in two representations: magnitude plus hemisphere letter versus signed degrees.** Settings hold magnitude with `node_lat_c`/`node_lon_c`; callers expected signed degrees, so 87.6 W went out as 87.6 E, the TRACK turn beacon dropped W and S, distances mixed magnitude with signed neighbours (a 10 km neighbour shown at about 7000 km), and the T-Deck tested the wrong letter (`lat_c == 'W'`) so both branches were dead (up#1279, up#1284, G03). *Check:* exactly one accessor per quantity, every reader lists the form it expects, and a test places nodes in all four quadrants and on the zero lines. → §19 (NEW 19.7) (C1-11)

**7. A sentinel inside the value domain.** `lat == 0.0 || lon == 0.0` rejects the equator and prime meridian (17 `== 0.0` sites, census), pin 0 as "no pin" while GPIO0 is the PRG button on 13 variants (189a3c5b), battery 0 % indistinguishable from no battery (up#1102 6.6), a `999` MHz sentinel reaching `radio.setFrequency` and saved only by RadioLib's range check (RF-08), two "not set" TX-power sentinels (#1132). *Check:* for each field state its legal range and prove the sentinel lies outside it on every board; prefer a validity flag; never average or encode a value read through the "no data" path. → §19.3, §19 (NEW 19.7) (C1-10)

**8. A status flag OR-ed into a counter, and 16-bit masks on a wider word.** `max_hop |= 0x20` put the app-offline flag in the hop nibble; `max_hop > 0` passed at budget 0, the decrement borrowed from the flag and group frames left with 15 hops (up#1148, 17 events, 5 unattended relays). `x & 0x7FEF` on a settings word cleared NOPMOTHER and every bit above 15 (up#1207, bfb427a2). *Check:* write the bit map once with mask constants; every numeric read masks; every clear is `&= ~(MASK)` touching exactly the intended bit, pinned by a test over the real command rungs. → §19.3, §14.4, §20.1 (C1-21, C1-22)

## Proposed new sections

- **§19.6 Floating-point hazards** (place after §19.5). Scope: NaN/inf entry and propagation, fast-math, float parsing and casts, decimal comma, float compare, packed or out-of-precision floats, integer quantisation. P-ids: C1-01, C1-02, C1-03, C1-04, C1-05, C1-06, C1-07. Intro: "A float is a number plus a set of values that are not numbers; every producer must reject them at the boundary and every build flag that changes their semantics must be known. The checks below cover where NaN enters, how it reaches flash and the air, and why a guard can be compiled away."
- **§19.7 Units, signs and sentinels** (place after §19.6). Scope: unit and scale confusion, per-platform units of one key, hemisphere and sign, sentinel collisions. P-ids: C1-08, C1-09, C1-10, C1-11. Intro: "Most type bugs that survive the compiler are meaning bugs: the type is right and the unit, the sign or the 'unknown' marker is not. For every number that crosses a platform, an API or a storage boundary, state its unit, its legal range and its representation once, and test the extremes."
- **§19.8 Platform and ABI differences between host tests and target** (place after §19.7). Scope: char signedness, libc printf behaviour, type widths, struct layout, alignment, ODR. P-ids: C1-15, C1-16, C1-19, C1-20 (C1-13 cross-referenced). Intro: "A green native suite proves behaviour on the host compiler, the host libc and the host ABI. Every construct that depends on any of the three needs a target-side check or a lint, because the failure appears only on the board."
- Remaining patterns stay in existing sections: C1-12, C1-13, C1-14 (§19.1, §19.2, §4.4), C1-17, C1-18 (§4.2), C1-21, C1-22, C1-23 (§19.3), C1-24, C1-25 (§20.5, §25.3, §B.9), C1-26, C1-29 (§25.2, §4.4), C1-27, C1-28 (classics, §19.1/§B.9).

## Unassigned

- TOOL-02 [row 7] (from: archive-defects-1): regex substring match in a log tool, not firmware; -> tooling condenser
- TD-KBL [row 9] (from: archive-defects-1): inverted condition, logic error (not type or language); -> C2
- N-25-A3 [row 12] (from: archive-defects-1): dead or tautological condition; -> C2
- INA226-HELTEC-01 [row 32] (from: backlog-2): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- AU-28 [row 36] (from: backlog-2): network/OTA header or DHCP limit; -> network/OTA condenser
- GPS-03 [row 40] (from: backlog-2): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-07 [row 41] (from: backlog-2): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- OPT-D4 [row 46] (from: backlog-2): two setters write each other's field (copy-paste swap), not a type class; -> C2 (DRY)
- TD-08 [row 49] (from: backlog-2): T-Deck key remap logic; -> C2/UI condenser
- TD-16 [row 50] (from: backlog-2): inverted condition, logic error (not type or language); -> C2
- BAND869-01 [row 52] (from: backlog-journal-1): range or feature gap in a setter or table; -> config/range condenser
- GPS-HDOP-KF [row 54] (from: backlog-journal-2): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-05b [row 55] (from: backlog-journal-2): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-05a [row 56] (from: backlog-journal-2): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- TLM-05 [row 57] (from: backlog-journal-2): range or feature gap in a setter or table; -> config/range condenser
- GPS-11-W1 [row 68] (from: campaigns-1): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- census-B1 [row 116] (from: census-tautology): dead or tautological condition; -> C2
- TD-16 [row 118] (from: changelog): inverted condition, logic error (not type or language); -> C2
- GPS-07 [row 119] (from: changelog): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-02..04 [row 121] (from: changelog): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- up#1119 [row 122] (from: changelog): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- N-29 [row 126] (from: changelog): RadioLib read length passed by value, length never read back (N-29); -> LoRa RX/uninitialised-data condenser
- OPT-D4 [row 141] (from: changelog): two setters write each other's field (copy-paste swap), not a type class; -> C2 (DRY)
- mbedtls#5 [row 143] (from: formal-libs): library review finding (mbedtls sign aliasing, NimBLE index); -> library-review condenser
- nimble#10 [row 144] (from: formal-libs): library review finding (mbedtls sign aliasing, NimBLE index); -> library-review condenser
- - [row 146] (from: formal-repo): nRF52 String semantics versus ESP32; -> platform-divergence condenser
- c462d018/GWACK-01 [row 163] (from: gitlog-2): two clock reads for two frames; -> time/mesh condenser
- up#480 [row 186] (from: issues-1): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- up#380 [row 187] (from: issues-1): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- up#656 [row 191] (from: issues-2): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- up#665 [row 192] (from: issues-2): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- up#910 [row 193] (from: issues-2): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- tdeck-K1,K2,F2,F3 [row 202] (from: plans): mixed row (several unrelated T-Deck findings); -> UI condenser, split
- up#1102 1.18 [row 210] (from: prs-1): dead or tautological condition; -> C2
- up#1140 2 [row 214] (from: prs-1): inverted condition, logic error (not type or language); -> C2
- up#1200 [row 219] (from: prs-2): offset applied in some drivers only, parallel-implementation drift; -> C2 (DRY)
- SEC-01 [row 233] (from: quality): auth bypass logic (SEC-01); -> security condenser
- GPS-07 [row 246] (from: rca-1): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-05b [row 248] (from: rca-1): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-01..04 [row 258] (from: release): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- f2d6532f [row 265] (from: rest-1): RadioLib read length passed by value, length never read back (N-29); -> LoRa RX/uninitialised-data condenser
- GPS-11 [row 267] (from: rest-1): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- - [row 269] (from: rest-2): range or feature gap in a setter or table; -> config/range condenser
- test_aprs_wx_format [row 282] (from: suites-1): wire byte budget and frame formatting; -> protocol/wire condenser
- GPS-11 test_pos_filter [row 286] (from: suites-3): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- RTC-1 [row 291] (from: suites-4): time or clock handling; -> time condenser
- WX-01-telemetry [row 297] (from: suites-4): wire formatter (telemetry digits); -> protocol condenser
- - [row 299] (from: workflow-notes): mesh/NBR design finding; -> mesh condenser
- UP-03 [row 305] (from: archive-defects-1 (2nd)): UI projection or display design; -> UI condenser
- GPS-03 [row 308] (from: archive-defects-1 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- GPS-04 [row 309] (from: archive-defects-1 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- CA-BND01 [row 310] (from: archive-defects-1 (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- gps-F2 [row 312] (from: archive-defects-2 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- - [row 314] (from: archive-other-1 (2nd)): dead or tautological condition; -> C2
- GPS-01 [row 316] (from: archive-other-1 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- P8 [row 317] (from: archive-other-2 (2nd)): substring index on short payload; -> input-validation condenser
- - [row 318] (from: archive-other-2 (2nd)): msg_id packing with millis() destroys id bits (not a language class); -> protocol condenser
- F1/F2/F3 [row 319] (from: archive-other-2 (2nd)): merge, mechanical-rewrite or build-flag workflow; -> workflow/build condenser
- - [row 324] (from: archive-other-2 (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- CSMA-02 [row 329] (from: backlog-2 (2nd)): CSMA slot timing; -> RF condenser
- BLE-SET-01 [row 330] (from: backlog-2 (2nd)): BLE attribute or MTU limit; -> BLE condenser
- TBEAM1W-PWR-02 [row 331] (from: backlog-2 (2nd)): PA drive versus supply; -> hardware condenser
- APRS-TXT-01 [row 332] (from: backlog-2 (2nd)): wire byte budget and frame formatting; -> protocol/wire condenser
- GPS-01 [row 336] (from: backlog-2 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- R2-04-1 [row 337] (from: backlog-2 (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- MECH-REWRITE [row 339] (from: backlog-2 (2nd)): merge, mechanical-rewrite or build-flag workflow; -> workflow/build condenser
- UP-03 [row 342] (from: backlog-journal-1 (2nd)): UI projection or display design; -> UI condenser
- CHARS-01-cp437 [row 349] (from: campaigns-1 (2nd)): UI projection or display design; -> UI condenser
- GPS-11-motion [row 350] (from: campaigns-1 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- WIRE-02 [row 352] (from: campaigns-2 (2nd)): wire byte budget and frame formatting; -> protocol/wire condenser
- - [row 353] (from: campaigns-2 (2nd)): time or clock handling; -> time condenser
- BAT-03 [row 356] (from: campaigns-2 (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- - [row 357] (from: campaigns-2 (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- BLE-N2 [row 358] (from: campaigns-2 (2nd)): BLE attribute or MTU limit; -> BLE condenser
- BAT-NOISE [row 360] (from: campaigns-2 (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- N-29 [row 362] (from: catalogue (2nd)): RadioLib read length passed by value, length never read back (N-29); -> LoRa RX/uninitialised-data condenser
- F2-16 [row 366] (from: catalogue (2nd)): ISR variable without volatile; -> concurrency condenser
- F3-5/SEC-04 [row 367] (from: catalogue (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- F3-10 [row 368] (from: catalogue (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- F3-23 [row 376] (from: catalogue (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- F3-24g [row 378] (from: catalogue (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- T3-8 [row 380] (from: catalogue (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- census-A9 [row 381] (from: census-bus-init (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- census-B4 [row 382] (from: census-bus-init (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- CMD-MATCH [row 385] (from: census-bus-init (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- CPP-W06 [row 386] (from: census-bus-init (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- - [row 399] (from: census-silent (2nd)): ignored return and invisible counters; -> silent-fail condenser
- BAT-01/02 [row 401] (from: changelog (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- 13 [row 404] (from: changelog (2nd)): wire byte budget and frame formatting; -> protocol/wire condenser
- D3 [row 405] (from: changelog (2nd)): unbounded output assembly (AT_PRINTF); -> memory-safety condenser
- D2-10 [row 409] (from: changelog (2nd)): command prefix matching order; -> command-parsing condenser
- WEB-D2 [row 412] (from: formal-libs (2nd)): indexOf -1 substring (web parser); -> input-validation condenser
- WIRE-02 [row 415] (from: formal-libs (2nd)): wire byte budget and frame formatting; -> protocol/wire condenser
- LWIP-2 [row 418] (from: formal-repo (2nd)): network/OTA header or DHCP limit; -> network/OTA condenser
- 938f0031 [row 425] (from: gitlog-1 (2nd)): merge, mechanical-rewrite or build-flag workflow; -> workflow/build condenser
- 83779774 [row 427] (from: gitlog-1 (2nd)): merge, mechanical-rewrite or build-flag workflow; -> workflow/build condenser
- up#1102 [row 433] (from: gitlog-2 (2nd)): aggregate row, details not listed; -> orchestrator spot-check
- up#168 [row 435] (from: issues-1 (2nd)): cause not stated, UDP batt field always 100 (unverifiable); -> orchestrator spot-check
- up#478 [row 440] (from: issues-1 (2nd)): sensor settling at start; -> hardware condenser
- up#279 [row 442] (from: issues-1 (2nd)): ADC freeze, cause not stated; -> hardware condenser
- up#817 [row 443] (from: issues-2 (2nd)): cause not stated (temp1 = 0 for remote stations); -> orchestrator spot-check
- up#863 [row 444] (from: issues-2 (2nd)): unbounded String growth; -> memory condenser
- D2-10 [row 469] (from: quality (2nd)): command prefix matching; -> command-parsing condenser
- K-05 [row 475] (from: quality (2nd)): mesh/NBR design finding; -> mesh condenser
- L-12 [row 478] (from: quality (2nd)): stale code comment; -> review-process condenser
- QRT-F9b [row 481] (from: rca-2 (2nd)): RSSI threshold versus noise floor; -> RF condenser
- GPS-07 (point 205) [row 482] (from: release (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- POSTIME-177 (up#1126) [row 483] (from: release (2nd)): time or clock handling; -> time condenser
- UTIL-255 [row 485] (from: release (2nd)): channel utilisation from fixed length; -> LoRa condenser
- N-29 [row 486] (from: release (2nd)): RadioLib read length passed by value, length never read back (N-29); -> LoRa RX/uninitialised-data condenser
- - [row 490] (from: rest-2 (2nd)): time or clock handling; -> time condenser
- - [row 491] (from: rest-2 (2nd)): mesh/NBR design finding; -> mesh condenser
- - [row 493] (from: rest-2 (2nd)): mesh/NBR design finding; -> mesh condenser
- T3-8 [row 497] (from: review-dir-1 (2nd)): buffer sizing, uninitialised member or concurrency detail; -> memory-safety/concurrency condenser
- F2-13 [row 499] (from: review-dir-1 (2nd)): FromISR call from task context; -> concurrency condenser
- BAT-01/TM-38 [row 504] (from: suites-1 (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- BLE-N2 [row 506] (from: suites-1 (2nd)): BLE frame clamps and MTU counters; -> BLE condenser
- TD-23 [row 507] (from: suites-1 (2nd)): UI projection or display design; -> UI condenser
- GPS-02 / GPS-03 [row 508] (from: suites-2 (2nd)): GPS/altitude filter design and tuning, not a type or language class; -> GPS/sensor condenser
- INA226-CAL-01 [row 509] (from: suites-2 (2nd)): sensor or ADC calibration constant, hardware measurement; -> hardware/power condenser
- FORMAL-02-W6 request [row 512] (from: suites-4 (2nd)): web head parser model; -> input-validation condenser
- R2-04 [row 513] (from: workflow-notes (2nd)): merge, mechanical-rewrite or build-flag workflow; -> workflow/build condenser

Rows to spot-check (contradictory, unverifiable or only inferred):

- RF-04 [rows 61 and 138] (from: backlog-2, changelog): row 61 says the guard band was "ten times too wide" and unsatisfiable on 868; row 138 says "range too narrow at 70 cm" with 1.25 MHz vs 0.125. Both agree on /100.0 vs /1000.0; the direction of the error differs. C1-08 cites only the wrong divisor.
- PONG msg_id [rows 150, 230, 262 vs 251] (from: gitlog-1, prs-2, release, rca-1): 150/230/262 say negative ids went on air; 251 (PONG-RX-01) says the signed print is harmless and must not change to %u. 251 predates the pong_format.h fix; treat it as the earlier assessment.
- up#1113 [row 195] (from: issues-2): altitude 510 m sent as 1673, "cause not stated"; weak C1-09 evidence only.
- RM-RADIO-UNIT [row 26] (from: backlog-2): "cause not stated"; supporting evidence in C1-08 only.
- maxhop.h relayHopNext [row 232] (from: prs-2): "cause inferred", not yet upstream; supports C1-21, not its only evidence.
- MC5-W3 [row 283], bq27220 and nrf_eth census [rows 108, 111], abs() census [row 99]: marked inferred; cited as such, never sole evidence.
- up#168 [row 435] and up#817 [row 443]: "cause not stated"; left unassigned.
- Row 202 (tdeck-K1,K2,F2,F3) mixes four unrelated findings; left unassigned.
- Duplicates across gatherers: N-34/N-32/APRS-NAN-214/up#1142 3 (rows 18, 58, 117, 215, 256, 287, 363), G03/TD-15/TD-HEMI (rows 14, 22, 47, 201, 224, 429, 432) and BUG-07/N-04 (many rows) are the same defects reported several times; Part 1 counts rows, not distinct defects.
- Census rows with a clean result (101, 104, 105, 107, 113, 383) appear as negative evidence (class checked, no hazard), not as defects.


## Coverage ledger

rows in topic file: 508; assigned: 386; unassigned: 122; patterns: 29 (new 17, extends 11, covered 1)
