// Minimaler Arduino-Ersatz fuer den nativen Testbuild (env:native).
//
// Zweck: Firmware-Uebersetzungseinheiten, deren Logik plattformunabhaengig ist,
// auf dem Entwicklungsrechner uebersetzbar und testbar machen — ohne die
// Firmware selbst umzubauen.
//
// Bewusst NICHT vollstaendig: hier steht nur, was die aktuell nativ getesteten
// Dateien brauchen. Fehlt etwas, faellt es beim Uebersetzen auf, nicht zur
// Laufzeit. Fuer den Zeitgeber gilt: millis() ist steuerbar (mc_test_set_millis),
// damit Zeitlogik ohne Warten geprueft werden kann.
#pragma once

#ifndef NATIVE_BUILD
#error "test/support/Arduino.h darf nur im nativen Testbuild verwendet werden"
#endif

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

// ---------------------------------------------------------------- Basistypen

typedef uint8_t byte;
typedef bool boolean;

#ifndef HIGH
#define HIGH 1
#define LOW 0
#endif

#ifndef PROGMEM
#define PROGMEM
#endif

#ifndef F
#define F(x) (x)
#endif

#ifndef HEX
#define HEX 16
#endif

// ------------------------------------------------------------------ Zeitgeber
// Steuerbare Uhr: Tests setzen die Zeit explizit, statt zu warten.
// Header-only (C++17 inline variables), damit keine separate
// Uebersetzungseinheit noetig ist — `pio test` wuerde sie nicht zuverlaessig
// einsammeln.
//
// Verdict Finding 6: uint32_t statt unsigned long. Auf dem nativen 64-Bit-
// Build ist `unsigned long` 8 Byte breit -- ein Ueberlauf bei 2^32 fand
// bislang gar nicht in der Uhr selbst statt, sondern taeuschend aehnlich nur
// durch die Kuerzung beim Vergleich mit TEST_ASSERT_EQUAL_UINT32 (4 Byte).
// Echte Zeitlogik nahe UINT32_MAX (auf der Hardware ist millis() 32 Bit breit)
// wurde damit gegen ein Artefakt der Assert-Kuerzung getestet, nicht gegen
// einen echten Wrap. Mit uint32_t als Speichertyp wickelt die Addition in
// mc_test_advance_millis() selbst physisch um.
inline uint32_t mc_test_clock_ms = 0;

inline unsigned long mc_test_millis(void) { return mc_test_clock_ms; }
inline void mc_test_set_millis(unsigned long ms) { mc_test_clock_ms = ms; }
inline void mc_test_advance_millis(unsigned long d) { mc_test_clock_ms += d; }

inline unsigned long millis(void) { return mc_test_millis(); }
inline unsigned long micros(void) { return mc_test_millis() * 1000UL; }
inline void delay(unsigned long) {}

// ------------------------------------------------------------------- Zufall
// Deterministisch: der native Build nutzt immer den Software-PRNG, damit
// Zeit-/Backoff-Logik reproduzierbar geprueft werden kann.

inline void randomSeed(unsigned long seed) { srand((unsigned int)seed); }

inline long random(long howbig)
{
    if (howbig <= 0)
        return 0;
    return rand() % howbig;
}

inline long random(long howsmall, long howbig)
{
    if (howsmall >= howbig)
        return howsmall;
    return random(howbig - howsmall) + howsmall;
}

// -------------------------------------------------------------------- String
// Arduino-String auf std::string. Nur die tatsaechlich genutzte Teilmenge.

class String
{
public:
    String() {}
    String(const char *s) : s_(s ? s : "") {}
    String(const std::string &s) : s_(s) {}
    explicit String(int v) : s_(std::to_string(v)) {}
    explicit String(unsigned int v) : s_(std::to_string(v)) {}
    explicit String(long v) : s_(std::to_string(v)) {}
    explicit String(char c) : s_(1, c) {}
    String(double v, unsigned char decimals)
    {
        char buf[33];
        snprintf(buf, sizeof(buf), "%.*f", (int)decimals, v);
        s_ = buf;
    }

    unsigned int length() const { return (unsigned int)s_.size(); }
    const char *c_str() const { return s_.c_str(); }
    bool isEmpty() const { return s_.empty(); }

    char charAt(unsigned int i) const { return i < s_.size() ? s_[i] : '\0'; }
    char operator[](unsigned int i) const { return charAt(i); }

    int compareTo(const String &o) const { return s_.compare(o.s_); }
    bool equals(const String &o) const { return s_ == o.s_; }
    bool operator==(const String &o) const { return s_ == o.s_; }
    bool operator!=(const String &o) const { return s_ != o.s_; }
    bool operator<(const String &o) const { return s_ < o.s_; }

    String &operator+=(const String &o)
    {
        s_ += o.s_;
        return *this;
    }
    String &operator+=(const char *o)
    {
        s_ += (o ? o : "");
        return *this;
    }
    String &operator+=(char c)
    {
        s_ += c;
        return *this;
    }
    friend String operator+(String a, const String &b)
    {
        a += b;
        return a;
    }

    int indexOf(char c) const
    {
        auto p = s_.find(c);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(const String &n) const
    {
        auto p = s_.find(n.s_);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(const String &n, unsigned int from) const
    {
        auto p = s_.find(n.s_, from);
        return p == std::string::npos ? -1 : (int)p;
    }
    int lastIndexOf(char c) const
    {
        auto p = s_.rfind(c);
        return p == std::string::npos ? -1 : (int)p;
    }

    String substring(unsigned int from) const
    {
        return from >= s_.size() ? String() : String(s_.substr(from));
    }
    String substring(unsigned int from, unsigned int to) const
    {
        // Verdict Finding 8d: echtes Arduino WString.cpp vertauscht from/to,
        // wenn from>to ist (statt "" zu liefern, wie dieser Shim es vorher
        // tat) -- hier nachgezogen, damit der Shim dasselbe Verhalten zeigt.
        if (from > to)
        {
            unsigned int tmp = from;
            from = to;
            to = tmp;
        }
        if (from >= s_.size() || to <= from)
            return String();
        if (to > s_.size())
            to = (unsigned int)s_.size();
        return String(s_.substr(from, to - from));
    }

    void concat(const String &o) { s_ += o.s_; }
    void concat(const char *o) { s_ += (o ? o : ""); }
    void concat(char c) { s_ += c; }

    void replace(const String &from, const String &to)
    {
        if (from.s_.empty())
            return;
        std::string out;
        size_t pos = 0, hit;
        while ((hit = s_.find(from.s_, pos)) != std::string::npos)
        {
            out.append(s_, pos, hit - pos);
            out += to.s_;
            pos = hit + from.s_.size();
        }
        out.append(s_, pos, std::string::npos);
        s_.swap(out);
    }

    bool startsWith(const String &p) const { return s_.rfind(p.s_, 0) == 0; }
    bool endsWith(const String &p) const
    {
        return s_.size() >= p.s_.size() &&
               s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0;
    }

    void trim()
    {
        const char *ws = " \t\r\n";
        auto b = s_.find_first_not_of(ws);
        if (b == std::string::npos) { s_.clear(); return; }
        auto e = s_.find_last_not_of(ws);
        s_ = s_.substr(b, e - b + 1);
    }
    void toUpperCase()
    {
        for (auto &c : s_) c = (char)toupper((unsigned char)c);
    }
    void toLowerCase()
    {
        for (auto &c : s_) c = (char)tolower((unsigned char)c);
    }

    int toInt() const { return atoi(s_.c_str()); }
    double toDouble() const { return atof(s_.c_str()); }
    float toFloat() const { return (float)atof(s_.c_str()); }

    const std::string &std_str() const { return s_; }

private:
    std::string s_;
};

inline String operator+(const char *a, const String &b) { return String(a) + b; }

// -------------------------------------------------------------------- Serial
// Sammelt die Ausgabe, damit Tests sie pruefen koennen, statt sie zu verwerfen.

class SerialStub
{
public:
    void begin(unsigned long) {}
    void print(const char *s) { out_ += (s ? s : ""); }
    void print(const String &s) { out_ += s.c_str(); }
    // Floating-point only (template), so print(0) keeps resolving to print(const char *).
    template <typename T, typename std::enable_if<std::is_floating_point<T>::value, int>::type = 0>
    void print(T v)
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.2f", (double)v);
        out_ += buf;
    }
    void write(int c) { out_ += (char)c; }
    void print(int v, int base)   // only HEX and decimal
    {
        char buf[16];
        snprintf(buf, sizeof(buf), base == HEX ? "%X" : "%d", (unsigned)v);
        print(buf);
    }
    void println(const char *s = "")
    {
        out_ += (s ? s : "");
        out_ += "\n";
    }
    void println(const String &s)
    {
        out_ += s.c_str();
        out_ += "\n";
    }
    int printf(const char *fmt, ...)
    {
        char buf[1024];
        va_list ap;
        va_start(ap, fmt);
        int n = vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        if (n > 0)
            out_ += buf;
        return n;
    }
#ifdef MC_TEST_SERIAL_NUM
    // APP-SENS-01 (env native_app_sens only): the sensor drivers print numbers. Off elsewhere so print(0) keeps
    // resolving to print(const char *) in the other envs.
    template <typename T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    void println(T v)
    {
        print(v);
        out_ += "\n";
    }
    template <typename T, typename std::enable_if<std::is_integral<T>::value, int>::type = 0>
    void print(T v)
    {
        out_ += std::to_string((long long)v);
    }
#endif
    void flush() {}
    operator bool() const { return true; }

    // Testzugriff
    const std::string &captured() const { return out_; }
    void clear() { out_.clear(); }

private:
    std::string out_;
};

inline SerialStub Serial;

// The ESP32 and nRF52 cores both pull IPAddress in through Arduino.h, so a TU
// that only includes <Arduino.h> still has the type on hardware. Native did
// not, which is why esp32/udp_drain_esp32.cpp (U2 twin) could not compile
// until this line existed. Kept at the end of the file: IPAddress.h needs
// String, which is defined above.
#include <IPAddress.h>
