// mcHexVal (src/hex_digit.h): the one hex-digit decoder, all 256 char values against a fixed table.
//
//   pio test -e native_hex_digit   (host only)

#include <unity.h>

#include <stdio.h>

#include <hex_digit.h>

void setUp(void) {}
void tearDown(void) {}

// The 22 hex digits and their values; every other char value is "not a digit" (-1).
static const struct { char c; int v; } DIGITS[] = {
    {'0', 0},  {'1', 1},  {'2', 2},  {'3', 3},  {'4', 4},  {'5', 5},  {'6', 6},  {'7', 7},  {'8', 8},  {'9', 9},
    {'a', 10}, {'b', 11}, {'c', 12}, {'d', 13}, {'e', 14}, {'f', 15},
    {'A', 10}, {'B', 11}, {'C', 12}, {'D', 13}, {'E', 14}, {'F', 15},
};

static void test_all_256_values_against_table(void)
{
    int want[256];
    for (int i = 0; i < 256; i++)
        want[i] = -1;
    for (const auto &d : DIGITS)
        want[(unsigned char)d.c] = d.v;
    for (int i = 0; i < 256; i++)
    {
        char msg[32];
        snprintf(msg, sizeof(msg), "char value %d", i);
        TEST_ASSERT_EQUAL_INT_MESSAGE(want[i], mcHexVal((char)i), msg);
    }
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_all_256_values_against_table);
    return UNITY_END();
}
