# Firmware MeshCom – Manual do Utilizador

<!-- translation-note -->

[English](../../USER_MANUAL.md) · [Deutsch](../../BENUTZERHANDBUCH.md) · [Italiano](../it/USER_MANUAL.md) · [Français](../fr/USER_MANUAL.md) · [Polski](../pl/USER_MANUAL.md) · [Español](../es/USER_MANUAL.md) · **Português** · [Ελληνικά](../el/USER_MANUAL.md) · [日本語](../ja/USER_MANUAL.md)

> Esta tradução foi feita com IA a partir do original em inglês e ainda não foi revista por um falante nativo. Em caso de dúvida, vale a [versão inglesa](../../USER_MANUAL.md).

<!-- /translation-note -->

Situação em: 31 de dezembro de 2026 · Firmware 4.41a · [Deutsche Fassung](../../BENUTZERHANDBUCH.md)

O MeshCom transporta mensagens de texto curtas, posições e valores medidos através de módulos de rádio LoRa na banda de amador dos 70 cm, sem rede móvel e, se assim se quiser, sem Internet. Este manual aplica-se ao firmware 4.41a (ramo de desenvolvimento `dev`, situação em 28 de dezembro de 2026). Destina-se a radioamadores que instalam e operam um nó.

Capítulos aprofundados sobre cada tema: [handbook/README.md](handbook/README.md).

## 1. Visão geral

Cada nó identifica-se com um indicativo de radioamador, recebe mensagens e retransmite as dos outros. Forma-se assim uma rede que se constrói a si própria.

- **Nó:** um módulo LoRa com o firmware MeshCom. Opera-se a partir da app, da interface web, da consola USB ou no próprio dispositivo.
- **Gateway:** um nó ligado ao servidor MeshCom através da HAMNET ou da Internet. Une ilhas de rádio que não se ouvem entre si.
- **Servidor:** distribui as mensagens entre os gateways.

### Requisitos

- Uma licença de radioamador e um indicativo próprio. Aplicam-se as regras do serviço de amador: sem fins comerciais, experimental.
- Um módulo suportado na versão de 433 MHz, com uma antena adequada
- Um cabo de dados USB e um computador com Chrome, Edge ou Opera
- Opcionalmente, um smartphone com a app MeshCom
- A categoria da licença, a operação não assistida e a potência permitida dependem das regras de cada país. Informe-se junto da autoridade nacional ou da sua associação de radioamadores.

> ⚠️ Ligue primeiro a antena e só depois a alimentação. Emitir sem antena pode destruir o amplificador de potência.

### O que o MeshCom não faz

- O MeshCom, o MeshCore e o Meshtastic não se entendem entre si. Uma placa só corre um destes firmwares de cada vez.
- Não transfere ficheiros nem voz.
- O firmware não tem ponte para HF nem para uma BBS (bulletin board system). Os programas próprios podem ligar-se por [KISS](#outros-serviços-de-rede).

### Hardware suportado

| Família | Módulos | Ficheiro de firmware |
| --- | --- | --- |
| Heltec | WiFi LoRa 32 V2, V3, V4; Wireless Stick V3; Wireless Tracker | `.bin` |
| Heltec nRF52 | T114 | `.uf2`, `.zip` |
| Heltec e-paper | Vision Master E290, E213; Wireless Paper | `.bin` |
| LilyGo T-Beam | T-Beam (SX1278, SX1262, SX1268), Supreme, 1W | `.bin` |
| LilyGo T-Deck | T-Deck, T-Deck Plus, T-Deck Pro | `.bin` |
| LilyGo, outros | LoRa32 V2.1, T3 S3 V1.3, T-Connect Pro, T-ETH-Elite | `.bin` |
| LilyGo nRF52 | T-Echo | `.uf2`, `.zip` |
| RAK WisBlock | RAK4631 | `.uf2`, `.zip` |
| Construção própria | ESP32 ou ESP32-S3 com Ebyte E22, Ebyte EoRa-S3-400TB, ESP32 LoRa-APRS, Faketec V4 | `.bin`; Faketec `.uf2`, `.zip` |

No **E290** decide a marcação no cabo plano: `15-22243` precisa de `vision-master-e290.bin`, `FPC-7519revb` precisa de `vision-master-e290-otp.bin`. Os ficheiros `E22_1262-DevKitC.bin` e `E22_1262_S3-DevKitC-1-N16R8.bin` são para 868 MHz.

### Que ficheiro serve para a minha placa?

Guie-se pelo que está impresso na placa ou no chip de rádio; o nome do ficheiro indica a placa. No T-Beam decide o chip de rádio (SX1276/SX1278, SX1262 ou SX1268). "T-Beam V1.2" e "AXP2101" não dizem de qual se trata: leia a etiqueta na blindagem metálica do módulo de rádio.

| Placa | Ficheiro |
| --- | --- |
| Heltec WiFi LoRa 32 V2 / V3 / V4 | `heltec_wifi_lora_32_V2.bin` / `..._V3.bin` / `..._V4.bin` |
| Heltec Wireless Stick V3 / Wireless Tracker / Wireless Paper | `heltec_wireless_stick.bin` / `heltec_wireless_tracker.bin` / `wireless-paper.bin` |
| Heltec Vision Master E213 / E290 | `vision-master-e213.bin` / E290: ver acima |
| Heltec T114 | `heltec_t114` (`.uf2`, `.zip`) |
| T-Beam com SX1276 ou SX1278 | `ttgo_tbeam.bin` |
| T-Beam com SX1262 / SX1268 | `ttgo_tbeam_SX1262.bin` / `ttgo_tbeam_SX1268.bin` |
| T-Beam Supreme / T-Beam 1W | `ttgo_tbeam_supreme.bin` / `T-Beam-1W.bin` |
| LoRa32 V2.1, também T3 V1.6.1 ("T-LoRa" no web flasher) | `ttgo-lora32-v21.bin` |
| T3 S3 V1.3 (SX1262) | `T3_S3_V13.bin` |
| T-Deck / T-Deck Plus / T-Deck Pro | `t_deck.bin` / `t_deck_plus.bin` / `t_deck_pro.bin` |
| T-Connect Pro / T-ETH-Elite | `t_connect_pro.bin` / `T-ETH-ELITE_1262.bin` |
| T-Echo / RAK4631 / Faketec V4 | `t_echo` / `wiscore_rak4631` / `faketec_v4` (`.uf2`, `.zip`) |
| ESP32 DevKitC com E22: 433 / 868 MHz | `E22-DevKitC.bin` / `E22_1262-DevKitC.bin` |
| ESP32 DevKitC com E22 (433 MHz) e interface XML série, sem consola de rede | `E22_XML-DevKitC.bin` |
| ESP32-S3 DevKitC com E22: SX1268 (433 MHz) / SX1262 (868 MHz) | `E22_1268_S3-DevKitC-1-N16R8.bin` / `E22_1262_S3-DevKitC-1-N16R8.bin` |
| Ebyte EoRa-S3-400TB | `EoRa-S3-400TB.bin` |
| ESP32 LoRa-APRS com E22 / RA-01 | `esp32-loraprs-e22.bin` / `esp32-loraprs-ra01.bin` |

Num nó em funcionamento, `--id` indica a placa e o build. Uma placa que falte aqui não tem ficheiro próprio e não funciona com o de outra; pode pedir suporte para ela numa [issue no GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues).

## 2. Instalação

A forma mais fácil é o web flasher no navegador. A linha de comandos e as atualizações OTA são alternativas.

> ⚠️ 365 dias após a data de compilação, o nó deixa de emitir e de receber. Uma atualização reinicia o prazo.

### ESP32: web flasher

1. Ligue a antena e depois ligue o módulo ao computador com um cabo de dados USB.
2. Abra [esptool.oevsv.at](https://esptool.oevsv.at/) no Chrome, Edge ou Opera.
3. Selecione a placa exata e confirme a porta série.
4. Grave o firmware e aguarde o reinício.

### RAK4631, T114, T-Echo, Faketec: ficheiro UF2

1. Descarregue o ficheiro `.uf2` da placa a partir das [versões no GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases).
2. Inicie o bootloader: se o MeshCom já estiver a correr, basta o comando `--dfu` nas quatro placas. Caso contrário, prima duas vezes seguidas o botão do módulo RAK4631.
3. Copie o ficheiro para a unidade USB que aparece. O módulo reinicia em seguida.

As [instruções do RAK WisBlock](https://icssw.org/en/rak-wisblock-anleitung/) descrevem como atualizar o bootloader e apagar a memória flash no RAK.

### ESP32: linha de comandos

É necessário o `esptool` (`pip install esptool`). Para uma atualização basta gravar o ficheiro de firmware da placa, obtido nas versões do GitHub, no endereço `0xC0000`, por exemplo `heltec_wifi_lora_32_V3.bin`. Para isso, o nó tem de ter sido instalado uma vez com o web flasher e já ter a organização de memória atual com Safeboot. As definições mantêm-se.

```
esptool.py -p <PORT> write_flash 0xC0000 heltec_wifi_lora_32_V3.bin
```

Uma instalação completa grava os cinco ficheiros:

| Ficheiro | ESP32 | ESP32-S3 |
| --- | --- | --- |
| Bootloader | `0x1000`: `bootloader.bin` | `0x0000`: `bootloader-s3.bin` |
| Tabela de partições | `0x8000`: `partitions.bin` | `0x8000`: `partitions.bin` |
| `otadata.bin` | `0xE000` | `0xE000` |
| Safeboot | `0x10000`: `safeboot.bin` | `0x10000`: `safeboot-s3.bin` |
| Firmware da placa | `0xC0000` | `0xC0000` |

Exceções no ESP32-S3:

- T-Deck, T-Deck Plus, T-Deck Pro, T-Connect Pro, T-ETH-Elite: `bootloader-s3-16.bin` e `partitions-16MB.bin`
- T3 S3 V1.3, EoRa-S3-400TB: `bootloader-s3-4.bin`

### Atualização através da rede (ESP32)

1. Introduza `--ota-update` ou prima o botão OTA na interface web ou na app. O nó inicia o firmware de atualização (Safeboot).
2. Abra a página de atualização: `http://<CALLSIGN>.local` ou o endereço IP do nó. Se não houver WiFi configurado, com `--wifiap on`, ou se o WiFi não for alcançado em 25 segundos, o nó abre um ponto de acesso sem palavra-passe. Este tem o nome do indicativo, ou `MeshCom-OTA` se não houver indicativo definido; a página fica então em `http://192.168.4.1`. Não são pedidos nome de utilizador nem palavra-passe.
3. Carregue o ficheiro de firmware da placa.

Se não for carregado nenhum ficheiro, o nó volta ao firmware anterior ao fim de cerca de 3 minutos; nesse caso, introduza de novo `--ota-update`. Se o carregamento for interrompido a meio, o nó permanece no firmware de atualização e pode tentar-se outra vez.

A página de atualização só funciona por WiFi. Durante este tempo, o T-ETH-Elite e o T-Connect Pro não estão acessíveis por Ethernet.

### Atualização a partir do canal de versões (ESP32)

Com acesso à Internet, o próprio nó pode consultar as versões oficiais. Avisa quando há versões novas, mas não as instala por iniciativa própria.

| Comando | Efeito |
| --- | --- |
| `--update check` | procurar uma versão nova |
| `--update install` | descarregar a versão nova |
| `--update status` | mostrar o progresso e o resultado |
| `--update apply` | aplicar a versão descarregada |

Se o nó comunicar `safeboot_too_old` ou `bootloader_dio`, tem de ser gravado uma vez com o web flasher.

Se comunicar `No connection to GitHub [tls -9984]`, atualize uma vez manualmente, com o web flasher ou na página OTA.

### Reposição (ESP32)

> ⚠️ Ambos os comandos apagam dados de forma definitiva. Depois é preciso introduzir de novo o indicativo, o WiFi e a posição.

```
esptool.py --port <PORT> erase_region 0x009000 0x005000
esptool.py --port <PORT> erase_flash
```

A primeira linha apaga só as definições, a segunda toda a memória, incluindo o firmware.

### Perguntas frequentes sobre a atualização

- **Tenho de apagar?** Não. Ao atualizar, não escolha "Erase" (apagar) no web flasher; só assim se mantêm as definições. Apagar só é necessário se antes corria outro firmware, se a organização da memória for muito antiga ou se as definições estiverem inutilizáveis.
- **Posso voltar atrás?** Sim, instale da mesma forma o ficheiro mais antigo a partir das [versões no GitHub](https://github.com/icssw-org/MeshCom-Firmware/releases). As definições podem perder-se, por isso guarde-as primeiro (interface web, Setup, "Config backup / restore", se a sua versão o oferecer; o ficheiro contém as palavras-passe em texto simples).
- **As placas nRF52** (RAK4631, T114, T-Echo, Faketec) não têm atualização por WiFi nem pela rede mesh: `.uf2` por USB ou, de perto, por Bluetooth com a app Nordic DFU.
- **O nó não arranca após a atualização:** grave-o de novo por USB, ver acima.

## 3. Primeira configuração

O indicativo e o país são obrigatórios. O indicativo definido de fábrica é `XX0XXX-00`.

### Ligação ao nó

- **Consola USB:** um programa de terminal como o PuTTY, a 115200 baud, na porta COM do módulo. Os comandos começam por `--` e terminam com a tecla Enter.
- **App:** Bluetooth, ver [Ligar a app](#ligar-a-app).
- **Interface web:** só depois de configurar a rede, ver o capítulo 5.

### Ligar a app

A ligação faz-se dentro da app, não nas definições de Bluetooth do telemóvel. As apps estão na [página da app do ICSSW](https://icssw.org/en/meshcom-app).

1. Ligue o Bluetooth e, em Android, a localização.
2. Apague um emparelhamento antigo com o nó nas definições do telemóvel.
3. Procure o nó na app e toque nele. O código de fábrica é `000000`.

Só pode estar ligada uma app de cada vez. Depois de `--ble off`, o Bluetooth continua ativo durante 5 minutos após cada reinício; ligue a app nesse intervalo e envie `--ble on`.

- **Palavra-passe do WiFi vazia na app:** o nó nunca a devolve. Se ele tiver um endereço IP (interface web ou `--wifiset`), o nome e a palavra-passe estão certos.
- **O Android diz "App not installed" (aplicação não instalada):** remova primeiro a app antiga e instale de novo. A app da loja e o ficheiro APK têm assinaturas diferentes (situação em 12/2026).

### Definições básicas

1. Defina o indicativo, com 9 caracteres no máximo, incluindo o SSID. O ICSSW recomenda `-12` para gateways e de `-1` para cima para clientes.

   ```
   --setcall OE0XXX-1
   ```
2. Defina o país. O código determina os parâmetros de rádio; `EU8` aplica-se à Áustria e à maioria dos países europeus. O antigo `EU` é guardado automaticamente como `EU8`.

   ```
   --setctry EU8
   ```
3. Introduza a posição se o nó não tiver GPS (graus decimais, altitude em metros).

   ```
   --setlat 48.20800
   --setlon 16.37200
   --setalt 171
   ```

   Com um recetor GPS, use antes `--gps on`.
4. Defina o fuso horário, aqui a Hora da Europa Central com hora de verão.

   ```
   --settz CET-1CEST,M3.5.0,M10.5.0/3
   ```
5. Defina um código Bluetooth próprio, de 100000 a 999999.

   ```
   --btcode 123456
   ```
6. Verifique com `--info`, `--pos` e `--lora`.

Depois de definir o indicativo ou o país, o nó reinicia ao fim de cerca de 15 segundos. Só então introduza os comandos seguintes. O T-Deck e o T-Deck Plus não reiniciam sozinhos; use aí `--reboot`.

### Parâmetros de rádio por país

É o hardware que determina a banda: um módulo de 868 MHz quase não emite em 433 MHz, e vice-versa. As redes de 433 e de 868 MHz não se ouvem via rádio; só comunicam entre si através de gateways. Se, após um reinício, o país voltar a `EU8`, o firmware é anterior à versão 4.40a.11.14.

Todos os nós de uma rede têm de usar os mesmos parâmetros. A taxa de codificação é 4/6 em todo o lado. Por isso, os nós `PL` e `EU8` ouvem-se entre si; os 434,855 MHz que a app mostra para `PL` servem apenas para o LoRa APRS no [modo track](#posição-e-modo-track).

| Código | Frequência (MHz) | Largura de banda (kHz) | SF |
| --- | --- | --- | --- |
| `EU8`, `EA`, `PL`, `US` | 433,175 | 250 | 11 |
| `ON` | 433,175 | 125 | 10 |
| `LA` | 433,925 | 125 | 10 |
| `UK`, `UK8` | 439,9125 | 125 | 10 |
| `435` | 435,750 | 250 | 11 |
| `VR2` | 435,775 | 250 | 11 |
| `436` | 436,250 | 250 | 11 |
| `442` | 442,000 | 250 | 11 |
| `868` | 869,525 | 250 | 11 |
| `915` | 906,875 | 250 | 11 |
| `MAN` | manual | manual | manual |

Com `MAN` aplicam-se os valores de `--txfreq`, `--txbw`, `--txsf` e `--txcr`. Cabe ao operador usar uma frequência e uma potência permitidas.

### Teste de funcionamento

1. Introduza `--sendpos`: o nó envia imediatamente a sua posição.
2. Introduza `--mheard`: a lista mostra as estações ouvidas nas últimas 12 horas.
3. Se houver um gateway ao alcance, o nó aparece no [mapa MeshCom](https://meshmap.oevsv.at/).

## 4. Utilização

As mensagens vão para todos, para um grupo ou diretamente para um indicativo. O destino decide quem as vê e se a receção é confirmada.

### Enviar mensagens

Na app e na interface web, o destino escreve-se no campo da mensagem direta (DM): vazio para todos, caso contrário um número de grupo ou um indicativo com SSID. Na consola USB, todas as mensagens começam por `::` e o destino vai entre chavetas.

| Destino | Introdução na consola |
| --- | --- |
| Todos | `::Hello all` |
| Grupo 232 | `::{232}Hello OE` |
| Mensagem direta | `::{OE0XXX-1}Hello` |

O campo de texto da interface web aceita 149 bytes, um pouco menos nas mensagens diretas e de grupo. Uma letra acentuada conta 2 bytes, um emoji geralmente 4.

- **O SSID conta:** uma mensagem direta vai para um único nó. Uma mensagem para `OE0XXX-10` não chega a `OE0XXX-13`.
- **Responder na app:** prima sem soltar sobre a mensagem. "Direct Message" responde diretamente ao remetente; "Reply To" num grupo responde a todo o grupo.
- **Emojis:** use o teclado de emojis do telemóvel. Muitos ecrãs de nós não os conseguem mostrar, por exemplo no T-Deck; a mensagem chega na mesma sem alterações.

### Estado de entrega na interface web

| Símbolo | Significado |
| --- | --- |
| sem símbolo | ainda não foi ouvida por nenhum outro nó |
| ✓ | ouvida por outro nó |
| ☑ | confirmada |
| ✗ | mensagem direta não confirmada após todas as repetições |
| ✉ | um nó de armazenamento guarda a mensagem direta para o destino |

Um grupo não confirma a receção. Nas mensagens para todos e para grupos, ☑ significa apenas que um gateway aceitou a mensagem, não que alguém a tenha lido. Nas mensagens diretas, ☑ vem do destinatário.

### Estado de entrega na app

A app usa símbolos diferentes dos da interface web: nela, o visto significa apenas "enviada" (situação em 12/2026).

| Símbolo na app | Significado |
| --- | --- |
| visto | enviada |
| nuvem | outra estação ouviu a mensagem e passou-a adiante |
| nuvem com visto | confirmada: pelo destinatário nas mensagens diretas, nas restantes por um gateway |
| nuvem riscada | só mensagens diretas: sem confirmação ao fim de seis minutos; ainda assim pode ter chegado |

Uma mensagem direta é emitida até quatro vezes, com cerca de 40 segundos de intervalo. Uma linha como `OE0XXX-1 :ack358` é o recibo da própria mensagem direta, não um texto da outra estação. Aparece nos gateways quando o recibo chega através do servidor.

### Grupos

Podem subscrever-se até seis grupos, separados por ponto e vírgula:

```
--setgrc 232;2321;20;9
```

Sem nenhuma entrada, o nó mostra todos os grupos. As mensagens para todos e as mensagens diretas são mostradas independentemente da lista de grupos; `--nomsgall on` oculta as mensagens para todos. `--setgrc` sem valor apaga a lista; `--info` mostra-a.

- Um grupo ("talkgroup" em algumas redes) é um número de 1 a 99999. Não é preciso registo em lado nenhum, basta introduzir o número.
- Não há caracteres universais, como `222*`.
- `--setgrc` elimina ou encurta valores inválidos sem mensagem de erro; verifique o resultado com `--info`.

| Grupo | Área |
| --- | --- |
| 9 | local, só via rádio, não passa pelo servidor |
| 91 a 99 | local: o servidor não os passa adiante (situação em 12/2026) |
| 10 | língua alemã, mundial |
| 20 | Alemanha, Áustria, Suíça |
| 232 | Áustria |
| 2321 a 2329 | OE1 a OE9 |
| 262 | Alemanha |
| 26200 a 26299 | grupos regionais na Alemanha |

**O grupo 9** fica no rádio: só as estações alcançadas diretamente ou através de outros nós recebem a mensagem, por predefinição com 4 saltos no máximo. Não é preciso um gateway. A nuvem com visto na app, ou o ☑ na interface web, significa aqui apenas que um gateway ouviu a mensagem via rádio.

**"(via BOT)"** no fim de uma mensagem, visto nos grupos italianos que começam por 222 ou 292: a mensagem foi escrita no Telegram e passada adiante por um programa. As respostas via rádio também aparecem lá (situação em 1 de janeiro de 2027).

A lista completa está na [página de grupos do ICSSW](https://icssw.org/en/grc-gruppen-call).

### Durante quanto tempo ficam guardadas as mensagens?

**Apenas por pouco tempo, e isso não pode ser aumentado: é a memória da placa que fixa o limite. Um nó foi pensado para ser usado com uma app, e é a app que guarda as mensagens.**

O nó mantém uma pequena lista em memória, na qual também as posições e as confirmações vão empurrando para fora as mensagens mais antigas. Um reinício limpa-a. A interface web lê a mesma lista, pelo que as mensagens mais antigas e os seus símbolos de entrega também desaparecem aí. Mantém até 200 mensagens enquanto a página estiver aberta no navegador. Um [nó de armazenamento](#nó-de-armazenamento) guarda mensagens diretas para outros, não é um arquivo.

### Que caminho fez a minha mensagem?

Não é possível saber. Uma mensagem segue vários caminhos ao mesmo tempo, e o percurso mostrado é apenas um deles, ver [Porque o percurso mostra apenas um caminho](handbook/04-radio-and-mesh.md#porque-o-percurso-mostra-apenas-um-caminho).

### Mensagens de e para o APRS

Quem trata disto é o servidor, não o firmware (situação em 12/2026, [ICSSW: Unified Messaging](https://icssw.org/en/unified-messaging/)):

- **Do MeshCom para o APRS:** uma mensagem direta para o indicativo APRS, com o texto a começar por `APRS:`, por exemplo `APRS:Hello`. Uma resposta também funciona sem `APRS:` se a estação APRS tiver escrito a uma estação no mesmo servidor nas últimas 24 horas.
- **Do APRS para o MeshCom:** uma mensagem para o indicativo completo com SSID; o nó tem de aparecer como online no dashboard do servidor. Isto não funciona com grupos.

### Botão do dispositivo

Por predefinição, o botão só está ativo no T-Beam (SX1278, SX1262, SX1268, Supreme) e no Heltec V3. Em todas as outras placas, incluindo o T-Beam 1W, introduza primeiro `--button on`.

| Ação | Maioria das placas | T114 e T-Echo |
| --- | --- | --- |
| 1 × curto | mensagem ou página de estado seguinte | página seguinte |
| 2 × curto | enviar a posição | ligar ou desligar o ecrã |
| 3 × curto | ligar ou desligar o modo track | ligar ou desligar o modo track |
| Longo | ligar/desligar o ecrã ou suspensão profunda, conforme a placa | T114: suspensão profunda; T-Echo: desligar |

Nos Heltec V3, V4, Wireless Tracker, Wireless Paper, E213 e no LoRa32 V2.1, premir longamente ativa a suspensão profunda. No E290 apenas redesenha o ecrã. No T-Beam liga ou desliga o ecrã; após 3 segundos segue-se a suspensão profunda.

### Posição e modo track

- `--postime 1800` envia a posição a cada 1800 segundos. São permitidos valores de 300 a 86400; `0` repõe a predefinição de 30 minutos. Isto só se aplica com o GPS desligado (`--gps off`); com o GPS ligado, o nó envia a cada 30 minutos. No RAK4631, T114, T-Echo e Faketec, introduza `--postime` só depois de `--gps off` ou `--track off`, ou reinicie o nó a seguir.
- `--posprec 1` arredonda a própria posição a um minuto de arco, `--posprec exact` envia-a com exatidão.
- `--track on` envia posições em função do movimento (SmartBeaconing) na frequência LoRa APRS. Além disso, segue uma posição para a rede MeshCom no máximo a cada 5 minutos. Sem posição GPS válida, com o código de país `868` e no LoRa32 V2.1, o nó só envia na rede MeshCom. A frequência LoRa APRS na banda dos 433 MHz é 433,775 MHz: um iGate LoRa APRS ouve estas emissões, um nó MeshCom não. Com o código de país `PL`, as placas ESP32 usam 434,855 MHz.

> ⚠️ No modo track, o nó recebe pior o MeshCom e podem perder-se mensagens. Mantenha-o desligado em nós fixos e gateways.

## 5. Rede, gateway e HAMNET

A ligação à rede só é necessária para a interface web, o gateway e os serviços de rede. Para a operação só via rádio não é precisa. As placas ESP32 usam WiFi, o T-ETH-Elite e o T-Connect Pro também Ethernet (ligue-a com `--netmode eth`), e o RAK4631 um módulo Ethernet (RAK13800).

### WiFi e interface web (ESP32)

```
--setssid MyWiFi
--setpwd MyPassword
--webserver on
--webpwd WebPassword
--reboot
```

Se o nó reiniciar sozinho pelo meio, introduza depois os comandos restantes. Na mesma rede, a página abre em `http://<IP address>`; `--wifiset` mostra o endereço.

Onde não houver WiFi, `--wifiap on` abre o ponto de acesso do próprio nó, com o nome do indicativo e a página em `http://192.168.4.1`. O ponto de acesso não tem palavra-passe e desliga o funcionamento como gateway.

**Sem endereço IP, apesar de o nome do WiFi estar certo?**

- Só 2,4 GHz; as placas não conseguem usar 5 GHz.
- Defina `--setssid` e `--setpwd` (numa rede aberta, `--setpwd none`) e depois reinicie. Sem indicativo, o nó não se liga à rede.
- O router tem de permitir WPA2; "WPA3 only" (só WPA3) ou PMF obrigatório impedem a entrada do nó.
- A partir da 4.41a, a página também abre por um nome DNS; as versões 4.40a.10.28 a 4.40a.12.02 podem responder "403" nesse caso.

A interface web contém, entre outras coisas, informações, mensagens, meteorologia, posição, estações ouvidas (MHeard), percursos, vizinhos, espectro, gestão remota e configuração.

### Configurar um gateway

Aquilo a que outros chamam "iGate" é no MeshCom um gateway. A retransmissão via rádio (repetidor, digi) continua ligada.

1. Configure o WiFi ou a Ethernet. O T-ETH-Elite e o T-Connect Pro usam WiFi por predefinição; `--netmode eth` muda para Ethernet, `--netmode wifi` volta ao WiFi. O nó reinicia de cada vez.
2. Escolha o servidor: `--gateway srv OE`. Se o gateway já estiver ligado, o nó reinicia a seguir.
3. Escolha a rede: `--setnet auto`. Se o endereço do próprio nó for 44.x.x.x, usa a HAMNET, caso contrário a Internet. `hamnet` ou `inet` fixa a rede de forma permanente. Em seguida o nó reinicia (exceto o T-Deck e o T-Deck Plus); aguarde por isso antes do comando seguinte.
4. Ligue o gateway: `--gateway on` e depois `--reboot`.
5. Verifique no [dashboard MeshCom](https://meshcom.oevsv.at) se o nó aparece.

| Código | Servidor | Internet | HAMNET |
| --- | --- | --- | --- |
| `OE` | Áustria e mundial (predefinição) | meshcom.oevsv.at | 44.143.8.143 |
| `DL` | Alemanha | meshcom.hamnet.network | através de `HC` |
| `HC` | Hamcloud | através de `DL` | 44.148.230.197 |
| `HB` | Suíça | meshcom.emcomm.ch | 44.142.42.59 |
| `IT` | Itália | meshcom.dig-italia.it | nenhum |
| `SP` | Polónia | sp.meshcom.pl | nenhum |
| `PA` | Países Baixos | 44.137.42.40 | 44.137.42.40 |
| `TT` | servidor de testes | 89.185.97.35 | 44.143.8.141 |

**PA com a v4.41a.12.24:** esta versão só conhece o endereço HAMNET de PA. Numa rede doméstica normal, defina também `--setnet hamnet`, caso contrário o nó mostra o endereço de servidor 0.0.0.0. Introduza `--setnet auto` antes de mudar para outro servidor.

**O nó volta para `OE`?** Se tocar no visto verde na app sem antes escolher outra entrada, a app envia `OE`, seja o que for que a lista mostre (app 4.31, situação em 1 de janeiro de 2027).

- Se o seu servidor já estiver a ser mostrado, voltar a tocar nele não tem efeito. Escolha primeiro outra entrada, depois o seu servidor, e toque então no visto verde. A página Info da interface web mostra o resultado.
- Sem a app: `--gateway srv SP` com o código do seu servidor, ou "Country server" na página Setup.
- O firmware mais antigo não conhece todos os servidores: `IT` precisa da v4.35s, `HC`, `HB` e `SP` precisam da v4.41a.

**O servidor está em baixo?** `--info` mostra na linha `Server:` se ele respondeu nos últimos 65 segundos. Se não, verifique primeiro a própria ligação à Internet ou à HAMNET e depois o dashboard do servidor. A operação via rádio continua; o nó volta a tentar sozinho e não muda para outro servidor, ver [Quando é que um gateway conta como ligado?](handbook/05-network-and-gateway.md#quando-é-que-um-gateway-conta-como-ligado).

O nó comunica com o servidor pela porta UDP 1990. Com `--gateway nopos`, o gateway não encaminha posições; `--gateway pos` anula isso.

### Endereço IP fixo

```
--setownip 192.168.1.50
--setownms 255.255.255.0
--setowngw 192.168.1.1
--setowndns 192.168.1.1
```

São valores de exemplo para uma rede doméstica. Na HAMNET, use os endereços atribuídos pelo coordenador responsável.

### Outros serviços de rede

| Serviço | Porta | Ligar | Finalidade |
| --- | --- | --- | --- |
| Consola de rede | TCP 2323 | `--netconsole on` | consola através da rede (ESP32) |
| KISS | TCP 8001 | `--kiss on` | ligação de programas APRS (ESP32) |
| AppLink | TCP 8002 | primeiro `--passwd <password>`, depois `--applink on` | app através da LAN em vez de Bluetooth |
| UDP externo | UDP 1799 | `--extudpip <IP>`, depois `--extudp on` | mensagens e valores medidos em JSON |

Nem todas as placas têm todos os serviços. No RAK4631, o AppLink e o UDP externo excluem-se mutuamente. O UDP externo só aceita o endereço de um único computador, não `255.255.255.255`, ver [UDP externo](handbook/05-network-and-gateway.md#udp-externo). Sem `--passwd`, a consola de rede está aberta a qualquer pessoa e o AppLink não pode ser ligado.

Com `--passwd` definido, um simples programa de telnet não consegue entrar na consola de rede; use `python3 tools/hmac_connect.py <IP address> --ask` do repositório do firmware.

### Palavras-passe e gestão remota

Há três credenciais distintas:

| Para | Comando | Comprimento | Esquecida? |
| --- | --- | --- | --- |
| Bluetooth | `--btcode` | 6 algarismos | definir um novo por USB; `000000` desliga a proteção |
| Interface web | `--webpwd` | até 19 caracteres | definir uma nova por USB ou pela app; `none` remove-a |
| Consola de rede, AppLink, gestão remota, KISS (com `--kiss auth on`) | `--passwd` | até 14 caracteres | definir uma nova por USB ou pela app; `none` remove-a, e então a consola de rede e o KISS deixam de a pedir |

A página de atualização (OTA) não pede palavra-passe.

Com `--passwd` definido, `--remotemgmt on` permite a gestão remota via rádio. Os comandos introduzem-se na página "Remote" do próprio nó, juntamente com a palavra-passe do nó de destino. São assinados, não cifrados, e só é permitida uma seleção fixa, por exemplo reiniciar, potência de emissão e ligar ou desligar o gateway. `--rmstrictsecurity on` (opcional, desligado por predefinição) bloqueia remetentes após tentativas falhadas.

> ⚠️ Use estes serviços apenas na própria rede ou na HAMNET e nunca os exponha à Internet. As ligações não são cifradas.

## 6. Sensores e funções adicionais

Os sensores ligam-se um a um; os seus valores são enviados com a posição ou como telemetria. `--help` mostra que sensores uma placa suporta.

### Sensores

| Sensor | Mede | Comando |
| --- | --- | --- |
| BME280 | temperatura, humidade, pressão | `--bme on` |
| BMP280 | temperatura, pressão | `--bmp on` |
| BMP390 | temperatura, pressão | `--390 on` |
| BME680 | temperatura, humidade, pressão, gás | `--680 on` |
| CCS811 | equivalente de CO₂ | `--811 on` |
| AHT20, SHT21 | temperatura, humidade | `--aht20 on`, `--sht21 on` |
| DS18B20, DHT11, DHT22 | temperatura, o DHT também humidade | `--onewire on`, para o DHT também `--dht 11` ou `--dht 22` |
| INA226 | tensão, corrente | `--ina226 on` |
| LTR390 (só ESP32, exceto placas e-paper e T-Deck Pro) | índice UV | `--uv on` |
| Anemómetro (só ESP32, exceto placas e-paper e T-Deck Pro) | velocidade do vento | `--wind on` |

`--showI2C` lista os dispositivos I²C ligados, `--weather` mostra os valores atuais. Corrija os desvios com `--tempoff in 1.5` (interior) ou `--tempoff out 1.5` (exterior).

**Ligação elétrica (I²C).** Alimente o sensor a 3,3 V e ligue-o a SDA e SCL da placa.

Os pinos SDA e SCL de cada placa e os sensores que faltam no respetivo firmware: [tabela de pinos](handbook/07-sensors-telemetry-weather.md#ligar-um-sensor).

**Sensor não encontrado:**

1. `--showI2C` mostra se algo responde no endereço. Se não, verifique a alimentação, SDA e SCL.
2. Ligue o sensor com o respetivo comando.
3. `--wx` mostra `found` ou `error` a seguir ao sensor; no INA226 apenas `on` ou `off`, em que `off` logo após ligar significa não encontrado.

Endereços: BME280 em 0x76 (T-Echo: 0x77), BMP280 em 0x77, BME680 em 0x76 ou 0x77, BMP390 em 0x77, AHT20 em 0x38, INA226 em 0x40 (outros endereços: [INA226](handbook/07-sensors-telemetry-weather.md#ina226)). Se um BME280 ou BMP280 estiver no outro endereço, use o outro comando: `--bme on` procura em 0x76, `--bmp on` em 0x77; o nó reconhece sozinho o tipo de sensor. Um BME680 não pode ser usado em conjunto com um BME280 ou BMP280.

### Estação meteorológica no APRS-IS (ESP32)

Com WiFi e Internet, o nó envia os seus valores meteorológicos diretamente para o APRS-IS. A estação meteorológica precisa de um indicativo próprio com SSID, diferente do indicativo do nó.

```
--aprswxcall OE0XXX-13
--aprsis pass 12345
--aprswxint 10
--aprswx on
```

### Nó de armazenamento

Um nó de armazenamento guarda mensagens diretas para estações que de momento não estão acessíveis. `--store own`, `list` ou `heard` determina para quem; `--storetime` define de 1 a 168 horas, `--mbox` mostra o conteúdo. `list` usa os indicativos de `--storecall`. A caixa de correio só existe em placas ESP32-S3 e no RAK4631, T114, T-Echo e Faketec, não em placas com o ESP32 clássico, como o T-Beam (SX1278, SX1262, SX1268), o LoRa32 V2.1 e o Heltec V2.

### Bateria e poupança de energia

- `--lowpower on` baixa o relógio do processador para 80 MHz (ESP32, exceto T-Deck e T-Deck Plus), em placas mais antigas após um reinício. O Heltec V3, Wireless Stick V3, Wireless Paper, E22 com ESP32-S3, LoRa32 V2.1 e T-Beam (SX1278, SX1262, SX1268) também adormecem entre pacotes enquanto o WiFi e o GPS estiverem desligados; o LoRa32 e o T-Beam só se o Bluetooth também estiver desligado.
- `--ble off` e `--wifi off` desligam partes de rádio. O Bluetooth continua ativo durante 5 minutos após cada reinício e mantém-se assim como via de acesso. Se não restar nenhuma outra via de acesso, o nó recusa; `--ble off confirm` ou `--wifi off confirm` desliga mesmo assim.
- `--display off` desliga o ecrã, `--display on` volta a ligá-lo. Premir um botão ou receber uma mensagem ativa-o por pouco tempo; com `--msgwake off`, as mensagens não o fazem. No Heltec Wireless Tracker, isto requer a v4.40a ou mais recente. Ícones e teclas do T-Deck: [T-Deck e T-Deck Plus](handbook/08-devices-and-power-saving.md#t-deck-e-t-deck-plus).
- `--maxv 4.12` define a tensão que conta como 100 %.

No **T-Beam 1W**, o firmware limita a potência de emissão configurada consoante a alimentação: 19 dBm com uma bateria a 7,2 V ou mais, 18 dBm abaixo disso, 16 dBm sem bateria. O amplificador vem a seguir, pelo que a potência de saída é correspondentemente maior (medidos cerca de 32 dBm com a configuração 19).

### Besouro

Um besouro ligado à placa assinala as mensagens e, nas mensagens diretas, também o indicativo em código Morse. Nas placas ESP32, defina primeiro o pino: `--beep pin <GPIO>`, depois `--beep on`. O T-Deck e o T-Deck Plus têm sons próprios; `--mute on` silencia-os.

## 7. Referência de comandos

Esta seleção cobre a utilização normal. `--help` na consola mostra a lista completa para a placa em causa.

### Mostrar

| Comando | Mostra |
| --- | --- |
| `--info` | nó, firmware, dados básicos |
| `--pos` | posição e hora |
| `--lora` | parâmetros de rádio |
| `--mheard` | estações ouvidas, 12 horas |
| `--path` | percursos por remetente |
| `--neighbours` | matriz de vizinhos |
| `--weather` | temperatura, humidade, pressão |
| `--nodeset`, `--wifiset`, `--seset`, `--aprsset` | definições de nó, rede, sensores, APRS |

### Nó

| Comando | Efeito |
| --- | --- |
| `--setcall <callsign>` | indicativo com SSID, reinicia |
| `--setname <name>` | nome do operador |
| `--setctry <code>` | país e parâmetros de rádio, reinicia |
| `--setgrc <n;n;…>` | até seis grupos |
| `--settz <rule>` | fuso horário com hora de verão |
| `--utcoff <hours>` | desvio fixo em relação a UTC, apaga `--settz` |
| `--btcode <code>` | código Bluetooth, `000000` desliga a proteção |
| `--reboot` | reiniciar |
| `--deepsleep` | suspensão profunda |
| `--cleanflash` | apaga todas as definições, reinicia |

### Rádio e mesh

| Comando | Efeito |
| --- | --- |
| `--txpower <dBm>` | potência de emissão, a gama depende da placa |
| `--mesh on/off` | retransmitir mensagens de outros |
| `--maxhop 1-6` | alcance dos próprios textos em saltos, predefinição 4 |
| `--blockcall <list>` | bloquear indicativos, substitui a lista inteira; `none` limpa-a |
| `--sendpos` | enviar a posição imediatamente |
| `--sendhey` | enviar a baliza HEY imediatamente |
| `--spectrum` | analisar o espectro (maioria das placas ESP32 com SX126x; exceto Heltec V4, EoRa-S3-400TB, E22 com ESP32-S3, T-Deck Pro, T5 E-Paper) |

### APRS e posição

| Comando | Efeito |
| --- | --- |
| `--setlat`, `--setlon`, `--setalt` | posição e altitude fixas |
| `--gps on/off` | recetor GPS |
| `--track on/off` | SmartBeaconing |
| `--postime <s>` | intervalo de posição |
| `--symid <character>`, `--symcd <character>` | tabela de símbolos APRS e símbolo |
| `--aprscomment <text>` | comentário, 25 bytes vão para o ar |

### Rede

| Comando | Efeito |
| --- | --- |
| `--setssid`, `--setpwd` | credenciais do WiFi, `none` apaga |
| `--wifiap on/off` | ponto de acesso próprio |
| `--webserver on/off` | interface web |
| `--webpwd <password>` | palavra-passe da interface web |
| `--gateway on/off` | funcionamento como gateway |
| `--gateway srv <code>` | servidor do gateway |
| `--setnet auto/inet/hamnet` | rede até ao servidor |
| `--passwd <password>` | palavra-passe do nó para serviços de rede e gestão remota |

Alguns valores do protocolo são fixos nas versões publicadas e não podem ser alterados, por exemplo `--shortpath`, `--pingtime` e `--nbrrelay`. O nó responde então com `[ERR];locked`.

## 8. Resolução de problemas

`--info`, `--lora` e `--mheard` esclarecem a maioria dos problemas. Os mais frequentes estão no início.

| Problema | Verificar |
| --- | --- |
| A atualização é recusada | carregar a bateria; com `safeboot_too_old` ou `bootloader_dio`, usar o web flasher. Mais [perguntas sobre a atualização](#perguntas-frequentes-sobre-a-atualização) |
| O nó não aparece no mapa | [verificar a posição e o gateway](#o-nó-não-aparece-no-mapa) |
| Nenhuma estação em `--mheard`, ninguém me ouve | [verificar a receção, a emissão e a antena](#não-ouço-ninguém-ninguém-me-ouve) |
| WiFi sem endereço IP | 2,4 GHz, nome e palavra-passe, WPA2, ver [WiFi](#wifi-e-interface-web-esp32) |
| Interface web inacessível | `--webserver on`, credenciais do WiFi, reinício, endereço IP com `--wifiset` |
| O gateway não está no dashboard | `--gateway on`, servidor e `--setnet`, porta UDP 1990 na firewall, linha `Server:` em `--info`, ver [gateway](#configurar-um-gateway) |
| O GPS não encontra a posição | `--pos` mostra por exemplo `SAT: 7 - fix - HDOP 1.4`; `nofix` significa que ainda não há posição utilizável. Só conta com mais de 5 satélites e HDOP abaixo de 6 (RAK4631 e Faketec: mais de 4, abaixo de 3; nestes e na página GPS do T-Deck Pro o HDOP aparece multiplicado por 100, ou seja, 140 significa 1,4). Aguardar vários minutos a céu aberto |
| A app não emparelha | ligar dentro da app, apagar o emparelhamento antigo, código Bluetooth, `--ble on`, só uma app, ver [Ligar a app](#ligar-a-app) |
| Ecrã escuro ou ilegível | `--display on`; em OLED `--contrast 1-255`; imagens fantasma no E290 significam geralmente o [ficheiro errado](handbook/08-devices-and-power-saving.md#placas-e-paper); os caracteres que faltam no tipo de letra (como letras polacas) são substituídos |
| O comando é recusado ou não tem efeito | começar com dois hífenes `--` sem espaço entre eles e terminar com Enter; repetir os comandos rejeitados durante a emissão; `--help` lista os comandos da placa |
| O indicativo é recusado | 9 caracteres no máximo, incluindo o SSID, escrito como `OE0XXX-1` |
| A mensagem não é enviada | na consola, começar por `::`; não enviar para o próprio indicativo |
| O grupo fica vazio | lista de grupos em `--setgrc`; o grupo 9 funciona só via rádio |
| Hora errada | definir `--settz`; a hora vem do GPS, da rede ou do rádio |
| `No connection to GitHub` com `tls -9984` | a versão v4.41a.12.24 e as anteriores não conhecem o novo certificado do GitHub, sobretudo em placas sem PSRAM, como o Heltec V3. Atualizar uma vez com o web flasher ou `--ota-update` para uma versão posterior à v4.41a.12.24; reiniciar não ajuda |

### O nó não aparece no mapa

- Sem uma posição guardada e sem posição GPS válida, o nó não envia posição. Verifique com `--pos`, envie com `--sendpos`.
- Um gateway ligado ao servidor tem de ouvir o nó. As posições percorrem 2 saltos no máximo.
- A primeira posição sai 100 a 130 segundos após o arranque e depois, por predefinição, a cada 30 minutos. Se nessa altura o nó não tiver nem posição guardada nem posição GPS válida, a tentativa seguinte só se faz após esse intervalo; assim que houver posição GPS, use `--sendpos`.
- Com `--gateway off`, o nó continua a emitir via rádio, mas só aparece se outro gateway o ouvir. "HF-only" no mapa MeshCom significa: não é um gateway (situação em 12/2026).
- Para uma posição menos precisa, ver `--posprec` em [Posição e modo track](#posição-e-modo-track).

### Não ouço ninguém, ninguém me ouve

1. **O nó recebe?** `--mheard` e a linha `RXSIL` em `--info`, ver [verificar a receção](handbook/04-radio-and-mesh.md#verificar-a-receção).
2. **Emite?** `--sendpos`, ou envie uma mensagem para o grupo 9. Um ✓ na interface web significa que outro nó a ouviu.
3. **Há alguém ao alcance?** Veja o [mapa MeshCom](https://meshmap.oevsv.at/). Depois melhore a antena: banda certa, vertical, no exterior e alta, cabo curto. Isto faz mais do que a potência de emissão.

### Comunicar um problema

Comunique os erros como [issue no GitHub](https://github.com/icssw-org/MeshCom-Firmware/issues), com:

- versão e data de compilação, placa e chip de rádio, resultado de `--info`
- o que está ligado (gateway, GPS, sensores) e como foi feita a gravação (apagando ou não a memória)
- em falhas de Bluetooth, o telemóvel e a versão da app
- os passos que levam à falha
- um registo em ficheiro de texto, gravado a 115200 baud com o web flasher ou um programa de terminal

Retire antes as palavras-passe, o código Bluetooth (linha `BTCODE`), os indicativos de terceiros e as posições.

## Fontes

- [Firmware MeshCom no GitHub](https://github.com/icssw-org/MeshCom-Firmware): README, documentos em `docs/` e código-fonte, commit `c009a43` de 30 de dezembro de 2026
- [ICSSW: instruções do MeshCom 4.0](https://icssw.org/en/meshcom-4-0-anleitungen/)
- [ICSSW: grupos](https://icssw.org/en/grc-gruppen-call)
- [ICSSW: gestão remota](https://icssw.org/en/remote-fernverwaltung/)
- [App MeshCom](https://icssw.org/en/meshcom-app)

As informações sobre os comandos provêm do código-fonte e não foram experimentadas num nó.
