// T-Deck chat messages on the SD card (F17), see msg_store.h for the file format.
#include "msg_store_sd.h"
#include "msg_store.h"

#ifndef MSG_STORE_HOST   // test/test_tdeck_msg_persist brings its own card, clock and settings
#include <Arduino.h>
#include <SD.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <configuration.h>
#include <esp32/esp32_flash.h>       // meshcom_settings
#include "tdeck_extern.h"            // bSDDected
#include "tdeck_helpers.h"           // tdeck_sd_bus_take/give
#include "mesh_log.h"
#endif

#define MSG_STORE_CHUNK 4096

// JSON working memory in PSRAM: internal heap is what WiFi needs (TD-20)
struct PsramAllocator : ArduinoJson::Allocator
{
    void *allocate(size_t n) override { return ps_malloc(n); }
    void deallocate(void *p) override { free(p); }
    void *reallocate(void *p, size_t n) override { return ps_realloc(p, n); }
};
static PsramAllocator s_psram;

static MsgWriteBuf s_buf;
static char *s_line = NULL;
static uint32_t s_next_id = 0;
static bool s_failed = false;
static uint32_t s_failed_at = 0;
static TaskHandle_t s_task = NULL;

bool tdeck_msg_store_on()
{
    static bool no_card_logged = false;
    if(!meshcom_settings.node_persist_to_sd)
        return false;
    if(!bSDDected && !no_card_logged)
    {
        no_card_logged = true;
        mlog('W', "store.fail what=messages why=no_card");
    }
    return bSDDected;
}

// esp_restart() from any path; only on the loop task, which owns the buffer
static void msg_store_shutdown()
{
    if(xTaskGetCurrentTaskHandle() == s_task)
        tdeck_msg_store_flush();
}

static bool msg_store_ready()
{
    if(s_line != NULL)
        return true;
    char *line = (char *)ps_malloc(MSG_STORE_LINE_MAX);
    char *buf = (char *)ps_malloc(MSG_STORE_BUF_SIZE);
    if(line == NULL || buf == NULL)
    {
        free(line);
        free(buf);
        mlog('E', "store.fail what=messages why=no_mem");
        return false;
    }
    s_line = line;
    s_buf.attach(buf, MSG_STORE_BUF_SIZE);
    s_task = xTaskGetCurrentTaskHandle();
    if(esp_register_shutdown_handler(msg_store_shutdown) != ESP_OK)
        mlog('E', "store.fail what=messages why=no_shutdown_hook");
    return true;
}

uint32_t tdeck_msg_store_new_id()
{
    // random start: no collision with the ids already in the file, whether it was loaded or not
    if(s_next_id == 0)
        s_next_id = esp_random();
    if(++s_next_id == 0)
        s_next_id = 1;
    return s_next_id;
}

unsigned tdeck_msg_store_pending()
{
    return s_buf.count();
}

// Bus held. false: nothing or only part of the buffer reached the card.
static bool msg_store_write_locked()
{
    size_t size = 0;
    char last = '\n';
    if(SD.exists(MSG_STORE_FILE))
    {
        File f = SD.open(MSG_STORE_FILE, FILE_READ);
        if(!f)
            return false;
        size = f.size();
        if(size > 0 && (!f.seek(size - 1) || f.read((uint8_t *)&last, 1) != 1))
            last = 0;
        f.close();
    }

    if(!msgStoreRotate(SD, size, s_buf.size() + 1))
    {
        mlog('E', "store.fail what=messages why=rotate");
        return false;
    }
    if(size == 0)
        last = '\n';

    File f = SD.open(MSG_STORE_FILE, FILE_APPEND);
    if(!f)
        return false;
    size_t want = s_buf.size();
    // a line cut off by a power loss must not swallow the next one
    if(last != '\n')
    {
        f.write('\n');
        want++;
    }
    f.write((const uint8_t *)s_buf.data(), s_buf.size());
    f.close();

    // write() and close() can report success on a pulled card: read the size back
    File check = SD.open(MSG_STORE_FILE, FILE_READ);
    const bool ok = check && check.size() >= size + want;
    if(check)
        check.close();
    return ok;
}

void tdeck_msg_store_flush()
{
    // what is buffered is owed to the card, also when "to SD" has been switched off meanwhile
    if(s_buf.count() == 0 || !bSDDected)
        return;
    bool ok = false;
    if(tdeck_sd_bus_take("messages write"))   // a busy bus is logged by the take
    {
        ok = msg_store_write_locked();
        tdeck_sd_bus_give();
        if(!ok)
            mlog('E', "store.fail what=messages why=write");
    }
    if(!ok)
    {
        // the lines stay buffered; writing one twice is harmless
        s_failed = true;
        s_failed_at = millis();
        return;
    }
    if(s_buf.dropped() > 0)
        mlog('E', "store.fail what=messages why=dropped");
    s_failed = false;
    s_buf.clear();
}

static void msg_store_flush_if_due(bool urgent)
{
    const uint32_t now = millis();
    if(msgStoreFlushDue(s_buf.count(), s_buf.age(now), urgent || s_buf.hasDelete(), s_failed, now - s_failed_at))
        tdeck_msg_store_flush();
}

static void msg_store_push(const MsgRecord &r)
{
    // a delete is recorded whenever there is a card: its bubble may be in the file although "to SD" is off now
    if(!(r.del ? bSDDected : tdeck_msg_store_on()) || !msg_store_ready())
        return;
    JsonDocument doc(&s_psram);
    const size_t n = msgStoreEncode(doc, r, s_line, MSG_STORE_LINE_MAX);
    if(n == 0)
    {
        mlog('E', "store.fail what=messages why=encode");
        return;
    }
    if(s_buf.count() >= MSG_STORE_FLUSH_COUNT || s_buf.size() + n > MSG_STORE_BUF_SIZE)
        msg_store_flush_if_due(true);
    s_buf.push(r.id, r.del, s_line, n, millis());
    msg_store_flush_if_due(meshcom_settings.node_immediate_save);
}

void tdeck_msg_store_put(const MsgRecord &r)
{
    msg_store_push(r);
}

void tdeck_msg_store_delete(uint32_t id)
{
    if(id == 0)
        return;
    MsgRecord r;
    r.id = id;
    r.del = true;
    msg_store_push(r);
}

void tdeck_msg_store_tick()
{
    msg_store_flush_if_due(meshcom_settings.node_immediate_save);
}

void tdeck_msg_store_boot_note()
{
    if(!meshcom_settings.node_persist_to_flash || meshcom_settings.node_persist_to_sd)
        return;
    mlog('W', "store.drop what=messages why=flash_gone");
    meshcom_settings.node_persist_to_flash = false;   // nothing else can clear it: said once
    save_settings();
}

// The bus is held per card access only, so the display and audio go on in between.
static bool msg_store_take_retry(const char *what)
{
    for(int i = 0; i < 5; ++i)
    {
        if(tdeck_sd_bus_take(what))
            return true;
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return false;
}

static void msg_store_scan_file(const char *name, char *chunk, MsgLineSplitter &split,
                                void (*fn)(const MsgRecord &, void *), void *ctx, const JsonDocument *filter)
{
    if(!msg_store_take_retry("messages open"))
        return;
    File f;
    size_t start = 0;
    bool failed = false;
    if(SD.exists(name))
    {
        f = SD.open(name, FILE_READ);
        if(f)
        {
            start = msgStoreLoadStart(f.size());
            if(start > 0 && !f.seek(start))
                failed = true;
        }
        else
            failed = true;
    }
    tdeck_sd_bus_give();
    if(failed)
        mlog('E', "store.fail what=messages why=open");
    if(!f)
        return;

    JsonDocument doc(&s_psram);
    auto line = [&](const char *text, size_t len) {
        MsgRecord r;
        if(msgStoreDecode(doc, text, len, r, filter))
            fn(r, ctx);
    };
    if(start > 0)
        split.skipPartial();
    bool complete = false;
    while(!failed)
    {
        if(!msg_store_take_retry("messages read"))
            break;
        const int n = f.read((uint8_t *)chunk, MSG_STORE_CHUNK);
        if(n <= 0)
            complete = f.position() >= f.size();   // asked while the bus is held
        tdeck_sd_bus_give();
        if(n <= 0)
            break;
        split.feed(chunk, (size_t)n, line);
        esp_task_wdt_reset();
        vTaskDelay(1);
    }
    split.finish(line);
    if(!failed && !complete)
        mlog('E', "store.fail what=messages why=read");   // the rest of the file is not loaded

    // a close writes nothing to a file opened for reading, so it goes on without the bus if that stays busy
    const bool held = msg_store_take_retry("messages close");
    f.close();
    if(held)
        tdeck_sd_bus_give();
}

void tdeck_msg_store_scan(void (*fn)(const MsgRecord &r, void *ctx), void *ctx, bool ids_only)
{
    if(!tdeck_msg_store_on() || !msg_store_ready())
        return;
    char *chunk = (char *)ps_malloc(MSG_STORE_CHUNK);
    if(chunk == NULL)
    {
        mlog('E', "store.fail what=messages why=no_mem");
        return;
    }
    MsgLineSplitter split(s_line, MSG_STORE_LINE_MAX);
    JsonDocument filter(&s_psram);   // the pass that only picks the bubbles copies no text
    filter["i"] = filter["g"] = filter["d"] = true;
    const JsonDocument *keep = ids_only ? &filter : nullptr;
    msg_store_scan_file(MSG_STORE_OLD_FILE, chunk, split, fn, ctx, keep);
    msg_store_scan_file(MSG_STORE_FILE, chunk, split, fn, ctx, keep);
    free(chunk);
}
