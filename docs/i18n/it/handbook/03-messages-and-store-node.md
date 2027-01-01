# Messaggi, consegna e nodi di deposito

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · aggiornato al 31 dicembre 2026 · Firmware 4.41a (`dev`)

Approfondimento del [capitolo 4, Uso](../USER_MANUAL.md#4-uso) e della sezione [Nodo di deposito](../USER_MANUAL.md#nodo-di-deposito).

## Il percorso di un messaggio diretto

1. Il nodo invia il messaggio e aspetta la conferma del destinatario.
2. Se non arriva, lo ripete fino a tre volte a intervalli di 40 secondi. In tutto sono quattro trasmissioni in poco più di due minuti ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).
3. Il destinatario mostra il messaggio una volta sola, ma conferma ogni ripetizione.
4. Se non arriva nessuna conferma, il messaggio è considerato fallito (✗).

Dalla [#1168](https://github.com/icssw-org/MeshCom-Firmware/pull/1168) ogni ripetizione porta un nuovo identificativo. Per questo i relay la inoltrano di nuovo. Di conseguenza i nodi con firmware molto vecchio possono mostrare il testo più volte.

I messaggi a tutti e ai gruppi non hanno una conferma del destinatario.

Su un gateway, nell'app può comparire una riga come `OE0XXX-1 :ack358`. Non è un nuovo messaggio, ma la ricevuta del tuo messaggio diretto. È arrivata tramite il server.

## Lunghezza del testo

- L'inserimento nell'app, sul web e sul T-Deck conta in byte: 149 byte, per i messaggi diretti e di gruppo meno la destinazione. Una lettera accentata occupa 2 byte, un'emoji di solito 4 ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)).
- Con un `--maxhop` alto il nodo rifiuta i testi molto lunghi, perché ogni relay allunga la trama. In passato venivano troncati lungo il percorso ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)).
- I caratteri che un display non può mostrare vengono traslitterati, per esempio `ł` in `l` ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)). Il testo trasmesso resta invariato.

## Coda di trasmissione

Il nodo trasmette solo quando il canale è libero. Fino ad allora i messaggi aspettano in una coda. L'interfaccia web la mostra come "TX queue".

| Che cosa aspetta | Scade dopo |
| --- | --- |
| i tuoi testi e i messaggi in attesa di conferma | non scadono per il tempo di attesa |
| testi inoltrati | 300 s |
| beacon HEY | 180 s |
| posizioni | 120 s |
| conferme inoltrate | 90 s |

Se invii troppo e troppo in fretta, il tuo nodo ti risponde con codici Q. Non vanno mai in aria ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115), [#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)):

| Messaggio | Significato |
| --- | --- |
| `QRS` | invia più lentamente |
| `QRT` | smetti di inviare, coda piena |
| `QTA` | il messaggio è stato scartato |
| `QRV` | di nuovo pronto |

## Il nodo di deposito in dettaglio

Un nodo di deposito conserva messaggi diretti per stazioni al momento non raggiungibili. Li consegna appena sente di nuovo direttamente il destinatario. È disponibile su schede ESP32-S3, RAK4631, T114, T-Echo e Faketec ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).

| Impostazione | Effetto | Predefinito |
| --- | --- | --- |
| `--store off` | disattivato | sì |
| `--store own` | destinatari con lo stesso nominativo del nodo, qualsiasi SSID | |
| `--store list` | nominativi di `--storecall`, al massimo 16 | |
| `--store heard` | destinatari sentiti nelle ultime 12 ore | |
| `--storetime 1-168` | tempo di conservazione in ore | 24 |
| `--storeslots 1-50` | numero di posti | 50 |
| `--storenotice on/off` | avviso `:sto` al mittente | attivo |

La consegna avviene così:

- nove tentativi in poco più di sette minuti, poi una pausa di un'ora
- al massimo 20 azioni all'ora e nessuna se il canale è occupato per più del 25 %
- si ferma appena il destinatario conferma o un altro nodo consegna lo stesso messaggio

> ℹ️ La casella sta solo nella memoria di lavoro. Un riavvio cancella tutti i messaggi conservati. Non è nemmeno un archivio da rileggere: i vecchi messaggi non si possono recuperare da lì.

Un gateway con casella prende in consegna anche i messaggi diretti dal server ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Con un firmware precedente alla [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257) un nodo di deposito poteva ripetere lo stesso messaggio per ore; aggiorna questi nodi.

Per il tuo traffico radio di solito basta `--store own`. `--store heard` è adatto a nodi fissi in buona posizione.

## Ping

```
--pingcall OE0XXX-1
--ping start
--ping stop
--pingcall none
```

La destinazione è sempre un nominativo, non un gruppo ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Intervallo e numero sono fissi. Il risultato resta sul display per 10 secondi ([#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280)). In modalità track il nodo non invia ping, ma risponde a quelli degli altri ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

Finché è impostata una destinazione per il ping, il nodo non invia né `HEY` né `HN`, nemmeno dopo un riavvio. `--ping stop` termina solo i ping. Dopo la prova inserisci quindi `--pingcall none`.

## Nascondere il traffico indesiderato

- `--blockcall OE0XXX` scarta tutto ciò che arriva da questo nominativo o attraverso questo nominativo, con qualsiasi SSID; `--blockcall OE0XXX-5` blocca solo questo SSID. L'inserimento sostituisce l'intero elenco: al massimo 16 voci, separate da virgole. `none` svuota l'elenco, `--blockcall` da solo lo mostra ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--nomsgall on` nasconde i messaggi a tutti: sul display, nell'app e nell'interfaccia web. Vengono comunque inoltrati.
- `--nopmother on` non passa a UDP esterno e KISS i messaggi diretti di altre stazioni ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

---

← [Console, ora e impostazioni](02-console-clock-settings.md) · [Manuale utente](../USER_MANUAL.md) · [Radio, mesh e nodi vicini](04-radio-and-mesh.md) →
