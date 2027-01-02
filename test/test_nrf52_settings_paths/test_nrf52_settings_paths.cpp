// Native test suite for the nRF52 settings cutover (W3 Wave D):
// src/nrf52/nrf52_flash.cpp's init_flash()/save_settings()/flash_reset() and
// src/nrf52/settings_store_nrf52.cpp's settingsStoreSave()/settingsStoreLoad()
// -- compiled and RUN for the first time here; before this suite the cutover
// only ever compiled and linked (see the wave brief / docs/BACKLOG.md D1-04).
//
// Everything under test is the REAL product source (src/nrf52/nrf52_flash.cpp,
// src/nrf52/settings_store_nrf52.cpp, src/settings_store.cpp,
// src/settings_schema.cpp, src/settings_sanitize.cpp) compiled natively
// against the stub set in this directory. See stubs/nrf52/WisBlock-API.h for
// why a forced pre-include is needed to shadow the real WisBlock-API.h (a
// same-directory QUOTED include from both nrf52_flash.cpp and
// settings_store_nrf52.cpp defeats plain -I shadowing), and
// stubs/Adafruit_LittleFS.h for the in-memory fake filesystem every scenario
// below drives through.
//
//   Verification (no pio env exists yet, see the wave report for the exact
//   command): compiled and run directly with cc/c++.

#include <unity.h>
#include "../support/repo_file.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <counters_store.h>	// countersLoad()/countersSave()
#include <crc32_util.h>		// crc32_buf() -- must match nrf52_flash.cpp's own legacy-blob CRC
#include <msgid_counter.h>
#include <msgstore_api.h>
#include <msgstore_settings.h>
#include <nrf52/WisBlock-API.h> // s_meshcom_settings, meshcom_settings, init_flash_done, MESHCOM_DATA_MARKER
#include <nrf52/ble_adv_ident.h> // bleAdvIdent()
#include <nrf52/ble_settings_v1.h> // s_ble_settings_v1, bleSettingsToV1() -- legacy blobs are v1 images now (D1-04 W3 step 4)
#include <nrf52/settings_store_nrf52.h> // SettingsLoadResult, settingsStoreLoad()/Save()
#include <nrf52/wdt_nrf52.h>
#include <settings_dump_mask.h>
#include <settings_health.h>
#include <settings_schema.h>
#include <settings_store.h>

#include "Adafruit_LittleFS.h" // g_fake_fs, FILE_O_READ/WRITE

// From stubs/malloc_hook.cpp -- one-shot, size-targeted malloc() failure
// injection for the two allocation-failure paths (settingsStoreSave() /
// settingsStoreLoad(), both `malloc(kSettingsBufferCap)`, 4096 bytes,
// documented in settings_store_nrf52.cpp).
extern "C" void mc_arm_malloc_failure(size_t min_size);
extern "C" bool mc_malloc_failure_fired();
extern "C" void mc_disarm_malloc_failure(void);

// ---------------------------------------------------------------------------
// Path literals -- must match the product code's own literals EXACTLY (they
// are internal constants, not exported accessors): "MeshCom-RAK" is
// nrf52_flash.cpp's `settings_name`; the other two are settings_store_nrf52.cpp's
// anonymous-namespace kSettingsPath/kSettingsTmpPath.
// ---------------------------------------------------------------------------
static const char *const kLegacyPath = "MeshCom-RAK";
static const char *const kKeyedPath = "/MeshCom-Settings-Store";
static const char *const kKeyedTmpPath = "/MeshCom-Settings-Store.tmp";
static const char *const kCountersPath = "/counters.txt";
static const char *const kLegacyCrcPath = "/legacy_blob.crc";

// ---------------------------------------------------------------------------
// Fixture helpers
// ---------------------------------------------------------------------------

// A legacy-format blob: a v1 image (s_ble_settings_v1, src/nrf52/ble_settings_v1.h), exactly what
// nrf52_flash.cpp's init_flash() now reads through (D1-04 W3 step 4, Task 1) and what official
// firmware v4.35t still writes as its raw settings blob -- NOT a raw blit of s_meshcom_settings any
// more (that struct's layout is free to change since the D1-04 merge). Built from an actual native
// s_meshcom_settings instance converted through the REAL bleSettingsToV1() (never hand-assembled byte
// offsets), so this suite's notion of "the blob's bytes" always matches whatever this host's ABI and
// the real conversion function actually produce, the same bytes the product code reads back.
static std::vector<uint8_t> make_legacy_blob_from(const s_meshcom_settings &state)
{
    s_ble_settings_v1 img{};
    bleSettingsToV1(state, img);
    const uint8_t *p = reinterpret_cast<const uint8_t *>(&img);
    return std::vector<uint8_t>(p, p + sizeof(img));
}

static std::vector<uint8_t> make_legacy_blob(const char *node_call)
{
    s_meshcom_settings s; // struct defaults
    strncpy(s.node_call, node_call, sizeof(s.node_call) - 1);
    s.node_call[sizeof(s.node_call) - 1] = '\0';
    return make_legacy_blob_from(s);
}

// Matches nrf52_flash.cpp's own recordLegacyBlobCrc() encoding exactly ("%08lX\n" hex, uppercase) --
// Task 7 (addendum): seeds the CRC record a real boot would have written the last time it left the
// legacy blob in a known state, so a test that wants the KEYED store to win can simulate "this blob
// is unchanged since the last migration" instead of always looking freshly-downgraded.
static void seed_legacy_blob_crc(const std::vector<uint8_t> &legacy_bytes)
{
    uint32_t crc = crc32_buf(legacy_bytes.data(), legacy_bytes.size());
    char buf[16];
    int n = snprintf(buf, sizeof(buf), "%08lX\n", (unsigned long)crc);
    TEST_ASSERT_GREATER_THAN(0, n);
    g_fake_fs.seed(kLegacyCrcPath, buf, (size_t)n);
}

// A valid keyed-store record, built through the REAL schema/codec
// (settings_schema::fields() + settings_store::encode()) -- exactly what
// settingsStoreSave() itself would produce for this state.
static std::vector<uint8_t> make_keyed_store(const s_meshcom_settings &state)
{
    static char buf[8192];
    long n = settings_store::encode(settings_schema::fields(), settings_schema::fieldCount(), &state, buf,
                                     sizeof(buf));
    TEST_ASSERT_GREATER_THAN(0, n);
    return std::vector<uint8_t>(buf, buf + n);
}

static std::vector<uint8_t> make_keyed_store(const char *node_call)
{
    s_meshcom_settings s;
    strncpy(s.node_call, node_call, sizeof(s.node_call) - 1);
    s.node_call[sizeof(s.node_call) - 1] = '\0';
    return make_keyed_store(s);
}

static std::string g_refused;
void cmdRefuse(const char *fmt, ...) { g_refused = fmt; }

void setUp(void)
{
    g_refused.clear();
    g_cfgSaveFails = 0;
    g_cfgLoadText[0] = '\0';
    g_fake_fs.reset();
    meshcom_settings = s_meshcom_settings();
    init_flash_done = false;
    mc_disarm_malloc_failure();
}

void tearDown(void) { mc_disarm_malloc_failure(); }

// ---------------------------------------------------------------------------
// (a) keyed fast path: settings load from the store, legacy is never touched
// ---------------------------------------------------------------------------

static void test_keyed_fast_path_wins_and_leaves_legacy_untouched(void)
{
    auto legacy = make_legacy_blob("LEGACY-A1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // Task 7 (addendum): the keyed fast path is refused unless the legacy blob's CRC matches a
    // recorded one -- simulate "this blob was already migrated at some prior boot and has not
    // changed since" so this test still exercises the fast path rather than the legacy one.
    seed_legacy_blob_crc(legacy);

    auto keyed = make_keyed_store("KEYED-A2");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    init_flash();

    // The store won, not the legacy blob -- the two deliberately disagree on
    // node_call so a wrong winner is loud, not a coincidence.
    TEST_ASSERT_EQUAL_STRING("KEYED-A2", meshcom_settings.node_call);

    const auto *after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(after);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)legacy.size(), (uint32_t)after->size());
    TEST_ASSERT_EQUAL_MEMORY(legacy.data(), after->data(), legacy.size());
}

// SENS-05: a stored DHT type outside {11, 22} is replaced by decode() (allowed-value set). The
// correction must be persisted, not only applied in RAM: the keyed file is rewritten with 11.
static void test_keyed_dht_substitution_is_written_back(void)
{
    auto legacy = make_legacy_blob("LEGACY-D1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    seed_legacy_blob_crc(legacy);

    s_meshcom_settings s;
    strncpy(s.node_call, "KEYED-D2", sizeof(s.node_call) - 1);
    s.max_hop_text = 4;        // valid, so the sanitiser has nothing else to correct (fixture default 0 is
    s.node_sset4 = 6146;       // repaired and would trigger the write-back on its own); node_sset4 as init_flash leaves it
    s.node_dht_type = 15;
    auto keyed = make_keyed_store(s);
    const std::string before(keyed.begin(), keyed.end());
    TEST_ASSERT_TRUE_MESSAGE(before.find("node_dht=15") != std::string::npos, "fixture does not carry node_dht=15");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    init_flash();

    TEST_ASSERT_EQUAL_STRING("KEYED-D2", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_INT(11, meshcom_settings.node_dht_type);
    const auto *after = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(after);
    const std::string text(after->begin(), after->end());
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_dht=15") == std::string::npos, "keyed file still holds node_dht=15");
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_dht=11") != std::string::npos, "keyed file not rewritten with node_dht=11");
}

// NOTIFY-01 / EXTUDP-STATUS-01: the three common beeper rows round-trip through the keyed store; a store
// that lacks the new keys (upgraded node) decodes to the struct defaults (inatx false, relaynoise true, beep_time 60).
static void test_keyed_beeper_rows_roundtrip_and_absent_keys_keep_defaults(void)
{
    s_meshcom_settings s;
    s.node_beep_alarm = 1;
    s.node_beep_time = 120;
    s.node_beep_emgrp = 262;
    s.node_inatx = false;
    s.node_relaynoise = false;
    s.node_posparmk = true;   // POS-PARM-01
    s.node_uvtag = true;   // POS-CFG-01 wave 3
    s.node_ina226off = 1;   // INA226-01
    auto keyed = make_keyed_store(s);
    const std::string text(keyed.begin(), keyed.end());
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_beepalarm=1") != std::string::npos, "no node_beepalarm");
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_beeptime=120") != std::string::npos, "no node_beeptime");
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_beepemg=262") != std::string::npos, "no node_beepemg");

    s_meshcom_settings d;
    settings_store::decode(settings_schema::fields(), settings_schema::fieldCount(), &d,
                           (const char *)keyed.data(), keyed.size());
    TEST_ASSERT_EQUAL_INT(1, d.node_beep_alarm);
    TEST_ASSERT_EQUAL_INT(120, d.node_beep_time);
    TEST_ASSERT_EQUAL_INT(262, d.node_beep_emgrp);
    TEST_ASSERT_FALSE(d.node_inatx);
    TEST_ASSERT_FALSE(d.node_relaynoise);
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_posparmk=1") != std::string::npos, "no node_posparmk");
    TEST_ASSERT_TRUE(d.node_posparmk);
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_uvtag=1") != std::string::npos, "no node_uvtag");
    TEST_ASSERT_TRUE(d.node_uvtag);
    TEST_ASSERT_EQUAL_INT(1, d.node_ina226off);

    const char *old_store = "node_call=OLD-1\n";
    s_meshcom_settings o;
    settings_store::decode(settings_schema::fields(), settings_schema::fieldCount(), &o, old_store, strlen(old_store));
    TEST_ASSERT_FALSE(o.node_inatx);   // default off since 2026-12-12 (operator)
    TEST_ASSERT_FALSE(o.node_posparmk);   // POS-PARM-01 default off
    TEST_ASSERT_FALSE(o.node_uvtag);   // POS-CFG-01 wave 3 default off
    TEST_ASSERT_EQUAL_INT(0, o.node_ina226off);   // INA226-01: auto detection
    TEST_ASSERT_TRUE(o.node_relaynoise);
    TEST_ASSERT_EQUAL_INT(60, o.node_beep_time);
}

// WIFI-TXP-01 (upstream #1353): node_wifi_power is dBm 2..20. A stored 60 (the old default, in 0.25 dBm units)
// is migrated to 15 on load, and the correction is persisted: the keyed file is rewritten with 15.
static void test_keyed_wifi_power_legacy_60_migrated_and_written_back(void)
{
    auto legacy = make_legacy_blob("LEGACY-W1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    seed_legacy_blob_crc(legacy);

    s_meshcom_settings s;
    strncpy(s.node_call, "KEYED-W2", sizeof(s.node_call) - 1);
    s.max_hop_text = 4;        // valid, so only node_wifi_power can trigger the write-back (see the DHT test above)
    s.node_sset4 = 6146;
    s.node_wifi_power = 60;
    auto keyed = make_keyed_store(s);
    const std::string before(keyed.begin(), keyed.end());
    TEST_ASSERT_TRUE_MESSAGE(before.find("node_wifip=60") != std::string::npos, "fixture does not carry node_wifip=60");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    init_flash();

    TEST_ASSERT_EQUAL_STRING("KEYED-W2", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_INT(15, meshcom_settings.node_wifi_power);
    const auto *after = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(after);
    const std::string text(after->begin(), after->end());
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_wifip=60") == std::string::npos, "keyed file still holds node_wifip=60");
    TEST_ASSERT_TRUE_MESSAGE(text.find("node_wifip=15") != std::string::npos, "keyed file not rewritten with node_wifip=15");
}

// ---------------------------------------------------------------------------
// (b) sanity-gate rejection -- one case per reason, each must fall through to
// the legacy path (proven by the legacy content winning), never straight to
// flash_reset() defaults.
// ---------------------------------------------------------------------------

static void test_sanity_gate_rejects_empty_store_file(void)
{
    auto legacy = make_legacy_blob("LEGACY-B1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    g_fake_fs.seed(kKeyedPath, "", 0); // file exists, zero bytes

    init_flash();

    TEST_ASSERT_EQUAL_STRING("LEGACY-B1", meshcom_settings.node_call);
}

static void test_sanity_gate_rejects_all_unknown_keys(void)
{
    auto legacy = make_legacy_blob("LEGACY-B2");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());

    static const char content[] = "bogus_key=123\nanother_bogus=xyz\n";
    g_fake_fs.seed(kKeyedPath, content, strlen(content));

    init_flash();

    TEST_ASSERT_EQUAL_STRING("LEGACY-B2", meshcom_settings.node_call);
}

static void test_sanity_gate_rejects_blank_node_call(void)
{
    auto legacy = make_legacy_blob("LEGACY-B3");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());

    s_meshcom_settings s; // defaults
    s.node_call[0] = '\0';
    strncpy(s.node_short, "ABCDE", sizeof(s.node_short) - 1);
    auto keyed = make_keyed_store(s);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    init_flash();

    TEST_ASSERT_EQUAL_STRING("LEGACY-B3", meshcom_settings.node_call);
}

// ---------------------------------------------------------------------------
// (c) legacy -> keyed migration, exactly once, legacy left alone
// ---------------------------------------------------------------------------

static void test_legacy_migrates_into_keyed_store(void)
{
    auto legacy = make_legacy_blob("MIGRATE-1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // No keyed store file at all.

    init_flash();

    TEST_ASSERT_EQUAL_STRING("MIGRATE-1", meshcom_settings.node_call);
    TEST_ASSERT_TRUE(g_fake_fs.exists(kKeyedPath));

    const auto *bytes = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(bytes);

    s_meshcom_settings decoded{};
    strncpy(decoded.node_call, "SHOULD-BE-OVERWRITTEN", sizeof(decoded.node_call) - 1);
    settings_store::DecodeStats st = settings_store::decode(
        settings_schema::fields(), settings_schema::fieldCount(), &decoded,
        reinterpret_cast<const char *>(bytes->data()), bytes->size());
    TEST_ASSERT_GREATER_THAN(0, (int)st.fields_set);
    TEST_ASSERT_EQUAL_STRING("MIGRATE-1", decoded.node_call);
    // A field the fixture never touched should still have round-tripped its
    // struct default -- "decodes back to the same values", not just node_call.
    TEST_ASSERT_EQUAL_INT32(-20, decoded.node_power);

    const auto *legacy_after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(legacy_after);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)legacy.size(), (uint32_t)legacy_after->size());
    TEST_ASSERT_EQUAL_MEMORY(legacy.data(), legacy_after->data(), legacy.size());
}

// ---------------------------------------------------------------------------
// (d) retired pre-compat marker (0xAA 0x57): reset to defaults, never
// reinterpreted as the current layout.
// ---------------------------------------------------------------------------

static void test_retired_marker_resets_to_defaults(void)
{
    s_meshcom_settings would_be_current_layout;
    strncpy(would_be_current_layout.node_call, "WOULDBE-1", sizeof(would_be_current_layout.node_call) - 1);
    would_be_current_layout.valid_mark_2 = 0x57; // the retired marker byte

    const uint8_t *p = reinterpret_cast<const uint8_t *>(&would_be_current_layout);
    g_fake_fs.seed(kLegacyPath, p, sizeof(would_be_current_layout));
    // No keyed store -> falls into the legacy path, which hits the 0x57 check.

    init_flash();

    // Not the value those bytes would have produced under the current layout.
    TEST_ASSERT_TRUE(strcmp(meshcom_settings.node_call, "WOULDBE-1") != 0);

    // Exactly the compiled-in defaults instead.
    s_meshcom_settings defaults;
    TEST_ASSERT_EQUAL_STRING(defaults.node_call, meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_UINT8(MESHCOM_DATA_MARKER, meshcom_settings.valid_mark_2);
}

// ---------------------------------------------------------------------------
// Save side: skip-if-unchanged
// ---------------------------------------------------------------------------

static void test_save_skip_if_unchanged_performs_no_second_write(void)
{
    strncpy(meshcom_settings.node_call, "SKIP-0001", sizeof(meshcom_settings.node_call) - 1);

    TEST_ASSERT_TRUE(settingsStoreSave());
    int writes_after_first = g_fake_fs.open_write_calls;
    TEST_ASSERT_GREATER_THAN(0, writes_after_first);
    int renames_after_first = g_fake_fs.rename_calls;

    TEST_ASSERT_TRUE(settingsStoreSave()); // identical settings, second call
    TEST_ASSERT_EQUAL_INT(writes_after_first, g_fake_fs.open_write_calls);
    TEST_ASSERT_EQUAL_INT(renames_after_first, g_fake_fs.rename_calls);
}

// ---------------------------------------------------------------------------
// Save side: atomicity -- the live path holds the OLD content right up to
// the rename that replaces it.
// ---------------------------------------------------------------------------

static void test_save_atomicity_live_path_held_old_content_until_rename(void)
{
    auto old_bytes = make_keyed_store("OLD-CALL1");
    g_fake_fs.seed(kKeyedPath, old_bytes.data(), old_bytes.size());

    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    TEST_ASSERT_TRUE(settingsStoreSave());

    TEST_ASSERT_TRUE(g_fake_fs.last_rename_had_dest);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)old_bytes.size(), (uint32_t)g_fake_fs.last_rename_dest_previous_content.size());
    TEST_ASSERT_EQUAL_MEMORY(old_bytes.data(), g_fake_fs.last_rename_dest_previous_content.data(), old_bytes.size());

    // The temp path is consumed by the rename -- gone afterwards.
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedTmpPath));
}

// ---------------------------------------------------------------------------
// A rename that fails is the one save failure mode observed on hardware and
// not yet explained: DK5EN-90 printed [SETST];save;rename_failed twice on the
// boot right after a reflash, on 2026-09-12, and has not repeated it since.
// Two things have to hold when it happens, and neither was asserted before:
// the previously persisted file must survive untouched (the whole point of
// writing to a temp path first), and the failure must be VISIBLE -- 234
// save_settings() call sites ignore the bool return, so the console line is
// the only signal a bench session gets. The filesystem inventory is part of
// that line's job: it is what distinguishes "out of space" from a transient
// flash error, which is exactly the open question.
// ---------------------------------------------------------------------------

// LIVE-04 (D3): a failed write prints the one always-on `[SETST];save;fail;<reason>` line.
static void test_write_failure_logs_save_fail_line(void)
{
    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    Serial.clear();
    g_fake_fs.force_short_write = 3;

    TEST_ASSERT_FALSE(settingsStoreSave());
    TEST_ASSERT_NOT_NULL(strstr(Serial.captured().c_str(), "flash.fail what=settings why=write "));
    TEST_ASSERT_NULL(strstr(Serial.captured().c_str(), "[SETST];save;write_failed"));
}

static void test_rename_failure_keeps_old_file_and_reports_the_filesystem(void)
{
    auto old_bytes = make_keyed_store("OLD-CALL1");
    g_fake_fs.seed(kKeyedPath, old_bytes.data(), old_bytes.size());
    const char *const kBondFile = "/adafruit/bond_prph/1";
    g_fake_fs.seed(kBondFile, "bond", 4);

    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    Serial.clear();
    g_fake_fs.force_rename_fail = 2; // the first attempt AND the retry fail

    TEST_ASSERT_FALSE(settingsStoreSave());

    // The live file still holds what it held before the attempt.
    const std::vector<uint8_t> *live = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(live);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)old_bytes.size(), (uint32_t)live->size());
    TEST_ASSERT_EQUAL_MEMORY(old_bytes.data(), live->data(), old_bytes.size());

    // No half-written temp file is left behind.
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedTmpPath));

    const std::string &log = Serial.captured();
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.save why=rename "));
    // The inventory reached the root file AND the one three levels down
    // under /adafruit/bond_prph/, which is the depth the real filesystem
    // uses for BLE bonds -- a two-level walk would have missed it.
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "op=rename_failed file=/MeshCom-Settings-Store size="));
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "file=/adafruit/bond_prph/1 size=4"));
    // Three files, because the inventory is taken BEFORE the temp file is
    // cleaned up: on the space hypothesis the temp file is precisely what
    // pushed the filesystem over, so a report that had already removed it
    // would describe a state that never existed.
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "file=/MeshCom-Settings-Store.tmp size="));
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.fs op=rename_failed files=3 dirs=2 "));
    // 224 is the real geometry: 7 x 4096 B in 128 B blocks (InternalFileSystem.cpp).
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), " max=224 "));
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.fail what=settings why=rename_twice "));
}

// The other half of the same branch: a rename that fails once and works on
// the retry must SAVE, not report a failure. That is the outcome the retry
// exists to produce -- and the console line is what tells a bench session
// afterwards that the failure was transient rather than persistent, which is
// the open question on this row.

static void test_rename_failure_recovers_on_the_retry(void)
{
    auto old_bytes = make_keyed_store("OLD-CALL1");
    g_fake_fs.seed(kKeyedPath, old_bytes.data(), old_bytes.size());

    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    Serial.clear();
    g_fake_fs.force_rename_fail = 1; // only the first attempt fails

    TEST_ASSERT_TRUE(settingsStoreSave());

    const std::vector<uint8_t> *live = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(live);
    // The live path now holds the NEW content -- the retry really wrote, it
    // did not merely stop complaining.
    const std::string live_text(live->begin(), live->end());
    TEST_ASSERT_NOT_NULL(strstr(live_text.c_str(), "node_call=NEW-CALL2"));
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedTmpPath));

    const std::string &log = Serial.captured();
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.save why=rename_retry "));
    TEST_ASSERT_NULL(strstr(log.c_str(), "why=rename_twice "));
    // a first rename failure that the retry repairs is no failed save (D3: the fail line marks a lost write)
    TEST_ASSERT_NULL(strstr(log.c_str(), "flash.fail what=settings"));
}

// The third case, and the one hardware actually produced: rename() performs
// the move and reports failure anyway.
//
// DK5EN-90, W3 migration boot 2026-09-16 (capture
// docs/bench/w3-baseline/rak90-migration-boot-20260916.txt). Retrying there is
// not merely useless, it is actively misleading: the source is already gone,
// so the retry fails for a second and unrelated reason, and the pair is
// reported as rename_failed_twice -> legacy_migration_failed on a migration
// that had written every byte correctly.
//
// So the save must be judged by the destination's content, not by the return
// value: no retry, no failure, and the temp file must not be left behind.

static void test_rename_false_negative_is_accepted_when_the_file_landed(void)
{
    auto old_bytes = make_keyed_store("OLD-CALL1");
    g_fake_fs.seed(kKeyedPath, old_bytes.data(), old_bytes.size());

    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    Serial.clear();
    g_fake_fs.force_rename_false_negative = 1; // moves the file, returns false

    TEST_ASSERT_TRUE(settingsStoreSave());

    // The destination holds the new content and the temp file is gone --
    // exactly the post-condition a successful save promises.
    const std::vector<uint8_t> *live = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(live);
    const std::string live_text(live->begin(), live->end());
    TEST_ASSERT_NOT_NULL(strstr(live_text.c_str(), "node_call=NEW-CALL2"));
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedTmpPath));

    const std::string &log = Serial.captured();
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.save why=rename_false "));
    // The retry must NOT have run: it would fail on a source that no longer
    // exists and turn a correct save into a reported failure.
    TEST_ASSERT_NULL(strstr(log.c_str(), "why=rename_retry "));
    TEST_ASSERT_NULL(strstr(log.c_str(), "why=rename_twice "));
    TEST_ASSERT_NULL(strstr(log.c_str(), "flash.fail what=settings"));
}

// A false negative on a destination that did NOT receive the bytes is still a
// real failure -- the check must be about the content, not about the marker.
// Without this the fix could degrade into "any reported rename failure is
// fine", which would hide the very loss the retry was built to survive.

static void test_rename_failure_that_lost_the_content_still_fails(void)
{
    auto old_bytes = make_keyed_store("OLD-CALL1");
    g_fake_fs.seed(kKeyedPath, old_bytes.data(), old_bytes.size());

    strncpy(meshcom_settings.node_call, "NEW-CALL2", sizeof(meshcom_settings.node_call) - 1);
    Serial.clear();
    g_fake_fs.force_rename_fail = 2; // genuine no-op failure, both attempts

    TEST_ASSERT_FALSE(settingsStoreSave());

    // The live path still holds the OLD content, so the false-negative branch
    // must not have claimed success for it.
    const std::vector<uint8_t> *live = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(live);
    const std::string live_text(live->begin(), live->end());
    TEST_ASSERT_NOT_NULL(strstr(live_text.c_str(), "node_call=OLD-CALL1"));

    const std::string &log = Serial.captured();
    TEST_ASSERT_NULL(strstr(log.c_str(), "why=rename_false "));
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.fail what=settings why=rename_twice "));
}

// ---------------------------------------------------------------------------
// node_power's -20 sentinel (CFG_ESC(CFG_POWER_NOT_SET), outside
// TX_POWER_MIN..MAX on RAK4631) must survive a real save/load round trip
// through the real schema, not a synthetic one.
// ---------------------------------------------------------------------------

static void test_node_power_sentinel_survives_round_trip(void)
{
    meshcom_settings.node_power = -20;
    strncpy(meshcom_settings.node_call, "PWR-TEST1", sizeof(meshcom_settings.node_call) - 1);

    TEST_ASSERT_TRUE(settingsStoreSave());

    meshcom_settings = s_meshcom_settings();
    meshcom_settings.node_power = 7; // poison: a real, in-range value a wrongful clamp could not be confused with

    SettingsLoadResult r = settingsStoreLoad();
    TEST_ASSERT_TRUE(r.file_found);
    TEST_ASSERT_TRUE(r.read_ok);
    TEST_ASSERT_EQUAL_INT32(-20, meshcom_settings.node_power);
}

// ---------------------------------------------------------------------------
// Allocation failure (malloc(kSettingsBufferCap) == malloc(4096) returning
// null) -- the one save/load failure mode with no seam in the fake
// filesystem, so it is injected at the allocator itself (stubs/malloc_hook.cpp).
// ---------------------------------------------------------------------------

static void test_save_allocation_failure_leaves_everything_untouched(void)
{
    strncpy(meshcom_settings.node_call, "ALLOC-001", sizeof(meshcom_settings.node_call) - 1);

    // Lower bound, deliberately NOT kSettingsBufferCap: that constant is
    // private to settings_store_nrf52.cpp and has already been raised once
    // (4096 -> 8192). Arming on the exact value made this test silently stop
    // injecting when the cap moved, and it passed anyway. 1024 is far below
    // any plausible cap and far above every other allocation on this path.
    mc_arm_malloc_failure(1024);
    bool ok = settingsStoreSave();

    // Assert the fault ACTUALLY fired before asserting how the code reacted --
    // without this, "the failure never happened" is indistinguishable from
    // "the failure was handled", which is exactly how this test went green
    // while testing nothing.
    TEST_ASSERT_TRUE_MESSAGE(mc_malloc_failure_fired(),
                             "injected malloc failure never fired -- the test is not testing anything");
    TEST_ASSERT_FALSE(ok);
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedPath));
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedTmpPath));
    TEST_ASSERT_EQUAL_INT(0, g_fake_fs.rename_calls);
}

static void test_load_allocation_failure_reports_read_not_ok(void)
{
    auto keyed = make_keyed_store("SHOULDNT1");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    mc_arm_malloc_failure(1024);   // see the note in the save case above
    SettingsLoadResult r = settingsStoreLoad();

    TEST_ASSERT_TRUE_MESSAGE(mc_malloc_failure_fired(),
                             "injected malloc failure never fired -- the test is not testing anything");
    TEST_ASSERT_TRUE(r.file_found);
    TEST_ASSERT_FALSE(r.read_ok);
}

// ---------------------------------------------------------------------------
// flash_reset() (Fable verdict, docs/w3-settings-verdict.md, Finding 2):
// targeted removal of its own two files, NOT InternalFS.format(). format()
// would erase every file on the filesystem, including BLE bond pairings the
// Adafruit nRF52 core keeps on the same filesystem under BOND_DIR_PRPH
// (bonding.cpp, "/adafruit/bond_prph/") -- flash_reset() has no business
// touching those. Also: real FILE_O_WRITE seeks to END rather than
// truncating (see stubs/Adafruit_LittleFS.h), so the remove() ahead of the
// defaults rewrite is load-bearing -- drop it and the legacy blob comes back
// double length instead of an obvious failure.
// ---------------------------------------------------------------------------

static void test_flash_reset_preserves_bonds_and_writes_exact_length(void)
{
    const char *const kBondFile = "/adafruit/bond_prph/1";
    static const uint8_t bond_bytes[] = {0xDE, 0xAD, 0xBE, 0xEF};
    g_fake_fs.seed(kBondFile, bond_bytes, sizeof(bond_bytes));

    auto legacy = make_legacy_blob("RESET-001");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());

    auto keyed = make_keyed_store("RESET-001");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    flash_reset();

    // Unrelated file, entirely outside flash_reset()'s own two -- untouched.
    TEST_ASSERT_TRUE(g_fake_fs.exists(kBondFile));
    TEST_ASSERT_EQUAL_INT(0, g_fake_fs.format_calls);

    // The keyed store IS one of flash_reset()'s own two files -- gone.
    TEST_ASSERT_FALSE(g_fake_fs.exists(kKeyedPath));

    // Exactly sizeof(s_ble_settings_v1) (the v1 image flash_reset() now writes, Task 2), not double:
    // a missing remove() before the defaults rewrite would append onto the OLD legacy content instead
    // of replacing it. NOT sizeof(s_meshcom_settings) -- on this host's ABI the two coincidentally
    // differ (2000 vs. 2008 bytes; see test_wrong_sized_legacy_blob_resets_to_defaults below for why
    // that coincidence is exactly the regression this cutover has to guard against), so asserting
    // against the live struct's size here would not even catch a real bug.
    const auto *after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(after);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)sizeof(s_ble_settings_v1), (uint32_t)after->size());
}

// ---------------------------------------------------------------------------
// --cleanflash = full factory state (flash_factory_wipe(), called by nrf52setup()).
// The block list and the store-node settings live in their own modules, which this env does not
// build: the two below record what the wipe asks of them.
// ---------------------------------------------------------------------------
void flash_factory_wipe(void);
#include <utility/bonding.h>   // g_settings_at_bond_clear

static int g_blocklist_clears = 0;
// power cut: the request flag must still be stored while the other stores are being removed
static bool g_flag_at_blocklist = false;
void blockListClear()
{
    g_blocklist_clears++;
    g_flag_at_blocklist = g_fake_fs.exists(kKeyedPath);
}

static enum MsgStoreMode g_ms_mode;
static uint8_t g_ms_slots;
static uint16_t g_ms_hold;
static std::string g_ms_list;
static bool g_ms_notice;
static int g_ms_saves = 0;
void msgstoreConfigure(enum MsgStoreMode mode, uint8_t slots, uint16_t hold_hours)
{
    g_ms_mode = mode;
    g_ms_slots = slots;
    g_ms_hold = hold_hours;
}
void msgstoreSetList(const char *csv) { g_ms_list = csv; }
void msgstoreSetNotice(bool on) { g_ms_notice = on; }
void msgstoreSettingsSave(void) { g_ms_saves++; }

static std::string encoded_settings()
{
    auto v = make_keyed_store(meshcom_settings);
    return std::string(v.begin(), v.end());
}

static void reboot_node()
{
    meshcom_settings = s_meshcom_settings();
    init_flash_done = false;
    init_flash();
}

static const char *const kBondPrph = "/adafruit/bond_prph/1";
static const char *const kBondCntr = "/adafruit/bond_cntr/1";

static void test_cleanflash_wipes_to_factory_state_and_keeps_counters(void)
{
    init_flash();   // a fresh node, the reference
    const std::string fresh = encoded_settings();

    g_fake_fs.reset();
    s_meshcom_settings used;
    strncpy(used.node_call, "USED-1", sizeof(used.node_call) - 1);
    used.max_hop_text = 3;
    strncpy(used.node_passwd, "x", sizeof(used.node_passwd) - 1);
    strncpy(used.node_ssid, "net", sizeof(used.node_ssid) - 1);
    used.node_rm = 1;
    used.node_gwrf = 1;
    strncpy(used.node_gwrc, "USED-1", sizeof(used.node_gwrc) - 1);
    used.node_fwtday = 9000;
    used.node_cleanflash = 1;
    auto legacy = make_legacy_blob_from(used);
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    seed_legacy_blob_crc(legacy);
    auto keyed = make_keyed_store(used);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    g_fake_fs.seed(kCountersPath, "node_msgid=300\n", 15);
    g_fake_fs.seed("/rm_hwm.a", "7\n", 2);
    g_fake_fs.seed("/rm_snd.a", "9\n", 2);
    g_fake_fs.seed("/rm_nodes.a", "n", 1);
    g_fake_fs.seed(kBondPrph, "k", 1);
    g_fake_fs.seed(kBondCntr, "k", 1);
    reboot_node();
    TEST_ASSERT_EQUAL_STRING("USED-1", meshcom_settings.node_call);
    const int msgid_before = meshcom_settings.node_msgid;
    g_blocklist_clears = g_ms_saves = 0;

    flash_factory_wipe();
    save_settings();   // nrf52setup() does this after the wipe

    TEST_ASSERT_EQUAL_STRING(fresh.c_str(), encoded_settings().c_str());
    TEST_ASSERT_EQUAL_INT(1, g_blocklist_clears);
    TEST_ASSERT_TRUE_MESSAGE(g_flag_at_blocklist, "settings removed before the block list");
    TEST_ASSERT_TRUE_MESSAGE(g_settings_at_bond_clear, "settings removed before the bonds");
    TEST_ASSERT_EQUAL_INT(1, g_ms_saves);
    TEST_ASSERT_EQUAL_INT(MSGSTORE_OFF, g_ms_mode);
    TEST_ASSERT_EQUAL_INT(MSGSTORE_SLOTS_DEFAULT, g_ms_slots);
    TEST_ASSERT_EQUAL_INT(MSGSTORE_HOLD_DEFAULT_H, g_ms_hold);
    TEST_ASSERT_EQUAL_STRING("", g_ms_list.c_str());
    TEST_ASSERT_TRUE(g_ms_notice);
    TEST_ASSERT_FALSE(g_fake_fs.exists(kBondPrph));
    TEST_ASSERT_FALSE(g_fake_fs.exists(kBondCntr));
    TEST_ASSERT_FALSE(g_fake_fs.exists("/rm_nodes.a"));
    TEST_ASSERT_TRUE(g_fake_fs.exists("/rm_hwm.a"));
    TEST_ASSERT_TRUE(g_fake_fs.exists("/rm_snd.a"));
    TEST_ASSERT_TRUE_MESSAGE(meshcom_settings.node_msgid >= msgid_before, "message id counter rewound");
    TEST_ASSERT_EQUAL_INT(0, g_fake_fs.format_calls);

    reboot_node();   // the wiped state is what is stored
    TEST_ASSERT_EQUAL_STRING(fresh.c_str(), encoded_settings().c_str());
    TEST_ASSERT_TRUE(meshcom_settings.node_msgid >= msgid_before);
}

// Files of older firmware and the watchdog switch go, the counters stay, and the settings go last (power cut).
static void test_cleanflash_removes_stray_files(void)
{
    s_meshcom_settings used;
    strncpy(used.node_call, "USED-1", sizeof(used.node_call) - 1);
    auto keyed = make_keyed_store(used);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    reboot_node();
    for (const char *p : {"/rm_hwm.txt", "/rm_hwm.txt.tmp", "/zzz", "/counters.txt.tmp"})
        g_fake_fs.seed(p, "1", 1);
    for (const char *p : {"/rm_hwm.a", "/rm_hwm.b", "/rm_snd.a", "/rm_snd.b", "/wdt.a", "/wdt.b"})
        g_fake_fs.seed(p, "5\n", 2);
    TEST_ASSERT_TRUE(wdtStoreOn(true));

    flash_factory_wipe();

    for (const char *p : {"/rm_hwm.txt", "/rm_hwm.txt.tmp", "/zzz", "/counters.txt.tmp", "/wdt.on"})
        TEST_ASSERT_FALSE_MESSAGE(g_fake_fs.exists(p), p);
    for (const char *p : {"/rm_hwm.a", "/rm_hwm.b", "/rm_snd.a", "/rm_snd.b", "/wdt.a", "/wdt.b", kCountersPath})
        TEST_ASSERT_TRUE_MESSAGE(g_fake_fs.exists(p), p);
    TEST_ASSERT_EQUAL_INT(0, g_fake_fs.format_calls);
    TEST_ASSERT_EQUAL_STRING("RESET to factory values", g_cfgLoadText);
}

static void test_watchdog_switch_is_off_until_stored(void)
{
    init_flash();
    TEST_ASSERT_FALSE(wdtStoredOn());
    TEST_ASSERT_TRUE(wdtStoreOn(false));
    TEST_ASSERT_TRUE(wdtStoreOn(true));
    TEST_ASSERT_TRUE(wdtStoreOn(true));
    TEST_ASSERT_TRUE(wdtStoredOn());
    TEST_ASSERT_TRUE(wdtStoreOn(false));
    TEST_ASSERT_FALSE(wdtStoredOn());

    TEST_ASSERT_EQUAL_UINT32(0, wdtCountLoad());
    TEST_ASSERT_TRUE(wdtCountSave(1));
    TEST_ASSERT_TRUE(wdtCountSave(2));
    TEST_ASSERT_EQUAL_UINT32(2, wdtCountLoad());
}

static void test_failed_save_is_reported_until_the_next_good_one(void)
{
    init_flash();
    meshcom_settings.node_country = 5;
    g_fake_fs.force_rename_fail = 2;
    TEST_ASSERT_FALSE(save_settings());
    TEST_ASSERT_EQUAL_UINT16(1, g_cfgSaveFails);
    TEST_ASSERT_TRUE(g_refused.find("NOT SAVED") != std::string::npos);
    TEST_ASSERT_TRUE(save_settings());
    TEST_ASSERT_EQUAL_UINT16(0, g_cfgSaveFails);
}

static void test_load_text_names_version_and_fields(void)
{
    s_meshcom_settings used;
    strncpy(used.node_call, "USED-1", sizeof(used.node_call) - 1);
    strncpy(used.node_fwversion, "4.41a", sizeof(used.node_fwversion) - 1);
    auto keyed = make_keyed_store(used);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    init_flash();
    TEST_ASSERT_EQUAL_STRING_LEN("kept from 4.41a: ", g_cfgLoadText, 17);
    TEST_ASSERT_TRUE(strstr(g_cfgLoadText, " fields, 0 not readable") != nullptr);

    // the settings file is gone, the blob is the unchanged copy from the migration: not "kept"
    g_fake_fs.reset();
    g_cfgLoadText[0] = '\0';
    strncpy(used.node_fwversion, "4.35v", sizeof(used.node_fwversion) - 1);
    auto blob = make_legacy_blob_from(used);
    g_fake_fs.seed(kLegacyPath, blob.data(), blob.size());
    seed_legacy_blob_crc(blob);
    init_flash_done = false;
    init_flash();
    TEST_ASSERT_EQUAL_STRING("OLD COPY from 4.35v, newer changes lost", g_cfgLoadText);

    // the same blob without that mark: written by the old firmware, the normal update
    g_fake_fs.reset();
    g_cfgLoadText[0] = '\0';
    g_fake_fs.seed(kLegacyPath, blob.data(), blob.size());
    init_flash_done = false;
    init_flash();
    TEST_ASSERT_EQUAL_STRING("kept from 4.35v, converted", g_cfgLoadText);

    // old layout of 1824 bytes (4.35p before 2026-07-24): reset
    g_fake_fs.reset();
    g_cfgLoadText[0] = '\0';
    std::vector<uint8_t> old(1824, 0);
    old[0] = 0xAA;
    old[1] = MESHCOM_DATA_MARKER;
    g_fake_fs.seed(kLegacyPath, old.data(), old.size());
    init_flash_done = false;
    init_flash();
    TEST_ASSERT_EQUAL_STRING("RESET to factory values", g_cfgLoadText);
}

static void test_cleanflash_on_empty_filesystem_does_not_format(void)
{
    flash_factory_wipe();
    TEST_ASSERT_EQUAL_INT(0, g_fake_fs.format_calls);
    TEST_ASSERT_TRUE(g_fake_fs.exists(kLegacyPath));
}

// A boot right after flash_reset() (power cut during a wipe) finds the defaults blob it wrote itself:
// the counters file is newer than that blob and must survive.
static void test_boot_after_flash_reset_keeps_msgid_counter(void)
{
    g_fake_fs.seed(kCountersPath, "node_msgid=300\n", 15);
    flash_reset();
    init_flash();
    TEST_ASSERT_EQUAL_INT32(msgIdAfterLoad(300), meshcom_settings.node_msgid);

    // the same with the cut between the blob and its CRC file
    g_fake_fs.seed(kCountersPath, "node_msgid=300\n", 15);
    flash_reset();
    g_fake_fs.files.erase(kLegacyCrcPath);
    init_flash();
    TEST_ASSERT_EQUAL_INT32(msgIdAfterLoad(300), meshcom_settings.node_msgid);
}

// ---------------------------------------------------------------------------
// max_hop_text's 0 sentinel ("nothing stored yet", maxhop.h) must survive a
// real save/load round trip, mirroring test_node_power_sentinel_survives_
// round_trip above. CFG_ESC(0) on its config_json.h row (settings_schema.cpp)
// is what makes this pass: without it, decode()'s has_range clamp would
// raise a stored 0 up to MAXHOP_TEXT_MIN (1) before sanitize_max_hop_text()
// ever saw it, and 1 is a legal value there, so it would stick -- pinning
// the node to one text hop instead of falling back to MAXHOP_TEXT_FALLBACK
// (4). The poison value below (3) is a real in-range value distinct from
// both the sentinel (0) and the wrongful clamp target (1), so a pass here
// cannot be a coincidence of "value happened to already be right".
// ---------------------------------------------------------------------------

static void test_max_hop_text_sentinel_survives_round_trip(void)
{
    meshcom_settings.max_hop_text = 0; // "nothing stored yet"
    strncpy(meshcom_settings.node_call, "HOP-TEST1", sizeof(meshcom_settings.node_call) - 1);

    TEST_ASSERT_TRUE(settingsStoreSave());

    meshcom_settings = s_meshcom_settings();
    meshcom_settings.max_hop_text = 3; // poison, see comment above

    SettingsLoadResult r = settingsStoreLoad();
    TEST_ASSERT_TRUE(r.file_found);
    TEST_ASSERT_TRUE(r.read_ok);
    TEST_ASSERT_EQUAL_INT32(0, meshcom_settings.max_hop_text);
}

// ---------------------------------------------------------------------------
// node_msgid persistence (D1-04 W3 step 4, operator decision 2026-09-13):
// node_msgid was dropped from settings_schema.h entirely and given its own
// file instead (src/counters_store.h), so a settings restore/rewrite/BLE
// write can never rewind it. Replaces the two settings-store-based msgid/
// ackid tests this suite had before that decision (node_ackid itself was
// dropped from s_meshcom_settings in the same wave -- loaded, saved, never
// read -- so there is nothing left to test a round trip of).
// ---------------------------------------------------------------------------

static void test_node_msgid_persists_via_counters_file(void)
{
    meshcom_settings.node_msgid = 321;

    TEST_ASSERT_TRUE(countersSave());

    const std::vector<uint8_t> *bytes = g_fake_fs.peek(kCountersPath);
    TEST_ASSERT_NOT_NULL(bytes);

    // Decoded through a local one-row descriptor rather than countersLoad(): that function's own
    // contract is to ALWAYS advance the value it reads (msgIdAfterLoad()), so it cannot itself prove
    // "what was written is what comes back" -- only what the file's bytes actually say, which is what
    // this checks. Same shape as nrf52_flash.cpp's own (unexported) descriptor for this file.
    const settings_store::FieldDescriptor counters_fields[] = {
        {"node_msgid", settings_store::FieldType::I32, offsetof(s_meshcom_settings, node_msgid), 0, false, 0.0,
         0.0},
    };
    s_meshcom_settings decoded{};
    decoded.node_msgid = -1; // poison: distinct from both the struct default (0) and the value under test (321)
    settings_store::DecodeStats st =
        settings_store::decode(counters_fields, 1, &decoded, (const char *)bytes->data(), bytes->size());
    TEST_ASSERT_EQUAL_UINT32(1, (unsigned)st.fields_set);
    TEST_ASSERT_EQUAL_INT32(321, decoded.node_msgid);
}

// ---------------------------------------------------------------------------
// The message-id high-water mark on the REAL load path (msgid_counter.h),
// now through countersLoad()'s own file rather than the settings store. The
// unit test for the policy itself lives in test_msgid_counter; what is
// asserted here is the half that policy cannot do for itself -- that
// init_flash() actually advances the counter past the block the previous run
// may have used, that the advanced value REACHES FLASH before the first
// frame can go out, and that it reaches the COUNTERS file specifically, not
// the settings store (which no longer has a row for node_msgid at all).
// ---------------------------------------------------------------------------

static void test_load_advances_the_msgid_block_via_counters_file(void)
{
    s_meshcom_settings stored;
    strncpy(stored.node_call, "MSGID-HWM", sizeof(stored.node_call) - 1);
    stored.node_msgid = 200;
    // Everything else deliberately VALID, so sanitize_loaded_settings() finds nothing to correct --
    // keeps this test's signal isolated to the counters file, not a settings-store side effect.
    stored.node_power = 22;
    stored.node_freq = 433175000.0f;
    stored.node_bw = 1;
    stored.node_sf = 11;
    stored.node_cr = 2;
    stored.node_country = 1;
    stored.max_hop_text = 4;
    auto legacy = make_legacy_blob_from(stored);
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // No keyed store, no counters file -- the legacy path is the only one reachable regardless of the
    // Task 7 CRC gate, so this test does not need to seed a CRC record.

    init_flash();

    TEST_ASSERT_EQUAL_INT32(200 + kMsgIdPersistStep, meshcom_settings.node_msgid);

    // The counters file says so too, so a crash before the next persist point cannot hand out that
    // block a second time.
    const std::vector<uint8_t> *counters_bytes = g_fake_fs.peek(kCountersPath);
    TEST_ASSERT_NOT_NULL(counters_bytes);
    std::string counters_text(counters_bytes->begin(), counters_bytes->end());
    char expect_line[32];
    snprintf(expect_line, sizeof(expect_line), "node_msgid=%d", 200 + kMsgIdPersistStep);
    TEST_ASSERT_NOT_NULL(strstr(counters_text.c_str(), expect_line));

    // ... and the SETTINGS file was not rewritten for it: node_msgid has no schema row any more
    // (settings_schema.h), so a settings-store record that somehow still carried it would mean the
    // counters write-back leaked into the wrong file.
    const std::vector<uint8_t> *keyed_bytes = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(keyed_bytes);
    std::string keyed_text(keyed_bytes->begin(), keyed_bytes->end());
    TEST_ASSERT_NULL(strstr(keyed_text.c_str(), "node_msgid="));
}

// ---------------------------------------------------------------------------
// countersLoad() contract (src/counters_store.h): if the counters file is
// absent (a node upgrading onto this firmware for the first time), the
// counter must fall back to whatever init_flash()'s settings load already
// left in meshcom_settings.node_msgid -- for the legacy v1 blob path, that is
// a REAL value (the frozen layout still carries node_msgid at its own
// offset), not the struct default.
// ---------------------------------------------------------------------------

static void test_counters_file_absent_keeps_legacy_msgid(void)
{
    s_meshcom_settings stored;
    strncpy(stored.node_call, "MSGID-ABS", sizeof(stored.node_call) - 1);
    stored.node_msgid = 417;
    stored.node_power = 22;
    stored.node_freq = 433175000.0f;
    stored.node_bw = 1;
    stored.node_sf = 11;
    stored.node_cr = 2;
    stored.node_country = 1;
    stored.max_hop_text = 4;
    auto legacy = make_legacy_blob_from(stored);
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // No keyed store, no counters file.

    init_flash();

    TEST_ASSERT_EQUAL_INT32(msgIdAfterLoad(417), meshcom_settings.node_msgid);

    const std::vector<uint8_t> *counters_bytes = g_fake_fs.peek(kCountersPath);
    TEST_ASSERT_NOT_NULL(counters_bytes);
    std::string counters_text(counters_bytes->begin(), counters_bytes->end());
    char expect_line[32];
    snprintf(expect_line, sizeof(expect_line), "node_msgid=%d", msgIdAfterLoad(417));
    TEST_ASSERT_NOT_NULL(strstr(counters_text.c_str(), expect_line));
}

// ---------------------------------------------------------------------------
// Task 1: the legacy blob is read through the FROZEN v1 layout
// (s_ble_settings_v1), not the live s_meshcom_settings struct -- member
// order differs between the two (meshcom_settings.h's own file banner: "the
// member order below is free to change" vs. ble_settings_v1.h's frozen
// order). Picks members whose relative order/offset actually differs
// between the two layouts, so a regression that went back to reading the
// blob directly into meshcom_settings would scramble them, not merely widen
// or narrow a field.
// ---------------------------------------------------------------------------

static void test_legacy_blob_reads_through_frozen_v1_layout(void)
{
    s_meshcom_settings stored;
    strncpy(stored.node_call, "V1LAYOUT1", sizeof(stored.node_call) - 1);
    stored.node_owgpio = 77;
    stored.node_mcp17out = 111;
    stored.node_mcp17in = 222;
    stored.node_msgid = 555;
    stored.node_wifi_power = 13;   // WIFI-TXP-01: must be a valid dBm value (2..20), the load path migrates anything else
    stored.node_specstart = 440.5f;
    auto legacy = make_legacy_blob_from(stored);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)sizeof(s_ble_settings_v1), (uint32_t)legacy.size());
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // No keyed store -- the legacy path is the only one reachable.

    Serial.clear();
    init_flash();

    TEST_ASSERT_EQUAL_STRING("V1LAYOUT1", meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_INT32(77, meshcom_settings.node_owgpio);
    TEST_ASSERT_EQUAL_INT32(111, meshcom_settings.node_mcp17out);
    TEST_ASSERT_EQUAL_INT32(222, meshcom_settings.node_mcp17in);
    TEST_ASSERT_EQUAL_INT32(555, meshcom_settings.node_msgid - kMsgIdPersistStep); // countersLoad() advances it
    TEST_ASSERT_EQUAL_INT32(13, meshcom_settings.node_wifi_power);
    // W4 production lock: the legacy blob's specstart 440.5 is outside the locked 432..434 window and loads as 432.0.
    TEST_ASSERT_EQUAL_FLOAT(432.0f, meshcom_settings.node_specstart);

    const std::string &log = Serial.captured();
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.load store=migrated"));

    // Mutation check (recorded in the wave report, not executed here): reading the very same bytes
    // directly into meshcom_settings instead of through s_ble_settings_v1 -- i.e. reverting Task 1 --
    // makes every assertion above fail or read a scrambled value, because node_owgpio/node_mcp17out/
    // node_mcp17in/node_wifi_power/node_specstart sit at different offsets (and in a different
    // relative order) in the two layouts. Confirmed by hand against the pre-Task-1 code path and
    // restored; see the wave report for the exact failure output.
}

// ---------------------------------------------------------------------------
// Task 2: flash_reset() writes a v1-sized defaults blob, not a
// sizeof(s_meshcom_settings)-sized one -- the two happen to differ on this
// host's ABI (2000 vs. 2008 bytes), which is exactly the silent-drift
// failure mode Task 1's read-through-v1 cutover exists to close off from the
// WRITE side too: a defaults blob official firmware could not read back.
// ---------------------------------------------------------------------------

static void test_flash_reset_writes_v1_sized_defaults(void)
{
    auto legacy = make_legacy_blob("PRE-RESET");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());

    flash_reset();

    const auto *after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(after);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)sizeof(s_ble_settings_v1), (uint32_t)after->size());

    // Markers must validate through the same frozen-layout accessor init_flash() itself uses --
    // proves the bytes are a real v1 image, not merely the right length by coincidence.
    s_ble_settings_v1 img{};
    memcpy(&img, after->data(), sizeof(img));
    TEST_ASSERT_TRUE(bleSettingsV1MarkersOk(img));
}

// ---------------------------------------------------------------------------
// A blob whose size equals sizeof(s_meshcom_settings) but not
// sizeof(s_ble_settings_v1) must still reset to defaults -- on this host's
// ABI sizeof(s_meshcom_settings) is coincidentally 2000, the SAME number the
// pre-D1-04 code compared against as a LITERAL; that literal would have
// silently accepted a live-struct-sized blob under the OLD check, exactly
// the regression this cutover (Task 1: compare against sizeof(s_ble_settings_v1),
// never a literal) has to guard against.
// ---------------------------------------------------------------------------

static void test_wrong_sized_legacy_blob_resets_to_defaults(void)
{
    TEST_ASSERT_NOT_EQUAL(sizeof(s_meshcom_settings), sizeof(s_ble_settings_v1));

    std::vector<uint8_t> blob(sizeof(s_meshcom_settings), 0xAB);
    // Valid v1 markers at the front, so only the SIZE check can catch this -- not a marker mismatch.
    blob[0] = 0xAA;
    blob[1] = MESHCOM_DATA_MARKER; // == BLE_SETTINGS_V1_MARK_2, same offset in both layouts
    g_fake_fs.seed(kLegacyPath, blob.data(), blob.size());

    init_flash();

    s_meshcom_settings defaults;
    TEST_ASSERT_EQUAL_STRING(defaults.node_call, meshcom_settings.node_call);
    TEST_ASSERT_EQUAL_UINT8(MESHCOM_DATA_MARKER, meshcom_settings.valid_mark_2);
}

// ---------------------------------------------------------------------------
// Task 7 (addendum): the keyed store's fast path must not win over a legacy
// blob that changed since the last time this firmware recorded its CRC --
// the scenario is a node downgraded to official firmware (which only ever
// writes the raw v1 blob), reconfigured there, then upgraded back: without
// this gate the keyed store's now-stale configuration would silently win.
// ---------------------------------------------------------------------------

static void test_rewritten_legacy_blob_beats_stale_keyed_store(void)
{
    auto keyed = make_keyed_store("OLD");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    auto legacy = make_legacy_blob("NEW");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    // No CRC file -- "never recorded" must be treated exactly like "recorded but different".

    Serial.clear();
    init_flash();

    TEST_ASSERT_EQUAL_STRING("NEW", meshcom_settings.node_call);

    const std::string &log = Serial.captured();
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.load store=rewritten"));
    TEST_ASSERT_NOT_NULL(strstr(log.c_str(), "flash.load store=migrated"));

    // The keyed store was rewritten with the blob's content, and a fresh CRC record now exists.
    const auto *keyed_after = g_fake_fs.peek(kKeyedPath);
    TEST_ASSERT_NOT_NULL(keyed_after);
    std::string keyed_text(keyed_after->begin(), keyed_after->end());
    TEST_ASSERT_NOT_NULL(strstr(keyed_text.c_str(), "node_call=NEW"));
    TEST_ASSERT_TRUE(g_fake_fs.exists(kLegacyCrcPath));
}

// The other half: an UNCHANGED legacy blob (its CRC matches what was
// recorded) must let the keyed store win and must leave the blob untouched
// -- the ordinary boot, proven the same way
// test_keyed_fast_path_wins_and_leaves_legacy_untouched already does, but
// named and grouped with its Task 7 counterpart above for the wave report.

// A blob rewritten by official firmware carries the counter that firmware advanced; a counters file
// left behind by an earlier run of THIS firmware is older than that and must not win (W3c advisor
// finding 2). blob 700, counters file 300, no CRC record -> the counter continues from 700.
static void test_rewritten_legacy_blob_counter_beats_stale_counters_file(void)
{
    s_meshcom_settings stored;
    strncpy(stored.node_call, "CNT-BLOB", sizeof(stored.node_call) - 1);
    stored.node_msgid = 700;
    stored.node_power = 22;
    stored.node_freq = 433175000.0f;
    stored.node_bw = 1;
    stored.node_sf = 11;
    stored.node_cr = 2;
    stored.node_country = 1;
    stored.max_hop_text = 4;
    auto legacy = make_legacy_blob_from(stored);
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    const char stale_counters[] = "node_msgid=300\n";
    g_fake_fs.seed(kCountersPath, (const uint8_t *)stale_counters, sizeof(stale_counters) - 1);

    init_flash();

    TEST_ASSERT_EQUAL_INT32(msgIdAfterLoad(700), meshcom_settings.node_msgid);
    const std::vector<uint8_t> *counters_bytes = g_fake_fs.peek(kCountersPath);
    TEST_ASSERT_NOT_NULL(counters_bytes);
    std::string counters_text(counters_bytes->begin(), counters_bytes->end());
    char expect_line[32];
    snprintf(expect_line, sizeof(expect_line), "node_msgid=%d", msgIdAfterLoad(700));
    TEST_ASSERT_NOT_NULL(strstr(counters_text.c_str(), expect_line));
}

static void test_unchanged_legacy_blob_does_not_override_keyed_store(void)
{
    auto legacy = make_legacy_blob("LEGACY-C1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    seed_legacy_blob_crc(legacy);

    auto keyed = make_keyed_store("KEYED-C2");
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());

    Serial.clear();
    init_flash();

    TEST_ASSERT_EQUAL_STRING("KEYED-C2", meshcom_settings.node_call);

    const std::string &log = Serial.captured();
    TEST_ASSERT_NULL(strstr(log.c_str(), "flash.load store=rewritten"));

    // The blob itself is byte-for-byte untouched.
    const auto *legacy_after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(legacy_after);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)legacy.size(), (uint32_t)legacy_after->size());
    TEST_ASSERT_EQUAL_MEMORY(legacy.data(), legacy_after->data(), legacy.size());
}

// ---------------------------------------------------------------------------
// encode() overflow -- NOT COVERED, reported rather than faked.
//
// settingsStoreSave()'s overflow branch (encode() returning -1) can only be
// reached by content whose real encoded size exceeds kSettingsBufferCap
// (4096 B, settings_store_nrf52.cpp). That constant is a private, non-exported
// value inside an anonymous namespace -- there is no seam to shrink it from a
// test, so the only way to reach the branch is through genuinely oversized
// field content. Measured empirically while writing this suite: filling every
// CFG_STR field the real schema persists to its declared capacity with
// backslashes (the one byte encode() always expands to two, i.e. the actual
// worst case, not merely a long string) encodes to 3396 B -- comfortably
// under the 4096 B cap, and there is no field left to add content to (every
// other struct member is numeric, fixed-width, or not part of the persisted
// schema at all: settings_schema.h's own "nicht im Flash" fields). The
// buffer's ~700 B of headroom over that measured worst case (on top of the
// ~1.4x margin already recorded in
// docs/archive/opt07-nrf52-settings-store-sizing-20260912.md) is exactly why: this
// branch is deliberately unreachable through any value the current schema
// can legally hold. Exercising it would need either a mock encode() (which
// would stop testing the real save path) or shrinking the real
// kSettingsBufferCap (product-code change, out of scope for a test suite) --
// so it is reported here rather than weakened into a synthetic pass.
// ---------------------------------------------------------------------------
// Network-mode default (node_hamnet_only, gw-servers-unification section 4): 2 = auto ONLY for a
// node with no stored settings (fresh flash / wipe); an installed node keeps what it stored.
// ---------------------------------------------------------------------------

static void test_net_mode_default_is_auto_on_fresh_flash(void)
{
    init_flash(); // no legacy blob, no keyed store: flash_reset() writes the defaults
    TEST_ASSERT_EQUAL_INT(2, meshcom_settings.node_hamnet_only);
}

static void test_net_mode_default_is_auto_after_flash_reset(void)
{
    auto legacy = make_legacy_blob("PRE-RESET");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    flash_reset();
    const auto *after = g_fake_fs.peek(kLegacyPath);
    TEST_ASSERT_NOT_NULL(after);
    s_ble_settings_v1 img{};
    memcpy(&img, after->data(), sizeof(img));
    TEST_ASSERT_EQUAL_INT(2, img.node_hamnet_only);
}

static void test_net_mode_existing_legacy_blob_keeps_its_value(void)
{
    for (int v : {0, 1, 3})
    {
        g_fake_fs.reset();
        meshcom_settings = s_meshcom_settings();
        init_flash_done = false;
        s_meshcom_settings s;
        strncpy(s.node_call, "KEEP-1", sizeof(s.node_call) - 1);
        s.node_hamnet_only = v;
        auto legacy = make_legacy_blob_from(s);
        g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
        init_flash();
        TEST_ASSERT_EQUAL_INT(v, meshcom_settings.node_hamnet_only);
    }
}

static void test_net_mode_existing_keyed_store_keeps_its_value(void)
{
    for (int v : {0, 1, 3})
    {
        g_fake_fs.reset();
        meshcom_settings = s_meshcom_settings();
        init_flash_done = false;
        auto legacy = make_legacy_blob("KEEP-2");
        g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
        seed_legacy_blob_crc(legacy);
        s_meshcom_settings s;
        strncpy(s.node_call, "KEEP-2", sizeof(s.node_call) - 1);
        s.node_hamnet_only = v;
        auto keyed = make_keyed_store(s);
        g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
        init_flash();
        TEST_ASSERT_EQUAL_INT(v, meshcom_settings.node_hamnet_only);
    }
}

// ALT-QNH wave 6: node_alt 0 of an older firmware ("unset") becomes ALT_UNSET once. The marker is its own file
// (/alt_mig), not a settings row: the s_meshcom_settings layout and FLASH_STRUCT_VERSION stay untouched.
static const char *const kAltMigPath = "/alt_mig";

static void boot_keyed_with_alt(int alt, bool marker)
{
    g_fake_fs.reset();
    meshcom_settings = s_meshcom_settings();
    init_flash_done = false;
    auto legacy = make_legacy_blob("ALT-1");
    g_fake_fs.seed(kLegacyPath, legacy.data(), legacy.size());
    seed_legacy_blob_crc(legacy);
    s_meshcom_settings s;
    strncpy(s.node_call, "ALT-1", sizeof(s.node_call) - 1);
    s.node_alt = alt;
    auto keyed = make_keyed_store(s);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    if (marker)
        g_fake_fs.seed(kAltMigPath, "1\n", 2);
    init_flash();
}

static void test_alt_legacy_zero_becomes_unset_once_and_is_persisted(void)
{
    boot_keyed_with_alt(0, false);
    TEST_ASSERT_EQUAL_INT(-1, meshcom_settings.node_alt);
    TEST_ASSERT_NOT_NULL(g_fake_fs.peek(kAltMigPath));

    // the next boot reads the persisted -1 back
    meshcom_settings = s_meshcom_settings();
    init_flash_done = false;
    init_flash();
    TEST_ASSERT_EQUAL_INT(-1, meshcom_settings.node_alt);
}

static void test_alt_zero_with_marker_is_a_real_altitude(void)
{
    boot_keyed_with_alt(0, true);
    TEST_ASSERT_EQUAL_INT(0, meshcom_settings.node_alt);
}

static void test_alt_known_value_keeps_and_sets_marker(void)
{
    boot_keyed_with_alt(612, false);
    TEST_ASSERT_EQUAL_INT(612, meshcom_settings.node_alt);
    TEST_ASSERT_NOT_NULL(g_fake_fs.peek(kAltMigPath));
}

static void test_flash_reset_drops_the_alt_marker(void)
{
    boot_keyed_with_alt(612, false);
    TEST_ASSERT_NOT_NULL(g_fake_fs.peek(kAltMigPath));
    flash_reset();
    TEST_ASSERT_NULL(g_fake_fs.peek(kAltMigPath));
}

// ---------------------------------------------------------------------------

// BLE-SET-01: the nRF52 settings characteristic 0xF0A1 was dead on air (setFixedLen(2001) is
// above the 510-byte attribute limit, so begin() never registered it). The path is removed;
// this source scrape keeps it from coming back unnoticed.
static std::string read_repo_source(const char *rel)
{
    return repo_slurp(rel);
}

static void test_ble_set_01_dead_settings_characteristic_is_gone(void)
{
    const std::string src = read_repo_source("src/nrf52/nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("0xF0A1") == std::string::npos, "UUID 0xF0A1 is back in nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("setFixedLen(") == std::string::npos, "setFixedLen() is back in nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("g_lora_data") == std::string::npos, "g_lora_data is back in nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("settings_rx_callback(uint16_t") == std::string::npos, "settings_rx_callback() is back in nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("applyPendingBleSettings") == std::string::npos, "applyPendingBleSettings is back in nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_source("src/nrf52/WisBlock-API.h").find("applyPendingBleSettings") == std::string::npos,
                             "applyPendingBleSettings is declared again in WisBlock-API.h");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_source("src/nrf52/WisBlock-API.h").find("g_lora_data") == std::string::npos,
                             "g_lora_data is declared again in WisBlock-API.h");
}

// ---------------------------------------------------------------------------
// SEC-DUMP-01 (#1291): --dumpsettings must not print secrets.
// ---------------------------------------------------------------------------
static void set_str(char *dst, size_t cap, const char *v)
{
    memset(dst, 0, cap);
    strncpy(dst, v, cap - 1);
}

static std::string dump_state(const s_meshcom_settings &state, size_t *file_size = nullptr)
{
    auto keyed = make_keyed_store(state);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    if (file_size)
        *file_size = keyed.size();
    Serial.clear();
    settingsStoreDump();
    return Serial.captured();
}

static void test_dump_masks_the_five_secrets(void)
{
    s_meshcom_settings s;
    snprintf(s.node_passwd, sizeof(s.node_passwd), "%-14.14s", "pw-console-91");
    set_str(s.node_webpwd, sizeof(s.node_webpwd), "pw-web-7712");
    set_str(s.node_pwd, sizeof(s.node_pwd), "wlan-psk-4471");
    set_str(s.node_opwd, sizeof(s.node_opwd), "srv-pw-3308");
    s.bt_code = 731942;

    const std::string out = dump_state(s);
    TEST_ASSERT_TRUE_MESSAGE(out.find("pw-console-91") == std::string::npos, "node_passwd in clear");
    TEST_ASSERT_TRUE_MESSAGE(out.find("pw-web-7712") == std::string::npos, "node_webpwd in clear");
    TEST_ASSERT_TRUE_MESSAGE(out.find("wlan-psk-4471") == std::string::npos, "node_lpwd in clear");
    TEST_ASSERT_TRUE_MESSAGE(out.find("srv-pw-3308") == std::string::npos, "node_pwd in clear");
    TEST_ASSERT_TRUE_MESSAGE(out.find("731942") == std::string::npos, "bt_code in clear");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_passwd=***\n") != std::string::npos, "node_passwd=*** missing");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_webpwd=***\n") != std::string::npos, "node_webpwd=*** missing");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_lpwd=***\n") != std::string::npos, "node_lpwd=*** missing");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_pwd=***\n") != std::string::npos, "node_pwd=*** missing");
    TEST_ASSERT_TRUE_MESSAGE(out.find("bt_code=***\n") != std::string::npos, "bt_code=*** missing");
}

static void test_dump_keeps_unset_and_non_secret_lines(void)
{
    s_meshcom_settings s;
    set_str(s.node_webpwd, sizeof(s.node_webpwd), "");
    set_str(s.node_call, sizeof(s.node_call), "DK5EN-90");
    set_str(s.node_eqns, sizeof(s.node_eqns), "0123456789012345678901234567890123456789012345678");
    s.bt_code = 0;

    size_t n = 0;
    const std::string out = dump_state(s, &n);
    TEST_ASSERT_TRUE(out.find("node_webpwd=\n") != std::string::npos);
    TEST_ASSERT_TRUE(out.find("bt_code=0\n") != std::string::npos);
    TEST_ASSERT_TRUE(out.find("node_call=DK5EN-90\n") != std::string::npos);
    TEST_ASSERT_TRUE(out.find("node_eqns=0123456789012345678901234567890123456789012345678\n") != std::string::npos);
    char begin[64];
    snprintf(begin, sizeof(begin), "[SETST];dump;begin;bytes=%lu\n", (unsigned long)n);
    TEST_ASSERT_TRUE(out.find(begin) != std::string::npos);
    TEST_ASSERT_TRUE(out.find(";end;read_error=0\n") != std::string::npos);
}

static void test_dump_masks_across_chunk_boundaries(void)
{
    const size_t lens[] = {1, 13, 14, 63};
    for (size_t L : lens)
    {
        g_fake_fs.reset();
        s_meshcom_settings s;
        std::string secret(L, 'q');
        set_str(s.node_webpwd, sizeof(s.node_webpwd), secret.substr(0, 19).c_str());
        set_str(s.node_pwd, sizeof(s.node_pwd), secret.c_str());
        snprintf(s.node_passwd, sizeof(s.node_passwd), "%-14.14s", secret.c_str());
        const std::string out = dump_state(s);
        TEST_ASSERT_TRUE_MESSAGE(out.find("node_lpwd=***\n") != std::string::npos, "node_lpwd not masked");
        TEST_ASSERT_TRUE_MESSAGE(out.find("node_passwd=***\n") != std::string::npos, "node_passwd not masked");
        if (L >= 3)
            TEST_ASSERT_TRUE_MESSAGE(out.find("qqq") == std::string::npos, "secret leaked");
        else
            TEST_ASSERT_TRUE_MESSAGE(out.find("=q\n") == std::string::npos, "short secret leaked");
    }

    // One-shot short read on the first chunk.
    g_fake_fs.reset();
    s_meshcom_settings s;
    set_str(s.node_pwd, sizeof(s.node_pwd), "wlan-psk-4471");
    auto keyed = make_keyed_store(s);
    g_fake_fs.seed(kKeyedPath, keyed.data(), keyed.size());
    g_fake_fs.force_short_read = 7;
    Serial.clear();
    settingsStoreDump();
    TEST_ASSERT_TRUE_MESSAGE(Serial.captured().find("wlan-psk-4471") == std::string::npos, "leaked on short read");
    TEST_ASSERT_TRUE(Serial.captured().find("node_lpwd=***\n") != std::string::npos);
}

static void test_dump_secret_list_covers_schema_names(void)
{
    // Keys that look secret-ish by name but are not secrets.
    static const char *const allow[] = {"node_pwd_unused_placeholder"};
    const settings_store::FieldDescriptor *f = settings_schema::fields();
    for (size_t i = 0; i < settings_schema::fieldCount(); i++)
    {
        std::string k = f[i].key;
        bool looks = k.find("pwd") != std::string::npos || k.find("pas") != std::string::npos ||
                     k.find("code") != std::string::npos;
        bool allowed = false;
        for (const char *a : allow)
            allowed = allowed || k == a;
        if (looks && !allowed)
            TEST_ASSERT_TRUE_MESSAGE(settingsDumpKeyIsSecret(k.c_str(), k.size()), k.c_str());
    }
    // Every table key exists in the schema (node_aprsispas is ESP32-only).
    for (const char *key : kSettingsDumpSecretKeys)
    {
        bool found = false;
        for (size_t i = 0; i < settings_schema::fieldCount(); i++)
            found = found || strcmp(f[i].key, key) == 0;
        if (!found)
            TEST_ASSERT_EQUAL_STRING("node_aprsispas", key);
    }
}

static void test_dump_overlong_lines_mask_secret_and_keep_other(void)
{
    const std::string secret(300, 'S');
    const std::string other(300, 'o');
    std::string file = "node_call=DK5EN-90\nnode_lpwd=" + secret + "\nnode_eqns=" + other + "\nbt_code=0\n";
    g_fake_fs.seed(kKeyedPath, file.data(), file.size());
    Serial.clear();
    settingsStoreDump();
    const std::string out = Serial.captured();
    TEST_ASSERT_TRUE_MESSAGE(out.find("SSS") == std::string::npos, "over-long secret leaked");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_lpwd=***\n") != std::string::npos, "over-long secret not masked");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_eqns=" + other + "\n") != std::string::npos, "over-long non-secret damaged");
    TEST_ASSERT_TRUE_MESSAGE(out.find("node_call=DK5EN-90\nnode_lpwd=***\nnode_eqns=") != std::string::npos, "line order/framing");
    TEST_ASSERT_TRUE(out.find("bt_code=0\n") != std::string::npos);
}

// ---------------------------------------------------------------------------
// BLE-IOS-RAK-01: callsign as manufacturer data in the scan response. 7 = flags + 16 bit service UUID.
// ---------------------------------------------------------------------------
static void test_ble_adv_ident_bytes(void)
{
    uint8_t out[BLE_ADV_MAX - BLE_ADV_AD_HEAD];
    const uint8_t n = bleAdvIdent("MC-690d-DK5EN-90", 7, out);
    TEST_ASSERT_EQUAL_UINT8(18, n);
    TEST_ASSERT_EQUAL_MEMORY("MCMC-690d-DK5EN-90", out, 18);   // company id 17229 ("MC"), then the name, as on ESP32
}

static void test_ble_adv_ident_limits(void)
{
    uint8_t out[BLE_ADV_MAX - BLE_ADV_AD_HEAD];
    TEST_ASSERT_EQUAL_UINT8(24, bleAdvIdent("MC-690d-ABCDEFGHIJKL-9", 7, out));   // 22 characters: fills the packet
    TEST_ASSERT_EQUAL_UINT8(0, bleAdvIdent("MC-690d-ABCDEFGHIJKL-90", 7, out));   // 23: name would be cut
    TEST_ASSERT_EQUAL_UINT8(0, bleAdvIdent("", 7, out));
    TEST_ASSERT_EQUAL_UINT8(29, bleAdvIdent("123456789012345678901234567", 0, out));
    TEST_ASSERT_EQUAL_UINT8(0, bleAdvIdent("1234567890123456789012345678", 0, out));
}

static void test_ble_adv_ident_is_sent(void)
{
    const std::string src = repo_slurp("src/nrf52/nrf52_ble.cpp");
    const size_t call = src.find("bleAdvIdent(bleName, Bluefruit.Advertising.count(), ident)");
    TEST_ASSERT_TRUE(call != std::string::npos);
    const size_t send = src.find("Bluefruit.ScanResponse.addManufacturerData(ident, identLen);");
    TEST_ASSERT_TRUE(send != std::string::npos && send > call);
    TEST_ASSERT_TRUE(src.find("Bluefruit.Advertising.addName();") > send);   // count() is read before the name goes in
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_net_mode_default_is_auto_on_fresh_flash);
    RUN_TEST(test_net_mode_default_is_auto_after_flash_reset);
    RUN_TEST(test_net_mode_existing_legacy_blob_keeps_its_value);
    RUN_TEST(test_net_mode_existing_keyed_store_keeps_its_value);

    RUN_TEST(test_keyed_fast_path_wins_and_leaves_legacy_untouched);

    RUN_TEST(test_keyed_dht_substitution_is_written_back);
    RUN_TEST(test_keyed_beeper_rows_roundtrip_and_absent_keys_keep_defaults);
    RUN_TEST(test_keyed_wifi_power_legacy_60_migrated_and_written_back);
    RUN_TEST(test_sanity_gate_rejects_empty_store_file);
    RUN_TEST(test_sanity_gate_rejects_all_unknown_keys);
    RUN_TEST(test_sanity_gate_rejects_blank_node_call);

    RUN_TEST(test_legacy_migrates_into_keyed_store);

    RUN_TEST(test_retired_marker_resets_to_defaults);

    RUN_TEST(test_save_skip_if_unchanged_performs_no_second_write);
    RUN_TEST(test_save_atomicity_live_path_held_old_content_until_rename);
    RUN_TEST(test_write_failure_logs_save_fail_line);
    RUN_TEST(test_rename_failure_keeps_old_file_and_reports_the_filesystem);
    RUN_TEST(test_rename_failure_recovers_on_the_retry);
    RUN_TEST(test_rename_false_negative_is_accepted_when_the_file_landed);
    RUN_TEST(test_rename_failure_that_lost_the_content_still_fails);

    RUN_TEST(test_node_power_sentinel_survives_round_trip);

    RUN_TEST(test_save_allocation_failure_leaves_everything_untouched);
    RUN_TEST(test_load_allocation_failure_reports_read_not_ok);

    RUN_TEST(test_flash_reset_preserves_bonds_and_writes_exact_length);
    RUN_TEST(test_flash_reset_writes_v1_sized_defaults);
    RUN_TEST(test_max_hop_text_sentinel_survives_round_trip);
    RUN_TEST(test_cleanflash_wipes_to_factory_state_and_keeps_counters);
    RUN_TEST(test_cleanflash_on_empty_filesystem_does_not_format);
    RUN_TEST(test_cleanflash_removes_stray_files);
    RUN_TEST(test_watchdog_switch_is_off_until_stored);
    RUN_TEST(test_failed_save_is_reported_until_the_next_good_one);
    RUN_TEST(test_load_text_names_version_and_fields);
    RUN_TEST(test_boot_after_flash_reset_keeps_msgid_counter);
    RUN_TEST(test_node_msgid_persists_via_counters_file);
    RUN_TEST(test_load_advances_the_msgid_block_via_counters_file);
    RUN_TEST(test_counters_file_absent_keeps_legacy_msgid);

    RUN_TEST(test_legacy_blob_reads_through_frozen_v1_layout);
    RUN_TEST(test_wrong_sized_legacy_blob_resets_to_defaults);

    RUN_TEST(test_rewritten_legacy_blob_beats_stale_keyed_store);
    RUN_TEST(test_rewritten_legacy_blob_counter_beats_stale_counters_file);
    RUN_TEST(test_unchanged_legacy_blob_does_not_override_keyed_store);

    RUN_TEST(test_alt_legacy_zero_becomes_unset_once_and_is_persisted);
    RUN_TEST(test_alt_zero_with_marker_is_a_real_altitude);
    RUN_TEST(test_alt_known_value_keeps_and_sets_marker);
    RUN_TEST(test_flash_reset_drops_the_alt_marker);

    RUN_TEST(test_ble_set_01_dead_settings_characteristic_is_gone);

    RUN_TEST(test_dump_masks_the_five_secrets);
    RUN_TEST(test_dump_keeps_unset_and_non_secret_lines);
    RUN_TEST(test_dump_masks_across_chunk_boundaries);
    RUN_TEST(test_dump_secret_list_covers_schema_names);
    RUN_TEST(test_dump_overlong_lines_mask_secret_and_keep_other);

    RUN_TEST(test_ble_adv_ident_bytes);
    RUN_TEST(test_ble_adv_ident_limits);
    RUN_TEST(test_ble_adv_ident_is_sent);

    return UNITY_END();
}
