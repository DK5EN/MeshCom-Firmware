# Rete, gateway e gestione remota

[← Manuale utente](../USER_MANUAL.md) · [Tutti i capitoli di approfondimento](README.md) · Aggiornato al: 31 dicembre 2026 · Firmware 4.41a (`dev`)

Altri dettagli sul [capitolo 5, Rete, gateway e HAMNET](../USER_MANUAL.md#5-rete-gateway-e-hamnet).

## Quando un gateway risulta connesso?

Quello che altrove si chiama iGate, in MeshCom è il gateway. Risulta connesso solo se negli ultimi 65 secondi è arrivata una risposta dal server. Un indirizzo IP da solo non basta ([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329)). `--info` e la pagina Info mostrano nella riga `Server:` il percorso (Internet o HAMNET) e se il server risponde.

Se il server si guasta, succede questo:

| Dopo | Reazione |
| --- | --- |
| 65 s | Il gateway si congeda dai suoi vicini e continua a lavorare come nodo normale ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| 3 minuti | Riapre la connessione con un'altra porta locale, poi di nuovo dopo altri 6, 12 e 24 minuti, in seguito ogni 30 minuti ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| fino a 20 minuti | I messaggi di testo vengono trattenuti e inviati una volta quando il server è tornato ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)). |

Il cambio di porta aiuta con i router che dopo un guasto mantengono un'associazione NAT morta. Per questo l'UDP in uscita verso la porta 1990 del server deve essere ammesso da qualsiasi porta locale. Posizioni, valori misurati, conferme di consegna e comandi di gestione remota non vengono trattenuti. Il buffer è piccolo: circa 10 messaggi sulle schede ESP32 più vecchie, circa sei volte tanto su ESP32-S3 e RAK4631. Quando è pieno, si perdono i più vecchi.

## Il server non risponde

**Se la riga `Server:` non mostra risposta (`no response`) per più di 65 secondi, la connessione al server è interrotta.** Radio e mesh continuano a funzionare.

1. Se la riga mostra `no IP address`, controlla prima il [WiFi](#il-wifi-non-si-collega) o Ethernet.
2. Controlla il tuo Internet o HAMNET, per esempio con un altro dispositivo nella stessa rete.
3. Guarda nella [dashboard MeshCom](https://meshcom.oevsv.at) se compaiono ancora altri gateway dello stesso server. Se mancano anche quelli, il guasto è probabilmente del server.

Il nodo continua a riprovare da solo, ma non passa mai di sua iniziativa a un altro server.

## Modalità di rete

| Comando | Percorso verso il server |
| --- | --- |
| `--setnet auto` | HAMNET se il proprio indirizzo è 44.x.x.x, altrimenti Internet |
| `--setnet hamnet` | sempre HAMNET |
| `--setnet inet` | sempre Internet |

Dopo ciascuno di questi comandi il nodo si riavvia, tranne T-Deck e T-Deck Plus. Se un server non ha un indirizzo nella rete scelta, il nodo ne prende un altro: `IT` e `SP` passano sempre per Internet, `HC` su Internet diventa `DL`, `DL` in HAMNET diventa `HC`.

`--sethamnet` e `--setinet` sono i vecchi nomi di `--setnet hamnet` e `--setnet inet` e funzionano allo stesso modo ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)). Nella release `v4.41a.12.24` il server `PA` è raggiungibile solo con `--setnet hamnet`; il firmware più recente conosce anche il suo indirizzo per Internet. Con un indirizzo IP fisso sul RAK4631, `--setowndns` ha effetto dalla [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316).

## WiFi

- **WiFi aperto:** `--setssid <Name>`, `--setpwd none`, poi `--reboot`.
- **Sorveglianza:** Il nodo controlla ogni 30 secondi se il router risponde. Se non risponde, il nodo si ricollega, più tardi riavvia la rete e alla fine se stesso ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- **Nome nel router:** Il nodo si presenta con il suo nominativo ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157)).
- **MTU:** Predefinito 1280. Cambia `--mtu` solo se le pagine si bloccano in un tunnel o in HAMNET ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)).
- **Potenza di trasmissione WiFi:** `--wifitxpower 2-20`, predefinito 15 dBm ([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355)).

### Il WiFi non si collega

**Di solito è sbagliato il nome della rete o la password, oppure il router non va d'accordo con il nodo.**

- Le schede ESP32 possono usare solo i 2,4 GHz, non i 5 GHz.
- Un router impostato su "solo WPA3" o con PMF (protected management frames) obbligatorio non lascia entrare il nodo. Imposta WPA2 o la modalità mista WPA2/WPA3.
- Imposta di nuovo sia `--setssid` sia `--setpwd` e aspetta il [riavvio](02-console-clock-settings.md#come-si-comporta-la-console). Maiuscole e minuscole contano.
- Senza nominativo o dopo `--wifiap on` il nodo apre un proprio WiFi invece di collegarsi al router. `--wifiap off` lo chiude, `--wifi on` riattiva un WiFi disattivato.
- Indirizzo IP, ma nessuna pagina web: imposta `--webserver on`; `--wifiset` mostra l'indirizzo.
- Aprendo la pagina con un nome DNS compare "403": le versioni da 4.40a.10.28 a 4.40a.12.02 rifiutano alcuni nomi. Aggiorna.

## Interfaccia web

- **Accesso:** La password non attraversa la rete in chiaro. Cinque tentativi falliti in un minuto bloccano l'accesso per 60 secondi; dopo 4 ore senza accessi la sessione termina ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
- **Senza `--webpwd`** chiunque nella LAN può cambiare le impostazioni. Può farlo anche una pagina web di terzi attraverso il browser di un utente nella LAN ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Imposta quindi sempre una password.
- **Pagina Pins:** mostra l'assegnazione di tutti i pin e assegna i sensori ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- **Aspetto:** modalità chiara e scura su tutte le pagine ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).

## Console di rete

`--netconsole on` apre la console su TCP 2323 sulle schede ESP32. Imposta prima `--passwd`: senza questa password chiunque nella rete ha pieno accesso senza autenticarsi. Con una password il nodo richiede un'autenticazione in cui la password stessa non viene trasmessa; un semplice telnet allora non basta. Il programma adatto è nel repository:

```
python3 tools/hmac_connect.py <IP address> --ask
```

È protetta solo l'autenticazione, il resto del traffico viaggia in chiaro. Un nuovo accesso subentra a una vecchia sessione rimasta appesa ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)).

## AppLink: l'app via LAN

```
--passwd <password>
--applink on
```

**Nell'app** (4.31 o più recente, firmware v4.41a o più recente; nodo e telefono nella stessa rete):

1. Collegati via Bluetooth, inserisci il WiFi nelle impostazioni del nodo e apri il tab "Connect".
2. Nel riquadro "Use over LAN" inserisci la password del nodo. Se il nodo non ne ha ancora una, l'app imposta questa.
3. Tocca "Use over LAN". L'app attiva AppLink e passa al WiFi.

Da quel momento scegli "LAN" invece di "Bluetooth" in alto nel tab. Può essere collegata una sola app alla volta.

Senza `--passwd` AppLink resta fermo; `--applink` segnala allora `no password` ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)). I nodi ESP32 compaiono da soli nella ricerca LAN dell'app. In caso di problemi di accesso, `--applinkdebug on` mostra il motivo sulla console USB. Sul RAK4631 AppLink e UDP esterno si escludono a vicenda: prima di attivare uno, disattiva l'altro con `--extudp off` o `--applink off`.

## UDP esterno

I programmi nella LAN scambiano messaggi JSON con il nodo sulla porta 1799. Sulle schede ESP32 e sul RAK4631 con Ethernet si configura in due passi:

```
--extudpip <IP address of the computer running the program>
--extudp on
```

- Inserisci l'indirizzo del computer su cui gira per esempio MeshDash o WebDesk, non quello del nodo.
- C'è una sola destinazione.
- Un messaggio inviato può essere lungo al massimo 150 byte, la destinazione (nominativo o gruppo) al massimo 9 caratteri.
- Se due tuoi nodi si sentono via radio, di solito basta la destinazione su uno dei due: passa anche quello che sente dall'altro.

Esempi:

- Fornire valori misurati: [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md). Se il nodo ha un BME280, BMP280, BMP390, AHT20 o SHT21 attivato e riconosciuto, rifiuta tutti i valori esterni. BME680, CCS811, DS18B20 e DHT non bloccano: valori propri e valori forniti dall'esterno si sovrascrivono allora a vicenda. In questo caso non fornire nulla che il sensore misuri già da sé ([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063)).
- Inviare messaggi. Dalla [#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244) compaiono anche nella chat web del nodo.
- Chiedere lo stato di consegna: [ack-status-extudp.html](../../../ack-status-extudp.html).

**Nessun dato dopo l'aggiornamento?** Dalla v4.41a il nodo rifiuta di proposito gli indirizzi di broadcast come `255.255.255.255` o `192.168.1.255` ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Anche un indirizzo salvato in precedenza non funziona più: inserisci l'indirizzo del computer.

- Motivo: molti nodi mandavano in questo modo tutto ciò che sentivano all'intera rete, provocando dei loop.
- Vengono rifiutati anche gli indirizzi multicast, `0.0.0.0` e l'indirizzo del nodo stesso.
- Assegna al computer un indirizzo fisso nel router, così la destinazione resta quella giusta.

Su ESP32 la destinazione può essere un nome.

## KISS

KISS via TCP 8001 collega programmi APRS e packet ([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151)).

- `--kiss tx on` permette al programma di trasmettere. Il nodo ne limita le trasmissioni perché non occupi la rete ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- `--kiss auth on` richiede che sia impostato `--passwd`.
- Dettagli: [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md).

## Gestione remota via radio

**Prepara prima il nodo di destinazione, finché puoi ancora raggiungerlo, poi comandalo dall'interfaccia web del tuo nodo.** Per questo il nodo di destinazione non ha bisogno del WiFi e può essere anche una scheda nRF52 come il T114.

1. Sul nodo di destinazione inserisci via USB o dall'app:

```
--passwd <password>
--remotemgmt on
```

2. Sul tuo nodo (ESP32 o RAK4631 con Ethernet) apri la pagina "Remote".
3. In "Choose a node" (scegli un nodo) inserisci il nominativo e la password della destinazione. "Remember" (ricorda) conserva entrambi, per un massimo di tre nodi ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
4. Premi prima "Refresh status" (aggiorna stato). Se arriva una risposta, password e percorso radio sono a posto. Se la destinazione segnala che i contatori non corrispondono, aiuta "Re-sync counter" (risincronizza contatore).
5. Scegli un comando e aspetta la risposta. Lascia passare almeno 10 secondi tra due comandi.

Via radio non puoi cambiare la password né aggiornare il firmware delle schede nRF52. Una destinazione ESP32 può aggiornarsi solo se ha un proprio accesso a Internet.

| Gruppo | Possibile |
| --- | --- |
| Azioni | riavvio, stato, invio di posizione o track |
| Commutazione | GPS, track, display, LED, gateway, mesh, uscita relè e pin liberi |
| Impostazione | potenza di trasmissione, nome, testo APRS, posizione, elenco dei blocchi, aggiornamento |
| Lettura | radio, sensori, coda, casella, stazioni sentite, rete |

- I comandi sono firmati e protetti contro la ripetizione, ma il loro contenuto è leggibile da tutti. È in linea con le regole del servizio di radioamatore.
- `--rmstrictsecurity on` è una protezione aggiuntiva facoltativa, disattivata di fabbrica. Dopo tre comandi rifiutati blocca il mittente per 5 minuti.
- Se disattivi il gateway di un nodo remoto, poi puoi raggiungerlo solo via radio.

---

← [Radio, mesh e nodi vicini](04-radio-and-mesh.md) · [Manuale utente](../USER_MANUAL.md) · [Posizione, GPS e modalità track](06-position-gps-track.md) →
