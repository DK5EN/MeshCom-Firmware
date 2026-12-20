// MeshCom 5 type 20, block: station, 2 bytes transfer number, 1 byte index 0..254, 1 byte flags (bit 0 poll), data (the rest, 1..180).
// Layout: docs/architecture/13-mc5-frame-format.md, "Types 16 to 23". Largest body: 9 character call + SSID + 4 + 180 = 194 bytes.
#include "mc5_body.h"

int mc5T20Encode(const Mc5Block &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.station(v.to);
    w.need(v.xid != 0);
    w.u16(v.xid);
    w.need(v.index < MC5_BLOCKS_MAX);
    w.u8(v.index);
    w.u8(v.poll ? 1 : 0);
    if (v.len < 1 || v.len > MC5_BLOCK_MAX)
        w.fail(MC5_E_LENGTH);
    w.bytes(v.data, v.len);
    return w.end();
}

int mc5T20Decode(const uint8_t *in, size_t len, Mc5Block &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Block t;
    memset(&t, 0, sizeof t);
    r.station(t.to);
    t.xid = r.u16();
    r.need(t.xid != 0);
    t.index = r.u8();
    r.need(t.index < MC5_BLOCKS_MAX);
    const uint8_t flags = r.u8();
    r.need((flags & 0xFE) == 0);
    t.poll = (flags & 1) != 0;
    const size_t n = r.left();
    if (r.ok() && (n < 1 || n > MC5_BLOCK_MAX))
        r.fail(MC5_E_LENGTH);
    t.data = r.take(n);
    t.len = (uint8_t)n;
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
