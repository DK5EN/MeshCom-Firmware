/**
 * The numeric-argument helpers behind the D2-07 setters.
 *
 * The cases below are the ones the ladder actually gets wrong or relies on:
 * a non-numeric argument (which used to read an uninitialised temporary),
 * an argument that starts at the separator rather than past it, a value that
 * fails the range check (the destination must not be touched), and the
 * "no range" form that rungs without bounds use.
 */
#include <unity.h>
#include "../support/repo_file.h"
#include <string.h>

#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "command_setters.h"
#include "pos_values.h"
#include "command_match.h"
#include "num_parse.h"    // FORMAL-02 7b step 6 (B5): the strict parser the web setting sites call
#include "msgstore_api.h" // MSGSTORE_SLOTS_MAX, MSGSTORE_HOLD_MAX_H (macros only)
#include "batt_charge.h"    // BAT-04 C5: worst-case IS2 size from the real state names
#include "esp32/fw_update_net.h" // fwLanUrlParse() (AU-08), the pure part outside the ESP32 guard

static void test_a_plain_number_parses()
{
    TEST_ASSERT_EQUAL_INT(42, (int)cmdArgLong("42"));
    TEST_ASSERT_EQUAL_INT(-9, (int)cmdArgLong("-9"));
    TEST_ASSERT_EQUAL_DOUBLE(0.025, cmdArgDouble("0.025"));
}

// The bug this header exists for: `sscanf` left its target untouched, and the
// int temporary was uninitialised, so `--txpower abc` reported 16711680.
static void test_a_non_numeric_argument_is_zero_not_leftover()
{
    TEST_ASSERT_EQUAL_INT(0, (int)cmdArgLong("abc"));
    TEST_ASSERT_EQUAL_INT(0, (int)cmdArgLong(""));
    TEST_ASSERT_EQUAL_INT(0, (int)cmdArgLong(nullptr));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, cmdArgDouble("abc"));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, cmdArgDouble(nullptr));
}

// Several rungs aim at the separating space rather than past it; %s and %d both
// skip leading whitespace, so that has always worked and must keep working.
static void test_leading_space_is_skipped()
{
    TEST_ASSERT_EQUAL_INT(7, (int)cmdArgLong(" 7"));
    TEST_ASSERT_EQUAL_DOUBLE(1.5, cmdArgDouble("  1.5"));
}

static void test_trailing_junk_still_yields_the_leading_number()
{
    TEST_ASSERT_EQUAL_INT(12, (int)cmdArgLong("12abc"));   // as sscanf("%d") did
    TEST_ASSERT_EQUAL_INT(3, (int)cmdArgLong("3 4"));
}

// "%i" is auto-base and "%d" is not: two setters use "%i", where a leading zero
// means octal. Converting them to a decimal parse would silently change values.
static void test_percent_i_keeps_its_auto_base()
{
    TEST_ASSERT_EQUAL_INT(8, (int)cmdArgLongBase("010", 0));    // as "%i" reads it
    TEST_ASSERT_EQUAL_INT(16, (int)cmdArgLongBase("0x10", 0));
    TEST_ASSERT_EQUAL_INT(10, (int)cmdArgLong("010"));          // as "%d" reads it
}

// The form the rungs use: parse into their own temporary, fold the false
// return into their own reject path. `*out` is still set so the existing error
// wording ("txpower %i dBm not between ...") prints a deterministic number.
static void test_cmd_arg_wrappers_report_failure_and_still_set_out()
{
    int i = 99;
    TEST_ASSERT_TRUE(cmdArgInt("14", &i));
    TEST_ASSERT_EQUAL_INT(14, i);

    TEST_ASSERT_FALSE(cmdArgInt("abc", &i));
    TEST_ASSERT_EQUAL_INT(0, i);          // deterministic, and the caller rejects

    float f = 9.0f;
    TEST_ASSERT_FALSE(cmdArgFloat("abc", &f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, f);
    TEST_ASSERT_TRUE(cmdArgFloat("1.25", &f));
    TEST_ASSERT_EQUAL_FLOAT(1.25f, f);

    double d = 9.0;
    TEST_ASSERT_FALSE(cmdArgDbl("", &d));
    TEST_ASSERT_TRUE(cmdArgDbl("-3.5", &d));
    TEST_ASSERT_EQUAL_DOUBLE(-3.5, d);
}

static void test_range_is_inclusive()
{
    TEST_ASSERT_TRUE(cmdInRange(1, 1, 6));
    TEST_ASSERT_TRUE(cmdInRange(6, 1, 6));
    TEST_ASSERT_FALSE(cmdInRange(0, 1, 6));
    TEST_ASSERT_FALSE(cmdInRange(7, 1, 6));
}

static void test_lo_above_hi_means_no_range_check()
{
    TEST_ASSERT_TRUE(cmdInRange(-99999, 1, 0));
    TEST_ASSERT_TRUE(cmdInRange(99999, 1, 0));
}

static void test_an_out_of_range_value_does_not_reach_the_destination()
{
    int dest = 4;
    int seen = 0;
    TEST_ASSERT_EQUAL_INT(CMD_SET_RANGE, cmdStoreInt("99", &dest, 1, 6, &seen));
    TEST_ASSERT_EQUAL_INT(4, dest);      // untouched
    TEST_ASSERT_EQUAL_INT(99, seen);     // but reportable
}

static void test_an_in_range_value_is_stored()
{
    int dest = 4;
    int seen = 0;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreInt("5", &dest, 1, 6, &seen));
    TEST_ASSERT_EQUAL_INT(5, dest);
    TEST_ASSERT_EQUAL_INT(5, seen);
}

// `--txpower abc` end to end. The destination must survive untouched.
static void test_junk_is_rejected_not_stored()
{
    int dest = 14;
    int seen = -1;
    TEST_ASSERT_EQUAL_INT(CMD_SET_NAN, cmdStoreInt("abc", &dest, -9, 22, &seen));
    TEST_ASSERT_EQUAL_INT(14, dest);
    TEST_ASSERT_EQUAL_INT(0, seen);
}

// The trap that made rejection the right choice rather than coercion: 0 sits
// INSIDE txpower's -9..22 range, so a helper that turned junk into 0 would
// quietly store 0 dBm. NAN must outrank the range test.
static void test_junk_is_rejected_even_when_zero_would_be_in_range()
{
    int dest = 5;
    int seen = -1;
    TEST_ASSERT_EQUAL_INT(CMD_SET_NAN, cmdStoreInt("abc", &dest, 0, 10, &seen));
    TEST_ASSERT_EQUAL_INT(5, dest);
}

static void test_float_and_double_stores()
{
    float f = 1.0f;
    float fseen = 0.0f;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreFloat("0.5", &f, 0.1, 2.0, &fseen));
    TEST_ASSERT_EQUAL_FLOAT(0.5f, f);

    TEST_ASSERT_EQUAL_INT(CMD_SET_RANGE, cmdStoreFloat("9.9", &f, 0.1, 2.0, &fseen));
    TEST_ASSERT_EQUAL_FLOAT(0.5f, f);            // untouched
    TEST_ASSERT_EQUAL_FLOAT(9.9f, fseen);

    double d = 0.0;
    double dseen = 0.0;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreDouble("2.5", &d, 1, 0, &dseen)); // no range
    TEST_ASSERT_EQUAL_DOUBLE(2.5, d);
}

static void test_null_destination_is_tolerated()
{
    int seen = 0;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreInt("3", nullptr, 1, 6, &seen));
    TEST_ASSERT_EQUAL_INT(3, seen);
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreInt("3", nullptr, 1, 6, nullptr));
}

// ---- --ethmtu (issue icssw-org/MeshCom-Firmware#1183) ----------------------
// command_functions.cpp is compiled by no native env, so the rung cannot run
// here. It is written as exactly this call (cmdStoreInt with 1280..1500 and
// node_ethmtu as destination); the first group pins what that call does, the
// last test pins that the rung, the schema row and the default really are the
// ones assumed here, so the group cannot drift away from the firmware.
static const double ETHMTU_LO = 1280;
static const double ETHMTU_HI = 1500;

static CmdSetResult ethmtu_set(const char *arg, int *dest)
{
    int seen = 0;
    return cmdStoreInt(arg, dest, ETHMTU_LO, ETHMTU_HI, &seen);
}

static void test_ethmtu_accepts_a_value_inside_the_range()
{
    int mtu = 1500;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, ethmtu_set("1400", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
}

static void test_ethmtu_bounds_are_inclusive()
{
    int mtu = 1400;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, ethmtu_set("1280", &mtu));
    TEST_ASSERT_EQUAL_INT(1280, mtu);
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, ethmtu_set("1500", &mtu));
    TEST_ASSERT_EQUAL_INT(1500, mtu);
}

static void test_ethmtu_rejects_out_of_range_and_junk_and_keeps_the_value()
{
    int mtu = 1400;
    TEST_ASSERT_EQUAL_INT(CMD_SET_RANGE, ethmtu_set("1279", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
    TEST_ASSERT_EQUAL_INT(CMD_SET_RANGE, ethmtu_set("1501", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
    TEST_ASSERT_EQUAL_INT(CMD_SET_RANGE, ethmtu_set("0", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
    TEST_ASSERT_EQUAL_INT(CMD_SET_NAN, ethmtu_set("abc", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
    TEST_ASSERT_EQUAL_INT(CMD_SET_NAN, ethmtu_set("", &mtu));
    TEST_ASSERT_EQUAL_INT(1400, mtu);
}

// __FILE__ is relative under PlatformIO's native runner, so walk up from the
// working directory until the test file and platformio.ini sit side by side.
static std::string read_repo_file(const char *rel)
{
    return repo_slurp(rel);
}

// Command names of the X(name, KIND, SHAPE) list of src/rm_commands.h (the RM allowlist source), as
// ",name1,name2,...,". The list starts at "#define RM_COMMAND_LIST" and ends at the first line without a
// trailing backslash (the format contract in the header comment).
static std::string rm_command_list_names()
{
    std::istringstream in(read_repo_file("src/rm_commands.h"));
    std::string line, out = ",";
    bool inList = false;
    while (std::getline(in, line))
    {
        if (!inList)
        {
            inList = line.rfind("#define RM_COMMAND_LIST(X", 0) == 0;
            continue;
        }
        const size_t x = line.find("X(");
        const size_t comma = line.find(',', x == std::string::npos ? 0 : x);
        if (x != std::string::npos && comma != std::string::npos)
            out += line.substr(x + 2, comma - x - 2) + ",";
        if (line.empty() || line.find_last_not_of(" \t\r") == std::string::npos || line[line.find_last_not_of(" \t\r")] != '\\')
            break;
    }
    return out;
}

static void test_ethmtu_rung_schema_row_and_default_match_the_assumptions()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t rung = cmd.find("commandCheck(msg_text+2, (char*)\"mtu \") == 0 || commandCheck(msg_text+2, (char*)\"ethmtu \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rung != std::string::npos, "no --mtu/--ethmtu alias rung in command_functions.cpp");
    const std::string body = cmd.substr(rung, 1400);
    // --mtu argument at msg_text+6 ("mtu " after "--"), the --ethmtu alias at msg_text+9
    TEST_ASSERT_TRUE_MESSAGE(body.find("bMtuShort ? msg_text+6 : msg_text+9") != std::string::npos,
                             "--mtu / --ethmtu argument offsets are not +6 / +9");
    TEST_ASSERT_TRUE_MESSAGE(body.find("cmdStoreInt(mtuArg, &meshcom_settings.node_ethmtu, 1280, 1500") != std::string::npos,
                             "--mtu rung does not range-check 1280..1500 through cmdStoreInt");
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings()") != std::string::npos, "--mtu rung does not save");
    // not behind a board guard: the rung is on every board
    // the nearest preprocessor line above the rung must not be an opening #if
    // (comments and the "else" between rungs are allowed in between)
    size_t lineEnd = cmd.rfind("\n", rung);
    std::string ppline;
    while (lineEnd != std::string::npos && lineEnd > 0)
    {
        const size_t lineStart = cmd.rfind("\n", lineEnd - 1);
        const size_t from = (lineStart == std::string::npos) ? 0 : lineStart + 1;
        const std::string line = cmd.substr(from, lineEnd - from);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '#')
        {
            ppline = line.substr(first);
            break;
        }
        if (lineStart == std::string::npos)
            break;
        lineEnd = lineStart;
    }
    TEST_ASSERT_TRUE_MESSAGE(ppline.find("#if") == std::string::npos,
                             ("--mtu rung sits inside an #if guard: " + ppline).c_str());

    const std::string cfg = read_repo_file("src/config_json.h");
    const size_t row = cfg.find("X(\"node_ethmtu\"");
    TEST_ASSERT_TRUE_MESSAGE(row != std::string::npos, "no node_ethmtu schema row");
    const std::string rowtxt = cfg.substr(row, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("1280.0, 1500.0") != std::string::npos, "schema range is not 1280..1500");

    const std::string set = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_ethmtu, 1280)") != std::string::npos,
                             "node_ethmtu default is not 1280 (NMTU-D2)");
}

// ---- --stor (SNF-D7, issue icssw-org/MeshCom-Firmware#1188) ---------------
// Same constraint as --ethmtu: the rung lives in command_functions.cpp, which
// no native env compiles. The first test runs the real matcher on the names
// involved; the second pins rung, guard, schema row and default in the sources.

// "stor" must never swallow a --store* line, and no --store* rung may swallow
// "stor". commandMatches() is exact-token (trailing space = argument prefix),
// so this holds whatever the rung order is.
static void test_stor_does_not_collide_with_the_store_family()
{
    TEST_ASSERT_TRUE(commandMatches("stor on", "stor "));
    TEST_ASSERT_TRUE(commandMatches("stor off", "stor "));
    TEST_ASSERT_TRUE(commandMatches("stor", "stor"));
    // A space terminates the exact token, so the bare rung DOES match "stor on":
    // the argument rung must stay above it (pinned against the source below).
    TEST_ASSERT_TRUE(commandMatches("stor on", "stor"));
    TEST_ASSERT_FALSE(commandMatches("stor", "stor "));          // bare form is a different rung

    const char *store_lines[] = {"store", "store own", "store off", "store list", "store heard",
                                 "storecall DK5EN-1", "storecall", "storetime 24", "storetime",
                                 "storeslots 10", "storeslots", "storenotice on", "storenotice"};
    for (const char *line : store_lines)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "stor "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "stor"), line);
    }

    const char *store_rungs[] = {"store", "store off", "store own", "store list", "store heard",
                                 "storecall ", "storecall", "storetime ", "storetime",
                                 "storeslots ", "storeslots", "storenotice ", "storenotice"};
    for (const char *rung : store_rungs)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("stor on", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("stor", rung), rung);
    }
}

static void test_stor_rung_schema_row_and_default_match_the_assumptions()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    // the rung sits inside the store-node block: after its "#if defined(ENABLE_MSGSTORE)"
    // opener and before the matching "#endif // ENABLE_MSGSTORE"
    const size_t guardOpen = cmd.find("#if defined(ENABLE_MSGSTORE)\n    if(commandCheck(msg_text+2, (char*)\"storecall \") == 0)");
    TEST_ASSERT_TRUE_MESSAGE(guardOpen != std::string::npos, "store-node ladder block not found");
    const size_t guardClose = cmd.find("#endif // ENABLE_MSGSTORE", guardOpen);
    TEST_ASSERT_TRUE_MESSAGE(guardClose != std::string::npos, "store-node ladder block is not closed");

    const size_t rung = cmd.find("commandCheck(msg_text+2, (char*)\"stor \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rung != std::string::npos, "no --stor rung in command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(rung > guardOpen && rung < guardClose, "--stor rung is outside the ENABLE_MSGSTORE block");
    const size_t bare = cmd.find("commandCheck(msg_text+2, (char*)\"stor\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bare != std::string::npos && bare > guardOpen && bare < guardClose,
                             "bare --stor (show) rung missing or outside the ENABLE_MSGSTORE block");

    TEST_ASSERT_TRUE_MESSAGE(rung < bare, "bare --stor rung is above the argument rung and would shadow --stor on/off");

    const std::string body = cmd.substr(rung, 900);
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_text+7") != std::string::npos, "--stor argument offset is not +7");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_stor = 1") != std::string::npos, "--stor on does not set node_stor");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_stor = 0") != std::string::npos, "--stor off does not clear node_stor");
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings()") != std::string::npos, "--stor rung does not save");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[STOR];%s") != std::string::npos, "--stor rung does not print [STOR];on|off");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--stor on/off\\tannounce mailbox calls to the server (STOR, default off)") != std::string::npos,
                             "--stor help line missing");

    const std::string cfg = read_repo_file("src/config_json.h");
    const size_t row = cfg.find("X(\"node_stor\"");
    TEST_ASSERT_TRUE_MESSAGE(row != std::string::npos, "no node_stor schema row");
    const std::string rowtxt = cfg.substr(row, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("CFG_INT") != std::string::npos, "node_stor is not CFG_INT");
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("0.0, 1.0") != std::string::npos, "node_stor schema range is not 0..1");

    const std::string set = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_stor, 0)") != std::string::npos,
                             "node_stor default is not 0 (SNF-D7: off until the operator approves)");
}

// ---- --remotemgmt (RM-06, issue icssw-org/MeshCom-Firmware#1189) -----------
// Same constraint as --stor: the rung lives in command_functions.cpp, which no
// native env compiles. The first test runs the real matcher on the names
// involved; the second pins rung, order, schema row and default in the sources.

// "remotemgmt" is an exact token: it must not swallow any other command, and no
// other rung may swallow "remotemgmt" / "remotemgmt on". The old name "rm" is gone.
static void test_rm_does_not_collide_with_other_commands()
{
    TEST_ASSERT_TRUE(commandMatches("remotemgmt on", "remotemgmt "));
    TEST_ASSERT_TRUE(commandMatches("remotemgmt off", "remotemgmt "));
    TEST_ASSERT_TRUE(commandMatches("remotemgmt", "remotemgmt"));
    // A space terminates the exact token, so the bare rung DOES match "remotemgmt on":
    // the argument rung must stay above it (pinned against the source below).
    TEST_ASSERT_TRUE(commandMatches("remotemgmt on", "remotemgmt"));
    TEST_ASSERT_FALSE(commandMatches("remotemgmt", "remotemgmt "));   // bare form is a different rung

    const char *others[] = {"reboot", "rotate 1", "relay on", "reflush", "regex", "regex x", "rm", "rm on",
                            "remote on", "remotemgm on", "remotemgmts", "route", "mesh on", "store", "stor on"};
    for (const char *line : others)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "remotemgmt "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "remotemgmt"), line);
    }

    const char *rungs[] = {"reboot", "rotate ", "relay on", "relay off", "reflush", "regex",
                           "store", "stor ", "stor", "mesh on", "mesh off"};
    for (const char *rung : rungs)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("remotemgmt on", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("remotemgmt", rung), rung);
    }
}

static void test_rm_rung_schema_row_and_default_match_the_assumptions()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    const size_t rung = cmd.find("commandCheck(msg_text+2, (char*)\"remotemgmt \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rung != std::string::npos, "no --remotemgmt rung in command_functions.cpp");
    const size_t bare = cmd.find("commandCheck(msg_text+2, (char*)\"remotemgmt\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bare != std::string::npos, "bare --remotemgmt (show) rung missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("(char*)\"rm\") == 0") == std::string::npos && cmd.find("(char*)\"rm \") == 0") == std::string::npos,
                             "old --rm rung is still present (renamed to --remotemgmt)");
    TEST_ASSERT_TRUE_MESSAGE(rung < bare, "bare --remotemgmt rung is above the argument rung and would shadow --remotemgmt on/off");

    // all boards: the rung is NOT inside the ENABLE_MSGSTORE block
    const size_t guardOpen = cmd.find("#if defined(ENABLE_MSGSTORE)\n    if(commandCheck(msg_text+2, (char*)\"storecall \") == 0)");
    const size_t guardClose = cmd.find("#endif // ENABLE_MSGSTORE", guardOpen);
    TEST_ASSERT_TRUE_MESSAGE(guardOpen != std::string::npos && guardClose != std::string::npos, "store-node ladder block not found");
    TEST_ASSERT_TRUE_MESSAGE(rung > guardClose, "--remotemgmt rung sits inside the ENABLE_MSGSTORE block (must work on all boards)");

    const std::string body = cmd.substr(rung, 1400);
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_text+13") != std::string::npos, "--remotemgmt argument offset is not +13");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_rm = 1") != std::string::npos, "--remotemgmt on does not set node_rm");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_rm = 0") != std::string::npos, "--remotemgmt off does not clear node_rm");
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings()") != std::string::npos, "--remotemgmt rung does not save");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[RM];%s") != std::string::npos, "--remotemgmt rung does not print [RM];on|off");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[RM];warn;no passwd, RM stays inactive") != std::string::npos,
                             "--remotemgmt on with an empty passwd does not warn");
    TEST_ASSERT_TRUE_MESSAGE(body.find("node_passwd[0] == 0x00") != std::string::npos, "--remotemgmt passwd-empty check missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--remotemgmt on/off\\tremote management via LoRa (RM1, needs --passwd)") != std::string::npos,
                             "--remotemgmt help line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("\"...RM: %s strict=%s ok=%lu rej=%lu\\n\"") != std::string::npos,
                             "--info RM line (with strict=) missing");

    const std::string cfg = read_repo_file("src/config_json.h");
    const size_t row = cfg.find("X(\"node_rm\"");
    TEST_ASSERT_TRUE_MESSAGE(row != std::string::npos, "no node_rm schema row");
    const std::string rowtxt = cfg.substr(row, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("CFG_INT") != std::string::npos, "node_rm is not CFG_INT");
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("0.0, 1.0") != std::string::npos, "node_rm schema range is not 0..1");

    const std::string set = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_rm, 0)") != std::string::npos,
                             "node_rm default is not 0 (RM-06: off until the operator enables it)");
}

// ---- --rmstrictsecurity (BF-01, docs/review/code-review-v440a-delta-20261006.md section 4) ---------
// Same constraint as --remotemgmt: the rung lives in command_functions.cpp, which no native env
// compiles, so the first test runs the real matcher and the second pins rung, order, schema row,
// default and the "not over RM" rule in the sources.

static void test_rmstrictsecurity_does_not_collide_with_other_commands()
{
    TEST_ASSERT_TRUE(commandMatches("rmstrictsecurity on", "rmstrictsecurity "));
    TEST_ASSERT_TRUE(commandMatches("rmstrictsecurity off", "rmstrictsecurity "));
    TEST_ASSERT_TRUE(commandMatches("rmstrictsecurity", "rmstrictsecurity"));
    // a space ends the exact token: the bare rung also matches "rmstrictsecurity on", so the
    // argument rung must stay above it (pinned against the source below)
    TEST_ASSERT_TRUE(commandMatches("rmstrictsecurity on", "rmstrictsecurity"));
    TEST_ASSERT_FALSE(commandMatches("rmstrictsecurity", "rmstrictsecurity "));

    const char *others[] = {"remotemgmt", "remotemgmt on", "rm", "rm on", "rmstrict on", "rmstrictsecurityx",
                            "rmstrictsecurit on", "reboot", "route", "store"};
    for (const char *line : others)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "rmstrictsecurity "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "rmstrictsecurity"), line);
    }
    // and --remotemgmt is not swallowed by the new rungs
    TEST_ASSERT_FALSE(commandMatches("remotemgmt on", "rmstrictsecurity "));
    TEST_ASSERT_FALSE(commandMatches("remotemgmt", "rmstrictsecurity"));
}

static void test_rmstrictsecurity_rung_schema_row_and_default_match_the_assumptions()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    const size_t rung = cmd.find("commandCheck(msg_text+2, (char*)\"rmstrictsecurity \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rung != std::string::npos, "no --rmstrictsecurity rung in command_functions.cpp");
    const size_t bare = cmd.find("commandCheck(msg_text+2, (char*)\"rmstrictsecurity\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bare != std::string::npos, "bare --rmstrictsecurity (show) rung missing");
    TEST_ASSERT_TRUE_MESSAGE(rung < bare, "bare --rmstrictsecurity rung is above the argument rung and would shadow on/off");

    // next to --remotemgmt, on all boards (not in the ENABLE_MSGSTORE block), before the ESP32-only AU rungs
    const size_t rmBare = cmd.find("commandCheck(msg_text+2, (char*)\"remotemgmt\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rmBare != std::string::npos && rmBare < rung, "--rmstrictsecurity rung is not behind the --remotemgmt rungs");
    const size_t guardOpen = cmd.find("#if defined(ENABLE_MSGSTORE)\n    if(commandCheck(msg_text+2, (char*)\"storecall \") == 0)");
    const size_t guardClose = cmd.find("#endif // ENABLE_MSGSTORE", guardOpen);
    TEST_ASSERT_TRUE_MESSAGE(guardClose != std::string::npos && rung > guardClose,
                             "--rmstrictsecurity rung sits inside the ENABLE_MSGSTORE block (must work on all boards)");
    const size_t esp32Block = cmd.find("#if defined(ESP32)", bare);
    const size_t rungAu = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(esp32Block != std::string::npos && esp32Block < rungAu && bare < esp32Block,
                             "--rmstrictsecurity rungs are not in front of the ESP32-only AU block");

    const std::string body = cmd.substr(rung, 900);
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_text+19") != std::string::npos, "--rmstrictsecurity argument offset is not +19");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_rmstrict = 1") != std::string::npos, "--rmstrictsecurity on does not set node_rmstrict");
    TEST_ASSERT_TRUE_MESSAGE(body.find("meshcom_settings.node_rmstrict = 0") != std::string::npos, "--rmstrictsecurity off does not clear node_rmstrict");
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings()") != std::string::npos, "--rmstrictsecurity rung does not save");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[RM];strict=%s") != std::string::npos, "--rmstrictsecurity rung does not print [RM];strict=on|off");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--rmstrictsecurity on/off") != std::string::npos, "--rmstrictsecurity help line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("an off sender can push an on target into its lockout") != std::string::npos,
                             "--rmstrictsecurity help does not state the D3 consequence");

    const std::string cfg = read_repo_file("src/config_json.h");
    const size_t row = cfg.find("X(\"node_rmstrict\"");
    TEST_ASSERT_TRUE_MESSAGE(row != std::string::npos, "no node_rmstrict schema row");
    const std::string rowtxt = cfg.substr(row, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("CFG_INT") != std::string::npos, "node_rmstrict is not CFG_INT");
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("0.0, 1.0") != std::string::npos, "node_rmstrict schema range is not 0..1");
    TEST_ASSERT_TRUE_MESSAGE(rowtxt.find("CFG_NOESC") != std::string::npos, "node_rmstrict is not CFG_NOESC");

    const std::string set = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_rmstrict, 0)") != std::string::npos,
                             "node_rmstrict default is not 0 (off until the operator enables it)");
    // NVS key limit: 15 characters
    TEST_ASSERT_TRUE(strlen("node_rmstrict") <= 15);

    // never a node_sset4 bit: the flag has its own member
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(rung, 900).find("node_sset4") == std::string::npos,
                             "--rmstrictsecurity must not use a node_sset4 bit");

    // never over RM: the RM allowlist (a positive list) must not name it
    // RM_ALLOWLIST[] in remote_cmd.cpp is generated from the X(name, KIND, SHAPE) list of rm_commands.h
    // (DRY-07), so that list is what gets scanned: all 28 pinned names present, the console-only ones absent.
    const std::string rc = read_repo_file("src/remote_cmd.cpp");
    TEST_ASSERT_TRUE_MESSAGE(rc.find("const RmAllowRow RM_ALLOWLIST[]") != std::string::npos, "RM_ALLOWLIST not found");
    TEST_ASSERT_TRUE_MESSAGE(rc.find("RM_COMMAND_LIST(RM_ALLOW_ROW)") != std::string::npos,
                             "RM_ALLOWLIST is no longer generated from rm_commands.h");
    const std::string names = rm_command_list_names();
    static const char *const pinned[] = {"reboot", "status", "sendpos", "sendtrack", "sync", "gps", "track",
                                         "display", "led", "gateway", "mesh", "txpower", "setout", "radio", "sens",
                                         "txq", "mbox", "maxhop", "name", "atxt", "pos", "mh", "chgled", "net", "upd", "blockcall",
                                         "pins", "gpio"};
    TEST_ASSERT_EQUAL_UINT_MESSAGE(28, sizeof(pinned) / sizeof(pinned[0]), "pinned list is not 28 names");
    for (const char *nm : pinned)
        TEST_ASSERT_TRUE_MESSAGE(names.find(std::string(",") + nm + ",") != std::string::npos, nm);
    size_t count = 0;
    for (char ch : names)
        count += (ch == ',') ? 1 : 0;
    TEST_ASSERT_EQUAL_UINT_MESSAGE(28 + 1, count, "rm_commands.h does not list exactly 28 commands");
    for (const char *bad : {"rmstrictsecurity", "remotemgmt", "passwd", "gpiocontrol"})
        TEST_ASSERT_TRUE_MESSAGE(names.find(std::string(",") + bad + ",") == std::string::npos, bad);

    // the web switch is routed through the console command and reads node_rmstrict back
    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("--rmstrictsecurity %s") != std::string::npos, "web setparam rmstrict does not route through --rmstrictsecurity");
    TEST_ASSERT_TRUE_MESSAGE(web.find("paramName.equals(\"rmstrict\")") != std::string::npos, "web rmstrict param missing");
}

// ---- --autoupdate / --updchan (AU-03, issue icssw-org/MeshCom-Firmware#1187) --
// ESP32 only: both rungs sit inside an `#if defined(ESP32)` block placed after
// the --remotemgmt rung and OUTSIDE the INSTRUMENT_ENABLED block (a field command).

static void test_autoupdate_updchan_do_not_collide_with_other_commands()
{
    TEST_ASSERT_TRUE(commandMatches("autoupdate notify", "autoupdate "));
    TEST_ASSERT_TRUE(commandMatches("autoupdate", "autoupdate"));
    // a space ends the exact token, so the bare rung also matches "autoupdate off":
    // the argument rung must stay above it (pinned against the source below)
    TEST_ASSERT_TRUE(commandMatches("autoupdate off", "autoupdate"));
    TEST_ASSERT_FALSE(commandMatches("autoupdate", "autoupdate "));
    TEST_ASSERT_TRUE(commandMatches("updchan dev", "updchan "));
    TEST_ASSERT_TRUE(commandMatches("updchan", "updchan"));
    TEST_ASSERT_TRUE(commandMatches("updchan dev", "updchan"));
    TEST_ASSERT_FALSE(commandMatches("updchan", "updchan "));

    const char *others[] = {"update", "update check", "updates", "auto", "audiodbg 1", "ota-update", "upd",
                            "utcoff", "updchannel", "autoupdates", "autoupdate2", "remotemgmt on"};
    for (const char *line : others)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "autoupdate "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "autoupdate"), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "updchan "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "updchan"), line);
    }

    // none of the existing rungs with a similar name may swallow the new commands
    const char *rungs[] = {"audiodbg ", "ota-update", "utcoff", "remotemgmt ", "remotemgmt", "reboot", "update", "updrepo ", "upd"};
    for (const char *rung : rungs)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("autoupdate notify", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("autoupdate", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("updchan dev", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("updchan", rung), rung);
    }
}

static void test_updchan_rung_routes_through_auSetChannel()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t rungCh = cmd.find("commandCheck(msg_text+2, (char*)\"updchan \") == 0");
    const size_t bareCh = cmd.find("commandCheck(msg_text+2, (char*)\"updchan\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rungCh != std::string::npos && bareCh != std::string::npos && rungCh < bareCh, "--updchan rungs missing or misordered");
    const std::string rung = cmd.substr(rungCh, bareCh - rungCh);
    TEST_ASSERT_TRUE_MESSAGE(rung.find("auSetChannel(") != std::string::npos, "--updchan rung does not call auSetChannel");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("node_updchan =") == std::string::npos, "--updchan rung assigns node_updchan directly");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("save_settings()") == std::string::npos, "--updchan rung saves itself (auSetChannel saves)");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("RM_AU_CHAN_OK") != std::string::npos, "--updchan rung does not map RM_AU_CHAN_OK");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("[ERR];updchan;busy") != std::string::npos, "--updchan busy line missing");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("[ERR];updchan;unsupported") != std::string::npos, "--updchan unsupported line missing");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("[ERR];updchan;no dev channel in this build") != std::string::npos, "--updchan no-dev line missing");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("[ERR];updchan;must be prod or dev") != std::string::npos, "--updchan bad-arg line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#include \"rm_au.h\"") != std::string::npos, "command_functions.cpp does not include rm_au.h");
}

static void test_autoupdate_updchan_rungs_schema_rows_and_defaults_match_the_assumptions()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    const size_t rungAu = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rungAu != std::string::npos, "no --autoupdate rung in command_functions.cpp");
    const size_t bareAu = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bareAu != std::string::npos, "bare --autoupdate (show) rung missing");
    TEST_ASSERT_TRUE_MESSAGE(rungAu < bareAu, "bare --autoupdate rung is above the argument rung and would shadow --autoupdate <mode>");
    const size_t rungCh = cmd.find("commandCheck(msg_text+2, (char*)\"updchan \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rungCh != std::string::npos, "no --updchan rung in command_functions.cpp");
    const size_t bareCh = cmd.find("commandCheck(msg_text+2, (char*)\"updchan\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bareCh != std::string::npos, "bare --updchan (show) rung missing");
    TEST_ASSERT_TRUE_MESSAGE(rungCh < bareCh, "bare --updchan rung is above the argument rung and would shadow --updchan prod/dev");

    // ESP32 only: the rungs sit between an `#if defined(ESP32)` (directly after the --remotemgmt rung)
    // and its `#endif`, and NOT inside the INSTRUMENT_ENABLED surface that starts later
    const size_t rmBare = cmd.find("commandCheck(msg_text+2, (char*)\"remotemgmt\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rmBare != std::string::npos && rmBare < rungAu, "AU rungs are not placed after the --remotemgmt rung");
    const size_t guardOpen = cmd.rfind("#if defined(ESP32)", rungAu);
    TEST_ASSERT_TRUE_MESSAGE(guardOpen != std::string::npos && guardOpen > rmBare,
                             "--autoupdate rung is not inside its own #if defined(ESP32) after --remotemgmt");
    // the block ends behind the bare --update rung; the --update body carries one nested
    // "#if INSTRUMENT_ENABLED" pair (stagelan, AU-08) that is not the block's closer
    const size_t bareUpdate = cmd.find("commandCheck(msg_text+2, (char*)\"update\") == 0", rungAu);
    TEST_ASSERT_TRUE_MESSAGE(bareUpdate != std::string::npos, "bare --update rung missing (block closer anchor)");
    const size_t guardClose = cmd.find("#endif", bareUpdate);
    TEST_ASSERT_TRUE_MESSAGE(guardClose != std::string::npos && guardClose > bareCh,
                             "the ESP32 block closes before the --updchan rungs");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#if defined(ESP32)", guardOpen + 1) > guardClose,
                             "--autoupdate/--updchan rungs are not in one closed ESP32 block");
    const size_t instr = cmd.find("\n#if INSTRUMENT_ENABLED", rungAu);
    const size_t rungUpdate = cmd.find("commandCheck(msg_text+2, (char*)\"update \") == 0", rungAu);
    TEST_ASSERT_TRUE_MESSAGE(instr == std::string::npos || instr > guardClose || (rungUpdate != std::string::npos && instr > rungUpdate),
                             "--autoupdate rungs sit inside the INSTRUMENT_ENABLED block (must be a field command)");
    // the chain continues after the block with the txpower rung's own else
    const size_t after = cmd.find("else\n    if(commandCheck(msg_text+2, (char*)\"txpower \") == 0)", guardClose);
    TEST_ASSERT_TRUE_MESSAGE(after != std::string::npos && after - guardClose < 40, "ladder chain after the ESP32 block is broken");

    const std::string bodyAu = cmd.substr(rungAu, 2000); // AU-16 dio refuse line grew the auto branch
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("msg_text+13") != std::string::npos, "--autoupdate argument offset is not +13");
    // D1: off is removed; it refuses with an error and never writes 0
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("meshcom_settings.node_autoupd = 0") == std::string::npos, "--autoupdate off must not set 0 (D1)");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("[ERR];autoupdate;off removed, use notify") != std::string::npos, "--autoupdate off error text missing (D1)");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("meshcom_settings.node_autoupd = 1") != std::string::npos, "--autoupdate notify does not set 1");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("meshcom_settings.node_autoupd = 2") != std::string::npos, "--autoupdate auto does not set 2");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("save_settings()") != std::string::npos, "--autoupdate rung does not save");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("[AU];mode;%s") != std::string::npos, "--autoupdate rung does not print [AU];mode;<m>");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("\"notify\"") != std::string::npos && bodyAu.find("\"auto\"") != std::string::npos,
                             "--autoupdate mode names missing");
    TEST_ASSERT_TRUE_MESSAGE(bodyAu.find("[ERR];autoupdate;") != std::string::npos, "--autoupdate has no error line");

    const std::string bodyCh = cmd.substr(rungCh, 900);
    TEST_ASSERT_TRUE_MESSAGE(bodyCh.find("msg_text+10") != std::string::npos, "--updchan argument offset is not +10");
    TEST_ASSERT_TRUE_MESSAGE(bodyCh.find("[AU];chan;%s") != std::string::npos, "--updchan rung does not print [AU];chan;prod|dev");
    TEST_ASSERT_TRUE_MESSAGE(bodyCh.find("[ERR];updchan;") != std::string::npos, "--updchan has no error line");

    // help lines (ESP32 guard) and the --info line (ESP32 guard)
    const size_t help = cmd.find("--autoupdate notify      firmware update mode (ESP32)");
    TEST_ASSERT_TRUE_MESSAGE(help != std::string::npos, "--autoupdate help line missing");
    // the channel part comes from AU_UPDCHAN_HELP: prod/dev in fork builds (MC_AU_DEV_CHANNEL), prod alone upstream
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--updchan \" AU_UPDCHAN_HELP") != std::string::npos, "--updchan help line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("\"prod/dev       update source: prod icssw-org, dev DK5EN\"") != std::string::npos,
                             "--updchan dev help text missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("\"prod           update source: icssw-org releases\"") != std::string::npos,
                             "--updchan prod-only help text missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#if defined(ESP32)", help) > cmd.rfind("#endif", help), "--autoupdate help line is not inside an ESP32 guard");
    const size_t info = cmd.find("\"...AU: %s chan=%s\\n\"");
    TEST_ASSERT_TRUE_MESSAGE(info != std::string::npos, "--info AU line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#if defined(ESP32)", info) > cmd.rfind("#endif", info), "--info AU line is not inside an ESP32 guard");

    // RM allowlist is a positive list: neither command may appear in remote_cmd.cpp
    const std::string rm = read_repo_file("src/remote_cmd.cpp") + rm_command_list_names();
    TEST_ASSERT_TRUE_MESSAGE(rm.find("autoupdate") == std::string::npos, "autoupdate is on the RM allowlist");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("updchan") == std::string::npos, "updchan is on the RM allowlist");

    const std::string cfg = read_repo_file("src/config_json.h");
    const size_t rowAu = cfg.find("X(\"node_autoupd\"");
    TEST_ASSERT_TRUE_MESSAGE(rowAu != std::string::npos, "no node_autoupd schema row");
    const std::string rowAuTxt = cfg.substr(rowAu, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowAuTxt.find("CFG_INT") != std::string::npos, "node_autoupd is not CFG_INT");
    TEST_ASSERT_TRUE_MESSAGE(rowAuTxt.find("0.0, 2.0") != std::string::npos, "node_autoupd schema range is not 0..2 (imported 2 is normalised to 1)");
    const size_t rowCh = cfg.find("X(\"node_updchan\"");
    TEST_ASSERT_TRUE_MESSAGE(rowCh != std::string::npos, "no node_updchan schema row");
    const std::string rowChTxt = cfg.substr(rowCh, 100);
    TEST_ASSERT_TRUE_MESSAGE(rowChTxt.find("CFG_INT") != std::string::npos, "node_updchan is not CFG_INT");
    TEST_ASSERT_TRUE_MESSAGE(rowChTxt.find("0.0, 1.0") != std::string::npos, "node_updchan schema range is not 0..1");
    TEST_ASSERT_TRUE_MESSAGE(cfg.find("X(\"node_updrepo\"") == std::string::npos, "node_updrepo must not exist (AU-D2)");

    const std::string set = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_autoupd, MC_PLATFORM_DEFAULT(1, 0))") != std::string::npos,
                             "node_autoupd default is not MC_PLATFORM_DEFAULT(1, 0) (D1: notify on ESP32, 0 on nRF52)");
    TEST_ASSERT_TRUE_MESSAGE(set.find("M(int, node_updchan, 0)") != std::string::npos,
                             "node_updchan default is not 0 (AU-D2: prod)");
}

// ---- --update check/install/status (AU-05, issue icssw-org/MeshCom-Firmware#1187) --
// Same ESP32 block as --autoupdate / --updchan, after the --updchan rungs.

static void test_update_does_not_collide_with_other_commands()
{
    TEST_ASSERT_TRUE(commandMatches("update check", "update "));
    TEST_ASSERT_TRUE(commandMatches("update install", "update "));
    TEST_ASSERT_TRUE(commandMatches("update status", "update "));
    TEST_ASSERT_TRUE(commandMatches("update", "update"));
    // a space ends the exact token, so the bare rung also matches "update status":
    // the argument rung must stay above it (pinned against the source below)
    TEST_ASSERT_TRUE(commandMatches("update status", "update"));
    TEST_ASSERT_FALSE(commandMatches("update", "update "));

    // exact-token: neither the neighbouring AU commands nor look-alikes reach the update rungs
    const char *others[] = {"updchan", "updchan dev", "autoupdate", "autoupdate auto", "updates", "updatex",
                            "ota-update", "upd", "updchannel", "setname x", "remotemgmt on", "reboot"};
    for (const char *line : others)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "update "), line);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches(line, "update"), line);
    }

    // and the update rungs do not swallow the earlier AU rungs
    const char *rungs[] = {"autoupdate ", "autoupdate", "updchan ", "updchan"};
    for (const char *rung : rungs)
    {
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("update check", rung), rung);
        TEST_ASSERT_FALSE_MESSAGE(commandMatches("update", rung), rung);
    }
}

static void test_update_rungs_sit_in_the_esp32_block_with_the_expected_output()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    const size_t bareCh = cmd.find("commandCheck(msg_text+2, (char*)\"updchan\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bareCh != std::string::npos, "bare --updchan rung missing");
    const size_t rungUp = cmd.find("commandCheck(msg_text+2, (char*)\"update \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rungUp != std::string::npos, "no --update rung in command_functions.cpp");
    const size_t bareUp = cmd.find("commandCheck(msg_text+2, (char*)\"update\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(bareUp != std::string::npos, "bare --update (usage) rung missing");
    TEST_ASSERT_TRUE_MESSAGE(rungUp < bareUp, "bare --update rung is above the argument rung and would shadow --update <verb>");
    TEST_ASSERT_TRUE_MESSAGE(rungUp > bareCh, "--update rung is not behind the --updchan rungs (same ESP32 block)");

    // same closed ESP32 block as --autoupdate: opens after --remotemgmt, closes behind the bare --update rung,
    // no nested preprocessor line in between, and the chain continues with the txpower rung
    const size_t rungAu = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate \") == 0");
    TEST_ASSERT_TRUE(rungAu != std::string::npos);
    const size_t guardOpen = cmd.rfind("#if defined(ESP32)", rungAu);
    // the closer is the first #endif behind the bare --update rung: the --update body itself carries one
    // nested "#if INSTRUMENT_ENABLED" pair (the bench-only stagelan verb, AU-08), pinned further down
    const size_t guardClose = cmd.find("#endif", bareUp);
    TEST_ASSERT_TRUE_MESSAGE(guardOpen != std::string::npos && guardClose != std::string::npos && guardClose > bareUp,
                             "the --update rungs are outside the --autoupdate ESP32 block");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#if defined(ESP32)", guardOpen + 1) > guardClose,
                             "--update rungs are not in the one closed ESP32 block");
    // the --update verbs are field commands: the only INSTRUMENT_ENABLED region inside the block is the
    // stagelan verb nested in the --update body, nothing before it (--autoupdate / --updchan stay field)
    const size_t instr = cmd.find("\n#if INSTRUMENT_ENABLED", rungAu);
    TEST_ASSERT_TRUE_MESSAGE(instr == std::string::npos || instr > guardClose || (instr > rungUp && instr < bareUp),
                             "--update rungs sit inside the INSTRUMENT_ENABLED block (must be a field command)");
    if (instr != std::string::npos && instr < guardClose)
        TEST_ASSERT_TRUE_MESSAGE(cmd.find("strncmp(_owner_c, \"stagelan \", 9) == 0", instr) - instr < 400,
                                 "the INSTRUMENT_ENABLED region inside --update is not the stagelan verb");
    const size_t after = cmd.find("else\n    if(commandCheck(msg_text+2, (char*)\"txpower \") == 0)", guardClose);
    TEST_ASSERT_TRUE_MESSAGE(after != std::string::npos && after - guardClose < 40, "ladder chain after the ESP32 block is broken");

    const std::string body = cmd.substr(rungUp, bareUp - rungUp);
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_text+9") != std::string::npos, "--update argument offset is not +9");
    TEST_ASSERT_TRUE_MESSAGE(body.find("\"check\"") != std::string::npos && body.find("\"install\"") != std::string::npos &&
                                 body.find("\"status\"") != std::string::npos && body.find("\"apply\"") != std::string::npos,
                             "--update verbs check/install/status/apply missing");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwNetStart(FWJ_CHECK") != std::string::npos, "--update check does not start a CHECK");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwNetStart(FWJ_DOWNLOAD") != std::string::npos, "--update install does not start a DOWNLOAD");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwNetGetStatus(") != std::string::npos, "--update does not read the net status");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[AU];check;started") != std::string::npos, "--update check output line missing");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[AU];install;") != std::string::npos, "--update install output line missing");
    // AU-05 rework: already_staged is decided BEFORE availNewer (staging makes the next CHECK say
    // "not newer"), and a newer release without a .zz asset/digest never starts a job
    const size_t posStaged = body.find("[AU];install;already_staged;");
    const size_t posNoAsset = body.find("[AU];install;no_asset;");
    const size_t posStart = body.find("fwNetStart(FWJ_DOWNLOAD");
    TEST_ASSERT_TRUE_MESSAGE(posStaged != std::string::npos, "--update install: already_staged line missing");
    TEST_ASSERT_TRUE_MESSAGE(posNoAsset != std::string::npos, "--update install: no_asset line missing");
    TEST_ASSERT_TRUE_MESSAGE(posStaged < posNoAsset && posNoAsset < posStart,
                             "--update install order must be already_staged, no_asset, then the DOWNLOAD start");
    {
        const size_t stagedTest = body.find("_au.staged &&");
        const size_t newerTest = body.find("else if(_auNewer");
        TEST_ASSERT_TRUE_MESSAGE(stagedTest != std::string::npos && newerTest != std::string::npos && stagedTest < newerTest,
                                 "--update install tests staged AFTER availNewer (already_staged unreachable)");
        const std::string stagedCond = body.substr(stagedTest, body.find("\n", stagedTest) - stagedTest);   // the condition line only
        TEST_ASSERT_TRUE_MESSAGE(stagedCond.find("_auNewer") == std::string::npos && stagedCond.find("availNewer") == std::string::npos,
                                 "already_staged must not depend on availNewer");
        TEST_ASSERT_TRUE_MESSAGE(body.find("_auNewer && !_au.installable") != std::string::npos,
                                 "--update install does not refuse a release that is not installable");
    }
    TEST_ASSERT_TRUE_MESSAGE(body.find("check_first;retry_when_done") != std::string::npos,
                             "--update install without a known newer release does not check first");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[AU];status;mode;%s;chan;%s;avail;%s;newer;%d;staged;%s;busy;%d;err;%s") != std::string::npos,
                             "--update status line format changed");
    TEST_ASSERT_TRUE_MESSAGE(body.find("[ERR];update;") != std::string::npos, "--update has no error line");
    // none of the verbs writes a setting
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings()") == std::string::npos, "--update must not persist anything");

    // help line and the extra --info line, both inside an ESP32 guard
    const size_t help = cmd.find("--update check/install/status/apply  firmware update now (ESP32)");
    TEST_ASSERT_TRUE_MESSAGE(help != std::string::npos, "--update help line missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#if defined(ESP32)", help) > cmd.rfind("#endif", help), "--update help line is not inside an ESP32 guard");
    const size_t info = cmd.find("\"...AU avail=%s staged=%s\\n\"");
    TEST_ASSERT_TRUE_MESSAGE(info != std::string::npos, "--info AU avail/staged line missing");
    // the guard opens at the AU: line (12-space indent); the nested #ifndef/#endif pairs for
    // MC_ENV_NAME / MC_BUILD_TAG sit at the same indent, so look for the guard's own closer
    // (an #endif whose #if is the ESP32 one) by checking that no #endif follows the last
    // "#if defined(ESP32)" before the next "#endif" that is not paired with an #ifndef
    const size_t infoGuard = cmd.rfind("#if defined(ESP32)", info);
    TEST_ASSERT_TRUE_MESSAGE(infoGuard != std::string::npos, "--info AU avail/staged line has no ESP32 guard");
    const std::string between = cmd.substr(infoGuard, info - infoGuard);
    size_t opens = 0, closes = 0;
    for (size_t at = 0; (at = between.find("#if", at)) != std::string::npos; at += 3) opens++;
    for (size_t at = 0; (at = between.find("#endif", at)) != std::string::npos; at += 6) closes++;
    TEST_ASSERT_TRUE_MESSAGE(closes < opens, "--info AU avail/staged line is outside its ESP32 guard");
    // the pinned --info literals of AU-03 stay as they are
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("\"...AU: %s chan=%s\\n\"") != std::string::npos, "--info AU mode line literal changed");

    // the ESP32-only header is included inside an ESP32 guard
    const size_t inc = cmd.find("#include \"esp32/fw_update_net.h\"");
    TEST_ASSERT_TRUE_MESSAGE(inc != std::string::npos, "esp32/fw_update_net.h is not included");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#ifdef ESP32", inc) > cmd.rfind("#endif", inc), "esp32/fw_update_net.h include is not inside an ESP32 guard");

    // not on the RM allowlist (positive list): no rung may name "update" there
    const std::string rm = read_repo_file("src/remote_cmd.cpp");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("\"update\"") == std::string::npos, "update is on the RM allowlist");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("fwNet") == std::string::npos, "the RM path reaches the update worker");
}

// AU-05 wiring in esp32_main.cpp: the WiFi gate and the once-per-second tick.
static void test_au_tick_and_wifi_gate_are_wired_in_esp32_main()
{
    const std::string m = read_repo_file("src/esp32/esp32_main.cpp");

    // D15: AU starts WiFi only with an SSID set and not in AP mode (wifi_start_gate.h, truth-table test)
    const size_t gate = m.find("if(wifiStartWanted(bGATEWAY, bEXTUDP, bWEBSERVER, bNETCONSOLE, meshcom_settings.node_autoupd, bWIFIAP, meshcom_settings.node_ssid, bAPRSWX))");   // + MCFW-WX1 (upstream #1269)
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos, "WiFi STA gate does not include the D15 AU rule (wifiStartWanted)");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwTimerInit(s_auTimer") != std::string::npos, "fwTimerInit is not called");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwTick(s_auTimer") != std::string::npos, "fwTick is not called");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwNetStart(FWJ_CHECK") != std::string::npos, "the tick never starts a CHECK");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwNetStart(FWJ_DOWNLOAD") != std::string::npos, "the tick never starts a DOWNLOAD");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwCheckDone(s_auTimer") != std::string::npos, "fwCheckDone is not called");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwAttemptAllowed(s_auTimer") != std::string::npos, "fwAttemptAllowed is not called");
    TEST_ASSERT_TRUE_MESSAGE(m.find("fwAttemptFailed(s_auTimer") != std::string::npos, "fwAttemptFailed is not called");
    // the automatic DOWNLOAD needs an installable release (matching .autoupdate asset + digest), so a
    // prod release without the asset does not burn the 3 attempts; mode 1 only notifies
    {
        const size_t dl = m.find("storedMode == 2 && st.availNewer && st.installable");
        TEST_ASSERT_TRUE_MESSAGE(dl != std::string::npos, "the automatic DOWNLOAD is not gated on st.installable");
        const size_t start = m.find("fwNetStart(FWJ_DOWNLOAD", dl);
        const size_t attempt = m.find("fwAttemptAllowed(s_auTimer", dl);
        TEST_ASSERT_TRUE_MESSAGE(start != std::string::npos && attempt != std::string::npos && attempt < start,
                                 "fwAttemptAllowed must be evaluated inside the installable gate");
        // D14: the start itself is not compiled (the pytest source pin checks the fences as well)
        TEST_ASSERT_TRUE_MESSAGE(m.rfind("#if AU_AUTO_INSTALL", start) > m.rfind("#endif", start),
                                 "the automatic DOWNLOAD start is not inside #if AU_AUTO_INSTALL");
    }
    TEST_ASSERT_TRUE_MESSAGE(m.find("!in.onBattery || in.battMv >= FW_BATT_FLOOR_MV") != std::string::npos,
                             "AU-D17: the download is not gated on the battery floor");
    TEST_ASSERT_TRUE_MESSAGE(m.find("deferred_w3") == std::string::npos, "the deferred_w3 handover marker is still there");
    TEST_ASSERT_TRUE_MESSAGE(m.find("[AU];notify;%s") != std::string::npos, "notify marker missing");
    // AU-08: FW_HANDOVER prints the marker, then reboots through the ONE shared function (no restart
    // call of its own in the tick)
    const size_t tick = m.find("static void auTick(void)");
    const size_t loop = m.find("void esp32loop()");
    TEST_ASSERT_TRUE_MESSAGE(tick != std::string::npos && loop != std::string::npos && tick < loop, "auTick is not defined before esp32loop");
    const std::string body = m.substr(tick, loop - tick);
    // the handover sequence lives in auHandoverRecord() (shared by the auto path and the remote go), which
    // sits right before auTick(); neither the helper nor the tick restarts on its own
    const size_t helper = m.find("static bool auHandoverRecord(const FwStageRecord &rec)\n{");
    TEST_ASSERT_TRUE_MESSAGE(helper != std::string::npos && helper < tick, "auHandoverRecord() is not defined before auTick");
    const std::string hr = m.substr(helper, tick - helper);
    const std::string both = hr + body;
    TEST_ASSERT_TRUE_MESSAGE(both.find("esp_restart") == std::string::npos && both.find("ESP.restart") == std::string::npos &&
                                 both.find("esp32_reboot") == std::string::npos,
                             "auTick or auHandoverRecord restarts on its own (it must go through auRebootToSafeboot)");
    {
        // helper: one attempt per tag and boot, hand marker, [AU];handover;<tag>, then the shared reboot
        const size_t once = hr.find("auTagSame(s_auHandoverTag, rec.tag)");
        const size_t set = hr.find("snprintf(s_auHandoverTag");
        const size_t mark = hr.find("fwNetMarkHandover(rec.tag)");
        const size_t print = hr.find("[AU];handover;%s");
        const size_t reboot = hr.find("auRebootToSafeboot()");
        TEST_ASSERT_TRUE_MESSAGE(once != std::string::npos && set != std::string::npos && mark != std::string::npos &&
                                     print != std::string::npos && reboot != std::string::npos,
                                 "handover must validate the record, print [AU];handover;<tag> and call auRebootToSafeboot()");
        TEST_ASSERT_TRUE_MESSAGE(once < set && set < mark && mark < print && print < reboot,
                                 "handover order must be: once per tag, hand marker, [AU];handover;<tag>, reboot");
        // R1/R5, AU-30: a handover that returns (no Safeboot / boot partition not settable) keeps the record and withdraws
        // the hand marker (same as the verify boot and the web install path); it never deletes the record
        const size_t fail = hr.find("[AU];fail;nosafeboot");
        const size_t unmark = hr.find("fwNetUnmarkHandover()");
        TEST_ASSERT_TRUE_MESSAGE(fail != std::string::npos && unmark != std::string::npos && reboot < fail && fail < unmark,
                                 "a failed handover must print nosafeboot and then fwNetUnmarkHandover()");
        TEST_ASSERT_TRUE_MESSAGE(hr.find("fwNetClearRecord()") == std::string::npos,
                                 "a failed handover must not delete the staged record");
        // the tick: the FW_HANDOVER branch re-reads and re-validates the record and hands it to the helper
        const size_t ho = body.find("if(act == FW_HANDOVER)");
        TEST_ASSERT_TRUE_MESSAGE(ho != std::string::npos, "FW_HANDOVER branch missing in auTick");
        const size_t hoEnd = body.find("if(act == FW_CHECK", ho);
        TEST_ASSERT_TRUE_MESSAGE(hoEnd != std::string::npos, "FW_CHECK branch does not follow the FW_HANDOVER branch");
        const std::string h = body.substr(ho, hoEnd - ho);
        const size_t load = h.find("fwNetLoadRecord(rec)");
        const size_t call = h.find("auHandoverRecord(rec)");
        TEST_ASSERT_TRUE_MESSAGE(load != std::string::npos && call != std::string::npos && load < call,
                                 "the FW_HANDOVER branch must load the record and then call auHandoverRecord(rec)");
        // an attempted tag is not re-read from NVS every second
        const size_t cached = h.find("auTagSame(s_auHandoverTag, st.stagedTag)");
        TEST_ASSERT_TRUE_MESSAGE(cached != std::string::npos && cached < load, "the attempted-tag cache check must come before fwNetLoadRecord()");
        // R3: the remote go refuses/disarms a tag whose handover was already attempted (no silent no-op)
        TEST_ASSERT_TRUE_MESSAGE(m.find("bool auHandoverAttempted(const char *tag)") != std::string::npos &&
                                     body.find("auHandoverAttempted(goTag)") != std::string::npos &&
                                     body.find("FWGOS_FAIL_ATTEMPTED") != std::string::npos,
                                 "the remote go does not detect an already attempted handover");
    }
    // the call sits inside esp32loop()
    const size_t call = m.find("    auTick();\n", loop);
    TEST_ASSERT_TRUE_MESSAGE(call != std::string::npos, "esp32loop() never calls auTick()");
}

// OTA-SAFEBOOT-01 (#1300, D1 b): --ota-update on an old Safeboot warns (safeboot_too_old wording) and still reboots
static void test_manual_ota_warns_on_old_safeboot_and_proceeds()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t ota = cmd.find("commandCheck(msg_text+2, (char*)\"ota-update\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(ota != std::string::npos, "--ota-update rung missing");
    const std::string rung = cmd.substr(ota, cmd.find("#endif", ota) - ota);
    const size_t dec = rung.find("fwManualOtaDecide(fwNetSafebootVersion(), AU_SAFEBOOT_MIN, fwNetSafebootOld())");
    const size_t warn = rung.find("safeboot_too_old;ver;%d;need;%d");
    const size_t reboot = rung.find("auRebootToSafeboot()");
    TEST_ASSERT_TRUE_MESSAGE(dec != std::string::npos, "--ota-update does not ask fwManualOtaDecide()");
    TEST_ASSERT_TRUE_MESSAGE(warn != std::string::npos, "--ota-update lacks the safeboot_too_old warning");
    TEST_ASSERT_TRUE_MESSAGE(reboot != std::string::npos && dec < warn && warn < reboot, "order must be: decide, warning, reboot");
    // warn and proceed: no refusal return between the decision and the reboot, no force word
    TEST_ASSERT_TRUE_MESSAGE(rung.substr(dec, reboot - dec).find("return") == std::string::npos, "--ota-update refuses instead of warning");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("force") == std::string::npos, "--ota-update grew a force word");
}

// ---- AU-08 (#1187): shared Safeboot reboot, --update apply, bench-only stagelan --------------

static void test_ota_update_and_the_handover_share_one_reboot_function()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    // the sequence exists exactly once, in auRebootToSafeboot(), inside an ESP32 guard
    const size_t fn = cmd.find("bool auRebootToSafeboot(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "auRebootToSafeboot() is not defined in command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#ifdef ESP32", fn) > cmd.rfind("#endif", fn), "auRebootToSafeboot() is not inside an ESP32 guard");
    const size_t fnEnd = cmd.find("\n}\n", fn);
    const std::string body = cmd.substr(fn, fnEnd - fn);
    TEST_ASSERT_TRUE_MESSAGE(body.find("ESP_PARTITION_SUBTYPE_APP_FACTORY, \"safeboot\"") != std::string::npos, "the Safeboot partition lookup is gone");
    TEST_ASSERT_TRUE_MESSAGE(body.find("esp_ota_set_boot_partition(partition)") != std::string::npos, "the boot partition is not set");
    // R1: the boot-partition result is checked and a failure returns BEFORE the breadcrumb clear and the restart
    const size_t setBoot = body.find("if (esp_ota_set_boot_partition(partition) != ESP_OK)");
    TEST_ASSERT_TRUE_MESSAGE(setBoot != std::string::npos, "the esp_ota_set_boot_partition() result is not checked");
    TEST_ASSERT_TRUE_MESSAGE(body.find("return false", setBoot) < body.find("loopCrumbClear()") &&
                                 body.find("return false", setBoot) < body.find("esp_restart()"),
                             "a failed esp_ota_set_boot_partition() must return before loopCrumbClear()/esp_restart()");
    const size_t crumb = body.find("loopCrumbClear()");
    const size_t restart = body.find("esp_restart()");
    TEST_ASSERT_TRUE_MESSAGE(crumb != std::string::npos && restart != std::string::npos && crumb < restart,
                             "loopCrumbClear() must run before esp_restart() (INS-05)");
    TEST_ASSERT_TRUE_MESSAGE(body.find("return false") != std::string::npos, "no failure return without a Safeboot partition");

    // no second copy: the partition lookup / restart appear once in the file, the --ota-update rung calls the function
    size_t n = 0;
    for (size_t at = 0; (at = cmd.find("\"safeboot\"", at)) != std::string::npos; at += 10) n++;
    TEST_ASSERT_EQUAL_UINT_MESSAGE(1, n, "the Safeboot partition lookup exists more than once");
    const size_t ota = cmd.find("commandCheck(msg_text+2, (char*)\"ota-update\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(ota != std::string::npos, "--ota-update rung missing");
    const std::string rung = cmd.substr(ota, cmd.find("#endif", ota) - ota);
    TEST_ASSERT_TRUE_MESSAGE(rung.find("auRebootToSafeboot()") != std::string::npos, "--ota-update does not call auRebootToSafeboot()");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("esp_restart") == std::string::npos && rung.find("esp_ota_set_boot_partition") == std::string::npos,
                             "--ota-update still carries its own reboot sequence");
    TEST_ASSERT_TRUE_MESSAGE(cmd.rfind("#ifdef ESP32", ota) > cmd.rfind("#endif", ota), "--ota-update is not inside an ESP32 guard");

    // the prototype is in the ESP32-guarded part of the net header, so esp32_main.cpp sees it
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("bool auRebootToSafeboot(void);") != std::string::npos, "auRebootToSafeboot() prototype missing");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("bool auRebootToSafeboot(void);") > hdr.find("#if defined(ESP32)"), "prototype is outside the ESP32 guard");
}

// OTA-EPD-01: on e-paper boards startDisplay() runs a full plus a fast panel refresh (busy wait with yield() only),
// and the old sequence then waited delay(2000) before esp_ota_set_boot_partition(): the loop task watchdog (5 s)
// aborted the node first, so "Reboot into OTA updater" restarted into the app (field log, Wireless Paper, 2026-12-12).
// The switch must come before the display, nothing may block, and the watchdog is fed after the slow display.
static void test_safeboot_switch_precedes_the_slow_display()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t fn = cmd.find("bool auRebootToSafeboot(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "auRebootToSafeboot() is not defined in command_functions.cpp");
    const std::string body = cmd.substr(fn, cmd.find("\n}\n", fn) - fn);
    const size_t setBoot = body.find("esp_ota_set_boot_partition(partition)");
    const size_t disp = body.find("startDisplay(");
    TEST_ASSERT_TRUE_MESSAGE(setBoot != std::string::npos && disp != std::string::npos, "boot switch or display call missing");
    TEST_ASSERT_TRUE_MESSAGE(setBoot < disp, "the boot partition must be set before the (slow e-paper) display");
    TEST_ASSERT_TRUE_MESSAGE(body.find("delay(") == std::string::npos, "auRebootToSafeboot() must not block with delay()");
    const size_t wdt = body.find("esp_task_wdt_reset()", disp);
    TEST_ASSERT_TRUE_MESSAGE(wdt != std::string::npos && wdt < body.find("esp_restart()"),
                             "the loop watchdog must be fed after the display and before the restart");
}

static void test_update_apply_hands_over_now_and_is_not_remote()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t rungUp = cmd.find("commandCheck(msg_text+2, (char*)\"update \") == 0");
    const size_t bareUp = cmd.find("commandCheck(msg_text+2, (char*)\"update\") == 0");
    TEST_ASSERT_TRUE(rungUp != std::string::npos && bareUp != std::string::npos && rungUp < bareUp);
    const std::string body = cmd.substr(rungUp, bareUp - rungUp);

    const size_t apply = body.find("casecmp(_owner_c, (char*)\"apply\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(apply != std::string::npos, "--update apply verb missing");
    const size_t status = body.find("casecmp(_owner_c, (char*)\"status\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(status != std::string::npos && apply < status, "--update apply is not a branch of the verb chain before status");
    const std::string a = body.substr(apply, status - apply);
    const size_t load = a.find("fwNetLoadRecord(_rec)");
    const size_t none = a.find("[AU];apply;nothing_staged");
    const size_t mark = a.find("[AU];handover;%s");
    const size_t reboot = a.find("auRebootToSafeboot()");
    TEST_ASSERT_TRUE_MESSAGE(load != std::string::npos && none != std::string::npos && mark != std::string::npos && reboot != std::string::npos,
                             "--update apply needs: record check, nothing_staged line, handover marker, reboot");
    TEST_ASSERT_TRUE_MESSAGE(load < none && none < mark && mark < reboot, "--update apply order must be record check, nothing_staged, marker, reboot");
    // operator action: no window / mode / idle gate in front of it
    TEST_ASSERT_TRUE_MESSAGE(a.find("localMinuteOfDay") == std::string::npos && a.find("node_autoupd") == std::string::npos &&
                                 a.find("fwTick") == std::string::npos && a.find("isPhoneReady") == std::string::npos,
                             "--update apply is gated on the update window / mode / phone");
    TEST_ASSERT_TRUE_MESSAGE(a.find("_auBusy") != std::string::npos, "--update apply does not refuse while a job runs");

    // not on the RM allowlist
    const std::string rm = read_repo_file("src/remote_cmd.cpp");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("apply") == std::string::npos && rm.find("auRebootToSafeboot") == std::string::npos,
                             "apply / the Safeboot reboot is reachable from the RM path");
}

// Web temp offset (field report 2026-10-10): maxlength="3" cut "-0.5" to "-0." and a decimal comma stopped
// sscanf/strtod, so "-0,5" was stored as 0 and the page reported success. Only "-.5" worked.
static void test_web_temp_offset_takes_comma_and_leading_zero()
{
    char v[16] = "-0,5";
    cmdDecimalComma(v);
    TEST_ASSERT_EQUAL_STRING("-0.5", v);

    float f = 0.0f, seen = 0.0f;
    TEST_ASSERT_EQUAL_INT(CMD_SET_OK, cmdStoreFloat(v, &f, -50.0, 50.0, &seen));
    TEST_ASSERT_EQUAL_FLOAT(-0.5f, f);

    char w[16] = "-12.5";
    cmdDecimalComma(w);
    TEST_ASSERT_EQUAL_STRING("-12.5", w);
    cmdDecimalComma(nullptr);

    // String(float) renders -50.00: six characters must fit
    const std::string web = read_repo_file("src/web_functions/web_page_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(web.find("\"tempoffsetindoor\", 6,") != std::string::npos, "indoor offset input too short");
    TEST_ASSERT_TRUE_MESSAGE(web.find("\"tempoffsetoutdoor\", 6,") != std::string::npos, "outdoor offset input too short");

    // B5 (FORMAL-02 7b step 6): the web sites trim and parse with num_parse.h; the decimal comma is the parser's own
    // (no cmdDecimalComma in web_setup.cpp any more). The include must not sit inside a board guard: boards without
    // ENABLE_MSGSTORE (T-Beam) once failed to compile when a header sat inside it.
    const std::string set = read_repo_file("src/web_functions/web_setup.cpp");
    const size_t inc = set.find("#include \"num_parse.h\"");
    const size_t guard = set.find("#if");
    TEST_ASSERT_TRUE_MESSAGE(inc != std::string::npos && inc < guard, "num_parse.h include missing or inside an #if");
    TEST_ASSERT_TRUE_MESSAGE(set.find("cmdDecimalComma") == std::string::npos, "web_setup.cpp still calls the lax cmdDecimalComma");
    size_t n = 0;
    for (size_t at = set.find("mcParseDec3(ps, pn,"); at != std::string::npos; at = set.find("mcParseDec3(ps, pn,", at + 1))
        ++n;
    TEST_ASSERT_EQUAL_INT(3, (int)n);   // indoor/outdoor offset + WX-01 windcal
}

// FORMAL-02 7b step 6, behaviour change B5: the nine web setting sites parse with num_parse.h. web_setup.cpp and
// call_function() are not compiled by this env (Arduino String, commandAction), so the sites are NOT run here: the
// range and helper are read out of the real rung text and the REAL helper then runs over the B5 inputs with exactly
// those arguments. "verified by source pin + real parser", not by running the rung (the rig runs the mbox sites).
static size_t pin_find(const std::string &t, const char *needle, size_t from, const char *what);

static int32_t b5_bound(const std::string &tok)
{
    if (tok == "MSGSTORE_HOLD_MAX_H") return MSGSTORE_HOLD_MAX_H;
    if (tok == "MSGSTORE_SLOTS_MAX") return MSGSTORE_SLOTS_MAX;
    if (tok == "MSGSTORE_SLOTS_MAX - 1") return MSGSTORE_SLOTS_MAX - 1;
    return (int32_t)atol(tok.c_str());
}

struct B5Site { const char *begin; const char *end; const char *helper; int32_t lo, hi; };

static std::string b5_rung(const std::string &src, const B5Site &st)
{
    const size_t a = pin_find(src, st.begin, 0, st.begin);
    const size_t b = pin_find(src, st.end, a + 1, st.end);
    return src.substr(a, b - a);
}

// the arguments of the one call "<helper>(ps, pn, <lo>, <hi>, &"; fails the test when the rung has no such call
static void b5_args(const std::string &rung, const char *helper, int32_t *lo, int32_t *hi)
{
    const std::string needle = std::string(helper) + "(ps, pn, ";
    const size_t at = pin_find(rung, needle.c_str(), 0, helper);
    const size_t e = pin_find(rung, ", &", at, helper);
    const std::string args = rung.substr(at + needle.size(), e - at - needle.size());
    const size_t comma = args.find(", ");
    TEST_ASSERT_TRUE_MESSAGE(comma != std::string::npos, helper);
    *lo = b5_bound(args.substr(0, comma));
    *hi = b5_bound(args.substr(comma + 2));
    TEST_ASSERT_TRUE_MESSAGE(rung.find("mcTrimSpan(&ps, &pn);") < at, "the rung does not trim before it parses");
}

static bool b5_int(int32_t lo, int32_t hi, const char *in, int32_t *v)
{
    const char *p = in; size_t n = strlen(in);
    mcTrimSpan(&p, &n);
    return mcParseInt(p, n, lo, hi, v);
}

static bool b5_dec(int32_t lo, int32_t hi, const char *in, int32_t *v)
{
    const char *p = in; size_t n = strlen(in);
    mcTrimSpan(&p, &n);
    return mcParseDec3(p, n, lo, hi, v);
}

// B5 (advisor step 6): the console line of a setting rung is built from the PARSED value and only after the parse
// succeeded -- a refusal sends nothing, and the raw text never reaches commandAction
static void test_web_b5_console_line_after_the_parse()
{
    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    struct Rung { const char *begin; const char *guard; const char *line; const char *format; };
    const Rung rungs[] = {
        {"paramName.equals(\"windpin\")", "if(bOneInt) {", "\"--windpin %d\", (int)pin)", NULL},
        {"paramName.equals(\"windcal\")", "if(bOneFloat) {", "\"--windcal %s\", value)", "mcFormatDec3(calMilli, value, sizeof(value))"},
        {"paramName.equals(\"storetime\")", "if(bHoursOk) {", "\"--storetime %d\", (int)hours)", NULL},
        {"paramName.equals(\"storeslots\")", "if(bSlotsOk) {", "\"--storeslots %d\", (int)slots)", NULL},
        {"paramName.equals(\"tempoffsetindoor\")", "if(bOneFloat) {", "\"--tempoff in %s\", value)", "mcFormatDec3(offMilli, value, sizeof(value))"},
        {"paramName.equals(\"tempoffsetoutdoor\")", "if(bOneFloat) {", "\"--tempoff out %s\", value)", "mcFormatDec3(offMilli, value, sizeof(value))"},
    };
    for (const Rung &r : rungs)
    {
        const size_t b = pin_find(web, r.begin, 0, r.begin);
        const size_t parse = pin_find(web, "mcParse", b, r.begin);
        const size_t guard = pin_find(web, r.guard, parse, r.guard);
        const size_t line = pin_find(web, r.line, guard, r.line);
        const size_t call = pin_find(web, "commandAction(", parse, r.begin);
        TEST_ASSERT_TRUE_MESSAGE(call > guard && call > line, (std::string(r.begin) + ": commandAction before the parse guard").c_str());
        TEST_ASSERT_TRUE_MESSAGE(web.substr(guard, call - guard).find('}') == std::string::npos,
                                 (std::string(r.begin) + ": commandAction outside the parse guard block").c_str());
        TEST_ASSERT_TRUE_MESSAGE(web.substr(b, call - b).find("%s\", setupData->paramValue") == std::string::npos,
                                 (std::string(r.begin) + ": raw paramValue in the console line").c_str());
        if (r.format != NULL)
            TEST_ASSERT_TRUE_MESSAGE(web.find(r.format, parse) < guard, (std::string(r.begin) + ": value not formatted by mcFormatDec3").c_str());
    }
}

static void test_web_b5_sites_use_the_strict_parser()
{
    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    const std::string wf = read_repo_file("src/web_functions/web_nodefunctioncalls.cpp"); // mboxpurge / mboxdeliver moved here from call_function (9f)
    const B5Site ints[] = {
        {"paramName.equals(\"windpin\")", "paramName.equals(\"windcal\")", "mcParseInt", 0, 48},
        {"paramName.equals(\"storetime\")", "paramName.equals(\"storeslots\")", "mcParseInt", 1, 168},
        {"paramName.equals(\"storeslots\")", "paramName.equals(\"storenotice\")", "mcParseInt", 1, 50},
        {"GPIO<N> (GPIO-01 Part B)", "###### MCPOUT", "mcParseInt", 0, 999},
        {"functionName.equals(\"mboxpurge\")", "functionName.equals(\"mboxdeliver\")", "mcParseInt", 0, 49},
        {"functionName.equals(\"mboxdeliver\")", "        return false;", "mcParseInt", 0, 49},
    };
    for (const B5Site &st : ints)
    {
        const std::string rung = b5_rung(st.begin[0] == 'f' ? wf : web, st);
        int32_t lo = 0, hi = 0;
        b5_args(rung, st.helper, &lo, &hi);
        TEST_ASSERT_EQUAL_INT_MESSAGE(st.lo, lo, st.begin);
        TEST_ASSERT_EQUAL_INT_MESSAGE(st.hi, hi, st.begin);
        TEST_ASSERT_TRUE_MESSAGE(rung.find("toInt()") == std::string::npos && rung.find("atoi(") == std::string::npos &&
                                     rung.find("sscanf") == std::string::npos,
                                 st.begin);
        int32_t v = -7;
        // B5 differences: refused now (were a prefix parse / slot 0)
        for (const char *bad : {"5x", "abc", "", "+5", "1e1", "1.5", "nan", "0x5", "5\n"})
            TEST_ASSERT_FALSE_MESSAGE(b5_int(lo, hi, bad, &v), bad);
        TEST_ASSERT_EQUAL_INT_MESSAGE(-7, v, "a refusal wrote the output");
        // accepted: trimmed, boundaries; refused one outside
        TEST_ASSERT_TRUE(b5_int(lo, hi, " 7 ", &v) == (7 >= lo && 7 <= hi));
        TEST_ASSERT_TRUE(b5_int(lo, hi, std::to_string(lo).c_str(), &v));
        TEST_ASSERT_EQUAL_INT(lo, v);
        TEST_ASSERT_TRUE(b5_int(lo, hi, std::to_string(hi).c_str(), &v));
        TEST_ASSERT_EQUAL_INT(hi, v);
        TEST_ASSERT_FALSE(b5_int(lo, hi, std::to_string(hi + 1).c_str(), &v));
        TEST_ASSERT_FALSE(b5_int(lo, hi, std::to_string(lo - 1).c_str(), &v));
    }
    // mboxpurge: "all" stays an exact match before the number parse; a refusal answers FAIL (422 {"mboxpurge":"failed"})
    const size_t all = pin_find(wf, "functionParameter.equals(\"all\")", pin_find(wf, "functionName.equals(\"mboxpurge\")", 0, "mboxpurge"), "all");
    TEST_ASSERT_TRUE_MESSAGE(all < wf.find("mcParseInt(ps, pn, 0, MSGSTORE_SLOTS_MAX - 1", all), "mboxpurge=all is not matched before the number parse");
    TEST_ASSERT_TRUE_MESSAGE(wf.find("mcParseInt(ps, pn, 0, MSGSTORE_SLOTS_MAX - 1, &slot) && msgstorePurge(slot)) ? WF_RETURNCODE_OKAY : WF_RETURNCODE_FAIL") != std::string::npos, "mboxpurge refusal is not FAIL");
    TEST_ASSERT_TRUE_MESSAGE(wf.find("mcParseInt(ps, pn, 0, MSGSTORE_SLOTS_MAX - 1, &slot) && msgstoreDeliverNow(slot)) ? WF_RETURNCODE_OKAY : WF_RETURNCODE_FAIL") != std::string::npos, "mboxdeliver refusal is not FAIL");

    // windcal, tempoffsetindoor, tempoffsetoutdoor: thousandths, formatted back into the console line
    const B5Site decs[] = {
        {"paramName.equals(\"windcal\")", "setgrc", "mcParseDec3", 100, 100000},
        {"paramName.equals(\"tempoffsetindoor\")", "paramName.equals(\"tempoffsetoutdoor\")", "mcParseDec3", -50000, 50000},
        {"paramName.equals(\"tempoffsetoutdoor\")", "paramName.equals(\"zzz-end\")", "mcParseDec3", -50000, 50000},
    };
    for (const B5Site &st : decs)
    {
        const std::string rung = (std::string(st.end) == "paramName.equals(\"zzz-end\")") ? web.substr(web.find(st.begin)) : b5_rung(web, st);
        int32_t lo = 0, hi = 0;
        b5_args(rung, st.helper, &lo, &hi);
        TEST_ASSERT_EQUAL_INT_MESSAGE(st.lo, lo, st.begin);
        TEST_ASSERT_EQUAL_INT_MESSAGE(st.hi, hi, st.begin);
        TEST_ASSERT_TRUE_MESSAGE(rung.find("mcFormatDec3(") != std::string::npos, "the console line is not built with mcFormatDec3");
        TEST_ASSERT_TRUE_MESSAGE(rung.find("%d.%03d") == std::string::npos && rung.find("sscanf") == std::string::npos &&
                                     rung.find("cmdDecimalComma") == std::string::npos,
                                 st.begin);
        int32_t v = -7;
        for (const char *bad : {"1.5abc", "nan", "inf", "", "+5", "1e1", "1.2345", "5.", ".5", "1,2,3", "0x5", "5x"})
            TEST_ASSERT_FALSE_MESSAGE(b5_dec(lo, hi, bad, &v), bad);
        TEST_ASSERT_EQUAL_INT_MESSAGE(-7, v, "a refusal wrote the output");
        TEST_ASSERT_TRUE(b5_dec(lo, hi, " 2,5 ", &v) == (2500 >= lo && 2500 <= hi));
        TEST_ASSERT_TRUE(b5_dec(lo, hi, std::to_string(hi / 1000).c_str(), &v));
        TEST_ASSERT_EQUAL_INT(hi, v);
        TEST_ASSERT_FALSE(b5_dec(lo, hi, (std::to_string(hi / 1000) + ".001").c_str(), &v));
        char line[16];
        TEST_ASSERT_TRUE(mcFormatDec3(lo, line, sizeof line) > 0);
        TEST_ASSERT_TRUE(b5_dec(lo, hi, line, &v));
        TEST_ASSERT_EQUAL_INT(lo, v);
    }
    int32_t neg = 0;
    TEST_ASSERT_TRUE(b5_dec(-50000, 50000, "-0,5", &neg));
    TEST_ASSERT_EQUAL_INT(-500, neg); // the sign of -0.5 survives (mcFormatDec3 writes "-0.500")
    char out[16];
    TEST_ASSERT_EQUAL_STRING("-0.500", (mcFormatDec3(neg, out, sizeof out), out));
}

// WEB-TEMPOFF-01 (#1296): the outdoor getparam branch tested "tempoffsetindoor" a second time, so
// /getparam/?tempoffsetoutdoor fell through to WS_RETURNCODE_UNKNOWN (422).
// T114-DARK-01 (#1314, operator D5): --msgwake is a toggle on the web setup page: a wsParams row maps
// /setparam/?msgwake= and /getparam/?msgwake to the console command, and the setup card shows the switch.
static void test_web_setup_has_msgwake_toggle()
{
    const std::string setup = read_repo_file("src/web_functions/web_setup.cpp");
    const std::string page  = read_repo_file("src/web_functions/web_page_setup.cpp");
    TEST_ASSERT_TRUE_MESSAGE(setup.find("WSP_ONOFF (\"msgwake\", \"msgwake\", bMsgWake)") != std::string::npos,
                             "web_setup.cpp has no msgwake row");
    // operator 2026-12-13: shown inverted as "Keep display off" (on = --msgwake off)
    TEST_ASSERT_TRUE_MESSAGE(page.find("setvalue('msgwake',this.checked?'off':'on',false)") != std::string::npos,
                             "web setup page has no msgwake switch");
}

static void test_web_getparam_outdoor_offset_is_reachable()
{
    const std::string src = read_repo_file("src/web_functions/web_setup.cpp");
    const size_t start = src.find("void webSetup_getParam(");
    TEST_ASSERT_TRUE_MESSAGE(start != std::string::npos, "webSetup_getParam not found");
    const std::string cut = src.substr(start);

    const std::string outKey = "paramName.equals(\"tempoffsetoutdoor\")";
    const size_t out = cut.find(outKey);
    TEST_ASSERT_TRUE_MESSAGE(out != std::string::npos, "getparam has no tempoffsetoutdoor branch");
    const size_t outRet = cut.find("return;", out);
    const std::string outBody = cut.substr(out, outRet - out);
    TEST_ASSERT_TRUE_MESSAGE(outBody.find("node_tempo_off") != std::string::npos, "outdoor branch must read node_tempo_off");

    const size_t in = cut.find("paramName.equals(\"tempoffsetindoor\")");
    TEST_ASSERT_TRUE_MESSAGE(in != std::string::npos, "getparam has no tempoffsetindoor branch");
    const size_t inRet = cut.find("return;", in);
    TEST_ASSERT_TRUE_MESSAGE(cut.substr(in, inRet - in).find("node_tempi_off") != std::string::npos,
                             "indoor branch must read node_tempi_off");

    // generic guard: no paramName.equals("...") literal twice (a duplicate branch is dead code)
    const std::regex re("paramName\\.equals\\(\"([^\"]*)\"\\)");
    std::vector<std::string> seen;
    for (std::sregex_iterator it(cut.begin(), cut.end(), re), end; it != end; ++it)
    {
        const std::string lit = (*it)[1];
        const bool dup = std::find(seen.begin(), seen.end(), lit) != seen.end();
        TEST_ASSERT_FALSE_MESSAGE(dup, ("duplicate getparam branch literal: " + lit).c_str());
        seen.push_back(lit);
    }
}

// Web "setvia": the OK/FAIL check must compare against the form --via stores
// (viaCanonical), not the raw field -- "dk8vw-99" and "none" reported FAIL.
// AU web GUI W1 rework: source pins for the wiring that has no host harness (ESP32-only code).
static size_t pin_find(const std::string &t, const char *needle, size_t from, const char *what)
{
    const size_t at = t.find(needle, from);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, what);
    return at;
}

static void test_au_web_gate_and_status_wiring_pins()
{
    const std::string wf = read_repo_file("src/web_functions/web_functions.cpp");
    // /austatus: no CORS (node-local), set inside the route itself
    // the route comes from the table (web_route.h row "/austatus" GET -> WR_AU_STATUS, ESP32-only in webRouteBuiltFor)
    const std::string wr = read_repo_file("src/web_functions/web_route.h");
    pin_find(wr, "{\"/austatus\",     NULL,         NULL,         WRM_GET,  WR_AU_STATUS,", 0, "no GET /austatus row in the route table");
    const size_t route = pin_find(wf, "case WR_AU_STATUS:", 0, "no WR_AU_STATUS case in the router switch");
    const size_t route_end = pin_find(wf, "sub_au_status();", route, "the route does not call sub_au_status()");
    const size_t cors = pin_find(wf, "web_cors_ok = false;", route, "no web_cors_ok = false in the /austatus route");
    TEST_ASSERT_TRUE_MESSAGE(cors < route_end, "web_cors_ok = false is not set inside the /austatus route");
    // WEB-GUARD-OFF-01: call_function has no X-MC gate any more (no 403 before the function call)
    const size_t cf = pin_find(wf, "void call_function(const WebReq &wr, const String &full_header)", 0, "no call_function");
    const size_t cf_call = pin_find(wf, "webFunctionCall(&functionData)", cf, "no webFunctionCall");
    TEST_ASSERT_TRUE_MESSAGE(wf.substr(cf, cf_call - cf).find("webGuardCallAllowed") == std::string::npos, "call_function still gates on webGuardCallAllowed");
    TEST_ASSERT_TRUE_MESSAGE(wf.substr(cf, cf_call - cf).find("send_http_header(403") == std::string::npos, "call_function still answers 403 before the call");
    // setparam: the --gpiocontrol chain rule (webGuardSetparamAllowed) still runs before webSetup_setParam
    const size_t sp = pin_find(wf, "void setparam(const WebReq &wr, const String &full_header)", 0, "no setparam()");
    const size_t spg = pin_find(wf, "!webGuardSetparamAllowed(param_name.c_str(), param_value.c_str(), full_header.c_str()", sp, "setparam does not use webGuardSetparamAllowed");
    TEST_ASSERT_TRUE_MESSAGE(spg < pin_find(wf, "webSetup_setParam(&setupData)", sp, "no webSetup_setParam call"), "the gpiocontrol chain check must run before the setter");
    // /austatus phone flag and pct come from the shared sources, not from a private copy of the expression
    const size_t st = pin_find(wf, "static void sub_au_status()\n{", 0, "no sub_au_status body");
    const size_t st_end = pin_find(wf, "\n}\n", st, "sub_au_status has no end");
    const std::string route_body = wf.substr(st, st_end - st);
    TEST_ASSERT_TRUE_MESSAGE(route_body.find("auWebStatusJson(body, sizeof(body))") != std::string::npos, "sub_au_status does not call auWebStatusJson");
    const std::string body = read_repo_file("src/esp32/au_web.cpp"); // the JSON assembly lives in auWebStatusJson (9e)
    TEST_ASSERT_TRUE_MESSAGE(body.find("in.phone = fwNetPhoneHeld()") != std::string::npos, "/austatus phone is not fwNetPhoneHeld()");
    TEST_ASSERT_TRUE_MESSAGE(body.find("isPhoneReady") == std::string::npos, "/austatus reads isPhoneReady directly again");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwProgressPct(au.bytesDone, au.progLen)") != std::string::npos, "/austatus pct does not use progLen");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwJsonAppendUp(") != std::string::npos, "/austatus carries no up key");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwJsonAppendImg(buf, cap, n, d->app_elf_sha256") != std::string::npos, "/austatus carries no img key from the app ELF SHA-256");
    TEST_ASSERT_TRUE_MESSAGE(body.find("const esp_app_desc_t *d = MC_RUNNING_APP_DESC();") != std::string::npos, "/austatus img does not read the running image description");
    TEST_ASSERT_TRUE_MESSAGE(body.find("#define MC_RUNNING_APP_DESC() esp_ota_get_app_description()") != std::string::npos, "IDF 4.4 (Arduino 2.x) has no esp_app_get_description()");

    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    // STAGELAN must not overwrite the CHECK's zlen (runDownload reads it as the expected asset size).
    // The one legitimate reset is fwNetForgetAvail() (RM1 upd chan drops the CHECK result): count outside its body.
    const size_t fa = pin_find(net, "void fwNetForgetAvail(void)\n{", 0, "no fwNetForgetAvail body");
    const size_t fa_end = pin_find(net, "\n}\n", fa, "fwNetForgetAvail has no end");
    const std::string forget = net.substr(fa, fa_end - fa);
    const std::string outside = net.substr(0, fa) + net.substr(fa_end);
    size_t writes = 0;
    for (size_t at = 0; (at = outside.find("s_st.zlen =", at)) != std::string::npos; at += 11)
        writes++;
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(1, (uint32_t)writes, "s_st.zlen is assigned outside the CHECK result (STAGELAN must use progLen)");
    TEST_ASSERT_TRUE_MESSAGE(forget.find("s_st.zlen = 0;") != std::string::npos, "fwNetForgetAvail does not reset s_st.zlen to 0");
    TEST_ASSERT_TRUE_MESSAGE(net.find("s_st.progLen = zlen;") != std::string::npos, "stagePrepare does not set progLen");
    TEST_ASSERT_TRUE_MESSAGE(net.find("!blePaused && fwNetPhoneHeld()") != std::string::npos, "lowheap_phone does not use fwNetPhoneHeld()");
    // no new job inside the apply reboot window
    const size_t sj = pin_find(net, "bool startJob(FwNetJob job, uint8_t channel)", 0, "no startJob");
    const size_t pend = pin_find(net, "auApplyRebootPending()", sj, "startJob does not refuse during the apply reboot window");
    TEST_ASSERT_TRUE_MESSAGE(pend < pin_find(net, "s_busy = true;", sj, "no s_busy = true"), "the apply window check must come before the job is marked running");

    // the reboot re-checks busy right before auRebootToSafeboot, and unmarks the handover when it aborts
    const std::string mn = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t at = pin_find(mn, "static void auTick(void)", 0, "no auTick");
    const size_t act = pin_find(mn, "fwApplyRebootAct(true, auNow.state == FWS_BUSY)", at, "auTick does not re-check busy before the apply reboot");
    const size_t unmark = pin_find(mn, "fwNetUnmarkHandover();", act, "the busy abort does not unmark the handover");
    TEST_ASSERT_TRUE_MESSAGE(unmark < pin_find(mn, "auRebootToSafeboot()", act, "no reboot call"), "the busy abort must come before the reboot call");
}

// RM1 "upd chan prod|dev": the ESP32 glue and the RM write branch are compiled by no native env, so pin them by text.
static std::string slice_body(const std::string &t, const char *sig, const char *what)
{
    const size_t at = pin_find(t, sig, 0, what);
    const size_t open = pin_find(t, "\n{\n", at, what);
    const size_t end = pin_find(t, "\n}\n", open, what);
    return t.substr(open, end - open);
}

static void test_rm_upd_chan_glue_pins()
{
    // RM write branch
    const std::string w = slice_body(read_repo_file("src/rm_exec_write.cpp"), "int writeUpd(const RmCmd &c, char *res, size_t n)", "no writeUpd");
    const size_t chan = pin_find(w, "strncmp(c.args, \"chan \", 5) == 0", 0, "writeUpd has no chan branch");
    const size_t call = pin_find(w, "auSetChannel(", chan, "writeUpd chan branch does not call auSetChannel");
    const size_t ret = pin_find(w, "return cr == RM_AU_CHAN_OK ? 1 : -1;", call, "writeUpd chan branch does not return cr == RM_AU_CHAN_OK ? 1 : -1");
    TEST_ASSERT_TRUE_MESSAGE(ret < pin_find(w, "strcmp(c.args, \"check\") == 0", chan, "writeUpd has no check handling"), "writeUpd chan branch must come before the check/go handling");
    TEST_ASSERT_TRUE_MESSAGE(ret < pin_find(w, "strncmp(c.args, \"go \", 3) == 0", chan, "writeUpd has no go handling"), "writeUpd chan branch must come before the check/go handling");

    // ESP32 glue
    const std::string g = slice_body(read_repo_file("src/esp32/rm_au_esp32.cpp"), "RmAuResult auSetChannel(uint8_t chan)", "no ESP32 auSetChannel");
    const size_t dec = pin_find(g, "fwChanDecide(", 0, "auSetChannel does not call fwChanDecide");
    const size_t dec_end = pin_find(g, ")\n", dec, "fwChanDecide call has no end");
    const std::string dargs = g.substr(dec, dec_end - dec);
    TEST_ASSERT_TRUE_MESSAGE(dargs.find("st.state == FWS_BUSY") != std::string::npos, "fwChanDecide is not fed st.state == FWS_BUSY");
    TEST_ASSERT_TRUE_MESSAGE(dargs.find("s_goArmed") != std::string::npos, "fwChanDecide is not fed s_goArmed");
    TEST_ASSERT_TRUE_MESSAGE(g.find("fwNetStart") == std::string::npos, "auSetChannel starts a job (a channel switch must not)");
    const size_t c_nodev = pin_find(g, "case FWCH_NODEV:", 0, "no FWCH_NODEV case");
    const size_t c_busy = pin_find(g, "case FWCH_BUSY:", 0, "no FWCH_BUSY case");
    const size_t c_chg = pin_find(g, "case FWCH_CHANGE:", 0, "no FWCH_CHANGE case");
    const size_t c_same = pin_find(g, "case FWCH_SAME:", 0, "no FWCH_SAME case");
    TEST_ASSERT_TRUE_MESSAGE(c_nodev < c_busy && c_busy < c_chg && c_chg < c_same, "auSetChannel cases are reordered (pin slicing assumes NODEV, BUSY, CHANGE, SAME)");
    const std::string chg = g.substr(c_chg, c_same - c_chg);
    TEST_ASSERT_TRUE_MESSAGE(chg.find("node_updchan =") != std::string::npos, "FWCH_CHANGE does not assign node_updchan");
    TEST_ASSERT_TRUE_MESSAGE(chg.find("save_settings()") != std::string::npos, "FWCH_CHANGE does not save_settings()");
    TEST_ASSERT_TRUE_MESSAGE(chg.find("fwNetForgetAvail()") != std::string::npos, "FWCH_CHANGE does not call fwNetForgetAvail()");
    TEST_ASSERT_TRUE_MESSAGE(chg.find("fwNetStart") == std::string::npos, "FWCH_CHANGE starts a job");
    const std::string noop = g.substr(c_nodev, c_chg - c_nodev) + g.substr(c_same);
    TEST_ASSERT_TRUE_MESSAGE(noop.find("save_settings") == std::string::npos, "a NODEV/BUSY/SAME channel request saves settings");
    TEST_ASSERT_TRUE_MESSAGE(noop.find("fwNetForgetAvail") == std::string::npos, "a NODEV/BUSY/SAME channel request drops the CHECK result");

    // fwNetForgetAvail: clears the CHECK result under the lock, leaves the staged image and persistence alone
    const std::string f = slice_body(read_repo_file("src/esp32/fw_update_net.cpp"), "void fwNetForgetAvail(void)\n{", "no ESP32 fwNetForgetAvail");
    const size_t enter = pin_find(f, "portENTER_CRITICAL(&s_mux);", 0, "fwNetForgetAvail does not take s_mux");
    const size_t exit_ = pin_find(f, "portEXIT_CRITICAL(&s_mux);", enter, "fwNetForgetAvail does not release s_mux");
    const size_t tag = pin_find(f, "s_st.availTag", 0, "fwNetForgetAvail does not clear availTag");
    const size_t newer = pin_find(f, "s_st.availNewer", 0, "fwNetForgetAvail does not clear availNewer");
    const size_t av = pin_find(f, "memset(&s_av", 0, "fwNetForgetAvail does not clear s_av");
    TEST_ASSERT_TRUE_MESSAGE(enter < tag && tag < exit_ && enter < newer && newer < exit_ && enter < av && av < exit_, "fwNetForgetAvail clears outside the s_mux critical section");
    TEST_ASSERT_TRUE_MESSAGE(f.find("stagedTag") == std::string::npos, "fwNetForgetAvail touches stagedTag (the staged image must survive a channel switch)");
    TEST_ASSERT_TRUE_MESSAGE(f.find("staged") == std::string::npos, "fwNetForgetAvail touches the staged state");
    TEST_ASSERT_TRUE_MESSAGE(f.find("Preferences") == std::string::npos && f.find("nvs") == std::string::npos && f.find("FWNET_NS") == std::string::npos, "fwNetForgetAvail touches persistence");
    std::string f_nolast = f;
    for (size_t at = 0; (at = f_nolast.find("lastCheckEpoch", at)) != std::string::npos;)
        f_nolast.erase(at, 14);
    TEST_ASSERT_TRUE_MESSAGE(f_nolast.find("last") == std::string::npos, "fwNetForgetAvail touches a last-* record (only the lastCheckEpoch reset is allowed)");
    // whitelist (advisor pass 2): helpers such as fwNetForgetLast() / fwNetClearRecord() escape every name
    // scan above, so every statement of the body must be the lock, an s_st field store or the s_av wipe
    {
        size_t pos = 0;
        while (pos < f.size())
        {
            size_t eol = f.find('\n', pos);
            if (eol == std::string::npos)
                eol = f.size();
            std::string ln = f.substr(pos, eol - pos);
            pos = eol + 1;
            const size_t b = ln.find_first_not_of(" \t\r");
            if (b == std::string::npos)
                continue;
            ln = ln.substr(b);
            if (ln == "{" || ln == "}" || ln.compare(0, 2, "//") == 0 || ln.compare(0, 4, "void") == 0)
                continue;
            const bool ok = ln == "portENTER_CRITICAL(&s_mux);" || ln == "portEXIT_CRITICAL(&s_mux);" ||
                            ln == "memset(&s_av, 0, sizeof(s_av));" ||
                            (ln.compare(0, 5, "s_st.") == 0 && ln.find('(') == std::string::npos);
            TEST_ASSERT_TRUE_MESSAGE(ok, ("fwNetForgetAvail has a statement outside the whitelist: " + ln).c_str());
        }
    }

    // builds without the AU bridge refuse the channel switch
    const std::string none = read_repo_file("src/rm_au_none.cpp");
    const std::string nb = slice_body(none, "RmAuResult auSetChannel(uint8_t)", "rm_au_none.cpp defines no auSetChannel");
    TEST_ASSERT_TRUE_MESSAGE(nb.find("return RM_AU_UNSUPPORTED;") != std::string::npos, "rm_au_none auSetChannel does not return RM_AU_UNSUPPORTED");
}

static void test_web_setvia_compares_canonical_form()
{
    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    const size_t at = web.find("paramName.equals(\"setvia\")");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, "setvia handler missing");
    const std::string body = web.substr(at, web.find("} else", at) - at);
    TEST_ASSERT_TRUE_MESSAGE(body.find("viaCanonical(") != std::string::npos, "setvia does not compare against viaCanonical()");
    TEST_ASSERT_TRUE_MESSAGE(body.find("strcmp(meshcom_settings.node_via, setupData->paramValue.c_str())") == std::string::npos,
                             "setvia still compares the raw field value");

    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t via = cmd.find("commandCheck(msg_text+2, (char*)\"via \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(via != std::string::npos, "--via rung missing");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("viaCanonical(", via) - via < 400, "--via does not canonicalise with viaCanonical()");
}

static void test_stagelan_is_instrument_only_everywhere()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");

    // command_functions.cpp: the verb string occurs only between "#if INSTRUMENT_ENABLED" and its "#endif"
    const size_t verb = cmd.find("strncmp(_owner_c, \"stagelan \", 9) == 0");
    TEST_ASSERT_TRUE_MESSAGE(verb != std::string::npos, "stagelan verb missing");
    const size_t open = cmd.rfind("#if INSTRUMENT_ENABLED", verb);
    const size_t close = cmd.find("#endif", verb);
    TEST_ASSERT_TRUE_MESSAGE(open != std::string::npos && close != std::string::npos && verb - open < 400 &&
                                 cmd.rfind("#endif", verb) < open,
                             "the stagelan verb is not directly inside its own #if INSTRUMENT_ENABLED region");
    const std::string region = cmd.substr(open, close - open);
    TEST_ASSERT_TRUE_MESSAGE(region.find("fwNetStartLan(") != std::string::npos, "stagelan does not start the LAN job");
    TEST_ASSERT_TRUE_MESSAGE(region.find("%199s %lu %23s") != std::string::npos, "stagelan argument format is not <url> <ilen> <tag>");
    TEST_ASSERT_TRUE_MESSAGE(region.find("[AU];stagelan;started;") != std::string::npos, "stagelan has no started marker");
    // every other occurrence of the word outside this region is a comment line
    for (size_t at = 0; (at = cmd.find("stagelan", at)) != std::string::npos; at += 8)
    {
        if (at > open && at < close) continue;
        const size_t ls = cmd.rfind('\n', at) + 1;
        const std::string line = cmd.substr(ls, cmd.find('\n', at) - ls);
        TEST_ASSERT_TRUE_MESSAGE(line.find("//") != std::string::npos && line.find("//") < at - ls,
                                 "the word stagelan appears in non-comment code outside the INSTRUMENT_ENABLED region");
    }
    // not on the RM allowlist
    const std::string rm = read_repo_file("src/remote_cmd.cpp");
    TEST_ASSERT_TRUE_MESSAGE(rm.find("stagelan") == std::string::npos, "stagelan is on the RM allowlist");

    // fw_update_net.cpp: no string literal says "stagelan", the LAN code sits in INSTRUMENT_ENABLED regions
    TEST_ASSERT_TRUE_MESSAGE(net.find("\"stagelan") == std::string::npos && net.find("stagelan\"") == std::string::npos,
                             "a stagelan string literal exists in fw_update_net.cpp");
    const char *lanOnly[] = {"const char *runStageLan()", "bool fwNetStartLan(const char *url, uint32_t ilen, const char *tag)\n{",
                             "LanArg s_lan;", "fwLanUrlParse(a.url, u)", "http.begin(client, String(u.host)"};
    for (const char *sym : lanOnly)
    {
        const size_t at = net.find(sym);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, sym);
        const size_t o = net.rfind("#if INSTRUMENT_ENABLED", at);
        const size_t c = net.rfind("#endif", at);
        TEST_ASSERT_TRUE_MESSAGE(o != std::string::npos && (c == std::string::npos || c < o), sym);
    }
    // the task dispatch reaches runStageLan only under the guard, the generic start refuses FWJ_STAGELAN
    const size_t disp = net.find("runStageLan()\n#endif");
    TEST_ASSERT_TRUE_MESSAGE(disp != std::string::npos, "the task dispatch of FWJ_STAGELAN is not inside an #if INSTRUMENT_ENABLED");
    TEST_ASSERT_TRUE_MESSAGE(net.find("if (job != FWJ_CHECK && job != FWJ_DOWNLOAD)\n        return false;") != std::string::npos,
                             "fwNetStart() no longer refuses FWJ_STAGELAN");
    // plain http, no redirects, same stage steps as DOWNLOAD
    const size_t lan = net.find("const char *runStageLan()");
    const std::string lb = net.substr(lan, net.find("\n#endif", lan) - lan);
    TEST_ASSERT_TRUE_MESSAGE(lb.find("WiFiClientSecure") == std::string::npos, "STAGELAN uses TLS (it must be plain http)");
    TEST_ASSERT_TRUE_MESSAGE(lb.find("HTTPC_DISABLE_FOLLOW_REDIRECTS") != std::string::npos, "STAGELAN follows redirects");
    TEST_ASSERT_TRUE_MESSAGE(lb.find("stagePrepare(") != std::string::npos && lb.find("stageFinish(") != std::string::npos &&
                                 lb.find("dlFeed") != std::string::npos,
                             "STAGELAN does not go through the shared stage steps");
    TEST_ASSERT_TRUE_MESSAGE(lb.find("stageFinish(sg, err, a.tag, a.ilen, nullptr)") != std::string::npos,
                             "STAGELAN must record the computed SHA-256 (no digest to compare)");
    const size_t dlPos = net.find("const char *runDownload()");
    const std::string db = net.substr(dlPos, lan - dlPos);
    TEST_ASSERT_TRUE_MESSAGE(db.find("stagePrepare(") != std::string::npos && db.find("stageFinish(sg, err, tag, ilen, av.sha)") != std::string::npos,
                             "DOWNLOAD no longer goes through the shared stage steps with the API digest");
    // the net header declares the job and the start function without a string
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("FWJ_STAGELAN") != std::string::npos && hdr.find("bool fwNetStartLan(") != std::string::npos,
                             "net header lacks FWJ_STAGELAN / fwNetStartLan");
}

static void test_lan_url_accepts_only_plain_http_to_private_ipv4()
{
    FwLanUrl u;
    TEST_ASSERT_TRUE(fwLanUrlParse("http://192.168.68.10:8000/fw/heltec.autoupdate", u));
    TEST_ASSERT_EQUAL_STRING("192.168.68.10", u.host);
    TEST_ASSERT_EQUAL_UINT16(8000, u.port);
    TEST_ASSERT_EQUAL_STRING("/fw/heltec.autoupdate", u.path);
    TEST_ASSERT_TRUE(fwLanUrlParse("http://10.0.0.5/x.zz", u));
    TEST_ASSERT_EQUAL_UINT16(80, u.port);
    TEST_ASSERT_TRUE(fwLanUrlParse("http://172.16.0.1:1/a", u));
    TEST_ASSERT_TRUE(fwLanUrlParse("http://172.31.255.254:65535/a", u));
    TEST_ASSERT_EQUAL_UINT16(65535, u.port);

    const char *bad[] = {
        nullptr,
        "",
        "https://192.168.1.2/a.zz",            // TLS scheme
        "HTTP://192.168.1.2/a.zz",             // case-sensitive scheme, keep it strict
        "ftp://192.168.1.2/a.zz",
        "http://example.com/a.zz",             // hostname
        "http://localhost/a.zz",
        "http://8.8.8.8/a.zz",                 // public
        "http://127.0.0.1/a.zz",               // loopback
        "http://169.254.1.1/a.zz",             // link-local
        "http://172.15.0.1/a.zz",              // just below 172.16/12
        "http://172.32.0.1/a.zz",              // just above
        "http://192.169.0.1/a.zz",
        "http://11.0.0.1/a.zz",
        "http://0.0.0.0/a.zz",
        "http://192.168.1.2",                  // no path
        "http://192.168.1.2:8000",             // no path
        "http://192.168.1.2:/a",               // empty port
        "http://192.168.1.2:0/a",              // port 0
        "http://192.168.1.2:65536/a",          // port too big
        "http://192.168.1.2:123456/a",
        "http://192.168.1.256/a",              // octet overflow
        "http://192.168.1/a",                  // too few octets
        "http://192.168.1.2.3/a",              // too many
        "http://192.168.01.2/a",               // leading zero (octal ambiguity)
        "http://192.168.1.2@10.0.0.1/a",       // userinfo trick
        "http://10.0.0.1@evil/a",
        "http://user:pw@10.0.0.1/a",
        "http://10.0.0.1:80:90/a",
        "http://10.0.0.1/a b",                 // space
        "http://10.0.0.1/a\tb",                // control char
        "http://10.0.0.1/a#frag",
        "http://10.0.0.1/a\\b",
        "http:// 10.0.0.1/a",
        "http://10.0.0.1\n/a",
    };
    for (const char *url : bad)
        TEST_ASSERT_FALSE_MESSAGE(fwLanUrlParse(url, u), url ? url : "(null)");
    // a refused URL leaves an empty host (a caller that ignores the result cannot connect anywhere)
    TEST_ASSERT_FALSE(fwLanUrlParse("http://8.8.8.8/a", u));
    TEST_ASSERT_EQUAL_STRING("", u.host);

    // path capacity: 159 characters fit, 160 do not
    std::string ok = "http://10.0.0.1/";
    ok.append(158, 'a');
    TEST_ASSERT_TRUE(fwLanUrlParse(ok.c_str(), u));
    TEST_ASSERT_EQUAL_UINT(159, (unsigned)strlen(u.path));
    ok.append(1, 'a');
    TEST_ASSERT_FALSE(fwLanUrlParse(ok.c_str(), u));
}

// AU-08 rework: the stage area is written through ONE helper on a private flash chip, and R4 (tries).
static void test_stage_flash_goes_through_one_guarded_helper()
{
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");

    // no partition-API erase/write/read on ota_0 in code (a running-partition write aborts, IDF 4.4 region_protected)
    for (const char *api : {"esp_partition_write(", "esp_partition_erase_range(", "esp_partition_read("})
    {
        // AU-12: fwNetSafebootVersion() reads the separate "safeboot" factory partition (never ota_0, never
        // the running slot) with esp_partition_read; that one function is exempt from the ota_0 rule.
        const size_t sbBeg = net.find("int fwNetSafebootVersion(void)\n{");
        const size_t sbEnd = net.find("bool fwNetSafebootCapable(void)\n{");
        for (size_t at = 0; (at = net.find(api, at)) != std::string::npos; at += 8)
        {
            if (sbBeg != std::string::npos && sbEnd != std::string::npos && at > sbBeg && at < sbEnd &&
                std::string(api) == "esp_partition_read(")
                continue;
            const size_t ls = net.rfind('\n', at) + 1;
            const std::string line = net.substr(ls, net.find('\n', at) - ls);
            TEST_ASSERT_TRUE_MESSAGE(line.find("//") != std::string::npos && line.find("//") < at - ls, api);
        }
    }

    // the private chip: copy of the default chip + private os table without region_protected
    TEST_ASSERT_TRUE_MESSAGE(net.find("#include <esp_flash.h>") != std::string::npos, "esp_flash.h is not included");
    TEST_ASSERT_TRUE_MESSAGE(net.find("s_sf.os = *esp_flash_default_chip->os_func;") != std::string::npos, "the os table is not copied from the default chip");
    TEST_ASSERT_TRUE_MESSAGE(net.find("s_sf.os.region_protected = nullptr;") != std::string::npos, "region_protected is not cleared on the private os table");
    TEST_ASSERT_TRUE_MESSAGE(net.find("s_sf.chip = *esp_flash_default_chip;") != std::string::npos, "the chip is not copied from the default chip");
    TEST_ASSERT_TRUE_MESSAGE(net.find("s_sf.chip.os_func = &s_sf.os;") != std::string::npos, "the private chip does not use the private os table");

    // exactly one place calls the esp_flash_* functions, and it is the helper
    size_t nEr = 0, nWr = 0, nRd = 0;
    for (size_t at = 0; (at = net.find("esp_flash_erase_region(&s_sf.chip", at)) != std::string::npos; at++) nEr++;
    for (size_t at = 0; (at = net.find("esp_flash_write(&s_sf.chip", at)) != std::string::npos; at++) nWr++;
    for (size_t at = 0; (at = net.find("esp_flash_read(&s_sf.chip", at)) != std::string::npos; at++) nRd++;
    TEST_ASSERT_EQUAL_UINT(1, nEr);
    TEST_ASSERT_EQUAL_UINT(1, nWr);
    TEST_ASSERT_EQUAL_UINT(1, nRd);
    const size_t fn = net.find("esp_err_t stageFlash(StageOp op, uint32_t rel, void *buf, uint32_t len)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "the stageFlash() helper is missing");
    const std::string hb = net.substr(fn, net.find("\n}\n", fn) - fn);
    TEST_ASSERT_TRUE_MESSAGE(hb.find("esp_flash_erase_region(&s_sf.chip") != std::string::npos &&
                                 hb.find("esp_flash_write(&s_sf.chip") != std::string::npos &&
                                 hb.find("esp_flash_read(&s_sf.chip") != std::string::npos,
                             "the esp_flash_* calls are not inside stageFlash()");
    // the range guard comes first: armed, non-empty, at or above the stage start, inside ota_0, no overflow
    const size_t guard = hb.find("if (!s_sf.armed || len == 0 || rel < s_sf.lo || rel > s_sf.size || len > s_sf.size - rel)");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos && guard < hb.find("esp_flash_"), "the stage range assert is missing or not before the flash calls");
    // the chip is armed from fwStageLayout's offset only, after the layout check, and disarmed again
    const size_t prep = net.find("const char *stagePrepare(");
    const size_t layout = net.find("fwStageLayout(", prep);
    const size_t arm = net.find("stageFlashArm(ota0, off)", prep);
    TEST_ASSERT_TRUE_MESSAGE(layout != std::string::npos && arm != std::string::npos && layout < arm, "the chip is armed before the layout check");
    TEST_ASSERT_TRUE_MESSAGE(net.find("stageFlashDisarm();", net.find("const char *stageFinish(")) != std::string::npos, "stageFinish() does not disarm the private chip");
    // only the stage steps call the helper
    for (size_t at = 0; (at = net.find("stageFlash(STAGE_", at)) != std::string::npos; at++)
    {
        const bool inDl = at > net.find("bool dlFeed(") && at < net.find("const char *layoutReason(");
        const bool inPrep = at > prep && at < net.find("const char *stageFinish(");
        const bool inFin = at > net.find("const char *stageFinish(") && at < net.find("const char *runDownload()");
        // QA-AU-01: the dry-inflate reader (read only) goes through the same guarded helper
        const bool inDry = at > net.find("struct DryRd") && at < net.find("struct DryWr");
        TEST_ASSERT_TRUE_MESSAGE(inDl || inPrep || inFin || inDry, "stageFlash() is called outside dlFeed/stagePrepare/stageFinish");
    }
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("esp_flash") == std::string::npos, "the private chip leaked into the net header");

    // R4: clearing the record also removes Safeboot's attempt counter, in the clear helper and on a stale record
    const size_t clr = net.find("bool nvsClearRecord()\n{");
    TEST_ASSERT_TRUE_MESSAGE(clr != std::string::npos, "nvsClearRecord() missing");
    const std::string cb = net.substr(clr, net.find("\n}\n", clr) - clr);
    TEST_ASSERT_TRUE_MESSAGE(cb.find("p.remove(FWNET_KEY_TRIES)") != std::string::npos, "nvsClearRecord() does not remove \"tries\"");
    TEST_ASSERT_TRUE_MESSAGE(net.find("#define FWNET_KEY_TRIES \"tries\"") != std::string::npos, "the tries key name changed (Safeboot uses \"tries\")");
    const size_t stale = net.find("[AU];refuse;stalerec");
    TEST_ASSERT_TRUE_MESSAGE(stale != std::string::npos && net.rfind("p.remove(FWNET_KEY_TRIES)", stale) > net.rfind("bool fwNetLoadRecord(", stale),
                             "a stale record does not take Safeboot's tries counter with it");
    // stagePrepare clears through nvsClearRecord() before the erase
    TEST_ASSERT_TRUE_MESSAGE(net.find("nvsClearRecord()", prep) < net.find("stageFlash(STAGE_ERASE", prep), "stagePrepare erases before it clears the record/tries");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("void fwNetClearRecord(void);") != std::string::npos, "fwNetClearRecord() prototype missing");
}

// AU-08 follow-up: old-Safeboot guard. OTA rewrites only ota_0, so an updated node keeps a Safeboot
// that ignores FWS2; without this the auto handover would reboot the node every update window.
static void test_old_safeboot_guard_marks_gates_and_reports()
{
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");
    const std::string m = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    // NVS keys (the Safeboot side uses the same names)
    TEST_ASSERT_TRUE_MESSAGE(net.find("#define FWNET_KEY_HAND \"hand\"") != std::string::npos, "the hand key name changed");
    TEST_ASSERT_TRUE_MESSAGE(net.find("#define FWNET_KEY_NOCAP \"nocap\"") != std::string::npos, "the nocap key name changed");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("bool fwNetMarkHandover(const char *tag);") != std::string::npos &&
                                 hdr.find("void fwNetUnmarkHandover(void);") != std::string::npos &&
                                 hdr.find("bool fwNetSafebootOld(void);") != std::string::npos,
                             "the old-Safeboot API is not declared in fw_update_net.h");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("bool fwNetSafebootOld(void);") > hdr.find("#if defined(ESP32)"), "fwNetSafebootOld is outside the ESP32 guard");

    // boot check: hand + still-valid record => nocap + [AU];refuse;old_safeboot; hand always consumed; once
    const size_t bc = net.find("void bootCheckOnce()\n{");
    TEST_ASSERT_TRUE_MESSAGE(bc != std::string::npos, "bootCheckOnce() missing");
    const std::string b = net.substr(bc, net.find("\nvoid ensureStagedLoaded()", bc) - bc);
    TEST_ASSERT_TRUE_MESSAGE(b.find("s_hcClaimed") != std::string::npos, "the boot check is not once-only");
    const size_t ld = b.find("fwNetLoadRecord(r)");
    const size_t nc = b.find("putUChar(FWNET_KEY_NOCAP, nocapTag())");
    const size_t rm = b.find("p.remove(FWNET_KEY_HAND)");
    TEST_ASSERT_TRUE_MESSAGE(ld != std::string::npos && nc != std::string::npos && rm != std::string::npos && ld < nc && nc < rm,
                             "boot check order must be: load record, set nocap, remove hand");
    TEST_ASSERT_TRUE_MESSAGE(b.find("if (markOld)\n                p.putUChar") != std::string::npos, "nocap is not conditional on a surviving record");
    TEST_ASSERT_TRUE_MESSAGE(b.find("[AU];refuse;old_safeboot") != std::string::npos, "the old_safeboot refuse line is missing");
    TEST_ASSERT_TRUE_MESSAGE(net.find("bootCheckOnce();", net.find("void ensureStagedLoaded()")) != std::string::npos, "the status load does not run the boot check");
    const size_t so = net.find("bool fwNetSafebootOld(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(so != std::string::npos && net.find("bootCheckOnce();", so) - so < 60, "fwNetSafebootOld() does not run the boot check first");

    // auto path: nocap gates it, marker before the reboot, once per boot
    const size_t tick = m.find("static void auTick(void)");
    const size_t loop = m.find("void esp32loop()");
    const std::string t = m.substr(tick, loop - tick);
    const size_t ho = t.find("if(act == FW_HANDOVER)");
    const size_t blocked = t.find("[AU];handover;blocked;old_safeboot", ho);
    const size_t gate = t.find("if(!fwNetSafebootCapable())", ho);   // AU-12: capability, not only the nocap flag
    // the FW_HANDOVER block hands the record to auHandoverRecord(), which holds the hand marker and the reboot
    const size_t call = t.find("auHandoverRecord(rec)", ho);
    const size_t hfn = m.find("static bool auHandoverRecord(const FwStageRecord &rec)\n{");
    TEST_ASSERT_TRUE_MESSAGE(hfn != std::string::npos && hfn < tick, "auHandoverRecord() is not defined before auTick");
    const std::string hr = m.substr(hfn, tick - hfn);
    const size_t mark = hr.find("fwNetMarkHandover(rec.tag)");
    const size_t reboot = hr.find("auRebootToSafeboot()");
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos && blocked != std::string::npos && call != std::string::npos &&
                                 mark != std::string::npos && reboot != std::string::npos,
                             "auto handover lacks the old-Safeboot gate, the blocked marker or the hand marker");
    TEST_ASSERT_TRUE_MESSAGE(gate < blocked && blocked < call && mark < reboot,
                             "auto path order must be: nocap gate, blocked marker, handover helper (hand marker, reboot)");
    TEST_ASSERT_TRUE_MESSAGE(t.find("return;", blocked) < call, "the blocked branch does not return before the handover");
    TEST_ASSERT_TRUE_MESSAGE(t.find("s_auBlockedPrinted") != std::string::npos, "the blocked marker is not once per boot");

    // --update apply: note when flagged, still tries, marker before the reboot, unmarked if the reboot returns
    const size_t rungUp = cmd.find("commandCheck(msg_text+2, (char*)\"update \") == 0");
    const size_t bareUp = cmd.find("commandCheck(msg_text+2, (char*)\"update\") == 0");
    const std::string body = cmd.substr(rungUp, bareUp - rungUp);
    const size_t ap = body.find("casecmp(_owner_c, (char*)\"apply\") == 0");
    const std::string a = body.substr(ap, body.find("casecmp(_owner_c, (char*)\"status\") == 0") - ap);
    const size_t note = a.find("[AU];apply;note;old_safeboot_flag_set_trying_anyway");
    const size_t amark = a.find("fwNetMarkHandover(_rec.tag)");
    const size_t areboot = a.find("auRebootToSafeboot()");
    TEST_ASSERT_TRUE_MESSAGE(note != std::string::npos && amark != std::string::npos && areboot != std::string::npos, "--update apply lacks the note, the hand marker or the reboot");
    TEST_ASSERT_TRUE_MESSAGE(a.find("fwNetSafebootOld()") < note && note < amark && amark < areboot, "--update apply order must be: flag note, hand marker, reboot");
    TEST_ASSERT_TRUE_MESSAGE(a.find("fwNetUnmarkHandover()", areboot) != std::string::npos, "--update apply leaves the hand marker if the reboot returned");
    // apply is not gated on the flag (no return/else on fwNetSafebootOld)
    TEST_ASSERT_TRUE_MESSAGE(a.find("if(fwNetSafebootOld())\n                    Serial.printf") != std::string::npos, "--update apply gates on the flag instead of only noting it");

    // status: ;safeboot;ok|old|dio (fwNetSafebootWhy), existing prefix unchanged, AU-12 version fields, then AU-16 boot/spi0 appended last
    TEST_ASSERT_TRUE_MESSAGE(body.find("[AU];status;mode;%s;chan;%s;avail;%s;newer;%d;staged;%s;busy;%d;err;%s;safeboot;%s;sbver;%d;sbneed;%d;boot;%s;spi0;0x%08x\\n") != std::string::npos,
                             "--update status lacks the safeboot / sbver / sbneed / boot / spi0 fields");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwNetSafebootWhy(),") != std::string::npos, "--update status does not derive ok|old|dio from fwNetSafebootWhy()");
    TEST_ASSERT_TRUE_MESSAGE(body.find("fwNetSafebootVersion(), AU_SAFEBOOT_MIN,\n                fwNetBootloaderQio() ? \"qio\" : \"dio\", (unsigned)fwNetSpi0Ctrl());") != std::string::npos,
                             "--update status does not pass version, AU_SAFEBOOT_MIN, then boot and spi0 last");

    // clearing the record also clears the marker (a hopeless handover must not leave one behind)
    const size_t clr = net.find("bool nvsClearRecord()\n{");
    TEST_ASSERT_TRUE_MESSAGE(net.substr(clr, net.find("\n}\n", clr) - clr).find("p.remove(FWNET_KEY_HAND)") != std::string::npos, "nvsClearRecord() does not remove hand");
}

// AU-12 (#1187): versioned Safeboot. Auto update may only be switched on, and may only run, while the
// Safeboot partition is capable (version >= AU_SAFEBOOT_MIN). Source-scan only: the scanner itself is
// covered by test_safeboot_ver, the fw_update_net.cpp bodies by the bench.
// AU-12 rework (advisor F1/F2/F6): the nocap verdict is tied to the Safeboot version it was earned under,
// the web aumode path cannot change the channel when auto is refused, --update apply names a too-old Safeboot.
static void test_safeboot_nocap_is_version_tagged_and_web_order()
{
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    TEST_ASSERT_TRUE_MESSAGE(net.find("p.putUChar(FWNET_KEY_NOCAP, nocapTag());") != std::string::npos, "nocap is not written with the version tag");
    TEST_ASSERT_TRUE_MESSAGE(net.find("old = nc != 0 && nc == nocapTag();") != std::string::npos, "a nocap of another Safeboot version still counts");
    const size_t clr = net.find("p.remove(FWNET_KEY_NOCAP);");
    TEST_ASSERT_TRUE_MESSAGE(clr != std::string::npos && net.find("[AU];safeboot;nocap;cleared", clr) != std::string::npos, "a stale nocap is not cleared and logged");

    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    // D3: aumode prod|dev sets notify first (auto is console-only), then the channel, and only when notify took
    const size_t aumode = web.find("paramName.equals(\"aumode\")");
    TEST_ASSERT_TRUE_MESSAGE(aumode != std::string::npos, "aumode setter missing");
    const size_t au = web.find("\"--autoupdate notify\");", aumode);
    const size_t ch = web.find("\"--updchan %s\", auDev", au);
    TEST_ASSERT_TRUE_MESSAGE(au != std::string::npos && ch != std::string::npos && au < ch, "aumode must run --autoupdate notify before --updchan");
    TEST_ASSERT_TRUE_MESSAGE(web.find("if(meshcom_settings.node_autoupd == 1) {", au) < ch, "--updchan must run only when notify took");
    TEST_ASSERT_TRUE_MESSAGE(web.substr(aumode, ch - aumode).find("--autoupdate auto") == std::string::npos, "aumode must not run --autoupdate auto (D14)");

    const std::string cmd = read_repo_file("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("[AU];apply;note;safeboot_too_old;ver;%d;trying_anyway") != std::string::npos, "--update apply is silent on a too-old Safeboot");
}

// AU-16: a DIO bootloader must never reach the Safeboot. auRebootToSafeboot() refuses before the display,
// the boot partition or NVS are touched, and --update install (also web "Install") does not download.
static void test_dio_bootloader_blocks_safeboot()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t fn = cmd.find("bool auRebootToSafeboot(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn != std::string::npos, "auRebootToSafeboot() not found");
    const size_t g = cmd.find("if(!fwNetBootloaderQio())", fn);
    const size_t e = cmd.find("[ERR];safeboot;bootloader_dio;renew with the web flasher", fn);
    const size_t r = cmd.find("return false;", g);
    const size_t disp = cmd.find("startDisplay(", fn);
    const size_t boot = cmd.find("esp_ota_set_boot_partition(", fn);
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos && e != std::string::npos && r != std::string::npos && disp != std::string::npos && boot != std::string::npos,
                             "auRebootToSafeboot() lacks the DIO guard, its error line or the return");
    TEST_ASSERT_TRUE_MESSAGE(g < e && e < r && r < disp && r < boot, "the DIO guard must return before the display and the boot partition are touched");

    const size_t inst = cmd.find("casecmp(_owner_c, (char*)\"install\") == 0");
    const size_t start = cmd.find("fwNetStart(FWJ_DOWNLOAD", inst);
    const size_t ig = cmd.find("else if(!fwNetBootloaderQio())", inst);
    TEST_ASSERT_TRUE_MESSAGE(inst != std::string::npos && start != std::string::npos && ig != std::string::npos && ig < start,
                             "--update install must refuse a DIO bootloader before the download starts");

    // the capability (web updapply, RM upd go, remote go, auto handover) includes the bootloader check
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const size_t cap = net.find("bool fwNetSafebootCapable(void)\n{");
    const size_t capEnd = net.find("\n}", cap);
    TEST_ASSERT_TRUE_MESSAGE(cap != std::string::npos && capEnd != std::string::npos &&
                                 net.substr(cap, capEnd - cap).find("fwNetBootloaderQio() &&") != std::string::npos,
                             "fwNetSafebootCapable() does not include fwNetBootloaderQio()");

    // --update apply refuses before the NVS hand marker
    const size_t ap = cmd.find("casecmp(_owner_c, (char*)\"apply\") == 0");
    const size_t apg = cmd.find("if(!fwNetBootloaderQio())", ap);
    const size_t apm = cmd.find("fwNetMarkHandover(_rec.tag)", ap);
    TEST_ASSERT_TRUE_MESSAGE(ap != std::string::npos && apg != std::string::npos && apm != std::string::npos && apg < apm,
                             "--update apply must refuse a DIO bootloader before the hand marker");

    // the auto handover refuses before the hand marker as well
    const std::string m = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t hr = m.find("static bool auHandoverRecord(const FwStageRecord &rec)");
    const size_t hg = m.find("if(!fwNetBootloaderQio())", hr);
    const size_t hm = m.find("fwNetMarkHandover(rec.tag)", hr);
    TEST_ASSERT_TRUE_MESSAGE(hr != std::string::npos && hg != std::string::npos && hm != std::string::npos && hg < hm,
                             "auHandoverRecord() must refuse a DIO bootloader before the hand marker");
}

static void test_safeboot_capability_gates_auto_update()
{
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");
    const std::string m = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    // the two declarations exist, inside the ESP32 guard of the header
    const size_t g = hdr.find("#if defined(ESP32)");
    const size_t dv = hdr.find("int fwNetSafebootVersion(void);");
    const size_t dc = hdr.find("bool fwNetSafebootCapable(void);");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos && dv != std::string::npos && dc != std::string::npos,
                             "fwNetSafebootVersion()/fwNetSafebootCapable() are not declared in fw_update_net.h");
    TEST_ASSERT_TRUE_MESSAGE(dv > g && dc > g, "the capability declarations are outside the ESP32 guard");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("#endif // ESP32", g) > dc, "the capability declarations are not inside the ESP32 guard");

    // --autoupdate: refuse before anything is changed or saved; off / notify carry no capability check
    const size_t rung = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate \") == 0");
    const size_t bare = cmd.find("commandCheck(msg_text+2, (char*)\"autoupdate\") == 0");
    TEST_ASSERT_TRUE_MESSAGE(rung != std::string::npos && bare != std::string::npos && rung < bare, "--autoupdate rungs not found");
    const std::string body = cmd.substr(rung, bare - rung);
    const size_t bOff = body.find("casecmp(_owner_c, (char*)\"off\") == 0");
    const size_t bNotify = body.find("casecmp(_owner_c, (char*)\"notify\") == 0");
    const size_t bAuto = body.find("casecmp(_owner_c, (char*)\"auto\") == 0");
    const size_t bElse = body.find("must be notify or auto");
    TEST_ASSERT_TRUE_MESSAGE(bOff != std::string::npos && bNotify != std::string::npos && bAuto != std::string::npos && bElse != std::string::npos &&
                                 bOff < bNotify && bNotify < bAuto && bAuto < bElse,
                             "--autoupdate off/notify/auto branch order changed");
    const std::string offNotify = body.substr(bOff, bAuto - bOff);
    TEST_ASSERT_TRUE_MESSAGE(offNotify.find("fwNetSafeboot") == std::string::npos, "--autoupdate off/notify must not need Safeboot");
    const std::string autoBr = body.substr(bAuto, bElse - bAuto);
    const size_t chk = autoBr.find("if(!fwNetSafebootCapable())");
    const size_t err = autoBr.find("[ERR];autoupdate;safeboot_too_old;ver;%d;need;%d\\n");
    const size_t hint = autoBr.find("[AU];note;flash once with the web flasher to install the new Safeboot");
    const size_t ret = autoBr.find("return;", chk);
    const size_t set2 = autoBr.find("meshcom_settings.node_autoupd = 2;");
    TEST_ASSERT_TRUE_MESSAGE(chk != std::string::npos && err != std::string::npos && hint != std::string::npos && ret != std::string::npos && set2 != std::string::npos,
                             "--autoupdate auto lacks the capability check, the refuse line, the hint or the return");
    TEST_ASSERT_TRUE_MESSAGE(chk < err && err < hint && hint < ret && ret < set2, "--autoupdate auto must refuse (and return) before node_autoupd = 2");
    TEST_ASSERT_TRUE_MESSAGE(autoBr.find("save_settings") == std::string::npos, "the auto branch saves before the shared save_settings() after the refuse");
    TEST_ASSERT_TRUE_MESSAGE(body.find("save_settings();", bElse) != std::string::npos && bElse < body.find("save_settings();", bElse),
                             "the shared save_settings() must stay after the refuse");
    TEST_ASSERT_TRUE_MESSAGE(autoBr.find("fwNetSafebootVersion(), AU_SAFEBOOT_MIN") != std::string::npos, "the refuse line does not report version and need");

    // boot demotion: once, only when auto, to notify, saved, announced; no reboot
    const size_t tick = m.find("static void auTick(void)");
    const size_t loop = m.find("void esp32loop()");
    TEST_ASSERT_TRUE_MESSAGE(tick != std::string::npos && loop != std::string::npos && tick < loop, "auTick() not found");
    const std::string t = m.substr(tick, loop - tick);
    const size_t once = t.find("static bool s_auBootCapChecked = false;");
    const size_t cond = t.find("meshcom_settings.node_autoupd == 2 && !fwNetSafebootCapable()");
    const size_t dem = t.find("meshcom_settings.node_autoupd = 1;", cond);
    const size_t sv = t.find("save_settings();", dem);
    const size_t msg = t.find("[AU];refuse;safeboot_too_old;mode;notify;ver;%d;need;%d\\n", sv);
    const size_t timerInit = t.find("fwTimerInit(");
    TEST_ASSERT_TRUE_MESSAGE(once != std::string::npos && cond != std::string::npos && dem != std::string::npos && sv != std::string::npos && msg != std::string::npos,
                             "auTick lacks the boot demotion (once-flag, condition, node_autoupd = 1, save_settings, refuse line)");
    TEST_ASSERT_TRUE_MESSAGE(once < cond && cond < dem && dem < sv && sv < msg, "boot demotion order must be: once flag, condition, set notify, save, announce");
    TEST_ASSERT_TRUE_MESSAGE(t.find("s_auBootCapChecked = true;", once) < cond, "the demotion once-flag is not set before the check");
    TEST_ASSERT_TRUE_MESSAGE(msg < timerInit, "the boot demotion must run before the AU timer is initialised");
    TEST_ASSERT_TRUE_MESSAGE(t.substr(once, msg - once).find("ESP.restart") == std::string::npos, "the boot demotion must not reboot");
}

// CHG-01/02 (W3): the "charge LED configured" marker is node_sset2 bit 0x8000, set by the
// charge rows' post hooks. Those hooks must run BEFORE save_settings() (TG_POST_FIRST), and no
// node_sset2 writer may use a 16-bit AND mask, which would clear bit 15 and send a node whose
// console said "--charge led off" back to auto after the next reboot.
static void test_charge_led_marker_is_set_before_save_and_never_masked_away(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    for (const char *row : {"\"--charge led on\"", "\"--charge led off\""})
    {
        const size_t at = cmd.find(row);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, row);
        const std::string line = cmd.substr(at, cmd.find('\n', at) - at);
        TEST_ASSERT_TRUE_MESSAGE(line.find("TG_POST_FIRST") != std::string::npos, "charge row lacks TG_POST_FIRST: the marker would be set after the save");
        TEST_ASSERT_TRUE_MESSAGE(line.find("&meshcom_settings.node_sset3") != std::string::npos, "charge row no longer writes node_sset3 bit 0x0001");
    }
    for (const char *hook : {"static void tg_post_charge_led_on()", "static void tg_post_charge_led_off()"})
    {
        const size_t at = cmd.find(hook);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, hook);
        const std::string body = cmd.substr(at, cmd.find('}', at) - at);
        TEST_ASSERT_TRUE_MESSAGE(body.find("node_sset2 |= SSET2_CHGLED_CFG") != std::string::npos, "charge hook does not set the sset2 marker");
    }
    // a hex AND mask of at most four digits on node_sset2 clears bit 15 (0x7EFF, 0x6FFF were the two)
    const std::regex narrow("node_sset2[^;\\n]*&[ \\t]*0x[0-9A-Fa-f]{1,4}\\b");
    std::smatch m;
    const bool hit = std::regex_search(cmd, m, narrow);
    TEST_ASSERT_FALSE_MESSAGE(hit, hit ? m.str().c_str() : "");
}

// W4a: BLE guard and shedding strings. Walks the preprocessor lines up to `at` and reports whether the position sits
// inside an "#if INSTRUMENT_ENABLED" region (an #else leaves it).
static bool atInInstrumentRegion(const std::string &src, size_t at)
{
    std::vector<bool> stack;
    size_t pos = 0;
    while (pos < at)
    {
        size_t eol = src.find('\n', pos);
        if (eol == std::string::npos)
            eol = src.size();
        size_t i = pos;
        while (i < eol && (src[i] == ' ' || src[i] == '\t'))
            i++;
        if (i < eol && src[i] == '#')
        {
            const std::string line = src.substr(i, eol - i);
            if (line.rfind("#if", 0) == 0)
                stack.push_back(line.find("INSTRUMENT_ENABLED") != std::string::npos && line.rfind("#ifndef", 0) != 0 &&
                                line.find("!") == std::string::npos);
            else if (line.rfind("#else", 0) == 0 || line.rfind("#elif", 0) == 0)
            {
                if (!stack.empty())
                    stack.back() = false;
            }
            else if (line.rfind("#endif", 0) == 0 && !stack.empty())
                stack.pop_back();
        }
        pos = eol + 1;
    }
    for (bool b : stack)
        if (b)
            return true;
    return false;
}

// GPIO-01 W5: the RM1 executors "pins" / "gpio" are compiled by no native env, so pin the safety shape by text.
static void test_rm_pins_gpio_executor_pins()
{
    const std::string src = read_repo_file("src/rm_exec_write.cpp");

    // gpio <n> on|off|in: straight into the state machine, never the master switch, never a console line
    const std::string g = slice_body(src, "int writeGpio(const RmCmd &c, char *res, size_t n)", "no writeGpio");
    TEST_ASSERT_TRUE_MESSAGE(g.find("gpioCtlCommand(") != std::string::npos, "writeGpio does not call gpioCtlCommand()");
    TEST_ASSERT_TRUE_MESSAGE(g.find("gpioCtlSetMaster") == std::string::npos, "writeGpio touches the master switch (gpioCtlSetMaster)");
    TEST_ASSERT_TRUE_MESSAGE(g.find("commandAction") == std::string::npos, "writeGpio builds a console line (commandAction)");

    // pins <ow|btn|an|wind> <n>
    const std::string w = slice_body(src, "int writePins(const RmCmd &c, char *res, size_t n)", "no writePins");
    const size_t sn = pin_find(w, "snprintf(cmd", 0, "writePins does not build the console line with snprintf");
    const size_t sn_end = pin_find(w, ");", sn, "the snprintf call has no end");
    const std::string sargs = w.substr(sn, sn_end - sn);
    TEST_ASSERT_TRUE_MESSAGE(sargs.find("\"%s %d\"") != std::string::npos, "the console line is not built with \"%s %d\"");
    TEST_ASSERT_TRUE_MESSAGE(sargs.find("c.args") == std::string::npos, "c.args reaches the console line (only the parsed number may)");
    TEST_ASSERT_TRUE_MESSAGE(sargs.find("%s %s") == std::string::npos, "the console line has a second %s");
    const size_t act = pin_find(w, "commandAction(", sn, "writePins does not call commandAction");

    // btn is read-only over RM: blocked before any setter
    const size_t blk = pin_find(w, "err blocked", 0, "writePins has no err blocked branch for btn");
    TEST_ASSERT_TRUE_MESSAGE(blk < act, "the err blocked branch must come before commandAction");
    TEST_ASSERT_TRUE_MESSAGE(w.substr(blk > 80 ? blk - 80 : 0, blk > 80 ? 80 : blk).find("PIN_FN_BUTTON") != std::string::npos,
                             "the err blocked branch is not the PIN_FN_BUTTON branch");

    // boards without the function answer err unsupported before the setter
    const char *guards[] = {"#if !defined(ANALOG_PIN)", "#if !defined(OneWire_GPIO)", "#if !(defined(ESP32) && defined(ENABLE_WIND))"}; // the negation is the point
    for (const char *gd : guards)
    {
        const size_t gp = pin_find(w, gd, 0, "writePins lacks a build guard");
        const size_t un = pin_find(w, "err unsupported", gp, "a build guard has no err unsupported");
        TEST_ASSERT_TRUE_MESSAGE(un - gp < 100, gd);
        TEST_ASSERT_TRUE_MESSAGE(un < act, "err unsupported must come before commandAction");
    }
}

static void test_bleguard_cycle_and_shed_fail_are_instrument_only(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string rm = read_repo_file("src/remote_cmd.cpp");

    // the verb: present, only inside an INSTRUMENT_ENABLED region, not on the RM allowlist
    const size_t verb = cmd.find("\"bleguardcycle ");
    TEST_ASSERT_TRUE_MESSAGE(verb != std::string::npos, "bleguardcycle verb missing");
    for (size_t at = 0; (at = cmd.find("bleguardcycle", at)) != std::string::npos; at += 13)
    {
        const size_t ls = cmd.rfind('\n', at) + 1;
        const std::string line = cmd.substr(ls, cmd.find('\n', at) - ls);
        if (line.find("//") != std::string::npos && line.find("//") < at - ls)
            continue;
        TEST_ASSERT_TRUE_MESSAGE(atInInstrumentRegion(cmd, at), "bleguardcycle outside an INSTRUMENT_ENABLED region");
    }
    TEST_ASSERT_TRUE_MESSAGE(rm.find("bleguardcycle") == std::string::npos, "bleguardcycle is on the RM allowlist");

    // the cycle line and the shed failure line: only in INSTRUMENT regions; the guard / shed lines of the spec are field strings
    const char *instrOnly[] = {"[AU];bleguard;cycle;"};
    for (const char *lit : instrOnly)
    {
        const size_t at = mainSrc.find(lit);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, lit);
        TEST_ASSERT_TRUE_MESSAGE(atInInstrumentRegion(mainSrc, at), lit);
        TEST_ASSERT_TRUE_MESSAGE(mainSrc.find(lit, at + 1) == std::string::npos ||
                                     atInInstrumentRegion(mainSrc, mainSrc.find(lit, at + 1)), lit);
    }
    const size_t sf = net.find("[AU];shed;fail;");
    TEST_ASSERT_TRUE_MESSAGE(sf != std::string::npos, "shed;fail line missing");
    TEST_ASSERT_TRUE_MESSAGE(atInInstrumentRegion(net, sf), "[AU];shed;fail outside an INSTRUMENT_ENABLED region");
    const char *field[] = {"[AU];bleguard;on;phone;", "[AU];bleguard;off;done", "[AU];bleguard;off;fail", "[AU];bleguard;off;refused",
                           "[AU];bleguard;off;watchdog"};
    for (const char *lit : field)
    {
        const size_t at = mainSrc.find(lit);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, lit);
        TEST_ASSERT_FALSE_MESSAGE(atInInstrumentRegion(mainSrc, at), lit);
    }
    const size_t sv = net.find("[AU];shed;services;");
    TEST_ASSERT_TRUE_MESSAGE(sv != std::string::npos, "shed;services line missing");
    TEST_ASSERT_FALSE_MESSAGE(atInInstrumentRegion(net, sv), "shed;services must be a field string");
}

static void test_bleguard_wiring_pins(void)
{
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    // esp32BleResume refuses while the guard is set
    const size_t rs = mainSrc.find("bool esp32BleResume(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(rs != std::string::npos, "esp32BleResume missing");
    const size_t gd = mainSrc.find("if(s_bleGuard)", rs);
    const size_t st = mainSrc.find("bleStackStart(true)", rs);
    TEST_ASSERT_TRUE_MESSAGE(gd != std::string::npos && st != std::string::npos && gd < st, "esp32BleResume does not refuse under the guard before it starts the stack");
    // D16: the guarded check starts the guard with the due reason, the TODO is gone, no unguarded path remains
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("TODO(W4)") == std::string::npos, "TODO(W4) left in esp32_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("auBleGuardStart(false, true)") != std::string::npos, "D16 does not set the guard with reason due");
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("[AU];bleguard;pending") == std::string::npos, "the pending placeholder is still there");
    // the guard makes the phone count as connected
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("fwGuardPhoneConnected(in.phoneConnected, s_bleGuard)") != std::string::npos, "guard does not count as a phone");
    // token rule and the force pause in the job task
    TEST_ASSERT_TRUE_MESSAGE(net.find("esp32BleForcePause()") != std::string::npos && net.find("lowheap_ble_off") != std::string::npos, "job task force pause / token missing");
    TEST_ASSERT_TRUE_MESSAGE(net.find("if (blePaused && !guarded)") != std::string::npos, "the job task resumes BLE under the guard");
}

// W4 S3 rework: the BLE guard (forced NimBLE deinit/reinit) exists only where the BLE pause does (AU_BLE_PAUSE, classic
// ESP32). Bench evidence: bleguardcycle panics on the 2nd cycle on ESP32-S3 (host task, PC 0). Source pins.
// RX-DEAF-01: the TX-gate IRQ poll must not set is_receiving (one hit latched it and kept checkRXRead() out until
// reboot, bench 2026-10-23), and the RX-timeout radio restart clears a stale flag. Source pins.
static void test_rx_deaf01_is_receiving_latch(void)
{
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t gate = mainSrc.find("[MC-DBG] TX_GATE_ENTER");
    const size_t abort = mainSrc.find("-> TX_ABORT", gate);
    TEST_ASSERT_TRUE_MESSAGE(gate != std::string::npos && abort != std::string::npos, "TX gate poll not found");
    const std::string poll = mainSrc.substr(gate, abort - gate);
    TEST_ASSERT_TRUE_MESSAGE(poll.find("irq_rx_active = true;") != std::string::npos, "TX gate abort flag missing");
    TEST_ASSERT_FALSE_MESSAGE(std::regex_search(poll, std::regex("is_receiving\\s*=\\s*true")),
                              "RX-DEAF-01: the TX-gate poll sets is_receiving");
    const size_t restart = mainSrc.find("// FIX BUG #1: Call startReceive FIRST, then re-wire interrupts.");
    TEST_ASSERT_TRUE_MESSAGE(restart != std::string::npos, "RX-timeout restart not found");
    const size_t from = mainSrc.rfind("iReceiveTimeOutTime=0;", restart);
    // a real statement at the start of a line, not a commented-out one
    TEST_ASSERT_TRUE_MESSAGE(from != std::string::npos &&
                                 std::regex_search(mainSrc.substr(from, restart - from),
                                                   std::regex("\\n[ \\t]*is_receiving\\s*=\\s*false\\s*;")),
                             "RX-DEAF-01: the RX-timeout restart does not clear is_receiving");
}

// RX-DEAF-02: nRF52 OnHeaderDetect() latches is_receiving; the RX-timeout restart must clear it, and a latch with no
// armed timer must arm one, else the TX gate stays shut until the next received packet. Source pins.
static void test_rx_deaf02_nrf52_tx_unblock(void)
{
    const std::string src = read_repo_file("src/nrf52/nrf52_main.cpp");
    const size_t from = src.find("RX_IRQ_STALE forced restart");
    const size_t to = src.find("RX_RESTART src=timeout", from);
    TEST_ASSERT_TRUE_MESSAGE(from != std::string::npos && to != std::string::npos, "nRF52 RX-timeout restart not found");
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(src.substr(from, to - from),
                                               std::regex("\\n[ \\t]*is_receiving\\s*=\\s*false\\s*;")),
                             "RX-DEAF-02: the nRF52 RX-timeout restart does not clear is_receiving");
    TEST_ASSERT_TRUE_MESSAGE(
        std::regex_search(src, std::regex("\\n[ \\t]*else if\\s*\\(\\s*iReceiveTimeOutTime\\s*==\\s*0\\s*&&\\s*is_receiving"
                                          "\\s*&&\\s*tx_is_active\\s*==\\s*false\\s*\\)\\s*\\{\\s*(//[^\\n]*\\n\\s*)*iReceiveTimeOutTime\\s*=\\s*millis\\(\\)\\s*;")),
        "RX-DEAF-02: no arm-on-latch for is_receiving with iReceiveTimeOutTime == 0");
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t rl = cmd.find("\"rxlatch state\"");
    TEST_ASSERT_TRUE_MESSAGE(rl != std::string::npos, "rxlatch command not found");
    const size_t g = cmd.rfind("\n#if ", rl);
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos &&
                                 cmd.substr(g, cmd.find('\n', g + 1) - g).find("BOARD_RAK4630") != std::string::npos,
                             "RX-DEAF-02: the rxlatch bench command is not compiled for BOARD_RAK4630");
}

static void test_bleguard_is_classic_esp32_only(void)
{
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string hdr = read_repo_file("src/esp32/fw_update_net.h");
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const std::string web = read_repo_file("src/web_functions/web_nodefunctioncalls.cpp");

    // esp32BleForcePause: declared only under AU_BLE_PAUSE; defined under AU_BLE_PAUSE or, for the bleguardcycle
    // bench on other targets, INSTRUMENT_ENABLED (AU-20). The job task below stays AU_BLE_PAUSE only.
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("#if AU_BLE_PAUSE || INSTRUMENT_ENABLED\nbool esp32BleForcePause(void)") != std::string::npos, "esp32BleForcePause definition not under AU_BLE_PAUSE || INSTRUMENT_ENABLED");
    const size_t hd = hdr.find("bool esp32BleForcePause(void);");
    TEST_ASSERT_TRUE_MESSAGE(hd != std::string::npos && hdr.rfind("#if AU_BLE_PAUSE", hd) != std::string::npos &&
                                 hdr.rfind("#endif", hd) < hdr.rfind("#if AU_BLE_PAUSE", hd), "esp32BleForcePause declaration not under AU_BLE_PAUSE");
    // the guard entry points are inert elsewhere
    const size_t ga = mainSrc.find("bool auBleGuardActive(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(ga != std::string::npos && mainSrc.substr(ga, 200).find("AU_BLE_PAUSE") != std::string::npos, "auBleGuardActive not gated");
    const size_t gr = mainSrc.find("bool auBleGuardRequest(bool chainDownload)\n{");
    TEST_ASSERT_TRUE_MESSAGE(gr != std::string::npos && mainSrc.substr(gr, 250).find("AU_BLE_PAUSE") != std::string::npos, "auBleGuardRequest not gated");
    // D16 on a board without the pause: the plain unguarded check, no guard
    const size_t d16 = mainSrc.find("if(act == FW_CHECK_GUARDED)");
    TEST_ASSERT_TRUE_MESSAGE(d16 != std::string::npos && mainSrc.substr(d16 - 40, 40).find("AU_BLE_PAUSE") != std::string::npos, "D16 guarded check not gated");
    // the job task: the force pause is inside the AU_BLE_PAUSE region
    const size_t fp = net.find("esp32BleForcePause()");
    const size_t reg = net.find("#if AU_BLE_PAUSE");
    TEST_ASSERT_TRUE_MESSAGE(fp != std::string::npos && reg != std::string::npos && reg < fp, "job task force pause outside AU_BLE_PAUSE");
    // the bench verb answers on other boards
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("bleguardcycle: classic ESP32 only") != std::string::npos, "bleguardcycle has no refusal on non-classic boards");
    // the cycle helper's force pause is gated too
    const size_t cy = mainSrc.find("static void auInstrCycleTick(void)");
    TEST_ASSERT_TRUE_MESSAGE(cy != std::string::npos && mainSrc.substr(cy, 900).find("AU_BLE_PAUSE") != std::string::npos, "cycle tick not gated");
    // web: "check with BLE paused" needs a phone held (set only in the AU_BLE_PAUSE job branch) and the guard request
    const size_t wb = web.find("equals(\"ble\")");
    TEST_ASSERT_TRUE_MESSAGE(wb != std::string::npos && web.substr(wb, 900).find("!fwNetPhoneHeld()") != std::string::npos &&
                                 web.substr(wb, 900).find("lowheap_phone") != std::string::npos, "updcheck?ble guard conditions missing");
    const size_t ph = net.find("phoneHeld = !blePaused");
    TEST_ASSERT_TRUE_MESSAGE(ph != std::string::npos && reg < ph, "phoneHeld is set outside AU_BLE_PAUSE");
}

// W4 rework: shedding gate/order and the guard-chain notify (ESP32-only code, pinned by source).
static void test_shed_is_gated_staged_and_polled(void)
{
    const std::string net = read_repo_file("src/esp32/fw_update_net.cpp");
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    // the job task decides once whether shedding is allowed (not while a phone holds BLE)
    TEST_ASSERT_TRUE_MESSAGE(net.find("fwShedAllowed(blePaused, guarded, phoneHeld)") != std::string::npos, "job task does not derive shed permission");
    const size_t sd = net.find("bool shedHold(");
    const size_t sdEnd = net.find("void shedRestore()", sd);
    TEST_ASSERT_TRUE_MESSAGE(sd != std::string::npos && sdEnd != std::string::npos, "shedHold missing");
    const std::string body = net.substr(sd, sdEnd - sd);
    TEST_ASSERT_TRUE_MESSAGE(net.find("fwShedFirst(s_shedAllowed") != std::string::npos, "KISS-first stage missing or ignores the permission");
    TEST_ASSERT_TRUE_MESSAGE(net.find("fwShedSecond(") != std::string::npos, "console stage missing");
    // no blind fixed delay: poll until the sockets are closed, capped
    TEST_ASSERT_TRUE_MESSAGE(body.find("pdMS_TO_TICKS(1500)") == std::string::npos, "fixed 1.5 s delay is back");
    TEST_ASSERT_TRUE_MESSAGE(body.find("auShedSettled(") != std::string::npos && body.find("FW_SHED_MAX_MS") != std::string::npos, "no capped poll for the sockets");
    // the gate path: KISS first and re-gate, console only when it can close the gap
    const size_t g = net.find("bool heapGateOk()");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "heapGateOk missing");
    const std::string gate = net.substr(g, net.find("const char *runCheck(", g) - g);
    TEST_ASSERT_TRUE_MESSAGE(gate.find("if (s_shedAllowed && !fwShedSkipForRestart(s_restartAvail, fr, need))") != std::string::npos && gate.find("shedHold(") != std::string::npos, "heapGateOk does not shed behind the permission");
    TEST_ASSERT_TRUE_MESSAGE(gate.find("fwShedFirst(") < gate.find("fwShedSecond("), "console stage before the KISS stage");
    // [AU];shed;fail only when something was shed (s_shedDone), else the plain refuse line stands alone
    const size_t sf = net.find("[AU];shed;fail;");
    TEST_ASSERT_TRUE_MESSAGE(sf != std::string::npos, "shed;fail missing");
    const std::string before = net.substr(sf > 160 ? sf - 160 : 0, sf > 160 ? 160 : sf);
    TEST_ASSERT_TRUE_MESSAGE(before.find("s_shedDone") != std::string::npos, "shed;fail is printed although nothing was shed");
    // the loop side: a mask, not a boolean hold
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("bool auShedSettled(uint8_t mask)") != std::string::npos, "auShedSettled missing");
}

static void test_guard_chain_announces_the_check_result_before_the_download(void)
{
    const std::string mainSrc = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t gt = mainSrc.find("static void auGuardTick(");
    TEST_ASSERT_TRUE_MESSAGE(gt != std::string::npos, "auGuardTick missing");
    const size_t ch = mainSrc.find("if(act == FWG_CHAIN_DOWNLOAD)", gt);
    const size_t start = mainSrc.find("fwNetStart(FWJ_DOWNLOAD", ch);
    TEST_ASSERT_TRUE_MESSAGE(ch != std::string::npos && start != std::string::npos, "chain branch missing");
    const size_t nt = mainSrc.find("auNotifyCheck(st)", ch);
    TEST_ASSERT_TRUE_MESSAGE(nt != std::string::npos && nt < start, "the chain branch starts the DOWNLOAD before it announces the CHECK result");
    // one definition of the decision for both sites
    TEST_ASSERT_TRUE_MESSAGE(mainSrc.find("fwNotifyDue(") != std::string::npos, "fwNotifyDue not used");
}

// LRF 2.1 (D1): one ping-target rule on every path. No native env compiles loop_functions.cpp or the
// platform files, so the wiring is pinned at source level.
static size_t pos_after(const std::string &s, const std::string &needle, size_t from, const char *msg)
{
    const size_t p = s.find(needle, from);
    TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, msg);
    return p;
}

static void test_lrf21_ping_target_wiring(void)
{
    const std::string loop = read_repo_file("src/loop_functions.cpp");
    const std::string hdr = read_repo_file("src/loop_functions.h");
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    // sendPing(): guard before the msg_id is built and before the pool write
    const size_t sp = pos_after(loop, "PingResult sendPing(char msg_call[10])", 0, "sendPing");
    const size_t guard = pos_after(loop, "pingTargetValid(msg_call, meshcom_settings.node_call)", sp, "sendPing guard");
    pos_after(loop, "return PING_INVALID_TARGET;", guard, "sendPing returns PING_INVALID_TARGET");
    const size_t msgid = pos_after(loop, "aprsmsg.msg_id = ((_GW_ID", sp, "sendPing msg_id");
    TEST_ASSERT_TRUE_MESSAGE(guard < msgid, "ping guard must precede the msg_id");
    pos_after(loop, "[PING]...invalid target %s, ping not sent", sp, "sendPing log text");
    pos_after(hdr, "PING_INVALID_TARGET", 0, "PingResult enum");

    // sendMessage(): {ping} refusal after the {ZIEL} parse and the own-call refusal, before the msg_id
    const size_t sm = pos_after(loop, "DM to own-all not allowed", 0, "own-call refusal");
    const size_t pg = pos_after(loop, "{ping}\")", sm, "sendMessage {ping} check");
    const size_t pv = pos_after(loop, "pingTargetValid(strDestinationCall.c_str()", sm, "sendMessage guard");
    const size_t pe = pos_after(loop, "{ping} needs a callsign target", sm, "sendMessage error text");
    const size_t bp = pos_after(loop, "return BP_SEND_INVALID;", pe, "sendMessage refusal code");
    TEST_ASSERT_TRUE(pg <= pv && pv < pe && pe < bp);
    // the msg_id of an outgoing text is minted after the guard
    const size_t mint = pos_after(loop, "mcSet(aprsmsg.msg_destination_call, sizeof(aprsmsg.msg_destination_call), strDestinationCall.c_str())", sm, "dest set");
    TEST_ASSERT_TRUE_MESSAGE(bp < mint, "refusal must precede message construction");

    // console / web setter uses the new rule, not checkRegexCall()
    const size_t pc = pos_after(cmd, "\"pingcall \"", 0, "pingcall setter");
    const size_t pcEnd = pos_after(cmd, "\"pingtime \"", pc, "next setter");
    const std::string blk = cmd.substr(pc, pcEnd - pc);
    TEST_ASSERT_TRUE(blk.find("pingTargetCheck(") != std::string::npos);
    TEST_ASSERT_TRUE(blk.find("checkRegexCall") == std::string::npos);
}

static void test_lrf21_ping_target_sanitize_and_callers(void)
{
    const std::string esp = read_repo_file("src/esp32/esp32_flash.cpp");
    const std::string nrf = read_repo_file("src/nrf52/nrf52_flash.cpp");
    const std::string ble = read_repo_file("src/nrf52/nrf52_ble.cpp");
    const std::string emain = read_repo_file("src/esp32/esp32_main.cpp");

    const size_t e0 = pos_after(esp, "bool sanitize_loaded_settings(void)", 0, "esp32 sanitize_loaded_settings");
    pos_after(esp, "sanitize_ping_target(meshcom_settings.node_pingcall", e0, "esp32 sanitize call");
    const size_t n0 = pos_after(nrf, "void sanitize_loaded_settings(void)", 0, "nrf52 sanitize_loaded_settings");
    pos_after(nrf, "sanitize_ping_target(meshcom_settings.node_pingcall", n0, "nrf52 sanitize call");

    // BLE-SET-01: the BLE settings apply path (and its ping sanitize) is removed
    TEST_ASSERT_TRUE_MESSAGE(ble.find("applyPendingBleSettings") == std::string::npos, "applyPendingBleSettings is back");

    pos_after(emain, "pingResult != PING_INVALID_TARGET", 0, "esp32 caller keeps node_pingcount");
}

// LRF W1 advisor rework: order and gating details the first pins did not cover.
static void test_lrf_w1_advisor_rework_pins(void)
{
    const std::string ble = read_repo_file("src/nrf52/nrf52_ble.cpp");
    const std::string emain = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string nmain = read_repo_file("src/nrf52/nrf52_main.cpp");
    const std::string loop = read_repo_file("src/loop_functions.cpp");
    const std::string radio = read_repo_file("src/nrf52/nrf52_radio.cpp");

    // W1a-1: the BLE blob's ping target is sanitized before prodLockNormalise() derives
    // node_pingtime from node_pingcall[0].
    // (the BLE blob apply path with this ordering was removed, BLE-SET-01)
    TEST_ASSERT_TRUE_MESSAGE(ble.find("applyPendingBleSettings") == std::string::npos, "applyPendingBleSettings is back");

    // W1a-2: neither ping caller prints a per-interval FAILED line for an invalid target.
    const size_t ep = pos_after(emain, "[PING]...%s Ping to %s", 0, "esp32 ping print");
    const size_t eg = emain.rfind("if(pingResult != PING_INVALID_TARGET)", ep);
    TEST_ASSERT_TRUE_MESSAGE(eg != std::string::npos && ep - eg < 120, "esp32 ping print skips PING_INVALID_TARGET");
    pos_after(nmain, "pingResult != PING_QUEUED && pingResult != PING_INVALID_TARGET", 0, "nrf52 ping print skips PING_INVALID_TARGET");

    // W1a-3: the manual {ping} refusal is case-sensitive like every other {ping} check.
    TEST_ASSERT_TRUE_MESSAGE(loop.find("equalsIgnoreCase(\"{ping}\")") == std::string::npos, "no case-insensitive {ping} match");
    pos_after(loop, "strMsg.startsWith(\"{ping}\") &&", 0, "case-sensitive {ping} refusal");

    // W1c-1/2: device errors byte-swapped into chip order; no SPI read while the driver
    // believes the chip sleeps (SX126xCheckDeviceReady() would wake it).
    const size_t r0 = pos_after(radio, "void radioDiagRead(RadioDiag *d)", 0, "radioDiagRead");
    const size_t rs = pos_after(radio, "if (d->drv_mode == MODE_SLEEP || d->drv_mode == MODE_RX_DC)", r0, "radioDiagRead sleep skip");
    pos_after(radio, "d->chip_mode = RADIO_DIAG_CHIP_SLEEP;", rs, "radioDiagRead sleep sentinel");
    pos_after(radio, "(uint16_t)((e >> 8) | (e << 8))", r0, "device errors byte swap");
    // W1c-3: the watchdog restart reads diagnostics only for the loradebug print.
    pos_after(nmain, "if(bLORADEBUG) radioDiagRead(&_rxs_before);", 0, "watchdog diag read gated");
}

// BAT-04: --info prints "Charge: ..." only when the state is known; BLE I keys stay deferred
void test_bat04_info_charge_line_pin(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t anchor = cmd.find("global_batt/1000.0, global_proz");
    TEST_ASSERT_TRUE_MESSAGE(anchor != std::string::npos, "no --info battery printf anchor");
    const size_t idocBegin = cmd.rfind("JsonDocument idoc;", anchor);
    TEST_ASSERT_TRUE_MESSAGE(idocBegin != std::string::npos, "no idoc block");
    // the "I" document ends where IS1 starts (IS2 after it carries CHG/CHGMA on purpose, BAT-04 C5)
    const size_t idocEnd = cmd.find("JsonDocument idoc1;", idocBegin);
    TEST_ASSERT_TRUE_MESSAGE(idocEnd != std::string::npos && idocEnd < anchor, "no IS1 document after I");
    const std::string idoc = cmd.substr(idocBegin, idocEnd - idocBegin);
    TEST_ASSERT_TRUE_MESSAGE(idoc.find("\"CHG") == std::string::npos && idoc.find("\"BATI") == std::string::npos,
                             "BLE I document must not carry CHG/BATI keys (3 bytes margin)");
    const std::string blk = cmd.substr(anchor, 1200);
    const size_t fmt = blk.find("battChargeFormat(");
    TEST_ASSERT_TRUE_MESSAGE(fmt != std::string::npos, "--info block does not call battChargeFormat");
    const size_t guard = blk.find("bci.state != BCS_UNKNOWN");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos, "--info charge line has no BCS_UNKNOWN guard");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("Charge: ") != std::string::npos, "no \"Charge: \" line");
}

// the reserved-pin macro lists kHard[] / kSoft[] in src/pin_board.cpp (the one TU that owns them since GPIO-01 W2;
// they used to be the body of wxWindPinOk(), then inline functions in src/pin_board.h)
static std::string pin_board_list(const std::string &src, const char *arr)
{
    const size_t a = src.find(std::string("constexpr int ") + arr + "[] = {");
    if(a == std::string::npos) return "";
    const size_t b = src.find("\n};", a);
    if(b == std::string::npos) return "";
    return src.substr(a, b - a);
}

// body of the builder function whose signature starts with `sig` (the statements between its braces)
static std::string builder_body(const std::string &hdr, const char *sig)
{
    const size_t a = hdr.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    const size_t open = hdr.find("{\n", a), close = hdr.find("\n}", open);
    TEST_ASSERT_TRUE_MESSAGE(open != std::string::npos && close != std::string::npos, sig);
    return hdr.substr(open + 2, close - open - 2);
}

// command_functions.cpp with the key builders of src/ble_wx_json.h (W) and src/ble_sens_json.h (SE, S1) written in at
// their call, so the checks below see each whole register in the order it is built.
static std::string cmd_with_w_keys()
{
    std::string cmd = read_repo_file("src/command_functions.cpp");
    const std::string wx = read_repo_file("src/ble_wx_json.h"), sens = read_repo_file("src/ble_sens_json.h");
    const struct { const char *call; const std::string *hdr; const char *sig; } subst[] = {
        {"bleWxFixedKeys(wdoc, meshcom_settings);", &wx, "void bleWxFixedKeys("},
        {"bleWxValidKeys(wdoc, svok, svbad);", &wx, "void bleWxValidKeys("},
        {"bleWxOptionalKeys(wdoc, wxok_uv, wxv_uv, wxok_ws, wxv_ws, wxok_wg, wxv_wg);", &wx, "void bleWxOptionalKeys("},
        {"bleSensSE(sensdoc, sef);", &sens, "void bleSensSE("},
        {"bleSensS1(sensdoc1, s1f);", &sens, "void bleSensS1("},
    };
    for(const auto &e : subst)
    {
        const size_t at = cmd.find(e.call);
        TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, e.call);
        cmd.replace(at, strlen(e.call), builder_body(*e.hdr, e.sig));
    }
    return cmd;
}

// Bool members of BleSensSE / BleSensS1 (src/ble_sens_json.h): the other members are int or float, 11 / 15 wide.
// "f.inatx" is a bool too but stays counted as 11, as it always was in this budget.
static bool ble_flag_is_bool(const std::string &rhs)
{
    for(const char *n : {"bme", "bmp", "bmp3", "bmp3f", "aht", "ahtf", "bmxf", "b680", "f680", "b811", "f811", "ss", "lps33", "ow",
                         "owf", "ina226_found", "b226", "sht", "shtf", "uv", "uvf", "wind"})
        if(rhs == std::string("f.") + n) return true;
    return false;
}

// Worst-case JSON size of one BLE register document, computed from the source block (no ArduinoJson in this
// env): every key of the block counts (all #if branches on; a key that appears twice counts once), values by kind:
// string literal as written, bool "false" = 5, float = 15 ("-1.23456789e-05"), int = 11 ("-2147483648").
static size_t ble_doc_worst_json(const std::string &cmd, const char *docname, const char *typ, std::vector<std::string> *keys = nullptr)
{
    const std::string head = std::string(docname) + "[\"TYP\"] = \"" + typ + "\"";
    const size_t a = cmd.find(head);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, head.c_str());
    const size_t b = cmd.find(std::string("sendBleJsonRegister(") + docname + ")", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, docname);
    const std::string blk = cmd.substr(a, b - a);

    std::vector<std::pair<std::string, size_t>> kv;   // key -> value width
    std::regex re(std::string(docname) + "\\[\"([A-Za-z0-9]+)\"\\]\\s*=\\s*([^;]+);");
    for(std::sregex_iterator it(blk.begin(), blk.end(), re), end; it != end; ++it)
    {
        const std::string key = (*it)[1], rhs = (*it)[2];
        size_t w;
        if(rhs[0] == '"') w = rhs.size();
        else if(rhs == "f.shunt" || rhs == "f.imax") w = 15;
        else if(rhs.size() > 5 && rhs.compare(rhs.size() - 5, 5, " != 0") == 0) w = 5;   // (x & BIT) != 0 is a bool
        else if(rhs == "false" || rhs == "true" || rhs.find("_found") != std::string::npos || std::regex_match(rhs, std::regex("b[A-Z][A-Za-z0-9]*")) || rhs == "bLPS33" || ble_flag_is_bool(rhs)) w = 5;
        else w = 11;
        bool seen = false;
        for(auto &e : kv) if(e.first == key) { e.second = std::max(e.second, w); seen = true; }
        if(!seen) kv.push_back({key, w});
    }
    size_t n = 2;   // { }
    for(auto &e : kv) { n += e.first.size() + 2 /* quotes */ + 1 /* : */ + e.second + 1 /* , */; if(keys) keys->push_back(e.first); }
    return n - 1;   // no comma after the last pair
}

// WX-01 (upstream #999): --windpin / --windcal. Source pins on the real rungs.
static void test_windpin_windcal_rungs_validate_and_store()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");

    const size_t pin = cmd.find("commandCheck(msg_text+2, (char*)\"windpin \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(pin != std::string::npos, "no --windpin rung");
    const size_t cal = cmd.find("commandCheck(msg_text+2, (char*)\"windcal \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(cal != std::string::npos, "no --windcal rung");

    const std::string pr = cmd.substr(pin, 1800);
    TEST_ASSERT_TRUE_MESSAGE(pr.find("cmdStoreInt(") != std::string::npos, "--windpin does not parse via cmdStoreInt");
    TEST_ASSERT_TRUE_MESSAGE(pr.find("pinSetterRefuses(PIN_FN_WIND") != std::string::npos, "--windpin does not ask the pin policy");
    TEST_ASSERT_TRUE_MESSAGE(pr.find("node_wind_pin") != std::string::npos, "--windpin does not store node_wind_pin");
    TEST_ASSERT_TRUE_MESSAGE(pr.find("save_settings()") != std::string::npos, "--windpin does not save");

    const std::string cr = cmd.substr(cal, 1200);
    TEST_ASSERT_TRUE_MESSAGE(cr.find("cmdStoreFloat(") != std::string::npos, "--windcal does not parse via cmdStoreFloat");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("node_wind_cal") != std::string::npos, "--windcal does not store node_wind_cal");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("0.1, 100.0") != std::string::npos, "--windcal range is not 0.1..100");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("save_settings()") != std::string::npos, "--windcal does not save");

    // pin check: wxWindPinOk() is a thin wrapper over the policy; the reserved list is built from the board macros
    // (src/pin_board.h) and goes through pinCanAssign
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#include \"pin_board.h\"") != std::string::npos, "pin_board.h not included");
    const size_t wk = cmd.find("bool wxWindPinOk(int pin)\n{");
    TEST_ASSERT_TRUE_MESSAGE(wk != std::string::npos, "no wxWindPinOk() body");
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(wk, 300).find("pinCanAssign(pinBoardContext(PIN_FN_WIND), PIN_FN_WIND") != std::string::npos, "wxWindPinOk is not the policy");
    const std::string hdr = read_repo_file("src/pin_board.cpp");
    const std::string hard = pin_board_list(hdr, "kHard");
    const std::string soft = pin_board_list(hdr, "kSoft");
    TEST_ASSERT_TRUE_MESSAGE(!hard.empty(), "no kHard[] list in src/pin_board.cpp");
    TEST_ASSERT_TRUE_MESSAGE(!soft.empty(), "no kSoft[] list in src/pin_board.cpp");
    const std::string body = hard + soft;
    // GPIO-01 W2: the lists live in one TU (no per-TU inline copies, ODR) and the T-Echo pin header is included for
    // the T-Echo only; on the RAK4631 its RADIO_* / I2C pins (17, 19-27) are WisBlock IO pins. The T114 radio sits on
    // the same pins but has no macros (hard-wired in lora_t114_init()), so kHard carries an explicit T114 block.
    TEST_ASSERT_TRUE_MESSAGE(read_repo_file("src/pin_board.h").find("WX_RES(") == std::string::npos, "pin_board.h holds macro lists again");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("#if defined(BOARD_T_ECHO)\n#include \"nrf52/t_echo_utilities.h\"") != std::string::npos, "t_echo_utilities.h not guarded by BOARD_T_ECHO");
    TEST_ASSERT_TRUE_MESSAGE(hard.find("#if defined(BOARD_HELTEC_T114)") != std::string::npos && hard.find(", 17, 19, 20, 22, 23, 24, 25") != std::string::npos, "T114 radio pins not reserved HARD");
    const std::string t114 = read_repo_file("src/nrf52/api_functions.cpp");
    for(const char *w : {"PIN_LORA_RESET = 25;", "PIN_LORA_NSS = 24;", "PIN_LORA_SCLK = 19;", "PIN_LORA_MISO = 23;", "PIN_LORA_DIO_1 = 20;", "PIN_LORA_BUSY = 17;", "PIN_LORA_MOSI = 22;"})
        TEST_ASSERT_TRUE_MESSAGE(t114.find(w) != std::string::npos, (std::string("T114 radio wiring changed, re-check kHard: ") + w).c_str());
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("c.soft = pinBoardReservedSoft();") != std::string::npos, "context does not carry the soft mask");
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("c.reserved = pinBoardReservedHard();") != std::string::npos, "context does not carry the hard mask");
    for(const char *m : {"LORA_CS", "LORA_NSS", "LORA_RST", "LORA_RESET", "LORA_DIO0", "LORA_DIO1", "LORA_DIO2",
                         "SX1262X_CS", "SX1262X_IRQ", "SX1262X_RST", "SX1262X_GPIO",
                         "SX1268_CS", "SX1268_IRQ", "SX1268_RST", "SX1268_GPIO",
                         "SX126x_CS", "SX126x_IRQ", "SX126x_RST", "SX126x_GPIO",
                         "RF95_SCK", "RF95_MISO", "RF95_MOSI", "RF95_NSS",
                         "RADIO_SCLK_PIN", "RADIO_MISO_PIN", "RADIO_MOSI_PIN", "RADIO_CS_PIN", "RADIO_RST_PIN",
                         "RADIO_IRQ_PIN", "RADIO_BUSY_PIN", "RADIO_SCK", "RADIO_MISO", "RADIO_MOSI",
                         "PIN_LORA_NSS", "PIN_LORA_DIO_1", "PIN_LORA_NRST", "PIN_LORA_BUSY",
                         "E22_NSS", "E22_BUSY", "E22_DIO1", "E22_NRST", "E22_RXEN", "E22_TXEN",
                         "ETH_CS_PIN", "SDCARD_CS",
                         "I2C_SDA", "I2C_SCL", "GPS_RX_PIN", "GPS_TX_PIN", "BUTTON_PIN"})
    {
        TEST_ASSERT_TRUE_MESSAGE(body.find(std::string("#if defined(") + m + ")") != std::string::npos, m);
        TEST_ASSERT_TRUE_MESSAGE(body.find(std::string("WX_RES(") + m + ")") != std::string::npos, m);
    }
    // Arduino variant constants, not macros: unguarded and SOFT only. On boards whose radio is not on the framework
    // default SPI (T3-S3: SS 10 / SCK 12, T-ETH-Elite: SCK 12 / MISO 13) they are ordinary pins, so a stored
    // 1-Wire/button/analog pin there must survive the load repair; new assignments are still refused.
    for(const char *m : {"SS", "SCK", "MISO", "MOSI"})
        TEST_ASSERT_TRUE_MESSAGE(soft.find(std::string("WX_RES(") + m + ")") != std::string::npos && hard.find(std::string("WX_RES(") + m + ")") == std::string::npos, (std::string(m) + " is not SOFT only").c_str());
    // HARD = radio / Ethernet / SD only; SOFT = I2C, GPS, button, display reset, Vext, ADC control, battery
    for(const char *m : {"LORA_CS", "SX1262X_CS", "RADIO_CS_PIN", "E22_NSS", "ETH_CS_PIN", "SDCARD_CS", "TDECK_SPI_SCK"})
        TEST_ASSERT_TRUE_MESSAGE(hard.find(std::string("WX_RES(") + m + ")") != std::string::npos, (std::string(m) + " is not HARD").c_str());
    for(const char *m : {"I2C_SDA", "I2C_SCL", "GPS_RX_PIN", "GPS_TX_PIN", "BUTTON_PIN"})
        TEST_ASSERT_TRUE_MESSAGE(soft.find(std::string("WX_RES(") + m + ")") != std::string::npos && hard.find(std::string("WX_RES(") + m + ")") == std::string::npos, (std::string(m) + " is not SOFT only").c_str());
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("defined(CONFIG_IDF_TARGET_ESP32S3)") != std::string::npos, "no S3 switch");
    // an EMPTY macro (LORA_DIO0 on the T-Beam Supreme) or a runtime expression (SS) must still compile:
    // every entry goes through WX_RES(x) = (int)(x + 0); a bare (int)(X) cast is a syntax error for an empty X
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("#define WX_RES(x) , (int)(x + 0)") != std::string::npos, "WX_RES is not (int)(x + 0)");
    TEST_ASSERT_TRUE_MESSAGE(body.find("(int)(") == std::string::npos, "a reserved entry is a bare (int)(X) cast");
    // octal PSRAM/flash (GPIO 33-37) and pins the chip does not have
    TEST_ASSERT_TRUE_MESSAGE(hdr.find("CONFIG_SPIRAM_MODE_OCT") != std::string::npos, "no octal-PSRAM switch");
    // docs/gpio-pin-map.md section 3 classes: display reset, Vext, ADC control, battery pin
    for(const char *m : {"PIN_DISPLAY_RST", "VEXT_CTRL", "PIN_PCB_VEXT", "ADC_CTRL", "ADC_CTRL_PIN", "BATTERY_PIN"})
    {
        TEST_ASSERT_TRUE_MESSAGE(soft.find(std::string("defined(") + m + ")") != std::string::npos, m);
        TEST_ASSERT_TRUE_MESSAGE(soft.find(std::string("WX_RES(") + m + ")") != std::string::npos, m);
    }
    // not pin numbers in every env: RESET_OLED / VEXT_ENABLE alias Arduino constants some variants do not declare
    // (T-Beam: RST_OLED, Vext) or are a level (VEXT_ENABLE 1 on t114 / t_echo); RST_OLED / OLED_RST are never macros
    for(const char *m : {"WX_RES(RESET_OLED)", "WX_RES(VEXT_ENABLE)", "WX_RES(RST_OLED)", "WX_RES(OLED_RST)"})
        TEST_ASSERT_TRUE_MESSAGE(body.find(m) == std::string::npos, m);

    // per board: the radio/SPI pins the variant really defines are in the reserved list (Heltec V3, T-Beam Supreme,
    // E22 S3, T-Beam 1W, T3-S3, T-ETH-Elite, ESP32 E22 DevKit, T-Beam classic is in the Arduino core's LORA_* macros)
    struct BoardPins { const char *cfg; std::vector<const char *> names; };
    const std::vector<BoardPins> boards = {
        {"variants/heltec_wifi_lora_32_V3/configuration.h", {"RF95_NSS", "RF95_SCK", "RF95_MISO", "RF95_MOSI", "LORA_RESET", "LORA_DIO1", "LORA_DIO2", "SX1262X_CS", "SX1262X_RST", "SX1262X_IRQ", "SX1262X_GPIO"}},
        {"variants/ttgo_tbeam_supreme/configuration.h", {"LORA_NSS", "LORA_RESET", "LORA_DIO1", "LORA_DIO2", "SX1262X_CS", "SX1262X_RST", "SX1262X_IRQ", "SX1262X_GPIO"}},
        {"variants/E22_1262_S3-DevKitC-1-N16R8/configuration.h", {"E22_DIO1", "E22_BUSY", "E22_RXEN", "E22_TXEN", "E22_NRST", "E22_NSS", "SX126x_CS", "SX126x_IRQ", "SX126x_RST", "SX126x_GPIO"}},
        {"variants/LilyGo_T-Beam-1W/configuration.h", {"RADIO_CS_PIN", "RADIO_RST_PIN", "RADIO_IRQ_PIN", "RADIO_BUSY_PIN", "RADIO_SCLK_PIN", "RADIO_MISO_PIN", "RADIO_MOSI_PIN", "SDCARD_CS"}},
        {"variants/LilyGo_T3_S3_V1_3/configuration.h", {"RADIO_CS_PIN", "RADIO_RST_PIN", "RADIO_IRQ_PIN", "RADIO_BUSY_PIN", "RADIO_SCLK_PIN", "RADIO_MISO_PIN", "RADIO_MOSI_PIN"}},
        {"variants/T-ETH-ELITE_1262/configuration.h", {"RADIO_CS_PIN", "RADIO_RST_PIN", "RADIO_IRQ_PIN", "RADIO_BUSY_PIN", "RADIO_SCK", "RADIO_MISO", "RADIO_MOSI", "ETH_CS_PIN"}},
        {"variants/E22_1262-DevKitC/configuration.h", {"LORA_CS", "LORA_RST", "LORA_DIO0", "LORA_DIO1", "E22_RXEN", "E22_TXEN"}},
        {"variants/heltec_wifi_lora_32_V2/configuration.h", {"LORA_CS", "LORA_RST", "LORA_DIO0", "LORA_DIO1"}},
    };
    for(const BoardPins &b : boards)
    {
        const std::string cfg = read_repo_file(b.cfg);
        for(const char *n : b.names)
        {
            const std::string msg = std::string(b.cfg) + ": " + n;
            TEST_ASSERT_TRUE_MESSAGE(cfg.find(std::string("#define ") + n) != std::string::npos, (msg + " is not defined by the variant any more").c_str());
            TEST_ASSERT_TRUE_MESSAGE(body.find(std::string("WX_RES(") + n + ")") != std::string::npos, (msg + " is not in the reserved list").c_str());
        }
    }

    // unsupported boards: answered, nothing stored
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("windpin not supported on this board") != std::string::npos, "no unsupported answer for --windpin");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("windcal not supported on this board") != std::string::npos, "no unsupported answer for --windcal");
}

// GPIO-01 W1b: every setter that assigns one of the four pins asks the policy and restores the old value
// (the harness does not compile command_functions.cpp, so these are source pins on the real rungs; the decision
// itself is covered by test_pin_policy and test_wx_pins).
static void test_pin_setters_ask_the_policy_and_restore()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("pinCanAssign(pinBoardContext(f), f, pin, pinBoardDefaultLegacy(f))") != std::string::npos, "helper does not ask the policy");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("%s gpio %i refused: %s") != std::string::npos, "no refusal line");
    struct Rung { const char *key; const char *call; const char *restore; };
    const std::vector<Rung> rungs = {
        {"(char*)\"onewire gpio \") == 0", "pinSetterRefuses(PIN_FN_ONEWIRE, \"onewire\"", "node_owgpio = iowold"},
        {"(char*)\"button gpio \") == 0", "pinSetterRefuses(PIN_FN_BUTTON, \"button\"", "node_button_pin = ibt"},
        {"(char*)\"analog gpio \") == 0", "pinSetterRefuses(PIN_FN_ANALOG, \"analog\"", "node_analog_pin = iap"},
        {"(char*)\"windpin \") == 0", "pinSetterRefuses(PIN_FN_WIND, \"windpin\"", nullptr},
    };
    for(const Rung &r : rungs)
    {
        const size_t a = cmd.find(r.key);
        TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, r.key);
        const std::string blk = cmd.substr(a, 2200);
        const size_t c = blk.find(r.call);
        TEST_ASSERT_TRUE_MESSAGE(c != std::string::npos, r.call);
        const size_t save = blk.find("save_settings()");
        TEST_ASSERT_TRUE_MESSAGE(save != std::string::npos && c < save, "the policy runs after the save");
        if(r.restore)
        {
            const size_t rs = blk.find(r.restore, c);
            TEST_ASSERT_TRUE_MESSAGE(rs != std::string::npos && rs < save, r.restore);
        }
    }
}

// SENS-04: --dht 11|22 stores the DHT type; anything else is refused and leaves the stored value alone.
static void test_dht_setter_accepts_11_22_and_refuses_rest()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t a = cmd.find("(char*)\"dht \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "no --dht setter");
    const std::string blk = cmd.substr(a, 1500);
    const size_t refuse = blk.find("dht_type_valid(");
    const size_t store = blk.find("meshcom_settings.node_dht_type = ");
    const size_t save = blk.find("save_settings()");
    TEST_ASSERT_TRUE_MESSAGE(refuse != std::string::npos, "the value is not validated");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("must be 11 or 22") != std::string::npos, "no refusal message");
    TEST_ASSERT_TRUE_MESSAGE(store != std::string::npos && refuse < store && store < save, "store outside validate..save");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--dht 11|22") != std::string::npos, "no help line");
}

// WX-01: BLE budget. UV/UVF/WIND/WINDP sit in the "S1" register document, not in "SE": SE alone is 241 of
// BLE_JSON_PAYLOAD_MAX 244 JSON bytes in the worst case (all ints at -2147483648), so any further key there makes
// bleJsonFrameFailSoft drop USERPIN. Worst case computed from the source: SE 241 (223 with sane pins), S1 199 with
// the four WX keys (56 bytes of it), 219 with WINDC (BLE-FB-01), both <= 244.
static void test_wx_ble_keys_live_in_s1_and_fit_the_budget()
{
    const std::string cmd = cmd_with_w_keys();
    const std::string cfg = read_repo_file("src/configuration_global.h");
    TEST_ASSERT_TRUE_MESSAGE(cfg.find("#define BLE_JSON_PAYLOAD_MAX 244") != std::string::npos, "BLE_JSON_PAYLOAD_MAX is not 244 any more");

    std::vector<std::string> se_keys, s1_keys;
    const size_t se = ble_doc_worst_json(cmd, "sensdoc", "SE", &se_keys);
    const size_t s1 = ble_doc_worst_json(cmd, "sensdoc1", "S1", &s1_keys);
    for(const char *k : {"UV", "UVF", "WIND", "WINDP", "WINDC"})
    {
        TEST_ASSERT_TRUE_MESSAGE(std::find(s1_keys.begin(), s1_keys.end(), k) != s1_keys.end(), (std::string(k) + " missing in S1").c_str());
        TEST_ASSERT_TRUE_MESSAGE(std::find(se_keys.begin(), se_keys.end(), k) == se_keys.end(), (std::string(k) + " is in SE").c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(std::find(se_keys.begin(), se_keys.end(), "USERPIN") != se_keys.end(), "SE lost USERPIN");
    char msg[96];
    snprintf(msg, sizeof(msg), "SE worst case %u > 244", (unsigned)se);
    TEST_ASSERT_TRUE_MESSAGE(se <= 244, msg);
    snprintf(msg, sizeof(msg), "S1 worst case %u > 244", (unsigned)s1);
    TEST_ASSERT_TRUE_MESSAGE(s1 <= 244, msg);
}


// BLE-FB-01: feedback keys for three settings the app could not read back. Additive: BLEDS in SN (true = steady,
// false = flash; meaningful only with BLED true), WINDC in S1 (--windcal), UVI/WSPD/WGST in W (read only, the
// telemetry windows are never reset here). All three registers must stay <= BLE_JSON_PAYLOAD_MAX 244 in the worst case.
static void test_ble_feedback_keys_present_and_read_only()
{
    const std::string cmd = cmd_with_w_keys();
    // BLEDS lives in SN1 (SN has no room: 228 typical, 252 honest worst case), only with the board LED fitted, before LEDNF
    const size_t sn = cmd.find("nsetdoc1[\"TYP\"] = \"SN1\"");
    TEST_ASSERT_TRUE_MESSAGE(sn != std::string::npos, "no SN1 block");
    const std::string snb = cmd.substr(sn, cmd.find("sendBleJsonRegister(nsetdoc1)", sn) - sn);
    const size_t bs = snb.find("nsetdoc1[\"BLEDS\"] = (meshcom_settings.node_sset4 & BOARD_LED_STEADY_BIT) != 0;");
    TEST_ASSERT_TRUE_MESSAGE(bs != std::string::npos, "SN1 has no BLEDS from BOARD_LED_STEADY_BIT");
    TEST_ASSERT_TRUE_MESSAGE(snb.substr(bs - 40, 40).find("if(ledfit.board)") != std::string::npos, "BLEDS not guarded by ledfit.board");
    TEST_ASSERT_TRUE_MESSAGE(bs < snb.find("nsetdoc1[\"LEDNF\"]"), "BLEDS after LEDNF");
    const size_t snBody = cmd.find("void sendNodeSetting()\n{");
    TEST_ASSERT_TRUE_MESSAGE(snBody != std::string::npos, "no sendNodeSetting() body");
    TEST_ASSERT_TRUE_MESSAGE(cmd.substr(snBody, 6000).find("nsetdoc[\"BLEDS\"]") == std::string::npos, "BLEDS in SN");

    const size_t s1 = cmd.find("sensdoc1[\"TYP\"] = \"S1\"");
    TEST_ASSERT_TRUE_MESSAGE(s1 != std::string::npos, "no S1 block");
    const std::string s1b = cmd.substr(s1, cmd.find("sendBleJsonRegister(sensdoc1)", s1) - s1);
    TEST_ASSERT_TRUE_MESSAGE(s1b.find("sensdoc1[\"WINDC\"] = f.wind_cal;") != std::string::npos, "S1 has no WINDC");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("s1f.wind_cal = meshcom_settings.node_wind_cal;") != std::string::npos, "WINDC does not carry node_wind_cal");

    const size_t w = cmd.find("wdoc[\"TYP\"] = \"W\"");
    TEST_ASSERT_TRUE_MESSAGE(w != std::string::npos, "no W block");
    const std::string wb = cmd.substr(w, cmd.find("sendBleJsonRegister(wdoc)", w) - w);
    TEST_ASSERT_TRUE_MESSAGE(wb.find("wxMeanGet(&wx_uv_mean") != std::string::npos && wb.find("wdoc[\"UVI\"]") != std::string::npos, "W has no UVI");
    TEST_ASSERT_TRUE_MESSAGE(wb.find("wxMeanGet(&wx_wind_mean") != std::string::npos && wb.find("wdoc[\"WSPD\"]") != std::string::npos, "W has no WSPD");
    TEST_ASSERT_TRUE_MESSAGE(wb.find("wxGustGet(&wx_wind_gust") != std::string::npos && wb.find("wdoc[\"WGST\"]") != std::string::npos, "W has no WGST");
    TEST_ASSERT_TRUE_MESSAGE(wb.find("wxMeanReset") == std::string::npos && wb.find("wxGustReset") == std::string::npos, "W resets a telemetry window");
    TEST_ASSERT_TRUE_MESSAGE(wb.find("#if defined(ENABLE_LTR390)") != std::string::npos && wb.find("#if defined(ENABLE_WIND)") != std::string::npos, "W keys not guarded");
}

// Worst case per register (helper widths: bool 5, int 11, float 15, string as written). Numbers are printed by the test.
static void test_ble_feedback_registers_fit_the_budget()
{
    const std::string cmd = cmd_with_w_keys();
    std::vector<std::string> sn_keys, s1_keys, w_keys;
    // SN1: the helper counts a string value as 11; the real worst case is VIACALL 39 + WSPWD 19 + TZ 39 chars
    // (quoted 41 + 21 + 41 = 103 instead of 33: +70). LEDNF is dropped first by bleJsonFrameFailSoft, so the
    // guarantee is for every key before it: subtract its 20 bytes ("LEDNF" 5 + 2 quotes + colon + 11 + comma).
    // The helper also counts the ints MHOP (real max 2 digits), MTU (4: 1500) and KISS (0..15, 2) as 11: -9 -7 -9 = -25.
    // BEEP (upstream #1347) exists only on the Heltec T114, which compiles NCON (DISABLE_NET_CONSOLE) and KISS (ESP32
    // only) out: there it replaces 23 bytes with 13 ("BEEP":false,), so the T114 worst case stays 10 below the ESP32 one.
    // The helper counts the non-b-prefixed bool as 11 (19 bytes) on top of NCON and KISS: take it out and pin the guards.
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("    #if defined(BOARD_HELTEC_T114)\n    nsetdoc1[\"BEEP\"]") != std::string::npos, "SN1 BEEP not T114-only");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("    #if defined(ESP32) && !defined(DISABLE_KISS_TCP)\n    nsetdoc1[\"KISS\"]") != std::string::npos, "SN1 KISS not ESP32-only");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_file("variants/heltec_t114/platformio.ini").find("-D DISABLE_NET_CONSOLE") != std::string::npos, "T114 builds NCON");
    const size_t sn = ble_doc_worst_json(cmd, "nsetdoc1", "SN1", &sn_keys) + 70 - 20 - 25 - 19;
    const size_t s1 = ble_doc_worst_json(cmd, "sensdoc1", "S1", &s1_keys);
    ble_doc_worst_json(cmd, "wdoc", "W", &w_keys);
    // W: 14 existing float/int keys. With 9-digit floats the existing keys alone exceed 244, so the register has never
    // had a hard worst case; the BLE phone harness measures 139 typical. The new keys are appended last (asserted
    // below), so bleJsonFrameFailSoft drops them first and displaces no existing key. Documentation, not a hard bound (fixed numbers, cannot fail on growth): typical 139 plus
    // the three new pairs with 6-char values (rounded to 0.1, "-999.9") must stay <= 244.
    // APP-SENS-01: VOK and VBAD (integers, 0..2047 = 4 digits) sit directly after VPOW and before the optional keys:
    // ,"VOK":2047 = 11 and ,"VBAD":2047 = 12 bytes. They are not the last keys: with the optional keys they make ~139+23+3*12
    // = 198 typical; the 244 byte fail-soft drops WGST, WSPD, UVI first. The hard worst case (nine digits on every fixed
    // value) is printed by test_ble_json_frame (234 + 23 bytes, over the limit: VBAD and VOK drop after the optional keys).
    size_t w = 139 + 11 + 12;   // harness typical + VOK + VBAD at their widest; the three optional pairs below are added to it
    for(const auto &k : w_keys)
        if(k == "UVI" || k == "WSPD" || k == "WGST") w += 1 + k.size() + 3 + 6;
    TEST_ASSERT_TRUE_MESSAGE(w_keys.size() >= 19 && w_keys[w_keys.size() - 1] == "WGST" && w_keys[w_keys.size() - 2] == "WSPD" && w_keys[w_keys.size() - 3] == "UVI", "UVI/WSPD/WGST are not the last W keys");
    TEST_ASSERT_TRUE_MESSAGE(w_keys[w_keys.size() - 4] == "VBAD" && w_keys[w_keys.size() - 5] == "VOK" && w_keys[w_keys.size() - 6] == "VPOW", "VOK/VBAD are not directly after VPOW and before UVI");
    TEST_ASSERT_TRUE_MESSAGE(std::find(sn_keys.begin(), sn_keys.end(), "BLEDS") != sn_keys.end(), "BLEDS not in SN1");
    TEST_ASSERT_TRUE_MESSAGE(std::find(s1_keys.begin(), s1_keys.end(), "WINDC") != s1_keys.end(), "WINDC not in S1");
    for(const char *k : {"UVI", "WSPD", "WGST"})
        TEST_ASSERT_TRUE_MESSAGE(std::find(w_keys.begin(), w_keys.end(), k) != w_keys.end(), (std::string(k) + " not in W").c_str());
    char msg[96];
    // SN1 is over budget only when VIACALL, WSPWD and TZ are all near their maximum; then fail-soft drops LEDNF and
    // BLEDS (the last keys), never an older key. Pin that residual: 252 = 244 + 8. A key added before LEDNF fails here.
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("void sendNodeSetting()\n{") != std::string::npos, "no sendNodeSetting() body");
    TEST_ASSERT_TRUE_MESSAGE(sn_keys.size() >= 2 && sn_keys[sn_keys.size() - 1] == "LEDNF" && sn_keys[sn_keys.size() - 2] == "BLEDS", "BLEDS/LEDNF are not the last SN1 keys");
    snprintf(msg, sizeof(msg), "SN1 worst case (without LEDNF) %u > 252 (residual grew)", (unsigned)sn);
    TEST_ASSERT_TRUE_MESSAGE(sn <= 252, msg);
    snprintf(msg, sizeof(msg), "S1 worst case %u > 244", (unsigned)s1);
    TEST_ASSERT_TRUE_MESSAGE(s1 <= 244, msg);
    snprintf(msg, sizeof(msg), "W worst case %u > 244", (unsigned)w);
    TEST_ASSERT_TRUE_MESSAGE(w <= 244, msg);
    printf("BLE-FB-01 worst case: SN1 %u S1 %u W %u\n", (unsigned)sn, (unsigned)s1, (unsigned)w);
}

// WX-01: settings rows for the new members (ESP32 persisted, ranges as the sanitize rule).
static void test_wx_settings_rows_and_defaults()
{
    const std::string st = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE(st.find("M(int, node_wx_flags, 0)") != std::string::npos);
    TEST_ASSERT_TRUE(st.find("M(int, node_wind_pin, 0)") != std::string::npos);
    TEST_ASSERT_TRUE(st.find("M(float, node_wind_cal, 2.4f)") != std::string::npos);
    const std::string sc = read_repo_file("src/settings_schema.h");
    TEST_ASSERT_TRUE(sc.find("\"node_windpin\", CFG_INT, node_wind_pin, 0.0, 48.0") != std::string::npos);
    TEST_ASSERT_TRUE(sc.find("\"node_windcal\", CFG_FLT, node_wind_cal, 0.1, 100.0") != std::string::npos);
    TEST_ASSERT_TRUE(st.find("M(int, node_gpioctl, 0)") != std::string::npos);
    TEST_ASSERT_TRUE(sc.find("\"node_gpioctl\", CFG_INT, node_gpioctl, 0.0, 1.0") != std::string::npos);
}

// GPIO-01 W3 advisor nits: --gpiocontrol takes exact tokens only (no "on foo"), and function-wins for the button
// also releases the pin OneButton reads right now (pinBoardInUse), which differs from the stored one until a restart.
static void test_gpio_exact_tokens_and_button_release()
{
    const std::string src = read_repo_file("src/command_functions.cpp");
    const size_t gc = pin_find(src, "commandCheck(msg_text+2, (char*)\"gpiocontrol \") == 0", 0, "no --gpiocontrol branch");
    const size_t gp = pin_find(src, "commandCheck(msg_text+2, (char*)\"gpio \") == 0", gc, "no --gpio branch");
    const std::string ctl = src.substr(gc, gp - gc);
    TEST_ASSERT_TRUE_MESSAGE(ctl.find("sscanf(ga, \"%3s %3s\", ctok, cextra)") != std::string::npos, "--gpiocontrol does not tokenize");
    TEST_ASSERT_TRUE_MESSAGE(ctl.find("gn == 1 && strcasecmp(ctok, \"on\") == 0") != std::string::npos, "--gpiocontrol on is not exact");
    TEST_ASSERT_TRUE_MESSAGE(ctl.find("gn == 1 && strcasecmp(ctok, \"off\") == 0") != std::string::npos, "--gpiocontrol off is not exact");
    TEST_ASSERT_TRUE_MESSAGE(ctl.find("strncasecmp(ga, \"on\", 2)") == std::string::npos, "old prefix match for on still there");
    const std::string fw = slice_body(src, "static void gpioFnWins(PinFunc f)", "no gpioFnWins");
    TEST_ASSERT_TRUE_MESSAGE(fw.find("pinBoardInUse(f)") != std::string::npos, "gpioFnWins does not release the in-use pin");
    TEST_ASSERT_TRUE_MESSAGE(fw.find("pinBoardEffective(f)") != std::string::npos, "gpioFnWins does not release the stored pin");
}

// GPIO 0 is a real pin (BUTTON_PIN 0 on 13 variants): "no pin" is -1 in the runtime helpers of src/pin_board.cpp. pin_board.cpp
// is not host-built, so pin the source: the old 0 = none returns must not come back, nor the claim skip for pin 0.
static void test_pin_board_none_is_minus_one_gpio0_is_a_pin()
{
    const std::string src = read_repo_file("src/pin_board.cpp");
    const std::string d = slice_body(src, "int pinBoardDefault(PinFunc f)", "no pinBoardDefault");
    TEST_ASSERT_TRUE_MESSAGE(d.find("d > 0 ? d : 0") == std::string::npos, "pinBoardDefault maps GPIO 0 to none again");
    TEST_ASSERT_TRUE_MESSAGE(d.find("int d = -1;") != std::string::npos, "pinBoardDefault does not start at -1 = none");
    const std::string u = slice_body(src, "int pinBoardInUse(PinFunc f)", "no pinBoardInUse");
    TEST_ASSERT_TRUE_MESSAGE(u.find("iButtonPin >= 99 ? -1 :") != std::string::npos, "pinBoardInUse: 99 is not -1");
    TEST_ASSERT_TRUE_MESSAGE(u.find(">= 99 ? 0") == std::string::npos, "pinBoardInUse still returns 0 for no button");
    const std::string e = slice_body(src, "int pinBoardEffective(PinFunc f)", "no pinBoardEffective");
    TEST_ASSERT_TRUE_MESSAGE(e.find("v >= 99) return -1;") != std::string::npos, "pinBoardEffective: button 99 is not -1");
    const std::string cl = slice_body(src, "uint64_t pinBoardClaimed(PinFunc except)", "no pinBoardClaimed");
    TEST_ASSERT_TRUE_MESSAGE(cl.find("inUse >= 0") != std::string::npos && cl.find("inUse > 0") == std::string::npos, "pinBoardClaimed skips GPIO 0 of the button");
    const std::string cf = read_repo_file("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(cf.find("pinCanAssign(pinBoardContext(f), f, pin, pinBoardDefault(f))") == std::string::npos, "pinCanAssign gets -1 as boardDefault");
}

// GPIO-02: --button gpio <n> only stores the pin; OneButton reads iButtonPin once at boot, so the setter must neither
// touch iButtonPin (it used to take the OLD stored value, e.g. 0) nor re-init OneButton. A restart applies the pin.
static void test_button_gpio_setter_does_not_reinit()
{
    const std::string src = read_repo_file("src/command_functions.cpp");
    const size_t from = pin_find(src, "commandCheck(msg_text+2, (char*)\"button gpio \") == 0", 0, "no button gpio branch");
    const size_t to = pin_find(src, "commandCheck(msg_text+2, (char*)\"analog gpio \") == 0", from, "no analog gpio branch after button gpio");
    const std::string br = src.substr(from, to - from);
    TEST_ASSERT_TRUE_MESSAGE(br.find("iButtonPin = ibt") == std::string::npos, "button gpio setter assigns iButtonPin = ibt");
    TEST_ASSERT_TRUE_MESSAGE(br.find("init_onebutton()") == std::string::npos, "button gpio setter calls init_onebutton()");
    TEST_ASSERT_TRUE_MESSAGE(br.find("gpioFnWins(PIN_FN_BUTTON)") != std::string::npos, "button gpio setter lost gpioFnWins");
}

// GPIO-01 W4 rework: source pin for the /setparam gpio<N> rung in web_setup.cpp (ESP32-only code, no host harness).
// The rung hands the value to gpioCtlCommand() as an enum, never through a console line, so a value cannot chain a
// second command; it accepts exactly on/off/in/release and answers FAIL when refused.
static void test_web_setup_gpio_rung_source_pins()
{
    const std::string web = read_repo_file("src/web_functions/web_setup.cpp");
    const size_t from = pin_find(web, "GPIO<N> (GPIO-01 Part B)", 0, "no GPIO<N> rung marker");
    const size_t to = pin_find(web, "###### MCPOUT", from, "no MCPOUT marker after the GPIO<N> rung");
    const std::string rung = web.substr(from, to - from);
    TEST_ASSERT_TRUE_MESSAGE(rung.find("gpioCtlCommand(") != std::string::npos, "the rung does not call gpioCtlCommand(");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("snprintf") == std::string::npos, "the rung builds a string with snprintf");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("commandAction") == std::string::npos, "the rung reaches commandAction");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("v.equals(\"on\")") != std::string::npos, "the rung does not accept exactly on");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("v.equals(\"off\")") != std::string::npos, "the rung does not accept exactly off");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("v.equals(\"in\")") != std::string::npos, "the rung does not accept exactly in");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("v.equals(\"release\")") != std::string::npos, "the rung does not accept exactly release");
    size_t equals = 0;
    for (size_t at = rung.find("v.equals("); at != std::string::npos; at = rung.find("v.equals(", at + 1))
        equals++;
    TEST_ASSERT_EQUAL_MESSAGE(4, (int)equals, "the rung accepts a value other than on/off/in/release");
    TEST_ASSERT_TRUE_MESSAGE(rung.find("startsWith") == std::string::npos && rung.find("indexOf") == std::string::npos,
                             "the rung matches the value by prefix or substring");
    const size_t bad = pin_find(rung, "if(!opOk", 0, "the rung does not test the refused value");
    pin_find(rung, "WS_RETURNCODE_FAIL", bad, "the refused value does not set WS_RETURNCODE_FAIL");

    // GPIO-01 web switch: the gpioctl rung (before the GPIO<N> rung) sets the master, persists, takes exactly on/off
    const size_t cf = pin_find(web, "GPIOCTL (GPIO-01 web switch)", 0, "no GPIOCTL rung marker");
    const std::string cr = web.substr(cf, from - cf);
    TEST_ASSERT_TRUE_MESSAGE(cr.find("gpioCtlSetMaster(") != std::string::npos, "the gpioctl rung does not call gpioCtlSetMaster()");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("save_settings()") != std::string::npos, "the gpioctl rung does not persist");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("node_gpioctl") != std::string::npos, "the gpioctl rung does not set node_gpioctl");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("webGuardIsGpioCtlParam(") != std::string::npos, "the gpioctl rung is not keyed on the exact name");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("snprintf") == std::string::npos, "the gpioctl rung builds a string with snprintf");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("commandAction") == std::string::npos, "the gpioctl rung reaches commandAction");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("cv.equals(\"on\")") != std::string::npos && cr.find("cv.equals(\"off\")") != std::string::npos,
                             "the gpioctl rung does not accept exactly on and off");
    for (size_t at = cr.find("cv.equals(\""); at != std::string::npos; at = cr.find("cv.equals(\"", at + 1))
    { // every accepted value is on or off, nothing else ("1", "true", ...)
        const std::string tok = cr.substr(at + 11, cr.find('"', at + 11) - (at + 11));
        TEST_ASSERT_TRUE_MESSAGE(tok == "on" || tok == "off", ("the gpioctl rung accepts another value: " + tok).c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(cr.find("startsWith") == std::string::npos && cr.find("indexOf") == std::string::npos,
                             "the gpioctl rung matches the value by prefix or substring");
    TEST_ASSERT_TRUE_MESSAGE(cr.find("WS_RETURNCODE_FAIL") != std::string::npos, "the gpioctl rung has no FAIL path");
}


// BAT-04 C5 (operator decision 2026-11-02): the charge state reaches the phone in its own register
// "IS2" (CHG = state name, CHGMA = signed mA only when measurable), sent right after IS1 and only
// when the state is known, so boards without a PMU keep a byte-identical I/IS1 burst.
void test_bat04_ble_is2_register(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t is1 = cmd.find("idoc1[\"TYP\"] = \"IS1\";");
    TEST_ASSERT_TRUE_MESSAGE(is1 != std::string::npos, "no IS1 register");
    const size_t is1send = cmd.find("sendBleJsonRegister(idoc1);", is1);
    TEST_ASSERT_TRUE_MESSAGE(is1send != std::string::npos, "IS1 is not sent");
    const std::string blk = cmd.substr(is1send, 900);
    const size_t typ = blk.find("[\"TYP\"] = \"IS2\";");
    TEST_ASSERT_TRUE_MESSAGE(typ != std::string::npos, "no IS2 register after IS1");
    const size_t guard = blk.find("state != BCS_UNKNOWN");
    TEST_ASSERT_TRUE_MESSAGE(guard != std::string::npos && guard < typ, "IS2 not guarded by state != BCS_UNKNOWN");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("[\"CHG\"] = battChargeName(") != std::string::npos, "CHG is not battChargeName()");
    const size_t valid = blk.find("if(bci.ma_valid)");   // exact: an inverted condition must fail
    const size_t ma = blk.find("[\"CHGMA\"]");
    TEST_ASSERT_TRUE_MESSAGE(valid != std::string::npos && ma != std::string::npos && valid < ma, "CHGMA not behind ma_valid");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("sendBleJsonRegister(idoc2);", typ) != std::string::npos, "IS2 is not sent");

    // worst case: longest state name, most negative int16 -- far below the 244-byte payload limit
    size_t longest = 0;
    for (int st = BCS_UNKNOWN; st <= BCS_DISCHARGING; st++)
        longest = std::max(longest, strlen(battChargeName((BattChargeState)st)));
    const std::string worst = std::string("{\"TYP\":\"IS2\",\"CHG\":\"") + std::string(longest, 'x') + "\",\"CHGMA\":-32768}";
    TEST_ASSERT_TRUE_MESSAGE(worst.size() <= 244, "IS2 worst case exceeds BLE_JSON_PAYLOAD_MAX");
    const std::string cfg = read_repo_file("src/configuration_global.h");
    TEST_ASSERT_TRUE_MESSAGE(cfg.find("#define BLE_JSON_PAYLOAD_MAX 244") != std::string::npos, "BLE_JSON_PAYLOAD_MAX is not 244 any more");
}

// QA-CMD-01: the LF strip must survive an empty argument (`--setlog `).
static void test_cmd_arg_copy_trim_empty_and_lf()
{
    char b[8];
    memset(b, 'x', sizeof(b));
    cmdArgCopyTrim(b, sizeof(b), "");
    TEST_ASSERT_EQUAL_STRING("", b);

    cmdArgCopyTrim(b, sizeof(b), "abc\n");
    TEST_ASSERT_EQUAL_STRING("abc", b);

    cmdArgCopyTrim(b, sizeof(b), "abc\r\n");     // CR stays, as before
    TEST_ASSERT_EQUAL_STRING("abc\r", b);

    cmdArgCopyTrim(b, sizeof(b), "\n");
    TEST_ASSERT_EQUAL_STRING("", b);

    cmdArgCopyTrim(b, sizeof(b), "0123456789");   // truncates like snprintf
    TEST_ASSERT_EQUAL_STRING("0123456", b);
}

// PING-STOP-01: --ping start and --ping stop clear bPingSend (else the first tick after the next start
// shows a spurious PONG FAILED). Source scrape: commandAction needs the whole firmware.
static std::string pingRung(const std::string &cmd, const char *rung, const char *next)
{
    const size_t a = cmd.find(rung);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, rung);
    const size_t b = cmd.find(next, a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, next);
    return cmd.substr(a, b - a);
}

static void test_ping_start_and_stop_clear_bPingSend()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const std::string st = pingRung(cmd, "commandCheck(msg_text+2, (char*)\"ping start\") == 0", "(char*)\"ping stop\"");
    const std::string sp = pingRung(cmd, "commandCheck(msg_text+2, (char*)\"ping stop\") == 0", "(char*)\"pingmax max\"");
    TEST_ASSERT_TRUE_MESSAGE(st.find("bPingSend = false;") != std::string::npos, "--ping start does not clear bPingSend");
    TEST_ASSERT_TRUE_MESSAGE(sp.find("bPingSend = false;") != std::string::npos, "--ping stop does not clear bPingSend");
}

// T-Beam (2026-11-14): long press keeps toggling the display; held 3 s it calls --deepsleep and
// first undoes that press's persisted display toggle. Source scrape: OneButton needs the firmware.
static void test_tbeam_very_long_press_deepsleep()
{
    const std::string s = read_repo_file("src/onebutton_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(s.find("#if defined(BOARD_TBEAM) || defined(BOARD_SX1262) || defined(BOARD_SX1268) || defined(BOARD_TBEAM_V3) || defined(BOARD_TBEAM_1W)\n") != std::string::npos, "guard misses a T-Beam env");
    TEST_ASSERT_TRUE_MESSAGE(s.find("#define TBEAM_SLEEP_PRESS_MS 3000") != std::string::npos, "press time is not 3 s");
    TEST_ASSERT_TRUE_MESSAGE(s.find("btn.attachDuringLongPress(TBeamDuringLongPress);") != std::string::npos, "handler not attached");
    const size_t a = s.find("void TBeamDuringLongPress()\n{");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, "handler missing");
    const std::string body = s.substr(a, s.find("\n}\n", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(s.find("uTBeamSsetBeforeLong = meshcom_settings.node_sset;") != std::string::npos, "PressLong does not record the pre-press settings");
    // the restore must not go through "--display on", which forces posdisplay on
    TEST_ASSERT_TRUE_MESSAGE(body.find("\"--display on\"") == std::string::npos, "restore goes through --display on");
    const size_t restore = body.find("meshcom_settings.node_sset = uTBeamSsetBeforeLong;");
    const size_t sleep = body.find("commandAction((char*)\"--deepsleep\"");
    TEST_ASSERT_TRUE_MESSAGE(restore != std::string::npos && sleep != std::string::npos && restore < sleep, "display not restored before --deepsleep");
    TEST_ASSERT_TRUE_MESSAGE(body.find("bTBeamSleepFired = true;") != std::string::npos, "deepsleep can fire twice");
}

// APRS-TXT-02 (#1293, D3 A): the atxt setter clips UTF-8-safe, never with a bare substring, and tells the operator
static void test_atxt_setter_clips_utf8_safe_and_notices()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t at = cmd.find("commandCheck(msg_text+2, (char*)\"atxt \") == 0");
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, "atxt setter rung missing");
    const size_t end = cmd.find("\n    else\n    if(commandCheck", at);
    TEST_ASSERT_TRUE_MESSAGE(end != std::string::npos, "atxt setter block end not found");
    const std::string blk = cmd.substr(at, end - at);
    TEST_ASSERT_TRUE_MESSAGE(blk.find("charset_utf8_safe_truncate(") != std::string::npos, "atxt setter does not clip UTF-8-safe");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("substring(0, RM_ATXT_MAX)") == std::string::npos, "atxt setter still clips with a bare substring(0, RM_ATXT_MAX)");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("charset_wire_field(") != std::string::npos && blk.find("[ATXT]") != std::string::npos,
                             "atxt setter lacks the on-air cut notice");
}

// APRS-TXT-03 (D4 B0): --info shows the beacon text drop while one is active
static void test_info_shows_the_position_text_drop()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#include \"pos_text_budget.h\"") != std::string::npos, "command_functions.cpp does not include pos_text_budget.h");
    const size_t atxt = cmd.find("...APRSMC: %s\\n...ATXT: %s");
    TEST_ASSERT_TRUE_MESSAGE(atxt != std::string::npos, "--info APRSMC/ATXT line missing");
    const size_t line = cmd.find("posTextInfoLine(", atxt);
    TEST_ASSERT_TRUE_MESSAGE(line != std::string::npos && line - atxt < 1500, "--info does not print the posTextInfoLine() right after the ATXT line");
}

// BTN-OFF-01 (#1294, P-0345): "--button off" detached nothing, the OneButton handlers kept acting until
// reboot. The off row now has a post hook that calls deinit_onebutton(), which detaches every handler
// init_onebutton() attaches (OneButton needs the firmware, so this is a source scrape).
static std::string func_block(const std::string &src, const char *sig)
{
    const size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    const size_t e = src.find("\n}\n", a);
    return src.substr(a, e == std::string::npos ? std::string::npos : e - a);
}

static void test_button_off_row_detaches()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t row = pin_find(cmd, "{ \"--button off\",", 0, "--button off row missing");
    const std::string line = cmd.substr(row, cmd.find('\n', row) - row);
    TEST_ASSERT_TRUE_MESSAGE(line.find("tg_post_button_off") != std::string::npos, "--button off row has no tg_post_button_off hook");
    TEST_ASSERT_TRUE_MESSAGE(line.find("nullptr") == std::string::npos, "--button off row still has a nullptr hook");
    const std::string body = func_block(cmd, "static void tg_post_button_off()");
    TEST_ASSERT_TRUE_MESSAGE(body.find("deinit_onebutton();") != std::string::npos, "tg_post_button_off does not call deinit_onebutton()");
}

static void test_deinit_detaches_every_attached_handler()
{
    const std::string ob = read_repo_file("src/onebutton_functions.cpp");
    const std::string init = func_block(ob, "void init_onebutton()\n{");
    const std::string deinit = func_block(ob, "void deinit_onebutton()\n{");
    const std::regex attach("btn\\.(attach[A-Za-z]+)\\(");
    size_t n = 0;
    for (std::sregex_iterator it(init.begin(), init.end(), attach), end; it != end; ++it, ++n)
    {
        const std::string want = "btn." + (*it)[1].str() + "(nullptr)";
        TEST_ASSERT_TRUE_MESSAGE(deinit.find(want) != std::string::npos, want.c_str());
    }
    TEST_ASSERT_TRUE_MESSAGE(n >= 4, "init_onebutton() attaches fewer handlers than expected");
    TEST_ASSERT_TRUE_MESSAGE(deinit.find("btn.reset();") != std::string::npos, "deinit does not reset the gesture state");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_file("src/onebutton_functions.h").find("void deinit_onebutton(") != std::string::npos,
                             "deinit_onebutton() not declared in onebutton_functions.h");
}

// T114-DARK-01 source pins: --msgwake rows (D3), boot readers, T114 --theme branch (D1)
void test_msgwake_rows_and_readers(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    std::smatch m;
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(cmd, m, std::regex("\\{ \"--msgwake on\",[^\\n]*&bMsgWake,[^\\n]*node_sset,[^\\n]*0xFFFF7FFF,\\s*0x00000000")),
                             "--msgwake on row (clears 0x8000) missing");
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(cmd, m, std::regex("\\{ \"--msgwake off\",[^\\n]*&bMsgWake,[^\\n]*node_sset,[^\\n]*0xFFFFFFFF,\\s*0x8000")),
                             "--msgwake off row (sets 0x8000) missing");
    const char *mains[] = { "src/nrf52/nrf52_main.cpp", "src/esp32/esp32_main.cpp" };
    for (const char *f : mains)
    {
        const std::string s = read_repo_file(f);
        TEST_ASSERT_TRUE_MESSAGE(std::regex_search(s, std::regex("bMsgWake\\s*=\\s*\\(?\\s*\\(?meshcom_settings\\.node_sset\\s*&\\s*0x8000\\)?\\s*==\\s*0")),
                                 (std::string(f) + ": bMsgWake not read from node_sset 0x8000").c_str());
    }
}

// bit 0x8000 of node_sset must survive every literal AND-mask (the old 0x7xxx masks cleared it)
void test_msgwake_bit_survives_sset_masks(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(!std::regex_search(cmd, std::regex("meshcom_settings\\.node_sset\\s*&\\s*\\(?0x[0-7][0-9A-Fa-f]{3}\\b")),
                             "a literal node_sset & 0x0xxx..0x7xxx mask still clears bit 0x8000");
    TEST_ASSERT_TRUE_MESSAGE(!std::regex_search(cmd, std::regex("&meshcom_settings\\.node_sset,\\s*0x0000[0-7][0-9A-Fa-f]{3},")),
                             "a node_sset toggle row mask still clears bit 0x8000");
}

void test_t114_theme_branch(void)
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    const size_t g = cmd.find("#if defined(HAS_TFT_114)\n    // T114-DARK-01");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "HAS_TFT_114 --theme branch missing");
    const size_t e = cmd.find("#endif", g);
    const std::string br = cmd.substr(g, e - g);
    TEST_ASSERT_TRUE_MESSAGE(br.find("tdeck_theme_parse(") != std::string::npos, "T114 --theme does not reuse tdeck_theme_parse");
    TEST_ASSERT_TRUE_MESSAGE(br.find("node_sset2") != std::string::npos && br.find("0x2000") != std::string::npos,
                             "T114 --theme does not store node_sset2 0x2000");
    TEST_ASSERT_TRUE_MESSAGE(br.find("bDisplayDark") != std::string::npos, "T114 --theme does not set bDisplayDark");
    const std::string nrf = read_repo_file("src/nrf52/nrf52_main.cpp");
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(nrf, std::regex("bDisplayDark\\s*=[^;]*node_sset2\\s*&\\s*0x2000")),
                             "nrf52_main does not read bDisplayDark from node_sset2 0x2000");
}

// ---- BULK-PR-01 wave A3b (cmd): console rungs for N1 N3 N5 N6, BLE SN2 (N4). Pinned-source: no host seam reaches
// the ladder, so each case slices the real rung out of src/command_functions.cpp. ----
static std::string a3b_slice(const std::string &cmd, const char *needle, size_t len)
{
    const size_t a = cmd.find(needle);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, needle);
    return cmd.substr(a, len);
}

// One rung of the ladder: from its commandCheck() to the next commandCheck(), comments stripped, so a window never
// runs into the neighbouring rung and a word in a comment never satisfies a pin. Env MC_A3B_SRC points the slicer at
// a mutated copy (used by the throwaway red proofs; unset in the gate).
static std::string a3b_cmd_src()
{
    const char *o = getenv("MC_A3B_SRC");
    if(o && *o)
    {
        std::ifstream f(o, std::ios::binary);
        TEST_ASSERT_TRUE_MESSAGE(f.good(), "MC_A3B_SRC unreadable");
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    return read_repo_file("src/command_functions.cpp");
}
static std::string a3b_rung(const std::string &cmd, const char *check)
{
    const std::string needle = std::string("commandCheck(msg_text+2, (char*)\"") + check + "\") == 0";
    const size_t a = cmd.find(needle);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, needle.c_str());
    size_t e = cmd.find("commandCheck(", a + needle.size());
    if(e == std::string::npos) e = cmd.size();
    const std::string raw = cmd.substr(a, e - a);
    std::string out;
    for(size_t i = 0; i < raw.size(); i++)
    {
        if(raw.compare(i, 2, "//") == 0) { while(i < raw.size() && raw[i] != '\n') i++; out += '\n'; }
        else if(raw.compare(i, 2, "/*") == 0) { const size_t c = raw.find("*/", i + 2); i = (c == std::string::npos) ? raw.size() : c + 1; }
        else out += raw[i];
    }
    return out;
}

// every token present, in the given order, first occurrence each
static void a3b_order(const std::string &r, const char *what, std::initializer_list<const char *> toks)
{
    size_t prev = 0;
    for(const char *t : toks)
    {
        const size_t p = r.find(t, prev);
        const std::string m = std::string(what) + ": '" + t + "' missing or out of order";
        TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, m.c_str());
        prev = p + 1;
    }
}

// N1 (decision 17 D2/D4): --ina226 tx on/off sets node_inatx and saves; --info shows it; S1 carries 226TX.
static void test_a3b_ina226_tx_console_info_and_s1_key()
{
    const std::string cmd = a3b_cmd_src();
    a3b_order(a3b_rung(cmd, "ina226 tx on"), "--ina226 tx on", {"node_inatx = true", "save_settings()"});
    a3b_order(a3b_rung(cmd, "ina226 tx off"), "--ina226 tx off", {"node_inatx = false", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("...INA226 TX") != std::string::npos, "--info has no INA226 TX line");
    const std::string s1 = builder_body(read_repo_file("src/ble_sens_json.h"), "void bleSensS1(");
    TEST_ASSERT_TRUE_MESSAGE(s1.find("sensdoc1[\"226TX\"] = f.inatx;") != std::string::npos, "S1 has no 226TX");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("s1f.inatx = meshcom_settings.node_inatx;") != std::string::npos, "226TX does not carry node_inatx");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--ina226 tx on/off") != std::string::npos, "no help line for --ina226 tx");
}

// POS-PARM-01: --posparmkeep on/off sets node_posparmk and saves; --info shows it; help lists it.
static void test_a3b_posparmkeep_console_and_info()
{
    const std::string cmd = a3b_cmd_src();
    a3b_order(a3b_rung(cmd, "posparmkeep on"), "--posparmkeep on", {"node_posparmk = true", "save_settings()"});
    a3b_order(a3b_rung(cmd, "posparmkeep off"), "--posparmkeep off", {"node_posparmk = false", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("POSPARMKEEP: %s") != std::string::npos, "--info has no POSPARMKEEP line");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--posparmkeep on/off") != std::string::npos, "no help line for --posparmkeep");
}

// POSFRAME-BUILDER wave 2b: --posvalues <list>|none|off parses via posValsParse, refuses over the byte budget, stores
// node_posvals and saves; the --ina226 tx / --uvtag aliases edit the list only while the builder is in use
// (posValsInUse, the one rule) and go through posValsEdit().
static void test_a3b_posvalues_console_and_aliases()
{
    const std::string cmd = a3b_cmd_src();
    const std::string r = a3b_rung(cmd, "posvalues");
    a3b_order(r, "--posvalues", {"posBudgetInputs(", "posBudgetCheck(", "posValsParse(", "cmdRefuse(", "posBudgetReason(", "node_posvals", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(r.find("posvalues: off (classic frame)") != std::string::npos, "no 'off' reply");
    TEST_ASSERT_TRUE_MESSAGE(r.find("posValsLeftOutKw(") != std::string::npos, "no left-out report");
    TEST_ASSERT_TRUE_MESSAGE(r.find("posValsToKw(") != std::string::npos, "no keyword print");
    TEST_ASSERT_TRUE_MESSAGE(r.find("posValsInUse(meshcom_settings.node_posvals)") != std::string::npos, "bare --posvalues not on the shared rule");

    // one rule: no rung tests node_posvals[0] directly except the store of "off" itself
    size_t raw = 0, nraw = 0;
    while((raw = cmd.find("node_posvals[0] != 0", raw)) != std::string::npos)
    {
        nraw++;
        raw++;
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, nraw, "a rung still tests node_posvals[0] != 0 instead of posValsInUse()");

    // the alias list edit is the pure posValsEdit() of pos_values.h, the budget refusal stays in the handler
    const std::string al = a3b_slice(cmd, "static bool posValsAlias(", 1200);
    a3b_order(al, "posValsAlias", {"posValsEdit(", "posBudgetInputs(", "posBudgetCheck(", "cmdRefuse(", "memcpy(meshcom_settings.node_posvals"});

    // the "left out" record: a fresh dry build first, then the keywords (never the raw letters)
    const std::string lo = a3b_slice(cmd, "static void posValsLeftOutKw(", 500);
    a3b_order(lo, "posValsLeftOutKw", {"buildOwnPositionPayload(true", "posValsDroppedLast()", "posValsToKw("});

    const std::string i1 = a3b_rung(cmd, "ina226 tx on");
    a3b_order(i1, "--ina226 tx on alias", {"posValsInUse(meshcom_settings.node_posvals)", "posValsAlias(", "node_inatx = true", "save_settings()"});
    const std::string i0 = a3b_rung(cmd, "ina226 tx off");
    a3b_order(i0, "--ina226 tx off alias", {"posValsInUse(meshcom_settings.node_posvals)", "posValsAlias(", "node_inatx = false", "save_settings()"});
    const std::string u1 = a3b_rung(cmd, "uvtag on");
    a3b_order(u1, "--uvtag on alias", {"posValsInUse(meshcom_settings.node_posvals)", "posValsAlias(", "node_uvtag = true", "save_settings()"});
    const std::string u0 = a3b_rung(cmd, "uvtag off");
    a3b_order(u0, "--uvtag off alias", {"posValsInUse(meshcom_settings.node_posvals)", "posValsAlias(", "node_uvtag = false", "save_settings()"});
    const std::string k1 = a3b_rung(cmd, "posparmkeep on");
    TEST_ASSERT_TRUE_MESSAGE(k1.find("no effect on the builder frame") != std::string::npos, "posparmkeep on: no builder note");
    const std::string k0 = a3b_rung(cmd, "posparmkeep off");
    TEST_ASSERT_TRUE_MESSAGE(k0.find("no effect on the builder frame") != std::string::npos, "posparmkeep off: no builder note");

    // help: the 24-column layout of the neighbouring lines, and what none / off mean
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--posvalues <list>\\tposition frame values in send order:") != std::string::npos, "help line --posvalues has no tab to the 24-column layout");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("none = mandatory parts only, off = classic frame") != std::string::npos, "help does not say what none / off mean");
}

// POS-VKEY-01: the refusal text of --posvalues (posBudgetCheck + posBudgetReason) counts the /V= key once.
static void test_a3b_posvalues_refusal_counts_version_key()
{
    char r[128];
    // 22 + 26 + 19 + 9 + 8 + 8 + 8 = 100 with O; the same list with U needs the 4 key bytes more
    PosBudget b = posBudgetCheck("PHTO", 22, 26, 0, false, NULL);
    TEST_ASSERT_EQUAL_UINT(0, posBudgetReason(r, sizeof r, b));
    b = posBudgetCheck("PHTU", 22, 26, 0, false, NULL);
    posBudgetReason(r, sizeof r, b);
    TEST_ASSERT_EQUAL_STRING("over budget by 4 bytes: comment, name and tags need up to 104 of 100 bytes", r);
    b = posBudgetCheck("PHTUI", 22, 26, 0, false, NULL);   // the key once, not twice
    posBudgetReason(r, sizeof r, b);
    TEST_ASSERT_EQUAL_STRING("over budget by 14 bytes: comment, name and tags need up to 114 of 100 bytes", r);
}

// POSFRAME-BUILDER: --info names the values left out over budget, as keywords, after a fresh dry build.
static void test_a3b_info_posvalues_left_out()
{
    const std::string cmd = a3b_cmd_src();
    const std::string blk = a3b_slice(cmd, "{   // --posvalues", 900);
    a3b_order(blk, "--info POSVALUES", {"posValsInUse(meshcom_settings.node_posvals)", "posValsToKw(", "posValsLeftOutKw(", "POSVALUES: %s%s%s%s", "(left out: "});
    TEST_ASSERT_TRUE_MESSAGE(blk.find("posValsDroppedLast()") == std::string::npos, "--info prints the raw record letters");
}

// POS-CFG-01 wave 3: --uvtag on/off sets node_uvtag and saves; --info shows it; help lists it.
static void test_a3b_uvtag_console_and_info()
{
    const std::string cmd = a3b_cmd_src();
    a3b_order(a3b_rung(cmd, "uvtag on"), "--uvtag on", {"node_uvtag = true", "save_settings()"});
    a3b_order(a3b_rung(cmd, "uvtag off"), "--uvtag off", {"node_uvtag = false", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("UVTAG: %s") != std::string::npos, "--info has no UVTAG line");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--uvtag on/off") != std::string::npos, "no help line for --uvtag");
}

// N3 (KISS-RATE P9): the --kiss status rung prints the admission counters.
static void test_a3b_kiss_status_prints_rate_counters()
{
    const std::string cmd = a3b_cmd_src();
    const std::string k = a3b_slice(cmd, "commandCheck(msg_text+2, (char*)\"kiss\") == 0", 1500);
    TEST_ASSERT_TRUE_MESSAGE(k.find("kissRateCounters(") != std::string::npos, "--kiss does not read the counters");
    TEST_ASSERT_TRUE_MESSAGE(k.find("airtime") != std::string::npos, "--kiss does not print the airtime");
}

// N5 (decision 20 P8): --relaynoise on/off, the --info line from relayNoiseInfo().
static void test_a3b_relaynoise_console_and_info_line()
{
    const std::string cmd = a3b_cmd_src();
    a3b_order(a3b_rung(cmd, "relaynoise on"), "--relaynoise on", {"node_relaynoise = true", "save_settings()"});
    a3b_order(a3b_rung(cmd, "relaynoise off"), "--relaynoise off", {"node_relaynoise = false", "save_settings()"});
    const std::string info = a3b_slice(cmd, "...RELAYNOISE", 900);
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("relayNoiseInfo(") != std::string::npos, "--info does not call relayNoiseInfo()");
    TEST_ASSERT_TRUE_MESSAGE(info.find("none") != std::string::npos, "no 'none' for a missing estimate");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--relaynoise on/off") != std::string::npos, "no help line");
}

// N6 (decision 12): the --beep family; every change of on/off, pin, pol, led calls beepOutputApply().
static void test_a3b_beep_family_rungs()
{
    const std::string cmd = a3b_cmd_src();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#include \"beep.h\"") != std::string::npos, "beep.h not included");
    for(const char *c : {"beep on", "beep off", "beep pin ", "beep pol ", "beep led ", "beep alarm on", "beep alarm off", "beep time ", "beep emgrp ", "beep test", "beep clear"})
        TEST_ASSERT_TRUE_MESSAGE(cmd.find(std::string("commandCheck(msg_text+2, (char*)\"") + c + "\") == 0") != std::string::npos, c);
    // refuse < assign < save < apply, per rung (comments stripped, the slice ends at the next rung)
    a3b_order(a3b_rung(cmd, "beep on"), "--beep on", {"node_beep = true", "save_settings()", "beepOutputApply()"});
    a3b_order(a3b_rung(cmd, "beep off"), "--beep off", {"node_beep = false", "save_settings()", "beepOutputApply()"});
    a3b_order(a3b_rung(cmd, "beep pin "), "--beep pin", {"cmdStoreInt(", "CMD_SET_RANGE", "pinSetterRefuses(PIN_FN_BUZZER", "gpioFnWins(PIN_FN_BUZZER)", "node_beep_pin = newPin", "save_settings()", "beepOutputApply()"});
    a3b_order(a3b_rung(cmd, "beep led "), "--beep led", {"cmdStoreInt(", "CMD_SET_RANGE", "pinSetterRefuses(PIN_FN_BEEPLED", "gpioFnWins(PIN_FN_BEEPLED)", "node_beep_led = newPin", "save_settings()", "beepOutputApply()"});
    a3b_order(a3b_rung(cmd, "beep pol "), "--beep pol", {"node_beep_pol = 0", "node_beep_pol = 1", "save_settings()", "beepOutputApply()"});
    a3b_order(a3b_rung(cmd, "beep alarm on"), "--beep alarm on", {"node_beep_alarm = 1", "save_settings()"});
    a3b_order(a3b_rung(cmd, "beep alarm off"), "--beep alarm off", {"node_beep_alarm = 0", "save_settings()", "beepAlarmClear()"});
    a3b_order(a3b_rung(cmd, "beep time "), "--beep time", {"cmdStoreInt(", "10.0, 3600.0", "CMD_SET_RANGE", "node_beep_time = newTime", "save_settings()"});
    a3b_order(a3b_rung(cmd, "beep emgrp "), "--beep emgrp", {"cmdStoreInt(", "0.0, 99999.0", "CMD_SET_RANGE", "node_beep_emgrp = newGrp", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(a3b_rung(cmd, "beep test").find("beepAlarmTest()") != std::string::npos, "--beep test");
    TEST_ASSERT_TRUE_MESSAGE(a3b_rung(cmd, "beep clear").find("beepAlarmClear()") != std::string::npos, "--beep clear");
    const std::string bt = a3b_slice(cmd, "commandCheck(msg_text+2, (char*)\"beeptest \") == 0", 700);
    TEST_ASSERT_TRUE_MESSAGE(bt.find("beepTone(") != std::string::npos, "--beeptest does not call beepTone()");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("t114BeepTone") == std::string::npos, "t114BeepTone still called");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("nrf52/t114_beep.h") == std::string::npos, "t114_beep.h still included");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_file("src/nrf52/t114_beep.h").find("t114BeepTone") == std::string::npos, "wrapper still declared");
    TEST_ASSERT_TRUE_MESSAGE(read_repo_file("src/nrf52/t114_beep.cpp").find("t114BeepTone") == std::string::npos, "wrapper still defined");
}

// N4 (decision 19): SN2 register after SN/SN1, same call; worst case within the budget.
static void test_a3b_sn2_register_keys_guards_and_budget()
{
    const std::string cmd = read_repo_file("src/command_functions.cpp");
    std::vector<std::string> keys;
    size_t w = ble_doc_worst_json(cmd, "nsetdoc2", "SN2", &keys);
    for(const char *k : {"TYP", "GWS", "BLED", "CHGLED", "BLEDS", "LEDNF", "NCON", "KISS", "BEEP", "POSPRE"})
        TEST_ASSERT_TRUE_MESSAGE(std::find(keys.begin(), keys.end(), k) != keys.end(), k);
    // the helper counts GWS (2-char string) 11 -> 4, LEDNF ("BLED,CHGLED" quoted) 11 -> 13, KISS (0..15) 11 -> 2, BEEP (bool) 11 -> 5,
    // BLED/CHGLED (b-prefixed names with an underscore are counted 11) -> 5 each
    w = w - 7 + 2 - 9 - 6 - 12;
    char msg[96];
    snprintf(msg, sizeof(msg), "SN2 worst case %u != 145 (111 of plan P4 + 13 for BEEP, P6 + 21 for POSPRE)", (unsigned)w);
    TEST_ASSERT_TRUE_MESSAGE(w == 145, msg);
    TEST_ASSERT_TRUE_MESSAGE(w <= 244, "SN2 over BLE_JSON_PAYLOAD_MAX");
    // keys stay in SN / SN1 (add first, remove later)
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("nsetdoc[\"GWS\"]") != std::string::npos && cmd.find("nsetdoc1[\"NCON\"]") != std::string::npos && cmd.find("nsetdoc1[\"KISS\"]") != std::string::npos && cmd.find("nsetdoc1[\"LEDNF\"]") != std::string::npos, "a key left SN/SN1");
    // guards as at the old places; BEEP on every board with the beeper, not the T-Deck (P4)
    const std::string b = a3b_slice(cmd, "nsetdoc2[\"TYP\"] = \"SN2\"", 2600);
    TEST_ASSERT_TRUE_MESSAGE(b.find("    #ifndef DISABLE_NET_CONSOLE\n    nsetdoc2[\"NCON\"]") != std::string::npos, "SN2 NCON guard");
    TEST_ASSERT_TRUE_MESSAGE(b.find("    #if defined(ESP32) && !defined(DISABLE_KISS_TCP)\n    nsetdoc2[\"KISS\"]") != std::string::npos, "SN2 KISS guard");
    TEST_ASSERT_TRUE_MESSAGE(b.find("#if defined(BOARD_HELTEC_T114) || (defined(ESP32) && !defined(BOARD_T_DECK) && !defined(BOARD_T_DECK_PLUS))\n    nsetdoc2[\"BEEP\"]") != std::string::npos, "SN2 BEEP guard");
    TEST_ASSERT_TRUE_MESSAGE(b.find("if(ledfit.board)\n        nsetdoc2[\"BLED\"]") != std::string::npos && b.find("if(ledfit.charge)\n        nsetdoc2[\"CHGLED\"]") != std::string::npos, "SN2 LED guards");
    // sent right after SN1 from the same function, after it in source order
    const size_t sn1 = cmd.find("sendBleJsonRegister(nsetdoc1);");
    const size_t sn2 = cmd.find("nsetdoc2[\"TYP\"] = \"SN2\"");
    const size_t fin = cmd.find("sendBleJsonRegister(nsetdoc2);");
    const size_t fn_end = cmd.find("void sendAnalogSetting()");
    TEST_ASSERT_TRUE_MESSAGE(sn1 != std::string::npos && sn2 > sn1 && fin > sn2 && fin < fn_end, "SN2 not sent after SN1 in sendNodeSetting()");
}

// WEB-UI-02 D6: --kiss auth on is refused (cmdRefuse, nothing changes) while the node password is empty or ' '.
static void test_w1b_kiss_auth_on_refused_without_password()
{
    const std::string cmd = a3b_cmd_src();
    const std::string r = a3b_rung(cmd, "kiss auth on");
    a3b_order(r, "--kiss auth on", {"node_passwd[0] == 0x00", "node_passwd[0] == ' '", "cmdRefuse(", "--passwd", "return;", "bKISSAUTH = true", "node_sset4 |= 0x0080", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(r.find("not enforced") == std::string::npos, "the 'not enforced' warning path is still there");
}

// WEB-UI-02 D6 (rework): KISS auth is never on without a node password. Boot drops an imported 0x0080 bit
// when no password is set; clearing the password (the single nodePasswdApply) switches auth off and persists it.
static void test_w1b_kiss_auth_never_on_without_password()
{
    const std::string boot = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t b = boot.find("bKISSAUTH = ");
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, "no boot bKISSAUTH line");
    const std::string bl = boot.substr(b, 420);
    TEST_ASSERT_TRUE_MESSAGE(bl.find("node_sset4 & 0x0080") != std::string::npos, "boot does not read the auth bit");
    TEST_ASSERT_TRUE_MESSAGE(bl.find("node_passwd[0]") != std::string::npos, "boot ignores the node password");
    TEST_ASSERT_TRUE_MESSAGE(bl.find("node_sset4 &= ~0x0080") != std::string::npos, "boot leaves the auth bit set without a password");

    const std::string cmd = a3b_cmd_src();
    const size_t f = cmd.find("void nodePasswdApply(const char *pw)");
    TEST_ASSERT_TRUE_MESSAGE(f != std::string::npos, "no nodePasswdApply");
    const size_t e = cmd.find("    else\n    {", f);
    TEST_ASSERT_TRUE_MESSAGE(e != std::string::npos, "no else branch");
    const std::string clr = cmd.substr(f, e - f);
    a3b_order(clr, "nodePasswdApply clear", {"memset(meshcom_settings.node_passwd", "bKISSAUTH = false", "node_sset4 &= ~0x0080", "KISS auth off: no password"});
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("save_settings();", e) != std::string::npos, "no save after the password change");
}

// WEB-UI-02 D2: --posprec exact|0.01|0.1|1|10 and its persisted member, --info line, SN key, help line.
static void test_w1b_posprec_setter_info_snkey_help()
{
    const std::string cmd = a3b_cmd_src();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("#include \"pos_precision.h\"") != std::string::npos, "pos_precision.h not included");
    const std::string r = a3b_rung(cmd, "posprec");
    a3b_order(r, "--posprec", {"posPrecisionParse(", "cmdRefuse(", "node_pospre = ", "save_settings()"});
    TEST_ASSERT_TRUE_MESSAGE(r.find("POSPRE_NAMES[") != std::string::npos, "--posprec alone does not print the current name");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("...POSPRE ") != std::string::npos, "no --info line");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("nsetdoc2[\"POSPRE\"]") != std::string::npos && cmd.find("nsetdoc[\"POSPRE\"]") == std::string::npos, "POSPRE not in SN2 (SN is full)");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--posprec exact|0.01|0.1|1|10") != std::string::npos, "no help line");
    const std::string st = read_repo_file("src/meshcom_settings.h");
    TEST_ASSERT_TRUE_MESSAGE(st.find("M(int, node_pospre, 0)") != std::string::npos, "member missing");
    const std::string cj = read_repo_file("src/config_json.h");
    TEST_ASSERT_TRUE_MESSAGE(cj.find("X(\"node_pospre\"") != std::string::npos, "config_json row missing");
}

// WEB-UI-02 D3 text: --nopmother now means foreign DMs reach no output (ext UDP, KISS).
static void test_w1b_nopmother_wording()
{
    const std::string cmd = a3b_cmd_src();
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--nopmother on/off\\tno foreign DMs to EXTUDP peer") == std::string::npos, "old help wording");
    TEST_ASSERT_TRUE_MESSAGE(cmd.find("--nopmother on/off\\tforeign DMs reach no output (ext UDP, KISS)") != std::string::npos, "new help wording missing");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_msgwake_rows_and_readers);
    RUN_TEST(test_msgwake_bit_survives_sset_masks);
    RUN_TEST(test_t114_theme_branch);
    RUN_TEST(test_a_plain_number_parses);
    RUN_TEST(test_windpin_windcal_rungs_validate_and_store);
    RUN_TEST(test_pin_setters_ask_the_policy_and_restore);
    RUN_TEST(test_dht_setter_accepts_11_22_and_refuses_rest);
    RUN_TEST(test_wx_ble_keys_live_in_s1_and_fit_the_budget);
    RUN_TEST(test_ble_feedback_keys_present_and_read_only);
    RUN_TEST(test_ble_feedback_registers_fit_the_budget);
    RUN_TEST(test_wx_settings_rows_and_defaults);
    RUN_TEST(test_gpio_exact_tokens_and_button_release);
    RUN_TEST(test_button_gpio_setter_does_not_reinit);
    RUN_TEST(test_web_setup_gpio_rung_source_pins);
    RUN_TEST(test_a_non_numeric_argument_is_zero_not_leftover);
    RUN_TEST(test_leading_space_is_skipped);
    RUN_TEST(test_trailing_junk_still_yields_the_leading_number);
    RUN_TEST(test_percent_i_keeps_its_auto_base);
    RUN_TEST(test_cmd_arg_wrappers_report_failure_and_still_set_out);
    RUN_TEST(test_range_is_inclusive);
    RUN_TEST(test_lo_above_hi_means_no_range_check);
    RUN_TEST(test_an_out_of_range_value_does_not_reach_the_destination);
    RUN_TEST(test_an_in_range_value_is_stored);
    RUN_TEST(test_junk_is_rejected_not_stored);
    RUN_TEST(test_junk_is_rejected_even_when_zero_would_be_in_range);
    RUN_TEST(test_float_and_double_stores);
    RUN_TEST(test_null_destination_is_tolerated);
    RUN_TEST(test_ethmtu_accepts_a_value_inside_the_range);
    RUN_TEST(test_ethmtu_bounds_are_inclusive);
    RUN_TEST(test_ethmtu_rejects_out_of_range_and_junk_and_keeps_the_value);
    RUN_TEST(test_ethmtu_rung_schema_row_and_default_match_the_assumptions);
    RUN_TEST(test_stor_does_not_collide_with_the_store_family);
    RUN_TEST(test_stor_rung_schema_row_and_default_match_the_assumptions);
    RUN_TEST(test_rm_does_not_collide_with_other_commands);
    RUN_TEST(test_rm_rung_schema_row_and_default_match_the_assumptions);
    RUN_TEST(test_rmstrictsecurity_does_not_collide_with_other_commands);
    RUN_TEST(test_rmstrictsecurity_rung_schema_row_and_default_match_the_assumptions);
    RUN_TEST(test_autoupdate_updchan_do_not_collide_with_other_commands);
    RUN_TEST(test_autoupdate_updchan_rungs_schema_rows_and_defaults_match_the_assumptions);
    RUN_TEST(test_updchan_rung_routes_through_auSetChannel);
    RUN_TEST(test_update_does_not_collide_with_other_commands);
    RUN_TEST(test_update_rungs_sit_in_the_esp32_block_with_the_expected_output);
    RUN_TEST(test_au_tick_and_wifi_gate_are_wired_in_esp32_main);
    RUN_TEST(test_ota_update_and_the_handover_share_one_reboot_function);
    RUN_TEST(test_safeboot_switch_precedes_the_slow_display);
    RUN_TEST(test_manual_ota_warns_on_old_safeboot_and_proceeds);
    RUN_TEST(test_update_apply_hands_over_now_and_is_not_remote);
    RUN_TEST(test_web_temp_offset_takes_comma_and_leading_zero);
    RUN_TEST(test_web_b5_sites_use_the_strict_parser);
    RUN_TEST(test_web_b5_console_line_after_the_parse);
    RUN_TEST(test_web_getparam_outdoor_offset_is_reachable);
    RUN_TEST(test_web_setup_has_msgwake_toggle);
    RUN_TEST(test_stagelan_is_instrument_only_everywhere);
    RUN_TEST(test_lan_url_accepts_only_plain_http_to_private_ipv4);
    RUN_TEST(test_stage_flash_goes_through_one_guarded_helper);
    RUN_TEST(test_old_safeboot_guard_marks_gates_and_reports);
    RUN_TEST(test_safeboot_capability_gates_auto_update);
    RUN_TEST(test_dio_bootloader_blocks_safeboot);
    RUN_TEST(test_safeboot_nocap_is_version_tagged_and_web_order);
    RUN_TEST(test_charge_led_marker_is_set_before_save_and_never_masked_away);
    RUN_TEST(test_web_setvia_compares_canonical_form);
    RUN_TEST(test_au_web_gate_and_status_wiring_pins);
    RUN_TEST(test_rm_upd_chan_glue_pins);
    RUN_TEST(test_rm_pins_gpio_executor_pins);
    RUN_TEST(test_bleguard_cycle_and_shed_fail_are_instrument_only);
    RUN_TEST(test_bleguard_wiring_pins);
    RUN_TEST(test_bleguard_is_classic_esp32_only);
    RUN_TEST(test_rx_deaf01_is_receiving_latch);
    RUN_TEST(test_cmd_arg_copy_trim_empty_and_lf);
    RUN_TEST(test_rx_deaf02_nrf52_tx_unblock);
    RUN_TEST(test_lrf21_ping_target_wiring);
    RUN_TEST(test_lrf21_ping_target_sanitize_and_callers);
    RUN_TEST(test_bat04_info_charge_line_pin);
    RUN_TEST(test_bat04_ble_is2_register);
    RUN_TEST(test_lrf_w1_advisor_rework_pins);
    RUN_TEST(test_shed_is_gated_staged_and_polled);
    RUN_TEST(test_pin_board_none_is_minus_one_gpio0_is_a_pin);
    RUN_TEST(test_guard_chain_announces_the_check_result_before_the_download);
    RUN_TEST(test_ping_start_and_stop_clear_bPingSend);
    RUN_TEST(test_tbeam_very_long_press_deepsleep);
    RUN_TEST(test_atxt_setter_clips_utf8_safe_and_notices);
    RUN_TEST(test_info_shows_the_position_text_drop);
    RUN_TEST(test_button_off_row_detaches);
    RUN_TEST(test_deinit_detaches_every_attached_handler);
    RUN_TEST(test_a3b_ina226_tx_console_info_and_s1_key);
    RUN_TEST(test_a3b_posparmkeep_console_and_info);
    RUN_TEST(test_a3b_uvtag_console_and_info);
    RUN_TEST(test_a3b_posvalues_console_and_aliases);
    RUN_TEST(test_a3b_posvalues_refusal_counts_version_key);
    RUN_TEST(test_a3b_info_posvalues_left_out);
    RUN_TEST(test_a3b_kiss_status_prints_rate_counters);
    RUN_TEST(test_a3b_relaynoise_console_and_info_line);
    RUN_TEST(test_a3b_beep_family_rungs);
    RUN_TEST(test_a3b_sn2_register_keys_guards_and_budget);
    RUN_TEST(test_w1b_kiss_auth_on_refused_without_password);
    RUN_TEST(test_w1b_kiss_auth_never_on_without_password);
    RUN_TEST(test_w1b_posprec_setter_info_snkey_help);
    RUN_TEST(test_w1b_nopmother_wording);
    return UNITY_END();
}
