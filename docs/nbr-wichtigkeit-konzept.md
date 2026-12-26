# Nachbarschaftsmatrix, Stufe 2: die Weiterleitungsentscheidung

**Status:** umgesetzt und seit `v4.40a.10.28` in jedem Release-Build fest eingeschaltet
(`--nbrrelay on`, `--nbrsym on`, siehe [production-locked-settings.md](production-locked-settings.md)).
Diese Datei beschreibt, wie ein Knoten je Frame entscheidet, ob und wann er weiterleitet.
Logzeilen: [nbr-logformat.md](nbr-logformat.md). Code: `src/nbr_matrix.{h,cpp}`
(`nbrRelayNeed()`, `nbrCopyMask()`), `src/txring_functions.cpp` (Backoff je Fall),
`src/lora_functions.cpp` (Einreihen und Abbruch).

## 1. Ziel

Weniger redundante Weiterleitungen, ohne eine Zustellung zu verlieren. Die Abschnittsnummern 4 und 5
stammen aus der Entwurfsfassung; Kommentare im Code verweisen darauf.

## 2. Befund aus dem Feld

Der Feldlauf auf DK5EN-98 (22.09.2026) hat zwei Dinge gezeigt:

- **Jeder Frame lag mehrfach in der Luft,** im Median mit zwei fremden Wiederholungen.
- **Jeder Empfang setzt den CSMA-Backoff neu auf.** Jeder während der Wartezeit gehörte Frame kostet
  rund 6 bis 9 s. Der Knoten, der am meisten hört und am meisten versorgt, sendete deshalb am
  spätesten (Median 109 s). Eine Reihenfolge in Slots von wenigen hundert Millisekunden kann das
  nicht heilen, eine Begrenzung des Neustarts schon.

Überall gilt dieselbe Fehlrichtung: fehlt der Matrix Wissen, fällt der Knoten auf das normale
Fluten zurück. Nichts wird auf Verdacht unterdrückt.

## 4. Begriffe

Alle Mengen kommen aus der Matrix. `cell[X][Y]` heißt "Y hat X gehört". Frisch heißt jünger als
`NBR_WINDOW_MIN` (720 min).

| Begriff          | Bedeutung                                                                                       |
| ---------------- | ----------------------------------------------------------------------------------------------- |
| Direkt(X)        | ich höre X                                                                                      |
| HörtMich(X)      | X hat mich gehört (sichtbar nur, wenn X meine Frames wiederholt)                                |
| Abhängige D      | alle X, für die Direkt oder HörtMich gilt, ohne mich und ohne Gateways (Abschnitt 5.4)          |
| Hat den Frame(X) | X steht im Pfad oder hat einen Pfadteilnehmer frisch und mit ausreichendem Anteil gehört        |
| Bedarf(F)        | die Abhängigen, die den Frame F noch nicht haben können                                         |
| Allein(F)        | die aus Bedarf(F), für die kein anderer direkter Nachbar mit dem Frame in Frage kommt           |
| Fall A           | Allein(F) nicht leer: Weiterleitung mit Vorrang, nie Abbruch                                    |
| Fall B           | Allein(F) leer: Weiterleitung mit Nachrang, Abbruch, sobald Wiederholungen den Bedarf decken    |
| Kein Wissen      | Pfad ungültig oder keine abhängige Zeile (z.B. leere Matrix nach dem Start): normales Verhalten |

"Mit ausreichendem Anteil": die Kante zählt erst, wenn ihr Zähler mindestens `NBR_SHARE_PCT`
(10 %) des stärksten direkten Hörers erreicht. Ein einzelner Zufallsempfang nimmt so keinen Bedarf
weg.

**Symmetrie-Annahme** (`--nbrsym on`): fehlt "X hat M gehört", gilt ersatzweise "M hat X gehört"
mit SNR mindestens -16 dB (`LORA_SNR_STABLE_MIN_DB`). Eine beobachtete Kante gewinnt immer. Ein
gültiger Nachbarschaftsbericht (HN) von X, in dem M fehlt, verhindert die Annahme. Jede Annahme
wird als `kind=SYM` geloggt. Es wird nicht gegen Endstufen gerechnet; der beobachtete SNR gilt, wie
er ist.

**Grenze:** ein Knoten, der mich hört, den ich nie höre und der nie etwas wiederholt, steht in
keiner Matrix. Nur ein Rundruf mit Nachbarliste würde diese Lücke schließen.

## 5. Die Sendeentscheidung

### 5.1 Beim Einreihen der Weiterleitung

Bedarf und Allein werden aus dem Pfad berechnet, **wie er empfangen wurde** (vor dem Anhängen des
eigenen Rufzeichens), und als Masken am Sendering-Slot gespeichert. Nur Weiterleitungen bekommen
diese Masken; ACK-Weiterleitungen und eigene Sendungen nie. Mit `--nbrrelay count` wird gerechnet
und gezählt, ohne das Funkverhalten zu ändern.

| Fall    | Wartezeit (`src/configuration_global.h`, `NBR_RELAY_*`)                                                               |
| ------- | --------------------------------------------------------------------------------------------------------------------- |
| A       | Basis 3500 ms, Jitter-Slots 0 bis 2. Nach 8 s im Ring nur noch 150 ms Schutzabstand, dann Kanalprüfung (CAD)          |
| B       | einmalige Sperre von 20 s ab Einreihen, Slots 7 bis 9, normale Basis der Prioritätsklasse. Nach 60 s wie A (Kurzwert) |
| B, Text | normale Basis und Slots (Menschen warten darauf), Abbruch trotzdem möglich                                            |

### 5.2 Beim Mithören

Nur eine **fremde Wiederholung** (Pfad mit mindestens zwei Rufzeichen, letzter Hop nicht ich)
zählt. Die Hörer des Wiederholers und der Wiederholer selbst werden aus dem Bedarf des Slots
gestrichen. Ist er leer und ist es Fall B, wird die Weiterleitung abgebrochen (`kind=CANCEL`). Fall A
wird nie abgebrochen (`kind=REFUSE`).

Der Abbruch ist damit deckungsbasiert, nicht zählbasiert: er braucht keine Mindestzahl an Duplikaten
und kein Zufallselement, und er darf sich auf beobachtete, gemeldete und angenommene Deckung
stützen. Ein Knoten mit dieser Firmware braucht keinen Partner mit derselben Version; er bricht auch
gegen die Wiederholungen alter Firmware ab.

Einen Rang oder eine Wahl braucht die Entscheidung nicht: jeder Knoten rechnet nur seine eigene
Bedarfsmenge. Wer viele allein versorgt, ist Fall A und sendet zuerst.

### 5.4 Gateways

Gateways werden aus den Abhängigen gestrichen: der Server liefert ihnen die Frames. Das
Gateway-Kennzeichen kommt von einem HEY an `HG`, wird von einem HEY an `H` sofort gelöscht und
verfällt `NBR_GW_HOLD_MIN` (90 min) nach dem letzten `HG`. Ein Gateway, dessen Server seit 65 s
schweigt, meldet sofort `H` und mit der ersten Antwort wieder `HG`, mit mindestens 5 min zwischen zwei
Wechseln. Texte an die Gruppe 9 verteilt der Server nicht; dort bleibt ein Nachbar-Gateway abhängig. Bei
einem vom Server eingespeisten Frame zählen andere Gateways als versorgt, ihre Hörer aber erst nach
deren Aussendung.

## 6. Entscheidungen, die weiter gelten

- **Eigenrauschen verzögert die Weiterleitung** (`src/relay_noise.h`): etwa 1,5 s je 10 dB Rauschen
  über -118 dBm, höchstens 4,5 s. Schätzwert ist der Median der letzten 16 Messungen. Abschaltbar mit
  `--relaynoise off`, Standard an.

- `count` ändert kein Funkverhalten; `on` schaltet Abbruch und Backoff je Fall.
- Das eigene Rufzeichen als Ziel eines Pfadpaars zählt nicht als "ich habe gehört": nur ein echter
  Empfang schreibt das. Sonst würden Gateways Absender vom Server als direkte Nachbarn führen.
- Den HN-Bericht sendet seit 2026-12-17 jeder Knoten, auch Relay und Gateway (siehe
  [nbr-logformat.md](nbr-logformat.md)).
- Tabellengrößen sind je Chipfamilie eine Konstante unter `#ifndef`
  (`src/configuration_global.h`): Zeilen und Kanten 128/512 (große Familie), 64/256 (klassischer
  ESP32), 32/128 (kleinste).
- Die Nachbarzahl auf Funk ist höchstens 99 (`NBR_NCNT_AIR_MAX`), symmetrisch definiert. Web und
  Konsole zeigen den ungekappten Wert.
- Die Nachbarschaftsmeldung an die Telefon-App bleibt bei 245 Byte; ist der Rahmen zu lang, fallen
  zuerst die neuen Felder weg.

### Bit-Belegung in `node_sset4`

| Schalter                          | Bit    |
| --------------------------------- | ------ |
| `--nbrdebug`                      | 0x0400 |
| `--nbrrelay` count                | 0x0800 |
| `--nbrrelay` on (zusätzlich)      | 0x1000 |
| `--nbrsym off` (Bit gesetzt: aus) | 0x2000 |

0x0010 bis 0x0080 gehören KISS/TCP. Vor dem 25.09.2026 lagen die Matrix-Bits dort;
`nbr_sset4_migrate_legacy_bits()` (`src/settings_sanitize.h`) verschiebt sie beim Laden einmalig.

## 7. Verworfen, und warum

| Idee                                          | Grund                                                                                                                                                               |
| --------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Reihenfolge nach Netzwichtigkeit (Summe 1/NC) | die gemeldete Nachbarzahl liegt um bis zum Faktor 10 daneben, und der Neustart der Wartezeit übertönt jede Slot-Reihenfolge                                         |
| MPR (ausgewählte Weiterleiter wie in OLSR)    | entscheidet auf Strecken, die niemand gesehen hat. Auf echten, teils einseitigen Strecken erreicht MPR 6 bis 11 % der Stationen nicht mehr, die das Fluten erreicht |
| festes Backbone                               | braucht Planung und eigene Funkebene; nur Ideenstand ([mesh-evolution-concept-20261021.md](mesh-evolution-concept-20261021.md))                                     |
| eigenes HEY-Ziel "ich bin wichtig"            | jede heutige Firmware verwirft den ganzen Frame beim Dekodieren                                                                                                     |
| Zusatzfelder in der HEY-Nutzlast              | Parser in Firmware und Server lesen die Kette positionsgebunden                                                                                                     |
| Kennbit im Frame-Kopfbyte                     | alle acht Bits belegt                                                                                                                                               |

Beleg zur Richtung: in der Simulation einer Region (meshmap-Daten vom 11.12.2026) war nur bei 51 %
der Strecken beide Richtungen gesehen worden.

## 8. Feldgeschichte

- Frühe `v4.40a`-Builds lieferten `--nbrrelay` ausgeschaltet. Bergstandorte, die sehr viele Nachbarn
  hören, bekamen Probleme (volle Warteschlange, minutenlang keine Sendung).
- Seit `v4.40a.10.28` ist es fest ein und nicht abschaltbar. Die Ergebnisse im Feld sind seitdem gut.
