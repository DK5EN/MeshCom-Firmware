# Szczegółowe rozdziały instrukcji obsługi

<!-- translation-note -->

[English](../../../handbook/README.md) · [Deutsch](../../../handbuch/README.md) · [Italiano](../../it/handbook/README.md) · [Français](../../fr/handbook/README.md) · **Polski** · [Español](../../es/handbook/README.md) · [Português](../../pt/handbook/README.md) · [Ελληνικά](../../el/handbook/README.md) · [日本語](../../ja/handbook/README.md)

> To tłumaczenie powstało z pomocą AI na podstawie angielskiego oryginału i nie zostało jeszcze sprawdzone przez rodzimego użytkownika języka. W razie wątpliwości obowiązuje [wersja angielska](../../../handbook/README.md).

<!-- /translation-note -->

[← Instrukcja obsługi](../USER_MANUAL.md) · stan na 31 grudnia 2026 · Firmware 4.41a (`dev`)

Instrukcja obsługi opisuje konfigurację i codzienne użytkowanie. Te dokumenty dodają szczegóły z włączonych pull requestów (PR). Numery takie jak #1453 prowadzą do odpowiedniego PR.

| Dokument | Treść | Rozdział instrukcji |
| --- | --- | --- |
| [Aktualizowanie firmware'u](01-firmware-update.md) | Wygaśnięcie po 365 dniach, Auto Update, komunikaty błędów, co trzeba zrobić po aktualizacji | [2](../USER_MANUAL.md#2-instalacja) |
| [Konsola, czas i ustawienia](02-console-clock-settings.md) | Ponowne uruchomienia, źródła czasu, prywatność, reset | [3](../USER_MANUAL.md#3-pierwsza-konfiguracja) |
| [Wiadomości, doręczanie i węzły magazynujące](03-messages-and-store-node.md) | Powtórzenia, długość tekstu, kolejka, skrzynka, ping | [4](../USER_MANUAL.md#4-obsługa) |
| [Radio, mesh i sąsiedztwo](04-radio-and-mesh.md) | Przekazywanie, beacony, sąsiedzi, moc nadawania, widmo | [4](../USER_MANUAL.md#4-obsługa) |
| [Sieć, bramka i zdalne zarządzanie](05-network-and-gateway.md) | Awaria serwera, tryb sieci, interfejs WWW, AppLink, UDP, KISS, zdalne zarządzanie | [5](../USER_MANUAL.md#5-sieć-bramka-i-hamnet) |
| [Pozycja, GPS i tryb track](06-position-gps-track.md) | GPS, wysokość, zawartość beaconu, track | [4](../USER_MANUAL.md#pozycja-i-tryb-track) |
| [Czujniki, telemetria i pogoda](07-sensors-telemetry-weather.md) | Poszczególne czujniki, piny, telemetria, APRS-IS | [6](../USER_MANUAL.md#6-czujniki-i-funkcje-dodatkowe) |
| [Urządzenia, wyświetlacz i oszczędzanie energii](08-devices-and-power-saving.md) | Pobór prądu, akumulator, T114, T-Deck, mapy, brzęczyk, diody LED | [4 i 6](../USER_MANUAL.md#akumulator-i-oszczędzanie-energii) |

Uwzględniono zamknięte PR do [#1464](https://github.com/icssw-org/MeshCom-Firmware/pull/1464) włącznie. Wiele starszych PR nie ma opisu i nie mogło nic wnieść. Tam, gdzie PR są ze sobą sprzeczne, obowiązuje kod w gałęzi `dev`, commit `c009a43`. Na potrzeby tych dokumentów niczego nie wypróbowano na urządzeniu.
