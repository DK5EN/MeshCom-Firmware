// MeshCom 5 type 22, EMCOM proof: key number, UTC, 1..10 (id, hash) pairs, signature. Nothing is verified here.
#include "mc5_body.h"

int mc5T22Encode(const Mc5Proof &v, uint8_t *out, size_t cap)
{
    Mc5Writer w(out, cap);
    w.need(v.count >= 1 && v.count <= MC5_PROOF_MAX);
    w.bytes(v.keyId, sizeof v.keyId);
    w.u32(v.utc);
    w.u8(v.count);
    for (size_t i = 0; i < v.count && i < MC5_PROOF_MAX; i++)
    {
        w.need((v.entry[i].id & ~MC5_ID_MASK) == 0);
        w.u32(v.entry[i].id);
        w.bytes(v.entry[i].hash, sizeof v.entry[i].hash);
    }
    w.bytes(v.sig, sizeof v.sig);
    return w.end();
}

int mc5T22Decode(const uint8_t *in, size_t len, Mc5Proof &v)
{
    memset(&v, 0, sizeof v);
    Mc5Reader r(in, len);
    Mc5Proof t;
    memset(&t, 0, sizeof t);
    r.copy(t.keyId, sizeof t.keyId);
    t.utc = r.u32();
    t.count = r.u8();
    r.need(t.count >= 1 && t.count <= MC5_PROOF_MAX);
    for (size_t i = 0; r.ok() && i < t.count; i++)
    {
        t.entry[i].id = r.u32();
        r.need((t.entry[i].id & ~MC5_ID_MASK) == 0);
        r.copy(t.entry[i].hash, sizeof t.entry[i].hash);
    }
    r.copy(t.sig, sizeof t.sig);
    const int e = r.end();
    if (e)
        return e;
    v = t;
    return 0;
}
