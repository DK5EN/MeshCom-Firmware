// LIVE-HAZ-01 W7: review fixes. Source pins on the handler text plus one behaviour case (byte_fifo hint).
//   pio test -e native_live_haz_w7
#include <unity.h>

#include <string>
#include <regex>

#include "../../src/byte_fifo.cpp"   // behaviour case F5; no lock hook, locks are no-ops
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

// Text of src between the first occurrence of `from` and the next `to` after it (bounded window).
static std::string window(const std::string &s, const char *from, const char *to)
{
    size_t a = s.find(from);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, from);
    size_t b = s.find(to, a + 1);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, to);
    return s.substr(a, b - a);
}

static bool has(const std::string &w, const char *needle) { return w.find(needle) != std::string::npos; }

static void test_f1_utcoff_range(void)
{
    const std::string c = repo_slurp("src/command_functions.cpp");
    const std::string w = window(c, "commandCheck(msg_text+2, (char*)\"utcoff\")", "commandCheck(msg_text+2, (char*)\"settz\")");
    TEST_ASSERT_TRUE(has(w, "isfinite(fUtcoff)"));
    TEST_ASSERT_TRUE(has(w, "fUtcoff >= -12.0f && fUtcoff <= 14.0f"));
    TEST_ASSERT_FALSE(has(w, "&meshcom_settings.node_utcoff) == 1"));   // no direct parse into the setting
    TEST_ASSERT_FALSE(has(c, "+/-99.9"));

    const std::string t = repo_slurp("src/tinyxml_functions.cpp");
    const std::string tw = window(t, "float offset = hourPart.toFloat()", "return true;");
    TEST_ASSERT_TRUE(has(tw, "offset >= -12.0f && offset <= 14.0f"));
    TEST_ASSERT_TRUE(has(tw, "minPart.toInt() < 60"));
}

// every setRTCNow( in the window is preceded by the gate (gate text appears before the first call)
static void rtc_gated(const std::string &w, const char *exit_stmt)
{
    size_t pos = 0, n = 0;
    while ((pos = w.find("setRTCNow(", pos)) != std::string::npos)
    {
        n++;
        const std::string before = w.substr(0, pos);
        TEST_ASSERT_TRUE(has(before, "mcClockYearValid(Year"));
        TEST_ASSERT_TRUE(has(before, "mcDtValid(Year, Month, Day, Hour, Minute, Second"));
        pos++;
    }
    TEST_ASSERT_EQUAL_INT(1, (int)n);
    TEST_ASSERT_TRUE(has(w, "mcClockYearValid(Year, mcBuildYear(__DATE__)) && mcDtValid("));   // non-RTC branch
    // the reject block (both conditions negated) must leave the handler right before the RTC write
    const std::regex gate_exits(
        "if\\s*\\(\\s*!mcClockYearValid\\(Year, mcBuildYear\\(__DATE__\\)\\)\\s*\\|\\|\\s*!mcDtValid\\([^)]*\\)\\s*\\)\\s*"
        "\\{[^}]*\\b" + std::string(exit_stmt) + "\\s*;[^}]*\\}\\s*setRTCNow\\(");
    TEST_ASSERT_TRUE_MESSAGE(std::regex_search(w, gate_exits), exit_stmt);
}

static void test_f2_settime_gate(void)
{
    rtc_gated(window(repo_slurp("src/command_functions.cpp"), "commandCheck(msg_text+2, (char*)\"settime\")", "commandCheck(msg_text+2, (char*)\"maxv\")"), "return");
    rtc_gated(window(repo_slurp("src/phone_commands.cpp"), "case PFC_TIME:", "MyClock.CheckEvent();"), "break");
}

static void test_f3_web_send_restores_flag(void)
{
    const std::string w = window(repo_slurp("src/web_functions/web_functions.cpp"), "const bool prevMsgFromPhone = hasMsgFromPhone;", "bp_result_text = \"sendmessage ok\"");
    TEST_ASSERT_TRUE(has(w, "int bp_rc = sendMessage(message_text, iml);"));
    TEST_ASSERT_TRUE(has(w, "hasMsgFromPhone = prevMsgFromPhone;"));
    TEST_ASSERT_FALSE(has(w, "hasMsgFromPhone = false;"));
}

static void test_f4_held_dropped_log(void)
{
    const char *files[2] = {"src/esp32/applink_esp32.cpp", "src/nrf52/applink_nrf52.cpp"};
    for (int i = 0; i < 2; i++)
    {
        const std::string s = repo_slurp(files[i]);
        TEST_ASSERT_TRUE_MESSAGE(has(s, "Serial.printf(\"[APPLINK];rx_held_dropped;bytes=%u\\n\", (unsigned)s_rxLeft);"), files[i]);
    }
}

static void test_f5_hint_cleared_pins(void)
{
    const std::string s = repo_slurp("src/byte_fifo.cpp");
    const char *fn[3] = {"void bf_reset(", "uint8_t *bf_detach(", "void bf_attach("};
    const char *end[3] = {"int bf_push2(", "void bf_attach(", "bool bf_attach_all("};
    for (int i = 0; i < 3; i++)
        TEST_ASSERT_TRUE_MESSAGE(has(window(s, fn[i], end[i]), "f->hint_seq = 0;"), fn[i]);
}

static void test_f5_hint_cleared_behaviour(void)
{
    static uint8_t store[64], store2[64];
    byte_fifo_t f = BYTE_FIFO_INIT(store);
    uint8_t a[3] = {1, 2, 3}, out[8];
    bf_push(&f, a, 3);
    bf_push(&f, a, 3);
    TEST_ASSERT_TRUE(bf_read_seq(&f, 1, out, sizeof(out)) > 0);
    TEST_ASSERT_TRUE(f.hint_seq != 0);
    bf_reset(&f);
    TEST_ASSERT_EQUAL_UINT32(0, f.hint_seq);
    const uint32_t sq = bf_seq_next(&f);
    bf_push(&f, a, 3);
    bf_push(&f, a, 3);
    bf_read_seq(&f, sq, out, sizeof(out));
    TEST_ASSERT_TRUE(f.hint_seq != 0);
    uint8_t *old = bf_detach(&f);
    TEST_ASSERT_EQUAL_UINT32(0, f.hint_seq);
    (void)old;
    bf_attach(&f, store2, sizeof(store2));
    const uint32_t sq2 = bf_seq_next(&f);
    bf_push(&f, a, 3);
    bf_push(&f, a, 3);
    bf_read_seq(&f, sq2, out, sizeof(out));
    TEST_ASSERT_TRUE(f.hint_seq != 0);
    bf_attach(&f, store2, sizeof(store2));
    TEST_ASSERT_EQUAL_UINT32(0, f.hint_seq);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_f1_utcoff_range);
    RUN_TEST(test_f2_settime_gate);
    RUN_TEST(test_f3_web_send_restores_flag);
    RUN_TEST(test_f4_held_dropped_log);
    RUN_TEST(test_f5_hint_cleared_pins);
    RUN_TEST(test_f5_hint_cleared_behaviour);
    return UNITY_END();
}
