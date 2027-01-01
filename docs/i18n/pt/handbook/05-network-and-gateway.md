# Rede, gateway e gestão remota

[← Manual do Utilizador](../USER_MANUAL.md) · [Todos os capítulos aprofundados](README.md) · Situação em: 31 de dezembro de 2026 · Firmware 4.41a (`dev`)

Mais pormenores sobre o [capítulo 5, Rede, gateway e HAMNET](../USER_MANUAL.md#5-rede-gateway-e-hamnet).

## Quando é que um gateway conta como ligado?

Aquilo a que noutros sistemas se chama iGate é no MeshCom o gateway. Só conta como ligado se tiver chegado uma resposta do servidor nos últimos 65 segundos. Um endereço IP, só por si, não basta ([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329)). `--info` e a página Info mostram na linha `Server:` o caminho (Internet ou HAMNET) e se o servidor responde.

Se o servidor falhar, acontece o seguinte:

| Após | Reação |
| --- | --- |
| 65 s | O gateway despede-se dos seus vizinhos e continua a trabalhar como nó normal ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| 3 minutos | Reabre a ligação com outra porta local, depois de novo após mais 6, 12 e 24 minutos, e a seguir a cada 30 minutos ([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)). |
| até 20 minutos | As mensagens de texto são retidas e enviadas uma vez quando o servidor regressa ([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328)). |

A mudança de porta ajuda com routers que, após uma falha, mantêm um mapeamento NAT morto. Para isso, tem de ser permitido UDP de saída para a porta 1990 do servidor a partir de qualquer porta local. As posições, os valores medidos, as confirmações de entrega e os comandos de gestão remota não são retidos. O buffer é pequeno: cerca de 10 mensagens em placas ESP32 mais antigas, cerca de seis vezes mais em ESP32-S3 e RAK4631. Quando está cheio, perdem-se as mais antigas.

## O servidor não responde

**Se a linha `Server:` não mostrar resposta (`no response`) durante mais de 65 segundos, a ligação ao servidor está interrompida.** O rádio e a rede mesh continuam a funcionar.

1. Se a linha mostrar `no IP address`, verifique primeiro o [WiFi](#o-wifi-não-estabelece-ligação) ou a Ethernet.
2. Verifique a própria Internet ou HAMNET, por exemplo com outro dispositivo na mesma rede.
3. Veja no [dashboard MeshCom](https://meshcom.oevsv.at) se ainda aparecem outros gateways do mesmo servidor. Se também faltarem, a falha está provavelmente no servidor.

O nó continua a tentar sozinho, mas nunca muda para outro servidor por iniciativa própria.

## Modo de rede

| Comando | Caminho até ao servidor |
| --- | --- |
| `--setnet auto` | HAMNET se o próprio endereço for 44.x.x.x, caso contrário Internet |
| `--setnet hamnet` | sempre HAMNET |
| `--setnet inet` | sempre Internet |

Depois de cada um destes comandos, o nó reinicia, exceto o T-Deck e o T-Deck Plus. Se um servidor não tiver endereço na rede escolhida, o nó usa outro: `IT` e `SP` vão sempre pela Internet, `HC` passa a `DL` na Internet, `DL` passa a `HC` na HAMNET.

`--sethamnet` e `--setinet` são os nomes antigos de `--setnet hamnet` e `--setnet inet` e funcionam da mesma forma ([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213)). Na versão `v4.41a.12.24`, o servidor `PA` só é acessível com `--setnet hamnet`; o firmware mais recente conhece também o seu endereço para a Internet. Com um endereço IP fixo no RAK4631, `--setowndns` tem efeito desde o [#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316).

## WiFi

- **WiFi aberto:** `--setssid <Name>`, `--setpwd none`, depois `--reboot`.
- **Vigilância:** O nó verifica a cada 30 segundos se o router responde. Se não responder, o nó volta a ligar-se, mais tarde reinicia a rede e, por fim, reinicia-se a si próprio ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
- **Nome no router:** O nó regista-se com o seu indicativo ([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157)).
- **MTU:** Predefinição 1280. Altere `--mtu` só se as páginas ficarem bloqueadas num túnel ou na HAMNET ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)).
- **Potência de emissão do WiFi:** `--wifitxpower 2-20`, predefinição 15 dBm ([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355)).

### O WiFi não estabelece ligação

**Geralmente o nome da rede ou a palavra-passe está errado, ou o router não é adequado para o nó.**

- As placas ESP32 só conseguem usar 2,4 GHz, não 5 GHz.
- Um router configurado para "WPA3 only" (só WPA3) ou com PMF (protected management frames) obrigatório não deixa entrar o nó. Configure WPA2 ou o modo misto WPA2/WPA3.
- Defina de novo `--setssid` e `--setpwd` e aguarde o [reinício](02-console-clock-settings.md#como-se-comporta-a-consola). As maiúsculas e minúsculas contam.
- Sem indicativo ou depois de `--wifiap on`, o nó abre o seu próprio WiFi em vez de se ligar ao router. `--wifiap off` termina isso, `--wifi on` volta a ligar um WiFi desativado.
- Há endereço IP, mas não há página web: defina `--webserver on`; `--wifiset` mostra o endereço.
- Ao abrir por um nome DNS aparece "403": as versões 4.40a.10.28 a 4.40a.12.02 rejeitam alguns nomes. Atualize.

## Interface web

- **Início de sessão:** A palavra-passe não circula na rede em texto simples. Cinco tentativas falhadas num minuto bloqueiam o início de sessão durante 60 segundos; após 4 horas sem acesso, a sessão termina ([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245)).
- **Sem `--webpwd`**, qualquer pessoa na LAN pode alterar as definições. Uma página web de terceiros também o pode fazer através do navegador de um utilizador na LAN ([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Por isso, defina sempre uma palavra-passe.
- **Página Pins:** mostra a atribuição de todos os pinos e atribui sensores ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).
- **Aspeto:** modo claro e escuro em todas as páginas ([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281)).

## Consola de rede

`--netconsole on` abre a consola em TCP 2323 nas placas ESP32. Defina primeiro `--passwd`: sem esta palavra-passe, qualquer pessoa na rede tem acesso total sem iniciar sessão. Com palavra-passe, o nó exige um início de sessão em que a própria palavra-passe não é transmitida; um simples telnet já não chega. O programa para isso está no repositório:

```
python3 tools/hmac_connect.py <IP address> --ask
```

Só o início de sessão está protegido, o resto do tráfego segue em texto simples. Um novo início de sessão substitui uma sessão antiga que tenha ficado bloqueada ([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235)).

## AppLink: app através da LAN

```
--passwd <password>
--applink on
```

**Na app** (4.31 ou mais recente, firmware v4.41a ou mais recente; nó e telemóvel na mesma rede):

1. Ligue por Bluetooth, introduza o WiFi nas definições do nó e abra o separador "Connect".
2. No cartão "Use over LAN", introduza a palavra-passe do nó. Se o nó ainda não tiver nenhuma, a app define esta.
3. Toque em "Use over LAN". A app liga o AppLink e passa para o WiFi.

Depois disso, escolha "LAN" em vez de "Bluetooth" no topo do separador. Só uma app de cada vez pode estar ligada.

Sem `--passwd`, o AppLink fica parado; `--applink` comunica então `no password` ([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)). Os nós ESP32 aparecem sozinhos na pesquisa da app na LAN. Em caso de problemas ao iniciar sessão, `--applinkdebug on` mostra o motivo na consola USB. No RAK4631, o AppLink e o UDP externo excluem-se mutuamente: antes de ligar um, desligue o outro com `--extudp off` ou `--applink off`.

## UDP externo

Os programas na LAN trocam mensagens JSON com o nó pela porta 1799. Em placas ESP32 e no RAK4631 com Ethernet, configura-se em dois passos:

```
--extudpip <IP address of the computer running the program>
--extudp on
```

- Introduza o endereço do computador em que corre, por exemplo, o MeshDash ou o WebDesk, não o do nó.
- Há exatamente um destino.
- Uma mensagem enviada pode ter no máximo 150 bytes, o destino (indicativo ou grupo) no máximo 9 caracteres.
- Se dois nós próprios se ouvirem via rádio, basta geralmente o destino num deles: esse passa também o que ouve do outro.

Exemplos:

- Introduzir valores medidos: [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md). Se o nó tiver um BME280, BMP280, BMP390, AHT20 ou SHT21 ligado e detetado, rejeita todos os valores externos. O BME680, CCS811, DS18B20 e DHT não bloqueiam: os valores próprios e os introduzidos sobrepõem-se então uns aos outros. Nesse caso, não introduza nada que o próprio sensor meça ([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063)).
- Enviar mensagens. Desde o [#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244), aparecem também no chat web do nó.
- Consultar o estado de entrega: [ack-status-extudp.html](../../../ack-status-extudp.html).

**Sem dados desde a atualização?** Desde a v4.41a, o nó recusa de propósito endereços de broadcast como `255.255.255.255` ou `192.168.1.255` ([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207), [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)). Um endereço guardado anteriormente também deixa de funcionar: introduza o endereço do computador.

- Motivo: muitos nós enviavam assim para a rede inteira tudo o que ouviam, o que provocava ciclos.
- Os endereços multicast, `0.0.0.0` e o endereço do próprio nó também são recusados.
- Atribua ao computador um endereço fixo no router, para que o destino se mantenha correto.

No ESP32, o destino pode ser um nome.

## KISS

O KISS por TCP 8001 liga programas de APRS e de packet ([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151)).

- `--kiss tx on` permite ao programa emitir. O nó limita-o para que não ocupe a rede ([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)).
- `--kiss auth on` exige que `--passwd` esteja definido.
- Pormenores: [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md).

## Gestão remota via rádio

**Prepare primeiro o nó de destino enquanto ainda tem acesso a ele e depois comande-o a partir da interface web do próprio nó.** O destino não precisa de WiFi para isso e pode também ser uma placa nRF52, como o T114.

1. No nó de destino, introduza por USB ou pela app:

```
--passwd <password>
--remotemgmt on
```

2. No próprio nó (ESP32 ou RAK4631 com Ethernet), abra a página "Remote".
3. Em "Choose a node" (escolher um nó), introduza o indicativo e a palavra-passe do destino. "Remember" (memorizar) guarda ambos, para até três nós ([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238)).
4. Prima primeiro "Refresh status" (atualizar o estado). Se chegar uma resposta, a palavra-passe e o percurso de rádio estão certos. Se o destino comunicar que os contadores não coincidem, ajuda "Re-sync counter" (sincronizar o contador).
5. Escolha um comando e aguarde a resposta. Deixe passar pelo menos 10 segundos entre dois comandos.

Via rádio não se pode alterar a palavra-passe, nem atualizar o firmware em placas nRF52. Um destino ESP32 só se pode atualizar a si próprio se tiver acesso próprio à Internet.

| Grupo | Possível |
| --- | --- |
| Ações | reinício, estado, enviar posição ou track |
| Ligar e desligar | GPS, track, ecrã, LED, gateway, mesh, saída de relé e pinos livres |
| Definir | potência de emissão, nome, texto APRS, posição, lista de bloqueio, atualização |
| Ler | rádio, sensores, fila, caixa de correio, estações ouvidas, rede |

- Os comandos são assinados e protegidos contra repetição, mas o seu conteúdo pode ser lido por todos. Isto está de acordo com as regras do radioamadorismo.
- `--rmstrictsecurity on` é uma proteção adicional opcional, desligada por predefinição. Bloqueia um remetente durante 5 minutos após três comandos rejeitados.
- Se desligar o gateway de um nó remoto, só poderá voltar a alcançá-lo via rádio.

---

← [Rádio, mesh e vizinhança](04-radio-and-mesh.md) · [Manual do Utilizador](../USER_MANUAL.md) · [Posição, GPS e modo track](06-position-gps-track.md) →
