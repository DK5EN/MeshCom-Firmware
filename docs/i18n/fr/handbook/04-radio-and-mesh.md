# Radio, maillage et voisinage

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · État au 31 décembre 2026 · Firmware 4.41a (`dev`)

Compléments au [chapitre 4, Utilisation](../USER_MANUAL.md#4-utilisation) et à la liste de commandes [Radio et maillage](../USER_MANUAL.md#radio-et-maillage).

## Relais des messages

- `--mesh on` relaie les messages des autres. Avec `--mesh off`, vos propres messages, la passerelle et la boîte aux lettres continuent de fonctionner ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--maxhop 1-6` règle le nombre de relais que traverse un de vos propres textes. La valeur par défaut est 4. Plus de sauts coûtent du temps d'émission dans tout le réseau.
- Un relais dont le récepteur est très bruité attend plus longtemps avant de relayer. Ainsi, les nœuds mieux placés passent d'abord (`--relaynoise`, activé par défaut, [#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Un relais se tait si tous ses voisins ont déjà le message. Cette décision est intégrée et non réglable ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).

## Pourquoi le chemin ne montre qu'une seule voie

**MeshCom n'a pas d'itinéraire fixe. Le chemin affiché appartient à une seule copie du message, et le message suivant peut passer ailleurs.**

- Chaque station qui entend un message et qui a le droit de le relayer peut le retransmettre. Le même message emprunte plusieurs chemins à la fois.
- Un nœud qui a déjà le message ignore toutes les copies suivantes. Seul le chemin de la première copie est affiché ; d'autres ont pu emprunter un chemin plus court ou meilleur.
- Cela change à chaque fois : tout dépend de qui entend l'émetteur à ce moment-là et de qui trouve le canal libre en premier.

Le chemin ne vous dit donc pas quelle liaison est la meilleure, ni qu'une station qui y figure est nécessaire. Pour tester une liaison directe, utilisez le [ping](03-messages-and-store-node.md#ping).

## Les balises et leur cadence

| Balise | Contenu | Intervalle |
| --- | --- | --- |
| Position | emplacement, batterie, mesures | toutes les 30 minutes ; réglable avec `--postime` si le GPS est désactivé |
| `HEY` | « je suis là », nombre de voisins | au démarrage, puis à un intervalle croissant de 1 à 30 minutes ; si le nombre de voisins change, l'intervalle repart du début ; omise si le nœud entend assez d'autres `HEY` |
| `HN` | qui le nœud entend directement, 8 entrées au maximum | toutes les 15 minutes, la première 5 minutes après le démarrage |

Une passerelle connectée au serveur envoie un `HEY` au moins toutes les 30 minutes environ. Les T-Deck, T-Deck Plus, E290 et le build `E22_XML-DevKitC` attendent chacun 10 minutes de plus.

Depuis [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417), tous les nœuds envoient `HN`, avec le SNR, et après la version 4.41a.12.24 aussi avec le RSSI ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Exception : si une cible de ping est réglée, le nœud n'envoie ni `HEY` ni `HN` (voir [Ping](03-messages-and-store-node.md#ping)). Les positions automatiques sont espacées d'au moins 60 secondes ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Observer ses voisins

| Commande | Affiche |
| --- | --- |
| `--mheard` | stations entendues au cours des 12 dernières heures, les plus récentes d'abord |
| `--path` | nombre de sauts et voisins par expéditeur |
| `--neighbours` | qui entend qui, sous forme de matrice |
| `--nbrreset` | efface la matrice et avec elle aussi MHeard et Path |

Les pages MHeard et Path de l'interface web affichent aussi la version de firmware de chaque station ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Un rapport `HN` avec RSSI est ignoré par la version 4.41a.12.24 et les versions antérieures ; ces entrées manquent alors dans leur matrice.

**Entrées de la liste des voisins** (pages « MHeard » et « Neighbours » de l'interface web) :

- **Hears me: yes, … dB (m'entend : oui) :** Le voisin a signalé qu'il vous entend, avec ce SNR.
- **Hears me: not reported (m'entend : non signalé) :** Aucun rapport de ce genre n'est encore arrivé. Cela ne veut pas dire qu'il ne vous entend pas. Un rapport `HN` ne cite que les 8 stations les plus fortes à partir de -16 dB de SNR ; les firmwares anciens et les nœuds ayant une cible de ping n'en envoient pas.
- **Cov :** nombre d'autres voisins directs qui entendent aussi cette station.
- **Role** ou **Relay role :** `Super` est le super nœud (voir plus bas). `Needed` (nécessaire) entend au moins une station qu'aucun autre voisin n'entend. `Redundant` (redondant) n'entend rien que les autres n'entendent aussi.
- **Super node in range (super nœud à portée) :** le voisin qui vous est le plus précieux comme relais. Il y a au moins 2 stations qu'il est seul à entendre, et au moins deux fois plus que pour le deuxième meilleur voisin. Sinon, l'affichage est `none`. C'est une simple information.

## Puissance d'émission

`--txpower` règle la puce radio, pas la puissance à l'antenne. Les cartes suivies d'un amplificateur sortent davantage.

| Cartes | Par défaut (dBm) | Autorisé (dBm) |
| --- | --- | --- |
| la plupart des cartes, comme les Heltec V3 et V4 | 22 | 1 à 22 |
| RAK4631, Faketec, E213, Wireless Paper | 22 | 2 à 22 |
| T-Deck Pro | 21 | 1 à 22 |
| T-Beam avec SX127x, LoRa32 V2.1 | 20 | 2 à 17 et 20 |
| ESP32 LoRa-APRS avec RA-01 | 10 | 2 à 17 et 20 |
| ESP32 LoRa-APRS avec E22 | 10 | 1 à 22 |
| Heltec V2 | 15 | 2 à 15 |
| T3-S3 V1.3, T-Connect Pro | 8 | 1 à 22 |
| T-Beam 1W | 8 | 1 à 22 réglables, 19 effectifs au maximum ; 18 ou 16 selon l'alimentation, voir [Batterie et économie d'énergie](../USER_MANUAL.md#batterie-et-économie-dénergie) |

20 dBm est un mode haute puissance sur les SX127x. Le fabricant n'y autorise que 1 % de temps d'émission au maximum ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)). Pour les relais à fort trafic, 17 dBm est le choix sûr.

**Amplificateur de puissance externe :** Le firmware ne documente aucune sortie de commutation pour un tel amplificateur. Réduisez la puissance de la puce radio autant que l'amplificateur l'exige. Plus de puissance d'émission sans meilleure réception ne sert pas à grand-chose : on vous entend loin, mais vous n'entendez pas les autres et vous les brouillez.

## Portée et antenne

Si vous n'entendez personne ou si personne ne vous entend, la cause est le plus souvent l'antenne ou l'emplacement. Vérifiez dans cet ordre :

1. **Le nœud reçoit-il ?** Voir [Vérifier la réception](#vérifier-la-réception), ainsi que `--mheard`.
2. **Émet-il ?** Entrez `--sendpos`. Ou envoyez un message au groupe 9 dans l'interface web : un ✓ signifie qu'un autre nœud vous a entendu.
3. **Y a-t-il quelqu'un à portée ?** Consultez la [carte MeshCom](https://meshmap.oevsv.at/).

L'antenne doit être verticale, en hauteur et si possible en extérieur, prévue pour la bonne bande, avec un câble court à faibles pertes. La hauteur et un horizon dégagé apportent plus que la puissance d'émission.

## Améliorer la réception

- `--setboostedgain on` augmente la sensibilité du récepteur et consomme un peu plus. Le nœud redémarre ensuite ; sur le T-Deck et le T-Deck Plus, entrez vous-même `--reboot`. Seules les cartes avec SX126x connaissent cette commande, et parmi elles pas les Heltec V4, EoRa-S3-400TB, E22 avec ESP32-S3 et T5 E-Paper.
- **Heltec V4.3 :** `--rxamp off` contourne l'amplificateur de réception si un émetteur puissant proche perturbe ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **T-Beam, LoRa32 V2.1, Heltec V2, RA-01 :** Avant [#1438](https://github.com/icssw-org/MeshCom-Firmware/pull/1438), le récepteur se coupait après un peu plus de 8 secondes sans trafic. Mettez impérativement ces cartes à jour.
- **EoRa-S3-400TB :** Le nœud détecte l'oscillateur du module radio au démarrage. `--radioosc` affiche le résultat ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). La commande n'existe qu'après la version 4.41a.12.24.

## Filtre de bande

Un filtre de bande n'a d'intérêt qu'à proximité d'un émetteur puissant, comme une antenne-relais de téléphonie mobile ou un émetteur de radiodiffusion. [Mesurez d'abord le plancher de bruit](#spectre). L'émetteur peut aussi se trouver sur une fréquence tout à fait différente : l'amplificateur de réception d'un utilisateur était saturé par un émetteur DAB vers 217 MHz, et un filtre à tronçon coaxial (stub) contre celui-ci a abaissé le plancher de bruit de 22 dB.

- Votre propre signal d'émission traverse aussi le filtre. Vérifiez la puissance admissible dans la fiche technique : beaucoup de petits filtres SAW supportent au plus 20 dBm, alors que la plupart des cartes émettent par défaut à 22 dBm. Réglez la puissance quelques dB sous la limite du filtre, par exemple `--txpower 17` pour un filtre de 20 dBm.
- Derrière un amplificateur de puissance, un petit filtre SAW ne convient pas. Cela vaut aussi pour les cartes à amplificateur intégré comme le T-Beam 1W : c'est alors la puissance de sortie qui compte, pas la valeur de `--txpower`.
- Un préamplificateur n'aide pas contre les perturbations.

## Spectre

« Scan now » dans l'interface web ou `--spectrum` mesure la plage autour de votre canal, avec `EU8` de 432 à 434 MHz. Le nœud ne reçoit pas pendant la mesure. Un signal étroit apparaît large d'environ 234 kHz, car le filtre de mesure a cette largeur ([#1388](https://github.com/icssw-org/MeshCom-Firmware/pull/1388), [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)). La mesure n'existe que sur les cartes ESP32 avec SX126x, mais pas sur les Heltec V4, EoRa-S3-400TB, E22 avec ESP32-S3, T-Deck Pro et T5 E-Paper. Les cartes non prises en charge répondent à `--spectrum` par `SCAN ERR`. Attention : la simple ouverture de la page « Spectrum » lance jusqu'à 10 mesures de suite. Un clic sur « Stop » met fin à la série.

**Quelle est une bonne valeur ?** Plus le plancher de bruit est bas, mieux c'est. Les valeurs reposent sur l'expérience, ce sont donc des estimations :

| Plancher de bruit dans le balayage | Appréciation |
| --- | --- |
| autour de -115 dBm | très calme |
| -110 à -105 dBm | normal en ville |
| -100 dBm et plus | chercher la cause : alimentations à découpage, lampes LED, ordinateurs, émetteurs puissants |

Les cartes avec amplificateur de réception, comme le T-Beam 1W, affichent des valeurs plus élevées. Ne comparez ces cartes qu'à elles-mêmes, par exemple à un autre emplacement d'antenne.

## Vérifier la réception

`--info` indique dans la ligne `RXSIL` les périodes sans aucune réception depuis le démarrage ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). De longues périodes malgré des voisins actifs révèlent un problème sur le nœud. `--loradebug on` affiche des détails, mais ralentit le nœud et doit être désactivé ensuite.

## Un nœud peut-il uniquement recevoir ?

Non, ce réglage n'existe pas. Même avec `--mesh off`, le nœud continue d'émettre : ses propres positions, `HEY`, `HN`, les accusés de réception et, en tant que passerelle, le trafic venant du serveur.

Voici comment il émet le moins possible :

- `--mesh off` : ne rien relayer
- `--gateway nopos` : en tant que passerelle, ne pas émettre de positions venant du serveur
- `--gps off` et `--postime 86400` : sa propre position une fois par jour seulement
- `--track off`

Même la puissance d'émission la plus faible (1 ou 2 dBm) reste une émission. Ne raccordez donc jamais le nœud à l'antenne d'un autre récepteur par un té ou un répartiteur, le récepteur peut être endommagé.

---

← [Messages, remise et nœuds de stockage](03-messages-and-store-node.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Réseau, passerelle et gestion à distance](05-network-and-gateway.md) →
