# Red, gateway y gestión remota

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · Actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Más detalles sobre el [capítulo 5, Red, gateway y HAMNET](../USER_MANUAL.md#5-red-gateway-y-hamnet).

## ¿Cuándo se considera conectado un gateway?

Lo que en otros sitios se llama iGate es en MeshCom el gateway. Solo se considera conectado si ha llegado una respuesta del servidor en los últimos 65 segundos. Una dirección IP por sí sola no basta ([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329)). `--info` y la página Info muestran en la línea `Server:` la vía (Internet o HAMNET) y si el servidor responde.

Si falla el servidor, ocurre lo siguiente:

| Después de | Reacción |
| --- | --- |
| 65 s | El gateway se da de baja ante sus vecinos y sigue trabajando como nodo normal ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| 3 minutos | Vuelve a abrir la conexión con otro puerto local; después lo repite al cabo de otros 6, 12 y 24 minutos, y luego cada 30 minutos ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| hasta 20 minutos | Los mensajes de texto se retienen y se envían una vez cuando vuelve el servidor ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)). |

El cambio de puerto ayuda con los routers que, tras un fallo, mantienen una asignación NAT muerta. Para ello tiene que estar permitido el UDP saliente hacia el puerto 1990 del servidor desde cualquier puerto local. Las posiciones, los valores medidos, las confirmaciones de entrega y los comandos de gestión remota no se retienen. El búfer es pequeño: unos 10 mensajes en las placas ESP32 antiguas y unas seis veces más en ESP32-S3 y RAK4631. Cuando se llena, se descartan los más antiguos.

## El servidor no responde

**Si la línea `Server:` indica que no hay respuesta (`no response`) durante más de 65 segundos, la conexión con el servidor está interrumpida.** La radio y la malla siguen funcionando.

1. Si la línea muestra `no IP address`, comprueba primero el [WiFi](#el-wifi-no-se-conecta) o Ethernet.
2. Comprueba tu propio Internet o HAMNET, por ejemplo con otro dispositivo de la misma red.
3. Mira en el [panel (dashboard) de MeshCom](https://meshcom.oevsv.at) si siguen apareciendo otros gateways del mismo servidor. Si también faltan, el fallo está probablemente en el servidor.

El nodo lo sigue intentando solo, pero nunca cambia a otro servidor por su cuenta.

## Modo de red

| Comando | Vía hacia el servidor |
| --- | --- |
| `--setnet auto` | HAMNET si su propia dirección es 44.x.x.x; si no, Internet |
| `--setnet hamnet` | siempre HAMNET |
| `--setnet inet` | siempre Internet |

Después de cada uno de estos comandos, el nodo se reinicia, salvo la T-Deck y la T-Deck Plus. Si un servidor no tiene dirección en la red elegida, el nodo toma otra: `IT` y `SP` van siempre por Internet, `HC` pasa a ser `DL` en Internet y `DL` pasa a ser `HC` en HAMNET.

`--sethamnet` y `--setinet` son los nombres antiguos de `--setnet hamnet` y `--setnet inet` y funcionan igual ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)). En la versión `v4.41a.12.24` solo se llega al servidor `PA` con `--setnet hamnet`; los firmwares más nuevos conocen también su dirección para Internet. Con una dirección IP fija en la RAK4631, `--setowndns` tiene efecto desde [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316).

## WiFi

- **WiFi abierto:** `--setssid <Name>`, `--setpwd none` y después `--reboot`.
- **Supervisión:** el nodo comprueba cada 30 segundos si responde el router. Si no, vuelve a conectarse; más tarde reinicia la red y, por último, se reinicia él mismo ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- **Nombre en el router:** el nodo se registra con su indicativo ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157)).
- **MTU:** predeterminado 1280. Cambia `--mtu` solo si las páginas se quedan colgadas en un túnel o en HAMNET ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)).
- **Potencia de transmisión del WiFi:** `--wifitxpower 2-20`, predeterminado 15 dBm ([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355)).

### El WiFi no se conecta

**Lo habitual es que el nombre de la red o la contraseña sean incorrectos, o que el router no sea compatible con el nodo.**

- Las placas ESP32 solo pueden usar 2.4 GHz, no 5 GHz.
- Un router configurado en "WPA3 only" (solo WPA3) o con PMF obligatorio (tramas de gestión protegidas) no deja entrar al nodo. Configura WPA2 o el modo mixto WPA2/WPA3.
- Vuelve a configurar tanto `--setssid` como `--setpwd` y espera al [reinicio](02-console-clock-settings.md#cómo-se-comporta-la-consola). Se distinguen mayúsculas y minúsculas.
- Sin indicativo, o después de `--wifiap on`, el nodo abre su propio WiFi en lugar de conectarse al router. `--wifiap off` lo termina; `--wifi on` vuelve a activar un WiFi desactivado.
- Hay dirección IP, pero no página web: configura `--webserver on`; `--wifiset` muestra la dirección.
- Al abrir la página con un nombre DNS aparece "403": las versiones de 4.40a.10.28 a 4.40a.12.02 rechazan algunos nombres. Actualiza.

## Interfaz web

- **Inicio de sesión:** la contraseña no cruza la red en texto claro. Cinco intentos fallidos en un minuto bloquean el inicio de sesión durante 60 segundos; tras 4 horas sin acceso, la sesión termina ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
- **Sin `--webpwd`**, cualquiera en la red local puede cambiar los ajustes. También puede hacerlo una página web ajena a través del navegador de un usuario de la red local ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Por eso, configura siempre una contraseña.
- **Página Pins:** muestra la asignación de todos los pines y permite asignar sensores ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- **Apariencia:** modo claro y oscuro en todas las páginas ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).

## Consola de red

`--netconsole on` abre la consola en TCP 2323 en las placas ESP32. Configura antes `--passwd`: sin esta contraseña, cualquiera en la red tiene acceso completo sin iniciar sesión. Con contraseña, el nodo exige un inicio de sesión en el que la propia contraseña no se transmite; entonces un simple telnet no basta. El programa para ello está en el repositorio:

```
python3 tools/hmac_connect.py <IP address> --ask
```

Solo está protegido el inicio de sesión; el resto del tráfico va en texto claro. Un inicio de sesión nuevo sustituye a una sesión antigua colgada ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)).

## AppLink: la app por la red local

```
--passwd <password>
--applink on
```

**En la app** (4.31 o más reciente, firmware v4.41a o más reciente; nodo y teléfono en la misma red):

1. Conéctate por Bluetooth, introduce el WiFi en los ajustes del nodo y abre la pestaña "Connect".
2. En la tarjeta "Use over LAN", introduce la contraseña del nodo. Si el nodo todavía no tiene ninguna, la app configura esta.
3. Toca "Use over LAN". La app activa AppLink y pasa a WiFi.

Después, elige "LAN" en lugar de "Bluetooth" en la parte superior de la pestaña. Solo puede haber una app conectada a la vez.

Sin `--passwd`, AppLink permanece detenido; `--applink` muestra entonces `no password` ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)). Los nodos ESP32 aparecen solos en la búsqueda de red local de la app. Si hay problemas al iniciar sesión, `--applinkdebug on` muestra el motivo en la consola USB. En la RAK4631, AppLink y el UDP externo se excluyen entre sí: antes de activar uno, desactiva el otro con `--extudp off` o `--applink off`.

## UDP externo

Los programas de la red local intercambian mensajes JSON con el nodo por el puerto 1799. En las placas ESP32 y en la RAK4631 con Ethernet se configura en dos pasos:

```
--extudpip <dirección IP del PC en el que funciona el programa>
--extudp on
```

- Introduce la dirección del PC en el que funciona, por ejemplo, MeshDash o WebDesk, no la del nodo.
- Solo hay un destino.
- Un mensaje enviado puede tener 150 bytes como máximo; el destino (indicativo o grupo), 9 caracteres como máximo.
- Si dos nodos tuyos se oyen por radio, normalmente basta con configurar el destino en uno de ellos: ese nodo también reenvía lo que oye del otro.

Ejemplos:

- Introducir valores medidos: [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md). Si el nodo tiene un BME280, BMP280, BMP390, AHT20 o SHT21 activado y detectado, rechaza todos los valores externos. BME680, CCS811, DS18B20 y DHT no los bloquean: entonces los valores propios y los externos se sobrescriben mutuamente. En ese caso, no introduzcas nada que ya mida el propio sensor ([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063)).
- Enviar mensajes. Desde [#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244) aparecen también en el chat web del nodo.
- Consultar el estado de entrega: [ack-status-extudp.html](../../../ack-status-extudp.html).

**¿No llegan datos desde la actualización?** Desde la v4.41a, el nodo rechaza a propósito las direcciones de difusión (broadcast) como `255.255.255.255` o `192.168.1.255` ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Una dirección de este tipo guardada antes tampoco funciona ya: introduce la dirección del equipo.

- Motivo: muchos nodos enviaban así todo lo que oían a toda la red, lo que provocaba bucles.
- También se rechazan las direcciones de multidifusión (multicast), `0.0.0.0` y la propia dirección del nodo.
- Asigna al equipo una dirección fija en el router para que el destino siga siendo correcto.

En ESP32, el destino puede ser un nombre.

## KISS

KISS por TCP 8001 conecta programas de APRS y de packet ([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151)).

- `--kiss tx on` permite que el programa transmita. El nodo lo frena para que no acapare la red ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- `--kiss auth on` necesita que `--passwd` esté configurado.
- Detalles: [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md).

## Gestión remota por radio

**Prepara primero el nodo de destino mientras todavía tienes acceso a él; después, contrólalo desde la interfaz web de tu propio nodo.** El destino no necesita WiFi para ello y también puede ser una placa nRF52 como la T114.

1. En el nodo de destino, introduce por USB o con la app:

```
--passwd <password>
--remotemgmt on
```

2. En tu propio nodo (ESP32 o RAK4631 con Ethernet), abre la página "Remote".
3. En "Choose a node" (elige un nodo), introduce el indicativo y la contraseña del destino. "Remember" (recordar) guarda ambos, para tres nodos como máximo ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
4. Pulsa primero "Refresh status" (actualizar estado). Si llega una respuesta, la contraseña y el enlace de radio son correctos. Si el destino avisa de que los contadores no coinciden, ayuda "Re-sync counter".
5. Elige un comando y espera la respuesta. Deja pasar al menos 10 segundos entre dos comandos.

Por radio no puedes cambiar la contraseña ni actualizar el firmware de placas nRF52. Un destino ESP32 solo puede actualizarse a sí mismo si tiene su propio acceso a Internet.

| Grupo | Qué se puede hacer |
| --- | --- |
| Acciones | reiniciar, estado, enviar posición o seguimiento |
| Activar y desactivar | GPS, seguimiento, pantalla, LED, gateway, malla, salida de relé y pines libres |
| Ajustar | potencia de transmisión, nombre, texto APRS, posición, lista de bloqueo, actualización |
| Leer | radio, sensores, cola, buzón, estaciones oídas, red |

- Los comandos van firmados y protegidos contra repeticiones fraudulentas (replay), pero cualquiera puede leer su contenido. Esto se ajusta a las reglas de la radioafición.
- `--rmstrictsecurity on` es una protección adicional opcional y está desactivada de fábrica. Bloquea a un remitente durante 5 minutos tras tres comandos rechazados.
- Si desactivas el gateway de un nodo remoto, después solo podrás llegar a él por radio.

---

← [Radio, malla y vecindario](04-radio-and-mesh.md) · [Manual de usuario](../USER_MANUAL.md) · [Posición, GPS y modo de seguimiento](06-position-gps-track.md) →
