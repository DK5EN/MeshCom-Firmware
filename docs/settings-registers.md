# Settings-Register-Referenz (`config.json`)

Stand 2026-12-25. Referenz für die Register, die `GET /config.json` exportiert und `POST /config` wieder
importiert.

Die Feldtabelle ist das X-Makro `CFG_FIELD_LIST` in `src/config_json.h` mit dem plattformabhängigen Zusatz
`CFG_FIELD_LIST_PLATFORM`. Export und Import laufen beide darüber, eine zweite Liste gibt es nicht. Dieselbe
Tabelle plus `SETTINGS_PERSIST_ONLY_LIST` (`src/settings_schema.h`) bestimmt, was gespeichert wird.

## Kurzfassung

- **127 Register auf ESP32, 120 auf nRF52** (120 gemeinsam, 7 nur ESP32).
- **Gespeichert wird auf beiden Plattformen nach Schlüssel** (ESP32: NVS, nRF52: Datei mit Schlüsseln,
  `src/nrf52/settings_store_nrf52.cpp`). Die Reihenfolge im C-Struct ist kein Datenformat.
- **Ein Register ohne Leser:** `node_gpsbaud` (§3).
- **Vier Schlüssel heißen anders als ihr C-Member** (§4).
- **Fünf Register enthalten ein Geheimnis im Klartext** (§5).
- **Beim Laden wird enger geprüft als beim Import** (§6).

## 1. Register nach Bereich

Spalten: **Key** = NVS-Key-String (ESP32) / Feldname im Export-JSON (identisch auf beiden
Plattformen, siehe §7); **Member** = C-Member in
`s_meshcom_settings`; **Typ (Größe)** = `CfgType` aus der Tabelle, bei String-/Char-Feldern die
deklarierte Puffergröße; **Import-Bereich** = `lo..hi` aus der Tabelle, `—` = `CFG_NORANGE`
(beim Import nicht auf einen Bereich geprüft); **Hinweis** = Flags aus §3–§6 dieses Dokuments.

### A. Identität & APRS-Symbol

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis            |
| ------------ | ------------ | ----------- | -------------- | ------------------ |
| `node_call`  | `node_call`  | string (10) | —              | Rufzeichen         |
| `node_short` | `node_short` | string (6)  | —              | Shortname          |
| `node_symid` | `node_symid` | char (1)    | —              | APRS-Symboltabelle |
| `node_symcd` | `node_symcd` | char (1)    | —              | APRS-Symbolcode    |

### B. Position

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis                         |
| ------------ | ------------ | ----------- | -------------- | ------------------------------- |
| `node_lat`   | `node_lat`   | double      | -90..90        |                                 |
| `node_lon`   | `node_lon`   | double      | -180..180      |                                 |
| `node_alt`   | `node_alt`   | int         | -1000..40000   | -1 = nicht gesetzt, siehe unten |
| `node_lat_c` | `node_lat_c` | char (1)    | —              | Hemisphäre N/S                  |
| `node_lon_c` | `node_lon_c` | char (1)    | —              | Hemisphäre E/W                  |

Höhe: -1 heißt "nicht gesetzt", 0 und negative Werte sind echte Höhen. Die GPS-Höhe wird gespeichert, wenn
das GPS eingeschwungen ist, danach nur bei mehr als 5 m Änderung und höchstens einmal je Stunde
(`src/alt_qnh.h`). Ohne Höhe gibt es kein QNH.

### C. Staging-WLAN & allgemeine Bitmasken

| Key          | Member             | Typ (Größe) | Import-Bereich | Hinweis                                          |
| ------------ | ------------------ | ----------- | -------------- | ------------------------------------------------ |
| `node_ssid`  | `node_ossid`       | string (40) | —              | **Schlüssel weicht ab** (§4)                     |
| `node_pwd`   | `node_opwd`        | string (40) | —              | **Schlüssel weicht ab** (§4), **Geheimnis** (§5) |
| `node_honly` | `node_hamnet_only` | int         | 0..3           | Netz des Gateway-Servers, siehe unten            |
| `node_sset`  | `node_sset`        | int         | 0..65535       | Bitmaske                                         |
| `node_maxv`  | `node_maxv`        | float       | 0..20          |                                                  |

`node_honly` (`src/gw_servers.h`, Befehl `--setnet`): 0 = nicht gesetzt (Internet, beim statisch
konfigurierten nRF52 mit 44er-Adresse Hamnet), 1 = Hamnet erzwungen, 2 = automatisch (Hamnet bei eigener
44er-Adresse, sonst Internet), 3 = Internet erzwungen. Ältere Firmware kennt nur 0 und 1 und macht aus 2 und 3
den Wert 1 (Hamnet). Vor einem Rückschritt deshalb auf 0 oder 1 stellen. Eine Sicherung mit 2 oder 3 lehnt
ältere Firmware beim Import ab.

### D. Externe Anbindung & Hop-Limit

| Key            | Member         | Typ (Größe) | Import-Bereich  | Hinweis |
| -------------- | -------------- | ----------- | --------------- | ------- |
| `node_extern`  | `node_extern`  | string (40) | —               |         |
| `max_hop_text` | `max_hop_text` | int         | 1..6, 0 erlaubt |         |

### E. Funkparameter

| Key          | Member       | Typ (Größe) | Import-Bereich                    | Hinweis             |
| ------------ | ------------ | ----------- | --------------------------------- | ------------------- |
| `node_power` | `node_power` | int         | `TX_POWER_MIN..MAX`, Escape `-20` | **Boot-Clamp** (§6) |
| `node_freq`  | `node_freq`  | float       | 0..1e9                            | **Boot-Clamp** (§6) |
| `node_bw`    | `node_bw`    | float       | 0..500                            | **Boot-Clamp** (§6) |
| `node_sf`    | `node_sf`    | int         | 0..12                             | **Boot-Clamp** (§6) |
| `node_cr`    | `node_cr`    | int         | 0..8                              | **Boot-Clamp** (§6) |

### F. APRS-Freitext & Bitmaske 2

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis       |
| ------------ | ------------ | ----------- | -------------- | ------------- |
| `node_atxt`  | `node_atxt`  | string (40) | —              | APRS-Freitext |
| `node_sset2` | `node_sset2` | int         | 0..65535       | Bitmaske      |

### G. Diverses I/O & Zeitzone

| Key           | Member        | Typ (Größe) | Import-Bereich | Hinweis                                                                                            |
| ------------- | ------------- | ----------- | -------------- | -------------------------------------------------------------------------------------------------- |
| `node_owgpio` | `node_owgpio` | int         | 0..99          |                                                                                                    |
| `node_utcof`  | `node_utcoff` | float       | -12..14        | mit gesetztem `node_tz` abgeleitet                                                                 |
| `node_tz`     | `node_tz`     | string (40) | —              | POSIX-TZ-Regel (TZ-01), leer = fester `node_utcoff`; Import prüft nur die Länge, nicht `tzParse()` |

### H. MCP17-I/O-Erweiterung

| Key                            | Member                    | Typ (Größe)                         | Import-Bereich | Hinweis                                  |
| ------------------------------ | ------------------------- | ----------------------------------- | -------------- | ---------------------------------------- |
| `node_mcp17`                   | `node_mcp17io`            | int                                 | —              | unvalidiert (Bitmaske/IO-Konfig)         |
| `node_mcp17o`                  | `node_mcp17out`           | int                                 | —              | unvalidiert                              |
| `node_mcp17i`                  | `node_mcp17in`            | int                                 | —              | unvalidiert                              |
| `node_mcp170` … `node_mcp1715` | `node_mcp17t[0]` … `[15]` | string (16 je Element, 16 Elemente) | —              | 16 Register, ein Text-Label je MCP17-Pin |

### I. Gruppen-Codes

| Key                       | Member                | Typ (Größe) | Import-Bereich | Hinweis                      |
| ------------------------- | --------------------- | ----------- | -------------- | ---------------------------- |
| `node_gcb0` … `node_gcb5` | `node_gcb[0]` … `[5]` | int × 6     | —              | unvalidiert (Gruppennummern) |

### J. Land, Tracking, Präambel

| Key          | Member              | Typ (Größe) | Import-Bereich | Hinweis             |
| ------------ | ------------------- | ----------- | -------------- | ------------------- |
| `node_ctry`  | `node_country`      | int         | 0..20          | **Boot-Clamp** (§6) |
| `node_track` | `node_track_freq`   | float       | 0..1e9         |                     |
| `node_pream` | `node_preamplebits` | int         | 0..1024        |                     |

### K. Softserial

| Key          | Member           | Typ (Größe) | Import-Bereich | Hinweis |
| ------------ | ---------------- | ----------- | -------------- | ------- |
| `node_ss_rx` | `node_ss_rx_pin` | int         | 0..99          |         |
| `node_ss_tx` | `node_ss_tx_pin` | int         | 0..99          |         |
| `node_ss_bd` | `node_ss_baud`   | int         | 0..1000000     |         |

### L. Positions-Intervall, Netzkonsolen-Passwort, BT, Taster

| Key            | Member            | Typ (Größe) | Import-Bereich | Hinweis                                                 |
| -------------- | ----------------- | ----------- | -------------- | ------------------------------------------------------- |
| `node_postime` | `node_postime`    | int         | 0..86400       | 0 = Vorgabe; beim Laden 1..299 auf 300                  |
| `node_passwd`  | `node_passwd`     | string (15) | —              | **Geheimnis** (§5): Konsolen- und Fernwartungs-Passwort |
| `node_sset3`   | `node_sset3`      | int         | 0..65535       | Bitmaske                                                |
| `bt_code`      | `bt_code`         | int         | 0..999999      | **Geheimnis** (§5): BLE-Pairing-Code                    |
| `node_bpin`    | `node_button_pin` | int         | 0..99          |                                                         |

### M. Eigenes Netzwerk (statische IP)

| Key            | Member         | Typ (Größe) | Import-Bereich | Hinweis                                                                     |
| -------------- | -------------- | ----------- | -------------- | --------------------------------------------------------------------------- |
| `node_ownip`   | `node_ownip`   | string (20) | —              |                                                                             |
| `node_owngw`   | `node_owngw`   | string (20) | —              |                                                                             |
| `node_ownms`   | `node_ownms`   | string (20) | —              | Netzmaske                                                                   |
| `node_name`    | `node_name`    | string (20) | —              | Hostname                                                                    |
| `node_webpwd`  | `node_webpwd`  | string (20) | —              | **Geheimnis** (§5): Web-GUI-Passwort                                        |
| `node_webhost` | `node_webhost` | string (64) | —              | Öffentlicher Hostname für den Web-Guard (`--webhost`, #1323), leer = keiner |

### N. Lokales WLAN

| Key          | Member      | Typ (Größe) | Import-Bereich | Hinweis                                                         |
| ------------ | ----------- | ----------- | -------------- | --------------------------------------------------------------- |
| `node_lssid` | `node_ssid` | string (33) | —              | **Schlüssel weicht ab** (§4)                                    |
| `node_lpwd`  | `node_pwd`  | string (64) | —              | **Schlüssel weicht ab** (§4), **Geheimnis** (§5): WLAN-Passwort |

### O. Analogsensor (generisch)

| Key           | Member               | Typ (Größe) | Import-Bereich | Hinweis                       |
| ------------- | -------------------- | ----------- | -------------- | ----------------------------- |
| `node_apin`   | `node_analog_pin`    | int         | 0..99          |                               |
| `node_afakt`  | `node_analog_faktor` | float       | —              |                               |
| `node_parm`   | `node_parm`          | string (50) | —              |                               |
| `node_unit`   | `node_unit`          | string (50) | —              |                               |
| `node_format` | `node_format`        | string (50) | —              |                               |
| `node_eqns`   | `node_eqns`          | string (50) | —              |                               |
| `node_values` | `node_values`        | string (50) | —              |                               |
| `node_ptime`  | `node_parm_time`     | int         | 0..1800        | Minuten; beim Laden in 5..120 |

### P. WiFi-Sendeleistung & Relay-Rufzeichen

| Key          | Member            | Typ (Größe) | Import-Bereich | Hinweis |
| ------------ | ----------------- | ----------- | -------------- | ------- |
| `node_wifip` | `node_wifi_power` | int         | 0..100         |         |
| `node_ucall` | `node_lora_call`  | string (10) | —              |         |

### Q. Analogsensor-Kalibrierung

| Key          | Member               | Typ (Größe) | Import-Bereich | Hinweis |
| ------------ | -------------------- | ----------- | -------------- | ------- |
| `node_aak`   | `node_analog_alpha`  | float       | —              |         |
| `node_aslo`  | `node_analog_slope`  | float       | —              |         |
| `node_aoff`  | `node_analog_offset` | float       | —              |         |
| `node_atten` | `node_analog_atten`  | float       | —              |         |

### R. Gateway-Server

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis                                              |
| ------------ | ------------ | ----------- | -------------- | ---------------------------------------------------- |
| `node_gwsrv` | `node_gwsrv` | string (3)  | —              | Länderkürzel des Gateway-Servers, `src/gw_servers.h` |

### S. Temperatur-Offsets

| Key           | Member           | Typ (Größe) | Import-Bereich | Hinweis                                                     |
| ------------- | ---------------- | ----------- | -------------- | ----------------------------------------------------------- |
| `node_tmpiof` | `node_tempi_off` | float       | -50..50        |                                                             |
| `node_tmpoof` | `node_tempo_off` | float       | -50..50        |                                                             |
| `node_tswap`  | `node_temp_swap` | int         | 0..1           | `--tempswap on/off`: Hauptsensor in `/O=`, zweiter in `/T=` |

### T. Strommessung

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis |
| ------------ | ------------ | ----------- | -------------- | ------- |
| `node_shunt` | `node_shunt` | float       | 0..10          |         |
| `node_imax`  | `node_imax`  | float       | 0..1000        |         |
| `node_isamp` | `node_isamp` | int         | 0..15          |         |

### U. Eigene Nameserver / Display

| Key             | Member          | Typ (Größe) | Import-Bereich | Hinweis                                                                   |
| --------------- | --------------- | ----------- | -------------- | ------------------------------------------------------------------------- |
| `node_owndns`   | `node_owndns`   | string (20) | —              |                                                                           |
| `node_contrast` | `node_contrast` | int         | 0..255         | Display-Kontrast, kein Netzwerkfeld — Tabellenposition der Quelle folgend |
| `node_ownntp`   | `node_ownntp`   | string (40) | —              |                                                                           |

### V. GPS & Netzmodus

| Key             | Member          | Typ (Größe) | Import-Bereich | Hinweis             |
| --------------- | --------------- | ----------- | -------------- | ------------------- |
| `node_gpsbaud`  | `node_gpsbaud`  | uint32      | 1200..921600   | **ohne Leser** (§3) |
| `node_netmode`  | `node_netmode`  | int         | 0..1           |                     |
| `node_gpsdebug` | `node_gpsdebug` | int         | 0..3           |                     |

### W. Relay & Via

| Key          | Member       | Typ (Größe) | Import-Bereich | Hinweis                                         |
| ------------ | ------------ | ----------- | -------------- | ----------------------------------------------- |
| `node_relay` | `node_relay` | int         | 0..65535       | Bitmaske                                        |
| `node_via`   | `node_via`   | string (40) | —              |                                                 |
| `node_sset4` | `node_sset4` | int         | 0..65535       | Bitmaske, u. a. `0x4000` Board-LED dauerhaft an |

### X. APRS-Multicast & Ping

| Key             | Member          | Typ (Größe) | Import-Bereich | Hinweis                                                                                                                                                      |
| --------------- | --------------- | ----------- | -------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `node_aprsmc`   | `node_aprsmc`   | string (10) | —              |                                                                                                                                                              |
| `node_pingtime` | `node_pingtime` | int         | 0..86400       | beim Laden 0 oder 30..300                                                                                                                                    |
| `node_pingcall` | `node_pingcall` | string (10) | —              |                                                                                                                                                              |
| `node_pingmax`  | `node_pingmax`  | int         | 0..100         | beim Laden höchstens 5                                                                                                                                       |
| `node_ethmtu`   | `node_ethmtu`   | int         | 1280..1500     | MTU auf allen Boards, Default 1280 (`--mtu`, Alias `--ethmtu`; RAK: W5100S-MSS = MTU − 40, Issues #1183/#1190); ESP32 und Safeboot: lwIP-netif-MTU (NMTU-01) |

### X2. Store-Node: STOR-Ankündigung

| Key         | Member      | Typ (Größe) | Import-Bereich | Hinweis                                                                               |
| ----------- | ----------- | ----------- | -------------- | ------------------------------------------------------------------------------------- |
| `node_stor` | `node_stor` | int         | 0..1           | `--stor on/off`, Default 0; in Produktions-Builds nur abschaltbar (`src/prod_lock.h`) |

### X3. Remote-Management (RM1)

| Key       | Member    | Typ (Größe) | Import-Bereich | Hinweis                                                                                                                            |
| --------- | --------- | ----------- | -------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| `node_rm` | `node_rm` | int         | 0..1           | `--remotemgmt on/off`, Default 0; wirkt nur mit nicht leerem `node_passwd` (`docs/rm1-commands.md`); nicht per Fernwartung setzbar |

### X4. Firmware-Auto-Update (AU)

| Key            | Member         | Typ (Größe) | Import-Bereich | Hinweis                                                                                                    |
| -------------- | -------------- | ----------- | -------------- | ---------------------------------------------------------------------------------------------------------- |
| `node_autoupd` | `node_autoupd` | int         | 0..2           | 0 aus, 1 prüfen und melden. 2 (automatisch) ist gesperrt und wird beim Laden zu 1. Nur ESP32 wertet es aus |
| `node_updchan` | `node_updchan` | int         | 0..1           | `--updchan prod/dev`, 0 = prod; ohne Dev-Kanal im Build beim Laden 0. Nur ESP32 wertet es aus              |
| `node_audelay` | `node_audelay` | int         | 0..7           | `--autoupdate delay`, Tage nach dem Release, Default 3                                                     |
| `node_auday`   | `node_auday`   | int         | 0..7           | `--autoupdate day`, 0 = kein fester Wochentag, 1..7 = Mo..So                                               |
| `node_autime`  | `node_autime`  | int         | 0..1439        | `--autoupdate time`, Minute des Tages (Ortszeit), Default 180                                              |

### Y. Positionsrahmen, Relais, Gateway

| Key               | Member            | Typ (Größe) | Import-Bereich | Hinweis                                                                                                |
| ----------------- | ----------------- | ----------- | -------------- | ------------------------------------------------------------------------------------------------------ |
| `node_gwphone`    | `node_gwphone`    | bool        | —              | `--gwphone on/off`: Gateway über das Telefon, Default aus                                              |
| `node_rmstrict`   | `node_rmstrict`   | int         | 0..1           | `--rmstrictsecurity on/off`: Sperre nach Fehlversuchen der Fernwartung, Default 0                      |
| `node_inatx`      | `node_inatx`      | bool        | —              | `--ina226 tx`: INA226-Werte im Positionsrahmen, Default an                                             |
| `node_ina226off`  | `node_ina226off`  | int         | 0..1           | `--ina226 off` = 1; 0 = ein gefundener Chip wird benutzt, Default 0                                    |
| `node_posparmk`   | `node_posparmk`   | bool        | —              | `--posparmkeep on/off`, Default aus                                                                    |
| `node_uvtag`      | `node_uvtag`      | bool        | —              | `--uvtag on/off`, Default aus                                                                          |
| `node_posvals`    | `node_posvals`    | string (16) | —              | `--posvalues`: gewählte Werte im Positionsrahmen; leer = klassischer Rahmen                            |
| `node_relaynoise` | `node_relaynoise` | bool        | —              | `--relaynoise on/off`: Weiterleitung wartet bei Eigenrauschen länger, Default an (`src/relay_noise.h`) |
| `node_pospre`     | `node_pospre`     | int         | 0..4           | Rundung der Position: 0 genau, 1 = 0,01', 2 = 0,1', 3 = 1', 4 = 10' (`src/pos_precision.h`)            |

### Z. Nur ESP32 (7 Register)

| Key              | Member                    | Typ (Größe) | Import-Bereich | Hinweis                                                |
| ---------------- | ------------------------- | ----------- | -------------- | ------------------------------------------------------ |
| `node_disrot`    | `node_disp_rot`           | int         | 0..270         | Display-Rotation                                       |
| `node_spstart`   | `node_specstart`          | float       | 400..960       | Spektrum-Scan                                          |
| `node_spend`     | `node_specend`            | float       | 400..960       | Spektrum-Scan                                          |
| `node_spstep`    | `node_specstep`           | float       | 0,01..2        | Spektrum-Scan                                          |
| `node_spsamp`    | `node_specsamples`        | int         | 500..2048      | Spektrum-Scan                                          |
| `node_bfakt`     | `node_analog_batt_faktor` | float       | —              | Batteriefaktor                                         |
| `node_aprswxfld` | `node_aprswxfld`          | string (41) | —              | `--aprswxfields`: Felder des Wetterberichts an APRS-IS |

## 2. Was gespeichert, aber **nicht** exportiert wird

`SETTINGS_PERSIST_ONLY_LIST` in `src/settings_schema.h`:

- `node_fversion`, `node_mversion`, `node_fwversion`, `node_cflash`: Buchhaltung für das Flash-Layout. Ein
  fremder Wert im Import könnte beim nächsten Start den Speicher löschen.
- `node_gwrf`, `node_gwrc`, `node_gwlab`: Zustand des Gateways und Laborserver.
- `node_fwtday`, `node_rtctrust`: Vertrauen in die Uhr.
- `node_lowpower`, `node_bleon`, `node_gpssleep`, `node_rxamp`, `node_dht`.
- `node_beep`, `node_beepalarm`, `node_beeptime`, `node_beepemg`, `node_beepdmoff`, `node_beepgrpoff`,
  `node_beepmeldm`, `node_beepmelgrp`, `node_beepmelalm`.
- Nur ESP32: `node_wxflags`, `node_windpin`, `node_windcal`, `node_aprswx`, `node_aprswxint`, `node_aprswxcal`,
  `node_aprsissrv`, `node_aprsisprt`, `node_aprsispas`, `node_gpioctl`, `node_lbsleep` (`--lowbattsleep`),
  `node_beeppin`, `node_beepled`, `node_beeppol`, `node_wifion` (`--wifi`; ein importiertes "aus" würde den
  Knoten von seiner Webseite trennen).
- Nur T-Deck: `node_map` bis `node_blfnight` (Anzeige, Tastatur, Ton).

Außerdem nicht exportiert: die Zähler für Nachrichten-IDs (`src/counters_store.h`, ein Zurücksetzen ließe
neue Nachrichten im Dedup-Ring der Nachbarn verschwinden) und die letzten Sensorwerte.

## 3. Register ohne Leser: `node_gpsbaud`

Wird geladen, gespeichert, exportiert und importiert, aber nirgends ausgewertet. Die GPS-Baudrate findet ein
automatischer Suchlauf (`GPS_BAUDS` in `src/gps_functions.cpp`).

## 4. Schlüssel, die anders heißen als ihr C-Member

| Schlüssel im JSON | C-Member     | Bedeutung             |
| ----------------- | ------------ | --------------------- |
| `node_ssid`       | `node_ossid` | MeshCom-Server-SSID   |
| `node_pwd`        | `node_opwd`  | Passwort dazu         |
| `node_lssid`      | `node_ssid`  | lokales WLAN          |
| `node_lpwd`       | `node_pwd`   | lokales WLAN-Passwort |

Die Namen bleiben, weil eine Umbenennung die gespeicherten Werte verlöre.

## 5. Register mit Geheimnis im Klartext

`node_lpwd` (WLAN), `node_pwd` (MeshCom-Server), `node_webpwd` (Web-GUI), `node_passwd` (Konsole und
Fernwartung) und `bt_code` (BLE-Code). Sie stehen in der Datei, damit eine Wiederherstellung vollständig ist;
die Datei ist wie ein Passwortspeicher zu behandeln. `GET /config.json` läuft durch dieselbe Passwortprüfung
wie die übrige Weboberfläche: ohne gesetztes Web-Passwort bekommt jeder, der den Knoten erreicht, die Datei.

## 6. Beim Laden wird enger geprüft als beim Import

`configImportJson()` prüft jeden Wert nur gegen die `lo..hi`-Spalte der Tabelle. Beim nächsten Boot
läuft zusätzlich `sanitize_radio_params()` (`src/settings_sanitize.cpp`) und korrigiert enger
— ein importierter Wert kann also die Import-Prüfung bestehen und trotzdem beim nächsten Boot
stillschweigend verworfen werden:

| Register     | Import-Bereich                                       | Boot-Zeit-Clamp                                                                        | Divergenz                                                                                                               |
| ------------ | ---------------------------------------------------- | -------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- |
| `node_power` | `TX_POWER_MIN..MAX` (board-generisch, z. B. -20..30) | `lim.power_min..power_max` (board-spezifisch, z. B. RAK4631 2..22 laut Code-Kommentar) | Import erlaubt mehr als jedes einzelne Board zulässt                                                                    |
| `node_freq`  | 0..1e9                                               | `lim.freq_min..freq_max` (plausibler Bandbereich)                                      | Import ist absichtlich weiter gefasst als jedes Band                                                                    |
| `node_bw`    | 0..500                                               | genau `{0,125,250,500}` (ESP32) bzw. `{0,1,2}` (nRF52-Index)                           | jeder Wert dazwischen (z. B. 200) passiert den Import und wird beim Boot auf 0 zurückgesetzt                            |
| `node_sf`    | 0..12                                                | `0` oder `6..12`                                                                       | 1..5 passiert den Import, wird beim Boot auf 0 zurückgesetzt                                                            |
| `node_cr`    | 0..8                                                 | `0` oder, je nach `lim.cr_style`, `5..8` (ESP32) bzw. `1..4` (nRF52-Index)             | plattformabhängig — derselbe importierte Wert kann auf ESP32 verworfen werden und auf nRF52 gültig sein, oder umgekehrt |
| `node_ctry`  | 0..20                                                | `0..lim.country_count-1` (tatsächliche Länge der Ländertabelle)                        | Import erlaubt mehr Indizes als die Ländertabelle hat                                                                   |

Diese Korrekturen erzeugen nur eine Logzeile, keinen Importfehler. Dazu kommen die Grenzen der
Produktionssperre (`prodLockNormalise()` in `src/prod_lock.h`, siehe `docs/production-locked-settings.md`).

## 7. Versionen und Schlüssel (`src/configuration_global.h`)

- `FLASH_VERSION` ist nur die Kennung des Releases.
- `FLASH_STRUCT_VERSION` nennt die Generation des Settings-Layouts. Nur dieser Wert löst beim Start das
  Löschen des Speichers aus.
- Ein neues Register braucht keinen neuen Wert. **Ein umbenannter Schlüssel verliert seinen gespeicherten
  Wert:** der Knoten startet dort mit der Vorgabe, ohne Meldung.

Tests des Formats: `test/test_config_json/` (`pio test -e native_config`).
