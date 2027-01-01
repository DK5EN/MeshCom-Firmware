# Console, heure et réglages

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · état au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant le [chapitre 3, Première configuration](../USER_MANUAL.md#3-première-configuration).

## Comportement de la console

- **Redémarrage automatique :** après `--setcall`, `--setctry` et `--setnet`, le nœud redémarre de lui-même au bout de 5 à 15 secondes. Après `--setssid` et `--setpwd`, il ne le fait que si le nom du réseau et le mot de passe sont tous deux renseignés ou tous deux vides ; pour un Wi-Fi ouvert, entrez donc `--reboot`. Avec `--setcall` et `--setnet`, il ne l'annonce pas. Le T-Deck et le T-Deck Plus ne redémarrent pas d'eux-mêmes : entrez-y `--reboot`. `--info` affiche `REBOOT pending in N s`. Si vous collez de nombreuses lignes à la suite, vous voyez plusieurs redémarrages ; ce n'est pas une boucle de démarrage ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Commandes perdues :** si le nœud est justement en train d'émettre en LoRa, une commande venant de la console USB est perdue. Le message est `command dropped while LoRa was transmitting`. Répétez alors la commande ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Les valeurs non valides** sont refusées avec indication du motif, dans l'application aussi. L'ancienne valeur reste en place ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Tiret long au lieu de `--` :** les claviers de téléphone transforment souvent deux traits d'union en un seul tiret long. Le firmware le reconnaît en début de ligne ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- **L'ouverture de la console USB** redémarre certaines cartes, par exemple le Heltec V3.
- **Vos propres émissions :** `--sendpos`, `--sendtele`, `--sendtrack` et `--sendhey` émettent au plus toutes les 30 secondes ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

## Indicatif

- L'indicatif est enregistré tel que vous l'avez saisi. Les zéros en tête du SSID sont supprimés : `-01` devient `-1`, `-0` est entièrement retiré ([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149)). Chaque nœud a besoin de son propre SSID, par exemple `-1`.
- Régler de nouveau le même indicatif ne provoque pas de redémarrage ([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165)).
- Les indicatifs avec préfixe de pays, comme `SV/OE0XXX`, sont refusés ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Pays

- Depuis [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349), `EU` est traité comme `EU8`. Le préambule compte donc 8 symboles au lieu de 32 ; la fréquence, la largeur de bande, le facteur d'étalement (SF) et le taux de codage restent les mêmes.
- Avec `868` et `MAN`, le firmware contrôle l'écart par rapport au bord de bande et l'indique lorsqu'il refuse une valeur ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

## Heure

Le nœud prend l'heure de plusieurs sources. La meilleure source a priorité :

1. GPS avec une position valide
2. NTP par le réseau
3. Application, puce d'horloge temps réel
4. Balises horaires `{CET}` d'autres nœuds par radio

- **Les balises horaires** ne font plus reculer l'heure lorsque différentes passerelles divergent légèrement. Un saut en avant de plus de 10 minutes exige deux balises concordantes ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Votre propre serveur NTP :** `--setownntp <IP>`, par exemple dans HAMNET.
- **Fuseau horaire :** `--settz` passe tout seul de l'heure d'été à l'heure d'hiver et inversement. `--utcoff` fixe un décalage constant et efface la règle ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)). Certaines applications envoient `--utcoff` lorsqu'elles synchronisent l'heure. Si l'heure se décale d'une heure en été ou en hiver, vérifiez d'abord ce point.

## Mots de passe et confidentialité

- `--info` et `--dumpsettings` affichent les mots de passe masqués ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). L'export de la configuration par l'interface web les contient en clair.
- `--posprec 0.01`, `0.1`, `1` ou `10` arrondit votre propre position à ce nombre de minutes d'arc. Cela vaut pour la balise, le suivi et la météo APRS-IS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Une minute d'arc correspond à environ 1,9 km dans le sens nord-sud.

## Sauvegarder et transférer les réglages

**L'interface web enregistre la plupart des réglages dans un fichier et peut les relire.** Cela fonctionne sur les cartes ESP32 et sur le RAK4631 avec Ethernet.

1. Sur la page « Setup », ouvrez l'encadré « Config backup / restore ».
2. Sauvegarder : « download » télécharge le fichier `meshcom-<callsign>.json`.
3. Restaurer : choisissez le fichier, appuyez sur « restore » et confirmez. Le nœud vérifie le fichier, remplace ses réglages et redémarre.

- Le fichier contient en clair les mots de passe du Wi-Fi, de l'interface web et du nœud, ainsi que le code Bluetooth. Conservez-le en lieu sûr et ne le transmettez à personne.
- **Absents du fichier** et à régler de nouveau après un effacement : nœud de stockage (`--store…`), liste de blocage, buzzer (`--beep…`), type de DHT, capteur UV et capteur de vent, station météo sur APRS-IS avec son passcode, `--gpiocontrol`, `--lowbattsleep`, `--lowpower`, `--wifi`, `--ble` ainsi que l'écran et les sons du T-Deck. Notez ces valeurs au préalable.
- **Transfert vers un second nœud :** le fichier contient aussi l'indicatif, le nom, la position et une adresse IP fixe. Laissez le premier nœud éteint jusqu'à ce que le second ait son propre indicatif (`--setcall`) et, le cas échéant, sa propre adresse. Adaptez ensuite aussi le nom, la position et un indicatif défini avec `--setudpcall` (celui utilisé auprès du serveur).
- Le mieux est de transférer entre cartes identiques avec un firmware identique. Si la structure du fichier ne correspond pas au firmware, ou si une valeur ne convient pas à la carte, le nœud refuse le fichier.
- Les T114, T-Echo, Faketec et RAK4631 sans Ethernet n'ont pas d'interface web. Notez-y les réglages.

## Tout effacer

Depuis [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), `--cleanflash` supprime vraiment tous les réglages, y compris les données Wi-Fi et les mots de passe. Seuls les compteurs de messages subsistent. Ensuite, la configuration reprend au [chapitre 3](../USER_MANUAL.md#réglages-de-base).

---

← [Tenir le firmware à jour](01-firmware-update.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Messages, remise et nœuds de stockage](03-messages-and-store-node.md) →
