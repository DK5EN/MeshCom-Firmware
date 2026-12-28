# NBR-Logformat (Nachbarschaftsmatrix, 24-h-Dauertest)

Verbindlicher Vertrag zwischen Firmware (`src/nbr_matrix.*`, `src/lora_functions.cpp`,
`src/gw_udp_ring.h`, `sendNbrReport()` in `src/loop_functions.cpp`) und Parser (`tools/nbrlog.py`).
Wer eine Zeile aendert, aendert beide Seiten, `NBR_FIELDS` in `tools/meshlog/reader.py` und diese
Datei.

## Zeilenform (seit LOG-FORMAT-01)

Jeder Satz ist eine Logzeile des Ereignisses `nbr.rec` (Rahmen und Regeln: `docs/log-format.md`),
nur mit `--nbrdebug on`:

```text
~1 <uptime> <nummer> D nbr.rec kind=<KIND> name=wert name=wert ...
```

Die Namen stehen je `kind` in fester Reihenfolge (Tabellen unten). Ein Wert ohne Anfuehrungszeichen
enthaelt nie ein Leerzeichen (der Formatierer schreibt `_`). Freitext steht als `text="..."` am Ende
(nur `RPTTX`). Zahlenfelder sind Dezimalzahlen ohne Auffuellung; `msg` und die Masken sind Hex.

`tools/nbrlog.py` liest beide Formen, diese und das fruehere Textformat `[NBR]|KIND|...` (siehe
"Verlauf" am Ende), auch gemischt in einem Mitschnitt.

`up` ist immer die Minute seit Boot (`millis()/60000`, 16 Bit, laeuft nach 45,5 Tagen um) --
dieselbe Zeitbasis wie `NbrRow.last_min`. Nicht die Wanduhr.

`type` ist `T` (Text `:`), `P` (Position `!`) oder `H` (HEY `@`).

**Text erzeugt seit 2026-09-23 abends nur noch `ME`-Zeilen** (siehe [nbr-wichtigkeit-konzept.md](nbr-wichtigkeit-konzept.md)):
kein `EDGE` mit `type=T`, kein `CUT` fuer Text, keine Zeile fuer ein Pfad-Token ausser dem
letzten Hop. Grund: Gateways mit Mesh an senden vom Server eingespeiste Texte mit
`<Server-Pfad>,<Gateway>` auf LoRa, das Paar davor war nie ein Funkempfang. Mitschnitte aelterer
Firmware enthalten solche `EDGE`-Zeilen noch; wer alte und neue Laeufe vergleicht, filtert
Text-`EDGE` aus dem alten Lauf vorher heraus (die Skripte haben dafuer keinen Schalter, das Kommando
steht unter "Verlauf").

`rssi` ist dBm als negative Ganzzahl, `0` heisst "kein Bericht". `snr` (wo vorhanden) ist die
in der Matrix gespeicherte SNR in dB, vorzeichenbehaftet, oder das Literal `NA`, wenn keine
bekannt ist -- dieselbe "kein Bericht"-Semantik wie `rssi=0`, nur eben als Text statt als
Zahl, weil `0` dB eine gueltige SNR ist.

## Zeilen

| Zeile                                                     | Wann                                                                                                                                                                                                                                                                                              |
| --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `kind=EDGE up src dst type rssi cnt snr`                  | Jede eingetragene Hoerbeziehung "`dst` hat `src` gehoert". `rssi` ist in neuen Mitschnitten IMMER `0` -- die Zelle speichert keine RSSI mehr, nur noch SNR (siehe unten). `snr` ist die fuer "`dst` hat `src` gehoert" gespeicherte SNR (aus HEY-Berichten) und kann aelter sein als diese Zeile. |
| `kind=ME up src type rssi cnt snr`                        | Letzter Hop von mir direkt gehoert (Zelle `[last][0]`). `rssi` unveraendert die empfangene RSSI dieses Frames. `snr` die fuer "ich habe `src` gehoert" gespeicherte SNR.                                                                                                                          |
| `kind=CUT up ntok kept path`                              | Pfad war laenger als das 2-Hop-Fenster; `ntok` minus `kept` Token verworfen.                                                                                                                                                                                                                      |
| `kind=DROP up why path`                                   | Frame komplett verworfen. `why`: `TOK`, `LOOP`, `FULL`, `TYPE`, `RPT` (fehlerhafter HN-Bericht, siehe Stufe 3 unten -- dort steht statt `path` nur `src`, der Absender).                                                                                                                          |
| `kind=EVICT up idx old new`                               | Zeile `idx` verdraengt, `old` war das Opfer.                                                                                                                                                                                                                                                      |
| `kind=POS up call lat lon mesh hw`                        | Positionscache gefuellt (`mesh` 0/1, `lat`/`lon` mit 5 Nachkommastellen). Eigenes Rufzeichen: aus den Settings, `hw=0`, bei Aenderung und mit jedem 15-Minuten-Abzug.                                                                                                                             |
| `kind=SNAP up call rows maxrows cells`                    | Alle 15 min, eroeffnet einen Snapshot-Block.                                                                                                                                                                                                                                                      |
| `kind=ROW up idx call flags age hearers verdict meshneed` | Eine Zeile je belegter Matrixzeile, direkt nach `SNAP`.                                                                                                                                                                                                                                           |
| `kind=ENDSNAP up`                                         | Schliesst den Snapshot-Block.                                                                                                                                                                                                                                                                     |

Damit speichert eine `EDGE`-Zelle seit dieser Aenderung keine RSSI mehr, nur noch eine SNR (fuer
den `--nbrsym`-Symmetrie-Fallback, siehe unten) -- `rssi` bleibt im Format stehen, ist in neuen
Mitschnitten aber wertlos (immer `0`) und darf von keiner Auswertung mehr als Messwert verwendet
werden. `tools/nbrlog.py` ignoriert `EDGE`-`rssi` in seinen RSSI-Statistiken entsprechend (dort
zaehlte `0` ohnehin schon immer als "kein Bericht").

`flags` ist die rohe `NbrRow.flags`-Zahl (dezimal), `age` das Zeilenalter in Minuten,
`hearers` die Anzahl Knoten, die diese Zeile hoeren.

Es gibt ZWEI Urteile, und sie beantworten entgegengesetzte Fragen an denselben Kanten. Sie
duerfen nicht miteinander verglichen werden -- genau das war der Fehler, den der Advisor-Pass
am 2026-09-21 gefunden hat.

- `verdict` -- Konzept 4.3, die Sicht auf den Knoten als GEHOERTEN: `EXCL` heisst "ausser mir
  hoert diese Zeile niemand", also ist MEIN Meshen fuer sie noetig. Sonst `RED`. Zeile 0 und
  Zeilen ohne Hoerbeziehung: `LEAF` bzw. `UNK`.
- `meshneed` -- die Betreiberfrage, die Sicht auf den Knoten als HOERER: `MESH` heisst "dieser
  direkt gehoerte Nachbar hoert mindestens einen Knoten, den kein anderer meiner direkten
  Nachbarn und ich selbst nicht hoere", er muss also selbst meshen. `RED` heisst, seine gehoerte
  Menge ist bereits abgedeckt. `NA` steht fuer jede Zeile, die kein direkt gehoerter Nachbar ist
  (inklusive Zeile 0) -- fuer sie ist die Frage nicht gestellt.

`tools/nbrlog.py` rechnet `meshneed` aus den `EDGE`/`ME`-Zeilen selbst nach und stellt es dem
Firmware-Wert gegenueber. `verdict` wird nur berichtet, nicht verglichen.

## MeshCom 5, Kantenpool (seit Welle 2)

Die dichte N x N-Matrix ist durch einen Kantenpool ersetzt (64 Zeilen klassisch, 128 auf S3 und
nRF52). Was sich an den Zeilen aendert:

| Zeile / Feld                                           | Aenderung                                                                                                                                                                                                                |
| ------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `EDGE`/`ME` `cnt`                                      | EIN Zaehler je Kante ueber alle Typen statt eines Zaehlers je Typ; mit `NBR_CNT_HALVE_MIN` alle 90 min als `(cnt+1)/2` halbiert.                                                                                         |
| `ME` `snr`                                             | gleitendes Mittel ueber `NBR_SNR_AVG_N` (8) Rahmen fuer die Kante (x, ich), nicht mehr der letzte Wert.                                                                                                                  |
| `SNAP` `cells`                                         | Zahl lebender Kanten im Pool (nach dem Minuten-Sweep fallen verfallene Kanten heraus).                                                                                                                                   |
| Masken in `NEED`/`CANCEL?`/`CANCEL`/`REFUSE`           | 16 (klassisch) oder 32 (S3, nRF52) Hex-Stellen statt 8, hoechstwertige zuerst, als `%08lX`-Haelften (nRF52 kennt kein `%llX`). Bit i = Zeile i.                                                                          |
| `kind=EVICT-E up src dst`                              | neu: der Kantenpool war voll, die aelteste Kante ohne Bezug zu Zeile 0 wich (erst danach die aelteste ueberhaupt). `dst` hatte `src` gehoert.                                                                            |
| `kind=DROP up why=SYMBUF n`                            | neu, nur nRF52: `n` SYM-Zeilen gingen verloren, weil der Puffer fuer Zeilen aus der Scheduler-Klammer voll war.                                                                                                          |
| `kind=EVICT-H up old new`                              | neu (Welle 3): die Horizont-Tabelle war voll, der am laengsten nicht gesehene Eintrag `old` wich fuer `new`.                                                                                                             |
| `kind=EVICT-X up old new`                              | neu (Welle 3): alle Direkt-Slots belegt, der Slot des am laengsten nicht direkt gehoerten Nachbarn `old` ging an `new`; die Zeile bleibt.                                                                                |
| `kind=ECHO up msg first second`                        | neu (Welle 3): ein eigener POS/HEY-Rahmen verlaesst die Echo-Tabelle (letzte 4 eigene Rahmen, Konzept 4.11). `msg` 8 Hexstellen, `first`/`second` die Masken erster (X) und zweiter Hand (Y) wie bei `NEED`.             |
| `kind=GW up call set why`                              | neu: das Gateway-Flag der FREMDEN Zeile `call` hat sich geaendert, neuer Stand `set` = `0`/`1`, Ursache `HG` (HEY an "HG" setzte es), `H` (HEY an "H" loeschte es) oder `EXP` (im Minuten-Sweep verfallen), siehe unten. |
| `kind=CHECK up rows edges extra missing bad dup_edges` | neu: Konsistenzpruefung Masken gegen Kantenpool (`nbrCheck()`), einmal je Minute nach dem Sweep aus dem Loop-Task, nur mit `--nbrdebug on`. Alles ausser `rows`/`edges` muss `0` sein, siehe unten.                      |

### `GW` -- Gateway-Flag einer fremden Zeile

Das Flag (`NBR_FLAG_GW`, `flags` Bit 0) folgt dem LETZTEN HEY des Absenders ("spaetester
gewinnt"): ein HEY an `HG` setzt es, ein HEY an `H` loescht es, jeder andere Rahmen (HN-Bericht,
Text, Position, unbekanntes Ziel) laesst es unveraendert. Ohne neues `HG` verfaellt es
`NBR_GW_HOLD_MIN` = 90 min nach dem letzten `HG` dieses Absenders (3 x `TRICKLE_IMAX_S`, im
Minuten-Sweep; die Relay-Entscheidung liest es ebenfalls nur so lange, auch ohne Sweep). Das
Horizont-Bit G folgt derselben Regel ("HG" setzt, "H" loescht, sonst unveraendert), verfaellt aber
nicht nach 90 min, sondern mit dem Horizont-Eintrag. Zeile 0 gehoert dem Aufrufer (`bGATEWAY`) und
verfaellt nie. Nach `nbrLoad()` (gesichertes Abbild) ist das Flag jeder fremden Zeile aus: das
Abbild traegt keinen Zeitgeber, der Gateway wird am naechsten `HG` neu gelernt (sichere Richtung),
und das Loeschen erzeugt keine `GW`-Zeile.

`kind=GW` erscheint genau bei einer AENDERUNG des Flags einer
fremden Zeile: `set=1 why=HG` (Flag war aus, `HG` setzt es), `set=0 why=H` (Flag war an, `H` loescht es), `set=0 why=EXP`
(Verfall im Sweep). Ein `HG` bei schon gesetztem Flag stempelt nur den Zeitgeber und erzeugt
keine Zeile; ebenso `H` auf einem Nicht-Gateway. Zeile 0 wird nicht geloggt. Vor dieser Zeile
gab es keine Aussage im Log, wann ein Knoten zum Gateway wurde oder es nicht mehr war; Parser,
die die Zeile nicht kennen, muessen sie ueberspringen (die Kompat-Wiedergabe
`test/test_nbr_replay` zaehlt sie, ohne sie zu vergleichen).

### `CHECK` und `--nbrcheck`

`rows` belegte Zeilen, `edges` lebende Kanten im Pool. Die vier Fehlerzaehler:
`extra` Maskenbit ohne Kante, `missing` Kante ohne Maskenbit, `bad` Kante auf der Diagonale
oder zu einer unbelegten Zeile, `dup_edges` dieselbe Kante zweimal im Pool. Geprueft wird Zeile fuer
Zeile unter `NBR_LOCK` (auf nRF52 die Scheduler-Klammer), nicht der ganze Lauf am Stueck; jede
Zeile ist also fuer sich konsistent gelesen. Jeder Wert ungleich `0` ist ein Fehler, keine
Momentaufnahme eines laufenden Schreibvorgangs.

`--nbrcheck` fuehrt dieselbe Pruefung auf Anfrage aus, unabhaengig von `--nbrdebug`, und gibt
eine Klartextzeile statt der `CHECK`-Zeile aus:

```
[NBR] check rows=9 edges=31 mask_extra=0 mask_missing=0 edge_bad=0 edge_dup=0 -> ok
```

Bei einem Fehler endet sie auf `-> INCONSISTENT`.

Deckung nach Anteil (`NBR_SHARE_PCT`, 10 %): eine Kante deckt nur, wenn ihr Zaehler mindestens 10 %
des Zaehlers der staerksten Kante derselben Art erreicht. Fuer #X (`meshneed`, Web-Rollen) ist das
"M hat x gehoert"; fuer die Allein-Maske und die Deckung beim Abbruch "X hat die Kopie von M gehoert",
dieselbe Richtung wie vor dem Umbau. Seit dem Soak-Befund F5 gilt die Regel auch fuer HatF ("hat den
Frame schon", `NEED`-Maske): ein Hoerer y eines Pfadtokens p zaehlt nur, wenn die Kante (p, y) den
Anteil erreicht -- ein einzelner Streutreffer macht y nicht mehr zu einem, der den Frame schon hat,
y bleibt in `need` (und meist auch in `alone`); im Zweifel wird relayt.

## Stufe 2: Relay-Entscheidung (`--nbrrelay count|on`, docs/nbr-wichtigkeit-konzept.md 5)

Diese Zeilen kommen nur mit `--nbrdebug on` UND `--nbrrelay count` oder `on`. `need`, `alone`
und `inferred` sind Bitmasken ueber Zeilenindizes (Bit i = Zeile i der Matrix),
hexadezimal (Stellenzahl siehe Kantenpool oben), `msg` mit acht Stellen. `type` wie oben, `relayer` ist der letzte Hop
der gehoerten fremden Wiederholung.

`inferred` traegt bei `NEED`, `CANCEL?` und `CANCEL` (nicht bei `REFUSE`) nach: die
Teilmenge der jeweils betroffenen Zeilenindizes, deren Ergebnis auf einer `--nbrsym`-Annahme
beruht statt auf einer beobachteten Kante. Mitschnitte aelterer Firmware haben dieses Feld nicht
-- Parser muessen `NEED`/`CANCEL?`/`CANCEL` sowohl mit als auch ohne `inferred` akzeptieren.

| Zeile                                                    | Wann                                                                                                                                                                                                                                                                                         |
| -------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `kind=NEED up msg type class need alone slot inferred`   | Relay eingereiht; `class=A` heisst `alone != 0` (nie Abbruch), `B` heisst Nachrang und Abbruch moeglich, `U` heisst kein Wissen (leere Matrix, ungueltiger Pfad): Relay laeuft wie heute, zaehlt in keinem Fall.                                                                             |
| `kind=CANCEL? up msg type relayer before after inferred` | `count`: die gehoerte Wiederholung von `relayer` deckte den Restbedarf; nichts passiert. Einmal je Slot.                                                                                                                                                                                     |
| `kind=CANCEL up msg type relayer before after inferred`  | `on`: dasselbe, und der Ring-Slot wurde freigegeben.                                                                                                                                                                                                                                         |
| `kind=REFUSE up msg type relayer alone`                  | Fremde Wiederholung gehoert, aber `alone != 0`: Abbruch verweigert. Einmal je Slot. Kein `inferred`. Mit `--nbrsym on` kann der Relayer auch nur per Annahme als Deckender gelten; die zugehoerige `COVER`-Annahme wird dann nicht als `SYM`-Zeile geloggt (Advisor 2026-09-22, akzeptiert). |

`before`/`after` sind die Bedarfsmaske vor und nach Abzug der Hoerer des Relayers. Die
Zaehler dazu stehen in `--info` (`...NBRRELAY <off|count|on> ...relays A <n> B <n> ...cancelled
<n> ...possible <n> ...refused <n>`).

GWRX-01 (2026-10-23): ein Gateway reiht einen vom Server eingespeisten TEXT-Frame (`udp_rx`, ringSource
`g`) bei `--nbrrelay count|on` ebenfalls mit Bedarf ein und schreibt dafuer dieselbe `NEED`-Zeile (Typ
immer `T`). Sie zaehlt nicht in `relays A/B` und ist von einer Relay-`NEED`-Zeile nur ueber die
`msg` (gleiche ID in der `GWI`-Zeile davor) zu unterscheiden; `CANCEL?`/`CANCEL`/`REFUSE` und ihre
Zaehler gelten fuer beide Slot-Arten.

### `SYM` -- protokollierte Symmetrie-Annahme

```text
nbr.rec kind=SYM up msg role stn ref snr
```

Wird nur geschrieben, wenn eine `--nbrsym`-Annahme das Ergebnis der Relay-Entscheidung tatsaechlich
veraendert hat (nicht bei jeder blossen Pruefung). Lesart: "angenommen, `stn` hoert `ref`, weil
`ref` `stn` mit `snr` dB gehoert hat". `role` ist eine von:

| `role`  | Bedeutung                                                                                                          |
| ------- | ------------------------------------------------------------------------------------------------------------------ |
| `HASF`  | `stn` zaehlt als "hat den Frame bereits", weil angenommen wird, dass es Pfadteilnehmer `ref` hoert.                |
| `ALT`   | `stn` zaehlt nicht als alleiniger Traeger, weil angenommen wird, dass es Versorger `ref` hoert, der den Frame hat. |
| `COVER` | `stn` zaehlt als durch die gehoerte Wiederholung des Relayers `ref` abgedeckt.                                     |

## `--nbrsym on|off` -- Symmetrie-Fallback fuer die Relay-Entscheidung

Neuer Konsolenschalter, persistiert, Default AN (`node_sset4`-Bit `0x0080`, seit 2026-09-25 `0x2000`, invertiert
gespeichert: gesetzt heisst AUS -- dasselbe Muster wie `--mesh`, damit jeder bestehende Knoten
ohne Migration mit AN startet).
Mit `--nbrsym on` faellt die Stufe-2-Relay-Entscheidung ("hat X den Frame schon", "gibt es einen
alternativen Versorger", "deckt eine gehoerte Wiederholung ab") auf Symmetrie zurueck, wenn die
Matrix "X hat M gehoert" nie beobachtet hat, aber "M hat X gehoert" mit einer SNR >= -16 dB
(einschliesslich) kennt. Eine beobachtete Kante gewinnt IMMER gegen eine Annahme. Die
Stufe-1-Anzeigeurteile (`verdict`, `meshneed`, `#N`/`#X` auf der Web-Seite) bleiben ausschliesslich
beobachtungsbasiert -- der Fallback gilt nur fuer die Relay-Entscheidung. Jede Annahme, die das
Ergebnis tatsaechlich veraendert, wird als `kind=SYM`-Zeile protokolliert, damit sie sich
nachtraeglich pruefen laesst. Die `--info`-Zeile mit `NBRRELAY` bekommt ` ...NBRSYM on|off`
angehaengt.

Der Schwellwert -16 dB ist ein Erfahrungswert des Betreibers von seinem Heltec DK5EN-98: DF2SI-12
kommt dort mit einem SNR-Median von -16 dB an und faellt regelmaessig ins Rauschen. Es gibt keine Beruecksichtigung von
Endstufen (EBYTE E22, T-Beam 1 W, Nachruest-PAs): die beobachtete SNR wird genommen wie sie ist,
ohne Urteil ueber die Sendeleistung -- Symmetrie wird schlicht angenommen, auch fuer diese Knoten,
und jede Annahme wird per `SYM` protokolliert, damit das auditierbar bleibt. Messbasis (zitierbar):
unter 26 in beiden Richtungen beobachteten Verbindungen liegt die SNR-Differenz im Median bei
2,5 dB, maximal 12 dB; die grossen Ausreisser waren Sendeleistungs-Unterschiede (externe PA / 1-W-
Boards).

`tools/nbrlog.py` traegt die geloggten `SYM`-Zeilen im Bericht unter "Symmetrie-Annahmen"
zusammen (Anzahl je `role`, je Paar `(stn, ref)` mit Median-SNR) -- eine unerwartet hohe Zahl
zeigt, wie sehr sich die Stufe-2-Relay-Entscheidung auf den Fallback statt auf Beobachtung
stuetzt. Die Rolle `VETO` (siehe unten) zaehlt dort NICHT mit -- sie ist das Gegenteil einer
angewendeten Annahme und gehoert zum HN-Bericht.

## Stufe 3: HN-Nachbarschaftsmeldung

### Warum ein eigener Frame

Ein Knoten, der nie relayed (`--mesh off`, kein Gateway), taucht in keinem gehoerten Pfad eines
anderen Knotens auf und bleibt fuer die Nachbarschaftsmatrix unsichtbar -- die Matrix lernt
Kanten nur aus Pfaden relayter Frames. Drei Alternativen wurden verworfen, bevor die HN-Meldung
als eigener Frame entstand:

- **Ein ACK je Frame** haette die Beobachtungsluecke ebenfalls geschlossen, kostet aber pro
  Endpunkt in der Groessenordnung 60 s Airtime/h -- gegen ~4 s/h fuer die HN-Meldung (siehe
  unten) ein Vielfaches.
- **Huckepack auf dem regulaeren HEY** waere billiger gewesen, haette aber die
  Relayer-eigenen `NCT,RSSI,SNR`-Positionsgruppen im selben Frame verschoben (Format-Bruch fuer
  aeltere Firmware), waere netzweit relayt worden (auf der Luft ist die Meldung aber nur fuer die
  direkten Hoerer gedacht) und waere der Trickle-Unterdrueckung unterworfen gewesen -- ein Knoten, dessen
  HEY laengst von genuegend Nachbarn gehoert und deshalb unterdrueckt wird, haette dann auch nie
  eine HN-Meldung gesendet.

Der eigene Frame umgeht alle drei Punkte: eigener Typ mit fester Ziel-Kennung `HN`, `max_hop 0`
(nie relayt, nur der direkte Hoererkreis empfaengt ihn; ein Gateway darunter laedt ihn
unveraendert zum Server hoch, `src/hn_upload.h`, eingeschaltet seit 2026-12-28), fester Takt ausserhalb der
Trickle-Unterdrueckung.

### Frame

HEY-Rahmen (Typ `@`), Ziel `HN`, `max_hop 0`. Payload:

```
R<heard>;N<k>[+];<CALL>,<rssi>,<snr>;<CALL>,<rssi>,<snr>;...;
```

`<rssi>` steht wie in der HEY-Gruppe positiv (109 = -109 dBm) und stammt vom letzten direkt gehoerten
Rahmen, `<snr>` ist das gleitende Mittel. Ist kein RSSI bekannt, lautet der Eintrag `<CALL>,<snr>`.
Firmware bis 4.41a.12.27 sendet nur diese kurze Form und verwirft einen Bericht mit RSSI ganz
(`DROP why=RPT`); neuere Firmware liest beide Formen, auch gemischt.

`<heard>` ist dieselbe Zahl wie im `R<n>` des regulaeren HEY: seit MeshCom 5 (Welle 4) das
symmetrische NCNT des Senders, `nbrNcntAir()` (`src/nbr_views.h`, Konzept 4.8): direkt gehoerte
Nachbarn der letzten 60 min, die mich gehoert haben oder per SNR-Symmetrie gelten, ohne die per
`HN`-Bericht widersprochenen, gekappt auf `NBR_NCNT_AIR_MAX` (99). Firmware vor Welle 4 sendet hier
die einseitige MHeard-Zahl der letzten Stunde (`getMheardCount()`), die meist groesser ist. Sie ist
NICHT die Zahl der Listeneintraege und kein Kappungssignal. `<k>` ist die Anzahl der GELISTETEN Eintraege: direkt
gehoerte Stationen der letzten 60 min mit SNR >= `LORA_SNR_STABLE_MIN_DB`
(`src/configuration_default.h`, an SF11/BW250/CR4/6 gebunden, aktuell -16 dB), absteigend nach SNR
sortiert, hoechstens 8. Das `+` ist das EINZIGE Kappungssignal: es steht genau dann, wenn mehr als 8
Stationen die Bedingung erfuellt haben. Ohne `+` ist die Liste vollstaendig: eine Station, die darin
fehlt, ist der Beleg, dass der Sender sie nicht mit >= -16 dB hoert. `<heard>` - `<k>` darf nicht als
"ungelistete Stationen" gelesen werden (NCNT zaehlt auch schwache Stationen unter -16 dB).

Beispiel, vollstaendig (kein `+`, obwohl `<heard>` groesser ist):

```
R12;N5;DL2JA-2,95,7;DB0ISM-1,99,5;DK5EN-98,110,-8;DB0ED-99,113,-11;DL2UD-1,-12;
```

Beispiel, gekuerzt (mehr als 8 qualifiziert, `N8+`):

```
R11;N8+;DL2JA-2,9;DB0ISM-1,6;DK5EN-98,3;DB0ED-99,1;DL2UD-1,-2;OE1AAA-1,-5;OE2BBB-9,-9;OE3CCC-3,-13;
```

Beispiel, leer (kein direkter Nachbar mit >= -16 dB gehoert -- `N0` bleibt vollstaendig, kein `+`):

```
R0;N0;
```

Aktuelle und aeltere Firmware ohne dieses Feature verwerfen `HN`-Frames beim Dekodieren
kommentarlos -- sie werden weder relayt noch hochgeladen noch angezeigt.

### Takt (`NBR_REPORT_INTERVAL_S`, `src/configuration_global.h`)

Alle `NBR_REPORT_INTERVAL_S` (== `TRICKLE_IMAX_S`, 15 min), erste Meldung `NBR_REPORT_FIRST_S`
(5 min) nach dem Start, danach `NBR_REPORT_JITTER_S` (0..30 s) Zufallsversatz je Meldung. Die
Meldung unterliegt zu keinem Zeitpunkt der Trickle-Unterdrueckung -- die eigene Hoerliste ist je
Knoten einmalig und nie redundant zu einem anderen Sender.

### Modus

Der Schalter `--nbrreport off|auto|on` wurde entfernt (BL-01, 2026-11-07). Seit 2026-12-17 (HN-RELAY-01) sendet
jeder Knoten die Meldung, auch Mesh-Relay und Gateway (`src/nbr_report_policy.h`). Die frueheren Bits `0x0100`/`0x0200` in
`node_sset4` sind ausser Dienst (retired) und werden nicht mehr gelesen; ein dort gespeicherter Wert bleibt ohne Wirkung.

### Empfaenger: gelistete Eintraege werden zu Kanten

Jeder gelistete Eintrag (`<CALL>,<rssi>,<snr>` oder `<CALL>,<snr>`) eines empfangenen `HN`-Berichts von `<x>` wird als
beobachtungsgleiche Kante "`<x>` hat `<CALL>` gehoert" mit dieser SNR eingetragen (der RSSI wird nicht gespeichert) -- dieselbe
Semantik wie eine `EDGE` aus einem relayten Pfad, nur direkt aus dem Bericht statt aus einem
Pfad-Token. Ein vollstaendiger (kein `+`), frischer (innerhalb der letzten 45 min empfangener)
Bericht von `<x>` **verwirft** (veto) die `--nbrsym`-Symmetrie-Annahme fuer `<x>`, sobald diese
angewendet wuerde -- eine tatsaechlich beobachtete Abwesenheit (die Station fehlt in der
vollstaendigen Liste) sticht die Annahme "angenommen symmetrisch". Prioritaet, hoechste zuerst:
per Relay beobachtete Kante == per HN-Bericht gemeldete Kante > `--nbrsym`-Annahme.

### Neue Log-Zeilen

| Zeile                                     | Wann                                                                                                                                                                                                                                                                                                                                                        |
| ----------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `kind=RPT up src stn snr res`             | Ein gelisteter Eintrag aus einem empfangenen `HN`-Bericht von `src` verarbeitet. `res`: `ok` (Kante "`src` hat `stn` gehoert" eingetragen), `self` (`stn` bin ich selbst: "`src` hat mich gehoert"), `norow` (`stn` hat keine Matrixzeile, ignoriert).                                                                                                      |
| `kind=RPTSUM up src heard k full applied` | Zusammenfassung EINES empfangenen Berichts, direkt bei Erhalt. `heard`/`k` wie im Frame oben. `full` ist `1`, wenn der Bericht vollstaendig war (kein `+`), sonst `0`. `applied` ist die Anzahl der tatsaechlich geschriebenen Kanten: Eintraege mit `res` `ok` ODER `self` (auch `self` schreibt eine Kante, "Absender hoert mich"); `norow` zaehlt nicht. |
| `kind=RPTTX up len text`                  | Eigener Bericht gesendet. `len` ist die tatsaechliche On-Air-Laenge des Payloads, `text` der Frame-Inhalt wie oben, in Anfuehrungszeichen. Kein Bericht baubar: `len=-1 text=""`.                                                                                                                                                                           |
| `kind=DROP up why=RPT src`                | Neuer `why`-Wert fuer die bestehende `DROP`-Zeile (siehe oben): ein `HN`-Bericht von `src` war fehlerhaft (Parsing, Grammatik), nichts daraus wurde angewendet.                                                                                                                                                                                             |

### `SYM` mit `role=VETO` -- blockierte Annahme

Zusaetzlich zu `HASF`/`ALT`/`COVER` (oben) gibt es die Rolle `VETO`, mit denselben Feldern
(`kind=SYM up msg role=VETO stn ref snr`): eine `--nbrsym`-Annahme, die das Ergebnis der
Stufe-2-Relay-Entscheidung veraendert HAETTE, wurde durch einen vollstaendigen, frischen
`HN`-Bericht von `stn` blockiert. Lesart: "`stn` haette (angenommen) `ref` gehoert, aber der eigene
Bericht von `stn` sagt, dass es das NICHT tut". `VETO` ist das Gegenteil einer angewendeten
Annahme -- `tools/nbrlog.py` zaehlt es deshalb nicht unter "Symmetrie-Annahmen" (Abschnitt 10),
sondern unter "HN-Nachbarschaftsmeldungen" (Abschnitt 11).

`tools/nbrlog.py` fasst die Stufe-3-Zeilen im Bericht unter "HN-Nachbarschaftsmeldungen"
zusammen: empfangene Berichte je Sender (Anzahl, vollstaendig/gekuerzt, Median-`<k>`), angewendete
Kanten je `(src, stn)` mit Median-SNR, `self`-/`norow`-Zaehler, selbst gesendete Berichte (Anzahl,
Median-Laenge), und `VETO`-Zaehler je `(stn, ref)`.

## Beispiel

```text
~1 7920.100 200 D nbr.rec kind=CUT up=132 ntok=4 kept=2 path=OE1AAA-1,OE1BBB-2,OE3CCC-3,DK5EN-93
~1 7920.101 201 D nbr.rec kind=EDGE up=132 src=OE3CCC-3 dst=DK5EN-93 type=T rssi=0 cnt=7 snr=-9
~1 7920.102 202 D nbr.rec kind=ME up=132 src=DK5EN-93 type=T rssi=-91 cnt=41 snr=-11
~1 8100.103 203 D nbr.rec kind=SNAP up=135 call=DK5EN-98 rows=9 maxrows=21 cells=24
~1 8100.104 204 D nbr.rec kind=ROW up=135 idx=0 call=DK5EN-98 flags=1 age=0 hearers=3 verdict=UNK meshneed=NA
~1 8100.105 205 D nbr.rec kind=ROW up=135 idx=1 call=DK5EN-93 flags=5 age=2 hearers=1 verdict=EXCL meshneed=MESH
~1 8100.106 206 D nbr.rec kind=ENDSNAP up=135
~1 8160.107 207 D nbr.rec kind=SYM up=136 msg=1A2B3C4D role=HASF stn=DK5EN-95 ref=DK5EN-93 snr=-10
~1 8160.108 208 D nbr.rec kind=NEED up=136 msg=1A2B3C4D type=T class=B need=00000002 alone=00000000 slot=1 inferred=00000020
~1 8220.109 209 D nbr.rec kind=CANCEL? up=137 msg=1A2B3C4D type=T relayer=DK5EN-93 before=00000006 after=00000000 inferred=00000020
~1 18000.110 210 D nbr.rec kind=RPTTX up=300 len=58 text="R5;N5;DL2JA-2,7;DB0ISM-1,5;DK5EN-98,-8;DB0ED-99,-11;DL2UD-1,-12;"
~1 18900.111 211 D nbr.rec kind=RPT up=315 src=DL2JA-2 stn=DB0ISM-1 snr=6 res=ok
~1 18900.112 212 D nbr.rec kind=RPT up=315 src=DL2JA-2 stn=DK5EN-98 snr=-9 res=self
~1 18900.113 213 D nbr.rec kind=RPT up=315 src=DL2JA-2 stn=OE9ZZZ-9 snr=-14 res=norow
~1 18900.114 214 D nbr.rec kind=RPTSUM up=315 src=DL2JA-2 heard=3 k=3 full=1 applied=1
~1 18960.115 215 D nbr.rec kind=CHECK up=316 rows=9 edges=31 extra=0 missing=0 bad=0 dup_edges=0
~1 18960.116 216 D nbr.rec kind=SYM up=316 msg=2B3C4D5E role=VETO stn=DK5EN-95 ref=DK5EN-93 snr=-11
~1 19020.117 217 D nbr.rec kind=DROP up=317 why=RPT src=OE1XXX-1
```

## Messregeln fuer einen Dauertest

- Das Gateway waehrend des Laufs nicht neu flashen.
- Bench-Knoten ausschalten oder nach jedem Gateway-Neustart `--sendhey` senden.
- Stunden verwerfen, in denen ein Bench-Knoten in mehr als 50 % der `alone`-Masken steht.

## Verlauf: Textformat `[NBR]|KIND|...` (Firmware vor LOG-FORMAT-01)

Aeltere Firmware schreibt dieselben Saetze als `[NBR]|KIND|wert|wert|...`: dieselben `kind`, dieselben
Werte in derselben Reihenfolge wie die Namen oben. Unterschiede in der Schreibweise: Freitext von
`RPTTX` ohne Anfuehrungszeichen, die Werte ohne Namen.

Trennzeichen ist dort `|`, nicht `;`: `printfdeb()` entfernte Semikolons aus dem Format-String,
solange `--debug csv` nicht aktiv war (`src/printfdeb_format.h`).

```text
[NBR]|CUT|132|4|2|OE1AAA-1,OE1BBB-2,OE3CCC-3,DK5EN-93
[NBR]|EDGE|132|OE3CCC-3|DK5EN-93|T|0|7|-9
[NBR]|ME|132|DK5EN-93|T|-91|41|-11
[NBR]|SNAP|135|DK5EN-98|9|21|24
[NBR]|ROW|135|0|DK5EN-98|1|0|3|UNK|NA
[NBR]|ROW|135|1|DK5EN-93|5|2|1|EXCL|MESH
[NBR]|ENDSNAP|135
[NBR]|SYM|136|1A2B3C4D|HASF|DK5EN-95|DK5EN-93|-10
[NBR]|NEED|136|1A2B3C4D|T|B|00000002|00000000|1|00000020
[NBR]|CANCEL?|137|1A2B3C4D|T|DK5EN-93|00000006|00000000|00000020
[NBR]|RPTTX|300|58|R5;N5;DL2JA-2,7;DB0ISM-1,5;DK5EN-98,-8;DB0ED-99,-11;DL2UD-1,-12;
[NBR]|RPT|315|DL2JA-2|DB0ISM-1|6|ok
[NBR]|RPT|315|DL2JA-2|DK5EN-98|-9|self
[NBR]|RPT|315|DL2JA-2|OE9ZZZ-9|-14|norow
[NBR]|RPTSUM|315|DL2JA-2|3|3|1|1
[NBR]|CHECK|316|9|31|0|0|0|0
[NBR]|SYM|316|2B3C4D5E|VETO|DK5EN-95|DK5EN-93|-11
[NBR]|DROP|317|RPT|OE1XXX-1
```

Aeltere Mitschnitte ohne `snr` (bei `EDGE`/`ME`) und ohne `inferred` (bei `NEED`/`CANCEL?`/
`CANCEL`) bleiben gueltig -- siehe die Ruckwaertskompatibilitaets-Hinweise oben je Feld. `RPT`,
`RPTSUM`, `RPTTX`, `DROP` mit `why=RPT` und `SYM` mit `role=VETO` (Stufe 3) fehlen in jedem Mitschnitt vor dieser
Aenderung vollstaendig -- kein Feld, keine Zeile, kein Ersatz.

`<snr>` bei `EDGE` und `ME` war dort ein nachtraeglich angehaengtes Feld; `tools/nbrlog.py`,
`tools/nbrsnap.py` und `tools/nbrrelay.py` lesen beide Feldzahlen (mit und ohne). Text-`EDGE` aus
einem alten Lauf filtern:

```sh
grep -vE '\[NBR\]\|EDGE\|[^|]*\|[^|]*\|[^|]*\|T\|' alt.log > alt-ohne-text.log
```
