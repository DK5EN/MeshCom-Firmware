# Konzept: Web-Oberfläche, External Interfaces und Wetter zu APRS-IS

- Stand: 13.12.2026, geprüft gegen fork-dev @ 37d4ab46
- Firmware-Stand: v4.41a.12.13
- Quellen: `src/web_functions/web_page_setup.cpp`, `src/web_functions/web_page_wx.cpp`, `src/web_functions/web_setup.cpp`, `src/web_functions/web/mc.js`, `src/aprs_is_client.cpp`, `src/aprs_wx_format.cpp`, `src/command_functions.cpp`, `src/loop_functions.cpp`
- Für: DK5EN und den Coding-Agenten, der es mit `/orchestrate-waves` umsetzt. Alle Antworten des Betreibers vom 13.12.2026 sind eingearbeitet; offen ist nichts.

**Zwei Umbauten der Web-Oberfläche in einer Kampagne und einem Release. Teil A fasst das Knotenpasswort und alle Zugänge, die es schützt, in der Karte „External Interfaces“ zusammen. Teil B verlegt Telemetrie und APRS-IS-Wetter auf die Wetterseite, gibt dem Wetterbericht einen Konfigurator, eine Vorschau und begründete Ablehnungen und behebt einen Fehler: 0 °C wird heute als „keine Temperatur“ gesendet.**

| Teil | Inhalt                                                                                                                                         | Ändert Firmware-Verhalten                                                          |
| ---- | ---------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| A    | Karte „External Interfaces“, Passwortfelder mit `*****`, Web-Login im gleichen Muster, „RM strict security“ raus aus der Web-Oberfläche        | nein, nur Anordnung und Anzeige                                                    |
| B    | Karten „Telemetry over LoRa“ und „Weather to APRS-IS over Wi-Fi“ auf der Wetterseite, Konfigurator, Vorschau, Ablehnung mit Grund, 0-°C-Fehler | ja: Berichtsinhalt wählbar, strengere Prüfung beim Einschalten, 0 °C wird gesendet |

**Rahmen:** Umsetzung auf `fork-dev`, über mehrere Runden. Upstream geht es erst später in einem großen Sammel-PR, wenn alles stabil ist.

---

## Teil A: Karte „External Interfaces“ statt „Remote Admin“

### A.1 Entscheidungen

| Nr  | Frage                      | Entscheidung                                                                                                                                                                        |
| --- | -------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A1  | Name der Karte             | „External Interfaces“, an der Stelle von „Remote Admin“                                                                                                                             |
| A2  | Reihenfolge in der Box     | Beschreibung, New password + Clear, Repeat + Häkchen, Meldungszeile, App Link, Net Console, KISS/TCP, RM1 LoRa remote management                                                    |
| A3  | KISS                       | Nur der Schalter KISS/TCP wandert. KISS TX, KISS RxMeta und KISS Auth bleiben in der Karte „KISS“                                                                                   |
| A4  | Gesetztes Passwort         | `*****` als grauer Platzhalter in beiden Feldern; die Felder bleiben leer. Ohne Passwort: „New password“ / „Repeat“                                                                 |
| A5  | Beschreibung               | präzisiert für KISS (Text in A.3)                                                                                                                                                   |
| A6  | Karte „Web login password“ | gleiches Muster: Clear in der ersten Zeile, Häkchen, `*****`, keine Statuszeile                                                                                                     |
| A7  | Name des RM-Schalters      | „RM1 LoRa remote management“                                                                                                                                                        |
| A8  | „RM strict security“       | aus der Web-Oberfläche entfernt. Amateurfunk ist offen und arbeitet mit hohem Vertrauen; der Schalter verwirrt. Er bleibt über die Konsole (`--rmstrictsecurity on/off`) erreichbar |

### A.2 Ausgangslage

- **Drei Orte heute:** Knotenpasswort in „Remote Admin“ (`web_page_setup.cpp:540-564`), App Link und Net Console in „IP network“ (`:621-627`), KISS/TCP in „KISS“ (`:630-642`).
- **Ein Passwort, vier Zugänge:** App Link (Port 8002) und Net Console (Port 2323, HMAC) verlangen es immer, KISS (Port 8001) nur mit „KISS Auth“, RM1 immer.
- **Das Passwort geht nie an den Browser:** `/rmstatus` meldet nur `pw: true/false` (`mc.js:162`). Das bleibt so.
- **Die Statuszeile `ra_st` trägt auch die Sperre:** „a sender is blocked for N s after wrong attempts“ (`mc.js:164`).
- **Board-Unterschiede:** App Link nur mit `HAS_APPLINK`, Net Console nicht auf dem RAK und nicht mit `DISABLE_NET_CONSOLE`, KISS nur auf ESP32 ohne `DISABLE_KISS_TCP`. Eine Zeile, die das Board nicht hat, fehlt wie heute.

### A.3 Soll: Karte „External Interfaces“

```
External Interfaces                                                    [^]
  This sets the password used to access App Link (LAN port 8002),
  Net Console (LAN port 2323), KISS (LAN port 8001, with KISS Auth on)
  and RM1 LoRa remote management.

  New password:   [ *****            ]                      [ Clear ]
  Repeat:         [ *****            ]                      [   ✓   ]
  (Meldungszeile ra_msg: gesetzt, gelöscht, Fehler, Sperre)

  App Link     (app over LAN, port 8002; RAK: not together with ext UDP)   ( o)
  Net Console  (port 2323, HMAC auth)                                       ( o)
  KISS/TCP     (port 8001; TX, RxMeta and Auth in the KISS card)            ( o)
  RM1 LoRa remote management                                                ( o)
```

- **Kurzbeschreibung im Kartenkopf** (zweites Argument von `setupCardOpen`): „Open this for the node password and the interfaces it protects.“
- **Schalter-IDs bleiben** (`applink`, `netconsole`, `kiss`, `ra_on`), damit Setter, Tests und `kissSync()` weiter greifen.
- **Häkchen** mit derselben Schaltfläche wie die Felder in „IP network“ (`<i class="btncheckmark"></i>`, mit `aria-label`).
- **Ext UDP** bleibt in „IP network“, es nutzt das Knotenpasswort nicht.

Schalterbeschriftungen:

| Schalter    | Heute                                                                                                           | Neu                                                                  |
| ----------- | --------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------- |
| App Link    | „AppLink (app over LAN (port 8002, needs the node password from Remote Admin; RAK: not together with ext UDP))“ | „App Link (app over LAN, port 8002; RAK: not together with ext UDP)“ |
| Net Console | „net console (enable net console (port 2323, HMAC auth))“                                                       | „Net Console (port 2323, HMAC auth)“                                 |
| KISS/TCP    | „KISS/TCP (enable KISS interface (port 8001))“                                                                  | „KISS/TCP (port 8001; TX, RxMeta and Auth in the KISS card)“         |
| RM          | „Enable remote management“                                                                                      | „RM1 LoRa remote management“                                         |

### A.4 Passwortfelder (beide Karten)

- **Passwort gesetzt:** beide Felder leer, Platzhalter `*****`.
- **Kein Passwort:** Platzhalter „New password“ / „Repeat“ (Web-Login: „New web password“ / „Repeat“).
- **Ändern:** neues Passwort in beide Felder, Häkchen. Die heutige Prüfung bleibt (`rmPwProblem`, höchstens 14 Zeichen; Web-Login `wpProblem`, 1 bis 19 Zeichen).
- **Häkchen bei leeren Feldern:** ändert nichts, Meldung „Nothing to set.“ `*****` ist nur Platzhalter und kann nie gespeichert werden.
- **Clear:** bleibt zweistufig („Really? tap again“, 4 s). Beim Knotenpasswort schaltet es RM1 aus wie heute.
- **Platzhalter nach Setzen oder Löschen:** neu aus `/rmstatus` (Knotenpasswort) bzw. aus der Antwort von `/rmwebpwd` (Web-Login), ohne die Seite neu zu laden.
- **Statuszeilen entfallen:** `ra_st` und `wp_st` (`WP_ST_SET`, `WP_ST_NOT`). Die Sperrmeldung geht in `ra_msg`.
- **RM1 ohne Passwort:** Schalter grau wie heute (`o.disabled = !j.pw && !j.on`).
- **Web-Login, Hinweistext:** „This is the login of this web page. It is not the node password of External Interfaces above.“

### A.5 Was sich in anderen Karten und Seiten ändert

- **IP network:** App Link und Net Console raus; Kurzbeschreibung „Open this for WiFi, addresses, MTU and ext UDP.“
- **KISS:** Schalter KISS/TCP raus; erste Zeile „KISS/TCP is switched on in External Interfaces.“ KISS TX und RxMeta bleiben grau, solange KISS aus ist (`kissSync()` sucht den Schalter per ID).
- **RM strict security:** Schalter in der Web-Oberfläche entfällt (`web_page_setup.cpp:563`). Der Web-Setter `rmstrict` (`web_setup.cpp:589`) bleibt, damit Konfig-Import und Skripte weiter funktionieren; die Info-Zeile (`web_page_info.cpp:231`) bleibt. Nur der Schalter fehlt.
- **Kartenreihenfolge Settings:** External Interfaces an der Stelle von Remote Admin, danach Web login password, IP network, KISS.

---

## Teil B: Telemetrie und Wetter zu APRS-IS auf der Wetterseite

### B.1 Entscheidungen

| Nr  | Frage                                        | Entscheidung                                                                                                                 |
| --- | -------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- |
| B1  | Ort                                          | Beide Karten ziehen von Settings auf die Wetterseite („WX Information“)                                                      |
| B2  | Namen                                        | „Telemetry over LoRa“ (heute „Telemetry (APRS PARM / UNIT)“), „Weather to APRS-IS over Wi-Fi“ (heute „APRS-IS weather“)      |
| B3  | Reihenfolge Wetterseite                      | Sensor-Tabelle, Temperature, Telemetry over LoRa, Weather to APRS-IS over Wi-Fi                                              |
| B4  | Konfigurator                                 | ja, im Stil der Telemetrie-Karte, bis zur Grenze des APRS-Wetterformats                                                      |
| B5  | Temperaturquelle                             | wählbar: Hauptsensor oder zweiter Sensor; keine Wahl „nach Rolle“                                                            |
| B6  | Standard nach dem Update                     | Hauptsensor, wie heute; der Bericht bleibt byte-gleich                                                                       |
| B7  | UV-Index                                     | weglassen; APRS hat kein UV-Feld                                                                                             |
| B8  | Nicht gewählte Temperatur                    | weglassen, kein Kommentartext                                                                                                |
| B9  | Vorschau                                     | die genaue Zeile, vom Knoten gebaut, mit Klartext und „Letzter Versuch“                                                      |
| B10 | Einschalten                                  | verweigern mit Grund, wenn WX-Rufzeichen, Passcode, WLAN oder ein gewählter Wert fehlt                                       |
| B11 | „Send weather report now“ und `--sendaprswx` | dieselbe Prüfung mit Grund                                                                                                   |
| B12 | Knoten, die schon an sind                    | bleiben an; die Karte zeigt den fehlenden Punkt rot, das Log warnt einmal je Boot                                            |
| B13 | 0 °C als „fehlt“                             | Fehler, beheben mit Regressionstest, im APRS-IS-Bericht und im Positionsrahmen                                               |
| B14 | Bench-Abnahme                                | DK5EN-1 (Heltec V3) sendet mit WX-Rufzeichen DK5EN-13 echte Berichte an APRS-IS; der Betreiber trägt den Passcode selbst ein |

### B.2 Ausgangslage (aus dem Code gelesen)

- **Eigener Weg ohne LoRa:** Der Knoten meldet sich über WLAN bei einem APRS-IS-Server an und schickt alle `--aprswxint` Minuten (Standard 10, 5 bis 1440) einen Wetterbericht unter dem WX-Rufzeichen. aprs.fi zeigt ihn als Wetterstation (`src/aprs_is_client.cpp`). Nur ESP32.
- **Inhalt heute fest** (`aprs_is_client.cpp:282-309`, `aprs_wx_format.cpp`):
  - Position des Knotens, gerundet nach `--posprec`; Symbol `_`.
  - Windrichtung immer `...`; Wind und Böe in mph vom Reed-Windmesser, sonst `...`.
  - `t` aus `node_temp` (Hauptsensor), `h` aus `node_hum`, `b` aus QNH (`node_press_asl`), ersatzweise dem gemessenen Druck.
  - Ohne Temperatur, Feuchte und Druck kein Bericht.
- **`node_hum` hat nur eine Quelle zur Zeit:** BME280/BME680 (`esp32_main.cpp:5890`), AHT20 (`:5916`) oder SHT21 (`:5924`), wer zuletzt schreibt.
- **Ablehnung heute nur ohne WX-Rufzeichen** (`command_functions.cpp:1407-1414`); die Webseite zeigt nur „Value could not be set.“, weil der Schalter `aprswx` kein `why` setzt (`web_setup.cpp:177`). `mc.js:101` zeigt `why`, wenn es da ist; App Link und Telemetrie nutzen das schon.
- **Fehlender Passcode und fehlendes WLAN: nur Warnung in der Konsole** (`command_functions.cpp:714-720`). Ohne Passcode meldet sich der Knoten mit `-1` an, der Server verwirft jeden Bericht.
- **Gründe für einen ausgelassenen Zyklus gibt es schon:** `noip`, `nopos-or-wx`, `busy`, `nocall` (`aprsStartReason()`, `aprs_is_client.cpp:363-367`), nur im Log.
- **Telemetrie ist ein anderer Weg:** Textrahmen über LoRa an Gruppe 100001 (`PARM.`, `UNIT.`, `T#`), über Gateway und MeshCom-Server zu APRS-IS, unter dem Knoten-Rufzeichen als Telemetrie-Kurven. Die Karte steht in `web_page_setup.cpp:665-690`, Skript TELE-JS in `mc.js`.
- **Wetterseite:** `sub_page_wx()` in `web_page_wx.cpp`; sie ruft heute `webTempCard()` (`:113`). Auf nRF52 nur mit Ethernet (`#if !defined(NRF52_SERIES) || HAS_NRF_ETH`).

### B.3 Karte „Telemetry over LoRa“

- **Umzug** auf die Wetterseite, als eigene Funktion `webTelemetryCard()` (heute inline in `sub_page_setup()`), aufgerufen nach `webTempCard()`.
- **Text unter der Überschrift:** „Sends the chosen sensor values as APRS telemetry over LoRa (group 100001). Gateways pass them to the MeshCom server, which forwards them to APRS-IS under the node call; aprs.fi shows them as telemetry graphs. With telemetry on, the position beacon carries no weather tags.“
- **Sonst unverändert:** Chips, Kanäle, Intervall, Vorschau `telprev`, Setter `telemetry`. Gilt auch für den RAK mit Ethernet.

### B.4 Karte „Weather to APRS-IS over Wi-Fi“

Nur ESP32. Eigene Funktion `webAprsWxCard()`, aufgerufen nach `webTelemetryCard()`.

**Text unter der Überschrift:**

> Sends this node's weather data directly to APRS-IS over Wi-Fi, independent of LoRa. aprs.fi shows it as a weather station under the WX call. Every report carries the node position (rounded to the position precision) and the values chosen below. Needs a WX call that differs from the node call, an APRS-IS passcode and Wi-Fi.

**Aufbau von oben nach unten:**

1. Schalter „Weather reports“ (`aprswx`).
2. Rote Zeile, nur wenn etwas fehlt: der erste fehlende Punkt aus B.7, zum Beispiel „Not sent: no APRS-IS passcode.“
3. Konfigurator (B.5).
4. Vorschau (B.6).
5. Felder Interval, WX call, Server, Port, Passcode wie heute. Am Passcode der Hinweis „Never shown, only whether it is set.“
6. Knopf „Send weather report now“.

### B.5 Konfigurator

**Grenze:** Das APRS-Wetterformat hat feste Felder in fester Reihenfolge, jedes höchstens einmal, genau ein Temperaturfeld. Mehr geht nicht.

| APRS-Feld    | Code        | Einheit im Bericht             | Chips                                                   | Leer bedeutet |
| ------------ | ----------- | ------------------------------ | ------------------------------------------------------- | ------------- |
| Windrichtung | `ddd/`      | Grad                           | keiner, „no sensor“                                     | `...`         |
| Wind         | `/sss`      | mph, Mittel über das Intervall | `wind` (Reed-Windmesser)                                | `...`         |
| Böe          | `gsss`      | mph, Spitze über das Intervall | `gust` (nur zusammen mit `wind`)                        | `...`         |
| Temperatur   | `t`         | °F                             | `temp main`, `temp second`                              | `...`         |
| Regen        | `r` `p` `P` | 1/100 inch                     | keiner, „no sensor“                                     | weggelassen   |
| Feuchte      | `h`         | %                              | `hum`                                                   | weggelassen   |
| Luftdruck    | `b`         | 1/10 hPa                       | `press QNH`, `press station`                            | weggelassen   |
| Helligkeit   | `L` / `l`   | W/m²                           | keiner, „no sensor“ (der LTR390 liefert UV, keine W/m²) | weggelassen   |

Wind, Böe und Temperatur sind im Format Pflicht und werden leer mit `...` gefüllt; die übrigen fehlen einfach.

**Bedienung wie die Telemetrie-Karte:**

- **Chips oben:** `wind`, `gust`, `temp main`, `temp second`, `hum`, `press QNH`, `press station`. Ein Chip ist nur da, wenn der Build den Sensor kennt; ist der Sensor aus, trägt er „(sensor off)“ (gleiche Regeln wie `setupTelSensorBuilt()` / `setupTelSensorOn()`).
- **Darunter die APRS-Felder als feste Zeilen** in Bericht-Reihenfolge. Ein Chip passt nur in sein Feld; ein zweiter Chip ersetzt den ersten. Tippen oder Enter legt ihn in sein Feld, Ziehen geht auch. Felder ohne Sensor stehen grau mit „no sensor“.
- **`gust` ohne `wind`:** nicht erlaubt; der Konfigurator nimmt `gust` mit heraus, wenn `wind` entfernt wird.
- **Häkchen** speichert die Auswahl; daneben der Konsolenbefehl wie bei `--values`.
- **Mindestens ein Wert aus Temperatur, Feuchte, Druck:** sonst Meldung „Choose at least one of temperature, humidity, pressure.“

**Einstellung und Befehl:**

- **Einstellung** `node_aprswxfld` (Text, höchstens 40 Zeichen; NVS-Schlüssel höchstens 15 Zeichen, `settings_schema.cpp:116`).
- **Befehl** `--aprswxfields <liste>`, Liste kommagetrennt aus `wind`, `gust`, `t:main`, `t:second`, `hum`, `b:qnh`, `b:station`; `--aprswxfields` ohne Argument zeigt den Stand.
- **Standard:** `wind,gust,t:main,hum,b:qnh`. Mit dem Standard ist der Bericht byte-gleich zu heute.
- **Prüfung:** unbekanntes Wort, doppeltes Feld (zwei Temperaturen, zwei Drücke) oder `gust` ohne `wind` wird abgelehnt, mit Grund.
- **Web-Setter** `aprswxfields`, Rückgabe des gespeicherten Werts, `why` bei Ablehnung.
- **Konfig-Export und -Import** (`config_json.h`) tragen das Feld.

### B.6 Vorschau

- **Die Zeile, die hochgeladen wird,** gebaut von derselben Funktion wie beim Senden, mit den aktuellen Werten. Beispiel mit Platzhalter-Rufzeichen:

  ```
  DK5EN-13>APRS,TCPIP*:!4824.47N/01144.28E_.../...g...t031h96b09940
  ```

- **Klartext darunter:** „−0.5 °C (main sensor) · 96 % · 994.0 hPa QNH · wind: no sensor“.
- **Letzter Versuch:** Uhrzeit und Ergebnis, zum Beispiel „08:40 sent“, „08:40 skipped: no IP“, „08:40 failed: login“. Die Gründe kommen aus `aprsStartReason()` und dem Ergebnis des Sendezyklus.
- **Ohne Position oder Werte:** statt der Zeile „No report possible: no position“ bzw. „… no weather value“.
- **Endpunkt:** `GET /aprswxpreview` (hinter dem Web-Login wie alle Seiten), Antwort JSON `{"line":…, "text":…, "missing":…, "last":{"t":…, "result":…}}`. Der Passcode und die Anmeldezeile erscheinen nie.
- **Aktualisierung:** beim Öffnen der Karte, nach dem Häkchen des Konfigurators und nach „Send weather report now“.

### B.7 Einschalten und „Send now“: verweigern mit Grund

Geprüft wird bei `--aprswx on`, beim Web-Schalter, bei `--sendaprswx` und beim Knopf „Send weather report now“, in dieser Reihenfolge; gemeldet wird der erste fehlende Punkt:

| Prüfung                                                    | Meldung (Konsole und `why`)                                      |
| ---------------------------------------------------------- | ---------------------------------------------------------------- |
| WX-Rufzeichen gesetzt und anders als das Knoten-Rufzeichen | „Set a WX call first (CALL-SSID, not the node call).“            |
| Passcode gesetzt                                           | „Set the APRS-IS passcode first.“                                |
| WLAN-Name gesetzt, kein AP-Modus                           | „Set a Wi-Fi network first (Settings, IP network; AP mode off).“ |
| mindestens ein Wert aus Temperatur, Feuchte, Druck gewählt | „Choose at least one of temperature, humidity, pressure.“        |

- **Eine Funktion für alle Wege:** `aprsWxRefuseWhy()` (host-pure, eigene Header-Datei) liefert `NULL` oder den Text; Konsole, Web und `--sendaprswx` rufen sie.
- **Web:** Setter `aprswx` und Funktion `sendaprswx` setzen `why`; die Seite zeigt „Value could not be set: Set the APRS-IS passcode first.“
- **Kein Grund zum Verweigern:** gerade keine IP, noch keine Position, Sensor liefert gerade nichts. Das sind Zustände; sie stehen unter „Letzter Versuch“.
- **Bestand:** Ein Knoten, der `aprswx on` schon gespeichert hat und dem etwas fehlt, bleibt an. Die Karte zeigt die rote Zeile; das Log schreibt einmal je Boot `[APRS-IS] warning: <Grund>`.

### B.8 Fehler: 0 °C gilt als „keine Temperatur“

- **APRS-IS-Bericht:** −0,05 bis +0,05 °C gelten als fehlend und gehen als `t...` (`aprs_wx_format.cpp`, `have_temp`).
- **Positionsrahmen auf LoRa:** `/T=` und `/O=` entfallen bei genau 0,0 °C (`loop_functions.cpp:5803-5812`, `temp != 0`). Ein DS18B20 misst in 0,0625-°C-Schritten und liefert genau 0,0.
- **Ursache:** 0,0 dient als Zeichen für „kein Wert“; `node_temp` und `node_temp2` starten mit 0,0 (`esp32_main.cpp:2205-2206`).
- **Jetzt:** Ob ein Wert da ist, entscheidet der Sensorzustand (eingeschaltet und gefunden). Fehlt der Sensor, übergibt der Aufrufer `NAN`; die Formatierer lassen `NAN` weg (wie POS-NAN-01). 0,0 °C geht als `t032` und `/T=0.0`.
- **Regressionstests, rot auf dem heutigen Code:**
  - Bericht mit 0,0 °C und gültigem Sensor enthält `t032`.
  - Positionsrahmen mit 0,0 °C enthält `/T=0.0`; mit `/O=` ebenso.
  - Bericht ohne Temperatursensor enthält `t...`, Positionsrahmen ohne Sensor kein `/T=`.
- **Prüfen, nicht vermuten:** Gleiche Stelle in der Telemetrie (`T#`) und in der Anzeige auf Display und Web. Wo 0,0 als „fehlt“ gilt, ebenso beheben und testen.

---

## Umsetzung mit `/orchestrate-waves`

### Wellen

| Welle | Inhalt                                                                                                   | Dateien (exklusiv)                                                                                                                                                                                                                                                                                                                                                                                                                           | Abnahme                                                                                                                            |
| ----- | -------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| 1     | B.8 0-°C-Fehler                                                                                          | `src/aprs_wx_format.cpp/.h`, `src/aprs_is_client.cpp` (Werte übergeben), `src/loop_functions.cpp` (`/T=` `/O=`), Sensorzustand-Helfer, `test/test_aprs_wx_format`, Positionsrahmen-Tests                                                                                                                                                                                                                                                     | Regressionstests rot vorher, grün nachher; Mutation (Bedingung zurück auf `!= 0`) macht sie rot                                    |
| 2     | B.5 Einstellung, Befehl, Bericht aus der Auswahl; B.7 Prüfung mit Grund; B.6 Vorschau-Builder und `last` | `src/aprs_is_client.cpp/.h`, `src/aprs_wx_format.*`, neu `src/aprs_wx_fields.h` (Parser, host-pure), neu `src/aprs_wx_refuse.h`, `src/meshcom_settings.h`, `src/settings_schema.*`, `src/config_json.h`, `src/command_functions.cpp`, `src/web_functions/web_setup.cpp` (aprswx `why`, aprswxfields), `src/web_functions/web_nodefunctioncalls.cpp` (sendaprswx `why`), `src/web_functions/web_functions.cpp` (`/aprswxpreview`), neue Tests | Standard erzeugt byte-gleich den heutigen Bericht (Golden); je Ablehnung ein Host-Test; Vorschau-Zeile gleich der gesendeten Zeile |
| 3     | Teil A                                                                                                   | `src/web_functions/web_page_setup.cpp` (Karten External Interfaces, Web login, IP network, KISS), `mc.js` (RA- und WP-Block, `ra_st`/`wp_st` weg, Platzhalter), Tests `tools/webgui_rm_test.js`, `tools/webgui_settings_test.js`, `tools/webgui_login_test.js`, `tools/tests/test_web_setup_grid.py`                                                                                                                                         | Browser 1280 und 390 px, hell und dunkel; RAK ohne Net Console und KISS ohne leere Zeilen                                          |
| 4     | Teil B Web: B.3, B.4, Konfigurator, Vorschau                                                             | `src/web_functions/web_page_setup.cpp` (Karten herauslösen: `webTelemetryCard()`, `webAprsWxCard()`), `src/web_functions/web_page_wx.cpp`, `mc.js` (neuer APRSWX-Block, TELE-JS unverändert), Tests `tools/webgui_telemetry_test.js`, neu `tools/webgui_aprswx_test.js`, `tools/tests/test_wx_web_site.py`, `tools/webgui_cards_test.js`                                                                                                     | Browser wie Welle 3; Konfigurator-Bedienung mit Tastatur; Vorschau aktualisiert sich nach dem Häkchen                              |
| 5     | Bench und Doku                                                                                           | —                                                                                                                                                                                                                                                                                                                                                                                                                                            | siehe „Abnahme auf dem Bench“                                                                                                      |

- **Reihenfolge:** 1, dann 2 (beide in `aprs_wx_format` und `aprs_is_client`), dann 3, dann 4 (beide in `web_page_setup.cpp` und `mc.js`). Welle 3 kann parallel zu 2 laufen, sie teilt keine Datei mit ihr.
- **Generiert, gehört dem Orchestrator:** `src/web_functions/web_assets.h` (nach jeder Web-Welle neu erzeugen), `test/golden/native/variant-ini-effective.json` falls nötig, `docs/test-suite-inventory.md`.
- **Neue Einstellung:** prüfen, ob `node_aprswxfld` eine neue Version der Einstellungsstruktur braucht. Sie darf es nicht: ein Update darf keine Einstellungen löschen. Wenn doch, stoppen und den Betreiber fragen.
- **Größe:** RAK-Flash steht bei 88,4 %. Teil A und B.3 landen auch im RAK-Build; vorher und nachher messen. B.4 ist nur ESP32.

### Abnahme auf dem Bench (Welle 5)

- **Knoten:** DK5EN-1 (Heltec V3) für Teil A und B; DK5EN-90 (RAK4631) für Teil A und B.3; DK5EN-92 (T-Beam) Sichtprüfung.
- **APRS-IS:** DK5EN-1 mit WX-Rufzeichen DK5EN-13, Intervall 5 min, einige Berichte, danach `--aprswx off`. Vorher prüfen, dass DK5EN-13 nirgends sonst vergeben ist. Den Passcode trägt der Betreiber selbst ein; der Agent liest, setzt oder loggt ihn nie.
- **Prüfpunkte:**
  - Vorschau gleich der gesendeten Zeile im Log `[APRS-IS]`, und der Bericht erscheint auf aprs.fi unter DK5EN-13.
  - Jede Ablehnung aus B.7 einmal im Web ausgelöst, Text wie in der Tabelle.
  - Standard-Auswahl: Bericht byte-gleich zum Bericht vor dem Update (gleiche Werte vorausgesetzt).
  - Teil A: Passwort setzen, `*****` erscheint; Clear, „New password“ erscheint; Sperrmeldung nach falschen Versuchen in `ra_msg`.
- **Bench-Regeln:** Identity Guard vor jedem Test, höchstens 2 dBm, keine Broadcasts, DK5EN-98 nicht anfassen.

### Gate

- Je Welle: `tools/regression.sh --changed`, Advisor-Pass, Commit auf `fork-dev`.
- Am Ende: `tools/regression.sh --stage 1,2` und die Builds aller Default-Envs; dann Release nach `/release-firmware`.
- Doku je Welle: `docs/RESUME.md`, `docs/BACKLOG.md` (neue Zeilen für Teil A, Teil B und den 0-°C-Fehler), Release Notes und Journal am Ende.

## Was nicht geprüft ist

- **Alles aus dem Code gelesen:** Für dieses Konzept wurde nichts gebaut und kein Bericht gesendet.
- **Layout:** Die Skizzen sind nicht im Browser gerendert.
- **Innen/Außen:** Dass der Bericht immer den Hauptsensor nimmt, ist aus `aprs_is_client.cpp` abgeleitet, nicht auf einem Knoten mit zwei Sensoren beobachtet.
- **aprs.fi:** Wie aprs.fi leere Pflichtfelder (`...`) anzeigt, ist nicht geprüft.
