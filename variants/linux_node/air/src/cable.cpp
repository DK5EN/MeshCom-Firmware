// meshcom-air-cable — joins two radio seams: a frame heard on one side is sent on the other.
//
//   meshcom-air-cable --a unix:PATH|IPV4:PORT --b unix:PATH|IPV4:PORT
//
// For a real board in the simulated mesh: side a = the socket of one node of the air's layout
// (air on --clock real), side b = our bridge with a real radio. That layout node then stands
// for everything the real radio hears. Both sides are MeshCom's own radio client, unchanged,
// on MeshCom's usual radio setting, without a password.
//
// The cable repeats whole frames: a frame starts on the far side when it has ended on the near
// side, so it arrives one time on air late. On "channel busy" it tries again 200 ms later, ten
// tries in all; it keeps eight frames per direction and drops what does not fit. A frame does not wait for a
// far side that is away: it is dropped (why=down), as a radio that is off sends nothing later.
// Lines on stdout: "<ms> a UP", "<ms> a>b SENT len=<n>", "<ms> a>b DROPPED len=<n> why=<word>", and
// while a side is not up, each time the radio client names another reason: "<ms> a NOT UP why=<word>".
#include <csignal>
#include <cstdio>
#include <ctime>
#include <deque>
#include <string>
#include <vector>

#include "xr_client_io.h"

namespace {

constexpr size_t kKeep = 8;         // frames waiting per direction
constexpr int kTries = 10;          // on "channel busy"
constexpr uint32_t kRetryMs = 200;
// The radio client's reasons by its own names (extradio::TransportError, in its order).
const char* const kWhy[] = {"none", "connect-failed", "timeout", "protocol", "remote-closed", "auth-no-password",
                            "parser", "hmac-failed"};

volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

uint32_t now_ms() {  // from 0, as a node's millis(): past 2^31 ms MeshCom's client makes no first connection
    static const time_t t0 = [] { timespec ts{}; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec; }();
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint32_t>((ts.tv_sec - t0) * 1000 + ts.tv_nsec / 1000000);
}

struct Side {
    char name = '?';
    Side* other = nullptr;
    xrio::Sock sock;
    std::string host;
    extradio::TcpTransport transport;
    std::deque<std::vector<uint8_t>> waiting;  // frames from the other side, oldest first
    bool in_flight = false;
    int tries = 0;
    uint32_t next_try_ms = 0;  // counts only while tries > 0
    bool up = false;
    extradio::TransportError said = extradio::TERR_NONE;  // the reason of the last NOT UP line

    void done(const char* word, const char* why) {
        std::printf("%u %c>%c %s len=%zu%s%s\n", now_ms(), other->name, name, word, waiting.front().size(),
                    why ? " why=" : "", why ? why : "");
        waiting.pop_front();
        tries = 0;
    }
};

void on_rx(void* ctx, const extradio::RxPacket& rx) {
    Side* to = static_cast<Side*>(ctx)->other;
    if (to->waiting.size() < kKeep) {
        to->waiting.emplace_back(rx.data, rx.data + rx.len);
    } else {
        std::printf("%u %c>%c DROPPED len=%u why=full\n", now_ms(), to->other->name, to->name,
                    static_cast<unsigned>(rx.len));
    }
}

void on_tx(void* ctx, uint32_t, extradio::TxOutcome outcome) {
    Side* s = static_cast<Side*>(ctx);
    s->in_flight = false;
    if (outcome == extradio::TXO_SUCCESS) {
        s->done("SENT", nullptr);
    } else if (outcome == extradio::TXO_CHANNEL_BUSY && ++s->tries < kTries) {
        s->next_try_ms = now_ms() + kRetryMs;
    } else {
        s->done("DROPPED", outcome == extradio::TXO_CHANNEL_BUSY ? "busy" : "failed");
    }
}

void serve(Side& s) {
    const uint32_t now = now_ms();
    s.transport.poll(now);
    while (!s.up && !s.waiting.empty()) s.done("DROPPED", "down");  // nothing is in flight while not up
    if (s.transport.operational() != s.up && !s.in_flight) {
        s.up = !s.up;
        std::printf("%u %c %s\n", now, s.name, s.up ? "UP" : "DOWN");
        s.said = extradio::TERR_NONE;
    }
    if (!s.up && s.transport.lastError() != s.said && s.transport.lastError() < sizeof kWhy / sizeof *kWhy) {
        s.said = s.transport.lastError();
        std::printf("%u %c NOT UP why=%s\n", now, s.name, kWhy[s.said]);
    }
    if (s.up && !s.in_flight && !s.waiting.empty() && (!s.tries || static_cast<int32_t>(now - s.next_try_ms) >= 0))
        s.in_flight = s.transport.requestTx(s.waiting.front().data(),
                                            static_cast<uint16_t>(s.waiting.front().size()), now);
}

}  // namespace

int main(int argc, char** argv) {
    std::string address[2];
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--a") address[0] = argv[i + 1];
        else if (a == "--b") address[1] = argv[i + 1];
        else address[0].clear();
    }
    if (address[0].empty() || address[1].empty() || argc != 5) {
        std::fprintf(stderr, "usage: meshcom-air-cable --a unix:PATH|IPV4:PORT --b unix:PATH|IPV4:PORT\n");
        return 2;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::signal(SIGPIPE, SIG_IGN);

    Side side[2];
    const extradio::AuthSource auth{nullptr, 0, nullptr, nullptr};  // open mode
    for (int i = 0; i < 2; ++i) {
        Side& s = side[i];
        s.name = static_cast<char>('a' + i);
        s.other = &side[1 - i];
        uint16_t port = 0;
        s.transport.setRxSink(on_rx, &s);
        s.transport.setTxSink(on_tx, &s);
        if (!xrio::split_address(address[i], s.host, port) ||
            !s.transport.begin(s.host.c_str(), port, xrio::meshcom_setting(), xrio::io_for(&s.sock), auth,
                               extradio::defaultTimeouts())) {
            std::fprintf(stderr, "cable: side %c: bad address '%s'\n", s.name, address[i].c_str());
            return 2;
        }
    }
    while (!g_stop) {
        serve(side[0]);
        serve(side[1]);
        std::fflush(stdout);
        ::usleep(1000);
    }
    return 0;
}
