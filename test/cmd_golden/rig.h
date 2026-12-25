// Command golden rig (CMD-TABLE-01): runs the real commandAction() on the host and records what it does.
//
// rig_stubs.cpp   what the command code calls: generated logging stubs (inc/<profile>.inc) plus hand-written ones
// rig_main.cpp    corpus, one forked process per run, transcript
// rig.py          builds all board profiles, compares with golden/, coverage, ASan
#pragma once

#include <Arduino.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <type_traits>

#include "rig_log.h"

// ---- event log ----
const std::string &rigLog();
void rigLogClear();
extern void (*g_rigEnd)();   // called by a restart: writes the run and leaves the process

// ---- return values of stubs: set per case, 0 (or 1 for bool in base state B) otherwise ----
extern bool g_rigBoolDefault;
extern std::map<std::string, double> g_rigReturns;

template <typename R> R rigReturn(const char *name)
{
    if constexpr (std::is_arithmetic<R>::value || std::is_enum<R>::value)
    {
        auto it = g_rigReturns.find(name);
        if (it != g_rigReturns.end())
            return (R)(long long)it->second;
        if (std::is_same<R, bool>::value)
            return (R)(int)g_rigBoolDefault;
        return (R)0;
    }
    else if constexpr (std::is_same<R, const char *>::value)
        return "<text>";
    else
        return R{};
}

template <typename P> void rigZero(P *p)
{
    if constexpr (std::is_trivially_copyable<P>::value && !std::is_abstract<P>::value)
        if (p)
            memset((void *)p, 0, sizeof(P));
}

// ---- argument printing ----
template <typename A> std::string rigArg(const A &a)
{
    char b[48];
    if constexpr (std::is_same<A, bool>::value)
        return a ? "true" : "false";
    else if constexpr (std::is_enum<A>::value)
        return std::to_string((long long)a);
    else if constexpr (std::is_floating_point<A>::value)
    {
        snprintf(b, sizeof(b), "%.7g", (double)a);
        return b;
    }
    else if constexpr (std::is_integral<A>::value)
        return std::to_string((long long)a);
    else if constexpr (std::is_same<A, const char *>::value)
        return a ? "\"" + std::string(a) + "\"" : std::string("NULL");
    else if constexpr (std::is_same<A, String>::value)
        return "\"" + std::string(a.c_str()) + "\"";
    else if constexpr (std::is_pointer<A>::value)
        return a ? "<ptr>" : "NULL";
    else
        return "<obj>";
}

template <typename... As> void rigCall(const char *name, const As &...as)
{
    std::string s;
    ((s += (s.empty() ? "" : ", ") + rigArg(as)), ...);
    rigEvent("%s(%s)", name, s.c_str());
}

// ---- observed state ----
struct RigState
{
    enum Kind { BOOL, SINT, UINT, FLT, DBL, TEXT, STRING, BYTES } kind;
    std::string name;
    void *p;
    size_t size;
    size_t elem;   // BYTES: element size of an integer array, 0 = opaque
};
void rigStateAdd(const RigState &s);
std::map<std::string, std::string> rigStateSnapshot();
bool rigStateSet(const std::string &name, const std::string &value);
void rigStateBaseB();
void rigStateRegisterAll();

template <typename T> void rigStateReg(const char *name, T &v)
{
    using E = typename std::remove_cv<typename std::remove_all_extents<T>::type>::type;
    RigState s{RigState::BYTES, name, (void *)&v, sizeof(T), 0};
    if constexpr (!std::is_array<T>::value)
    {
        if (std::is_same<E, bool>::value) s.kind = RigState::BOOL;
        else if (std::is_same<E, float>::value) s.kind = RigState::FLT;
        else if (std::is_same<E, double>::value) s.kind = RigState::DBL;
        else if (std::is_same<E, String>::value) s.kind = RigState::STRING;
        else if (std::is_integral<E>::value || std::is_enum<E>::value)
            s.kind = std::is_signed<E>::value ? RigState::SINT : RigState::UINT;
    }
    else if (std::is_same<E, char>::value && std::rank<T>::value == 1) s.kind = RigState::TEXT;
    else if (std::is_integral<E>::value) s.elem = sizeof(E);
    rigStateAdd(s);
}
#define RIG_STATE(v) rigStateReg(#v, v)
