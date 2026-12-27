// Unit checks of the net part with the network off (--net_off=1, the default of a replay): no internet
// socket, no bound port, no lookup. The node reads the switch once, so "off" is this own small program;
// test_softnode_net makes the same calls with the network on and gets a socket, a bind and an address.
#include <unity.h>

#include <arpa/inet.h>
#include <cerrno>
#include <filesystem>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "lwip/dns.h"
#include "net_node.h"
#include "port.h"

static std::filesystem::path s_dir;

void setUp() {}
void tearDown() {}

static int domain_of(int fd) {
    int domain = 0;
    socklen_t size = sizeof(domain);
    getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &domain, &size);
    return domain;
}

// The call still gives a socket number (the radio part swaps its own Unix socket in at connect), but
// the socket is none of the internet: nothing sent on it can leave the PC.
static void test_a_socket_for_the_internet_is_none() {
    int tcp = socket(AF_INET, SOCK_STREAM, 0), udp = socket(AF_INET, SOCK_DGRAM, 0),
        six = socket(AF_INET6, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(1, net_node_off());
    TEST_ASSERT_TRUE(tcp >= 0 && udp >= 0 && six >= 0);
    TEST_ASSERT_EQUAL(AF_UNIX, domain_of(tcp));
    TEST_ASSERT_EQUAL(AF_UNIX, domain_of(udp));
    TEST_ASSERT_EQUAL(AF_UNIX, domain_of(six));
    close(tcp);
    close(udp);
    close(six);
}

static void test_a_bind_to_an_internet_address_is_refused() {
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(18080);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    TEST_ASSERT_TRUE(fd >= 0);
    errno = 0;
    TEST_ASSERT_EQUAL(-1, bind(fd, (sockaddr *)&address, sizeof(address)));
    TEST_ASSERT_EQUAL(ENETDOWN, errno);
    close(fd);
}

static void test_no_name_is_looked_up() {
    ip_addr_t found = {};
    TEST_ASSERT_EQUAL_HEX32(0, net_node_lookup("localhost"));
    TEST_ASSERT_EQUAL(ERR_ARG, dns_gethostbyname("localhost", &found, NULL, NULL));
}

// The radio line and the simulated clock are Unix sockets: they must still work.
static void test_a_unix_socket_still_works() {
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", (s_dir / "socket").c_str());
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(AF_UNIX, domain_of(fd));
    TEST_ASSERT_EQUAL(0, bind(fd, (sockaddr *)&address, sizeof(address)));
    close(fd);
}

int main() {
    s_dir = std::filesystem::temp_directory_path() / ("test_softnode_net_off." + std::to_string(getpid()));
    std::filesystem::remove_all(s_dir);
    std::filesystem::create_directories(s_dir);
    std::string dir = "--dir=" + s_dir.string();
    char program[] = "test", off[] = "--net_off=1";
    char *argv[] = {program, dir.data(), off};
    port_init(3, argv);

    UNITY_BEGIN();
    RUN_TEST(test_a_socket_for_the_internet_is_none);
    RUN_TEST(test_a_bind_to_an_internet_address_is_refused);
    RUN_TEST(test_no_name_is_looked_up);
    RUN_TEST(test_a_unix_socket_still_works);
    int failed = UNITY_END();
    std::filesystem::remove_all(s_dir);
    return failed;
}
