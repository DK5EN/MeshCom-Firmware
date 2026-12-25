// MC5-APP-01: type 21, status of a transfer. Layout: docs/architecture/13-mc5-frame-format.md, "Types 16 to 23".
#include "mc5_body.h"

namespace
{
const uint8_t kFlagPath = 0x01;

// The checks of both directions: transfer number, state, reason, block map.
bool valueOk(const Mc5Status &v)
{
    if (v.xid == 0 || v.state < MC5_X_ACCEPT || v.state > MC5_X_FAILED || v.reason > MC5_R_NOT_LISTENING)
        return false;
    if (v.mapLen > sizeof v.map)
        return false;
    if (v.mapLen == 0)
        return true;
    if (v.map[v.mapLen - 1] == 0)
        return false;
    return v.mapLen < sizeof v.map || !(v.map[31] & 1);   // block 255 does not exist
}
} // namespace

int mc5T21Encode(const Mc5Status &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.need(valueOk(v));
    w.station(v.to);
    w.u16(v.xid);
    w.u8(v.state);
    w.u8(v.reason);
    w.u8(v.hasPath ? kFlagPath : 0);
    if (v.hasPath)
        w.path(v.path);
    w.bytes(v.map, v.mapLen);
    return w.end();
}

int mc5T21Decode(const uint8_t *in, size_t len, Mc5Status &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Status t;
    memset(&t, 0, sizeof t);
    r.station(t.to);
    t.xid = r.u16();
    t.state = r.u8();
    t.reason = r.u8();
    const uint8_t flags = r.u8();
    r.need((flags & ~kFlagPath) == 0);
    t.hasPath = (flags & kFlagPath) != 0;
    if (t.hasPath)
        r.path(t.path);
    const size_t n = r.left();
    r.need(n <= sizeof t.map);
    if (r.ok())
    {
        t.mapLen = (uint8_t)n;
        r.copy(t.map, n);
    }
    r.need(valueOk(t));
    if (!r.ok())
        return r.end();
    v = t;
    return 0;
}
