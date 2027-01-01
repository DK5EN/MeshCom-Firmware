# Mantener el firmware al día

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado del [capítulo 2, Instalación](../USER_MANUAL.md#2-instalación).

## El firmware caduca a los 365 días

> ⚠️ A los 365 días de su fecha de compilación, el nodo ya no transmite ni recibe. Una actualización reinicia el plazo.

Desde 30 días antes, la pantalla, la interfaz web y `--info` avisan de ello. Así no quedan en el aire, sin vigilancia, nodos olvidados con firmware antiguo ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Por eso, planifica una actualización anual de los nodos desatendidos.

## ¿Qué método te conviene?

| Método | Placas | Cuándo |
| --- | --- | --- |
| Flasheador web por USB | ESP32 | primera instalación, o si hace falta un bootloader o un Safeboot nuevo |
| Auto Update | ESP32 con acceso a Internet | actualización normal a distancia |
| Página OTA (Safeboot) | ESP32 | archivo de firmware propio, red sin Internet |
| Archivo UF2 por USB | RAK4631, T114, T-Echo, Faketec | todas las actualizaciones |

La RAK4631, T114, T-Echo y Faketec solo se pueden actualizar en el sitio, por USB o por Bluetooth con la app DFU de Nordic. Por la malla no es posible.

## Actualizar sin borrar

**No borres (Erase) cuando actualices con el flasheador web. Solo así se conservan los ajustes.** Auto Update y la página OTA no borran nada.

Borrar solo hace falta si antes había otro firmware en la placa, si el nodo tiene todavía una distribución de memoria muy antigua sin Safeboot o si los ajustes han quedado inservibles. Después, vuelve a configurar el nodo.

## Volver a la versión anterior

Es posible: instala el archivo antiguo de la [página de versiones](https://github.com/icssw-org/MeshCom-Firmware/releases) con el flasheador web, con la página OTA o como archivo UF2. Auto Update solo ofrece versiones más nuevas. Antes, [guarda los ajustes](02-console-clock-settings.md#guardar-y-transferir-los-ajustes), porque una versión antigua no siempre los acepta.

## El nodo se queda apagado o mudo después de grabarlo

Normalmente basta con volver a grabar el archivo correcto. Paso a paso:

1. **ESP32, espera unos minutos.** Puede que el nodo esté en Safeboot. Si el firmware está intacto, Safeboot lo vuelve a arrancar a los 3 minutos si no se sube nada. De lo contrario, vuelve a subir el firmware por la [página OTA](../USER_MANUAL.md#actualización-por-la-red-esp32).
2. **Después de grabar por USB**, pulsa una vez el botón de reset sin mantener pulsado el botón BOOT.
3. **Comprueba el archivo:** ¿coinciden la placa y el chip de radio? La T-Beam tiene archivos distintos para SX1278, SX1262 y SX1268; la E290, para [dos pantallas](../USER_MANUAL.md#hardware-compatible). Después vuelve a grabar por USB con el flasheador web, sin Erase.
4. **T-Beam 1W** que, después de una actualización, solo muestra el punto de acceso del actualizador (se llama como el indicativo, o `MeshCom-OTA` si no hay indicativo): grábala una vez con el flasheador web, véase `bootloader_dio` en [Mensajes de error](#mensajes-de-error).
5. **RAK4631:** pulsa dos veces seguidas el botón del módulo y [vuelve a copiar el archivo UF2](../USER_MANUAL.md#rak4631-t114-t-echo-faketec-archivo-uf2).

Si eso no ayuda, guarda el registro de la consola USB (115200 baudios) como archivo de texto e [informa del fallo](../USER_MANUAL.md#8-solución-de-problemas).

## Auto Update (ESP32)

Más o menos una vez al día, el nodo consulta la última versión en GitHub y avisa. Solo se instala si se lo ordenas ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). En la página Info, un botón te guía para comprobar, descargar y reiniciar; los comandos de consola están en el [manual de usuario](../USER_MANUAL.md#actualización-desde-el-canal-de-versiones-esp32).

- La imagen se comprueba con SHA-256 y CRC antes de instalarse.
- `--autoupdate auto` está bloqueado. Los comandos `--autoupdate delay`, `day` y `time` guardan un horario que en el modo `notify` no desencadena nada.
- Durante la actualización, el Bluetooth se detiene en muchas placas. Después la app se vuelve a conectar ([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)).

### Mensajes de error

| Mensaje | Causa | Solución |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | GitHub cambió de autoridad de certificación el 26 de diciembre de 2026; el firmware anterior a [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) no la conoce | usa una vez el flasheador web o la página OTA; reiniciar no sirve |
| `Not enough free memory` | poca memoria interna, sobre todo en la T-Deck con sonido y en ESP32 sin PSRAM | instala un firmware con [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) |
| `safeboot_too_old` | el Safeboot de la memoria flash es demasiado antiguo | flasheador web |
| `bootloader_dio` | ESP32-S3 con un bootloader antiguo | flasheador web |

El primer mensaje afecta sobre todo a las placas sin PSRAM, por ejemplo Heltec V3 y T-Beam. La versión `v4.41a.12.24` todavía no contiene la corrección.

## Página OTA en Safeboot (ESP32)

Safeboot es un firmware pequeño que solo acepta actualizaciones.

- Los archivos para otro chip se rechazan y el nodo se queda en Safeboot ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Esta comprobación no detecta una placa equivocada con el mismo chip. Por eso, comprueba tú el nombre del archivo.
- Además de `.bin`, Safeboot acepta los archivos comprimidos `.autoupdate` de la versión publicada ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- Las placas de tinta electrónica solo vuelven a entrar en el actualizador a partir de [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405). Antes, el nodo volvía a arrancar con el firmware normal; en ese caso solo sirve el flasheador web.
- Estas funciones forman parte del propio Safeboot. Una actualización por la red renueva solo el firmware, no Safeboot. Un Safeboot nuevo solo llega al nodo con el flasheador web o con `esptool`.

`--id` indica la placa y el nombre de la compilación y, por tanto, el archivo que corresponde.

## Bootloader y tabla de particiones de cada placa

Desde [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442), la T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro y T-ETH-Elite tienen un bootloader y una tabla de particiones propios: `bootloader-s3-16.bin` y `partitions-16MB.bin`. Si haces una grabación completa con `esptool`, usa estos en lugar de los archivos generales. Las direcciones no cambian (bootloader `0x0000`, tabla de particiones `0x8000`). La LilyGo T3 S3 V1.3 y la EoRa-S3-400TB necesitan `bootloader-s3-4.bin` con el archivo general `partitions.bin`. Todas las demás placas ESP32-S3 usan `bootloader-s3.bin` y `partitions.bin`, aunque su memoria flash sea mayor. El primer arranque de una T-Deck después del flasheador web tarda bastante más.

## Qué hay que volver a configurar después de actualizar

Los ajustes se conservan con todas las versiones que se nombran aquí. Excepciones, según la versión anterior:

| Afecta a | Después de actualizar | Motivo |
| --- | --- | --- |
| T-Beam con SX127x y LoRa32 V2.1 en las que funcionó la primera compilación de `v4.41a.12.24`, del 25 de diciembre de 2026 (la versión se volvió a compilar el mismo día con el mismo número) | si hace falta, `--txpower 20` (véase [potencia de transmisión](04-radio-and-mesh.md)) | esa compilación limitaba a 17 dBm y guardaba el valor; la compilación actual vuelve a permitir 20 dBm ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| INA226 desactivado a propósito | vuelve a configurar una vez `--ina226 off` | hasta ahora no se guardaba de forma permanente ([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| Valores del INA226 en la posición | `--ina226 tx on` | ahora está desactivado de forma predeterminada ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Estación sin GPS al nivel del mar | `--setalt 0` | un 0 guardado cuenta como "no configurado" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Heltec V3 y RAK4631 con `--lowpower on` | si hace falta, apaga por separado el WiFi, el GPS y la pantalla | `--lowpower` ya no los apaga a la vez ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| DHT11, DHT22, LPS22 con corrección | comprueba `--tempoff in` | la corrección guardada ahora sí se aplica ([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

Antes de una actualización grande, [guarda los ajustes](02-console-clock-settings.md#guardar-y-transferir-los-ajustes).

---

[Manual de usuario](../USER_MANUAL.md) · [Consola, hora y ajustes](02-console-clock-settings.md) →
