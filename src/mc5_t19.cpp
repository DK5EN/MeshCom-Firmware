// MC5-APP-01: type 19, offer of an image, voice message or file (docs/architecture/13-mc5-frame-format.md, "Types 16 to 23").
#include "mc5_body.h"

namespace
{
const uint8_t kBack = 1;   // flags bit 0: return path follows

uint32_t sizeLimit(uint8_t kind)
{
    return kind == MC5_K_IMAGE ? MC5_IMAGE_MAX : kind == MC5_K_VOICE ? MC5_VOICE_MAX : kind == MC5_K_FILE ? MC5_FILE_MAX : 0;
}

bool nameByteOk(uint8_t c) { return c >= 0x20 && c != 0x7F && c != '/' && c != '\\'; }

// The value checks both directions share: xid, kind, size, block length and the number of blocks.
bool fieldsOk(const Mc5Offer &v)
{
    return v.xid != 0 && v.size >= 1 && v.size <= sizeLimit(v.kind) && v.blockLen >= 1 && v.blockLen <= MC5_BLOCK_MAX &&
           (v.size + v.blockLen - 1) / v.blockLen <= MC5_BLOCKS_MAX;
}
}  // namespace

int mc5T19Encode(const Mc5Offer &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    size_t n = 0;
    while (n <= MC5_NAME_MAX && v.name[n])
        n++;
    w.need(fieldsOk(v) && n <= MC5_NAME_MAX);
    for (size_t i = 0; i < n; i++)
        w.need(nameByteOk((uint8_t)v.name[i]));
    w.station(v.to);
    w.u16(v.xid);
    w.u8(v.kind);
    w.u8(v.format);
    w.u24(v.size);
    w.u8(v.blockLen);
    w.bytes(v.digest, sizeof v.digest);
    w.u8(v.hasBack ? kBack : 0);
    if (v.hasBack)
        w.path(v.back);
    w.bytes((const uint8_t *)v.name, n);
    return w.end();
}

int mc5T19Decode(const uint8_t *in, size_t len, Mc5Offer &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Offer t;
    memset(&t, 0, sizeof t);
    r.station(t.to);
    t.xid = r.u16();
    t.kind = r.u8();
    t.format = r.u8();
    t.size = r.u24();
    t.blockLen = r.u8();
    r.copy(t.digest, sizeof t.digest);
    const uint8_t flags = r.u8();
    r.need(flags <= kBack);
    if (flags & kBack)
    {
        t.hasBack = true;
        r.path(t.back);
    }
    const size_t n = r.left();
    if (n > MC5_NAME_MAX)
        r.fail(MC5_E_LENGTH);
    const uint8_t *name = r.take(n);
    if (r.ok())
    {
        r.need(fieldsOk(t));
        for (size_t i = 0; i < n; i++)
            r.need(nameByteOk(name[i]));
        memcpy(t.name, name, n);
    }
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
