# 位置、GPS、トラックモード

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[位置情報とトラックモード](../USER_MANUAL.md#位置情報とトラックモード)の節の詳しい解説です。

## GPS

- `--gps on` で受信機がオンになります。`--gps off` のはたらきはボードによって違います([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。T-Beam (Supremeを除く)、T-Beam 1W、Heltec V4、Faketec、T-Deck Pro、E213、E290は電源を切ります。T114、T-Echo、T-Beam Supremeは、モジュールを待機状態にします。そのほかのボードでは、u-bloxのモジュールはスリープし、L76Kは動き続けます。結果はコンソールに `module off`、`module asleep`、`module runs on` のどれかで出ます。
- **モジュールが検出されない:** `--setublox on` または `--setl76k on` で、検出を省けます。そのあと `--reboot` を入力してください。`--gps reset` は、GPSモジュールをもう一度検出して設定し直します。リセット線のあるボードでは、このときモジュールも再起動します。このコマンドで出荷時の設定に戻るものはありません。RAK4631とFaketecでは、GPSが動いている間は何も起こりません。T-Deck Proにはこのコマンドがありません。
- **日付が違う:** 古い受信機は、約20年前の日付を出すことがあります。位置はそのまま使われますが、時刻は使われません([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454))。
- **位置の安定:** 止まっているノードの位置が飛び回らないように、フィルターがはたらきます。`--gpsfilter off` で、次の再起動までオフになります([#1235](https://github.com/icssw-org/MeshCom-Firmware/pull/1235))。RAK4631とFaketecには、このフィルターがありません。
- **送信間隔:** `--postime` は、GPSがオフ(`--gps off`)のときだけ有効です。ESP32ボードでは、GPSモジュールが見つからなかったときも有効です。GPSがオンなら、ノードは30分ごとに送信します。トラックモードでは、動きに合わせて送信します。RAK4631、T114、T-Echo、Faketecでは、`--gps off` または `--track off` のあとで `--postime` を入力するか、入力したあとにノードを再起動してください。

## GPSの接続と確認

`--pos` で状態がわかります。たとえば `SAT: 7 - fix - HDOP 1.4` と出ます。衛星の数、受信の状態(`fix` または `nofix`。後者は、まだ使える位置がないという意味)、精度(HDOP。小さいほどよい)の順です。

- 位置が有効になるのは、衛星が6個以上で、HDOPが6より小さいときだけです。RAK4631とFaketecでは、衛星が5個以上で、HDOPが3より小さいことが条件です。T-Deck Proにはこのような制限がなく、有効な測位をすべて使います。この3つのボードではHDOPが100倍で表示されるので、140は1.4のことです。
- 最初の測位は屋外で待ってください。数分かかることがあります。
- GPS受信機がないときは、`--gps off` にして、`--setlat`、`--setlon`、`--setalt` で位置を入力します。EoRa-S3、Wireless Paper、T5 E-Paperのファームウェアには、GPSの機能がありません。
- 原因を調べるときは `--gpsdebug on` を使い、終わったら `--gpsdebug off` に戻します。

外付けの受信機は、交差させてつなぎます。受信機の出力(TX)をボードの受信ピンに、受信機の入力(RX)をボードの送信ピンにつないでください。

| ボード | ボードの受信GPIO | ボードの送信GPIO |
| --- | --- | --- |
| Heltec V3、Wireless Stick V3 | 47 | 48 |
| Heltec V4 | 39 | 38 |
| Heltec V2 | 13 | 12 |
| T3-S3 V1.3、Vision Master E213とE290 | 44 | 43 |
| LoRa32 V2.1 | 13 | 15 |
| T-ETH-Elite | 39 | 42 |
| T-Connect Pro | 5 | 4 |
| E22とESP32-S3 | 16 | 15 |
| E22とESP32、ESP32 LoRa-APRS | 16 | 17 |

## 標高と気圧

どの画面もビーコンも、同じ標高を使います。GPSの標高が安定すればその値を、それまでは `--setalt` の値を使います([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。

- `--setalt` は-1000〜40000 mを受け付けます。0は有効な標高です。`-1` は標高を消します。
- 標高がわからないと、海面の高さに換算した気圧(QNH)は出ません。気圧センサーがあってGPSがない局では、`--setalt` が必要です。
- `--setpress` は、気圧計の基準を現在の標高に合わせます。

## 位置といっしょに送られるもの

コメント、名前、すべての値を合わせて100バイトまでです。入りきらないものは省かれます。

- `--aprscomment` は39バイトまで保存しますが、電波に乗るのは25バイトまでです([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。
- バッテリー、標高、隣接ノードの数は、値があればいつも送られます。
- そのほかの値と順番は `--posvalues` で選びます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。

```
--posvalues temp,hum,qnh
```

| キーワード | 値 |
| --- | --- |
| `temp`、`onewire` | 温度、2つ目のセンサー |
| `hum`、`press`、`qnh` | 湿度、現地気圧、海面気圧 |
| `baroalt` | 気圧から求めた標高 |
| `gasres`、`co2` | ガス抵抗、CO₂相当値 |
| `vbus`、`vcurrent` | INA226の電圧と電流 |
| `uvindex` | UVインデックス |
| `digital` | MCP23017の入力 |

`--posvalues none` は、選べる値をすべて省きます。`--posvalues off` は標準に戻します。Web画面のカード「Position frame and Sensor Data」に、バイト数の表示が付いたプレビューが出ます。

## トラックモード

トラックモードでは、ノードは動きと曲がり方に合わせて、LoRa-APRSの周波数433.775 MHzで送信します。国が `PL` のとき、ESP32ボードは434.855 MHzを使います。RAK4631、T114、T-Echo、Faketecは433.775 MHzのままです。国が `868` のときとLoRa32 V2.1では、LoRa-APRSがありません。位置はMeshComネットワークにだけ送られます。

- このビーコンは、この周波数のLoRa-APRSのiGateには受信できますが、MeshComのノードには受信できません。
- ビーコンにはパス `WIDE1-1` が付きます。そのため、一般的なLoRa-APRSのデジピーターが中継します([#1179](https://github.com/icssw-org/MeshCom-Firmware/pull/1179))。
- 自動で送る位置は60秒以上の間隔をあけます。移動中でも、ビーコンは1分に1回までです([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。
- 移動中は、約5分ごとに、普通の位置情報もMeshComネットワークに送られます([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))。ノードが止まっていれば、送信は30分ごとだけで、両方の経路に送ります。GPSが測位できていないとき、位置はMeshComネットワークにだけ送られます。
- APRSの周波数で送信している間、ノードにはMeshComが聞こえません。このモードは移動中だけ使ってください。
- ボタンでこのモードを終えたとき、GPSがオフになるのは、ボタンでトラックモードに入ったときにGPSがオンになった場合だけです([#1350](https://github.com/icssw-org/MeshCom-Firmware/pull/1350))。

`--gps autosymbol` は速度に合わせてAPRSのシンボルを選びます。`--gps fixsymbol` は設定したシンボルをそのまま使います。

## 地図に出ないのはなぜですか?

地図に出るのは、ノードに位置があり、その電波がゲートウェイに聞こえるとき、またはノード自身がゲートウェイのときだけです。

1. **位置はありますか?** `--pos` で確認します。位置が保存されておらず、GPSも測位できていないと、ノードは位置を送りません。
2. **送信されましたか?** `--sendpos` ですぐに送信できます。自動では、最初の位置は起動の約2分後に、そのあとは、止まっていれば30分ごとに送られます(`--postime` を使うときは違います。[GPS](#gps)を参照)。そのときGPSがまだ測位できていなければ、次に送るのはこの間隔が過ぎたあとになります。
3. **電波の届く範囲にゲートウェイはありますか?** 位置情報が中継されるのは最大2ホップまでです。自分のゲートウェイをオフにしていると、同じサーバーにつながった別のゲートウェイに聞こえたときだけ、地図に出ます。

1時間より長く報告のないノードは、MeshComの地図で薄く表示されます(2026年12月現在)。位置をおおまかにだけ見せたいときは、`--posprec` が役立ちます。[位置情報とトラックモード](../USER_MANUAL.md#位置情報とトラックモード)を見てください。

## グリニッジより西、赤道より南

[#1284](https://github.com/icssw-org/MeshCom-Firmware/pull/1284)より前は、これらの地域で、距離、方位、トラックのビーコンが間違っていました。この地域のノードは、バージョン4.41a.12.24以上にしてください。

---

← [ネットワーク、ゲートウェイ、リモート管理](05-network-and-gateway.md) · [ユーザーマニュアル](../USER_MANUAL.md) · [センサー、テレメトリー、気象](07-sensors-telemetry-weather.md) →
