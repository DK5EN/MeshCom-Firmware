# Wiadomości, doręczanie i węzły magazynujące

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · stan na 31 grudnia 2026 · Firmware 4.41a (`dev`)

Szczegółowy rozdział do [rozdziału 4, Obsługa](../USER_MANUAL.md#4-obsługa) i do części [Węzeł magazynujący](../USER_MANUAL.md#węzeł-magazynujący).

## Droga wiadomości bezpośredniej

1. Węzeł wysyła wiadomość i czeka na potwierdzenie od odbiorcy.
2. Jeśli nie nadejdzie, powtarza ją do trzech razy w odstępach 40 sekund. Razem to cztery transmisje w nieco ponad dwie minuty ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).
3. Odbiorca pokazuje wiadomość tylko raz, ale potwierdza każde powtórzenie.
4. Jeśli potwierdzenie nie nadejdzie, wiadomość jest uznawana za niedoręczoną (✗).

Od [#1168](https://github.com/icssw-org/MeshCom-Firmware/pull/1168) każde powtórzenie ma nowy identyfikator. Dzięki temu węzły pośrednie przekazują je ponownie. Węzły z bardzo starym firmware'em mogą z tego powodu pokazać tekst kilka razy.

Wiadomości do wszystkich i do grup nie mają potwierdzenia od odbiorcy.

Na bramce w aplikacji może pojawić się wiersz w rodzaju `OE0XXX-1 :ack358`. To nie jest nowa wiadomość, lecz potwierdzenie twojej wiadomości bezpośredniej. Przyszło przez serwer.

## Długość tekstu

- W aplikacji, interfejsie WWW i na T-Decku długość wpisu liczy się w bajtach: 149 bajtów, przy wiadomościach bezpośrednich i grupowych minus adresat. Litera ze znakiem diakrytycznym zajmuje 2 bajty, emoji zwykle 4 ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)).
- Przy dużym `--maxhop` węzeł odrzuca bardzo długie teksty, bo każdy węzeł pośredni wydłuża ramkę. Wcześniej były po drodze obcinane ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)).
- Znaki, których wyświetlacz nie potrafi pokazać, są upraszczane, na przykład `ł` do `l` ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)). Nadawany tekst pozostaje bez zmian.

## Kolejka nadawcza

Węzeł nadaje tylko wtedy, gdy kanał jest wolny. Do tego czasu wiadomości czekają w kolejce. Interfejs WWW pokazuje ją jako „TX queue”.

| Co czeka | Wygasa po |
| --- | --- |
| własne teksty i wiadomości oczekujące na potwierdzenie | nie wygasa z powodu czasu oczekiwania |
| przekazywane teksty | 300 s |
| beacony HEY | 180 s |
| pozycje | 120 s |
| przekazywane potwierdzenia | 90 s |

Jeśli wysyłasz za dużo i za szybko, własny węzeł odpowiada ci kodami Q. Nigdy nie idą one w eter ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115), [#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)):

| Komunikat | Znaczenie |
| --- | --- |
| `QRS` | wysyłaj wolniej |
| `QRT` | przestań wysyłać, kolejka pełna |
| `QTA` | wiadomość została odrzucona |
| `QRV` | znowu gotowy |

## Węzeł magazynujący w szczegółach

Węzeł magazynujący przechowuje wiadomości bezpośrednie dla stacji, które są w tej chwili nieosiągalne. Doręcza je, gdy tylko znów usłyszy adresata bezpośrednio. Dostępny na płytkach ESP32-S3, RAK4631, T114, T-Echo i Faketec ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).

| Ustawienie | Działanie | Domyślnie |
| --- | --- | --- |
| `--store off` | wyłączony | tak |
| `--store own` | adresaci z tym samym znakiem co węzeł, dowolny SSID | |
| `--store list` | znaki z `--storecall`, najwyżej 16 | |
| `--store heard` | adresaci słyszani w ciągu ostatnich 12 godzin | |
| `--storetime 1-168` | czas przechowywania w godzinach | 24 |
| `--storeslots 1-50` | liczba miejsc | 50 |
| `--storenotice on/off` | powiadomienie `:sto` do nadawcy | on |

Tak przebiega doręczanie:

- dziewięć prób w nieco ponad siedem minut, potem godzina przerwy
- najwyżej 20 akcji na godzinę i żadnej przy zajętości kanału powyżej 25 %
- węzeł kończy, gdy tylko adresat potwierdzi albo inny węzeł doręczy tę samą wiadomość

> ℹ️ Skrzynka jest tylko w pamięci operacyjnej. Ponowne uruchomienie usuwa wszystkie przechowywane wiadomości. Nie jest to też archiwum do późniejszego czytania: starych wiadomości nie da się z niej pobrać.

Bramka ze skrzynką przyjmuje też wiadomości bezpośrednie z serwera ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Z firmware'em sprzed [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257) węzeł magazynujący mógł godzinami powtarzać tę samą wiadomość; zaktualizuj takie węzły.

Do własnej łączności zwykle wystarcza `--store own`. `--store heard` nadaje się dla dobrze położonych węzłów pracujących na stałe.

## Ping

```
--pingcall OE0XXX-1
--ping start
--ping stop
--pingcall none
```

Celem jest zawsze znak wywoławczy, nie grupa ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Odstęp i liczba są stałe. Wynik zostaje na wyświetlaczu przez 10 sekund ([#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280)). W trybie track węzeł nie wysyła pingów, ale odpowiada na pingi innych ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

Dopóki cel pingu jest ustawiony, węzeł nie wysyła ani `HEY`, ani `HN`, także po ponownym uruchomieniu. `--ping stop` kończy tylko pingi. Po teście wpisz więc `--pingcall none`.

## Ukrywanie niechcianego ruchu

- `--blockcall OE0XXX` odrzuca wszystko, co pochodzi od tego znaku lub przez niego przeszło, z dowolnym SSID; `--blockcall OE0XXX-5` blokuje tylko ten SSID. Wpis zastępuje całą listę: najwyżej 16 pozycji oddzielonych przecinkami. `none` czyści listę, samo `--blockcall` ją pokazuje ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--nomsgall on` ukrywa wiadomości do wszystkich: na wyświetlaczu, w aplikacji i w interfejsie WWW. Węzeł nadal je jednak przekazuje.
- `--nopmother on` nie przekazuje wiadomości bezpośrednich innych stacji do zewnętrznego UDP i KISS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

---

← [Konsola, czas i ustawienia](02-console-clock-settings.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Radio, mesh i sąsiedztwo](04-radio-and-mesh.md) →
