# Radio, mesh i sąsiedztwo

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · Stan na: 31 grudnia 2026 · Firmware 4.41a (`dev`)

Więcej szczegółów do [rozdziału 4, Obsługa](../USER_MANUAL.md#4-obsługa) i do listy poleceń [Radio i mesh](../USER_MANUAL.md#radio-i-mesh).

## Przekazywanie

- `--mesh on` przekazuje dalej wiadomości innych. Przy `--mesh off` własne wiadomości, bramka i skrzynka działają nadal ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--maxhop 1-6` określa, przez ile węzłów pośrednich przechodzi twój własny tekst. Domyślnie 4. Więcej przeskoków zajmuje czas nadawania w całej sieci.
- Węzeł pośredni z bardzo zaszumionym odbiornikiem czeka dłużej, zanim przekaże wiadomość. Dzięki temu najpierw robią to lepiej położone węzły (`--relaynoise`, domyślnie włączone, [#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Węzeł pośredni milczy, jeśli wszyscy jego sąsiedzi mają już wiadomość. Ta decyzja jest wbudowana na stałe ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).

## Dlaczego ścieżka pokazuje tylko jedną drogę

**MeshCom nie ma stałej trasy. Pokazana ścieżka należy do jednej kopii wiadomości, a następna wiadomość może pójść inną drogą.**

- Każda stacja, która słyszy wiadomość i może ją przekazywać, może wysłać ją dalej. Ta sama wiadomość idzie kilkoma drogami naraz.
- Węzeł, który ma już wiadomość, odrzuca wszystkie kolejne kopie. Pokazywana jest tylko ścieżka pierwszej kopii; inne mogły pójść krótszą lub lepszą drogą.
- Za każdym razem jest inaczej: zależy to od tego, kto w danej chwili słyszy nadawcę i kto pierwszy zastanie wolny kanał.

Ścieżka nie mówi więc, które łącze jest najlepsze, ani że któraś z widocznych w niej stacji jest potrzebna. Do sprawdzenia jednego bezpośredniego łącza służy [Ping](03-messages-and-store-node.md#ping).

## Beacony i ich odstępy

| Beacon | Zawartość | Odstęp |
| --- | --- | --- |
| Pozycja | położenie, akumulator, wartości pomiarowe | co 30 minut; przy wyłączonym GPS regulowane przez `--postime` |
| `HEY` | „jestem tutaj”, liczba sąsiadów | przy starcie, potem w rosnącym odstępie od 1 do 30 minut; jeśli zmieni się liczba sąsiadów, odstęp zaczyna się od początku; pomijany, gdy węzeł słyszy dość innych `HEY` |
| `HN` | kogo węzeł słyszy bezpośrednio, najwyżej 8 wpisów | co 15 minut, pierwszy 5 minut po starcie |

Bramka połączona z serwerem wysyła `HEY` nie rzadziej niż mniej więcej co 30 minut. T-Deck, T-Deck Plus, E290 i kompilacja `E22_XML-DevKitC` czekają za każdym razem 10 minut dłużej.

Od [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417) wszystkie węzły wysyłają `HN` z SNR, a po wersji 4.41a.12.24 także z RSSI ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Wyjątek: jeśli ustawiony jest cel pingu, węzeł nie wysyła ani `HEY`, ani `HN` (patrz [Ping](03-messages-and-store-node.md#ping)). Automatyczne pozycje dzieli co najmniej 60 sekund ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Podgląd sąsiadów

| Polecenie | Pokazuje |
| --- | --- |
| `--mheard` | stacje odebrane w ciągu ostatnich 12 godzin, najnowsze na początku |
| `--path` | liczbę przeskoków i sąsiadów według nadawcy |
| `--neighbours` | kto kogo słyszy, jako macierz |
| `--nbrreset` | czyści macierz, a razem z nią także MHeard i Path |

Strony MHeard i Path w interfejsie WWW pokazują też wersję firmware'u każdej stacji ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Raport `HN` z RSSI jest odrzucany przez wersję 4.41a.12.24 i starsze; w ich macierzy brakuje wtedy tych wpisów.

**Wpisy na liście sąsiadów** (strony „MHeard” i „Neighbours” interfejsu WWW):

- **Hears me: yes, … dB (słyszy mnie):** Sąsiad zgłosił, że cię słyszy, z takim SNR.
- **Hears me: not reported (nie zgłoszono):** Taki raport jeszcze nie nadszedł. Nie znaczy to, że sąsiad cię nie słyszy. Raport `HN` wymienia tylko 8 najsilniejszych stacji od -16 dB SNR w górę; starszy firmware i węzły z ustawionym celem pingu go nie wysyłają.
- **Cov:** ilu innych bezpośrednich sąsiadów też słyszy tę stację.
- **Role** lub **Relay role:** `Super` to superwęzeł (patrz niżej). `Needed` (potrzebny) słyszy co najmniej jedną stację, której nie słyszy żaden inny sąsiad. `Redundant` (zbędny) nie słyszy niczego, czego nie słyszeliby też inni.
- **Super node in range (superwęzeł w zasięgu):** sąsiad, który jest dla ciebie najcenniejszy jako węzeł pośredni. Są co najmniej 2 stacje, które słyszy tylko on, i co najmniej dwa razy więcej niż u następnego najlepszego sąsiada. W przeciwnym razie widać `none`. To tylko informacja.

## Moc nadawania

`--txpower` ustawia układ radiowy, a nie moc na antenie. Płytki z dodatkowym wzmacniaczem oddają więcej.

| Płytki | Domyślnie (dBm) | Dozwolone (dBm) |
| --- | --- | --- |
| większość płytek, na przykład Heltec V3 i V4 | 22 | od 1 do 22 |
| RAK4631, Faketec, E213, Wireless Paper | 22 | od 2 do 22 |
| T-Deck Pro | 21 | od 1 do 22 |
| T-Beam z SX127x, LoRa32 V2.1 | 20 | od 2 do 17 oraz 20 |
| ESP32 LoRa-APRS z RA-01 | 10 | od 2 do 17 oraz 20 |
| ESP32 LoRa-APRS z E22 | 10 | od 1 do 22 |
| Heltec V2 | 15 | od 2 do 15 |
| T3-S3 V1.3, T-Connect Pro | 8 | od 1 do 22 |
| T-Beam 1W | 8 | można ustawić od 1 do 22, skutecznie najwyżej 19; 18 lub 16 zależnie od zasilania, patrz [Akumulator i oszczędzanie energii](../USER_MANUAL.md#akumulator-i-oszczędzanie-energii) |

20 dBm to w SX127x tryb dużej mocy. Producent dopuszcza w nim najwyżej 1 % czasu nadawania ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)). Dla węzłów pośrednich z dużym ruchem bezpiecznym wyborem jest 17 dBm.

**Zewnętrzny wzmacniacz mocy:** Wyjście do jego przełączania nie jest w firmware udokumentowane. Zmniejsz moc układu radiowego tak, jak wymaga tego wzmacniacz. Większa moc nadawania bez lepszego odbioru niewiele daje: słychać cię daleko, ale ty nie słyszysz innych i im przeszkadzasz.

## Zasięg i antena

Jeśli nikogo nie słyszysz albo nikt nie słyszy ciebie, przyczyną jest zwykle antena lub miejsce. Sprawdzaj w tej kolejności:

1. **Czy węzeł odbiera?** Patrz [Sprawdzanie odbioru](#sprawdzanie-odbioru), do tego `--mheard`.
2. **Czy nadaje?** Wpisz `--sendpos`. Albo wyślij w interfejsie WWW wiadomość do grupy 9: ✓ oznacza, że usłyszał cię inny węzeł.
3. **Czy ktoś jest w zasięgu?** Spójrz na [mapę MeshCom](https://meshmap.oevsv.at/).

Antena powinna stać pionowo, wysoko i w miarę możliwości na zewnątrz, być na właściwe pasmo i mieć krótki kabel o małych stratach. Wysokość i wolna przestrzeń dają więcej niż moc nadawania.

## Poprawianie odbioru

- `--setboostedgain on` zwiększa czułość odbiornika i zużywa trochę więcej prądu. Węzeł uruchamia się potem ponownie; na T-Deck i T-Deck Plus wpisz `--reboot` samodzielnie. To polecenie znają tylko płytki z SX126x, a spośród nich nie Heltec V4, EoRa-S3-400TB, E22 z ESP32-S3 i T5 E-Paper.
- **Heltec V4.3:** `--rxamp off` omija wzmacniacz odbiorczy, jeśli przeszkadza silny nadajnik w pobliżu ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **T-Beam, LoRa32 V2.1, Heltec V2, RA-01:** Przed [#1438](https://github.com/icssw-org/MeshCom-Firmware/pull/1438) odbiornik wyłączał się po nieco ponad 8 sekundach bez ruchu. Koniecznie zaktualizuj te płytki.
- **EoRa-S3-400TB:** Węzeł rozpoznaje przy starcie oscylator modułu radiowego. Wynik pokazuje `--radioosc` ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Polecenie istnieje dopiero po wersji 4.41a.12.24.

## Filtr pasmowy

Filtr pasmowy opłaca się tylko przy silnym nadajniku w pobliżu, takim jak stacja bazowa telefonii komórkowej albo nadajnik radiofoniczny. Najpierw [zmierz poziom szumów](#widmo). Nadajnik może pracować także na zupełnie innej częstotliwości: u jednego z użytkowników stacja DAB w okolicy 217 MHz przesterowała wzmacniacz odbiorczy, a filtr zaporowy z kabla (stub) na tę stację obniżył poziom szumów o 22 dB.

- Przez filtr przechodzi też twój własny sygnał nadawany. Sprawdź dopuszczalną moc w karcie katalogowej: wiele małych filtrów SAW wytrzymuje najwyżej 20 dBm, a większość płytek nadaje domyślnie z mocą 22 dBm. Ustaw moc kilka dB poniżej granicy filtra, na przykład `--txpower 17` dla filtra na 20 dBm.
- Za wzmacniaczem mocy mały filtr SAW się nie nadaje. Dotyczy to też płytek z wbudowanym wzmacniaczem, takich jak T-Beam 1W: liczy się tam moc wyjściowa, a nie wartość `--txpower`.
- Przedwzmacniacz nie pomaga na zakłócenia.

## Widmo

„Scan now” w interfejsie WWW lub `--spectrum` mierzy zakres wokół własnego kanału, przy `EU8` od 432 do 434 MHz. W czasie pomiaru węzeł nie odbiera. Wąski sygnał wydaje się szeroki na około 234 kHz, bo taką szerokość ma filtr pomiarowy ([#1388](https://github.com/icssw-org/MeshCom-Firmware/pull/1388), [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)). Pomiar jest dostępny tylko na płytkach ESP32 z SX126x, ale nie na Heltec V4, EoRa-S3-400TB, E22 z ESP32-S3, T-Deck Pro i T5 E-Paper. Nieobsługiwane płytki odpowiadają na `--spectrum` komunikatem `SCAN ERR`. Uwaga: samo otwarcie strony „Spectrum” uruchamia do 10 pomiarów z rzędu. Kliknięcie „Stop” kończy serię.

**Jaka wartość jest dobra?** Im niższy poziom szumów, tym lepiej. Wartości wynikają z doświadczenia, są więc szacunkowe:

| Poziom szumów w skanie | Ocena |
| --- | --- |
| około -115 dBm | bardzo cicho |
| od -110 do -105 dBm | normalnie w mieście |
| -100 dBm i więcej | szukaj przyczyny: zasilacze impulsowe, lampy LED, komputery, silne nadajniki |

Płytki ze wzmacniaczem odbiorczym, takie jak T-Beam 1W, pokazują wyższe wartości. Porównuj takie płytki tylko z nimi samymi, na przykład przy innym miejscu anteny.

## Sprawdzanie odbioru

`--info` pokazuje w wierszu `RXSIL` okresy bez żadnego odbioru od startu ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Długie okresy mimo aktywnych sąsiadów wskazują na problem z węzłem. `--loradebug on` pokazuje szczegóły, ale spowalnia węzeł i trzeba to potem znowu wyłączyć.

## Czy węzeł może tylko odbierać?

Nie, nie ma takiego ustawienia. Nawet przy `--mesh off` węzeł nadal nadaje: własne pozycje, `HEY`, `HN`, potwierdzenia, a jako bramka także ruch z serwera.

Tak nadaje najmniej, jak się da:

- `--mesh off`: niczego nie przekazuje dalej
- `--gateway nopos`: jako bramka nie nadaje pozycji z serwera
- `--gps off` i `--postime 86400`: własna pozycja tylko raz dziennie
- `--track off`

Nawet przy najmniejszej mocy (1 lub 2 dBm) węzeł nadaje. Nigdy więc nie podłączaj go przez trójnik ani rozgałęźnik do anteny innego odbiornika, bo odbiornik może zostać uszkodzony.

---

← [Wiadomości, doręczanie i węzły magazynujące](03-messages-and-store-node.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Sieć, bramka i zdalne zarządzanie](05-network-and-gateway.md) →
