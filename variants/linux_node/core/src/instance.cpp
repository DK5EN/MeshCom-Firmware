// What makes one node different from the next: its folder, its settings, its seed, its hardware address.
#include "port.h"
#include "HardwareSerial.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <map>
#include <string>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" void port_clock_setup(int sim, int64_t epoch_us, uint64_t start_us);
extern "C" void port_clock_client_start(const char *unix_path);

namespace {
std::map<std::string, std::string> g_conf;
std::string g_dir;
char **g_argv = nullptr;
uint64_t g_rng[4];  // xoshiro256**
uint64_t g_seed = 1;

[[noreturn]] void usage(const char *why) {
    fprintf(stderr,
            "node: %s\n"
            "usage: node --dir=<folder> [--seed=<n>] [--clock=real|sim|sim:unix:<path>] [--<key>=<value> ...]\n"
            "       more settings: <folder>/node.conf, one key=value per line\n",
            why);
    exit(64);
}

uint64_t splitmix64(uint64_t &x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

uint64_t next_u64() {
    uint64_t *s = g_rng;
    uint64_t result = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return result;
}

void set_pair(const std::string &pair, bool overwrite) {
    size_t eq = pair.find('=');
    if (eq == std::string::npos || eq == 0 || pair.find_first_of(" #") < eq) usage(("not key=value: " + pair).c_str());
    std::string key = pair.substr(0, eq);
    if (overwrite || !g_conf.count(key)) g_conf[key] = pair.substr(eq + 1);
}

// After a failed open(): nothing has this name. A link whose file is gone is there and cannot be read.
bool absent(const std::string &path) {
    struct stat st;
    return errno == ENOENT && lstat(path.c_str(), &st) != 0 && errno == ENOENT;
}
}  // namespace

extern "C" {

// The board has no time zone: the firmware's mktime() and localtime_r() count in UTC and it adds its own
// offset setting. Without this the node would take the PC's zone. It runs before every object of the
// program is made: the firmware's clock object calls mktime() while it is made, so before main().
__attribute__((constructor(101))) static void use_utc(void) {
    setenv("TZ", "UTC0", 1);
    tzset();
}

void port_init(int argc, char **argv) {
    // A browser that closes early, an air or a bridge that went away: that send fails, the node stays.
    signal(SIGPIPE, SIG_IGN);
    g_argv = argv;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--", 2) != 0) usage("arguments are --key=value");
        set_pair(argv[i] + 2, true);
    }
    if (!g_conf.count("dir")) usage("--dir is missing: every node needs its own folder");
    g_dir = g_conf["dir"];
    if (mkdir(g_dir.c_str(), 0700) != 0 && errno != EEXIST) usage(("cannot create " + g_dir).c_str());
    // One node per folder: two would overwrite each other's settings. The lock ends with the process.
    int lock = open((g_dir + "/node.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) {
        fprintf(stderr, "node: %s is in use by another node (or cannot be written)\n", g_dir.c_str());
        exit(73);
    }
    FILE *f = fopen((g_dir + "/node.conf").c_str(), "r");
    char line[1024];
    while (f && fgets(line, sizeof line, f)) {
        if (!strchr(line, '\n') && !feof(f)) usage("a line of node.conf is too long");  // its rest is no line
        std::string s(line);
        s.erase(s.find_last_not_of(" \t\r\n") + 1);
        if (!s.empty() && s[0] != '#') set_pair(s, false);
    }
    if (f ? ferror(f) : !absent(g_dir + "/node.conf")) usage(("cannot read " + g_dir + "/node.conf: " + strerror(errno)).c_str());
    if (f) fclose(f);

    std::string clock = port_conf("clock", "real");
    bool air = clock.rfind("sim:unix:", 0) == 0, sim = air || clock == "sim";
    if (!sim && clock != "real") usage("--clock is real, sim or sim:unix:<path>");
    // Simulated runs repeat: the seed defaults to 1 and wall time starts at --epoch (2026-01-01T00:00:00Z).
    uint64_t seed = (uint64_t)port_conf_int("seed", 1);
    if (!sim && !g_conf.count("seed") && getrandom(&seed, sizeof seed, 0) != sizeof seed) usage("no random seed");
    g_seed = seed;
    for (uint64_t &word : g_rng) word = splitmix64(seed);
    for (long v : {port_conf_int("epoch", 0), port_conf_int("clock_start_ms", 0), port_conf_int("loop_step_us", 0)})
        if (v < 0 || v > UINT32_MAX) usage("--epoch, --clock_start_ms, --loop_step_us: 0 to 4294967295");
    port_clock_setup(sim, port_conf_int("epoch", 1767225600L) * 1000000LL, port_conf_int("clock_start_ms", 0) * 1000ULL);
    if (air) port_clock_client_start(clock.c_str() + 9);
}

const char *port_conf(const char *key, const char *dflt) {
    auto it = g_conf.find(key);
    return it == g_conf.end() ? dflt : it->second.c_str();
}

long port_conf_int(const char *key, long dflt) {
    auto it = g_conf.find(key);
    if (it == g_conf.end()) return dflt;
    char *end = nullptr;
    errno = 0;
    long v = strtol(it->second.c_str(), &end, 0);
    if (it->second.empty() || *end || errno) usage(("not a number: --" + it->first + "=" + it->second).c_str());
    return v;
}

void port_conf_known(const char *names) {
    const std::string list = std::string(" ") + names + " ";
    for (const auto &[key, value] : g_conf) {
        size_t stem = key.find_last_not_of("0123456789") + 1;
        bool known = list.find(" " + key + " ") != std::string::npos ||
                     (stem < key.size() && list.find(" " + key.substr(0, stem) + "# ") != std::string::npos);
        if (!known) usage(("unknown option: " + key + " (command line or node.conf). The options: " + names).c_str());
    }
}

const char *port_dir(void) { return g_dir.c_str(); }

uint32_t port_random_u32(void) { return (uint32_t)(next_u64() >> 32); }

void port_random_bytes(void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    for (size_t i = 0; i < len; i++) p[i] = (uint8_t)(next_u64() >> 56);
}

void port_mac(uint8_t mac[6]) {
    const std::string path = g_dir + "/mac", made = path + ".new";
    uint8_t kept[7];  // one byte more than an address has: a longer file is none
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0 || !absent(path)) {  // only where there is no file the node makes its address
        ssize_t n = read(fd, kept, sizeof kept);  // of a file that did not open nothing can be read either
        if (fd >= 0) close(fd);
        if (n == 6) return (void)memcpy(mac, kept, 6);
        fprintf(stderr, "node: %s: no hardware address can be read from it\n", path.c_str());
        exit(73);
    }
    // Made from the seed directly, not drawn from the node's random numbers: a run with a fresh folder
    // and a run with a kept one see the same numbers.
    uint64_t x = g_seed ^ 0x6d61636164647265ULL, bits = splitmix64(x);
    memcpy(mac, &bits, 6);
    mac[0] = (uint8_t)((mac[0] & 0xfe) | 0x02);  // a locally administered, single-station address
    // An address that is not kept makes the node another board to the mesh at its next start. It gets its
    // name when it is whole on the disk: a start that is cut off leaves no file "mac", never half of one.
    int out = open(made.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    int dir = open(g_dir.c_str(), O_RDONLY | O_CLOEXEC);  // the name itself is on the disk when this is synced
    if (out < 0 || write(out, mac, 6) != 6 || fsync(out) != 0 || rename(made.c_str(), path.c_str()) != 0 ||
        fsync(dir) != 0) {
        fprintf(stderr, "node: cannot write %s: %s\n", path.c_str(), strerror(errno));
        exit(73);
    }
    for (int done : {out, dir}) close(done);
}

void port_restart(void) {
    Serial.before_restart();
    fflush(nullptr);
    // Node time starts at 0 after a restart, as on a board: a start value gets a last argument that
    // sets it to 0. The last argument wins, over node.conf too.
    std::vector<char *> argv;
    for (char **a = g_argv; *a; a++) argv.push_back(*a);
    static char start_at_0[] = "--clock_start_ms=0";
    if (port_conf_int("clock_start_ms", 0) != 0) argv.push_back(start_at_0);
    argv.push_back(nullptr);
    // A board restart drops every connection. Here the new program would inherit the open sockets and
    // files and could not listen on its own ports again: close all but stdin, stdout and stderr.
    if (close_range(3, ~0U, 0) == 0) execv("/proc/self/exe", argv.data());
    perror("node: restart");
    _exit(71);
}

}  // extern "C"
