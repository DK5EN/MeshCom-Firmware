# Urządzenia, wyświetlacz i oszczędzanie energii

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · Stan na: 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do części [Przycisk na urządzeniu](../USER_MANUAL.md#przycisk-na-urządzeniu), [Akumulator i oszczędzanie energii](../USER_MANUAL.md#akumulator-i-oszczędzanie-energii) i [Brzęczyk](../USER_MANUAL.md#brzęczyk).

## Oszczędzanie energii

Od [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453) każdy odbiornik energii ma własny przełącznik, który działa także po ponownym uruchomieniu.

| Polecenie | Działanie |
| --- | --- |
| `--wifi off` | WiFi wyłączone, a z nim interfejs WWW i bramka |
| `--ble off` | Bluetooth wyłączony, działa jeszcze przez 5 minut po każdym uruchomieniu |
| `--gps off` | GPS wyłączony |
| `--display off` | wyświetlacz wyłączony, nie tylko ciemny |
| `--msgwake off` | wiadomości nie wybudzają wyświetlacza |
| `--lowpower on` | procesor na 80 MHz (ESP32, nie T-Deck i T-Deck Plus) |

- Jeśli nie zostałby żaden dostęp, węzeł prosi o potwierdzenie, na przykład `--ble off confirm`.
- Heltec V3, Wireless Stick V3, Wireless Paper, T-Beam (nie Supreme, nie 1W), LoRa32 V2.1 i E22-S3 przy `--lowpower on` dodatkowo śpią między pakietami. WiFi i GPS muszą być wtedy wyłączone, na starszym ESP32 także Bluetooth. Uśpieniu przeszkadza też połączona aplikacja, anemometr lub urządzenie SoftSer. `--lowpower` pokazuje, co w tej chwili przeszkadza.
- RAK4631, T114, T-Echo i Faketec śpią same z siebie; `--lowpower` nie ma tam żadnej funkcji.

Węzeł pośredni na akumulatorze, na przykład z Heltec V3:

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## Akumulator

- **Błędne wskazanie:** Jeśli nie zgadza się napięcie, pomaga `--batt factor`; jeśli tylko procenty, `--maxv`.
- `--batt factor` działa na E22, ESP32 LoRa-APRS z E22, EoRa-S3, T3 S3, LoRa32 V2.1, E213, Wireless Paper, T-Beam 1W, T-Deck i T-Deck Plus, na innych płytkach nie. Nowy współczynnik = stary współczynnik × napięcie zmierzone miernikiem ÷ napięcie wyświetlane; stary pokazuje `--info` w wierszu `BATTERY PIN`. Na T-Beam 1W zależy od niego też ochrona przed głębokim rozładowaniem i ograniczenie mocy: zmieniaj tam współczynnik tylko po pomiarze.
- `--maxv` to napięcie przy 100 %. Na T-Beam 1W z dwoma ogniwami jest to 8,1 V. Jeśli stale pokazuje „USB” zamiast akumulatora, ustaw `--maxv 8.1` ([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152)).
- T-Beam i T-Beam Supreme (nie 1W) pokazują, czy akumulator się ładuje, jest pełny, czy się rozładowuje. T-Beam v1.1 mierzy też prąd ([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250)).
- Bez wykrytego akumulatora węzeł nie wysyła stanu naładowania ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115)).
- **T-Beam 1W:** Fabrycznie węzeł przechodzi w głębokie uśpienie, gdy akumulator przez 60 sekund ma poniżej 6,9 V. Warunek: od startu musiało być raz zmierzone co najmniej 7,2 V. Co 10 minut sprawdza napięcie i od 7,2 V uruchamia się znowu. `--lowbattsleep off` wyłącza tę funkcję.

## Głębokie uśpienie

`--deepsleep` wyłącza radio, wyświetlacz i Bluetooth. Na niektórych płytkach działa to też długim naciśnięciem przycisku, patrz [Przycisk na urządzeniu](../USER_MANUAL.md#przycisk-na-urządzeniu). Węzeł nie budzi się sam: naciśnij przycisk lub reset. T-Beam przechodzi w głębokie uśpienie po naciśnięciu przez 3 sekundy ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Zasilanie słoneczne

Na węzeł słoneczny najlepiej wybrać RAK4631 bez wyświetlacza, GPS i modułu Ethernet: śpi między pakietami bez żadnych ustawień (tak samo T114, T-Echo i Faketec).

- Spośród płytek ESP32 wybierz taką, która potrafi [spać między pakietami](#oszczędzanie-energii).
- T-Beam 1W się nie nadaje: na sam odbiór pobierał około 250 mA przy 7,2 V (stan na 12/2026).
- Dobierz akumulator i panel na kilka pochmurnych dni, a nie na jeden słoneczny. Pobór prądu kompletnych węzłów z tym firmware'em nie został w pełni zmierzony.
- Ogniw litowych nie wolno ładować poniżej 0 °C; użyj regulatora ładowania, który blokuje ładowanie na mrozie, albo ogniwa, którego karta katalogowa wyraźnie dopuszcza ładowanie poniżej 0 °C.
- Pomyśl o tym przed montażem: płytkę nRF52 można zaktualizować tylko na miejscu przez USB lub Bluetooth, patrz też [Zdalne zarządzanie przez radio](05-network-and-gateway.md#zdalne-zarządzanie-przez-radio).

## Zasilanie

Akumulator na złączu akumulatora i jednocześnie kabel USB to żaden problem, tak właśnie ładuje się akumulator. Poza tym podłączaj zawsze tylko jedno źródło zasilania.

- **Pin 5V** (na przykład LoRa32 V2.1 lub Heltec V3): możesz tu podać 5 V, ale nigdy przy podłączonym kablu USB. Na LoRa32 V2.1 (T3 V1.6) odłącz najpierw także akumulator, inaczej 5 V może trafić na ogniwo bez regulacji. Pin 3V3 to wyjście dla czujników.
- **Ponowne uruchomienia tylko przy pracy z akumulatora** wskazują na zasilanie: wypróbuj inny akumulator, sprawdź złącze i kabel, a na próbę zmniejsz moc nadawania, na przykład przez `--txpower 10`. Na płytkach ESP32 `--info` podaje powód ostatniego uruchomienia (`RESET_REASON`); `BROWNOUT` oznacza zbyt niskie napięcie. Przy pracy z akumulatora możesz to zrobić przez [konsolę sieciową](05-network-and-gateway.md#konsola-sieciowa).
- Ustawienia zostają zachowane bez prądu. Jeśli prąd całkiem zanikł, węzeł uruchamia się sam, gdy wróci.

## Heltec T114

| Naciśnięcie | Strona |
| --- | --- |
| 1. | nieprzeczytane wiadomości bezpośrednie, jeśli są |
| kolejne | wiadomości, stan, GPS z widokiem nieba, ostatnio odebrane pozycje, pogoda |

- Przechowywanych jest 6 ostatnich wiadomości bezpośrednich. `DM2` w wierszu stanu oznacza: dwie nieprzeczytane ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- Lista 8 ostatnich pozycji pokazuje odległość i wartości pomiarowe, o ile były wysłane ([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322)).
- `--theme dark` przełącza na tryb ciemny ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Przy `--display off` wyświetlacz gaśnie od razu. Przycisk lub wiadomość wybudza go na 30 sekund, z czego ostatnie 15 jest przyciemnione ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- Wyłączony ekran naprawdę śpi od [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392).
- Dodanie brzęczyka piezo: [t114-beeper.md](../../../t114-beeper.md).

## T-Deck i T-Deck Plus

| Klawisze | Funkcja |
| --- | --- |
| SYM+K | blokada klawiatury |
| SYM+B | jasność |
| SYM+M | włączenie lub wyłączenie dźwięku |
| SYM+L | włączenie lub wyłączenie stałego podświetlenia |
| SYM+I, SYM+O | powiększenie, pomniejszenie mapy |

Klawisze działają w każdej zakładce oprócz pisania wiadomości i zakładki Setup. T-Deck Pro używa ALT+K do blokady klawiatury i ALT+L do podświetlenia.

- **Ekran:** po 30 sekundach sam gaśnie, chyba że włączone jest stałe podświetlenie. Ikona oka u góry ekranu włącza lub wyłącza stałe podświetlenie, ikona klawiatury obok niej podświetlenie klawiatury.
- **Wiadomości:** każda zakładka czatu przechowuje do 50 wiadomości, do następnego ponownego uruchomienia.
- **Odpowiadanie:** Strzałka ↵ obok wiadomości ustawia nadawcę jako adresata ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Dotyczy to też wiadomości bezpośrednich; tak samo działa dotknięcie nadawcy w nagłówku wiadomości.
- **Karta SD:** włóż ją przed włączeniem; jest wykrywana tylko przy starcie, komunikaty startowe pokazują `SDCard: OK` lub `ERROR`. Przycisk „to SD” w zakładce Setup zapisuje na kartę listę pozycji, a nie wiadomości.
- **Własne dźwięki:** zapisz pliki MP3 na karcie SD i wpisz ścieżkę w „Starttone” i „Msg.Tone” w zakładce Setup (węzeł dodaje początkowe `/` i `.mp3`). Jeśli brakuje pliku lub karty, słychać sygnał Morse'a.
- **Zapisywanie ustawień:** przełączniki działają od razu, wypełnione pola tekstowe dopiero po „Save Setting”. Po zmianie znaku, kraju lub sieci uruchom urządzenie ponownie samodzielnie (`--reboot`).
- **Wygląd:** `--theme auto|dark|light`, `--chatfont s|m|l` i jasność są też w zakładce Setup ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)). `--bl auto on` przełącza zależnie od położenia słońca.
- **Symbole WiFi i Bluetooth:** biały = połączono, żółty = włączone bez połączenia, szary = wyłączone ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)).
- **Doręczenie:** Dymek wiadomości pokazuje ✓ dla usłyszanej, ✓✓ dla potwierdzonej ([interfejs WWW](../USER_MANUAL.md#stan-doręczenia-w-interfejsie-www): ☑), ✗ dla niepotwierdzonej i kopertę, gdy wiadomość przechowuje węzeł magazynujący ([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208)).

### Mapy offline z karty SD

Mapy składają się z kafelków w układzie OpenStreetMap (PNG, 256 × 256 pikseli, zoom od 0 do 20; używane są te foldery zoomu, które istnieją). Każdy folder w `/maps/` to jedna mapa do wyboru, najwyżej pięć ([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087)):

```
/maps/Europe/8/133/86.png
```

Gotowe kafelki są w `atlas.zip` z projektu [meshtastic/device-ui](https://github.com/meshtastic/device-ui) (mapa świata, zoom od 4 do 6): rozpakuj plik i skopiuj folder `maps` do głównego katalogu karty, tak aby powstało `/maps/atlas/`. Mapa otwiera się wokół własnej pozycji ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)).

## Płytki z e-papierem

- `--rotate 0|90|180|270` obraca wyświetlacz na E290, E213 i Wireless Paper ([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034)). Po wersji 4.41a.12.24 doszły T-Beam (SX1278, SX1262, SX1268), T-Beam Supreme i T3 S3 ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)).
- **E290** przewija do 9 wiadomości ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240)), a przyciskiem BOOT pokazuje stronę pogody ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Właściwą kompilację dla E290 podaje tabela [Obsługiwany sprzęt](../USER_MANUAL.md#obsługiwany-sprzęt). Cienie poprzedniego obrazu na wyświetlaczu wskazują na niewłaściwą kompilację.

## Płytki z OLED

Po nadaniu wyświetlacz pokazuje odbiorcę, tekst i stan własnej wiadomości: `sent`, `held`, `heard`, `ACK` lub `failed`. RAK4631 nie ma tego wskazania ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

- `--contrast 1` do `255` ustawia kontrast.
- Znaki, których nie ma w czcionce wyświetlacza, są zastępowane; na przykład polskie litery pojawiają się, zależnie od wyświetlacza, bez znaków diakrytycznych. Dotyczy to też innych typów wyświetlaczy.

## Brzęczyk i alarm

Fabrycznie brzęczyk jest wyłączony. Na płytkach ESP32 ustaw najpierw `--beep pin <GPIO>`, potem `--beep on`; na T114 wystarczy `--beep on`. T-Deck i T-Deck Plus mają własne dźwięki (`--mute on` je wycisza). RAK4631, T-Echo i Faketec nie mają brzęczyka ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386), [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

| Polecenie | Działanie |
| --- | --- |
| `--beep dm on/off` | dźwięk dla wiadomości bezpośrednich |
| `--beep group on/off` | dźwięk dla wiadomości grupowych |
| `--beep melody dm 0..3` | melodia, tak samo dla `group` i `alarm` |
| `--beep test 0..3` | odsłuchanie melodii |
| `--beep alarm on` | powtarzanie alarmu, przy wiadomości bezpośredniej lub grupie alarmowej |
| `--beep emgrp <group>` | grupa alarmowa |
| `--beep time 10..3600` | czas trwania alarmu w sekundach |

## Diody LED

- `--board led on` miga co 2 sekundy, `steady` świeci stale, `off` wyłącza ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- T-Beam i T-Beam Supreme (nie 1W): `--charge led off` wyłącza diodę ładowania na stałe, `on` pokazuje przebieg ładowania ([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196)).

## Uwagi do poszczególnych płytek

Według PR tych funkcji nie testowano na sprzęcie. Swoje uwagi zgłoś jako [issue](https://github.com/icssw-org/MeshCom-Firmware/issues):

- Heltec V4: złącze GPS ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3: przełączanie wzmacniaczy ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro: klawiatura, dotyk i widok nieba ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite: poprawka Ethernetu ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB: działa; na jednej płytce testowej dłuższe pakiety docierały uszkodzone ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [Czujniki, telemetria i pogoda](07-sensors-telemetry-weather.md) · [Instrukcja obsługi](../USER_MANUAL.md)
