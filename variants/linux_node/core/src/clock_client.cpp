// The node's side of the simulated air's clock, on a unix socket, all times in the air's microseconds:
//   air:  GO <now> <free>   once at connect (the node's start) and when the time the node waits for is reached
//   node: WAIT <until>      the node is at <until> (or sleeps until then) and blocks for GO
// Up to, not including, <free> the node moves its clock without asking: the air promises that nothing reaches
// the node's radio before then. After the node wrote to its radio it says WAIT <its time now> before its clock
// moves, so the air reads the request at the time it was made. An air that sends no <free> is asked every time.
#include "port.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
FILE *g_in = nullptr, *g_out = nullptr;
uint64_t g_base_us = 0;   // air time when this node started
uint64_t g_start_us = 0;  // node time at that moment: --clock_start_ms

[[noreturn]] void lost(const char *why) {
    fprintf(stderr, "node: clock: %s\n", why);
    exit(69);
}

bool g_radio_wrote = false;
uint64_t g_free_us = 0;  // air time up to which the clock may move without asking

uint64_t read_go() {
    uint64_t air_us = 0;
    char line[64];
    g_free_us = 0;
    if (!fgets(line, sizeof line, g_in) || !strchr(line, '\n')) lost("the air is gone");
    if (sscanf(line, "GO %" SCNu64 " %" SCNu64, &air_us, &g_free_us) < 1 || air_us < g_base_us)
        lost("no valid GO line from the air");
    return air_us;
}

uint64_t air_time(uint64_t node_us) { return g_base_us + (node_us - g_start_us); }

uint64_t wait_until(uint64_t node_us) {
    if (fprintf(g_out, "WAIT %" PRIu64 "\n", air_time(node_us)) < 0 || fflush(g_out) != 0) lost("the air is gone");
    return read_go() - g_base_us + g_start_us;
}

uint64_t ask(uint64_t now_us, uint64_t want_us, void *) {
    if (g_radio_wrote) {
        g_radio_wrote = false;
        if (wait_until(now_us) != now_us) lost("the air's answer to a radio write names another time");
    }
    return air_time(want_us) < g_free_us ? want_us : wait_until(want_us);
}
}  // namespace

extern "C" void port_clock_client_start(const char *unix_path) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (strlen(unix_path) >= sizeof addr.sun_path) lost("socket path too long");
    strcpy(addr.sun_path, unix_path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || connect(fd, (sockaddr *)&addr, sizeof addr) != 0) lost("cannot connect to the air's clock socket");
    g_in = fdopen(fd, "r");
    g_out = fdopen(dup(fd), "w");
    if (!g_in || !g_out) lost("cannot open the clock socket");
    g_base_us = read_go();
    g_start_us = port_peek_us();
    port_clock_set_grant(ask, nullptr);
}

extern "C" uint64_t port_air_us(void) { return air_time(port_peek_us()); }

extern "C" void port_clock_radio_wrote(void) { g_radio_wrote = true; }
