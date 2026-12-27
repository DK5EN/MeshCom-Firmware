// The node's tasks and its one clock.
//
// Every task is a thread, but only one runs at a time (the one holding the baton, g_current) and it is
// switched only where it waits. So the order of everything a node does depends on its clock, its code and its
// input alone: with a simulated clock a run repeats exactly. The idle task runs when nobody else can: it moves
// the clock to the next waker (simulated time: as far as the grant allows; real time: it sleeps).
#include "port.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
enum State { READY, RUNNING, BLOCKED, DEAD };
using Lock = std::unique_lock<std::mutex>;
using SteadyClock = std::chrono::steady_clock;
}  // namespace

struct PortTask {
    std::string name;
    int prio = 0;
    State state = READY;
    uint64_t wake_us = PORT_FOREVER;  // BLOCKED: when the wait ends by itself
    PortWait *waiting = nullptr;      // in port_wait(): the wait object, until the task runs again
    uint64_t seq = 0;                 // order among ready tasks of one priority
    std::condition_variable cv;
    void (*fn)(void *) = nullptr;
    void *arg = nullptr;
};

struct PortWait {
    std::deque<PortTask *> waiters;
};

namespace {
std::mutex g_m;                      // guards everything below
std::vector<PortTask *> g_tasks;     // in creation order: ties are broken the same way in every run
PortTask *g_current = nullptr;
thread_local PortTask *t_self = nullptr;
uint64_t g_seq = 0;
std::condition_variable g_idle;      // ends the idle task's sleep early
std::atomic<uint64_t> g_life{0};     // raised whenever a task lets go or says it is alive: the hang guard's sign

bool g_sim = false;
uint64_t g_sim_now = 0;              // simulated time
port_grant_fn g_grant_fn = nullptr;
void *g_grant_ctx = nullptr;
SteadyClock::time_point g_t0 = SteadyClock::now();
int64_t g_epoch_us = 0;              // simulated wall time at node start
int64_t g_wall_offset_us = 0;        // what settimeofday() moved

[[noreturn]] void die(const char *why) {
    fprintf(stderr, "node: %s\n", why);
    exit(70);
}

uint64_t now_locked() {
    if (g_sim) return g_sim_now;
    return (uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(SteadyClock::now() - g_t0).count();
}

// Simulated time moves to want_us. With a coordinator (the simulated air) the node asks and waits for its
// answer; the answer may be earlier than want_us, then the node asks again from there.
void advance_sim(uint64_t want_us) {
    while (g_grant_fn && g_sim_now < want_us) {
        uint64_t granted = g_grant_fn(g_sim_now, want_us, g_grant_ctx);
        if (granted < g_sim_now) die("clock grant went backwards");
        g_sim_now = std::min(granted, want_us);
    }
    g_sim_now = std::max(g_sim_now, want_us);
}

void make_ready(PortTask *t) {
    if (t->waiting) {
        auto &q = t->waiting->waiters;
        q.erase(std::remove(q.begin(), q.end(), t), q.end());
    }
    t->state = READY;
    t->wake_us = PORT_FOREVER;
    t->seq = ++g_seq;
}

// Hands the baton to the best ready task. The idle task is always ready or running, so there is one.
void hand_over() {
    g_life++;
    uint64_t now = now_locked();
    for (PortTask *t : g_tasks)
        if (t->state == BLOCKED && t->wake_us <= now) make_ready(t);  // its time ran out
    PortTask *best = nullptr;
    for (PortTask *t : g_tasks)
        if (t->state == READY &&
            (!best || t->prio > best->prio || (t->prio == best->prio && t->seq < best->seq)))
            best = t;
    if (!best) die("no task can run");
    best->state = RUNNING;
    g_current = best;
    best->cv.notify_one();
}

// The calling task stops running (its state is already set) and returns when it has the baton again.
void switch_away(Lock &lk, PortTask *self) {
    hand_over();
    self->cv.wait(lk, [&] { return g_current == self; });
}

void idle_task(void *) {
    PortTask *self = t_self;
    Lock lk(g_m);
    for (;;) {
        uint64_t next = PORT_FOREVER;
        bool ready = false;
        for (PortTask *t : g_tasks) {
            if (t->state == BLOCKED) next = std::min(next, t->wake_us);
            if (t->state == READY) ready = true;
        }
        if (!ready) {
            if (next == PORT_FOREVER) die("every task waits forever");
            if (g_sim) advance_sim(next);
            else g_idle.wait_until(lk, g_t0 + std::chrono::microseconds(next));
        }
        make_ready(self);
        switch_away(lk, self);
    }
}

// The hang guard, real clock only. One task runs at a time, so a task that never waits holds the whole
// node: after `limit_s` seconds in a row without a sign of life from a task that is not the idle task
// the node ends, and whoever started it sees a dead program. The guard counts its own seconds and reads
// no clock: a stopped program or a sleeping PC is no hang. It never waits for the scheduler's lock.
void hang_guard(long limit_s) {
    std::string name;
    bool idle = true;
    uint64_t seen = g_life;
    for (long still = 0; still < limit_s;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        // A task that reads the clock in a loop holds the lock most of the time. Never free: the last reading stays.
        Lock lk{g_m, std::defer_lock};
        for (int tries = 0; tries < 100 && !lk.try_lock(); tries++) usleep(1000);
        if (lk) {
            name = g_current->name;
            idle = g_current->fn == idle_task;
        }
        uint64_t life = g_life;
        still = (life == seen && !idle) ? still + 1 : 0;
        seen = life;
    }
    pollfd err{STDERR_FILENO, POLLOUT, 0};  // the task may be stuck in a write to the same full pipe
    if (poll(&err, 1, 0) == 1) dprintf(err.fd, "node: task %s has not let go for %ld s\n", name.c_str(), limit_s);
    _exit(70);  // no clean-up: a task is stuck, maybe inside a lock
}

void *thread_main(void *p) {
    PortTask *self = (PortTask *)p;
    t_self = self;
    {
        Lock lk(g_m);
        self->cv.wait(lk, [&] { return g_current == self; });
    }
    self->fn(self->arg);
    port_task_delete(nullptr);
    return nullptr;
}

PortTask *self_or_die() {
    if (!t_self) die("called from a thread that is not a task of the node");
    return t_self;
}
}  // namespace

extern "C" {

// ---- clock ----
void port_clock_setup(int sim, int64_t epoch_us, uint64_t start_us) {  // from port_init()
    g_sim = sim != 0;
    g_epoch_us = epoch_us;
    g_sim_now = start_us;
    g_t0 = SteadyClock::now() - std::chrono::microseconds(start_us);
}

int port_clock_is_sim(void) { return g_sim; }

void port_clock_set_grant(port_grant_fn fn, void *ctx) {
    Lock lk(g_m);
    g_grant_fn = fn;
    g_grant_ctx = ctx;
}

uint64_t port_now_us(void) {
    Lock lk(g_m);
    // A reading costs 1 us of simulated time, so code that only watches the clock (while (millis() - t0 < n);) ends.
    if (g_sim) advance_sim(g_sim_now + 1);
    return now_locked();
}

uint64_t port_peek_us(void) {
    Lock lk(g_m);
    return now_locked();
}

int64_t port_wall_us(void) {
    Lock lk(g_m);
    if (g_sim) return g_epoch_us + (int64_t)g_sim_now + g_wall_offset_us;
    auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(now).count() + g_wall_offset_us;
}

void port_wall_set_us(int64_t wall_us) {
    int64_t before = port_wall_us();
    Lock lk(g_m);
    g_wall_offset_us += wall_us - before;
}

// ---- tasks ----
void port_sched_start(const char *main_task_name) {
    PortTask *main_task = new PortTask;
    main_task->name = main_task_name;
    main_task->prio = 1;  // the Arduino loop task's priority
    main_task->state = RUNNING;
    t_self = main_task;
    {
        Lock lk(g_m);
        g_tasks.push_back(main_task);
        g_current = main_task;
    }
    port_task_create(idle_task, nullptr, "idle", INT_MIN);
    long hang_s = port_conf_int("hang_s", 60);
    if (!g_sim && hang_s > 0) std::thread(hang_guard, hang_s).detach();
}

void port_alive(void) { g_life++; }

PortTask *port_task_create(void (*fn)(void *), void *arg, const char *name, int priority) {
    PortTask *t = new PortTask;
    t->name = name ? name : "";
    t->prio = priority;
    t->fn = fn;
    t->arg = arg;
    {
        Lock lk(g_m);
        t->seq = ++g_seq;
        g_tasks.push_back(t);
    }
    pthread_t th;
    if (pthread_create(&th, nullptr, thread_main, t) != 0) die("cannot start a task thread");
    pthread_detach(th);
    return t;
}

void port_task_delete(PortTask *task) {
    PortTask *self = self_or_die();
    Lock lk(g_m);
    if (!task) task = self;
    if (std::find(g_tasks.begin(), g_tasks.end(), task) == g_tasks.end()) return;  // already gone
    make_ready(task);  // leaves any wait list
    task->state = DEAD;
    g_tasks.erase(std::remove(g_tasks.begin(), g_tasks.end(), task), g_tasks.end());
    if (task != self) return;  // its thread stays parked and is never run again
    hand_over();
    lk.unlock();
    delete self;
    pthread_exit(nullptr);
}

PortTask *port_task_self(void) { return t_self; }

const char *port_task_name(PortTask *task) {
    if (!task) task = t_self;
    return task ? task->name.c_str() : "";
}

int port_task_count(void) {
    Lock lk(g_m);
    return (int)g_tasks.size();
}

void port_sleep_us(uint64_t us) {
    if (us == 0) return port_yield();
    PortTask *self = self_or_die();
    Lock lk(g_m);
    self->state = BLOCKED;
    self->wake_us = now_locked() + us;
    switch_away(lk, self);
}

void port_yield(void) {
    PortTask *self = self_or_die();
    Lock lk(g_m);
    make_ready(self);
    switch_away(lk, self);
}

PortWait *port_wait_new(void) { return new PortWait; }

void port_wait_free(PortWait *w) {
    if (!w) return;
    Lock lk(g_m);
    for (PortTask *t : g_tasks)  // a waiter, or a task made ready that has not run since, would go on in freed memory
        if (t->waiting == w) die("a queue or semaphore is deleted while a task waits at it");
    delete w;
}

void port_wait(PortWait *w, uint64_t timeout_us) {
    PortTask *self = self_or_die();
    Lock lk(g_m);
    if (timeout_us == 0) return;
    self->state = BLOCKED;
    uint64_t now = now_locked();
    self->wake_us = timeout_us > PORT_FOREVER - now ? PORT_FOREVER : now + timeout_us;
    self->waiting = w;
    w->waiters.push_back(self);
    switch_away(lk, self);
    self->waiting = nullptr;
}

void port_wake_one(PortWait *w) {
    Lock lk(g_m);
    if (w->waiters.empty()) return;
    make_ready(w->waiters.front());
    g_idle.notify_all();
}

}  // extern "C"
