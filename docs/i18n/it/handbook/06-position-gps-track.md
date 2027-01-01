# Posizione, GPS e modalità track

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · Aggiornato al: 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento della sezione [Posizione e modalità track](../USER_MANUAL.md#posizione-e-modalità-track).

## GPS

- `--gps on` accende il ricevitore. L'effetto di `--gps off` dipende dalla scheda ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)): T-Beam (tranne Supreme), T-Beam 1W, Heltec V4, Faketec, T-Deck Pro, E213 ed E290 tolgono l'alimentazione al modulo. T114, T-Echo e T-Beam Supreme mettono il modulo in standby. Su tutte le altre schede un modulo u-blox dorme, un L76K resta in funzione. La console indica il risultato: `module off`, `module asleep` o `module runs on`.
- **Modulo non riconosciuto:** `--setublox on` o `--setl76k on` salta il riconoscimento. Poi inserisci `--reboot`. `--gps reset` riconosce e configura di nuovo il modulo GPS; le schede con una linea di reset nel farlo lo riavviano. Il comando non riporta nulla alle impostazioni di fabbrica. Su RAK4631 e Faketec non fa nulla mentre il GPS è in funzione, e sul T-Deck Pro non esiste.
- **Data sbagliata:** I ricevitori più vecchi a volte danno una data di circa 20 anni fa. La posizione viene comunque accettata, l'ora no ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).
- **Posizione stabile:** Un filtro impedisce che un nodo fermo salti qua e là. `--gpsfilter off` lo disattiva fino al prossimo riavvio ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)). RAK4631 e Faketec non hanno questo filtro.
- **Intervallo di trasmissione:** `--postime` vale solo con il GPS spento (`--gps off`), sulle schede ESP32 anche se non è stato trovato nessun modulo GPS. Con il GPS acceso il nodo trasmette ogni 30 minuti, in modalità track in base al movimento. Su RAK4631, T114, T-Echo e Faketec inserisci `--postime` solo dopo `--gps off` o `--track off`, oppure poi riavvia il nodo.

## Collegare e controllare il GPS

`--pos` mostra lo stato, per esempio `SAT: 7 - fix - HDOP 1.4`: numero di satelliti, ricezione (`fix` o `nofix`, cioè ancora nessuna posizione utilizzabile) e precisione (HDOP, più basso è meglio).

- Una posizione vale solo con almeno 6 satelliti e HDOP sotto 6. RAK4631 e Faketec richiedono almeno 5 satelliti e HDOP sotto 3. Questi due e la pagina GPS del T-Deck Pro mostrano l'HDOP moltiplicato per 100, quindi 140 significa 1,4.
- Aspetta il primo fix all'aperto, può richiedere alcuni minuti.
- Senza ricevitore GPS: `--gps off` e inserisci la posizione con `--setlat`, `--setlon` e `--setalt`. EoRa-S3, Wireless Paper e T5 E-Paper non hanno il GPS nel firmware.
- Per cercare un errore usa `--gpsdebug on`, dopo di nuovo `--gpsdebug off`.

Un ricevitore esterno si collega incrociato: la sua uscita (TX) al pin di ricezione della scheda, il suo ingresso (RX) al pin di trasmissione.

| Scheda | La scheda riceve su GPIO | La scheda trasmette su GPIO |
| --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3, Vision Master E213 ed E290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22 con ESP32-S3 | 16 | 15 |
| E22 con ESP32, ESP32 LoRa-APRS | 16 | 17 |

## Altitudine e pressione atmosferica

Tutte le visualizzazioni e i beacon usano la stessa altitudine: quella del GPS appena è stabile, altrimenti `--setalt` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

- `--setalt` accetta valori da -1000 a 40000 m. 0 è un'altitudine valida, `-1` cancella l'altitudine.
- Senza un'altitudine nota manca la pressione riportata al livello del mare (QNH). Le stazioni con sensore di pressione e senza GPS hanno quindi bisogno di `--setalt`.
- `--setpress` imposta la base del barometro sull'altitudine attuale.

## Cosa parte insieme alla posizione

Commento, nome e tutti i valori si dividono 100 byte. Quello che non ci sta viene tralasciato.

- `--aprscomment` salva fino a 39 byte, in aria ne vanno 25 ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Batteria, altitudine e numero di vicini partono sempre, se disponibili.
- `--posvalues` sceglie gli altri valori e il loro ordine ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)):

```
--posvalues temp,hum,qnh
```

| Parola chiave | Valore |
| --- | --- |
| `temp`, `onewire` | temperatura, seconda sonda |
| `hum`, `press`, `qnh` | umidità, pressione alla stazione, pressione a livello del mare |
| `baroalt` | altitudine ricavata dalla pressione atmosferica |
| `gasres`, `co2` | resistenza del gas, CO₂ equivalente |
| `vbus`, `vcurrent` | tensione e corrente dell'INA226 |
| `uvindex` | indice UV |
| `digital` | ingressi dell'MCP23017 |

`--posvalues none` tralascia tutti i valori selezionabili, `--posvalues off` torna al valore predefinito. Nell'interfaccia web il riquadro "Position frame and Sensor Data" mostra un'anteprima con contatore dei byte.

## Modalità track

In modalità track il nodo trasmette in base al movimento e alle curve sulla frequenza LoRa-APRS 433,775 MHz. Con il Paese `PL` le schede ESP32 usano 434,855 MHz; RAK4631, T114, T-Echo e Faketec restano su 433,775 MHz. Con il Paese `868` e sul LoRa32 V2.1 il LoRa-APRS non c'è, la posizione va allora solo nella rete MeshCom.

- Gli iGate LoRa-APRS su questa frequenza ricevono il beacon, i nodi MeshCom no.
- Il beacon porta il path `WIDE1-1`. I normali digipeater LoRa-APRS quindi lo inoltrano ([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179)).
- Le posizioni automatiche mantengono una distanza di almeno 60 secondi, quindi in movimento al massimo un beacon al minuto ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- In movimento, circa ogni 5 minuti una normale posizione va anche nella rete MeshCom ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)). Se il nodo è fermo, trasmette solo ogni 30 minuti, e allora su entrambe le vie. Senza fix GPS la posizione va solo nella rete MeshCom.
- Mentre il nodo trasmette sulla frequenza APRS, non sente MeshCom. Usa questa modalità solo in movimento.
- Quando termini la modalità con il pulsante, il GPS si spegne solo se era stato il pulsante ad accenderlo per la modalità track ([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350)).

**L'icona del veicolo non ruota sulla mappa?** Non è un guasto: MeshCom non invia né direzione né velocità. Se ti servono entrambe sulla mappa, usa per il veicolo un tracker LoRa APRS dedicato.

`--gps autosymbol` sceglie il simbolo APRS in base alla velocità, `--gps fixsymbol` mantiene quello configurato.

## Perché non sono sulla mappa?

Appari sulla mappa solo se il nodo ha una posizione e un gateway lo sente, oppure se il nodo è esso stesso un gateway.

1. **C'è una posizione?** Controlla con `--pos`. Senza una posizione salvata e senza fix GPS il nodo non ne invia nessuna.
2. **È stata inviata?** `--sendpos` trasmette subito. Da sola la prima posizione parte circa 2 minuti dopo l'avvio, poi ogni 30 minuti da fermo (diverso con `--postime`, vedi [GPS](#gps)). Se in quel momento mancava ancora il fix GPS, il tentativo successivo arriva solo dopo questo intervallo.
3. **Un gateway a portata?** Le posizioni vengono inoltrate per al massimo 2 hop. Se il tuo gateway è disattivato, appari solo se ti sente un altro gateway dello stesso server.

Un nodo che non viene segnalato da più di un'ora appare più sbiadito sulla mappa MeshCom (situazione 12/2026). Se vuoi mostrare la tua posizione solo in modo approssimativo, serve `--posprec`, vedi [Posizione e modalità track](../USER_MANUAL.md#posizione-e-modalità-track).

## A ovest di Greenwich e a sud dell'equatore

Prima della [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284) lì distanza, direzione e beacon track erano sbagliati. Porta i nodi in queste zone almeno alla versione 4.41a.12.24.

---

← [Rete, gateway e gestione remota](05-network-and-gateway.md) · [Manuale utente](../USER_MANUAL.md) · [Sensori, telemetria e meteo](07-sensors-telemetry-weather.md) →
