# Dispositivos, ecrã e poupança de energia

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · Situação em: 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda as secções [Botão do dispositivo](../USER_MANUAL.md#botão-do-dispositivo), [Bateria e poupança de energia](../USER_MANUAL.md#bateria-e-poupança-de-energia) e [Besouro](../USER_MANUAL.md#besouro).

## Poupança de energia

Desde o [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), cada consumidor tem o seu próprio interruptor, que também vale após um reinício.

| Comando | Efeito |
| --- | --- |
| `--wifi off` | WiFi desligado e, com ele, a interface web e o gateway |
| `--ble off` | Bluetooth desligado, continua ativo 5 minutos após cada reinício |
| `--gps off` | GPS desligado |
| `--display off` | ecrã desligado, não apenas escuro |
| `--msgwake off` | as mensagens não ativam o ecrã |
| `--lowpower on` | processador a 80 MHz (ESP32, exceto T-Deck e T-Deck Plus) |

- Se não restar nenhum acesso, o nó pede uma confirmação, por exemplo `--ble off confirm`.
- O Heltec V3, Wireless Stick V3, Wireless Paper, T-Beam (exceto Supreme e 1W), LoRa32 V2.1 e E22-S3 adormecem ainda entre pacotes com `--lowpower on`. Para isso, o WiFi e o GPS têm de estar desligados, e nos ESP32 mais antigos também o Bluetooth. Uma app ligada, o anemómetro ou um dispositivo SoftSer também impedem o adormecimento. `--lowpower` mostra o que o está a impedir no momento.
- O RAK4631, T114, T-Echo e Faketec adormecem por si; `--lowpower` não tem função neles.

Retransmissor a bateria, por exemplo com um Heltec V3:

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## Bateria

- **Leitura errada:** Se a tensão estiver errada, ajuda `--batt factor`; se só a percentagem estiver errada, `--maxv`.
- `--batt factor` funciona no E22, ESP32 LoRa-APRS com E22, EoRa-S3, T3 S3, LoRa32 V2.1, E213, Wireless Paper, T-Beam 1W, T-Deck e T-Deck Plus, não noutras placas. Fator novo = fator antigo × tensão medida com o multímetro ÷ tensão mostrada; `--info` mostra o antigo na linha `BATTERY PIN`. No T-Beam 1W dependem dele também a proteção contra descarga profunda e o limite de potência: altere aí o fator só depois de uma medição.
- `--maxv` é a tensão a 100 %. No T-Beam 1W com duas células são 8,1 V. Se aparecer permanentemente "USB" em vez da bateria, defina `--maxv 8.1` ([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152)).
- O T-Beam e o T-Beam Supreme (não o 1W) mostram se a bateria está a carregar, cheia ou a descarregar. O T-Beam v1.1 mede também a corrente ([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250)).
- Sem uma bateria detetada, o nó não envia nível de carga ([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115)).
- **T-Beam 1W:** De fábrica, o nó entra em suspensão profunda quando a bateria está abaixo de 6,9 V durante 60 segundos. Condição: desde o arranque têm de ter sido medidos pelo menos uma vez 7,2 V ou mais. Verifica a cada 10 minutos e volta a arrancar a partir de 7,2 V. `--lowbattsleep off` desliga a função.

## Suspensão profunda

`--deepsleep` desliga o rádio, o ecrã e o Bluetooth. Em algumas placas, isto também se consegue premindo longamente o botão, ver [Botão do dispositivo](../USER_MANUAL.md#botão-do-dispositivo). O nó não desperta sozinho: prima o botão ou o reset. O T-Beam entra em suspensão profunda depois de se premir o botão durante 3 segundos ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Funcionamento a energia solar

Para um nó solar, a primeira escolha é um RAK4631 sem ecrã, GPS nem módulo Ethernet: adormece entre pacotes sem qualquer configuração (tal como o T114, T-Echo e Faketec).

- Entre as placas ESP32, escolha uma que consiga [adormecer entre pacotes](#poupança-de-energia).
- O T-Beam 1W não é adequado: só para receber consumia cerca de 250 mA a 7,2 V (situação em 12/2026).
- Dimensione a bateria e o painel para vários dias escuros, não para um dia de sol. O consumo de nós completos com este firmware não foi medido na totalidade.
- As células de lítio não podem ser carregadas abaixo de 0 °C; use um controlador de carga que bloqueie o carregamento com gelo, ou uma célula cuja folha de dados permita expressamente o carregamento abaixo de 0 °C.
- A ter em conta antes da instalação: uma placa nRF52 só pode ser atualizada no local, por USB ou Bluetooth, ver também [Gestão remota via rádio](05-network-and-gateway.md#gestão-remota-via-rádio).

## Alimentação

Uma bateria no conector de bateria e um cabo USB ao mesmo tempo não são problema, é assim que a bateria carrega. De resto, ligue sempre só uma fonte de alimentação.

- **Pino 5V** (por exemplo no LoRa32 V2.1 ou no Heltec V3): podem aplicar-se aqui 5 V, mas nunca com o cabo USB ligado. No LoRa32 V2.1 (T3 V1.6), desligue também primeiro a bateria, caso contrário os 5 V podem chegar à célula sem regulação. O pino 3V3 é uma saída para sensores.
- **Reinícios só no funcionamento a bateria** apontam para a alimentação: experimente outra bateria, verifique o conector e o cabo e, como teste, baixe a potência de emissão, por exemplo com `--txpower 10`. Em placas ESP32, `--info` indica o motivo do último reinício (`RESET_REASON`); `BROWNOUT` significa subtensão. No funcionamento a bateria, isto pode fazer-se através da [Consola de rede](05-network-and-gateway.md#consola-de-rede).
- As definições mantêm-se sem energia. Se a alimentação faltou por completo, o nó arranca sozinho quando ela volta.

## Heltec T114

| Clique | Página |
| --- | --- |
| 1.º | mensagens diretas não lidas, se houver |
| seguintes | mensagens, estado, GPS com vista do céu, últimas posições ouvidas, meteorologia |

- Ficam guardadas as últimas 6 mensagens diretas. `DM2` na linha de estado significa: duas não lidas ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- A lista das últimas 8 posições mostra a distância e os valores medidos, quando enviados ([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322)).
- `--theme dark` muda para escuro ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Com `--display off`, o ecrã desliga-se imediatamente. Um botão ou uma mensagem ativa-o durante 30 segundos, os últimos 15 com brilho reduzido ([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352)).
- Desde o [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392), o ecrã desligado adormece realmente.
- Instalar posteriormente um besouro piezoelétrico: [t114-beeper.md](../../../t114-beeper.md).

## T-Deck e T-Deck Plus

| Teclas | Função |
| --- | --- |
| SYM+K | bloqueio do teclado |
| SYM+B | brilho |
| SYM+M | ligar ou desligar o som |
| SYM+L | ligar ou desligar a luz permanente |
| SYM+I, SYM+O | ampliar, reduzir o mapa |

As teclas funcionam em todos os separadores, exceto ao escrever uma mensagem e no separador Setup. O T-Deck Pro usa ALT+K para o bloqueio do teclado e ALT+L para a luz.

- **Ecrã:** apaga-se sozinho ao fim de 30 segundos, a não ser que a luz permanente esteja ligada. O ícone do olho no topo do ecrã liga ou desliga a luz permanente, o ícone do teclado ao lado, a luz do teclado.
- **Mensagens:** cada separador de chat guarda até 50, até ao reinício seguinte.
- **Responder:** A seta ↵ junto a uma mensagem define o remetente como destino ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Isto aplica-se também a mensagens diretas; um toque no remetente, na linha de cabeçalho da mensagem, faz o mesmo.
- **Cartão SD:** insira-o antes de ligar; só é detetado no arranque, e as mensagens de arranque mostram `SDCard: OK` ou `ERROR`. O botão "to SD" no separador Setup guarda no cartão a lista de posições, não as mensagens.
- **Sons próprios:** coloque ficheiros MP3 no cartão SD e introduza o caminho em "Starttone" (som de arranque) e "Msg.Tone" (som de mensagem) no separador Setup (o nó acrescenta uma `/` no início e `.mp3`). Se faltar o ficheiro ou o cartão, soa um sinal Morse.
- **Guardar definições:** os interruptores têm efeito imediato, os campos de texto preenchidos só com "Save Setting" (guardar). Depois de alterar o indicativo, o país ou a rede, reinicie manualmente (`--reboot`).
- **Aspeto:** `--theme auto|dark|light`, `--chatfont s|m|l` e o brilho estão também no separador Setup ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)). `--bl auto on` muda conforme a posição do sol.
- **Símbolos de WiFi e Bluetooth:** branco = com ligação, amarelo = ativo sem ligação, cinzento = desligado ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)).
- **Entrega:** O balão da mensagem mostra ✓ para ouvida, ✓✓ para confirmada ([interface web](../USER_MANUAL.md#estado-de-entrega-na-interface-web): ☑), ✗ para não confirmada e um envelope quando um nó de armazenamento guarda a mensagem ([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208)).

### Mapas offline do cartão SD

Os mapas são compostos por mosaicos no esquema do OpenStreetMap (PNG, 256 × 256 píxeis, zoom 0 a 20; são usadas as pastas de zoom existentes). Cada pasta dentro de `/maps/` é um mapa selecionável, cinco no máximo ([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087)):

```
/maps/Europe/8/133/86.png
```

Há mosaicos prontos em `atlas.zip` do projeto [meshtastic/device-ui](https://github.com/meshtastic/device-ui) (mapa-múndi, zoom 4 a 6): descomprima o ficheiro e copie a pasta `maps` para o nível superior do cartão, de modo a obter `/maps/atlas/`. O mapa abre em torno da própria posição ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)).

## Placas e-paper

- `--rotate 0|90|180|270` roda o ecrã no E290, E213 e Wireless Paper ([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034)). Depois da versão 4.41a.12.24 juntaram-se o T-Beam (SX1278, SX1262, SX1268), T-Beam Supreme e T3 S3 ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)).
- O **E290** percorre até 9 mensagens ([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240)) e mostra a página de meteorologia com o botão BOOT ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- A tabela [Hardware suportado](../USER_MANUAL.md#hardware-suportado) indica o build certo para o E290. Imagens fantasma no ecrã indicam o build errado.

## Placas OLED

Depois de emitir, o ecrã mostra o destinatário, o texto e o estado da própria mensagem: `sent`, `held`, `heard`, `ACK` ou `failed`. O RAK4631 não tem esta indicação ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

- `--contrast 1` a `255` ajusta o contraste.
- Os caracteres que faltam no tipo de letra de um ecrã são substituídos; as letras polacas, por exemplo, aparecem sem o sinal diacrítico, consoante o ecrã. Isto aplica-se também a outros tipos de ecrã.

## Besouro e alarme

De fábrica, o besouro está desligado. Em placas ESP32, defina primeiro `--beep pin <GPIO>`, depois `--beep on`; no T114 basta `--beep on`. O T-Deck e o T-Deck Plus têm sons próprios (`--mute on` silencia-os). O RAK4631, T-Echo e Faketec não têm besouro ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386), [#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).

| Comando | Efeito |
| --- | --- |
| `--beep dm on/off` | som para mensagens diretas |
| `--beep group on/off` | som para mensagens de grupo |
| `--beep melody dm 0..3` | melodia, do mesmo modo para `group` e `alarm` |
| `--beep test 0..3` | ouvir uma melodia |
| `--beep alarm on` | repetir o alarme, para uma mensagem direta ou o grupo de emergência |
| `--beep emgrp <group>` | grupo de emergência |
| `--beep time 10..3600` | duração do alarme em segundos |

## LED

- `--board led on` pisca a cada 2 segundos, `steady` acende de forma permanente, `off` desliga ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- T-Beam e T-Beam Supreme (não o 1W): `--charge led off` desliga permanentemente o LED de carga, `on` acompanha o carregamento ([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196)).

## Notas sobre placas individuais

Segundo o respetivo PR, estas funções não foram testadas em hardware. Comunique a sua experiência como [issue](https://github.com/icssw-org/MeshCom-Firmware/issues):

- Heltec V4: conector GPS ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3: comutação dos amplificadores ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro: teclado, toque e vista do céu ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite: correção da Ethernet ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB: funciona; numa placa de teste, os pacotes mais longos chegaram danificados ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [Sensores, telemetria e meteorologia](07-sensors-telemetry-weather.md) · [Manual do Utilizador](../USER_MANUAL.md)
