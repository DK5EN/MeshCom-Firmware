# Consola, hora y ajustes

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado del [capítulo 3, Primera configuración](../USER_MANUAL.md#3-primera-configuración).

## Cómo se comporta la consola

- **Reinicio automático:** después de `--setcall`, `--setctry` y `--setnet`, el nodo se reinicia solo al cabo de 5 a 15 segundos. Después de `--setssid` y `--setpwd` solo lo hace si el nombre de la red y la contraseña están los dos configurados o los dos vacíos; por eso, con un WiFi abierto, introduce `--reboot`. Con `--setcall` y `--setnet` no lo anuncia. La T-Deck y la T-Deck Plus no se reinician solas: introduce en ellas `--reboot`. `--info` muestra `REBOOT pending in N s`. Si pegas muchas líneas seguidas, verás varios reinicios; no es un bucle de arranque ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Comandos descartados:** si el nodo está transmitiendo por LoRa en ese momento, se pierde el comando de la consola USB. El mensaje es `command dropped while LoRa was transmitting`. En ese caso, repite el comando ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Los valores no válidos** se rechazan indicando el motivo, también en la app. Se mantiene el valor anterior ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Raya en lugar de `--`:** los teclados de los teléfonos convierten a menudo dos guiones en una raya larga. El firmware la reconoce al principio de la línea ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- **Abrir la consola USB** reinicia algunas placas, por ejemplo la Heltec V3.
- **Tus propias transmisiones:** `--sendpos`, `--sendtele`, `--sendtrack` y `--sendhey` transmiten como mucho cada 30 segundos ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

## Indicativo

- El indicativo se guarda tal como lo has introducido. Los ceros iniciales del SSID se eliminan: `-01` pasa a ser `-1`, y `-0` se quita por completo ([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149)). Cada nodo necesita su propio SSID, por ejemplo `-1`.
- Volver a configurar el mismo indicativo no provoca un reinicio ([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165)).
- Los indicativos con prefijo de país, como `SV/OE0XXX`, se rechazan ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## País

- Desde [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349), `EU` se trata como `EU8`. Por eso el preámbulo tiene 8 símbolos en lugar de 32; la frecuencia, el ancho de banda, el factor de dispersión (SF) y la tasa de codificación no cambian.
- Con `868` y `MAN`, el firmware comprueba la distancia al borde de la banda y la indica cuando rechaza un valor ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

## Hora

El nodo toma la hora de varias fuentes. La mejor fuente tiene prioridad:

1. GPS con una posición válida
2. NTP por la red
3. App, chip de reloj de tiempo real
4. Balizas horarias `{CET}` de otros nodos por radio

- **Las balizas horarias** ya no hacen retroceder la hora cuando los gateways difieren un poco entre sí. Un salto hacia delante de más de 10 minutos necesita dos balizas que coincidan ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Tu propio servidor NTP:** `--setownntp <IP>`, por ejemplo en HAMNET.
- **Zona horaria:** `--settz` cambia automáticamente entre el horario de verano y el de invierno. `--utcoff` fija una diferencia constante y borra la regla ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)). Algunas apps envían `--utcoff` al sincronizar la hora. Si la hora se desplaza una hora en verano o en invierno, comprueba esto primero.

## Contraseñas y privacidad

- `--info` y `--dumpsettings` muestran las contraseñas enmascaradas ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). La exportación de la configuración en la interfaz web las contiene en texto claro.
- `--posprec 0.01`, `0.1`, `1` o `10` redondea tu posición a ese número de minutos de arco. Vale para la baliza, el seguimiento y la meteorología en APRS-IS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Un minuto de arco son unos 1.9 km en dirección norte-sur.

## Guardar y transferir los ajustes

**La interfaz web guarda la mayoría de los ajustes en un archivo y los vuelve a cargar.** Funciona en las placas ESP32 y en la RAK4631 con Ethernet.

1. En la página "Setup", abre la tarjeta "Config backup / restore".
2. Guardar: "download" descarga el archivo `meshcom-<callsign>.json`.
3. Restaurar: elige el archivo, pulsa "restore" y confirma. El nodo comprueba el archivo, sustituye sus ajustes y se reinicia.

- El archivo contiene en texto claro las contraseñas del WiFi, de la interfaz web y del nodo, y el código Bluetooth. Guárdalo en un lugar seguro y no lo compartas.
- **No están en el archivo** y hay que volver a configurarlos después de borrar: nodo almacén (`--store…`), lista de bloqueo, zumbador (`--beep…`), tipo de DHT, sensor UV y de viento, estación meteorológica en APRS-IS con su passcode, `--gpiocontrol`, `--lowbattsleep`, `--lowpower`, `--wifi`, `--ble` y la pantalla y los sonidos de la T-Deck. Apunta antes estos valores.
- **Transferir a un segundo nodo:** el archivo también contiene el indicativo, el nombre, la posición y una dirección IP fija. Deja apagado el primer nodo hasta que el segundo tenga su propio indicativo (`--setcall`) y, si procede, su propia dirección. Después ajusta también el nombre, la posición y un indicativo configurado con `--setudpcall` (el que se usa ante el servidor).
- Lo mejor es transferir entre placas idénticas con firmware idéntico. Si la estructura del archivo no corresponde al firmware, o un valor no corresponde a la placa, el nodo lo rechaza.
- La T114, T-Echo, Faketec y la RAK4631 sin Ethernet no tienen interfaz web. En ellas, apunta los ajustes.

## Borrarlo todo

Desde [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), `--cleanflash` borra de verdad todos los ajustes, incluidos los datos del WiFi y las contraseñas. Solo quedan los contadores de mensajes. Después, la configuración empieza de nuevo en el [capítulo 3](../USER_MANUAL.md#ajustes-básicos).

---

← [Mantener el firmware al día](01-firmware-update.md) · [Manual de usuario](../USER_MANUAL.md) · [Mensajes, entrega y nodos almacén](03-messages-and-store-node.md) →
