# Chapitres détaillés du manuel utilisateur

<!-- translation-note -->

[English](../../../handbook/README.md) · [Deutsch](../../../handbuch/README.md) · [Italiano](../../it/handbook/README.md) · **Français** · [Polski](../../pl/handbook/README.md) · [Español](../../es/handbook/README.md) · [Português](../../pt/handbook/README.md) · [Ελληνικά](../../el/handbook/README.md) · [日本語](../../ja/handbook/README.md)

> Cette traduction a été réalisée par une IA à partir de l'original anglais et n'a pas encore été relue par une personne de langue maternelle française. En cas de doute, la [version anglaise](../../../handbook/README.md) fait foi.

<!-- /translation-note -->

[← Manuel utilisateur](../USER_MANUAL.md) · état au 31 décembre 2026 · Firmware 4.41a (`dev`)

Le manuel utilisateur décrit l'installation et l'utilisation courante. Ces documents y ajoutent des détails tirés des pull requests (PR) fusionnées. Les numéros comme #1453 mènent à la PR correspondante.

| Document | Contenu | Chapitre du manuel |
| --- | --- | --- |
| [Tenir le firmware à jour](01-firmware-update.md) | Expiration après 365 jours, Auto Update, messages d'erreur, étapes à suivre après la mise à jour | [2](../USER_MANUAL.md#2-installation) |
| [Console, heure et réglages](02-console-clock-settings.md) | Redémarrages, sources horaires, confidentialité, réinitialisation | [3](../USER_MANUAL.md#3-première-configuration) |
| [Messages, remise et nœuds de stockage](03-messages-and-store-node.md) | Répétitions, longueur du texte, file d'attente, boîte aux lettres, ping | [4](../USER_MANUAL.md#4-utilisation) |
| [Radio, maillage et voisinage](04-radio-and-mesh.md) | Relais, balises, voisins, puissance d'émission, spectre | [4](../USER_MANUAL.md#4-utilisation) |
| [Réseau, passerelle et gestion à distance](05-network-and-gateway.md) | Panne du serveur, mode réseau, interface web, AppLink, UDP, KISS, gestion à distance | [5](../USER_MANUAL.md#5-réseau-passerelle-et-hamnet) |
| [Position, GPS et mode suivi](06-position-gps-track.md) | GPS, altitude, contenu de la balise, suivi | [4](../USER_MANUAL.md#position-et-mode-suivi) |
| [Capteurs, télémétrie et météo](07-sensors-telemetry-weather.md) | Les différents capteurs, broches, télémétrie, APRS-IS | [6](../USER_MANUAL.md#6-capteurs-et-fonctions-complémentaires) |
| [Appareils, écran et économie d'énergie](08-devices-and-power-saving.md) | Consommation, batterie, T114, T-Deck, cartes géographiques, buzzer, LED | [4 et 6](../USER_MANUAL.md#batterie-et-économie-dénergie) |

Les PR closes jusqu'à la [#1464](https://github.com/icssw-org/MeshCom-Firmware/pull/1464) ont été dépouillées. Beaucoup de PR anciennes n'ont pas de description et n'ont rien pu apporter. Lorsque des PR se contredisent, c'est le code de la branche `dev`, commit `c009a43`, qui fait foi. Rien de tout cela n'a été essayé sur un appareil pour ces documents.
