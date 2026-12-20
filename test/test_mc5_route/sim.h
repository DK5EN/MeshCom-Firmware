// Host simulation for src/mc5_route.cpp (MC5-ROUTE-01): virtual nodes with the REAL codec and both REAL converters.
// A node sends a MeshCom 4 text frame; its MeshCom 5 copy is made as in mc5OnMc4TxStarted() (src/mc5_radio.cpp): mc5FromMc4 -> mc5Decode ->
// mc5RouteOnCopy -> mc5Encode. A receiver (MeshCom 5 only): mc5Decode -> mc5RouteOnRx -> mc5RoutePlain -> mc4FromMc5 -> duplicate check by id
// -> relay with the MeshCom 4 path extended -> copy again. Links are a directed matrix, losses are scripted by a callback.
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <nbr_matrix.h>
#include <mc4_from_mc5.h>
#include <mc5_codec.h>
#include <mc5_from_mc4.h>
#include <mc5_frames.h>
#include <mc5_route.h>
#include <pn_retry.h>

typedef std::vector<uint8_t> Bytes;

// The route module as the caller uses it. OLD_LOGIC: the module before the review (no `known`, no mc5RouteDropped), to show a test failing.
#ifdef OLD_LOGIC
#define MC5_ROUTE_CARRY_MS (3u * 60000u)
static inline Mc5RouteVerdict routeRx(Mc5RouteState &s, const Mc5Frame &f, const Mc5Station &own, bool, bool relayOn, uint32_t now)
{
    return mc5RouteOnRx(s, f, own, relayOn, now);
}
static inline void routeDropped(Mc5RouteState &, uint32_t) {}
#else
static inline Mc5RouteVerdict routeRx(Mc5RouteState &s, const Mc5Frame &f, const Mc5Station &own, bool known, bool relayOn, uint32_t now)
{
    return mc5RouteOnRx(s, f, own, known, relayOn, now);
}
static inline void routeDropped(Mc5RouteState &s, uint32_t id) { mc5RouteDropped(s, id); }
#endif

struct Net;

struct Shown { uint32_t id; std::string from, text; std::vector<uint16_t> relays; uint8_t type; bool targeted; };   // as received

struct Node
{
    Net *net;
    int idx;
    std::string call;           // "SIMA-1"
    Mc5Station st;
    Mc5RouteState rs;
    bool mesh = true, enabled = true;
    bool gateway = false;                   // an online gateway: sets the server flag on everything it transmits
    int relayDelay = 0;                     // a relay transmits after this many other frames were delivered (a queue in front of the radio)
    std::function<bool(uint32_t)> suppress; // true: the relay of this id is dropped before it goes out (mc5RouteDropped)
    NbrMatrix *nbr = nullptr;   // null: only the own callsign resolves; else the real matrix with every callsign of the net
    uint32_t gw, counter = 0;
    std::set<uint32_t> seen, shownCore;
    std::map<uint32_t, int> tx;             // MeshCom 5 transmissions by id
    std::vector<Shown> shown;               // messages displayed (once per message)
    std::set<unsigned> acked;               // counters of own messages acknowledged
    std::map<uint32_t, std::pair<std::string, std::string>> mine;   // core -> destination, text

    Node(Net *n, int i, const std::string &c);
    ~Node() { delete nbr; }
    Node(const Node &) = delete;
    uint32_t newId() { return ((uint32_t)(idx + 1) * 0x1357u << 12) | ((gw & 3u) << 10) | ++counter; }
    uint32_t send(const std::string &dest, const std::string &text, bool ackReq = true);
    void resend(uint32_t id, uint8_t k);
    void txMc4(const Bytes &mc4);
    void relayOut(const Bytes &mc4);
    void restart() { memset(&rs, 0, sizeof rs), seen.clear(); }
    void rx(const Bytes &air);
    void sendAck(const Mc5Frame &f);
    Bytes mc4Text(uint32_t id, const std::string &from, const std::string &dest, const std::string &payload, uint8_t hop);
    int txCount(uint32_t id) const { auto it = tx.find(id); return it == tx.end() ? 0 : it->second; }
};

struct TxRec { int node; uint32_t id; uint8_t type; bool targeted; uint8_t relays, hop; Bytes b; };

struct Deferred { int node; Bytes mc4; int wait; };   // a relay frame in the queue of its node

struct Net
{
    std::vector<Node *> n;
    bool link[20][20];
    uint32_t now = 100000;
    std::deque<std::pair<int, Bytes>> air;
    std::vector<Deferred> queue;
    std::vector<TxRec> log;
    std::function<bool(int src, int dst, const Bytes &)> lose;   // true: the frame is lost on this link
    bool unresolved = true;   // true: no neighbour matrix (every relay hash is unknown to a relay); false: the full matrix

    Net() { memset(link, 0, sizeof link); }
    ~Net() { for (Node *x : n) delete x; }
    Node &add(const std::string &call) { n.push_back(new Node(this, (int)n.size(), call)); return *n.back(); }
    void both(int a, int b) { link[a][b] = link[b][a] = true; }
    // Frames are delivered in order. A queued relay frame goes out after `wait` deliveries, or when nothing else is left.
    void run(int cap = 100000)
    {
        while (cap-- && (!air.empty() || !queue.empty()))
        {
            if (air.empty())
            {
                fire(0);
                continue;
            }
            std::pair<int, Bytes> a = air.front();
            air.pop_front();
            for (size_t d = 0; d < n.size(); d++)
                if (link[a.first][d] && !(lose && lose(a.first, (int)d, a.second)))
                    n[d]->rx(a.second);
            for (size_t q = 0; q < queue.size(); q++)
                if (queue[q].wait > 0)
                    queue[q].wait--;
            for (size_t q = 0; q < queue.size();)
                queue[q].wait == 0 ? fire(q) : (void)q++;
        }
    }
    void fire(size_t q);
    // every node transmitted every id at most once (the sender's own ids too: a repeat has another id)
    bool once() const
    {
        for (const Node *x : n)
            for (auto &t : x->tx)
                if (t.second > 1)
                    return false;
        return true;
    }
    // the matrix of every node knows every callsign (resolved relays) or none
    void finish()
    {
        if (unresolved)
            return;
        for (Node *x : n)
        {
            x->nbr = new NbrMatrix;
            nbrInit(*x->nbr, x->call.c_str(), 0);
            int at = 1;
            for (Node *y : n)
                if (y != x && at < NBR_MAX_ROWS)
                {
                    x->nbr->call[at] = nbrCallEncode(y->call.c_str());
                    x->nbr->row[at].flags = NBR_FLAG_USED;
                    at++;
                }
        }
    }
};

inline Node::Node(Net *nt, int i, const std::string &c) : net(nt), idx(i), call(c), gw((uint32_t)i * 7u + 1u)
{
    char b[10];
    uint8_t ss;
    mc5CallParse(c.c_str(), b, ss);
    memset(&st, 0, sizeof st);
    memcpy(st.call, b, sizeof st.call);
    st.ssid = ss;
    memset(&rs, 0, sizeof rs);
}

inline Bytes Node::mc4Text(uint32_t id, const std::string &from, const std::string &dest, const std::string &payload, uint8_t hop)
{
    Bytes m;
    m.push_back(':');
    for (int k = 0; k < 4; k++)
        m.push_back((uint8_t)(id >> (8 * k)));
    m.push_back((uint8_t)(0x10 | hop));
    m.insert(m.end(), from.begin(), from.end());
    m.push_back('>');
    m.insert(m.end(), dest.begin(), dest.end());
    m.push_back(':');
    m.insert(m.end(), payload.begin(), payload.end());
    m.push_back(0);
    for (int k = 0; k < 3; k++)
        m.push_back(0x20);   // the trailer is not read by mc5FromMc4
    return m;
}

inline uint32_t Node::send(const std::string &dest, const std::string &text, bool ackReq)
{
    const uint32_t id = newId();
    mine[pnRetryCore(id)] = std::make_pair(dest, text);
    seen.insert(id);
    char tail[8] = "";
    if (ackReq)
        snprintf(tail, sizeof tail, "{%03u", (unsigned)(id & 0x3FF));
    txMc4(mc4Text(id, call, dest, text + tail, 7));
    return id;
}

inline void Node::resend(uint32_t id, uint8_t k)
{
    const uint32_t rid = pnRetryId(id, gw, k);
    auto &m = mine[pnRetryCore(id)];
    seen.insert(rid);
    char tail[8];
    snprintf(tail, sizeof tail, "{%03u", (unsigned)(id & 0x3FF));
    txMc4(mc4Text(rid, call, m.first, m.second + tail, 7));
}

// The MeshCom 5 copy of a MeshCom 4 frame going out, as mc5OnMc4TxStarted() makes it, then the route module.
inline void Node::txMc4(const Bytes &mc4)
{
    uint8_t b5[255], out[255], body[MC5_TEXT_MAX];
    const int n = mc5FromMc4(mc4.data(), mc4.size(), true, b5, sizeof b5);
    if (n <= 0)
        return;
    Mc5Frame f;
    if (mc5Decode(b5, (size_t)n, f))
        return;
    const uint32_t id = f.id;
    int m = -1;
    bool changed = mc5RouteOnCopy(rs, f, st, gw, enabled, net->now, body);
    if (gateway)
        f.server = true, changed = true;
    if (changed)
        m = mc5Encode(f, out, sizeof out);
    if (m <= 0)   // unchanged or not encodable: the copy goes as it was
        memcpy(out, b5, (size_t)n), m = n;
    tx[id]++;
    Mc5Frame g;
    mc5Decode(out, (size_t)m, g);
    net->log.push_back({idx, id, g.type, g.targeted, g.relayCount, g.hop, Bytes(out, out + m)});
    net->air.push_back(std::make_pair(idx, Bytes(out, out + m)));
}

// A relay frame (MeshCom 4) is made; it goes out now, or after the queue of this node, unless the node drops it.
inline void Node::relayOut(const Bytes &mc4)
{
    if (relayDelay > 0)
    {
        net->queue.push_back({idx, mc4, relayDelay});
        return;
    }
    uint32_t id = 0;
    for (int k = 0; k < 4; k++)
        id |= (uint32_t)mc4[(size_t)k + 1] << (8 * k);
    if (suppress && suppress(id))
        routeDropped(rs, id);
    else
        txMc4(mc4);
}

inline void Net::fire(size_t q)
{
    const Deferred d = queue[q];
    queue.erase(queue.begin() + (long)q);
    Node &x = *n[(size_t)d.node];
    const int keep = x.relayDelay;
    x.relayDelay = 0;
    x.relayOut(d.mc4);
    x.relayDelay = keep;
}

inline void Node::sendAck(const Mc5Frame &f)
{
    char to[16], pad[16];
    mc5CallFormat(f.call, f.ssid, to, sizeof to);
    snprintf(pad, sizeof pad, "%-9s", to);
    char pay[40];
    snprintf(pay, sizeof pay, "%s:ack%03u", pad, (unsigned)(f.id & 0x3FF));
    txMc4(mc4Text(newId(), call, to, pay, 7));
}

inline void Node::rx(const Bytes &air)
{
    Mc5Frame f;
    if (mc5Decode(air.data(), air.size(), f))
        return;
    const bool known = seen.count(f.id) != 0;
    const Mc5RouteVerdict v = routeRx(rs, f, st, known, mesh, net->now);
    Shown sh;
    sh.type = f.type;
    sh.targeted = f.targeted;
    for (uint8_t k = 0; k < f.relayCount && k < MC5_RELAYS_MAX; k++)
        sh.relays.push_back(f.relay[k]);
    if (mc5RoutePlain(f))
        return;
    Mc4Env env{nbr, call.c_str(), 0x83};
    Mc4Info info;
    uint8_t m4[256];
    const int n4 = mc4FromMc5(f, env, m4, 255, info);
    if (n4 <= 0)
        return;
    char from[16];
    mc5CallFormat(f.call, f.ssid, from, sizeof from);
    if (!strcmp(from, call.c_str()))
        return;   // an echo of an own frame
    seen.insert(f.id);
    const bool forMe = f.destKind == MC5_TO_CALL && f.destSsid == st.ssid && !strncmp(f.destName, st.call, sizeof st.call);
    if (forMe)
    {
        if (f.type == MC5_TEXT_ACK)
            acked.insert(f.ackNo);
        else if (f.type == MC5_TEXT && !known)
        {
            if (shownCore.insert(pnRetryCore(f.id)).second)
            {
                // the text as the MeshCom 4 frame has it: between the destination ':' and the NUL, without the ACK request tail
                const uint8_t *g = (const uint8_t *)memchr(m4 + 6, '>', (size_t)n4);
                const uint8_t *p = g ? (const uint8_t *)memchr(g, ':', (size_t)(m4 + n4 - g)) : nullptr;
                if (p)
                {
                    sh.id = f.id, sh.from = from, sh.text.assign((const char *)p + 1);
                    if (f.ackRequest && sh.text.size() >= 4)
                        sh.text.resize(sh.text.size() - 4);
                    shown.push_back(sh);
                }
            }
            if (f.ackRequest)
                sendAck(f);
        }
        return;
    }
    const bool relay = v == MC5_RR_FORWARD || (v == MC5_RR_NORMAL && !known && mesh && f.hop > 0);
    if (!relay)
        return;
    // MeshCom 4 relay: own callsign appended to the path, hop lowered
    Bytes r(m4, m4 + n4);
    size_t gt = 6;
    while (gt < r.size() && r[gt] != '>')
        gt++;
    if (gt >= r.size())
        return;
    const std::string add = "," + call;
    r.insert(r.begin() + (long)gt, add.begin(), add.end());
    if ((r[5] & 15) > 0)
        r[5]--;
    relayOut(r);
}
