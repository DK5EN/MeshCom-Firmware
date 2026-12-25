// MC5-APP-01: src/mc5_app.cpp, the glue between radio, relay, transfers and the apps. Two and three nodes of the real module are
// connected by a fake radio channel; fake apps speak real 0x4D frames (harness.h). Then every ERROR reason, every limit, the
// threads of the radio ring, and 200,000 random inputs under ASan/UBSan with invariants after every one.
#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <deque>
#include <thread>

#include "cet_filter.h"
#include "harness.h"

void mc5AppTestTap(void (*tap)(const Mc5Frame &f));
void mc5AppTestRingAt(uint32_t v);

using namespace h;

void setUp() {}
void tearDown()
{
    mc5AppTestSelect(nullptr);
    mc5AppTestTap(nullptr);
    cur = nullptr;
}

namespace
{
const uint8_t kDigest[8] = {1, 2, 3, 4, 5, 6, 7, 8};

Bytes randomData(sim::Rng &r, size_t n)
{
    Bytes b(n);
    for (size_t i = 0; i < n; i++)
        b[i] = (uint8_t)r.next();
    return b;
}

// A radio frame as another station sends it.
Bytes mkFrame(uint8_t type, const char *from, uint32_t id, bool targeted, uint8_t hop, const std::vector<uint16_t> &relays, const Bytes &body,
              uint8_t prio = 0)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = type;
    TEST_ASSERT_TRUE(mc5CallParse(from, f.call, f.ssid));
    f.id = id;
    f.targeted = targeted;
    f.hop = hop;
    f.prio = prio;
    f.relayCount = (uint8_t)relays.size();
    for (size_t i = 0; i < relays.size(); i++)
        f.relay[i] = relays[i];
    f.text = body.data();
    f.textLen = (uint8_t)body.size();
    uint8_t b[MC5_FRAME_MAX];
    const int n = mc5Encode(f, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(b, b + n);
}

Mc5Frame decoded(const Bytes &b, bool &ok)
{
    Mc5Frame f;
    ok = mc5Decode(b.data(), b.size(), f) == 0;
    return f;
}

Bytes proofBody(uint32_t id = 0x12345, unsigned count = 1)
{
    Mc5Proof p;
    memset(&p, 0, sizeof p);
    p.keyId[0] = 9;
    p.utc = 1800000000u;
    p.count = (uint8_t)count;
    for (unsigned i = 0; i < count; i++)
    {
        p.entry[i].id = (id + i) & MC5_ID_MASK;
        memset(p.entry[i].hash, (int)(0x40 + i), 8);
    }
    memset(p.sig, 0x5A, sizeof p.sig);
    uint8_t b[MC5_TEXT_MAX];
    const int n = mc5T22Encode(p, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(b, b + n);
}

Bytes keyBody(bool revoke = false)
{
    Mc5Key k;
    memset(&k, 0, sizeof k);
    k.revoke = revoke;
    k.created = 1800000000u;
    memset(k.pub, 0x11, sizeof k.pub);
    memset(k.sig, 0x22, sizeof k.sig);
    uint8_t b[MC5_TEXT_MAX];
    const int n = mc5T23Encode(k, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(b, b + n);
}

// One node alone: feed a frame of the app, step, and give back what the node sent to the app meanwhile.
struct Solo
{
    Ctx c;
    uint32_t now = 1000;
    explicit Solo(const char *call = "DK5AA-1", bool query = true)
    {
        init(c, 0, call);
        if (query)
            this->query();
    }
    ~Solo() { mc5AppTestSelect(nullptr); cur = nullptr; }
    std::vector<NF> sendFrame(const Bytes &f)
    {
        const size_t mark = c.inbox.size();
        phoneIn(c, f, now);
        advance(5);
        return std::vector<NF>(c.inbox.begin() + mark, c.inbox.end());
    }
    void advance(uint32_t ms)
    {
        for (uint32_t t = 0; t < ms; t += 5)
        {
            now += 5;
            step(c, now);
        }
    }
    void query() { sendFrame(fQuery()); }
};

// the one answer a frame must get (the line of the caller is the one Unity reports)
void expectErrorAt(int line, const std::vector<NF> &fr, uint8_t op, unsigned ref, uint8_t reason)
{
    UNITY_TEST_ASSERT_EQUAL_UINT32(1, fr.size(), line, "one frame");
    UNITY_TEST_ASSERT_EQUAL_HEX8(MC5_OP_ERROR, fr[0].op(), line, "ERROR");
    UNITY_TEST_ASSERT_EQUAL_HEX8(op, erOp(fr[0]), line, "operation");
    UNITY_TEST_ASSERT_EQUAL_UINT32(ref, erRef(fr[0]), line, "reference");
    UNITY_TEST_ASSERT_EQUAL_UINT8(reason, erReason(fr[0]), line, "reason");
    UNITY_TEST_ASSERT_EQUAL_UINT8(fr[0].f[1], fr[0].f.size(), line, "length");
}
#define expectError(fr, op, ref, reason) expectErrorAt(__LINE__, (fr), (op), (ref), (reason))

void expectSilenceAt(int line, const std::vector<NF> &fr) { UNITY_TEST_ASSERT_EQUAL_UINT32(0, fr.size(), line, "silence"); }
#define expectSilence(fr) expectSilenceAt(__LINE__, (fr))

std::string toStr(const std::vector<std::string> &v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); i++)
        s += v[i] + "\n";
    return s;
}

bool finalOf(World &w, int node, uint16_t xid)
{
    return w.app[node].tx.count(xid) && w.app[node].tx[xid].finalSeen;
}
bool rxFinalOf(World &w, int node, uint16_t xid)
{
    return w.app[node].rx.count(xid) && w.app[node].rx[xid].finalSeen;
}
unsigned violations(World &w)
{
    unsigned v = 0;
    for (size_t i = 0; i < w.ctx.size(); i++)
        v += w.ctx[i].violations;
    return v;
}
void allChecksOk(World &w)
{
    for (size_t i = 0; i < w.ctx.size(); i++)
        TEST_ASSERT_EQUAL_INT(0, check(w.ctx[i]));
    TEST_ASSERT_EQUAL_UINT32(0, violations(w));
}
} // namespace

// ---- whole transfers --------------------------------------------------------------------------------------------------------------

void test_sizes_report()
{
    printf("# sizeof(State) = %u bytes (RAM of the module), Mc5XferTx %u, Mc5XferRx %u, Mc5Seen %u\n", (unsigned)mc5AppTestSize(),
           (unsigned)sizeof(Mc5XferTx), (unsigned)sizeof(Mc5XferRx), (unsigned)sizeof(Mc5Seen));
    TEST_ASSERT_TRUE(mc5AppTestSize() < 7168);   // was 6144 before stepMachine() kept a copy of a machine
}

void test_image_over_one_relay()
{
    World w({"DK5AA-1", "DK5RR-2", "DK5BB-3"}, {true, false, true});
    w.net.link(0, 1);
    w.net.link(1, 2);
    w.query();
    sim::Rng rng;
    rng.seed(11);
    const Bytes data = randomData(rng, 25000);
    w.app[0].start(1, MC5_K_IMAGE, MC5_FMT_JPEG, data, "dk5bb-3", "pic.jpg");
    const bool done = w.net.run(1500000, [&] { return finalOf(w, 0, 1) && rxFinalOf(w, 2, 1); });
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[1].finalState);
    TEST_ASSERT_EQUAL_UINT8(0, w.app[0].tx[1].finalReason);
    TEST_ASSERT_EQUAL_UINT8(139, w.app[0].tx[1].total);
    TEST_ASSERT_EQUAL_UINT8(139, w.app[0].tx[1].done);
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[2].rx[1].finalState);
    TEST_ASSERT_TRUE(w.app[2].rx[1].data == data);   // byte for byte
    TEST_ASSERT_EQUAL_STRING("DK5AA-1", w.app[2].rx[1].from.c_str());
    TEST_ASSERT_EQUAL_STRING("pic.jpg", w.app[2].rx[1].name.c_str());
    TEST_ASSERT_EQUAL_UINT32(0, w.app[2].wrongBlock);
    TEST_ASSERT_TRUE(stats(w.ctx[1]).relayed > 100);   // the relay carried the blocks, it has no app and no transfer
    TEST_ASSERT_EQUAL_UINT32(0, stats(w.ctx[1]).relayDropped);
    TEST_ASSERT_EQUAL_UINT32(0, stats(w.ctx[0]).relayDropped + stats(w.ctx[2]).relayDropped);
    allChecksOk(w);
    // both sides are idle again: STATE shows no transfer
    const size_t m0 = w.ctx[0].inbox.size(), m2 = w.ctx[2].inbox.size();
    w.net.phone(0, fQuery());
    w.net.phone(2, fQuery());
    w.net.runFor(100);
    TEST_ASSERT_EQUAL_UINT32(0, stTx(framesOf(w.ctx[0], MC5_OP_STATE, m0).back()));
    TEST_ASSERT_EQUAL_UINT32(0, stRx(framesOf(w.ctx[2], MC5_OP_STATE, m2).back()));
}

// 25,000 bytes over one relay with the real holds of the channel (harness.h Net: targeted 300 ms + 0..10 slots, flooded 500 ms + 0..40
// slots, from every frame heard or sent). Red without the class of the frame (mc5AppTxTargeted: every frame would wait the flooded hold)
// and without mc5TxSent at the end of the send (the answer waits would run while the frame still waits for its hold).
void test_25000_bytes_over_one_relay_with_the_real_hold()
{
    World w({"DK5AA-1", "DK5RR-2", "DK5BB-3"}, {true, false, true});
    w.net.link(0, 1);
    w.net.link(1, 2);
    w.query();
    sim::Rng rng;
    rng.seed(11);
    const Bytes data = randomData(rng, 25000);
    const uint32_t t0 = w.net.now;
    w.app[0].start(1, MC5_K_IMAGE, MC5_FMT_JPEG, data, "dk5bb-3", "pic.jpg");
    const bool done = w.net.run(1500000, [&] { return finalOf(w, 0, 1) && rxFinalOf(w, 2, 1); });
    TEST_ASSERT_TRUE(done);
    unsigned polls = 0, offers = 0, framesA = 0;
    for (size_t i = 0; i < w.net.air.size(); i++)
        if (w.net.air[i].src == 0)
        {
            bool ok;
            const Mc5Frame f = decoded(w.net.air[i].b, ok);
            framesA++;
            offers += ok && f.type == MC5_T_OFFER;
            polls += ok && f.type == MC5_T_STATUS;
        }
    // 685 s with the class of the frame, 770 s when every frame waits the flooded hold (the seed is fixed; the bound sits between)
    TEST_ASSERT_TRUE_MESSAGE(w.net.now - t0 < 730000u, "25,000 bytes over one relay take longer than with the hold of the class");
    TEST_ASSERT_TRUE(framesA >= 139 && offers + polls <= 6);   // 139 blocks, and hardly any offer or poll sent in vain
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[1].finalState);
    TEST_ASSERT_TRUE(w.app[2].rx[1].data == data);
    allChecksOk(w);
}

void test_direct_voice_and_file()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    sim::Rng rng;
    rng.seed(12);
    const Bytes voice = randomData(rng, 9000), file = randomData(rng, 181);
    w.app[0].start(7, MC5_K_VOICE, MC5_FMT_CODEC2_1200, voice, "DK5BB-3", "");
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 0, 7) && rxFinalOf(w, 1, 7); }));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[7].finalState);
    TEST_ASSERT_TRUE(w.app[1].rx[7].data == voice);
    TEST_ASSERT_EQUAL_UINT8(MC5_K_VOICE, w.app[1].rx[7].kind);
    TEST_ASSERT_EQUAL_UINT8(MC5_FMT_CODEC2_1200, w.app[1].rx[7].format);
    // the other way round, a file of two blocks (the last one one byte long), number 7 again: used within 10 minutes only on the sender
    w.app[1].start(8, MC5_K_FILE, MC5_FMT_OTHER, file, "DK5AA-1", "a b.txt");
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 1, 8) && rxFinalOf(w, 0, 8); }));
    TEST_ASSERT_TRUE(w.app[0].rx[8].data == file);
    TEST_ASSERT_EQUAL_STRING("a b.txt", w.app[0].rx[8].name.c_str());
    allChecksOk(w);
}

void test_phone_out_false_for_a_while()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    sim::Rng rng;
    rng.seed(13);
    const Bytes data = randomData(rng, 4000);
    w.app[0].start(3, MC5_K_IMAGE, MC5_FMT_PNG, data, "DK5BB-3", "x.png");
    unsigned bad = 0;
    uint32_t t = 0;
    const bool done = w.net.run(1500000, [&] {
        t += 10;
        // 8 s without room every 20 s, on one side or the other, then on both
        w.ctx[0].phoneOk = (t % 20000) >= 8000 || (t / 20000) % 3 == 1;
        w.ctx[1].phoneOk = (t % 20000) >= 8000 || (t / 20000) % 3 == 0;
        bad += check(w.ctx[0]) != 0 || check(w.ctx[1]) != 0;
        return finalOf(w, 0, 3) && rxFinalOf(w, 1, 3);
    });
    TEST_ASSERT_TRUE(done);
    TEST_ASSERT_EQUAL_UINT32(0, bad);
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[3].finalState);
    TEST_ASSERT_TRUE(w.app[1].rx[3].data == data);
    allChecksOk(w);
    // no frame was lost: every block the app stored came as RX_DATA, and the app saw exactly one final state
    TEST_ASSERT_EQUAL_UINT32(0, w.app[1].wrongBlock);
}

void test_small_phone_buffers_and_answers_wait()
{
    // The phone takes nothing: the answers and events wait in the small buffers, nothing is evicted, nothing overflows.
    Solo s;
    s.c.phoneOk = false;
    for (int i = 0; i < 6; i++)
        phoneIn(s.c, fText((uint16_t)(10 + i), 0, "DK5ZZ-1", false, "hi"), s.now);   // answers: SENT
    s.advance(100);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
    TEST_ASSERT_EQUAL_UINT32(4, s.c.texts.size());   // two had no room for their answer: not sent, counted
    const size_t before = s.c.inbox.size();
    s.c.phoneOk = true;
    s.advance(20);
    const std::vector<NF> sent = framesOf(s.c, MC5_OP_SENT, before);
    TEST_ASSERT_EQUAL_UINT32(4, sent.size());
    for (size_t i = 0; i < sent.size(); i++)
        TEST_ASSERT_EQUAL_UINT32(10 + i, sent[i].u16(3));   // in order
    TEST_ASSERT_EQUAL_UINT32(0, s.c.violations);
}

// ---- text -----------------------------------------------------------------------------------------------------------------------------

void test_text_with_priority_and_pieces()
{
    Solo s;
    std::vector<NF> r = s.sendFrame(fText(5, 1, "dk5ee-12", false, "Hallo"));
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    TEST_ASSERT_EQUAL_UINT8(1, s.c.texts[0].prio);
    TEST_ASSERT_EQUAL_STRING("DK5EE-12", s.c.texts[0].dest.c_str());   // upper case
    TEST_ASSERT_EQUAL_STRING("Hallo", s.c.texts[0].text.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());
    TEST_ASSERT_EQUAL_UINT32(5, r[0].u16(3));
    TEST_ASSERT_EQUAL_UINT8(0, r[0].u8(5));
    TEST_ASSERT_EQUAL_UINT32(1000, r[0].u32(7));   // the id of part 1 comes from the node

    // priority 2, group, three pieces with the same reference, cut inside a character
    TEST_ASSERT_EQUAL_UINT32(0, s.sendFrame(fText(6, 2, "20", true, "ab\xC3")).size());
    TEST_ASSERT_EQUAL_UINT32(0, s.sendFrame(fText(6, 2, "20", true, "\xA4 cd", 1)).size());
    r = s.sendFrame(fText(6, 2, "20", false, "ef", 2));
    TEST_ASSERT_EQUAL_UINT32(2, s.c.texts.size());
    TEST_ASSERT_EQUAL_UINT8(2, s.c.texts[1].prio);
    TEST_ASSERT_EQUAL_STRING("20", s.c.texts[1].dest.c_str());
    TEST_ASSERT_EQUAL_STRING("ab\xC3\xA4 cdef", s.c.texts[1].text.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());

    // a new reference drops the unfinished text; the dropped one gets no answer
    s.sendFrame(fText(7, 0, "*", true, "lost"));
    r = s.sendFrame(fText(8, 0, "*", false, "kept"));
    TEST_ASSERT_EQUAL_UINT32(3, s.c.texts.size());
    TEST_ASSERT_EQUAL_STRING("kept", s.c.texts[2].text.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_UINT32(8, r[0].u16(3));
    // the same reference can be used again after the last piece
    r = s.sendFrame(fText(8, 0, "*", false, "again"));
    TEST_ASSERT_EQUAL_UINT32(4, s.c.texts.size());
    TEST_ASSERT_EQUAL_STRING("again", s.c.texts[3].text.c_str());

    // the longest text fits, one byte more does not
    std::string big(MC5_APP_TEXT_MAX, 'x');
    for (int i = 0; i < 7; i++)
        s.sendFrame(fText(9, 0, "*", true, big.substr(0, 100), (uint8_t)i));
    r = s.sendFrame(fText(9, 0, "*", false, "", 7));
    TEST_ASSERT_EQUAL_UINT32(5, s.c.texts.size());
    TEST_ASSERT_EQUAL_UINT32(700, s.c.texts[4].text.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

// The app got no SENT (link lost, no room) and sends again with the same reference: one message on air, the same answer.
void test_text_sent_again_is_one_message()
{
    Solo s;
    const std::vector<NF> first = s.sendFrame(fText(5, 1, "DK5EE-12", false, "Hallo"));
    TEST_ASSERT_EQUAL_UINT32(1, first.size());
    s.advance(5000);
    s.sendFrame(fText(5, 1, "dk5ee-12", true, "Ha"));   // cut elsewhere, destination in small letters
    std::vector<NF> r = s.sendFrame(fText(5, 1, "dk5ee-12", false, "llo", 1));
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_TRUE(r[0].f == first[0].f);             // the same id and number of parts
    mc5AppPhoneGone();                                  // also after the link was lost
    s.query();
    r = s.sendFrame(fText(5, 1, "DK5EE-12", false, "Hallo"));
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());

    // every difference is a new message: reference, priority, destination, text, time
    s.sendFrame(fText(6, 1, "DK5EE-12", false, "Hallo"));
    s.sendFrame(fText(6, 0, "DK5EE-12", false, "Hallo"));
    s.sendFrame(fText(6, 0, "DK5EE-1", false, "2Hallo"));
    s.sendFrame(fText(6, 0, "DK5EE-1", false, "2Hallo!"));
    TEST_ASSERT_EQUAL_UINT32(5, s.c.texts.size());
    // not only the last one: three other texts went out in between
    s.sendFrame(fText(6, 1, "DK5EE-12", false, "Hallo"));
    TEST_ASSERT_EQUAL_UINT32(5, s.c.texts.size());
    s.advance(MC5_APP_RESEND_MS + 100);
    s.sendFrame(fText(6, 0, "DK5EE-1", false, "2Hallo!"));
    TEST_ASSERT_EQUAL_UINT32(6, s.c.texts.size());
}

// A text with a hole, a piece twice or the rest of a broken attempt in front must never go out.
void test_text_with_a_missing_piece_is_refused()
{
    Solo s;
    expectSilence(s.sendFrame(fText(5, 2, "20", true, "Alle ")));
    expectError(s.sendFrame(fText(5, 2, "20", true, "raus", 2)), MC5_OP_SEND_TEXT, 5, MC5_LR_BAD_FRAME);    // piece 1 lost ("nicht ")
    expectSilence(s.sendFrame(fText(5, 2, "20", false, "!", 3)));                                             // one answer for the whole text
    expectSilence(s.sendFrame(fText(6, 0, "20", true, "a")));
    expectSilence(s.sendFrame(fText(6, 0, "20", true, "b", 1)));
    expectError(s.sendFrame(fText(6, 0, "20", true, "b", 1)), MC5_OP_SEND_TEXT, 6, MC5_LR_BAD_FRAME);         // twice
    expectError(s.sendFrame(fText(7, 0, "20", false, "end", 1)), MC5_OP_SEND_TEXT, 7, MC5_LR_BAD_FRAME);      // the first one lost
    TEST_ASSERT_EQUAL_UINT32(0, s.c.texts.size());

    // broken off and started again with the same reference: the whole text, once
    expectSilence(s.sendFrame(fText(8, 0, "20", true, "eins ")));
    expectSilence(s.sendFrame(fText(8, 0, "20", true, "eins ")));
    const std::vector<NF> r = s.sendFrame(fText(8, 0, "20", false, "zwei", 1));
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    TEST_ASSERT_EQUAL_STRING("eins zwei", s.c.texts[0].text.c_str());
}

void test_text_errors_exactly_once()
{
    Solo s;
    // too long: ERROR 3 at the piece that overflows, the rest of that text is swallowed, no second answer
    for (int i = 0; i < 7; i++)
        TEST_ASSERT_EQUAL_UINT32(0, s.sendFrame(fText(1, 0, "*", true, std::string(100, 'x'), (uint8_t)i)).size());
    expectError(s.sendFrame(fText(1, 0, "*", true, "y", 7)), MC5_OP_SEND_TEXT, 1, MC5_R_TOO_BIG);
    expectSilence(s.sendFrame(fText(1, 0, "*", true, "more", 8)));
    expectSilence(s.sendFrame(fText(1, 0, "*", false, "last", 9)));
    TEST_ASSERT_EQUAL_UINT32(0, s.c.texts.size());
    // the reference is free again
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, s.sendFrame(fText(1, 0, "*", false, "ok"))[0].op());

    // bad destinations: ERROR 10
    const char *bad[] = {"DK5EN--1", "0", "1234567", "131072", "a b", "TOOLONGCALL1", "-1", "DK5EN-100", ""};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
    {
        const std::vector<NF> r = s.sendFrame(fText((uint16_t)(20 + i), 0, bad[i], false, "t"));
        if (!bad[i][0])
            expectError(r, MC5_OP_SEND_TEXT, 20 + (unsigned)i, MC5_LR_BAD_FRAME);   // length 0: refused by the parser
        else
            expectError(r, MC5_OP_SEND_TEXT, 20 + (unsigned)i, MC5_LR_BAD_FRAME);
    }
    const char *good[] = {"*", "1", "131071", "9999", "DK5EN", "dk5en-1", "DK5EN-0", "A1B2C3D4E-99"};
    for (size_t i = 0; i < sizeof good / sizeof *good; i++)
    {
        const std::vector<NF> r = s.sendFrame(fText((uint16_t)(40 + i), 0, good[i], false, "t"));
        TEST_ASSERT_EQUAL_UINT32(1, r.size());
        TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());
    }
    // empty text
    expectError(s.sendFrame(fText(60, 0, "*", false, "")), MC5_OP_SEND_TEXT, 60, MC5_LR_BAD_FRAME);
    // priority above 2: parse error, ERROR 10 with the reference
    {
        Bytes f = fText(61, 0, "*", false, "t");
        f[5] = 3;
        expectError(s.sendFrame(f), MC5_OP_SEND_TEXT, 61, MC5_LR_BAD_FRAME);
    }
    // later piece with another priority or destination: ERROR 10 once, the rest is swallowed
    s.sendFrame(fText(62, 1, "20", true, "a"));
    expectError(s.sendFrame(fText(62, 1, "21", true, "b", 1)), MC5_OP_SEND_TEXT, 62, MC5_LR_BAD_FRAME);
    expectSilence(s.sendFrame(fText(62, 1, "20", false, "c", 2)));
    s.sendFrame(fText(63, 1, "20", true, "a"));
    expectError(s.sendFrame(fText(63, 0, "20", false, "b", 1)), MC5_OP_SEND_TEXT, 63, MC5_LR_BAD_FRAME);
    // the node cannot send the text: its error becomes ERROR, never SENT
    const size_t n = s.c.texts.size();
    s.c.sendRc = MC5_E_LENGTH;
    expectError(s.sendFrame(fText(64, 0, "*", false, "t")), MC5_OP_SEND_TEXT, 64, MC5_R_TOO_BIG);
    s.c.sendRc = MC5_E_RANGE;
    expectError(s.sendFrame(fText(65, 0, "*", false, "t")), MC5_OP_SEND_TEXT, 65, MC5_LR_BAD_FRAME);
    s.c.sendRc = 1;
    expectError(s.sendFrame(fText(66, 0, "*", false, "t")), MC5_OP_SEND_TEXT, 66, MC5_R_BUSY);
    s.c.sendRc = 0;
    TEST_ASSERT_EQUAL_UINT32(n, s.c.texts.size());
}

void test_text_priority_only_while_listening_to_5()
{
    Solo s;
    s.c.l5 = false;
    expectError(s.sendFrame(fText(1, 1, "*", false, "t")), MC5_OP_SEND_TEXT, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fText(2, 2, "*", false, "t")), MC5_OP_SEND_TEXT, 2, MC5_R_NOT_LISTENING);
    // priority 0 is an ordinary text and works in MeshCom 4 mode
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, s.sendFrame(fText(3, 0, "*", false, "t"))[0].op());
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    // the mode changes between the pieces: the last piece is refused, once
    s.c.l5 = true;
    s.sendFrame(fText(4, 1, "*", true, "a"));
    s.c.l5 = false;
    expectError(s.sendFrame(fText(4, 1, "*", false, "b")), MC5_OP_SEND_TEXT, 4, MC5_R_NOT_LISTENING);
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
}

// ---- every ERROR reason ----------------------------------------------------------------------------------------------------------------

void test_every_error_reason()
{
    Solo s;
    sim::Rng rng;
    rng.seed(21);
    // 9: not listening for MeshCom 5, every operation that needs it
    s.c.l5 = false;
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fTxData(1, 0, Bytes(10, 0))), MC5_OP_TX_DATA, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fCancel(1, 0)), MC5_OP_CANCEL, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fRxAck(1, 0)), MC5_OP_RX_ACK, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fRxDone(1, 0)), MC5_OP_RX_DONE, 1, MC5_R_NOT_LISTENING);
    uint8_t map[32] = {0};
    expectError(s.sendFrame(fRxHave(1, map)), MC5_OP_RX_HAVE, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fProof(2, proofBody())), MC5_OP_PROOF_TX, 2, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fKey(3, keyBody())), MC5_OP_KEY_TX, 3, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fText(4, 1, "*", false, "t")), MC5_OP_SEND_TEXT, 4, MC5_R_NOT_LISTENING);
    TEST_ASSERT_FALSE(pending(s.c));
    s.c.l5 = true;

    // 9 as well for a link that cannot carry 244 bytes (features 1 to 4 are 0 then), but not for what needs no big frame
    s.c.phoneMax = 100;
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fProof(2, proofBody())), MC5_OP_PROOF_TX, 2, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fKey(3, keyBody())), MC5_OP_KEY_TX, 3, MC5_R_NOT_LISTENING);
    expectError(s.sendFrame(fCancel(1, 1)), MC5_OP_CANCEL, 1, MC5_LR_UNKNOWN_XID);
    s.c.phoneMax = 244;

    // 3: too big
    expectError(s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, MC5_IMAGE_MAX + 1, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_R_TOO_BIG);
    expectError(s.sendFrame(fTxStart(1, MC5_K_VOICE, 16, MC5_VOICE_MAX + 1, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_R_TOO_BIG);
    expectError(s.sendFrame(fTxStart(1, MC5_K_FILE, 0, MC5_FILE_MAX + 1, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_R_TOO_BIG);
    TEST_ASSERT_FALSE(pending(s.c));

    // 10: bad frame
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "9999", "")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);       // a group
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "*", "")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);          // everybody
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "dk5aa-1", "")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);    // the own call
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "DK5BB--3", "")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "DK5BB-3", "a/b")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);  // name
    expectError(s.sendFrame(fTxStart(1, 1, 1, 100, kDigest, "DK5BB-3", std::string("a\0b", 3))), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);
    expectError(s.sendFrame(fTxStart(1, 4, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);    // kind 4: parser
    expectError(s.sendFrame(fTxStart(0, 1, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 0, MC5_LR_BAD_FRAME);    // number 0: parser
    {
        Bytes f = fTxStart(1, 1, 1, 100, kDigest, "DK5BB-3", "");
        f.resize(f.size() - 6);   // cut inside the fields, length byte kept: the frame is shorter than it says
        expectSilence(s.sendFrame(f));   // no valid length: nothing to answer to
        f[0] = (uint8_t)f.size();
        expectError(s.sendFrame(f), MC5_OP_TX_START, 1, MC5_LR_BAD_FRAME);   // length right, fields cut
    }
    expectError(s.sendFrame(fProof(5, Bytes(10, 1))), MC5_OP_PROOF_TX, 5, MC5_LR_BAD_FRAME);
    {
        Bytes p = proofBody();
        p[4 + 4 + 1 + 2] |= 0x04;   // bit 10 of the id: the codec refuses it
        expectError(s.sendFrame(fProof(6, p)), MC5_OP_PROOF_TX, 6, MC5_LR_BAD_FRAME);
        p = proofBody();
        p.push_back(0);   // a byte too many
        expectError(s.sendFrame(fProof(7, p)), MC5_OP_PROOF_TX, 7, MC5_LR_BAD_FRAME);
    }
    expectError(s.sendFrame(fKey(8, Bytes(50, 0))), MC5_OP_KEY_TX, 8, MC5_LR_BAD_FRAME);
    expectError(s.sendFrame(fKey(9, Bytes())), MC5_OP_KEY_TX, 9, MC5_LR_BAD_FRAME);   // empty body: parser
    TEST_ASSERT_FALSE(pending(s.c));   // nothing of this went on air

    // 11: unknown transfer number
    expectError(s.sendFrame(fTxData(77, 0, Bytes(10, 0))), MC5_OP_TX_DATA, 77, MC5_LR_UNKNOWN_XID);
    expectError(s.sendFrame(fCancel(77, 0)), MC5_OP_CANCEL, 77, MC5_LR_UNKNOWN_XID);
    expectError(s.sendFrame(fCancel(77, 1)), MC5_OP_CANCEL, 77, MC5_LR_UNKNOWN_XID);
    expectError(s.sendFrame(fRxAck(77, 3)), MC5_OP_RX_ACK, 77, MC5_LR_UNKNOWN_XID);
    expectError(s.sendFrame(fRxDone(77, 0)), MC5_OP_RX_DONE, 77, MC5_LR_UNKNOWN_XID);
    expectError(s.sendFrame(fRxHave(77, map)), MC5_OP_RX_HAVE, 77, MC5_LR_UNKNOWN_XID);

    // 2 and the number in use: a running transfer
    expectSilence(s.sendFrame(fTxStart(5, MC5_K_IMAGE, 1, 100, kDigest, "DK5BB-3", "")));
    expectError(s.sendFrame(fTxStart(6, MC5_K_IMAGE, 1, 100, kDigest, "DK5CC-3", "")), MC5_OP_TX_START, 6, MC5_R_BUSY);
    expectError(s.sendFrame(fTxStart(5, MC5_K_IMAGE, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 5, MC5_R_BUSY);
    // not asked for yet: TX_DATA for the running transfer is refused, with 10
    expectError(s.sendFrame(fTxData(5, 0, Bytes(100, 0))), MC5_OP_TX_DATA, 5, MC5_LR_BAD_FRAME);
    // cancel ends it; the number is used for 10 minutes: ERROR 10, then free
    s.sendFrame(fCancel(5, 0));
    s.advance(20000);
    // the radio has the offer and the cancel; the machine ends by itself once they are sent
    for (int i = 0; i < 4 && pending(s.c); i++)
    {
        take(s.c);
        ended(s.c, true, s.now);
        s.advance(30000);
    }
    s.advance(60000);
    expectError(s.sendFrame(fTxStart(5, MC5_K_IMAGE, 1, 100, kDigest, "DK5BB-3", "")), MC5_OP_TX_START, 5, MC5_LR_BAD_FRAME);
    s.advance(MC5_KEEP_MS);   // 10 minutes
    expectSilence(s.sendFrame(fTxStart(5, MC5_K_IMAGE, 1, 100, kDigest, "DK5BB-3", "")));

    // 12: too often
    for (uint16_t i = 0; i < MC5_KEYS_PER_HOUR; i++)
        expectSilence(s.sendFrame(fKey(28 + i, keyBody())));
    expectError(s.sendFrame(fKey(31, keyBody())), MC5_OP_KEY_TX, 31, MC5_LR_TOO_OFTEN);

    // unknown operations and frames that are not for this module: ignored, nothing back
    expectSilence(s.sendFrame(appFrame(0x7E, Bytes(4, 1))));
    expectSilence(s.sendFrame(appFrame(MC5_OP_STATE, Bytes(30, 1))));   // an operation of the node, sent by the app
    {
        Bytes f = fQuery();
        f[1] = 0x40;
        expectSilence(s.sendFrame(f));
        f = fQuery();
        f[0] = 20;   // longer than the frame
        expectSilence(s.sendFrame(f));
        f = Bytes(2, 0);
        expectSilence(s.sendFrame(f));
    }
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
    TEST_ASSERT_EQUAL_UINT32(0, s.c.violations);
}

// ---- the app is not there, or asks late ------------------------------------------------------------------------------------------------

void test_app_without_query()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.net.phone(0, fQuery());   // only the sender's app has asked
    w.net.runFor(50);
    sim::Rng rng;
    rng.seed(31);
    w.app[0].start(1, MC5_K_IMAGE, 1, randomData(rng, 700), "DK5BB-3", "n");
    // the app of B does things, but never QUERY: nothing is done, nothing comes back
    w.ctx[1].session = true;   // (the harness rule "frames only after QUERY" is not meant for this test: nothing may come at all)
    phoneIn(w.ctx[1], fText(1, 0, "*", false, "t"), w.net.now);
    phoneIn(w.ctx[1], fProof(2, proofBody()), w.net.now);
    phoneIn(w.ctx[1], fKey(3, keyBody()), w.net.now);
    phoneIn(w.ctx[1], fTxStart(4, 1, 1, 100, kDigest, "DK5AA-1", ""), w.net.now);
    phoneIn(w.ctx[1], fCancel(1, 0), w.net.now);
    phoneIn(w.ctx[1], appFrame(0x7E, Bytes(2, 1)), w.net.now);
    w.ctx[1].session = false;
    TEST_ASSERT_TRUE(w.net.run(600000, [&] { return finalOf(w, 0, 1); }));
    TEST_ASSERT_EQUAL_UINT32(0, w.ctx[1].inbox.size());     // not one frame to an app that did not ask
    TEST_ASSERT_EQUAL_UINT32(0, w.ctx[1].texts.size());
    TEST_ASSERT_TRUE(w.ctx[1].airOut >= 1 && w.ctx[1].airOut <= 4);   // only the refusal went on air
    TEST_ASSERT_EQUAL_UINT8(MC5_X_REFUSED, w.app[0].tx[1].finalState);        // the offer is refused: no app at the receiver
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NO_APP, w.app[0].tx[1].finalReason);
    TEST_ASSERT_TRUE(w.app[0].tx[1].total > 0);
    for (size_t i = 0; i < w.net.air.size(); i++)   // no proof, no key, no offer of the app of B went on air
    {
        bool ok;
        const Mc5Frame f = decoded(w.net.air[i].b, ok);
        TEST_ASSERT_TRUE(ok);
        if (w.net.air[i].src == 1)
            TEST_ASSERT_EQUAL_UINT8(MC5_T_STATUS, f.type);
    }
    // now it asks: the same operations work
    w.net.phone(1, fQuery());
    w.net.runFor(50);
    TEST_ASSERT_EQUAL_UINT32(1, framesOf(w.ctx[1], MC5_OP_STATE).size());
    w.net.phone(1, fText(1, 0, "*", false, "t"));
    w.net.runFor(50);
    TEST_ASSERT_EQUAL_UINT32(1, w.ctx[1].texts.size());
    allChecksOk(w);
}

void test_small_mtu()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.ctx[1].phoneMax = 100;
    w.query();
    const NF st = framesOf(w.ctx[1], MC5_OP_STATE).back();
    TEST_ASSERT_EQUAL_UINT8(5, stListen(st));
    TEST_ASSERT_EQUAL_UINT32(MC5_FEAT_PRIO, stFeatures(st));   // bits 1 to 4 are 0
    sim::Rng rng;
    rng.seed(41);
    w.app[0].start(1, MC5_K_IMAGE, 1, randomData(rng, 500), "DK5BB-3", "");
    TEST_ASSERT_TRUE(w.net.run(600000, [&] { return finalOf(w, 0, 1); }));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_REFUSED, w.app[0].tx[1].finalState);
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NO_APP, w.app[0].tx[1].finalReason);
    // a proof from the radio does not go to an app that cannot take it
    w.net.phone(0, fProof(1, proofBody()));
    w.net.runFor(20000);
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[1], MC5_OP_PROOF_RX).size());
    TEST_ASSERT_TRUE(framesOf(w.ctx[0], MC5_OP_ERROR).empty());
    // the link gets wider and the app asks again
    w.ctx[1].phoneMax = 244;
    w.net.phone(1, fQuery());
    w.net.runFor(50);
    TEST_ASSERT_EQUAL_UINT32(0x1F, stFeatures(framesOf(w.ctx[1], MC5_OP_STATE).back()));
    allChecksOk(w);
}

void test_state_in_both_modes()
{
    Solo s("DK5AA-12", false);
    std::vector<NF> r = s.sendFrame(fQuery());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_STATE, r[0].op());
    TEST_ASSERT_EQUAL_UINT8(5, stListen(r[0]));
    TEST_ASSERT_EQUAL_UINT32(0x1F, stFeatures(r[0]));
    TEST_ASSERT_EQUAL_UINT8(MC5_LINK_API, r[0].u8(3));
    TEST_ASSERT_EQUAL_UINT8(MC5_BLOCK_MAX, r[0].u8(9));
    TEST_ASSERT_EQUAL_UINT32(MC5_APP_TEXT_MAX, r[0].u16(10));
    TEST_ASSERT_EQUAL_UINT32(MC5_IMAGE_MAX, r[0].u32(12));
    TEST_ASSERT_EQUAL_UINT32(MC5_VOICE_MAX, r[0].u32(16));
    TEST_ASSERT_EQUAL_UINT32(MC5_FILE_MAX, r[0].u32(20));
    TEST_ASSERT_EQUAL_UINT8(8, r[0].u8(28));
    TEST_ASSERT_EQUAL_STRING("DK5AA-12", std::string((const char *)&r[0].f[29], 8).c_str());
    s.c.l5 = false;   // QUERY is answered in MeshCom 4 mode too
    r = s.sendFrame(fQuery());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_UINT8(4, stListen(r[0]));
    TEST_ASSERT_EQUAL_UINT32(0, stFeatures(r[0]));
    s.c.l5 = true;
    s.c.phoneMax = 243;
    r = s.sendFrame(fQuery());
    TEST_ASSERT_EQUAL_UINT32(MC5_FEAT_PRIO, stFeatures(r[0]));
    s.c.phoneMax = 244;
    r = s.sendFrame(fQuery());
    TEST_ASSERT_EQUAL_UINT32(0x1F, stFeatures(r[0]));
    // the mode changes: STATE comes without being asked, and only once
    s.c.l5 = false;
    listenChanged(s.c);
    s.advance(20);
    TEST_ASSERT_EQUAL_UINT32(4, stListen(s.c.inbox.back()));
    const size_t n = s.c.inbox.size();
    s.c.l5 = true;
    listenChanged(s.c);
    s.advance(20);
    TEST_ASSERT_EQUAL_UINT32(n + 1, s.c.inbox.size());
    TEST_ASSERT_EQUAL_UINT32(5, stListen(s.c.inbox.back()));
    // before QUERY, a mode change tells nobody
    Solo t("DK5AA-1", false);
    t.c.l5 = false;
    listenChanged(t.c);
    t.advance(50);
    TEST_ASSERT_EQUAL_UINT32(0, t.c.inbox.size());
}

void test_phone_max_zero_ends_the_session()
{
    Solo s;
    s.c.phoneMax = 0;   // the link says nobody is logged in, and nobody called mc5AppPhoneGone()
    s.advance(20);
    s.c.phoneMax = 244;
    s.c.session = false;   // (the harness: this is a new login, QUERY has not come yet)
    const size_t n = s.c.inbox.size();
    s.c.l5 = false;
    listenChanged(s.c);   // would tell the app, if it were still asked
    s.advance(20);
    TEST_ASSERT_EQUAL_UINT32(n, s.c.inbox.size());
    TEST_ASSERT_EQUAL_UINT32(0, s.c.violations);
    s.query();
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_STATE, s.c.inbox.back().op());
}

// ---- switching the mode in the middle, the app going away ------------------------------------------------------------------------------

void test_listen_to_4_in_the_middle()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    sim::Rng rng;
    rng.seed(51);
    const Bytes data = randomData(rng, 20000);
    w.app[0].start(1, MC5_K_FILE, 0, data, "DK5BB-3", "f.bin");
    TEST_ASSERT_TRUE(w.net.run(600000, [&] { return w.app[1].rx.count(1) && w.app[1].rx[1].stored >= 3; }));
    TEST_ASSERT_FALSE(finalOf(w, 0, 1));
    const size_t a0 = w.ctx[0].inbox.size(), b0 = w.ctx[1].inbox.size();
    const unsigned air0 = w.ctx[0].airOut;
    // the sender's node leaves MeshCom 5
    w.ctx[0].l5 = false;
    listenChanged(w.ctx[0]);
    w.net.runFor(100);
    TEST_ASSERT_FALSE(pending(w.ctx[0]));
    const std::vector<NF> txs = framesOf(w.ctx[0], MC5_OP_TX_STATE, a0);
    TEST_ASSERT_EQUAL_UINT32(1, txs.size());
    TEST_ASSERT_EQUAL_UINT32(1, xsXid(txs[0]));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_FAILED, xsState(txs[0]));
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NOT_LISTENING, xsReason(txs[0]));
    const std::vector<NF> sts = framesOf(w.ctx[0], MC5_OP_STATE, a0);
    TEST_ASSERT_EQUAL_UINT32(1, sts.size());
    TEST_ASSERT_EQUAL_UINT8(4, stListen(sts[0]));
    TEST_ASSERT_EQUAL_UINT32(0, stFeatures(sts[0]));
    TEST_ASSERT_EQUAL_UINT32(0, stTx(sts[0]));
    TEST_ASSERT_EQUAL_UINT32(a0 + 2, w.ctx[0].inbox.size());   // TX_STATE, then STATE, nothing else
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_TX_STATE, w.ctx[0].inbox[a0].op());
    // and it stays silent on air, also when the radio still hands frames over
    const Bytes junk = mkFrame(MC5_T_STATUS, "DK5BB-3", 77, false, 3, std::vector<uint16_t>(), Bytes());   // not even a body: dropped
    radioIn(w.ctx[0], junk);
    w.net.runFor(5000);
    TEST_ASSERT_EQUAL_UINT32(air0, w.ctx[0].airOut);
    // MeshCom 5 operations are refused now
    w.net.phone(0, fTxStart(2, 1, 1, 100, kDigest, "DK5BB-3", ""));
    w.net.runFor(20);
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NOT_LISTENING, erReason(framesOf(w.ctx[0], MC5_OP_ERROR, a0).back()));
    // the receiving node leaves it too: incoming transfer ends with reason 9
    w.ctx[1].l5 = false;
    listenChanged(w.ctx[1]);
    w.net.runFor(100);
    const std::vector<NF> rxs = framesOf(w.ctx[1], MC5_OP_RX_STATE, b0);
    TEST_ASSERT_EQUAL_UINT32(1, rxs.size());
    TEST_ASSERT_EQUAL_UINT8(MC5_X_FAILED, xsState(rxs[0]));
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NOT_LISTENING, xsReason(rxs[0]));
    TEST_ASSERT_TRUE(xsDone(rxs[0]) >= 3);
    TEST_ASSERT_EQUAL_UINT32(0, stRx(framesOf(w.ctx[1], MC5_OP_STATE, b0).back()));
    TEST_ASSERT_FALSE(pending(w.ctx[1]));
    allChecksOk(w);
    // both come back; a new transfer works end to end
    w.ctx[0].l5 = w.ctx[1].l5 = true;
    listenChanged(w.ctx[0]);
    listenChanged(w.ctx[1]);
    w.net.runFor(100);
    TEST_ASSERT_EQUAL_UINT8(5, stListen(framesOf(w.ctx[0], MC5_OP_STATE).back()));
    TEST_ASSERT_EQUAL_UINT32(0x1F, stFeatures(framesOf(w.ctx[1], MC5_OP_STATE).back()));
    const Bytes small = randomData(rng, 1000);
    w.app[0].start(3, MC5_K_IMAGE, 1, small, "DK5BB-3", "");
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 0, 3) && rxFinalOf(w, 1, 3); }));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[3].finalState);
    TEST_ASSERT_TRUE(w.app[1].rx[3].data == small);
    allChecksOk(w);
}

// The queue to the app is full (the link takes nothing): the machines still step. Their frames for the radio and their timeouts go on; only
// what needs the queue waits, and it is not lost. Before, a full queue stopped both machines, also the offers on air.
void test_full_app_queue_does_not_stop_the_machines()
{
    Solo s;
    s.c.phoneOk = false;
    const size_t in0 = s.c.inbox.size();
    s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));     // TX_STATE "accepted" waits for a place
    // three proofs of others for the app: all places of the queue are taken
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 11, false, 3, std::vector<uint16_t>(), proofBody(0x101, 1)));
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-2", 12, false, 3, std::vector<uint16_t>(), proofBody(0x102, 1)));
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-3", 13, false, 3, std::vector<uint16_t>(), proofBody(0x103, 1)));
    unsigned offers = 0;
    for (int i = 0; i < 30000; i++)             // 10 minutes
    {
        s.advance(20);
        while (pending(s.c))
        {
            bool ok;
            const Mc5Frame f = decoded(take(s.c), ok);
            ended(s.c, true, s.now);
            if (ok && f.type == MC5_T_OFFER)
                offers++;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(in0, s.c.inbox.size());   // the link took nothing
    TEST_ASSERT_TRUE_MESSAGE(offers >= 2, "the machine offers again although the queue to the app is full");
    // the link takes frames again: all of it arrives, the state frame of the transfer too
    s.c.phoneOk = true;
    s.advance(200);
    TEST_ASSERT_TRUE(framesOf(s.c, MC5_OP_TX_STATE).size() >= 1);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_app_gone_incoming_stays_outgoing_times_out()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    sim::Rng rng;
    rng.seed(61);
    const Bytes data = randomData(rng, 6000);
    w.app[0].start(1, MC5_K_IMAGE, 1, data, "DK5BB-3", "");
    TEST_ASSERT_TRUE(w.net.run(600000, [&] { return w.app[1].rx.count(1) && w.app[1].rx[1].stored >= 4; }));
    // the app of the receiver is gone for a while
    w.app[1].present = false;
    gone(w.ctx[1]);
    const size_t b0 = w.ctx[1].inbox.size();
    w.net.runFor(25000);
    TEST_ASSERT_EQUAL_UINT32(b0, w.ctx[1].inbox.size());   // nothing to a gone app
    TEST_ASSERT_FALSE(rxFinalOf(w, 1, 1));
    // it comes back, asks, and gets the offer again with the transfer number in STATE
    w.app[1].present = true;
    w.net.phone(1, fQuery());
    w.net.runFor(50);
    const NF st = framesOf(w.ctx[1], MC5_OP_STATE, b0).back();
    TEST_ASSERT_EQUAL_UINT32(1, stRx(st));
    TEST_ASSERT_TRUE(framesOf(w.ctx[1], MC5_OP_RX_OFFER, b0).size() >= 1);
    if (getenv("MC5_TRACE"))
    {
        printf("# reconnect at %u ms, B stored %u\n", w.net.now, w.app[1].rx[1].stored);
        w.net.runFor(90000);
        for (size_t i = 0; i < w.ctx[1].inbox.size(); i++)
            printf("# B app got at %u op %02X idx %u\n", w.ctx[1].inboxT[i], w.ctx[1].inbox[i].op(), w.ctx[1].inbox[i].u8(5));
    }
    TEST_ASSERT_TRUE(w.net.run(1200000, [&] { return finalOf(w, 0, 1) && rxFinalOf(w, 1, 1); }));
    if (getenv("MC5_TRACE"))
        w.net.dump();
    TEST_ASSERT_EQUAL_UINT8(MC5_X_DONE, w.app[0].tx[1].finalState);
    TEST_ASSERT_TRUE(w.app[1].rx[1].data == data);
    allChecksOk(w);

    // the sender's app is gone: the transfer goes on while blocks are there and then ends by its own timeout
    World v({"DK5AA-1", "DK5BB-3"}, {true, true});
    v.net.link(0, 1);
    v.query();
    v.app[0].start(2, MC5_K_IMAGE, 1, randomData(rng, 6000), "DK5BB-3", "");
    TEST_ASSERT_TRUE(v.net.run(600000, [&] { return v.app[1].rx.count(2) && v.app[1].rx[2].stored >= 2; }));
    v.app[0].present = false;
    gone(v.ctx[0]);
    const size_t a0 = v.ctx[0].inbox.size();
    v.net.runFor(300000);
    TEST_ASSERT_EQUAL_UINT32(a0, v.ctx[0].inbox.size());
    v.app[0].present = true;
    v.net.phone(0, fQuery());
    v.net.runFor(50);
    TEST_ASSERT_EQUAL_UINT32(0, stTx(framesOf(v.ctx[0], MC5_OP_STATE, a0).back()));   // over by itself
    v.net.phone(0, fTxStart(9, 1, 1, 100, kDigest, "DK5BB-3", ""));
    v.net.runFor(50);
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(v.ctx[0], MC5_OP_ERROR, a0).size());   // a new one can start
    allChecksOk(v);
}

// ---- EMCOM proof and key ---------------------------------------------------------------------------------------------------------------

void test_proof_and_key_on_air_and_to_the_other_app()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    const Bytes proof = proofBody(0x777, 3), key = keyBody();
    w.net.phone(0, fProof(1, proof));
    w.net.phone(0, fKey(2, key));
    w.net.runFor(30000);
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[0], MC5_OP_ERROR).size());
    // on air: flooded, hop 4, the own station as sender, priority 1 for the proof and 0 for the key, ids without bits 10 and 11
    int seen22 = 0, seen23 = 0;
    for (size_t i = 0; i < w.net.air.size(); i++)
    {
        bool ok;
        const Mc5Frame f = decoded(w.net.air[i].b, ok);
        TEST_ASSERT_TRUE(ok);
        if (f.type != MC5_T_PROOF && f.type != MC5_T_KEY)
            continue;
        if (w.net.air[i].src == 1)
        {   // the other node relays it: its hash is added, the hop is lowered
            TEST_ASSERT_EQUAL_UINT8(3, f.hop);
            TEST_ASSERT_EQUAL_UINT8(1, f.relayCount);
            continue;
        }
        TEST_ASSERT_FALSE(f.targeted);
        TEST_ASSERT_EQUAL_UINT8(4, f.hop);
        TEST_ASSERT_EQUAL_UINT8(0, f.relayCount);
        TEST_ASSERT_EQUAL_STRING("DK5AA", f.call);
        TEST_ASSERT_EQUAL_UINT8(1, f.ssid);
        TEST_ASSERT_EQUAL_UINT32(0, f.id & 0xC00);
        const Bytes &want = f.type == MC5_T_PROOF ? proof : key;
        TEST_ASSERT_TRUE(Bytes(f.text, f.text + f.textLen) == want);
        TEST_ASSERT_EQUAL_UINT8(f.type == MC5_T_PROOF ? 1 : 0, f.prio);
        (f.type == MC5_T_PROOF ? seen22 : seen23)++;
    }
    TEST_ASSERT_EQUAL_INT(1, seen22);
    TEST_ASSERT_EQUAL_INT(1, seen23);
    // the app of the other node gets them, with the sender and the bytes as they were
    const std::vector<NF> pr = framesOf(w.ctx[1], MC5_OP_PROOF_RX), kr = framesOf(w.ctx[1], MC5_OP_KEY_RX);
    TEST_ASSERT_EQUAL_UINT32(1, pr.size());
    TEST_ASSERT_EQUAL_UINT32(1, kr.size());
    TEST_ASSERT_EQUAL_UINT8(7, pr[0].u8(3));
    TEST_ASSERT_EQUAL_STRING("DK5AA-1", std::string((const char *)&pr[0].f[4], 7).c_str());
    TEST_ASSERT_TRUE(Bytes(pr[0].f.begin() + 11, pr[0].f.end()) == proof);
    TEST_ASSERT_TRUE(Bytes(kr[0].f.begin() + 11, kr[0].f.end()) == key);
    // the sender does not get its own back
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[0], MC5_OP_PROOF_RX).size());
    // largest proof: 73 + 12 x 10 bytes, a frame of 3 + 1 + 7 + 193 bytes to the app
    w.net.phone(0, fProof(3, proofBody(0x100, 10)));
    w.net.runFor(30000);
    TEST_ASSERT_EQUAL_UINT32(2, framesOf(w.ctx[1], MC5_OP_PROOF_RX).size());
    TEST_ASSERT_EQUAL_UINT32(204, framesOf(w.ctx[1], MC5_OP_PROOF_RX).back().f.size());
    allChecksOk(w);
}

void test_proof_and_key_limits()
{
    Solo s;
    uint32_t t0 = s.now;
    // 10 proofs in 10 minutes, the 11th is refused; the radio queue holds 4, so it is drained in between
    for (int i = 0; i < 10; i++)
    {
        expectSilence(s.sendFrame(fProof((uint16_t)i, proofBody(0x100 + i))));
        while (pending(s.c))
        {
            TEST_ASSERT_TRUE(!take(s.c).empty());
            ended(s.c, true, s.now);
        }
    }
    t0 = s.now;   // all 10 are at most 50 ms old
    expectError(s.sendFrame(fProof(11, proofBody())), MC5_OP_PROOF_TX, 11, MC5_LR_TOO_OFTEN);
    TEST_ASSERT_FALSE(pending(s.c));
    s.advance(MC5_PROOF_PER_10MIN * 0 + 599000 - (s.now - t0));
    expectError(s.sendFrame(fProof(12, proofBody())), MC5_OP_PROOF_TX, 12, MC5_LR_TOO_OFTEN);   // just before
    s.advance(1100);
    expectSilence(s.sendFrame(fProof(13, proofBody())));   // just after: the window has moved
    TEST_ASSERT_TRUE(pending(s.c));

    // key: three per hour. The own key is sent, then replaced: the old one goes out revoked and the new one right behind it
    Solo k;
    expectSilence(k.sendFrame(fKey(1, keyBody())));
    const uint32_t tk = k.now;
    TEST_ASSERT_FALSE(take(k.c).empty());   // it leaves: one that never left does not count (test_old_proof_is_dropped_and_told)
    ended(k.c, true, k.now);
    k.advance(60000);
    expectSilence(k.sendFrame(fKey(2, keyBody(true))));
    expectSilence(k.sendFrame(fKey(3, keyBody())));
    while (pending(k.c))
    {
        TEST_ASSERT_FALSE(take(k.c).empty());
        ended(k.c, true, k.now);
        k.advance(1000);
    }
    expectError(k.sendFrame(fKey(4, keyBody())), MC5_OP_KEY_TX, 4, MC5_LR_TOO_OFTEN);
    k.advance(MC5_KEY_WINDOW_MS - 100 - (k.now - tk));
    expectError(k.sendFrame(fKey(5, keyBody())), MC5_OP_KEY_TX, 5, MC5_LR_TOO_OFTEN);
    k.advance(200);
    expectSilence(k.sendFrame(fKey(6, keyBody())));   // only the first one is an hour old
    expectError(k.sendFrame(fKey(7, keyBody())), MC5_OP_KEY_TX, 7, MC5_LR_TOO_OFTEN);

    // a full radio queue is not a used-up limit: 4 wait, the 5th gets ERROR 12, and after draining all 6 more fit
    Solo q;
    for (int i = 0; i < 4; i++)
        expectSilence(q.sendFrame(fProof((uint16_t)i, proofBody(0x200 + i))));
    expectError(q.sendFrame(fProof(4, proofBody())), MC5_OP_PROOF_TX, 4, MC5_LR_TOO_OFTEN);
    while (pending(q.c))
    {
        take(q.c);
        ended(q.c, true, q.now);
    }
    for (int i = 0; i < 6; i++)
    {
        expectSilence(q.sendFrame(fProof((uint16_t)(5 + i), proofBody(0x300 + i))));
        take(q.c);
        ended(q.c, true, q.now);
    }
    expectError(q.sendFrame(fProof(20, proofBody())), MC5_OP_PROOF_TX, 20, MC5_LR_TOO_OFTEN);   // 4 + 6 = 10 used
    TEST_ASSERT_EQUAL_INT(0, check(q.c));
}

// ---- blocked stations -------------------------------------------------------------------------------------------------------------------------

void test_blocked_sender_gets_nothing_delivered_and_offers_refused()
{
    World w({"DK5AA-1", "DK5RR-2", "DK5BB-3"}, {true, false, true});
    w.net.link(0, 1);
    w.net.link(1, 2);
    w.query();
    w.ctx[2].blocked.insert("DK5AA");   // all SSIDs
    sim::Rng rng;
    rng.seed(71);
    w.app[0].start(1, MC5_K_IMAGE, 1, randomData(rng, 900), "DK5BB-3", "");
    w.net.phone(0, fProof(1, proofBody()));
    TEST_ASSERT_TRUE(w.net.run(600000, [&] { return finalOf(w, 0, 1); }));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_REFUSED, w.app[0].tx[1].finalState);
    TEST_ASSERT_EQUAL_UINT8(MC5_R_BLOCKED, w.app[0].tx[1].finalReason);
    w.net.runFor(30000);
    TEST_ASSERT_EQUAL_UINT32(framesOf(w.ctx[2], MC5_OP_STATE).size(), w.ctx[2].inbox.size());   // only the STATE of the QUERY, nothing else
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[2], MC5_OP_PROOF_RX).size());
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[2], MC5_OP_RX_OFFER).size());
    // it is unblocked: the next proof and a transfer get through
    w.ctx[2].blocked.clear();
    w.net.phone(0, fProof(2, proofBody(0x999)));
    const Bytes data = randomData(rng, 900);
    w.app[0].start(2, MC5_K_IMAGE, 1, data, "DK5BB-3", "");
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 0, 2) && rxFinalOf(w, 2, 2); }));
    TEST_ASSERT_EQUAL_UINT32(1, framesOf(w.ctx[2], MC5_OP_PROOF_RX).size());
    TEST_ASSERT_TRUE(w.app[2].rx[2].data == data);
    allChecksOk(w);
}

void test_relay_does_not_carry_a_blocked_station()
{
    World w({"DK5AA-1", "DK5RR-2", "DK5BB-3"}, {true, false, true});
    w.net.link(0, 1);
    w.net.link(1, 2);
    w.query();
    w.ctx[1].blocked.insert("DK5AA");
    sim::Rng rng;
    rng.seed(72);
    w.app[0].start(1, MC5_K_IMAGE, 1, randomData(rng, 900), "DK5BB-3", "");
    w.net.phone(0, fProof(1, proofBody()));
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 0, 1); }));
    TEST_ASSERT_EQUAL_UINT8(MC5_X_FAILED, w.app[0].tx[1].finalState);   // no way: the relay is silent
    TEST_ASSERT_EQUAL_UINT8(MC5_R_NO_PATH, w.app[0].tx[1].finalReason);
    TEST_ASSERT_EQUAL_UINT32(0, stats(w.ctx[1]).relayed);
    TEST_ASSERT_EQUAL_UINT32(0, w.ctx[1].airOut);
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(w.ctx[2], MC5_OP_PROOF_RX).size());
    {
        const std::string pr = toStr(print(w.ctx[1]));
        const size_t at = pr.find("blocked=");
        TEST_ASSERT_TRUE(at != std::string::npos);
        TEST_ASSERT_TRUE(atoi(pr.c_str() + at + 8) > 0);   // the drops are counted
        TEST_ASSERT_TRUE(pr.find("DK5") == std::string::npos);   // no callsigns in the status lines
    }
    // not blocked: it does carry
    w.ctx[1].blocked.clear();
    w.net.phone(0, fProof(2, proofBody(0x55)));
    w.net.runFor(60000);
    TEST_ASSERT_EQUAL_UINT32(1, framesOf(w.ctx[2], MC5_OP_PROOF_RX).size());
    TEST_ASSERT_TRUE(stats(w.ctx[1]).relayed > 0);
    allChecksOk(w);
}

// ---- the radio queues -------------------------------------------------------------------------------------------------------------------

void test_radio_ring_full_and_wrap()
{
    Solo s;
    std::vector<Bytes> fr;
    for (uint32_t i = 1; i <= 10; i++)
    {
        Mc5Time t = {1800000000u + i, MC5_TIME_NTP, 1};
        uint8_t b[16];
        const int n = mc5T18Encode(t, b, sizeof b);
        TEST_ASSERT_TRUE(n > 0);
        fr.push_back(mkFrame(MC5_T_TIME, "DK5ZZ-1", i, false, 2, std::vector<uint16_t>(), Bytes(b, b + n)));
    }
    for (size_t i = 0; i < fr.size(); i++)
        radioIn(s.c, fr[i]);   // nothing steps in between: 4 fit, 6 are dropped and counted
    TEST_ASSERT_EQUAL_UINT32(6, stats(s.c).rxDropped);
    TEST_ASSERT_EQUAL_UINT32(0, stats(s.c).rx);
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(4, stats(s.c).rx);
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("types16-23=0,0,4,0,0,0,0,0") != std::string::npos);   // time frames 1 to 4, in order
    // after the step there is room again, over and over, also across the wrap of the 32 bit indices
    mc5AppTestRingAt(0xFFFFFFFDu);
    uint32_t id = 100;
    for (int round = 0; round < 50; round++)
    {
        for (int k = 0; k < 3; k++)
        {
            Mc5Time t = {1800000000u + id, MC5_TIME_GPS, 1};
            uint8_t b[16];
            const int n = mc5T18Encode(t, b, sizeof b);
            radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", id++, false, 2, std::vector<uint16_t>(), Bytes(b, b + n)));
        }
        s.advance(5);
    }
    TEST_ASSERT_EQUAL_UINT32(6, stats(s.c).rxDropped);
    TEST_ASSERT_EQUAL_UINT32(4 + 150, stats(s.c).rx);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
    // frames of 0 and 256 bytes and a null pointer are dropped and counted, never copied
    radioIn(s.c, Bytes());
    radioIn(s.c, Bytes(256, 0x55));
    TEST_ASSERT_EQUAL_UINT32(8, stats(s.c).rxDropped);
}

void test_relays_first_three_tries_then_dropped()
{
    Solo s;
    expectSilence(s.sendFrame(fKey(1, keyBody())));   // an own frame waits in the queue
    TEST_ASSERT_TRUE(pending(s.c));
    const uint16_t myHash = mc5CallHash("DK5AA", 1, 0);
    // a flooded frame of type 25 (opaque), heard before: relay entry comes after the own frame in the queue, but goes first
    radioIn(s.c, mkFrame(25, "DK5XX-1", 500, false, 3, {0x1111}, Bytes(5, 7)));
    s.advance(10);
    Bytes f = take(s.c);
    bool ok;
    Mc5Frame d = decoded(f, ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(25, d.type);   // the relay is first
    TEST_ASSERT_EQUAL_UINT8(2, d.hop);
    TEST_ASSERT_EQUAL_UINT8(2, d.relayCount);
    TEST_ASSERT_EQUAL_HEX16(0x1111, d.relay[0]);
    TEST_ASSERT_EQUAL_HEX16(myHash, d.relay[1]);   // the own hash is added
    // taking again without TxEnded gives the same frame
    TEST_ASSERT_TRUE(take(s.c) == f);
    // 3 tries: it stays first; the third failure drops it
    ended(s.c, false, s.now);
    TEST_ASSERT_TRUE(take(s.c) == f);
    ended(s.c, false, s.now);
    TEST_ASSERT_TRUE(take(s.c) == f);
    ended(s.c, false, s.now);
    TEST_ASSERT_EQUAL_UINT32(1, stats(s.c).relayDropped);
    // a new relay frame does not push in front of the one that failed before: here the own frame is next, as no relay is left
    f = take(s.c);
    d = decoded(f, ok);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_KEY, d.type);
    ended(s.c, true, s.now);
    TEST_ASSERT_EQUAL_UINT32(1, stats(s.c).sent);
    TEST_ASSERT_FALSE(pending(s.c));
    // heard again: it is dropped as seen (the id was forwarded before, even though the send failed)
    radioIn(s.c, mkFrame(25, "DK5XX-1", 500, false, 3, {0x1111}, Bytes(5, 7)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    // the queue holds 4: five relays, one is dropped and counted; an own frame (proof) finds no room either
    for (uint32_t i = 0; i < 5; i++)
    {
        radioIn(s.c, mkFrame(25, "DK5XX-1", 600 + i, false, 3, std::vector<uint16_t>(), Bytes(5, 7)));
        s.advance(10);   // the ring of the radio holds 4: the queue is what overflows
    }
    TEST_ASSERT_EQUAL_UINT32(2, stats(s.c).relayDropped);
    expectError(s.sendFrame(fProof(2, proofBody())), MC5_OP_PROOF_TX, 2, MC5_LR_TOO_OFTEN);
    unsigned n = 0;
    while (pending(s.c))
    {
        const Bytes g = take(s.c);
        TEST_ASSERT_EQUAL_UINT8(25, decoded(g, ok).type);
        ended(s.c, true, s.now);
        n++;
    }
    TEST_ASSERT_EQUAL_UINT32(4, n);
    TEST_ASSERT_EQUAL_UINT32(4, stats(s.c).relayed);
    // a buffer that is too small: the frame is dropped, the others are not blocked
    radioIn(s.c, mkFrame(25, "DK5XX-1", 700, false, 3, std::vector<uint16_t>(), Bytes(5, 7)));
    s.advance(10);
    uint8_t small[8];
    TEST_ASSERT_EQUAL_UINT32(0, mc5AppTxTake(small, sizeof small));
    TEST_ASSERT_FALSE(pending(s.c));
}

void test_relay_rules_targeted_and_flooded()
{
    Solo s;   // DK5AA-1
    const uint16_t me = mc5CallHash("DK5AA", 1, 0);
    // targeted: only the relay whose turn it is; hop 2 with relays [x, me] (count 2): index count - hop = 0 is x, so not me
    radioIn(s.c, mkFrame(25, "DK5XX-1", 1, true, 2, {0x2222, me}, Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    // hop 1: index 1 is me
    radioIn(s.c, mkFrame(25, "DK5XX-1", 2, true, 1, {0x2222, me}, Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
    bool ok;
    Mc5Frame d = decoded(take(s.c), ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(d.targeted);
    TEST_ASSERT_EQUAL_UINT8(0, d.hop);
    TEST_ASSERT_EQUAL_UINT8(2, d.relayCount);
    ended(s.c, true, s.now);
    // flooded with hop 0, or with my hash in the list: not forwarded
    radioIn(s.c, mkFrame(25, "DK5XX-1", 3, false, 0, std::vector<uint16_t>(), Bytes(3, 1)));
    radioIn(s.c, mkFrame(25, "DK5XX-1", 4, false, 3, {me}, Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    // types the node uses itself are relayed too when not for it: a flooded status for another station
    Mc5Status st;
    memset(&st, 0, sizeof st);
    st.to = station("DK5ZZ-9");
    st.xid = 5;
    st.state = MC5_X_ACCEPT;
    uint8_t b[MC5_TEXT_MAX];
    const int n = mc5T21Encode(st, b, sizeof b);
    radioIn(s.c, mkFrame(MC5_T_STATUS, "DK5XX-1", 5, false, 3, std::vector<uint16_t>(), Bytes(b, b + n)));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
    d = decoded(take(s.c), ok);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_STATUS, d.type);
    TEST_ASSERT_EQUAL_UINT8(2, d.hop);
    ended(s.c, true, s.now);
    // the app is never told about a frame that is not for it
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(s.c, MC5_OP_RX_OFFER).size());
}

// --mesh off: frames of others still reach the app, nothing is repeated, targeted frames whose turn it is included (as checkMesh() in
// MeshCom 4); the own frames are not relays and still go
void test_mesh_off_delivers_but_does_not_forward()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    w.ctx[1].relay = false;
    w.net.phone(0, fProof(1, proofBody(0x777, 3)));
    w.net.runFor(30000);
    TEST_ASSERT_EQUAL_UINT32(1, framesOf(w.ctx[1], MC5_OP_PROOF_RX).size());   // delivered
    for (size_t i = 0; i < w.net.air.size(); i++)
        TEST_ASSERT_EQUAL_INT(0, w.net.air[i].src);                              // node 1 repeated nothing
    TEST_ASSERT_EQUAL_UINT32(0, stats(w.ctx[1]).relayed);
    TEST_ASSERT_EQUAL_UINT32(0, stats(w.ctx[1]).relayDropped);
    // own frames of that node go on
    w.net.phone(1, fProof(2, proofBody(0x778, 3)));
    w.net.runFor(30000);
    TEST_ASSERT_TRUE(stats(w.ctx[1]).sent > 0);

    Solo s;   // DK5AA-1, a targeted frame of another station with the turn of this node
    s.c.relay = false;
    const uint16_t me = mc5CallHash("DK5AA", 1, 0);
    radioIn(s.c, mkFrame(25, "DK5XX-1", 2, true, 1, {0x2222, me}, Bytes(3, 1)));
    radioIn(s.c, mkFrame(25, "DK5XX-1", 3, false, 3, std::vector<uint16_t>(), Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    s.c.relay = true;   // and the same frames go on with --mesh on
    radioIn(s.c, mkFrame(25, "DK5XX-1", 4, true, 1, {0x2222, me}, Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
}

// --listen 4 and back to 5: a frame that waited for the radio before must not go out now
void test_listen_change_empties_the_radio_queue()
{
    Solo s;
    radioIn(s.c, mkFrame(25, "DK5XX-1", 1, false, 3, std::vector<uint16_t>(), Bytes(3, 1)));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
    s.c.l5 = false;
    listenChanged(s.c);
    s.c.l5 = true;
    listenChanged(s.c);
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    TEST_ASSERT_EQUAL_UINT32(0, take(s.c).size());
}

// a second app with the same reference must not continue the text of the first
void test_app_gone_drops_the_unfinished_text()
{
    Solo s;
    s.sendFrame(fText(5, 0, "*", true, "first"));
    gone(s.c);
    s.query();
    const std::vector<NF> r = s.sendFrame(fText(5, 0, "*", false, "second"));
    TEST_ASSERT_EQUAL_UINT32(1, s.c.texts.size());
    TEST_ASSERT_EQUAL_STRING("second", s.c.texts[0].text.c_str());
    TEST_ASSERT_EQUAL_UINT32(1, r.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_SENT, r[0].op());
}

// The answer wait of a transfer frame starts when the radio has sent it, not when it was queued: a frame that waits 20 s for the radio (hold,
// busy channel) must not let the machine ask again 5 ms after it has left.
void test_answer_wait_starts_at_the_end_of_the_send()
{
    Solo s;
    expectSilence(s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_TRUE(pending(s.c));
    s.advance(20000);                           // the radio does not take it for 20 s
    TEST_ASSERT_TRUE(pending(s.c));
    const Bytes b = take(s.c);
    TEST_ASSERT_FALSE(b.empty());
    s.advance(200);                             // on air
    ended(s.c, true, s.now);
    s.advance(5);
    TEST_ASSERT_FALSE(pending(s.c));
    s.advance(2800);                            // the waits of the machine count from the end of the send
    TEST_ASSERT_FALSE(pending(s.c));
}

// The next image right after the last one: the last frame of the old transfer is still in the radio queue, the machine refuses a new start for
// that time. That is "busy, try again" (reason 2) and the number stays unused; BAD_FRAME is only for what the codec refuses.
// Every way an entry of the sender leaves the queue unsent reports it to the machine, else the next start waits up to 30 s.
void test_next_transfer_at_once_is_busy_not_bad_frame()
{
    Solo s;
    expectSilence(s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_FALSE(take(s.c).empty());
    s.advance(100);
    ended(s.c, true, s.now);                                     // the offer has left
    s.sendFrame(fCancel(1, 0));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));                              // the cancelled status waits for the radio: the transfer is over, its frame is not
    std::vector<NF> r = s.sendFrame(fTxStart(2, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));
    expectError(r, MC5_OP_TX_START, 2, MC5_R_BUSY);
    r = s.sendFrame(fTxStart(3, MC5_K_IMAGE, 1, 0, kDigest, "DK5BB-3", ""));   // a value the codec refuses stays a bad frame
    expectError(r, MC5_OP_TX_START, 3, MC5_LR_BAD_FRAME);
    for (int i = 0; i < 20 && pending(s.c); i++)                 // the status leaves the radio
    {
        TEST_ASSERT_FALSE(take(s.c).empty());
        s.advance(100);
        ended(s.c, true, s.now);
        s.advance(10);
    }
    r = s.sendFrame(fTxStart(2, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));   // the same number: it was not used up
    TEST_ASSERT_EQUAL_UINT32(2, framesOf(s.c, MC5_OP_ERROR).size());
    TEST_ASSERT_TRUE(r.empty() || r[0].op() != MC5_OP_ERROR);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));

    // The last frame of a transfer (the cancelled status) leaves the queue unsent: the machine is told, the next start is not refused.
    // After three failed sends:
    Solo t;
    expectSilence(t.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_FALSE(take(t.c).empty());
    t.advance(100);
    ended(t.c, true, t.now);                                     // the offer has left
    t.sendFrame(fCancel(1, 0));
    t.advance(10);
    TEST_ASSERT_TRUE(pending(t.c));                              // the cancelled status waits for the radio
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_FALSE(take(t.c).empty());
        ended(t.c, false, t.now);
    }
    TEST_ASSERT_FALSE(pending(t.c));
    t.sendFrame(fTxStart(2, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));
    TEST_ASSERT_TRUE(framesOf(t.c, MC5_OP_ERROR).empty());

    // a frame that cannot be taken at all (the buffer of the radio is too small) is dropped: the same
    Solo u;
    expectSilence(u.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_FALSE(take(u.c).empty());
    u.advance(100);
    ended(u.c, true, u.now);
    u.sendFrame(fCancel(1, 0));
    u.advance(10);
    TEST_ASSERT_TRUE(pending(u.c));
    uint8_t tiny[4];
    TEST_ASSERT_EQUAL_UINT32(0, mc5AppTxTake(tiny, sizeof tiny));
    TEST_ASSERT_FALSE(pending(u.c));
    u.sendFrame(fTxStart(2, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));
    TEST_ASSERT_TRUE(framesOf(u.c, MC5_OP_ERROR).empty());
}

// Normal messages always go first, so the radio may never get free for ours. Nothing may wait without an end, and nothing goes out stale.
void test_radio_never_free_ends_with_a_report()
{
    Solo s;
    expectSilence(s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_TRUE(pending(s.c));
    bool ended1 = false;
    for (uint32_t t = 0; t < 1200000u && !ended1; t += 1000)   // 20 minutes without one gap in the normal traffic
    {
        s.advance(1000);
        const std::vector<NF> st = framesOf(s.c, MC5_OP_TX_STATE);
        ended1 = !st.empty() && xsState(st.back()) >= MC5_X_DONE;
        if (ended1)
            TEST_ASSERT_EQUAL_UINT8(MC5_R_NO_PATH, xsReason(st.back()));   // the search for a way ended without an answer
    }
    TEST_ASSERT_TRUE_MESSAGE(ended1, "the app hears the end of a transfer whose frames never got out");
    s.advance(100000);
    TEST_ASSERT_FALSE(pending(s.c));
}

void test_old_proof_is_dropped_and_told()
{
    Solo s;
    expectSilence(s.sendFrame(fProof(7, proofBody())));
    s.advance(290000);
    TEST_ASSERT_TRUE(pending(s.c));                              // it may wait for minutes
    TEST_ASSERT_EQUAL_UINT32(0, framesOf(s.c, MC5_OP_ERROR).size());
    s.advance(20000);
    TEST_ASSERT_FALSE(pending(s.c));
    const std::vector<NF> er = framesOf(s.c, MC5_OP_ERROR);
    TEST_ASSERT_EQUAL_UINT32(1, er.size());
    TEST_ASSERT_EQUAL_HEX8(MC5_OP_PROOF_TX, erOp(er[0]));
    TEST_ASSERT_EQUAL_UINT32(7, erRef(er[0]));
    TEST_ASSERT_EQUAL_UINT8(MC5_R_TIMEOUT, erReason(er[0]));
    // busy scans hand it back again and again: that is not its end either, and a dropped one does not use up the limits
    for (int k = 0; k <= MC5_KEYS_PER_HOUR; k++)
    {
        const size_t mark = framesOf(s.c, MC5_OP_ERROR).size();
        expectSilence(s.sendFrame(fKey(20 + k, keyBody())));     // one more than the limit within the hour: none of them left
        for (int i = 0; i < 10; i++)
        {
            TEST_ASSERT_FALSE(take(s.c).empty());
            ended(s.c, false, s.now);
            s.advance(1000);
        }
        TEST_ASSERT_TRUE(pending(s.c));
        s.advance(300000);
        TEST_ASSERT_FALSE(pending(s.c));
        TEST_ASSERT_EQUAL_UINT32(mark + 1, framesOf(s.c, MC5_OP_ERROR).size());
    }
    for (int k = 0; k < 12; k++)                                 // more than the limit of proofs in 10 minutes, none of them left
    {
        expectSilence(s.sendFrame(fProof(40 + k, proofBody(0x300 + k))));
        uint8_t tiny[4];
        TEST_ASSERT_EQUAL_UINT32(0, mc5AppTxTake(tiny, sizeof tiny));
        s.advance(10);
    }
    // the one the radio holds is never taken from under it
    s.sendFrame(fProof(8, proofBody(0x222)));
    const Bytes b = take(s.c);
    s.advance(310000);
    TEST_ASSERT_TRUE(take(s.c) == b);
    ended(s.c, true, s.now);
    TEST_ASSERT_FALSE(pending(s.c));
    // a relayed frame waits 30 s
    radioIn(s.c, mkFrame(25, "DK5XX-1", 900, false, 3, std::vector<uint16_t>(), Bytes(3, 1)));
    s.advance(29000);
    TEST_ASSERT_TRUE(pending(s.c));
    s.advance(1100);
    TEST_ASSERT_FALSE(pending(s.c));
}

// A proof goes before normal messages and before the rest of ours, own and relayed; at most 10 in 10 minutes, and one that the radio handed
// back waits its turn, so that nobody can hold up the normal traffic with it.
void test_proof_goes_first_within_limits()
{
    Solo s;
    bool ok;
    radioIn(s.c, mkFrame(25, "DK5XX-1", 910, false, 3, std::vector<uint16_t>(), Bytes(3, 1)));
    s.advance(10);
    expectSilence(s.sendFrame(fKey(1, keyBody())));
    select(s.c);
    TEST_ASSERT_FALSE(mc5AppTxFirst());                          // a relay, a key: behind normal messages
    expectSilence(s.sendFrame(fProof(2, proofBody())));
    TEST_ASSERT_TRUE(mc5AppTxFirst());
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PROOF, decoded(take(s.c), ok).type);
    ended(s.c, false, s.now);                                    // busy for long: handed back
    TEST_ASSERT_FALSE(mc5AppTxFirst());
    while (pending(s.c))
    {
        TEST_ASSERT_FALSE(take(s.c).empty());
        ended(s.c, true, s.now);
    }
    unsigned first = 1;                                          // the own one above counts
    for (uint32_t i = 0; i < 30; i++)                            // a flood of proofs of other stations
    {
        radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 1000 + i, false, 3, std::vector<uint16_t>(), proofBody(0x400 + i)));
        s.advance(10);
        TEST_ASSERT_TRUE(pending(s.c));
        first += mc5AppTxFirst();
        take(s.c);
        ended(s.c, true, s.now);
    }
    TEST_ASSERT_EQUAL_UINT32(10, first);
    s.advance(600000);
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 2000, false, 3, std::vector<uint16_t>(), proofBody(0x500)));
    s.advance(10);
    TEST_ASSERT_TRUE(mc5AppTxFirst());                           // 10 minutes later
}

// At most 10 in ANY 10 minutes: a fixed window would let 19 through around its end
void test_proof_priority_has_a_sliding_window()
{
    Solo s;
    unsigned first = 0;
    auto flood = [&](uint32_t id, unsigned n) {
        for (uint32_t i = 0; i < n; i++)
        {
            radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", id + i, false, 3, std::vector<uint16_t>(), proofBody(0x600 + id + i)));
            s.advance(10);
            select(s.c);
            first += mc5AppTxFirst();
            take(s.c);
            ended(s.c, true, s.now);
        }
    };
    flood(1, 1);
    s.advance(595000);
    flood(100, 9);
    TEST_ASSERT_EQUAL_UINT32(10, first);
    s.advance(6000);   // only the first one is older than 10 minutes now
    flood(200, 20);
    TEST_ASSERT_EQUAL_UINT32(11, first);
}

// The node goes back to listen 4 while a proof and a key wait: the app is told (reason 9) and may send both again later
void test_listen4_tells_about_a_waiting_proof_and_key()
{
    Solo s;
    expectSilence(s.sendFrame(fProof(31, proofBody())));
    expectSilence(s.sendFrame(fKey(32, keyBody())));
    const size_t mark = framesOf(s.c, MC5_OP_ERROR).size();
    s.c.l5 = false;
    listenChanged(s.c);
    s.advance(50);
    const std::vector<NF> er = framesOf(s.c, MC5_OP_ERROR);
    TEST_ASSERT_EQUAL_UINT32(mark + 2, er.size());
    for (size_t i = mark; i < er.size(); i++)
        TEST_ASSERT_EQUAL_UINT8(MC5_R_NOT_LISTENING, erReason(er[i]));
    TEST_ASSERT_FALSE(pending(s.c));
    s.c.l5 = true;
    listenChanged(s.c);
    s.advance(50);
    expectSilence(s.sendFrame(fKey(33, keyBody())));             // the first key never left: no "too often"
    TEST_ASSERT_TRUE(pending(s.c));
}

// CANCEL while a frame of the transfer still waits: that frame must not go out after the "cancelled" (the receiver would open a dead transfer)
void test_cancel_takes_the_waiting_frame_back()
{
    Solo s;
    s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));
    bool ok;
    TEST_ASSERT_EQUAL_UINT8(MC5_T_OFFER, decoded(take(s.c), ok).type);
    s.advance(100);
    ended(s.c, true, s.now);
    for (int i = 0; i < 60 && !pending(s.c); i++)
        s.advance(1000);
    TEST_ASSERT_TRUE(pending(s.c));                              // the second offer waits
    s.sendFrame(fCancel(1, 0));
    s.advance(55000);                                            // and the radio stays busy for long
    unsigned n = 0;
    while (pending(s.c) && n < 5)
    {
        TEST_ASSERT_EQUAL_UINT8(MC5_T_STATUS, decoded(take(s.c), ok).type);
        ended(s.c, true, s.now);
        s.advance(10);
        n++;
    }
    TEST_ASSERT_EQUAL_UINT32(1, n);
}

// The end of a relayed frame is nothing the own transfer has waited for
void test_relayed_frame_does_not_move_the_own_transfer()
{
    Solo s;
    s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", ""));
    radioIn(s.c, mkFrame(25, "DK5XX-1", 901, false, 3, std::vector<uint16_t>(), Bytes(3, 1)));
    s.advance(10);
    bool ok;
    TEST_ASSERT_EQUAL_UINT8(25, decoded(take(s.c), ok).type);    // the relay goes first
    ended(s.c, true, s.now);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_OFFER, decoded(take(s.c), ok).type);
    s.advance(50000);
    ended(s.c, true, s.now);                                     // now the offer has left: the waits start here, not at the relay
    s.advance(2800);
    TEST_ASSERT_FALSE(pending(s.c));
}

void test_dropped_transfer_frame_does_not_block_its_machine()
{
    Solo s;
    expectSilence(s.sendFrame(fTxStart(1, MC5_K_IMAGE, 1, 500, kDigest, "DK5BB-3", "")));
    TEST_ASSERT_TRUE(pending(s.c));
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_FALSE(take(s.c).empty());
        ended(s.c, false, s.now);
    }
    TEST_ASSERT_FALSE(pending(s.c));   // dropped
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("owndrop=1") != std::string::npos);
    for (int i = 0; i < 6000 && !pending(s.c); i++)   // the machine asks again by its own timeout (it waits for the answer, with the holds of the relays in it)
        s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
    Mc5Frame f;
    const Bytes b = take(s.c);
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(b.data(), b.size(), f));
    TEST_ASSERT_EQUAL_UINT8(MC5_T_OFFER, f.type);
    TEST_ASSERT_FALSE(f.targeted);
    TEST_ASSERT_EQUAL_UINT8(MC5_OFFER_HOPS, f.hop);
    TEST_ASSERT_EQUAL_UINT8(0, f.prio);
    TEST_ASSERT_EQUAL_UINT32(0, f.id & 0xC00);
}

// ---- threads ------------------------------------------------------------------------------------------------------------------------------

namespace
{
uint32_t g_lastId, g_tapBad, g_tapN;
void tapFn(const Mc5Frame &f)
{
    Mc5Time t;
    if (f.type != MC5_T_TIME || mc5T18Decode(f.text, f.textLen, t) != 0 || t.utc != f.id || f.id <= g_lastId)
        g_tapBad++;   // torn frame, wrong one, or out of order
    g_lastId = f.id;
    g_tapN++;
}
} // namespace

void test_radio_in_from_another_thread()
{
    Solo s;
    const uint32_t N = 100000;
    std::vector<Bytes> fr;
    for (uint32_t i = 1; i <= N; i++)
    {
        Mc5Time t = {i, MC5_TIME_RTC, 1};
        uint8_t b[16];
        const int n = mc5T18Encode(t, b, sizeof b);
        fr.push_back(mkFrame(MC5_T_TIME, "DK5ZZ-1", i, false, 1, std::vector<uint16_t>(), Bytes(b, b + n)));
    }
    g_lastId = g_tapBad = g_tapN = 0;
    mc5AppTestTap(tapFn);
    std::atomic<bool> go(false), fin(false);
    std::thread prod([&] {
        while (!go.load())
            ;
        for (uint32_t i = 0; i < N; i++)
        {
            // a full ring drops the frame and counts it (rxDropped has this thread as its only writer): offer it again
            for (;;)
            {
                const uint32_t d = mc5AppStats().rxDropped;
                mc5AppRadioIn(fr[i].data(), fr[i].size());
                if (mc5AppStats().rxDropped == d)
                    break;
                std::this_thread::yield();
            }
        }
        fin.store(true);
    });
    go.store(true);
    uint32_t t = s.now;
    while (!fin.load())
        mc5AppStep(t += 3);
    prod.join();
    mc5AppStep(t += 3);
    const Mc5AppStats st = stats(s.c);
    TEST_ASSERT_EQUAL_UINT32(N, st.rx);   // every frame came through once, whole and in order (the tap checks that)
    TEST_ASSERT_EQUAL_UINT32(N, g_tapN);
    TEST_ASSERT_EQUAL_UINT32(0, g_tapBad);
    TEST_ASSERT_TRUE(st.rxDropped > 0);   // the ring really was full at times
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
    mc5AppTestTap(nullptr);
}

// ---- random inputs -------------------------------------------------------------------------------------------------------------------------

namespace
{
struct Fuzz
{
    sim::Rng rng;
    Ctx c;
    uint32_t now = 0xFFFFE000u;   // the 32 bit clock wraps early in the run
    unsigned seenOp[256];
    unsigned airType[32];
    unsigned takes = 0, bad = 0;
    const char *why = "";
    unsigned at = 0;
    void fail(const char *w) { if (!bad) { why = w; } bad++; }
    Mc5AppStats prev;
    uint16_t me;
    std::deque<Bytes> pendingRadio;   // what the peers answer to the own frames (a few, so the transfer paths are reached)
    uint32_t offerSize[4][3];         // [peer][xid]: what a peer offered us last
    uint8_t offerBlock[4][3];

    const char *peers[4] = {"DK5BB-2", "DK5CC-3", "DK5DD-4", "DK5EE-5"};
    Fuzz()
    {
        memset(seenOp, 0, sizeof seenOp);
        memset(airType, 0, sizeof airType);
        memset(&prev, 0, sizeof prev);
        memset(offerSize, 0, sizeof offerSize);
        memset(offerBlock, 0, sizeof offerBlock);
        rng.seed(2024);
        init(c, 0, "DK5XX-1");
        me = mc5CallHash("DK5XX", 1, 0);
    }
    uint32_t pick(uint32_t n) { return rng.below(n); }

    Bytes phoneFrame()
    {
        const uint32_t k = pick(100);
        if (k < 8)
        {
            Bytes b(pick(30));
            for (size_t i = 0; i < b.size(); i++)
                b[i] = (uint8_t)rng.next();
            return b;
        }
        const uint16_t xid = (uint16_t)(1 + pick(2));
        uint8_t map[32];
        for (int i = 0; i < 32; i++)
            map[i] = pick(3) ? 0 : (uint8_t)rng.next();
        Bytes f;
        switch (pick(12))
        {
        case 0: f = fQuery(); break;
        case 1:
        {
            const char *d[] = {"*", "20", "dk5bb-2", "DK5ZZ-9", "x y", "0", "A1B2C3D4E-99"};
            f = fText((uint16_t)pick(4), (uint8_t)(pick(3) ? 0 : pick(3)), d[pick(pick(2) ? 7 : 3)], pick(5) == 0, std::string(pick(60), 'a'));
            break;
        }
        case 2:
        {
            const char *d[] = {"DK5BB-2", "DK5CC-3", "DK5BB-2", "DK5CC-3", "dk5xx-1", "9999", "*"};
            uint8_t dg[8];
            for (int i = 0; i < 8; i++)
                dg[i] = (uint8_t)rng.next();
            f = fTxStart((uint16_t)(1 + pick(2)), (uint8_t)(1 + pick(3)), (uint8_t)pick(20), 1 + pick(pick(2) ? 700 : 30000), dg, d[pick(7)], pick(4) ? "" : "n.bin");
            break;
        }
        case 3:
        {
            Bytes data(1 + pick(180));
            for (size_t i = 0; i < data.size(); i++)
                data[i] = (uint8_t)rng.next();
            f = fTxData(xid, (uint8_t)pick(5), data);
            break;
        }
        case 4: f = fCancel(xid, (uint8_t)pick(2)); break;
        case 5: f = fRxAck(xid, (uint8_t)pick(8)); break;
        case 6: f = fRxDone(xid, (uint8_t)pick(2)); break;
        case 7: f = fRxHave(xid, map); break;
        case 8: f = fProof((uint16_t)pick(3), proofBody(0x100 + pick(50), 1 + pick(10))); break;
        case 9: f = fKey((uint16_t)pick(3), keyBody(pick(2))); break;
        default: f = fQuery(); break;
        }
        if (pick(100) < 25 && !f.empty())
            f[pick((uint32_t)f.size())] ^= (uint8_t)(1u << pick(8));   // a flipped bit
        if (pick(100) < 8 && f.size() > 3)
            f.resize(3 + pick((uint32_t)f.size() - 3));
        return f;
    }

    Bytes radioFrame()
    {
        const uint32_t k = pick(100);
        if (k < 10)
        {
            Bytes b(pick(300));
            for (size_t i = 0; i < b.size(); i++)
                b[i] = (uint8_t)rng.next();
            return b;
        }
        const char *from = peers[pick(4)];
        const uint8_t type = (uint8_t)(pick(10) < 8 ? 19 + pick(5) : 16 + pick(16));
        const Mc5Station mine = station("DK5XX-1");
        const Mc5Station to = pick(6) ? mine : station(peers[pick(4)]);
        Bytes body;
        uint8_t b[MC5_TEXT_MAX];
        int n = 0;
        const uint16_t xid = (uint16_t)(1 + pick(2));
        if (type == MC5_T_OFFER)
        {
            Mc5Offer o;
            memset(&o, 0, sizeof o);
            o.to = to;
            o.xid = xid;
            o.kind = (uint8_t)(1 + pick(3));
            o.size = 1 + pick(3000);
            o.blockLen = (uint8_t)(pick(4) ? 180 : 1 + pick(180));
            for (int i = 0; i < 8; i++)
                o.digest[i] = (uint8_t)rng.next();
            if (pick(3) == 0)
            {
                o.hasBack = true;
                o.back.count = (uint8_t)pick(3);
                for (uint8_t i = 0; i < o.back.count; i++)
                    o.back.hash[i] = (uint16_t)rng.next();
            }
            n = mc5T19Encode(o, b, sizeof b);
            for (unsigned p = 0; p < 4; p++)
                if (strcmp(from, peers[p]) == 0 && xid < 3 && n > 0)
                {
                    offerSize[p][xid] = o.size;
                    offerBlock[p][xid] = o.blockLen;
                }
        }
        else if (type == MC5_T_BLOCK)
        {
            Mc5Block bl;
            memset(&bl, 0, sizeof bl);
            uint8_t data[180];
            for (int i = 0; i < 180; i++)
                data[i] = (uint8_t)rng.next();
            bl.to = to;
            bl.xid = xid;
            bl.index = (uint8_t)pick(20);
            bl.poll = pick(4) == 0;
            bl.data = data;
            bl.len = (uint8_t)(pick(3) ? 180 : 1 + pick(180));
            n = mc5T20Encode(bl, b, sizeof b);
        }
        else if (type == MC5_T_STATUS)
        {
            Mc5Status st;
            memset(&st, 0, sizeof st);
            st.to = to;
            st.xid = xid;
            st.state = (uint8_t)(1 + pick(6));
            st.reason = (uint8_t)pick(10);
            st.mapLen = (uint8_t)pick(3);
            for (uint8_t i = 0; i < st.mapLen; i++)
                st.map[i] = (uint8_t)(1 + pick(255));
            if (pick(3) == 0)
            {
                st.hasPath = true;
                st.path.count = (uint8_t)pick(3);
            }
            n = mc5T21Encode(st, b, sizeof b);
        }
        else if (type == MC5_T_PROOF)
        {
            body = proofBody(pick(1000), 1 + pick(10));
            n = (int)body.size();
            memcpy(b, body.data(), body.size());
        }
        else if (type == MC5_T_KEY)
        {
            body = keyBody(pick(2));
            n = (int)body.size();
            memcpy(b, body.data(), body.size());
        }
        else
        {
            n = (int)pick(40);
            for (int i = 0; i < n; i++)
                b[i] = (uint8_t)rng.next();
            if (type == MC5_T_PATH_ACK || type == MC5_T_TEXT_PATH)
            {   // station first, as these bodies start
                const Mc5Station st = to;
                n = 0;
                for (const char *p = st.call; *p; p++)
                    b[n++] = (uint8_t)*p;
                b[n++] = (uint8_t)(0x80 + st.ssid);
                for (int i = 0; i < 6; i++)
                    b[n++] = (uint8_t)rng.next();
            }
        }
        if (n <= 0)
            return Bytes(pick(8));
        const bool targeted = pick(3) == 0;
        std::vector<uint16_t> relays;
        const unsigned rc = pick(4);
        for (unsigned i = 0; i < rc; i++)
            relays.push_back(pick(2) ? me : (uint16_t)rng.next());
        uint8_t hop = (uint8_t)pick(5);
        if (targeted && hop > rc)
            hop = (uint8_t)rc;
        Mc5Frame f;
        memset(&f, 0, sizeof f);
        f.type = type;
        mc5CallParse(from, f.call, f.ssid);
        f.id = (uint32_t)(1 + pick(400)) & 0xFFFFF3FFu;
        f.targeted = targeted;
        f.hop = hop;
        f.prio = (uint8_t)pick(3);
        f.relayCount = (uint8_t)rc;
        for (unsigned i = 0; i < rc; i++)
            f.relay[i] = relays[i];
        f.text = b;
        f.textLen = (uint8_t)n;
        uint8_t out[MC5_FRAME_MAX];
        const int len = mc5Encode(f, out, sizeof out);
        if (len <= 0)
            return Bytes(pick(8));
        Bytes r(out, out + len);
        if (pick(100) < 15)
            r[pick((uint32_t)r.size())] ^= (uint8_t)(1u << pick(8));
        if (pick(100) < 5)
            r.resize(1 + pick((uint32_t)r.size()));
        return r;
    }

    // A peer that answers an own frame: accept to an offer, progress to a poll, blocks to our accept.
    void respond(const Mc5Frame &d)
    {
        if (pick(3) == 0 || pendingRadio.size() > 8)
            return;
        Mc5Status st;
        memset(&st, 0, sizeof st);
        Mc5Station peer;
        uint16_t xid = 0;
        uint8_t type = 0;
        std::vector<uint16_t> relays;
        uint8_t body[MC5_TEXT_MAX];
        int n = 0;
        const Mc5Station mine = station("DK5XX-1");
        if (d.type == MC5_T_OFFER)
        {
            Mc5Offer o;
            if (mc5T19Decode(d.text, d.textLen, o) != 0)
                return;
            peer = o.to;
            xid = o.xid;
            st.state = (uint8_t)(1 + pick(2));
            st.mapLen = 0;
            if (!d.targeted)
            {
                st.hasPath = true;
                st.path.count = (uint8_t)pick(3);
                for (uint8_t i = 0; i < st.path.count; i++)
                    st.path.hash[i] = (uint16_t)rng.next();
            }
        }
        else if (d.type == MC5_T_BLOCK)
        {
            Mc5Block b;
            if (mc5T20Decode(d.text, d.textLen, b) != 0 || !b.poll)
                return;
            peer = b.to;
            xid = b.xid;
            st.state = MC5_X_PROGRESS;
            st.mapLen = 1;
            st.map[0] = (uint8_t)(0x80 | (pick(2) ? 0x40 : 0));
        }
        else if (d.type == MC5_T_STATUS)
        {
            Mc5Status m;
            if (mc5T21Decode(d.text, d.textLen, m) != 0 || m.state > MC5_X_PROGRESS)
                return;
            for (unsigned p = 0; p < 4; p++)
                if (strcmp(callOf(m.to).c_str(), peers[p]) == 0 && m.xid < 3 && offerBlock[p][m.xid])
                {   // blocks of what that peer offered, 1 to 3 of them
                    for (unsigned k = 0; k < 1 + pick(3); k++)
                    {
                        const unsigned total = (offerSize[p][m.xid] + offerBlock[p][m.xid] - 1) / offerBlock[p][m.xid];
                        Mc5Block bl;
                        memset(&bl, 0, sizeof bl);
                        uint8_t data[180];
                        for (int i = 0; i < 180; i++)
                            data[i] = (uint8_t)rng.next();
                        bl.to = mine;
                        bl.xid = m.xid;
                        bl.index = (uint8_t)pick(total);
                        bl.poll = pick(3) == 0;
                        bl.data = data;
                        bl.len = bl.index + 1 < total ? offerBlock[p][m.xid] : (uint8_t)(offerSize[p][m.xid] - (total - 1) * offerBlock[p][m.xid]);
                        const int bn = mc5T20Encode(bl, body, sizeof body);
                        Mc5Frame f;
                        memset(&f, 0, sizeof f);
                        f.type = MC5_T_BLOCK;
                        mc5CallParse(peers[p], f.call, f.ssid);
                        f.id = (uint32_t)(1000 + pick(100000)) & 0xFFFFF3FFu;
                        f.targeted = true;
                        f.text = body;
                        f.textLen = (uint8_t)bn;
                        uint8_t out[MC5_FRAME_MAX];
                        const int len = bn > 0 ? mc5Encode(f, out, sizeof out) : 0;
                        if (len > 0)
                            pendingRadio.push_back(Bytes(out, out + len));
                    }
                }
            return;
        }
        else
            return;
        st.to = mine;
        st.xid = xid;
        n = mc5T21Encode(st, body, sizeof body);
        if (n <= 0)
            return;
        type = MC5_T_STATUS;
        Mc5Frame f;
        memset(&f, 0, sizeof f);
        f.type = type;
        memcpy(f.call, peer.call, sizeof f.call);
        f.ssid = peer.ssid;
        f.id = (uint32_t)(1000 + pick(100000)) & 0xFFFFF3FFu;
        f.targeted = d.targeted;
        f.hop = 0;
        if (!d.targeted)
        {
            f.hop = 2;
            f.relayCount = st.path.count;
            for (uint8_t i = 0; i < st.path.count; i++)
                f.relay[i] = st.path.hash[i];
        }
        f.text = body;
        f.textLen = (uint8_t)n;
        uint8_t out[MC5_FRAME_MAX];
        const int len = mc5Encode(f, out, sizeof out);
        if (len > 0)
            pendingRadio.push_back(Bytes(out, out + len));
    }

    void oneOwn(const Bytes &f)
    {
        bool ok;
        const Mc5Frame d = decoded(f, ok);
        if (f.size() < 8 || f.size() > MC5_FRAME_MAX || !ok || d.type < 16 || d.type > 31)
        {
            fail("taken frame not decodable");
            return;
        }
        airType[d.type]++;
        char call[14];
        mc5CallFormat(d.call, d.ssid, call, sizeof call);
        if (strcmp(call, "DK5XX-1") == 0)
        {
            respond(d);   // an own frame: new id without bits 10 and 11, hop and relays as the docs say
            if ((d.id & 0xC00) != 0 || (d.targeted && d.hop != d.relayCount) || (!d.targeted && (d.relayCount != 0 || d.hop != 4)))
                fail("own frame: id or hop or relay list");
            if ((d.type == MC5_T_PROOF && d.prio != 1) || (d.type != MC5_T_PROOF && d.prio != 0))
                fail("own frame: priority");
        }
    }

    void iterate()
    {
        const uint32_t k = pick(100);
        if (k < 28)
        {
            const Bytes f = phoneFrame();
            if (f.size() >= 3 && f[1] == MC5_LINK_TYPE && f[2] == MC5_OP_QUERY && f[0] >= 3 && f[0] <= f.size())
                seenOp[MC5_OP_QUERY]++;
            phoneIn(c, f, now);
        }
        else if (k < 55)
        {
            if (!pendingRadio.empty() && pick(2))
            {
                radioIn(c, pendingRadio.front());
                pendingRadio.pop_front();
            }
            else
                radioIn(c, radioFrame());
        }
        else if (k < 82)
        {
            now += pick(8) ? pick(400) : pick(120000);
            step(c, now);
        }
        else if (k < 94)
        {
            const Bytes f = take(c);
            if (!f.empty())
            {
                takes++;
                oneOwn(f);
                ended(c, pick(5) != 0, now);
            }
        }
        else if (k < 96)
            c.phoneOk = pick(3) != 0;
        else if (k < 97)
        {
            static const size_t m[] = {0, 40, 100, 243, 244, 244, 244};
            c.phoneMax = m[pick(7)];
            if (c.phoneMax == 0)
                gone(c);   // the glue says so when the app logs out
        }
        else if (k < 98)
        {
            c.l5 = pick(4) != 0;
            listenChanged(c);
        }
        else if (k < 99)
            gone(c);
        else
        {
            if (pick(2))
                c.blocked.insert("DK5BB");
            else
                c.blocked.clear();
            c.sendRc = pick(4) ? 0 : (int)pick(4) - 2;
        }
        // invariants after every input
        if (check(c) != 0)
            fail("module invariant");
        const size_t before = c.inbox.size();
        (void)before;
        const Mc5AppStats st = stats(c);
        if (st.rx < prev.rx || st.rxDropped < prev.rxDropped || st.relayed < prev.relayed || st.relayDropped < prev.relayDropped || st.sent < prev.sent ||
            st.phoneIn < prev.phoneIn || st.phoneBad < prev.phoneBad)
            fail("a counter went down");
        prev = st;
    }
};
} // namespace

void test_random_inputs_with_invariants()
{
    Fuzz z;
    z.c.phoneMax = 244;
    const unsigned N = 200000;
    unsigned lastInbox = 0;
    for (unsigned i = 0; i < N; i++)
    {
        z.at = i;
        z.iterate();
        if (z.bad)
            printf("# fuzz failure at input %u: %s (check %d)\n", i, z.why, check(z.c));
        TEST_ASSERT_EQUAL_UINT32(0, z.bad);
        TEST_ASSERT_EQUAL_UINT32(0, z.c.violations);
        for (; lastInbox < z.c.inbox.size(); lastInbox++)
            z.seenOp[z.c.inbox[lastInbox].op()]++;
        if (z.c.inbox.size() > 4000)   // keep the memory small; the counts are taken
        {
            z.c.inbox.clear();
            lastInbox = 0;
        }
    }
    for (unsigned i = 0; i < 32; i++)
        printf("# fuzz: own and relayed frames of type %u: %u\n", i, z.airType[i]);
    printf("# fuzz: STATE %u SENT %u ERROR %u RX_OFFER %u RX_DATA %u TX_NEED %u TX_STATE %u RX_STATE %u PROOF_RX %u KEY_RX %u takes %u\n",
           z.seenOp[MC5_OP_STATE], z.seenOp[MC5_OP_SENT], z.seenOp[MC5_OP_ERROR], z.seenOp[MC5_OP_RX_OFFER], z.seenOp[MC5_OP_RX_DATA],
           z.seenOp[MC5_OP_TX_NEED], z.seenOp[MC5_OP_TX_STATE], z.seenOp[MC5_OP_RX_STATE], z.seenOp[MC5_OP_PROOF_RX], z.seenOp[MC5_OP_KEY_RX], z.takes);
    // the run proves something only if it got into the paths: every kind of answer, offers and data to the app, own frames of the
    // transfer, proofs and keys, relays
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_QUERY] > 500);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_STATE] > 200);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_SENT] > 100);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_ERROR] > 1000);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_RX_OFFER] > 50);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_RX_STATE] > 20);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_TX_NEED] > 5);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_PROOF_RX] > 20);
    TEST_ASSERT_TRUE(z.seenOp[MC5_OP_KEY_RX] > 20);
    TEST_ASSERT_TRUE(z.airType[MC5_T_OFFER] > 50 && z.airType[MC5_T_STATUS] > 50 && z.airType[MC5_T_PROOF] > 5 && z.airType[MC5_T_KEY] > 2);
    TEST_ASSERT_TRUE(stats(z.c).relayed + z.takes > 1000);
    TEST_ASSERT_EQUAL_UINT32(0, z.bad);
}

// ---- time frame (MC5-TIME-01) ----------------------------------------------------------------------------------------------------------------

Bytes timeBodyAt(uint32_t utc, uint8_t source = MC5_TIME_NTP, uint8_t err = 1)
{
    Mc5Time t;
    t.utc = utc;
    t.source = source;
    t.errSec = err;
    uint8_t b[16];
    const int n = mc5T18Encode(t, b, sizeof b);
    TEST_ASSERT_TRUE(n > 0);
    return Bytes(b, b + n);
}

// A time frame of another station, one second after 2027-01-15 08:00:00 UTC.
Bytes heardTime(uint32_t id = 500, const char *from = "DK5ZZ-1") { return mkFrame(MC5_T_TIME, from, id, false, 0, std::vector<uint16_t>(), timeBodyAt(1800000001u)); }

// Takes the next frame the radio would get; empty when there is none. A taken frame is handed back as sent.
Bytes takeSent(Ctx &c, uint32_t now)
{
    const Bytes f = take(c);
    if (!f.empty())
        ended(c, true, now);
    return f;
}

// True when a frame waits for the radio at some second within `ms` (an unsent one lives 30 s, then comes again).
bool pendingWithin(Solo &s, uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 1000)
    {
        s.advance(1000);
        if (pending(s.c))
            return true;
    }
    return false;
}

void test_time_is_off_by_default()
{
    Solo s;
    s.c.live = true;
    TEST_ASSERT_FALSE(timeOn(s.c));
    s.advance(120000);
    TEST_ASSERT_FALSE(pending(s.c));
    TEST_ASSERT_EQUAL_UINT32(0, s.c.liveCalls);
    radioIn(s.c, heardTime());
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(0, s.c.timeGot.size());   // off: not applied
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("time=off") != std::string::npos);
}

void test_time_sent_only_when_queue_is_empty()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);   // first frame due at once
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 11, false, 3, std::vector<uint16_t>(), proofBody(0x101, 1)));
    s.advance(10);   // the proof is relayed: the queue is not empty
    Bytes f = takeSent(s.c, s.now);
    bool ok;
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PROOF, decoded(f, ok).type);
    // the radio holds a relayed frame: nothing is queued next to it
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 12, false, 3, std::vector<uint16_t>(), proofBody(0x102, 1)));
    s.advance(1200);
    f = take(s.c);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PROOF, decoded(f, ok).type);
    s.advance(1200);
    TEST_ASSERT_EQUAL_UINT32(0, s.c.airOut);
    TEST_ASSERT_EQUAL_UINT32(f.size(), take(s.c).size());   // still the same one, no time frame behind it
    ended(s.c, true, s.now);
    TEST_ASSERT_FALSE(pending(s.c));   // nothing was queued while the proof waited
    s.advance(1200);   // empty now: the time frame is queued
    f = takeSent(s.c, s.now);
    const Mc5Frame t = decoded(f, ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_TIME, t.type);
    TEST_ASSERT_FALSE(t.targeted);
    TEST_ASSERT_EQUAL_UINT8(0, t.hop);
    TEST_ASSERT_EQUAL_UINT8(0, t.prio);
    TEST_ASSERT_EQUAL_UINT8(0, t.relayCount);
    TEST_ASSERT_EQUAL_STRING("DK5AA", t.call);
    TEST_ASSERT_EQUAL_UINT8(1, t.ssid);
    TEST_ASSERT_EQUAL_UINT32(0, t.id & 0xC00);
    TEST_ASSERT_EQUAL_UINT32(1, stats(s.c).sent);
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("time=on sent=1 heard=0 next=") != std::string::npos);
    TEST_ASSERT_FALSE(pendingWithin(s, MC5_TIME_EVERY_MS - 5000));   // the interval starts with the send
    TEST_ASSERT_TRUE(pendingWithin(s, MC5_TIME_SPREAD_MS + 10000));
}

void test_time_is_stamped_at_take_not_at_queue()
{
    Solo s;
    s.c.live = true;
    s.c.utcMs = 1800000000000ull;   // 08:00:00.000 UTC
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));
    s.c.utcMs = 1800000100499ull;   // 100.499 s later, when the radio comes
    Bytes f = take(s.c);
    bool ok;
    Mc5Frame t = decoded(f, ok);
    TEST_ASSERT_TRUE(ok);
    Mc5Time v;
    TEST_ASSERT_EQUAL_INT(0, mc5T18Decode(t.text, t.textLen, v));
    const uint32_t air = sim::airMs(f.size());
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((1800000100499ull + air + 500) / 1000), v.utc);   // the end of the send, rounded
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_NTP, v.source);
    TEST_ASSERT_EQUAL_UINT8(1, v.errSec);
    // handed back (channel busy): the next take stamps again, with the time of that moment
    ended(s.c, false, s.now);
    s.c.utcMs = 1800000200000ull;
    s.c.timeSrc = MC5_TIME_GPS;
    f = take(s.c);
    t = decoded(f, ok);
    TEST_ASSERT_EQUAL_INT(0, mc5T18Decode(t.text, t.textLen, v));
    TEST_ASSERT_EQUAL_UINT32((uint32_t)((1800000200000ull + air + 500) / 1000), v.utc);
    TEST_ASSERT_EQUAL_UINT8(MC5_TIME_GPS, v.source);
    ended(s.c, true, s.now);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_time_frame_of_another_node_suppresses_ours()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    radioIn(s.c, heardTime());
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(1, s.c.timeGot.size());
    TEST_ASSERT_EQUAL_STRING("DK5ZZ-1", s.c.timeFrom[0].c_str());
    TEST_ASSERT_EQUAL_UINT16(2027, s.c.timeGot[0].year);
    TEST_ASSERT_EQUAL_UINT16(1, s.c.timeGot[0].month);
    TEST_ASSERT_EQUAL_UINT16(15, s.c.timeGot[0].day);
    TEST_ASSERT_EQUAL_UINT16(8, s.c.timeGot[0].hour);
    TEST_ASSERT_EQUAL_UINT16(0, s.c.timeGot[0].minute);
    TEST_ASSERT_EQUAL_UINT16(1, s.c.timeGot[0].second);
    TEST_ASSERT_EQUAL_UINT32(0, stats(s.c).relayed + stats(s.c).relayDropped);
    TEST_ASSERT_FALSE(pendingWithin(s, MC5_TIME_EVERY_MS - 5000));   // quiet
    TEST_ASSERT_TRUE(pendingWithin(s, MC5_TIME_SPREAD_MS + 10000));
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("heard=1") != std::string::npos);
    // the same id again is not news
    radioIn(s.c, heardTime());
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(1, s.c.timeGot.size());
    // a damaged or unusable body is not applied and does not suppress
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 501, false, 0, std::vector<uint16_t>(), timeBodyAt(1800000001u, MC5_TIME_RTC)));
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 502, false, 0, std::vector<uint16_t>(), timeBodyAt(1800000001u, MC5_TIME_NTP, 255)));
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 503, false, 0, std::vector<uint16_t>(), Bytes(3, 0)));
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(1, s.c.timeGot.size());
    TEST_ASSERT_TRUE(pending(s.c));
}

void test_time_switched_off_neither_sends_nor_applies()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));   // queued, not taken
    timeSwitch(s.c, false, s.now, 0);
    TEST_ASSERT_FALSE(timeOn(s.c));
    TEST_ASSERT_FALSE(pending(s.c));   // an unsent time frame does not stay
    radioIn(s.c, heardTime());
    TEST_ASSERT_FALSE(pendingWithin(s, 2 * MC5_TIME_EVERY_MS));
    TEST_ASSERT_EQUAL_UINT32(0, s.c.timeGot.size());
    // on again: first frame within 30 s
    timeSwitch(s.c, true, s.now, 29999);
    s.advance(31000);
    TEST_ASSERT_TRUE(pending(s.c));
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_time_source_lost_between_queue_and_take()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));
    s.c.live = false;
    TEST_ASSERT_EQUAL_UINT32(0, take(s.c).size());   // dropped, never with an old time
    TEST_ASSERT_FALSE(pending(s.c));                 // and the queue is not blocked
    s.c.live = true;
    TEST_ASSERT_FALSE(pendingWithin(s, 50000));      // no hurry, but not a whole interval either: again after a minute
    TEST_ASSERT_TRUE(pendingWithin(s, 15000));
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_time_no_source_no_frame_and_cheap()
{
    Solo s;
    s.c.live = false;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(10000);
    TEST_ASSERT_FALSE(pending(s.c));
    TEST_ASSERT_TRUE(s.c.liveCalls >= 5 && s.c.liveCalls <= 11);   // about once per second, not every pass
    s.c.live = true;   // not rescheduled: sent as soon as a source exists
    s.advance(1100);
    TEST_ASSERT_TRUE(pending(s.c));
}

void test_time_clock_set_by_a_frame_never_sends()
{
    // A clock that timeIn() (cetApplyReceived) set has rank {CET}: the glue's liveTime() says false for it, so the core never queues.
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));
    TEST_ASSERT_TRUE(take(s.c).size() > 0);
    ended(s.c, true, s.now);
    s.c.live = false;   // the source of this node is a received frame from now on
    radioIn(s.c, heardTime());
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(1, s.c.timeGot.size());
    TEST_ASSERT_FALSE(pendingWithin(s, 60 * 60000));
    TEST_ASSERT_EQUAL_UINT32(1, stats(s.c).sent);
}

// A station with a wrong time neither silences a node with a live source nor takes its waiting frame away; an agreeing one does both.
void test_time_wrong_time_does_not_silence()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));
    const uint32_t own = (uint32_t)(s.c.utcMs / 1000);
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 600, false, 0, std::vector<uint16_t>(), timeBodyAt(own + 4)));
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 601, false, 0, std::vector<uint16_t>(), timeBodyAt(own - 4)));
    s.advance(10);
    TEST_ASSERT_TRUE(pending(s.c));
    TEST_ASSERT_EQUAL_UINT32(2, s.c.timeGot.size());   // the gate of the clock decides about them, not this code
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-2", 602, false, 0, std::vector<uint16_t>(), timeBodyAt(own - 3)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));
    unsigned sent = 0;
    for (uint32_t i = 0; i < 60; i++)
    {   // an hour with a wrong frame every minute
        radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 700 + i, false, 0, std::vector<uint16_t>(), timeBodyAt(own + 600)));
        for (int k = 0; k < 60; k++)
        {
            s.advance(1000);
            sent += !takeSent(s.c, s.now).empty();
        }
    }
    TEST_ASSERT_TRUE(sent >= 5 && sent <= 7);
}

void test_time_switched_off_while_the_radio_holds_the_frame()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(take(s.c).size() > 0);
    timeSwitch(s.c, false, s.now, 0);
    ended(s.c, false, s.now);   // the send failed
    TEST_ASSERT_EQUAL_UINT32(0, take(s.c).size());
    TEST_ASSERT_FALSE(pending(s.c));
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

// The frames of one regular sender can turn a clock back (three within the window of the gate), also when one is lost.
void test_time_interval_fits_the_backward_gate()
{
    TEST_ASSERT_TRUE(3u * (MC5_TIME_EVERY_MS + MC5_TIME_SPREAD_MS) <= (uint32_t)CET_BACKSTEP_WINDOW_MS);
    TEST_ASSERT_EQUAL_INT(3, CET_BACK_QUORUM);
    CetFilter f;
    cetFilterInit(&f);
    cetFilterNoteRef(&f);
    const uint32_t step = MC5_TIME_EVERY_MS + MC5_TIME_SPREAD_MS;
    TEST_ASSERT_EQUAL_INT(CET_V_BACK, cetFilterDecide(&f, -600, 0));
    TEST_ASSERT_EQUAL_INT(CET_V_BACK, cetFilterDecide(&f, -600, 2 * step));   // one lost
    TEST_ASSERT_EQUAL_INT(CET_V_QUORUM, cetFilterDecide(&f, -600, 3 * step));
}

void test_time_from_a_blocked_station_is_dropped()
{
    Solo s;
    s.c.live = true;
    s.c.blocked.insert("DK5ZZ");
    timeSwitch(s.c, true, s.now, 29000);
    radioIn(s.c, heardTime(500, "DK5ZZ-9"));
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(0, s.c.timeGot.size());
    s.advance(31000);
    TEST_ASSERT_TRUE(pending(s.c));   // did not suppress ours either
    TEST_ASSERT_TRUE(toStr(print(s.c)).find("heard=0") != std::string::npos);
}

void test_time_never_relayed_and_proof_unaffected()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 30000 - 1);
    radioIn(s.c, mkFrame(MC5_T_TIME, "DK5ZZ-1", 77, false, 3, std::vector<uint16_t>(), timeBodyAt(1800000001u)));
    s.advance(10);
    TEST_ASSERT_FALSE(pending(s.c));   // delivered, not repeated
    // proofs of others and of the app go on as before
    radioIn(s.c, mkFrame(MC5_T_PROOF, "DK5XX-1", 11, false, 3, std::vector<uint16_t>(), proofBody(0x101, 1)));
    s.advance(10);
    TEST_ASSERT_EQUAL_UINT32(1, framesOf(s.c, MC5_OP_PROOF_RX).size());
    bool ok;
    Bytes f = takeSent(s.c, s.now);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PROOF, decoded(f, ok).type);
    const Bytes proof = proofBody(0x321, 2);
    s.sendFrame(fProof(1, proof));
    f = take(s.c);
    const Mc5Frame p = decoded(f, ok);
    TEST_ASSERT_EQUAL_UINT8(MC5_T_PROOF, p.type);
    TEST_ASSERT_TRUE(Bytes(p.text, p.text + p.textLen) == proof);   // the body is not touched
    ended(s.c, true, s.now);
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_time_waits_for_a_running_transfer()
{
    World w({"DK5AA-1", "DK5BB-3"}, {true, true});
    w.net.link(0, 1);
    w.query();
    w.ctx[0].live = true;
    sim::Rng rng;
    rng.seed(91);
    w.app[0].start(1, MC5_K_IMAGE, 1, randomData(rng, 900), "DK5BB-3", "");
    w.net.phone(0, fProof(1, proofBody()));
    w.net.runFor(500);
    timeSwitch(w.ctx[0], true, w.net.now, 0);   // due at once, but the transfer is running
    TEST_ASSERT_TRUE(w.net.run(900000, [&] { return finalOf(w, 0, 1); }));
    for (size_t i = 0; i < w.net.air.size(); i++)
    {
        bool ok;
        TEST_ASSERT_TRUE(!(w.net.air[i].src == 0 && decoded(w.net.air[i].b, ok).type == MC5_T_TIME));
    }
    w.net.runFor(5000);
    unsigned times = 0;
    for (size_t i = 0; i < w.net.air.size(); i++)
    {
        bool ok;
        times += w.net.air[i].src == 0 && decoded(w.net.air[i].b, ok).type == MC5_T_TIME;
    }
    TEST_ASSERT_EQUAL_UINT32(1, times);   // after the transfer, once
    TEST_ASSERT_EQUAL_UINT32(1, w.ctx[1].timeGot.size() + (timeOn(w.ctx[1]) ? 0 : 1));   // node 1 has it off: not applied
    allChecksOk(w);
}

void test_time_listen_to_4_leaves_no_time_frame()
{
    Solo s;
    s.c.live = true;
    timeSwitch(s.c, true, s.now, 0);
    s.advance(1200);
    TEST_ASSERT_TRUE(pending(s.c));
    s.c.l5 = false;
    listenChanged(s.c);
    TEST_ASSERT_FALSE(pending(s.c));
    s.advance(5000);
    TEST_ASSERT_FALSE(pending(s.c));   // and nothing new while listening for 4
    TEST_ASSERT_EQUAL_INT(0, check(s.c));
}

void test_time_two_nodes_one_sends_the_other_hears()
{
    World w({"DK5AA-1", "DK5BB-3"}, {false, false});
    w.net.link(0, 1);
    for (int i = 0; i < 2; i++)
    {
        w.ctx[(size_t)i].live = true;
        timeSwitch(w.ctx[(size_t)i], true, w.net.now, i == 0 ? 100 : 20000);
    }
    w.net.runFor(15000);
    TEST_ASSERT_EQUAL_UINT32(1, w.ctx[0].airOut);
    TEST_ASSERT_EQUAL_UINT32(0, w.ctx[1].airOut);   // heard it, stays quiet
    TEST_ASSERT_EQUAL_UINT32(1, w.ctx[1].timeGot.size());
    TEST_ASSERT_EQUAL_UINT32(0, w.ctx[0].timeGot.size());   // never its own echo
    w.net.runFor(40 * 60000);
    TEST_ASSERT_TRUE(w.ctx[0].airOut + w.ctx[1].airOut >= 4 && w.ctx[0].airOut + w.ctx[1].airOut <= 6);   // one of both per interval
    allChecksOk(w);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_sizes_report);
    RUN_TEST(test_state_in_both_modes);
    RUN_TEST(test_text_with_priority_and_pieces);
    RUN_TEST(test_text_sent_again_is_one_message);
    RUN_TEST(test_text_with_a_missing_piece_is_refused);
    RUN_TEST(test_text_errors_exactly_once);
    RUN_TEST(test_text_priority_only_while_listening_to_5);
    RUN_TEST(test_every_error_reason);
    RUN_TEST(test_app_without_query);
    RUN_TEST(test_small_mtu);
    RUN_TEST(test_small_phone_buffers_and_answers_wait);
    RUN_TEST(test_proof_and_key_on_air_and_to_the_other_app);
    RUN_TEST(test_proof_and_key_limits);
    RUN_TEST(test_radio_ring_full_and_wrap);
    RUN_TEST(test_relays_first_three_tries_then_dropped);
    RUN_TEST(test_relay_rules_targeted_and_flooded);
    RUN_TEST(test_mesh_off_delivers_but_does_not_forward);
    RUN_TEST(test_listen_change_empties_the_radio_queue);
    RUN_TEST(test_app_gone_drops_the_unfinished_text);
    RUN_TEST(test_next_transfer_at_once_is_busy_not_bad_frame);
    RUN_TEST(test_dropped_transfer_frame_does_not_block_its_machine);
    RUN_TEST(test_answer_wait_starts_at_the_end_of_the_send);
    RUN_TEST(test_radio_never_free_ends_with_a_report);
    RUN_TEST(test_old_proof_is_dropped_and_told);
    RUN_TEST(test_proof_goes_first_within_limits);
    RUN_TEST(test_proof_priority_has_a_sliding_window);
    RUN_TEST(test_listen4_tells_about_a_waiting_proof_and_key);
    RUN_TEST(test_cancel_takes_the_waiting_frame_back);
    RUN_TEST(test_relayed_frame_does_not_move_the_own_transfer);
    RUN_TEST(test_radio_in_from_another_thread);
    RUN_TEST(test_direct_voice_and_file);
    RUN_TEST(test_25000_bytes_over_one_relay_with_the_real_hold);
    RUN_TEST(test_phone_out_false_for_a_while);
    RUN_TEST(test_blocked_sender_gets_nothing_delivered_and_offers_refused);
    RUN_TEST(test_relay_does_not_carry_a_blocked_station);
    RUN_TEST(test_phone_max_zero_ends_the_session);
    RUN_TEST(test_listen_to_4_in_the_middle);
    RUN_TEST(test_app_gone_incoming_stays_outgoing_times_out);
    RUN_TEST(test_full_app_queue_does_not_stop_the_machines);
    RUN_TEST(test_image_over_one_relay);
    RUN_TEST(test_time_is_off_by_default);
    RUN_TEST(test_time_sent_only_when_queue_is_empty);
    RUN_TEST(test_time_is_stamped_at_take_not_at_queue);
    RUN_TEST(test_time_frame_of_another_node_suppresses_ours);
    RUN_TEST(test_time_switched_off_neither_sends_nor_applies);
    RUN_TEST(test_time_source_lost_between_queue_and_take);
    RUN_TEST(test_time_no_source_no_frame_and_cheap);
    RUN_TEST(test_time_clock_set_by_a_frame_never_sends);
    RUN_TEST(test_time_wrong_time_does_not_silence);
    RUN_TEST(test_time_switched_off_while_the_radio_holds_the_frame);
    RUN_TEST(test_time_interval_fits_the_backward_gate);
    RUN_TEST(test_time_from_a_blocked_station_is_dropped);
    RUN_TEST(test_time_never_relayed_and_proof_unaffected);
    RUN_TEST(test_time_waits_for_a_running_transfer);
    RUN_TEST(test_time_listen_to_4_leaves_no_time_frame);
    RUN_TEST(test_time_two_nodes_one_sends_the_other_hears);
    RUN_TEST(test_random_inputs_with_invariants);
    return UNITY_END();
}
