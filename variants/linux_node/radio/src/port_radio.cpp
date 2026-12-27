// Node side of the radio seam on Linux: where this node's air or bridge is (see ../SEAM.md).
#include "port_radio.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "port.h"

// MeshCom's own (src/lora_functions.h): take the next frame that waits for the radio, and end it as not sent.
// Weak, because the unit checks link this file without MeshCom.
uint32_t externalTxMarkPendingNext(uint8_t* out, uint16_t out_cap, uint16_t* out_len) __attribute__((weak));
bool externalTxResolveUncertain(uint32_t token) __attribute__((weak));

namespace {

enum class Kind { None, Tcp, Unix };
Kind        g_kind = Kind::None;
sockaddr_in g_tcp;
sockaddr_un g_unix;
int         g_radio_fd = -1;    // the glue's socket of its newest connection to the air or bridge
char        g_password[4097];   // their glue keeps a pointer to this from before main(); filled by port_radio_init()

[[noreturn]] void refuse(const char* what) {
    std::fprintf(stderr, "[RADIO] %s; not starting\n", what);
    std::exit(64);
}

void readTarget(const std::string& a) {
    if (a.rfind("unix:", 0) == 0) {
        const std::string path = a.substr(5);
        if (path.empty() || path.size() >= sizeof g_unix.sun_path) refuse("radio=unix:<path>: path empty or too long");
        g_unix.sun_family = AF_UNIX;
        std::strcpy(g_unix.sun_path, path.c_str());
        g_kind = Kind::Unix;
        return;
    }
    const size_t colon = a.rfind(':');
    char* end = nullptr;
    const long port = colon == std::string::npos ? 0 : std::strtol(a.c_str() + colon + 1, &end, 10);
    g_tcp.sin_family = AF_INET;
    if (a.rfind("tcp:", 0) != 0 || colon < 4 || inet_pton(AF_INET, a.substr(4, colon - 4).c_str(), &g_tcp.sin_addr) != 1 ||
        end == a.c_str() + colon + 1 || *end != '\0' || port < 1 || port > 65535)
        refuse("radio= must be unix:<path> or tcp:<ipv4>:<port>");
    g_tcp.sin_port = htons(static_cast<uint16_t>(port));
    g_kind = Kind::Tcp;
}

void readPassword(const char* file) {
    FILE* f = std::fopen(file, "rb");
    if (!f) refuse("cannot open radio_password_file");
    size_t n = std::fread(g_password, 1, sizeof g_password, f);
    const bool bad = std::ferror(f) != 0 || n == sizeof g_password;
    std::fclose(f);
    if (bad) refuse("radio_password_file is unreadable or larger than 4096 bytes");
    // Same rule as the bridge: one trailing LF or CRLF is not part of the password.
    if (n > 0 && g_password[n - 1] == '\n') {
        n--;
        if (n > 0 && g_password[n - 1] == '\r') n--;
    }
    g_password[n] = '\0';
    // Their glue takes the password as a C string.
    if (n == 0 || std::strlen(g_password) != n) refuse("radio_password_file is empty or holds a zero byte");
}

}  // namespace

// Not read at first use: their setup takes the password's length before it calls anything of ours.
extern "C" void port_radio_init(void) {
    const std::string target = port_conf("radio", "");
    if (target.empty()) {
        std::printf("[RADIO] no radio= given: this node has no radio, frames for the radio are dropped\n");
        std::fflush(stdout);   // the firmware's console writes past stdio: keep our line in its place
        return;
    }
    readTarget(target);
    // Behind tcp: can be a real radio. A simulated clock runs ahead, and it would send far more often than allowed.
    if (g_kind == Kind::Tcp && port_clock_is_sim())
        refuse("radio=tcp: needs the real clock; with --clock=sim use radio=unix:<path>");
    const char* file = port_conf("radio_password_file", "");
    if (*file) readPassword(file);
    std::printf("[RADIO] air or bridge at %s, %s\n", target.c_str(), *file ? "with password" : "no password");
    std::fflush(stdout);
}

// A node without a radio: MeshCom still queues its frames for one; an own text that leaves 16 waiting stops the next.
// So after each pass of loop() the next waiting frame goes back to MeshCom as not sent, which frees its place.
extern "C" void port_radio_loop(void) {
    uint8_t  frame[256];
    uint16_t len = 0;
    if (g_kind != Kind::None) return;
    if (const uint32_t token = externalTxMarkPendingNext(frame, sizeof frame, &len)) externalTxResolveUncertain(token);
}

const char* port_radio_password() { return g_password; }

// Their glue asks "is the IP network up?" through a weak function that means Wi-Fi. A Linux process reaches
// its air or bridge whenever the kernel does. Kept in THIS file on purpose: the linker takes this file for
// port_radio_password(), and so this definition wins over their weak one.
bool externalRadioNetworkReady(void* /*ctx*/) { return true; }

// Every connect() of the program comes through here (linked with -Wl,--wrap=connect). Only the one to the
// placeholder address of port_radio.h is changed: it goes to this node's air or bridge. The glue's socket
// stays the glue's: for a Unix socket the new socket takes over its number.
extern "C" int __real_connect(int fd, const sockaddr* addr, socklen_t len);
extern "C" int __wrap_connect(int fd, const sockaddr* addr, socklen_t len) {
    const sockaddr_in* in = reinterpret_cast<const sockaddr_in*>(addr);
    if (!addr || len < sizeof(sockaddr_in) || in->sin_family != AF_INET ||
        in->sin_port != htons(EXTERNAL_RADIO_PORT) || in->sin_addr.s_addr != inet_addr(EXTERNAL_RADIO_HOST))
        return __real_connect(fd, addr, len);
    if (g_kind == Kind::None) {
        errno = ECONNREFUSED;
        return -1;
    }
    g_radio_fd = fd;
    if (g_kind == Kind::Tcp)
        return __real_connect(fd, reinterpret_cast<const sockaddr*>(&g_tcp), sizeof g_tcp);
    const int u = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (u < 0) return -1;
    if (__real_connect(u, reinterpret_cast<const sockaddr*>(&g_unix), sizeof g_unix) < 0 || dup2(u, fd) < 0) {
        const int e = errno;
        close(u);
        errno = e;
        return -1;
    }
    close(u);
    return 0;
}

// Every send() of the program comes through here (linked with -Wl,--wrap=send). After the glue wrote to the
// air, the core tells the air's clock before this node's time moves: the air reads a request at the time
// the node made it (clock rule at the top of air/src/main.cpp). The glue closes its socket without
// telling us: until it connects again, a write that succeeds on another socket with the same number is
// taken for a radio write, and the clock is told. With the network off (the default on simulated time)
// an internet socket the node asks for is a Unix socket that nothing connects (net/src/net_node.cpp).
extern "C" ssize_t __real_send(int fd, const void* buf, size_t len, int flags);
extern "C" ssize_t __wrap_send(int fd, const void* buf, size_t len, int flags) {
    const ssize_t n = __real_send(fd, buf, len, flags);
    if (n > 0 && fd == g_radio_fd) port_clock_radio_wrote();
    return n;
}
