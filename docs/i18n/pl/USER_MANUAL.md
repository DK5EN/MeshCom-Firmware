# Firmware MeshCom – instrukcja obsługi

<!-- translation-note -->

[English](../../USER_MANUAL.md) · [Deutsch](../../BENUTZERHANDBUCH.md) · [Italiano](../it/USER_MANUAL.md) · [Français](../fr/USER_MANUAL.md) · **Polski** · [Español](../es/USER_MANUAL.md) · [Português](../pt/USER_MANUAL.md) · [Ελληνικά](../el/USER_MANUAL.md) · [日本語](../ja/USER_MANUAL.md)

> To tłumaczenie powstało z pomocą AI na podstawie angielskiego oryginału i nie zostało jeszcze sprawdzone przez rodzimego użytkownika języka. W razie wątpliwości obowiązuje [wersja angielska](../../USER_MANUAL.md).

<!-- /translation-note -->

Stan na: 31 grudnia 2026 · Firmware 4.41a · [Deutsche Fassung](../../BENUTZERHANDBUCH.md)

MeshCom przesyła krótkie wiadomości tekstowe, pozycje i wartości pomiarowe przez moduły radiowe LoRa w amatorskim paśmie 70 cm, bez sieci komórkowej, a jeśli chcesz, także bez Internetu. Ta instrukcja dotyczy firmware'u 4.41a (gałąź rozwojowa `dev`, stan na 28 grudnia 2026). Jest przeznaczona dla krótkofalowców, którzy uruchamiają i obsługują węzeł.

Szczegółowe rozdziały na poszczególne tematy: [handbook/README.md](handbook/README.md).

## 1. Przegląd

Każdy węzeł przedstawia się krótkofalarskim znakiem wywoławczym, odbiera wiadomości i przekazuje dalej wiadomości innych. W ten sposób powstaje sieć, która buduje się sama.

- **Węzeł:** moduł LoRa z firmware'em MeshCom. Obsługujesz go z aplikacji, przez interfejs WWW, konsolę USB albo bezpośrednio na urządzeniu.
- **Bramka (gateway):** węzeł połączony z serwerem MeshCom przez HAMNET lub Internet. Łączy radiowe wyspy, które nie słyszą się nawzajem.
- **Serwer:** rozdziela wiadomości między bramkami.

### Wymagania

- Licencja krótkofalarska i własny znak wywoławczy. Obowiązują zasady służby radiokomunikacyjnej amatorskiej: użytek niekomercyjny i eksperymentalny.
- Obsługiwany moduł w wersji 433 MHz z dopasowaną anteną
- Kabel USB do transmisji danych i komputer z przeglądarką Chrome, Edge lub Opera
- Opcjonalnie smartfon z aplikacją MeshCom
- Klasę licencji, pracę bezobsługową i dopuszczalną moc określają przepisy danego kraju. Zapytaj krajowy urząd lub swój klub krótkofalarski.

> ⚠️ Najpierw podłącz antenę, dopiero potem włącz zasilanie. Nadawanie bez anteny może zniszczyć wzmacniacz mocy.

### Czego MeshCom nie robi

- MeshCom, MeshCore i Meshtastic nie rozumieją się nawzajem. Na płytce działa w danej chwili tylko jeden z tych firmware'ów.
- Nie przesyła plików ani głosu.
- Firmware nie ma połączenia z KF ani z BBS-em (elektroniczną tablicą ogłoszeń). Własne programy możesz podłączyć przez [KISS](#inne-usługi-sieciowe).

### Obsługiwany sprzęt

| Rodzina | Moduły | Plik firmware'u |
| --- | --- | --- |
| Heltec | WiFi LoRa 32 V2, V3, V4; Wireless Stick V3; Wireless Tracker | `.bin` |
| Heltec nRF52 | T114 | `.uf2`, `.zip` |
| Heltec z e-papierem | Vision Master E290, E213; Wireless Paper | `.bin` |
| LilyGo T-Beam | T-Beam (SX1278, SX1262, SX1268), Supreme, 1W | `.bin` |
| LilyGo T-Deck | T-Deck, T-Deck Plus, T-Deck Pro | `.bin` |
| LilyGo, inne | LoRa32 V2.1, T3 S3 V1.3, T-Connect Pro, T-ETH-Elite | `.bin` |
| LilyGo nRF52 | T-Echo | `.uf2`, `.zip` |
| RAK WisBlock | RAK4631 | `.uf2`, `.zip` |
| Konstrukcje własne | ESP32 lub ESP32-S3 z Ebyte E22, Ebyte EoRa-S3-400TB, ESP32 LoRa-APRS, Faketec V4 | `.bin`; Faketec `.uf2`, `.zip` |

W przypadku **E290** decyduje oznaczenie na taśmie: `15-22243` wymaga `vision-master-e290.bin`, `FPC-7519revb` wymaga `vision-master-e290-otp.bin`. Pliki `E22_1262-DevKitC.bin` i `E22_1262_S3-DevKitC-1-N16R8.bin` są przeznaczone na 868 MHz.

### Który plik pasuje do mojej płytki?

Kieruj się nadrukiem na płytce lub na układzie radiowym; nazwa pliku wskazuje płytkę. W T-Beamie decyduje układ radiowy (SX1276/SX1278, SX1262 lub SX1268). „T-Beam V1.2” i „AXP2101” nie mówią, który to z nich: odczytaj etykietę na metalowej osłonie modułu radiowego.

| Płytka | Plik |
| --- | --- |
| Heltec WiFi LoRa 32 V2 / V3 / V4 | `heltec_wifi_lora_32_V2.bin` / `..._V3.bin` / `..._V4.bin` |
| Heltec Wireless Stick V3 / Wireless Tracker / Wireless Paper | `heltec_wireless_stick.bin` / `heltec_wireless_tracker.bin` / `wireless-paper.bin` |
| Heltec Vision Master E213 / E290 | `vision-master-e213.bin` / E290: patrz wyżej |
| Heltec T114 | `heltec_t114` (`.uf2`, `.zip`) |
| T-Beam z SX1276 lub SX1278 | `ttgo_tbeam.bin` |
| T-Beam z SX1262 / SX1268 | `ttgo_tbeam_SX1262.bin` / `ttgo_tbeam_SX1268.bin` |
| T-Beam Supreme / T-Beam 1W | `ttgo_tbeam_supreme.bin` / `T-Beam-1W.bin` |
| LoRa32 V2.1, także T3 V1.6.1 („T-LoRa” w web flasherze) | `ttgo-lora32-v21.bin` |
| T3 S3 V1.3 (SX1262) | `T3_S3_V13.bin` |
| T-Deck / T-Deck Plus / T-Deck Pro | `t_deck.bin` / `t_deck_plus.bin` / `t_deck_pro.bin` |
| T-Connect Pro / T-ETH-Elite | `t_connect_pro.bin` / `T-ETH-ELITE_1262.bin` |
| T-Echo / RAK4631 / Faketec V4 | `t_echo` / `wiscore_rak4631` / `faketec_v4` (`.uf2`, `.zip`) |
| ESP32 DevKitC z E22: 433 / 868 MHz | `E22-DevKitC.bin` / `E22_1262-DevKitC.bin` |
| ESP32 DevKitC z E22 (433 MHz) i szeregowym interfejsem XML, bez konsoli sieciowej | `E22_XML-DevKitC.bin` |
| ESP32-S3 DevKitC z E22: SX1268 (433 MHz) / SX1262 (868 MHz) | `E22_1268_S3-DevKitC-1-N16R8.bin` / `E22_1262_S3-DevKitC-1-N16R8.bin` |
| Ebyte EoRa-S3-400TB | `EoRa-S3-400TB.bin` |
| ESP32 LoRa-APRS z E22 / RA-01 | `esp32-loraprs-e22.bin` / `esp32-loraprs-ra01.bin` |

Na działającym węźle płytkę i wersję kompilacji pokazuje `--id`. Płytka, której tu brakuje, nie ma własnego pliku i nie działa z plikiem innej płytki; możesz o nią poprosić w [zgłoszeniu na GitHubie](https://github.com/icssw-org/MeshCom-Firmware/issues).

## 2. Instalacja

Najprościej jest użyć web flashera, czyli programu do wgrywania w przeglądarce. Inne możliwości to wiersz poleceń i aktualizacja OTA.

> ⚠️ Po 365 dniach od daty kompilacji węzeł przestaje nadawać i odbierać. Aktualizacja rozpoczyna ten okres od nowa.

### ESP32: web flasher

1. Podłącz antenę, a potem połącz moduł z komputerem kablem USB do transmisji danych.
2. Otwórz [esptool.oevsv.at](https://esptool.oevsv.at/) w Chrome, Edge lub Operze.
3. Wybierz dokładnie swoją płytkę i potwierdź port szeregowy.
4. Wgraj firmware i poczekaj na ponowne uruchomienie.

### RAK4631, T114, T-Echo, Faketec: plik UF2

1. Pobierz plik `.uf2` dla swojej płytki z [wydań na GitHubie](https://github.com/icssw-org/MeshCom-Firmware/releases).
2. Uruchom bootloader: jeśli MeshCom już działa, na wszystkich czterech płytkach wystarczy polecenie `--dfu`. W przeciwnym razie naciśnij dwukrotnie przycisk na module RAK4631.
3. Skopiuj plik na dysk USB, który się pojawi. Moduł uruchomi się potem ponownie.

Jak zaktualizować bootloader i skasować pamięć flash w RAK-u, opisuje [instrukcja RAK WisBlock](https://icssw.org/en/rak-wisblock-anleitung/).

### ESP32: wiersz poleceń

Potrzebujesz programu `esptool` (`pip install esptool`). Do aktualizacji wystarczy plik firmware'u twojej płytki z wydań na GitHubie, wgrany pod adres `0xC0000`, na przykład `heltec_wifi_lora_32_V3.bin`. Warunek: węzeł był już raz zainstalowany web flasherem i ma aktualny układ pamięci z Safeboot. Ustawienia zostają zachowane.

```
esptool.py -p <PORT> write_flash 0xC0000 heltec_wifi_lora_32_V3.bin
```

Pełna instalacja zapisuje wszystkich pięć plików:

| Plik | ESP32 | ESP32-S3 |
| --- | --- | --- |
| Bootloader | `0x1000`: `bootloader.bin` | `0x0000`: `bootloader-s3.bin` |
| Tablica partycji | `0x8000`: `partitions.bin` | `0x8000`: `partitions.bin` |
| `otadata.bin` | `0xE000` | `0xE000` |
| Safeboot | `0x10000`: `safeboot.bin` | `0x10000`: `safeboot-s3.bin` |
| Firmware płytki | `0xC0000` | `0xC0000` |

Wyjątki dla ESP32-S3:

- T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro, T-ETH-Elite: `bootloader-s3-16.bin` i `partitions-16MB.bin`
- T3 S3 V1.3, EoRa-S3-400TB: `bootloader-s3-4.bin`

### Aktualizacja przez sieć (ESP32)

1. Wpisz `--ota-update` albo naciśnij przycisk OTA w interfejsie WWW lub w aplikacji. Węzeł uruchomi firmware aktualizacyjny (Safeboot).
2. Otwórz stronę aktualizacji: `http://<CALLSIGN>.local` lub adres IP węzła. Jeśli WiFi nie jest skonfigurowane, przy `--wifiap on` albo gdy z siecią WiFi nie da się połączyć w ciągu 25 sekund, węzeł otwiera punkt dostępowy bez hasła. Nazywa się tak jak znak wywoławczy, a jeśli znak nie jest ustawiony, `MeshCom-OTA`; strona jest wtedy pod adresem `http://192.168.4.1`. Nie trzeba podawać nazwy użytkownika ani hasła.
3. Prześlij plik firmware'u dla swojej płytki.

Jeśli nic nie prześlesz, węzeł po około 3 minutach wraca do poprzedniego firmware'u; wpisz wtedy `--ota-update` jeszcze raz. Jeśli przesyłanie przerwie się w trakcie, węzeł zostaje w firmware aktualizacyjnym i możesz spróbować ponownie.

Strona aktualizacji działa tylko przez WiFi. T-ETH-Elite i T-Connect Pro nie są w tym czasie osiągalne przez Ethernet.

### Aktualizacja z kanału wydań (ESP32)

Jeśli węzeł ma dostęp do Internetu, może sam sprawdzać oficjalne wydania. Zgłasza nowe wersje, ale nie instaluje ich samodzielnie.

| Polecenie | Działanie |
| --- | --- |
| `--update check` | sprawdź, czy jest nowa wersja |
| `--update install` | pobierz nową wersję |
| `--update status` | pokaż postęp i wynik |
| `--update apply` | zastosuj pobraną wersję |

Jeśli węzeł zgłasza `safeboot_too_old` lub `bootloader_dio`, trzeba raz wgrać firmware web flasherem.

Jeśli zgłasza `No connection to GitHub [tls -9984]`, zaktualizuj go raz ręcznie, web flasherem lub na stronie OTA.

### Reset (ESP32)

> ⚠️ Oba polecenia trwale usuwają dane. Znak wywoławczy, WiFi i pozycję trzeba potem wpisać od nowa.

```
esptool.py --port <PORT> erase_region 0x009000 0x005000
esptool.py --port <PORT> erase_flash
```

Pierwszy wiersz kasuje tylko ustawienia, drugi całą pamięć razem z firmware'em.

### Częste pytania o aktualizację

- **Czy muszę kasować pamięć?** Nie. Przy aktualizacji nie wybieraj w web flasherze opcji „Erase”; tylko wtedy ustawienia zostają zachowane. Kasowanie jest potrzebne tylko wtedy, gdy wcześniej działał inny firmware, układ pamięci jest bardzo stary albo ustawienia są nie do użytku.
- **Czy mogę wrócić do starszej wersji?** Tak, zainstaluj tak samo starszy plik z [wydań na GitHubie](https://github.com/icssw-org/MeshCom-Firmware/releases). Ustawienia mogą przy tym przepaść, więc najpierw je zapisz (interfejs WWW, Setup, „Config backup / restore”, jeśli twoja wersja to ma; plik zawiera hasła otwartym tekstem).
- **Płytki nRF52** (RAK4631, T114, T-Echo, Faketec) nie mają aktualizacji przez WiFi ani przez sieć mesh: plik `.uf2` przez USB albo, z bliska, Bluetooth i aplikacja Nordic DFU.
- **Węzeł nie uruchamia się po aktualizacji:** wgraj firmware jeszcze raz przez USB, patrz wyżej.

## 3. Pierwsza konfiguracja

Znak wywoławczy i kraj są obowiązkowe. Fabrycznie ustawiony jest znak `XX0XXX-00`.

### Połączenie z węzłem

- **Konsola USB:** program terminalowy, na przykład PuTTY, 115200 bodów, na porcie COM modułu. Polecenia zaczynają się od `--` i kończą klawiszem Enter.
- **Aplikacja:** Bluetooth, patrz [Łączenie z aplikacją](#łączenie-z-aplikacją).
- **Interfejs WWW:** dopiero po skonfigurowaniu sieci, patrz rozdział 5.

### Łączenie z aplikacją

Połączenie nawiązujesz w aplikacji, a nie w ustawieniach Bluetooth telefonu. Aplikacje znajdziesz na [stronie aplikacji ICSSW](https://icssw.org/en/meshcom-app).

1. Włącz Bluetooth, a na Androidzie także lokalizację.
2. Usuń w ustawieniach telefonu stare parowanie z węzłem.
3. Wyszukaj węzeł w aplikacji i dotknij go. Kod fabryczny to `000000`.

Jednocześnie może być połączona tylko jedna aplikacja. Po `--ble off` Bluetooth działa jeszcze przez 5 minut po każdym uruchomieniu; połącz się w tym czasie i wyślij `--ble on`.

- **Puste hasło WiFi w aplikacji:** węzeł nigdy go nie odsyła. Jeśli ma adres IP (interfejs WWW lub `--wifiset`), nazwa i hasło są poprawne.
- **Android wyświetla „App not installed” (aplikacja nie została zainstalowana):** najpierw usuń starą aplikację, potem zainstaluj ponownie. Aplikacja ze sklepu i plik APK są podpisane różnymi kluczami (stan na 12/2026).

### Ustawienia podstawowe

1. Ustaw znak wywoławczy, najwyżej 9 znaków razem z SSID. ICSSW zaleca `-12` dla bramek i od `-1` w górę dla klientów.

   ```
   --setcall OE0XXX-1
   ```
2. Ustaw kraj. Kod określa parametry radiowe; `EU8` obowiązuje w Austrii i w większości krajów Europy. Stary kod `EU` jest automatycznie zapisywany jako `EU8`.

   ```
   --setctry EU8
   ```
3. Jeśli węzeł nie ma GPS, wpisz pozycję (stopnie dziesiętne, wysokość w metrach).

   ```
   --setlat 48.20800
   --setlon 16.37200
   --setalt 171
   ```

   Jeśli masz odbiornik GPS, użyj zamiast tego `--gps on`.
4. Ustaw strefę czasową, tutaj czas środkowoeuropejski z czasem letnim.

   ```
   --settz CET-1CEST,M3.5.0,M10.5.0/3
   ```
5. Ustaw własny kod Bluetooth, od 100000 do 999999.

   ```
   --btcode 123456
   ```
6. Sprawdź wszystko poleceniami `--info`, `--pos` i `--lora`.

Po ustawieniu znaku wywoławczego lub kraju węzeł po około 15 sekundach uruchamia się ponownie. Kolejne polecenia wpisuj dopiero potem. T-Deck i T-Deck Plus nie uruchamiają się ponownie same; użyj tam `--reboot`.

### Parametry radiowe według kraju

Pasmo wynika ze sprzętu: moduł na 868 MHz prawie nie nadaje na 433 MHz i odwrotnie. Sieci na 433 i 868 MHz nie słyszą się przez radio; łączą je tylko bramki. Jeśli po ponownym uruchomieniu kraj wraca do `EU8`, firmware jest starszy niż 4.40a.11.14.

Wszystkie węzły jednej sieci muszą używać tych samych parametrów. Współczynnik kodowania (CR) wynosi wszędzie 4/6. Węzły `PL` i `EU8` słyszą się więc nawzajem; 434,855 MHz, które aplikacja pokazuje przy `PL`, dotyczy tylko LoRa APRS w [trybie track](#pozycja-i-tryb-track).

| Kod | Częstotliwość (MHz) | Szerokość pasma (kHz) | SF |
| --- | --- | --- | --- |
| `EU8`, `EA`, `PL`, `US` | 433,175 | 250 | 11 |
| `ON` | 433,175 | 125 | 10 |
| `LA` | 433,925 | 125 | 10 |
| `UK`, `UK8` | 439,9125 | 125 | 10 |
| `435` | 435,750 | 250 | 11 |
| `VR2` | 435,775 | 250 | 11 |
| `436` | 436,250 | 250 | 11 |
| `442` | 442,000 | 250 | 11 |
| `868` | 869,525 | 250 | 11 |
| `915` | 906,875 | 250 | 11 |
| `MAN` | ręcznie | ręcznie | ręcznie |

Przy `MAN` obowiązują wartości z `--txfreq`, `--txbw`, `--txsf` i `--txcr`. Za użycie dozwolonej częstotliwości i mocy odpowiada operator.

### Test działania

1. Wpisz `--sendpos`: węzeł natychmiast wysyła swoją pozycję.
2. Wpisz `--mheard`: lista pokazuje stacje odebrane w ciągu ostatnich 12 godzin.
3. Jeśli w zasięgu jest bramka, węzeł pojawi się na [mapie MeshCom](https://meshmap.oevsv.at/).

## 4. Obsługa

Wiadomości idą do wszystkich, do grupy albo bezpośrednio do danego znaku. Od adresata zależy, kto je zobaczy i czy odbiór zostanie potwierdzony.

### Wysyłanie wiadomości

W aplikacji i w interfejsie WWW adresata wpisujesz w polu wiadomości bezpośredniej (DM): puste oznacza wszystkich, poza tym podaj numer grupy albo znak z SSID. Na konsoli USB każda wiadomość zaczyna się od `::`, a adresat stoi w nawiasach klamrowych.

| Adresat | Wpis na konsoli |
| --- | --- |
| Wszyscy | `::Hello all` |
| Grupa 232 | `::{232}Hello OE` |
| Wiadomość bezpośrednia | `::{OE0XXX-1}Hello` |

Pole tekstowe interfejsu WWW mieści 149 bajtów, przy wiadomościach bezpośrednich i grupowych nieco mniej. Litera ze znakiem diakrytycznym zajmuje 2 bajty, emoji zwykle 4.

- **SSID ma znaczenie:** wiadomość bezpośrednia trafia dokładnie do jednego węzła. Wiadomość do `OE0XXX-10` nie dotrze do `OE0XXX-13`.
- **Odpowiadanie w aplikacji:** naciśnij i przytrzymaj wiadomość. „Direct Message” odpowiada bezpośrednio nadawcy; „Reply To” w grupie odpowiada całej grupie.
- **Emoji:** użyj klawiatury emoji w telefonie. Wiele wyświetlaczy węzłów nie potrafi ich pokazać, na przykład na T-Decku; wiadomość i tak dociera bez zmian.

### Stan doręczenia w interfejsie WWW

| Symbol | Znaczenie |
| --- | --- |
| brak symbolu | nie usłyszał jej jeszcze żaden inny węzeł |
| ✓ | usłyszana przez inny węzeł |
| ☑ | potwierdzona |
| ✗ | wiadomość bezpośrednia niepotwierdzona mimo wszystkich powtórzeń |
| ✉ | węzeł magazynujący przechowuje wiadomość bezpośrednią dla adresata |

Grupa nie potwierdza odbioru. Przy wiadomościach do wszystkich i do grup ☑ oznacza tylko, że wiadomość przyjęła bramka, a nie że ktoś ją przeczytał. Przy wiadomościach bezpośrednich ☑ pochodzi od odbiorcy.

### Stan doręczenia w aplikacji

Aplikacja używa innych symboli niż interfejs WWW: ptaszek oznacza tam tylko „wysłano” (stan na 12/2026).

| Symbol w aplikacji | Znaczenie |
| --- | --- |
| ptaszek | wysłano |
| chmurka | inna stacja usłyszała wiadomość i przekazała ją dalej |
| chmurka z ptaszkiem | potwierdzono: przy wiadomościach bezpośrednich przez odbiorcę, w pozostałych przypadkach przez bramkę |
| przekreślona chmurka | tylko wiadomości bezpośrednie: brak potwierdzenia po sześciu minutach; wiadomość mogła mimo to dotrzeć |

Wiadomość bezpośrednia jest nadawana do czterech razy, mniej więcej co 40 sekund. Wiersz w rodzaju `OE0XXX-1 :ack358` to potwierdzenie twojej własnej wiadomości bezpośredniej, a nie tekst od drugiej stacji. Pojawia się na bramkach, gdy potwierdzenie przychodzi przez serwer.

### Grupy

Możesz subskrybować do sześciu grup, oddzielonych średnikami:

```
--setgrc 232;2321;20;9
```

Bez wpisu węzeł pokazuje wszystkie grupy. Wiadomości do wszystkich i wiadomości bezpośrednie widać niezależnie od listy grup; `--nomsgall on` ukrywa wiadomości do wszystkich. `--setgrc` bez wartości usuwa listę; `--info` ją pokazuje.

- Grupa (w niektórych sieciach „talkgroup”) to liczba od 1 do 99999. Nigdzie się nie rejestrujesz, po prostu wpisujesz numer.
- Nie ma symboli wieloznacznych, takich jak `222*`.
- `--setgrc` pomija lub skraca nieprawidłowe wartości bez komunikatu o błędzie; sprawdź wynik poleceniem `--info`.

| Grupa | Obszar |
| --- | --- |
| 9 | lokalnie, tylko przez radio, nie przez serwer |
| od 91 do 99 | lokalnie: serwer ich nie przekazuje (stan na 12/2026) |
| 10 | niemieckojęzyczna, cały świat |
| 20 | Niemcy, Austria, Szwajcaria |
| 232 | Austria |
| od 2321 do 2329 | od OE1 do OE9 |
| 262 | Niemcy |
| od 26200 do 26299 | grupy regionalne w Niemczech |

**Grupa 9** zostaje na radiu: wiadomość dostają tylko stacje osiągnięte bezpośrednio lub przez inne węzły, domyślnie do 4 przeskoków. Bramka nie jest potrzebna. Chmurka z ptaszkiem w aplikacji lub ☑ w interfejsie WWW oznacza tu tylko, że bramka usłyszała wiadomość przez radio.

**„(via BOT)”** na końcu wiadomości, spotykane we włoskich grupach zaczynających się od 222 lub 292: napisano ją w Telegramie i przekazał ją program. Odpowiedzi przez radio też się tam pojawiają (stan na 1 stycznia 2027).

Pełna lista jest na [stronie grup ICSSW](https://icssw.org/en/grc-gruppen-call).

### Jak długo przechowywane są wiadomości?

**Tylko krótko i nie da się tego wydłużyć: granicę wyznacza pamięć płytki. Węzeł jest przeznaczony do pracy z aplikacją i to aplikacja przechowuje wiadomości.**

Węzeł trzyma w pamięci niewielką listę, z której także pozycje i potwierdzenia wypierają starsze wiadomości. Ponowne uruchomienie ją czyści. Interfejs WWW czyta tę samą listę, więc starsze wiadomości i ich symbole doręczenia tam znikają. Przechowuje do 200 wiadomości, dopóki strona jest otwarta w przeglądarce. [Węzeł magazynujący](#węzeł-magazynujący) przechowuje wiadomości bezpośrednie dla innych, nie jest archiwum.

### Którędy poszła moja wiadomość?

Tego nie da się zobaczyć. Wiadomość idzie kilkoma drogami naraz, a pokazana ścieżka to tylko jedna z nich, patrz [Dlaczego ścieżka pokazuje tylko jedną drogę](handbook/04-radio-and-mesh.md#dlaczego-ścieżka-pokazuje-tylko-jedną-drogę).

### Wiadomości z APRS i do APRS

Robi to serwer, a nie firmware (stan na 12/2026, [ICSSW: Unified Messaging](https://icssw.org/en/unified-messaging/)):

- **Z MeshCom do APRS:** wiadomość bezpośrednia do znaku APRS, z tekstem zaczynającym się od `APRS:`, na przykład `APRS:Hello`. Odpowiedź działa także bez `APRS:`, jeśli stacja APRS w ciągu ostatnich 24 godzin pisała do stacji na tym samym serwerze.
- **Z APRS do MeshCom:** wiadomość na pełny znak z SSID; dashboard serwera musi pokazywać węzeł jako online. Nie działa to w przypadku grup.

### Przycisk na urządzeniu

Domyślnie przycisk jest aktywny tylko w T-Beamie (SX1278, SX1262, SX1268, Supreme) i Heltecu V3. Na wszystkich innych płytkach, także na T-Beam 1W, wpisz najpierw `--button on`.

| Naciśnięcie | Większość płytek | T114 i T-Echo |
| --- | --- | --- |
| 1 × krótko | następna wiadomość lub strona stanu | następna strona |
| 2 × krótko | wysłanie pozycji | włączenie lub wyłączenie wyświetlacza |
| 3 × krótko | włączenie lub wyłączenie trybu track | włączenie lub wyłączenie trybu track |
| Długo | włączenie/wyłączenie wyświetlacza albo głębokie uśpienie, zależnie od płytki | T114: głębokie uśpienie; T-Echo: wyłączenie zasilania |

Długie naciśnięcie oznacza głębokie uśpienie w Heltecu V3, V4, Wireless Tracker, Wireless Paper, E213 i LoRa32 V2.1. W E290 tylko odświeża wyświetlacz. W T-Beamie przełącza wyświetlacz; po 3 sekundach następuje głębokie uśpienie.

### Pozycja i tryb track

- `--postime 1800` wysyła pozycję co 1800 sekund. Dozwolone są wartości od 300 do 86400; `0` przywraca domyślne 30 minut. Działa to tylko przy wyłączonym GPS (`--gps off`); przy włączonym GPS węzeł nadaje co 30 minut. Na RAK4631, T114, T-Echo i Faketec wpisz `--postime` dopiero po `--gps off` lub `--track off` albo uruchom potem węzeł ponownie.
- `--posprec 1` zaokrągla twoją pozycję do jednej minuty kątowej, `--posprec exact` wysyła ją dokładnie.
- `--track on` wysyła pozycje zależnie od ruchu (SmartBeaconing) na częstotliwości LoRa APRS. Dodatkowo najwyżej co 5 minut pozycja trafia do sieci MeshCom. Bez fixu GPS, przy kodzie kraju `868` i na LoRa32 V2.1 węzeł nadaje tylko w sieci MeshCom. Częstotliwość LoRa APRS w paśmie 433 MHz to 433,775 MHz: iGate LoRa APRS słyszy te transmisje, węzeł MeshCom nie. Przy kodzie kraju `PL` płytki ESP32 używają 434,855 MHz.

> ⚠️ W trybie track węzeł gorzej odbiera MeshCom i wiadomości mogą przepadać. Nie włączaj go na węzłach stacjonarnych i bramkach.

## 5. Sieć, bramka i HAMNET

Połączenie sieciowe jest potrzebne tylko do interfejsu WWW, bramki i usług sieciowych. Sama praca radiowa go nie wymaga. Płytki ESP32 używają WiFi, T-ETH-Elite i T-Connect Pro także Ethernetu (włączysz go przez `--netmode eth`), a RAK4631 modułu Ethernet (RAK13800).

### WiFi i interfejs WWW (ESP32)

```
--setssid MyWiFi
--setpwd MyPassword
--webserver on
--webpwd WebPassword
--reboot
```

Jeśli węzeł w trakcie sam uruchomi się ponownie, wpisz pozostałe polecenia potem. W tej samej sieci strona otwiera się pod `http://<IP address>`; adres pokazuje `--wifiset`.

Tam, gdzie nie ma WiFi, `--wifiap on` otwiera własny punkt dostępowy węzła o nazwie zgodnej ze znakiem wywoławczym, ze stroną pod `http://192.168.4.1`. Punkt dostępowy nie ma hasła i wyłącza pracę jako bramka.

**Brak adresu IP, choć nazwa WiFi jest poprawna?**

- Tylko 2,4 GHz; płytki nie obsługują 5 GHz.
- Ustaw `--setssid` i `--setpwd` (dla otwartej sieci `--setpwd none`), potem uruchom węzeł ponownie. Bez znaku wywoławczego węzeł nie łączy się z siecią.
- Router musi dopuszczać WPA2; „tylko WPA3” lub wymagane PMF nie wpuszczają węzła.
- Od wersji 4.41a strona otwiera się także pod nazwą DNS; wersje od 4.40a.10.28 do 4.40a.12.02 mogą odpowiadać wtedy „403”.

Interfejs WWW zawiera między innymi informacje, wiadomości, pogodę, pozycję, odebrane stacje (MHeard), trasy, sąsiadów, widmo, zdalne zarządzanie i konfigurację.

### Konfiguracja bramki

To, co inni nazywają „iGate”, w MeshCom jest bramką (gateway). Przekazywanie przez radio (przemiennik, digi) pozostaje włączone.

1. Skonfiguruj WiFi lub Ethernet. T-ETH-Elite i T-Connect Pro domyślnie używają WiFi; `--netmode eth` przełącza na Ethernet, `--netmode wifi` z powrotem. Węzeł za każdym razem uruchamia się ponownie.
2. Wybierz serwer: `--gateway srv OE`. Jeśli bramka jest już włączona, węzeł uruchomi się potem ponownie.
3. Wybierz sieć: `--setnet auto`. Jeśli węzeł ma adres 44.x.x.x, używa sieci HAMNET, w przeciwnym razie Internetu. `hamnet` lub `inet` ustawia sieć na stałe. Węzeł uruchamia się potem ponownie (oprócz T-Deck i T-Deck Plus); poczekaj na to przed następnym poleceniem.
4. Włącz bramkę: `--gateway on`, potem `--reboot`.
5. Sprawdź w [dashboardzie MeshCom](https://meshcom.oevsv.at), czy węzeł się pojawia.

| Kod | Serwer | Internet | HAMNET |
| --- | --- | --- | --- |
| `OE` | Austria i cały świat (domyślny) | meshcom.oevsv.at | 44.143.8.143 |
| `DL` | Niemcy | meshcom.hamnet.network | przez `HC` |
| `HC` | Hamcloud | przez `DL` | 44.148.230.197 |
| `HB` | Szwajcaria | meshcom.emcomm.ch | 44.142.42.59 |
| `IT` | Włochy | meshcom.dig-italia.it | brak |
| `SP` | Polska | sp.meshcom.pl | brak |
| `PA` | Holandia | 44.137.42.40 | 44.137.42.40 |
| `TT` | serwer testowy | 89.185.97.35 | 44.143.8.141 |

**PA z v4.41a.12.24:** ta wersja zna dla PA tylko adres HAMNET. W zwykłej sieci domowej ustaw dodatkowo `--setnet hamnet`, inaczej węzeł pokazuje adres serwera 0.0.0.0. Zanim przejdziesz na inny serwer, wpisz `--setnet auto`.

**Węzeł wraca na `OE`?** Jeśli dotkniesz w aplikacji zielonego ptaszka, nie wybrawszy najpierw innej pozycji, aplikacja wyśle `OE` niezależnie od tego, co pokazuje lista (aplikacja 4.31, stan na 1 stycznia 2027).

- Jeśli twój serwer jest już wyświetlony, ponowne dotknięcie go nic nie daje. Wybierz najpierw inną pozycję, potem swój serwer, a następnie dotknij zielonego ptaszka. Wynik pokazuje strona Info w interfejsie WWW.
- Bez aplikacji: `--gateway srv SP` z kodem swojego serwera albo „Country server” na stronie Setup.
- Starszy firmware nie zna wszystkich serwerów: `IT` wymaga v4.35s, a `HC`, `HB` i `SP` wymagają v4.41a.

**Serwer nie działa?** `--info` pokazuje w wierszu `Server:`, czy odpowiedział w ciągu ostatnich 65 sekund. Jeśli nie, sprawdź najpierw własne połączenie z Internetem lub siecią HAMNET, a potem dashboard serwera. Praca radiowa trwa dalej; węzeł sam ponawia próby i nie przełącza się na inny serwer, patrz [Kiedy bramka jest uznawana za połączoną?](handbook/05-network-and-gateway.md#kiedy-bramka-jest-uznawana-za-połączoną).

Węzeł komunikuje się z serwerem przez UDP, port 1990. Przy `--gateway nopos` bramka nie przekazuje pozycji; `--gateway pos` to cofa.

### Stały adres IP

```
--setownip 192.168.1.50
--setownms 255.255.255.0
--setowngw 192.168.1.1
--setowndns 192.168.1.1
```

To przykładowe wartości dla sieci domowej. W sieci HAMNET użyj adresów przydzielonych przez właściwego koordynatora.

### Inne usługi sieciowe

| Usługa | Port | Włączanie | Zastosowanie |
| --- | --- | --- | --- |
| Konsola sieciowa | TCP 2323 | `--netconsole on` | konsola przez sieć (ESP32) |
| KISS | TCP 8001 | `--kiss on` | podłączanie programów APRS (ESP32) |
| AppLink | TCP 8002 | najpierw `--passwd <password>`, potem `--applink on` | aplikacja przez LAN zamiast Bluetooth |
| Zewnętrzny UDP | UDP 1799 | `--extudpip <IP>`, potem `--extudp on` | wiadomości i wartości pomiarowe jako JSON |

Nie każda płytka ma wszystkie usługi. Na RAK4631 AppLink i zewnętrzny UDP wykluczają się nawzajem. Zewnętrzny UDP przyjmuje tylko adres jednego komputera, nie `255.255.255.255`, patrz [Zewnętrzny UDP](handbook/05-network-and-gateway.md#zewnętrzny-udp). Bez `--passwd` konsola sieciowa jest otwarta dla każdego, a AppLinku nie da się włączyć.

Gdy `--passwd` jest ustawione, zwykły program telnet nie zaloguje się do konsoli sieciowej; użyj `python3 tools/hmac_connect.py <IP address> --ask` z repozytorium firmware'u.

### Hasła i zdalne zarządzanie

Są trzy oddzielne zabezpieczenia:

| Do czego | Polecenie | Długość | Nie pamiętasz? |
| --- | --- | --- | --- |
| Bluetooth | `--btcode` | 6 cyfr | ustaw nowy kod przez USB; `000000` wyłącza ochronę |
| Interfejs WWW | `--webpwd` | do 19 znaków | ustaw nowe hasło przez USB lub aplikację; `none` je usuwa |
| Konsola sieciowa, AppLink, zdalne zarządzanie, KISS (z `--kiss auth on`) | `--passwd` | do 14 znaków | ustaw nowe hasło przez USB lub aplikację; `none` je usuwa, wtedy konsola sieciowa i KISS już o nie nie pytają |

Strona aktualizacji (OTA) nie pyta o hasło.

Gdy `--passwd` jest ustawione, `--remotemgmt on` zezwala na zdalne zarządzanie przez radio. Polecenia wpisujesz na stronie „Remote” własnego węzła, razem z hasłem węzła docelowego. Są podpisane, ale nie zaszyfrowane, i dozwolony jest tylko stały zestaw, na przykład ponowne uruchomienie, moc nadawania oraz włączanie i wyłączanie bramki. `--rmstrictsecurity on` (opcjonalne, domyślnie wyłączone) blokuje nadawców po nieudanych próbach.

> ⚠️ Używaj tych usług tylko we własnej sieci lub w sieci HAMNET i nigdy nie wystawiaj ich do Internetu. Połączenia nie są szyfrowane.

## 6. Czujniki i funkcje dodatkowe

Czujniki włącza się pojedynczo; ich wartości są wysyłane razem z pozycją albo jako telemetria. `--help` pokazuje, które czujniki obsługuje płytka.

### Czujniki

| Czujnik | Mierzy | Polecenie |
| --- | --- | --- |
| BME280 | temperaturę, wilgotność, ciśnienie | `--bme on` |
| BMP280 | temperaturę, ciśnienie | `--bmp on` |
| BMP390 | temperaturę, ciśnienie | `--390 on` |
| BME680 | temperaturę, wilgotność, ciśnienie, gaz | `--680 on` |
| CCS811 | ekwiwalent CO₂ | `--811 on` |
| AHT20, SHT21 | temperaturę, wilgotność | `--aht20 on`, `--sht21 on` |
| DS18B20, DHT11, DHT22 | temperaturę, DHT także wilgotność | `--onewire on`, dla DHT dodatkowo `--dht 11` lub `--dht 22` |
| INA226 | napięcie, prąd | `--ina226 on` |
| LTR390 (tylko ESP32, nie na płytkach z e-papierem ani T-Deck Pro) | indeks UV | `--uv on` |
| Anemometr (tylko ESP32, nie na płytkach z e-papierem ani T-Deck Pro) | prędkość wiatru | `--wind on` |

`--showI2C` wypisuje podłączone urządzenia I²C, `--weather` pokazuje bieżące wartości. Odchyłki skoryguj przez `--tempoff in 1.5` (wewnątrz) lub `--tempoff out 1.5` (na zewnątrz).

**Podłączenie (I²C).** Zasil czujnik napięciem 3,3 V i połącz go z SDA i SCL płytki.

Piny SDA i SCL każdej płytki oraz czujniki, których brakuje w jej firmware: [tabela pinów](handbook/07-sensors-telemetry-weather.md#podłączanie-czujnika).

**Czujnik nie został znaleziony:**

1. `--showI2C` pokazuje, czy pod danym adresem coś odpowiada. Jeśli nie, sprawdź zasilanie, SDA i SCL.
2. Włącz czujnik jego poleceniem.
3. `--wx` pokazuje za czujnikiem `found` lub `error`; przy INA226 tylko `on` lub `off`, przy czym `off` zaraz po włączeniu oznacza, że go nie znaleziono.

Adresy: BME280 pod 0x76 (T-Echo: 0x77), BMP280 pod 0x77, BME680 pod 0x76 lub 0x77, BMP390 pod 0x77, AHT20 pod 0x38, INA226 pod 0x40 (inne adresy: [INA226](handbook/07-sensors-telemetry-weather.md#ina226)). Jeśli BME280 lub BMP280 ma ten drugi adres, użyj drugiego polecenia: `--bme on` szuka pod 0x76, `--bmp on` pod 0x77; typ czujnika węzeł rozpoznaje sam. BME680 nie może pracować razem z BME280 ani BMP280.

### Stacja pogodowa w APRS-IS (ESP32)

Mając WiFi i Internet, węzeł przekazuje swoje wartości pogodowe wprost do APRS-IS. Stacja pogodowa potrzebuje własnego znaku z SSID, innego niż znak węzła.

```
--aprswxcall OE0XXX-13
--aprsis pass 12345
--aprswxint 10
--aprswx on
```

### Węzeł magazynujący

Węzeł magazynujący przechowuje wiadomości bezpośrednie dla stacji, które są w tej chwili nieosiągalne. `--store own`, `list` lub `heard` określa, dla kogo; `--storetime` ustawia od 1 do 168 godzin, `--mbox` pokazuje zawartość. `list` korzysta ze znaków z `--storecall`. Skrzynka istnieje tylko na płytkach ESP32-S3 oraz na RAK4631, T114, T-Echo i Faketec, nie ma jej na płytkach z klasycznym ESP32, takich jak T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 i Heltec V2.

### Akumulator i oszczędzanie energii

- `--lowpower on` obniża zegar procesora do 80 MHz (ESP32, nie T-Deck i T-Deck Plus), na starszych płytkach po ponownym uruchomieniu. Heltec V3, Wireless Stick V3, Wireless Paper, E22 z ESP32-S3, LoRa32 V2.1 i T-Beam (SX1278, SX1262, SX1268) dodatkowo śpią między pakietami, gdy WiFi i GPS są wyłączone; LoRa32 i T-Beam tylko wtedy, gdy wyłączony jest też Bluetooth.
- `--ble off` i `--wifi off` wyłączają części radiowe. Bluetooth działa jeszcze przez 5 minut po każdym uruchomieniu, więc pozostaje drogą dostępu do węzła. Jeśli nie zostałaby żadna droga dostępu, węzeł odmawia; `--ble off confirm` lub `--wifi off confirm` wyłącza mimo to.
- `--display off` wyłącza wyświetlacz, `--display on` włącza go z powrotem. Naciśnięcie przycisku lub przychodząca wiadomość wybudza go na chwilę, wiadomości nie przy `--msgwake off`. Na Heltec Wireless Tracker wymaga to v4.40a lub nowszej. Ikony i klawisze T-Decka: [T-Deck i T-Deck Plus](handbook/08-devices-and-power-saving.md#t-deck-i-t-deck-plus).
- `--maxv 4.12` ustawia napięcie, które liczy się jako 100 %.

W **T-Beam 1W** firmware ogranicza nastawę mocy nadawania zależnie od zasilania: 19 dBm przy akumulatorze o napięciu co najmniej 7,2 V, 18 dBm poniżej tej wartości, 16 dBm bez akumulatora. Za tym stoi jeszcze wzmacniacz, więc moc wyjściowa jest odpowiednio większa (zmierzono około 32 dBm przy nastawie 19).

### Brzęczyk

Podłączony brzęczyk sygnalizuje wiadomości, a wiadomości bezpośrednie znakiem wywoławczym nadawanym alfabetem Morse'a. Na płytkach ESP32 ustaw najpierw pin: `--beep pin <GPIO>`, potem `--beep on`. T-Deck i T-Deck Plus mają własne dźwięki; `--mute on` je wycisza.

## 7. Wykaz poleceń

Ten wybór wystarcza do normalnej pracy. Pełną listę dla twojej płytki wypisuje `--help` na konsoli.

### Wyświetlanie

| Polecenie | Pokazuje |
| --- | --- |
| `--info` | węzeł, firmware, dane podstawowe |
| `--pos` | pozycję i czas |
| `--lora` | parametry radiowe |
| `--mheard` | odebrane stacje, 12 godzin |
| `--path` | trasy według nadawcy |
| `--neighbours` | macierz sąsiadów |
| `--weather` | temperaturę, wilgotność, ciśnienie |
| `--nodeset`, `--wifiset`, `--seset`, `--aprsset` | ustawienia węzła, sieci, czujników, APRS |

### Węzeł

| Polecenie | Działanie |
| --- | --- |
| `--setcall <callsign>` | znak wywoławczy z SSID, uruchamia węzeł ponownie |
| `--setname <name>` | imię operatora |
| `--setctry <code>` | kraj i parametry radiowe, uruchamia węzeł ponownie |
| `--setgrc <n;n;…>` | do sześciu grup |
| `--settz <rule>` | strefa czasowa z czasem letnim |
| `--utcoff <hours>` | stałe przesunięcie względem UTC, usuwa `--settz` |
| `--btcode <code>` | kod Bluetooth, `000000` wyłącza ochronę |
| `--reboot` | ponowne uruchomienie |
| `--deepsleep` | głębokie uśpienie |
| `--cleanflash` | kasuje wszystkie ustawienia, uruchamia węzeł ponownie |

### Radio i mesh

| Polecenie | Działanie |
| --- | --- |
| `--txpower <dBm>` | moc nadawania, zakres zależy od płytki |
| `--mesh on/off` | przekazywanie wiadomości innych stacji |
| `--maxhop 1-6` | zasięg własnych tekstów w przeskokach, domyślnie 4 |
| `--blockcall <list>` | blokuje znaki wywoławcze, zastępuje całą listę; `none` ją czyści |
| `--sendpos` | natychmiast wysyła pozycję |
| `--sendhey` | natychmiast wysyła beacon HEY |
| `--spectrum` | skanuje widmo (większość płytek ESP32 z SX126x; nie Heltec V4, EoRa-S3-400TB, E22 z ESP32-S3, T-Deck Pro, T5 E-Paper) |

### APRS i pozycja

| Polecenie | Działanie |
| --- | --- |
| `--setlat`, `--setlon`, `--setalt` | stała pozycja i wysokość |
| `--gps on/off` | odbiornik GPS |
| `--track on/off` | SmartBeaconing |
| `--postime <s>` | odstęp między pozycjami |
| `--symid <character>`, `--symcd <character>` | tablica symboli APRS i symbol |
| `--aprscomment <text>` | komentarz, w eter idzie 25 bajtów |

### Sieć

| Polecenie | Działanie |
| --- | --- |
| `--setssid`, `--setpwd` | dane dostępu do WiFi, `none` usuwa |
| `--wifiap on/off` | własny punkt dostępowy |
| `--webserver on/off` | interfejs WWW |
| `--webpwd <password>` | hasło interfejsu WWW |
| `--gateway on/off` | praca jako bramka |
| `--gateway srv <code>` | serwer bramki |
| `--setnet auto/inet/hamnet` | sieć do serwera |
| `--passwd <password>` | hasło węzła do usług sieciowych i zdalnego zarządzania |

Niektóre wartości protokołu są w wydaniach ustalone na stałe i nie można ich zmienić, na przykład `--shortpath`, `--pingtime` i `--nbrrelay`. Węzeł odpowiada wtedy `[ERR];locked`.

## 8. Rozwiązywanie problemów

Większość problemów wyjaśniają `--info`, `--lora` i `--mheard`. Najczęstsze są na górze.

| Problem | Sprawdź |
| --- | --- |
| Węzeł odmawia aktualizacji | naładuj akumulator; przy `safeboot_too_old` lub `bootloader_dio` użyj web flashera. Więcej: [pytania o aktualizację](#częste-pytania-o-aktualizację) |
| Brak węzła na mapie | [sprawdź pozycję i bramkę](#brak-węzła-na-mapie) |
| Brak stacji w `--mheard`, nikt mnie nie słyszy | [sprawdź odbiór, nadawanie i antenę](#nikogo-nie-słyszę-nikt-mnie-nie-słyszy) |
| WiFi bez adresu IP | 2,4 GHz, nazwa i hasło, WPA2, patrz [WiFi](#wifi-i-interfejs-www-esp32) |
| Interfejs WWW nieosiągalny | `--webserver on`, dane dostępu do WiFi, ponowne uruchomienie, adres IP przez `--wifiset` |
| Bramki nie ma w dashboardzie | `--gateway on`, serwer i `--setnet`, port UDP 1990 w zaporze, wiersz `Server:` w `--info`, patrz [bramka](#konfiguracja-bramki) |
| GPS nie ustala pozycji | `--pos` pokazuje na przykład `SAT: 7 - fix - HDOP 1.4`; `nofix` oznacza, że nie ma jeszcze użytecznej pozycji. Pozycja liczy się dopiero przy więcej niż 5 satelitach i HDOP poniżej 6 (RAK4631 i Faketec: więcej niż 4, poniżej 3; tam i na stronie GPS urządzenia T-Deck Pro HDOP jest podawany razy 100, więc 140 oznacza 1,4). Poczekaj kilka minut pod gołym niebem |
| Aplikacja nie paruje się z węzłem | połącz się w aplikacji, usuń stare parowanie, kod Bluetooth, `--ble on`, tylko jedna aplikacja, patrz [Łączenie z aplikacją](#łączenie-z-aplikacją) |
| Wyświetlacz ciemny lub nieczytelny | `--display on`; na OLED `--contrast 1-255`; cienie poprzedniego obrazu na E290 oznaczają zwykle [niewłaściwy plik](handbook/08-devices-and-power-saving.md#płytki-z-e-papierem); znaki, których nie ma w czcionce (na przykład polskie litery), są zastępowane |
| Polecenie jest odrzucane lub nie działa | zacznij od dwóch łączników `--` bez spacji między nimi i zakończ klawiszem Enter; powtórz polecenia pominięte podczas nadawania; `--help` wypisuje polecenia płytki |
| Znak wywoławczy jest odrzucany | najwyżej 9 znaków razem z SSID, w zapisie takim jak `OE0XXX-1` |
| Wiadomość nie jest wysyłana | na konsoli zacznij od `::`; nie na własny znak |
| Grupa pozostaje pusta | lista grup w `--setgrc`; grupa 9 działa tylko przez radio |
| Zły czas | ustaw `--settz`; czas pochodzi z GPS, sieci lub radia |
| `No connection to GitHub` z `tls -9984` | wersja v4.41a.12.24 i starsze nie znają nowego certyfikatu GitHuba, głównie na płytkach bez PSRAM, takich jak Heltec V3. Zaktualizuj raz web flasherem lub przez `--ota-update` do wersji nowszej niż v4.41a.12.24; ponowne uruchomienie nie pomaga |

### Brak węzła na mapie

- Bez zapisanej pozycji i bez fixu GPS węzeł nie wysyła pozycji. Sprawdź przez `--pos`, wyślij przez `--sendpos`.
- Sygnał węzła musi odbierać bramka połączona z serwerem. Pozycje pokonują najwyżej 2 przeskoki.
- Pierwsza pozycja wychodzi od 100 do 130 sekund po starcie, potem domyślnie co 30 minut. Jeśli węzeł nie ma do tego czasu ani zapisanej pozycji, ani fixu GPS, następna próba nastąpi dopiero po tym odstępie; gdy fix już jest, użyj `--sendpos`.
- Przy `--gateway off` węzeł nadal nadaje przez radio, ale pojawia się tylko wtedy, gdy słyszy go inna bramka. „HF-only” na mapie MeshCom oznacza: nie jest bramką (stan na 12/2026).
- Jeśli chcesz podawać pozycję mniej dokładnie, patrz `--posprec` w części [Pozycja i tryb track](#pozycja-i-tryb-track).

### Nikogo nie słyszę, nikt mnie nie słyszy

1. **Czy węzeł odbiera?** `--mheard` i wiersz `RXSIL` w `--info`, patrz [sprawdzanie odbioru](handbook/04-radio-and-mesh.md#sprawdzanie-odbioru).
2. **Czy nadaje?** `--sendpos` albo wyślij wiadomość do grupy 9. ✓ w interfejsie WWW oznacza, że usłyszał ją inny węzeł.
3. **Czy ktoś jest w zasięgu?** Spójrz na [mapę MeshCom](https://meshmap.oevsv.at/). Potem popraw antenę: właściwe pasmo, pionowo, na zewnątrz i wysoko, krótki kabel. To daje więcej niż moc nadawania.

### Zgłoś problem

Zgłaszaj błędy jako [issue na GitHubie](https://github.com/icssw-org/MeshCom-Firmware/issues) i podaj:

- wersję i datę kompilacji, płytkę i układ radiowy, wynik `--info`
- co jest włączone (bramka, GPS, czujniki) i jak firmware został wgrany (z kasowaniem czy bez)
- przy problemach z Bluetooth telefon i wersję aplikacji
- kroki prowadzące do błędu
- log jako plik tekstowy, nagrany przy 115200 bodów web flasherem lub programem terminalowym

Najpierw usuń hasła, kod Bluetooth (wiersz `BTCODE`), znaki innych stacji i pozycje.

## Źródła

- [Firmware MeshCom na GitHubie](https://github.com/icssw-org/MeshCom-Firmware): README, dokumenty w `docs/` i kod źródłowy, commit `c009a43` z 30 grudnia 2026
- [ICSSW: instrukcje MeshCom 4.0](https://icssw.org/en/meshcom-4-0-anleitungen/)
- [ICSSW: grupy](https://icssw.org/en/grc-gruppen-call)
- [ICSSW: zdalne zarządzanie](https://icssw.org/en/remote-fernverwaltung/)
- [Aplikacja MeshCom](https://icssw.org/en/meshcom-app)

Informacje o poleceniach pochodzą z kodu źródłowego i nie zostały wypróbowane na węźle.
