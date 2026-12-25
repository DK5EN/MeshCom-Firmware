// test_ack_rx_core: ackRxDecide() (src/ack_rx_core.h) and what handleACK() does with its verdict, against fixed
// expected values. The decision reads a copy of the two tables handleACK reads (dedup ring, own_msg_id[]);
// runAck() below performs the verdict the way handleACK() in lora_functions.cpp does, with recorders instead of
// the firmware calls (lora_functions.cpp itself is not linkable natively) and records every side effect as an
// event. Two forms: a table (frame, state -> event sequence and changed ring slot) and an FNV-1a sum over all
// events and final tables of the corpus and generator runs.
// Inputs of those runs: ack_corpus.txt, the 0x41 frames of the other corpora, every truncation of those,
// generated valid ACKs with random ids/appendix/state, raw noise at every size 0..255.
#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>
#include <string>

#include <ack_rx_core.h>
#include <fnv1a.h>
#include "../support/repo_file.h"

enum EvKind
{
    EV_RETURN_FALSE = 1,    // a=reason: 1 type/size, 2 implausible
    EV_DBG_REJECT,          // a=b5 b=size
    EV_DBG_APPENDIX,        // a=hash b=size
    EV_DBG_DEDUP,           // a=id b=slot (-1 = new)
    EV_DEDUP_COUNT,         // a=isNew
    EV_DISPLAY_LOG,         // a=!isNew, buf = payload copy, len=size
    EV_CHECKOWN_LOG,        // a=id b=slot
    EV_LATE_STATUS,         // a=id: ownMsgStatusSet(id, 0x02)
    EV_ADD_RX,              // a=mid b=serverFlag
    EV_PHONE_FRAME,         // a=ackedId (buildAckPhoneFrame + addBLEOutBuffer)
    EV_GW_ACK_COUNT,        // dmstat_gw_ack++
    EV_PHONE_LOG,           // a=ackedId
    EV_SET_STATUS_ACK,      // a=slot
    EV_STOP_RING,           // a=ackedId b=returned slot
    EV_RETX_LOG,            // a=slot b=ackedId
    EV_SERVER_RX_ASK,       // buf = key bytes (4)
    EV_FWD_TX,              // buf = frame, len
    EV_FWD_LOG,
    EV_NEWLINE,
    EV_RETURN_TRUE
};

static const char *const EV_NAME[] = {"?", "false", "reject", "appendix", "dedup", "count", "display", "own", "late",
                                      "addrx", "phone", "gwack", "phonelog", "status", "stopring", "retxlog", "askserver",
                                      "fwd", "fwdlog", "nl", "true"};

struct Ev
{
    int kind;
    uint32_t a, b;
    uint8_t buf[ACK_WIRE_MAX_LEN];
    uint16_t len;
};

struct Env
{
    uint8_t dedup[MAX_DEDUP_RING][5];
    uint8_t own[MAX_RING][5];
    uint8_t loraWrite;
    uint32_t gwId;
    bool ackInfo, meshOn;
    std::vector<Ev> ev;
};

static void rec(Env &e, int kind, uint32_t a = 0, uint32_t b = 0, const uint8_t *buf = NULL, uint16_t len = 0)
{
    Ev x;
    memset(&x, 0, sizeof(x));
    x.kind = kind;
    x.a = a;
    x.b = b;
    if(buf != NULL && len > 0)
        memcpy(x.buf, buf, len > sizeof(x.buf) ? sizeof(x.buf) : len);
    x.len = len;
    e.ev.push_back(x);
}

// the TX ring stop is out of scope of the decision: a deterministic stand-in
static int stopRingStub(uint32_t id)
{
    return (id % 3 == 0) ? (int)(id % MAX_RING) : -1;
}

// dedup ring insert as addLoraRxBuffer() does it
static void addRxStub(Env &e, uint32_t mid, bool srv)
{
    uint8_t slot = e.loraWrite;
    e.dedup[slot][3] = mid >> 24;
    e.dedup[slot][2] = mid >> 16;
    e.dedup[slot][1] = mid >> 8;
    e.dedup[slot][0] = mid;
    e.dedup[slot][4] = srv ? 1 : 0;
    uint8_t next = slot + 1;
    if(next >= MAX_DEDUP_RING)
        next = 0;
    e.loraWrite = next;
}

static bool checkServerRxStub(const Env &e, const uint8_t *key)
{
    for(int ilo = 0; ilo < MAX_DEDUP_RING; ilo++)
    {
        if(memcmp(e.dedup[ilo], key, 4) == 0)
        {
            if(e.dedup[ilo][4] == 1)
                return true;
            break;
        }
    }
    return false;
}

void setUp(void) {}
void tearDown(void) {}

static uint32_t g_s = 0x5EED1234u;
static uint32_t rnd(void)
{
    g_s = g_s * 1664525u + 1013904223u;
    return g_s >> 8;
}

// --- the shell: what handleACK() does with the verdict, same order, recorders instead of firmware calls ---
static bool runAck(Env &e, const uint8_t *payload, uint16_t size)
{
    AckRxVerdict v = ackRxDecide(payload, size, e.dedup, e.own, e.gwId, e.ackInfo, e.meshOn);

    if(v.action == ACK_RX_NOT_ACK)
    {
        rec(e, EV_RETURN_FALSE, 1);
        return false;
    }
    if(v.action == ACK_RX_IMPLAUSIBLE)
    {
        rec(e, EV_DBG_REJECT, payload[5], size);
        rec(e, EV_RETURN_FALSE, 2);
        return false;
    }

    uint8_t print_buff[ACK_WIRE_MAX_LEN];
    memcpy(print_buff, v.frame, v.frameLen);

    if(v.n == ACK_WIRE_APPENDIX_LEN)
        rec(e, EV_DBG_APPENDIX, v.appendixHash, size);
    rec(e, EV_DBG_DEDUP, v.rxId, (uint32_t)v.dedupSlot);
    rec(e, EV_DEDUP_COUNT, v.isNew);
    rec(e, EV_DISPLAY_LOG, !v.isNew, 0, payload, size);

    if(v.ownSlot >= 0)
        rec(e, EV_CHECKOWN_LOG, v.ackedId, (uint32_t)v.ownSlot);
    if(v.lateAck)
        rec(e, EV_LATE_STATUS, v.ackedId);

    if(v.addRx)
    {
        rec(e, EV_ADD_RX, v.rxId, v.serverFlag);
        addRxStub(e, v.rxId, v.serverFlag);
    }

    if(v.ownSlot >= 0)
    {
        if(v.phoneStatus)
        {
            if(v.phoneFrame)
            {
                rec(e, EV_PHONE_FRAME, v.ackedId);
                rec(e, EV_GW_ACK_COUNT);
                rec(e, EV_PHONE_LOG, v.ackedId);
            }
            rec(e, EV_SET_STATUS_ACK, (uint32_t)v.ownSlot);
            e.own[v.ownSlot][4] = 0x02;
        }
        if(v.stopRing)
        {
            int ackSlot = stopRingStub(v.ackedId);
            rec(e, EV_STOP_RING, v.ackedId, (uint32_t)ackSlot);
            if(ackSlot >= 0)
                rec(e, EV_RETX_LOG, ackSlot, v.ackedId);
        }
    }
    else if(v.fwdCandidate)
    {
        rec(e, EV_SERVER_RX_ASK, 0, 0, print_buff + 6, 4);
        if(!checkServerRxStub(e, print_buff + 6))
        {
            print_buff[5]--;
            rec(e, EV_FWD_TX, 0, 0, print_buff, v.frameLen);
            rec(e, EV_FWD_LOG);
        }
    }

    rec(e, EV_NEWLINE);
    rec(e, EV_RETURN_TRUE);
    return true;
}

// --- bookkeeping ---
static unsigned long g_cmp = 0, g_evKind[32], g_accept = 0, g_notAck = 0, g_impl = 0, g_app = 0;
static uint32_t g_sum = FNV1A_INIT;   // over return value, events and final tables of every run since sumStart()

static void sumStart(void) { g_sum = FNV1A_INIT; }

static void runOne(const Env &base, const uint8_t *buf, uint16_t size)
{
    // the buffer is a full-size heap copy, so a read past size is a heap over-read
    std::vector<uint8_t> p(buf, buf + size);
    Env e = base;
    e.ev.clear();

    const bool r = runAck(e, size ? p.data() : NULL, size);
    g_cmp++;

    g_sum = fnv1aAdd(g_sum, r);
    for(const Ev &x : e.ev)
    {
        g_sum = fnv1aAdd(g_sum, (uint32_t)x.kind);
        g_sum = fnv1aAdd(g_sum, x.a);
        g_sum = fnv1aAdd(g_sum, x.b);
        g_sum = fnv1aAdd(g_sum, x.len);
        g_sum = fnv1aBuf(g_sum, x.buf, sizeof(x.buf));
        g_evKind[x.kind]++;
    }
    g_sum = fnv1aBuf(g_sum, e.dedup, sizeof(e.dedup));
    g_sum = fnv1aBuf(g_sum, e.own, sizeof(e.own));
    g_sum = fnv1aAdd(g_sum, e.loraWrite);

    if(r)
    {
        g_accept++;
        if(e.ev.size() && size >= 15 && p[11] == 3) g_app++;
    }
    else if(size >= 12 && p[0] == MSG_TYPE_ACK) g_impl++;
    else g_notAck++;
}

// --- state generation: plant what the frame will hit, so every branch is reached ---
static void fillEnv(Env &e, const uint8_t *f, uint16_t size)
{
    memset(e.dedup, 0, sizeof(e.dedup));
    memset(e.own, 0, sizeof(e.own));
    e.ev.clear();
    e.gwId = rnd() & 0x3FFFFF;
    e.ackInfo = rnd() & 1;
    e.meshOn = (rnd() % 4) != 0;
    for(int i = 0; i < MAX_DEDUP_RING; i++)
    {
        uint32_t id = rnd() * 2654435761u;
        memcpy(e.dedup[i], &id, 4);
        e.dedup[i][4] = rnd() & 1;
    }
    e.loraWrite = rnd() % MAX_DEDUP_RING;
    for(int i = 0; i < MAX_RING; i++)
    {
        uint32_t id = (e.gwId << 10) | (rnd() & 0x3FF);
        if(rnd() % 3 == 0) id = rnd() * 2246822519u;
        memcpy(e.own[i], &id, 4);
        e.own[i][4] = rnd() % 5;
    }
    if(size < 10)
        return;
    uint32_t acked = (uint32_t)f[6] | ((uint32_t)f[7] << 8) | ((uint32_t)f[8] << 16) | ((uint32_t)f[9] << 24);
    switch(rnd() % 6)
    {
    case 0: memcpy(e.dedup[rnd() % MAX_DEDUP_RING], f + 1, 4); e.dedup[rnd() % MAX_DEDUP_RING][4] = rnd() & 1; break;     // dup
    case 1: memcpy(e.dedup[rnd() % MAX_DEDUP_RING], f + 6, 4); break;                                                       // acked id seen
    case 2: { int s = rnd() % MAX_DEDUP_RING; memcpy(e.dedup[s], f + 6, 4); e.dedup[s][4] = 1; } break;                    // seen from a server
    default: break;
    }
    switch(rnd() % 7)
    {
    case 0: memcpy(e.own[rnd() % MAX_RING], f + 6, 4); break;                                                               // own, verbatim
    case 1: e.gwId = acked >> 10; { uint32_t o = pnRetryId(acked, e.gwId, 0); memcpy(e.own[rnd() % MAX_RING], &o, 4); } break; // retry copy folded
    case 2: e.gwId = acked >> 10; memcpy(e.own[rnd() % MAX_RING], f + 6, 4); break;                                         // own node id
    case 3: { uint32_t z = 0; memcpy(e.own[rnd() % MAX_RING], &z, 4); } break;                                              // empty slot vs id 0
    default: break;
    }
}

static void checkAllStates(const uint8_t *f, uint16_t size, int envs)
{
    for(int k = 0; k < envs; k++)
    {
        Env e;
        fillEnv(e, f, size);
        runOne(e, f, size);
    }
}

static int hex2(const char *h)
{
    auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1)); };
    int a = nib(h[0]), b = nib(h[1]);
    return (a < 0 || b < 0) ? -1 : (a << 4 | b);
}

// every frame of a corpus file ("<name> <hex>"), returns how many started with 0x41
static unsigned long corpusRun(const char *rel, int envs, bool truncate)
{
    FILE *fp = repo_fopen(rel, "r");
    char miss[160];
    snprintf(miss, sizeof(miss), "%s not found", rel);
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, miss);
    char line[2400];
    unsigned long n41 = 0;
    while(fgets(line, sizeof(line), fp))
    {
        if(line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char name[32], hex[2200];
        if(sscanf(line, "%31s %2199s", name, hex) != 2) continue;
        uint8_t f[1100];
        int n = 0;
        for(const char *h = hex; h[0] && h[1] && n < (int)sizeof(f); h += 2)
        {
            int v = hex2(h);
            if(v < 0) break;
            f[n++] = (uint8_t)v;
        }
        if(n == 0) continue;
        if(f[0] == MSG_TYPE_ACK) n41++;
        if(!truncate && f[0] != MSG_TYPE_ACK) continue;
        if(!truncate)
        {
            checkAllStates(f, (uint16_t)n, envs);
            continue;
        }
        // only the 0x41 frames and a sample of others get every truncation (bounded runtime)
        if(f[0] != MSG_TYPE_ACK && (n41 % 7) != 0) continue;
        int top = n > 40 ? 40 : n;
        for(int len = 0; len <= top; len++)
            checkAllStates(f, (uint16_t)len, 1);
    }
    fclose(fp);
    return n41;
}

static void test_ack_corpus(void)
{
    sumStart();
    unsigned long n = corpusRun("test/test_aprs_fuzz/ack_corpus.txt", 12, false);
    TEST_ASSERT_GREATER_OR_EQUAL(500, n);
    corpusRun("test/test_aprs_fuzz/ack_corpus.txt", 1, true);
    TEST_ASSERT_GREATER_THAN(6000, g_cmp);
    TEST_ASSERT_EQUAL_HEX32(0xDD43CF68, g_sum);
}

static void test_other_corpora_0x41(void)
{
    sumStart();
    unsigned long n = 0;
    n += corpusRun("test/test_aprs_fuzz/capture_corpus.txt", 6, false);
    n += corpusRun("test/test_aprs_corpus/corpus.txt", 6, false);
    corpusRun("test/test_aprs_fuzz/capture_corpus.txt", 1, true);
    corpusRun("test/test_aprs_corpus/corpus.txt", 1, true);
    TEST_ASSERT_GREATER_OR_EQUAL(4, n);   // the three capture frames and the corpus.txt frame start with 0x41
    TEST_ASSERT_EQUAL_HEX32(0x026F3EC7, g_sum);
}

static void test_generated_valid_acks(void)
{
    sumStart();
    for(int i = 0; i < 30000; i++)
    {
        uint8_t f[24];
        for(size_t j = 0; j < sizeof(f); j++) f[j] = rnd();
        f[0] = MSG_TYPE_ACK;
        uint32_t r = rnd() % 10;
        f[5] = (r < 8) ? (uint8_t)(0x80 | (rnd() % (MAX_HOP_LIMIT + 1))) : (uint8_t)rnd();   // 0..MAX_HOP valid, else random
        if(rnd() % 8 == 0) f[5] = 0x80;                                                       // zero hops left
        f[10] = rnd() % 8 ? 1 : (uint8_t)rnd();
        f[11] = rnd() % 3 == 0 ? 3 : (rnd() % 2 ? 0 : (uint8_t)rnd());
        if(rnd() % 12 == 0) { f[6] = f[7] = f[8] = f[9] = 0; }                                // acked id 0
        if(rnd() % 12 == 0) memcpy(f + 6, f + 1, 4);                                          // acked id == own id
        uint16_t size = (uint16_t)(12 + rnd() % 13);
        checkAllStates(f, size, 1);
    }
    TEST_ASSERT_EQUAL_HEX32(0x26CDBCB4, g_sum);
}

static void test_noise_every_size(void)
{
    sumStart();
    for(int size = 0; size <= 255; size++)
    {
        for(int k = 0; k < 120; k++)
        {
            uint8_t f[256];
            for(int j = 0; j < 256; j++) f[j] = rnd();
            if(k % 2) f[0] = MSG_TYPE_ACK;
            if(k % 4 == 1) f[5] = 0x80 | (rnd() % 8);
            checkAllStates(f, (uint16_t)size, 1);
        }
    }
    TEST_ASSERT_EQUAL_HEX32(0x48719A80, g_sum);
}

// --- table: one frame, one prepared state, the exact event sequence and the ring slot it changes ---
static const uint32_t GW = 0x12345, ACK_ID = 0x11223344u;
static const uint32_t OWN = (GW << 10) | 5u;       // a msg_id this node generated
static const uint32_t FOREIGN = 0x55667700u;       // some other node's msg_id

enum DedupState { D_EMPTY, D_DUP, D_SERVER_SEEN, D_RF_SEEN };   // ACK id known / acked id known with/without server flag
enum OwnState { O_NONE, O_SENT, O_ACKED, O_VERBATIM };           // own slot 2: OWN (status 1 / 2) or the row's acked id (status 1)

struct Row
{
    const char *name;
    uint16_t size;
    uint8_t type, b5, b10, b11;
    uint32_t acked;
    DedupState dedup;
    OwnState own;
    bool meshOn, ackInfo;
    const char *expect;
};

static void putLe(uint8_t *p, uint32_t v)
{
    for(int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static std::string trace(const Env &base, const Env &e)
{
    std::string t;
    char tmp[64];
    for(const Ev &x : e.ev)
    {
        if(!t.empty()) t += ' ';
        t += EV_NAME[x.kind];
        switch(x.kind)
        {
        case EV_RETURN_FALSE: case EV_DEDUP_COUNT: case EV_DISPLAY_LOG: case EV_SET_STATUS_ACK:
            snprintf(tmp, sizeof(tmp), "(%d)", (int)x.a); break;
        case EV_DBG_REJECT: case EV_DBG_APPENDIX:
            snprintf(tmp, sizeof(tmp), "(%08X,%d)", (unsigned)x.a, (int)x.b); break;
        case EV_DBG_DEDUP: case EV_CHECKOWN_LOG: case EV_ADD_RX: case EV_STOP_RING:
            snprintf(tmp, sizeof(tmp), "(%08X,%d)", (unsigned)x.a, (int)x.b); break;
        case EV_LATE_STATUS: case EV_PHONE_FRAME: case EV_PHONE_LOG:
            snprintf(tmp, sizeof(tmp), "(%08X)", (unsigned)x.a); break;
        case EV_RETX_LOG:
            snprintf(tmp, sizeof(tmp), "(%d,%08X)", (int)x.a, (unsigned)x.b); break;
        case EV_SERVER_RX_ASK:
            snprintf(tmp, sizeof(tmp), "(%02X%02X%02X%02X)", x.buf[0], x.buf[1], x.buf[2], x.buf[3]); break;
        case EV_FWD_TX:
            snprintf(tmp, sizeof(tmp), "(b5=%02X,len=%u)", x.buf[5], (unsigned)x.len); break;
        default: tmp[0] = 0; break;
        }
        t += tmp;
    }
    for(int i = 0; i < MAX_DEDUP_RING; i++)
        if(memcmp(base.dedup[i], e.dedup[i], 5) != 0)
        {
            snprintf(tmp, sizeof(tmp), " | ring[%d]=%02X%02X%02X%02X:%d", i, e.dedup[i][0], e.dedup[i][1], e.dedup[i][2], e.dedup[i][3], e.dedup[i][4]);
            t += tmp;
        }
    for(int i = 0; i < MAX_RING; i++)
        if(memcmp(base.own[i], e.own[i], 5) != 0)
        {
            snprintf(tmp, sizeof(tmp), " | own[%d].status=%d", i, e.own[i][4]);
            t += tmp;
        }
    return t;
}

static const Row ROWS[] = {
    // name, size, type, b5, b10, b11, acked id, dedup, own, mesh, ackinfo, expected
    {"len 0", 0, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "false(1)"},
    {"len 11", 11, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "false(1)"},
    {"len 12, new, relayed", 12, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=82,len=12) fwdlog nl true | ring[7]=44332211:1"},
    {"len 14, appendix too short", 14, 0x41, 0x83, 1, 3, FOREIGN, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=82,len=12) fwdlog nl true | ring[7]=44332211:1"},
    {"len 15, appendix", 15, 0x41, 0x83, 1, 3, FOREIGN, D_EMPTY, O_NONE, true, false,
     "appendix(002FCDAB,15) dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=82,len=15) fwdlog nl true | ring[7]=44332211:1"},
    {"len 15, no appendix mark", 15, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=82,len=12) fwdlog nl true | ring[7]=44332211:1"},
    {"wrong type", 12, 0x3A, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "false(1)"},
    {"implausible, no server flag", 12, 0x41, 0x03, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "reject(00000003,12) false(2)"},
    {"implausible, hops above max", 12, 0x41, 0x88, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "reject(00000088,12) false(2)"},
    {"duplicate", 12, 0x41, 0x83, 1, 0, FOREIGN, D_DUP, O_NONE, true, false,
     "dedup(11223344,3) count(0) display(1) late(55667700) nl true"},
    {"own message", 12, 0x41, 0x83, 1, 0, OWN, D_EMPTY, O_SENT, true, false,
     "dedup(11223344,-1) count(1) display(0) own(048D1405,2) addrx(11223344,1) phone(048D1405) gwack phonelog(048D1405) status(2) stopring(048D1405,-1) nl true | ring[7]=44332211:1 | own[2].status=2"},
    {"own message, retry copy", 12, 0x41, 0x83, 1, 0, pnRetryId(OWN, GW, 1), D_EMPTY, O_SENT, true, false,
     "dedup(11223344,-1) count(1) display(0) own(048D1405,2) addrx(11223344,1) phone(048D1405) gwack phonelog(048D1405) status(2) stopring(048D1405,-1) nl true | ring[7]=44332211:1 | own[2].status=2"},
    {"own, already acked, duplicate", 12, 0x41, 0x83, 1, 0, OWN, D_DUP, O_ACKED, true, false,
     "dedup(11223344,3) count(0) display(1) own(048D1405,2) stopring(048D1405,-1) nl true"},
    {"own, already acked, duplicate, ackinfo", 12, 0x41, 0x83, 1, 0, OWN, D_DUP, O_ACKED, true, true,
     "dedup(11223344,3) count(0) display(1) own(048D1405,2) phone(048D1405) gwack phonelog(048D1405) status(2) stopring(048D1405,-1) nl true"},
    {"own table, ring slot found", 12, 0x41, 0x83, 1, 0, OWN + 1, D_EMPTY, O_VERBATIM, true, false,
     "dedup(11223344,-1) count(1) display(0) own(048D1406,2) addrx(11223344,1) phone(048D1406) gwack phonelog(048D1406) status(2) stopring(048D1406,6) retxlog(6,048D1406) nl true | ring[7]=44332211:1 | own[2].status=2"},
    {"own table, foreign id", 12, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_VERBATIM, true, false,
     "dedup(11223344,-1) count(1) display(0) own(55667700,2) addrx(11223344,1) status(2) stopring(55667700,16) retxlog(16,55667700) nl true | ring[7]=44332211:1 | own[2].status=2"},
    {"id 0, empty own slots", 12, 0x41, 0x83, 1, 0, 0, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(00000000) addrx(11223344,1) askserver(00000000) fwd(b5=82,len=12) fwdlog nl true | ring[7]=44332211:1"},
    {"seen from server", 12, 0x41, 0x83, 1, 0, FOREIGN, D_SERVER_SEEN, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) nl true | ring[7]=44332211:1"},
    {"seen on RF", 12, 0x41, 0x83, 1, 0, FOREIGN, D_RF_SEEN, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=82,len=12) fwdlog nl true | ring[7]=44332211:1"},
    {"mesh off", 12, 0x41, 0x83, 1, 0, FOREIGN, D_EMPTY, O_NONE, false, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) nl true | ring[7]=44332211:1"},
    {"no hops left", 12, 0x41, 0x80, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) nl true | ring[7]=44332211:1"},
    {"max hops", 12, 0x41, 0x87, 1, 0, FOREIGN, D_EMPTY, O_NONE, true, false,
     "dedup(11223344,-1) count(1) display(0) late(55667700) addrx(11223344,1) askserver(00776655) fwd(b5=86,len=12) fwdlog nl true | ring[7]=44332211:1"},
};

static void test_table(void)
{
    for(const Row &r : ROWS)
    {
        uint8_t f[16] = {0};
        f[0] = r.type;
        putLe(f + 1, ACK_ID);
        f[5] = r.b5;
        putLe(f + 6, r.acked);
        f[10] = r.b10;
        f[11] = r.b11;
        f[12] = 0xAB; f[13] = 0xCD; f[14] = 0xEF;

        Env base;
        memset(base.dedup, 0, sizeof(base.dedup));
        memset(base.own, 0, sizeof(base.own));
        base.loraWrite = 7;
        base.gwId = GW;
        base.ackInfo = r.ackInfo;
        base.meshOn = r.meshOn;
        if(r.dedup == D_DUP) putLe(base.dedup[3], ACK_ID);
        if(r.dedup == D_SERVER_SEEN || r.dedup == D_RF_SEEN)
        {
            putLe(base.dedup[4], r.acked);
            base.dedup[4][4] = r.dedup == D_SERVER_SEEN;
        }
        if(r.own != O_NONE)
        {
            putLe(base.own[2], r.own == O_VERBATIM ? r.acked : OWN);
            base.own[2][4] = r.own == O_ACKED ? 2 : 1;
        }

        Env e = base;
        std::vector<uint8_t> p(f, f + r.size);
        const bool ret = runAck(e, r.size ? p.data() : NULL, r.size);
        const std::string t = trace(base, e);
        if(getenv("DUMP")) printf("ROW\t%s\t%s\n", r.name, t.c_str());
        TEST_ASSERT_EQUAL_STRING_MESSAGE(r.expect, t.c_str(), r.name);
        TEST_ASSERT_EQUAL_MESSAGE(t.size() >= 4 && t.find("true") != std::string::npos, ret, r.name);
    }
}

// A zero-length frame must not touch the buffer. The buffer here is a PROT_NONE page: reading it would fault,
// the core must return NOT_ACK.
static void test_size_zero_never_reads(void)
{
    long pg = sysconf(_SC_PAGESIZE);
    void *m = mmap(NULL, pg, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    TEST_ASSERT_TRUE(m != MAP_FAILED);
    Env e;
    uint8_t dummy[12] = {0};
    fillEnv(e, dummy, 0);
    AckRxVerdict v = ackRxDecide((const uint8_t *)m, 0, e.dedup, e.own, e.gwId, e.ackInfo, e.meshOn);
    TEST_ASSERT_EQUAL(ACK_RX_NOT_ACK, v.action);
    munmap(m, pg);
}

static void test_coverage_floor(void)
{
    printf("\n[ack_rx] %lu frames run (%lu accepted, %lu implausible, %lu not ACK)\n", g_cmp, g_accept, g_impl, g_notAck);
    // the earlier tests ran first (Unity order); every decision handleACK makes must have run
    TEST_ASSERT_GREATER_THAN(60000, g_cmp);
    TEST_ASSERT_GREATER_THAN(5000, g_accept);
    TEST_ASSERT_GREATER_THAN(1000, g_impl);
    TEST_ASSERT_GREATER_THAN(1000, g_notAck);
    TEST_ASSERT_GREATER_THAN(100, g_app);
    const int need[] = {EV_RETURN_FALSE, EV_DBG_REJECT, EV_DBG_APPENDIX, EV_DBG_DEDUP, EV_DEDUP_COUNT, EV_DISPLAY_LOG,
                        EV_CHECKOWN_LOG, EV_LATE_STATUS, EV_ADD_RX, EV_PHONE_FRAME, EV_GW_ACK_COUNT, EV_PHONE_LOG,
                        EV_SET_STATUS_ACK, EV_STOP_RING, EV_RETX_LOG, EV_SERVER_RX_ASK, EV_FWD_TX, EV_FWD_LOG, EV_NEWLINE,
                        EV_RETURN_TRUE};
    for(size_t i = 0; i < sizeof(need) / sizeof(need[0]); i++)
    {
        char msg[64];
        snprintf(msg, sizeof(msg), "event kind %d never produced", need[i]);
        TEST_ASSERT_GREATER_THAN_MESSAGE(50, g_evKind[need[i]], msg);
    }
    // a server-flagged id must have blocked a forward, and a dup with an own slot must have been handled
    TEST_ASSERT_GREATER_THAN(50, g_evKind[EV_SERVER_RX_ASK] - g_evKind[EV_FWD_TX]);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_table);
    RUN_TEST(test_size_zero_never_reads);
    RUN_TEST(test_ack_corpus);
    RUN_TEST(test_other_corpora_0x41);
    RUN_TEST(test_generated_valid_acks);
    RUN_TEST(test_noise_every_size);
    RUN_TEST(test_coverage_floor);
    return UNITY_END();
}
