# Firmware MeshCom – Manuale utente

<!-- translation-note -->

[English](../../USER_MANUAL.md) · [Deutsch](../../BENUTZERHANDBUCH.md) · **Italiano** · [Français](../fr/USER_MANUAL.md) · [Polski](../pl/USER_MANUAL.md) · [Español](../es/USER_MANUAL.md) · [Português](../pt/USER_MANUAL.md) · [Ελληνικά](../el/USER_MANUAL.md) · [日本語](../ja/USER_MANUAL.md)

> Questa traduzione è stata fatta con l'IA a partire dall'originale inglese e non è ancora stata controllata da un madrelingua. In caso di dubbio vale la [versione inglese](../../USER_MANUAL.md).

<!-- /translation-note -->

Aggiornato al: 31 dicembre 2026 · Firmware 4.41a · [Deutsche Fassung](../../BENUTZERHANDBUCH.md)

MeshCom trasporta brevi messaggi di testo, posizioni e valori misurati tramite moduli radio LoRa nella banda radioamatoriale dei 70 cm, senza rete cellulare e, se vuoi, senza Internet. Questo manuale vale per il firmware 4.41a (ramo di sviluppo `dev`, situazione al 28 dicembre 2026). È scritto per i radioamatori che configurano e gestiscono un nodo.

Capitoli di approfondimento sui singoli argomenti: [handbook/README.md](handbook/README.md).

## 1. Panoramica

Ogni nodo si identifica con un nominativo di radioamatore, riceve messaggi e inoltra quelli degli altri. Nasce così una rete che si costruisce da sola.

- **Nodo:** un modulo LoRa con il firmware MeshCom. Lo usi dall'app, dall'interfaccia web, dalla console USB o direttamente sul dispositivo.
- **Gateway:** un nodo collegato al server MeshCom via HAMNET o Internet. Unisce isole radio che non si sentono tra loro.
- **Server:** distribuisce i messaggi tra i gateway.

### Requisiti

- Una licenza di radioamatore e un nominativo proprio. Valgono le regole del servizio di radioamatore: uso non commerciale e sperimentale.
- Un modulo supportato nella versione a 433 MHz, con un'antenna adatta
- Un cavo dati USB e un computer con Chrome, Edge o Opera
- Facoltativo: uno smartphone con l'app MeshCom
- Classe di licenza, funzionamento non presidiato e potenza ammessa dipendono dalle regole di ogni Paese. Chiedi all'autorità nazionale o alla tua associazione di radioamatori.

> ⚠️ Collega prima l'antenna, poi accendi. Trasmettere senza antenna può distruggere lo stadio finale.

### Cosa MeshCom non fa

- MeshCom, MeshCore e Meshtastic non si capiscono tra loro. Su una scheda gira uno solo di questi firmware alla volta.
- Non trasferisce né file né voce.
- Il firmware non ha un ponte verso le HF o verso un BBS (bulletin board system). I tuoi programmi possono collegarsi tramite [KISS](#altri-servizi-di-rete).

### Hardware supportato

| Famiglia | Moduli | File del firmware |
| --- | --- | --- |
| Heltec | WiFi LoRa 32 V2, V3, V4; Wireless Stick V3; Wireless Tracker | `.bin` |
| Heltec nRF52 | T114 | `.uf2`, `.zip` |
| Heltec e-paper | Vision Master E290, E213; Wireless Paper | `.bin` |
| LilyGo T-Beam | T-Beam (SX1278, SX1262, SX1268), Supreme, 1W | `.bin` |
| LilyGo T-Deck | T-Deck, T-Deck Plus, T-Deck Pro | `.bin` |
| LilyGo, altri | LoRa32 V2.1, T3 S3 V1.3, T-Connect Pro, T-ETH-Elite | `.bin` |
| LilyGo nRF52 | T-Echo | `.uf2`, `.zip` |
| RAK WisBlock | RAK4631 | `.uf2`, `.zip` |
| Autocostruiti | ESP32 o ESP32-S3 con Ebyte E22, Ebyte EoRa-S3-400TB, ESP32 LoRa-APRS, Faketec V4 | `.bin`; Faketec `.uf2`, `.zip` |

Sull'**E290** decide la scritta sul cavo piatto: `15-22243` richiede `vision-master-e290.bin`, `FPC-7519revb` richiede `vision-master-e290-otp.bin`. I file `E22_1262-DevKitC.bin` e `E22_1262_S3-DevKitC-1-N16R8.bin` sono per gli 868 MHz.

### Quale file va bene per la mia scheda?

Guarda che cosa è stampato sulla scheda o sul chip radio; il nome del file indica la scheda. Sul T-Beam decide il chip radio (SX1276/SX1278, SX1262 o SX1268). "T-Beam V1.2" e "AXP2101" non ti dicono quale dei tre è: leggi l'etichetta sul coperchio metallico del modulo radio.

| Scheda | File |
| --- | --- |
| Heltec WiFi LoRa 32 V2 / V3 / V4 | `heltec_wifi_lora_32_V2.bin` / `..._V3.bin` / `..._V4.bin` |
| Heltec Wireless Stick V3 / Wireless Tracker / Wireless Paper | `heltec_wireless_stick.bin` / `heltec_wireless_tracker.bin` / `wireless-paper.bin` |
| Heltec Vision Master E213 / E290 | `vision-master-e213.bin` / E290: vedi sopra |
| Heltec T114 | `heltec_t114` (`.uf2`, `.zip`) |
| T-Beam con SX1276 o SX1278 | `ttgo_tbeam.bin` |
| T-Beam con SX1262 / SX1268 | `ttgo_tbeam_SX1262.bin` / `ttgo_tbeam_SX1268.bin` |
| T-Beam Supreme / T-Beam 1W | `ttgo_tbeam_supreme.bin` / `T-Beam-1W.bin` |
| LoRa32 V2.1, anche T3 V1.6.1 ("T-LoRa" nel web flasher) | `ttgo-lora32-v21.bin` |
| T3 S3 V1.3 (SX1262) | `T3_S3_V13.bin` |
| T-Deck / T-Deck Plus / T-Deck Pro | `t_deck.bin` / `t_deck_plus.bin` / `t_deck_pro.bin` |
| T-Connect Pro / T-ETH-Elite | `t_connect_pro.bin` / `T-ETH-ELITE_1262.bin` |
| T-Echo / RAK4631 / Faketec V4 | `t_echo` / `wiscore_rak4631` / `faketec_v4` (`.uf2`, `.zip`) |
| ESP32 DevKitC con E22: 433 / 868 MHz | `E22-DevKitC.bin` / `E22_1262-DevKitC.bin` |
| ESP32 DevKitC con E22 (433 MHz) e interfaccia seriale XML, senza console di rete | `E22_XML-DevKitC.bin` |
| ESP32-S3 DevKitC con E22: SX1268 (433 MHz) / SX1262 (868 MHz) | `E22_1268_S3-DevKitC-1-N16R8.bin` / `E22_1262_S3-DevKitC-1-N16R8.bin` |
| Ebyte EoRa-S3-400TB | `EoRa-S3-400TB.bin` |
| ESP32 LoRa-APRS con E22 / RA-01 | `esp32-loraprs-e22.bin` / `esp32-loraprs-ra01.bin` |

Su un nodo già in funzione, `--id` mostra la scheda e la build. Una scheda che qui manca non ha un file proprio e non funziona con il file di un'altra; puoi richiederla con una [issue su GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues).

## 2. Installazione

Il modo più semplice è il web flasher nel browser. In alternativa ci sono la riga di comando e gli aggiornamenti OTA.

> ⚠️ 365 giorni dopo la data di build il nodo smette di trasmettere e di ricevere. Un aggiornamento fa ripartire il periodo.

### ESP32: web flasher

1. Collega l'antenna, poi collega il modulo al computer con un cavo dati USB.
2. Apri [esptool.oevsv.at](https://esptool.oevsv.at/) in Chrome, Edge o Opera.
3. Scegli la scheda esatta e conferma la porta seriale.
4. Flasha e aspetta il riavvio.

### RAK4631, T114, T-Echo, Faketec: file UF2

1. Scarica il file `.uf2` per la tua scheda dalle [release su GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases).
2. Avvia il bootloader: se MeshCom è già in funzione, su tutte e quattro le schede basta il comando `--dfu`. Altrimenti fai doppio clic sul pulsante del modulo RAK4631.
3. Copia il file sull'unità USB che compare. Poi il modulo si riavvia.

Le [istruzioni RAK WisBlock](https://icssw.org/en/rak-wisblock-anleitung/) spiegano come aggiornare il bootloader e cancellare la flash del RAK.

### ESP32: riga di comando

Ti serve `esptool` (`pip install esptool`). Per un aggiornamento basta il file del firmware della tua scheda, preso dalle release su GitHub, all'indirizzo `0xC0000`, per esempio `heltec_wifi_lora_32_V3.bin`. Il nodo deve però essere stato installato una volta con il web flasher e avere già l'attuale suddivisione della memoria con Safeboot. Le impostazioni restano.

```
esptool.py -p <PORT> write_flash 0xC0000 heltec_wifi_lora_32_V3.bin
```

Un'installazione completa scrive tutti e cinque i file:

| File | ESP32 | ESP32-S3 |
| --- | --- | --- |
| Bootloader | `0x1000`: `bootloader.bin` | `0x0000`: `bootloader-s3.bin` |
| Tabella delle partizioni | `0x8000`: `partitions.bin` | `0x8000`: `partitions.bin` |
| `otadata.bin` | `0xE000` | `0xE000` |
| Safeboot | `0x10000`: `safeboot.bin` | `0x10000`: `safeboot-s3.bin` |
| Firmware della scheda | `0xC0000` | `0xC0000` |

Eccezioni sull'ESP32-S3:

- T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro, T-ETH-Elite: `bootloader-s3-16.bin` e `partitions-16MB.bin`
- T3 S3 V1.3, EoRa-S3-400TB: `bootloader-s3-4.bin`

### Aggiornamento via rete (ESP32)

1. Inserisci `--ota-update` oppure premi il pulsante OTA nell'interfaccia web o nell'app. Il nodo avvia il firmware di aggiornamento (Safeboot).
2. Apri la pagina di aggiornamento: `http://<CALLSIGN>.local` oppure l'indirizzo IP del nodo. Se non è configurato nessun WiFi, con `--wifiap on` o se il WiFi non è raggiungibile entro 25 secondi, il nodo apre un access point senza password. Ha il nome del nominativo, oppure `MeshCom-OTA` se non è impostato nessun nominativo; con l'access point la pagina è su `http://192.168.4.1`. Non vengono chiesti né nome utente né password.
3. Carica il file del firmware per la tua scheda.

Se non carichi nulla, dopo circa 3 minuti il nodo torna al firmware precedente; in tal caso inserisci di nuovo `--ota-update`. Se un caricamento si interrompe a metà, il nodo resta nel firmware di aggiornamento e puoi riprovare.

La pagina di aggiornamento funziona solo via WiFi. In questa fase T-ETH-Elite e T-Connect Pro non sono raggiungibili via Ethernet.

### Aggiornamento dal canale delle release (ESP32)

Con l'accesso a Internet il nodo può cercare da solo le release ufficiali. Segnala le nuove versioni, ma non le installa di sua iniziativa.

| Comando | Effetto |
| --- | --- |
| `--update check` | cerca una nuova versione |
| `--update install` | scarica la nuova versione |
| `--update status` | mostra avanzamento e risultato |
| `--update apply` | attiva la versione scaricata |

Se il nodo segnala `safeboot_too_old` o `bootloader_dio`, devi flasharlo una volta con il web flasher.

Se segnala `No connection to GitHub [tls -9984]`, aggiornalo una volta a mano, con il web flasher o dalla pagina OTA.

### Ripristino (ESP32)

> ⚠️ Entrambi i comandi cancellano i dati in modo definitivo. Poi devi inserire di nuovo nominativo, WiFi e posizione.

```
esptool.py --port <PORT> erase_region 0x009000 0x005000
esptool.py --port <PORT> erase_flash
```

La prima riga cancella solo le impostazioni, la seconda tutta la memoria compreso il firmware.

### Domande frequenti sull'aggiornamento

- **Devo cancellare?** No. Quando aggiorni, non scegliere "Erase" (cancella) nel web flasher; solo così le impostazioni restano. Cancellare serve solo se prima c'era un altro firmware, se la suddivisione della memoria è molto vecchia o se le impostazioni sono inutilizzabili.
- **Posso tornare indietro?** Sì, installa allo stesso modo il file più vecchio dalle [release su GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases). Le impostazioni possono andare perse, quindi salvale prima (interfaccia web, Setup, "Config backup / restore", se la tua versione lo offre; il file contiene le password in chiaro).
- **Le schede nRF52** (RAK4631, T114, T-Echo, Faketec) non si aggiornano via WiFi né attraverso la mesh: usa il file `.uf2` via USB oppure, da vicino, il Bluetooth con l'app Nordic DFU.
- **Il nodo non parte dopo l'aggiornamento:** flashalo di nuovo via USB, vedi sopra.

## 3. Prima configurazione

Nominativo e Paese sono obbligatori. Il nominativo impostato in fabbrica è `XX0XXX-00`.

### Collegarsi al nodo

- **Console USB:** un programma terminale come PuTTY a 115200 baud sulla porta COM del modulo. I comandi iniziano con `--` e si concludono con il tasto Invio.
- **App:** Bluetooth, vedi [Collegare l'app](#collegare-lapp).
- **Interfaccia web:** solo dopo aver configurato la rete, vedi capitolo 5.

### Collegare l'app

Il collegamento si fa dentro l'app, non nelle impostazioni Bluetooth del telefono. Le app si trovano sulla [pagina delle app ICSSW](https://icssw.org/en/meshcom-app).

1. Attiva il Bluetooth e, su Android, anche la localizzazione.
2. Se c'è un vecchio abbinamento con il nodo, eliminalo nelle impostazioni del telefono.
3. Cerca il nodo nell'app e toccalo. Il codice di fabbrica è `000000`.

Può essere collegata una sola app alla volta. Dopo `--ble off` il Bluetooth resta comunque attivo per 5 minuti a ogni riavvio; collegati in quel lasso di tempo e invia `--ble on`.

- **La password WiFi nell'app è vuota:** il nodo non la restituisce mai. Se ha un indirizzo IP (interfaccia web o `--wifiset`), nome e password sono giusti.
- **Android dice "App not installed" (app non installata):** rimuovi prima la vecchia app, poi installa di nuovo. L'app dello store e il file APK hanno firme diverse (situazione 12/2026).

### Impostazioni di base

1. Imposta il nominativo, al massimo 9 caratteri compreso l'SSID. L'ICSSW consiglia `-12` per i gateway e da `-1` in su per i client.

   ```
   --setcall OE0XXX-1
   ```
2. Imposta il Paese. Il codice stabilisce i parametri radio; `EU8` vale per l'Austria e per la maggior parte dei Paesi europei. Il vecchio `EU` viene salvato automaticamente come `EU8`.

   ```
   --setctry EU8
   ```
3. Inserisci la posizione se il nodo non ha il GPS (gradi decimali, altitudine in metri).

   ```
   --setlat 48.20800
   --setlon 16.37200
   --setalt 171
   ```

   Se hai un ricevitore GPS, usa invece `--gps on`.
4. Imposta il fuso orario, qui l'ora dell'Europa centrale con l'ora legale.

   ```
   --settz CET-1CEST,M3.5.0,M10.5.0/3
   ```
5. Imposta un tuo codice Bluetooth, da 100000 a 999999.

   ```
   --btcode 123456
   ```
6. Controlla con `--info`, `--pos` e `--lora`.

Dopo aver impostato nominativo o Paese, il nodo si riavvia dopo circa 15 secondi. Inserisci i comandi successivi solo dopo il riavvio. T-Deck e T-Deck Plus non si riavviano da soli: lì usa `--reboot`.

### Parametri radio per Paese

La banda è fissata dall'hardware: un modulo a 868 MHz non trasmette quasi nulla a 433 MHz e viceversa. Le reti a 433 e a 868 MHz non si sentono via radio; comunicano solo attraverso i gateway. Se dopo un riavvio il Paese torna a `EU8`, il firmware è più vecchio della 4.40a.11.14.

Tutti i nodi di una rete devono usare gli stessi parametri. Il coding rate è 4/6 ovunque. I nodi `PL` ed `EU8` quindi si sentono tra loro; i 434,855 MHz che l'app mostra per `PL` servono solo al LoRa APRS in [modalità track](#posizione-e-modalità-track).

| Codice | Frequenza (MHz) | Larghezza di banda (kHz) | SF |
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
| `MAN` | manuale | manuale | manuale |

Con `MAN` valgono i valori di `--txfreq`, `--txbw`, `--txsf` e `--txcr`. È responsabilità dell'operatore usare frequenza e potenza consentite.

### Prova di funzionamento

1. Inserisci `--sendpos`: il nodo invia subito la sua posizione.
2. Inserisci `--mheard`: l'elenco mostra le stazioni sentite nelle ultime 12 ore.
3. Se c'è un gateway a portata, il nodo appare sulla [mappa MeshCom](https://meshmap.oevsv.at/).

## 4. Uso

I messaggi vanno a tutti, a un gruppo o direttamente a un nominativo. Dalla destinazione dipende chi li vede e se la ricezione viene confermata.

### Inviare messaggi

Nell'app e nell'interfaccia web la destinazione va nel campo per il messaggio diretto (DM): vuoto per tutti, altrimenti un numero di gruppo o un nominativo con SSID. Sulla console USB ogni messaggio inizia con `::` e la destinazione va tra parentesi graffe.

| Destinazione | Cosa scrivere sulla console |
| --- | --- |
| Tutti | `::Hello all` |
| Gruppo 232 | `::{232}Hello OE` |
| Messaggio diretto | `::{OE0XXX-1}Hello` |

Il campo di testo dell'interfaccia web accetta 149 byte, un po' meno per i messaggi diretti e di gruppo. Una lettera accentata vale 2 byte, un'emoji di solito 4.

- **L'SSID conta:** un messaggio diretto va a un solo nodo. Un messaggio a `OE0XXX-10` non arriva a `OE0XXX-13`.
- **Rispondere nell'app:** tieni premuto il messaggio. "Direct Message" risponde direttamente al mittente; "Reply To" in un gruppo risponde a tutto il gruppo.
- **Emoji:** usa la tastiera emoji del telefono. Molti display dei nodi non le sanno mostrare, per esempio sul T-Deck; il messaggio arriva comunque invariato.

### Stato di consegna nell'interfaccia web

| Simbolo | Significato |
| --- | --- |
| nessun simbolo | non ancora sentito da nessun altro nodo |
| ✓ | sentito da un altro nodo |
| ☑ | confermato |
| ✗ | messaggio diretto non confermato dopo tutte le ripetizioni |
| ✉ | un nodo di deposito conserva il messaggio diretto per il destinatario |

Un gruppo non conferma la ricezione. Per i messaggi a tutti e ai gruppi, ☑ significa soltanto che un gateway ha preso in carico il messaggio, non che qualcuno l'ha letto. Per i messaggi diretti, ☑ arriva dal destinatario.

### Stato di consegna nell'app

L'app usa simboli diversi da quelli dell'interfaccia web: nell'app il segno di spunta significa soltanto "inviato" (situazione 12/2026).

| Simbolo nell'app | Significato |
| --- | --- |
| segno di spunta | inviato |
| nuvola | un'altra stazione ha sentito il messaggio e lo ha inoltrato |
| nuvola con segno di spunta | confermato: dal destinatario per i messaggi diretti, altrimenti da un gateway |
| nuvola barrata | solo messaggi diretti: nessuna conferma dopo sei minuti; può comunque essere arrivato |

Un messaggio diretto viene trasmesso fino a quattro volte, a circa 40 secondi di distanza. Una riga come `OE0XXX-1 :ack358` è la ricevuta del tuo messaggio diretto, non un testo dell'altra stazione. Compare sui gateway quando la ricevuta arriva tramite il server.

### Gruppi

Puoi iscriverti a un massimo di sei gruppi, separati da punto e virgola:

```
--setgrc 232;2321;20;9
```

Se non inserisci nulla, il nodo mostra tutti i gruppi. I messaggi a tutti e i messaggi diretti vengono mostrati a prescindere dall'elenco dei gruppi; `--nomsgall on` nasconde i messaggi a tutti. `--setgrc` senza valore cancella l'elenco; `--info` lo mostra.

- Un gruppo ("talkgroup" in alcune reti) è un numero da 1 a 99999. Non devi registrarti da nessuna parte, basta inserire il numero.
- Non esistono caratteri jolly come `222*`.
- `--setgrc` scarta o accorcia i valori non validi senza messaggio di errore; controlla il risultato con `--info`.

| Gruppo | Area |
| --- | --- |
| 9 | locale, solo via radio, non tramite il server |
| da 91 a 99 | locale: il server non li inoltra (situazione 12/2026) |
| 10 | lingua tedesca, in tutto il mondo |
| 20 | Germania, Austria, Svizzera |
| 232 | Austria |
| da 2321 a 2329 | da OE1 a OE9 |
| 262 | Germania |
| da 26200 a 26299 | gruppi regionali in Germania |

Il **gruppo 9** resta in radio: ricevono il messaggio solo le stazioni raggiunte direttamente o tramite altri nodi, di fabbrica fino a 4 hop. Non serve un gateway. La nuvola con segno di spunta nell'app, o ☑ nell'interfaccia web, qui significa soltanto che un gateway ha sentito il messaggio via radio.

**"(via BOT)"** alla fine di un messaggio, che si vede nei gruppi italiani che iniziano con 222 o 292: è stato scritto in Telegram e passato avanti da un programma. Anche le risposte via radio compaiono lì (situazione 1 gennaio 2027).

L'elenco completo è sulla [pagina dei gruppi ICSSW](https://icssw.org/en/grc-gruppen-call).

### Per quanto tempo restano i messaggi?

**Solo per poco, e non si può allungare: il limite è dato dalla memoria della scheda. Un nodo è pensato per essere usato con un'app, ed è l'app che conserva i messaggi.**

Il nodo tiene in memoria un breve elenco, dal quale anche posizioni e conferme scalzano i messaggi più vecchi. Un riavvio lo svuota. L'interfaccia web legge lo stesso elenco, quindi i messaggi più vecchi e i loro simboli di consegna spariscono da lì. Conserva fino a 200 messaggi finché la pagina resta aperta nel browser. Un [nodo di deposito](#nodo-di-deposito) conserva messaggi diretti per altri, ma non è un archivio.

### Da che via è passato il mio messaggio?

Non si può vedere. Un messaggio viaggia per più vie contemporaneamente, e il percorso mostrato è solo una di queste, vedi [Perché il percorso mostra una sola via](handbook/04-radio-and-mesh.md#perché-il-percorso-mostra-una-sola-via).

### Messaggi da e verso APRS

Questo lo fa il server, non il firmware (situazione 12/2026, [ICSSW: Unified Messaging](https://icssw.org/en/unified-messaging/)):

- **Da MeshCom ad APRS:** un messaggio diretto al nominativo APRS, con il testo che inizia con `APRS:`, per esempio `APRS:Hello`. Una risposta funziona anche senza `APRS:` se la stazione APRS ha scritto a una stazione dello stesso server nelle ultime 24 ore.
- **Da APRS a MeshCom:** un messaggio al nominativo completo di SSID; il nodo deve risultare online nella dashboard del server. Con i gruppi non funziona.

### Pulsante sul dispositivo

Di fabbrica il pulsante è attivo solo sul T-Beam (SX1278, SX1262, SX1268, Supreme) e sull'Heltec V3. Su tutte le altre schede, compreso il T-Beam 1W, inserisci prima `--button on`.

| Azione | Maggior parte delle schede | T114 e T-Echo |
| --- | --- | --- |
| 1 × breve | messaggio o pagina di stato successivi | pagina successiva |
| 2 × breve | invia la posizione | display acceso o spento |
| 3 × breve | modalità track attiva o disattivata | modalità track attiva o disattivata |
| Pressione lunga | display acceso/spento o deep sleep, a seconda della scheda | T114: deep sleep; T-Echo: spegnimento |

Una pressione lunga attiva il deep sleep (sonno profondo) su Heltec V3, V4, Wireless Tracker, Wireless Paper, E213 e LoRa32 V2.1. Sull'E290 ridisegna soltanto il display. Sul T-Beam accende o spegne il display; dopo 3 secondi segue il deep sleep.

### Posizione e modalità track

- `--postime 1800` invia la posizione ogni 1800 secondi. Sono ammessi valori da 300 a 86400; `0` ripristina il valore predefinito di 30 minuti. Vale solo con il GPS spento (`--gps off`); con il GPS acceso il nodo trasmette ogni 30 minuti. Su RAK4631, T114, T-Echo e Faketec inserisci `--postime` solo dopo `--gps off` o `--track off`, oppure poi riavvia il nodo.
- `--posprec 1` arrotonda la tua posizione a un primo d'arco, `--posprec exact` la invia esatta.
- `--track on` invia le posizioni in base al movimento (SmartBeaconing) sulla frequenza LoRa APRS. Inoltre, al massimo ogni 5 minuti, una posizione va nella rete MeshCom. Senza fix GPS, con il codice Paese `868` e sul LoRa32 V2.1 il nodo trasmette solo nella rete MeshCom. La frequenza LoRa APRS nella banda dei 433 MHz è 433,775 MHz: un iGate LoRa APRS sente queste trasmissioni, un nodo MeshCom no. Con il codice paese `PL` le schede ESP32 usano 434,855 MHz.

> ⚠️ In modalità track il nodo riceve MeshCom meno bene e si possono perdere messaggi. Lasciala disattivata su nodi fissi e gateway.

## 5. Rete, gateway e HAMNET

Il collegamento alla rete serve solo per l'interfaccia web, il gateway e i servizi di rete. Per il solo uso radio non occorre. Le schede ESP32 usano il WiFi, T-ETH-Elite e T-Connect Pro anche Ethernet (si attiva con `--netmode eth`), il RAK4631 un modulo Ethernet (RAK13800).

### WiFi e interfaccia web (ESP32)

```
--setssid MyWiFi
--setpwd MyPassword
--webserver on
--webpwd WebPassword
--reboot
```

Se nel frattempo il nodo si riavvia da solo, inserisci i comandi restanti dopo il riavvio. Nella stessa rete la pagina si apre su `http://<IP address>`; `--wifiset` mostra l'indirizzo.

Dove non c'è WiFi, `--wifiap on` apre un access point del nodo, con il nome del nominativo e la pagina su `http://192.168.4.1`. L'access point non ha password e disattiva la funzione di gateway.

**Nessun indirizzo IP anche se il nome del WiFi è giusto?**

- Solo 2,4 GHz; le schede non possono usare i 5 GHz.
- Imposta `--setssid` e `--setpwd` (per una rete aperta `--setpwd none`), poi riavvia. Senza nominativo il nodo non si collega.
- Il router deve ammettere WPA2; con "solo WPA3" o con PMF obbligatorio il nodo resta fuori.
- Dalla 4.41a la pagina si apre anche con un nome DNS; le versioni da 4.40a.10.28 a 4.40a.12.02 in questo caso possono rispondere "403".

L'interfaccia web contiene tra l'altro informazioni, messaggi, meteo, posizione, stazioni sentite (MHeard), percorsi, nodi vicini, spettro, gestione remota e setup.

### Configurare un gateway

Quello che altri chiamano "iGate" in MeshCom è un gateway. L'inoltro via radio (ripetitore, digi) resta attivo.

1. Configura WiFi o Ethernet. T-ETH-Elite e T-Connect Pro usano di fabbrica il WiFi; `--netmode eth` passa a Ethernet, `--netmode wifi` torna al WiFi. Ogni volta il nodo si riavvia.
2. Scegli il server: `--gateway srv OE`. Se il gateway è già attivo, il nodo poi si riavvia.
3. Scegli la rete: `--setnet auto`. Se il suo indirizzo è 44.x.x.x il nodo usa HAMNET, altrimenti Internet. `hamnet` o `inet` fissano la rete in modo permanente. Poi il nodo si riavvia (non T-Deck e T-Deck Plus); aspetta il riavvio prima del comando successivo.
4. Attiva il gateway: `--gateway on`, poi `--reboot`.
5. Controlla nella [dashboard MeshCom](https://meshcom.oevsv.at) che il nodo compaia.

| Codice | Server | Internet | HAMNET |
| --- | --- | --- | --- |
| `OE` | Austria e tutto il mondo (predefinito) | meshcom.oevsv.at | 44.143.8.143 |
| `DL` | Germania | meshcom.hamnet.network | tramite `HC` |
| `HC` | Hamcloud | tramite `DL` | 44.148.230.197 |
| `HB` | Svizzera | meshcom.emcomm.ch | 44.142.42.59 |
| `IT` | Italia | meshcom.dig-italia.it | nessuno |
| `SP` | Polonia | sp.meshcom.pl | nessuno |
| `PA` | Paesi Bassi | 44.137.42.40 | 44.137.42.40 |
| `TT` | server di prova | 89.185.97.35 | 44.143.8.141 |

**PA con v4.41a.12.24:** questa versione conosce per PA solo l'indirizzo HAMNET. In una normale rete domestica imposta anche `--setnet hamnet`, altrimenti il nodo mostra 0.0.0.0 come indirizzo del server. Inserisci `--setnet auto` prima di passare a un altro server.

**Il nodo torna a `OE`?** Se nell'app tocchi il segno di spunta verde senza prima scegliere una voce diversa, l'app invia `OE`, qualunque cosa mostri l'elenco (app 4.31, situazione 1 gennaio 2027).

- Se il tuo server è già mostrato, toccarlo di nuovo non ha effetto. Scegli prima una voce diversa, poi il tuo server, quindi tocca il segno di spunta verde. Il risultato si vede nella pagina Info dell'interfaccia web.
- Senza app: `--gateway srv SP` con il codice del tuo server, oppure "Country server" nella pagina Setup.
- I firmware più vecchi non conoscono tutti i server: per `IT` serve la v4.35s, per `HC`, `HB` e `SP` la v4.41a.

**Il server è fuori servizio?** `--info` mostra nella riga `Server:` se ha risposto negli ultimi 65 secondi. Se non lo ha fatto, controlla prima il tuo collegamento a Internet o HAMNET, poi la dashboard del server. Il traffico radio prosegue; il nodo riprova da solo e non passa a un altro server, vedi [Quando un gateway risulta connesso?](handbook/05-network-and-gateway.md#quando-un-gateway-risulta-connesso).

Il nodo comunica con il server sulla porta UDP 1990. Con `--gateway nopos` il gateway non inoltra le posizioni; `--gateway pos` annulla questa impostazione.

### Indirizzo IP fisso

```
--setownip 192.168.1.50
--setownms 255.255.255.0
--setowngw 192.168.1.1
--setowndns 192.168.1.1
```

Sono valori di esempio per una rete domestica. In HAMNET usa gli indirizzi assegnati dal coordinatore competente.

### Altri servizi di rete

| Servizio | Porta | Attivazione | Scopo |
| --- | --- | --- | --- |
| Console di rete | TCP 2323 | `--netconsole on` | console via rete (ESP32) |
| KISS | TCP 8001 | `--kiss on` | collegare programmi APRS (ESP32) |
| AppLink | TCP 8002 | prima `--passwd <password>`, poi `--applink on` | app via LAN invece che via Bluetooth |
| UDP esterno | UDP 1799 | `--extudpip <IP>`, poi `--extudp on` | messaggi e valori misurati in formato JSON |

Non tutte le schede hanno tutti i servizi. Sul RAK4631 AppLink e UDP esterno si escludono a vicenda. UDP esterno accetta solo l'indirizzo di un computer, non `255.255.255.255`, vedi [UDP esterno](handbook/05-network-and-gateway.md#udp-esterno). Senza `--passwd` la console di rete è aperta a chiunque e AppLink non si può attivare.

Una volta impostato `--passwd`, un semplice programma telnet non riesce più ad accedere alla console di rete; usa `python3 tools/hmac_connect.py <IP address> --ask` dal repository del firmware.

### Password e gestione remota

Ci sono tre credenziali separate:

| Per | Comando | Lunghezza | Dimenticata? |
| --- | --- | --- | --- |
| Bluetooth | `--btcode` | 6 cifre | impostane una nuova via USB; `000000` disattiva la protezione |
| Interfaccia web | `--webpwd` | fino a 19 caratteri | impostane una nuova via USB o dall'app; `none` la rimuove |
| Console di rete, AppLink, gestione remota, KISS (con `--kiss auth on`) | `--passwd` | fino a 14 caratteri | impostane una nuova via USB o dall'app; `none` la rimuove, e allora console di rete e KISS non la chiedono più |

La pagina di aggiornamento (OTA) non chiede nessuna password.

Una volta impostato `--passwd`, `--remotemgmt on` permette la gestione remota via radio. I comandi li inserisci nella pagina "Remote" del tuo nodo, insieme alla password del nodo di destinazione. Sono firmati, non cifrati, ed è ammessa solo una selezione fissa, per esempio riavvio, potenza di trasmissione e gateway attivo o disattivato. `--rmstrictsecurity on` (facoltativo, disattivato di fabbrica) blocca i mittenti dopo tentativi falliti.

> ⚠️ Usa questi servizi solo nella tua rete o in HAMNET e non esporli mai su Internet. Le connessioni non sono cifrate.

## 6. Sensori e funzioni aggiuntive

I sensori si attivano uno per uno; i loro valori vengono inviati con la posizione o come telemetria. `--help` mostra quali sensori supporta una scheda.

### Sensori

| Sensore | Misura | Comando |
| --- | --- | --- |
| BME280 | temperatura, umidità, pressione | `--bme on` |
| BMP280 | temperatura, pressione | `--bmp on` |
| BMP390 | temperatura, pressione | `--390 on` |
| BME680 | temperatura, umidità, pressione, gas | `--680 on` |
| CCS811 | CO₂ equivalente | `--811 on` |
| AHT20, SHT21 | temperatura, umidità | `--aht20 on`, `--sht21 on` |
| DS18B20, DHT11, DHT22 | temperatura, i DHT anche umidità | `--onewire on`, per i DHT anche `--dht 11` o `--dht 22` |
| INA226 | tensione, corrente | `--ina226 on` |
| LTR390 (solo ESP32, non su schede e-paper e T-Deck Pro) | indice UV | `--uv on` |
| Anemometro (solo ESP32, non su schede e-paper e T-Deck Pro) | velocità del vento | `--wind on` |

`--showI2C` elenca i dispositivi I²C collegati, `--weather` mostra i valori attuali. Correggi gli scostamenti con `--tempoff in 1.5` (interno) o `--tempoff out 1.5` (esterno).

**Collegamento (I²C).** Alimenta il sensore a 3,3 V e collegalo a SDA e SCL della scheda.

I pin SDA e SCL di ogni scheda, e quali sensori mancano nel suo firmware: [tabella dei pin](handbook/07-sensors-telemetry-weather.md#collegare-un-sensore).

**Sensore non trovato:**

1. `--showI2C` mostra se qualcosa risponde a quell'indirizzo. Se no, controlla alimentazione, SDA e SCL.
2. Attiva il sensore con il suo comando.
3. `--wx` mostra `found` o `error` dopo il sensore; per l'INA226 solo `on` o `off`, dove `off` subito dopo l'attivazione significa non trovato.

Indirizzi: BME280 a 0x76 (T-Echo: 0x77), BMP280 a 0x77, BME680 a 0x76 o 0x77, BMP390 a 0x77, AHT20 a 0x38, INA226 a 0x40 (altri indirizzi: [INA226](handbook/07-sensors-telemetry-weather.md#ina226)). Se un BME280 o un BMP280 è sull'altro indirizzo, usa l'altro comando: `--bme on` cerca a 0x76, `--bmp on` a 0x77; il nodo riconosce da solo il tipo di sensore. Un BME680 non si può usare insieme a un BME280 o a un BMP280.

### Stazione meteo su APRS-IS (ESP32)

Con WiFi e Internet il nodo invia i suoi dati meteo direttamente ad APRS-IS. La stazione meteo ha bisogno di un nominativo proprio con SSID, diverso da quello del nodo.

```
--aprswxcall OE0XXX-13
--aprsis pass 12345
--aprswxint 10
--aprswx on
```

### Nodo di deposito

Un nodo di deposito (store node) conserva messaggi diretti per le stazioni al momento non raggiungibili. `--store own`, `list` o `heard` stabilisce per chi; `--storetime` imposta da 1 a 168 ore, `--mbox` mostra il contenuto. `list` usa i nominativi di `--storecall`. La casella esiste solo sulle schede ESP32-S3 e su RAK4631, T114, T-Echo e Faketec, non sulle schede con l'ESP32 classico come T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 e Heltec V2.

### Batteria e risparmio energetico

- `--lowpower on` abbassa il clock della CPU a 80 MHz (ESP32, non T-Deck e T-Deck Plus), sulle schede più vecchie dopo un riavvio. Heltec V3, Wireless Stick V3, Wireless Paper, E22 con ESP32-S3, LoRa32 V2.1 e T-Beam (SX1278, SX1262, SX1268) inoltre dormono tra un pacchetto e l'altro finché WiFi e GPS sono spenti; LoRa32 e T-Beam solo se è spento anche il Bluetooth.
- `--ble off` e `--wifi off` spengono singole parti radio. Il Bluetooth resta comunque attivo per 5 minuti dopo ogni riavvio e quindi rimane disponibile come via di accesso. Se non restasse nessun'altra via di accesso, il nodo rifiuta; `--ble off confirm` o `--wifi off confirm` spegne lo stesso.
- `--display off` spegne il display, `--display on` lo riaccende. Un pulsante o un messaggio in arrivo lo riaccende per poco tempo, i messaggi non con `--msgwake off`. Sull'Heltec Wireless Tracker serve la v4.40a o una più recente. Icone e tasti del T-Deck: [T-Deck e T-Deck Plus](handbook/08-devices-and-power-saving.md#t-deck-e-t-deck-plus).
- `--maxv 4.12` imposta la tensione che vale come 100 %.

Sul **T-Beam 1W** il firmware limita la potenza di trasmissione impostata in base all'alimentazione: 19 dBm con una batteria a 7,2 V o più, 18 dBm al di sotto, 16 dBm senza batteria. L'amplificatore viene dopo, quindi la potenza di uscita è più alta in proporzione (misurati circa 32 dBm con impostazione 19).

### Cicalino

Un cicalino collegato segnala i messaggi, e per quelli diretti dà il nominativo in codice Morse. Sulle schede ESP32 imposta prima il pin: `--beep pin <GPIO>`, poi `--beep on`. T-Deck e T-Deck Plus hanno suoni propri; `--mute on` li silenzia.

## 7. Elenco dei comandi

Questa selezione copre l'uso normale. `--help` sulla console stampa l'elenco completo per la tua scheda.

### Visualizzazione

| Comando | Mostra |
| --- | --- |
| `--info` | nodo, firmware, dati di base |
| `--pos` | posizione e ora |
| `--lora` | parametri radio |
| `--mheard` | stazioni sentite, 12 ore |
| `--path` | percorsi per mittente |
| `--neighbours` | matrice dei nodi vicini |
| `--weather` | temperatura, umidità, pressione |
| `--nodeset`, `--wifiset`, `--seset`, `--aprsset` | impostazioni di nodo, rete, sensori, APRS |

### Nodo

| Comando | Effetto |
| --- | --- |
| `--setcall <callsign>` | nominativo con SSID, riavvia |
| `--setname <name>` | nome dell'operatore |
| `--setctry <code>` | Paese e parametri radio, riavvia |
| `--setgrc <n;n;…>` | fino a sei gruppi |
| `--settz <rule>` | fuso orario con ora legale |
| `--utcoff <hours>` | differenza fissa da UTC, cancella `--settz` |
| `--btcode <code>` | codice Bluetooth, `000000` disattiva la protezione |
| `--reboot` | riavvio |
| `--deepsleep` | deep sleep |
| `--cleanflash` | cancella tutte le impostazioni, riavvia |

### Radio e mesh

| Comando | Effetto |
| --- | --- |
| `--txpower <dBm>` | potenza di trasmissione, l'intervallo dipende dalla scheda |
| `--mesh on/off` | inoltrare i messaggi degli altri |
| `--maxhop 1-6` | portata dei tuoi testi in hop, predefinito 4 |
| `--blockcall <list>` | blocca nominativi, sostituisce l'intero elenco; `none` lo svuota |
| `--sendpos` | invia subito la posizione |
| `--sendhey` | invia subito il beacon HEY |
| `--spectrum` | analizza lo spettro (la maggior parte delle schede ESP32 con SX126x; non Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3, T-Deck Pro, T5 E-Paper) |

### APRS e posizione

| Comando | Effetto |
| --- | --- |
| `--setlat`, `--setlon`, `--setalt` | posizione e altitudine fisse |
| `--gps on/off` | ricevitore GPS |
| `--track on/off` | SmartBeaconing |
| `--postime <s>` | intervallo della posizione |
| `--symid <character>`, `--symcd <character>` | tabella dei simboli APRS e simbolo |
| `--aprscomment <text>` | commento, in aria vanno 25 byte |

### Rete

| Comando | Effetto |
| --- | --- |
| `--setssid`, `--setpwd` | dati di accesso al WiFi, `none` li cancella |
| `--wifiap on/off` | access point del nodo |
| `--webserver on/off` | interfaccia web |
| `--webpwd <password>` | password dell'interfaccia web |
| `--gateway on/off` | funzione di gateway |
| `--gateway srv <code>` | server del gateway |
| `--setnet auto/inet/hamnet` | rete verso il server |
| `--passwd <password>` | password del nodo per servizi di rete e gestione remota |

Alcuni valori del protocollo sono fissi nelle versioni di release e non si possono cambiare, per esempio `--shortpath`, `--pingtime` e `--nbrrelay`. In questo caso il nodo risponde con `[ERR];locked`.

## 8. Risoluzione dei problemi

`--info`, `--lora` e `--mheard` chiariscono la maggior parte dei problemi. I più frequenti sono in alto.

| Problema | Controllo |
| --- | --- |
| L'aggiornamento viene rifiutato | carica la batteria; per `safeboot_too_old` o `bootloader_dio` usa il web flasher. Altre [domande sull'aggiornamento](#domande-frequenti-sullaggiornamento) |
| Il nodo non appare sulla mappa | [controlla posizione e gateway](#il-nodo-non-appare-sulla-mappa) |
| Nessuna stazione in `--mheard`, nessuno mi sente | [controlla ricezione, trasmissione e antenna](#non-sento-nessuno-nessuno-mi-sente) |
| WiFi senza indirizzo IP | 2,4 GHz, nome e password, WPA2, vedi [WiFi](#wifi-e-interfaccia-web-esp32) |
| Interfaccia web non raggiungibile | `--webserver on`, dati di accesso al WiFi, riavvio, indirizzo IP con `--wifiset` |
| Il gateway non è nella dashboard | `--gateway on`, server e `--setnet`, porta UDP 1990 nel firewall, riga `Server:` in `--info`, vedi [gateway](#configurare-un-gateway) |
| Il GPS non trova la posizione | `--pos` mostra per esempio `SAT: 7 - fix - HDOP 1.4`; `nofix` significa che non c'è ancora una posizione utilizzabile. Vale solo con più di 5 satelliti e HDOP sotto 6 (RAK4631 e Faketec: più di 4, sotto 3; su questi e nella pagina GPS del T-Deck Pro l'HDOP è mostrato moltiplicato per 100, quindi 140 significa 1,4). Aspetta alcuni minuti a cielo aperto |
| L'app non si abbina | collegati dall'interno dell'app, elimina il vecchio abbinamento, codice Bluetooth, `--ble on`, una sola app, vedi [Collegare l'app](#collegare-lapp) |
| Display scuro o illeggibile | `--display on`; sugli OLED `--contrast 1-255`; le immagini fantasma sull'E290 di solito indicano il [file sbagliato](handbook/08-devices-and-power-saving.md#schede-e-paper); i caratteri che mancano nel font (come le lettere polacche) vengono sostituiti |
| Un comando viene rifiutato o non ha effetto | inizia con due trattini `--` senza spazio in mezzo e concludi con Invio; ripeti i comandi persi durante la trasmissione; `--help` elenca i comandi della scheda |
| Il nominativo viene rifiutato | al massimo 9 caratteri compreso l'SSID, scritto come `OE0XXX-1` |
| Il messaggio non viene inviato | sulla console inizia con `::`; non verso il tuo stesso nominativo |
| Il gruppo resta vuoto | elenco dei gruppi in `--setgrc`; il gruppo 9 funziona solo via radio |
| Ora sbagliata | imposta `--settz`; l'ora arriva da GPS, rete o radio |
| `No connection to GitHub` con `tls -9984` | la versione v4.41a.12.24 e le precedenti non conoscono il nuovo certificato di GitHub, soprattutto sulle schede senza PSRAM come l'Heltec V3. Aggiorna una volta con il web flasher o con `--ota-update` a una versione più recente della v4.41a.12.24; un riavvio non risolve il problema |

### Il nodo non appare sulla mappa

- Senza una posizione salvata e senza un fix GPS il nodo non invia nessuna posizione. Controlla con `--pos`, invia con `--sendpos`.
- Un gateway collegato al server deve sentire il nodo. Le posizioni fanno al massimo 2 hop.
- La prima posizione parte da 100 a 130 secondi dopo l'avvio, poi di norma ogni 30 minuti. Se a quel punto il nodo non ha né una posizione salvata né un fix GPS, il tentativo successivo arriva solo dopo questo intervallo; appena c'è un fix, usa `--sendpos`.
- Con `--gateway off` il nodo trasmette comunque via radio, ma appare solo se un altro gateway lo sente. "HF-only" sulla mappa MeshCom significa: non è un gateway (situazione 12/2026).
- Per una posizione meno precisa vedi `--posprec` in [Posizione e modalità track](#posizione-e-modalità-track).

### Non sento nessuno, nessuno mi sente

1. **Il nodo riceve?** `--mheard` e la riga `RXSIL` in `--info`, vedi [controllare la ricezione](handbook/04-radio-and-mesh.md#controllare-la-ricezione).
2. **Trasmette?** `--sendpos`, oppure invia un messaggio al gruppo 9. Un ✓ nell'interfaccia web significa che un altro nodo lo ha sentito.
3. **C'è qualcuno a portata?** Guarda la [mappa MeshCom](https://meshmap.oevsv.at/). Poi migliora l'antenna: banda giusta, verticale, all'aperto e in alto, cavo corto. Rende più della potenza di trasmissione.

### Segnalare un problema

Segnala gli errori con una [issue su GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues), indicando:

- versione e data di build, scheda e chip radio, output di `--info`
- che cosa è attivo (gateway, GPS, sensori) e come è stato flashato (con o senza cancellazione)
- per i problemi di Bluetooth, telefono e versione dell'app
- i passaggi che portano all'errore
- un log come file di testo, registrato a 115200 baud con il web flasher o un programma terminale

Prima togli le password, il codice Bluetooth (riga `BTCODE`), i nominativi di altri e le posizioni.

## Fonti

- [Firmware MeshCom su GitHub](https://github.com/icssw-org/MeshCom-Firmware): README, documenti in `docs/` e codice sorgente, commit `c009a43` del 30 dicembre 2026
- [ICSSW: istruzioni MeshCom 4.0](https://icssw.org/en/meshcom-4-0-anleitungen/)
- [ICSSW: gruppi](https://icssw.org/en/grc-gruppen-call)
- [ICSSW: gestione remota](https://icssw.org/en/remote-fernverwaltung/)
- [App MeshCom](https://icssw.org/en/meshcom-app)

Le informazioni sui comandi provengono dal codice sorgente e non sono state provate su un nodo.
