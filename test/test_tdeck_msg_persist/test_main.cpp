// Native test for the T-Deck chat messages on the SD card (F17): line format, line splitting, choice of what comes back
// after a boot, write buffer, flush and rotation rules (src/t-deck/msg_store.h), and the card side (msg_store_sd.cpp)
// against a card in memory (card_fake.h). The LVGL side is not host-runnable, its wiring is pinned as source text.
//
//   pio test -e native -f test_tdeck_msg_persist

#include <unity.h>

#include <string>
#include <vector>
#include <memory>
#include <algorithm>

#define MSG_STORE_HOST
#include "card_fake.h"
#include <t-deck/msg_store_sd.cpp>
#include <t-deck/msg_text.h>
#include <vector>
#include "repo_file.h"

void setUp(void)
{
    mc_test_set_millis(1000);
    g_card = CardFake();
    meshcom_settings = SettingsFake();
    meshcom_settings.node_persist_to_sd = true;
    bSDDected = true;
    s_buf.clear();
    s_failed = false;
    s_failed_at = 0;
    s_next_id = 0;
    g_bus = BusFake();
    g_other_task = false;
    g_random = 1000;
    g_saves = 0;
    Serial.clear();
}
// on every path of every test: the bus is taken for each card access, given back once, and never nested
void tearDown(void)
{
    TEST_ASSERT_FALSE_MESSAGE(g_bus.held, "bus not given back");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(g_bus.takes, g_bus.gives, "takes and gives differ");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, g_bus.nested, "bus taken twice");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, g_bus.stray, "bus given without a take");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, g_bus.unlocked, "card access without the bus");
}

typedef MsgSelect<16, 50> Select;

static char s_out[MSG_STORE_LINE_MAX];

static std::string enc(const MsgRecord &r)
{
    JsonDocument doc;
    const size_t n = msgStoreEncode(doc, r, s_out, sizeof(s_out));
    return std::string(s_out, n);
}

static MsgRecord msg(uint32_t id, const char *group, const char *body)
{
    MsgRecord r;
    r.id = id;
    r.group = group;
    r.time = "01.01.27 12:00";
    r.header = "DK5EN-1 -> 9999";
    r.body = body;
    return r;
}

static MsgRecord del(uint32_t id)
{
    MsgRecord r;
    r.id = id;
    r.del = true;
    return r;
}

// Runs `file` through splitter and decoder in small chunks, as the card reader does.
template <class F> static unsigned replay(const std::string &file, F fn, size_t start = 0)
{
    static char line[MSG_STORE_LINE_MAX];
    MsgLineSplitter split(line, sizeof(line));
    JsonDocument doc;
    unsigned n = 0;
    auto on = [&](const char *p, size_t len) {
        MsgRecord r;
        if(msgStoreDecode(doc, p, len, r))
        {
            n++;
            fn(r);
        }
    };
    if(start > 0)
        split.skipPartial();
    for(size_t i = start; i < file.size(); i += 333)
        split.feed(file.data() + i, file.size() - i < 333 ? file.size() - i : 333, on);
    split.finish(on);
    return n;
}

void test_round_trip_keeps_every_byte(void)
{
    const char *body = "say \"hi\" \\ back\\\\slash / Gr\xC3\xBC\xC3\x9F" "e \xF0\x9F\x98\x80 tab\there\nnew\rcr\x01\x1f end";
    MsgRecord r = msg(4294967295u, "9999", body);
    r.outgoing = true;
    r.header = "DK5EN-1,DK5EN-2 -> 9999";
    r.marker = 2;
    r.got = 2;
    r.total = 3;
    const std::string line = enc(r);
    TEST_ASSERT_TRUE(line.size() > 0);
    TEST_ASSERT_EQUAL_MESSAGE(line.size() - 1, line.find('\n'), "one record is one line");

    unsigned n = replay(line, [&](const MsgRecord &d) {
        TEST_ASSERT_EQUAL_UINT32(4294967295u, d.id);
        TEST_ASSERT_FALSE(d.del);
        TEST_ASSERT_TRUE(d.outgoing);
        TEST_ASSERT_EQUAL_STRING("9999", d.group);
        TEST_ASSERT_EQUAL_STRING(r.time, d.time);
        TEST_ASSERT_EQUAL_STRING(r.header, d.header);
        TEST_ASSERT_EQUAL_STRING(body, d.body);
        TEST_ASSERT_EQUAL_UINT8(2, d.marker);
        TEST_ASSERT_EQUAL_UINT8(2, d.got);
        TEST_ASSERT_EQUAL_UINT8(3, d.total);
    });
    TEST_ASSERT_EQUAL_UINT(1, n);
}

void test_too_long_body_is_cut_at_a_character(void)
{
    std::string body;
    while(body.size() < 3 * MSG_STORE_LINE_MAX)
        body += "\xC3\xBC\"";
    const std::string line = enc(msg(1, "9999", body.c_str()));
    TEST_ASSERT_TRUE(line.size() > MSG_STORE_LINE_MAX / 2);
    TEST_ASSERT_TRUE(line.size() <= MSG_STORE_LINE_MAX);
    unsigned n = replay(line, [&](const MsgRecord &d) {
        const std::string b = d.body;
        TEST_ASSERT_TRUE(body.compare(0, b.size(), b) == 0);
        TEST_ASSERT_TRUE_MESSAGE(b.back() != '\xC3', "no half character");
    });
    TEST_ASSERT_EQUAL_UINT(1, n);
}

void test_truncated_last_line_and_garbage_are_skipped(void)
{
    const std::string good = enc(msg(1, "9999", "one"));
    std::string file = good;
    file += "\n\nnot json at all\n[1,2]\n{\"i\":0,\"g\":\"x\"}\n{\"i\":5}\n{}\n";
    file += std::string("\0\0\0\xff\xfe{{{{[[[[\n", 14);
    file += enc(msg(2, "9999", "two"));
    const std::string cut = enc(msg(3, "9999", "three"));
    file += cut.substr(0, cut.size() / 2);   // power lost while writing

    std::string seen;
    replay(file, [&](const MsgRecord &d) { seen += d.body; seen += ';'; });
    TEST_ASSERT_EQUAL_STRING("one;two;", seen.c_str());

    // the writer starts a new line after a cut one: the next record survives
    file += "\n" + enc(msg(4, "9999", "four"));
    seen.clear();
    replay(file, [&](const MsgRecord &d) { seen += d.body; seen += ';'; });
    TEST_ASSERT_EQUAL_STRING("one;two;four;", seen.c_str());
}

void test_overlong_line_is_dropped_whole(void)
{
    std::string file(5 * MSG_STORE_LINE_MAX, 'x');
    file += enc(msg(1, "9999", "glued to the long line"));
    file += enc(msg(2, "9999", "after"));
    std::string seen;
    replay(file, [&](const MsgRecord &d) { seen += d.body; });
    TEST_ASSERT_EQUAL_STRING("after", seen.c_str());
}

void test_reading_from_the_middle_skips_the_partial_line(void)
{
    const std::string a = enc(msg(1, "9999", "a")), b = enc(msg(2, "9999", "b"));
    std::string seen;
    replay(a + b, [&](const MsgRecord &d) { seen += d.body; }, 5);
    TEST_ASSERT_EQUAL_STRING("b", seen.c_str());
}

void test_newest_50_per_chat_from_3_mb(void)
{
    const std::string pad(200, 'p');
    const char *groups[3] = {"9999", "DK5EN-2", "*"};
    std::string file;
    uint32_t id = 0;
    while(file.size() < 3u * 1024 * 1024)
    {
        ++id;
        file += enc(msg(id, groups[id % 3], pad.c_str()));
        if(id % 97 == 0)
            file += "garbage\n";
    }
    std::unique_ptr<Select> sel(new Select());
    replay(file, [&](const MsgRecord &r) { sel->add(r); });
    TEST_ASSERT_EQUAL_UINT(3, sel->used);
    for(uint32_t k = 1; k <= id; k++)
        TEST_ASSERT_EQUAL_MESSAGE(k > id - 150, sel->has(msg(k, groups[k % 3], "")), "newest 50 of each chat");
    TEST_ASSERT_TRUE(sizeof(Select) < 8 * 1024);
}

void test_delete_and_update_replay(void)
{
    std::unique_ptr<Select> sel(new Select());
    for(uint32_t i = 1; i <= 60; i++)
        sel->add(msg(i, "9999", ""));
    sel->add(del(60));
    sel->add(del(30));
    sel->add(msg(20, "9999", "further part"));   // same bubble, keeps its place
    sel->add(del(12345));                        // unknown id: nothing
    TEST_ASSERT_EQUAL_UINT(48, sel->chat[0].n);   // as live: a delete does not bring older ones back
    TEST_ASSERT_FALSE(sel->has(msg(60, "9999", "")));
    TEST_ASSERT_FALSE(sel->has(msg(30, "9999", "")));
    TEST_ASSERT_FALSE(sel->has(msg(10, "9999", "")));
    TEST_ASSERT_TRUE(sel->has(msg(11, "9999", "")));
    TEST_ASSERT_EQUAL_UINT32(11, sel->chat[0].id[0]);
    TEST_ASSERT_EQUAL_UINT32(59, sel->chat[0].id[47]);
}

void test_emptied_chat_is_gone_and_group_case_is_ignored(void)
{
    std::unique_ptr<Select> sel(new Select());
    sel->add(msg(1, "dk5en-2", ""));
    sel->add(msg(2, "DK5EN-2", ""));
    sel->add(msg(3, "9999", ""));
    TEST_ASSERT_EQUAL_UINT(2, sel->used);
    sel->add(del(1));
    sel->add(del(2));
    TEST_ASSERT_EQUAL_UINT(1, sel->used);
    TEST_ASSERT_TRUE(sel->has(msg(3, "9999", "")));
}

void test_only_the_most_recent_16_chats(void)
{
    std::unique_ptr<Select> sel(new Select());
    char g[8];
    for(uint32_t i = 1; i <= 20; i++)
    {
        snprintf(g, sizeof(g), "%u", (unsigned)i);
        sel->add(msg(i, g, ""));
        sel->add(msg(100 + i, "1", ""));   // chat 1 stays active
    }
    TEST_ASSERT_EQUAL_UINT(16, sel->used);
    TEST_ASSERT_TRUE(sel->has(msg(1, "1", "")));
    TEST_ASSERT_TRUE(sel->has(msg(20, "20", "")));
    TEST_ASSERT_FALSE(sel->has(msg(3, "3", "")));
}

void test_cut_never_splits_a_character(void)
{
    std::string body;
    for(int i = 0; i < 100; ++i)
        body += "\xC3\xBC";
    const MsgRecord r = msg(1, "9999", body.c_str());
    for(size_t cap = 90; cap < 130; ++cap)
    {
        JsonDocument doc;
        const size_t n = msgStoreEncode(doc, r, s_out, cap);
        TEST_ASSERT_TRUE(n > 0);
        TEST_ASSERT_TRUE_MESSAGE(n < cap, "one byte stays free behind the newline");
        unsigned found = replay(std::string(s_out, n), [&](const MsgRecord &d) {
            const size_t len = strlen(d.body);
            TEST_ASSERT_EQUAL_MESSAGE(0, len % 2, "half a character");
        });
        TEST_ASSERT_EQUAL_UINT(1, found);
    }
}

void test_the_newline_and_one_free_byte_are_reserved(void)
{
    const MsgRecord r = msg(1, "9999", "body");
    const size_t full = enc(r).size();
    JsonDocument doc;
    TEST_ASSERT_EQUAL_UINT(full, msgStoreEncode(doc, r, s_out, full + 1));
    const size_t n = msgStoreEncode(doc, r, s_out, full);
    TEST_ASSERT_TRUE(n > 0 && n < full);
    TEST_ASSERT_EQUAL_CHAR('\n', s_out[n - 1]);
}

// the part of an overlong line behind the buffer limit can look like a record of its own
void test_tail_of_an_overlong_line_is_not_a_record(void)
{
    std::string file(MSG_STORE_LINE_MAX + 1, 'x');
    file += enc(msg(1, "9999", "tail"));
    file += enc(msg(2, "9999", "after"));
    std::string seen;
    replay(file, [&](const MsgRecord &d) { seen += d.body; });
    TEST_ASSERT_EQUAL_STRING("after", seen.c_str());
}

void test_a_chat_slot_is_reused_empty(void)
{
    std::unique_ptr<Select> sel(new Select());
    char g[8];
    uint32_t id = 0;
    for(int chat = 1; chat <= 17; chat++)
    {
        snprintf(g, sizeof(g), "%d", chat);
        for(int k = 0; k < (chat == 17 ? 1 : 3); k++)
            sel->add(msg(++id, g, ""));
    }
    const int slot = sel->find("17");
    TEST_ASSERT_TRUE(slot >= 0);
    TEST_ASSERT_EQUAL_UINT(1, sel->chat[slot].n);
    TEST_ASSERT_FALSE(sel->has(msg(1, "17", "")));
}

// ---- write buffer ----

static std::string content(const MsgWriteBuf &b) { return std::string(b.data(), b.size()); }

void test_buffer_keeps_order_replaces_and_deletes(void)
{
    char mem[64];
    MsgWriteBuf b;
    b.attach(mem, sizeof(mem));
    TEST_ASSERT_TRUE(b.push(1, false, "a1;", 3, 100));
    TEST_ASSERT_TRUE(b.push(2, false, "b1;", 3, 200));
    TEST_ASSERT_TRUE(b.push(1, false, "a22;", 4, 300));
    TEST_ASSERT_EQUAL_STRING("a22;b1;", content(b).c_str());
    TEST_ASSERT_EQUAL_UINT(2, b.count());
    TEST_ASSERT_EQUAL_UINT32(900, b.age(1000));
    TEST_ASSERT_TRUE(b.push(1, true, "-a;", 3, 400));   // the delete line stays: part of "a" may be on the card
    TEST_ASSERT_EQUAL_STRING("b1;-a;", content(b).c_str());
    b.clear();
    TEST_ASSERT_EQUAL_UINT(0, b.count());
    TEST_ASSERT_EQUAL_UINT32(0, b.age(1000));
}

void test_buffer_stays_bounded_when_the_card_fails(void)
{
    char mem[256];
    MsgWriteBuf b;
    b.attach(mem, sizeof(mem));
    b.push(77, true, "del;", 4, 0);
    for(uint32_t i = 1; i <= 100; i++)
        b.push(i, false, "line;", 5, i);
    TEST_ASSERT_EQUAL_UINT(MSG_STORE_FLUSH_COUNT, b.count());
    TEST_ASSERT_EQUAL_UINT(91, b.dropped());
    TEST_ASSERT_TRUE_MESSAGE(content(b).compare(0, 4, "del;") == 0, "a delete is not given up for a message");

    char small[10];
    b.attach(small, sizeof(small));
    TEST_ASSERT_TRUE(b.push(1, false, "aaaa", 4, 0));
    TEST_ASSERT_TRUE(b.push(2, false, "bbbb", 4, 0));
    TEST_ASSERT_TRUE(b.push(3, false, "cccc", 4, 0));
    TEST_ASSERT_EQUAL_STRING("bbbbcccc", content(b).c_str());
    TEST_ASSERT_TRUE(b.push(2, false, "BBBBBBB", 7, 0));   // a grown line does not fit beside the newer one
    TEST_ASSERT_TRUE(b.size() <= sizeof(small));
    TEST_ASSERT_FALSE(b.push(4, false, "0123456789A", 11, 0));
}

// a replaced line keeps its place, also when an older line is given up to make room for it
void test_buffer_keeps_the_place_of_a_grown_line_after_a_drop(void)
{
    char mem[12];
    MsgWriteBuf b;
    b.attach(mem, sizeof(mem));
    b.push(1, false, "aaaa", 4, 0);
    b.push(2, false, "bbbb", 4, 0);
    b.push(3, false, "cccc", 4, 0);
    b.push(2, false, "BBBBBB", 6, 0);
    TEST_ASSERT_EQUAL_STRING("BBBBBBcccc", content(b).c_str());
    TEST_ASSERT_EQUAL_UINT(1, b.dropped());
    b.clear();
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, b.dropped(), "a written buffer starts counting again");
}

void test_flush_rules(void)
{
    TEST_ASSERT_FALSE(msgStoreFlushDue(0, MSG_STORE_FLUSH_MS, true, false, 0));
    TEST_ASSERT_FALSE(msgStoreFlushDue(9, MSG_STORE_FLUSH_MS - 1, false, false, 0));
    TEST_ASSERT_TRUE(msgStoreFlushDue(10, 0, false, false, 0));
    TEST_ASSERT_TRUE(msgStoreFlushDue(1, MSG_STORE_FLUSH_MS, false, false, 0));
    TEST_ASSERT_TRUE(msgStoreFlushDue(1, 0, true, false, 0));
    TEST_ASSERT_FALSE(msgStoreFlushDue(10, 0, true, true, MSG_STORE_RETRY_MS - 1));
    TEST_ASSERT_TRUE(msgStoreFlushDue(10, 0, true, true, MSG_STORE_RETRY_MS));
}

void test_rotation_and_load_window(void)
{
    TEST_ASSERT_FALSE(msgStoreRotateDue(0, MSG_STORE_FILE_MAX * 2));
    TEST_ASSERT_FALSE(msgStoreRotateDue(MSG_STORE_FILE_MAX - 100, 100));
    TEST_ASSERT_TRUE(msgStoreRotateDue(MSG_STORE_FILE_MAX - 100, 101));
    TEST_ASSERT_EQUAL_UINT32(0, (uint32_t)msgStoreLoadStart(MSG_STORE_FILE_MAX));
    TEST_ASSERT_EQUAL_UINT32(512u * 1024, (uint32_t)MSG_STORE_FILE_MAX);   // both files are read twice at boot
    TEST_ASSERT_EQUAL_UINT32(3u * 1024 * 1024 - 512u * 1024, (uint32_t)msgStoreLoadStart(3u * 1024 * 1024));
}

static std::string func_body(const std::string &src, const char *sig)
{
    const size_t a = src.find(sig);
    TEST_ASSERT_TRUE_MESSAGE(a != std::string::npos, sig);
    const size_t b = src.find("\n}\n", a);
    TEST_ASSERT_TRUE_MESSAGE(b != std::string::npos, sig);
    return src.substr(a, b - a);
}

// ---- card access (msg_store_sd.cpp) ----

static std::string card_file(const char *name = MSG_STORE_FILE) { return g_card.files[name]; }

struct ScanOut
{
    const Select *sel;
    std::string out;
};

static void select_cb(const MsgRecord &r, void *ctx) { ((Select *)ctx)->add(r); }

static void shown_cb(const MsgRecord &r, void *ctx)
{
    ScanOut &o = *(ScanOut *)ctx;
    if(!r.del && o.sel->has(r))
    {
        o.out += r.body;
        o.out += ';';
    }
}

// every record the scan hands out, in order: "id:body;" or "-id;"
static void every_cb(const MsgRecord &r, void *ctx)
{
    std::string &out = *(std::string *)ctx;
    out += r.del ? "-" + std::to_string(r.id) : std::to_string(r.id) + ":" + r.body;
    out += ';';
}

static std::string scanned(bool ids_only = false)
{
    std::string out;
    tdeck_msg_store_scan(every_cb, &out, ids_only);
    return out;
}

// the bodies that a load shows, through the real scan of both files, in two passes as the UI does
static std::string shown()
{
    const bool on = meshcom_settings.node_persist_to_sd;
    meshcom_settings.node_persist_to_sd = true;
    std::unique_ptr<Select> sel(new Select());
    ScanOut o{sel.get(), std::string()};
    tdeck_msg_store_scan(select_cb, sel.get(), true);
    tdeck_msg_store_scan(shown_cb, &o);
    meshcom_settings.node_persist_to_sd = on;
    return o.out;
}

static bool logged(const char *word) { return Serial.captured().find(word) != std::string::npos; }

static void put_and_write(uint32_t id, const char *body)
{
    tdeck_msg_store_put(msg(id, "9999", body));
    tdeck_msg_store_flush();
}

void test_delete_while_off_reaches_the_card(void)
{
    put_and_write(1, "one");
    put_and_write(2, "two");
    meshcom_settings.node_persist_to_sd = false;   // loaded before, switched off, then deleted
    tdeck_msg_store_delete(1);
    TEST_ASSERT_EQUAL_STRING("two;", shown().c_str());

    const std::string before = card_file();
    tdeck_msg_store_put(msg(3, "9999", "three"));   // a bubble is not written while off
    tdeck_msg_store_flush();
    TEST_ASSERT_TRUE(card_file() == before);
}

void test_delete_while_off_without_card_writes_nothing(void)
{
    meshcom_settings.node_persist_to_sd = false;
    bSDDected = false;
    tdeck_msg_store_delete(1);
    tdeck_msg_store_tick();
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
    TEST_ASSERT_TRUE(g_card.files.empty());
}

void test_failed_delete_is_retried_after_a_minute(void)
{
    put_and_write(1, "one");
    g_card.open_fails = true;
    tdeck_msg_store_delete(1);
    g_card.open_fails = false;
    mc_test_advance_millis(MSG_STORE_RETRY_MS - 1);
    tdeck_msg_store_tick();
    TEST_ASSERT_EQUAL_STRING("one;", shown().c_str());
    mc_test_advance_millis(1);
    tdeck_msg_store_tick();
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", shown().c_str(), "a pending delete is urgent");
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
}

// fills the file to its limit with lines no load shows
static std::string full_file()
{
    return std::string(MSG_STORE_FILE_MAX - 1, 'x') + "\n";
}

void test_full_file_is_rotated(void)
{
    g_card.files[MSG_STORE_FILE] = full_file();
    g_card.files[MSG_STORE_OLD_FILE] = "older\n";
    put_and_write(1, "one");
    TEST_ASSERT_EQUAL_UINT32(MSG_STORE_FILE_MAX, (uint32_t)card_file(MSG_STORE_OLD_FILE).size());
    TEST_ASSERT_EQUAL_STRING("one;", shown().c_str());
    TEST_ASSERT_EQUAL_CHAR('{', card_file()[0]);
}

// the cut line went away with the rotated file: the new file does not start with the repair newline
void test_rotated_file_starts_clean(void)
{
    g_card.files[MSG_STORE_FILE] = std::string(MSG_STORE_FILE_MAX, 'x');
    put_and_write(1, "one");
    TEST_ASSERT_EQUAL_UINT32(MSG_STORE_FILE_MAX, (uint32_t)card_file(MSG_STORE_OLD_FILE).size());
    TEST_ASSERT_EQUAL_CHAR('{', card_file()[0]);
}

void test_full_file_that_cannot_move_does_not_grow(void)
{
    for(int fault = 0; fault < 2; ++fault)
    {
        setUp();
        g_card.files[MSG_STORE_FILE] = full_file();
        g_card.files[MSG_STORE_OLD_FILE] = "older\n";
        g_card.remove_fails = fault == 0;
        g_card.rename_fails = fault == 1;
        put_and_write(1, "one");
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(MSG_STORE_FILE_MAX, (uint32_t)card_file().size(), "appended beyond the limit");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, tdeck_msg_store_pending(), "the line is kept");
        TEST_ASSERT_TRUE(Serial.captured().find("why=rotate") != std::string::npos);
    }
}

// nothing else can clear the old setting any more, so the note clears it itself
void test_old_flash_setting_is_named_once_at_boot(void)
{
    for(int c = 0; c < 4; ++c)
    {
        Serial.clear();
        g_saves = 0;
        const bool flash = (c & 1) != 0, sd = (c & 2) != 0;
        meshcom_settings.node_persist_to_flash = flash;
        meshcom_settings.node_persist_to_sd = sd;
        tdeck_msg_store_boot_note();
        TEST_ASSERT_EQUAL(c == 1, logged("why=flash_gone"));
        TEST_ASSERT_EQUAL_UINT(c == 1 ? 1 : 0, g_saves);
        TEST_ASSERT_EQUAL(flash && c != 1, meshcom_settings.node_persist_to_flash);
        TEST_ASSERT_EQUAL(sd, meshcom_settings.node_persist_to_sd);

        Serial.clear();   // the next boot
        tdeck_msg_store_boot_note();
        TEST_ASSERT_FALSE_MESSAGE(logged("why=flash_gone"), "said again at the next boot");
        TEST_ASSERT_EQUAL_UINT(c == 1 ? 1 : 0, g_saves);
    }
}

// ---- load: the real scan ----

void test_scan_reads_the_old_file_then_the_new_one(void)
{
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
    g_card.files[MSG_STORE_OLD_FILE] = enc(msg(1, "9999", "one")) + enc(msg(2, "9999", "two"));
    TEST_ASSERT_EQUAL_STRING("1:one;2:two;", scanned().c_str());
    g_card.files[MSG_STORE_FILE] = enc(msg(2, "9999", "two b")) + enc(del(1)) + enc(msg(3, "9999", "three"));
    TEST_ASSERT_EQUAL_STRING("1:one;2:two;2:two b;-1;3:three;", scanned().c_str());
    TEST_ASSERT_FALSE(logged("store.fail"));

    // a last line without its newline still counts, and does not run into the next file
    g_card.files[MSG_STORE_OLD_FILE] = enc(msg(1, "9999", "one"));
    g_card.files[MSG_STORE_OLD_FILE].pop_back();
    g_card.files[MSG_STORE_FILE] = enc(msg(2, "9999", "two"));
    g_card.files[MSG_STORE_FILE].pop_back();
    TEST_ASSERT_EQUAL_STRING("1:one;2:two;", scanned().c_str());

    // off, or no card: nothing is read
    meshcom_settings.node_persist_to_sd = false;
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
    meshcom_settings.node_persist_to_sd = true;
    bSDDected = false;
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
}

static void ids_cb(const MsgRecord &r, void *ctx)
{
    std::string &out = *(std::string *)ctx;
    out += std::to_string(r.id) + "|" + r.group + "|" + (r.del ? "d" : "") + r.time + r.header + r.body + ";";
}

// the first pass of a load needs no texts
void test_first_pass_parses_no_texts(void)
{
    g_card.files[MSG_STORE_FILE] = enc(msg(1, "9999", "one")) + enc(del(1)) + "{\"i\":2,\"g\":\"x\",\"b\":\"cu";
    std::string out;
    tdeck_msg_store_scan(ids_cb, &out, true);
    TEST_ASSERT_EQUAL_STRING("1|9999|;1||d;", out.c_str());
    TEST_ASSERT_EQUAL_STRING("1:one;-1;", scanned().c_str());
    TEST_ASSERT_EQUAL_STRING("1:;-1;", scanned(true).c_str());
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const std::string load = func_body(lv, "static void load_persisted_messages(void)\n{");
    TEST_ASSERT_TRUE(load.find("tdeck_msg_store_scan(msg_load_select_cb, sel, true)") != std::string::npos);
    TEST_ASSERT_TRUE(load.find("tdeck_msg_store_scan(msg_load_tab_cb, sel)") != std::string::npos);
}

// more than one read chunk
void test_scan_joins_lines_across_chunks(void)
{
    std::string want;
    for(uint32_t i = 1; i <= 200; i++)
    {
        g_card.files[MSG_STORE_FILE] += enc(msg(i, "9999", "a line of some length"));
        want += std::to_string(i) + ":a line of some length;";
    }
    TEST_ASSERT_TRUE(card_file().size() > 3 * MSG_STORE_CHUNK);
    TEST_ASSERT_TRUE(scanned() == want);
    TEST_ASSERT_FALSE(logged("store.fail"));
}

// a file copied there by hand: only its last MSG_STORE_FILE_MAX bytes, starting at a line
static void put_oversized_file()
{
    const std::string early = enc(msg(1, "9999", "early")), straddle = enc(msg(2, "9999", "straddle")),
                      late = enc(msg(3, "9999", "late"));
    // the read starts at the '{' of `straddle`, which is the tail of a line that began before it
    g_card.files[MSG_STORE_FILE] =
        early + "x" + straddle + std::string(MSG_STORE_FILE_MAX - straddle.size() - late.size(), '\n') + late;
}

void test_file_over_the_limit_is_read_from_its_end(void)
{
    put_oversized_file();
    TEST_ASSERT_EQUAL_STRING("3:late;", scanned().c_str());
    TEST_ASSERT_FALSE(logged("store.fail"));

    g_card.seek_fails = true;
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
    TEST_ASSERT_TRUE(logged("why=open"));
}

void test_unreadable_file_is_logged(void)
{
    const std::string one = enc(msg(1, "9999", "one"));
    g_card.files[MSG_STORE_FILE] = one + enc(msg(2, "9999", "two"));
    g_card.open_fails = true;
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
    TEST_ASSERT_TRUE(logged("why=open"));
    TEST_ASSERT_FALSE(logged("why=read"));

    g_card.open_fails = false;
    g_card.read_fails_at = one.size() + 4;
    Serial.clear();
    TEST_ASSERT_EQUAL_STRING("1:one;", scanned().c_str());
    TEST_ASSERT_TRUE(logged("why=read"));
    TEST_ASSERT_FALSE(logged("why=open"));
}

void test_busy_bus_at_load(void)
{
    g_card.files[MSG_STORE_FILE] = enc(msg(1, "9999", "one"));
    g_card.files[MSG_STORE_OLD_FILE] = enc(msg(9, "9999", "old"));
    g_bus.busy = 4;   // the fifth try gets it, for the first file
    TEST_ASSERT_EQUAL_STRING("9:old;1:one;", scanned().c_str());
    g_card.files.erase(MSG_STORE_OLD_FILE);

    g_bus = BusFake();
    g_bus.busy = UINT_MAX;   // never: nothing is touched
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());

    g_bus = BusFake();
    g_bus.busy_after = 2;   // both opens (no old file, then this one) work, then the bus stays busy: closed without it
    Serial.clear();
    TEST_ASSERT_EQUAL_STRING("", scanned().c_str());
    TEST_ASSERT_TRUE(logged("why=read"));
    g_bus.busy_after = UINT_MAX;
}

// ---- write: flush and reload ----

void test_cut_last_line_then_flush_and_reload(void)
{
    const std::string one = enc(msg(1, "9999", "one")), cut = enc(msg(2, "9999", "two")).substr(0, 20);
    for(int unreadable = 0; unreadable < 2; ++unreadable)
    {
        g_card = CardFake();
        g_card.files[MSG_STORE_FILE] = one + cut;
        if(unreadable)
            g_card.read_fails_at = one.size() + cut.size() - 1;   // the last byte: taken as a cut line
        put_and_write(3, "three");
        TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
        g_card.read_fails_at = SIZE_MAX;
        TEST_ASSERT_EQUAL_STRING("one;three;", shown().c_str());
    }
}

void test_no_empty_lines_on_a_healthy_file(void)
{
    g_card.files[MSG_STORE_FILE] = "";
    put_and_write(1, "one");
    put_and_write(2, "two");
    TEST_ASSERT_EQUAL_CHAR('{', card_file()[0]);
    TEST_ASSERT_TRUE(card_file().find("\n\n") == std::string::npos);
    TEST_ASSERT_EQUAL_STRING("one;two;", shown().c_str());
}

void test_short_write_is_detected_and_keeps_the_lines(void)
{
    const std::string one = enc(msg(1, "9999", "one"));
    // half a line missing; one byte missing behind a repaired cut line; card gone before the size can be read back
    for(int fault = 0; fault < 3; ++fault)
    {
        setUp();
        g_card.files[MSG_STORE_FILE] = fault == 1 ? one + "{\"i\":9" : one;
        if(fault == 2)
            g_card.gone_after_write = true;
        else
            g_card.write_loses = fault == 0 ? 20 : 1;
        put_and_write(2, "two");
        TEST_ASSERT_EQUAL_UINT_MESSAGE(1, tdeck_msg_store_pending(), "the line is given up");
        TEST_ASSERT_TRUE(logged("why=write"));

        g_card.gone_after_write = g_card.open_fails = false;
        g_card.write_loses = 0;
        tdeck_msg_store_flush();
        TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
        const std::string got = shown();
        TEST_ASSERT_TRUE_MESSAGE(got.compare(0, 8, "one;two;") == 0, got.c_str());   // twice is harmless
    }
}

void test_immediate_writes_on_put(void)
{
    meshcom_settings.node_immediate_save = true;
    tdeck_msg_store_put(msg(1, "9999", "one"));
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
    TEST_ASSERT_EQUAL_STRING("one;", shown().c_str());

    meshcom_settings.node_immediate_save = false;
    tdeck_msg_store_put(msg(2, "9999", "two"));
    mc_test_advance_millis(MSG_STORE_FLUSH_MS - 1);
    tdeck_msg_store_tick();
    TEST_ASSERT_EQUAL_UINT(1, tdeck_msg_store_pending());
    mc_test_advance_millis(1);
    tdeck_msg_store_tick();
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
    TEST_ASSERT_EQUAL_STRING("one;two;", shown().c_str());
}

void test_failed_write_pauses_and_success_ends_the_pause(void)
{
    mc_test_set_millis(10 * MSG_STORE_RETRY_MS);
    meshcom_settings.node_immediate_save = true;
    g_card.open_fails = true;
    tdeck_msg_store_put(msg(1, "9999", "one"));
    g_card.open_fails = false;
    tdeck_msg_store_put(msg(2, "9999", "two"));   // not a write per message while the card is bad
    TEST_ASSERT_EQUAL_UINT(2, tdeck_msg_store_pending());
    mc_test_advance_millis(MSG_STORE_RETRY_MS);
    tdeck_msg_store_tick();   // immediate: the retry does not wait 5 minutes
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());

    g_card.open_fails = true;
    tdeck_msg_store_put(msg(3, "9999", "three"));
    g_card.open_fails = false;
    tdeck_msg_store_flush();   // e.g. before a restart: it works
    tdeck_msg_store_put(msg(4, "9999", "four"));
    TEST_ASSERT_EQUAL_UINT_MESSAGE(0, tdeck_msg_store_pending(), "still paused after a good write");
    TEST_ASSERT_EQUAL_STRING("one;two;three;four;", shown().c_str());
}

void test_dropped_lines_are_logged_once(void)
{
    g_card.open_fails = true;
    for(uint32_t i = 1; i <= MSG_STORE_FLUSH_COUNT + 2; i++)
        tdeck_msg_store_put(msg(i, "9999", "x"));
    TEST_ASSERT_FALSE(logged("why=dropped"));
    g_card.open_fails = false;
    tdeck_msg_store_flush();
    TEST_ASSERT_TRUE(logged("why=dropped"));
    Serial.clear();
    put_and_write(100, "y");
    TEST_ASSERT_FALSE(logged("why=dropped"));
}

// big lines fill the buffer before the count does: it is written, nothing is given up
void test_full_buffer_is_written_before_the_next_line(void)
{
    const std::string pad(7000, 'p');
    for(uint32_t i = 1; i <= 5; i++)
        tdeck_msg_store_put(msg(i, "9999", (std::to_string(i) + pad).c_str()));
    tdeck_msg_store_flush();
    TEST_ASSERT_FALSE(logged("why=dropped"));
    const std::string file = card_file();
    TEST_ASSERT_EQUAL_UINT(5, (unsigned)std::count(file.begin(), file.end(), '\n'));
}

void test_buffered_lines_are_owed_to_the_card(void)
{
    tdeck_msg_store_put(msg(1, "9999", "one"));
    bSDDected = false;
    tdeck_msg_store_flush();
    TEST_ASSERT_EQUAL_UINT(1, tdeck_msg_store_pending());
    bSDDected = true;
    g_bus.busy = 1;   // busy bus: kept
    tdeck_msg_store_flush();
    TEST_ASSERT_EQUAL_UINT(1, tdeck_msg_store_pending());
    meshcom_settings.node_persist_to_sd = false;
    tdeck_msg_store_flush();
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
    TEST_ASSERT_EQUAL_STRING("one;", shown().c_str());
}

void test_shutdown_writes_on_the_loop_task_only(void)
{
    tdeck_msg_store_put(msg(1, "9999", "one"));
    TEST_ASSERT_TRUE(g_shutdown != nullptr);
    TEST_ASSERT_EQUAL_UINT(1, g_shutdown_hooks);
    g_other_task = true;   // esp_restart() from another task: the buffer is not its to touch
    g_shutdown();
    TEST_ASSERT_EQUAL_UINT(1, tdeck_msg_store_pending());
    TEST_ASSERT_EQUAL_UINT(0, g_bus.takes);
    g_other_task = false;
    g_shutdown();
    TEST_ASSERT_EQUAL_UINT(0, tdeck_msg_store_pending());
    TEST_ASSERT_EQUAL_STRING("one;", shown().c_str());
}

void test_new_ids_start_at_random_and_are_never_zero(void)
{
    g_random = 7;
    TEST_ASSERT_EQUAL_UINT32(8, tdeck_msg_store_new_id());
    TEST_ASSERT_EQUAL_UINT32(9, tdeck_msg_store_new_id());
    s_next_id = 0;
    g_random = 0xFFFFFFFFu;
    TEST_ASSERT_EQUAL_UINT32(1, tdeck_msg_store_new_id());
}

// ---- bubble texts (msg_text.h) ----

void test_bubble_texts_are_psram_blocks_of_their_own(void)
{
    const unsigned before = g_ps_allocs;
    MsgText empty;
    TEST_ASSERT_EQUAL_STRING("", empty.c_str());
    TEST_ASSERT_EQUAL_UINT(0, empty.length());
    TEST_ASSERT_TRUE(empty == MsgText(""));
    TEST_ASSERT_EQUAL_UINT(before, g_ps_allocs);

    MsgText a("hello");
    TEST_ASSERT_EQUAL_UINT(before + 1, g_ps_allocs);
    MsgText b(a);
    TEST_ASSERT_TRUE(a == b);
    TEST_ASSERT_TRUE(a.c_str() != b.c_str());
    b = "other";
    TEST_ASSERT_FALSE(a == b);
    b = a;
    b = *&b;
    TEST_ASSERT_EQUAL_STRING("hello", b.c_str());
    b = b.c_str() + 2;   // from its own text
    TEST_ASSERT_EQUAL_STRING("llo", b.c_str());
    TEST_ASSERT_EQUAL_UINT(3, b.length());

    const char *was = a.c_str();
    MsgText moved(std::move(a));
    TEST_ASSERT_TRUE(moved.c_str() == was);
    TEST_ASSERT_EQUAL_STRING("", a.c_str());
    a = std::move(moved);
    TEST_ASSERT_TRUE(a.c_str() == was);
    a = (const char *)nullptr;
    TEST_ASSERT_EQUAL_STRING("", a.c_str());
}

void test_bubble_list_is_in_psram(void)
{
    const unsigned before = g_ps_allocs;
    std::vector<int, MsgPsAlloc<int>> v;
    for(int i = 0; i < 100; ++i)
        v.push_back(i);
    v.erase(v.begin(), v.begin() + 50);
    TEST_ASSERT_TRUE(g_ps_allocs > before);
    TEST_ASSERT_EQUAL_INT(50, v.front());
}

// ---- wiring (source text) ----

// F17: "to SD" must have compiled-in saving code for chat messages.
void test_to_sd_saves_messages_in_every_build(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const std::string body = func_body(lv, "static void msg_tabs_add_message(const String &group, const MsgBubble &bubble)\n{");
    TEST_ASSERT_TRUE_MESSAGE(body.find("msg_store_bubble(") != std::string::npos, "no message saving call");
    TEST_ASSERT_TRUE_MESSAGE(lv.find("HEAP_TEST") == std::string::npos, "saving behind HEAP_TEST");
    const std::string sd = repo_slurp("src/t-deck/msg_store_sd.cpp");
    TEST_ASSERT_TRUE(sd.find("HEAP_TEST") == std::string::npos);
    TEST_ASSERT_TRUE(sd.find("SPIFFS") == std::string::npos);
}

void test_delete_load_and_sleep_are_wired(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    TEST_ASSERT_TRUE(func_body(lv, "static void bubble_delete_event_cb(lv_event_t * e)\n{").find("tdeck_msg_store_delete(") != std::string::npos);
    TEST_ASSERT_TRUE(func_body(lv, "void tdeck_reset_msg_tabs(void)\n{").find("load_persisted_messages()") != std::string::npos);
    const std::string load = func_body(lv, "static void msg_load_tab_cb(");
    TEST_ASSERT_TRUE(load.find("msg_focus_and_alert") == std::string::npos);
    TEST_ASSERT_TRUE(load.find("msg_store_bubble") == std::string::npos);
    const std::string cmd = repo_slurp("src/commands/cmd_system.cpp");
    TEST_ASSERT_TRUE(func_body(cmd, "static CmdEnd cmdDeepsleep(CmdCtx &ctx)\n{").find("tdeck_msg_store_flush()") != std::string::npos);
    TEST_ASSERT_TRUE(cmd.find("persistflash") == std::string::npos);
}

// TD-20: the bubbles of 16 chats do not fit in internal RAM, so their texts and the bubble list are in PSRAM.
void test_bubbles_are_kept_in_psram(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const size_t a = lv.find("struct MsgBubble\n{");
    const std::string bubble = lv.substr(a, lv.find("\n};", a) - a);
    TEST_ASSERT_TRUE_MESSAGE(bubble.find("String ") == std::string::npos, "a String member of MsgBubble is internal RAM");
    TEST_ASSERT_TRUE_MESSAGE(lv.find("std::vector<MsgBubble>") == std::string::npos, "bubble list in internal RAM");
    const std::string trim = func_body(lv, "static void msg_tabs_heap_trim(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(trim.find("MALLOC_CAP_SPIRAM) < MSG_PSRAM_FLOOR") != std::string::npos,
                             "the floor watches the pool the bubbles are in: trimming them frees no internal RAM");
}

void test_load_does_not_trim_and_logs_once(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const std::string each = func_body(lv, "static void msg_load_tab_cb(");
    TEST_ASSERT_TRUE_MESSAGE(each.find("msg_tabs_heap_trim") == std::string::npos, "the load trims what it loaded");
    TEST_ASSERT_TRUE_MESSAGE(each.find("mlog(") == std::string::npos, "a line per record");
    const std::string load = func_body(lv, "static void load_persisted_messages(void)\n{");
    TEST_ASSERT_TRUE_MESSAGE(load.find("op=load what=messages") != std::string::npos, "no summary line");
}

// the trim decides on free PSRAM, so the line has to show it
void test_trim_logs_free_psram(void)
{
    const std::string lv = repo_slurp("src/t-deck/lv_obj_functions.cpp");
    const std::string trim = func_body(lv, "static void msg_tabs_heap_trim(void)\n{");
    const size_t at = trim.find("ui.tab_trim what=trim");
    TEST_ASSERT_TRUE(at != std::string::npos);
    const std::string call = trim.substr(at, trim.find(';', at) - at);
    TEST_ASSERT_TRUE_MESSAGE(call.find("pfree=%u") != std::string::npos, "free PSRAM is not logged");
    TEST_ASSERT_TRUE(call.find("MALLOC_CAP_SPIRAM") != std::string::npos);
}

// the on-chip flash storage is gone: no web entry for it, one line at boot for a node that had it on
void test_old_flash_setting_has_no_web_entry(void)
{
    TEST_ASSERT_TRUE(repo_slurp("src/web_functions/web_page_info.cpp").find("node_persist_to_flash") == std::string::npos);
    TEST_ASSERT_TRUE(repo_slurp("src/t-deck/tdeck_main.cpp").find("tdeck_msg_store_boot_note()") != std::string::npos);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_round_trip_keeps_every_byte);
    RUN_TEST(test_too_long_body_is_cut_at_a_character);
    RUN_TEST(test_truncated_last_line_and_garbage_are_skipped);
    RUN_TEST(test_overlong_line_is_dropped_whole);
    RUN_TEST(test_reading_from_the_middle_skips_the_partial_line);
    RUN_TEST(test_newest_50_per_chat_from_3_mb);
    RUN_TEST(test_delete_and_update_replay);
    RUN_TEST(test_emptied_chat_is_gone_and_group_case_is_ignored);
    RUN_TEST(test_only_the_most_recent_16_chats);
    RUN_TEST(test_cut_never_splits_a_character);
    RUN_TEST(test_the_newline_and_one_free_byte_are_reserved);
    RUN_TEST(test_tail_of_an_overlong_line_is_not_a_record);
    RUN_TEST(test_a_chat_slot_is_reused_empty);
    RUN_TEST(test_buffer_keeps_the_place_of_a_grown_line_after_a_drop);
    RUN_TEST(test_buffer_keeps_order_replaces_and_deletes);
    RUN_TEST(test_buffer_stays_bounded_when_the_card_fails);
    RUN_TEST(test_flush_rules);
    RUN_TEST(test_rotation_and_load_window);
    RUN_TEST(test_to_sd_saves_messages_in_every_build);
    RUN_TEST(test_delete_load_and_sleep_are_wired);
    RUN_TEST(test_delete_while_off_reaches_the_card);
    RUN_TEST(test_delete_while_off_without_card_writes_nothing);
    RUN_TEST(test_failed_delete_is_retried_after_a_minute);
    RUN_TEST(test_full_file_is_rotated);
    RUN_TEST(test_full_file_that_cannot_move_does_not_grow);
    RUN_TEST(test_old_flash_setting_is_named_once_at_boot);
    RUN_TEST(test_bubble_texts_are_psram_blocks_of_their_own);
    RUN_TEST(test_bubble_list_is_in_psram);
    RUN_TEST(test_bubbles_are_kept_in_psram);
    RUN_TEST(test_load_does_not_trim_and_logs_once);
    RUN_TEST(test_old_flash_setting_has_no_web_entry);
    RUN_TEST(test_trim_logs_free_psram);
    RUN_TEST(test_scan_reads_the_old_file_then_the_new_one);
    RUN_TEST(test_scan_joins_lines_across_chunks);
    RUN_TEST(test_first_pass_parses_no_texts);
    RUN_TEST(test_file_over_the_limit_is_read_from_its_end);
    RUN_TEST(test_unreadable_file_is_logged);
    RUN_TEST(test_busy_bus_at_load);
    RUN_TEST(test_cut_last_line_then_flush_and_reload);
    RUN_TEST(test_no_empty_lines_on_a_healthy_file);
    RUN_TEST(test_short_write_is_detected_and_keeps_the_lines);
    RUN_TEST(test_immediate_writes_on_put);
    RUN_TEST(test_failed_write_pauses_and_success_ends_the_pause);
    RUN_TEST(test_dropped_lines_are_logged_once);
    RUN_TEST(test_full_buffer_is_written_before_the_next_line);
    RUN_TEST(test_buffered_lines_are_owed_to_the_card);
    RUN_TEST(test_shutdown_writes_on_the_loop_task_only);
    RUN_TEST(test_new_ids_start_at_random_and_are_never_zero);
    RUN_TEST(test_rotated_file_starts_clean);
    return UNITY_END();
}
