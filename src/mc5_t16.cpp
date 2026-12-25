// MC5-APP-01: body of type 16, path ACK. Layout: docs/architecture/13-mc5-frame-format.md, "Types 16 to 23".
// station, 1 byte flags (bit 0 reject), 2 bytes ACK number 0..999, path.
#include "mc5_body.h"

int mc5T16Encode(const Mc5PathAck &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.station(v.to);
    w.u8(v.rej ? 1 : 0);
    w.need(v.ackNo <= 999);
    w.u16(v.ackNo);
    w.path(v.path);
    return w.end();
}

int mc5T16Decode(const uint8_t *in, size_t len, Mc5PathAck &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5PathAck t;
    memset(&t, 0, sizeof t);
    r.station(t.to);
    const uint8_t flags = r.u8();
    r.need((flags & 0xFE) == 0);
    t.rej = (flags & 1) != 0;
    t.ackNo = r.u16();
    r.need(t.ackNo <= 999);
    r.path(t.path);
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
