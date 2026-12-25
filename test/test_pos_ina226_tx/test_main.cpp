// EXTUDP-STATUS-01 W1-B: posTagSet() truth table (src/pos_ina226_tx.h).
#include <unity.h>
#include <stdio.h>
#include "pos_ina226_tx.h"

void setUp() {}
void tearDown() {}

struct Row { bool parm, ina, tx; PosTagSet want; };

void test_truth_table_all_eight_rows()
{
    static const Row rows[8] = {
        {false, false, false, POS_TAGS_WEATHER},
        {false, false, true,  POS_TAGS_WEATHER},
        {false, true,  false, POS_TAGS_WEATHER},   // the new "tx off" row
        {false, true,  true,  POS_TAGS_INA226},    // today's behaviour
        {true,  false, false, POS_TAGS_NONE},
        {true,  false, true,  POS_TAGS_NONE},
        {true,  true,  false, POS_TAGS_NONE},
        {true,  true,  true,  POS_TAGS_NONE},
    };
    for (int i = 0; i < 8; i++) {
        char msg[32];
        snprintf(msg, sizeof(msg), "row %d", i);
        TEST_ASSERT_EQUAL_INT_MESSAGE(rows[i].want, posTagSet(rows[i].parm, rows[i].ina, rows[i].tx), msg);
    }
}

void test_parm_set_always_wins()
{
    for (int m = 0; m < 4; m++)
        TEST_ASSERT_EQUAL_INT(POS_TAGS_NONE, posTagSet(true, m & 1, m & 2));
}

void test_default_tx_on_keeps_today()
{
    // D1: tx defaults to true; ina226 on -> INA226 tags, off -> weather tags.
    TEST_ASSERT_EQUAL_INT(POS_TAGS_INA226, posTagSet(false, true, true));
    TEST_ASSERT_EQUAL_INT(POS_TAGS_WEATHER, posTagSet(false, false, true));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_truth_table_all_eight_rows);
    RUN_TEST(test_parm_set_always_wins);
    RUN_TEST(test_default_tx_on_keeps_today);
    return UNITY_END();
}
