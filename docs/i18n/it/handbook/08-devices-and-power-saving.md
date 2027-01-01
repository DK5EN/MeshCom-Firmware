# Dispositivi, display e risparmio energetico

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · Aggiornato al: 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento delle sezioni [Pulsante sul dispositivo](../USER_MANUAL.md#pulsante-sul-dispositivo), [Batteria e risparmio energetico](../USER_MANUAL.md#batteria-e-risparmio-energetico) e [Cicalino](../USER_MANUAL.md#cicalino).

## Risparmio energetico

Dalla [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453) ogni utilizzatore ha il proprio interruttore, che vale anche dopo un riavvio.

| Comando | Effetto |
| --- | --- |
| `--wifi off` | WiFi spento, e con esso interfaccia web e gateway |
| `--ble off` | Bluetooth spento, resta attivo ancora 5 minuti dopo ogni riavvio |
| `--gps off` | GPS spento |
| `--display off` | display spento, non solo scuro |
| `--msgwake off` | i messaggi non riaccendono il display |
| `--lowpower on` | processore a 80 MHz (ESP32, non T-Deck e T-Deck Plus) |

- Se non restasse nessuna via di accesso, il nodo chiede una conferma, per esempio `--ble off confirm`.
- Heltec V3, Wireless Stick V3, Wireless Paper, T-Beam (non Supreme, non 1W), LoRa32 V2.1 ed E22-S3 con `--lowpower on` dormono inoltre tra un pacchetto e l'altro. Per questo WiFi e GPS devono essere spenti, sugli ESP32 più vecchi anche il Bluetooth. Anche un'app collegata, l'anemometro o un dispositivo SoftSer impediscono il sonno. `--lowpower` mostra che cosa lo impedisce al momento.
- RAK4631, T114, T-Echo e Faketec dormono da soli; lì `--lowpower` non ha funzione.

Relay a batteria, per esempio con Heltec V3:

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## Batteria

- **Lettura sbagliata:** Se è sbagliata la tensione, serve `--batt factor`; se è sbagliata solo la percentuale, `--maxv`.
- `--batt factor` funziona su E22, ESP32 LoRa-APRS con E22, EoRa-S3, T3 S3, LoRa32 V2.1, E213, Wireless Paper, T-Beam 1W, T-Deck e T-Deck Plus, non sulle altre schede. Nuovo fattore = vecchio fattore × tensione misurata con il multimetro ÷ tensione mostrata; `--info` mostra quello vecchio nella riga `BATTERY PIN`. Sul T-Beam 1W ne dipendono anche la protezione dalla scarica profonda e il limite di potenza: lì cambia il fattore solo dopo una misura.
- `--maxv` è la tensione al 100 %. Sul T-Beam 1W con due celle è 8,1 V. Se mostra sempre "USB" invece della batteria, imposta `--maxv 8.1` ([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152)).
- T-Beam e T-Beam Supreme (non 1W) mostrano se la batteria è in carica, piena o in scarica. Il T-Beam v1.1 misura anche la corrente ([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250)).
- Se non rileva una batteria, il nodo non invia nessuno stato di carica ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115)).
- **T-Beam 1W:** Di fabbrica il nodo va in deep sleep quando la batteria sta sotto 6,9 V per 60 secondi. Condizione: dall'avvio devono essere stati misurati almeno una volta 7,2 V o più. Controlla ogni 10 minuti e riparte da 7,2 V in su. `--lowbattsleep off` disattiva la funzione.

## Deep sleep

`--deepsleep` spegne radio, display e Bluetooth. Su alcune schede funziona anche con una pressione lunga del pulsante, vedi [Pulsante sul dispositivo](../USER_MANUAL.md#pulsante-sul-dispositivo). Il nodo non si risveglia da solo: premi il pulsante o il reset. Il T-Beam va in deep sleep dopo una pressione di 3 secondi ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Alimentazione solare

Per un nodo solare la prima scelta è un RAK4631 senza display, GPS e modulo Ethernet: dorme tra un pacchetto e l'altro senza nessuna impostazione (come T114, T-Echo e Faketec).

- Tra le schede ESP32 prendine una che può [dormire tra un pacchetto e l'altro](#risparmio-energetico).
- Il T-Beam 1W non è adatto: solo per ricevere assorbiva circa 250 mA a 7,2 V (situazione 12/2026).
- Dimensiona batteria e pannello per diversi giorni bui, non per un giorno di sole. Il consumo di nodi completi con questo firmware non è stato misurato del tutto.
- Le celle al litio non vanno caricate sotto 0 °C; usa un regolatore di carica che blocchi la carica con il gelo, oppure una cella il cui datasheet permetta espressamente la carica sotto 0 °C.
- Pensaci prima del montaggio: una scheda nRF52 si può aggiornare solo sul posto via USB o Bluetooth, vedi anche [Gestione remota via radio](05-network-and-gateway.md#gestione-remota-via-radio).

## Alimentazione

Una batteria sul connettore della batteria e un cavo USB insieme vanno bene, è così che la batteria si carica. Altrimenti collega sempre una sola fonte di alimentazione.

- **Pin 5V** (per esempio LoRa32 V2.1 o Heltec V3): qui puoi fornire 5 V, ma mai mentre è collegato il cavo USB. Sul LoRa32 V2.1 (T3 V1.6) scollega prima anche la batteria, altrimenti i 5 V possono arrivare alla cella senza regolazione. Il pin 3V3 è un'uscita per i sensori.
- **Riavvii solo nel funzionamento a batteria** indicano un problema di alimentazione: prova un'altra batteria, controlla connettore e cavo e abbassa per prova la potenza di trasmissione, ad esempio con `--txpower 10`. Sulle schede ESP32 `--info` indica il motivo dell'ultimo riavvio (`RESET_REASON`); `BROWNOUT` significa sottotensione. A batteria puoi farlo dalla [console di rete](05-network-and-gateway.md#console-di-rete).
- Le impostazioni restano anche senza corrente. Se la corrente è mancata del tutto, al suo ritorno il nodo riparte da solo.

## Heltec T114

| Clic | Pagina |
| --- | --- |
| 1º | messaggi diretti non letti, se ce ne sono |
| poi | messaggi, stato, GPS con vista del cielo, ultime posizioni sentite, meteo |

- Vengono conservati gli ultimi 6 messaggi diretti. `DM2` nella riga di stato significa: due non letti ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- L'elenco delle ultime 8 posizioni mostra distanza e valori misurati, se inviati ([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322)).
- `--theme dark` passa allo schermo scuro ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Con `--display off` il display si spegne subito. Il pulsante o un messaggio lo riaccende per 30 secondi, gli ultimi 15 con luminosità ridotta ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- Lo schermo spento dorme davvero dalla [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392).
- Aggiungere un cicalino piezo: [t114-beeper.md](../../../t114-beeper.md).

## T-Deck e T-Deck Plus

| Tasti | Funzione |
| --- | --- |
| SYM+K | blocco tastiera |
| SYM+B | luminosità |
| SYM+M | suono attivo o disattivato |
| SYM+L | luce permanente accesa o spenta |
| SYM+I, SYM+O | ingrandire, rimpicciolire la mappa |

I tasti funzionano in ogni tab, tranne mentre scrivi un messaggio e nel tab Setup. Il T-Deck Pro usa ALT+K per il blocco tastiera e ALT+L per la luce.

- **Schermo:** si spegne da solo dopo 30 secondi, a meno che la luce permanente non sia accesa. L'icona a forma di occhio in alto sullo schermo accende o spegne la luce permanente, l'icona della tastiera accanto la luce della tastiera.
- **Messaggi:** ogni tab della chat ne conserva fino a 50, fino al riavvio successivo.
- **Rispondere:** La freccia ↵ accanto a un messaggio imposta il mittente come destinazione ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Vale anche per i messaggi diretti; un tocco sul mittente nella riga di intestazione del messaggio fa lo stesso.
- **Scheda SD:** inseriscila prima di accendere; viene riconosciuta solo all'avvio, i messaggi di avvio mostrano `SDCard: OK` o `ERROR`. Il pulsante "to SD" nel tab Setup salva sulla SD l'elenco delle posizioni, non i messaggi.
- **Suoni tuoi:** metti i file MP3 sulla scheda SD e inserisci il percorso in "Starttone" (suono di avvio) e "Msg.Tone" (suono dei messaggi) nel tab Setup (il nodo aggiunge la `/` iniziale e `.mp3`). Se manca il file o la scheda SD, suona un segnale Morse.
- **Salvare le impostazioni:** gli interruttori hanno effetto subito, i campi di testo compilati solo con "Save Setting" (salva impostazioni). Dopo aver cambiato nominativo, Paese o rete, riavvialo tu (`--reboot`).
- **Aspetto:** `--theme auto|dark|light`, `--chatfont s|m|l` e la luminosità sono anche nel tab Setup ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)). `--bl auto on` cambia in base alla posizione del sole.
- **Simboli di WiFi e Bluetooth:** bianco = collegato, giallo = acceso senza collegamento, grigio = spento ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)).
- **Consegna:** Il fumetto del messaggio mostra ✓ per sentito, ✓✓ per confermato ([interfaccia web](../USER_MANUAL.md#stato-di-consegna-nellinterfaccia-web): ☑), ✗ per non confermato e una busta quando un nodo di deposito conserva il messaggio ([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208)).

### Mappe offline dalla scheda SD

Le mappe sono fatte di tile (tasselli) nello schema OpenStreetMap (PNG, 256 × 256 pixel, zoom da 0 a 20; vengono usate le cartelle di zoom presenti). Ogni cartella sotto `/maps/` è una mappa selezionabile, al massimo cinque ([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087)):

```
/maps/Europe/8/133/86.png
```

Tile già pronte si trovano in `atlas.zip` del progetto [meshtastic/device-ui](https://github.com/meshtastic/device-ui) (mappa del mondo, zoom da 4 a 6): scompatta il file e copia la cartella `maps` al primo livello della scheda SD, in modo da ottenere `/maps/atlas/`. La mappa si apre intorno alla tua posizione ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)).

## Schede e-paper

- `--rotate 0|90|180|270` ruota il display su E290, E213 e Wireless Paper ([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034)). Dopo la versione 4.41a.12.24 si sono aggiunti T-Beam (SX1278, SX1262, SX1268), T-Beam Supreme e T3 S3 ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)).
- Sull'**E290** puoi sfogliare fino a 9 messaggi ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240)) e aprire la pagina meteo con il pulsante BOOT ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- La tabella [Hardware supportato](../USER_MANUAL.md#hardware-supportato) indica la build giusta per l'E290. Immagini fantasma sul display indicano la build sbagliata.

## Schede OLED

Dopo la trasmissione il display mostra destinatario, testo e stato del tuo messaggio: `sent`, `held`, `heard`, `ACK` o `failed`. Il RAK4631 non ha questa indicazione ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

- `--contrast 1` fino a `255` imposta il contrasto.
- I caratteri che il font di un display non ha vengono sostituiti; le lettere polacche, per esempio, a seconda del display appaiono senza il loro segno. Vale anche per altri tipi di display.

## Cicalino e allarme

Di fabbrica il cicalino è disattivato. Sulle schede ESP32 imposta prima `--beep pin <GPIO>`, poi `--beep on`; sul T114 basta `--beep on`. T-Deck e T-Deck Plus hanno suoni propri (`--mute on` li silenzia). RAK4631, T-Echo e Faketec non hanno cicalino ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386), [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

| Comando | Effetto |
| --- | --- |
| `--beep dm on/off` | suono per i messaggi diretti |
| `--beep group on/off` | suono per i messaggi di gruppo |
| `--beep melody dm 0..3` | melodia, allo stesso modo per `group` e `alarm` |
| `--beep test 0..3` | ascoltare una melodia |
| `--beep alarm on` | ripetere l'allarme, per un messaggio diretto o il gruppo di emergenza |
| `--beep emgrp <group>` | gruppo di emergenza |
| `--beep time 10..3600` | durata dell'allarme in secondi |

## LED

- `--board led on` lampeggia ogni 2 secondi, `steady` resta acceso fisso, `off` spegne ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- T-Beam e T-Beam Supreme (non 1W): `--charge led off` spegne in modo permanente il LED di carica, `on` segue la carica ([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196)).

## Note su singole schede

Secondo le PR queste funzioni non sono state provate su hardware reale. Segnala i tuoi riscontri con una [issue](https://github.com/icssw-org/MeshCom-Firmware/issues):

- Heltec V4: connettore GPS ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3: commutazione degli amplificatori ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro: tastiera, touch e vista del cielo ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite: correzione per Ethernet ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB: funziona; su una scheda di prova i pacchetti più lunghi arrivavano danneggiati ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [Sensori, telemetria e meteo](07-sensors-telemetry-weather.md) · [Manuale utente](../USER_MANUAL.md)
