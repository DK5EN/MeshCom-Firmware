// MeshCom 5 frame -> MeshCom 4 frame (campaign MC5-PIGGY-01, wave 5). See mc4_from_mc5.h.
// Inverse of mc5_from_mc4.cpp, same text forms. Layout: docs/architecture/11-wire-format.md, section 1.
//
// Why not encodeAPRS(): it takes the mesh flag from the global mesh switch (the rebuilt frame must carry the flag of the original), it
// filters the text (the receive path's decodeAPRS() does that anyway), and it needs a struct aprsMessage (about 700 bytes) plus
// three 255 byte buffers on the stack of the LORA task. The frame is small and fixed, so it is written here; the host test
// compares it with the real encoder byte for byte.
#include "mc4_from_mc5.h"

#include <stdio.h>
#include <string.h>

#include "gw_ack_frame.h"
#include "mc5_rm.h"
#include "mc5_text.h"

namespace
{
inline int err(Mc4Drop r) { return -r; }

// Output writer: stops at the limit and remembers it. Nothing is written past `lim`.
struct W
{
    uint8_t *p;
    size_t lim, n;
    bool over;
    uint16_t sum; // of every byte written so far (the FCS of trailer(); 255 bytes of 255 are 65025, no wrap), in the padding after `over`
    bool put(uint8_t c)
    {
        if (n >= lim)
            return over = true, false;
        p[n++] = c;
        sum = (uint16_t)(sum + c);
        return true;
    }
    void str(const char *s)
    {
        while (*s)
            put((uint8_t)*s++);
    }
    void bytes(const uint8_t *b, size_t k)
    {
        for (size_t i = 0; i < k; i++)
            put(b[i]);
    }
    void num(uint32_t v, unsigned minDigits = 1)
    {
        char t[11];
        unsigned k = 0;
        for (unsigned i = 0; i < 10; i++) // 10 places hold every uint32_t; one division per place
        {
            if (i && !v)
                break;
            const uint32_t q = v / 10;
            t[k++] = (char)('0' + (v - q * 10));
            v = q;
        }
        for (; k < minDigits && k < sizeof t; k++)
            t[k] = '0';
        while (k)
            put((uint8_t)t[--k]);
    }
    // signed value in units of 10^-dec: "-12.3" (dec 1), "-12.34" (dec 2), "-12" (dec 0)
    void fixed(int32_t v, unsigned dec)
    {
        uint32_t a = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
        if (v < 0)
            put('-');
        if (dec == 0)
            num(a);
        else if (dec == 1) // constant divisors: no division by a variable
        {
            num(a / 10);
            put('.');
            num(a % 10, dec);
        }
        else
        {
            num(a / 100);
            put('.');
            num(a % 100, dec);
        }
    }
};

// ---- relay hash lookup -----------------------------------------------------------------------------------------------

struct Res
{
    uint8_t n;
    uint16_t h[MC5_RELAYS_MAX];
    uint8_t st[MC5_RELAYS_MAX];                // 0 none, 1 one callsign, 2 two different ones, 3 a blocked callsign (final)
    char call[MC5_RELAYS_MAX][MC4_CALL_MAX];
};

inline bool known(uint8_t st) { return st == 1 || st == 3; }

// strncpy(d, s, MC4_CALL_MAX - 1) and a NUL, and strcmp() == 0, with constant bounds: a callsign slot is MC4_CALL_MAX bytes, s a valid callsign.
void callCopy(char *d, const char *s)
{
    bool end = false;
    for (uint8_t i = 0; i < MC4_CALL_MAX - 1; i++)
    {
        end = end || !s[i];
        d[i] = end ? 0 : s[i];
    }
    d[MC4_CALL_MAX - 1] = 0;
}

bool callSame(const char *a, const char *b) // a is NUL-terminated inside MC4_CALL_MAX bytes
{
    for (uint8_t i = 0; i < MC4_CALL_MAX; i++)
    {
        if (a[i] != b[i])
            return false;
        if (!a[i])
            return true;
    }
    return true;
}

// Called for every stored callsign (neighbour matrix rows, distant list, own callsign).
void resCb(Res &r, const char *call)
{
    char base[10];
    uint8_t ssid;
    if (!mc5CallParse(call, base, ssid))
        return;
    const uint16_t h = mc5CallHash(base, ssid, 0);
    for (uint8_t i = 0; i < r.n; i++)
    {
        if (r.h[i] != h || r.st[i] >= 2)
            continue;
        if (r.st[i] == 0)
        {
            callCopy(r.call[i], call);
            r.st[i] = 1;
        }
        else if (!callSame(r.call[i], call))
            r.st[i] = 2;
    }
}

// One blocklist entry ("DL1AB" blocks every SSID, "DL1AB-3" that one). A relay with this hash IS that callsign, even when the matrix
// stores another one with the same hash: a doubtful hash must not let a blocked station's frame through.
void resBlockedEntry(Res &r, const char *e)
{
    char base[10];
    uint8_t ssid;
    if (!mc5CallParse(e, base, ssid))
        return;
    bool anySsid = true; // no '-' in the entry (e is a NUL-terminated string of at most MC4_CALL_MAX - 1 characters)
    for (uint8_t i = 0; i < MC4_CALL_MAX && e[i]; i++)
        if (e[i] == '-')
            anySsid = false;
    for (unsigned code = anySsid ? 0 : ssid; code <= (anySsid ? 110u : ssid); code++) // SSID codes 0..110, "-00".."-09" are 100..109
    {
        const uint16_t h = mc5CallHash(base, (uint8_t)code, 0);
        for (uint8_t i = 0; i < r.n; i++)
            if (r.h[i] == h && r.st[i] != 3 && mc5CallFormat(base, (uint8_t)code, r.call[i], MC4_CALL_MAX))
                r.st[i] = 3;
    }
}

void resBlocked(Res &r, const char *csv)
{
    char e[MC4_CALL_MAX];
    while (*csv)
    {
        size_t k = 0;
        while (csv[k] && csv[k] != ',')
            k++;
        if (k && k < sizeof e)
        {
            memcpy(e, csv, k);
            e[k] = 0;
            resBlockedEntry(r, e);
        }
        csv += k;
        if (*csv == ',')
            csv++;
    }
}

// The matrix is read in blocks: its lock (the scheduler is suspended on the nRF52) is held for the copy of a few names, the hashing
// of up to 240 stored callsigns happens outside it.
void resolve(Res &r, const Mc4Env &env, bool relays)
{
    if (relays && env.blocked)
        resBlocked(r, env.blocked);
    if (env.nbr)
    {
        char blk[8][NBR_CALL_LEN];
        int cur = 0;
        while (cur < NBR_CALLS_END)
        {
            const int n = nbrCallsFrom(*env.nbr, &cur, blk, 8);
            for (int i = 0; i < n; i++)
                resCb(r, blk[i]);
        }
    }
    if (env.ownCall && env.ownCall[0])
        resCb(r, env.ownCall);
}

// ---- header and trailer ----------------------------------------------------------------------------------------------

inline bool callOk(const char *base) { return base[0] && base[1]; }   // MeshCom 4 callsigns have 2 to 9 characters

// Type byte, id, flags. The mesh flag comes from the frame, not from the node's own mesh switch.
void head(W &w, char ptype, const Mc5Frame &f)
{
    w.put((uint8_t)ptype);
    for (int i = 0; i < 4; i++)
        w.put((uint8_t)(f.id >> (8 * i)));
    uint8_t fl = (uint8_t)((f.hop > 7 ? 7 : f.hop) & 15);
    fl |= f.server ? 0x80 : 0;
    fl |= f.track ? 0x40 : 0;
    fl |= f.offline ? 0x20 : 0;
    fl |= f.mesh ? 0x10 : 0;
    w.put(fl);
}

// Payload end and trailer as encodeAPRS() writes them: NUL, HW, MOD, FCS (byte sum so far), FW, LASTHW, FW sub, 0x7E.
bool trailer(W &w, uint8_t hw, uint8_t mod, uint8_t fw, uint8_t lastHw, char sub)
{
    if (w.n + 9 > w.lim)
        return false;
    w.put(0);
    w.put(hw);
    w.put(mod);
    const uint16_t sum = w.sum;
    w.put((uint8_t)(sum >> 8));
    w.put((uint8_t)sum);
    w.put(fw);
    w.put(lastHw);
    w.put((uint8_t)sub);
    w.put(0x7E);
    return !w.over;
}

// ---- position text ---------------------------------------------------------------------------------------------------

struct Tag
{
    char k;
    uint8_t field;
    uint8_t dec;   // 0..2 decimals; 9: special form, see tags()
};
// Emission order of the firmware (PositionToAPRS): B A N P H T O F Q G C R V U I D Y, the UV index last.
const Tag TAGS[] = {{'B', MC5_F_BATT, 9},  {'A', MC5_F_ALT, 9},   {'N', MC5_F_NCNT, 9}, {'P', MC5_F_QFE, 1},
                    {'H', MC5_F_HUM, 1},   {'T', MC5_F_TEMP, 1},  {'O', MC5_F_TEMP2, 1}, {'F', MC5_F_PALT, 0},
                    {'Q', MC5_F_QNH, 1},   {'G', MC5_F_GAS, 1},   {'C', MC5_F_CO2, 0},  {'R', MC5_F_GROUPS, 9},
                    {'V', MC5_F_VER, 9},   {'U', MC5_F_VBUS, 2},  {'I', MC5_F_CURR, 1},  {'D', MC5_F_DIN, 9},
                    {'Y', MC5_F_Y, 9},     {'S', MC5_F_UV, 1}};

void tags(W &w, const Mc5Frame &f)
{
    for (const Tag &t : TAGS)
    {
        if (!(f.present >> t.field & 1))
            continue;
        const int32_t v = f.val[t.field];
        if (t.k == 'N')
        {
            w.str("/N");
            w.num((uint32_t)v);
            continue;
        }
        w.put('/');
        w.put((uint8_t)t.k);
        w.put('=');
        switch (t.k)
        {
        case 'B':
            w.num((uint32_t)v, 3);
            break;
        case 'A': // feet, six digits; negative: '-' and five digits (posTagBaseAlt())
            if (v < 0)
                w.put('-');
            w.num(v < 0 ? 0u - (uint32_t)v : (uint32_t)v, v < 0 ? 5 : 6);
            break;
        case 'R':
            for (unsigned i = 0; i < (unsigned)v && i < MC5_GROUPS_MAX; i++)
            {
                w.num(f.group[i]);
                w.put(';');
            }
            break;
        case 'V':
            w.put(v == 1 ? '2' : v == 2 ? '3' : '5');
            break;
        case 'D':
            for (int b = 7; b >= 0; b--)
                w.put((uint8_t)('0' + ((v >> b) & 1)));
            break;
        case 'Y':
            w.put('1');
            break;
        default:
            w.fixed(v, t.dec);
        }
    }
}

// ddmm.mmN
void coord(W &w, int32_t v, bool lon, char pos, char neg)
{
    const uint32_t a = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
    const uint32_t deg = a / 6000, rest = a - deg * 6000; // rest: 0..5999, hundredths of a minute
    const uint32_t min = rest / 100;
    w.num(deg, lon ? 3 : 2);
    w.num(min, 2);
    w.put('.');
    w.num(rest - min * 100, 2);
    w.put((uint8_t)(v < 0 ? neg : pos));
}

bool hasNul(const uint8_t *b, size_t n) { return n && memchr(b, 0, n) != nullptr; }

// ---- parts -----------------------------------------------------------------------------------------------------------

// "DK5EN-98,RELAY1,RELAY2": sender and the relays that are known. info.unknownRelays counts the others; info.lastUnknown says that
// the LAST relay is one of them (then the last hop of this path is not the station that sent the frame).
int path(W &w, const Res &r, uint8_t relays, const char *sender, Mc4Info &info, const char **lastHop)
{
    w.str(sender);
    *lastHop = sender;
    bool lastKnown = true;
    for (uint8_t i = 0; i < relays; i++)
    {
        if (known(r.st[i]))
        {
            w.put(',');
            w.str(r.call[i]);
            *lastHop = r.call[i];
            lastKnown = true;
        }
        else
        {
            info.unknownRelays++;
            lastKnown = false;
        }
    }
    if (!lastKnown)
    {
        *lastHop = nullptr;
        info.lastUnknown = true;
    }
    return w.n > 119 ? err(MC4_DROP_PATH) : 0;   // MC_PATH_MAX_CHARS of aprs_structures.h
}

bool allDigits(const char *s, size_t n)
{
    if (!n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9')
            return false;
    return true;
}

// destination of a text frame; "" and false when MeshCom 4 has none, or has one that would mean something else: a name of digits only
// is a group there (CheckGroup()), a name over MC4_CALL_MAX - 1 characters would be cut to another valid name
bool destOf(const Mc5Frame &f, char *d)
{
    switch (f.destKind)
    {
    case MC5_TO_ALL:
        strcpy(d, "*");
        return true;
    case MC5_TO_GROUP:
        snprintf(d, MC4_CALL_MAX, "%u", (unsigned)f.destGroup);
        return true;
    case MC5_TO_CALL:
        return callOk(f.destName) && mc5CallFormat(f.destName, f.destSsid, d, MC4_CALL_MAX) && !allDigits(d, strlen(d));
    case MC5_TO_SERVICE:
    {
        const size_t n = strnlen(f.destName, sizeof f.destName);
        if (n == 0 || n >= MC4_CALL_MAX || allDigits(f.destName, n))
            return false;
        memcpy(d, f.destName, n);
        d[n] = 0;
        return true;
    }
    default:
        return false;   // hashtag
    }
}

struct Sender
{
    uint8_t hw, fw;
    char sub;
    bool known;
};

// hardware and firmware of a station from the neighbour matrix; unknown: hardware 0, firmware 41, sub '#'
Sender senderOf(const Mc4Env &env, const char *call)
{
    Sender s = {0, 41, '#', false};
    uint8_t hw = 0, fw = 0;
    char sub = 0;
    if (env.nbr && call && nbrSenderInfo(*env.nbr, call, &hw, &fw, &sub))
    {
        s.known = hw != 0 || fw != 0;
        s.hw = hw;
        if (fw)
        {
            s.fw = fw;
            s.sub = sub ? sub : '#';
        }
    }
    return s;
}

int ackFrame(const Mc5Frame &f, uint8_t *out, size_t cap)
{
    if (cap < GW_ACK_FRAME_LEN)
        return err(MC4_DROP_LONG);
    gwAckFrame(out, gwAckIdOf(f.id), f.id, (uint8_t)(f.hop & 7));
    return GW_ACK_FRAME_LEN;
}
} // namespace

Mc5Route mc5RouteDecide(const Mc5Frame &f)
{
    // TODO(MC5-ROUTE-01): types 16 and 17 and the targeted form are decided here, before the duplicate check.
    if (f.type >= MC5_EXT_FIRST && f.type != MC5_RM)
        return MC5_ROUTE_EXTENSION;
    return f.targeted ? MC5_ROUTE_TARGETED : MC5_ROUTE_DELIVER;
}

bool mc4RelayBlocked(const uint16_t *hash, uint8_t n, const char *blocked)
{
    if (!blocked || !*blocked || n > MC5_RELAYS_MAX)
        return false;
    Res r;
    memset(&r, 0, sizeof r);
    r.n = n;
    memcpy(r.h, hash, n * sizeof r.h[0]);
    resBlocked(r, blocked);
    for (uint8_t i = 0; i < n; i++)
        if (r.st[i] == 3)
            return true;
    return false;
}

int mc4FromMc5(const Mc5Frame &f, const Mc4Env &env, uint8_t *out, size_t cap, Mc4Info &info)
{
    info.relays = info.unknownRelays = info.hnDropped = 0;
    info.senderKnown = false;
    info.lastUnknown = false;
    if (!out)
        return err(MC4_DROP_LONG);
    if (f.type == MC5_ACK)
        return ackFrame(f, out, cap);
    if (f.type > MC5_TEXT_PART && f.type != MC5_RM)
        return err(MC4_DROP_TYPE);

    // sender
    char sender[MC4_CALL_MAX];
    if (!callOk(f.call) || !mc5CallFormat(f.call, f.ssid, sender, sizeof sender))
        return err(MC4_DROP_SENDER);

    // relays (HN: never any) and the hashes of an HN report share the resolver
    static_assert(MC5_RELAYS_MAX >= MC5_HN_MAX, "the resolver holds the relays or the heard stations");
    Res r;
    memset(&r, 0, sizeof r);
    if (f.type == MC5_HN)
    {
        r.n = f.heardCount > MC5_HN_MAX ? MC5_HN_MAX : f.heardCount;
        for (uint8_t i = 0; i < r.n; i++)
            r.h[i] = f.heard[i].hash;
    }
    else
    {
        r.n = f.relayCount > MC5_RELAYS_MAX ? MC5_RELAYS_MAX : f.relayCount;
        for (uint8_t i = 0; i < r.n; i++)
            r.h[i] = f.relay[i];
        info.relays = r.n;
    }
    if (r.n)
        resolve(r, env, f.type != MC5_HN);
    if (f.type == MC5_HEY)
    {
        // the signal reports of a HEY belong to the relays by position (the n-th report is the n-th relay's): with a relay left out they
        // would sit on the wrong stations, so such a HEY is not handed on at all
        uint8_t gone = 0;
        for (uint8_t i = 0; i < r.n; i++)
            gone += !known(r.st[i]);
        if (gone)
        {
            info.unknownRelays = gone;
            return err(MC4_DROP_HEY_PATH);
        }
    }

    W w = {out, cap < MC4_FRAME_MAX ? cap : MC4_FRAME_MAX, 0, false};
    const char *lastHop = sender;
    char dest[MC4_CALL_MAX] = "";
    Sender who = senderOf(env, sender);
    char ptype = ':';
    uint8_t hw, fw;
    char sub;

    // 1. everything that can refuse before a byte is written
    const bool rmf = f.type == MC5_RM;
    const bool textual = f.type == MC5_TEXT || f.type == MC5_TEXT_PART || rmf;
    if (textual || f.type == MC5_TEXT_ACK)
    {
        if (!destOf(f, dest))
            return err(MC4_DROP_DEST);
        if (f.type == MC5_TEXT_ACK && f.destKind != MC5_TO_CALL && f.destKind != MC5_TO_SERVICE)
            return err(MC4_DROP_DEST);
    }
    uint8_t tb[MC5_TEXT_MAX + 1];
    int tl = 0;
    if (f.type == MC5_TEXT_PART && (f.total < 2 || f.total > 16 || f.part < 1 || f.part > f.total || !f.textLen || (f.id & 0x3FF) > 999))
        return err(MC4_DROP_TYPE); // not a frame mc5Decode() returns
    if (textual)
    {
        if (f.textKind > MC5_TXT_TABLE1)
            return err(MC4_DROP_TEXT_KIND);
        if (f.textKind == MC5_TXT_TABLE1)
        {
            tl = mc5TextUnpack(f.text, f.textLen, tb, sizeof tb);
            if (tl < 0)
                return err(MC4_DROP_TEXT_DATA);
        }
        else
        {
            tl = f.textLen;
            if (!f.text && tl)
                return err(MC4_DROP_TEXT_DATA);
        }
        if (hasNul(f.textKind == MC5_TXT_TABLE1 ? tb : f.text, (size_t)tl))
            return err(MC4_DROP_NUL);
        if (f.ackRequest && (f.id & 0x3FF) > 999)
            return err(MC4_DROP_TEXT_DATA);
    }
    const uint8_t *rmText = f.textKind == MC5_TXT_TABLE1 ? tb : f.text;
    if (rmf)
    {
        // never guess: a command number this version does not know, a text off the grammar, a destination that is no station
        const bool known = f.rmCmd >= 1 && mc5RmName(f.rmCmd);
        const bool ok = f.destKind == MC5_TO_CALL && f.rmResult <= 1 &&
                        (f.rmReply ? (f.rmCmd == 0 || known) && tl >= 1 && mc5RmBodyOk(rmText, (size_t)tl, MC5_RM_RESULT_MAX)
                                   : known && !f.rmResult && (f.rmCtr || mc5RmIsSync(f.rmCmd)) &&
                                         (tl == 0 || mc5RmBodyOk(rmText, (size_t)tl, MC5_RM_ARGS_MAX)));
        if (!ok)
            return err(MC4_DROP_RM);
    }
    if (f.type == MC5_POS && (hasNul(f.comment, f.comment ? f.commentLen : 0) || hasNul(f.name, f.name ? f.nameLen : 0)))
        return err(MC4_DROP_NUL);

    // 2. frame
    switch (f.type)
    {
    case MC5_TEXT:
    case MC5_TEXT_PART:
    case MC5_TEXT_ACK:
    case MC5_RM:
        ptype = ':';
        break;
    case MC5_POS:
        ptype = '!';
        strcpy(dest, "*");
        break;
    case MC5_HEY:
        ptype = '@';
        strcpy(dest, f.gateway ? "HG" : "H");
        break;
    default: // MC5_HN
        ptype = '@';
        strcpy(dest, "HN");
        break;
    }
    head(w, ptype, f);
    // an HN report is never relayed: its path is the sender alone, and r holds the heard stations, not relays
    int pr = path(w, r, f.type == MC5_HN ? 0 : r.n, sender, info, &lastHop);
    if (pr)
        return pr;
    w.put('>');
    w.str(dest);
    w.put((uint8_t)ptype);

    switch (f.type)
    {
    case MC5_TEXT_PART:
    case MC5_TEXT:
        // marker, then part prefix, then the text; exactly the form mc5FromMc4() strips (see "MeshCom 4 form" in the sheet)
        if (f.prio == 1 || f.prio == 2)
            w.str(f.prio == 1 ? "[EMCOM] " : "[EMCOM!] ");
        if (f.type == MC5_TEXT_PART)
        {
            w.put('(');
            w.num(f.part);
            w.put('/');
            w.num(f.total);
            w.str(") ");
        }
        w.bytes(f.textKind == MC5_TXT_TABLE1 ? tb : f.text, (size_t)tl);
        if (f.ackRequest)
        {
            w.put('{');
            w.num(f.id & 0x3FF, 3);
        }
        break;
    case MC5_RM:
    {
        // "RM1 <ctr> <cmd>[ <args>] <tag>" or "RM1 <ctr> ok|err <result> <tag>"
        w.str("RM1 ");
        w.num(f.rmCtr);
        w.put(' ');
        w.str(f.rmReply ? (f.rmResult ? "err" : "ok") : mc5RmName(f.rmCmd));
        if (tl)
        {
            w.put(' ');
            w.bytes(rmText, (size_t)tl);
        }
        w.put(' ');
        for (int i = 0; i < 8; i++)
        {
            w.put((uint8_t)"0123456789abcdef"[f.rmTag[i] >> 4]);
            w.put((uint8_t)"0123456789abcdef"[f.rmTag[i] & 15]);
        }
        break;
    }
    case MC5_TEXT_ACK:
    {
        // "<destination padded to 9>:ack123"
        size_t k = 0;
        for (; k < 9 && dest[k]; k++)
            w.put((uint8_t)dest[k]);
        for (; k < 9; k++)
            w.put(' ');
        w.str(f.rej ? ":rej" : ":ack");
        w.num(f.ackNo, 3);
        break;
    }
    case MC5_POS:
        coord(w, f.lat, false, 'N', 'S');
        w.put((uint8_t)f.symTable);
        coord(w, f.lon, true, 'E', 'W');
        w.put((uint8_t)f.symbol);
        if (f.comment)
            w.bytes(f.comment, f.commentLen);
        if (f.nameLen && f.name)
        {
            w.put('#');
            w.bytes(f.name, f.nameLen);
        }
        tags(w, f);
        break;
    case MC5_HEY:
        w.put('R');
        if (f.ncntKnown)
        {
            w.num(f.ncnt);
            w.put(';');
        }
        for (uint8_t i = 0; i < f.reportCount && i < MC5_REPORTS_MAX; i++)
        {
            const Mc5Report &q = f.report[i];
            if (q.cntKnown)
            {
                w.num(q.cnt);
                w.put(',');
            }
            w.num(q.rssi);
            w.put(',');
            w.fixed(q.snr, 0);
            w.put(';');
        }
        break;
    default: // MC5_HN: "R<heard>;N<n>[+];{call,snr;}"
    {
        uint8_t kept = 0;
        for (uint8_t i = 0; i < r.n; i++)
            kept += r.st[i] == 1 && !f.heard[i].collision;
        info.hnDropped = (uint8_t)(r.n - kept);
        w.put('R');
        w.num(f.ncnt);
        w.str(";N");
        w.num(kept);
        if (f.truncated || info.hnDropped)
            w.put('+');
        w.put(';');
        for (uint8_t i = 0; i < r.n; i++)
            if (r.st[i] == 1 && !f.heard[i].collision)
            {
                w.str(r.call[i]);
                w.put(',');
                w.fixed(f.heard[i].snr, 0);
                w.put(';');
            }
        break;
    }
    }
    if (w.over)
        return err(MC4_DROP_LONG);

    // 3. trailer: hardware, firmware, last hop
    if (f.type == MC5_HEY)
    {
        hw = f.hw;
        fw = f.fw;
        sub = f.fwSub;
        info.senderKnown = true;
        who.hw = hw;
    }
    else
    {
        hw = who.hw;
        fw = who.fw;
        sub = who.sub;
        info.senderKnown = who.known;
    }
    uint8_t lastHw = 0;
    if (lastHop)
    {
        const uint8_t lh = lastHop == sender ? who.hw : senderOf(env, lastHop).hw;
        lastHw = (uint8_t)((lh & 0x7F) | 0x80);
    }
    if (!trailer(w, hw, env.mod, fw, lastHw, sub))
        return err(MC4_DROP_LONG);
    return (int)w.n;
}

const char *mc4DropName(int reason)
{
    static const char *const names[MC4_DROP_COUNT] = {"?", "text_kind", "text_data", "nul", "long", "path", "sender", "dest", "type", "hey_path", "rm"};
    int i = reason < 0 ? -reason : reason;
    return i >= 1 && i < MC4_DROP_COUNT ? names[i] : "?";
}
