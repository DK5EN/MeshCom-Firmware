// MeshCom 4 frame (raw bytes) -> MeshCom 5 frame (campaign MC5-PIGGY-01, wave 1). See mc5_from_mc4.h.
// Port of convert() in tools/lora_corpus/mc5_vectors.py; MeshCom 4 layout: docs/architecture/11-wire-format.md, section 1.
#include "mc5_from_mc4.h"

#include <string.h>

#include "mc5_codec.h"
#include "mc5_rm.h"
#include "mc5_text.h"

namespace
{
typedef const uint8_t *P;

struct Ctx
{
    bool compress;
    bool emptyName;                // position: "#" with nothing behind it
    uint8_t tbuf[MC5_TEXT_MAX];    // compressed text
};

// One data frame (':' '!' '@'), cut into its parts. Nothing is copied.
struct Fr
{
    uint8_t type;
    uint32_t id;
    uint8_t flags;
    P path, pathEnd;    // path ends at the '>'
    unsigned count;     // callsigns in the path, the sender included
    P dest, pay, trail; // trail: first byte after the payload NUL
    size_t dn, pn, tn;  // tn: bytes from trail to the end
};

inline bool isD(uint8_t c) { return c >= '0' && c <= '9'; }
inline bool isU(uint8_t c) { return c >= 'A' && c <= 'Z'; }
inline int err(Mc5Skip r) { return -r; }

P find(P s, P e, uint8_t c) { return s < e ? (P)memchr(s, c, (size_t)(e - s)) : nullptr; }

// Digit run at s; v is capped at 1e7 so that no later step overflows and every capped value is out of range anyway.
size_t dig(P &s, P e, int32_t &v)
{
    size_t n = 0;
    v = 0;
    for (; s < e && isD(*s); s++, n++)
        v = v * 10 + (*s - '0') > 10000000 ? 10000000 : v * 10 + (*s - '0');
    return n;
}

void blanks(P &s, P e)
{
    while (s < e && *s == ' ')
        s++;
}

// Number without leading zeros ("0" alone is fine).
bool cnum(P &s, P e, int32_t &v)
{
    P b = s;
    size_t n = dig(s, e, v);
    return n && (n == 1 || *b != '0');
}

bool allDigits(P s, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (!isD(s[i]))
            return false;
    return n > 0;
}

// The MeshCom 4 callsign form: 2..9 letters or digits, optional '-' and 1..3 digits.
bool callRe(P s, size_t n)
{
    size_t i = 0;
    while (i < n && (isD(s[i]) || isU(s[i]) || (s[i] >= 'a' && s[i] <= 'z')))
        i++;
    if (i < 2 || i > 9)
        return false;
    if (i == n)
        return true;
    return s[i] == '-' && n - i - 1 >= 1 && n - i - 1 <= 3 && allDigits(s + i + 1, n - i - 1);
}

bool callOf(P s, size_t n, char base[10], uint8_t &ssid)
{
    char t[14];
    if (n > 13)
        return false;
    memcpy(t, s, n);
    t[n] = 0;
    return mc5CallParse(t, base, ssid);
}

int header(Mc5Frame &f, uint8_t type, const Fr &x)
{
    P e = find(x.path, x.pathEnd, ',');
    if (!e)
        e = x.pathEnd;
    f.type = type;
    if (!callOf(x.path, (size_t)(e - x.path), f.call, f.ssid))
        return err(MC5_SKIP_SENDER);
    if (x.count > 1u + MC5_RELAYS_MAX)
        return err(MC5_SKIP_RELAYS);
    f.hop = (x.flags & 15) > 7 ? 7 : x.flags & 15; // as relayHopNext() in src/maxhop.h
    while (e < x.pathEnd)
    {
        P s = e + 1;
        e = find(s, x.pathEnd, ',');
        if (!e)
            e = x.pathEnd;
        char b[10];
        uint8_t sc;
        if (!callOf(s, (size_t)(e - s), b, sc))
            return err(MC5_SKIP_RELAY_CALL);
        f.relay[f.relayCount++] = mc5CallHash(b, sc, 0);
    }
    f.id = x.id;
    f.server = x.flags >> 7;
    f.track = (x.flags >> 6) & 1;
    f.offline = (x.flags >> 5) & 1;
    f.mesh = (x.flags >> 4) & 1;
    return 0;
}

// ---- text ------------------------------------------------------------------

// Destination callsign that fits the 6 character form (1..6 of A-Z0-9, '-' and 1 or 2 digits).
bool fitsCall(P s, size_t n)
{
    size_t i = 0;
    while (i < n && s[i] != '-')
    {
        if (!isD(s[i]) && !isU(s[i]))
            return false;
        i++;
    }
    return i >= 1 && i <= 6 && (i == n || (n - i - 1 >= 1 && n - i - 1 <= 2));
}

// "(p/t) " at s: decimal without leading zeros, total 2..16, part 1..total, one space. Returns its length or 0.
size_t partMark(P s, size_t n, uint8_t &part, uint8_t &total)
{
    if (n < 2 || s[0] != '(')
        return 0;
    size_t i = 1;
    uint8_t v[2] = {0, 0};
    for (int k = 0; k < 2; k++)
    {
        size_t b = i;
        unsigned a = 0;
        while (i < n && i - b < 2 && isD(s[i]))
            a = a * 10 + (s[i++] - '0');
        if (i == b || s[b] == '0' || (k == 0 ? i >= n || s[i] != '/' : i >= n || s[i] != ')'))
            return 0;
        v[k] = (uint8_t)a;
        i++;
    }
    if (i >= n || s[i] != ' ' || v[1] < 2 || v[1] > 16 || v[0] > v[1])
        return 0;
    part = v[0];
    total = v[1];
    return i + 1;
}

int text(Mc5Frame &f, Ctx &c, const Fr &x)
{
    int r = header(f, MC5_TEXT, x);
    if (r)
        return r;
    bool directed = false;
    if (x.dn == 1 && *x.dest == '*')
        f.destKind = MC5_TO_ALL;
    else if (allDigits(x.dest, x.dn))
    {
        int32_t v;
        P s = x.dest;
        dig(s, x.dest + x.dn, v);
        if (*x.dest == '0' || v > 131071)
            return err(MC5_SKIP_GROUP);
        f.destKind = MC5_TO_GROUP;
        f.destGroup = (uint32_t)v;
    }
    else
    {
        directed = true;
        if (fitsCall(x.dest, x.dn))
        {
            f.destKind = MC5_TO_CALL;
            if (!callOf(x.dest, x.dn, f.destName, f.destSsid))
                return err(MC5_SKIP_DEST);
        }
        else
        {
            for (size_t i = 0; i < x.dn; i++)
                if (!isD(x.dest[i]) && !isU(x.dest[i]) && x.dest[i] != '-')
                    return err(MC5_SKIP_DEST);
            f.destKind = MC5_TO_SERVICE;
            memcpy(f.destName, x.dest, x.dn); // dn <= 13, the struct is zeroed
        }
    }
    P p = x.pay;
    size_t n = x.pn;
    // Remote management: a command or reply of exactly the RM1 grammar to a station is type 24 (no EMCOM marker, part mark or
    // ACK request exists there: all of them make the text something else). Anything off the grammar stays text.
    Mc5Rm rm;
    if (directed && f.destKind == MC5_TO_CALL && mc5RmParse(p, n, rm))
    {
        f.type = MC5_RM;
        f.rmReply = rm.reply;
        f.rmCmd = rm.cmd;
        f.rmResult = rm.result;
        f.rmCtr = rm.ctr;
        memcpy(f.rmTag, rm.tag, sizeof f.rmTag);
        f.text = rm.text;
        f.textLen = (uint8_t)rm.textLen;
        if (c.compress && rm.textLen)
        {
            size_t k = mc5TextPack(rm.text, rm.textLen, c.tbuf, sizeof c.tbuf);
            if (k)
            {
                f.text = c.tbuf;
                f.textLen = (uint8_t)k;
                f.textKind = MC5_TXT_TABLE1;
            }
        }
        return 0;
    }
    // Text ack: "<dest padded to 9>:ack123" or ":rej123" (not when the text is a control text "RM1 ")
    if (directed && n == 16 && memcmp(p, "RM1 ", 4) && p[9] == ':' && (!memcmp(p + 10, "ack", 3) || !memcmp(p + 10, "rej", 3)) &&
        allDigits(p + 13, 3))
    {
        size_t i = 0;
        while (i < 9 && p[i] == (i < x.dn ? x.dest[i] : ' '))
            i++;
        if (i == 9)
        {
            f.type = MC5_TEXT_ACK;
            f.rej = p[10] == 'r';
            f.ackNo = (uint16_t)((p[13] - '0') * 100 + (p[14] - '0') * 10 + (p[15] - '0'));
            return 0;
        }
    }
    // Ack request "{123" at the end, equal to the message counter
    if (directed && n >= 4 && p[n - 4] == '{' && allDigits(p + n - 3, 3) &&
        (uint32_t)((p[n - 3] - '0') * 100 + (p[n - 2] - '0') * 10 + (p[n - 1] - '0')) == (x.id & 0x3FF))
    {
        f.ackRequest = true;
        n -= 4;
    }
    // MeshCom 4 form of priority and long text: "[EMCOM] " or "[EMCOM!] ", then "(p/t) ", each only with text behind it
    size_t em = n > 8 && !memcmp(p, "[EMCOM", 6) ? (p[6] == ']' && p[7] == ' ' ? 8 : p[6] == '!' && p[7] == ']' && p[8] == ' ' ? 9 : 0) : 0;
    if (em && n > em)
    {
        f.prio = em == 8 ? 1 : 2;
        p += em;
        n -= em;
    }
    // type 6 always fits 255 bytes: the MeshCom 4 frame has 254 at most, so sender, relays and destination leave less than the corner of the sheet
    size_t pk = n > 6 && (x.id & 0x3FF) <= 999 ? partMark(p, n, f.part, f.total) : 0;
    if (pk && n > pk)
    {
        f.type = MC5_TEXT_PART;
        p += pk;
        n -= pk;
    }
    else
        f.part = f.total = 0;
    if (n > MC5_TEXT_MAX)
        return err(MC5_SKIP_TEXT_LEN);
    f.text = p;
    f.textLen = (uint8_t)n;
    if (c.compress && n)
    {
        size_t k = mc5TextPack(p, n, c.tbuf, sizeof c.tbuf);
        if (k)
        {
            f.text = c.tbuf;
            f.textLen = (uint8_t)k;
            f.textKind = MC5_TXT_TABLE1;
        }
    }
    return 0;
}

// ---- position --------------------------------------------------------------

struct Key
{
    char k;
    uint8_t field;
    uint8_t dec; // 0: whole number, 1 or 2: exactly that many decimals
};
const Key KEYS[] = {{'B', MC5_F_BATT, 0}, {'A', MC5_F_ALT, 0},  {'N', MC5_F_NCNT, 0},  {'P', MC5_F_QFE, 1},  {'H', MC5_F_HUM, 1},
                    {'T', MC5_F_TEMP, 1}, {'O', MC5_F_TEMP2, 1}, {'F', MC5_F_PALT, 0}, {'Q', MC5_F_QNH, 1},  {'G', MC5_F_GAS, 1},
                    {'C', MC5_F_CO2, 0},  {'U', MC5_F_VBUS, 2},  {'I', MC5_F_CURR, 1},
                    {'S', MC5_F_UV, 1}};

// "-12", "-12.3" (dec = 1) or "-12.34" (dec = 2), the whole text. Value in units of the last decimal.
bool num(P s, P e, uint8_t dec, int32_t &out)
{
    bool neg = s < e && *s == '-';
    int32_t v;
    s += neg;
    if (!dig(s, e, v))
        return false;
    if (dec)
    {
        if (s >= e || *s != '.' || (size_t)(e - s - 1) != dec || !allDigits(s + 1, dec))
            return false;
        v = v * (dec == 1 ? 10 : 100) + (s[1] - '0') * (dec == 1 ? 1 : 10) + (dec == 2 ? s[2] - '0' : 0);
    }
    else if (s != e)
        return false;
    out = neg ? -v : v;
    return true;
}

// Tag starts: "/X=" with an upper case X, or "/N" and a digit 1..9.
bool tagAt(P s, P e)
{
    return e - s >= 3 && s[0] == '/' && ((isU(s[1]) && s[2] == '=') || (s[1] == 'N' && s[2] >= '1' && s[2] <= '9'));
}

// Tail: "/K=value" and "/N5" tokens up to the end. Anything that is not a token is refused.
bool tail(Mc5Frame &f, P s, P e)
{
    uint32_t seen = 0;
    while (s < e)
    {
        if (e - s < 3 || *s != '/' || !isU(s[1]))
            return false;
        char k = (char)s[1];
        P v, ve;
        if (s[2] == '=')
        {
            v = s + 3;
            ve = find(v, e, '/');
            if (!ve)
                ve = e;
        }
        else if (k == 'N' && isD(s[2]))
        {
            v = ve = s + 2;
            int32_t t;
            dig(ve, e, t);
        }
        else
            return false;
        s = ve;
        if (seen >> (k - 'A') & 1)
            return false;
        seen |= 1u << (k - 'A');
        if (k == 'R') // 1..6 groups, each "123;"
        {
            uint8_t n = 0;
            while (v < ve && n < MC5_GROUPS_MAX)
            {
                int32_t g;
                if (!dig(v, ve, g) || v >= ve || *v++ != ';')
                    return false;
                f.group[n++] = (uint32_t)g;
            }
            if (!n || v != ve)
                return false;
            f.present |= 1u << MC5_F_GROUPS;
            f.val[MC5_F_GROUPS] = n;
        }
        else if (k == 'D') // 8 bits
        {
            if (ve - v != 8)
                return false;
            int32_t b = 0;
            for (int i = 0; i < 8; i++, v++)
            {
                if (*v != '0' && *v != '1')
                    return false;
                b = b << 1 | (*v - '0');
            }
            f.present |= 1u << MC5_F_DIN;
            f.val[MC5_F_DIN] = b;
        }
        else if (k == 'Y')
        {
            if (ve - v != 1 || *v != '1')
                return false;
            f.present |= 1u << MC5_F_Y;
        }
        else if (k == 'V') // sensor block version 2, 3 or 5
        {
            if (ve - v != 1 || (*v != '2' && *v != '3' && *v != '5'))
                return false;
            f.present |= 1u << MC5_F_VER;
            f.val[MC5_F_VER] = *v == '2' ? 1 : *v == '3' ? 2 : 3;
        }
        else
        {
            const Key *q = KEYS;
            while (q < KEYS + sizeof KEYS / sizeof *KEYS && q->k != k)
                q++;
            if (q == KEYS + sizeof KEYS / sizeof *KEYS || !num(v, ve, q->dec, f.val[q->field]))
                return false;
            f.present |= 1u << q->field;
        }
    }
    return true;
}

int pos(Mc5Frame &f, Ctx &c, const Fr &x)
{
    if (x.dn != 1 || *x.dest != '*')
        return err(MC5_SKIP_POS_DEST);
    P p = x.pay;
    size_t n = x.pn;
    // ddmm.mmN T dddmm.mmE S : 19 bytes
    static const char shape[] = "dddd.ddN?ddddd.ddE?"; // d digit, N N/S, E E/W, ? any byte but a newline
    bool ok = n >= 19;
    for (size_t i = 0; ok && i < 19; i++)
        ok = shape[i] == 'd' ? isD(p[i]) : shape[i] == '.' ? p[i] == '.' : shape[i] == '?' ? p[i] != '\n'
           : shape[i] == 'N' ? p[i] == 'N' || p[i] == 'S' : p[i] == 'E' || p[i] == 'W';
    if (!ok)
        return err(MC5_SKIP_POS_FORM);
    auto d2 = [&](int i) { return (p[i] - '0') * 10 + (p[i + 1] - '0'); };
    int32_t lat = d2(0) * 6000 + d2(2) * 100 + d2(5);
    int32_t lon = ((p[9] - '0') * 100 + d2(10)) * 6000 + d2(12) * 100 + d2(15);
    if (lat > 540000 || lon > 1080000)
        return err(MC5_SKIP_POS_FORM);
    f.lat = p[7] == 'S' ? -lat : lat;
    f.lon = p[17] == 'W' ? -lon : lon;
    P rest = p + 19, e = p + n, t = rest;
    while (t < e && !tagAt(t, e))
        t++;
    P h = nullptr; // last '#' of the comment
    for (P s = rest; s < t; s++)
        if (*s == '#')
            h = s;
    P ce = h ? h : t; // comment end
    if (!tail(f, t, e))
        return err(MC5_SKIP_POS_FORM);
    uint8_t tb = p[8], sy = p[18];
    if (tb < 0x21 || tb > 0x7E || sy < 0x21 || sy > 0x7E)
        return err(MC5_SKIP_POS_SYMBOL);
    f.symTable = (char)tb;
    f.symbol = (char)sy;
    int r = header(f, MC5_POS, x);
    if (r)
        return r;
    size_t cn = (size_t)(ce - rest), nn = h ? (size_t)(t - h - 1) : 0;
    if (cn > 31 || nn > 31)
        return err(MC5_SKIP_POS_TEXT);
    f.comment = rest;
    f.commentLen = (uint8_t)cn;
    f.name = h ? h + 1 : nullptr;
    f.nameLen = (uint8_t)nn;
    c.emptyName = h && !nn;
    return 0;
}

// ---- HEY and neighbour report ----------------------------------------------

// "R", optional "<n>;", then items "[cnt,]rssi,snr;". Numbers without leading zeros, "-0" refused, all in range.
bool heyItems(Mc5Frame &f, P s, P e)
{
    int32_t v;
    if (s >= e || *s != 'R')
        return false;
    P q = s + 1;
    blanks(q, e);
    if (cnum(q, e, v) && q < e && *q == ';')
    {
        if (v > 127)
            return false;
        f.ncntKnown = true;
        f.ncnt = (uint8_t)v;
        s = q + 1;
    }
    else
        s++;
    while (s < e)
    {
        int32_t a, b, c;
        bool neg;
        q = s;
        blanks(q, e);
        if (f.reportCount >= MC5_REPORTS_MAX || !cnum(q, e, a) || q >= e || *q++ != ',')
            return false;
        blanks(q, e);
        neg = q < e && *q == '-';
        q += neg;
        if (!cnum(q, e, b) || q >= e)
            return false;
        Mc5Report &r = f.report[f.reportCount];
        if (*q == ';') // rssi,snr
        {
            r.rssi = (uint8_t)a;
            c = neg ? -b : b;
            if (a > 255 || (neg && !b))
                return false;
        }
        else if (*q == ',' && !neg) // cnt,rssi,snr
        {
            q++;
            blanks(q, e);
            bool ng = q < e && *q == '-';
            q += ng;
            if (!cnum(q, e, c) || q >= e || *q != ';' || a > 127 || b > 255 || (ng && !c))
                return false;
            r.cntKnown = true;
            r.cnt = (uint8_t)a;
            r.rssi = (uint8_t)b;
            c = ng ? -c : c;
        }
        else
            return false;
        if (c < -32 || c > 31)
            return false;
        r.snr = (int8_t)c;
        f.reportCount++;
        s = q + 1;
    }
    return true;
}

int hey(Mc5Frame &f, const Fr &x)
{
    if (!heyItems(f, x.pay, x.pay + x.pn))
        return err(MC5_SKIP_HEY_FORM);
    // trailer: HW, MOD, FCS(2), FW, LASTHW, FW sub
    if (x.tn < 7)
        return err(MC5_SKIP_HEY_DEV);
    uint8_t sub = x.trail[6];
    if (!sub || sub == 0x7E)
        sub = '#'; // the receiver reads 0x00 and 0x7E back as '#'
    if (sub < 0x21 || sub > 0x7E)
        return err(MC5_SKIP_HEY_DEV);
    f.gateway = x.dn == 2 && x.dest[1] == 'G';
    f.hw = x.trail[0];
    f.fw = x.trail[4];
    f.fwSub = (char)sub;
    return header(f, MC5_HEY, x);
}

// One item "call,rssi,snr;" or "call,snr;" at s. The MC5 report has no RSSI: checked like nbrParseReport(), then left out.
bool hnItem(P &s, P e, P &call, size_t &cn, int32_t &snr)
{
    call = s;
    while (s < e && *s != ',' && *s != ';')
        s++;
    cn = (size_t)(s - call);
    if (!cn || s >= e || *s++ != ',')
        return false;
    P t = s;
    int32_t rssi;
    if (dig(t, e, rssi) && t < e && *t == ',')
    {
        if (t - s > 3 || rssi > 255)   // 1 to 3 digits
            return false;
        s = t + 1;
    }
    bool neg = s < e && *s == '-';
    s += neg;
    if (!dig(s, e, snr) || s >= e || *s++ != ';')
        return false;
    snr = neg ? -snr : snr;
    return true;
}

int hn(Mc5Frame &f, const Fr &x)
{
    P s = x.pay, e = x.pay + x.pn, call;
    int32_t heard, cnt, snr;
    size_t cn;
    unsigned k = 0;
    if (s >= e || *s++ != 'R' || !dig(s, e, heard) || s >= e || *s++ != ';' || s >= e || *s++ != 'N' || !dig(s, e, cnt))
        return err(MC5_SKIP_HN_FORM);
    f.truncated = s < e && *s == '+';
    s += f.truncated;
    if (s >= e || *s++ != ';')
        return err(MC5_SKIP_HN_FORM);
    P items = s;
    bool ok = true;
    while (ok && s < e && k <= MC5_HN_MAX)
    {
        ok = hnItem(s, e, call, cn, snr);
        k += ok;
    }
    if (!ok || s != e || k > MC5_HN_MAX || (int32_t)k != cnt || heard > 127)
        return err(MC5_SKIP_HN_FORM);
    if ((x.flags & 15) || x.count != 1)
        return err(MC5_SKIP_HN_RELAYED);
    bool bad = false;
    s = items;
    for (unsigned i = 0; i < k; i++)
    {
        char b[10];
        uint8_t sc;
        hnItem(s, e, call, cn, snr);
        if (!callOf(call, cn, b, sc))
            return err(MC5_SKIP_HN_CALL);
        f.heard[i].hash = mc5CallHash(b, sc, 0);
        f.heard[i].snr = (int8_t)snr;
        bad |= snr < -128 || snr > 127;
    }
    for (unsigned i = 0; i < k; i++)
        for (unsigned j = 0; j < k; j++)
            f.heard[i].collision |= i != j && f.heard[i].hash == f.heard[j].hash;
    int r = header(f, MC5_HN, x);
    if (r)
        return r;
    f.ncnt = (uint8_t)heard;
    f.heardCount = (uint8_t)k;
    return bad ? err(MC5_SKIP_ENCODE) : 0;
}

// ---- entry -----------------------------------------------------------------

int data(Mc5Frame &f, Ctx &c, const uint8_t *m, size_t len)
{
    Fr x;
    P e = m + len;
    x.type = m[0];
    if (len < 8)
        return err(MC5_SKIP_FRAME);
    x.id = (uint32_t)m[1] | (uint32_t)m[2] << 8 | (uint32_t)m[3] << 16 | (uint32_t)m[4] << 24;
    x.flags = m[5];
    x.path = m + 6;
    x.pathEnd = find(x.path, e, '>');
    if (!x.pathEnd)
        return err(MC5_SKIP_FRAME);
    x.dest = x.pathEnd + 1;
    P de = find(x.dest, e, x.type);
    if (!de)
        return err(MC5_SKIP_FRAME);
    for (P s = x.dest; s < de; s++) // "VIA,DEST": the part after the last comma, as decodeAPRS() does
        if (*s == ',')
            x.dest = s + 1;
    x.dn = (size_t)(de - x.dest);
    x.pay = de + 1;
    P pe = find(x.pay, e, 0);
    if (!pe)
        return err(MC5_SKIP_FRAME);
    x.pn = (size_t)(pe - x.pay);
    x.trail = pe + 1;
    x.tn = (size_t)(e - x.trail);
    x.count = 0;
    for (P s = x.path;; x.count++)
    {
        P q = find(s, x.pathEnd, ',');
        if (!callRe(s, (size_t)((q ? q : x.pathEnd) - s)))
            return err(MC5_SKIP_FRAME);
        if (!q)
            break;
        s = q + 1;
    }
    x.count++;
    if (x.type == '@' ? x.dn < 1 || x.dn > 3
                      : !((x.dn == 1 && *x.dest == '*') || allDigits(x.dest, x.dn) || callRe(x.dest, x.dn)))
        return err(MC5_SKIP_FRAME);
    if (x.type == ':')
        return text(f, c, x);
    if (x.type == '!')
        return pos(f, c, x);
    if (x.dn <= 2 && x.dest[0] == 'H' && (x.dn == 1 || x.dest[1] == 'G'))
        return hey(f, x);
    if (x.dn == 2 && x.dest[0] == 'H' && x.dest[1] == 'N')
        return hn(f, x);
    return err(MC5_SKIP_AT_OTHER);
}

// Gateway ACK: 0x41, own id (4), flags (server flag, hop), acked id (4, little endian), level, appendix length. As in
// handleACK(): every size from 12 up is accepted (isPlausibleAckFrame), the appendix is ignored.
int ack(Mc5Frame &f, const uint8_t *m, size_t len)
{
    if (len == 7)
        return err(MC5_SKIP_ACK_LEGACY);
    if (len < 12 || !(m[5] & 0x80))
        return err(MC5_SKIP_FRAME);
    if ((m[5] & 0x7F) > 7)
        return err(MC5_SKIP_HOP);
    f.type = MC5_ACK;
    f.hop = m[5] & 7;
    f.id = (uint32_t)m[6] | (uint32_t)m[7] << 8 | (uint32_t)m[8] << 16 | (uint32_t)m[9] << 24;
    return 0;
}
} // namespace

int mc5FromMc4(const uint8_t *mc4, size_t len, bool compress, uint8_t *out, size_t cap)
{
    if (!mc4 || !len)
        return err(MC5_SKIP_FRAME);
    Mc5Frame f;
    Ctx c;
    memset(&f, 0, sizeof f);
    c.compress = compress;
    c.emptyName = false;
    int r;
    if (mc4[0] == 0x41)
        r = ack(f, mc4, len);
    else if (mc4[0] == '<')
        return err(MC5_SKIP_APRS);
    else if (mc4[0] == ':' || mc4[0] == '!' || mc4[0] == '@')
        r = data(f, c, mc4, len);
    else
        return err(MC5_SKIP_FRAME);
    if (r)
        return r;
    int n = out ? mc5Encode(f, out, cap) : MC5_E_LENGTH;
    if (n < 0)
        return err(MC5_SKIP_ENCODE);
    return c.emptyName ? err(MC5_SKIP_POS_REV) : n;
}

const char *mc5SkipName(int reason)
{
    static const char *const names[MC5_SKIP_COUNT] = {
        "?",        "frame",    "aprs",       "ack_legacy", "hop",      "sender",   "relays",   "relay_call",
        "dest",     "group",    "text_len",   "pos_dest",   "pos_form", "pos_symbol", "pos_text", "pos_rev",
        "hey_form", "hey_dev",  "hn_form",    "hn_relayed", "hn_call",  "at_other", "encode"};
    int i = reason < 0 ? -reason : reason;
    return i >= 1 && i < MC5_SKIP_COUNT ? names[i] : "?";
}
