// MC5-APP-01: bounded reader and writer for the bodies of mc5_frames.h. Header only, pure C++11, no heap, no static RAM.
// Both latch the first problem: after it every read gives 0 and every write is dropped, so the caller checks once at the end.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mc5_frames.h"

static inline bool mc5StationOk(const Mc5Station &s)
{
    size_t n = 0;
    while (n < sizeof s.call && s.call[n])
    {
        const char c = s.call[n++];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return false;
    }
    return n >= 1 && n <= 9 && s.ssid <= 110;
}

class Mc5Writer
{
public:
    Mc5Writer(uint8_t *out, size_t cap) : p_(out), cap_(cap < MC5_TEXT_MAX ? cap : MC5_TEXT_MAX), n_(0), err_(0) {}
    void fail(int e) { if (!err_) err_ = e; }
    void need(bool ok) { if (!ok) fail(MC5_E_RANGE); }
    void u8(uint8_t v) { if (err_) return; if (n_ >= cap_) { err_ = MC5_E_LENGTH; return; } p_[n_++] = v; }
    void u16(uint16_t v) { u8((uint8_t)(v >> 8)); u8((uint8_t)v); }
    void u24(uint32_t v) { need(v < 0x1000000u); u8((uint8_t)(v >> 16)); u16((uint16_t)v); }
    void u32(uint32_t v) { u16((uint16_t)(v >> 16)); u16((uint16_t)v); }
    void bytes(const uint8_t *d, size_t n) { need(d || !n); for (size_t i = 0; i < n && !err_; i++) u8(d[i]); }
    void station(const Mc5Station &s)      // ASCII base callsign, then 0x80 + SSID code (as the sender in the header)
    {
        need(mc5StationOk(s));
        for (size_t i = 0; !err_ && i < 9 && s.call[i]; i++)
            u8((uint8_t)s.call[i]);
        u8((uint8_t)(0x80 + s.ssid));
    }
    void path(const Mc5Path &p)            // 1 byte count 0..15, 2 bytes per relay
    {
        need(p.count <= MC5_RELAYS_MAX);
        u8(p.count);
        for (size_t i = 0; !err_ && i < p.count; i++)
            u16(p.hash[i]);
    }
    int end() const { return err_ ? err_ : (int)n_; }

private:
    uint8_t *p_; size_t cap_, n_; int err_;
};

class Mc5Reader
{
public:
    Mc5Reader(const uint8_t *in, size_t len) : p_(in), len_(len), n_(0), err_(len > MC5_TEXT_MAX || (!in && len) ? MC5_E_LENGTH : 0) {}
    void fail(int e) { if (!err_) err_ = e; }
    void need(bool ok) { if (!ok) fail(MC5_E_RANGE); }
    bool ok() const { return !err_; }
    size_t left() const { return err_ ? 0 : len_ - n_; }
    uint8_t u8() { if (err_) return 0; if (n_ >= len_) { err_ = MC5_E_LENGTH; return 0; } return p_[n_++]; }
    uint16_t u16() { const uint16_t a = u8(); return (uint16_t)(a << 8 | u8()); }
    uint32_t u24() { const uint32_t a = u8(); return a << 16 | u16(); }
    uint32_t u32() { const uint32_t a = u16(); return a << 16 | u16(); }
    const uint8_t *take(size_t n) { if (err_ || n > len_ - n_) { fail(MC5_E_LENGTH); return nullptr; } const uint8_t *r = p_ + n_; n_ += n; return r; }
    void copy(uint8_t *out, size_t n) { const uint8_t *s = take(n); if (s) memcpy(out, s, n); }
    void station(Mc5Station &s)
    {
        memset(&s, 0, sizeof s);
        for (size_t i = 0; !err_; i++)
        {
            const uint8_t c = u8();
            if (c & 0x80) { s.ssid = (uint8_t)(c & 0x7F); break; }
            if (i >= 9 || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) { fail(MC5_E_RANGE); break; }   // also NUL
            s.call[i] = (char)c;
        }
        if (!err_)
            need(mc5StationOk(s));
    }
    void path(Mc5Path &p)
    {
        memset(&p, 0, sizeof p);
        const uint8_t n = u8();
        need(n <= MC5_RELAYS_MAX);
        for (size_t i = 0; !err_ && i < n; i++)
            p.hash[i] = u16();
        if (!err_)
            p.count = n;
    }
    int end() { if (!err_ && n_ != len_) err_ = MC5_E_LENGTH; return err_; }   // trailing bytes are an error

private:
    const uint8_t *p_; size_t len_, n_; int err_;
};
