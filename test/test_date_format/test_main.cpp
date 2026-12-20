// IMAGE-SLIM-01 item 3: src/date_format.h against strftime() in the C locale, over many dates
// (every month, every weekday, leap days, century edges, all hours/minutes/seconds extremes).
//
//   pio test -e native_date_format

#include <unity.h>

#include <stdint.h>
#include <string.h>
#include <time.h>

#include <date_format.h>

static void checkOne(time_t t)
{
    struct tm tmv;
    gmtime_r(&t, &tmv);
    char a[32], b[32];

    strftime(a, sizeof(a), "%Y.%m.%d %H:%M:%S", &tmv);
    fmtDateTime(b, sizeof(b), &tmv, '.');
    TEST_ASSERT_EQUAL_STRING(a, b);

    strftime(a, sizeof(a), "%Y-%m-%d %H:%M:%S", &tmv);
    fmtDateTime(b, sizeof(b), &tmv, '-');
    TEST_ASSERT_EQUAL_STRING(a, b);

    strftime(a, sizeof(a), "%e. %b. %Y", &tmv);
    fmtDateShort(b, sizeof(b), &tmv);
    TEST_ASSERT_EQUAL_STRING(a, b);
}

void test_every_day_2000_2040(void)
{
    // every day at 00:00:00 and 23:59:59, covers all 12 months, all 7 weekdays, leap years 2000/2024/2040
    for(time_t t = 946684800; t < 2240611200; t += 86400)
    {
        checkOne(t);
        checkOne(t + 86399);
    }
}

void test_time_of_day_spread(void)
{
    for(uint32_t s = 0; s < 86400; s += 37)
        checkOne((time_t)1700000000 + s);
    for(uint32_t i = 0; i < 20000; i++)
        checkOne((time_t)((uint64_t)i * 214007 % 4102444800ULL));   // 1970..2100
}

void test_month_names_and_short_days(void)
{
    static const char *const want[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for(int m = 0; m < 12; m++)
    {
        struct tm tmv;
        memset(&tmv, 0, sizeof(tmv));
        tmv.tm_year = 126;
        tmv.tm_mon = m;
        tmv.tm_mday = 5;
        char b[32];
        fmtDateShort(b, sizeof(b), &tmv);
        TEST_ASSERT_EQUAL_STRING_LEN(" 5. ", b, 4);
        TEST_ASSERT_EQUAL_STRING_LEN(want[m], b + 4, 3);
        TEST_ASSERT_EQUAL_STRING(". 2026", b + 7);
    }
}

void setUp(void) {}
void tearDown(void) {}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_day_2000_2040);
    RUN_TEST(test_time_of_day_spread);
    RUN_TEST(test_month_names_and_short_days);
    return UNITY_END();
}
