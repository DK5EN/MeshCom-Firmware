// MC5-APP-01: codec of the 0x4D frames between node and apps, see mc5_link.h and docs/mc5-app-api.md.
// No Arduino, heap, static RAM or logging. Integers little endian.
#include "mc5_link.h"

#include <string.h>

namespace
{
const size_t kHead = 3;         // length / 0x4D and operation, in either order
const size_t kCallMax = 12;     // longest callsign a builder copies
const size_t kDestTextMax = 15; // SEND_TEXT destination
const size_t kDestXferMax = 12; // TX_START destination
const uint8_t kMapLen = 32;     // RX_HAVE bit map

// Reads the frame body from the front; a read past the end sets bad and returns zeros.
struct Cur
{
    const uint8_t *p;
    size_t n;
    bool bad;
    uint8_t u8()
    {
        if (n < 1)
        {
            bad = true;
            return 0;
        }
        n--;
        return *p++;
    }
    uint16_t u16()
    {
        const uint16_t lo = u8();
        return (uint16_t)(lo | (uint16_t)u8() << 8);
    }
    uint32_t u32()
    {
        const uint32_t lo = u16();
        return lo | (uint32_t)u16() << 16;
    }
    const uint8_t *take(size_t k)
    {
        if (n < k)
        {
            bad = true;
            return NULL;
        }
        const uint8_t *r = p;
        p += k;
        n -= k;
        return r;
    }
};

// Reads a string of lo..hi bytes: MC5_E_RANGE for a length outside, MC5_E_LENGTH if the frame ends first.
int readStr(Cur &c, size_t lo, size_t hi, Mc5LinkStr &s)
{
    const uint8_t len = c.u8();
    if (c.bad)
        return MC5_E_LENGTH;
    if (len < lo || len > hi)
        return MC5_E_RANGE;
    const uint8_t *b = c.take(len);
    if (c.bad)
        return MC5_E_LENGTH;
    s.s = (const char *)b;
    s.len = len;
    return 0;
}

// The rest of the body as data: at least lo bytes (shorter: MC5_E_LENGTH), at most hi.
int readRest(Cur &c, size_t lo, size_t hi, Mc5LinkIn &v)
{
    if (c.bad || c.n < lo || c.n > hi)
        return MC5_E_LENGTH;
    v.data = c.p;
    v.dataLen = (uint8_t)c.n;
    c.p += c.n;
    c.n = 0;
    return 0;
}

int parseBody(Cur &c, Mc5LinkIn &v)
{
    int e;
    switch (v.op)
    {
    case MC5_OP_QUERY:
        return 0;
    case MC5_OP_SEND_TEXT:
        v.ref = c.u16();
        v.prio = c.u8();
        if (c.bad)
            return MC5_E_LENGTH;
        if (v.prio > 2)
            return MC5_E_RANGE;
        if ((e = readStr(c, 1, kDestTextMax, v.dest)) != 0)
            return e;
        {
            const uint8_t more = c.u8();
            if (c.bad)
                return MC5_E_LENGTH;
            v.more = (more & 1) != 0;
            v.piece = more >> 1;
        }
        if ((e = readRest(c, 0, MC5_LINK_MAX, v)) != 0)
            return e;
        return (v.more && v.dataLen == 0) ? MC5_E_RANGE : 0;
    case MC5_OP_TX_START:
        v.ref = c.u16();
        v.kind = c.u8();
        v.format = c.u8();
        v.size = c.u32();
        for (uint8_t i = 0; i < 8; i++)
            v.digest[i] = c.u8();
        if (c.bad)
            return MC5_E_LENGTH;
        if (v.ref == 0 || v.kind < 1 || v.kind > 3 || v.size == 0)
            return MC5_E_RANGE;
        if ((e = readStr(c, 1, kDestXferMax, v.dest)) != 0)
            return e;
        return readStr(c, 0, MC5_NAME_MAX, v.name);
    case MC5_OP_TX_DATA:
        v.ref = c.u16();
        v.index = c.u8();
        if (c.bad)
            return MC5_E_LENGTH;
        if (v.ref == 0 || v.index > MC5_BLOCKS_MAX - 1)
            return MC5_E_RANGE;
        return readRest(c, 1, MC5_BLOCK_MAX, v);
    case MC5_OP_CANCEL:
    case MC5_OP_RX_ACK:
    case MC5_OP_RX_DONE:
    {
        v.ref = c.u16();
        const uint8_t x = c.u8();
        if (c.bad)
            return MC5_E_LENGTH;
        if (v.ref == 0)
            return MC5_E_RANGE;
        if (v.op == MC5_OP_RX_ACK)
        {
            if (x > MC5_BLOCKS_MAX - 1)
                return MC5_E_RANGE;
            v.index = x;
        }
        else
        {
            if (x > 1)
                return MC5_E_RANGE;
            if (v.op == MC5_OP_CANCEL)
                v.dir = x;
            else
                v.result = x;
        }
        return 0;
    }
    case MC5_OP_PROOF_TX:
    case MC5_OP_KEY_TX:
        v.ref = c.u16();
        return readRest(c, 1, MC5_LINK_MAX, v);
    case MC5_OP_RX_HAVE:
        v.ref = c.u16();
        if (c.bad)
            return MC5_E_LENGTH;
        if (v.ref == 0)
            return MC5_E_RANGE;
        v.data = c.take(kMapLen);
        if (c.bad)
            return MC5_E_LENGTH;
        v.dataLen = kMapLen;
        return 0;
    default:
        return MC5_E_TYPE;
    }
}

// Writes the node's frames: size first with add*(), then one check, then the bytes.
struct Out
{
    uint8_t *p;
    size_t pos;
    void u8(uint8_t b) { p[pos++] = b; }
    void u16(uint16_t x)
    {
        u8((uint8_t)x);
        u8((uint8_t)(x >> 8));
    }
    void u32(uint32_t x)
    {
        u16((uint16_t)x);
        u16((uint16_t)(x >> 16));
    }
    void bytes(const uint8_t *b, size_t n)
    {
        if (n)
            memcpy(p + pos, b, n);
        pos += n;
    }
    void str(const char *s, size_t n)
    {
        bytes((const uint8_t *)s, n);
    }
};

size_t textLen(const char *s, size_t max)
{
    size_t n = 0;
    if (s != NULL)
        while (n < max && s[n] != '\0')
            n++;
    return n;
}

// Starts a frame of `total` bytes: MC5_E_LENGTH if it is longer than allowed or than cap.
int begin(Out &o, size_t total, uint8_t op, uint8_t *out, size_t cap)
{
    if (total > MC5_LINK_MAX || total > cap || out == NULL)
        return MC5_E_LENGTH;
    o.p = out;
    o.pos = 0;
    o.u8(MC5_LINK_TYPE);
    o.u8((uint8_t)total);
    o.u8(op);
    return 0;
}

// Frame with a callsign string and a body: PROOF_RX, KEY_RX.
int callBody(uint8_t op, const char *from, const uint8_t *body, size_t n, uint8_t *out, size_t cap)
{
    if (n == 0 || body == NULL)
        return MC5_E_RANGE;
    const size_t fl = textLen(from, kCallMax);
    Out o;
    const int e = begin(o, kHead + 1 + fl + n, op, out, cap);
    if (e != 0)
        return e;
    o.u8((uint8_t)fl);
    o.str(from, fl);
    o.bytes(body, n);
    return (int)o.pos;
}

int xferState(uint8_t op, uint16_t xid, uint8_t state, uint8_t reason, uint8_t done, uint8_t total, uint8_t *out, size_t cap)
{
    Out o;
    const int e = begin(o, kHead + 6, op, out, cap);
    if (e != 0)
        return e;
    o.u16(xid);
    o.u8(state);
    o.u8(reason);
    o.u8(done);
    o.u8(total);
    return (int)o.pos;
}
} // namespace

int mc5LinkParse(const uint8_t *in, size_t len, Mc5LinkIn &v)
{
    memset(&v, 0, sizeof(v));
    if (in == NULL || len < kHead)
        return MC5_E_LENGTH;
    const size_t flen = in[0];
    if (flen < kHead || flen > len || flen > MC5_LINK_MAX)
        return MC5_E_LENGTH;
    if (in[1] != MC5_LINK_TYPE)
        return MC5_E_TYPE;
    v.op = in[2];
    Cur c = {in + kHead, flen - kHead, false};
    const int e = parseBody(c, v);
    if (e == MC5_E_TYPE)
    {
        Cur r = {in + kHead, flen - kHead, false};   // the ERROR answer needs the number the app put first
        v.ref = r.u16();
        if (r.bad)
            v.ref = 0;
    }
    return e;
}

int mc5LinkState(const Mc5LinkState &v, uint8_t *out, size_t cap)
{
    const size_t cl = textLen(v.call, kCallMax);
    Out o;
    const int e = begin(o, kHead + 1 + 1 + 4 + 1 + 2 + 12 + 2 + 2 + 1 + cl, MC5_OP_STATE, out, cap);
    if (e != 0)
        return e;
    o.u8(MC5_LINK_API);
    o.u8(v.listen);
    o.u32(v.features);
    o.u8(MC5_BLOCK_MAX);
    o.u16(v.textMax);
    o.u32(MC5_IMAGE_MAX);
    o.u32(MC5_VOICE_MAX);
    o.u32(MC5_FILE_MAX);
    o.u16(v.txXid);
    o.u16(v.rxXid);
    o.u8((uint8_t)cl);
    o.str(v.call, cl);
    return (int)o.pos;
}

int mc5LinkSent(uint16_t ref, uint8_t result, uint8_t parts, uint32_t id, uint8_t *out, size_t cap)
{
    Out o;
    const int e = begin(o, kHead + 8, MC5_OP_SENT, out, cap);
    if (e != 0)
        return e;
    o.u16(ref);
    o.u8(result);
    o.u8(parts);
    o.u32(id);
    return (int)o.pos;
}

int mc5LinkTxNeed(uint16_t xid, uint8_t index, uint8_t count, uint8_t *out, size_t cap)
{
    Out o;
    const int e = begin(o, kHead + 4, MC5_OP_TX_NEED, out, cap);
    if (e != 0)
        return e;
    o.u16(xid);
    o.u8(index);
    o.u8(count);
    return (int)o.pos;
}

int mc5LinkTxState(uint16_t xid, uint8_t state, uint8_t reason, uint8_t done, uint8_t total, uint8_t *out, size_t cap)
{
    return xferState(MC5_OP_TX_STATE, xid, state, reason, done, total, out, cap);
}

int mc5LinkRxState(uint16_t xid, uint8_t state, uint8_t reason, uint8_t done, uint8_t total, uint8_t *out, size_t cap)
{
    return xferState(MC5_OP_RX_STATE, xid, state, reason, done, total, out, cap);
}

int mc5LinkRxOffer(const char *from, const Mc5Offer &o, uint8_t *out, size_t cap)
{
    const size_t fl = textLen(from, kCallMax);
    const size_t nl = textLen(o.name, MC5_NAME_MAX);
    Out w;
    const int e = begin(w, kHead + 2 + 1 + fl + 1 + 1 + 4 + 1 + 8 + 1 + nl, MC5_OP_RX_OFFER, out, cap);
    if (e != 0)
        return e;
    w.u16(o.xid);
    w.u8((uint8_t)fl);
    w.str(from, fl);
    w.u8(o.kind);
    w.u8(o.format);
    w.u32(o.size);
    w.u8(o.blockLen);
    w.bytes(o.digest, 8);
    w.u8((uint8_t)nl);
    w.str(o.name, nl);
    return (int)w.pos;
}

int mc5LinkRxData(uint16_t xid, uint8_t index, const uint8_t *data, size_t n, uint8_t *out, size_t cap)
{
    if (n == 0 || n > MC5_BLOCK_MAX || data == NULL)
        return MC5_E_RANGE;
    Out o;
    const int e = begin(o, kHead + 3 + n, MC5_OP_RX_DATA, out, cap);
    if (e != 0)
        return e;
    o.u16(xid);
    o.u8(index);
    o.bytes(data, n);
    return (int)o.pos;
}

int mc5LinkProofRx(const char *from, const uint8_t *body, size_t n, uint8_t *out, size_t cap)
{
    return callBody(MC5_OP_PROOF_RX, from, body, n, out, cap);
}

int mc5LinkKeyRx(const char *from, const uint8_t *body, size_t n, uint8_t *out, size_t cap)
{
    return callBody(MC5_OP_KEY_RX, from, body, n, out, cap);
}

int mc5LinkError(uint8_t op, uint16_t ref, uint8_t reason, uint8_t *out, size_t cap)
{
    Out o;
    const int e = begin(o, kHead + 4, MC5_OP_ERROR, out, cap);
    if (e != 0)
        return e;
    o.u8(op);
    o.u16(ref);
    o.u8(reason);
    return (int)o.pos;
}
