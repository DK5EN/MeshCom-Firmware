// What msg_store_sd.cpp takes from the board, on the host: a card in memory with switchable faults, a bus that is
// counted, settings, and the shutdown hook.
#pragma once

#include <Arduino.h>
#include <mesh_log.h>

#include <limits.h>
#include <map>
#include <memory>
#include <string>

#define FILE_READ   "r"
#define FILE_APPEND "a"
#define ESP_OK 0
#define pdMS_TO_TICKS(ms) (ms)

typedef void *TaskHandle_t;
inline bool g_other_task = false;   // true: the caller is not the loop task
inline TaskHandle_t xTaskGetCurrentTaskHandle()
{
    static int loop, other;
    return g_other_task ? &other : &loop;
}
inline void vTaskDelay(int) {}
inline void esp_task_wdt_reset() {}
inline void (*g_shutdown)() = nullptr;   // kept over setUp: the store registers once
inline unsigned g_shutdown_hooks = 0;
inline int esp_register_shutdown_handler(void (*fn)())
{
    g_shutdown = fn;
    g_shutdown_hooks++;
    return ESP_OK;
}
inline uint32_t g_random = 1000;
inline uint32_t esp_random() { return g_random; }

inline unsigned g_ps_allocs = 0;
inline void *ps_malloc(size_t n)
{
    g_ps_allocs++;
    return malloc(n);
}
inline void *ps_realloc(void *p, size_t n) { return realloc(p, n); }

struct CardFake
{
    std::map<std::string, std::string> files;
    bool open_fails = false, remove_fails = false, rename_fails = false, seek_fails = false;
    // a pulled card: write() and close() report success all the same
    size_t write_loses = 0;          // bytes missing at the end of a block write
    bool gone_after_write = false;   // nothing opens after a block write
    size_t read_fails_at = SIZE_MAX; // no byte from this offset on can be read
};
inline CardFake g_card;

struct BusFake
{
    bool held = false;
    unsigned takes = 0, gives = 0, nested = 0, unlocked = 0, stray = 0;
    unsigned busy = 0;                // the next takes fail
    unsigned busy_after = UINT_MAX;   // all takes after this many successful ones fail
};
inline BusFake g_bus;
inline void card_access() { if(!g_bus.held) g_bus.unlocked++; }

class File
{
public:
    File() = default;
    explicit File(const std::string &name) : name_(new std::string(name)) {}
    explicit operator bool() const { return (bool)name_; }
    size_t size() const { card_access(); return g_card.files[*name_].size(); }
    size_t position() const { card_access(); return pos_; }
    bool seek(size_t p)
    {
        card_access();
        if(g_card.seek_fails || p > g_card.files[*name_].size())
            return false;
        pos_ = p;
        return true;
    }
    int read(uint8_t *buf, size_t n)
    {
        card_access();
        const std::string &f = g_card.files[*name_];
        const size_t end = f.size() < g_card.read_fails_at ? f.size() : g_card.read_fails_at;
        const size_t got = pos_ >= end ? 0 : (end - pos_ < n ? end - pos_ : n);
        memcpy(buf, f.data() + pos_, got);
        pos_ += got;
        return (int)got;
    }
    size_t write(uint8_t c) { card_access(); g_card.files[*name_] += (char)c; return 1; }
    size_t write(const uint8_t *buf, size_t n)
    {
        card_access();
        const size_t kept = n > g_card.write_loses ? n - g_card.write_loses : 0;
        g_card.files[*name_].append((const char *)buf, kept);
        if(g_card.gone_after_write)
            g_card.open_fails = true;
        return n;
    }
    void close() { name_.reset(); }

private:
    std::shared_ptr<std::string> name_;
    size_t pos_ = 0;
};

class SDFake
{
public:
    bool exists(const char *n) { card_access(); return g_card.files.count(n) != 0; }
    File open(const char *n, const char *mode)
    {
        if(g_card.open_fails || (mode[0] == 'r' && !exists(n)))
            return File();
        card_access();
        g_card.files[n];
        return File(n);
    }
    bool remove(const char *n) { card_access(); return !g_card.remove_fails && g_card.files.erase(n) != 0; }
    bool rename(const char *from, const char *to)
    {
        if(g_card.rename_fails || !exists(from) || exists(to))
            return false;
        g_card.files[to] = g_card.files[from];
        g_card.files.erase(from);
        return true;
    }
};
inline SDFake SD;

struct SettingsFake
{
    bool node_persist_to_sd = false, node_persist_to_flash = false, node_immediate_save = false;
};
inline SettingsFake meshcom_settings;
inline bool bSDDected = true;

inline unsigned g_saves = 0;
inline void save_settings() { g_saves++; }

inline bool tdeck_sd_bus_take(const char *)
{
    if(g_bus.busy > 0)
    {
        g_bus.busy--;
        return false;
    }
    if(g_bus.takes >= g_bus.busy_after)
        return false;
    if(g_bus.held)
        g_bus.nested++;
    g_bus.held = true;
    g_bus.takes++;
    return true;
}
inline void tdeck_sd_bus_give()
{
    if(!g_bus.held)
        g_bus.stray++;
    g_bus.held = false;
    g_bus.gives++;
}
