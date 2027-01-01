# Radio, mesh e nodi vicini

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · Aggiornato al: 31 dicembre 2026 · Firmware 4.41a (`dev`)

Altri dettagli sul [capitolo 4, Uso](../USER_MANUAL.md#4-uso) e sull'elenco dei comandi [Radio e mesh](../USER_MANUAL.md#radio-e-mesh).

## Inoltro

- `--mesh on` inoltra i messaggi degli altri. Con `--mesh off` i tuoi messaggi, il gateway e la casella continuano a funzionare ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--maxhop 1-6` stabilisce attraverso quanti relay passa un tuo testo. Il valore predefinito è 4. Più hop costano tempo di trasmissione in tutta la rete.
- Un relay con il ricevitore molto disturbato aspetta di più prima di inoltrare. Così i nodi in posizione migliore hanno la precedenza (`--relaynoise`, attivo di fabbrica, [#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Un relay tace se tutti i suoi vicini hanno già il messaggio. Questa decisione è integrata e non si può cambiare ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).

## Perché il percorso mostra una sola via

**MeshCom non ha una rotta fissa. Il percorso mostrato appartiene a una sola copia del messaggio, e il messaggio successivo può prendere un'altra via.**

- Ogni stazione che sente un messaggio e ha il permesso di inoltrarlo può passarlo avanti. Lo stesso messaggio viaggia per più vie contemporaneamente.
- Un nodo che ha già il messaggio scarta tutte le copie successive. Si vede solo il percorso della prima copia; altre possono aver fatto una via più breve o migliore.
- Cambia ogni volta: dipende da chi sente il mittente in quel momento e da chi trova per primo il canale libero.

Il percorso non ti dice quindi quale collegamento sia il migliore, né che una stazione presente nel percorso sia necessaria. Per provare un collegamento diretto usa il [Ping](03-messages-and-store-node.md#ping).

## I beacon e i loro tempi

| Beacon | Contenuto | Intervallo |
| --- | --- | --- |
| Posizione | luogo, batteria, valori misurati | ogni 30 minuti; con il GPS spento regolabile con `--postime` |
| `HEY` | "ci sono", numero di vicini | all'avvio, poi a intervalli crescenti da 1 a 30 minuti; se cambia il numero di vicini, l'intervallo riparte dall'inizio; viene saltato se il nodo sente abbastanza altri `HEY` |
| `HN` | chi il nodo sente direttamente, al massimo 8 voci | ogni 15 minuti, il primo 5 minuti dopo l'avvio |

Un gateway collegato al server invia un `HEY` almeno ogni 30 minuti circa. T-Deck, T-Deck Plus, E290 e la build `E22_XML-DevKitC` aspettano ogni volta 10 minuti in più.

Dalla [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417) tutti i nodi inviano `HN`, con l'SNR, e dopo la versione 4.41a.12.24 anche con l'RSSI ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Eccezione: se è impostata una destinazione per il ping, il nodo non invia né `HEY` né `HN` (vedi [Ping](03-messages-and-store-node.md#ping)). Tra due posizioni automatiche passano almeno 60 secondi ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Guardare i propri vicini

| Comando | Mostra |
| --- | --- |
| `--mheard` | stazioni sentite nelle ultime 12 ore, prima le più recenti |
| `--path` | numero di hop e vicini per mittente |
| `--neighbours` | chi sente chi, sotto forma di matrice |
| `--nbrreset` | svuota la matrice e con essa anche MHeard e Path |

Le pagine MHeard e Path dell'interfaccia web mostrano anche la versione del firmware di ogni stazione ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Un rapporto `HN` con RSSI viene scartato dalla versione 4.41a.12.24 e dalle precedenti; nella loro matrice queste voci quindi mancano.

**Voci nell'elenco dei vicini** (pagine "MHeard" e "Neighbours" dell'interfaccia web):

- **Hears me: yes, … dB** (mi sente: sì): Il vicino ha segnalato che ti sente, con questo SNR.
- **Hears me: not reported** (non segnalato): Non è ancora arrivata una segnalazione del genere. Non significa che non ti senta. Un rapporto `HN` nomina solo le 8 stazioni più forti, a partire da -16 dB di SNR; i firmware più vecchi e i nodi con una destinazione ping impostata non ne inviano.
- **Cov:** quanti altri vicini diretti sentono a loro volta questa stazione.
- **Role** o **Relay role** (ruolo di relay): `Super` è il super node (vedi sotto). `Needed` sente almeno una stazione che nessun altro vicino sente. `Redundant` non sente nulla che non sentano anche altri.
- **Super node in range** (super node a portata): il vicino che ti è più prezioso come relay. Ci sono almeno 2 stazioni che solo lui sente, e almeno il doppio rispetto al secondo miglior vicino. Altrimenti compare `none`. È solo un'informazione.

## Potenza di trasmissione

`--txpower` imposta il chip radio, non la potenza all'antenna. Le schede con un amplificatore a valle erogano di più.

| Schede | Predefinito (dBm) | Ammesso (dBm) |
| --- | --- | --- |
| la maggior parte, come Heltec V3 e V4 | 22 | da 1 a 22 |
| RAK4631, Faketec, E213, Wireless Paper | 22 | da 2 a 22 |
| T-Deck Pro | 21 | da 1 a 22 |
| T-Beam con SX127x, LoRa32 V2.1 | 20 | da 2 a 17 e 20 |
| ESP32 LoRa-APRS con RA-01 | 10 | da 2 a 17 e 20 |
| ESP32 LoRa-APRS con E22 | 10 | da 1 a 22 |
| Heltec V2 | 15 | da 2 a 15 |
| T3-S3 V1.3, T-Connect Pro | 8 | da 1 a 22 |
| T-Beam 1W | 8 | impostabile da 1 a 22, effettivi al massimo 19; 18 o 16 a seconda dell'alimentazione, vedi [Batteria e risparmio energetico](../USER_MANUAL.md#batteria-e-risparmio-energetico) |

Sugli SX127x i 20 dBm sono una modalità ad alta potenza. Il costruttore ammette per questa modalità al massimo l'1 % di tempo di trasmissione ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)). Per i relay con molto traffico 17 dBm è la scelta sicura.

**Amplificatore di potenza esterno:** Nel firmware non è documentata un'uscita per commutarlo. Riduci la potenza del chip radio quanto richiede l'amplificatore. Più potenza di trasmissione senza una ricezione migliore serve a poco: ti sentono lontano, ma tu non senti gli altri e li disturbi.

## Portata e antenna

Se non senti nessuno o nessuno ti sente, la causa di solito è l'antenna o la postazione. Controlla in questo ordine:

1. **Il nodo riceve?** Vedi [Controllare la ricezione](#controllare-la-ricezione), e inoltre `--mheard`.
2. **Trasmette?** Inserisci `--sendpos`. Oppure invia un messaggio al gruppo 9 nell'interfaccia web: un ✓ significa che un altro nodo ti ha sentito.
3. **C'è qualcuno a portata?** Guarda la [mappa MeshCom](https://meshmap.oevsv.at/).

L'antenna va montata verticale, in alto e possibilmente all'aperto, per la banda giusta, con un cavo corto a bassa perdita. Altezza e visuale libera rendono più della potenza di trasmissione.

## Migliorare la ricezione

- `--setboostedgain on` aumenta la sensibilità del ricevitore e consuma un po' di più. Poi il nodo si riavvia; su T-Deck e T-Deck Plus inserisci tu `--reboot`. Solo le schede con SX126x conoscono questo comando, e tra queste non Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3 e T5 E-Paper.
- **Heltec V4.3:** `--rxamp off` esclude l'amplificatore di ricezione se un trasmettitore forte nelle vicinanze disturba ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **T-Beam, LoRa32 V2.1, Heltec V2, RA-01:** Prima della [#1438](https://github.com/icssw-org/MeshCom-Firmware/pull/1438) il ricevitore si spegneva dopo poco più di 8 secondi senza traffico. Aggiorna assolutamente queste schede.
- **EoRa-S3-400TB:** All'avvio il nodo riconosce l'oscillatore del modulo radio. `--radioosc` mostra il risultato ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Il comando esiste solo dopo la versione 4.41a.12.24.

## Filtro di banda

Un filtro di banda conviene solo se c'è un trasmettitore forte nelle vicinanze, come una stazione radio base della rete cellulare o un trasmettitore radiotelevisivo. Prima [misura il rumore di fondo](#spettro). Il trasmettitore può anche essere su una frequenza del tutto diversa: l'amplificatore di ricezione di un utente era sovraccaricato da una stazione DAB vicino a 217 MHz, e uno stub coassiale usato come filtro notch ha abbassato il rumore di fondo di 22 dB.

- Anche il tuo segnale di trasmissione passa attraverso il filtro. Controlla nel datasheet la potenza ammessa: molti piccoli filtri SAW sopportano al massimo 20 dBm, mentre la maggior parte delle schede trasmette di fabbrica con 22 dBm. Imposta la potenza qualche dB sotto il limite del filtro, per esempio `--txpower 17` per un filtro da 20 dBm.
- Dopo un amplificatore di potenza un piccolo filtro SAW non è adatto. Vale anche per le schede con amplificatore integrato come il T-Beam 1W: lì conta la potenza di uscita, non il valore di `--txpower`.
- Un preamplificatore non aiuta contro i disturbi.

## Spettro

"Scan now" nell'interfaccia web o `--spectrum` misura la zona intorno al tuo canale, con `EU8` da 432 a 434 MHz. Durante la misura il nodo non riceve. Un segnale stretto appare largo circa 234 kHz, perché tanto è largo il filtro di misura ([#1388](https://github.com/icssw-org/MeshCom-Firmware/pull/1388), [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)). La misura esiste solo sulle schede ESP32 con SX126x, ma non su Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3, T-Deck Pro e T5 E-Paper. Le schede non supportate rispondono a `--spectrum` con `SCAN ERR`. Attenzione: già aprire la pagina "Spectrum" avvia fino a 10 misure di seguito. Un clic su "Stop" termina la serie.

**Qual è un buon valore?** Più basso è il rumore di fondo, meglio è. I valori si basano sull'esperienza, quindi sono una stima:

| Rumore di fondo nella scansione | Valutazione |
| --- | --- |
| intorno a -115 dBm | molto silenzioso |
| da -110 a -105 dBm | normale in città |
| -100 dBm e oltre | cerca la causa: alimentatori switching, lampade LED, computer, trasmettitori forti |

Le schede con amplificatore di ricezione, come il T-Beam 1W, mostrano valori più alti. Confronta queste schede solo con se stesse, per esempio con l'antenna in un altro punto.

## Controllare la ricezione

`--info` mostra nella riga `RXSIL` i periodi senza alcuna ricezione dall'avvio in poi ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Periodi lunghi nonostante vicini attivi indicano un problema del nodo. `--loradebug on` mostra i dettagli, ma rallenta il nodo e dopo va disattivato di nuovo.

## Un nodo può soltanto ricevere?

No, questa impostazione non esiste. Anche con `--mesh off` il nodo continua a trasmettere: le proprie posizioni, `HEY`, `HN`, conferme e, come gateway, il traffico dal server.

Così trasmette il meno possibile:

- `--mesh off`: non inoltrare nulla
- `--gateway nopos`: come gateway, non trasmettere le posizioni dal server
- `--gps off` e `--postime 86400`: la propria posizione solo una volta al giorno
- `--track off`

Anche la potenza più bassa (1 o 2 dBm) è pur sempre una trasmissione. Non collegare quindi mai il nodo all'antenna di un altro ricevitore tramite un raccordo a T o uno splitter, il ricevitore può danneggiarsi.

---

← [Messaggi, consegna e nodi di deposito](03-messages-and-store-node.md) · [Manuale utente](../USER_MANUAL.md) · [Rete, gateway e gestione remota](05-network-and-gateway.md) →
