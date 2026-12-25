// MeshCom 5 text compression, text kind 1: see mc5_text.h and tools/lora_corpus/mc5_text_table.py
// (the reference; this file must match it bit for bit). No Arduino, heap, String, float or RAM table.
#include "mc5_text.h"

#include "mc5_text_table.h"

namespace
{
const uint32_t kHalf = 0x80000000u;
const uint32_t kQ1 = 0x40000000u;
const uint32_t kQ3 = 0xC0000000u;
const unsigned kEos = 256;
const unsigned kBos = 256;
// Renormalisation: every pass shifts one bit out of the 32-bit interval, after 32 passes it is the full range again.
const unsigned kMaxShift = 32;

// Frequencies of a context slot: end symbol, symbols kMc5CtxStart[slot]..[slot + 1], escape.
// slot -1 = no table for this context (order 0 only).
int slotOf(unsigned prev)
{
    int slot = 0;
    if (prev != kBos)
    {
        slot = -1;
        for (unsigned i = 0; i < sizeof(kMc5CtxKey); i++)
        {
            if (kMc5CtxKey[i] == prev)
            {
                slot = (int)i + 1;
                break;
            }
        }
        if (slot < 0)
            return -1;
    }
    if (kMc5CtxStart[slot + 1] == kMc5CtxStart[slot] && kMc5CtxEos[slot] == 0)
        return -1;
    return slot;
}

uint32_t slotTotal(int slot)
{
    uint32_t total = (uint32_t)kMc5CtxEos[slot] + kMc5CtxEsc[slot];
    for (unsigned i = kMc5CtxStart[slot]; i < kMc5CtxStart[slot + 1]; i++)
        total += kMc5Freq[i];
    return total;
}

struct Encoder
{
    uint8_t *out;
    size_t limit; // bytes that may be non-zero: min(cap, len - 1)
    size_t pos;   // bytes produced so far, zero bytes past the limit are only counted
    size_t used;  // length without trailing zero bytes
    bool fail;
    uint32_t low, high;
    uint32_t pending;
    unsigned acc, nbits;

    void putByte(unsigned b)
    {
        if (b != 0)
        {
            if (pos >= limit)
                fail = true;
            else
            {
                out[pos] = (uint8_t)b;
                used = pos + 1;
            }
        }
        else if (pos < limit)
            out[pos] = 0;
        pos++;
    }
    void putBit(unsigned bit)
    {
        acc = (acc << 1) | bit;
        if (++nbits == 8)
        {
            putByte(acc);
            acc = 0;
            nbits = 0;
        }
    }
    void emit(unsigned bit)
    {
        putBit(bit);
        for (; pending; pending--)
            putBit(bit ^ 1u);
    }
    void encode(uint32_t lo, uint32_t hi, uint32_t total)
    {
        const uint64_t rng = (uint64_t)high - low + 1;
        high = low + (uint32_t)(rng * hi / total) - 1;
        low = low + (uint32_t)(rng * lo / total);
        for (unsigned k = 0; k < kMaxShift; k++)
        {
            if (high < kHalf)
                emit(0);
            else if (low >= kHalf)
            {
                emit(1);
                low -= kHalf;
                high -= kHalf;
            }
            else if (low >= kQ1 && high < kQ3)
            {
                pending++;
                low -= kQ1;
                high -= kQ1;
            }
            else
                break;
            low <<= 1;
            high = (high << 1) | 1u;
        }
    }
    void finish()
    {
        pending++;
        emit(low < kQ1 ? 0 : 1);
        while (nbits)
            putBit(0);
    }
    void put(unsigned prev, unsigned s)
    {
        const int slot = slotOf(prev);
        if (slot >= 0)
        {
            const uint32_t total = slotTotal(slot);
            if (s == kEos)
            {
                if (kMc5CtxEos[slot])
                {
                    encode(0, kMc5CtxEos[slot], total);
                    return;
                }
            }
            else
            {
                uint32_t lo = kMc5CtxEos[slot];
                for (unsigned i = kMc5CtxStart[slot]; i < kMc5CtxStart[slot + 1]; i++)
                {
                    if (kMc5Sym[i] == s)
                    {
                        encode(lo, lo + kMc5Freq[i], total);
                        return;
                    }
                    lo += kMc5Freq[i];
                }
            }
            encode(total - kMc5CtxEsc[slot], total, total);
        }
        uint32_t lo = 0;
        for (unsigned i = 0; i < s; i++)
            lo += kMc5O0[i];
        encode(lo, lo + kMc5O0[s], kMc5O0Total);
    }
};

struct Decoder
{
    const uint8_t *in;
    size_t len;
    size_t bitpos;
    uint32_t low, high, value;
    uint64_t rng;
    bool bad;

    unsigned bit()
    {
        const size_t i = bitpos >> 3;
        const unsigned b = i < len ? (in[i] >> (7 - (bitpos & 7))) & 1u : 0u;
        bitpos++;
        return b;
    }
    uint32_t target(uint32_t total)
    {
        // A valid state always has low <= value <= high. Anything else is refused here, so the division is safe without
        // any argument about the steps before it.
        if (value < low || value > high)
        {
            bad = true;
            rng = 1;
            return 0;
        }
        rng = (uint64_t)high - low + 1;
        return (uint32_t)((((uint64_t)value - low + 1) * total - 1) / rng);
    }
    void consume(uint32_t lo, uint32_t hi, uint32_t total)
    {
        high = low + (uint32_t)(rng * hi / total) - 1;
        low = low + (uint32_t)(rng * lo / total);
        for (unsigned k = 0; k < kMaxShift; k++)
        {
            if (high < kHalf)
            {
            }
            else if (low >= kHalf)
            {
                low -= kHalf;
                high -= kHalf;
                value -= kHalf;
            }
            else if (low >= kQ1 && high < kQ3)
            {
                low -= kQ1;
                high -= kQ1;
                value -= kQ1;
            }
            else
                break;
            low <<= 1;
            high = (high << 1) | 1u;
            value = (value << 1) | bit();
        }
    }
    unsigned get(unsigned prev)
    {
        const int slot = slotOf(prev);
        if (slot >= 0)
        {
            const uint32_t total = slotTotal(slot);
            const uint32_t t = target(total);
            uint32_t lo = 0;
            if (t < kMc5CtxEos[slot])
            {
                consume(0, kMc5CtxEos[slot], total);
                return kEos;
            }
            lo = kMc5CtxEos[slot];
            for (unsigned i = kMc5CtxStart[slot]; i < kMc5CtxStart[slot + 1]; i++)
            {
                if (t < lo + kMc5Freq[i])
                {
                    consume(lo, lo + kMc5Freq[i], total);
                    return kMc5Sym[i];
                }
                lo += kMc5Freq[i];
            }
            consume(lo, total, total);
        }
        const uint32_t t = target(kMc5O0Total);
        uint32_t lo = 0;
        unsigned s = 0;
        while (s < 256 && t >= lo + kMc5O0[s])
            lo += kMc5O0[s++];
        consume(lo, lo + kMc5O0[s], kMc5O0Total);
        return s;
    }
};
} // namespace

size_t mc5TextPack(const uint8_t *in, size_t len, uint8_t *out, size_t cap)
{
    if (len == 0 || len > MC5_TEXT_MAX)
        return 0;
    Encoder e;
    e.out = out;
    e.limit = len - 1 < cap ? len - 1 : cap;
    e.pos = e.used = 0;
    e.fail = false;
    e.low = 0;
    e.high = 0xFFFFFFFFu;
    e.pending = 0;
    e.acc = e.nbits = 0;
    unsigned prev = kBos;
    for (size_t i = 0; i <= len && !e.fail; i++)
    {
        const unsigned s = i < len ? in[i] : kEos;
        e.put(prev, s);
        prev = s;
    }
    if (!e.fail)
        e.finish();
    return e.fail ? 0 : e.used; // used == 0: an all-zero code, which the reader rejects: send plain
}

int mc5TextUnpack(const uint8_t *in, size_t len, uint8_t *out, size_t cap)
{
    if (len == 0 || in[len - 1] == 0)
        return -1;
    if (cap > MC5_TEXT_MAX)
        cap = MC5_TEXT_MAX;
    Decoder d;
    d.in = in;
    d.len = len;
    d.bitpos = 0;
    d.low = 0;
    d.high = 0xFFFFFFFFu;
    d.value = 0;
    d.rng = 0;
    d.bad = false;
    for (int i = 0; i < 32; i++)
        d.value = (d.value << 1) | d.bit();
    // One symbol per pass, at most cap characters and the end symbol: a text without an end symbol by then is refused.
    unsigned prev = kBos;
    for (size_t n = 0; n <= cap; n++)
    {
        const unsigned s = d.get(prev);
        if (d.bad)
            return -1;
        if (s == kEos)
            return n <= len ? -1 : (int)n;
        if (n == cap)
            return -1;
        out[n] = (uint8_t)s;
        prev = s;
    }
    return -1;
}
