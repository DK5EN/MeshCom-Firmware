// air.h — the simulated air: who receives which frame, and when.
//
// No sockets and no clock in here: the caller hands in the time (microseconds)
// with every call, so the same calls give the same result. Rules:
//   * A frame from A reaches B only if the layout has a link A > B and both
//     radios use the same bandwidth, spreading factor and sync word, with
//     frequencies at most a quarter of the bandwidth apart.
//   * It is on the air for its LoRa time on air and arrives after the link's delay.
//   * It reaches only radios that are up when it is sent, also over a link with a
//     delay, and that stay up until it has arrived.
//   * Capture: of frames that overlap in time at a receiver, the receiver stays
//     with the one that began first there. That one arrives if its link's rssi
//     is at least kCaptureCdb above each frame that overlaps it; a frame that
//     begins while another is on the air at that receiver is lost.
//   * A node does not receive while it sends.
//   * Each link loses its share of frames, decided from the layout's seed, the
//     frame's number and the receiver, so one link's losses do not shift another's.
//   * A node that wants to send while it hears a frame gets "channel busy"; a
//     frame that began less than kCadSymbols symbol times ago is not heard yet.
//   * What happens in the same microsecond happens in the order it was made
//     (a counter beside the time): frames in the order they were sent, the
//     receivers of one frame in the order of the layout's node lines.
#ifndef AIR_AIR_H
#define AIR_AIR_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <ostream>
#include <utility>
#include <vector>

#include "external_radio_protocol.h"  // extradio::RadioConfig
#include "layout.h"

namespace air {

constexpr uint64_t kNever = UINT64_MAX;
constexpr int kCadSymbols = 4;  // as the LoRaHAM daemon's channel check
constexpr int kCaptureCdb = 600;  // 6 dB: the first frame survives an overlap from this margin on

uint64_t time_on_air_us(const extradio::RadioConfig& cfg, size_t len);
uint64_t symbol_us(const extradio::RadioConfig& cfg);

class Air {
public:
    class Sink {
    public:
        virtual ~Sink() = default;
        virtual void on_rx(int node, int16_t rssi_cdbm, int16_t snr_cdb,
                           const std::vector<uint8_t>& data) = 0;
        virtual void on_tx_done(int node) = 0;
    };

    // `log` gets one line per event ("<time_us> <WORD> ..."); may be null.
    Air(const Layout& layout, std::ostream* log);
    void set_sink(Sink* sink) { sink_ = sink; }

    // A node's radio is configured (again) / is gone.
    void node_up(int node, const extradio::RadioConfig& cfg, uint64_t now_us);
    void node_down(int node, uint64_t now_us);

    // Start a frame. False = channel busy (or the node is not up): nothing was sent.
    bool tx(int node, const uint8_t* data, size_t len, uint64_t now_us);

    // Time of the next frame end or arrival, kNever if the air is silent.
    uint64_t next_event_us() const;
    // Shortest time any frame lasts on the bandwidth and spreading factor of a node that is up,
    // whatever else its sender has set; kNever if no node is up.
    // A frame that starts now reaches nobody earlier than this.
    uint64_t shortest_frame_us() const;
    // Deliver everything due up to now_us to the sink, in time order.
    void advance(uint64_t now_us);

private:
    enum class Why { None, Loss, Collision, Sending, Down };
    struct Arrival {
        uint64_t serial;
        int from;
        uint64_t t0, t1;  // on the air at the receiver during [t0, t1)
        Why why;
        std::shared_ptr<const std::vector<uint8_t>> data;
        extradio::RadioConfig cfg;  // the sender's setting
    };
    struct Node {
        bool up = false;
        extradio::RadioConfig cfg{};
        uint64_t tx_until = 0;  // end of its own frame on the air
        std::vector<Arrival> arrivals;
    };
    struct Event {
        bool is_arrival;
        int node;
        uint64_t serial;
    };

    bool lost_by_seed(uint64_t serial, int to, double loss) const;
    void line(uint64_t now_us, const char* word, const std::string& rest);

    const Layout layout_;
    std::ostream* log_;
    Sink* sink_ = nullptr;
    std::vector<Node> nodes_;
    std::map<std::pair<uint64_t, uint64_t>, Event> events_;  // (time, order) -> event
    uint64_t next_serial_ = 1;
    uint64_t next_order_ = 0;
};

}  // namespace air

#endif  // AIR_AIR_H
