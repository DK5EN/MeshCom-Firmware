# Relay-Vorschläge von HB9CU: was schon drin ist und was wir jetzt ändern

**Die stufenweise Weiterleitungsbremse aus der Studie (M0 bis M2) läuft seit `v4.40a.10.28` auf jedem Knoten der Fork-Firmware und ist im offiziellen `dev`. Dort ist nichts mehr zu tun. Aus den neuen Vorschlägen übernehmen wir zwei Lücken und gehen mit drei Änderungen einen Schritt in Richtung MeshCom 5.**

- **Stand:** 17.12.2026, umgesetzt auf `fork-dev` in den Commits `f8ba2d90` und `927d9143`, Bench-Fixes in `8fe8a194` und im Commit mit diesem Stand des Dokuments
- **Eingang:** Studie "Relay-Prioritäten & Flooding", [Version 1.9 vom 15.12.2026](https://meshcom.hb9vqq.ch/relay-prioritaeten.html) auf meshcom.hb9vqq.ch, im MeshCom-Chat vorgestellt von HB9CU-4 (14. bis 16.12.2026)
- **Status der Änderungen:** gebaut, Host-Tests grün, auf dem Bench am 17.12.2026 gemessen (Abschnitt 5), noch nicht im Feld und noch nicht upstream

> [!NOTE]
> **Danke für die Messungen.** Die Zahlen zu einseitigen Funkstrecken und die Beobachtung zu Gruppe 9 haben zwei echte Lücken in unserer Weiterleitung gezeigt.

## Kernfakten

- **M0 bis M2 sind gebaut:** Zählen, Verzicht nach gehörter Wiederholung und Nachbarmatrix laufen im Feld (`--nbrrelay`). Abschnitt 1.
- **MPR bringt dem Netz keinen Mehrwert:** Auf den gemessenen Funkstrecken erreicht eine MPR-Auswahl 6 bis 11 % der Stationen nicht mehr, die das Fluten erreicht. Abschnitt 2.
- **Gruppe 9 wird repariert:** Ein Gateway in der Nachbarschaft gilt für Gruppe 9 nicht mehr als versorgt. Abschnitt 3.1.
- **Jeder Knoten sendet künftig den Nachbarschaftsbericht HN:** auch Relais und Gateways. Das liefert die gemessene Rückrichtung, die Vorschlag 1 fordert. Abschnitt 3.2.
- **Der HEY kommt nur noch alle 30 statt 15 Minuten:** Das fängt die Zusatzlast aus HN etwa auf. Unter dem Strich bleibt die Sendezeit ungefähr gleich. Abschnitt 3.3.
- **Ein Gateway ohne Server meldet sich selbst ab:** Das ist Vorschlag 3, wir übernehmen ihn. Abschnitt 3.4.
- **Vorschlag 2 übernehmen wir nicht.** Abschnitt 4.
- **Auf dem Bench gemessen:** Gruppe 9, HN von Relais und Gateways, Widerspruch aus abgeschnittenen Berichten, HEY-Intervall, Haltezeit und gemischte Flotte verhalten sich auf ESP32 und nRF52 wie beschrieben. Der Bench fand zwei Fehler, beide sind behoben. Abschnitt 5.

## 1. Was schon drin ist: M0 bis M2

Die Studie schlug im September drei Stufen vor. Alle drei sind gebaut, laufen auf jedem Release-Knoten und sind über PR #1238 im offiziellen `dev`.

| Studie                                                                  | In der Firmware                                                                                                                                                             | Stand                                         |
| ----------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------- |
| **M0:** nur zählen, wie oft eine Weiterleitung entfallen könnte         | `--nbrrelay count`: je wartender Weiterleitung, welche Nachbarn den Frame noch brauchen und welche nur von diesem Knoten abhängen; Zähler in `--info` und auf der Webseite  | gebaut                                        |
| **M1:** eigene Weiterleitung streichen, wenn ein Nachbar sie wiederholt | `--nbrrelay on`: Verzicht nur, wenn die gehörten Wiederholungen jeden Nachbarn abdecken, der den Frame braucht. Hängt ein Nachbar nur an diesem Knoten, wird nie verzichtet | seit `v4.40a.10.28` in Release-Builds fest an |
| **M2:** parallele Weiterleitungen über eine gelernte Nachbartabelle     | Nachbarmatrix "wer hat wen gehört", passiv aus Pfaden und HEY gelernt, Kanten gezählt und gealtert; die Prüfung aus M1 rechnet darauf                                       | gebaut                                        |

- **Strenger als M1:** Das Veto gilt für jeden Nachbarn, den sonst niemand erreicht, nicht nur für Nachbarn mit einer einzigen Verbindung.
- **Ohne Wissen wird weitergeleitet:** Fehlt der Matrix eine Aussage, sendet der Knoten.
- **Gemischte Flotte:** Ein Knoten braucht keinen Partner mit derselben Firmware. Er verzichtet auch gegen Wiederholungen alter Firmware.
- **Die Reihenfolge nach Netzwichtigkeit Σ(1/NC) ist ersetzt:** An ihre Stelle trat eine Entscheidung je Frame. Ein Sendeplatz von einigen hundert Millisekunden ändert nichts, solange jeder gehörte Frame die Wartezeit neu startet. Gemessen: Der bestverbundene Nachbar unseres Gateways wiederholte im Median 109 s nach der ersten Kopie.
- Hintergrund: [Prüfung der Studie vom 11.12.2026](relay-strategy-review-hb9vqq-20261211.md), [erste Prüfung vom September](archive/Relay-Prioritaeten-Verdict.html)

## 2. Warum MPR dem Netz nichts bringt

**Auf dem Papier spart MPR rund drei Viertel der Weiterleitungen. Auf den gemessenen, gerichteten Funkstrecken verliert es aber Stationen, die das Fluten heute erreicht.** MPR heißt Multipoint Relay: Jeder Knoten wählt im Voraus die kleinste Gruppe von Nachbarn, die alle Knoten zwei Hops weiter erreicht, und nur diese leiten weiter.

- **Unsere Nachrechnung für Florenz:** Kartendaten von meshmap.oevsv.at, HEY-Pfade der letzten 7 Tage bis 11.12.2026, 187 Stationen, 1.240 Strecken.
  - Nur 629 der 1.240 Strecken (51 %) sind in beiden Richtungen belegt.
  - Mit allen Strecken als beidseitig angenommen erreicht MPR alle 187 Stationen, bei 38 statt 186 Weiterleitungen je Nachricht.
  - Mit der beobachteten Richtung erreicht MPR nur noch 89 bis 94 % der Stationen, die das Fluten erreicht.
- **Die eigenen Messungen der Studie bestätigen das:** 36 % der prüfbaren Streckenpaare sind einseitig (11. bis 14.12.2026), 22 von 99 Knoten haben keine einzige beidseitige Strecke.
- **Der Grund:** MPR entscheidet im Voraus über Strecken, die niemand in Senderichtung gesehen hat. Unsere Firmware verzichtet nur auf eine Wiederholung, die sie tatsächlich gehört hat, und sendet, wenn das Wissen fehlt.
- **Dazu kommt der Preis:** MPR braucht Nachbarlisten auf der Luft, die weitergereicht werden. Das kostet auf SF11 etwa 0,95 bis 1,8 s je Knoten und Periode. Im Florenz-Cluster der Studie lohnt sich das erst ab 1,8 Nachrichten je Periode.
- **Das feste Backbone bleibt eine Betriebsfrage:** Ein von Hand gepflegtes Backbone geht schon heute mit `--mesh off` auf den übrigen Knoten. Die Nachbarmatrix zeigt dem Betreiber, wo das sinnvoll ist.

## 3. Was wir jetzt ändern

### 3.1 Gruppe 9: Gateways gelten nicht mehr als versorgt (G9-01)

- **Fehler:** Ein Gateway in der Nachbarschaft zählt bei jeder Nachricht als versorgt, weil der Server ihm jeden Frame liefert. Gruppe 9 ist aber reiner Funkverkehr und kommt nie vom Server.
  - Ursache: `src/nbr_matrix.cpp:1778-1781` nimmt jedes Gateway aus der Liste der Nachbarn, die den Frame noch brauchen. Gruppe 9 hat in der Firmware keine Sonderbehandlung.
  - Folge: Ein Relais kann auf die Weiterleitung einer Gruppe-9-Nachricht verzichten, obwohl das Gateway sie nur über ihn bekommt.
  - Jetzt: Für Textnachrichten an Gruppe 9 bleibt ein Gateway in der Liste. Fest auf Gruppe 9, keine neue Einstellung.
- **Betrifft auch das offizielle `4.41a`.** Der Fix geht als PR nach upstream.

### 3.2 Jeder Knoten sendet HN (HN-RELAY-01)

- **Was HN ist:** Der Nachbarschaftsbericht meldet, wen ein Knoten direkt hört, mit SNR. Er geht nur einen Hop weit und wird nie weitergeleitet.
- **Heute melden nur Knoten ohne Weiterleitung und ohne Gateway.** Gerade die Relais, um die es in Vorschlag 1 geht, melden also nicht.
  - Ursache: `nbrReportTick()` in `src/loop_functions.cpp:6773` sendet nur bei `!bMESH && !bGATEWAY`.
  - Jetzt: Alle Knoten senden HN, auch Relais und Gateways.
- **Das ist unsere Antwort auf Vorschlag 1.** Die Firmware nimmt heute an, dass ein Knoten X uns hört, wenn wir ihn mit mindestens -16 dB hören. Ein HN von X, das uns nicht nennt, widerspricht dieser Annahme, und dann wird weitergeleitet. Mit HN von allen Knoten ist die Rückrichtung dort gemessen, wo sie zählt.
- **Auch abgeschnittene Berichte widersprechen jetzt.** Ein HN listet höchstens 8 Nachbarn. Hört uns X mindestens so gut wie den schwächsten Nachbarn, den es listet, und fehlen wir trotzdem, zählt das als Widerspruch.
- **Erster Schritt zu MeshCom 5:** Dort ist HN von allen Knoten die Grundlage für gezielte Weiterleitung im Nahbereich. Hintergrund: [MeshCom-5-Protokoll, Abschnitt 4.10](architecture/12-mc5-protokoll.md)

### 3.3 HEY nur noch alle 30 Minuten

- **Was ändert sich:** Das längste HEY-Intervall steigt von 15 auf 30 Minuten (`TRICKLE_IMAX_S`). Nach einer Änderung in der Nachbarschaft sendet ein Knoten weiter schnell, ab 30 s.
- **HN bleibt bei 15 Minuten:** Der Bericht wird vom HEY-Intervall entkoppelt. So bleibt ein Widerspruch aus HN 45 Minuten gültig, auch bei Knoten mit älterer Firmware.
- **Warum:** HEY sind laut den Messungen der Studie 53 % aller Weiterleitungen auf HB9CU-4 und HB9CU-5 (6. bis 15.12.2026). Jeder HEY wird geflutet, jeder HN nicht.
- **Was es spart (Schätzung vom 17.12.2026, nicht gemessen):** Je aktualisiertem Knoten und Tag kostet HN etwa 73 s Sendezeit. Die halbierten HEY sparen etwa 64 s, alle Wiederholungen durch Relais eingerechnet. Das ist ungefähr ausgeglichen, keine Entlastung.
  - In dichten Zellen mit 13 und mehr Nachbarn steigt die Belegung um bis zu 0,9 % Kanalzeit, wenn die ganze Flotte aktualisiert ist.
  - Grundlage: Firmware-Verteilung der Flotte am 17.12.2026, HEY-Verkehr vom 07.12.2026 (im Mittel 46,7 HEY je Station und Tag, 4,1 Aussendungen je HEY), Sendezeit für SF11, 250 kHz, CR 4/6.
  - Alte Firmware sendet ihren HEY weiter wie bisher. Heute würden nur Knoten mit `4.41a` die Änderung bekommen, etwa ein Drittel der Flotte.
- **Warum trotzdem:** HN von allen Knoten liefert die gemessene Rückrichtung und ist die Grundlage für MeshCom 5. Der längere HEY hält die Zusatzlast im Rahmen.
- **Ein Gateway sendet trotzdem mindestens alle 30 Minuten ein "HG"** (Bench-Befund vom 17.12.2026, behoben).
  - Ursache: Ein Gateway unterdrückt seinen HEY nur dann nicht, wenn sein letzter HEY schon 30 Minuten alt ist. Nach einer Änderung in der Nachbarschaft kamen alle schnellen Prüfzeitpunkte zu früh, der nächste erst 30 Minuten später. DK5EN-90 schwieg so 58 Minuten.
  - Folge: Knoten mit älterer Firmware halten das Gateway-Kennzeichen nur 45 Minuten. DK5EN-14 verlor es für 13 Minuten. In dieser Zeit zählt ein solcher Knoten das Gateway als Nachbarn, der den Frame noch braucht, und leitet eher mehr weiter als weniger (aus dem Code, nicht gemessen).
  - Jetzt: Ein Gateway sendet, wenn der nächste Prüfzeitpunkt später als 30 Minuten nach seinem letzten HEY käme. Im Dauerbetrieb bleibt es bei einem HEY je 30 Minuten.

### 3.4 Gateway ohne Server meldet sich ab (GWUP-01)

- **Fehler:** Ein Knoten mit `--gateway on` meldet sich im HEY als Gateway, auch wenn er den Server nicht mehr erreicht. Nachbarn halten ihn dann für versorgt.
  - Ursache: Der HEY geht an "HG", sobald `--gateway on` gesetzt ist (`src/loop_functions.cpp:6634`).
  - Jetzt: Das Gateway merkt selbst, dass der Server nicht mehr antwortet. Die Prüfung gibt es schon (`gwLinkServerAlive()`, kein Server-Frame seit 65 s). Es sendet dann sofort einen HEY an "H" statt "HG", als Änderung der Topologie.
  - Nachbarn löschen das Gateway-Kennzeichen beim ersten HEY an "H" sofort, auch mit älterer Firmware ab `4.40a`. Antwortet der Server wieder, meldet sich das Gateway mit "HG" zurück.
- **Damit eine wackelige Leitung nicht flattert,** wechselt die Meldung höchstens alle 5 Minuten.
- **Ein Neuaufbau der Serververbindung zählt nicht als Ausfall** (Bench-Befund vom 17.12.2026, behoben).
  - Ursache: Jeder Neuaufbau der UDP-Verbindung vergisst den letzten Server-Frame. Bis zum ersten neuen Frame, oft nur Millisekunden, galt der Server als stumm. Das Gateway meldete sofort "H", und die 5-Minuten-Sperre hielt das fest.
  - Jetzt: Für die Meldung zählt nur, ob seit 65 s irgendein Server-Frame kam. WLAN-Neuverbindung, UDP-Neustart und Serverwechsel ändern daran nichts.
- **Die Haltezeit ist nur noch die Rückfallebene:** Sie greift nur, wenn ein Gateway ganz verstummt, etwa bei Stromausfall. Ein verstummtes Gateway, das noch als versorgt gilt, kostet nichts, weil es ohnehin nichts mehr empfängt.

## 4. Die drei neuen Vorschläge im Einzelnen

| Vorschlag der Studie                                          | Im Code                                                                                           | Unsere Antwort                                                                                                                                                        |
| ------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **1:** Verzicht nur, wenn die Rückrichtung gemessen ist       | trifft zu: die Annahme ab -16 dB steht in `nbrIHearsSym()`, `src/nbr_matrix.cpp:1555`             | Gelöst über HN von allen Knoten und Widerspruch auch aus abgeschnittenen Berichten (3.2). Die Annahme ganz abzuschalten würde einen großen Teil der Einsparung kosten |
| **2:** Gateway-ACKs nicht mehr vorziehen                      | trifft zu: jedes ACK hat höchste Priorität, `src/txring_functions.cpp:136`                        | Nicht übernommen. Gateway-ACKs sind laut Studie 1 % der Weiterleitungen. Die langen Wartezeiten kommen von HEY und Positionen, und gegen die HEY-Last wirkt 3.3       |
| **3:** Nur als Gateway melden, wenn der Server erreichbar ist | trifft zu: der HEY geht an "HG", sobald `--gateway on` gesetzt ist, `src/loop_functions.cpp:6634` | Übernommen (3.4). Das Gateway meldet den Verlust selbst mit einem HEY an "H"                                                                                          |

## 5. Bench-Messungen vom 17.12.2026

**Alle Änderungen aus Abschnitt 3 verhalten sich auf dem Bench wie beschrieben, auf ESP32 und nRF52. Der Bench fand zwei Fehler: die Gateway-Abmeldung beim Neuaufbau der Serververbindung und zu lange HEY-Pausen eines Gateways. Beide sind behoben.**

- **Aufbau:** vier eigene Knoten in Funkreichweite, alle mit 2 dBm. DK5EN-1 (Heltec V3, Gateway, Weiterleitung an), DK5EN-14 (T-Deck Plus), DK5EN-92 (T-Beam), DK5EN-90 (RAK4631, nRF52, Gateway).
  - Firmware: `fork-dev` mit allen Änderungen aus Abschnitt 3, als Messbuild mit Test-Haken.
  - Testverkehr nur an Gruppe 9999. Ein Test-Haken lässt den Knoten 9999 wie Gruppe 9 behandeln.
  - Weitere Test-Haken: Empfang eines Rufzeichens verwerfen und einen Nachbarn als Gateway erscheinen lassen.

| Prüfung                                       | Messung                                                                                                                                                                                                                                                                         | Ergebnis |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------- |
| HN von einem Gateway mit Weiterleitung, ESP32 | DK5EN-1 sendet 08:39:57 `R4;N4;DK5EN-14,6;DK5EN-90,6;DK5EN-92,6;DK5EN-98,5;`, DK5EN-14 und DK5EN-90 übernehmen 4 von 4 Einträgen                                                                                                                                                | erfüllt  |
| HN von einem Gateway, nRF52                   | DK5EN-90 sendet 09:30:24 einen HN mit 4 Nachbarn, DK5EN-1 und DK5EN-92 übernehmen 4 von 4                                                                                                                                                                                       | erfüllt  |
| HN folgt dem Empfang                          | DK5EN-92 verwirft DK5EN-14. Um 08:39:32 nannte sein HN DK5EN-14 mit SNR 12, um 08:55:51 nennt er nur noch drei Nachbarn ohne DK5EN-14                                                                                                                                           | erfüllt  |
| Gruppe 9, Relais ESP32                        | DK5EN-1 leitet eine Nachricht von DK5EN-14 weiter, DK5EN-92 erscheint als Gateway. Ohne Gruppe-9-Behandlung fehlt DK5EN-92 im Bedarf, mit ihr ist es drin                                                                                                                       | erfüllt  |
| Gruppe 9, Relais nRF52                        | dasselbe mit DK5EN-90 als Relais: Bedarf `0x06` ohne, `0x0E` mit Gruppe-9-Behandlung, das Bit von DK5EN-92 kommt hinzu                                                                                                                                                          | erfüllt  |
| Widerspruch aus abgeschnittenem Bericht       | drei Fälle auf DK5EN-1, siehe unten                                                                                                                                                                                                                                             | erfüllt  |
| HEY-Intervall 30 Minuten                      | DK5EN-1 erreicht 1.800 s nach 45 Minuten Laufzeit, DK5EN-90 nach 35 Minuten                                                                                                                                                                                                     | erfüllt  |
| Gateway meldet sich ab                        | Testserver um 09:42:04 gestoppt, letzter Server-Frame 09:41:35: DK5EN-1 meldet "H" um 09:42:40, genau 65 s danach. DK5EN-14, DK5EN-90 und DK5EN-92 löschen das Gateway-Kennzeichen binnen 5 s                                                                                   | erfüllt  |
| Gateway meldet sich zurück                    | Testserver um 09:44:05 wieder da: "HG" um 09:47:40, genau 5 Minuten nach dem "H" (Sperre gegen Flattern). Ebenso nach "H" um 09:31:57 wieder "HG" um 09:36:57                                                                                                                   | erfüllt  |
| Neuaufbau der Serververbindung, vor dem Fix   | DK5EN-1 meldet beim Wechsel auf den Testserver um 09:31:57 sofort "H", obwohl der Server in derselben Sekunde antwortet. DK5EN-14 und DK5EN-92 löschen das Gateway-Kennzeichen                                                                                                  | Fehler   |
| Neuaufbau der Serververbindung, mit Fix       | DK5EN-1 mit Fix: Wechsel auf den Testserver um 09:55:01 und Neuaufbau zum echten Server um 10:08:06, jeweils außerhalb der Sperre: keine Meldung in 2 Minuten. Stille ab 09:56:49 ergibt "H" um 09:57:54, 65 s danach                                                           | erfüllt  |
| Gemischte Flotte, Abmeldung                   | DK5EN-14 mit der Firmware vor diesen Änderungen folgt "H" und "HG" von DK5EN-1 binnen 1 s                                                                                                                                                                                       | erfüllt  |
| Gemischte Flotte, HN                          | 10:10 bis 11:25: jeder Knoten übernimmt jeden HN der anderen vollständig, auch DK5EN-14 mit der älteren Firmware die HN der neuen und umgekehrt, je 5 Berichte                                                                                                                  | erfüllt  |
| Haltezeit 90 Minuten                          | DK5EN-92 als Gateway eingespielt um 09:54:21, danach stumm geschaltet: DK5EN-90 löscht das Kennzeichen um 11:23:46, genau 90 Laufzeitminuten später                                                                                                                             | erfüllt  |
| Echte Gateways bleiben erhalten               | 10:10 bis 11:25: auf DK5EN-1 und DK5EN-90 verfällt das Kennzeichen von DK5EN-1, DK5EN-90 und DK5EN-98 nie                                                                                                                                                                       | erfüllt  |
| HEY-Pause eines Gateways, vor dem Fix         | DK5EN-90 sendet "HG" um 09:57:39 und erst wieder um 10:55:38, DK5EN-1 von 10:18:24 bis 11:04:24. DK5EN-14 mit 45 Minuten Haltezeit löscht beide zwischendurch, für 13 und 2 Minuten                                                                                             | Fehler   |
| HEY-Pause eines Gateways, mit Fix             | 11:37 bis 13:10, alle vier Knoten mit Fix: DK5EN-1 sendet "HG" um 11:37:51, 11:51:48, 12:07:49, 12:37:46, 13:07:46, DK5EN-90 um 11:39:43, 11:40:43, 11:42:41, 12:10:41, 12:40:41. Längste Pause 30,0 Minuten, kürzeste 14 Minuten, kein Knoten verliert ein Gateway-Kennzeichen | erfüllt  |

- **Widerspruch aus abgeschnittenem Bericht:** Ein fingierter Nachbar meldet 8 Nachbarn und "weitere", DK5EN-14 fehlt darin. DK5EN-14 hört diesen Nachbarn mit SNR 10.
  - Schwächster gelisteter SNR 5: Annahme verworfen, der Nachbar bleibt im Bedarf.
  - Schwächster gelisteter SNR 12: Annahme bleibt, der Nachbar gilt als versorgt.
  - Schwächster gelisteter SNR 10, Gleichstand: Annahme verworfen, wie entschieden.
  - Die fingierten Berichte wurden nur in DK5EN-1 eingespeist, nie gesendet. Danach wurde die Nachbarmatrix gelöscht.
- **Nebenbefund:** Nach einer Änderung in der Nachbarschaft fiel das HEY-Intervall auf DK5EN-14 und DK5EN-92 auf 120 und 240 s zurück. So ist es gewollt.
- **Sendezeit von HEY und HN je Knoten,** gemessen von 10:10:30 bis 11:25:00 (74 Minuten) aus den gesendeten Frames, SF11, 250 kHz, CR 4/6:

| Knoten                    | HEY | Sendezeit HEY | HN  | Sendezeit HN | eigene Sendezeit je Stunde |
| ------------------------- | --- | ------------- | --- | ------------ | -------------------------- |
| DK5EN-1, neu, Gateway     | 4   | 1,84 s        | 5   | 4,07 s       | 4,8 s                      |
| DK5EN-90, neu, Gateway    | 4   | 1,84 s        | 5   | 4,07 s       | 4,8 s                      |
| DK5EN-14, ältere Firmware | 1   | 0,46 s        | 5   | 4,07 s       | 3,7 s                      |

- **Was die Sendezeit zeigt:** Ein HEY kostet 0,46 s, ein HN mit vier Nachbarn 0,81 s. Auf dem Bench überwiegt HN, weil die vier Knoten einander hören und ihre HEY oft unterdrücken.
  - Das Fenster enthält Neustarts des HEY-Intervalls nach Änderungen in der Nachbarschaft. Es ist kein Dauerzustand und ersetzt nicht die Schätzung für das Feld in 3.3.
  - DK5EN-92 war in diesem Fenster stumm geschaltet und fehlt darum.
- **Der Fehler beim Neuaufbau** betrifft jeden WLAN-Neuaufbau, UDP-Neustart und Serverwechsel. Die Folge war harmlos, nämlich mehr Weiterleitung für 5 Minuten, widersprach aber der Regel "erst nach 65 s Stille". Der Fix hat einen Host-Test, der vorher rot und danach grün war, und ist auf DK5EN-1 nachgemessen (Commit `8fe8a194`).

<details>
<summary>Für Entwickler: Messdaten und Logzeilen</summary>

- Mitschnitte: `tools/bench/runs/harness/g9hn-*.log` (lokal), Zusammenfassung `tools/bench/runs/harness/g9hn-w3-20261217.summary`
- Gruppe 9, DK5EN-1: `[NBR]|NEED|24|B5978130|T|B|0…0|…` ohne, `[NBR]|NEED|25|B5978131|T|A|0…04|…` mit Gruppe-9-Behandlung (Zeile 2 = DK5EN-92)
- Gruppe 9, DK5EN-90: `NEED|53|B5978138|T|A|…06` ohne, `NEED|54|B597813A|T|A|…0E` mit (Zeile 3 = DK5EN-92)
- Widerspruch: `[NBR]|SYM|48|B5978135|VETO|DK5EN-77|DK5EN-14|10`, `[NBR]|SYM|49|B5978136|HASF|DK5EN-77|DK5EN-14|10`, `[NBR]|SYM|49|B5978137|VETO|DK5EN-77|DK5EN-14|10`
- Gateway-Abmeldung: `[GW];announce;H` 09:31:57 direkt nach `[SRVIP];192.168.68.58;set` (Testserver auf dem Mac), erster BEAT in derselben Sekunde. Fix: `gwLinkAnnounceAlive()`, `src/gw_link_status.cpp`
- HEY-Intervall: `STAT … trk=1800` auf DK5EN-1 um 09:18:34, auf DK5EN-90 um 09:10:15
- Haltezeit: `[NBR]|GW|4|DK5EN-92|1|HG` 09:54:21, `[NBR]|GW|94|DK5EN-92|0|EXP` 11:23:46 auf DK5EN-90 (Laufzeitminute 4 und 94)
- HEY-Pause: auf DK5EN-90 `trk=240`, `480`, `960` mit `[MC-TRICKLE] SUPPRESS` ab 09:59, dann `trk=1800` bis 10:54; auf DK5EN-14 `[NBR]|GW|49|DK5EN-90|0|EXP` 10:42:41. Fix: `heyShouldSuppress()` und `heyNextDecisionMs()`, `src/hey_policy.h`; Host-Test simuliert im 10-s-Raster jeden Zeitpunkt eines Sofort-HEY in der ersten Stunde und jede Änderung der Nachbarschaft in der Stunde danach
- Sendezeit: `tools/bench/runs/harness/g9hn_airtime.py`, zählt `[MC-TEST] TX_FRAME` mit eigenem Rufzeichen als erstem Pfadelement

</details>

## 6. Was nicht geprüft ist

**Noch nicht im Feld**

- Alle Änderungen aus Abschnitt 3 sind auf dem Bench gemessen (Abschnitt 5), auf ESP32 und nRF52. Der Feldtest steht aus.

**Nicht auf dem Bench**

- **Gruppe 9 auf der Luft:** Auf dem Bench senden wir nur an Gruppe 9999. Der Fix ist mit Host-Tests und einem Test-Haken geprüft, der 9999 wie Gruppe 9 behandelt, auf ESP32 und nRF52.
- **Widerspruch aus abgeschnittenen Berichten mit echten Nachbarn:** Der Bench hat weniger als 9 Nachbarn, die Berichte wurden eingespeist.

**Annahmen**

- **Die Lastbilanz aus 3.3 ist geschätzt,** aus Kartendaten und Sendezeitrechnung. Die Annahme ist, dass ein doppelt so langes Intervall die HEY halbiert. Knoten, die ihren HEY heute schon unterdrücken, sparen weniger.
- **Ein Teil der einseitigen Strecken ist nur ein fehlender Bericht,** kein echter Funkunterschied. Das gilt für die Florenz-Rechnung und für die Messungen der Studie.

<details>
<summary>Für Entwickler: betroffene Stellen</summary>

- Gateway-Ausnahme: `nbrIRelayNeed()`, `src/nbr_matrix.cpp:1736-1830`; Aufruf auf dem Funkpfad `src/lora_functions.cpp:2632`
- Symmetrie-Annahme und Veto: `nbrIHearsSym()`, `src/nbr_matrix.cpp:1555`; Gültigkeit eines Berichts `NBR_REPORT_VALID_MIN`, `src/nbr_matrix.h:211`
- HN-Takt: `nbrReportTick()`, `src/loop_functions.cpp:6773`; Intervall `NBR_REPORT_INTERVAL_S`, `src/configuration_global.h:623`
- HEY-Trickle: `TRICKLE_IMAX_S`, `src/configuration_global.h:551`; Gateway-Haltezeit `NBR_GW_HOLD_MIN`, `src/nbr_matrix.h:98`

</details>
