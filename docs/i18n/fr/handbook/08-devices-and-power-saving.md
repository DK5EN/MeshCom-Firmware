# Appareils, écran et économie d'énergie

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · État au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant les sections [Bouton de l'appareil](../USER_MANUAL.md#bouton-de-lappareil), [Batterie et économie d'énergie](../USER_MANUAL.md#batterie-et-économie-dénergie) et [Buzzer](../USER_MANUAL.md#buzzer).

## Économie d'énergie

Depuis [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), chaque consommateur a son propre interrupteur, qui reste valable après un redémarrage.

| Commande | Effet |
| --- | --- |
| `--wifi off` | Wi-Fi désactivé, et avec lui l'interface web et la passerelle |
| `--ble off` | Bluetooth désactivé, reste encore actif 5 minutes après chaque redémarrage |
| `--gps off` | GPS désactivé |
| `--display off` | écran coupé, pas seulement assombri |
| `--msgwake off` | les messages ne réveillent pas l'écran |
| `--lowpower on` | processeur à 80 MHz (ESP32, sauf T-Deck et T-Deck Plus) |

- S'il ne doit rester aucun accès, le nœud demande une confirmation, par exemple `--ble off confirm`.
- Avec `--lowpower on`, les Heltec V3, Wireless Stick V3, Wireless Paper, T-Beam (pas Supreme, pas 1W), LoRa32 V2.1 et E22-S3 dorment en plus entre les paquets. Pour cela, le Wi-Fi et le GPS doivent être désactivés, sur les ESP32 plus anciens aussi le Bluetooth. Une application connectée, l'anémomètre ou un appareil SoftSer empêchent également le sommeil. `--lowpower` affiche ce qui l'empêche en ce moment.
- Les RAK4631, T114, T-Echo et Faketec dorment d'eux-mêmes ; `--lowpower` n'y a aucune fonction.

Relais sur batterie, par exemple avec un Heltec V3 :

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## Batterie

- **Valeur affichée fausse :** Si la tension est fausse, `--batt factor` aide ; si seul le pourcentage est faux, `--maxv`.
- `--batt factor` fonctionne sur les E22, ESP32 LoRa-APRS avec E22, EoRa-S3, T3 S3, LoRa32 V2.1, E213, Wireless Paper, T-Beam 1W, T-Deck et T-Deck Plus, pas sur les autres cartes. Nouveau facteur = ancien facteur × tension mesurée au multimètre ÷ tension affichée ; `--info` affiche l'ancien dans la ligne `BATTERY PIN`. Sur le T-Beam 1W, la protection contre la décharge profonde et la limite de puissance en dépendent aussi : n'y modifiez le facteur qu'après une mesure.
- `--maxv` est la tension à 100 %. Sur le T-Beam 1W à deux éléments, c'est 8,1 V. S'il affiche en permanence « USB » au lieu de la batterie, réglez `--maxv 8.1` ([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152)).
- Les T-Beam et T-Beam Supreme (pas 1W) indiquent si la batterie se charge, est pleine ou se décharge. Le T-Beam v1.1 mesure aussi le courant ([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250)).
- Sans batterie détectée, le nœud n'envoie pas d'état de charge ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115)).
- **T-Beam 1W :** À la livraison, le nœud passe en veille profonde lorsque la batterie reste sous 6,9 V pendant 60 secondes. Condition : au moins 7,2 V doivent avoir été mesurés une fois depuis le démarrage. Il vérifie toutes les 10 minutes et redémarre à partir de 7,2 V. `--lowbattsleep off` désactive cette fonction.

## Veille profonde

`--deepsleep` coupe la radio, l'écran et le Bluetooth. Sur certaines cartes, cela fonctionne aussi par un appui long sur le bouton, voir [Bouton de l'appareil](../USER_MANUAL.md#bouton-de-lappareil). Le nœud ne se réveille pas de lui-même : appuyez sur le bouton ou sur reset. Le T-Beam passe en veille profonde après un appui de 3 secondes ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Fonctionnement solaire

Pour un nœud solaire, un RAK4631 sans écran, sans GPS et sans module Ethernet est le premier choix : il dort entre les paquets sans aucun réglage (comme les T114, T-Echo et Faketec).

- Parmi les cartes ESP32, prenez-en une qui peut [dormir entre les paquets](#économie-dénergie).
- Le T-Beam 1W ne convient pas : il consommait environ 250 mA sous 7,2 V rien que pour recevoir (état 12/2026).
- Dimensionnez la batterie et le panneau pour plusieurs jours sombres, pas pour une journée de soleil. La consommation de nœuds complets avec ce firmware n'a pas été entièrement mesurée.
- Les éléments au lithium ne doivent pas être chargés en dessous de 0 °C ; utilisez un régulateur de charge qui bloque la charge par temps de gel, ou un élément dont la fiche technique autorise expressément la charge en dessous de 0 °C.
- À prendre en compte avant l'installation : une carte nRF52 ne se met à jour que sur place, par USB ou Bluetooth, voir aussi [Gestion à distance par radio](05-network-and-gateway.md#gestion-à-distance-par-radio).

## Alimentation

Une batterie sur le connecteur de batterie et un câble USB en même temps ne posent pas de problème, c'est ainsi que la batterie se charge. Dans tous les autres cas, ne branchez qu'une seule source d'alimentation.

- **Broche 5V** (par exemple LoRa32 V2.1 ou Heltec V3) : vous pouvez y injecter 5 V, mais jamais tant que le câble USB est branché. Sur le LoRa32 V2.1 (T3 V1.6), débranchez aussi d'abord la batterie, sinon les 5 V peuvent atteindre l'élément sans régulation. La broche 3V3 est une sortie pour les capteurs.
- **Des redémarrages uniquement sur batterie** mettent en cause l'alimentation : essayez une autre batterie, vérifiez le connecteur et le câble, et réduisez la puissance d'émission à titre d'essai, par exemple avec `--txpower 10`. Sur les cartes ESP32, `--info` indique la raison du dernier redémarrage (`RESET_REASON`) ; `BROWNOUT` signifie sous-tension. Sur batterie, vous pouvez le faire par la [console réseau](05-network-and-gateway.md#console-réseau).
- Les réglages sont conservés sans alimentation. Si le courant a été entièrement coupé, le nœud démarre de lui-même à son retour.

## Heltec T114

| Clic | Page |
| --- | --- |
| 1er | messages directs non lus, s'il y en a |
| ensuite | messages, état, GPS avec vue du ciel, dernières positions entendues, météo |

- Les 6 derniers messages directs sont conservés. `DM2` dans la ligne d'état signifie : deux non lus ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- La liste des 8 dernières positions affiche la distance et les mesures, si elles ont été envoyées ([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322)).
- `--theme dark` passe au mode sombre ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Avec `--display off`, l'écran s'éteint immédiatement. Un bouton ou un message le réveille pendant 30 secondes, dont les 15 dernières atténuées ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- L'écran éteint dort vraiment depuis [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392).
- Ajouter un buzzer piézo : [t114-beeper.md](../../../t114-beeper.md).

## T-Deck et T-Deck Plus

| Touches | Fonction |
| --- | --- |
| SYM+K | verrouillage du clavier |
| SYM+B | luminosité |
| SYM+M | son activé ou désactivé |
| SYM+L | éclairage permanent activé ou désactivé |
| SYM+I, SYM+O | zoom avant, zoom arrière sur la carte géographique |

Les touches fonctionnent dans tous les onglets, sauf pendant la rédaction d'un message et dans l'onglet Setup. Le T-Deck Pro utilise ALT+K pour le verrouillage du clavier et ALT+L pour l'éclairage.

- **Écran :** il s'éteint de lui-même après 30 secondes, sauf si l'éclairage permanent est activé. L'icône en forme d'œil en haut de l'écran active ou désactive l'éclairage permanent, l'icône de clavier à côté l'éclairage du clavier.
- **Messages :** chaque onglet de discussion en garde jusqu'à 50, jusqu'au prochain redémarrage.
- **Répondre :** La flèche ↵ à côté d'un message reprend l'expéditeur comme destinataire ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Cela vaut aussi pour les messages directs ; toucher l'expéditeur dans l'en-tête du message a le même effet.
- **Carte SD :** insérez-la avant la mise sous tension ; elle n'est détectée qu'au démarrage, les messages de démarrage affichent `SDCard: OK` ou `ERROR`. Le bouton « to SD » de l'onglet Setup enregistre la liste des positions sur la carte, pas les messages.
- **Vos propres sons :** placez des fichiers MP3 sur la carte SD et saisissez le chemin sous « Starttone » et « Msg.Tone » dans l'onglet Setup (le nœud ajoute un `/` au début et `.mp3`). Si le fichier ou la carte manque, un signal morse retentit.
- **Enregistrer les réglages :** les interrupteurs agissent immédiatement, les champs de texte remplis seulement avec « Save Setting ». Après un changement d'indicatif, de pays ou de réseau, redémarrez vous-même l'appareil (`--reboot`).
- **Apparence :** `--theme auto|dark|light`, `--chatfont s|m|l` et la luminosité se trouvent aussi dans l'onglet Setup ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)). `--bl auto on` change selon la position du soleil.
- **Symboles du Wi-Fi et du Bluetooth :** blanc = connecté, jaune = activé sans connexion, gris = désactivé ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)).
- **Remise :** La bulle du message affiche ✓ pour entendu, ✓✓ pour confirmé ([interface web](../USER_MANUAL.md#état-de-remise-dans-linterface-web) : ☑), ✗ pour non confirmé et une enveloppe lorsqu'un nœud de stockage garde le message ([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208)).

### Cartes géographiques hors ligne depuis la carte SD

Les cartes se composent de tuiles au format OpenStreetMap (PNG, 256 × 256 pixels, zoom 0 à 20 ; les dossiers de zoom présents sont utilisés). Chaque dossier sous `/maps/` est une carte sélectionnable, cinq au maximum ([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087)) :

```
/maps/Europe/8/133/86.png
```

Des tuiles prêtes à l'emploi se trouvent dans `atlas.zip` du projet [meshtastic/device-ui](https://github.com/meshtastic/device-ui) (carte du monde, zoom 4 à 6) : décompressez l'archive et copiez le dossier `maps` à la racine de la carte SD, de façon à obtenir `/maps/atlas/`. La carte s'ouvre autour de votre propre position ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)).

## Cartes à écran e-paper

- `--rotate 0|90|180|270` fait pivoter l'affichage sur les E290, E213 et Wireless Paper ([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034)). Après la version 4.41a.12.24, les T-Beam (SX1278, SX1262, SX1268), T-Beam Supreme et T3 S3 s'y sont ajoutés ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)).
- L'**E290** fait défiler jusqu'à 9 messages ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240)) et affiche la page météo avec le bouton BOOT ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Le tableau [Matériel pris en charge](../USER_MANUAL.md#matériel-pris-en-charge) indique le build E290 qui convient. Des images fantômes à l'écran signalent un mauvais build.

## Cartes OLED

Après l'émission, l'écran affiche le destinataire, le texte et l'état de votre propre message : `sent`, `held`, `heard`, `ACK` ou `failed`. Le RAK4631 n'a pas cet affichage ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

- `--contrast 1` à `255` règle le contraste.
- Les caractères absents de la police d'un écran sont remplacés ; les lettres polonaises, par exemple, apparaissent sans leur accent selon l'écran. Cela vaut aussi pour les autres types d'écran.

## Buzzer et alarme

Le buzzer est désactivé à la livraison. Sur les cartes ESP32, réglez d'abord `--beep pin <GPIO>`, puis `--beep on` ; sur le T114, `--beep on` suffit. Les T-Deck et T-Deck Plus ont leurs propres sons (`--mute on` les coupe). Les RAK4631, T-Echo et Faketec n'ont pas de buzzer ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386), [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

| Commande | Effet |
| --- | --- |
| `--beep dm on/off` | son pour les messages directs |
| `--beep group on/off` | son pour les messages de groupe |
| `--beep melody dm 0..3` | mélodie, de même pour `group` et `alarm` |
| `--beep test 0..3` | écouter une mélodie |
| `--beep alarm on` | répéter l'alarme, pour un message direct ou le groupe d'urgence |
| `--beep emgrp <group>` | groupe d'urgence |
| `--beep time 10..3600` | durée de l'alarme en secondes |

## LED

- `--board led on` fait clignoter la LED toutes les 2 secondes, `steady` l'allume en permanence, `off` l'éteint ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- T-Beam et T-Beam Supreme (pas 1W) : `--charge led off` éteint durablement la LED de charge, `on` suit la charge ([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196)).

## Remarques sur certaines cartes

Selon la PR, ces fonctions n'ont pas été testées sur du matériel. Merci de faire part de vos retours dans une [issue](https://github.com/icssw-org/MeshCom-Firmware/issues) :

- Heltec V4 : connecteur GPS ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3 : commutation des amplificateurs ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro : clavier, écran tactile et vue du ciel ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite : correction Ethernet ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB : fonctionne ; des paquets plus longs sont arrivés endommagés sur une carte de test ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [Capteurs, télémétrie et météo](07-sensors-telemetry-weather.md) · [Manuel utilisateur](../USER_MANUAL.md)
