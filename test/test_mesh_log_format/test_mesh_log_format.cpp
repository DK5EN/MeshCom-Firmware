// LOG-FORMAT-01: the formatter of the structured log (src/mesh_log_format.h),
// the line writers (src/mesh_log_out.h) and the sys.clock rule (src/clock_log.h).
// Hostile text, the 600 byte limit, escapes at the cut, uptime and number wrap,
// cut and stalled outputs.
#include <unity.h>

#include <string>

#include "clock_log.h"
#include "mesh_log_format.h"
#include "mesh_log_out.h"
#include "repo_file.h"

void setUp(void) {}
void tearDown(void) {}

static std::string line(uint64_t up_ms, uint16_t number, const char *fmt, ...)
{
    char buf[MLOG_LINE_MAX + 8];
    memset(buf, '#', sizeof(buf));
    va_list ap;
    va_start(ap, fmt);
    const size_t n = mlogFormatLine(buf, MLOG_LINE_MAX, up_ms, number, 'I', fmt, ap);
    va_end(ap);
    TEST_ASSERT_TRUE(n <= MLOG_LINE_MAX);
    for(size_t i = MLOG_LINE_MAX; i < sizeof(buf); i++)
        TEST_ASSERT_EQUAL_CHAR('#', buf[i]);    // nothing behind the buffer
    return std::string(buf, n);
}

// the line without head and '\n'
#define BODY(...) body(line(0, 0, __VA_ARGS__))
static std::string body(const std::string &l)
{
    const std::string head = "~1 0.000 0 I ";
    TEST_ASSERT_EQUAL_STRING(head.c_str(), l.substr(0, head.size()).c_str());
    TEST_ASSERT_EQUAL_CHAR('\n', l.back());
    TEST_ASSERT_EQUAL_size_t(l.size() - 1, l.find('\n'));   // exactly one line end
    return l.substr(head.size(), l.size() - head.size() - 1);
}

static void check(const char *want, const std::string &got)
{
    TEST_ASSERT_EQUAL_STRING(want, got.c_str());
}

void test_head_and_numbers(void)
{
    check("~1 3812.407 5121 I rx.drop why=crc rssi=-118 snr=-9\n",
          line(3812407, 5121, "rx.drop why=crc rssi=%d snr=%d", -118, -9));
    check("a.b x=0000ABCD y=05 z=4294967295 m=-2147483648 c=A p=100%",
          BODY("a.b x=%08lX y=%02x z=%u m=%ld c=%c p=100%%", 0xABCDul, 5, 4294967295u,
               (long)(-2147483647L - 1), 'A'));
    check("a.b s=ab v=-12.35 w=0.5 n=3", BODY("a.b s=%.2s v=%.2f w=%.1f n=%.0f", "abcd", -12.345678, 0.5, 2.7));
    check("a.b x=1 y=2", BODY("a.b x=%llu y=%zu", 1ull, (size_t)2));
}

void test_unquoted_text_cannot_add_a_value_or_a_line(void)
{
    check("a.b src=x_y=1__~1_9 next=1", BODY("a.b src=%s next=1", "x y=1\r\n~1 9"));
    check("a.b src=_hi\"", BODY("a.b src=%s", "\"hi\""));
    check("a.b src=_ x=_ t=_", BODY("a.b src=%s x=%s t=%c", "\xc2\x85", "\xe2\x80\xa8", ' '));
    check("a.b src=", BODY("a.b src=%s", ""));
    check("a.b c=_ d=_ e=_", BODY("a.b c=%c d=%c e=%c", '\n', 0, 0x85));
    check("a.b list=Ä,\\b", BODY("a.b list=%s,%s", "Ä", "\\b"));
}

void test_quoted_text_is_escaped(void)
{
    check("a.b text=\"say \\\"hi\\\" \\\\ tab\\x09done\\x0d\\x0a~1 2 3\"",
          BODY("a.b text=\"%s\"", "say \"hi\" \\ tab\tdone\r\n~1 2 3"));
    check("a.b text=\"\\xc2\\x85\\xe2\\x80\\xa8\\xe2\\x80\\xa9\\x7f Ä€\"",
          BODY("a.b text=\"%s\"", "\xc2\x85\xe2\x80\xa8\xe2\x80\xa9\x7f Ä€"));
    check("a.b text=\"a=\"", BODY("a.b text=\"%s\"", "a="));
    check("a.b text=\"\"", BODY("a.b text=\"%s\"", ""));
    check("a.b text=\"ab\"", BODY("a.b text=\"%.*s\"", 2, "abcd"));
}

void test_remote_switch_text_is_masked(void)
{
    check("a.b text=\"{MCP}***\"", BODY("a.b text=\"%s\"", "{MCP}secret pw 1"));
    check("a.b text=\"DK5EN>x:{MCP}***\"", BODY("a.b text=\"%s\"", "DK5EN>x:{MCP}secret"));
}

void test_remote_switch_marker_of_any_case_is_masked(void)
{
    check("a.b text=\"{MCP}***\"", BODY("a.b text=\"%s\"", "{mcp}secret pw 1"));
    check("a.b text=\"x {MCP}***\"", BODY("a.b text=\"%s\"", "x {McP}secret"));
    check("a.b x={MCP}***", BODY("a.b x=%s", "{mcp}secret"));
    check("a.b text=\"{mc} {mcx}\"", BODY("a.b text=\"%s\"", "{mc} {mcx}"));
}

void test_short_and_char_conversions_are_cut_to_their_width(void)
{
    const char c = (char)0xC3;      // negative where char is signed
    check("a.b x=C3 y=c3", BODY("a.b x=%02hhX y=%hhx", (signed char)c, (signed char)c));
    check("a.b x=FFC3 y=-61 z=195", BODY("a.b x=%04hX y=%hhd z=%hhu", (short)-61, (signed char)c, (signed char)c));
}

// An output that takes at most `room` bytes per call, as HWCDC with timeout 0.
struct PartialOut
{
    std::string got;
    size_t room;
};

static void put(PartialOut &o, bool &mid, const char *text, bool line)
{
    const auto write = [&o](const uint8_t *p, size_t n) {
        const size_t take = n < o.room ? n : o.room;
        o.got.append((const char *)p, take);
        o.room -= take;
        return take;
    };
    const uint8_t *b = (const uint8_t *)text;
    if(line)
        mlogWriteLine(mid, write, b, strlen(text));
    else
        mlogNoteSent(mid, b, write(b, strlen(text)));
}

void test_a_line_after_a_cut_one_starts_at_a_line_start(void)
{
    PartialOut o{"", 4};
    bool mid = false;
    put(o, mid, "~1 first\n", true);       // cut behind "~1 f"
    o.room = 0;
    put(o, mid, "~1 lost\n", true);        // stalled: lost whole, the tear stays
    o.room = 100;
    put(o, mid, "~1 third\n", true);
    put(o, mid, "~1 fourth\n", true);      // no empty line between good ones
    TEST_ASSERT_EQUAL_STRING("~1 f\n~1 third\n~1 fourth\n", o.got.c_str());
    put(o, mid, "half a printf", false);   // other output counts too
    put(o, mid, "~1 fifth\n", true);
    TEST_ASSERT_EQUAL_STRING("~1 f\n~1 third\n~1 fourth\nhalf a printf\n~1 fifth\n", o.got.c_str());
}

// nRF52 USB CDC with a FIFO of 16 bytes and a clock that moves only while waiting.
struct FakeCdc
{
    std::string got;
    size_t free = 16;
    uint32_t now = 0;
    uint32_t waits = 0;
    bool connected() { return true; }
    size_t room() { return free; }
    void write(const uint8_t *p, size_t n)
    {
        const size_t take = n < free ? n : free;
        got.append((const char *)p, take);
        free -= take;
    }
    uint32_t ms() { return now; }
    void pause() { now++; waits++; }
};

static size_t cdcLine(MlogCdc &s, FakeCdc &port, const char *text)
{
    return mlogWriteCdc(s, port, (const uint8_t *)text, strlen(text), true, 16);
}

void test_a_stalled_cdc_costs_the_wait_once(void)
{
    MlogCdc s{};
    FakeCdc port;
    port.free = 0;
    TEST_ASSERT_EQUAL_size_t(9, cdcLine(s, port, "~1 first\n"));
    TEST_ASSERT_TRUE(port.waits >= 20 && port.waits <= 22);
    const uint32_t after_first = port.waits;
    for(int i = 0; i < 50; i++)
        TEST_ASSERT_EQUAL_size_t(9, cdcLine(s, port, "~1 again\n"));
    TEST_ASSERT_EQUAL_UINT32(after_first, port.waits);
    port.free = 16;                         // the host reads again
    TEST_ASSERT_EQUAL_size_t(0, cdcLine(s, port, "~1 back\n"));
    TEST_ASSERT_EQUAL_STRING("~1 back\n", port.got.c_str());
    port.free = 0;                          // and the next stall waits again
    cdcLine(s, port, "~1 x\n");
    TEST_ASSERT_TRUE(port.waits > after_first);
}

void test_a_line_after_a_torn_cdc_line_starts_at_a_line_start(void)
{
    MlogCdc s{};
    FakeCdc port;
    TEST_ASSERT_EQUAL_size_t(14, cdcLine(s, port, "0123456789abcdefLONG-LINE-TAIL"));
    port.free = 16;
    cdcLine(s, port, "~1 next\n");
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef\n~1 next\n", port.got.c_str());
}

void test_the_platform_writers_use_these(void)
{
    const std::string log = repo_slurp("src/mesh_log.cpp");
    TEST_ASSERT_TRUE(log.find("mlogWriteCdc(state, port,") != std::string::npos);
    // seen on a RAK4631: "--onewire gp~1 30.005 ..." -- typed text and answers leave a line open as well
    const size_t open = log.find("if(g_consoleLineOpen)");
    TEST_ASSERT_TRUE(open != std::string::npos && log.find("state.torn = true;", open) < log.find("mlogWriteCdc(state, port,"));
    const std::string answers = repo_slurp("src/printfdeb_functions.cpp");
    for (size_t at = answers.find("Serial.print("); at != std::string::npos; at = answers.find("Serial.print(", at + 1))
        if (answers.compare(answers.rfind('\n', at) + 1, 4, "    ") == 0)
            TEST_ASSERT_TRUE(answers.find("noteText(", at) < answers.find("return len;", at));
    TEST_ASSERT_TRUE(log.find("netConsoleWriteLine(") != std::string::npos);
    // the drop counter is declared where it lives, not a second time here
    TEST_ASSERT_TRUE(log.find("extern volatile unsigned long g_cdcTxDropped") == std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/printfdeb_functions.h").find("extern volatile unsigned long g_cdcTxDropped;") !=
                     std::string::npos);
    const std::string con = repo_slurp("src/net_console.cpp");
    TEST_ASSERT_TRUE(con.find("mlogWriteLine(s_hwMid, out,") != std::string::npos);
    TEST_ASSERT_TRUE(con.find("mlogWriteLine(s_conMid, raw_write_all,") != std::string::npos);
    TEST_ASSERT_TRUE(con.find("mlogNoteSent(s_conMid, buf, off)") != std::string::npos);
}

void test_sys_clock_is_due_at_boot_on_a_change_and_hourly(void)
{
    ClockLog s{};
    TEST_ASSERT_FALSE(clockLogDue(s, false, 100));           // time not known yet
    TEST_ASSERT_TRUE(clockLogDue(s, true, 200));             // boot
    TEST_ASSERT_FALSE(clockLogDue(s, true, 300));
    TEST_ASSERT_FALSE(clockLogDue(s, true, 200 + 3599999u));
    TEST_ASSERT_TRUE(clockLogDue(s, true, 200 + 3600000u));  // hourly
    // 10 s after the last tick: the running clock is at 1010
    clockLogNoteSet(s, 1000, 1010, 5000, 15000);
    clockLogNoteSet(s, 1000, 1011, 5000, 15000);             // one second off
    clockLogNoteSet(s, 1000, 1009, 5000, 15000);
    TEST_ASSERT_FALSE(clockLogDue(s, true, 3700000u));
    clockLogNoteSet(s, 1000, 1012, 5000, 15000);             // two seconds: a change
    TEST_ASSERT_TRUE(clockLogDue(s, true, 3700001u));
    TEST_ASSERT_FALSE(clockLogDue(s, true, 3700002u));
    clockLogNoteSet(s, 1000, 900, 5000, 15000);              // backwards
    TEST_ASSERT_TRUE(clockLogDue(s, true, 3700003u));
    clockLogNoteSet(s, 0, 1700000000, 0, 15000);             // first set
    TEST_ASSERT_TRUE(clockLogDue(s, true, 3700004u));
    // across the millis() wrap
    clockLogNoteSet(s, 1000, 1002, 0xFFFFFF00u, 1700u);
    TEST_ASSERT_FALSE(clockLogDue(s, true, 3700005u));
}

void test_sys_clock_source_word_and_sites(void)
{
    char w[10];
    clockLogSourceWord(w, sizeof(w), "{CET}");
    TEST_ASSERT_EQUAL_STRING("cet", w);
    clockLogSourceWord(w, sizeof(w), "PHONE");
    TEST_ASSERT_EQUAL_STRING("phone", w);
    const std::string clk = repo_slurp("src/clock.cpp");
    TEST_ASSERT_TRUE(clk.find("clockLogNoteSet(g_clockLog, (int64_t)tsClock_m, (int64_t)tsNow,") != std::string::npos);
    TEST_ASSERT_TRUE(clk.find("mlogSysClock(MyClock.Year()") != std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/esp32/esp32_main.cpp").find("clockLogPoll();") != std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/nrf52/nrf52_main.cpp").find("clockLogPoll();") != std::string::npos);
}

// every length around the limit, with each kind of unit at the cut
void test_long_quoted_text_is_cut_between_units(void)
{
    const char *units[] = {"x", "\"", "\\", "\n", "\xc3\x84", "\xe2\x82\xac", "\xf0\x9f\x98\x80", "\xc2\x85", "\xe2\x80\xa8"};
    const char *shown[] = {"x", "\\\"", "\\\\", "\\x0a", "\xc3\x84", "\xe2\x82\xac", "\xf0\x9f\x98\x80",
                           "\\xc2\\x85", "\\xe2\\x80\\xa8"};
    const std::string head = "~1 0.000 0 I a.b text=\"";
    for(int u = 0; u < 9; u++)
    {
        for(int pad = 540; pad < 600; pad++)
        {
            std::string in(pad, 'p'), want = head + std::string(pad, 'p');
            for(int i = 0; i < 40; i++)
                in += units[u];
            const std::string got = line(0, 0, "a.b text=\"%s\"", in.c_str());
            TEST_ASSERT_TRUE(got.size() <= MLOG_LINE_MAX);
            TEST_ASSERT_EQUAL_STRING("\"\n", got.substr(got.size() - 2).c_str());
            std::string full = std::string(pad, 'p');
            for(int i = 0; i < 40; i++)
                full += shown[u];
            const std::string value = got.substr(head.size(), got.size() - head.size() - 2);
            if(value == full)
                continue;
            TEST_ASSERT_EQUAL_STRING("...", value.substr(value.size() - 3).c_str());
            // the kept part is whole units only
            const std::string kept = value.substr(0, value.size() - 3);
            std::string rebuilt = std::string(pad, 'p').substr(0, kept.size());
            while(rebuilt.size() < kept.size())
                rebuilt += shown[u];
            TEST_ASSERT_EQUAL_STRING(kept.c_str(), rebuilt.c_str());
            TEST_ASSERT_TRUE(got.size() + strlen(shown[u]) > MLOG_LINE_MAX - 3);   // not cut early
        }
    }
}

void test_exact_fit_is_not_shortened(void)
{
    const size_t room = MLOG_LINE_MAX - strlen("~1 0.000 0 I a.b text=\"\"\n");
    const std::string fits(room, 'f'), over(room + 1, 'f');
    std::string got = line(0, 0, "a.b text=\"%s\"", fits.c_str());
    TEST_ASSERT_EQUAL_size_t(MLOG_LINE_MAX, got.size());
    TEST_ASSERT_TRUE(got.find("...") == std::string::npos);
    got = line(0, 0, "a.b text=\"%s\"", over.c_str());
    TEST_ASSERT_EQUAL_size_t(MLOG_LINE_MAX, got.size());
    TEST_ASSERT_EQUAL_STRING("...\"\n", got.substr(got.size() - 5).c_str());
}

void test_unquoted_value_that_does_not_fit_is_dropped_whole(void)
{
    const std::string path(700, 'P');
    check("a.b n=1", BODY("a.b n=%d path=%s m=2", 1, path.c_str()));
    // no room left for a quoted value: it is left out, not opened
    for(int pad = 560; pad < 600; pad++)
    {
        const std::string p(pad, 'P');
        const std::string got = line(0, 0, "a.b path=%s text=\"%s\"", p.c_str(), "tail tail tail tail tail");
        const size_t q = got.find('"');
        TEST_ASSERT_TRUE(q == std::string::npos || got.substr(got.size() - 2) == "\"\n");
        TEST_ASSERT_EQUAL_CHAR('\n', got.back());
    }
}

void test_uptime_is_continuous_across_the_32_bit_wraps(void)
{
    // nRF52: millis() is derived from a 32 bit tick count at 1024 Hz
    const uint64_t before = mlogTicksToMs(0, 0xFFFFFFFFu, 1024);
    const uint64_t after = mlogTicksToMs(1, 0, 1024);
    TEST_ASSERT_TRUE(after >= before && after - before <= 1);
    TEST_ASSERT_TRUE(after == 4194304000ULL);
    TEST_ASSERT_TRUE(mlogTicksToMs(2, 0, 1024) == 8388608000ULL);
    check("~1 4294967.296 1 I a.b\n", line(4294967296ULL, 1, "a.b"));
    check("~1 8589934.592 1 I a.b\n", line(8589934592ULL, 1, "a.b"));
    check("~1 0.005 1 I a.b\n", line(5, 1, "a.b"));
}

void test_number_wraps_at_16_bit(void)
{
    uint32_t counter = 65535;
    check("~1 0.000 65535 I a.b\n", line(0, (uint16_t)counter++, "a.b"));
    check("~1 0.000 0 I a.b\n", line(0, (uint16_t)counter, "a.b"));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_head_and_numbers);
    RUN_TEST(test_unquoted_text_cannot_add_a_value_or_a_line);
    RUN_TEST(test_quoted_text_is_escaped);
    RUN_TEST(test_remote_switch_text_is_masked);
    RUN_TEST(test_remote_switch_marker_of_any_case_is_masked);
    RUN_TEST(test_short_and_char_conversions_are_cut_to_their_width);
    RUN_TEST(test_a_line_after_a_cut_one_starts_at_a_line_start);
    RUN_TEST(test_a_stalled_cdc_costs_the_wait_once);
    RUN_TEST(test_a_line_after_a_torn_cdc_line_starts_at_a_line_start);
    RUN_TEST(test_the_platform_writers_use_these);
    RUN_TEST(test_sys_clock_is_due_at_boot_on_a_change_and_hourly);
    RUN_TEST(test_sys_clock_source_word_and_sites);
    RUN_TEST(test_long_quoted_text_is_cut_between_units);
    RUN_TEST(test_exact_fit_is_not_shortened);
    RUN_TEST(test_unquoted_value_that_does_not_fit_is_dropped_whole);
    RUN_TEST(test_uptime_is_continuous_across_the_32_bit_wraps);
    RUN_TEST(test_number_wraps_at_16_bit);
    return UNITY_END();
}
