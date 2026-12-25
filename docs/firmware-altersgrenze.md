# Warum MeshCom-Firmware nach 12 Monaten ein Update verlangt

**Ein Knoten mit veralteter Firmware belegt die gemeinsame Frequenz weiter, auch wenn sich niemand mehr um ihn kümmert. Darum stellt neue Firmware 365 Tage nach ihrem Build-Datum Senden und Empfang über LoRa ein, bis sie aktualisiert wird.**

- **Stand:** 24.12.2026
- **Gilt für:** offizielle Firmware ab `v4.41a.12.20`, im Fork ab `v4.41a.12.19`. Testversionen aus dem Dev-Kanal laufen nach 90 Tagen ab.
- **Code:** `src/fw_expiry.h`, `src/fw_expiry_runtime.cpp`

> [!IMPORTANT]
> **Was Betreiber tun müssen:** einmal in 12 Monaten aktualisieren. In den letzten 30 Tagen zeigt der Knoten eine Warnung.

## Kernfakten

- **Alte Knoten:** 339 von 1.981 meldenden Knoten (17 %) laufen auf einem Stand vor 4.40, davon 127 ohne Kanalprüfung vor dem Senden.
- **Am Berg ist der Anteil höher:** Fünf Bergknoten in Ostösterreich hörten 23 bis 28 % ihrer Stationen mit einem Stand vor 4.40.
- **Wenige belegen viel:** 9 bis 10 % der gehörten Stationen senden ohne Kanalprüfung. Sie machen an diesen Bergknoten 17 bis 24 % der gehörten Sendezeit aus.
- **Stürme:** In 30 Tagen zählte die Karte 49 Sendestürme von 41 Knoten, fast alle Gateways, mit zusammen 179.445 Frames. Kein bekannter Stand war 4.40a oder neuer.
- **Nur LoRa stoppt:** Weboberfläche, Bluetooth und Update arbeiten weiter. Jeder neue Build startet die Frist neu.
- **Vorübergehend:** Ist MeshCom 5 eingeführt und das Funkformat stabil, kann die Grenze wieder entfallen.

## Das Problem: Von außen lässt sich ein alter Knoten nicht abschalten

MeshCom teilt sich eine Frequenz. Was ein Knoten sendet, fehlt allen anderen in Reichweite an Sendezeit.

- **Abweisen hilft nur dem Empfänger.** Firmware seit Mai 2026 verwirft Frames von Ständen vor 4.35a. Der alte Knoten erfährt davon nichts und sendet weiter.
- **Das ist im Feld zu sehen.** Alle fünf Bergknoten hörten Ende Oktober noch Stationen mit 4.34 oder älter.
- **Alte Knoten bleiben alt.** Das offizielle Release v4.40a vom 02.10.2026 erreichte bis 30.11.2026 rund 78 % der meldenden Knoten. Der Rest folgt nur langsam.

Eine Grenze wirkt deshalb nur, wenn sie im Knoten selbst sitzt und auch das Senden beendet.

## Was alte Firmware im Netz anrichtet

### Senden ohne Hinhören

Firmware vor 4.35p prüft nicht, ob der Kanal frei ist. Diese Prüfung heißt CAD (Channel Activity Detection). Ohne sie sendet ein Knoten in laufende Pakete hinein, und beide Pakete können verloren gehen.

| Messung an Bergknoten              | Gehörte Stationen ohne CAD | Anteil am Empfang |
| ---------------------------------- | -------------------------- | ----------------- |
| September 2026, drei Knoten        | 32 von 125 (26 %)          | 40 bis 43 %       |
| 30.10. bis 01.11.2026, fünf Knoten | 9 bis 10 %                 | 16 bis 26 %       |

- **Alte Knoten senden häufiger:** Eine Station ohne CAD kam im November auf 1,7- bis 3,3-mal so viele verschiedene Meldungen wie eine Station mit CAD.
- **Die Updates wirken:** Der Anteil ist in zwei Monaten deutlich gesunken.
- **Der Rest wiegt schwer:** Der Kanal war an diesen Bergknoten im Mittel zu 17 bis 29 % belegt, in der Spitze zu 69 bis 91 %.

### Stürme nach 49,7 Tagen

- **Ursache:** Der Millisekunden-Zähler läuft nach 49,7 Tagen über. Firmware vor dem 27.08.2026 rechnet dann falsch und sendet HEY-Frames ohne Pause.
- **Ausmaß:** 49 Stürme an 22 von 30 Tagen (24.11. bis 23.12.2026), am 13.12.2026 allein zehn. Bei 14 Stürmen lag die Spitze über 1.000 Frames pro Minute, im Höchstfall bei 1.307 von einem einzigen Gateway. Normal ist ein HEY alle 15 Minuten.
- **Stände:** 38 Stürme kamen von 4.35p, zehn von älteren Ständen, bei einem ist der Stand unbekannt.
- **Zuordnung:** 47 der 49 Stürme passen im Zeitmuster zum Zählerüberlauf. Das ist eine Schätzung der Karte, weil Knoten ihre Laufzeit nicht senden.

### Instabile Stromversorgung

Zu Unterspannung gibt es mehrere Fehlermeldungen aus dem Feld, etwa Knoten, die nach leerem Akku nicht von selbst starten, oder beschädigte Einstellungen (offizielles Repo, Issues #661, #910, #940, #962, #1053). Korrekturen dafür erreichen nur Knoten, die aktualisiert werden. Wie viele Knoten betroffen sind, haben wir nicht gemessen.

## Warum gerade jetzt: MeshCom 5

- **Weniger Sendezeit:** Das neue Funkformat braucht im Prototyp im Mittel 55,5 % der heutigen Sendezeit je Frame. So kann das Netz wachsen, ohne dass der Kanal zuläuft.
- **Der Übergang kostet zuerst:** Geplant sind 12 bis 18 Monate, in denen beide Formate gesendet werden. Das erhöht die Last vorübergehend.
- **Alte Firmware versteht das neue Format nicht.** Solange sie aktiv ist, lässt sich das alte Format nicht abschalten. Die Altersgrenze macht den Umstieg planbar.

## Warum 12 Monate, und warum 90 Tage für Testversionen

- **12 Monate:** Ein Update im Jahr ist zumutbar, auch für schwer erreichbare Standorte. Die Frist passt zur geplanten Übergangszeit.
- **90 Tage im Dev-Kanal:** Testversionen können Fehler enthalten, die erst im Betrieb auffallen. Solche Stände sollen von selbst aus dem Netz verschwinden.

## So arbeitet die Grenze

1. Die Frist beginnt mit dem Build-Datum der Firmware.
2. Das Alter zählt nur mit einer verlässlichen Uhrzeit aus GPS oder NTP. Ein Uhrenchip zählt, wenn er zuletzt von dort gestellt wurde.
3. Zeitpakete über Funk, die App und eine Eingabe von Hand zählen nicht. Niemand kann einen fremden Knoten über Funk ablaufen lassen.
4. In den letzten 30 Tagen erscheint „FW expires in N d - update“.
5. Danach stoppen Senden und Empfang über LoRa. Eine aktuelle Firmware hebt das sofort auf.

## Einwände

**„Im Katastrophenfall darf kein Knoten ausfallen.“**

- Das ist der wichtigste Einwand. Wer Notfunk plant, muss seine Knoten vorher warten, und die Altersgrenze gehört in diesen Wartungsplan.
- Kein Knoten fällt überraschend aus, die Warnung kommt 30 Tage vorher.
- Ohne GPS, Internet und Uhrenchip altert ein Knoten nicht weiter. Mit GPS oder Uhrenchip altert er auch ohne Internet.
- Ein Update geht ohne Internet über USB, wenn die Firmware-Datei vorher gespeichert wurde. Sie gehört deshalb in jede Notfunk-Ausrüstung.
- Ein überlasteter Kanal schadet dem Notfunk ebenfalls, und zwar allen Teilnehmern zugleich.

**„Was passiert, wenn das Projekt endet?“**

- Die Quellen sind offen. Wer sie neu übersetzt, bekommt eine neue Frist, ohne den Code zu ändern.
- Die Frist steht an einer Stelle, `FW_EXPIRY_DAYS` in `src/fw_expiry.h`.

**„Das ist Bevormundung.“**

- Die Grenze schränkt den Betreiber ein. Sie ist trotzdem vertretbar, weil die Folgen eines alten Knotens alle anderen tragen.
- Sie ist angekündigt, begründet, im Code sichtbar und mit einem Update erledigt.

## Grenzen dieser Stellungnahme

- **Heutige Altgeräte trifft die Grenze nicht.** Sie steckt erst in Firmware ab Mitte Dezember 2026. Mindestens 1.152 der 1.981 meldenden Knoten (58 %) haben sie noch nicht. Sie verhindert, dass die nächste Generation von Altgeräten entsteht.
- **Nicht jeder Knoten altert.** Ohne GPS, NTP und Uhrenchip läuft die Frist nicht weiter.
- **Zählung nach Absender:** Die Bergmessung ordnet die Firmware dem Ursprung eines Frames zu, nicht dem letzten Relay.
- **CRC-Fehler zeigen noch kein klares Bild:** ESP32-Geräte wie der Heltec V3 geben den Inhalt defekter Pakete aus. In drei großen Mitschnitten war das Rufzeichen in 55 bis 71 % dieser Pakete noch lesbar.
  - An einem Standort waren 51 % der Pakete defekt, die zuletzt ein Knoten ohne CAD gesendet hatte, gegenüber 44 % bei 4.40 und neuer. An einem zweiten war es umgekehrt, 4 % gegenüber 12 %.
  - Das lesbare Rufzeichen nennt das beschädigte Paket. Wer hineingesendet hat, steht dort nicht. Entfernung und Signalstärke wirken ebenfalls mit.
  - Die RAK-Bergknoten geben den Inhalt nicht aus. Dort lagen die Empfangsfehler zwischen 7 und 32 %, ohne Zuordnung zu einem Absender.
- **Kollisionen nicht gezählt:** Wir messen den Anteil der Sender ohne Kanalprüfung, nicht die Pakete, die dadurch verloren gehen.
- **Karte sieht nicht alles:** Knoten, die kein Gateway erreicht, und Stände vor 4.35a fehlen in der Kartenstatistik.

<details>
<summary>Quellen und Rechenwege</summary>

- **Firmware-Verteilung:** `meshmap.oevsv.at/api/v2/fleet/firmware`, abgerufen am 24.12.2026. 4.41a: 829, 4.40a: 813, 4.35p: 190, 4.35s bis 4.35v: 22, 4.35a bis 4.35o: 127.
- **Gateways:** `meshmap.oevsv.at/gateways`, 24.12.2026. 170 von 943 angemeldeten Gateways (18 %) laufen auf einem Stand vor 4.40, 60 davon ohne CAD.
- **Stürme:** `meshmap.oevsv.at/api/v2/ratewatch?days=30`, abgerufen am 24.12.2026. Als Sturm gilt eine Spitze ab 20 eigenen Frames pro Minute.
- **Bergmessung November:** `docs/log-reports/2026-11-01-24h/`, Mitschnitte von 11 bis 25 Stunden je Knoten. Anteil vor 4.40 je Knoten: 49 von 209, 52 von 209, 47 von 169, 56 von 215, 53 von 214.
- **Meldungen je Station:** Anteil der Stationen ohne CAD an den verschiedenen Meldungen 15,8 bis 24,7 %, geteilt durch ihre Anzahl und verglichen mit den übrigen Stationen.
- **Bergmessung September:** `docs/archive/report-2026-09-02-oe3-bergknoten.htm`, Frage 7.
- **CRC-Auswertung:** Zeilen `CRC_PAYLOAD` aus zwei Mitschnitten vom 31.10.2026 (1.903 und 4.945 defekte Pakete) und einem vom 26.08.2026 (714). Verglichen wird der letzte Sender im Pfad, sofern er im selben Mitschnitt auch fehlerfrei gehört wurde.
- **Zählerüberlauf:** `docs/hey-storm-2026-10-17.md`, Korrektur im Commit `0cac4aea` vom 27.08.2026.
- **MeshCom 5:** `docs/architecture/12-mc5-protokoll.md`, Verbreitung von v4.40a ebenda.

</details>
