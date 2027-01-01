# Mensajes, entrega y nodos almacén

[← Manual de usuario](../USER_MANUAL.md) · [Todos los capítulos detallados](README.md) · actualizado: 31 de diciembre de 2026 · Firmware 4.41a (`dev`)

Capítulo detallado del [capítulo 4, Uso](../USER_MANUAL.md#4-uso) y del apartado [Nodo almacén](../USER_MANUAL.md#nodo-almacén).

## El camino de un mensaje directo

1. El nodo envía el mensaje y espera la confirmación del destinatario.
2. Si no llega ninguna, lo repite hasta tres veces, a intervalos de 40 segundos. En total son cuatro transmisiones en poco más de dos minutos ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).
3. El destinatario muestra el mensaje una sola vez, pero confirma cada repetición.
4. Si no llega ninguna confirmación, el mensaje se da por fallido (✗).

Desde [#1168](https://github.com/icssw-org/MeshCom-Firmware/pull/1168), cada repetición lleva un identificador nuevo. Por eso los nodos retransmisores la vuelven a reenviar. Como consecuencia, los nodos con firmware muy antiguo pueden mostrar el texto varias veces.

Los mensajes a todos y a grupos no tienen confirmación del destinatario.

En un gateway puede aparecer en la app una línea como `OE0XXX-1 :ack358`. No es un mensaje nuevo, sino el acuse de recibo de tu mensaje directo. Ha llegado por el servidor.

## Longitud del texto

- La entrada en la app, la web y la T-Deck cuenta en bytes: 149 bytes; en los mensajes directos y de grupo, menos el destino. Una letra con tilde ocupa 2 bytes; un emoji, normalmente 4 ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)).
- Con un `--maxhop` alto, el nodo rechaza los textos muy largos, porque cada retransmisión alarga la trama. Antes se recortaban por el camino ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)).
- Los caracteres que una pantalla no puede mostrar se sustituyen por otros parecidos, por ejemplo `ł` por `l` ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)). El texto transmitido no cambia.

## Cola de transmisión

El nodo solo transmite cuando el canal está libre. Hasta entonces, los mensajes esperan en una cola. La interfaz web la muestra como "TX queue".

| Qué está en espera | Caduca después de |
| --- | --- |
| tus propios textos y los mensajes pendientes de confirmación | no caducan por el tiempo de espera |
| textos retransmitidos | 300 s |
| balizas HEY | 180 s |
| posiciones | 120 s |
| confirmaciones retransmitidas | 90 s |

Si envías demasiado y demasiado rápido, tu propio nodo te responde con códigos Q. Nunca salen al aire ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115), [#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)):

| Mensaje | Significado |
| --- | --- |
| `QRS` | envía más despacio |
| `QRT` | deja de enviar, cola llena |
| `QTA` | el mensaje se ha descartado |
| `QRV` | listo de nuevo |

## El nodo almacén en detalle

Un nodo almacén guarda mensajes directos para estaciones que en ese momento no están accesibles. Los entrega en cuanto vuelve a oír directamente al destino. Disponible en las placas ESP32-S3, RAK4631, T114, T-Echo y Faketec ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).

| Ajuste | Efecto | Predeterminado |
| --- | --- | --- |
| `--store off` | desactivado | sí |
| `--store own` | destinos con el mismo indicativo que el nodo, con cualquier SSID | |
| `--store list` | indicativos de `--storecall`, 16 como máximo | |
| `--store heard` | destinos oídos en las últimas 12 horas | |
| `--storetime 1-168` | tiempo de conservación en horas | 24 |
| `--storeslots 1-50` | número de huecos | 50 |
| `--storenotice on/off` | aviso `:sto` al remitente | activado |

Así hace la entrega:

- nueve intentos en poco más de siete minutos, después una pausa de una hora
- como máximo 20 acciones por hora, y ninguna con más del 25 % de ocupación del canal
- se detiene en cuanto el destino confirma u otro nodo entrega el mismo mensaje

> ℹ️ El buzón está solo en la memoria de trabajo. Un reinicio borra todos los mensajes guardados. Tampoco es un archivo que se pueda consultar: no se pueden recuperar de él mensajes antiguos.

Un gateway con buzón también acepta mensajes directos del servidor ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Con firmware anterior a [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257), un nodo almacén podía repetir el mismo mensaje durante horas; actualiza esos nodos, por favor.

Para tu propio tráfico de radio suele bastar `--store own`. `--store heard` es adecuado para nodos permanentes bien situados.

## Ping

```
--pingcall OE0XXX-1
--ping start
--ping stop
--pingcall none
```

El destino es siempre un indicativo, no un grupo ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). El intervalo y el número son fijos. El resultado permanece 10 segundos en la pantalla ([#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280)). En el modo de seguimiento, el nodo no envía pings, pero responde a los de otros ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

Mientras haya un destino de ping configurado, el nodo no envía ni `HEY` ni `HN`, tampoco después de un reinicio. `--ping stop` solo termina los pings. Por eso, introduce `--pingcall none` después de la prueba.

## Ocultar el tráfico no deseado

- `--blockcall OE0XXX` descarta todo lo que venga de este indicativo o pase por él, con cualquier SSID; `--blockcall OE0XXX-5` bloquea solo ese SSID. Lo que introduces sustituye toda la lista: 16 entradas como máximo, separadas por comas. `none` borra la lista; `--blockcall` solo, sin valor, la muestra ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--nomsgall on` oculta los mensajes a todos: en la pantalla, en la app y en la interfaz web. Se siguen retransmitiendo.
- `--nopmother on` no pasa los mensajes directos de otras estaciones al UDP externo ni a KISS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

---

← [Consola, hora y ajustes](02-console-clock-settings.md) · [Manual de usuario](../USER_MANUAL.md) · [Radio, malla y vecindario](04-radio-and-mesh.md) →
