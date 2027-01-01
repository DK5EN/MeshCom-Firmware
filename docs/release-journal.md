# Release Journal: MeshCom Firmware v4.42a

Firmware `4.42a`, `FLASH_VERSION 20270101`, `FLASH_STRUCT_VERSION 20260724` (`src/configuration_global.h`).
Ältere Einträge bis `v4.41a.12.20` stehen im Archivzweig
[`fork-dev`](https://github.com/DK5EN/MeshCom-Firmware/blob/fork-dev/docs/release-journal.md).
Das `release.md` im Wurzelverzeichnis gehört upstream und wird nicht angefasst.

---

## Release v4.42a.01.01 (Freitag, 2027-01-01)

Gebaut von GitHub CI (`MeshCom CI`, Tag `v4.42a.01.01`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`) aus `2027-dev`. Basis ist das offizielle `v4.42a` vom 2026-12-31 (`ed33c6181`). Der Bau lief um den Jahreswechsel, Ablauf ohne Update deshalb je nach Board am 2027-03-31 oder 2027-04-01.

**Der Fork zieht auf die offizielle Version 4.42a nach. Die Firmware arbeitet wie `v4.41a.12.28`, neu sind nur Versionsnummer und Handbücher.** `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

### Vor dem Update beachten

- **Gateways:** Zeigt der Knoten länger als 10 Minuten „no response yet“, nimmt sein Server die Version 4.42 eventuell noch nicht an. Dann beim MeshCom-Team melden oder vorerst `v4.41a.12.28` nutzen.

### Neu

- **Version:** Startbild, Web-Seite und Funkrahmen nennen 4.42a. Auto Update ordnet sie über jedem 4.41-Release ein, auch über den Jahreswechsel.
- **Handbücher (#1467):** gegen den Code korrigiert, mit Antworten auf häufige Fragen. Die Kapitel zur Vertiefung gibt es jetzt auch auf Englisch in `docs/handbook/`.
- **Safeboot-Images** liegen nicht mehr im Git, sie entstehen bei jedem Bau (`8f24be535`).
- **Werkzeug:** `variant_macros_effective.py` erfasst die nRF52-Boards wieder. Es ließ bei `-include` den Dateinamen im Aufruf stehen.

### Upstream

- **Alle 107 gemergten PRs** stehen im offiziellen `v4.42a`, zuletzt #1460, #1462, #1467 und #1470.

### Was für dieses Release auf Hardware geprüft wurde

- Nichts.

### Was ausdrücklich NICHT geprüft wurde

- Freier Speicher im Leerlauf auf dem T-Beam, wie schon bei `v4.41a.12.28`.
- Nachbarberichte mit RSSI zwischen zwei Knoten und ihr Weg über Gateway und Server bis MeshMap.
- Auto Update von `v4.41a.12.28` auf dieses Release.
- Die Anmeldung eines eigenen Gateways mit 4.42a an den Servern. Auf der Karte waren am 2027-01-01 mindestens sechs fremde Gateways mit 4.42a am Server aktiv.

---

## Release v4.41a.12.28 (Montag, 2026-12-28)

Gebaut von GitHub CI (`MeshCom CI`, Tag `v4.41a.12.28`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`) aus `2027-dev`. Basis ist das offizielle `v4.41a.12.24` plus `upstream/dev` bis `dbd8d0656`, unverändert gegenüber `v4.41a.12.27`. Ablauf ohne Update am 2027-03-28.

**Neu gegenüber `v4.41a.12.27`: Nachbarberichte (`HN`) tragen RSSI und SNR, und Gateways laden empfangene Berichte zum Server hoch.** `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

### Vor dem Update beachten

- **Ältere Knoten:** Firmware bis `v4.41a.12.27` verwirft einen Bericht mit RSSI als Ganzes. Nachrichten, Positionen und Weiterleitung sind nicht betroffen.
- **Server:** Sie geben die Berichte erst weiter, wenn MeshCom-Reflector #44 gemergt und installiert ist.

### Nachbarberichte (DEF-HN)

- **Format:** Ein Eintrag ist jetzt `CALL,rssi,snr`, der RSSI ohne Minuszeichen. Ohne bekannten RSSI bleibt es bei `CALL,snr`. Gelesen werden beide Formen.
- **Grenzen:** Lauter als -10 dBm geht der Eintrag ohne RSSI hinaus, ein SNR über 20 als 20. Sonst würde der Server den ganzen Bericht ablehnen.
- **Upload:** Ein Gateway mit lebender Serververbindung gibt empfangene Berichte unverändert weiter. In `v4.41a.12.27` war das noch abgeschaltet.
- **Länge:** 3 bis 4 Byte mehr je Eintrag, höchstens 32 je Bericht.
- **MeshCom 5:** Die Kopie hat kein Feld für den RSSI und lässt ihn weg.

### Web-Seite

- **Geplante Installation:** Auf „notify“ sind Plan und Hinweis auf Einstellungen und Info-Seite ausgeblendet.

### Upstream

- **PR #1462** ist gemergt (2026-12-28), noch in keinem offiziellen Release. Er enthält neun Punkte, darunter beide Themen dieses Releases.

### Was für dieses Release auf Hardware geprüft wurde

- Nichts Neues auf unserem Bench.
- Die Oszillator-Erkennung des EoRa-S3-400TB lief mit `v4.41a.12.27` auf dem Board eines Besitzers und wählte den Quarz (2026-12-27). Lange Pakete dieses Boards kommen weiter beschädigt an, wahrscheinlich ein Defekt des Boards.

### Was ausdrücklich NICHT geprüft wurde

- Nachbarberichte mit RSSI zwischen zwei Knoten und ihr Weg über Gateway und Server bis MeshMap.
- Die Seiten auf „notify“ auf einem Gerät.
- Freier Speicher im Leerlauf auf dem T-Beam.
- Auto Update von `v4.41a.12.27` auf dieses Release.

---

## Release v4.41a.12.27 (Sonntag, 2026-12-27)

Gebaut von GitHub CI (`MeshCom CI`, Tag `v4.41a.12.27`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`) aus `2027-dev`. Basis ist das offizielle `v4.41a.12.24` plus `upstream/dev` bis `dbd8d0656` mit unserem PR #1460. Ablauf ohne Update am 2027-03-27.

**Neu gegenüber `v4.41a.12.26`: Auto Update findet auf Boards ohne PSRAM wieder neue Versionen, und der EoRa-S3-400TB erkennt den Oszillator seines Funkmoduls.** `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

### Vor dem Update beachten

- **`tls -9984` auf der Info-Seite (AU-CA-01):** Betroffene Knoten brauchen dieses Update einmal von Hand, mit dem Web-Flasher oder über „Reboot into OTA Updater“.
- **EoRa-S3-400TB (EORA-TX-01):** Nach dem Update Senden und Empfang prüfen. `--radioosc tcxo` stellt bis zum nächsten Neustart den alten Modus ein, dauerhaft hilft `v4.41a.12.26`.
- **INA226:** Wer `--ina226 off` gesetzt hatte, setzt den Befehl einmal neu.

### Auto Update

- **Neues Zertifikat von GitHub (AU-CA-01):** `api.github.com` wechselte am 2026-12-26 von Sectigo zu Let's Encrypt. Beide Wurzeln gelten jetzt schon im ersten Versuch.

### Funk und Nachrichten

- **EoRa-S3-400TB erkennt Quarz oder TCXO bei jedem Start (EORA-TX-01).** Neue Log-Zeilen `radio.osc`, neuer Befehl `--radioosc`. Ob der falsche Modus die beschädigten Pakete von IW1QNQ-11 verursacht, ist nicht bewiesen. Hintergrund: [rca-eora-tx-01-20261226.md](rca-eora-tx-01-20261226.md).
- **Lange Texte von einem Postfach-Knoten erscheinen wieder als ein Text (LT-STORE-01),** im Web und auf dem T-Deck, auch mit älteren Postfach-Knoten.
- **Ein Gateway sendet die Wiederholung eines Server-Postfachs auf LoRa,** auch wenn die Nachricht vom eigenen Rufzeichen stammt.
- **Zweite Aussendung:** Aus der Zustellung eines Postfach-Knotens wird kein Weg mehr gelernt (MC5-ROUTE-02).
- **`--stor` entfällt.** Der Server hat die Ankündigung nie ausgewertet. Das Feld `node_stor` bleibt ohne Funktion in den Einstellungen.

### Gateway und Nachbarschaft

- **Eigene Telemetrie geht über LoRa, solange der Server schweigt (GW-TELE-01).**
- **Server in den Niederlanden:** Die Einstellung für das Internet hat jetzt Adressen (#1459).
- **Ein abgelaufener Nachbarschaftsbericht bleibt nach 45 Tagen Laufzeit abgelaufen (NBR-WRAP-01).**
- **Die eigene Zeile der Nachbarschaftsseite folgt den Einstellungen (NBR-OWNROW-01).**
- **Zurückgehalten:** Der Upload empfangener Nachbarschaftsberichte (`HN`) zum Server ist gebaut, aber ausgeschaltet (`HN_UPLOAD` 0, DEF-HN). Es fehlen der Test am Prüfstand und neue Server.

### Anzeige, Boards und Schnittstellen

- **`--rotate` dreht das OLED** auf T-Beam, T-Beam SX1262 und SX1268, T-Beam Supreme und T3-S3 (#1458, #1461). Auf diesen Boards läuft der Bus zum Display jetzt mit 100 statt 400 kHz.
- **T-Deck:** gespeicherte Positionen überstehen ein unvollständiges Laden (TD-POSDAT-01), das Symbolmenü zeigt „Car“ (TD-SYM-01).
- **`--ina226 off` übersteht einen Neustart (INA226-01).**
- **EXTUDP rundet Positionen auf 4 Nachkommastellen (EXTUDP-ROUND-01).**

### Was für dieses Release auf Hardware geprüft wurde

- Heltec V3: Die Update-Prüfung schlägt mit der alten Firmware fehl und findet mit der neuen das Release (2026-12-26).
- Heltec V3 und T-Deck Plus: kein falscher Weg nach der Zustellung durch einen Postfach-Knoten (2026-12-25).

### Was ausdrücklich NICHT geprüft wurde

- Die Oszillator-Erkennung auf einem EoRa-S3-400TB.
- `--rotate` auf den OLED-Boards.
- Der freie Speicher im Leerlauf auf dem T-Beam, für dieses Release ausgelassen.
- Die Adressen des niederländischen Servers von einem Anschluss ohne HAMNET.
- Alle Boards, die nicht auf unserer Bank liegen, und der Stromverbrauch.

---

## Release v4.41a.12.26 (Samstag, 2026-12-26)

Erstes Release aus dem Zweig `2027-dev`. Gebaut am 2026-12-25 von GitHub CI (`MeshCom CI`, Tag `v4.41a.12.26`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`). Basis ist das offizielle `v4.41a.12.24` in der Fassung vom 2026-12-25 (`24d63304`), das unsere PRs #1453 und #1454 schon enthält. Ablauf ohne Update am 2027-03-25.

**Neu gegenüber `v4.41a.12.25`: T-Beam und T-LoRa V2.1 senden wieder mit bis zu 20 dBm, ein Telefon kann den Serververkehr eines Gateways übernehmen, und das OLED zeigt den Stand der eigenen Nachricht.** `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

### Funk

- **SX127x-Boards nehmen 2 bis 17 und 20 dBm an (TXP-SX127-02).** 18 und 19 werden abgelehnt, die Vorgabe ist wieder 20. Ein gespeicherter Wert 18 oder 19 wird zu 17.
  - Werte unter 2 dBm gingen an den anderen Ausgang des Chips und werden abgelehnt. Unter dem kleinsten Wert speichert jetzt jedes Board seinen kleinsten Wert.

### Gateway

- **Gateway über das Telefon (`--gwphone`, ab Werk aus):** Das Telefon reicht die UDP-Pakete eines Knotens ohne eigenes Netz weiter. Auf allen ESP32-Boards, T114, T-Echo und FakeTec, nicht auf dem RAK4631. Die App kann es noch nicht. Hintergrund: [phone-gateway-app.md](phone-gateway-app.md).

### Anzeige und Töne

- **Stand der eigenen Nachricht auf dem OLED:** gehört, quittiert, gescheitert. Ein dunkles Display bleibt dunkel. Nicht auf dem RAK4631.
- **`--beep dm|group|alarm`:** ein Schalter und eine Melodie je Art. Die Vorgaben klingen wie bisher.
- **Setup-Seite der E22-Boards:** Hinweis, dass die Sendeleistung den Funkchip ansteuert und nicht die Leistung an der Antenne ist.

### GPS

- **Ein Empfänger mit falschem Datum liefert wieder seine Position (#1451).** Datum und Uhrzeit von ihm bleiben unbeachtet.

### Update-Modus (Safeboot)

- **Die Suche nach dem Heimnetz bremst das eigene Netz nicht mehr.** Sie läuft alle 20 s und pausiert, solange ein Upload läuft oder die Update-Seite offen ist. Vorher dauerte ein Upload vom Telefon 202 s statt 19 s (Heltec V3).
- **Portalseite:** Das Telefon öffnet die Update-Seite von selbst, auf iOS über Safari.
- Der neue Update-Modus kommt nur mit dem Web-Flasher oder über USB auf den Knoten, nicht mit Auto Update.

### Telefon-App

- **`--getset <Thema>`:** zehn Themen der Einstellungen als JSON, ein oder zwei Pakete zu höchstens 244 Byte. Hintergrund: [app-registers.md](app-registers.md).

### Größe

- **ESP32-Images rund 28 KB kleiner, 6 KB mehr statischer RAM frei.** Weggelassen sind TLS-Server, Tabelle der Fehlernamen und Core Dump von ESP-IDF. T-Beam SX1262 und SX1268 passen wieder mit Abstand in den Update-Bereich.

### Entwicklung

- **Neuer Zweig `2027-dev`:** offizieller Stand, unsere offenen Änderungen und eine Schicht Werkzeuge, Tests und Dokumente. Tests, die gegen Kopien von altem Code verglichen haben, prüfen jetzt feste Sollwerte. `fork-dev` bleibt als Archiv lesbar.

### Was für dieses Release auf Hardware geprüft wurde

- T-Beam: Sendeleistung 2, 17 und 20 dBm (2026-12-25).
- Heltec V3: `--getset` über Bluetooth (2026-12-25).
- Update-Modus über das Heimnetz: Heltec V3 37 s, T-Beam 43 s; Portalseite auf einem iPhone (2026-12-25).

### Was ausdrücklich NICHT geprüft wurde

- Upload vom Telefon mit dem neuen Update-Modus, Android.
- Gateway über das Telefon mit der echten App.
- Alle Boards, die nicht auf unserer Bank liegen.
- Stromverbrauch.

---

## Release v4.41a.12.25 (Freitag, 2026-12-25)

Testversion, geschnitten auf `fork-dev`. Gebaut wird von GitHub CI (`MeshCom CI`, Tag `v4.41a.12.25`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`). Basis ist das offizielle `v4.41a.12.24`. Ablauf ohne Update am 2027-03-25.

**Neu gegenüber `v4.41a.12.21`: viele Befehle lehnen falsche Eingaben jetzt ab statt sie still zu übernehmen, und mehrere Fehler bei Funk, Werksreset und Zeit sind behoben.** `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

### Vor dem Update beachten

- **Knoten mit `--lowpower on`:** WLAN, Display, GPS und die normalen Positionsabstände kommen nach dem Update zurück, denn `--lowpower` schaltet sie nicht mehr ab (POWER-SAVE-01). Wer sie aus haben will, setzt es einzeln:
  - `--wifi off` (nur ESP32), `--display off` und `--gps off`. Beim RAK4631 mit Ethernet zusätzlich `--gateway off`, `--webserver off` und `--extudp off`, je nach Nutzung.
  - Der Heltec V3 schläft zwischen den Paketen nur, wenn WLAN und GPS aus sind.
- **Sendeleistung auf T-Beam und T-LoRa V2.1:** Das Maximum ist jetzt 17 dBm statt 20 dBm. Knoten, die auf dem Standardwert 20 dBm liefen, senden 3 dB schwächer (TXP-SX127-01).
- **`--cleanflash` löscht alles:** auch WLAN, Passwörter, gesperrte Rufzeichen, Einstellungen des Nachrichtenspeichers und Bluetooth-Kopplungen. Der Knoten muss danach vor Ort neu eingerichtet werden. Nur die Nachrichtenzähler bleiben.
- **Log-Zeilen haben ein neues Format:** `~1 <Laufzeit> <Nummer> <Stufe> <Bereich>.<Ereignis> name=wert`. Wer Logs mit eigenen Werkzeugen liest, muss sie anpassen (LOG-FORMAT-01).
- **Mehr Sendezeit bei eingeschaltetem Track:** Zusätzlich geht mindestens alle 5 Minuten eine normale Position ins Mesh.
- **Fernschalter (`{mcp}`):** Die ersten 5 Zeichen des Passworts müssen in der richtigen Reihenfolge stimmen, bei kürzerem Passwort das ganze. Nachricht und Knoten brauchen ein Passwort.
- **Löschen mit `none`:** `--setownip off` und Ähnliches löscht nichts mehr. `--passwd`, `--webpwd`, `--setssid` und `--setpwd` werden nur durch `none` in Kleinschreibung geleert.

### Funk und Nachrichten

- **Eigene Nachrichten bei belegtem Kanal:** Sie werden weiter wiederholt und laufen ab. Vorher nahm der Knoten nach 16 unbeantworteten Nachrichten bis zum Neustart keine neue an.
- **Verdrängte eigene Nachricht:** Ist der Sendepuffer voll, meldet der Knoten den Verlust: eine Direktnachricht als gescheitert, eine Gruppennachricht mit QTA.
- **Leere Nachrichten** werden abgelehnt.
- **Quittungen:** Eine Nachricht, die nur `:ack` oder `:rej` zitiert, bleibt eine Nachricht.
- **Position bei Track:** Die bisherige Kopie ging in einem Format hinaus, das MeshCom-Knoten verwerfen. Für Länder ohne LoRa-APRS-Frequenz geht nur die Mesh-Position hinaus.
- **Fehlgeschlagene Sendung:** Schlägt ein Sendestart oder der Wechsel auf die Track-Frequenz fehl, kehrt der Knoten zur Mesh-Frequenz zurück und der Puffer bleibt frei.
- **SX127x-Boards bei 868 und 915 MHz:** Frequenzeinstellungen wirken sofort, nicht erst nach einem Neustart. Ein Track-Paket bei 915 MHz macht den Knoten nicht mehr taub.
- **Fernschalter nur für die Empfänger:** Eine `{MCP}`-Nachricht an eine andere Station schaltet nicht mehr die Ausgänge jedes Knotens, der sie hört (MCP-ADDR-01).
- **Gateway ohne Server:** Antwortet der Server länger als 65 s nicht, verhält sich das Gateway wie ein normaler Knoten. Es quittiert nichts mehr, meldet dem eigenen Telefon nicht "im Gateway" und leitet auch Nachrichten an `WLNK-1` und `APRS2SOTA` weiter. Texte hält es weiterhin für den Server bereit (P-0516).
- **T-LoRa V2.1 im TRACK-Modus:** Das Board kann kein LoRa-APRS senden. Position und Telemetrie gehen deshalb über das Mesh, statt verloren zu gehen. `--sendtrack` nennt jetzt den richtigen Grund.
- **Hängende LoRa-APRS-Sendung (ESP32):** Nach dem Abbruch arbeitet der Knoten wieder als Relais. Vorher lehnte er jedes Weiterleiten ab, bis er selbst wieder etwas sendete.
- **Ping bei Track:** Ein Knoten im TRACK-Modus antwortet auf Pings. Eigene Pings sendet er dort weiterhin nicht (P-0546).

### Gateway

- **Lange Nachrichten kommen vollständig beim Server an (WIRE-07).**
  - Ursache: Das Gateway kürzte jeden Upload auf 255 Byte. Ab 224 Byte auf Funk fehlte die Prüfsumme, und der Server verwarf
    die Nachricht. Betroffen waren lange Texte, die schon über mehrere Knoten gelaufen waren.
  - Jetzt: Uploads bis 291 Byte gehen ungekürzt hinaus, auch nach einem Serverausfall. Geprüft am Heltec V3 mit 230 und
    249 Byte (2026-12-24).

### Strom sparen

- **`--lowpower on|off` wirkt nur noch auf den Prozessor (POWER-SAVE-01):**
  - Boards mit ESP32-S3 laufen sofort mit 80 MHz, während eines Updates mit vollem Takt. T-Deck und T-Deck Plus behalten ihren Takt.
  - Ältere ESP32-Boards wie T-Beam und T-LoRa V2.1 brauchen dafür einen Neustart. Während eines Updates laufen sie dann mit 160 MHz.
  - Einige Boards schlafen zusätzlich zwischen den Paketen: Heltec V3, Wireless Stick V3, Wireless Paper, E22 mit ESP32-S3, T-LoRa V2.1 und T-Beam. Taste, Konsole und Funk wecken sie.
  - Eingeschaltetes WLAN oder GPS, ein verbundenes Telefon, Windsensor oder serielle Sensoren verhindern den Schlaf. T-LoRa V2.1 und T-Beam schlafen nur, wenn auch Bluetooth aus ist.
  - Boards, deren USB-Anschluss direkt am Prozessor hängt (zum Beispiel Heltec V4 und die T-Decks), schlafen nicht zwischen den Paketen. Der Schlaf würde ihre USB-Konsole trennen.
  - RAK4631, T114 und T-Echo schlafen ohnehin zwischen den Aufgaben. Dort antwortet der Befehl, dass es nichts zu schalten gibt.
- **Heltec V3 mit `--lowpower on`:** Ab etwa 25 Tagen Laufzeit schlief der Knoten für weitere 25 Tage nicht mehr. Das ist behoben.
- **Bluetooth abschalten:** `--ble on|off` gilt jetzt auf jedem Board, bleibt über den Neustart und steht auf der Setup-Seite.
  - Nach jedem Neustart läuft Bluetooth trotzdem 5 Minuten, mit verbundenem Telefon länger.
  - Würde kein Zugang über Bluetooth oder Netzwerk bleiben, lehnen `--ble off` und `--wifi off` ab und nennen den Befehl zum Bestätigen: `--ble off confirm` oder `--wifi off confirm`.
- **`--gps off` schaltet das Modul ab, wo das Board es kann,** und antwortet, was passiert ist: aus, im Schlaf oder läuft weiter.
  - T-Beam und T-Deck Pro trennen die Versorgung. T-Echo und T-Beam Supreme versetzen das Modul in den Schlaf.
  - Auf den übrigen Boards schläft ein u-blox-Modul, auch wieder nach einem Neustart. Ein L76K läuft dort weiter, weil sein Protokoll keinen Schlafbefehl nennt.
  - Der T-Deck Pro übernimmt beim Start die gespeicherte GPS-Einstellung. Vorher stand GPS nach jedem Start auf aus. Die GPS-Seite zeigt nur Werte, solange GPS eingeschaltet ist.
- **Heltec V4.3:** `--rxamp off` führt den Empfang am Verstärker vorbei und spart etwa 8 mA (Angabe anderer Projekte, nicht selbst gemessen). Schwache Stationen hört der Knoten dann schlechter. Der Schalter steht nur bei diesem Board auf der Setup-Seite.
- **Ausgeschaltetes Display schläft wirklich:** Vorher zeigten OLED-Displays nur ein schwarzes Bild und liefen weiter. Nachricht, Ping, Taste und `--display on` wecken es.
- **Taste bei `--display off`:** Der erste Druck weckt das Display für 30 s, danach geht es wieder aus. Vorher blieb es auf den meisten Boards an.
- **T5 e-Paper und T-Deck Pro:** `--display off` schaltet auch die Beleuchtung aus. Der T-Deck Pro erneuert sein Bild dann nicht mehr.
- **T-Deck mit Hintergrundlicht-Sperre:** `--display off` schaltet das Display trotz Sperre aus.
- **RAK4631, T114 und T-Echo:** Der Prozessor nutzt seinen sparsameren Spannungswandler. Wie viel das spart, ist nicht gemessen.
- **Heltec V4.3 (868/915 MHz):** Der Pin, der zwischen Sende- und Empfangsverstärker umschaltet, wurde nie gesetzt. Jetzt erkennt die Firmware V4.2 und V4.3 beim Start und steuert beide richtig an. Nicht auf einem Gerät geprüft.

### Befehle, App und Web-Oberfläche

- **Ablehnungen kommen am Telefon an:** Die Antwort steht auf der Konsole und geht zusätzlich ans Telefon. Die offizielle Telefon-App zeigt diese Antworten derzeit nicht an.
- **Sofort senden:** `--sendpos`, `--sendtele`, `--sendtrack` und `--sendhey` senden höchstens alle 30 s und sagen, wenn nichts gesendet wurde. Das automatische Senden bleibt unverändert.
- **Fernwartung:** Wurde nichts gesendet, antwortet der Knoten mit `err wait` statt `ok sent`. Nach zwei unbeantworteten Befehlen gleicht der Absender vor dem nächsten den Zähler ab. Der Befehl geht dann bis zu 171 s später hinaus.
- **IP-Adresse, Maske, Gateway und DNS** werden geprüft. Eine abgelehnte Adresse bricht auch den anstehenden Neustart ab.
- **Konfigurations-Import:** Eine ungültige Adresse aus einer alten Sicherung wird geleert und gemeldet, der Rest wird übernommen. Eine alte zu hohe Sendeleistung wird auf das Maximum gesetzt.
- **Konfigurations-Export:** Der Warnhinweis nennt jetzt alle Kennwörter in der Datei, auch das Knoten-Passwort für Konsole und Fernwartung.
- **Sendeleistung 0 dBm und darunter** wird auf allen Boards abgelehnt. Ein gespeicherter Wert von -9 bis 0 wird zu 1 dBm (TXP-MIN-01).
- **Zahlen:** `nan` und `inf` werden abgelehnt.
- **Zu lange Eingaben** werden abgelehnt statt gekürzt: eigenes Rufzeichen, Web-Passwort und Befehle über 99 Zeichen in einer Befehlszeile.
- **`off` als Zusatz** wird bei `--cleanflash`, `--reboot`, `--deepsleep`, `--ota-update`, `--all` und `--msg` abgelehnt und löst nichts mehr aus.
- **Mehrere Befehle in einer Zeile:** Ein neuer Befehl beginnt nur nach Leerzeichen, `--` und Buchstabe. Ein Passwort mit `--` wird nicht mehr abgeschnitten (CMD-SPLIT-01).
- **GPS-Schalter `--setublox` und `--setl76k`** nehmen nur `on` und `off`, in jeder Schreibweise.
- **Ausgänge:** `--setio clear` schaltet sie sofort ab.
- **Tastenpin:** Beim Einstellen eines Pins, der den Knoten nicht aus dem Tiefschlaf wecken kann, kommt ein Hinweis.
- **Netzkonsole:** `--lora` und `--showi2c` antworten auch dort.
- **Gruppen in der Web-Oberfläche:** Ein Fehler beim Speichern wird gemeldet und die falsche Gruppe genannt.
- **WLAN-Schalter:** `--wifi on|off` gilt jetzt auf jedem ESP32-Board, bleibt über den Neustart und steht auf der Setup-Seite (WIFI-OFF-01).
- **`--cleanflash`** schickt seine Warnung noch vor dem Neustart ans Telefon.
- **Passwort und Fernwartung:** Die App erfährt, warum `--passwd` abgelehnt wurde und welches Passwort für `--remotemgmt on` fehlt (P-0550, P-0549).
- **Hilfetext** zu `--passwd` berichtigt.

### Netzwerk, Bluetooth und Sensoren

- **Bluetooth:** Eine Verbindung ohne App-Anmeldung wird nach 60 s getrennt. Ein angemeldetes Telefon darf beliebig lange still sein (P-0404).
- **Bluetooth auf ESP32:** Ein geschriebener Wert lässt sich nicht mehr zurücklesen.
- **WLAN nur für die Update-Suche:** Der Knoten übernimmt seine IP-Adresse und holt die Zeit per NTP. AppLink allein startet jetzt ebenfalls das WLAN (P-0489).
- **Externer UDP-Empfänger:** Auf ESP32 sind auch Namen und kurze Ziele möglich, höchstens 39 Zeichen. nRF52 braucht eine IP-Adresse. Eine abgelehnte Eingabe lässt das alte Ziel bestehen (#1252).
- **Externer UDP auf nRF52:** `--extudp on` öffnet den Anschluss sofort.
- **Sensorwerte außerhalb des Messbereichs** von BMP280, BME280, BME680 und BMP390 gelten als nicht gemessen. Bei verworfener Temperatur gilt das auch für die Feuchte (P-0547).
- **T-ETH Elite:** Der Ethernet-Start belegt nicht mehr die Leitung, mit der der LoRa-Chip "beschäftigt" meldet (P-0469).

### Zeit, Stabilität und Geräte

- **Zeit aus dem Netz:** Ein Sprung nach vorn um mehr als 10 Minuten braucht zwei übereinstimmende Zeit-Baken.
- **NTP:** Nur eine Antwort auf die eigene Anfrage wird übernommen.
- **Uhrenbaustein ohne gültige Zeit** hält die Zeit aus dem Mesh nicht mehr auf.
- **Werksreset** leert jetzt jeden Speicherbereich, siehe oben.
- **nRF52, Hänger beim Nachrichtenzähler:** Nur noch eine Stelle schreibt ihn. Vorher konnte der Knoten hängen bleiben.
- **nRF52, Taste:** Kurze Klicks werden erkannt.
- **nRF52, OneWire:** Ein Pin über 7 bleibt nach dem Neustart erhalten (OW-PIN-01).
- **nRF52, Funkchip:** Startet er nicht, steht das im Log. Der Schlafmodus bleibt auf der Voreinstellung des Chips (NRF-IDLE-01).
- **ESP32-Anzeige:** Jede wartende Meldung wird gezeigt, nicht nur die letzte.
- **Setup-Seite:** Der erste Aufruf nach dem Start hält LoRa nicht mehr 0,4 bis 0,7 s auf (TDECK-LAG-01).
- **Positionstabelle im Web** passt auch bei großer Schrift, die Byte-Angabe zusätzlicher Werte stimmt.
- **T-Deck Pro, Setup:** Abstürze durch die Tastatur und ein Speicherleck beim Wechsel der Menüs sind behoben.
- **Serielle Eingabe:** Ein Rückschritt als letztes Zeichen vor Enter wirkt jetzt auch bei Befehlen mit `--`.
- **Alle T-Decks:** Setup-Felder, Schalter und das Senden laufen auf T-Deck, T-Deck Plus und T-Deck Pro durch denselben Code (`src/ui_common/ui_form.cpp`).
  - T-Deck und T-Deck Plus: Ein leeres Feld für N/S oder E/W behält den Buchstaben. Ein geleertes Gruppenfeld löscht die Gruppe.
  - T-Deck Pro: Ein geändertes Rufzeichen setzt auch das Kurzzeichen, danach startet das Gerät neu wie jedes andere Board. Ein falsches Rufzeichen verhindert nicht mehr, dass die übrigen Felder gespeichert werden. Eine Breite über 90 Grad wird abgelehnt. Ein Text, der mit `-` beginnt, wird gesendet und nicht mehr als Befehl ausgeführt.
  - T-Deck Pro: Ohne WLAN lässt sich der Access-Point nicht einschalten.
  - T-Deck Pro: Neuer Befehl `--mute on|off` wie auf den anderen T-Decks, er schaltet die Vibration ab.
  - **Speichern ohne Änderung ändert nichts mehr.** Vorher rundete das Setup die Zeitzone 5,75 auf 5,8, die Uhr ging danach 3 Minuten falsch. Eine Position mit mehr als vier Nachkommastellen wurde ebenfalls gerundet.
  - T-Deck und T-Deck Plus: Eine nicht gesetzte Höhe bleibt leer, vorher speicherte das Setup 1 m. Negative Höhen sind möglich.
  - Ohne WLAN zeigen und schalten alle T-Decks Web-Server und Access-Point gleich: aus.
  - Himmelsansicht, MHeard-Zeilen und GPS-Texte kommen jetzt aus einer Quelle, das Bild bleibt gleich.
- **Bestätigungsnummer im Text:** Die angehängte Nummer einer Direktnachricht (`{123`) erscheint auf keiner Anzeige mehr. Endet ein eigener Text auf `{` und ein bis fünf Ziffern, fehlt dieser Teil in der Anzeige, nicht in der gesendeten Nachricht.
- **T-Deck Pro und T5 E-Paper, GPS:** Beide Geräte nutzen denselben Treiber. Antwortet das GPS beim Start nicht, bleibt das Gerät beim Verlassen der GPS-Seite nicht mehr stehen. Auf dem T5 gehen Eingaben an der seriellen Konsole nicht mehr an das GPS.
- **nRF52-Boards, Ping im Log:** Die Zeile erscheint nach dem Senden und nennt das Ergebnis, jetzt immer und nicht nur mit eingeschalteter Info-Ausgabe.
- **T-Deck Pro, Bedienung:** Eine abgelehnte Nachricht behält ihren Text. Die WLAN-Liste blockiert die Tasten nicht mehr. Die Taste I liefert wieder ein I. Die Schalter für Web-Server und Access-Point zeigen den richtigen Zustand.
- **T5 E-Paper:** Der Funk-Testschirm sendet nur noch den eigenen Testtext und schaltet beim Verlassen auf Empfang zurück (T5-TEST-TX-01).
- **Logs:** Passwörter stehen nicht mehr in Log-Zeilen. Ein verworfener Frame schreibt eine Zeile.
- **Anzeigen aus upstream:** Panel-Schlaf für T-Connect Pro und Wireless Tracker, gespeicherte Drehung beim E290 (#1447, #1448, #1449).
- **T-Connect Pro und T-ETH Elite** bauen mit der 16-MB-Partitionstabelle. Früher geflashte Knoten behalten den kleinen Update-Bereich (#1442, #1445).

### Was für dieses Release auf Hardware geprüft wurde

- Lichtschlaf über zwei Stunden, 25.12.2026, WLAN, Bluetooth und GPS aus: Der Heltec V3 schlief 85 %, der T-Beam 90 % der Zeit. Alle 24 Direktnachrichten kamen im Schlaf an, kein Neustart.
- Bluetooth-Schalter an Heltec V3, T-Beam und RAK4631: 5 Minuten nach dem Neustart aus dem Scan verschwunden, mit `--ble on` wieder da. Ohne anderen Zugang lehnen die ESP32-Boards `--ble off` ohne `confirm` ab.
- `--gps off`: Der T-Beam trennt die Versorgung. Heltec V3 und RAK4631 melden, dass das Modul weiterläuft.
- Heltec V3 als Gateway: mit Server zwei Quittungen auf eine Gruppennachricht, ohne Server keine. Das Weiterleiten an `WLNK-1` und `APRS2SOTA` ist nur im Host-Test geprüft.
- Fernwartung Heltec V3 an RAK4631: `ok sent` und `err wait`, auch von einem Absender mit altem Stand. Nach zwei unbeantworteten Befehlen gleicht der Absender erst den Zähler ab. Bleibt der Abgleich stumm, geht der Befehl nach 171 s trotzdem hinaus.
- Netzkonsole am Heltec V3: sieben falsche Anmeldungen abgelehnt, drei richtige angenommen.
- RAK4631 mit Heltec V3, 24.12.2026: Ping an einen Knoten mit Track, vorher keine Antwort, jetzt nach 4 s.
- T-LoRa V2.1: WLAN nur für die Update-Suche, Fehler nachgestellt und behoben.
- T-LoRa V2.1 und RAK4631: Verbindung ohne Anmeldung nach etwa 60 s getrennt, mit Anmeldung nach 150 s und 80 s noch verbunden.
- T-Beam und RAK4631 über Bluetooth: abgelehnte Befehle werden beantwortet, ein geschriebener Befehl lässt sich nicht zurücklesen. Die `--cleanflash`-Warnung kommt am T-Beam 3 s nach dem Befehl an.
- T-Beam und RAK4631: `--cleanflash` und Wiederherstellen.
- RAK4631: 30 von 30 Schreibvorgängen des Zählers bei Zugriff aus zwei Tasks, 40 von 40 Klicks von 80 ms.
- T-Beam mit gesperrtem Sender: bei 868 MHz und Track nur Mesh-Positionen in der Warteschlange, bei EU8 beide Formate.
- T-Beam: ein `.local`-Name als UDP-Ziel übersteht den Neustart, Frames kommen an. RAK4631 mit Ethernet: IP funktioniert, ein Name wird abgelehnt.
- T-Deck Plus: alle Bildschirme, Speichern mit negativer und mit leerer Höhe. RAK4631 und Heltec V3: Schalter überstehen einen Neustart. RAK4631: Ping mit und ohne Antwort.
- T-Deck Plus und T-Beam: Start, WLAN, Uhr und unveränderte Einstellungen.
- Erste Setup-Seite nach dem Start, längste Pause: T-Beam 666 auf 67 ms, Heltec V3 407 auf 59 ms, T-Deck Plus 516 auf 81 ms.
- Befehlsumbau: gleiche Antworten auf drei Bench-Knoten.
- Web-Positionstabelle in Chrome geprüft.

### Was ausdrücklich NICHT geprüft wurde

- Stromverbrauch: auf keinem Board gemessen.
- Lichtschlaf auf Wireless Stick V3, Wireless Paper, E22, T-LoRa V2.1 und den T-Beams mit SX126x. Verstärker des Heltec V4.3.
- T-Deck Plus: ob das GPS-Modul bei `--gps off` wirklich schläft.
- T-Deck Pro und T5 E-Paper: kein Test am Gerät.
- Der 5-Minuten-Abstand der Position bei Track: nur Host-Test.
- Der fehlgeschlagene Frequenzwechsel.
- Sensorgrenzen mit einem wirklich defekten Sensor: nur Host-Test.
- AppLink allein und das Stromsparprofil beim WLAN-Start: nur Host-Tests.
- Ob der Bluetooth-Fix das trifft, was gemeldet wurde.
- Abgelehntes Rufzeichen über die Telefonverbindung.
- Uhrenbaustein mit leerer Batterie.
- Die Panel- und Drehungsänderungen aus upstream.
- T-ETH Elite: kein Board, auch die Korrektur der doppelt belegten Leitung ist ungeprüft. Externer UDP startet dort über Ethernet allein nicht.

---

## Release v4.41a.12.21 (Montag, 2026-12-21)

Geschnitten am 2026-12-20 auf `fork-dev`, datiert auf den 21., damit der Name nicht mit dem offiziellen Release vom 20. zusammenfällt. Gebaut wird von GitHub CI (`MeshCom CI`, Tag `v4.41a.12.21`, `MC_BUILD_TAG`, `MC_AU_DEV_CHANNEL`). `FLASH_VERSION` 20261221, `FLASH_STRUCT_VERSION` bleibt 20260724, die Einstellungen bleiben erhalten.

Früher Entwicklungsstand: Er bereitet die nächsten MeshCom-Schritte für Tests vor und ist nicht für den Alltag gedacht. Ablauf ohne Update am 2027-03-20.

Inhalt, neu gegenüber `v4.41a.12.19`:

- Zweite, kurze Aussendung nach jeder normalen, auf allen Boards außer dem T-ETH Elite. Andere Firmware beachtet sie nicht. Das Image enthält weitere Versuchsteile, die hier noch nicht beschrieben sind.
- Upstream bis `v4.41a.12.20` (#1438, #1439, #1440).
- nRF52-Boards erscheinen auf dem iPhone unter ihrem Rufzeichen (BLE-IOS-RAK-01): Rufzeichen zusätzlich als Herstellerdaten in der Scan-Antwort.
- Ein fehlgeschlagener Sensorwert überschreibt keinen guten mehr (APP-SENS-01), dazu CCS811, BMP280 und BMP390 korrigiert.
- Länder-Server als Auswahlliste (WEB-GWSRV-01), Setup- und Positionsseite auf dem Handy, lange Texte der Web-Oberfläche als nummerierte Teile.
- Größe: RAK4631 rund 40 KB kleiner. Klassische ESP32-Images ohne doppelte printf- und scanf-Teile der C-Bibliothek und ohne die Fehlersätze von mbedTLS; die `.autoupdate`-Dateien packt zopfli. Ohne das passten Image und Download nicht mehr zusammen in den Update-Bereich.
- nRF52: `printf` schreibt lange Zeilen vollständig (NRF-PRINTF-01).

### Was für dieses Release auf Hardware geprüft wurde

- DK5EN-1 (Heltec V3), DK5EN-92 (T-Beam) und DK5EN-90 (RAK4631) mit den Images dieses Stands, DK5EN-14 (T-Deck Plus) mit `v4.41a.12.19`, 20.12.2026: Relais über den RAK4631. Zwischen V3, T-Beam und T-Deck Plus kamen 12 von 12 Direktnachrichten an, von und zum RAK4631 10 von 12, eine davon erst nach 94 s. Am RAK4631 war während des Tests das Ethernet-Kabel gezogen, jeder Neuversuch hält ihn etwa 3 s an. Von vier Gruppennachrichten erreichten zwei alle Knoten, eine fehlte am RAK4631, eine wartete bei Testende noch auf das Senden.
- DK5EN-92 (T-Beam): Die Update-Prüfung brach mit einem Zwischenstand ab, weil kein freier Block von 33 KB mehr da war. 5,8 KB Tabellen liegen auf klassischen ESP32 jetzt im RTC-Speicher; danach 2 von 2 Prüfungen gut, größter Block 38.900 B.
- DK5EN-92: Leerlauf-Heap 58.656 B über 15 Minuten, neuer Vergleichswert in `tools/heap_baseline.json` (vorher 64.016 B vom 06.11.2026). `tools/resource_baseline.json` für alle 35 Boards neu gesetzt.

Nach der Veröffentlichung, 20.12.2026, mit den Dateien des Releases:

- Auto Update von `v4.41a.12.19` auf DK5EN-92 (T-Beam): 1.353.316 B in 16 s geladen, installiert, nach 57 s wieder erreichbar, meldet `tag=v4.41a.12.21`. Für den Download reichte der freie Block (27.636 B) zuerst nicht; das Abschalten und Neubelegen der Firmware löste es.
- DK5EN-1, DK5EN-14, DK5EN-90 und das Gateway DK5EN-98 laufen mit dem Release. DK5EN-98 ist wieder mit seinem Server verbunden.
- Web-Flasher: 33 Boards gegen die Release-Dateien geprüft, keine Abweichung.

### Was ausdrücklich NICHT geprüft wurde

- Die Wirkung auf ein volles Netz: Dafür ist das Release da.
- T114, T-Echo und FakeTec mit der zweiten Aussendung.
