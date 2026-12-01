# Bibliotheks-Patches, Safeboot, DNS, LoRa-Rahmenlänge, BLE-Name

Dieser PR setzt auf dem aktuellen `dev` auf. Er enthält acht Fehlerkorrekturen und eine kleine Erweiterung. Jede ist
ein eigener Commit und lässt sich einzeln prüfen. Es sind nur Firmware-Dateien und Build-Skripte enthalten.

Umfang: 39 Dateien, +10869 / -3156 Zeilen. Der größte Teil sind vendorte IDF-Quellen (mDNS, DHCP-Server, etwa 8.000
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

### 1.8 LoRa-Rahmen: nie kürzen, Hop-Reserve beim Sender, App-offline-Marke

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

## 2. Erweiterungen

### 2.1 BLE: Rufzeichen in der Scan Response

- **Datei(en):** `src/esp32/esp32_main.cpp`
- **Fehler:** Die iOS-App zeigte einen Knoten unter einem veralteten Rufzeichen, weil iOS den Namen einer früheren
  Verbindung zwischenspeichert.
- **Änderung:** Das kurze Advert trägt das Rufzeichen jetzt zusätzlich als Herstellerdaten (0x434D) in der Scan
  Response. Das lange Advert bleibt unverändert. Nur ESP32; der nRF52-Pfad (`nrf52_ble.cpp`) bleibt wie er ist.

## Getestet

- Builds: alle 33 Standard-Envs bauen (01.12.2026, 36 min), Safeboot-Images neu gebaut und im PR.
- Host-Tests: (folgt vor dem Einreichen: Fork-Suiten über einer Kopie des PR-Baums)
- Bench (Fork-Stand, gleiche Logik, 2 dBm): DNS-Auflösung für EXTUDP und Auto Update, W5100S-Kabel ziehen und stecken
  (35 min, keine Resets), Long Write vom Telefon, Safeboot (gzip-Seite, Fremdchip-Image abgelehnt, abgebrochener
  Upload und Wiederherstellung auf ESP32 classic und S3), softAP-Lease und mDNS vom iPhone, BLE-Name auf dem iPhone.
- Nicht getestet: APRS-IS-Login per Hostname, Verwerfen eines gestagten Images, Relais-Fälle mit Rahmen nahe 254 Byte
  (nur Host-Tests).
- Nicht auf Hardware geprüft (Feldtest, Rückmeldung erwünscht): Boards ohne eigenes Bench-Exemplar, u. a. T-Deck Pro,
  T5, Heltec V4, Wireless Tracker, Vision Master, Wireless Paper.

## Nicht enthalten

- `{CET}`-Restamp (#1340): folgt nach Feldzeit.
- Bestätigte ACKs über Relais (#1311): folgt separat.

Closes #1330, closes #1331, closes #1332, closes #1333, closes #1335, closes #1336, closes #1309
