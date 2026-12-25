/**
 * toggleApply() -- the dispatcher behind the D2-06 toggle table.
 *
 * The command code is compiled by no env of this suite (Arduino, LVGL, the radio
 * stack), so the 70 if/else branches this table replaced never had an executable test.
 * The logic that now stands in for all of them therefore gets one here, with
 * the cases chosen from the things that actually differ between rows -- the
 * ones a hand transcription would have flattened:
 *
 *   - the mask is an and/or PAIR, not a bit number. `node_sset*` are `int`,
 *     so `&= ~0x0020` has to leave bits 16-31 alone while the literal
 *     `& 0x7FEF` that four `off` commands used has to clear them.
 *   - a row may set its flag true while CLEARING its bit (`mesh on`).
 *   - post() runs before the mask for four rows and after it for the rest.
 *   - a row reports `breturn` (fall through to the ladder tail) or not
 *     (the old code used a bare `return;`) -- the caller depends on the difference.
 */
#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <unistd.h>

#include "command_toggles.h"
#include "prod_lock.h"

static bool  flagA, flagB;
static int   ssetA;
static int   post_calls;
static int   post_saw_sset;   // value of ssetA at the moment post() ran

static void post_probe() { ++post_calls; post_saw_sset = ssetA; }

// --nbrdebug (docs/nbr-logformat.md, 24-h-Dauertest): eigenes Paar, damit die
// post()-Sonde den FERTIGEN Zustand von Flag und Bit unabhaengig von den
// uebrigen Tests einfangen kann.
static bool flagNbr;
static int  ssetNbr;
static bool nbr_post_flag_seen;
static int  nbr_post_sset_seen;
static void nbr_post_probe() { nbr_post_flag_seen = flagNbr; nbr_post_sset_seen = ssetNbr; }

// --nbrsym on|off (Stufe 2, Symmetrie-Annahme): eigenes Paar wie --nbrdebug,
// aber invertiert gespeichert (0x2000 gesetzt heisst "aus", derselbe Trick
// wie --mesh) -- kein post()-Hook noetig, die Entscheidung liest bNBRSYM je
// Frame neu.
static bool flagSym;
static int  ssetSym;

static const ToggleRow TBL[] =
{
    // name              flag    sset    and_mask     or_mask      post         dirty            opt
    { "--alpha on",     &flagA, &ssetA, 0xFFFFFFFF,  0x0008,      nullptr,     TG_DIRTY_NODE,   TG_SAVE | TG_FLAG_TRUE | TG_BLE_ECHO },
    { "--alpha off",    &flagA, &ssetA, 0xFFFFFFF7,  0x00000000,  nullptr,     TG_DIRTY_NODE,   TG_SAVE | TG_BRETURN },
    { "--lit off",      &flagB, &ssetA, 0x00007FEF,  0x00000000,  nullptr,     TG_DIRTY_NONE,   TG_SAVE },
    { "--inv on",       &flagB, &ssetA, 0xFFFFFFDF,  0x00000000,  nullptr,     TG_DIRTY_SENS,   TG_FLAG_TRUE },
    { "--late on",      &flagA, &ssetA, 0xFFFFFFFF,  0x0040,      post_probe,  TG_DIRTY_NONE,   0 },
    { "--early on",     &flagA, &ssetA, 0xFFFFFFFF,  0x0040,      post_probe,  TG_DIRTY_NONE,   TG_POST_FIRST },
    { "--bare on",      nullptr,nullptr,0xFFFFFFFF,  0x00000000,  nullptr,     TG_DIRTY_NONE,   TG_ECHO_LN },
    { "--echof on",     nullptr,nullptr,0xFFFFFFFF,  0x00000000,  nullptr,     TG_DIRTY_NONE,   TG_ECHO_F },
    // Nachbildung der beiden echten "--nbrdebug on/off"-Zeilen (src/commands/cmd_toggles.cpp).
    // Bit seit 2026-09-25 0x0400 (vorher 0x0010, kollidierte mit upstream KISS/TCP).
    { "--nbrdebug on",  &flagNbr, &ssetNbr, 0xFFFFFFFF, 0x0400,     nbr_post_probe, TG_DIRTY_NONE, TG_SAVE | TG_FLAG_TRUE | TG_BLE_ECHO },
    { "--nbrdebug off", &flagNbr, &ssetNbr, 0xFFFFFBFF, 0x00000000, nbr_post_probe, TG_DIRTY_NONE, TG_SAVE | TG_BLE_ECHO },
    // Nachbildung der beiden echten "--nbrsym on/off"-Zeilen (src/commands/cmd_toggles.cpp).
    // Bit seit 2026-09-25 0x2000 (vorher 0x0080, kollidierte mit upstream KISS/TCP).
    { "--nbrsym on",    &flagSym, &ssetSym, 0xFFFFDFFF, 0x00000000, nullptr,        TG_DIRTY_NONE, TG_SAVE | TG_FLAG_TRUE | TG_BLE_ECHO },
    { "--nbrsym off",   &flagSym, &ssetSym, 0xFFFFFFFF, 0x2000,     nullptr,        TG_DIRTY_NONE, TG_SAVE | TG_BLE_ECHO },
};
static const size_t N = sizeof(TBL) / sizeof(TBL[0]);

static void reset()
{
    flagA = flagB = false;
    ssetA = 0;
    post_calls = 0;
    post_saw_sset = -1;
    flagNbr = false;
    ssetNbr = 0;
    nbr_post_flag_seen = false;
    nbr_post_sset_seen = -1;
    flagSym = false;
    ssetSym = 0;
}

static ToggleAction run(const char *cmd) { return toggleApply(TBL, N, cmd); }

// Rows that hand a hook back must not have run it yet; rows that do not have a
// hook must hand back nothing.
static void expect_no_pending_post(const ToggleAction &a)
{
    TEST_ASSERT_TRUE(a.post_after == nullptr);
}

// --------------------------------------------------------------------------

static void test_unknown_command_is_not_matched_and_changes_nothing()
{
    reset();
    ssetA = 0x1234;
    ToggleAction a = run("nosuchthing on");
    TEST_ASSERT_FALSE(a.matched);
    TEST_ASSERT_EQUAL_INT(0x1234, ssetA);
    TEST_ASSERT_FALSE(flagA);
    TEST_ASSERT_EQUAL_INT(0, post_calls);
}

static void test_on_row_sets_flag_and_ors_its_bit()
{
    reset();
    ToggleAction a = run("alpha on");
    expect_no_pending_post(a);
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_TRUE(flagA);
    TEST_ASSERT_EQUAL_INT(0x0008, ssetA);
    TEST_ASSERT_TRUE(a.save);
    TEST_ASSERT_EQUAL_UINT8(TG_DIRTY_NODE, a.dirty);
    TEST_ASSERT_TRUE(a.ble_echo);
    TEST_ASSERT_EQUAL_STRING("--alpha on", a.name);
}

static void test_off_row_clears_flag_and_its_bit()
{
    reset();
    ssetA = 0x0009;
    ToggleAction a = run("alpha off");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_FALSE(flagA);
    TEST_ASSERT_EQUAL_INT(0x0001, ssetA);     // bit 3 cleared, bit 0 untouched
}

// The point of a 32-bit and_mask: ~0x0008 must not disturb the high half.
static void test_tilde_mask_leaves_the_upper_bits_alone()
{
    reset();
    ssetA = (int)0x7FFF0008u;
    run("alpha off");
    TEST_ASSERT_EQUAL_HEX32(0x7FFF0000u, (unsigned)ssetA);
}

// ...and the point of storing the LITERAL mask: `& 0x7FEF` must clear them.
static void test_literal_mask_clears_the_upper_bits_like_the_old_branch_did()
{
    reset();
    ssetA = (int)0x7FFF7FFFu;
    run("lit off");
    TEST_ASSERT_EQUAL_HEX32(0x00007FEFu, (unsigned)ssetA);
}

// `mesh on` in the real table: flag true, bit cleared. A "bit + polarity"
// column would have got this backwards.
static void test_a_row_can_set_its_flag_while_clearing_its_bit()
{
    reset();
    ssetA = 0x0020;
    ToggleAction a = run("inv on");
    TEST_ASSERT_TRUE(flagB);
    TEST_ASSERT_EQUAL_INT(0x0000, ssetA);
    TEST_ASSERT_EQUAL_UINT8(TG_DIRTY_SENS, a.dirty);
    TEST_ASSERT_FALSE(a.save);
}

// A row without TG_POST_FIRST does NOT run its hook inside toggleApply(): it
// hands it back so the caller can run it AFTER save_settings(), which is where
// the ladder had it. setupINA226() zeroes four PERSISTED settings floats when
// the chip is absent, so running it before the save would write those to flash.
static void test_post_is_handed_back_to_run_after_the_save()
{
    reset();
    ToggleAction a = run("late on");
    TEST_ASSERT_EQUAL_INT(0, post_calls);           // not run yet
    TEST_ASSERT_TRUE(a.post_after == post_probe);
    TEST_ASSERT_EQUAL_INT(0x0040, ssetA);           // mask already applied
    a.post_after();
    TEST_ASSERT_EQUAL_INT(1, post_calls);
    TEST_ASSERT_EQUAL_INT(0x0040, post_saw_sset);
}

static void test_post_first_runs_before_the_mask()
{
    reset();
    ToggleAction a = run("early on");
    TEST_ASSERT_EQUAL_INT(1, post_calls);           // run inside toggleApply
    TEST_ASSERT_EQUAL_INT(0x0000, post_saw_sset);   // mask not applied yet
    TEST_ASSERT_EQUAL_INT(0x0040, ssetA);           // but applied afterwards
    TEST_ASSERT_TRUE(a.post_after == nullptr);      // and not handed back twice
}

static void test_breturn_distinguishes_fallthrough_from_bare_return()
{
    reset();
    TEST_ASSERT_FALSE(run("alpha on").breturn);     // old branch used `return;`
    reset();
    TEST_ASSERT_TRUE(run("alpha off").breturn);     // old branch set bReturn = true
}

static void test_rows_without_flag_or_sset_are_safe()
{
    reset();
    ssetA = 0x1234;
    ToggleAction a = run("bare on");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_EQUAL_INT(0x1234, ssetA);           // untouched
    TEST_ASSERT_EQUAL_UINT8(TG_ECHO_LN, a.echo);
    TEST_ASSERT_FALSE(a.ble_echo);
}

static void test_echo_style_is_reported_per_row()
{
    reset();
    TEST_ASSERT_EQUAL_UINT8(TG_ECHO_LN, run("bare on").echo);
    reset();
    TEST_ASSERT_EQUAL_UINT8(TG_ECHO_F, run("echof on").echo);
    reset();
    TEST_ASSERT_EQUAL_UINT8(0, run("alpha on").echo);
}

// D2-10's rule has to hold through the table, or hoisting it above the rest of
// the ladder would swallow commands that are not toggles at all.
static void test_matching_is_exact_token_not_prefix()
{
    reset();
    TEST_ASSERT_FALSE(run("alpha onx").matched);
    TEST_ASSERT_FALSE(run("alph on").matched);
    TEST_ASSERT_FALSE(run("alpha").matched);
    TEST_ASSERT_TRUE(run("alpha on").matched);
    reset();
    TEST_ASSERT_TRUE(run("alpha on\n").matched);
    reset();
    TEST_ASSERT_TRUE(run("ALPHA ON").matched);      // case-insensitive, as before
}

// A trailing argument still terminates the token: the `--setlog `
// command must keep getting `--setlog DK5EN-90` while `--setlog on` hits the row.
static void test_a_trailing_argument_does_not_match_a_toggle_row()
{
    reset();
    TEST_ASSERT_FALSE(run("alpha something").matched);
    TEST_ASSERT_TRUE(run("alpha on extra").matched);  // "on" token, then args
}

// --nbrdebug (docs/nbr-logformat.md, 24-h-Dauertest): "on" sets bit 0x0400 and
// the flag, and the post() hook -- handed back for the caller to run after
// save_settings(), like every non-POST_FIRST row -- must see the FINISHED
// state: flag already true, bit already OR'd in. Bit moved from 0x0010 to
// 0x0400 on 2026-09-25 (collided with upstream KISS/TCP on the same field).
static void test_nbrdebug_on_sets_bit_0x0400_and_post_sees_finished_state()
{
    reset();
    ToggleAction a = run("nbrdebug on");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_TRUE(flagNbr);
    TEST_ASSERT_EQUAL_INT(0x0400, ssetNbr);
    TEST_ASSERT_TRUE(a.save);
    TEST_ASSERT_TRUE(a.ble_echo);
    TEST_ASSERT_TRUE(a.post_after == nbr_post_probe);   // not run yet
    TEST_ASSERT_FALSE(nbr_post_flag_seen);

    a.post_after();
    TEST_ASSERT_TRUE(nbr_post_flag_seen);
    TEST_ASSERT_EQUAL_INT(0x0400, nbr_post_sset_seen);
}

// "off" clears both the flag and the bit, and nothing else in the word.
static void test_nbrdebug_off_clears_bit_and_flag_post_sees_finished_state()
{
    reset();
    flagNbr = true;
    ssetNbr = 0x0400;
    ToggleAction a = run("nbrdebug off");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_FALSE(flagNbr);
    TEST_ASSERT_EQUAL_INT(0x0000, ssetNbr);
    TEST_ASSERT_TRUE(a.save);
    TEST_ASSERT_TRUE(a.ble_echo);   // --txcapture off's opt bits: TG_SAVE | TG_BLE_ECHO

    a.post_after();
    TEST_ASSERT_FALSE(nbr_post_flag_seen);
    TEST_ASSERT_EQUAL_INT(0x0000, nbr_post_sset_seen);
}

// The off row's and_mask is the bitwise complement of the on row's or_mask
// (0xFFFFFBFF == ~0x0400): a 32-bit mask, so it must leave bits 16-31 alone
// like the tilde-style masks in command_toggles.h, not clear them like the
// four literal AND-masks that share this table.
static void test_nbrdebug_off_mask_leaves_upper_bits_alone()
{
    reset();
    ssetNbr = (int)0x7FFF0400u;
    run("nbrdebug off");
    TEST_ASSERT_EQUAL_HEX32(0x7FFF0000u, (unsigned)ssetNbr);
}

// --nbrsym on|off (Stufe 2, Symmetrie-Annahme): invertiert gespeichert --
// "on" CLEARS 0x2000 while SETTING the flag true, "off" SETS 0x2000 while
// clearing the flag. Same shape as --mesh, opposite of --nbrdebug. Bit moved
// from 0x0080 to 0x2000 on 2026-09-25 (collided with upstream KISS/TCP).
static void test_nbrsym_on_sets_flag_true_and_clears_bit_0x2000()
{
    reset();
    ssetSym = 0x2000;   // Ausgangszustand "aus"
    ToggleAction a = run("nbrsym on");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_TRUE(flagSym);
    TEST_ASSERT_EQUAL_INT(0x0000, ssetSym & 0x2000);
    TEST_ASSERT_TRUE(a.save);
    TEST_ASSERT_TRUE(a.ble_echo);
}

static void test_nbrsym_off_clears_flag_and_sets_bit_0x2000()
{
    reset();
    ssetSym = 0x0000;   // Ausgangszustand "an"
    ToggleAction a = run("nbrsym off");
    TEST_ASSERT_TRUE(a.matched);
    TEST_ASSERT_FALSE(flagSym);
    TEST_ASSERT_EQUAL_INT(0x2000, ssetSym & 0x2000);
    TEST_ASSERT_TRUE(a.save);
    TEST_ASSERT_TRUE(a.ble_echo);
}

// The on row's and_mask is the bitwise complement of the off row's or_mask
// (0xFFFFDFFF == ~0x2000): a 32-bit mask must leave bits 16-31 alone.
static void test_nbrsym_on_mask_leaves_upper_bits_alone()
{
    reset();
    ssetSym = (int)0x7FFF2000u;
    run("nbrsym on");
    TEST_ASSERT_EQUAL_HEX32(0x7FFF0000u, (unsigned)ssetSym);
}

// Default-an-Semantik (Boot-Restore): beide Boot-Pfade muessen bNBRSYM aus
// dem INVERTIERTEN Bit lesen, sonst startet ein frischer Knoten (node_sset4
// == 0, keine Migration) mit sym aus. Die Dateien lassen sich hier nicht
// linken (Arduino-Framework), deshalb prueft der Test den Quelltext.
static std::string read_whole_file(const std::string &path);

static void test_nbrsym_boot_restore_reads_inverted_bit()
{
    // loaded in settings_flags.cpp for both mains; the old bits must not come back anywhere
    TEST_ASSERT_TRUE(read_whole_file(repo_root() + "/src/esp32/esp32_main.cpp").find("settingsToFlags();") != std::string::npos);
    TEST_ASSERT_TRUE(read_whole_file(repo_root() + "/src/nrf52/nrf52_main.cpp").find("settingsToFlags();") != std::string::npos);
    const char *files[] = { "/src/settings_flags.cpp", "/src/esp32/esp32_main.cpp", "/src/nrf52/nrf52_main.cpp" };
    for (const char *f : files)
    {
        const bool shared = std::string(f) == "/src/settings_flags.cpp";
        std::string src = read_whole_file(repo_root() + f);
        if(shared) TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRSYM = (meshcom_settings.node_sset4 & 0x2000) == 0;") != std::string::npos, f);
        // Moved from 0x0080 to 0x2000 on 2026-09-25 (collision with upstream
        // KISS/TCP on the same field) -- the old boot-restore line must be gone.
        TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRSYM = (meshcom_settings.node_sset4 & 0x0080) == 0;") == std::string::npos, f);
    }
}

// The other three moved flags, same source-text check: a boot path that still
// read 0x0010/0x0060/0x0040 would decode KISS bits as NBR switches after the
// 2026-09-25 move and would pass every row pin above.
static void test_nbr_boot_restore_reads_moved_bits()
{
    // loaded in settings_flags.cpp for both mains; the old bits must not come back anywhere
    TEST_ASSERT_TRUE(read_whole_file(repo_root() + "/src/esp32/esp32_main.cpp").find("settingsToFlags();") != std::string::npos);
    TEST_ASSERT_TRUE(read_whole_file(repo_root() + "/src/nrf52/nrf52_main.cpp").find("settingsToFlags();") != std::string::npos);
    const char *files[] = { "/src/settings_flags.cpp", "/src/esp32/esp32_main.cpp", "/src/nrf52/nrf52_main.cpp" };
    for (const char *f : files)
    {
        const bool shared = std::string(f) == "/src/settings_flags.cpp";
        std::string src = read_whole_file(repo_root() + f);
        if(shared) TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRDEBUG = meshcom_settings.node_sset4 & 0x0400;") != std::string::npos, f);
        if(shared) TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRRELAY  = (meshcom_settings.node_sset4 & 0x1800) != 0;") != std::string::npos, f);
        if(shared) TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRCANCEL = (meshcom_settings.node_sset4 & 0x1000) != 0;") != std::string::npos, f);
        // Since the fork-neo-test merge (KISS/TCP) bKISS/bKISSMETA legitimately
        // read 0x0010/0x0040 in esp32_main.cpp -- pin the NBR assignments only.
        TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRDEBUG = meshcom_settings.node_sset4 & 0x0010") == std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRRELAY  = (meshcom_settings.node_sset4 & 0x0060)") == std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRCANCEL = (meshcom_settings.node_sset4 & 0x0040)") == std::string::npos, f);
    }
}

// ---------------------------------------------------------------------------
// EXT-02, second half (docs/BACKLOG.md 3.8as): the "--extudp off" row in the
// REAL COMMAND_TOGGLES table (src/commands/cmd_toggles.cpp) used to carry
// nullptr in its post column, so hasExternIPaddress and the UdpExtern socket
// were never released -- "--extudp off" then "on" looked exactly like a
// reset and did nothing.
//
// The command code cannot be linked into this native test (it pulls in
// Arduino/BLE/radio/display headers -- see the
// file header comment above for why the synthetic TBL[] exists at all), so
// the production row is checked as text instead: the same kind of source
// scan this project already relies on when a binary can't be built for the
// check. This still fails exactly when the fix regresses -- either the row's
// post column reverts to nullptr/a different function, or that function
// stops calling resetExternUDP().
// ---------------------------------------------------------------------------

static std::string read_whole_file(const std::string &path)
{
    std::ifstream f(path.c_str(), std::ios::binary);
    TEST_ASSERT_TRUE_MESSAGE(f.good(), ("could not open " + path).c_str());
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Returns field `index` (0-based) of a "{ f0, f1, ..., fN }" table row line,
// trimmed of surrounding whitespace. A comma never occurs inside the row's
// one quoted string ("--extudp off"), so a naive split on ',' is safe.
static std::string nth_field(const std::string &line, int index)
{
    size_t brace = line.find('{');
    size_t close = line.rfind('}');
    TEST_ASSERT_TRUE_MESSAGE(brace != std::string::npos && close != std::string::npos && close > brace,
                              ("row line has no '{ ... }': " + line).c_str());
    std::string body = line.substr(brace + 1, close - brace - 1);

    std::istringstream ss(body);
    std::string field;
    int i = 0;
    while (std::getline(ss, field, ','))
    {
        if (i == index)
        {
            size_t start = field.find_first_not_of(" \t");
            size_t end = field.find_last_not_of(" \t");
            if (start == std::string::npos)
                return std::string();
            return field.substr(start, end - start + 1);
        }
        ++i;
    }
    return std::string();
}

// ---------------------------------------------------------------------------
// The synthetic TBL[] above cannot catch a wrong bit or a dropped post() hook
// in the REAL table (src/commands/ cannot be linked into this
// native test -- see the EXT-02 comment above for why). Scan the source, same
// technique as the EXT-02 checks below.
// ---------------------------------------------------------------------------

static void test_real_nbrdebug_on_row_uses_bit_0x0400_and_nbrDebugApply()
{
    std::string src = command_source();

    std::istringstream lines(src);
    std::string line;
    std::string row_line;
    while (std::getline(lines, line))
    {
        if (line.find("\"--nbrdebug on\"") != std::string::npos)
        {
            row_line = line;
            break;
        }
    }
    TEST_ASSERT_FALSE_MESSAGE(row_line.empty(),
        "no '--nbrdebug on' row found in src/commands/ -- has COMMAND_TOGGLES moved?");

    // Columns: name, flag, sset, and_mask, or_mask, post, dirty, opt.
    TEST_ASSERT_EQUAL_STRING_MESSAGE("&meshcom_settings.node_sset4", nth_field(row_line, 2).c_str(),
        "'--nbrdebug on' row must persist into node_sset4, like --debug/--txcapture");
    // Bit moved from 0x0010 to 0x0400 on 2026-09-25 (collided with upstream
    // KISS/TCP "enable" on the same field, see settings_sanitize.h).
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x0400", nth_field(row_line, 4).c_str(),
        "'--nbrdebug on' row's or_mask must be the free bit 0x0400 (docs/nbr-stage2-campaign.md contract)");
    TEST_ASSERT_TRUE_MESSAGE(row_line.find("0x0010") == std::string::npos,
        "'--nbrdebug on' row still carries the old, now KISS-colliding bit 0x0010");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("nbrDebugApply", nth_field(row_line, 5).c_str(),
        "'--nbrdebug on' row must run nbrDebugApply() -- otherwise a runtime toggle "
        "does not take effect until the next boot");
}

// --nbrrelay off|count|on (docs/nbr-wichtigkeit-konzept.md 5.8 Punkt 4): drei
// echte Zeilen auf node_sset4, Bits 0x0800 (count) und 0x1000 (on). "on" setzt
// beide Bits (0x1800), "count" setzt 0x0800 und loescht 0x1000 (and 0xFFFFEFFF),
// "off" loescht beide (and 0xFFFFE7FF) und laesst alle anderen Bits stehen.
// Bits seit 2026-09-25 verschoben (vorher 0x0020/0x0040, kollidierten mit
// upstream KISS/TCP "TX"/"RxMeta" auf demselben Feld).
static std::string real_row(const std::string &src, const char *name)
{
    std::istringstream lines(src);
    std::string line;
    while (std::getline(lines, line))
        if (line.find(name) != std::string::npos)
            return line;
    return "";
}

static void test_real_nbrrelay_rows_use_bits_0x0800_and_0x1000()
{
    std::string src = command_source();

    std::string on = real_row(src, "\"--nbrrelay on\"");
    std::string count = real_row(src, "\"--nbrrelay count\"");
    std::string off = real_row(src, "\"--nbrrelay off\"");
    TEST_ASSERT_FALSE_MESSAGE(on.empty() || count.empty() || off.empty(),
        "one of the three '--nbrrelay' rows is missing in src/commands/");

    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_sset4", nth_field(on, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_sset4", nth_field(count, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_sset4", nth_field(off, 2).c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x1800", nth_field(on, 4).c_str(), "'on' must set 0x0800|0x1000");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x0800", nth_field(count, 4).c_str(), "'count' must set only 0x0800");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0xFFFFEFFF", nth_field(count, 3).c_str(), "'count' must clear 0x1000");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0xFFFFE7FF", nth_field(off, 3).c_str(), "'off' must clear 0x0800|0x1000 only");
    TEST_ASSERT_EQUAL_STRING("&bNBRCANCEL", nth_field(on, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("&bNBRRELAY", nth_field(count, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("&bNBRRELAY", nth_field(off, 1).c_str());

    // Bits moved from 0x0020/0x0040 on 2026-09-25 (collided with upstream
    // KISS/TCP "TX"/"RxMeta" on the same field) -- the old literals must be
    // gone from all three rows, not just replaced in the ones checked above.
    for (const std::string *row : { &on, &count, &off })
    {
        TEST_ASSERT_TRUE_MESSAGE(row->find("0x0020") == std::string::npos,
            "a '--nbrrelay' row still carries the old, now KISS-colliding bit 0x0020");
        TEST_ASSERT_TRUE_MESSAGE(row->find("0x0040") == std::string::npos,
            "a '--nbrrelay' row still carries the old, now KISS-colliding bit 0x0040");
        TEST_ASSERT_TRUE_MESSAGE(row->find("0x0060") == std::string::npos,
            "a '--nbrrelay' row still carries the old, now KISS-colliding combined mask 0x0060");
    }
    TEST_ASSERT_TRUE_MESSAGE(count.find("0xFFFFFFBF") == std::string::npos,
        "'--nbrrelay count' row still carries the old and_mask 0xFFFFFFBF");
    TEST_ASSERT_TRUE_MESSAGE(off.find("0xFFFFFF9F") == std::string::npos,
        "'--nbrrelay off' row still carries the old and_mask 0xFFFFFF9F");
}

// --nbrsym on|off (Stufe 2, Symmetrie-Annahme): ein Bit 0x2000 in node_sset4,
// invertiert gespeichert wie --mesh -- "on" clears it while setting the flag,
// "off" sets it while clearing the flag. No post() (the decision re-reads
// bNBRSYM per frame, no reboot needed). Bit moved from 0x0080 to 0x2000 on
// 2026-09-25 (collided with upstream KISS/TCP "auth" on the same field).
static void test_real_nbrsym_rows_use_bit_0x2000_inverted()
{
    std::string src = command_source();

    std::string on = real_row(src, "\"--nbrsym on\"");
    std::string off = real_row(src, "\"--nbrsym off\"");
    TEST_ASSERT_FALSE_MESSAGE(on.empty() || off.empty(),
        "one of the two '--nbrsym' rows is missing in src/commands/");

    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_sset4", nth_field(on, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_sset4", nth_field(off, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("&bNBRSYM", nth_field(on, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("&bNBRSYM", nth_field(off, 1).c_str());
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0xFFFFDFFF", nth_field(on, 3).c_str(), "'on' must clear only 0x2000");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x00000000", nth_field(on, 4).c_str(), "'on' must not set any bit");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0xFFFFFFFF", nth_field(off, 3).c_str(), "'off' and_mask must not touch other bits");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x2000", nth_field(off, 4).c_str(), "'off' must set 0x2000");

    TEST_ASSERT_TRUE_MESSAGE(on.find("0x0080") == std::string::npos && off.find("0x0080") == std::string::npos,
        "a '--nbrsym' row still carries the old, now KISS-colliding bit 0x0080");
}

// BL-01: --nbrreport was removed; the HN report is pinned to "auto". No row,
// post hook, flag or boot-restore line may come back.
static void test_nbrreport_switch_is_gone()
{
    std::string cmd = command_source();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--nbrreport") == std::string::npos, "'--nbrreport' row/help is back");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("{\"nbrreport") == std::string::npos, "'--nbrreport' table row is back");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("bNBRRPT") == std::string::npos, "bNBRRPT* flag is back in the command code");
    for(const char *f : {"/src/esp32/esp32_main.cpp", "/src/nrf52/nrf52_main.cpp", "/src/loop_beacons.cpp"})
    {
        std::string src = read_whole_file(repo_root() + f);
        TEST_ASSERT_TRUE_MESSAGE(src.find("bNBRRPT") == std::string::npos, f);
    }
}

static void test_real_nbrdebug_off_row_clears_only_bit_0x0400()
{
    std::string src = command_source();

    std::istringstream lines(src);
    std::string line;
    std::string row_line;
    while (std::getline(lines, line))
    {
        if (line.find("\"--nbrdebug off\"") != std::string::npos)
        {
            row_line = line;
            break;
        }
    }
    TEST_ASSERT_FALSE_MESSAGE(row_line.empty(),
        "no '--nbrdebug off' row found in src/commands/ -- has COMMAND_TOGGLES moved?");

    // Bit moved from 0x0010 to 0x0400 on 2026-09-25 (collided with upstream
    // KISS/TCP "enable" on the same field, see settings_sanitize.h).
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0xFFFFFBFF", nth_field(row_line, 3).c_str(),
        "'--nbrdebug off' row's and_mask must clear bit 0x0400 and nothing else");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("0x00000000", nth_field(row_line, 4).c_str(),
        "'--nbrdebug off' row's or_mask must be zero");
    TEST_ASSERT_TRUE_MESSAGE(row_line.find("0x0010") == std::string::npos,
        "'--nbrdebug off' row still carries the old, now KISS-colliding bit 0x0010");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("nbrDebugApply", nth_field(row_line, 5).c_str(),
        "'--nbrdebug off' row must also run nbrDebugApply(), or the pointer stays live "
        "after switching off");
}

static void test_real_extudp_off_row_has_a_non_null_post_action()
{
    std::string src = command_source();

    std::istringstream lines(src);
    std::string line;
    std::string row_line;
    while (std::getline(lines, line))
    {
        if (line.find("\"--extudp off\"") != std::string::npos)
        {
            row_line = line;
            break;
        }
    }
    TEST_ASSERT_FALSE_MESSAGE(row_line.empty(),
        "no '--extudp off' row found in src/commands/ -- has COMMAND_TOGGLES moved?");

    // Columns: name, flag, sset, and_mask, or_mask, post, dirty, opt (post = index 5).
    std::string post_field = nth_field(row_line, 5);

    TEST_ASSERT_FALSE_MESSAGE(post_field.empty(), "could not parse the row's post column");
    TEST_ASSERT_TRUE_MESSAGE(post_field != "nullptr",
        "EXT-02 regression: '--extudp off' row's post-action is nullptr again -- "
        "hasExternIPaddress/UdpExtern are never released, so '--extudp off' then "
        "'--extudp on' will not reopen the socket");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("tg_post_extudp_off", post_field.c_str(),
        "'--extudp off' row's post-action changed -- update the companion test "
        "below (that the function resets the extern socket) to match");
}

static void test_real_extudp_off_post_action_resets_the_extern_socket()
{
    std::string src = command_source();

    size_t decl = src.find("tg_post_extudp_off()");
    TEST_ASSERT_TRUE_MESSAGE(decl != std::string::npos,
        "tg_post_extudp_off() not found in src/commands/");

    size_t open_brace = src.find('{', decl);
    TEST_ASSERT_TRUE_MESSAGE(open_brace != std::string::npos, "tg_post_extudp_off() has no body");

    // A one-line body ({ resetExternUDP(); }): no nested braces to worry about.
    size_t close_brace = src.find('}', open_brace);
    TEST_ASSERT_TRUE_MESSAGE(close_brace != std::string::npos, "tg_post_extudp_off() body never closes");

    std::string body = src.substr(open_brace, close_brace - open_brace);

    TEST_ASSERT_TRUE_MESSAGE(body.find("resetExternUDP()") != std::string::npos,
        "tg_post_extudp_off() no longer calls resetExternUDP() -- that is the "
        "routine (src/extudp_functions.cpp) that stops UdpExtern and clears "
        "hasExternIPaddress without reopening it while bEXTUDP is false");
}

// ---------------------------------------------------------------------------
// "--bmx off" / "--bme off" / "--bmp off" (shared handler, not a toggle row): the
// BMP390 line used `node_sset3 & 0x7FEF`. The comment said "BMP390 off" (bit
// 0x0010), but 0x7FEF also clears 0x8000 (NOPMOTHER, `--nopmother`) and every
// bit above 16, so turning a BME/BMP sensor off silently turned "No PM Other"
// off. The value is saved to flash and only the SE register was re-sent, so a
// client kept showing the old state.
//
// The handler cannot be linked into this suite (see the EXT-02
// comment above), so this is a source scan that EVALUATES the statement: it
// takes the handler, takes the `node_sset3` mask statement, applies it to a word
// with the neighbouring bits set and asserts that exactly 0x0010 went away.
// Accepted shapes: `x = x & MASK;`, `x &= MASK;`, MASK = [~]hex literal.
// ---------------------------------------------------------------------------
static void test_real_bmx_off_rung_clears_only_the_bmp390_bit_of_sset3()
{
    std::string src = command_handler("bmx off");
    TEST_ASSERT_TRUE_MESSAGE(command_handler("bme off") == src && command_handler("bmp off") == src,
        "'--bmx off / --bme off / --bmp off' no longer share one handler");

    // the first node_sset3 statement of the handler is the BMP390 mask
    size_t pos = src.find("node_sset3");
    TEST_ASSERT_TRUE_MESSAGE(pos != std::string::npos,
        "'--bme off' no longer touches node_sset3 -- the BMP390 bit (0x0010) "
        "would stay set; update this test only if the bit moved on purpose");

    size_t eol = src.find(';', pos);
    TEST_ASSERT_TRUE_MESSAGE(eol != std::string::npos, "node_sset3 statement never ends");
    std::string stmt = src.substr(pos, eol - pos);

    // Operand of the AND: text after the last '&' (covers "& M" and "&= M").
    size_t amp = stmt.rfind('&');
    TEST_ASSERT_TRUE_MESSAGE(amp != std::string::npos,
        ("node_sset3 statement in the '--bme off' handler is not a mask: " + stmt).c_str());
    std::string operand = stmt.substr(amp + 1);
    if (!operand.empty() && operand[0] == '=')
        operand.erase(0, 1);

    bool invert = false;
    size_t i = operand.find_first_not_of(" \t");
    TEST_ASSERT_TRUE_MESSAGE(i != std::string::npos, "empty mask operand");
    if (operand[i] == '~')
    {
        invert = true;
        ++i;
    }
    char *endp = nullptr;
    unsigned long lit = strtoul(operand.c_str() + i, &endp, 0);
    TEST_ASSERT_TRUE_MESSAGE(endp != operand.c_str() + i,
        ("mask operand is not a numeric literal: " + operand).c_str());
    uint32_t mask = invert ? ~(uint32_t)lit : (uint32_t)lit;

    // BMP390 (0x0010) and NOPMOTHER (0x8000) set, plus NOMSGALL (0x0002) and a
    // bit above 16 as collateral probes.
    const uint32_t before = 0x0010u | 0x8000u | 0x0002u | 0x10000u;
    const uint32_t after  = before & mask;

    TEST_ASSERT_BITS_LOW_MESSAGE(0x0010u, after, "BMP390 bit 0x0010 was not cleared");
    TEST_ASSERT_BITS_HIGH_MESSAGE(0x8000u, after,
        "'--bme off' cleared NOPMOTHER (0x8000) -- mask is too wide");
    TEST_ASSERT_BITS_HIGH_MESSAGE(0x0002u, after, "'--bme off' cleared NOMSGALL (0x0002)");
    TEST_ASSERT_BITS_HIGH_MESSAGE(0x10000u, after, "'--bme off' cleared a bit above 16");
}

// LED-03: the charge-LED console rows must resend SN (TG_DIRTY_NODE), else the phone's CHGLED stays stale.
static void test_real_charge_led_rows_mark_node_dirty()
{
    std::string src = command_source();
    std::string on = real_row(src, "\"--charge led on\"");
    std::string off = real_row(src, "\"--charge led off\"");
    TEST_ASSERT_FALSE_MESSAGE(on.empty() || off.empty(), "one of the two '--charge led' rows is missing");
    TEST_ASSERT_TRUE_MESSAGE(on.find("TG_DIRTY_NODE") != std::string::npos, "'--charge led on' must be TG_DIRTY_NODE (LED-03)");
    TEST_ASSERT_TRUE_MESSAGE(off.find("TG_DIRTY_NODE") != std::string::npos, "'--charge led off' must be TG_DIRTY_NODE (LED-03)");
}

// LED-04/09/10/12 source pins (the command code is not host-compilable).
static void test_real_led_surfaces_are_wired()
{
    std::string src = command_source();
    auto has = [&](const char *n) { return src.find(n) != std::string::npos; };
    TEST_ASSERT_TRUE_MESSAGE(has("commandMatches(ctx.msg+2, \"board led on\") && !boardLedPinUsable()"), "LED-04: --board led on refusal missing or not case-insensitive like toggleApply");
    TEST_ASSERT_TRUE_MESSAGE(has("commandMatches(ctx.msg+2, \"board led steady\") && !boardLedPinUsable()"), "WEB-LED-01: --board led steady refusal on a busy pad missing");
    TEST_ASSERT_TRUE_MESSAGE(has("...BOARD LED: %s") && has("...CHARGE LED: "), "LED-09: --info LED lines missing");
    TEST_ASSERT_TRUE_MESSAGE(has("nsetdoc1[\"LEDNF\"]") && has("ledNotFittedList("), "LED-10: SN1 LEDNF missing");
    TEST_ASSERT_TRUE_MESSAGE(has("if(ledfit.board)") && has("if(ledfit.charge)"), "LED-10: SN keys must be conditional");
    size_t w = src.find("remoteLedForceOff();   // RM `led on` must not outlive the node");
    TEST_ASSERT_TRUE_MESSAGE(w != std::string::npos && src.find("boardLedForceOff();", w) < w + 400, "LED-12: WP_DISP sleep path must call boardLedForceOff()");
}

// NOTIFY-01 F5: the --sleep deep-sleep branch of a WP_DISP board plays the power-off tones (beepSleep()) before
// esp_deep_sleep_start(), like esp32EnterDeepSleep() and the nRF52 sleep path.
static void test_notify01_wp_disp_sleep_calls_beepsleep()
{
    const std::string src = command_source();
    const size_t h = src.find("remoteLedForceOff();   // RM `led on` must not outlive the node");
    TEST_ASSERT_TRUE_MESSAGE(h != std::string::npos, "WP_DISP sleep anchor missing");
    const size_t wp = src.rfind("#if defined(WP_DISP)", h);
    const size_t es = src.find("esp_deep_sleep_start();", wp);
    TEST_ASSERT_TRUE_MESSAGE(wp != std::string::npos && es != std::string::npos, "WP_DISP deep-sleep branch not found");
    // A3c advisor: the tones play while VEXT still feeds the beeper, i.e. before the radio sleeps and before prepareToSleep()
    const size_t wp0 = src.rfind("#if defined(WP_DISP)", src.rfind("Platform::loraToSleep();", h));
    const size_t bs0 = src.find("beepSleep();", wp0);
    const size_t ls = src.find("Platform::loraToSleep();", wp0);
    const size_t ps = src.find("Platform::prepareToSleep();", wp0);
    TEST_ASSERT_TRUE_MESSAGE(wp0 != std::string::npos && ls != std::string::npos && ps != std::string::npos, "WP_DISP sleep sequence not found");
    TEST_ASSERT_TRUE_MESSAGE(bs0 != std::string::npos && bs0 < es, "NOTIFY-01 F5: WP_DISP sleep branch must call beepSleep() before esp_deep_sleep_start()");
    TEST_ASSERT_TRUE_MESSAGE(bs0 < ls && bs0 < ps, "NOTIFY-01 F5: beepSleep() must run before Platform::loraToSleep() and Platform::prepareToSleep()");
    TEST_ASSERT_TRUE_MESSAGE(src.find("beepSleep();", bs0 + 1) > es, "NOTIFY-01 F5: one beepSleep() in the WP_DISP branch");
    // the other sleep paths
    TEST_ASSERT_TRUE_MESSAGE(read_whole_file(repo_root() + "/src/esp32/esp32_sleep.cpp").find("beepSleep();") != std::string::npos, "esp32EnterDeepSleep lost beepSleep()");
    TEST_ASSERT_TRUE_MESSAGE(read_whole_file(repo_root() + "/src/nrf52/nrf52_sleep.cpp").find("beepSleep();") != std::string::npos, "nrf52 sleep lost beepSleep()");
}

// NOTIFY-01 F8: --beep pin / --beep led release the pad from --gpio control like the button/analog/wind/1-Wire setters.
// A3c F9: the --beep help names the T-Deck Pro exception (no click ends an alarm), inside its own board guard.
static void test_notify01_beep_help_tdeck_pro_line()
{
    const std::string src = command_source();
    const size_t l = src.find("T-Deck Pro: no button click ends an alarm, only clear or the timeout");
    TEST_ASSERT_TRUE_MESSAGE(l != std::string::npos, "F9: T-Deck Pro help line missing");
    const size_t g = src.rfind("#if defined(BOARD_T_DECK_PRO)", l);
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos && src.substr(g, l - g).find("#endif") == std::string::npos, "F9: line not inside the T-Deck Pro guard");
    TEST_ASSERT_TRUE_MESSAGE(src.rfind("--beep", l) != std::string::npos && l - src.rfind("--beep", l) < 600, "F9: line not in the --beep help block");
}

// A3c F11: the relay-noise hook is one line, not wrapped in #if INSTRUMENT_ENABLED; the dead lazy-init flag is gone.
static void test_relaynoise_hook_one_line()
{
    const std::string src = read_whole_file(repo_root() + "/src/lora_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("s_relayNoiseInited") == std::string::npos, "F11: dead s_relayNoiseInited is back");
    const size_t c = src.find("if(!is_ack) INSTR_RELAYNOISE(pen);");
    TEST_ASSERT_TRUE_MESSAGE(c != std::string::npos, "F11: one-line INSTR_RELAYNOISE hook missing");
    const size_t ifs = src.rfind("#if", c), ends = src.rfind("#endif", c);
    const bool enclosed = ifs != std::string::npos && (ends == std::string::npos || ends < ifs);
    TEST_ASSERT_TRUE_MESSAGE(!enclosed || src.substr(ifs, 22) != "#if INSTRUMENT_ENABLED",
                             "F11: the hook sits inside #if INSTRUMENT_ENABLED");
}

static void test_notify01_beep_pin_led_call_gpiofnwins()
{
    for(const char *c : {"beep pin ", "beep led "})
    {
        const std::string r = command_handler(c);
        const bool pin = std::string(c) == "beep pin ";
        const char *fn = pin ? "gpioFnWins(PIN_FN_BUZZER)" : "gpioFnWins(PIN_FN_BEEPLED)";
        const size_t g = r.find(fn);
        const size_t asg = r.find(pin ? "node_beep_pin = newPin" : "node_beep_led = newPin");
        TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, fn);
        TEST_ASSERT_TRUE_MESSAGE(r.find("pinSetterRefuses(") < g && g < asg, "gpioFnWins must come after the pin policy and before the store");
    }
}

// The text of `src` from the first `marker` to the next `end` (or +limit chars); npos markers fail the test.
static std::string led_span(const std::string &src, const char *marker, const char *end, size_t limit = 2500)
{
    size_t a = src.find(marker);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, marker);
    size_t b = src.find(end, a + 1);
    if (b == std::string::npos || b - a > limit)
        b = std::min(src.size(), a + limit);
    return src.substr(a, b - a);
}

// true when `first` appears in `span` and `second` appears after it
static bool led_order(const std::string &span, const char *first, const char *second)
{
    size_t a = span.find(first);
    return a != std::string::npos && span.find(second, a) != std::string::npos;
}

// W2 review pins: the guards that keep LED surfaces off a pad OneWire owns, and the deep-sleep / boot paths
static void test_real_led_guards_are_wired()
{
    const std::string cmd = command_source();
    const std::string loop = read_whole_file(repo_root() + "/src/loop_functions.cpp");
    const std::string rm = read_whole_file(repo_root() + "/src/rm_runtime.cpp");
    const std::string mainsrc = read_whole_file(repo_root() + "/src/esp32/esp32_main.cpp");
    const std::string sleepsrc = read_whole_file(repo_root() + "/src/esp32/esp32_sleep.cpp");
    const std::string web = read_whole_file(repo_root() + "/src/web_functions/web_functions.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_setup.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_info.cpp"); // WEB-UI-02 wave 0: setup and info pages moved out of web_functions.cpp

    // LED-01/12: deep sleep drops the RM chgled override and darkens the heartbeat before esp_deep_sleep_start()
    std::string sl = led_span(sleepsrc, "void esp32EnterDeepSleep()", "\nvoid ", 20000);
    TEST_ASSERT_TRUE_MESSAGE(led_order(sl, "boardLedForceOff();", "esp_deep_sleep_start"), "esp32EnterDeepSleep: boardLedForceOff() before sleep missing");
    TEST_ASSERT_TRUE_MESSAGE(led_order(sl, "chargeLedOverrideClear();", "esp_deep_sleep_start"), "esp32EnterDeepSleep: chargeLedOverrideClear() before sleep missing");

    // RM led: err pinbusy while OneWire owns the pad, and the status tile follows the same predicate
    std::string led = led_span(rm, "strcmp(cmd, \"led\") == 0", "strcmp(cmd, \"chgled\") == 0", 3000);
    TEST_ASSERT_TRUE_MESSAGE(led_order(led, "if (!remoteLedPinUsable())", "err pinbusy") && led_order(led, "err pinbusy", "remoteLedSet(mode)"),
                             "rm_runtime led: err pinbusy gate on remoteLedPinUsable() must precede remoteLedSet()");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("sw.ledSupported = remoteLedPinUsable();") != std::string::npos, "rm_runtime status: ledSupported must follow remoteLedPinUsable()");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("#elif defined(BOARD_LED) && !defined(NRF52_SERIES)") == std::string::npos, "rm_runtime: dead BOARD_LED led branch is back");

    // boot: the pin init is gated by the OneWire state, and an early pull-up covers active-low pads
    std::string boot = led_span(mainsrc, "if (boardLedPinUsable())", "bSOFTSERDEBUG", 800);
    TEST_ASSERT_TRUE_MESSAGE(led_order(boot, "digitalWrite(BOARD_LED", "pinMode(BOARD_LED, OUTPUT)"), "esp32_main boot: BOARD_LED init must sit behind if (boardLedPinUsable())");
    TEST_ASSERT_TRUE_MESSAGE(mainsrc.find("pinMode(BOARD_LED, INPUT_PULLUP)") != std::string::npos, "esp32_main: early INPUT_PULLUP for active-low BOARD_LED missing");

    // remoteLedSet / remoteLedTick: never write a pad OneWire owns; Tick checks it before the flash early-out
    std::string set = led_span(loop, "void remoteLedSet(int mode)", "\nvoid remoteLedTick", 800);
    TEST_ASSERT_TRUE_MESSAGE(led_order(set, "if (!remoteLedPinUsable())", "pinMode(REMOTE_LED_PIN, OUTPUT)"), "remoteLedSet: pin guard before the pin write missing");
    std::string tick = led_span(loop, "void remoteLedTick(void)", "\nvoid remoteLedForceOff", 800);
    size_t tg = tick.find("if (!remoteLedPinUsable())"), tf = tick.find("if (!bRemoteLedFlash)");
    TEST_ASSERT_TRUE_MESSAGE(tg != std::string::npos && tf != std::string::npos && tg < tf && led_order(tick, "if (!bRemoteLedFlash)", "digitalWrite(REMOTE_LED_PIN"),
                             "remoteLedTick: guard must precede the flash early-out and the pin write");

    // --board led off post hook: no pin write while OneWire owns the pad
    std::string hook = led_span(cmd, "static void tg_post_board_led_off()", "\n}\n", 600);
    TEST_ASSERT_TRUE_MESSAGE(led_order(hook, "if(!boardLedPinUsable()) return;", "digitalWrite(BOARD_LED"), "tg_post_board_led_off: boardLedPinUsable() guard before digitalWrite missing");

    // one LED-fitted helper (loop_functions.cpp) fed by chargeLedFitted(); no private copies
    TEST_ASSERT_TRUE_MESSAGE(loop.find("LedFitted ledFittedNow(void)") != std::string::npos && loop.find("chargeLedFitted()") != std::string::npos, "ledFittedNow() in loop_functions.cpp missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("static LedFitted") == std::string::npos && web.find("static LedFitted") == std::string::npos, "private LedFitted helper copy is back");

    // --info marks a busy pad. The Setup page no longer carries the board LED control (it lives on the Pins page,
    // operator 2026-11-07); the /setparam boardled handler keeps the BOARD_LED guard.
    // WEB-LED-01: the "on" state is now shown as flash or steady
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("flash (pin busy)") != std::string::npos, "--info BOARD LED: flash (pin busy) missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("steady (pin busy)") != std::string::npos, "--info BOARD LED: steady (pin busy) missing");
    std::string sw = led_span(web, "const LedFitted ledHw = ledFittedNow();", "chargeled", 600);
    TEST_ASSERT_TRUE_MESSAGE(sw.find("\"boardled\"") == std::string::npos, "the Setup page carries the boardled control again (Pins page only)");
}

// Production lock (docs/production-locked-settings.md): every toggle row the nbr*/shortpath
// commands own must be caught by the gate, and the inner commandAction() must run the gate
// BEFORE toggleApply(), otherwise the table applies the row first. A new row variant such as
// "--nbrrelay shadow" goes red here instead of slipping past the name list.
static void test_prod_lock_gate_covers_toggle_rows_and_precedes_toggle_apply()
{
    std::string src = command_source();

    // the gate and the table each sit in their own function of the interpreter; commandAction() calls them in this order
    const size_t gateFn = src.find("static bool cmdRefusedByGate(const CmdCtx &ctx)\n{");
    const size_t tableFn = src.find("static bool cmdRunToggle(CmdCtx &ctx, CmdEnd &end)\n{");
    const size_t entry = src.find("void commandAction(char *umsg_text, bool ble)\n{");
    TEST_ASSERT_TRUE_MESSAGE(gateFn != std::string::npos && tableFn != std::string::npos && entry != std::string::npos,
                             "gate, toggle or entry function not found in the interpreter");
    const size_t gate = src.find("prodLockRefuses(ctx.msg+2, INSTRUMENT_ENABLED != 0)", gateFn);
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos && gate < src.find("\n}\n", gateFn), "prod-lock gate call not found in cmdRefusedByGate()");
    const size_t apply = src.find("toggleApply(COMMAND_TOGGLES, COMMAND_TOGGLES_N, ctx.msg+2)", tableFn);
    TEST_ASSERT_TRUE_MESSAGE(apply != std::string::npos && apply < src.find("\n}\n", tableFn), "toggleApply call not found in cmdRunToggle()");
    size_t applies = 0;
    for (size_t at = src.find("toggleApply("); at != std::string::npos; at = src.find("toggleApply(", at + 1))
    {
        const size_t ls = src.rfind('\n', at) + 1;
        if (src.substr(ls, at - ls).find("//") == std::string::npos)
            applies++;
    }
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, applies, "a second toggleApply() call bypasses the gate");
    const std::string body = src.substr(entry, src.find("\n}\n", entry) - entry);
    const size_t callGate = body.find("if(cmdRefusedByGate(ctx))\n        return;");
    const size_t callTable = body.find("cmdRunToggle(ctx, end)");
    TEST_ASSERT_TRUE_MESSAGE(callGate != std::string::npos && callTable != std::string::npos, "commandAction() does not return on a refused gate or does not run the table");
    TEST_ASSERT_TRUE_MESSAGE(callGate < callTable, "prod-lock gate must come before toggleApply()");

    std::istringstream lines(src);
    std::string line;
    int checked = 0;
    while (std::getline(lines, line))
    {
        size_t q = line.find("{ \"--");
        if (q == std::string::npos)
            continue;
        size_t e = line.find('"', q + 5);
        std::string name = line.substr(q + 5, e - (q + 5));   // without the leading "--"
        if (name.compare(0, 3, "nbr") == 0 && name.compare(0, 8, "nbrdebug") != 0 && name.compare(0, 8, "nbrreset") != 0
            && name.compare(0, 8, "nbrcheck") != 0)
        {
            TEST_ASSERT_NOT_NULL_MESSAGE(prodLockRefuses(name.c_str(), false), name.c_str());
            TEST_ASSERT_NULL_MESSAGE(prodLockRefuses(name.c_str(), true), name.c_str());
            checked++;
        }
        if (name.compare(0, 9, "shortpath") == 0)
        {
            TEST_ASSERT_NOT_NULL_MESSAGE(prodLockRefuses(name.c_str(), false), name.c_str());
            checked++;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(checked >= 7, "fewer nbr*/shortpath toggle rows found than expected");
}

// Production lock call sites that no host harness reaches (nrf52_ble.cpp, web_functions.cpp and
// loop_functions.cpp are not host-compilable): each pin goes red when the call is removed.

// nRF52 BLE settings blob (BLE-SET-01-FU): the old pin required prodLockNormalise() before save_settings()
// in applyPendingBleSettings(); that apply path (characteristic 0xF0A1, s_bleSettingsStage) was dead on air
// and is removed, so the pin became an absence pin (test_nrf52_settings_paths pins the characteristic itself).
// A BLE write that copies a blob over meshcom_settings is exactly what the production lock has to normalise:
// if such a path comes back it must call prodLockNormalise(meshcom_settings, INSTRUMENT_ENABLED != 0, false)
// after the apply and before save_settings(); replace this pin with that order check then.
static void test_real_nrf52_ble_blob_apply_path_stays_removed()
{
    const std::string src = read_whole_file(repo_root() + "/src/nrf52/nrf52_ble.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("tryApplyBleSettingsV1Stage") == std::string::npos,
                             "BLE blob apply is back in nrf52_ble.cpp: it needs prodLockNormalise() before save_settings() (see comment)");
    TEST_ASSERT_TRUE_MESSAGE(src.find("applyPendingBleSettings") == std::string::npos,
                             "applyPendingBleSettings is back in nrf52_ble.cpp: it needs prodLockNormalise() before save_settings() (see comment)");
    TEST_ASSERT_TRUE_MESSAGE(src.find("bleSettingsFromV1(") == std::string::npos,
                             "a blob-to-meshcom_settings conversion is back in nrf52_ble.cpp: it needs prodLockNormalise() before save_settings()");
}

// The web spectrum page must not write the node_spec* settings (it used to overwrite and persist them,
// which broke the locked 432/434/0.025/2048). Since B8 (FORMAL-02 wave 8) the sweep lives in
// src/spectral_sweep.{h,cpp}: any assignment to them in the page or the sweep is a failure, and the sweep
// takes its window from the local specSweepRangeFor().
static void test_real_web_spectrum_page_writes_no_spec_settings()
{
    const std::string wf = read_whole_file(repo_root() + "/src/web_functions/web_functions.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_setup.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_info.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_wx.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_pins.cpp") + read_whole_file(repo_root() + "/src/web_functions/web_page_mailbox.cpp");
    TEST_ASSERT_TRUE_MESSAGE(wf.find("void sub_page_spectrum()") != std::string::npos, "sub_page_spectrum() not found");
    const std::string sh = read_whole_file(repo_root() + "/src/spectral_sweep.h");
    const std::string sc = read_whole_file(repo_root() + "/src/spectral_sweep.cpp");
    for (const std::string *src : {&wf, &sh, &sc})
    {
        size_t pos = 0;
        int writes = 0;
        while ((pos = src->find("meshcom_settings.node_spec", pos)) != std::string::npos)
        {
            size_t e = src->find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789", pos + 18);
            e = src->find_first_not_of(" \t", e);
            if (e != std::string::npos && (*src)[e] == '=' && (*src)[e + 1] != '=')
                writes++;
            pos += 18;
        }
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, writes, "the spectrum page or sweep assigns meshcom_settings.node_spec*: it must use locals");
    }
    TEST_ASSERT_TRUE_MESSAGE(sh.find("SpecSweepRange r = {432.0f, 434.0f, 0.025f, 2048};") != std::string::npos,
                             "spectrum sweep lost its local scan window");
    TEST_ASSERT_TRUE_MESSAGE(sc.find("specSweepRangeFor(getFreq(), getBW())") != std::string::npos, "the sweep does not take its window from specSweepRangeFor");
}

// LoRa {SET}: both fields go through prod_lock.h, and the position field is applied only behind
// prodLockSetPosAllowed().
static void test_real_lora_set_block_uses_prod_lock()
{
    const std::string src = read_whole_file(repo_root() + "/src/loop_functions.cpp");
    const size_t a = src.find("mcStartsWith(aprsmsg.msg_payload, \"{SET}\")");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "{SET} block not found");
    const size_t b = src.find("\"{CET}\"", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "{CET} block not found");
    const std::string blk = src.substr(a, b - a);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("prodLockSetHop(iHopText, meshcom_settings.max_hop_text, bInstr)") != std::string::npos,
                             "{SET} must take max_hop_text through prodLockSetHop()");
    const size_t pos = blk.find("prodLockSetPosAllowed(bInstr)");
    TEST_ASSERT_TRUE_MESSAGE(pos != std::string::npos, "{SET} must gate max_hop_pos with prodLockSetPosAllowed()");
    const size_t asg = blk.find("meshcom_settings.max_hop_pos = ");
    TEST_ASSERT_TRUE_MESSAGE(asg != std::string::npos && pos < asg, "max_hop_pos is assigned before/without the prodLockSetPosAllowed() gate");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("meshcom_settings.max_hop_text = iHop") == std::string::npos, "{SET} assigns max_hop_text from the raw field");
}

// INA226-01: "--ina226 off" is stored as node_ina226off = 1, "--ina226 on" clears it again
static void test_real_ina226_rows_store_and_clear_the_off_switch()
{
    const std::string src = command_source();
    const std::string on = real_row(src, "\"--ina226 on\"");
    const std::string off = real_row(src, "\"--ina226 off\"");
    TEST_ASSERT_FALSE(on.empty() || off.empty());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_ina226off", nth_field(on, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("0x00000000", nth_field(on, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("0x00000000", nth_field(on, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_ina226off", nth_field(off, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("0x00000000", nth_field(off, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("0x0001", nth_field(off, 4).c_str());
}

// WX-01 (upstream #999): --uv / --wind rows. Bit 0 / bit 1 of node_wx_flags, only on boards with
// ENABLE_LTR390 / ENABLE_WIND; the command answers "not supported on this board" everywhere else.
static void test_real_uv_wind_rows_use_node_wx_flags_bits()
{
    std::string src = command_source();

    std::string uvon = real_row(src, "\"--uv on\"");
    std::string uvoff = real_row(src, "\"--uv off\"");
    std::string wion = real_row(src, "\"--wind on\"");
    std::string wioff = real_row(src, "\"--wind off\"");
    TEST_ASSERT_FALSE_MESSAGE(uvon.empty() || uvoff.empty() || wion.empty() || wioff.empty(),
        "one of the '--uv'/'--wind' on/off rows is missing in src/commands/");

    TEST_ASSERT_EQUAL_STRING("&bUVON", nth_field(uvon, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_wx_flags", nth_field(uvon, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("0x0001", nth_field(uvon, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("0xFFFFFFFE", nth_field(uvoff, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("0x00000000", nth_field(uvoff, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("&bWINDON", nth_field(wion, 1).c_str());
    TEST_ASSERT_EQUAL_STRING("&meshcom_settings.node_wx_flags", nth_field(wion, 2).c_str());
    TEST_ASSERT_EQUAL_STRING("0x0002", nth_field(wion, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("0xFFFFFFFD", nth_field(wioff, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("0x00000000", nth_field(wioff, 4).c_str());

    // rows sit inside the ENABLE_LTR390 / ENABLE_WIND guards
    TEST_ASSERT_TRUE_MESSAGE(src.find("ToggleRow COMMAND_TOGGLES[] =") != std::string::npos, "COMMAND_TOGGLES definition not found");
    size_t g1 = src.find("#if defined(ENABLE_LTR390)", src.find("ToggleRow COMMAND_TOGGLES[] ="));
    TEST_ASSERT_TRUE_MESSAGE(g1 != std::string::npos && g1 < src.find("\"--uv on\""), "--uv rows not under ENABLE_LTR390");
    size_t g2 = src.rfind("#if defined(ENABLE_WIND)", src.find("\"--wind on\""));
    TEST_ASSERT_TRUE_MESSAGE(g2 != std::string::npos && g2 > g1, "--wind rows not under ENABLE_WIND");

    // post hooks
    TEST_ASSERT_TRUE(src.find("ltr390Begin()") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("ltr390End()") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("windBegin(") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("windEnd()") != std::string::npos);

    // unsupported boards answer, change nothing
    TEST_ASSERT_TRUE_MESSAGE(src.find("uv not supported on this board") != std::string::npos, "no unsupported answer for --uv");
    TEST_ASSERT_TRUE_MESSAGE(src.find("wind not supported on this board") != std::string::npos, "no unsupported answer for --wind");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_real_nrf52_ble_blob_apply_path_stays_removed);
    RUN_TEST(test_real_web_spectrum_page_writes_no_spec_settings);
    RUN_TEST(test_real_lora_set_block_uses_prod_lock);
    RUN_TEST(test_prod_lock_gate_covers_toggle_rows_and_precedes_toggle_apply);
    RUN_TEST(test_unknown_command_is_not_matched_and_changes_nothing);
    RUN_TEST(test_on_row_sets_flag_and_ors_its_bit);
    RUN_TEST(test_off_row_clears_flag_and_its_bit);
    RUN_TEST(test_tilde_mask_leaves_the_upper_bits_alone);
    RUN_TEST(test_literal_mask_clears_the_upper_bits_like_the_old_branch_did);
    RUN_TEST(test_a_row_can_set_its_flag_while_clearing_its_bit);
    RUN_TEST(test_post_is_handed_back_to_run_after_the_save);
    RUN_TEST(test_post_first_runs_before_the_mask);
    RUN_TEST(test_breturn_distinguishes_fallthrough_from_bare_return);
    RUN_TEST(test_rows_without_flag_or_sset_are_safe);
    RUN_TEST(test_echo_style_is_reported_per_row);
    RUN_TEST(test_matching_is_exact_token_not_prefix);
    RUN_TEST(test_a_trailing_argument_does_not_match_a_toggle_row);
    RUN_TEST(test_nbrdebug_on_sets_bit_0x0400_and_post_sees_finished_state);
    RUN_TEST(test_nbrdebug_off_clears_bit_and_flag_post_sees_finished_state);
    RUN_TEST(test_nbrdebug_off_mask_leaves_upper_bits_alone);
    RUN_TEST(test_nbrsym_on_sets_flag_true_and_clears_bit_0x2000);
    RUN_TEST(test_nbrsym_off_clears_flag_and_sets_bit_0x2000);
    RUN_TEST(test_nbrsym_on_mask_leaves_upper_bits_alone);
    RUN_TEST(test_nbrsym_boot_restore_reads_inverted_bit);
    RUN_TEST(test_nbr_boot_restore_reads_moved_bits);
    RUN_TEST(test_real_nbrdebug_on_row_uses_bit_0x0400_and_nbrDebugApply);
    RUN_TEST(test_real_nbrrelay_rows_use_bits_0x0800_and_0x1000);
    RUN_TEST(test_real_nbrsym_rows_use_bit_0x2000_inverted);
    RUN_TEST(test_nbrreport_switch_is_gone);
    RUN_TEST(test_real_nbrdebug_off_row_clears_only_bit_0x0400);
    RUN_TEST(test_real_extudp_off_row_has_a_non_null_post_action);
    RUN_TEST(test_real_extudp_off_post_action_resets_the_extern_socket);
    RUN_TEST(test_real_bmx_off_rung_clears_only_the_bmp390_bit_of_sset3);
    RUN_TEST(test_real_uv_wind_rows_use_node_wx_flags_bits);
    RUN_TEST(test_real_ina226_rows_store_and_clear_the_off_switch);
    RUN_TEST(test_real_charge_led_rows_mark_node_dirty);
    RUN_TEST(test_real_led_surfaces_are_wired);
    RUN_TEST(test_notify01_wp_disp_sleep_calls_beepsleep);
    RUN_TEST(test_notify01_beep_pin_led_call_gpiofnwins);
    RUN_TEST(test_notify01_beep_help_tdeck_pro_line);
    RUN_TEST(test_relaynoise_hook_one_line);
    RUN_TEST(test_real_led_guards_are_wired);
    return UNITY_END();
}
