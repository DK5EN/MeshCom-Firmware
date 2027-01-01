# Messages, remise et nœuds de stockage

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · état au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant le [chapitre 4, Utilisation](../USER_MANUAL.md#4-utilisation) et la section [Nœud de stockage](../USER_MANUAL.md#nœud-de-stockage).

## Le parcours d'un message direct

1. Le nœud envoie le message et attend l'accusé de réception du destinataire.
2. Si aucun n'arrive, il répète jusqu'à trois fois à 40 secondes d'intervalle. Cela fait au total quatre émissions en un peu plus de deux minutes ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).
3. Le destinataire n'affiche le message qu'une fois, mais accuse réception de chaque répétition.
4. Si aucun accusé de réception n'arrive, le message est considéré comme échoué (✗).

Depuis [#1168](https://github.com/icssw-org/MeshCom-Firmware/pull/1168), chaque répétition porte un nouvel identifiant. Les relais la retransmettent donc de nouveau. De ce fait, des nœuds au firmware très ancien peuvent afficher le texte plusieurs fois.

Les messages à tous et aux groupes ne donnent lieu à aucun accusé de réception du destinataire.

Sur une passerelle, une ligne comme `OE0XXX-1 :ack358` peut apparaître dans l'application. Ce n'est pas un nouveau message, mais l'accusé de réception de votre message direct. Il est arrivé par le serveur.

## Longueur du texte

- La saisie dans l'application, l'interface web et le T-Deck se compte en octets : 149 octets, moins le destinataire pour les messages directs et de groupe. Une lettre accentuée prend 2 octets, un emoji le plus souvent 4 ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)).
- Avec un `--maxhop` élevé, le nœud refuse les textes très longs, car chaque relais allonge la trame. Auparavant, ils étaient tronqués en chemin ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)).
- Les caractères qu'un écran ne sait pas afficher sont translittérés, par exemple `ł` en `l` ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)). Le texte émis reste inchangé.

## File d'attente d'émission

Le nœud n'émet que si le canal est libre. En attendant, les messages patientent dans une file. L'interface web l'affiche sous « TX queue ».

| Ce qui attend | Expire après |
| --- | --- |
| vos propres textes et les messages dont l'accusé de réception est attendu | pas d'expiration liée à l'attente |
| textes relayés | 300 s |
| balises HEY | 180 s |
| positions | 120 s |
| accusés de réception relayés | 90 s |

Si vous envoyez trop et trop vite, votre propre nœud vous répond par des codes Q. Ils ne sont jamais émis par radio ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115), [#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)) :

| Message | Signification |
| --- | --- |
| `QRS` | envoyez plus lentement |
| `QRT` | cessez d'envoyer, file pleine |
| `QTA` | le message a été abandonné |
| `QRV` | de nouveau prêt |

## Le nœud de stockage en détail

Un nœud de stockage garde les messages directs destinés à des stations momentanément injoignables. Il les remet dès qu'il entend de nouveau directement le destinataire. Disponible sur les cartes ESP32-S3, RAK4631, T114, T-Echo et Faketec ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).

| Réglage | Effet | Par défaut |
| --- | --- | --- |
| `--store off` | désactivé | oui |
| `--store own` | destinataires ayant le même indicatif que le nœud, tous SSID | |
| `--store list` | indicatifs de `--storecall`, 16 au maximum | |
| `--store heard` | destinataires entendus au cours des 12 dernières heures | |
| `--storetime 1-168` | durée de conservation en heures | 24 |
| `--storeslots 1-50` | nombre d'emplacements | 50 |
| `--storenotice on/off` | avis `:sto` à l'expéditeur | activé |

Voici comment il remet les messages :

- neuf tentatives en un peu plus de sept minutes, puis une pause d'une heure
- au plus 20 actions par heure, et aucune si l'occupation du canal dépasse 25 %
- il s'arrête dès que le destinataire accuse réception ou qu'un autre nœud remet le même message

> ℹ️ La boîte aux lettres n'est conservée qu'en mémoire vive. Un redémarrage efface tous les messages en attente. Ce n'est pas non plus une archive à relire : on ne peut pas y retrouver d'anciens messages.

Une passerelle avec boîte aux lettres prend aussi en charge les messages directs venant du serveur ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Avec un firmware antérieur à [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257), un nœud de stockage pouvait répéter le même message pendant des heures ; merci de mettre à jour ces nœuds.

Pour votre propre trafic, `--store own` suffit le plus souvent. `--store heard` convient aux nœuds permanents bien situés.

## Ping

```
--pingcall OE0XXX-1
--ping start
--ping stop
--pingcall none
```

La cible est toujours un indicatif, pas un groupe ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). L'intervalle et le nombre sont fixes. Le résultat reste 10 secondes à l'écran ([#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280)). En mode suivi, le nœud n'envoie pas de pings, mais répond à ceux des autres ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

Tant qu'une cible de ping est réglée, le nœud n'envoie ni `HEY` ni `HN`, même après un redémarrage. `--ping stop` ne fait qu'arrêter les pings. Entrez donc `--pingcall none` après le test.

## Masquer le trafic indésirable

- `--blockcall OE0XXX` écarte tout ce qui vient de cet indicatif ou passe par lui, quel que soit le SSID ; `--blockcall OE0XXX-5` ne bloque que ce SSID. La saisie remplace toute la liste : 16 entrées au maximum, séparées par des virgules. `none` efface la liste, `--blockcall` seul l'affiche ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--nomsgall on` masque les messages à tous : à l'écran, dans l'application et dans l'interface web. Ils continuent d'être relayés.
- `--nopmother on` ne transmet pas les messages directs des autres stations à l'UDP externe ni à KISS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

---

← [Console, heure et réglages](02-console-clock-settings.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Radio, maillage et voisinage](04-radio-and-mesh.md) →
