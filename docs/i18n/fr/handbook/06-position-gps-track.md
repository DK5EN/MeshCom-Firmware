# Position, GPS et mode suivi

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · État au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant la section [Position et mode suivi](../USER_MANUAL.md#position-et-mode-suivi).

## GPS

- `--gps on` active le récepteur. L'effet de `--gps off` dépend de la carte ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) : les T-Beam (sauf Supreme), T-Beam 1W, Heltec V4, Faketec, T-Deck Pro, E213 et E290 coupent l'alimentation. Les T114, T-Echo et T-Beam Supreme mettent le module en veille. Sur toutes les autres cartes, un module u-blox s'endort, un L76K continue de fonctionner. La console indique le résultat : `module off`, `module asleep` ou `module runs on`.
- **Module non détecté :** `--setublox on` ou `--setl76k on` saute la détection. Entrez ensuite `--reboot`. `--gps reset` relance la détection et la configuration du module GPS ; les cartes équipées d'une ligne de reset le redémarrent à cette occasion. La commande ne rétablit aucun réglage d'usine. Sur les RAK4631 et Faketec, elle est sans effet tant que le GPS fonctionne, et sur le T-Deck Pro elle n'existe pas.
- **Date incorrecte :** Les récepteurs anciens annoncent parfois une date environ 20 ans dans le passé. La position est tout de même reprise, pas l'heure ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).
- **Position stable :** Un filtre empêche la position d'un nœud immobile de sautiller. `--gpsfilter off` le désactive jusqu'au prochain redémarrage ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)). Les RAK4631 et Faketec n'ont pas ce filtre.
- **Intervalle d'émission :** `--postime` ne s'applique que si le GPS est désactivé (`--gps off`), sur les cartes ESP32 aussi si aucun module GPS n'a été trouvé. Avec le GPS activé, le nœud émet toutes les 30 minutes, en mode suivi selon le déplacement. Sur les RAK4631, T114, T-Echo et Faketec, n'entrez `--postime` qu'après `--gps off` ou `--track off`, ou redémarrez ensuite le nœud.

## Brancher et vérifier le GPS

`--pos` affiche l'état, par exemple `SAT: 7 - fix - HDOP 1.4` : nombre de satellites, réception (`fix` ou `nofix`, c'est-à-dire pas encore de position utilisable) et précision (HDOP, plus il est petit, mieux c'est).

- Une position ne compte qu'avec au moins 6 satellites et un HDOP inférieur à 6. Les RAK4631 et Faketec exigent au moins 5 satellites et un HDOP inférieur à 3. Ces deux cartes et la page GPS du T-Deck Pro affichent le HDOP multiplié par 100, donc 140 signifie 1,4.
- Attendez le premier fix en extérieur, cela peut prendre plusieurs minutes.
- Sans récepteur GPS : `--gps off`, puis saisissez la position avec `--setlat`, `--setlon` et `--setalt`. Les EoRa-S3, Wireless Paper et T5 E-Paper n'ont pas de GPS dans le firmware.
- Pour chercher une panne, utilisez `--gpsdebug on`, puis de nouveau `--gpsdebug off`.

Un récepteur externe se branche en croisé : sa sortie (TX) sur la broche de réception de la carte, son entrée (RX) sur la broche d'émission.

| Carte | La carte reçoit sur GPIO | La carte émet sur GPIO |
| --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3, Vision Master E213 et E290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22 avec ESP32-S3 | 16 | 15 |
| E22 avec ESP32, ESP32 LoRa-APRS | 16 | 17 |

## Altitude et pression atmosphérique

Tous les affichages et toutes les balises utilisent la même altitude : celle du GPS dès qu'elle est stable, sinon `--setalt` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

- `--setalt` accepte de -1000 à 40000 m. 0 est une altitude valable, `-1` efface l'altitude.
- Sans altitude connue, la pression ramenée au niveau de la mer (QNH) manque. Les stations avec capteur de pression et sans GPS ont donc besoin de `--setalt`.
- `--setpress` cale la référence du baromètre sur l'altitude actuelle.

## Ce qui part avec la position

Le commentaire, le nom et toutes les valeurs se partagent 100 octets. Ce qui n'y tient pas est omis.

- `--aprscomment` enregistre jusqu'à 39 octets, 25 sont émis ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- La batterie, l'altitude et le nombre de voisins partent toujours, s'ils sont disponibles.
- `--posvalues` choisit les autres valeurs et leur ordre ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) :

```
--posvalues temp,hum,qnh
```

| Mot-clé | Valeur |
| --- | --- |
| `temp`, `onewire` | température, seconde sonde |
| `hum`, `press`, `qnh` | humidité, pression à la station, pression au niveau de la mer |
| `baroalt` | altitude déduite de la pression |
| `gasres`, `co2` | résistance de gaz, équivalent CO₂ |
| `vbus`, `vcurrent` | tension et courant de l'INA226 |
| `uvindex` | indice UV |
| `digital` | entrées du MCP23017 |

`--posvalues none` omet toutes les valeurs au choix, `--posvalues off` revient au réglage par défaut. Dans l'interface web, l'encadré « Position frame and Sensor Data » montre un aperçu avec un compteur d'octets.

## Mode suivi

En mode suivi, le nœud émet en fonction du déplacement et des virages sur la fréquence LoRa-APRS 433,775 MHz. Avec le pays `PL`, les cartes ESP32 utilisent 434,855 MHz ; les RAK4631, T114, T-Echo et Faketec restent sur 433,775 MHz. Avec le pays `868` et sur le LoRa32 V2.1, il n'y a pas de LoRa-APRS, la position ne part alors que dans le réseau MeshCom.

- Les iGates LoRa-APRS sur cette fréquence reçoivent la balise, les nœuds MeshCom non.
- La balise porte le chemin `WIDE1-1`. Les digipeaters LoRa-APRS courants la retransmettent donc ([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179)).
- Les positions automatiques gardent un écart d'au moins 60 secondes, donc au plus une balise par minute en déplacement ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- En déplacement, une position normale part en plus dans le réseau MeshCom environ toutes les 5 minutes ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)). Si le nœud est immobile, il n'émet que toutes les 30 minutes, alors par les deux voies. Sans fix GPS, la position ne part que dans le réseau MeshCom.
- Pendant que le nœud émet sur la fréquence APRS, il n'entend pas MeshCom. N'utilisez ce mode qu'en déplacement.
- Lorsque vous quittez le mode avec le bouton, le GPS ne s'éteint que si le bouton l'avait activé pour le mode suivi ([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350)).

**L'icône du véhicule ne tourne pas sur la carte ?** Ce n'est pas un défaut : MeshCom n'envoie ni la direction ni la vitesse. Si vous avez besoin des deux sur la carte, utilisez un traceur LoRa APRS dédié pour le véhicule.

`--gps autosymbol` choisit le symbole APRS selon la vitesse, `--gps fixsymbol` garde celui qui est configuré.

## Pourquoi ne suis-je pas sur la carte MeshCom ?

Vous n'apparaissez sur la carte que si le nœud a une position et qu'une passerelle l'entend, ou si le nœud est lui-même une passerelle.

1. **Y a-t-il une position ?** Vérifiez avec `--pos`. Sans position enregistrée et sans fix GPS, le nœud n'en envoie pas.
2. **A-t-elle été envoyée ?** `--sendpos` émet immédiatement. D'elle-même, la première position part environ 2 minutes après le démarrage, ensuite toutes les 30 minutes à l'arrêt (autrement avec `--postime`, voir [GPS](#gps)). Si le fix GPS manquait encore à ce moment, la tentative suivante n'a lieu qu'après cet intervalle.
3. **Une passerelle à portée ?** Les positions sont relayées sur 2 sauts au maximum. Si votre propre passerelle est désactivée, vous n'apparaissez que si une autre passerelle du même serveur vous entend.

Un nœud qui n'a pas été signalé depuis plus d'une heure apparaît plus pâle sur la carte MeshCom (état 12/2026). Si vous ne voulez montrer votre position qu'approximativement, `--posprec` aide, voir [Position et mode suivi](../USER_MANUAL.md#position-et-mode-suivi).

## À l'ouest de Greenwich et au sud de l'équateur

Avant [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284), la distance, l'azimut et les balises de suivi y étaient faux. Merci de mettre les nœuds de ces régions au moins à la version 4.41a.12.24.

---

← [Réseau, passerelle et gestion à distance](05-network-and-gateway.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Capteurs, télémétrie et météo](07-sensors-telemetry-weather.md) →
