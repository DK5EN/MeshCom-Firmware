// EXTUDP register query: name table, secret filter, framing, limiter (src/ext_reg.h)
//   piolock.sh pio test -e native_ext_reg
#include <unity.h>
#include "../support/repo_file.h"
#include "../support/command_source.h"
#include "../support/src_pin.h"
#include <string.h>
#include <stdio.h>
#include <unistd.h>

#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "../../src/ext_reg.h"

void setUp() {}
void tearDown() {}

static char out[EXT_REG_REPLY_MAX];

static size_t filt(const char *s, bool withType = false)
{
    memset(out, 'X', sizeof(out));
    return extRegFilter(s, strlen(s), out, sizeof(out), withType);
}

// ---- realistic frames (shape from sendBleJsonRegister callers) ----
static const char *FRAME_I =
    "{\"TYP\":\"I\",\"FWVER\":\"4.40a.10.12\",\"CALL\":\"DK5EN-99\",\"ID\":3456789,\"HWID\":43,\"MAXV\":4.15,"
    "\"BLE\":\"short\",\"BATP\":87,\"BATV\":3.98,\"GCB0\":0,\"GCB1\":0,\"GCB2\":0,\"GCB3\":0,\"GCB4\":0,\"GCB5\":0,"
    "\"CTRY\":\"DE\",\"BOOST\":true,\"BPIN\":123456}";
static const char *FRAME_SN1 =
    "{\"TYP\":\"SN1\",\"VIA\":true,\"VIACALL\":\"OE1KFR-12\",\"WSPWD\":\"geheim\",\"ASYM\":false,"
    "\"TZ\":\"CET-1CEST,M3.5.0,M10.5.0/3\",\"MHOP\":5,\"MTU\":1500,\"VOLT\":false,\"NCON\":false}";

static void test_lookup_names(void)
{
    for (int i = 0; i < EXT_REG_COUNT; i++)
        TEST_ASSERT_EQUAL_INT(i, extRegLookup(EXT_REG_TABLE[i].name));
    TEST_ASSERT_EQUAL_INT(EXT_REG_ALL, extRegLookup("all"));
    TEST_ASSERT_EQUAL_INT(EXT_REG_ALL, extRegLookup("ALL"));
    TEST_ASSERT_EQUAL_INT(11, extRegLookup("sn"));
    TEST_ASSERT_EQUAL_INT(12, extRegLookup("sn1"));
    TEST_ASSERT_EQUAL_INT(13, extRegLookup("sn2"));   // BLE SN2 (decision 19), right after SN1
}

static void test_sn2_frame_and_all_run_include_it(void)
{
    const char *f = "{\"TYP\":\"SN2\",\"GWS\":\"1\",\"BEEP\":false}";
    char t[EXT_REG_NAME_MAX + 1];
    TEST_ASSERT_TRUE(extRegFrameTyp(f, strlen(f), t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("SN2", t);
    TEST_ASSERT_EQUAL_STRING("--nodeset", EXT_REG_TABLE[extRegLookup("SN2")].cmd);
    TEST_ASSERT_EQUAL_INT(17, EXT_REG_COUNT);   // the "all" run asks 17 registers (SN2 included)
}

static void test_lookup_unknown(void)
{
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup(nullptr));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup(""));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("S"));     // no prefix match
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("SN3"));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("SN "));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("CONFFINX"));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("--info"));
    TEST_ASSERT_EQUAL_INT(EXT_REG_UNKNOWN, extRegLookup("AAAAAAAAAAAAAAAAAAAAAAAA"));
}

static void test_table_commands_are_console_commands(void)
{
    for (int i = 0; i < EXT_REG_COUNT; i++)
    {
        TEST_ASSERT_EQUAL_INT(0, memcmp(EXT_REG_TABLE[i].cmd, "--", 2));
        TEST_ASSERT_TRUE(strlen(EXT_REG_TABLE[i].name) <= EXT_REG_NAME_MAX);
    }
}

static void test_frame_typ(void)
{
    char t[EXT_REG_NAME_MAX + 1];
    TEST_ASSERT_TRUE(extRegFrameTyp(FRAME_SN1, strlen(FRAME_SN1), t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("SN1", t);
    const char *c = "{\"TYP\":\"CONFFIN\"}";
    TEST_ASSERT_TRUE(extRegFrameTyp(c, strlen(c), t, sizeof(t)));
    TEST_ASSERT_EQUAL_STRING("CONFFIN", t);
    const char *bad = "{\"X\":1}";
    TEST_ASSERT_FALSE(extRegFrameTyp(bad, strlen(bad), t, sizeof(t)));
    const char *cut = "{\"TYP\":\"CONF";
    TEST_ASSERT_FALSE(extRegFrameTyp(cut, strlen(cut), t, sizeof(t)));
}

static void test_key_is_secret(void)
{
    const char *sec[] = {"BPIN", "bpin", "WSPWD", "PWD", "PW", "pw", "PASSWORD", "passphrase", "APIKEY", "KEY",
                         "SECRET", "token", "AUTHTOKEN", "NEWPW2", "WIFIPASS", "MyPwd",
                         "AUTH", "auth", "KISSAUTH", "HMAC", "hmac", "HMACKEY", "CRED", "CREDS", "APICRED",
                         "CODE", "PINCODE", "pincode", "UNLOCKCODE"};
    for (size_t i = 0; i < sizeof(sec) / sizeof(sec[0]); i++)
        TEST_ASSERT_TRUE_MESSAGE(extRegKeyIsSecret(sec[i]), sec[i]);
    const char *pub[] = {"TYP", "CALL", "SSID", "TXPOW", "VPOW", "USERPIN", "OWPIN", "WINDP", "VIACALL", "BATV", "EUDPIP", "",
                         "CODEC", "CODES", "SYMCD", "ENCODED", "CODEX"};
    for (size_t i = 0; i < sizeof(pub) / sizeof(pub[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(extRegKeyIsSecret(pub[i]), pub[i]);
}

static void test_i_bpin_removed_at_end(void)
{
    size_t n = filt(FRAME_I);
    TEST_ASSERT_TRUE(n > 0);
    TEST_ASSERT_NULL(strstr(out, "BPIN"));
    TEST_ASSERT_NULL(strstr(out, "123456"));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"BOOST\":true}"));
    TEST_ASSERT_EQUAL_size_t(strlen(out), n);
}

static void test_sn1_wspwd_removed_in_middle(void)
{
    filt(FRAME_SN1);
    TEST_ASSERT_NULL(strstr(out, "WSPWD"));
    TEST_ASSERT_NULL(strstr(out, "geheim"));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"VIACALL\":\"OE1KFR-12\",\"ASYM\":false,\"TZ\":\"CET-1CEST,M3.5.0,M10.5.0/3\""));
}

static void test_secret_at_start(void)
{
    size_t n = filt("{\"WSPWD\":\"x\",\"TYP\":\"SN1\",\"A\":1}");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"SN1\",\"A\":1}", out);
    TEST_ASSERT_EQUAL_size_t(strlen(out), n);
}

static void test_secret_only_member(void)
{
    filt("{\"BPIN\":1}");
    TEST_ASSERT_EQUAL_STRING("{}", out);
}

static void test_two_secrets_adjacent(void)
{
    filt("{\"TYP\":\"X\",\"BPIN\":1,\"WSPWD\":\"a\",\"B\":2}");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"X\",\"B\":2}", out);
}

static void test_values_with_quotes_and_braces(void)
{
    // secret value holding quotes, braces, a comma and a fake key
    filt("{\"TYP\":\"SN1\",\"WSPWD\":\"a\\\"},\\\"B\\\":{\\\\\",\"VIACALL\":\"x}{\\\"y\"}");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"SN1\",\"VIACALL\":\"x}{\\\"y\"}", out);
    // public value that merely looks like a secret key
    filt("{\"TYP\":\"X\",\"ATXT\":\"\\\"BPIN\\\":1,\"}");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"X\",\"ATXT\":\"\\\"BPIN\\\":1,\"}", out);
}

static void test_nested_secret_keys(void)
{
    filt("{\"TYP\":\"X\",\"CFG\":{\"a\":1,\"PwD\":\"s\",\"deep\":{\"token\":{\"k\":[1,2]},\"ok\":true}},\"L\":[{\"KEY\":1,\"z\":2}]}");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"X\",\"CFG\":{\"a\":1,\"deep\":{\"ok\":true}},\"L\":[{\"z\":2}]}", out);
    // secret member whose value is an object holding more secrets
    filt("{\"SECRET\":{\"BPIN\":1},\"A\":2}");
    TEST_ASSERT_EQUAL_STRING("{\"A\":2}", out);
}

static void test_escaped_key_cannot_hide(void)
{
    // "\u0042PIN" decodes to BPIN, "WS\u0050WD" to WSPWD, "W\u0053PWD" too
    filt("{\"\\u0042PIN\":1,\"WS\\u0050WD\":\"a\",\"A\":2}");
    TEST_ASSERT_EQUAL_STRING("{\"A\":2}", out);
    filt("{\"PA\\u0053S\":1,\"A\":2}");
    TEST_ASSERT_EQUAL_STRING("{\"A\":2}", out);
}

static void test_overlong_key_removed(void)
{
    filt("{\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPWD\":1,\"A\":2}");
    TEST_ASSERT_EQUAL_STRING("{\"A\":2}", out);
}

static void test_whitespace_input(void)
{
    filt(" { \"TYP\" : \"X\" , \"WSPWD\" : \"a b\" , \"B\" : [ 1 , 2 ] } ");
    TEST_ASSERT_EQUAL_STRING("{\"TYP\":\"X\",\"B\":[1,2]}", out);
}

static void test_with_type_prefix(void)
{
    filt(FRAME_SN1, true);
    TEST_ASSERT_EQUAL_INT(0, strncmp(out, "{\"type\":\"reg\",\"TYP\":\"SN1\",", 26));
    TEST_ASSERT_NULL(strstr(out, "WSPWD"));
    filt("{\"BPIN\":1}", true);
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"reg\"}", out);
}

static void test_fail_closed(void)
{
    TEST_ASSERT_EQUAL_size_t(0, filt(""));
    TEST_ASSERT_EQUAL_size_t(0, filt("[1]"));
    TEST_ASSERT_EQUAL_size_t(0, filt("{\"A\":1"));            // truncated
    TEST_ASSERT_EQUAL_size_t(0, filt("{\"A\":\"x"));          // cut in a string
    TEST_ASSERT_EQUAL_size_t(0, filt("{\"A\":1}x"));          // trailing garbage
    TEST_ASSERT_EQUAL_size_t(0, filt("{\"A\" 1}"));
    TEST_ASSERT_EQUAL_size_t(0, filt("{\"A\":{\"B\":{\"C\":{\"D\":{\"E\":{\"F\":{\"G\":{\"H\":{\"I\":{\"J\":1}}}}}}}}}}")); // too deep
    TEST_ASSERT_EQUAL('\0', out[0]);                           // nothing left in out
    TEST_ASSERT_EQUAL_size_t(0, extRegFilter(nullptr, 3, out, sizeof(out), false));
    // output buffer too small
    char small[8];
    TEST_ASSERT_EQUAL_size_t(0, extRegFilter(FRAME_I, strlen(FRAME_I), small, sizeof(small), false));
}

static void test_max_payload_fits_reply(void)
{
    // a 244-byte register plus the type member must fit EXT_REG_REPLY_MAX
    char big[EXT_REG_PAYLOAD_MAX + 1];
    memset(big, 0, sizeof(big));
    int n = snprintf(big, sizeof(big), "{\"TYP\":\"SN1\",\"VIACALL\":\"");
    while (n < EXT_REG_PAYLOAD_MAX - 2)
        big[n++] = 'a';
    big[n++] = '"';
    big[n++] = '}';
    TEST_ASSERT_EQUAL_INT(EXT_REG_PAYLOAD_MAX, n);
    size_t r = filt(big, true);
    TEST_ASSERT_EQUAL_size_t((size_t)n + 13, r);
    TEST_ASSERT_TRUE(r < sizeof(out));
}

// ---- reading the firmware source (as test_command_setters does) ----
// __FILE__ is relative under PlatformIO's native runner: walk up from the working directory until the
// test file and platformio.ini sit side by side.
static std::string read_repo_file(const char *rel)
{
    return repo_slurp(rel);
}

// Keys of the register frames: every  <var>["KEY"] = ...  assignment of the command code (the
// JsonDocument builders; no other code there assigns a string-literal index). Scanned by hand, no regex.
static std::set<std::string> emitted_keys_from_source(void)
{
    std::set<std::string> keys;
    std::istringstream in(command_source());
    std::string line;
    while (std::getline(in, line))
    {
        size_t pos = 0;
        while ((pos = line.find("[\"", pos)) != std::string::npos)
        {
            const size_t end = line.find("\"]", pos + 2);
            if (end == std::string::npos)
                break;
            const std::string key = line.substr(pos + 2, end - pos - 2);
            size_t k = end + 2;
            while (k < line.size() && (line[k] == ' ' || line[k] == '\t'))
                k++;
            const bool assign = k < line.size() && line[k] == '=' && (k + 1 >= line.size() || line[k + 1] != '=');
            const bool ident_before = pos > 0 && (isalnum((unsigned char)line[pos - 1]) || line[pos - 1] == '_');
            bool plain = !key.empty();
            for (size_t c = 0; c < key.size(); c++)
                if (!isalnum((unsigned char)key[c]) && key[c] != '_')
                    plain = false;
            if (assign && ident_before && plain)
                keys.insert(key);
            pos = end + 2;
        }
    }
    return keys;
}

// Every key the register builders emit (derived from the command code, not hand-kept): it must either
// be on the reviewed public list (and pass the filter) or on the secret list (and be removed). A key that is
// new in the source is on neither list and FAILS here until someone has looked at it: the filter is a
// denylist, so an unreviewed key would go to the EXTUDP peer.
static void test_all_emitted_keys_audit(void)
{
    // reviewed 2026-11: public, goes out
    const char *pub[] = {
        "TYP", "PARM", "UNIT", "FORMAT", "EQNS", "VALES", "PTIME",
        "TEMP", "TOFFI", "TOUT", "TOFFO", "HUM", "PRES", "QNH", "ALT", "GAS", "CO2", "VBUS", "VSHUNT", "VAMP", "VPOW", "VOK", "VBAD",
        "MCP23017", "AxOUT", "AxVAL", "BxOUT", "BxVAL",
        "FWVER", "CALL", "ID", "HWID", "MAXV", "BLE", "BATP", "BATV", "GCB0", "GCB1", "GCB2", "GCB3", "GCB4", "GCB5", "CTRY", "BOOST",
        "BDATE", "CHG", "CHGMA",
        "LAT", "LON", "SAT", "SFIX", "HDOP", "RATE", "NEXT", "DIST", "DIRn", "DIRo", "DATE",
        "BME", "BMP", "BMP3", "BMP3F", "AHT", "AHTF", "BMXF", "680", "680F", "811", "811F", "SS", "LPS33", "OW", "OWPIN", "OWF", "USERPIN",
        "INA226", "SHUNT", "IMAX", "SAMP", "SHT", "SHTF", "226", "226F", "226TX", "UV", "UVF", "WIND", "WINDP",
        "SSID", "IP", "GW", "AP", "DNS", "SUB", "OWNIP", "OWNGW", "OWNMS", "OWNDNS", "OWNNTP", "EUDP", "EUDPIP", "TXPOW", "AL", "ON", "PORT", "SES",
        "WS", "DISP", "BTN", "MSH", "GPS", "TRACK", "UTCOF", "TXP", "MQRG", "MSF", "MCR", "MBW", "GWNPOS", "NOALL", "NOPMOTHER", "BLED", "CHGLED", "GWS",
        "VIA", "VIACALL", "ASYM", "TZ", "MHOP", "MTU", "VOLT", "MWAKE", "BEEP", "NCON", "KISS", "LEDNF",   // MWAKE: upstream #1321, bool; BEEP: upstream #1347, bool (T114 beeper)
        "POSPRE",   // WEB-UI-02 D2: position precision enum, not secret
        "BLEDS", "WINDC", "UVI", "WSPD", "WGST",   // BLE-FB-01 (2026-12): LED steady flag, windcal, live UV/wind values; not secret
        "APN", "AFC", "AK", "AFL", "ACK", "ADC", "ADCRAW", "ADCE1", "ADCE2", "ADCSL", "ADCOF", "ADCAT",
        "ATXT", "SYMID", "SYMCD", "NAME"};
    // secrets: must be removed by the filter
    const char *sec[] = {"BPIN", "WSPWD", "PW", "ALPW"};

    std::set<std::string> pubSet(pub, pub + sizeof(pub) / sizeof(pub[0]));
    std::set<std::string> secSet(sec, sec + sizeof(sec) / sizeof(sec[0]));
    const std::set<std::string> keys = emitted_keys_from_source();
    TEST_ASSERT_TRUE_MESSAGE(keys.size() > 100, "source scan found too few keys: the scan is broken");

    for (std::set<std::string>::const_iterator it = keys.begin(); it != keys.end(); ++it)
    {
        const bool isPub = pubSet.count(*it) != 0, isSec = secSet.count(*it) != 0;
        const std::string msg = "key not reviewed (add to pub[] or sec[] after checking it is not a secret): " + *it;
        TEST_ASSERT_TRUE_MESSAGE(isPub || isSec, msg.c_str());
        if (isPub)
            TEST_ASSERT_FALSE_MESSAGE(extRegKeyIsSecret(it->c_str()), it->c_str());
        if (isSec)
            TEST_ASSERT_TRUE_MESSAGE(extRegKeyIsSecret(it->c_str()), it->c_str());
    }
    // the reviewed lists themselves: the secrets are still emitted (else the entry is stale) and removed
    for (size_t i = 0; i < sizeof(sec) / sizeof(sec[0]); i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(keys.count(sec[i]) != 0, sec[i]);
        TEST_ASSERT_TRUE_MESSAGE(extRegKeyIsSecret(sec[i]), sec[i]);
    }
    // a hand-picked public list entry that the new token rules must not catch
    for (size_t i = 0; i < sizeof(pub) / sizeof(pub[0]); i++)
        TEST_ASSERT_FALSE_MESSAGE(extRegKeyIsSecret(pub[i]), pub[i]);
}

// ---- state of a query / "all" run ----
static void test_run_all_steps_and_done(void)
{
    ExtRegRun r;
    extRegRunReset(r);
    TEST_ASSERT_FALSE(extRegRunBusy(r));
    int idx = -1;
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_NONE, extRegAllStep(r, 1000, &idx));   // no run, nothing to do
    extRegRunStartAll(r, 1000);
    TEST_ASSERT_TRUE(extRegRunBusy(r));
    uint32_t now = 1000;
    for (int i = 0; i < EXT_REG_COUNT; i++)
    {
        TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_RUN, extRegAllStep(r, now, &idx));
        TEST_ASSERT_EQUAL_INT(i, idx);
        TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_NONE, extRegAllStep(r, now + EXT_REG_ALL_STEP_MS - 1, &idx));   // 100 ms gap
        now += EXT_REG_ALL_STEP_MS;
    }
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_DONE, extRegAllStep(r, now, &idx));
    TEST_ASSERT_FALSE(extRegRunBusy(r));
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_NONE, extRegAllStep(r, now + 1000, &idx));
}

// "all" at index 5, then EXTUDP off (the tick stops being called), a new peer, EXTUDP on: the rest of the old run
// must not go on towards the new peer. resetExternUDP() calls extRegRunReset() for that.
static void test_reset_drops_a_paused_all_run(void)
{
    ExtRegRun r;
    extRegRunReset(r);
    extRegRunStartAll(r, 0);
    int idx = -1;
    uint32_t now = 0;
    for (int i = 0; i < 5; i++, now += EXT_REG_ALL_STEP_MS)
        TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_RUN, extRegAllStep(r, now, &idx));
    TEST_ASSERT_EQUAL_INT(5, r.allIdx);
    r.pending = true;   // a queued query too
    extRegRunReset(r);
    TEST_ASSERT_FALSE(extRegRunBusy(r));
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_NONE, extRegAllStep(r, now + 60000, &idx));   // nothing is asked of the new peer
    // and a fresh run starts clean at register 0
    extRegRunStartAll(r, now + 60000);
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_RUN, extRegAllStep(r, now + 60000, &idx));
    TEST_ASSERT_EQUAL_INT(0, idx);
}

// Why the reset also matters for time: a run paused for more than 2^31 ms (24.8 days) is never due again,
// the signed compare reads the stored deadline as lying in the future. Without the reset the node would
// refuse every new query ("previous query still running") until reboot.
static void test_paused_run_stalls_after_24_8_days_unless_reset(void)
{
    ExtRegRun r;
    extRegRunReset(r);
    extRegRunStartAll(r, 0);
    int idx = -1;
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_RUN, extRegAllStep(r, 0, &idx));
    const uint32_t later = 0x80000000u + 1000u;   // 24.8 days on
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_NONE, extRegAllStep(r, later, &idx));   // stalled
    TEST_ASSERT_TRUE(extRegRunBusy(r));                                        // and busy for ever
    extRegRunReset(r);
    TEST_ASSERT_FALSE(extRegRunBusy(r));
    extRegRunStartAll(r, later);
    TEST_ASSERT_EQUAL_INT(EXT_REG_STEP_RUN, extRegAllStep(r, later, &idx));
}

// The calls that cannot run on the host (extudp_functions.cpp and most command files are not compiled by any native
// env) are pinned in the source text: the order of statements is the fix.
static std::string function_body(const std::string &src, const char *head)
{
    const size_t a = src.find(head);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, head);
    const size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, head);
    return src.substr(a, b - a);
}

static void test_wiring_reset_extudp_clears_the_register_state(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const std::string body = function_body(src, "void resetExternUDP()\n{");
    const size_t reg = body.find("extRegReset();");
    const size_t ap = body.find("if(bWIFIAP)");
    TEST_ASSERT_TRUE_MESSAGE(reg != std::string::npos, "resetExternUDP() does not call extRegReset()");
    TEST_ASSERT_TRUE_MESSAGE(ap != std::string::npos && reg < ap, "extRegReset() must come before the bWIFIAP return");
    // the stub of the EXT_NO_SOCKET build and the real one both exist
    TEST_ASSERT_TRUE(src.find("void extRegReset() {}") != std::string::npos);
    TEST_ASSERT_TRUE(src.find("extRegRunReset(regRun_st);") != std::string::npos);
}

// Reg-Out on the serial console only with bLORADEBUG (not on every register of an "all" run)
static void test_wiring_reg_out_log_is_debug_only(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    size_t pos = 0;
    int n = 0;
    while ((pos = src.find("ext.tx kind=reg ", pos)) != std::string::npos)
    {
        const std::string before = src.substr(pos > 60 ? pos - 60 : 0, pos > 60 ? 60 : pos);
        TEST_ASSERT_TRUE_MESSAGE(before.find("if(bLORADEBUG)") != std::string::npos, "Reg-Out printed without bLORADEBUG");
        n++;
        pos += 5;
    }
    TEST_ASSERT_EQUAL_INT(2, n);
}

// ---- EXT-PEER-01 and the wave's other cross-file wiring (not compiled on the host, pinned in the source text) ----

static size_t find_after(const std::string &s, const char *needle, size_t from, const char *msg)
{
    const size_t p = s.find(needle, from);
    TEST_ASSERT_TRUE_MESSAGE(p != std::string::npos, msg);
    return p;
}

// getExternUDP() is the only task that touches the socket: it consumes the flag on every pass, before any early return,
// and acts on the decision. Callers gate on bEXTUDP, so a request made while EXTUDP is off waits for the first pass after
// it is switched on, which is harmless (extudp_refresh.h).
static void test_wiring_get_extern_udp_consumes_the_peer_refresh_flag(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const size_t flag = find_after(src, "static std::atomic<bool> s_peerRefresh", 0, "s_peerRefresh flag is gone");
    const std::string tail = src.substr(flag);
    const std::string body = function_body(tail, "void getExternUDP()\n{");
    const size_t dec = find_after(body, "extudp_refresh_decide(s_peerRefresh.exchange(false)", 0, "the flag is not consumed in the decision call");
    const size_t ex = dec;
    const size_t firstReturn = find_after(body, "return;", 0, "getExternUDP() has no return");
    TEST_ASSERT_TRUE_MESSAGE(ex < firstReturn, "the flag must be consumed before the first early return");
    // RESET -> resetExternUDP(), START -> startExternUDP(), each right under its own test
    const size_t rst = find_after(body, "refresh == EXTUDP_REFRESH_RESET", 0, "no RESET branch");
    const size_t rstCall = find_after(body, "resetExternUDP();", rst, "RESET does not call resetExternUDP()");
    TEST_ASSERT_TRUE_MESSAGE(rstCall - rst < 80, "resetExternUDP() is not under the RESET test");
    const size_t st = find_after(body, "refresh == EXTUDP_REFRESH_START", 0, "no START branch");
    const size_t stCall = find_after(body, "startExternUDP();", st, "START does not call startExternUDP()");
    TEST_ASSERT_TRUE_MESSAGE(stCall - st < 80, "startExternUDP() is not under the START test");
    // the only place the platform allows opening: nRF52 with Ethernet up (never on an uninitialised W5100S, N-20)
    const size_t gate = find_after(body, "const bool mayOpenHere = neth.hasIPaddress;", 0, "the nRF52 open gate (neth.hasIPaddress) is missing");
    find_after(body, "bEXTUDP, hasExternIPaddress, mayOpenHere);", dec, "the decision does not use the Ethernet gate");
    TEST_ASSERT_TRUE_MESSAGE(gate < dec, "the Ethernet gate must be evaluated before the decision");
}

// EXT-04: a refused target keeps the stored one and its peer, so the only refresh follows save_settings() on the
// accepted path.
static void test_wiring_extudpip_refreshes_the_peer_only_after_storing(void)
{
    const std::string src = command_source();
    const std::string br = command_handler("extudpip");
    const char *hook = "extudpRequestPeerRefresh();";
    size_t all = 0, pos = 0;
    while ((pos = src.find(hook, pos)) != std::string::npos) { all++; pos += 5; }
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, (int)all, "expected two refresh hooks in the command code: --extudpip and --extudp on");
    // nRF52 opens a closed socket on request only. Not for a repeated "on": that would restart a working socket.
    const std::string on = command_handler("extudp on");
    const size_t guard = find_after(on, "if(!bEXTUDP)", 0, "--extudp on requests a refresh even when it is already on");
    const size_t req = find_after(on, hook, guard, "--extudp on does not request the socket");
    TEST_ASSERT_TRUE_MESSAGE(req - guard < 80, "the request is not under the already-on check");
    TEST_ASSERT_TRUE_MESSAGE(req < find_after(on, "bEXTUDP=true;", 0, "--extudp on does not switch on"), "the check must come before the switch");
    const size_t refuse = find_after(br, "extudp_target_reason(tv)", 0, "refusal path not found");
    const size_t refuseRet = find_after(br, "return CMD_DONE;", refuse, "refusal path has no return");
    const size_t store = find_after(br, "memcpy(meshcom_settings.node_extern, target", 0, "the target is not stored");
    TEST_ASSERT_TRUE_MESSAGE(store > refuseRet, "the target must be stored after the check");
    const size_t save = find_after(br, "save_settings();", store, "accepted path has no save_settings()");
    find_after(br, hook, save, "no hook after save_settings()");
}

// startExternUDP(): an empty node_extern (after "--extudpip none" or a refusal) must not reach DNS, begin() or the
// latch. Same threshold as the send path and resetExternUDP().
static void test_wiring_start_extern_udp_has_the_empty_field_gate(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const std::string body = function_body(src, "void startExternUDP()\n{");
    const size_t latch = find_after(body, "if(hasExternIPaddress)", 0, "startExternUDP() lost its latched check");
    const size_t gate = find_after(body, "if(!extudp_target_set(meshcom_settings.node_extern))", latch, "no empty-field gate after the latch check");
    const size_t ret = find_after(body, "return;", gate, "empty-field gate does not return");
    TEST_ASSERT_TRUE_MESSAGE(ret - gate < 80, "empty-field gate does not return directly");
    TEST_ASSERT_TRUE_MESSAGE(gate < find_after(body, "extDnsResolve(", 0, "no DNS call"), "gate must precede the DNS lookup");
    TEST_ASSERT_TRUE_MESSAGE(gate < find_after(body, "UdpExtern.begin(", 0, "no begin()"), "gate must precede begin()");
    TEST_ASSERT_TRUE_MESSAGE(gate < find_after(body, "hasExternIPaddress=true;", 0, "no latch"), "gate must precede the latch");
}

// startExternUDP(): a literal-IP parse failure (RAK: "mcapp.local" passes the target check) must not latch with
// apip still on the old peer.
static void test_wiring_start_extern_udp_checks_the_literal_ip_parse(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const std::string body = function_body(src, "void startExternUDP()\n{");
    TEST_ASSERT_TRUE_MESSAGE(body.find("\n    apip.fromString(str_ip);") == std::string::npos, "apip.fromString() result is ignored again");
    const size_t parse = find_after(body, "if(!apip.fromString(str_ip))", 0, "apip.fromString() result is not tested");
    const size_t ret = find_after(body, "return;", parse, "parse failure does not return");
    const size_t stop = find_after(body, "UdpExtern.stop();", parse, "a failed parse keeps the socket bound");
    TEST_ASSERT_TRUE_MESSAGE(stop < ret, "UdpExtern.stop() must come before the return of the parse failure");
    const size_t latch = find_after(body, "hasExternIPaddress=true;", 0, "no latch");
    TEST_ASSERT_TRUE_MESSAGE(ret < latch, "a failed parse must return before the latch");
    TEST_ASSERT_TRUE_MESSAGE(ret - parse < 500, "the parse failure block is too long to be a plain return");
}

// The "no WiFI connection" line is reached on every pass while the link is down: rate-limited.
static void test_wiring_no_wifi_log_is_rate_limited(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const std::string body = function_body(src, "void startExternUDP()\n{");
    const size_t msg = find_after(body, "ext.fail why=no_wifi", 0, "no-WiFi message is gone");
    TEST_ASSERT_TRUE_MESSAGE(body.rfind("30000", msg) != std::string::npos && msg - body.rfind("30000", msg) < 300,
                             "the no-WiFi message is not under a 30 s limiter");
}

// WEB-PIN-01: the web handler validates the port (and refuses an input pin) before --setout runs.
static void test_wiring_web_mcpout_checks_the_port_before_the_command(void)
{
    const std::string src = read_repo_file("src/web_functions/web_setup.cpp");
    const size_t a = find_after(src, "equals(\"mcpout\")", 0, "mcpout branch not found");
    const size_t b = find_after(src, "equals(\"mcpname\")", a, "end of the mcpout branch not found");
    const std::string br = src.substr(a, b - a);
    const size_t chk = find_after(br, "mcpout_check_port(", 0, "mcpout_check_port() is not called");
    const size_t cmd = find_after(br, "commandAction(", 0, "mcpout does not run the command");
    TEST_ASSERT_TRUE_MESSAGE(chk < cmd, "mcpout_check_port() must come before commandAction()");
    const size_t fail = find_after(br, "WS_RETURNCODE_FAIL", chk, "no FAIL answer after the check");
    TEST_ASSERT_TRUE_MESSAGE(fail < cmd, "the refusal must be answered before commandAction()");
}

// TD-34: switching BLE from the console sets a dirty flag; the loop (the only task that may touch LVGL) repaints.
static void test_wiring_ble_header_repaint_goes_through_the_loop(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string setter = function_body(src, "void esp32SetBleEnabled(bool on)\n{");
    TEST_ASSERT_TRUE_MESSAGE(setter.find("s_bleHeaderDirty = true;") != std::string::npos, "esp32SetBleEnabled() does not set the dirty flag");
    TEST_ASSERT_TRUE_MESSAGE(setter.find("tdeck_update_header_bt") == std::string::npos, "esp32SetBleEnabled() must not call LVGL itself");
    const std::string loop = function_body(src, "void esp32loop()\n{");
    const size_t c = find_after(loop, "if(s_bleHeaderDirty)", 0, "esp32loop() does not consume the flag");
    const std::string blk = loop.substr(c, 260);
    const size_t clr = find_after(blk, "s_bleHeaderDirty = false;", 0, "the flag is not cleared in the loop");
    const size_t upd = find_after(blk, "tdeck_update_header_bt();", clr, "the loop does not repaint the header next to the flag");
    TEST_ASSERT_TRUE(clr < upd);
}

// AU-33 / TD-30: the BLE drop sequence and the user-off stack stop (esp32_main.cpp cannot run on the host).
static void test_wiring_ble_drop_and_pause_never_deinits_with_a_link(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string fn = function_body(src, "static bool bleDropAndPause(uint32_t waitMs, TickType_t lockTicks)\n{");
    const size_t adv = find_after(fn, "advertiseOnDisconnect(false)", 0, "no advertiseOnDisconnect(false)");
    const size_t stop = find_after(fn, "stopAdvertising()", adv, "no stopAdvertising after it");
    const size_t term = find_after(fn, "disconnect(", stop, "no link terminate after the advertising stop");
    const size_t gone = find_after(fn, "while(bleLinkUp())", term, "no link-gone check after the terminate");
    const size_t wait = find_after(fn, "vTaskDelay(", gone, "no bounded wait inside the link-gone loop");
    const size_t pause = find_after(fn, "bleStopStack(", wait, "the stack is not stopped after the link-gone wait");
    TEST_ASSERT_TRUE(adv < stop && stop < term && term < gone && gone < wait && wait < pause);
    TEST_ASSERT_TRUE_MESSAGE(fn.find("NimBLEDevice::deinit") == std::string::npos, "the drop path must reach deinit only through the shared stop helper");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("au.fail what=ble_drop why=timeout") != std::string::npos, "no timeout log");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("au.state step=phone_drop took_ms=%u") != std::string::npos, "no ok log");
    // the shared helper is the only deinit site next to the guard force pause; it rechecks the link under s_bleLife
    const std::string st = function_body(src, "static bool bleStopStack(void)\n{");
    const size_t chk = find_after(st, "bleLinkUp()", 0, "the stop helper does not recheck the link");
    const size_t di = find_after(st, "NimBLEDevice::deinit(true)", 0, "the stop helper does not deinit");
    TEST_ASSERT_TRUE(chk < di);
}

static void test_wiring_ble_off_stops_the_stack_and_on_resumes(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string fn = function_body(src, "void esp32SetBleEnabled(bool on)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("bleDropAndPause(") != std::string::npos, "off does not drop the phone and stop the stack");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("esp32BleResume()") != std::string::npos, "on does not resume the stack");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("s_bleHeaderDirty = true;") != std::string::npos, "dirty flag");
}

// AU-33: the I2S driver (~37 KB internal DMA RAM) is installed lazily and dropped after an idle period.
static void test_wiring_audio_i2s_is_lazy_and_idle_uninstalled(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_audio.cpp");
    const std::string init = function_body(src, "void init_audio()\n{");
    TEST_ASSERT_TRUE(init.find("audio_i2s_install") == std::string::npos);
    TEST_ASSERT_TRUE(init.find("i2s_driver_uninstall(i2s_num);") != std::string::npos);
    TEST_ASSERT_TRUE(init.find("if (meshcom_settings.node_mute)") == std::string::npos);
    const std::string task = function_body(src, "static void play_function(void *parameter)\n{");
    TEST_ASSERT_TRUE(task.find("AUDIO_I2S_IDLE_MS") != std::string::npos);
    TEST_ASSERT_TRUE(task.find("portMAX_DELAY") == std::string::npos);
    const size_t idle = task.find("audio:i2s-idle-uninst");
    TEST_ASSERT_TRUE(idle != std::string::npos);
    TEST_ASSERT_TRUE(task.rfind("i2s_driver_uninstall", idle) != std::string::npos);
    TEST_ASSERT_TRUE(task.rfind("audio.isRunning()", idle) != std::string::npos);
    // unmute no longer installs; the first sound does
    const size_t mute = task.find("AUDIO_REQ_MUTE");
    const size_t mend = task.find("continue;", mute);
    TEST_ASSERT_TRUE(task.substr(mute, mend - mute).find("audio_i2s_install") == std::string::npos);
    TEST_ASSERT_TRUE(task.find("audio_i2s_install", mend) != std::string::npos);
}

static void test_wiring_ble_resume_honours_user_off(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string fn = function_body(src, "bool esp32BleResume(void)\n{");
    const size_t skip = find_after(fn, "ble.state what=resume to=off why=user", 0, "no user_off skip");
    const size_t start = find_after(fn, "bleStackStart(true)", 0, "no stack start");
    TEST_ASSERT_TRUE_MESSAGE(skip < start, "the user-off check must come before the stack start");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("!bleAdvWanted()") != std::string::npos, "the skip does not ask the user intent");
}

static void test_wiring_boot_skips_the_ble_stack_when_user_off(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t c = find_after(src, "s_bleLife = xSemaphoreCreateMutex();", 0, "boot BLE init not found");
    const size_t start = find_after(src, "bleStackStart(bleAdvNow);", c, "boot stack start not found");
    const std::string seg = src.substr(c, start - c);   // everything between the mutex and the stack start
    TEST_ASSERT_TRUE_MESSAGE(seg.find("if(!bleAdvWanted())") != std::string::npos && seg.find("s_bleDown = true;") != std::string::npos &&
                             seg.find("ble.state what=boot to=off why=user") != std::string::npos,
                             "boot does not skip the stack (down, logged) when the user switched BLE off");
    TEST_ASSERT_TRUE_MESSAGE(seg.find("else") != std::string::npos, "the stack start is not the else branch of the user-off check");
}

// AU-33 review M4: isPhoneReady is also 1 for an AppLink LAN session (no BLE link). The BLE stop/pause/drop code asks the
// BLE link only (deviceConnected / getConnectedCount), else an AppLink session blocks the pause and the drop wait never ends.
static void test_wiring_ble_stop_paths_ask_the_ble_link_only(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const size_t a = src.find("static bool bleStopStack(void)\n{");
    const size_t b = src.find("#if AU_BLE_PAUSE || INSTRUMENT_ENABLED\nbool esp32BleForcePause");
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos && b != std::string::npos && a < b, "BLE stop region not found");
    const std::string region = src.substr(a, b - a);   // bleStopStack, esp32BlePause, the drop (the classic forced pause only logs it)
    TEST_ASSERT_TRUE_MESSAGE(region.find("isPhoneReady") == std::string::npos,
                             "a BLE stop/pause/drop path tests isPhoneReady (true for an AppLink session without a BLE link)");
    const std::string pause = function_body(src, "bool esp32BlePause(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(pause.find("bleLinkUp()") != std::string::npos, "esp32BlePause() does not ask the BLE link");
}

// AU-33 review M3: esp32SetBleEnabled(false) runs on the loop task (task watchdog 5 s, panic): bounded lock take, a short
// drop wait, the watchdog fed in the wait loop, never portMAX_DELAY.
static void test_wiring_ble_off_setter_never_blocks_near_the_watchdog(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string set = function_body(src, "void esp32SetBleEnabled(bool on)\n{");
    TEST_ASSERT_TRUE_MESSAGE(set.find("portMAX_DELAY") == std::string::npos, "the setter takes a lock without a bound");
    TEST_ASSERT_TRUE_MESSAGE(set.find("DropAndPause(3000") == std::string::npos, "the setter waits 3 s for the disconnect (WDT 5 s)");
    TEST_ASSERT_TRUE_MESSAGE(set.find("bleDropAndPause(1500, pdMS_TO_TICKS(500))") != std::string::npos,
                             "the setter does not use the short, lock-bounded drop");
    const std::string fn = function_body(src, "static bool bleDropAndPause(uint32_t waitMs, TickType_t lockTicks)\n{");
    TEST_ASSERT_TRUE_MESSAGE(fn.find("xSemaphoreTake(s_bleLife, lockTicks)") != std::string::npos, "the drop does not use the caller's lock bound");
    const size_t d = fn.find("vTaskDelay(pdMS_TO_TICKS(50))");
    TEST_ASSERT_TRUE_MESSAGE(d != std::string::npos, "no poll delay in the drop");
    const size_t w = fn.rfind("esp_task_wdt_reset()", d);
    TEST_ASSERT_TRUE_MESSAGE(w != std::string::npos && d - w < 700, "the drop wait loop does not feed the task watchdog");
}

// AU-33 review M5/S8: an "on" while an AU job runs is kept as a pending resume (the loop retry path takes it); a user-off
// stack that is still up (the drop timed out) is stopped by the loop backstop once the link is gone.
static void test_wiring_ble_on_during_a_job_is_not_lost_and_off_is_finished_by_the_loop(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string set = function_body(src, "void esp32SetBleEnabled(bool on)\n{");
    const size_t busy = find_after(set, "fst.state == FWS_BUSY", 0, "the busy check is gone");
    const size_t ret = find_after(set, "return;", busy, "no return after the busy check");
    TEST_ASSERT_TRUE_MESSAGE(set.substr(busy, ret - busy).find("s_bleResumeFailed = true") != std::string::npos,
                             "a deferred 'on' does not leave a pending resume for the loop retry");
    TEST_ASSERT_TRUE_MESSAGE(src.find("if(s_bleDown && s_bleResumeFailed && !s_bleGuard") != std::string::npos, "loop retry path moved");
    const std::string res = function_body(src, "bool esp32BleResume(void)\n{");
    const size_t skip = find_after(res, "ble.state what=resume to=off why=user", 0, "no user_off skip");
    TEST_ASSERT_TRUE_MESSAGE(res.substr(skip > 300 ? skip - 300 : 0, 300).find("s_bleResumeFailed = false") != std::string::npos,
                             "the user_off skip leaves the pending-resume flag set");
    const size_t bs = find_after(src, "TD-30 backstop: user off, stack still up", 0, "no loop backstop that finishes a timed-out off");
    const size_t st = find_after(src, "&& bleStopStack())", bs, "the backstop does not stop the stack");
    TEST_ASSERT_TRUE_MESSAGE(st - bs < 900, "the stop is not inside the backstop");
    TEST_ASSERT_TRUE_MESSAGE(src.substr(bs, st - bs).find("FWS_BUSY") != std::string::npos, "the backstop stops under a running AU job");
    TEST_ASSERT_TRUE_MESSAGE(set.rfind("if(s_bleDown)\n        mlog('I', \"ble.state enabled=0 stack=down\");") != std::string::npos,
                             "the timeout log claims stack;up although a job may have paused BLE meanwhile");
}

static void test_error_and_done_json(void)
{
    char b[64];
    size_t n = extRegErrorJson(b, sizeof(b), "unknown");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"reg\",\"err\":\"unknown\"}", b);
    TEST_ASSERT_EQUAL_size_t(strlen(b), n);
    n = extRegErrorJson(b, sizeof(b), "unavailable");
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"reg\",\"err\":\"unavailable\"}", b);
    TEST_ASSERT_EQUAL_size_t(0, extRegErrorJson(b, 10, "unknown"));
    n = extRegDoneJson(b, sizeof(b));
    TEST_ASSERT_EQUAL_STRING("{\"type\":\"reg\",\"q\":\"all\",\"done\":true}", b);
    TEST_ASSERT_EQUAL_size_t(strlen(b), n);
}

static void test_limiter(void)
{
    ExtRegLimiter l = {0, false};
    TEST_ASSERT_TRUE(extRegAllow(l, 0));        // first one, even at t=0
    TEST_ASSERT_FALSE(extRegAllow(l, 999));
    TEST_ASSERT_FALSE(extRegAllow(l, 500));
    TEST_ASSERT_TRUE(extRegAllow(l, 1000));
    TEST_ASSERT_FALSE(extRegAllow(l, 1999));    // a dropped one does not move the window
    TEST_ASSERT_TRUE(extRegAllow(l, 2000));
    // millis() wrap
    ExtRegLimiter w = {0xFFFFFF00u, true};
    TEST_ASSERT_FALSE(extRegAllow(w, 0x00000010u));  // 272 ms later
    TEST_ASSERT_TRUE(extRegAllow(w, 0x00000400u));   // 1.3 s later
}

// AU-33 review round 2: (1) the BLE stop keeps the phone rings while an AppLink LAN session owns the link (classic
// ESP32 drains both from the same dynamic rings); (2) a failed I2S install is not taken for an installed driver; (3) a
// deferred "on" during a job gets a fresh loop-retry budget.
static void test_wiring_review2_rings_i2s_retry(void)
{
    const std::string src = read_repo_file("src/esp32/esp32_main.cpp");
    const std::string stop = function_body(src, "static bool bleStopStack(void)\n{");
    const size_t g = stop.find("if(!phoneLinkOwnedBy(&g_phoneLink, PL_NET))\n        phoneRingsDetach();");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "bleStopStack() detaches the phone rings under an AppLink session");
    const std::string set = function_body(src, "void esp32SetBleEnabled(bool on)\n{");
    const size_t f = set.find("s_bleResumeFailed = true;");
    TEST_ASSERT_TRUE_MESSAGE(f != std::string::npos && set.find("s_bleRetries = 0;", f) != std::string::npos,
                             "a deferred on does not reset the loop retry budget");
    const std::string au = read_repo_file("src/esp32/esp32_audio.cpp");
    TEST_ASSERT_TRUE_MESSAGE(au.find("s_i2sInstalled = audio_i2s_install();") != std::string::npos,
                             "the audio task marks the driver installed without checking the install result");
    const std::string inst = function_body(au, "static bool audio_i2s_install()\n{");
    TEST_ASSERT_TRUE_MESSAGE(inst.find("if (err != ESP_OK)") != std::string::npos, "audio_i2s_install() ignores the install result");
}

// ---- register reply buffer: on demand, never static (EXT-REG heap, 264 bytes) ----
// The register section is not compiled on the host (NATIVE_BUILD has no socket), so this is pinned in the text.

static void test_wiring_reg_reply_is_not_static_storage(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("static char regReply[") == std::string::npos, "regReply is still a static array");
    TEST_ASSERT_TRUE_MESSAGE(src.find("sizeof(regReply)") == std::string::npos, "sizeof(regReply) is the pointer size");
    TEST_ASSERT_TRUE_MESSAGE(src.find("EXT_REG_REPLY_MAX") != std::string::npos, "capacity must be EXT_REG_REPLY_MAX");
}

static void test_wiring_reg_reply_alloc_free_paths(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    // one allocation site; its failure is printed in every build (regLog() is silent on a release node)
    TEST_ASSERT_EQUAL_INT(1, (int)src_count(src, "regReply = (char *)malloc(EXT_REG_REPLY_MAX)"));
    const std::string al = src_fn_body(src, "static bool regBufAlloc()");
    TEST_ASSERT_TRUE_MESSAGE(al.find("ext.reg why=no_memory") != std::string::npos && al.find("bLORADEBUG") == std::string::npos,
                             "allocation failure not printed in every build");
    const std::string fr = src_fn_body(src, "static void regBufFree(");
    TEST_ASSERT_TRUE(fr.find("free(regReply)") != std::string::npos && fr.find("regReply = nullptr") != std::string::npos);
    // extRegTick() itself never allocates: nothing to do = no allocation on the main loop pass
    const std::string tick = src_fn_body(src, "void extRegTick()\n{\n  if(!regPeerReady())");
    TEST_ASSERT_TRUE_MESSAGE(tick.find("malloc(") == std::string::npos && tick.find("regBufAlloc(") == std::string::npos,
                             "extRegTick() allocates directly");
    const std::string run = src_fn_body(src, "static bool regRun(int idx)");
    // the buffer is held across the whole build; without it the register counts as not sent
    const char *const order[] = {"if(!regBufAlloc())\n    return false;", "regSinkOn = true;", "commandAction(", "regSinkOn = false;", "regBufFree();", "return regEmitted;"};
    TEST_ASSERT_TRUE_MESSAGE(src_in_order(run, order, 6), "alloc / build / free order of regRun");
    TEST_ASSERT_EQUAL_INT(1, src_count(run, "regBufFree()"));
    // the short answers need no heap
    const char *fns[] = {"static void __attribute__((noinline)) regSendError(const char *what)", "static void __attribute__((noinline)) regSendDone()"};
    for (const char *f : fns)
    {
        const std::string b = src_fn_body(src, f);
        TEST_ASSERT_TRUE_MESSAGE(b.find("char buf[EXT_REG_SHORT_MAX]") != std::string::npos, f);
        TEST_ASSERT_TRUE_MESSAGE(b.find("regReply") == std::string::npos && b.find("regBuf") == std::string::npos, f);
    }
    // and fit their 64-byte stack buffer
    TEST_ASSERT_EQUAL_INT(1, (int)src_count(src, "#define EXT_REG_SHORT_MAX 64\n"));
    char buf[64];
    TEST_ASSERT_GREATER_THAN(0, (int)extRegErrorJson(buf, sizeof(buf), "unavailable"));
    TEST_ASSERT_GREATER_THAN(0, (int)extRegErrorJson(buf, sizeof(buf), "unknown"));
    TEST_ASSERT_GREATER_THAN(0, (int)extRegDoneJson(buf, sizeof(buf)));
}

static void test_wiring_reg_sink_frame_survives_no_buffer(void)
{
    const std::string src = read_repo_file("src/extudp_functions.cpp");
    const std::string b = src_fn_body(src, "void extRegSinkFrame(const uint8_t *json, uint16_t len)\n{\n  if(");
    const size_t g = b.find("!regReply");
    const size_t f = b.find("extRegFilter(");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos && f != std::string::npos && g < f, "no NULL guard before the filter");
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_lookup_names);
    RUN_TEST(test_lookup_unknown);
    RUN_TEST(test_sn2_frame_and_all_run_include_it);
    RUN_TEST(test_table_commands_are_console_commands);
    RUN_TEST(test_frame_typ);
    RUN_TEST(test_key_is_secret);
    RUN_TEST(test_i_bpin_removed_at_end);
    RUN_TEST(test_sn1_wspwd_removed_in_middle);
    RUN_TEST(test_secret_at_start);
    RUN_TEST(test_secret_only_member);
    RUN_TEST(test_two_secrets_adjacent);
    RUN_TEST(test_values_with_quotes_and_braces);
    RUN_TEST(test_nested_secret_keys);
    RUN_TEST(test_escaped_key_cannot_hide);
    RUN_TEST(test_overlong_key_removed);
    RUN_TEST(test_whitespace_input);
    RUN_TEST(test_with_type_prefix);
    RUN_TEST(test_fail_closed);
    RUN_TEST(test_max_payload_fits_reply);
    RUN_TEST(test_all_emitted_keys_audit);
    RUN_TEST(test_run_all_steps_and_done);
    RUN_TEST(test_reset_drops_a_paused_all_run);
    RUN_TEST(test_paused_run_stalls_after_24_8_days_unless_reset);
    RUN_TEST(test_wiring_reset_extudp_clears_the_register_state);
    RUN_TEST(test_wiring_reg_out_log_is_debug_only);
    RUN_TEST(test_wiring_get_extern_udp_consumes_the_peer_refresh_flag);
    RUN_TEST(test_wiring_extudpip_refreshes_the_peer_only_after_storing);
    RUN_TEST(test_wiring_start_extern_udp_has_the_empty_field_gate);
    RUN_TEST(test_wiring_start_extern_udp_checks_the_literal_ip_parse);
    RUN_TEST(test_wiring_no_wifi_log_is_rate_limited);
    RUN_TEST(test_wiring_web_mcpout_checks_the_port_before_the_command);
    RUN_TEST(test_wiring_ble_header_repaint_goes_through_the_loop);
    RUN_TEST(test_wiring_ble_drop_and_pause_never_deinits_with_a_link);
    RUN_TEST(test_wiring_ble_off_stops_the_stack_and_on_resumes);
    RUN_TEST(test_wiring_audio_i2s_is_lazy_and_idle_uninstalled);
    RUN_TEST(test_wiring_ble_resume_honours_user_off);
    RUN_TEST(test_wiring_boot_skips_the_ble_stack_when_user_off);
    RUN_TEST(test_wiring_ble_stop_paths_ask_the_ble_link_only);
    RUN_TEST(test_wiring_ble_off_setter_never_blocks_near_the_watchdog);
    RUN_TEST(test_wiring_ble_on_during_a_job_is_not_lost_and_off_is_finished_by_the_loop);
    RUN_TEST(test_wiring_review2_rings_i2s_retry);
    RUN_TEST(test_error_and_done_json);
    RUN_TEST(test_wiring_reg_reply_is_not_static_storage);
    RUN_TEST(test_wiring_reg_reply_alloc_free_paths);
    RUN_TEST(test_wiring_reg_sink_frame_survives_no_buffer);
    RUN_TEST(test_limiter);
    return UNITY_END();
}
