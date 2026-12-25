// MeshCom 5 type 18, time: 4 bytes UTC, 1 byte source 0..3, 1 byte largest error in seconds (255 not known). Layout: mc5_frames.h.
#include "mc5_body.h"

int mc5T18Encode(const Mc5Time &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.need(v.source <= MC5_TIME_RTC);
    w.u32(v.utc);
    w.u8(v.source);
    w.u8(v.errSec);
    return w.end();
}

int mc5T18Decode(const uint8_t *in, size_t len, Mc5Time &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Time t;
    t.utc = r.u32();
    t.source = r.u8();
    t.errSec = r.u8();
    r.need(t.source <= MC5_TIME_RTC);
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
