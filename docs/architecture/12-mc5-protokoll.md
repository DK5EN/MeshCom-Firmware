# MC5 im eigenen Funkprofil mit SF10 hält den Übergang bei etwa 1,27 und kostet 12 bis 24 % der heutigen Strecken

- **Stand:** 25.12.2026. Dieses Dokument ist das Konzept mit seinen Gründen. Das bitgenaue Format steht in [13-mc5-frame-format.md](13-mc5-frame-format.md); wo beide abweichen, gilt das Formatblatt.
  - **In der Firmware:** Frame-Codec, Textkompression, Empfang, Relay, gezielte Weiterleitung, App-Anbindung (`src/mc5_*`) und die MC5-Kopie nach jedem MC4-Frame ([Kopie](../campaign-mc5-piggyback-20261218.md), [Wege](../campaign-mc5-routing-20261218.md), [Priorität, Langtext, Dateien](../campaign-mc5-format-20261218.md)). Sync-Wort 0x67, Schutzlücke 30 ms. Die Schnittstelle zur App beschreibt ein eigenes Blatt, noch nicht veröffentlicht.
  - **Offen:** Messung des MC4-Empfangs mit und ohne MC5-Kopie und ein 24-Stunden-Lauf (geplant 26.12.2026).
  - **Messungen und Codestellen** in diesem Dokument beschreiben den Stand vom 30.11. bis 03.12.2026, vor der Umsetzung.
- **Art:** Konzept für das ICSSW-Team, entstanden aus Recherche und Prototyp auf einem Mitschnitt.
- **Messbasis:** 613.495 mitgehörte Frames aus 70 Mitschnittströmen, 23.08.2026 bis 15.11.2026. Funkprofil EU8: SF11, BW 250 kHz, CR 4/6, Präambel 8, expliziter Header, CRC an. Sendezeiten sind auf ganze Symbole gerundet.
  - **Streckenbilanz:** 231.456 Empfänge einzelner Hops aus 215.158 weitergeleiteten HEY desselben Mitschnitts, 1.874 Strecken zwischen 531 Knoten. Werkzeug `tools/lora_corpus/linkbudget.py`, Ergebnis `tools/lora_corpus/out/linkbudget.json` (Anhang F).
- **Quellen:** Alle Messberichte liegen in `docs/research/lora-bytes/`. Kurznamen in den Tabellen: 00 Ziele, 01 MC4-Basislinie, 04 Recherche, 05 Experiment, 05a Struktur, 05b Text, 06 Frame-Zahl, 06a Gateway, 06b Beacons.
  Berichte: [00](../research/lora-bytes/00-problem-goal-criteria.md), [01](../research/lora-bytes/01-protocol-baseline.md), [04](../research/lora-bytes/04-research.md), [05](../research/lora-bytes/05-experiment.md)
  Teilberichte: [05a](../research/lora-bytes/05a-experiment-structure.md), [05b](../research/lora-bytes/05b-experiment-text.md)
  Frame-Zahl: [06](../research/lora-bytes/06-frame-count.md), [06a](../research/lora-bytes/06a-framecount-gateway.md), [06b](../research/lora-bytes/06b-framecount-beacons.md)
  Weiteres: [Sync-Wort-Messung](../syncword-onair-20261121.md), [Nachbartabelle](../nbr-wichtigkeit-konzept.md), [MC4-Frameformat](11-wire-format.md)

**Ein binäres MC5-Frame braucht im Prototyp ohne Textkompression im Mittel 55,5 % der Sendezeit des MC4-Frames (05 §2). Gesendet im eigenen Funkprofil direkt nach dem MC4-Frame, auf EU8 mit SF10, sinkt die Übergangslast von 1,555 auf etwa 1,27, dafür trägt MC5 gerechnet 12 bis 24 % der heutigen Strecken nicht mehr (Beschluss 02.12.2026, 4.1, 7.11).**

Die 1,27 ist eigene Abschätzung mit dem mittleren Frame von 35 Byte und CR 4/5, nicht je Frame auf dem Mitschnitt gerechnet. Mit CR 4/6 sind es 1,30. Ohne eigenes Profil gilt weiter: unter 1,4 kommt die Last nur mit weniger Frames, nicht mit weniger Bytes.

Der Preis ist Reichweite: SF10 verliert 2,5 dB. Nach den Signalberichten der Relays im Mitschnitt liegen 11,6 % der heutigen Strecken unter der Grenze von SF10, wenn die Grenze aus den Daten stammt, und 24,1 % mit der Grenze des Datenblatts.

4,0 bis 10,9 % der Sender hört dann kein Relay mehr. SF9 ist darum verworfen, dort wären es 24,1 bis 39,2 % der Strecken (7.11).

Die 55,5 % sind ein Mittel über den gesamten gehörten Verkehr, nicht der Wert je Frame. Ein Chat-Frame liegt im Beispiel bei 0,77 (Anhang D). Mit Textkompression, die erst MC5.1 bringen soll, sind es 52,7 % und auf EU8 1,527 (05 §2).

_Empfehlung (DK5EN): das Format wie im Prototyp bauen und im eigenen Funkprofil mit SF10 direkt nach dem MC4-Frame senden, SF10 vorher auf dem Bench bestätigen, die Frame-Hebel schon auf MC4 einführen, die Textkompression auf MC5.1 verschieben. Unabhängig davon das erste Byte auf Werte ab 0x80 legen, die Bytes 1 bis 4 gegen MC4-IDs prüfen, die Sperrzeit nach Empfang als Regel in der offiziellen Firmware festhalten und den MC4-Empfang auf der ältesten verbreiteten Version prüfen (Abschnitt 5)._

> **Entscheidungen:** zwölf, mit Empfehlung und Folgen in Abschnitt 7. Stand 25.12.2026:
>
> | Nr. | Frage                  | Stand                                                                              |
> | --: | ---------------------- | ---------------------------------------------------------------------------------- |
> |   1 | Pfadform               | Entschieden: 2-Byte-Hash je Relay.                                                 |
> |   2 | Positionsauflösung     | Entschieden: 21/22 Bit.                                                            |
> |   3 | Trailer-Felder         | Entschieden: MOD und LASTHW entfallen.                                             |
> |   4 | Zielwerte              | Offen.                                                                             |
> |   5 | Textkompression        | Entschieden: schon mit MC5 (abweichend von der Empfehlung in 7.5).                 |
> |   6 | HEY-Weiterleitung      | Offen.                                                                             |
> |   7 | HEY-Intervall          | Umgesetzt: Trickle mit höchstens 30 Minuten (`TRICKLE_IMAX_S`).                    |
> |   8 | POS-Wiederholungen     | Offen.                                                                             |
> |   9 | Zeitsynchronisation    | Offen.                                                                             |
> |  10 | ACK                    | Offen.                                                                             |
> |  11 | Spreizfaktor           | Entschieden: eine Stufe unter MC4; Bench-Bestätigung auf schwachen Strecken offen. |
> |  12 | Gezielte Weiterleitung | Entschieden und umgesetzt: Kopfbit, Relay-Regel, HN.                               |

## Kernfakten

- **Heute:** 53 % der gehörten Bytes sind kein Nutzinhalt. Der feste Rahmen kostet 17 Byte je Frame, jeder Relay hängt sein Rufzeichen als ASCII an den Pfad (00 §1, 01 §1).
- **Prototyp:** Im Mittel 35,3 statt 79,9 Byte und 503 statt 906 ms. Das ist Stufe V5 des Prototyps ohne Textkompression. Mit Textkompression, Stufe V6 und MC5.1, sind es 32,4 Byte und 478 ms (05 §2).
  - **Rundlauf:** Alle 613.479 V5-Frames kommen fehlerfrei zurück. Jedes Frame wird allein dekodiert, in zufälliger Reihenfolge und mit 30 % verworfenen Frames: 429.199 Dekodierungen, 0 Fehler (05a §7).
  - **Rohtext-Rückfall:** POS 1.517 von 156.017, HEY 2.028 von 227.159, Rufzeichen 5.133 von 529.981, 16 HEY mit unbrauchbaren Gerätedaten (05a §7).
- **Boden:** Präambel und Header kosten 166 ms je Frame, das sind 33 % des mittleren MC5-Frames. Unter etwa 50 % hilft nur noch eine geringere Frame-Zahl (05 §1).
- **Übergang:** MC4 plus MC5 kosten ohne Textkompression 1,555 mal die heutige Sendezeit, mit Textkompression 1,527. Ohne jede Einsparung wären es 2,0 (05 §2). Das gilt, wenn MC5 auf EU8 gesendet wird.
- **Eigenes Funkprofil (Beschluss 02.12.2026):** MC5 bekommt ein eigenes Sync-Wort und einen um eine Stufe kleineren Spreizfaktor. Frequenz und Bandbreite des jeweiligen Länderprofils bleiben, auf EU8 also 433,175 MHz, 250 kHz und SF10. Jeder MC5-Knoten sendet das MC5-Frame direkt nach seinem MC4-Frame (4.1).
  - **Last:** MC5 kostet dann etwa 0,27 der heutigen MC4-Sendezeit statt 0,555. Der Übergang liegt bei etwa 1,27, mit CR 4/6 bei 1,30. Eigene Abschätzung, Anhang E.
  - **Kollisionen:** MC4-Knoten, die das MC4-Frame gehört haben, halten danach auf v4.40a und v4.35p mindestens 2 s still. Das MC5-Frame fällt in diese Pause. Auf upstream `dev` ist die Pause für lange wartende Frames kürzer, bis hinab zu 100 ms (4.1). Im Code gelesen, nicht auf dem Bench.
  - **Reichweite:** SF10 kostet 2,5 dB. Gerechnet liegen 11,6 bis 24,1 % der heutigen Strecken und 4,0 bis 10,9 % der Sender darunter. Ein Gateway erreichen dann 94,2 bis 88,9 % der Knoten statt 98,1 % (7.11, Anhang F).
- **Zweck der MC5-Kopie im Übergang:** Sie bringt keine Verbindung, die es ohne sie nicht gäbe. MC4-Knoten hören sie nie, MC5-Knoten verstehen MC4. Sie erprobt MC5 im Feld und misst die Empfangsquote je Strecke vor dem Schnitt (Abschnitt 6).
- **Schneller heißt zweierlei:** Das Konzept senkt die Kanalbelegung. Die Laufzeit einer Nachricht bestimmen die Wartezeiten des Kanalzugriffs von 3,0 bis 5,5 s je Hop. Sie bleiben im Übergang und können erst danach sinken (4.8).
- **Frame-Hebel:** Weniger HEY-Relays, längere HEY- und POS-Intervalle und ein 30-Minuten-Beacon senken die Übergangslast. Im MC5-Profil mit SF10 erreicht das mäßige Paket samt Beacon etwa 1,17 bei MC5 allein und 0,78 bei beiden Formaten, das starke etwa 0,58 bis 0,67 bei beiden Formaten. Das sind Untergrenzen der Last, siehe 7.4.
  - **Auf EU8:** Dort wären es ohne Textkompression 1,35, 0,96 und 0,72 bis 0,81.
  - **Herkunft:** 06 und 06b rechnen auf EU8 mit Textkompression 1,33 und 0,94 für das mäßige und 0,70 bis 0,79 für das starke Paket. Die Werte ohne Textkompression und die im MC5-Profil sind eigene Abschätzung (06 §3, 06b §5, Vorspann zu Abschnitt 7).
  - **Bedingung:** Beide Formate nur, wenn alle MC4-Sender und Relays aktualisiert sind.
- **Sofort machbar:** Das Zeitbeacon-Intervall ist eine Servereinstellung. Auf 30 Minuten gestellt, für MC4- und MC5-Beacons zugleich, senkt es die Übergangslast ohne Firmware im MC5-Profil von 1,27 auf etwa 1,17. Auf EU8 wären es von 1,53 auf 1,41 mit Textkompression (06a, Zeitbeacons). Eigene Abschätzung nach dem Vorspann zu Abschnitt 7.
- **Koexistenz:** Im eigenen Funkprofil empfängt ein MC4-Knoten MC5-Frames gar nicht. Als Rückfallschutz gilt weiter: Ein MC4-Knoten verwirft ein Frame mit unbekanntem ersten Byte ohne Relay, Anzeige und ACK. Das ist auf fork-dev, v4.40a und v4.35p im Code gelesen. Auf allen offiziellen Ständen bis v4.40a gibt der Empfang vor der Dekodierung die MC4-Sendung frei, deren ID den Bytes 1 bis 4 des empfangenen Frames gleicht. Bench-Test offen (Abschnitt 5).
- **Absender im Klartext:** Anforderung DK5EN vom 01.12.2026. Das Rufzeichen des Absenders steht als ASCII direkt nach dem ersten Byte, die SSID folgt als ein Binärbyte, der Rest ist binär. Geschätzte Kosten etwa 1,7 Byte und 15 ms je Frame auf EU8, MC5 zu MC4 etwa 0,57 statt 0,555. Eigene Abschätzung, nicht nachgerechnet (4.3).
- **Dateiübertragung:** Erwünscht und als MC5-Erweiterung mit eigenem binärem Frame-Typ geplant, Bedarfsträger David IK5XMK (Issue #1344). Der Weg über APRS-Text kam gemessen auf etwa 0,5 Byte/s, KISS Direct RF ist abgelehnt, IK5XMK hat den Antrag am 03.12.2026 abgeschlossen (4.7).
  - **Start:** Erst nach der Umschaltung auf MC5 allein. Im Übergang empfängt ein Knoten nur MC5-Frames, die auf ein MC4-Frame folgen (3.3).
- **Durchsatz:** EU8 trägt brutto etwa 900 Bit/s, davon geht viel an Protokoll-Umschlag verloren, dazu kommen Rundruf und Relays. OE1KFR erprobt ein Zwei-Geschwindigkeits-Modem, ein Backbone mit eigenen Repeater-Builds ist eine frühe Idee (4.8).
- **Auslastung im Feld:** Jeder Knoten misst Kanalauslastung und Sendepuffer schon, aber nichts davon erreicht Server oder Karte. MC5 bekommt dafür ein Feld von knapp 4 Byte im HEY, um die Wirkung des Sendepools im Feld zu sehen (4.11).
- **Gezielte Weiterleitung (Source Routing):** Heute flutet MeshCom jede Nachricht über alle Relays. MC5 sieht für persönliche Nachrichten einen Weg im Frame vor, den nur die genannten Relays weitergeben (4.9).
  - **Kosten im Format:** 1 Bit im Kopf. Den Weg tragen die vorhandenen Pfadfelder.
  - **Wegsuche:** Die erste Nachricht flutet und sammelt den Weg, die Quittung bringt ihn zurück. Kein zusätzliches Frame.
  - **Hash:** 16 Bit mit Salz, eindeutig nur im 2-Hop-Umkreis. Im Server wird nach Rufzeichen adressiert, nie nach Hash.
  - **Fehler:** Jeder Fehler führt zurück zum Fluten. Der schlechteste Fall ist der heutige Zustand plus eine Wartezeit.
  - **Nutzen heute klein:** Persönliche Nachrichten und ihre Quittungen sind 0,80 % der gehörten Ereignisse. Es zählt für Dateiübertragung und Sprachclips, die von Station zu Station gehen.
  - **Ziel:** Hashes mit Salz statt Rufzeichen im Via beenden die Flutung fast aller persönlichen Nachrichten, gezielt bis 16 Hops. Nicht Zustellbares hält der Server bis zu 7 Tage (4.9).
  - **Lokale Tabelle:** Im Nahbereich bis 3 Hops liefert die Nachbartabelle den Weg schon vor der ersten Nachricht. Dafür braucht MC5 den Nachbarschaftsbericht HN, gesendet auch von Relays (4.10).
  - **Start:** nach der Umschaltung. Im Übergang flutet die MC4-Kopie ohnehin.
- **Grenze:** Der Prototyp läuft in Python. Flash, RAM und CPU auf ESP32 und nRF52 sind nicht gemessen, die Frame-Hebel sind gerechnet und nicht simuliert. Die Streckenbilanz ist aus gemeldeten SNR-Werten gerechnet, kein Frame lief mit SF10 (Abschnitt 9).

## Inhalt

[1 Ergebnis](#1-ergebnis) · [2 Ausgangslage](#2-ausgangslage-mc4-heute) · [3 Zielbild](#3-zielbild-das-mc5-frame) · [4 Bausteine](#4-bausteine) · [5 Fehlerszenarien](#5-fehlerszenarien)
[6 Rollout](#6-rollout) · [7 Entscheidungen](#7-entscheidungen) · [8 Offene Punkte](#8-offene-punkte) · [9 Grenzen](#9-grenzen-der-untersuchung) · [Technische Tiefe](#technische-tiefe-für-entwickler)

## 1. Ergebnis

- **Situation:** MC4 verschwendet Sendezeit an Umschlag, Pfad und ASCII-Zahlen. Der Kanal ist schon belegt, im Mittel zu 10,8 %, am dichtesten Standort zu 24,3 % (00 §1).
- **Komplikation:** Beschlossen ist ein Übergang von 12 bis 18 Monaten, in dem MC4- und MC5-Frame nacheinander gesendet werden (Beschluss 29.11.2026). Jedes MC5-Byte ist dann Sendezeit zusätzlich zur heutigen Last.
- **Antwort:** MC5 senkt die Sendezeit im Mittel auf 55,5 % von MC4, mit Textkompression auf 52,7 %. Auf EU8 erreicht erst ein Paket aus Format und Frame-Zahl das Ziel 1,4 im Übergang. Im eigenen Funkprofil mit SF10 liegt der Übergang schon ohne Frame-Hebel bei etwa 1,27 (4.1).
- **Preis:** Der kleinere Spreizfaktor kostet 2,5 dB. Gerechnet trägt MC5 11,6 bis 24,1 % der heutigen Strecken nicht mehr, 4,0 bis 10,9 % der Sender hört dann kein Relay (7.11). Die Empfangsquote im Übergang bestätigt oder widerlegt das vor dem Schnitt.
- **Was der Übergang nicht bringt:** Die MC5-Kopie schafft im Übergang keine Verbindung, die Laufzeit einer Nachricht sinkt nicht, und Dateiübertragung gibt es erst nach der Umschaltung (3.3, 4.8).

**Daraus folgt:**

1. **Stufe 1, MC4 allein:** Zeitbeacon auf 30 Minuten und die Frame-Hebel auf MC4. Das mäßige Paket senkt die MC4-Last um bis zu 32,0 %, eine obere Schranke der Einsparung (06b §5).
2. **Stufe 2, Spezifikation und Prüfung:** Bitlayout, Testvektoren, erstes Byte ab 0x80, Bytes 1 bis 4 gegen MC4-IDs, MC4-Empfangstest auf v4.40a und v4.35p, SF10 und Sendefolge auf dem Bench, Sperrzeit als Regel in der offiziellen Firmware, Flash und RAM messen.
3. **Stufe 3, MC5 empfangen:** Alle Knoten dekodieren MC5 und senden noch nichts.
4. **Stufe 4, Übergang:** MC4 auf EU8, direkt danach MC5 im eigenen Funkprofil, 12 bis 18 Monate. Die Last liegt bei etwa 1,27, auf EU8 wären es 1,555. Die Frame-Hebel senken beides weiter. Die MC5-Kopie dient der Erprobung und der Messung.
5. **Stufe 5, MC4 abschalten:** Sobald genug Knoten MC5 sprechen, gemessen an der Firmware-Statistik, wird umgeschaltet. Knoten ohne Update bleiben bewusst zurück und hören niemanden mehr. MC5 trägt den Verkehr dann mit etwa 27 % der heutigen Sendezeit je Frame, auf EU8 wären es 55,5 %. Dateiübertragung und kürzere Wartezeiten kommen erst hier.

_Empfehlung (DK5EN): Stufe 1 sofort beginnen, weil sie ohne Format auskommt und die Last des Übergangs senkt. Stufe 3 erst starten, wenn Stufe 2 den MC4-Empfang, SF10 und die Sendefolge auf dem Bench bestätigt hat._

## 2. Ausgangslage: MC4 heute

| Element                  | Wert                                                                                                                                                      | Quelle                                                          |
| ------------------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------- |
| Frame-Typ am ersten Byte | 0x3A Text, 0x21 Position POS, 0x40 HEY (Nachbarschafts-Beacon), 0x41 binäres ACK, 0x3C LoRa-APRS-Durchreichen                                             | `src/aprs_functions.cpp`, 01 §1.2                               |
| Fester Rahmen            | 17 Byte: Typ, ID 4, Flags 1, Trennzeichen, Typ-Wiederholung, NUL, HW, MOD, FCS (Prüfsumme) 2, FW, LASTHW, FW-Unterversion, Endmarke 0x7E                  | 01 §1                                                           |
| Pfad                     | ASCII-Rufzeichen, 9,4 Byte je Relay. Ein HEY wächst um 18,4 Byte je Relay                                                                                 | 00 §1, 05a §5.5                                                 |
| Relay                    | dekodiert, ändert Pfad und Hop, kodiert neu. Passt das längere Frame nicht, wird es übersprungen statt gekürzt                                            | `src/lora_functions.cpp`                                        |
| Frame-Grenze             | 254 Byte. Der Sender verweigert zu lange Texte mit sichtbarem Fehler                                                                                      | `src/configuration_global.h`, `src/loop_functions.cpp`, 01 §1.1 |
| Hop-Budget               | Text und HEY 4, POS 2                                                                                                                                     | `src/configuration_global.h`                                    |
| Funk                     | EU8, 433,175 MHz, SF11, BW 250 kHz, CR 4/6, Präambel 8, Sync-Wort 0x2B                                                                                    | 01 §6, `src/configuration_global.h`                             |
| Verkehrsmix              | HEY 36 % und POS 34 % der gehörten Ereignisse, zusammen 70 % der Sendezeit. Chat etwa 11 % der Sendezeit                                                  | 00 §1                                                           |
| Redundanz                | ACK-Anforderung, ACK-Antwort und die unteren 10 Bit der ID sind ein Zähler, dreimal gesendet. 22 von 32 ID-Bit sind je Knoten konstant                    | 00 §1                                                           |
| ACK vom Gateway          | 12 Byte, zwei identische Kopien                                                                                                                           | `src/gw_ack_frame.h`, 01 §2.4                                   |
| HEY-Takt                 | Trickle, ein Timer: 30 s, Verdopplung bis 15 min, das eigene HEY entfällt, wenn 2 HEY gehört wurden                                                       | `src/configuration_global.h`                                    |
| Signalbericht im HEY     | Jeder Relay hängt an ein HEY, das er weiterleitet, seine Nachbarzahl und RSSI und SNR des Empfangs                                                        | `src/aprs_functions.cpp`, 01 §2.3                               |
| Wartezeit vor dem Senden | 3,0 s für ACK, persönliche und Gruppennachricht, 4,5 s als Relay, 5,5 s für POS und HEY, dazu 0 bis 350 ms Zufall. Jedes empfangene Frame startet sie neu | `src/configuration_global.h`, `src/csma_timing.h`               |
| Zeit-Beacon              | `{CET}` als Text vom Server über Gateways, 10,8 % der gehörten MC4-Sendezeit                                                                              | 06a, Zeitbeacons                                                |
| Unbekanntes erstes Byte  | `decodeAPRS` liefert 0, der Empfangspfad loggt nur und leitet nicht weiter. Die Ring-Freigabe bis v4.40a läuft aber vor der Dekodierung                   | `src/aprs_functions.cpp`, `src/lora_functions.cpp`, Abschn. 5   |

## 3. Zielbild: das MC5-Frame

**Ein MC5-Frame beginnt mit dem Typbyte und dem Absender im Klartext, danach folgt ein Bitstrom ohne Ausrichtung: Rest des Kopfs, typabhängiger Körper, kein Trailer.** Der Kopf hat im Mittel 86 Bit, im Prototyp mit Absender zur Basis 37 waren es 72. Der Text ist der Rest des Frames, seine Länge liefert der LoRa-Header. Bitbreiten und Herleitungen stehen in der technischen Tiefe.

Ausnahme ist das ACK vom Gateway: Es trägt wie heute kein Rufzeichen im Klartext, nur die Nachrichten-ID des quittierten Frames (4.5).

### 3.1 Aufbau

| Teil            | Breite                      | Inhalt                                                                                                                                                   |
| --------------- | --------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Version und Typ | 8 Bit                       | 3 Bit Version, 5 Bit Typ. Das erste Byte ist zugleich die Kennung auf der Luft. Empfehlung: MC5 beginnt mit Version 4, das Byte liegt dann ab 0x80 (3.3) |
| Absender        | 8 Bit je Zeichen plus 8 Bit | Rufzeichen als ASCII ab Byte 1, ohne Bindestrich. Danach ein SSID-Byte mit gesetztem Bit 7, es beendet zugleich das Rufzeichen (4.3)                     |
| Nachrichten-ID  | 32 Bit                      | Wie in MC4: 10 Bit Zähler, 2 Wiederholungsbits, 20 Bit Knotenanteil (4.2)                                                                                |
| Flags und Hop   | 7 Bit                       | Server, Track, Mesh, App offline je 1 Bit, Rest-Hop 3 Bit. Mit Entscheidung 12 kommt 1 Bit „gezielt“ dazu (4.9)                                          |
| Relay-Zahl      | 4 Bit                       | 0 bis 15                                                                                                                                                 |
| Relay-Pfad      | 16 Bit je Relay             | Hash des Rufzeichens, kein Klartext. Pfadform: Entscheidung 1 in 7.1                                                                                     |
| Körper          | je Typ                      | siehe 3.2                                                                                                                                                |
| Trailer         | entfällt                    | FCS entfällt, weil die LoRa-CRC an ist. NUL, 0x7E, MOD, LASTHW, HW, FW weg, HW und FW im HEY                                                             |

- **Absender:** Im Klartext im Mittel 54 Bit, bei 5,74 Zeichen je Grundrufzeichen (05a §5.2). Der Prototyp brauchte 40 Bit zur Basis 37, MC4 75,8 Bit.
- **Ziel:** Das Rufzeichen eines DM-Ziels bleibt zur Basis 37 mit 40 Bit (3.2). Die Anforderung gilt nur für den Absender.
- **Pfad:** Der Ursprung steht im Klartext, jeder Relay trägt 2 Byte. Das erfüllt das Ziel von höchstens 2 Byte je Hop für Datenframes (05 §3).
- **Hop:** 3 Bit decken 0 bis 7 ab. Das Firmware-Limit ist 7 (`src/configuration_global.h`). Gezielte Frames brauchen 4 Bit für bis zu 16 Hops (4.9).

### 3.2 Körper je Typ

| Typ             | Körper nach dem Kopf                                                                                                                                                                                 | MC4 Byte | MC5 Byte | Sendezeit MC5 zu MC4 |
| --------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------: | -------: | -------------------: |
| TXT, Chat       | 2 Bit Zieltyp: Rundruf, Gruppe 17 Bit (künftig 20, Abschnitt 8), Rufzeichen 40 Bit oder ASCII. Bei DM 1 Bit für den Suffix `{NNN`, mit dem MC4 ein ACK anfordert und der dem ID-Zähler gleicht. Text |    103,5 |     67,0 |                 0,54 |
| TXT, Text-ACK   | Zieltyp, 1 Bit ack oder rej, 10 Bit Nummer                                                                                                                                                           |     72,9 |     20,9 |                 0,44 |
| TXT, Steuertext | wie TXT, Text bleibt UTF-8                                                                                                                                                                           |     70,0 |     36,7 |                 0,63 |
| POS             | 1 Bit Ziel, 1 Bit Form, Breite und Länge, 1 oder 17 Bit Symbol, zwei Längen je 5 Bit, 17 Bit Präsenz-Bitmap, typisierte Felder, Kommentar                                                            |    120,7 |     54,3 |                 0,51 |
| HEY             | 1 Bit: HEY eines normalen Knotens H oder eines Gateways HG, Gerätedaten 24 Bit, optional Nachbarzahl 8 Bit, 4 Bit Berichtszahl, je Bericht 15 oder 22 Bit                                            |     76,7 |     26,2 |                 0,49 |
| ACK vom Gateway | Typbyte, 3 Bit Hop, 32 Bit ID des quittierten Frames, 5 Bit Füllung. Eine Form, 6 Byte                                                                                                               |     12,0 |      6,0 |                 0,50 |

- **Zahlen:** Byte sind Mittelwerte der gehörten Frames ohne Textkompression (05a §4). Das Verhältnis gilt mit Textkompression bei Chat und POS, ohne sie sind es 0,71 und 0,53. Bei den übrigen Typen ist es der Wert ohne Kompression (05 §2).
- **Warum das ACK kaum Sendezeit spart:** 3, 4 und 5 Byte sind derselbe Block von 6 Symbolen mit 215,0 ms (05a §5.5); 6 Byte mit der vollen 32-Bit-ID rechnet die Kampagne MC5-PIGGY-01 ebenso. Die ID statt Hash und 12 Bit Zähler kostet keine Sendezeit.
- **POS und HEY:** Sie liegen bei 0,51 und 0,49, weil typisierte Felder den ASCII-Rest ersetzen. Das HEY wächst je Relay um 4,7 statt 18,4 Byte (05a §5.5).
- **Präsenz-Bitmap:** Sie sagt, welche der 17 optionalen Felder wie Batterie, Höhe oder Druck im POS folgen.

### 3.3 Koexistenz von MC4 und MC5

- **Kennung:** Das eigene Funkprofil trennt die Formate auf der Luft, mit eigenem Sync-Wort und kleinerem Spreizfaktor (Beschluss 02.12.2026, 4.1). Das erste Byte trennt sie zusätzlich, als Rückfallschutz.
  - **Typbytes:** MC5-Typbytes dürfen nicht 0x21, 0x3A, 0x3C, 0x40 oder 0x41 sein. Mit Version 1 liegt das erste Byte in 0x20 bis 0x3F, dort treffen die Typen 1, 26 und 28 ein MC4-Byte. Mit Version 2 treffen die Typen 0 und 1. Der Prototyp vergibt für POS 0x21 (Abschnitt 5).
  - **Empfehlung (DK5EN):** MC5 beginnt mit Version 4. Das erste Byte liegt dann in 0x80 bis 0x9F und trifft weder ein MC4-Byte noch ein druckbares Zeichen, auch nicht in späteren Versionen. Es bleiben vier Versionen statt acht.
- **Anforderung an den Kopf:** Die Bytes 1 bis 4 eines MC5-Frames sollen nicht die ID einer offenen MC4-Sendung wiedergeben. Wo das Layout es nicht ausschließen kann, wird die Trefferrate gemessen. Die Ring-Freigabe bis v4.40a vergleicht nur diese 4 Byte und nicht das erste. Ein fremdes Typbyte genügt dafür nicht.
- **Sendereihenfolge:** Ein MC5-fähiger Knoten sendet beide Frames derselben Nachricht nacheinander (Beschluss 29.11.2026). Zuerst das MC4-Frame auf EU8, direkt danach ohne Kanalabfrage das MC5-Frame im MC5-Profil (Beschluss 02.12.2026). MC4-Knoten sehen nur das MC4-Frame.
  - **Kein MC5-Frame ohne MC4-Zwilling:** Im Übergang hört ein MC5-Knoten das MC5-Profil nur im Fenster nach einem MC4-Frame (4.1). Ein MC5-Frame ohne vorangehendes MC4-Frame empfängt niemand, und keine Sperrzeit schützt es.
  - **Folge:** Frame-Typen ohne MC4-Entsprechung starten erst nach der Umschaltung. Das trifft die Dateiübertragung (4.7). Der Zeitframe und das MC5-ACK folgen auf ihr MC4-Gegenstück und sind nicht betroffen.
- **Zweck der MC5-Kopie:** Sie schafft im Übergang keine Verbindung. Ein MC4-Knoten hört sie nie, ein MC5-Knoten versteht auch die MC4-Kopie.
  - **Nutzen:** Sie erprobt Format, Relays, Gateways und Server-Zuordnung im Feld und misst die Empfangsquote je Strecke vor dem Schnitt.
  - **Kosten:** etwa 27 % zusätzliche Sendezeit über den ganzen Übergang (Abschnitt 6).
- **Relays:** Ein MC5-Relay leitet beide Frames weiter, wieder das MC4-Frame zuerst und das MC5-Frame direkt danach. Ein MC4-Relay empfängt das MC5-Frame im anderen Profil nicht und kann es daher nicht weiterleiten. Neue Frame-Typen versteht und behandelt nur ein MC5-Relay.
  - **Nur die MC4-Kopie gehört:** Das MC5-Relay bildet die MC5-Kopie aus der MC4-Kopie neu. Sonst risse die MC5-Kette am ersten MC4-Relay und an jeder Strecke, die nur SF11 trägt. Vorschlag, nicht spezifiziert (Abschnitt 8).
  - **Nur die MC5-Kopie gehört:** Die MC4-Kopie lässt sich nicht zurückbilden, weil MOD und die Relay-Namen aus MC5 nicht rückrechenbar sind (7.1). Die MC4-ID bleibt erhalten (4.2). Das Relay leitet die Nachricht dann nicht weiter, denn ein MC5-Frame allein empfängt im Übergang niemand. Der Fall ist selten, die MC4-Kopie hat die größere Reichweite.
- **Empfang:** Ein MC5-Knoten versteht beide Formate. Beide Kopien derselben Nachricht müssen als eine gelten. Der Schlüssel dafür steht noch nicht fest (Abschnitt 8).
- **Gateway:** Ziel ist, dass das Gateway MC5 in dieselben UDP- und JSON-Daten umsetzt wie MC4, damit Server, App und Web unverändert bleiben (Q9 in 00). Hardware und Firmware holt es aus dem zuletzt gehörten HEY.
  - **Grenze:** Die MC4-ID bleibt erhalten (4.2), Relay-Namen sind Hashes (7.1), MOD entfällt. Ein Gateway, das nur die MC5-Kopie hört, liefert dieselbe msg_id, aber nicht dieselben Pfad-Rufzeichen.
  - **Folge:** Hören zwei Gateways verschiedene Kopien, zeigt der Server die Nachricht vermutlich doppelt, weil er nach ID dedupliziert. Annahme, der Server liegt nicht in diesem Repository.
- **Fähigkeit:** Ein MC5-Knoten sendet MC5 nur dort, wo er einen MC5-Nachbarn gehört hat. Das senkt die Last auf reinen MC4-Strecken (04 §9.3 E). Der Mechanismus ist ein Vorschlag, nicht gemessen. Im eigenen Profil kostet das MC5-Frame nur noch 0,27 der MC4-Sendezeit, der Hebel wiegt damit weniger.

## 4. Bausteine

### 4.1 Unterscheidung auf der Luft: eigenes Funkprofil, MC5 direkt nach MC4

**Entscheidung (Beschluss DK5EN, 02.12.2026):** MC5 sendet in einem eigenen Funkprofil mit eigenem Sync-Wort und einem um eine Stufe kleineren Spreizfaktor, abgeleitet aus dem Länderprofil. Auf EU8 ist das SF10 (7.11). Jeder MC5-Knoten sendet zuerst sein MC4-Frame auf EU8 und direkt danach, ohne Kanalabfrage, das MC5-Frame. Das erste Byte trägt weiter Version und Typ, als zweite Trennung.

**Prämissen:**

- **Funk:** Frequenz und Bandbreite des Länderprofils bleiben, CR 4/5 wie bei Meshtastic. CR 4/6 kostet etwa 13 % mehr Sendezeit (Anhang E). Annahme dieses Konzepts, nicht beschlossen.
- **Kanalabfrage:** CAD, die Kanalabfrage vor dem Senden, erkennt nur Präambeln im eingestellten Spreizfaktor. Ein MC4-Knoten auf SF11 sieht ein MC5-Frame auf SF10 nicht.
- **Empfänger:** SX126x und SX127x hören zu jedem Zeitpunkt nur ein Profil, also einen Spreizfaktor und ein Sync-Wort (04 §9.3). Mehrere Spreizfaktoren zugleich hört erst der LR2012, den das Feld nicht hat (4.8).

**Warum MC4-Knoten nicht in das MC5-Frame senden:**

- **Sperrzeit nach Empfang:** v4.40a und v4.35p setzen die CSMA-Wartezeit am Ende jedes empfangenen Frames neu, auf ESP32 und nRF52 gleich.
  - Grundwert 3,0 s für ACK, DM und Gruppe, 4,5 s für Relays, 5,5 s für POS und HEY, dazu 0 bis 350 ms Zufall. Bei Wiederholungen 5/6 und 2/3 davon, also mindestens 2,0 s.
  - Code: v4.40a `src/lora_functions.cpp`, Werte `src/configuration_global.h`. v4.35p `src/lora_functions.cpp`.
- **Dauer des MC5-Frames:** Das mittlere MC5-Frame von 35 Byte dauert bei SF10 247 ms, das längste von 254 Byte 1.127 ms (Anhang E). Beides liegt in der Sperrzeit von mindestens 2 s.
- **Folge:** Jeder MC4-Knoten mit v4.40a oder v4.35p, der das MC4-Frame gehört hat, schweigt, solange das MC5-Frame läuft. Eine Kanalabfrage, die MC5 erkennt, braucht er dafür nicht.

**Kürzere Sperrzeit auf upstream `dev`:**

- **Was:** Seit dem 25.10.2026 verkürzt die Firmware die Pause nach einem fremden Frame, wenn das eigene nächste Frame schon lange in der Sendewarteschlange steht. Das offizielle v4.40a hat das nicht, das nächste offizielle Release voraussichtlich schon.
  - Ab 20 s Wartezeit: Pause 0,5 bis 1,5 s plus bis zu 175 ms Zufall. Meist sind es 1,5 s. Die 0,5 s gelten nur, wenn das eigene wartende Frame selbst sehr lang ist.
  - Ab 60 s Wartezeit: Pause 100 ms plus bis zu 175 ms Zufall.
  - Betroffen sind die Prioritäten 1 bis 3, also ACK, persönliche und Gruppennachrichten und weitergeleitete Nachrichten. POS und HEY halten weiter 5,5 s.
  - Auf fork-dev erreichen ACK-Frames die erste Stufe schon nach 6 s.
- **Code:** Commit `561c3fc6` auf upstream `dev`, `src/csma_timing.h`, Werte `src/configuration_global.h` auf fork-dev auf upstream `dev`.
- **Folge:** Die 1,5 s decken das längste MC5-Frame von 1.127 ms noch, mit wenig Reserve. Die 100 ms decken kein MC5-Frame. Auf einem vollen Kanal, auf dem Frames lange warten, sendet so ein Knoten in das MC5-Frame.
- **Was zu tun ist (Empfehlung DK5EN):** Die Pause nach einem empfangenen Frame wird in der offiziellen Firmware zur festen Regel: mindestens so lang wie das längste MC5-Frame plus Schutzlücke.
  - Die 100-ms-Stufe wird dafür angehoben, oder ihre Häufigkeit wird im Feld gemessen und hingenommen.
  - Die Regel muss vor dem nächsten offiziellen Release stehen. Sonst trägt ein Teil des Feldes die kurze Pause durch den ganzen Übergang (Abschnitt 8).

**Empfang im Übergang:**

- **Grundzustand:** Ein MC5-Knoten hört auf EU8.
- **Fenster:** Nach einem MC4-Frame eines MC5-fähigen Absenders schaltet er kurz auf das MC5-Profil. Erkennt er eine Präambel, empfängt er das MC5-Frame, sonst kehrt er zurück. Richtwert 100 ms, festzulegen auf dem Bench.
- **Umschaltzeit:** Der Empfänger muss umgeschaltet haben, bevor die Präambel des MC5-Frames endet. Bei SF10 dauern ihre 8 Symbole 33 ms. Vorher liest er das MC4-Frame aus dem Funkchip und stellt Spreizfaktor und Sync-Wort um. Wie lange das auf den Boards dauert, ist nicht gemessen.
- **MC5-fähiger Absender:** Woran ein Knoten ihn am MC4-Frame erkennt, ist offen. Kandidat ist die Firmware-Kennung im MC4-Trailer, zu prüfen (Abschnitt 8). Ersatzweise öffnet er das Fenster nach jedem MC4-Frame.
- **Kanalabfrage:** Sie bleibt im Übergang auf EU8. Fremde MC5-Frames laufen nur in der Pause nach einem MC4-Frame, in der der Knoten selbst hält. So hört seine Kanalabfrage MC5 mittelbar mit.
- **Schutzlücke:** Der Sender wartet nach dem MC4-Frame eine feste Zeit, bevor er das MC5-Frame beginnt. Sie richtet sich nach dem langsamsten Empfänger. Sie kostet keine Sendezeit, nur einen Teil der Sperrzeit. Länge auf dem Bench messen, auf allen Chip-Familien und beiden Funkbibliotheken.
- **Ersatz für die Schutzlücke:** eine längere MC5-Präambel. 8 zusätzliche Symbole kosten bei SF10 33 ms, das sind etwa 13 % des mittleren MC5-Frames von 247 ms. Eigene Rechnung.
- **Kein weiterer Aufwand:** keine abwechselnde Kanalabfrage auf zwei Profilen.
- **Nach der Umschaltung (Stufe 5):** Empfang und Kanalabfrage nur noch im MC5-Profil.

**Länderprofile:**

- **Präambel:** Seit 02.12.2026 nutzen alle Länderprofile und der manuelle Modus 8 Symbole, die 32 von EU sind stillgelegt (RF-EU-RETIRE-01, RF-EA-PRE-01).
- **Regel:** Das MC5-Profil folgt aus dem MC4-Profil des Landes. Frequenz und Bandbreite bleiben, der Spreizfaktor sinkt um eine Stufe (7.11). Präambel 8 in allen Profilen, ein MC5-Sync-Wort für alle Länder.
- **Warum Bandbreite und Frequenz bleiben:** Sie folgen dem Bandplan des Landes, im Vereinigten Königreich etwa 439,9125 MHz mit 125 kHz. Mehr Tempo über eine breitere Bandbreite müsste je Land regulatorisch geprüft werden.
- **Gleicher Kanal, gleiches MC5:** EA, EU8, US und PL teilen 433,175 MHz, 250 kHz, SF11 und Präambel 8. Die Regel gibt ihnen dasselbe MC5-Profil.
- **Sperrzeit:** Die CSMA-Zeiten hängen nicht vom Land ab. In allen festen Profilen dauert auch das längste MC5-Frame höchstens 1,25 s und liegt in der Sperrzeit von mindestens 2 s.
- **Reichweite nur für EU8 gerechnet:** Die Streckenbilanz in 7.11 stammt aus EU8. Für die Profile mit 125 kHz, die von SF10 auf SF9 gehen, gibt es keine Daten.

| Länder              | MC4-Profil heute                                                | MC5-Profil | MC5 zu MC4              | Besonderheit                                                                                      |
| ------------------- | --------------------------------------------------------------- | ---------- | ----------------------- | ------------------------------------------------------------------------------------------------- |
| EU8, EA, US, PL, EU | 433,175 MHz, 250 kHz, SF11, CR 4/6, Präambel 8                  | SF10       | 0,27                    | PL mit eigener Track-Frequenz 434,855 MHz. EU ist stillgelegt und läuft als EU8 (RF-EU-RETIRE-01) |
| UK, UK8             | 439,9125 MHz, 125 kHz, SF10                                     | SF9        | 0,25                    | CR 4/6 auf allen Boards, auf nRF52 bis 02.12.2026 4/5 (RF-UK-CR-01)                               |
| ON                  | 433,175 MHz, 125 kHz, SF10, CR 4/6                              | SF9        | 0,25                    | Gleiche Frequenz wie EU8, aber 125 kHz. ON und EU8 hören sich schon heute nicht                   |
| LA                  | 433,925 MHz, 125 kHz, SF10, CR 4/6                              | SF9        | 0,25                    | keine                                                                                             |
| VR2, 435, 436, 442  | 435,775 bis 442,000 MHz, 250 kHz, SF11                          | SF10       | 0,27                    | keine                                                                                             |
| 868                 | 869,525 MHz, 250 kHz, SF11                                      | SF10       | 0,27                    | Lizenzfreies Band mit Sendezeitgrenze, siehe Grenzen                                              |
| 915                 | 906,875 MHz, 250 kHz, SF11                                      | SF10       | 0,27                    | Lizenzfreies Band, Regeln des Landes nicht geprüft                                                |
| MAN, manuell        | 125 oder 250 kHz, SF6 bis SF12, 70 cm oder 869,4 bis 869,65 MHz | SF − 1     | wie das passende Profil | Untergrenze und lange Frames, siehe Grenzen                                                       |

- **Herkunft:** Länderprofile aus `src/country_profile.cpp`, Namen aus `src/lora_setchip.cpp`, manuelle Grenzen aus `src/lora_setchip.cpp`. Stand fork-dev `27326703` mit den Korrekturen RF-UK-CR-01, RF-EA-PRE-01 und RF-EU-RETIRE-01 vom 02.12.2026.
- **Zahlen:** Sendezeit des 35-Byte-Frames im MC5-Profil durch die im MC4-Profil mal 0,555, CR 4/5. Das Verhältnis 0,555 ist auf EU8 gemessen und für die anderen Länder übernommen. Eigene Abschätzung.

**Sync-Wort:**

- **Abstand:** Das MC5-Wort muss weit von 0x2B liegen. Mit 0x242B und 0x24B4 hörten sich RAK und Heltec trotz 60 Bins Abstand im zweiten Symbol, die Prüfung im Empfänger ist grob.
- **Gleich auf allen Chips:** SX126x, SX127x und LR2012 müssen es identisch senden. Der SX126x erreicht im zweiten Symbol höchstens etwa +61 Bins, der SX1278 kein negatives.
- **Belegt:** 0x2B nutzen MeshCom und Meshtastic, 0x12 ist der übliche private Standard, 0x34 nutzt LoRaWAN. Die Filterung gilt als undicht.
- **Auswahl:** durch Bench-Messung über alle Chip-Familien (Abschnitt 8). Hintergrund: [Sync-Wort-Messung](../syncword-onair-20261121.md), [Meshtastic](https://meshtastic.org/docs/overview/), [RadioLib-Diskussion](https://github.com/jgromes/RadioLib/discussions/1665)

**Grenzen:**

- **Schnellmodus:** Ein Knoten, der den Kanal dreimal belegt fand, wartet nach einem Empfang nur 100 ms (`CSMA_RAPID_RX_MS`, v4.40a `src/configuration_global.h`, v4.35p ebenso). Jedes MC5-Frame dauert länger. Auf einem vollen Kanal kann so ein Knoten in das MC5-Frame senden. Wie oft, zeigt erst die Empfangsquote im Feld (Abschnitt 6).
- **Verdeckte Knoten:** Wer das MC4-Frame nicht hörte, hält nicht. Das ist wie heute.
- **Spreizfaktoren trennen nur teilweise:** Messungen zeigen etwa −16 dB Gleichkanal-Unterdrückung über alle Spreizfaktoren. Ein starkes MC4-Signal zerstört ein MC5-Frame, geschützt wird es durch das Timing, nicht durch den Spreizfaktor. Hintergrund: [Croce et al.](https://iris.unipa.it/retrieve/handle/10447/301652/1028841/08267219.pdf)
- **Taub im Fenster:** Ein MC5-Knoten verpasst EU8-Frames, solange er im MC5-Profil hört. MC4-Knoten halten in dieser Zeit, betroffen sind nur Knoten im Schnellmodus.
- **Nicht auf dem Bench:** Sperrzeit, Umschaltzeit des Senders und Fenster sind im Code gelesen oder gerechnet, nicht gemessen.
- **Manuell mit hohem Spreizfaktor:** Mit 125 kHz und SF12 im MC4-Profil dauert das längste MC5-Frame bei SF11 etwa 5,0 s. Das liegt über der Sperrzeit von mindestens 2 s. Kurze Frames bleiben darunter, ein 35-Byte-Frame bei SF11 dauert etwa 1,0 s.
- **Manuell mit SF7 oder kleiner:** Darunter gibt es keine schnellere Stufe ohne SF6. SF6 verlangt auf dem SX127x den impliziten Header. MC5 trennt sich dort nur über Sync-Wort und erstes Byte.
- **868 MHz:** Im Teilband 869,40 bis 869,65 MHz gilt nach der ETSI-Regel eine Sendezeitgrenze von 10 % je Knoten. Im Übergang kostet das MC5-Frame zusätzlich etwa 27 % der MC4-Sendezeit. Im Konzept nicht nachgeprüft.
- **Reichweite:** SF10 trägt gerechnet 11,6 bis 24,1 % der heutigen Strecken nicht mehr (7.11).
- **Nur EU8 gemessen:** Der Mitschnitt stammt aus EU8. Wie viele Knoten welche Länderprofile nutzen, ist nicht bekannt.

| Option                                          | Bewertung                 | Grund                                                                                                                                                                                         |
| ----------------------------------------------- | ------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| F Eigenes Funkprofil, MC5 direkt nach MC4       | gewählt (02.12.2026)      | MC4 sieht MC5 nie, die Sperrzeit nach dem MC4-Frame deckt das MC5-Frame, Empfang über ein kurzes Fenster. Übergang etwa 1,27 mit SF10. Preis: Reichweite und kein MC5-Frame ohne MC4-Zwilling |
| A Erstes Byte außerhalb der MC4-Bytes           | gewählt, als zweite Stufe | Kein Zusatzbyte. Standardmuster bei MeshCore, Reticulum und 6LoWPAN (04 §9.1). Schützt, falls ein MC4-Knoten ein MC5-Frame doch empfängt                                                      |
| B Nur eigenes Sync-Wort, gleiches Profil        | verworfen                 | Trennt, spart aber keine Sendezeit, und ein MC5-Knoten müsste zwei Wörter hören                                                                                                               |
| C Andere Coding Rate                            | keine Trennung            | MC4 dekodiert jede Rate und gibt die Bytes an die Firmware. CR 4/5 bleibt als Hebel im MC5-Profil                                                                                             |
| D MC5-Teil an das MC4-Frame hängen              | verworfen                 | Koppelt die Formate, Relays schreiben den Pfad um, nicht validiert (04 §9.3 D). In verschiedenen Profilen nicht möglich                                                                       |
| E Fähigkeits-Flag                               | ergänzend, offen          | Senkt die Last auf MC4-Strecken, braucht Lernen der Nachbarn und einen Bench-Test                                                                                                             |
| G Abwechselnde Kanalabfrage auf beiden Profilen | verworfen                 | Braucht eine längere MC5-Präambel und frisst einen Teil der Ersparnis. MC4-Knoten blieben für MC5 blind                                                                                       |
| H Empfang mehrerer Spreizfaktoren zugleich      | später                    | Kann erst der LR2012, das Feld hat SX126x und SX127x (4.8)                                                                                                                                    |

### 4.2 Nachrichten-ID und Doppelerkennung

**Entscheidung (18.12.2026, ersetzt die frühere Wahl "12 Bit plus Breitform"):** Jedes MC5-Frame trägt die volle 32-Bit-ID unverändert wie MC4: 10 Bit Zähler, 2 Wiederholungsbits, 20 Bit Knotenanteil. Die ID ist der Schlüssel zur Doppelerkennung wie in MC4. Das Breitform-Bit und die 12-Bit-Form entfallen.

**Prämissen:** Die 20 Bit Knotenanteil der MC4-ID (aus der MAC-Adresse) lassen sich aus dem Rufzeichen nicht zurückrechnen. Sie gleichen dem zuerst gesehenen Wert in 98,0 % der Nicht-Steuerframes, aber nur in 13,5 % der Steuerframes (05a §5.1). Dieselbe ID in beiden Kopien verknüpft MC4- und MC5-Frame, ordnet ein ACK zu und stimmt mit dem Server überein.

| Option                  | Bewertung | Grund                                                                                                                               |
| ----------------------- | --------- | ----------------------------------------------------------------------------------------------------------------------------------- |
| A Immer 32 Bit          | gewählt   | Wie MC4, keine Sonderregeln. 2,5 Byte mehr in jedem Frame, gerechnet etwa 10 ms bei SF10                                            |
| B 12 Bit plus Breitform | verworfen | Bis 2026-12-18 gewählt. Spart 2,5 Byte, aber die ID ist nicht rückrechenbar und der Zähler über 999 braucht eine Sonderform         |
| C 12 Bit ohne Breitform | verworfen | Die 0,28 % der Ereignisse mit Zähler über 999 gingen verloren, die Forderung "keine sichtbare Information geht verloren" (Q1 in 00) |

- **Folge:** Die MC4-ID bleibt aus MC5 ablesbar. Das ACK vom Gateway hat 6 statt 5 Byte, ohne Hash und ohne Zuordnung von ID zu Rufzeichen (4.5). Format: 13-mc5-frame-format.md.

### 4.3 Rufzeichen

**Anforderung (DK5EN, 01.12.2026):** Der Absender geht im Klartext hinaus, zum Beispiel `DK5EN` für DK5EN-98. Die SSID folgt als ein Binärbyte, der Bindestrich entfällt. Alles danach ist binär. Das DM-Ziel bleibt zur Basis 37.

**Prämissen:**

- **Lesbar ohne Decoder:** Jeder Empfänger, jeder Mitschnitt und jeder Hex-Dump zeigt, wer sendet, ohne MC5-Tabellen oder Bitlayout. Das hilft der Stationskennung, der Fehlersuche und dem Nebeneinander mit Fremdgeräten auf der QRG.
- **Byte-Grenze:** Klartext ist nur lesbar, wenn er auf einer Byte-Grenze beginnt. Darum steht er direkt nach dem Typbyte, ab Byte 1, vor dem Bitstrom.
- **Zeichen:** Alle Grundrufzeichen des Mitschnitts bestehen aus A bis Z und 0 bis 9, Länge 5 bei 26,0 % und 6 bei 74,0 % der Vorkommen (05a §5.2). Diese Bytes liegen in 0x30 bis 0x5A, also unter 0x80.

**SSID-Byte:**

- **Ende und SSID in einem Byte:** Bit 7 gesetzt markiert das Ende des Rufzeichens, die Bits 0 bis 6 tragen die SSID. Ein Längenfeld entfällt.
- **Werte:** 0x80 heißt keine SSID, 0x81 bis 0xE3 sind die SSID 1 bis 99. Die Formen mit führender Null, `-00` bis `-09`, liegen auf 0xE4 bis 0xED. Damit entfällt das Escape-Bit, das im Prototyp nur für diese Formen nötig war.
- **Beispiel:** DK5EN-98 ist `44 4B 35 45 4E E2`, also 6 Byte. Im Prototyp waren es 5 Byte, in MC4 mit Trennzeichen 9.

**Kosten, eigene Abschätzung:**

- **Bytes:** Im Mittel 5,74 mal 8 plus 8 gleich 54 Bit gegen 40,3 Bit im Prototyp. Das sind etwa 1,7 Byte mehr je Frame.
- **Sendezeit:** Auf EU8 trägt ein Block von 6 Symbolen 44 Bit und dauert 49 ms. 13,6 Bit mehr kosten im Mittel etwa 15 ms je Frame, das sind etwa 3 % des mittleren MC5-Frames von 503 ms.
- **Verhältnis:** MC5 zu MC4 steigt damit von 0,555 auf etwa 0,57. Der Prototyp ist mit Klartext-Absender noch nicht nachgerechnet (Abschnitt 8).

**Nebenwirkung auf die Koexistenz:** Bytes 1 bis 4 sind jetzt die ersten vier Zeichen des Absenders, nicht mehr ID-Bits. Damit entfällt der systematische Fall aus 3.3, in dem die MC5-Kopie die ID der eigenen MC4-Kopie trägt. Ein Treffer setzt eine offene MC4-ID aus genau diesen vier druckbaren Zeichen voraus. Die Rate wird per Host-Test belegt, nicht angenommen.

| Option                                       | Bewertung                                        | Grund                                                                                           |
| -------------------------------------------- | ------------------------------------------------ | ----------------------------------------------------------------------------------------------- |
| A Basis 37 plus Escape                       | für den Absender ersetzt, bleibt für das DM-Ziel | 40 Bit, jedes Frame für sich dekodierbar, aber auf der Luft nicht lesbar                        |
| B ASCII mit Längenfeld                       | verworfen                                        | 5 Bit Länge bricht die Byte-Grenze des Klartexts oder kostet ein ganzes Byte                    |
| C Gelernte Rufzeichentabelle                 | verworfen                                        | Ohne Tabelle nicht lesbar, verletzt die Forderung, dass jedes Frame allein dekodiert (Q5 in 00) |
| D ASCII ohne Bindestrich plus SSID-Byte      | gewählt für den Absender                         | Lesbar, byte-ausgerichtet, das SSID-Byte beendet das Rufzeichen. Etwa 1,7 Byte mehr als A       |
| E ASCII mit Bindestrich und SSID als Ziffern | verworfen                                        | `-98` kostet 3 statt 1 Byte und braucht trotzdem ein Endezeichen                                |

### 4.4 Position und Sensorwerte

**Entscheidung:** Typisierte Felder mit einer Präsenz-Bitmap, Kommentar als Text.

**Prämissen:** 98,57 % der verschiedenen POS lassen sich zeichengleich zurückrechnen, der Rest bleibt als Rohtext hinter einem Formbit (05a §5.4).

| Option                       | Bewertung | Grund                                                                                      |
| ---------------------------- | --------- | ------------------------------------------------------------------------------------------ |
| A Typisierte Felder          | gewählt   | 55 % weniger Bytes bei POS, 47 % weniger Sendezeit (05a §4)                                |
| B Delta zur letzten Bake     | verworfen | Optimistisch 6,6 % der POS-Sendezeit, zustandsbehaftet, Neusync bei jedem verpassten Anker |
| C Profil-Id für die Bitmap   | MC5.1     | Spart etwa 1,5 Byte je POS, im Prototyp nicht umgesetzt                                    |
| D Gröbere Höhe oder Batterie | verworfen | Spart etwa 1 Byte, verliert aber Werte (Q1 in 00)                                          |

### 4.5 HEY und ACK

**Entscheidung:** HEY als Regelformat mit Berichten je Relay. ACK mit 6 Byte und der vollen 32-Bit-ID des quittierten Frames, ohne Hash (Entscheidung vom 18.12.2026, ersetzt das ACK mit 5 Byte und Hash).

**Prämissen:** MC4 ordnet ein ACK über die volle 32-Bit-ID zu. Mit nur 12 Bit Zähler teilen 71,5 % der quittierten IDs ihren Zähler mit dem ACK eines anderen Absenders, mit Hash 0,0 % (05a §5.5). Die volle ID ordnet wie in MC4 eindeutig zu und braucht keine Zuordnung von ID zu Rufzeichen.

| Option                     | Bewertung | Grund                                                                                                       |
| -------------------------- | --------- | ----------------------------------------------------------------------------------------------------------- |
| A ACK 6 Byte mit voller ID | gewählt   | Wie MC4, kein fremdes ACK wird angenommen, gleiche Sendezeit wie mit 5 Byte                                 |
| B ACK 5 Byte mit Hash      | verworfen | Bis 2026-12-18 gewählt. Braucht einen Zwischenspeicher von ID zu Rufzeichen und teilt den Zähler auf 12 Bit |
| C ACK 3 Byte nur Zähler    | verworfen | Ein Knoten nähme ein fremdes ACK mit seinem Zähler an                                                       |
| D HEY als Rohtext lassen   | verworfen | Das HEY ist 36 % der gehörten Ereignisse, die Typisierung spart dort 65,9 % Bytes                           |

- **Lücke: HN fehlt in MC5.** Das MC5-HEY kennt nur 1 Bit für H oder HG (3.2). Den Nachbarschaftsbericht HN gibt es in diesem Konzept nicht. Diese Lücke muss die Spezifikation schließen.
  - **HN heute:** Frame-Typ `@` an Ziel `HN`, Hop-Budget 0, wird nie weitergeleitet. Inhalt: wen der Knoten direkt hört, mit SNR, höchstens 8 Einträge, SNR ab -16 dB, gehört in den letzten 60 min, alle 15 min (`nbrReportTick()` und `sendNbrReport()` in `src/loop_functions.cpp`, `NBR_REPORT_INTERVAL_S` in `src/configuration_global.h`, Berichtsformat in `src/nbr_matrix.h`).
  - **Wer sendet:** bis 2026-12-16 nur Knoten ohne Relay- und Gateway-Betrieb (Prüfung in `nbrReportTick()`), gerade die Relays meldeten also nicht, wen sie hören. Seit 2026-12-17 sendet die MC4-Fork-Firmware HN von jedem Knoten, Relays und Gateways eingeschlossen (HN-RELAY-01); das HEY-Trickle-Maximum ist 30 min, HN bleibt bei 15 min. Das ist der MC4-Feldversuch zu Entscheidung 12.
  - **Warum es zählt:** Nur HN belegt eine Strecke in Senderichtung des Nachbarn. Weitergeleitete HEY belegen Strecken nur zum Hörer hin. Gezielte Wege aus der Nachbartabelle und die Meldung von Hash-Kollisionen im 2-Hop-Umkreis brauchen HN (4.9).
  - **Kosten in MC5:** mit 2-Byte-Hash und 1 Byte SNR je Eintrag etwa 24 Byte für 8 Einträge, heute bis etwa 112 Byte. Eigene Abschätzung.
- **Kein Klartext im ACK:** Das ACK trägt weder das Rufzeichen des Gateways noch den Absender im Klartext, wie heute. Die Anforderung aus 4.3 gilt für das ACK nicht. Mit Klartext-Absender wüchse es von 5 auf etwa 10 Byte, eigene Abschätzung aus 8 + 54 + 15 Bit.

### 4.6 Text und Erweiterbarkeit

**Entscheidung:** Text als UTF-8 im Rest des Frames. Version in 3 Bit. Ein unbekannter Typ oder eine unbekannte Version wird verworfen und nicht weitergeleitet.

**Prämissen:** Ein Frame, das ein Knoten nicht versteht, darf keine Wirkung haben. So lässt sich MC5.1 ohne zweiten Übergang einführen (Q4 in 00).

| Option                       | Bewertung | Grund                                                          |
| ---------------------------- | --------- | -------------------------------------------------------------- |
| A Bitlayout mit Versionsbits | gewählt   | Kleinste Frames, Erweiterung über Version und reservierte Bits |
| B Protobuf oder CBOR         | verworfen | Ein Byte Tag je Feld kostet mehr als ein Bitlayout (04 §11)    |
| C Textfeld mit Längenbyte    | verworfen | Die LoRa-Länge liefert dieselbe Information ohne Byte          |

### 4.7 Dateiübertragung als MC5-Erweiterung

**Richtung:** Dateiübertragung ist erwünscht und wird eine MC5-Erweiterung mit eigenem binärem Frame-Typ. Sie läuft im MeshCom-Protokoll mit, nicht daneben. Ein Direktlink-Modem über KISS ist nicht auf der Roadmap. Noch nicht spezifiziert und nicht entschieden (Abschnitt 8).

- **Start erst nach der Umschaltung (DK5EN, 02.12.2026):** Im Übergang empfängt ein Knoten nur MC5-Frames, die auf ein MC4-Frame folgen (3.3). Ein Dateiblock hat kein MC4-Gegenstück. Die Dateiübertragung beginnt darum mit MC5 allein, in Stufe 5.
- **Verworfen für den Übergang:** Ein kurzes MC4-Frame kündigt den Transfer an, beide Stationen bleiben dann im MC5-Profil. Sie wären so lange taub für MC4, und Relays bräuchten dieselbe Regel.

- **Herkunft:** Upstream-Issue #1344 "KISS Direct RF Mode" vom 27.11.2026, Antwort DK5EN vom 01.12.2026, Label `MeshCom 5.0`. IK5XMK hat den Antrag am 03.12.2026 abgeschlossen, das Issue kann geschlossen werden.
- **Bedarfsträger:** David IK5XMK ist ein wichtiger Abnehmer dieser Funktion. Er hat ein eigenes Werkzeug gebaut und auf der Luft getestet. Seine Anforderungen zu Dateigröße, Wartezeit und Gateway-Nähe sind angefragt.
- **Anwendung:** Strukturierte Daten von A nach B, etwa eine Liste benötigter Güter zwischen zwei hoch gelegenen Stationen ohne Internet. Später kleine Bilder und kurze Sprachclips. Der Schwerpunkt ist Notfunk (EMCOMM).

**Prämissen:**

- **Gleiche QRG:** Jede Übertragung belegt den Kanal für alle Knoten in Reichweite. Ein Frame mit Hop 0 bleibt auf der Luft, nur der Relay entfällt.
- **Prioritäten bleiben:** Menschlicher Verkehr geht vor Dateiblöcken. Heute sortiert jeder Knoten seine Sendewarteschlange in fünf Klassen, eine höhere Klasse wartet auch kürzer vor dem Kanalzugriff (Tabelle unten).
- **Alle Teilnehmer:** Firmware, Clients, die MeshCom-App und die zentrale Server-Infrastruktur müssen den Frame-Typ kennen. Eine Erweiterung, die nur zwei Knoten verstehen, ist ein Bruch des Protokolls.
- **Keine Verschlüsselung:** Verschlüsselte Inhalte sind im Amateurfunk in Italien, Deutschland und Österreich nicht erlaubt. MeshCom lässt sie nicht zu.

| Priorität      | Frames                                                       |
| -------------- | ------------------------------------------------------------ |
| 1 (höchste)    | ACK und persönliche Nachrichten                              |
| 2              | Gruppennachrichten, Rundruf, eigene Position und eigenes HEY |
| 3              | weitergeleitete Nachrichten                                  |
| 4              | weitergeleitete Positionen                                   |
| 5 (niedrigste) | weitergeleitete HEY                                          |

Quelle: `src/configuration_global.h`, `src/txring_functions.cpp`, Wartezeit je Klasse `src/csma_timing.h`.

**Anforderungen an das Format:**

- **Binär:** Dateidaten reisen als Rohbytes. Kompression ja, Base64 nein, weil Base64 jeden Block um ein Drittel verlängert.
- **Sendezeit-Budget:** Eine Übertragung bekommt einen festen Anteil des Kanals und darf die QRG nicht überlasten.
- **Eigene Priorität:** Dateiblöcke und ihre Quittungen liegen unter dem menschlichen Verkehr, nicht in Klasse 1.
- **Latenz:** Nicht über mehrere Hops auf ein Ende-zu-Ende-ACK je Block warten. Mehrere Blöcke senden und gesammelt quittieren.
- **Fehlerfrei:** Prüfsumme je Block und je Datei. Nur fehlende Blöcke werden wiederholt.
- **Routing:** Relays und Gateways erkennen einen Transfer-Frame und behandeln ihn als Transfer, nicht als Folge einzelner Texte. Blöcke an eine einzelne Station nutzen die gezielte Weiterleitung, damit nicht jeder Relay jeden Block wiederholt (4.9).
- **Server:** Der Server versteht binäre Transfers und hilft mit Pufferung und Wiederholung. In den Tests von IK5XMK kamen mehrere Blöcke nur über den Server an.
- **Authentisierung:** Im Notfunk muss der Empfänger den Absender prüfen können. Das leistet eine Signatur, der Inhalt bleibt lesbar. Ihr Prüfwert ist 64 Byte roh, als Text 88 Zeichen Base64 oder 128 Hex. Nur ein binäres Format trägt ihn sinnvoll.

| Option                                          | Bewertung | Grund                                                                                                                                      |
| ----------------------------------------------- | --------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| A Eigener binärer MC5-Frame-Typ für Transfers   | gewählt   | Rohbytes, eigene Priorität, Relays, Gateways und Server können ihn erkennen und steuern                                                    |
| B Datei als APRS-Textnachrichten über KISS      | verworfen | Etwa die Hälfte jedes Frames ist Umschlag, jeder Block landet in Priorität 1 und wartet auf ein eigenes ACK. Gemessen etwa 0,5 Byte/s      |
| C KISS Direct RF: Hop 0 und Server-Flag gesetzt | verworfen | Verlässt das MeshCom-Protokoll, gibt dem Server-Flag eine zweite Bedeutung, belegt trotzdem die QRG und scheitert ohne direkte Funkstrecke |

**Sprachclips:**

- **Ziel:** Sprachclips mit 1,2 bis 8 kBit/s, nicht 48 kBit/s. 48 kBit/s Opus ist Musikqualität, etwa das Fünfzehnfache dessen, was Sprache braucht, und passt auch in die schnellste LoRa-Einstellung bei 250 kHz nicht.
- **Maßstab NFM:** Ein 25-kHz-NFM-Kanal überträgt Sprache von etwa 300 bis 3.000 Hz. Digital erreicht M17 mit Codec2 diese Qualität bei 3,2 kBit/s, DMR und D-STAR mit AMBE bei etwa 2,4 kBit/s ohne Fehlerschutz. Opus klingt bei 6 bis 8 kBit/s deutlich besser als NFM.
- **Clip statt Live:** Ein Sprachclip ist eine Datei. Er wird aufgenommen, übertragen und nach dem Empfang abgespielt. Live-Sprache ist kein Ziel.
- **Kodierung in der App:** Die App kodiert und dekodiert, der Knoten trägt nur Bytes. Die CPU des Knotens spielt keine Rolle, ein Codec lässt sich ohne Firmware-Änderung tauschen.
- **Codec-Kennung:** Die Metadaten eines Transfers tragen eine Codec-Kennung. So stehen Codec2 und Opus nebeneinander.
- **Codec2 auf EU8:** 1.200 bis 3.200 Bit/s, gebaut für den Amateurfunk, verständlich, aber etwas robotisch. Für Notfunk und den langsamen Kanal.
- **Opus auf einer schnellen Spur:** 6 bis 8 kBit/s, offen, lizenzfrei, in jedem Telefon vorhanden. Minimum 6 kBit/s, darum nur mit SF7 oder SF8, etwa über das Zwei-Geschwindigkeits-Modem (4.8).
- **Verworfen:** AMBE ist proprietär und lizenzpflichtig. Neuronale Codecs wie Lyra oder die neueren FreeDV-Modi klingen bei 1,6 bis 3 kBit/s besser, sind aber schwerer und noch nicht gefestigt. Später prüfen.

| Spreizfaktor bei 250 kHz, CR 4/5 | Brutto      |
| -------------------------------- | ----------- |
| SF7                              | 10,9 kBit/s |
| SF8                              | 6,3 kBit/s  |
| SF9                              | 3,5 kBit/s  |
| SF10                             | 2,0 kBit/s  |
| SF11, EU8 heute mit CR 4/6       | 0,9 kBit/s  |

| Clip von 60 s      | Größe  | Sendezeit je Hop auf EU8 | Sendezeit je Hop bei SF7 |
| ------------------ | ------ | ------------------------ | ------------------------ |
| Codec2 1.200 Bit/s | 9 KB   | etwa 80 s                | etwa 7 s                 |
| Codec2 3.200 Bit/s | 24 KB  | etwa 3,6 min             | etwa 18 s                |
| Opus 6 kBit/s      | 45 KB  | etwa 6,7 min             | etwa 33 s                |
| Opus 48 kBit/s     | 360 KB | etwa 54 min              | etwa 4,4 min             |

Eigene Rechnung mit `Bitrate = SF mal BW / 2^SF mal 4/(4+CR)`, ohne Umschlag, Präambel und Relays. KB heißt 1.000 Byte. Jeder Relay kostet dieselbe Sendezeit noch einmal.

Nach der Umschaltung läuft der Kanal mit SF10 und CR 4/5 bei brutto 2,0 kBit/s. Die Sendezeiten der Spalte EU8 sinken dann auf etwa 45 %.

**Bilder gleicher Größe:** Dieselben Dateigrößen als Foto im Format 4:3. Die Sendezeit ist dieselbe wie beim Clip in derselben Zeile.

| Größe wie Clip      | JPEG Qualität 80                  | PNG 24 Bit | PNG 256 Farben                |
| ------------------- | --------------------------------- | ---------- | ----------------------------- |
| 9 KB, Codec2 1.200  | 224 x 168                         | 80 x 60    | 120 x 90                      |
| 24 KB, Codec2 3.200 | 416 x 312                         | 132 x 99   | 200 x 150                     |
| 45 KB, Opus 6k      | 620 x 465                         | 186 x 140  | 296 x 222                     |
| 360 KB, Opus 48k    | etwa 1.900 x 1.400, hochgerechnet | 552 x 414  | etwa 950 x 710, hochgerechnet |

- **Messung:** 01.12.2026 mit acht Kodak-Testfotos (kodim01, 03, 05, 07, 13, 15, 19, 23 von r0k.us/graphics/kodak), Mittelausschnitt 4:3, verkleinert mit Lanczos, Pillow. JPEG mit Qualität 80, optimierten Huffman-Tabellen und Farbunterabtastung 4:2:0, ohne Metadaten. PNG optimiert, 256 Farben per Quantisierung. Angegeben ist der Median. Die Maße treffen die Zielgröße auf 8 % genau, gemessen 8,7 bis 9,7, 22,2 bis 24,5, 44,0 bis 46,2 und 361 KB.
- **Streuung:** Die Größe hängt stark vom Motiv ab. Bei 320 x 240 liegt JPEG Qualität 80 zwischen 9,4 und 28,0 KB, Median 15,4 KB. Ein detailreiches Foto braucht bei gleicher Größe also kleinere Maße.
- **Hochgerechnet:** Die Testfotos haben 768 x 512 Pixel. Die Zeilen über 640 x 480 sind mit fallenden Bit je Pixel hochgerechnet, JPEG etwa 1,0 und PNG mit 256 Farben etwa 4,2, nicht gemessen.
- **JPEG für Fotos:** JPEG braucht bei Qualität 80 etwa 1,3 bis 1,9 Bit je Pixel, PNG mit 24 Bit 12 bis 16. Ein Foto als PNG hat bei gleicher Dateigröße nur ein Neuntel bis ein Zwölftel der Pixel.
- **PNG für Grafik:** Karten, Skizzen und Screenshots mit glatten Flächen komprimiert PNG weit besser als ein Foto. Für sie gelten die PNG-Spalten nicht, sie fallen deutlich größer aus.

**Messung IK5XMK, Werkzeug `mc_kiss_transmission.py`, nicht veröffentlicht. Empfangslog vom 30.09.2026 und Konsolenausgaben, zugesandt am 28.11.2026:**

- **Verfahren:** Datei mit zlib komprimiert, in 60-Byte-Blöcke geteilt, Base64, je Block eine nummerierte DM über KISS/TCP. Vor dem Senden READY? und OKREADY, dann START, DATA, END. Je Block bis 45 s Warten auf das ACK, bis 5 Versuche.
- **Ergebnis:** 432 Byte, komprimiert 37 Byte in einem Block, 115 s. 447 Byte, komprimiert 272 Byte in fünf Blöcken, etwa 9 Minuten. Das sind rund 0,5 Byte/s Nutzlast. Eine Datei von 10 KB belegte den Kanal stundenlang.
- **Wiederholungen:** Mehrere Records liefen zwei- bis dreimal, weil ACKs über mehrere Hops spät kamen. Jede Wiederholung flutet erneut.
- **Pfad:** Im Empfangslog erscheint der Sender nie als direkt gehört, nur über Relays und den Server. Mit Hop 0 wäre die Übertragung vermutlich gescheitert. Das ist aus der Spalte "via" gelesen, Annahme.
- **Umschlag:** Ein Block trägt 60 Byte Daten in rund 140 Byte Frame, etwa 1,4 s Sendezeit auf EU8 je Aussendung. Eigene Rechnung, nicht gemessen.

<details>
<summary>Vorschlag KISS Direct RF aus Issue #1344 und Gründe der Ablehnung</summary>

- **Vorschlag:** Neuer KISS-Schalter "Direct RF", Vorgabe EIN. Jede Nachricht eines KISS-Clients und ihr ACK gehen mit `max_hop = 0` und gesetztem Server-Flag hinaus, Header-Byte 5 = 0x80. Relays wiederholen nicht, Gateways laden nicht hoch.
- **Server-Flag:** Heute heißt es "ein Gateway hat das schon hochgeladen". Andere Gateways senden dann kein Gateway-ACK (`src/lora_functions.cpp`) und laden nicht hoch. Der Vorschlag macht daraus "nie hochladen".
- **Unterscheidbarkeit:** Eine normal weitergeleitete Nachricht kommt beim letzten Hop ebenfalls mit Hop 0 und Server-Flag an. Der Empfänger kann Direct RF nicht von normalem Verkehr trennen.
- **Vorgabe EIN:** Für alle bisherigen KISS-Nutzer kämen Nachrichten an Stationen außer direkter Reichweite nicht mehr an, ohne Meldung an den Client.
- **Belegung:** Jeder Knoten in Reichweite empfängt die Frames und wartet mit eigenem Senden. Ein Knoten, der nur eine der beiden Stationen hört, sendet hinein. Für die übrigen Stationen ist das eine Störung.
- **Weitere Punkte aus der Antwort:** Das Werkzeug bietet Verschlüsselung an, die auf der Luft nicht erlaubt ist. Ein aus dem Internet erreichbarer KISS-Port braucht KISS Auth, sonst kann jeder unter dem Rufzeichen des Betreibers senden.

</details>

**Abschluss des Antrags (IK5XMK, 03.12.2026):** David verfolgt KISS Direct RF in der ursprünglichen Form nicht weiter und trägt die MC5-Richtung mit. Quelle: sein Schreiben „Final considerations on data transfer via KISS“, 03.12.2026.

- **Zustimmung:** binäre Übertragung ohne Base64, Kompression, Sammel-Quittung mit gezielter Wiederholung fehlender Blöcke, eigene Priorität für Transfers, Sendezeit-Budget, Signatur des Absenders, Unterstützung durch Relays, Gateways und Server. Die Verschlüsselung entfernt er aus seinem Werkzeug.
- **Sein Kernanliegen löst MC5:** Nicht jeder Relay soll jeden Block wiederholen, auch fern der beiden Stationen. Das leistet die gezielte Weiterleitung (4.9): Nur die Relays auf dem Weg senden.
- **Dauer ist nicht Belegung:** Ein Transfer über mehrere Minuten belegt den Kanal nicht durchgehend. Verteilt gesendete Blöcke lassen Lücken für andere. Ein Transfer hält die normalen Regeln des Kanalzugriffs ein: Kanalabfrage vor dem Senden, Wartezeit, Priorität. Ziel war nie ein exklusiver Kanal.
- **KISS-Verkehr regeln, unabhängig von MC5:** Sein Hinweis trifft zu. Heute nimmt ein Knoten bis zu 8 Injektionen je Sekunde über KISS an (`src/kiss_functions.cpp`). Jede geht über denselben Weg wie eine Nachricht des Nutzers (`:349`), mit gleicher Priorität und vollem Hop-Budget. Es bremst nur der allgemeine Rückstau des Sendepools. Jede KISS-Anwendung kann so das Netz fluten.
  - Vorschlag IK5XMK: eigene, niedrigere Priorität für KISS-Frames, Mindestabstand zwischen Sendungen, Sendezeit-Budget je Zeitfenster, Grenze für Wiederholungen, Pause, solange Nachrichten von Nutzern warten. Die Firmware regelt das, nicht die Anwendung.
  - Geht auf MC4 ohne Formatänderung. Im Backlog als KISS-RATE-01.
- **Eigene Frequenz für KISS: nicht weiterverfolgt.** Ein Knoten mit einem Funkmodul wäre in diesem Betrieb für das Netz taub. Eine Frequenz zwischen 433,175 und 433,775 MHz braucht eine Prüfung gegen den Bandplan. Der Gedanke gehört zum zweiten Funkprofil und zum Backbone (4.8), nicht zu einem KISS-Schalter.

### 4.8 Durchsatz: Zwei-Geschwindigkeits-Modem und Backbone

**Stand:** Gedanken DK5EN vom 01.12.2026, frühes Stadium. Nichts davon ist spezifiziert oder entschieden. MC5 soll den Weg dafür offen halten.

**Ausgangslage:**

- **Brutto etwa 900 Bit/s:** EU8 mit SF11, BW 250 kHz und CR 4/6 überträgt 11 mal 4/6 Bit je Symbol von 8,192 ms, das sind 895 Bit/s. Eigene Rechnung.
- **Umschlag:** Davon geht viel an Protokoll-Overhead verloren. Heute sind 53 % der gehörten Bytes kein Nutzinhalt, Präambel und Header kosten 166 ms je Frame (Kernfakten, 00 §1, 05 §1).
- **Flutung:** Rundruf und Wiederholung durch die Relays kommen noch obendrauf. Jeder Relay sendet dasselbe Frame erneut.
- **Bedarf:** Dateiübertragung und Sprachclips aus 4.7 brauchen deutlich mehr Durchsatz, als EU8 liefert.

**Laufzeit: die Wartezeiten bestimmen sie, nicht der Spreizfaktor**

- **Zwei Größen:** Die Kanalbelegung ist der Anteil der Zeit, in dem gesendet wird. Die Laufzeit ist die Zeit, bis eine Nachricht ankommt. MC5 und das Funkprofil senken die Belegung.
- **Was die Laufzeit bestimmt:** Vor jedem Senden wartet ein Knoten 3,0 s bei ACK, persönlicher und Gruppennachricht, 4,5 s als Relay und 5,5 s bei POS und HEY, dazu 0 bis 350 ms Zufall. Jedes empfangene Frame startet die Wartezeit neu (`src/configuration_global.h`, `src/csma_timing.h`).
- **Beispiel:** Ein Text über 4 Relays wartet mindestens 4 mal 4,5 s, also 18 s, bei jedem Spreizfaktor. Eine verlorene Sendung wiederholt der Absender erst nach etwa 40 s (`src/lora_functions.cpp`).
- **Im Übergang:** Die Wartezeiten bleiben, denn sie schützen das MC5-Frame (4.1).
- **Nach der Umschaltung (Vorschlag DK5EN):** Die Wartezeiten sinken mit der Symboldauer, bei SF10 auf etwa die Hälfte. Nicht gerechnet und nicht simuliert. Zu prüfen ist, ob kürzere Pausen bei gleicher Knotenzahl mehr Kollisionen bringen (Abschnitt 8).

**Zwei-Geschwindigkeits-Modem (OE1KFR):**

- **Was:** Rainer OE1KFR experimentiert mit einem Modem, das zwei Geschwindigkeiten nutzt. Nach Aussage DK5EN mit großem Erfolg.
- **Voraussetzung Sync-Wort:** Zuerst musste das LoRa-Sync-Wort vereinheitlicht werden, siehe unten.
- **Nächste Schritte OE1KFR:** Er will sich Multi-SF und Fast CAD des LR2012 ansehen.
  - **Multi-SF:** Nach dem Namen der Empfang mehrerer Spreizfaktoren, also mehrerer Geschwindigkeiten, auf einem Kanal. Laut OE1KFR mit einigen Einschränkungen, welche, ist noch nicht beschrieben.
  - **Fast CAD:** Schnellere Kanalabfrage vor dem Senden. OE1KFR bezweifelt, dass schnelleres Erkennen der Kanalbelegung viel hilft.
- **Bezug zu MC5:** MC5 selbst läuft bereits in einem eigenen, schnelleren Profil (4.1). Offen ist, ob eine weitere Geschwindigkeit für Dateien und Sprache eigene Frame-Typen braucht. Das gehört in die Kennung des ersten Bytes und in den Rollout.

**Sync-Wort vereinheitlicht (OE1KFR, upstream seit 23.11.2026):**

- **Problem:** Die nRF52-Boards RAK4631, Heltec T114 und T-Echo schrieben das Sync-Wort als `0x242B` roh in die Register, alle ESP32-Boards senden `0x24B4`. SX126x und SX127x tolerieren das, der neue Semtech LR2012 verwirft jedes nRF52-Frame mit einem Header-CRC-Fehler.
- **Messung:** OE1KFR nahm jedes Board mit einem RTL-SDR auf, DK5EN vermaß beide Sync-Symbole. Hintergrund: [Sync-Wort-Messung](../syncword-onair-20261121.md).
- **Testreihe OE1KFR:** Logs mit einem E22 als OE1KFR-1, mit Mesh zwischendurch ein und aus, und einem LR2012 als OE1KFR-8. Dazu zwei RAK als OE1KFR-3 und OE1KFR-12, dieser als Gateway, beide mit `0x24B4`. Ergebnis laut OE1KFR: sauber, Testreihe abgeschlossen. Ein längerer Log wäre möglich.
- **Empfehlung OE1KFR:** eine Helper-Funktion, die das globale Sync-Wort umrechnet, damit es nur eine Stelle gibt, wo es gesetzt wird. Das ungenutzte 2-Byte-Define in `configuration_global.h` streichen, es war byte-verdreht und falsch.
- **Umsetzung:** Commit `154014dc` von Rainer Fritz OE1KFR, direkt auf upstream `dev` am 23.11.2026, nicht als eigener PR. Alle drei Empfehlungen sind darin:
  - **Helper:** `loraSyncWordSx126x()` rechnet `0xXY` in die Registerform `0xX4Y4` um, für 0x2B also `0x24B4` (`src/lora_syncword.h`).
  - **Eine Stelle:** `SYNC_WORD_SX127x` mit 0x2B gilt für alle Boards, `SYNC_WORD_LORA_APRS` mit 0x12 für den APRS-Modus (`src/configuration_global.h`).
  - **Define gestrichen:** `SYNC_WORD_SX127x_2BYTE` mit `0x2b24` ist weg. Ein PR nur dafür, #1283 von tkuschel, wurde am 21.11.2026 geschlossen.
- **Auslieferung:** Im Fork seit dem Upstream-Sync vom 24.11.2026. Offiziell erst mit dem nächsten Release, erst dann sind die RAK-Knoten im Feld mit den neuen Chips kompatibel.
- **Offen:** Ob das Feld danach weniger CRC-Fehler und weniger nicht dekodierte Frames zeigt, ist nicht gemessen. Vorher-nachher-Vergleich im Mitschnitt nach dem Release.

**Backbone (Idee):**

- **Was:** Eigene Repeater-Builds, die untereinander ein Backbone-Netz bilden. Der Nutzerkanal bleibt entlastet, weil Fernverkehr über das Backbone läuft.
- **Offene Fragen:**
  - Braucht ein Backbone-Knoten mehrere LoRa-Modems?
  - Läuft er auf eigener Hardware, etwa einem Raspberry Pi mit LoRa-Modul?
  - Nutzt das Backbone eine eigene Frequenz für die Verbindungen?
- **Bezug zu MC5:** Ein Backbone braucht Frames, die Relays gezielt weitergeben statt fluten. Das binäre Format und die Typnummern müssen dafür Platz lassen (4.6). Das Bit „gezielt“ und die Relay-Regel aus 4.9 sind der erste Baustein dafür.

### 4.9 Gezielte Weiterleitung für persönliche Nachrichten (Source Routing)

**Entscheidung (Empfehlung DK5EN, als Entscheidung 12 am 18.12.2026 angenommen):** MC5 bekommt im Kopf ein Bit „gezielt“. Ein gezieltes Frame trägt den ganzen Weg als Liste von Relay-Hashes, und nur die genannten Relays geben es weiter. Die Relay-Regel kommt mit MC5 in jede Firmware, die Absender-Seite wird nach der Umschaltung eingeschaltet.

**Ziel (DK5EN, 03.12.2026):** Der Via kommt zurück, aber nicht als Liste von Rufzeichen, sondern als 16-Bit-Hashes mit Salz. Jeder Hash sperrt nur das Schloss des einen Relays auf. Das soll die Flutung fast aller persönlichen Nachrichten beenden. Geflutet werden nur noch die erste Nachricht an einen unbekannten Partner und jeder Fehlerfall. Was nicht ankommt, hält der Server im Briefkasten. Wie hoch der Anteil der eingesparten Flutungen ist, ist nicht gerechnet (Abschnitt 8).

**Hop-Grenze für gezielte Nachrichten (DK5EN, 03.12.2026):** Gezielt kann eine persönliche Nachricht bis zu 16 Hops weit gehen, weil nur die genannten Relays senden.

- **Format:** Die Relay-Zahl hat 4 Bit, 0 bis 15 Relays, das sind 16 Hops. Der Rest-Hop braucht für gezielte Frames dann ebenfalls 4 Bit statt 3. Kosten: 1 Bit je Frame. Der Weg ist bei 15 Relays 30 Byte lang.
- **Unumkehrbar:** Die Breite gehört ins Format, wie das Bit „gezielt“ (Entscheidung 12).
- **Wegsuche bleibt kurz:** Ein Weg entsteht aus einer Flutung, und die bleibt beim Hop-Budget von heute, Text 4, höchstens 7 (`src/configuration_global.h`). Längere Wege entstehen nur, wenn der Absender gezielt mit höherem Budget flutet. Weite Strecken laufen in der Praxis über Gateway und Server (4.9, „Weg über den Server“).

**Begriffe:**

- **Fluten:** Jeder Relay, der ein Frame hört, sendet es einmal weiter, bis das Hop-Budget verbraucht ist. So arbeitet MeshCom heute für jeden Frame-Typ.
- **Source Routing:** Der Absender schreibt den Weg in das Frame. Die Relays brauchen keine eigene Tabelle.
- **Wegsuche (Path Discovery):** das Verfahren, mit dem der Absender den Weg lernt.
- **Wegkopf (Routing Header):** die Felder im Kopf, die den Weg und die Stelle darin tragen.

**Prämissen:**

- **Heute wenig Verkehr:** Persönliche Nachrichten und ihre Text-Quittungen sind 0,80 % der gehörten Ereignisse, 767 Nachrichten und 670 Quittungen in 84 Tagen (Anhang F). Für sie allein lohnt der Aufwand nicht.
- **Wofür es zählt:** Dateiübertragung und Sprachclips gehen von Station zu Station (4.7). Geflutet wiederholt jeder Relay in Reichweite jeden Block.
- **Was Fluten kostet:** Die Mitschnittstandorte hören eine persönliche Nachricht im Mittel von 3,0 verschiedenen Sendern, die tiefste Kopie trägt im Mittel 3,4 Relays. Das ist eine Untergrenze, weil kein Standort alle Kopien hört (Anhang F).
- **Der Weg steht schon im Frame:** Ein geflutetes MC5-Frame sammelt je Relay einen 16-Bit-Hash (3.1). Beim Ziel angekommen ist das der Weg. Die Wegsuche braucht darum kein eigenes Frame.
- **Rückweg:** Bei 59,2 % der Strecken zwischen zwei Relays ist auch die Gegenrichtung im Mitschnitt belegt. Wo beide belegt sind, liegen 93,5 % der Gegenrichtungen ebenfalls über der Grenze von SF10. Die beiden Richtungen unterscheiden sich im Median um 4 dB, bei einem Zehntel um 11 dB oder mehr (Anhang F).
- **Echo taugt nicht als Quittung je Hop:** Ein benannter Nachbar wiederholte eigene Positionen nur in 37 bis 43 % der Fälle hörbar, irgendein Nachbar in 80 bis 86 %. Messung an DK5EN-98, 23. bis 24.09.2026, 65 Positionen. Der Ausfall eines Relays wird darum über Lebenszeichen erkannt, nicht über das Echo. Hintergrund: [Topologie-Konzept](../meshcom5-topologie/meshcom5-topologie.html)
- **MC4 kennt ein Via:** MC4 kann im Zielfeld Relays nennen, dann leiten nur die genannten weiter (`src/via_functions.cpp`). Am 25.09.2026 lasen 63 % der Flotte das nicht sicher richtig, das automatische Via ist darum zurückgestellt. MC5 legt die Regel von Anfang an in jeden Knoten.
- **Stand der anderen Netze:** MeshCore flutet die erste Nachricht und sendet danach mit einem Weg, den der Absender mitgibt. Meshtastic flutet weiter und merkt sich seit Version 2.6 für persönliche Nachrichten den nächsten Hop, ein Byte im Kopf. Rundrufe fluten in beiden Netzen (04 §4).
- **MeshCore im Detail:** Der Hash eines Knotens ist der Anfang seines öffentlichen Schlüssels. Niemand vergibt ihn, niemand prüft ihn auf Eindeutigkeit, Kollisionen kommen vor. Seit Firmware v1.14.0 wählt der Absender einer Flutung 1, 2 oder 3 Byte je Hop. Die obersten 2 Bit des Längenbytes tragen die Breite, die unteren 6 Bit die Hop-Zahl, höchstens 64 Byte Weg. Ältere Repeater verwerfen Frames mit 2 oder 3 Byte. Auch das Ziel einer Nachricht ist nur ein Hash: Der Empfänger probiert alle passenden Schlüssel, die Prüfsumme der Verschlüsselung verwirft die falschen. Hintergrund: [MeshCore-Blog 06.03.2026](https://blog.meshcore.io/2026/03/06/path-diagnostics-improvements), [Paketformat](https://docs.meshcore.io/packet_format/)
- **Breite gegen Netzgröße:** Bei etwa 2.000 Knoten teilen rechnerisch etwa 7.800 Paare einen 1-Byte-Hash, etwa 30 einen 2-Byte-Hash und etwa 0,12 einen 3-Byte-Hash. Unter 10 Nachbarn liegt die Kollisionschance bei 1 Byte bei etwa 16 %, bei 2 Byte bei etwa 0,07 %. Geburtstagsrechnung, eigene Abschätzung.

**Wegkopf (Routing Header):**

| Feld                        | Geflutet                               | Gezielt                                               |
| --------------------------- | -------------------------------------- | ----------------------------------------------------- |
| Bit „gezielt“               | 0                                      | 1                                                     |
| Relay-Zahl, 4 Bit           | Zahl der bisherigen Relays, wächst     | Länge des ganzen Wegs, bleibt gleich                  |
| Relay-Pfad, 16 Bit je Relay | wächst je Relay um einen Hash          | der ganze Weg, vom Absender geschrieben               |
| Rest-Hop, 3 Bit, gezielt 4  | sinkt je Relay, bei 0 endet das Fluten | Zahl der noch offenen Relays, zeigt die Stelle im Weg |
| Ziel                        | im Körper, Rufzeichen zur Basis 37     | wie geflutet                                          |

- **Kosten:** 1 Bit je Frame. Den Weg tragen die Felder, die es für den Pfad schon gibt. Ein gezieltes Frame ist so lang wie die letzte geflutete Kopie, 2 Byte je Relay.
- **Relay-Regel:** Ein Relay gibt ein gezieltes Frame genau dann weiter, wenn sein Hash an der Stelle Relay-Zahl minus Rest-Hop steht. Er senkt den Rest-Hop um 1 und lässt den Pfad unverändert.
- **Alle anderen Knoten:** Sie geben das Frame nicht weiter, halten aber nach dem Empfang ihre Wartezeit ein wie bei jedem Frame.
- **Schleifen:** Die Regel „eigener Hash im Pfad heißt Schleife“ gilt nur für geflutete Frames. Gezielte Frames schützt die Stelle im Weg und die Doppelerkennung.
- **Länge:** höchstens 15 Relays, 16 Hops. Der Rest-Hop hat für gezielte Frames 4 Bit, siehe „Hop-Grenze“ oben. Geflutete Frames bleiben bei 3 Bit und dem Firmware-Limit 7 (3.1).
- **Kein Zustand im Relay:** Die Wegtabelle steht nur beim Absender. Ein Neustart eines Relays kostet keinen Weg.

**Wegsuche (Path Discovery):**

1. **Erste Nachricht:** A sendet die persönliche Nachricht an B geflutet, wie heute. Jeder Relay hängt seinen Hash an.
2. **Quittung:** B kehrt den empfangenen Pfad um und sendet die Text-Quittung gezielt zurück.
3. **Lernen:** A liest den Weg aus dem Kopf der Quittung und merkt ihn sich für B. B merkt sich denselben Weg für A.
4. **Folgende Nachrichten:** A sendet gezielt. Nur die Relays auf dem Weg senden.

- **Kein Suchframe:** Die Wegsuche nutzt die Nachricht und ihre Quittung. 99,6 % der persönlichen Nachrichten fordern eine Quittung an (Mitschnitt, `tools/lora_corpus/out/corpus_summary.json`). Ohne Quittung lernt A keinen Weg und flutet weiter.
- **Mehrere Kopien bei B:** B nimmt den Weg der ersten Kopie. Das ist der schnellste Weg, nicht sicher der beste. Eine Auswahl nach Länge oder Signal ist offen (Abschnitt 8).
- **Wegtabelle:** je Partner das Rufzeichen, bis zu 7 Hashes und das Alter, etwa 24 Byte. Größe und Lebensdauer sind offen (Abschnitt 8).
- **Bewegliche Stationen:** Für einen Partner mit Track-Flag wird kein Weg gespeichert. Er wird immer geflutet.
- **Weg der Hinrichtung:** A speichert den Weg, den die Nachricht von A zu B gegangen ist. B schreibt ihn umgekehrt in den Kopf der Quittung, A dreht ihn zurück. Einen Weg, den die Quittung auf dem Rückweg sammelt, übernimmt A nicht.
  - Grund: Strecken sind oft einseitig. Die beiden Richtungen unterscheiden sich im Median um 4 dB, bei einem Zehntel um 11 dB oder mehr (Anhang F). Nur die Hinrichtung ist für A durch die angekommene Nachricht belegt.
  - B kennt für A nur die Umkehrung. Dieser Weg gilt bei B als unbestätigt, bis die erste gezielte Nachricht von B an A quittiert ist. Scheitert sie, flutet B wie in den Fehlerfällen unten.

**Hash und Eindeutigkeit im Nahbereich:**

Der Hash muss nicht im ganzen Netz eindeutig sein, nur unter den Knoten, die denselben Sender hören. Ein Relay prüft nur, ob sein eigener Hash an der nächsten Stelle des Wegs steht. Zwei gleiche Hashes in verschiedenen Gegenden stören sich nie, weil sie nie dasselbe Frame hören.

- **Ohne Gegenmaßnahme:** Bei 16 Bit und etwa 2.000 Knoten teilen rechnerisch etwa 30 Paare ihren Hash (Geburtstagsrechnung, n² / 2 / 65.536, Annahme gleichverteilter Hashes). Im Mitschnitt teilen 2,0 % der 1.437 Rufzeichen ihren Hash (7.1).
- **Salz:** Der Hash wird aus Rufzeichen, SSID und einem kleinen Salzwert gebildet, zum Beispiel 4 Bit. Das HEY trägt den Salzwert, der Absender steht dort ohnehin im Klartext (4.3). Jeder Nachbar rechnet daraus den Hash und legt ihn in seiner Nachbartabelle ab. Kosten: 4 Bit je HEY, eigene Abschätzung.
- **Hash-Funktion:** FNV-1a mit 32 Bit, auf 16 Bit gefaltet. Dieselbe Familie hat der Prototyp für die Kollisionszahlen in 7.1 verwendet (05a §5.3). Seine Eingabe hatte kein Salzbyte. Die Kollisionsrate einer gut streuenden Funktion hängt davon nicht ab, die Zahlen gelten weiter.
  - Eingabe: 1 Byte Salzwert 0 bis 15, dann das Rufzeichen als ASCII ohne Bindestrich, dann das SSID-Byte wie auf der Luft mit gesetztem Bit 7 (4.3). Schreibweisen wie `-01` und `-1` ergeben so keinen zweiten Hash.
  - Rechnung: Startwert `0x811C9DC5`, je Byte erst XOR, dann Multiplikation mit `0x01000193` modulo 2³². Ergebnis `(h >> 16) XOR (h & 0xFFFF)`.
  - Vorgabe Salzwert 0. Ein Knoten wechselt ihn nur nach einer gemeldeten Kollision.
  - Aufwand: je Byte ein XOR und eine 32-Bit-Multiplikation, etwa 10 Byte je Rufzeichen. Gerechnet wird nur, wenn das HEY eines Nachbarn ankommt.
  - Testvektoren: Salz 0, DK5EN-98 ergibt `0x9B5C`; Salz 1, DK5EN-98 ergibt `0x9930`; Salz 0, DK5EN-1 ergibt `0x85F5`; Salz 0, DK5EN-14 ergibt `0x9B48`. Gerechnet am 03.12.2026, noch nicht gegen eine C-Umsetzung geprüft.
- **XOR und CRC-16 verworfen:** Beide sind linear, ein Salz trennt zwei kollidierende Rufzeichen damit nicht.
  - XOR ist unabhängig von der Reihenfolge: OE1ABC-1 und OE1CBA-1 ergeben bei Faltung auf 16 Bit beide `0x7611`. Ähnliche Rufzeichen einer Gegend landen dicht beieinander.
  - CRC-16 trennt zwei gleich lange Eingaben mit gleichem Präfix nie. Das Rufzeichenpaar DL1ACQ-1 und DL1PAA-1 kollidiert unter CRC-16/CCITT mit allen 16 Salzwerten, unter FNV-1a mit keinem. Beide Rufzeichen sind Platzhalter aus einer Suche, eigene Rechnung vom 03.12.2026.
- **Erkennung im 2-Hop-Umkreis:** Eine Kollision schadet, sobald zwei Knoten mit gleichem Hash einen gemeinsamen Nachbarn haben, auch wenn sie sich gegenseitig nicht hören. Das eigene HEY zeigt nur direkte Nachbarn. Darum erkennt der gemeinsame Nachbar die Kollision: Er hört beide HEY mit Klartext-Absender und gleichem Hash. Er meldet sie in seinem nächsten Nachbarschaftsbericht, die Nachbarmatrix deckt diesen Umkreis schon ab (`src/nbr_matrix.h`).
- **Wer wechselt:** Das Rufzeichen mit dem kleineren Wert behält seinen Hash, der andere Knoten wählt den nächsten Salzwert. So wechseln nie beide zugleich. Ein Wechsel ist höchstens einmal je HEY-Intervall erlaubt, damit der Hash nicht flattert.
- **Folge eines Wechsels:** Wege anderer Knoten mit dem alten Hash brechen. Die nächste Nachricht bekommt keine Quittung und flutet, die Wegsuche läuft neu. Das ist der Fehlerfall „Weg veraltet“ unten, kein neuer Mechanismus.
- **Restfehler:** Bis zur Erkennung leiten beide Knoten mit gleichem Hash weiter. Das kostet eine Sendung, die Doppelerkennung am nächsten Hop verwirft die zweite Kopie.

**Weg über den Server:**

**Der Server braucht für die gezielte Weiterleitung keine neue Funktion, nur eine stabilere Wahl des Gateways.** Er schickt eine persönliche Nachricht heute schon an genau ein Gateway, gewählt nach dem Rufzeichen des Ziels. Hashes sieht er nie, weil das Gateway MC5 in dieselben UDP-Daten wie MC4 umsetzt (3.3).

Erreicht die Nachricht B über Gateway G1, Server und Gateway G2, besteht der Weg aus zwei Funkabschnitten und dem Server dazwischen. Jeder Knoten hält nur seinen eigenen Abschnitt, der Server-Abschnitt steht in keiner Wegtabelle.

- **Keine Marke im Pfad nötig:** Ein gezielter Weg von A endet bei G1. G1 ist der letzte Eintrag, sendet das Frame darum nicht weiter auf Funk und lädt es als Gateway hoch. Ein Frame, das der Server einspeist, trägt schon heute das Server-Flag, MC5 behält es im Kopf (3.1).
- **A lernt seinen Abschnitt aus der Gateway-Quittung:** G1 kennt den Weg A bis G1 aus dem empfangenen Frame. Seine Quittung trägt ihn umgekehrt zurück, 2 Byte je Relay zusätzlich zu den 5 Byte aus 4.5. Die Ende-zu-Ende-Quittung von B kommt über einen anderen Funkabschnitt und taugt dafür nicht.
- **B lernt seinen Abschnitt aus dem eingespeisten Frame:** Der Pfad beginnt bei G2, das Server-Flag ist gesetzt. B speichert die Umkehrung bis G2 als unbestätigt, wie jeden Rückweg.
- **Server adressiert nach Rufzeichen, heute schon:** Er merkt sich je Station das Gateway, das zuletzt ein Frame dieser Station hochgeladen hat, und schickt eine persönliche Nachricht nur dorthin. Ein Hash wird im Server nie aufgelöst. Stand 03.12.2026, in diesem Repository nicht nachprüfbar.
- **Was am Server zu ändern ist:** HEY-Kopien umgehen dort die Doppelerkennung, jede Kopie überschreibt das Gateway der Station. Gewinner ist das zuletzt hochladende Gateway, auch eines, das die Station nur über 4 Relays hört. Für gezielte Wege soll das Gateway mit den wenigsten Hops in einem Zeitfenster gelten, nicht das letzte.
- **Unbekanntes Ziel:** Kennt der Server das Ziel nicht, sendet er die persönliche Nachricht an kein Gateway. Heute deckt die Flutung von A die Umgebung trotzdem ab. Gezielt bis G1 bleibt sie ohne Quittung, A wiederholt geflutet. Das reicht, eine Server-Änderung ist dafür nicht nötig.
- **Gemerktes Gateway nicht verbunden:** Dann sendet der Server die persönliche Nachricht heute an kein Gateway, auch wenn ein anderes Gateway das Ziel hört. Vorschlag an den Server-Betreiber: in diesem Fall an alle verbundenen Gateways senden. Persönliche Nachrichten sind 0,80 % der gehörten Ereignisse, der Rückfall ist selten.
- **Ziel länger still:** Eine persönliche Nachricht aus dem Server-Netz an eine Station, die seit 135 min nicht gehört wurde, gibt der Server heute nicht weiter. Stand 03.12.2026, in diesem Repository nicht nachprüfbar.
- **Briefkasten, Vorschlag an den Server-Betreiber:** Statt zu verwerfen, hält der Server die Nachricht bis zu 7 Tage und stellt sie zu, sobald das Ziel wieder gehört wird. Er nutzt dafür das vorhandene Store-and-Forward-Protokoll der Firmware: Der Absender bekommt die Meldung `:sto` und sieht „gehalten“, die spätere Quittung des Ziels macht daraus „quittiert“ (`src/sto_notice.cpp`). Für MC5 braucht der Briefkasten nichts Zusätzliches, das Gateway bildet die MC5-Kopie.
  - **Zeitmarke (Beschluss DK5EN, 03.12.2026):** Bei der Zustellung setzt der Server die ursprüngliche Empfangszeit vor den Text, etwa `[03.12. 14:22] `, rund 14 Byte. Nur wenn das Frame dann unter der Grenze bleibt, sonst geht der Text unverändert. Die Marke `{NNN` bleibt am Ende, damit die Quittung passt.
  - **Nur an einer Stelle:** Eine persönliche Nachricht geht heute an alle Server, jeder prüft für sich die 135 min. Ein Briefkasten je Server legte darum auf jedem Server eine Kopie an, und jeder schickte dem Absender ein `:sto`. Der Briefkasten gehört an den zentralen Knoten des Server-Netzes, der die HEY und POS aller Server sieht und die Nachricht gezielt an den Server gibt, der das Ziel wieder hört.
- **Stationen hinter einem Relay sind erreichbar:** Der Server merkt sich das Gateway nach dem Ursprung eines Frames, nicht nach dem letzten Relay. Eine Station ohne Gateway in Funkreichweite ist bekannt, sobald ihr HEY über bis zu 4 Relays ein Gateway erreicht.
- **Letzte Meile:** G2 flutet die Nachricht in seinem Bereich wie heute, oder sendet sie gezielt, wenn es einen Weg zu B kennt.

**Alte Firmware:**

- **Keine Lücke im Weg:** MC4-Knoten empfangen das MC5-Funkprofil nicht und leiten MC5-Frames darum nie weiter (4.1). Jede geflutete MC5-Kopie läuft nur über MC5-Relays, und jeder davon hängt seinen Hash an. Ein Weg mit unbekanntem Relay entsteht so nicht.
- **Unbekannte Version:** Ein Knoten verwirft ein Frame mit unbekannter Version oder unbekanntem Typ ohne Weiterleitung (4.6). Ein späterer Knoten liest einen Weg darum nie falsch als Ziel. Beim MC4-Via ist genau das passiert: Firmware vor dem 09.06.2026 las das erste Via-Rufzeichen als Ziel (Topologie-Konzept).
- **Offen bleibt:** Ein MC5-Relay, der im Übergang nur die MC4-Kopie hörte, muss die MC5-Kopie samt eigenem Hash neu bilden (Abschnitt 8).

**In dieser Untersuchung verworfen (03.12.2026):**

- **Hashes zentral vom Server vergeben:** Der Server kennt alle Knoten, aber Wege hingen dann am Internet. Ein Knoten ohne Server-Verbindung bekäme keinen Hash. Das Salz löst die Kollision im Nahbereich ohne Zentrale.
- **Reservierter Hashwert als Server-Marke im Pfad:** nicht nötig. Der Weg endet beim Gateway, das Server-Flag gibt es schon.
- **Weg aus dem Rückweg der Quittung lernen:** belegt die falsche Richtung, siehe „Weg der Hinrichtung“ oben.
- **Weg aus der HEY-Pfadtabelle als MC4-Via-Liste (Vorschlag DH8ND, [Diskussion #1146](https://github.com/icssw-org/MeshCom-Firmware/discussions/1146), 16.09.2026):** Der Absender baut aus dem gelernten HEY-Pfad eine Via-Liste aus Rufzeichen, ohne Quittung eine gezielte Wiederholung, dann Flutung. Drei Gründe dagegen:
  - Der HEY-Pfad zeigt, wie das Ziel beim Absender ankam, also die Gegenrichtung (4.10, „Weitergeleitete HEY belegen die falsche Richtung“).
  - Der MC4-Via gilt nur für einen Hop: Jeder Relay setzt den Zielpfad auf das Ziel zurück, ab dem ersten Relay flutet die Nachricht wieder. Genannte Relays senden zudem in beliebiger Reihenfolge, nicht nach ihrer Stelle in der Liste.
  - Firmware vor dem 09.06.2026 liest das erste Via-Rufzeichen als Ziel, ein nicht genannter Alt-Relay verwirft das Frame (Topologie-Konzept).
  - Übernommen: die Rückkehr zum Fluten nach einem gescheiterten gezielten Versuch und die neue ID der Wiederholung, die es seit PR #1168 gibt. Seine gezielte Wiederholung vor dem Fluten ist die offene Variante unter „Fehlerfälle und Wiederholung“.
- **Kollision über Entschlüsseln auflösen wie MeshCore:** MeshCom hat keine Verschlüsselung je Knoten, es gibt keine Prüfsumme, die einen falschen Treffer verwirft. Darum steht das Ziel als volles Rufzeichen im Frame.
- **1-Byte-Hash:** 99,4 % der Rufzeichen kollidieren (7.1).
- **3-Byte-Hash:** netzweit fast eindeutig, kostet aber 1 Byte mehr je Hop. Eindeutigkeit wird nur im Nahbereich gebraucht, das leisten 2 Byte mit Salz.
- **XOR oder CRC-16 als Hash-Funktion:** siehe „XOR und CRC-16 verworfen“ oben.

**Später möglich, nicht Teil dieses Entwurfs:**

- **Kollisionen am Server sichtbar machen:** Der Server sieht alle Knoten und kann Paare mit gleichem Hash im 2-Hop-Umkreis melden, als Diagnose. Er vergibt nichts.
- **Server beantwortet die Wegsuche:** Mit dem Netzbild der Karte könnte der Server gemischte Wege liefern, Funk, Server, Funk. Mächtiger, bindet das Protokoll aber enger an den Server.

**Bytes:** 2 Byte je Relay, bei 5 Relays also 10 Byte. Das ist so viel, wie heute ein einziges Rufzeichen im MC4-Via kostet, bis zu 10 Zeichen (Topologie-Konzept). Die Hash-Liste ersetzt den Via: Jeder Relay prüft nur, ob sein Hash als nächster folgt, wie heute beim Via mit einem Rufzeichen. MC5 braucht damit keinen zweiten Weiterleitungsmechanismus neben dem Via.

**Fehlerfälle und Wiederholung:**

| Fall                                               | Erkennung                                                                     | Reaktion                                                                                                                                                 |
| -------------------------------------------------- | ----------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Ein Relay auf dem Weg ist ausgefallen              | Der Relay davor hat ihn lange nicht gehört, Lebenszeichen der Nachbartabelle  | Der Relay davor flutet das Frame von hier aus: Bit „gezielt“ aus, Pfad auf die gegangenen Hops gekürzt. B quittiert auf dem neuen Weg, A lernt ihn       |
| Frame geht unterwegs verloren, alle Relays leben   | Bei A kommt nach etwa 40 s keine Quittung                                     | A verwirft den Weg und wiederholt geflutet. Die Wegsuche läuft dabei neu                                                                                 |
| Die Quittung geht auf dem Rückweg verloren         | wie oben, A wiederholt geflutet                                               | B erkennt die Wiederholung an Absender und Nummer, zeigt sie nicht noch einmal an und quittiert erneut, diesmal geflutet                                 |
| Der Rückweg trägt nicht, die Strecke ist einseitig | Der gezielte Versuch nach einer neuen Wegsuche scheitert wieder               | A flutet für diesen Partner, bis die Sperre abläuft. Das ist der heutige Zustand                                                                         |
| Das Ziel ist nicht erreichbar                      | Keine Quittung, auch nicht auf die geflutete Wiederholung                     | wie heute: bis zu 3 Wiederholungen, dann Aufgabe                                                                                                         |
| Der Weg ist veraltet                               | Alter über der Lebensdauer                                                    | Die nächste Nachricht flutet und sucht neu                                                                                                               |
| Zwei Knoten in Reichweite tragen denselben Hash    | Der gemeinsame Nachbar hört beide HEY mit Klartext-Absender und gleichem Hash | Er meldet die Kollision, das größere Rufzeichen wählt einen neuen Salzwert. Bis dahin leiten beide weiter, die Doppelerkennung verwirft die zweite Kopie |
| Ein Knoten hat seinen Salzwert gewechselt          | Keine Quittung auf dem gespeicherten Weg                                      | wie „Weg veraltet“: die nächste Nachricht flutet und sucht neu                                                                                           |
| Das Ziel liegt hinter einem Gateway                | Weg endet bei einem Gateway, eingespeiste Frames tragen das Server-Flag       | A sendet gezielt bis G1, der Server wählt das Gateway nach dem Rufzeichen von B, G2 flutet oder sendet gezielt                                           |
| Server wählt ein fernes Gateway für B              | Keine Quittung von B                                                          | A wiederholt geflutet. Ursache am Server: die letzte HEY-Kopie bestimmt das Gateway, nicht die kürzeste                                                  |

- **Grundsatz:** Jeder Fehler führt zurück zum Fluten. Der schlechteste Fall ist der heutige Zustand plus eine Wartezeit von etwa 40 s.
- **Wiederholung (Retry):** höchstens ein gezielter Versuch je Nachricht. Schon die erste Wiederholung flutet, mit dem Wiederholungsbit in der ID wie heute (3.1). Die Zahl der Wiederholungen bleibt bei 3 (`src/lora_functions.cpp`).
- **Variante, offen:** Ein zweiter gezielter Versuch vor dem Fluten. Er spart eine Flutung, wenn nur ein einzelnes Frame verloren ging, und kostet etwa 40 s mehr, wenn der Weg wirklich gebrochen ist. Welche Regel besser ist, hängt an der Verlustrate je Hop, die nicht gemessen ist (Abschnitt 8). Die Regel oben bleibt, bis die Messung vorliegt.
- **Lebensdauer:** Jede Quittung auf dem gespeicherten Weg frischt sein Alter auf. Ein Weg, der lange nicht benutzt wurde, verfällt.
- **Sperre nach zwei Fehlschlägen:** Scheitern zwei gezielte Versuche an denselben Partner nacheinander, flutet A für ihn eine feste Zeit und sucht erst danach wieder einen Weg. Die Dauer ist offen (Abschnitt 8).
- **Rettung durch den Relay:** nur, wenn der nächste Relay laut Lebenszeichen fehlt, nicht bei fehlendem Echo. Anhalt für die Schwelle ist das 60-Minuten-Fenster der Nachbartabelle (`src/nbr_matrix.h`). Ein Relay, der erst vor Minuten ausfiel, wird so nicht erkannt. Dann greift die Wiederholung des Absenders.
- **Quittung je Hop verworfen:** Ein eigenes kurzes ACK je Hop kostete bei SF10 etwa 124 ms je Hop, eigene Rechnung für 5 Byte nach Anhang E. Die Quittung von Ende zu Ende gibt es schon.

**Im Übergang:**

- **Kein Gewinn:** Die MC4-Kopie jeder Nachricht flutet weiter, und kein MC5-Frame geht ohne MC4-Zwilling (3.3). Gezielte Weiterleitung spart im Übergang nichts und bleibt aus.
- **Vorbereitung:** MC5-Knoten tragen die Relay-Regel schon. Wege lassen sich aus den MC5-Kopien mitlesen, ohne sie zu nutzen.
- **Warum jetzt festlegen:** Das Bit gehört ins Format und die Relay-Regel in jede MC5-Firmware. Kommt beides später, braucht jeder Relay ein weiteres Update, bevor der erste Absender gezielt senden kann.

**Nutzen:**

- **Sendezeit:** Geflutet senden alle Relays in Reichweite bis zum Hop-Budget, gezielt nur die auf dem Weg. Wie viele Sendungen das je Nachricht spart, ist nicht gerechnet, der Mitschnitt hört nur einen Teil der Kopien.
- **Laufzeit:** Auf dem Weg gibt es je Hop genau einen Relay. Er muss nicht per Zufallswartezeit gegen andere Relays antreten. Vorschlag für die Zeit nach der Umschaltung (4.8).

| Option                                                       | Bewertung              | Grund                                                                                                                                                       |
| ------------------------------------------------------------ | ---------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A Weg im Frame, Tabelle beim Absender                        | empfohlen              | Kein Zustand im Relay, der Weg ist in jedem Mitschnitt lesbar, die Pfadfelder gibt es schon. 1 Bit                                                          |
| B Nächster Hop im Frame, Tabelle im Relay                    | verworfen              | Fester Kopf, aber jeder Relay hält eine Tabelle je Ziel, die Neustart und Speichergrenze überstehen muss. Ein Fehler ist von außen nicht zu sehen           |
| C Weg aus der Nachbartabelle rechnen statt aus der Nachricht | im Nahbereich, 4.10    | Im Nahbereich bis 3 Hops ergänzt die Tabelle die Wegsuche, mit HN als Beleg in Senderichtung. Weiter reicht sie nach der HEY-Kappung nicht (Entscheidung 6) |
| D Eigenes Suchframe mit Anfrage und Antwort                  | verworfen              | Zwei zusätzliche Frame-Typen. Der Weg steht nach der ersten Nachricht ohnehin im Pfad                                                                       |
| E Weiter fluten                                              | Rückfall, bleibt immer | Kein Aufwand. Dateiübertragung und Sprachclips fluten dann jeden Block über alle Relays                                                                     |

**Grenzen:**

- **Stand 25.12.2026:** Gebaut und mit Host-Tests geprüft (`src/mc5_route.cpp`). Auf dem Bench ist kein Ergebnis der Dreierkette festgehalten.
- **Hash-Breite:** 16 Bit gelten für genaues Routing bei Hunderten Stationen als grenzwertig (04 §3.3). Das gilt für netzweite Eindeutigkeit. Der Weg braucht sie nur im 2-Hop-Umkreis, und das Salz stellt sie dort her. Ein falscher Treffer kostet eine doppelte Sendung, keinen Verlust. Entscheidung 1 legt die Breite auch für den Weg fest.
- **Rückweg:** Für 40,8 % der Strecken zwischen Relays ist die Gegenrichtung nicht belegt. Ob sie fehlt oder nur nicht mitgehört wurde, sagt der Mitschnitt nicht.
- **Nur persönliche Nachrichten und Transfers:** Gruppennachrichten, Rundrufe, POS und HEY haben kein einzelnes Ziel und fluten weiter.
- **Fälschung:** Ein gefälschter Pfad in einer Quittung lenkt Nachrichten um. Das gehört zur offenen Frage der Signatur (Abschnitt 8).

### 4.10 Lokale Tabelle als Wegquelle, HN in MC5

**Entscheidung (Empfehlung DK5EN, Teil von Entscheidung 12):** Die vorhandene Nachbartabelle liefert Wege im Nahbereich, bevor die erste Nachricht flutet. Voraussetzung ist der Nachbarschaftsbericht HN als MC5-Frame, gesendet von allen Knoten, auch von Relays und Gateways.

**Begriffe:**

- **Nachbartabelle:** die Topologie aus der MC5-Kampagne, Kanten zwischen Rufzeichen mit SNR und Alter, 64 Zeilen auf klassischem ESP32, 128 auf S3 und nRF52 (Topologie-Kampagne, Beschluss 1).
- **Beleg in Senderichtung:** Ein Knoten X bestätigt, dass er mich hört. Nur dann weiß ich, dass ein Frame von mir bei X ankommt.

**Prämissen:**

- **Die Tabelle gibt es schon:** Sie ist im Feld gebaut. Für Wege braucht es nur eine weitere Sicht darauf, keinen neuen Speicher.
- **Weitergeleitete HEY belegen die falsche Richtung:** Jeder Relay hängt an ein HEY seinen Signalbericht an (`src/aprs_functions.cpp`). Das belegt Strecken zum Hörer hin. Ein Weg für eine Nachricht braucht die Gegenrichtung.
- **Nur HN belegt die Senderichtung:** HN listet, wen ein Knoten direkt hört, mit SNR, höchstens 8 Einträge (4.5).
- **Relays sendeten kein HN:** Bis 2026-12-16 meldeten nur Knoten ohne Relay- und Gateway-Betrieb (`nbrReportTick()`), für Wege über Relays fehlte jeder Beleg. Seit 2026-12-17 sendet die MC4-Fork-Firmware HN von jedem Knoten (HN-RELAY-01, im Feld noch nicht ausgewertet), HEY-Trickle-Maximum 30 min, HN 15 min.
- **Die Richtungen unterscheiden sich:** im Median um 4 dB, bei einem Zehntel um 11 dB oder mehr (Anhang F). Die Symmetrie-Annahme allein trägt einen Weg darum nicht.
- **Der Nahbereich bleibt sichtbar:** Auch mit der HEY-Kappung auf 2 Relays (Entscheidung 6) kennt ein Knoten Stationen bis 3 Hops. Weiter reicht diese Wegquelle nicht, dafür gibt es die Wegsuche aus 4.9.

**Wegwahl für eine persönliche Nachricht, in dieser Reihenfolge:**

1. **Weg aus einer Quittung (4.9):** durch eine angekommene Nachricht bestätigt, gilt zuerst.
2. **Direkter Nachbar mit Beleg in beiden Richtungen:** Ich höre X, und das HN von X nennt mich. Ich sende gezielt mit 0 Relays, kein Relay wiederholt. Heute flutet selbst eine Nachricht an den Nachbarn über alle Relays.
3. **2 bis 3 Hops aus der Tabelle:** nur, wenn jede Strecke in Senderichtung durch ein HN belegt ist, mit SNR-Reserve über der SF10-Grenze, und das HN nicht älter als 45 min ist. Die 45 min sind die heutige Gültigkeit eines vollständigen HN, 3 Sendeintervalle zu 15 min (`src/nbr_matrix.h`).
4. **Ziel unbekannt, Gateway bekannt:** gezielt zum nächsten Gateway aus dem HG-Beacon. Der Server stellt nach Rufzeichen zu (4.9), das ferne Gateway nutzt seine eigene Tabelle.
5. **Sonst:** fluten wie heute, die Wegsuche aus 4.9 läuft mit.

- **Fehler:** Ein falscher Tabellenweg kostet eine Wartezeit von etwa 40 s, dann flutet die Wiederholung (4.9). Die Schwellen in Schritt 3 entscheiden darum, ob die Tabelle Zeit spart oder kostet.
- **Hashes:** Die Tabelle hält Rufzeichen und den Hash mit Salz aus dem HEY (4.9). Der Weg im Frame entsteht daraus ohne weitere Abfrage.

**HN als MC5-Frame:**

| Feld         | Breite        | Inhalt                                                                                                 |
| ------------ | ------------- | ------------------------------------------------------------------------------------------------------ |
| Art des HEY  | 2 statt 1 Bit | H, HG, HN, eine Stelle reserviert. Kostet 1 Bit je HEY                                                 |
| Eintragszahl | 4 + 1 Bit     | 0 bis 8 Einträge, dazu ein Bit „gekürzt“ wie das heutige `+`                                           |
| Je Eintrag   | 25 Bit        | Hash mit Salz des gehörten Knotens 16 Bit, SNR 8 Bit, 1 Bit „Kollision“: zwei Absender mit diesem Hash |
| Hop-Budget   | 0             | wird nie weitergeleitet, wie heute                                                                     |

- **Größe:** mit Kopf etwa 37 Byte bei 8 Einträgen, 247 ms bei SF10, CR 4/5. Ein heutiges HN mit 8 Einträgen liegt bei etwa 140 Byte und 1.444 ms auf EU8. Eigene Abschätzung mit `tools/lora_corpus/toa.py`, Kopf 86 Bit aus 3.1.
- **Senderegel:** alle Knoten, auch Relays und Gateways, alle 15 min mit Zufallsversatz wie heute (`NBR_REPORT_INTERVAL_S` in `src/configuration_global.h`; die MC4-Fork-Firmware sendet seit 2026-12-17 ebenso von jedem Knoten, HN-RELAY-01). Das HN-Intervall bleibt kürzer als das HEY-Intervall aus Entscheidung 7, sonst veralten die Belege.
- **Kollisionsmeldung:** Hört ein Knoten zwei Absender mit gleichem Hash, setzt er im Eintrag das Bit „Kollision“. Der Knoten mit dem größeren Rufzeichen wählt einen neuen Salzwert (4.9).
- **Last:** Ein HN je Knoten und 15 min, ohne Relay. Gegenüber dem MC4-HN sinkt die Sendezeit je Bericht auf etwa ein Sechstel. Die Zusatzlast der Relays und Gateways ist nicht gerechnet.

| Option                                       | Bewertung | Grund                                                                                                |
| -------------------------------------------- | --------- | ---------------------------------------------------------------------------------------------------- |
| A Tabelle als Wegquelle, HN von allen Knoten | empfohlen | Wege im Nahbereich ohne Flutung, Kollisionsmeldung ohne eigenes Frame. Kostet ein kurzes HN je Relay |
| B Tabelle nur mit dem HN von heute           | verworfen | Nur Endknoten melden, Wege über Relays bleiben unbelegt. Übrig bliebe nur der direkte Nachbar        |
| C Keine Tabelle, nur Wegsuche aus 4.9        | Rückfall  | Jede erste Nachricht an einen Partner flutet, auch an den direkten Nachbarn                          |

**Grenzen:**

- **Stand 25.12.2026:** Der HN-Bericht ist als Typ 3 im Format. Wege aus der Nachbartabelle zu rechnen ist nicht gebaut; Wege kommen nur aus Nachrichten und Quittungen (`src/mc5_route.cpp`).
- **Nutzen nicht gerechnet:** Wie viele persönliche Nachrichten an Ziele im Nahbereich gehen, ist nicht ausgewertet. Der Mitschnitt hat Absender und Ziel und lässt sich darauf auswerten (Abschnitt 8).
- **Schwellen:** SNR-Reserve und Höchstalter in Schritt 3 sind Vorschläge, nicht gemessen.
- **Server:** Ein Gateway mit Serververbindung lädt empfangene HN unverändert hoch, damit die Karte zeigt, wen eine Station hört (eingeschaltet seit 28.12.2026). Der Server braucht das für diese Wegquelle nicht. Käme ein HN vom Server, verwirft es das Gateway.

### 4.11 Auslastung der Knoten an Server und Karte melden

**Entscheidung (Anforderung DK5EN, 03.12.2026):** Jeder Knoten meldet im MC5-HEY, wie ausgelastet sein Kanal und sein Sendepuffer sind. Der Server reicht die Werte an die Karte weiter. So lässt sich im Feld messen, ob der Sendepool und die neuen Regeln für den Kanalzugriff wirken.

**Worum es geht:**

- **Sendepool statt Ring:** Der Sendepuffer wurde vom Ringpuffer auf feste Plätze umgestellt (Kampagne TXP). Dazu kommen die Regeln, wer wann senden darf. Beides soll Puffer und Kanal entlasten. Ob es das im Feld tut, sieht heute niemand außer dem Knoten selbst.
- **Ziel:** Kanalauslastung und Pufferstand je Knoten auf der Karte, als Zeitreihe, auch für Knoten ohne Gateway.

**Prämissen:**

- **Gemessen wird schon:** Jeder Knoten summiert die Luftzeit von Empfang und Senden in 10-s-Fenstern (`src/loop_functions.cpp`, `src/esp32/esp32_main.cpp`). Die 5-Minuten-Statuszeile führt Auslastung in %, RX- und TX-Luftzeit, neue IDs, Kopien, RX-Fehler, eigene Sendungen, Abbrüche, den Höchststand des Sendepuffers und Verwerfungen je Priorität (`src/setlog_lines.h`). Das gilt auf upstream `dev` und fork-dev.
- **Nichts davon geht auf die Luft:** Die Werte stehen nur im seriellen Log und in der Fernwartung. Server und Karte sehen sie nicht.
- **MC4 kann es nicht sauber tragen:** Der Server liest das HEY nach Position: nach `R<n>;` folgen die Berichte der Relays, je `RSSI,SNR;`. Ein zusätzliches Feld an dieser Stelle läse er als Relay-Bericht, ebenso die Karte und die Nachbarmatrix. Stand 03.12.2026, in diesem Repository nicht nachprüfbar.
- **HEY-Takt:** Mit Entscheidung 7 kommt ein eigenes HEY alle 30 min. Ein Wert aus dem letzten 5-Minuten-Fenster wäre zu zufällig, gemeldet wird darum über die Zeit seit dem letzten eigenen HEY.

**Feld im MC5-HEY (Vorschlag):**

| Feld                  | Breite | Inhalt                                                                   |
| --------------------- | ------ | ------------------------------------------------------------------------ |
| Vorhanden             | 1 Bit  | Lastbericht folgt                                                        |
| Auslastung Mittel     | 7 Bit  | RX plus TX in %, über die Zeit seit dem letzten eigenen HEY              |
| Auslastung Spitze     | 7 Bit  | höchstes 5-Minuten-Fenster in diesem Zeitraum, in %                      |
| Eigener Sendeanteil   | 7 Bit  | TX-Luftzeit in %, zeigt die Last durch eigene und weitergeleitete Frames |
| Sendepool Höchststand | 4 Bit  | belegte Plätze im Verhältnis zur Größe, 0 bis 15 Sechzehntel             |
| Verworfen             | 4 Bit  | verworfene Frames im Zeitraum, ab 15 gekappt                             |

- **Größe:** 30 Bit, knapp 4 Byte je eigenem HEY. Relay-Kopien tragen das Feld mit, es wächst nicht je Hop. Eigene Abschätzung.
- **Weg zur Karte:** Das Gateway setzt das MC5-HEY in die UDP-Daten um (3.3). Für den Lastbericht braucht es dort ein eigenes, benanntes Feld, keine Stelle im MC4-Text. Der Server gibt es im INTERLINK-JSON des HEY weiter, die Karte legt eine Zeitreihe je Knoten an.

| Option                                         | Bewertung     | Grund                                                                                          |
| ---------------------------------------------- | ------------- | ---------------------------------------------------------------------------------------------- |
| A Lastbericht im MC5-HEY, alle Knoten          | empfohlen     | Knapp 4 Byte je HEY, erreicht die Karte auch von Knoten ohne Gateway                           |
| B Nur Gateways melden über ihren Server-Status | Übergang, MC4 | Kostet keine Sendezeit und geht schon vor MC5. Zeigt nur Gateways, nicht die Relays dazwischen |
| C Feld im MC4-HEY-Text                         | verworfen     | Server, Karte und Nachbarmatrix läsen es als Relay-Bericht                                     |
| D Eigenes Telemetrie-Frame                     | verworfen     | Zusätzliche Frames, genau die Last, die gemessen werden soll                                   |

**Grenzen:**

- **Entwurf:** Feldbreiten und Zeitraum sind Vorschläge. Im Format ist kein solches Feld.
- **Server und Karte:** Beide brauchen eine Änderung, um das Feld zu lesen, zu speichern und anzuzeigen. Das liegt außerhalb dieses Repositorys.
- **Messung im Knoten:** Die 10-s-Summen sind nicht auf dem Bench gegen ein SDR geprüft.

## 5. Fehlerszenarien

Geprüfte Stände: fork-dev `b8c94f94`, das offizielle Release v4.40a (78 % des Feldes) und v4.35p (12 %, ältester verbreiteter Stand). v4.35v (8 Knoten) ist mitgelesen. Andere Tags nur dort, wo unten einer genannt ist.

| Szenario                                                        | Erkennung                                                                                                                                                                               | Reaktion                                                                                                                                                       | Lücke                                                                                                                                                                                    | ab Stufe |
| --------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------: |
| MC4-Knoten empfängt ein MC5-Frame                               | Im eigenen Profil nur, wenn das Sync-Wort durchrutscht und der Spreizfaktor gleich ist. Dann erstes Byte nicht in der MC4-Liste, `decodeAPRS` liefert 0 (`src/aprs_functions.cpp`)      | kein Relay, keine Anzeige, kein ACK. Ausgabe nur als `[LOG]`-Zeile und `[LORA-ERROR]`, Details unter der Tabelle                                               | Rückfallschutz, kein Bench-Test                                                                                                                                                          |        2 |
| MC5-Frame stoppt eine offene MC4-Wiederholung                   | Bytes 1 bis 4 des MC5-Frames gleichen der ID eines offenen Ring-Slots. v4.40a vergleicht vor `decodeAPRS` jedes Frame (`src/lora_functions.cpp`, Dekodierung `:939`; v4.35p `:395-404`) | Der Slot gilt als gehört, die eigene Wiederholung oder der Relay dieser MC4-Sendung entfällt. fork-dev gibt erst nach erfolgreicher Dekodierung frei (`:1084`) | Im eigenen Profil empfängt MC4 das Frame nicht, das Risiko bleibt nur als Rückfall. Bench-Test auf v4.35v fehlt. Anforderung an den Kopf in 3.3                                          |        2 |
| MC5-Typbyte gleich einem MC4-Byte                               | Prototyp-POS beginnt mit 0x21. Mit Version 1 träfen auch die Typen 26 und 28, mit Version 2 die Typen 0 und 1                                                                           | MC4 prüft danach Pfadende, Rufzeichen, NUL und 16-Bit-FCS (`src/aprs_functions.cpp`) und verwirft praktisch immer                                              | Erstes Byte ab 0x80 legen (3.3). Ein 0x41-Byte liefe in den ACK-Pfad, den Tags bis v4.35p_20260324 ohne Plausibilitätsprüfung weitersenden, siehe unten                                  |        2 |
| Hash-Kollision im Pfad                                          | Relay findet den eigenen Hash im Pfad                                                                                                                                                   | Frame wird als Schleife verworfen                                                                                                                              | 0,003 % falsche Treffer bei 1.437 Rufzeichen. Das reale Netz ist größer, Annahme: etwas mehr Kollisionen                                                                                 |        4 |
| Hash ohne Namen                                                 | Anzeige findet den Hash in keiner Nachbartabelle                                                                                                                                        | Anzeige zeigt den Hash                                                                                                                                         | Reine Anzeige, die Dekodierung bleibt intakt (05a §7)                                                                                                                                    |        4 |
| Zeit-Sync verloren                                              | Knoten ohne NTP, GPS und RTC hat keine Uhrzeit                                                                                                                                          | wartet auf das nächste Beacon, bis zu 30 Minuten statt 10                                                                                                      | Neustart ohne Uhr zeigt bis zu 30 Minuten keine Zeit. MC4-Beacons bleiben den ganzen Übergang                                                                                            |        1 |
| HEY-Kappung blendet einen Knoten aus                            | Der Knoten fehlt in der HEY-Sicht, kein Alarm                                                                                                                                           | Er bleibt über POS und Text sichtbar, wenn er sendet                                                                                                           | Bei höchstens 2 Relays sind 25,7 % der Absender nicht mehr in HEY zu sehen, 13,5 % in keinem Verkehr (06b §4)                                                                            |        1 |
| Ein quittierendes Gateway erreicht den Absender nicht           | Kein ACK, der Absender wiederholt nach etwa 40 s bis zu 3-mal (`src/lora_functions.cpp`)                                                                                                | Zusätzliche Text-Frames                                                                                                                                        | Verlust der Redundanz: der Hörer verpasst 25 % je Kopie, bei zwei Kopien 6 % (06a, ACK)                                                                                                  |        1 |
| MC4- und MC5-Kopie gelten als zwei Nachrichten                  | Doppelte Anzeige oder doppeltes ACK                                                                                                                                                     | Dieselbe 32-Bit-ID in beiden Kopien verknüpft beide (4.2)                                                                                                      | Nicht spezifiziert und nicht getestet (06a, Annahme)                                                                                                                                     |        3 |
| Server bekommt beide Kopien mit verschiedener ID oder Hash-Pfad | Server zeigt die Nachricht doppelt oder einen Pfad aus Hashes statt Rufzeichen                                                                                                          | Gateway müsste MC5- und MC4-Kopie einer ID zuordnen. Das ist nicht festgelegt                                                                                  | Server dedupliziert vermutlich nach ID und liegt außerhalb des Repositorys. Zuordnung offen (Abschnitt 8)                                                                                |        4 |
| MC4-Knoten sendet in ein MC5-Frame                              | MC5-Empfänger hört das MC4-Frame, aber kein MC5-Frame, Empfangsquote sinkt                                                                                                              | keine, die MC4-Kopie trägt die Nachricht im Übergang                                                                                                           | Schnellmodus nach drei belegten Kanalabfragen wartet nur 100 ms, verdeckte Knoten halten gar nicht. Auf upstream `dev` hält ein Knoten mit lange wartendem Frame nur 0,1 bis 1,5 s (4.1) |        4 |
| MC5-Frame reicht nicht so weit wie MC4                          | Empfangsquote je Strecke unter der des MC4-Frames                                                                                                                                       | keine im Übergang, die MC4-Kopie trägt. Vor der Umschaltung mehr Relays an den schwachen Strecken                                                              | SF10 kostet 2,5 dB. Gerechnet 11,6 bis 24,1 % der Strecken und 4,0 bis 10,9 % der Sender (7.11)                                                                                          |        4 |
| MC5-Empfänger schaltet zu spät um                               | MC4-Frame empfangen, kein MC5-Frame, obwohl die Strecke reicht                                                                                                                          | Schutzlücke des Senders oder längere MC5-Präambel (4.1)                                                                                                        | Umschaltzeit auf keinem Board gemessen. Bei SF10 bleiben 33 ms Präambel                                                                                                                  |        4 |
| MC5-Frame ohne MC4-Zwilling im Übergang                         | Kein Knoten hört im MC5-Profil, keine Sperrzeit schützt das Frame                                                                                                                       | wird nicht gesendet, Regel in 3.3                                                                                                                              | Dateiübertragung und jeder neue Typ ohne MC4-Gegenstück erst ab Stufe 5                                                                                                                  |        4 |
| MC5-Relay hört nur die MC4-Kopie                                | MC5-Kopie fehlt hinter einem MC4-Relay oder einer Strecke, die nur SF11 trägt                                                                                                           | Relay bildet die MC5-Kopie aus der MC4-Kopie neu                                                                                                               | Vorschlag, nicht spezifiziert. Ohne die Regel misst die Empfangsquote nur Ketten aus MC5-Relays (3.3)                                                                                    |        4 |
| MC5-Knoten verpasst ein MC4-Frame im Empfangsfenster            | Lücke im Empfang direkt nach einem MC4-Frame                                                                                                                                            | keine                                                                                                                                                          | MC4-Knoten halten in dieser Zeit, betroffen sind nur Knoten im Schnellmodus. Fensterlänge auf dem Bench festlegen                                                                        |        4 |
| Gateway kennt HW und FW noch nicht                              | kein HEY des Absenders gehört                                                                                                                                                           | Felder bleiben leer                                                                                                                                            | Server und Web zeigen Hardware erst nach dem ersten HEY. Längere HEY-Intervalle verlängern das                                                                                           |        4 |
| Knoten ohne Update nach der Umschaltung                         | Er sendet auf EU8, kein MC5-Knoten hört dort                                                                                                                                            | keine. Eine einseitige Ansage auf EU8 ist möglich (Abschnitt 6)                                                                                                | Beabsichtigt. Den Server erreicht er nicht mehr                                                                                                                                          |        5 |
| Wichtiger Relay oder Gateway ohne Update am Stichtag            | Das MC5-Netz zerfällt an dieser Stelle, Knoten dahinter erreichen kein Gateway                                                                                                          | Umschaltkriterium zählt Relays und Gateways nach dem Verkehr, den sie weiterleiten (Abschnitt 6)                                                               | Schwelle nicht festgelegt                                                                                                                                                                |        5 |
| Relay auf einem gezielten Weg fällt aus                         | Der Relay davor hat ihn lange nicht gehört, sonst keine Quittung beim Absender nach etwa 40 s                                                                                           | Relay davor flutet ab hier, sonst wiederholt der Absender geflutet und sucht den Weg neu (4.9)                                                                 | Ein Ausfall vor wenigen Minuten wird erst über die Wiederholung bemerkt. Nicht gebaut, nicht simuliert                                                                                   |        5 |
| Gezielter Weg trägt in der Gegenrichtung nicht                  | Quittung kommt nicht an, der Absender wiederholt geflutet                                                                                                                               | Für diesen Partner wird geflutet, bis die Sperre abläuft (4.9)                                                                                                 | Gegenrichtung nur für 59,2 % der Strecken zwischen Relays belegt                                                                                                                         |        5 |

**Empfangspfad eines MC4-Knotens bei unbekanntem ersten Byte:**

- **ACK-Pfad:** `handleACK` greift nur bei 0x41. Ab v4.35s prüft es die Plausibilität (`isPlausibleAckFrame`, Commit 0cac4aea vom 27.08.2026). In v4.35a, v4.35h, v4.35i und v4.35p_20260324 fehlt die Prüfung: Jedes 0x41-Bruchstück läuft dort als ACK und wird weitergesendet, wenn es neu ist und Byte 5 einen Hop über 0 trägt. Das betrifft v4.35p und damit etwa 12 % des Feldes; v4.40a hat die Prüfung.
- **Dekodierung:** `decodeAPRS` liefert bei 0x3C, Länge unter 16 und jedem anderen unbekannten Byte 0 (`src/aprs_functions.cpp`). Auf v4.40a und v4.35p verhält es sich gleich.
- **Dedup:** `is_new_packet` liest den Ring nur und schreibt nichts (`src/lora_functions.cpp`).
- **Ring-Freigabe:** Die Vergleichsschleife steht in v4.40a und v4.35p gleich. Das Gate `rx_decoded` stammt von Commit 304414f1 (26.10.2026), erster Tag v4.40a.11.06, ist also nur im Fork und noch in keinem offiziellen Release.
- **Nebenwirkung:** Nur Ausgabe. Mit `bDisplayLog` druckt `OnRxDone` für jedes Frame eine `[LOG]`-Zeile, auch für Typ 0 mit leerem `aprsmsg` (`src/lora_functions.cpp`). Mit `bDisplayCont` folgt `[LORA-ERROR]` (`:1503-1506`).

## 6. Rollout

Stufe 0 ist der heutige Zustand: nur MC4, HEY bis 4 Relays, POS alle 30 Minuten, Zeitbeacon alle etwa 10 Minuten, jedes hörende Gateway quittiert einen Text mit zwei ACK-Kopien.

| Schritt | Stufe | Inhalt                                                                                                                                                                                                                     | Abnahmekriterium                                                                                                                                                                                                      |
| ------: | ----: | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
|       1 |     1 | Zeitbeacon-Intervall auf 30 Minuten, eine Servereinstellung ohne Firmware                                                                                                                                                  | Im Mitschnitt etwa 5 statt 15 Beacons je aktiver Stunde, linear gerechnet (06a). Kein Knoten meldet längere Zeitlücke                                                                                                 |
|       2 |     1 | Trickle zählt nur direkte HEY (`src/lora_functions.cpp`, `src/hey_policy.h`)                                                                                                                                               | Native Tests grün, am Bench HEY-Zahl je Knoten ohne Relay-Kopien stabil                                                                                                                                               |
|       3 |     1 | HEY-Weiterleitung auf höchstens 2 Relays, HEY-Intervall 30 Minuten, Haltezeit `NBR_GW_HOLD_MIN` für Gateway-Kennzeichen 90                                                                                                 | Mitschnitt zeigt weniger HEY-Frames, Gateway-Kennzeichen verfallen nicht zu früh                                                                                                                                      |
|       4 |     1 | POS: identische Nutzlast nicht wiederholen, Heartbeat 60 Minuten                                                                                                                                                           | POS-Frames je Absender sinken, Sensoränderungen kommen unverändert an                                                                                                                                                 |
|       5 |     1 | Gateway: ein ACK je Text                                                                                                                                                                                                   | Weniger ACK-Ereignisse im Mitschnitt, Absender wiederholen nicht öfter                                                                                                                                                |
|       6 |     2 | Spezifikation, Testvektoren, erstes Byte ab 0x80, Bytes 1 bis 4 gegen MC4-IDs prüfen, Bit „gezielt“ und Relay-Regel (4.9), MC4-Empfangstest auf dem Bench                                                                  | v4.40a, v4.35p und fork-dev verwerfen MC5 ohne Nebenwirkung, kein offener Slot wird freigegeben. Rundlauf im Host-Gate                                                                                                |
|      6a |     2 | SF10 und Sync-Wort des MC5-Profils bestätigen: Paketfehlerrate von SF10 gegen SF11 auf schwachen Strecken, Sync-Wort-Messung (7.11)                                                                                        | Der Bench zeigt, welche Grenze der Streckenbilanz gilt. Sync-Wort auf SX126x, SX127x und LR2012 gleich und von MC4 getrennt                                                                                           |
|      6b |     2 | Sendefolge auf dem Bench: MC4-Frame, Schutzlücke, MC5-Frame. Sperrzeit auf v4.40a, v4.35p und upstream `dev`, Umschaltzeit und Fenster beim MC5-Empfänger                                                                  | Kein MC4-Knoten sendet in das MC5-Frame, auch nicht mit lange wartendem Frame. Der MC5-Empfänger fängt es auf allen Chip-Familien, Schutzlücke festgelegt                                                             |
|      6c |     2 | Sperrzeit nach Empfang als Regel in der offiziellen Firmware: mindestens das längste MC5-Frame plus Schutzlücke (4.1)                                                                                                      | Regel steht in upstream `dev` vor dem nächsten offiziellen Release, nativer Test                                                                                                                                      |
|      6d |     2 | Gezielte Weiterleitung auf dem Bench: drei eigene Knoten in Reihe, Wegsuche, Ausfall des mittleren Relays, einseitige Strecke (4.9)                                                                                        | Nachricht kommt in jedem Fall an, spätestens geflutet. Sendungen je Nachricht gezählt, gezielt gegen geflutet                                                                                                         |
|       7 |     2 | Flash, RAM, CPU von Codec und Tabellen auf ESP32 und nRF52                                                                                                                                                                 | Passt in Flash und RAM von RAK4631 und ESP32 ohne PSRAM (Q7 in 00)                                                                                                                                                    |
|       8 |     3 | MC5 empfangen in allen Varianten, noch kein MC5-Senden                                                                                                                                                                     | Anteil MC5-fähiger Knoten im HEY gemessen, MC4-Verkehr unverändert                                                                                                                                                    |
|       9 |     4 | MC5 im MC5-Profil direkt nach jedem MC4-Frame, 12 bis 18 Monate. Kein MC5-Frame ohne MC4-Zwilling. Fähigkeits-Flag nach Bench                                                                                              | Übergangslast im Mitschnitt höchstens 1,4, erwartet etwa 1,27. Empfangsquote der MC5-Frames je Strecke gemessen und mit der Streckenbilanz verglichen. Anteil MC5-fähiger Knoten monatlich aus der Firmware-Statistik |
|      10 |     5 | Umschalten auf MC5 allein, an einem angekündigten Datum. Knoten ohne Update bleiben zurück. Danach gezielte Weiterleitung für persönliche Nachrichten, Dateiübertragung, kürzere Wartezeiten und MC5.1 mit Textkompression | Umschaltkriterium erfüllt, siehe unten. Danach MC5 allein bei etwa 0,27 der heutigen Sendezeit je Frame                                                                                                               |

- **Umschaltung (Plan DK5EN):** MC5 wird schon im Übergang gesendet, auch wenn es kaum genutzt wird. Gemessen wird, wie viele Knoten die Firmware tragen, die MC5 spricht. Sind es genug, fällt MC4 weg. Ältere Knoten bleiben bewusst zurück und hören dann niemanden mehr.
  - **Warum 12 bis 18 Monate:** Die Dauer folgt der Verbreitung der Firmware, nicht dem Funk. Reicht die Verbreitung früher, kommt die Umschaltung früher.
  - **Was die MC5-Kopie in dieser Zeit kostet und bringt:** etwa 27 % zusätzliche Sendezeit und keine zusätzliche Verbindung. Sie erprobt alle Frame-Typen, Relays, Gateways und die Server-Zuordnung im Feld und misst die Empfangsquote je Strecke.
  - **Verworfen:** die MC5-Kopie im Übergang nur für das eigene HEY senden. Das mäße jede direkte Strecke für unter 1 % zusätzliche Sendezeit, erprobte aber Text, POS, Relay und Gateway nicht vor dem Schnitt. Die 1 % sind eigene Abschätzung aus 5,3 % Originalen unter den HEY und 35,7 % HEY-Anteil (06b §2).
  - **Erfahrung:** v4.40a erreichte 78 % der meldenden Knoten nach knapp zwei Monaten. v4.35p hielt zum selben Zeitpunkt 12 %, die übrigen 10 % verteilen sich auf andere Stände (Firmware-Statistik eines Kartenservers, 30.11.2026).
  - **Empfehlung Kriterium:** Anteil MC5-fähiger Knoten aus der Firmware-Statistik und die gemessene Empfangsquote der MC5-Frames je Strecke. Die Quote zeigt die echte MC5-Reichweite vor dem Schnitt. Schwellen sind noch nicht festgelegt.
  - **Relays und Gateways zählen nach Verkehr:** Fehlt am Stichtag ein Bergrelais oder ein Gateway, zerfällt das MC5-Netz dort, auch wenn 90 % der Knoten aktualisiert sind. Das Kriterium wiegt sie darum nach dem Verkehr, den sie weiterleiten, nicht nach Köpfen.
  - **Empfehlung Ablauf:** Datum vorher ankündigen und in Firmware oder Server-Beacon mitgeben, damit kein Knoten auf ein Handupdate angewiesen ist. Nicht beschlossen.
  - **Nachzügler:** Nach der Umschaltung hört ein MC5-Knoten nur noch im MC5-Profil. Ein Knoten ohne Update hört dann noch, was auf EU8 gesendet wird, aber niemand hört ihn. Einzelne Gateways können einige Wochen einen Hinweistext mit der Update-Aufforderung auf EU8 senden. Den Server erreicht ein Nachzügler darüber nicht.
  - **Kein Nachlauf für den Empfang:** Ein Knoten, der Nachzügler weiter hören soll, müsste im Übergangsmodus bleiben und auf EU8 hören. Er empfinge dann kein MC5-Frame ohne vorangehendes MC4-Frame und fiele für das MC5-Netz aus.
  - **Vorbild:** Meshtastic schnitt bei 1.2 und 2.0 hart, die App drängte zum Update. Regionale Netze stellten von LongFast auf MediumFast an einem Stichtag um und ließen einige alte Knoten als Wegweiser stehen. MeshCore markierte das alte EU-Profil in der App als veraltet. Quellen in 7.11.
- **Reihenfolge:** Stufe 1 braucht kein Format. Stufe 3 liegt vor Stufe 4, weil ein MC5-Frame ohne MC5-Empfänger nur Last bringt.
- **Bench-Test:** Er läuft auf dem offiziellen v4.40a und auf v4.35p, nicht nur auf fork-dev. Ein Test nur auf fork-dev übersieht die Ring-Freigabe.
- **Break-even:** Im MC5-Profil mit SF10 kostet der Übergang je Monat 0,27 der heutigen Last zusätzlich, danach spart MC5 0,73 je Monat.
  - Die Ersparnis gleicht den Übergang nach etwa 4,4 Monaten aus, wenn er 12 Monate dauerte, und nach 6,6 Monaten bei 18. Auf EU8 wären es 15 und 22 Monate.
  - Eigene Rechnung ohne Frame-Hebel und ohne zusätzliche Relay-Kopien auf den kürzeren Strecken, Anhang E.

## 7. Entscheidungen

Die Reihenfolge folgt der Unumkehrbarkeit. Die ersten drei werden Teil des Frameformats. Danach folgen die Zielwerte, die Textkompression und fünf Verhaltensänderungen der Firmware. Entscheidung 11 legt den Spreizfaktor des MC5-Profils fest. Entscheidung 12 gehört ebenfalls zum Format und steht am Ende, weil sie am 02.12.2026 dazukam.

Alle Empfehlungen sind die von DK5EN; was davon entschieden ist, steht in der Tabelle am Anfang. Die Entscheidungen 6 bis 10 wirken auf den Live-Funkverkehr, sobald die Firmware ausgerollt ist.

Die Übergangslasten in 7.4 bis 7.10 gelten für MC5 im eigenen Funkprofil mit SF10 und CR 4/5, ohne Textkompression. Ohne Hebel sind es 1,269.

- **Rechnung:** MC4-Anteil 1, MC5-Anteil 0,269, jeder mal eins minus seinen gesparten Anteil. In der Spalte „MC5 allein“ wirkt der Hebel nur auf den MC5-Anteil. Eigene Abschätzung.
- **Herkunft der gesparten Anteile:** 06a und 06b, dort auf EU8 mit Textkompression gemessen. Angenommen ist, dass sie im MC5-Profil und ohne Textkompression gleich bleiben.
- **Zum Vergleich:** Für MC5 auf EU8 mit Textkompression beginnt dieselbe Rechnung bei 1,527. Diese Werte stehen in 06a und 06b.
- **Folge:** Im MC5-Profil ist der MC5-Anteil nur noch ein Fünftel der Last. Die Frame-Hebel zahlen sich vor allem aus, wenn auch MC4 sie bekommt.

### 7.1 Pfadform: 2-Byte-Hash je Relay (unumkehrbar im Format)

**Empfehlung (DK5EN): 2-Byte-Hash je Relay. Der Hop-Zähler spart 3,7 Punkte Sendezeit, kostet aber die Zuordnung der HEY-Berichte zu ihrem Relay und damit die Topologie.**

> **Entscheidung nötig:** A, B oder C.

**Worum es geht:** Jeder Relay hängt heute sein Rufzeichen an den Pfad, 9,4 Byte je Hop. MC5 ersetzt das durch einen 16-Bit-Hash des Rufzeichens oder durch eine bloße Zählung.

- **Heute:** Ein HEY trägt je Relay einen Signalbericht, die Zahl der Berichte gleicht der Relay-Zahl in 99,65 % der HEY (05a §5.3). Die Pfadform lässt sich nach dem Start nur mit einem MC5.1 ändern.
- **Hash:** Ein Hash ist die gekürzte Prüfsumme des Rufzeichens. Er nennt den Relay nur, wenn der Empfänger eine Nachbartabelle hat.
- **Kollisionen:** Bei 16 Bit teilen 2,0 % der 1.437 Rufzeichen des Mitschnitts ihren Hash. Falsche Schleifenerkennung 0,003 %. Ein 1-Byte-Hash scheidet aus: 99,4 % der Rufzeichen kollidieren, ein Relay verwürfe 1,3 % fremder Frames (05a §5.3).

| Option             | Folge                                             | MC5 zu MC4 | Aufwand | Risiko                                 | Verlust                                    |
| ------------------ | ------------------------------------------------- | ---------: | ------- | -------------------------------------- | ------------------------------------------ |
| **A 2-Byte-Hash**  | Pfad 2 Byte je Relay, Berichte bleiben zuordenbar |      0,555 | gering  | 2,0 % der Rufzeichen teilen einen Hash | Relay-Namen nur über die Nachbartabelle    |
| B Nur Hop-Zähler   | Pfad nur eine Zahl                                |      0,518 | gering  | Topologie aus HEY nicht mehr aufbaubar | alle Relay-Identitäten, 3,7 Punkte gespart |
| C Volle Rufzeichen | Pfad wie heute, binär gepackt                     |      0,607 | gering  | keines                                 | 5,2 Punkte mehr Sendezeit als A            |

**Empfehlung mit Grund:** A. Ohne Relay-Zuordnung lässt sich die Nachbarmatrix aus einem weitergeleiteten HEY nicht speisen (05a §5.3, Topologie-Kampagne). B wäre besser, wenn die HEY-Berichte wegfielen oder die Kappung auf 1 Relay fiele (Entscheidung 6).

**Grenzen:** Die Kollisionszahlen stammen von 1.437 Rufzeichen, das reale Netz ist größer (Annahme). Die Differenz 3,7 Punkte ist ohne HEY-Kappung gemessen und schrumpft mit ihr, nicht neu gerechnet.

### 7.2 Positionsauflösung: 21/22 Bit (unumkehrbar im Format)

**Empfehlung (DK5EN): 21 Bit Breite und 22 Bit Länge. Das reicht verlustfrei für das MC4-Raster und ist das kleinste der drei Formate.**

> **Entscheidung nötig:** A, B oder C.

**Worum es geht:** MC4 sendet Positionen als Text auf einem Raster von 0,01 Bogenminuten, das sind 18,5 m in Nord-Süd-Richtung. MC5 muss eine Bitbreite wählen.

- **Heute:** Das MC4-Raster ist fest, alle drei Breiten geben es exakt zurück (05a §5.4). Die Breite ist Teil des POS-Layouts und im Frame nicht änderbar.

| Option          | Schritt Nord-Süd | POS-Mittel | Fehler gegen den Rohwert | Rundlauf auf das MC4-Raster | Mehrkosten gegenüber A |
| --------------- | ---------------: | ---------: | -----------------------: | --------------------------- | ---------------------- |
| **A 21/22 Bit** |           9,55 m | 53,87 Byte |        nicht ausgewiesen | exakt, verlustfrei          | keine                  |
| B 22/23 Bit     |           4,78 m | 54,28 Byte |         höchstens 2,82 m | exakt                       | 0,4 Byte je POS        |
| C 24/25 Bit     |           1,19 m | 54,62 Byte |         höchstens 0,70 m | exakt                       | 0,8 Byte je POS        |

**Empfehlung mit Grund:** A. Solange Sender nur auf dem MC4-Raster senden, bringen B und C nichts außer Bytes. Die 2,82 m und 0,70 m sind Abstände zum Rohwert, kein Verlust gegenüber MC4. B oder C wären besser, wenn eine künftige Firmware feinere Positionen sendet.

**Grenzen:** Die Prototyp-Zahlen in 05 (0,555 und 0,527) sind mit 22/23 Bit gerechnet. Mit 21/22 Bit liegt das POS-Frame um 0,4 Byte darunter, nicht neu gemessen. Das Raster 18,5 m gilt für Nord-Süd, Ost-West wird zu den Polen hin schmaler.

### 7.3 Trailer-Felder MOD und LASTHW: je Frame streichen (unumkehrbar im Format)

**Empfehlung (DK5EN): MOD und LASTHW je Frame streichen und Hardware und Firmware nur im HEY senden. Das spart 1,5 Punkte Sendezeit, verliert aber die Anzeige des letzten Hops je Frame.**

> **Entscheidung nötig:** A oder B.

**Worum es geht:** Im MC4-Trailer stehen HW, MOD, LASTHW, FW und die Firmware-Unterversion, zusammen 5 Byte je Frame. MOD enthält Modulation und Land, LASTHW die Hardware des letzten Relays.

- **Heute:** Ein Relay überschreibt MOD und LASTHW, sie beschreiben also nur den letzten Hop. 99,8 % der gehörten Frames tragen denselben MOD-Wert, insgesamt gibt es zwei (05a §5.1).
- **Wirkung:** Server und Web zeigen Modulation und Relay-Hardware heute an.
- **HW und FW:** Die Hardware bleibt je Absender gleich, in 98,3 bis 99,2 % der Frames. Die Firmware ändert sich über die 84 Tage des Mitschnitts (05a §5.1).

| Option          | Folge                                                              | Kosten                                                                    | Verlust oder Nutzen                                                                                      |
| --------------- | ------------------------------------------------------------------ | ------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| **A Streichen** | MOD und LASTHW entfallen. Hardware, Firmware, Unterversion ins HEY | HEY trägt 3 Byte Gerätedaten, 1,5 Punkte Sendezeit, im Prototyp enthalten | Kein Blick auf Relay-Hardware und Modulation je Frame. Andere Typen kennen HW und FW erst nach einem HEY |
| B Behalten      | MOD und LASTHW bleiben mit 2 Byte je Frame                         | 1,7 Byte und 13,5 ms je Frame, Übergangslast 1,570 statt 1,555 (05a §5.1) | Mehr-Profil-Betrieb bleibt sichtbar                                                                      |

**Empfehlung mit Grund:** A. Auf einem Netz mit einem Funkprofil geht keine Information verloren. B wäre besser, wenn mehrere Funkprofile zugleich im Netz laufen sollen und der Server die Modulation je Frame braucht.

**Grenzen:** Die Entscheidungen 6 und 7 verdünnen die HEY, Gerätedaten kommen dann seltener an. Nicht gemessen: Gerätedaten nur in jedem n-ten HEY oder nur bei Änderung.

### 7.4 Zielwerte: halten und getrennt messen (blockierend für die Abnahme)

**Empfehlung (DK5EN): 40 % je Nachricht und 1,4 im Übergang als Messlatten halten und drei Gewinne getrennt messen: Format, Funkprofil und Frame-Zahl. Das Funkprofil erreicht die 1,4 mit etwa 1,27, das Format allein verfehlt die 40 %.**

> **Entscheidung nötig:** A oder B.

**Worum es geht:** Drei Messzahlen entscheiden.

- **Format:** Das Verhältnis MC5 zu MC4 bei gleichem Funkprofil sagt, wie klein das Format ist.
- **Übergangslast:** Sie sagt, wie viel Sendezeit MC4 plus MC5 zusammen gegenüber der heutigen MC4-Last brauchen.
- **Reichweite:** Der Anteil der heutigen Strecken, die MC5 trägt, sagt, was das schnellere Funkprofil kostet.

**Stand:**

- **Format:** Ohne Textkompression erreicht es auf EU8 0,555 und eine Übergangslast von 1,555. Mit Textkompression sind es 0,527 und 1,527, bei CR 4/5 0,470 (05 §2).
- **Funkprofil:** SF10 und CR 4/5 senken das MC5-Frame auf 0,269 der MC4-Sendezeit und den Übergang auf etwa 1,27. Dieser Gewinn kostet Reichweite, der des Formats nicht (7.11).
- **Boden:** Ein Frame ohne Nutzlast kostet 18 % des mittleren MC4-Frames. Der mittlere MC5-Frame besteht zu 33 % aus diesem Boden (05 §1).
- **Hebel:** Das mäßige Paket erreicht im MC5-Profil für MC5 allein etwa 1,19 und für beide Formate 0,87. Auf EU8 mit Textkompression sind es 1,376 und 1,056 (06b §5). Eigene Abschätzung nach dem Vorspann.
- **Mit Zeitbeacon:** Das 30-Minuten-Beacon senkt die Last im MC5-Profil weiter auf etwa 1,17 und 0,78. Auf EU8 mit Textkompression sind es 1,33 und 0,94 (06 §3).

| Option             | Folge                                                                                                                               | Risiko und Verlust                                                                                                              |
| ------------------ | ----------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| **A Ziele halten** | Format an 40 % messen, bei gleichem Funkprofil. Übergang an 1,4. Reichweite an der Streckenbilanz. Frame-Hebel zählen nur gegen 1,4 | 40 % bleibt für das Format rot. Die 1,4 hängen am Funkprofil und damit an der Reichweite                                        |
| B Lockern          | Ziel auf etwa 56 % und 1,56, den Stand des reinen Formats auf EU8 ohne Textkompression                                              | Ziel auch ohne Funkprofil erreicht. Niemand geht die Frame-Zahl an, und der Preis des Funkprofils verschwindet aus der Rechnung |

**Empfehlung mit Grund:** A. Die drei Gewinne haben verschiedene Preise: Das Format kostet Entwicklung, das Funkprofil Reichweite, die Frame-Hebel Sichtbarkeit. Wer sie zusammenzählt, sieht den Preis nicht mehr. B wäre besser, wenn das Funkprofil an der Reichweite scheitert und die Frame-Hebel an Server, Karte oder Absichten der Betreiber. Dann wäre 1,56 das ehrliche Ziel.

**Grenzen:**

- Bei A bleibt das Ziel 40 % für das Format verfehlt. Es dient als Messlatte, nicht als Zusage.
- Die Werte 1,19, 1,17, 0,87 und 0,78 sind bestenfalls erreichbare Lasten, also untere Schranken ohne Rückwirkung des Netzes.
- Fällt das Funkprofil weg, bleibt auf EU8 ohne Beacon keine Reserve zum Ziel 1,4, mit Beacon etwa 0,05.
- Die Rückwirkung über den Trickle senkt die Einsparung weiter (7.6). Die Frame-Hebel sind gerechnet, nicht simuliert (06b §6).
- Für die Reichweite gibt es noch keinen Zielwert. Die Streckenbilanz liefert die Erwartung, die Schwelle legen die Maintainer fest (7.11).

### 7.5 Textkompression: auf MC5.1 verschieben

**Empfehlung (DK5EN): Textkompression erst mit MC5.1. Sie kostet 22 bis 34 kB Flash für etwa 3 Punkte Sendezeit und braucht Tabellen, die auf öffentlichem Text trainiert werden.**

> **Entscheidung nötig:** A oder B.

**Worum es geht:** Ein statisches Modell, das auf Chat-Text trainiert ist, komprimiert den Text des Frames. Es besteht aus Tabellen im Flash und einem Arithmetik-Decoder.

- **Heute:** Das beste Modell spart 44 bis 50 % der Bytes bei Chat über 20 Byte (05 §1). Chat ist etwa 11 % der Sendezeit, das Netz spart damit rund 3 Punkte (0,555 auf 0,527).
- **Flash:** Tabellen für Chat 22,3 kB, mit Steuertext und POS-Kommentar 34,3 kB (05a §3a).
- **Warum jetzt:** Annahme: Das Format muss ein reserviertes Bit für die Textart und eine Regel für unbekannte Flags enthalten, damit MC5.1 ohne neuen Übergang kommt.
- **Folge für die Last:** Ohne Textkompression liegt die Übergangslast auf EU8 um etwa 0,03 höher, im MC5-Profil um etwa 0,014. Auf EU8 hätte das mäßige Paket dann bei MC5 allein keine Reserve mehr zum Ziel 1,4, im MC5-Profil bleibt sie. Eigene Abschätzung, siehe 7.4.

| Option          | Folge                                                                                                    | Kosten                                                                             | Risiko                                                                                                                                         |
| --------------- | -------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- |
| A Mit MC5       | Chat-Frames 0,54 der MC4-Sendezeit bei gleichem Funkprofil, Übergangslast im MC5-Profil etwa 1,26        | 22 bis 34 kB Flash und Decoder auf jedem Anzeigeknoten                             | Tabellen sind auf dem Mitschnitt trainiert. Für die Auslieferung braucht es öffentliche oder synthetische Texte, vermutlich mit weniger Gewinn |
| **B Mit MC5.1** | Chat-Frames bleiben bei 0,71 der MC4-Sendezeit bei gleichem Funkprofil, Übergangslast im MC5-Profil 1,27 | etwa 3 Punkte Netz-Sendezeit auf EU8 und 1,4 Punkte im MC5-Profil, bis MC5.1 kommt | Gering, wenn das Flag reserviert ist                                                                                                           |

**Empfehlung mit Grund:** B. Die Kosten für Flash und ein zweites Modell auf jedem Knoten stehen in keinem Verhältnis zu 3 Punkten, im MC5-Profil sind es noch 1,4. A wäre besser, wenn Flash auf allen Zielboards reichlich ist, der Chat-Anteil steigt oder das Funkprofil entfällt und das Ziel 1,4 ohne Beacon-Änderung gelten muss.

**Grenzen:** Das Modell läuft nur in Python, Flash, RAM und CPU auf ESP32 und nRF52 sind nicht gemessen (Q7 in 00). Annahme: Das reservierte Flag-Bit kostet unter 0,1 Byte je Textframe.

### 7.6 HEY-Weiterleitung begrenzen: höchstens 2 Relays plus Firmware-Korrektur

**Empfehlung (DK5EN): ein HEY höchstens über 2 Relays weiterleiten und im selben Schritt den Trickle-Zähler so korrigieren, dass er nur direkte HEY zählt. Jeder Relay auf dem Pfad muss aktualisiert sein.**

> **Entscheidung nötig:** A, B oder C. Wirkt auf Live-Funkverkehr, Betrieb und Karte, nicht auf das Frameformat.

**Worum es geht:** Ein HEY ist das Nachbarschafts-Beacon. Es wird heute bis zu 4 Relays weit weitergeleitet und wächst je Relay um 18,4 Byte. Die Kopien mit 3 und 4 Relays sind 61 % der HEY-Sendezeit (06b §4).

- **Heute:** 94,7 % der gehörten HEY sind Relay-Kopien. HEY macht 35,7 % der gehörten MC4-Sendezeit aus (06b §2).
- **Trickle:** Das ist der Timer für das eigene HEY aus Abschnitt 2. Er unterdrückt es, wenn ein Knoten 2 konsistente HEY gehört hat (`src/hey_policy.h`).
- **Fehler:** Der Zähler zählt jedes gehörte HEY einschließlich der Relay-Kopien (`src/lora_functions.cpp`). Mit weniger Kopien unterdrücken Knoten weniger und senden mehr eigene HEY.
- **Gateway:** Ein Gateway kappt Text und POS schon nach Pfadlänge. Die Zeile für HEY ist auskommentiert (`src/lora_functions.cpp`).

| Option                   | Folge                            | Sendezeit gespart MC4 / MC5 | Übergangslast MC5 allein / beide | Aufwand                        | Risiko und Verlust                                                                                     |
| ------------------------ | -------------------------------- | --------------------------: | -------------------------------: | ------------------------------ | ------------------------------------------------------------------------------------------------------ |
| A Höchstens 1 Relay      | HEY bleibt im Umkreis eines Hops |             30,5 % / 27,1 % |                    1,196 / 0,891 | Firmware aller Relays, Trickle | 49,6 % der Absender nicht mehr in der HEY-Sicht, 18,3 % der HEY-Links                                  |
| **B Höchstens 2 Relays** | HEY bis zum zweiten Hop          |             22,4 % / 19,1 % |                    1,217 / 0,993 | Firmware aller Relays, Trickle | 25,7 % der Absender und 2,9 % der HEY-Links nicht mehr sichtbar, 13,5 % der Absender in keinem Verkehr |
| C Wie heute              | HEY bis 4 Relays                 |                       0 / 0 |                    1,269 / 1,269 | keiner                         | keiner, die Last bleibt                                                                                |

**Empfehlung mit Grund:** B. Bei 2 Relays bleiben 97 % der HEY-Links sichtbar, bei 1 nur 82 %. A wäre besser, wenn die Topologie aus dem HEY nicht gebraucht wird und die Übergangslast vor der Sichtbarkeit steht.

**Grenzen:**

- Direkte Nachbarn bleiben, die Matrix wird aus dem letzten Hop jedes Frames gespeist (`src/lora_functions.cpp`). Bei A fehlen 16,6 % der Absender in jedem gehörten Verkehr, bei B 13,5 % (06b §4).
- Ein nicht aktualisierter Relay leitet weiter. Ein Relay mit `--shortpath` schreibt den Pfad auf Quelle plus sich selbst um, ein Knoten dahinter sieht die Tiefe nicht (`src/lora_functions.cpp`, Standard aus).
- Die Einsparungen sind obere Schranken ohne Rückwirkung. Mit dem Trickle-Fehler sinkt B auf 9,0 % gesparte MC4-Sendezeit. Für das mäßige Paket mit B fehlt die Rechnung am Trickle-Deckel.
- Ein Knoten mit beiden Formaten hat einen einzigen Trickle-Zähler. Zählt er nur gekappte Frames, verdoppeln sich auch seine MC4-Originale. Weil MC4 ungekappt bleibt, verdoppelt sich dann der ganze MC4-HEY-Verkehr samt Relay-Kopien: etwa +0,36, denn HEY ist 35,7 % der gehörten MC4-Sendezeit (06b §2, eigene Rechnung). Hört er ungekappte MC4-Relay-Kopien, gibt es keine Rückwirkung und die Tabellenwerte bleiben, A 1,196 und B 1,217.
- Die Streckenbilanz in 7.11 liest das SNR aus den Signalberichten weitergeleiteter HEY. Mit der Kappung tragen HEY höchstens noch zwei Berichte, die Bilanz lässt sich danach nur für die ersten zwei Hops wiederholen.
- Welcher Fall eintritt, hängt von der Zählregel im Knoten ab und ist offen. Die Relay-Tiefe im Mitschnitt ist eine Untergrenze, weil `--shortpath` die Tiefe 1 zeigt.
- Server und Web nutzen HEY für Anzeigen, die nicht in diesem Repository stehen.

### 7.7 HEY-Intervall: 30 Minuten mit schneller Phase

**Empfehlung (DK5EN): größtes HEY-Intervall 30 Minuten, die schnelle Phase nach einer Topologie-Änderung bleibt. `NBR_GW_HOLD_MIN` muss auf 90 Minuten mitgehen.**

> **Entscheidung nötig:** A, B oder C. Wirkt auf den Live-Funkverkehr.

**Worum es geht:** Das HEY startet nach jeder Änderung der Nachbarschaft bei 30 Sekunden und verdoppelt bis auf das Maximum von 15 Minuten (`src/configuration_global.h`).

- **Heute:** 55,5 % der HEY-Sendezeit kommen von Absendern, die auf dem Maximum zwischen 10 und 20 Minuten liegen (06b §4).
- **Haltezeiten:** Ein Knoten vergisst das Gateway-Kennzeichen eines Nachbarn nach `NBR_GW_HOLD_MIN` = 90 Minuten, drei Maxima (`src/nbr_matrix.h`). Alle Fenster müssen mit dem Maximum wachsen.
- **Schnelle Phase:** Ändert sich die Nachbarschaft, startet das HEY wieder bei 30 Sekunden (`src/esp32/esp32_main.cpp`, `src/nrf52/nrf52_main.cpp`). Diese Phase bleibt in A und B.

| Option                           | Folge                                         | Sendezeit gespart MC4 / MC5 | Übergangslast MC5 allein / beide | Aufwand                               | Risiko und Verlust                         |
| -------------------------------- | --------------------------------------------- | --------------------------: | -------------------------------: | ------------------------------------- | ------------------------------------------ |
| **A 30 Minuten, schnelle Phase** | Maximum 30 Minuten, nach Änderung wieder 30 s |               8,6 % / 8,0 % |                    1,247 / 1,161 | Sender-Firmware, Haltezeit 90 Minuten | neue Knoten erscheinen später in der Liste |
| B 60 Minuten, schnelle Phase     | Maximum 60 Minuten                            |             13,8 % / 12,9 % |                    1,234 / 1,096 | wie A, Haltezeit 180 Minuten          | später sichtbar, Gateway-Kennzeichen träge |
| C Wie heute                      | Maximum 15 Minuten                            |                       0 / 0 |                    1,269 / 1,269 | keiner                                | keiner                                     |

**Empfehlung mit Grund:** A. B gewinnt 5,2 Punkte mehr, die Haltezeit von 180 Minuten lässt aber nur 75 Minuten bis zur Byte-Grenze des Zeitgebers von 255 Minuten (`src/nbr_matrix.h`). B wäre besser, wenn geklärt ist, wie lange Server und Web ein stilles HEY dulden.

**Grenzen:**

- Die Werte gelten für die Variante, die Lücken unter 10 Minuten behält und nur lange Lücken streckt (06b §4). Sie ist auf dem Mitschnitt gerechnet, nicht erprobt.
- Das Intervall steckt in `TRICKLE_IMAX_S` (`src/configuration_global.h`). `HEYINFO_INTERVAL` ist definiert und unbenutzt.
- Die Wirkung hängt am Gateway-Takt: die Regel „ein HG je Intervall“, HG ist das HEY eines Gateways (`src/hey_policy.h`), folgt dem Maximum.
- Das Zeitfeld im Gateway-HEY (Entscheidung 9) konkurriert um dieselben HEY.

### 7.8 POS-Wiederholungen: identische Nutzlast unterdrücken

**Empfehlung (DK5EN): ein POS nicht senden, wenn die Nutzlast gleich der letzten gesendeten ist, mit einem Heartbeat von 60 Minuten. Es geht keine Information verloren.**

> **Entscheidung nötig:** A, B oder C. Wirkt auf den Live-Funkverkehr.

**Worum es geht:** Ein ortsfester Knoten sendet alle 30 Minuten dieselbe Position. Der Heartbeat ist die Zeit, nach der ein unverändertes POS trotzdem gesendet wird. 38,0 % der POS sind zeichengleich zur vorigen, 86,5 % liegen am gleichen Ort (06b §2).

- **Heute:** 70 % der POS-Sendezeit stammen von Knoten im 30-Minuten-Takt. 79,1 % stammen von ortsfesten Absendern (06b §3).
- **Firmware:** Der Knoten merkt sich die Zeit des letzten POS, nicht die Nutzlast (`src/loop_functions.cpp`). Für A muss er sie merken.
- **Sensoren:** Knoten mit Sensorwerten senden eine geänderte Nutzlast und werden von A nicht berührt (`src/extudp_functions.cpp`).

| Option                                | Folge                    | Sendezeit gespart MC4 / MC5 | Übergangslast MC5 allein / beide | Aufwand                   | Risiko und Verlust                                                               |
| ------------------------------------- | ------------------------ | --------------------------: | -------------------------------: | ------------------------- | -------------------------------------------------------------------------------- |
| **A Identische Nutzlast, 60 Minuten** | 19,9 % der POS entfallen |               6,3 % / 6,2 % |                    1,252 / 1,189 | Sender-Firmware, Speicher | Empfänger sehen den Absender bis zu 60 Minuten später. Kein Inhalt geht verloren |
| B Unveränderte Position, 60 Minuten   | 39,5 % der POS entfallen |             14,9 % / 14,4 % |                    1,230 / 1,081 | wie A                     | Sensoränderungen an festem Ort gehen bis zu 60 Minuten verloren                  |
| C Wie heute                           | alle 30 Minuten          |                       0 / 0 |                    1,269 / 1,269 | keiner                    | keiner                                                                           |

**Empfehlung mit Grund:** A. B spart mehr als das Doppelte. Bei Paaren am selben Ort mit anderer Nutzlast ändert sich aber in 40,6 % die Temperatur und in 28,9 % die Batterie (06b §2). A verliert nichts. B wäre besser, wenn der Server Sensorwerte ohnehin nur stündlich braucht.

**Grenzen:**

- Wie lange Server und Web einen stillen Knoten auf der Karte zeigen, steht nicht in diesem Repository. Das bestimmt den längsten Heartbeat.
- Jedes unterdrückte POS entfernt etwa 3,2 gehörte Kopien. Strecken, die nur über POS sichtbar sind, werden seltener bestätigt. Das ist nicht beziffert.
- Verpasste Beacons lassen Absender langsamer wirken. Die Einsparung ist eher zu niedrig als zu hoch geschätzt.

### 7.9 Zeitsynchronisation: Server-Beacon alle 30 Minuten plus typisierter MC5-Frame

**Empfehlung (DK5EN): das Beacon-Intervall am Server jetzt auf 30 Minuten stellen und für MC5 einen eigenen Zeitframe verwenden. Ein Zeitfeld im Gateway-HEY erst, wenn alle MC4-Empfänger aktualisiert sind.**

> **Entscheidung nötig:** A, B oder C. Die Servereinstellung wirkt sofort auf den Live-Verkehr von MC4.

**Worum es geht:** Das Zeitbeacon `{CET}` ist ein Text-Frame vom Server, das Gateways ins Mesh einspeisen. Nur Knoten ohne NTP, GPS und RTC folgen ihm.

- **Heute:** 10,8 % der gehörten MC4-Sendezeit und 13,1 % der MC5-Sendezeit sind Zeitbeacons. Jede Quelle sendet alle 606 s (06a, Zeitbeacons).
- **Altersgrenze:** Gateways und Relays verwerfen Beacons älter als 150 s (`src/cet_age.h`).
- **Warum der Server:** Das Intervall ist eine Servereinstellung außerhalb dieses Repositorys. MC4-Knoten profitieren sofort.

| Option                                      | Folge                                        | Sendezeit gespart MC4 / MC5 | Übergangslast MC5 allein / beide | Aufwand                    | Risiko und Verlust                                                                  |
| ------------------------------------------- | -------------------------------------------- | --------------------------: | -------------------------------: | -------------------------- | ----------------------------------------------------------------------------------- |
| **A 30 Minuten plus typisierter MC5-Frame** | Beacon alle 30 Minuten, in MC5 4 Byte Epoche |              7,2 % / 10,2 % |                    1,241 / 1,169 | Servereinstellung, MC5-Typ | Knoten ohne Uhr wartet bis zu 30 Minuten                                            |
| B Zeitfeld im Gateway-HEY                   | Zeit im HEY, Beacon entfällt                 |              8,9 % / 11,9 % |                  1,237 / (1,148) | Gateway und MC5-Empfänger  | MC4-Knoten ohne Uhr gestrandet, solange MC4-Beacons entfallen. Hängt am Gateway-HEY |
| C Wie heute                                 | alle 10 Minuten, Text                        |                       0 / 0 |                    1,269 / 1,269 | keiner                     | keiner                                                                              |

**Empfehlung mit Grund:** A. B spart bei MC5 allein weniger als 0,01 mehr, der Wert in Klammern gilt erst, wenn jeder MC4-Empfänger das Feld liest. B hängt an den HEY, die die Entscheidungen 6 und 7 verdünnen. B wäre besser, wenn alle MC4-Knoten aktualisiert sind. Der MC5-Zeitframe folgt im Übergang auf das MC4-Beacon und erfüllt damit die Regel aus 3.3.

**Grenzen:** Die Server-Zahlen nehmen einen linearen Zusammenhang zwischen Intervall und Beacon-Zahl an. Nur 94,3 % der 10-Minuten-Slots hören ein Gateway-HEY, gegenüber 99,5 % für Beacons, gemessen bei heutiger HEY-Rate.

### 7.10 ACK: ein Gateway quittiert einen Text

**Empfehlung (DK5EN): je Text quittiert nur ein Gateway, die anderen bleiben still. Aggregation kommt nur innerhalb des 40-Sekunden-Timers des Absenders in Frage und bringt wenig.**

> **Entscheidung nötig:** A, B oder C. Wirkt auf den Live-Funkverkehr.

**Worum es geht:** Ein Gateway quittiert einen gehörten Gruppentext mit einem 12-Byte-ACK in zwei Kopien. Mehrere Gateways quittieren denselben Text. Im Mitschnitt antworten 2,34 ACK-Frames auf einen Text (06a, ACK).

- **Heute:** ACK-Frames sind 5,1 % der gehörten MC4-Sendezeit. Das gilt für fünf dicht überlappende Standorte, nicht fürs ganze Netz (06a, Kernfakten).
- **Timer:** Der Absender wiederholt einen Text nach etwa 40 s bis zu 3-mal, wenn er ihn nicht gehört oder bestätigt bekommen hat (`src/lora_functions.cpp`). Die Wiederholung stoppt, sobald eine eigene Kopie gehört wurde (`:3458-3470`).
- **Relay:** Ein MC4-Relay kopiert vom ACK nur 12 Byte plus Anhang (`src/ack_rx_core.h`). Ein längeres ACK braucht einen neuen Typ.

| Option                                  | Folge                               | Sendezeit gespart MC4 / MC5 |  Übergangslast MC5 allein / beide | Aufwand              | Risiko und Verlust                                         |
| --------------------------------------- | ----------------------------------- | --------------------------: | --------------------------------: | -------------------- | ---------------------------------------------------------- |
| **A Ein quittierendes Gateway je Text** | 50,0 % der ACK-Ereignisse entfallen |               2,5 % / 3,3 % |                     1,260 / 1,235 | Gateway-Firmware     | Redundanz weg, Absender wiederholt bei verlorenem ACK      |
| B Aggregationsfenster 30 s              | mehrere ACK in einem Frame          |     0,8 bis 1,0 % je Format | 1,267 bis 1,266 / 1,259 bis 1,256 | Gateway und Absender | jedes einzelne ACK wartet bis zu 30 s. Neuer Frame-Typ     |
| C Im Übergang nur das MC4-ACK           | MC5-ACK entfällt                    |                  0 / 6,61 % |                     1,251 / 1,251 | Gateway und Absender | Absender muss MC4- und MC5-Kopie verknüpfen, nicht geprüft |

**Empfehlung mit Grund:** A. B bringt unter 1 %, und ab 60 s Fenster wiederholen Absender, weil 66 bis 78 % der ACK später als 40 s kommen. C wäre besser, falls die Verknüpfung von MC4- und MC5-Kopie nachgewiesen ist, und lässt sich mit A kombinieren.

**Grenzen:**

- Die Probe sind fünf überlappende Mitschnitte von bis zu 26 Stunden mit 160 Absendern. Der ACK-Anteil ist eine Eigenschaft dieser Standorte.
- ACK-Frames tragen keine Gateway-Kennung. Die Zahl der quittierenden Gateways ist aus den IDs geschätzt.
- Wie ein Gateway erfährt, dass ein anderes schon quittiert hat, ist im Modell vorausgesetzt und nicht im Code geprüft (Annahme).
- Die Redundanz ist auf dem Bench gemessen: Ein Hörer verpasst 25 % je Kopie, bei zwei Kopien 6 % (Messung GWACK-01, Zweig fork-dev).

### 7.11 Spreizfaktor des MC5-Profils: eine Stufe, auf EU8 SF10

**Empfehlung (DK5EN): eine Stufe unter dem MC4-Profil, auf EU8 SF10, und vor dem Start auf dem Bench bestätigen. Zwei Stufen sind verworfen: SF9 trägt gerechnet 24 bis 39 % der heutigen Strecken nicht.**

> **Entscheidung nötig:** A, B oder C. Das Profil selbst, die Ableitung aus dem Länderprofil und die Sendefolge sind beschlossen (02.12.2026, 4.1). Die Wahl gilt für alle Länder gleich, die Tabellen zeigen EU8.

**Worum es geht:** Ein kleinerer Spreizfaktor halbiert je Stufe die Sendezeit und kostet etwa 2,5 dB Empfindlichkeit. Weniger Empfindlichkeit heißt kürzere Strecken, das MC5-Netz braucht dann mehr Relays als das MC4-Netz.

- **Prämisse Empfindlichkeit:** Grenz-SNR nach Semtech: SF11 −17,5 dB, SF10 −15 dB, SF9 −12,5 dB. Das SNR ist das Verhältnis von Signal zu Rauschen, LoRa empfängt noch unter dem Rauschen.
- **Prämisse Reichweite:** Faustregel über den Ausbreitungsexponenten 2 bis 3,5. SF10 erreicht etwa 75 bis 85 % der Strecke von EU8, SF9 etwa 56 bis 72 %. Gelände und Antennenhöhe entscheiden mehr als die Formel.
- **Heutiges Netz:** Die Hälfte aller Empfänge an Relays liegt bei −8 dB oder darunter, ein Viertel bei −14 dB oder darunter, 5 % bei −18 dB oder darunter. Das Netz nutzt die Reserve von SF11 (Anhang F).

**Streckenbilanz (gerechnet am 02.12.2026, Anhang F):**

- **Quelle:** Jeder Relay hängt an ein HEY, das er weiterleitet, das SNR seines Empfangs. Das ergibt 231.456 Empfänge auf 1.874 Strecken zwischen 531 Knoten, 326 davon sind empfangende Relays.
- **Strecke:** ein Sender und ein empfangender Relay mit mindestens 5 Empfängen. Sie gilt als verloren, wenn ihr mittleres SNR, der Median, unter der Grenze des Spreizfaktors liegt.
- **Datengrenze:** −20 dB für SF11. Darunter liegt nur 1 % der heutigen Empfänge. Je Stufe 2,5 dB höher. Das ist die günstige Schranke.
- **Datenblattgrenze:** −17,5 dB für SF11. Sie erklärt schon 11,6 % der Strecken für verloren, die heute tragen, und ist damit die ungünstige Schranke.

| Kennzahl                                                     |  heute | SF10, Datengrenze | SF10, Datenblatt | SF9, Datengrenze | SF9, Datenblatt |
| ------------------------------------------------------------ | -----: | ----------------: | ---------------: | ---------------: | --------------: |
| Grenze für den Median der Strecke                            |  keine |          −17,5 dB |           −15 dB |           −15 dB |        −12,5 dB |
| Strecken verloren                                            |    0 % |            11,6 % |           24,1 % |           24,1 % |          39,2 % |
| Anteil der Empfänge an Relays auf diesen Strecken            |    0 % |             4,1 % |           12,8 % |           12,8 % |          32,4 % |
| Einzelne Empfänge unter der Grenze                           |    0 % |             7,8 % |           16,9 % |           16,9 % |          32,8 % |
| Sender, die kein Relay mehr hört, von 521                    |      0 |        21 (4,0 %) |      57 (10,9 %) |      57 (10,9 %) |    108 (20,7 %) |
| Relays ohne eingehende Strecke, von 326                      |      0 |         3 (0,9 %) |       15 (4,6 %) |       15 (4,6 %) |     33 (10,1 %) |
| Knoten ohne jede Strecke, von 531                            |      0 |        16 (3,0 %) |       37 (7,0 %) |       37 (7,0 %) |     69 (13,0 %) |
| Knoten, die ein Gateway über höchstens 5 Sendungen erreichen | 98,1 % |            94,2 % |           88,9 % |           88,9 % |          77,8 % |

- **Lesart SF10:** Es kostet ein Achtel bis ein Viertel der Strecken, aber nur 4 bis 13 % der Empfänge an Relays. Verloren gehen vor allem schwach genutzte Strecken. 89 bis 96 % der Sender behalten mindestens einen Relay.
- **Lesart SF9:** Es kostet ein Viertel bis vier Zehntel der Strecken und 11 bis 21 % der Sender.
- **Mit 3 dB Reserve für Schwund:** SF10 verliert an der Datengrenze dann 29,5 % der Strecken und 13,6 % der Sender. Die 3 dB sind eine Annahme (Anhang F).

| Option, auf EU8        | Sendezeit MC5 zu MC4 | Übergang | MC5 allein | Empfindlichkeit | Strecken verloren | Folge                                                                                     |
| ---------------------- | -------------------: | -------: | ---------: | --------------: | ----------------: | ----------------------------------------------------------------------------------------- |
| **A eine Stufe, SF10** |                 0,27 |     1,27 |       0,27 |         −2,5 dB |   11,6 bis 24,1 % | Etwa doppeltes Tempo. 4,0 bis 10,9 % der Sender brauchen einen näheren Relay              |
| B zwei Stufen, SF9     |                 0,13 |     1,13 |       0,13 |           −5 dB |   24,1 bis 39,2 % | Etwa 4-faches Tempo. 10,9 bis 20,7 % der Sender ohne Relay. Verworfen                     |
| C keine Stufe, SF11    |                 0,49 |     1,49 |       0,49 |            0 dB |             keine | Nur Sync-Wort und CR 4/5 neu. Die Reichweite bleibt, der Übergang liegt über dem Ziel 1,4 |

- **Zahlen:** Sendezeit des mittleren MC5-Frames von 35 Byte bei CR 4/5 im Verhältnis zum mittleren MC4-Frame, eigene Abschätzung (Anhang E). Mit CR 4/6 sind es 0,30 und 0,15.

**Was andere nutzen:**

| Profil                                | Wer                                                | Rohrate     | 80 Byte | Empfindlichkeit zu EU8 |
| ------------------------------------- | -------------------------------------------------- | ----------- | ------: | ---------------------: |
| SF11, BW 250 kHz, CR 4/6              | MeshCom EU8 heute                                  | 895 Bit/s   |  903 ms |                   0 dB |
| SF11, BW 250 kHz, CR 4/5              | Meshtastic LongFast, Standard                      | 1074 Bit/s  |  780 ms |                   0 dB |
| SF9, BW 250 kHz, CR 4/5               | Meshtastic MediumFast, regionale Umstellungen 2025 | 3516 Bit/s  |  226 ms |                  −5 dB |
| SF7, BW 250 kHz, CR 4/5               | Meshtastic ShortFast                               | 10938 Bit/s |   72 ms |                 −10 dB |
| SF8, BW 62,5 kHz, CR 4/8, 869,618 MHz | MeshCore EU/UK Narrow, aktuelles Profil            | 977 Bit/s   |  771 ms |           etwa −1,5 dB |

- **Meshtastic:** Der Standard bleibt LongFast. Dichte regionale Netze wechselten wegen Überlast zu MediumFast, MtnMe.sh zum 01.10.2025. Als Schwelle nennt MtnMe.sh etwa 60 Knoten in einem Gebiet.
- **MeshCore EU:** wechselte von SF11 mit BW 250 kHz auf einen schmalen Kanal. Das brachte einen schmaleren Kanal, kein Tempo. Er braucht einen stabilen Quarz (TCXO), den manche SX127x-Boards nicht haben.
- **Quellen:** [Meshtastic Funkeinstellungen](https://meshtastic.org/docs/overview/radio-settings), [Meshtastic: Abschied von LongFast](https://meshtastic.org/blog/why-your-mesh-should-switch-from-longfast/), [MtnMe.sh](https://mtnme.sh/mediumfast/), [Colorado Mesh](https://coloradomesh.org/news/mediumfast-changeover), [MeshCore Europe](https://meshcoreeurope.org/en/get-started/), [MeshCore ITA](https://meshcore-ita.github.io/), [Meshtastic 1.2 RFC](https://meshtastic.discourse.group/t/1-2-0-might-be-a-protocol-breaking-change-rfc-on-this-idea/2542)

**Bestätigung:**

1. **Bench:** Paketfehlerrate von SF10 gegen SF11 auf denselben schwachen Strecken mit 2 dBm, nur eigene Knoten, Gruppe 9999. Der Bench zeigt, welche der beiden Grenzen näher an der Wirklichkeit liegt.
2. **Feld im Übergang:** Empfangsquote der MC5-Frames je Strecke (Abschnitt 6). Erwartet ist MC5-Empfang auf 76 bis 88 % der Strecken, die MC4 tragen.
3. **Wenn das Feld deutlich darunter liegt:** nicht umschalten. Solange MC4 noch trägt, bleibt der Wechsel auf Option C oder mehr Relays an den schwachen Strecken. Die Schwelle legen die Maintainer fest.

**Empfehlung mit Grund:** A. SF10 halbiert die Sendezeit je Frame und hält den Übergang unter 1,4. Die verlorenen Strecken tragen 4 bis 13 % der Empfänge an Relays. B verliert zwei- bis dreimal so viele Sender für den Schritt von 1,27 auf 1,13. C wäre besser, wenn der Bench die Datenblattgrenze bestätigt und das Netz 10,9 % der Sender nicht hergeben will.

**Vergleich mit Meshtastic und MeshCore (03.12.2026):** MeshCore empfiehlt in den USA SF7 mit 62,5 kHz, also schmalbandig. MC5 geht auf SF10 mit 250 kHz und CR 4/5: fast dieselbe Datenrate, aber breitbandig.

| Profil                 | SF  | Bandbreite | CR  | Bitrate brutto | Rauschboden | Empfindlichkeit |
| ---------------------- | --- | ---------- | --- | -------------: | ----------: | --------------: |
| Meshtastic LongFast    | 11  | 250 kHz    | 4/5 |    1,07 kbit/s |    −120 dBm |      −137,5 dBm |
| MeshCore US-Empfehlung | 7   | 62,5 kHz   | 4/6 |    2,28 kbit/s |    −126 dBm |      −133,5 dBm |
| MC4 EU8 heute          | 11  | 250 kHz    | 4/6 |    0,90 kbit/s |    −120 dBm |      −137,5 dBm |
| MC5-Profil EU8         | 10  | 250 kHz    | 4/5 |    1,95 kbit/s |    −120 dBm |        −135 dBm |

- **Rechnung:** Bitrate = SF × Bandbreite / 2^SF × CR. Rauschboden = −174 dBm + 10 log(Bandbreite), ohne Rauschzahl des Empfängers. Empfindlichkeit = Rauschboden plus Grenz-SNR. Eigene Rechnung, gleiche Konvention wie eine verbreitete Vergleichstabelle; deren MeshCore-Bitrate 2,28 kbit/s passt zu CR 4/6, mit CR 4/5 wären es 2,73 kbit/s.
- **Datenrate:** MC5 erreicht 86 % der MeshCore-Bitrate, mehr als das Doppelte von MC4.
- **Empfindlichkeit:** MC5 liegt 1,5 dB besser als die MeshCore-Einstellung und 2,5 dB unter MC4.
- **Breitbandig (Annahme, DK5EN):** Schmalbandige LoRa-Sensoren, die im selben Band senden, stören ein 250-kHz-Signal mit SF10 weniger als ein 62,5-kHz-Signal. Ein Sensor belegt nur einen Teil der Bandbreite, und LoRa mit anderem SF und anderer Bandbreite ist nahezu orthogonal. Dazu verträgt die breite Bandbreite mehr Frequenzablage einfacher Quarze. Nicht gemessen, gehört zum Bench-Test für SF10 (Abschnitt 8).

**Grenzen:**

- **Gerechnet, nicht gemessen:** Die Bilanz nutzt SNR-Werte, die die Knoten selbst melden, ganzzahlig und nahe der Grenze ungenau. Kein Frame lief mit SF10.
- **Nur die erste Kopie:** Gesehen werden Strecken, über die ein HEY weiterlief. Eine zweite, stärkere Strecke zum selben Relay fehlt, wenn die schwächere schneller war. Die Verluste sind dadurch eher zu hoch.
- **Nur Relays als Empfänger:** Wie gut ein Knoten ohne Relay-Funktion hört, steht nicht in der Bilanz. Das betrifft den Empfang beim Nutzer (Abschnitt 8).
- **Keine harte Kante:** Eine Strecke mit dem Median an der Grenze verliert etwa die Hälfte ihrer Frames, sie ist nicht einfach an oder aus.
- **Ausschnitt:** Die Bilanz deckt 531 Knoten des Mitschnitts, im Feld melden 1.887. Sie gilt für EU8, nicht für die Länder mit 125 kHz.
- **CR 4/5 fehlt:** Die Bilanz rechnet nur den Spreizfaktor. Kostet CR 4/5 gegenüber 4/6 Empfindlichkeit, kommt das dazu. Nicht gemessen.
- **Empfangs-SNR des Mitschnitts taugt nicht als Quelle:** Nur 16.720 gehörte Frames aus 2 von 70 Strömen tragen ein SNR samt Absender.
- **Mehr Relay-Kopien nach der Umschaltung:** Die schwachen Strecken brauchen dann einen Hop mehr. Wie viel das von den 27 % zurückholt, ist nicht gerechnet.
- **Datenblattrechnung:** Die Empfindlichkeit je Spreizfaktor ist nicht auf dem Bench gemessen.
- **Zweiter Schnitt:** Der Wechsel des Spreizfaktors nach der Umschaltung kostet einen zweiten Schnitt für alle Knoten.

### 7.12 Gezielte Weiterleitung: Kopfbit und Relay-Regel jetzt festlegen (unumkehrbar im Format)

**Empfehlung (DK5EN): das Bit „gezielt“ in den MC5-Kopf aufnehmen, die Relay-Regel in jede MC5-Firmware legen und HN als MC5-Frame festlegen, gesendet von allen Knoten, auch von Relays und Gateways. Die Absender-Seite wird erst nach der Umschaltung eingeschaltet, zuerst für persönliche Nachrichten, dann für die Dateiübertragung.**

> **Entscheidung nötig:** A, B oder C.

**Worum es geht:** MeshCom flutet heute jede Nachricht über alle Relays. Bei der gezielten Weiterleitung, dem Source Routing, schreibt der Absender den Weg in das Frame, und nur die genannten Relays senden. Wegsuche, Wegkopf und Fehlerfälle stehen in 4.9.

- **Heute:** Persönliche Nachrichten und ihre Quittungen sind 0,80 % der gehörten Ereignisse. Der Gewinn für sie allein ist klein (Anhang F).
- **Morgen:** Dateiübertragung und Sprachclips gehen von Station zu Station. Ein Clip von 9 KB sind bei 200 Byte je Block etwa 45 Blöcke, geflutet wiederholt jeder Relay in Reichweite jeden davon. Die Blockgröße ist eine Annahme, das Transferformat ist offen (4.7).
- **Warum es eine Formatfrage ist:** Ein Relay muss ein gezieltes Frame am Kopf erkennen. Kennt die MC5-Firmware das Bit nicht, flutet oder verwirft sie das Frame.
- **Was im Übergang passiert:** nichts. Die MC4-Kopie flutet ohnehin, die Absender-Seite bleibt aus (4.9).
- **HN gehört dazu:** Wege aus der Nachbartabelle brauchen Belege in Senderichtung, und die liefert nur HN. Bis 2026-12-16 sendeten Relays und Gateways kein HN (`nbrReportTick()`); seit 2026-12-17 sendet die MC4-Fork-Firmware es von jedem Knoten (HN-RELAY-01). Art des HEY und Senderegel stehen in 4.10.

| Option                                                | Folge                                                                      | Kosten                                                                                                      | Risiko und Verlust                                                                                                             |
| ----------------------------------------------------- | -------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| **A Bit, Relay-Regel und HN in MC5, Absender später** | Jeder MC5-Relay gibt gezielte Frames weiter und meldet per HN, wen er hört | 1 Bit je Frame plus 1 Bit Rest-Hop, 1 Bit je HEY, ein HN je Knoten und 15 min, Relay-Regel und Tests in MC5 | Die Regel wird festgeschrieben, bevor sie im Feld lief. Ein Fehler darin kostet ein MC5.1                                      |
| B Nur das Bit reservieren                             | Das Format bleibt offen, das Verhalten kommt mit MC5.1                     | 1 Bit je Frame                                                                                              | Jeder Relay braucht ein weiteres Update. Bis dahin verwirft er Frames mit gesetztem Bit, die Dateiübertragung startet geflutet |
| C Nichts vorsehen                                     | MC5 flutet alles                                                           | keine                                                                                                       | Gezielte Weiterleitung braucht später neue Frame-Typen. Dateiübertragung und Sprachclips fluten jeden Block                    |

**Empfehlung mit Grund:** A. Die Relay-Regel ist klein und ohne Zustand: ein Vergleich des eigenen Hashes mit einer Stelle im Pfad. Liegt sie von Anfang an in jedem Knoten, kann die Absender-Seite später wachsen, ohne dass ein Relay ein Update braucht. Dasselbe gilt für HN: Senden Relays es von Anfang an, kann die Tabelle als Wegquelle später kommen (4.10). B wäre besser, wenn die Regel bis zur Spezifikation nicht auf dem Bench gelaufen ist.

**Grenzen:**

- Der Entwurf in 4.9 ist gebaut und mit Host-Tests geprüft, auf der Strecke noch nicht gemessen ([Wege](../campaign-mc5-routing-20261218.md)). Die Ersparnis je Nachricht ist nicht gerechnet.
- Der Fall „Relay ausgefallen“ hängt an Lebenszeichen, die mit längeren HEY-Intervallen träger werden (Entscheidung 7).
- Die HEY-Kappung nimmt das Netzbild über mehr als 2 Hops weg (Entscheidung 6). Die Wegsuche über die erste Nachricht braucht es nicht, eine spätere Wegberechnung aus der Nachbartabelle schon.
- Mit dem Bit wächst der Kopf von im Mittel 86 auf 87 Bit. Die Messwerte des Prototyps enthalten es nicht.

**Kurzantwort genügt, zum Beispiel: "1 A, 2 A, 3 A, 4 A, 5 B, 6 B, 7 A, 8 A, 9 A, 10 A, 11 A, 12 A".**

## 8. Offene Punkte

| Punkt                                                     | Warum es zählt                                                                                                                                                                                                                                                                                                                                                                                                                                                              | Klärungsweg                                                                                                                                                                                                                                                                                                                                |
| --------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| MC4-Empfang eines MC5-Frames auf der ältesten Feldversion | Gelesen ist der Code von fork-dev, v4.40a und v4.35p. Ring-Freigabe, Statistik und Anzeige sind nicht auf der Luft geprüft. Nur die genannten älteren Tags sind gelesen                                                                                                                                                                                                                                                                                                     | Images v4.40a, v4.35p und fork-dev, MC5-Frames an Gruppe 9999 mit 2 dBm, nur eigene Knoten, offene Sendung auf dem Empfänger                                                                                                                                                                                                               |
| Bytes 1 bis 4 des MC5-Kopfs gegen MC4-IDs                 | Ein Treffer mit der ID einer offenen MC4-Sendung stoppt deren Wiederholung auf v4.40a und älter. Bytes 1 bis 4 tragen ID-, Flag- und Ursprungsbits                                                                                                                                                                                                                                                                                                                          | Host-Test: Bytes 1 bis 4 aller MC5-Frames des Mitschnitts gegen alle MC4-IDs. Auch die breite Form und die MC5-Kopie derselben Nachricht prüfen. Treffer ausschließen, wo das Layout es erlaubt, sonst Rate messen                                                                                                                         |
| Server- und Web-Verhalten bei stillen Knoten              | Es bestimmt den längsten POS-Heartbeat und das HEY-Maximum                                                                                                                                                                                                                                                                                                                                                                                                                  | Betreiber des Servers fragen. Liegt außerhalb dieses Repositorys                                                                                                                                                                                                                                                                           |
| Rückwirkung der HEY-Kappung auf den Trickle               | Ohne Simulation liegt der echte Gewinn bei 2 Relays zwischen 9,0 % und 22,4 %. Bei Knoten mit beiden Formaten hängt er an der Zählregel                                                                                                                                                                                                                                                                                                                                     | Trickle-Korrektur bauen und im Netz oder in einer Simulation messen                                                                                                                                                                                                                                                                        |
| CR 4/5 und Fähigkeits-Flag                                | CR 4/5 im MC5-Profil spart gegenüber 4/6 etwa 13 % der MC5-Sendezeit. Das Fähigkeits-Flag wiegt im schnellen Profil weniger (3.3)                                                                                                                                                                                                                                                                                                                                           | Bench: Paketfehlerrate bei CR 4/5 auf schwachen Strecken                                                                                                                                                                                                                                                                                   |
| SF10 auf dem Bench bestätigen                             | Die Streckenbilanz ist gerechnet. Offen ist, ob die Datengrenze mit 11,6 % oder die Datenblattgrenze mit 24,1 % verlorenen Strecken gilt (7.11)                                                                                                                                                                                                                                                                                                                             | Paketfehlerrate von SF10 gegen SF11 auf schwachen Strecken mit 2 dBm, danach Empfangsquote im Übergang                                                                                                                                                                                                                                     |
| Empfang bei Knoten ohne Relay-Funktion                    | Die Streckenbilanz kennt nur Relays als Empfänger. Ob ein Nutzerknoten MC5 mit SF10 noch hört, steht nicht darin (7.11)                                                                                                                                                                                                                                                                                                                                                     | Nachbarberichte der Endknoten auswerten, sie tragen Rufzeichen und SNR und stehen im Mitschnitt. Empfangs-SNR in allen Mitschnitten einschalten                                                                                                                                                                                            |
| Mehr Relay-Kopien nach der Umschaltung                    | Kürzere Strecken brauchen mehr Hops. Das holt einen Teil der 27 % zurück, wie viel, ist nicht gerechnet (7.11)                                                                                                                                                                                                                                                                                                                                                              | Flutung auf dem Streckengraphen mit der SF10-Grenze nachrechnen, Kopien je Nachricht zählen                                                                                                                                                                                                                                                |
| Länderprofile im Feld                                     | Der Mitschnitt stammt nur aus EU8. Wie viele Knoten UK, ON, LA, 868, 915 oder MAN nutzen, ist unbekannt, die Regel aus 4.1 ist dort nicht gemessen                                                                                                                                                                                                                                                                                                                          | Länderverteilung beim Kartenserver erfragen oder im HEY melden lassen, Betreiber in UK und ON fragen                                                                                                                                                                                                                                       |
| Regeln für 868 und 915 MHz                                | Sendezeitgrenze im 868-MHz-Teilband und die Regeln im 915-MHz-Band sind im Konzept nicht geprüft (4.1)                                                                                                                                                                                                                                                                                                                                                                      | Regeln je Land nachlesen, Übergangslast je Knoten gegen die Grenze rechnen                                                                                                                                                                                                                                                                 |
| Manuelles Profil                                          | Bei SF12 liegen lange MC5-Frames über der Sperrzeit, bei SF7 gibt es keine schnellere Stufe (4.1)                                                                                                                                                                                                                                                                                                                                                                           | Untergrenze und Höchstlänge im manuellen Modus festlegen                                                                                                                                                                                                                                                                                   |
| MC4-Empfang mit und ohne MC5-Kopie                        | Die Kopie darf den MC4-Verkehr nicht messbar stören                                                                                                                                                                                                                                                                                                                                                                                                                         | Bench-Messung und 24-Stunden-Lauf, geplant 26.12.2026                                                                                                                                                                                                                                                                                      |
| Sperrzeit auf upstream `dev`                              | Ein Knoten mit lange wartendem Frame hält dort nur 0,5 bis 1,5 s, nach 60 s nur 100 ms. Das längste MC5-Frame dauert 1.127 ms (4.1)                                                                                                                                                                                                                                                                                                                                         | Regel in der offiziellen Firmware festlegen, bevor das nächste Release erscheint. 100-ms-Stufe anheben oder ihre Häufigkeit im Feld messen                                                                                                                                                                                                 |
| Wartezeiten nach der Umschaltung                          | Sie bestimmen die Laufzeit einer Nachricht, nicht der Spreizfaktor. Kürzere Pausen können mehr Kollisionen bringen (4.8)                                                                                                                                                                                                                                                                                                                                                    | Wartezeiten an die Symboldauer koppeln, Kollisionsrate simulieren oder auf dem Bench messen                                                                                                                                                                                                                                                |
| MC5-fähigen Absender am MC4-Frame erkennen                | Der Empfänger öffnet das MC5-Fenster nur dann, sonst nach jedem MC4-Frame                                                                                                                                                                                                                                                                                                                                                                                                   | Prüfen, ob die Firmware-Kennung im MC4-Trailer den Absender oder den letzten Relay beschreibt, sonst Regel festlegen                                                                                                                                                                                                                       |
| Schwellen für die Umschaltung                             | Anteil MC5-fähiger Knoten und Empfangsquote sind als Kriterium empfohlen, ohne Zahl. Relays und Gateways sollen nach weitergeleitetem Verkehr zählen (Abschnitt 6)                                                                                                                                                                                                                                                                                                          | Mit den Maintainern festlegen, Quote und Verbreitung im Übergang monatlich beobachten                                                                                                                                                                                                                                                      |
| Sicherheit durch Signatur oder HMAC                       | Liegt außerhalb dieser Untersuchung. Das Format muss Platz lassen. Notfunk verlangt einen prüfbaren Absender, eine Signatur ist 64 Byte roh (4.7)                                                                                                                                                                                                                                                                                                                           | Reservierte Typen und Flags in der Spezifikation festhalten, Signaturfeld für Text und Transfer vorsehen                                                                                                                                                                                                                                   |
| Zwei-Geschwindigkeits-Modem und MC5                       | MC5 nutzt bereits ein schnelleres Profil. Offen ist eine weitere Geschwindigkeit für Dateien und Sprache. Erfahrungen von OE1KFR liegen nur mündlich vor (4.8)                                                                                                                                                                                                                                                                                                              | Ergebnisse von OE1KFR einholen, Kennung im ersten Byte und Rolle eines dritten Profils festlegen                                                                                                                                                                                                                                           |
| Wirkung des Sync-Wort-Fixes im Feld                       | Weniger CRC-Fehler und weniger nicht dekodierte Frames sind erwartet, nicht gemessen (4.8)                                                                                                                                                                                                                                                                                                                                                                                  | Mitschnitt vor und nach dem nächsten offiziellen Release vergleichen, CRC-Fehler und nicht dekodierte Frames je Board zählen                                                                                                                                                                                                               |
| Backbone-Netz                                             | Mehr Modems, eigene Hardware und eine eigene Frequenz sind offen. Frühes Stadium (4.8)                                                                                                                                                                                                                                                                                                                                                                                      | Ziel und Topologie beschreiben, dann Typen und Weitergaberegel in der Spezifikation reservieren                                                                                                                                                                                                                                            |
| Gezielte Weiterleitung: Ersparnis je Nachricht            | Geflutet gegen gezielt ist nicht gerechnet, der Mitschnitt hört nur einen Teil der Kopien (4.9)                                                                                                                                                                                                                                                                                                                                                                             | Flutung und Weg auf dem Streckengraphen aus Anhang F nachrechnen, danach Bench mit drei Knoten in Reihe                                                                                                                                                                                                                                    |
| Gezielte Weiterleitung: Ziel hinter einem Gateway         | Der Server wählt das Gateway je Station nach der letzten hochgeladenen Kopie, bei HEY auch nach Relay-Kopien. Ein fernes Gateway macht den gezielten Weg wertlos (4.9)                                                                                                                                                                                                                                                                                                      | Mit dem Server-Betreiber: Gateway mit den wenigsten Hops in einem Zeitfenster wählen. Gateway-Quittung mit Weg in der Spezifikation festlegen                                                                                                                                                                                              |
| Lokale Tabelle: Nutzen und Schwellen                      | Wie viele persönliche Nachrichten an Ziele bis 3 Hops gehen, und welche SNR-Reserve einen Tabellenweg trägt, ist nicht ausgewertet (4.10)                                                                                                                                                                                                                                                                                                                                   | Mitschnitt: Absender und Ziel gegen die Hop-Zahl auswerten. Bench: Tabellenweg mit drei Knoten in Reihe gegen Flutung                                                                                                                                                                                                                      |
| Briefkasten am Server                                     | Persönliche Nachrichten an Stationen, die 135 min still waren oder deren Gateway nicht verbunden ist, gehen heute verloren. Briefkasten für 7 Tage ist ein Vorschlag (4.9)                                                                                                                                                                                                                                                                                                  | Mit dem Server-Betreiber: Ort, Grenzen, Zeitmarke im Text. Regressionstest: still gewesene Station bekommt die Nachricht beim nächsten Hören                                                                                                                                                                                               |
| Gezielte Weiterleitung: eingesparte Flutungen             | Ziel ist, fast alle Flutungen persönlicher Nachrichten zu beenden. Der Anteil ist nicht gerechnet (4.9)                                                                                                                                                                                                                                                                                                                                                                     | Auf dem Mitschnitt zählen, wie viele persönliche Nachrichten an Partner gingen, mit denen in den Stunden davor schon ein quittierter Austausch lief                                                                                                                                                                                        |
| Breitbandiges Profil gegen Störer                         | Dass SF10 mit 250 kHz weniger unter schmalbandigen LoRa-Sensoren leidet als SF7 mit 62,5 kHz, ist eine Annahme (7.11)                                                                                                                                                                                                                                                                                                                                                       | Bench: Paketfehlerrate beider Profile mit einem schmalbandigen LoRa-Sender im Kanal, 2 dBm                                                                                                                                                                                                                                                 |
| Lastbericht der Knoten                                    | Feldbreiten, Zeitraum und die Änderung an Server und Karte sind offen (4.11)                                                                                                                                                                                                                                                                                                                                                                                                | Bitlayout in der Spezifikation, Feld im UDP- und INTERLINK-Format mit dem Server-Betreiber und der Karte abstimmen                                                                                                                                                                                                                         |
| Gezielte Weiterleitung: Salz und Kollisionsmeldung        | Breite des Salzwerts, Ort im HEY und Form der Kollisionsmeldung sind nur entworfen (4.9)                                                                                                                                                                                                                                                                                                                                                                                    | Host-Test: Kollisionen im 2-Hop-Umkreis auf dem Streckengraphen aus Anhang F zählen, mit und ohne Salz. Bitlayout in der Spezifikation festlegen                                                                                                                                                                                           |
| Gezielte Weiterleitung: Erkennung eines toten Relays      | Lebenszeichen erkennen einen Ausfall erst nach vielen Minuten. Das Echo taugt nicht, 37 bis 43 % (4.9)                                                                                                                                                                                                                                                                                                                                                                      | Schwelle aus der Nachbartabelle festlegen, auf dem Bench messen, wie oft die Rettung durch den Relay greift                                                                                                                                                                                                                                |
| Gruppennummer: 20 statt 17 Bit                            | **Entscheidung DK5EN, 29.12.2026: 20 Bit.** 17 Bit enden bei 131071. Gewünscht sind sechsstellige Gruppen wie 204911 und 204907, OE1KBC hat sie am 22.12.2026 für 5.0 vorgemerkt ([Issue 1446](https://github.com/icssw-org/MeshCom-Firmware/issues/1446)). 18 Bit enden bei 262143, erst 20 Bit fassen alle Nummern bis 999999. Kosten: 3 Bit je Gruppenziel und je Eintrag der Gruppenliste im POS, dort höchstens 18 Bit. Prototyp und Messwerte rechnen noch mit 17 Bit | Noch nicht umgesetzt. Vor der Freigabe des Formats [Formatblatt](13-mc5-frame-format.md), Codec, Eingabeprüfung (`src/mc5_app.cpp`), Umsetzung aus MC4, Python-Gegenstück und Testvektoren ändern und die Formatversion erhöhen, sonst lesen Knoten mit Version 4 die Frames falsch. Höchste Nummer mit OE1KBC festlegen, Vorschlag 999999 |

## 9. Grenzen der Untersuchung

**Kann einen funktionierenden Knoten oder das Netz kosten:**

- Ein MC5-Frame, dessen Bytes 1 bis 4 der ID einer offenen MC4-Sendung gleichen, stoppt deren Wiederholung auf allen offiziellen Ständen bis v4.40a. Im eigenen Profil nur noch, wenn ein MC4-Knoten das Frame doch empfängt. Nicht auf dem Bench geprüft.
- Das MC5-Netz reicht weniger weit als das MC4-Netz. Gerechnet verlieren mit SF10 4,0 bis 10,9 % der Sender jeden Relay und 3,0 bis 7,0 % der Knoten jede Strecke (7.11).
- Fehlt am Stichtag ein wichtiger Relay oder ein Gateway, zerfällt das MC5-Netz an dieser Stelle. Das Umschaltkriterium hat noch keine Schwelle (Abschnitt 6).
- Auf upstream `dev` hält ein Knoten mit lange wartendem Frame kürzer still, als ein MC5-Frame dauert. Das trifft MC5-Frames auf vollen Kanälen (4.1).
- Knoten ohne Update hören nach der Umschaltung niemanden mehr. Das ist beabsichtigt.
- Die HEY-Kappung wirkt nur, wenn jeder Relay auf dem Pfad aktualisiert ist. Ein alter Relay hält das Verhalten von heute.
- Ohne die Trickle-Korrektur kann eine Kappung auf 3 Relays die Last erhöhen (11,6 % gespart, 24,1 % zugefügt, 06b §6).
- Der Server zeigt vermutlich dieselbe Nachricht doppelt, wenn zwei Gateways verschiedene Kopien melden. Annahme, Server nicht lesbar.

**Nicht auf dem Gerät und nicht auf dem Bench:**

- Der Codec läuft nur in Python. Flash, RAM und CPU sind nicht gemessen.
- Der MC4-Empfang von MC5 ist im Code von fork-dev, v4.40a und v4.35p gelesen, nicht auf der Luft geprüft. Tags älter als v4.35a und nicht genannte Zwischentags sind nicht gelesen. Die Stellen zwischen Empfang und `decodeAPRS` sind nicht einzeln geprüft.
- CR 4/5 ist eine Formelzahl. Die Paketfehlerrate auf schwachen Strecken ist nicht gemessen.
- Die Sendefolge MC4 dann MC5 ist nicht auf der Luft geprüft. Die Sperrzeit nach Empfang ist im Code von v4.40a, v4.35p, fork-dev und upstream `dev` gelesen. Umschaltzeit, Schutzlücke und Empfangsfenster sind geschätzt.
- Die Streckenbilanz ist aus gemeldeten SNR-Werten gerechnet. Kein Frame lief mit SF10, weder im Feld noch auf dem Bench.
- Die Sendezeiten im MC5-Profil sind für das mittlere Frame von 35 Byte gerechnet, nicht je Frame auf dem Mitschnitt.

**Modell statt Messung:**

- Die Frame-Hebel sind auf dem Mitschnitt gerechnet, nicht simuliert. Eine teilweise Einführung spart anteilig weniger. Die Lasten sind Untergrenzen.
- Die Werte ohne Textkompression sind eigene Abschätzung. 06 und 06b rechnen ab 0,5274.
- Die Lasten im MC5-Profil in 7.4 bis 7.10 sind eigene Abschätzung aus den gesparten Anteilen von 06a und 06b. Die Anteile sind auf EU8 gemessen und für SF10 übernommen.
- Die Streckenbilanz sieht nur Relays als Empfänger und nur Strecken, über die ein HEY weiterlief. Sie deckt 531 Knoten in EU8.
- Zusätzliche Relay-Kopien wegen kürzerer Strecken sind in keiner Last nach der Umschaltung enthalten.
- Die gezielte Weiterleitung in 4.9 ist ein Entwurf. Ihre Ersparnis ist nicht gerechnet, kein Fehlerfall ist simuliert oder auf dem Bench gelaufen.
- Gehörte Ereignisse zählen jede Sendung einmal je Mitschnittstrom. Die Gewichte stimmen auf wenige Punkte mit verschiedenen Sendungen und eigenen Sendungen der Mitschnittknoten überein (06b §6).
- Der Mitschnitt ist, was unsere Empfänger hörten, Sendungen ohne Hörer fehlen. Der größte Strom ist 20 % des Mitschnitts. Die Firmware-Versionen sind gemischt, welche Version ein Frame sendete, steht nicht darin.
- Die Ersparnis des Textmodells ist an Absendern getestet, die nicht im Training waren. Ein auf öffentlichem Text trainiertes Modell komprimiert vermutlich etwas weniger.

**Akzeptiertes Verhalten:**

- Das Ziel 40 % bleibt nach heutiger Messung verfehlt.
- Die Quittung wird über die volle 32-Bit-ID zugeordnet, wie in MC4. Die Gateway-Kennung ist nicht auf der Luft, wie heute.
- Die MC5-Kopie kostet im Übergang etwa 27 % zusätzliche Sendezeit und schafft keine zusätzliche Verbindung. Sie dient der Erprobung und der Messung (Abschnitt 6).
- Dateiübertragung und Sprachclips starten erst nach der Umschaltung (3.3, 4.7).
- Die Laufzeit einer Nachricht sinkt im Übergang nicht, die Wartezeiten bleiben (4.8).
- Das ACK vom Gateway trägt kein Rufzeichen im Klartext, wie heute (4.5).
- Gezielte Weiterleitung wirkt erst nach der Umschaltung. Gruppennachrichten, Rundrufe, POS und HEY fluten weiter (4.9).

## Technische Tiefe für Entwickler

<details>
<summary>Bitlayout, Hash, Beispielrechnung, Sendezeit-Formel, Herleitungen, Streckenbilanz</summary>

### A. Kopf und Typen im Prototyp

Der Prototyp ist `tools/lora_corpus/encoders/structure.py`. Er wurde in Stufen V0 bis V6 gemessen: V5 ist das Format ohne Textkompression, V6 fügt sie hinzu (05 §2). Die Breiten gelten für V6, Abweichungen der Empfehlung stehen daneben.

| Feld       | Bits        | Wert                                                                                                                                                               |
| ---------- | ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Version    | 3           | 1                                                                                                                                                                  |
| Typ        | 5           | 0 TXT, 1 POS, 2 HEY, 3 sonstiges `@`, 4 Text-ACK, 5 ACK, 6 ACK breit                                                                                               |
| ID breit   | 1           | 0: Zähler 10 Bit plus 2 Wiederholungsbits. 1: 32 Bit                                                                                                               |
| ID         | 12 oder 32  | Zähler 0 bis 999                                                                                                                                                   |
| Flags      | 4           | Server, Track, Mesh, App offline                                                                                                                                   |
| Hop        | 3           | 0 bis 7, größere Werte gehen als Durchreichung                                                                                                                     |
| Relay-Zahl | 4           | 0 bis 15                                                                                                                                                           |
| Ursprung   | 40          | Escape 1, Basis 37 mal 32, SSID 7 (127 für keine). Escape: 1 plus 5 Längenbit plus 8 je Zeichen. Nach der Anforderung in 4.3 ersetzt durch Klartext plus SSID-Byte |
| Relay-Hash | 16 je Relay | FNV-1a 32 Bit, mit XOR auf 16 Bit gefaltet                                                                                                                         |

- **Kopf:** 8 + 13 + 7 + 4 + 40 = 72 Bit, also 9 Byte, plus 2 Byte je Relay. Mit Klartext-Absender nach 4.3: 8 + 8n + 8 + 13 + 7 + 4 Bit, bei n = 6 also 88 Bit, im Mittel 86 Bit.
- **Erstes Byte:** Im Prototyp ist die Version 1, das Byte ist 0x20 plus Typnummer, also 0x20 bis 0x26. Dort kollidiert nur 0x21 für POS mit MC4. Mit mehr Typen kämen 0x3A bei Typ 26 und 0x3C bei Typ 28 dazu, mit Version 2 0x40 und 0x41.
- **Empfehlung:** Version 4, das Byte ist dann 0x80 plus Typnummer. Kein MC5-Byte liegt mehr im ASCII-Bereich, in dem alle MC4-Typbytes liegen (3.3).
- **Bytes 1 bis 4:** Im Prototyp gilt: Byte 0 ist genau Version und Typ, daher tragen sie die ganze ID: 13 Bit in der kurzen Form, in der breiten Form das Breitenbit und 31 Bit der vollen MC4-ID, beim breiten ACK 3 Hop-Bits und 29 ID-Bits (`tools/lora_corpus/encoders/structure.py`). Der systematische Fall ist die MC5-Kopie derselben Nachricht, deren MC4-Kopie in einem Relay mit v4.40a oder älter noch offen ist. Die Spezifikation muss Treffer ausschließen oder ihre Rate belegen (Abschnitt 3.3). Mit Klartext-Absender nach 4.3 stehen dort die ersten vier Zeichen des Rufzeichens, der systematische Fall entfällt.
- **Alternative:** Nicht druckbare Bytes unter 0x20 als Kennung, also Version 0 (04 §9.3 A). Beides ist eine Spezifikationsfrage.
- **Basis 37:** Alphabet NUL, 0 bis 9, A bis Z. Sechs Zeichen ergeben 37 hoch 6 = 2.565.726.409, das passt in 32 Bit.
- **Hash:** `h = fnv1a32(Rufzeichen)`, `h16 = (h >> 16) ^ (h & 0xFFFF)`.

### B. Körper je Typ

| Typ      | Feld                          | Bits                       | Inhalt                                                                                                      |
| -------- | ----------------------------- | -------------------------- | ----------------------------------------------------------------------------------------------------------- |
| TXT      | Zieltyp                       | 2                          | 0 Rundruf, 1 Gruppe plus 17 Bit (künftig 20, Abschnitt 8), 2 Rufzeichen plus 40 Bit, 3 ASCII plus 5 plus 8n |
| TXT      | `{NNN` abgeleitet             | 1, nur Zieltyp 2           | 1: Suffix gleich Zähler, entfällt                                                                           |
| TXT      | Textart, danach Text          | 1 nur mit Codec, dann Rest | 0 Chat, 1 Steuertext. Text als UTF-8, Länge aus dem PHY-Header                                              |
| Text-ACK | Zieltyp, ack oder rej, Nummer | 2 plus Ziel plus 1 plus 10 | Nummer 0 bis 999                                                                                            |
| POS      | Ziel                          | 1 plus optional 5 plus 8n  | 0 Rundruf                                                                                                   |
| POS      | Form                          | 1                          | 1 typisiert, 0 Rohtext                                                                                      |
| POS      | Breite, Länge                 | 22 und 23 im Prototyp      | Empfehlung 21 und 22                                                                                        |
| POS      | Symbol                        | 1 oder 17                  | 0: `/` und `#`, sonst 1 plus 8 plus 8                                                                       |
| POS      | Längen                        | 5 und 5                    | Kommentar, Name plus 1                                                                                      |
| POS      | Präsenz-Bitmap                | 17                         | ein Bit je Tail-Feld                                                                                        |
| POS      | Tail-Felder                   | je Bitmap                  | siehe Tabelle C                                                                                             |
| POS      | Kommentar, Name               | Bytes                      | UTF-8                                                                                                       |
| HEY      | H oder HG                     | 1                          | 1 für Gateway                                                                                               |
| HEY      | Gerätedaten                   | 24                         | HW 8, FW 8, Unterversion 8                                                                                  |
| HEY      | Form                          | 1                          | 1 typisiert                                                                                                 |
| HEY      | Nachbarzahl                   | 1 plus 7                   | optional                                                                                                    |
| HEY      | Berichtszahl                  | 4                          | 0 bis 15                                                                                                    |
| HEY      | Bericht                       | 1 plus 7 plus 8 plus 6     | Vorhanden-Bit und Zahl, RSSI 8, SNR plus 32 in 6. 22 Bit, ohne Zahl 15 Bit                                  |
| ACK      | Typbyte, Hop, ID              | 8, 3, 32                   | 43 Bit, 6 Byte                                                                                              |

- **HEY ohne Relay:** 72 + 1 + 24 + 1 + 1 + 7 + 4 = 110 Bit, 14 Byte. Gemessen 14,03 Byte (05a §5.5).
- **HEY je Relay:** 16 Bit Hash plus 22 Bit Bericht = 38 Bit, 4,75 Byte. Gemessen 4,72 Byte und 37,7 ms gegen 18,35 Byte und 163,7 ms bei MC4 (05a §5.5).
- **Textart:** Das Bit für Chat oder Steuertext gibt es nur im Prototyp mit Codec. Für MC5.1 braucht das Format ein reserviertes Bit (Entscheidung 5).

### C. Typisierte POS-Felder

- **Schlüssel und Breite in Bit:** B Batterie 7, A Höhe in Fuß 16, N Nachbarzahl 7, P Druck 14, H Feuchte 10, T und O Temperaturen je 12, F Druckhöhe 14, Q QNH 14, G Gas 16, C CO2 16, U Spannung 14, I Strom 12.
- **Versatz und Sonderfelder:** Temperaturen plus 400, Druckhöhe plus 500, Strom plus 2048, alle anderen 0. R Gruppenliste 3 Bit plus 17 Bit je Gruppe (künftig 20, Abschnitt 8), V Version 2 Bit, D MCP-Bits 8 Bit, Y nur Vorhanden-Bit.
- **Reihenfolge:** Die Ausgabereihenfolge des MC4-Encoders `BANPHTOFQGCRVUIDY`. Alle Werte sind exakte Dezimalraster der gedruckten MC4-Werte.

### D. Beispielrechnung Chat-Frame

Erfunden, mit eigenem Platzhalter-Rufzeichen DK5EN-12, Gruppe 9999 und 43 Byte Text, dem Median der Chat-Nutzlast (00 §2). Sendezeit mit der Formel aus 01 §6, SF11, BW 250 kHz, CR 4/6, Präambel 8.

| Fall               | MC4 Byte | MC4 ms | MC5 Byte | MC5 ms | MC5 zu MC4 |
| ------------------ | -------: | -----: | -------: | -----: | ---------: |
| Direkt, kein Relay |       72 |  854,0 |       55 |  657,4 |      0,770 |
| Ein Relay          |       81 |  903,2 |       57 |  706,6 |      0,782 |

- **Rechnung MC4:** 17 fest + 8 Ursprung + 4 Ziel + 43 Text = 72 Byte. Jeder Relay fügt `,CALL` mit 9 Byte hinzu.
- **Rechnung MC5:** 72 + 2 + 17 = 91 Bit, also 12 Byte, plus 43 Byte Text = 55 Byte. Jeder Relay fügt 16 Bit hinzu.
- **Aussage:** Bei Chat dominiert der Text. Der Mitschnitt-Mittelwert 0,71 ohne Codec stammt von längeren Texten, im Mittel 50 Byte, und im Mittel 2,2 Relays (05a §4, §5.3). Er ist ein gewichtetes Mittel, kein Wert je Frame.

### E. Sendezeit und Verhältniszahlen

- **Formel:** Tsym = 2 hoch SF durch BW = 8,192 ms. Npay = 8 + max(ceil((8 PL − 4 SF + 28 + 16) / (4 SF)) mal 6, 0), PL ist die Frame-Länge in Byte. Sendezeit = (8 + 4,25) mal Tsym + Npay mal Tsym.
- **Stufen:** Die Sendezeit steigt in Sprüngen von 6 Symbolen (49,2 ms) je 5,5 Byte. Im Mittel kostet ein Byte 8,85 ms (01 §6).
- **Boden:** Ein leeres Frame kostet 166 ms. 3, 4 und 5 Byte sind alle 215,0 ms, 6 Byte 264,2 ms.
- **Übergangslast:** Summe aus Sendezeit MC4 und MC5, geteilt durch die heutige Sendezeit von MC4. Ohne Einsparung 2,0. Ohne Textkompression 1 + 0,555 = 1,555, mit 1 + 0,5274 = 1,5274.
- **Zwei Messzahlen:** Das Verhältnis MC5 zu MC4 misst das Format, die Übergangslast misst die Frame-Zahl. Ein Hebel auf beiden Formaten ändert das Verhältnis kaum und zählt nur gegen die Übergangslast.
- **Break-even auf EU8:** Im Übergang kostet MC5 je Monat 0,555 der heutigen Last extra, danach spart es 0,445 je Monat. Für T Monate Übergang sind das 0,555 mal T durch 0,445, also 1,247 mal T Monate: 15,0 bei 12 und 22,4 bei 18. Mit Textkompression 1,116 mal T: 13,4 und 20,1.
- **Break-even im MC5-Profil mit SF10:** 0,269 extra, danach 0,731 gespart. Das sind 0,368 mal T Monate: 4,4 bei 12 und 6,6 bei 18. Eigene Rechnung ohne Frame-Hebel und ohne zusätzliche Relay-Kopien, gleiche Verkehrsmenge angenommen.

**Sendezeit im MC5-Profil (02.12.2026):**

- **Formel:** wie oben mit Tsym = 2 hoch SF durch 250 kHz und dem CR-Nenner statt 6. Präambel 8, expliziter Header, CRC an, ohne Low-Data-Rate-Optimierung.
- **Verhältnis:** Sendezeit eines 35-Byte-Frames im Profil durch die auf EU8 mal 0,555. Das ist eine Näherung über das mittlere Frame, nicht je Frame gerechnet.

| Profil       | Tsym    | 12 Byte | 35 Byte | 254 Byte | Faktor zu EU8 | MC5 zu MC4 |
| ------------ | ------- | ------: | ------: | -------: | ------------: | ---------: |
| SF11, CR 4/6 | 8,19 ms |  313 ms |  510 ms | 2.476 ms |         1,000 |      0,555 |
| SF11, CR 4/5 | 8,19 ms |  289 ms |  453 ms | 2.091 ms |         0,888 |      0,493 |
| SF10, CR 4/6 | 4,10 ms |  157 ms |  280 ms | 1.336 ms |         0,548 |      0,304 |
| SF10, CR 4/5 | 4,10 ms |  144 ms |  247 ms | 1.127 ms |         0,484 |      0,269 |
| SF9, CR 4/6  | 2,05 ms |   78 ms |  140 ms |   742 ms |         0,274 |      0,152 |
| SF9, CR 4/5  | 2,05 ms |   72 ms |  123 ms |   625 ms |         0,242 |      0,134 |

- **Prüfung:** Die Formel liefert für ein 80-Byte-Frame auf EU8 903 ms, der Mitschnitt im Mittel 906 ms (Kernfakten).

### F. Streckenbilanz aus den Signalberichten der HEY

Gerechnet am 02.12.2026 auf dem Mitschnitt vom 23.08.2026 bis 15.11.2026, nur EU8.

- **Werkzeug:** `tools/lora_corpus/linkbudget.py`, Aufruf `python3 -I tools/lora_corpus/linkbudget.py`. Ergebnis in `tools/lora_corpus/out/linkbudget.json`, nur Summen, keine Rufzeichen. Test in `tools/tests/test_lora_linkbudget.py`.
- **Quelle:** Jeder Relay hängt an ein HEY, das er weiterleitet, eine Gruppe aus Nachbarzahl, RSSI und SNR seines Empfangs (`src/aprs_functions.cpp`). Der Bericht an Stelle k gehört zum Hop von Pfadstelle k zu Pfadstelle k+1.
- **Menge:** 215.158 gehörte weitergeleitete HEY, daraus 231.456 verschiedene Empfänge. Derselbe Empfang auf mehreren Mitschnittströmen zählt einmal, nach HEY-ID, empfangendem Relay und Stelle im Pfad.
- **Strecken:** 3.053 gerichtete Paare aus Sender und empfangendem Relay, 1.874 davon mit mindestens 5 Empfängen. Sie verbinden 531 Knoten: 521 Sender und 326 empfangende Relays.
- **Gegenrichtung:** Von 1.584 Strecken zwischen zwei Relays ist bei 59,2 % auch die Gegenrichtung mit mindestens 5 Empfängen belegt. Liegt die eine Richtung an oder über −17,5 dB, tut es die andere in 93,5 % der Fälle. Der Unterschied beträgt im Median 4 dB, im 90. Perzentil 11 dB.
- **Persönliche Nachrichten:** 3.507 gehörte Kopien von 767 Nachrichten und 2.992 Kopien von 670 Text-Quittungen, zusammen 0,80 % der gehörten Ereignisse. Eine Nachricht wird im Mittel von 2,96 verschiedenen Sendern gehört, die tiefste Kopie trägt im Mittel 3,35 Relays.
- **Gateways:** 311 Absender senden das HEY eines Gateways, 141 davon leiten selbst weiter und stehen als Ziel im Graphen.

| Anteil der Empfänge |    1 % |    5 % |   25 % |  50 % | 75 % | 90 % |
| ------------------- | -----: | -----: | -----: | ----: | ---: | ---: |
| SNR höchstens       | −20 dB | −18 dB | −14 dB | −8 dB | 0 dB | 6 dB |

Der kleinste gemeldete Wert ist −23 dB, der größte 14 dB.

**Kennzahlen:**

- **Strecke verloren:** Der Median ihrer SNR-Werte liegt unter der Grenze.
- **Datengrenze:** das SNR, unter dem 1 % der heutigen Empfänge liegen, also −20 dB für SF11. Je Stufe 2,5 dB höher: −17,5 dB für SF10, −15 dB für SF9.
- **Datenblattgrenze:** −17,5 dB für SF11, −15 dB für SF10, −12,5 dB für SF9.
- **Sender ohne Relay:** Der Knoten hat keine ausgehende Strecke mehr.
- **Gateway-Erreichbarkeit:** Suche entlang der Strecken über höchstens 5 Sendungen zu einem Gateway, das selbst weiterleitet. Das entspricht dem Absender plus dem Hop-Budget von 4 Relays.

**Gegenprobe der Grenzen:**

- **Datenblattgrenze auf heute angewandt:** Die −17,5 dB für SF11 verwerfen 11,6 % der Strecken und 7,8 % der einzelnen Empfänge. Diese Strecken tragen heute. Die gemeldeten SNR-Werte liegen also etwa 2,5 dB tiefer, als das Datenblatt für SF11 erlaubt.
- **Folge:** Die Datenblattgrenze ist zu streng, die Datengrenze nimmt den schwächsten heutigen Empfang als Maß und ist eher zu mild. Die Wahrheit liegt dazwischen, der Bench entscheidet (7.11).

**Mit 3 dB Reserve für Schwund, eine Annahme:**

| Profil und Grenze        | Grenze   | Strecken verloren | Sender ohne Relay | Gateway erreichbar |
| ------------------------ | -------- | ----------------: | ----------------: | -----------------: |
| SF10, Datengrenze + 3 dB | −14,5 dB |            29,5 % |            13,6 % |             84,7 % |
| SF9, Datengrenze + 3 dB  | −12 dB   |            39,4 % |            20,9 % |             77,8 % |
| SF10, Datenblatt + 3 dB  | −12 dB   |            39,4 % |            20,9 % |             77,8 % |
| SF9, Datenblatt + 3 dB   | −9,5 dB  |            50,3 % |            28,4 % |             70,8 % |

**Nicht enthalten:**

- Empfang bei Knoten, die kein HEY weiterleiten.
- Strecken, über die im Mitschnitt kein HEY als Relay-Kopie lief.
- Die Wirkung von CR 4/5 gegenüber CR 4/6.
- Länder mit 125 kHz Bandbreite.
- Das Empfangs-SNR des Mitschnitts selbst: Nur 16.720 gehörte Frames aus 2 Strömen tragen SNR und Absender, die übrigen SNR-Werte gehören zu ACK-Frames ohne Absender.

</details>

---

Fork-Dokument, nicht die offizielle MeshCom-Firmware. Zurück zur [Übersicht](README.md).
