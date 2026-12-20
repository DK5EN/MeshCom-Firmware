// MC5-APP-01: glue between radio, relay decision, the two transfer machines and the apps. Interface and rules: mc5_app.h,
// docs/mc5-app-api.md. Pure C++11, no Arduino, no heap; every byte from the radio and from the app is untrusted.
//
// All state sits in one struct (5.6 kB). Threads: mc5AppRadioIn() is the only call that may run in another task. The ring it
// feeds is single producer, single consumer: the producer writes the bytes and the length of a slot first and only then publishes
// the slot by a release store of `rtail`; the consumer reads `rtail` with acquire, so it sees the finished slot, works on it in
// place and gives it back by a release store of `rhead`; the producer reads `rhead` with acquire before it reuses a slot. Each
// index has exactly one writer, neither side ever waits, no lock is held, so the radio task can neither block nor be blocked.
// `st.rxDropped` too has one writer (the producer); every other counter belongs to the loop.
#include "mc5_app.h"

#include <stdio.h>
#include <string.h>

#include "fnv1a.h"
#include "mc5_body.h"

namespace
{
const uint8_t kTries = 3;                   // radio send attempts of one frame
const uint32_t kWindowMs = 600000u;         // proof limit window, and how long a transfer number stays used
const uint32_t kQueueMs = 30000u;           // a frame that found no gap for so long is dropped: normal messages go first, so a wait has no other end
const uint32_t kCancelQueueMs = 60000u;     // the "cancelled" status: without it the receiver keeps a dead transfer open for 10 minutes
const uint32_t kProofQueueMs = 300000u;     // proof and key: they mean something later too, and the app is told when they are dropped
const uint8_t kFirstMax = 10;               // proofs that may go before normal messages, own and relayed together, per kWindowMs

#if MC5_APP_PHONE
const uint8_t kSmallN = 4;                  // answers to the app: SENT, ERROR, STATE (never evicted, the app asks again)
const uint8_t kSmallMax = 48;               // STATE with the longest callsign is 41 bytes
const uint8_t kFloodHops = 4;               // proof and key
const uint8_t kXidMem = 4;
const uint8_t kLoopMax = 16;                // machine events handled per step
const uint8_t kTextEmcom = 1;               // header priority of proofs: EMCOM
#endif

// The big locals (a decoded frame, a body struct) must not add up in one stack frame of the loop task.
#if defined(__GNUC__) || defined(__clang__)
#define MC5_NOINLINE __attribute__((noinline))
#else
#define MC5_NOINLINE
#endif

static_assert((MC5_APP_RADIO_IN & (MC5_APP_RADIO_IN - 1)) == 0, "ring indices wrap at 2^32, the size must divide it");

enum TextState : uint8_t { T_NONE = 0, T_COLLECT, T_DEAD };   // DEAD: the text failed, its remaining pieces are swallowed

struct RxSlot { uint32_t len; uint8_t b[MC5_FRAME_MAX]; };
struct QEntry { uint8_t used, relay, tries, len, targeted, xfer, op, first, time; uint16_t ref; uint32_t at, ttl; uint32_t seq; uint8_t b[MC5_FRAME_MAX]; };
#if MC5_APP_PHONE
struct Small { uint8_t len; uint8_t b[kSmallMax]; };
struct Big { uint8_t len; uint8_t b[MC5_LINK_MAX]; };
#endif

struct State
{
    bool ready;
    Mc5AppIo io;
    Mc5AppStats st;
    uint32_t decodeFail, blockedDrop, appDrop, ansLost, tooBig, idleDrop, ownFail, noQuery, ownDrop, textDrop;
    uint16_t typeCnt[8];                       // types 16 to 23 received for this node or for everybody, after dedup

    RxSlot ring[MC5_APP_RADIO_IN];
    uint32_t rhead, rtail;                     // rtail: producer only, rhead: loop only

    QEntry q[MC5_APP_RADIO_OUT];
    uint32_t qseq;
    uint32_t now;                              // time of the last call that brought one
    uint8_t firstN, firstPos;                  // proofs that were given the priority: their last kFirstMax times, firstPos = the oldest once full
    uint32_t firstAt[kFirstMax];
    int8_t taken;                              // entry the radio holds, -1 none

#if MC5_APP_PHONE
    Small small[kSmallN];
    Big big[MC5_APP_PHONE_OUT];
#endif
    uint8_t sHead, sCount, bHead, bCount;

    bool queried;                              // the app of this session has sent QUERY
    uint8_t rr;                                // which machine steps first
    uint16_t txXid, rxXid;                     // transfers the app has not been told the end of, 0 none
    Mc5Seen seen;
#if MC5_APP_PHONE
    Mc5XferTx tx;
    Mc5XferRx rx;
    uint8_t snap[sizeof(Mc5XferTx) > sizeof(Mc5XferRx) ? sizeof(Mc5XferTx) : sizeof(Mc5XferRx)];   // a machine as it was before a step that is taken back

    uint8_t textState, textPrio, textDestLen, textNext;   // textNext: number of the piece that must come now
    uint16_t textRef, textLen;
    char textDest[16];
    char text[MC5_APP_TEXT_MAX + 1];

    uint32_t proofAt[MC5_PROOF_PER_10MIN];
    uint8_t proofN;
    // the last texts given to the mesh: the app sends one again with the same reference when the answer did not reach it
    struct SentText { uint32_t hash, id, at; uint16_t ref; uint8_t parts; } sentText[MC5_APP_SENT_MEM];   // parts 0 = free
    uint8_t sentNext;
    uint32_t keyAt[MC5_KEYS_PER_HOUR];
    uint8_t keyN;
    uint16_t xidUsed[kXidMem];
    uint32_t xidAt[kXidMem];
    uint8_t xidOn[kXidMem];
#endif

    // MC5-TIME-01
    Mc5TimeSched ts;
    bool timeOn;
    uint32_t timeRnd;                          // xorshift state, seeded by the switch
    uint32_t timeTry;                          // last look at the source: once per second is enough
    uint32_t timeSent, timeHeard;
};

MC5_SLOW_RAM State g_state;   // cleared by mc5AppInit()
State *S = &g_state;   // only the host test moves it (mc5AppTestSelect)
#ifdef UNIT_TEST
void (*g_tap)(const Mc5Frame &f);   // host test: sees every frame the loop decoded, as received
#endif

// --- ring indices -----------------------------------------------------------------------------------------------------------
uint32_t ldAcq(const uint32_t *p)
{
#if defined(__GNUC__) || defined(__clang__)
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#else
    return *(const volatile uint32_t *)p;
#endif
}

void stRel(uint32_t *p, uint32_t v)
{
#if defined(__GNUC__) || defined(__clang__)
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#else
    *(volatile uint32_t *)p = v;
#endif
}

bool since(uint32_t now, uint32_t t, uint32_t ms) { return (uint32_t)(now - t) >= ms; }   // wraps; ms below 2^31

#if MC5_APP_PHONE
bool sameStation(const Mc5Station &a, const Mc5Station &b) { return a.ssid == b.ssid && strncmp(a.call, b.call, sizeof a.call) == 0; }
#endif

bool listen5() { return S->io.listen5(); }
#if MC5_APP_PHONE
bool featuresOn() { return listen5() && S->io.phoneMax() >= MC5_LINK_MAX; }   // bits 1 to 4 of STATE
#endif

bool ownStation(Mc5Station &me)
{
    memset(&me, 0, sizeof me);
    S->io.own(me);
    me.call[sizeof me.call - 1] = 0;
    return me.call[0] != 0;
}

#if MC5_APP_PHONE
unsigned countBits(const uint8_t *map, unsigned total)
{
    unsigned c = 0;
    for (unsigned i = 0; i < total && i < 256; i++)
        c += (map[i >> 3] >> (7 - (i & 7))) & 1u;
    return c;
}
#endif

#if MC5_APP_PHONE
// --- queue to the app ---------------------------------------------------------------------------------------------------------
bool smallRoom() { return S->sCount < kSmallN; }
Small &smallNext() { return S->small[(S->sHead + S->sCount) % kSmallN]; }
bool bigRoom() { return S->bCount < MC5_APP_PHONE_OUT; }
Big &bigNext() { return S->big[(S->bHead + S->bCount) % MC5_APP_PHONE_OUT]; }

void emptyToApp() { S->sCount = S->bCount = 0; }

// An answer to an operation of the app. Without QUERY nothing goes out; no room: the answer is lost and counted.
bool answerError(uint8_t op, uint16_t ref, uint8_t reason)
{
    if (!S->queried)
        return false;
    if (!smallRoom())
    {
        S->ansLost++;
        return false;
    }
    Small &e = smallNext();
    const int n = mc5LinkError(op, ref, reason, e.b, sizeof e.b);
    if (n <= 0)
        return false;
    e.len = (uint8_t)n;
    S->sCount++;
    return true;
}

// STATE as it is now (the same frame for the answer to QUERY and for a change of mode).
int buildState(uint8_t *out, size_t cap)
{
    Mc5Station me;
    char call[14];
    Mc5LinkState v;
    memset(&v, 0, sizeof v);
    call[0] = 0;
    if (ownStation(me) && !mc5CallFormat(me.call, me.ssid, call, sizeof call))
        call[0] = 0;
    const bool l5 = listen5();
    v.listen = l5 ? 5 : 4;
    v.features = (l5 ? MC5_FEAT_PRIO : 0u) | (featuresOn() ? (MC5_FEAT_PROOF | MC5_FEAT_IMAGE | MC5_FEAT_VOICE | MC5_FEAT_FILE) : 0u);
    v.textMax = MC5_APP_TEXT_MAX;
    v.txXid = S->txXid;
    v.rxXid = S->rxXid;
    v.call = call;
    return mc5LinkState(v, out, cap);
}

bool answerState()
{
    if (!S->queried)
        return false;
    if (!smallRoom())
    {
        S->ansLost++;   // the app asks again after 3 s
        return false;
    }
    Small &e = smallNext();
    const int n = buildState(e.b, sizeof e.b);
    if (n <= 0)
        return false;
    e.len = (uint8_t)n;
    S->sCount++;
    return true;
}

// Frames of the machines and of received proofs go to the app only when it is there and has sent QUERY.
bool appUp() { return S->queried; }

// Offers the queued frames to the app, answers first. false from phoneOut: the frame stays, the next step tries again.
void flushPhone()
{
    if (S->io.phoneMax() == 0 && (S->queried || S->sCount || S->bCount))
    {   // no app logged in any more: same as mc5AppPhoneGone(), the frames are of no use to the next one
        mc5AppPhoneGone();
        return;
    }
    for (uint8_t k = 0; k < kSmallN + MC5_APP_PHONE_OUT + 2; k++)
    {
        const size_t room = S->io.phoneMax();
        if (S->sCount)
        {
            Small &e = S->small[S->sHead];
            if (e.len <= room)
            {
                if (!S->io.phoneOut(e.b, e.len))
                    return;
            }
            else
                S->tooBig++;
            S->sHead = (uint8_t)((S->sHead + 1) % kSmallN);
            S->sCount--;
        }
        else if (S->bCount)
        {
            Big &e = S->big[S->bHead];
            if (e.len <= room)
            {
                if (!S->io.phoneOut(e.b, e.len))
                    return;
            }
            else
                S->tooBig++;   // the link got narrower than the frame: it cannot be sent, and must not block the others
            S->bHead = (uint8_t)((S->bHead + 1) % MC5_APP_PHONE_OUT);
            S->bCount--;
        }
        else
            return;
    }
}
#else
// No phone app and no transfers: nobody to answer, every limit is free.
bool appUp() { return false; }
bool smallRoom() { return true; }
#endif

// --- queue to the radio -----------------------------------------------------------------------------------------------------
QEntry *qFree()
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        if (!S->q[i].used)
            return &S->q[i];
    return nullptr;
}

bool radioFree()
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        if (S->q[i].used)
            return false;
    return true;
}

// A proof (type 22) goes before normal messages (operator decision): it is one short frame for up to 10 messages, and without it they stand
// there as "not signed". Anybody can send proofs, so only kFirstMax in 10 minutes get that; the others wait like all the rest of ours.
bool proofFirst(uint8_t type)
{
    if (type != MC5_T_PROOF)
        return false;
    if (S->firstN >= kFirstMax && !since(S->now, S->firstAt[S->firstPos], kWindowMs))   // firstPos: the oldest of the last kFirstMax
        return false;
    S->firstAt[S->firstPos] = S->now;
    S->firstPos = (uint8_t)((S->firstPos + 1u) % kFirstMax);
    if (S->firstN < kFirstMax)
        S->firstN++;
    return true;
}

// targeted: the frame has a way (its hold is the short one, mc5AppTxTargeted). xfer: a frame of the own outgoing transfer (mc5TxStep): its machine
// is told when it has left the radio (mc5TxSent), not when it was queued.
void qCommit(QEntry &e, uint8_t type, int len, bool relay, bool targeted, bool xfer)
{
    e.used = 1;
    e.relay = relay;
    e.targeted = targeted;
    e.xfer = xfer;
    e.tries = 0;
    e.op = 0;
    e.first = proofFirst(type);
    e.time = type == MC5_T_TIME;
    e.ref = 0;
    e.at = S->now;
    e.ttl = kQueueMs;
    e.len = (uint8_t)len;
    e.seq = ++S->qseq;
}

// An own frame: sender is this station, id is new and recorded as seen so that its echo is no news.
MC5_NOINLINE bool queueOwn(uint8_t type, bool targeted, const Mc5Path *path, const uint8_t *body, uint8_t blen, uint8_t prio, uint8_t hop, bool xfer = false,
                             uint8_t op = 0, uint16_t ref = 0)
{
    QEntry *e = qFree();
    Mc5Station me;
    if (!e || !ownStation(me))
        return false;
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = type;
    memcpy(f.call, me.call, sizeof f.call);
    f.ssid = me.ssid;
    f.id = S->io.newId();
    f.prio = prio;
    f.targeted = targeted;
    if (targeted && path)
    {   // the way is the relay list, every relay forwards once: hop = number of relays
        f.relayCount = path->count < MC5_RELAYS_MAX ? path->count : MC5_RELAYS_MAX;
        f.hop = f.relayCount;
        for (uint8_t i = 0; i < f.relayCount; i++)
            f.relay[i] = path->hash[i];
    }
    else
    {
        f.targeted = false;
        f.hop = hop;
    }
    f.text = body;
    f.textLen = blen;
    const int n = mc5Encode(f, e->b, MC5_FRAME_MAX);   // refuses what does not fit 255 bytes
    if (n <= 0)
    {
        S->ownFail++;
        return false;
    }
    mc5SeenOwn(S->seen, f.id);
    qCommit(*e, type, n, false, f.targeted, xfer);
    e->op = op;   // proof and key: the operation and reference of the app, for the answer when the frame is dropped
    e->ref = ref;
    if (op != 0)
        e->ttl = kProofQueueMs;
    else if (xfer && type == MC5_T_STATUS)
        e->ttl = kCancelQueueMs;
    return true;
}

#if MC5_APP_PHONE
bool queueOut(const Mc5XferOut &o, bool xfer) { return queueOwn(o.type, o.targeted, &o.path, o.body, o.len, 0, MC5_OFFER_HOPS, xfer); }
#endif

// The frame to send next: a proof with priority, then one that failed before, then relays, then own frames, each in order of arrival.
int pickNext()
{
    int best = -1;
    for (uint8_t pass = 0; pass < 4 && best < 0; pass++)
        for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        {
            const QEntry &e = S->q[i];
            if (!e.used || (pass == 0 ? !e.first : pass == 1 ? e.tries == 0 : e.relay != (pass == 2)))
                continue;
            if (best < 0 || (int32_t)(e.seq - S->q[best].seq) < 0)
                best = i;
        }
    return best;
}

// --- text and destinations --------------------------------------------------------------------------------------------------
#if MC5_APP_PHONE
bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Upper case, 1 to `max` visible characters. 0: refused.
bool upperDest(const Mc5LinkStr &d, size_t max, char *out)
{
    if (d.len < 1 || d.len > max)
        return false;
    for (uint8_t i = 0; i < d.len; i++)
    {
        char c = d.s[i];
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if ((uint8_t)c < 0x21 || (uint8_t)c > 0x7E)
            return false;
        out[i] = c;
    }
    out[d.len] = 0;
    return true;
}

bool allDigits(const char *s)
{
    for (; *s; s++)
        if (!isDigit(*s))
            return false;
    return true;
}

// `*`, a group number (1 to 131071, as in the MeshCom 5 header) or a callsign.
bool textDestOk(const char *s)
{
    if (s[0] == '*' && s[1] == 0)
        return true;
    if (allDigits(s))
    {
        if (s[0] == '0' || strlen(s) > 6)
            return false;
        uint32_t v = 0;
        for (; *s; s++)
            v = v * 10 + (uint32_t)(*s - '0');   // at most 6 digits
        return v <= 131071u;
    }
    char base[10];
    uint8_t ssid;
    return mc5CallParse(s, base, ssid);
}

uint8_t sendTextReason(int rc)
{
    if (rc == MC5_E_LENGTH)
        return MC5_R_TOO_BIG;
    if (rc == MC5_E_RANGE || rc == MC5_E_TYPE)
        return MC5_LR_BAD_FRAME;
    return MC5_R_BUSY;
}

// --- limits -------------------------------------------------------------------------------------------------------------------
// Forgets the times that are older than the window.
void expireTimes(uint32_t *at, uint8_t &n, uint32_t now, uint32_t window)
{
    uint8_t k = 0;
    for (uint8_t i = 0; i < n; i++)
        if (!since(now, at[i], window))
            at[k++] = at[i];
    n = k;
}

// Gives one use of a limit back: its frame never left.
void returnTime(uint32_t *at, uint8_t &n, uint32_t when)
{
    for (uint8_t i = 0; i < n; i++)
        if (at[i] == when)
        {
            at[i] = at[--n];
            return;
        }
}

void expireLimits(uint32_t now)
{
    expireTimes(S->proofAt, S->proofN, now, kWindowMs);
    expireTimes(S->keyAt, S->keyN, now, MC5_KEY_WINDOW_MS);
    for (uint8_t i = 0; i < kXidMem; i++)
        if (S->xidOn[i] && since(now, S->xidAt[i], kWindowMs))
            S->xidOn[i] = 0;
}

bool xidUsed(uint16_t xid)
{
    for (uint8_t i = 0; i < kXidMem; i++)
        if (S->xidOn[i] && S->xidUsed[i] == xid)
            return true;
    return false;
}

void xidNote(uint16_t xid, uint32_t now)
{
    uint8_t pick = 0;
    for (uint8_t i = 0; i < kXidMem; i++)
    {
        if (!S->xidOn[i])
        {
            pick = i;
            break;
        }
        if ((uint32_t)(now - S->xidAt[i]) > (uint32_t)(now - S->xidAt[pick]))   // all used: the oldest one is replaced
            pick = i;
    }
    S->xidUsed[pick] = xid;
    S->xidAt[pick] = now;
    S->xidOn[pick] = 1;
}

// --- operations of the app ----------------------------------------------------------------------------------------------------
void putSent(uint16_t ref, uint8_t parts, uint32_t id)
{
    Small &e = smallNext();
    const int n = mc5LinkSent(ref, 0, parts, id, e.b, sizeof e.b);
    if (n > 0)
    {
        e.len = (uint8_t)n;
        S->sCount++;
    }
}

void opSendText(const Mc5LinkIn &v, uint32_t now)
{
    State &s = *S;
    uint8_t why = 0;
    if (v.piece == 0)
    {   // a new text, also with the reference of an unfinished one: that one is dropped
        if (s.textState == T_COLLECT)
            s.textDrop++;
        s.textState = T_NONE;
        s.textLen = 0;
        s.textRef = v.ref;
        if (v.prio != 0 && !listen5())
            why = MC5_R_NOT_LISTENING;
        else if (!upperDest(v.dest, sizeof s.textDest - 1, s.textDest) || !textDestOk(s.textDest))
            why = MC5_LR_BAD_FRAME;
        else
        {
            s.textState = T_COLLECT;
            s.textPrio = v.prio;
            s.textNext = 0;
        }
    }
    else if (s.textState == T_DEAD && s.textRef == v.ref)
    {
        if (!v.more)
            s.textState = T_NONE;
        return;
    }
    else if (s.textState != T_COLLECT || s.textRef != v.ref || v.piece != s.textNext)
    {   // a piece is missing or came twice: never send a text with a hole
        s.textRef = v.ref;
        why = MC5_LR_BAD_FRAME;
    }
    else
    {   // a later piece repeats priority and destination of the first one
        char dest[16];
        if (v.prio != s.textPrio || !upperDest(v.dest, sizeof dest - 1, dest) || strcmp(dest, s.textDest) != 0)
            why = MC5_LR_BAD_FRAME;
    }
    if (!why && (size_t)s.textLen + v.dataLen > MC5_APP_TEXT_MAX)
        why = MC5_R_TOO_BIG;
    if (why)
    {
        s.textState = v.more ? T_DEAD : T_NONE;
        answerError(MC5_OP_SEND_TEXT, v.ref, why);
        return;
    }
    if (v.dataLen)
        memcpy(s.text + s.textLen, v.data, v.dataLen);
    s.textLen = (uint16_t)(s.textLen + v.dataLen);
    s.textNext++;
    if (v.more)
        return;

    // last piece
    s.textState = T_NONE;
    s.text[s.textLen] = 0;
    if (s.textLen == 0)
        why = MC5_LR_BAD_FRAME;
    else if (s.textPrio != 0 && !listen5())
        why = MC5_R_NOT_LISTENING;
    else if (!smallRoom())
    {   // the app could not be told the result: do not send, it sends again
        s.ansLost++;
        return;
    }
    uint32_t id = 0;
    uint8_t parts = 0;
    uint32_t hash = 0;
    if (!why)
    {
        hash = fnv1aAdd(fnv1aBuf(FNV1A_INIT, s.textDest, strlen(s.textDest)), s.textPrio);
        hash = fnv1aBuf(hash, s.text, s.textLen);
        for (const State::SentText &t : s.sentText)
            if (t.parts && t.ref == v.ref && t.hash == hash && !since(now, t.at, MC5_APP_RESEND_MS))
            {   // already on its way: the same answer again, no second message
                putSent(v.ref, t.parts, t.id);
                return;
            }
        const int rc = s.io.sendText(s.textPrio, s.textDest, s.text, s.textLen, id, parts);
        if (rc != 0)
            why = sendTextReason(rc);
    }
    if (why)
    {
        answerError(MC5_OP_SEND_TEXT, v.ref, why);
        return;
    }
    s.sentText[s.sentNext] = {hash, id, now, v.ref, parts};
    s.sentNext = (uint8_t)((s.sentNext + 1) % MC5_APP_SENT_MEM);
    putSent(v.ref, parts, id);
}

// An entry leaves the queue unsent. Never the one the radio holds.
#endif

void qDrop(QEntry &e, uint8_t why = MC5_R_TIMEOUT)
{
    e.used = 0;
    if (e.relay)
        S->st.relayDropped++;
    else
        S->ownDrop++;
#if MC5_APP_PHONE
    if (e.xfer)
        mc5TxSent(S->tx, false, S->now);   // its machine asks or sends again by its own timeouts, and reports when they are used up
    if (e.op == MC5_OP_KEY_TX)
        returnTime(S->keyAt, S->keyN, e.at);
    if (e.op == MC5_OP_PROOF_TX)
        returnTime(S->proofAt, S->proofN, e.at);
    if (e.op != 0 && appUp())
        answerError(e.op, e.ref, why);
#else
    (void)why;
#endif
}

// The node listens for 4 again. Its only caller has reset both machines before, so none waits for the radio. A proof or key of the app that did
// not leave is reported (reason 9) and gives its limit back.
void emptyToRadio()
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
    {
        QEntry &e = S->q[i];
        e.xfer = 0;
        if (e.used && i != S->taken && e.op != 0)
            qDrop(e, MC5_R_NOT_LISTENING);
        e.used = 0;
    }
    S->taken = -1;
}

// Normal messages always go first, so the queue to the radio can stand still for any time: an old frame is dropped, not sent late.
void expireQueue(uint32_t now)
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
    {
        QEntry &e = S->q[i];
        if (e.used && i != S->taken && since(now, e.at, e.ttl) && (e.op == 0 || !appUp() || smallRoom()))
            qDrop(e);
    }
}

#if MC5_APP_PHONE
// The app cancelled its transfer: what still waits of it must not open it again at the receiver after the "cancelled".
void dropXfer()
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        if (S->q[i].used && S->q[i].xfer && i != S->taken)
            qDrop(S->q[i]);
}

void opTxStart(const Mc5LinkIn &v, uint32_t now)
{
    State &s = *S;
    if (!featuresOn())
    {
        answerError(v.op, v.ref, MC5_R_NOT_LISTENING);
        return;
    }
    char dest[16];
    Mc5Station me;
    Mc5Offer o;
    memset(&o, 0, sizeof o);
    if (!upperDest(v.dest, 12, dest) || allDigits(dest) || !mc5CallParse(dest, o.to.call, o.to.ssid) || !ownStation(me) || sameStation(me, o.to))
    {   // a group number, `*`, no callsign, or the own call
        answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
        return;
    }
    const uint32_t limit = v.kind == MC5_K_VOICE ? MC5_VOICE_MAX : v.kind == MC5_K_IMAGE ? MC5_IMAGE_MAX : MC5_FILE_MAX;
    if (v.size > limit)
    {
        answerError(v.op, v.ref, MC5_R_TOO_BIG);
        return;
    }
    if (s.tx.phase != 0 || s.tx.reportDue || s.txXid != 0)
    {
        answerError(v.op, v.ref, MC5_R_BUSY);
        return;
    }
    if (xidUsed(v.ref))
    {   // the receiver keeps the result of a number for 10 minutes and would answer with it
        answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
        return;
    }
    o.xid = v.ref;
    o.kind = v.kind;
    o.format = v.format;
    o.size = v.size;
    o.blockLen = MC5_BLOCK_MAX;
    memcpy(o.digest, v.digest, sizeof o.digest);
    for (uint8_t i = 0; i < v.name.len; i++)
        if (v.name.s[i] == 0)
        {
            answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
            return;
        }
    memcpy(o.name, v.name.s, v.name.len);
    if (!mc5TxStart(s.tx, o, s.io.air, now))
    {   // The codec holds the rest of the rules: name characters, size and block count. An offer it takes, refused all the same: the last frame
        // of the old transfer is still in the radio queue (mc5TxSent has not told). That is "busy, try again", and the number stays unused.
        Mc5Offer c = o;
        c.hasBack = false;
        uint8_t tmp[MC5_TEXT_MAX];
        answerError(v.op, v.ref, mc5T19Encode(c, tmp, sizeof tmp) > 0 ? (uint8_t)MC5_R_BUSY : (uint8_t)MC5_LR_BAD_FRAME);
        return;
    }
    s.txXid = v.ref;
    xidNote(v.ref, now);
}

void opTxData(const Mc5LinkIn &v)
{
    State &s = *S;
    const bool known = s.tx.phase != 0 && s.tx.offer.xid == v.ref;
    if (!known)
        answerError(v.op, v.ref, MC5_LR_UNKNOWN_XID);
    else if (!mc5TxData(s.tx, v.ref, v.index, v.data, v.dataLen))
        answerError(v.op, v.ref, MC5_LR_BAD_FRAME);   // not asked for, a wrong length, or a block that is there already
}

void opProofKey(const Mc5LinkIn &v, uint32_t now)
{
    State &s = *S;
    const bool proof = v.op == MC5_OP_PROOF_TX;
    if (!featuresOn())
    {
        answerError(v.op, v.ref, MC5_R_NOT_LISTENING);
        return;
    }
    if (proof)
    {
        Mc5Proof p;
        if (mc5T22Decode(v.data, v.dataLen, p) != 0)
        {
            answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
            return;
        }
        if (s.proofN >= MC5_PROOF_PER_10MIN)
        {
            answerError(v.op, v.ref, MC5_LR_TOO_OFTEN);
            return;
        }
    }
    else
    {
        Mc5Key k;
        if (mc5T23Decode(v.data, v.dataLen, k) != 0)
        {
            answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
            return;
        }
        if (s.keyN >= MC5_KEYS_PER_HOUR)
        {
            answerError(v.op, v.ref, MC5_LR_TOO_OFTEN);
            return;
        }
    }
    // No room in the radio queue counts as "too often": the app tries again later, and the limit is not used up.
    if (!queueOwn(proof ? MC5_T_PROOF : MC5_T_KEY, false, nullptr, v.data, v.dataLen, proof ? kTextEmcom : 0, kFloodHops, false, v.op, v.ref))
    {
        answerError(v.op, v.ref, MC5_LR_TOO_OFTEN);
        return;
    }
    if (proof)
        s.proofAt[s.proofN++] = now;
    else
        s.keyAt[s.keyN++] = now;
}

// An operation on a transfer that exists: refused while the node does not listen for MeshCom 5, unknown number: reason 11.
void opTransfer(const Mc5LinkIn &v, uint32_t now)
{
    State &s = *S;
    if (!listen5())
    {
        answerError(v.op, v.ref, MC5_R_NOT_LISTENING);
        return;
    }
    const bool rxKnown = s.rx.phase != 0 && s.rx.offer.xid == v.ref;
    bool ok = true;
    switch (v.op)
    {
    case MC5_OP_CANCEL:
        ok = v.dir == 0 ? mc5TxCancel(s.tx, v.ref, now) : mc5RxCancel(s.rx, v.ref, now);
        if (ok && v.dir == 0)
            dropXfer();
        break;
    case MC5_OP_RX_ACK:
        ok = mc5RxAck(s.rx, v.ref, v.index, now);
        break;
    case MC5_OP_RX_HAVE:
        ok = mc5RxHave(s.rx, v.ref, v.data, now);
        break;
    case MC5_OP_RX_DONE:
        ok = mc5RxDone(s.rx, v.ref, v.result == 0, now) || rxKnown;   // known but not accepted (blocks missing): nothing, as the table says
        break;
    default:
        break;
    }
    if (!ok)
        answerError(v.op, v.ref, MC5_LR_UNKNOWN_XID);
}
#endif

// --- time frame (MC5-TIME-01) ----------------------------------------------------------------------------------------------------
const uint32_t kTimeLookMs = 1000u;    // the source is looked at once per second at most
const uint32_t kTimeRetryMs = 60000u;  // queued but never sent (source gone for a moment, channel busy): again after this

uint32_t timeRand()
{
    uint32_t x = S->timeRnd;   // xorshift32; the switch seeds it, never 0
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    S->timeRnd = x;
    return x;
}

// The body is not known when the frame is queued: it is stamped when the radio takes it (stampTime). A placeholder of the right length goes in.
MC5_NOINLINE void timeQueue()
{
    uint8_t body[8];
    Mc5Time t;
    t.utc = 0;
    t.source = MC5_TIME_NTP;
    t.errSec = 1;
    const int n = mc5T18Encode(t, body, sizeof body);
    if (n > 0 && queueOwn(MC5_T_TIME, false, nullptr, body, (uint8_t)n, 0, 0))
    {
        S->ts.from = S->now;
        S->ts.wait = kTimeRetryMs;   // the full interval starts with the send (mc5AppTxEnded)
    }
}

// A waiting own time frame goes; one the radio holds stays until mc5AppTxEnded().
void timeUnqueue()
{
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        if (S->q[i].used && S->q[i].time && i != S->taken)
            S->q[i].used = 0;
}

// A readable time frame of another station. With an own live source it counts only when both agree: a node with a wrong time must not
// silence the right ones.
MC5_NOINLINE void timeHeard(const uint8_t *body, uint8_t len)
{
    State &s = *S;
    Mc5Time t;
    uint64_t utc;
    uint8_t src;
    s.timeHeard++;
    if (!s.timeOn || mc5T18Decode(body, len, t) != 0)
        return;
    if (s.io.liveTime && s.io.liveTime(utc, src))
    {
        const uint64_t sec = utc / 1000u;
        if ((sec > t.utc ? sec - t.utc : t.utc - sec) > MC5_TIME_AGREE_S)
            return;
    }
    timeUnqueue();
    mc5TimeNext(s.ts, s.now, timeRand());
}

// Called every pass. Sends only with a live source and when nothing else is on its way; no source: nothing is queued, nothing is rescheduled.
void timeStep(uint32_t now)
{
    State &s = *S;
    if (!s.timeOn || !s.io.liveTime || !listen5() || !mc5TimeDue(s.ts, now) || !radioFree() || s.txXid || s.rxXid)
        return;
#if MC5_APP_PHONE
    if (s.tx.phase || s.rx.phase)
        return;
#endif
    if (!since(now, s.timeTry, kTimeLookMs))
        return;
    s.timeTry = now;
    uint64_t utc;
    uint8_t src;
    if (s.io.liveTime(utc, src))
        timeQueue();
}

// The entry holds a frame of type 18: its body gets the time of the source at the end of the send. False: no source now, no frame.
MC5_NOINLINE bool stampTime(QEntry &e)
{
    State &s = *S;
    uint64_t utc;
    uint8_t src;
    uint8_t body[8];
    Mc5Frame f;
    if (!s.timeOn || !s.io.liveTime || !s.io.air || !s.io.liveTime(utc, src) || mc5Decode(e.b, e.len, f) != 0)
        return false;
    const int n = mc5TimeBody(utc, s.io.air(e.len), src, body, sizeof body);
    if (n <= 0)
        return false;
    f.text = body;
    f.textLen = (uint8_t)n;
    return mc5Encode(f, e.b, MC5_FRAME_MAX) == (int)e.len;   // the length does not change
}

// --- received frames ----------------------------------------------------------------------------------------------------------
Mc5Path pathOf(const Mc5Frame &f)
{
    Mc5Path p;
    memset(&p, 0, sizeof p);
    p.count = f.relayCount < MC5_RELAYS_MAX ? f.relayCount : MC5_RELAYS_MAX;
    for (uint8_t i = 0; i < p.count; i++)
        p.hash[i] = f.relay[i];
    return p;
}

#if MC5_APP_PHONE
// A status belongs to one machine: the sender's own transfer wins when sender and number fit it; only a "cancelled" can be meant for
// the incoming one. (Both fit when a station sends to us and receives from us under the same number: not decidable, tx wins.)
void routeStatus(const Mc5Station &from, const Mc5Status &s, bool targeted, const Mc5Path &trav, uint32_t now)
{
    State &st = *S;
    if (st.tx.phase != 0 && s.xid == st.tx.offer.xid && sameStation(from, st.tx.offer.to))
    {
        if (!targeted)
            mc5TxBackPath(st.tx, trav);   // a flooded status has collected the way back
        mc5TxStatus(st.tx, from, s, now);
    }
    else if (st.rx.phase != 0 && s.state == MC5_X_CANCELLED && s.xid == st.rx.offer.xid && sameStation(from, st.rx.from))
        mc5RxStatus(st.rx, from, s, now);
}

void toApp(uint8_t type, const uint8_t *body, uint8_t blen, const char *callStr)
{
    State &s = *S;
    if (!appUp() || !featuresOn() || !bigRoom())
    {
        s.appDrop++;
        return;
    }
    Big &e = bigNext();
    const int n = type == MC5_T_PROOF ? mc5LinkProofRx(callStr, body, blen, e.b, sizeof e.b) : mc5LinkKeyRx(callStr, body, blen, e.b, sizeof e.b);
    if (n <= 0)
    {
        s.appDrop++;
        return;
    }
    e.len = (uint8_t)n;
    s.bCount++;
}
#endif

MC5_NOINLINE void deliver(uint8_t type, const uint8_t *body, uint8_t blen, const Mc5Station &from, const char *callStr, bool targeted, const Mc5Path &trav,
             bool blocked, uint32_t now)
{
    State &s = *S;
    switch (type)
    {
#if MC5_APP_PHONE
    case MC5_T_OFFER:
    {
        Mc5Offer o;
        if (mc5T19Decode(body, blen, o) != 0)
            s.decodeFail++;
        else
            mc5RxOffer(s.rx, from, o, targeted ? nullptr : &trav, appUp() && featuresOn(), blocked, s.io.air, now);
        break;
    }
    case MC5_T_BLOCK:
    {
        Mc5Block b;
        if (mc5T20Decode(body, blen, b) != 0)
            s.decodeFail++;
        else
            mc5RxBlock(s.rx, from, b, now);
        break;
    }
    case MC5_T_STATUS:
    {
        Mc5Status st;
        if (mc5T21Decode(body, blen, st) != 0)
            s.decodeFail++;
        else
            routeStatus(from, st, targeted, trav, now);
        break;
    }
    case MC5_T_PROOF:
    {
        Mc5Proof p;
        if (mc5T22Decode(body, blen, p) != 0)
            s.decodeFail++;
        else
            toApp(type, body, blen, callStr);
        break;
    }
    case MC5_T_KEY:
    {
        Mc5Key k;
        if (mc5T23Decode(body, blen, k) != 0)
            s.decodeFail++;
        else
            toApp(type, body, blen, callStr);
        break;
    }
#else
    (void)targeted, (void)trav, (void)blocked, (void)now;
#endif
    case MC5_T_TIME:
    {
        Mc5TimeFields t;
        if (!mc5TimeRead(body, blen, t))
        {
            s.decodeFail++;
            break;
        }
        Mc5Station own;
        if (!ownStation(own) || (from.ssid == own.ssid && !strcmp(from.call, own.call)))
            break;   // an echo of ours
        timeHeard(body, blen);
        if (s.timeOn && s.io.timeIn)
            s.io.timeIn(t, callStr);
        break;
    }
    default:
        break;   // 16, 17: counted, nothing more yet
    }
}

MC5_NOINLINE void forward(const Mc5Frame &f)
{
    QEntry *e = qFree();
    int n = 0;
    if (e)
        n = mc5Encode(f, e->b, MC5_FRAME_MAX);   // the entry is not the receive buffer the text points into
    if (!e || n <= 0)
    {
        S->st.relayDropped++;
        return;
    }
    qCommit(*e, f.type, n, true, f.targeted, false);
}

MC5_NOINLINE void onRadio(const uint8_t *b, size_t len, uint32_t now)
{
    State &s = *S;
    Mc5Frame f;
    if (mc5Decode(b, len, f) != 0)
    {
        s.decodeFail++;
        return;
    }
    s.st.rx++;
#ifdef UNIT_TEST
    if (g_tap)
        g_tap(f);
#endif
    const uint8_t type = f.type;
    Mc5Station me;
    if (type < MC5_EXT_FIRST || type > 31 || type == MC5_RM || !ownStation(me))
        return;
    Mc5Station from;
    memset(&from, 0, sizeof from);
    memcpy(from.call, f.call, sizeof from.call - 1);
    from.ssid = f.ssid;
    char callStr[14];
    if (!mc5CallFormat(from.call, from.ssid, callStr, sizeof callStr))
        callStr[0] = 0;
    const bool blocked = callStr[0] && s.io.blocked(callStr);
    const Mc5Path trav = pathOf(f);   // as received: mc5Relay() changes the list
    const bool targeted = f.targeted;
    const uint8_t *body = f.text;
    const uint8_t blen = f.textLen;

#if MC5_APP_PHONE
    if (type == MC5_T_BLOCK && targeted && f.relayCount > 0 && f.hop + 1 == f.relayCount && from.ssid == me.ssid && !strcmp(from.call, me.call))
        mc5TxEcho(s.tx, now);   // our block, passed on by the first relay
#endif
    Mc5RelayDo d = mc5Relay(s.seen, f, me);
    if (s.io.relayOn && !s.io.relayOn())
        d.forward = false;   // --mesh off: deliver, never repeat
    if (blocked)
    {   // As for MeshCom 4 (lora_functions.cpp, BLK-01): a blocked call is dropped and not relayed; only an offer is answered, with a refusal.
        s.blockedDrop++;
        d.forward = false;
        d.deliver = d.deliver && type == MC5_T_OFFER;
    }
    if (d.deliver && type >= MC5_T_PATH_ACK && type <= MC5_T_KEY)
        s.typeCnt[type - MC5_T_PATH_ACK]++;
    if (d.forward)
        forward(f);
    if (d.deliver)
        deliver(type, body, blen, from, callStr, targeted, trav, blocked, now);
}

MC5_NOINLINE void drainRadio(uint32_t now)
{
    State &s = *S;
    for (;;)
    {
        const uint32_t h = s.rhead;
        if (h == ldAcq(&s.rtail))
            return;
        RxSlot &sl = s.ring[h % MC5_APP_RADIO_IN];
        if (listen5())
            onRadio(sl.b, sl.len, now);
        else
            s.idleDrop++;
        stRel(&s.rhead, h + 1);   // only now the producer may write the slot again
    }
}

#if MC5_APP_PHONE
// --- the machines ----------------------------------------------------------------------------------------------------------------
void pushBig(int n)
{
    if (n <= 0)
        return;
    bigNext().len = (uint8_t)n;
    S->bCount++;
}

void handleTx(Mc5Do d, const Mc5XferOut &o)
{
    State &s = *S;
    switch (d)
    {
    case MC5_DO_SEND:
        if (!queueOut(o, true))
            mc5TxSent(s.tx, false, 0);   // never queued: the machine does not wait for the radio
        break;
    case MC5_DO_NEED:
        if (appUp())
            pushBig(mc5LinkTxNeed(o.xid, o.index, o.count, bigNext().b, MC5_LINK_MAX));
        break;
    case MC5_DO_REPORT:
        if (o.state >= MC5_X_DONE && o.xid == s.txXid)
            s.txXid = 0;
        if (appUp())
            pushBig(mc5LinkTxState(o.xid, o.state, o.reason, o.done, o.total, bigNext().b, MC5_LINK_MAX));
        break;
    default:
        break;
    }
}

void handleRx(Mc5Do d, const Mc5XferOut &o)
{
    State &s = *S;
    switch (d)
    {
    case MC5_DO_SEND:
        queueOut(o, false);
        break;
    case MC5_DO_OFFER:
    {
        s.rxXid = s.rx.offer.xid;
        char from[14];
        if (appUp() && mc5CallFormat(s.rx.from.call, s.rx.from.ssid, from, sizeof from))
            pushBig(mc5LinkRxOffer(from, s.rx.offer, bigNext().b, MC5_LINK_MAX));
        break;
    }
    case MC5_DO_DATA:
        if (appUp())
            pushBig(mc5LinkRxData(o.xid, o.index, o.body, o.len, bigNext().b, MC5_LINK_MAX));
        break;
    case MC5_DO_REPORT:
        if (o.state >= MC5_X_DONE && o.xid == s.rxXid)
            s.rxXid = 0;
        if (appUp())
            pushBig(mc5LinkRxState(o.xid, o.state, o.reason, o.done, o.total, bigNext().b, MC5_LINK_MAX));
        break;
    default:
        break;
    }
}

// An event of a machine for the app (NEED, REPORT, OFFER, DATA) needs room in the queue to the app when an app is there (a lost event cannot
// be asked for again). No app: the events are dropped, the machines go on by their timeouts, and a later QUERY asks for the offer again.
bool mayStep() { return !appUp() || bigRoom(); }

bool needsApp(Mc5Do d) { return d == MC5_DO_NEED || d == MC5_DO_REPORT || d == MC5_DO_OFFER || d == MC5_DO_DATA; }

// The queue to the app is full: the machine still steps, so its timeouts and its frames for the radio go on. A step that wants to tell
// the app something is taken back (state as before), and comes again when there is room: nothing is lost, nothing waits for the app
// that does not need it.
template <typename M, typename StepFn, typename HandleFn>
bool stepMachine(M &m, void *snap, StepFn stepFn, HandleFn handleFn, uint32_t now)
{
    Mc5XferOut o;
    memset(&o, 0, sizeof o);
    const bool room = mayStep();
    if (!room)
        memcpy(snap, &m, sizeof m);
    const Mc5Do d = stepFn(m, radioFree(), o, now);
    if (!room && needsApp(d))
    {
        memcpy(&m, snap, sizeof m);
        return false;
    }
    handleFn(d, o);
    return d != MC5_DO_NOTHING;
}

MC5_NOINLINE void pumpMachines(uint32_t now)
{
    State &s = *S;
    for (uint8_t k = 0; k < kLoopMax; k++)
    {
        bool any = false;
        for (uint8_t m = 0; m < 2; m++)
        {
            if ((m ^ s.rr) == 0)
                any = stepMachine(s.tx, s.snap, mc5TxStep, handleTx, now) || any;
            else
                any = stepMachine(s.rx, s.snap, mc5RxStep, handleRx, now) || any;
        }
        if (!any)
            break;
    }
    s.rr ^= 1;
}
#endif

} // namespace

// --- public ------------------------------------------------------------------------------------------------------------------------
void mc5AppInit(const Mc5AppIo &io)
{
    State &s = *S;
    memset(&s, 0, sizeof s);
    s.io = io;
    s.taken = -1;
    s.ready = io.listen5 && io.own && io.newId && io.blocked && io.air && io.phoneOut && io.phoneMax && io.sendText;
}

#if MC5_APP_PHONE
void mc5AppPhoneIn(const uint8_t *frame, size_t len, uint32_t now)
{
    State &s = *S;
    if (!s.ready)
        return;
    s.now = now;
    s.st.phoneIn++;
    Mc5LinkIn v;
    const int e = mc5LinkParse(frame, len, v);
    if (e != 0)
    {
        s.st.phoneBad++;
        // Not 0x4D or an operation this version does not know: ignored by both sides. A known operation with bad fields is answered.
        if (e != MC5_E_TYPE && v.op >= MC5_OP_QUERY && v.op <= MC5_OP_RX_HAVE && s.queried)
            answerError(v.op, v.ref, MC5_LR_BAD_FRAME);
        return;
    }
    if (v.op == MC5_OP_QUERY)
    {
        s.queried = true;
        answerState();
        mc5RxQuery(s.rx);   // an open incoming transfer is offered again
        return;
    }
    if (!s.queried)
    {   // an old app, or one that does not know the rules: nothing is done and nothing is sent
        s.noQuery++;
        return;
    }
    switch (v.op)
    {
    case MC5_OP_SEND_TEXT:
        opSendText(v, now);
        break;
    case MC5_OP_TX_START:
        opTxStart(v, now);
        break;
    case MC5_OP_TX_DATA:
        if (!listen5())
            answerError(v.op, v.ref, MC5_R_NOT_LISTENING);
        else
            opTxData(v);
        break;
    case MC5_OP_CANCEL:
    case MC5_OP_RX_ACK:
    case MC5_OP_RX_DONE:
    case MC5_OP_RX_HAVE:
        opTransfer(v, now);
        break;
    case MC5_OP_PROOF_TX:
    case MC5_OP_KEY_TX:
        opProofKey(v, now);
        break;
    default:
        break;
    }
}

void mc5AppPhoneGone()
{
    State &s = *S;
    if (!s.ready)
        return;
    s.queried = false;
    emptyToApp();
    s.textState = T_NONE;
    s.textLen = 0;
    // An incoming transfer stays open for the next QUERY; an outgoing one goes on while blocks are there and then times out by itself.
}
#endif

void mc5AppListenChanged()
{
    State &s = *S;
    if (!s.ready)
        return;
    if (!listen5())
    {
#if MC5_APP_PHONE
        const uint16_t tx = s.txXid, rx = s.rxXid;
        const uint8_t td = (uint8_t)countBits(s.tx.map, s.tx.total), tt = s.tx.total;
        const uint8_t rd = (uint8_t)countBits(s.rx.map, s.rx.total), rt = s.rx.total;
        memset(&s.tx, 0, sizeof s.tx);   // all zero is the idle machine; nothing can be said to the other side in MeshCom 4
        memset(&s.rx, 0, sizeof s.rx);
        s.txXid = s.rxXid = 0;
        emptyToApp();
        emptyToRadio();
        stRel(&s.rhead, ldAcq(&s.rtail));
        if (s.queried)
        {
            if (tx && bigRoom())
                pushBig(mc5LinkTxState(tx, MC5_X_FAILED, MC5_R_NOT_LISTENING, td, tt, bigNext().b, MC5_LINK_MAX));
            if (rx && bigRoom())
                pushBig(mc5LinkRxState(rx, MC5_X_FAILED, MC5_R_NOT_LISTENING, rd, rt, bigNext().b, MC5_LINK_MAX));
            if (bigRoom())   // the ends first, then STATE: one ring keeps that order (3 places are enough)
                pushBig(buildState(bigNext().b, MC5_LINK_MAX));
        }
#else
        emptyToRadio();
        stRel(&s.rhead, ldAcq(&s.rtail));
#endif
        return;
    }
#if MC5_APP_PHONE
    answerState();
#endif
}

void mc5AppRadioIn(const uint8_t *frame, size_t len)
{
    State &s = *S;
    if (!s.ready || frame == nullptr || len == 0 || len > MC5_FRAME_MAX)
    {
        s.st.rxDropped++;
        return;
    }
    const uint32_t t = s.rtail;   // ours alone
    if (t - ldAcq(&s.rhead) >= MC5_APP_RADIO_IN)
    {
        s.st.rxDropped++;
        return;
    }
    RxSlot &sl = s.ring[t % MC5_APP_RADIO_IN];
    memcpy(sl.b, frame, len);
    sl.len = (uint32_t)len;
    stRel(&s.rtail, t + 1);
}

bool mc5AppTxPending()
{
    return S->ready && !radioFree();
}

size_t mc5AppTxTake(uint8_t *out, size_t cap)
{
    State &s = *S;
    if (!s.ready || out == nullptr)
        return 0;
    const int i = s.taken >= 0 ? s.taken : pickNext();
    if (i < 0)
        return 0;
    QEntry &e = s.q[i];
    if (e.len > cap)
    {   // it can never be taken with this buffer: dropped, so that it does not block the others
        s.taken = -1;
        qDrop(e);
        return 0;
    }
    if (e.time && !stampTime(e))
    {   // the source is gone: the frame is dropped, an old time never goes out (a taken entry is stamped again each time)
        s.taken = -1;
        qDrop(e);
        return 0;
    }
    memcpy(out, e.b, e.len);
    s.taken = (int8_t)i;
    return e.len;
}

void mc5AppTxEnded(bool sent, uint32_t now)
{
    State &s = *S;
    if (!s.ready || s.taken < 0)
        return;
    QEntry &e = s.q[s.taken];
    s.taken = -1;
    if (sent)
    {
        e.used = 0;
        (e.relay ? s.st.relayed : s.st.sent)++;
        if (e.time)
        {
            s.timeSent++;
            mc5TimeNext(s.ts, now, timeRand());
        }
#if MC5_APP_PHONE
        if (e.xfer)
            mc5TxSent(s.tx, true, now);   // the frame has left the radio: the waits of the transfer start now, not when it was queued
#endif
    }
    else
        e.first = 0;   // handed back (channel busy for long, transmit guards closed): from now on it waits its turn, normal messages go on
    if (!sent && e.op == 0 && ++e.tries >= kTries)   // proof and key wait for their time (expireQueue): the app is told when they are dropped
        qDrop(e);
}

bool mc5AppTxFirst()
{
    const State &s = *S;
    if (!s.ready)
        return false;
    const int i = s.taken >= 0 ? s.taken : pickNext();
    return i >= 0 && s.q[i].first;
}

bool mc5AppTxTargeted()
{
    const State &s = *S;
    if (!s.ready)
        return false;
    const int i = s.taken >= 0 ? s.taken : pickNext();
    return i >= 0 && s.q[i].targeted;
}

void mc5AppStep(uint32_t now)
{
    State &s = *S;
    if (!s.ready)
        return;
    s.now = now;
#if MC5_APP_PHONE
    expireLimits(now);
#endif
    expireQueue(now);
#if MC5_APP_PHONE
    flushPhone();
#endif
    drainRadio(now);
#if MC5_APP_PHONE
    pumpMachines(now);
#endif
    timeStep(now);
#if MC5_APP_PHONE
    flushPhone();
#endif
}

void mc5AppTimeSwitch(bool on, uint32_t now, uint32_t rnd)
{
    State &s = *S;
    if (!s.ready)
        return;
    s.timeOn = on;
    s.timeRnd = rnd | 1u;
    s.timeTry = now - kTimeLookMs;
    mc5TimeSwitch(s.ts, on, now, rnd);
    if (!on)
        timeUnqueue();   // one the radio holds: not sent again after a hand-back (stampTime)
}

bool mc5AppTimeOn() { return S->ready && S->timeOn; }

const Mc5AppStats &mc5AppStats() { return S->st; }

static unsigned queued(const State &s)
{
    unsigned n = 0;
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        n += s.q[i].used;
    return n;
}

void mc5AppPrint(void (*line)(const char *text))
{
    const State &s = *S;
    char b[112];
    snprintf(b, sizeof b, "mc5 listen=%d app=%d tx=%u rx=%u radioq=%u phoneq=%u", s.ready && s.io.listen5() ? 5 : 4, s.queried ? 1 : 0,
             (unsigned)s.txXid, (unsigned)s.rxXid, (unsigned)queued(s), (unsigned)(s.sCount + s.bCount));
    line(b);
    snprintf(b, sizeof b, "mc5 rx=%lu drop=%lu relayed=%lu rdrop=%lu sent=%lu phone=%lu bad=%lu", (unsigned long)s.st.rx, (unsigned long)s.st.rxDropped,
             (unsigned long)s.st.relayed, (unsigned long)s.st.relayDropped, (unsigned long)s.st.sent, (unsigned long)s.st.phoneIn,
             (unsigned long)s.st.phoneBad);
    line(b);
    snprintf(b, sizeof b, "mc5 types16-23=%u,%u,%u,%u,%u,%u,%u,%u", (unsigned)s.typeCnt[0], (unsigned)s.typeCnt[1], (unsigned)s.typeCnt[2],
             (unsigned)s.typeCnt[3], (unsigned)s.typeCnt[4], (unsigned)s.typeCnt[5], (unsigned)s.typeCnt[6], (unsigned)s.typeCnt[7]);
    line(b);
    snprintf(b, sizeof b, "mc5 blocked=%lu decode=%lu appdrop=%lu anslost=%lu toobig=%lu idle=%lu ownfail=%lu owndrop=%lu noquery=%lu",
             (unsigned long)s.blockedDrop, (unsigned long)s.decodeFail, (unsigned long)s.appDrop, (unsigned long)s.ansLost, (unsigned long)s.tooBig,
             (unsigned long)s.idleDrop, (unsigned long)s.ownFail, (unsigned long)s.ownDrop, (unsigned long)s.noQuery);
    line(b);
    uint32_t next = 0;
    if (s.timeOn && !since(s.now, s.ts.from, s.ts.wait))
        next = (s.ts.wait - (uint32_t)(s.now - s.ts.from)) / 1000u;
    snprintf(b, sizeof b, "mc5 time=%s sent=%lu heard=%lu next=%lus", s.timeOn ? "on" : "off", (unsigned long)s.timeSent, (unsigned long)s.timeHeard,
             (unsigned long)next);
    line(b);
}

#if defined(UNIT_TEST) && MC5_APP_PHONE
// Host test only: several nodes in one process. The caller gives memory of mc5AppTestSize() bytes (any alignment up to 16);
// nullptr selects the built-in instance again. A fresh instance must go through mc5AppInit().
size_t mc5AppTestSize() { return sizeof(State); }
void mc5AppTestSelect(void *mem) { S = mem ? (State *)mem : &g_state; }
void mc5AppTestTap(void (*tap)(const Mc5Frame &f)) { g_tap = tap; }
// Moves both ring indices (an empty ring) to test the wrap of the 32 bit counters.
void mc5AppTestRingAt(uint32_t v) { S->rhead = S->rtail = v; }

// Invariants of the state; 0 = fine, else the number of the first one that does not hold.
int mc5AppTestCheck()
{
    const State &s = *S;
    if (!s.ready)
        return 0;
    if ((uint32_t)(ldAcq(&s.rtail) - s.rhead) > MC5_APP_RADIO_IN)
        return 1;
    if (s.sCount > kSmallN || s.sHead >= kSmallN || s.bCount > MC5_APP_PHONE_OUT || s.bHead >= MC5_APP_PHONE_OUT)
        return 2;
    for (uint8_t i = 0; i < s.sCount; i++)
        if (s.small[(s.sHead + i) % kSmallN].len < 3 || s.small[(s.sHead + i) % kSmallN].len > kSmallMax)
            return 3;
    for (uint8_t i = 0; i < s.bCount; i++)
        if (s.big[(s.bHead + i) % MC5_APP_PHONE_OUT].len < 3 || s.big[(s.bHead + i) % MC5_APP_PHONE_OUT].len > MC5_LINK_MAX)
            return 4;
    for (uint8_t i = 0; i < MC5_APP_RADIO_OUT; i++)
        if (s.q[i].used && (s.q[i].len < 8 || s.q[i].tries >= kTries))
            return 5;
    if (s.taken >= MC5_APP_RADIO_OUT || (s.taken >= 0 && !s.q[s.taken].used))
        return 6;
    if (s.textLen > MC5_APP_TEXT_MAX || s.textState > T_DEAD)   // T_NONE with a length is fine: the text is cleared when the next one starts
        return 7;
    if (s.proofN > MC5_PROOF_PER_10MIN || s.keyN > MC5_KEYS_PER_HOUR)
        return 8;
    if (!s.queried && (s.sCount || s.bCount))
        return 9;
    if (s.txXid != 0 && s.tx.phase == 0 && !s.tx.reportDue)
        return 10;
    return 0;
}
#endif
