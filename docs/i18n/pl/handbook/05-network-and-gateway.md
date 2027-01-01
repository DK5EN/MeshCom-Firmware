# Sieć, bramka i zdalne zarządzanie

[← Instrukcja obsługi](../USER_MANUAL.md) · [Wszystkie szczegółowe rozdziały](README.md) · Stan na: 31 grudnia 2026 · Firmware 4.41a (`dev`)

Więcej szczegółów do [rozdziału 5, Sieć, bramka i HAMNET](../USER_MANUAL.md#5-sieć-bramka-i-hamnet).

## Kiedy bramka jest uznawana za połączoną?

To, co gdzie indziej nazywa się iGate, w MeshCom jest bramką (gateway). Jest uznawana za połączoną tylko wtedy, gdy w ciągu ostatnich 65 sekund nadeszła odpowiedź z serwera. Sam adres IP nie wystarcza ([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329)). `--info` i strona Info pokazują w wierszu `Server:` drogę (Internet lub HAMNET) i to, czy serwer odpowiada.

Gdy serwer przestaje działać, dzieje się tak:

| Po | Reakcja |
| --- | --- |
| 65 s | Bramka wyrejestrowuje się u sąsiadów i pracuje dalej jako zwykły węzeł ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| 3 minutach | Otwiera połączenie na nowo z innym portem lokalnym, potem znów po kolejnych 6, 12 i 24 minutach, a dalej co 30 minut ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| do 20 minut | Wiadomości tekstowe są przechowywane i wysyłane raz po powrocie serwera ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)). |

Zmiana portu pomaga przy routerach, które po awarii trzymają martwy wpis NAT. Wymaga to, aby wychodzący UDP do portu 1990 serwera był dozwolony z dowolnego portu lokalnego. Pozycje, wartości pomiarowe, potwierdzenia doręczenia i polecenia zdalnego zarządzania nie są przechowywane. Bufor jest mały: około 10 wiadomości na starszych płytkach ESP32, mniej więcej sześć razy tyle na ESP32-S3 i RAK4631. Gdy jest pełny, przepadają najstarsze.

## Serwer nie odpowiada

**Jeśli wiersz `Server:` dłużej niż 65 sekund pokazuje brak odpowiedzi (`no response`), połączenie z serwerem jest przerwane.** Radio i mesh działają dalej.

1. Jeśli w wierszu widać `no IP address`, sprawdź najpierw [WiFi](#wifi-się-nie-łączy) lub Ethernet.
2. Sprawdź własny Internet lub HAMNET, na przykład innym urządzeniem w tej samej sieci.
3. Zobacz w [dashboardzie MeshCom](https://meshcom.oevsv.at), czy widać jeszcze inne bramki na tym samym serwerze. Jeśli ich też brakuje, usterka leży prawdopodobnie po stronie serwera.

Węzeł sam ponawia próby, ale nigdy z własnej inicjatywy nie przechodzi na inny serwer.

## Tryb sieci

| Polecenie | Droga do serwera |
| --- | --- |
| `--setnet auto` | HAMNET, jeśli własny adres to 44.x.x.x, w przeciwnym razie Internet |
| `--setnet hamnet` | zawsze HAMNET |
| `--setnet inet` | zawsze Internet |

Po każdym z tych poleceń węzeł uruchamia się ponownie, oprócz T-Deck i T-Deck Plus. Jeśli serwer nie ma adresu w wybranej sieci, węzeł bierze inny: `IT` i `SP` idą zawsze przez Internet, `HC` staje się w Internecie `DL`, a `DL` w sieci HAMNET `HC`.

`--sethamnet` i `--setinet` to stare nazwy `--setnet hamnet` i `--setnet inet` i działają tak samo ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)). W wydaniu `v4.41a.12.24` serwer `PA` jest osiągalny tylko przy `--setnet hamnet`; nowszy firmware zna też jego adres w Internecie. Przy stałym adresie IP na RAK4631 `--setowndns` działa od [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316).

## WiFi

- **Otwarte WiFi:** `--setssid <Name>`, `--setpwd none`, potem `--reboot`.
- **Nadzór:** Węzeł co 30 sekund sprawdza, czy router odpowiada. Jeśli nie, łączy się ponownie, później uruchamia na nowo sieć, a na koniec samego siebie ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- **Nazwa w routerze:** Węzeł zgłasza się swoim znakiem wywoławczym ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157)).
- **MTU:** Domyślnie 1280. Zmieniaj `--mtu` tylko wtedy, gdy strony zawieszają się w tunelu lub w sieci HAMNET ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)).
- **Moc nadawania WiFi:** `--wifitxpower 2-20`, domyślnie 15 dBm ([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355)).

### WiFi się nie łączy

**Zwykle błędna jest nazwa sieci lub hasło albo router nie pasuje do węzła.**

- Płytki ESP32 obsługują tylko 2,4 GHz, nie 5 GHz.
- Router ustawiony na „tylko WPA3” albo z wymaganym PMF (protected management frames, ochrona ramek zarządzających) nie wpuszcza węzła. Ustaw WPA2 lub tryb mieszany WPA2/WPA3.
- Ustaw na nowo `--setssid` i `--setpwd` i poczekaj na [ponowne uruchomienie](02-console-clock-settings.md#jak-zachowuje-się-konsola). Wielkość liter ma znaczenie.
- Bez znaku wywoławczego lub po `--wifiap on` węzeł otwiera własne WiFi, zamiast łączyć się z routerem. `--wifiap off` to kończy, `--wifi on` włącza z powrotem wyłączone WiFi.
- Jest adres IP, ale nie ma strony WWW: ustaw `--webserver on`; `--wifiset` pokazuje adres.
- Otwarcie strony pod nazwą DNS daje „403”: wersje od 4.40a.10.28 do 4.40a.12.02 odrzucają niektóre nazwy. Zaktualizuj firmware.

## Interfejs WWW

- **Logowanie:** Hasło nie idzie przez sieć otwartym tekstem. Pięć nieudanych prób w ciągu minuty blokuje logowanie na 60 sekund; po 4 godzinach bez dostępu sesja się kończy ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
- **Bez `--webpwd`** każdy w sieci LAN może zmieniać ustawienia. Obca strona internetowa też może to zrobić przez przeglądarkę użytkownika w sieci LAN ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Dlatego zawsze ustaw hasło.
- **Strona Pins:** pokazuje przypisanie wszystkich pinów i przypisuje czujniki ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- **Wygląd:** tryb jasny i ciemny na wszystkich stronach ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).

## Konsola sieciowa

`--netconsole on` otwiera na płytkach ESP32 konsolę na TCP 2323. Najpierw ustaw `--passwd`: bez tego hasła każdy w sieci ma pełny dostęp bez logowania. Gdy hasło jest ustawione, węzeł wymaga logowania, przy którym samo hasło nie jest przesyłane; zwykły telnet wtedy nie wystarcza. Odpowiedni program jest w repozytorium:

```
python3 tools/hmac_connect.py <IP address> --ask
```

Chronione jest tylko logowanie, reszta ruchu idzie otwartym tekstem. Nowe logowanie przejmuje zawieszoną starą sesję ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)).

## AppLink: aplikacja przez LAN

```
--passwd <password>
--applink on
```

**W aplikacji** (4.31 lub nowsza, firmware v4.41a lub nowszy; węzeł i telefon w tej samej sieci):

1. Połącz się przez Bluetooth, wpisz dane WiFi w ustawieniach węzła i otwórz kartę „Connect”.
2. Na karcie „Use over LAN” wpisz hasło węzła. Jeśli węzeł jeszcze go nie ma, aplikacja je ustawi.
3. Dotknij „Use over LAN”. Aplikacja włącza AppLink i przechodzi na WiFi.

Potem wybieraj u góry karty „LAN” zamiast „Bluetooth”. Jednocześnie może być połączona tylko jedna aplikacja.

Bez `--passwd` AppLink pozostaje zatrzymany; `--applink` zgłasza wtedy `no password` ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)). Węzły ESP32 same pojawiają się w wyszukiwaniu LAN aplikacji. Przy problemach z logowaniem `--applinkdebug on` pokazuje przyczynę na konsoli USB. Na RAK4631 AppLink i zewnętrzny UDP wykluczają się nawzajem: zanim włączysz jedno, wyłącz drugie przez `--extudp off` lub `--applink off`.

## Zewnętrzny UDP

Programy w sieci LAN wymieniają z węzłem wiadomości JSON przez port 1799. Na płytkach ESP32 i na RAK4631 z Ethernetem konfigurujesz to w dwóch krokach:

```
--extudpip <adres IP komputera, na którym działa program>
--extudp on
```

- Wpisz adres komputera, na którym działa na przykład MeshDash lub WebDesk, a nie adres węzła.
- Jest dokładnie jeden adres docelowy.
- Wysyłana wiadomość może mieć najwyżej 150 bajtów, a adresat (znak lub grupa) najwyżej 9 znaków.
- Jeśli dwa twoje węzły słyszą się przez radio, zwykle wystarczy adres docelowy na jednym z nich: przekazuje on także to, co słyszy od drugiego.

Przykłady:

- Podawanie wartości pomiarowych: [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md). Jeśli węzeł ma włączony i wykryty BME280, BMP280, BMP390, AHT20 lub SHT21, odrzuca wszystkie wartości z zewnątrz. BME680, CCS811, DS18B20 i DHT nie blokują: wartości własne i podawane nadpisują się wtedy nawzajem. Nie podawaj w takim przypadku niczego, co czujnik mierzy sam ([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063)).
- Wysyłanie wiadomości. Od [#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244) pojawiają się one także w czacie WWW węzła.
- Odczyt stanu doręczenia: [ack-status-extudp.html](../../../ack-status-extudp.html).

**Brak danych po aktualizacji?** Od v4.41a węzeł celowo odrzuca adresy rozgłoszeniowe, takie jak `255.255.255.255` lub `192.168.1.255` ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Adres zapisany wcześniej też już nie działa: wpisz adres komputera.

- Powód: wiele węzłów wysyłało w ten sposób wszystko, co słyszały, do całej sieci, co powodowało pętle.
- Odrzucane są także adresy multicast, `0.0.0.0` i własny adres węzła.
- Nadaj komputerowi w routerze stały adres, żeby adres docelowy pozostawał właściwy.

Na ESP32 adres docelowy może być nazwą.

## KISS

KISS przez TCP 8001 łączy programy APRS i packet radio ([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151)).

- `--kiss tx on` pozwala programowi nadawać. Węzeł go ogranicza, żeby nie zajął sieci ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- `--kiss auth on` wymaga ustawionego `--passwd`.
- Szczegóły: [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md).

## Zdalne zarządzanie przez radio

**Najpierw przygotuj węzeł docelowy, dopóki masz do niego dostęp, potem steruj nim z interfejsu WWW własnego węzła.** Węzeł docelowy nie potrzebuje do tego WiFi i może to być także płytka nRF52, na przykład T114.

1. Na węźle docelowym wpisz przez USB lub aplikację:

```
--passwd <password>
--remotemgmt on
```

2. Na własnym węźle (ESP32 lub RAK4631 z Ethernetem) otwórz stronę „Remote”.
3. W „Choose a node” (wybierz węzeł) wpisz znak i hasło węzła docelowego. „Remember” (zapamiętaj) zachowuje jedno i drugie, dla najwyżej trzech węzłów ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
4. Najpierw naciśnij „Refresh status”. Jeśli nadejdzie odpowiedź, hasło i droga radiowa są w porządku. Jeśli węzeł docelowy zgłasza, że liczniki się nie zgadzają, pomaga „Re-sync counter”.
5. Wybierz polecenie i poczekaj na odpowiedź. Między dwoma poleceniami zachowaj co najmniej 10 sekund przerwy.

Przez radio nie zmienisz hasła ani nie zaktualizujesz firmware'u na płytkach nRF52. Docelowy węzeł ESP32 może się sam zaktualizować tylko wtedy, gdy ma własny dostęp do Internetu.

| Grupa | Możliwości |
| --- | --- |
| Akcje | ponowne uruchomienie, stan, wysłanie pozycji lub beaconu track |
| Przełączanie | GPS, track, wyświetlacz, LED, bramka, mesh, wyjście przekaźnikowe i wolne piny |
| Ustawianie | moc nadawania, imię, tekst APRS, pozycja, lista blokad, aktualizacja |
| Odczyt | radio, czujniki, kolejka, skrzynka, odebrane stacje, sieć |

- Polecenia są podpisane i chronione przed ponownym odtworzeniem, ale ich treść może przeczytać każdy. Jest to zgodne z zasadami krótkofalarstwa.
- `--rmstrictsecurity on` to opcjonalna dodatkowa ochrona, domyślnie wyłączona. Po trzech odrzuconych poleceniach blokuje nadawcę na 5 minut.
- Jeśli wyłączysz bramkę zdalnego węzła, dotrzesz do niego potem już tylko przez radio.

---

← [Radio, mesh i sąsiedztwo](04-radio-and-mesh.md) · [Instrukcja obsługi](../USER_MANUAL.md) · [Pozycja, GPS i tryb track](06-position-gps-track.md) →
