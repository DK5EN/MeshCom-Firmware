// A MeshCom node as a Linux program: the node's settings, then Arduino's setup() once and loop() forever.
#include "Arduino.h"
#include "Preferences.h"
#include "command_functions.h"
#include "esp_system.h"

extern bool bGPSON, gpsInitDone, gpsDetected;  // MeshCom's: GPS is on, was looked for, was found
// The radio part's, called when the program has it: init reads its settings before setup(), loop follows loop().
extern "C" void port_radio_init(void) __attribute__((weak));
extern "C" void port_radio_loop(void) __attribute__((weak));
// The net part's: 1 = the node is kept offline. A program without that part has no page to switch on.
extern "C" int net_node_off(void) __attribute__((weak));

// millis() has 32 bits as on the board and starts again at 0 after 49.7 days. The firmware keeps such
// values in `unsigned long`, 64 bits here, and would see a jump that no board sees the same way. So the
// node restarts one hour before, through the firmware's own restart. Until then the task only sleeps.
static void restart_before_the_wrap(void *) {
    const uint64_t at_us = ((1ULL << 32) - 3600 * 1000) * 1000, now_us = port_peek_us();
    if (now_us < at_us) port_sleep_us(at_us - now_us);
    fprintf(stderr, "node: restart before the 32-bit clock wrap\n");
    esp_restart();
}

// A board's GPS receiver is wired: it is there when MeshCom looks for it, as GPS is switched on. Only on Linux a USB
// receiver, a file or a fifo can begin to speak later. That one gets what a user would type, MeshCom's `--gps reset`,
// but not more than once in 10 minutes: the node stands still for 13 s while MeshCom looks.
static void gps_that_speaks_later() {
    static unsigned long next = 0;
    if (!bGPSON || !gpsInitDone || gpsDetected) return Serial1.end();
    Serial1.begin(9600);  // MeshCom has its own port object on the same path and has closed that
    uint8_t unused[64];  // not all that waits: a long file or a fast feed would hold up the node's loop
    if (Serial1.read(unused, sizeof unused) == 0 || millis() < next) return;
    next = millis() + 600000;
    commandAction((char *)"--gps reset", false);
}

int main(int argc, char **argv) {
    port_init(argc, argv);
    port_conf_known("dir seed clock epoch clock_start_ms hang_s loop_step_us serial# net_addr net_udp_addr net_off "
                    "net_port_# radio radio_password_file");
    if (port_radio_init) port_radio_init();
    // On a board the firmware's page needs a WiFi name, typed in once. A PC is on its network already,
    // so an online node's settings without a WiFi name get a placeholder, and the page is switched on.
    Preferences first;
    first.begin("Credentials");
    const String name = first.getString("node_lssid");   // no name is stored as nothing, "" or "none"
    if (net_node_off && !net_node_off() && (name == "" || name == "none")) {
        first.putString("node_lssid", "linux");
        first.putInt("node_sset2", first.getInt("node_sset2") | 0x40);
    }
    first.end();
    port_sched_start("loopTask");
    port_task_create(restart_before_the_wrap, nullptr, "wrap", 1);
    // A pass of loop() costs the node this much time. On a board the loop runs flat out; here the step
    // keeps a real node off the CPU and gives a simulated node a fixed pace.
    uint64_t step_us = (uint64_t)port_conf_int("loop_step_us", 1000);
    setup();
    for (;;) {
        loop();
        if (port_radio_loop) port_radio_loop();
        gps_that_speaks_later();
        port_sleep_us(step_us);
    }
}
