# Pozycja, GPS i tryb track

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · Stan na: 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do części [Pozycja i tryb track](../USER_MANUAL.md#pozycja-i-tryb-track).

## GPS

- `--gps on` włącza odbiornik. Co robi `--gps off`, zależy od płytki ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)): T-Beam (oprócz Supreme), T-Beam 1W, Heltec V4, Faketec, T-Deck Pro, E213 i E290 odcinają zasilanie. T114, T-Echo i T-Beam Supreme przełączają moduł w stan czuwania. Na wszystkich innych płytkach moduł u-blox zasypia, a L76K działa dalej. Konsola podaje wynik: `module off`, `module asleep` lub `module runs on`.
- **Moduł nie został wykryty:** `--setublox on` lub `--setl76k on` pomija wykrywanie. Potem wpisz `--reboot`. `--gps reset` wykrywa moduł GPS na nowo i na nowo go konfiguruje; płytki z linią resetu uruchamiają go przy tym ponownie. Polecenie nie przywraca niczego do ustawień fabrycznych. Na RAK4631 i Faketec nic nie robi, gdy GPS działa, a na T-Deck Pro go nie ma.
- **Zła data:** Starsze odbiorniki podają czasem datę sprzed około 20 lat. Pozycja jest mimo to przejmowana, czas nie ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).
- **Stabilna pozycja:** Filtr zapobiega skakaniu pozycji nieruchomego węzła. `--gpsfilter off` wyłącza go do następnego uruchomienia ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)). RAK4631 i Faketec nie mają tego filtra.
- **Odstęp nadawania:** `--postime` działa tylko przy wyłączonym GPS (`--gps off`), na płytkach ESP32 także wtedy, gdy nie znaleziono modułu GPS. Przy włączonym GPS węzeł nadaje co 30 minut, w trybie track zależnie od ruchu. Na RAK4631, T114, T-Echo i Faketec wpisz `--postime` dopiero po `--gps off` lub `--track off` albo uruchom potem węzeł ponownie.

## Podłączanie i sprawdzanie GPS

`--pos` pokazuje stan, na przykład `SAT: 7 - fix - HDOP 1.4`: liczbę satelitów, odbiór (`fix` lub `nofix`, czyli brak jeszcze użytecznej pozycji) i dokładność (HDOP, im mniej, tym lepiej).

- Pozycja liczy się dopiero przy co najmniej 6 satelitach i HDOP poniżej 6. RAK4631 i Faketec wymagają co najmniej 5 satelitów i HDOP poniżej 3. Te dwa oraz strona GPS urządzenia T-Deck Pro pokazują HDOP razy 100, więc 140 oznacza 1,4.
- Na pierwszy fix czekaj na zewnątrz, może to potrwać kilka minut.
- Bez odbiornika GPS: `--gps off` i wpisz pozycję przez `--setlat`, `--setlon` i `--setalt`. EoRa-S3, Wireless Paper i T5 E-Paper nie mają GPS w firmware.
- Do szukania usterek służy `--gpsdebug on`, potem znów `--gpsdebug off`.

Zewnętrzny odbiornik podłącza się na krzyż: jego wyjście (TX) do pinu odbiorczego płytki, jego wejście (RX) do pinu nadawczego.

| Płytka | Płytka odbiera na GPIO | Płytka nadaje na GPIO |
| --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3, Vision Master E213 i E290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22 z ESP32-S3 | 16 | 15 |
| E22 z ESP32, ESP32 LoRa-APRS | 16 | 17 |

## Wysokość i ciśnienie powietrza

Wszystkie wskazania i beacony używają tej samej wysokości: wysokości z GPS, gdy tylko jest stabilna, w przeciwnym razie `--setalt` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

- `--setalt` przyjmuje od -1000 do 40000 m. 0 to prawidłowa wysokość, `-1` usuwa wysokość.
- Bez znanej wysokości brakuje ciśnienia przeliczonego na poziom morza (QNH). Stacje z czujnikiem ciśnienia i bez GPS potrzebują więc `--setalt`.
- `--setpress` ustawia punkt odniesienia barometru na bieżącą wysokość.

## Co jest wysyłane razem z pozycją

Komentarz, imię i wszystkie wartości dzielą między siebie 100 bajtów. Co się nie mieści, jest pomijane.

- `--aprscomment` zapisuje do 39 bajtów, w eter idzie 25 ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Akumulator, wysokość i liczba sąsiadów idą zawsze, o ile są dostępne.
- `--posvalues` wybiera pozostałe wartości i ich kolejność ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)):

```
--posvalues temp,hum,qnh
```

| Słowo kluczowe | Wartość |
| --- | --- |
| `temp`, `onewire` | temperatura, drugi czujnik |
| `hum`, `press`, `qnh` | wilgotność, ciśnienie na stacji, ciśnienie na poziomie morza |
| `baroalt` | wysokość z ciśnienia powietrza |
| `gasres`, `co2` | rezystancja gazowa, ekwiwalent CO₂ |
| `vbus`, `vcurrent` | napięcie i prąd z INA226 |
| `uvindex` | indeks UV |
| `digital` | wejścia MCP23017 |

`--posvalues none` pomija wszystkie wartości do wyboru, `--posvalues off` przywraca ustawienie domyślne. W interfejsie WWW karta „Position frame and Sensor Data” pokazuje podgląd z licznikiem bajtów.

## Tryb track

W trybie track węzeł nadaje zależnie od ruchu i zakrętów, na częstotliwości LoRa-APRS 433,775 MHz. Przy kraju `PL` płytki ESP32 używają 434,855 MHz; RAK4631, T114, T-Echo i Faketec zostają na 433,775 MHz. Przy kraju `868` i na LoRa32 V2.1 nie ma LoRa-APRS, pozycja idzie wtedy tylko do sieci MeshCom.

- Beacon odbierają iGate'y LoRa-APRS na tej częstotliwości, węzły MeshCom nie.
- Beacon ma ścieżkę `WIDE1-1`. Typowe digipeatery LoRa-APRS przekazują go więc dalej ([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179)).
- Automatyczne pozycje zachowują odstęp co najmniej 60 sekund, więc w drodze jest to najwyżej jeden beacon na minutę ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- W drodze mniej więcej co 5 minut do sieci MeshCom idzie dodatkowo zwykła pozycja ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)). Gdy węzeł stoi, nadaje tylko co 30 minut, wtedy obiema drogami. Bez fixu GPS pozycja idzie tylko do sieci MeshCom.
- Gdy węzeł nadaje na częstotliwości APRS, nie słyszy MeshCom. Używaj tego trybu tylko w drodze.
- Gdy kończysz tryb przyciskiem, GPS wyłącza się tylko wtedy, gdy to przycisk włączył go dla trybu track ([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350)).

**Ikona pojazdu na mapie się nie obraca?** To nie błąd: MeshCom nie wysyła ani kierunku, ani prędkości. Jeśli potrzebujesz obu na mapie, użyj w pojeździe osobnego trackera LoRa APRS.

`--gps autosymbol` dobiera symbol APRS do prędkości, `--gps fixsymbol` zostawia ustawiony.

## Dlaczego nie ma mnie na mapie?

Pojawiasz się na mapie tylko wtedy, gdy węzeł ma pozycję i słyszy go bramka albo gdy sam jest bramką.

1. **Czy jest pozycja?** Sprawdź przez `--pos`. Bez zapisanej pozycji i bez fixu GPS węzeł jej nie wysyła.
2. **Czy została wysłana?** `--sendpos` nadaje natychmiast. Samoczynnie pierwsza pozycja wychodzi około 2 minut po starcie, potem na postoju co 30 minut (inaczej przy `--postime`, patrz [GPS](#gps)). Jeśli w tym momencie nie było jeszcze fixu GPS, następna próba nastąpi dopiero po tym odstępie.
3. **Czy w zasięgu jest bramka?** Pozycje są przekazywane przez najwyżej 2 przeskoki. Jeśli twoja własna bramka jest wyłączona, pojawisz się tylko wtedy, gdy słyszy cię inna bramka na tym samym serwerze.

Węzeł, o którym od ponad godziny nie było wiadomości, jest na mapie MeshCom pokazywany bledszym kolorem (stan na 12/2026). Jeśli chcesz pokazywać swoją pozycję tylko w przybliżeniu, pomaga `--posprec`, patrz [Pozycja i tryb track](../USER_MANUAL.md#pozycja-i-tryb-track).

## Na zachód od Greenwich i na południe od równika

Przed [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284) odległość, azymut i beacony track były tam błędne. Zaktualizuj węzły na tych obszarach co najmniej do wersji 4.41a.12.24.

---

← [Sieć, bramka i zdalne zarządzanie](05-network-and-gateway.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Czujniki, telemetria i pogoda](07-sensors-telemetry-weather.md) →
