# Aktualizowanie firmware'u

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · stan na 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do [rozdziału 2, Instalacja](../USER_MANUAL.md#2-instalacja).

## Firmware wygasa po 365 dniach

> ⚠️ Po 365 dniach od daty kompilacji węzeł już nie nadaje ani nie odbiera. Aktualizacja rozpoczyna ten okres od nowa.

Od 30 dni przed tym terminem przypominają o tym wyświetlacz, interfejs WWW i `--info`. Dzięki temu w eterze nie zostają bez nadzoru zapomniane węzły ze starym firmware'em ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Zaplanuj więc raz w roku aktualizację węzłów pracujących bez obsługi.

## Która metoda jest dla ciebie?

| Metoda | Płytki | Kiedy |
| --- | --- | --- |
| Web flasher przez USB | ESP32 | pierwsza instalacja, potrzebny nowy bootloader lub nowy Safeboot |
| Auto Update | ESP32 z dostępem do Internetu | zwykła aktualizacja na odległość |
| Strona OTA (Safeboot) | ESP32 | własny plik firmware'u, sieć bez Internetu |
| Plik UF2 przez USB | RAK4631, T114, T-Echo, Faketec | wszystkie aktualizacje |

RAK4631, T114, T-Echo i Faketec można zaktualizować tylko na miejscu, przez USB albo przez Bluetooth aplikacją Nordic DFU. Przez sieć mesh to nie działa.

## Aktualizacja bez kasowania

**Przy aktualizacji web flasherem nie kasuj pamięci (Erase). Tylko wtedy ustawienia zostają zachowane.** Auto Update i strona OTA niczego nie kasują.

Kasowanie jest potrzebne tylko wtedy, gdy na płytce był wcześniej inny firmware, węzeł ma jeszcze bardzo stary układ pamięci bez Safeboot albo ustawienia stały się nie do użytku. Potem skonfiguruj węzeł od nowa.

## Powrót do poprzedniej wersji

Jest to możliwe: zainstaluj starszy plik ze [strony wydań](https://github.com/icssw-org/MeshCom-Firmware/releases) web flasherem, przez stronę OTA lub jako plik UF2. Auto Update proponuje tylko nowsze wersje. Najpierw [zapisz ustawienia](02-console-clock-settings.md#zapisywanie-i-przenoszenie-ustawień), bo starsza wersja nie zawsze je przejmuje.

## Węzeł po wgraniu jest ciemny lub milczy

Zwykle pomaga ponowne wgranie właściwego pliku. Krok po kroku:

1. **ESP32, poczekaj kilka minut.** Węzeł może być w Safeboot. Jeśli firmware jest nieuszkodzony, Safeboot uruchomi go ponownie po 3 minutach bez przesyłania. W przeciwnym razie prześlij plik jeszcze raz przez [stronę OTA](../USER_MANUAL.md#aktualizacja-przez-sieć-esp32).
2. **Po wgraniu przez USB** naciśnij raz przycisk reset, nie trzymając przycisku BOOT.
3. **Sprawdź plik:** czy zgadza się płytka i układ radiowy? T-Beam ma osobne pliki dla SX1278, SX1262 i SX1268, E290 dla [dwóch wyświetlaczy](../USER_MANUAL.md#obsługiwany-sprzęt). Potem wgraj jeszcze raz web flasherem przez USB, bez Erase.
4. **T-Beam 1W**, który po aktualizacji pokazuje tylko punkt dostępowy programu aktualizującego (nazwany znakiem wywoławczym, a bez znaku `MeshCom-OTA`): wgraj raz web flasherem, patrz `bootloader_dio` w części [Komunikaty błędów](#komunikaty-błędów).
5. **RAK4631:** naciśnij dwukrotnie przycisk na module i [skopiuj plik UF2 jeszcze raz](../USER_MANUAL.md#rak4631-t114-t-echo-faketec-plik-uf2).

Jeśli to nie pomoże, zapisz log konsoli USB (115200 bodów) jako plik tekstowy i [zgłoś błąd](../USER_MANUAL.md#8-rozwiązywanie-problemów).

## Auto Update (ESP32)

Mniej więcej raz dziennie węzeł sprawdza na GitHubie najnowsze wydanie i je zgłasza. Instaluje je tylko na polecenie ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Na stronie Info przycisk prowadzi przez sprawdzenie, pobranie i ponowne uruchomienie; polecenia konsoli są w [instrukcji obsługi](../USER_MANUAL.md#aktualizacja-z-kanału-wydań-esp32).

- Przed instalacją obraz jest sprawdzany przez SHA-256 i CRC.
- `--autoupdate auto` jest zablokowane. Polecenia `--autoupdate delay`, `day` i `time` zapisują harmonogram, który w trybie `notify` niczego nie uruchamia.
- Na wielu płytkach Bluetooth jest w czasie aktualizacji wstrzymany. Aplikacja łączy się potem ponownie ([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)).

### Komunikaty błędów

| Komunikat | Przyczyna | Rozwiązanie |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | GitHub zmienił 26 grudnia 2026 urząd certyfikacji; firmware sprzed [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) go nie zna | raz web flasher lub strona OTA; ponowne uruchomienie nie pomaga |
| `Not enough free memory` | za mało pamięci wewnętrznej, przede wszystkim T-Deck z dźwiękiem i ESP32 bez PSRAM | zainstaluj firmware z [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) |
| `safeboot_too_old` | Safeboot w pamięci flash jest za stary | web flasher |
| `bootloader_dio` | ESP32-S3 ze starym bootloaderem | web flasher |

Pierwszy komunikat dotyczy przede wszystkim płytek bez PSRAM, na przykład Heltec V3 i T-Beam. Wydanie `v4.41a.12.24` nie zawiera jeszcze poprawki.

## Strona OTA w Safeboot (ESP32)

Safeboot to mały firmware, który tylko przyjmuje aktualizacje.

- Pliki dla niewłaściwego układu są odrzucane, węzeł zostaje wtedy w Safeboot ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). To sprawdzenie nie wykrywa niewłaściwej płytki z tym samym układem. Nazwę pliku sprawdź więc samodzielnie.
- Oprócz `.bin` Safeboot przyjmuje też skompresowane pliki `.autoupdate` z wydania ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- Płytki z e-papierem znów przechodzą do programu aktualizującego dopiero od [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405). Wcześniej węzeł wracał do zwykłego firmware'u; wtedy pomaga tylko web flasher.
- Te funkcje należą do samego Safeboot. Aktualizacja przez sieć odnawia tylko firmware, a nie Safeboot. Nowy Safeboot trafia na węzeł tylko przez web flasher lub `esptool`.

`--id` podaje płytkę i nazwę kompilacji, a tym samym właściwy plik.

## Bootloader i tablica partycji dla poszczególnych płytek

Od [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442) T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro i T-ETH-Elite mają własny bootloader i własną tablicę partycji: `bootloader-s3-16.bin` i `partitions-16MB.bin`. Jeśli wgrywasz wszystko przez `esptool`, użyj ich zamiast plików ogólnych. Adresy pozostają te same (bootloader `0x0000`, tablica partycji `0x8000`). LilyGo T3 S3 V1.3 i EoRa-S3-400TB wymagają `bootloader-s3-4.bin` z ogólnym plikiem `partitions.bin`. Wszystkie pozostałe płytki ESP32-S3 używają `bootloader-s3.bin` i `partitions.bin`, nawet jeśli mają większą pamięć flash. Pierwszy start T-Decka po użyciu web flashera trwa zauważalnie dłużej.

## Co ustawić ponownie po aktualizacji

Przy wszystkich wymienionych tu wersjach ustawienia zostają zachowane. Wyjątki, zależnie od poprzedniej wersji:

| Dotyczy | Po aktualizacji | Powód |
| --- | --- | --- |
| T-Beam z SX127x, LoRa32 V2.1, na których działała pierwsza kompilacja `v4.41a.12.24` z 25 grudnia 2026 (wydanie zbudowano tego samego dnia na nowo pod tym samym numerem) | w razie potrzeby `--txpower 20` (patrz [moc nadawania](04-radio-and-mesh.md)) | ta kompilacja ograniczała moc do 17 dBm i zapisywała tę wartość; obecna znów dopuszcza 20 dBm ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| Celowo wyłączony INA226 | ustaw raz ponownie `--ina226 off` | dopiero teraz zapisuje się to na stałe ([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| Wartości INA226 w pozycji | `--ina226 tx on` | domyślnie jest teraz wyłączone ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Stacja bez GPS na poziomie morza | `--setalt 0` | zapisane 0 liczy się jako „nieustawione” ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Heltec V3 i RAK4631 z `--lowpower on` | w razie potrzeby wyłącz osobno WiFi, GPS i wyświetlacz | `--lowpower` już ich nie wyłącza ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| DHT11, DHT22, LPS22 z korektą | sprawdź `--tempoff in` | zapisana korekta teraz działa ([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

Przed większymi aktualizacjami [zapisz ustawienia](02-console-clock-settings.md#zapisywanie-i-przenoszenie-ustawień).

---

[Instrukcja obsługi](../USER_MANUAL.md) · [Konsola, czas i ustawienia](02-console-clock-settings.md) →
