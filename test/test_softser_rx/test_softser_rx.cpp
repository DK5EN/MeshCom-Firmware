// LIVE-HAZ-01 W1 (LIVE-07): bounded soft-serial line buffer, src/softser_rx.h.
#include <unity.h>
#include <string.h>
#include <stdio.h>
#include "softser_rx.h"

void setUp(void) {}
void tearDown(void) {}

static void test_printable_flood_is_bounded(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < 10240; i++)
        softserRxPush(&r, 'A');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 1, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(10240 - (SOFTSER_RX_CAP - 1), r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
    TEST_ASSERT_EQUAL_UINT32(r.len, (uint32_t)strlen(r.buf));
    TEST_ASSERT_FALSE(r.done);
}

static void test_nonprintable_rendering_matches_legacy(void)
{
    // legacy: (c < 0x20 || c > 0x7f) && c != 0x0d && c != 0x0a -> "<0x%02x>"
    SoftserRx r;
    softserRxReset(&r);
    softserRxPush(&r, 0x01);
    softserRxPush(&r, 0xff);
    softserRxPush(&r, 0x80);
    softserRxPush(&r, 0x0d);
    softserRxPush(&r, 0x0a);
    softserRxPush(&r, 0x7f);
    softserRxPush(&r, 'x');
    TEST_ASSERT_EQUAL_STRING("<0x01><0xff><0x80>\r\n\x7f" "x", r.buf);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);

    // exhaustive against the legacy formula
    for (int b = 1; b < 256; b++) {
        softserRxReset(&r);
        softserRxPush(&r, (uint8_t)b);
        char exp[8] = {0};
        if ((b < 0x20 || b > 0x7f) && b != 0x0d && b != 0x0a)
            snprintf(exp, sizeof(exp), "<0x%02x>", b);
        else {
            exp[0] = (char)b;
        }
        TEST_ASSERT_EQUAL_STRING(exp, r.buf);
    }
}

static void test_rendering_never_split(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < SOFTSER_RX_CAP - 3; i++)
        softserRxPush(&r, 'A');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 3, (uint32_t)r.len);
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 3, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(1, r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
    // a printable byte still fits afterwards
    softserRxPush(&r, 'B');
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 2, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(1, r.dropped);
}

static void test_rendering_exact_fit(void)
{
    SoftserRx r;
    softserRxReset(&r);
    for (int i = 0; i < SOFTSER_RX_CAP - 1 - 6; i++)
        softserRxPush(&r, 'A');
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_UINT32(SOFTSER_RX_CAP - 1, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[r.len]);
}

static void test_nul_ends_line(void)
{
    SoftserRx r;
    softserRxReset(&r);
    softserRxPush(&r, 'h');
    softserRxPush(&r, 'i');
    softserRxPush(&r, 0x00);
    TEST_ASSERT_TRUE(r.done);
    softserRxPush(&r, 'x');
    softserRxPush(&r, 0x01);
    TEST_ASSERT_EQUAL_STRING("hi", r.buf);
    TEST_ASSERT_EQUAL_UINT32(2, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
}

static void test_reset_clears(void)
{
    SoftserRx r;
    memset(&r, 0xAA, sizeof(r));
    softserRxReset(&r);
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)r.len);
    TEST_ASSERT_EQUAL_UINT32(0, r.dropped);
    TEST_ASSERT_FALSE(r.done);
    TEST_ASSERT_EQUAL_CHAR(0, r.buf[0]);
    softserRxPush(&r, 'a');
    softserRxPush(&r, 0);
    softserRxReset(&r);
    TEST_ASSERT_FALSE(r.done);
    TEST_ASSERT_EQUAL_STRING("", r.buf);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_printable_flood_is_bounded);
    RUN_TEST(test_nonprintable_rendering_matches_legacy);
    RUN_TEST(test_rendering_never_split);
    RUN_TEST(test_rendering_exact_fit);
    RUN_TEST(test_nul_ends_line);
    RUN_TEST(test_reset_clears);
    return UNITY_END();
}
