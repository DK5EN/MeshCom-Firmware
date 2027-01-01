# Tenere aggiornato il firmware

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · aggiornato al 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento del [capitolo 2, Installazione](../USER_MANUAL.md#2-installazione).

## Il firmware scade dopo 365 giorni

> ⚠️ 365 giorni dopo la data di build il nodo non trasmette e non riceve più. Un aggiornamento fa ripartire il periodo.

Già 30 giorni prima lo segnalano il display, l'interfaccia web e `--info`. Così non restano in aria, incustoditi, nodi dimenticati con un firmware vecchio ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Metti quindi in programma un aggiornamento all'anno per i nodi non presidiati.

## Quale metodo fa per te?

| Metodo | Schede | Quando |
| --- | --- | --- |
| Web flasher via USB | ESP32 | prima installazione, serve un nuovo bootloader o un nuovo Safeboot |
| Auto Update | ESP32 con accesso a Internet | normale aggiornamento a distanza |
| Pagina OTA (Safeboot) | ESP32 | un tuo file del firmware, rete senza Internet |
| File UF2 via USB | RAK4631, T114, T-Echo, Faketec | tutti gli aggiornamenti |

RAK4631, T114, T-Echo e Faketec si possono aggiornare solo sul posto, via USB oppure via Bluetooth con l'app Nordic DFU. Attraverso la mesh non funziona.

## Aggiornare senza cancellare

**Quando aggiorni con il web flasher, non cancellare (Erase). Solo così le impostazioni restano.** Auto Update e la pagina OTA non cancellano nulla.

Cancellare serve solo se prima sulla scheda c'era un altro firmware, se il nodo ha ancora una suddivisione della memoria molto vecchia senza Safeboot o se le impostazioni sono diventate inutilizzabili. Poi configura di nuovo il nodo.

## Tornare alla versione precedente

È possibile: installa il file più vecchio dalla [pagina delle release](https://github.com/icssw-org/MeshCom-Firmware/releases) con il web flasher, dalla pagina OTA o come file UF2. Auto Update propone solo versioni più recenti. Prima [salva le impostazioni](02-console-clock-settings.md#salvare-e-trasferire-le-impostazioni), perché una versione più vecchia non sempre le accetta.

## Dopo il flash il nodo resta spento o muto

Di solito basta flashare di nuovo con il file giusto. Un passo alla volta:

1. **ESP32, aspetta qualche minuto.** Il nodo può trovarsi in Safeboot. Se il firmware è intatto, dopo 3 minuti senza caricamento lo riavvia. Altrimenti caricalo di nuovo dalla [pagina OTA](../USER_MANUAL.md#aggiornamento-via-rete-esp32).
2. **Dopo il flash via USB** premi una volta il pulsante di reset, senza tenere premuto il pulsante BOOT.
3. **Controlla il file:** scheda e chip radio corrispondono? Il T-Beam ha file separati per SX1278, SX1262 e SX1268, l'E290 per [due display](../USER_MANUAL.md#hardware-supportato). Poi flasha di nuovo con il web flasher via USB, senza Erase.
4. **T-Beam 1W** che dopo un aggiornamento mostra solo l'access point del programma di aggiornamento (ha il nome del nominativo, oppure `MeshCom-OTA` senza nominativo): flashalo una volta con il web flasher, vedi `bootloader_dio` in [Messaggi di errore](#messaggi-di-errore).
5. **RAK4631:** premi due volte di seguito il pulsante sul modulo e [copia di nuovo il file UF2](../USER_MANUAL.md#rak4631-t114-t-echo-faketec-file-uf2).

Se non basta, salva il log della console USB (115200 baud) come file di testo e [segnala l'errore](../USER_MANUAL.md#8-risoluzione-dei-problemi).

## Auto Update (ESP32)

Circa una volta al giorno il nodo chiede a GitHub qual è l'ultima release e la segnala. La installa solo su comando ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Nella pagina Info un pulsante guida attraverso controllo, download e riavvio; i comandi della console sono nel [manuale utente](../USER_MANUAL.md#aggiornamento-dal-canale-delle-release-esp32).

- L'immagine viene verificata con SHA-256 e CRC prima di essere installata.
- `--autoupdate auto` è bloccato. I comandi `--autoupdate delay`, `day` e `time` salvano una pianificazione che in modalità `notify` non avvia nulla.
- Su molte schede il Bluetooth si ferma durante l'aggiornamento. L'app si ricollega dopo ([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)).

### Messaggi di errore

| Messaggio | Causa | Rimedio |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | GitHub ha cambiato autorità di certificazione il 26 dicembre 2026; il firmware precedente alla [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) non la conosce | una volta il web flasher o la pagina OTA; un riavvio non risolve il problema |
| `Not enough free memory` | troppo poca memoria interna, soprattutto T-Deck con suono ed ESP32 senza PSRAM | installa un firmware con la [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) |
| `safeboot_too_old` | il Safeboot nella flash è troppo vecchio | web flasher |
| `bootloader_dio` | ESP32-S3 con un vecchio bootloader | web flasher |

Il primo messaggio riguarda soprattutto le schede senza PSRAM, per esempio Heltec V3 e T-Beam. La release `v4.41a.12.24` non contiene ancora la correzione.

## Pagina OTA in Safeboot (ESP32)

Safeboot è un piccolo firmware che accetta soltanto aggiornamenti.

- I file per un chip sbagliato vengono rifiutati e il nodo resta in Safeboot ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Questo controllo non riconosce una scheda sbagliata con lo stesso chip. Controlla quindi tu il nome del file.
- Oltre ai `.bin`, Safeboot accetta anche i file compressi `.autoupdate` della release ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- Le schede e-paper raggiungono di nuovo il programma di aggiornamento solo dalla [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405) in poi. Prima il nodo tornava ad avviare il firmware normale; in quel caso funziona solo il web flasher.
- Queste funzioni fanno parte di Safeboot stesso. Un aggiornamento via rete rinnova solo il firmware, non Safeboot. Un nuovo Safeboot arriva sul nodo solo con il web flasher o con `esptool`.

`--id` mostra il nome della scheda e della build, e quindi il file giusto.

## Bootloader e tabella delle partizioni per scheda

Dalla [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442), T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro e T-ETH-Elite hanno un bootloader e una tabella delle partizioni propri: `bootloader-s3-16.bin` e `partitions-16MB.bin`. Se fai un flash completo con `esptool`, usa questi al posto dei file generali. Gli indirizzi restano uguali (bootloader `0x0000`, tabella delle partizioni `0x8000`). LilyGo T3 S3 V1.3 ed EoRa-S3-400TB richiedono `bootloader-s3-4.bin` con il file generale `partitions.bin`. Tutte le altre schede ESP32-S3 usano `bootloader-s3.bin` e `partitions.bin`, anche se la loro flash è più grande. Dopo il web flasher il primo avvio di un T-Deck dura sensibilmente di più.

## Cosa reimpostare dopo un aggiornamento

Con tutte le versioni citate qui le impostazioni restano. Eccezioni, a seconda della versione precedente:

| Riguarda | Dopo l'aggiornamento | Motivo |
| --- | --- | --- |
| T-Beam con SX127x, LoRa32 V2.1, su cui girava la prima build della `v4.41a.12.24` del 25 dicembre 2026 (la release è stata ricompilata lo stesso giorno con lo stesso numero) | se necessario `--txpower 20` (vedi [potenza di trasmissione](04-radio-and-mesh.md)) | questa build limitava a 17 dBm e salvava il valore; la build attuale consente di nuovo 20 dBm ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| INA226 disattivato di proposito | imposta ancora una volta `--ina226 off` | solo ora viene salvato in modo permanente ([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| Valori dell'INA226 nella posizione | `--ina226 tx on` | ora di fabbrica è disattivato ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Stazione senza GPS a livello del mare | `--setalt 0` | uno 0 salvato vale come "non impostato" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Heltec V3 e RAK4631 con `--lowpower on` | se necessario spegni singolarmente WiFi, GPS e display | `--lowpower` non li spegne più insieme ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| DHT11, DHT22, LPS22 con offset | controlla `--tempoff in` | l'offset salvato ora ha effetto ([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

Prima di aggiornamenti importanti [salva le impostazioni](02-console-clock-settings.md#salvare-e-trasferire-le-impostazioni).

---

[Manuale utente](../USER_MANUAL.md) · [Console, ora e impostazioni](02-console-clock-settings.md) →
