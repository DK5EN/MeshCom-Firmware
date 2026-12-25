// LT-STORE-01: the "{NNN" counter of a received DM whose message id does not carry it.
//
// The parts of a long text (long_text.h) are grouped by their message counter, which the web GUI and the T-Deck read
// from the low 10 bits of the message id. A store node delivers with an id of its own (older firmware: plain millis()),
// only "{NNN" still has the sender's counter, and both receive paths cut "{NNN" off before display and phone ring.
// They call dmCounterNote() at that point; a consumer asks dmCounterOf(id). The id itself stays as received: the app
// pairs the BLE and the EXTUDP copy of a message by it.
//
// An entry is made only if id and counter disagree, so 16 entries are 16 store node deliveries. The oldest one goes
// first; its parts then show singly, as without this table.
//
// Writers: LoRa RX (a task of its own on nRF52) and loop task. Readers: loop task. A reader checks the id again after
// the counter, so it never takes the counter of another message. Host tests: test_long_text.
#pragma once

#include <atomic>
#include <stdint.h>

#define DM_COUNTER_SLOTS 16
#define DM_COUNTER_MAX   999   // node_msgid runs 0..999, "{NNN" above that is not from a MeshCom node

// The receive paths take the FIRST '{' of the text for the tag. A foreign client may send one inside the text
// ("see {x} foo{424"): what they read there is no counter. True only for '{' plus 1..5 digits up to the end.
static inline bool dmCounterIsTag(const char *payload, int tagPos)
{
    if(tagPos <= 0 || payload[tagPos] != '{')
        return false;
    unsigned n = 0;
    for(const char *p = payload + tagPos + 1; *p != 0; p++)
        if(*p < '0' || *p > '9' || ++n > 5)
            return false;
    return n > 0;
}

struct DmCounterTable
{
    std::atomic<uint32_t> id[DM_COUNTER_SLOTS];    // 0 = free
    std::atomic<uint16_t> ctr[DM_COUNTER_SLOTS];
    std::atomic<uint8_t>  next;
};

static inline void dmCounterNoteIn(DmCounterTable &t, uint32_t id, unsigned nnn)
{
    if(id == 0)
        return;
    for(unsigned i = 0; i < DM_COUNTER_SLOTS; i++)   // the id was used before: that entry is void
        if(t.id[i].load() == id)
            t.id[i].store(0);
    if(nnn > DM_COUNTER_MAX || (id & 0x3FF) == nnn)
        return;
    const unsigned s = t.next.fetch_add(1) % DM_COUNTER_SLOTS;
    t.id[s].store(0);
    t.ctr[s].store((uint16_t)nnn);
    t.id[s].store(id);
}

// Counter of the message: the noted one, else the low 10 bits of the id.
static inline uint16_t dmCounterOfIn(const DmCounterTable &t, uint32_t id)
{
    for(unsigned i = 0; id != 0 && i < DM_COUNTER_SLOTS; i++)
    {
        if(t.id[i].load() != id)
            continue;
        const uint16_t c = t.ctr[i].load();
        if(t.id[i].load() == id)
            return c;
    }
    return (uint16_t)(id & 0x3FF);
}

// The one table of the image (function-local static in an inline function: one object across translation units).
inline DmCounterTable &dmCounterTable(void)
{
    static DmCounterTable t = {};
    return t;
}

static inline void dmCounterNote(uint32_t id, unsigned nnn) { dmCounterNoteIn(dmCounterTable(), id, nnn); }
static inline uint16_t dmCounterOf(uint32_t id) { return dmCounterOfIn(dmCounterTable(), id); }
