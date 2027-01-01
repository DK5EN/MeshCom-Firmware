// The texts of the T-Deck message bubbles, and the bubble list, in PSRAM (TD-20). Arduino String and std::vector take
// blocks below 4 kB from internal RAM, and 16 chats of 50 bubbles do not fit there.
#pragma once

#include <stdlib.h>
#include <string.h>
#include <utility>
#ifdef ARDUINO
#include <Arduino.h>   // String, ps_malloc
#endif

// A text that is set and read; build a changed one in a String and assign it.
class MsgText
{
public:
    MsgText() = default;
    MsgText(const char *s) { set(s); }
    MsgText(const MsgText &o) { set(o.p_); }
    MsgText(MsgText &&o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~MsgText() { free(p_); }
    MsgText &operator=(const MsgText &o)
    {
        set(o.p_);
        return *this;
    }
    MsgText &operator=(MsgText &&o) noexcept
    {
        std::swap(p_, o.p_);
        return *this;
    }
    MsgText &operator=(const char *s)
    {
        set(s);
        return *this;
    }
#ifdef ARDUINO
    MsgText(const String &s) { set(s.c_str()); }
    MsgText &operator=(const String &s)
    {
        set(s.c_str());
        return *this;
    }
    operator String() const { return String(c_str()); }
#endif

    const char *c_str() const { return p_ != nullptr ? p_ : ""; }
    size_t length() const { return p_ != nullptr ? strlen(p_) : 0; }

    friend bool operator==(const MsgText &a, const MsgText &b) { return strcmp(a.c_str(), b.c_str()) == 0; }

private:
    // copy before free: `s` may point into the old text. No PSRAM left: the text is empty.
    void set(const char *s)
    {
        char *p = nullptr;
        const size_t n = s != nullptr ? strlen(s) : 0;
        if(n > 0)
        {
            p = (char *)ps_malloc(n + 1);
            if(p != nullptr)
                memcpy(p, s, n + 1);
        }
        free(p_);
        p_ = p;
    }

    char *p_ = nullptr;
};

template <class T> struct MsgPsAlloc
{
    typedef T value_type;
    MsgPsAlloc() = default;
    template <class U> MsgPsAlloc(const MsgPsAlloc<U> &) {}
    T *allocate(size_t n)
    {
        void *p = ps_malloc(n * sizeof(T));
        if(p == nullptr)
            p = malloc(n * sizeof(T));
        if(p == nullptr)
            abort();   // as operator new does without exceptions
        return static_cast<T *>(p);
    }
    void deallocate(T *p, size_t) { free(p); }
};
template <class T, class U> bool operator==(const MsgPsAlloc<T> &, const MsgPsAlloc<U> &) { return true; }
template <class T, class U> bool operator!=(const MsgPsAlloc<T> &, const MsgPsAlloc<U> &) { return false; }
