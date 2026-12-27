#include "air.h"

#include <cmath>
#include <cstdio>
#include <string>

#include "backend/loraham/loraham_airtime.h"  // the bridge's time-on-air formula

namespace air {

namespace {

uint64_t mix(uint64_t x) {  // splitmix64 finalizer
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

bool same_channel(const extradio::RadioConfig& a, const extradio::RadioConfig& b) {
    // A LoRa receiver hears a sender up to a quarter of the bandwidth off its own frequency.
    const uint32_t off = a.freq_hz > b.freq_hz ? a.freq_hz - b.freq_hz : b.freq_hz - a.freq_hz;
    return off <= a.bw_hz / 4 && a.bw_hz == b.bw_hz && a.sf == b.sf &&
           a.sync_word == b.sync_word;
}

std::string hex(const std::vector<uint8_t>& d) {
    static const char digits[] = "0123456789abcdef";
    std::string s;
    s.reserve(d.size() * 2);
    for (uint8_t b : d) { s += digits[b >> 4]; s += digits[b & 15]; }
    return s;
}

}  // namespace

uint64_t time_on_air_us(const extradio::RadioConfig& cfg, size_t len) {
    return static_cast<uint64_t>(std::llround(mebridge::loraham::airtime_ms(cfg, len) * 1000.0));
}

uint64_t symbol_us(const extradio::RadioConfig& cfg) {
    return static_cast<uint64_t>(std::llround(std::ldexp(1e6, cfg.sf) / cfg.bw_hz));
}

Air::Air(const Layout& layout, std::ostream* log)
    : layout_(layout), log_(log), nodes_(layout.nodes.size()) {}

void Air::line(uint64_t now_us, const char* word, const std::string& rest) {
    if (log_) *log_ << now_us << ' ' << word << ' ' << rest << '\n';
}

bool Air::lost_by_seed(uint64_t serial, int to, double loss) const {
    if (loss <= 0) return false;
    const uint64_t h = mix(mix(layout_.seed) ^ mix(serial * layout_.nodes.size() + to));
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0) < loss;
}

void Air::node_up(int node, const extradio::RadioConfig& cfg, uint64_t now_us) {
    Node& me = nodes_[node];
    std::vector<Arrival> heard;  // of what was arriving, the frames sent on a channel it hears now
    for (const Arrival& a : me.arrivals) {
        if (same_channel(a.cfg, cfg)) heard.push_back(a);
        else line(now_us, "LOST", layout_.nodes[node] + " #" + std::to_string(a.serial) + " from=" +
                                      layout_.nodes[a.from] + " why=retuned");
    }
    me.arrivals = heard;
    me.up = true;
    me.cfg = cfg;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "freq=%u bw=%u sf=%u cr=4/%u sync=0x%x preamble=%u",
                  cfg.freq_hz, cfg.bw_hz, cfg.sf, cfg.cr_denom, cfg.sync_word, cfg.preamble);
    line(now_us, "UP", layout_.nodes[node] + ' ' + buf);
}

void Air::node_down(int node, uint64_t now_us) {
    if (!nodes_[node].up) return;
    nodes_[node].up = false;
    for (Arrival& a : nodes_[node].arrivals)  // lost, also when the node is back before the frame ends
        if (a.why == Why::None) a.why = Why::Down;
    line(now_us, "DOWN", layout_.nodes[node]);
}

bool Air::tx(int node, const uint8_t* data, size_t len, uint64_t now_us) {
    Node& me = nodes_[node];
    const std::string& name = layout_.nodes[node];
    advance(now_us);  // first everything that ended before this frame begins
    if (!me.up) return false;
    if (me.tx_until > now_us) {  // its own last frame is still on the air
        line(now_us, "BUSY", name + " len=" + std::to_string(len) + " hears=own");
        return false;
    }
    const uint64_t cad_us = kCadSymbols * symbol_us(me.cfg);
    for (const Arrival& a : me.arrivals) {
        if (a.t0 + cad_us <= now_us && now_us < a.t1) {
            line(now_us, "BUSY", name + " len=" + std::to_string(len) + " hears=#" +
                                     std::to_string(a.serial));
            return false;
        }
    }

    const uint64_t serial = next_serial_++;
    const uint64_t toa = time_on_air_us(me.cfg, len);
    auto frame = std::make_shared<const std::vector<uint8_t>>(data, data + len);
    line(now_us, "TX", name + " #" + std::to_string(serial) + " len=" + std::to_string(len) +
                           " toa_us=" + std::to_string(toa) + " hex=" + hex(*frame));

    // While it sends, this node is deaf to what is arriving.
    me.tx_until = now_us + toa;
    for (Arrival& a : me.arrivals)
        if (a.t1 > now_us && a.t0 < me.tx_until && a.why == Why::None) a.why = Why::Sending;
    events_[{now_us + toa, next_order_++}] = Event{false, node, serial};

    for (int to = 0; to < layout_.size(); ++to) {
        const Link& link = layout_.link(node, to);
        Node& rx = nodes_[to];
        if (to == node || !link.heard || !rx.up || !same_channel(me.cfg, rx.cfg)) continue;
        Arrival a{serial, node, now_us + link.delay_us, now_us + link.delay_us + toa, Why::None,
                  frame, me.cfg};
        if (lost_by_seed(serial, to, link.loss)) a.why = Why::Loss;
        if (rx.tx_until > a.t0) a.why = Why::Sending;
        for (Arrival& other : rx.arrivals) {
            if (other.t1 > a.t0 && other.t0 < a.t1) {  // both on the air at this receiver
                // The receiver stays with the one that began first (same time: sent first).
                Arrival& first = other.t0 <= a.t0 ? other : a;
                Arrival& later = other.t0 <= a.t0 ? a : other;
                const int margin = layout_.link(first.from, to).rssi_cdbm -
                                   layout_.link(later.from, to).rssi_cdbm;
                if (first.why == Why::None && margin < kCaptureCdb) first.why = Why::Collision;
                if (later.why == Why::None) later.why = Why::Collision;
            }
        }
        rx.arrivals.push_back(a);
        events_[{a.t1, next_order_++}] = Event{true, to, serial};
    }
    return true;
}

uint64_t Air::next_event_us() const {
    return events_.empty() ? kNever : events_.begin()->first.first;
}

uint64_t Air::shortest_frame_us() const {
    uint64_t shortest = kNever;
    for (const Node& n : nodes_) {
        if (!n.up) continue;
        extradio::RadioConfig least = n.cfg;
        least.preamble = 0;  // less than any radio sends
        least.cr_denom = 5;
        least.crc = 0;
        shortest = std::min(shortest, time_on_air_us(least, 0));
    }
    return shortest;
}

void Air::advance(uint64_t now_us) {
    static const char* const kWhy[] = {"", "loss", "collision", "sending", "down"};
    while (!events_.empty() && events_.begin()->first.first <= now_us) {
        const uint64_t t = events_.begin()->first.first;
        const Event ev = events_.begin()->second;
        events_.erase(events_.begin());
        if (!ev.is_arrival) {
            if (sink_) sink_->on_tx_done(ev.node);
            continue;
        }
        Node& rx = nodes_[ev.node];
        for (size_t i = 0; i < rx.arrivals.size(); ++i) {
            if (rx.arrivals[i].serial != ev.serial) continue;
            Arrival a = rx.arrivals[i];
            rx.arrivals.erase(rx.arrivals.begin() + i);
            const Link& link = layout_.link(a.from, ev.node);
            const std::string who = layout_.nodes[ev.node] + " #" + std::to_string(a.serial) +
                                    " from=" + layout_.nodes[a.from];
            if (a.why != Why::None) {
                line(t, "LOST", who + " why=" + kWhy[static_cast<int>(a.why)]);
            } else {
                line(t, "RX", who + " rssi_cdbm=" + std::to_string(link.rssi_cdbm) +
                                  " snr_cdb=" + std::to_string(link.snr_cdb));
                if (sink_) sink_->on_rx(ev.node, link.rssi_cdbm, link.snr_cdb, *a.data);
            }
            break;
        }
    }
}

}  // namespace air
