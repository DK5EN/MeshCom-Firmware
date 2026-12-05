# MC5 risparmia quasi il 45 % del tempo di trasmissione, ma la transizione diventa sostenibile solo con meno frame

> **Traduzione italiana per commenti e discussione.** Questo documento è la traduzione del concetto tedesco [`12-mc5-protokoll.md`](12-mc5-protokoll.md), stato del commit `3930d02e` del 01.12.2026. **Aggiornamento 03.12.2026:** le sezioni 4.9 e 4.10, la decisione 7.12, il blocco HN in 4.5 e le righe sull'inoltro mirato in 8 sono allo stato del 03.12.2026, così come 4.11 (carico dei nodi), l'obiettivo e il limite di 16 Hop in 4.9. Il confronto con Meshtastic e MeshCore sta in 7.11 dell'originale tedesco. La chiusura della richiesta KISS Direct RF in 4.7 è allo stato del 03.12.2026. La voce sulla discussione #1146 tra le idee scartate in 4.9 è del 05.12.2026. Il resto è allo stato del 01.12.2026; i rimandi a 4.1 (profilo radio proprio), 7.11 e all'Appendice F rinviano all'originale tedesco. È una proposta di lavoro, non una decisione: commenti, domande e obiezioni sono benvenuti, sia sul formato sia sulle priorità. In caso di dubbio fa fede l'originale tedesco. Contatto: DK5EN.

- **Stato:** 01.12.2026, ultima verifica rispetto al codice. Novità: mittente in testo in chiaro (4.3), trasferimento di file e clip vocali come estensione MC5 (4.7), throughput, modem a doppia velocità, sync word e backbone (4.8)
- **Stato del firmware:** fork-dev `b8c94f94`, base 4.40a. Situazione sul campo per la coesistenza: release ufficiale v4.40a (02.10.2026) sul 78 % e v4.35p sul 12 % dei 1.887 nodi che inviano dati (statistica firmware di un server di mappe, 30.11.2026)
- **Tipo:** Concetto per il team ICSSW. Ricerca e prototipo su una registrazione, nessuna modifica al firmware, nulla trasmesso.
- **Base di misura:** 613.495 frame ascoltati da 70 flussi di registrazione, dal 23.08.2026 al 15.11.2026. Profilo radio EU8: SF11, BW 250 kHz, CR 4/6, preambolo 8, header esplicito, CRC attivo. I tempi di trasmissione sono arrotondati a simboli interi.
- **Fonti:** Tutti i rapporti di misura si trovano in `docs/research/lora-bytes/`. Nomi brevi nelle tabelle: 00 Obiettivi, 01 Baseline MC4, 04 Ricerca, 05 Esperimento, 05a Struttura, 05b Testo, 06 Numero di frame, 06a Gateway, 06b Beacon.
  Rapporti: [00](../research/lora-bytes/00-problem-goal-criteria.md), [01](../research/lora-bytes/01-protocol-baseline.md), [04](../research/lora-bytes/04-research.md), [05](../research/lora-bytes/05-experiment.md)
  Rapporti parziali: [05a](../research/lora-bytes/05a-experiment-structure.md), [05b](../research/lora-bytes/05b-experiment-text.md)
  Numero di frame: [06](../research/lora-bytes/06-frame-count.md), [06a](../research/lora-bytes/06a-framecount-gateway.md), [06b](../research/lora-bytes/06b-framecount-beacons.md)
  Altro: [Misura del sync word](../syncword-onair-20261121.md), [Campagna sulla topologia](../meshcom5-campaign.md), [Formato dei frame MC4](11-wire-format.md)

**Nel prototipo, senza compressione del testo, un frame MC5 binario richiede in media il 55,5 % del tempo di trasmissione del frame MC4 (05 §2). Nella transizione, con entrambi i formati trasmessi uno dopo l'altro, il carico sale quindi a 1,555 volte quello attuale, e scende sotto 1,4 solo con meno frame, non con meno byte.**

Il 55,5 % è una media sull'intero traffico ascoltato, non il valore per singolo frame. Nell'esempio un frame di chat si attesta a 0,77 (Appendice D). Con la compressione del testo, prevista solo con MC5.1, i valori sono 52,7 % e 1,527 (05 §2).

_Raccomandazione (DK5EN): costruire il formato come nel prototipo, introdurre le leve sul numero di frame già su MC4, rinviare la compressione del testo a MC5.1. Indipendentemente da ciò, correggere l'identificativo del primo byte, verificare i byte da 1 a 4 rispetto agli ID MC4 e verificare la ricezione MC4 sulla versione diffusa più vecchia (sezione 5)._

> **Decisioni necessarie:** dieci, ciascuna con raccomandazione e conseguenze nella sezione 7. Le prime tre fissano il formato e dopo l'avvio si possono cambiare solo con un MC5.1.
>
> 1. **Forma del percorso:** hash di 2 byte per Relay, solo contatore di Hop o nominativi completi.
> 2. **Risoluzione della posizione:** 21/22 bit, 22/23 bit o 24/25 bit.
> 3. **Campi del trailer:** eliminare da ogni frame MOD e LASTHW, i campi per la modulazione e l'hardware dell'ultimo Relay, e inviare hardware e firmware solo nell'HEY, oppure mantenerli.
> 4. **Valori obiettivo:** mantenere 40 % e 1,4 e misurare separatamente il numero di frame, oppure allentarli a 56 % e 1,56.
> 5. **Compressione del testo:** rilasciarla con MC5 o rinviarla a MC5.1.
> 6. **Inoltro degli HEY:** il beacon di vicinato HEY al massimo a 1 Relay di distanza, al massimo 2 Relay più correzione del firmware, oppure come oggi.
> 7. **Intervallo HEY:** 30 minuti con fase rapida, 60 minuti oppure come oggi.
> 8. **Ripetizioni POS:** nel messaggio di posizione POS sopprimere il payload identico, sopprimere la posizione invariata oppure come oggi.
> 9. **Sincronizzazione dell'ora:** beacon del server ogni 30 minuti più frame MC5 tipizzato, campo orario nell'HEY del Gateway oppure come oggi.
> 10. **ACK:** un Gateway conferma un testo, finestra di aggregazione, oppure nella transizione solo l'ACK MC4.

## Fatti chiave

- **Oggi:** il 53 % dei byte ascoltati non è contenuto utile. La cornice fissa costa 17 byte per frame, ogni Relay aggiunge il proprio nominativo in ASCII al percorso (00 §1, 01 §1).
- **Prototipo:** in media 35,3 invece di 79,9 byte e 503 invece di 906 ms. È la fase V5 del prototipo senza compressione del testo. Con la compressione del testo, fase V6 e MC5.1, sono 32,4 byte e 478 ms (05 §2).
  - **Andata e ritorno:** tutti i 613.479 frame V5 tornano senza errori. Ogni frame viene decodificato da solo, in ordine casuale e con il 30 % dei frame scartati: 429.199 decodifiche, 0 errori (05a §7).
  - **Ricaduta al testo grezzo:** POS 1.517 su 156.017, HEY 2.028 su 227.159, nominativi 5.133 su 529.981, 16 HEY con dati del dispositivo inutilizzabili (05a §7).
- **Limite inferiore:** preambolo e header costano 166 ms per frame, cioè il 33 % del frame MC5 medio. Sotto circa il 50 % aiuta solo un numero minore di frame (05 §1).
- **Transizione:** MC4 più MC5 costano senza compressione del testo 1,555 volte il tempo di trasmissione attuale, con compressione del testo 1,527. Senza alcun risparmio sarebbero 2,0 (05 §2).
- **Leve sul numero di frame:** meno Relay degli HEY, intervalli HEY e POS più lunghi e un beacon ogni 30 minuti riducono il carico della transizione. Il pacchetto moderato raggiunge senza compressione del testo circa 1,35 con il solo MC5 e 0,96 con entrambi i formati, quello forte circa da 0,72 a 0,81 con entrambi i formati. Sono limiti inferiori del carico, vedi 7.4.
  - **Origine:** 06 e 06b calcolano con compressione del testo 1,33 e 0,94 per il pacchetto moderato e da 0,70 a 0,79 per quello forte. I valori senza compressione sono una stima propria (06 §3, 06b §5).
  - **Condizione:** entrambi i formati solo se tutti i trasmettitori e i Relay MC4 sono aggiornati.
- **Fattibile subito:** l'intervallo del beacon orario è un'impostazione del server. Portato a 30 minuti, per i beacon MC4 e MC5 contemporaneamente, riduce il carico della transizione senza firmware da 1,53 a 1,41 con compressione del testo (06a, beacon orari). Senza compressione si passa da 1,56 a circa 1,43, stima propria.
- **Coesistenza:** un nodo MC4 scarta un frame con primo byte sconosciuto senza Relay, visualizzazione e ACK. Questo è stato letto nel codice su fork-dev, v4.40a e v4.35p. Su tutte le versioni ufficiali fino a v4.40a la ricezione, prima della decodifica, rilascia la trasmissione MC4 il cui ID coincide con i byte da 1 a 4 del frame ricevuto. Test al banco di prova aperto (sezione 5).
- **Mittente in testo in chiaro:** richiesta di DK5EN del 01.12.2026. Il nominativo del mittente si trova in ASCII subito dopo il primo byte, la SSID segue come un byte binario, il resto è binario. Costo stimato circa 1,7 byte e 15 ms per frame, MC5 rispetto a MC4 circa 0,57 invece di 0,555. Stima propria, non ricalcolata (4.3).
- **Trasferimento di file:** desiderato e pianificato come estensione MC5 con un proprio tipo di frame binario, richiedente principale David IK5XMK (Issue #1344). La via tramite testo APRS ha raggiunto, misurata, circa 0,5 byte/s, KISS Direct RF è stato respinto, IK5XMK ha chiuso la richiesta il 03.12.2026 (4.7).
- **Throughput:** EU8 porta lordi circa 900 bit/s, di cui molto va perso in overhead di protocollo, a cui si aggiungono broadcast e Relay. OE1KFR sta sperimentando un modem a doppia velocità, un backbone con build di ripetitori dedicate è un'idea iniziale (4.8).
- **Limite:** il prototipo gira in Python. Flash, RAM e CPU su ESP32 e nRF52 non sono misurati, le leve sul numero di frame sono calcolate e non simulate (sezione 9).

## Indice

[1 Risultato](#1-risultato) · [2 Situazione attuale](#2-situazione-attuale-mc4-oggi) · [3 Obiettivo](#3-obiettivo-il-frame-mc5) · [4 Elementi costitutivi](#4-elementi-costitutivi) · [5 Scenari di errore](#5-scenari-di-errore)
[6 Rollout](#6-rollout) · [7 Decisioni](#7-decisioni) · [8 Punti aperti](#8-punti-aperti) · [9 Limiti](#9-limiti-dello-studio) · [Approfondimento tecnico](#approfondimento-tecnico-per-sviluppatori)

## 1. Risultato

- **Situazione:** MC4 spreca tempo di trasmissione in overhead di protocollo, percorso e numeri ASCII. Il canale è già occupato, in media al 10,8 %, nel sito più denso al 24,3 % (00 §1).
- **Complicazione:** è stata deliberata una transizione di 12-18 mesi in cui il frame MC4 e il frame MC5 vengono trasmessi uno dopo l'altro (delibera 29.11.2026). Ogni byte MC5 è quindi tempo di trasmissione in aggiunta al carico attuale.
- **Risposta:** MC5 riduce il tempo di trasmissione in media al 55,5 % di MC4, con compressione del testo al 52,7 %. L'obiettivo 1,4 nella transizione si raggiunge solo con un pacchetto di formato e numero di frame. L'obiettivo del 40 % per messaggio resta mancato anche in quel caso.

**Ne consegue:**

1. **Fase 1, solo MC4:** beacon orario a 30 minuti e leve sul numero di frame su MC4. Il pacchetto moderato riduce il carico MC4 fino al 32,0 %, un limite superiore del risparmio (06b §5).
2. **Fase 2, specifica e verifica:** layout dei bit, vettori di test, identificativo del primo byte, byte da 1 a 4 rispetto agli ID MC4, test di ricezione MC4 su v4.40a e v4.35p, misurare Flash e RAM.
3. **Fase 3, ricevere MC5:** tutti i nodi decodificano MC5 e non trasmettono ancora nulla.
4. **Fase 4, transizione:** MC4 e MC5 uno dopo l'altro. Il carico è 1,555, con leve sul numero di frame e beacon nel migliore dei casi circa 1,35 se solo MC5 segue la nuova regola, e 0,96 se la segue anche MC4.
5. **Fase 5, spegnere MC4:** MC5 porta il traffico con il 55,5 % del tempo di trasmissione attuale, con MC5.1 e compressione del testo con il 52,7 %.

_Raccomandazione (DK5EN): iniziare subito la fase 1, perché non richiede il formato e riduce il carico della transizione. Avviare la fase 3 solo quando la fase 2 ha confermato la ricezione MC4 al banco di prova._

## 2. Situazione attuale: MC4 oggi

| Elemento                     | Valore                                                                                                                                                                      | Fonte                                                                    |
| ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ |
| Tipo di frame dal primo byte | 0x3A testo, 0x21 posizione POS, 0x40 HEY (beacon di vicinato), 0x41 ACK binario, 0x3C inoltro LoRa-APRS                                                                     | `src/aprs_functions.cpp:172-207`, 01 §1.2                                |
| Cornice fissa                | 17 byte: tipo, ID 4, flag 1, separatore, ripetizione del tipo, NUL, HW, MOD, FCS (checksum) 2, FW, LASTHW, sottoversione FW, marcatore finale 0x7E                          | 01 §1                                                                    |
| Percorso                     | nominativi ASCII, 9,4 byte per Relay. Un HEY cresce di 18,4 byte per Relay                                                                                                  | 00 §1, 05a §5.5                                                          |
| Relay                        | decodifica, modifica percorso e Hop, ricodifica. Se il frame più lungo non entra, viene saltato invece che accorciato                                                       | `src/lora_functions.cpp:2591-2601`                                       |
| Limite del frame             | 254 byte. Il trasmettitore rifiuta i testi troppo lunghi con un errore visibile                                                                                             | `src/configuration_global.h:303`, `src/loop_functions.cpp:5191`, 01 §1.1 |
| Budget di Hop                | testo e HEY 4, POS 2                                                                                                                                                        | `src/configuration_global.h:406-407`                                     |
| Radio                        | EU8, 433,175 MHz, SF11, BW 250 kHz, CR 4/6, preambolo 8, sync word 0x2B                                                                                                     | 01 §6, `src/configuration_global.h:656`                                  |
| Mix di traffico              | HEY 36 % e POS 34 % degli eventi ascoltati, insieme il 70 % del tempo di trasmissione. Chat circa l'11 % del tempo di trasmissione                                          | 00 §1                                                                    |
| Ridondanza                   | richiesta di ACK, risposta ACK e i 10 bit inferiori dell'ID sono un contatore, trasmesso tre volte. 22 dei 32 bit dell'ID sono costanti per nodo                            | 00 §1                                                                    |
| ACK dal Gateway              | 12 byte, due copie identiche                                                                                                                                                | `src/gw_ack_frame.h:34-62`, 01 §2.4                                      |
| Cadenza HEY                  | Trickle, un timer: 30 s, raddoppio fino a 15 min, l'HEY proprio viene omesso se sono stati ascoltati 2 HEY                                                                  | `src/configuration_global.h:537-539`                                     |
| Beacon orario                | `{CET}` come testo dal server tramite i Gateway, il 10,8 % del tempo di trasmissione MC4 ascoltato                                                                          | 06a, beacon orari                                                        |
| Primo byte sconosciuto       | `decodeAPRS` restituisce 0, il percorso di ricezione registra solo nel log e non inoltra. Il rilascio dello slot del ring fino a v4.40a avviene però prima della decodifica | `src/aprs_functions.cpp:490-507`, `src/lora_functions.cpp:1503`, sez. 5  |

## 3. Obiettivo: il frame MC5

**Un frame MC5 inizia con il byte di tipo e il mittente in testo in chiaro, poi segue un flusso di bit senza allineamento: resto dell'intestazione, corpo dipendente dal tipo, nessun trailer.** L'intestazione ha in media 86 bit, nel prototipo con mittente in base 37 erano 72. Il testo è il resto del frame, la sua lunghezza la fornisce l'header LoRa. Larghezze in bit e derivazioni si trovano nell'approfondimento tecnico.

### 3.1 Struttura

| Parte              | Larghezza                     | Contenuto                                                                                                                      |
| ------------------ | ----------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| Versione e tipo    | 8 bit                         | 3 bit versione, 5 bit tipo. Il primo byte è al tempo stesso l'identificativo in aria                                           |
| Mittente           | 8 bit per carattere più 8 bit | nominativo in ASCII dal byte 1, senza trattino. Poi un byte SSID con il bit 7 impostato, che termina anche il nominativo (4.3) |
| ID del messaggio   | 13 bit                        | 1 bit forma estesa, 12 bit contatore con bit di ripetizione. Forma estesa: 32 bit                                              |
| Flag e Hop         | 7 bit                         | Server, Track, Mesh, App offline 1 bit ciascuno, Hop residui 3 bit                                                             |
| Numero di Relay    | 4 bit                         | da 0 a 15                                                                                                                      |
| Percorso dei Relay | 16 bit per Relay              | hash del nominativo, nessun testo in chiaro. Forma del percorso: decisione 1 in 7.1                                            |
| Corpo              | per tipo                      | vedi 3.2                                                                                                                       |
| Trailer            | eliminato                     | FCS eliminato perché la CRC LoRa è attiva. NUL, 0x7E, MOD, LASTHW, HW, FW eliminati, HW e FW nell'HEY                          |

- **Mittente:** in testo in chiaro in media 54 bit, con 5,74 caratteri per nominativo base (05a §5.2). Il prototipo richiedeva 40 bit in base 37, MC4 75,8 bit.
- **Destinazione:** il nominativo di una destinazione DM resta in base 37 con 40 bit (3.2). La richiesta vale solo per il mittente.
- **Percorso:** l'origine è in testo in chiaro, ogni Relay porta 2 byte. Ciò soddisfa l'obiettivo di al massimo 2 byte per Hop per i frame di dati (05 §3).
- **Hop:** 3 bit coprono da 0 a 7. Il limite del firmware è 7 (`src/configuration_global.h:408`).

### 3.2 Corpo per tipo

| Tipo                    | Corpo dopo l'intestazione                                                                                                                                                                        | Byte MC4 | Byte MC5 | Tempo di trasmissione MC5 rispetto a MC4 |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | -------: | -------: | ---------------------------------------: |
| TXT, chat               | 2 bit tipo di destinazione: broadcast, gruppo 17 bit, nominativo 40 bit o ASCII. Per DM 1 bit per il suffisso `{NNN`, con cui MC4 richiede un ACK e che coincide con il contatore dell'ID. Testo |    103,5 |     67,0 |                                     0,54 |
| TXT, ACK di testo       | tipo di destinazione, 1 bit ack o rej, 10 bit numero                                                                                                                                             |     72,9 |     20,9 |                                     0,44 |
| TXT, testo di controllo | come TXT, il testo resta UTF-8                                                                                                                                                                   |     70,0 |     36,7 |                                     0,63 |
| POS                     | 1 bit destinazione, 1 bit forma, latitudine e longitudine, 1 o 17 bit simbolo, due lunghezze da 5 bit ciascuna, 17 bit bitmap di presenza, campi tipizzati, commento                             |    120,7 |     54,3 |                                     0,51 |
| HEY                     | 1 bit: HEY di un nodo normale H o di un Gateway HG, dati del dispositivo 24 bit, numero di vicini opzionale 8 bit, 4 bit numero di rapporti, per rapporto 15 o 22 bit                            |     76,7 |     26,2 |                                     0,49 |
| ACK dal Gateway         | byte di tipo, 3 bit Hop, 16 bit hash del mittente, 12 bit contatore confermato. Forma estesa 6 byte                                                                                              |     12,0 |      5,0 |                                     0,69 |

- **Numeri:** i byte sono valori medi dei frame ascoltati senza compressione del testo (05a §4). Il rapporto vale con compressione del testo per chat e POS, senza di essa sono 0,71 e 0,53. Per gli altri tipi è il valore senza compressione (05 §2).
- **Perché l'ACK risparmia solo 0,69:** 3, 4 e 5 byte sono lo stesso blocco di 6 simboli con 215,0 ms. I 2 byte di identificativo del mittente non costano tempo di trasmissione (05a §5.5).
- **POS e HEY:** si attestano a 0,51 e 0,49 perché i campi tipizzati sostituiscono il resto ASCII. L'HEY cresce per Relay di 4,7 invece di 18,4 byte (05a §5.5).
- **Bitmap di presenza:** indica quali dei 17 campi opzionali, come batteria, altitudine o pressione, seguono nel POS.

### 3.3 Coesistenza di MC4 e MC5

- **Identificativo:** il primo byte separa i formati. I byte di tipo MC5 non devono essere 0x21, 0x3A, 0x3C, 0x40 o 0x41. Il prototipo assegna 0x21 a POS e deve rinumerare (sezione 5). Profilo radio e sync word restano invariati.
- **Requisito per l'intestazione:** i byte da 1 a 4 di un frame MC5 non devono riprodurre l'ID di una trasmissione MC4 aperta. Dove il layout non può escluderlo, si misura la frequenza di coincidenze. Il rilascio dello slot del ring fino a v4.40a confronta solo questi 4 byte e non il primo. Un byte di tipo estraneo non basta a tale scopo.
- **Ordine di trasmissione:** un nodo compatibile con MC5 trasmette entrambi i frame dello stesso messaggio uno dopo l'altro (delibera 29.11.2026). Quale per primo non è stabilito. I nodi MC4 vedono solo il frame MC4.
- **Relay:** bozza: un Relay MC5 inoltra il frame MC5 in formato MC5, il frame MC4 come oggi. Un Relay MC4 scarta il frame MC5 e non lo inoltra.
- **Ricezione:** un nodo MC5 comprende entrambi i formati. Entrambe le copie dello stesso messaggio devono valere come una sola. La chiave per farlo non è ancora stabilita (sezione 8).
- **Gateway:** l'obiettivo è che il Gateway converta MC5 negli stessi dati UDP e JSON di MC4, così che server, app e web restino invariati (Q9 in 00). Hardware e firmware li ricava dall'ultimo HEY ascoltato.
  - **Limite:** l'ID MC4 non è ricalcolabile (4.2), i nomi dei Relay sono hash (7.1), MOD viene eliminato. Un Gateway che ascolta solo la copia MC5 non fornisce né la stessa msg_id né gli stessi nominativi del percorso.
  - **Conseguenza:** se due Gateway ascoltano copie diverse, il server mostra probabilmente il messaggio due volte, perché deduplica per ID. Ipotesi, il server non si trova in questo repository.
- **Capacità:** un nodo MC5 trasmette MC5 solo dove ha ascoltato un vicino MC5. Ciò riduce il carico sulle tratte solo MC4 (04 §9.3 E). Il meccanismo è una proposta, non misurato.

## 4. Elementi costitutivi

### 4.1 Distinzione in aria

**Decisione:** Il primo byte porta versione e tipo. Sync word, larghezza di banda e spreading factor restano invariati.

**Premesse:** I nodi MC4 scartano un primo byte sconosciuto; verificato leggendo il codice di fork-dev, v4.40a e v4.35p, ancora aperto sul banco di prova. Il rilascio dello slot del ring confronta i byte da 1 a 4 prima della decodifica (sezione 5). Un ricevitore non ascolta due sync word contemporaneamente (04 §9.3, ipotesi).

| Opzione                                | Valutazione                     | Motivo                                                                                                                                                                   |
| -------------------------------------- | ------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| A Primo byte al di fuori dei byte MC4  | scelta                          | Nessun byte aggiuntivo. Schema standard in MeshCore, Reticulum e 6LoWPAN (04 §9.1). Non protegge dal rilascio dello slot del ring, per questo vale 3.3                   |
| B Sync word propria per MC5            | scartata durante la transizione | MC4 non vedrebbe mai MC5, ma un nodo MC5 dovrebbe ascoltare due sync word. Possibile solo come taglio netto per tutti i nodi contemporaneamente (misura della sync word) |
| C Coding rate diversa                  | nessuna separazione             | MC4 decodifica ogni rate e passa i byte al firmware. CR 4/5 resta una leva: con la compressione del testo da 52,7 % a 47,0 %, manca il banco di prova                    |
| D Agganciare la parte MC5 al Frame MC4 | scartata                        | Accoppia i formati, i Relay riscrivono il percorso, non validato (04 §9.3 D)                                                                                             |
| E Flag di capacità                     | complementare, aperta           | Riduce il carico sulle tratte MC4, richiede l'apprendimento dei vicini e un test al banco di prova                                                                       |

### 4.2 ID del messaggio e rilevamento dei duplicati

**Decisione:** Contatore a 12 bit inclusi i bit di ripetizione, più 1 bit per la forma estesa a 32 bit. La chiave per il rilevamento dei duplicati è origine più 12 bit.

**Premesse:** I 20 bit della parte di nodo dell'ID MC4 coincidono con il primo valore visto nel 98,0 % dei Frame non di controllo, ma solo nel 13,5 % dei Frame di controllo (05a §5.1).

| Opzione                     | Valutazione | Motivo                                                                                            |
| --------------------------- | ----------- | ------------------------------------------------------------------------------------------------- |
| A 12 bit più forma estesa   | scelta      | La forma estesa copre lo 0,28 % degli eventi con contatore oltre 999                              |
| B Sempre 32 bit             | scartata    | 2,5 byte in più in ogni Frame                                                                     |
| C 12 bit senza forma estesa | scartata    | Lo 0,28 % andrebbe perso, contro il requisito "nessuna informazione visibile va persa" (Q1 in 00) |

- **Conseguenza:** L'ID MC4 non si può ricalcolare a partire da MC5. Ciò riguarda soprattutto i Frame di controllo, vedi sezione 8.

### 4.3 Nominativi

**Requisito (DK5EN, 01.12.2026):** Il mittente viene trasmesso in testo in chiaro, per esempio `DK5EN` per DK5EN-98. La SSID segue come un byte binario, il trattino viene eliminato. Tutto ciò che segue è binario. La destinazione DM resta in base 37.

**Premesse:**

- **Leggibile senza decoder:** Ogni ricevitore, ogni registrazione e ogni hex dump mostra chi trasmette, senza tabelle MC5 né layout dei bit. Questo aiuta l'identificazione della stazione, la ricerca dei guasti e la convivenza con dispositivi di terzi sulla QRG.
- **Confine di byte:** Il testo in chiaro è leggibile solo se inizia su un confine di byte. Per questo si trova subito dopo il byte di tipo, dal byte 1, prima del flusso di bit.
- **Caratteri:** Tutti i nominativi base della registrazione sono composti da A-Z e 0-9, lunghezza 5 nel 26,0 % e 6 nel 74,0 % delle occorrenze (05a §5.2). Questi byte sono compresi tra 0x30 e 0x5A, quindi sotto 0x80.

**Byte SSID:**

- **Fine e SSID in un solo byte:** Il bit 7 impostato segna la fine del nominativo, i bit da 0 a 6 portano la SSID. Un campo di lunghezza non serve.
- **Valori:** 0x80 significa nessuna SSID, da 0x81 a 0xE3 sono le SSID da 1 a 99. Le forme con zero iniziale, da `-00` a `-09`, si trovano tra 0xE4 e 0xED. Così si elimina il bit di escape, che nel prototipo serviva solo per queste forme.
- **Esempio:** DK5EN-98 è `44 4B 35 45 4E E2`, cioè 6 byte. Nel prototipo erano 5 byte, in MC4 con il separatore 9.

**Costi, stima propria:**

- **Byte:** In media 5,74 per 8 più 8 fa 54 bit contro 40,3 bit nel prototipo. Sono circa 1,7 byte in più per Frame.
- **Tempo di trasmissione:** Su EU8 un blocco di 6 simboli porta 44 bit e dura 49 ms. 13,6 bit in più costano in media circa 15 ms per Frame, cioè circa il 3 % del Frame MC5 medio di 503 ms.
- **Rapporto:** Il rapporto MC5 su MC4 sale così da 0,555 a circa 0,57. Il prototipo non è ancora stato ricalcolato con il mittente in testo in chiaro (sezione 8).

**Effetto collaterale sulla coesistenza:** I byte da 1 a 4 sono ora i primi quattro caratteri del mittente, non più bit dell'ID. Così scompare il caso sistematico di 3.3, in cui la copia MC5 porta l'ID della propria copia MC4. Una collisione presuppone un ID MC4 aperto composto esattamente da questi quattro caratteri stampabili. Il tasso viene dimostrato con un test host, non ipotizzato.

| Opzione                              | Valutazione                                              | Motivo                                                                                               |
| ------------------------------------ | -------------------------------------------------------- | ---------------------------------------------------------------------------------------------------- |
| A Base 37 più escape                 | sostituita per il mittente, resta per la destinazione DM | 40 bit, ogni Frame decodificabile da solo, ma non leggibile in aria                                  |
| B ASCII con campo di lunghezza       | scartata                                                 | 5 bit di lunghezza rompono il confine di byte del testo in chiaro o costano un byte intero           |
| C Tabella dei nominativi appresa     | scartata                                                 | Non leggibile senza tabella, viola il requisito che ogni Frame si decodifichi da solo (Q5 in 00)     |
| D ASCII senza trattino più byte SSID | scelta per il mittente                                   | Leggibile, allineato al byte, il byte SSID chiude il nominativo. Circa 1,7 byte in più rispetto ad A |
| E ASCII con trattino e SSID in cifre | scartata                                                 | `-98` costa 3 byte invece di 1 e richiede comunque un carattere di fine                              |

### 4.4 Posizione e valori dei sensori

**Decisione:** Campi tipizzati con una bitmap di presenza, commento come testo.

**Premesse:** Il 98,57 % delle diverse POS si può ricalcolare carattere per carattere, il resto rimane come testo grezzo dietro un bit di forma (05a §5.4).

| Opzione                                | Valutazione | Motivo                                                                                                      |
| -------------------------------------- | ----------- | ----------------------------------------------------------------------------------------------------------- |
| A Campi tipizzati                      | scelta      | 55 % di byte in meno per POS, 47 % di tempo di trasmissione in meno (05a §4)                                |
| B Delta rispetto all'ultimo beacon     | scartata    | Nel caso ottimistico 6,6 % del tempo di trasmissione POS, con stato, risincronizzazione a ogni ancora persa |
| C Id di profilo per la bitmap          | MC5.1       | Risparmia circa 1,5 byte per POS, non implementato nel prototipo                                            |
| D Altitudine o batteria più grossolane | scartata    | Risparmia circa 1 byte, ma perde valori (Q1 in 00)                                                          |

### 4.5 HEY e ACK

**Decisione:** HEY come formato regolare con rapporti per Relay. ACK di 5 byte incluso l'hash del mittente.

**Premesse:** MC4 associa un ACK tramite l'ID completo a 32 bit. Con un contatore di soli 12 bit, il 71,5 % degli ID confermati condivide il contatore con l'ACK di un altro mittente, con l'hash lo 0,0 % (05a §5.5).

- **Lacuna: HN manca in MC5.** L'HEY MC5 conosce solo 1 bit per H o HG (3.2). Il rapporto di vicinato HN non esiste in questo concetto. Questa lacuna deve essere colmata dalla specifica.
  - **HN oggi:** Tipo di frame `@` verso la destinazione `HN`, budget di Hop 0, non viene mai inoltrato. Contenuto: chi il nodo sente direttamente, con SNR, al massimo 8 voci, SNR da -16 dB, sentiti negli ultimi 60 min, ogni 15 min (`src/loop_functions.cpp:6445`, `src/nbr_matrix.h:186-203`).
  - **Chi trasmette:** solo i nodi senza funzione di Relay e di Gateway (`src/loop_functions.cpp:6526`). Proprio i Relay quindi non segnalano chi sentono.
  - **Perché conta:** Solo HN documenta una tratta nella direzione di trasmissione del vicino. Gli HEY inoltrati documentano le tratte solo verso chi ascolta. I percorsi mirati dalla tabella dei vicini e la segnalazione delle collisioni di hash nel raggio di 2 Hop richiedono HN (4.9).
  - **Costi in MC5:** con hash di 2 byte e 1 byte di SNR per voce circa 24 byte per 8 voci, oggi fino a circa 112 byte. Stima propria.

| Opzione                          | Valutazione | Motivo                                                                               |
| -------------------------------- | ----------- | ------------------------------------------------------------------------------------ |
| A ACK di 5 byte con hash         | scelta      | Stesso tempo di trasmissione di 3 byte, ma nessun ACK altrui viene accettato         |
| B ACK di 3 byte solo contatore   | scartata    | Un nodo accetterebbe un ACK altrui con il proprio contatore                          |
| C Lasciare HEY come testo grezzo | scartata    | HEY è il 36 % degli eventi ricevuti, la tipizzazione lì risparmia il 65,9 % dei byte |

### 4.6 Testo ed estendibilità

**Decisione:** Testo in UTF-8 nel resto del Frame. Versione in 3 bit. Un tipo sconosciuto o una versione sconosciuta viene scartato e non inoltrato.

**Premesse:** Un Frame che un nodo non comprende non deve avere alcun effetto. Così MC5.1 si può introdurre senza una seconda transizione (Q4 in 00).

| Opzione                                | Valutazione | Motivo                                                           |
| -------------------------------------- | ----------- | ---------------------------------------------------------------- |
| A Layout dei bit con bit di versione   | scelta      | Frame più piccoli, estensione tramite versione e bit riservati   |
| B Protobuf o CBOR                      | scartata    | Un byte di tag per campo costa più di un layout dei bit (04 §11) |
| C Campo di testo con byte di lunghezza | scartata    | La lunghezza LoRa fornisce la stessa informazione senza byte     |

### 4.7 Trasferimento di file come estensione MC5

**Direzione:** Il trasferimento di file è desiderato e diventerà un'estensione MC5 con un proprio tipo di Frame binario. Funziona all'interno del protocollo MeshCom, non accanto a esso. Un modem a collegamento diretto tramite KISS non è nella roadmap. Non ancora specificato e non deciso (sezione 8).

- **Origine:** Issue upstream #1344 "KISS Direct RF Mode" del 27.11.2026, risposta di DK5EN del 01.12.2026, etichetta `MeshCom 5.0`. IK5XMK ha chiuso la richiesta il 03.12.2026, l'issue può essere chiusa.
- **Richiedente principale:** David IK5XMK è un utente chiave di questa funzione. Ha costruito un proprio strumento e lo ha testato in aria. I suoi requisiti su dimensione dei file, tempo di attesa e vicinanza al Gateway sono stati richiesti.
- **Applicazione:** Dati strutturati da A a B, per esempio un elenco di beni necessari tra due stazioni in quota senza Internet. In seguito piccole immagini e brevi clip vocali. Il focus sono le comunicazioni di emergenza (EMCOMM).

**Premesse:**

- **Stessa QRG:** Ogni trasmissione occupa il canale per tutti i nodi in portata. Un Frame con Hop 0 resta comunque in aria, viene meno solo il Relay.
- **Le priorità restano:** Il traffico umano ha la precedenza sui blocchi di file. Oggi ogni nodo ordina la propria coda di trasmissione in cinque classi, e una classe più alta attende anche meno prima dell'accesso al canale (tabella sotto).
- **Tutti i partecipanti:** Firmware, client, l'app MeshCom e l'infrastruttura server centrale devono conoscere il tipo di Frame. Un'estensione che solo due nodi comprendono è una rottura del protocollo.
- **Nessuna cifratura:** I contenuti cifrati non sono consentiti nel servizio di radioamatore in Italia, Germania e Austria. MeshCom non li ammette.

| Priorità    | Frame                                                          |
| ----------- | -------------------------------------------------------------- |
| 1 (massima) | ACK e messaggi personali                                       |
| 2           | Messaggi di gruppo, broadcast, posizione propria e HEY proprio |
| 3           | messaggi inoltrati                                             |
| 4           | posizioni inoltrate                                            |
| 5 (minima)  | HEY inoltrati                                                  |

Fonte: `src/configuration_global.h:492-496`, `src/txring_functions.cpp:127`, tempo di attesa per classe `src/csma_timing.h:31-35`.

**Requisiti per il formato:**

- **Binario:** I dati dei file viaggiano come byte grezzi. Compressione sì, Base64 no, perché Base64 allunga ogni blocco di un terzo.
- **Budget del tempo di trasmissione:** Una trasmissione riceve una quota fissa del canale e non deve sovraccaricare la QRG.
- **Priorità propria:** I blocchi di file e le loro conferme stanno sotto il traffico umano, non nella classe 1.
- **Latenza:** Non attendere un ACK end-to-end per ogni blocco su più Hop. Inviare più blocchi e confermarli in modo cumulativo.
- **Senza errori:** Checksum per blocco e per file. Vengono ripetuti solo i blocchi mancanti.
- **Routing:** Relay e Gateway riconoscono un Frame di trasferimento e lo trattano come trasferimento, non come una sequenza di singoli testi.
- **Server:** Il server comprende i trasferimenti binari e aiuta con bufferizzazione e ripetizione. Nei test di IK5XMK diversi blocchi sono arrivati solo tramite il server.
- **Autenticazione:** Nelle comunicazioni di emergenza il destinatario deve poter verificare il mittente. Questo lo garantisce una firma digitale, il contenuto resta leggibile. Il suo valore di verifica è di 64 byte grezzi, come testo 88 caratteri Base64 o 128 hex. Solo un formato binario lo trasporta in modo sensato.

| Opzione                                                 | Valutazione | Motivo                                                                                                                                   |
| ------------------------------------------------------- | ----------- | ---------------------------------------------------------------------------------------------------------------------------------------- |
| A Tipo di Frame MC5 binario proprio per i trasferimenti | scelta      | Byte grezzi, priorità propria, Relay, Gateway e server possono riconoscerlo e gestirlo                                                   |
| B File come messaggi di testo APRS tramite KISS         | scartata    | Circa metà di ogni Frame è overhead di protocollo, ogni blocco finisce in priorità 1 e attende un proprio ACK. Misurati circa 0,5 byte/s |
| C KISS Direct RF: Hop 0 e flag server impostato         | scartata    | Esce dal protocollo MeshCom, dà al flag server un secondo significato, occupa comunque la QRG e fallisce senza una tratta radio diretta  |

**Clip vocali:**

- **Obiettivo:** Clip vocali da 1,2 a 8 kbit/s, non 48 kbit/s. Opus a 48 kbit/s è qualità musicale, circa quindici volte ciò di cui ha bisogno la voce, e non entra nemmeno nell'impostazione LoRa più veloce a 250 kHz.
- **Riferimento NFM:** Un canale NFM da 25 kHz trasmette la voce da circa 300 a 3.000 Hz. In digitale M17 con Codec2 raggiunge questa qualità a 3,2 kbit/s, DMR e D-STAR con AMBE a circa 2,4 kbit/s senza protezione dagli errori. Opus a 6-8 kbit/s suona nettamente meglio di NFM.
- **Clip invece di live:** Una clip vocale è un file. Viene registrata, trasmessa e riprodotta dopo la ricezione. La voce in tempo reale non è un obiettivo.
- **Codifica nell'app:** L'app codifica e decodifica, il nodo trasporta solo byte. La CPU del nodo non ha importanza, un codec si può sostituire senza modificare il firmware.
- **Identificativo del codec:** I metadati di un trasferimento portano un identificativo del codec. Così Codec2 e Opus convivono.
- **Codec2 su EU8:** Da 1.200 a 3.200 bit/s, progettato per il radioamatore, comprensibile, ma un po' robotico. Per le comunicazioni di emergenza e il canale lento.
- **Opus su una corsia veloce:** Da 6 a 8 kbit/s, aperto, libero da licenze, presente in ogni telefono. Minimo 6 kbit/s, quindi solo con SF7 o SF8, per esempio tramite il modem a doppia velocità (4.8).
- **Scartati:** AMBE è proprietario e soggetto a licenza. I codec neurali come Lyra o le modalità FreeDV più recenti suonano meglio a 1,6-3 kbit/s, ma sono più pesanti e non ancora consolidati. Da valutare in seguito.

| Spreading factor a 250 kHz, CR 4/5 | Lordo       |
| ---------------------------------- | ----------- |
| SF7                                | 10,9 kbit/s |
| SF8                                | 6,3 kbit/s  |
| SF9                                | 3,5 kbit/s  |
| SF10                               | 2,0 kbit/s  |
| SF11, EU8 oggi con CR 4/6          | 0,9 kbit/s  |

| Clip di 60 s       | Dimensione | Tempo di trasmissione per Hop su EU8 | Tempo di trasmissione per Hop con SF7 |
| ------------------ | ---------- | ------------------------------------ | ------------------------------------- |
| Codec2 1.200 bit/s | 9 KB       | circa 80 s                           | circa 7 s                             |
| Codec2 3.200 bit/s | 24 KB      | circa 3,6 min                        | circa 18 s                            |
| Opus 6 kbit/s      | 45 KB      | circa 6,7 min                        | circa 33 s                            |
| Opus 48 kbit/s     | 360 KB     | circa 54 min                         | circa 4,4 min                         |

Calcolo proprio con `Bitrate = SF mal BW / 2^SF mal 4/(4+CR)`, senza overhead di protocollo, preambolo e Relay. KB significa 1.000 byte. Ogni Relay costa di nuovo lo stesso tempo di trasmissione.

**Immagini di pari dimensione:** Le stesse dimensioni di file come foto in formato 4:3. Il tempo di trasmissione è lo stesso della clip nella stessa riga.

| Dimensione come la clip | JPEG qualità 80                  | PNG 24 bit | PNG 256 colori               |
| ----------------------- | -------------------------------- | ---------- | ---------------------------- |
| 9 KB, Codec2 1.200      | 224 x 168                        | 80 x 60    | 120 x 90                     |
| 24 KB, Codec2 3.200     | 416 x 312                        | 132 x 99   | 200 x 150                    |
| 45 KB, Opus 6k          | 620 x 465                        | 186 x 140  | 296 x 222                    |
| 360 KB, Opus 48k        | circa 1.900 x 1.400, estrapolato | 552 x 414  | circa 950 x 710, estrapolato |

- **Misura:** 01.12.2026 con otto foto di test Kodak (kodim01, 03, 05, 07, 13, 15, 19, 23 da r0k.us/graphics/kodak), ritaglio centrale 4:3, ridimensionate con Lanczos, Pillow. JPEG con qualità 80, tabelle di Huffman ottimizzate e sottocampionamento del colore 4:2:0, senza metadati. PNG ottimizzato, 256 colori tramite quantizzazione. È indicata la mediana. Le dimensioni centrano la dimensione obiettivo con una precisione dell'8 %, misurati da 8,7 a 9,7, da 22,2 a 24,5, da 44,0 a 46,2 e 361 KB.
- **Dispersione:** La dimensione dipende fortemente dal soggetto. A 320 x 240 JPEG qualità 80 è tra 9,4 e 28,0 KB, mediana 15,4 KB. Una foto ricca di dettagli richiede quindi, a pari dimensione, misure più piccole.
- **Estrapolato:** Le foto di test hanno 768 x 512 pixel. Le righe oltre 640 x 480 sono estrapolate con bit per pixel decrescenti, JPEG circa 1,0 e PNG a 256 colori circa 4,2, non misurati.
- **JPEG per le foto:** JPEG a qualità 80 richiede circa da 1,3 a 1,9 bit per pixel, PNG a 24 bit da 12 a 16. Una foto in PNG ha, a pari dimensione del file, solo da un nono a un dodicesimo dei pixel.
- **PNG per la grafica:** Mappe, schizzi e screenshot con superfici uniformi vengono compressi da PNG molto meglio di una foto. Per questi le colonne PNG non valgono, le dimensioni risultano nettamente maggiori.

**Misura IK5XMK, strumento `mc_kiss_transmission.py`, non pubblicato. Log di ricezione del 30.09.2026 e output della console, inviati il 28.11.2026:**

- **Procedura:** File compresso con zlib, diviso in blocchi da 60 byte, Base64, un DM numerato per blocco tramite KISS/TCP. Prima dell'invio READY? e OKREADY, poi START, DATA, END. Per ogni blocco fino a 45 s di attesa dell'ACK, fino a 5 tentativi.
- **Risultato:** 432 byte, compressi 37 byte in un blocco, 115 s. 447 byte, compressi 272 byte in cinque blocchi, circa 9 minuti. Sono circa 0,5 byte/s di carico utile. Un file di 10 KB ha occupato il canale per ore.
- **Ripetizioni:** Diversi record sono stati trasmessi due o tre volte, perché gli ACK arrivavano in ritardo su più Hop. Ogni ripetizione inonda di nuovo la rete.
- **Percorso:** Nel log di ricezione il mittente non compare mai come ascoltato direttamente, solo tramite Relay e il server. Con Hop 0 la trasmissione sarebbe probabilmente fallita. Questo è letto dalla colonna "via", ipotesi.
- **Overhead di protocollo:** Un blocco porta 60 byte di dati in circa 140 byte di Frame, circa 1,4 s di tempo di trasmissione su EU8 per invio. Calcolo proprio, non misurato.

<details>
<summary>Proposta KISS Direct RF dall'issue #1344 e motivi del rifiuto</summary>

- **Proposta:** Nuovo interruttore KISS "Direct RF", predefinito ON. Ogni messaggio di un client KISS e il relativo ACK escono con `max_hop = 0` e flag server impostato, byte di header 5 = 0x80. I Relay non ripetono, i Gateway non caricano.
- **Flag server:** Oggi significa "un Gateway lo ha già caricato". Gli altri Gateway allora non inviano un ACK di Gateway (`src/lora_functions.cpp:2275`) e non caricano (`:2430`). La proposta lo trasforma in "non caricare mai".
- **Distinguibilità:** Anche un messaggio inoltrato normalmente arriva all'ultimo Hop con Hop 0 e flag server. Il destinatario non può distinguere Direct RF dal traffico normale.
- **Predefinito ON:** Per tutti gli utenti KISS esistenti, i messaggi verso stazioni fuori dalla portata diretta non arriverebbero più, senza alcuna segnalazione al client.
- **Occupazione:** Ogni nodo in portata riceve i Frame e rimanda la propria trasmissione. Un nodo che sente solo una delle due stazioni trasmette sopra. Per le altre stazioni questo è un disturbo.
- **Altri punti della risposta:** Lo strumento offre la cifratura, che in aria non è consentita. Una porta KISS raggiungibile da Internet richiede KISS Auth, altrimenti chiunque può trasmettere con il nominativo del gestore.

</details>

**Chiusura della richiesta (IK5XMK, 03.12.2026):** David non porta avanti KISS Direct RF nella forma originale e sostiene la direzione di MC5. Fonte: il suo scritto "Final considerations on data transfer via KISS", 03.12.2026.

- **Consenso:** trasferimento binario senza Base64, compressione, ACK cumulativo con ritrasmissione mirata dei blocchi mancanti, priorità propria per i trasferimenti, budget di tempo di trasmissione, firma del mittente, supporto da parte di Relay, Gateway e server. Rimuove la cifratura dal suo strumento.
- **MC5 risolve la sua richiesta di fondo:** Non ogni Relay deve ripetere ogni blocco, anche lontano dalle due stazioni. Questo lo fa l'inoltro mirato (4.9): trasmettono solo i Relay sul percorso.
- **Durata non è occupazione:** Un trasferimento di diversi minuti non occupa il canale in modo continuo. Blocchi inviati distanziati lasciano finestre per gli altri. Un trasferimento rispetta le normali regole di accesso al canale: rilevamento del canale prima di trasmettere, attesa, priorità. L'obiettivo non è mai stato un canale esclusivo.
- **Regolare il traffico KISS, indipendentemente da MC5:** La sua osservazione è corretta. Oggi un nodo accetta fino a 8 iniezioni al secondo tramite KISS (`src/kiss_functions.cpp:53`). Ognuna segue la stessa via di un messaggio dell'utente (`:349`), con la stessa priorità e il budget di Hop completo. Frena solo il riflusso generale del pool di trasmissione. Ogni applicazione KISS può così inondare la rete.
  - Proposta IK5XMK: priorità propria e più bassa per i frame KISS, intervallo minimo tra le trasmissioni, budget di tempo di trasmissione per finestra temporale, limite alle ritrasmissioni, pausa finché attendono messaggi degli utenti. Lo regola il firmware, non l'applicazione.
  - Funziona su MC4 senza modifiche al formato. Nel backlog come KISS-RATE-01.
- **Frequenza dedicata per KISS: non portata avanti.** Un nodo con un solo modulo radio sarebbe sordo per la rete in questa modalità. Una frequenza tra 433,175 e 433,775 MHz richiede una verifica rispetto al band plan. L'idea appartiene al secondo profilo radio e al backbone (4.8), non a un interruttore KISS.

### 4.8 Throughput: modem a doppia velocità e backbone

**Stato:** Riflessioni di DK5EN del 01.12.2026, fase iniziale. Nulla di questo è specificato o deciso. MC5 deve lasciare aperta questa strada.

**Situazione di partenza:**

- **Lordo circa 900 bit/s:** EU8 con SF11, BW 250 kHz e CR 4/6 trasmette 11 per 4/6 bit per simbolo di 8,192 ms, cioè 895 bit/s. Calcolo proprio.
- **Overhead di protocollo:** Di questi, molto va perso in overhead di protocollo. Oggi il 53 % dei byte ricevuti non è contenuto utile, preambolo e header costano 166 ms per Frame (dati chiave, 00 §1, 05 §1).
- **Flooding:** Broadcast e ripetizione da parte dei Relay si aggiungono a questo. Ogni Relay ritrasmette lo stesso Frame.
- **Fabbisogno:** Il trasferimento di file e le clip vocali di 4.7 richiedono un throughput nettamente superiore a quello che EU8 fornisce.

**Modem a doppia velocità (OE1KFR):**

- **Cosa:** Rainer OE1KFR sta sperimentando un modem che usa due velocità. Secondo DK5EN con grande successo.
- **Presupposto sync word:** Prima è stato necessario uniformare la sync word LoRa, vedi sotto.
- **Prossimi passi OE1KFR:** Vuole esaminare Multi-SF e Fast CAD del LR2012.
  - **Multi-SF:** Dal nome, la ricezione di più spreading factor, cioè di più velocità, su un unico canale. Secondo OE1KFR con alcune limitazioni, quali non è ancora descritto.
  - **Fast CAD:** Rilevamento del canale più rapido prima della trasmissione. OE1KFR dubita che un riconoscimento più rapido dell'occupazione del canale aiuti molto.
- **Relazione con MC5:** Resta aperto se la seconda velocità richieda propri tipi di Frame e come la vedano i nodi MC4. Questo riguarda l'identificativo del primo byte (4.1) e il rollout.

**Sync word uniformata (OE1KFR, upstream dal 23.11.2026):**

- **Problema:** Le schede nRF52 RAK4631, Heltec T114 e T-Echo scrivevano la sync word come `0x242B` grezza nei registri, tutte le schede ESP32 trasmettono `0x24B4`. SX126x e SX127x lo tollerano, il nuovo Semtech LR2012 scarta ogni Frame nRF52 con un errore CRC dell'header.
- **Misura:** OE1KFR ha registrato ogni scheda con un RTL-SDR, DK5EN ha misurato entrambi i simboli di sync. Approfondimento: [Misura della sync word](../syncword-onair-20261121.md).
- **Serie di test OE1KFR:** Log con un E22 come OE1KFR-1, con mesh attivata e disattivata a intervalli, e un LR2012 come OE1KFR-8. Inoltre due RAK come OE1KFR-3 e OE1KFR-12, quest'ultimo come Gateway, entrambi con `0x24B4`. Risultato secondo OE1KFR: pulito, serie di test conclusa. Un log più lungo sarebbe possibile.
- **Raccomandazione OE1KFR:** una funzione helper che converta la sync word globale, così che ci sia un solo punto in cui viene impostata. Eliminare il define a 2 byte inutilizzato in `configuration_global.h`, era con i byte invertiti e sbagliato.
- **Implementazione:** Commit `154014dc` di Rainer Fritz OE1KFR, direttamente su upstream `dev` il 23.11.2026, non come PR separata. Contiene tutte e tre le raccomandazioni:
  - **Helper:** `loraSyncWordSx126x()` converte `0xXY` nella forma di registro `0xX4Y4`, per 0x2B quindi `0x24B4` (`src/lora_syncword.h`).
  - **Un solo punto:** `SYNC_WORD_SX127x` con 0x2B vale per tutte le schede, `SYNC_WORD_LORA_APRS` con 0x12 per la modalità APRS (`src/configuration_global.h:656-657`).
  - **Define eliminato:** `SYNC_WORD_SX127x_2BYTE` con `0x2b24` è stato rimosso. Una PR solo per questo, #1283 di tkuschel, è stata chiusa il 21.11.2026.
- **Distribuzione:** Nel fork dalla sincronizzazione con upstream del 24.11.2026. Ufficialmente solo con la prossima release, solo allora i nodi RAK sul campo saranno compatibili con i nuovi chip.
- **Aperto:** Se il campo mostri poi meno errori CRC e meno Frame non decodificati non è misurato. Confronto prima/dopo nella registrazione dopo la release.

**Backbone (idea):**

- **Cosa:** Build di ripetitori dedicati che formano tra loro una rete backbone. Il canale utente resta alleggerito, perché il traffico a lunga distanza passa per il backbone.
- **Domande aperte:**
  - Un nodo backbone ha bisogno di più modem LoRa?
  - Gira su hardware proprio, per esempio un Raspberry Pi con modulo LoRa?
  - Il backbone usa una frequenza propria per i collegamenti?
- **Relazione con MC5:** Un backbone richiede Frame che i Relay inoltrano in modo mirato invece di inondare la rete. Il formato binario e i numeri di tipo devono lasciare spazio per questo (4.6).

### 4.9 Inoltro mirato per i messaggi personali (Source Routing)

**Decisione (raccomandazione DK5EN, aperta come decisione 12):** MC5 riceve nell'intestazione un bit "mirato". Un frame mirato porta l'intero percorso come lista di hash dei Relay, e solo i Relay indicati lo inoltrano. La regola dei Relay arriva con MC5 in ogni firmware, il lato mittente viene attivato dopo la commutazione.

**Obiettivo (DK5EN, 03.12.2026):** Il Via ritorna, ma non come lista di nominativi, bensì come hash a 16 bit con Salt. Ogni hash apre solo la serratura di un singolo Relay. Questo dovrebbe porre fine al flooding di quasi tutti i messaggi personali. In flooding vanno ormai solo il primo messaggio a un partner sconosciuto e ogni caso di errore. Ciò che non arriva, il server lo conserva nella casella postale. La quota di flooding risparmiati non è calcolata (sezione 8).

**Limite di Hop per i messaggi mirati (DK5EN, 03.12.2026):** Un messaggio personale mirato può percorrere fino a 16 Hop, perché trasmettono solo i Relay indicati.

- **Formato:** Il numero di Relay ha 4 bit, da 0 a 15 Relay, cioè 16 Hop. Gli Hop rimanenti richiedono quindi anche 4 bit invece di 3 per i frame mirati. Costo: 1 bit per frame. Con 15 Relay il percorso è lungo 30 byte.
- **Irreversibile:** L'ampiezza fa parte del formato, come il bit "mirato" (decisione 12).
- **La ricerca del percorso resta breve:** Un percorso nasce da un flooding, e questo resta al budget di Hop di oggi, testo 4, al massimo 7 (`src/configuration_global.h:409-411`). Percorsi più lunghi nascono solo se il mittente fa flooding di proposito con un budget più alto. Le lunghe distanze passano in pratica tramite Gateway e server (4.9, "Percorso tramite il server").

**Termini:**

- **Flooding:** Ogni Relay che sente un frame lo ritrasmette una volta, finché il budget di Hop è esaurito. Così funziona oggi MeshCom per ogni tipo di frame.
- **Source Routing:** Il mittente scrive il percorso nel frame. I Relay non hanno bisogno di una tabella propria.
- **Ricerca del percorso (Path Discovery):** il procedimento con cui il mittente apprende il percorso.
- **Intestazione di instradamento (Routing Header):** i campi nell'intestazione che portano il percorso e la posizione al suo interno.

**Premesse:**

- **Oggi poco traffico:** I messaggi personali e i relativi ACK di testo sono lo 0,80 % degli eventi ascoltati, 767 messaggi e 670 ACK in 84 giorni (Appendice F). Per loro soli l'impegno non vale la pena.
- **Dove conta:** Il trasferimento di file e le clip vocali vanno da stazione a stazione (4.7). In flooding ogni Relay a portata ripete ogni blocco.
- **Quanto costa il flooding:** I siti di registrazione sentono un messaggio personale in media da 3,0 trasmettitori diversi, la copia più profonda porta in media 3,4 Relay. È un limite inferiore, perché nessun sito sente tutte le copie (Appendice F).
- **Il percorso è già nel frame:** Un frame MC5 in flooding raccoglie per ogni Relay un hash a 16 bit (3.1). Una volta arrivato alla destinazione, quello è il percorso. La ricerca del percorso non ha quindi bisogno di un frame proprio.
- **Percorso di ritorno:** Per il 59,2 % delle tratte tra due Relay è documentata nella registrazione anche la direzione opposta. Dove entrambe sono documentate, anche il 93,5 % delle direzioni opposte si trova sopra la soglia di SF10. Le due direzioni differiscono in mediana di 4 dB, in un decimo dei casi di 11 dB o più (Appendice F).
- **L'eco non serve come conferma per Hop:** Un vicino determinato ha ripetuto in modo udibile le proprie posizioni solo nel 37-43 % dei casi, un vicino qualsiasi nell'80-86 %. Misura su DK5EN-98, dal 23 al 24.09.2026, 65 posizioni. Il guasto di un Relay viene quindi rilevato tramite i segni di vita, non tramite l'eco. Approfondimento: [Concetto di topologia](../meshcom5-topologie/meshcom5-topologie.html)
- **MC4 conosce un Via:** MC4 può indicare dei Relay nel campo di destinazione, allora inoltrano solo quelli indicati (`src/via_functions.cpp:20-50`). Il 25.09.2026 il 63 % della flotta non lo leggeva in modo sicuramente corretto, per questo il Via automatico è rinviato. MC5 mette la regola in ogni nodo fin dall'inizio.
- **Stato delle altre reti:** MeshCore inonda la rete con il primo messaggio e poi trasmette con un percorso fornito dal mittente. Meshtastic continua a usare il flooding e dalla versione 2.6 memorizza per i messaggi personali il prossimo Hop, un byte nell'intestazione. I broadcast usano il flooding in entrambe le reti (04 §4).
- **MeshCore nel dettaglio:** L'hash di un nodo è l'inizio della sua chiave pubblica. Nessuno lo assegna, nessuno ne verifica l'unicità, le collisioni avvengono. Dal firmware v1.14.0 il mittente di un flooding sceglie 1, 2 o 3 byte per Hop. I 2 bit più alti del byte di lunghezza portano la larghezza, i 6 bit inferiori il numero di Hop, al massimo 64 byte di percorso. I repeater più vecchi scartano i frame con 2 o 3 byte. Anche la destinazione di un messaggio è solo un hash: il ricevitore prova tutte le chiavi corrispondenti, il checksum della cifratura scarta quelle sbagliate. Approfondimento: [Blog MeshCore 06.03.2026](https://blog.meshcore.io/2026/03/06/path-diagnostics-improvements), [Formato dei pacchetti](https://docs.meshcore.io/packet_format/)
- **Larghezza contro dimensione della rete:** Con circa 2.000 nodi, in teoria circa 7.800 coppie condividono un hash di 1 byte, circa 30 un hash di 2 byte e circa 0,12 un hash di 3 byte. Con meno di 10 vicini la probabilità di collisione è di circa il 16 % con 1 byte, di circa lo 0,07 % con 2 byte. Calcolo del compleanno, stima propria.

**Intestazione di instradamento (Routing Header):**

| Campo                                | In flooding                                    | Mirato                                                             |
| ------------------------------------ | ---------------------------------------------- | ------------------------------------------------------------------ |
| Bit "mirato"                         | 0                                              | 1                                                                  |
| Numero di Relay, 4 bit               | Numero dei Relay finora, cresce                | Lunghezza dell'intero percorso, resta uguale                       |
| Percorso dei Relay, 16 bit per Relay | cresce di un hash per ogni Relay               | l'intero percorso, scritto dal mittente                            |
| Hop rimanenti, 3 bit, mirato 4       | scende per ogni Relay, a 0 il flooding termina | Numero dei Relay ancora mancanti, indica la posizione nel percorso |
| Destinazione                         | nel corpo, nominativo in base 37               | come in flooding                                                   |

- **Costi:** 1 bit per frame. Il percorso è portato dai campi che esistono già per il percorso. Un frame mirato è lungo quanto l'ultima copia in flooding, 2 byte per Relay.
- **Regola dei Relay:** Un Relay inoltra un frame mirato esattamente quando il suo hash si trova nella posizione numero di Relay meno Hop rimanenti. Riduce gli Hop rimanenti di 1 e lascia invariato il percorso.
- **Tutti gli altri nodi:** Non inoltrano il frame, ma dopo la ricezione rispettano il proprio tempo di attesa come per ogni frame.
- **Loop:** La regola "proprio hash nel percorso significa loop" vale solo per i frame in flooding. I frame mirati sono protetti dalla posizione nel percorso e dal rilevamento dei duplicati.
- **Lunghezza:** al massimo 15 Relay, 16 Hop. Gli Hop rimanenti hanno 4 bit per i frame mirati, vedi "Limite di Hop" sopra. I frame in flooding restano a 3 bit e al limite del firmware 7 (3.1).
- **Nessuno stato nel Relay:** La tabella dei percorsi si trova solo presso il mittente. Il riavvio di un Relay non costa alcun percorso.

**Ricerca del percorso (Path Discovery):**

1. **Primo messaggio:** A invia il messaggio personale a B in flooding, come oggi. Ogni Relay aggiunge il proprio hash.
2. **ACK:** B inverte il percorso ricevuto e rimanda l'ACK di testo in modo mirato.
3. **Apprendimento:** A legge il percorso dall'intestazione dell'ACK e lo memorizza per B. B memorizza lo stesso percorso per A.
4. **Messaggi successivi:** A trasmette in modo mirato. Trasmettono solo i Relay sul percorso.

- **Nessun frame di ricerca:** La ricerca del percorso usa il messaggio e il suo ACK. Il 99,6 % dei messaggi personali richiede un ACK (registrazione, `tools/lora_corpus/out/corpus_summary.json`). Senza ACK A non apprende alcun percorso e continua con il flooding.
- **Più copie presso B:** B prende il percorso della prima copia. È il percorso più veloce, non per forza il migliore. Una scelta in base a lunghezza o segnale è aperta (sezione 8).
- **Tabella dei percorsi:** per ogni partner il nominativo, fino a 7 hash e l'età, circa 24 byte. Dimensione e durata di validità sono aperte (sezione 8).
- **Stazioni mobili:** Per un partner con flag Track non viene memorizzato alcun percorso. Viene sempre raggiunto in flooding.
- **Percorso di andata:** A memorizza il percorso che il messaggio ha seguito da A a B. B lo scrive invertito nell'intestazione dell'ACK, A lo inverte di nuovo. Un percorso che l'ACK raccoglie sulla via del ritorno non viene adottato da A.
  - Motivo: le tratte sono spesso unidirezionali. Le due direzioni differiscono in mediana di 4 dB, in un decimo dei casi di 11 dB o più (Appendice F). Per A solo la direzione di andata è documentata dal messaggio arrivato.
  - B conosce per A solo l'inverso. Presso B questo percorso è considerato non confermato finché il primo messaggio mirato da B ad A non ha ricevuto un ACK. Se fallisce, B usa il flooding come nei casi di errore più sotto.

**Hash e unicità nell'area vicina:**

L'hash non deve essere unico nell'intera rete, solo tra i nodi che sentono lo stesso trasmettitore. Un Relay verifica solo se il proprio hash si trova nella posizione successiva del percorso. Due hash uguali in zone diverse non si disturbano mai, perché non sentono mai lo stesso frame.

- **Senza contromisura:** Con 16 bit e circa 2.000 nodi, in teoria circa 30 coppie condividono il proprio hash (calcolo del compleanno, n² / 2 / 65.536, ipotesi di hash distribuiti uniformemente). Nella registrazione il 2,0 % dei 1.437 nominativi condivide il proprio hash (7.1).
- **Salt:** L'hash viene formato da nominativo, SSID e un piccolo valore di Salt, per esempio 4 bit. L'HEY porta il valore di Salt, il mittente vi compare comunque in testo in chiaro (4.3). Ogni vicino calcola da questo l'hash e lo memorizza nella propria tabella dei vicini. Costi: 4 bit per HEY, stima propria.
- **Funzione di hash:** FNV-1a a 32 bit, ripiegata su 16 bit. La stessa famiglia è stata usata dal prototipo per i numeri sulle collisioni in 7.1 (05a §5.3). Il suo input non aveva un byte di Salt. Il tasso di collisione di una funzione con buona dispersione non dipende da questo, i numeri restano validi.
  - Input: 1 byte di valore di Salt da 0 a 15, poi il nominativo in ASCII senza trattino, poi il byte SSID come in aria con il bit 7 impostato (4.3). Grafie come `-01` e `-1` non producono così un secondo hash.
  - Calcolo: valore iniziale `0x811C9DC5`, per ogni byte prima XOR, poi moltiplicazione per `0x01000193` modulo 2³². Risultato `(h >> 16) XOR (h & 0xFFFF)`.
  - Valore di Salt predefinito 0. Un nodo lo cambia solo dopo una collisione segnalata.
  - Impegno: per ogni byte uno XOR e una moltiplicazione a 32 bit, circa 10 byte per nominativo. Il calcolo avviene solo quando arriva l'HEY di un vicino.
  - Vettori di test: Salt 0, DK5EN-98 dà `0x9B5C`; Salt 1, DK5EN-98 dà `0x9930`; Salt 0, DK5EN-1 dà `0x85F5`; Salt 0, DK5EN-14 dà `0x9B48`. Calcolati il 03.12.2026, non ancora verificati contro un'implementazione in C.
- **XOR e CRC-16 scartati:** Entrambi sono lineari, un Salt non separa così due nominativi in collisione.
  - XOR è indipendente dall'ordine: OE1ABC-1 e OE1CBA-1 danno entrambi `0x7611` con ripiegamento su 16 bit. Nominativi simili di una stessa zona finiscono vicini tra loro.
  - CRC-16 non separa mai due input della stessa lunghezza con lo stesso prefisso. La coppia di nominativi DL1ACQ-1 e DL1PAA-1 collide con CRC-16/CCITT con tutti i 16 valori di Salt, con FNV-1a con nessuno. Entrambi i nominativi sono segnaposto ricavati da una ricerca, calcolo proprio del 03.12.2026.
- **Rilevamento nel raggio di 2 Hop:** Una collisione nuoce non appena due nodi con lo stesso hash hanno un vicino comune, anche se non si sentono a vicenda. Il proprio HEY mostra solo i vicini diretti. Per questo è il vicino comune a rilevare la collisione: sente entrambi gli HEY con mittente in chiaro e hash uguale. La segnala nel suo prossimo rapporto di vicinato, la matrice dei vicini copre già questo raggio (`src/nbr_matrix.h`).
- **Chi cambia:** Il nominativo con il valore più piccolo mantiene il proprio hash, l'altro nodo sceglie il valore di Salt successivo. Così non cambiano mai entrambi contemporaneamente. Un cambio è consentito al massimo una volta per intervallo HEY, affinché l'hash non oscilli.
- **Conseguenza di un cambio:** I percorsi di altri nodi con il vecchio hash si interrompono. Il messaggio successivo non riceve ACK e va in flooding, la ricerca del percorso riparte. È il caso di errore "percorso obsoleto" più sotto, non un nuovo meccanismo.
- **Errore residuo:** Fino al rilevamento entrambi i nodi con lo stesso hash inoltrano. Costa una trasmissione, il rilevamento dei duplicati all'Hop successivo scarta la seconda copia.

**Percorso tramite il server:**

**Per l'inoltro mirato il server non ha bisogno di una nuova funzione, solo di una scelta più stabile del Gateway.** Già oggi invia un messaggio personale a esattamente un Gateway, scelto in base al nominativo della destinazione. Non vede mai gli hash, perché il Gateway converte MC5 negli stessi dati UDP di MC4 (3.3).

Se il messaggio raggiunge B tramite il Gateway G1, il server e il Gateway G2, il percorso è composto da due tratti radio e dal server in mezzo. Ogni nodo conserva solo il proprio tratto, il tratto del server non si trova in nessuna tabella dei percorsi.

- **Nessun marcatore nel percorso necessario:** Un percorso mirato da A termina in G1. G1 è l'ultima voce, quindi non inoltra il frame via radio e lo carica come Gateway. Un frame immesso dal server porta già oggi il flag server, MC5 lo mantiene nell'intestazione (3.1).
- **A apprende il proprio tratto dall'ACK del Gateway:** G1 conosce il percorso da A a G1 dal frame ricevuto. Il suo ACK lo riporta invertito, 2 byte per Relay in aggiunta ai 5 byte di 4.5. L'ACK end-to-end di B arriva attraverso un altro tratto radio e non serve a questo scopo.
- **B apprende il proprio tratto dal frame immesso:** Il percorso inizia in G2, il flag server è impostato. B memorizza l'inverso fino a G2 come non confermato, come ogni percorso di ritorno.
- **Il server indirizza in base al nominativo, già oggi:** Memorizza per ogni stazione il Gateway che ha caricato per ultimo un frame di quella stazione, e invia un messaggio personale solo lì. Un hash non viene mai risolto nel server. Letto nel codice del server, 03.12.2026.
- **Cosa va cambiato nel server:** Lì le copie degli HEY aggirano il rilevamento dei duplicati, ogni copia sovrascrive il Gateway della stazione. Vince il Gateway che ha caricato per ultimo, anche uno che sente la stazione solo tramite 4 Relay. Per i percorsi mirati deve valere il Gateway con il minor numero di Hop in una finestra temporale, non l'ultimo.
- **Destinazione sconosciuta:** Se il server non conosce la destinazione, non invia il messaggio personale ad alcun Gateway. Oggi il flooding di A copre comunque i dintorni. Mirato fino a G1, resta senza ACK, A ripete in flooding. Questo basta, non serve una modifica al server.
- **Gateway memorizzato non connesso:** In questo caso oggi il server non invia il messaggio personale ad alcun Gateway, anche se un altro Gateway sente la destinazione. Proposta al gestore del server: in questo caso inviare a tutti i Gateway connessi. I messaggi personali sono lo 0,80 % degli eventi ascoltati, il ripiego è raro.
- **Destinazione silenziosa da tempo:** Un messaggio personale dalla rete dei server verso una stazione che non è stata sentita da 135 min oggi non viene inoltrato dal server. Letto nel codice del server, 03.12.2026.
- **Casella postale, proposta al gestore del server:** Invece di scartarlo, il server conserva il messaggio fino a 7 giorni e lo recapita non appena la destinazione viene sentita di nuovo. Per questo usa il protocollo Store-and-Forward già presente nel firmware: il mittente riceve il messaggio `:sto` e vede "trattenuto", il successivo ACK della destinazione lo trasforma in "confermato" (`src/sto_notice.cpp`). Per MC5 la casella postale non richiede nulla di aggiuntivo, la copia MC5 la forma il Gateway.
  - **Marca temporale (decisione DK5EN, 03.12.2026):** Alla consegna il server antepone al testo l'ora di ricezione originale, ad esempio `[03.12. 14:22] `, circa 14 byte. Solo se il frame resta sotto il limite, altrimenti il testo parte invariato. Il tag `{NNN` resta alla fine, così l'ACK corrisponde.
  - **In un solo punto:** Oggi un messaggio personale va a tutti i server, ognuno verifica per conto proprio i 135 min. Una casella postale per server creerebbe quindi una copia su ogni server, e ognuno invierebbe al mittente un `:sto`. La casella postale va collocata nel nodo centrale della rete dei server, che vede gli HEY e i POS di tutti i server e passa il messaggio in modo mirato al server che sente di nuovo la destinazione.
- **Le stazioni dietro un Relay sono raggiungibili:** Il server memorizza il Gateway in base all'origine di un frame, non in base all'ultimo Relay. Una stazione senza Gateway a portata radio è nota non appena il suo HEY raggiunge un Gateway tramite fino a 4 Relay.
- **Ultimo miglio:** G2 diffonde il messaggio in flooding nella propria area come oggi, oppure lo invia in modo mirato se conosce un percorso verso B.

**Firmware vecchio:**

- **Nessun buco nel percorso:** I nodi MC4 non ricevono il profilo radio MC5 e quindi non inoltrano mai frame MC5 (4.1). Ogni copia MC5 in flooding passa solo per Relay MC5, e ognuno di essi aggiunge il proprio hash. Un percorso con un Relay sconosciuto quindi non si forma.
- **Versione sconosciuta:** Un nodo scarta senza inoltrarlo un frame con versione sconosciuta o tipo sconosciuto (4.6). Un nodo successivo non legge quindi mai per errore un percorso come destinazione. Con il Via MC4 è successo proprio questo: il firmware precedente al 09.06.2026 leggeva il primo nominativo Via come destinazione (concetto di topologia).
- **Resta aperto:** Un Relay MC5 che durante la transizione ha sentito solo la copia MC4 deve ricostruire la copia MC5 insieme al proprio hash (sezione 8).

**Scartato in questo studio (03.12.2026):**

- **Hash assegnati centralmente dal server:** Il server conosce tutti i nodi, ma i percorsi dipenderebbero allora da Internet. Un nodo senza connessione al server non riceverebbe alcun hash. Il Salt risolve la collisione nell'area vicina senza un'entità centrale.
- **Valore di hash riservato come marcatore del server nel percorso:** non necessario. Il percorso termina nel Gateway, il flag server esiste già.
- **Apprendere il percorso dal percorso di ritorno dell'ACK:** documenta la direzione sbagliata, vedi "Percorso di andata" sopra.
- **Percorso dalla tabella dei percorsi HEY come lista Via MC4 (proposta DH8ND, [discussione #1146](https://github.com/icssw-org/MeshCom-Firmware/discussions/1146), 16.09.2026):** il mittente costruisce dal percorso HEY appreso una lista Via di nominativi; senza ACK un tentativo mirato ripetuto, poi flooding. Tre motivi contrari:
  - Il percorso HEY mostra come la destinazione è arrivata al mittente, cioè la direzione opposta (4.10, "Gli HEY inoltrati documentano la direzione sbagliata").
  - Il Via MC4 vale per un solo Hop: ogni Relay riporta il percorso di destinazione alla sola destinazione, dal primo Relay in poi il messaggio torna in flooding. Inoltre i Relay nominati trasmettono in ordine qualsiasi, non secondo la loro posizione nella lista.
  - Il firmware precedente al 09.06.2026 legge il primo nominativo Via come destinazione, un vecchio Relay non nominato scarta il Frame (concetto di topologia).
  - Ripreso: il ritorno al flooding dopo un tentativo mirato fallito e il nuovo ID della ripetizione, che esiste dalla PR #1168. Il suo tentativo mirato ripetuto prima del flooding è la variante aperta in "Casi di errore e ripetizione".
- **Risolvere la collisione tramite decifratura come MeshCore:** MeshCom non ha cifratura per nodo, non c'è un checksum che scarti una corrispondenza errata. Per questo la destinazione si trova nel frame come nominativo completo.
- **Hash di 1 byte:** il 99,4 % dei nominativi collide (7.1).
- **Hash di 3 byte:** quasi unico in tutta la rete, ma costa 1 byte in più per Hop. L'unicità serve solo nell'area vicina, e 2 byte con Salt la garantiscono.
- **XOR o CRC-16 come funzione di hash:** vedi "XOR e CRC-16 scartati" sopra.

**Possibile in seguito, non parte di questa bozza:**

- **Rendere visibili le collisioni sul server:** Il server vede tutti i nodi e può segnalare coppie con lo stesso hash nel raggio di 2 Hop, come diagnosi. Non assegna nulla.
- **Il server risponde alla ricerca del percorso:** Con il quadro della rete della mappa il server potrebbe fornire percorsi misti, radio, server, radio. Più potente, ma lega il protocollo più strettamente al server.

**Byte:** 2 byte per Relay, quindi con 5 Relay 10 byte. È quanto costa oggi un singolo nominativo nel Via MC4, fino a 10 caratteri (concetto di topologia). La lista di hash sostituisce il Via: ogni Relay verifica solo se il proprio hash è il successivo, come oggi con il Via con un nominativo. MC5 non ha quindi bisogno di un secondo meccanismo di inoltro accanto al Via.

**Casi di errore e ripetizione:**

| Caso                                                           | Rilevamento                                                                             | Reazione                                                                                                                                                                 |
| -------------------------------------------------------------- | --------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Un Relay sul percorso è guasto                                 | Il Relay precedente non lo sente da molto tempo, segni di vita della tabella dei vicini | Il Relay precedente inonda la rete con il frame da qui: bit "mirato" spento, percorso accorciato agli Hop percorsi. B conferma sul nuovo percorso, A lo apprende         |
| Il frame va perso lungo il percorso, tutti i Relay sono attivi | Presso A non arriva alcun ACK dopo circa 40 s                                           | A scarta il percorso e ripete in flooding. La ricerca del percorso riparte                                                                                               |
| L'ACK va perso sul percorso di ritorno                         | come sopra, A ripete in flooding                                                        | B riconosce la ripetizione da mittente e numero, non la visualizza di nuovo e conferma di nuovo, questa volta in flooding                                                |
| Il percorso di ritorno non regge, la tratta è unidirezionale   | Il tentativo mirato dopo una nuova ricerca del percorso fallisce di nuovo               | A usa il flooding per questo partner finché il blocco non scade. È lo stato di oggi                                                                                      |
| La destinazione non è raggiungibile                            | Nessun ACK, nemmeno sulla ripetizione in flooding                                       | come oggi: fino a 3 ripetizioni, poi rinuncia                                                                                                                            |
| Il percorso è obsoleto                                         | Età oltre la durata di validità                                                         | Il messaggio successivo va in flooding e cerca di nuovo                                                                                                                  |
| Due nodi a portata portano lo stesso hash                      | Il vicino comune sente entrambi gli HEY con mittente in chiaro e hash uguale            | Segnala la collisione, il nominativo più grande sceglie un nuovo valore di Salt. Fino ad allora inoltrano entrambi, il rilevamento dei duplicati scarta la seconda copia |
| Un nodo ha cambiato il proprio valore di Salt                  | Nessun ACK sul percorso memorizzato                                                     | come "percorso obsoleto": il messaggio successivo va in flooding e cerca di nuovo                                                                                        |
| La destinazione si trova dietro un Gateway                     | Il percorso termina in un Gateway, i frame immessi portano il flag server               | A invia in modo mirato fino a G1, il server sceglie il Gateway in base al nominativo di B, G2 usa il flooding o invia in modo mirato                                     |
| Il server sceglie un Gateway lontano per B                     | Nessun ACK da B                                                                         | A ripete in flooding. Causa nel server: l'ultima copia HEY determina il Gateway, non la più corta                                                                        |

- **Principio:** Ogni errore riporta al flooding. Il caso peggiore è lo stato di oggi più un tempo di attesa di circa 40 s.
- **Ripetizione (Retry):** al massimo un tentativo mirato per messaggio. Già la prima ripetizione va in flooding, con il bit di ripetizione nell'ID come oggi (3.1). Il numero di ripetizioni resta 3 (`src/lora_functions.cpp:3380-3383`).
- **Variante, aperta:** Un secondo tentativo mirato prima del flooding. Risparmia un flooding se è andato perso solo un singolo frame, e costa circa 40 s in più se il percorso è davvero interrotto. Quale regola sia migliore dipende dal tasso di perdita per Hop, che non è misurato (sezione 8). La regola sopra resta finché la misura non è disponibile.
- **Durata di validità:** Ogni ACK sul percorso memorizzato ne rinnova l'età. Un percorso non usato da molto tempo scade.
- **Blocco dopo due fallimenti:** Se falliscono due tentativi mirati consecutivi verso lo stesso partner, A usa il flooding per lui per un tempo fisso e solo dopo cerca di nuovo un percorso. La durata è aperta (sezione 8).
- **Salvataggio da parte del Relay:** solo se il Relay successivo manca secondo i segni di vita, non in caso di eco mancante. Riferimento per la soglia è la finestra di 60 minuti della tabella dei vicini (`src/nbr_matrix.h:203`). Un Relay guastatosi solo pochi minuti prima non viene così rilevato. Allora interviene la ripetizione del mittente.
- **Conferma per Hop scartata:** Un ACK breve proprio per ogni Hop costerebbe con SF10 circa 124 ms per Hop, calcolo proprio per 5 byte secondo l'Appendice E. La conferma end-to-end esiste già.

**Durante la transizione:**

- **Nessun guadagno:** La copia MC4 di ogni messaggio continua a essere inoltrata in flooding, e nessun frame MC5 parte senza gemello MC4 (3.3). L'inoltro mirato durante la transizione non risparmia nulla e resta spento.
- **Preparazione:** I nodi MC5 portano già la regola dei Relay. I percorsi si possono leggere dalle copie MC5 senza usarli.
- **Perché stabilirlo ora:** Il bit appartiene al formato e la regola dei Relay a ogni firmware MC5. Se entrambi arrivano più tardi, ogni Relay ha bisogno di un ulteriore aggiornamento prima che il primo mittente possa trasmettere in modo mirato.

**Benefici:**

- **Tempo di trasmissione:** In flooding trasmettono tutti i Relay a portata fino al budget di Hop, in modo mirato solo quelli sul percorso. Quante trasmissioni si risparmino per messaggio non è calcolato, la registrazione sente solo una parte delle copie.
- **Latenza:** Sul percorso c'è esattamente un Relay per Hop. Non deve competere con altri Relay tramite un tempo di attesa casuale. Proposta per il periodo dopo la commutazione (4.8).

| Opzione                                                                   | Valutazione            | Motivo                                                                                                                                                                                          |
| ------------------------------------------------------------------------- | ---------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A Percorso nel frame, tabella presso il mittente                          | raccomandata           | Nessuno stato nel Relay, il percorso è leggibile in ogni registrazione, i campi del percorso esistono già. 1 bit                                                                                |
| B Prossimo Hop nel frame, tabella nel Relay                               | scartata               | Intestazione fissa, ma ogni Relay mantiene una tabella per destinazione che deve sopravvivere a riavvio e limite di memoria. Un errore non è visibile dall'esterno                              |
| C Calcolare il percorso dalla tabella dei vicini invece che dal messaggio | nell'area vicina, 4.10 | Nell'area vicina fino a 3 Hop la tabella integra la ricerca del percorso, con HN come prova nella direzione di trasmissione. Più lontano non arriva dopo la limitazione degli HEY (decisione 6) |
| D Frame di ricerca proprio con richiesta e risposta                       | scartata               | Due tipi di frame aggiuntivi. Il percorso si trova comunque nel percorso dopo il primo messaggio                                                                                                |
| E Continuare con il flooding                                              | ripiego, resta sempre  | Nessun impegno. Il trasferimento di file e le clip vocali inondano allora la rete con ogni blocco attraverso tutti i Relay                                                                      |

**Limiti:**

- **Bozza:** Nulla di tutto questo è implementato, simulato o provato sul banco di prova.
- **Larghezza dell'hash:** 16 bit sono considerati al limite per un instradamento preciso con centinaia di stazioni (04 §3.3). Questo vale per l'unicità sull'intera rete. Il percorso ne ha bisogno solo nel raggio di 2 Hop, e il Salt la garantisce lì. Una corrispondenza errata costa una trasmissione doppia, non una perdita. La decisione 1 stabilisce la larghezza anche per il percorso.
- **Percorso di ritorno:** Per il 40,8 % delle tratte tra Relay la direzione opposta non è documentata. Se manchi o semplicemente non sia stata ascoltata, la registrazione non lo dice.
- **Solo messaggi personali e trasferimenti:** I messaggi di gruppo, i broadcast, POS e HEY non hanno una singola destinazione e continuano a usare il flooding.
- **Falsificazione:** Un percorso falsificato in un ACK devia i messaggi. Questo rientra nella questione aperta della firma (sezione 8).

### 4.10 Tabella locale come fonte dei percorsi, HN in MC5

**Decisione (raccomandazione DK5EN, parte della decisione 12):** La tabella dei vicini esistente fornisce percorsi nell'area vicina prima che il primo messaggio vada in flooding. Il presupposto è il rapporto di vicinato HN come frame MC5, inviato da tutti i nodi, anche da Relay e Gateway.

**Termini:**

- **Tabella dei vicini:** la topologia della campagna MC5, collegamenti tra nominativi con SNR ed età, 64 righe su ESP32 classico, 128 su S3 e nRF52 (campagna sulla topologia, delibera 1).
- **Prova nella direzione di trasmissione:** Un nodo X conferma di sentirmi. Solo allora so che un mio frame arriva a X.

**Premesse:**

- **La tabella esiste già:** È implementata sul campo. Per i percorsi serve solo un'ulteriore vista su di essa, nessuna nuova memoria.
- **Gli HEY inoltrati documentano la direzione sbagliata:** Ogni Relay aggiunge a un HEY il proprio rapporto di segnale (`src/aprs_functions.cpp:1185`). Questo documenta le tratte verso chi ascolta. Un percorso per un messaggio ha bisogno della direzione opposta.
- **Solo HN documenta la direzione di trasmissione:** HN elenca chi un nodo sente direttamente, con SNR, al massimo 8 voci (4.5).
- **Proprio i Relay non inviano HN:** Oggi segnalano solo i nodi senza funzione di Relay e di Gateway (`src/loop_functions.cpp:6526`). Per i percorsi tramite Relay manca così ogni prova.
- **Le direzioni differiscono:** in mediana di 4 dB, in un decimo dei casi di 11 dB o più (Appendice F). L'ipotesi di simmetria da sola non regge quindi un percorso.
- **L'area vicina resta visibile:** Anche con la limitazione degli HEY a 2 Relay (decisione 6) un nodo conosce le stazioni fino a 3 Hop. Più lontano questa fonte di percorsi non arriva, per questo c'è la ricerca del percorso di 4.9.

**Scelta del percorso per un messaggio personale, in questo ordine:**

1. **Percorso da un ACK (4.9):** confermato da un messaggio arrivato, vale per primo.
2. **Vicino diretto con prova in entrambe le direzioni:** Io sento X, e l'HN di X mi nomina. Trasmetto in modo mirato con 0 Relay, nessun Relay ripete. Oggi anche un messaggio al vicino va in flooding attraverso tutti i Relay.
3. **Da 2 a 3 Hop dalla tabella:** solo se ogni tratta nella direzione di trasmissione è documentata da un HN, con margine di SNR sopra la soglia di SF10, e l'HN non è più vecchio di 45 min. I 45 min sono la validità odierna di un HN completo, 3 intervalli di trasmissione da 15 min (`src/nbr_matrix.h:206-211`).
4. **Destinazione sconosciuta, Gateway noto:** in modo mirato verso il Gateway più vicino dal beacon HG. Il server recapita in base al nominativo (4.9), il Gateway lontano usa la propria tabella.
5. **Altrimenti:** flooding come oggi, la ricerca del percorso di 4.9 procede in parallelo.

- **Errore:** Un percorso errato dalla tabella costa un tempo di attesa di circa 40 s, poi la ripetizione va in flooding (4.9). Le soglie del passo 3 decidono quindi se la tabella fa risparmiare o perdere tempo.
- **Hash:** La tabella contiene i nominativi e l'hash con Salt dall'HEY (4.9). Il percorso nel frame si ricava da questi senza ulteriori interrogazioni.

**HN come frame MC5:**

| Campo          | Larghezza         | Contenuto                                                                                          |
| -------------- | ----------------- | -------------------------------------------------------------------------------------------------- |
| Tipo di HEY    | 2 invece di 1 bit | H, HG, HN, un valore riservato. Costa 1 bit per HEY                                                |
| Numero di voci | 4 + 1 bit         | Da 0 a 8 voci, più un bit "troncato" come l'odierno `+`                                            |
| Per voce       | 25 bit            | Hash con Salt del nodo sentito 16 bit, SNR 8 bit, 1 bit "collisione": due mittenti con questo hash |
| Budget di Hop  | 0                 | non viene mai inoltrato, come oggi                                                                 |

- **Dimensione:** con intestazione circa 37 byte con 8 voci, 247 ms con SF10, CR 4/5. Un HN odierno con 8 voci si attesta a circa 140 byte e 1.444 ms su EU8. Stima propria con `tools/lora_corpus/toa.py`, intestazione di 86 bit da 3.1.
- **Regola di trasmissione:** tutti i nodi, anche Relay e Gateway, ogni 15 min con sfasamento casuale come oggi (`src/configuration_global.h:613-615`). L'intervallo HN resta più breve dell'intervallo HEY della decisione 7, altrimenti le prove diventano obsolete.
- **Segnalazione di collisione:** Se un nodo sente due mittenti con lo stesso hash, imposta nella voce il bit "collisione". Il nodo con il nominativo più grande sceglie un nuovo valore di Salt (4.9).
- **Carico:** Un HN per nodo ogni 15 min, senza Relay. Rispetto all'HN MC4 il tempo di trasmissione per rapporto scende a circa un sesto. Il carico aggiuntivo di Relay e Gateway non è calcolato.

| Opzione                                               | Valutazione  | Motivo                                                                                                                |
| ----------------------------------------------------- | ------------ | --------------------------------------------------------------------------------------------------------------------- |
| A Tabella come fonte dei percorsi, HN da tutti i nodi | raccomandata | Percorsi nell'area vicina senza flooding, segnalazione di collisione senza frame proprio. Costa un HN breve per Relay |
| B Tabella solo con l'HN di oggi                       | scartata     | Segnalano solo i nodi finali, i percorsi tramite Relay restano non documentati. Resterebbe solo il vicino diretto     |
| C Nessuna tabella, solo ricerca del percorso di 4.9   | ripiego      | Ogni primo messaggio a un partner va in flooding, anche verso il vicino diretto                                       |

**Limiti:**

- **Bozza:** Nulla di tutto questo è implementato, simulato o provato sul banco di prova.
- **Beneficio non calcolato:** Quanti messaggi personali vadano a destinazioni nell'area vicina non è analizzato. La registrazione contiene mittente e destinazione e si può analizzare in tal senso (sezione 8).
- **Soglie:** Margine di SNR ed età massima del passo 3 sono proposte, non misurate.
- **Server:** Un HN non raggiunge mai il server. Il server non ne ha nemmeno bisogno per questa fonte di percorsi.

### 4.11 Segnalare il carico dei nodi al server e alla mappa

**Decisione (requisito DK5EN, 03.12.2026):** Ogni nodo segnala nell'HEY MC5 quanto sono carichi il suo canale e il suo buffer di trasmissione. Il server inoltra i valori alla mappa. Così si può misurare sul campo se il pool di trasmissione e le nuove regole di accesso al canale funzionano.

**Di cosa si tratta:**

- **Pool di trasmissione invece del ring:** Il buffer di trasmissione è stato convertito dal ring buffer a posti fissi (campagna TXP). A questo si aggiungono le regole su chi può trasmettere e quando. Entrambi dovrebbero alleggerire buffer e canale. Se lo fanno sul campo, oggi lo vede solo il nodo stesso.
- **Obiettivo:** carico del canale e livello del buffer per nodo sulla mappa, come serie temporale, anche per nodi senza Gateway.

**Premesse:**

- **La misura esiste già:** Ogni nodo somma il tempo in aria di ricezione e trasmissione in finestre di 10 s (`src/loop_functions.cpp:888-892`, `src/esp32/esp32_main.cpp:3906-3925`). La riga di stato ogni 5 minuti riporta il carico in %, il tempo in aria RX e TX, nuovi ID, copie, errori RX, trasmissioni proprie, interruzioni, il livello massimo del buffer di trasmissione e gli scarti per priorità (`src/setlog_lines.h:87-100`). Vale per upstream `dev` e fork-dev.
- **Nulla di questo va in aria:** I valori stanno solo nel log seriale e nella manutenzione remota. Server e mappa non li vedono.
- **MC4 non può trasportarlo in modo pulito:** Il server legge l'HEY per posizione: dopo `R<n>;` seguono i rapporti dei Relay, ciascuno `RSSI,SNR;`. Un campo aggiuntivo in quel punto verrebbe letto come rapporto di un Relay, così anche dalla mappa e dalla matrice dei vicini. Letto nel codice del server, 03.12.2026.
- **Ritmo degli HEY:** Con la decisione 7 arriva un HEY proprio ogni 30 min. Un valore dell'ultima finestra di 5 minuti sarebbe troppo casuale, per questo si segnala il periodo dall'ultimo HEY proprio.

**Campo nell'HEY MC5 (proposta):**

| Campo                         | Ampiezza | Contenuto                                                           |
| ----------------------------- | -------- | ------------------------------------------------------------------- |
| Presente                      | 1 bit    | segue un rapporto di carico                                         |
| Carico medio                  | 7 bit    | RX più TX in %, sul periodo dall'ultimo HEY proprio                 |
| Carico di picco               | 7 bit    | finestra di 5 minuti più alta in questo periodo, in %               |
| Quota di trasmissione propria | 7 bit    | tempo in aria TX in %, mostra il carico da frame propri e inoltrati |
| Livello massimo del pool      | 4 bit    | posti occupati rispetto alla dimensione, da 0 a 15 sedicesimi       |
| Scartati                      | 4 bit    | frame scartati nel periodo, limitato a 15                           |

- **Dimensione:** 30 bit, quasi 4 byte per HEY proprio. Le copie dei Relay portano il campo con sé, non cresce per Hop. Stima propria.
- **Percorso fino alla mappa:** Il Gateway converte l'HEY MC5 nei dati UDP (3.3). Per il rapporto di carico serve lì un campo proprio, con nome, non una posizione nel testo MC4. Il server lo inoltra nel JSON INTERLINK dell'HEY, la mappa crea una serie temporale per nodo.

| Opzione                                            | Valutazione      | Motivo                                                                                                   |
| -------------------------------------------------- | ---------------- | -------------------------------------------------------------------------------------------------------- |
| A Rapporto di carico nell'HEY MC5, tutti i nodi    | raccomandata     | Quasi 4 byte per HEY, raggiunge la mappa anche da nodi senza Gateway                                     |
| B Solo i Gateway segnalano tramite lo stato server | transizione, MC4 | Non costa tempo di trasmissione e funziona già prima di MC5. Mostra solo i Gateway, non i Relay in mezzo |
| C Campo nel testo dell'HEY MC4                     | scartata         | Server, mappa e matrice dei vicini lo leggerebbero come rapporto di un Relay                             |
| D Frame di telemetria proprio                      | scartata         | Frame aggiuntivi, proprio il carico che si vuole misurare                                                |

**Limiti:**

- **Bozza:** Ampiezze dei campi e periodo sono proposte. Nulla è costruito.
- **Server e mappa:** Entrambi richiedono una modifica per leggere, salvare e mostrare il campo. Questo è al di fuori di questo repository.
- **Misura nel nodo:** Le somme a 10 s non sono verificate al banco contro un SDR.

## 5. Scenari di errore

Versioni verificate: fork-dev `b8c94f94`, la release ufficiale v4.40a (78 % del parco nodi) e v4.35p (12 %, la versione diffusa più vecchia). Anche v4.35v (8 nodi) è stata letta. Altri tag solo dove qui sotto ne viene citato uno.

| Scenario                                                             | Rilevamento                                                                                                                                                                                                       | Reazione                                                                                                                                                                          | Lacuna                                                                                                                                                            | dalla fase |
| -------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------: |
| Un nodo MC4 riceve un Frame MC5                                      | il primo byte non è nella lista MC4, `decodeAPRS` restituisce 0 (`src/aprs_functions.cpp:490-507`)                                                                                                                | nessun Relay, nessuna visualizzazione, nessun ACK. Output solo come riga `[LOG]` e `[LORA-ERROR]`, dettagli sotto la tabella                                                      | Nessun test al banco di prova. Il Frame occupa il canale e può collidere                                                                                          |          2 |
| Un Frame MC5 ferma una ripetizione MC4 aperta                        | I byte da 1 a 4 del Frame MC5 coincidono con l'ID di uno slot del ring aperto. v4.40a confronta ogni Frame prima di `decodeAPRS` (`src/lora_functions.cpp:862-871`, decodifica `:939`; v4.35p `:395-404`, `:433`) | Lo slot è considerato ascoltato, la propria ripetizione o il Relay di questa trasmissione MC4 viene omesso. fork-dev rilascia lo slot solo dopo una decodifica riuscita (`:1084`) | Coincidenze rare, ma i byte da 1 a 4 sono bit di ID e di flag e non byte casuali. Manca un test al banco di prova su v4.35v. Requisito per l'intestazione in 3.3  |          2 |
| Byte di tipo MC5 uguale a un byte MC4                                | Il POS del prototipo inizia con 0x21                                                                                                                                                                              | MC4 controlla poi fine del percorso, nominativo, NUL e FCS a 16 bit (`src/aprs_functions.cpp:232-440`) e scarta praticamente sempre                                               | Riassegnare i numeri di tipo. Un byte 0x41 finirebbe nel percorso ACK, che i tag fino a v4.35p_20260324 ritrasmettono senza controllo di plausibilità, vedi sotto |          2 |
| Collisione di hash nel percorso                                      | Il Relay trova il proprio hash nel percorso                                                                                                                                                                       | Il Frame viene scartato come loop                                                                                                                                                 | 0,003 % di falsi positivi con 1.437 nominativi. La rete reale è più grande, ipotesi: qualche collisione in più                                                    |          4 |
| Hash senza nome                                                      | La visualizzazione non trova l'hash in nessuna tabella dei vicini                                                                                                                                                 | La visualizzazione mostra l'hash                                                                                                                                                  | Solo visualizzazione, la decodifica resta intatta (05a §7)                                                                                                        |          4 |
| Sincronizzazione oraria persa                                        | Un nodo senza NTP, GPS e RTC non ha l'ora                                                                                                                                                                         | attende il beacon successivo, fino a 30 minuti invece di 10                                                                                                                       | Un riavvio senza orologio non mostra l'ora per fino a 30 minuti. I beacon MC4 restano per tutta la transizione                                                    |          1 |
| La limitazione degli HEY nasconde un nodo                            | Il nodo manca nella vista HEY, nessun allarme                                                                                                                                                                     | Resta visibile tramite POS e testo, se trasmette                                                                                                                                  | Con al massimo 2 Relay il 25,7 % dei mittenti non è più visibile negli HEY, il 13,5 % in nessun traffico (06b §4)                                                 |          1 |
| Un Gateway che conferma non raggiunge il mittente                    | Nessun ACK, il mittente ripete dopo circa 40 s fino a 3 volte (`src/lora_functions.cpp:3380-3383`)                                                                                                                | Frame di testo aggiuntivi                                                                                                                                                         | Perdita di ridondanza: l'ascoltatore perde il 25 % per copia, con due copie il 6 % (06a, ACK)                                                                     |          1 |
| Copia MC4 e copia MC5 valgono come due messaggi                      | Visualizzazione doppia o ACK doppio                                                                                                                                                                               | La chiave origine più 12 bit collega le due copie                                                                                                                                 | Non specificato e non testato (06a, ipotesi)                                                                                                                      |          3 |
| Il server riceve entrambe le copie con ID o percorso di hash diversi | Il server mostra il messaggio due volte o un percorso di hash invece di nominativi                                                                                                                                | Il Gateway dovrebbe associare copia MC5 e copia MC4 a un unico ID. Questo non è definito                                                                                          | Il server deduplica presumibilmente per ID e si trova fuori dal repository. Associazione aperta (sezione 8)                                                       |          4 |
| Il Gateway non conosce ancora HW e FW                                | nessun HEY del mittente ascoltato                                                                                                                                                                                 | I campi restano vuoti                                                                                                                                                             | Server e web mostrano l'hardware solo dopo il primo HEY. Intervalli HEY più lunghi allungano questo tempo                                                         |          4 |

**Percorso di ricezione di un nodo MC4 con primo byte sconosciuto:**

- **Percorso ACK:** `handleACK` interviene solo con 0x41. Da v4.35s controlla la plausibilità (`isPlausibleAckFrame`, commit 0cac4aea del 27.08.2026). In v4.35a, v4.35h, v4.35i e v4.35p_20260324 il controllo manca: lì ogni frammento 0x41 viene trattato come ACK e ritrasmesso, se è nuovo e il byte 5 porta un Hop maggiore di 0. Questo riguarda v4.35p e quindi circa il 12 % del parco nodi; v4.40a ha il controllo.
- **Decodifica:** `decodeAPRS` restituisce 0 con 0x3C, con lunghezza inferiore a 16 e con ogni altro byte sconosciuto (`src/aprs_functions.cpp:172-207`, `:490-507`). Su v4.40a e v4.35p il comportamento è lo stesso.
- **Dedup:** `is_new_packet` legge solo il ring e non scrive nulla (`src/lora_functions.cpp:1214`).
- **Rilascio dello slot del ring:** Il ciclo di confronto è identico in v4.40a (`:862-871`) e v4.35p (`:395-404`). Il gate `rx_decoded` viene dal commit 304414f1 (26.10.2026), primo tag v4.40a.11.06, quindi è solo nel fork e non ancora in nessuna release ufficiale.
- **Effetto collaterale:** Solo output. Con `bDisplayLog`, `OnRxDone` stampa una riga `[LOG]` per ogni Frame, anche per il tipo 0 con `aprsmsg` vuoto (`src/lora_functions.cpp:1232-1245`). Con `bDisplayCont` segue `[LORA-ERROR]` (`:1503-1506`).

## 6. Rollout

La fase 0 è lo stato attuale: solo MC4, HEY fino a 4 Relay, POS ogni 30 minuti, beacon orario circa ogni 10 minuti, ogni Gateway in ascolto conferma un testo con due copie di ACK.

| Passo | Fase | Contenuto                                                                                                                                     | Criterio di accettazione                                                                                                                |
| ----: | ---: | --------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- |
|     1 |    1 | Intervallo del beacon orario a 30 minuti, un'impostazione del server senza firmware                                                           | Nella registrazione circa 5 beacon invece di 15 per ora attiva, calcolo lineare (06a). Nessun nodo segnala una lacuna oraria più lunga  |
|     2 |    1 | Il Trickle conta solo gli HEY diretti (`src/lora_functions.cpp:1815-1817`, `src/hey_policy.h`)                                                | Test nativi verdi, al banco di prova numero di HEY per nodo stabile senza copie dei Relay                                               |
|     3 |    1 | Inoltro degli HEY su al massimo 2 Relay, intervallo HEY 30 minuti, tempo di mantenimento `NBR_GW_HOLD_MIN` per l'identificativo di Gateway 90 | La registrazione mostra meno Frame HEY, gli identificativi di Gateway non scadono troppo presto                                         |
|     4 |    1 | POS: non ripetere un payload identico, heartbeat 60 minuti                                                                                    | I Frame POS per mittente diminuiscono, le variazioni dei sensori arrivano invariate                                                     |
|     5 |    1 | Gateway: un ACK per testo                                                                                                                     | Meno eventi ACK nella registrazione, i mittenti non ripetono più spesso                                                                 |
|     6 |    2 | Specifica, vettori di test, nuovi numeri di tipo, verificare i byte da 1 a 4 contro gli ID MC4, test di ricezione MC4 al banco di prova       | v4.40a, v4.35p e fork-dev scartano MC5 senza effetti collaterali, nessuno slot aperto viene rilasciato. Andata e ritorno nell'host gate |
|     7 |    2 | Flash, RAM, CPU di codec e tabelle su ESP32 e nRF52                                                                                           | Sta nella flash e nella RAM di RAK4631 e di ESP32 senza PSRAM (Q7 in 00)                                                                |
|     8 |    3 | Ricezione MC5 in tutte le varianti, ancora nessuna trasmissione MC5                                                                           | Quota di nodi capaci di MC5 misurata negli HEY, traffico MC4 invariato                                                                  |
|     9 |    4 | Trasmissione MC5 accanto a MC4, da 12 a 18 mesi, CR 4/5 e flag di capacità dopo il banco di prova                                             | Carico di transizione nella registrazione al massimo 1,4 rispetto al carico MC4 attuale                                                 |
|    10 |    5 | Spegnere MC4. Poi MC5.1 con compressione del testo                                                                                            | MC5/MC4 in esercizio 0,56 o meglio, con MC5.1 0,53                                                                                      |

- **Ordine:** La fase 1 non richiede alcun formato. La fase 3 precede la fase 4, perché un Frame MC5 senza ricevitori MC5 porta solo carico.
- **Test al banco di prova:** Viene eseguito sulla v4.40a ufficiale e su v4.35p, non solo su fork-dev. Un test solo su fork-dev non vede il rilascio dello slot del ring.
- **Break-even:** Senza leve sul numero di frame, il risparmio compensa la transizione senza compressione del testo solo circa 15 mesi dopo la fine della transizione, se questa è durata 12 mesi, e circa 22 mesi dopo con 18 mesi. Con compressione del testo sono 13 e 20. Calcolo proprio, appendice E.

## 7. Decisioni

L'ordine segue l'irreversibilità. Le prime tre diventano parte del formato del Frame. Seguono i valori obiettivo, la compressione del testo e cinque modifiche al comportamento del firmware.

Finora non è stato trasmesso nulla e nessun firmware è stato modificato. Tutte le raccomandazioni sono quelle di DK5EN. Le decisioni da 6 a 10 agiscono sul traffico radio reale non appena il firmware viene distribuito.

I carichi di transizione nelle tabelle da 7.6 a 7.10 partono da 1,527, quindi con compressione del testo. Senza di essa sono tutti più alti di circa 0,02-0,03. Stima propria con la quota MC5 moltiplicata per 0,555/0,5274, non ricalcolata.

### 7.1 Forma del percorso: hash di 2 byte per Relay (irreversibile nel formato)

**Raccomandazione (DK5EN): hash di 2 byte per Relay. Il contatore di Hop risparmia 3,7 punti di tempo di trasmissione, ma costa l'associazione dei rapporti HEY al loro Relay e quindi la topologia.**

> **Decisione necessaria:** A, B o C.

**Di cosa si tratta:** Oggi ogni Relay aggiunge il proprio nominativo al percorso, 9,4 byte per Hop. MC5 lo sostituisce con un hash a 16 bit del nominativo o con un semplice conteggio.

- **Oggi:** Un HEY porta un rapporto di segnale per ogni Relay, il numero di rapporti coincide con il numero di Relay nel 99,65 % degli HEY (05a §5.3). La forma del percorso si può cambiare dopo l'avvio solo con un MC5.1.
- **Hash:** Un hash è il checksum abbreviato del nominativo. Identifica il Relay solo se il ricevitore ha una tabella dei vicini.
- **Collisioni:** Con 16 bit il 2,0 % dei 1.437 nominativi della registrazione condivide il proprio hash. Falso rilevamento di loop 0,003 %. Un hash di 1 byte è escluso: il 99,4 % dei nominativi collide, un Relay scarterebbe l'1,3 % dei Frame altrui (05a §5.3).

| Opzione                 | Conseguenza                                                  | MC5 rispetto a MC4 | Impegno | Rischio                                   | Perdita                                                 |
| ----------------------- | ------------------------------------------------------------ | -----------------: | ------- | ----------------------------------------- | ------------------------------------------------------- |
| **A Hash di 2 byte**    | Percorso di 2 byte per Relay, i rapporti restano associabili |              0,555 | basso   | il 2,0 % dei nominativi condivide un hash | Nomi dei Relay solo tramite la tabella dei vicini       |
| B Solo contatore di Hop | Percorso ridotto a un numero                                 |              0,518 | basso   | topologia non più ricostruibile dagli HEY | tutte le identità dei Relay, 3,7 punti risparmiati      |
| C Nominativi completi   | Percorso come oggi, impacchettato in binario                 |              0,607 | basso   | nessuno                                   | 5,2 punti di tempo di trasmissione in più rispetto ad A |

**Raccomandazione con motivazione:** A. Senza associazione ai Relay la matrice dei vicini non può essere alimentata da un HEY inoltrato (05a §5.3, campagna sulla topologia). B sarebbe migliore se i rapporti HEY venissero eliminati o se la limitazione scendesse a 1 Relay (decisione 6).

**Limiti:** I numeri sulle collisioni derivano da 1.437 nominativi, la rete reale è più grande (ipotesi). La differenza di 3,7 punti è misurata senza limitazione degli HEY e si riduce con essa, non ricalcolata.

### 7.2 Risoluzione della posizione: 21/22 bit (irreversibile nel formato)

**Raccomandazione (DK5EN): 21 bit per la latitudine e 22 bit per la longitudine. Basta senza perdite per la griglia MC4 ed è il più piccolo dei tre formati.**

> **Decisione necessaria:** A, B o C.

**Di cosa si tratta:** MC4 trasmette le posizioni come testo su una griglia di 0,01 primi d'arco, cioè 18,5 m in direzione nord-sud. MC5 deve scegliere una larghezza in bit.

- **Oggi:** La griglia MC4 è fissa, tutte e tre le larghezze la restituiscono esattamente (05a §5.4). La larghezza fa parte del layout POS e non è modificabile nel Frame.

| Opzione         | Passo nord-sud |  Media POS | Errore rispetto al valore grezzo | Andata e ritorno sulla griglia MC4 | Costo aggiuntivo rispetto ad A |
| --------------- | -------------: | ---------: | -------------------------------: | ---------------------------------- | ------------------------------ |
| **A 21/22 bit** |         9,55 m | 53,87 byte |                     non indicato | esatto, senza perdite              | nessuno                        |
| B 22/23 bit     |         4,78 m | 54,28 byte |                al massimo 2,82 m | esatto                             | 0,4 byte per POS               |
| C 24/25 bit     |         1,19 m | 54,62 byte |                al massimo 0,70 m | esatto                             | 0,8 byte per POS               |

**Raccomandazione con motivazione:** A. Finché i mittenti trasmettono solo sulla griglia MC4, B e C non portano altro che byte. I 2,82 m e 0,70 m sono distanze dal valore grezzo, non una perdita rispetto a MC4. B o C sarebbero migliori se un firmware futuro trasmettesse posizioni più fini.

**Limiti:** I numeri del prototipo in 05 (0,555 e 0,527) sono calcolati con 22/23 bit. Con 21/22 bit il Frame POS è più piccolo di 0,4 byte, non rimisurato. La griglia di 18,5 m vale per nord-sud, in direzione est-ovest si restringe verso i poli.

### 7.3 Campi trailer MOD e LASTHW: eliminarli da ogni Frame (irreversibile nel formato)

**Raccomandazione (DK5EN): eliminare MOD e LASTHW da ogni Frame e trasmettere hardware e firmware solo nell'HEY. Questo risparmia 1,5 punti di tempo di trasmissione, ma perde la visualizzazione dell'ultimo Hop per ogni Frame.**

> **Decisione necessaria:** A o B.

**Di cosa si tratta:** Nel trailer MC4 si trovano HW, MOD, LASTHW, FW e la sottoversione del firmware, in totale 5 byte per Frame. MOD contiene modulazione e paese, LASTHW l'hardware dell'ultimo Relay.

- **Oggi:** Un Relay sovrascrive MOD e LASTHW, che quindi descrivono solo l'ultimo Hop. Il 99,8 % dei Frame ascoltati porta lo stesso valore MOD, in totale ne esistono due (05a §5.1).
- **Effetto:** Server e web oggi mostrano modulazione e hardware del Relay.
- **HW e FW:** L'hardware resta lo stesso per mittente, nel 98,3-99,2 % dei Frame. Il firmware cambia nei 84 giorni della registrazione (05a §5.1).

| Opzione         | Conseguenza                                                                | Costi                                                                                                     | Perdita o beneficio                                                                                              |
| --------------- | -------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------- |
| **A Eliminare** | MOD e LASTHW vengono eliminati. Hardware, firmware, sottoversione nell'HEY | L'HEY porta 3 byte di dati del dispositivo, 1,5 punti di tempo di trasmissione, già inclusi nel prototipo | Nessuna visione su hardware del Relay e modulazione per Frame. Gli altri tipi conoscono HW e FW solo dopo un HEY |
| B Mantenere     | MOD e LASTHW restano con 2 byte per Frame                                  | 1,7 byte e 13,5 ms per Frame, carico di transizione 1,570 invece di 1,555 (05a §5.1)                      | L'esercizio multiprofilo resta visibile                                                                          |

**Raccomandazione con motivazione:** A. Su una rete con un solo profilo radio non si perde alcuna informazione. B sarebbe migliore se nella rete dovessero funzionare contemporaneamente più profili radio e il server avesse bisogno della modulazione per Frame.

**Limiti:** Le decisioni 6 e 7 diradano gli HEY, i dati del dispositivo arrivano quindi più raramente. Non misurato: dati del dispositivo solo in un HEY ogni n o solo in caso di variazione.

### 7.4 Valori obiettivo: mantenerli e misurarli separatamente (bloccante per l'accettazione)

**Raccomandazione (DK5EN): mantenere il 40 % per messaggio e 1,4 nella transizione come metri di misura, misurare separatamente il guadagno del formato e il guadagno sul numero di frame e non attribuire al formato le leve sul numero di frame. L'obiettivo del 40 % viene mancato, l'1,4 viene raggiunto solo di poco.**

> **Decisione necessaria:** A o B.

**Di cosa si tratta:** Decidono due misure. Il rapporto MC5 su MC4 dice quanto è piccolo il formato. Il carico di transizione dice quanto tempo di trasmissione richiedono MC4 e MC5 insieme rispetto al carico MC4 attuale.

- **Oggi:** Il formato raccomandato senza compressione del testo raggiunge 0,555 e un carico di transizione di 1,555. Con compressione del testo sono 0,527 e 1,527, con CR 4/5 0,470 (05 §2).
- **Pavimento:** Un Frame senza payload costa il 18 % del Frame MC4 medio. Il Frame MC5 medio è composto per il 33 % da questo pavimento (05 §1).
- **Leve:** Il pacchetto moderato raggiunge per il solo MC5 1,376 con compressione del testo (06b §5). Senza di essa è circa 1,40, con il pacchetto forte circa 1,31. Stima propria con la quota MC5 moltiplicata per 0,555/0,5274, non ricalcolata.
- **Con beacon orario:** Il beacon a 30 minuti riduce il carico di ulteriori 0,046 con il solo MC5 e di 0,118 con entrambi i formati (06 §3). Il pacchetto moderato si trova allora senza compressione del testo a circa 1,35 e 0,96, con compressione a 1,33 e 0,94.

| Opzione                       | Conseguenza                                                                                                          | Rischio e perdita                                                                                                 |
| ----------------------------- | -------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| **A Mantenere gli obiettivi** | Misurare il formato sul 40 %, il numero di frame sull'1,4. Le leve sul numero di frame contano solo rispetto all'1,4 | Il 40 % resta rosso. L'1,4 senza compressione del testo non ha riserva, serve lavoro sul firmware per MC4 e Relay |
| B Allentare                   | Obiettivo a circa 56 % e 1,56, il livello del solo formato senza compressione del testo                              | Obiettivo raggiunto, ma la transizione costa il 56 % di carico aggiuntivo, nessuno affronta il numero di frame    |

**Raccomandazione con motivazione:** A. Le leve sul numero di frame sono l'unica via misurata sotto 1,4. B sarebbe migliore se le leve sul numero di frame fallissero per via del server, della mappa o delle intenzioni dei gestori. Allora 1,56 sarebbe l'obiettivo onesto.

**Limiti:**

- Con A l'obiettivo del 40 % resta mancato. Serve come metro di misura, non come promessa.
- I valori 1,40, 1,35 e 0,96 sono i carichi raggiungibili nel caso migliore, quindi limiti inferiori senza retroazione della rete. Senza beacon non resta alcuna riserva rispetto all'obiettivo 1,4, con beacon circa 0,05.
- La retroazione tramite il Trickle riduce ulteriormente il risparmio (7.6). Le leve sul numero di frame sono calcolate, non simulate (06b §6).

### 7.5 Compressione del testo: rinviarla a MC5.1

**Raccomandazione (DK5EN): compressione del testo solo con MC5.1. Costa da 22 a 34 kB di flash per circa 3 punti di tempo di trasmissione e richiede tabelle addestrate su testo pubblico.**

> **Decisione necessaria:** A o B.

**Di cosa si tratta:** Un modello statico, addestrato su testo di chat, comprime il testo del Frame. È composto da tabelle nella flash e da un decodificatore aritmetico.

- **Oggi:** Il modello migliore risparmia dal 44 al 50 % dei byte nelle chat oltre 20 byte (05 §1). La chat è circa l'11 % del tempo di trasmissione, la rete risparmia così circa 3 punti (da 0,555 a 0,527).
- **Flash:** Tabelle per la chat 22,3 kB, con testo di controllo e commento POS 34,3 kB (05a §3a).
- **Perché adesso:** Ipotesi: il formato deve contenere un bit riservato per il tipo di testo e una regola per i flag sconosciuti, affinché MC5.1 arrivi senza una nuova transizione.
- **Conseguenza per il carico:** Senza compressione del testo il carico di transizione è più alto di circa 0,03. Il pacchetto moderato raggiunge allora con il solo MC5 circa 1,40 invece di 1,376 e non ha più alcuna riserva. Solo il beacon a 30 minuti porta a circa 1,35. Stima propria, vedi 7.4.

| Opzione         | Conseguenza                                                                               | Costi                                                                     | Rischio                                                                                                                                    |
| --------------- | ----------------------------------------------------------------------------------------- | ------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| A Con MC5       | Frame di chat a 0,54 del tempo di trasmissione MC4, carico di transizione 1,527           | Da 22 a 34 kB di flash e decodificatore su ogni nodo con display          | Le tabelle sono addestrate sulla registrazione. Per la distribuzione servono testi pubblici o sintetici, presumibilmente con meno guadagno |
| **B Con MC5.1** | I Frame di chat restano a 0,71 del tempo di trasmissione MC4, carico di transizione 1,555 | circa 3 punti di tempo di trasmissione della rete finché non arriva MC5.1 | Basso, se il flag è riservato. L'obiettivo 1,4 dipende allora dall'impostazione del beacon e dalle leve sul numero di frame                |

**Raccomandazione con motivazione:** B. I costi per la flash e per un secondo modello su ogni nodo sono sproporzionati rispetto a 3 punti. A sarebbe migliore se la flash fosse abbondante su tutte le schede di destinazione, se la quota di chat crescesse o se l'obiettivo 1,4 dovesse valere senza modificare il beacon.

**Limiti:** Il modello gira solo in Python, flash, RAM e CPU su ESP32 e nRF52 non sono misurati (Q7 in 00). Ipotesi: il bit di flag riservato costa meno di 0,1 byte per Frame di testo.

### 7.6 Limitare l'inoltro degli HEY: al massimo 2 Relay più correzione del firmware

**Raccomandazione (DK5EN): inoltrare un HEY al massimo attraverso 2 Relay e, nello stesso passo, correggere il contatore Trickle in modo che conti solo gli HEY diretti. Ogni Relay sul percorso deve essere aggiornato.**

> **Decisione necessaria:** A, B o C. Agisce sul traffico radio live, sull'esercizio e sulla mappa, non sul formato del frame.

**Di cosa si tratta:** Un HEY è il beacon di vicinato. Oggi viene inoltrato fino a 4 Relay di distanza e cresce di 18,4 byte per ogni Relay. Le copie con 3 e 4 Relay sono il 61 % del tempo di trasmissione degli HEY (06b §4).

- **Oggi:** il 94,7 % degli HEY ricevuti sono copie di Relay. Gli HEY costituiscono il 35,7 % del tempo di trasmissione MC4 ricevuto (06b §2).
- **Trickle:** è il timer per il proprio HEY descritto nella sezione 2. Lo sopprime quando un nodo ha ricevuto 2 HEY consistenti (`src/hey_policy.h:30-38`).
- **Errore:** il contatore conta ogni HEY ricevuto, comprese le copie dei Relay (`src/lora_functions.cpp:1815-1817`). Con meno copie i nodi sopprimono meno e inviano più HEY propri.
- **Gateway:** un Gateway limita già testo e POS in base alla lunghezza del percorso. La riga per gli HEY è commentata (`src/lora_functions.cpp:2407-2420`).

| Opzione                  | Conseguenze                      | Tempo di trasmissione risparmiato MC4 / MC5 | Carico di transizione solo MC5 / entrambi | Impegno                            | Rischio e perdita                                                                                 |
| ------------------------ | -------------------------------- | ------------------------------------------: | ----------------------------------------: | ---------------------------------- | ------------------------------------------------------------------------------------------------- |
| A Al massimo 1 Relay     | L'HEY resta nel raggio di un Hop |                             30,5 % / 27,1 % |                             1,384 / 1,080 | Firmware di tutti i Relay, Trickle | 49,6 % dei mittenti non più nella vista HEY, 18,3 % dei link HEY                                  |
| **B Al massimo 2 Relay** | HEY fino al secondo Hop          |                             22,4 % / 19,1 % |                             1,427 / 1,203 | Firmware di tutti i Relay, Trickle | 25,7 % dei mittenti e 2,9 % dei link HEY non più visibili, 13,5 % dei mittenti in nessun traffico |
| C Come oggi              | HEY fino a 4 Relay               |                                       0 / 0 |                             1,527 / 1,527 | nessuno                            | nessuno, il carico resta                                                                          |

**Raccomandazione con motivazione:** B. Con 2 Relay resta visibile il 97 % dei link HEY, con 1 solo l'82 %. A sarebbe migliore se la topologia ricavata dagli HEY non servisse e il carico di transizione avesse la precedenza sulla visibilità.

**Limiti:**

- I vicini diretti restano, la matrice viene alimentata dall'ultimo Hop di ogni frame (`src/lora_functions.cpp:1579`). Con A manca il 16,6 % dei mittenti in tutto il traffico ricevuto, con B il 13,5 % (06b §4).
- Un Relay non aggiornato continua a inoltrare. Un Relay con `--shortpath` riscrive il percorso in sorgente più sé stesso, un nodo a valle non vede la profondità (`src/lora_functions.cpp:2568-2573`, predefinito disattivato).
- I risparmi sono limiti superiori senza effetti di retroazione. Con l'errore del Trickle, B scende al 9,0 % di tempo di trasmissione MC4 risparmiato. Per il pacchetto moderato con B manca il calcolo sul tetto del Trickle.
- Un nodo con entrambi i formati ha un unico contatore Trickle. Se conta solo i frame limitati, raddoppiano anche i suoi originali MC4. Poiché MC4 resta senza limitazione, raddoppia allora l'intero traffico HEY MC4, copie dei Relay comprese: circa +0,36, perché gli HEY sono il 35,7 % del tempo di trasmissione MC4 ricevuto (06b §2, calcolo proprio). Se riceve copie di Relay MC4 non limitate, non c'è retroazione e i valori della tabella restano, A 1,384 e B 1,427.
- Quale caso si verifichi dipende dalla regola di conteggio nel nodo ed è aperto. La profondità dei Relay nella registrazione è un limite inferiore, perché `--shortpath` mostra la profondità 1.
- Server e web usano gli HEY per visualizzazioni che non si trovano in questo repository.

### 7.7 Intervallo HEY: 30 minuti con fase rapida

**Raccomandazione (DK5EN): intervallo HEY massimo di 30 minuti, la fase rapida dopo una modifica della topologia resta. `NBR_GW_HOLD_MIN` deve salire di conseguenza a 90 minuti.**

> **Decisione necessaria:** A, B o C. Agisce sul traffico radio live.

**Di cosa si tratta:** L'HEY riparte da 30 secondi dopo ogni modifica del vicinato e raddoppia fino al massimo di 15 minuti (`src/configuration_global.h:537-539`).

- **Oggi:** il 55,5 % del tempo di trasmissione degli HEY proviene da mittenti che si trovano al massimo, tra 10 e 20 minuti (06b §4).
- **Tempi di mantenimento:** un nodo dimentica il contrassegno Gateway di un vicino dopo `NBR_GW_HOLD_MIN` = 45 minuti, tre massimi (`src/nbr_matrix.h:98`). I rapporti valgono come recenti per 60 minuti e come validi per 45 (`:203`, `:211`). Tutte le finestre devono crescere con il massimo.
- **Fase rapida:** se il vicinato cambia, l'HEY riparte da 30 secondi (`src/esp32/esp32_main.cpp:5319-5331`, `src/nrf52/nrf52_main.cpp:2396-2425`). Questa fase resta in A e B.

| Opzione                      | Conseguenze                                        | Tempo di trasmissione risparmiato MC4 / MC5 | Carico di transizione solo MC5 / entrambi | Impegno                                       | Rischio e perdita                              |
| ---------------------------- | -------------------------------------------------- | ------------------------------------------: | ----------------------------------------: | --------------------------------------------- | ---------------------------------------------- |
| **A 30 minuti, fase rapida** | Massimo 30 minuti, dopo una modifica di nuovo 30 s |                               8,6 % / 8,0 % |                             1,485 / 1,400 | Firmware del mittente, mantenimento 90 minuti | i nuovi nodi compaiono più tardi nell'elenco   |
| B 60 minuti, fase rapida     | Massimo 60 minuti                                  |                             13,8 % / 12,9 % |                             1,460 / 1,322 | come A, mantenimento 180 minuti               | visibili più tardi, contrassegno Gateway lento |
| C Come oggi                  | Massimo 15 minuti                                  |                                       0 / 0 |                             1,527 / 1,527 | nessuno                                       | nessuno                                        |

**Raccomandazione con motivazione:** A. B guadagna 5,2 punti in più, ma il tempo di mantenimento di 180 minuti lascia solo 75 minuti fino al limite di un byte del timer di 255 minuti (`src/nbr_matrix.h:92-97`). B sarebbe migliore se fosse chiarito per quanto tempo server e web tollerano un HEY silenzioso.

**Limiti:**

- I valori valgono per la variante che mantiene le pause sotto i 10 minuti e allunga solo le pause lunghe (06b §4). È calcolata sulla registrazione, non sperimentata.
- L'intervallo si trova in `TRICKLE_IMAX_S` (`src/configuration_global.h:538`). `HEYINFO_INTERVAL` (`:309`) è definito e non usato.
- L'effetto dipende dalla cadenza dei Gateway: la regola „un HG per intervallo“, dove HG è l'HEY di un Gateway (`src/hey_policy.h:30-38`), segue il massimo.
- Il campo orario nell'HEY del Gateway (decisione 9) concorre per gli stessi HEY.

### 7.8 Ripetizioni POS: sopprimere payload identici

**Raccomandazione (DK5EN): non inviare un POS se il payload è uguale all'ultimo inviato, con un heartbeat di 60 minuti. Nessuna informazione va persa.**

> **Decisione necessaria:** A, B o C. Agisce sul traffico radio live.

**Di cosa si tratta:** Un nodo fisso invia ogni 30 minuti la stessa posizione. L'heartbeat è il tempo dopo il quale un POS invariato viene comunque inviato. Il 38,0 % dei POS è identico carattere per carattere al precedente, l'86,5 % si trova nello stesso luogo (06b §2).

- **Oggi:** il 70 % del tempo di trasmissione POS proviene da nodi con cadenza di 30 minuti. Il 79,1 % proviene da mittenti fissi (06b §3).
- **Firmware:** il nodo memorizza l'ora dell'ultimo POS, non il payload (`src/loop_functions.cpp:951-955`). Per A deve memorizzarlo.
- **Sensori:** i nodi con valori di sensori inviano un payload modificato e non sono toccati da A (`src/extudp_functions.cpp:470-480`).

| Opzione                           | Conseguenze                  | Tempo di trasmissione risparmiato MC4 / MC5 | Carico di transizione solo MC5 / entrambi | Impegno                        | Rischio e perdita                                                                    |
| --------------------------------- | ---------------------------- | ------------------------------------------: | ----------------------------------------: | ------------------------------ | ------------------------------------------------------------------------------------ |
| **A Payload identico, 60 minuti** | Il 19,9 % dei POS viene meno |                               6,3 % / 6,2 % |                             1,495 / 1,431 | Firmware del mittente, memoria | I riceventi vedono il mittente fino a 60 minuti più tardi. Nessun contenuto va perso |
| B Posizione invariata, 60 minuti  | Il 39,5 % dei POS viene meno |                             14,9 % / 14,4 % |                             1,452 / 1,302 | come A                         | Le variazioni dei sensori in un luogo fisso vanno perse fino a 60 minuti             |
| C Come oggi                       | ogni 30 minuti               |                                       0 / 0 |                             1,527 / 1,527 | nessuno                        | nessuno                                                                              |

**Raccomandazione con motivazione:** A. B risparmia più del doppio. Nelle coppie nello stesso luogo con payload diverso, però, nel 40,6 % cambia la temperatura e nel 28,9 % la batteria (06b §2). A non perde nulla. B sarebbe migliore se il server avesse comunque bisogno dei valori dei sensori solo ogni ora.

**Limiti:**

- Per quanto tempo server e web mostrino sulla mappa un nodo silenzioso non è scritto in questo repository. Questo determina l'heartbeat più lungo.
- Ogni POS soppresso elimina circa 3,2 copie ricevute. I collegamenti visibili solo tramite POS vengono confermati più raramente. Questo non è quantificato.
- I beacon persi fanno sembrare i mittenti più lenti. Il risparmio è stimato più per difetto che per eccesso.

### 7.9 Sincronizzazione oraria: beacon del server ogni 30 minuti più frame tipizzato MC5

**Raccomandazione (DK5EN): impostare ora sul server l'intervallo dei beacon a 30 minuti e usare per MC5 un frame orario dedicato. Un campo orario nell'HEY del Gateway solo quando tutti i riceventi MC4 sono aggiornati.**

> **Decisione necessaria:** A, B o C. L'impostazione del server agisce subito sul traffico live di MC4.

**Di cosa si tratta:** Il beacon orario `{CET}` è un frame di testo del server che i Gateway immettono nella mesh. Lo seguono solo i nodi senza NTP, GPS e RTC.

- **Oggi:** il 10,8 % del tempo di trasmissione MC4 ricevuto e il 13,1 % del tempo di trasmissione MC5 sono beacon orari. Ogni sorgente trasmette ogni 606 s (06a, Zeitbeacons).
- **Limite di età:** Gateway e Relay scartano i beacon più vecchi di 150 s (`src/cet_age.h:16`).
- **Perché il server:** l'intervallo è un'impostazione del server al di fuori di questo repository. I nodi MC4 ne traggono vantaggio subito.

| Opzione                                 | Conseguenze                                   | Tempo di trasmissione risparmiato MC4 / MC5 | Carico di transizione solo MC5 / entrambi | Impegno                           | Rischio e perdita                                                                          |
| --------------------------------------- | --------------------------------------------- | ------------------------------------------: | ----------------------------------------: | --------------------------------- | ------------------------------------------------------------------------------------------ |
| **A 30 minuti più frame tipizzato MC5** | Beacon ogni 30 minuti, in MC5 epoca di 4 byte |                              7,2 % / 10,2 % |                             1,474 / 1,402 | Impostazione del server, tipo MC5 | Un nodo senza orologio attende fino a 30 minuti                                            |
| B Campo orario nell'HEY del Gateway     | Ora nell'HEY, il beacon viene meno            |                              8,9 % / 11,9 % |                          1,4645 / (1,375) | Gateway e riceventi MC5           | Nodi MC4 senza orologio bloccati finché i beacon MC4 mancano. Dipende dall'HEY del Gateway |
| C Come oggi                             | ogni 10 minuti, testo                         |                                       0 / 0 |                             1,527 / 1,527 | nessuno                           | nessuno                                                                                    |

**Raccomandazione con motivazione:** A. Con solo MC5, B risparmia appena 0,01 in più; il valore tra parentesi vale solo quando ogni ricevente MC4 legge il campo. B dipende dagli HEY, che le decisioni 6 e 7 diradano. B sarebbe migliore se tutti i nodi MC4 fossero aggiornati.

**Limiti:** I dati del server presuppongono una relazione lineare tra intervallo e numero di beacon. Solo il 94,3 % degli slot di 10 minuti riceve un HEY di Gateway, contro il 99,5 % per i beacon, misurato con l'attuale frequenza degli HEY.

### 7.10 ACK: un solo Gateway conferma un testo

**Raccomandazione (DK5EN): per ogni testo conferma un solo Gateway, gli altri restano in silenzio. L'aggregazione è possibile solo entro il timer di 40 secondi del mittente e porta poco.**

> **Decisione necessaria:** A, B o C. Agisce sul traffico radio live.

**Di cosa si tratta:** Un Gateway conferma un testo di gruppo ricevuto con un ACK di 12 byte in due copie. Più Gateway confermano lo stesso testo. Nella registrazione rispondono 2,34 frame ACK a un testo (06a, ACK).

- **Oggi:** i frame ACK sono il 5,1 % del tempo di trasmissione MC4 ricevuto. Questo vale per cinque siti fortemente sovrapposti, non per l'intera rete (06a, Kernfakten).
- **Timer:** il mittente ripete un testo dopo circa 40 s fino a 3 volte, se non lo ha ricevuto o non ne ha avuto conferma (`src/lora_functions.cpp:3380-3383`). La ripetizione si ferma non appena è stata ricevuta una propria copia (`:3458-3470`).
- **Relay:** un Relay MC4 copia dall'ACK solo 12 byte più l'appendice (`src/ack_rx_core.h:91-92`). Un ACK più lungo richiede un nuovo tipo.

| Opzione                                      | Conseguenze                           | Tempo di trasmissione risparmiato MC4 / MC5 | Carico di transizione solo MC5 / entrambi | Impegno              | Rischio e perdita                                                    |
| -------------------------------------------- | ------------------------------------- | ------------------------------------------: | ----------------------------------------: | -------------------- | -------------------------------------------------------------------- |
| **A Un solo Gateway che conferma per testo** | Il 50,0 % degli eventi ACK viene meno |                               2,5 % / 3,3 % |                             1,510 / 1,485 | Firmware del Gateway | Ridondanza persa, il mittente ripete se l'ACK va perso               |
| B Finestra di aggregazione di 30 s           | più ACK in un frame                   |                  da 0,8 a 1,0 % per formato |       da 1,523 a 1,522 / da 1,515 a 1,512 | Gateway e mittente   | ogni singolo ACK attende fino a 30 s. Nuovo tipo di frame            |
| C Nella transizione solo l'ACK MC4           | L'ACK MC5 viene meno                  |                                  0 / 6,61 % |                           1,4925 / 1,4925 | Gateway e mittente   | Il mittente deve collegare la copia MC4 e quella MC5, non verificato |

**Raccomandazione con motivazione:** A. B porta meno dell'1 %, e da una finestra di 60 s i mittenti ripetono, perché dal 66 al 78 % degli ACK arriva dopo più di 40 s. C sarebbe migliore se il collegamento tra copia MC4 e copia MC5 fosse dimostrato, e si può combinare con A.

**Limiti:**

- Il campione è costituito da cinque registrazioni sovrapposte fino a 26 ore con 160 mittenti. La quota di ACK è una proprietà di questi siti.
- I frame ACK non portano un identificativo del Gateway. Il numero di Gateway che confermano è stimato dagli ID.
- Come un Gateway venga a sapere che un altro ha già confermato è presupposto nel modello e non verificato nel codice (ipotesi).
- La ridondanza è misurata sul banco di prova: un ascoltatore perde il 25 % per copia, con due copie il 6 % (`docs/campaign-gwack01-20261024.md` §1).

**Basta una risposta breve, per esempio: "1 A, 2 A, 3 A, 4 A, 5 B, 6 B, 7 A, 8 A, 9 A, 10 A".**

### 7.12 Inoltro mirato: stabilire ora bit di intestazione e regola dei Relay (irreversibile nel formato)

**Raccomandazione (DK5EN): inserire il bit "mirato" nell'intestazione MC5, mettere la regola dei Relay in ogni firmware MC5 e stabilire HN come frame MC5, inviato da tutti i nodi, anche da Relay e Gateway. Il lato mittente viene attivato solo dopo la commutazione, prima per i messaggi personali, poi per il trasferimento di file.**

> **Decisione necessaria:** A, B o C.

**Di cosa si tratta:** Oggi MeshCom inoltra ogni messaggio in flooding attraverso tutti i Relay. Con l'inoltro mirato, il Source Routing, il mittente scrive il percorso nel frame, e trasmettono solo i Relay indicati. Ricerca del percorso, intestazione di instradamento e casi di errore sono descritti in 4.9.

- **Oggi:** I messaggi personali e i relativi ACK sono lo 0,80 % degli eventi ascoltati. Il guadagno per loro soli è piccolo (Appendice F).
- **Domani:** Il trasferimento di file e le clip vocali vanno da stazione a stazione. Una clip di 9 KB corrisponde, con 200 byte per blocco, a circa 45 blocchi, e in flooding ogni Relay a portata ripete ciascuno di essi. La dimensione del blocco è un'ipotesi, il formato di trasferimento è aperto (4.7).
- **Perché è una questione di formato:** Un Relay deve riconoscere un frame mirato dall'intestazione. Se il firmware MC5 non conosce il bit, inoltra il frame in flooding o lo scarta.
- **Cosa succede durante la transizione:** nulla. La copia MC4 va comunque in flooding, il lato mittente resta spento (4.9).
- **HN ne fa parte:** I percorsi dalla tabella dei vicini richiedono prove nella direzione di trasmissione, e solo HN le fornisce. Oggi Relay e Gateway non inviano HN (`src/loop_functions.cpp:6526`). Tipo di HEY e regola di trasmissione sono descritti in 4.10.

| Opzione                                                     | Conseguenza                                                          | Costi                                                                                                                 | Rischio e perdita                                                                                                                                   |
| ----------------------------------------------------------- | -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------- |
| **A Bit, regola dei Relay e HN in MC5, mittente più tardi** | Ogni Relay MC5 inoltra i frame mirati e segnala tramite HN chi sente | 1 bit per frame più 1 bit di Hop rimanenti, 1 bit per HEY, un HN per nodo ogni 15 min, regola dei Relay e test in MC5 | La regola viene fissata prima di essere stata provata sul campo. Un errore al suo interno costa un MC5.1                                            |
| B Riservare solo il bit                                     | Il formato resta aperto, il comportamento arriva con MC5.1           | 1 bit per frame                                                                                                       | Ogni Relay ha bisogno di un ulteriore aggiornamento. Fino ad allora scarta i frame con il bit impostato, il trasferimento di file parte in flooding |
| C Non prevedere nulla                                       | MC5 inoltra tutto in flooding                                        | nessuno                                                                                                               | L'inoltro mirato richiede in seguito nuovi tipi di frame. Il trasferimento di file e le clip vocali inondano la rete con ogni blocco                |

**Raccomandazione con motivazione:** A. La regola dei Relay è piccola e senza stato: un confronto del proprio hash con una posizione nel percorso. Se si trova in ogni nodo fin dall'inizio, il lato mittente può crescere in seguito senza che un Relay abbia bisogno di un aggiornamento. Lo stesso vale per HN: se i Relay lo inviano fin dall'inizio, la tabella come fonte dei percorsi può arrivare più tardi (4.10). B sarebbe migliore se la regola non fosse stata provata sul banco di prova prima della specifica.

**Limiti:**

- La bozza di 4.9 non è implementata e non è simulata. Il risparmio per messaggio non è calcolato.
- Il caso "Relay guasto" dipende dai segni di vita, che diventano più lenti con intervalli HEY più lunghi (decisione 7).
- La limitazione degli HEY toglie il quadro della rete oltre 2 Hop (decisione 6). La ricerca del percorso tramite il primo messaggio non ne ha bisogno, un successivo calcolo dei percorsi dalla tabella dei vicini sì.
- Con il bit l'intestazione cresce in media da 86 a 87 bit. I valori misurati del prototipo non lo includono.

**Basta una risposta breve, per esempio: "1 A, 2 A, 3 A, 4 A, 5 B, 6 B, 7 A, 8 A, 9 A, 10 A, 11 A, 12 A".**

## 8. Punti aperti

| Punto                                                                              | Perché conta                                                                                                                                                                           | Come chiarirlo                                                                                                                                                                                                                                           |
| ---------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Ricezione MC4 di un frame MC5 sulla versione più vecchia in uso sul campo          | È stato letto il codice di fork-dev, v4.40a e v4.35p. Rilascio dello slot del ring, statistiche e visualizzazione non sono verificati in aria. Sono letti solo i tag più vecchi citati | Immagini v4.40a, v4.35p e fork-dev, frame MC5 al gruppo 9999 con 2 dBm, solo nodi propri, trasmissione aperta sul ricevitore                                                                                                                             |
| Byte da 1 a 4 dell'intestazione MC5 contro gli ID MC4                              | Una coincidenza con l'ID di una trasmissione MC4 aperta ne ferma la ripetizione su v4.40a e precedenti. I byte da 1 a 4 portano bit di ID, di flag e di origine                        | Test su host: byte da 1 a 4 di tutti i frame MC5 della registrazione contro tutti gli ID MC4. Verificare anche la forma estesa e la copia MC5 dello stesso messaggio. Escludere le coincidenze dove il layout lo consente, altrimenti misurarne il tasso |
| Numeri di tipo del primo byte                                                      | Il POS del prototipo porta 0x21, il byte di posizione MC4                                                                                                                              | Assegnare i tipi in modo che nessun byte MC5 cada in `{0x21, 0x3A, 0x3C, 0x40, 0x41}`, vettore di test                                                                                                                                                   |
| Comportamento di server e web con nodi silenziosi                                  | Determina l'heartbeat POS più lungo e il massimo dell'HEY                                                                                                                              | Chiedere al gestore del server. È fuori da questo repository                                                                                                                                                                                             |
| Chiave per il rilevamento dei duplicati su entrambi i formati                      | Le due copie di un messaggio devono risultare una sola. Origine più 12 bit non è testata contro MC4                                                                                    | Test su host con frame MC4 e MC5 accoppiati, regola per i frame di controllo senza parte del nodo                                                                                                                                                        |
| Assegnazione dell'ID nel Gateway                                                   | Un Gateway con una sola copia non può fornire né l'ID MC4 né i nominativi del percorso. Due Gateway con copie diverse portano probabilmente a messaggi doppi sul server                | Stabilire una regola su quale ID il Gateway segnala, chiedere al gestore del server, test con frame accoppiati                                                                                                                                           |
| Effetto del limite sull'HEY sul Trickle                                            | Senza simulazione il guadagno reale con 2 Relay è tra 9,0 % e 22,4 %. Con nodi che usano entrambi i formati dipende dalla regola di conteggio                                          | Implementare la correzione del Trickle e misurare in rete o in una simulazione                                                                                                                                                                           |
| CR 4/5 e flag di capacità                                                          | Insieme decidono se la transizione costa 1,5 o vicino a 1,2 (05 §5)                                                                                                                    | Banco di prova: tasso di errore dei pacchetti con CR 4/5 su collegamenti deboli                                                                                                                                                                          |
| Flash, RAM e CPU su ESP32 e nRF52                                                  | Il requisito che il codec entri nei nodi più piccoli (Q7 in 00) non è dimostrato                                                                                                       | Implementare il codec in C, confronto delle dimensioni con un'esecuzione di `pio`                                                                                                                                                                        |
| Taglio netto con nuovo sync word                                                   | Un operatore raccomanda nel test sul campo un taglio netto con un nuovo sync word. I nodi con una parola diversa non si sentono più. Questo escluderebbe la transizione                | Decisione dei maintainer. La decisione del 29.11.2026 prevede due formati in successione                                                                                                                                                                 |
| Memorizzazione di hardware e firmware per nominativo                               | Il Gateway ha bisogno di entrambi per UDP e JSON, senza che ogni Frame li porti                                                                                                        | La tabella dei vicini memorizza entrambi dall'HEY (`nbrNoteFw`, `src/lora_functions.cpp:1299`, `:1584`), test                                                                                                                                            |
| Sicurezza tramite firma digitale o HMAC                                            | È fuori da questo studio. Il formato deve lasciare spazio. Le radiocomunicazioni di emergenza richiedono un mittente verificabile, una firma digitale è di 64 byte grezzi (4.7)        | Fissare nella specifica tipi e flag riservati, prevedere un campo firma per testo e trasferimento                                                                                                                                                        |
| Ricalcolare il mittente in chiaro nel prototipo                                    | Tutti i valori misurati valgono per il mittente in base 37. Il costo del testo in chiaro è solo stimato (4.3)                                                                          | Estendere `structure.py` con testo in chiaro più byte SSID, misurare di nuovo V5 e V6 sulla registrazione, verificare i byte da 1 a 4 contro gli ID MC4                                                                                                  |
| Modem a doppia velocità e MC5                                                      | Una seconda velocità cambia identificativo, coesistenza e rollout. Le esperienze di OE1KFR sono disponibili solo a voce (4.8)                                                          | Raccogliere i risultati di OE1KFR, stabilire l'identificativo nel primo byte e il comportamento dei nodi MC4                                                                                                                                             |
| Effetto della correzione del sync word sul campo                                   | Meno errori CRC e meno frame non decodificati sono attesi, non misurati (4.8)                                                                                                          | Confrontare la registrazione prima e dopo la prossima release ufficiale, contare errori CRC e frame non decodificati per scheda                                                                                                                          |
| Rete backbone                                                                      | Più modem, hardware proprio e una frequenza propria sono aperti. Fase iniziale (4.8)                                                                                                   | Descrivere obiettivo e topologia, poi riservare nella specifica tipi e regola di inoltro                                                                                                                                                                 |
| Codec vocale e tempo di trasmissione per clip                                      | Codec2 su EU8 e Opus su una corsia veloce sono fissati, la lunghezza massima di una clip e il suo budget di tempo di trasmissione no (4.7)                                             | Chiarire la lunghezza della clip con IK5XMK e l'app, specificare l'identificativo del codec nei metadati del trasferimento, calcolare il budget sulla registrazione                                                                                      |
| Specificare il trasferimento di file                                               | Desiderato per testo, piccole immagini e brevi clip vocali. Formato, budget di tempo di trasmissione, priorità, conferma e ruolo del server sono aperti (4.7)                          | Raccogliere i requisiti di IK5XMK dall'issue #1344, riservare un tipo di Frame, calcolare budget e conferma cumulativa sulla registrazione                                                                                                               |
| Inoltro mirato: durata di validità, blocco e dimensione della tabella dei percorsi | Un percorso vecchio costa un tempo di attesa di 40 s, un valore troppo breve fa scattare un flooding inutile. La tabella richiede circa 24 byte per partner (4.9)                      | Calcolare per quanto tempo i percorsi restano uguali nella registrazione, dai percorsi di messaggi ripetuti tra le stesse stazioni                                                                                                                       |
| Inoltro mirato: risparmio per messaggio                                            | Flooding contro inoltro mirato non è calcolato, la registrazione sente solo una parte delle copie (4.9)                                                                                | Ricalcolare flooding e percorso sul grafo delle tratte dell'Appendice F, poi banco di prova con tre nodi in fila                                                                                                                                         |
| Inoltro mirato: destinazione dietro un Gateway                                     | Il server sceglie il Gateway per stazione in base all'ultima copia caricata, per gli HEY anche in base alle copie dei Relay. Un Gateway lontano rende inutile il percorso mirato (4.9) | Con il gestore del server: scegliere il Gateway con il minor numero di Hop in una finestra temporale. Stabilire nella specifica l'ACK del Gateway con percorso                                                                                           |
| Rapporto HN in MC5                                                                 | MC5 conosce solo H e HG. Senza HN mancano le prove nella direzione di trasmissione, e oggi Relay e Gateway non segnalano affatto chi sentono (4.5)                                     | Proposta in 4.10: tipo di HEY a 2 bit, voci come hash, SNR e bit di collisione, regola di trasmissione per tutti i nodi. Decisione 12, layout dei bit nella specifica                                                                                    |
| Tabella locale: beneficio e soglie                                                 | Quanti messaggi personali vadano a destinazioni fino a 3 Hop, e quale margine di SNR regga un percorso dalla tabella, non è analizzato (4.10)                                          | Registrazione: analizzare mittente e destinazione rispetto al numero di Hop. Banco di prova: percorso dalla tabella con tre nodi in fila contro flooding                                                                                                 |
| Casella postale sul server                                                         | I messaggi personali verso stazioni rimaste silenziose per 135 min o il cui Gateway non è connesso oggi vanno persi. Una casella postale per 7 giorni è una proposta (4.9)             | Con il gestore del server: collocazione, limiti, marca temporale nel testo. Test di regressione: una stazione rimasta silenziosa riceve il messaggio quando viene sentita di nuovo                                                                       |
| Inoltro mirato: Salt e segnalazione di collisione                                  | Larghezza del valore di Salt, posizione nell'HEY e forma della segnalazione di collisione sono solo abbozzate (4.9)                                                                    | Test su host: contare le collisioni nel raggio di 2 Hop sul grafo delle tratte dell'Appendice F, con e senza Salt. Stabilire il layout dei bit nella specifica                                                                                           |
| Inoltro mirato: secondo tentativo mirato                                           | Un secondo tentativo prima del flooding conviene solo con un alto tasso di perdita per Hop (4.9)                                                                                       | Misurare il tasso di perdita per Hop sul banco di prova con tre nodi in fila, poi stabilire la regola                                                                                                                                                    |
| Inoltro mirato: scelta del percorso                                                | B prende il percorso della prima copia, è il più veloce, non per forza il migliore (4.9)                                                                                               | Confrontare sul grafo delle tratte: prima copia contro percorso più corto contro anello debole migliore                                                                                                                                                  |
| Inoltro mirato: rilevamento di un Relay morto                                      | I segni di vita rilevano un guasto solo dopo molti minuti. L'eco non serve, 37-43 % (4.9)                                                                                              | Stabilire la soglia dalla tabella dei vicini, misurare sul banco di prova quanto spesso interviene il salvataggio da parte del Relay                                                                                                                     |
| Inoltro mirato: flooding risparmiati                                               | L'obiettivo è porre fine a quasi tutti i flooding dei messaggi personali. La quota non è calcolata (4.9)                                                                               | Contare sulla registrazione quanti messaggi personali sono andati a partner con cui nelle ore precedenti c'era già stato uno scambio confermato                                                                                                          |
| Profilo a banda larga contro i disturbatori                                        | Che SF10 a 250 kHz soffra meno di SF7 a 62,5 kHz per i sensori LoRa a banda stretta è un'ipotesi (7.11 nell'originale tedesco)                                                         | Banco: tasso di errore dei pacchetti di entrambi i profili con un trasmettitore LoRa a banda stretta nel canale, 2 dBm                                                                                                                                   |
| Rapporto di carico dei nodi                                                        | Ampiezze dei campi, periodo e la modifica a server e mappa sono aperti (4.11)                                                                                                          | Layout dei bit nella specifica, campo nei formati UDP e INTERLINK da concordare con il gestore del server e con la mappa                                                                                                                                 |

## 9. Limiti dello studio

**Può costare un nodo funzionante o la rete:**

- Un frame MC5 i cui byte da 1 a 4 coincidono con l'ID di una trasmissione MC4 aperta ne ferma la ripetizione su tutte le versioni ufficiali fino a v4.40a. Non verificato sul banco di prova.
- Il limite sull'HEY funziona solo se ogni Relay sul percorso è aggiornato. Un Relay vecchio mantiene il comportamento di oggi.
- Senza la correzione del Trickle un limite a 3 Relay può aumentare il carico (11,6 % risparmiato, 24,1 % aggiunto, 06b §6).
- Il server mostra probabilmente lo stesso messaggio due volte se due Gateway segnalano copie diverse. Ipotesi, server non leggibile.

**Non sul dispositivo e non sul banco di prova:**

- Il codec gira solo in Python. Flash, RAM e CPU non sono misurati.
- La ricezione MC4 di MC5 è letta nel codice di fork-dev, v4.40a e v4.35p, non verificata in aria. I tag più vecchi di v4.35a e i tag intermedi non citati non sono letti. I punti tra la ricezione e `decodeAPRS` non sono verificati singolarmente.
- CR 4/5 è un numero da formula. Il tasso di errore dei pacchetti su collegamenti deboli non è misurato.

**Modello invece di misura:**

- Le leve sui Frame sono calcolate sulla registrazione, non simulate. Un'introduzione parziale risparmia proporzionalmente meno. I carichi sono limiti inferiori.
- I valori senza compressione del testo sono una stima propria. 06 e 06b calcolano a partire da 0,5274.
- Gli eventi ascoltati contano ogni trasmissione una volta per flusso di registrazione. I pesi coincidono entro pochi punti con trasmissioni distinte e con le trasmissioni proprie dei nodi di registrazione (06b §6).
- La registrazione è ciò che i nostri ricevitori hanno sentito, mancano le trasmissioni senza ascoltatori. Il flusso più grande è il 20 % della registrazione. Le versioni firmware sono miste, quale versione ha trasmesso un frame non vi è indicato.
- Il risparmio del modello di testo è testato su mittenti che non erano nell'addestramento. Un modello addestrato su testo pubblico comprime probabilmente un po' meno.

**Comportamento accettato:**

- L'obiettivo del 40 % resta mancato secondo la misura di oggi.
- La conferma è associata solo tramite 16 bit di hash del mittente e 12 bit di contatore. L'identificativo del Gateway non è in aria, come oggi.

## Approfondimento tecnico per sviluppatori

<details>
<summary>Layout dei bit, hash, calcolo di esempio, formula del tempo di trasmissione, derivazioni</summary>

### A. Intestazione e tipi nel prototipo

Il prototipo è `tools/lora_corpus/encoders/structure.py`. È stato misurato negli stadi da V0 a V6: V5 è il formato senza compressione del testo, V6 la aggiunge (05 §2). Le larghezze valgono per V6, le deviazioni della raccomandazione sono indicate accanto.

| Campo           | Bit          | Valore                                                                                                                                                                            |
| --------------- | ------------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Versione        | 3            | 1                                                                                                                                                                                 |
| Tipo            | 5            | 0 TXT, 1 POS, 2 HEY, 3 altro `@`, 4 ACK di testo, 5 ACK, 6 ACK esteso                                                                                                             |
| ID esteso       | 1            | 0: contatore 10 bit più 2 bit di ripetizione. 1: 32 bit                                                                                                                           |
| ID              | 12 o 32      | Contatore da 0 a 999                                                                                                                                                              |
| Flag            | 4            | Server, Track, Mesh, App offline                                                                                                                                                  |
| Hop             | 3            | Da 0 a 7, valori maggiori passano come inoltro trasparente                                                                                                                        |
| Numero di Relay | 4            | Da 0 a 15                                                                                                                                                                         |
| Origine         | 40           | Escape 1, base 37 per 32, SSID 7 (127 per nessuno). Escape: 1 più 5 bit di lunghezza più 8 per carattere. Secondo il requisito in 4.3 sostituito da testo in chiaro più byte SSID |
| Hash del Relay  | 16 per Relay | FNV-1a 32 bit, ripiegato a 16 bit con XOR                                                                                                                                         |

- **Intestazione:** 8 + 13 + 7 + 4 + 40 = 72 bit, quindi 9 byte, più 2 byte per Relay. Con mittente in chiaro secondo 4.3: 8 + 8n + 8 + 13 + 7 + 4 bit, con n = 6 quindi 88 bit, in media 86 bit.
- **Primo byte:** 0x20 più il numero di tipo dà da 0x20 a 0x26. Solo 0x21 per POS collide con MC4. I numeri di tipo devono essere riassegnati, per esempio POS a 7.
- **Byte da 1 a 4:** nel prototipo vale: il byte 0 è esattamente versione e tipo, quindi essi portano l'intero ID: 13 bit nella forma breve, nella forma estesa il bit di estensione e 31 bit dell'ID MC4 completo, nell'ACK esteso 3 bit di Hop e 29 bit di ID (`tools/lora_corpus/encoders/structure.py:656-660`). Il caso sistematico è la copia MC5 dello stesso messaggio, la cui copia MC4 è ancora aperta in un Relay con v4.40a o precedente. La specifica deve escludere le coincidenze o documentarne il tasso (sezione 3.3). Con mittente in chiaro secondo 4.3 lì si trovano i primi quattro caratteri del nominativo, il caso sistematico decade.
- **Alternativa:** byte non stampabili sotto 0x20 come identificativo (04 §9.3 A). Entrambe sono una questione di specifica.
- **Base 37:** alfabeto NUL, da 0 a 9, da A a Z. Sei caratteri danno 37 alla 6 = 2.565.726.409, che entra in 32 bit.
- **Hash:** `h = fnv1a32(Rufzeichen)`, `h16 = (h >> 16) ^ (h & 0xFFFF)`.

### B. Corpo per tipo

| Tipo         | Campo                                   | Bit                             | Contenuto                                                                       |
| ------------ | --------------------------------------- | ------------------------------- | ------------------------------------------------------------------------------- |
| TXT          | Tipo di destinazione                    | 2                               | 0 broadcast, 1 gruppo più 17 bit, 2 nominativo più 40 bit, 3 ASCII più 5 più 8n |
| TXT          | `{NNN` derivato                         | 1, solo tipo di destinazione 2  | 1: suffisso uguale al contatore, omesso                                         |
| TXT          | Tipo di testo, poi testo                | 1 solo con codec, poi il resto  | 0 chat, 1 testo di controllo. Testo come UTF-8, lunghezza dall'header PHY       |
| ACK di testo | Tipo di destinazione, ack o rej, numero | 2 più destinazione più 1 più 10 | Numero da 0 a 999                                                               |
| POS          | Destinazione                            | 1 più opzionale 5 più 8n        | 0 broadcast                                                                     |
| POS          | Forma                                   | 1                               | 1 tipizzata, 0 testo grezzo                                                     |
| POS          | Latitudine, longitudine                 | 22 e 23 nel prototipo           | Raccomandazione 21 e 22                                                         |
| POS          | Simbolo                                 | 1 o 17                          | 0: `/` e `#`, altrimenti 1 più 8 più 8                                          |
| POS          | Lunghezze                               | 5 e 5                           | Commento, nome più 1                                                            |
| POS          | Bitmap di presenza                      | 17                              | un bit per campo di coda                                                        |
| POS          | Campi di coda                           | secondo la bitmap               | vedi tabella C                                                                  |
| POS          | Commento, nome                          | Byte                            | UTF-8                                                                           |
| HEY          | H o HG                                  | 1                               | 1 per Gateway                                                                   |
| HEY          | Dati del dispositivo                    | 24                              | HW 8, FW 8, sottoversione 8                                                     |
| HEY          | Forma                                   | 1                               | 1 tipizzata                                                                     |
| HEY          | Numero di vicini                        | 1 più 7                         | opzionale                                                                       |
| HEY          | Numero di rapporti                      | 4                               | Da 0 a 15                                                                       |
| HEY          | Rapporto                                | 1 più 7 più 8 più 6             | Bit di presenza e numero, RSSI 8, SNR più 32 in 6. 22 bit, senza numero 15 bit  |
| ACK          | Byte di tipo, Hop, hash, contatore      | 8, 3, 16, 12                    | 39 bit, 5 byte                                                                  |
| ACK esteso   | Byte di tipo, Hop, ID                   | 8, 3, 32                        | 43 bit, 6 byte                                                                  |

- **HEY senza Relay:** 72 + 1 + 24 + 1 + 1 + 7 + 4 = 110 bit, 14 byte. Misurati 14,03 byte (05a §5.5).
- **HEY per Relay:** 16 bit di hash più 22 bit di rapporto = 38 bit, 4,75 byte. Misurati 4,72 byte e 37,7 ms contro 18,35 byte e 163,7 ms con MC4 (05a §5.5).
- **Tipo di testo:** il bit per chat o testo di controllo esiste solo nel prototipo con codec. Per MC5.1 il formato ha bisogno di un bit riservato (decisione 5).

### C. Campi POS tipizzati

- **Chiave e larghezza in bit:** B batteria 7, A altitudine in piedi 16, N numero di vicini 7, P pressione 14, H umidità 10, T e O temperature 12 ciascuna, F altitudine barometrica 14, Q QNH 14, G gas 16, C CO2 16, U tensione 14, I corrente 12.
- **Offset e campi speciali:** temperature più 400, altitudine barometrica più 500, corrente più 2048, tutti gli altri 0. R lista dei gruppi 3 bit più 17 bit per gruppo, V versione 2 bit, D bit MCP 8 bit, Y solo bit di presenza.
- **Ordine:** l'ordine di output dell'encoder MC4 `BANPHTOFQGCRVUIDY`. Tutti i valori sono griglie decimali esatte dei valori MC4 stampati.

### D. Calcolo di esempio per un frame di chat

Inventato, con il proprio nominativo segnaposto DK5EN-12, gruppo 9999 e 43 byte di testo, la mediana del payload di chat (00 §2). Tempo di trasmissione con la formula di 01 §6, SF11, BW 250 kHz, CR 4/6, preambolo 8.

| Caso                  | MC4 byte | MC4 ms | MC5 byte | MC5 ms | MC5 rispetto a MC4 |
| --------------------- | -------: | -----: | -------: | -----: | -----------------: |
| Diretto, nessun Relay |       72 |  854,0 |       55 |  657,4 |              0,770 |
| Un Relay              |       81 |  903,2 |       57 |  706,6 |              0,782 |

- **Calcolo MC4:** 17 fissi + 8 origine + 4 destinazione + 43 testo = 72 byte. Ogni Relay aggiunge `,CALL` con 9 byte.
- **Calcolo MC5:** 72 + 2 + 17 = 91 bit, quindi 12 byte, più 43 byte di testo = 55 byte. Ogni Relay aggiunge 16 bit.
- **Conclusione:** nella chat domina il testo. La media della registrazione 0,71 senza codec deriva da testi più lunghi, in media 50 byte, e in media 2,2 Relay (05a §4, §5.3). È una media ponderata, non un valore per frame.

### E. Tempo di trasmissione e rapporti

- **Formula:** Tsym = 2 alla SF diviso BW = 8,192 ms. Npay = 8 + max(ceil((8 PL − 4 SF + 28 + 16) / (4 SF)) per 6, 0), PL è la lunghezza del frame in byte. Tempo di trasmissione = (8 + 4,25) per Tsym + Npay per Tsym.
- **Gradini:** il tempo di trasmissione sale a salti di 6 simboli (49,2 ms) ogni 5,5 byte. In media un byte costa 8,85 ms (01 §6).
- **Minimo:** un frame vuoto costa 166 ms. 3, 4 e 5 byte sono tutti 215,0 ms, 6 byte 264,2 ms.
- **Carico di transizione:** somma del tempo di trasmissione MC4 e MC5, divisa per il tempo di trasmissione odierno di MC4. Senza risparmio 2,0. Senza compressione del testo 1 + 0,555 = 1,555, con 1 + 0,5274 = 1,5274.
- **Due misure:** il rapporto MC5 rispetto a MC4 misura il formato, il carico di transizione misura il numero di frame. Una leva su entrambi i formati cambia appena il rapporto e conta solo contro il carico di transizione.
- **Break-even:** durante la transizione MC5 costa ogni mese 0,555 del carico odierno in più, dopo risparmia 0,445 al mese. Con compressione del testo sono 0,527 e 0,473.
- **Calcolo:** per T mesi di transizione sono, senza compressione del testo, 0,555 per T diviso 0,445, quindi 1,247 per T mesi: 15,0 con 12 e 22,4 con 18. Con compressione del testo 1,116 per T: 13,4 e 20,1. Calcolo proprio senza leve sui Frame, ipotizzando lo stesso volume di traffico.

</details>

---

Documento del fork, non il firmware MeshCom ufficiale. Torna alla [panoramica](README.md).
