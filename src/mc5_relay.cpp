// MC5-APP-01: relay decision for MeshCom 5 frames of type 16 to 31. Rules: src/mc5_relay.h. Pure C++11, no heap, no static RAM.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mc5_body.h"
#include "mc5_relay.h"

namespace
{
const uint8_t F_USED = 1, F_FWD = 2, F_DONE = 4;

int seenFind(const Mc5Seen &s, uint32_t id)
{
    for (int i = 0; i < MC5_SEEN_MAX; i++)
        if ((s.flags[i] & F_USED) && s.id[i] == id)
            return i;
    return -1;
}

// Entry for `id`: found, or the oldest one overwritten (ring). A pushed-out id is new again when heard again: documented limit.
int seenSlot(Mc5Seen &s, uint32_t id)
{
    const int i = seenFind(s, id);
    if (i >= 0)
        return i;
    const int n = s.next < MC5_SEEN_MAX ? s.next : 0;   // a damaged index must not leave the array
    s.id[n] = id;
    s.flags[n] = F_USED;
    s.next = (uint8_t)((n + 1) % MC5_SEEN_MAX);
    return n;
}

bool sameStation(const char *call, uint8_t ssid, const Mc5Station &own)
{
    return ssid == own.ssid && strncmp(call, own.call, sizeof own.call) == 0;
}

const Mc5RelayDo NOTHING = {false, false};
}

Mc5RelayDo mc5Relay(Mc5Seen &seen, Mc5Frame &f, const Mc5Station &own)
{
    const uint8_t t = f.type;
    if (t < MC5_T_PATH_ACK || t > 31 || t == MC5_RM)
        return NOTHING;
    if (f.relayCount > MC5_RELAYS_MAX || (f.targeted && f.hop > f.relayCount))   // untrusted: refuse what the format forbids
        return NOTHING;
    char sender[sizeof f.call];
    memcpy(sender, f.call, sizeof sender);
    sender[sizeof sender - 1] = 0;
    if (sameStation(sender, f.ssid, own))
        return NOTHING;   // own frame, or an echo of it

    // Types 16, 17, 19, 20, 21 carry the destination station first; 18, 22, 23 are for everybody; 25 to 31 are opaque.
    const bool toStation = t == MC5_T_PATH_ACK || t == MC5_T_TEXT_PATH || (t >= MC5_T_OFFER && t <= MC5_T_STATUS);
    bool toMe = false;
    if (toStation)
    {
        Mc5Reader r(f.text, f.textLen);
        Mc5Station to;
        r.station(to);
        if (!r.ok())
            return NOTHING;
        toMe = sameStation(to.call, to.ssid, own);
    }
    const bool forEverybody = t == MC5_T_TIME || t == MC5_T_PROOF || t == MC5_T_KEY;

    Mc5RelayDo d = NOTHING;
    if (toMe || forEverybody)
    {
        const int i = seenSlot(seen, f.id);
        if (!(seen.flags[i] & F_DONE))
        {
            seen.flags[i] |= F_DONE;
            d.deliver = true;
        }
    }
    if (toMe || t == MC5_T_TIME || f.hop == 0)
        return d;   // the destination ends the frame; type 18 is never relayed

    // Salt 0, as in the relay list of every other node.
    char base[sizeof own.call];
    memcpy(base, own.call, sizeof base);
    base[sizeof base - 1] = 0;
    const uint16_t me = mc5CallHash(base, own.ssid, 0);

    if (f.targeted)
    {
        if (f.relay[f.relayCount - f.hop] != me)
            return d;   // not its turn: silent, and not recorded, so that the copy whose turn it is still goes out
    }
    else
    {
        if (f.relayCount >= MC5_RELAYS_MAX)
            return d;
        for (uint8_t k = 0; k < f.relayCount; k++)
            if (f.relay[k] == me)
                return d;
    }
    const int i = seenSlot(seen, f.id);
    if (seen.flags[i] & F_FWD)
        return d;
    seen.flags[i] |= F_FWD;
    f.hop--;
    if (!f.targeted)
        f.relay[f.relayCount++] = me;
    d.forward = true;
    return d;
}

void mc5SeenOwn(Mc5Seen &seen, uint32_t id)
{
    seen.flags[seenSlot(seen, id)] |= (uint8_t)(F_FWD | F_DONE);
}
