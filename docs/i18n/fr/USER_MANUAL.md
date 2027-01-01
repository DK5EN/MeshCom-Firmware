# Firmware MeshCom – Manuel utilisateur

<!-- translation-note -->

[English](../../USER_MANUAL.md) · [Deutsch](../../BENUTZERHANDBUCH.md) · [Italiano](../it/USER_MANUAL.md) · **Français** · [Polski](../pl/USER_MANUAL.md) · [Español](../es/USER_MANUAL.md) · [Português](../pt/USER_MANUAL.md) · [Ελληνικά](../el/USER_MANUAL.md) · [日本語](../ja/USER_MANUAL.md)

> Cette traduction a été réalisée par une IA à partir de l'original anglais et n'a pas encore été relue par une personne de langue maternelle française. En cas de doute, la [version anglaise](../../USER_MANUAL.md) fait foi.

<!-- /translation-note -->

État au 31 décembre 2026 · Firmware 4.41a · [Deutsche Fassung](../../BENUTZERHANDBUCH.md)

MeshCom transporte de courts messages texte, des positions et des mesures par modules radio LoRa dans la bande radioamateur des 70 cm, sans réseau mobile et, si vous le souhaitez, sans Internet. Ce manuel concerne le firmware 4.41a (branche de développement `dev`, état au 28 décembre 2026). Il s'adresse aux radioamateurs qui installent et exploitent un nœud.

Chapitres détaillés sur chaque sujet : [handbook/README.md](handbook/README.md).

## 1. Vue d'ensemble

Chaque nœud s'identifie par un indicatif radioamateur, reçoit des messages et relaie ceux des autres. Il se forme ainsi un réseau qui se construit tout seul.

- **Nœud :** un module LoRa équipé du firmware MeshCom. Vous l'utilisez depuis l'application, l'interface web, la console USB ou directement sur l'appareil.
- **Passerelle (gateway) :** un nœud relié au serveur MeshCom par HAMNET ou par Internet. Elle relie des îlots radio qui ne s'entendent pas entre eux.
- **Serveur :** distribue les messages entre les passerelles.

### Prérequis

- Une licence radioamateur et votre propre indicatif. Les règles du service d'amateur s'appliquent : usage non commercial, expérimental.
- Un module pris en charge, en version 433 MHz, avec une antenne adaptée
- Un câble de données USB et un ordinateur avec Chrome, Edge ou Opera
- En option, un smartphone avec l'application MeshCom
- La classe de licence, l'exploitation sans surveillance et la puissance autorisée relèvent de la réglementation de chaque pays. Renseignez-vous auprès de l'administration nationale ou de votre radio-club.

> ⚠️ Branchez d'abord l'antenne, mettez sous tension ensuite. Émettre sans antenne peut détruire l'amplificateur de puissance.

### Ce que MeshCom ne fait pas

- MeshCom, MeshCore et Meshtastic ne se comprennent pas. Une carte ne fait tourner qu'un seul de ces firmwares à la fois.
- MeshCom ne transmet ni fichiers ni phonie.
- Le firmware n'a pas de pont vers les ondes courtes (HF) ni vers un BBS (bulletin board system, messagerie packet). Vos propres programmes peuvent se connecter par [KISS](#autres-services-réseau).

### Matériel pris en charge

| Famille | Modules | Fichier du firmware |
| --- | --- | --- |
| Heltec | WiFi LoRa 32 V2, V3, V4 ; Wireless Stick V3 ; Wireless Tracker | `.bin` |
| Heltec nRF52 | T114 | `.uf2`, `.zip` |
| Heltec e-paper | Vision Master E290, E213 ; Wireless Paper | `.bin` |
| LilyGo T-Beam | T-Beam (SX1278, SX1262, SX1268), Supreme, 1W | `.bin` |
| LilyGo T-Deck | T-Deck, T-Deck Plus, T-Deck Pro | `.bin` |
| LilyGo, autres | LoRa32 V2.1, T3 S3 V1.3, T-Connect Pro, T-ETH-Elite | `.bin` |
| LilyGo nRF52 | T-Echo | `.uf2`, `.zip` |
| RAK WisBlock | RAK4631 | `.uf2`, `.zip` |
| Montage personnel | ESP32 ou ESP32-S3 avec Ebyte E22, Ebyte EoRa-S3-400TB, ESP32 LoRa-APRS, Faketec V4 | `.bin` ; Faketec `.uf2`, `.zip` |

Sur l'**E290**, c'est le marquage de la nappe qui décide : `15-22243` demande `vision-master-e290.bin`, `FPC-7519revb` demande `vision-master-e290-otp.bin`. Les fichiers `E22_1262-DevKitC.bin` et `E22_1262_S3-DevKitC-1-N16R8.bin` sont destinés au 868 MHz.

### Quel fichier pour ma carte ?

Fiez-vous à ce qui est imprimé sur la carte ou sur la puce radio ; le nom du fichier indique la carte. Sur le T-Beam, c'est la puce radio qui décide (SX1276/SX1278, SX1262 ou SX1268). « T-Beam V1.2 » et « AXP2101 » ne permettent pas de savoir de laquelle il s'agit : lisez l'étiquette sur le capot métallique du module radio.

| Carte | Fichier |
| --- | --- |
| Heltec WiFi LoRa 32 V2 / V3 / V4 | `heltec_wifi_lora_32_V2.bin` / `..._V3.bin` / `..._V4.bin` |
| Heltec Wireless Stick V3 / Wireless Tracker / Wireless Paper | `heltec_wireless_stick.bin` / `heltec_wireless_tracker.bin` / `wireless-paper.bin` |
| Heltec Vision Master E213 / E290 | `vision-master-e213.bin` / E290 : voir ci-dessus |
| Heltec T114 | `heltec_t114` (`.uf2`, `.zip`) |
| T-Beam avec SX1276 ou SX1278 | `ttgo_tbeam.bin` |
| T-Beam avec SX1262 / SX1268 | `ttgo_tbeam_SX1262.bin` / `ttgo_tbeam_SX1268.bin` |
| T-Beam Supreme / T-Beam 1W | `ttgo_tbeam_supreme.bin` / `T-Beam-1W.bin` |
| LoRa32 V2.1, aussi T3 V1.6.1 (« T-LoRa » dans le flasheur web) | `ttgo-lora32-v21.bin` |
| T3 S3 V1.3 (SX1262) | `T3_S3_V13.bin` |
| T-Deck / T-Deck Plus / T-Deck Pro | `t_deck.bin` / `t_deck_plus.bin` / `t_deck_pro.bin` |
| T-Connect Pro / T-ETH-Elite | `t_connect_pro.bin` / `T-ETH-ELITE_1262.bin` |
| T-Echo / RAK4631 / Faketec V4 | `t_echo` / `wiscore_rak4631` / `faketec_v4` (`.uf2`, `.zip`) |
| ESP32 DevKitC avec E22 : 433 / 868 MHz | `E22-DevKitC.bin` / `E22_1262-DevKitC.bin` |
| ESP32 DevKitC avec E22 (433 MHz) et interface XML série, sans console réseau | `E22_XML-DevKitC.bin` |
| ESP32-S3 DevKitC avec E22 : SX1268 (433 MHz) / SX1262 (868 MHz) | `E22_1268_S3-DevKitC-1-N16R8.bin` / `E22_1262_S3-DevKitC-1-N16R8.bin` |
| Ebyte EoRa-S3-400TB | `EoRa-S3-400TB.bin` |
| ESP32 LoRa-APRS avec E22 / RA-01 | `esp32-loraprs-e22.bin` / `esp32-loraprs-ra01.bin` |

Sur un nœud en fonctionnement, `--id` indique la carte et le nom du build. Une carte absente de ce tableau n'a pas de fichier propre et ne fonctionne pas avec celui d'une autre ; vous pouvez en demander la prise en charge dans une [issue sur GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues).

## 2. Installation

Le plus simple est le flasheur web dans le navigateur. La ligne de commande et les mises à jour OTA sont des alternatives.

> ⚠️ 365 jours après sa date de build, un nœud cesse d'émettre et de recevoir. Une mise à jour fait repartir ce délai à zéro.

### ESP32 : flasheur web

1. Branchez l'antenne, puis reliez le module à l'ordinateur avec un câble de données USB.
2. Ouvrez [esptool.oevsv.at](https://esptool.oevsv.at/) dans Chrome, Edge ou Opera.
3. Choisissez exactement votre carte et confirmez le port série.
4. Flashez et attendez le redémarrage.

### RAK4631, T114, T-Echo, Faketec : fichier UF2

1. Téléchargez le fichier `.uf2` de votre carte depuis les [releases GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases).
2. Lancez le bootloader : si MeshCom tourne déjà, la commande `--dfu` suffit sur les quatre cartes. Sinon, appuyez deux fois rapidement sur le bouton du module RAK4631.
3. Copiez le fichier sur le lecteur USB qui apparaît. Le module redémarre ensuite.

Les [instructions RAK WisBlock](https://icssw.org/en/rak-wisblock-anleitung/) expliquent comment mettre à jour le bootloader et effacer la mémoire flash du RAK.

### ESP32 : ligne de commande

Il vous faut `esptool` (`pip install esptool`). Pour une mise à jour, le fichier de firmware de votre carte, pris dans les releases GitHub, suffit à l'adresse `0xC0000`, par exemple `heltec_wifi_lora_32_V3.bin`. Il faut pour cela que le nœud ait déjà été installé une fois avec le flasheur web et qu'il ait l'organisation mémoire actuelle avec Safeboot. Les réglages sont conservés.

```
esptool.py -p <PORT> write_flash 0xC0000 heltec_wifi_lora_32_V3.bin
```

Une installation complète écrit les cinq fichiers :

| Fichier | ESP32 | ESP32-S3 |
| --- | --- | --- |
| Bootloader | `0x1000` : `bootloader.bin` | `0x0000` : `bootloader-s3.bin` |
| Table de partitions | `0x8000` : `partitions.bin` | `0x8000` : `partitions.bin` |
| `otadata.bin` | `0xE000` | `0xE000` |
| Safeboot | `0x10000` : `safeboot.bin` | `0x10000` : `safeboot-s3.bin` |
| Firmware de la carte | `0xC0000` | `0xC0000` |

Exceptions sur l'ESP32-S3 :

- T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro, T-ETH-Elite : `bootloader-s3-16.bin` et `partitions-16MB.bin`
- T3 S3 V1.3, EoRa-S3-400TB : `bootloader-s3-4.bin`

### Mise à jour par le réseau (ESP32)

1. Entrez `--ota-update`, ou appuyez sur le bouton OTA dans l'interface web ou l'application. Le nœud démarre le firmware de mise à jour (Safeboot).
2. Ouvrez la page de mise à jour : `http://<CALLSIGN>.local` ou l'adresse IP du nœud. Si aucun Wi-Fi n'est configuré, avec `--wifiap on`, ou si le Wi-Fi reste injoignable pendant 25 secondes, le nœud ouvre un point d'accès sans mot de passe. Ce point d'accès porte le nom de l'indicatif, ou `MeshCom-OTA` si aucun indicatif n'est réglé ; la page se trouve alors à l'adresse `http://192.168.4.1`. Ni nom d'utilisateur ni mot de passe ne sont demandés.
3. Envoyez le fichier de firmware de votre carte.

Sans envoi de fichier, le nœud revient au firmware précédent après environ 3 minutes ; entrez alors de nouveau `--ota-update`. Si l'envoi s'interrompt en cours de route, le nœud reste dans le firmware de mise à jour et vous pouvez recommencer.

La page de mise à jour ne fonctionne que par Wi-Fi. Pendant ce temps, le T-ETH-Elite et le T-Connect Pro ne sont pas joignables par Ethernet.

### Mise à jour depuis le canal de publication (ESP32)

S'il a accès à Internet, le nœud peut consulter lui-même les versions officielles. Il signale les nouvelles versions, mais ne les installe pas de lui-même.

| Commande | Effet |
| --- | --- |
| `--update check` | chercher une nouvelle version |
| `--update install` | télécharger la nouvelle version |
| `--update status` | afficher la progression et le résultat |
| `--update apply` | appliquer la version téléchargée |

Si le nœud signale `safeboot_too_old` ou `bootloader_dio`, il faut le flasher une fois avec le flasheur web.

S'il signale `No connection to GitHub [tls -9984]`, faites la mise à jour une fois à la main, avec le flasheur web ou sur la page OTA.

### Réinitialisation (ESP32)

> ⚠️ Les deux commandes effacent des données définitivement. Il faudra ensuite saisir de nouveau l'indicatif, le Wi-Fi et la position.

```
esptool.py --port <PORT> erase_region 0x009000 0x005000
esptool.py --port <PORT> erase_flash
```

La première ligne n'efface que les réglages, la seconde toute la mémoire, firmware compris.

### Questions fréquentes sur la mise à jour

- **Dois-je effacer ?** Non. Ne choisissez pas « Erase » (effacer) dans le flasheur web lors d'une mise à jour ; c'est la condition pour que les réglages soient conservés. L'effacement n'est nécessaire que si un autre firmware tournait auparavant, si l'organisation mémoire est très ancienne ou si les réglages sont inutilisables.
- **Puis-je revenir en arrière ?** Oui, installez de la même façon l'ancien fichier depuis les [releases GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases). Les réglages peuvent se perdre : sauvegardez-les d'abord (interface web, Setup, « Config backup / restore », si votre version le propose ; le fichier contient les mots de passe en clair).
- **Les cartes nRF52** (RAK4631, T114, T-Echo, Faketec) ne se mettent pas à jour par Wi-Fi ni par le réseau maillé : fichier `.uf2` par USB ou, à courte distance, par Bluetooth avec l'application Nordic DFU.
- **Le nœud ne démarre pas après la mise à jour :** flashez-le de nouveau par USB, voir ci-dessus.

## 3. Première configuration

L'indicatif et le pays sont obligatoires. Le réglage d'usine de l'indicatif est `XX0XXX-00`.

### Se connecter au nœud

- **Console USB :** un programme de terminal comme PuTTY, à 115200 bauds sur le port COM du module. Les commandes commencent par `--` et se terminent par la touche Entrée.
- **Application :** Bluetooth, voir [Connecter l'application](#connecter-lapplication).
- **Interface web :** seulement une fois le réseau configuré, voir chapitre 5.

### Connecter l'application

La connexion se fait dans l'application, pas dans les réglages Bluetooth du téléphone. Les applications se trouvent sur la [page des applications de l'ICSSW](https://icssw.org/en/meshcom-app).

1. Activez le Bluetooth et, sous Android, la localisation.
2. Supprimez un ancien appairage avec le nœud dans les réglages du téléphone.
3. Recherchez le nœud dans l'application et touchez-le. Le code d'usine est `000000`.

Une seule application peut être connectée à la fois. Après `--ble off`, le Bluetooth reste actif 5 minutes après chaque redémarrage ; connectez-vous pendant ce temps et envoyez `--ble on`.

- **Mot de passe Wi-Fi vide dans l'application :** le nœud ne le renvoie jamais. S'il a une adresse IP (interface web ou `--wifiset`), le nom et le mot de passe sont corrects.
- **Android affiche « App not installed » (application non installée) :** supprimez d'abord l'ancienne application, puis réinstallez. L'application du store et le fichier APK sont signés différemment (état 12/2026).

### Réglages de base

1. Réglez l'indicatif, 9 caractères au maximum, SSID compris. L'ICSSW recommande `-12` pour les passerelles et à partir de `-1` pour les clients.

   ```
   --setcall OE0XXX-1
   ```
2. Réglez le pays. Le code détermine les paramètres radio ; `EU8` convient à l'Autriche et à la plupart des pays européens. L'ancien `EU` est enregistré automatiquement comme `EU8`.

   ```
   --setctry EU8
   ```
3. Saisissez la position si le nœud n'a pas de GPS (degrés décimaux, altitude en mètres).

   ```
   --setlat 48.20800
   --setlon 16.37200
   --setalt 171
   ```

   Avec un récepteur GPS, utilisez plutôt `--gps on`.
4. Réglez le fuseau horaire, ici l'heure d'Europe centrale avec heure d'été.

   ```
   --settz CET-1CEST,M3.5.0,M10.5.0/3
   ```
5. Définissez votre propre code Bluetooth, de 100000 à 999999.

   ```
   --btcode 123456
   ```
6. Vérifiez avec `--info`, `--pos` et `--lora`.

Après le réglage de l'indicatif ou du pays, le nœud redémarre au bout d'environ 15 secondes. N'entrez les commandes suivantes qu'après ce redémarrage. Le T-Deck et le T-Deck Plus ne redémarrent pas d'eux-mêmes ; utilisez-y `--reboot`.

### Paramètres radio par pays

Le matériel impose la bande : un module 868 MHz n'émet presque rien sur 433 MHz, et inversement. Les réseaux 433 et 868 MHz ne s'entendent pas par radio ; ils ne communiquent que par les passerelles. Si le pays revient à `EU8` après un redémarrage, le firmware est antérieur à 4.40a.11.14.

Tous les nœuds d'un réseau doivent utiliser les mêmes paramètres. Le taux de codage (CR) est partout de 4/6. Les nœuds `PL` et `EU8` s'entendent donc ; la fréquence 434,855 MHz que l'application affiche pour `PL` ne sert qu'au LoRa APRS en [mode suivi](#position-et-mode-suivi).

| Code | Fréquence (MHz) | Largeur de bande (kHz) | SF |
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
| `MAN` | manuel | manuel | manuel |

Avec `MAN`, ce sont les valeurs de `--txfreq`, `--txbw`, `--txsf` et `--txcr` qui s'appliquent. L'opérateur est responsable de l'utilisation d'une fréquence et d'une puissance autorisées.

### Test de fonctionnement

1. Entrez `--sendpos` : le nœud envoie immédiatement sa position.
2. Entrez `--mheard` : la liste montre les stations entendues au cours des 12 dernières heures.
3. Si une passerelle est à portée, le nœud apparaît sur la [carte MeshCom](https://meshmap.oevsv.at/).

## 4. Utilisation

Les messages vont à tous, à un groupe ou directement à un indicatif. Le destinataire détermine qui les voit et si la réception est confirmée.

### Envoyer des messages

Dans l'application et l'interface web, le destinataire s'indique dans le champ du message direct (DM) : vide pour tous, sinon un numéro de groupe ou un indicatif avec SSID. Sur la console USB, chaque message commence par `::`, et le destinataire est entre accolades.

| Destinataire | Saisie sur la console |
| --- | --- |
| Tous | `::Hello all` |
| Groupe 232 | `::{232}Hello OE` |
| Message direct | `::{OE0XXX-1}Hello` |

Le champ de texte de l'interface web accepte 149 octets, un peu moins pour les messages directs et de groupe. Une lettre accentuée compte pour 2 octets, un emoji le plus souvent pour 4.

- **Le SSID compte :** un message direct va à un seul nœud. Un message à `OE0XXX-10` n'arrive pas à `OE0XXX-13`.
- **Répondre dans l'application :** faites un appui long sur le message. « Direct Message » répond directement à l'expéditeur ; « Reply To » dans un groupe répond à tout le groupe.
- **Emojis :** utilisez le clavier à emojis du téléphone. Beaucoup d'écrans de nœuds ne savent pas les afficher, par exemple sur le T-Deck ; le message arrive tout de même inchangé.

### État de remise dans l'interface web

| Symbole | Signification |
| --- | --- |
| aucun symbole | pas encore entendu par un autre nœud |
| ✓ | entendu par un autre nœud |
| ☑ | confirmé |
| ✗ | message direct non confirmé après toutes les répétitions |
| ✉ | un nœud de stockage garde le message direct pour le destinataire |

Un groupe ne confirme pas la réception. Pour les messages à tous et aux groupes, ☑ signifie seulement qu'une passerelle a accepté le message, pas que quelqu'un l'a lu. Pour les messages directs, ☑ vient du destinataire.

### État de remise dans l'application

L'application utilise d'autres symboles que l'interface web : la coche y signifie seulement « envoyé » (état 12/2026).

| Symbole dans l'application | Signification |
| --- | --- |
| coche | envoyé |
| nuage | une autre station a entendu le message et l'a retransmis |
| nuage avec coche | confirmé : par le destinataire pour les messages directs, sinon par une passerelle |
| nuage barré | messages directs uniquement : pas de confirmation après six minutes ; le message est peut-être arrivé malgré tout |

Un message direct est émis jusqu'à quatre fois, à environ 40 secondes d'intervalle. Une ligne comme `OE0XXX-1 :ack358` est l'accusé de réception de votre propre message direct, pas un texte de l'autre station. Elle apparaît sur les passerelles lorsque l'accusé arrive par le serveur.

### Groupes

Vous pouvez vous abonner à six groupes au maximum, séparés par des points-virgules :

```
--setgrc 232;2321;20;9
```

Sans saisie, le nœud affiche tous les groupes. Les messages à tous et les messages directs s'affichent quelle que soit la liste des groupes ; `--nomsgall on` masque les messages à tous. `--setgrc` sans valeur efface la liste ; `--info` l'affiche.

- Un groupe (« talkgroup » dans certains réseaux) est un numéro de 1 à 99999. Il n'y a pas d'inscription, il suffit de saisir le numéro.
- Les caractères génériques comme `222*` n'existent pas.
- `--setgrc` écarte ou raccourcit les valeurs non valides sans message d'erreur ; vérifiez le résultat avec `--info`.

| Groupe | Zone |
| --- | --- |
| 9 | local, par radio uniquement, sans passer par le serveur |
| 91 à 99 | local : le serveur ne les transmet pas (état 12/2026) |
| 10 | germanophone, monde entier |
| 20 | Allemagne, Autriche, Suisse |
| 232 | Autriche |
| 2321 à 2329 | OE1 à OE9 |
| 262 | Allemagne |
| 26200 à 26299 | groupes régionaux en Allemagne |

**Le groupe 9** reste sur la radio : seules les stations atteintes directement ou par d'autres nœuds reçoivent le message, par défaut en 4 sauts au maximum. Aucune passerelle n'est nécessaire. Le nuage avec coche dans l'application, ou ☑ dans l'interface web, signifie ici seulement qu'une passerelle a entendu le message par radio.

**« (via BOT) »** à la fin d'un message, vu dans les groupes italiens commençant par 222 ou 292 : il a été écrit sur Telegram et relayé par un programme. Les réponses par radio y apparaissent aussi (état au 1er janvier 2027).

La liste complète se trouve sur la [page des groupes de l'ICSSW](https://icssw.org/en/grc-gruppen-call).

### Combien de temps les messages sont-ils conservés ?

**Peu de temps, et cette durée ne peut pas être prolongée : la mémoire de la carte fixe la limite. Un nœud est prévu pour être utilisé avec une application, et c'est l'application qui conserve les messages.**

Le nœud garde une petite liste en mémoire, où les positions et les accusés de réception chassent aussi les messages plus anciens. Un redémarrage la vide. L'interface web lit la même liste : les messages plus anciens et leurs symboles de remise y disparaissent donc. Elle garde jusqu'à 200 messages tant que la page reste ouverte dans le navigateur. Un [nœud de stockage](#nœud-de-stockage) garde des messages directs pour d'autres stations, ce n'est pas une archive.

### Par quel chemin mon message est-il passé ?

Cela ne se voit pas. Un message emprunte plusieurs chemins à la fois, et le chemin affiché n'en est qu'un, voir [Pourquoi le chemin ne montre qu'une seule voie](handbook/04-radio-and-mesh.md#pourquoi-le-chemin-ne-montre-quune-seule-voie).

### Messages depuis et vers APRS

C'est le serveur qui s'en charge, pas le firmware (état 12/2026, [ICSSW : Unified Messaging](https://icssw.org/en/unified-messaging/)) :

- **De MeshCom vers APRS :** un message direct à l'indicatif APRS, dont le texte commence par `APRS:`, par exemple `APRS:Hello`. Une réponse fonctionne aussi sans `APRS:` si la station APRS a écrit à une station du même serveur au cours des dernières 24 heures.
- **D'APRS vers MeshCom :** un message à l'indicatif complet avec SSID ; le nœud doit être affiché comme en ligne dans le tableau de bord du serveur. Cela ne fonctionne pas pour les groupes.

### Bouton de l'appareil

Par défaut, le bouton n'est actif que sur le T-Beam (SX1278, SX1262, SX1268, Supreme) et le Heltec V3. Sur toutes les autres cartes, y compris le T-Beam 1W, entrez d'abord `--button on`.

| Action | La plupart des cartes | T114 et T-Echo |
| --- | --- | --- |
| 1 × court | message suivant ou page d'état | page suivante |
| 2 × court | envoyer la position | écran allumé ou éteint |
| 3 × court | mode suivi activé ou désactivé | mode suivi activé ou désactivé |
| Long | écran allumé/éteint ou veille profonde, selon la carte | T114 : veille profonde ; T-Echo : arrêt |

Un appui long déclenche la veille profonde sur les Heltec V3, V4, Wireless Tracker, Wireless Paper, E213 et sur le LoRa32 V2.1. Sur l'E290, il ne fait que redessiner l'écran. Sur le T-Beam, il allume ou éteint l'écran ; après 3 secondes suit la veille profonde.

### Position et mode suivi

- `--postime 1800` envoie la position toutes les 1800 secondes. Les valeurs de 300 à 86400 sont admises ; `0` rétablit la valeur par défaut de 30 minutes. Cela ne vaut que si le GPS est désactivé (`--gps off`) ; avec le GPS activé, le nœud émet toutes les 30 minutes. Sur les RAK4631, T114, T-Echo et Faketec, n'entrez `--postime` qu'après `--gps off` ou `--track off`, ou redémarrez ensuite le nœud.
- `--posprec 1` arrondit votre propre position à une minute d'arc, `--posprec exact` l'envoie exactement.
- `--track on` envoie des positions en fonction du déplacement (SmartBeaconing) sur la fréquence LoRa APRS. De plus, une position part dans le réseau MeshCom au plus toutes les 5 minutes. Sans fix GPS, avec le code pays `868` et sur le LoRa32 V2.1, le nœud n'émet que dans le réseau MeshCom. La fréquence LoRa APRS dans la bande des 433 MHz est 433,775 MHz : un iGate LoRa APRS entend ces émissions, un nœud MeshCom non. Avec le code pays `PL`, les cartes ESP32 utilisent 434,855 MHz.

> ⚠️ En mode suivi, le nœud reçoit moins bien MeshCom et des messages peuvent se perdre. Laissez ce mode désactivé sur les nœuds fixes et les passerelles.

## 5. Réseau, passerelle et HAMNET

Une connexion réseau n'est nécessaire que pour l'interface web, la passerelle et les services réseau. Le fonctionnement purement radio s'en passe. Les cartes ESP32 utilisent le Wi-Fi, le T-ETH-Elite et le T-Connect Pro aussi l'Ethernet (à activer avec `--netmode eth`), et le RAK4631 un module Ethernet (RAK13800).

### Wi-Fi et interface web (ESP32)

```
--setssid MyWiFi
--setpwd MyPassword
--webserver on
--webpwd WebPassword
--reboot
```

Si le nœud redémarre de lui-même entre-temps, entrez les commandes restantes ensuite. Sur le même réseau, la page s'ouvre à l'adresse `http://<IP address>` ; `--wifiset` affiche l'adresse.

Là où il n'y a pas de Wi-Fi, `--wifiap on` ouvre le point d'accès du nœud, qui porte le nom de l'indicatif, avec la page à l'adresse `http://192.168.4.1`. Ce point d'accès n'a pas de mot de passe et désactive le mode passerelle.

**Pas d'adresse IP alors que le nom du Wi-Fi est correct ?**

- 2,4 GHz uniquement ; les cartes ne savent pas utiliser le 5 GHz.
- Réglez `--setssid` et `--setpwd` (pour un réseau ouvert, `--setpwd none`), puis redémarrez. Sans indicatif, le nœud ne se connecte pas au réseau.
- Le routeur doit autoriser le WPA2 ; « WPA3 only » (WPA3 seul) ou le PMF obligatoire bloque le nœud.
- À partir de 4.41a, la page s'ouvre aussi par un nom DNS ; les versions 4.40a.10.28 à 4.40a.12.02 peuvent répondre « 403 » dans ce cas.

L'interface web contient entre autres les informations, les messages, la météo, la position, les stations entendues (MHeard), les chemins, les voisins, le spectre, la gestion à distance et la configuration.

### Configurer une passerelle

Ce que d'autres appellent un « iGate » est une passerelle (gateway) dans MeshCom. Le relais par radio (répéteur, digi) reste actif.

1. Configurez le Wi-Fi ou l'Ethernet. Le T-ETH-Elite et le T-Connect Pro utilisent le Wi-Fi par défaut ; `--netmode eth` passe à l'Ethernet, `--netmode wifi` revient au Wi-Fi. Le nœud redémarre à chaque fois.
2. Choisissez le serveur : `--gateway srv OE`. Si la passerelle est déjà activée, le nœud redémarre ensuite.
3. Choisissez le réseau : `--setnet auto`. Si sa propre adresse est 44.x.x.x, le nœud utilise HAMNET, sinon Internet. `hamnet` ou `inet` fixe le réseau durablement. Le nœud redémarre ensuite (sauf T-Deck et T-Deck Plus) ; attendez ce redémarrage avant la commande suivante.
4. Activez la passerelle : `--gateway on`, puis `--reboot`.
5. Vérifiez dans le [tableau de bord MeshCom](https://meshcom.oevsv.at) que le nœud apparaît.

| Code | Serveur | Internet | HAMNET |
| --- | --- | --- | --- |
| `OE` | Autriche et monde entier (par défaut) | meshcom.oevsv.at | 44.143.8.143 |
| `DL` | Allemagne | meshcom.hamnet.network | via `HC` |
| `HC` | Hamcloud | via `DL` | 44.148.230.197 |
| `HB` | Suisse | meshcom.emcomm.ch | 44.142.42.59 |
| `IT` | Italie | meshcom.dig-italia.it | aucun |
| `SP` | Pologne | sp.meshcom.pl | aucun |
| `PA` | Pays-Bas | 44.137.42.40 | 44.137.42.40 |
| `TT` | serveur de test | 89.185.97.35 | 44.143.8.141 |

**PA avec v4.41a.12.24 :** cette version ne connaît que l'adresse HAMNET pour PA. Sur un réseau domestique normal, réglez aussi `--setnet hamnet`, sinon le nœud affiche l'adresse de serveur 0.0.0.0. Entrez `--setnet auto` avant de passer à un autre serveur.

**Le nœud revient à `OE` ?** Si vous touchez la coche verte dans l'application sans avoir d'abord choisi une autre entrée, l'application envoie `OE`, quoi qu'affiche la liste (application 4.31, état au 1er janvier 2027).

- Si votre serveur est déjà affiché, le toucher de nouveau n'a aucun effet. Choisissez d'abord une autre entrée, puis votre serveur, puis touchez la coche verte. La page Info de l'interface web montre le résultat.
- Sans l'application : `--gateway srv SP` avec le code de votre serveur, ou « Country server » sur la page Setup.
- Les firmwares plus anciens ne connaissent pas tous les serveurs : `IT` demande v4.35s, `HC`, `HB` et `SP` demandent v4.41a.

**Le serveur est-il en panne ?** `--info` indique dans la ligne `Server:` s'il a répondu au cours des 65 dernières secondes. Si ce n'est pas le cas, vérifiez d'abord votre propre connexion Internet ou HAMNET, puis le tableau de bord du serveur. Le fonctionnement radio continue ; le nœud réessaie de lui-même et ne passe pas à un autre serveur, voir [Quand une passerelle est-elle considérée comme connectée ?](handbook/05-network-and-gateway.md#quand-une-passerelle-est-elle-considérée-comme-connectée).

Le nœud communique avec le serveur par le port UDP 1990. Avec `--gateway nopos`, la passerelle ne transmet pas les positions ; `--gateway pos` annule ce réglage.

### Adresse IP fixe

```
--setownip 192.168.1.50
--setownms 255.255.255.0
--setowngw 192.168.1.1
--setowndns 192.168.1.1
```

Ce sont des valeurs d'exemple pour un réseau domestique. Dans HAMNET, utilisez les adresses attribuées par le coordinateur responsable.

### Autres services réseau

| Service | Port | Activation | Utilité |
| --- | --- | --- | --- |
| Console réseau | TCP 2323 | `--netconsole on` | console par le réseau (ESP32) |
| KISS | TCP 8001 | `--kiss on` | connexion de programmes APRS (ESP32) |
| AppLink | TCP 8002 | d'abord `--passwd <password>`, puis `--applink on` | application par le réseau local au lieu du Bluetooth |
| UDP externe | UDP 1799 | `--extudpip <IP>`, puis `--extudp on` | messages et mesures en JSON |

Toutes les cartes n'offrent pas tous les services. Sur le RAK4631, AppLink et l'UDP externe s'excluent mutuellement. L'UDP externe n'accepte que l'adresse d'un seul ordinateur, pas `255.255.255.255`, voir [UDP externe](handbook/05-network-and-gateway.md#udp-externe). Sans `--passwd`, la console réseau est ouverte à tous, et AppLink ne peut pas être activé.

Une fois `--passwd` défini, un simple programme telnet ne peut plus se connecter à la console réseau ; utilisez `python3 tools/hmac_connect.py <IP address> --ask`, fourni dans le dépôt du firmware.

### Mots de passe et gestion à distance

Il existe trois accès distincts :

| Pour | Commande | Longueur | Oublié ? |
| --- | --- | --- | --- |
| Bluetooth | `--btcode` | 6 chiffres | en définir un nouveau par USB ; `000000` désactive la protection |
| Interface web | `--webpwd` | jusqu'à 19 caractères | en définir un nouveau par USB ou par l'application ; `none` le supprime |
| Console réseau, AppLink, gestion à distance, KISS (avec `--kiss auth on`) | `--passwd` | jusqu'à 14 caractères | en définir un nouveau par USB ou par l'application ; `none` le supprime, la console réseau et KISS n'en demandent alors plus |

La page de mise à jour (OTA) ne demande pas de mot de passe.

Une fois `--passwd` défini, `--remotemgmt on` autorise la gestion à distance par radio. Vous saisissez les commandes sur la page « Remote » de votre propre nœud, avec le mot de passe du nœud cible. Elles sont signées, pas chiffrées, et seule une sélection fixe est autorisée, par exemple le redémarrage, la puissance d'émission et l'activation ou l'arrêt de la passerelle. `--rmstrictsecurity on` (facultatif, désactivé par défaut) bloque les expéditeurs après des tentatives échouées.

> ⚠️ N'utilisez ces services que sur votre propre réseau ou dans HAMNET, et ne les exposez jamais sur Internet. Les connexions ne sont pas chiffrées.

## 6. Capteurs et fonctions complémentaires

Les capteurs s'activent un par un ; leurs valeurs sont envoyées avec la position ou en télémétrie. `--help` indique les capteurs pris en charge par une carte.

### Capteurs

| Capteur | Mesure | Commande |
| --- | --- | --- |
| BME280 | température, humidité, pression | `--bme on` |
| BMP280 | température, pression | `--bmp on` |
| BMP390 | température, pression | `--390 on` |
| BME680 | température, humidité, pression, gaz | `--680 on` |
| CCS811 | équivalent CO₂ | `--811 on` |
| AHT20, SHT21 | température, humidité | `--aht20 on`, `--sht21 on` |
| DS18B20, DHT11, DHT22 | température, DHT aussi l'humidité | `--onewire on`, pour DHT en plus `--dht 11` ou `--dht 22` |
| INA226 | tension, courant | `--ina226 on` |
| LTR390 (ESP32 uniquement, pas sur les cartes e-paper ni le T-Deck Pro) | indice UV | `--uv on` |
| Anémomètre (ESP32 uniquement, pas sur les cartes e-paper ni le T-Deck Pro) | vitesse du vent | `--wind on` |

`--showI2C` liste les périphériques I²C connectés, `--weather` affiche les valeurs actuelles. Corrigez les écarts avec `--tempoff in 1.5` (intérieur) ou `--tempoff out 1.5` (extérieur).

**Câblage (I²C).** Alimentez le capteur en 3,3 V et reliez-le aux broches SDA et SCL de la carte.

Les broches SDA et SCL de chaque carte, et les capteurs absents de son firmware : [tableau des broches](handbook/07-sensors-telemetry-weather.md#brancher-un-capteur).

**Capteur introuvable :**

1. `--showI2C` indique si quelque chose répond à l'adresse. Sinon, vérifiez l'alimentation, SDA et SCL.
2. Activez le capteur avec sa commande.
3. `--wx` affiche `found` ou `error` après le capteur ; pour l'INA226 seulement `on` ou `off`, où `off` juste après l'activation signifie non trouvé.

Adresses : BME280 en 0x76 (T-Echo : 0x77), BMP280 en 0x77, BME680 en 0x76 ou 0x77, BMP390 en 0x77, AHT20 en 0x38, INA226 en 0x40 (autres adresses : [INA226](handbook/07-sensors-telemetry-weather.md#ina226)). Si un BME280 ou un BMP280 se trouve à l'autre adresse, utilisez l'autre commande : `--bme on` cherche en 0x76, `--bmp on` en 0x77 ; le nœud reconnaît lui-même le type de capteur. Un BME680 ne peut pas être utilisé en même temps qu'un BME280 ou un BMP280.

### Station météo sur APRS-IS (ESP32)

Avec le Wi-Fi et Internet, le nœud envoie ses valeurs météo directement à APRS-IS. La station météo a besoin de son propre indicatif avec SSID, différent de celui du nœud.

```
--aprswxcall OE0XXX-13
--aprsis pass 12345
--aprswxint 10
--aprswx on
```

### Nœud de stockage

Un nœud de stockage (store node) garde les messages directs destinés à des stations momentanément injoignables. `--store own`, `list` ou `heard` détermine pour qui ; `--storetime` règle une durée de 1 à 168 heures, `--mbox` affiche le contenu. `list` utilise les indicatifs de `--storecall`. La boîte aux lettres n'existe que sur les cartes ESP32-S3 et sur les RAK4631, T114, T-Echo et Faketec, pas sur les cartes à ESP32 classique comme le T-Beam (SX1278, SX1262, SX1268), le LoRa32 V2.1 et le Heltec V2.

### Batterie et économie d'énergie

- `--lowpower on` abaisse la fréquence du processeur à 80 MHz (ESP32, sauf T-Deck et T-Deck Plus), sur les cartes plus anciennes après un redémarrage. Les Heltec V3, Wireless Stick V3, Wireless Paper, E22 avec ESP32-S3, LoRa32 V2.1 et T-Beam (SX1278, SX1262, SX1268) dorment en plus entre les paquets tant que le Wi-Fi et le GPS sont désactivés ; le LoRa32 et le T-Beam seulement si le Bluetooth l'est aussi.
- `--ble off` et `--wifi off` coupent des parties radio. Le Bluetooth reste encore actif 5 minutes après chaque redémarrage et demeure ainsi disponible comme accès. S'il ne doit rester aucun autre accès, le nœud refuse ; `--ble off confirm` ou `--wifi off confirm` coupe malgré tout.
- `--display off` éteint l'écran, `--display on` le rallume. Un appui sur le bouton ou un message entrant le réveille pour un court moment, mais pas les messages avec `--msgwake off`. Sur le Heltec Wireless Tracker, il faut v4.40a ou une version plus récente. Icônes et touches du T-Deck : [T-Deck et T-Deck Plus](handbook/08-devices-and-power-saving.md#t-deck-et-t-deck-plus).
- `--maxv 4.12` règle la tension qui correspond à 100 %.

Sur le **T-Beam 1W**, le firmware limite le réglage de la puissance d'émission selon l'alimentation : 19 dBm avec une batterie à 7,2 V ou plus, 18 dBm en dessous, 16 dBm sans batterie. L'amplificateur vient après, la puissance de sortie est donc d'autant plus élevée (environ 32 dBm mesurés avec le réglage 19).

### Buzzer

Un buzzer raccordé signale les messages, et les messages directs avec l'indicatif en morse. Sur les cartes ESP32, réglez d'abord la broche : `--beep pin <GPIO>`, puis `--beep on`. Le T-Deck et le T-Deck Plus ont leurs propres sons ; `--mute on` les coupe.

## 7. Référence des commandes

Cette sélection couvre l'utilisation normale. `--help` sur la console affiche la liste complète pour votre carte.

### Affichage

| Commande | Affiche |
| --- | --- |
| `--info` | nœud, firmware, données de base |
| `--pos` | position et heure |
| `--lora` | paramètres radio |
| `--mheard` | stations entendues, 12 heures |
| `--path` | chemins par expéditeur |
| `--neighbours` | matrice des voisins |
| `--weather` | température, humidité, pression |
| `--nodeset`, `--wifiset`, `--seset`, `--aprsset` | réglages du nœud, du réseau, des capteurs, d'APRS |

### Nœud

| Commande | Effet |
| --- | --- |
| `--setcall <callsign>` | indicatif avec SSID, redémarre |
| `--setname <name>` | nom de l'opérateur |
| `--setctry <code>` | pays et paramètres radio, redémarre |
| `--setgrc <n;n;…>` | jusqu'à six groupes |
| `--settz <rule>` | fuseau horaire avec heure d'été |
| `--utcoff <hours>` | décalage fixe par rapport à UTC, efface `--settz` |
| `--btcode <code>` | code Bluetooth, `000000` désactive la protection |
| `--reboot` | redémarrage |
| `--deepsleep` | veille profonde |
| `--cleanflash` | efface tous les réglages, redémarre |

### Radio et maillage

| Commande | Effet |
| --- | --- |
| `--txpower <dBm>` | puissance d'émission, la plage dépend de la carte |
| `--mesh on/off` | relayer les messages des autres |
| `--maxhop 1-6` | portée de vos propres textes en sauts, 4 par défaut |
| `--blockcall <list>` | bloquer des indicatifs, remplace toute la liste ; `none` l'efface |
| `--sendpos` | envoyer la position immédiatement |
| `--sendhey` | envoyer immédiatement la balise HEY |
| `--spectrum` | balayer le spectre (la plupart des cartes ESP32 avec SX126x ; pas les Heltec V4, EoRa-S3-400TB, E22 avec ESP32-S3, T-Deck Pro, T5 E-Paper) |

### APRS et position

| Commande | Effet |
| --- | --- |
| `--setlat`, `--setlon`, `--setalt` | position et altitude fixes |
| `--gps on/off` | récepteur GPS |
| `--track on/off` | SmartBeaconing |
| `--postime <s>` | intervalle des positions |
| `--symid <character>`, `--symcd <character>` | table de symboles et symbole APRS |
| `--aprscomment <text>` | commentaire, 25 octets sont émis |

### Réseau

| Commande | Effet |
| --- | --- |
| `--setssid`, `--setpwd` | identifiants Wi-Fi, `none` efface |
| `--wifiap on/off` | point d'accès du nœud |
| `--webserver on/off` | interface web |
| `--webpwd <password>` | mot de passe de l'interface web |
| `--gateway on/off` | mode passerelle |
| `--gateway srv <code>` | serveur de la passerelle |
| `--setnet auto/inet/hamnet` | réseau vers le serveur |
| `--passwd <password>` | mot de passe du nœud pour les services réseau et la gestion à distance |

Certaines valeurs du protocole sont figées dans les versions publiées et ne peuvent pas être modifiées, par exemple `--shortpath`, `--pingtime` et `--nbrrelay`. Le nœud répond alors `[ERR];locked`.

## 8. Dépannage

`--info`, `--lora` et `--mheard` permettent d'élucider la plupart des problèmes. Les plus fréquents sont en haut du tableau.

| Problème | À vérifier |
| --- | --- |
| La mise à jour est refusée | chargez la batterie ; en cas de `safeboot_too_old` ou `bootloader_dio`, utilisez le flasheur web. Autres [questions sur la mise à jour](#questions-fréquentes-sur-la-mise-à-jour) |
| Nœud invisible sur la carte MeshCom | [vérifier la position et la passerelle](#nœud-invisible-sur-la-carte-meshcom) |
| Aucune station dans `--mheard`, personne ne m'entend | [vérifier la réception, l'émission et l'antenne](#je-nentends-personne-personne-ne-mentend) |
| Wi-Fi sans adresse IP | 2,4 GHz, nom et mot de passe, WPA2, voir [Wi-Fi](#wi-fi-et-interface-web-esp32) |
| Interface web injoignable | `--webserver on`, identifiants Wi-Fi, redémarrage, adresse IP avec `--wifiset` |
| Passerelle absente du tableau de bord | `--gateway on`, serveur et `--setnet`, port UDP 1990 dans le pare-feu, ligne `Server:` dans `--info`, voir [passerelle](#configurer-une-passerelle) |
| Le GPS ne trouve pas de position | `--pos` affiche par exemple `SAT: 7 - fix - HDOP 1.4` ; `nofix` signifie pas encore de position utilisable. Elle ne compte qu'avec plus de 5 satellites et un HDOP inférieur à 6 (RAK4631 et Faketec : plus de 4, inférieur à 3 ; sur ces cartes et sur la page GPS du T-Deck Pro, le HDOP est affiché multiplié par 100, donc 140 signifie 1,4). Attendez plusieurs minutes à ciel ouvert |
| L'application ne s'appaire pas | se connecter dans l'application, supprimer l'ancien appairage, code Bluetooth, `--ble on`, une seule application, voir [Connecter l'application](#connecter-lapplication) |
| Écran éteint ou illisible | `--display on` ; sur OLED `--contrast 1-255` ; une image fantôme sur l'E290 indique le plus souvent un [mauvais fichier](handbook/08-devices-and-power-saving.md#cartes-à-écran-e-paper) ; les caractères absents de la police (comme les lettres polonaises) sont remplacés |
| La commande est refusée ou sans effet | commencer par deux traits d'union `--` sans espace entre eux et terminer par Entrée ; répéter les commandes perdues pendant une émission ; `--help` liste les commandes de la carte |
| L'indicatif est refusé | 9 caractères au maximum, SSID compris, écrit comme `OE0XXX-1` |
| Le message n'est pas envoyé | commencer par `::` sur la console ; pas vers votre propre indicatif |
| Un groupe reste vide | liste des groupes dans `--setgrc` ; le groupe 9 ne passe que par radio |
| Heure incorrecte | régler `--settz` ; l'heure vient du GPS, du réseau ou de la radio |
| `No connection to GitHub` avec `tls -9984` | la version v4.41a.12.24 et les versions antérieures ne connaissent pas le nouveau certificat de GitHub, surtout sur les cartes sans PSRAM comme le Heltec V3. Passez une fois, avec le flasheur web ou `--ota-update`, à une version plus récente que v4.41a.12.24 ; un redémarrage n'aide pas |

### Nœud invisible sur la carte MeshCom

- Sans position enregistrée et sans fix GPS, le nœud n'envoie pas de position. Vérifiez avec `--pos`, envoyez avec `--sendpos`.
- Une passerelle connectée au serveur doit entendre le nœud. Les positions ne parcourent que 2 sauts au maximum.
- La première position part de 100 à 130 secondes après le démarrage, puis toutes les 30 minutes par défaut. Si le nœud n'a à ce moment ni position enregistrée ni fix GPS, la tentative suivante n'a lieu qu'après cet intervalle ; dès que le fix est là, utilisez `--sendpos`.
- Avec `--gateway off`, le nœud émet toujours par radio, mais n'apparaît que si une autre passerelle l'entend. « HF-only » sur la carte MeshCom signifie : n'est pas une passerelle (état 12/2026).
- Pour une position moins précise, voir `--posprec` sous [Position et mode suivi](#position-et-mode-suivi).

### Je n'entends personne, personne ne m'entend

1. **Le nœud reçoit-il ?** `--mheard` et la ligne `RXSIL` dans `--info`, voir [vérifier la réception](handbook/04-radio-and-mesh.md#vérifier-la-réception).
2. **Émet-il ?** `--sendpos`, ou envoyez un message au groupe 9. Un ✓ dans l'interface web signifie qu'un autre nœud l'a entendu.
3. **Y a-t-il quelqu'un à portée ?** Consultez la [carte MeshCom](https://meshmap.oevsv.at/). Améliorez ensuite l'antenne : bonne bande, verticale, en extérieur et en hauteur, câble court. Cela apporte plus que la puissance d'émission.

### Signaler un problème

Merci de signaler les erreurs dans une [issue sur GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues), avec :

- la version et la date de build, la carte et la puce radio, la sortie de `--info`
- ce qui est activé (passerelle, GPS, capteurs) et la façon dont le nœud a été flashé (avec ou sans effacement)
- pour les problèmes Bluetooth, le téléphone et la version de l'application
- les étapes qui mènent au défaut
- un journal sous forme de fichier texte, enregistré à 115200 bauds avec le flasheur web ou un programme de terminal

Retirez-en d'abord les mots de passe, le code Bluetooth (ligne `BTCODE`), les indicatifs des autres et les positions.

## Sources

- [Firmware MeshCom sur GitHub](https://github.com/icssw-org/MeshCom-Firmware) : README, documents dans `docs/` et code source, commit `c009a43` du 30 décembre 2026
- [ICSSW : instructions MeshCom 4.0](https://icssw.org/en/meshcom-4-0-anleitungen/)
- [ICSSW : groupes](https://icssw.org/en/grc-gruppen-call)
- [ICSSW : gestion à distance](https://icssw.org/en/remote-fernverwaltung/)
- [Application MeshCom](https://icssw.org/en/meshcom-app)

Les indications sur les commandes proviennent du code source et n'ont pas été essayées sur un nœud.
