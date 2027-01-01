# Mensagens, entrega e nós de armazenamento

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · situação em 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda o [Capítulo 4, Utilização](../USER_MANUAL.md#4-utilização) e a secção [Nó de armazenamento](../USER_MANUAL.md#nó-de-armazenamento).

## O percurso de uma mensagem direta

1. O nó envia a mensagem e espera pela confirmação do destinatário.
2. Se não chegar nenhuma, repete até três vezes, com intervalos de 40 segundos. São ao todo quatro emissões em pouco mais de dois minutos ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).
3. O destinatário mostra a mensagem uma só vez, mas confirma cada repetição.
4. Se não chegar confirmação, a mensagem é dada como falhada (✗).

Desde o [#1168](https://github.com/icssw-org/MeshCom-Firmware/pull/1168), cada repetição leva um identificador novo. Por isso, os retransmissores voltam a encaminhá-la. Em consequência, nós com firmware muito antigo podem mostrar o texto várias vezes.

As mensagens para todos e para grupos não têm confirmação do destinatário.

Num gateway pode aparecer na app uma linha como `OE0XXX-1 :ack358`. Não é uma mensagem nova, mas o recibo da própria mensagem direta. Chegou através do servidor.

## Comprimento do texto

- A introdução na app, na interface web e no T-Deck conta em bytes: 149 bytes, menos o destino nas mensagens diretas e de grupo. Uma letra acentuada ocupa 2 bytes, um emoji geralmente 4 ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)).
- Com um `--maxhop` alto, o nó rejeita textos muito longos, porque cada retransmissor torna a trama mais comprida. Antes eram cortados pelo caminho ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)).
- Os caracteres que um ecrã não consegue mostrar são transliterados, por exemplo `ł` para `l` ([#1249](https://github.com/icssw-org/MeshCom-Firmware/pull/1249)). O texto emitido não se altera.

## Fila de emissão

O nó só emite quando o canal está livre. Até lá, as mensagens esperam numa fila. A interface web mostra-as como "TX queue".

| O que espera | Expira após |
| --- | --- |
| textos próprios e mensagens com confirmação pendente | não expira por tempo de espera |
| textos retransmitidos | 300 s |
| balizas HEY | 180 s |
| posições | 120 s |
| confirmações retransmitidas | 90 s |

A quem envia demasiado e depressa demais, o próprio nó responde com códigos Q. Estes nunca vão para o ar ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115), [#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)):

| Mensagem | Significado |
| --- | --- |
| `QRS` | enviar mais devagar |
| `QRT` | parar de enviar, fila cheia |
| `QTA` | a mensagem foi descartada |
| `QRV` | de novo pronto |

## O nó de armazenamento em pormenor

Um nó de armazenamento guarda mensagens diretas para estações que de momento não estão acessíveis. Entrega-as assim que volta a ouvir diretamente o destino. Disponível em placas ESP32-S3, RAK4631, T114, T-Echo e Faketec ([#1186](https://github.com/icssw-org/MeshCom-Firmware/pull/1186)).

| Definição | Efeito | Predefinição |
| --- | --- | --- |
| `--store off` | desligado | sim |
| `--store own` | destinos com o mesmo indicativo do nó, qualquer SSID | |
| `--store list` | indicativos de `--storecall`, 16 no máximo | |
| `--store heard` | destinos ouvidos nas últimas 12 horas | |
| `--storetime 1-168` | tempo de armazenamento em horas | 24 |
| `--storeslots 1-50` | número de lugares | 50 |
| `--storenotice on/off` | aviso `:sto` ao remetente | ligado |

A entrega faz-se assim:

- nove tentativas em pouco mais de sete minutos, depois uma pausa de uma hora
- no máximo 20 ações por hora e nenhuma com mais de 25 % de ocupação do canal
- termina assim que o destino confirma ou outro nó entrega a mesma mensagem

> ℹ️ A caixa de correio existe apenas na memória de trabalho. Um reinício apaga todas as mensagens guardadas. Também não é um arquivo para consultar mais tarde: não se podem ir lá buscar mensagens antigas.

Um gateway com caixa de correio aceita também mensagens diretas vindas do servidor ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Com firmware anterior ao [#1257](https://github.com/icssw-org/MeshCom-Firmware/pull/1257), um nó de armazenamento podia repetir a mesma mensagem durante horas; atualize esses nós.

Para o próprio tráfego de rádio, `--store own` é geralmente suficiente. `--store heard` é indicado para nós permanentes bem situados.

## Ping

```
--pingcall OE0XXX-1
--ping start
--ping stop
--pingcall none
```

O destino é sempre um indicativo, não um grupo ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). O intervalo e o número são fixos. O resultado fica no ecrã durante 10 segundos ([#1280](https://github.com/icssw-org/MeshCom-Firmware/pull/1280)). No modo track, o nó não envia pings, mas responde aos dos outros ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

Enquanto houver um destino de ping definido, o nó não envia `HEY` nem `HN`, mesmo após um reinício. `--ping stop` termina apenas os pings. Por isso, introduza `--pingcall none` depois do teste.

## Ocultar tráfego indesejado

- `--blockcall OE0XXX` descarta tudo o que venha deste indicativo ou através dele, com qualquer SSID; `--blockcall OE0XXX-5` bloqueia apenas este SSID. A introdução substitui a lista inteira: 16 entradas no máximo, separadas por vírgulas. `none` limpa a lista, `--blockcall` sozinho mostra-a ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--nomsgall on` oculta as mensagens para todos: no ecrã, na app e na interface web. Continuam a ser retransmitidas.
- `--nopmother on` não passa as mensagens diretas de outras estações ao UDP externo nem ao KISS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

---

← [Consola, hora e definições](02-console-clock-settings.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Rádio, mesh e vizinhança](04-radio-and-mesh.md) →
