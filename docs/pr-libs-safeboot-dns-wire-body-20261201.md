# Bibliotheks-Patches, Safeboot, DNS, LoRa-Rahmenlänge, Länderprofile, {CET}-Zeit, BLE, Weboberfläche

Dieser PR setzt auf dem aktuellen `dev` auf (nach #1346 und #1322). Er enthält zehn Fehlerkorrekturen, vier Erweiterungen und eine Netzentscheidung (EU wird EU8, Abschnitt 3). Jede ist
ein eigener Commit und lässt sich einzeln prüfen. Es sind nur Firmware-Dateien und Build-Skripte enthalten.

Umfang: 65 Dateien, +12320 / -4314 Zeilen. Der größte Teil sind vendorte IDF-Quellen (mDNS, DHCP-Server, etwa 8.000
Zeilen) und die neu erzeugte, gzip-komprimierte Safeboot-Seite (`ota.h`).

## 1. Fehlerkorrekturen

### 1.1 arduino-esp32 2.0.17: HTTPClient, WiFiUDP/WiFiClient, hostByName (#1331)

- **Datei(en):** `tools/arduino_esp32_patch.py` (neu), `platformio.ini` (`extra_scripts`)
- **Fehler:** In arduino-esp32 2.0.17 gibt es bekannte Fehler in HTTPClient, WiFiUDP/WiFiClient und `hostByName()`,
  die im Feld zu hängenden Verbindungen und Abstürzen führen können.
- **Änderung:** Ein Pre-Skript patcht die betroffenen Stellen im Framework-Paket beim Build, versionsgebunden und
  idempotent. Ohne espressif32 + arduino ist es wirkungslos.

### 1.2 RAK13800-W5100S: Socket-Index-Prüfungen (#1335)

- **Datei(en):** `tools/w5100s_patch.py`
- **Fehler:** Die W5100S-Bibliothek für das RAK13800-Ethernet-Modul prüft Socket-Indizes nicht überall.
- **Änderung:** Das vorhandene Patch-Skript übernimmt die Index-Prüfungen aus RAKWireless upstream.

### 1.3 NimBLE-Arduino 2.2.3: Schreib- und Neustartpfade (#1330)

- **Datei(en):** `tools/nimble_patch.py`, `src/esp32/esp32_main.cpp`, `platformio.ini`, fünf `variants/*/platformio.ini`
- **Fehler:** Lange Schreibzugriffe vom Telefon und der BLE-Neustart rund um den Auto-Update-Check konnten den
  NimBLE-Host belasten oder nach einem fehlgeschlagenen `deinit()` einen zweiten Service anlegen.
- **Änderung:** Backports aus NimBLE upstream per Patch-Skript. `bleStackStart()` verwendet nach einem
  fehlgeschlagenen `deinit()` den vorhandenen Service und die Characteristics weiter, legt eine feste maximale
  Attributlänge fest und nimmt der TX-Characteristic die Schreib-Eigenschaft. Höchstens 2 Prepare-Writes für 5 s und
  300-Byte-Attributwerte, auch in den Envs, die `[esp32]` nicht erben.

### 1.4 mDNS und DHCP-Server: Backports, Untergrenze für die DHCP-MTU (#1332)

- **Datei(en):** `src/esp32/idf_override/` (neu), `src/esp32/lwip_mtu_guard.*` (neu), `tools/lwip_wrap.py` (neu)
- **Fehler:** Das vorkompilierte IDF 4.4 enthält Fehler im mDNS-Responder und im DHCP-Server des Access-Point-Modus;
  eine DHCP-Option 26 mit einer MTU unter 576 wird ungeprüft übernommen.
- **Änderung:** Korrigierte mDNS- und DHCP-Server-Quellen werden mitgebaut (markiert mit `MESHCOM-PATCH`). Eine MTU
  unter 576 wird per Link-Wrap auf 576 angehoben.

### 1.5 Safeboot: nur App-Images annehmen, gzip-Seite, gestagtes Image verwerfen (#1309)

- **Datei(en):** `src/safeboot/` (`app_check.h` neu, `ElegantOTA.cpp`, `main.cpp`, `convert.sh`, `ota.h`)
- **Fehler:** Safeboot nahm jede Datei an, auch ein Image für einen anderen Chip. Danach war die App-Partition
  unbrauchbar.
- **Änderung:** Kopf und Chip-ID werden vor dem Umschalten geprüft. Ein falsches Image wird abgelehnt, und der Knoten
  bleibt in Safeboot. Die Upload-Seite wird gzip-komprimiert ausgeliefert (36 KB auf 12 KB). Ein Web-Upload verwirft
  ein vom Auto Update gestagtes Image.

### 1.6 Safeboot auf ESP32Async/ESPAsyncWebServer 3.12.1 und AsyncTCP 3.6.1 (#1336)

- **Datei(en):** `platformio.ini` (beide Safeboot-Envs)
- **Änderung:** Die Web-Bibliotheken von Safeboot wechseln auf die gepflegten ESP32Async-Versionen.

### 1.7 DNS-Abfragen im lwIP-tcpip-Thread (#1333)

- **Datei(en):** `src/esp32/mc_dns.*` (neu), `src/aprs_is_client.cpp`, `src/esp32/mc_tls/McTlsClient.cpp`,
  `src/extudp_functions.cpp`, `src/udp_functions.*`, `src/esp32/gateway_service_esp32.cpp`
- **Fehler:** DNS-Abfragen liefen aus dem Loop außerhalb des lwIP-tcpip-Threads. Bei einem langsamen Resolver konnte
  das den Loop blockieren.
- **Änderung:** `mcDnsGethostbyname()` stellt jede Abfrage in den tcpip-Thread. Auto Update, APRS-IS, Gateway-Server
  und der EXTUDP-Peer nutzen sie. Der EXTUDP-Peer darf ein Hostname sein und wird asynchron aufgelöst. Auf nRF52 wird
  ein Hostname wie bisher abgelehnt.

### 1.8 LoRa-Rahmen: nie kürzen, Hop-Reserve beim Sender, App-offline-Marke (#1348)

- **Datei(en):** `src/lora_functions.cpp`, `src/esp32/udp_frame_esp32.cpp`, `src/nrf52/udp_frame_nrf52.cpp`,
  `src/loop_functions.cpp`, `src/aprs_functions.*`, `src/configuration_default.h`
- **Fehler:** Relais und Gateway kürzten einen fast vollen Rahmen beim Neukodieren. Ein Sender nahm einen Text an, der
  am ersten Relais abgeschnitten wurde. Die BLE-Kopie eines Server-Rahmens setzte eine Marke, die der Encoder ignoriert.
- **Änderung:** Relais leiten Rahmen bis 254 Byte unverändert weiter. Passt ein Rahmen nicht mehr, wird er nicht
  weitergeleitet (Debug-Zeile `RELAY_TOO_LONG`, Gateway `[GW] frame too long`). Der Sender lehnt einen Text ab, wenn
  Rahmen plus 10 Byte je Hop das Budget überschreiten, mit sichtbarer Meldung. Normale Rahmen bleiben byteidentisch.
  Beide Gateway-Handler (ESP32 und nRF52) sind gleich geändert.
- **Byte-Budget (R4):** `aprsFrameFits()` rechnet 6 + Quellpfad + 1 + Zielpfad + 1 + gefilterte Nutzlast + Reserve
  ≤ 245 (`UDP_TX_BUF_SIZE` 255 − 10 für den Trailer). Reserve beim Sender: Hops × 10 Byte, bei einer DM 4 Byte mehr.
  Beim Standard von 4 Hops kostet das 0 Byte gegenüber heute; mit 9-stelligem Ziel bleiben etwa 168 Byte Text, bei
  6 Hops 148. Die Grenzfälle prüft im Fork die Host-Suite `test_frame_budget`, die Byte-Identität normaler Rahmen
  `test_wire_golden` (beide nicht Teil dieses PR).

### 1.9 Länderprofile: UK-Coderate auf nRF52, eigene Präambel für EA

- **Datei(en):** `src/country_profile.cpp`, `src/country_profile.h`, `src/lora_setchip.cpp`
- **Fehler:** UK und UK8 sendeten auf RAK4631, T114 und T-Echo mit Coderate 4/5 (Index 1), auf ESP32 mit 4/6. EA hatte
  keine eigene Zeile und fiel auf die EU-Vorgabe mit 32 Präambel-Symbolen.
- **Änderung:** nRF52 nutzt für UK und UK8 Index 2, also sendet jedes Board 4/6. EA bekommt eine eigene Zeile mit 8
  Präambel-Symbolen.
- **Byte-Budget (R4):** keine Rahmenänderung; nur Funkparameter.

### 1.10 Weboberfläche: Karten merken ihren Zustand, Häkchen-Buttons, Icon-Größe

- **Datei(en):** `src/web_functions/web/mc.css`, `src/web_functions/web/mc.js`, `src/web_functions/web_functions.cpp`,
  `src/web_functions/web_assets.h` (neu erzeugt mit `tools/gen_web_assets.py`)
- **Fehler:** Jedes Neuladen der Settings-Seite (auch nach einem abgelehnten Wert) klappte alle Karten zu. Auf der
  Pins-Seite rutschte der Button „set" unter das Eingabefeld. Die Navigations-Icons waren 18,9 px groß (13,6 px in
  Fenstern bis 800 px), links blieb ein 15 px breiter leerer Streifen.
- **Änderung:** Offene Karten werden pro Browser gespeichert (`localStorage`, Schlüssel Seite und Kartentitel) und nach
  jedem Laden wieder geöffnet. Die Pin-Felder haben einen Häkchen-Button in derselben Zeile wie auf der Settings-Seite.
  Der Navigations-Button füllt die Leiste bis auf 6 px, das Icon ist 24 px groß (20 px auf dem Handy), auch das
  Zahnrad, das als einziges Icon ein `<img>` ist.
- **Geprüft:** die jsdom-Tests des Forks (Theme, Karten, Pins, Look) gegen diesen Baum, Playwright in Chromium und
  WebKit, hell und dunkel.

## 2. Erweiterungen

### 2.1 BLE: Rufzeichen in der Scan Response

- **Datei(en):** `src/esp32/esp32_main.cpp`
- **Fehler:** Die iOS-App zeigte einen Knoten unter einem veralteten Rufzeichen, weil iOS den Namen einer früheren
  Verbindung zwischenspeichert.
- **Änderung:** Das kurze Advert trägt das Rufzeichen jetzt zusätzlich als Herstellerdaten (0x434D) in der Scan
  Response. Das lange Advert bleibt unverändert. Nur ESP32; der nRF52-Pfad (`nrf52_ble.cpp`) bleibt wie er ist.

### 2.2 `{CET}`-Zeitbake mit eigener Uhrzeit (#1340, Option B)

- **Datei(en):** `src/cet_restamp.h` (neu), `src/ntp_frac.h` (neu), `src/lora_functions.cpp`, `src/gps_functions.*`,
  `src/ntp_async.*`, `src/nrf52/nrf52_main.cpp`
- **Fehler:** Eine weitergeleitete `{CET}`-Bake trug die Zeit des ersten Senders. Jeder Hop und jede Wartezeit in der
  Sendewarteschlange machte sie älter (bis über 100 s beobachtet).
- **Änderung:** Ein Knoten mit NTP oder GPS-Fix schreibt direkt vor dem LoRa-Senden seine eigene Zeit in die Sendekopie
  der Bake (UTC, ganze Sekunde, gerundet auf jetzt plus Airtime) und rechnet die FCS neu. Nachrichten-ID, Länge,
  Ring-Slot, Wiederholungen und Dedup bleiben gleich. Ohne NTP oder GPS bleibt die Bake unverändert
  (`[CET];restamp;skip;nosrc`). GPS-Laufzeit `GPS_NMEA_LATENCY_MS` = 90 ms, gemessen auf einem T-Beam gegen den
  NTP-Millisekunden-Anker.
- **Byte-Budget (R4):** 0 Byte; der Zeitstempel hat feste Länge.

### 2.3 BLE: App-Rückmeldung für LED-Modus, Windkalibrierung, UV- und Windwerte

- **Datei(en):** `src/command_functions.cpp`
- **Fehler:** Die App konnte `--board led steady` nicht von `on` unterscheiden, bekam für `--windcal` keinen Wert zurück
  und keine UV- oder Windmesswerte.
- **Änderung:** `SN1` trägt `BLEDS` (true = dauernd, false = blinkend, nur mit Board-LED), `S1` trägt `WINDC` (ESP32),
  `W` trägt `UVI`, `WSPD`, `WGST` (eine Nachkommastelle, nur lesend, fehlt ohne Sensor oder Messwert). Alle Schlüssel
  sind neu und stehen am Ende; nichts Bestehendes ist umbenannt.
- **Byte-Budget:** BLE-Register höchstens 244 Byte. `SN1` im ungünstigsten Fall (Via-Rufzeichen, Web-Passwort und
  Zeitzone fast voll) 252 Byte: dann entfällt `BLEDS` durch die bestehende Kürzung am Registerende. `S1` 219 Byte.

### 2.4 Web-Schutz entfernt, Einstellung „Public web host" entfernt

- **Datei(en):** `src/web_functions/web_functions.cpp`, `src/web_functions/web_guard.h`, `src/web_functions/web_setup.cpp`,
  `src/command_functions.cpp`, `src/meshcom_settings.h`, `src/web_functions/Web-API_documentation.txt`, Kommentare in
  `src/gpio_status_json.h`, `src/web_functions/web_login_page.cpp`, `src/web_functions/web_nodefunctioncalls.cpp`,
  `src/web_functions/web/mc.js`
- **Fehler:** Der Request-Guard lehnte zu viele legitime Zugriffe mit 403 ab: DynDNS-Namen ohne Eintrag in
  `--webhost` (#1323), Reverse Proxies, deren Origin nicht zum Host passt, und Skripte ohne den Header `X-MC: 1`.
- **Änderung:** Keine Prüfung von Host, Origin, Sec-Fetch-Site oder `X-MC` mehr, auch nicht für Update- und
  GPIO-Aktionen. `--webhost`, das Feld „Public web host" und sein setparam/getparam sind entfernt. Bleibt: die
  Anmeldung, wenn ein Web-Passwort gesetzt ist; 403 für ein in einen Wert angehängtes `--gpiocontrol` (Eingaberegel);
  keine CORS-Header. `node_webhost` bleibt ungenutzt im Flash, damit sich das Layout nicht ändert.
- **Folge:** Ohne Web-Passwort kann eine fremde Webseite, die jemand im selben LAN öffnet, über dessen Browser
  Einstellungen setzen. Das ist bewusst so entschieden; wer das nicht will, setzt ein Web-Passwort.

## 3. Netzentscheidung: EU wird EU8

- **Datei(en):** `src/country_profile.cpp`, `src/configuration_global.h`, `src/esp32/esp32_flash.cpp`,
  `src/command_functions.cpp`
- **Änderung:** Das Land EU (0) wird stillgelegt. `lora_setcountry()` und `--setctry` bilden EU auf EU8 ab,
  `DEFAULT_PREAMPLE_LENGTH` ist 8. Damit senden auch die Standardzeile, unbekannte Codes, MAN und frisch eingerichtete
  ESP32-Knoten mit 8 statt 32 Präambel-Symbolen. Frequenz, Bandbreite, Spreizfaktor und Coderate bleiben.
- **Folge:** Die Ländereinstellung wird bei jedem Start neu angewendet, also wechselt jeder EU-Knoten nach dem Update auf
  8 Symbole; jeder Rahmen ist bei SF11 etwa 0,2 s kürzer. Bitte bewusst entscheiden; der Commit lässt sich allein
  zurücknehmen (UK und EA aus 1.9 sind im selben Commit und müssten dann bleiben).

## Getestet

- Builds: alle 31 App-Envs bauen auf dem letzten Commit nach dem Rebase auf `dev` (02.12.2026). Die beiden Safeboot-Images sind am
  01.12.2026 neu gebaut und im PR; die späteren Commits ändern `src/safeboot/` nicht.
- Images geprüft (Heltec V3, T-Beam, T-Deck Plus, E22, RAK4631, T114, T-Echo): `[CET];restamp` und `BLEDS` enthalten,
  kein „Public web host" und keine Guard-Meldungen mehr.
- Host-Tests: im Fork (gleiche Logik, `tools/regression.sh --stage 1,2`, 4.547 Unity-Fälle, grün am 02.12.2026). Die
  Fork-Suiten sind nicht Teil dieses PR und laufen nicht gegen diesen Baum, weil sie fork-eigene Dateien brauchen.
- Bench (Fork-Stand, gleiche Logik, 2 dBm): DNS-Auflösung für EXTUDP und Auto Update, W5100S-Kabel ziehen und stecken
  (35 min, keine Resets), Long Write vom Telefon, Safeboot (gzip-Seite, Fremdchip-Image abgelehnt, abgebrochener
  Upload und Wiederherstellung auf ESP32 classic und S3), softAP-Lease und mDNS vom iPhone, BLE-Name auf dem iPhone.
- Bench für die neuen Punkte (Fork-Stand, 2 dBm): `{CET}`-Restamp-Laufzeit auf einem T-Beam gemessen, BLE-Rückmeldung
  auf Heltec V3, Weboberfläche in Chromium und WebKit (Playwright).
- Web-Schutz (2.4): nur Host-Tests im Fork und Prüfung des Images (kein „Public web host", keine Guard-Meldungen);
  Zugriff per DynDNS-Name nicht auf Hardware geprüft.
- Nicht getestet: APRS-IS-Login per Hostname, Verwerfen eines gestagten Images, Relais-Fälle mit Rahmen nahe 254 Byte
  (nur Host-Tests), UK-Coderate auf einem nRF52 mit einem ESP32-Gegenüber im UK-Profil.
- Nicht auf Hardware geprüft (Feldtest, Rückmeldung erwünscht): Boards ohne eigenes Bench-Exemplar, u. a. T-Deck Pro,
  T5, Heltec V4, Wireless Tracker, Vision Master, Wireless Paper.

## Nicht enthalten

- Bestätigte ACKs über Relais (#1311): folgt separat.

Closes #1330, closes #1331, closes #1332, closes #1333, closes #1335, closes #1336, closes #1309, closes #1340, closes #1348
