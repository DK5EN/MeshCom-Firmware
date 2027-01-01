# Konsola, czas i ustawienia

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · stan na 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do [rozdziału 3, Pierwsza konfiguracja](../USER_MANUAL.md#3-pierwsza-konfiguracja).

## Jak zachowuje się konsola

- **Automatyczne ponowne uruchomienie:** po `--setcall`, `--setctry` i `--setnet` węzeł sam uruchamia się ponownie po 5 do 15 sekundach. Po `--setssid` i `--setpwd` robi to tylko wtedy, gdy ustawione są i nazwa sieci, i hasło, albo gdy oba są puste; dla otwartego WiFi wpisz więc `--reboot`. Przy `--setcall` i `--setnet` tego nie zapowiada. T-Deck i T-Deck Plus nie uruchamiają się ponownie same: wpisz tam `--reboot`. `--info` pokazuje `REBOOT pending in N s`. Jeśli wkleisz wiele wierszy naraz, zobaczysz kilka ponownych uruchomień; to nie jest pętla restartów ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Pominięte polecenia:** jeśli węzeł akurat nadaje przez LoRa, polecenie z konsoli USB przepada. Komunikat brzmi `command dropped while LoRa was transmitting`. Powtórz wtedy polecenie ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Nieprawidłowe wartości** są odrzucane z podaniem powodu, także w aplikacji. Zostaje stara wartość ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Myślnik zamiast `--`:** klawiatury telefonów często zamieniają dwa łączniki w jeden długi myślnik. Firmware rozpoznaje to na początku wiersza ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- **Otwarcie konsoli USB** uruchamia niektóre płytki ponownie, na przykład Heltec V3.
- **Własne transmisje:** `--sendpos`, `--sendtele`, `--sendtrack` i `--sendhey` nadają najwyżej co 30 sekund ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

## Znak wywoławczy

- Znak jest zapisywany tak, jak go wpiszesz. Zera wiodące w SSID są usuwane: `-01` zmienia się w `-1`, `-0` znika całkowicie ([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149)). Każdy węzeł potrzebuje własnego SSID, na przykład `-1`.
- Ponowne ustawienie tego samego znaku nie powoduje ponownego uruchomienia ([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165)).
- Znaki z prefiksem kraju, takie jak `SV/OE0XXX`, są odrzucane ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Kraj

- Od [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349) `EU` jest traktowane jak `EU8`. Preambuła ma więc 8 zamiast 32 symboli; częstotliwość, szerokość pasma, współczynnik rozpraszania i współczynnik kodowania pozostają bez zmian.
- Przy `868` i `MAN` firmware sprawdza odstęp od krawędzi pasma i podaje go, gdy odrzuca wartość ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

## Czas

Węzeł pobiera czas z kilku źródeł. Lepsze źródło ma pierwszeństwo:

1. GPS z ważną pozycją
2. NTP przez sieć
3. Aplikacja, układ zegara czasu rzeczywistego
4. Beacony czasu `{CET}` innych węzłów przez radio

- **Beacony czasu** nie cofają już zegara, gdy różne bramki nieco się od siebie różnią. Skok do przodu o więcej niż 10 minut wymaga dwóch zgodnych beaconów ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Własny serwer NTP:** `--setownntp <IP>`, na przykład w sieci HAMNET.
- **Strefa czasowa:** `--settz` samo przełącza między czasem letnim a zimowym. `--utcoff` ustawia stałe przesunięcie i usuwa regułę ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)). Niektóre aplikacje wysyłają `--utcoff` przy synchronizacji czasu. Jeśli latem lub zimą czas przeskakuje o godzinę, sprawdź najpierw to.

## Hasła i prywatność

- `--info` i `--dumpsettings` pokazują hasła w postaci zamaskowanej ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Eksport konfiguracji z interfejsu WWW zawiera je otwartym tekstem.
- `--posprec 0.01`, `0.1`, `1` lub `10` zaokrągla twoją pozycję do tylu minut kątowych. Dotyczy to beaconu, trybu track i pogody w APRS-IS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Jedna minuta kątowa to około 1,9 km w kierunku północ-południe.

## Zapisywanie i przenoszenie ustawień

**Interfejs WWW zapisuje większość ustawień do pliku i wczytuje je z powrotem.** Działa to na płytkach ESP32 i na RAK4631 z Ethernetem.

1. Na stronie „Setup” otwórz kartę „Config backup / restore”.
2. Zapis: „download” pobiera plik `meshcom-<callsign>.json`.
3. Przywracanie: wybierz plik, naciśnij „restore” i potwierdź. Węzeł sprawdza plik, zastępuje swoje ustawienia i uruchamia się ponownie.

- Plik zawiera otwartym tekstem hasła do WiFi, interfejsu WWW i węzła oraz kod Bluetooth. Przechowuj go bezpiecznie i nikomu nie przekazuj.
- **Czego nie ma w pliku** i co po kasowaniu trzeba ustawić od nowa: węzeł magazynujący (`--store…`), lista blokad, brzęczyk (`--beep…`), typ DHT, czujnik UV i wiatru, stacja pogodowa w APRS-IS razem z passcode, `--gpiocontrol`, `--lowbattsleep`, `--lowpower`, `--wifi`, `--ble` oraz wyświetlacz i dźwięki T-Decka. Zanotuj te wartości wcześniej.
- **Przenoszenie na drugi węzeł:** plik zawiera też znak wywoławczy, imię, pozycję i stały adres IP. Nie włączaj pierwszego węzła, dopóki drugi nie ma własnego znaku (`--setcall`) i w razie potrzeby własnego adresu. Potem dostosuj też imię, pozycję i znak ustawiony przez `--setudpcall` (ten używany wobec serwera).
- Najlepiej przenosić ustawienia między identycznymi płytkami z identycznym firmware'em. Jeśli budowa pliku nie pasuje do firmware'u albo jakaś wartość nie pasuje do płytki, węzeł go odrzuca.
- T114, T-Echo, Faketec i RAK4631 bez Ethernetu nie mają interfejsu WWW. Tam zanotuj ustawienia.

## Kasowanie wszystkiego

Od [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453) `--cleanflash` naprawdę usuwa wszystkie ustawienia, razem z danymi WiFi i hasłami. Zostają tylko liczniki wiadomości. Potem konfiguracja zaczyna się od nowa w [rozdziale 3](../USER_MANUAL.md#ustawienia-podstawowe).

---

← [Aktualizowanie firmware'u](01-firmware-update.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Wiadomości, doręczanie i węzły magazynujące](03-messages-and-store-node.md) →
