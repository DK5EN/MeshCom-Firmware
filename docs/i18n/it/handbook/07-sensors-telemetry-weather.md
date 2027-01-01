# Sensori, telemetria e meteo

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · Aggiornato al: 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento del [capitolo 6, Sensori e funzioni aggiuntive](../USER_MANUAL.md#6-sensori-e-funzioni-aggiuntive).

## Collegare un sensore

I sensori I²C vanno ai pin SDA e SCL della scheda, più GND e 3,3 V (controlla la tensione del modulo sensore).

| Scheda | SDA | SCL | non nel firmware |
| --- | --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (stessi pin del display) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E213 | 39 | 38 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | tutti i sensori I²C: su questa scheda il firmware non avvia il bus dei sensori (situazione 12/2026) |
| T-ETH-Elite | 17 | 18 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck, T-Deck Plus | 18 | 8 | BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck Pro | 13 | 14 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| E22 con ESP32-S3 | 8 | 9 | |
| E22 con ESP32, ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (WisBlock I²C) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T5 E-Paper | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Heltec T114 | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |

Su RAK4631, Faketec e T-Echo questi sono i numeri di pin del firmware; non corrispondono per forza alla serigrafia sulla scheda. Da 0 a 31 sono P0.00 fino a P0.31, da 32 comincia P1.00.

## Il sensore non viene trovato

1. `--showi2c` mostra se il sensore risponde sul bus. Se no: controlla alimentazione, SDA e SCL.
2. Attiva il sensore, i comandi sono nel [manuale utente](../USER_MANUAL.md#sensori).
3. `--wx` mostra `found` o `error` dopo il sensore; per l'INA226 solo `on` o `off`, `off` subito dopo l'attivazione significa non trovato.

| Sensore | Indirizzo I²C |
| --- | --- |
| BME280 | 0x76 con `--bme on` (T-Echo: 0x77) |
| BMP280 | 0x77 con `--bmp on` |
| BME680 | 0x76 o 0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- Se un BME280 o un BMP280 segnala `error` anche se `--showi2c` lo mostra, è sull'altro indirizzo. Usa allora l'altro comando: `--bme on` cerca a 0x76, `--bmp on` a 0x77 (T-Echo: entrambi a 0x77). Il nodo riconosce da solo il tipo di sensore.
- Un BME680 non funziona insieme a BME280 o BMP280: prima `--bmx off`, poi `--680 on`. `--bmx off` disattiva anche il BMP390; dopo riattivalo con `--390 on`.
- Con il BME680 può rispondere solo uno degli indirizzi 0x76 e 0x77.

## Valutare i valori misurati

- Se un sensore si guasta, l'ultima temperatura buona resta valida per altri 3 minuti. Dopo, display, interfaccia web e `--weather` mostrano `--` al suo posto ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Umidità e pressione continuano a mostrare l'ultimo valore o 0. Se un BMP280, BME280, BMP390 o BME680 non risponde proprio più, resta anche la vecchia temperatura e continua a essere inviata. Se un valore non cambia per ore, controlla sensore e cavo.
- 0,0 °C è un normale valore misurato e viene inviato ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- `--tempoff in` corregge il sensore principale, `--tempoff out` il secondo. Sulla console usa il punto come separatore decimale ([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201)).

## Interno o esterno

Il sensore principale (BME280, DHT, AHT20 e altri) vale come temperatura interna. Il secondo sensore vale come temperatura esterna: un DS18B20 o un SHT21. Se è collegato solo un SHT21, display e interfaccia web mostrano `--` per la temperatura; il valore è in `--weather` alla voce `TOUT`. Se il sensore principale è montato all'esterno, `--tempswap on` scambia i due campi nel beacon di posizione ([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401)). Display e telemetria non cambiano per questo.

## Singoli sensori

### DHT11 e DHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

DHT e DS18B20 non sono disponibili su T-Beam 1W, T3 S3, T-Connect Pro, T-Deck Pro, T114, T-Echo e Faketec.

Nella riga `ONEWIRE`, `--weather` distingue gli stati `found`, `read error`, `probing` e `not found` ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Secondo la [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277) il DHT22 non è stato provato su hardware reale.

**Heltec V3: sensore sparito dopo l'aggiornamento?** Le versioni da v4.41a a v4.42a.01.01 rifiutano il GPIO 19 e riportano a 0 un 19 salvato. Le versioni più recenti lo accettano di nuovo, ma il pin va inserito un'altra volta. Fino ad allora:

1. Spegni il nodo e sposta il filo dati su GPIO 4, 5 o 6.
2. Inserisci `--onewire gpio 4`, poi `--onewire on`.
3. Controlla con `--weather` dopo circa un minuto: un DS18B20 mostra il suo valore nella riga `TOUT`, un DHT in `TEMP` e `HUM`. `DS18 (found)` da solo non dimostra che un sensore sia collegato.

Alimenta un DS18B20 con 3,3 V e metti una resistenza da 4,7 kOhm tra il filo dati e i 3,3 V.

### INA226

- Utilizzabile su Heltec V3, Wireless Stick e Wireless Tracker dalla [#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272).
- **Indirizzo:** le versioni fino alla v4.42a.01.01 cercano solo a 0x40. Se il modulo è a un altro indirizzo, come 0x44, collega i suoi pin di indirizzo A0 e A1 a GND; molti moduli hanno per questo delle piazzole da saldare. Le versioni più recenti cercano da 0x40 a 0x4F.
- `--showI2C` conosce solo gli indirizzi, non i chip: può elencare un modulo a 0x44 come `SHT21`.
- `--shunt` e `--imax` devono essere coerenti: shunt moltiplicato per la corrente massima non deve superare 81,9 mV. Un `--imax` troppo grande viene rifiutato ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)).
- I valori compaiono nella posizione solo con `--ina226 tx on` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

### Indice UV e anemometro (ESP32)

Non disponibili su Vision Master E290 ed E213, Wireless Paper, T-Deck Pro e sulle schede nRF52 (RAK4631, T114, T-Echo, Faketec).

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

L'LTR390 sta sul bus I²C. L'anemometro richiede un contatto reed su un pin libero; `--windcal` è la velocità in km/h per un impulso al secondo. Al momento della loro introduzione entrambe le funzioni non erano state provate con sensori veri; i riscontri sono benvenuti ([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)).

## Assegnare i pin in sicurezza

`--onewire gpio`, `--button gpio`, `--analog gpio` e `--windpin` rifiutano i pin che la scheda usa già ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)). I pin liberi di un ESP32 si possono commutare:

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## Telemetria via LoRa

Fino a cinque valori partono come telemetria APRS. Nomi, unità e valori si corrispondono nello stesso ordine. Non viene inviato nulla finché non sono impostati tutti e tre gli elenchi; `none` svuota un elenco:

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- Valori ammessi: `press`, `hum`, `temp`, `onewire`, `gasres`, `co2`, `batt`, `proz`, `vbus`, `vcurrent`, `qnh`, `uvindex`, `wind`, `gust`. `uvindex`, `wind` e `gust` esistono solo sulle schede che supportano UV e vento (vedi sopra).
- `--ptime` accetta da 5 a 120 minuti.
- Sulle schede ESP32 i primi valori arrivano solo dopo circa quattro intervalli, quindi con `--ptime 15` dopo un'ora circa. Prima il nodo invia nomi, unità e conversione. Questo si ripete ogni 20 valori.
- Un gateway invia la sua telemetria al server e non via LoRa. Solo se il server non risponde passa via LoRa. Con la v4.41a.12.24, su un gateway con un proprio collegamento di rete non passa mai via LoRa.
- Tutti e tre gli elenchi e l'anteprima sono disponibili anche nell'interfaccia web in "Telemetry over LoRa" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Con `--parm` impostato la posizione non invia più valori misurati: batteria, altitudine, numero di vicini, meteo e valori dell'INA226 vengono tralasciati. `--posparmkeep on` mantiene batteria, altitudine e numero di vicini ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Se scegli tu i valori della posizione con `--posvalues`, questo non ti riguarda.
- Prima della [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251) molti nodi non inviavano affatto la telemetria configurata. Dopo l'aggiornamento occupa tempo di trasmissione; non scegliere quindi un intervallo troppo breve.

## Invio dei dati meteo ad APRS-IS (ESP32)

La configurazione di base è nel [manuale utente](../USER_MANUAL.md#stazione-meteo-su-aprs-is-esp32). In più:

- `--aprswxfields` sceglie i valori, il predefinito è `wind,gust,t:main,hum,b:qnh`. `t:second` prende la seconda sonda, `b:station` la pressione alla stazione.
- `--aprswxint` accetta da 5 a 1440 minuti.
- `--sendaprswx` invia subito, `--aprswx` mostra lo stato.
- Il nodo rifiuta l'attivazione, indicando il motivo, se mancano il nominativo meteo (`--aprswxcall`, non quello del nodo), il passcode o il WiFi oppure se non è scelto nessun valore misurato ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- In dettaglio: [aprs_is_wx.md](../../../aprs_is_wx.md).

APRS-IS è una rete pubblica. La posizione inviata è visibile in tutto il mondo; `--posprec` la arrotonda.

## Mancano valori su aprs.fi

Se aprs.fi mostra la telemetria ma non il meteo, manca l'[invio dei dati meteo ad APRS-IS](#invio-dei-dati-meteo-ad-aprs-is-esp32): solo `--aprswx on` invia i valori meteo come stazione meteo.

- Se la telemetria manca per più stazioni nello stesso momento, la causa non è il tuo nodo; il buco nello storico resta (situazione 12/2026).
- Se manca solo per la tua stazione: `--tel` mostra le impostazioni della telemetria (nomi, unità, valori, intervallo), non i valori misurati. I valori dell'INA226 partono con la posizione solo con `--ina226 tx on`.
- I valori di una stazione meteo di terzi si possono fornire tramite [UDP esterno](05-network-and-gateway.md#udp-esterno).

---

← [Posizione, GPS e modalità track](06-position-gps-track.md) · [Manuale utente](../USER_MANUAL.md) · [Dispositivi, display e risparmio energetico](08-devices-and-power-saving.md) →
