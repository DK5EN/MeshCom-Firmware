# NTP-Timing: Takt, Wiederholung, Zeit vom Telefon

Stand 2026-12-25.

Ein Knoten mit IP-Adresse fragt alle **15 Minuten** einen Zeitserver. Bleibt die Antwort aus, folgen Versuche nach
5 s, ab dem dritten Fehlschlag alle 60 s, solange der Server nicht antwortet. Ohne IP-Adresse geht kein Paket raus.

## Takt

Der Takt kommt aus den Hauptschleifen (`src/esp32/esp32_main.cpp`, `src/nrf52/nrf52_main.cpp`), die alle 15 Minuten
`udpUpdateTimeClient()` rufen. Das stößt sofort eine Anfrage an (`timeClient.requestNow()`). Die im Client
gesetzte Stunde (`setUpdateInterval(3600000)`) wird deshalb nie erreicht.

Die Anfrage blockiert nicht (`src/ntp_async.{h,cpp}`, eine Klasse für beide Plattformen). Die Antwort liest der
UDP-Empfang: im Gateway-Betrieb mit dem übrigen Verkehr, sonst allein für die Uhr (`ntpHarvestUDP()` auf dem ESP32,
`NrfETH::harvestNTP()` auf dem nRF52).

## Wiederholung

| Fall                                | Nächster Versuch                |
| ----------------------------------- | ------------------------------- |
| keine Antwort innerhalb 2,5 s       | nach 5 s                        |
| ab dem dritten Fehlschlag           | nach 60 s, fest, nicht wachsend |
| Antwort "Kiss-of-Death" (Stratum 0) | zählt als Fehlschlag, nach 60 s |

Ein nicht erreichbarer Server erzeugt also dauerhaft eine Anfrage je Minute.

## `--ntpsync`

Nur in INSTRUMENT-Builds. Stößt eine Anfrage sofort an und wartet nicht auf die Antwort; das Ergebnis erscheint in
den `[NTP]`-Zeilen. Antworten des Befehls selbst:

- `[NTPSYNC];err;no IP address`
- `[NTPSYNC];busy;request already in flight` (eine Anfrage läuft schon, höchstens 2,5 s)

## Zeit vom Telefon

- **Beim Verbinden:** die App schickt ihre Uhrzeit mit (Rahmen `0x20`, `src/phone_commands.cpp`). Der Knoten stellt
  damit seine Uhr, auf Boards mit eingeschalteter RTC auch den RTC-Chip. Ein Datum vor dem Baujahr der Firmware oder
  mit ungültigen Feldern wird verworfen.
- **Gateway über das Telefon** (`--gwphone`, `src/phone_gw.cpp`): solange der Server über die App erreicht wird,
  fragt der Knoten alle 10 Minuten einen Zeitserver über den eigenen Netzweg. Kommt eine Antwort, ist dieser Weg wieder da
  und der Knoten nutzt ihn wieder. Hält die Verbindung dann nicht, wächst der Abstand bis auf 60 Minuten (`src/phone_gw_core.h`).
