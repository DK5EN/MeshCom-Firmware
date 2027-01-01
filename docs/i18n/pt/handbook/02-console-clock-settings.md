# Consola, hora e definições

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · situação em 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Aprofunda o [Capítulo 3, Primeira configuração](../USER_MANUAL.md#3-primeira-configuração).

## Como se comporta a consola

- **Reinício automático:** depois de `--setcall`, `--setctry` e `--setnet`, o nó reinicia sozinho ao fim de 5 a 15 segundos. Depois de `--setssid` e `--setpwd` só o faz se o nome da rede e a palavra-passe estiverem ambos definidos ou ambos vazios; por isso, num WiFi aberto, introduza `--reboot`. Com `--setcall` e `--setnet` não avisa. O T-Deck e o T-Deck Plus não reiniciam sozinhos: introduza aí `--reboot`. `--info` mostra `REBOOT pending in N s`. Ao colar muitas linhas seguidas, veem-se vários reinícios; não se trata de um ciclo infinito de reinícios ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Comandos perdidos:** se o nó estiver nesse momento a emitir em LoRa, um comando da consola USB perde-se. A mensagem é `command dropped while LoRa was transmitting`. Repita então o comando ([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399)).
- **Valores inválidos** são rejeitados com indicação do motivo, também na app. O valor antigo mantém-se ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Travessão em vez de `--`:** os teclados dos telemóveis transformam muitas vezes dois hífenes num travessão. O firmware reconhece isto no início de uma linha ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).
- **Abrir a consola USB** reinicia algumas placas, por exemplo o Heltec V3.
- **Emissões próprias:** `--sendpos`, `--sendtele`, `--sendtrack` e `--sendhey` emitem no máximo a cada 30 segundos ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).

## Indicativo

- O indicativo é guardado tal como foi introduzido. Os zeros à esquerda do SSID são removidos: `-01` passa a `-1`, `-0` é removido por completo ([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149)). Cada nó precisa de um SSID próprio, por exemplo `-1`.
- Definir outra vez o mesmo indicativo não provoca reinício ([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165)).
- Os indicativos com prefixo de país, como `SV/OE0XXX`, são rejeitados ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)).

## País

- Desde o [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349), `EU` é tratado como `EU8`. O preâmbulo passa assim a ter 8 símbolos em vez de 32; a frequência, a largura de banda, o fator de espalhamento e a taxa de codificação mantêm-se.
- Com `868` e `MAN`, o firmware verifica a distância ao limite da banda e indica-a quando rejeita um valor ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)).

## Hora

O nó obtém a hora de várias fontes. A melhor fonte tem prioridade:

1. GPS com posição válida
2. NTP através da rede
3. App, chip de relógio de tempo real
4. Balizas horárias `{CET}` de outros nós via rádio

- **As balizas horárias** já não saltam para trás quando gateways diferentes divergem ligeiramente. Um salto para a frente de mais de 10 minutos exige duas balizas concordantes ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316), [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)).
- **Servidor NTP próprio:** `--setownntp <IP>`, por exemplo na HAMNET.
- **Fuso horário:** `--settz` muda sozinho entre a hora de verão e a de inverno. `--utcoff` define um desvio fixo e apaga a regra ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)). Algumas apps enviam `--utcoff` ao sincronizar a hora. Se a hora saltar uma hora no verão ou no inverno, verifique primeiro isto.

## Palavras-passe e privacidade

- `--info` e `--dumpsettings` mostram as palavras-passe mascaradas ([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)). A exportação da configuração na interface web contém-nas em texto simples.
- `--posprec 0.01`, `0.1`, `1` ou `10` arredonda a própria posição a esse número de minutos de arco. Aplica-se à baliza, ao track e à meteorologia no APRS-IS ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). Um minuto de arco corresponde a cerca de 1,9 km na direção norte-sul.

## Guardar e transferir definições

**A interface web guarda a maior parte das definições num ficheiro e volta a lê-las.** Funciona em placas ESP32 e no RAK4631 com Ethernet.

1. Na página "Setup", abra o cartão "Config backup / restore" (cópia de segurança e reposição).
2. Guardar: "download" descarrega o ficheiro `meshcom-<callsign>.json`.
3. Repor: escolha o ficheiro, prima "restore" e confirme. O nó verifica o ficheiro, substitui as suas definições e reinicia.

- O ficheiro contém em texto simples as palavras-passe do WiFi, da interface web e do nó, e o código Bluetooth. Guarde-o em lugar seguro e não o passe a ninguém.
- **Não estão no ficheiro** e têm de ser definidos de novo depois de apagar: nó de armazenamento (`--store…`), lista de bloqueio, besouro (`--beep…`), tipo de DHT, sensor de UV e de vento, estação meteorológica no APRS-IS incluindo o passcode, `--gpiocontrol`, `--lowbattsleep`, `--lowpower`, `--wifi`, `--ble`, bem como o ecrã e os sons do T-Deck. Anote estes valores antes.
- **Transferir para um segundo nó:** o ficheiro contém também o indicativo, o nome, a posição e um endereço IP fixo. Deixe o primeiro nó desligado até que o segundo tenha o seu próprio indicativo (`--setcall`) e, se for caso disso, o seu próprio endereço. Depois adapte também o nome, a posição e um indicativo definido com `--setudpcall` (o que é usado perante o servidor).
- O melhor é transferir entre placas iguais com firmware igual. Se a estrutura do ficheiro não corresponder ao firmware, ou se um valor não servir para a placa, o nó rejeita-o.
- O T114, T-Echo, Faketec e RAK4631 sem Ethernet não têm interface web. Nesses casos, anote as definições.

## Apagar tudo

Desde o [#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453), `--cleanflash` apaga realmente todas as definições, incluindo os dados do WiFi e as palavras-passe. Só se mantêm os contadores de mensagens. Depois, a configuração recomeça no [Capítulo 3](../USER_MANUAL.md#definições-básicas).

---

← [Manter o firmware atualizado](01-firmware-update.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Mensagens, entrega e nós de armazenamento](03-messages-and-store-node.md) →
