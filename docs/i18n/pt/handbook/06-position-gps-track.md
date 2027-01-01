# Posição, GPS e modo track

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · Situação em: 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda a secção [Posição e modo track](../USER_MANUAL.md#posição-e-modo-track).

## GPS

- `--gps on` liga o recetor. O que `--gps off` faz depende da placa ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)): o T-Beam (exceto Supreme), T-Beam 1W, Heltec V4, Faketec, T-Deck Pro, E213 e E290 cortam a alimentação. O T114, T-Echo e T-Beam Supreme põem o módulo em standby. Em todas as outras placas, um módulo u-blox adormece e um L76K continua a funcionar. A consola indica o resultado: `module off`, `module asleep` ou `module runs on`.
- **Módulo não detetado:** `--setublox on` ou `--setl76k on` salta a deteção. Depois introduza `--reboot`. `--gps reset` volta a detetar o módulo GPS e a configurá-lo; as placas com linha de reset reiniciam-no nessa ocasião. O comando não repõe nada para as definições de fábrica. No RAK4631 e no Faketec não faz nada enquanto o GPS estiver a funcionar, e no T-Deck Pro não existe.
- **Data errada:** Os recetores mais antigos comunicam por vezes uma data cerca de 20 anos no passado. A posição é aceite na mesma, a hora não ([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)).
- **Posição estável:** Um filtro impede que um nó parado ande aos saltos. `--gpsfilter off` desliga-o até ao reinício seguinte ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)). O RAK4631 e o Faketec não têm este filtro.
- **Intervalo de emissão:** `--postime` só se aplica com o GPS desligado (`--gps off`), e em placas ESP32 também se não foi encontrado nenhum módulo GPS. Com o GPS ligado, o nó emite a cada 30 minutos, no modo track conforme o movimento. No RAK4631, T114, T-Echo e Faketec, introduza `--postime` só depois de `--gps off` ou `--track off`, ou reinicie o nó a seguir.

## Ligar e verificar o GPS

`--pos` mostra o estado, por exemplo `SAT: 7 - fix - HDOP 1.4`: número de satélites, receção (`fix` ou `nofix`, ou seja, ainda sem posição utilizável) e precisão (HDOP, quanto menor, melhor).

- Uma posição só conta com pelo menos 6 satélites e HDOP abaixo de 6. O RAK4631 e o Faketec exigem pelo menos 5 satélites e HDOP abaixo de 3. Estes dois e a página GPS do T-Deck Pro mostram o HDOP multiplicado por 100, ou seja, 140 significa 1,4.
- Aguarde a primeira posição no exterior; pode demorar vários minutos.
- Sem recetor GPS: `--gps off` e introduza a posição com `--setlat`, `--setlon` e `--setalt`. O EoRa-S3, o Wireless Paper e o T5 E-Paper não têm GPS no firmware.
- Para procurar falhas use `--gpsdebug on`, e no fim de novo `--gpsdebug off`.

Um recetor externo liga-se em cruz: a saída dele (TX) ao pino de receção da placa, a entrada dele (RX) ao pino de emissão.

| Placa | A placa recebe no GPIO | A placa emite no GPIO |
| --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3, Vision Master E213 e E290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22 com ESP32-S3 | 16 | 15 |
| E22 com ESP32, ESP32 LoRa-APRS | 16 | 17 |

## Altitude e pressão atmosférica

Todos os ecrãs e balizas usam a mesma altitude: a do GPS assim que estiver estável, caso contrário a de `--setalt` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

- `--setalt` aceita de -1000 a 40000 m. 0 é uma altitude válida, `-1` apaga a altitude.
- Sem uma altitude conhecida falta a pressão atmosférica convertida para o nível do mar (QNH). As estações com sensor de pressão e sem GPS precisam por isso de `--setalt`.
- `--setpress` ajusta a base do barómetro à altitude atual.

## O que segue com a posição

O comentário, o nome e todos os valores partilham 100 bytes. O que não couber é omitido.

- `--aprscomment` guarda até 39 bytes, 25 vão para o ar ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- A bateria, a altitude e o número de vizinhos seguem sempre, quando disponíveis.
- `--posvalues` seleciona os outros valores e a sua ordem ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)):

```
--posvalues temp,hum,qnh
```

| Palavra-chave | Valor |
| --- | --- |
| `temp`, `onewire` | temperatura, segunda sonda |
| `hum`, `press`, `qnh` | humidade, pressão da estação, pressão ao nível do mar |
| `baroalt` | altitude a partir da pressão atmosférica |
| `gasres`, `co2` | resistência do gás, equivalente de CO₂ |
| `vbus`, `vcurrent` | tensão e corrente do INA226 |
| `uvindex` | índice UV |
| `digital` | entradas do MCP23017 |

`--posvalues none` omite todos os valores selecionáveis, `--posvalues off` volta à predefinição. Na interface web, o cartão "Position frame and Sensor Data" mostra uma pré-visualização com contador de bytes.

## Modo track

No modo track, o nó emite conforme o movimento e as mudanças de direção, na frequência LoRa-APRS 433,775 MHz. Com o país `PL`, as placas ESP32 usam 434,855 MHz; o RAK4631, T114, T-Echo e Faketec ficam em 433,775 MHz. Com o país `868` e no LoRa32 V2.1 não há LoRa-APRS, e a posição segue então só para a rede MeshCom.

- Os iGates LoRa-APRS nesta frequência recebem a baliza, os nós MeshCom não.
- A baliza leva o percurso `WIDE1-1`. Os digipeaters LoRa-APRS habituais passam-na por isso adiante ([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179)).
- As posições automáticas mantêm um intervalo de pelo menos 60 segundos; em movimento há portanto no máximo uma baliza por minuto ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- Em movimento, segue ainda uma posição normal para a rede MeshCom aproximadamente a cada 5 minutos ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)). Se o nó estiver parado, emite só a cada 30 minutos, e então pelas duas vias. Sem posição GPS válida, a posição segue apenas para a rede MeshCom.
- Enquanto emite na frequência APRS, o nó não ouve o MeshCom. Use o modo só em movimento.
- Ao terminar o modo com o botão, o GPS só se desliga se tiver sido o botão a ligá-lo para o modo track ([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350)).

**O ícone do veículo não roda no mapa?** Não é uma avaria: o MeshCom não envia a direção nem a velocidade. Se precisar de ambas no mapa, use um tracker LoRa APRS dedicado para o veículo.

`--gps autosymbol` escolhe o símbolo APRS conforme a velocidade, `--gps fixsymbol` mantém o configurado.

## Porque não apareço no mapa?

Uma estação só aparece no mapa se o nó tiver uma posição e um gateway o ouvir, ou se o próprio nó for um gateway.

1. **Há uma posição?** Verifique com `--pos`. Sem posição guardada e sem posição GPS válida, o nó não envia nenhuma.
2. **Foi enviada?** `--sendpos` emite imediatamente. Por si só, a primeira posição sai cerca de 2 minutos após o arranque e, com o nó parado, depois a cada 30 minutos (diferente com `--postime`, ver [GPS](#gps)). Se nesse momento ainda faltava a posição GPS, a tentativa seguinte só se faz após esse intervalo.
3. **Há um gateway ao alcance?** As posições são retransmitidas por 2 saltos no máximo. Se o próprio gateway estiver desligado, o nó só aparece se outro gateway no mesmo servidor o ouvir.

Um nó sem notícias há mais de uma hora aparece mais esbatido no mapa MeshCom (situação em 12/2026). Para mostrar a posição só de forma aproximada, ajuda `--posprec`, ver [Posição e modo track](../USER_MANUAL.md#posição-e-modo-track).

## A oeste de Greenwich e a sul do equador

Antes do [#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284), a distância, o rumo e as balizas de track estavam errados nessas zonas. Atualize os nós nessas zonas pelo menos para a versão 4.41a.12.24.

---

← [Rede, gateway e gestão remota](05-network-and-gateway.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Sensores, telemetria e meteorologia](07-sensors-telemetry-weather.md) →
