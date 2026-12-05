# E2 Build: patterns (compiler flags, per-board `#ifdef` drift, dependencies, toolchain, reproducibility)

Source: `/tmp/audit-research/w2/E2-build.rows.md` (382 primary, 156 secondary rows), `macro-never-defined.txt` (40 candidates; a macro may come from the framework, so treat it as a candidate list), notes-all.md. Row counts per pattern are exclusive: each row is counted under one pattern only; evidence ids may come from a neighbouring pattern.

---

## Part 1: Patterns

### E2-01 Env overrides `build_flags` instead of extending the base

- Home: §18.3 Build Warning Audit (and §20.5 Compile-Time Configuration Drift)
- Status: new
- Rows: 22 | Yield: high
- Evidence:
  - W0.2 (five ESP32 envs lacked -Wall -Wextra -Werror; 68/2/2/2 warnings hidden)
  - BUF-WFLAGS (9 of 34 envs override build_flags, lose the warning set)
  - F1-6 (same envs also lose the CONFIG_BT_NIMBLE_* buffer tuning)
  - NIMBLE-PREP-VARIANTS-01 (prepare-write limits missing in eight envs)
  - BF-coredebug (CORE_DEBUG_LEVEL=0 repeated per env)
  - D4-W6a-SRCFILTER (four envs own `build_src_filter`, new dir broke them)
- Draft:
  - **Envs that replace `build_flags` instead of extending the base silently lose every shared setting:** a variant that writes its own `build_flags` (or `build_src_filter`, `build_unflags`) without `${base.build_flags}` gets none of the base's warnings, `-Werror`, `CORE_DEBUG_LEVEL`, `-fno-exceptions`, loop stack size, `--wrap` link flags, NimBLE buffer limits or source-filter exclusions. Each global flag added later misses the same envs again (MeshCom: five ESP32 envs without `extends = esp32` built without `-Wall -Wextra -Werror` until 2026-10, W0.2/BF-standalone/WAVE0.2-c; 9 of 34 envs warning-free and 11 without NimBLE tuning, BUF-WFLAGS/F1-6; CORE_DEBUG_LEVEL=0 repeated in five envs, BF-coredebug/83779774; NimBLE att-value and prepare-write limits missing in eight envs, 71705b36/NIMBLE-PREP-VARIANTS-01; `lwip_wrap.py` flags did not reach e-paper and t_deck_pro links, LW-wrap; four envs with their own `build_src_filter` broke when a new `ui_common` dir appeared, D4-W6a-SRCFILTER). _Check:_ dump every env's resolved config (`pio project config --json-output`) and diff each key group (warnings, defines, unflags, src filter, link flags, lib_deps) against the base; every env that does not inherit must list the keys it drops. Put the diff into the gate as a golden baseline (E2-33), and require that any new global flag lands with a grep of the envs that do not inherit it.
- Grep:
  - `grep -nE '^\[env:|^extends|^build_flags|^build_src_flags|^build_unflags|^build_src_filter' platformio.ini variants/*/platformio.ini`
  - `pio project config --json-output | python3 -c 'import json,sys; ...'` (compare per-env key sets)
- Flags/tools: `pio project config`, effective-config diff (E2-33)

### E2-02 Warnings-as-errors covers only part of the build

- Home: §18.3 Build Warning Audit
- Status: extends (§18.3 says only "check -Wall -Wextra / -Werror"; it does not ask what -Werror covers)
- Rows: 15 | Yield: high
- Evidence:
  - BF-werror-scope (-Werror only for src/, third-party and flag redefinitions never fatal)
  - BF-loopstack (CONFIG_ARDUINO_LOOP_STACK_SIZE redefinition warning not fatal, flag lost)
  - F6-5 / Nr 71 (-Werror refused on an unmeasured premise: stock had 4 warnings in src/)
  - BF-nativeflags (native test envs -Wall -Wextra without -Werror, inferred)
  - up#1118b (-Wall in build_flags: over 23,000 core warnings buried real ones)
  - CA-COMP01 (-Wall -Wextra without -Werror, later added on build_src_flags)
- Draft:
  - **`-Werror` that is scoped, or absent, must be audited for what it does not cover:** MeshCom puts `-Wall -Wextra -Wformat=2 -Werror` in `build_src_flags` (src/ only) because the same flags in `build_flags` hit the Adafruit core and SoftDevice headers with over 23,000 `-Wunused-parameter` warnings (up#1118b, BF-wall-nrf). The cost: warnings in libraries and in the command-line flags themselves (macro redefinition, a misnamed `-D`) are never fatal (BF-werror-scope), so a flag silently overridden by the framework's `sdkconfig.h` went unnoticed (BF-loopstack). Native test envs ran `-Wall -Wextra` without `-Werror`, so warnings in the tested production code do not fail the gate (BF-nativeflags, inferred). The exception to `-Werror` that rested on "it would break on existing warnings" was never measured (stock had 9 warnings, 4 in src/; F6-5). _Check:_ (1) count the envs and the translation units covered by `-Werror` against all envs; (2) measure the real warning count before accepting an exception; (3) keep redefinition warnings fatal for the config layer, e.g. a `pre:` script that greps the compile log for `redefined` / `-Wbuiltin-macro-redefined`, or compile a one-line TU with the `-D` list under `-Werror`; (4) put `-Werror` on native test envs too, with third-party stubs under `-isystem`.
- Grep: `grep -nE '\-Werror|build_src_flags|-Wall|-Wextra' platformio.ini variants/*/platformio.ini`
- Flags/tools: `-Werror`, `-Wall -Wextra -Wformat=2`, `-isystem` for third-party headers

### E2-03 Warnings the census found not enabled: the recommended flag set

- Home: §18.3 Build Warning Audit (replace the "What to look for" list), §25.3 Compiler Warnings, Appendix B.9 COMP-01
- Status: extends (§18.3/§25.3/B.9 name only `-Wall -Wextra -Werror`, `-Wformat`, `-Wsign-compare`, `-Wswitch-enum`)
- Rows: 11 | Yield: high
- Evidence:
  - census-B10 (no -Wuninitialized note, no -ftrivial-auto-var-init, pinned gcc older than 12 inferred)
  - census-B4 (-Wduplicated-cond/-branches/-logical-op not enabled; cppcheck 43 knownCondition)
  - F6-12 (no -Wconversion, no -Wformat=2; 425 conversion warnings, 1 format bug)
  - CQ-07 (-Wvla, -Wformat-truncation=2, -Wconversion off; would have caught cfwdate[20], VLAs, 22 uint8_t length sites)
  - F3-4b (no -Wvla, -Wsign-compare, -Wformat-security, -fstack-protector)
  - T3-5 (-Wsign-compare does not fire after promotion; only -Wsign-conversion would)
  - 102 (-Wformat-truncation found `cfwdate[20]`; not in default level)
- Draft:
  - **State the warning set explicitly and list what is off; each missing flag has a defect class it would have caught:** MeshCom builds src/ with `-Wall -Wextra -Wformat=2 -Werror` only (census-B10, census-B4). The checklist item is the full set below, with the instance in the MeshCom history where one existed; measure each flag's warning count before enabling and enable it one flag at a time.
    - `-Wformat=2` (non-literal format strings; would have flagged SEC-02 `printfdeb` at once, BF-wformat2, up#1115), `-Wformat-truncation=2` (found `cfwdate[20]` needing 21 bytes, 102; `node_short char[6]`, BF-fnoexc), `-Wformat-security`.
    - `-Wconversion -Wsign-conversion` (425 warnings, 236 `-Wconversion` sites in src/, F6-12/BUF-WFLAGS; `uint8_t` length arithmetic in 22 sites, CQ-07; int vs size_t compares that `-Wsign-compare` misses after promotion, T3-5); `-Wsign-compare` for the rest.
    - `-Wvla` (attacker-sized VLAs, BLE-sized arrays; CQ-07, F3-4b); `-Warray-bounds=2`, `-Wstringop-overflow`, `-Wnull-dereference`.
    - `-Wduplicated-cond -Wduplicated-branches -Wlogical-op` (cheapest additions for the tautology/copy-paste class; not enabled, census-B4); `-Wundef` (found two product-name arithmetic guards only this way, N-10; see E2-10).
    - `-Wshadow`, `-Wdouble-promotion` (float to double on a Cortex-M4F/Xtensa single-FPU target), `-Wfloat-equal`, `-Wcast-align` and `-Waddress-of-packed-member` (struct overlays on LoRa/BLE byte buffers), `-Wcast-qual`, `-Wwrite-strings` (string constant passed as `char*`, up#543), `-Wswitch-enum`/`-Wimplicit-fallthrough` (unreviewed fallthrough, up#277).
    - Hardening: `-fstack-protector-strong` (stack canaries are on in some envs and cost 21.8 KB, SIZE-03; absent elsewhere, F3-4b), `-ftrivial-auto-var-init=zero` or `=pattern` (gcc 12+ only; the pinned ESP32 and nRF52 toolchains are older, so it is unavailable and `-Wmaybe-uninitialized` is the only net; an uninitialised `char[]` read by `%s` passed the build and was found by cppcheck only, census-B10), `-D_FORTIFY_SOURCE` where the libc supports it.
    - Static analysers on top: cppcheck (`knownConditionTrueFalse` 43, C-style casts 415, `shadowVariable` 15 in `docs/code-review.md`, CPP-STYLE) with a gate; `-fanalyzer` where the compiler has it.
      _Check:_ write the active warning set per env into the audit report (from `pio project config` / the compile database), list each flag above as on, off, or impossible on the pinned compiler, and for each "off" give the count of warnings it produces today. A warning that is globally off must have a named reason (E2-04).
- Grep:
  - `grep -nE 'Wconversion|Wsign-conversion|Wshadow|Wundef|Wduplicated|Wlogical-op|Wcast-align|Wdouble-promotion|Wfloat-equal|Wvla|stack-protector|trivial-auto-var-init' platformio.ini variants/*/platformio.ini` (census: 0 for Wuninit/Wmaybe/ftrivial before; Wformat=2 present)
- Flags/tools: all flags above; `cppcheck`, `pio check`, `-fanalyzer`

### E2-04 Warnings suppressed with `-Wno-*`, and why

- Home: §18.3 Build Warning Audit
- Status: new
- Rows: 5 | Yield: medium
- Evidence:
  - WAVE0.2-e (-Wextra broke idiomatic ESP-IDF struct init; flag dropped from the -Werror set)
  - BF-wno-mfi (-Wno-missing-field-initializers: fields are IDF-version dependent; could hide a forgotten member)
  - BF-wno-unused (-Wno-unused-parameter on nRF52 and one ESP32 board; no commit rationale for T-ETH-ELITE)
  - BF-wno-braces (-Wno-missing-braces so a copied struct stays byte-identical to the header)
  - WAVE0.2-d (~33,000 -Wunused-parameter from SVCALL macro expansions in Nordic headers)
- Draft:
  - **Every `-Wno-*` in the build config is a standing exception: scope it, name its reason, and see what it hides:** `-Wno-missing-field-initializers` exists because ESP-IDF structs (`i2s_driver_config_t`) gain fields per IDF version (WAVE0.2-e, BF-wno-mfi) but it also hides a forgotten member in our own structs; `-Wno-unused-parameter` is on for nRF52 src/ because of Nordic SVCALL expansions (WAVE0.2-d) and on one ESP32 board with no recorded reason (BF-wno-unused); `-Wno-missing-braces` keeps a test-copied settings struct identical to the header (BF-wno-braces). _Check:_ list every `-Wno-` per env; for each, ask whether it can be scoped to one file (`#pragma GCC diagnostic` around the IDF init, or `-Wno-` in a per-file flag) instead of the whole tree, and temporarily remove it to count what it hides in code we own. A suppression without a comment explaining the third-party source is a finding. Also grep for `-w` and `-fpermissive` (E2-43).
- Grep: `grep -rnE '\-Wno-|diagnostic ignored|-w( |$)|-fpermissive' platformio.ini variants/*/platformio.ini src`
- Flags/tools: `-Wno-*` audit, `#pragma GCC diagnostic push/pop`

### E2-05 Warnings enabled late revealed real defects

- Home: §18.3 Build Warning Audit
- Status: new (instances for the "turn it on per env early" rule)
- Rows: 10 | Yield: high
- Evidence:
  - BF-t5 (uninitialised read, `=` for `==`, info text as format string, missing `.c_str()` in t5 ui.cpp)
  - BF-standalone (unused symbols, initializer order, unbounded strncpy, dead `uint16 < 0`, fatal `#warning`)
  - WAVE0.2-a / WAVE0.2-b (-Wclobbered after setjmp in Regexp.cpp; misleading indentation in net_console.cpp)
  - up#1102 4.17 (20 nRF52 warnings plus 3 ESP32 fixed once flags were on)
  - 102 (-Wformat-truncation: `cfwdate[20]` too small, last seconds digit lost)
  - BF-fnoexc (-fno-exceptions changed format-truncation analysis, broke t_deck compile)
- Draft:
  - **Enabling a warning on an env that never had it is a defect hunt: expect real bugs, and enable the flag per env on day one of the env:** t5_epaper at -Wall -Wextra: 56 warnings including four real defects (`j` read uninitialised, `e->code` assigned instead of compared, user text as format string, missing `.c_str()`; BF-t5, T5-01); t_deck_pro 68 warnings (16 `-Wreorder`, 7 `-Wformat`); `-Wclobbered` on `pattern`/`index` after `setjmp` (WAVE0.2-a); an unguarded statement after `if` that was only accidentally correct (WAVE0.2-b); dead `uint16 < 0` checks, unbounded `strncpy` and a fatal `#warning` on LORA_DIO1 (BF-standalone). Changing the compiler model changes what the analysis sees: `-fno-exceptions` made a `snprintf` of a `char[6]` fail the truncation check (BF-fnoexc/83779774). _Check:_ for each env, the first compile after the flag set is added is the audit moment: run it without `-Werror`, triage every warning as real or noise, and record the real ones. Never add a flag to the base without a full-env sweep afterwards, since the warnings differ per compiler path (shared files under guards also warn on only some envs, row "shared files under guards"). A warning left for later must be a named exception (E2-04).
- Flags/tools: `-Wall -Wextra -Wuninitialized -Wclobbered -Wmisleading-indentation -Wformat-truncation`

### E2-06 A build flag that has no effect (name overridden, dropped, or not an input)

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 12 | Yield: high
- Evidence:
  - BF-loopstack (CONFIG_ARDUINO_LOOP_STACK_SIZE redefined to 8192 by sdkconfig.h; wins silently)
  - extudp-stack-cfg (same flag; extUDP chain 8128-9248 B crashed on an 8192 B stack)
  - TM-34 (prebuilt IDF 4.4.7 libs: sdkconfig is a record, -D CONFIG_* changes nothing)
  - 962-light-sleep (no CONFIG_PM_ENABLE in the prebuilt libs)
  - up#1157 1 (loop task 8192 B default vs measured chain 8464-9248 B)
  - sdkconfig/ELF (`pio project config` shows the flag, build green, value stayed 8192)
- Draft:
  - **A `-D CONFIG_*` on the command line is overridden by the framework's `sdkconfig.h`; a prebuilt framework ignores sdkconfig input altogether:** MeshCom defined `CONFIG_ARDUINO_LOOP_STACK_SIZE=12288`; the framework header redefines it to 8192 after the command line and wins; `pio project config` showed the flag, the build was green, the node still ran 8192 B and an extUDP datagram crashed the loop task four of four times (extudp-stack-cfg, BF-loopstack, up#1157). The correct name is the Arduino-level macro `ARDUINO_LOOP_STACK_SIZE`. The same class: IDF libs are prebuilt, so enabling an option that needs compiled-in code (802.11k/v, light-sleep PM, `LARGE_KEY_SOFTWARE_MPI`) does nothing, and the code that advertises the capability then lies (TM-34, 962-light-sleep, mbedtls#6). _Check:_ for every `-D` that tunes the framework (stack sizes, task priorities, debug level, NimBLE limits, mbedTLS options) verify the effective value in the artifact: read it from the ELF literal pool or call the framework getter at boot (`getArduinoLoopTaskStackSize`) and assert it in a bench step. Grep for `CONFIG_` in `build_flags`; each hit needs proof that the framework's own header does not redefine it. Compare the framework headers (`sdkconfig.h`) with the flags in the build to find redefinitions, and make redefinition fatal (E2-02).
- Grep:
  - `grep -nE '^\s*-D ?CONFIG_|-DCONFIG_' platformio.ini variants/*/platformio.ini boards/*.json`
  - `grep -rn 'define CONFIG_ARDUINO_LOOP_STACK_SIZE' ~/.platformio/packages/framework-arduinoespressif32*/`
- Flags/tools: `-Werror=builtin-macro-redefined` / redefinition scan, `pio project config`, ELF literal-pool read, boot-time getter assert

### E2-07 An env that never compiled, or was excluded as "known broken"

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 9 | Yield: high
- Evidence:
  - BLD-03 (t5_epaper never compiled once: eight blockers)
  - ENV-EXCLUDED-KNOWN-BROKEN (t5 excluded as known broken, whole-tree passes edited it unchecked)
  - neo-9 (only variant without configuration.h; counted known broken)
  - AppLink-esp32ext / release-journal 161 (esp32-external-radio fails its own `#error`, "known")
  - BF-extradio (extends t_deck_pro, built without -Werror, not in the gate)
  - F1-24 (variant dir without configuration.h, commented out of default_envs)
- Draft:
  - **An env excluded from the sweep as "known broken" carries unseen defects and gets edited blind:** t5_epaper had never compiled; it hid eight blockers (missing configuration.h, stale `lib_deps` copy lacking SparkFun u-blox, Windows backslash include path, `extern int` vs `volatile int`, a display `#if` cascade missing BOARD_T5_EPAPER, a stale `peri_gps.cpp` fork with 14 references to a nonexistent flag and a second `TinyGPSPlus` definition, a wrong cast) while whole-tree passes edited its files (BLD-03, ENV-EXCLUDED-KNOWN-BROKEN, GRD-01). An env that fails by design (needs an overlay: `esp32-external-radio` `#error`) was counted as a failure in every gate report, which trained everyone to ignore red (BF-extradio, AppLink-esp32ext). _Check:_ list every env that is commented out of `default_envs`, absent from CI, or listed as known-broken, and for each: (1) a documented reason, (2) an expected-failure marker the gate understands (so "red by design" is distinct from "red"), (3) at least a compile-only job so shared edits are not blind. A variant directory without `configuration.h`, or with copied `lib_deps`, is the signature.
- Grep:
  - `grep -n 'default_envs' -A40 platformio.ini | grep '^\S*;'` (commented-out envs)
  - `ls variants/*/ | grep -L configuration.h` (variant dirs without configuration.h; check by directory)
- Flags/tools: `pio run -e <env>` for every env, compile database per env

### E2-08 The gate links only some boards; a shared edit is proven on one platform

- Home: §20.5 Compile-Time Configuration Drift (also §20.3)
- Status: new
- Rows: 24 | Yield: high
- Evidence:
  - BOARD-LINK (nRF52 image overflowed flash two commits unnoticed: no native env links a board image)
  - APRS-01-KISS (upstream #1114 merged and reverted in 60 min; review built four envs, called it green)
  - CET-SCATTER Part A (change passed Heltec V3, host tests and an advisor; failed all three nRF52 links)
  - 1830d8ed-pa (previous commit did not build on t_deck_pro; env not in that gate)
  - D2-06-ELSE (removing ladder rungs broke five envs while Heltec V3 and RAK passed)
  - TG-boards (gate linked three nRF52 boards; ESP32 breakage only at tag build)
- Draft:
  - **A green host suite plus one board build proves nothing about the other envs:** the native gate stayed green (643 cases) while the flash overflowed on t_echo (BOARD-LINK), while t_deck_pro did not build (1830d8ed-pa, up#1235), while `#include` inside a feature guard broke ttgo_tbeam (up#1201, 3a7dcf87), while removed `else` scaffolding broke five envs (D2-06-ELSE), while a leftover `static` failed all nRF52 links under `-Werror=unused-but-set-variable` (CET-SCATTER, b08c5ea5-link) and `char[] == "literal"` is an error on GCC and accepted by clang (CET-SCATTER, ffe097aa). A change to a shared header or a guard must be built per class: one nRF52, one ESP32 classic (tightest IRAM, ttgo_tbeam), one ESP32 with the tightest DRAM (E22_XML), one S3, one display env, one env that lacks the feature (ttgo_tbeam lacks MSGSTORE), and the old-RadioLib env (t_deck_pro); a widened type or a changed guard needs the full sweep. Filters matter: a green t_deck_pro proves nothing for T-Deck code because it excludes `src/t-deck/*` (C07-FILTERS). _Check:_ read what the gate links (`regression.sh`): count boards linked versus envs defined; every platform and every distinct `build_src_filter` needs one linked env; the review must name the envs it built and the envs it did not. Coverage by native envs is only of files compiled (407 of 644 src files in no native env, campaign-test-gate).
- Grep: `grep -nE 'pio run|-e [a-z0-9_-]+' tools/regression.sh .github/workflows/*.yml`
- Flags/tools: full-env sweep, size gate with flash limit (95 %), `-Werror` across all envs

### E2-09 Same-named config sections merge; one board's define leaks into another

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 17 | Yield: high
- Evidence:
  - CFG-01 (three `[nrf52]` sections merged; BOARD_RAK4630 leaked into t114/t_echo)
  - C-05 (cleanup would have stripped defines heltec_t114 and t_echo inherit)
  - RF-02 / RF-05 / RF-06 (lone `#ifdef BOARD_RAK4630` guard: wrong unit conversions on T114/T-Echo)
  - up#1102 4.16 (`#ifndef BOARD_RAK4630` used as "is ESP32", incl. ESP-IDF include)
  - RF-07 (lead refuted: [nrf52_base] defines BOARD_RAK4630 deliberately; widening would be a no-op)
  - SIZE-05 (inherited BOARD_RAK4630 pulls Ethernet and 187 KB web UI into boards without it)
- Draft:
  - **Sections with the same name in `extra_configs` files merge option by option, so one board's `-D BOARD_X`, include path and source filter silently apply to another:** three variant files each declared `[nrf52]`; PlatformIO merged them in glob order, so heltec_t114 and t_echo built with `-D BOARD_RAK4630`, `-Isrc/nrf52` and the RAK variant.cpp (66 `#if` sites; CFG-01, C-05, F1-4). Consequences are two-sided: guards written as "not RAK" stood in for "is ESP32" and compiled ESP-IDF code behind a nRF52 negative test (up#1102 4.16, 54); lone `#ifdef BOARD_RAK4630` guards around conversions stood for the whole nRF52 family and stored MHz where Hz was expected and CR 5..8 where 1..4 (RF-02, RF-05, RF-06); the inverse mistake, reading the leak as a bug, would have been a no-op "fix" (RF-07) or would have stripped the inheritance (C-05). Also 187 KB web UI and W5100S code linked into boards with no Ethernet (SIZE-05), and `HAS_NRF_ETH` silently compiles web, UDP and Ethernet out of RAK4631 when the flag is missing (see E2-14). _Check:_ never trust a doc statement on "one BOARD macro per env": run `pio project config` per env and read the `-D BOARD_*` list; sweep every guard on a lone board macro and classify it as board, family or platform; replace family guards with platform defines (`NRF52_SERIES`, `ESP32`) or capability macros (E2-16); keep an explicit base section per family (`[nrf52_base]`) and make duplicate section names a lint error; before any "cleanup" of the ini, diff RAM/flash per env.
- Grep:
  - `grep -n '^\[nrf52\]\|^\[esp32\]\|^\[env' platformio.ini variants/*/platformio.ini | awk -F: '{print $3}' | sort | uniq -d`
  - `grep -rnE '#\s*if(n)?def\s+BOARD_[A-Z0-9_]+' src | grep -v '||\|&&' | wc -l`
- Flags/tools: `pio project config`, compiledb `-dM -E` macro dump per env

### E2-10 Guard on a product-name macro: `(BOARD_X)` works by accident

- Home: §20.5 Compile-Time Configuration Drift
- Status: covered (§20.5 has the `#if defined(A) || (B)` bullet; new evidence only)
- Rows: 11 | Yield: high
- Evidence:
  - N-10 (twelve guards tested a bare product-name macro; two only found via -Wundef)
  - C07-DEFINED (28 `BOARD_*` macros are bare product names)
  - DRY-25 re-derived (PlatformIO strips quotes: name becomes `esp32-s3-devkitc-1-n16r8` = 0-0-0-1-0 = -1 = true)
  - up#474 (`#if CONFIG_IDF_TARGET_xxx` used on valued macros)
  - N-10b (aht20.cpp is ISO-8859; BSD grep skips it as binary without -a)
  - EXTRACT-CMDS-PRECEDENCE (nested `#if` levels joined with flat `&&` lost operator precedence)
- Draft: (no new text; cite the evidence under the §20.5 bullet. Add to the bullet: the check is `-Wundef`, `grep -a`, and "board identity as `-D X=1`, name in a separate macro"; a tool that flattens nested `#if` levels must parenthesise each level, EXTRACT-CMDS-PRECEDENCE.)
- Grep:
  - `grep -rnaE '#\s*(el)?if.*(\|\||&&)\s*\(\s*[A-Z][A-Z0-9_]+\s*\)' src variants`
  - `grep -rnaE '#\s*if\s+\(?\s*BOARD_' src variants`
- Flags/tools: `-Wundef`, `grep -a`

### E2-11 A guard macro that is defined nowhere, misspelled, or defined in the wrong place

- Home: §20.5 Compile-Time Configuration Drift
- Status: extends (§20.5 has no "defined nowhere" check; census scan of 661 guard macros found 40 undefined)
- Rows: 30 | Yield: high
- Evidence:
  - census-B3c (`#if defined(INSTRUMENT)`; project macro is `INSTRUMENT_ENABLED`; reg line never compiles)
  - CHG-03 (`XPOWERS_CHOP_AXP2101` typo: AXP2101 boards skip boot init)
  - 89 / ADC-POLARITY (`BOARD_HELTEC_V31` defined nowhere: active-LOW branch unreachable)
  - 7ed7bce5-bmp (bmp390.cpp guards on ENABLE_BMX280, header on ENABLE_BMP390)
  - up#343 (guard named BOARD_..._V3, board is BOARD_E22_S3)
  - N-25-A1 (`GPS_BAUDRATE_SOFTCHECK` defined unconditionally in a .cpp overrides 15 variant settings)
  - W7-PRESENCE (325 presence-tested flags; `#undef` of a never-defined macro is silent)
- Draft:
  - **Guard macros that nothing defines make dead branches that no env compiles:** a coordinator scan found 661 guard macros tested in src/ and 40 defined in none of src, variants, include, boards, tools or platformio.ini (macro-never-defined.txt; candidate list, a macro may come from the framework): 12 judged, 6 dead or mis-named, 4 library-provided, 2 deliberate off-switches (census-B3). Instances: a misspelled project macro (`INSTRUMENT` vs `INSTRUMENT_ENABLED`, census-B3c; `XPOWERS_CHOP_AXP2101`, CHG-03/14783b1d; `BOARD_HELTEC_V2` where the shipped name is `BOARD_HELTEC`; `SX126X_V3`, `BOARD_E220`, NEVER-DEFINED-MACROS), a macro that was never defined in the tree so the safety branch was unreachable on every image (`BOARD_HELTEC_V31` for ADC polarity: all V3 driven active-HIGH, 89/ADC-POLARITY; `ENABLE_TBEAM`/`ENABLE_SBUFFER` ring branches quoted as live, C-11, BUF-LADDER), guards that check a sibling macro (bmp390.cpp on `ENABLE_BMX280`, 7ed7bce5-bmp, DRY-bmp390), an option `#define`d unconditionally in a `.cpp`, which overrides every `configuration.h` (`GPS_BAUDRATE_SOFTCHECK` overrode 15 variants, the second implementation was dead on all boards, N-25-A1/A4/b, P-04), and a constant guarded by a macro that is `0` on non-classic targets so the heap gate passed at 86 KB free (`FWNET_MIN_FREE`, 94cbfce9/AU-21). Code that no compiler sees rots: an ill-formed expression survived inside `#ifdef HEAP_TEST` (HEAP_TEST-ILLFORMED), and a switch left disabled is not built by any env (BATT_LOW_VOLTAGE_DEEPSLEEP, MUT_F3_8, census-B3f). `#undef` of a never-defined macro is silent, so a typo in an opt-out disables a sensor with no warning (W7-PRESENCE, neo-W7-2: vision-master-e290 `ENABLE_MCU811` never effective). _Check:_ automate "macro tested but defined nowhere" (union of src, variants, include, boards, tools, platformio.ini, `boards/*.json`, plus the framework headers by compile-database `-dM -E`) as a CI job, with an allowlist whose entries each state: framework-provided, deliberate off-switch, or bug. Each presence flag gets a positive per-variant assertion (`_DISABLED` sentinel plus `#error` if both defined). No option `#define` in a `.cpp`.
- Grep:
  - `cat /tmp/audit-research/w2/macro-never-defined.txt` (40 candidates: HEAP_TEST, LORA_ISR_DEBUG, SW_VERSION_1..3, ENABLE_SBUFFER, ENABLE_TBEAM, DISABLE_APPLINK, DISABLE_TLS_CONSOLE, T_DECK_SPIFFS, XPOWERS_CHIP_AXP2101 (21 uses), TARGET_RP2040, BOARD_HELTEC_V2, SX126X_V3, SX1268_V3, ...)
  - `grep -rnE '^\s*#\s*define\s+(GPS_|ENABLE_|MAX_)' src/*.cpp` (option defined in a .cpp)
- Flags/tools: `-Wundef`, compile database `-dM -E` macro dump, defined-anywhere CI job

### E2-12 Source filters, `lib_ignore` and exclusions that match nothing

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - F1-13 (7 distinct `build_src_filter` exclusions match nothing, e.g. `tinyxml_function.cpp`)
  - B-03 (the nRF52 filter still carries the misspelled entry)
  - B-02 (26 variants spell `SensorLibTDECKpro` matching neither the name nor the dir)
  - F1-14 (deprecated `src_filter` in [esp32]: a core dropping the name compiles nrf52/, t-deck/ into ESP32)
  - up#1186 (settings_schema.cpp missing from the safeboot filter though flash paths use it)
  - SIZE-09/12/13 (disable-flags cannot be used without compile errors)
- Draft:
  - **An exclusion that matches nothing reads as protection that does not exist:** `-<tinyxml_function.cpp>` (real name `tinyxml_functions.cpp`), `-<esp32/esp32_gps.cpp>`, `-<gps_l76k.cpp>`, `-<lvgl/*>`, `-<SDWrapper/*>` matched no file (F1-13, B-03); `lib_ignore` entries spelled for the wrong library name never matched (B-02); the deprecated `src_filter` in the ESP32 base would, if a core dropped it, compile nRF52, T-Deck and safeboot sources into every ESP32 image (F1-14). The opposite error: a file the safeboot env needs missing from its filter (up#1186); or a `_DISABLED` flag that cannot be set because the code behind it has unconditional references (SIZE-09/12/13: `ENABLE_GPS_DISABLED`, `MC_HAS_U8G2=0`). _Check:_ for every pattern in `build_src_filter`, `lib_ignore`, `src_filter`, `srcFilter`: resolve it against the tree and report zero-match entries; for every disable flag in the capability matrix, build one env with it set.
- Grep: `grep -nE 'build_src_filter|src_filter|lib_ignore|srcFilter' platformio.ini variants/*/platformio.ini` (then resolve each `-<...>` against `git ls-files`)
- Flags/tools: filter-resolution script, `pio run -v` file list

### E2-13 `#include` or `#if` in the wrong place relative to a guard

- Home: §20.5 Compile-Time Configuration Drift
- Status: extends (§20.5 does not mention include placement)
- Rows: 11 | Yield: high
- Evidence:
  - up#1201 / 3a7dcf87 (include added next to msgstore_api.h landed inside `#if ENABLE_MSGSTORE`; ttgo_tbeam failed)
  - ow-guard-compiles-to-nothing (a guard above the config include compiled a whole file to nothing; gate exit 0)
  - DM store note (`#if ENABLE_MSGSTORE` above `#include configuration.h`, unverified note)
  - BF-sdkconfig (configuration_global.h reached before Arduino.h selected the classic branch on S3)
  - up#364 / up#391 (nested `#ifdef ESP32` in `#ifdef ESP32` makes the RAK branch unreachable; `#endif` closes the guard early)
  - BLD-01 (configuration_global.h without include guard)
- Draft:
  - **Guards and includes interact: an include that lands inside a feature guard breaks only the boards without that feature, and a guard above the config include compiles a file to nothing:** `#include <command_setters.h>` inside `#if ENABLE_MSGSTORE` built on native, Heltec V3 and RAK (all have msgstore) and failed on ttgo_tbeam (3a7dcf87, up#1201, patch-include note); an `#if ENABLE_MSGSTORE` above `#include "configuration.h"` silently compiles the whole file out and still passes the gate (ow-guard-compiles-to-nothing); `configuration_global.h` reached before `<Arduino.h>` took the classic ESP32 branch on S3 because `sdkconfig.h` was not yet included (BF-sdkconfig, 408657be); an `#endif` closing the ANALOG guard before a command that does not belong to it, a nested `#ifdef ESP32` inside `#ifdef ESP32` (up#391, up#364); a header without `#pragma once` fails on the second include (BLD-01); a probing flag declared outside its `#if` is an unused variable on boards without the pin (BAT-PROBE-FLAG, 103, 327). Include order also changes macros: `aprs_structures.h` included before the board macro was set gave a 50-slot mheard table instead of 80 (INCLUDE-ORDER-MAXMHEARD). _Check:_ a new include goes above the first `#if` of the file; after a patch lands inside a guard, build one env without that feature (`ttgo_tbeam` lacks MSGSTORE); count `#if`/`#endif` per file before and after a change; every header that reads a board macro includes `configuration_global.h` itself; add an artifact check that a file expected to contribute symbols still does (E2-33).
- Grep:
  - `grep -nE '^\s*#\s*include' src/web_setup.cpp | head` (compare line numbers with the first `#if`)
  - `for f in src/*.cpp; do awk '/^#\s*if/{g=NR} /^#\s*include/{if(g&&!seen[FILENAME]){print FILENAME": include after #if at "NR; seen[FILENAME]=1}}' $f; done`
- Flags/tools: `-Wundef`, `-Wunused-variable` per env, `nm` symbol scan per TU

### E2-14 A guard default sweeps shipped features out of release images

- Home: §20.5 Compile-Time Configuration Drift (and §26.2)
- Status: new
- Rows: 25 | Yield: high
- Evidence:
  - INS-04 (--mute, --persistflash/sd inside `#if INSTRUMENT_ENABLED`, default 0; GUI Sound switch did nothing)
  - INS-01 / INS-01b (--udplog, --udpstat, --wifistat, --ethstat swept out; bUDPLOG had no writer in shipped image)
  - R3-11-PREMISE (decision rested on a false premise; would have deleted five commands from all 34 images)
  - up#1141 (sound-on switch and --mute fell out of every 4.35t image)
  - INS-01 (point 202) (INSTRUMENT_ENABLED default 1: field nodes printed [INSTR-LOOP] lines users reported as errors)
  - C07-BENCHINSTR / R3-11 MC_CAPTURE (instrumentation on by default overflowed E22_XML DRAM by 648 B to 2.8 kB)
- Draft:
  - **A compile-guard default decides what ships; moving code under it removes features with no compiler error and a green host gate:** four field-diagnostic switches and five T-Deck commands sat in the same `#if INSTRUMENT_ENABLED` block as bench hooks; the block's default was 0, so they vanished from every release image while the native gate (643 cases) stayed green and the compiler was silent (INS-01, INS-04, up#1141, 4.35t); the T-Deck sound switch called `commandAction("--mute")` into nothing; the third time, a recorded decision to move diagnostics behind `INSTRUMENT_ENABLED` rested on a false premise (it is 0 in every env) and would have deleted five commands from all 34 images (R3-11-PREMISE, MC_DIAG-premise). The mirror image also hurts: the same switch defaulting to 1 shipped bench output to the field (INS-01 point 202) and `MC_CAPTURE`/`MC_INJECT_HOOKS` compiled 430 lines and 1,388 B of `.bss` into every image and overflowed the tightest DRAM (C07-BENCHINSTR, INS-03, R3-11, E22_XML 648 B). A guard also lets a fork-only lab command ship on normal images (`--gateway` lab setter, ecd22caf). _Check:_ before and after any guard or default change, extract the command table of the built images (strings scan both T-Deck images, one nRF52 `.elf`, the E22_XML image) and diff it against the expected list: "present and absent" both, with 0 unexplained names; separate field diagnostics from bench hooks by switch; read the default of every instrumentation macro in the header, not in the ini; a guard moved into a release gate needs a premise check (`pio project config` per env: what is this macro in the images that ship?).
- Grep:
  - `grep -nE 'INSTRUMENT_ENABLED|MC_DIAG|MC_CAPTURE|MC_INJECT_HOOKS' src/instrument.h src/capture_functions.h platformio.ini variants/*/platformio.ini`
  - `strings -a .pio/build/<env>/firmware.elf | grep -cE -- '--mute|--udplog|--persistflash'` (expected: mute=2 stat=1 udplog=1 injectraw=0 on T-Deck, per release-firmware step 5)
- Flags/tools: command-name scan of built image (`command_name_scan.py`), `strings`, `nm`

### E2-15 Producer and consumer guarded differently: help, GUI, BLE keys, web routes

- Home: §26.2 Stub and No-Op Handlers That Report Success (cross-reference §20.5)
- Status: new
- Rows: 12 | Yield: medium
- Evidence:
  - INS-02 (`--help` advertised --injectmsg/--injectraw/--loratx whose handlers were compiled out)
  - R3-11-HELP (help line outside the MC_DIAG guard; E22_XML advertised four --spec* commands)
  - bugreport web-volt-toggle (GUI controls and setParam handlers not guarded by the rung macro; 41 lint violations)
  - ce4407b3 (BLE S1 INA226 keys sent on boards without ENABLE_INA226)
  - up#1186 (dead switches on the info page for features not built)
  - web route table (unbuilt route served the scaffold; rig cannot see board variants)
- Draft:
  - **Help text, GUI controls, web routes and BLE keys must carry the same guard as the handler they drive:** `--help` listed commands whose handlers were compiled out (INS-02, R3-11-HELP, up#1115 DOC-02: five T-Deck commands advertised on every board); the web GUI offered controls for INA226, BMX, GPS, 1-Wire, net console, analog, aht20, sht21 and OTA that return "wrong command" or 422 on boards without them (web-volt-toggle: 41 lint violations to 0; up#1186 info page); a BMX switch with unguarded off-rungs could turn off but never on; BLE S1 JSON carried INA226 keys on boards without the sensor and the app showed a "not found" card (ce4407b3); a route table served the scaffold for a route not built on that board (formal-02 wave 7b). _Check:_ for each capability macro, list its four surfaces (command rung, help line, web control or route, BLE/JSON key) and assert by lint that all four sit under the same macro; run the command-name scan (E2-14) against `--help` output of each image: every advertised name must resolve, every shipped name must be advertised.
- Grep: `grep -nE 'ENABLE_INA226|ENABLE_BMX280' src/command_functions.cpp src/web_functions.cpp src/web_setup.cpp src/*ble*.cpp | awk -F: '{print $1}' | sort | uniq -c`
- Flags/tools: producer/consumer lint (`producer_match_lint`), image command scan

### E2-16 Board lists copied into guards instead of one capability macro

- Home: §20.5 Compile-Time Configuration Drift
- Status: extends (§20.5 has ALT-32 and DRY-25; the census adds the density and the drift rows)
- Rows: 25 | Yield: high
- Evidence:
  - census (2,810 conditional directives in 618 files, 801 name a board or family)
  - GRD-01 ("board has U8g2" hand-written at 8 sites in 3 spellings; BOARD_T5_EPAPER missing from one)
  - DRY-25 / DRY-25b (I2C bus-reset guard repeated; bmx280 sites omitted E22_S3 after the verdict)
  - up#774 (new board T-ETH-ELITE_1262 missing from the board lists)
  - F8-12 (adding a board touches nine unobvious source files; clone families)
  - ESP32SETUP (1,129 LOC, 107 preprocessor branches; shipped function differs on each of 29 envs)
  - QRT-G-airtime (without MC_HAS_RADIOLIB_RADIO coverage Heltec V3 got airtime 0)
- Draft:
  - **Replace re-typed board lists, negative chains and board-name guards around logic with positive capability macros defined once per variant:** 801 of 2,810 conditional directives name a board or family; `command_functions.cpp` 305, `esp32_main.cpp` 287, `loop_functions.cpp` 232 (census-structure). Negative chains `#if !defined(A) && !defined(B) ...` grow with every board and a missing board compiles clean on the wrong path (ALT-32: 11 terms re-typed 6 times; GRD-01: 8 sites, 3 spellings; T-Beam fell into the SH1106 branch on an SSD1306 panel, up#52). A bus-reset guard was pasted into nine places and bmx280's two sites missed E22_S3 (DRY-25, DRY-25b: regression after the audit verdict). New boards missing from lists (up#774, T-ETH-ELITE) and from per-feature capability (QRT-G-airtime) are the commonest bring-up defects; adding a board touches nine files (F8-12). Per-feature guards that live in more than one TU drift (bmx280.h vs rm_exec_read.cpp, SENS-01: plain global needed because 5 variants define `ENABLE_BMX280_DISABLED`). _Check:_ each hardware predicate ("has U8g2 OLED", "needs I2C bus reset", "has radio object", "has Ethernet") exists as one macro defined in `configuration_global.h` from the variant data; grep for any board name in a `#if` that wraps logic (not a pin value); a new board's checklist is generated by `grep -rn BOARD_<NEIGHBOUR>`. A guard list in a rule must be justified per board.
- Grep:
  - `grep -rncE '^\s*#\s*(if|ifdef|ifndef|elif)\b.*(BOARD_|HELTEC|T_BEAM|T_DECK|RAK)' src | sort -t: -k2 -nr | head`
  - `grep -rnE '#\s*if.*!defined\(BOARD_.*&&.*!defined\(BOARD_' src`
- Flags/tools: capability-macro lint, board-bring-up checklist generated from grep

### E2-17 Both arms of an `#ifdef`-selected implementation are live

- Home: Highest-Yield M5 and §20.5
- Status: covered (only new evidence)
- Rows: 9 | Yield: high
- Evidence:
  - DRY-20 (batt_function_old.cpp live on 15-17 variants; batt_functions.cpp on 12-13)
  - BAT-04-dup (both files define `global_batt_charge`; different boards build different files)
  - C06 (ESP32/nRF52 twin drift [x19]; fix made in the file the reporting board does not compile)
  - DM3-F1 (tick hook placed in the `#if EXTERNAL_RADIO` copy; shipping S3 images run the other tick)
  - R1-ifarms (REVIEW.md rule: both arms of `#if FOO..#else` are live)
  - WEB-nrf52-park (LoRa RX parking and WDT feed exist only under `#if ESP32`)
  - neo-93/94 (T5 `peri_gps.cpp` stale fork drifted 96 lines from its twin)

### E2-18 The `#else` fallback of a configuration ladder picks the wrong profile

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - BUF-LADDER (ENABLE_SBUFFER/TBEAM branches dead; nRF52840 boards fall into a reduced-RAM ESP32 fallback)
  - NATIVE-PROFILE (native env falls into `#else`: MAX_MHEARD 30 vs 80 on bench boards)
  - F7-4 (every ring size differs; hard-coded test counts wrong elsewhere)
  - INCLUDE-ORDER-MAXMHEARD (header included before the board macro: 50 slots instead of 80)
  - ALT-33 (ring constants copied across a 5-branch ladder; a missed branch inherits ESP32 size on a 256 KB nRF52)
  - 624569ef (sync merge dropped `UDP_HOLD_BYTES=0` for T114/T-Echo; 6,144 B reserved on boards with no network)
- Draft:
  - **A ladder of `#if` board branches with a catch-all `#else` gives every board that forgot a branch the catch-all's size:** `configuration_global.h` ring dimensions: ENABLE_SBUFFER and ENABLE_TBEAM branches defined nowhere (dead), heltec_t114 and t_echo (256 KB nRF52840) fall into the reduced-RAM ESP32 fallback and get larger rings than RAK4631, safe only because all consumers use the same macro, with no `static_assert` (BUF-LADDER, ALT-33, dm-store-F14); the native test env with no board macro falls into the classic ESP32 profile, so every dimension differs from the bench boards and test counts hard-coded for one profile are wrong elsewhere (NATIVE-PROFILE, F7-4, support-configuration.h); a sync merge dropped an upstream `UDP_HOLD_BYTES=0` override and reserved 6,144 B on boards with no network (624569ef, HOLD-NONET-01). _Check:_ for each ladder, print the resolved value per env (compile database) and compare with the intended table; the final `#else` should be `#error`, not a profile; native envs declare an explicit board profile; test counts read the constants.
- Grep: `grep -nE 'MAX_MHEARD|MAX_RING|MAX_DEDUP_RING|UDP_HOLD_BYTES' src/configuration_global.h variants/*/configuration.h`
- Flags/tools: `-dM -E` per env, `#error` in the final `#else`, `static_assert` on sizes

### E2-19 The size or RAM summary hides the tight region

- Home: §20.5 Compile-Time Configuration Drift (also §25.2)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - MEM-04-meas (PlatformIO RAM line 7.9 % while ttgo_tbeam had 20 B IRAM left)
  - MEM-03 (guard checked dram0_0_seg only and a PSRAM-inclusive summary; IRAM overflow of #1114 missed)
  - SIZE-safeboot (flash limit shown is the 3.4 MB app limit; real factory partition 720,896 B)
  - ram-snapshot-status (thresholds: RAM/Flash at or above 95 % critical)
  - C26 (classic ESP32 had 528 B dram0_0_seg headroom while PlatformIO showed 23.1 %)
  - classic IRAM sameness (nine envs identical is a snapshot; any IRAM_ATTR under a board `#ifdef` spreads silently)
- Draft:
  - **Judge size per linker region from the map file, not from the build tool's summary:** the PlatformIO RAM line is measured against a PSRAM-inclusive budget (7.9 % while IRAM was at 99.98 %); a guard that checked `dram0_0_seg` only missed the IRAM overflow of upstream #1114, which was merged and reverted in 60 minutes (MEM-03, APRS-01-KISS, MEM-04-meas); the safeboot env shows the 3.4 MB app flash limit while its factory partition is 720,896 B (SIZE-safeboot); classic ESP32 had 528 B DRAM headroom at "23.1 %" (C26). Gate: `tools/resource_watch.py` per region (`iram0_0_seg`, `dram0_0_seg`, flash) with a floor (`--min-headroom 4096` on DRAM); a trigger on any `IRAM_ATTR` or ISR diff because "nine classic envs are identical" is a snapshot (classic IRAM sameness). On the S3 each IRAM byte beyond 16 KB costs one byte of DRAM heap (OTA-LOWHEAP-01c). _Check:_ the gate parses the map file for every linked env; thresholds per region and per env; the real partition size, not the tool default; the tightest envs (ttgo_tbeam IRAM, E22_XML DRAM, nRF52 RAK flash) are named in the review of any change that adds code or a static buffer.
- Grep: `grep -nE 'iram0_0_seg|dram0_0_seg' tools/resource_watch.py tools/regression.sh`
- Flags/tools: `resource_watch.py`, linker map, `-Wl,--print-memory-usage`, `size -A`

### E2-20 Memory regressions with a build-config cause: flags, libraries and IRAM-resident functions

- Home: §20.5 Compile-Time Configuration Drift (also §25.2)
- Status: new
- Rows: 26 | Yield: high
- Evidence:
  - MEM-04 (R3-02) (board JSON PSRAM flags pulled `psramInit`/spiram_psram: 4,427 B IRAM; free 20 B to 4,972 B after unflag)
  - MEM-04 (tinyxml2) (library `contrib/html5-printer.cpp` has `main()`: iostream/locale ~5.8 kB DRAM)
  - kiss_tcp_test (`strtok_r` is IRAM-resident in the ESP-IDF linker script: +124 B IRAM overflowed the T-Beam link)
  - E22_XML-RAM / 152 (campaign instrumentation pushed the link 648 B past dram0_0_seg)
  - MEM-01 (MAX_RING 30 left 0.5 kB DRAM on the T-Beam; reduced to 20)
  - OTA-LOWHEAP-01 (static RAM +20,856 B since 09-11; the September reclaim of 38 KB spent again)
- Draft:
  - **On the tightest envs any added byte of IRAM or DRAM breaks the link or the heap; find the cause in build config before blaming code:** a board JSON added `-DBOARD_HAS_PSRAM -mfix-esp32-psram-cache-issue`, which links `psramInit` and `spiram_psram.c` (4,427 B IRAM) although firmware used 596 B of PSRAM; `build_unflags` took IRAM free from 20 B to 4,972 B (MEM-04 R3-02/MEM-04-THEORY); PSRAM cannot relieve IRAM. A library's example `contrib/` file with `main()` made the linker resolve crt0's `main` from the archive and pull iostream and locale (~5.8 kB, MEM-04 tinyxml2; fix: vendored copy with a source filter). `strtok_r` is IRAM-resident in the IDF linker script, so a rarely used call in new code cost ~124 B IRAM and failed three T-Beam envs (kiss_tcp_test). Statics cost on a "disabled" feature too (KISS 1.1 kB DRAM when off; hold ring 6,144 B and msgstore 13.5 KB on non-gateway nodes; cap_ring 1,388 B `.bss`; OTA-LOWHEAP-01, HOLD-NONET-01, R3-11), and measurement images distort the thing measured (heapwatch +22 KB). Do not trust a flag's size effect before measuring the map (`-fno-exceptions` did not shrink safeboot, SIZE-M02). A commit title can misname the region (67311a4c "iram reduction" saves DRAM). _Check:_ for every size-critical env record `.iram0.text`, `.dram0.bss`, flash and heap start per commit; on a regression diff the map (`-Wl,-Map`) object by object (`psramInit`, `main`, `locale`); on boards where `IRAM_ATTR` code is unavailable, forbid new `IRAM_ATTR` and new libc calls from the IRAM list; read boards/*.json flags as part of the build (E2-31).
- Grep: `grep -nE 'IRAM_ATTR|ps_malloc|BOARD_HAS_PSRAM|mfix-esp32-psram' -r src platformio.ini variants boards | head`
- Flags/tools: `-Wl,-Map`, `-Wl,--print-memory-usage`, `nm --size-sort`, `resource_watch.py`

### E2-21 `-Ofast` / `-ffast-math` changes floating-point semantics

- Home: §20.5 Compile-Time Configuration Drift (also Appendix B.9)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - BF-ofast (Adafruit core adds -Ofast -ffast-math; flash 96-98 %; isnan() folded away)
  - up#1186 (RAK4631 -Ofast: flash ~96 %, NaN checks eliminated in bmx280.cpp, onewire_functions.cpp)
  - cb7267bb (t_echo no longer linked, 9,344 B over; gate did not link nRF52 boards)
  - bench "lat=N nan" (unknown positions printed as nan on nRF52; sentinels 999.0f and bit-test helpers)
  - BF-fastmath (native_nbr_views64 mirrors -Ofast on purpose; other native envs do not reproduce it)
  - MC5-isnan (same weakness remains: config_json.cpp `isfinite`; settings_store.cpp:333, pos_filter.cpp:54)
- Draft:
  - **A framework default of `-Ofast` silently voids `isnan`/`isfinite`/`x != x` and costs flash:** the Adafruit nRF52 core builds with `-Ofast -ffast-math`; every NaN test folded to false; unknown positions printed `lat=N nan` on the bench; the same weakness sat in `bmx280.cpp`, `onewire_functions.cpp`, `config_json.cpp` (BF-ofast, up#1186, MC5-isnan). The same flag put RAK4631 at 95.5 % flash, T114 at 98.1 % and t_echo 9,344 B over; `-Os` gave 68-73 % (neo-122, up#1235 3.2, OFAST-T114); `build_unflags -Ofast` was first applied only on wiscore_rak4631 (cb7267bb). Mitigation was a finite sentinel (`NBR_POS_NONE`) and bit-test helpers (`rmFmtFiniteF/D`), a native env that reproduces `-O2 -ffast-math`, and a pin test; the other native envs run without it, so a green host suite does not show the bug (BF-fastmath). A stale comment still claims T114/T-Echo build with `-Ofast` (census-numeric). _Check:_ print the effective optimisation and math flags per env from the compile database (framework scripts add flags after the ini); wherever `-ffast-math` or `-ffinite-math-only` is on, grep every `isnan|isfinite|!=\s*x|NAN|INFINITY` site and require a bit-test; wherever it is off, require the same checks to pass in a host env built the same way. `-fno-math-errno`, `-fassociative-math` and `-freciprocal-math` change sums and divisions too.
- Grep:
  - `grep -rnE 'isnan|isfinite|NAN\b|INFINITY' src | grep -v '^src/.*//'`
  - `grep -nE 'Ofast|ffast-math|build_unflags' platformio.ini variants/*/platformio.ini`
- Flags/tools: `-ffinite-math-only` audit, compile-database flag dump, `-fno-fast-math` in the native twin

### E2-22 `-fno-exceptions`, exception model per env, and `new`

- Home: Appendix B.9 Compile-Time Safety (cross-reference §25.1)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - CEN-28 (-fno-exceptions in [esp32] and several variants, -fexceptions in ttgo_tbeam family (47); `new` failing aborts on one and throws on the other)
  - SIZE-01..03 (-fexceptions 110 KB on V3 with no try/catch; log_e strings 35.7 KB; canaries 21.8 KB)
  - BF-fnoexc / 83779774 (-fno-exceptions, CORE_DEBUG_LEVEL=0: images 125-175 KB smaller; format-truncation then fired)
  - up#1277 3.1 (snprintf of node_short lacked `%.5s`)
  - SIZE-M02 (assumption that the flags would shrink safeboot refuted: IDF5/Tasmota already discards eh_frame)
- Draft:
  - **The exception model must be one decision per platform, and every `new` needs a failure plan:** with `-fno-exceptions` a failing `new` aborts; with `-fexceptions` it throws `std::bad_alloc`, which nobody catches and terminates (CEN-28: both models are in the fleet, the ttgo_tbeam family with exceptions); exceptions on cost 110 KB with no `try`/`catch` in src (SIZE-01); enabling `-fno-exceptions` and `CORE_DEBUG_LEVEL=0` freed 125-175 KB per ESP32 image (up#1277) but changed warning analysis and broke compiles in t_deck (83779774); the same flags did nothing for the safeboot env (SIZE-M02: measure the map first). _Check:_ per env print `-fexceptions`/`-fno-exceptions`; list every `new`, `new[]`, `std::` container growth and `String` in non-boot code and give each an allocation-failure path (`new (std::nothrow)` with a check, or a static allocation); catch `std::bad_alloc` at the task entry if exceptions are on, or prove they are off in all shipped envs.
- Grep: `grep -rnE '\bnew\b|std::(vector|string|map)|try\s*\{|catch\s*\(' src | grep -v '//' | head -40`
- Flags/tools: `-fno-exceptions`, `-fno-rtti`, `-Wnothrow`, `new (std::nothrow)`

### E2-23 Unpinned dependencies: floating `^`/`~`, git-HEAD libraries, unpinned platform

- Home: §20.4 Library API Drift
- Status: extends (§20.4 asks for exact library pins; add platform, git-HEAD and per-variant copy drift, and the CI-versus-local divergence)
- Rows: 10 | Yield: high
- Evidence:
  - AC-6 (rules require exact pins; 87 floating `^`/`~` constraints exist)
  - WAVE0.4-PIN / BD-nrf-pin (`platform = nordicnrf52` unpinned; 10.12.0 and 10.3.0 installed locally at once)
  - CA-COMP05 (libraries and espressif32 pinned with `^`)
  - B-06 (copy-pasted `lib_deps` drift; git-HEAD NTPClient, RAK13800-W5100S, INA226 unpinned)
  - audit#71-73,97-99 (floating `^` library and platform versions)
  - up#33 (EspSoftwareSerial include fails; all seven ESP32 envs fail to compile)
  - 59 (nRF52 platform package not pinned, builds not reproducible)
- Draft:
  - **Every external input resolves to a fixed version; list the ones that do not:** 87 floating `^`/`~` constraints, `platform = nordicnrf52` unpinned so CI and local builds used different cores ("depended on cache state"; 10.12.0 and 10.3.0 both installed, WAVE0.4-PIN, BD-nrf-pin, 59), git-HEAD libraries (NTPClient, RAK13800-W5100S, INA226) without a commit pin, variant `lib_deps` copied and drifted (ArduinoJson ^7.4.3 vs ^7.4.1, B-06), a stale copy of `[libs]` lacking a library a shared file includes (t5_epaper, BLD-03), and an unpinned or transitively resolved library that changes its include chain (EspSoftwareSerial `circular_queue.h`, up#33). Cross-check with the release-time CI: a tool that is not pinned can redden the gate without a code change (ruff pinned 0.17.0, b94c0166). _Check:_ `grep -E '\^|~|>=|master|main|HEAD|\.git$'` over `lib_deps` and `platform`; require `name@x.y.z` or `url#<sha>`; run `pio pkg list` per env on the CI image and on a clean checkout and diff; the cache key of the CI must include the pinned versions.
- Grep:
  - `grep -nE '@[\^~]|@>=|\.git(#[a-zA-Z]+)?\s*$|^platform\s*=\s*[a-z0-9]+\s*$' platformio.ini variants/*/platformio.ini`
  - `pio pkg list -e <env>`
- Flags/tools: `pio pkg list`, lockfile or `pio pkg lock`-style snapshot compared in CI

### E2-24 Fleet runs different cores, platforms and driver versions per board

- Home: §20.4 Library API Drift (and §20.3)
- Status: new
- Rows: 6 | Yield: high
- Evidence:
  - C-04 / F1-1 / BD-c04 (t_deck, t_deck_plus, t_deck_pro, t5_epaper resolve Arduino 2.0.14 / IDF 4.4.5; other 26 boards 2.0.17 / IDF 4.4.7)
  - B-05 (RadioLib 7.6.0 on most boards, 7.1.2 on t_deck_pro and t5_epaper)
  - 1830d8ed-pa (t_deck_pro 7.1.2: two-argument `setOutputPower` does not build)
  - TBEAM1W-PWR-01 (two RadioLib versions change API behaviour per board; source pin asserts both paths)
  - CA-COMP05 (t_deck_pro RadioLib 7.1.2 vs 7.6.0 and platform 6.5.0 vs ^6.13)
  - up#749 (old libs carried integer overflows in timing functions, RadioLib below 7.6.0; PR closed)
- Draft:
  - **One fleet, several toolchains: any statement "all releases use X" must be re-derived per env, and shared code must compile against every version in the fleet:** four boards pin `espressif32@6.5.0/6.6.0` (Arduino 2.0.14 / IDF 4.4.5) while 26 boards run 2.0.17 / IDF 4.4.7; documentation said "all 2.0.17" (C-04, F1-1); the version-anchored patch scripts hit only the 2.0.17 text and must announce "AE patches NOT applied" elsewhere (BD-c04); two RadioLib versions put shared CAD/CSMA and `setOutputPower` on different drivers without test (B-05, 1830d8ed-pa, TBEAM1W-PWR-01); old versions kept known overflows (up#749). _Check:_ produce a matrix env to (platform, framework, IDF, RadioLib, NimBLE, LVGL, toolchain); every cell that differs from the majority needs a reason or a bump; each version-dependent API gets one wrapper (`rf_pa.h`) with a test that pins both paths; security patches and CVE lookups (§24.1) are run per distinct IDF version, not once.
- Grep: `pio pkg list -e t_deck_pro | head; grep -nE 'platform *=|RadioLib' platformio.ini variants/*/platformio.ini`
- Flags/tools: version matrix script, `pio pkg list`

### E2-25 Build-time patches of third-party code: anchors, idempotence, stale markers, premises

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (place after §20.5)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - AU-28 / AE-01 (patch capped every header line at 2048 B; github.com 302 has a 4,204-byte line; every download failed on every image since 2026-11-23)
  - AU-28/stale-marker (a "marker present" short-circuit left an already patched store unchanged after the fix)
  - AE-patch-global (patches the GLOBAL package store shared by all projects; folder swaps among 2.0.17, Tasmota, 2.0.14)
  - PATCH-fail (library present with no patch target: fail loud; patch absent where library absent)
  - NB-F5 (NB-03 blamed the 4-block msys pool while the mbuf comes from the 10-block ACL pool)
  - lwip-prebuilt (libraries ship prebuilt; version bumps rejected; no regression test yet)
- Draft:
  - **A patch applied to a library in a shared package store needs exact-text anchors, an idempotent versioned marker, a loud failure, a removal condition, and its own review:** pre-scripts patch `~/.platformio/packages/...` (arduino-esp32 HTTPClient, WiFiUDP, hostByName; NimBLE; W5100S; IDF mdns/dhcpserver; lwIP MTU via `--wrap`). Failure modes recorded: the patch itself broke the feature (AE-01 capped header lines at 2048 B and returned -7; the real 302 carried 4,204 B; AU-28, 03a30cac); a fix to the patch was skipped because "marker present" short-circuited the apply (AU-28/stale-marker; fix: versioned markers, freeze the V1 literal, verify the installed block equals the current patch, raise on a stale marker); the store is global, so "older" bisect builds were already patched and not clean (AU-28 bisect; a wrong theory "GitHub side" cost days); patch anchored on one library version silently applies to nothing on another (BD-c04: loud "AE patches NOT applied"); a link-time `--wrap` flag must be appended once per framework line and idempotently (lwip_wrap.py, FORMAL-01 lwIP #2); a patch rationale can be wrong (NB-F5). _Check:_ each patch script: (1) exact-text anchor with a count assertion (`s.count(old)==1`), (2) a versioned marker plus a check that the installed block equals the current block, (3) build fails (not warns) when the library is present and the anchor is missing, (4) an idempotence test (apply twice, apply over v1), (5) a host harness for the patched code path (17-case HTTP header harness), (6) a "remove when upstream fixes" line, (7) the premise of the patch measured before the patch (which pool, which header length). A patch-driven regression is bisected on a clean package dir (separate `PLATFORMIO_PACKAGES_DIR`), then on CI's release build as the control.
- Grep: `ls tools/*patch*.py tools/lwip_wrap.py tools/tests/test_*patch*.py; grep -n 'marker\|count(' tools/arduino_esp32_patch.py | head`
- Flags/tools: apply-twice test, clean-store build, `diff` of the patched file against the pristine tarball

### E2-26 Defects in patched libraries and prebuilt IDF components (instances to carry in the library review)

- Home: §24.2 Library-Specific Issues (add rows) and NEW SECTION "Third-party patches and prebuilt libraries"
- Status: extends (§24.2 lists RadioLib, NimBLE, ArduinoJson, ElegantOTA, AsyncWebServer; add the following)
- Rows: 18 | Yield: high
- Evidence:
  - W5100S-ETH-07 (OOB on `state[MAX_SOCK_NUM]` when allocation fails, plus endless `execCmdSn` loop ending in WDT reset; 20 guards)
  - ASYNCWS-GHSA (ESPAsyncWebServer 3.3.23 multipart boundary integer overflow GHSA-4phx-fcj6-46r4, NULL write GHSA-8m8p-vhxc-jmjw; AsyncTCP abort() UAF)
  - NB-01 (NimBLE `setValue` not NULL-safe; first patch form wrote `m_attr_value[0]` without check)
  - NB-04 / NB-05 / NB-06 / NB-07 (free after failed stop; init unwind unbounded sync wait; host task returns without `vTaskDelete`; stop counter not reset)
  - up#1332 / 9696a3ba-lib (mDNS decompression without depth limit; DHCP option 26 MTU below 576; dhcpserver unchecked malloc, leases never evicted)
  - mbedtls#6 (RSA above 4096 bit returns NOT_ACCEPTABLE with `LARGE_KEY_SOFTWARE_MPI` off; RSA-8192 server kills every update download)
- Draft:
  - **Library-review findings that the build must carry (each needs a regression test and a version gate):** W5100S socket index OOB (`s >= MAX_SOCK_NUM` missing in 20 places; endless wait loop and ARP-timeout-sized deadline, ETH-06: deadline must exceed 2,646 ms), NimBLE 2.2.3 teardown races and unbounded waits (NB-01..NB-07), arduino-esp32 2.0.17 HTTPClient header cap/deadline, WiFiUDP/WiFiClient abort on allocation failure, `hostByName` late callback writing the caller's stack, IDF 4.4.7 mDNS/DHCP-server bounds and lease eviction, DHCP option 26 MTU floor 576 via `--wrap`, ESPAsyncWebServer/AsyncTCP advisories (pinned versions 3.3.23/3.2.14; fixed in 3.12.1/3.6.1), mbedTLS RSA > 4096 bit has no software fallback in the prebuilt build. Nothing from the lwIP/mbedTLS reviews had been independently reproduced and none had a regression test (lwip-prebuilt). _Check:_ the library inventory lists, per library, the pinned version, the known CVE/GHSA list, the local patch ids and the test that fails without the patch; fix routes for prebuilt libraries are only (a) pre-script patch of source libraries, (b) own mitigation, (c) link-time `--wrap` or replacement object, (d) accept with reason; the audit marks which route each finding took.
- Flags/tools: GHSA lookup per pinned version, host harness for the patch

### E2-27 Vendored, copied and unlicensed libraries; in-place edits invisible to `lib_deps`

- Home: NEW SECTION "Third-party patches and prebuilt libraries"
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - N-11 (GPL-3.0/LGPL-3.0 libraries statically linked into MIT firmware; TinyGSM patched in place)
  - F8-4 (two libs without licence; a bot commit edited vendored TinyGSM invisibly, reverted on refresh)
  - OTA-MBEDTLS-COPY (copied 23,000-line mbedTLS added then removed before release; TLS comes from framework)
  - 5488f0bc (vendored mbedTLS 2.28.7 removed; stock record 16,717 B; AU buffer must hold both records)
  - up#781 (SD library added "FS.h: No such file"; 122 files ~27,000 lines vendor code removed)
  - MEM-04 (vendored lib/tinyxml2 with a source filter to drop `contrib/`)
- Draft:
  - **Vendored copies drift from upstream, hide edits from the dependency list and carry licences:** GPL-3.0 and LGPL-3.0 libraries (GxEPD2, ESP32-audioI2S, epdiy, TinyGSM) are statically linked into an MIT firmware, two libraries (es7210, Timeout) have no licence, and a bot commit edited vendored TinyGSM in place so the change is invisible to `lib_deps` and reverts on refresh (N-11, F8-4). A copied mbedTLS (23,000 lines, 4 KB output record) shadowed the framework's and had to be removed because the stock record is 16,717 B and the buffer sizing depended on it (OTA-MBEDTLS-COPY, 5488f0bc). _Check:_ list `lib/` and every `lib_deps` URL with licence and origin commit; vendored copies carry a `VENDORED.md` with the upstream sha and the patch list; a library that shadows a framework-provided one is a finding; licence compatibility is checked against the project licence per statically linked library.
- Grep: `ls lib/; grep -rL 'SPDX\|Licen[cs]e' lib/*/ | head`
- Flags/tools: licence scanner (`reuse lint`, `scancode`), `pio pkg list --tree`

### E2-28 Shared PlatformIO package store and global build state

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (also §25 for gate reproducibility)
- Status: new
- Rows: 16 | Yield: high
- Evidence:
  - ESP32-SAFEBOOT-PINGPONG (Tasmota fork and mainline share `framework-arduinoespressif32`; next Tasmota build crashed)
  - f3a55ffe (Tasmota platform overwrote `SSL_CERT_FILE` in the pio process; later registry calls failed UnknownCA)
  - up#1162 (every mainline build broke the next safeboot build with `TypeError: NoneType PathLike`)
  - upnext-01 (PIO download host answered 403; safeboot envs overwrite 6.13 framework and tools)
  - parallel pio (two pio processes: "Directory not empty", 0-byte `.o`, linker errors in untouched files)
  - PLATFORMIO_BUILD_FLAGS / 34ea128e (a flag change changes the project checksum and wipes all of `.pio/build`)
  - safeboot.bin (root files flashed by every ESP32 upload; K15 changed `src/safeboot/`, stale images shipped)
- Draft:
  - **The package store, the build directory and checked-in binaries are shared mutable state that makes builds depend on history:** two platform families (mainline espressif32 and the Tasmota fork) install into the same package directory and swap each other's framework (crash with `get_package_dir None`, healed on the second call); the Tasmota build also changed process environment (`SSL_CERT_FILE`) so later registry calls failed (f3a55ffe); safeboot envs overwrite the 6.13 framework and tools in the shared store and app envs re-download every full run, failing when the download host answers 403; two parallel `pio` processes corrupted the framework dir and archives; changing `PLATFORMIO_BUILD_FLAGS` (e.g. `-DINSTRUMENT_ENABLED=1`) or editing any `platformio.ini` changes the project checksum and wipes every env's build dir, losing maps and artefacts; `safeboot.bin` is a checked-in artefact flashed by every ESP32 upload and was stale after a source change (K15), and safeboot builds rewrite the tracked root binaries as a side effect. _Check:_ build safeboot envs in a separate last `pio` call with a separate `PLATFORMIO_PACKAGES_DIR`; one `pio` at a time per package dir (mkdir-lock); copy `firmware.bin/.elf/.map` immediately after the build; a CI step that rebuilds checked-in binaries from source and diffs (`safeboot*.bin`, `web_assets.h`); the gate keeps the same `PLATFORMIO_BUILD_FLAGS` for the whole run or asserts the checksum is unchanged.
- Grep: `git ls-files | grep -E '\.bin$'; grep -n 'PLATFORMIO_PACKAGES_DIR\|PLATFORMIO_BUILD_FLAGS' tools/*.sh tools/*.py .github/workflows/*.yml`
- Flags/tools: separate package dirs, build-dir copy, binary-vs-source rebuild diff

### E2-29 Toolchain pins: host tools, cross compiler, LTO, libs archive

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (or §20.4)
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - macOS 27 note (pinned gcc-arm 7.2.1 is x86_64 only; Rosetta removed; every nRF52 build failed "Bad CPU type")
  - cl-rosetta-nrf52 (install Rosetta; do not bump the toolchain, since gates compare byte-identical regions)
  - SIZE-15 (nRF52 `lib_archive = no`; LTO fails in the assembler "offset out of range")
- Draft:
  - **The compiler is an input; pin it, know its age, and do not "bump" it to fix a host problem:** the nRF52 toolchain (gcc-arm 7.2.1, x86_64 only) fails with make "Error 126 / Bad CPU type" on a host without Rosetta; the fix is the translation layer, not a new compiler, because the gate compares RAM/flash regions (note, cl-rosetta-nrf52). The compiler age decides which flags exist (E2-03: no `-ftrivial-auto-var-init` before gcc 12; gcc 8 does not flag `snprintf` varargs). nRF52 LTO failed in the assembler (SIZE-15) and `lib_archive = no` trades 4.3 KB for ISR-override risk. _Check:_ record compiler name and version per env in the build log and the artefact (`__VERSION__` string in the image); list flags that the pinned compiler cannot accept; any toolchain change is its own commit with a region-by-region size diff; LTO is either off with a recorded reason or on with a behaviour test (E2-43).
- Flags/tools: `arm-none-eabi-gcc --version`, `xtensa-esp32-elf-gcc -v`, `strings firmware.elf | grep 'GCC:'`

### E2-30 Upload and flash commands: port, protocol, per-variant copies

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (or §23 deployment, if present)
- Status: new
- Rows: 13 | Yield: medium
- Evidence:
  - 87 / 151 / UPLOAD-PORT (no `--port`: esptool guessed and flashed the wrong board with two attached)
  - up#1118 (`upload_protocol = custom` never runs port autodetect; `$UPLOAD_PORT` empty; esptool `--port ""` aborts)
  - BENCH-TRAP-UPLOAD (autodetect picked the T-Deck before the CP2102 for every "Heltec" upload; measurements on the wrong firmware)
  - UP-07 (`--port "$UPLOAD_PORT"` in 27 files vs 18 upstream; operator reports problems, invocation not recorded)
  - W7-II-ENV / neo-W7-3 (`${this.__env__}` in a base section aborts `pio project config`; 23 variants repeated the command)
  - TBEAM-UPLOAD-921600 (hard-coded `-b 921600` the board does not tolerate)
- Draft:
  - **Upload commands are build config with failure modes of their own:** a command without `--port` lets esptool choose and flash the wrong device (27 variants, 87/151); `upload_protocol = custom` skips autodetect so `$UPLOAD_PORT` is empty and `--port ""` aborts (up#1118); with several boards, `pio run -t upload` picked the T-Deck's USB-JTAG before the CP2102 for every "Heltec" upload and four measurement runs ran on the wrong firmware (BENCH-TRAP-UPLOAD); a forced baud rate the board does not tolerate (TBEAM-UPLOAD-921600); `${this.__env__}` in a base section is evaluated standalone and aborts `pio project config` (W7-II-ENV, neo-W7-3; fix: SCons `$BUILD_DIR`); 23 variants repeated an identical command, which hides divergence (D6). A new variant also needs the flasher tables, the CI mv line and the artefacts list (P-06, L-06: "a new env is four tables"). _Check:_ one upload command per base section; every command passes the port explicitly; after a flash, compare the build time the node reports against the artefact (BENCH-TRAP-UPLOAD); `pio project config` must evaluate without error for all envs.
- Grep: `grep -nE 'upload_command|upload_protocol|upload_port' platformio.ini variants/*/platformio.ini | grep -v -- '--port'`
- Flags/tools: `pio project config`, effective-config diff

### E2-31 Partition tables, bootloader mode and board JSON flags

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (or §22 OTA/boot)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - AU-16 / 22b13194 (T-Beam 1W board JSON `flash_mode dio`; IDF5 Safeboot behind a DIO bootloader misread NVS; empty settings, AP, image invalid rc 8194)
  - WF-04 / 3f446720 (t_deck_pro used the default 16 MB table; web-flash manifest wrote Safeboot into app0)
  - TDECKPRO-BOARDJSON (renamed T-Watch S3 board file still carries `-DARDUINO_TWATCH_S3_M10Q`; `qio_qspi` vs `opi`)
  - up#694 (boards/t-deck.json missing PSRAM flags)
  - up#326 / up#342 (BOARD_HAS_PSRAM duplicated; `ARDUINO_USB_CDC_ON_BOOT=1` sends Serial to the wrong USB port)
  - AU-13-flag (without BOARD_HAS_PSRAM `esp32-hal-psram.h` undefines CONFIG_SPIRAM; PSRAM allocator valid only on flagged builds)
- Draft:
  - **Board JSON files and partition tables are build inputs that grep of the ini misses, and a wrong value costs data, not a build error:** a board JSON with `flash_mode dio` shipped a DIO bootloader; the IDF5 Safeboot behind it misread the flash, saw no settings, opened an AP and wrote an empty settings page: the node lost its settings (AU-16). The t_deck_pro env shipped the default 16 MB table so the web flasher wrote Safeboot into `app0` and the app never ran, and SPIFFS moved and was reformatted (WF-04, up#1238 1.3). A board file copied from another board carries its defines and name (TDECKPRO-BOARDJSON); PSRAM defines are only valid together (AU-13-flag, up#694, up#326); every CDC env gets `ARDUINO_USB_MODE=1` from `boards/*.json`, not the ini (console-tx-ring note). _Check:_ include `boards/*.json` in the flag grep and in the effective-config dump; the flasher derives offsets from the env's partition table and fails if the manifest disagrees (`check_partition_layout()`); a runtime guard reads the bootloader's flash mode before handing over (Safeboot SPI_MEM_CTRL_REG); a new board file is diffed against its source for stale names and defines; flash a fresh image on a board with existing settings and verify the settings survive.
- Grep: `grep -nE 'flash_mode|memory_type|psram_type|extra_flags|ARDUINO_USB|partitions' boards/*.json; grep -n 'partitions' platformio.ini variants/*/platformio.ini`
- Flags/tools: `check_partition_layout()`, board-JSON diff, `esptool image_info`

### E2-32 Build inputs outside the repository change the image (env vars, tags, dev channel)

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (reproducibility)
- Status: new
- Rows: 3 | Yield: medium
- Evidence:
  - MC-env (envs with their own `extra_scripts` do not inherit MC_ENV_NAME/MC_BUILD_TAG; MC_AU_DEV_CHANNEL only by env var)
  - MC_AU_DEV_CHANNEL (without the exported var the image refuses `--updchan dev` and resets stored dev to prod at boot)
  - AUUX-tag (without MC_BUILD_TAG exported the run reads "local"; reinstall guard cannot tell restart from fallback)
- Draft:
  - **A build variable that is not in the repository makes two builds of one commit different:** `MC_AU_DEV_CHANNEL`, `MC_AU_TEST`, `MC_BUILD_TAG` come from the shell environment; a local build without the export refuses `--updchan dev` and `prodLockNormalise()` silently moves a bench node off the dev channel; envs with their own `extra_scripts` (native stubs, Safeboot) do not get `MC_ENV_NAME`/`MC_BUILD_TAG`, so code must default them with `#ifndef`. ESP32 app builds are also not byte-reproducible, so images are compared by region, not hash. _Check:_ list every `os.environ`/`getenv` read in `extra_scripts` and pre-scripts; each is documented where the build is described, and defaulted safely; embed the build tag and the list of active feature switches in the image and print it in `--info`, so two images can be told apart; CI builds from a clean environment with the release tag set.
- Grep: `grep -nE "os\.environ|getenv|env\.get" tools/mc_build_defines.py tools/*.py`
- Flags/tools: `--info` build identity, clean-environment CI build

### E2-33 Prove the change is in the artifact; compare effective config, not source text

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (or Appendix B.9 as COMP-05)
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - BENCH-TRAP-FLAGS (`-D INSTRUMENT_ENABLED=1` with a space silently dropped; build SUCCESS; no-space form works)
  - W7-GATE-BLIND (golden lint reads `configuration.h` as text and cannot tell a correct hoist from a dropped value)
  - variant-ini-effective (a macro dump cannot see ini hoists; `pio project config` of 68 envs is compared to a baseline)
  - FH-golden (variant-macros goldens silently drifted since 10-02)
  - GPSV4-golden (variant-macros-effective.txt already stale; no gate checks it)
  - test_gen_web_assets (generated asset header can drift from sources)
  - rel-field-command-scan (a guard change can drop shipped commands; strings scan both images)
- Draft:
  - **A green build is not proof that a change reached the image: scan the built artefact for what should be present and what should be absent:** `PLATFORMIO_BUILD_FLAGS="-D INSTRUMENT_ENABLED=1"` with a space is silently dropped, the build says SUCCESS, the node answers "wrong command" (BENCH-TRAP-FLAGS); a macro-text lint cannot tell a correct default hoist from one that dropped a value for one board, so goldens compare the compiler's `-dM -E` dump per env from the compile database (W7-GATE-BLIND, variant_macros_effective.py) and PlatformIO's resolved config for 68 envs against a pre-refactor baseline, ignoring `extends` (variant-ini-effective); goldens that nobody regenerates drift for weeks (FH-golden, GPSV4-golden); a generated header drifts from its sources unless a test regenerates and compares (test_gen_web_assets). _Check:_ every flag-dependent claim gets a probe in the artefact: `strings`/`nm` on the ELF for a marker string or symbol expected present and for names expected absent; read the effective value from the ELF (stack size, MTU floor) or print it at boot; regenerate golden files after every `platformio.ini` edit and fail the gate if they differ; run the check as a step in the release recipe (strings scan both T-Deck images and one nRF52 ELF).
- Grep: `strings -a .pio/build/<env>/firmware.elf | grep -c '<marker>'; nm -C firmware.elf | grep -c '<symbol>'`
- Flags/tools: `strings`, `nm`, `-dM -E` dump per env, `pio project config --json-output` baseline

### E2-34 Green on the host or on one compiler, red on the target

- Home: §20.5 Compile-Time Configuration Drift (host versus target subsection)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - nRF52 uint32_t printf (`uint32_t` is `long unsigned int` on nRF52; `%08X` needs casts)
  - 938f0031 / RAM-WSP-CAUSE (captureless lambda getters are not constant expressions under `-std=gnu++11` on nRF52: table in RAM on every board)
  - ffe097aa (`snprintf` undeclared under GCC where clang accepts; address of a temporary is a GCC error)
  - up#781 / up#779 (`std::atomic<int>` broke the build, ~50 uses without `.load()`; PR reverted)
  - m3 (claim "mbedtls linked on both platforms" false: nRF52 uses CC310)
  - F1/F2/F3 (upstream KISS code uses `String` on fields the fork made `char[]`)
- Draft:
  - **Host compilers and libc differ from the target in ways a host suite hides:** `uint32_t` is `long unsigned int` on the ARM toolchain, so `%08X` needs casts (nbr-stage2); newlib-nano printf, struct layout 2008 vs 1968 B between platforms (notes neo-15, neo-22b, CQ-08); the nRF52 build uses `-std=gnu++11`, where a captureless lambda in a table is not a constant expression, so the table was built at startup and lived in RAM on every board (880 B RAK, 1,000 B S3; 938f0031, RAM-WSP-CAUSE; fix: type-tagged `constexpr` rows plus lint); GCC rejects `char[] == "literal"`, undeclared `snprintf` (missing `<cstdio>`) and address of a temporary where clang accepts (CET-SCATTER, ffe097aa); a concurrency "fix" with `std::atomic<int>` broke ~50 uses (up#781); a concept assumed a library linked on both platforms while nRF52 uses a different crypto (m3); an upstream merge mixed `String` with `char[]` (F1/F2/F3). _Check:_ for every shared source, one native build with the target's compiler flags and standard (`-std=gnu++11`, `-fno-exceptions`, same warning set, GCC not clang), and one target link per platform; compile a "target-width" test of printf formats (`-Wformat` against `uint32_t`, `size_t`); verify static-init claims with `nm`/`size` (`.data` vs `.rodata`).
- Flags/tools: `-std=` matching the target, `-Wformat`, `size -A` for `.data`/`.bss`, GCC in the native envs

### E2-35 Hand-written `extern` and ODR hazards that link silently

- Home: §20.5 Compile-Time Configuration Drift (or §25)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - EXTERN-BINDS-NOTHING / neo-25 (`extern bool bInitDisplay` with no definition, linked because nobody reads it)
  - MHEARD-EXTERN (arrays re-declared by hand as `extern`; a missed one links silently at the wrong width)
  - GPIO-01-ODR / 283e3d56 (inline reserved-pin lists differed per TU through a macro leak; RAK4631 console refused WisBlock pins)
  - test_aprs_corpus (`BOARD_HARDWARE` stubbed as `uint8_t` while the header declares `extern int`)
  - nrf52_ble.cpp:25 (stale extern of an old `sendMessage` signature; link error the day someone calls it)
  - GPIO-01-ODR (batt_functions.h pulled the T-Echo pin header into every nRF52 TU)
- Draft:
  - **A C-linkage `extern` declaration is not checked against its definition, and an inline definition that depends on a macro can differ per translation unit:** hand-written externs link silently at a wrong width or bind to nothing (`bInitDisplay`, stale `sendMessage`, `mheardLat[]`; the `/mheard.dat` layout changed with it); a header that pulled a board's pin header into every nRF52 TU made the inline reserved-pin lists differ per TU, an ODR violation that made the RAK4631 console refuse pins 17 and 19-27 (GPIO-01-ODR); test stubs defined `BOARD_HARDWARE` as `uint8_t` where the header declares `int` (ODR/UB in the test, copied across three suites). _Check:_ an `extern` lint that matches every declaration against the one definition (carve_extern_lint.py widened to 10 files/52 externs); link with `-Wl,--warn-common`; compile with `-flto -Wodr` in a scratch build to expose ODR violations; keep per-board tables in one TU with `static_assert`s.
- Grep: `grep -rnE '^\s*extern\s+(volatile\s+)?[a-zA-Z_0-9 ]+\s+[a-zA-Z_0-9]+(\[[^]]*\])?\s*;' src | wc -l`
- Flags/tools: `-flto -Wodr` (scratch), `-Wl,--warn-common`, extern lint

### E2-36 Host-test envs that cannot link, miss the platform arm, or hide a red gate

- Home: §18.4 Tests That Cannot Fail, and Untested Critical Modules
- Status: extends (§18.4: add build-config reasons: unlinked envs, stubs, instrument overridden by the runner)
- Rows: 12 | Yield: medium
- Evidence:
  - native_parsers (env did not link since PR #1147; five tests red unnoticed; three `sendMheard()` cases asserted nothing)
  - NATIVE-LINK-0818 (`[env:native]` pulled upstream suites and failed to link)
  - udp_frame_twin-stub (removal of outbox lost a stub; env intermittently did not link)
  - TG-stubradio (`test_country_twin` takes radio macros from its own stubs, not from variants/)
  - b94c0166 (gate passed `--select` on the command line, overriding `ruff.toml`; unpinned ruff)
  - TESTGATE-01 (`test/test_compress` holds only inert upstream copies; own suite removed)
  - F7-5 (without ESP32 defined, headers pull nRF52 WisBlock-API.h; native compiles blocked)
- Draft:
  - **A test env that does not link, or an instrument that overrides its own config, reports green or red for the wrong reason:** `native_parsers` did not link for weeks (PR #1147) so five tests stayed red while three cases asserted nothing (reclaim-abschluss Funde 3); an upstream move made `[env:native]` pull foreign suites that failed to link (NATIVE-LINK-0818); a removed outbox lost the stub for the server-ACK ring stop and the env linked intermittently (udp_frame_twin-stub); a twin test took radio macros from its own stubs, not the variant, and so cannot see platform-specific guards (TG-stubradio, UDP-twin-blind); the lint gate passed `--select` on the command line and so rules added to `ruff.toml` never reached it (b94c0166); inert upstream copies sat in a suite directory (TESTGATE-01); an RM write branch compiled by no native env needed source-pin tests (rm-updchan). _Check:_ each native env has `test_filter` and links standalone; each suite lists the production files it compiles, and the report states the files in no native env (407 of 644 src files, campaign-test-gate); configuration is read from one place (the ini or the config file, not both); pin the lint tool version; a stub is derived from the production declaration, and a test that exercises a platform guard runs with that platform's macros.
- Flags/tools: `pio test -e native* --list-tests` (not bare `pio test`), coverage of compiled files, pinned linter

### E2-37 Sanitizers and `-Werror` off in the host test envs

- Home: §18.4 / Appendix B.9
- Status: new
- Rows: 2 | Yield: medium
- Evidence:
  - BF-san-off (ASan/UBSan off in `native` (71 suites) and `native_blocked_calls`; before TESTGATE-01 also in six parser envs)
  - six native parser envs (sanitizers added; a planted overflow in test_dhcps_opt turns red; no findings)
- Draft:
  - **Parser suites run without ASan/UBSan prove less than they seem:** six parser envs had no sanitizer until a campaign added them (a planted overflow turned the suite red); `native` with 71 suites and `native_blocked_calls` remain without. _Check:_ every native env that compiles parser or buffer code builds with `-fsanitize=address,undefined -fno-sanitize-recover`; plant one overflow per env and confirm red; where a sanitizer cannot be enabled (stubbed allocator, cross-compiled), list the env as unsanitised with a reason.
- Flags/tools: `-fsanitize=address,undefined`, `-fno-sanitize-recover=all`

### E2-38 Fork couplings, path lists and "a new env is four tables"

- Home: NEW SECTION "Third-party patches and prebuilt libraries" (or the PR-port section)
- Status: new
- Rows: 8 | Yield: low
- Evidence:
  - F8 (neo path lists missed two files; `derive.sh` identity gate would fail)
  - snf-port rules (path lists missing 19 NBR code and 19 test paths)
  - pr-fork-couplings (ported files drag native env sections, extra_scripts, NATIVE_BUILD blocks)
  - #1115 (path filter drags in native test envs, tools pre-script, -Werror policy, `--port` in 27 variants)
  - L-06 / P-06 (new env is four tables: meshcom-ci.yml, variant-ini-effective.json, pages_flasher.py, mv line)
  - PF-01 (pages_flasher `variant_dir()` read `variants/<env>`; OTP env lives elsewhere)
  - FAKETEC-REV-01 (foreign board port: unguarded shared changes broke RAK4631, T114/T-Echo; `platformio.ini` rewritten whole; HWID reused)
- Draft:
  - **Per-env tables spread over scripts, CI and flasher drift; a ported change drags in couplings the target tree lacks:** adding an env touches CI's env list, the flasher tables, the effective-config baseline and the release `mv` line (L-06, P-06, PF-01); a foreign board port changed shared code without guards and rewrote the ini wholesale (FAKETEC-REV-01); a firmware-only PR assembled by path filter carried native envs, a fork pre-script, the `-Werror` policy and `--port` in 27 variants (#1115, pr-fork-couplings). _Check:_ a new env is checked against a generated list of every file that names an existing env; a PR port is built on the smallest env without the feature and one per platform; shared changes in a board port need a guard per board and a RAM/flash diff on the other boards.
- Flags/tools: env-name grep across tools, `.github`, flasher

### E2-39 Board configuration copied from the nearest board keeps stale pins and flags

- Home: §20.3 Firmware/Hardware Compatibility Matrix
- Status: new
- Rows: 48 | Yield: high
- Evidence:
  - GPIO-08 / GPIO-09 (T-Deck copies in `t_deck_pro/configuration.h`: SD CS = GPS_EN, touch INT wrong; eight copies removed, `#error` guard)
  - up#327 (E22-DevKitC-1-N16R8 copied VEXT/battery/LoRa pins from other boards; GPIO1/2/7 collisions)
  - GPS-06 / up#837 (GPS RX/TX swapped on T-Deck; GPS silent on self-wired modules)
  - GPSV4-01 (Heltec V4 GNSS never worked: UART swapped, kit unpowered, I2C on PPS/reset lines)
  - LED-V4R8 / LED-17 (V4 env uses V3 board def; BOARD_LED 35 is octal PSRAM on R8)
  - LED-04 (T-Beam LED code drove GPIO4 while OneWire/DHT used it)
  - R3-03 (eight variants `OneWire_GPIO 99`, macro fallback skipped the validity test)
  - D6-01 (near-duplicate variant configs; clone keeps stale `ADC_MULTIPLIER`: BATT 0.00 V)
- Draft:
  - **A new board configured by copying the nearest board keeps its pin collisions, polarity and defaults, and the build has no pin-conflict check:** wrong or colliding pins reached users for GPS UART (T-Deck swapped, up#837/GPS-06; Heltec V4 swapped and unpowered, GPSV4-01), SD vs GPS (TLORA up#876; T-Deck Pro 39 = `GPS_EN`, GPIO-08), ADC vs PMU IRQ (T-Beam up#409), DIO2 vs ADC (E22 up#359), keyboard INT = LoRa enable (T-Deck Pro 46, GPIO-06), LED pins on a touch pad, a power enable, a WS2812 data line, the modem RI pin or an octal-PSRAM pin (LED-13/15/16/17), and `OneWire_GPIO 99` accepted unchecked by a macro fallback that skips the runtime validity test (R3-03). A cloned variant keeps a stale ADC multiplier (BATT 0.00 V, D6-01) and a board that copies the V3 definition inherits V3-specific pins (V4R8). _Check:_ a build-time pin table per variant with `static_assert`s: no pin used twice, reserved pins (radio, SPI, strapping, PSRAM, USB) not assignable, polarity macros present for every LED, a `#error` when a copied macro of another board is defined (`TDECK_*` in the Pro variant); `variant_macros_effective` diff for every new board against its closest neighbour with each difference justified; a hardware bring-up checklist (GPS, battery, LED, display, SD).
- Grep:
  - `grep -nE 'BOARD_LED|ADC_MULTIPLIER|GPS_(RX|TX)_PIN|OneWire_GPIO' variants/*/configuration.h`
  - `grep -rn 'static_assert' src/pin_board.cpp | wc -l`
- Flags/tools: `static_assert` pin tables, `-Wundef`, effective-macro diff

### E2-40 A second config file next to the sources is not the one on the include path

- Home: §20.5 Compile-Time Configuration Drift
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - CQ-04 / BS-W11 (`src/t-deck/lv_conf.h` unreachable by include walk; `variants/t_deck_plus/lv_conf.h` is active)
  - tdeck-handover 4.3 (setting `LV_DISP_DEF_REFR_PERIOD` had no effect; verified via `#pragma message`)
  - R4-01 (five `lv_conf.h` copies; four with `LV_MEM_CUSTOM 1`, the config/ copy never got the change)
  - C07-LVCONF (21 vestigial `lv_conf.h` copies, 15,010 lines)
  - CHARS-01 (sub-pixel font generated; LVGL skips every sub-pixel glyph when `LV_USE_FONT_SUBPX` is 0)
  - TDECK-THEME (dead lv_conf.h misled two reviews and a research brief)
- Draft:
  - **A config header duplicated in the tree is dead unless it is first on the include path; research and reviews inherit its values:** two `lv_conf.h` files differed; the one beside the sources was never compiled, edits to it had no effect, two reviews and a research brief quoted its values (CQ-04, tdeck-handover 4.3, BS-W11); five copies drifted (R4-01); 21 vestigial copies (15,010 lines) sat in non-LVGL variants (C07-LVCONF). A font generated with a sub-pixel option renders blank when the config disables sub-pixel support (CHARS-01). _Check:_ for each config-like header, find all copies by name and prove which one the compiler reads (`#pragma message("path")` once, or the `-H` include trace, or the `-I` order); delete dead copies; settings that a patch changes are verified in the artefact (E2-33).
- Grep: `find . -name lv_conf.h -o -name 'configuration*.h' | sort; arm-none-eabi-gcc -H ... 2>&1 | grep lv_conf`
- Flags/tools: `-H`, `#pragma message`, `-M` dependency output

### E2-41 Dead code in `build_src_filter`-excluded directories still regresses

- Home: §20.5 Compile-Time Configuration Drift (existing bullet)
- Status: covered (only new evidence)
- Rows: 2 | Yield: low
- Evidence:
  - F3-24f (`Displays/BaseDisplay/SD.cpp:368` three-argument `strcpy` cannot compile; confirmed dead via src_filter excludes)
  - neo-K01-2 (`Platforms/platforms.h` included five dead MCU shims; 43 unused GFX fonts; deleted, verified by grep sweeps)

### E2-42 Struct layout and size invariants without a `static_assert`

- Home: Appendix B.9 Compile-Time Safety (add a rule), §25.2
- Status: new
- Rows: 2 | Yield: medium
- Evidence:
  - CQ-08 (no `static_assert` on `sizeof(settings struct)`; sizeof-neutral reorder passes; layouts 2008 vs 1968 B)
  - neo-K123 (core commit lost two `static_assert`s binding MAXHOP_TEXT_FALLBACK and the command window)
- Draft:
  - **A layout or size invariant that is not a `static_assert` is lost silently:** the persisted settings struct has no size or offset assertion, so a sizeof-neutral reorder builds and passes the guard (platform layouts differ by 40 B, CQ-08); two assertions binding a fallback to a window disappeared while a function moved (neo-K123). _Check:_ every persisted or on-air struct has `static_assert(sizeof)` and `offsetof` for fields used by tools and apps; moving code is a diff that lists removed asserts; `-Wpadded` in a scratch build reveals layout holes.
- Flags/tools: `static_assert`, `-Wpadded` (scratch), `pahole`

### E2-43 Classics with no MeshCom instance: `-w`/`-fpermissive`, LTO, debug versus release

- Home: Appendix B.9 Compile-Time Safety
- Status: new
- Rows: 0 | Yield: medium
- Evidence: none in MeshCom history; general C/C++/embedded knowledge (nRF52 LTO failing in the assembler, SIZE-15, is the only trace)
- Draft:
  - **Build-config switches that hide defects or change behaviour:** `-w`, `-fpermissive`, `-Wno-error=*`, `#pragma GCC system_header` in own headers and `-Wno-` per file turn the warning set into theatre; LTO and `-fwhole-program` change inlining and can expose undefined behaviour or ISR-section placement (an ISR in a library overrides a weak symbol differently with `lib_archive`, SIZE-15); `-O0`/debug builds that differ from release in `NDEBUG`, assertion handling and `-fno-exceptions` give bugs that appear only in one (COMP-02: `NDEBUG` must not be defined; `CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_DISABLE` off). _Check:_ grep `-w`, `-fpermissive`, `-Wno-error`, `NDEBUG`, `-flto`, `-fwhole-program`, `-fno-strict-aliasing` in all ini and board JSON files; build and test the release flag set, not the debug flag set; if LTO is on, run the same tests on the LTO image.
- Grep: `grep -rnE '(^|\s)-w(\s|$)|-fpermissive|-Wno-error|NDEBUG|-flto|-fwhole-program|-fno-strict-aliasing' platformio.ini variants/*/platformio.ini boards/*.json`
- Flags/tools: `-flto -Wodr`, `-fsanitize=undefined` in the release flag set

### E2-44 Classic: an unpinned or implicit dependency resolves differently on CI

- Home: §20.4 Library API Drift (merge into E2-23)
- Status: covered (only new evidence is E2-23's; keep as one bullet there)
- Rows: 0 | Yield: low
- Evidence: none beyond E2-23 (59 and BD-nrf-pin show CI and local builds differing)

---

## Top patterns

**1. A flag that does nothing is invisible: name overridden, dropped, or not an input.** `-D CONFIG_ARDUINO_LOOP_STACK_SIZE=12288` was redefined to 8192 by the framework's `sdkconfig.h`; `pio project config` showed the flag, the build was green, the loop task overflowed on an extUDP datagram four of four times (extudp-stack-cfg, BF-loopstack); `-D INSTRUMENT_ENABLED=1` with a space was dropped with BUILD SUCCESS (BENCH-TRAP-FLAGS). -Werror covers src/ only, so the redefinition warning was not fatal. _Check:_ read every tuning value back from the ELF or at boot, make macro redefinition fatal, strings-scan the image for what should and should not be there. → §20.5, E2-06, E2-33

**2. Envs that replace `build_flags` lose the shared warning set, debug level, stack size, wrap flags and library tuning.** Five ESP32 envs ran without `-Wall -Wextra -Werror` until October 2026 (68, 56, 2 and 2 hidden warnings; four real defects in t5 ui.cpp); nine of 34 envs had no warnings and 11 had no NimBLE tuning (BUF-WFLAGS, F1-6, W0.2, BF-t5). _Check:_ diff each env's resolved config against its base per key group; a new global flag is greppable in every env that does not inherit. → §18.3, E2-01, E2-05

**3. The warning set was never written down; the census found these off.** src/ builds with `-Wall -Wextra -Wformat=2 -Werror` and `-Wno-missing-field-initializers`/`-Wno-unused-parameter`; not enabled: `-Wconversion` (425 warnings), `-Wsign-conversion`, `-Wvla`, `-Wformat-truncation=2`, `-Wduplicated-cond/-branches`, `-Wlogical-op`, `-Wundef`, `-Wshadow`, `-Wcast-align`, `-Wdouble-promotion`, `-Wfloat-equal`, `-ftrivial-auto-var-init`, stack protector. `-Wformat-truncation` already found `cfwdate[20]`, `-Wundef` found two product-name guards, `-Wformat=2` would have caught SEC-02. _Check:_ record on/off/impossible per flag with its warning count; enable one flag at a time. → §18.3, E2-03, E2-04

**4. A compile-guard default decides what ships, and the host gate stays green.** Five T-Deck commands and four gateway diagnostics sat inside `#if INSTRUMENT_ENABLED` (default 0): absent from every release image for several releases, GUI sound switch dead, help text advertising them; the next recorded decision would have repeated it across all 34 images (INS-01, INS-04, R3-11-PREMISE). _Check:_ diff the command table extracted from the built images (present and absent) around any guard change; premise-check the macro's value per env. → §20.5, E2-14, E2-15

**5. The gate builds one board and calls the change green.** Upstream #1114 merged and reverted in 60 minutes (IRAM +104 B, DRAM +304 B on the tightest envs); a shared edit that passed Heltec V3 and host tests failed all three nRF52 links; t5_epaper never compiled once (eight blockers) while excluded as "known broken". _Check:_ one linked env per platform and per distinct `build_src_filter`; per-region size gate from the map file (not the PSRAM-inclusive RAM line); expected-failure markers for envs red by design. → §20.5, E2-07, E2-08, E2-19

**6. Same-named config sections merge, and a lone board guard stands for a platform.** Three `[nrf52]` sections merged so heltec_t114 and t_echo built with `-D BOARD_RAK4630`; lone `#ifdef BOARD_RAK4630` guards stored MHz where Hz belonged; `#if defined(A) || (BOARD_E22_S3)` worked because PlatformIO strips quotes and `0-0-0-1-0` is -1. _Check:_ read `-D BOARD_*` per env from `pio project config`; replace family guards with platform or capability macros; `-Wundef`. → §20.5, E2-09, E2-10, E2-16

**7. `-Ofast` in the framework voids every NaN guard and fills the flash.** The Adafruit nRF52 core builds with `-Ofast -ffast-math`: `isnan` folded away (`lat=N nan` on the bench), flash 96-98 %, t_echo no longer linked. Sentinels and bit-tests fixed the instance; other native envs do not reproduce the flags. _Check:_ print effective math flags per env; every `isnan|isfinite` site is a bit-test where fast-math is on. → §20.5, E2-21

**8. Patches in a shared package store need versioned markers and a clean-store control.** The AU-28 patch capped HTTP header lines at 2048 B; GitHub's 302 has a 4,204-byte line; every Auto Update download failed in every image for days; the "marker present" short-circuit left old stores unfixed; bisect builds were already patched. _Check:_ exact-text anchor with a count, apply-twice test, fail loud, clean `PLATFORMIO_PACKAGES_DIR` control build. → E2-25, E2-28

---

## Proposed new sections

1. **NEW SECTION "Build Inputs, Third-Party Patches and Reproducibility" (place after §20.5).** Scope: everything that enters the image besides src/: package store, patches, vendored libraries, toolchain, upload commands, board JSON, partition tables, env variables, artefact proofs. P-ids: E2-25, E2-26, E2-27, E2-28, E2-29, E2-30, E2-31, E2-32, E2-33, E2-38. Intro: "The firmware is built from more than the repository: a shared package store, build-time patch scripts, prebuilt framework libraries, a pinned cross compiler, board JSON files and shell variables all change the image. For each input, the audit asks whether it is pinned, whether two builds of one commit are the same, and whether the artefact proves the change is there."

2. **NEW SECTION "Build Flag Audit" replacing §18.3 and §25.3 (merge the two into one, keep §18.3 as home).** Scope: warning set, -Werror scope, suppressed warnings, hardening flags, fast-math, exceptions. P-ids: E2-01 to E2-06, E2-21, E2-22, E2-43. Intro: "Compiler flags are the cheapest audit: every flag that was off hid defects the day it was enabled. List the effective flag set per env, not the base's, and for each missing flag give the count of warnings it would produce."

3. **Subsection of §20.5 "Preprocessor guards and capability macros".** P-ids: E2-09 to E2-18, E2-34, E2-35, E2-40. Intro: "A guard that compiles and links can still be wrong on one board: product-name macros, macros defined nowhere, board lists re-typed in six places, guards that sweep features out of release images. The audit enumerates the build targets that hit each arm and checks the producer and consumer surfaces of one feature against the same macro."

4. **Subsection of §20.5 "Memory-region gates"** (E2-19, E2-20) or merge into §25.2.

---

## Unassigned

- N-36 (from: backlog-1): softAP never started on a fresh ESP32 (cause not stated); not a build pattern.
- 211 (from: changelog; mheardPathBuffer1): upstream path buffer growth 50->52; consumer check; belongs to buffer topic.
- 389ace0d (from: gitlog-2): upstream inserted a branch before the OE default; protocol/network pattern, build only incidental.
- up#590 (from: issues-2): OneButton migration never finished; abandoned refactor, no build mechanism.
- up#690 (from: issues-2): T-Deck 4.35k commands with no effect; cause not stated.
- up#691 (from: issues-2): spectrum scan band ignores country; input handling.
- up#1236 (from: prs-2): hostname data change; not build.
- ETH-05 (from: rest-1): five spellings of the static-IP check; duplicated logic, belongs to a twin-drift topic (could join E2-17).
- GPS-on-without-module (from: campaigns-2 2nd): bench observation, upstream behaviour kept.
- T5_EPAPER and T-Deck Pro msgwake bypass (from: campaigns-2 2nd): display behaviour note.
- specs/cbmc aprs/pass (from: formal-repo 2nd): `--no-unwinding-assertions` on pass jobs is a model-checking instrument issue, not a build flag; send to the formal topic.
- V-01 (from: gate-build 2nd): missing `esp32_exception_decoder` monitor filter on the primary board; tooling.
- up#532 (from: issues-2 2nd): S3 WiFi fails without the E22 module, cause not stated.
- up#656 (from: issues-2 2nd): analog value never assigned; vref per board; not build.
- P11 scripted edits (from: quality 2nd): `str.replace` missing anchors; workflow, could go into the orchestration notes.
- MERGE-0818 (from: release 2nd): merge resolution of a timer comparison; concurrency/timing topic.
- variants/t_deck_plus/lv_conf.h:242 (from: rest-2 2nd): `LV_USE_LOG 0` with `LV_ASSERT_HANDLER while(1)`: silent hang; belongs to silent-failure topic.
- Spot-check: E2-26 row 171 (mbedtls#6) and 173/174 are from library reviews that were "never independently reproduced" (formal-libs note). Rows marked `(inferred)`: census-B10 (gcc older than 12; `snprintf` varargs not flagged by gcc 8), BF-nativeflags, NB-02: cited only as supporting evidence. Rows 34/36 (notes unverified): "DM store `#if` above config include" and "parallel pio" are `(note, unverified)`; E2-13 and E2-28 have other rows as primary evidence. Row 102 "esp32-external-radio" is described both as red (red before W0.2) and red by design (needs overlay): the two gatherers agree it does not build locally.

---

## Coverage ledger

rows in topic file: 538; assigned: 521; unassigned: 17; patterns: 44 (new 32, extends 8, covered 4)

(Per-pattern assigned rows: E2-01 22, -02 15, -03 11, -04 5, -05 10, -06 12, -07 9, -08 24, -09 17, -10 11, -11 30, -12 6, -13 11, -14 25, -15 12, -16 25, -17 9, -18 10, -19 8, -20 26, -21 13, -22 6, -23 10, -24 6, -25 13, -26 18, -27 6, -28 16, -29 3, -30 13, -31 13, -32 3, -33 8, -34 6, -35 7, -36 12, -37 2, -38 8, -39 48, -40 8, -41 2, -42 2, -43 0, -44 0; sum 521. Extends: E2-02, 03, 11, 13, 16, 23, 26, 36. Covered: E2-10, 17, 41, 44. Rows: E2-43 and E2-44 are general-knowledge classics with no row.)
