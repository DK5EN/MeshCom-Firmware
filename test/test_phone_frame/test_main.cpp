// test_phone_frame: phoneFrameDecode() (src/phone_frame.h), the bounded decode of one frame from the phone.
//
// msg_len = buf[0], len = bytes received. Fixed frames with every output field, the defect frames that claim more
// than was received, and a sweep over every length 0..300: the result never depends on the bytes behind len, a
// frame claiming more than len is dropped, and a checksum pins all results.
#include <unity.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "fnv1a.h"
#include "phone_frame.h"

void setUp(void) {}
void tearDown(void) {}

#define BUFSZ 512

static uint32_t g_rng = 0x1234567u;
static uint32_t rnd(void)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_rng >> 8;
}

static const uint8_t TYPES[] = {0x10, 0x20, 0x50, 0x70, 0x80, 0x90, 0x95, 0xA0, 0x55, 0xF0, 0x00, 0x11, 0xFF};

// Place frame bytes in a BUFSZ buffer: bytes [0,len) as given, the rest filled with guard.
static void place(uint8_t *dst, const uint8_t *frame, size_t len, uint8_t guard)
{
    memset(dst, guard, BUFSZ);
    if (len)
        memcpy(dst, frame, len);
}

static void fill(uint8_t *f, size_t from, size_t to)
{
    for (size_t i = from; i < to; i++)
        f[i] = (uint8_t)rnd();
}

// --- well-formed frames with every field ----------------------------------------------------------------------

// The whole PhoneFrame as expected: zero except what the caller sets.
static void start(PhoneFrame &w, PhoneFrameCmd cmd, const uint8_t *f)
{
    memset(&w, 0, sizeof(w));
    w.status = PF_OK;
    w.cmd = cmd;
    w.msg_len = f[0];
    w.type = f[1];
}

static void same(const PhoneFrame &w, const uint8_t *f, size_t len, const char *what)
{
    uint8_t buf[BUFSZ];
    place(buf, f, len, 0xA5);
    PhoneFrame d;
    phoneFrameDecode(buf, len, &d);
    TEST_ASSERT_EQUAL_MESSAGE(w.status, d.status, what);
    TEST_ASSERT_EQUAL_MESSAGE(w.cmd, d.cmd, what);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&w, &d, sizeof(w), what);
}

static void test_wellformed_every_command(void)
{
    PhoneFrame w;
    { // hello without and with PIN hash
        const uint8_t f[] = {4, 0x10, 0x20, 0x30};
        start(w, PFC_HELLO, f);
        same(w, f, sizeof(f), "hello");
        uint8_t g[36] = {36, 0x10, 0x20, 0x30};
        for (int i = 4; i < 36; i++) g[i] = (uint8_t)i;
        start(w, PFC_HELLO, g);
        w.has_hash = true;
        for (int i = 0; i < 32; i++) w.u.hash[i] = (uint8_t)(i + 4);
        same(w, g, 36, "hello with hash");
        g[0] = 35;
        w.msg_len = 35;
        same(w, g, 36, "hello with hash, msg_len 35");
        g[0] = 34;
        start(w, PFC_HELLO, g);
        same(w, g, 36, "msg_len 34: no hash");
        const uint8_t n[] = {4, 0x10, 0x20, 0x31};
        start(w, PFC_NONE, n);
        same(w, n, sizeof(n), "second marker byte wrong");
    }
    { // time: native (little endian) byte order
        const uint8_t f[] = {6, 0x20, 0x78, 0x56, 0x34, 0x12};
        start(w, PFC_TIME, f);
        w.ts = 0x12345678u;
        same(w, f, sizeof(f), "time");
        const uint8_t g[] = {7, 0x20, 0xFF, 0xFF, 0xFF, 0xFF, 0x99};
        start(w, PFC_TIME, g);
        w.ts = 0xFFFFFFFFu;
        same(w, g, sizeof(g), "time, trailing byte");
    }
    { // callsign
        const uint8_t f[] = {8, 0x50, 5, 'D', 'K', '5', 'E', 'N'};
        start(w, PFC_CALL, f);
        w.dlen = 5;
        memcpy(w.u.data, "DK5EN", 5);
        same(w, f, sizeof(f), "callsign");
        const uint8_t g[] = {3, 0x50, 0};
        start(w, PFC_CALL, g);
        same(w, g, sizeof(g), "callsign, empty");
    }
    { // latitude, longitude, altitude with the save flag
        const uint8_t lat[] = {7, 0x70, 0x00, 0x00, 0x42, 0x42, 0x0A};
        start(w, PFC_LAT, lat);
        w.fval = 48.5f;
        w.save_flag = true;
        same(w, lat, sizeof(lat), "latitude, save");
        const uint8_t lon[] = {7, 0x80, 0x00, 0x00, 0x82, 0xC1, 0x0B};
        start(w, PFC_LON, lon);
        w.fval = -16.25f;
        same(w, lon, sizeof(lon), "longitude, no save");
        const uint8_t alt[] = {7, 0x90, 0x2C, 0x01, 0x00, 0x00, 0x0A};
        start(w, PFC_ALT, alt);
        w.ival = 300;
        w.save_flag = true;
        same(w, alt, sizeof(alt), "altitude, save");
        const uint8_t neg[] = {7, 0x90, 0xF6, 0xFF, 0xFF, 0xFF, 0x00};
        start(w, PFC_ALT, neg);
        w.ival = -10;
        same(w, neg, sizeof(neg), "altitude negative, other flag");
    }
    { // symbol
        const uint8_t f[] = {4, 0x95, '/', '>'};
        start(w, PFC_SYMBOL, f);
        w.sym[0] = '/';
        w.sym[1] = '>';
        same(w, f, sizeof(f), "symbol primary");
        const uint8_t g[] = {4, 0x95, '\\', '#'};
        start(w, PFC_SYMBOL, g);
        w.sym[0] = '\\';
        w.sym[1] = '#';
        same(w, g, sizeof(g), "symbol alternate");
    }
    { // text
        const uint8_t f[] = {7, 0xA0, 'H', 'a', 'l', 'l', 'o'};
        start(w, PFC_TEXT, f);
        w.dlen = 5;
        memcpy(w.u.data, "Hallo", 5);
        same(w, f, sizeof(f), "text");
        const uint8_t g[] = {8, 0xA0, '-', '-', 'i', 'n', 'f', 'o'};
        start(w, PFC_TEXT, g);
        w.dash = true;
        w.dlen = 6;
        memcpy(w.u.data, "--info", 6);
        same(w, g, sizeof(g), "text, command");
        const uint8_t e[] = {2, 0xA0};
        start(w, PFC_TEXT, e);
        same(w, e, sizeof(e), "text, empty");
    }
    { // wifi
        const uint8_t f[] = {14, 0x55, 4, 'h', 'o', 'm', 'e', 6, 's', 'e', 'c', 'r', 'e', 't'};
        start(w, PFC_WIFI, f);
        w.ssid_len = 4;
        w.pwd_len = 6;
        memcpy(w.u.wifi.ssid, "home", 4);
        memcpy(w.u.wifi.pwd, "secret", 6);
        same(w, f, sizeof(f), "wifi");
        uint8_t g[4 + 70 + 70];
        g[0] = sizeof(g); g[1] = 0x55; g[2] = 70; g[73] = 70;
        memset(g + 3, 's', 70);
        memset(g + 74, 'p', 70);
        start(w, PFC_WIFI, g);
        w.ssid_len = 70;
        w.pwd_len = 70;
        memset(w.u.wifi.ssid, 's', 63);
        memset(w.u.wifi.pwd, 'p', 63);
        same(w, g, sizeof(g), "wifi, both cut at the cap");
        const uint8_t z[] = {5, 0x55, 0, 1, 'x'};
        start(w, PFC_NONE, z);
        same(w, z, sizeof(z), "wifi without ssid");
    }
    { // save and reboot, unknown type
        const uint8_t f[] = {2, 0xF0};
        start(w, PFC_SAVE_RESET, f);
        same(w, f, sizeof(f), "save and reboot");
        const uint8_t u[] = {3, 0x42, 0};
        start(w, PFC_NONE, u);
        same(w, u, sizeof(u), "unknown type");
    }
}

// --- sweep: every length 0..300, every handled type, several header lengths -----------------------------------

// Decodes with two different fills behind len (must agree), checks the drop rules, returns the checksum.
static uint32_t check(uint32_t h, const uint8_t *frame, size_t len)
{
    uint8_t bufA[BUFSZ], bufB[BUFSZ];
    place(bufA, frame, len, 0xA5);
    place(bufB, frame, len, 0x5A);
    PhoneFrame a, b;
    phoneFrameDecode(bufA, len, &a);
    phoneFrameDecode(bufB, len, &b);
    char msg[96];
    snprintf(msg, sizeof(msg), "len %u msg_len %u type 0x%02X", (unsigned)len, (unsigned)bufA[0], (unsigned)bufA[1]);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&a, &b, sizeof(a), msg); // independent of the bytes behind len
    if (len < 2 || (size_t)frame[0] > len)
    {
        TEST_ASSERT_EQUAL_MESSAGE(len < 2 ? PF_TOO_SHORT : PF_CLAIMS_MORE, a.status, msg);
        TEST_ASSERT_EQUAL_MESSAGE(PFC_NONE, a.cmd, msg);
    }
    uint32_t bits;
    memcpy(&bits, &a.fval, sizeof(bits));
    const uint32_t v[] = {a.status, a.cmd,  a.msg_len,  a.type,    a.has_hash, a.save_flag,    a.dash, a.sym[0],
                          a.sym[1], a.dlen, a.ssid_len, a.pwd_len, a.ts,       bits,           (uint32_t)a.ival};
    for (uint32_t x : v)
        h = fnv1aAdd(h, x);
    return fnv1aBuf(h, &a.u, sizeof(a.u));
}

static void test_sweep_all_lengths(void)
{
    uint8_t f[BUFSZ];
    uint32_t h = FNV1A_INIT;
    g_rng = 0x1234567u;
    for (size_t len = 0; len <= 300; len++)
        for (size_t t = 0; t < sizeof(TYPES); t++)
            for (int ml = 0; ml < 7; ml++)
                for (int rep = 0; rep < 4; rep++)
                {
                    fill(f, 0, len);
                    if (len > 1)
                    {
                        uint8_t m;
                        switch (ml)
                        {
                        case 0: m = (uint8_t)(len > 255 ? 255 : len); break;
                        case 1: m = 0; break;
                        case 2: m = 1; break;
                        case 3: m = (uint8_t)(len - 1); break;
                        case 4: m = (uint8_t)(len + 1 > 255 ? 255 : len + 1); break;
                        case 5: m = 255; break;
                        default: m = (uint8_t)rnd(); break;
                        }
                        f[0] = m;
                        f[1] = TYPES[t];
                        // keep lengths inside the frame most of the time so fields are reachable
                        if (rep & 1) f[2] = (uint8_t)(rnd() % 40);
                        if (len > 3 && rep == 2) { f[2] = 0x20; f[3] = 0x30; }
                        if (len > 6 && rep == 3) f[6] = 0x0A;
                        if (len > 3 && TYPES[t] == 0xA0 && rep == 3) { f[2] = '-'; f[3] = '-'; }
                    }
                    else if (len == 1)
                        f[0] = (uint8_t)rnd();
                    h = check(h, f, len);
                }
    TEST_ASSERT_EQUAL_HEX32(0xE02379E6u, h);
}

// --- named defect frames: a field or the header claims more than received -------------------------------------

static void defect(const uint8_t *frame, size_t len, PhoneFrameStatus status, PhoneFrameCmd cmd, const char *what)
{
    uint8_t buf[BUFSZ];
    place(buf, frame, len, 0xA5);
    PhoneFrame d;
    phoneFrameDecode(buf, len, &d);
    TEST_ASSERT_EQUAL_MESSAGE(status, d.status, what);
    TEST_ASSERT_EQUAL_MESSAGE(cmd, d.cmd, what);
    TEST_ASSERT_FALSE_MESSAGE(d.save_flag || d.has_hash, what);
}

static void test_named_defects(void)
{
    uint8_t f[BUFSZ];
    memset(f, 0, sizeof(f));
    f[0] = 3; f[1] = 0x50; f[2] = 200; defect(f, 3, PF_TRUNCATED, PFC_NONE, "callsign n=200, 3 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 6; f[1] = 0x50; f[2] = 200; defect(f, 6, PF_TRUNCATED, PFC_NONE, "callsign n=200, msg_len 6");
    // the value fits, only the optional trailing field (flag byte / hash) is missing: decoded without it
    memset(f, 0, sizeof(f)); f[0] = 6; f[1] = 0x70; defect(f, 6, PF_OK, PFC_LAT, "latitude, no save flag byte");
    memset(f, 0, sizeof(f)); f[0] = 2; f[1] = 0x90; defect(f, 2, PF_TRUNCATED, PFC_NONE, "altitude, 2 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 4; f[1] = 0x20; defect(f, 4, PF_TRUNCATED, PFC_NONE, "timestamp, 4 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 35; f[1] = 0x10; f[2] = 0x20; f[3] = 0x30; defect(f, 35, PF_OK, PFC_HELLO, "hello hash, 35 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 2; f[1] = 0x10; f[2] = 0x20; defect(f, 2, PF_TRUNCATED, PFC_NONE, "hello, 2 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 250; f[1] = 0xA0; defect(f, 5, PF_CLAIMS_MORE, PFC_NONE, "text msg_len=250, 5 bytes sent");
    memset(f, 0, sizeof(f)); f[0] = 3; f[1] = 0x95; defect(f, 3, PF_TRUNCATED, PFC_NONE, "symbol, 3 bytes sent");
    f[0] = 1; defect(f, 1, PF_TOO_SHORT, PFC_NONE, "1 byte sent");
    memset(f, 0, sizeof(f)); f[0] = 40; f[1] = 0x55; f[2] = 20; f[23] = 10; defect(f, 10, PF_CLAIMS_MORE, PFC_NONE, "wifi msg_len=40, 10 sent");
}

static void test_len_limits(void)
{
    uint8_t f[BUFSZ];
    memset(f, 0, sizeof(f));
    PhoneFrame d;
    phoneFrameDecode(f, 0, &d);
    TEST_ASSERT_EQUAL(PF_TOO_SHORT, d.status);
    phoneFrameDecode(f, 1, &d);
    TEST_ASSERT_EQUAL(PF_TOO_SHORT, d.status);
    f[0] = 2; f[1] = 0xF0;
    phoneFrameDecode(f, 301, &d);
    TEST_ASSERT_EQUAL(PF_TOO_LONG, d.status);
    phoneFrameDecode(f, 300, &d);
    TEST_ASSERT_EQUAL(PF_OK, d.status);
    TEST_ASSERT_EQUAL(PFC_SAVE_RESET, d.cmd);
    // text field: out buffer is NUL-terminated at the longest text
    memset(f, 'x', sizeof(f)); f[0] = 255; f[1] = 0xA0;
    phoneFrameDecode(f, 300, &d);
    TEST_ASSERT_EQUAL(253, d.dlen);
    TEST_ASSERT_EQUAL(0, d.u.data[253]);
    // callsign n = 255
    memset(f, 'y', sizeof(f)); f[0] = 255; f[1] = 0x50; f[2] = 255;
    phoneFrameDecode(f, 258, &d);
    TEST_ASSERT_EQUAL(255, d.dlen);
    TEST_ASSERT_EQUAL(0, d.u.data[255]);
    phoneFrameDecode(f, 257, &d);
    TEST_ASSERT_EQUAL(PF_TRUNCATED, d.status);
}

// --- MC5-APP-01: 0x4D frames -------------------------------------------------------------------------------------

// The ten command types; every other type byte is "no command" (0x4D included).
static void test_command_type_list(void)
{
    static const struct { uint8_t type; PhoneFrameCmd cmd; } T[] = {
        {0x10, PFC_HELLO}, {0x20, PFC_TIME}, {0x50, PFC_CALL},   {0x55, PFC_WIFI}, {0x70, PFC_LAT},
        {0x80, PFC_LON},   {0x90, PFC_ALT},  {0x95, PFC_SYMBOL}, {0xA0, PFC_TEXT}, {0xF0, PFC_SAVE_RESET},
    };
    uint8_t f[BUFSZ];
    PhoneFrame d;
    for (int type = 0; type < 256; type++)
    {
        PhoneFrameCmd want = PFC_NONE;
        for (const auto &t : T)
            if (t.type == type)
                want = t.cmd;
        for (size_t len = 2; len <= 70; len++)
            for (int shorter = 0; shorter < 2; shorter++)
            {
                memset(f, 2, sizeof(f));
                f[0] = (uint8_t)(shorter && len > 3 ? len - 2 : len);
                f[1] = (uint8_t)type;
                if (type == 0x10) { f[2] = 0x20; f[3] = 0x30; }   // hello needs its marker bytes to be a command
                phoneFrameDecode(f, len, &d);
                if (want == PFC_NONE)
                {
                    TEST_ASSERT_EQUAL(PF_OK, d.status);
                    TEST_ASSERT_EQUAL(PFC_NONE, d.cmd);
                }
                else if (len == 70)
                    TEST_ASSERT_EQUAL(want, d.cmd);
            }
    }
}

static void test_mc5_frame_from_the_app(void)
{
    uint8_t f[BUFSZ];
    memset(f, 0xEE, sizeof(f));
    // [length][0x4D][op]: QUERY is 3 bytes
    f[0] = 3; f[1] = 0x4D; f[2] = 0x01;
    TEST_ASSERT_EQUAL(3, phoneMc5InLen(f, 3));
    TEST_ASSERT_EQUAL(3, phoneMc5InLen(f, 20));            // filler behind the length is not part of the frame
    TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 2));             // claims more than received
    TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 0));
    TEST_ASSERT_EQUAL(0, phoneMc5InLen(NULL, 0));
    f[2] = 0x7F; TEST_ASSERT_EQUAL(3, phoneMc5InLen(f, 3));
    f[2] = 0x00; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 3));   // operation outside 0x01..0x7F
    f[2] = 0x80; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 3));   // a node-to-app operation from the app
    f[2] = 0x81; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 3));
    f[2] = 0x02;
    f[0] = 2; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 20));     // too short for an operation
    f[0] = 0; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 20));
    f[0] = 244; TEST_ASSERT_EQUAL(244, phoneMc5InLen(f, 244));
    TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 243));
    f[0] = 245; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 300));  // longer than any frame of this protocol
    f[0] = 255; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 300));
    f[0] = 10; f[1] = 0x4C; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 20));
    f[1] = 0xA0; TEST_ASSERT_EQUAL(0, phoneMc5InLen(f, 20));  // a text frame is not a 0x4D frame
    // every length, every operation: result is 0 or the length byte, never more than was received
    for (size_t len = 0; len <= 300; len++)
        for (int op = 0; op < 256; op += 5)
        {
            for (size_t l = 0; l < 260; l += 13)
            {
                f[0] = (uint8_t)l; f[1] = 0x4D; f[2] = (uint8_t)op;
                const size_t n = phoneMc5InLen(f, len);
                TEST_ASSERT_TRUE(n == 0 || (n == l && n <= len && n >= 3 && n <= 244 && op >= 1 && op <= 0x7F));
            }
        }
}

static void test_mc5_frame_to_the_app(void)
{
    uint8_t f[BUFSZ];
    memset(f, 0, sizeof(f));
    f[0] = 0x4D; f[1] = 4; f[2] = 0x81; f[3] = 7;
    TEST_ASSERT_TRUE(phoneMc5OutOk(f, 4));
    TEST_ASSERT_FALSE(phoneMc5OutOk(f, 5));                // the length byte is the length
    TEST_ASSERT_FALSE(phoneMc5OutOk(f, 3));
    TEST_ASSERT_FALSE(phoneMc5OutOk(NULL, 4));
    f[2] = 0x80; TEST_ASSERT_FALSE(phoneMc5OutOk(f, 4));   // operations of this direction start at 0x81
    f[2] = 0x01; TEST_ASSERT_FALSE(phoneMc5OutOk(f, 4));
    f[2] = 0xFF; TEST_ASSERT_TRUE(phoneMc5OutOk(f, 4));
    f[0] = 0x40; TEST_ASSERT_FALSE(phoneMc5OutOk(f, 4));   // a text frame is not one of ours
    f[0] = 0x4D;
    f[1] = 244; TEST_ASSERT_TRUE(phoneMc5OutOk(f, 244));
    f[1] = 245; TEST_ASSERT_FALSE(phoneMc5OutOk(f, 245));
    f[1] = 3;   TEST_ASSERT_TRUE(phoneMc5OutOk(f, 3));
    f[1] = 2;   TEST_ASSERT_FALSE(phoneMc5OutOk(f, 2));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_wellformed_every_command);
    RUN_TEST(test_sweep_all_lengths);
    RUN_TEST(test_named_defects);
    RUN_TEST(test_len_limits);
    RUN_TEST(test_command_type_list);
    RUN_TEST(test_mc5_frame_from_the_app);
    RUN_TEST(test_mc5_frame_to_the_app);
    return UNITY_END();
}
