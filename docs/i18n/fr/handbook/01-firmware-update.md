# Tenir le firmware à jour

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · état au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant le [chapitre 2, Installation](../USER_MANUAL.md#2-installation).

## Le firmware expire après 365 jours

> ⚠️ 365 jours après sa date de build, un nœud n'émet et ne reçoit plus. Une mise à jour fait repartir ce délai à zéro.

L'écran, l'interface web et `--info` le signalent à partir de 30 jours avant l'échéance. Ainsi, aucun nœud oublié avec un vieux firmware ne reste sur l'air sans surveillance ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Prévoyez donc une mise à jour par an pour les nœuds sans surveillance.

## Quelle méthode vous convient ?

| Méthode | Cartes | Quand |
| --- | --- | --- |
| Flasheur web par USB | ESP32 | première installation, nouveau bootloader ou nouveau Safeboot nécessaire |
| Auto Update | ESP32 avec accès à Internet | mise à jour normale à distance |
| Page OTA (Safeboot) | ESP32 | votre propre fichier de firmware, réseau sans Internet |
| Fichier UF2 par USB | RAK4631, T114, T-Echo, Faketec | toutes les mises à jour |

Les RAK4631, T114, T-Echo et Faketec ne se mettent à jour que sur place, par USB ou par Bluetooth avec l'application Nordic DFU. Cela ne fonctionne pas par le réseau maillé.

## Mise à jour sans effacement

**N'effacez pas (Erase) lors d'une mise à jour dans le flasheur web. C'est la condition pour que les réglages soient conservés.** L'Auto Update et la page OTA n'effacent rien.

L'effacement n'est nécessaire que si un autre firmware se trouvait auparavant sur la carte, si le nœud a encore une très ancienne organisation mémoire sans Safeboot, ou si les réglages sont devenus inutilisables. Reconfigurez ensuite le nœud.

## Revenir à la version précédente

C'est possible : installez l'ancien fichier depuis la [page des releases](https://github.com/icssw-org/MeshCom-Firmware/releases) avec le flasheur web, la page OTA ou sous forme de fichier UF2. L'Auto Update ne propose que des versions plus récentes. [Sauvegardez d'abord les réglages](02-console-clock-settings.md#sauvegarder-et-transférer-les-réglages), car une version plus ancienne ne les reprend pas toujours.

## Le nœud reste éteint ou muet après le flashage

En général, il suffit de flasher de nouveau avec le bon fichier. Pas à pas :

1. **ESP32, attendez quelques minutes.** Le nœud est peut-être dans Safeboot. Si le firmware est intact, Safeboot le relance après 3 minutes sans envoi de fichier. Sinon, renvoyez le fichier par la [page OTA](../USER_MANUAL.md#mise-à-jour-par-le-réseau-esp32).
2. **Après un flashage par USB**, appuyez une fois sur le bouton de reset, sans maintenir le bouton BOOT.
3. **Vérifiez le fichier :** la carte et la puce radio correspondent-elles ? Le T-Beam a des fichiers distincts pour les SX1278, SX1262 et SX1268, l'E290 pour [deux écrans](../USER_MANUAL.md#matériel-pris-en-charge). Flashez ensuite de nouveau avec le flasheur web par USB, sans Erase.
4. **T-Beam 1W** qui n'affiche plus après une mise à jour que le point d'accès du programme de mise à jour (il porte le nom de l'indicatif, ou `MeshCom-OTA` sans indicatif) : flashez une fois avec le flasheur web, voir `bootloader_dio` sous [Messages d'erreur](#messages-derreur).
5. **RAK4631 :** appuyez deux fois sur le bouton du module et [copiez de nouveau le fichier UF2](../USER_MANUAL.md#rak4631-t114-t-echo-faketec-fichier-uf2).

Si cela n'aide pas, enregistrez le journal de la console USB (115200 bauds) dans un fichier texte et [signalez le défaut](../USER_MANUAL.md#8-dépannage).

## Auto Update (ESP32)

Environ une fois par jour, le nœud interroge GitHub sur la dernière version et la signale. Elle n'est installée que sur commande ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Sur la page Info, un bouton vous guide à travers la vérification, le téléchargement et le redémarrage ; les commandes de la console figurent dans le [manuel utilisateur](../USER_MANUAL.md#mise-à-jour-depuis-le-canal-de-publication-esp32).

- L'image est vérifiée par SHA-256 et CRC avant d'être installée.
- `--autoupdate auto` est verrouillé. Les commandes `--autoupdate delay`, `day` et `time` enregistrent un calendrier qui ne déclenche rien en mode `notify`.
- Pendant la mise à jour, le Bluetooth est suspendu sur de nombreuses cartes. L'application se reconnecte ensuite ([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)).

### Messages d'erreur

| Message | Cause | Remède |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | GitHub a changé d'autorité de certification le 26 décembre 2026 ; un firmware antérieur à [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) ne la connaît pas | une fois le flasheur web ou la page OTA ; un redémarrage n'aide pas |
| `Not enough free memory` | trop peu de mémoire interne, surtout T-Deck avec son et ESP32 sans PSRAM | installer un firmware comprenant [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) |
| `safeboot_too_old` | le Safeboot en mémoire flash est trop ancien | flasheur web |
| `bootloader_dio` | ESP32-S3 avec un ancien bootloader | flasheur web |

Le premier message concerne surtout les cartes sans PSRAM, par exemple le Heltec V3 et le T-Beam. La version `v4.41a.12.24` ne contient pas encore la correction.

## Page OTA dans Safeboot (ESP32)

Safeboot est un petit firmware qui ne fait qu'accepter des mises à jour.

- Les fichiers destinés à une autre puce sont refusés, le nœud reste alors dans Safeboot ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Ce contrôle ne détecte pas une mauvaise carte équipée de la même puce. Vérifiez donc vous-même le nom du fichier.
- Outre `.bin`, Safeboot accepte aussi les fichiers compressés `.autoupdate` de la release ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- Les cartes e-paper n'atteignent de nouveau le programme de mise à jour qu'à partir de [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405). Auparavant, le nœud redémarrait dans le firmware normal ; seul le flasheur web aide alors.
- Ces fonctions font partie de Safeboot lui-même. Une mise à jour par le réseau ne renouvelle que le firmware, pas Safeboot. Un nouveau Safeboot n'arrive sur le nœud qu'avec le flasheur web ou `esptool`.

`--id` indique la carte et le nom du build, et donc le fichier qui convient.

## Bootloader et table de partitions selon la carte

Depuis [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442), les T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro et T-ETH-Elite ont leur propre bootloader et leur propre table de partitions : `bootloader-s3-16.bin` et `partitions-16MB.bin`. Si vous faites un flashage complet avec `esptool`, utilisez-les à la place des fichiers généraux. Les adresses restent les mêmes (bootloader `0x0000`, table de partitions `0x8000`). Les LilyGo T3 S3 V1.3 et EoRa-S3-400TB demandent `bootloader-s3-4.bin` avec le `partitions.bin` général. Toutes les autres cartes ESP32-S3 utilisent `bootloader-s3.bin` et `partitions.bin`, même si leur mémoire flash est plus grande. Le premier démarrage d'un T-Deck après le flasheur web est nettement plus long.

## À régler de nouveau après une mise à jour

Les réglages sont conservés avec toutes les versions citées ici. Exceptions, selon la version précédente :

| Concerne | Après la mise à jour | Raison |
| --- | --- | --- |
| T-Beam avec SX127x, LoRa32 V2.1, sur lesquels tournait le premier build de `v4.41a.12.24` du 25 décembre 2026 (la release a été reconstruite le même jour sous le même numéro) | si nécessaire `--txpower 20` (voir [puissance d'émission](04-radio-and-mesh.md)) | ce build limitait à 17 dBm et enregistrait la valeur ; le build actuel autorise de nouveau 20 dBm ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| INA226 volontairement désactivé | régler une fois de nouveau `--ina226 off` | ce n'est que maintenant que le réglage est enregistré durablement ([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| Valeurs de l'INA226 dans la position | `--ina226 tx on` | désormais désactivé par défaut ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Station sans GPS au niveau de la mer | `--setalt 0` | un 0 enregistré compte comme « non réglé » ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Heltec V3 et RAK4631 avec `--lowpower on` | si nécessaire, désactiver séparément le Wi-Fi, le GPS et l'écran | `--lowpower` ne les désactive plus en même temps ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| DHT11, DHT22, LPS22 avec correction | vérifier `--tempoff in` | la correction enregistrée prend maintenant effet ([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

Avant une mise à jour importante, [sauvegardez les réglages](02-console-clock-settings.md#sauvegarder-et-transférer-les-réglages).

---

[Manuel utilisateur](../USER_MANUAL.md) · [Console, heure et réglages](02-console-clock-settings.md) →
