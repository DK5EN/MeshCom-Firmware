// meshcom-air — the simulated air as one program.
//
//   meshcom-air --mesh FILE --dir DIR [--clock real|sim] [--until MS] [--log FILE]
//
// FILE is a mesh file (top of layout.h). For every `node X` of it the air makes, in DIR:
//   X.radio   unix socket; the node connects here with MeshCom's external-radio protocol
//   X.port    text "127.0.0.1:<port>": the same over TCP (clock real only)
//   X.clock   unix socket of the one clock (clock sim only)
// and writes one line per event to DIR/air.log. On stdout: "air ready ..." = the sockets are
// there; "air at N s" = the simulated clock has reached a new second (clock sim only; a jump
// over several seconds gives one line; for whoever waits for the run: it goes on); "air done"
// = the run is over, the sockets close after this line.
// Exit code: 0 = ran to --until (or, without --until, to a signal), 2 = bad call or mesh file,
// a DIR that cannot be opened or that another air runs in, a socket that could not be made, or
// a log or port file that could not be written, 3 = a node did not answer the clock, 4 = stopped
// by a signal before --until, 5 = --clock sim: something reached a node before the free time
// the air had promised it.
//
// --clock real: the PC's clock runs the air. For a user's node, a bridge, an emulator.
// --clock sim:  the air keeps one virtual time and every node's clock follows it, so the
//   same mesh file, seed, inputs and deterministic node execution give the same air.log every time, as fast
//   as the nodes compute. Lines on X.clock, all times in microseconds of the air's time:
//     air:  GO <now> <free>   when the node connects, and when the time it waits for is reached
//     node: WAIT <until>      the node is at <until> (or sleeps until then) and blocks for GO
//   After GO the node may move its own clock up to, not including, <free> without asking:
//   the air promises that nothing reaches the node's radio socket before <free>. Two duties
//   of the node: after it wrote to the radio socket it sends `WAIT <its time now>` before
//   its clock moves, so the air reads the request at the time it was made; and it never
//   passes <free> without a WAIT. The air acts only while every node is blocked in a WAIT,
//   always for the earliest time first: that makes a run repeat exactly. At one time the
//   frames that end come first, in the order they were made; then the requests of every
//   node that waits for that time are read, in the order of the `node` lines; both twice,
//   so that a result made by a later node still reaches an earlier one at that time.
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "air.h"
#include "layout.h"
#include "sim_backend.h"
#include "xr/xr_connection.h"

namespace {

constexpr size_t kMaxOutbox = 64 * 1024;  // as the bridge
constexpr int kNoPowerLimit = 127;        // no transmitter here, so no power ceiling
constexpr int kNodeLimitMs = 30000;       // real time a node may take for one step (clock sim)
constexpr int kRealPollMs = 20;           // clock real: longest sleep between looks at the timers
constexpr uint64_t kQuietWindowUs = 100000;  // clock sim: a node's free time while no radio is configured

volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

uint64_t monotonic_us() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000ULL + ts.tv_nsec / 1000;
}

int listen_unix(const std::string& path) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    std::strcpy(addr.sun_path, path.c_str());
    std::error_code none;
    if (is_socket(std::filesystem::symlink_status(path, none))) ::unlink(path.c_str());  // a killed air's, no link
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 4) != 0) {
        const int why = errno;
        ::close(fd);
        errno = why;
        return -1;
    }
    return fd;
}

int listen_tcp(uint16_t& port) {  // 127.0.0.1, a free port
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(addr);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 4) != 0 ||
        ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
        ::close(fd);
        return -1;
    }
    port = ntohs(addr.sin_port);
    return fd;
}

// One node's place at the air.
struct Port {
    std::string name;
    std::unique_ptr<air::SimBackend> backend;
    int radio_listen[2] = {-1, -1};  // unix, tcp
    std::unique_ptr<mebridge::XrConnection> conn;
    int clock_listen = -1, clock_fd = -1;
    bool waiting = false;   // the node has sent WAIT and is blocked
    uint64_t until_us = 0;  // ... at this time (its own clock stands there)
    uint64_t free_us = 0;   // the free time of its last GO
    std::string clock_in;
};

class AirProgram final : public air::Air::Sink {
public:
    AirProgram(const air::Layout& layout, const std::string& dir, bool sim, uint64_t stop, std::ostream* log)
        : layout_(layout), dir_(dir), sim_(sim), log_(log), stop_us_(stop), air_(layout, log), ports_(layout.size()) {
        air_.set_sink(this);
    }
    ~AirProgram() override {
        for (Port& p : ports_) {
            p.conn.reset();
            for (int fd : {p.radio_listen[0], p.radio_listen[1], p.clock_listen, p.clock_fd})
                if (fd >= 0) ::close(fd);
        }
        for (const std::string& path : made_) ::unlink(path.c_str());
    }

    bool open(std::string& err) {
        for (int i = 0; i < layout_.size(); ++i) {
            Port& p = ports_[i];
            p.name = layout_.nodes[i];
            p.backend = std::make_unique<air::SimBackend>(air_, i, clock_);
            const std::string base = dir_ + "/" + p.name;
            if ((p.radio_listen[0] = make_socket(base + ".radio", err)) < 0) return false;
            if (sim_ && (p.clock_listen = make_socket(base + ".clock", err)) < 0) return false;
            if (!sim_ && !make_port(p, base + ".port", err)) return false;
        }
        return true;
    }

    // --clock real. Returns the exit code.
    int run_real() {
        start_us_ = monotonic_us();
        while (!g_stop) {
            clock_.now_us = std::min(monotonic_us() - start_us_, stop_us_);
            settle();  // at --until too: however late it wakes up, what was due by then still arrives
            if (!log_->flush()) return 2;  // a full disk: main() says so
            if (clock_.now_us == stop_us_) break;
            std::vector<pollfd> fds;
            for (Port& p : ports_) {
                for (int fd : p.radio_listen) fds.push_back({fd, POLLIN, 0});
                if (p.conn) fds.push_back({p.conn->fd(), POLLIN, 0});
            }
            uint64_t sleep_us = kRealPollMs * 1000ULL;
            const uint64_t next = air_.next_event_us();
            if (next != air::kNever) sleep_us = std::min(sleep_us, next > clock_.now_us ? next - clock_.now_us : 0);
            for (const Port& p : ports_)
                if (p.backend->has_work()) sleep_us = 0;
            ::poll(fds.data(), fds.size(), static_cast<int>((sleep_us + 999) / 1000));
        }
        return 0;
    }

    // --clock sim. Returns the exit code.
    int run_sim() {
        for (;;) {
            if (!gather()) return 3;  // now every node is blocked in its WAIT
            if (g_stop) return 0;
            uint64_t next = air_.next_event_us();
            for (const Port& p : ports_) next = std::min(next, p.until_us);
            if (next > stop_us_) return 0;
            if (next / 1000000 != clock_.now_us / 1000000) {
                std::printf("air at %llu s\n", static_cast<unsigned long long>(next / 1000000));
                std::fflush(stdout);
            }
            clock_.now_us = next;
            settle();  // frames that end now first, then what the nodes at this time ask for
            if (promise_broken_) return 5;
            if (!log_->flush()) return 2;
            for (Port& p : ports_)
                if (p.until_us <= clock_.now_us) go(p);
        }
    }

private:
    // Both take over what a killed air left; anything else under that name is the user's and ends the start.
    // A path that is too long for a socket gets its own words: the way out is --dir . (as tools/run_mesh.py does).
    int make_socket(const std::string& path, std::string& err) {
        const int fd = listen_unix(path);
        if (fd >= 0) made_.push_back(path);
        else err = "cannot make the socket " + path + ": " + (errno != ENAMETOOLONG ? std::strerror(errno) :
                   "its path is longer than " + std::to_string(sizeof(sockaddr_un{}.sun_path) - 1) + " characters");
        return fd;
    }
    bool make_port(Port& p, const std::string& path, std::string& err) {
        uint16_t port = 0;
        std::error_code none;
        if (char old[11] = ""; is_regular_file(std::filesystem::symlink_status(path, none)) &&
                               std::ifstream(path).get(old, sizeof(old)) && !std::strcmp(old, "127.0.0.1:"))
            ::unlink(path.c_str());
        const bool listens = (p.radio_listen[1] = listen_tcp(port)) >= 0;
        FILE* file = listens ? std::fopen(path.c_str(), "wx") : nullptr;  // x: only a new file, through no link
        if (file) made_.push_back(path);
        if (file && std::fprintf(file, "127.0.0.1:%u\n", port) > 0 && std::fclose(file) == 0) return true;
        err = (listens ? "cannot write " + path : "cannot listen on 127.0.0.1 for " + p.name) + ": " + std::strerror(errno);
        return false;
    }

    // The clock's promise, checked where it could break: nothing reaches a node's radio
    // socket before the free time of its last GO. A broken promise ends the run (exit code 5).
    void keep_promise(int node, const char* what) {
        const Port& p = ports_[node];
        if (clock_.now_us >= p.free_us) return;
        std::fprintf(stderr, "air: clock: %s reaches %s at %llu, before its free time %llu\n", what,
                     p.name.c_str(), static_cast<unsigned long long>(clock_.now_us),
                     static_cast<unsigned long long>(p.free_us));
        promise_broken_ = true;
    }
    void on_rx(int node, int16_t rssi, int16_t snr, const std::vector<uint8_t>& data) override {
        keep_promise(node, "a frame");
        ports_[node].backend->air_rx(rssi, snr, data);
    }
    void on_tx_done(int node) override {
        keep_promise(node, "the end of its own frame");
        ports_[node].backend->air_tx_done();
    }

    // Deliver what is due at the current time and serve every radio socket once, in
    // layout order. Twice, so that a result made by a later node reaches an earlier one.
    void settle() {
        for (int pass = 0; pass < 2; ++pass) {
            air_.advance(clock_.now_us);
            for (Port& p : ports_) serve_radio(p);
        }
    }

    // clock sim: a node's radio socket is read only at the node's own time. What a node that waits at
    // a later time has written belongs to that later time. clock real: not from --until on, by the PC's clock.
    void serve_radio(Port& p) {
        const bool at_now = sim_ ? p.until_us == clock_.now_us : monotonic_us() - start_us_ < stop_us_;
        if (p.conn) {
            if (at_now) p.conn->service_read();
            p.conn->pump_backend();
            p.conn->tick();
            p.conn->service_write();
            if (p.conn->finished()) {
                std::fprintf(stderr, "air: %s left the radio socket (%s)\n", p.name.c_str(),
                             mebridge::close_reason_name(p.conn->session().close_reason()));
                p.conn.reset();
            }
        }
        for (int lfd : p.radio_listen) {
            for (;;) {
                const int fd = lfd < 0 || !at_now ? -1 : ::accept4(lfd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
                if (fd < 0) break;
                if (p.conn) { ::close(fd); continue; }  // one client per node, as at the bridge
                p.conn = std::make_unique<mebridge::XrConnection>(
                    fd, *p.backend, mebridge::AuthConfig(), clock_,
                    mebridge::XrSession::default_timeouts(), kMaxOutbox, kNoPowerLimit);
                p.conn->service_read();
                p.conn->pump_backend();
                p.conn->service_write();
            }
        }
    }

    // The node may run on by itself until something can reach its radio socket: the next
    // frame end or arrival that is known now, or the end of the shortest frame on the bandwidth
    // and spreading factor of any radio that is up. A radio that comes up later must have that
    // node's two to reach it, and no setting it may choose makes a frame shorter (unit check).
    void go(Port& p) {
        const uint64_t frame = air_.shortest_frame_us();
        const uint64_t free_us = std::min({clock_.now_us + (frame == air::kNever ? kQuietWindowUs : frame),
                                           air_.next_event_us(), stop_us_});
        p.until_us = clock_.now_us;
        p.free_us = free_us;
        const std::string msg = "GO " + std::to_string(clock_.now_us) + " " + std::to_string(free_us) + "\n";
        p.waiting = false;
        if (::send(p.clock_fd, msg.data(), msg.size(), MSG_NOSIGNAL) != static_cast<ssize_t>(msg.size()))
            clock_left(p);
    }

    void clock_left(Port& p) {
        std::fprintf(stderr, "air: %s left the clock socket at %llu us; time stands still until it is back\n",
                     p.name.c_str(), static_cast<unsigned long long>(clock_.now_us));
        ::close(p.clock_fd);
        p.clock_fd = -1;
        p.waiting = false;
        p.clock_in.clear();
    }

    // Block (real time) until every node has sent its WAIT. False = a node did not
    // answer within the limit or sent something else; the reason is on stderr.
    bool gather() {
        const uint64_t limit = monotonic_us() + kNodeLimitMs * 1000ULL;
        for (;;) {
            std::vector<pollfd> fds;
            std::vector<Port*> who;
            for (Port& p : ports_) {
                if (p.waiting) continue;
                fds.push_back({p.clock_fd >= 0 ? p.clock_fd : p.clock_listen, POLLIN, 0});
                who.push_back(&p);
            }
            if (fds.empty() || g_stop) return true;
            const uint64_t now = monotonic_us();
            if (now >= limit) {
                for (Port* p : who)
                    std::fprintf(stderr, "air: no WAIT from %s within %d s (%s)\n", p->name.c_str(),
                                 kNodeLimitMs / 1000, p->clock_fd >= 0 ? "connected" : "not connected");
                return false;
            }
            if (::poll(fds.data(), fds.size(), static_cast<int>((limit - now) / 1000) + 1) <= 0) continue;
            for (size_t i = 0; i < fds.size(); ++i) {
                Port& p = *who[i];
                if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
                if (p.clock_fd < 0) {
                    p.clock_fd = ::accept4(p.clock_listen, nullptr, nullptr, SOCK_CLOEXEC);
                    if (p.clock_fd < 0) continue;
                    const uint64_t start_us = layout_.start_us[&p - ports_.data()];
                    if (start_us > clock_.now_us) {  // not switched on yet: its first GO comes then
                        p.waiting = true;
                        p.until_us = start_us;
                    } else {
                        go(p);  // tells the node the air's time; a node that restarted goes on at once
                    }
                    continue;
                }
                char buf[128];
                const ssize_t n = ::recv(p.clock_fd, buf, sizeof(buf), 0);
                if (n <= 0) { clock_left(p); continue; }
                p.clock_in.append(buf, static_cast<size_t>(n));
                const size_t eol = p.clock_in.find('\n');
                if (eol == std::string::npos) continue;
                unsigned long long until = 0;
                char tail = 0;
                if (eol + 1 != p.clock_in.size() ||
                    std::sscanf(p.clock_in.c_str(), "WAIT %llu%c", &until, &tail) != 2 || tail != '\n' ||
                    until < clock_.now_us) {
                    std::fprintf(stderr, "air: %s sent '%.*s' at %llu us, wanted 'WAIT <time not before now>'\n",
                                 p.name.c_str(), static_cast<int>(eol), p.clock_in.c_str(),
                                 static_cast<unsigned long long>(clock_.now_us));
                    return false;
                }
                p.clock_in.clear();
                p.until_us = until;
                p.waiting = true;
            }
        }
    }

    const air::Layout layout_;
    const std::string dir_;
    const bool sim_;
    std::ostream* log_;
    const uint64_t stop_us_;  // --until, or kNever
    uint64_t start_us_ = 0;   // clock real: the PC's clock at the start of the run
    air::AirClock clock_;
    air::Air air_;
    std::vector<Port> ports_;
    std::vector<std::string> made_;  // sockets and port files of this air: they go with it
    bool promise_broken_ = false;  // set by keep_promise()
};

int usage() {
    std::fprintf(stderr, "usage: meshcom-air --mesh FILE --dir DIR [--clock real|sim] [--until MS] [--log FILE]\n");
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    std::string layout_path, dir, log_path, clock = "real";
    uint64_t until_ms = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (i + 1 >= argc) return usage();
        const std::string v = argv[++i];
        if (a == "--mesh") layout_path = v;
        else if (a == "--dir") dir = v;
        else if (a == "--log") log_path = v;
        else if (a == "--clock" && (v == "real" || v == "sim")) clock = v;
        else if (a == "--until" && !v.empty() && v.size() < 16 && v.find_first_not_of("0123456789") == v.npos)
            until_ms = std::strtoull(v.c_str(), nullptr, 10);
        else return usage();
    }
    if (layout_path.empty() || dir.empty()) return usage();

    air::Layout layout;
    std::string err;
    if (!air::load_layout(layout_path, layout, err)) {
        std::fprintf(stderr, "air: %s: %s\n", layout_path.c_str(), err.c_str());
        return 2;
    }
    for (int i = 0; clock == "sim" && i < layout.size(); ++i) {
        if (!layout.cable_line[i]) continue;
        std::fprintf(stderr, "air: %s: line %d: node %s is a cable's end; a cable cannot follow --clock sim, "
                     "run this mesh with --clock real\n",
                     layout_path.c_str(), layout.cable_line[i], layout.nodes[i].c_str());
        return 2;
    }
    const int folder = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);  // held until the air ends
    if (folder < 0 || ::flock(folder, LOCK_EX | LOCK_NB) != 0) {
        std::fprintf(stderr, "air: %s: %s\n", dir.c_str(),
                     folder >= 0 && errno == EWOULDBLOCK ? "another air runs in this folder" : std::strerror(errno));
        return 2;
    }

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);

    const bool sim = clock == "sim";
    std::ofstream log;
    AirProgram program(layout, dir, sim, until_ms ? until_ms * 1000 : air::kNever, &log);
    if (!program.open(err)) {
        std::fprintf(stderr, "air: %s\n", err.c_str());
        return 2;
    }
    log.open(log_path.empty() ? dir + "/air.log" : log_path);  // last: a refused start leaves the log of the run before
    if (!log) {
        std::fprintf(stderr, "air: cannot write the log in %s\n", dir.c_str());
        return 2;
    }
    std::printf("air ready clock=%s nodes=%d seed=%llu\n", clock.c_str(), layout.size(),
                static_cast<unsigned long long>(layout.seed));
    std::fflush(stdout);
    int rc = sim ? program.run_sim() : program.run_real();
    if (rc == 0 && g_stop && until_ms) {
        std::fprintf(stderr, "air: stopped by a signal before --until was reached\n");
        rc = 4;  // a run that was cut short must not pass for a whole one
    }
    std::printf("air done\n");  // before any socket closes: a node that ends after this line ended with the air
    std::fflush(stdout);
    log.flush();
    if (!log) {  // a full disk: air.log is cut off, so the run must not pass for a good one
        std::fprintf(stderr, "air: cannot write the log\n");
        if (rc == 0) rc = 2;
    }
    return rc;
}
