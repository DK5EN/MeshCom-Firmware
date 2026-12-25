// Native tests for NRF-PRINTF-01: printf() of the nRF52 boards writes exactly the text, however long it is.
//
//   pio test -e native_print_printf

#include <unity.h>

#include <stdarg.h>
#include <string>

#include <nrf52/print_printf.h>
#include "repo_file.h"

struct Sink
{
    std::string s;
    size_t write(const uint8_t *p, size_t n) { s.append((const char *)p, n); return n; }
};

static int s_taken, s_given;
static void *mem(size_t n) { s_taken++; return malloc(n); }
static void memFree(void *p) { s_given++; free(p); }
static void *noMem(size_t) { return nullptr; }

static size_t go(Sink &o, void *(*get)(size_t), const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const size_t n = printfAll(o, fmt, ap, get, memFree);
    va_end(ap);
    return n;
}

void setUp(void) { s_taken = s_given = 0; }
void tearDown(void) {}

static void test_every_length_around_the_buffer(void)
{
    for (size_t len = 0; len <= 1200; len++)
    {
        const std::string t(len, 'x');
        Sink o;
        TEST_ASSERT_EQUAL(len, go(o, mem, "%s", t.c_str()));
        TEST_ASSERT_TRUE(o.s == t);
    }
    TEST_ASSERT_EQUAL(1200 - 255, s_taken);   // only from 256 characters on
    TEST_ASSERT_EQUAL(s_taken, s_given);
}

static void test_arguments_are_right_in_the_second_pass(void)
{
    const std::string t(300, 'a');
    Sink o;
    go(o, mem, "%d|%s|%02X|%s", -7, t.c_str(), 10, "end");
    TEST_ASSERT_TRUE(o.s == "-7|" + t + "|0A|end");
}

static void test_no_memory_cuts_and_says_so(void)
{
    const std::string t(400, 'b');
    Sink o;
    go(o, noMem, "%s", t.c_str());
    TEST_ASSERT_TRUE(o.s == std::string(255, 'b') + "[cut: no memory]");
}

// Without the linker flag the core's own printf() would be back, and nothing else would tell.
static void test_linker_flag_is_in_the_shared_nrf52_section(void)
{
    const std::string ini = repo_slurp("platformio.ini");
    const size_t a = ini.find("[nrf52_base]"), b = ini.find("\n[", a + 1);
    TEST_ASSERT_TRUE(a != std::string::npos && b != std::string::npos);
    TEST_ASSERT_TRUE(ini.substr(a, b - a).find("\n\t-Wl,--wrap=_ZN5Print6printfEPKcz") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_length_around_the_buffer);
    RUN_TEST(test_arguments_are_right_in_the_second_pass);
    RUN_TEST(test_no_memory_cuts_and_says_so);
    RUN_TEST(test_linker_flag_is_in_the_shared_nrf52_section);
    return UNITY_END();
}
