// MC5-APP-01: body of type 23, EMCOM key (docs/architecture/13-mc5-frame-format.md). No cryptography: nothing is verified here.
#include "mc5_body.h"

int mc5T23Encode(const Mc5Key &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.u8(v.revoke ? 1 : 0);
    w.u32(v.created);
    w.bytes(v.pub, sizeof v.pub);
    w.bytes(v.sig, sizeof v.sig);
    return w.end();
}

int mc5T23Decode(const uint8_t *in, size_t len, Mc5Key &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Key t;
    memset(&t, 0, sizeof t);
    const uint8_t flags = r.u8();
    r.need(!(flags & 0xFE));
    t.revoke = flags & 1;
    t.created = r.u32();
    r.copy(t.pub, sizeof t.pub);
    r.copy(t.sig, sizeof t.sig);
    if (r.end())
        return r.end();
    v = t;
    return 0;
}
