// Unit checks of the node's start: settings, seed, simulated clock, hang guard, console lines at a given
// time (variants/linux_node/core).
// One process is one node, so this file is one start: folder with a node.conf, arguments, seed 2.
// A check that needs a node of its own starts this program again with --scene=<name> (see scene()).
#include <unity.h>

#include <cerrno>
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <poll.h>
#include <signal.h>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <vector>

#include "../../variants/linux_node/checks/unit_child.h"
#include "Arduino.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "port.h"

static std::filesystem::path g_dir;  // this run's folder

void setUp() {}
void tearDown() { unit_child::end_all(); }

static void test_an_argument_wins_over_the_file() {
    TEST_ASSERT_EQUAL_STRING("argument", port_conf("both", ""));
}

static void test_the_file_gives_what_no_argument_names() {
    TEST_ASSERT_EQUAL_STRING("file", port_conf("only_file", ""));
    TEST_ASSERT_EQUAL(7, port_conf_int("number", 0));
}

static void test_an_unknown_key_gives_the_default() {
    TEST_ASSERT_EQUAL_STRING("default", port_conf("nowhere", "default"));
    TEST_ASSERT_EQUAL(-3, port_conf_int("nowhere", -3));
}

// The first numbers of seed 2, computed apart from this code (splitmix64 into xoshiro256**, upper half).
// This program starts with --seed=2. Seed 1, which a simulated clock takes when no seed is given, starts
// with 0xb3f2af6d: a start that ignores --seed fails here.
static void test_the_seed_gives_the_same_numbers_on_every_computer() {
    TEST_ASSERT_EQUAL_HEX32(0x1a28690d, port_random_u32());
    TEST_ASSERT_EQUAL_HEX32(0xb9bb8042, port_random_u32());
    TEST_ASSERT_EQUAL_HEX32(0x2f1829af, port_random_u32());
}

static void test_simulated_time_moves_one_microsecond_per_reading() {
    TEST_ASSERT_EQUAL(1, port_clock_is_sim());
    uint64_t first = port_now_us();
    TEST_ASSERT_EQUAL_UINT64(first + 1, port_now_us());
}

static void test_simulated_wall_time_starts_at_the_given_second() {
    TEST_ASSERT_EQUAL_INT64(1767225600, port_wall_us() / 1000000);  // 2026-01-01T00:00:00Z, the default
}

// ---- the hang guard: every check is a node of its own ---------------------------------------------
// Real seconds of a scene are counted with the PC's clock: test code, and a task that spins has no other.
static bool scene_over() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::steady_clock::now() - start >= std::chrono::seconds(port_conf_int("for_s", 0));
}

// Never waits; ends the node with 0 when the scene is over. --feed=<n>: it says every n real seconds that it
// is alive. --watch=1: it does nothing but read the node's clock, the usual loop on millis().
static void spinner(void *) {
    const unsigned long for_ms = 1000UL * port_conf_int("for_s", 0);
    if (port_conf_int("watch", 0)) {
        for (unsigned long start = millis(); millis() - start < for_ms;) {
        }
        _exit(0);
    }
    auto fed = std::chrono::steady_clock::now();
    const std::chrono::seconds every(port_conf_int("feed", 3600));
    while (!scene_over())
        if (std::chrono::steady_clock::now() - fed >= every) {
            esp_task_wdt_reset();
            fed += every;
        }
    _exit(0);
}

// Two of them: 0 only when both had a turn.
static bool g_had_turn[2];
static void taker_of_turns(void *mine) {
    for (*(bool *)mine = true; !scene_over();) port_yield();
    _exit(g_had_turn[0] && g_had_turn[1] ? 0 : 1);
}

static std::string typed() {  // what the console gives now
    std::string text;
    for (int c; (c = Serial.read()) >= 0;) text += (char)c;
    return text;
}

// The node of a console check writes what its console gave into <folder>/got.
// With --at=<ms>,<ms>,.. (simulated clock, so the sleeps are exact): "<ms>=<text>;" for each of these node
// times, then the microseconds the scene took: its sleeps and the 1 us of the reading that asks, so a
// console that waits for a line's time has cost no simulated time. Without --at: "<ms>=<line>;" once,
// the first whole line and the node time of its first byte; with --tell=<fd> it first looks once, must
// find nothing, and writes one byte to <fd>. With --early=1 it prints a line end before Serial.begin().
static int console_scene() {
    if (port_conf_int("early", 0)) Serial.print("\n");
    Serial.begin(115200);
    std::ofstream got(std::filesystem::path(port_dir()) / "got");
    std::string at = port_conf("at", "");
    if (!at.empty()) {
        std::stringstream times(at);
        uint64_t start_us = port_now_us(), now_ms = 0;
        for (std::string ms; std::getline(times, ms, ',');) {
            port_sleep_us((std::stoull(ms) - now_ms) * 1000);
            now_ms = std::stoull(ms);
            got << ms << "=" << typed() << ";";
        }
        got << port_now_us() - start_us;
        return 0;
    }
    std::string line = typed();
    int tell = (int)port_conf_int("tell", -1);
    if (tell >= 0 && (!line.empty() || write(tell, "", 1) != 1)) return 1;
    while (line.empty()) {
        port_sleep_us(1000);
        line = typed();
    }
    uint64_t first_ms = port_now_us() / 1000;
    while (line.back() != '\n') {
        port_sleep_us(1000);
        line += typed();
    }
    got << first_ms << "=" << line << ";";
    return 0;
}

// The firmware has taken the first byte of a timed line when the node restarts: 0 when the input's place
// is back at the line's start. With --peek=1 it has taken all but the line end and has looked at that.
static int restart_scene() {
    Serial.begin(115200);
    port_sleep_us(5000);
    if (Serial.read() != 'a') return 1;
    if (port_conf_int("peek", 0) && (Serial.read() != 'b' || Serial.peek() != '\n')) return 3;
    Serial.before_restart();
    return lseek(STDIN_FILENO, 0, SEEK_CUR) == 0 ? 0 : 2;
}

// 0 when a write to a pipe that nobody reads fails; without the core's signal line it ends the node.
static int pipe_scene() {
    int ends[2];
    return pipe(ends) == 0 && close(ends[0]) == 0 && write(ends[1], "x", 1) < 0 && errno == EPIPE ? 0 : 1;
}

// Writes into <folder>/got: node time and wall time at the start, then node time after a sleep of 2000 us.
static int clock_scene() {
    std::ofstream got(std::filesystem::path(port_dir()) / "got");
    got << port_peek_us() << " " << port_wall_us() << ";";
    port_sleep_us(2000);
    got << port_peek_us();
    return 0;
}

// Writes into <folder>/got the node times of three readings. With --wrote=1 the clock is told before the
// first one what the radio part tells it after a write to its socket; nothing is written here.
static int readings_scene() {
    if (port_conf_int("wrote", 0)) port_clock_radio_wrote();
    std::ofstream got(std::filesystem::path(port_dir()) / "got");
    for (int i = 0; i < 3; i++) got << port_now_us() << " ";
    return 0;
}

// Writes the hardware address the firmware gets into <folder>/got, as 12 hex digits. With --room=<n> the
// disk takes only n bytes of a file.
static int mac_scene() {
    if (rlim_t room = (rlim_t)port_conf_int("room", 0)) {
        signal(SIGXFSZ, SIG_IGN);  // the write fails, as on a full disk
        rlimit limit{room, room};
        if (setrlimit(RLIMIT_FSIZE, &limit) != 0) return 1;
    }
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char hex[13];
    snprintf(hex, sizeof hex, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    std::ofstream(std::filesystem::path(port_dir()) / "got") << hex;
    return 0;
}

// Opens Serial1 (--serial1=<path>) at --baud=<n>; with --next=<n> it goes on at that speed.
static int line_scene() {
    Serial1.begin(port_conf_int("baud", 0));
    if (long next = port_conf_int("next", 0)) Serial1.updateBaudRate(next);
    return 0;
}

// The checks' own open(): it counts, a line comes just before it (g_plug, its other side is then g_side), and the
// other side g_unplug of a line goes away before the caller has its answer: the line open for both ways.
static int plug_in();
static bool g_plug = false;
static int g_side = -1, g_unplug = -1, g_opens = 0;
int open(const char *path, int flags, ...) {
    static const auto real = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open");
    va_list more;
    va_start(more, flags);
    if (g_plug) g_side = plug_in();
    g_plug = false;
    int fd = real(path, flags, flags & O_CREAT ? va_arg(more, int) : 0);
    va_end(more);
    g_opens++;
    if (g_unplug >= 0 && (flags & O_ACCMODE) == O_RDWR) {
        close(g_unplug);
        g_unplug = -1;
    }
    return fd;
}

// The other side of a new line that the link --serial1 leads to.
static int plug_in() {
    const std::string link = port_conf("serial1", "");
    int side = posix_openpt(O_RDWR | O_NOCTTY);
    unlink(link.c_str());
    return grantpt(side) == 0 && unlockpt(side) == 0 && symlink(ptsname(side), link.c_str()) == 0 ? side : -1;
}

// A receiver comes while the node opens its path. Ends with 0 when it gets what MeshCom writes to it.
static int late_scene() {
    g_plug = true;
    Serial1.begin(9600);
    Serial1.write('?');
    pollfd p{g_side, POLLIN, 0};
    char c = 0;
    return poll(&p, 1, 2000) == 1 && read(g_side, &c, 1) == 1 && c == '?' ? 0 : 1;
}

// A receiver is unplugged while the node opens it at --baud=<n>, and comes back. Ends with 0 when it is read then.
static int unplugged_scene() {
    g_unplug = plug_in();
    Serial1.begin(port_conf_int("baud", 9600));
    if (write(plug_in(), "x", 1) != 1) return 97;
    for (int i = 0; i < 50 && !Serial1.available(); i++) port_sleep_us(100000);
    return Serial1.read() == 'x' ? 0 : 1;
}

// A port that is not there, asked for in each round of the node's loop. Ends with 0 when it is tried once a second.
static int missing_scene() {
    const int before = g_opens;
    for (unsigned long start = millis(); millis() - start < 2500;) {
        Serial1.begin(9600);
        Serial1.available();
        port_sleep_us(10000);
    }
    const int tries = g_opens - before;
    return tries == 2 || tries == 3 ? 0 : 1;  // 2: on a PC that is late
}

// --err_full=1: the node's error output becomes a pipe that is full and that nobody reads.
static void fill_stderr() {
    int ends[2];
    char page[4096] = {};
    if (pipe2(ends, O_NONBLOCK) != 0 || dup2(ends[1], STDERR_FILENO) < 0) _exit(97);
    while (write(ends[1], page, sizeof page) > 0) {
    }
    fcntl(ends[1], F_SETFL, 0);  // a write waits again, as on the pipe of a shell
}

// Sets the wall time an hour ahead and then an hour back while a task sleeps for 3000 us. Writes into
// <folder>/got the node times at which that task and this one wake, and how far the wall time is from its start.
static uint64_t g_woke_us = 0;
static int wall_scene() {
    const int64_t hour = 3600000000LL, wall = port_wall_us();
    port_task_create([](void *) {
        port_sleep_us(3000);
        g_woke_us = port_peek_us();
        port_sleep_us(1000000);
    }, nullptr, "sleeper", 1);
    std::ofstream got(std::filesystem::path(port_dir()) / "got");
    for (int64_t shift : {hour, -hour}) {
        port_wall_set_us(wall + shift);
        port_sleep_us(2000);
        got << port_peek_us() << " " << port_wall_us() - wall << ";";
    }
    got << g_woke_us;
    return 0;
}

// ---- tasks, a queue and semaphores as the firmware uses them (core/src/freertos.cpp) --------------
static QueueHandle_t g_queue;
static SemaphoreHandle_t g_mutex;
static int g_shared = 0, g_through = 0;

static void sender(void *) {  // starts at the empty queue: two sends find room, the third waits for it
    for (int item = 3; item <= 5; item++) xQueueSend(g_queue, &item, portMAX_DELAY);
    vTaskDelete(NULL);
}

static void adder(void *) {  // reads, sleeps and writes with the mutex held: the other adder must stay out
    for (int i = 0; i < 3; i++) {
        xSemaphoreTake(g_mutex, portMAX_DELAY);
        int seen = g_shared;
        vTaskDelay(pdMS_TO_TICKS(30));
        g_shared = seen + 1;
        xSemaphoreGive(g_mutex);
        vTaskDelay(pdMS_TO_TICKS(7));
    }
    g_through++;
    vTaskDelete(NULL);
}

// Writes into <folder>/got: "binary" = takes of a new binary semaphore, before a give and twice after it;
// "full" = three sends without a wait into a queue of two; "queue" = what then comes out of it while a task
// sends three more, and the node time in ms when a receive that waits 250 ms gave up; "shared" = the number
// two adders counted up.
static int tasks_scene() {
    std::ofstream got(std::filesystem::path(port_dir()) / "got");
    SemaphoreHandle_t binary = xSemaphoreCreateBinary();
    got << "binary " << xSemaphoreTake(binary, 0);
    xSemaphoreGive(binary);
    got << xSemaphoreTake(binary, 0) << xSemaphoreTake(binary, 0) << ";full ";
    g_queue = xQueueCreate(2, sizeof(int));
    for (int item = 1; item <= 3; item++) got << xQueueSend(g_queue, &item, 0);
    xTaskCreate(sender, "sender", 4096, NULL, 1, NULL);
    got << ";queue ";
    for (int item; xQueueReceive(g_queue, &item, pdMS_TO_TICKS(250)) == pdTRUE;) got << item;
    got << " " << port_peek_us() / 1000 << ";shared ";
    vQueueDelete(g_queue);  // by a task that has waited at it and runs again: allowed
    g_mutex = xSemaphoreCreateMutex();
    xTaskCreate(adder, "adder 1", 4096, NULL, 1, NULL);
    xTaskCreate(adder, "adder 2", 4096, NULL, 1, NULL);
    while (g_through < 2) vTaskDelay(pdMS_TO_TICKS(1));
    got << g_shared;
    return 0;
}

// A queue is deleted while another task is at it: --at=receive, it waits for an item; --at=send, it waits
// for room; --at=woken, an item came for it, but it has not run since: the node ends. --at=gone, it waited
// for an item and was deleted: nobody is at the queue, the scene ends with 0.
static void at_the_queue(void *) {
    int item = 0;
    if (port_conf("at", "") == std::string("send")) xQueueSend(g_queue, &item, portMAX_DELAY);
    else xQueueReceive(g_queue, &item, portMAX_DELAY);
    vTaskDelete(NULL);
}

static int delete_scene() {
    std::string at = port_conf("at", "");
    int item = 1;
    g_queue = xQueueCreate(1, sizeof(int));
    if (at == "send") xQueueSend(g_queue, &item, 0);  // the queue is full: the other task's send waits
    TaskHandle_t other = NULL;
    xTaskCreate(at_the_queue, "other", 4096, NULL, 1, &other);
    vTaskDelay(pdMS_TO_TICKS(1));                     // the other task runs up to its wait
    if (at == "woken") xQueueSend(g_queue, &item, 0);
    if (at == "gone") vTaskDelete(other);
    vQueueDelete(g_queue);
    return 0;
}

// Writes into <folder>/got: "first;" at the first start, "handler;" when the shutdown handler it set up
// ran, "again" at the second start. It restarts with ESP.restart() when --how=class, else with esp_restart().
static void shutdown_handler() {
    std::ofstream(std::filesystem::path(port_dir()) / "got", std::ios::app) << "handler;";
}

static int shutdown_scene() {
    std::filesystem::path got = std::filesystem::path(port_dir()) / "got";
    if (std::filesystem::exists(got)) {
        std::ofstream(got, std::ios::app) << "again";
        return 0;
    }
    std::ofstream(got) << "first;";
    esp_register_shutdown_handler(shutdown_handler);
    if (port_conf("how", "") == std::string("class")) {
        ESP.restart();
        return 1;  // it came back
    }
    esp_restart();
}

// The node of a check: spin = one task never waits; turns = two tasks only hand the baton to each other;
// sleep = every task sleeps. It ends with 0 after --for_s real seconds, unless the guard ends it before.
// console = console_scene(), restart = restart_scene(), clock = clock_scene(), readings = readings_scene(),
// mac = mac_scene(), line = line_scene(), missing = missing_scene(), late = late_scene(), unplugged =
// unplugged_scene(), pipe = pipe_scene(), wall = wall_scene(), tasks = tasks_scene(), delete = delete_scene(),
// shutdown = shutdown_scene().
// known = the node names its options as the real node's main() does, with a short list, and ends with 0.
static int scene(int argc, char **argv) {
    port_init(argc, argv);
    port_sched_start("main");
    std::string name = port_conf("scene", "");
    if (name == "known") {
        port_conf_known("dir seed scene serial# net_port_#");
        _exit(0);
    }
    if (name == "console") _exit(console_scene());
    if (name == "restart") _exit(restart_scene());
    if (name == "clock") _exit(clock_scene());
    if (name == "readings") _exit(readings_scene());
    if (name == "mac") _exit(mac_scene());
    if (name == "line") _exit(line_scene());
    if (name == "late") _exit(late_scene());
    if (name == "unplugged") _exit(unplugged_scene());
    if (name == "missing") _exit(missing_scene());
    if (name == "pipe") _exit(pipe_scene());
    if (port_conf_int("err_full", 0)) fill_stderr();
    if (name == "wall") _exit(wall_scene());
    if (name == "tasks") _exit(tasks_scene());
    if (name == "delete") _exit(delete_scene());
    if (name == "shutdown") _exit(shutdown_scene());
    if (name == "spin") port_task_create(spinner, nullptr, "spinner", 2);
    if (name == "turns") {
        port_task_create(taker_of_turns, &g_had_turn[1], "other", 1);
        taker_of_turns(&g_had_turn[0]);
    }
    port_sleep_us((uint64_t)port_conf_int("for_s", 0) * 1000000);  // spin: the spinner never lets this end
    _exit(0);
}

// Starts a node with a scene; its stderr is <folder>/err, and `in` (when given) its standard input.
static pid_t node_start(const char *folder, std::vector<std::string> args, int in = -1) {
    std::filesystem::path dir = g_dir / folder;
    std::filesystem::create_directories(dir);
    args.insert(args.begin(), {"test", "--dir=" + dir.string(), "--seed=1"});
    pid_t child = unit_child::start([&] {
        std::vector<char *> argv;
        for (std::string &arg : args) argv.push_back(arg.data());
        argv.push_back(nullptr);
        signal(SIGPIPE, SIG_DFL);  // as a shell starts a program, whatever started this check
        if ((in < 0 || dup2(in, STDIN_FILENO) == STDIN_FILENO) && freopen((dir / "err").c_str(), "w", stderr))
            execv("/proc/self/exe", argv.data());
        return 98;
    });
    if (in >= 0) close(in);
    return child;
}

// The same, and waits for the node's end. Returns its exit code.
static int node(const char *folder, std::vector<std::string> args, int in = -1) {
    return unit_child::finish(node_start(folder, args, in));
}

static std::string file_of(const char *folder, const char *name) {
    std::ifstream file(g_dir / folder / name);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

static void test_a_task_that_never_waits_ends_the_node_with_70_and_its_name() {
    TEST_ASSERT_EQUAL(70, node("hang1", {"--scene=spin", "--for_s=20", "--hang_s=1"}));
    std::string said = file_of("hang1", "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "task spinner has not let go for 1 s"), said.c_str());
}

// Such a task holds the scheduler's lock most of the time, and the guard never waits for that lock.
static void test_a_task_that_only_reads_the_clock_ends_the_node_with_70() {
    TEST_ASSERT_EQUAL(70, node("hang7", {"--scene=spin", "--for_s=5", "--hang_s=1", "--watch=1"}));
}

static void test_the_guard_ends_the_node_when_its_error_output_takes_no_line() {
    TEST_ASSERT_EQUAL(70, node("hang8", {"--scene=spin", "--for_s=5", "--hang_s=1", "--err_full=1"}));
}

static void test_a_task_that_feeds_the_watchdog_is_alive() {
    TEST_ASSERT_EQUAL(0, node("hang2", {"--scene=spin", "--for_s=8", "--hang_s=3", "--feed=2"}));
}

static void test_a_node_whose_tasks_all_sleep_is_alive() {
    TEST_ASSERT_EQUAL(0, node("hang3", {"--scene=sleep", "--for_s=5", "--hang_s=2"}));
}

static void test_hang_s_0_is_no_guard() {
    TEST_ASSERT_EQUAL(0, node("hang4", {"--scene=spin", "--for_s=3", "--hang_s=0"}));
}

static void test_a_simulated_clock_has_no_guard() {
    TEST_ASSERT_EQUAL(0, node("hang5", {"--scene=spin", "--for_s=3", "--hang_s=1", "--clock=sim"}));
}

static void test_tasks_that_only_take_turns_are_alive() {
    TEST_ASSERT_EQUAL(0, node("hang6", {"--scene=turns", "--for_s=5", "--hang_s=2"}));
}

static void test_a_write_to_a_pipe_that_nobody_reads_fails_and_the_node_stays() {
    TEST_ASSERT_EQUAL(0, node("pipe", {"--scene=pipe"}));
}

static void test_tasks_a_queue_and_semaphores_as_the_firmware_uses_them() {
    TEST_ASSERT_EQUAL(0, node("tasks", {"--scene=tasks", "--clock=sim"}));
    TEST_ASSERT_EQUAL_STRING("binary 010;full 110;queue 12345 250;shared 6", file_of("tasks", "got").c_str());
}

static void assert_deleting_the_queue_ends_the_node(const std::string &at) {
    std::string folder = "del-" + at;
    TEST_ASSERT_EQUAL(70, node(folder.c_str(), {"--scene=delete", "--clock=sim", "--at=" + at}));
    std::string said = file_of(folder.c_str(), "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "is deleted while a task waits at it"), said.c_str());
}

static void test_deleting_a_queue_a_task_waits_at_for_an_item_ends_the_node_with_70() {
    assert_deleting_the_queue_ends_the_node("receive");
}

static void test_deleting_a_queue_a_task_waits_at_for_room_ends_the_node_with_70() {
    assert_deleting_the_queue_ends_the_node("send");
}

static void test_deleting_a_queue_whose_item_a_woken_task_has_not_taken_yet_ends_the_node_with_70() {
    assert_deleting_the_queue_ends_the_node("woken");
}

static void test_a_queue_whose_only_waiter_was_deleted_can_be_deleted() {
    TEST_ASSERT_EQUAL(0, node("del-gone", {"--scene=delete", "--clock=sim", "--at=gone"}));
}

// The firmware restarts by both names; on a board ESP.restart() is esp_restart().
static void test_a_restart_by_either_name_runs_the_shutdown_handlers_before_the_new_start() {
    TEST_ASSERT_EQUAL(0, node("down1", {"--scene=shutdown", "--clock=sim", "--how=class"}));
    TEST_ASSERT_EQUAL_STRING("first;handler;again", file_of("down1", "got").c_str());
    TEST_ASSERT_EQUAL(0, node("down2", {"--scene=shutdown", "--clock=sim"}));
    TEST_ASSERT_EQUAL_STRING("first;handler;again", file_of("down2", "got").c_str());
}

// ---- console lines at a given time: every check is a node of its own, its standard input made here ----
static int file_with(const char *folder, const char *text) {  // an open file that holds `text`
    std::filesystem::create_directories(g_dir / folder);
    std::ofstream(g_dir / folder / "in") << text;
    return open((g_dir / folder / "in").c_str(), O_RDONLY);
}

// The read end of a pipe that holds `text`. `more` gets the end to write on; without it nothing more comes.
static int pipe_with(const char *text, int *more = nullptr) {
    int ends[2];
    if (pipe(ends) != 0 || write(ends[1], text, strlen(text)) != (ssize_t)strlen(text)) return -1;
    if (more) *more = ends[1];
    else close(ends[1]);
    return ends[0];
}

static void test_a_timed_console_line_is_held_to_its_time_and_then_read_whole() {
    TEST_ASSERT_EQUAL(0, node("con1", {"--scene=console", "--clock=sim", "--at=0,4,5"},
                              file_with("con1", "@5 abc\n")));
    TEST_ASSERT_EQUAL_STRING("0=;4=;5=abc\n;5001", file_of("con1", "got").c_str());
}

// b and d are read with their time over; c has no time and waits behind the held lines.
static void test_console_lines_keep_their_order_and_a_line_whose_time_is_over_is_read_at_once() {
    TEST_ASSERT_EQUAL(0, node("con2", {"--scene=console", "--clock=sim", "--at=0,4,5"},
                              file_with("con2", "@5 a\n@5 b\nc\n@3 d\n")));
    TEST_ASSERT_EQUAL_STRING("0=;4=;5=a\nb\nc\nd\n;5001", file_of("con2", "got").c_str());
}

static void test_a_timed_line_the_firmware_has_begun_to_read_goes_back_whole_at_a_restart() {
    TEST_ASSERT_EQUAL(0, node("con2r", {"--scene=restart", "--clock=sim"}, file_with("con2r", "@5 ab\n")));
}

static void test_a_timed_line_whose_end_the_firmware_has_only_looked_at_goes_back_whole_at_a_restart() {
    TEST_ASSERT_EQUAL(0, node("con2p", {"--scene=restart", "--clock=sim", "--peek=1"}, file_with("con2p", "@5 ab\n")));
}

static void test_a_simulated_clock_takes_a_timed_line_only_from_a_file() {
    TEST_ASSERT_EQUAL(70, node("con3", {"--scene=console", "--clock=sim", "--at=0,5"}, pipe_with("@5 x\n")));
    std::string said = file_of("con3", "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(
        strstr(said.c_str(), "a console line with a time needs a file as standard input under a simulated clock"),
        said.c_str());
}

// What a real-clock node wrote into got: its first line, and the node time of the line's first byte.
static void assert_line_not_before(const char *folder, const char *line, unsigned long ms) {
    std::string got = file_of(folder, "got");
    TEST_ASSERT_EQUAL_STRING((std::string("=") + line + ";").c_str(),
                             got.c_str() + got.find_first_not_of("0123456789"));
    TEST_ASSERT_GREATER_OR_EQUAL_UINT64(ms, strtoull(got.c_str(), nullptr, 10));
}

static void test_the_real_clock_takes_a_timed_line_from_a_pipe() {
    TEST_ASSERT_EQUAL(0, node("con3r", {"--scene=console"}, pipe_with("@300 x\n")));
    assert_line_not_before("con3r", "x\n", 300);
}

static void test_a_line_without_a_time_is_read_from_a_pipe_under_a_simulated_clock() {
    TEST_ASSERT_EQUAL(0, node("con3p", {"--scene=console", "--clock=sim", "--at=0"}, pipe_with("plain\n")));
    TEST_ASSERT_EQUAL_STRING("0=plain\n;1", file_of("con3p", "got").c_str());
}

// The check is the air of one node: its first line is "GO <first>" (the air time of the node's start, and the
// free time when it gives one), and every WAIT is granted as asked or, when `answer` is given, answered with
// that air time; with `cut` the air is gone before the line end of its answer. Returns the node's exit
// code; `asked` gets its WAITs. A node that still asks after 60 real
// seconds fails the check (tearDown() ends it): one that asks for ever keeps the limit below from running out.
static int node_with_air(const char *folder, std::vector<std::string> args, int in, const char *first,
                         std::string *asked = nullptr, unsigned long long answer = 0, bool cut = false) {
    std::string path = (g_dir / (std::string(folder) + ".air")).string();
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path.c_str(), sizeof addr.sun_path - 1);
    int door = socket(AF_UNIX, SOCK_STREAM, 0);
    TEST_ASSERT_EQUAL(0, bind(door, (sockaddr *)&addr, sizeof addr));
    TEST_ASSERT_EQUAL(0, listen(door, 1));
    args.push_back("--clock=sim:unix:" + path);
    pid_t child = node_start(folder, args, in);
    pollfd waiting{door, POLLIN, 0};
    int air = poll(&waiting, 1, 20000) == 1 ? accept(door, nullptr, nullptr) : -1;
    close(door);
    TEST_ASSERT_GREATER_OR_EQUAL(0, air);
    timeval limit{20, 0};  // a node that says nothing for 20 s ends the check
    setsockopt(air, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    FILE *from_node = fdopen(air, "r");
    dprintf(air, "GO %s\n", first);
    char line[64];
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool in_time = true;
    for (unsigned long long until; (in_time = std::chrono::steady_clock::now() < end) &&
                                   fgets(line, sizeof line, from_node) && sscanf(line, "WAIT %llu", &until) == 1;) {
        if (asked) *asked += std::to_string(until) + " ";
        dprintf(air, "GO %llu%s", answer ? answer : until, cut ? "" : "\n");
        if (cut) break;
    }
    fclose(from_node);
    TEST_ASSERT_TRUE_MESSAGE(in_time, "the node still asked the air after 60 real seconds");
    return unit_child::finish(child);
}

// The node's time 0 is air time 1 s.
static void test_with_an_air_the_time_of_a_console_line_counts_in_the_airs_clock() {
    TEST_ASSERT_EQUAL(0, node_with_air("con4", {"--scene=console", "--at=0,4,5"}, file_with("con4", "@1005 x\n"),
                                       "1000000"));
    TEST_ASSERT_EQUAL_STRING("0=;4=;5=x\n;5001", file_of("con4", "got").c_str());
}

static void test_a_console_that_printed_before_its_begin_still_reads() {
    TEST_ASSERT_EQUAL(0, node("con3e", {"--scene=console", "--clock=sim", "--at=0", "--early=1"}, pipe_with("plain\n")));
    TEST_ASSERT_EQUAL_STRING("0=plain\n;1", file_of("con3e", "got").c_str());
}

// The last line has its "@<ms> " in the middle: only a line's start counts.
static void test_an_at_sign_without_digits_and_a_blank_or_inside_a_line_is_no_time() {
    TEST_ASSERT_EQUAL(0, node("con5", {"--scene=console", "--clock=sim", "--at=0"},
                              file_with("con5", "@home\n@12x\n@ x\nat@5 x\n")));
    TEST_ASSERT_EQUAL_STRING("0=@home\n@12x\n@ x\nat@5 x\n;1", file_of("con5", "got").c_str());
}

// The node says through a pipe of its own that it looked and found nothing; only then the line's rest is written.
static void test_a_timed_line_that_comes_in_pieces_is_collected() {
    int more = -1, told[2];
    TEST_ASSERT_EQUAL(0, pipe(told));
    pid_t child = node_start("con6", {"--scene=console", "--tell=" + std::to_string(told[1])},
                             pipe_with("@300 ab", &more));
    close(told[1]);
    pollfd waiting{told[0], POLLIN, 0};
    char byte;
    ssize_t looked = poll(&waiting, 1, 20000) == 1 ? read(told[0], &byte, 1) : -1;
    close(told[0]);
    ssize_t written = write(more, "c\n", 2);
    close(more);
    TEST_ASSERT_EQUAL_MESSAGE(1, looked, "the node did not say that it found nothing at its first look");
    TEST_ASSERT_EQUAL(2, written);
    TEST_ASSERT_EQUAL(0, unit_child::finish(child));
    assert_line_not_before("con6", "abc\n", 300);
}

// ---- --clock_start_ms: the node's clock starts there, each check is a node of its own ----------------
static void test_the_simulated_clock_and_its_wall_time_start_at_clock_start_ms() {
    TEST_ASSERT_EQUAL(0, node("clk1", {"--scene=clock", "--clock=sim", "--clock_start_ms=5000"}));
    TEST_ASSERT_EQUAL_STRING("5000000 1767225605000000;5002000", file_of("clk1", "got").c_str());
    TEST_ASSERT_EQUAL(0, node("clk0", {"--scene=clock", "--clock=sim"}));
    TEST_ASSERT_EQUAL_STRING("0 1767225600000000;2000", file_of("clk0", "got").c_str());
}

static void test_a_new_wall_time_moves_neither_the_nodes_clock_nor_a_sleep() {
    TEST_ASSERT_EQUAL(0, node("wall", {"--scene=wall", "--clock=sim"}));
    TEST_ASSERT_EQUAL_STRING("2000 3600002000;4000 -3599998000;3000", file_of("wall", "got").c_str());
}

static void test_the_real_clock_starts_at_clock_start_ms() {
    TEST_ASSERT_EQUAL(0, node("clk2", {"--scene=clock", "--clock_start_ms=5000"}));
    uint64_t started_us = strtoull(file_of("clk2", "got").c_str(), nullptr, 10);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT64(5000000, started_us);
    // The node writes this right after its start: a start value counted in another unit is far above.
    TEST_ASSERT_LESS_THAN_UINT64(5000000 + 60000000, started_us);
}

// The node starts at air time 1000 us with its own clock at 5 s: its sleep of 2000 us ends at air time 3000 us.
static void test_with_an_air_clock_start_ms_moves_the_nodes_time_and_not_the_airs() {
    std::string asked;
    TEST_ASSERT_EQUAL(0, node_with_air("clk3", {"--scene=clock", "--clock_start_ms=5000"}, -1, "1000", &asked));
    TEST_ASSERT_EQUAL_STRING("3000 ", asked.c_str());
    TEST_ASSERT_EQUAL_STRING("5000000 1767225605000000;5002000", file_of("clk3", "got").c_str());
}

// The air leaves the time up to 10000 us free: the node's sleep ends before that, so it does not ask.
static void test_with_clock_start_ms_the_airs_free_time_is_used_without_asking() {
    std::string asked;
    TEST_ASSERT_EQUAL(0, node_with_air("clk3f", {"--scene=clock", "--clock_start_ms=5000"}, -1, "1000 10000", &asked));
    TEST_ASSERT_EQUAL_STRING("", asked.c_str());
    TEST_ASSERT_EQUAL_STRING("5000000 1767225605000000;5002000", file_of("clk3f", "got").c_str());
}

// The free time is the first air time the node has to ask for: a sleep that ends exactly there is asked, a
// sleep that ends 1 us before it is not.
static void test_a_sleep_that_ends_at_the_airs_free_time_is_asked() {
    std::string at, before;
    TEST_ASSERT_EQUAL(0, node_with_air("free0", {"--scene=clock"}, -1, "1000 3000", &at));
    TEST_ASSERT_EQUAL_STRING("3000 ", at.c_str());
    TEST_ASSERT_EQUAL(0, node_with_air("free1", {"--scene=clock"}, -1, "1000 3001", &before));
    TEST_ASSERT_EQUAL_STRING("", before.c_str());
}

// A reading moves the node's clock by 1 us. The air's first line gives the free time 1002; its answers
// to a WAIT give none, so after the first WAIT every reading asks.
static void test_a_reading_that_reaches_the_airs_free_time_asks_the_air() {
    std::string asked;
    TEST_ASSERT_EQUAL(0, node_with_air("read1", {"--scene=readings"}, -1, "1000 1002", &asked));
    TEST_ASSERT_EQUAL_STRING("1 2 3 ", file_of("read1", "got").c_str());
    TEST_ASSERT_EQUAL_STRING("1002 1003 ", asked.c_str());
}

static void test_after_a_radio_write_the_air_is_told_the_nodes_time_before_a_reading_moves_it() {
    std::string asked;
    TEST_ASSERT_EQUAL(0, node_with_air("read2", {"--scene=readings", "--wrote=1"}, -1, "1000 5000", &asked));
    TEST_ASSERT_EQUAL_STRING("1000 1001 1002 1003 ", asked.c_str());
}

static void test_an_answer_to_a_radio_write_that_names_another_time_ends_the_node() {
    TEST_ASSERT_EQUAL(69, node_with_air("read3", {"--scene=readings", "--wrote=1"}, -1, "1000 5000", nullptr, 1001));
    std::string said = file_of("read3", "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "answer to a radio write"), said.c_str());
}

static void test_a_node_whose_air_is_not_there_ends_with_69_and_says_so() {
    TEST_ASSERT_EQUAL(69, node("noair", {"--scene=clock", "--clock=sim:unix:" + (g_dir / "none.air").string()}));
    std::string said = file_of("noair", "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "cannot connect to the air's clock socket"), said.c_str());
}

static void test_with_an_air_and_clock_start_ms_a_console_line_counts_in_the_airs_clock() {
    TEST_ASSERT_EQUAL(0, node_with_air("clk3c", {"--scene=console", "--at=0,4,5", "--clock_start_ms=5000"},
                                       file_with("clk3c", "@1005 x\n"), "1000000"));
    TEST_ASSERT_EQUAL_STRING("0=;4=;5=x\n;5001", file_of("clk3c", "got").c_str());
}

static void test_an_answer_of_the_air_before_the_nodes_start_ends_the_node() {
    TEST_ASSERT_EQUAL(69, node_with_air("clk4", {"--scene=clock", "--clock_start_ms=5000"}, -1, "1000", nullptr, 999));
    std::string said = file_of("clk4", "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "no valid GO line from the air"), said.c_str());
}

static void test_an_answer_the_air_did_not_finish_ends_the_node() {
    TEST_ASSERT_EQUAL(69, node_with_air("clk7", {"--scene=clock"}, -1, "1000", nullptr, 0, true));
    TEST_ASSERT_EQUAL_STRING("node: clock: the air is gone\n", file_of("clk7", "err").c_str());
}

static void test_a_clock_start_ms_below_zero_is_refused() {
    TEST_ASSERT_EQUAL(64, node("clk5", {"--scene=clock", "--clock=sim", "--clock_start_ms=-1"}));
}

static void assert_start_ends_naming(const char *folder, const char *option, const char *named) {
    TEST_ASSERT_EQUAL_MESSAGE(64, node(folder, {"--scene=known", option}), option);
    std::string said = file_of(folder, "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), named), said.c_str());
}

// --clock takes its three forms and nothing that only begins like one.
static void test_a_clock_of_no_listed_form_ends_the_start() {
    for (const char *clock : {"--clock=simx", "--clock=sim:tcp:1", "--clock=fake"})
        assert_start_ends_naming("clk6", clock, "--clock is real, sim or sim:unix:<path>");
}

// Controls: a speed that has a name, and a file, which has no speed.
static void test_a_serial_line_that_does_not_take_the_speed_is_named() {
    int side = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    TEST_ASSERT_TRUE(side >= 0 && grantpt(side) == 0 && unlockpt(side) == 0);
    const std::string option = "--serial1=" + std::string(ptsname(side));
    TEST_ASSERT_EQUAL(0, node("line1", {"--scene=line", option, "--baud=1234"}));
    TEST_ASSERT_EQUAL_STRING(("node: " + option.substr(2) + ": cannot be set to 1234 baud\n").c_str(),
                             file_of("line1", "err").c_str());
    TEST_ASSERT_EQUAL(0, node("line2", {"--scene=line", option, "--baud=9600"}));
    TEST_ASSERT_EQUAL_STRING("", file_of("line2", "err").c_str());
    TEST_ASSERT_EQUAL(0, node("line6", {"--scene=line", option, "--baud=9600", "--next=1234"}));
    TEST_ASSERT_EQUAL_STRING(file_of("line1", "err").c_str(), file_of("line6", "err").c_str());
    close(side);
    TEST_ASSERT_EQUAL(0, node("line3", {"--scene=line", "--serial1=/dev/null", "--baud=1234"}));
    TEST_ASSERT_EQUAL_STRING("", file_of("line3", "err").c_str());
}

static void test_a_port_that_is_not_there_is_tried_once_a_second() {
    TEST_ASSERT_EQUAL(0, node("line5", {"--scene=missing", "--serial1=" + (g_dir / "line5/nothing").string()}));
}

static void test_a_receiver_unplugged_while_it_is_opened_is_read_when_it_is_back() {
    TEST_ASSERT_EQUAL(0, node("line4", {"--scene=unplugged", "--serial1=" + (g_dir / "line4/receiver").string()}));
    const std::string said = file_of("line4", "err");
    TEST_ASSERT_NOT_NULL(strstr(said.c_str(), "node: serial1: lost, opening it again\nnode: serial1: opened\n"));
    // A speed that it does not take is named when it is back, not when it went away.
    const std::string port = "--serial1=" + (g_dir / "line7/receiver").string();
    TEST_ASSERT_EQUAL(0, node("line7", {"--scene=unplugged", port, "--baud=1234"}));
    TEST_ASSERT_EQUAL_STRING(("node: serial1: lost, opening it again\nnode: " + port.substr(2) +
                              ": cannot be set to 1234 baud\nnode: serial1: opened\n").c_str(),
                             file_of("line7", "err").c_str());
}

static void test_a_receiver_that_comes_while_it_is_opened_gets_what_is_written() {
    TEST_ASSERT_EQUAL(0, node("late", {"--scene=late", "--serial1=" + (g_dir / "late/receiver").string()}));
}

// ---- the hardware address in <folder>/mac (core/src/instance.cpp port_mac()) ------------------------
static bool has_mac(const std::string &folder, const std::string &bytes) {
    return std::filesystem::exists(g_dir / folder / "mac") && file_of(folder.c_str(), "mac") == bytes;
}

static void put_mac(const std::string &folder, const std::string &bytes) {
    std::filesystem::create_directories(g_dir / folder);
    std::ofstream(g_dir / folder / "mac", std::ios::binary) << bytes;
    TEST_ASSERT_TRUE_MESSAGE(has_mac(folder, bytes), "the check could not make its file");
}

static void test_a_kept_hardware_address_stays_whatever_the_seed() {
    TEST_ASSERT_EQUAL(0, node("mac1", {"--scene=mac", "--clock=sim"}));
    std::string first = file_of("mac1", "got");
    TEST_ASSERT_EQUAL(12, first.size());
    TEST_ASSERT_EQUAL(0, node("mac1", {"--scene=mac", "--clock=sim", "--seed=7"}));
    TEST_ASSERT_EQUAL_STRING(first.c_str(), file_of("mac1", "got").c_str());
    // Control: the seed does make the address, where none is kept.
    TEST_ASSERT_EQUAL(0, node("mac2", {"--scene=mac", "--clock=sim", "--seed=7"}));
    TEST_ASSERT_TRUE(first != file_of("mac2", "got"));
}

static void test_an_address_that_is_written_in_part_is_not_kept_and_the_next_start_makes_it() {
    TEST_ASSERT_EQUAL(73, node("mac3", {"--scene=mac", "--clock=sim", "--room=3"}));
    TEST_ASSERT_FALSE(std::filesystem::exists(g_dir / "mac3/mac"));
    TEST_ASSERT_EQUAL(0, node("mac3", {"--scene=mac", "--clock=sim"}));
    TEST_ASSERT_EQUAL(6, file_of("mac3", "mac").size());
}

static void assert_the_address_file_ends_the_node_and_stays(const std::string &bytes) {
    std::string folder = "mac-" + bytes;
    put_mac(folder, bytes);
    TEST_ASSERT_EQUAL(73, node(folder.c_str(), {"--scene=mac", "--clock=sim"}));
    TEST_ASSERT_TRUE(has_mac(folder, bytes));
    std::string said = file_of(folder.c_str(), "err");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(said.c_str(), "no hardware address can be read"), said.c_str());
}

static void test_an_empty_address_file_ends_the_node_and_stays_as_it_is() {
    assert_the_address_file_ends_the_node_and_stays("");
}

// A link that points to itself opens for nobody, whoever runs the check.
static void test_an_address_file_that_does_not_open_ends_the_node_and_stays() {
    std::filesystem::create_directories(g_dir / "mac4");
    std::filesystem::create_symlink("mac", g_dir / "mac4/mac");
    TEST_ASSERT_EQUAL(73, node("mac4", {"--scene=mac", "--clock=sim"}));
    TEST_ASSERT_TRUE(std::filesystem::is_symlink(g_dir / "mac4/mac"));
}

static void test_a_link_whose_file_is_gone_is_no_missing_file() {
    for (std::string name : {"mac", "node.conf"}) {
        std::filesystem::path link = g_dir / ("link-" + name) / name;
        std::filesystem::create_directories(link.parent_path());
        std::filesystem::create_symlink("gone", link);
        TEST_ASSERT_EQUAL_MESSAGE(name == "mac" ? 73 : 64,
                                  node(("link-" + name).c_str(), {"--scene=mac", "--clock=sim"}), name.c_str());
        TEST_ASSERT_TRUE_MESSAGE(std::filesystem::is_symlink(link), name.c_str());
        TEST_ASSERT_NOT_NULL(strstr(file_of(("link-" + name).c_str(), "err").c_str(), link.c_str()));
    }
}

static void test_an_address_file_of_fewer_than_6_bytes_ends_the_node_and_stays_as_it_is() {
    assert_the_address_file_ends_the_node_and_stays("abc");
}

static void test_an_address_file_of_more_than_6_bytes_ends_the_node_and_stays_as_it_is() {
    assert_the_address_file_ends_the_node_and_stays("abcdefg");
}

// Their microseconds are counted in 64 bits, where a far too large number came out as another time.
static void test_a_time_that_is_not_from_0_to_32_bits_ends_the_start() {
    for (std::string name : {"epoch", "clock_start_ms", "loop_step_us"}) {
        for (const char *value : {"-5", "4294967296"})
            assert_start_ends_naming("num1", ("--" + name + "=" + value).c_str(),
                                     "--epoch, --clock_start_ms, --loop_step_us: 0 to 4294967295");
        TEST_ASSERT_EQUAL(0, node("num1", {"--scene=mac", "--clock=sim", "--" + name + "=4294967295"}));
    }
}

static void test_a_number_too_large_to_hold_ends_the_start() {
    assert_start_ends_naming("num2", "--seed=99999999999999999999", "not a number: --seed=99999999999999999999");
}

static void test_an_argument_of_no_listed_name_ends_the_start_with_the_name() {
    assert_start_ends_naming("opt1", "--sead=5", "unknown option: sead (");
    const char *list = ". The options: dir seed scene serial# net_port_#\n";
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(file_of("opt1", "err").c_str(), list), "the line ends with the list");
}

static void test_a_line_of_node_conf_of_no_listed_name_ends_the_start_with_the_name() {
    std::filesystem::create_directories(g_dir / "opt2");
    std::ofstream(g_dir / "opt2/node.conf") << "seed=5\nsead=5\n";
    assert_start_ends_naming("opt2", "--serial1=/dev/null", "unknown option: sead (");
}

// The rest of a long comment is no setting. Control: a long comment that fits, and a last line without its end.
static void test_a_line_of_node_conf_that_is_too_long_ends_the_start() {
    std::filesystem::create_directories(g_dir / "long");
    std::ofstream(g_dir / "long/node.conf") << "#" << std::string(1022, 'x') << "serial1=/dev/null\n";
    assert_start_ends_naming("long", "--seed=5", "a line of node.conf is too long");
    std::ofstream(g_dir / "long/node.conf") << "#" << std::string(1021, 'x') << "\nserial1=/dev/null";
    TEST_ASSERT_EQUAL(0, node("long", {"--scene=known"}));
}

static void test_listed_names_and_a_listed_name_with_a_number_start() {
    TEST_ASSERT_EQUAL(0, node("opt3", {"--scene=known", "--serial1=/dev/null", "--net_port_80=8080"}));
}

static void test_a_name_with_a_number_needs_its_number_and_nothing_else() {
    assert_start_ends_naming("opt4", "--serial=x", "unknown option: serial (");
    assert_start_ends_naming("opt5", "--net_port_x=1", "unknown option: net_port_x (");
    assert_start_ends_naming("opt6", "--net_port_80x=1", "unknown option: net_port_80x (");
    assert_start_ends_naming("opt7", "--seed1=1", "unknown option: seed1 (");
}

static void test_a_name_with_a_blank_or_a_number_sign_is_no_name() {
    assert_start_ends_naming("opt8", "--dir seed=1", "not key=value: dir seed=1");
    assert_start_ends_naming("opt9", "--serial#=x", "not key=value: serial#=x");
}

// char is unsigned on the ESP32 and so in the node: the unit checks read a byte above 127 as the node does.
static void test_a_char_is_unsigned_in_the_unit_checks_as_in_the_node() {
    volatile char above_127 = static_cast<char>(0xE4);
    TEST_ASSERT_TRUE(above_127 > 0);
}

int main(int argc, char **args) {
    for (int i = 1; i < argc; i++)
        if (!strncmp(args[i], "--scene=", 8)) return scene(argc, args);
    // A folder of this run alone: two runs at once with one TMPDIR do not empty each other's.
    std::string made = (std::filesystem::temp_directory_path() / "test_softnode_core-XXXXXX").string();
    if (!mkdtemp(made.data())) return perror(made.c_str()), 1;
    std::filesystem::path dir = g_dir = made;
    if (FILE *f = fopen((dir / "node.conf").c_str(), "w")) {
        fputs("# a comment\nboth=file\nonly_file=file\nnumber=7\n", f);
        fclose(f);
    }
    std::string dir_arg = "--dir=" + dir.string();
    char program[] = "test", clock[] = "--clock=sim", seed[] = "--seed=2", both[] = "--both=argument";
    char *argv[] = {program, dir_arg.data(), clock, seed, both};
    port_init(5, argv);

    UNITY_BEGIN();
    RUN_TEST(test_an_argument_wins_over_the_file);
    RUN_TEST(test_the_file_gives_what_no_argument_names);
    RUN_TEST(test_an_unknown_key_gives_the_default);
    RUN_TEST(test_the_seed_gives_the_same_numbers_on_every_computer);
    RUN_TEST(test_simulated_time_moves_one_microsecond_per_reading);
    RUN_TEST(test_simulated_wall_time_starts_at_the_given_second);
    RUN_TEST(test_a_task_that_never_waits_ends_the_node_with_70_and_its_name);
    RUN_TEST(test_a_task_that_only_reads_the_clock_ends_the_node_with_70);
    RUN_TEST(test_the_guard_ends_the_node_when_its_error_output_takes_no_line);
    RUN_TEST(test_a_task_that_feeds_the_watchdog_is_alive);
    RUN_TEST(test_a_node_whose_tasks_all_sleep_is_alive);
    RUN_TEST(test_hang_s_0_is_no_guard);
    RUN_TEST(test_a_simulated_clock_has_no_guard);
    RUN_TEST(test_tasks_that_only_take_turns_are_alive);
    RUN_TEST(test_a_write_to_a_pipe_that_nobody_reads_fails_and_the_node_stays);
    RUN_TEST(test_tasks_a_queue_and_semaphores_as_the_firmware_uses_them);
    RUN_TEST(test_deleting_a_queue_a_task_waits_at_for_an_item_ends_the_node_with_70);
    RUN_TEST(test_deleting_a_queue_a_task_waits_at_for_room_ends_the_node_with_70);
    RUN_TEST(test_deleting_a_queue_whose_item_a_woken_task_has_not_taken_yet_ends_the_node_with_70);
    RUN_TEST(test_a_queue_whose_only_waiter_was_deleted_can_be_deleted);
    RUN_TEST(test_a_restart_by_either_name_runs_the_shutdown_handlers_before_the_new_start);
    RUN_TEST(test_a_timed_console_line_is_held_to_its_time_and_then_read_whole);
    RUN_TEST(test_console_lines_keep_their_order_and_a_line_whose_time_is_over_is_read_at_once);
    RUN_TEST(test_a_timed_line_the_firmware_has_begun_to_read_goes_back_whole_at_a_restart);
    RUN_TEST(test_a_timed_line_whose_end_the_firmware_has_only_looked_at_goes_back_whole_at_a_restart);
    RUN_TEST(test_a_simulated_clock_takes_a_timed_line_only_from_a_file);
    RUN_TEST(test_the_real_clock_takes_a_timed_line_from_a_pipe);
    RUN_TEST(test_a_line_without_a_time_is_read_from_a_pipe_under_a_simulated_clock);
    RUN_TEST(test_with_an_air_the_time_of_a_console_line_counts_in_the_airs_clock);
    RUN_TEST(test_a_console_that_printed_before_its_begin_still_reads);
    RUN_TEST(test_an_at_sign_without_digits_and_a_blank_or_inside_a_line_is_no_time);
    RUN_TEST(test_a_timed_line_that_comes_in_pieces_is_collected);
    RUN_TEST(test_the_simulated_clock_and_its_wall_time_start_at_clock_start_ms);
    RUN_TEST(test_a_new_wall_time_moves_neither_the_nodes_clock_nor_a_sleep);
    RUN_TEST(test_the_real_clock_starts_at_clock_start_ms);
    RUN_TEST(test_with_an_air_clock_start_ms_moves_the_nodes_time_and_not_the_airs);
    RUN_TEST(test_with_clock_start_ms_the_airs_free_time_is_used_without_asking);
    RUN_TEST(test_a_sleep_that_ends_at_the_airs_free_time_is_asked);
    RUN_TEST(test_a_reading_that_reaches_the_airs_free_time_asks_the_air);
    RUN_TEST(test_after_a_radio_write_the_air_is_told_the_nodes_time_before_a_reading_moves_it);
    RUN_TEST(test_an_answer_to_a_radio_write_that_names_another_time_ends_the_node);
    RUN_TEST(test_a_node_whose_air_is_not_there_ends_with_69_and_says_so);
    RUN_TEST(test_with_an_air_and_clock_start_ms_a_console_line_counts_in_the_airs_clock);
    RUN_TEST(test_an_answer_of_the_air_before_the_nodes_start_ends_the_node);
    RUN_TEST(test_an_answer_the_air_did_not_finish_ends_the_node);
    RUN_TEST(test_a_clock_start_ms_below_zero_is_refused);
    RUN_TEST(test_a_clock_of_no_listed_form_ends_the_start);
    RUN_TEST(test_a_kept_hardware_address_stays_whatever_the_seed);
    RUN_TEST(test_an_address_that_is_written_in_part_is_not_kept_and_the_next_start_makes_it);
    RUN_TEST(test_an_empty_address_file_ends_the_node_and_stays_as_it_is);
    RUN_TEST(test_an_address_file_that_does_not_open_ends_the_node_and_stays);
    RUN_TEST(test_a_link_whose_file_is_gone_is_no_missing_file);
    RUN_TEST(test_an_address_file_of_fewer_than_6_bytes_ends_the_node_and_stays_as_it_is);
    RUN_TEST(test_an_address_file_of_more_than_6_bytes_ends_the_node_and_stays_as_it_is);
    RUN_TEST(test_a_time_that_is_not_from_0_to_32_bits_ends_the_start);
    RUN_TEST(test_a_number_too_large_to_hold_ends_the_start);
    RUN_TEST(test_an_argument_of_no_listed_name_ends_the_start_with_the_name);
    RUN_TEST(test_a_line_of_node_conf_of_no_listed_name_ends_the_start_with_the_name);
    RUN_TEST(test_a_line_of_node_conf_that_is_too_long_ends_the_start);
    RUN_TEST(test_listed_names_and_a_listed_name_with_a_number_start);
    RUN_TEST(test_a_serial_line_that_does_not_take_the_speed_is_named);
    RUN_TEST(test_a_port_that_is_not_there_is_tried_once_a_second);
    RUN_TEST(test_a_receiver_unplugged_while_it_is_opened_is_read_when_it_is_back);
    RUN_TEST(test_a_receiver_that_comes_while_it_is_opened_gets_what_is_written);
    RUN_TEST(test_a_name_with_a_number_needs_its_number_and_nothing_else);
    RUN_TEST(test_a_name_with_a_blank_or_a_number_sign_is_no_name);
    RUN_TEST(test_a_char_is_unsigned_in_the_unit_checks_as_in_the_node);
    int failed = UNITY_END();
    std::filesystem::remove_all(dir);
    return failed;
}
