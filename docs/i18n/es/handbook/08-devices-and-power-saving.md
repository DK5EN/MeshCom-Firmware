# Dispositivos, pantalla y ahorro de energía

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · Actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado de los apartados [Botón del dispositivo](../USER_MANUAL.md#botón-del-dispositivo), [Batería y ahorro de energía](../USER_MANUAL.md#batería-y-ahorro-de-energía) y [Zumbador](../USER_MANUAL.md#zumbador).

## Ahorro de energía

Desde [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), cada consumidor tiene su propio interruptor, que se mantiene también después de un reinicio.

| Comando | Efecto |
| --- | --- |
| `--wifi off` | WiFi apagado y, con él, la interfaz web y el gateway |
| `--ble off` | Bluetooth apagado, sigue activo 5 minutos después de cada reinicio |
| `--gps off` | GPS apagado |
| `--display off` | pantalla apagada, no solo oscura |
| `--msgwake off` | los mensajes no encienden la pantalla |
| `--lowpower on` | procesador a 80 MHz (ESP32, no en T-Deck ni T-Deck Plus) |

- Si no quedara ningún acceso, el nodo pide una confirmación, por ejemplo `--ble off confirm`.
- La Heltec V3, Wireless Stick V3, Wireless Paper, T-Beam (no Supreme ni 1W), LoRa32 V2.1 y E22-S3 duermen además entre paquetes con `--lowpower on`. Para ello, el WiFi y el GPS tienen que estar apagados; en los ESP32 antiguos, también el Bluetooth. Una app conectada, el anemómetro o un dispositivo SoftSer también impiden el sueño. `--lowpower` muestra qué lo impide en ese momento.
- La RAK4631, T114, T-Echo y Faketec duermen por sí solas; `--lowpower` no tiene ninguna función en ellas.

Nodo retransmisor con batería, por ejemplo con una Heltec V3:

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## Batería

- **Lectura incorrecta:** si la tensión no es correcta, ayuda `--batt factor`; si solo es incorrecto el porcentaje, `--maxv`.
- `--batt factor` funciona en E22, ESP32 LoRa-APRS con E22, EoRa-S3, T3 S3, LoRa32 V2.1, E213, Wireless Paper, T-Beam 1W, T-Deck y T-Deck Plus, no en otras placas. Factor nuevo = factor antiguo × tensión medida con el multímetro ÷ tensión mostrada; `--info` muestra el antiguo en la línea `BATTERY PIN`. En la T-Beam 1W dependen también de él la protección contra la descarga profunda y el límite de potencia: cambia allí el factor solo después de medir.
- `--maxv` es la tensión al 100 %. En la T-Beam 1W con dos celdas son 8.1 V. Si muestra siempre "USB" en lugar de la batería, configura `--maxv 8.1` ([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152)).
- La T-Beam y la T-Beam Supreme (no la 1W) muestran si la batería se está cargando, está llena o se está descargando. La T-Beam v1.1 mide además la corriente ([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250)).
- Si no detecta batería, el nodo no envía nivel de carga ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115)).
- **T-Beam 1W:** de fábrica, el nodo pasa a sueño profundo cuando la batería está 60 segundos por debajo de 6.9 V. Condición: desde el arranque tiene que haberse medido alguna vez un mínimo de 7.2 V. Lo comprueba cada 10 minutos y vuelve a arrancar a partir de 7.2 V. `--lowbattsleep off` desactiva la función.

## Sueño profundo

`--deepsleep` apaga la radio, la pantalla y el Bluetooth. En algunas placas funciona también con una pulsación larga del botón, véase [Botón del dispositivo](../USER_MANUAL.md#botón-del-dispositivo). El nodo no se despierta solo: pulsa el botón o reset. La T-Beam pasa a sueño profundo tras una pulsación de 3 segundos ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Funcionamiento con energía solar

Para un nodo solar, la primera opción es una RAK4631 sin pantalla, GPS ni módulo Ethernet: duerme entre paquetes sin configurar nada (igual que la T114, T-Echo y Faketec).

- Si usas una placa ESP32, elige una que pueda [dormir entre paquetes](#ahorro-de-energía).
- La T-Beam 1W no es adecuada: solo para recibir consumía unos 250 mA a 7.2 V (a fecha de 12/2026).
- Dimensiona la batería y el panel para varios días oscuros, no para un día de sol. El consumo de nodos completos con este firmware no se ha medido del todo.
- Las celdas de litio no se deben cargar por debajo de 0 °C; usa un controlador de carga que bloquee la carga cuando hiela, o una celda cuya hoja de datos permita expresamente cargarla por debajo de 0 °C.
- Tenlo en cuenta antes de instalar: una placa nRF52 solo se puede actualizar en el sitio, por USB o Bluetooth, véase también [Gestión remota por radio](05-network-and-gateway.md#gestión-remota-por-radio).

## Alimentación

Una batería en el conector de batería y un cable USB al mismo tiempo no son problema: así se carga la batería. Por lo demás, conecta siempre una sola fuente de alimentación.

- **Pin 5V** (por ejemplo LoRa32 V2.1 o Heltec V3): aquí puedes alimentar con 5 V, pero nunca con el cable USB conectado. En la LoRa32 V2.1 (T3 V1.6), desconecta también antes la batería; si no, los 5 V pueden llegar a la celda sin regular. El pin 3V3 es una salida para sensores.
- **Si solo se reinicia con batería**, el problema apunta a la alimentación: prueba otra batería, revisa el conector y el cable, y baja la potencia de transmisión como prueba, por ejemplo con `--txpower 10`. En las placas ESP32, `--info` indica el motivo del último reinicio (`RESET_REASON`); `BROWNOUT` significa tensión insuficiente. Con batería puedes consultarlo por la [consola de red](05-network-and-gateway.md#consola-de-red).
- Los ajustes se conservan sin alimentación. Si la corriente se ha ido por completo, el nodo arranca solo cuando vuelve.

## Heltec T114

| Pulsación | Página |
| --- | --- |
| 1.ª | mensajes directos sin leer, si los hay |
| después | mensajes, estado, GPS con vista del cielo, últimas posiciones oídas, meteorología |

- Se conservan los últimos 6 mensajes directos. `DM2` en la línea de estado significa: dos sin leer ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- La lista de las últimas 8 posiciones muestra la distancia y los valores medidos, si se han enviado ([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322)).
- `--theme dark` cambia a oscuro ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Con `--display off`, la pantalla se apaga de inmediato. Un botón o un mensaje la enciende durante 30 segundos, los últimos 15 atenuada ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- La pantalla apagada duerme de verdad desde [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392).
- Añadir un zumbador piezoeléctrico: [t114-beeper.md](../../../t114-beeper.md).

## T-Deck y T-Deck Plus

| Teclas | Función |
| --- | --- |
| SYM+K | bloqueo del teclado |
| SYM+B | brillo |
| SYM+M | sonido activado o desactivado |
| SYM+L | luz permanente encendida o apagada |
| SYM+I, SYM+O | acercar y alejar el mapa |

Las teclas funcionan en todas las pestañas, salvo al escribir un mensaje y en la pestaña Setup. La T-Deck Pro usa ALT+K para bloquear el teclado y ALT+L para la luz.

- **Pantalla:** se oscurece sola a los 30 segundos, salvo que la luz permanente esté encendida. El icono del ojo en la parte superior de la pantalla enciende o apaga la luz permanente; el icono del teclado que está al lado, la luz del teclado.
- **Mensajes:** cada pestaña de chat guarda hasta 50, hasta el siguiente reinicio.
- **Responder:** la flecha ↵ junto a un mensaje pone al remitente como destino ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Vale también para los mensajes directos; tocar el remitente en la cabecera del mensaje hace lo mismo.
- **Tarjeta SD:** insértala antes de encender; solo se detecta al arrancar, y los mensajes de arranque muestran `SDCard: OK` o `ERROR`. El botón "to SD" de la pestaña Setup guarda en la tarjeta la lista de posiciones, no los mensajes.
- **Tus propios sonidos:** pon archivos MP3 en la tarjeta SD e introduce la ruta en "Starttone" y "Msg.Tone", en la pestaña Setup (el nodo añade la `/` inicial y `.mp3`). Si falta el archivo o la tarjeta, suena una señal en Morse.
- **Guardar los ajustes:** los interruptores tienen efecto inmediato; los campos de texto, solo con "Save Setting". Después de cambiar el indicativo, el país o la red, reiníciala tú (`--reboot`).
- **Apariencia:** `--theme auto|dark|light`, `--chatfont s|m|l` y el brillo están también en la pestaña Setup ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)). `--bl auto on` cambia según la posición del sol.
- **Símbolos de WiFi y Bluetooth:** blanco = conectado, amarillo = activado sin conexión, gris = desactivado ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)).
- **Entrega:** la burbuja del mensaje muestra ✓ si se ha oído, ✓✓ si está confirmado ([interfaz web](../USER_MANUAL.md#estado-de-entrega-en-la-interfaz-web): ☑), ✗ si no está confirmado y un sobre cuando un nodo almacén guarda el mensaje ([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208)).

### Mapas sin conexión desde la tarjeta SD

Los mapas se componen de teselas según el esquema de OpenStreetMap (PNG, 256 × 256 píxeles, zoom de 0 a 20; se usan las carpetas de zoom que haya). Cada carpeta dentro de `/maps/` es un mapa seleccionable, cinco como máximo ([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087)):

```
/maps/Europe/8/133/86.png
```

Hay teselas ya preparadas en `atlas.zip`, del proyecto [meshtastic/device-ui](https://github.com/meshtastic/device-ui) (mapamundi, zoom de 4 a 6): descomprímelo y copia la carpeta `maps` en el nivel superior de la tarjeta, de modo que quede `/maps/atlas/`. El mapa se abre en torno a tu propia posición ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)).

## Placas de tinta electrónica

- `--rotate 0|90|180|270` gira la pantalla en la E290, E213 y Wireless Paper ([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034)). Después de la versión 4.41a.12.24 se añadieron la T-Beam (SX1278, SX1262, SX1268), T-Beam Supreme y T3 S3 ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)).
- La **E290** permite pasar por hasta 9 mensajes ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240)) y muestra la página meteorológica con el botón BOOT ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- La tabla [Hardware compatible](../USER_MANUAL.md#hardware-compatible) indica la compilación adecuada para la E290. Una imagen fantasma en la pantalla indica que la compilación es incorrecta.

## Placas OLED

Después de transmitir, la pantalla muestra el destinatario, el texto y el estado de tu propio mensaje: `sent`, `held`, `heard`, `ACK` o `failed`. La RAK4631 no tiene esta indicación ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

- `--contrast 1` a `255` ajusta el contraste.
- Los caracteres que no tiene la fuente de una pantalla se sustituyen; las letras polacas, por ejemplo, aparecen sin su signo diacrítico según la pantalla. Esto vale también para otros tipos de pantalla.

## Zumbador y alarma

De fábrica, el zumbador está desactivado. En las placas ESP32, configura primero `--beep pin <GPIO>` y después `--beep on`; en la T114 basta con `--beep on`. La T-Deck y la T-Deck Plus tienen sonidos propios (`--mute on` los silencia). La RAK4631, T-Echo y Faketec no tienen zumbador ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386), [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

| Comando | Efecto |
| --- | --- |
| `--beep dm on/off` | sonido para mensajes directos |
| `--beep group on/off` | sonido para mensajes de grupo |
| `--beep melody dm 0..3` | melodía, igual para `group` y `alarm` |
| `--beep test 0..3` | escuchar una melodía |
| `--beep alarm on` | repetir la alarma, con un mensaje directo o del grupo de emergencia |
| `--beep emgrp <group>` | grupo de emergencia |
| `--beep time 10..3600` | duración de la alarma en segundos |

## LED

- `--board led on` parpadea cada 2 segundos, `steady` lo deja encendido fijo y `off` lo apaga ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- T-Beam y T-Beam Supreme (no 1W): `--charge led off` apaga el LED de carga de forma permanente; `on` sigue el estado de la carga ([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196)).

## Notas sobre algunas placas

Según los PR, estas funciones no se han probado en hardware. Cuéntanos tu experiencia en una [incidencia (issue)](https://github.com/icssw-org/MeshCom-Firmware/issues):

- Heltec V4: conector GPS ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3: conmutación de los amplificadores ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro: teclado, pantalla táctil y vista del cielo ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite: corrección de Ethernet ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB: funciona; en una placa de prueba, los paquetes largos llegaban dañados ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [Sensores, telemetría y meteorología](07-sensors-telemetry-weather.md) · [Manual de usuario](../USER_MANUAL.md)
