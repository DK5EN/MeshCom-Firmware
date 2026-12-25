# MeshCom bis Ende 2027: Ideen für eine gemeinsame Roadmap

**Dies ist die Ideensammlung von DK5EN für die Zeit bis Ende 2027, noch keine Roadmap des Teams. Jeder kann und soll dazu eine Meinung haben; was wirklich auf die Roadmap kommt, entscheidet die Diskussion mit OE1KBC, OE1KFR und der Community.**

Stand: 25.12.2026, geprüft gegen den Code. Flottenzahlen: mcmap vom 04.11.2026, nicht erneuert. Umgesetztes ist gestrichen. Die Reihenfolge der Punkte ist **keine** Priorität. Die offene Arbeit steht im [Backlog](BACKLOG.md).

## Handlungsbedarf

- **Betreiber und Nutzer:** Heute ist nichts zu tun. Nichts in diesem Papier ist beschlossen.

## Kernfakten

- **Der Kanal ist der Engpass, nicht der Speicher:** Ein 80-Byte-Frame braucht bei SF11/BW250 rechnerisch 1,1 s. Jedes neue Feature kostet Sendezeit.
- **Ein Drittel der Flotte lief unter 4.40a:** 573 von 1724 meldenden Knoten, davon 330 auf 4.35p. End of life muss daher diskutiert werden.
- **61 % der Knoten sind klassische ESP32:** Das begrenzt, was jede Funktion an Speicher kosten darf. Siehe [Hardware-Leitlinien](#hardware-leitlinien).
- **Unser Platz ist der Amateurfunk:** Rufzeichen, Klartext, ein gemeinsames Netz. Vergleich: [Marktanalyse](market-analysis-meshtastic-meshcore-20261104.md).
- **Der Server gehört zum Konzept:** Viele Punkte unten gehen nur mit dem Server. Für den Server ist Kurt zuständig.
- **Die offizielle App gehört auch dazu:** Einige Punkte betreffen auch die App am Handy.
- **Das Ökosystem gehört auch dazu:** Wir haben viele Chat-Clients, die brechen, wenn wir etwas ändern.

## Was das Produkt sein soll

- **Chat:** an alle (`*`), an Gruppen, persönlich.
- **Chat an Themen:** Tags wie `#SOTA`.
- **Notfunk (EMCOMM):** Store and Forward im Knoten und am Server, signierte Nachrichten.
- **Daten:** APRS-Wetterdaten und Telemetrie.
- **Infrastruktur:** Das Internet-Netz bleibt auch bei einem Serverausfall verfügbar.

## Was zuerst geklärt werden muss, um alte Firmware End-of-Life zu setzen

- **Reicht die Sperre im Server und in der Firmware?** Der Plan: Der Server nimmt Pakete alter Knoten nicht mehr an, neue Firmware verwirft sie.
  - Heute: Frames von Firmware unter 4.35a werden beim Dekodieren verworfen (`decodeAPRS()` in `src/aprs_functions.cpp`).
  - Grenze: Die Prüfung sieht nur die Version des Urhebers. Alte Knoten hören einander weiter, und was sie als Relay weiterleiten, kostet weiter Sendezeit. Überhöhte Hop-Werte alter Builds begrenzen neue Relays auf 7.
- **Wann ist das Netz bereit für viele neue Nutzer?** Siehe IDEE-18. Andere Projekte zeigen, dass sich Standardwerte nach dem Zulauf kaum noch ändern lassen.

## Kanal und Zuverlässigkeit

| Id      | Idee                                                                 | Stand heute                                                                                          | Zu klären                                                        |
| ------- | -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| IDEE-01 | Messen, bevor sich das Relay-Verhalten ändert                        | Teilweise: Alters-Logzeilen vorhanden, Histogramme fehlen                                            | Was gemessen wird und welche Knoten mitmessen                    |
| IDEE-02 | Multi-SF: SF9 trägt das 3,4-Fache von SF11, bei 5 dB weniger Reserve | Nur Konzept                                                                                          | Ein Knoten hört nur ein SF: regionales SF oder Backbone-Schicht? |
| IDEE-03 | PN-Priorität: eigener Platz im Puffer, Priorität auch beim Relay     | Wiederholung ist gebaut ([Befehle](commands-dm-retry.md)); eine PN verliert beim Relay die Priorität | Missbrauchsschutz durch ein Limit je Quelle                      |
| IDEE-05 | Rate Limits je Knoten und Nachrichtentyp, im Knoten und am Server    | Teilstücke: Limits für einzelne Funktionen (KISS), QRT-Stopp bei vollem Puffer                       | Werte erst nach dem Messen; wie schnell, wie viel in 24 h        |
| IDEE-06 | Nutzungsregeln: was auf die QRG gehört, was Spam ist                 | Nur Idee                                                                                             | Wer schreibt sie, wer setzt sie durch                            |

## Lebenszyklus der Firmware

| Id        | Idee                                                                         | Stand heute                                                                                                | Zu klären                                                         |
| --------- | ---------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- |
| IDEE-07   | End of Life für alles vor 4.40a: Server nimmt nicht mehr an, Firmware sperrt | Sperre unter 4.35a besteht. Im Fork laufen Builds zusätzlich ab ([Altersgrenze](firmware-altersgrenze.md)) | Datum; Ankündigung durch Kurt; Hinweis per DM vorab               |
| IDEE-09   | Fester, langsamerer Release-Takt                                             | Nicht abgestimmt                                                                                           | Welcher Takt; gilt er nur für den Fork oder auch für das Projekt? |
| `SB-05`   | Rollback: zweiter App-Slot für Auto Update                                   | Offen; heute ein App-Slot; ändert die Partitionstabelle auf jedem Board                                    | Passt das auf 4-MB-Boards?                                        |
| IDEE-10   | Update aus der App über BLE                                                  | nRF52 per Nordic DFU, der Dienst läuft. ESP32 fehlt                                                        | Lohnt sich ESP32? Absicherung des Dienstes                        |
| `DEF-ARD` | Migration auf Arduino 3.x                                                    | Offen; vier Boards stehen auf 2.0.14                                                                       | Kosten an Speicher auf klassischem ESP32                          |

Ein Update über LoRa ist keine Option: Ein volles Image braucht rund 29 Stunden Sendezeit, als Delta 4 bis 10 Stunden (Schätzung, nicht gemessen).

## Nachrichten und Anwendungen

| Id          | Idee                                                      | Stand heute                                                                                                                                                                                    | Zu klären                                                                                                                                  |
| ----------- | --------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| `HASH-TAG`  | Tags: erst als Anzeigefilter, dann `#TAG` im Zielfeld     | [User Story](userstory-hashtag-filter.md), nichts entschieden                                                                                                                                  | Tags sparen keine Sendezeit, sie ändern die Bedienung. App und Server?                                                                     |
| IDEE-11     | Echte Statusmeldungen für BLE- und Web-Clients            | Teilweise: gehört, Gateway, Empfänger, gescheitert und gehalten gibt es; "auf der Luft" fehlt                                                                                                  | Voraussetzung für Tags, EMCOMM und S&F in der App                                                                                          |
| IDEE-12     | EMCOMM: Prioritätsflag und signierte Nachrichten          | [Nur Konzept](mesh-evolution-concept-20261021.md). Signatur rechnerisch 0,8 s pro Frame, also nur für EMCOMM                                                                                   | Rechtliche Prüfung für DL und OE; Prüfaufwand auf klassischem ESP32                                                                        |
| `SNF-GW`    | Store and Forward am Server                               | Store-Knoten in der Firmware ist upstream, standardmäßig aus ([Befehle](commands-store-node.md)). Die Meldung der Postfach-Rufzeichen an den Server ist entfernt, der Server braucht sie nicht | Der Server hält jede PN bis zur Quittung, höchstens 7 Tage, und stellt sie bei Rückkehr des Empfängers zu. Gruppen-Nachrichten sind Teil 2 |
| IDEE-13     | Pfadsuche und mehr als 4 Hops für persönliche Nachrichten | Nur Konzept                                                                                                                                                                                    | Next-Hop oder Quellroute; hilft erst, wenn genug Relays neue Firmware haben                                                                |
| IDEE-14     | APRS: echter WX-Frame, Position auf mehreren Zeilen       | UV und Wind sind upstream; Wetter geht vom Knoten per WLAN an APRS-IS (`--aprswx`). Offen ist das Format auf der Luft                                                                          | Wandelt das Gateway oder der Server um?                                                                                                    |
| `RM-01..07` | Fernwartung RM1 ausbauen                                  | RM1 ist upstream, standardmäßig aus; Web-Seite "Remote" vorhanden                                                                                                                              | Welche Befehle fehlen wirklich?                                                                                                            |

**Vertrauen bei EMCOMM ist Sache der OMs, nicht einer Zentrale.** Zwei OMs sprechen miteinander und bestätigen, dass ein Hash zum Rufzeichen gehört und echt ist. Es gibt kein zentrales Verzeichnis. Der Knoten speichert die bestätigten Schlüssel, in der Web GUI sichtbar.

## Server und Infrastruktur

Für den Server ist Kurt zuständig. Die Punkte hier sind Wünsche an ihn, keine Zusagen.

| Id      | Idee                                                          | Stand heute                           | Zu klären                                        |
| ------- | ------------------------------------------------------------- | ------------------------------------- | ------------------------------------------------ |
| IDEE-15 | Hochverfügbarkeit: zwei Master-Server und Hub-Server pro Land | Nur Idee                              | Machbarkeit und Betrieb, Entscheidung bei Kurt   |
| IDEE-16 | KEEP parallel an zwei Hub-Server                              | Nur Idee; braucht Firmware und Server | Doppelte Pakete am Server; Mehrkosten im Gateway |

## Topologie

| Id         | Idee                                                                                 | Stand heute                         | Zu klären                                                       |
| ---------- | ------------------------------------------------------------------------------------ | ----------------------------------- | --------------------------------------------------------------- |
| `MC5-TOPO` | Nachbarschaftsmatrix als Grundlage für Pfadsuche, Routing und Karte                  | Stufe 1 läuft, der Rest ist Konzept | Keine weitere Arbeit vor einer Entscheidung                     |
| IDEE-17    | Rollen im HEY: Gateway, Höhenstandort, mobil, nur Client; gewählte Relays in Städten | Nur Konzept                         | Voraussetzung für Quellrouten und Zellen; wer legt Rollen fest? |

## Wachstum und Abgrenzung

| Id      | Idee                                                                        | Stand heute                                                              | Zu klären                                                              |
| ------- | --------------------------------------------------------------------------- | ------------------------------------------------------------------------ | ---------------------------------------------------------------------- |
| IDEE-18 | Ausbau USA und Japan                                                        | Kontakte in die USA laufen über Kurt. Australien ist zu dünn besiedelt   | Wie verkraftet das Netz viele neue OMs in kurzer Zeit? Band und Regeln |
| IDEE-19 | Hardware-Roadmap nach festen Leitlinien                                     | Entwurf unten                                                            | Stufen, Abkündigung, Umgang mit klassischem ESP32                      |
| IDEE-20 | Gleichstand mit Meshtastic und MeshCore: wo und warum wir uns unterscheiden | Entwurf: [Marktanalyse](market-analysis-meshtastic-meshcore-20261104.md) | Welche Unterschiede sind gewollt, welche ein Rückstand?                |

## Hardware-Leitlinien

Vorschlag von DK5EN, nichts davon ist beschlossen. Ein neues Board kommt nur dazu, wenn es Kanal, Pflegeaufwand und Update-Weg nicht verschlechtert.

Flotte am 04.11.2026 (1734 Knoten, nur die in rund 1,5 Tagen gehörten): 61 % klassischer ESP32 (allein TLORA V2.1.6 33 %), 34 % ESP32-S3, 4 % nRF52. Rund 56 % nutzen nach Board-Zuordnung SX127x. Auf 4-MB-Boards hat die Firmware 3324 KB neben 704 KB Safeboot (`partitions-4MB-safeboot.csv`).

1. **Aufnahme nur mit Nutzen** für Netz oder Nutzer: Reichweite, Stromverbrauch, Bedienung oder Preis.
2. **Funkchip mit Zukunft:** Neue Boards haben SX126x oder neuer. SX127x wird gepflegt, aber nicht neu aufgenommen.
3. **Kein Board ohne Update-Weg:** Web Flasher ist Pflicht, auf ESP32 auch Safeboot und Auto Update.
4. **Mindestausstattung für Neuaufnahmen:** ESP32-S3 mit mindestens 8 MB Flash und PSRAM, oder nRF52840 (Annahme, vor dem Beschluss gegen Heap-Messungen prüfen).
5. **Testbar, bevor es unterstützt ist:** Jemand hat das Board in der Hand, es läuft im CI-Build und wird vom Web Flasher erkannt.
6. **Legal im Amateurfunk:** ohne Eingriffe oberwellenarm; bei 1-W-Boards mit Hinweis zu Leistung und Antenne.
7. **Kaufbar:** mehr als ein Händler, keine absehbare Abkündigung.
8. **Abkündigung nach festen Regeln:** erst unter einer vereinbarten Flottenschwelle und mit Frist (Vorschlag: unter 1 %, mindestens 12 Monate).

Vorschlag für drei Stufen, ein erster Wurf:

| Stufe        | Bedeutung                                                          | Kandidaten                                                    |
| ------------ | ------------------------------------------------------------------ | ------------------------------------------------------------- |
| Voll         | Alle neuen Funktionen, Tests auf der Bench, Auto Update            | Heltec V3/V4, T-Beam Supreme, T-Deck Plus, RAK4631            |
| Erhalt       | Fehlerbehebung, Funktionen nur wenn der Speicher reicht            | TLORA V2.1.6, T-Beam V1.1/V1.2, E22, Heltec Stick und Tracker |
| Gemeinschaft | Baut im CI, Betreuung durch die Nutzer des Boards, kein Bench-Test | seltene Boards wie T-Connect Pro, Vision Master E213          |

Offene Fragen:

- **Wer entscheidet über Aufnahme und Abkündigung?** Heute gibt es dafür keine benannte Stelle.
- **Wie lange bleibt klassischer ESP32 in der Stufe Erhalt?** Die wichtigste Einzelfrage; sie hängt mit Signaturen, Arduino 3.x und zweitem App-Slot zusammen.
- **Welche Funktionen dürfen nur auf S3 und nRF52840 laufen?** Ein Vorschlag fehlt, ein Kandidat ist die Signaturprüfung.
- **Brauchen neue Plattformen wie nRF54 oder ESP32-C6 eine eigene Prüfung?** Bisher nicht geprüft.

## Was nicht geprüft ist

- **Rechenwerte:** Sendezeiten und Kapazitätsfaktoren sind berechnet, nicht gemessen.
- **Flottenzahlen:** Momentaufnahme; länger stille Knoten fehlen.
- **Aufwand:** Dieses Papier nennt bewusst keine Aufwände und Termine.
- **Rechtliches:** Signaturen auf 70 cm in DL und OE und die Regeln in den USA und Japan sind nicht geprüft.

Hintergrund: [Konzeptpapier Mesh Evolution](mesh-evolution-concept-20261021.md), [Rückstau und Statusmeldungen](backpressure-protocol.md).
