# Czujniki, telemetria i pogoda

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · Stan na: 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do [rozdziału 6, Czujniki i funkcje dodatkowe](../USER_MANUAL.md#6-czujniki-i-funkcje-dodatkowe).

## Podłączanie czujnika

Czujniki I²C podłącza się do pinów SDA i SCL płytki oraz do GND i 3,3 V (sprawdź napięcie modułu czujnika).

| Płytka | SDA | SCL | brak w firmware |
| --- | --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (te same piny co wyświetlacz) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E213 | 39 | 38 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | wszystkie czujniki I²C: firmware nie uruchamia na tej płytce magistrali czujników (stan na 12/2026) |
| T-ETH-Elite | 17 | 18 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck, T-Deck Plus | 18 | 8 | BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck Pro | 13 | 14 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| E22 z ESP32-S3 | 8 | 9 | |
| E22 z ESP32, ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (WisBlock I²C) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T5 E-Paper | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Heltec T114 | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |

Na RAK4631, Faketec i T-Echo są to numery pinów w firmware; nie muszą się zgadzać z nadrukiem na płytce. Numery od 0 do 31 to P0.00 do P0.31, od 32 zaczyna się P1.00.

## Czujnik nie został znaleziony

1. `--showi2c` pokazuje, czy czujnik odpowiada na magistrali. Jeśli nie: sprawdź zasilanie, SDA i SCL.
2. Włącz czujnik, polecenia są w [instrukcji obsługi](../USER_MANUAL.md#czujniki).
3. `--wx` pokazuje za czujnikiem `found` lub `error`; przy INA226 tylko `on` lub `off`, `off` zaraz po włączeniu oznacza, że go nie znaleziono.

| Czujnik | Adres I²C |
| --- | --- |
| BME280 | 0x76 przy `--bme on` (T-Echo: 0x77) |
| BMP280 | 0x77 przy `--bmp on` |
| BME680 | 0x76 lub 0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- Jeśli BME280 lub BMP280 zgłasza `error`, choć `--showi2c` go pokazuje, ma ten drugi adres. Użyj wtedy drugiego z poleceń: `--bme on` szuka pod 0x76, `--bmp on` pod 0x77 (T-Echo: oba pod 0x77). Typ czujnika węzeł rozpoznaje sam.
- BME680 nie działa razem z BME280 ani BMP280: najpierw `--bmx off`, potem `--680 on`. `--bmx off` wyłącza też BMP390; włącz go potem z powrotem przez `--390 on`.
- Przy BME680 może odpowiadać tylko jeden z adresów 0x76 i 0x77.

## Ocena wartości pomiarowych

- Jeśli czujnik przestanie działać, ostatnia dobra temperatura pozostaje ważna jeszcze przez 3 minuty. Potem wyświetlacze, interfejs WWW i `--weather` pokazują w jej miejscu `--` ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Wilgotność i ciśnienie pokazują nadal ostatnią wartość lub 0. Jeśli BMP280, BME280, BMP390 lub BME680 w ogóle przestanie odpowiadać, zostaje także stara temperatura i jest nadal wysyłana. Jeśli wartość nie zmienia się godzinami, sprawdź czujnik i kabel.
- 0,0 °C to normalna wartość pomiarowa i jest wysyłana ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- `--tempoff in` koryguje czujnik główny, `--tempoff out` drugi. Na konsoli używaj kropki jako separatora dziesiętnego ([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201)).

## Wewnątrz czy na zewnątrz

Czujnik główny (BME280, DHT, AHT20 i inne) liczy się jako temperatura wewnętrzna. Drugi czujnik liczy się jako temperatura zewnętrzna: DS18B20 albo SHT21. Jeśli podłączony jest tylko SHT21, wyświetlacz i interfejs WWW pokazują zamiast temperatury `--`; wartość jest w `--weather` pod `TOUT`. Jeśli czujnik główny wisi na zewnątrz, `--tempswap on` zamienia oba pola w beaconie pozycji ([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401)). Wyświetlacz i telemetria się przez to nie zmieniają.

## Poszczególne czujniki

### DHT11 i DHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

DHT i DS18B20 nie są dostępne na T-Beam 1W, T3 S3, T-Connect Pro, T-Deck Pro, T114, T-Echo i Faketec.

`--weather` rozróżnia w wierszu `ONEWIRE` stany `found`, `read error`, `probing` i `not found` ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Według [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277) DHT22 nie był testowany na sprzęcie.

**Heltec V3: czujnik zniknął po aktualizacji?** Wersje od v4.41a do v4.42a.01.01 odrzucają GPIO 19, a zapisaną wartość 19 ustawiają z powrotem na 0. Nowsze wersje znów ją przyjmują, ale pin trzeba wpisać jeszcze raz. Do tego czasu:

1. Wyłącz węzeł i przełóż przewód danych na GPIO 4, 5 lub 6.
2. Wpisz `--onewire gpio 4`, a potem `--onewire on`.
3. Po około minucie sprawdź przez `--weather`: DS18B20 pokazuje wartość w wierszu `TOUT`, DHT w `TEMP` i `HUM`. Samo `DS18 (found)` nie dowodzi, że czujnik jest podłączony.

Zasil DS18B20 napięciem 3,3 V i włącz rezystor 4,7 kOhm między przewód danych a 3,3 V.

### INA226

- Na Heltec V3, Wireless Stick i Wireless Tracker można go używać od [#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272).
- **Adres:** wersje do v4.42a.01.01 włącznie szukają tylko pod 0x40. Jeśli moduł ma inny adres, na przykład 0x44, połącz jego piny adresowe A0 i A1 z GND; wiele modułów ma do tego pola lutownicze. Nowsze wersje przeszukują zakres od 0x40 do 0x4F.
- `--showI2C` zna tylko adresy, nie układy: moduł pod 0x44 może być na liście jako `SHT21`.
- `--shunt` i `--imax` muszą do siebie pasować: bocznik razy prąd maksymalny to najwyżej 81,9 mV. Za duże `--imax` jest odrzucane ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)).
- Wartości pojawiają się w pozycji tylko przy `--ina226 tx on` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

### Indeks UV i anemometr (ESP32)

Niedostępne na Vision Master E290 i E213, Wireless Paper, T-Deck Pro i płytkach nRF52 (RAK4631, T114, T-Echo, Faketec).

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

LTR390 siedzi na magistrali I²C. Anemometr wymaga kontaktronu na wolnym pinie; `--windcal` to prędkość w km/h przy jednym impulsie na sekundę. Gdy wprowadzano obie funkcje, nie były one testowane z prawdziwymi czujnikami; informacje zwrotne są mile widziane ([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)).

## Bezpieczne przypisywanie pinów

`--onewire gpio`, `--button gpio`, `--analog gpio` i `--windpin` odrzucają piny, których płytka już używa ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)). Wolnymi pinami ESP32 można sterować:

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## Telemetria przez LoRa

Jako telemetria APRS wychodzi do pięciu wartości. Nazwy, jednostki i wartości odpowiadają sobie w tej samej kolejności. Dopóki nie są ustawione wszystkie trzy listy, nic nie jest wysyłane; `none` czyści listę:

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- Dozwolone wartości: `press`, `hum`, `temp`, `onewire`, `gasres`, `co2`, `batt`, `proz`, `vbus`, `vcurrent`, `qnh`, `uvindex`, `wind`, `gust`. `uvindex`, `wind` i `gust` istnieją tylko na płytkach z obsługą UV i wiatru (patrz wyżej).
- `--ptime` przyjmuje od 5 do 120 minut.
- Na płytkach ESP32 pierwsze wartości przychodzą dopiero po mniej więcej czterech odstępach, więc przy `--ptime 15` po około godzinie. Wcześniej węzeł wysyła nazwy, jednostki i przeliczniki. Powtarza się to po każdych 20 wartościach.
- Bramka wysyła swoją telemetrię do serwera, a nie przez LoRa. Tylko gdy serwer nie odpowiada, idzie ona przez LoRa. W wersji v4.41a.12.24 na bramce z własnym połączeniem sieciowym nigdy nie idzie przez LoRa.
- Wszystkie trzy listy i podgląd są też w interfejsie WWW pod „Telemetry over LoRa” ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Gdy ustawione jest `--parm`, pozycja nie zawiera już wartości pomiarowych: odpadają akumulator, wysokość, liczba sąsiadów, pogoda i wartości INA226. `--posparmkeep on` zachowuje akumulator, wysokość i liczbę sąsiadów ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Jeśli wartości w pozycji wybierasz samodzielnie przez `--posvalues`, to cię nie dotyczy.
- Przed [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251) wiele węzłów w ogóle nie wysyłało skonfigurowanej telemetrii. Po aktualizacji zajmuje ona czas nadawania; nie wybieraj więc zbyt krótkiego odstępu.

## Raport pogodowy do APRS-IS (ESP32)

Podstawowa konfiguracja jest w [instrukcji obsługi](../USER_MANUAL.md#stacja-pogodowa-w-aprs-is-esp32). Ponadto:

- `--aprswxfields` wybiera wartości, domyślnie `wind,gust,t:main,hum,b:qnh`. `t:second` bierze drugi czujnik, `b:station` ciśnienie na stacji.
- `--aprswxint` przyjmuje od 5 do 1440 minut.
- `--sendaprswx` wysyła natychmiast, `--aprswx` pokazuje stan.
- Węzeł odmawia włączenia i podaje powód, jeśli brakuje znaku stacji pogodowej (`--aprswxcall`, nie znaku węzła), passcode lub WiFi albo nie wybrano żadnej wartości pomiarowej ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Szczegółowo: [aprs_is_wx.md](../../../aprs_is_wx.md).

APRS-IS to sieć publiczna. Pozycja z raportu jest widoczna na całym świecie; `--posprec` ją zaokrągla.

## Brak wartości na aprs.fi

Jeśli aprs.fi pokazuje telemetrię, ale nie pogodę, brakuje [raportu pogodowego do APRS-IS](#raport-pogodowy-do-aprs-is-esp32): tylko `--aprswx on` zgłasza wartości pogodowe jako stacja pogodowa.

- Jeśli telemetrii brakuje jednocześnie u kilku stacji, przyczyną nie jest twój węzeł; luka w historii pozostaje (stan na 12/2026).
- Jeśli brakuje jej tylko u twojej stacji: `--tel` pokazuje ustawienia telemetrii (nazwy, jednostki, wartości, odstęp), a nie wartości pomiarowe. Wartości INA226 idą z pozycją tylko przy `--ina226 tx on`.
- Wartości z obcej stacji pogodowej można podawać przez [zewnętrzny UDP](05-network-and-gateway.md#zewnętrzny-udp).

---

← [Pozycja, GPS i tryb track](06-position-gps-track.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Urządzenia, wyświetlacz i oszczędzanie energii](08-devices-and-power-saving.md) →
