# Réseau, passerelle et gestion à distance

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · État au 31 décembre 2026 · Firmware 4.41a (`dev`)

Compléments au [chapitre 5, Réseau, passerelle et HAMNET](../USER_MANUAL.md#5-réseau-passerelle-et-hamnet).

## Quand une passerelle est-elle considérée comme connectée ?

Ce qui s'appelle ailleurs iGate est la passerelle (gateway) dans MeshCom. Elle n'est considérée comme connectée que si une réponse du serveur est arrivée au cours des 65 dernières secondes. Une adresse IP seule ne suffit pas ([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329)). `--info` et la page Info indiquent dans la ligne `Server:` la voie utilisée (Internet ou HAMNET) et si le serveur répond.

Si le serveur tombe en panne, voici ce qui se passe :

| Après | Réaction |
| --- | --- |
| 65 s | La passerelle signale son retrait à ses voisins et continue de fonctionner comme un nœud normal ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| 3 minutes | Elle rouvre la connexion avec un autre port local, puis encore après 6, 12 et 24 minutes supplémentaires, ensuite toutes les 30 minutes ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| jusqu'à 20 minutes | Les messages texte sont retenus et envoyés une fois après le retour du serveur ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)). |

Le changement de port aide face aux routeurs qui conservent une association NAT morte après une panne. Pour cela, l'UDP sortant vers le port 1990 du serveur doit être autorisé depuis n'importe quel port local. Les positions, les mesures, les accusés de réception et les commandes de gestion à distance ne sont pas retenus. Le tampon est petit : environ 10 messages sur les cartes ESP32 plus anciennes, à peu près six fois plus sur les ESP32-S3 et le RAK4631. Lorsqu'il est plein, les plus anciens sont abandonnés.

## Le serveur ne répond pas

**Si la ligne `Server:` n'indique aucune réponse (`no response`) pendant plus de 65 secondes, la connexion au serveur est interrompue.** La radio et le réseau maillé continuent de fonctionner.

1. Si la ligne affiche `no IP address`, vérifiez d'abord le [Wi-Fi](#le-wi-fi-ne-se-connecte-pas) ou l'Ethernet.
2. Vérifiez votre propre accès Internet ou HAMNET, par exemple avec un autre appareil sur le même réseau.
3. Regardez dans le [tableau de bord MeshCom](https://meshcom.oevsv.at) si d'autres passerelles du même serveur y apparaissent encore. Si elles manquent aussi, le défaut se trouve probablement du côté du serveur.

Le nœud continue d'essayer tout seul, mais ne passe jamais de lui-même à un autre serveur.

## Mode réseau

| Commande | Voie vers le serveur |
| --- | --- |
| `--setnet auto` | HAMNET si sa propre adresse est 44.x.x.x, sinon Internet |
| `--setnet hamnet` | toujours HAMNET |
| `--setnet inet` | toujours Internet |

Après chacune de ces commandes, le nœud redémarre, sauf le T-Deck et le T-Deck Plus. Si un serveur n'a pas d'adresse dans le réseau choisi, le nœud en prend une autre : `IT` et `SP` passent toujours par Internet, `HC` devient `DL` sur Internet, `DL` devient `HC` dans HAMNET.

`--sethamnet` et `--setinet` sont les anciens noms de `--setnet hamnet` et `--setnet inet` et fonctionnent de la même façon ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)). Dans la version `v4.41a.12.24`, le serveur `PA` n'est joignable qu'avec `--setnet hamnet` ; les firmwares plus récents connaissent aussi son adresse pour Internet. Avec une adresse IP fixe sur le RAK4631, `--setowndns` a un effet depuis [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316).

## Wi-Fi

- **Wi-Fi ouvert :** `--setssid <Name>`, `--setpwd none`, puis `--reboot`.
- **Surveillance :** Le nœud vérifie toutes les 30 secondes si le routeur répond. Sinon, il se reconnecte, redémarre plus tard le réseau et finalement lui-même ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- **Nom dans le routeur :** Le nœud s'annonce avec son indicatif ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157)).
- **MTU :** 1280 par défaut. Ne modifiez `--mtu` que si des pages restent bloquées dans un tunnel ou dans HAMNET ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)).
- **Puissance d'émission Wi-Fi :** `--wifitxpower 2-20`, 15 dBm par défaut ([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355)).

### Le Wi-Fi ne se connecte pas

**Le plus souvent, le nom du réseau ou le mot de passe est faux, ou le routeur ne convient pas au nœud.**

- Les cartes ESP32 n'utilisent que le 2,4 GHz, pas le 5 GHz.
- Un routeur réglé sur « WPA3 only » (WPA3 seul) ou avec PMF obligatoire (protected management frames, trames de gestion protégées) n'accepte pas le nœud. Réglez WPA2 ou le mode mixte WPA2/WPA3.
- Réglez de nouveau `--setssid` et `--setpwd`, tous les deux, et attendez le [redémarrage](02-console-clock-settings.md#comportement-de-la-console). Les majuscules et les minuscules comptent.
- Sans indicatif ou après `--wifiap on`, le nœud ouvre son propre Wi-Fi au lieu de se connecter au routeur. `--wifiap off` y met fin, `--wifi on` réactive un Wi-Fi désactivé.
- Adresse IP, mais pas de page web : réglez `--webserver on` ; `--wifiset` affiche l'adresse.
- L'ouverture par un nom DNS renvoie « 403 » : les versions 4.40a.10.28 à 4.40a.12.02 refusent certains noms. Faites la mise à jour.

## Interface web

- **Connexion :** Le mot de passe ne circule pas en clair sur le réseau. Cinq échecs en une minute bloquent la connexion pendant 60 secondes ; après 4 heures sans accès, la session se termine ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
- **Sans `--webpwd`**, n'importe qui sur le réseau local peut modifier les réglages. Une page web tierce le peut aussi, à travers le navigateur d'un utilisateur du réseau local ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Définissez donc toujours un mot de passe.
- **Page Pins :** affiche l'affectation de toutes les broches et attribue les capteurs ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- **Apparence :** mode clair et mode sombre sur toutes les pages ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).

## Console réseau

`--netconsole on` ouvre la console sur TCP 2323 sur les cartes ESP32. Définissez d'abord `--passwd` : sans ce mot de passe, n'importe qui sur le réseau a un accès complet sans s'identifier. Avec un mot de passe, le nœud exige une identification au cours de laquelle le mot de passe lui-même n'est pas transmis ; un simple telnet ne suffit alors plus. Le programme nécessaire se trouve dans le dépôt :

```
python3 tools/hmac_connect.py <IP address> --ask
```

Seule l'identification est protégée, le reste du trafic circule en clair. Une nouvelle connexion reprend une ancienne session bloquée ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)).

## AppLink : l'application par le réseau local

```
--passwd <password>
--applink on
```

**Dans l'application** (4.31 ou plus récente, firmware v4.41a ou plus récent ; nœud et téléphone sur le même réseau) :

1. Connectez-vous par Bluetooth, saisissez le Wi-Fi dans les réglages du nœud et ouvrez l'onglet « Connect ».
2. Dans l'encadré « Use over LAN », saisissez le mot de passe du nœud. Si le nœud n'en a pas encore, l'application définit celui-ci.
3. Touchez « Use over LAN ». L'application active AppLink et passe au Wi-Fi.

Ensuite, choisissez « LAN » au lieu de « Bluetooth » en haut de l'onglet. Une seule application peut être connectée à la fois.

Sans `--passwd`, AppLink reste arrêté ; `--applink` signale alors `no password` ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)). Les nœuds ESP32 apparaissent d'eux-mêmes dans la recherche réseau de l'application. En cas de problème de connexion, `--applinkdebug on` en indique la raison sur la console USB. Sur le RAK4631, AppLink et l'UDP externe s'excluent mutuellement : avant d'activer l'un, désactivez l'autre avec `--extudp off` ou `--applink off`.

## UDP externe

Des programmes du réseau local échangent des messages JSON avec le nœud par le port 1799. Sur les cartes ESP32 et sur le RAK4631 avec Ethernet, cela se configure en deux étapes :

```
--extudpip <adresse IP de l'ordinateur où tourne le programme>
--extudp on
```

- Saisissez l'adresse de l'ordinateur sur lequel tourne par exemple MeshDash ou WebDesk, pas celle du nœud.
- Il y a exactement une destination.
- Un message envoyé peut compter au plus 150 octets, le destinataire (indicatif ou groupe) au plus 9 caractères.
- Si deux de vos nœuds s'entendent par radio, il suffit le plus souvent de régler la destination sur l'un d'eux : il transmet aussi ce qu'il entend de l'autre.

Exemples :

- Injecter des mesures : [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md). Si le nœud a un BME280, BMP280, BMP390, AHT20 ou SHT21 activé et détecté, il refuse toutes les valeurs externes. Les BME680, CCS811, DS18B20 et DHT ne bloquent pas : les valeurs propres et injectées s'écrasent alors mutuellement. Dans ce cas, n'injectez rien que le capteur mesure lui-même ([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063)).
- Envoyer des messages. Depuis [#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244), ils apparaissent aussi dans le chat web du nœud.
- Interroger l'état de remise : [ack-status-extudp.html](../../../ack-status-extudp.html).

**Plus de données depuis la mise à jour ?** Depuis v4.41a, le nœud refuse volontairement les adresses de diffusion (broadcast) comme `255.255.255.255` ou `192.168.1.255` ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Une adresse enregistrée auparavant ne fonctionne plus non plus : saisissez l'adresse de l'ordinateur.

- Raison : beaucoup de nœuds envoyaient ainsi à tout le réseau tout ce qu'ils entendaient, ce qui provoquait des boucles.
- Les adresses multicast, `0.0.0.0` et l'adresse du nœud lui-même sont aussi refusées.
- Attribuez à l'ordinateur une adresse fixe dans le routeur, pour que la destination reste juste.

Sur ESP32, la destination peut être un nom.

## KISS

KISS par TCP 8001 relie des programmes APRS et packet ([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151)).

- `--kiss tx on` autorise le programme à émettre. Le nœud le freine pour qu'il n'occupe pas le réseau ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- `--kiss auth on` exige que `--passwd` soit défini.
- Détails : [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md).

## Gestion à distance par radio

**Préparez d'abord le nœud cible tant que vous y avez encore accès, puis commandez-le depuis l'interface web de votre propre nœud.** La cible n'a pas besoin de Wi-Fi pour cela et peut aussi être une carte nRF52 comme le T114.

1. Sur le nœud cible, entrez par USB ou par l'application :

```
--passwd <password>
--remotemgmt on
```

2. Sur votre propre nœud (ESP32 ou RAK4631 avec Ethernet), ouvrez la page « Remote ».
3. Sous « Choose a node » (choisir un nœud), saisissez l'indicatif et le mot de passe de la cible. « Remember » enregistre les deux, pour trois nœuds au maximum ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
4. Appuyez d'abord sur « Refresh status ». Si une réponse arrive, le mot de passe et la liaison radio sont bons. Si la cible signale que les compteurs ne concordent pas, « Re-sync counter » aide.
5. Choisissez une commande et attendez la réponse. Laissez au moins 10 secondes entre deux commandes.

Par radio, vous ne pouvez pas changer le mot de passe, ni mettre à jour le firmware des cartes nRF52. Une cible ESP32 ne peut se mettre à jour que si elle a son propre accès à Internet.

| Groupe | Possible |
| --- | --- |
| Actions | redémarrage, état, envoyer la position ou le suivi |
| Commutation | GPS, suivi, écran, LED, passerelle, maillage, sortie relais et broches libres |
| Réglage | puissance d'émission, nom, texte APRS, position, liste de blocage, mise à jour |
| Lecture | radio, capteurs, file d'attente, boîte aux lettres, stations entendues, réseau |

- Les commandes sont signées et protégées contre le rejeu, mais leur contenu est lisible par tous. Cela correspond aux règles du service d'amateur.
- `--rmstrictsecurity on` est une protection supplémentaire facultative, désactivée par défaut. Elle bloque un expéditeur pendant 5 minutes après trois commandes refusées.
- Si vous désactivez la passerelle d'un nœud distant, vous ne pouvez ensuite plus le joindre que par radio.

---

← [Radio, maillage et voisinage](04-radio-and-mesh.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Position, GPS et mode suivi](06-position-gps-track.md) →
