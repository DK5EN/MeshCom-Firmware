// CET-RESTAMP-01 (upstream #1340, Option B): src/cet_restamp.h and the source pin of the TX hook.
#include <unity.h>
#include <string>
#include <string.h>
#include <stdint.h>
#include "repo_file.h"
#include "cet_restamp.h"
#include "ntp_frac.h"

void setUp(void) {}
void tearDown(void) {}

// Frame as the TX point sees it: [0]=0x3A, id(4), flags, "SRC>DEST:", payload, 0x00, HW, MOD, FCS(2).
static uint16_t buildFrame(uint8_t *b, const char *payload, bool with_fcs = true, uint8_t type = 0x3A)
{
    uint16_t n = 0;
    b[n++] = type;
    b[n++] = 1; b[n++] = 2; b[n++] = 3; b[n++] = 4;
    b[n++] = 0x14;
    const char *hdr = "DK5EN-1,DB0AAA>*:";
    memcpy(b + n, hdr, strlen(hdr)); n += (uint16_t)strlen(hdr);
    memcpy(b + n, payload, strlen(payload)); n += (uint16_t)strlen(payload);
    b[n++] = 0x00; b[n++] = 0x2B; b[n++] = 0x03;
    if(with_fcs)
    {
        const unsigned int s = aprsFcsSum(b, n);
        b[n++] = (uint8_t)(s >> 8); b[n++] = (uint8_t)s;
    }
    return n;
}

static uint64_t utcMs(uint32_t y, uint32_t mo, uint32_t d, uint32_t h, uint32_t mi, uint32_t s, uint32_t ms)
{
    uint32_t e = 0;
    TEST_ASSERT_TRUE(cetEpochFromFields(y, mo, d, h, mi, s, &e));
    return (uint64_t)e * 1000u + ms;
}

static bool fcsOk(const uint8_t *b, uint16_t n)
{
    const int off = pnFrameFcsOffset(b, n);
    if(off < 0) return false;
    const unsigned int s = aprsFcsSum(b, (uint16_t)off);   // same check as aprs_functions.cpp RX
    return (unsigned int)((b[off] << 8) | b[off + 1]) == s;
}

static std::string stampOf(const uint8_t *b, uint16_t n)
{
    uint32_t e;
    (void)e;
    for(uint16_t i = 6; i < n; i++)
        if(b[i] == ':') return std::string((const char *)b + i + 6, 19);
    return "";
}

static void expectRestamp(const char *before, uint64_t ms, uint32_t air, const char *after)
{
    uint8_t b[120];
    const uint16_t n = buildFrame(b, before);
    uint32_t old = 0;
    TEST_ASSERT_TRUE(cetRestampFrame(b, n, ms, air, &old));
    TEST_ASSERT_EQUAL_STRING(after, stampOf(b, n).c_str());
    TEST_ASSERT_TRUE(fcsOk(b, n));
}

static void test_round_trip_parse(void)
{
    uint8_t b[120];
    const uint16_t n = buildFrame(b, "{CET}2026-10-24 12:00:00");
    uint32_t old = 0, now = 0;
    const uint64_t ms = utcMs(2026, 11, 28, 8, 15, 30, 100);
    TEST_ASSERT_TRUE(cetRestampFrame(b, n, ms, 400, &old));
    TEST_ASSERT_EQUAL_UINT32(1792843200UL, old);
    TEST_ASSERT_TRUE(cetFindInFrame(b, n, &now));
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((ms + 400 + 500) / 1000), now);   // 08:15:30.500 -> :31
    TEST_ASSERT_EQUAL_STRING("2026-11-28 08:15:31", stampOf(b, n).c_str());
}

static void test_frame_length_and_other_bytes_unchanged(void)
{
    uint8_t a[120], b[120];
    const uint16_t n = buildFrame(a, "{CET}2026-10-24 12:00:00");
    memcpy(b, a, n);
    TEST_ASSERT_TRUE(cetRestampFrame(b, n, utcMs(2026, 11, 28, 8, 0, 0, 0), 0));
    const uint16_t p = 6 + (uint16_t)strlen("DK5EN-1,DB0AAA>*:") + 5;
    for(uint16_t i = 0; i < n; i++)
    {
        const bool inStamp = i >= p && i < p + 19;
        const bool inFcs = i >= n - 2;
        if(!inStamp && !inFcs) TEST_ASSERT_EQUAL_UINT8(a[i], b[i]);
    }
    TEST_ASSERT_TRUE(fcsOk(b, n));
}

static void test_fcs_matches_rx_check(void)
{
    uint8_t b[120];
    const uint16_t n = buildFrame(b, "{CET}2026-10-24 12:00:00");
    TEST_ASSERT_TRUE(fcsOk(b, n));                       // builder sanity
    TEST_ASSERT_TRUE(cetRestampFrame(b, n, utcMs(2027, 1, 2, 3, 4, 5, 0), 0));
    TEST_ASSERT_TRUE(fcsOk(b, n));
    // the stored FCS is the big-endian byte sum of everything before the FCS field
    unsigned int s = 0;
    for(uint16_t i = 0; i < n - 2; i++) s += b[i];
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(s >> 8), b[n - 2]);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)s, b[n - 1]);
}

static void test_rounding_half_up(void)
{
    const char *o = "{CET}2026-10-24 12:00:00";
    expectRestamp(o, utcMs(2026, 11, 28, 8, 15, 30, 499), 0, "2026-11-28 08:15:30");
    expectRestamp(o, utcMs(2026, 11, 28, 8, 15, 30, 500), 0, "2026-11-28 08:15:31");
    expectRestamp(o, utcMs(2026, 11, 28, 8, 15, 30, 0), 499, "2026-11-28 08:15:30");
    expectRestamp(o, utcMs(2026, 11, 28, 8, 15, 30, 0), 500, "2026-11-28 08:15:31");
    expectRestamp(o, utcMs(2026, 11, 28, 8, 15, 30, 0), 2500, "2026-11-28 08:15:33");
}

static void test_rollovers(void)
{
    const char *o = "{CET}2026-10-24 12:00:00";
    expectRestamp(o, utcMs(2026, 11, 28, 23, 59, 59, 800), 0, "2026-11-29 00:00:00");   // midnight
    expectRestamp(o, utcMs(2026, 11, 30, 23, 59, 59, 800), 0, "2026-12-01 00:00:00");   // month
    expectRestamp(o, utcMs(2026, 12, 31, 23, 59, 59, 800), 0, "2027-01-01 00:00:00");   // year
    expectRestamp(o, utcMs(2027, 2, 28, 23, 59, 59, 600), 0, "2027-03-01 00:00:00");     // no leap
    expectRestamp(o, utcMs(2028, 2, 28, 23, 59, 59, 600), 0, "2028-02-29 00:00:00");     // leap day
    expectRestamp(o, utcMs(2028, 2, 29, 23, 59, 59, 600), 0, "2028-03-01 00:00:00");
    expectRestamp(o, utcMs(2026, 11, 28, 23, 59, 58, 0), 1500, "2026-11-29 00:00:00");   // airtime crosses
}

static void expectRefused(const uint8_t *src, uint16_t n)
{
    uint8_t b[160];
    memcpy(b, src, n);
    TEST_ASSERT_FALSE(cetRestampFrame(b, n, utcMs(2026, 11, 28, 8, 0, 0, 0), 300));
    TEST_ASSERT_EQUAL_MEMORY(src, b, n);
}

static void test_refused_frames_untouched(void)
{
    uint8_t f[160];
    uint16_t n = buildFrame(f, "Hallo Welt, das ist kein CET");
    expectRefused(f, n);                                              // non-{CET}
    n = buildFrame(f, "{CET}<2026-10-24 12:00:00");
    expectRefused(f, n);                                              // wrong time marker
    n = buildFrame(f, "{CET}2026-10-24 12:00:0");
    expectRefused(f, n);                                              // too short
    n = buildFrame(f, "{CET}2026-10-24 12:00:00x");
    expectRefused(f, n);                                              // too long
    n = buildFrame(f, "{CET}2026-13-24 12:00:00");
    expectRefused(f, n);                                              // unparsable date
    n = buildFrame(f, "{CET}2026-10-24 12:00:00", false);
    expectRefused(f, n);                                              // missing FCS
    n = buildFrame(f, "{CET}2026-10-24 12:00:00", true, 0x21);
    expectRefused(f, n);                                              // position, not text
    n = buildFrame(f, "{CET}2026-10-24 12:00:00");
    expectRefused(f, 5);                                              // truncated frame
    uint8_t b[160];
    memcpy(b, f, n);
    TEST_ASSERT_FALSE(cetRestampFrame(NULL, n, 0, 0));
    TEST_ASSERT_FALSE(cetRestampFrame(b, n, utcMs(2026, 11, 28, 8, 0, 0, 0) - 0 + ((uint64_t)4102444800ULL * 1000), 0));   // year 2100
    TEST_ASSERT_EQUAL_MEMORY(f, b, n);
}

static void test_rank_gate(void)
{
    TEST_ASSERT_TRUE(cetRestampAllowed(TR_NTP, false, true));
    TEST_ASSERT_TRUE(cetRestampAllowed(TR_NTP, true, true));
    TEST_ASSERT_TRUE(cetRestampAllowed(TR_GPS, true, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_GPS, false, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_RTC, true, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_MANUAL, true, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_CET, true, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_NONE, true, true));
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_NTP, true, false));        // clock never set
    TEST_ASSERT_FALSE(cetRestampAllowed(TR_GPS, true, false));
}

// Source pin: the hook sits after the lora_tx_buffer copy and before the first send of every path.
static void test_hook_between_copy_and_send(void)
{
    const std::string src = repo_slurp("src/lora_functions.cpp");
    const size_t cp = src.find("memcpy(lora_tx_buffer, ringBuffer[txSlot] + 2, sendlng);");
    TEST_ASSERT_TRUE_MESSAGE(cp != std::string::npos, "lora_tx_buffer copy not found");
    const size_t hook = src.find("cetRestampFrame(", cp);
    TEST_ASSERT_TRUE_MESSAGE(hook != std::string::npos, "cetRestampFrame() call missing after the copy");
    const size_t s1 = src.find("Radio.Send(lora_tx_buffer", cp);
    const size_t s2 = src.find("radio.startTransmit(lora_tx_buffer", cp);
    TEST_ASSERT_TRUE_MESSAGE(s1 != std::string::npos && s2 != std::string::npos, "send paths not found");
    TEST_ASSERT_TRUE_MESSAGE(hook < s1 && hook < s2, "restamp is not before the first send");
    TEST_ASSERT_TRUE_MESSAGE(src.find("cetRestampAllowed(", cp) < hook, "rank gate must precede the restamp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("clock.cet res=restamp old_age_s=", cp) != std::string::npos, "restamp log line missing");
}

// ---- NTP fraction and accessor arithmetic (src/ntp_frac.h) ----

static void test_ntp_frac_to_ms(void)
{
    TEST_ASSERT_EQUAL_UINT32(0u, ntpFracToMs(0u));
    TEST_ASSERT_EQUAL_UINT32(500u, ntpFracToMs(0x80000000u));
    TEST_ASSERT_EQUAL_UINT32(500u, ntpFracToMs(0x7FFFFFFFu));     // 499.99999 rounds to 500
    TEST_ASSERT_EQUAL_UINT32(1u, ntpFracToMs(4294967u));          // 0.99999993 ms
    TEST_ASSERT_EQUAL_UINT32(0u, ntpFracToMs(2147483u));          // 0.49999980 ms
    TEST_ASSERT_EQUAL_UINT32(250u, ntpFracToMs(0x40000000u));
    TEST_ASSERT_EQUAL_UINT32(1000u, ntpFracToMs(0xFFFFFFFFu));    // max rounds up to the next second
}

static void test_ntp_reply_epoch_ms(void)
{
    const uint64_t base = 1790000000ULL * 1000u;
    TEST_ASSERT_TRUE(base == ntpReplyEpochMs(1790000000u, 0u, 0u));
    TEST_ASSERT_TRUE(base + 500u == ntpReplyEpochMs(1790000000u, 0x80000000u, 0u));
    TEST_ASSERT_TRUE(base + 520u == ntpReplyEpochMs(1790000000u, 0x80000000u, 40u));   // rtt/2 = 20
    TEST_ASSERT_TRUE(base + 520u == ntpReplyEpochMs(1790000000u, 0x80000000u, 41u));   // odd rtt: floor
    TEST_ASSERT_TRUE(base + 1000u + 5u == ntpReplyEpochMs(1790000000u, 0xFFFFFFFFu, 10u));   // frac 1000 carries
}

static void test_ntp_now_ms(void)
{
    uint64_t out = 7;
    TEST_ASSERT_FALSE(ntpNowMs(false, 1000u, 0u, 10u, &out));
    TEST_ASSERT_TRUE(out == 7u);                                   // untouched
    TEST_ASSERT_TRUE(ntpNowMs(true, 1790000000500ULL, 5000u, 5000u, &out));
    TEST_ASSERT_TRUE(out == 1790000000500ULL);
    TEST_ASSERT_TRUE(ntpNowMs(true, 1790000000500ULL, 5000u, 5987u, &out));
    TEST_ASSERT_TRUE(out == 1790000001487ULL);                     // sub-second part is kept
    // millis() wrap between reply and use: 512 ms elapsed
    TEST_ASSERT_TRUE(ntpNowMs(true, 1790000000000ULL, 0xFFFFFF00u, 0x00000100u, &out));
    TEST_ASSERT_TRUE(out == 1790000000512ULL);
    // too old: drift or lost sync, refuse
    TEST_ASSERT_TRUE(ntpNowMs(true, 1000u, 0u, NTP_NOW_MAX_AGE_MS, &out));
    TEST_ASSERT_FALSE(ntpNowMs(true, 1000u, 0u, NTP_NOW_MAX_AGE_MS + 1u, &out));
}

static void test_ntp_source_pin(void)
{
    const std::string src = repo_slurp("src/ntp_async.cpp");
    for(const char *b : {"buf[44]", "buf[45]", "buf[46]", "buf[47]"})
        TEST_ASSERT_TRUE_MESSAGE(src.find(b) != std::string::npos, b);
    TEST_ASSERT_TRUE_MESSAGE(src.find("ntpReplyEpochMs(") != std::string::npos, "fraction not folded in");
    // the whole-second view of the rest of the firmware stays as it was
    TEST_ASSERT_TRUE_MESSAGE(src.find("_epoch = secsSince1900 - NTP_ASYNC_SEVENTY_YEARS;") != std::string::npos, "_epoch changed");
    TEST_ASSERT_TRUE_MESSAGE(src.find("return _epoch + (unsigned long)(((uint32_t)(millis() - _epochAtMs)) / 1000UL);") != std::string::npos,
                             "getEpochTime() changed");
    TEST_ASSERT_TRUE_MESSAGE(src.find("NtpAsync::nowUtcMs(") != std::string::npos, "accessor missing");
}

// ---- GPS stamp (cet_restamp.h) ----

static void test_gps_stamp_from_sentence(void)
{
    GpsTimeStamp st = {};
    // 2026-11-28 12:34:56.78
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345678u, 1000u));
    TEST_ASSERT_TRUE(st.valid);
    TEST_ASSERT_TRUE(st.utc_ms == utcMs(2026, 11, 28, 12, 34, 56, 780));
    TEST_ASSERT_EQUAL_UINT32(1000u, st.at_ms);
    // same time again (GGA after RMC): read later, so a smaller offset; the first pair stays the best
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345678u, 1020u));
    TEST_ASSERT_EQUAL_UINT32(1000u, st.at_ms);
    // next second read 3 ms later than the first one's phase: offset smaller, best stays
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345778u, 2003u));
    TEST_ASSERT_EQUAL_UINT32(1000u, st.at_ms);
    // next second read 2 ms EARLIER in its phase (the first read was late): offset larger, it wins
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345878u, 2998u));
    TEST_ASSERT_TRUE(st.utc_ms == utcMs(2026, 11, 28, 12, 34, 58, 780));
    TEST_ASSERT_EQUAL_UINT32(2998u, st.at_ms);
    // centisecond 99 is legal
    GpsTimeStamp s2 = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&s2, 2026, 11, 28, 12345699u, 0u));
    TEST_ASSERT_TRUE(s2.utc_ms == utcMs(2026, 11, 28, 12, 34, 56, 990));
}

static void test_gps_stamp_rejects_garbage(void)
{
    GpsTimeStamp st = {};
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 11, 28, 24000000u, 0u));   // hour 24
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 11, 28, 12600000u, 0u));   // minute 60
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 11, 28, 12346000u, 0u));   // second 60
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2023, 11, 28, 12345678u, 0u));   // year < 2024
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 13, 28, 12345678u, 0u));
    TEST_ASSERT_FALSE(st.valid);                                                 // nothing stored on garbage
    TEST_ASSERT_FALSE(gpsStampFromSentence(NULL, 2026, 11, 28, 12345678u, 0u));
}

static void test_gps_stamp_midnight_guard(void)
{
    // the date of a GGA just after midnight may still be yesterday's: refuse the first 2 s of the day
    GpsTimeStamp st = {};
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 11, 29, 150u, 0u));        // 00:00:01.50
    TEST_ASSERT_FALSE(st.valid);
    TEST_ASSERT_FALSE(gpsStampFromSentence(&st, 2026, 11, 29, 0u, 0u));          // 00:00:00.00
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 29, 200u, 0u));         // 00:00:02.00
    // 23:59:59 itself is fine and rolls over through the milliseconds
    GpsTimeStamp e = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&e, 2026, 11, 28, 23595950u, 100u));
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&e, true, 700u, 0u, &now));                   // 600 ms later
    TEST_ASSERT_TRUE(now == utcMs(2026, 11, 29, 0, 0, 0, 100));
}

static void test_gps_now_age_and_latency_sign(void)
{
    GpsTimeStamp st = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345600u, 1000u));
    const uint64_t t0 = utcMs(2026, 11, 28, 12, 34, 56, 0);
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 1000u, 0u, &now));
    TEST_ASSERT_TRUE(now == t0);
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 1250u, 0u, &now));
    TEST_ASSERT_TRUE(now == t0 + 250u);
    // the sentence arrives AFTER the second edge: the true time is later by the latency
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 1250u, 400u, &now));
    TEST_ASSERT_TRUE(now == t0 + 650u);
    // centiseconds count
    GpsTimeStamp c = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&c, 2026, 11, 28, 12345650u, 5000u));
    TEST_ASSERT_TRUE(gpsStampNowMs(&c, true, 5100u, 0u, &now));
    TEST_ASSERT_TRUE(now == t0 + 500u + 100u);
    // millis() wrap
    GpsTimeStamp w = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&w, 2026, 11, 28, 12345600u, 0xFFFFFFF0u));
    TEST_ASSERT_TRUE(gpsStampNowMs(&w, true, 0x00000010u, 0u, &now));
    TEST_ASSERT_TRUE(now == t0 + 32u);
}

static void test_gps_now_refusals(void)
{
    GpsTimeStamp st = {};
    uint64_t now = 99;
    TEST_ASSERT_FALSE(gpsStampNowMs(&st, true, 0u, 0u, &now));                   // never stamped
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345600u, 1000u));
    TEST_ASSERT_FALSE(gpsStampNowMs(&st, false, 1100u, 0u, &now));               // no fix
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 1000u + GPS_STAMP_MAX_AGE_MS, 0u, &now));
    now = 99;
    TEST_ASSERT_FALSE(gpsStampNowMs(&st, true, 1000u + GPS_STAMP_MAX_AGE_MS + 1u, 0u, &now));   // stale
    TEST_ASSERT_FALSE(gpsStampNowMs(NULL, true, 0u, 0u, &now));
    TEST_ASSERT_TRUE(now == 99u);                                                // untouched on refusal
    TEST_ASSERT_EQUAL_UINT32(10000u, (uint32_t)GPS_STAMP_MAX_AGE_MS);            // covers the RAK 3 s getGPS() cadence
    TEST_ASSERT_EQUAL_UINT32(90u, (uint32_t)GPS_NMEA_LATENCY_MS);                // bench 2026-12-01, DK5EN-92
}

// ---- source selection ----

static void test_now_ms_selection(void)
{
    uint64_t out = 0;
    TEST_ASSERT_TRUE(cetRestampNowMs(TR_NTP, true, 1000u, true, 2000u, &out));
    TEST_ASSERT_TRUE(out == 1000u);                                              // NTP over GPS
    TEST_ASSERT_TRUE(cetRestampNowMs(TR_NTP, false, 1000u, true, 2000u, &out));
    TEST_ASSERT_TRUE(out == 2000u);                                              // else GPS
    TEST_ASSERT_TRUE(cetRestampNowMs(TR_GPS, false, 1000u, true, 3000u, &out));
    TEST_ASSERT_TRUE(out == 3000u);
    TEST_ASSERT_TRUE(cetRestampNowMs(TR_GPS, true, 4000u, false, 0u, &out));
    TEST_ASSERT_TRUE(out == 4000u);
    out = 55;
    TEST_ASSERT_FALSE(cetRestampNowMs(TR_NTP, false, 1000u, false, 2000u, &out));   // none
    TEST_ASSERT_TRUE(out == 55u);
    TEST_ASSERT_FALSE(cetRestampNowMs(TR_RTC, true, 1000u, true, 2000u, &out));     // rank gate
    TEST_ASSERT_FALSE(cetRestampNowMs(TR_NONE, true, 1000u, true, 2000u, &out));
    TEST_ASSERT_FALSE(cetRestampNowMs(TR_CET, true, 1000u, true, 2000u, &out));
    TEST_ASSERT_FALSE(cetRestampNowMs(TR_NTP, true, 1000u, true, 2000u, NULL));
}

// Source pin: the hook takes its time from the sources through cetRestampNowMs(), not from MyClock/node_date.
static void test_hook_time_source_pin(void)
{
    const std::string src = repo_slurp("src/lora_functions.cpp");
    const size_t a = src.find("CET-RESTAMP-01 (#1340");
    const size_t b = src.find("int save_read = txSlot;", a);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos && b != std::string::npos && a < b, "hook block not found");
    const size_t la = src.find("bool liveUtcMs(int rank, uint64_t *now_ms)\n{");
    TEST_ASSERT_TRUE_MESSAGE(la != std::string::npos, "liveUtcMs() not found");
    const std::string hook = src.substr(a, b - a);
    const std::string blk = src.substr(la, src.find("\n}\n", la) - la) + hook;   // the hook and the function it takes the time from
    TEST_ASSERT_TRUE_MESSAGE(hook.find("liveUtcMs(cetRk, &cetNowMs)") != std::string::npos, "hook does not call liveUtcMs()");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("cetRestampNowMs(") != std::string::npos, "hook does not call cetRestampNowMs()");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("timeClient.nowUtcMs(") != std::string::npos, "NTP accessor not used");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("gpsNowUtcMs(") != std::string::npos, "GPS accessor not used");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("MsIntoSecond") == std::string::npos, "MsIntoSecond still in the hook");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("node_date") == std::string::npos, "node_date still in the hook");
    TEST_ASSERT_TRUE_MESSAGE(blk.find("MyClock") == std::string::npos, "MyClock still in the hook");
    TEST_ASSERT_TRUE_MESSAGE(hook.find("liveUtcMs(") < hook.find("cetRestampFrame("), "time before restamp");
    // the first-pass clock accessor is gone
    TEST_ASSERT_TRUE(repo_slurp("src/clock.h").find("MsIntoSecond") == std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/clock_tick.h").find("clockMsIntoSecond") == std::string::npos);
}

// Source pin: the GPS stamp is taken in the feed path (every loop pass), not in the 3 s evaluation.
static void test_gps_feed_source_pin(void)
{
    const std::string src = repo_slurp("src/gps_functions.cpp");
    const size_t f = src.find("void WZ_GPS_Feed()");
    const size_t e = src.find("@brief Auswertung des zuletzt Gelesenen", f);
    TEST_ASSERT_TRUE_MESSAGE(f != std::string::npos && e != std::string::npos, "feed not found");
    const std::string feed = src.substr(f, e - f);
    TEST_ASSERT_TRUE_MESSAGE(feed.find("gpsStampFromSentence(") != std::string::npos, "stamp not taken in the feed");
    TEST_ASSERT_TRUE_MESSAGE(src.find("bool gpsNowUtcMs(uint64_t *out)") != std::string::npos, "accessor missing");
    TEST_ASSERT_TRUE_MESSAGE(src.find("GPS_NMEA_LATENCY_MS") != std::string::npos, "latency not applied");
}

// ---- second advisor round: earliest-arrival filter, RTT cap, anchor age, RAK feed, skip line ----

// A sentence read late (loop busy) must not pull the time early: the filter keeps the largest
// offset utc_ms - at_ms, i.e. the sentence read closest to its arrival.
static void test_gps_earliest_arrival_filter(void)
{
    GpsTimeStamp st = {};
    const uint64_t t0 = utcMs(2026, 11, 28, 12, 34, 56, 0);
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345600u, 1000u));   // read on time
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345700u, 2100u));   // read 100 ms late
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 2200u, 0u, &now));
    TEST_ASSERT_TRUE(now == t0 + 1200u);                                         // not t0 + 1100
}

// Window rollover: the best pair of the previous window still counts, so the first (late) sample of a
// new window does not lower the result; a new window that never gets a better sample moves on.
static void test_gps_window_rollover(void)
{
    GpsTimeStamp st = {};
    const uint64_t t0 = utcMs(2026, 11, 28, 12, 0, 10, 0);
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12001000u, 1000u));   // 12:00:10.00 at 1000
    const uint32_t late = 1000u + GPS_OFFSET_WINDOW_MS + 80u;                    // new window, read 80 ms late
    const uint32_t sec = (GPS_OFFSET_WINDOW_MS / 1000u);
    const uint32_t tv = 12001000u + sec * 100u;                                  // 12:00:10+sec (sec < 50)
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, tv, late));
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, late, 0u, &now));
    TEST_ASSERT_TRUE(now == t0 + (uint64_t)(late - 1000u));                      // previous best still used
    TEST_ASSERT_EQUAL_UINT32(15000u, (uint32_t)GPS_OFFSET_WINDOW_MS);
}

static void test_ntp_rtt_cap_and_age(void)
{
    TEST_ASSERT_TRUE(ntpRttUsable(0u));
    TEST_ASSERT_TRUE(ntpRttUsable(NTP_MS_MAX_RTT_MS));
    TEST_ASSERT_FALSE(ntpRttUsable(NTP_MS_MAX_RTT_MS + 1u));
    TEST_ASSERT_EQUAL_UINT32(200u, (uint32_t)NTP_MS_MAX_RTT_MS);
    TEST_ASSERT_EQUAL_UINT32(65UL * 60UL * 1000UL, (uint32_t)NTP_NOW_MAX_AGE_MS);
    // the ms anchor has its own millis() reference and is only refreshed on a usable RTT
    const std::string src = repo_slurp("src/ntp_async.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("ntpRttUsable(rtt)") != std::string::npos, "RTT cap not applied");
    TEST_ASSERT_TRUE_MESSAGE(src.find("_msAtMs") != std::string::npos, "ms anchor shares _epochAtMs");
}

static void test_rak_gps_feed_and_skip_pin(void)
{
    const std::string rak = repo_slurp("src/nrf52/nrf52_main.cpp");
    const size_t g = rak.find("unsigned int getGPS(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(g != std::string::npos, "getGPS() not found");
    const size_t enc = rak.find("tinyGPSPlus.encode(c)", g);
    TEST_ASSERT_TRUE_MESSAGE(enc != std::string::npos, "RAK encode loop not found");
    TEST_ASSERT_TRUE_MESSAGE(rak.find("gpsStampFromSentence(", enc) < rak.find("posinfo_satcount", enc),
                             "RAK getGPS() does not feed the stamp in its read loop");
    TEST_ASSERT_TRUE_MESSAGE(rak.find("bool gpsNowUtcMs(uint64_t *out)") != std::string::npos, "RAK accessor missing");
    const std::string lf = repo_slurp("src/lora_functions.cpp");
    TEST_ASSERT_TRUE_MESSAGE(lf.find("clock.cet what=restamp res=skip why=no_src") != std::string::npos, "no skip line");
    TEST_ASSERT_TRUE_MESSAGE(lf.find("defined(ENABLE_RAK_GPS)") != std::string::npos, "hook ignores RAK GPS");
}

// ---- third advisor round: unknown send time, earlier-named sentence, gap, backward step ----

static void test_ntp_unknown_send_time_pin(void)
{
    const std::string src = repo_slurp("src/ntp_async.cpp");
    TEST_ASSERT_TRUE_MESSAGE(src.find("_pendingSince != 0 && ntpRttUsable(rtt)") != std::string::npos,
                             "a reply without a known send time (late or duplicate) refreshes the ms anchor");
}

static void test_gps_earlier_named_sentence_never_wins(void)
{
    GpsTimeStamp st = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345700u, 2000u));   // 12:34:57.00 at 2000
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12345600u, 2050u));   // older time read later
    TEST_ASSERT_EQUAL_UINT32(2000u, st.at_ms);
    TEST_ASSERT_TRUE(st.utc_ms == utcMs(2026, 11, 28, 12, 34, 57, 0));
}

static void test_gps_gap_drops_previous_best(void)
{
    GpsTimeStamp st = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12000000u, 0u));      // 12:00:00 on time
    const uint32_t at = 2u * GPS_OFFSET_WINDOW_MS + 100u;                          // after a long gap
    const uint32_t tv = 12000000u + (at / 1000u) * 100u;                           // named 12:00:30, read ~100 ms late
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, tv, at));
    TEST_ASSERT_FALSE(st.prev_valid);
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, at, 0u, &now));
    TEST_ASSERT_TRUE(now == utcMs(2026, 11, 28, 12, 0, 30, 0));                    // the new sample, not the old one
}

static void test_gps_backward_step_resets(void)
{
    GpsTimeStamp st = {};
    // receiver time 18 s ahead (wrong leap-second count at cold start), then corrected
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12001800u, 1000u));   // 12:00:18 at 1000
    TEST_ASSERT_TRUE(gpsStampFromSentence(&st, 2026, 11, 28, 12000100u, 2000u));   // 12:00:01 at 2000
    uint64_t now = 0;
    TEST_ASSERT_TRUE(gpsStampNowMs(&st, true, 2000u, 0u, &now));
    TEST_ASSERT_TRUE(now == utcMs(2026, 11, 28, 12, 0, 1, 0));                     // not 12:00:19
    TEST_ASSERT_FALSE(st.prev_valid);
    // a read delay below the threshold is not a step: an on-time pair stays the best
    GpsTimeStamp d = {};
    TEST_ASSERT_TRUE(gpsStampFromSentence(&d, 2026, 11, 28, 12000000u, 0u));
    TEST_ASSERT_TRUE(gpsStampFromSentence(&d, 2026, 11, 28, 12000100u, 1000u + GPS_STEP_RESET_MS - 1u));
    TEST_ASSERT_EQUAL_UINT32(0u, d.at_ms);
    TEST_ASSERT_EQUAL_UINT32(3000u, (uint32_t)GPS_STEP_RESET_MS);
}

// LCR-ZEI-02: ':' inside a middle path member must not stop the restamp
static void test_restamp_colon_in_path_member(void)
{
    uint8_t b[120];
    uint16_t n = 0;
    b[n++] = 0x3A; b[n++] = 1; b[n++] = 2; b[n++] = 3; b[n++] = 4; b[n++] = 0x14;
    const char *body = "DK5EN-1,A:B,DB0AAA>*:{CET}2026-10-24 12:00:00";
    memcpy(b + n, body, strlen(body)); n += (uint16_t)strlen(body);
    b[n++] = 0x00; b[n++] = 0x2B; b[n++] = 0x03;
    const unsigned int s = aprsFcsSum(b, n);
    b[n++] = (uint8_t)(s >> 8); b[n++] = (uint8_t)s;

    TEST_ASSERT_TRUE(cetRestampFrame(b, n, utcMs(2026, 10, 24, 12, 0, 7, 0), 0, NULL));
    TEST_ASSERT_TRUE(fcsOk(b, n));
    uint32_t got = 0;
    TEST_ASSERT_TRUE(cetFindInFrame(b, n, &got));
    TEST_ASSERT_EQUAL_UINT32((uint32_t)(utcMs(2026, 10, 24, 12, 0, 7, 0) / 1000u), got);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_restamp_colon_in_path_member);
    RUN_TEST(test_round_trip_parse);
    RUN_TEST(test_frame_length_and_other_bytes_unchanged);
    RUN_TEST(test_fcs_matches_rx_check);
    RUN_TEST(test_rounding_half_up);
    RUN_TEST(test_rollovers);
    RUN_TEST(test_refused_frames_untouched);
    RUN_TEST(test_rank_gate);
    RUN_TEST(test_hook_between_copy_and_send);
    RUN_TEST(test_ntp_frac_to_ms);
    RUN_TEST(test_ntp_reply_epoch_ms);
    RUN_TEST(test_ntp_now_ms);
    RUN_TEST(test_ntp_source_pin);
    RUN_TEST(test_gps_stamp_from_sentence);
    RUN_TEST(test_gps_stamp_rejects_garbage);
    RUN_TEST(test_gps_stamp_midnight_guard);
    RUN_TEST(test_gps_now_age_and_latency_sign);
    RUN_TEST(test_gps_now_refusals);
    RUN_TEST(test_now_ms_selection);
    RUN_TEST(test_hook_time_source_pin);
    RUN_TEST(test_gps_feed_source_pin);
    RUN_TEST(test_gps_earliest_arrival_filter);
    RUN_TEST(test_gps_window_rollover);
    RUN_TEST(test_ntp_rtt_cap_and_age);
    RUN_TEST(test_rak_gps_feed_and_skip_pin);
    RUN_TEST(test_ntp_unknown_send_time_pin);
    RUN_TEST(test_gps_earlier_named_sentence_never_wins);
    RUN_TEST(test_gps_gap_drops_previous_best);
    RUN_TEST(test_gps_backward_step_resets);
    return UNITY_END();
}
