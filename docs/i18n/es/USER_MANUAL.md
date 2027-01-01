# Firmware MeshCom – Manual de usuario

<!-- translation-note -->

[English](../../USER_MANUAL.md) · [Deutsch](../../BENUTZERHANDBUCH.md) · [Italiano](../it/USER_MANUAL.md) · [Français](../fr/USER_MANUAL.md) · [Polski](../pl/USER_MANUAL.md) · **Español** · [Português](../pt/USER_MANUAL.md) · [Ελληνικά](../el/USER_MANUAL.md) · [日本語](../ja/USER_MANUAL.md)

> Esta traducción se ha hecho con IA a partir del original en inglés y todavía no la ha revisado ningún hablante nativo. En caso de duda, vale la [versión en inglés](../../USER_MANUAL.md).

<!-- /translation-note -->

Actualizado: 31 de diciembre de 2026 · Firmware 4.41a · [Deutsche Fassung](../../BENUTZERHANDBUCH.md)

MeshCom transmite mensajes de texto cortos, posiciones y valores medidos con módulos de radio LoRa en la banda de radioaficionados de 70 cm, sin red móvil y, si quieres, sin Internet. Este manual corresponde al firmware 4.41a (rama de desarrollo `dev`, a 28 de diciembre de 2026). Está escrito para radioaficionados que instalan y manejan un nodo.

Capítulos detallados sobre cada tema: [handbook/README.md](handbook/README.md).

## 1. Visión general

Cada nodo se identifica con un indicativo de radioaficionado, recibe mensajes y retransmite los de los demás. Así se forma una red que se construye sola.

- **Nodo:** un módulo LoRa con el firmware MeshCom. Lo manejas desde la app, la interfaz web, la consola USB o el propio dispositivo.
- **Gateway:** un nodo conectado al servidor MeshCom por HAMNET o Internet. Une islas de radio que no se oyen entre sí.
- **Servidor:** reparte los mensajes entre los gateways.

### Requisitos

- Una licencia de radioaficionado y un indicativo propio. Valen las reglas del servicio de radioaficionados: uso no comercial y experimental.
- Un módulo compatible en su versión de 433 MHz, con una antena adecuada
- Un cable USB de datos y un PC con Chrome, Edge u Opera
- Opcionalmente, un teléfono con la app MeshCom
- La clase de licencia, el funcionamiento desatendido y la potencia permitida los regula cada país. Pregunta a la autoridad nacional o a tu radioclub.

> ⚠️ Conecta primero la antena y enciende después. Transmitir sin antena puede destruir el amplificador de potencia.

### Lo que MeshCom no hace

- MeshCom, MeshCore y Meshtastic no se entienden entre sí. Una placa solo puede llevar uno de estos firmwares a la vez.
- No transfiere archivos ni voz.
- El firmware no tiene enlace con HF ni con una BBS (sistema de tablón de anuncios). Tus propios programas pueden conectarse por [KISS](#otros-servicios-de-red).

### Hardware compatible

| Familia | Módulos | Archivo de firmware |
| --- | --- | --- |
| Heltec | WiFi LoRa 32 V2, V3, V4; Wireless Stick V3; Wireless Tracker | `.bin` |
| Heltec nRF52 | T114 | `.uf2`, `.zip` |
| Heltec de tinta electrónica | Vision Master E290, E213; Wireless Paper | `.bin` |
| LilyGo T-Beam | T-Beam (SX1278, SX1262, SX1268), Supreme, 1W | `.bin` |
| LilyGo T-Deck | T-Deck, T-Deck Plus, T-Deck Pro | `.bin` |
| LilyGo, otros | LoRa32 V2.1, T3 S3 V1.3, T-Connect Pro, T-ETH-Elite | `.bin` |
| LilyGo nRF52 | T-Echo | `.uf2`, `.zip` |
| RAK WisBlock | RAK4631 | `.uf2`, `.zip` |
| Montajes propios | ESP32 o ESP32-S3 con Ebyte E22, Ebyte EoRa-S3-400TB, ESP32 LoRa-APRS, Faketec V4 | `.bin`; Faketec `.uf2`, `.zip` |

En la **E290** decide la marca del cable plano: `15-22243` necesita `vision-master-e290.bin`, `FPC-7519revb` necesita `vision-master-e290-otp.bin`. Los archivos `E22_1262-DevKitC.bin` y `E22_1262_S3-DevKitC-1-N16R8.bin` son para 868 MHz.

### ¿Qué archivo corresponde a mi placa?

Guíate por lo que está impreso en la placa o en el chip de radio; el nombre del archivo indica la placa. En la T-Beam decide el chip de radio (SX1276/SX1278, SX1262 o SX1268). "T-Beam V1.2" y "AXP2101" no indican cuál es: lee la etiqueta de la tapa metálica del módulo de radio.

| Placa | Archivo |
| --- | --- |
| Heltec WiFi LoRa 32 V2 / V3 / V4 | `heltec_wifi_lora_32_V2.bin` / `..._V3.bin` / `..._V4.bin` |
| Heltec Wireless Stick V3 / Wireless Tracker / Wireless Paper | `heltec_wireless_stick.bin` / `heltec_wireless_tracker.bin` / `wireless-paper.bin` |
| Heltec Vision Master E213 / E290 | `vision-master-e213.bin` / E290: véase más arriba |
| Heltec T114 | `heltec_t114` (`.uf2`, `.zip`) |
| T-Beam con SX1276 o SX1278 | `ttgo_tbeam.bin` |
| T-Beam con SX1262 / SX1268 | `ttgo_tbeam_SX1262.bin` / `ttgo_tbeam_SX1268.bin` |
| T-Beam Supreme / T-Beam 1W | `ttgo_tbeam_supreme.bin` / `T-Beam-1W.bin` |
| LoRa32 V2.1, también T3 V1.6.1 ("T-LoRa" en el flasheador web) | `ttgo-lora32-v21.bin` |
| T3 S3 V1.3 (SX1262) | `T3_S3_V13.bin` |
| T-Deck / T-Deck Plus / T-Deck Pro | `t_deck.bin` / `t_deck_plus.bin` / `t_deck_pro.bin` |
| T-Connect Pro / T-ETH-Elite | `t_connect_pro.bin` / `T-ETH-ELITE_1262.bin` |
| T-Echo / RAK4631 / Faketec V4 | `t_echo` / `wiscore_rak4631` / `faketec_v4` (`.uf2`, `.zip`) |
| ESP32 DevKitC con E22: 433 / 868 MHz | `E22-DevKitC.bin` / `E22_1262-DevKitC.bin` |
| ESP32 DevKitC con E22 (433 MHz) e interfaz serie XML, sin consola de red | `E22_XML-DevKitC.bin` |
| ESP32-S3 DevKitC con E22: SX1268 (433 MHz) / SX1262 (868 MHz) | `E22_1268_S3-DevKitC-1-N16R8.bin` / `E22_1262_S3-DevKitC-1-N16R8.bin` |
| Ebyte EoRa-S3-400TB | `EoRa-S3-400TB.bin` |
| ESP32 LoRa-APRS con E22 / RA-01 | `esp32-loraprs-e22.bin` / `esp32-loraprs-ra01.bin` |

En un nodo en marcha, `--id` indica la placa y la compilación. Si tu placa no está aquí, no tiene archivo propio y tampoco funciona con el de otra; puedes pedirlo en una [incidencia (issue) de GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues).

## 2. Instalación

Lo más fácil es usar el flasheador web en el navegador. La línea de comandos y la actualización OTA son alternativas.

> ⚠️ A los 365 días de su fecha de compilación, el nodo deja de transmitir y de recibir. Una actualización reinicia el plazo.

### ESP32: flasheador web

1. Conecta la antena y después une el módulo al PC con un cable USB de datos.
2. Abre [esptool.oevsv.at](https://esptool.oevsv.at/) en Chrome, Edge u Opera.
3. Elige la placa exacta y confirma el puerto serie.
4. Graba el firmware y espera a que el nodo se reinicie.

### RAK4631, T114, T-Echo, Faketec: archivo UF2

1. Descarga el archivo `.uf2` de tu placa desde las [versiones publicadas en GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases).
2. Inicia el bootloader: si MeshCom ya está en marcha, en las cuatro placas basta con el comando `--dfu`. Si no, pulsa dos veces seguidas el botón del módulo RAK4631.
3. Copia el archivo a la unidad USB que aparece. Después el módulo se reinicia.

Las [instrucciones para RAK WisBlock](https://icssw.org/en/rak-wisblock-anleitung/) explican cómo actualizar el bootloader y borrar la memoria flash en la RAK.

### ESP32: línea de comandos

Necesitas `esptool` (`pip install esptool`). Para actualizar basta con grabar el archivo de firmware de tu placa, tomado de las versiones publicadas en GitHub, en la dirección `0xC0000`, por ejemplo `heltec_wifi_lora_32_V3.bin`. Para ello, el nodo tiene que haberse instalado alguna vez con el flasheador web y tener ya la distribución de memoria actual con Safeboot. Los ajustes se conservan.

```
esptool.py -p <PORT> write_flash 0xC0000 heltec_wifi_lora_32_V3.bin
```

Una instalación completa graba los cinco archivos:

| Archivo | ESP32 | ESP32-S3 |
| --- | --- | --- |
| Bootloader | `0x1000`: `bootloader.bin` | `0x0000`: `bootloader-s3.bin` |
| Tabla de particiones | `0x8000`: `partitions.bin` | `0x8000`: `partitions.bin` |
| `otadata.bin` | `0xE000` | `0xE000` |
| Safeboot | `0x10000`: `safeboot.bin` | `0x10000`: `safeboot-s3.bin` |
| Firmware de la placa | `0xC0000` | `0xC0000` |

Excepciones en el ESP32-S3:

- T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro, T-ETH-Elite: `bootloader-s3-16.bin` y `partitions-16MB.bin`
- T3 S3 V1.3, EoRa-S3-400TB: `bootloader-s3-4.bin`

### Actualización por la red (ESP32)

1. Introduce `--ota-update` o pulsa el botón OTA en la interfaz web o en la app. El nodo arranca el firmware de actualización (Safeboot).
2. Abre la página de actualización: `http://<CALLSIGN>.local` o la dirección IP del nodo. Si no hay ningún WiFi configurado, si está activo `--wifiap on` o si no se alcanza el WiFi en 25 segundos, el nodo abre un punto de acceso sin contraseña. Lleva el nombre del indicativo, o `MeshCom-OTA` si no hay indicativo; la página está entonces en `http://192.168.4.1`. No se pide usuario ni contraseña.
3. Sube el archivo de firmware de tu placa.

Si no subes nada, el nodo vuelve al firmware anterior al cabo de unos 3 minutos; en ese caso, introduce otra vez `--ota-update`. Si una subida se corta a medias, el nodo se queda en el firmware de actualización y puedes volver a intentarlo.

La página de actualización solo funciona por WiFi. Durante ese tiempo no se puede acceder por Ethernet a la T-ETH-Elite ni a la T-Connect Pro.

### Actualización desde el canal de versiones (ESP32)

Con acceso a Internet, el propio nodo puede consultar las versiones oficiales. Avisa de las nuevas, pero no las instala por su cuenta.

| Comando | Efecto |
| --- | --- |
| `--update check` | busca una versión nueva |
| `--update install` | descarga la versión nueva |
| `--update status` | muestra el progreso y el resultado |
| `--update apply` | aplica la versión descargada |

Si el nodo responde `safeboot_too_old` o `bootloader_dio`, hay que grabarlo una vez con el flasheador web.

Si responde `No connection to GitHub [tls -9984]`, actualiza una vez a mano, con el flasheador web o en la página OTA.

### Restablecer (ESP32)

> ⚠️ Los dos comandos borran datos de forma definitiva. Después hay que volver a introducir el indicativo, el WiFi y la posición.

```
esptool.py --port <PORT> erase_region 0x009000 0x005000
esptool.py --port <PORT> erase_flash
```

La primera línea borra solo los ajustes; la segunda, toda la memoria, incluido el firmware.

### Preguntas frecuentes sobre la actualización

- **¿Tengo que borrar?** No. Al actualizar, no elijas "Erase" (borrar) en el flasheador web; solo así se conservan los ajustes. Borrar solo hace falta si antes había otro firmware, si la distribución de memoria es muy antigua o si los ajustes han quedado inservibles.
- **¿Puedo volver atrás?** Sí, instala del mismo modo el archivo antiguo desde las [versiones publicadas en GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases). Los ajustes se pueden perder, así que guárdalos antes (interfaz web, Setup, "Config backup / restore", si tu versión lo ofrece; el archivo contiene las contraseñas en texto claro).
- **Las placas nRF52** (RAK4631, T114, T-Echo, Faketec) no se pueden actualizar por WiFi ni por la malla: `.uf2` por USB o, de cerca, por Bluetooth con la app DFU de Nordic.
- **El nodo no arranca después de actualizar:** vuelve a grabarlo por USB, véase más arriba.

## 3. Primera configuración

El indicativo y el país son obligatorios. El indicativo de fábrica es `XX0XXX-00`.

### Conectar con el nodo

- **Consola USB:** un programa de terminal como PuTTY, a 115200 baudios, en el puerto COM del módulo. Los comandos empiezan por `--` y terminan con la tecla Intro (Enter).
- **App:** Bluetooth, véase [Conectar la app](#conectar-la-app).
- **Interfaz web:** solo cuando la red ya está configurada, véase el capítulo 5.

### Conectar la app

La conexión se hace dentro de la app, no en los ajustes de Bluetooth del teléfono. Las apps están en la [página de apps de la ICSSW](https://icssw.org/en/meshcom-app).

1. Activa el Bluetooth y, en Android, también la ubicación.
2. Borra en los ajustes del teléfono cualquier vinculación anterior con el nodo.
3. Busca el nodo en la app y tócalo. El código de fábrica es `000000`.

Solo puede haber una app conectada a la vez. Después de `--ble off`, el Bluetooth sigue activo 5 minutos tras cada reinicio; conéctate en ese tiempo y envía `--ble on`.

- **La contraseña del WiFi sale vacía en la app:** el nodo nunca la devuelve. Si tiene dirección IP (interfaz web o `--wifiset`), el nombre y la contraseña son correctos.
- **Android dice "App not installed" (aplicación no instalada):** desinstala primero la app antigua y vuelve a instalar. La app de la tienda y el archivo APK llevan firmas distintas (a fecha de 12/2026).

### Ajustes básicos

1. Configura el indicativo, de 9 caracteres como máximo, SSID incluido. La ICSSW recomienda `-12` para gateways y de `-1` en adelante para clientes.

   ```
   --setcall OE0XXX-1
   ```
2. Configura el país. El código determina los parámetros de radio; `EU8` sirve para Austria y la mayoría de los países europeos. El antiguo `EU` se guarda automáticamente como `EU8`.

   ```
   --setctry EU8
   ```
3. Introduce la posición si el nodo no tiene GPS (grados decimales, altitud en metros).

   ```
   --setlat 48.20800
   --setlon 16.37200
   --setalt 171
   ```

   Si tienes receptor GPS, usa en su lugar `--gps on`.
4. Configura la zona horaria; aquí, la hora central europea con horario de verano.

   ```
   --settz CET-1CEST,M3.5.0,M10.5.0/3
   ```
5. Configura tu propio código Bluetooth, de 100000 a 999999.

   ```
   --btcode 123456
   ```
6. Compruébalo todo con `--info`, `--pos` y `--lora`.

Después de cambiar el indicativo o el país, el nodo se reinicia al cabo de unos 15 segundos. Espera a que lo haga antes de introducir los siguientes comandos. La T-Deck y la T-Deck Plus no se reinician solas; usa en ellas `--reboot`.

### Parámetros de radio por país

La banda la fija el hardware: un módulo de 868 MHz apenas transmite en 433 MHz, y al revés. Las redes de 433 y 868 MHz no se oyen por radio; solo se comunican a través de gateways. Si el país vuelve a `EU8` después de un reinicio, el firmware es anterior a 4.40a.11.14.

Todos los nodos de una red deben usar los mismos parámetros. La tasa de codificación es 4/6 en todas partes. Por eso los nodos `PL` y `EU8` se oyen entre sí; la frecuencia de 434.855 MHz que la app muestra para `PL` es solo para LoRa APRS en el [modo de seguimiento](#posición-y-modo-de-seguimiento).

| Código | Frecuencia (MHz) | Ancho de banda (kHz) | SF |
| --- | --- | --- | --- |
| `EU8`, `EA`, `PL`, `US` | 433.175 | 250 | 11 |
| `ON` | 433.175 | 125 | 10 |
| `LA` | 433.925 | 125 | 10 |
| `UK`, `UK8` | 439.9125 | 125 | 10 |
| `435` | 435.750 | 250 | 11 |
| `VR2` | 435.775 | 250 | 11 |
| `436` | 436.250 | 250 | 11 |
| `442` | 442.000 | 250 | 11 |
| `868` | 869.525 | 250 | 11 |
| `915` | 906.875 | 250 | 11 |
| `MAN` | manual | manual | manual |

Con `MAN` valen los valores de `--txfreq`, `--txbw`, `--txsf` y `--txcr`. El operador es responsable de usar una frecuencia y una potencia permitidas.

### Prueba de funcionamiento

1. Introduce `--sendpos`: el nodo envía su posición de inmediato.
2. Introduce `--mheard`: la lista muestra las estaciones oídas en las últimas 12 horas.
3. Si hay un gateway al alcance, el nodo aparece en el [mapa de MeshCom](https://meshmap.oevsv.at/).

## 4. Uso

Los mensajes van a todos, a un grupo o directamente a un indicativo. Del destino depende quién los ve y si se confirma la recepción.

### Enviar mensajes

En la app y en la interfaz web, el destino va en el campo del mensaje directo (DM): vacío para todos; si no, un número de grupo o un indicativo con SSID. En la consola USB, todos los mensajes empiezan por `::` y el destino va entre llaves.

| Destino | Lo que escribes en la consola |
| --- | --- |
| Todos | `::Hello all` |
| Grupo 232 | `::{232}Hello OE` |
| Mensaje directo | `::{OE0XXX-1}Hello` |

En el campo de texto de la interfaz web caben 149 bytes, algo menos en los mensajes directos y de grupo. Una letra con tilde ocupa 2 bytes; un emoji, normalmente 4.

- **El SSID cuenta:** un mensaje directo va exactamente a un nodo. Un mensaje a `OE0XXX-10` no llega a `OE0XXX-13`.
- **Responder en la app:** mantén pulsado el mensaje. "Direct Message" responde directamente al remitente; "Reply To", en un grupo, responde a todo el grupo.
- **Emojis:** usa el teclado de emojis del teléfono. Muchas pantallas de nodos no pueden mostrarlos, por ejemplo en la T-Deck; aun así, el mensaje llega sin cambios.

### Estado de entrega en la interfaz web

| Símbolo | Significado |
| --- | --- |
| sin símbolo | ningún otro nodo lo ha oído todavía |
| ✓ | lo ha oído otro nodo |
| ☑ | confirmado |
| ✗ | mensaje directo sin confirmar después de todas las repeticiones |
| ✉ | un nodo almacén guarda el mensaje directo para el destino |

Un grupo no confirma la recepción. En los mensajes a todos y a grupos, ☑ solo significa que un gateway ha aceptado el mensaje, no que alguien lo haya leído. En los mensajes directos, ☑ viene del destinatario.

### Estado de entrega en la app

La app usa símbolos distintos de los de la interfaz web: en la app, la marca de verificación solo significa "enviado" (a fecha de 12/2026).

| Símbolo en la app | Significado |
| --- | --- |
| marca de verificación | enviado |
| nube | otra estación ha oído el mensaje y lo ha retransmitido |
| nube con marca de verificación | confirmado: por el destinatario en los mensajes directos, por un gateway en los demás |
| nube tachada | solo en mensajes directos: sin confirmación después de seis minutos; aun así puede haber llegado |

Un mensaje directo se transmite hasta cuatro veces, con unos 40 segundos entre una y otra. Una línea como `OE0XXX-1 :ack358` es el acuse de recibo de tu propio mensaje directo, no un texto de la otra estación. Aparece en los gateways cuando el acuse llega por el servidor.

### Grupos

Puedes suscribirte a un máximo de seis grupos, separados por punto y coma:

```
--setgrc 232;2321;20;9
```

Si no configuras ninguno, el nodo muestra todos los grupos. Los mensajes a todos y los directos se muestran siempre, sin importar la lista de grupos; `--nomsgall on` oculta los mensajes a todos. `--setgrc` sin valor borra la lista; `--info` la muestra.

- Un grupo ("talkgroup" en algunas redes) es un número de 1 a 99999. No hay que registrarse en ningún sitio, basta con introducir el número.
- No hay comodines como `222*`.
- `--setgrc` descarta o recorta los valores no válidos sin dar ningún error; comprueba el resultado con `--info`.

| Grupo | Zona |
| --- | --- |
| 9 | local, solo por radio, no pasa por el servidor |
| 91 a 99 | local: el servidor no los reenvía (a fecha de 12/2026) |
| 10 | en alemán, todo el mundo |
| 20 | Alemania, Austria, Suiza |
| 232 | Austria |
| 2321 a 2329 | OE1 a OE9 |
| 262 | Alemania |
| 26200 a 26299 | grupos regionales de Alemania |

**El grupo 9** se queda en la radio: solo reciben el mensaje las estaciones a las que se llega directamente o a través de otros nodos, de forma predeterminada en 4 saltos como máximo. No hace falta ningún gateway. La nube con marca de verificación en la app, o ☑ en la interfaz web, aquí solo significa que un gateway ha oído el mensaje por radio.

**"(via BOT)"** al final de un mensaje, como se ve en los grupos italianos que empiezan por 222 o 292: se escribió en Telegram y un programa lo ha retransmitido. Las respuestas por radio también aparecen allí (a fecha de 1 de enero de 2027).

La lista completa está en la [página de grupos de la ICSSW](https://icssw.org/en/grc-gruppen-call).

### ¿Cuánto tiempo se conservan los mensajes?

**Muy poco tiempo, y esto no se puede ampliar: el límite lo pone la memoria de la placa. Un nodo está pensado para usarse con una app, y es la app la que guarda los mensajes.**

El nodo guarda en memoria una lista pequeña, en la que las posiciones y las confirmaciones también van desplazando a los mensajes más antiguos. Un reinicio la borra. La interfaz web lee la misma lista, así que allí desaparecen los mensajes más antiguos y sus símbolos de entrega. Conserva hasta 200 mensajes mientras la página siga abierta en el navegador. Un [nodo almacén](#nodo-almacén) guarda mensajes directos para otros, pero no es un archivo.

### ¿Qué camino ha seguido mi mensaje?

No se puede saber. Un mensaje viaja por varios caminos a la vez, y la ruta que se muestra es solo uno de ellos, véase [Por qué la ruta muestra solo un camino](handbook/04-radio-and-mesh.md#por-qué-la-ruta-muestra-solo-un-camino).

### Mensajes desde y hacia APRS

De esto se encarga el servidor, no el firmware (a fecha de 12/2026, [ICSSW: Unified Messaging](https://icssw.org/en/unified-messaging/)):

- **De MeshCom a APRS:** un mensaje directo al indicativo APRS, con un texto que empiece por `APRS:`, por ejemplo `APRS:Hello`. Una respuesta también funciona sin `APRS:` si la estación APRS escribió en las últimas 24 horas a una estación del mismo servidor.
- **De APRS a MeshCom:** un mensaje al indicativo completo con SSID; el nodo tiene que aparecer en línea en el panel (dashboard) del servidor. Con grupos no funciona.

### Botón del dispositivo

De fábrica, el botón solo está activo en la T-Beam (SX1278, SX1262, SX1268, Supreme) y en la Heltec V3. En todas las demás placas, incluida la T-Beam 1W, introduce antes `--button on`.

| Pulsación | La mayoría de las placas | T114 y T-Echo |
| --- | --- | --- |
| 1 × corta | mensaje o página de estado siguiente | página siguiente |
| 2 × corta | enviar la posición | encender o apagar la pantalla |
| 3 × corta | activar o desactivar el modo de seguimiento | activar o desactivar el modo de seguimiento |
| Larga | encender/apagar la pantalla o sueño profundo, según la placa | T114: sueño profundo; T-Echo: apagado |

Una pulsación larga significa sueño profundo en las Heltec V3, V4, Wireless Tracker, Wireless Paper, E213 y en la LoRa32 V2.1. En la E290 solo redibuja la pantalla. En la T-Beam enciende o apaga la pantalla; a los 3 segundos pasa a sueño profundo.

### Posición y modo de seguimiento

- `--postime 1800` envía la posición cada 1800 segundos. Se admite de 300 a 86400; `0` restablece el valor predeterminado de 30 minutos. Esto solo vale con el GPS apagado (`--gps off`); con el GPS encendido, el nodo transmite cada 30 minutos. En la RAK4631, T114, T-Echo y Faketec, introduce `--postime` solo después de `--gps off` o `--track off`, o reinicia el nodo después.
- `--posprec 1` redondea tu posición a un minuto de arco; `--posprec exact` la envía con exactitud.
- `--track on` envía posiciones según el movimiento (SmartBeaconing) en la frecuencia de LoRa APRS. Además, como mucho cada 5 minutos, envía una posición a la red MeshCom. Sin posición GPS válida (fix), con el código de país `868` y en la LoRa32 V2.1, el nodo transmite solo en la red MeshCom. La frecuencia de LoRa APRS en la banda de 433 MHz es 433.775 MHz: un iGate de LoRa APRS oye estas transmisiones, un nodo MeshCom no. Con el código de país `PL`, las placas ESP32 usan 434.855 MHz.

> ⚠️ En el modo de seguimiento el nodo recibe peor MeshCom y se pueden perder mensajes. Déjalo desactivado en nodos fijos y gateways.

## 5. Red, gateway y HAMNET

La conexión de red solo hace falta para la interfaz web, el gateway y los servicios de red. Para funcionar únicamente por radio no se necesita. Las placas ESP32 usan WiFi; la T-ETH-Elite y la T-Connect Pro, también Ethernet (se activa con `--netmode eth`), y la RAK4631, un módulo Ethernet (RAK13800).

### WiFi e interfaz web (ESP32)

```
--setssid MyWiFi
--setpwd MyPassword
--webserver on
--webpwd WebPassword
--reboot
```

Si el nodo se reinicia solo entre medias, introduce después los comandos que falten. Dentro de la misma red, la página se abre en `http://<IP address>`; `--wifiset` muestra la dirección.

Donde no haya WiFi, `--wifiap on` abre un punto de acceso propio del nodo, con el indicativo como nombre y la página en `http://192.168.4.1`. El punto de acceso no tiene contraseña y desactiva el modo gateway.

**¿No hay dirección IP aunque el nombre del WiFi es correcto?**

- Solo 2.4 GHz; las placas no pueden usar 5 GHz.
- Configura `--setssid` y `--setpwd` (en una red abierta, `--setpwd none`) y reinicia. Sin indicativo, el nodo no se conecta.
- El router tiene que admitir WPA2; "WPA3 only" (solo WPA3) o PMF obligatorio dejan fuera al nodo.
- Desde la 4.41a, la página también se abre con un nombre DNS; las versiones de 4.40a.10.28 a 4.40a.12.02 pueden responder "403" a eso.

La interfaz web contiene, entre otras cosas, información, mensajes, meteorología, posición, estaciones oídas (MHeard), rutas, vecinos, espectro, gestión remota y configuración.

### Configurar un gateway

Lo que otros llaman "iGate" es en MeshCom un gateway. La retransmisión por radio (repetidor, digi) sigue activa.

1. Configura el WiFi o Ethernet. La T-ETH-Elite y la T-Connect Pro usan WiFi de forma predeterminada; `--netmode eth` cambia a Ethernet y `--netmode wifi` vuelve al WiFi. El nodo se reinicia cada vez.
2. Elige el servidor: `--gateway srv OE`. Si el gateway ya está activado, el nodo se reinicia a continuación.
3. Elige la red: `--setnet auto`. Si su propia dirección es 44.x.x.x, el nodo usa HAMNET; si no, Internet. `hamnet` o `inet` fijan la red de forma permanente. Después el nodo se reinicia (la T-Deck y la T-Deck Plus no); espera a que lo haga antes del siguiente comando.
4. Activa el gateway: `--gateway on` y después `--reboot`.
5. Comprueba en el [panel (dashboard) de MeshCom](https://meshcom.oevsv.at) que aparece el nodo.

| Código | Servidor | Internet | HAMNET |
| --- | --- | --- | --- |
| `OE` | Austria y todo el mundo (predeterminado) | meshcom.oevsv.at | 44.143.8.143 |
| `DL` | Alemania | meshcom.hamnet.network | a través de `HC` |
| `HC` | Hamcloud | a través de `DL` | 44.148.230.197 |
| `HB` | Suiza | meshcom.emcomm.ch | 44.142.42.59 |
| `IT` | Italia | meshcom.dig-italia.it | no tiene |
| `SP` | Polonia | sp.meshcom.pl | no tiene |
| `PA` | Países Bajos | 44.137.42.40 | 44.137.42.40 |
| `TT` | servidor de pruebas | 89.185.97.35 | 44.143.8.141 |

**PA con la v4.41a.12.24:** esta versión solo conoce la dirección HAMNET de PA. En una red doméstica normal, configura además `--setnet hamnet`; de lo contrario, el nodo muestra la dirección de servidor 0.0.0.0. Introduce `--setnet auto` antes de cambiar a otro servidor.

**¿El nodo vuelve a `OE`?** Si tocas la marca de verificación verde en la app sin haber elegido antes otra entrada de la lista, la app envía `OE`, muestre lo que muestre la lista (app 4.31, a fecha de 1 de enero de 2027).

- Si ya se muestra tu servidor, volver a tocarlo no tiene ningún efecto. Elige primero otra entrada, después tu servidor, y entonces toca la marca de verificación verde. La página Info de la interfaz web muestra el resultado.
- Sin la app: `--gateway srv SP` con el código de tu servidor, o "Country server" en la página Setup.
- El firmware antiguo no conoce todos los servidores: `IT` necesita la v4.35s; `HC`, `HB` y `SP` necesitan la v4.41a.

**¿Está caído el servidor?** `--info` muestra en la línea `Server:` si ha respondido en los últimos 65 segundos. Si no es así, comprueba primero tu propia conexión a Internet o HAMNET y después el panel del servidor. El funcionamiento por radio continúa; el nodo lo reintenta solo y no cambia a otro servidor, véase [¿Cuándo se considera conectado un gateway?](handbook/05-network-and-gateway.md#cuándo-se-considera-conectado-un-gateway).

El nodo habla con el servidor por el puerto UDP 1990. Con `--gateway nopos` el gateway no reenvía posiciones; `--gateway pos` lo revierte.

### Dirección IP fija

```
--setownip 192.168.1.50
--setownms 255.255.255.0
--setowngw 192.168.1.1
--setowndns 192.168.1.1
```

Son valores de ejemplo para una red doméstica. En HAMNET, usa las direcciones que te asigne el coordinador responsable.

### Otros servicios de red

| Servicio | Puerto | Activar | Para qué sirve |
| --- | --- | --- | --- |
| Consola de red | TCP 2323 | `--netconsole on` | consola por la red (ESP32) |
| KISS | TCP 8001 | `--kiss on` | conectar programas APRS (ESP32) |
| AppLink | TCP 8002 | primero `--passwd <password>`, después `--applink on` | app por la red local en lugar de Bluetooth |
| UDP externo | UDP 1799 | `--extudpip <IP>`, después `--extudp on` | mensajes y valores medidos en JSON |

No todas las placas tienen todos los servicios. En la RAK4631, AppLink y el UDP externo se excluyen entre sí. El UDP externo solo acepta la dirección de un equipo, no `255.255.255.255`, véase [UDP externo](handbook/05-network-and-gateway.md#udp-externo). Sin `--passwd`, la consola de red queda abierta a cualquiera y AppLink no se puede activar.

Una vez configurado `--passwd`, un programa telnet corriente no puede iniciar sesión en la consola de red; usa `python3 tools/hmac_connect.py <IP address> --ask` del repositorio del firmware.

### Contraseñas y gestión remota

Hay tres credenciales distintas:

| Para | Comando | Longitud | ¿Olvidada? |
| --- | --- | --- | --- |
| Bluetooth | `--btcode` | 6 cifras | configura una nueva por USB; `000000` desactiva la protección |
| Interfaz web | `--webpwd` | hasta 19 caracteres | configura una nueva por USB o con la app; `none` la elimina |
| Consola de red, AppLink, gestión remota, KISS (con `--kiss auth on`) | `--passwd` | hasta 14 caracteres | configura una nueva por USB o con la app; `none` la elimina, y entonces la consola de red y KISS ya no la piden |

La página de actualización (OTA) no pide contraseña.

Una vez configurado `--passwd`, `--remotemgmt on` permite la gestión remota por radio. Los comandos se introducen en la página "Remote" de tu propio nodo, junto con la contraseña del nodo de destino. Van firmados, no cifrados, y solo se permite una selección fija, por ejemplo reiniciar, potencia de transmisión y gateway activado o desactivado. `--rmstrictsecurity on` (opcional, desactivado de fábrica) bloquea a los remitentes tras varios intentos fallidos.

> ⚠️ Usa estos servicios solo en tu propia red o en HAMNET, y nunca los expongas a Internet. Las conexiones no van cifradas.

## 6. Sensores y funciones adicionales

Los sensores se activan uno a uno; sus valores se envían con la posición o como telemetría. `--help` muestra qué sensores admite una placa.

### Sensores

| Sensor | Mide | Comando |
| --- | --- | --- |
| BME280 | temperatura, humedad, presión | `--bme on` |
| BMP280 | temperatura, presión | `--bmp on` |
| BMP390 | temperatura, presión | `--390 on` |
| BME680 | temperatura, humedad, presión, gas | `--680 on` |
| CCS811 | CO₂ equivalente | `--811 on` |
| AHT20, SHT21 | temperatura, humedad | `--aht20 on`, `--sht21 on` |
| DS18B20, DHT11, DHT22 | temperatura; los DHT, también humedad | `--onewire on`, para los DHT además `--dht 11` o `--dht 22` |
| INA226 | tensión, corriente | `--ina226 on` |
| LTR390 (solo ESP32, no en placas de tinta electrónica ni T-Deck Pro) | índice UV | `--uv on` |
| Anemómetro (solo ESP32, no en placas de tinta electrónica ni T-Deck Pro) | velocidad del viento | `--wind on` |

`--showI2C` lista los dispositivos I²C conectados; `--weather` muestra los valores actuales. Corrige las desviaciones con `--tempoff in 1.5` (interior) o `--tempoff out 1.5` (exterior).

**Conexión (I²C).** Alimenta el sensor con 3.3 V y conéctalo a SDA y SCL de la placa.

Los pines SDA y SCL de cada placa, y los sensores que faltan en su firmware: [tabla de pines](handbook/07-sensors-telemetry-weather.md#conectar-un-sensor).

**No se encuentra el sensor:**

1. `--showI2C` muestra si algo responde en la dirección. Si no, revisa la alimentación, SDA y SCL.
2. Activa el sensor con su comando.
3. `--wx` muestra `found` o `error` detrás del sensor; en el INA226, solo `on` u `off`, donde `off` justo después de activarlo significa que no se ha encontrado.

Direcciones: BME280 en 0x76 (T-Echo: 0x77), BMP280 en 0x77, BME680 en 0x76 o 0x77, BMP390 en 0x77, AHT20 en 0x38, INA226 en 0x40 (otras direcciones: [INA226](handbook/07-sensors-telemetry-weather.md#ina226)). Si un BME280 o BMP280 está en la otra dirección, usa el otro comando: `--bme on` busca en 0x76 y `--bmp on` en 0x77; el nodo reconoce por sí mismo el tipo de sensor. Un BME680 no se puede usar junto con un BME280 o BMP280.

### Estación meteorológica en APRS-IS (ESP32)

Con WiFi e Internet, el nodo envía sus datos meteorológicos directamente a APRS-IS. La estación meteorológica necesita un indicativo propio con SSID, distinto del indicativo del nodo.

```
--aprswxcall OE0XXX-13
--aprsis pass 12345
--aprswxint 10
--aprswx on
```

### Nodo almacén

Un nodo almacén guarda mensajes directos para estaciones que en ese momento no están accesibles. `--store own`, `list` o `heard` determinan para quién; `--storetime` fija de 1 a 168 horas y `--mbox` muestra el contenido. `list` usa los indicativos de `--storecall`. El buzón solo existe en las placas ESP32-S3 y en la RAK4631, T114, T-Echo y Faketec, no en las placas con el ESP32 clásico como la T-Beam (SX1278, SX1262, SX1268), la LoRa32 V2.1 y la Heltec V2.

### Batería y ahorro de energía

- `--lowpower on` baja el reloj de la CPU a 80 MHz (ESP32, no en T-Deck ni T-Deck Plus); en placas antiguas, después de un reinicio. La Heltec V3, Wireless Stick V3, Wireless Paper, E22 con ESP32-S3, LoRa32 V2.1 y T-Beam (SX1278, SX1262, SX1268) además duermen entre paquetes mientras el WiFi y el GPS estén apagados; la LoRa32 y la T-Beam, solo si también está apagado el Bluetooth.
- `--ble off` y `--wifi off` apagan partes de la radio. El Bluetooth sigue activo 5 minutos después de cada reinicio, así que siempre queda como vía de acceso. Si no quedara ninguna otra vía de acceso, el nodo se niega; `--ble off confirm` o `--wifi off confirm` lo apagan de todos modos.
- `--display off` apaga la pantalla y `--display on` vuelve a encenderla. Al pulsar un botón o al llegar un mensaje se enciende un momento; con `--msgwake off`, los mensajes no la encienden. En la Heltec Wireless Tracker esto necesita la v4.40a o más reciente. Iconos y teclas de la T-Deck: [T-Deck y T-Deck Plus](handbook/08-devices-and-power-saving.md#t-deck-y-t-deck-plus).
- `--maxv 4.12` fija la tensión que cuenta como 100 %.

En la **T-Beam 1W**, el firmware limita el ajuste de potencia de transmisión según la alimentación: 19 dBm con una batería a 7.2 V o más, 18 dBm por debajo de eso y 16 dBm sin batería. El amplificador viene después, por lo que la potencia de salida es mayor (se han medido unos 32 dBm con el ajuste 19).

### Zumbador

Un zumbador conectado avisa de los mensajes y, en los directos, da el indicativo en Morse. En las placas ESP32, configura primero el pin: `--beep pin <GPIO>` y después `--beep on`. La T-Deck y la T-Deck Plus tienen sonidos propios; `--mute on` los silencia.

## 7. Referencia de comandos

Esta selección cubre el uso normal. `--help` en la consola muestra la lista completa para tu placa.

### Consultar

| Comando | Muestra |
| --- | --- |
| `--info` | nodo, firmware, datos básicos |
| `--pos` | posición y hora |
| `--lora` | parámetros de radio |
| `--mheard` | estaciones oídas, 12 horas |
| `--path` | rutas por remitente |
| `--neighbours` | matriz de vecinos |
| `--weather` | temperatura, humedad, presión |
| `--nodeset`, `--wifiset`, `--seset`, `--aprsset` | ajustes de nodo, red, sensores y APRS |

### Nodo

| Comando | Efecto |
| --- | --- |
| `--setcall <callsign>` | indicativo con SSID, reinicia |
| `--setname <name>` | nombre del operador |
| `--setctry <code>` | país y parámetros de radio, reinicia |
| `--setgrc <n;n;…>` | hasta seis grupos |
| `--settz <rule>` | zona horaria con horario de verano |
| `--utcoff <hours>` | diferencia fija con UTC, borra `--settz` |
| `--btcode <code>` | código Bluetooth, `000000` desactiva la protección |
| `--reboot` | reiniciar |
| `--deepsleep` | sueño profundo |
| `--cleanflash` | borra todos los ajustes, reinicia |

### Radio y malla

| Comando | Efecto |
| --- | --- |
| `--txpower <dBm>` | potencia de transmisión, el margen depende de la placa |
| `--mesh on/off` | retransmitir mensajes de otros |
| `--maxhop 1-6` | alcance de tus propios textos en saltos, predeterminado 4 |
| `--blockcall <list>` | bloquear indicativos, sustituye toda la lista; `none` la borra |
| `--sendpos` | enviar la posición de inmediato |
| `--sendhey` | enviar la baliza HEY de inmediato |
| `--spectrum` | explorar el espectro (la mayoría de las placas ESP32 con SX126x; no Heltec V4, EoRa-S3-400TB, E22 con ESP32-S3, T-Deck Pro, T5 E-Paper) |

### APRS y posición

| Comando | Efecto |
| --- | --- |
| `--setlat`, `--setlon`, `--setalt` | posición y altitud fijas |
| `--gps on/off` | receptor GPS |
| `--track on/off` | SmartBeaconing |
| `--postime <s>` | intervalo de posición |
| `--symid <character>`, `--symcd <character>` | tabla de símbolos APRS y símbolo |
| `--aprscomment <text>` | comentario, 25 bytes salen al aire |

### Red

| Comando | Efecto |
| --- | --- |
| `--setssid`, `--setpwd` | credenciales del WiFi, `none` las borra |
| `--wifiap on/off` | punto de acceso propio |
| `--webserver on/off` | interfaz web |
| `--webpwd <password>` | contraseña de la interfaz web |
| `--gateway on/off` | modo gateway |
| `--gateway srv <code>` | servidor del gateway |
| `--setnet auto/inet/hamnet` | red hacia el servidor |
| `--passwd <password>` | contraseña del nodo para servicios de red y gestión remota |

En las versiones publicadas, algunos valores del protocolo son fijos y no se pueden cambiar, por ejemplo `--shortpath`, `--pingtime` y `--nbrrelay`. El nodo responde entonces con `[ERR];locked`.

## 8. Solución de problemas

`--info`, `--lora` y `--mheard` aclaran la mayoría de los problemas. Los más frecuentes están arriba.

| Problema | Comprueba |
| --- | --- |
| Se rechaza la actualización | carga la batería; con `safeboot_too_old` o `bootloader_dio`, usa el flasheador web. Más [preguntas sobre la actualización](#preguntas-frecuentes-sobre-la-actualización) |
| El nodo no aparece en el mapa | [comprueba la posición y el gateway](#el-nodo-no-aparece-en-el-mapa) |
| No hay estaciones en `--mheard`, nadie me oye | [comprueba recepción, transmisión y antena](#no-oigo-a-nadie-nadie-me-oye) |
| WiFi sin dirección IP | 2.4 GHz, nombre y contraseña, WPA2, véase [WiFi](#wifi-e-interfaz-web-esp32) |
| No se puede abrir la interfaz web | `--webserver on`, credenciales del WiFi, reinicio, dirección IP con `--wifiset` |
| El gateway no está en el panel del servidor | `--gateway on`, servidor y `--setnet`, puerto UDP 1990 en el cortafuegos, línea `Server:` en `--info`, véase [gateway](#configurar-un-gateway) |
| El GPS no encuentra posición | `--pos` muestra, por ejemplo, `SAT: 7 - fix - HDOP 1.4`; `nofix` significa que aún no hay una posición utilizable. Solo cuenta con más de 5 satélites y HDOP inferior a 6 (RAK4631 y Faketec: más de 4, inferior a 3; en ellas y en la página GPS de la T-Deck Pro el HDOP se muestra multiplicado por 100, así que 140 significa 1.4). Espera varios minutos a cielo abierto |
| La app no se vincula | conecta dentro de la app, borra la vinculación anterior, código Bluetooth, `--ble on`, una sola app, véase [Conectar la app](#conectar-la-app) |
| Pantalla oscura o ilegible | `--display on`; en OLED `--contrast 1-255`; una imagen fantasma en la E290 suele indicar que el [archivo es incorrecto](handbook/08-devices-and-power-saving.md#placas-de-tinta-electrónica); los caracteres que faltan en la fuente (como las letras polacas) se sustituyen |
| Un comando se rechaza o no tiene efecto | empieza con dos guiones `--` sin espacio entre ellos y termina con Intro; repite los comandos descartados durante la transmisión; `--help` lista los comandos de la placa |
| Se rechaza el indicativo | 9 caracteres como máximo, SSID incluido, escrito como `OE0XXX-1` |
| No se envía el mensaje | en la consola, empieza con `::`; no lo dirijas a tu propio indicativo |
| El grupo sigue vacío | lista de grupos en `--setgrc`; el grupo 9 solo va por radio |
| Hora incorrecta | configura `--settz`; la hora viene del GPS, de la red o de la radio |
| `No connection to GitHub` con `tls -9984` | la versión v4.41a.12.24 y las anteriores no conocen el nuevo certificado de GitHub, sobre todo en placas sin PSRAM como la Heltec V3. Actualiza una vez con el flasheador web o con `--ota-update` a una versión posterior a la v4.41a.12.24; reiniciar no sirve |

### El nodo no aparece en el mapa

- Sin posición guardada y sin posición GPS válida, el nodo no envía ninguna posición. Compruébalo con `--pos` y envíala con `--sendpos`.
- Un gateway conectado al servidor tiene que oír el nodo. Las posiciones recorren 2 saltos como máximo.
- La primera posición sale entre 100 y 130 segundos después del arranque; después, cada 30 minutos de forma predeterminada. Si para entonces el nodo no tiene ni posición guardada ni posición GPS, el siguiente intento no llega hasta pasado ese intervalo; en cuanto haya posición, usa `--sendpos`.
- Con `--gateway off` el nodo sigue transmitiendo por radio, pero solo aparece si lo oye otro gateway. "HF-only" en el mapa de MeshCom significa: no es un gateway (a fecha de 12/2026).
- Para dar una posición menos precisa, consulta `--posprec` en [Posición y modo de seguimiento](#posición-y-modo-de-seguimiento).

### No oigo a nadie, nadie me oye

1. **¿Recibe el nodo?** `--mheard` y la línea `RXSIL` en `--info`, véase [comprobar la recepción](handbook/04-radio-and-mesh.md#comprobar-la-recepción).
2. **¿Transmite?** `--sendpos`, o envía un mensaje al grupo 9. Un ✓ en la interfaz web significa que otro nodo lo ha oído.
3. **¿Hay alguien al alcance?** Mira el [mapa de MeshCom](https://meshmap.oevsv.at/). Después mejora la antena: banda correcta, vertical, al aire libre y en alto, cable corto. Eso sirve más que la potencia de transmisión.

### Informar de un problema

Informa de los errores en una [incidencia (issue) de GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues), con:

- versión y fecha de compilación, placa y chip de radio, salida de `--info`
- qué está activado (gateway, GPS, sensores) y cómo se grabó el firmware (borrando o sin borrar)
- en fallos de Bluetooth, el teléfono y la versión de la app
- los pasos que llevan al fallo
- un registro (log) como archivo de texto, grabado a 115200 baudios con el flasheador web o un programa de terminal

Quita antes las contraseñas, el código Bluetooth (línea `BTCODE`), los indicativos de otros y las posiciones.

## Fuentes

- [Firmware MeshCom en GitHub](https://github.com/icssw-org/MeshCom-Firmware): README, documentos en `docs/` y código fuente, commit `c009a43` del 30 de diciembre de 2026
- [ICSSW: instrucciones de MeshCom 4.0](https://icssw.org/en/meshcom-4-0-anleitungen/)
- [ICSSW: grupos](https://icssw.org/en/grc-gruppen-call)
- [ICSSW: gestión remota](https://icssw.org/en/remote-fernverwaltung/)
- [App MeshCom](https://icssw.org/en/meshcom-app)

La información sobre los comandos procede del código fuente y no se ha probado en un nodo.
