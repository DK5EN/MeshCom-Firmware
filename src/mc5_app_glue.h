// MC5-APP-01 wave 3: the firmware side of src/mc5_app.h (the Mc5AppIo functions), and the two pure rules the host suite pins:
// the message id of the MeshCom 5 functions and the text of an EMCOM SEND_TEXT. The functions that touch the firmware are in
// mc5_app_glue.cpp (MC5_RADIO builds only); what is here has no Arduino and no firmware state.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mc5_codec.h"   // Mc5Err, MC5_E_*

// ---- message id --------------------------------------------------------------------------------------------------------
// Ids of this node's normal messages: ((GW_ID & 0x3FFFFF) << 10) | counter 0..999 (sendMessage() and the other builders in
// loop_functions.cpp). Notices (bpNextMsgId) are millis(); the gateway ACK of a message has fnv1a(acked id) as its id and
// repeats the low 10 bits of the acked id as its number. So the 22 bits above bit 9 of a normal id are always this node's own.
//
// Our id has bits 10 and 11 = 0, bits 0..9 = a counter 0..999 (the "ack number" and the long-text group key read the low 10
// bits as 0..999, emcom_rank.h) and bits 12..31 = a block number. It collides with a normal id of this node only if
// (id >> 10) == GW_ID22, i.e. if GW_ID22 has its low two bits zero and our block number is GW_ID22 >> 2: that block is skipped.
// Collisions with millis() notices or with an ACK id are possible only by chance (a given 32 bit value, one in 2^30 for a pair).
// The start block is taken from an entropy value at the first call (micros(), the moment the user starts the first transfer),
// so a restart does not repeat the ids of the run before inside the duplicate window of the receivers. Never 0 (= "no id").
struct Mc5IdState
{
    uint32_t n;       // ids handed out
    uint32_t base;    // block number of the first id, 20 bits
    bool seeded;
};

static inline uint32_t mc5AppNewId(Mc5IdState &st, uint32_t gwId, uint32_t entropy)
{
    if (!st.seeded)
    {
        st.seeded = true;
        st.n = 0;
        st.base = ((entropy ^ (gwId * 0x9E3779B1u)) * 0x85EBCA6Bu >> 12) & 0xFFFFFu;
    }
    for (;;)
    {
        const uint32_t block = (st.base + st.n / 1000u) & 0xFFFFFu;
        const uint32_t id = (block << 12) | (st.n % 1000u);
        if ((block << 2) == (gwId & 0x3FFFFFu))
        {
            st.n = (st.n / 1000u + 1u) * 1000u;   // the node's own block: next block
            continue;
        }
        st.n++;
        if (id == 0)
            continue;
        return id;
    }
}

// ---- text of SEND_TEXT -------------------------------------------------------------------------------------------------
#define MC5_APP_DEST_MAX 9   // sendMessage() reads "{DEST}" only if the brace closes within 10 bytes
#define MC5_MARK_EMCOM "[EMCOM] "
#define MC5_MARK_URGENT "[EMCOM!] "

// Builds the string readPhoneCommand() would have made of the text typed in the app: ':' (a message, not a command), then
// "{DEST}" unless the destination is "*", then for priority 1 / 2 the marker "[EMCOM] " / "[EMCOM!] " (a marker the user typed
// at the start is removed first), then the text, cut at its first NUL as the phone text path does. Priority 0 changes nothing.
// Returns the length (no NUL counted, one is written), or Mc5Err: MC5_E_RANGE (priority above 2, destination empty, too long
// or with a character other than A-Z a-z 0-9 '-', text empty), MC5_E_LENGTH (does not fit cap).
static inline int mc5AppBuildText(uint8_t prio, const char *dest, const char *text, size_t len, char *out, size_t cap)
{
    if (prio > 2 || dest == NULL || text == NULL || out == NULL || cap == 0)
        return MC5_E_RANGE;
    size_t dl = 0;
    while (dest[dl] != 0 && dl <= MC5_APP_DEST_MAX)
        dl++;
    if (dl == 0 || dl > MC5_APP_DEST_MAX)
        return MC5_E_RANGE;
    const bool star = dl == 1 && dest[0] == '*';
    for (size_t i = 0; i < dl && !star; i++)
    {
        const char c = dest[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-'))
            return MC5_E_RANGE;
    }
    size_t tl = 0;
    while (tl < len && text[tl] != 0)
        tl++;
    if (prio != 0)
    {
        for (;;)   // a marker the user typed, also twice
        {
            if (tl >= 9 && memcmp(text, MC5_MARK_URGENT, 9) == 0) { text += 9; tl -= 9; }
            else if (tl >= 8 && memcmp(text, MC5_MARK_EMCOM, 8) == 0) { text += 8; tl -= 8; }
            else break;
        }
    }
    if (tl == 0)
        return MC5_E_RANGE;
    const size_t ml = prio == 2 ? 9 : prio == 1 ? 8 : 0;
    const size_t total = 1 + (star ? 0 : dl + 2) + ml + tl;
    if (total + 1 > cap)
        return MC5_E_LENGTH;
    size_t o = 0;
    out[o++] = ':';
    if (!star)
    {
        out[o++] = '{';
        memcpy(out + o, dest, dl);
        o += dl;
        out[o++] = '}';
    }
    if (ml)
    {
        memcpy(out + o, prio == 2 ? MC5_MARK_URGENT : MC5_MARK_EMCOM, ml);
        o += ml;
    }
    memcpy(out + o, text, tl);
    o += tl;
    out[o] = 0;
    return (int)o;
}

// ---- the main loops (esp32_main.cpp, nrf52_main.cpp) ----------------------------------------------------------------------
// The two places where they decide to call sendToPhone(): "something waits for the app" and the pause between windows. Without
// MC5_RADIO they are the old expressions, so a normal build is unchanged (size too: that is why they are here and not in the
// header every file includes). Needs bf_empty() and phoneRing in scope, as the loops have.
#include "mc5_radio.h"   // MC5_PHONE
#if MC5_PHONE
bool mc5PhoneOutPending();                    // a 0x4D frame waits in the one-place buffer (phone_commands.cpp)
uint32_t mc5PhonePaceMs(uint32_t normalMs);   // 0 while a 0x4D frame waits and the link took the last one
#define PHONE_OUT_PENDING() (!bf_empty(&phoneRing) || mc5PhoneOutPending())
#define PHONE_PACE_MS(n) mc5PhonePaceMs(n)
#else
#define PHONE_OUT_PENDING() (!bf_empty(&phoneRing))
#define PHONE_PACE_MS(n) (n)
#endif

// ---- firmware side (mc5_app_glue.cpp, MC5_RADIO builds) -----------------------------------------------------------------
// void mc5AppBoot();   once at boot: gives the core its Mc5AppIo (call after the settings are loaded)
// void mc5AppPrintAll(); the block of the --mc5 status output
void mc5AppBoot();
void mc5AppPrintAll();
