// SPDX-License-Identifier: GPL-3.0-or-later
// Safeboot: when to search for the home network (src/safeboot/wifi_join_gate.h)
// and what the portal answers (src/safeboot/portal.h).

#include <unity.h>

#include <string.h>

#include <string>

#include <safeboot/portal.h>
#include <safeboot/wifi_join_gate.h>

using safeboot::WifiJoinGate;
namespace portal = safeboot::portal;
using Auto = WifiJoinGate::AutoReconnect;
using Log = WifiJoinGate::Log;

void setUp(void) {}
void tearDown(void) {}

namespace {

// Drives the gate in 100 ms steps the way loop() does.
struct Sim {
  WifiJoinGate gate;
  uint32_t now = 1000;
  bool sta = true, ap = true, got_ip = false, scan = false, ota = false;
  bool upload_on_ap = true; // which way the upload came in
  bool lose_events = false; // the driver never reports the end of an attempt
  uint32_t page_every = 0;  // 0 = no page requests
  uint32_t page_timer = 0;
  uint32_t end_in = 0;      // ms until the running attempt reports its end
  uint32_t attempts = 0, last_attempt_at = 0;
  uint32_t offs = 0, ons = 0;
  uint32_t log_upload = 0, log_page = 0, log_resumed = 0;

  void step() {
    now += 100;
    if (end_in && (end_in -= 100) == 0 && !lose_events) gate.onAttemptEnded();
    if (page_every && (page_timer += 100) >= page_every) {
      page_timer = 0;
      gate.onPageRequest(now);
    }
    WifiJoinGate::Actions a = gate.tick({now, sta, ap, got_ip, scan, ota, upload_on_ap});
    if (a.start_attempt) {
      attempts++;
      last_attempt_at = now;
      end_in = 3000;
    }
    if (a.auto_reconnect == Auto::Off) offs++;
    if (a.auto_reconnect == Auto::On) ons++;
    if (a.log == Log::PausedUpload) log_upload++;
    if (a.log == Log::PausedPage) log_page++;
    if (a.log == Log::Resumed) log_resumed++;
  }
  void run(uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 100) step();
  }
};

void test_before_the_ap_opens_nothing_changes(void) {
  Sim s;
  s.ap = false;
  s.run(25000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(0, s.offs);
  TEST_ASSERT_EQUAL_UINT32(0, s.ons);
}

void test_ap_open_switches_auto_reconnect_off_and_searches_every_20s(void) {
  Sim s;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.offs);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_TRUE(s.gate.attemptRunning()); // the auto-reconnect one in flight
  s.run(19900);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  s.run(100);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  s.run(40000);
  TEST_ASSERT_EQUAL_UINT32(3, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.offs);
}

void test_no_attempt_while_a_scan_runs(void) {
  Sim s;
  s.scan = true;
  s.run(60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  s.scan = false;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
}

void test_attempt_runs_until_the_end_event(void) {
  Sim s;
  s.run(20100);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_TRUE(s.gate.attemptRunning());
  s.run(3000);
  TEST_ASSERT_FALSE(s.gate.attemptRunning());
}

void test_lost_event_does_not_block_forever(void) {
  Sim s;
  s.lose_events = true;
  s.run(20100);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  s.run(9900);
  TEST_ASSERT_TRUE(s.gate.attemptRunning());
  s.run(100);
  TEST_ASSERT_FALSE(s.gate.attemptRunning());
  s.run(10000);
  TEST_ASSERT_EQUAL_UINT32(2, s.attempts);
}

void test_upload_pauses_without_limit(void) {
  Sim s;
  s.ota = true;
  s.run(30 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_upload);
  TEST_ASSERT_EQUAL_UINT32(0, s.log_resumed);
  s.ota = false;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_resumed);
}

void test_page_request_pauses_for_60s(void) {
  Sim s;
  s.run(100);
  s.gate.onPageRequest(s.now);
  s.run(59900);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_page);
  s.run(200);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_resumed);
}

void test_page_polling_for_6_minutes_gets_one_attempt_after_5(void) {
  Sim s;
  s.page_every = 5000;
  s.run(5 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  s.run(60000);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_UINT32_WITHIN(1000, 1000 + 5000 + 300000, s.last_attempt_at);
  s.run(10 * 60000); // the 5 minutes start again after each one
  TEST_ASSERT_EQUAL_UINT32(3, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_page);
}

void test_forced_attempt_waits_for_a_running_scan(void) {
  Sim s;
  s.page_every = 5000;
  s.run(4 * 60000);
  s.scan = true;
  s.run(2 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  s.scan = false;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
}

void test_address_gained_and_lost(void) {
  Sim s;
  s.run(30000);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  s.got_ip = true;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.ons);
  TEST_ASSERT_FALSE(s.gate.attemptRunning());
  s.run(120000);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.ons);
  s.got_ip = false;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(2, s.offs);
  s.run(19900);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  s.run(100);
  TEST_ASSERT_EQUAL_UINT32(2, s.attempts);
}

void test_ap_only_never_searches(void) {
  Sim s;
  s.sta = false;
  s.run(10 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(0, s.offs);
}

void test_millis_wrap(void) {
  Sim s;
  s.now = 0xFFFFFFFFu - 30000;
  s.run(100000);
  TEST_ASSERT_EQUAL_UINT32(4, s.attempts);
  Sim p;
  p.now = 0xFFFFFFFFu - 100000;
  p.page_every = 5000;
  p.run(6 * 60000);
  TEST_ASSERT_EQUAL_UINT32(1, p.attempts);
}

void test_old_page_request_does_not_return_after_a_wrap(void) {
  Sim s;
  s.run(100);
  s.gate.onPageRequest(s.now);
  s.run(70000);
  uint32_t before = s.attempts;
  s.now += 0xFFFFFFFFu - 80000; // 49.7 days later the old stamp looks recent
  s.run(40000);
  TEST_ASSERT_TRUE(s.attempts > before);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_page);
}

void test_sta_upload_that_loses_the_link_rejoins_at_once(void) {
  Sim s;
  s.got_ip = true;
  s.ota = true;
  s.upload_on_ap = false;
  s.run(60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  s.got_ip = false;
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.offs);
  s.run(2900);
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
  s.run(100);
  TEST_ASSERT_EQUAL_UINT32(2, s.attempts);
  s.run(27000);
  TEST_ASSERT_EQUAL_UINT32(11, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(0, s.log_upload);
  s.ota = false; // the stall watchdog gave up: back to the 20 s interval
  s.run(19900);
  TEST_ASSERT_EQUAL_UINT32(11, s.attempts);
  s.run(100);
  TEST_ASSERT_EQUAL_UINT32(12, s.attempts);
}

void test_sta_upload_is_not_paused_by_a_page_on_the_ap(void) {
  Sim s;
  s.got_ip = true;
  s.ota = true;
  s.upload_on_ap = false;
  s.page_every = 1000;
  s.run(10000);
  s.got_ip = false;
  s.run(12000);
  TEST_ASSERT_TRUE(s.attempts >= 4);
}

void test_sta_upload_loss_before_the_ap_opens(void) {
  Sim s;
  s.ap = false;
  s.got_ip = true;
  s.ota = true;
  s.upload_on_ap = false;
  s.run(1000);
  s.got_ip = false;
  s.run(1000);
  TEST_ASSERT_EQUAL_UINT32(0, s.offs); // the driver still reconnects by itself
  s.ap = true;                         // main.cpp opens it
  s.step();
  TEST_ASSERT_EQUAL_UINT32(1, s.attempts);
}

void test_ap_upload_that_loses_the_link_does_not_search(void) {
  Sim s;
  s.got_ip = true;
  s.ota = true;
  s.run(1000);
  s.got_ip = false;
  s.run(10 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_upload);
}

void test_page_polling_during_a_long_ap_upload_never_searches(void) {
  Sim s;
  s.ota = true;
  s.page_every = 1000;
  s.run(20 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts);
  TEST_ASSERT_EQUAL_UINT32(1, s.log_upload);
  TEST_ASSERT_EQUAL_UINT32(0, s.log_page);
}

void test_an_address_ends_the_page_pause(void) {
  Sim s;
  s.page_every = 5000;
  s.run(4 * 60000);
  s.got_ip = true;
  s.run(2 * 60000);
  s.got_ip = false;
  s.run(2 * 60000);
  TEST_ASSERT_EQUAL_UINT32(0, s.attempts); // the 5 minutes start again
  TEST_ASSERT_EQUAL_UINT32(2, s.log_page); // and the pause is logged again
}

void test_scan_request_waits_for_upload_join_and_scan(void) {
  safeboot::ScanRequest r;
  TEST_ASSERT_FALSE(r.take(false, false, false));
  r.ask();
  TEST_ASSERT_FALSE(r.take(false, false, true));
  TEST_ASSERT_FALSE(r.take(false, true, false));
  TEST_ASSERT_FALSE(r.take(true, false, false));
  TEST_ASSERT_TRUE(r.pending());
  TEST_ASSERT_TRUE(r.take(false, false, false));
  TEST_ASSERT_FALSE(r.pending());
  TEST_ASSERT_FALSE(r.take(false, false, false));
}

constexpr uint32_t T0 = 1000;

portal::Kind kindOf(const char *host, const char *path = "/update") {
  return portal::classify(host, path, "10.0.0.7", "DK5EN-1");
}

void test_own_hosts(void) {
  const char *own[] = {"192.168.4.1",   "192.168.4.1:80", "10.0.0.7",           "DK5EN-1",
                       "dk5en-1.local", "DK5EN-1.LOCAL",  "dk5en-1.local:8080"};
  for (const char *h : own) TEST_ASSERT_TRUE_MESSAGE(kindOf(h) == portal::Kind::Own, h);
}

void test_hostile_and_foreign_hosts(void) {
  const char *foreign[] = {"",          ":80",          "192.168.4.1.example.com", "192.168.4.10",
                           "192.168.4", "DK5EN-1.localx", "192.168.4.1:x",         "captive.apple.com",
                           "DK5EN",     "192.168.4.1:80:80"};
  for (const char *h : foreign) TEST_ASSERT_TRUE_MESSAGE(kindOf(h) == portal::Kind::Foreign, h);
  TEST_ASSERT_TRUE(kindOf(nullptr) == portal::Kind::Foreign);
  std::string longHost(4000, '1');
  TEST_ASSERT_TRUE(kindOf(longHost.c_str()) == portal::Kind::Foreign);
  std::string longPort = "192.168.4.1:" + std::string(4000, '8');
  TEST_ASSERT_TRUE(kindOf(longPort.c_str()) == portal::Kind::Foreign);
  // No STA address and no hostname: empty names match nothing.
  TEST_ASSERT_FALSE(portal::isOwnHost(".local", "", ""));
}

void test_check_paths(void) {
  const char *checks[] = {"/hotspot-detect.html", "/library/test/success.html", "/generate_204",
                          "/gen_204",             "/connecttest.txt",           "/ncsi.txt",
                          "/canonical.html",      "/success.txt"};
  for (const char *p : checks) {
    TEST_ASSERT_TRUE_MESSAGE(kindOf("captive.apple.com", p) == portal::Kind::Check, p);
    TEST_ASSERT_TRUE_MESSAGE(kindOf("192.168.4.1", p) == portal::Kind::Check, p);
  }
  TEST_ASSERT_TRUE(portal::checkForPath("/generate_204x") == portal::Check::None);
  TEST_ASSERT_TRUE(portal::checkForPath("/ota/state") == portal::Check::None);
  TEST_ASSERT_TRUE(portal::checkForPath(nullptr) == portal::Check::None);
}

portal::Request req(const char *host, const char *path, uint32_t ip = 2, bool on_ap = true, const char *ua = "") {
  return {true, on_ap, ip, host, path, "", "DK5EN-1", ua};
}

constexpr const char *UA_PROBE = "CaptiveNetworkSupport-481.100.6 wispr";
constexpr const char *UA_SHEET = "Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 "
                                 "(KHTML, like Gecko) Mobile/15E148";
constexpr const char *UA_WEBVIEW = "Mozilla/5.0 (Linux; Android 14; wv) AppleWebKit/537.36 Version/4.0 Chrome/120.0 "
                                   "Mobile Safari/537.36";
constexpr const char *APPLE = "/hotspot-detect.html";

portal::Decision ask(portal::ClientMemory &m, const char *path, const char *ua, const char *host = "192.168.4.1") {
  return portal::decide(req(host, path, 2, true, ua), m, T0);
}

// Measured on an iPhone 2026-12-25: probe, probe, sheet, probe.
void test_iphone_sequence(void) {
  portal::ClientMemory m;
  portal::Decision d = ask(m, APPLE, UA_PROBE, "captive.apple.com");
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Portal);
  TEST_ASSERT_FALSE(d.page_request);
  d = ask(m, "/update", UA_PROBE); // the probe loading "/" is not somebody looking at it
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Pass);
  TEST_ASSERT_TRUE(ask(m, APPLE, UA_PROBE).answer == portal::Answer::Portal);
  d = ask(m, APPLE, UA_SHEET, "captive.apple.com");
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Portal);
  TEST_ASSERT_FALSE(d.page_request);
  d = ask(m, APPLE, UA_PROBE, "captive.apple.com");
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Success);
  TEST_ASSERT_TRUE(d.check == portal::Check::Apple);
  // A browser never gets "Success" on an Apple path.
  TEST_ASSERT_TRUE(ask(m, "/library/test/success.html", UA_SHEET).answer == portal::Answer::Portal);
}

void test_probe_never_marks_or_pauses(void) {
  portal::ClientMemory m;
  const char *paths[] = {"/", "/update", "/portal", "/ota/state", APPLE};
  const char *agents[] = {UA_PROBE, "Mozilla/5.0 CaptiveNetworkSupport-481.100.6"}; // the word decides
  for (const char *ua : agents) {
    for (const char *p : paths) TEST_ASSERT_FALSE_MESSAGE(ask(m, p, ua).page_request, p);
  }
  TEST_ASSERT_FALSE(m.loaded(2));
}

void test_portal_page_does_not_pause_the_search(void) {
  portal::ClientMemory m;
  TEST_ASSERT_FALSE(ask(m, "/portal", UA_SHEET).page_request);
  TEST_ASSERT_FALSE(ask(m, APPLE, UA_SHEET).page_request);
  TEST_ASSERT_TRUE(ask(m, "/update", UA_SHEET).page_request);
  TEST_ASSERT_TRUE(ask(m, "/ota/state", UA_SHEET).page_request);
}

void test_loading_update_marks_for_the_apple_probe(void) {
  portal::ClientMemory m;
  ask(m, "/update", UA_SHEET);
  TEST_ASSERT_TRUE(ask(m, APPLE, UA_PROBE).answer == portal::Answer::Success);
}

void test_missing_and_overlong_user_agent(void) {
  const char *none[] = {nullptr, ""};
  for (const char *ua : none) {
    portal::ClientMemory m;
    TEST_ASSERT_TRUE(ask(m, "/generate_204", ua).answer == portal::Answer::Redirect);
    TEST_ASSERT_TRUE(ask(m, "/portal", ua).answer == portal::Answer::Portal);
    TEST_ASSERT_FALSE(m.loaded(2)); // a redirect follower without a browser's agent
    TEST_ASSERT_TRUE(ask(m, APPLE, ua).answer == portal::Answer::Portal);
    TEST_ASSERT_TRUE(ask(m, APPLE, UA_PROBE).answer == portal::Answer::Portal); // nobody saw it
  }
  portal::ClientMemory m;
  std::string early = std::string(UA_PROBE) + std::string(4000, 'x');
  ask(m, APPLE, early.c_str());
  TEST_ASSERT_FALSE(m.loaded(2));
  std::string late = "Mozilla/5.0 " + std::string(4000, 'x') + UA_PROBE; // beyond the bound: a browser
  TEST_ASSERT_TRUE(ask(m, APPLE, late.c_str()).answer == portal::Answer::Portal);
  TEST_ASSERT_TRUE(m.loaded(2));
}

void test_android_sequence(void) {
  portal::ClientMemory m;
  portal::Decision d = ask(m, "/generate_204", UA_WEBVIEW, "connectivitycheck.gstatic.com");
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Redirect);
  TEST_ASSERT_FALSE(d.page_request);
  TEST_ASSERT_TRUE(ask(m, "/gen_204", UA_WEBVIEW, "www.google.com").answer == portal::Answer::Redirect);
  d = ask(m, "/portal", UA_WEBVIEW);
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Portal);
  TEST_ASSERT_FALSE(d.page_request);
  d = ask(m, "/generate_204", UA_WEBVIEW, "connectivitycheck.gstatic.com");
  TEST_ASSERT_TRUE(d.answer == portal::Answer::Success);
  TEST_ASSERT_EQUAL_INT(204, portal::successReply(d.check).status);
}

void test_windows_probe_following_the_redirect_does_not_mark(void) {
  portal::ClientMemory m;
  TEST_ASSERT_TRUE(ask(m, "/connecttest.txt", "Microsoft NCSI").answer == portal::Answer::Redirect);
  TEST_ASSERT_TRUE(ask(m, "/portal", "Microsoft NCSI").answer == portal::Answer::Portal);
  TEST_ASSERT_TRUE(ask(m, "/connecttest.txt", "Microsoft NCSI").answer == portal::Answer::Redirect);
}

void test_portal_route(void) {
  portal::ClientMemory m;
  // Served over the home network too, but it says nothing about a client of the AP.
  TEST_ASSERT_TRUE(portal::decide(req("10.0.0.7", "/portal", 2, false, UA_SHEET), m, T0).answer ==
                   portal::Answer::Portal);
  TEST_ASSERT_FALSE(m.loaded(2));
  portal::Request post = req("192.168.4.1", "/portal", 2, true, UA_SHEET);
  post.read_only = false;
  TEST_ASSERT_TRUE(portal::decide(post, m, T0).answer == portal::Answer::Pass);
  TEST_ASSERT_FALSE(m.loaded(2));
}

void test_portal_page(void) {
  const char *safari = "<a class=\"u\" href=\"x-safari-http://192.168.4.1/\">Open in Safari<br>http://192.168.4.1</a>";
  const char *here = "<a href=\"http://192.168.4.1/update\">Continue here</a>";
  for (bool apple : {true, false}) {
    char page[3072];
    size_t n = portal::renderPage(page, sizeof(page), "DK5EN-1", apple);
    TEST_ASSERT_EQUAL_UINT32(strlen(page), n);
    TEST_ASSERT_TRUE(n > 0 && n < 1536);
    const char *wanted[] = {"<title>MeshCom update DK5EN-1</title>", "stay connected to this WiFi", "http://192.168.4.1<",
                            here, "color-scheme:light dark", "<link rel=\"icon\" href=\"data:,\">", "</body></html>"};
    for (const char *w : wanted) TEST_ASSERT_NOT_NULL_MESSAGE(strstr(page, w), w);
    // Only iOS knows the Safari address; Safari warns about plain HTTP first.
    TEST_ASSERT_EQUAL(apple, strstr(page, safari) != nullptr);
    TEST_ASSERT_EQUAL(apple, strstr(page, "not secure") != nullptr);
    TEST_ASSERT_NULL(strstr(page, "Success")); // the Apple probe would take it
    TEST_ASSERT_NULL(strstr(page, "<script"));
  }
}

void test_apple_page_only_for_apple_devices(void) {
  portal::Request r = req("captive.apple.com", APPLE);
  r.user_agent = nullptr;
  TEST_ASSERT_TRUE(portal::isApple(r)); // its check says so, whatever the agent
  r = req("192.168.4.1", "/portal");
  r.user_agent = UA_SHEET;
  TEST_ASSERT_TRUE(portal::isApple(r));
  r.user_agent = "Mozilla/5.0 (iPad; CPU OS 18_0 like Mac OS X)";
  TEST_ASSERT_TRUE(portal::isApple(r));
  r.user_agent = UA_WEBVIEW;
  TEST_ASSERT_FALSE(portal::isApple(r));
  r.user_agent = nullptr;
  TEST_ASSERT_FALSE(portal::isApple(r));
}

void test_portal_page_hostname_is_html_safe(void) {
  char page[3072];
  portal::renderPage(page, sizeof(page), "a<b&c\"d'e>f-1", true);
  TEST_ASSERT_NOT_NULL(strstr(page, "<title>MeshCom update abcdef-1</title>"));
  std::string longName(4000, 'A');
  size_t n = portal::renderPage(page, sizeof(page), longName.c_str(), true);
  TEST_ASSERT_TRUE(n > 0 && n < 1536);
  TEST_ASSERT_TRUE(portal::renderPage(page, sizeof(page), nullptr, false) > 0);
  char tiny[16] = "x";
  TEST_ASSERT_EQUAL_UINT32(0, portal::renderPage(tiny, sizeof(tiny), "DK5EN-1", true));
  TEST_ASSERT_EQUAL_STRING("", tiny);
}

void test_success_replies(void) {
  TEST_ASSERT_EQUAL_STRING("<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>",
                           portal::successReply(portal::Check::Apple).body);
  TEST_ASSERT_EQUAL_INT(204, portal::successReply(portal::Check::Android).status);
  TEST_ASSERT_EQUAL_STRING("Microsoft Connect Test", portal::successReply(portal::Check::WindowsConnect).body);
  TEST_ASSERT_EQUAL_STRING("Microsoft NCSI", portal::successReply(portal::Check::WindowsNcsi).body);
  TEST_ASSERT_EQUAL_STRING("success\n", portal::successReply(portal::Check::FirefoxSuccess).body);
  TEST_ASSERT_EQUAL_INT(200, portal::successReply(portal::Check::FirefoxCanonical).status);
}

void test_home_network_client_is_not_answered(void) {
  portal::ClientMemory m;
  portal::Request r = req("captive.apple.com", "/generate_204", 9, false);
  TEST_ASSERT_TRUE(portal::decide(r, m, T0).answer == portal::Answer::Pass);
  TEST_ASSERT_EQUAL_STRING("/", portal::notFoundTarget(req("foreign.example", "/x", 9, false)));
}

void test_home_network_page_request_does_not_pause(void) {
  portal::ClientMemory m;
  portal::Request r = req("10.0.0.7", "/update", 9, false);
  r.sta_ip = "10.0.0.7";
  TEST_ASSERT_FALSE(portal::decide(r, m, T0).page_request);
  r.path = "/ota/state";
  TEST_ASSERT_FALSE(portal::decide(r, m, T0).page_request);
  r.on_ap = true;
  TEST_ASSERT_TRUE(portal::decide(r, m, T0).page_request);
}

bool redirected(portal::ClientMemory &m, uint32_t ip = 2) {
  return portal::decide(req("x", "/generate_204", ip), m, T0).answer == portal::Answer::Redirect;
}

void test_only_get_or_head_is_a_check_or_loads_the_page(void) {
  portal::ClientMemory m;
  portal::Request post = req("192.168.4.1", "/update");
  post.read_only = false;
  portal::decide(post, m, T0);
  TEST_ASSERT_TRUE(redirected(m));
  portal::Request check = req("x", "/generate_204");
  check.read_only = false;
  TEST_ASSERT_TRUE(portal::decide(check, m, T0).answer == portal::Answer::Pass);
}

void test_page_loaded_over_the_home_network_does_not_count_on_the_ap(void) {
  portal::ClientMemory m;
  portal::decide(req("192.168.4.1", "/update", 2, false), m, T0);
  TEST_ASSERT_TRUE(redirected(m));
}

void test_only_the_page_counts_as_loaded(void) {
  portal::ClientMemory m;
  const char *others[] = {"/ota/state", "/ota/info", "/favicon.ico", "/updatex"};
  for (const char *p : others) portal::decide(req("192.168.4.1", p), m, T0);
  TEST_ASSERT_TRUE(redirected(m));
  portal::decide(req("192.168.4.1", "/"), m, T0);
  TEST_ASSERT_FALSE(redirected(m));
}

void test_reassigned_address_is_redirected_again(void) {
  portal::ClientMemory m;
  m.markLoaded(2, T0);
  m.markLoaded(3, T0);
  m.forget(7, T0 + 100000); // unknown: nothing happens
  m.forget(2, T0 + 59999);  // a DHCP renewal right after the page
  TEST_ASSERT_TRUE(m.loaded(2));
  m.forget(2, T0 + 60000);
  TEST_ASSERT_FALSE(m.loaded(2));
  TEST_ASSERT_TRUE(m.loaded(3));
  TEST_ASSERT_TRUE(redirected(m));
}

void test_reload_and_millis_wrap_keep_the_address(void) {
  portal::ClientMemory m;
  m.markLoaded(2, T0);
  m.markLoaded(2, T0 + 100000);
  m.forget(2, T0 + 130000);
  TEST_ASSERT_TRUE(m.loaded(2));
  m.markLoaded(3, 0xFFFFFF00u);
  m.forget(3, 1000);
  TEST_ASSERT_TRUE(m.loaded(3));
}

void test_upload_start_path(void) {
  TEST_ASSERT_TRUE(portal::startsUpload("/ota/start"));
  TEST_ASSERT_TRUE(portal::startsUpload("/ota/start/x")); // the server routes it there too
  TEST_ASSERT_FALSE(portal::startsUpload("/ota/started"));
  TEST_ASSERT_FALSE(portal::startsUpload("/ota/upload"));
  TEST_ASSERT_FALSE(portal::startsUpload(nullptr));
}

void test_not_found_target(void) {
  TEST_ASSERT_EQUAL_STRING(portal::PORTAL_URL, portal::notFoundTarget(req("foreign.example", "/x")));
  TEST_ASSERT_EQUAL_STRING("/", portal::notFoundTarget(req("192.168.4.1", "/x")));
  TEST_ASSERT_EQUAL_STRING("/", portal::notFoundTarget(req("foreign.example", "/ota/x")));
}

// Every app on a connected phone lands on the node (DNS). One that follows the
// redirect is nobody looking at a page: no pause, not marked.
void test_background_app_request_neither_pauses_nor_marks(void) {
  portal::ClientMemory m;
  TEST_ASSERT_FALSE(ask(m, "/v1/x", "okhttp/4.12", "api.example").page_request);
  const std::string target = portal::notFoundTarget(req("api.example", "/v1/x"));
  const std::string base = "http://192.168.4.1";
  TEST_ASSERT_EQUAL_INT(0, target.rfind(base, 0));
  portal::Decision d = ask(m, target.substr(base.size()).c_str(), "okhttp/4.12", "192.168.4.1");
  TEST_ASSERT_FALSE(d.page_request);
  TEST_ASSERT_FALSE(m.loaded(2));
}

void test_fifth_client_pushes_out_the_oldest(void) {
  portal::ClientMemory m;
  for (uint32_t ip = 1; ip <= 4; ++ip) m.markLoaded(ip, T0);
  m.markLoaded(1, T0); // already known: takes no second slot
  for (uint32_t ip = 1; ip <= 4; ++ip) TEST_ASSERT_TRUE(m.loaded(ip));
  m.markLoaded(5, T0);
  TEST_ASSERT_FALSE(m.loaded(1));
  for (uint32_t ip = 2; ip <= 5; ++ip) TEST_ASSERT_TRUE(m.loaded(ip));
  TEST_ASSERT_FALSE(m.loaded(0));
}

} // namespace

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_before_the_ap_opens_nothing_changes);
  RUN_TEST(test_ap_open_switches_auto_reconnect_off_and_searches_every_20s);
  RUN_TEST(test_no_attempt_while_a_scan_runs);
  RUN_TEST(test_attempt_runs_until_the_end_event);
  RUN_TEST(test_lost_event_does_not_block_forever);
  RUN_TEST(test_upload_pauses_without_limit);
  RUN_TEST(test_page_request_pauses_for_60s);
  RUN_TEST(test_page_polling_for_6_minutes_gets_one_attempt_after_5);
  RUN_TEST(test_forced_attempt_waits_for_a_running_scan);
  RUN_TEST(test_address_gained_and_lost);
  RUN_TEST(test_ap_only_never_searches);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_old_page_request_does_not_return_after_a_wrap);
  RUN_TEST(test_own_hosts);
  RUN_TEST(test_hostile_and_foreign_hosts);
  RUN_TEST(test_check_paths);
  RUN_TEST(test_iphone_sequence);
  RUN_TEST(test_probe_never_marks_or_pauses);
  RUN_TEST(test_portal_page_does_not_pause_the_search);
  RUN_TEST(test_loading_update_marks_for_the_apple_probe);
  RUN_TEST(test_missing_and_overlong_user_agent);
  RUN_TEST(test_android_sequence);
  RUN_TEST(test_windows_probe_following_the_redirect_does_not_mark);
  RUN_TEST(test_portal_route);
  RUN_TEST(test_portal_page);
  RUN_TEST(test_apple_page_only_for_apple_devices);
  RUN_TEST(test_portal_page_hostname_is_html_safe);
  RUN_TEST(test_success_replies);
  RUN_TEST(test_home_network_client_is_not_answered);
  RUN_TEST(test_not_found_target);
  RUN_TEST(test_background_app_request_neither_pauses_nor_marks);
  RUN_TEST(test_fifth_client_pushes_out_the_oldest);
  RUN_TEST(test_sta_upload_that_loses_the_link_rejoins_at_once);
  RUN_TEST(test_sta_upload_is_not_paused_by_a_page_on_the_ap);
  RUN_TEST(test_sta_upload_loss_before_the_ap_opens);
  RUN_TEST(test_ap_upload_that_loses_the_link_does_not_search);
  RUN_TEST(test_page_polling_during_a_long_ap_upload_never_searches);
  RUN_TEST(test_an_address_ends_the_page_pause);
  RUN_TEST(test_scan_request_waits_for_upload_join_and_scan);
  RUN_TEST(test_home_network_page_request_does_not_pause);
  RUN_TEST(test_only_get_or_head_is_a_check_or_loads_the_page);
  RUN_TEST(test_page_loaded_over_the_home_network_does_not_count_on_the_ap);
  RUN_TEST(test_only_the_page_counts_as_loaded);
  RUN_TEST(test_reassigned_address_is_redirected_again);
  RUN_TEST(test_reload_and_millis_wrap_keep_the_address);
  RUN_TEST(test_upload_start_path);
  return UNITY_END();
}
