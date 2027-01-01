# Rádio, mesh e vizinhança

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · Situação em: 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Mais pormenores sobre o [capítulo 4, Utilização](../USER_MANUAL.md#4-utilização) e sobre a lista de comandos [Rádio e mesh](../USER_MANUAL.md#rádio-e-mesh).

## Retransmissão

- `--mesh on` retransmite as mensagens de outros. Com `--mesh off`, as mensagens próprias, o gateway e a caixa de correio continuam a funcionar ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- `--maxhop 1-6` define por quantos retransmissores passa um texto próprio. A predefinição é 4. Mais saltos custam tempo de emissão em toda a rede.
- Um retransmissor com um recetor muito ruidoso espera mais tempo antes de retransmitir. Assim, os nós mais bem situados são os primeiros a retransmitir (`--relaynoise`, ligado por predefinição, [#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- Um retransmissor fica calado se todos os seus vizinhos já tiverem a mensagem. Esta decisão está integrada e é fixa ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).

## Porque o percurso mostra apenas um caminho

**O MeshCom não tem rotas fixas. O percurso mostrado pertence a uma cópia da mensagem, e a mensagem seguinte pode seguir outro caminho.**

- Cada estação que ouve uma mensagem e a pode retransmitir, pode passá-la adiante. A mesma mensagem segue vários caminhos ao mesmo tempo.
- Um nó que já tem a mensagem descarta todas as cópias seguintes. Só é mostrado o percurso da primeira cópia; outras podem ter seguido um caminho mais curto ou melhor.
- Muda de cada vez: depende de quem ouve o remetente nesse momento e de quem encontra primeiro o canal livre.

Por isso, o percurso não diz qual é a melhor ligação, nem que uma estação nele seja necessária. Para testar uma ligação direta, use o [Ping](03-messages-and-store-node.md#ping).

## Balizas e respetivos intervalos

| Baliza | Conteúdo | Intervalo |
| --- | --- | --- |
| Posição | localização, bateria, valores medidos | a cada 30 minutos; com o GPS desligado, ajustável com `--postime` |
| `HEY` | "Estou aqui", número de vizinhos | no arranque, depois com um intervalo crescente de 1 a 30 minutos; se o número de vizinhos mudar, o intervalo recomeça do início; é omitida se o nó ouvir suficientes `HEY` de outros |
| `HN` | quem o nó ouve diretamente, 8 entradas no máximo | a cada 15 minutos, a primeira 5 minutos após o arranque |

Um gateway ligado ao servidor envia um `HEY` pelo menos a cada 30 minutos, aproximadamente. O T-Deck, T-Deck Plus, E290 e o build `E22_XML-DevKitC` esperam cada um mais 10 minutos.

Desde o [#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417), todos os nós enviam `HN`, com SNR, e depois da versão 4.41a.12.24 também com RSSI ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). Exceção: se houver um destino de ping definido, o nó não envia `HEY` nem `HN` (ver [Ping](03-messages-and-store-node.md#ping)). As posições automáticas têm pelo menos 60 segundos de intervalo entre si ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## Ver os vizinhos

| Comando | Mostra |
| --- | --- |
| `--mheard` | estações ouvidas nas últimas 12 horas, as mais recentes primeiro |
| `--path` | número de saltos e vizinhos por remetente |
| `--neighbours` | quem ouve quem, em forma de matriz |
| `--nbrreset` | limpa a matriz e, com ela, também MHeard e Path |

As páginas MHeard e Path da interface web mostram também a versão de firmware de cada estação ([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214)). Um relatório `HN` com RSSI é descartado pela versão 4.41a.12.24 e pelas anteriores; essas entradas faltam então na matriz dessas versões.

**Entradas na lista de vizinhos** (páginas "MHeard" e "Neighbours" da interface web):

- **Hears me: yes, … dB:** (ouve-me: sim) O vizinho comunicou que ouve este nó, com este SNR.
- **Hears me: not reported:** (não comunicado) Ainda não chegou nenhum relatório desses. Isto não significa que ele não ouça este nó. Um relatório `HN` só indica as 8 estações mais fortes, a partir de -16 dB de SNR; o firmware mais antigo e os nós com um destino de ping definido não enviam nenhum.
- **Cov:** quantos outros vizinhos diretos também ouvem esta estação.
- **Role** ou **Relay role** (função como retransmissor): `Super` é o supernó (ver abaixo). `Needed` (necessário) ouve pelo menos uma estação que nenhum outro vizinho ouve. `Redundant` (redundante) não ouve nada que os outros não ouçam também.
- **Super node in range:** (supernó ao alcance) o vizinho mais valioso como retransmissor para este nó. Há pelo menos 2 estações que só ele ouve, e pelo menos o dobro do segundo melhor vizinho. Caso contrário aparece `none`. Serve apenas de informação.

## Potência de emissão

`--txpower` regula o chip de rádio, não a potência na antena. As placas com um amplificador a seguir debitam mais.

| Placas | Predefinição (dBm) | Permitido (dBm) |
| --- | --- | --- |
| maioria das placas, como Heltec V3 e V4 | 22 | 1 a 22 |
| RAK4631, Faketec, E213, Wireless Paper | 22 | 2 a 22 |
| T-Deck Pro | 21 | 1 a 22 |
| T-Beam com SX127x, LoRa32 V2.1 | 20 | 2 a 17 e 20 |
| ESP32 LoRa-APRS com RA-01 | 10 | 2 a 17 e 20 |
| ESP32 LoRa-APRS com E22 | 10 | 1 a 22 |
| Heltec V2 | 15 | 2 a 15 |
| T3-S3 V1.3, T-Connect Pro | 8 | 1 a 22 |
| T-Beam 1W | 8 | 1 a 22 ajustável, no máximo 19 efetivos; 18 ou 16 consoante a alimentação, ver [Bateria e poupança de energia](../USER_MANUAL.md#bateria-e-poupança-de-energia) |

No SX127x, 20 dBm é um modo de alta potência. O fabricante permite para ele no máximo 1 % de tempo de emissão ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)). Para retransmissores com muito tráfego, 17 dBm é a escolha segura.

**Amplificador de potência externo:** O firmware não documenta nenhuma saída de comutação para um amplificador. Baixe a potência do chip de rádio até ao valor que o amplificador exige. Mais potência de emissão sem melhor receção pouco ajuda: o nó é ouvido longe, mas não ouve os outros e interfere com eles.

## Alcance e antena

Se não se ouve ninguém ou ninguém ouve o nó, a causa está geralmente na antena ou no local. Verifique por esta ordem:

1. **O nó recebe?** Ver [Verificar a receção](#verificar-a-receção), e também `--mheard`.
2. **Emite?** Introduza `--sendpos`. Ou envie uma mensagem para o grupo 9 na interface web: um ✓ significa que outro nó a ouviu.
3. **Há alguém ao alcance?** Veja o [mapa MeshCom](https://meshmap.oevsv.at/).

A antena deve ficar na vertical, alta e, se possível, no exterior, ser para a banda certa e ter um cabo curto e de baixas perdas. A altura e a linha de vista desimpedida fazem mais do que a potência de emissão.

## Melhorar a receção

- `--setboostedgain on` aumenta a sensibilidade do recetor e gasta um pouco mais de energia. Em seguida o nó reinicia; no T-Deck e no T-Deck Plus, introduza `--reboot` manualmente. Só as placas com SX126x conhecem este comando e, dessas, não o têm o Heltec V4, EoRa-S3-400TB, E22 com ESP32-S3 e T5 E-Paper.
- **Heltec V4.3:** `--rxamp off` contorna o amplificador de receção se um emissor forte nas proximidades causar interferência ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **T-Beam, LoRa32 V2.1, Heltec V2, RA-01:** Antes do [#1438](https://github.com/icssw-org/MeshCom-Firmware/pull/1438), o recetor desligava-se ao fim de pouco mais de 8 segundos sem tráfego. Não deixe de atualizar estas placas.
- **EoRa-S3-400TB:** O nó deteta no arranque o oscilador do módulo de rádio. `--radioosc` mostra o resultado ([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462)). O comando só existe depois da versão 4.41a.12.24.

## Filtro de banda

Um filtro de banda só compensa com um emissor forte nas proximidades, como uma estação base de rede móvel ou um emissor de radiodifusão. Primeiro, [meça o ruído de fundo](#espectro). O emissor também pode estar numa frequência bem diferente: o amplificador de receção de um utilizador era sobrecarregado por uma estação DAB perto dos 217 MHz, e um filtro stub (um troço de cabo coaxial) para essa frequência baixou o ruído de fundo em 22 dB.

- O próprio sinal de emissão também passa pelo filtro. Verifique a potência admissível na folha de dados: muitos filtros SAW pequenos suportam no máximo 20 dBm, enquanto a maioria das placas emite por predefinição com 22 dBm. Ajuste a potência alguns dB abaixo do limite do filtro, por exemplo `--txpower 17` para um filtro de 20 dBm.
- Depois de um amplificador de potência, um filtro SAW pequeno não serve. O mesmo se aplica a placas com amplificador integrado, como o T-Beam 1W: aí conta a potência de saída, não o valor de `--txpower`.
- Um pré-amplificador não ajuda contra interferências.

## Espectro

"Scan now" (medir agora) na interface web ou `--spectrum` mede a zona em torno do próprio canal, com `EU8` de 432 a 434 MHz. Durante a medição, o nó não recebe. Um sinal estreito aparece com cerca de 234 kHz de largura, porque é essa a largura do filtro de medição ([#1388](https://github.com/icssw-org/MeshCom-Firmware/pull/1388), [#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)). A medição só existe em placas ESP32 com SX126x, mas não no Heltec V4, EoRa-S3-400TB, E22 com ESP32-S3, T-Deck Pro e T5 E-Paper. As placas sem suporte respondem a `--spectrum` com `SCAN ERR`. Atenção: o simples facto de abrir a página "Spectrum" inicia até 10 medições seguidas. Um clique em "Stop" termina a série.

**O que é um bom valor?** Quanto mais baixo o ruído de fundo, melhor. Os valores baseiam-se na experiência, são portanto uma estimativa:

| Ruído de fundo na medição | Avaliação |
| --- | --- |
| cerca de -115 dBm | muito calmo |
| -110 a -105 dBm | normal numa zona urbana |
| -100 dBm e mais | procurar a causa: fontes comutadas, lâmpadas LED, computadores, emissores fortes |

As placas com amplificador de receção, como o T-Beam 1W, mostram valores mais altos. Compare essas placas só consigo mesmas, por exemplo com a antena noutro local.

## Verificar a receção

`--info` mostra na linha `RXSIL` os períodos sem qualquer receção desde o arranque ([#1247](https://github.com/icssw-org/MeshCom-Firmware/pull/1247)). Períodos longos apesar de haver vizinhos ativos apontam para um problema no nó. `--loradebug on` mostra pormenores, mas torna o nó mais lento e deve ser desligado depois.

## Um nó pode apenas receber?

Não, não existe tal definição. Mesmo com `--mesh off`, o nó continua a emitir: as próprias posições, `HEY`, `HN`, confirmações e, como gateway, o tráfego vindo do servidor.

Assim emite o mínimo possível:

- `--mesh off`: não retransmitir nada
- `--gateway nopos`: como gateway, não emitir posições vindas do servidor
- `--gps off` e `--postime 86400`: posição própria só uma vez por dia
- `--track off`

Mesmo a potência de emissão mais baixa (1 ou 2 dBm) continua a ser emissão. Por isso, nunca ligue o nó à antena de outro recetor através de uma peça em T ou de um divisor: o recetor pode ficar danificado.

---

← [Mensagens, entrega e nós de armazenamento](03-messages-and-store-node.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Rede, gateway e gestão remota](05-network-and-gateway.md) →
