# Sensores, telemetría y meteorología

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · Actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado del [capítulo 6, Sensores y funciones adicionales](../USER_MANUAL.md#6-sensores-y-funciones-adicionales).

## Conectar un sensor

Los sensores I²C van a los pines SDA y SCL de la placa, además de GND y 3.3 V (comprueba la tensión del módulo del sensor).

| Placa | SDA | SCL | no está en el firmware |
| --- | --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (los mismos pines que la pantalla) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E213 | 39 | 38 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | todos los sensores I²C: el firmware no inicia el bus de sensores en esta placa (a fecha de 12/2026) |
| T-ETH-Elite | 17 | 18 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck, T-Deck Plus | 18 | 8 | BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck Pro | 13 | 14 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| E22 con ESP32-S3 | 8 | 9 | |
| E22 con ESP32, ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (I²C de WisBlock) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T5 E-Paper | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Heltec T114 | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |

En la RAK4631, Faketec y T-Echo, estos son los números de pin del firmware; no coinciden necesariamente con lo impreso en la placa. De 0 a 31 son P0.00 a P0.31; a partir de 32 empieza P1.00.

## No se encuentra el sensor

1. `--showi2c` muestra si el sensor responde en el bus. Si no: revisa la alimentación, SDA y SCL.
2. Activa el sensor; los comandos están en el [manual de usuario](../USER_MANUAL.md#sensores).
3. `--wx` muestra `found` o `error` detrás del sensor; en el INA226, solo `on` u `off`; `off` justo después de activarlo significa que no se ha encontrado.

| Sensor | Dirección I²C |
| --- | --- |
| BME280 | 0x76 con `--bme on` (T-Echo: 0x77) |
| BMP280 | 0x77 con `--bmp on` |
| BME680 | 0x76 o 0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- Si un BME280 o BMP280 da `error` aunque `--showi2c` lo muestre, está en la otra dirección. Usa entonces el otro comando: `--bme on` busca en 0x76 y `--bmp on` en 0x77 (T-Echo: los dos en 0x77). El nodo detecta por sí mismo el tipo de sensor.
- Un BME680 no funciona junto con un BME280 o BMP280: primero `--bmx off` y después `--680 on`. `--bmx off` también desactiva el BMP390; vuelve a activarlo después con `--390 on`.
- Con el BME680, solo puede responder una de las direcciones 0x76 y 0x77.

## Valorar las mediciones

- Si falla un sensor, la última temperatura buena sigue siendo válida otros 3 minutos. Después, las pantallas, la interfaz web y `--weather` muestran `--` en su lugar ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). La humedad y la presión siguen mostrando el último valor o 0. Si un BMP280, BME280, BMP390 o BME680 ya no responde en absoluto, también se queda la temperatura antigua y se sigue enviando. Si un valor no cambia durante horas, revisa el sensor y el cable.
- 0.0 °C es un valor medido normal y se envía ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- `--tempoff in` corrige el sensor principal; `--tempoff out`, el segundo. En la consola, usa el punto como separador decimal ([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201)).

## Interior o exterior

El sensor principal (BME280, DHT, AHT20 y otros) cuenta como temperatura interior. El segundo sensor cuenta como temperatura exterior: un DS18B20 o un SHT21. Si solo hay conectado un SHT21, la pantalla y la interfaz web muestran `--` como temperatura; el valor está en `--weather`, en `TOUT`. Si el sensor principal está colgado en el exterior, `--tempswap on` intercambia los dos campos en la baliza de posición ([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401)). La pantalla y la telemetría no cambian por ello.

## Cada sensor

### DHT11 y DHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

DHT y DS18B20 no están disponibles en T-Beam 1W, T3 S3, T-Connect Pro, T-Deck Pro, T114, T-Echo ni Faketec.

`--weather` distingue en la línea `ONEWIRE` los estados `found`, `read error`, `probing` y `not found` ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Según [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277), el DHT22 no se ha probado en hardware.

**Heltec V3: ¿ha desaparecido el sensor tras la actualización?** Las versiones de la v4.41a a la v4.42a.01.01 rechazan el GPIO 19 y vuelven a poner a 0 un 19 guardado. Las versiones más recientes lo aceptan de nuevo, pero hay que volver a introducir el pin. Hasta entonces:

1. Apaga el nodo y pasa el cable de datos al GPIO 4, 5 o 6.
2. Introduce `--onewire gpio 4` y después `--onewire on`.
3. Compruébalo con `--weather` pasado un minuto aproximadamente: un DS18B20 muestra su valor en la línea `TOUT`; un DHT, en `TEMP` y `HUM`. `DS18 (found)` por sí solo no demuestra que haya un sensor conectado.

Alimenta un DS18B20 con 3.3 V y pon una resistencia de 4.7 kOhm entre el cable de datos y 3.3 V.

### INA226

- Se puede usar en Heltec V3, Wireless Stick y Wireless Tracker desde [#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272).
- **Dirección:** las versiones hasta la v4.42a.01.01 solo buscan en 0x40. Si el módulo está en otra dirección, como 0x44, conecta sus pines de dirección A0 y A1 a GND; muchos módulos tienen puntos de soldadura para ello. Las versiones más recientes buscan de 0x40 a 0x4F.
- `--showI2C` solo conoce direcciones, no chips: puede listar como `SHT21` un módulo que está en 0x44.
- `--shunt` e `--imax` tienen que encajar: shunt por corriente máxima, 81.9 mV como máximo. Un `--imax` demasiado grande se rechaza ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)).
- Los valores solo aparecen en la posición con `--ina226 tx on` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

### Índice UV y anemómetro (ESP32)

No disponible en Vision Master E290 y E213, Wireless Paper, T-Deck Pro ni en las placas nRF52 (RAK4631, T114, T-Echo, Faketec).

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

El LTR390 va en el bus I²C. El anemómetro necesita un contacto reed en un pin libre; `--windcal` es la velocidad en km/h por cada pulso por segundo. Cuando se introdujeron, ninguna de las dos funciones se había probado con sensores reales; se agradecen los comentarios ([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)).

## Asignar pines con seguridad

`--onewire gpio`, `--button gpio`, `--analog gpio` y `--windpin` rechazan los pines que la placa ya usa ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)). Los pines libres de un ESP32 se pueden conmutar:

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## Telemetría por LoRa

Se envían hasta cinco valores como telemetría APRS. Los nombres, las unidades y los valores se corresponden en el mismo orden. No se envía nada hasta que estén configuradas las tres listas; `none` borra una lista:

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- Valores permitidos: `press`, `hum`, `temp`, `onewire`, `gasres`, `co2`, `batt`, `proz`, `vbus`, `vcurrent`, `qnh`, `uvindex`, `wind`, `gust`. `uvindex`, `wind` y `gust` solo existen en placas compatibles con UV y viento (véase más arriba).
- `--ptime` acepta de 5 a 120 minutos.
- En las placas ESP32, los primeros valores no llegan hasta después de unos cuatro intervalos; con `--ptime 15`, al cabo de una hora más o menos. Antes, el nodo envía los nombres, las unidades y la conversión. Esto se repite cada 20 valores.
- Un gateway envía su telemetría al servidor y no por LoRa. Solo va por LoRa si el servidor no responde. Con la v4.41a.12.24, en un gateway con conexión de red propia no va nunca por LoRa.
- Las tres listas y la vista previa están también en la interfaz web, en "Telemetry over LoRa" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Con `--parm` configurado, la posición ya no envía valores medidos: se omiten la batería, la altitud, el número de vecinos, la meteorología y los valores del INA226. `--posparmkeep on` mantiene la batería, la altitud y el número de vecinos ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Si eliges tú los valores de la posición con `--posvalues`, esto no te afecta.
- Antes de [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251), muchos nodos no enviaban en absoluto la telemetría configurada. Después de la actualización consume tiempo de transmisión; por eso, no elijas un intervalo demasiado corto.

## Informe meteorológico a APRS-IS (ESP32)

La configuración básica está en el [manual de usuario](../USER_MANUAL.md#estación-meteorológica-en-aprs-is-esp32). Además:

- `--aprswxfields` elige los valores; el predeterminado es `wind,gust,t:main,hum,b:qnh`. `t:second` toma la segunda sonda; `b:station`, la presión en la estación.
- `--aprswxint` acepta de 5 a 1440 minutos.
- `--sendaprswx` envía de inmediato; `--aprswx` muestra el estado.
- El nodo se niega a activarlo, e indica el motivo, si falta el indicativo meteorológico (`--aprswxcall`, no el del nodo), el passcode o el WiFi, o si no hay ningún valor medido seleccionado ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- En detalle: [aprs_is_wx.md](../../../aprs_is_wx.md).

APRS-IS es una red pública. La posición del informe se ve en todo el mundo; `--posprec` la redondea.

## Faltan valores en aprs.fi

Si aprs.fi muestra telemetría pero no meteorología, falta el [informe meteorológico a APRS-IS](#informe-meteorológico-a-aprs-is-esp32): solo `--aprswx on` envía los valores como estación meteorológica.

- Si falta la telemetría de varias estaciones a la vez, la causa no es tu nodo; el hueco en el historial se queda (a fecha de 12/2026).
- Si falta solo la de tu estación: `--tel` muestra los ajustes de telemetría (nombres, unidades, valores, intervalo), no los valores medidos. Los valores del INA226 solo salen en la posición con `--ina226 tx on`.
- Los valores de una estación meteorológica de otro fabricante se pueden introducir por [UDP externo](05-network-and-gateway.md#udp-externo).

---

← [Posición, GPS y modo de seguimiento](06-position-gps-track.md) · [Manual de usuario](../USER_MANUAL.md) · [Dispositivos, pantalla y ahorro de energía](08-devices-and-power-saving.md) →
