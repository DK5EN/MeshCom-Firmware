# Sensores, telemetria e meteorologia

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · Situação em: 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda o [Capítulo 6, Sensores e funções adicionais](../USER_MANUAL.md#6-sensores-e-funções-adicionais).

## Ligar um sensor

Os sensores I²C ligam-se aos pinos SDA e SCL da placa, mais GND e 3,3 V (verifique a tensão do módulo do sensor).

| Placa | SDA | SCL | não incluído no firmware |
| --- | --- | --- | --- |
| Heltec V3, Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (os mesmos pinos do ecrã) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E213 | 39 | 38 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278, SX1262, SX1268), LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | todos os sensores I²C: o firmware não inicia o barramento de sensores nesta placa (situação em 12/2026) |
| T-ETH-Elite | 17 | 18 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck, T-Deck Plus | 18 | 8 | BMP390, AHT20, SHT21, INA226, CCS811 |
| T-Deck Pro | 13 | 14 | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| E22 com ESP32-S3 | 8 | 9 | |
| E22 com ESP32, ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (WisBlock I²C) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| T5 E-Paper | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |
| Heltec T114 | - | - | BME280, BMP280, BME680, BMP390, AHT20, SHT21, INA226, CCS811 |

No RAK4631, Faketec e T-Echo, estes são os números dos pinos no firmware; não correspondem necessariamente ao que está impresso na placa. 0 a 31 são P0.00 a P0.31, a partir de 32 começa P1.00.

## O sensor não é encontrado

1. `--showi2c` mostra se o sensor responde no barramento. Se não: verifique a alimentação, SDA e SCL.
2. Ligue o sensor; os comandos estão no [Manual do Utilizador](../USER_MANUAL.md#sensores).
3. `--wx` mostra `found` ou `error` a seguir ao sensor; no INA226 apenas `on` ou `off`, e `off` logo após ligar significa não encontrado.

| Sensor | Endereço I²C |
| --- | --- |
| BME280 | 0x76 com `--bme on` (T-Echo: 0x77) |
| BMP280 | 0x77 com `--bmp on` |
| BME680 | 0x76 ou 0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- Se um BME280 ou BMP280 comunicar `error` embora `--showi2c` o mostre, está no outro endereço. Use então o outro comando: `--bme on` procura em 0x76, `--bmp on` em 0x77 (T-Echo: ambos em 0x77). O nó deteta sozinho o tipo de sensor.
- Um BME680 não funciona em conjunto com BME280 ou BMP280: primeiro `--bmx off`, depois `--680 on`. `--bmx off` desliga também o BMP390; volte a ligá-lo a seguir com `--390 on`.
- Com o BME680, só um dos endereços 0x76 e 0x77 pode responder.

## Avaliar os valores medidos

- Se um sensor falhar, a última temperatura boa continua válida por mais 3 minutos. Depois disso, os ecrãs, a interface web e `--weather` mostram `--` no seu lugar ([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440)). A humidade e a pressão continuam a mostrar o último valor ou 0. Se um BMP280, BME280, BMP390 ou BME680 deixar de responder por completo, a temperatura antiga também se mantém e continua a ser enviada. Se um valor não mudar durante horas, verifique o sensor e o cabo.
- 0,0 °C é um valor medido normal e é enviado ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- `--tempoff in` corrige o sensor principal, `--tempoff out` o segundo. Na consola, use um ponto como separador decimal ([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201)).

## Interior ou exterior

O sensor principal (BME280, DHT, AHT20 e outros) conta como temperatura interior. O segundo sensor conta como temperatura exterior: um DS18B20 ou um SHT21. Se só estiver ligado um SHT21, o ecrã e a interface web mostram `--` na temperatura; o valor está em `--weather`, em `TOUT`. Se o sensor principal estiver no exterior, `--tempswap on` troca os dois campos na baliza de posição ([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401)). O ecrã e a telemetria não mudam com isso.

## Sensores individuais

### DHT11 e DHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

O DHT e o DS18B20 não estão disponíveis no T-Beam 1W, T3 S3, T-Connect Pro, T-Deck Pro, T114, T-Echo e Faketec.

`--weather` distingue na linha `ONEWIRE` os estados `found`, `read error`, `probing` e `not found` ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). Segundo o [#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277), o DHT22 não foi testado em hardware.

**Heltec V3: o sensor desapareceu depois da atualização?** As versões v4.41a a v4.42a.01.01 recusam o GPIO 19 e repõem em 0 um 19 guardado. As versões mais recentes voltam a aceitá-lo, mas o pino tem de ser introduzido mais uma vez. Até lá:

1. Desligue o nó e passe o fio de dados para o GPIO 4, 5 ou 6.
2. Introduza `--onewire gpio 4` e depois `--onewire on`.
3. Verifique com `--weather` ao fim de cerca de um minuto: um DS18B20 mostra o valor na linha `TOUT`, um DHT em `TEMP` e `HUM`. Só `DS18 (found)` não prova que haja um sensor ligado.

Alimente um DS18B20 com 3,3 V e coloque uma resistência de 4,7 kOhm entre o fio de dados e os 3,3 V.

### INA226

- Utilizável no Heltec V3, Wireless Stick e Wireless Tracker desde o [#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272).
- **Endereço:** as versões até à v4.42a.01.01 só procuram em 0x40. Se o módulo estiver noutro endereço, como 0x44, ligue os seus pinos de endereço A0 e A1 a GND; muitos módulos têm pontos de solda para isso. As versões mais recentes procuram de 0x40 a 0x4F.
- `--showI2C` só conhece endereços, não chips: pode listar um módulo em 0x44 como `SHT21`.
- `--shunt` e `--imax` têm de ser compatíveis: shunt vezes corrente máxima, no máximo 81,9 mV. Um `--imax` demasiado grande é rejeitado ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)).
- Os valores só aparecem na posição com `--ina226 tx on` ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

### Índice UV e anemómetro (ESP32)

Não disponível no Vision Master E290 e E213, Wireless Paper, T-Deck Pro e nas placas nRF52 (RAK4631, T114, T-Echo, Faketec).

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

O LTR390 fica no barramento I²C. O anemómetro precisa de um contacto reed num pino livre; `--windcal` é a velocidade em km/h por impulso por segundo. Quando foram introduzidas, ambas as funções não tinham sido testadas com sensores reais; são bem-vindos relatos de experiência ([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)).

## Atribuir pinos com segurança

`--onewire gpio`, `--button gpio`, `--analog gpio` e `--windpin` rejeitam pinos que a placa já usa ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)). Os pinos livres de um ESP32 podem ser comutados:

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## Telemetria via LoRa

Saem até cinco valores como telemetria APRS. Os nomes, as unidades e os valores correspondem uns aos outros pela mesma ordem. Nada é enviado enquanto as três listas não estiverem definidas; `none` limpa uma lista:

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- Valores permitidos: `press`, `hum`, `temp`, `onewire`, `gasres`, `co2`, `batt`, `proz`, `vbus`, `vcurrent`, `qnh`, `uvindex`, `wind`, `gust`. `uvindex`, `wind` e `gust` só existem em placas com suporte de UV e vento (ver acima).
- `--ptime` aceita de 5 a 120 minutos.
- Em placas ESP32, os primeiros valores só chegam ao fim de cerca de quatro intervalos, ou seja, com `--ptime 15` ao fim de cerca de uma hora. Antes disso, o nó envia os nomes, as unidades e a conversão. Isto repete-se a cada 20 valores.
- Um gateway envia a sua telemetria para o servidor e não via LoRa. Só se o servidor não responder é que segue via LoRa. Com a v4.41a.12.24, num gateway com ligação de rede própria nunca segue via LoRa.
- As três listas e a pré-visualização estão também disponíveis na interface web em "Telemetry over LoRa" ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Com `--parm` definido, a posição deixa de levar valores medidos: são omitidos a bateria, a altitude, o número de vizinhos, a meteorologia e os valores do INA226. `--posparmkeep on` mantém a bateria, a altitude e o número de vizinhos ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Quem selecionar os valores da posição com `--posvalues` não é afetado por isto.
- Antes do [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251), muitos nós nem sequer enviavam a telemetria configurada. Após a atualização, ela ocupa tempo de emissão; por isso, não escolha um intervalo demasiado curto.

## Boletim meteorológico para o APRS-IS (ESP32)

A configuração básica está no [Manual do Utilizador](../USER_MANUAL.md#estação-meteorológica-no-aprs-is-esp32). Além disso:

- `--aprswxfields` seleciona os valores, a predefinição é `wind,gust,t:main,hum,b:qnh`. `t:second` usa a segunda sonda, `b:station` a pressão da estação.
- `--aprswxint` aceita de 5 a 1440 minutos.
- `--sendaprswx` envia imediatamente, `--aprswx` mostra o estado.
- O nó recusa-se a ligar a função, indicando o motivo, se faltar o indicativo meteorológico (`--aprswxcall`, não o do nó), o passcode ou o WiFi, ou se não houver nenhum valor medido selecionado ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).
- Em pormenor: [aprs_is_wx.md](../../../aprs_is_wx.md).

O APRS-IS é uma rede pública. A posição do boletim é visível em todo o mundo; `--posprec` arredonda-a.

## Faltam valores no aprs.fi

Se o aprs.fi mostrar telemetria, mas não meteorologia, falta o [boletim meteorológico para o APRS-IS](#boletim-meteorológico-para-o-aprs-is-esp32): só `--aprswx on` comunica os valores meteorológicos como estação meteorológica.

- Se a telemetria faltar em várias estações ao mesmo tempo, a causa não está no próprio nó; a lacuna no histórico permanece (situação em 12/2026).
- Se faltar só na própria estação: `--tel` mostra as definições de telemetria (nomes, unidades, valores, intervalo), não os valores medidos. Os valores do INA226 só seguem na posição com `--ina226 tx on`.
- Os valores de uma estação meteorológica de terceiros podem ser introduzidos através do [UDP externo](05-network-and-gateway.md#udp-externo).

---

← [Posição, GPS e modo track](06-position-gps-track.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Dispositivos, ecrã e poupança de energia](08-devices-and-power-saving.md) →
