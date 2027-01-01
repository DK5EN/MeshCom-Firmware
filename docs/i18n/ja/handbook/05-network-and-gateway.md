# ネットワーク、ゲートウェイ、リモート管理

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[5章「ネットワーク、ゲートウェイ、HAMNET」](../USER_MANUAL.md#5-ネットワークゲートウェイhamnet)の詳しい解説です。

## ゲートウェイはいつ接続中と見なされるか

ほかのシステムでiGateと呼ばれるものを、MeshComではゲートウェイと呼びます。過去65秒以内にサーバーから応答があったときだけ、接続中と見なされます。IPアドレスがあるだけでは足りません([#1329](https://github.com/icssw-org/MeshCom-Firmware/pull/1329))。`--info` とInfoページの `Server:` の行に、経路(インターネットまたはHAMNET)と、サーバーが応答しているかどうかが出ます。

サーバーが止まると、次のように動きます。

| 経過時間 | 動作 |
| --- | --- |
| 65 s | ゲートウェイは、ゲートウェイでなくなったことを隣接ノードに知らせ、普通のノードとして動き続けます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。 |
| 3分 | 別のローカルポートで接続を開き直します。さらに6分後、12分後、24分後、そのあとは30分ごとにくり返します([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。 |
| 20分まで | メッセージを預かり、サーバーが戻ったら1回送ります([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328))。 |

ポートを変えるのは、障害のあとに、使えなくなったNATの割り当てを残したままにするルーターへの対策です。そのためには、どのローカルポートからでも、サーバーのポート1990へUDPで出ていけるようにしておく必要があります。位置情報、測定値、受信確認、リモート管理のコマンドは預かりません。バッファーは小さく、古いESP32ボードで約10件、ESP32-S3とRAK4631でその約6倍です。いっぱいになると、古いものから消えます。

## サーバーが応答しない

**`Server:` の行に、応答なし(`no response`)が65秒より長く出ているときは、サーバーとの接続が切れています。** 無線とメッシュはそのまま動きます。

1. この行に `no IP address` と出ていたら、まず[WiFi](#wifiがつながらない)またはEthernetを確認します。
2. 自分のインターネットまたはHAMNETを確認します。たとえば、同じネットワークにある別の機器で試します。
3. [MeshComダッシュボード](https://meshcom.oevsv.at)で、同じサーバーのほかのゲートウェイが出ているか見ます。それらも出ていなければ、おそらくサーバー側の障害です。

ノードは自分で接続を試し続けますが、勝手に別のサーバーに変えることはありません。

## ネットワークモード

| コマンド | サーバーまでの経路 |
| --- | --- |
| `--setnet auto` | 自分のアドレスが44.x.x.xならHAMNET、それ以外はインターネット |
| `--setnet hamnet` | いつもHAMNET |
| `--setnet inet` | いつもインターネット |

これらのコマンドのあと、ノードは再起動します。T-DeckとT-Deck Plusは例外です。選んだネットワークにサーバーのアドレスがないときは、ノードが別のものを使います。`IT` と `SP` はいつもインターネットを通ります。インターネットでは `HC` が `DL` に、HAMNETでは `DL` が `HC` になります。

`--sethamnet` と `--setinet` は、`--setnet hamnet` と `--setnet inet` の古い名前で、同じように動きます([#1213](https://github.com/icssw-org/MeshCom-Firmware/pull/1213))。リリース `v4.41a.12.24` では、サーバー `PA` には `--setnet hamnet` でしかつながりません。新しいファームウェアは、インターネット用のアドレスも知っています。RAK4631で固定IPアドレスを使うとき、`--setowndns` が有効になるのは[#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)からです。

## WiFi

- **暗号化なしのWiFi:** `--setssid <Name>`、`--setpwd none`、続けて `--reboot` です。
- **監視:** ノードは30秒ごとに、ルーターが応答するか確認します。応答がなければ、ノードは接続し直し、次にネットワークを、最後には自分自身を再起動します([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238))。
- **ルーターでの名前:** ノードはコールサインで登録されます([#1157](https://github.com/icssw-org/MeshCom-Firmware/pull/1157))。
- **MTU:** 標準は1280です。トンネルやHAMNETでページが途中で止まるときだけ、`--mtu` を変えてください([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207))。
- **WiFiの送信出力:** `--wifitxpower 2-20`、標準は15 dBmです([#1355](https://github.com/icssw-org/MeshCom-Firmware/pull/1355))。

### WiFiがつながらない

**たいていは、ネットワーク名かパスワードの間違い、またはルーターの設定がノードに合っていないことが原因です。**

- ESP32ボードが使えるのは2.4 GHzだけで、5 GHzは使えません。
- ルーターが「WPA3のみ」やPMF(管理フレームの保護)必須の設定だと、ノードは接続できません。WPA2か、WPA2/WPA3の混在モードにしてください。
- `--setssid` と `--setpwd` を両方とも設定し直し、[再起動](02-console-clock-settings.md#コンソールの動作)を待ちます。大文字と小文字は区別されます。
- コールサインがないとき、または `--wifiap on` のあとは、ノードはルーターにつながず、自分のWiFiを開きます。`--wifiap off` でこれが終わります。オフにしたWiFiは `--wifi on` でオンに戻ります。
- IPアドレスはあるのにWebページが出ないときは、`--webserver on` を設定します。アドレスは `--wifiset` でわかります。
- DNS名で開くと「403」と出るとき: バージョン4.40a.10.28〜4.40a.12.02は、一部の名前を拒否します。更新してください。

## Web画面

- **ログイン:** パスワードが平文でネットワークを流れることはありません。1分間に5回失敗すると、ログインが60秒間ロックされます。4時間アクセスがないと、セッションが終わります([#1245](https://github.com/icssw-org/MeshCom-Firmware/pull/1245))。
- **`--webpwd` がないと**、LANにいる人ならだれでも設定を変えられます。LANの利用者のブラウザーを通して、外部のWebページが設定を変えることもできます([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349))。ですから、必ずパスワードを設定してください。
- **Pinsページ:** すべてのピンの割り当てを表示し、センサーを割り当てます([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281))。
- **見た目:** どのページでも、ライトモードとダークモードが使えます([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281))。

## ネットコンソール

`--netconsole on` は、ESP32ボードでTCP 2323のコンソールを開きます。先に `--passwd` を設定してください。このパスワードがないと、ネットワークにいる人ならだれでも、ログインなしですべてを操作できます。パスワードがあれば、ノードはログインを求めます。このとき、パスワードそのものは送られません。そのため、普通のtelnetでは接続できません。専用のプログラムがリポジトリにあります。

```
python3 tools/hmac_connect.py <IP address> --ask
```

保護されるのはログインだけで、そのあとの通信は平文です。新しくログインすると、切れずに残っている古いセッションを引き継ぎます([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235))。

## AppLink: LANでアプリを使う

```
--passwd <password>
--applink on
```

`--passwd` がないと、AppLinkは止まったままです。このとき `--applink` は `no password` と表示します([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404))。ESP32のノードは、アプリのLAN検索に自動で出てきます。ログインがうまくいかないときは、`--applinkdebug on` でUSBコンソールに理由が出ます。RAK4631では、AppLinkと外部UDPを同時には使えません。一方をオンにする前に、もう一方を `--extudp off` または `--applink off` でオフにしてください。

## 外部UDP

LANにあるプログラムは、ポート1799を使って、ノードとJSONのメッセージをやりとりできます。ESP32ボードとEthernet付きのRAK4631では、2つの手順で設定します。

```
--extudpip <IP address of the computer running the program>
--extudp on
```

- 入力するのは、MeshDashやWebDeskなどが動いているコンピューターのアドレスです。ノードのアドレスではありません。
- あて先は1つだけです。
- 送るメッセージは150バイトまで、あて先(コールサインまたはグループ)は9文字までです。
- 自分の2台のノードが無線でお互いに聞こえているなら、たいてい片方にあて先を設定すれば足ります。そのノードは、もう一方から聞こえたものも渡します。

例:

- 測定値を入力する: [ext_udp_telemetry_guide.md](../../../ext_udp_telemetry_guide.md)。BME280、BMP280、BMP390、AHT20、SHT21のどれかがオンで、しかも検出されていると、ノードは外部の値をすべて拒否します。BME680、CCS811、DS18B20、DHTでは拒否されません。この場合、自分の値と外部の値がお互いに上書きし合います。センサーが自分で測っている値は、外から入力しないでください([#1063](https://github.com/icssw-org/MeshCom-Firmware/pull/1063))。
- メッセージを送る。[#1244](https://github.com/icssw-org/MeshCom-Firmware/pull/1244)からは、ノードのWebチャットにも表示されます。
- 配信状況を調べる: [ack-status-extudp.html](../../../ack-status-extudp.html)

ESP32では、あて先に名前も使えます。ブロードキャストアドレスは拒否されます([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207)、[#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349))。

## KISS

TCP 8001のKISSで、APRSソフトやパケット通信ソフトを接続できます([#1151](https://github.com/icssw-org/MeshCom-Firmware/pull/1151))。

- `--kiss tx on` で、プログラムからの送信を許可します。ネットワークを占有しないように、ノードが送信量を抑えます([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386))。
- `--kiss auth on` を使うには、`--passwd` の設定が必要です。
- 詳細: [kiss_tcp_protocol.md](../../../kiss_tcp_protocol.md)

## 無線によるリモート管理

**まず、手元で操作できるうちに相手ノードを準備します。そのあと、自分のノードのWeb画面から操作します。** 相手ノードにWiFiは必要ありません。T114のようなnRF52ボードでもかまいません。

1. 相手ノードで、USBまたはアプリから入力します。

```
--passwd <password>
--remotemgmt on
```

2. 自分のノード(ESP32またはEthernet付きのRAK4631)で、「Remote」ページを開きます。
3. 「Choose a node」に、相手のコールサインとパスワードを入力します。「Remember」を選ぶと、3台まで両方が保存されます([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238))。
4. 最初に「Refresh status」を押します。応答が来れば、パスワードも無線の経路も問題ありません。カウンターが合わないと相手が報告したときは、「Re-sync counter」を使います。
5. コマンドを選び、応答を待ちます。次のコマンドまで、10秒以上あけてください。

パスワードは無線では変更できません。nRF52ボードのファームウェア更新もできません。相手がESP32のときは、相手自身がインターネットにつながっている場合だけ、自分で更新できます。

| 種類 | できること |
| --- | --- |
| 実行 | 再起動、状態の表示、位置またはトラックの送信 |
| オン/オフ | GPS、トラック、画面、LED、ゲートウェイ、メッシュ、リレー出力、空きピン |
| 設定 | 送信出力、名前、APRSの文、位置、ブロックの一覧、更新 |
| 読み出し | 無線、センサー、送信待ち、メールボックス、聞こえた局、ネットワーク |

- コマンドには署名が付き、記録した電波の再送による悪用も防いでいます。ただし、内容はだれでも読めます。これはアマチュア無線のルールに合っています。
- `--rmstrictsecurity on` は追加の保護で、使うかどうかは自由です。標準はオフです。コマンドが3回拒否されると、その送信元を5分間締め出します。
- 離れた場所のノードのゲートウェイをオフにすると、そのあとは無線でしかそのノードにつながりません。

---

← [無線、メッシュ、隣接ノード](04-radio-and-mesh.md) · [ユーザーマニュアル](../USER_MANUAL.md) · [位置、GPS、トラックモード](06-position-gps-track.md) →
