# Radio, malla y vecindario

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · Actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Más detalles sobre el [capítulo 4, Uso](../USER_MANUAL.md#4-uso) y la lista de comandos [Radio y malla](../USER_MANUAL.md#radio-y-malla).

## Retransmisión

- `--mesh on` retransmite los mensajes de otros. Con `--mesh off` siguen funcionando tus propios mensajes, el gateway y el buzón ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--maxhop 1-6` fija por cuántos nodos retransmisores pasa un texto tuyo. El valor predeterminado es 4. Más saltos cuestan tiempo de transmisión en toda la red.
- Un nodo retransmisor con mucho ruido en el receptor espera más antes de retransmitir. Así les toca primero a los nodos mejor situados (`--relaynoise`, activado de fábrica, [#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Un nodo retransmisor se calla si todos sus vecinos ya tienen el mensaje. Esta decisión está integrada y no se puede cambiar ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).

## Por qué la ruta muestra solo un camino

**MeshCom no tiene ninguna ruta fija. La ruta que se muestra pertenece a una sola copia del mensaje, y el siguiente mensaje puede seguir otro camino.**

- Cualquier estación que oiga un mensaje y tenga permiso para retransmitirlo puede reenviarlo. El mismo mensaje viaja por varios caminos a la vez.
- Un nodo que ya tiene el mensaje descarta todas las copias posteriores. Solo se muestra la ruta de la primera copia; otras pueden haber seguido un camino más corto o mejor.
- Cambia cada vez: depende de quién oiga al remitente en ese momento y de quién encuentre antes el canal libre.

Así que la ruta no te dice qué enlace es el mejor, ni que una estación que aparece en ella sea necesaria. Para probar un enlace directo, usa [Ping](03-messages-and-store-node.md#ping).

## Las balizas y sus intervalos

| Baliza | Contenido | Intervalo |
| --- | --- | --- |
| Posición | ubicación, batería, valores medidos | cada 30 minutos; con el GPS apagado, ajustable con `--postime` |
| `HEY` | "estoy aquí", número de vecinos | al arrancar y después a intervalos crecientes de 1 a 30 minutos; si cambia el número de vecinos, el intervalo empieza otra vez desde el principio; se omite si el nodo oye suficientes `HEY` de otros |
| `HN` | a quién oye directamente el nodo, 8 entradas como máximo | cada 15 minutos, la primera 5 minutos después del arranque |

Un gateway conectado al servidor envía un `HEY` al menos cada 30 minutos, más o menos. La T-Deck, la T-Deck Plus, la E290 y la compilación `E22_XML-DevKitC` esperan cada vez 10 minutos más.

Desde [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417) todos los nodos envían `HN`, con SNR, y después de la versión 4.41a.12.24 también con RSSI ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Excepción: si hay un destino de ping configurado, el nodo no envía ni `HEY` ni `HN` (véase [Ping](03-messages-and-store-node.md#ping)). Entre dos posiciones automáticas pasan al menos 60 segundos ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Ver a tus vecinos

| Comando | Muestra |
| --- | --- |
| `--mheard` | estaciones oídas en las últimas 12 horas, las más recientes primero |
| `--path` | número de saltos y vecinos por remitente |
| `--neighbours` | quién oye a quién, en forma de matriz |
| `--nbrreset` | borra la matriz y, con ella, también MHeard y Path |

Las páginas MHeard y Path de la interfaz web muestran además la versión de firmware de cada estación ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). La versión 4.41a.12.24 y las anteriores descartan un informe `HN` con RSSI; en su matriz faltan entonces esas entradas.

**Entradas de la lista de vecinos** (páginas "MHeard" y "Neighbours" de la interfaz web):

- **Hears me: yes, … dB** (me oye: sí): el vecino ha comunicado que te oye, con esta SNR.
- **Hears me: not reported** (me oye: sin informe): todavía no ha llegado ningún informe así. Eso no significa que no te oiga. Un informe `HN` solo nombra las 8 estaciones más fuertes, a partir de -16 dB de SNR; los firmwares antiguos y los nodos con un destino de ping configurado no envían ninguno.
- **Cov:** cuántos otros vecinos directos oyen también esta estación.
- **Role** o **Relay role** (función como retransmisor): `Super` es el supernodo (véase más abajo). `Needed` (necesario) oye al menos una estación que ningún otro vecino oye. `Redundant` (redundante) no oye nada que no oigan también otros.
- **Super node in range** (supernodo al alcance): el vecino más valioso para ti como retransmisor. Hay al menos 2 estaciones que solo él oye, y al menos el doble que en el caso del siguiente mejor vecino. Si no, aparece `none`. Es solo informativo.

## Potencia de transmisión

`--txpower` ajusta el chip de radio, no la potencia en la antena. Las placas con un amplificador detrás entregan más.

| Placas | Predeterminado (dBm) | Permitido (dBm) |
| --- | --- | --- |
| la mayoría de las placas, como Heltec V3 y V4 | 22 | 1 a 22 |
| RAK4631, Faketec, E213, Wireless Paper | 22 | 2 a 22 |
| T-Deck Pro | 21 | 1 a 22 |
| T-Beam con SX127x, LoRa32 V2.1 | 20 | 2 a 17 y 20 |
| ESP32 LoRa-APRS con RA-01 | 10 | 2 a 17 y 20 |
| ESP32 LoRa-APRS con E22 | 10 | 1 a 22 |
| Heltec V2 | 15 | 2 a 15 |
| T3-S3 V1.3, T-Connect Pro | 8 | 1 a 22 |
| T-Beam 1W | 8 | ajustable de 1 a 22, efectivo 19 como máximo; 18 o 16 según la alimentación, véase [Batería y ahorro de energía](../USER_MANUAL.md#batería-y-ahorro-de-energía) |

En los SX127x, 20 dBm es un modo de alta potencia. El fabricante solo permite para él un 1 % de tiempo de transmisión como máximo ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)). Para nodos retransmisores con mucho tráfico, 17 dBm es la opción segura.

**Amplificador de potencia externo:** el firmware no documenta ninguna salida de conmutación para ello. Baja la potencia del chip de radio tanto como exija el amplificador. Más potencia de transmisión sin mejor recepción ayuda poco: te oyen lejos, pero tú no oyes a los demás y les causas interferencias.

## Alcance y antena

Si no oyes a nadie o nadie te oye, la causa suele ser la antena o la ubicación. Compruébalo en este orden:

1. **¿Recibe el nodo?** Véase [Comprobar la recepción](#comprobar-la-recepción), además de `--mheard`.
2. **¿Transmite?** Introduce `--sendpos`. O envía un mensaje al grupo 9 en la interfaz web: un ✓ significa que otro nodo te ha oído.
3. **¿Hay alguien al alcance?** Mira el [mapa de MeshCom](https://meshmap.oevsv.at/).

La antena debe ir vertical, en alto y, si es posible, al aire libre, ser de la banda correcta y tener un cable corto de bajas pérdidas. La altura y la vista despejada hacen más que la potencia de transmisión.

## Mejorar la recepción

- `--setboostedgain on` aumenta la sensibilidad del receptor y gasta un poco más de energía. Después el nodo se reinicia; en la T-Deck y la T-Deck Plus, introduce tú `--reboot`. Solo conocen este comando las placas con SX126x, y entre ellas no están la Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3 ni T5 E-Paper.
- **Heltec V4.3:** `--rxamp off` puentea el amplificador de recepción si molesta un transmisor potente cercano ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **T-Beam, LoRa32 V2.1, Heltec V2, RA-01:** antes de [#1438](https://github.com/icssw-org/MeshCom-Firmware/pull/1438), el receptor se apagaba tras poco más de 8 segundos sin tráfico. Actualiza estas placas sin falta.
- **EoRa-S3-400TB:** el nodo detecta al arrancar el oscilador del módulo de radio. `--radioosc` muestra el resultado ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). El comando solo existe después de la versión 4.41a.12.24.

## Filtro de banda

Un filtro de banda solo merece la pena con un transmisor potente cerca, como una estación base de telefonía móvil o una emisora de radiodifusión. Primero [mide el nivel de ruido](#espectro). El transmisor también puede estar en una frecuencia muy distinta: el amplificador de recepción de un usuario quedaba saturado por una emisora DAB cercana a 217 MHz, y un stub (un trozo de coaxial usado como filtro de rechazo) para esa frecuencia redujo el nivel de ruido en 22 dB.

- Tu propia señal de transmisión también pasa por el filtro. Comprueba en la hoja de datos la potencia permitida: muchos filtros SAW pequeños aguantan 20 dBm como máximo, mientras que la mayoría de las placas transmiten de fábrica con 22 dBm. Ajusta la potencia unos dB por debajo del límite del filtro, por ejemplo `--txpower 17` para un filtro de 20 dBm.
- Detrás de un amplificador de potencia, un filtro SAW pequeño no es adecuado. Esto vale también para placas con amplificador incorporado, como la T-Beam 1W: en ellas cuenta la potencia de salida, no el valor de `--txpower`.
- Un preamplificador no ayuda contra las interferencias.

## Espectro

"Scan now" en la interfaz web o `--spectrum` miden el margen alrededor de tu propio canal, con `EU8` de 432 a 434 MHz. Durante la medición, el nodo no recibe. Una señal estrecha aparece con unos 234 kHz de ancho, porque esa es la anchura del filtro de medición ([#1388](https://github.com/icssw-org/MeshCom-Firmware/pull/1388), [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)). La medición solo existe en placas ESP32 con SX126x, pero no en Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3, T-Deck Pro ni T5 E-Paper. Las placas no compatibles responden a `--spectrum` con `SCAN ERR`. Atención: con solo abrir la página "Spectrum" empiezan hasta 10 mediciones seguidas. Un clic en "Stop" termina la serie.

**¿Qué valor es bueno?** Cuanto más bajo sea el nivel de ruido, mejor. Los valores se basan en la experiencia, así que son una estimación:

| Nivel de ruido en la medición | Valoración |
| --- | --- |
| alrededor de -115 dBm | muy tranquilo |
| -110 a -105 dBm | normal en una población |
| -100 dBm o más | busca la causa: fuentes de alimentación conmutadas, lámparas LED, PC, transmisores potentes |

Las placas con amplificador de recepción, como la T-Beam 1W, muestran valores más altos. Compáralas solo consigo mismas, por ejemplo con la antena en otro lugar.

## Comprobar la recepción

`--info` muestra en la línea `RXSIL` los periodos sin ninguna recepción desde el arranque ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Periodos largos a pesar de tener vecinos activos indican un problema en el nodo. `--loradebug on` muestra detalles, pero ralentiza el nodo; vuelve a desactivarlo después.

## ¿Puede un nodo solo recibir?

No, no existe ese ajuste. Incluso con `--mesh off`, el nodo sigue transmitiendo: sus propias posiciones, `HEY`, `HN`, confirmaciones y, si es gateway, el tráfico del servidor.

Así transmite lo menos posible:

- `--mesh off`: no retransmitir nada
- `--gateway nopos`: si es gateway, no transmitir posiciones del servidor
- `--gps off` y `--postime 86400`: posición propia solo una vez al día
- `--track off`

Incluso con la potencia más baja (1 o 2 dBm) se sigue transmitiendo. Por eso, no conectes nunca el nodo a la antena de otro receptor con una T o un divisor: el receptor puede sufrir daños.

---

← [Mensajes, entrega y nodos almacén](03-messages-and-store-node.md) · [Manual de usuario](../USER_MANUAL.md) · [Red, gateway y gestión remota](05-network-and-gateway.md) →
