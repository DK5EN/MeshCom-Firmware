# Capteurs, télémétrie et météo

[← Manuel utilisateur](../USER_MANUAL.md) · [Tous les chapitres détaillés](README.md) · État au 31 décembre 2026 · Firmware 4.41a (`dev`)

Chapitre détaillé complétant le [chapitre 6, Capteurs et fonctions complémentaires](../USER_MANUAL.md#6-capteurs-et-fonctions-complémentaires).

## Brancher un capteur

Les capteurs I²C se branchent sur les broches SDA et SCL de la carte, plus GND et 3,3 V (vérifiez la tension du module capteur).

| Carte | SDA | SCL | absents du firmware |
| --- | --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (mêmes broches que l'écran) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E213 | 39 | 38 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | tous les capteurs I²C : le firmware ne démarre pas le bus des capteurs sur cette carte (état 12/2026) |
| T-ETH-Elite | 17 | 18 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck, T-Deck Plus | 18 | 8 | BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck Pro | 13 | 14 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| E22 avec ESP32-S3 | 8 | 9 | |
| E22 avec ESP32, ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (WisBlock I²C) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T5 E-Paper | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Heltec T114 | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |

Sur les RAK4631, Faketec et T-Echo, ce sont les numéros de broche du firmware ; ils ne correspondent pas forcément au marquage de la carte. 0 à 31 sont P0.00 à P0.31, à partir de 32 commence P1.00.

## Le capteur n'est pas trouvé

1. `--showi2c` indique si le capteur répond sur le bus. Sinon : vérifiez l'alimentation, SDA et SCL.
2. Activez le capteur, les commandes figurent dans le [manuel utilisateur](../USER_MANUAL.md#capteurs).
3. `--wx` affiche `found` ou `error` après le capteur ; pour l'INA226 seulement `on` ou `off`, `off` juste après l'activation signifie non trouvé.

| Capteur | Adresse I²C |
| --- | --- |
| BME280 | 0x76 avec `--bme on` (T-Echo : 0x77) |
| BMP280 | 0x77 avec `--bmp on` |
| BME680 | 0x76 ou 0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- Si un BME280 ou un BMP280 signale `error` alors que `--showi2c` l'affiche, il se trouve à l'autre adresse. Utilisez alors l'autre commande : `--bme on` cherche en 0x76, `--bmp on` en 0x77 (T-Echo : les deux en 0x77). Le nœud détecte lui-même le type de capteur.
- Un BME680 ne fonctionne pas avec un BME280 ou un BMP280 : d'abord `--bmx off`, puis `--680 on`. `--bmx off` désactive aussi le BMP390 ; réactivez-le ensuite avec `--390 on`.
- Avec le BME680, une seule des adresses 0x76 et 0x77 doit répondre.

## Interpréter les mesures

- Si un capteur tombe en panne, la dernière bonne température reste valable encore 3 minutes. Ensuite, les écrans, l'interface web et `--weather` affichent `--` à sa place ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). L'humidité et la pression continuent d'afficher la dernière valeur ou 0. Si un BMP280, BME280, BMP390 ou BME680 ne répond plus du tout, l'ancienne température reste elle aussi et continue d'être envoyée. Si une valeur ne change pas pendant des heures, vérifiez le capteur et le câble.
- 0,0 °C est une mesure normale et elle est envoyée ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- `--tempoff in` corrige le capteur principal, `--tempoff out` le second. Sur la console, utilisez le point comme séparateur décimal ([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201)).

## Intérieur ou extérieur

Le capteur principal (BME280, DHT, AHT20 et autres) compte comme température intérieure. Le second capteur compte comme température extérieure : un DS18B20 ou un SHT21. Si seul un SHT21 est branché, l'écran et l'interface web affichent `--` pour la température ; la valeur se trouve dans `--weather` sous `TOUT`. Si le capteur principal est installé dehors, `--tempswap on` échange les deux champs dans la balise de position ([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401)). L'écran et la télémétrie n'en sont pas modifiés.

## Capteurs particuliers

### DHT11 et DHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

DHT et DS18B20 ne sont pas disponibles sur les T-Beam 1W, T3 S3, T-Connect Pro, T-Deck Pro, T114, T-Echo et Faketec.

`--weather` distingue les états `found`, `read error`, `probing` et `not found` dans la ligne `ONEWIRE` ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Selon [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277), le DHT22 n'a pas été testé sur du matériel.

**Heltec V3 : capteur disparu après la mise à jour ?** Les versions v4.41a à v4.42a.01.01 refusent le GPIO 19 et remettent à 0 un 19 enregistré. Les versions plus récentes l'acceptent de nouveau, mais la broche doit être saisie une nouvelle fois. En attendant :

1. Éteignez le nœud et déplacez le fil de données sur le GPIO 4, 5 ou 6.
2. Entrez `--onewire gpio 4`, puis `--onewire on`.
3. Vérifiez avec `--weather` après environ une minute : un DS18B20 affiche sa valeur dans la ligne `TOUT`, un DHT dans `TEMP` et `HUM`. `DS18 (found)` à lui seul ne prouve pas qu'un capteur est raccordé.

Alimentez un DS18B20 en 3,3 V et placez une résistance de 4,7 kOhm entre le fil de données et le 3,3 V.

### INA226

- Utilisable sur les Heltec V3, Wireless Stick et Wireless Tracker depuis [#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272).
- **Adresse :** les versions jusqu'à v4.42a.01.01 ne cherchent qu'en 0x40. Si le module est à une autre adresse, par exemple 0x44, reliez ses broches d'adresse A0 et A1 à GND ; beaucoup de modules ont des pastilles à souder pour cela. Les versions plus récentes cherchent de 0x40 à 0x4F.
- `--showI2C` ne connaît que des adresses, pas des puces : il peut indiquer un module en 0x44 comme `SHT21`.
- `--shunt` et `--imax` doivent être cohérents : shunt multiplié par courant maximal, 81,9 mV au plus. Un `--imax` trop grand est refusé ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)).
- Les valeurs n'apparaissent dans la position qu'avec `--ina226 tx on` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

### Indice UV et anémomètre (ESP32)

Non disponible sur les Vision Master E290 et E213, Wireless Paper, T-Deck Pro et les cartes nRF52 (RAK4631, T114, T-Echo, Faketec).

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

Le LTR390 se branche sur le bus I²C. L'anémomètre a besoin d'un contact reed sur une broche libre ; `--windcal` est la vitesse en km/h pour une impulsion par seconde. Ces deux fonctions n'avaient pas été testées avec de vrais capteurs lors de leur introduction, les retours sont bienvenus ([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)).

## Affecter les broches sans risque

`--onewire gpio`, `--button gpio`, `--analog gpio` et `--windpin` refusent les broches que la carte utilise déjà ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)). Les broches libres d'un ESP32 peuvent être commutées :

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## Télémétrie par LoRa

Jusqu'à cinq valeurs partent en télémétrie APRS. Les noms, les unités et les valeurs se correspondent dans le même ordre. Rien n'est envoyé tant que les trois listes ne sont pas réglées ; `none` efface une liste :

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- Valeurs autorisées : `press`, `hum`, `temp`, `onewire`, `gasres`, `co2`, `batt`, `proz`, `vbus`, `vcurrent`, `qnh`, `uvindex`, `wind`, `gust`. `uvindex`, `wind` et `gust` n'existent que sur les cartes prenant en charge l'UV et le vent (voir plus haut).
- `--ptime` accepte de 5 à 120 minutes.
- Sur les cartes ESP32, les premières valeurs n'arrivent qu'après environ quatre intervalles, donc au bout d'une heure à peu près avec `--ptime 15`. Avant cela, le nœud envoie les noms, les unités et la conversion. Cela se répète toutes les 20 valeurs.
- Une passerelle envoie sa télémétrie au serveur et non par LoRa. Ce n'est que si le serveur ne répond pas qu'elle part par LoRa. Avec v4.41a.12.24, sur une passerelle ayant sa propre connexion réseau, elle ne part jamais par LoRa.
- Les trois listes et l'aperçu se trouvent aussi dans l'interface web sous « Telemetry over LoRa » ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Si `--parm` est réglé, la position n'envoie plus de mesures : la batterie, l'altitude, le nombre de voisins, la météo et les valeurs de l'INA226 sont omis. `--posparmkeep on` conserve la batterie, l'altitude et le nombre de voisins ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Si vous choisissez vous-même les valeurs de la position avec `--posvalues`, cela ne vous concerne pas.
- Avant [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251), de nombreux nœuds n'envoyaient pas du tout leur télémétrie configurée. Après la mise à jour, elle occupe du temps d'émission ; ne choisissez donc pas un intervalle trop court.

## Bulletin météo vers APRS-IS (ESP32)

La configuration de base figure dans le [manuel utilisateur](../USER_MANUAL.md#station-météo-sur-aprs-is-esp32). En complément :

- `--aprswxfields` choisit les valeurs, le réglage par défaut est `wind,gust,t:main,hum,b:qnh`. `t:second` prend la seconde sonde, `b:station` la pression à la station.
- `--aprswxint` accepte de 5 à 1440 minutes.
- `--sendaprswx` envoie immédiatement, `--aprswx` affiche l'état.
- Le nœud refuse l'activation, en indiquant le motif, si l'indicatif météo (`--aprswxcall`, pas celui du nœud), le passcode ou le Wi-Fi manque, ou si aucune mesure n'est choisie ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- En détail : [aprs_is_wx.md](../../../aprs_is_wx.md).

APRS-IS est un réseau public. La position du bulletin est visible dans le monde entier ; `--posprec` l'arrondit.

## Des valeurs manquent sur aprs.fi

Si aprs.fi affiche la télémétrie mais pas la météo, il manque le [bulletin météo vers APRS-IS](#bulletin-météo-vers-aprs-is-esp32) : seul `--aprswx on` transmet les valeurs météo en tant que station météo.

- Si la télémétrie manque pour plusieurs stations en même temps, la cause n'est pas votre propre nœud ; le trou dans l'historique demeure (état 12/2026).
- Si elle ne manque que pour votre propre station : `--tel` affiche les réglages de télémétrie (noms, unités, valeurs, intervalle), pas les mesures. Les valeurs de l'INA226 ne partent dans la position qu'avec `--ina226 tx on`.
- Les valeurs d'une station météo tierce peuvent être injectées par l'[UDP externe](05-network-and-gateway.md#udp-externe).

---

← [Position, GPS et mode suivi](06-position-gps-track.md) · [Manuel utilisateur](../USER_MANUAL.md) · [Appareils, écran et économie d'énergie](08-devices-and-power-saving.md) →
