// MC5-APP-01: host simulation of the whole MeshCom 5 transfer (sim.h): real Mc5XferTx, Mc5XferRx, Mc5Seen, mc5Relay and the codecs on
// a simulated half-duplex channel with loss and collisions, fake apps on both sides. Eleven scenarios with many seeds, and one
// end-to-end frame test per type 16 to 23. Numbers are printed per scenario; the asserts are the properties of the format sheet.
#include <unity.h>

#include <algorithm>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim.h"

using namespace sim;

void setUp() {}
void tearDown() {}

namespace
{
// Developer switches: SIM_ONLY=s5 runs only the tests whose name contains it, SIM_SEED=n only that seed (with the full log), SIM_TRACE=1 every frame.
bool wantSeed(uint64_t seed)
{
    const char *e = getenv("SIM_SEED");
    return !e || (uint64_t)strtoull(e, nullptr, 10) == seed;
}
// SIM_SEEDS=n: n seeds per row instead of the built-in number (wider statistics, same code).
uint64_t nseeds(uint64_t def)
{
    const char *e = getenv("SIM_SEEDS");
    return e ? (uint64_t)strtoull(e, nullptr, 10) : def;
}
Sim *newSim()
{
    Sim *s = new Sim();
    s->echo = getenv("SIM_SEED") != nullptr;
    s->trace = getenv("SIM_TRACE") != nullptr;
    // SIM_MAC=fast: the short random wait of the first version; today: every frame of types 16 to 23 holds like a relay (4500 ms + 0..10 slots);
    // default: the proposed short holds (SIM_HT=base,slots for targeted frames, SIM_HF=base,slots for flooded ones)
    if (const char *m = getenv("SIM_MAC"))
        s->mac_mode = !strcmp(m, "fast") ? 0 : !strcmp(m, "today") ? 1 : 2;
    if (const char *h = getenv("SIM_HT"))
        sscanf(h, "%u,%u", &s->hold.tBase, &s->hold.tSlots);
    if (const char *h = getenv("SIM_HF"))
        sscanf(h, "%u,%u", &s->hold.fBase, &s->hold.fSlots);
    if (const char *h = getenv("SIM_NORMAL"))   // SIM_NORMAL=60,180: every node sends a normal message every 60 to 180 s
    {
        unsigned a = 0, b = 0;
        sscanf(h, "%u,%u", &a, &b);
        s->normalMinMs = a * 1000;
        s->normalMaxMs = b * 1000;
    }
    if (getenv("SIM_NORMAL_OLD"))   // the old rule, to see what the new one is for
        s->normalShares = false;
    return s;
}

// ---- aggregation ---------------------------------------------------------------------------------------------------------------
struct Agg
{
    std::string name;
    int runs = 0, ok = 0, violations = 0, notEnded = 0;
    bool expectOk = true;
    double durSum = 0, durMax = 0, endMax = 0, shareMax = 0, fpbSum = 0;
    std::map<std::string, int> ends;   // how the sender's app saw it end: state/reason, or "open"
    std::vector<uint64_t> badSeeds, hangSeeds;
    int falseFail = 0;   // sender told "failed" although the receiver's app holds the whole object and said done
    std::string firstBad;
    std::vector<std::string> badLog;
    double rate() const { return runs ? 100.0 * ok / runs : 0; }
};

void add(Agg &a, uint64_t seed, const Out &o, const Sim &s, bool expectOk = true)
{
    a.runs++;
    a.expectOk = expectOk;
    {
        char k[24];
        if (o.senderFinal)
            snprintf(k, sizeof k, "%u/%u", (unsigned)o.sState, (unsigned)o.sReason);
        else
            snprintf(k, sizeof k, "open");
        a.ends[k]++;
    }
    a.ok += o.ok;
    a.violations += o.violations;
    a.notEnded += !(o.ended && o.senderFinal);
    if (!(o.ended && o.senderFinal))
        a.hangSeeds.push_back(seed);
    a.falseFail += o.senderFinal && o.sState == MC5_X_FAILED && o.rxFinal && o.rState == MC5_X_DONE;
    a.durSum += o.durS;
    a.durMax = std::max(a.durMax, o.durS);
    a.endMax = std::max(a.endMax, o.endS);
    a.shareMax = std::max(a.shareMax, o.share);
    a.fpbSum += o.fpb;
    if ((expectOk && !o.ok) || o.violations || !o.ended)
    {
        a.badSeeds.push_back(seed);
        if (a.badSeeds.size() == 1)
        {
            char b[200];
            snprintf(b, sizeof b, "seed %llu: sender state=%u reason=%u, receiver state=%u reason=%u, ended=%d, %s", (unsigned long long)seed,
                     (unsigned)o.sState, (unsigned)o.sReason, (unsigned)o.rState, (unsigned)o.rReason, (int)o.ended, o.viol.c_str());
            a.firstBad = b;
            for (size_t i = s.lines.size() > 45 ? s.lines.size() - 45 : 0; i < s.lines.size(); i++)
                a.badLog.push_back(s.lines[i]);
        }
    }
}

void print(const Agg &a)
{
    char okbuf[40];
    if (a.expectOk)
        snprintf(okbuf, sizeof okbuf, "ok %3d/%3d (%5.1f%%)", a.ok, a.runs, a.rate());
    else
        snprintf(okbuf, sizeof okbuf, "runs %3d             ", a.runs);
    printf("  %-28s %s  dur avg %6.0f s max %6.0f s  ends max %6.0f s  share max %4.1f%%  frames/block %5.2f  violations %d  not-ended %d\n",
           a.name.c_str(), okbuf, a.runs ? a.durSum / a.runs : 0, a.durMax, a.endMax, 100.0 * a.shareMax, a.runs ? a.fpbSum / a.runs : 0,
           a.violations, a.notEnded);
    if (a.ends.size() > 1 || (!a.ends.empty() && a.ends.begin()->first != "3/0"))
    {
        printf("    sender ended (state/reason: runs):");
        for (std::map<std::string, int>::const_iterator it = a.ends.begin(); it != a.ends.end(); ++it)
            printf(" %s: %d", it->first.c_str(), it->second);
        printf("\n");
    }
    if (a.falseFail)
        printf("    sender told failed although the receiver app holds the object: %d\n", a.falseFail);
    if (!a.hangSeeds.empty())
    {
        printf("    NOT ENDED in time, seeds:");
        for (size_t i = 0; i < a.hangSeeds.size() && i < 12; i++)
            printf(" %llu", (unsigned long long)a.hangSeeds[i]);
        printf("\n");
    }
    if (!a.badSeeds.empty())
    {
        printf("    failing seeds:");
        for (size_t i = 0; i < a.badSeeds.size() && i < 12; i++)
            printf(" %llu", (unsigned long long)a.badSeeds[i]);
        printf("\n    first: %s\n", a.firstBad.c_str());
        for (size_t i = 0; i < a.badLog.size(); i++)
            printf("      | %s\n", a.badLog[i].c_str());
    }
}

// Bound for "ends in time": three times the ideal duration and 20 minutes. Ideal: per block one send and, with the firmware's CSMA wait of
// 4.5 s after every frame heard or sent, about 6 s for every node on the way (relays and sender), (relays + 1) x 6 s per block.
uint64_t capFor(int hopsCount, uint32_t size = 25000)
{
    const double blocks = size / 180.0 + 1;
    return (uint64_t)((3.0 * blocks * 6.0 * (hopsCount + 1) + 1200.0) * 1000.0);
}
const uint64_t MAXMS = capFor(5);

// Chain of `relays` relays, node 0 sends, the last node receives. lossPm on every link; one link may differ.
struct ChainCfg
{
    int relays = 0;
    unsigned lossPm = 0;
    int badLink = -1;          // link i-(i+1) with its own loss
    unsigned badLossPm = 0;
    uint32_t size = 25000;
    uint8_t blockLen = 180;
    uint64_t maxMs = 0;   // 0: capFor(relays, size)
};

void buildChain(Sim &s, const ChainCfg &c, uint64_t seed)
{
    s.init(c.relays + 2, seed, (seed & 1) != 0);
    for (int i = 0; i + 1 < s.n; i++)
        s.link(i, i + 1, i == c.badLink ? c.badLossPm : c.lossPm);
}

typedef std::function<void(Sim &)> Setup;

Out runChain(Agg &a, uint64_t seed, const ChainCfg &c, const Setup &extra = Setup(), bool expectOk = true)
{
    Sim *s = newSim();
    buildChain(*s, c, seed);
    const int dst = s->n - 1;
    s->addTransfer(0, dst, c.size, c.blockLen, (uint16_t)(1000 + seed), 200 + s->rng.below(500));
    if (extra)
        extra(*s);
    Out o = runTransfer(*s, 0, dst, c.maxMs ? c.maxMs : capFor(c.relays, c.size));
    add(a, seed, o, *s, expectOk);
    delete s;
    return o;
}

// The properties are checked after the whole scenario has run, so that one printout shows every row; endTest() then fails the test.
int g_bad = 0;
void expect(bool ok, const std::string &row, const char *msg)
{
    if (!ok)
    {
        printf("    EXPECTATION FAILED [%s]: %s\n", row.c_str(), msg);
        g_bad++;
    }
}
void endTest()
{
    const int bad = g_bad;
    g_bad = 0;
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, bad, "expectations failed, see the printout above");
}
void assertClean(const Agg &a, double minRatePct)
{
    expect(a.violations == 0, a.name, "content violation");
    expect(a.notEnded == 0, a.name, "a transfer did not end on both sides in time");
    expect(a.rate() >= minRatePct, a.name, "success rate too low");
}
} // namespace

// ================================================================================================================================
// Scenario 1: 25000 and 1 byte, direct and over 1, 2, 4 relays in a line, no loss
static void test_s1_clean()
{
    printf("\nS1 no loss (channel share: sum of airtime heard at the busiest node / duration)\n");
    const uint32_t sizes[2] = {25000, 1};
    const int relays[4] = {0, 1, 2, 4};
    for (int z = 0; z < 2; z++)
        for (int r = 0; r < 4; r++)
        {
            Agg a;
            char nm[40];
            snprintf(nm, sizeof nm, "%u B, %d relays", (unsigned)sizes[z], relays[r]);
            a.name = nm;
            for (uint64_t seed = 1; seed <= nseeds(6); seed++)
            {
                if (!wantSeed(seed))
                    continue;
                ChainCfg c;
                c.relays = relays[r];
                c.size = sizes[z];
                runChain(a, seed, c);
            }
            print(a);
            assertClean(a, 100.0);
            if (sizes[z] > 1000)
                expect(a.shareMax <= 0.50, a.name, "channel share above 50 %");
            if (sizes[z] > 1000 && relays[r] == 0)
                expect(a.durMax <= 420.0, a.name, "25,000 bytes direct take more than 7 minutes");
        }
    endTest();
}

// Scenario 2: 5 % loss per link, 0 to 4 relays
static void test_s2_loss5()
{
    printf("\nS2 5 %% loss per link, 25000 B, 24 seeds per row\n");
    for (int r = 0; r <= 4; r++)
    {
        if (getenv("SIM_RELAYS") && !strchr(getenv("SIM_RELAYS"), '0' + r))
            continue;   // SIM_RELAYS=24: only the rows with 2 and 4 relays
        Agg a;
        char nm[40];
        snprintf(nm, sizeof nm, "%d relays", r);
        a.name = nm;
        for (uint64_t seed = 1; seed <= nseeds(24); seed++)
        {
            if (!wantSeed(seed))
                continue;
            ChainCfg c;
            c.relays = r;
            c.lossPm = 50;
            runChain(a, seed, c);
        }
        print(a);
        assertClean(a, 98.0);
        expect(a.shareMax <= 0.50, a.name, "channel share above 50 %");
    }
    endTest();
}

// Scenario 3: 20 % loss on one link (the middle one), the others 5 % and 0 %
static void test_s3_loss20()
{
    printf("\nS3 one link with 20 %% loss, 24 seeds per row\n");
    const int relays[3] = {0, 2, 4};
    const unsigned others[2] = {0, 50};
    for (int z = 0; z < 2; z++)
        for (int r = 0; r < 3; r++)
        {
            if (relays[r] == 0 && others[z])
                continue;   // the one link is the bad one: same row as above
            Agg a;
            char nm[60];
            snprintf(nm, sizeof nm, "%d relays, others %u %%", relays[r], others[z] / 10);
            a.name = nm;
            for (uint64_t seed = 1; seed <= nseeds(24); seed++)
            {
                if (!wantSeed(seed))
                    continue;
                ChainCfg c;
                c.relays = relays[r];
                c.lossPm = others[z];
                c.badLink = relays[r] / 2;
                c.badLossPm = 200;
                runChain(a, seed, c);
            }
            print(a);
            // 98 % everywhere. The harshest row (4 relays, one link at 20 %, every other at 5 %) shows 98.5 % over 200 seeds
            // (SIM_SEEDS=200); one failed seed of 24 is 95.8 %, so its floor at the default seed count is 95 %.
            assertClean(a, others[z] && relays[r] == 4 ? 95.0 : 98.0);
            expect(a.shareMax <= 0.50, a.name, "channel share above 55 %");
        }
    endTest();
}

// Scenario 4: a mesh of 8 nodes at random places (connected, 3 to 5 links between sender and receiver), 5 % loss
static void test_s4_mesh8()
{
    printf("\nS4 mesh of 8 nodes, 5 %% loss per link, 30 seeds\n");
    Agg a;
    a.name = "mesh 8";
    for (uint64_t seed = 1; seed <= nseeds(30); seed++)
    {
        if (!wantSeed(seed))
            continue;
        Sim *s = newSim();
        for (uint64_t attempt = 0;; attempt++)
        {
            s->init(8, seed * 1000 + attempt, (seed & 1) != 0);
            double px[8], py[8];
            for (int i = 0; i < 8; i++)
            {
                px[i] = s->rng.below(10000) / 10000.0;
                py[i] = s->rng.below(10000) / 10000.0;
            }
            memset(s->hear, 0, sizeof s->hear);
            for (int i = 0; i < 8; i++)
                for (int j = i + 1; j < 8; j++)
                    if ((px[i] - px[j]) * (px[i] - px[j]) + (py[i] - py[j]) * (py[i] - py[j]) < 0.40 * 0.40)
                        s->link(i, j, 50);
            const int h = s->hops(0, 7);
            if (h >= 3 && h <= 5)
                break;
        }
        if (s->echo)
        {
            printf("topology (node: hears-from-it list), shortest way 0 to 7: %d links\n", s->hops(0, 7));
            for (int i = 0; i < 8; i++)
            {
                printf("  n%d:", i);
                for (int j = 0; j < 8; j++)
                    if (s->hear[i][j])
                        printf(" n%d", j);
                printf("\n");
            }
        }
        s->addTransfer(0, 7, 25000, 180, (uint16_t)(2000 + seed), 200 + s->rng.below(500));
        Out o = runTransfer(*s, 0, 7, MAXMS);
        add(a, seed, o, *s);
        delete s;
    }
    print(a);
    assertClean(a, 98.0);
    expect(a.shareMax <= 0.50, a.name, "channel share above 50 %");
    endTest();
}

// Scenario 5: the relay of the learned way disappears in the middle, another (longer) way exists
static void test_s5_relay_dies()
{
    printf("\nS5 a relay of the learned way dies at 40 %% of the blocks; the other way S-R3-R4-R5-D is one relay longer; 24 seeds per row\n");
    const unsigned losses[2] = {0, 50};
    for (int l = 0; l < 2; l++)
    {
        Agg a;
        char nm[40];
        snprintf(nm, sizeof nm, "relay dies, loss %u %%", losses[l] / 10);
        a.name = nm;
        unsigned changed = 0;
        for (uint64_t seed = 1; seed <= nseeds(24); seed++)
        {
            if (!wantSeed(seed))
                continue;
            Sim *s = newSim();
            s->init(7, seed, (seed & 1) != 0);   // 0 S, 1 R1, 2 R2, 3 R3, 4 R4, 5 R5, 6 D
            s->link(0, 1, losses[l]); s->link(1, 2, losses[l]); s->link(2, 6, losses[l]);
            s->link(0, 3, losses[l]); s->link(3, 4, losses[l]); s->link(4, 5, losses[l]); s->link(5, 6, losses[l]);
            s->addTransfer(0, 6, 25000, 180, (uint16_t)(3000 + seed), 200);
            bool fired = false;
            s->hook = [&](Sim &m) {
                if (fired || m.nd[6].ra.st.empty())
                    return;
                const Store &st = m.nd[6].ra.st.begin()->second;
                if (st.count() * 10 >= st.total * 4u && m.nd[0].tx.havePath && m.nd[0].tx.path.count == 2)
                {
                    fired = true;
                    m.killNode(m.nodeOfHash(m.nd[0].tx.path.hash[seed % 2]));   // one of the two relays of the learned way
                }
            };
            Out o = runTransfer(*s, 0, 6, capFor(3));
            add(a, seed, o, *s);
            changed += (fired && o.ok && s->nd[0].tx.path.count == 3);
            delete s;
        }
        print(a);
        printf("    %u transfers ended over the longer way\n", changed);
        assertClean(a, l ? 90.0 : 100.0);
    }
    endTest();
}

// Scenario 6: the receiver's node restarts in the middle (state lost, the app keeps its blocks)
static void test_s6_restart()
{
    printf("\nS6 receiver node restarts at 40 %%, app reconnects after 2 to 6 s; 24 seeds per row\n");
    const int relays[2] = {0, 2};
    const unsigned losses[2] = {0, 50};
    for (int l = 0; l < 2; l++)
        for (int r = 0; r < 2; r++)
        {
            Agg a;
            char nm[50];
            snprintf(nm, sizeof nm, "restart, %d relays, loss %u %%", relays[r], losses[l] / 10);
            a.name = nm;
            for (uint64_t seed = 1; seed <= nseeds(24); seed++)
            {
                if (!wantSeed(seed))
                    continue;
                ChainCfg c;
                c.relays = relays[r];
                c.lossPm = losses[l];
                runChain(a, seed, c, [&](Sim &s) {
                    const int dst = s.n - 1;
                    bool fired = false;
                    s.hook = [=](Sim &m) mutable {
                        if (fired || m.nd[dst].ra.st.empty())
                            return;
                        const Store &st = m.nd[dst].ra.st.begin()->second;
                        if (st.count() * 10 >= st.total * 4u)
                        {
                            fired = true;
                            m.restartNode(dst, m.rng.range(2000, 6000));
                        }
                    };
                });
            }
            print(a);
            assertClean(a, l ? 90.0 : 100.0);
        }
    endTest();
}

// Scenario 7: the receiver's app goes away for 60 s and comes back; or another app with an empty store takes over.
// A last row, 240 s (600 s over 2 relays) away, only to see what happens when the sender's own timeouts run out meanwhile (information, no success demanded).
static void test_s7_app_away()
{
    printf("\nS7 receiver app away at 40 %%, comes back (QUERY); 24 seeds per row\n");
    const int relays[2] = {0, 2};
    for (int l = 0; l < 3; l++)
        for (int emptyStore = 0; emptyStore < 2; emptyStore++)
            for (int r = 0; r < 2; r++)
            {
                const bool longAway = l == 2;
                if (longAway && emptyStore)
                    continue;
                Agg a;
                char nm[70];
                snprintf(nm, sizeof nm, "%s, %d relays, %s", emptyStore ? "empty store" : "same store", relays[r], longAway ? (relays[r] ? "600 s away, loss 0 %" : "240 s away, loss 0 %") : l ? "60 s away, loss 5 %" : "60 s away, loss 0 %");
                a.name = nm;
                for (uint64_t seed = 1; seed <= nseeds(24); seed++)
                {
                    if (!wantSeed(seed))
                        continue;
                    ChainCfg c;
                    c.relays = relays[r];
                    c.lossPm = l == 1 ? 50 : 0;
                    runChain(a, seed, c, [&](Sim &s) {
                        const int dst = s.n - 1;
                        bool fired = false;
                        s.hook = [=](Sim &m) mutable {
                            if (fired || m.nd[dst].ra.st.empty())
                                return;
                            const Store &st = m.nd[dst].ra.st.begin()->second;
                            if (st.count() * 10 >= st.total * 4u)
                            {
                                fired = true;
                                m.appAway(dst);
                                m.doAt(m.t + (longAway ? (relays[r] ? 600000 : 240000) : 60000), [=](Sim &mm) { mm.appBack(dst, emptyStore != 0); });
                            }
                        };
                    }, !longAway);
                }
                print(a);
                assertClean(a, longAway ? 0.0 : l ? 90.0 : 100.0);
            }
    endTest();
}

// Scenario 8: the "done" status is lost on its way, k times in a row (the first final status, then the answers to the probes)
static void test_s8_done_lost()
{
    printf("\nS8 \"done\" status lost k times, 2 relays, no other loss; 12 seeds each\n");
    const int ks[5] = {1, 3, 5, 6, 9};   // from 6 on the sender gives up (5 probes): information only
    for (int z = 0; z < 5; z++)
    {
        Agg a;
        char nm[40];
        snprintf(nm, sizeof nm, "done lost %d times", ks[z]);
        a.name = nm;
        for (uint64_t seed = 1; seed <= nseeds(12); seed++)
        {
            if (!wantSeed(seed))
                continue;
            ChainCfg c;
            c.relays = 2;
            c.size = 4000;
            int left = ks[z];
            const bool info = ks[z] > 5;
            runChain(a, seed, c, [&](Sim &s) {
                const int dst = s.n - 1;
                s.jam = [&left, dst](int from, const Wire &w) {
                    if (from != dst || w.type != MC5_T_STATUS)
                        return false;
                    Mc5Frame f;
                    Mc5Status st;
                    if (mc5Decode(w.b, w.len, f) != 0 || mc5T21Decode(f.text, f.textLen, st) != 0 || st.state != MC5_X_DONE || left <= 0)
                        return false;
                    left--;
                    return true;
                };
            }, !info);
        }
        print(a);
        assertClean(a, ks[z] > 5 ? 0.0 : 100.0);
    }
    endTest();
}

// Scenario 9: a second sender offers to the busy receiver; later one offers after the first one went silent
static void test_s9_second_sender()
{
    printf("\nS9 second sender offers while the first transfer runs; 5 %% loss, 12 seeds\n");
    Agg a;
    a.name = "first transfer unharmed";
    int refusedBusy = 0, runs = 0;
    for (uint64_t seed = 1; seed <= nseeds(12); seed++)
    {
        if (!wantSeed(seed))
            continue;
        Sim *s = newSim();
        s->init(4, seed, (seed & 1) != 0);   // 0 S, 1 R, 2 D, 3 X (second sender, a leaf next to D)
        s->link(0, 1, 50); s->link(1, 2, 50); s->link(3, 2, 50);
        s->addTransfer(0, 2, 12000, 180, (uint16_t)(4000 + seed), 200);
        s->addTransfer(3, 2, 3000, 180, (uint16_t)(4100 + seed), 120000 + s->rng.below(60000));
        Out o = runTransfer(*s, 0, 2, MAXMS);
        add(a, seed, o, *s);
        runs++;
        const SApp &x = s->nd[3].sa;
        if (x.gotFinal && x.finalState == MC5_X_REFUSED && x.finalReason == MC5_R_BUSY)
            refusedBusy++;
        else
        {
            printf("    seed %llu: second sender ended with state %u reason %u (expected refused, 2)\n", (unsigned long long)seed, (unsigned)x.finalState,
                   (unsigned)x.finalReason);
            if (refusedBusy + 1 == runs)
                dumpLog(*s, 30);
        }
        delete s;
    }
    print(a);
    printf("    second sender refused as busy: %d/%d\n", refusedBusy, runs);
    assertClean(a, 95.0);
    expect(runs == refusedBusy, a.name, "second sender not refused as busy");
    endTest();
}

// Scenario 10: cancel by the sender and by the receiver
static void test_s10_cancel()
{
    printf("\nS10 cancel at 30 %%, 24 seeds each\n");
    const int relays[2] = {0, 2};
    const unsigned loss[2] = {0, 50};
    for (int who = 0; who < 2; who++)
        for (int r = 0; r < 2; r++)
            for (int l = 0; l < 2; l++)
            {
                Agg a;
                char nm[60];
                snprintf(nm, sizeof nm, "%s cancels, %d relays, %u %%", who ? "receiver" : "sender", relays[r], loss[l] / 10);
                a.name = nm;
                int sCancelled = 0, rCancelled = 0, rTimeout = 0;
                double afterMax = 0;   // longest time from the cancel to the end on both sides
                for (uint64_t seed = 1; seed <= nseeds(24); seed++)
                {
                    if (!wantSeed(seed))
                        continue;
                    ChainCfg c;
                    c.relays = relays[r];
                    c.lossPm = loss[l];
                    Sim *s = newSim();
                    buildChain(*s, c, seed);
                    const int dst = s->n - 1;
                    s->addTransfer(0, dst, 25000, 180, (uint16_t)(5000 + seed), 200);
                    bool fired = false;
                    uint64_t tCancel = 0;
                    s->hook = [&](Sim &m) {
                        if (fired || m.nd[dst].ra.st.empty())
                            return;
                        const Store &st = m.nd[dst].ra.st.begin()->second;
                        if (st.count() * 10 >= st.total * 3u)
                        {
                            fired = true;
                            tCancel = m.t;
                            if (who)
                                m.cancelRx(dst);
                            else
                                m.cancelTx(0);
                        }
                    };
                    Out o = runTransfer(*s, 0, dst, MAXMS);
                    add(a, seed, o, *s, false);
                    afterMax = std::max(afterMax, o.endS - (double)(tCancel - s->nd[0].sa.tStart) / 1000.0);
                    const Node &sn = s->nd[0], &rn = s->nd[dst];
                    sCancelled += sn.sa.gotFinal && sn.sa.finalState == MC5_X_CANCELLED;
                    rCancelled += o.rxFinal && rn.ra.finalState == MC5_X_CANCELLED;
                    rTimeout += o.rxFinal && rn.ra.finalState == MC5_X_FAILED && rn.ra.finalReason == MC5_R_TIMEOUT;
                    delete s;
                }
                print(a);
                printf("    sender saw cancelled %d/24, receiver saw cancelled %d/24, receiver timed out %d/24, cancel to end at most %.0f s\n", sCancelled, rCancelled, rTimeout, afterMax);
                assertClean(a, 0.0);
                expect(sCancelled == 24, a.name, "sender not told cancelled");
                if (loss[l] == 0)
                    expect(rCancelled == 24, a.name, "receiver not told cancelled without loss");
                expect(afterMax < 11 * 60.0 + 300, a.name, "a cancelled transfer did not end within 10 min + margin after the cancel");
            }
    endTest();
}

// Scenario 11: no way, no app, sender blocked, wrong digest, size beyond the limit
static void test_s11_refusals()
{
    printf("\nS11 refusals and failures, 0 and 2 relays, no loss, 6 seeds each (expected sender state / reason)\n");
    struct Row { const char *name; int what; uint8_t state, reason; };
    const Row rows[4] = {{"no way", 0, MC5_X_FAILED, MC5_R_NO_PATH}, {"no app", 1, MC5_X_REFUSED, MC5_R_NO_APP},
                         {"sender blocked", 2, MC5_X_REFUSED, MC5_R_BLOCKED}, {"wrong digest", 3, MC5_X_FAILED, MC5_R_DIGEST}};
    const int relays[2] = {0, 2};
    for (int w = 0; w < 4; w++)
        for (int r = 0; r < 2; r++)
        {
            Agg a;
            char nm[60];
            snprintf(nm, sizeof nm, "%s, %d relays", rows[w].name, relays[r]);
            a.name = nm;
            int right = 0;
            for (uint64_t seed = 1; seed <= nseeds(6); seed++)
            {
                if (!wantSeed(seed))
                    continue;
                ChainCfg c;
                c.relays = relays[r];
                c.size = 2000;
                Sim *s = newSim();
                buildChain(*s, c, seed);
                const int dst = s->n - 1;
                if (rows[w].what == 0)
                    s->nd[dst].up = false;
                if (rows[w].what == 1)
                    s->nd[dst].appReady = false;
                if (rows[w].what == 2)
                    s->nd[dst].blocked.push_back(s->nd[0].me);
                s->addTransfer(0, dst, c.size, c.blockLen, (uint16_t)(6000 + seed), 200, rows[w].what == 3);
                Out o = runTransfer(*s, 0, dst, MAXMS);
                add(a, seed, o, *s, false);
                right += o.senderFinal && o.sState == rows[w].state && o.sReason == rows[w].reason;
                if (!(o.senderFinal && o.sState == rows[w].state && o.sReason == rows[w].reason) && right == 0)
                    printf("    seed %llu: sender ended state %u reason %u\n", (unsigned long long)seed, (unsigned)o.sState, (unsigned)o.sReason);
                delete s;
            }
            print(a);
            printf("    as expected: %d/6\n", right);
            assertClean(a, 0.0);
            expect(right == 6, a.name, "wrong final state or reason at the sender");
        }
    // not even started: size beyond the limit of the kind
    Sim *s = newSim();
    s->init(2, 1, false);
    s->link(0, 1, 0);
    Mc5Offer o;
    memset(&o, 0, sizeof o);
    o.to = s->nd[1].me;
    o.xid = 7;
    o.kind = MC5_K_VOICE;
    o.size = MC5_VOICE_MAX + 1;
    o.blockLen = 180;
    TEST_ASSERT_FALSE(mc5TxStart(s->nd[0].tx, o, airMs, 0));
    delete s;
    endTest();
}

// Scenario 12 (extra): other traffic on the channel. Every node floods a time frame (type 18) every 120 to 300 s; the transfer shares the channel.
static void test_s12_chatter()
{
    printf("\nS12 background traffic (type 18 flooded by every node every 120 to 300 s), 25000 B, 5 %% loss, 24 seeds per row\n");
    const int relays[3] = {0, 2, 4};
    for (int r = 0; r < 3; r++)
    {
        Agg a;
        char nm[40];
        snprintf(nm, sizeof nm, "chatter, %d relays", relays[r]);
        a.name = nm;
        for (uint64_t seed = 1; seed <= nseeds(24); seed++)
        {
            if (!wantSeed(seed))
                continue;
            ChainCfg c;
            c.relays = relays[r];
            c.lossPm = 50;
            runChain(a, seed, c, [&](Sim &s) {
                s.chatterMinMs = 120000;
                s.chatterMaxMs = 300000;
            });
        }
        print(a);
        assertClean(a, 90.0);
    }
    endTest();
}

// Scenario 13: normal messages next to a transfer. Every node sends a normal message (60 to 180 s apart, 0.5 to 0.9 s on the air, hold 3000 ms
// + 0..10 slots, age floor) while a 25,000 byte transfer runs; two more nodes sit next to the sender and the receiver and only chat. The wait of
// a normal message is measured from the time it was queued to the start of its transmission; once with a transfer running, once without.
namespace
{
double pct(std::vector<uint32_t> v, double p)
{
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    size_t i = (size_t)(p * (double)(v.size() - 1) + 0.5);
    return v[i] / 1000.0;
}
}
static void test_s13_normal()
{
    printf("\nS13 normal messages (every node every 60 to 180 s) next to a 25000 B transfer, 5 %% loss, waits in s from queued to on the air\n");
    const int relays[3] = {0, 2, 4};
    for (int r = 0; r < 3; r++)
    {
        Agg a;
        char nm[40];
        snprintf(nm, sizeof nm, "normal, %d relays", relays[r]);
        a.name = nm;
        std::vector<uint32_t> during, idle, texts;
        for (uint64_t seed = 1; seed <= nseeds(24); seed++)
        {
            if (!wantSeed(seed))
                continue;
            for (int xfer = 1; xfer >= 0; xfer--)
            {
                Sim *s = newSim();
                s->normalMinMs = 60000;
                s->normalMaxMs = 180000;
                const int chain = relays[r] + 2;
                s->init(chain + 2, seed, (seed & 1) != 0);
                for (int i = 0; i + 1 < chain; i++)
                    s->link(i, i + 1, 50);
                s->link(chain, 0, 50);           // a node next to the sender
                s->link(chain + 1, chain - 1, 50);   // a node next to the receiver
                if (xfer)
                {
                    s->addTransfer(0, chain - 1, 25000, 180, (uint16_t)(1000 + seed), 200 + s->rng.below(500));
                    Out o = runTransfer(*s, 0, chain - 1, capFor(relays[r], 25000));
                    add(a, seed, o, *s);
                }
                else
                    s->run(3000000, [](const Sim &) { return false; });
                for (size_t k = 0; k < s->normalWaits.size(); k++)
                {
                    if (s->normalWaits[k].xfer && s->normalWaits[k].text)
                        texts.push_back(s->normalWaits[k].ms);
                    (s->normalWaits[k].xfer ? during : idle).push_back(s->normalWaits[k].ms);
                }
                delete s;
            }
        }
        print(a);
        printf("    normal messages  during a transfer: n %4u  median %5.1f  95%% %5.1f  max %5.1f s ; without: n %4u  median %5.1f  95%% %5.1f  max %5.1f s\n",
               (unsigned)during.size(), pct(during, 0.5), pct(during, 0.95), pct(during, 1.0), (unsigned)idle.size(), pct(idle, 0.5), pct(idle, 0.95), pct(idle, 1.0));
        assertClean(a, 95.0);
        expect(pct(during, 0.95) <= 15.0, a.name, "normal messages during a transfer wait more than 15 s at 95 %");
        expect(pct(texts, 1.0) <= 30.0, a.name, "a text during a transfer waited more than 30 s");
        expect(pct(during, 1.0) <= 45.0, a.name, "a relay, position or heartbeat during a transfer waited more than 45 s");
    }
    endTest();
}

// ================================================================================================================================
// One end-to-end test per frame type 16 to 23: body encoder, mc5Encode, mc5Decode, body decoder, same content, largest body, at most 255 bytes.
namespace
{
Mc5Station st9(const char *call, uint8_t ssid)
{
    Mc5Station s;
    memset(&s, 0, sizeof s);
    strncpy(s.call, call, 9);
    s.ssid = ssid;
    return s;
}
Mc5Path path15(uint16_t base)
{
    Mc5Path p;
    memset(&p, 0, sizeof p);
    p.count = MC5_RELAYS_MAX;
    for (int i = 0; i < MC5_RELAYS_MAX; i++)
        p.hash[i] = (uint16_t)(base + 0x1111 * i);
    return p;
}

// Frame with the longest header: 9 character sender, SSID 110, 15 relays, priority 3.
size_t frameTrip(uint8_t type, const uint8_t *body, size_t blen, bool targeted, uint8_t *wire, Mc5Frame &back)
{
    Mc5Frame f;
    memset(&f, 0, sizeof f);
    f.type = type;
    strcpy(f.call, "SENDER123");
    f.ssid = 110;
    f.id = 0xDEADBEEFu;
    f.targeted = targeted;
    f.hop = targeted ? 15 : 7;
    f.prio = 3;
    f.relayCount = MC5_RELAYS_MAX;
    for (int i = 0; i < MC5_RELAYS_MAX; i++)
        f.relay[i] = (uint16_t)(0xA000 + i);
    f.text = body;
    f.textLen = (uint8_t)blen;
    const int n = mc5Encode(f, wire, MC5_FRAME_MAX);
    TEST_ASSERT_TRUE_MESSAGE(n > 0 && n <= 255, "frame does not fit 255 bytes or does not encode");
    TEST_ASSERT_EQUAL_INT(0, mc5Decode(wire, (size_t)n, back));
    TEST_ASSERT_EQUAL_UINT8(type, back.type);
    TEST_ASSERT_EQUAL_STRING("SENDER123", back.call);
    TEST_ASSERT_EQUAL_UINT8(110, back.ssid);
    TEST_ASSERT_EQUAL_UINT32(0xDEADBEEFu, back.id);
    TEST_ASSERT_EQUAL_UINT8(targeted, back.targeted);
    TEST_ASSERT_EQUAL_UINT8(MC5_RELAYS_MAX, back.relayCount);
    TEST_ASSERT_EQUAL_UINT16(0xA000 + 14, back.relay[14]);
    TEST_ASSERT_EQUAL_UINT8(blen, back.textLen);
    TEST_ASSERT_EQUAL_MEMORY(body, back.text, blen);
    return (size_t)n;
}

template <typename T, int (*ENC)(const T &, uint8_t *, size_t), int (*DEC)(const uint8_t *, size_t, T &)>
void trip(uint8_t type, const T &v, size_t expectBody)
{
    uint8_t body[MC5_TEXT_MAX];
    const int bl = ENC(v, body, sizeof body);
    TEST_ASSERT_TRUE_MESSAGE(bl > 0, "body encoder");
    TEST_ASSERT_EQUAL_UINT32(expectBody, (uint32_t)bl);
    for (int targeted = 0; targeted < 2; targeted++)
    {
        uint8_t wire[MC5_FRAME_MAX];
        Mc5Frame back;
        const size_t n = frameTrip(type, body, (size_t)bl, targeted != 0, wire, back);
        T w;
        TEST_ASSERT_EQUAL_INT(0, DEC(back.text, back.textLen, w));
        uint8_t again[MC5_TEXT_MAX];
        const int al = ENC(w, again, sizeof again);   // same content: it encodes to the same bytes
        TEST_ASSERT_EQUAL_INT(bl, al);
        TEST_ASSERT_EQUAL_MEMORY(body, again, (size_t)bl);
        printf("  type %u: body %3d bytes, frame %3u bytes (%s)\n", (unsigned)type, bl, (unsigned)n, targeted ? "targeted, 15 relays" : "flooded, 15 relays");
    }
}
} // namespace

static void test_e2e_types()
{
    printf("\nE2E per type, longest header (9 character sender, 15 relays)\n");
    const Mc5Station to = st9("RECEIVER9", 110);
    {
        Mc5PathAck v;
        memset(&v, 0, sizeof v);
        v.to = to;
        v.rej = true;
        v.ackNo = 999;
        v.path = path15(0x100);
        trip<Mc5PathAck, mc5T16Encode, mc5T16Decode>(16, v, 10 + 1 + 2 + 31);
    }
    {
        uint8_t text[MC5_TEXT_MAX];
        for (size_t i = 0; i < sizeof text; i++)
            text[i] = (uint8_t)(0x20 + i % 90);
        Mc5TextPath v;
        memset(&v, 0, sizeof v);
        v.to = to;
        v.ackRequest = true;
        v.textKind = 3;
        v.back = path15(0x200);
        v.text = text;
        v.textLen = (uint8_t)(MC5_TEXT_MAX - (10 + 1 + 31));
        trip<Mc5TextPath, mc5T17Encode, mc5T17Decode>(17, v, MC5_TEXT_MAX);
    }
    {
        Mc5Time v;
        memset(&v, 0, sizeof v);
        v.utc = 0xFFFFFFFFu;
        v.source = MC5_TIME_RTC;
        v.errSec = 255;
        trip<Mc5Time, mc5T18Encode, mc5T18Decode>(18, v, 6);
    }
    {
        Mc5Offer v;
        memset(&v, 0, sizeof v);
        v.to = to;
        v.xid = 65535;
        v.kind = MC5_K_FILE;
        v.format = 255;
        v.size = MC5_FILE_MAX;
        v.blockLen = 180;
        memcpy(v.digest, "\x01\x23\x45\x67\x89\xAB\xCD\xEF", 8);
        v.hasBack = true;
        v.back = path15(0x300);
        for (int i = 0; i < MC5_NAME_MAX; i++)
            v.name[i] = (char)('a' + i % 26);
        trip<Mc5Offer, mc5T19Encode, mc5T19Decode>(19, v, 10 + 2 + 1 + 1 + 3 + 1 + 8 + 1 + 31 + 40);
    }
    {
        uint8_t data[MC5_BLOCK_MAX];
        for (size_t i = 0; i < sizeof data; i++)
            data[i] = (uint8_t)(i * 7 + 3);
        Mc5Block v;
        memset(&v, 0, sizeof v);
        v.to = to;
        v.xid = 65535;
        v.index = 254;
        v.poll = true;
        v.data = data;
        v.len = MC5_BLOCK_MAX;
        trip<Mc5Block, mc5T20Encode, mc5T20Decode>(20, v, 10 + 2 + 1 + 1 + 180);
    }
    {
        Mc5Status v;
        memset(&v, 0, sizeof v);
        v.to = to;
        v.xid = 4242;
        v.state = MC5_X_PROGRESS;
        v.reason = MC5_R_NONE;
        v.mapLen = 32;
        for (int i = 0; i < 32; i++)
            v.map[i] = (uint8_t)(0xA5 ^ i);
        v.map[31] &= 0xFE;   // the bit for block 255 is never set
        v.map[31] |= 0x02;
        v.hasPath = true;
        v.path = path15(0x400);
        trip<Mc5Status, mc5T21Encode, mc5T21Decode>(21, v, 10 + 2 + 1 + 1 + 1 + 31 + 32);
    }
    {
        Mc5Proof v;
        memset(&v, 0, sizeof v);
        memcpy(v.keyId, "\xAA\xBB\xCC\xDD", 4);
        v.utc = 1766000000u;
        v.count = MC5_PROOF_MAX;
        for (int i = 0; i < MC5_PROOF_MAX; i++)
        {
            v.entry[i].id = (uint32_t)(0x12345600u + i * 0x1000) & MC5_ID_MASK;
            for (int k = 0; k < 8; k++)
                v.entry[i].hash[k] = (uint8_t)(i * 8 + k);
        }
        for (int i = 0; i < 64; i++)
            v.sig[i] = (uint8_t)(255 - i);
        trip<Mc5Proof, mc5T22Encode, mc5T22Decode>(22, v, 4 + 4 + 1 + 12 * MC5_PROOF_MAX + 64);
    }
    {
        Mc5Key v;
        memset(&v, 0, sizeof v);
        v.revoke = true;
        v.created = 1766000000u;
        for (int i = 0; i < 32; i++)
            v.pub[i] = (uint8_t)(i * 3);
        for (int i = 0; i < 64; i++)
            v.sig[i] = (uint8_t)(i * 5);
        trip<Mc5Key, mc5T23Encode, mc5T23Decode>(23, v, 1 + 4 + 32 + 64);
    }
}

// Debug aid: SIM_DEBUG=relays,lossPermille,seed[,size] runs one chain transfer and prints every frame.
static int debugRun(const char *spec)
{
    unsigned relays = 0, loss = 0, size = 25000;
    unsigned long long seed = 1;
    sscanf(spec, "%u,%u,%llu,%u", &relays, &loss, &seed, &size);
    ChainCfg c;
    c.relays = (int)relays;
    c.lossPm = loss;
    c.size = size;
    Sim *s = newSim();
    buildChain(*s, c, seed);
    s->echo = true;
    s->trace = getenv("SIM_TRACE") != nullptr;
    s->addTransfer(0, s->n - 1, c.size, c.blockLen, (uint16_t)(1000 + seed), 200 + s->rng.below(500));
    Out o = runTransfer(*s, 0, s->n - 1, MAXMS);
    printf("ok=%d sender %u/%u receiver %u/%u dur %.1f s violations %d%s\n", (int)o.ok, (unsigned)o.sState, (unsigned)o.sReason, (unsigned)o.rState,
           (unsigned)o.rReason, o.durS, o.violations, o.viol.c_str());
    const Mc5XferTx &t = s->nd[0].tx;
    printf("tx: phase %u total %u tries %u offers %u floods %u winLeft %u cursor %u pollIdx %u havePath %d needAsked %d cache idx %u/%u len %u/%u tNext %d tDeadline %d now %d\n",
           (unsigned)t.phase, (unsigned)t.total, (unsigned)t.tries, (unsigned)t.offers, (unsigned)t.floods, (unsigned)t.winLeft, (unsigned)t.cursor,
           (unsigned)t.pollIdx, (int)t.havePath, (int)t.needAsked, (unsigned)t.cacheIdx[0], (unsigned)t.cacheIdx[1], (unsigned)t.cacheLen[0],
           (unsigned)t.cacheLen[1], (int)(t.tNext - s->now32()), (int)(t.tDeadline - s->now32()), 0);
    printf("tx map:");
    for (int i = 0; i < 32; i++)
        printf(" %02x", t.map[i]);
    printf("\n");
    delete s;
    return 0;
}

int main(int, char **)
{
    if (getenv("SIM_DEBUG"))
        return debugRun(getenv("SIM_DEBUG"));
    UNITY_BEGIN();
    const char *only = getenv("SIM_ONLY");
#define RUN(t) \
    if (!only || strstr(#t, only)) \
    RUN_TEST(t)
    RUN(test_e2e_types);
    RUN(test_s1_clean);
    RUN(test_s2_loss5);
    RUN(test_s3_loss20);
    RUN(test_s4_mesh8);
    RUN(test_s5_relay_dies);
    RUN(test_s6_restart);
    RUN(test_s7_app_away);
    RUN(test_s8_done_lost);
    RUN(test_s9_second_sender);
    RUN(test_s10_cancel);
    RUN(test_s11_refusals);
    RUN(test_s12_chatter);
    RUN(test_s13_normal);
    return UNITY_END();
}
