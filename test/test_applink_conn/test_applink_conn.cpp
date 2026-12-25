// AppLink connection engine: full life of one connection against a fake transport.
#include <unity.h>
#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "applink_conn.h"
#include "applink_log.h"
#include "applink_mdns.h"
#include "repo_file.h"

// ---------------------------------------------------------------- fake io
static uint8_t FR[100];  // data frame the tests send live
struct Fake
{
    uint8_t wr[16384];
    size_t wr_len;
    long budget;  // bytes the next writes accept in total, <0 unlimited
    bool dead;    // write returns -1
    bool dead_on_ok;       // write returns -1 for exactly the chunk holding the "ok" message
    uint16_t close_in_frame;  // onFrame calls alConnClose(this code) (takeover case), 0 = off
    bool io_closed;
    int closes, closed_calls, authed_calls, frames;
    bool closed_was_authed;
    int violations;  // io callback after close
    uint8_t last_frame[400];
    size_t last_frame_len;
};
static Fake F;
static AlConn C;
static AlLockout L;
static AlConnInfo INFO = {"DK5EN-1", "4.35a.11.21", "HELTEC_V3", "secret"};
static const uint8_t NONCE[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};

static int fwrite_(void *, const uint8_t *b, size_t n)
{
    if (F.io_closed)
        F.violations++;
    if (F.dead)
        return -1;
    if (F.dead_on_ok)
    {
        const char *needle = "\"t\":\"ok\"";
        const size_t nl = strlen(needle);
        for (size_t i = 0; i + nl <= n; i++)
            if (memcmp(b + i, needle, nl) == 0)
            {
                F.dead = true;
                return -1;
            }
    }
    size_t k = n;
    if (F.budget >= 0 && (size_t)F.budget < k)
        k = (size_t)F.budget;
    if (F.budget >= 0)
        F.budget -= (long)k;
    if (F.wr_len + k > sizeof(F.wr))
        k = sizeof(F.wr) - F.wr_len;
    memcpy(F.wr + F.wr_len, b, k);
    F.wr_len += k;
    return (int)k;
}
static void fclose_(void *)
{
    if (F.io_closed)
        F.violations++;
    F.io_closed = true;
    F.closes++;
}
static void fframe(void *, uint8_t *f, size_t n)
{
    if (F.io_closed)
        F.violations++;
    F.frames++;
    F.last_frame_len = n;
    memcpy(F.last_frame, f, n);
    if (F.close_in_frame)
        alConnClose(&C, F.close_in_frame, "taken over");
}
static bool HOLD_AFTER_FIRST;
static bool frhold(void *) { return HOLD_AFTER_FIRST; }
static void fauthed(void *)
{
    if (F.io_closed)
        F.violations++;
    F.authed_calls++;
}
static void fclosed(void *, bool was)
{
    if (!F.io_closed)
        F.violations++;
    F.closed_calls++;
    F.closed_was_authed = was;
}

// fake phone-ring history: frames oldest..live-1, each flen bytes, byte 0 = seq (low 8 bit), rest 0x55
struct Hist
{
    bool on;
    uint32_t oldest, live;
    uint16_t flen;
    uint32_t hole_from, hole_to;  // evicted meanwhile (inclusive), 0/0 = none
    int calls;
};
static Hist H;
static uint16_t hfn(void *, uint32_t seq, uint8_t *out, uint16_t outmax)
{
    H.calls++;
    if (seq < H.oldest || seq >= H.live || (H.hole_from && seq >= H.hole_from && seq <= H.hole_to) || H.flen > outmax)
        return 0;
    memset(out, 0x55, H.flen);
    out[0] = (uint8_t)seq;
    return H.flen;
}
static void hbounds(void *, uint32_t *oldest, uint32_t *live)
{
    *oldest = H.oldest;
    *live = H.live;
}
static void histSet(uint32_t oldest, uint32_t live, uint16_t flen)
{
    memset(&H, 0, sizeof(H));
    H.on = true;
    H.oldest = oldest;
    H.live = live;
    H.flen = flen;
}

struct Ev
{
    int n;
    AlAuthEvent ev[8];
    uint32_t arg[8];
};
static Ev EV;
static bool EV_ON = true;
static void fev(void *, AlAuthEvent e, uint32_t arg)
{
    if (EV.n < 8)
    {
        EV.ev[EV.n] = e;
        EV.arg[EV.n] = arg;
    }
    EV.n++;
}

static void openConn(uint32_t now)
{
    memset(&F, 0, sizeof(F));
    F.budget = -1;
    AlConnIo io = {fwrite_, fclose_, fframe, fauthed, fclosed, NULL, NULL, NULL, NULL, NULL};
    if (EV_ON)
        io.onAuthEvent = fev;
    if (H.on)
    {
        io.history = hfn;
        io.histBounds = hbounds;
    }
    alConnInit(&C, &io);
    alConnOpen(&C, NONCE, now);
}
static void reopen(uint32_t now)  // new connection, same lockout
{
    memset(&F, 0, sizeof(F));
    F.budget = -1;
    alConnOpen(&C, NONCE, now);
}
void setUp(void)
{
    alLockoutInit(&L);
    memset(&EV, 0, sizeof(EV));
    EV_ON = true;
    memset(&H, 0, sizeof(H));
    memset(FR, 0, sizeof(FR));
    INFO.boot_id = 0;
}
void tearDown(void) {}

// ---------------------------------------------------------------- client helpers
static const char REQ[] = "GET /applink HTTP/1.1\r\nHost: 192.168.1.50:8002\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                          "Sec-WebSocket-Protocol: meshcom-applink.1\r\n\r\n";

static size_t cframe(uint8_t op, const uint8_t *p, size_t n, uint8_t *out)
{
    const uint8_t mk[4] = {0x37, 0xfa, 0x21, 0x3d};
    size_t i = 0;
    out[i++] = 0x80 | op;
    if (n < 126)
        out[i++] = 0x80 | (uint8_t)n;
    else
    {
        out[i++] = 0x80 | 126;
        out[i++] = (uint8_t)(n >> 8);
        out[i++] = (uint8_t)n;
    }
    memcpy(out + i, mk, 4);
    i += 4;
    for (size_t k = 0; k < n; k++)
        out[i + k] = p[k] ^ mk[k & 3];
    return i + n;
}
static size_t ctext(const char *s, uint8_t *out) { return cframe(AL_OP_TEXT, (const uint8_t *)s, strlen(s), out); }

static void rx(const uint8_t *b, size_t n, uint32_t now) { alConnRx(&C, b, n, &INFO, &L, now); }
static void rxText(const char *s, uint32_t now)
{
    uint8_t b[400];
    rx(b, ctext(s, b), now);
}
static void rxHttp(uint32_t now) { rx((const uint8_t *)REQ, strlen(REQ), now); }

// parse server frames out of F.wr starting after the HTTP answer
struct Srv
{
    size_t pos;
    uint8_t op;
    const uint8_t *p;
    size_t n;
};
static void srvStart(Srv *s, bool http)
{
    s->pos = 0;
    if (http)
    {
        const char *e = strstr((const char *)F.wr, "\r\n\r\n");
        s->pos = e ? (size_t)((const uint8_t *)e - F.wr) + 4 : 0;
    }
}
static bool srvNext(Srv *s)
{
    if (s->pos + 2 > F.wr_len)
        return false;
    const uint8_t *b = F.wr + s->pos;
    s->op = b[0] & 0x0f;
    size_t n = b[1] & 0x7f, h = 2;
    if (n == 126)
    {
        n = (size_t)(b[2] << 8 | b[3]);
        h = 4;
    }
    if (s->pos + h + n > F.wr_len)
        return false;
    s->p = b + h;
    s->n = n;
    s->pos += h + n;
    return true;
}
static bool srvTextHas(Srv *s, const char *needle)
{
    return s->op == AL_OP_TEXT && strstr(std::string((const char *)s->p, s->n).c_str(), needle) != NULL;
}

static void sendAuth(const char *pw, uint32_t now)
{
    uint8_t m[32];
    char hex[65], j[100];
    alAuthExpectedMac(pw, NONCE, m);
    hexLower(m, 32, hex);
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", hex);
    rxText(j, now);
}
static void login(uint32_t now)
{
    rxHttp(now);
    sendAuth("secret", now);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    F.wr_len = 0;
}

// ---------------------------------------------------------------- tests
static void test_happy_path(void)
{
    openConn(1000);
    rxHttp(1000);
    TEST_ASSERT_EQUAL(ALC_CHAL, C.state);
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "101"));
    Srv s;
    srvStart(&s, true);
    TEST_ASSERT_TRUE(srvNext(&s));
    char want[300];
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"t\":\"chal\""));
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"nonce\":\"0102030405060708090a0b0c0d0e0f10\""));
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"call\":\"DK5EN-1\""));
    (void)want;
    sendAuth("secret", 1010);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(1, F.authed_calls);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "{\"t\":\"ok\",\"mtu\":257,\"caps\":[\"bye\",\"status\"]}"));
    uint8_t ph[4] = {0x04, 0x10, 0x20, 0x30}, b[64];
    rx(b, cframe(AL_OP_BIN, ph, 4, b), 1020);
    TEST_ASSERT_EQUAL(1, F.frames);
    TEST_ASSERT_EQUAL(4, F.last_frame_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ph, F.last_frame, 4);
    TEST_ASSERT_EQUAL(1, C.st.frames_in);
}

static void test_http_one_byte_chunks(void)
{
    openConn(0);
    for (size_t i = 0; i < strlen(REQ); i++)
        rx((const uint8_t *)REQ + i, 1, 0);
    TEST_ASSERT_EQUAL(ALC_CHAL, C.state);
    sendAuth("secret", 5);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
}

static void test_http_plus_ws_frame(void)
{
    openConn(0);
    uint8_t b[1100];
    size_t n = strlen(REQ);
    memcpy(b, REQ, n);
    uint8_t m[32];
    char hex[65], j[100];
    alAuthExpectedMac("secret", NONCE, m);
    hexLower(m, 32, hex);
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", hex);
    n += ctext(j, b + n);
    rx(b, n, 0);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
}

static void test_bad_request(void)
{
    openConn(0);
    const char *bad = "POST / HTTP/1.1\r\nHost: x\r\n\r\n";
    rx((const uint8_t *)bad, strlen(bad), 0);
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "400"));
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_FALSE(F.closed_was_authed);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_wrong_version_gets_426(void)
{
    openConn(0);
    // REQ with version 8 instead of 13: RFC 6455 4.4 wants 426 + Sec-WebSocket-Version: 13
    char req[sizeof(REQ) + 8];
    snprintf(req, sizeof(req), "%s", REQ);
    char *v = strstr(req, "Sec-WebSocket-Version: 13");
    TEST_ASSERT_NOT_NULL(v);
    memcpy(v + strlen("Sec-WebSocket-Version: "), " 8", 2);
    rx((const uint8_t *)req, strlen(req), 0);
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "426"));
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "Sec-WebSocket-Version: 13"));
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_wrong_mac(void)
{
    openConn(0);
    rxHttp(0);
    F.wr_len = 0;
    sendAuth("wrong", 1);
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"code\":\"auth\""));
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
    TEST_ASSERT_EQUAL(4401, (s.p[0] << 8) | s.p[1]);
    TEST_ASSERT_EQUAL(4401, C.st.last_close);
    TEST_ASSERT_EQUAL(1, C.st.auth_fail);
    TEST_ASSERT_FALSE(alLockoutActive(&L, 0, 1));  // one failure recorded, not locked
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_lockout(void)
{
    openConn(0);
    for (int i = 0; i < 5; i++)
    {
        if (i)
            reopen(i * 100);
        rxHttp(i * 100);
        sendAuth("wrong", i * 100);
        TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    }
    reopen(600);
    rxHttp(600);
    F.wr_len = 0;
    sendAuth("secret", 600);  // right password but locked
    TEST_ASSERT_FALSE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(4429, C.st.last_close);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "locked"));
}

static void test_ok_carries_boot_id(void)
{
    openConn(0);
    AlConnInfo info = INFO;
    info.boot_id = 0xCAFEBABEu;
    rxHttp(0);
    uint8_t m[32];
    char hex[65], j[100], tmp[500];
    alAuthExpectedMac("secret", NONCE, m);
    hexLower(m, 32, hex);
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", hex);
    uint8_t b[400];
    alConnRx(&C, b, ctext(j, b), &info, &L, 5);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    Srv s;
    srvStart(&s, true);
    TEST_ASSERT_TRUE(srvNext(&s));  // chal
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"v\":2"));
    TEST_ASSERT_TRUE(srvNext(&s));
    snprintf(tmp, sizeof(tmp), "{\"t\":\"ok\",\"mtu\":257,\"caps\":[\"bye\",\"status\"],\"boot\":%u}", 0xCAFEBABEu);
    TEST_ASSERT_TRUE(srvTextHas(&s, tmp));
}

static void test_close_unchanged_bytes(void)
{
    // alConnClose output pinned byte for byte: bye text frame, then close frame 1001
    openConn(0);
    login(0);
    alConnClose(&C, 1001, "bye now");
    const char *j = "{\"t\":\"bye\",\"reason\":\"bye now\"}";
    uint8_t want[96];
    size_t n = 0;
    want[n++] = 0x81;
    want[n++] = (uint8_t)strlen(j);
    memcpy(want + n, j, strlen(j));
    n += strlen(j);
    want[n++] = 0x88;
    want[n++] = 0x02;
    want[n++] = 0x03;
    want[n++] = 0xe9;
    TEST_ASSERT_EQUAL_UINT32(n, F.wr_len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, F.wr, n);
}

static void test_close_ex_bye_fields_and_code(void)
{
    openConn(0);
    login(0);
    alConnCloseEx(&C, 4409, "takeover", 30, "DK5EN-9", "192.168.1.7");
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "{\"t\":\"bye\",\"reason\":\"takeover\",\"back\":30,\"by\":\"DK5EN-9\",\"ip\":\"192.168.1.7\"}"));
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
    TEST_ASSERT_EQUAL(4409, (s.p[0] << 8) | s.p[1]);
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_EQUAL(4409, C.st.last_close);
    TEST_ASSERT_EQUAL(0, F.violations);
    // reserved code: nothing on the wire
    openConn(0);
    login(0);
    alConnCloseEx(&C, 1006, "dead", 5, "X", "1.1.1.1");
    TEST_ASSERT_EQUAL(0, F.wr_len);
    // before login: no bye, close frame only
    openConn(0);
    rxHttp(0);
    F.wr_len = 0;
    alConnCloseEx(&C, 1001, "x", 5, "X", "1.1.1.1");
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
}

static void test_lockout_per_peer_ip(void)
{
    openConn(0);
    C.peer_ip = 0x0A000001u;
    for (int i = 0; i < 5; i++)
    {
        if (i)
        {
            reopen(i * 100);
            C.peer_ip = 0x0A000001u;
        }
        rxHttp(i * 100);
        sendAuth("wrong", i * 100);
    }
    // same IP is locked even with the right password
    reopen(600);
    C.peer_ip = 0x0A000001u;
    rxHttp(600);
    sendAuth("secret", 600);
    TEST_ASSERT_FALSE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(4429, C.st.last_close);
    // another IP logs in
    reopen(700);
    C.peer_ip = 0x0A000002u;
    rxHttp(700);
    sendAuth("secret", 700);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    // alConnOpen resets peer_ip to 0 (unknown)
    reopen(800);
    TEST_ASSERT_EQUAL_UINT32(0, C.peer_ip);
}

static void test_binary_before_login(void)
{
    openConn(0);
    rxHttp(0);
    uint8_t p[2] = {1, 2}, b[16];
    rx(b, cframe(AL_OP_BIN, p, 2, b), 1);
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    TEST_ASSERT_EQUAL(4401, C.st.last_close);
    TEST_ASSERT_EQUAL(0, F.frames);
}

static void test_empty_password(void)
{
    openConn(0);
    AlConnInfo e = {"A", "f", "h", "   "};
    rxHttp(0);
    uint8_t m[32] = {0}, b[200];
    char hex[65], j[100];
    hexLower(m, 32, hex);
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", hex);
    alConnRx(&C, b, ctext(j, b), &e, &L, 1);
    TEST_ASSERT_EQUAL(4403, C.st.last_close);
    TEST_ASSERT_EQUAL_UINT32(0, alLockoutRemainingMs(&L, 0, 1));
}

static void test_login_timeout(void)
{
    openConn(100);
    alConnPoll(&C, 100 + APPLINK_LOGIN_TIMEOUT_MS - 1);
    TEST_ASSERT_TRUE(alConnActive(&C));
    alConnPoll(&C, 100 + APPLINK_LOGIN_TIMEOUT_MS);
    TEST_ASSERT_FALSE(alConnActive(&C));
    TEST_ASSERT_EQUAL(4408, C.st.last_close);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    // also in the CHAL phase, with a close frame
    openConn(0);
    rxHttp(0);
    F.wr_len = 0;
    alConnPoll(&C, APPLINK_LOGIN_TIMEOUT_MS);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
    TEST_ASSERT_EQUAL(4408, (s.p[0] << 8) | s.p[1]);
}

static void test_silence_and_hb(void)
{
    openConn(0);
    login(0);
    alConnPoll(&C, APPLINK_HB_INTERVAL_MS - 1);
    TEST_ASSERT_EQUAL(0, F.wr_len);
    alConnPoll(&C, APPLINK_HB_INTERVAL_MS);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "{\"t\":\"hb\"}"));
    // answering hb keeps the session alive
    rxText("{\"t\":\"hb\"}", 20000);
    alConnPoll(&C, 30000);
    alConnPoll(&C, 20000 + APPLINK_SILENCE_MS - 1);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    alConnPoll(&C, 20000 + APPLINK_SILENCE_MS);
    TEST_ASSERT_FALSE(alConnActive(&C));
    TEST_ASSERT_EQUAL(4408, C.st.last_close);
    TEST_ASSERT_TRUE(F.closed_was_authed);
}

static void test_ping_pong(void)
{
    openConn(0);
    login(0);
    uint8_t p[3] = {'a', 'b', 'c'}, b[32];
    rx(b, cframe(AL_OP_PING, p, 3, b), 1);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_PONG, s.op);
    TEST_ASSERT_EQUAL(3, s.n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(p, s.p, 3);
    rx(b, cframe(AL_OP_PONG, p, 3, b), 2);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
}

static void test_client_close(void)
{
    openConn(0);
    login(0);
    uint8_t p[2] = {0x03, 0xe8}, b[16];  // 1000
    rx(b, cframe(AL_OP_CLOSE, p, 2, b), 1);
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
    TEST_ASSERT_EQUAL(1000, (s.p[0] << 8) | s.p[1]);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_TRUE(F.closed_was_authed);
    TEST_ASSERT_FALSE(alConnActive(&C));
}

static void test_send_frame(void)
{
    openConn(0);
    uint8_t fr[100];
    memset(fr, 7, sizeof(fr));
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrame(&C, fr, 100, 0));
    rxHttp(0);
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrame(&C, fr, 100, 0));
    sendAuth("secret", 0);
    F.wr_len = 0;
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, fr, 100, 0));
    TEST_ASSERT_EQUAL(102, F.wr_len);
    TEST_ASSERT_EQUAL(1, C.st.frames_out);
    // would-block: fill the buffer
    F.budget = 0;
    int sent = 0;
    while (alConnSendFrame(&C, fr, 100, 0) == BLE_SEND_SENT)
        sent++;
    TEST_ASSERT_EQUAL(5, sent);  // 5 * 102 = 510 fits in 512, a sixth does not
    TEST_ASSERT_EQUAL(1, C.st.busy);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    F.budget = -1;
    alConnPoll(&C, 1);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, fr, 100, 1));
}

static void test_partial_write_pong_pending(void)
{
    openConn(0);
    login(0);
    uint8_t fr[200], b[32], p[1] = {9};
    memset(fr, 1, sizeof(fr));
    F.budget = 0;
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, fr, 200, 0));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, fr, 200, 0));  // 408 queued
    rx(b, cframe(AL_OP_PING, p, 1, b), 1);                              // pong (3 B) fits
    F.budget = 5;
    alConnPoll(&C, 2);
    F.budget = -1;
    alConnPoll(&C, 3);
    TEST_ASSERT_EQUAL(204 + 204 + 3, F.wr_len);
}

static void test_io_dead(void)
{
    openConn(0);
    login(0);
    F.dead = true;
    uint8_t fr[10] = {0};
    alConnSendFrame(&C, fr, 10, 0);
    TEST_ASSERT_FALSE(alConnActive(&C));
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_TRUE(F.closed_was_authed);
    TEST_ASSERT_EQUAL(0, F.wr_len);  // no close frame
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_close_reserved_code_sends_no_close_frame(void)
{
    // RFC 6455 7.4.1: 1005/1006/1015 must never be sent on the wire. The glue
    // uses 1006 for a dead socket: the engine closes without writing anything.
    openConn(0);
    login(0);
    size_t w = F.wr_len;
    alConnClose(&C, 1006, "dead");
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    TEST_ASSERT_EQUAL(w, F.wr_len);
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_EQUAL(1006, C.st.last_close);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_close_idempotent_no_callbacks_after(void)
{
    openConn(0);
    login(0);
    alConnClose(&C, 1001, "bye now");
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "\"t\":\"bye\",\"reason\":\"bye now\""));
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_EQUAL(AL_OP_CLOSE, s.op);
    TEST_ASSERT_EQUAL(1001, (s.p[0] << 8) | s.p[1]);
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    size_t w = F.wr_len;
    alConnClose(&C, 1000, NULL);
    uint8_t fr[4] = {0}, b[64];
    alConnPoll(&C, 99999999);
    rx(b, cframe(AL_OP_BIN, fr, 4, b), 5);
    rx((const uint8_t *)REQ, strlen(REQ), 5);
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrame(&C, fr, 4, 0));
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_EQUAL(w, F.wr_len);
    TEST_ASSERT_EQUAL(0, F.frames);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_close_inside_onframe_stops_rx_loop(void)
{
    // "--applink off via phone" / BLE takeover: the first onFrame closes the connection.
    // The second frame of the same rx call must not reach onFrame (io.close already ran).
    openConn(0);
    login(0);
    F.close_in_frame = 4409;
    uint8_t ph[4] = {0x04, 0x10, 0x20, 0x30}, b[128];
    size_t n = cframe(AL_OP_BIN, ph, 4, b);
    n += cframe(AL_OP_BIN, ph, 4, b + n);
    rx(b, n, 10);
    TEST_ASSERT_EQUAL(1, F.frames);
    TEST_ASSERT_EQUAL(ALC_IDLE, C.state);
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_TRUE(F.closed_was_authed);
    TEST_ASSERT_EQUAL(4409, C.st.last_close);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_rx_hold_stops_feeding_and_resumes(void)
{
    // A1: three binary frames in one read; rxHold = true after the first dispatch -> only frame 1 is delivered and
    // alConnRx reports its bytes; the glue feeds the remainder later, frame by frame.
    openConn(0);
    C.io.rxHold = frhold;
    login(0);
    uint8_t p1[4] = {0x04, 1, 2, 3}, p2[4] = {0x04, 4, 5, 6}, p3[4] = {0x04, 7, 8, 9}, b[128];
    size_t n1 = cframe(AL_OP_BIN, p1, 4, b);
    size_t n2 = cframe(AL_OP_BIN, p2, 4, b + n1);
    size_t n3 = cframe(AL_OP_BIN, p3, 4, b + n1 + n2);
    HOLD_AFTER_FIRST = true;
    int f0 = F.frames;
    size_t used = alConnRx(&C, b, n1 + n2 + n3, &INFO, &L, 10);
    TEST_ASSERT_EQUAL(f0 + 1, F.frames);
    TEST_ASSERT_EQUAL(n1, used);
    TEST_ASSERT_EQUAL(1, F.last_frame[1]);
    used = alConnRx(&C, b + n1, n2 + n3, &INFO, &L, 11);
    TEST_ASSERT_EQUAL(2, F.frames);
    TEST_ASSERT_EQUAL(n2, used);
    TEST_ASSERT_EQUAL(4, F.last_frame[1]);
    HOLD_AFTER_FIRST = false;
    used = alConnRx(&C, b + n1 + n2, n3, &INFO, &L, 12);
    TEST_ASSERT_EQUAL(3, F.frames);
    TEST_ASSERT_EQUAL(n3, used);
    TEST_ASSERT_EQUAL(7, F.last_frame[1]);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_rx_hold_null_delivers_all(void)
{
    openConn(0);
    login(0);
    uint8_t p[4] = {0x04, 1, 2, 3}, b[128];
    size_t n = cframe(AL_OP_BIN, p, 4, b);
    n += cframe(AL_OP_BIN, p, 4, b + n);
    n += cframe(AL_OP_BIN, p, 4, b + n);
    int f0 = F.frames;
    TEST_ASSERT_EQUAL(n, alConnRx(&C, b, n, &INFO, &L, 10));
    TEST_ASSERT_EQUAL(f0 + 3, F.frames);
}

static void test_io_dead_on_ok_flush_no_onauthed(void)
{
    // write dies exactly when the "ok" message is flushed: the connection is gone, so
    // onAuthed must not run (the glue would announce a session that does not exist)
    openConn(0);
    rxHttp(0);
    F.dead_on_ok = true;
    sendAuth("secret", 5);
    TEST_ASSERT_EQUAL(0, F.authed_calls);
    TEST_ASSERT_FALSE(alConnActive(&C));
    TEST_ASSERT_FALSE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(1, F.closes);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_EQUAL(0, F.violations);
}

static void test_io_dead_on_ok_flush_reports_not_authed(void)
{
    // same case, the glue's view: onAuthed never ran, so onClosed must say wasAuthed=false
    // (else the glue ends a phone session that was never started)
    openConn(0);
    rxHttp(0);
    F.dead_on_ok = true;
    sendAuth("secret", 5);
    TEST_ASSERT_EQUAL(1, F.closed_calls);
    TEST_ASSERT_FALSE(F.closed_was_authed);
}

static void test_millis_wrap(void)
{
    uint32_t t0 = 0xFFFFFFF0u;
    openConn(t0);
    login(t0);
    alConnPoll(&C, t0 + APPLINK_HB_INTERVAL_MS);  // wraps past 0
    Srv s;
    srvStart(&s, false);
    TEST_ASSERT_TRUE(srvNext(&s));
    TEST_ASSERT_TRUE(srvTextHas(&s, "hb"));
    alConnPoll(&C, t0 + APPLINK_SILENCE_MS - 1);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    alConnPoll(&C, t0 + APPLINK_SILENCE_MS);
    TEST_ASSERT_FALSE(alConnActive(&C));
    // login timeout across the wrap
    openConn(t0);
    alConnPoll(&C, t0 + APPLINK_LOGIN_TIMEOUT_MS - 1);
    TEST_ASSERT_TRUE(alConnActive(&C));
    alConnPoll(&C, t0 + APPLINK_LOGIN_TIMEOUT_MS);
    TEST_ASSERT_FALSE(alConnActive(&C));
}

static void test_decoder_error(void)
{
    openConn(0);
    login(0);
    uint8_t b[8] = {0x80 | 0x3, 0x80, 0, 0, 0, 0};  // reserved opcode 3
    rx(b, 6, 1);
    TEST_ASSERT_FALSE(alConnActive(&C));
    TEST_ASSERT_EQUAL(1002, C.st.last_close);
}

// ---------------------------------------------------------------- resume
// server output as events: "T:<json>" for text, "B:<seq byte>" for binary; consumes F.wr
static std::vector<std::string> evs(void)
{
    std::vector<std::string> v;
    Srv s;
    srvStart(&s, false);
    while (srvNext(&s))
    {
        if (s.op == AL_OP_TEXT)
            v.push_back("T:" + std::string((const char *)s.p, s.n));
        else if (s.op == AL_OP_BIN)
            v.push_back("B:" + std::to_string((unsigned)s.p[0]) + "/" + std::to_string((unsigned)s.n));
    }
    F.wr_len = 0;
    return v;
}
static std::string sq(unsigned n) { return "T:{\"t\":\"sq\",\"n\":" + std::to_string(n) + "}"; }
static std::string bin(unsigned n, unsigned len = 100) { return "B:" + std::to_string(n) + "/" + std::to_string(len); }
static std::string gap(unsigned a, unsigned b) { return "T:{\"t\":\"gap\",\"from\":" + std::to_string(a) + ",\"to\":" + std::to_string(b) + "}"; }
static void sendResume(uint32_t boot, uint32_t last, uint32_t now = 1)
{
    char j[80];
    snprintf(j, sizeof(j), "{\"t\":\"resume\",\"boot\":%u,\"last\":%u}", (unsigned)boot, (unsigned)last);
    rxText(j, now);
}
static void expectEv(const std::vector<std::string> &want, const std::vector<std::string> &got)
{
    std::string w, g;
    for (auto &x : want)
        w += x + " ";
    for (auto &x : got)
        g += x + " ";
    TEST_ASSERT_EQUAL_STRING(w.c_str(), g.c_str());
}
static void pollAll(std::vector<std::string> &acc, int max, uint32_t t0 = 10)
{
    for (int i = 0; i < max; i++)
    {
        alConnPoll(&C, t0 + (uint32_t)i);
        auto e = evs();
        acc.insert(acc.end(), e.begin(), e.end());
    }
}
static const uint32_t BOOT = 0x1234;

static void test_resume_cap_only_with_history(void)
{
    openConn(0);
    rxHttp(0);
    sendAuth("secret", 0);
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "\"caps\":[\"bye\",\"status\"]"));
    TEST_ASSERT_NULL(strstr((const char *)F.wr, "resume"));
    histSet(1, 1, 100);
    openConn(0);
    rxHttp(0);
    sendAuth("secret", 0);
    TEST_ASSERT_NOT_NULL(strstr((const char *)F.wr, "\"caps\":[\"bye\",\"status\",\"resume\"]"));
}

static void test_no_tag_before_resume_tag_after(void)
{
    histSet(1, 1, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    memset(FR, 9, sizeof(FR));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 5, 0));
    expectEv({"B:9/100"}, evs());
    histSet(1, 6, 100);  // the live drain stands at 6 when the app resumes
    sendResume(BOOT, 5);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 6, 1));
    expectEv({sq(6), "B:9/100"}, evs());
    // seq 0 (command/config frames) and the legacy entry stay untagged
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 0, 1));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, FR, 100, 1));
    expectEv({"B:9/100", "B:9/100"}, evs());
}

static void test_tag_is_atomic(void)
{
    histSet(1, 1, 100);
    openConn(0);
    login(0);
    sendResume(0, 0);
    F.budget = 0;
    // 4 * (18 + 102) = 480 fit in 512; the fifth needs sq + frame together (120), neither goes out
    int sent = 0;
    while (alConnSendFrameSeq(&C, FR, 100, (uint32_t)(sent + 1), 0) == BLE_SEND_SENT)
        sent++;
    TEST_ASSERT_EQUAL(4, sent);
    TEST_ASSERT_EQUAL(1, C.st.busy);
    F.budget = -1;
    alConnPoll(&C, 1);
    expectEv({sq(1), "B:0/100", sq(2), "B:0/100", sq(3), "B:0/100", sq(4), "B:0/100"}, evs());
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 5, 2));
    expectEv({sq(5), "B:0/100"}, evs());
}

static void test_replay_missing_range(void)
{
    histSet(1, 11, 100);  // stored 1..10, live drain continues at 11
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 6);
    std::vector<std::string> got;
    pollAll(got, 4);
    // the first pump (inside the resume rx) already queued the first frames
    expectEv({sq(7), bin(7), sq(8), bin(8), sq(9), bin(9), sq(10), bin(10)}, got.empty() ? evs() : got);
}

static void test_replay_nothing_when_up_to_date(void)
{
    histSet(1, 11, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 10);
    alConnPoll(&C, 2);
    expectEv({}, evs());
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 11, 3));
    expectEv({sq(11), "B:0/100"}, evs());
    // last beyond live (app saw frames this boot never had): nothing either
    sendResume(BOOT, 500);
    alConnPoll(&C, 4);
    expectEv({}, evs());
}

static void test_boot_mismatch_replays_from_oldest(void)
{
    histSet(3, 6, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT + 1, 4);  // old boot: N := 0 -> from 1, but history starts at 3
    std::vector<std::string> got = evs();
    pollAll(got, 3);
    expectEv({gap(1, 2), sq(3), bin(3), sq(4), bin(4), sq(5), bin(5)}, got);
}

static void test_boot_zero_never_matches(void)
{
    histSet(1, 4, 100);
    INFO.boot_id = 0;  // node without boot id: a stale N cannot be trusted
    openConn(0);
    login(0);
    sendResume(0, 2);
    std::vector<std::string> got = evs();
    pollAll(got, 3);
    expectEv({sq(1), bin(1), sq(2), bin(2), sq(3), bin(3)}, got);
}

static void test_gap_when_n_below_oldest(void)
{
    histSet(5, 8, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 1);
    std::vector<std::string> got = evs();
    pollAll(got, 3);
    expectEv({gap(2, 4), sq(5), bin(5), sq(6), bin(6), sq(7), bin(7)}, got);
}

static void test_gap_whole_history_gone(void)
{
    histSet(9, 9, 100);  // empty history, live = 9: everything 3..8 is gone
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 2);
    std::vector<std::string> got = evs();
    pollAll(got, 2);
    expectEv({gap(3, 8)}, got);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 9, 3));  // replay over
}

static void test_eviction_during_replay_becomes_gap(void)
{
    histSet(1, 21, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    F.budget = 0;  // nothing leaves the node: the first pump fills the buffer only
    sendResume(BOOT, 0);
    F.budget = -1;
    alConnPoll(&C, 2);
    std::vector<std::string> got = evs();
    // 1..4 are out and 5..8 queued (4 pairs fit per fill); the ring drops 12..15 before they are fetched
    H.hole_from = 12;
    H.hole_to = 15;
    pollAll(got, 12);
    std::vector<std::string> want;
    for (unsigned n = 1; n <= 20; n++)
    {
        if (n == 12)
            want.push_back(gap(12, 15));
        if (n >= 12 && n <= 15)
            continue;
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    expectEv(want, got);
}

static void test_replay_spreads_over_polls_in_order(void)
{
    histSet(1, 21, 100);  // 20 frames * 129 B = 2580 B, buffer 512
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    F.budget = 0;
    sendResume(BOOT, 0);
    TEST_ASSERT_TRUE(C.out_len <= APPLINK_OUT_BUF);
    std::vector<std::string> got;
    int polls = 0, got_frames = 0;
    F.budget = -1;
    while (got_frames < 20 && polls < 40)
    {
        alConnPoll(&C, 10 + (uint32_t)polls);
        auto e = evs();
        for (auto &x : e)
            if (x[0] == 'B')
                got_frames++;
        got.insert(got.end(), e.begin(), e.end());
        polls++;
    }
    TEST_ASSERT_TRUE(polls >= 3);
    std::vector<std::string> want;
    for (unsigned n = 1; n <= 20; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    expectEv(want, got);
}

static void test_live_tagged_frame_waits_down_during_replay(void)
{
    histSet(1, 11, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    F.budget = 0;
    sendResume(BOOT, 0);
    // a tagged data frame waits behind the replay: DOWN = "not the frame's fault", the drain neither
    // counts a retry nor pops it
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrameSeq(&C, FR, 100, 11, 1));
    F.budget = -1;
    std::vector<std::string> got;
    int guard = 0;
    while (alConnSendFrameSeq(&C, FR, 100, 11, 5) == BLE_SEND_DOWN && guard++ < 30)
    {
        alConnPoll(&C, 10 + (uint32_t)guard);
        auto e = evs();
        got.insert(got.end(), e.begin(), e.end());
    }
    TEST_ASSERT_TRUE(guard < 30);
    auto e = evs();
    got.insert(got.end(), e.begin(), e.end());
    std::vector<std::string> want;
    for (unsigned n = 1; n <= 11; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n, 100));
    }
    // frame 11 was sent by the live path with FR (byte 0 = 0)
    want[21] = "B:0/100";
    expectEv(want, got);
}

// ---------------------------------------------------------------- resume: live path next to a replay
// sq numbers of an event list, in order; gaps counted separately
static std::vector<uint32_t> sqNums(const std::vector<std::string> &ev, int *gaps)
{
    std::vector<uint32_t> v;
    const std::string pre = "T:{\"t\":\"sq\",\"n\":";
    for (auto &x : ev)
    {
        if (x.compare(0, pre.size(), pre) == 0)
            v.push_back((uint32_t)strtoul(x.c_str() + pre.size(), NULL, 10));
        else if (x.compare(0, 11, "T:{\"t\":\"gap\"") == 0 && gaps)
            (*gaps)++;
    }
    return v;
}

// The decision table of blePhoneDrainCore for one tail frame: SENT pops, DOWN keeps it and counts
// nothing, BUSY counts against BLE_PHONE_MAX_RETRIES and drops the frame after the cap.
struct SimDrain
{
    uint32_t tail;
    unsigned fails, dropped;
};
static void simWindow(SimDrain *d, uint32_t pushed_live, uint32_t now)
{
    if (d->tail >= pushed_live)
        return;
    BlePhoneSend r = alConnSendFrameSeq(&C, FR, 100, d->tail, now);
    if (r == BLE_SEND_SENT)
    {
        d->tail++;
        d->fails = 0;
    }
    else if (r == BLE_SEND_BUSY && ++d->fails > BLE_PHONE_MAX_RETRIES)
    {
        d->tail++;
        d->fails = 0;
        d->dropped++;
    }
}

static void test_seq0_frame_goes_out_during_replay(void)
{
    histSet(1, 11, 100);  // replay 1..10, 4 pairs per fill
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 0);  // first fill queued and flushed, replay still running
    std::vector<std::string> got = evs();
    // command ring frames (config burst) are not history: they must not be held back
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrame(&C, FR, 50, 2));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 40, 0, 2));
    TEST_ASSERT_EQUAL(0, (int)C.st.busy);
    std::vector<std::string> e = evs();
    got.insert(got.end(), e.begin(), e.end());
    pollAll(got, 6, 3);
    std::vector<std::string> want;
    for (unsigned n = 1; n <= 4; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    want.push_back("B:0/50");
    want.push_back("B:0/40");
    for (unsigned n = 5; n <= 10; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    expectEv(want, got);
}

static void test_long_replay_with_arriving_frames_loses_nothing(void)
{
    histSet(1, 11, 100);  // 1..10 stored, the live drain stands at 11
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    F.budget = 65;  // slow link: one write budget per flush, two flushes per pass, about one frame pair (longer than the retry cap); writes split frames, so parse once at the end
    sendResume(BOOT, 0);
    SimDrain d = {11, 0, 0};
    for (int it = 0; it < 60; it++)
    {
        if (it < 30)
            H.live++;  // a producer frame per pass, the history keeps it
        F.budget = 65;
        alConnPoll(&C, 10 + (uint32_t)it);
        simWindow(&d, H.live, 10 + (uint32_t)it);
    }
    F.budget = -1;
    for (int it = 0; it < 30 && (d.tail < H.live || C.replay); it++)
    {
        alConnPoll(&C, 100 + (uint32_t)it);
        simWindow(&d, H.live, 100 + (uint32_t)it);
    }
    std::vector<std::string> got = evs();
    int gaps = 0;
    std::vector<uint32_t> nums = sqNums(got, &gaps);
    TEST_ASSERT_EQUAL(0, (int)d.dropped);
    TEST_ASSERT_EQUAL(0, gaps);
    TEST_ASSERT_EQUAL((int)(H.live - 1), (int)nums.size());
    for (size_t i = 0; i < nums.size(); i++)
        TEST_ASSERT_EQUAL((int)(i + 1), (int)nums[i]);  // strictly increasing, nothing skipped, nothing twice
    TEST_ASSERT_EQUAL((int)H.live, (int)d.tail);
}

// Advisor W2 N1: a tagged frame refused for a full output buffer (no replay running) must not burn the
// drain's retry budget (BUSY -> dropped after BLE_PHONE_MAX_RETRIES, re-sent only by a later replay or
// lost to eviction). DOWN keeps it unread; it goes out once the socket drains.
static void test_tagged_frame_on_full_buffer_is_down_not_busy(void)
{
    histSet(1, 1, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 0);
    F.budget = 0;
    uint32_t seq = 1;
    BlePhoneSend r;
    while ((r = alConnSendFrameSeq(&C, FR, 100, seq, 1)) == BLE_SEND_SENT)
        seq++;
    TEST_ASSERT_TRUE(seq > 1);
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, r);
    F.budget = -1;
    alConnPoll(&C, 2);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, seq, 3));
}

static void test_unread_eviction_between_sends_becomes_gap(void)
{
    histSet(1, 1, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 0);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 1, 1));
    expectEv({sq(1), "B:0/100"}, evs());
    // 2..4 were evicted unread; the drain now offers 5. Not sent, not counted, not popped.
    histSet(5, 5, 100);
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrameSeq(&C, FR, 100, 5, 2));
    TEST_ASSERT_EQUAL(0, (int)C.st.busy);
    std::vector<std::string> got;
    pollAll(got, 3);
    expectEv({gap(2, 4)}, got);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 5, 6));
    expectEv({sq(5), "B:0/100"}, evs());
    // 6 evicted, 7 and 8 still in the history, the drain offers 9: gap for exactly 6, then 7 and 8
    histSet(7, 9, 100);
    TEST_ASSERT_EQUAL(BLE_SEND_DOWN, alConnSendFrameSeq(&C, FR, 100, 9, 7));
    got.clear();
    pollAll(got, 4, 8);
    expectEv({gap(6, 6), sq(7), bin(7), sq(8), bin(8)}, got);
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 9, 12));
    expectEv({sq(9), "B:0/100"}, evs());
}

static void test_live_frame_the_replay_delivered_is_a_duplicate(void)
{
    histSet(1, 6, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 0);
    std::vector<std::string> got = evs();
    pollAll(got, 3);
    std::vector<std::string> want;
    for (unsigned n = 1; n <= 5; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    expectEv(want, got);
    // the drain offers a frame below the live bound again (its replay copy is out): report it sent so
    // the drain pops it, put nothing on the wire
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 3, 5));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 5, 5));
    expectEv({}, evs());
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 6, 6));
    expectEv({sq(6), "B:0/100"}, evs());
}

static void test_resume_without_history_ignored(void)
{
    openConn(0);  // no history callbacks
    login(0);
    sendResume(0, 0);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 3, 1));
    expectEv({"B:0/100"}, evs());
}

static void test_resume_before_ok_ignored(void)
{
    histSet(1, 5, 100);
    openConn(0);
    rxHttp(0);
    sendResume(0, 0);  // before login: ignored like any text that is not auth
    TEST_ASSERT_TRUE(alConnActive(&C));
    F.wr_len = 0;
    sendAuth("secret", 0);
    F.wr_len = 0;
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 3, 1));
    expectEv({"B:0/100"}, evs());
}

static void test_malformed_resume_ignored(void)
{
    histSet(1, 5, 100);
    openConn(0);
    login(0);
    rxText("{\"t\":\"resume\",\"boot\":1}", 1);
    rxText("{\"t\":\"resume\",\"boot\":-1,\"last\":0}", 1);
    rxText("{\"t\":\"resume\",\"boot\":1,\"last\":\"x\"}", 1);
    rxText("{\"t\":\"resume\",\"boot\":1,\"last\":99999999999}", 1);
    alConnPoll(&C, 2);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(0, H.calls);
    expectEv({}, evs());
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 3, 3));
    expectEv({"B:0/100"}, evs());  // still untagged
}

static void test_second_resume_restarts(void)
{
    histSet(1, 21, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    F.budget = 0;
    sendResume(BOOT, 0);
    F.budget = -1;
    alConnPoll(&C, 2);
    std::vector<std::string> got = evs();  // first frames of the replay from 1
    TEST_ASSERT_TRUE(got.size() >= 2);
    sendResume(BOOT, 15, 3);               // restart from 16
    got = evs();
    pollAll(got, 6);
    // after the restart nothing below 16 appears (the first replay's tail is gone) and 16..20 come in order
    std::vector<std::string> want;
    for (unsigned n = 16; n <= 20; n++)
    {
        want.push_back(sq(n));
        want.push_back(bin(n));
    }
    expectEv(want, got);
    // and the live path is free again
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 21, 20));
}

static void test_sent_then_died_is_replayed(void)
{
    histSet(1, 1, 100);
    INFO.boot_id = BOOT;
    openConn(0);
    login(0);
    sendResume(BOOT, 0);
    F.wr_len = 0;
    for (uint32_t s = 1; s <= 4; s++)
        TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, s, s));
    evs();
    // frame 5: counted as sent, then the write fails
    F.dead = true;
    TEST_ASSERT_EQUAL(BLE_SEND_SENT, alConnSendFrameSeq(&C, FR, 100, 5, 5));
    TEST_ASSERT_FALSE(alConnActive(&C));
    // new session: the app saw 4 (5 never arrived). The history holds 1..5, live = 6.
    histSet(1, 6, 100);
    reopen(100);
    login(100);
    sendResume(BOOT, 4, 101);
    std::vector<std::string> got = evs();
    pollAll(got, 2, 102);
    expectEv({sq(5), bin(5)}, got);
}

static void test_alok_bound_fits_handle_auth_buffer(void)
{
    histSet(1, 1, 100);
    INFO.boot_id = 0xFFFFFFFFu;
    openConn(0);
    rxHttp(0);
    sendAuth("secret", 0);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    char t[96];
    size_t n = alAuthOkJson(APPLINK_MAX_OUT, 0xFFFFFFFFu, true, t, sizeof(t));
    TEST_ASSERT_TRUE(n > 0 && n < sizeof(t));
    n = alAuthOkJson(65535, 0xFFFFFFFFu, true, t, sizeof(t));
    TEST_ASSERT_TRUE(n > 0 && n < sizeof(t));
}


// ---------------------------------------------------------------- APPLINK-LOG-01
static void test_event_login_ok(void)
{
    openConn(0);
    rxHttp(0);
    sendAuth("secret", 0);
    TEST_ASSERT_EQUAL(1, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_LOGIN_OK, EV.ev[0]);
}
static void test_event_login_fail(void)
{
    openConn(0);
    rxHttp(0);
    sendAuth("wrong", 0);
    TEST_ASSERT_EQUAL(1, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_LOGIN_FAIL, EV.ev[0]);
}
static void test_event_lockout_on_fifth_failure_once(void)
{
    openConn(0);
    for (int i = 0; i < 5; i++)
    {
        if (i)
            reopen(i * 100);
        rxHttp(i * 100);
        sendAuth("wrong", i * 100);
    }
    int fails = 0, locked = 0;
    for (int i = 0; i < EV.n; i++)
    {
        fails += EV.ev[i] == AL_EV_LOGIN_FAIL;
        locked += EV.ev[i] == AL_EV_LOCKED_NOW;
    }
    TEST_ASSERT_EQUAL(5, fails);
    TEST_ASSERT_EQUAL(1, locked);
    TEST_ASSERT_EQUAL(AL_EV_LOCKED_NOW, EV.ev[EV.n - 1]);  // after the 5th failure, not before
    TEST_ASSERT_EQUAL_UINT32(0, EV.arg[EV.n - 1]);         // per address, not global
}
// one failed login from ip at now (same lockout table)
static void failFrom(uint32_t ip, uint32_t now)
{
    reopen(now);
    C.peer_ip = ip;
    rxHttp(now);
    sendAuth("wrong", now);
}
// the 20th failure from all addresses locks every address: arg 1, no address reached its own 5
static void test_event_lockout_global_arg(void)
{
    openConn(0);
    uint32_t t = 0;
    for (int k = 0; k < 5; k++)
        for (int j = 0; j < 4; j++)
        {
            if (k == 4 && j == 3)
                memset(&EV, 0, sizeof(EV));
            failFrom(0x0A000010u + (uint32_t)k, t += 100);
        }
    TEST_ASSERT_EQUAL(2, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_LOGIN_FAIL, EV.ev[0]);
    TEST_ASSERT_EQUAL(AL_EV_LOCKED_NOW, EV.ev[1]);
    TEST_ASSERT_EQUAL_UINT32(1, EV.arg[1]);
}
// the 20th failure is also this address's 5th: the global lock wins (every address is locked now)
static void test_event_lockout_combined_reports_global(void)
{
    openConn(0);
    uint32_t t = 0;
    for (int k = 0; k < 5; k++)
        for (int j = 0; j < 3; j++)
            failFrom(0x0A000010u + (uint32_t)k, t += 100);   // 15, no address at 5
    for (int j = 0; j < 5; j++)
    {
        if (j == 4)
            memset(&EV, 0, sizeof(EV));
        failFrom(0x0A000099u, t += 100);                     // 16..20, the 20th is its 5th
    }
    TEST_ASSERT_EQUAL(2, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_LOCKED_NOW, EV.ev[1]);
    TEST_ASSERT_EQUAL_UINT32(1, EV.arg[1]);
}
static void test_event_refused_locked_carries_ms_left(void)
{
    openConn(0);
    for (int i = 0; i < 5; i++)
    {
        if (i)
            reopen(i * 100);
        rxHttp(i * 100);
        sendAuth("wrong", i * 100);
    }
    memset(&EV, 0, sizeof(EV));
    reopen(10400);
    rxHttp(10400);
    sendAuth("secret", 10400);
    TEST_ASSERT_EQUAL(1, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_REFUSED_LOCKED, EV.ev[0]);
    TEST_ASSERT_EQUAL_UINT32(APPLINK_LOCK_MS - 10000, EV.arg[0]);  // lock started at the 5th failure (t=400)
}
static void test_event_refused_disabled(void)
{
    openConn(0);
    AlConnInfo e = {"A", "f", "h", ""};
    rxHttp(0);
    uint8_t m[32] = {0}, b[200];
    char hex[65], j[100];
    hexLower(m, 32, hex);
    snprintf(j, sizeof(j), "{\"t\":\"auth\",\"mac\":\"%s\"}", hex);
    alConnRx(&C, b, ctext(j, b), &e, &L, 1);
    TEST_ASSERT_EQUAL(1, EV.n);
    TEST_ASSERT_EQUAL(AL_EV_REFUSED_DISABLED, EV.ev[0]);
}
static void test_event_null_callback_is_safe(void)
{
    EV_ON = false;
    openConn(0);
    rxHttp(0);
    sendAuth("wrong", 0);
    TEST_ASSERT_EQUAL(4401, C.st.last_close);
    reopen(10);
    rxHttp(10);
    sendAuth("secret", 10);
    TEST_ASSERT_TRUE(alConnAuthed(&C));
    TEST_ASSERT_EQUAL(0, EV.n);
}
// The lines written since the last call, without "~1 <uptime> <number> ".
static std::string logged(void)
{
    std::string out, all = Serial.captured();
    Serial.clear();
    for (size_t at = 0, end; (end = all.find('\n', at)) != std::string::npos; at = end + 1)
    {
        size_t k = at;
        for (int i = 0; i < 3; i++)
            k = all.find(' ', k) + 1;
        out += (out.empty() ? "" : "|") + all.substr(k, end - k);
    }
    return out;
}
static void test_log_formats(void)
{
    logged();
    alLogLoginOk("192.168.1.20");
    TEST_ASSERT_EQUAL_STRING("I app.state to=auth if=lan ip=192.168.1.20", logged().c_str());
    alLogLoginFail("192.168.1.20");
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=bad_pw ip=192.168.1.20", logged().c_str());
    alLogLockout("192.168.1.20", false);
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=lockout ip=192.168.1.20 wait_s=60 n=5", logged().c_str());
    alLogLockout("192.168.1.20", true);
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=lockout wait_s=60 n=20", logged().c_str());
    alLogRefusedDisabled("192.168.1.20");
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=no_pw ip=192.168.1.20", logged().c_str());
    alLogTakeover("192.168.1.20", "192.168.1.21");
    TEST_ASSERT_EQUAL_STRING("I app.state to=taken if=lan ip=192.168.1.20 by=192.168.1.21", logged().c_str());
    alLogTakeover("192.168.1.20", NULL);
    TEST_ASSERT_EQUAL_STRING("I app.state to=taken if=lan by=ble ip=192.168.1.20", logged().c_str());
    alLogClosed("192.168.1.20", 4409);
    TEST_ASSERT_EQUAL_STRING("I app.state to=down if=lan ip=192.168.1.20 code=4409 why=takeover", logged().c_str());
    alLogClosed("192.168.1.20", 1000);
    TEST_ASSERT_EQUAL_STRING("I app.state to=down if=lan ip=192.168.1.20 code=1000", logged().c_str());
}
static void test_log_refusal_coalescing(void)
{
    AlRefuseLog r;
    alRefuseLogInit(&r);
    logged();
    alLogRefusedLocked(&r, "192.168.1.20", 42000, 1000);
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=locked ip=192.168.1.20 wait_s=42", logged().c_str());
    alLogRefusedLocked(&r, "192.168.1.20", 41000, 2000);
    alLogRefusedLocked(&r, "192.168.1.20", 40000, 3000);
    TEST_ASSERT_EQUAL_STRING("", logged().c_str());
    alLogRefusedLocked(&r, "192.168.1.20", 30000, 11000);
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=locked ip=192.168.1.20 wait_s=30 n=2", logged().c_str());
    alLogRefusedLocked(&r, "192.168.1.20", 10000, 30000);
    TEST_ASSERT_EQUAL_STRING("W app.auth_fail why=locked ip=192.168.1.20 wait_s=10", logged().c_str());
}

static void test_sizeof(void)
{
    char m[64];
    snprintf(m, sizeof(m), "sizeof(AlConn)=%u sizeof(AlLockout)=%u", (unsigned)sizeof(AlConn), (unsigned)sizeof(AlLockout));
    TEST_MESSAGE(m);
    printf("%s\n", m);
}

// P-0428 review: a failed mDNS start is retried after APPLINK_MDNS_RETRY_MS, not on every pass and not never.
static void test_mdns_refresh_retry_and_change(void)
{
    const AlMdnsPlan offUp = alMdnsPlan(false, false, true, false);
    const AlMdnsPlan onUp = alMdnsPlan(true, true, true, true);
    TEST_ASSERT_FALSE(alMdnsShouldRefresh(true, offUp, offUp, 1000, 0));        // applied, unchanged
    TEST_ASSERT_TRUE(alMdnsShouldRefresh(true, offUp, onUp, 1000, 0));          // al changed
    TEST_ASSERT_FALSE(alMdnsShouldRefresh(false, offUp, offUp, 1000, 5000));    // failed, retry not due
    TEST_ASSERT_TRUE(alMdnsShouldRefresh(false, offUp, offUp, 5000, 5000));     // failed, retry due
    TEST_ASSERT_TRUE(alMdnsShouldRefresh(false, offUp, offUp, 0x00000010u, 0xFFFFFFF0u));   // due across wrap
    TEST_ASSERT_FALSE(alMdnsShouldRefresh(false, offUp, offUp, 0xFFFFFFE0u, 0x00000010u));  // not due across wrap
}

// P-0428 bench 2026-12-10: --passwd / --applink off re-registered the service (browser Rmv/Add) with "al" unchanged.
// A registered service is only updated in place; the remove/re-add path runs only when that update fails.
static void test_mdns_refresh_updates_in_place_first(void)
{
    const std::string src = repo_slurp("src/esp32/applink_esp32.cpp");
    const size_t fn = src.find("void applinkMdnsRefresh()");
    TEST_ASSERT_TRUE(fn != std::string::npos);
    const size_t inplace = src.find("mdns_service_txt_item_set(\"_meshcom\", \"_tcp\", \"al\", av) == ESP_OK", fn);
    const size_t remove = src.find("mdns_service_remove(\"_meshcom\", \"_tcp\")", fn);
    TEST_ASSERT_TRUE(inplace != std::string::npos && remove != std::string::npos);
    TEST_ASSERT_TRUE_MESSAGE(inplace < remove, "in-place TXT update must come before the remove/re-add path");
    const std::string cond = src.substr(fn, inplace - fn);
    TEST_ASSERT_TRUE_MESSAGE(cond.find("s_mdnsPlan.al != plan.al") == std::string::npos,
                             "in-place update must not be limited to a changed al (unchanged al re-registered)");
}

static void test_mdns_plan_rows(void)
{
    for (int on = 0; on < 2; on++)
        for (int pw = 0; pw < 2; pw++)
            for (int net = 0; net < 2; net++)
                for (int lis = 0; lis < 2; lis++)
                {
                    AlMdnsPlan p = alMdnsPlan(on, pw, net, lis);
                    TEST_ASSERT_EQUAL(net != 0, p.advertise);
                    AlMdnsState want = !on ? AL_MDNS_OFF : !pw ? AL_MDNS_NOPW : lis ? AL_MDNS_ON : AL_MDNS_DOWN;
                    TEST_ASSERT_EQUAL((int)want, (int)p.al);
                }
    TEST_ASSERT_EQUAL_STRING("on", alMdnsStateText(AL_MDNS_ON));
    TEST_ASSERT_EQUAL_STRING("nopw", alMdnsStateText(AL_MDNS_NOPW));
    TEST_ASSERT_EQUAL_STRING("off", alMdnsStateText(AL_MDNS_OFF));
    TEST_ASSERT_EQUAL_STRING("down", alMdnsStateText(AL_MDNS_DOWN));
}

static void test_mdns_source_pins(void)
{
    std::string s = repo_slurp("src/esp32/applink_esp32.cpp");
    size_t r = s.find("void applinkMdnsRefresh()");
    size_t l = s.find("void applinkLoop()");
    TEST_ASSERT_TRUE(r != std::string::npos && l != std::string::npos);
    std::string refresh = s.substr(r, s.find("\nbool applinkSessionUp", r) - r);
    TEST_ASSERT_TRUE(s.find("return alMdnsPlan(bAPPLINK, s_pw[0] != 0, networkUp(), s_listen_fd >= 0)") != std::string::npos);
    TEST_ASSERT_TRUE(refresh.find("currentMdnsPlan()") != std::string::npos);
    TEST_ASSERT_TRUE(refresh.find("ka[] = \"al\"") != std::string::npos);
    TEST_ASSERT_TRUE(refresh.find("alMdnsStateText(") != std::string::npos);
    size_t adv = refresh.find("if (plan.advertise)");
    size_t end = refresh.find("MDNS.end()");
    TEST_ASSERT_TRUE(adv != std::string::npos && end != std::string::npos);
    TEST_ASSERT_TRUE(end > adv);
    TEST_ASSERT_TRUE(refresh.find("MDNS.end()", end + 1) == std::string::npos);
    // the advertise branch ends in a return before the not-advertise tail that holds MDNS.end()
    size_t ret = refresh.find("return;\n    }\n", adv);
    TEST_ASSERT_TRUE(ret != std::string::npos && ret < end);
    std::string loop = s.substr(l, 1500);
    size_t chk = loop.find("applinkMdnsRefresh()");
    size_t early = loop.find("if (!up)");
    TEST_ASSERT_TRUE(chk != std::string::npos && early != std::string::npos);
    TEST_ASSERT_TRUE(chk < early);
    TEST_ASSERT_TRUE(loop.find("currentMdnsPlan()") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_mdns_plan_rows);
    RUN_TEST(test_mdns_refresh_retry_and_change);
    RUN_TEST(test_mdns_refresh_updates_in_place_first);
    RUN_TEST(test_mdns_source_pins);
    RUN_TEST(test_event_login_ok);
    RUN_TEST(test_event_login_fail);
    RUN_TEST(test_event_lockout_on_fifth_failure_once);
    RUN_TEST(test_event_lockout_global_arg);
    RUN_TEST(test_event_lockout_combined_reports_global);
    RUN_TEST(test_event_refused_locked_carries_ms_left);
    RUN_TEST(test_event_refused_disabled);
    RUN_TEST(test_event_null_callback_is_safe);
    RUN_TEST(test_log_formats);
    RUN_TEST(test_log_refusal_coalescing);
    RUN_TEST(test_happy_path);
    RUN_TEST(test_http_one_byte_chunks);
    RUN_TEST(test_http_plus_ws_frame);
    RUN_TEST(test_bad_request);
    RUN_TEST(test_wrong_version_gets_426);
    RUN_TEST(test_wrong_mac);
    RUN_TEST(test_lockout);
    RUN_TEST(test_ok_carries_boot_id);
    RUN_TEST(test_close_unchanged_bytes);
    RUN_TEST(test_close_ex_bye_fields_and_code);
    RUN_TEST(test_lockout_per_peer_ip);
    RUN_TEST(test_binary_before_login);
    RUN_TEST(test_empty_password);
    RUN_TEST(test_login_timeout);
    RUN_TEST(test_silence_and_hb);
    RUN_TEST(test_ping_pong);
    RUN_TEST(test_client_close);
    RUN_TEST(test_send_frame);
    RUN_TEST(test_partial_write_pong_pending);
    RUN_TEST(test_io_dead);
    RUN_TEST(test_close_idempotent_no_callbacks_after);
    RUN_TEST(test_close_reserved_code_sends_no_close_frame);
    RUN_TEST(test_close_inside_onframe_stops_rx_loop);
    RUN_TEST(test_io_dead_on_ok_flush_no_onauthed);
    RUN_TEST(test_io_dead_on_ok_flush_reports_not_authed);
    RUN_TEST(test_millis_wrap);
    RUN_TEST(test_decoder_error);
    RUN_TEST(test_sizeof);
    RUN_TEST(test_resume_cap_only_with_history);
    RUN_TEST(test_no_tag_before_resume_tag_after);
    RUN_TEST(test_tag_is_atomic);
    RUN_TEST(test_replay_missing_range);
    RUN_TEST(test_replay_nothing_when_up_to_date);
    RUN_TEST(test_boot_mismatch_replays_from_oldest);
    RUN_TEST(test_boot_zero_never_matches);
    RUN_TEST(test_gap_when_n_below_oldest);
    RUN_TEST(test_gap_whole_history_gone);
    RUN_TEST(test_eviction_during_replay_becomes_gap);
    RUN_TEST(test_replay_spreads_over_polls_in_order);
    RUN_TEST(test_live_tagged_frame_waits_down_during_replay);
    RUN_TEST(test_seq0_frame_goes_out_during_replay);
    RUN_TEST(test_long_replay_with_arriving_frames_loses_nothing);
    RUN_TEST(test_tagged_frame_on_full_buffer_is_down_not_busy);
    RUN_TEST(test_unread_eviction_between_sends_becomes_gap);
    RUN_TEST(test_live_frame_the_replay_delivered_is_a_duplicate);
    RUN_TEST(test_resume_without_history_ignored);
    RUN_TEST(test_resume_before_ok_ignored);
    RUN_TEST(test_malformed_resume_ignored);
    RUN_TEST(test_rx_hold_stops_feeding_and_resumes);
    RUN_TEST(test_rx_hold_null_delivers_all);
    RUN_TEST(test_second_resume_restarts);
    RUN_TEST(test_sent_then_died_is_replayed);
    RUN_TEST(test_alok_bound_fits_handle_auth_buffer);
    return UNITY_END();
}
