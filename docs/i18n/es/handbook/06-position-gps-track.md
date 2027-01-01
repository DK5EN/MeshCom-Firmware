# Posición, GPS y modo de seguimiento

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · Actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado del apartado [Posición y modo de seguimiento](../USER_MANUAL.md#posición-y-modo-de-seguimiento).

## GPS

- `--gps on` enciende el receptor. Lo que hace `--gps off` depende de la placa ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)): la T-Beam (salvo Supreme), T-Beam 1W, Heltec V4, Faketec, T-Deck Pro, E213 y E290 cortan la alimentación. La T114, T-Echo y T-Beam Supreme ponen el módulo en espera. En todas las demás placas, un módulo u-blox duerme y un L76K sigue funcionando. La consola indica el resultado: `module off`, `module asleep` o `module runs on`.
- **No se detecta el módulo:** `--setublox on` o `--setl76k on` se saltan la detección. Después, introduce `--reboot`. `--gps reset` vuelve a detectar el módulo GPS y a configurarlo; las placas con línea de reset lo reinician al hacerlo. El comando no restablece nada a los valores de fábrica. En la RAK4631 y la Faketec no hace nada mientras el GPS está en marcha, y en la T-Deck Pro no existe.
- **Fecha incorrecta:** los receptores antiguos dan a veces una fecha de unos 20 años atrás. La posición se acepta de todos modos; la hora, no ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).
- **Posición estable:** un filtro evita que un nodo parado vaya dando saltos. `--gpsfilter off` lo desactiva hasta el siguiente reinicio ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)). La RAK4631 y la Faketec no tienen este filtro.
- **Intervalo de transmisión:** `--postime` solo vale con el GPS apagado (`--gps off`); en las placas ESP32, también si no se ha encontrado ningún módulo GPS. Con el GPS encendido, el nodo transmite cada 30 minutos; en el modo de seguimiento, según el movimiento. En la RAK4631, T114, T-Echo y Faketec, introduce `--postime` solo después de `--gps off` o `--track off`, o reinicia el nodo después.

## Conectar y comprobar el GPS

`--pos` muestra el estado, por ejemplo `SAT: 7 - fix - HDOP 1.4`: número de satélites, recepción (`fix` o `nofix`, que significa que aún no hay una posición utilizable) y precisión (HDOP, cuanto menor, mejor).

- Una posición solo cuenta con al menos 6 satélites y HDOP inferior a 6. La RAK4631 y la Faketec exigen al menos 5 satélites y HDOP inferior a 3. Estas dos y la página GPS de la T-Deck Pro muestran el HDOP multiplicado por 100, así que 140 significa 1.4.
- Espera la primera posición al aire libre; puede tardar varios minutos.
- Sin receptor GPS: `--gps off` e introduce la posición con `--setlat`, `--setlon` y `--setalt`. La EoRa-S3, Wireless Paper y T5 E-Paper no tienen GPS en el firmware.
- Para buscar fallos, usa `--gpsdebug on` y después otra vez `--gpsdebug off`.

Un receptor externo se conecta cruzado: su salida (TX) al pin de recepción de la placa y su entrada (RX) al pin de transmisión.

| Placa | La placa recibe en el GPIO | La placa transmite en el GPIO |
| --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3, Vision Master E213 y E290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22 con ESP32-S3 | 16 | 15 |
| E22 con ESP32, ESP32 LoRa-APRS | 16 | 17 |

## Altitud y presión atmosférica

Todas las pantallas y balizas usan la misma altitud: la del GPS en cuanto es estable; si no, `--setalt` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

- `--setalt` acepta de -1000 a 40000 m. 0 es una altitud válida; `-1` borra la altitud.
- Si no se conoce la altitud, falta la presión reducida al nivel del mar (QNH). Por eso, las estaciones con sensor de presión y sin GPS necesitan `--setalt`.
- `--setpress` ajusta la base del barómetro a la altitud actual.

## Qué se envía con la posición

El comentario, el nombre y todos los valores comparten 100 bytes. Lo que no cabe se omite.

- `--aprscomment` guarda hasta 39 bytes, de los que 25 salen al aire ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- La batería, la altitud y el número de vecinos van siempre, si están disponibles.
- `--posvalues` elige los demás valores y su orden ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)):

```
--posvalues temp,hum,qnh
```

| Palabra clave | Valor |
| --- | --- |
| `temp`, `onewire` | temperatura, segunda sonda |
| `hum`, `press`, `qnh` | humedad, presión en la estación, presión al nivel del mar |
| `baroalt` | altitud a partir de la presión atmosférica |
| `gasres`, `co2` | resistencia del gas, CO₂ equivalente |
| `vbus`, `vcurrent` | tensión y corriente del INA226 |
| `uvindex` | índice UV |
| `digital` | entradas del MCP23017 |

`--posvalues none` omite todos los valores seleccionables; `--posvalues off` vuelve al valor predeterminado. En la interfaz web, la tarjeta "Position frame and Sensor Data" muestra una vista previa con contador de bytes.

## Modo de seguimiento

En el modo de seguimiento, el nodo transmite según el movimiento y los giros en la frecuencia de LoRa-APRS, 433.775 MHz. Con el país `PL`, las placas ESP32 usan 434.855 MHz; la RAK4631, T114, T-Echo y Faketec se quedan en 433.775 MHz. Con el país `868` y en la LoRa32 V2.1 no hay LoRa-APRS; la posición va entonces solo a la red MeshCom.

- Los iGates de LoRa-APRS en esta frecuencia reciben la baliza; los nodos MeshCom, no.
- La baliza lleva la ruta `WIDE1-1`. Por eso la retransmiten los digipeaters habituales de LoRa-APRS ([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179)).
- Entre posiciones automáticas pasan al menos 60 segundos; en marcha, por tanto, hay como máximo una baliza por minuto ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- En marcha, se envía además una posición normal a la red MeshCom cada 5 minutos, más o menos ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)). Si el nodo está parado, solo transmite cada 30 minutos, y entonces por las dos vías. Sin posición GPS válida, la posición va solo a la red MeshCom.
- Mientras el nodo transmite en la frecuencia de APRS, no oye MeshCom. Usa este modo solo en marcha.
- Cuando sales del modo con el botón, el GPS solo se apaga si lo había encendido el botón para el modo de seguimiento ([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350)).

**¿El icono del vehículo no gira en el mapa?** No es un fallo: MeshCom no envía ni la dirección ni la velocidad. Si necesitas ambas en el mapa, usa un rastreador (tracker) LoRa APRS específico para el vehículo.

`--gps autosymbol` elige el símbolo APRS según la velocidad; `--gps fixsymbol` mantiene el configurado.

## ¿Por qué no aparezco en el mapa?

Solo apareces en el mapa si el nodo tiene una posición y lo oye un gateway, o si el propio nodo es un gateway.

1. **¿Hay posición?** Compruébalo con `--pos`. Sin posición guardada y sin posición GPS válida, el nodo no envía ninguna.
2. **¿Se ha enviado?** `--sendpos` transmite de inmediato. Por sí sola, la primera posición sale unos 2 minutos después del arranque; después, cada 30 minutos mientras está parado (distinto con `--postime`, véase [GPS](#gps)). Si en ese momento aún faltaba la posición GPS, el siguiente intento no llega hasta pasado este intervalo.
3. **¿Hay un gateway al alcance?** Las posiciones se retransmiten 2 saltos como máximo. Si tu propio gateway está desactivado, solo apareces si te oye otro gateway del mismo servidor.

Un nodo del que no se sabe nada desde hace más de una hora aparece más pálido en el mapa de MeshCom (a fecha de 12/2026). Si solo quieres mostrar tu posición aproximada, sirve `--posprec`, véase [Posición y modo de seguimiento](../USER_MANUAL.md#posición-y-modo-de-seguimiento).

## Al oeste de Greenwich y al sur del ecuador

Antes de [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284), la distancia, el rumbo y las balizas de seguimiento eran incorrectos allí. Actualiza los nodos de estas zonas al menos a la versión 4.41a.12.24.

---

← [Red, gateway y gestión remota](05-network-and-gateway.md) · [Manual de usuario](../USER_MANUAL.md) · [Sensores, telemetría y meteorología](07-sensors-telemetry-weather.md) →
