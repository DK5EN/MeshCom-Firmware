/**
 * --setssid / --setpwd: when the node restarts and what it answers (audit F14).
 *
 * Runs the real handlers: src/commands/cmd_network.cpp is compiled into this file twice, as a normal board and as a
 * T-Deck, with its one big header replaced by the few symbols the file uses.
 */
#include <unity.h>

#include <stdarg.h>
#include <stdint.h>
#include <string.h>

#include <string>

#include "ble_policy.h"
#include "command_match.h"
#include "command_setters.h"
#include "ipv4_check.h"
#include "wifi_start_gate.h"

#define _CMD_COMMON_H_   // the stubs below stand in for it
// behind a macro, or PlatformIO's dependency finder follows the includes of the real header into every library
#define CMD_NETWORK_SOURCE "commands/cmd_network.cpp"

namespace wifi_creds_rig
{
#include "commands/cmd_table.h"

static struct
{
    char node_ssid[33], node_pwd[64];
    char node_ownip[40], node_owngw[40], node_ownms[40], node_owndns[40], node_ownntp[40];
    char node_extern[40], node_ip[40], node_subnet[40];
    int node_sset, node_sset2, node_hamnet_only, node_ethmtu, node_wifi_power;
} meshcom_settings;

// what cmd_network.cpp takes from Arduino
struct String : std::string
{
    String(const char *s) : std::string(s) {}
    void trim()
    {
        erase(0, find_first_not_of(" \t\r\n"));
        erase(find_last_not_of(" \t\r\n") + 1);
    }
};
static unsigned long millis() { return 0; }

static unsigned long rebootAuto = 0;
static bool bEXTUDP, bWIFIAP, bWEBSERVER, bGATEWAY;
static int arms, saves;
static std::string told;

enum ExtudpTargetVerdict { EXTUDP_TARGET_OK };

static void armAutoReboot(uint32_t delay_ms, bool) { ++arms; rebootAuto = millis() + delay_ms; }
static void save_settings() { ++saves; }
static bool is_equ(const char *a, const char *b) { return strcmp(a, b) == 0; }

static void tell(const char *fmt, va_list ap)
{
    char buf[200];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    told += buf;
}
static void cmdRefuse(const char *fmt, ...) { va_list ap; va_start(ap, fmt); tell(fmt, ap); va_end(ap); }
static void cmdTell(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char buf[120];   // the size the real cmdTell() has
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    TEST_ASSERT_LESS_THAN_INT_MESSAGE((int)sizeof(buf), n, "answer cut off by cmdTell()");
    told += buf;
}

static bool cmdRefusedNoneSpelling(const char *, const char *) { return false; }
static void printfdeb(const char *, ...) {}
static void addBLECommandBack(char *) {}
static bool extudp_target_set(const char *) { return false; }
static const char *extudp_target_unusable(const char *, size_t, bool) { return nullptr; }
static ExtudpTargetVerdict extudp_target_check(const char *, const char *, const char *) { return EXTUDP_TARGET_OK; }
static const char *extudp_target_reason(ExtudpTargetVerdict) { return ""; }
static void extudpRequestPeerRefresh() {}
static void heyGatewayChanged() {}
static const char *gwModeText() { return ""; }
static const char *gwNetInUse() { return ""; }
static void cmdArgNotNumber(const char *, const char *) {}
static bool cmdNumber(const CmdCtx &, const char *, int *) { return false; }

namespace board
{
#include CMD_NETWORK_SOURCE
}

#define BOARD_T_DECK
namespace tdeck
{
#include CMD_NETWORK_SOURCE
}
#undef BOARD_T_DECK

static void run(const CmdRow *rows, const std::string &line)
{
    char msg[300];
    snprintf(msg, sizeof(msg), "%s", line.c_str());
    for (; rows->name; ++rows)
        if (commandMatches(msg + 2, rows->name))
        {
            CmdCtx ctx{msg, false};
            rows->run(ctx);
            return;
        }
    TEST_FAIL_MESSAGE(line.c_str());
}
}   // namespace wifi_creds_rig

#undef _CMD_COMMON_H_

namespace rig = wifi_creds_rig;

enum Answer { SILENT, NEED_PWD, NEED_SSID, PWD_LEFT, CLEARED };

// start values, one command, then: does a normal board restart, and what does it say
struct WifiCase
{
    const char *ssid, *pwd, *line;
    bool restart;
    Answer answer;
};

static const WifiCase CASES[] = {
    // open WiFi: the defect
    {"home", "secret123", "--setpwd none", true, SILENT},
    {"home", "",          "--setpwd none", true, SILENT},
    {"h",    "secret123", "--setpwd none", true, SILENT},
    // name first, password still to come
    {"",     "",          "--setssid home", false, NEED_PWD},
    {"none", "none",      "--setssid home", false, NEED_PWD},   // factory values of a new node
    {"old",  "",          "--setssid home", false, NEED_PWD},
    // password without a name
    {"",     "",          "--setpwd secret123", false, NEED_SSID},
    {"none", "none",      "--setpwd secret123", false, NEED_SSID},
    {"none", "none",      "--setpwd none",      false, NEED_SSID},
    {"",     "secret123", "--setpwd other456",  false, NEED_SSID},
    // name cleared
    {"home", "secret123", "--setssid none", false, PWD_LEFT},
    {"none", "none",      "--setssid none", false, CLEARED},
    // both set
    {"home", "",          "--setpwd secret123",  true, SILENT},
    {"home", "secret123", "--setpwd other456",   true, SILENT},
    {"old",  "secret123", "--setssid home",      true, SILENT},
    // one character counts
    {"",     "secret123", "--setssid h",  true, SILENT},
    {"home", "",          "--setpwd x",   true, SILENT},
    // both empty
    {"",     "secret123", "--setpwd none",  true, SILENT},
    {"home", "",          "--setssid none", true, SILENT},
    {"",     "",          "--setssid none", true, SILENT},
};

static const char *answerText(Answer a)
{
    switch (a)
    {
    case NEED_PWD:  return "--setpwd none for an open WiFi";
    case NEED_SSID: return "--setssid <name>";
    case PWD_LEFT:  return "--setpwd none clears it";
    case CLEARED:   return "--reboot applies";
    default:        return "";
    }
}

static void walk(const rig::CmdRow *rows, bool tdeck)
{
    for (const WifiCase &c : CASES)
    {
        const std::string line = c.line;

        const std::string what = std::string(tdeck ? "T-Deck " : "") + "ssid=\"" + c.ssid + "\" pwd=\"" + c.pwd + "\" " + line;
        snprintf(rig::meshcom_settings.node_ssid, sizeof(rig::meshcom_settings.node_ssid), "%s", c.ssid);
        snprintf(rig::meshcom_settings.node_pwd, sizeof(rig::meshcom_settings.node_pwd), "%s", c.pwd);
        rig::arms = rig::saves = 0;
        rig::told.clear();

        rig::run(rows, line);

        TEST_ASSERT_EQUAL_INT_MESSAGE(1, rig::saves, what.c_str());
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.restart && !tdeck ? 1 : 0, rig::arms, what.c_str());
        if (tdeck && c.restart)
            TEST_ASSERT_TRUE_MESSAGE(rig::told.find("--reboot") != std::string::npos, what.c_str());
        else if (c.answer == SILENT)
            TEST_ASSERT_EQUAL_STRING_MESSAGE("", rig::told.c_str(), what.c_str());
        else
            TEST_ASSERT_TRUE_MESSAGE(rig::told.find(answerText(c.answer)) != std::string::npos, what.c_str());

        for (const char *secret : {"secret123", "other456"})
            TEST_ASSERT_TRUE_MESSAGE(rig::told.find(secret) == std::string::npos, what.c_str());
    }
}

void test_wifi_credentials_restart_and_hints()
{
    walk(rig::board::CMD_ROWS_NETWORK, false);
}

void test_wifi_credentials_tdeck_never_restarts_and_says_so()
{
    walk(rig::tdeck::CMD_ROWS_NETWORK, true);
}

static void own(const char *line)
{
    rig::arms = 0;
    rig::told.clear();
    rig::run(rig::board::CMD_ROWS_NETWORK, line);
}

// Fixed IP typed value by value: a pending restart waits for the rest of the set, and the node names what is missing.
void test_fixed_ip_incomplete_set_postpones_the_restart()
{
    memset(&rig::meshcom_settings, 0, sizeof(rig::meshcom_settings));
    rig::rebootAuto = 0;

    own("--setowndns 192.168.1.1");   // DNS first on a DHCP node arms the restart
    TEST_ASSERT_EQUAL_UINT32(15000, rig::rebootAuto);
    own("--setownip 192.168.1.50");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(60000, rig::rebootAuto, "the restart cuts the set off");
    TEST_ASSERT_TRUE(rig::told.find("--setownms --setowngw") != std::string::npos);
    own("--setownms 255.255.255.0");
    TEST_ASSERT_EQUAL_UINT32(60000, rig::rebootAuto);
    TEST_ASSERT_TRUE(rig::told.find("--setownms") == std::string::npos);
    TEST_ASSERT_TRUE(rig::told.find("--setowngw") != std::string::npos);
    own("--setowngw 192.168.1.1");
    TEST_ASSERT_EQUAL_UINT32(15000, rig::rebootAuto);
    TEST_ASSERT_EQUAL_STRING("", rig::told.c_str());

    // without a pending restart an incomplete set arms none
    rig::rebootAuto = 0;
    own("--setowngw none");
    TEST_ASSERT_EQUAL_INT(0, rig::arms);
    rig::rebootAuto = 0;
}
