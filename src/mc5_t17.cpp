// MC5-APP-01: body of type 17, text with return path. Layout: docs/architecture/13-mc5-frame-format.md, "Types 16 to 23".
// station, flags (bit 0 ACK request, bits 1 and 2 text kind, rest reserved 0), path, text (the rest, 1 byte or more).
#include "mc5_body.h"

int mc5T17Encode(const Mc5TextPath &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.station(v.to);
    w.need(v.textKind <= 3);
    w.u8((uint8_t)((v.ackRequest ? 1 : 0) | (v.textKind & 3) << 1));
    w.path(v.back);
    if (v.textLen == 0)
        w.fail(MC5_E_LENGTH);
    w.bytes(v.text, v.textLen);
    return w.end();
}

int mc5T17Decode(const uint8_t *in, size_t len, Mc5TextPath &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5TextPath t;
    memset(&t, 0, sizeof t);
    r.station(t.to);
    const uint8_t flags = r.u8();
    r.need(flags < 8);
    t.ackRequest = (flags & 1) != 0;
    t.textKind = (uint8_t)(flags >> 1 & 3);
    r.path(t.back);
    const size_t n = r.left();             // at most MC5_TEXT_MAX, the reader refuses longer bodies
    t.text = r.take(n);
    t.textLen = (uint8_t)n;
    if (n == 0)
        r.fail(MC5_E_LENGTH);
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
