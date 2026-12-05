# F2 patterns: connectivity, Bluetooth LE, firmware update and boot

Source: `/tmp/audit-research/w2/F2-net-ble-ota.rows.md` (439 primary rows, file lines 5 to 443) and the wave-1 notes. Row ids repeat in the file (one defect seen by several gatherers), so "Rows" counts file rows, not distinct defects. Evidence ids are given as they appear in the rows. "Census" means a live-code observation from `census-*`, not a confirmed defect. "Notes only" means the evidence comes from the pattern notes, not from a row of this file.

Proposed section placement is explained at the end (Part 3). Home labels: existing sections where the checklist already has the topic; NEW SECTION otherwise.

---

## Part 1: patterns

### Network: link, addressing, recovery

### F2-01 Blocking network call on the loop task
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (extends §3.4 and §3.6 for the network case)
- Rows: 10 | Yield: high
- Evidence:
  - TM-34-LOOPAPI (row 49): WiFi.getMode() each loop pass waited 2.7-2.9 s for the WiFi task
  - NET-05 (56) and up#1333 (89, 191): hostByName blocked the loop up to 31 s, twice, no retry
  - up#94 (197): AP out of range hung the whole node, user report
  - up#1115 4.2 (249): delay()s in WiFi bring-up, esp_wifi_* from loop during scan
  - census-structure (109, 110): census, no blocking connect/hostByName/WiFi.begin wait left on the loop task
- Draft:
  - **Blocking network or WiFi-driver call on the loop task:** a synchronous DNS lookup (up to 31 s), a WiFi-driver query that waits for the driver task while it scans, a blocking Ethernet begin, or a `delay()` in bring-up freezes the main loop, and with it LoRa RX/TX, the watchdog feed and every unrelated service. The symptom reads as "node hangs sometimes", never as a network error (TM-34-LOOPAPI, NET-05, up#1333, up#94, up#1115 4.2). The fix that held was event-driven state (STA start/stop and got-IP events instead of polling the driver) and DNS issued from the network stack's own thread with a result cache and bounded retry. *Check:* list every call that can wait on a peer or on the WiFi/lwIP task (`hostByName`, `gethostbyname`, `WiFi.getMode`, `esp_wifi_*`, `WiFiClient::connect`, `Ethernet.begin`, `NTPClient::forceUpdate`) and name the task each runs in. Anything reachable from the loop task needs a bounded wait, a result callback or a worker task. Test by pulling the AP, by pointing DNS at a dead resolver and by unplugging Ethernet, and watch the loop heartbeat, not the serial log (rule: no `esp_wifi_*` from the loop unless connected).
  - A clean census is useful evidence: record the grep and the task of each hit (census-structure: DNS runs through a tcpip-thread callback, NTP is async with a 2.5 s timeout, the update HTTP/TLS client runs in its own task).
- Grep:
  ```
  hostByName|gethostbyname|getaddrinfo
  WiFi\.getMode|esp_wifi_[a-z_]+\(
  Ethernet\.begin|forceUpdate\(
  ```
- Flags/tools: loop-heartbeat breadcrumb with a max-gap marker; fault-injection soak (no AP, no resolver, no link).

### F2-02 Network feature runs without its precondition, or a service lives inside an unrelated feature block
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (extends §26.4 "do work only when needed" and §26.3 ordering)
- Rows: 16 | Yield: high
- Evidence:
  - TM-45 (247, 362, 398): NTP reply read only inside the gateway-only receive path, 0 successes vs 545 timeouts in 9.1 h
  - ETH-01 (117, 250): link poll, heartbeat and DHCP renewal inside the gateway block
  - N-23 (119): persisted `--extudp on` froze every boot when the network was not initialised
  - P-0111 (171, 395): net console required a station link, never started in pure AP mode
  - WIFI-START-GATE / N-36 (185, 404): empty SSID guard sat before the AP branch, erased node never raised its AP
  - up#204 (198): gateway on, WiFi absent: node digipeated but its packets were never gated
- Draft:
  - **Service gated on the wrong precondition:** the gate is either nested inside an unrelated feature (`if (bGATEWAY)` around DHCP renewal, link polling, NTP harvest) or tests a precondition that is too narrow (station-connected only, so AP-only and Ethernet-only nodes never start the console), too wide (a persisted setting starts a socket before any interface has an IP), or in the wrong order (an SSID guard that returns before the AP branch). The node works in the developer's configuration and silently loses a service in another (ETH-01, TM-45, P-0111, N-36, N-23). *Check:* for each network-dependent service write the truth table interface (STA, AP, Ethernet, none) by feature switches (gateway, web, EXTUDP, console) and test every row; maintenance paths (lease renewal, link poll, time sync) must sit outside every optional feature block (rule P-08: "what a node with IP but no gateway needs sits outside `if(bGATEWAY)`"). Start and stop must be idempotent: a stop that runs every loop pass without a state test is a bug (WEB-STOP-01, row 170), and a stop inside a services block is skipped when that service is the only one (P-0169, row 172).
  - Persisted network settings must not be able to hang boot: gate socket start on a verified interface with an address, not on the stored string (N-23, N-20).
- Grep:
  ```
  if *\( *bGATEWAY *\)
  WL_CONNECTED
  WiFi\.status\(\)
  ```
- Flags/tools: host truth-table test over the pure gate header (`net_console_gate.h`, `wifi_start_gate.h` style); twin test for both platforms.

### F2-03 Liveness checks with blind spots
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 13 | Yield: high
- Evidence:
  - TD-21 (15, 85, 168, 260, 323, 403): associated, IP path dead, node offline 47 min; watchdog only acted on link drop
  - BL-07 (237, 299): heartbeat watchdog arms only after the first BEAT, so a node that never gets one never warns
  - UDP-03 (169, 327): any datagram on the gateway port refreshed the heartbeat timer, hiding server silence
  - GW-FLAG-1324 (349): WiFi up but Internet down, relays flagged as uploaded, phone got a false "server reached"
  - wifi_liveness (403): the ICMP probe itself must not hold a task (esp_ping held a 3 KB stack)
- Draft:
  - **Link-level health used as proof of service:** `WL_CONNECTED` or "socket open" says the radio is associated, not that packets flow. A node starved of internal heap stayed associated with a dead IP path for 20+ minutes to 47 minutes while the watchdog, keyed on link drop, never fired (TD-21). The fix was an application probe: ICMP echo to the gateway every 30 s from the network thread, 3 failed rounds reconnect, 3 more reset the network, 10 more restart; the probe state machine ignores replies of older rounds and never uses sequence 0 across wrap (wifi_liveness). *Check:* for every "online/alive/uploaded" flag, name the evidence that sets it and the evidence that clears it. The probe must target what can change (the current default gateway, re-read each round, not a value captured at join) and must not cost a task or heap.
  - **Watchdog that arms late or is kept young by noise:** a timer armed on the first event never fires for a node that never gets one (BL-07: 8.5 h silent downlink, cause was a server-side block, but the node could not tell); a timer refreshed by any datagram on an unfiltered port is held young by LAN noise (UDP-03, bench: 130 s silent before the fix). *Check:* arm watchdogs at boot or at "service enabled", not at first success; refresh only on the specific frame types the peer sends; test with junk datagrams and with a peer that never speaks.
  - **Success flag derived from a weaker fact:** a gateway flag meaning "uploaded" set when WiFi was up while Internet was down made neighbours skip relays (GW-FLAG-1324). Require a peer frame within a window before claiming delivery.
- Grep:
  ```
  last_upd_timer|hb_warn
  checkWifiPing|esp_ping
  ```
- Flags/tools: fault injection: associate, then drop the gateway's ARP/ICMP; model the arm/refresh/clear conditions as a small state machine test.

### F2-04 Vanished peer holds the single connection slot (half-open TCP)
- Home: §22.1 KISS TCP Client Slot Management
- Status: extends (§22.1 asks about slot cleanup on disconnect, not about peers that vanish without FIN, accept being skipped while a session is logged in, or handshake slots held by slow bytes)
- Rows: 13 | Yield: high
- Evidence:
  - F6 (row 9): vanished peer keeps `s_client_fd`, accept() never called, single client slot blocked
  - up#1235 1.3 / P-0168 (259, 173): net console blocked every new login until power cycle, `accept()` skipped while session authenticated
  - NET-10 / STAB-06 (376): handshake slot held about 34 min by one byte per 29 s
  - up#1339 (189): silent peer held the login slot, now at most 3 s
  - TM-50 (114, 344): router reboot killed the node side without FIN, the logger sat 2.4 h on recv timeouts
  - AppLink-bench (62): session dying with the chip gives no FIN, the client needs a heartbeat timeout
- Draft:
  - **Slot or listener that a dead peer can hold forever:** with one client slot, a peer that disappears without FIN (router reboot, Wi-Fi roam, power loss) keeps the descriptor; the server skips `accept()` while a session exists and every later client is refused until power cycle. The same holds for a handshake slot that waits on a slow recv (30 s timeout per byte) and for the client side, which sits on recv timeouts (TM-50). *Check:* every accepted socket gets TCP keepalive (fork values 60/10/3 s) or an application idle timeout; `accept()` keeps running while a session exists and a valid new login takes over; handshake has an absolute total deadline, not a per-recv one; a liveness probe (`MSG_PEEK`) or kiss-stop on WiFi loss exists; stop/off commands close the listener, not only the session. Test: kill the client's network without FIN and connect a second client; send one byte every 29 s to the handshake. For tooling that stays connected for hours (loggers, bench harness) require a silence watchdog and idempotent re-apply after reconnect.
  - Both ends: an app-side heartbeat timeout is part of the protocol, because the node cannot send FIN when the chip resets (AppLink-bench).
- Grep:
  ```
  SO_KEEPALIVE|TCP_KEEPIDLE|setKeepAlive
  MSG_PEEK
  accept\(
  SO_RCVTIMEO|setTimeout
  ```
- Flags/tools: TLA+/model of slot takeover (netconsole model found three defects); `iptables`/router-side drop test.

### F2-05 Static IP, DNS and hostname: several spellings of one setting, silent substitution
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 15 | Yield: high
- Evidence:
  - NET-02 (40, 283): fixed IP with empty or short DNS silently substituted a public resolver literal, server lookup failed, no server traffic, web still worked
  - RAK-ETH-DNS-01 / up#1289 (35, 226, 264, 389): RAK static path hard-coded DNS and never read the node setting
  - NET-03 (55, 284): failed `WiFi.config()` printed and ignored, "has IP" derived from the settings string
  - NET-06 (57, 286): static address applied only from the got-IP path, so no DHCP server means never applied
  - NET-HAMNET (41): gateways on fixed IP without own DNS got an unresolvable server name
  - hostname (8): no `setHostname` anywhere, core re-applies its default on each STA transition
- Draft:
  - **One network setting, several code paths, each with its own default:** static-IP handling existed as five spellings of the "is static" check, a DHCP path and a fixed-IP path with different fallback servers (CTY-01, row 251), and an Ethernet path with a hard-coded resolver while the WiFi path honoured the user setting (RAK-ETH-DNS-01). When the setting is empty or malformed the code substitutes a literal silently, and the symptom (no server traffic) is far from the cause (NET-02, NET-HAMNET). *Check:* for IP, gateway, mask, DNS and hostname, enumerate every consumer on every platform (WiFi STA, AP, Ethernet, safeboot) and prove they read the same stored value through one helper (`eth_dns.h` style); any substituted default logs one line at the substitution point; "has IP" comes from reading the interface back (`localIP()`), never from the settings string; static config is applied before the DHCP attempt, not from the got-IP event.
  - **Hostname and DNS server are separate defects:** the framework derives a default hostname (`esp32-XXXXXX`) and re-applies it on every `WiFi.mode()` change, so `setHostname` must run before each mode change, not once at init (row 8; Ethernet and nRF52 not covered). A resolver the node cannot reach (private or isolated network) leaves the server address at 0.0.0.0 with no error. *Check:* DHCP-lease the node and read its name at the router; test with an empty DNS field on a network without Internet.
- Grep:
  ```
  setHostname|WiFi\.config\(|setOwnDns|node_owndns
  ```
- Flags/tools: native test of the DNS selection helper with the full truth table; `--info` must print the effective, not the stored, values.

### F2-06 Ethernet/DHCP recovery destroys state it should keep; chip reset leaves stale sockets
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - ETH-04 (31, 177, 230, 255, 289, 290, 334, 390): every recovery path called `Ethernet.begin()`, zeroing the held lease and sending DISCOVER; unicast OFFER dropped; gateway off 12.5 h
  - ETH-06 (104, 192, 314): hardware reset wiped sockets but the EXTUDP latch stayed; unbounded send wait; loop hung 52 h without sending
  - ETH-02 / ETH-02b (124, 125): acquire path lived only inside the gateway block; late lease left web and EXTUDP dead up to 15 min
  - ETH-05 (174, 257, 333): hardware reset waited 2.5 s, PHY needs about 4 s; static node ran a real DHCP exchange
  - ETH-07 (408): socket left open across chip reset, memory freed under a running handler
- Draft:
  - **Recovery action that drops valid state:** a generic "reset the network" path (`Ethernet.begin()`, chip reset) zeroes the interface address and starts DISCOVER while the router still holds the lease, and a unicast OFFER is ignored by a chip at 0.0.0.0. The node was offline for hours until a spontaneous recovery (ETH-04). The fix is a decision function: keep the held lease and reopen only the socket, escalate to full DHCP only if that stalls, hardware-reset the chip once after repeated failures, rate-limited, and seed the RNG so the DHCP transaction id differs per boot (eth_recovery). *Check:* for each recovery path state what it destroys and whether the previous state was still valid; static-configured nodes must never enter the DHCP branch (ETH-05); wait for PHY link (measure it: 2.5 s was too short) before retrying; test the decision table on the host with wrap cases.
  - **State that outlives the hardware reset:** after a chip reset every socket on the chip is gone. A latch such as "extern socket is open", or a handler still running on the freed socket, then calls into a library send loop that waits without bound (ETH-06, ETH-07, row 24: no `return` after `resetExternUDP()`, closed socket used). *Check:* every hardware or interface reset first drops all socket latches and sessions (without touching the chip), then reopens; no code after a teardown call may use the handle; a stale-sweep latch exists. Field-confirmation needs the service active or a forced chip reset (row 291).
  - Check the physical layer before blaming firmware: a "link up but no DHCP on any image" case was the router port (row 94).
- Grep:
  ```
  Ethernet\.begin|resetDHCP|initETH
  hasExternIPaddress|resetExternUDP
  ```
- Flags/tools: fault-injection soak without Ethernet link; native test of the recovery decision table (22 cases in the fork).

### F2-07 UDP receive path wedged for good by one oversized datagram, and silent ingress loss
- Home: §22.5 AXUDP Network Gateway Safety (UDP receive) | NEW SECTION "Network Resilience" (place after §22)
- Status: extends (§22.5 covers frame size validation but not the library state left behind)
- Rows: 7 | Yield: high
- Evidence:
  - UDP-02 (39, 115, 246, 436): one 255-byte datagram, 254 read, `parsePacket()` returns 0 until reboot
  - NET-04 (374): same defect on the gateway downlink path, GATE/BEAT/CONF dead until reboot (UDP-02 fixed for EXTUDP only)
  - UDP-INGRESS (44, 99): at 50 datagrams/s, 87 of 140 lost before the firmware read them, invisible to counters
- Draft:
  - **Partial read leaves the socket permanently deaf:** on the arduino-esp32 UDP class, reading fewer bytes than the datagram holds leaves the remainder in the receive buffer, and `parsePacket()` then returns 0 until the buffer is drained. One over-long datagram from anyone on the LAN silently ends receive. The fix: `flush()` the remainder and count and log the incident. The twin receive path (gateway downlink) kept the defect after the first was fixed (UDP-02, NET-04). *Check:* every `read(buf, N)` on a datagram socket is followed by a flush of the rest when `parsePacket() > N`; both platform twins and every UDP consumer are checked, not the first one found; a test sends N, N+1 and 2N bytes and then a normal datagram. Also check `buf[len] = 0` after a read of exactly the buffer size (M9).
  - **Receive loss before the application:** a socket that overflows its kernel buffer drops datagrams that no counter sees (UDP-INGRESS). *Check:* a measured rate test at the maximum expected rate, with a counter from the socket layer (or a sequence number in the test traffic).
- Grep:
  ```
  parsePacket\(\)
  \.read\( *[a-zA-Z_]+ *, *[A-Za-z0-9_]+ *\)
  flush\(\)
  ```
- Flags/tools: host test with a fake UDP class that models the wedge; ESBMC/TLA+ model of the drain loop was used in the fork.

### F2-08 Malformed input triggers a full link reset
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 6 | Yield: high
- Evidence:
  - H6-01 (12, 42, 59, 123, 356): zero-padded or bad-GATE datagram on UDP 1990 caused WiFi teardown, 9 s offline, sometimes a reboot; any LAN host can reach the socket
  - EXT-01 (60): telemetry frame produced an empty write whose false-y result was read as a failed write and tore the socket down
- Draft:
  - **Recovery escalation reachable by untrusted input:** a parser's "frame invalid" outcome called the generic recovery function (`resetMeshComUDP()` = `WiFi.disconnect(true,true)` plus radio off), so one malformed datagram from the LAN cost a 9 s outage or a reboot (H6-01, found on the bench after a reliability change had introduced it). An empty write mistaken for a failed write did the same on a different path (EXT-01). *Check:* for each call to a reset/teardown/reboot function, trace its inputs: can a remote or merely misformatted frame reach it? A parse failure drops the frame and counts it; teardown is reserved for a verified link failure (caller checks `WiFi.status()`); the least destructive action is taken first (re-arm the socket, not the radio). Distinguish "wrote zero bytes because there was nothing to write" from a failure before acting on a write result. Test: send each malformed shape (zero padding, short, long, bad indicator) and assert the link stays up.
- Grep:
  ```
  resetMeshComUDP|resetExternUDP|WiFi\.disconnect\( *true
  ```
- Flags/tools: native twin test of the datagram handler with a hostile corpus; bench assertion that RSSI/IP state is unchanged after the shot.

### F2-09 Network endpoint setting: stale latch, resolved-once cache, unsafe target
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 11 | Yield: medium
- Evidence:
  - EXT-PEER-01 (29, 83, 160, 268, 353): peer change not applied until reboot, empty peer opened a socket, a hostname peer on a resolver-less platform latched the old address
  - STAB-02 (383): server hostname resolved once per boot, never invalidated; a server IP change kills the uplink until reboot
  - EXT-LAZY-START (61): first frame after `--extudp on` silently dropped, socket started lazily
  - 04f475a4 (165): keep-old-address protection applied beyond the refresh, a failed new name blocked retry
  - EXT-03 (184, 391): target 255.255.255.255 (or directed broadcast, multicast, own address) streamed every heard frame to the whole LAN
- Draft:
  - **Resolved or latched endpoint that never refreshes:** a value read once (DNS answer, peer address, "socket is open" flag) is cached for the whole uptime, and a change by the user or the network takes effect only at reboot; on a platform without a resolver a hostname peer silently keeps the old address (EXT-PEER-01, STAB-02). The "keep the old address while refreshing" protection must end with the refresh (04f475a4). *Check:* every cached resolution has a TTL or a re-resolve trigger (heartbeat timeout, setting change); a setting change is applied immediately, including the empty/delete case; a platform that cannot resolve says so once and leaves the feature off; the first event after enabling must not be lost to lazy start.
  - **Outbound target not validated:** a setting that names where the node sends accepts broadcast, multicast, 0.0.0.0, the node's own address or the directed broadcast of its subnet (a `.255` in a wider mask is a host) and floods the LAN (EXT-03). *Check:* validate on every surface (console, JSON import, BLE, web, stored value) and again after DNS resolution; the parser is strict.
- Grep:
  ```
  hostByName|dns_gethostbyname
  node_hostip|s_dnsKeepOld
  ```
- Flags/tools: native test of the target validator (`extudp_target.h` style) with mask cases.

### F2-10 WiFi join: pinned AP, security mode and driver defaults
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 21 | Yield: high
- Evidence:
  - TM-24 / TD-01 (13, 37, 45, 116, 248, 355, 429): firmware pinned channel and BSSID from its own scan; 0/24 first-try joins, 55 s to IP; SSID-only join gave 24/24
  - TM-34-SAE (14, 48, 304, 427): WPA3-SAE on a transition AP gave AUTH_EXPIRE; SAE needs PMF, which the framework re-sets on every begin
  - TM-24-CORRECT (47): the premise "setAutoReconnect never called" was wrong (default is on); enabling driver 802.11k/v was a trap
  - TM-48 (51, 113, 345) and up#1162 (253): the recovery image carried an older join, blocking 15 s join with no AP fallback
  - #87/#94/#91/#639 (16): the same root cause reported upstream for 18 months and closed as "no longer reported"
- Draft:
  - **Hand-rolled AP selection and security mode:** the code scanned, picked the strongest AP and pinned channel and BSSID, which disabled the driver's all-channel scan and next-AP logic; with a WPA2/WPA3 transition AP the pinned first attempt failed with AUTH_EXPIRE 24 of 24 times and every boot cost 55 s (TM-24, TM-34, TD-01). Wrong theories (weak signal, RF, BLE coexistence, wrong AP) took weeks before measurement showed the join policy (TD-01-THEORY). *Check:* join by SSID only with `ALL_CHANNEL_SCAN` and signal sort and let the driver own fallback; if the security stack needs PMF/SAE adjustments, set them after each `begin()` because the framework re-applies them; measure first-join success over 24 cold boots on a mixed-mode AP before accepting any join change; document the router requirement (WPA2 or mixed) when WPA3-only is unsupported.
  - **Recovery or secondary image carries an older copy of the join code:** the safeboot image still had the pre-fix join (pinned AP, blocking 15 s join, AP fallback last) and was unreachable over weak WiFi (TM-48). *Check:* every image with its own WiFi code (recovery, bootloader-stage updater) uses the same join pattern and is rebuilt when the pattern changes; the AP fallback starts after a bounded non-blocking join.
  - Check build assumptions: a prebuilt SDK ignores `sdkconfig`/`-D` for compiled-in features, so enabling a capability flag may advertise it without the supplicant support (TM-24-CORRECT).
- Grep:
  ```
  WiFi\.begin\(|bssid_set|WIFI_FAST_SCAN|ALL_CHANNEL_SCAN
  esp_wifi_disable_pmf_config|setMinSecurity|WIFI_SAE_POLICY
  ```
- Flags/tools: bench join test (24 cold boots, first-try success rate, time to IP) logged per AP mode.

### F2-11 WiFi reconnect: competing owners, blind "give up" window, unharvested driver reconnect
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 10 | Yield: medium
- Evidence:
  - TM-34 (302): after the boot retry gave up nobody harvested a driver-side reconnect; 5 min later the web timer tore the working link down
  - TM-34 (303): three competing reconnect owners (core, `checkWifiPing()`, 5-minute timer) plus a dead branch
  - C25b (274): `doWiFiConnect` gave up after ten polls; the driver associated at 55 s
  - (87): after heap starvation the driver auto-reconnect did not recover within 180 s; a forced disconnect plus begin reconnected in 3.5 s
  - up#207 / up#203 (199, 200): display stuck on "Starting now", web page shows no IP after WiFi returns (stale state)
- Draft:
  - **Reconnect with more than one owner, or a deadline nobody listens past:** the arduino core, a watchdog and a periodic timer each tried to reconnect; the "give up after N polls" path stopped listening while the driver kept going, so a later successful association was never recorded (`hasIPaddress` stayed false) and a timer then disconnected the working link (TM-34, C25b). Display and web state then stay stale after the AP returns (up#207, up#203). *Check:* one owner of reconnect (the driver), with the application reacting to events (STA got-IP, disconnect), not to polls with a deadline; any "give up" path leaves an event consumer in place; staged watchdog with a grace period of at least a few minutes; unit-test the staged escalation (reconnect, reset, restart) as a pure state machine; test AP loss and return, hidden SSID and wrong SSID.
- Grep:
  ```
  setAutoReconnect|iWlanWait|STA_GOT_IP|ARDUINO_EVENT_WIFI_STA_GOT_IP
  ```
- Flags/tools: event-log assertions on bench (got-IP exactly once per association).

### F2-12 Network environment assumptions: fallback AP, captive portal, IPv6-only, resolver reach
- Home: §22.6 WiFi Manager Security
- Status: extends (§22.6 covers AP password and mDNS, not the behaviour assumptions below)
- Rows: 1 | Yield: low
- Evidence:
  - safeboot AP fallback (367): AP not started at boot, open AP after 25 s without station join, by decision
  - NET-02 / NET-HAMNET (40, 41): literal public resolver on networks that cannot reach it; see F2-05
  - No other MeshCom instance for captive portal, IPv6-only network or DNS rebinding; general C/C++/embedded knowledge (see also F2-21)
- Draft:
  - **Network assumptions that fail in other environments:** (a) a fallback AP that is open or default-credentialed is reachable by anyone nearby and needs a timeout and a note in the threat model (MeshCom decided open AP in the recovery image, row 367); (b) a captive portal or a hotspot that blocks DNS or non-HTTP traffic makes "connected" different from "has Internet", so update and time checks need a bounded failure state, not an infinite retry; (c) an IPv6-only or NAT64 network gives no IPv4 address from DHCP, so a node that requires `localIP() != 0` never comes up; the fork never enables IPv6, so state this and test that IPv6 router advertisements and ICMPv6 Packet Too Big cannot reach the stack (lwip#1 is unreachable only for that reason); (d) a private or isolated network does not reach a public resolver (F2-05). *Check:* list the networks the product claims to support and run join, DNS, NTP and update against each class (hotspot, captive portal, isolated VLAN, IPv6-only) once; write down what is unsupported.
- Status note: evidence for (b) and (c) is general knowledge; no MeshCom row.

### F2-13 Wire-supplied MTU or length without a floor hangs the network thread
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (extends §4.4 for the floor case)
- Rows: 5 | Yield: high
- Evidence:
  - lwip#2 / LWIP-2 / FORMAL-01 lwIP #2 (129, 140, 394): DHCP option 26 MTU 13 to 27 gives fragment size 0, `ip4_frag` loops forever, WDT reset at every renew (boot loop from a rogue DHCP server)
  - lwip#1 (128): ICMPv6 Packet Too Big stores a path MTU with no floor, `ip6_frag` spins; unreachable in the fork (IPv6 off)
  - LWIP-1/8 (141): ND6 paths without floor or length check, not reachable
- Draft:
  - **Attacker-chosen size parameter with a ceiling but no floor:** the stack accepts any MTU below the current one, so a value that leaves no room for a fragment header produces a zero-length fragment and an endless loop in the network thread, which the task watchdog ends with a reset on every lease renewal (lwip#2). The fork's answer is a link-time `--wrap` of the fragmenter that restores a sane MTU, because prebuilt libraries cannot be patched in source (LWIP-2, lwip_mtu_guard). The first-bind clamp alone did not cover renewals. *Check:* for every length, MTU, count or interval that arrives from the wire (DHCP options, ICMP, mDNS, DNS) confirm a floor as well as a ceiling, and that a zero or tiny value cannot make a loop's step zero. Review the unreachable cases (IPv6) by confirming the feature is off in the built `sdkconfig`, not by assumption. Test: a rogue DHCP server offering MTU 1, 20, 27, 68, 575, 576, 0.
- Grep:
  ```
  --wrap=ip4_frag|mcMtuFloor|lwip_mtu_guard
  ```
- Flags/tools: `nm -l` on the linked image to prove the override or wrap is linked; host test of the floor function.

### F2-14 Configured MTU/MSS does not reach the stack that sends the page
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 8 | Yield: medium
- Evidence:
  - up#1183 (225, 254, 430): web page truncated for a browser in a routed subnet; W5100S does not limit MSS; `Sn_MSSR` latches at socket open, so later writes did nothing and first connections stayed at MSS 1460
  - NMTU / up#1190 (183, 242, 256, 396): prebuilt lwIP has `TCP_MSS` 1436, so only `netif->mtu` works at runtime; `netif_add()` resets the MTU; the hook placed on AP start raced netif creation
  - (431): the chip's hardware ping responder corrupts echo byte 119, so ping is no MTU instrument
- Draft:
  - **MTU is configured where it has no effect:** a `-D` flag is shadowed by the prebuilt stack, a chip register latches at open, a netif hook runs before the netif exists, or the hook sits on the wrong event and `netif_add()` later resets the value to 1500. The visible symptom is a truncated web page for clients behind a smaller path MTU (up#1183). *Check:* read back the effective MTU/MSS per interface (STA, AP, Ethernet, recovery image) after link-up on every platform, with a test peer behind a 1280 path; pin the hook placement with a test; do not use a chip's hardware ping as the MTU instrument (its echo reply is corrupt above 119 bytes). For W5100S-class chips write MSS before socket open and reopen stale listeners.
- Grep:
  ```
  netif->mtu|TCP_MSS|Sn_MSSR|node_ethmtu
  ```
- Flags/tools: bench test with `ping` of fixed sizes through a constrained path plus a page-load size check.

### F2-15 Third-party network library: unbounded waits and misread contracts
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (extends §20.4 library API drift and §24.2)
- Rows: 7 | Yield: high
- Evidence:
  - N-20 (101, 118): `Ethernet.begin()` 10 s and W5100S socket calls froze the loop 8-120 s without link; with SPI garbage the library status loops never return
  - up#1224 / socketSend (92, 258): waits for SEND_OK with no timeout; closed socket gave a 2 s stall
  - C23 (273): library contracts misread: `readData` length by value, `parsePacket` 0 while unread data, NTPClient `forceUpdate` flushes the shared socket and blocks 1 s, tinyxml2 does not write on failure
  - TM-35 (397): the stock NTP client blocked the loop up to 1 s and ate GATE/CONF frames on the shared socket
  - N-29 (432): `readData` length never updated, every reception billed as 255 bytes of airtime
  - ETH-06 (see F2-06): library send loop waits without bound, 52 h hang
- Draft:
  - **Library call with an unbounded wait or an undocumented side effect:** a driver loop that waits for a hardware status with no timeout (W5100S send, `begin`, DHCP) turns a missing cable or noise on the bus into a frozen main loop; a convenience client that flushes a shared socket eats frames meant for another consumer. The fork patched the library at build time (a 3 s deadline in the send loop) with an idempotent patch script that fails loud if the anchor text is missing. *Check:* for every third-party call that touches the network or a bus, read the loop and find the exit condition; if it waits on hardware, bound it (patch or own wrapper) and test with the hardware absent, with the link down and with noise. Write each library contract the code depends on (length by value or by reference, behaviour on failure, shared state) as a comment citing the library line. A reviewed library patch needs the same review as own code, a test that fails when the anchor text changes, and a removal note.
- Grep:
  ```
  SEND_OK|socketSend|socketSendUDP
  forceUpdate|Ethernet\.maintain
  ```
- Flags/tools: hardware-absent soak; `tools/*_patch.py` idempotence tests.

### F2-16 Vendored IDF network libraries: remote parse and allocation defects
- Home: §24.1 ESP-IDF / ESP32 CVEs to Check | §24.2 Library-Specific Issues
- Status: extends (§24.1 lists CVEs; it has no mDNS, DHCP-server or lwIP rows and no method for prebuilt libraries)
- Rows: 7 | Yield: medium
- Evidence:
  - IDF-2 (143): DHCP server option parser reads past the packet (GHSA-g764-gwc3-75m5)
  - IDF-1 (144): mDNS name decompression recursion without depth cap (GHSA-7fpr-vjw5-2c86)
  - lwip#3 (130) and LWIP-3/6/9 (145): mDNS NULL question list after a repeated PTR answer, A/AAAA copy without rdlength, 1-byte over-read
  - lwip#5 / LWIP-4/5 (131, 142): DHCP-server malloc unchecked, lease pool exhaustion by random-MAC DISCOVER flood on the open soft AP
  - FORMAL01-GAPS-c (76): the NULL-question bug is present in all linked mDNS versions; the own override compiled for IDF 4 only
- Draft:
  - **Remote-reachable parsers in prebuilt IDF components:** the mDNS responder, the DHCP server on the soft AP and lwIP parse untrusted LAN packets with unchecked allocations, uncapped recursion and over-reads; no authentication stands in front. The fork's routes (prebuilt libraries cannot be patched in source): replace the object (`idf_override/*.c`, with malloc checks, bounded option walk, datagram length 240-1500, lease limits, recursion depth 8), link-time wrap, or accept with a stated reason (LAN-only, low risk). *Check:* list each IDF component that listens (mDNS, DHCP server, DNS server, lwIP ND6) and for each: version, advisories, whether the feature is enabled, and which fix route is used; verify the override is linked (`nm -l`) for every IDF version in the build matrix, not only the first (FORMAL01-GAPS-c); check what the compiled library no longer does (see F2-23). Disable mDNS and the AP DHCP server where not needed.
- Grep:
  ```
  mdns_init|MDNS\.begin|dhcps|WiFi\.softAP
  ```
- Flags/tools: `nm -l`, advisory lookup per IDF version, host fuzz of the option walker (done in the fork as a pure header).

### F2-17 Library/HTTP size cap whose premise was never measured
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new
- Rows: 4 | Yield: high
- Evidence:
  - AE-01 / AU-28 (146, 407): patch rejected any HTTP header line of 2048 bytes or more; GitHub's 302 carries a 4204-byte CSP line; every auto-update download failed with a generic connection error
  - AU-28/AE-01 (372): the doc premise "far below 2 KiB" was false; text tests passed it
  - AU-28/F1-S19 (373): the same cap was latent on the check path (325 bytes today)
- Draft:
  - **Hardening limit chosen without measuring the real input:** a cap added to stop an unbounded header read (a trickling server could grow a String forever) rejected a real response, and the failure surfaced as "no HTTP server", not as "header too long". The first version passed all text-level tests; only a behavioural test that runs the stock function on the host against captured wire bytes found it. The corrected version stores 4 KB per line, 32 KB per header block, 30 s total deadline, drains unused long lines and fails only on lines the code uses. *Check:* every new limit on an external response (header line, body, redirect count, certificate chain) names the measured maximum of the real peer, with a margin, and a test replays captured responses; the limit's error code is distinct from "connection failed"; the first release of a hardening patch is bench-tested against the real server before it ships. Combine with a total deadline: a per-byte timeout that restarts on each byte lets a slow peer hold the call forever.
- Grep:
  ```
  readStringUntil|handleHeaderResponse|HTTP_MAX_LINE
  ```
- Flags/tools: host replay of captured heads (`tools/tests/test_au_http_headers.py` style).

### F2-18 TCP send path on the loop task: slow client, partial write, stall abort
- Home: §22.2 REST API Input Validation (extends) and §3.4
- Status: extends (§22.2/§22.3 ask about client limits and backpressure; they lack the loop-blocking, abort-with-complete-looking-reply and header-accumulation cases)
- Rows: 9 | Yield: high
- Evidence:
  - WEB-RX-01 (22): LoRa packets lost while a slow browser blocked the web server (16 of 44)
  - WEB-TX-01 (33, 74, 161, 402): stall abort at 10032 bytes gave HTTP 200 with a short body; each stall blocks the loop 2-2.5 s; cause unconfirmed
  - F10 (10): EAGAIN dropped the rest of a chunk but later chunks and the closing FEND were sent: a frame with a hole looks valid
  - NET-07 (375): `web_currentLine += c` unbounded while only `web_header` was capped; slowloris on the heap and 2 s per connection
  - 839e952b / WEB-BODY-DEADLINE (180, 337): slow-drip clients held body readers; fixed by absolute deadlines
- Draft:
  - **Synchronous web/TCP write on the loop task:** a slow browser or a lost segment keeps the lwIP send buffer full until the retransmit timer (1.5-3 s), and a blocking write loop starves LoRa RX and the watchdog (WEB-RX-01, WEB-WDT-01). The fork's fixes: a bounded send loop with a stall window that starts at the wait (3 s, 6 s after 8 KB), chunked responses, a send buffer, park received packets while serving, and absolute deadlines in every body and header reader. An abort must be visible: a stall cut that still ends in a complete-looking reply (HTTP 200, short body; a KISS frame with a hole and a closing FEND) is silent data corruption. *Check:* every read and write on a client socket has an absolute total deadline and a byte cap on every accumulator (header line, whole header, body), not only on some; on abort the connection is closed or the frame is suppressed whole including its terminator; a slow-client test (2.5 s delayed reply, one byte per 29 s, never-reading client) with the loop heartbeat and the LoRa RX counter as the assertion.
  - Treat a lost tail segment on a healthy client as a slow client, not a dead one; on a chip with per-write acknowledgement (W5100S) send header, data and CRLF in one write.
- Grep:
  ```
  client\.write\(|WiFiClient::write
  web_currentLine|readStringUntil
  ```
- Flags/tools: loop heartbeat + RX counter during a throttled `curl --limit-rate`; model of body-reader deadline arithmetic.

### F2-19 Connection-slot budget on small TCP chips and stale socket memory
- Home: §22.1 KISS TCP Client Slot Management (extends)
- Status: extends
- Rows: 6 | Yield: medium
- Evidence:
  - WEB-LOAD-01 / WEB-LOAD-CAUSE (28, 155, 263, 317, 350): four-socket W5100S refused 2 of 4 parallel asset requests; `mc.js` missing, no theme, no queue chart; since the gzip asset split
  - AppLink on RAK (360): one listener, never a second; AppLink and EXTUDP exclude each other
- Draft:
  - **Fixed socket budget not planned:** a four-socket Ethernet chip shared by listeners, gateway UDP, NTP and browser connections refuses part of a page's parallel requests; the page loads partly and the missing script silently disables features. A fix that moved assets into separate files (gzip split) created the defect without any test seeing it. The fork's mitigation is client-side retry (`onerror` re-insert 250 ms x attempt, max 8, plus a late catch-up). *Check:* write the socket budget per platform (listeners, UDP sockets, concurrent HTTP, outbound) and test the cold page load with the maximum number of parallel requests a browser opens; a critical asset needs a retry path or is inlined; two features that need the last socket exclude each other explicitly (and that is documented). Also check that closed sockets release memory: closed web sockets held heap for two minutes and blocked a heap-gated job (AU-23-CAUSE, see F2-22).
- Grep:
  ```
  MAX_SOCK_NUM|MAX_SOCK|EthernetServer
  ```
- Flags/tools: cold-load test with a browser on the smallest platform; count of requests per page.

### F2-20 Web endpoint contracts: status codes, state change over GET, missing read entry
- Home: §22.2 REST API Input Validation (extends) and §9.3
- Status: extends
- Rows: 6 | Yield: low
- Evidence:
  - WEB-D14 (138): mixed `\n` and CRLF terminators, status line with a trailing space, a 500 without reason text
  - up#58 (195): messages sent via GET parameters; refresh or Enter re-sends in a loop
  - v4.40a.11.27 (193): malformed API requests returned the start page instead of error codes
  - up#1296 / QA-WP15 (227, 385): `getparam` for one key has no read entry (422 or UNKNOWN) though `setparam` works
  - up#200 (209): stray `<tr><tr>` breaks a PHP parser
- Draft:
  - **Web API contract defects that clients depend on:** protocol-level sloppiness (CRLF vs LF, status line format), a malformed request answered with the start page instead of an error code, a state-changing action reachable by GET (browser refresh repeats it, and a cross-site `<img>` can trigger it), and a settings table where a set entry has no matching get entry (duplicated branch). *Check:* every route returns a defined 4xx on malformed input; every state-changing route is POST with a token; a table test iterates all set keys and asserts a get entry exists; HTML responses pass a parser, since external scrapers exist (up#200). Parser hardening can break clients that rely on today's lax answer (WEB-gui-coupling, notes only): grep the GUI scripts before tightening.
- Grep:
  ```
  HTTP/1\.1 %i|\\n\\r|send_http_header
  ```
- Flags/tools: table-driven route test; HTML validator in the gate.

### F2-21 Request guard design: Host/Origin/CORS, DNS rebinding, and guards that break clients
- Home: §9.2 Missing Authentication and Authorization (extends)
- Status: extends (§9.2 lists CSRF and sessions; no Host/Origin-guard design, no DNS rebinding)
- Rows: 3 | Yield: medium
- Evidence:
  - 6750701a (176): Host allowlist, `X-MC` and Origin guard 403'd scripts, curl and app clients on every state-changing endpoint
  - v4.40a.12.03 (194): the guard with host list was removed again after causing client breakage
  - au-ux#11 (235): `/austatus` would carry `Access-Control-Allow-Origin: *` (caught in concept review)
  - DNS rebinding: notes only (suites-4, "Web hardening lessons: GET with `--` commands via `<img>`, DNS rebinding")
- Draft:
  - **Guard against browser-origin attacks, and its cost:** a local web UI that trusts "it is on my LAN" is attackable by a page in the user's browser (cross-site GET/POST) and by DNS rebinding (an attacker's domain resolves to the node's private address, so Origin and Host match the attacker's name unless the server checks the Host header against its own names and addresses). The guard the fork built (Host allowlist, custom header, Origin check) broke every non-browser client and was removed again, leaving only the remote-management routes guarded (6750701a). Wildcard CORS on a status endpoint would defeat the same-origin policy for the whole LAN (au-ux#11). *Check:* list every state-changing and every secret-bearing route and name its guard; test with a foreign `Host`, a foreign `Origin`, a `GET` carrying a command, and a look-alike Unicode dash in the command; a guard design that excludes legitimate scripted clients needs an explicit supported client (token or header) rather than removal; no `Access-Control-Allow-Origin: *` on status routes.
- Grep:
  ```
  Access-Control-Allow-Origin
  MC_WEB_GUARD|X-MC|Origin
  ```
- Flags/tools: curl matrix against the running node; host test of the guard predicate with look-alike characters.

### F2-22 TLS client memory: two record buffers plus dictionary, gate measures the wrong quantity
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (extends §2.1 heap fragmentation for TLS)
- Rows: 15 | Yield: high
- Evidence:
  - AU-18 (326): the heap check ignored the second mbedTLS record buffer (16.7 KB x 2 must coexist)
  - AU-13 (331): the gate counted PSRAM (8BIT capability); mbedTLS took internal RAM; field failure tls -32512, bench tls -1
  - AU-D13 (335): TLS failed -9984/-10368 with heap down to 268 B when a phone was on BLE
  - AU-D18 (238): trimmed root set made the P-384 chain verify fail -9984 (allocation suspected)
  - AU-30 / AU-23-CAUSE / AU-24 / AU-25 (267, 311, 352, 319, 320, 418): web install, closed sockets holding memory two minutes, nomem after hours of uptime, image check needed 11,412 contiguous bytes
  - AU-21 (324): a 25.6 KB TFT sprite held from boot made the TLS handshake fail
  - OTA buffer (80): the buffer must hold both stock records (33,440 B); a test with the old constant 4429 stayed red until fixed
- Draft:
  - **TLS needs two simultaneous record buffers and a dictionary, from internal RAM, in contiguous blocks:** the classic ESP32 needs about 76 KB total free internal heap and a 17 KB block; with BLE up only about 57 KB exist; the inflate dictionary needs one 32 KB block; a job task stack can land in the biggest block. A gate that measured total free (or the 8BIT mask, which includes PSRAM), one buffer instead of two, or a block that was freed before use let jobs start and fail halfway (AU-13, AU-18, AU-D13, AU-21). Failures are then mis-reported ("No connection" for tls -9984). *Check:* the admission gate measures internal RAM (`MALLOC_CAP_INTERNAL`) for largest block and total, for the real consumer (two records + dictionary + task stack), and the memory is held between the probe and its use or taken early into a per-run buffer; the gate constant is derived from a measured TLS peak, not copied from an older bench; log three figures (free, minimum free, largest block); distinguish low-heap refusal from network failure in the reported reason; pin the buffer size function with a host test (`fwAuBufLenFor`); check static growth (a permanent sprite, a hold ring, an esp_ping task stack) with a per-region RAM gate. Measure on plain instrumented images; a measurement image of +7 KB produced false "nomem".
- Grep:
  ```
  MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT
  heapGateOk|getMaxAllocHeap
  MBEDTLS_SSL_(IN|OUT)_CONTENT_LEN
  ```
- Flags/tools: `resource_watch`-style per-region RAM gate in CI; idle-heap-after-boot gate; largest-free-block logging.

### F2-23 TLS certificate time validity and compiled-out security features
- Home: NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)
- Status: new (classic, thin evidence)
- Rows: 0 | Yield: medium
- Evidence: none in this row file; notes only: formal-libs "mbedtls#1: HAVE_TIME_DATE off makes certificate expiry a no-op", prs-2 "TLS date never verified (up#1346 1.7)", suites-2 "TLS date floor" guard header. General C/C++/embedded knowledge for the clock-not-set case.
- Draft:
  - **Certificate validation without a valid clock, or with the time check compiled out:** TLS verifies notBefore/notAfter against the system clock. A node whose clock is unset (1970, or last RTC value) either fails every handshake or, if the library was built without time support, accepts expired certificates silently. The fork added a date floor guard and treats the TLS time check as fail-closed. *Check:* read the built `sdkconfig`/mbedTLS config for the time-validation options and prove the check is active (a test with an expired certificate must fail); define behaviour when the clock is not yet set (defer the update check until NTP succeeded, with a bounded retry), and never "fix" a handshake failure by disabling verification; pin the trusted root set and its expiry dates, and test the chain with the trimmed root list on the smallest-heap board (a trimmed root set failed P-384 verification, AU-D18).
- Grep:
  ```
  MBEDTLS_HAVE_TIME_DATE|MBEDTLS_X509_
  setInsecure|setCACert|VERIFY_NONE
  ```
- Flags/tools: handshake test against an expired-certificate server; sdkconfig diff in CI.

---

### BLE

### F2-24 Nested size limits disagree: ATT MTU, a one-byte length, a JSON clamp, a characteristic length
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new (extends §19.1, §4.4 for BLE)
- Rows: 18 | Yield: high
- Evidence:
  - FWDATE-I-REG (347): FWDATE as string pushed the I register past the 244-char effective clamp (check compared against 298); cut mid-value, the app lost call, id and hardware id; 59 dropped registers in 9.5 h
  - BLE-N2 / up#425 (96, 215, 388): negotiated MTU only logged; clamps hard-coded for MTU 247 (a 185-byte MTU gives 182 payload and truncated frames); `uint16_t` length into a one-byte buffer element
  - nRF52 settings characteristic (11): fixed length 2001 bytes vs SoftDevice limit 510; the characteristic never existed; callbacks never ran
  - BLE-SN-01 / ce4407b3 (243, 166): SN worst case 252 JSON bytes vs 244 limit; fail-soft drops keys from the back
  - UP-01 (53): `serializeJson` bound was the JSON length, not `sizeof(bleBuffer)-1`; latent
  - up#388 / up#258 (212, 211): SN JSON over max string length; `--showI2C` response over MTU cut
- Draft:
  - **Several limits on one frame, none equal to the effective one:** an attribute length, the negotiated MTU minus 3, a one-byte frame length (wraps at 256), a JSON clamp (244), a library maximum on characteristic length (510 on the nRF52 SoftDevice) and a ring slot all apply to the same message, and the code checked a larger one (298) than the smallest that applied (244). The result is a frame cut mid-value, an unparsable JSON object and a silent loss (FWDATE-I-REG, up#388, up#258), or a characteristic that never exists because the stack rejected its length and the return value was ignored (nRF52 settings characteristic). *Check:* name the effective limit once (a constant), derive every check from it and from the negotiated MTU read after exchange (test with MTU 23 and 185, not 247); test worst-case documents (all optional fields at maximum, six group slots, long WiFi password, long timezone) against the budget; fail-soft code that drops optional keys silently needs a counter, and optional fields placed last are the ones lost first; check `begin()`/characteristic-add return values (see F2-26); a frame length field is wide enough for payload plus header (M7).
- Grep:
  ```
  BLE_JSON_PAYLOAD_MAX|MAX_MSG_LEN_PHONE
  setFixedLen|BLE_GATTS_FIX_ATTR_LEN_MAX
  getMTU|requestMtu|MTU
  ```
- Flags/tools: native worst-case budget test (`test_ble_json_frame` style) with a legacy-bound control case that must fail; `-Wformat-truncation`.

### F2-25 BLE command ring or FIFO too small for the burst; reads outpace drain
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new
- Rows: 9 | Yield: medium
- Evidence:
  - RING_BYTES_PHONECOM (120) and neo-125 (121): a 1-2 KB ring could not hold the 12 x 246 B config burst after connect and evicted the first unread frames incl. the I register; 3072 B with `static_assert`
  - up#1147 / PRM-04 (425): an MHeard flood overwrote config frames; shrinking the ring from 30 to 20 moved a latent overflow into normal operation
  - BLE-FLOOD (43, 98): one config frame per 300 ms; reads faster than about 3/s overran the 3 KB ring (33 of 70 replies lost)
  - (25): the web messages page read the BLE ring through the BLE consumer pointer and saw an empty ring while a client was attached
  - up#491 (216): ring filled with no client connected
- Draft:
  - **Ring sized by guess, not by the largest burst:** the connect-time config burst (12 frames of 246 B) is the sizing case, not steady state; a ring shrunk for RAM, a flood of unrelated frames (MHeard) or a phone that fires commands faster than the drain rate evicts unread frames, and the oldest are the important ones. A second consumer sharing the ring pointer drains the first's view (web page vs BLE). *Check:* compute the largest burst (all registers plus a history flood) against ring capacity with a `static_assert`; give every ring its own consumer pointer per consumer; do not produce into the ring when no client is attached; count evictions with an overflow marker; test with a command rate above the drain rate; a "shrink ring" change needs the write-time bound first and a bench proof.
- Grep:
  ```
  RING_BYTES_PHONECOM|MAX_RING|toPhoneWrite|toPhoneRead
  ```
- Flags/tools: `static_assert(sizeof burst <= ring)`; BLE stress client that writes faster than the drain.

### F2-26 BLE queue and notify drops without a counter or a retry
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new (extends §3.5 queue overflow for BLE)
- Rows: 11 | Yield: high
- Evidence:
  - BLE-QDROP-01 (7, 307, 409): `xQueueSend` result unchecked in producers, silent drop; found by a TLA+ model
  - BLE-N1 (95, 338, 387): frame popped before send and `notify()` result ignored; the stack cannot report an error (NimBLE) or returns 0 on full queue (Bluefruit)
  - up#1186 (187): nRF52 notify rejected by the stack lost the frame, field
  - NB-F10 (136): Bluefruit RX FIFO 256 B truncates a write that does not fit, no overflow callback set, log compiled out
  - 3139a4d6 (151): empty items queued
  - BLC-nrf (241): disconnect reason discarded on nRF52, no counters
- Draft:
  - **Send or enqueue whose result is ignored:** a producer in a BLE callback calls `xQueueSend` and drops on full; the drain pops the frame before the notify and treats a refused notify as sent; a stack-side FIFO truncates silently when a write does not fit. The fix pattern: peek, send, pop on success; retry up to a cap (5), then drop and count; a single `bleQueueOnSend` path that counts `dropped`, `nocopy`, `qdrop`, `qstale`, `ovfl`; set the FIFO overflow callback; log disconnect reasons. *Check:* grep every `xQueueSend`, `notify`, `write` in the BLE path and confirm the return is used and a named counter exists and is reported in a status line; test with a full queue and with a stack that returns 0; the counters are the evidence that closes the finding. Where a stack cannot report errors (NimBLE `notify()`), say so and count the surrounding conditions (mbuf allocation failures).
- Grep:
  ```
  xQueueSend\(|xQueueCreate\(
  \.notify\(|bleuart\.write|BLEUart
  ```
- Flags/tools: TLA+ model `bletask` with `NoSilentDrop` property; ESBMC on the pure queue core.

### F2-27 Stale generation: items and session flags survive a reconnect
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new (extends §15.1 and §21.1 for BLE sessions)
- Rows: 7 | Yield: high
- Evidence:
  - N-38 / BLC-01 / BLC-race (102, 231, 240, 30): per-session reset ran only on a loop-observed disconnect edge; a disconnect plus reconnect between two loop passes left `isPhoneReady==1` for the new central, skipping hello and PIN check
  - BLE-STALE-01 / f4d66451 (150, 308, 409): items queued during connection k were applied in connection k+1 (old hello set ready for the new central); a queue reset alone would not fix an item in flight
  - up#499 (217): CONFFIN not sent when stored text messages exist
- Draft:
  - **Session state tied to a polled edge instead of the connect event:** the reset ran in the loop when it saw "disconnected"; a fast reconnect has no edge, so the new central inherits "ready" and skips the hello and PIN check, and a queued hello from the previous central then completes it. *Check:* reset session state in the connect and disconnect callbacks, not by observing a flag in the loop; every queued item carries a session generation, checked before it is applied (an item in flight is not covered by clearing the queue); test: connect, disconnect and reconnect inside one loop pass, with an old hello queued. The connect sequence (config burst, final marker) must not depend on unrelated stored state (up#499).
- Grep:
  ```
  isPhoneReady|bleSessionReset|oldDeviceConnected
  ```
- Flags/tools: TLA+ `bletask` model (found BLE-STALE-01); host test `test_ble_session`.

### F2-28 Pairing and PIN: first-message-only checks, late disconnect, unauthenticated characteristics
- Home: §8.1 Hardcoded BLE PIN (extends) and §8.2 BLE Data Exposure
- Status: extends (§8.1 covers a hardcoded PIN; not checks done once, late, or in a callback that no longer runs the check)
- Rows: 3 | Yield: medium
- Evidence:
  - BLE-N4 (97): a wrong-PIN phone was dropped only on its next write; since CONC-14 the PIN check ran in the main loop, the disconnect check sat in the RX callback
  - NB-F6 / acc07d31 (135, 149): notify-only TX characteristic created with WRITE; a phone could write it (needless attack surface), removed
  - Notes only: review-dir-2 "BLE PIN checked only on Hello (NET-01); settings characteristic readable without auth (NET-02)"; F2-27 for the session-inheritance case
- Draft:
  - **Authentication state checked once, late or in the wrong context:** the PIN is checked on the first message only, so a session that skips the hello (stale ready flag, F2-27) is authenticated; a failed check disconnects on the next write instead of immediately because the check moved to another task; a characteristic that the app only subscribes to still carries a WRITE property; a settings characteristic is readable without a bond. *Check:* list every characteristic with its properties and the authentication needed per operation; a failed PIN disconnects at once from the same task that detects it; no property without a consumer (remove WRITE from notify-only); the "command dispatch" function checks authentication state on every command, not only on hello; with bonding off, state that explicitly and treat pairing findings accordingly.
- Grep:
  ```
  PROPERTY_WRITE|NIMBLE_PROPERTY::WRITE|CHR_PROPS_WRITE
  setSecurity|setPIN|passkey
  ```
- Flags/tools: BLE scanner (property listing), test client that writes before hello.

### F2-29 BLE stack stop/pause at runtime: library teardown races and leaks
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new (extends §12.1 and §20.4 for the NimBLE host)
- Rows: 11 | Yield: high
- Evidence:
  - AU-19 (73, 21, 139, 262, 325): host timer `callout_deinit` zeroes the callback while an esp_timer event is queued; panic with PC 0 in host task, 2 in about 35 pauses, every classic ESP32 check exposed; fixed by a build-time patch (412 cycles, 0 panics)
  - AU-20 (139, 423): one orphaned esp_timer per BLE pause (about 50 B); an earlier review judged a dead `#if` branch
  - AUUX-W4S3 / AU-19x (68, 71, 424): force deinit/reinit panics on the second cycle on ESP32-S3 (PC 0 in host task); restricted to classic ESP32
  - OI-TD30 (78): BLE must not be deinitialised at runtime on S3; off means stop advertising and drop connections
  - up#1349 1.3 (269): a failed `deinit()` led to a second service on restart
  - NB-03 rationale wrong (132): the stated pool was not the one the buffer came from
- Draft:
  - **Stop/start of the BLE host as a routine action:** pausing the stack to free heap for a TLS job exercises teardown paths the library authors rarely run: a timer callout memset to zero while an event is already queued, an esp_timer leaked per cycle, a host task deleted by the wrong task, a failed stop followed by a second service on restart. The fork answered with numbered build-time patches against the pinned library (anchored, idempotent, failing the build on unknown text), a try-lock on every NimBLE use from the loop during a pause, a pause only on the board class where the cycle is stable, and "off = stop advertising and drop connections" elsewhere. *Check:* find every runtime `deinit`/`init` of the BLE stack and the board classes it runs on; run N=400 forced cycles on each (heap drift per cycle, panics) before shipping; confirm a patch's rationale (which pool, which `#if` branch is compiled; check `nimconfig.h` against the `#if` chain); list the patches with a "remove when upstream fixes" condition; protect every NimBLE use during the pause window; make advertising restart explicit after resume.
- Grep:
  ```
  NimBLEDevice::deinit|esp32BlePause|AU_BLE_PAUSE
  ble_hs_timer_reset|callout_deinit|npl_freertos_callout
  ```
- Flags/tools: forced-cycle soak (`bleguardcycle`-style command), `tools/nimble_patch.py` tests (idempotent, stale-marker raises).

### F2-30 BLE library boundary: contracts, prepare-write limits, parameters tuned without measurement
- Home: §24.2 Library-Specific Issues (NimBLE row) | NEW SECTION "BLE Transport and Session Robustness"
- Status: extends (§24.2 only says "check 2.2.3 security fixes")
- Rows: 9 | Yield: medium
- Evidence:
  - NIMBLE-F1-F10 / NIMBLE-PREP-VARIANTS-01 (309, 90, 305): attribute values preallocated 300 B; prepare-write limits applied only to `[esp32]`, eight other envs lacked them
  - 512a82f7-F7 (148): ESBMC job on the prepare/execute-write queue proves a defect in the extracted model; limits via build flags, model parked
  - up#1349 1.3 (269): max 2 prepare writes for 5 s, 300-byte attributes
  - NB-F4 / NB-F9 (133, 134): a 5 s prepare timeout terminates the connection (comment said "held at most 5 s"); a second MTU request mid-session lowers the peer MTU
  - up#1171 (339): supervision timeout 1.8 s too short, 4 s now
  - NimBLE crypto flag (422): `-DCONFIG_BT_NIMBLE_CRYPTO_STACK_MBEDTLS=1` fails to link, prebuilt mbedtls lacks CMAC
- Draft:
  - **Library defaults and limits assumed, not read:** the BLE stack's prepare-write queue, attribute size, per-write behaviour (one write = one callback, `getValue()` pointer valid for the length) and timeouts are contracts the application code relies on. Build flags that set the limits lived in one environment section, so eight other board environments shipped without them; a "held at most 5 s" comment hid that the stack disconnects at the timeout. *Check:* write the contract table the app depends on (max write length, prepare-write count and time, MTU rule, callback context) and verify each against the pinned library source; verify the effective flags per environment from build metadata (`pio project config`), not from the base section; test a long write, interleaved prepare writes and a second MTU request from a hostile central; every parameter tuned for a field failure (supervision timeout) is logged with a diagnostic so it can be judged later.
- Grep:
  ```
  CONFIG_BT_NIMBLE_|MAX_PREPARE|NIMBLE_ATT
  ```
- Flags/tools: per-env flag matrix check; BMC on the extracted write-queue core (parked job noted in fork).

### F2-31 Heap and BLE: what a BLE pause really frees, and allocation churn that starves the mbuf pool
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new
- Rows: 6 | Yield: high
- Evidence:
  - AU webgui proposal (357): TLS needs free >= 76000 B and block >= 17000 B but only about 57 KB free with BLE up (80-85 KB paused); the pause refuses with a phone connected, so a node with the app connected around the clock never checks
  - AU-09/10 (181): classic ESP32 mbedTLS -9984 with BLE running (89 KB free, 59 KB largest block)
  - AUUX-15-20 / au-ux#15-16 (66, 236): advertising restarted from the host task; check and download pause/resume separately so the app reconnects between; 10-minute watchdog shorter than a 36-minute job
  - N-18 / SEC-02 side effect (36, 421): a `printf("%s", preformatted)` fix made `Print::printf` allocate on every log line above 64 B, starved the NimBLE mbuf pool (4 blocks) and stopped all BLE connects, no OOM message
- Draft:
  - **Freeing heap by pausing BLE: measure what it frees:** the saving is small blocks (7-12 KB in one theory that did not survive review, 80-85 KB in a concept number copied from an older bench vs 66-72 KB measured); with a phone connected the pause is refused, and the update job never runs for always-connected users. *Check:* measure free, minimum free and largest block with BLE up, paused and deinitialised on each board class before gating a job on a pause; define the behaviour when a phone is connected (refuse with a visible reason, wait, or use a single pause across the whole job); one pause spans check plus download; a pause watchdog longer than the job.
  - **Allocation churn starves a small fixed pool:** formatting a log line through an allocating `printf` (above 64 B) took the heap the BLE stack's 4-block mbuf pool needs, and BLE connections stopped with no log. A security fix to a format string had this as a side effect. *Check:* on hot paths (per log line, per packet) format on the stack and `write(buf, len)`; after any logging-path change run a BLE connect test; look for fixed pools (mbuf, msys) and their sizes.
- Grep:
  ```
  Serial\.printf\(|Print::printf
  MSYS1_BLOCK_COUNT|heapGateOk
  ```
- Flags/tools: BLE connect regression test after every logging change; heap logging with three figures.

### F2-32 Local state change not pushed to the app; state exported for features the board lacks
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new
- Rows: 7 | Yield: medium
- Evidence:
  - up#138 / up#252 / up#501 (206): hardware button toggles display, app not notified; same defect reported three times
  - ce4407b3 (166, 167): console setters changed settings without pushing them to the phone; INA226 keys sent on boards without the sensor, app showed a card
  - LED-03 / CHG-04 (103, 175, 296): `--charge led` toggle rows used TG_DIRTY_NONE, so the SN was not resent; every other toggle was exported except this one
  - up#196 (208): USERPIN reported 0 while `--info` shows the real pin; JSON not filled from the real setting
- Draft:
  - **Two sources of truth, one export path:** a setting changed by a button, console, web page or boot code must be re-exported to the app by the same path as a phone-originated change; one toggle table row marked "not dirty" is enough to leave the app stale. The reverse also occurs: keys exported for hardware the board does not have. *Check:* enumerate every writer of each exported setting (button handlers, console setters, web, boot) and confirm a dirty mark per writer; a table test asserts every toggle row either exports or is listed as private; export keys are gated by the same feature macro as the command; after export the app's value equals the stored value (read-back).
- Grep:
  ```
  TG_DIRTY_NONE|TG_DIRTY_NODE|sendNodeSetting
  ```
- Flags/tools: table-driven test over the toggle table; producer/export lint.

### F2-33 Callback context differs per platform; blocking work in BLE callbacks
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new (extends §3.1/§5.1 and M3)
- Rows: 4 | Yield: medium
- Evidence:
  - F2-12b / NET-13 (108, 377): `delay(1000)` inside the nRF52 settings-write callback blocks the shared Bluefruit callback task, delaying disconnect and others; unprotected writers trigger flash write/reboot
  - NB-F5 (132): ACL-full retry loop in a controller callback unbounded
  - NB-ctx (137): safe only because all RX runs in the single host task
- Draft:
  - **Callback runs in a different task or context per stack:** on ESP32/NimBLE all writes arrive in one host task and a static buffer is safe; on nRF52/Bluefruit callbacks share one callback task, so a `delay()` or a flash write in one callback stalls every other callback including disconnect, and a retry loop in a controller callback has no bound. *Check:* for each BLE callback record the task and the maximum duration; no `delay`, flash write or `commandAction` in it (enqueue and let the loop task execute); any "safe because single task" static must be recorded as a contract and re-checked when the stack or board class changes.
- Grep:
  ```
  settings_rx_callback|rx_callback|onWrite
  ```
- Flags/tools: INSTRUMENT assert on task identity (proposed in the fork).

### F2-34 Peer caches advertised identity
- Home: NEW SECTION "BLE Transport and Session Robustness" (place after §8)
- Status: new
- Rows: 5 | Yield: low
- Evidence:
  - BLE-IOS-HELTEC-01 / BLE-IOS-NAME-01 / 348e90d1 (91, 147, 306, 386, 271): iOS caches the GAP name of an earlier connection and uses it when manufacturer data 0x434D is absent; short advert lacked the callsign; fix is manufacturer data in the scan response
- Draft:
  - **Mobile OS caches the GAP name:** after a rename the phone shows the old identity. Put the identity the app needs into advertised data (manufacturer data in the scan response), keep the 31-byte limit checked by a test on the buffer sizes, and test with a phone that connected before the rename. *Check:* what identity does the app display, from which field, and what happens after the node changes it?
- Flags/tools: source-pin or native test of scan-response size.

### F2-35 Frozen wire contracts with external readers
- Home: §14.4 MeshCom Protocol Safety (extends)
- Status: extends
- Rows: 6 | Yield: medium
- Evidence:
  - neo-22 (122): raw bytes of the settings struct sent to the app with no version field; any offset change would scatter user config; now a frozen v1 struct with `static_assert` on size and 131 offsets
  - F-09 / K-17 / K-19 / K-20 (275, 277, 278, 279): BLE frames, JSON and UUIDs are a contract with the app; new keys at the end; 244-byte budget; PLT stays numeric
  - F-10 / K-21 (276, 280): UDP schemas for the server and EXTUDP have external readers; new keys at the end; the consumer is named
- Draft:
  - **Wire format with readers outside the repository:** a struct sent as raw bytes, a JSON key set, characteristic UUIDs and UDP schemas are read by the phone app, the server and tools that are not built from this tree. *Check:* a change to any of them names every reader and runs the comparison tool; new keys go at the end; frozen structs carry `static_assert` on size and member offsets and a member-wise conversion; a removal needs a check of every app version; "never adapt the offset assertions".
- Grep:
  ```
  static_assert\( *sizeof|offsetof
  ```
- Flags/tools: golden frame tests with hand-written literal bytes; `compare_udp.py`-style differential tools.

---

### OTA, partitions, boot

### F2-36 Erase before validate; single app slot; overwrite of the running firmware
- Home: §10.2 OTA Rollback Protection / §22.4 OTA Firmware Update Validation (extends)
- Status: extends (§22.4 asks "does SafeBoot handle partial writes?"; this is the concrete answer set)
- Rows: 6 | Yield: high
- Evidence:
  - up#1162 / SB-05 (252, 416): one app slot (`ota_0`); an aborted upload destroys the running firmware; old recovery fell back to the app after 180 s, set-boot-partition failed 8194, loop every 180 s
  - AU-R-01 (378): recovery erased the head of `ota_0` before inflating; the inflated length came from an unprotected asset; mismatch left no app and no fallback
  - safeboot-single-slot (439): a half-written image cannot be booted; second slot does not fit 4 MB
  - b7e99ffc (164): inflated length not verified before handover, no battery floor on apply, `max_growth()` crashed on a 0-byte file
  - 6b1d886e (182): the IDF aborts writes into the running partition; CRC before any erase; overflow-safe bounds (`ilen <= off`)
- Draft:
  - **Destructive step before the new image is proven:** with one app slot, every upload overwrites the only copy; an abort, a power loss or a wrong length leaves a node with no app. Staged update: write the compressed image to a staging area first, verify (CRC, inflate dry-run to the expected length, board marker) while the old app still exists, then erase and inflate; a failure before the erase must keep the old app; after the erase the state machine must stay in the recovery mode (no fallback to an invalid app) and report it. Include a battery floor and an overflow-safe size check, and reject a zero-length image. *Check:* trace the update from first byte to boot and list the first destructive write; everything that can fail must be checked before it; for each failure after it, state what the node does (stays in recovery, retries, loops); test truncated upload at 50 %, zero-length file, wrong length metadata, and power cut at every phase (the 16 MB board with a second slot masks the defect: prove it on the single-slot board).
- Grep:
  ```
  Update\.begin|esp_ota_begin|esp_partition_erase_range
  esp_image_verify|esp_ota_set_boot_partition
  ```
- Flags/tools: kill-at-50 % bench test; power-cut fault injection; host model of the staging layout (`au_stage_check.py`).

### F2-37 Update completion not fail-closed: truncated or non-app image activated
- Home: §22.4 OTA Firmware Update Validation (extends) and §10.1
- Status: extends (§22.4 lists magic, chip id and segment count; not the ordering and the completion-handler cases)
- Rows: 17 | Yield: high
- Evidence:
  - TM-49 (52, 58, 111, 343, 435): a connection broken before the last frame reached the completion handler with the error flag false (`Update.hasError()` is only true on active failure); the boot partition was switched to a half-written image
  - SB-06-DESC / SB-06-CAUSE (157, 351, 364, 437, 316): `Update.end()` had already moved the boot pointer when the identity check ran, so a valid-looking non-app image (release bootloader.bin) was activated
  - SB-06 / up#1309 / up#1349 1.5 (158, 190, 270): only `esp_image_verify`; images for another chip accepted
  - SB-06 decision (77, 365, 443): chip id + segment count + app-desc magic; no project-name check (every Arduino build carries a generic name), no SHA-256 by design
  - safeboot-autoupdate-md5 (441): a short write is `write_failed`; the inflate state must be freed on every abort path
- Draft:
  - **Success flags set on the absence of an error instead of on proof of completeness:** the update library reports an error only for an active failure, so a truncated upload that never ran `Update.end()` looks successful, and the library's own end call can already switch the boot pointer before the application-level identity check. The fork's rule: an `image_valid` flag false from the start of the session, set only after `Update.end(true)` plus the hash check plus `isFinished()`; the identity check (header magic, chip id, segment count, app descriptor magic) runs before the boot pointer is trusted; on refusal restore the pointer to recovery, erase the first sector of the app slot and clear `app_valid`. *Check:* in every completion handler find what sets "ok"; it must be a positive condition (all bytes, hash, finished), not `!hasError`; verify the order of "activate" and "validate" in the library calls; test a truncated upload, an image for a different chip, and a structurally valid non-app image; an old recovery image in the field has none of these checks, so state which versions are protected (F2-43). Without SHA-256 or signatures the chain is integrity only, not authenticity (§10.1).
- Grep:
  ```
  Update\.end\(|hasError\(\)|isFinished\(\)
  _ota_image_valid|checkAppImageValid|esp_image_verify
  ```
- Flags/tools: bench arm "kill upload at 50 %, expect HTTP 400" on a single-slot board; host test of the image-head checker.

### F2-38 No rollback or boot counter for a valid-but-crashing image
- Home: §10.2 OTA Rollback Protection (extends)
- Status: extends (§10.2: "fallback to SafeBoot on boot failure"; not "valid image that crashes")
- Rows: 3 | Yield: high
- Evidence:
  - F7-M4 / F8-3a (368, 369): `esp_ota_mark_app_valid_cancel_rollback` not found in the source, rollback possibly not armed; no test for corrupt image, power loss or brownout
  - AU-R-08 (380): the bootloader falls back only on an invalid image; no crash/boot counter; after 3 failed applies recovery is permanent
  - NIGHTLY-01 (245): a crash before `setup()` (static constructor) is not counted by the boot-counter guard; a user `--reboot` within 5 minutes counts as a failed boot; no TX gate before handover
- Draft:
  - **Image passes validation and then crashes:** the bootloader validates structure, not behaviour. Without a rollback flag (pending-verify, mark-valid after N seconds of healthy run) or a boot counter that survives a reset, a new release that crashes at start loops forever or leaves the node in recovery for good. *Check:* is bootloader rollback enabled in the build and is mark-valid called after a defined health condition; is there a persistent boot counter that counts crashes before `setup()` and does not count a user reboot; what happens after N failed applies (retry, stay, revert); a fleet-wide release must be tested on a node with the new image forced to crash. Gate the handover on an idle radio (no queued frames) so a restart does not lose messages.
- Grep:
  ```
  esp_ota_mark_app_valid_cancel_rollback|CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
  esp_ota_get_state_partition|ESP_OTA_IMG_PENDING_VERIFY
  ```
- Flags/tools: crash-injection image in the bench; sdkconfig inspection.

### F2-39 Recovery-mode state machine: aborted upload strands the node, stale session, no exit
- Home: §22.4 OTA Firmware Update Validation (extends §22.4 "Per-request state reset" and H5)
- Status: extends (H5/§22.4 give the per-request flag case; the recovery-mode state machine, no-exit and timing cases are new)
- Rows: 12 | Yield: high
- Evidence:
  - TM-46 / TM-46a (50, 112, 126): an aborted upload left session state so every retry got HTTP 400; the 180-s fallback timer never fired; node stranded until power cycle; cross-task unsigned underflow aborted healthy uploads
  - F8-3b (370): `updateInProgress` set and never cleared on failure, disabling the auto-return
  - up#156 (207): no way to leave the recovery mode without web access
  - SB-06 / AU-07 (399, 400): `app_valid` stays false after a good upload, "image incomplete" beside "Update installed"; offline apply must not hit the stall abort
  - TM-49 arm (410), TM-46 (426, 440): a fake that prints "end;result;success" after an abort must fail; signed deltas, injected clock
  - up#1138 / TM-46 (224, 38): OTA aborts at 26-30 % on a weak link without ping loss; the recovery's own WiFi code at fault
- Draft:
  - **Recovery mode as an under-specified state machine:** a failed or killed upload must leave the machine able to accept a retry; every state needs an exit (timer, cancel, power); timers must not read unsigned deltas across tasks (`millis()` wrap or a clock written by another task underflows and aborts healthy uploads); fallback timers must be suspended exactly when the app is invalid. The fork's design: central `abortActiveUpdate(reason)` from the disconnect hook, session generation counter, 30 s no-data watchdog, signed deltas with an injected clock for host tests, `app_valid` reported by the state endpoint. *Check:* draw the states (idle, receiving, verifying, applying, failed-invalid, failed-valid) and for each check entry, exit and timer behaviour; test: kill at 10 %, 50 %, 99 %, retry immediately, retry after 200 s; weak WiFi at the edge of range; a fake peer that reports success after an abort; make the pure state machine a host-testable header with wrap tests (see §17.5).
- Grep:
  ```
  abortActiveUpdate|updateInProgress|app_valid|fallback_in_ms
  ```
- Flags/tools: host state-machine suite (`test_safeboot_state`); bench scripts `ota_abort.py` with no-reboot-loop assertions.

### F2-40 Wrong image for the board: no board marker check, shared identifiers
- Home: §22.4 OTA Firmware Update Validation (extends "Chip ID validation")
- Status: extends (chip id is covered; board identity within one chip family is not)
- Rows: 6 | Yield: high
- Evidence:
  - AU-R-04 (379): the board marker is displayed but never compared with the installed board or the staged record; the image check catches only the chip family, so a wrong-board image can boot-loop
  - WF-05 (32, 107, 329): shared hardware ids, recovery, ROM download mode and hung apps could not name their image; marker at image offset 0x120 and a flasher that refuses an image without a matching marker
  - d4a9161f (159): the flasher wrote a shared bootloader with an 8 MB header to a 4 MB board: boot loop with a dark display
  - T-Beam labels (414): two board revisions shared one definition and labels caused a misflash (init failed code -2)
- Draft:
  - **Board identity is not the chip id:** images for different boards of one chip family are structurally identical, and shared boards, bootloader flash-size headers and revision labels let the wrong image be written and accepted. *Check:* the image carries a board marker, and flasher, recovery apply and auto update compare it with the target before the first erase; the flasher refuses a bootloader whose header flash size differs from the board; release publication cross-checks marker, env, tag and `.bin`/`.autoupdate` pair; a board identity that can be read when the app is not running (recovery, ROM mode) exists.
- Grep:
  ```
  MCBOARD1|mc_board_id_t|flash size
  ```
- Flags/tools: `verify_release_assets`-style cross-checks; `esptool image_info` header-size check in publish.

### F2-41 Bootloader flash mode (DIO vs QIO): recovery reads the settings wrong and writes empty ones
- Home: §10.2 OTA Rollback Protection / §16.2 NVS/Flash Persistence Safety (extends)
- Status: new (extends §16.2 for the boot chain)
- Rows: 7 | Yield: high
- Evidence:
  - AU-16 (20, 26, 69, 294, 300, 330, 417): one board definition had `flash_mode dio`, so it shipped a DIO bootloader while 16 other S3 boards ship QIO; the IDF 5 recovery image read NVS and `ota_0` back wrong, opened its AP and wrote a fresh settings page: node lost its settings (callsign reset to the placeholder), could not fall back to the app, checksum failed though the upload was intact
- Draft:
  - **A recovery image booting on empty settings after a bootloader change:** a wrong flash mode (or any bootloader/IDF-version change) makes the stage after the bootloader misread flash. The failure is not "boot fails" but "boots into recovery on defaults" and the recovery code then writes its own empty settings page, destroying the user's data. Wrong theories (MTU, WiFi, Chrome) consumed rounds because the symptom was an MD5 mismatch. *Check:* compare the board JSON `flash_mode`, `flash_freq` and bootloader header across all boards of the family; add a runtime guard that reads the flash-mode bits (SPI controller register) and refuses the handover or the update on a mismatch; recovery code must never write a settings partition unless it has verified a read of the existing one; test the update chain on every distinct bootloader variant; field nodes with the old bootloader need a documented web-flasher reflash. Related: settings-wipe-on-update class (build id used as layout version erased settings on every dated release, notes only: FLASH-VER-RESET, §20.1).
- Grep:
  ```
  flash_mode|board_build\.flash_mode|bootloader_dio|bootloader_qio
  ```
- Flags/tools: build-time check of bootloader header flash mode per environment; `esptool image_info`.

### F2-42 Partition table, offsets and coredump partition
- Home: §10.2 OTA Rollback Protection ("Partition table integrity") (extends)
- Status: extends
- Rows: 9 | Yield: medium
- Evidence:
  - up#486 / #155 (214, 18): no coredump partition: boot prints garbage and a BREAK that disconnects web serial terminals; "core dump config corrupted" at crash
  - N-25-A7 (5): coredump partition only 4 KB so the dump fails with ESP_ERR_NO_MEM; an app-only OTA does not rewrite the partition table, so fielded nodes keep the old table
  - WF-04 / WF-01/02/04 (93, 106, 328): a board shipped the default 16 MB table while the manifest wrote the recovery image into app0, so the app never ran and SPIFFS moved; fix: a cross-check that fails the publish on mismatch
  - up#1238 1.3 (261): an old table had no recovery space; the flasher overwrote the app
  - fork layout (79, 287): fork app at 0xC0000 vs upstream 0x10000: a single image written at the wrong offset boot-loops or overwrites the running app
  - F8-3c (371): upload command and partition entries commented out for two boards: no recovery, `--ota-update` silently does nothing
- Draft:
  - **Partition table assumptions drift from images, tools and the fielded flash:** the table is written only by a full flash, so an app-only OTA cannot fix a bad table on nodes already in the field (coredump 4 KB, no recovery space); manifests, flashers and the build can each carry their own offsets. *Check:* derive flasher and manifest offsets from the environment's partition CSV, and fail the publish step on mismatch (`check_partition_layout()`); every env has a coredump partition sized for the dump (size per target, check `esp_core_dump` return codes) or an explicit decision; every board that offers an OTA command has the recovery partition and upload command (a typo in a commented-out line disabled it); a layout change needs a migration statement for fielded nodes (full flash required) and for downgrade; never write an image at an offset another layout owns.
- Grep:
  ```
  coredump|core_dump
  partitions-.*safeboot\.csv|board_build\.partitions
  upload_command|upload_protocol
  ```
- Flags/tools: `pages_flasher.py`-style layout cross-check in CI; `gen_esp32part` parse of every CSV.

### F2-43 Recovery image never updated by app OTA; capability gate and version skew
- Home: §10.2 OTA Rollback Protection (extends)
- Status: extends
- Rows: 13 | Yield: high
- Evidence:
  - AU-11 (178 in F2-46): an old recovery ignored the staged record and fell back: a reboot loop every night in auto mode
  - AU-12 (179, 336): auto mode could run with a recovery too old (a web-flasher reflash never runs recovery setup); capability marker `MCSB;ver;NNN` scanned at boot, auto refused below the minimum
  - OTA-SAFEBOOT-01 / up#1300 (34, 229, 244, 266, 313): manual OTA is not gated by recovery version while the auto path is; an old recovery does not check the boot-partition result so a node without valid app loops; OTA can never replace the recovery
  - AU-15 (27): the production gateway had a recovery `none (old)`; apply returned to the old app
  - Release notes (293, 366, 438, 442): app OTA/auto update never replaces the recovery partition; a node ran a 2025 recovery until tested; raise `SAFEBOOT_VERSION` and the minimum together
  - AU-12 (401): capability scanner must agree whole, split at every offset and byte by byte; shipped recovery binaries must be AU-capable
- Draft:
  - **Two update domains with different cadence:** the app updates over the air, the recovery image only by USB or the web flasher, so the field holds recovery images of every age. Any behaviour the app relies on in the recovery (staged-record handling, identity checks, error reporting) needs a version capability the app reads before it hands over, an explicit minimum, and a rule to raise the version and the minimum in the same change. Manual OTA paths are easy to leave ungated while the auto path is gated. Fixes to the recovery reach only reflashed nodes, so a fix is not "done" until its rollout path is. *Check:* list every recovery behaviour the app depends on and the version that introduced it; every route into recovery (auto, manual command, web button, update command) checks the version; the recovery image carries its version in a readable marker (the app descriptor of the recovery is blank); a test scans the shipped recovery binaries for the capability marker; the release notes tell users to reflash the recovery.
- Grep:
  ```
  SAFEBOOT_VERSION|AU_SAFEBOOT_MIN|MCSB;ver
  auRebootToSafeboot|fwNetSafebootVersion
  ```
- Flags/tools: native scanner test (`test_safeboot_ver`); repo-file pin on the shipped `.bin`.

### F2-44 Update version logic and release pipeline: tag form, reinstall guard, channel, publish before verify
- Home: §10.3 OTA Trigger Protection | NEW SECTION "Update and Boot Chain Robustness"
- Status: new
- Rows: 8 | Yield: high
- Evidence:
  - TAG parser (412): `fwParseTag()` accepts only `v4.40a` and `v4.40a.MM.DD`; a same-day `.2` tag is rejected, so Auto Update on every deployed node would never offer it
  - AU-27 / up#1299 (154, 228, 265, 315): a "last installed tag" lock blocked a newer release after a manual downgrade; the node said "current" forever; the guard was meant for undated images only
  - AU-D16 (239): an image without a build tag reports an undated version and every dated release looks newer: reinstall loop
  - MC_AU_DEV_CHANNEL (413): without the build flag the image resets the stored dev channel to prod at boot, silently
  - AU-CI (233): the fork CI build job has `if: false`: a tag never builds or uploads (intentional guard, documented)
  - Notes only: review-dir-2 "CI publishes before assets are verified (AU-R-05), unpinned CI inputs (AU-R-07), version tag without year (AU-R-10)", release notes "stale committed recovery binary", "public page naming an old release"
- Draft:
  - **Update decision logic that a deployed parser or a lock can defeat:** the parser on deployed nodes cannot be changed by the next release, so a tag form it rejects (same-day suffix) is invisible fleet-wide; a "do not reinstall" lock that is not conditional on a trustworthy version blocks upgrades after a downgrade; an undated image compares as older than everything; a channel flag compiled out resets the setting. *Check:* test the comparator with every tag shape ever released and with downgrade, equal tag, undated image, dev channel; any tag form must be accepted by the oldest deployed parser (date the re-cut to the next day rather than extend the parser); the release pipeline verifies assets (marker, env, tag, `.bin`/`.autoupdate` pair, count) before publishing, uses pinned inputs, never leaves a stale recovery binary in the repository, and a re-run cannot reset a published release to draft.
- Grep:
  ```
  fwParseTag|fwShouldInstall|MC_BUILD_TAG|MC_AU_DEV_CHANNEL
  ```
- Flags/tools: native comparator suite (`test_fw_update`); `verify_release_assets.py`; fence tests that pin `AU_AUTO_INSTALL`.

### F2-45 Watchdog starvation during flash erase and long update steps
- Home: §3.4 Watchdog Timer Starvation (extends) and §22.4 ("Watchdog during OTA")
- Status: extends (§22.4 mentions a WDT reset between chunks; not erase-block time on CPU0)
- Rows: 2 | Yield: medium
- Evidence:
  - AU-29 (310, 6): watchdog restart while erasing the staging area (about 4 in 11 runs); 64 KB block erases hold CPU0 about 280 ms; the SPI flash yield option cannot split a block; one-tick gaps do not let IDLE0 run
  - Notes only: review-dir-2 (bisect mis-attribution of a stochastic crash), campaigns-2 (yield with a bounded wait for the idle hook)
- Draft:
  - **Long uninterruptible flash operation starves the idle task:** an erase of 64 KB blocks occupies the core for hundreds of milliseconds and the idle watchdog on that core fires unpredictably. *Check:* every erase, flash write and inflate loop in an update path yields in a way the idle hook can run (bounded wait, not `vTaskDelay(1)`), uses smaller erase units where possible, and is run N times on the weakest board (a stochastic failure needs a tally over many runs per image, not a single bisect).
- Grep:
  ```
  esp_partition_erase_range|spi_flash_erase|SPI_FLASH_YIELD
  ```
- Flags/tools: repeated-run soak (at least 20 updates per image).

### F2-46 Stale staged-update record survives a manual flash or downgrade
- Home: §22.4 OTA Firmware Update Validation ("Failure cannot poison the next request") (extends)
- Status: extends
- Rows: 5 | Yield: medium
- Evidence:
  - AU-R-11 / QA-AU-11 (381, 162): the stage record survived a web upload; a later recovery entry silently applied the old stage over the newer manual firmware; fix: drop the stage on upload start while keeping the reinstall guard
  - webflash behaviour (81, 82): a node with a staged image installs it on entering recovery, so the first manual flash fails with a broken pipe and the second flashes; procedure: expect two passes or clear the stage first
  - AU-11 (178): old recovery ignored the handover marker: nightly reboot loop; new recovery clears it and the app detects a stale hand marker
- Draft:
  - **Persistent update intent outlives its relevance:** a staged record or handover marker in NVS is applied whenever the recovery next starts, regardless of what the operator did in between. *Check:* every manual flash path (web upload, flasher, USB) clears or invalidates the staged record at its start; the stage carries the version/tag it was for and is dropped if the running image is newer; an old recovery that ignores the marker must not loop (the app sets a "no capability" state); the operator procedure documents the interplay.
- Grep:
  ```
  fwStageDrop|fwstage|hand marker
  ```
- Flags/tools: bench sequence: stage, manual upload, reboot into recovery; assert the manual image runs.

### F2-47 Flashing procedure traps: wrong offset, wrong host, false success, cached response
- Home: NEW SECTION "Update and Boot Chain Robustness" (place after §10)
- Status: new
- Rows: 5 | Yield: low
- Evidence:
  - (79): flashing the app at 0x10000 boot-loops the node; the fork layout has recovery at 0x10000, app at 0xC0000
  - (411): a package upload printed SUCCESS after the tool said "Failed to upgrade target"; check for "Device programmed."
  - (420): the script's default host was the production gateway; omitting the host would have targeted it
  - (434): an HTTP-only poll can mistake a cached response for a genuine reboot; re-flashing identical bytes makes before/after version equal
  - (419): after `--ota-update` every reset lands in recovery until the 180 s fallback; a strap-entered ROM mode on S3 is sticky
- Draft:
  - **The update tooling reports success it did not measure:** exit codes and SUCCESS lines, a version equality check on identical bytes, an HTTP poll answering from cache. *Check:* the bench OTA test requires serial evidence (OTA finished, boot-ready and got-IP markers), an MD5 check by the library, an unchanged settings snapshot and at most 2 reset reasons; the script has no default target host; positive existence is checked on the artifact, not the exit code; the procedure states layout-specific offsets.
- Grep: none tested.
- Flags/tools: bench harness with reboot witnesses (`docs/bench-ota-regression.md` style).

### F2-48 Update failure reported as success or collapsed into one reason
- Home: §25.1 Error Handling Completeness (extends) | §22.4
- Status: extends
- Rows: 10 | Yield: medium
- Evidence:
  - SB-REASON (232, 292): every `Update.end()` failure was reported to the browser as an MD5 mismatch; real text only on serial; field reports could not separate transfer from image problems
  - AUUX-1 (64): the apply handler reboots before the HTTP header is sent, so it cannot answer
  - AUUX-3 / au-ux#3 (65, 234): recovery apply failure keeps the node in recovery 180 s; status endpoint redirected to HTML while the state endpoint is JSON
  - AUUX-F3 (67, 70, 297): the page claimed "returns in 0 s" while recovery stays (`app_valid` false); the F flow hung at 95 % on firmware without the status endpoint; a button was clickable for an old recovery
  - WF-03 (105): silent native board undiagnosable: received bytes hidden, no hint, no reset button
  - AU-26 (318): the card did not install the displayed tag
- Draft:
  - **Update outcome not truthfully reported:** a handler that reboots before answering, a UI that promises a return time the state machine does not guarantee, a status route that returns HTML, and a library error mapped to one reason all hide the real failure; the operator sees "done" or a wrong cause, and field RCA rounds are wasted. *Check:* each library error code maps to a distinct reason string visible to the client (not only on serial); the page reads the machine-readable state (JSON with `app_valid`, fallback timing) and shows "stays in recovery" when that is true; every failure path of the happy-path-designed flow is exercised on firmware that lacks the endpoint; a displayed target equals the installed target.
- Grep:
  ```
  md5_mismatch|Update\.getError|write_failed|incomplete_upload
  ```
- Flags/tools: contract test of the state endpoint across all failure states.

### F2-49 Update trigger paths: gate coverage
- Home: §10.3 OTA Trigger Protection (extends)
- Status: extends
- Rows: 3 | Yield: medium
- Evidence:
  - au-ux proposal (358): the apply route answers OKAY unconditionally and installs with no heap or phone gate; the web guard defaults to off so `/callfunction` and `/setparam` are open; the release tag is stored unvalidated
  - F8-3a (369): the recovery serves plain-HTTP OTA with authentication cleared and a client-supplied MD5 only
  - AU-D14 (406): the automatic install path must stay compiled out (`#error` fence), pinned by a test
- Draft:
  - **Each path to "install" needs the same gate:** auto, manual command, web button, update command and the recovery page are separate entry points; one without the heap, phone, version or authentication check defeats the others. *Check:* enumerate every entry point to the apply function and tabulate the gates it passes; features that must never be enabled by a build flag are fenced with `#error` and a test pinning the fence; validate stored release tags; with an unauthenticated recovery page, document the threat model (anyone on the AP or LAN can flash).
- Grep:
  ```
  updapply|auRebootToSafeboot|AU_AUTO_INSTALL|clearAuth
  ```
- Flags/tools: entry-point table test.

### F2-50 Recovery partition and staging slot headroom with no growth gate
- Home: §10.2 OTA Rollback Protection (extends)
- Status: new
- Rows: 6 | Yield: medium
- Evidence:
  - AU-R-12 / QA-SIZE-AU01 (382, 384, 405): the recovery partition has 1 % headroom; the real limit is app plus compressed update image in the app slot (each app byte costs about 1.63 slot bytes), so the update refuses with FW_REF_OVERLAP; no CI gate; a Python port of the layout arithmetic pinned against the C rules
  - QA-SIZE-M01 / D5-01 (163, 127): the recovery page uncompressed left 7,485 B headroom (a shell pipeline masked gzip failures); a non-const array was copied to RAM at boot (24,320 B)
  - (415): the recovery binary fills 99.3 % of its partition (5,232 B left)
- Draft:
  - **Growth of the app silently makes the update impossible:** the update fits only while the app, its compressed copy and the recovery stay inside fixed slots; nothing fails until a release is too large and the update is refused in the field (needs USB). *Check:* a CI step computes the staging layout per environment from the built images (reference image of size 0, larger than the slot, overlapping the running image) and fails below a headroom floor; the recovery image size is gated per target; build scripts chain steps with `&&` so a failed compress cannot be masked; large constant tables are `const` so they stay in flash.
- Grep:
  ```
  fwStageLayout|FW_REF_OVERLAP
  ```
- Flags/tools: `tools/au_stage_check.py`-style CI gate; map-file size gate.

---

## Top patterns

**1. Liveness that stops at the link layer (F2-03).** A T-Deck Plus stayed associated with a dead IP path for 47 minutes because the WiFi watchdog acted only when the station dropped (TD-21); a heartbeat watchdog armed only after its first event (BL-07), and a stray datagram on the unfiltered gateway port kept the timer young for 130 s of real silence (UDP-03). *Check:* for each online/alive/uploaded flag, name what sets it and what clears it; probe the next hop (gateway ICMP, re-read each round), arm watchdogs at boot, refresh them only on the peer's frame types, and test with junk traffic and a mute peer. → new Network section.

**2. A recovery action that throws away the state it needs (F2-06).** Every Ethernet recovery path called `Ethernet.begin()`, zeroing the address and sending DISCOVER while the router still held the lease; the chip dropped the unicast OFFER and a gateway was offline 12.5 hours (ETH-04). A hardware reset left a "socket open" latch and a library send loop with no timeout hung the loop for 52 hours (ETH-06). *Check:* for each recovery path state what it destroys and whether that state was still valid; static nodes never enter DHCP; drop all socket latches before any chip reset; bound every library wait. → new Network section.

**3. Untrusted input that reaches a reset function (F2-08).** One zero-padded or malformed datagram on the gateway port ran the generic reset (`WiFi.disconnect` plus radio off): 9 s offline, sometimes a reboot, reachable by any LAN host (H6-01). An empty write read as a failed write tore the socket down the same way (EXT-01). *Check:* trace every call to a teardown, reset or reboot function back to its inputs; a bad frame is dropped and counted; teardown only on verified link failure; send each malformed shape in a test and assert the link stays up. → new Network section.

**4. A hardening limit whose premise was never measured (F2-17).** A patch capped HTTP header lines at 2048 bytes; GitHub's redirect carries a 4204-byte line, so every auto-update download failed with a generic connection error; text-level tests passed it. *Check:* every new limit on an external response is derived from the measured maximum of the real peer, tested by replaying captured responses, and reports a distinct error code; bench-test the first release against the real server. → new Network section.

**5. TLS admission measures the wrong quantity (F2-22).** The classic ESP32 needs two 16.7 KB record buffers plus a 32 KB dictionary from internal RAM in contiguous blocks. Gates counted PSRAM, one buffer instead of two, or total free heap; jobs started and failed halfway, shown to the user as "No connection" (AU-13, AU-18, AU-D13, AU-21). *Check:* gate on internal-RAM largest block and total for the real consumer, hold the memory between probe and use, derive the constant from a measured peak, report low heap as its own reason. → new Network section.

**6. Several size limits on one BLE frame (F2-24).** The I register was checked against 298 while the effective clamp was 244; a longer firmware-date string cut the JSON mid-value and the app lost call, id and hardware id, 59 registers in 9.5 hours (FWDATE-I-REG). A characteristic length of 2001 against a stack maximum of 510 meant the characteristic never existed. *Check:* name the effective limit once, derive every check from it and from the negotiated MTU, test worst-case documents at MTU 23 and 185, and count fail-soft drops. → new BLE section.

**7. Update completion that is not fail-closed (F2-37).** A connection broken before the last frame reached the completion handler with the error flag false and the boot partition was switched to a half-written image (TM-49); the library's own end call had already activated a valid-looking non-app image before the identity check ran (SB-06). *Check:* the "ok" flag is set only by positive proof (all bytes, hash, finished); validate before the library activates; test truncated, wrong-chip and non-app images on the single-slot board. → new Update section.

**8. A recovery image that boots on empty settings (F2-41).** One board shipped a DIO bootloader while sixteen sister boards shipped QIO; the recovery image misread flash, opened its AP and wrote a fresh settings page, wiping callsign and settings, and the checksum failed though the upload was intact (AU-16). *Check:* compare flash mode across all boards of a family, add a runtime guard that refuses handover on a mismatch, and forbid the recovery code from writing settings it has not read back. → new Update section.

---

## Proposed new sections

**NEW SECTION "Network Resilience: Link, Addressing and Library Boundaries" (place after §22)**
- Scope: WiFi/Ethernet link health, DHCP/static/DNS, UDP/TCP socket behaviour, MTU, third-party network libraries, HTTP and TLS client limits.
- P-ids: F2-01, F2-02, F2-03, F2-05, F2-06, F2-08, F2-09, F2-10, F2-11, F2-13, F2-14, F2-15, F2-17, F2-22, F2-23 (F2-07 also here; F2-04, F2-12, F2-16, F2-18, F2-19, F2-20, F2-21 sit in existing sections).
- Intro: "A node that loses WiFi, or whose server goes quiet, must keep doing everything else: the loop keeps running, LoRa keeps relaying and the node recovers without a reboot. The patterns here are the ways MeshCom nodes failed that test: a blocking call, a liveness check that only saw the link, a recovery step that dropped valid state, or a library wait with no bound."

**NEW SECTION "BLE Transport and Session Robustness" (place after §8)**
- Scope: size budgets, queues, session state, stack lifecycle and app contracts of the BLE phone link (security stays in §8).
- P-ids: F2-24, F2-25, F2-26, F2-27, F2-29, F2-30, F2-31, F2-32, F2-33, F2-34 (F2-28 extends §8.1; F2-35 extends §14.4).
- Intro: "The BLE link carries the app's whole view of the node, and most of its defects are silent: a frame cut at a limit nobody checked, a queue that dropped without a count, a session that inherited the previous phone's state. Audit the budget, the counters and the reset point of each, not only the pairing."

**NEW SECTION "Update and Boot Chain Robustness" (place after §10)**
- Scope: staging, validation order, recovery-mode state machine, board identity, bootloader and partition layout, update version logic and release publication.
- P-ids: F2-36 to F2-50 (F2-36, F2-37, F2-38, F2-39, F2-40, F2-42, F2-43, F2-45, F2-46, F2-48, F2-49, F2-50 also cross-reference §10.2, §22.4 and §3.4; F2-41, F2-44, F2-47 are new text).
- Intro: "An update is the one operation that can turn every node in the field into a brick, so every step before the first destructive write must be provable and every failure after it must land in a defined state. Check the order of validate and activate, the exits of the recovery state machine, and which part of the chain (bootloader, recovery, app) the update cannot reach."

---

## Unassigned

- 84 (campaigns-2): RAK bench pitfalls (a serial session shorter than 2 s did not apply `--extudp`; endpoint needs a header; settings characteristic not on air): procedure notes, no generalisable mechanism.
- 86 (campaigns-2): WIFI-PS-01 modem sleep latency; power-save "none" requires BLE off and the IDF aborts otherwise (guarded by a refusal). Single coexistence row, no pattern.
- 88 (campaigns-2): planned ticket list, mechanisms not stated (cause not stated).
- 94 (campaigns-2): RAK link up but no DHCP on any image; cause was the router port. A hardware/lab lesson (check the network side first), refuted-firmware-cause; spot-check against ETH-04 rows (289, 290: router-side hypothesis unconfirmed).
- 100 (campaigns-2): ble_stress coverage gap for a settings-characteristic fix; test-suite row.
- 186 (gitlog-2): up#784 offline messages not stored in BLE ring buffer (cause not stated).
- 204 (issues-1): up#103 BLEDEBUG print lacks the first 7 characters (inferred cause).
- 205 (issues-1): up#137 BLE user buttons ignored on two of three nodes (cause not stated).
- 213 (issues-1): up#416 BLE not working around a NimBLE upgrade (inferred), release regression.
- 218 (issues-2): up#532 WiFi fails when the LoRa module is absent (cause not stated); possible coupling of network start to an unrelated module, unverifiable.
- 219 (issues-2): up#548 `--ota-update` never brought up the recovery AP after a full flash (cause not stated).
- 220 (issues-2): up#553 WLAN dropped after a web MHeard query (cause not stated, not reproducible).
- 222 (issues-2): up#839 webserver unreachable though WiFi connected (cause not stated).
- 223 (issues-2): up#1059 WiFi settings, user error suspected, closed as not a bug.
- 359 (rest-1): AppLink settings bit reuse (shared persisted bit); belongs to a settings/config topic.
- 361 (rest-1): AppLink app-side risk list (mixed content, background kill, password storage); design risk, no defect.
- 363 (rest-2): NTP retry ladder is documented behaviour, not a defect.

Spot-check list for the orchestrator (assigned rows with doubts):
- TM-24 premise contradiction: rows 13/37 (no `setAutoReconnect`, pinned config retried) vs row 47 (premise wrong, autoReconnect default true); I used 47 as the correction and wrote the pattern around the SSID-only join.
- ETH-04 cause: rows 289/290 call the router-side hypothesis unconfirmed and say "retry cannot clear stuck state" was refuted by a 12.5 h self-heal; row 31 states the DHCP behaviour as fact.
- NimBLE on S3: row 68 (force pause restricted to classic ESP32) vs row 71 (S3 panic cured by the AU-19 patch, no S3 pause wanted); kept both as evidence of platform dependence.
- Inferred or cause-not-stated rows used only as supporting evidence: 196, 203, 210, 213, 396 (bench, inferred), 440 (inferred), 312, 313, 220-222.
- Row 357 vs notes: "80-85 KB paused" is cited as a premise that was later shown false (AU-17, notes only); row 357 itself gives the numbers.
- F2-23 (TLS certificate time) has no row; evidence is notes-only plus general knowledge.
- F2-21 DNS rebinding: classic named in notes (suites-4); rows only show the Host/Origin guard.

---

## Coverage ledger

rows in topic file: 439; assigned: 422; unassigned: 17; patterns: 50 (new 28, extends 22, covered 0) (F2-12 counts 1 row; F2-23 counts 0 rows by design)
