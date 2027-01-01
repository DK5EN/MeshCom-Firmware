# Console, ora e impostazioni

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · aggiornato al 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento del [capitolo 3, Prima configurazione](../USER_MANUAL.md#3-prima-configurazione).

## Come si comporta la console

- **Riavvio automatico:** dopo `--setcall`, `--setctry` e `--setnet` il nodo si riavvia da solo nel giro di 5-15 secondi. Dopo `--setssid` e `--setpwd` lo fa solo se nome della rete e password sono entrambi impostati o entrambi vuoti; per un WiFi aperto inserisci quindi `--reboot`. Con `--setcall` e `--setnet` non lo annuncia. T-Deck e T-Deck Plus non si riavviano da soli: lì inserisci `--reboot`. `--info` mostra `REBOOT pending in N s`. Se incolli molte righe una dopo l'altra, vedi più riavvii; non è un boot loop ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Comandi persi:** se in quel momento il nodo sta trasmettendo in LoRa, un comando dalla console USB va perso. Il messaggio è `command dropped while LoRa was transmitting`. In questo caso ripeti il comando ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **I valori non validi** vengono rifiutati con una motivazione, anche nell'app. Resta il vecchio valore ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Lineetta al posto di `--`:** le tastiere dei telefoni spesso trasformano due trattini in un'unica lineetta lunga. Il firmware la riconosce a inizio riga ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- **Aprire la console USB** riavvia alcune schede, per esempio l'Heltec V3.
- **Le tue trasmissioni:** `--sendpos`, `--sendtele`, `--sendtrack` e `--sendhey` trasmettono al massimo ogni 30 secondi ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

## Nominativo

- Il nominativo viene salvato come lo hai inserito. Gli zeri iniziali dell'SSID vengono tolti: `-01` diventa `-1`, `-0` viene eliminato del tutto ([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149)). Ogni nodo ha bisogno di un SSID proprio, per esempio `-1`.
- Impostare di nuovo lo stesso nominativo non provoca un riavvio ([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165)).
- I nominativi con prefisso del Paese, come `SV/OE0XXX`, vengono rifiutati ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Paese

- Dalla [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349), `EU` viene trattato come `EU8`. Il preambolo è quindi lungo 8 simboli invece di 32; frequenza, larghezza di banda, spreading factor e coding rate restano uguali.
- Con `868` e `MAN` il firmware controlla la distanza dal limite di banda e la indica quando rifiuta un valore ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

## Ora

Il nodo prende l'ora da più sorgenti. Ha la precedenza quella migliore:

1. GPS con una posizione valida
2. NTP via rete
3. App, chip orologio (RTC)
4. Beacon orari `{CET}` di altri nodi via radio

- **I beacon orari** non fanno più tornare indietro l'ora quando gateway diversi differiscono di poco. Un salto in avanti di più di 10 minuti richiede due beacon concordanti ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Un tuo server NTP:** `--setownntp <IP>`, per esempio in HAMNET.
- **Fuso orario:** `--settz` passa da solo dall'ora legale all'ora solare e viceversa. `--utcoff` imposta una differenza fissa e cancella la regola ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)). Alcune app inviano `--utcoff` quando sincronizzano l'ora. Se in estate o in inverno l'ora è spostata di un'ora, controlla prima questo.

## Password e privacy

- `--info` e `--dumpsettings` mostrano le password mascherate ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). L'esportazione della configurazione dall'interfaccia web le contiene in chiaro.
- `--posprec 0.01`, `0.1`, `1` o `10` arrotonda la tua posizione a quel numero di primi d'arco. Vale per beacon, track e meteo APRS-IS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Un primo d'arco corrisponde a circa 1,9 km in direzione nord-sud.

## Salvare e trasferire le impostazioni

**L'interfaccia web salva la maggior parte delle impostazioni in un file e le rilegge.** Funziona sulle schede ESP32 e sul RAK4631 con Ethernet.

1. Nella pagina "Setup" apri il riquadro "Config backup / restore".
2. Salvare: "download" scarica il file `meshcom-<callsign>.json`.
3. Ripristinare: scegli il file, premi "restore" e conferma. Il nodo controlla il file, sostituisce le sue impostazioni e si riavvia.

- Il file contiene in chiaro le password di WiFi, interfaccia web e nodo e il codice Bluetooth. Conservalo al sicuro e non darlo ad altri.
- **Non sono nel file** e vanno reimpostati dopo una cancellazione: nodo di deposito (`--store…`), elenco dei blocchi, cicalino (`--beep…`), tipo di DHT, sensore UV e del vento, stazione meteo su APRS-IS compreso il passcode, `--gpiocontrol`, `--lowbattsleep`, `--lowpower`, `--wifi`, `--ble` nonché display e suoni del T-Deck. Annota prima questi valori.
- **Trasferire a un secondo nodo:** il file contiene anche nominativo, nome, posizione e un eventuale indirizzo IP fisso. Lascia spento il primo nodo finché il secondo non ha un nominativo proprio (`--setcall`) e, se serve, un indirizzo proprio. Poi adatta anche nome, posizione e un eventuale nominativo impostato con `--setudpcall` (quello usato verso il server).
- È meglio trasferire tra schede identiche con lo stesso firmware. Se la struttura del file non corrisponde al firmware, o un valore non è adatto alla scheda, il nodo lo rifiuta.
- T114, T-Echo, Faketec e RAK4631 senza Ethernet non hanno interfaccia web. In questi casi annota le impostazioni.

## Cancellare tutto

Dalla [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), `--cleanflash` cancella davvero tutte le impostazioni, compresi dati WiFi e password. Restano solo i contatori dei messaggi. Poi la configurazione ricomincia dal [capitolo 3](../USER_MANUAL.md#impostazioni-di-base).

---

← [Tenere aggiornato il firmware](01-firmware-update.md) · [Manuale utente](../USER_MANUAL.md) · [Messaggi, consegna e nodi di deposito](03-messages-and-store-node.md) →
