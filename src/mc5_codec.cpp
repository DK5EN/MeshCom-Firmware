// MeshCom 5 frame encoder and decoder (campaign MC5-CODEC-01), format: docs/architecture/13-mc5-frame-format.md.
// One walk function per direction-neutral frame layout: Cur::f() writes v and returns it, or reads and ignores v.
// Fields are assigned only when reading, so the encoder never writes to its const input.
#include "mc5_codec.h"
#include "fnv1a.h"
#include <string.h>

namespace
{
constexpr uint32_t PW6 = 2565726409u; // 37^6: six base-37 places

struct Cur
{
    uint8_t *p; // read mode: the input, never written
    uint32_t pos, lim; // bits
    int err;           // first error, sticky
    bool wr;

    void fail(int e)
    {
        if (!err)
            err = e;
    }

    uint32_t f(uint32_t v, uint8_t n)
    {
        if (err)
            return 0;
        if (pos + n > lim)
        {
            fail(MC5_E_LENGTH);
            return 0;
        }
        if (wr && n < 32 && (v >> n))
        {
            fail(MC5_E_RANGE);
            return 0;
        }
        uint32_t r = 0;
        for (uint8_t i = 0; i < n; i++, pos++)
        {
            uint8_t m = (uint8_t)(0x80 >> (pos & 7));
            uint32_t b = (v >> (n - 1 - i)) & 1;
            if (wr)
            {
                if (b)
                    p[pos >> 3] |= m;
            }
            else
                b = (p[pos >> 3] & m) != 0;
            r = (r << 1) | b;
        }
        return r;
    }

    template <class T> void F(T &x, uint8_t n)
    {
        uint32_t u = f((uint32_t)x, n);
        if (!wr)
            x = (T)u;
    }

    // signed with transmitted offset
    template <class T> void S(T &x, uint8_t n, uint32_t off)
    {
        uint32_t u = f((uint32_t)x + off, n); // below -off: wraps, then too wide for n bits
        if (!wr)
            x = (T)(int32_t)(u - off);
    }

    void pad()
    {
        if (f(0, (8 - (pos & 7)) & 7))
            fail(MC5_E_RANGE);
    }

    void bytes(const uint8_t *&q, uint32_t n)
    {
        if (err || !n)
            return;
        if (pos + n * 8 > lim)
            return fail(MC5_E_LENGTH);
        if (wr)
        {
            if (!q)
                return fail(MC5_E_RANGE);
            memcpy(p + (pos >> 3), q, n);
        }
        else
            q = p + (pos >> 3);
        pos += n * 8;
    }
};

uint8_t cv(uint8_t c) // 0-9, A-Z = 0..35, '-' = 36, else 0xFF
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c == '-' ? 36 : 0xFF;
}

char ch(uint32_t v)
{
    return (char)(v < 10 ? '0' + v : v < 36 ? 'A' + v - 10 : '-');
}

bool isDig(char c)
{
    return c >= '0' && c <= '9';
}

// true when a callsign slot could carry the name: 1-6 of A-Z0-9, optional '-' and 1 or 2 digits
bool fitsCall(const char *s)
{
    uint8_t i = 0;
    while (s[i] && s[i] != '-')
        i++;
    if (i < 1 || i > 6)
        return false;
    if (!s[i])
        return true;
    uint8_t n = 0;
    while (isDig(s[i + 1 + n]))
        n++;
    return (n == 1 || n == 2) && !s[i + 1 + n];
}

// Optional position fields in wire order: bits and offset. R, V, Y and K are handled beside it.
const uint8_t FBITS[MC5_F_COUNT] = {7, 18, 7, 14, 10, 12, 12, 14, 14, 17, 16, 0, 2, 14, 19, 8, 0, 8, 0};
const uint32_t FOFF[MC5_F_COUNT] = {0, 4000, 0, 0, 0, 550, 550, 500, 0, 0, 0, 0, 0, 0, 262144, 0, 0, 0, 0};

void header(Cur &c, Mc5Frame &f)
{
    for (uint8_t i = 0; !c.err; i++)
    {
        uint32_t b = c.f(c.wr ? (f.call[i] ? (uint8_t)f.call[i] : 0x80u + f.ssid) : 0, 8);
        if (c.wr ? !f.call[i] : (b >> 7))
        {
            if (!i || (b & 0x7F) > 110)
                c.fail(MC5_E_RANGE);
            else if (!c.wr)
                f.ssid = b & 0x7F;
            break;
        }
        if (i > 8 || cv(b) > 35)
            c.fail(MC5_E_RANGE);
        else if (!c.wr)
            f.call[i] = (char)b;
    }
    c.F(f.id, 32);
    c.F(f.server, 1);
    c.F(f.track, 1);
    c.F(f.mesh, 1);
    c.F(f.offline, 1);
    c.F(f.targeted, 1);
    c.F(f.hop, f.targeted ? 4 : 3);
    c.F(f.prio, 2);
    c.F(f.relayCount, 4);
    if (f.targeted && f.hop > f.relayCount)
        c.fail(MC5_E_RANGE);
    for (uint8_t i = 0; i < f.relayCount && !c.err; i++)
        c.F(f.relay[i], 16);
}

void dest(Cur &c, Mc5Frame &f)
{
    if (f.destKind > MC5_TO_SERVICE && c.wr)
        c.fail(MC5_E_RANGE);
    uint32_t k = c.f(f.destKind > 3 ? 3 : f.destKind, 2);
    if (k == 3)
        k += c.f(f.destKind == MC5_TO_SERVICE, 1);
    if (!c.wr)
        f.destKind = (uint8_t)k;
    if (k == MC5_TO_GROUP)
    {
        c.F(f.destGroup, 17);
        if (!f.destGroup)
            c.fail(MC5_E_RANGE);
    }
    else if (k == MC5_TO_CALL)
    {
        uint32_t v = 0;
        uint8_t i = 0;
        if (c.wr)
        {
            for (; i < 6 && f.destName[i]; i++)
            {
                uint32_t d = cv((uint8_t)f.destName[i]) + 1u;
                if (d > 36)
                    c.fail(MC5_E_RANGE);
                v = v * 37 + d;
            }
            if (f.destName[i])
                c.fail(MC5_E_RANGE);
            for (uint8_t j = i; j < 6; j++)
                v *= 37;
        }
        v = c.f(v, 32);
        uint8_t d[6];
        if (v >= PW6 || !v)
            c.fail(MC5_E_RANGE);
        for (int j = 5; j >= 0; j--, v /= 37)
            d[j] = (uint8_t)(v % 37);
        for (uint8_t j = 0, e = 0; j < 6 && !c.err; j++)
        {
            e |= !d[j];
            if ((e && d[j]) || !d[0])
                c.fail(MC5_E_RANGE);
            else if (!c.wr && d[j])
                f.destName[j] = ch(d[j] - 1u);
        }
        c.F(f.destSsid, 7);
        if (f.destSsid > 110)
            c.fail(MC5_E_RANGE);
    }
    else if (k > MC5_TO_CALL)
    {
        uint8_t n = 0;
        while (c.wr && n < 16 && f.destName[n])
            n++;
        n = (uint8_t)c.f(n, 4);
        if (!n)
            c.fail(MC5_E_RANGE);
        for (uint8_t j = 0; j < n && !c.err; j++)
        {
            uint32_t v = c.f(cv((uint8_t)f.destName[j]), 6);
            if (v > 36)
                c.fail(MC5_E_RANGE);
            else if (!c.wr)
                f.destName[j] = ch(v);
        }
        if (k == MC5_TO_SERVICE && !c.err && fitsCall(f.destName))
            c.fail(MC5_E_RANGE);
    }
}

// width code (bytes - 1) of the smallest signed width that holds v
uint32_t widthOf(int32_t v)
{
    return v >= -128 && v < 128 ? 0 : v >= -32768 && v < 32768 ? 1 : v >= -8388608 && v < 8388608 ? 2 : 3;
}

void position(Cur &c, Mc5Frame &f)
{
    c.S(f.lat, 21, 540000);
    c.S(f.lon, 22, 1080000);
    if ((uint32_t)f.lat + 540000u > 1080000u || (uint32_t)f.lon + 1080000u > 2160000u)
        c.fail(MC5_E_RANGE);
    if (c.f(!(f.symTable == '/' && f.symbol == '#'), 1))
    {
        c.F(f.symTable, 8);
        c.F(f.symbol, 8);
        if (f.symTable < 0x21 || f.symTable > 0x7E || f.symbol < 0x21 || f.symbol > 0x7E ||
            (f.symTable == '/' && f.symbol == '#'))
            c.fail(MC5_E_RANGE);
    }
    else if (!c.wr)
    {
        f.symTable = '/';
        f.symbol = '#';
    }
    c.F(f.commentLen, 5);
    c.F(f.nameLen, 5);
    if (c.wr && (f.present >> 19))
        c.fail(MC5_E_RANGE);
    uint32_t pr = 0;
    for (uint8_t i = 0; i < MC5_F_COUNT; i++)
        pr |= c.f((f.present >> i) & 1, 1) << i;
    if (!c.wr)
        f.present = pr;
    bool more = c.f(f.extraCount > 0, 1); // the 20th flag
    for (uint8_t i = 0; i < MC5_F_COUNT; i++)
    {
        int32_t &v = f.val[i];
        if (!((pr >> i) & 1) || c.err)
            continue;
        if (i == MC5_F_MOVE)
        {
            uint32_t course = c.f((uint32_t)v >> 10, 9);
            uint32_t speed = c.f((uint32_t)v & 1023, 10);
            if (course > 359)
                c.fail(MC5_E_RANGE);
            if (!c.wr)
                v = (int32_t)(course << 10 | speed);
        }
        else if (i == MC5_F_GROUPS)
        {
            uint32_t n = c.f((uint32_t)v - 1, 3) + 1;
            if (n > MC5_GROUPS_MAX)
                c.fail(MC5_E_RANGE);
            if (!c.wr)
                v = (int32_t)n;
            for (uint8_t j = 0; j < n && !c.err; j++)
            {
                c.F(f.group[j], 17);
                if (!f.group[j])
                    c.fail(MC5_E_RANGE);
            }
        }
        else if (i == MC5_F_VER)
        {
            c.F(v, 2);
            if (!v)
                c.fail(MC5_E_RANGE);
        }
        else if (FBITS[i])
            c.S(v, FBITS[i], FOFF[i]);
    }
    if (!more || c.err)
        return;
    // further values: count, then number, width code (bytes - 1) and two's complement value each
    uint8_t n = (uint8_t)c.f(f.extraCount, 4), prev = 0;
    if (!n)
        c.fail(MC5_E_RANGE);
    if (!c.wr)
        f.extraCount = n;
    for (uint8_t i = 0; i < n && !c.err; i++)
    {
        Mc5Extra &x = f.extra[i];
        c.F(x.no, 6);
        if (x.no <= prev)
            c.fail(MC5_E_RANGE);
        prev = x.no;
        uint32_t w = c.f(c.wr ? widthOf(x.val) : 0, 2), bits = 8 * (w + 1);
        uint32_t u = c.f((uint32_t)x.val & (0xFFFFFFFFu >> (32 - bits)), (uint8_t)bits);
        int32_t v = (int32_t)(u << (32 - bits)) >> (32 - bits);
        if (widthOf(v) != w)
            c.fail(MC5_E_RANGE); // not the smallest width: another encoding of the same value
        if (!c.wr)
            x.val = v;
    }
}

void hey(Cur &c, Mc5Frame &f)
{
    c.F(f.gateway, 1);
    c.F(f.hw, 8);
    c.F(f.fw, 8);
    c.F(f.fwSub, 8);
    if (f.fwSub < 0x21 || f.fwSub > 0x7E)
        c.fail(MC5_E_RANGE);
    c.F(f.salt, 4);
    c.F(f.ncntKnown, 1);
    if (f.ncntKnown)
        c.F(f.ncnt, 7);
    c.F(f.reportCount, 4);
    for (uint8_t i = 0; i < f.reportCount && !c.err; i++)
    {
        Mc5Report &r = f.report[i];
        c.F(r.cntKnown, 1);
        if (r.cntKnown)
            c.F(r.cnt, 7);
        c.F(r.rssi, 8);
        c.S(r.snr, 6, 32);
    }
}

void hn(Cur &c, Mc5Frame &f)
{
    if (f.targeted || f.hop || f.relayCount)
        c.fail(MC5_E_RANGE);
    c.F(f.ncnt, 7);
    c.F(f.truncated, 1);
    c.F(f.heardCount, 4);
    if (f.heardCount > MC5_HN_MAX)
        c.fail(MC5_E_RANGE);
    for (uint8_t i = 0; i < f.heardCount && !c.err; i++)
    {
        c.F(f.heard[i].hash, 16);
        c.S(f.heard[i].snr, 8, 128);
        c.F(f.heard[i].collision, 1);
    }
}

// Type 24 after the header: padding (as every type 16..31, so a relay that knows no body still carries it), then bits, then the tag.
void rm(Cur &c, Mc5Frame &f)
{
    c.pad();
    dest(c, f);
    c.F(f.rmReply, 1);
    c.F(f.rmCtr, 32);
    c.F(f.rmCmd, 8);
    c.F(f.rmResult, 2);
    c.F(f.textKind, 2);
    if (!c.err && (f.destKind != MC5_TO_CALL || f.rmResult > 1 || (!f.rmReply && (!f.rmCmd || f.rmResult))))
        c.fail(MC5_E_RANGE);
    c.pad();
    for (uint8_t i = 0; i < 8; i++)
        c.F(f.rmTag[i], 8);
}

void walk(Cur &c, Mc5Frame &f)
{
    if (c.wr && f.type > 31)
        return c.fail(MC5_E_TYPE);
    uint32_t b = c.f(0x80u | f.type, 8);
    uint8_t t = b & 31;
    if (c.err)
        return;
    if ((b >> 5) != MC5_VERSION || (t > MC5_TEXT_PART && t < MC5_EXT_FIRST))
        return c.fail(MC5_E_TYPE);
    if (!c.wr)
        f.type = t;
    if (t == MC5_ACK)
    {
        c.F(f.hop, 3);
        c.F(f.id, 32);
    }
    else
    {
        header(c, f);
        if (t == MC5_TEXT || t == MC5_TEXT_ACK || t == MC5_TEXT_PART)
        {
            dest(c, f);
            if (t != MC5_TEXT_ACK)
            {
                if (f.destKind == MC5_TO_CALL || f.destKind == MC5_TO_SERVICE)
                {
                    c.F(f.ackRequest, 1);
                    if (f.ackRequest && (f.id & 0x3FF) > 999)
                        c.fail(MC5_E_RANGE);
                }
                else if (f.ackRequest)
                    c.fail(MC5_E_RANGE);
                c.F(f.textKind, 2);
                if (t == MC5_TEXT_PART)
                {
                    // part - 1 and total - 1: a 0 wraps in the encoder and is then too wide for 4 bits
                    uint32_t p = c.f(f.part - 1u, 4) + 1, n = c.f(f.total - 1u, 4) + 1;
                    if (!c.wr)
                        f.part = (uint8_t)p, f.total = (uint8_t)n;
                    if (n < 2 || p > n || (f.id & 0x3FF) > 999)
                        c.fail(MC5_E_RANGE);
                }
            }
            else
            {
                if (f.destKind != MC5_TO_CALL && f.destKind != MC5_TO_SERVICE)
                    c.fail(MC5_E_RANGE);
                c.F(f.rej, 1);
                c.F(f.ackNo, 10);
                if (f.ackNo > 999)
                    c.fail(MC5_E_RANGE);
            }
        }
        else if (t == MC5_POS)
            position(c, f);
        else if (t == MC5_HEY)
            hey(c, f);
        else if (t == MC5_HN)
            hn(c, f);
        else if (t == MC5_RM)
            rm(c, f);
    }
    c.pad();
    if (t == MC5_TEXT || t == MC5_TEXT_PART || t >= MC5_EXT_FIRST)
    {
        uint32_t n = c.wr ? f.textLen : (c.lim - c.pos) >> 3;
        if (n > MC5_TEXT_MAX ||
            (n == 0 && (t == MC5_TEXT_PART || ((t == MC5_TEXT || t == MC5_RM) && f.textKind) || (t == MC5_RM && f.rmReply))))
            c.fail(MC5_E_RANGE);
        if (!c.wr)
            f.textLen = (uint8_t)n;
        c.bytes(f.text, n);
    }
    else if (t == MC5_POS)
    {
        c.bytes(f.comment, f.commentLen);
        c.bytes(f.name, f.nameLen);
    }
    if (!c.wr && !c.err && c.pos != c.lim)
        c.fail(MC5_E_LENGTH);
}
} // namespace

int mc5Encode(const Mc5Frame &f, uint8_t *out, size_t cap)
{
    if (cap > MC5_FRAME_MAX)
        cap = MC5_FRAME_MAX;
    if (cap)
        memset(out, 0, cap);
    Cur c = {out, 0, (uint32_t)cap * 8, 0, true};
    walk(c, const_cast<Mc5Frame &>(f));
    return c.err ? c.err : (int)((c.pos + 7) >> 3);
}

int mc5Decode(const uint8_t *in, size_t len, Mc5Frame &f)
{
    memset(&f, 0, sizeof f);
    if (!len || len > MC5_FRAME_MAX)
        return MC5_E_LENGTH;
    Cur c = {const_cast<uint8_t *>(in), 0, (uint32_t)len * 8, 0, false};
    walk(c, f);
    return c.err;
}

bool mc5CallParse(const char *s, char base[10], uint8_t &ssid)
{
    uint8_t n = 0, code = 0;
    while (n < 10 && cv((uint8_t)s[n]) < 36)
        n++;
    if (!n || n > 9)
        return false;
    const char *d = s + n;
    if (*d)
    {
        if (*d++ != '-' || !isDig(d[0]))
            return false;
        if (isDig(d[1]))
        {
            if (d[2])
                return false;
            code = d[0] == '0' ? 100 + d[1] - '0' : (d[0] - '0') * 10 + d[1] - '0';
        }
        else if (d[1])
            return false;
        else
            code = d[0] == '0' ? 110 : d[0] - '0';
    }
    memcpy(base, s, n);
    base[n] = 0;
    ssid = code;
    return true;
}

bool mc5CallFormat(const char *base, uint8_t ssid, char *out, size_t cap)
{
    char t[14];
    uint8_t n = 0;
    while (n < 10 && base[n] && cv((uint8_t)base[n]) < 36)
        t[n] = base[n], n++;
    if (!n || n > 9 || base[n] || ssid > 110)
        return false;
    if (ssid)
    {
        t[n++] = '-';
        if (ssid == 110)
            ssid = 0;
        else if (ssid >= 100)
            t[n++] = '0', ssid -= 100;
        else if (ssid >= 10)
            t[n++] = (char)('0' + ssid / 10), ssid %= 10;
        t[n++] = (char)('0' + ssid);
    }
    t[n] = 0;
    if (!out || cap < (size_t)n + 1)
        return false;
    memcpy(out, t, n + 1);
    return true;
}

uint16_t mc5CallHash(const char *base, uint8_t ssid, uint8_t salt)
{
    uint32_t h = fnv1aAdd(FNV1A_INIT, salt);
    h = fnv1aBuf(h, base, strlen(base));
    h = fnv1aAdd(h, 0x80u + (ssid < 100 ? ssid : ssid < 110 ? ssid - 100 : 0));
    return (uint16_t)((h >> 16) ^ (h & 0xFFFF));
}
