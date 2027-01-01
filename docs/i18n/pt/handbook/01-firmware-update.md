# Manter o firmware atualizado

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · situação em 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda o [Capítulo 2, Instalação](../USER_MANUAL.md#2-instalação).

## O firmware expira ao fim de 365 dias

> ⚠️ 365 dias após a data de compilação, o nó deixa de emitir e de receber. Uma atualização reinicia o prazo.

A partir de 30 dias antes, o ecrã, a interface web e `--info` avisam disso. Assim não ficam no ar, sem assistência, nós esquecidos com firmware antigo ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). Por isso, planeie uma atualização anual dos nós não assistidos.

## Que via é a indicada?

| Via | Placas | Quando |
| --- | --- | --- |
| Web flasher por USB | ESP32 | primeira instalação, necessidade de um bootloader ou Safeboot novo |
| Auto Update | ESP32 com acesso à Internet | atualização normal à distância |
| Página OTA (Safeboot) | ESP32 | ficheiro de firmware próprio, rede sem Internet |
| Ficheiro UF2 por USB | RAK4631, T114, T-Echo, Faketec | todas as atualizações |

O RAK4631, T114, T-Echo e Faketec só podem ser atualizados no local, por USB ou por Bluetooth com a app Nordic DFU. Pela rede mesh não é possível.

## Atualizar sem apagar

**Ao atualizar no web flasher, não apague a memória (Erase). Só assim se mantêm as definições.** O Auto Update e a página OTA não apagam nada.

Apagar só é necessário se antes havia outro firmware na placa, se o nó ainda tiver uma organização de memória muito antiga, sem Safeboot, ou se as definições tiverem ficado inutilizáveis. Depois, configure o nó de novo.

## Voltar à versão anterior

É possível: instale o ficheiro mais antigo da [página de versões](https://github.com/icssw-org/MeshCom-Firmware/releases) com o web flasher, a página OTA ou como ficheiro UF2. O Auto Update só oferece versões mais recentes. [Guarde primeiro as definições](02-console-clock-settings.md#guardar-e-transferir-definições), porque uma versão mais antiga nem sempre as aproveita.

## O nó fica apagado ou mudo após a gravação

Geralmente basta gravar de novo com o ficheiro certo. Passo a passo:

1. **ESP32, aguardar alguns minutos.** O nó pode estar no Safeboot. Se o firmware estiver intacto, volta a iniciá-lo ao fim de 3 minutos sem carregamento. Caso contrário, carregue de novo através da [página OTA](../USER_MANUAL.md#atualização-através-da-rede-esp32).
2. **Depois de gravar por USB**, prima uma vez o botão de reset, sem manter premido o botão BOOT.
3. **Verificar o ficheiro:** a placa e o chip de rádio correspondem? O T-Beam tem ficheiros separados para SX1278, SX1262 e SX1268, o E290 para [dois ecrãs](../USER_MANUAL.md#hardware-suportado). Depois grave de novo com o web flasher por USB, sem Erase.
4. **T-Beam 1W** que após uma atualização só mostra o ponto de acesso do atualizador (com o nome do indicativo, ou `MeshCom-OTA` sem indicativo): grave uma vez com o web flasher, ver `bootloader_dio` em [Mensagens de erro](#mensagens-de-erro).
5. **RAK4631:** prima duas vezes seguidas o botão do módulo e [copie de novo o ficheiro UF2](../USER_MANUAL.md#rak4631-t114-t-echo-faketec-ficheiro-uf2).

Se isto não ajudar, guarde o registo da consola USB (115200 baud) num ficheiro de texto e [comunique a falha](../USER_MANUAL.md#8-resolução-de-problemas).

## Auto Update (ESP32)

Cerca de uma vez por dia, o nó consulta a versão mais recente no GitHub e comunica-a. A instalação só se faz por comando ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)). Na página Info, um botão conduz pela verificação, pela descarga e pelo reinício; os comandos da consola estão no [Manual do Utilizador](../USER_MANUAL.md#atualização-a-partir-do-canal-de-versões-esp32).

- A imagem é verificada com SHA-256 e CRC antes de ser instalada.
- `--autoupdate auto` está bloqueado. Os comandos `--autoupdate delay`, `day` e `time` guardam um horário que, no modo `notify`, não desencadeia nada.
- Durante a atualização, o Bluetooth faz uma pausa em muitas placas. A app volta a ligar-se depois ([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)).

### Mensagens de erro

| Mensagem | Causa | Solução |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | o GitHub mudou de autoridade de certificação em 26 de dezembro de 2026; o firmware anterior ao [#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460) não a conhece | web flasher ou página OTA uma vez; reiniciar não ajuda |
| `Not enough free memory` | memória interna insuficiente, sobretudo no T-Deck com som e em ESP32 sem PSRAM | instalar firmware com o [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403) |
| `safeboot_too_old` | o Safeboot na memória flash é demasiado antigo | web flasher |
| `bootloader_dio` | ESP32-S3 com um bootloader antigo | web flasher |

A primeira mensagem afeta sobretudo placas sem PSRAM, por exemplo o Heltec V3 e o T-Beam. A versão `v4.41a.12.24` ainda não contém a correção.

## Página OTA no Safeboot (ESP32)

O Safeboot é um pequeno firmware que só aceita atualizações.

- Os ficheiros para um chip errado são rejeitados, e o nó permanece então no Safeboot ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Esta verificação não deteta uma placa errada com o mesmo chip. Por isso, confirme o nome do ficheiro.
- Além de `.bin`, o Safeboot aceita também os ficheiros comprimidos `.autoupdate` da versão publicada ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- As placas e-paper só voltam a chegar ao atualizador a partir do [#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405). Antes disso, o nó regressava ao firmware normal; nesse caso só o web flasher ajuda.
- Estas funções fazem parte do próprio Safeboot. Uma atualização através da rede renova apenas o firmware, não o Safeboot. Um Safeboot novo só chega ao nó com o web flasher ou o `esptool`.

`--id` indica o nome da placa e do build e, com isso, o ficheiro correspondente.

## Bootloader e tabela de partições por placa

Desde o [#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442), o T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro e T-ETH-Elite têm bootloader e tabela de partições próprios: `bootloader-s3-16.bin` e `partitions-16MB.bin`. Numa gravação completa com o `esptool`, use estes em vez dos ficheiros gerais. Os endereços mantêm-se (bootloader `0x0000`, tabela de partições `0x8000`). O LilyGo T3 S3 V1.3 e o EoRa-S3-400TB precisam de `bootloader-s3-4.bin` com o `partitions.bin` geral. Todas as outras placas ESP32-S3 usam `bootloader-s3.bin` e `partitions.bin`, mesmo que a sua memória flash seja maior. O primeiro arranque de um T-Deck depois do web flasher demora visivelmente mais.

## O que definir de novo após uma atualização

As definições mantêm-se em todas as versões aqui referidas. Exceções, conforme a versão anterior:

| Afeta | Após a atualização | Motivo |
| --- | --- | --- |
| T-Beam com SX127x, LoRa32 V2.1, em que correu o primeiro build da `v4.41a.12.24` de 25 de dezembro de 2026 (a versão foi compilada de novo no mesmo dia com o mesmo número) | se necessário `--txpower 20` (ver [potência de emissão](04-radio-and-mesh.md)) | esse build limitava a 17 dBm e guardava o valor; o atual volta a permitir 20 dBm ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| INA226 desligado de propósito | definir uma vez mais `--ina226 off` | só agora fica guardado de forma permanente ([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| Valores do INA226 na posição | `--ina226 tx on` | a predefinição é agora desligado ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Estação sem GPS ao nível do mar | `--setalt 0` | um 0 guardado conta como "não definido" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| Heltec V3 e RAK4631 com `--lowpower on` | se necessário, desligar WiFi, GPS e ecrã um a um | `--lowpower` já não os desliga em conjunto ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| DHT11, DHT22, LPS22 com desvio de correção | verificar `--tempoff in` | o desvio guardado passa agora a ter efeito ([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

Antes de atualizações maiores, [guarde as definições](02-console-clock-settings.md#guardar-e-transferir-definições).

---

[Manual do Utilizador](../USER_MANUAL.md) · [Consola, hora e definições](02-console-clock-settings.md) →
