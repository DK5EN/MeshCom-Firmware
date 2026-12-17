// LIVE-I2C-01 step 1: i2c_bus.h against a fake bus.
#include <unity.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "i2c_bus.h"

// Models the nRF52 Adafruit TwoWire API (libraries/Wire/Wire.h): begin(), begin(uint8_t) slave,
// setPins(uint8_t, uint8_t), setClock(uint32_t). There is NO begin(sda, scl): a call to it does not compile.
struct FakeWire
{
    int endTxResult = 0;        // value endTransmission returns
    size_t availableBytes = 0;  // value requestFrom returns
    uint8_t data[8] = {0};
    size_t rd = 0;
    bool failAt = false;        // read() returns -1 at index failIdx
    size_t failIdx = 0;
    int beginCalls = 0, sda = -1, scl = -1;
    uint32_t clockHz = 0;
    int seq = 0, setPinsAt = 0, beginAt = 0, setClockAt = 0;   // call order
    bool slave = false;
    uint8_t written[8] = {0};
    size_t nWritten = 0;

    void begin() { beginCalls++; beginAt = ++seq; clockHz = 100000; }   // the core resets the clock to 100 kHz
    void begin(uint8_t) { beginCalls++; slave = true; }
    void setPins(uint8_t s, uint8_t c) { sda = s; scl = c; setPinsAt = ++seq; }
    void setClock(uint32_t hz) { clockHz = hz; setClockAt = ++seq; }
    void beginTransmission(uint8_t) { nWritten = 0; }
    size_t write(uint8_t b) { if (nWritten < sizeof written) written[nWritten++] = b; return 1; }
    uint8_t endTransmission(bool = true) { return (uint8_t)endTxResult; }
    size_t requestFrom(uint8_t, size_t) { rd = 0; return availableBytes; }
    int read()
    {
        if (failAt && rd == failIdx) { rd++; return -1; }
        return rd < sizeof data ? data[rd++] : -1;
    }
};

// The pre-LIVE-I2C-01 pattern from bmx280.cpp readRegisterBurst: no result checked, read() of -1 ORed in.
static uint32_t oldBurst(FakeWire &w, uint8_t length)
{
    uint32_t d = 0;
    w.beginTransmission(0x76);
    w.write(0xF7);
    w.endTransmission(false);
    w.requestFrom(0x76, (size_t)length);
    for (uint8_t i = 0; i < length; i++) { d <<= 8; d |= w.read(); }
    return d;
}

void setUp(void) {}
void tearDown(void) {}

void test_old_pattern_returns_corrupt_data_on_failed_read(void)
{
    FakeWire w;
    w.endTxResult = 2;   // NACK
    w.availableBytes = 0;
    w.failAt = true; w.failIdx = 0;
    // Old code: a dead sensor's read() == -1 is ORed into the word and reported as a reading (0xFFFF0000 here).
    TEST_ASSERT_NOT_EQUAL(0u, oldBurst(w, 3));
    // New helper: the same bus state is a reported failure, no data.
    FakeWire w2; w2.endTxResult = 2; w2.failAt = true; w2.failIdx = 0;
    uint8_t b[3];
    TEST_ASSERT_FALSE(i2cReadReg(w2, 0x76, 0xF7, b, 3));
}

void test_read_success(void)
{
    FakeWire w; w.availableBytes = 3; w.data[0] = 1; w.data[1] = 2; w.data[2] = 3;
    uint8_t b[3] = {0};
    TEST_ASSERT_TRUE(i2cReadReg(w, 0x76, 0xF7, b, 3));
    TEST_ASSERT_EQUAL_UINT8(1, b[0]); TEST_ASSERT_EQUAL_UINT8(3, b[2]);
    TEST_ASSERT_EQUAL_UINT8(0xF7, w.written[0]);
}

void test_read_nack(void)
{
    FakeWire w; w.endTxResult = 2; w.availableBytes = 3;
    uint8_t b[3];
    TEST_ASSERT_FALSE(i2cReadReg(w, 0x76, 0xF7, b, 3));
}

void test_read_short(void)
{
    FakeWire w; w.availableBytes = 2;
    uint8_t b[3];
    TEST_ASSERT_FALSE(i2cReadReg(w, 0x76, 0xF7, b, 3));
}

void test_read_minus_one(void)
{
    FakeWire w; w.availableBytes = 3; w.failAt = true; w.failIdx = 1;
    uint8_t b[3];
    TEST_ASSERT_FALSE(i2cReadReg(w, 0x76, 0xF7, b, 3));
}

void test_write_ok_and_nack(void)
{
    FakeWire w; const uint8_t d[2] = {0xAA, 0xBB};
    TEST_ASSERT_TRUE(i2cWriteReg(w, 0x76, 0xF4, d, 2));
    TEST_ASSERT_EQUAL_UINT8(0xF4, w.written[0]);
    TEST_ASSERT_EQUAL_UINT8(0xBB, w.written[2]);
    w.endTxResult = 3;
    TEST_ASSERT_FALSE(i2cWriteReg(w, 0x76, 0xF4, d, 2));
}

void test_bus_begin(void)
{
    FakeWire w;
    TEST_ASSERT_TRUE(i2cBusBegin(w, 21, 22, 400000, 50));
    TEST_ASSERT_EQUAL_INT(1, w.beginCalls);
    TEST_ASSERT_FALSE(w.slave);
    TEST_ASSERT_EQUAL_INT(21, w.sda);
    TEST_ASSERT_EQUAL_INT(22, w.scl);
    // nRF52 call order: pins, then begin(), then the clock (begin() would reset it).
    TEST_ASSERT_EQUAL_INT(1, w.setPinsAt);
    TEST_ASSERT_EQUAL_INT(2, w.beginAt);
    TEST_ASSERT_EQUAL_INT(3, w.setClockAt);
    TEST_ASSERT_EQUAL_UINT32(400000, w.clockHz);
}

void test_oled_label_ssd1306(void)
{
    char o[32];
    i2cOledLabel(true, 0x08, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("OLED SSD1306 0x08", o);
    i2cOledLabel(true, 0xC8, o, sizeof(o));   // power bit set: still SSD1306 after the mask
    TEST_ASSERT_EQUAL_STRING("OLED SSD1306 0xC8", o);
    i2cOledLabel(true, 0x00, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("OLED SSD1306 0x00", o);
}

void test_oled_label_sh1106(void)
{
    char o[32];
    i2cOledLabel(true, 0x03, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("OLED SH1106 0x03", o);
}

void test_oled_label_failed_read_is_plain(void)
{
    char o[32];
    i2cOledLabel(false, 0x00, o, sizeof(o));   // a dead bus must not read as "SSD1306 0x00"
    TEST_ASSERT_EQUAL_STRING("OLED", o);
    i2cOledLabel(false, 0x03, o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("OLED", o);
}

void test_oled_label_via_failed_bus_read(void)
{
    FakeWire w; w.endTxResult = 2; w.availableBytes = 0;   // OLED NACKs
    uint8_t b[1] = {0};
    char o[32];
    bool ok = i2cReadReg(w, 0x3C, 0x00, b, 1);
    i2cOledLabel(ok, b[0], o, sizeof(o));
    TEST_ASSERT_EQUAL_STRING("OLED", o);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_old_pattern_returns_corrupt_data_on_failed_read);
    RUN_TEST(test_read_success);
    RUN_TEST(test_read_nack);
    RUN_TEST(test_read_short);
    RUN_TEST(test_read_minus_one);
    RUN_TEST(test_write_ok_and_nack);
    RUN_TEST(test_bus_begin);
    RUN_TEST(test_oled_label_ssd1306);
    RUN_TEST(test_oled_label_sh1106);
    RUN_TEST(test_oled_label_failed_read_is_plain);
    RUN_TEST(test_oled_label_via_failed_bus_read);
    return UNITY_END();
}
