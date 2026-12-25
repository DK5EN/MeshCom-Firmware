// Host suite for the send-state page on the OLED (src/tx_status_page.h).
//
//   pio test -e native_tx_status_page
#include <unity.h>

#include <stdint.h>
#include <string.h>

#include <tx_status_page.h>

static TxStatusPage p;

void setUp(void)
{
    memset(&p, 0, sizeof(p));
    ownMsgStatusReset();
}

void tearDown(void) {}

static TxStatusAction step(uint32_t now, bool off = false, bool busy = false, bool overdrawn = false)
{
    TxStatusInputs in = {now, ownMsgStatusGet(p.id), off, busy, overdrawn};
    return txStatusStep(p, in);
}

static void send(uint32_t id, const char *dst, const char *text, bool dm)
{
    ownMsgStatusRegister(id);
    txStatusNote(p, id, dst, text, dm);
}

static void expect(TxStatusAction a, TxStatusAction got, const char *word)
{
    TEST_ASSERT_EQUAL_INT(a, got);
    TEST_ASSERT_EQUAL_STRING(word, txStatusWord(p.state));
}

static void test_dm_sent_heard_ack(void)
{
    send(1, "DK5EN-90", "hi", true);
    expect(TXS_DRAW, step(1000), "sent");
    expect(TXS_NONE, step(1200), "sent");
    ownMsgStatusSet(1, 0x01);
    expect(TXS_DRAW, step(2000), "heard");
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(3000), "ACK");
    expect(TXS_NONE, step(3000 + TXS_HOLD_MS - 1), "ACK");
    expect(TXS_LEAVE, step(3000 + TXS_HOLD_MS), "ACK");
    expect(TXS_NONE, step(3000 + TXS_HOLD_MS + 200), "ACK");
    TEST_ASSERT_FALSE(p.visible);
}

static void test_ack_before_heard(void)
{
    send(1, "DK5EN-90", "hi", true);
    step(0);
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(100), "ACK");
    ownMsgStatusSet(1, 0x01);
    expect(TXS_NONE, step(200), "ACK");
}

static void test_failed_then_ack_shows_again_after_leaving(void)
{
    send(1, "DK5EN-90", "hi", true);
    step(0);
    ownMsgStatusSet(1, 0x03);
    expect(TXS_DRAW, step(100), "failed");
    expect(TXS_LEAVE, step(100 + TXS_HOLD_MS), "failed");
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(3600000), "ACK");
}

static void test_held_then_ack(void)
{
    send(1, "DK5EN-90", "hi", true);
    step(0);
    ownMsgStatusSet(1, 0x04);
    expect(TXS_DRAW, step(100), "held");
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(200), "ACK");
}

static void test_unknown_id_and_nothing_tracked(void)
{
    expect(TXS_NONE, step(0), "sent");          // nothing tracked
    txStatusNote(p, 77, "DK5EN-90", "hi", true);   // never registered: status -1
    expect(TXS_DRAW, step(100), "sent");
    expect(TXS_LEAVE, step(100 + TXS_HOLD_MS), "sent");
}

static void test_second_text_replaces_the_first(void)
{
    send(1, "DK5EN-90", "one", true);
    step(0);
    send(2, "9999", "two", false);
    expect(TXS_DRAW, step(100), "sent");
    ownMsgStatusSet(1, 0x02);                   // the old one is not tracked any more
    expect(TXS_NONE, step(200), "sent");
    TEST_ASSERT_EQUAL_STRING("two", p.text);
}

static void test_received_message_takes_the_screen(void)
{
    send(1, "DK5EN-90", "hi", true);
    step(0);
    txStatusSupersede(p);
    TEST_ASSERT_FALSE(p.visible);
    ownMsgStatusSet(1, 0x02);
    expect(TXS_NONE, step(100), "ACK");
    expect(TXS_NONE, step(100 + TXS_HOLD_MS), "ACK");   // no LEAVE: the message stays
    send(2, "DK5EN-90", "answer", true);
    expect(TXS_DRAW, step(20000), "sent");      // the next own text is newer again
}

static void test_foreign_draw_releases_without_leave(void)
{
    send(1, "DK5EN-90", "hi", true);
    step(0);
    ownMsgStatusSet(1, 0x01);
    // the change of the same pass must not paint over what was just drawn
    expect(TXS_NONE, step(100, false, false, true), "heard");
    TEST_ASSERT_FALSE(p.visible);
    expect(TXS_NONE, step(100 + TXS_HOLD_MS), "heard");
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(20000), "ACK");
}

static void test_browsing_is_not_interrupted(void)
{
    send(1, "DK5EN-90", "hi", true);
    expect(TXS_DRAW, step(0, false, true), "sent");     // the send itself is newest
    ownMsgStatusSet(1, 0x02);
    expect(TXS_NONE, step(100, false, true, true), "ACK");
    expect(TXS_NONE, step(10000), "ACK");
}

static void test_display_off(void)
{
    send(1, "DK5EN-90", "hi", true);
    expect(TXS_NONE, step(0, true), "sent");
    ownMsgStatusSet(1, 0x01);
    expect(TXS_NONE, step(100, true), "heard");
    expect(TXS_NONE, step(200), "heard");       // switched on later: the old change is not replayed
    ownMsgStatusSet(1, 0x02);
    expect(TXS_DRAW, step(300), "ACK");
    expect(TXS_NONE, step(400, true), "ACK");   // goes dark while shown: no LEAVE, no wake
    expect(TXS_NONE, step(400 + TXS_HOLD_MS), "ACK");
}

static void test_millis_wrap(void)
{
    send(1, "DK5EN-90", "hi", true);
    const uint32_t t0 = 0xFFFFFF00u;
    expect(TXS_DRAW, step(t0), "sent");
    expect(TXS_NONE, step(t0 + 1000), "sent");              // wrapped
    expect(TXS_NONE, step(t0 + (uint32_t)TXS_HOLD_MS - 1), "sent");
    expect(TXS_LEAVE, step(t0 + (uint32_t)TXS_HOLD_MS), "sent");
}

static void test_group_and_all_end_at_heard(void)
{
    const char *dst[] = {"9999", "*"};
    for (int i = 0; i < 2; i++)
    {
        send(10 + i, dst[i], "hi", false);
        step(0);
        ownMsgStatusSet(10 + i, 0x02);          // server ACK: no more than "heard"
        expect(TXS_DRAW, step(100), "heard");
        ownMsgStatusSet(10 + i, 0x03);
        expect(TXS_NONE, step(200), "heard");
    }
    TEST_ASSERT_EQUAL_STRING("all", p.dst);
}

static void test_wanted_only_typed_texts(void)
{
    TEST_ASSERT_TRUE(txStatusWanted(ORIGIN_SERIAL, false, "hi"));
    TEST_ASSERT_TRUE(txStatusWanted(ORIGIN_BLE, false, "hi"));
    TEST_ASSERT_TRUE(txStatusWanted(ORIGIN_WEB, false, "hi"));
    TEST_ASSERT_TRUE(txStatusWanted(ORIGIN_GUI, false, "hi"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_NONE, false, "hi"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_EXTUDP, false, "hi"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_SERIAL, true, "hi"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_SERIAL, false, "{ping}"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_WEB, false, "RM1 3 reboot 00"));
    TEST_ASSERT_FALSE(txStatusWanted(ORIGIN_WEB, false, NULL));
}

static char l[TXS_ROWS][TXS_COLS + 1];

static void layout(const char *dst, const char *text, int cols = TXS_COLS, int rows = TXS_ROWS)
{
    send(1, dst, text, true);
    memset(l, 'X', sizeof(l));
    txStatusLayout(p, cols, rows, l);
}

static void test_layout_short(void)
{
    layout("DK5EN-90", "hello world");
    TEST_ASSERT_EQUAL_STRING("To: DK5EN-90", l[0]);
    TEST_ASSERT_EQUAL_STRING("hello world", l[1]);
    TEST_ASSERT_EQUAL_STRING("", l[2]);
    TEST_ASSERT_EQUAL_STRING("", l[3]);
    TEST_ASSERT_EQUAL_STRING("sent", l[4]);
}

static void test_layout_long_utf8_is_cut_at_characters(void)
{
    // 60 umlauts = 120 UTF-8 bytes: one Latin-1 byte each, 21 per row
    char in[121];
    for (int i = 0; i < 60; i++)
        memcpy(in + 2 * i, "\xC3\xA4", 2);
    in[120] = 0;
    layout("DK5EN-90", in);
    for (int r = 1; r <= 2; r++)
    {
        TEST_ASSERT_EQUAL_UINT(TXS_COLS, strlen(l[r]));
        for (int i = 0; i < TXS_COLS; i++)
            TEST_ASSERT_EQUAL_HEX8(0xE4, (uint8_t)l[r][i]);
    }
    TEST_ASSERT_EQUAL_UINT(18, strlen(l[3]));   // 60 - 42, all fits
    TEST_ASSERT_EQUAL_HEX8(0xE4, (uint8_t)l[3][17]);
}

static void test_layout_overflow_ends_in_dots(void)
{
    char in[161];
    memset(in, 'a', 160);
    in[160] = 0;
    layout("DK5EN-90", in);
    TEST_ASSERT_EQUAL_UINT(TXS_COLS, strlen(l[3]));
    TEST_ASSERT_EQUAL_STRING("aaaaaaaaaaaaaaaaaa...", l[3]);
    TEST_ASSERT_TRUE(p.more);
    TEST_ASSERT_EQUAL_UINT(TXS_TEXT_MAX, strlen(p.text));

    // wrapping at blanks: the last row takes two words
    layout("DK5EN-90", "aaaaaaaaaaaa bbbbbbbbbbbb cccccccccccc dddd");
    TEST_ASSERT_EQUAL_STRING("aaaaaaaaaaaa", l[1]);
    TEST_ASSERT_EQUAL_STRING("bbbbbbbbbbbb", l[2]);
    TEST_ASSERT_EQUAL_STRING("cccccccccccc dddd", l[3]);
}

static void test_layout_narrow(void)
{
    layout("DK5EN-90", "hello wonderful world", 10, 3);
    TEST_ASSERT_EQUAL_STRING("DK5EN-90", l[0]);      // "To: " dropped, call sign whole
    TEST_ASSERT_EQUAL_STRING("hello...", l[1]);
    TEST_ASSERT_EQUAL_STRING("sent", l[2]);
    layout("APRS2SOTA", "abcdefghijklmnop", 10, 3);
    TEST_ASSERT_EQUAL_STRING("APRS2SOTA", l[0]);
    TEST_ASSERT_EQUAL_STRING("abcdefg...", l[1]);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_dm_sent_heard_ack);
    RUN_TEST(test_ack_before_heard);
    RUN_TEST(test_failed_then_ack_shows_again_after_leaving);
    RUN_TEST(test_held_then_ack);
    RUN_TEST(test_unknown_id_and_nothing_tracked);
    RUN_TEST(test_second_text_replaces_the_first);
    RUN_TEST(test_received_message_takes_the_screen);
    RUN_TEST(test_foreign_draw_releases_without_leave);
    RUN_TEST(test_browsing_is_not_interrupted);
    RUN_TEST(test_display_off);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_group_and_all_end_at_heard);
    RUN_TEST(test_wanted_only_typed_texts);
    RUN_TEST(test_layout_short);
    RUN_TEST(test_layout_long_utf8_is_cut_at_characters);
    RUN_TEST(test_layout_overflow_ends_in_dots);
    RUN_TEST(test_layout_narrow);
    return UNITY_END();
}
