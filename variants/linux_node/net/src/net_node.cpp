// Per-node address and port settings, see net_node.h.
#include "net_node.h"

#include "port.h"

#include <arpa/inet.h>
#include <linux/filter.h>
#include <netdb.h>
#include <errno.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <future>
#include <set>
#include <string>
#include <thread>

extern "C" int __real_bind(int fd, const struct sockaddr *addr, socklen_t len);
extern "C" ssize_t __real_recv(int fd, void *buf, size_t len, int flags);
extern "C" int __real_socket(int domain, int type, int protocol);

uint32_t net_node_addr(void)
{
    struct in_addr a;
    return (inet_pton(AF_INET, port_conf("net_addr", ""), &a) == 1) ? a.s_addr : 0;
}

uint16_t net_node_port(uint16_t port)
{
    char name[32];
    snprintf(name, sizeof(name), "net_port_%u", (unsigned)port);
    long v = port_conf_int(name, port);
    if (v < 1 || v > 65535) {
        // The firmware's own port would be taken in its place, without a word.
        fprintf(stderr, "[NET ]...%s=%ld: not a port (1 to 65535); the node ends\n", name, v);
        exit(64);
    }
    return (uint16_t)v;
}

int net_node_off(void)
{
    static int off = -1;
    if (off < 0) {
        off = port_conf_int("net_off", port_clock_is_sim()) != 0;
        // Both lines are matched whole by checks/net.py and by the mesh runner (tools/run_mesh.py), which
        // fails a replay whose node says "on".
        fprintf(stderr, "[NET ]...network %s\n", off ? "off" : "on");
        // A net_addr that is no address, or empty, would count as "not set": the page would listen on every
        // address of the PC, which is what its user did not want. The node ends as for the radio setting below.
        const char *const given[][2] = {{"net_addr", port_conf("net_addr", NULL)},
                                        {"net_udp_addr", port_conf("net_udp_addr", NULL)}};
        for (const auto &[name, addr] : given) {
            struct in_addr a;
            if (addr != NULL && inet_pton(AF_INET, addr, &a) != 1) {
                fprintf(stderr, "[NET ]...%s=%s: not an IPv4 address (as 127.0.0.1); not starting\n", name, addr);
                exit(64);
            }
        }
        // A radio over TCP cannot be reached with the network off. Without this line the node would run
        // on with a radio that never connects; it ends as the radio part does for a setting it refuses.
        if (off && strncmp(port_conf("radio", ""), "tcp:", 4) == 0) {
            fprintf(stderr, "[NET ]...radio=tcp: needs the network: set net_off=0, or use radio=unix:<path>; "
                            "not starting\n");
            exit(64);
        }
        // The C library waits 5 s for a name server before it asks the next one: too long for the 3 s below.
        // One second, once, unless the user set RES_OPTIONS. The library reads it at its first lookup,
        // and net_node_lookup() comes through here before that.
        setenv("RES_OPTIONS", "timeout:1 attempts:1", 0);
    }
    return off;
}

// The lookup in a thread of its own, which calls nothing of the node: no option of the C library limits every
// wait in it. 0 = not found.
static uint32_t look_up(std::string host)
{
    struct addrinfo hints = {}, *res = NULL;
    uint32_t addr = 0;
    hints.ai_family = AF_INET;
    if (getaddrinfo(host.c_str(), NULL, &hints, &res) == 0 && res != NULL) {
        addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr;
        freeaddrinfo(res);
    }
    return addr;
}

uint32_t net_node_lookup(const char *host)
{
    using namespace std::literals;
    static std::future<uint32_t> answer;  // of the last lookup; one that did not come in time may still come
    struct in_addr a;
    if (host == NULL || net_node_off())
        return 0;
    if (inet_pton(AF_INET, host, &a) == 1)
        return a.s_addr;
    if (answer.valid() && answer.wait_for(0s) != std::future_status::ready)
        return 0;                         // one at a time; an answer that came late is not used
    std::packaged_task<uint32_t(std::string)> task(look_up);
    answer = task.get_future();
    try {
        std::thread(std::move(task), std::string(host)).detach();
    } catch (const std::system_error &) { return 0; }  // no thread to be had now; the next lookup tries again
    return answer.wait_for(3s) == std::future_status::ready ? answer.get() : 0;
}

// MeshCom's external UDP sends from the port it listens on; a socket on all addresses gets that back from a target on
// this PC, and MeshCom would send it on as the user's text, without end. No other program can have the port, so what
// comes over loopback from this port is the node's own: the kernel drops it. A socket on one address (net_udp_addr)
// gets its own back from that address only; a program may have the same port on another one.
int net_drop_own(int fd, uint16_t port, in_addr_t own)
{
    unsigned loopback = if_nametoindex("lo");
    if (loopback == 0)
        return -1;
    bool all = own == htonl(INADDR_ANY);
    struct sock_filter rule[] = {                            // the interface, or the sender's address
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, (uint32_t)(all ? SKF_AD_OFF + SKF_AD_IFINDEX : SKF_NET_OFF + 12)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, all ? loopback : ntohl(own), 0, 2),
        BPF_STMT(BPF_LD | BPF_H | BPF_ABS, 0),               // the sender's port
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, port, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, 0xffffffff),
        BPF_STMT(BPF_RET | BPF_K, 0)};
    struct sock_fprog program = {sizeof(rule) / sizeof(rule[0]), rule};
    return setsockopt(fd, SOL_SOCKET, SO_ATTACH_FILTER, &program, sizeof(program));
}

// Target of -Wl,--wrap=bind: every bind() of the program lands here, the firmware's own (net console,
// KISS) as well as WiFiServer's and WiFiUDP's. An IPv4 bind gets the node's port and address settings.
extern "C" int __wrap_bind(int fd, const struct sockaddr *addr, socklen_t len)
{
    if (addr == NULL || addr->sa_family != AF_INET || len < (socklen_t)sizeof(struct sockaddr_in))
        return __real_bind(fd, addr, len);

    if (net_node_off()) {
        errno = ENETDOWN;
        return -1;
    }
    struct sockaddr_in a = *(const struct sockaddr_in *)addr;
    uint16_t asked = ntohs(a.sin_port);
    if (asked != 0)
        a.sin_port = htons(net_node_port(asked));
    int type = 0, reuse = 0;
    socklen_t size = sizeof(type);
    bool udp = getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) == 0 && type == SOCK_DGRAM;
    if (a.sin_addr.s_addr == htonl(INADDR_ANY)
        && !(udp && inet_pton(AF_INET, port_conf("net_udp_addr", ""), &a.sin_addr) == 1))
        a.sin_addr.s_addr = net_node_addr();
    // WiFiUDP asks for address reuse, and Linux then lets a second node bind the same UDP port without an error. A
    // datagram socket needs no reuse after a restart: the option goes, and the second node gets the line below.
    if (udp)
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    int r = asked == 1799 ? net_drop_own(fd, ntohs(a.sin_port), a.sin_addr.s_addr) : 0;  // without it the port stays closed
    if (r == 0)
        r = __real_bind(fd, (const struct sockaddr *)&a, sizeof(a));
    // Nobody above looks at the result, so say it here: a page that never answers must name its reason (port taken
    // by another node, or below 1024 without the right). Once: MeshCom tries its external UDP port at every pass.
    static std::set<uint16_t> shut;
    int e = errno;
    if (r == 0 ? shut.erase(asked) != 0 : shut.insert(asked).second)
        fprintf(stderr, "[NET ]...%s port %u (asked %u) on %s: %s\n", r == 0 ? "opened" : "cannot open",
                ntohs(a.sin_port), asked, inet_ntoa(a.sin_addr), r == 0 ? "free again" : strerror(e));
    errno = e;
    return r;
}

// Target of -Wl,--wrap=socket. With the network off the node gets no internet socket: where it asks for
// one it gets a Unix socket, which cannot name an internet address, so no bind, connect or send on it
// reaches the network. The call itself still succeeds: the radio part swaps its own Unix socket in at
// connect and needs a socket number for that.
extern "C" int __wrap_socket(int domain, int type, int protocol)
{
    if ((domain == AF_INET || domain == AF_INET6) && net_node_off())
        return __real_socket(AF_UNIX, type, 0);
    return __real_socket(domain, type, protocol);
}

// Target of -Wl,--wrap=recv. The framework's WiFiClient::connected() asks for no bytes and reads the
// state of the connection from errno. lwIP sets it (ENOTCONN after the other side closed, 0 with data
// waiting); Linux answers 0 and leaves errno as it was. Here the question gets lwIP's answer.
extern "C" ssize_t __wrap_recv(int fd, void *buf, size_t len, int flags)
{
    if (len != 0)
        return __real_recv(fd, buf, len, flags);
    char c;
    ssize_t r = __real_recv(fd, &c, 1, MSG_PEEK | MSG_DONTWAIT);
    if (r < 0)
        return r;                         // nothing waiting (EWOULDBLOCK), or the connection broke
    errno = (r == 0) ? ENOTCONN : 0;
    return 0;
}
