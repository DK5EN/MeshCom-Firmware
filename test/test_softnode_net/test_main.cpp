// Unit checks of the net part's link wraps and lookup (variants/linux_node/net/src/net_node.cpp), with plain
// sockets inside this process. One process is one node: this one has the network on, an own address and
// one port setting. test_softnode_net_off is the same node with the network off.
#include <unity.h>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "lwip/dns.h"
#include "net_node.h"
#include "port.h"

static std::filesystem::path s_dir;
static std::string s_address;  // this run's own loopback address: two runs at once do not meet
static const int WEB = 18080;  // where this node listens when the firmware asks for port 80

void setUp() {}
void tearDown() {}

extern "C" int __real_bind(int fd, const sockaddr *address, socklen_t size);

static sockaddr_in any_address(int port) {
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    return address;
}

static int bind_any(int fd, int port) {
    sockaddr_in address = any_address(port);
    return bind(fd, (sockaddr *)&address, sizeof(address));
}

static std::string bound_to(int fd) {
    sockaddr_in address = {};
    socklen_t size = sizeof(address);
    char text[INET_ADDRSTRLEN];
    getsockname(fd, (sockaddr *)&address, &size);
    return std::string(inet_ntop(AF_INET, &address.sin_addr, text, sizeof(text))) + ":"
           + std::to_string(ntohs(address.sin_port));
}

static void test_a_bind_lands_on_the_nodes_address_and_port_setting() {
    int web = socket(AF_INET, SOCK_STREAM, 0), other = socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(0, bind_any(web, 80));
    TEST_ASSERT_EQUAL_STRING((s_address + ":" + std::to_string(WEB)).c_str(), bound_to(web).c_str());
    // A port without a setting stays as asked.
    TEST_ASSERT_EQUAL(0, bind_any(other, WEB + 1));
    TEST_ASSERT_EQUAL_STRING((s_address + ":" + std::to_string(WEB + 1)).c_str(), bound_to(other).c_str());
    close(web);
    close(other);
}

static void test_a_second_bind_to_the_same_place_is_refused() {
    int first = socket(AF_INET, SOCK_STREAM, 0), second = socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(0, bind_any(first, 80));
    errno = 0;
    TEST_ASSERT_EQUAL(-1, bind_any(second, 80));  // says "[NET ]...cannot open port" on stderr
    TEST_ASSERT_EQUAL(EADDRINUSE, errno);
    close(first);
    close(second);
}

static int udp_socket_with_reuse() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0), on = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    return fd;
}

static void test_a_second_udp_socket_does_not_share_the_port() {
    // The framework's WiFiUDP asks for address reuse before it binds. Linux would then give a second
    // node on the same address the same UDP port, and no line would say so.
    int first = udp_socket_with_reuse(), second = udp_socket_with_reuse(), elsewhere = udp_socket_with_reuse();
    TEST_ASSERT_EQUAL(0, bind_any(first, 1990));
    errno = 0;
    TEST_ASSERT_EQUAL(-1, bind_any(second, 1990));  // says "[NET ]...cannot open port" on stderr
    TEST_ASSERT_EQUAL(EADDRINUSE, errno);
    // Control: the same port on another address is free.
    sockaddr_in other = any_address(1990);
    inet_pton(AF_INET, (s_address.substr(0, s_address.size() - 1) + "2").c_str(), &other.sin_addr);
    TEST_ASSERT_EQUAL(0, bind(elsewhere, (sockaddr *)&other, sizeof(other)));
    close(first);
    close(second);
    close(elsewhere);
}

// `calls` with the lines for stderr written to `file`.
template <typename Calls> static void with_stderr_to(const std::string &file, Calls calls) {
    int old = dup(STDERR_FILENO), to = open(file.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
    dup2(to, STDERR_FILENO);
    calls();
    dup2(old, STDERR_FILENO);
    close(old);
    close(to);
}

// How often `what` stands in the lines that `calls` writes to stderr.
template <typename Calls> static int lines_with(const char *what, Calls calls) {
    with_stderr_to((s_dir / "stderr").string(), calls);
    std::ifstream lines(s_dir / "stderr");
    int count = 0;
    for (std::string line; std::getline(lines, line);)
        count += line.find(what) != std::string::npos;
    return count;
}

static void test_a_port_that_stays_taken_is_said_once() {
    // MeshCom tries its external UDP port at every pass. Nobody else in this process asks for these ports.
    const int PORT = WEB + 10, OTHER = WEB + 11, THIRD = WEB + 12;
    auto refused_three_times = [](int port) {
        int holder = socket(AF_INET, SOCK_DGRAM, 0), fd = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in at = any_address(port);
        inet_pton(AF_INET, s_address.c_str(), &at.sin_addr);
        TEST_ASSERT_EQUAL(0, __real_bind(holder, (sockaddr *)&at, sizeof(at)));
        for (int i = 0; i < 3; i++) {
            errno = 0;
            TEST_ASSERT_EQUAL(-1, bind_any(fd, port));
            TEST_ASSERT_EQUAL(EADDRINUSE, errno);
        }
        close(holder);
        close(fd);
    };
    auto opened = [] {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        TEST_ASSERT_EQUAL(0, bind_any(fd, PORT));
        close(fd);
    };
    TEST_ASSERT_EQUAL(1, lines_with("cannot open port", [&] { refused_three_times(PORT); }));
    TEST_ASSERT_EQUAL(1, lines_with("cannot open port", [&] { refused_three_times(OTHER); }));
    TEST_ASSERT_EQUAL(1, lines_with("opened port", [&] { opened(); opened(); }));
    TEST_ASSERT_EQUAL(1, lines_with("cannot open port", [&] { refused_three_times(PORT); }));
    with_stderr_to("/dev/full", [&] { refused_three_times(THIRD); });  // a line that fails does not change the reason
}

static void test_a_unix_socket_is_bound_as_asked() {
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", (s_dir / "socket").c_str());
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(0, bind(fd, (sockaddr *)&address, sizeof(address)));
    TEST_ASSERT_TRUE(std::filesystem::exists(s_dir / "socket"));
    close(fd);
}

static void test_the_network_is_on_and_a_socket_is_an_internet_socket() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0), domain = 0;
    socklen_t size = sizeof(domain);
    TEST_ASSERT_EQUAL(0, net_node_off());
    TEST_ASSERT_EQUAL(0, getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &domain, &size));
    TEST_ASSERT_EQUAL(AF_INET, domain);
    close(fd);
}

// The framework's WiFiClient::connected() reads no bytes and takes the state of the connection from errno.
// Asked the same way here, each time with the left-over errno of some other call.
static int read_nothing(int fd) {
    char byte;
    errno = ECONNRESET;
    return (int)recv(fd, &byte, 0, MSG_DONTWAIT);
}

static void test_a_read_of_no_bytes_tells_an_open_connection_from_a_closed_one() {
    int listener = socket(AF_INET, SOCK_STREAM, 0), browser = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in to = any_address(WEB);
    inet_pton(AF_INET, s_address.c_str(), &to.sin_addr);
    TEST_ASSERT_EQUAL(0, bind_any(listener, 80));
    TEST_ASSERT_EQUAL(0, listen(listener, 1));
    TEST_ASSERT_EQUAL(0, connect(browser, (sockaddr *)&to, sizeof(to)));
    int node = accept(listener, NULL, NULL);
    TEST_ASSERT_TRUE(node >= 0);
    pollfd arrives = {node, POLLIN, 0};
    char byte = 0;

    TEST_ASSERT_EQUAL(-1, read_nothing(node));  // open, nothing waiting
    TEST_ASSERT_EQUAL(EWOULDBLOCK, errno);

    TEST_ASSERT_EQUAL(1, send(browser, "x", 1, 0));
    TEST_ASSERT_EQUAL(1, poll(&arrives, 1, 5000));
    TEST_ASSERT_EQUAL(0, read_nothing(node));  // open, data waiting
    TEST_ASSERT_EQUAL(0, errno);
    TEST_ASSERT_EQUAL(1, recv(node, &byte, 1, 0));  // a read of bytes is passed on
    TEST_ASSERT_EQUAL('x', byte);

    close(browser);
    TEST_ASSERT_EQUAL(1, poll(&arrives, 1, 5000));
    TEST_ASSERT_EQUAL(0, read_nothing(node));  // the other side closed
    TEST_ASSERT_EQUAL(ENOTCONN, errno);
    close(node);
    close(listener);
}

static void test_a_name_is_looked_up_and_an_unknown_one_gives_nothing() {
    TEST_ASSERT_EQUAL_HEX32(htonl(INADDR_LOOPBACK), net_node_lookup("localhost"));
    TEST_ASSERT_EQUAL_HEX32(htonl(0x7f000109), net_node_lookup("127.0.1.9"));
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup("no-such-host.invalid"));
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup(NULL));
}

// A UDP socket at `address`, bound past the node's settings; port 0 = a free one. The port it got is in `port`.
static int udp_at(const char *address, int &port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at = any_address(port);
    socklen_t size = sizeof(at);
    inet_pton(AF_INET, address, &at.sin_addr);
    TEST_ASSERT_EQUAL(0, __real_bind(fd, (sockaddr *)&at, sizeof(at)));
    getsockname(fd, (sockaddr *)&at, &size);
    port = ntohs(at.sin_port);
    return fd;
}

static void send_letter(int fd, char letter, const std::string &address, int port) {
    sockaddr_in to = any_address(port);
    inet_pton(AF_INET, address.c_str(), &to.sin_addr);
    TEST_ASSERT_EQUAL(1, sendto(fd, &letter, 1, 0, (sockaddr *)&to, sizeof(to)));
}

// The next datagram's letter.
static char next_letter(int fd) {
    pollfd arrives = {fd, POLLIN, 0};
    char letter = 0;
    TEST_ASSERT_EQUAL(1, poll(&arrives, 1, 5000));
    TEST_ASSERT_EQUAL(1, read(fd, &letter, 1));
    return letter;
}

static void test_the_external_udp_socket_does_not_get_its_own_datagrams() {
    int port = 0, other = 0, node = udp_at("0.0.0.0", port), program = udp_at("127.0.0.1", other);
    TEST_ASSERT_EQUAL(0, net_drop_own(node, port, INADDR_ANY));
    for (const char *address : {"127.0.0.1", "127.0.0.5"}) {
        send_letter(node, 'n', address, port);
        send_letter(program, 'p', address, port);
        TEST_ASSERT_EQUAL('p', next_letter(node));  // its own never comes, a program's from another port does
    }
    close(node);
    close(program);
    // On one address: a program with the same port on another one is heard.
    port = 0, node = udp_at("127.0.0.6", port), program = udp_at("127.0.0.7", port);
    TEST_ASSERT_EQUAL(0, net_drop_own(node, port, inet_addr("127.0.0.6")));
    send_letter(node, 'n', "127.0.0.6", port);
    send_letter(program, 'p', "127.0.0.6", port);
    TEST_ASSERT_EQUAL('p', next_letter(node));
    close(node);
    close(program);
}

// The checks' own getaddrinfo(): "late.test" gets its answer when the check writes into s_late.
static int s_late[2];
int getaddrinfo(const char *name, const char *service, const addrinfo *hints, addrinfo **found) {
    static const auto real = (decltype(&getaddrinfo))dlsym(RTLD_NEXT, "getaddrinfo");
    char go;
    if (!strcmp(name, "late.test")) name = read(s_late[0], &go, 1) == 1 ? "192.0.2.1" : "";
    if (!strcmp(name, "next.test")) name = "192.0.2.2";
    return real(name, service, hints, found);
}

// The checks' own pthread_create(): with g_no_thread the PC has no thread left.
static bool g_no_thread = false;
int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*run)(void *), void *arg) {
    static const auto real = (decltype(&pthread_create))dlsym(RTLD_NEXT, "pthread_create");
    return g_no_thread ? EAGAIN : real(thread, attr, run, arg);
}

static void test_without_a_thread_a_name_is_not_found_and_the_next_lookup_tries_again() {
    g_no_thread = true;
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup("next.test"));
    g_no_thread = false;
    TEST_ASSERT_EQUAL_HEX32(inet_addr("192.0.2.2"), net_node_lookup("next.test"));
}

static void test_an_answer_that_comes_late_is_given_to_no_other_name() {
    TEST_ASSERT_EQUAL(0, pipe(s_late));
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup("late.test"));  // after 3 s
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup("next.test"));  // the first lookup is still out: at once
    TEST_ASSERT_EQUAL_HEX32(inet_addr("192.0.2.3"), net_node_lookup("192.0.2.3"));  // an address needs none
    TEST_ASSERT_EQUAL(1, write(s_late[1], "!", 1));
    uint32_t got = 0;
    for (auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
         got == 0 && std::chrono::steady_clock::now() < end; usleep(1000))
        got = net_node_lookup("next.test");
    TEST_ASSERT_EQUAL_HEX32(inet_addr("192.0.2.2"), got);
}

static void test_the_lwip_names_give_the_same_answers() {
    ip_addr_t found = {};
    ip4_addr_t literal = {};
    TEST_ASSERT_EQUAL(ERR_OK, dns_gethostbyname("localhost", &found, NULL, NULL));
    TEST_ASSERT_EQUAL_HEX32(htonl(INADDR_LOOPBACK), ip_2_ip4(&found)->addr);
    TEST_ASSERT_EQUAL(ERR_ARG, dns_gethostbyname("no-such-host.invalid", &found, NULL, NULL));
    TEST_ASSERT_EQUAL(1, ip4addr_aton("127.0.1.9", &literal));
    TEST_ASSERT_EQUAL_HEX32(htonl(0x7f000109), literal.addr);
    TEST_ASSERT_EQUAL(0, ip4addr_aton("localhost", &literal));
}

int main() {
    int pid = getpid();
    s_address = "127." + std::to_string(1 + pid / 256 % 254) + "." + std::to_string(pid % 256) + ".1";
    s_dir = std::filesystem::temp_directory_path() / ("test_softnode_net." + std::to_string(pid));
    std::filesystem::remove_all(s_dir);
    std::filesystem::create_directories(s_dir);
    std::string dir = "--dir=" + s_dir.string(), address = "--net_addr=" + s_address,
                port = "--net_port_80=" + std::to_string(WEB);
    char program[] = "test";
    char *argv[] = {program, dir.data(), address.data(), port.data()};
    port_init(4, argv);

    UNITY_BEGIN();
    RUN_TEST(test_a_bind_lands_on_the_nodes_address_and_port_setting);
    RUN_TEST(test_a_second_bind_to_the_same_place_is_refused);
    RUN_TEST(test_a_second_udp_socket_does_not_share_the_port);
    RUN_TEST(test_a_port_that_stays_taken_is_said_once);
    RUN_TEST(test_a_unix_socket_is_bound_as_asked);
    RUN_TEST(test_the_network_is_on_and_a_socket_is_an_internet_socket);
    RUN_TEST(test_a_read_of_no_bytes_tells_an_open_connection_from_a_closed_one);
    RUN_TEST(test_the_external_udp_socket_does_not_get_its_own_datagrams);
    RUN_TEST(test_a_name_is_looked_up_and_an_unknown_one_gives_nothing);
    RUN_TEST(test_without_a_thread_a_name_is_not_found_and_the_next_lookup_tries_again);
    RUN_TEST(test_an_answer_that_comes_late_is_given_to_no_other_name);
    RUN_TEST(test_the_lwip_names_give_the_same_answers);
    int failed = UNITY_END();
    std::filesystem::remove_all(s_dir);
    return failed;
}
