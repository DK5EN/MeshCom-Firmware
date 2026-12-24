// Native tests for src/ack_text.h (FNK-05): which payloads are text
// acknowledgements. Losing a real one is worse than showing it as text, so the
// accept table covers every shape seen on the wire or producible by a sender.
//
//   pio test -e native_ack_text

#include <unity.h>

#include <stdio.h>
#include <string.h>

#include <ack_text.h>

void setUp(void) {}
void tearDown(void) {}

struct Case
{
    const char *payload;
    AckTextKind kind;
    uint32_t number;
    size_t digitsAt;
};

static void check(const Case *cases, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        const Case &c = cases[i];
        AckText a = ackTextParse(c.payload);
        char msg[96];
        snprintf(msg, sizeof(msg), "'%s'", c.payload);
        TEST_ASSERT_EQUAL_MESSAGE((int)c.kind, (int)a.kind, msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(c.number, a.number, msg);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE((uint32_t)c.digitsAt, (uint32_t)a.digitsAt, msg);
    }
}
#define CHECK(t) check(t, sizeof(t) / sizeof(t[0]))

static void test_own_sender_shape(void)
{
    static const Case t[] = {
        { "DK5EN-12 :ack035",     ACK_TEXT_ACK, 35,    13 },
        { "DK5EN    :ack007",     ACK_TEXT_ACK, 7,     13 },
        { "DK5ENA-12:ack999",     ACK_TEXT_ACK, 999,   13 },   // nine characters, no blank
        { "DK5EN-1  :rej035",     ACK_TEXT_REJ, 35,    13 },
        { "DK5EN-1  :ack1",       ACK_TEXT_ACK, 1,     13 },
        { "DK5EN-1  :ack28100",   ACK_TEXT_ACK, 28100, 13 },
        { "DK5EN-1  :ack99999",   ACK_TEXT_ACK, 99999, 13 },
        { "DK5EN-1  :ack123456",  ACK_TEXT_ACK, 123456, 13 },
    };
    CHECK(t);
}

static void test_bridge_shape(void)
{
    static const Case t[] = {
        { ":DK5EN-4  :ack206",    ACK_TEXT_ACK, 206,   14 },
        { ":DK5EN-4  :rej3",      ACK_TEXT_REJ, 3,     14 },
        { ":DK5EN    :ack28100",  ACK_TEXT_ACK, 28100, 14 },
    };
    CHECK(t);
}

static void test_trailing_content(void)
{
    static const Case t[] = {
        { "DK5EN-1  :ack035{123", ACK_TEXT_ACK, 35, 13 },
        { "DK5EN-1  :ack035   ",  ACK_TEXT_ACK, 35, 13 },
        { "DK5EN-1  :ack035}AB",  ACK_TEXT_ACK, 35, 13 },   // APRS reply-ack
        { "DK5EN-1:ack035  ",     ACK_TEXT_ACK, 35, 11 },
        { "DK5EN-1:ack035{12",    ACK_TEXT_ACK, 35, 11 },
        { "DK5EN-1:ack035\r\n",   ACK_TEXT_ACK, 35, 11 },
    };
    CHECK(t);
}

static void test_unpadded_call(void)
{
    static const Case t[] = {
        { "DK5EN-1:ack5",         ACK_TEXT_ACK, 5,  11 },
        { "DK5EN:rej12",          ACK_TEXT_REJ, 12, 9  },
        { "DK5EN-1 :ack5",        ACK_TEXT_ACK, 5,  12 },
        { ":DK5EN-1:ack5",        ACK_TEXT_ACK, 5,  12 },
    };
    CHECK(t);
}

static void test_special_calls(void)
{
    static const Case t[] = {
        { "WLNK-1   :ack12",      ACK_TEXT_ACK, 12, 13 },
        { "APRS2SOTA:ack12",      ACK_TEXT_ACK, 12, 13 },
        { "OE2YOTA-1:ack12",      ACK_TEXT_ACK, 12, 13 },
        { "BOT GATE :ack12",      ACK_TEXT_ACK, 12, 13 },
    };
    CHECK(t);
}

static void test_not_an_ack(void)
{
    static const Case t[] = {
        { "kam bei dir :ack035 an?",  ACK_TEXT_NONE, 0, 0 },
        { "bitte :ack035",            ACK_TEXT_NONE, 0, 0 },   // tag behind a plain word
        { "Antwort: DK5EN-1  :ack035", ACK_TEXT_NONE, 0, 0 },
        { "so ist es:ack035",         ACK_TEXT_NONE, 0, 0 },   // tag at byte 9 by chance
        { "DK5EN-1:ack035 kam nicht", ACK_TEXT_NONE, 0, 0 },   // sentence behind an unpadded call
        { "DK5EN-1  :ack",            ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1  :ack 35",         ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1  :ack-35",         ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1  :ackabc",         ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1  :ACK035",         ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1  :sto035",         ACK_TEXT_NONE, 0, 0 },
        { "dk5en-1  :ack035",         ACK_TEXT_NONE, 0, 0 },
        { "         :ack035",         ACK_TEXT_NONE, 0, 0 },
        { "DK5EN-1   :ack035",        ACK_TEXT_NONE, 0, 0 },   // ten byte field
        { "::DK5EN-1  :ack035",       ACK_TEXT_NONE, 0, 0 },
        { ":ack035",                  ACK_TEXT_NONE, 0, 0 },
        { "ack1944",                  ACK_TEXT_NONE, 0, 0 },   // Winlink bare form: mboxClassify()
        { "",                         ACK_TEXT_NONE, 0, 0 },
    };
    CHECK(t);
    TEST_ASSERT_EQUAL((int)ACK_TEXT_NONE, (int)ackTextParse(0).kind);
}

// Callers keep the low 10 bits of the number as the message counter, the value
// the strtol() reading gave before.
static void test_five_digits_keep_message_id(void)
{
    TEST_ASSERT_EQUAL_UINT32(28100u & 0x3FFu, ackTextParse("DK5EN-1  :ack28100").number & 0x3FFu);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_own_sender_shape);
    RUN_TEST(test_bridge_shape);
    RUN_TEST(test_trailing_content);
    RUN_TEST(test_unpadded_call);
    RUN_TEST(test_special_calls);
    RUN_TEST(test_not_an_ack);
    RUN_TEST(test_five_digits_keep_message_id);
    return UNITY_END();
}
