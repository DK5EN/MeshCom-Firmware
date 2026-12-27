// The rules of the simulated air (variants/linux_node/air/src/air.h), without sockets and without
// the firmware. Every rule is checked next to a control: the same setup with the one thing changed
// that must change the result.
//
// Run with:  pio test -e native_softnode -f test_softnode_air
#include <unity.h>

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include "air.h"
#include "layout.h"

namespace {

// MeshCom's usual setting on 433.175 MHz.
extradio::RadioConfig meshcom() {
    extradio::RadioConfig c{};
    c.freq_hz = 433175000; c.bw_hz = 250000; c.sf = 11; c.cr_denom = 6;
    c.sync_word = 0x2b; c.preamble = 8; c.tx_power_dbm = 10; c.crc = 1; c.ldro = 0;
    return c;
}

air::Layout layout(const std::string& text) {
    air::Layout l;
    std::string err;
    std::istringstream in(text);
    if (!air::parse_layout(in, l, err)) std::printf("layout: %s\n", err.c_str());
    return l;
}

bool layout_fails(const std::string& text, const std::string& want) {
    air::Layout l;
    std::string err;
    std::istringstream in(text);
    return !air::parse_layout(in, l, err) && err.find(want) != std::string::npos;
}

struct Got : air::Air::Sink {
    struct Rx { int node; int16_t rssi, snr; std::vector<uint8_t> data; };
    std::vector<Rx> rx;
    std::vector<int> done;
    void on_rx(int node, int16_t rssi, int16_t snr, const std::vector<uint8_t>& d) override {
        rx.push_back({node, rssi, snr, d});
    }
    void on_tx_done(int node) override { done.push_back(node); }
    int count(int node) const {
        int n = 0;
        for (const Rx& r : rx) n += r.node == node;
        return n;
    }
};

// An air with all nodes of the layout up on MeshCom's setting.
struct World {
    air::Layout lay;
    std::ostringstream log;
    air::Air air;
    Got got;
    explicit World(const std::string& text) : lay(layout(text)), air(lay, &log) {
        air.set_sink(&got);
        for (int i = 0; i < lay.size(); ++i) air.node_up(i, meshcom(), 0);
    }
    bool send(const char* from, uint64_t at_us, size_t len = 50) {
        std::vector<uint8_t> d(len, 0x21);
        return air.tx(lay.index(from), d.data(), d.size(), at_us);
    }
    void run() { while (air.next_event_us() != air::kNever) air.advance(air.next_event_us()); }
};

const uint64_t kToa50 = 657408;  // 50 bytes, SF11 BW250 CR4/6 preamble 8, CRC: 80.25 symbols of 8.192 ms

void test_a_layout_gives_nodes_links_and_values_and_a_wrong_line_is_refused() {
    air::Layout l = layout("seed 7\nnode A\nnode B # x\nnode C\n"
                           "link A B loss=0.25 delay=20 rssi=-95.5 snr=-7.5\nlink C > A\n");
    TEST_ASSERT_TRUE(l.seed == 7 && l.size() == 3);
    TEST_ASSERT_TRUE(l.link(0, 1).heard && l.link(1, 0).heard);
    TEST_ASSERT_TRUE(l.link(0, 1).loss == 0.25 && l.link(0, 1).delay_us == 20000);
    TEST_ASSERT_TRUE(l.link(1, 0).rssi_cdbm == -9550 && l.link(1, 0).snr_cdb == -750);
    TEST_ASSERT_TRUE(l.link(2, 0).heard && !l.link(0, 2).heard);  // one direction only
    TEST_ASSERT_TRUE(!l.link(1, 2).heard);                        // no line = not heard
    TEST_ASSERT_TRUE(layout_fails("node A\nnode B\nlink A B los=1\n", "line 3"));
    TEST_ASSERT_TRUE(layout_fails("node A\nlink A B\n", "unknown node B"));
    TEST_ASSERT_TRUE(layout_fails("node A\nnode A\n", "twice"));
    TEST_ASSERT_TRUE(layout_fails("node A\nnode B\nlink A B\nlink B > A\n", "given twice"));
    TEST_ASSERT_TRUE(layout_fails("node A\nnode B\nlink A B loss=1.5\n", "line 3"));
    TEST_ASSERT_TRUE(layout_fails("nodes A\n", "unknown word"));
    const air::Layout late = layout("node A\nnode B start=7000\n");
    TEST_ASSERT_TRUE(late.start_us[0] == 0 && late.start_us[1] == 7000000);
    TEST_ASSERT_TRUE(layout_fails("node A begin=5\n", "line 1"));
    TEST_ASSERT_TRUE(layout_fails("node A start=soon\n", "line 1"));
    const air::Layout wired = layout("node A\nnode X cable\n");  // a cable's end keeps its line number
    TEST_ASSERT_TRUE(wired.cable_line[0] == 0 && wired.cable_line[1] == 2);
    TEST_ASSERT_TRUE(layout_fails("node X cable start=5\n", "line 1"));
    TEST_ASSERT_TRUE(layout_fails("node X start=5 cable\n", "line 1"));
    TEST_ASSERT_TRUE(layout_fails("node X wire\n", "line 1"));
    TEST_ASSERT_TRUE(layout_fails("seed 1\n", "no node"));
    // One file for the air and the runner: the air skips a line of the runner's five words, read or not.
    const air::Layout mesh = layout("node A\nuntil 5\nrun x {y}\nargs A b\ninput A link A B\nexpect 1 air.log RX\n");
    TEST_ASSERT_TRUE(mesh.size() == 1);
    TEST_ASSERT_TRUE(layout_fails("node A\nexpekt 1 air.log RX\n", "line 2: unknown word 'expekt'"));
    TEST_ASSERT_TRUE(layout_fails("node A\nUntil 5\n", "line 2"));
}

void test_time_on_air_follows_the_lora_setting() {
    extradio::RadioConfig c = meshcom();
    TEST_ASSERT_TRUE(air::time_on_air_us(c, 50) == kToa50);
    c.bw_hz = 125000; c.sf = 7; c.cr_denom = 5;
    TEST_ASSERT_TRUE(air::time_on_air_us(c, 10) == 41216);  // the known 41.216 ms of SF7/125 kHz/4/5, 10 bytes
    TEST_ASSERT_TRUE(air::time_on_air_us(c, 100) > air::time_on_air_us(c, 10));
}

void test_a_frame_arrives_after_its_time_on_air_and_the_links_delay() {
    World w("node A\nnode B\nnode C\nlink A B delay=20 rssi=-101 snr=4\n");
    TEST_ASSERT_TRUE(w.send("A", 1000));
    TEST_ASSERT_TRUE(w.air.next_event_us() == 1000 + kToa50);  // A's frame ends
    w.air.advance(1000 + kToa50);
    TEST_ASSERT_TRUE(w.got.done.size() == 1 && w.got.done[0] == 0);
    TEST_ASSERT_TRUE(w.got.rx.empty());  // B's copy is still 20 ms away
    w.air.advance(1000 + kToa50 + 20000);
    TEST_ASSERT_TRUE(w.got.rx.size() == 1 && w.got.rx[0].node == 1);
    TEST_ASSERT_TRUE(w.got.rx[0].rssi == -10100 && w.got.rx[0].snr == 400 && w.got.rx[0].data.size() == 50);
    TEST_ASSERT_TRUE(w.got.count(2) == 0);  // C has no link
    TEST_ASSERT_TRUE(w.log.str().find("TX A #1 len=50 toa_us=657408 hex=2121") != std::string::npos);
    TEST_ASSERT_TRUE(w.log.str().find("678408 RX B #1 from=A rssi_cdbm=-10100 snr_cdb=400") != std::string::npos);
}

void test_two_overlapping_frames_of_equal_strength_are_both_lost() {
    const char* text = "node A\nnode B\nnode C\nlink A B\nlink C B\n";  // A and C do not hear each other
    World w(text);
    TEST_ASSERT_TRUE(w.send("A", 0));
    TEST_ASSERT_TRUE(w.send("C", 100000));  // C hears nothing, sends into A's frame
    w.run();
    TEST_ASSERT_TRUE(w.got.count(1) == 0);
    TEST_ASSERT_TRUE(w.log.str().find("LOST B #1 from=A why=collision") != std::string::npos);
    TEST_ASSERT_TRUE(w.log.str().find("LOST B #2 from=C why=collision") != std::string::npos);

    World control(text);  // control: C sends after A's frame has ended
    TEST_ASSERT_TRUE(control.send("A", 0));
    control.air.advance(kToa50);
    TEST_ASSERT_TRUE(control.send("C", kToa50));
    control.run();
    TEST_ASSERT_TRUE(control.got.count(1) == 2);
}

// A, C and D reach only B and do not hear each other; each link line gives what B reads of that sender.
std::string all_to_b(const std::string& a, const std::string& c, const std::string& d = "") {
    return "node A\nnode B\nnode C\nnode D\nlink A B " + a + "\nlink C B " + c + "\nlink D B " + d + "\n";
}
bool arrived(const World& w, const char* from) {
    return w.log.str().find(std::string(" from=") + from + " rssi_cdbm=") != std::string::npos;
}
bool collided(const World& w, const char* from) {
    return w.log.str().find(std::string(" from=") + from + " why=collision") != std::string::npos;
}

// Capture: the frame that began first at the receiver arrives if it is 6 dB above each frame that overlaps it.
void test_the_first_of_overlapping_frames_arrives_if_it_is_6_db_stronger() {
    World strong(all_to_b("rssi=-90", "rssi=-96"));  // the first one 6 dB stronger: it arrives, the second is lost
    TEST_ASSERT_TRUE(strong.send("A", 0) && strong.send("C", 100000));
    strong.run();
    TEST_ASSERT_TRUE(arrived(strong, "A") && collided(strong, "C") && strong.got.count(1) == 1);

    World close(all_to_b("rssi=-90", "rssi=-95.99"));  // 5.99 dB: both lost
    TEST_ASSERT_TRUE(close.send("A", 0) && close.send("C", 100000));
    close.run();
    TEST_ASSERT_TRUE(collided(close, "A") && collided(close, "C") && close.got.count(1) == 0);

    World second(all_to_b("rssi=-96", "rssi=-90"));  // the stronger one second: both lost
    TEST_ASSERT_TRUE(second.send("A", 0) && second.send("C", 100000));
    second.run();
    TEST_ASSERT_TRUE(collided(second, "A") && collided(second, "C") && second.got.count(1) == 0);

    World three(all_to_b("rssi=-90", "rssi=-96", "rssi=-96"));  // three frames: the first beats each of the others
    TEST_ASSERT_TRUE(three.send("A", 0) && three.send("C", 100000) && three.send("D", 200000));
    three.run();
    TEST_ASSERT_TRUE(arrived(three, "A") && collided(three, "C") && collided(three, "D") && three.got.count(1) == 1);

    World one_close(all_to_b("rssi=-90", "rssi=-96", "rssi=-95"));  // control: one of the others within 6 dB
    TEST_ASSERT_TRUE(one_close.send("A", 0) && one_close.send("C", 100000) && one_close.send("D", 200000));
    one_close.run();
    TEST_ASSERT_TRUE(collided(one_close, "A") && one_close.got.count(1) == 0);

    // "First" is the frame that begins first at the receiver: A is sent first but its link is 200 ms long.
    World delayed(all_to_b("rssi=-96 delay=200", "rssi=-90"));
    TEST_ASSERT_TRUE(delayed.send("A", 0) && delayed.send("C", 100000));
    delayed.run();
    TEST_ASSERT_TRUE(arrived(delayed, "C") && collided(delayed, "A") && delayed.got.count(1) == 1);

    World same(all_to_b("rssi=-90 delay=100", "rssi=-96"));  // both begin at B at 100 ms: first is the one sent first
    TEST_ASSERT_TRUE(same.send("A", 0) && same.send("C", 100000));
    same.run();
    TEST_ASSERT_TRUE(arrived(same, "A") && collided(same, "C") && same.got.count(1) == 1);

    // What counts is how strong B reads each sender, not how strong the senders read B: the ways back differ.
    World oneway("node A\nnode B\nnode C\nlink A > B rssi=-90\nlink B > A rssi=-110\n"
                 "link C > B rssi=-96\nlink B > C rssi=-80\n");
    TEST_ASSERT_TRUE(oneway.send("A", 0) && oneway.send("C", 100000));
    oneway.run();
    TEST_ASSERT_TRUE(arrived(oneway, "A") && collided(oneway, "C") && oneway.got.count(1) == 1);
}

void test_a_node_that_hears_a_frame_finds_the_channel_busy() {
    const char* text = "node A\nnode B\nnode C\nlink A B\nlink C B\nlink A C\n";  // now C hears A
    World w(text);
    TEST_ASSERT_TRUE(w.send("A", 0));
    TEST_ASSERT_TRUE(!w.send("C", 100000));  // C hears A's frame: busy, nothing sent
    TEST_ASSERT_TRUE(w.log.str().find("100000 BUSY C len=50 hears=#1") != std::string::npos);
    w.run();
    TEST_ASSERT_TRUE(w.got.count(1) == 1 && w.got.count(2) == 1);
    TEST_ASSERT_TRUE(w.send("C", kToa50));  // free again when A's frame is over

    World early(text);  // inside the channel check time C cannot hear A yet: both send, B gets none
    TEST_ASSERT_TRUE(early.send("A", 0));
    TEST_ASSERT_TRUE(early.send("C", 1000));
    early.run();
    TEST_ASSERT_TRUE(early.got.count(1) == 0);
    TEST_ASSERT_TRUE(early.log.str().find("LOST C #1 from=A why=sending") != std::string::npos);
    TEST_ASSERT_TRUE(early.log.str().find("LOST A #2 from=C why=sending") != std::string::npos);

    World again(text);  // a node cannot start a second frame while its first is on the air
    TEST_ASSERT_TRUE(again.send("A", 0));
    TEST_ASSERT_TRUE(!again.send("A", 1000));
}

void test_a_frame_is_heard_from_the_fourth_symbol_on() {
    for (uint64_t at : {4 * 8192 - 1, 4 * 8192}) {  // a symbol of SF11 at 250 kHz is 8192 us
        World w("node A\nnode B\nlink A B\n");
        TEST_ASSERT_TRUE(w.send("A", 0));
        TEST_ASSERT_TRUE(w.send("B", at) == (at < 4 * 8192));
    }
}

void test_another_lora_setting_hears_nothing() {
    World w("node A\nnode B\nlink A B\n");
    extradio::RadioConfig other = meshcom();
    other.sf = 12;
    w.air.node_up(1, other, 0);
    TEST_ASSERT_TRUE(w.send("A", 0));
    w.run();
    // Control with the same setting: test_a_frame_arrives_after_its_time_on_air_and_the_links_delay.
    TEST_ASSERT_TRUE(w.got.rx.empty());
}

// What B receives when it listens off_hz beside A's frequency (MeshCom's setting, 250 kHz wide).
int heard_off_by(int32_t off_hz) {
    World w("node A\nnode B\nlink A B\n");
    extradio::RadioConfig other = meshcom();
    other.freq_hz += off_hz;
    w.air.node_up(1, other, 0);
    TEST_ASSERT_TRUE(w.send("A", 0));
    w.run();
    return w.got.count(1);
}

// What B receives when A sends with one setting and B listens with another.
int heard(const extradio::RadioConfig& sender, const extradio::RadioConfig& receiver) {
    World w("node A\nnode B\nlink A B\n");
    w.air.node_up(0, sender, 0);
    w.air.node_up(1, receiver, 0);
    TEST_ASSERT_TRUE(w.send("A", 0));
    w.run();
    return w.got.count(1);
}

void test_radios_up_to_a_quarter_of_the_bandwidth_apart_hear_each_other() {
    extradio::RadioConfig narrow = meshcom(), beside = meshcom(), sync = meshcom();
    narrow.bw_hz = beside.bw_hz = 125000;
    beside.freq_hz += 31250;  // a quarter of 125 kHz
    sync.sync_word = 0x12;
    TEST_ASSERT_EQUAL(1, heard(narrow, beside));
    beside.freq_hz += 1;
    TEST_ASSERT_EQUAL(0, heard(narrow, beside));
    TEST_ASSERT_EQUAL(0, heard(meshcom(), narrow));  // another bandwidth
    TEST_ASSERT_EQUAL(0, heard(meshcom(), sync));    // another sync word
    for (int32_t side : {1, -1}) {  // the receiver above and below the sender
        TEST_ASSERT_EQUAL(1, heard_off_by(side * 12));  // the firmware's rounding against a round number
        TEST_ASSERT_EQUAL(1, heard_off_by(side * 62500));  // exactly a quarter of 250 kHz
        TEST_ASSERT_EQUAL(0, heard_off_by(side * 62501));
        TEST_ASSERT_EQUAL(0, heard_off_by(side * 100000));
    }
}

// The clock's promise rests on this: no frame is shorter than shortest_frame_us().
void test_no_frame_is_shorter_than_the_shortest_frame() {
    World w("node A\nnode B\nlink A B\n");
    const uint64_t shortest = w.air.shortest_frame_us();
    TEST_ASSERT_TRUE(w.send("A", 1000, 1));  // the shortest frame a node can ask for
    TEST_ASSERT_TRUE(w.air.next_event_us() >= 1000 + shortest);
    extradio::RadioConfig fast = meshcom();
    fast.sf = 7;
    w.air.node_up(1, fast, 2000);  // one faster radio shortens it for all
    TEST_ASSERT_TRUE(w.air.shortest_frame_us() < shortest);
    w.air.node_down(0, 3000);
    w.air.node_down(1, 3000);
    TEST_ASSERT_TRUE(w.air.shortest_frame_us() == air::kNever);  // nobody up: nobody can send
    // A radio that comes up later on the same bandwidth and spreading factor, with no preamble, the lowest
    // coding rate and no checksum: its frame is no shorter than what the others were promised before.
    for (int sf = 6; sf <= 12; ++sf) {
        extradio::RadioConfig up = meshcom(), late = meshcom();
        up.sf = late.sf = sf;
        up.cr_denom = 8;
        late.preamble = 0;
        late.cr_denom = 5;
        late.crc = 0;
        w.air.node_up(0, up, 4000);
        TEST_ASSERT_TRUE(w.air.shortest_frame_us() <= air::time_on_air_us(late, 1));
    }
}

void test_a_node_that_is_down_neither_receives_nor_sends() {
    World w("node A\nnode B\nlink A B\n");
    TEST_ASSERT_TRUE(w.send("A", 0));
    w.air.node_down(1, 1000);
    w.run();
    TEST_ASSERT_TRUE(w.got.rx.empty());
    TEST_ASSERT_TRUE(w.log.str().find("LOST B #1 from=A why=down") != std::string::npos);
    TEST_ASSERT_TRUE(!w.send("B", kToa50 + 1));  // a node that is down cannot send
}

void test_a_node_that_restarts_during_a_frame_does_not_receive_it() {
    World w("node A\nnode B\nlink A B\n");
    TEST_ASSERT_TRUE(w.send("A", 0));
    w.air.node_down(1, 1000);
    w.air.node_up(1, meshcom(), 2000);  // back long before the frame ends
    w.run();
    TEST_ASSERT_TRUE(w.got.rx.empty());
    TEST_ASSERT_TRUE(w.log.str().find("LOST B #1 from=A why=down") != std::string::npos);
}

void test_a_node_back_on_another_channel_does_not_find_it_busy() {
    // Channels 60 kHz apart hear each other, 120 kHz apart do not: what counts is A's channel, not B's last one.
    const struct { int before_hz, back_hz, back_sf; bool hears; } cases[] = {
        {0, 0, 12, false}, {0, 0, 11, true}, {60000, 120000, 11, false}, {60000, -60000, 11, true}};
    for (const auto& c : cases) {
        World w("node A\nnode B\nlink A B\n");
        extradio::RadioConfig before = meshcom(), back = meshcom();
        before.freq_hz += c.before_hz;
        back.freq_hz += c.back_hz;
        back.sf = c.back_sf;
        w.air.node_up(1, before, 0);
        TEST_ASSERT_TRUE(w.send("A", 0));
        w.air.node_down(1, 1000);
        w.air.node_up(1, back, 2000);
        TEST_ASSERT_TRUE(w.send("B", 100000) == !c.hears);  // A's frame still keeps it busy where it hears A
        const bool dropped = w.log.str().find("2000 LOST B #1 from=A why=retuned") != std::string::npos;
        TEST_ASSERT_TRUE(dropped == !c.hears);
        w.run();
        TEST_ASSERT_TRUE(w.got.count(1) == 0);
    }
}

std::string lossy_run(uint64_t seed, double loss, int* received) {
    World w("seed " + std::to_string(seed) + "\nnode A\nnode B\nnode C\nlink A B loss=" +
            std::to_string(loss) + "\nlink A C\n");
    for (int i = 0; i < 200; ++i) {
        w.send("A", i * 1000000ULL);
        w.run();
    }
    *received = w.got.count(1);
    TEST_ASSERT_TRUE(w.got.count(2) == 200);  // the other link loses nothing
    return w.log.str();
}

void test_loss_follows_the_seed() {
    int n1 = 0, n2 = 0, n3 = 0, none = 0, all = 0;
    const std::string a = lossy_run(42, 0.5, &n1);
    const std::string b = lossy_run(42, 0.5, &n2);
    const std::string c = lossy_run(43, 0.5, &n3);
    TEST_ASSERT_TRUE(a == b && n1 == n2);  // same file, same seed: same result
    TEST_ASSERT_TRUE(a != c);              // control: another seed loses other frames
    TEST_ASSERT_TRUE(n1 > 70 && n1 < 130);
    lossy_run(42, 1.0, &none);
    lossy_run(42, 0.0, &all);
    TEST_ASSERT_TRUE(none == 0 && all == 200);
}

// Which of A's 200 frames C gets over a link that loses half, beside a link A B that loses `loss_b`.
std::string got_at_c(const char* loss_b) {
    World w(std::string("seed 42\nnode A\nnode B\nnode C\nlink A B loss=") + loss_b + "\nlink A C loss=0.5\n");
    std::string got;
    for (int i = 0; i < 200; ++i) {
        const int before = w.got.count(2);
        TEST_ASSERT_TRUE(w.send("A", i * 1000000ULL));
        w.run();
        got += w.got.count(2) > before ? '1' : '0';
    }
    return got;
}

void test_the_loss_of_one_link_does_not_shift_anothers() {
    TEST_ASSERT_TRUE(got_at_c("0") == got_at_c("0.5"));
    TEST_ASSERT_TRUE(got_at_c("0").find('0') != std::string::npos);  // control: C does lose frames
    TEST_ASSERT_TRUE(got_at_c("0").find('1') != std::string::npos);  // ... and gets others
}

// What happens in the same microsecond happens in the order it was made, on every run.
void test_events_of_the_same_microsecond_come_in_the_order_they_were_made() {
    World two("node A\nnode B\nnode C\nlink A B\nlink C B\n");  // A and C do not hear each other
    TEST_ASSERT_TRUE(two.send("A", 0));
    TEST_ASSERT_TRUE(two.send("C", 0));  // both frames end at B in the same microsecond
    two.run();
    const std::string log = two.log.str();
    TEST_ASSERT_TRUE(log.find("LOST B #1 from=A") != std::string::npos);
    TEST_ASSERT_TRUE(log.find("LOST B #2 from=C") != std::string::npos);
    TEST_ASSERT_TRUE(log.find("LOST B #1 from=A") < log.find("LOST B #2 from=C"));  // as they were sent

    World one("node A\nnode B\nnode C\nlink A B\nlink A C\n");  // one frame, two receivers
    TEST_ASSERT_TRUE(one.send("A", 0));
    one.run();
    TEST_ASSERT_TRUE(one.got.rx.size() == 2 && one.got.rx[0].node == 1 && one.got.rx[1].node == 2);  // node lines
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_layout_gives_nodes_links_and_values_and_a_wrong_line_is_refused);
    RUN_TEST(test_time_on_air_follows_the_lora_setting);
    RUN_TEST(test_a_frame_arrives_after_its_time_on_air_and_the_links_delay);
    RUN_TEST(test_two_overlapping_frames_of_equal_strength_are_both_lost);
    RUN_TEST(test_the_first_of_overlapping_frames_arrives_if_it_is_6_db_stronger);
    RUN_TEST(test_a_node_that_hears_a_frame_finds_the_channel_busy);
    RUN_TEST(test_a_frame_is_heard_from_the_fourth_symbol_on);
    RUN_TEST(test_another_lora_setting_hears_nothing);
    RUN_TEST(test_radios_up_to_a_quarter_of_the_bandwidth_apart_hear_each_other);
    RUN_TEST(test_no_frame_is_shorter_than_the_shortest_frame);
    RUN_TEST(test_a_node_that_is_down_neither_receives_nor_sends);
    RUN_TEST(test_a_node_that_restarts_during_a_frame_does_not_receive_it);
    RUN_TEST(test_a_node_back_on_another_channel_does_not_find_it_busy);
    RUN_TEST(test_loss_follows_the_seed);
    RUN_TEST(test_the_loss_of_one_link_does_not_shift_anothers);
    RUN_TEST(test_events_of_the_same_microsecond_come_in_the_order_they_were_made);
    return UNITY_END();
}
