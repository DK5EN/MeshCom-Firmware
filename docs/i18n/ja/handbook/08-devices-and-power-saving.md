# デバイス、画面、省電力

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[本体のボタン](../USER_MANUAL.md#本体のボタン)、[バッテリーと省電力](../USER_MANUAL.md#バッテリーと省電力)、[ブザー](../USER_MANUAL.md#ブザー)の節の詳しい解説です。

## 省電力

[#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)から、電力を使う機能ごとに専用のスイッチがあります。設定は再起動のあとも有効です。

| コマンド | はたらき |
| --- | --- |
| `--wifi off` | WiFiをオフ。Web画面とゲートウェイもいっしょに止まる |
| `--ble off` | Bluetoothをオフ。再起動のたびに5分間は動く |
| `--gps off` | GPSをオフ |
| `--display off` | 画面をオフ。暗くするだけではない |
| `--msgwake off` | メッセージが届いても画面をつけない |
| `--lowpower on` | プロセッサーを80 MHzにする(ESP32。T-DeckとT-Deck Plusは除く) |

- 接続する手段がなくなるときは、ノードが確認を求めます。たとえば `--ble off confirm` です。
- Heltec V3、Wireless Stick V3、Wireless Paper、T-Beam (Supremeと1Wは除く)、LoRa32 V2.1、E22-S3は、`--lowpower on` にすると、パケットの合間にスリープもします。そのためにはWiFiとGPSがオフでなければなりません。古いESP32ではBluetoothもオフにします。アプリが接続しているとき、風速計やSoftSer機器を使っているときも、スリープしません。いま何がスリープを止めているかは `--lowpower` でわかります。
- RAK4631、T114、T-Echo、Faketecは、自動でスリープします。これらのボードでは、`--lowpower` は何もしません。

バッテリーで動く中継ノードの例(Heltec V3など):

```
--gps off
--display off
--msgwake off
--wifi off
--lowpower on
```

## バッテリー

- **表示が違う:** 電圧が違うときは `--batt factor`、パーセントだけが違うときは `--maxv` で直します。
- `--batt factor` が使えるのは、E22、ESP32 LoRa-APRSとE22、EoRa-S3、T3 S3、LoRa32 V2.1、E213、Wireless Paper、T-Beam 1W、T-Deck、T-Deck Plusです。ほかのボードでは使えません。新しい係数 = 古い係数 × テスターで測った電圧 ÷ 表示された電圧です。古い係数は `--info` の `BATTERY PIN` の行に出ます。T-Beam 1Wでは、過放電の保護と出力の制限もこの係数で決まります。必ず電圧を測ってから変えてください。
- `--maxv` は100 %のときの電圧です。2セルのT-Beam 1Wでは8.1 Vです。バッテリーの代わりにいつも「USB」と出るときは、`--maxv 8.1` を設定してください([#1152](https://github.com/icssw-org/MeshCom-Firmware/pull/1152))。
- T-BeamとT-Beam Supreme (1Wは除く)では、バッテリーが充電中か、満充電か、放電中かがわかります。T-Beam v1.1は電流も測ります([#1250](https://github.com/icssw-org/MeshCom-Firmware/pull/1250))。
- バッテリーが検出されないと、ノードは残量を送りません([#1115](https://github.com/icssw-org/MeshCom-Firmware/pull/1115))。
- **T-Beam 1W:** 出荷時の設定では、バッテリーが6.9 Vを下回ったまま60秒たつと、ディープスリープに入ります。ただし、起動してから一度は7.2 V以上が測定されていることが条件です。10分ごとに確認し、7.2 V以上になるとまた起動します。`--lowbattsleep off` でこの機能がオフになります。

## ディープスリープ

`--deepsleep` は、無線、画面、Bluetoothをオフにします。ボードによっては、ボタンの長押しでもできます。[本体のボタン](../USER_MANUAL.md#本体のボタン)を見てください。ノードは自分では目を覚まさないので、ボタンかリセットを押してください。T-Beamは、3秒間押すとディープスリープに入ります([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。

## ソーラー運用

ソーラーのノードには、画面、GPS、EthernetモジュールのないRAK4631がいちばん向いています。何も設定しなくても、パケットの合間にスリープします(T114、T-Echo、Faketecも同じです)。

- ESP32ボードなら、[パケットの合間にスリープ](#省電力)できるものを選んでください。
- T-Beam 1Wは向いていません。受信だけで、7.2 Vで約250 mAを使いました(2026年12月現在)。
- バッテリーとパネルの大きさは、晴れた1日ではなく、暗い日が何日か続くことを考えて決めてください。このファームウェアを使ったノード全体の消費電力は、まだすべては測定していません。
- リチウムセルは0 °Cより低い温度で充電してはいけません。低温では充電を止める充電コントローラーを使うか、0 °Cより低い温度での充電をデータシートではっきり認めているセルを使ってください。
- 設置する前に考えておいてください。nRF52ボードは、設置場所でUSBかBluetoothを使ってしか更新できません。[無線によるリモート管理](05-network-and-gateway.md#無線によるリモート管理)も見てください。

## 電源

バッテリーコネクターのバッテリーとUSBケーブルは、同時につないでもかまいません。バッテリーはこの状態で充電されます。それ以外の組み合わせでは、電源は必ず1つだけつないでください。

- **5Vピン** (LoRa32 V2.1やHeltec V3など): ここから5 Vを入れられますが、USBケーブルをつないでいる間は絶対に入れないでください。LoRa32 V2.1 (T3 V1.6)では、先にバッテリーも外してください。外さないと、5 Vがそのままセルにかかることがあります。3V3ピンは、センサー用の出力です。
- **バッテリー動作のときだけ再起動する**なら、電源が原因と考えられます。別のバッテリーを試し、コネクターとケーブルを確認し、`--txpower 10` などで試しに送信出力を下げてください。ESP32ボードでは、`--info` に前回の再起動の理由(`RESET_REASON`)が出ます。`BROWNOUT` は電圧不足の意味です。バッテリーで動かしているときは、[ネットコンソール](05-network-and-gateway.md#ネットコンソール)で確認できます。
- 電源が切れても設定は残ります。電源が完全に切れたあとは、電源が戻るとノードが自分で起動します。

## Heltec T114

| クリック | ページ |
| --- | --- |
| 1回目 | 未読のダイレクトメッセージ(あれば) |
| そのあと | メッセージ、状態、衛星の配置図付きのGPS、最近聞こえた位置、気象 |

- 最後の6件のダイレクトメッセージが残ります。状態の行の `DM2` は、未読が2件という意味です([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352))。
- 最近の8件の位置の一覧には、距離と、送られていれば測定値も出ます([#1322](https://github.com/icssw-org/MeshCom-Firmware/pull/1322))。
- `--theme dark` で暗い表示に切りかわります([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。
- `--display off` で、画面はすぐに消えます。ボタンかメッセージで30秒間つき、最後の15秒は暗めになります([#1352](https://github.com/icssw-org/MeshCom-Firmware/pull/1352))。
- [#1392](https://github.com/icssw-org/MeshCom-Firmware/pull/1392)から、オフにした画面は本当にスリープします。
- 圧電ブザーを後から付ける方法: [t114-beeper.md](../../../t114-beeper.md)

## T-DeckとT-Deck Plus

| キー | 機能 |
| --- | --- |
| SYM+K | キーボードロック |
| SYM+B | 明るさ |
| SYM+M | 音のオン/オフ |
| SYM+L | 常時点灯のオン/オフ |
| SYM+I、SYM+O | 地図の拡大、縮小 |

これらのキーは、メッセージを書いているときとSetupタブを除いて、どのタブでも使えます。T-Deck Proでは、キーボードロックがALT+K、ライトがALT+Lです。

- **画面:** 常時点灯がオンでなければ、30秒後に自然に消えます。画面の上にある目のアイコンで常時点灯を、その隣のキーボードのアイコンでキーボードのライトを切りかえます。
- **メッセージ:** チャットのタブごとに、次の再起動まで50件まで残ります。
- **返信:** メッセージの横の矢印↵で、送信者があて先に入ります([#1214](https://github.com/icssw-org/MeshCom-Firmware/pull/1214))。ダイレクトメッセージでも同じです。メッセージの見出し行にある送信者をタップしても同じです。
- **SDカード:** 電源を入れる前に差し込んでください。検出されるのは起動時だけです。起動メッセージに `SDCard: OK` または `ERROR` と出ます。Setupタブの「to SD」ボタンでカードに保存されるのは位置の一覧で、メッセージではありません。
- **自分で用意した音:** MP3ファイルをSDカードに入れ、Setupタブの「Starttone」と「Msg.Tone」にパスを入力します(先頭の `/` と `.mp3` はノードが付けます)。ファイルかカードがなければ、モールス符号が鳴ります。
- **設定の保存:** スイッチはすぐに有効になります。文字を入力した欄は「Save Setting」を押すと有効になります。コールサイン、国、ネットワークを変えたら、自分で再起動してください(`--reboot`)。
- **見た目:** `--theme auto|dark|light`、`--chatfont s|m|l`、明るさは、Setupタブにもあります([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))。`--bl auto on` は、太陽の位置に合わせて切りかえます。
- **WiFiとBluetoothの記号:** 白 = 接続中、黄 = オンだが接続なし、灰色 = オフ([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))。
- **配信状況:** メッセージの吹き出しに、ほかのノードに聞こえたら✓、受信確認があれば✓✓ ([Web画面](../USER_MANUAL.md#web画面での配信状況)では☑)、受信確認がなければ✗、ストアノードが預かっていれば封筒が出ます([#1208](https://github.com/icssw-org/MeshCom-Firmware/pull/1208))。

### SDカードのオフライン地図

地図は、OpenStreetMap方式のタイルでできています(PNG、256 × 256ピクセル、ズーム0〜20。あるズームのフォルダーだけが使われます)。`/maps/` の下の各フォルダーが、選べる地図になります。5つまでです([#1087](https://github.com/icssw-org/MeshCom-Firmware/pull/1087))。

```
/maps/Europe/8/133/86.png
```

できあいのタイルは、プロジェクト[meshtastic/device-ui](https://github.com/meshtastic/device-ui)の `atlas.zip` にあります(世界地図、ズーム4〜6)。展開して、フォルダー `maps` をカードのいちばん上の階層にコピーし、`/maps/atlas/` となるようにしてください。地図は、自分の位置を中心に開きます([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440))。

## 電子ペーパーボード

- `--rotate 0|90|180|270` は、E290、E213、Wireless Paperの画面を回転します([#1034](https://github.com/icssw-org/MeshCom-Firmware/pull/1034))。バージョン4.41a.12.24より後では、T-Beam (SX1278、SX1262、SX1268)、T-Beam Supreme、T3 S3も加わりました([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))。
- **E290** では、9件までのメッセージを順に表示でき([#1240](https://github.com/icssw-org/MeshCom-Firmware/pull/1240))、BOOTボタンで気象ページが出ます([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386))。
- どのE290のビルドが合うかは、[対応ハードウェア](../USER_MANUAL.md#対応ハードウェア)の表にあります。画面に残像が出るときは、ビルドが間違っていると考えられます。

## OLEDボード

送信のあと、画面に、自分のメッセージのあて先、本文、状態が出ます。状態は `sent`、`held`、`heard`、`ACK`、`failed` のどれかです。RAK4631にはこの表示がありません([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454))。

- `--contrast 1` から `255` で、コントラストを設定します。
- 画面のフォントにない文字は置きかえられます。たとえばポーランド語の文字は、画面によってはアクセントなしで表示されます。これはほかの種類の画面でも同じです。

## ブザーとアラーム

ブザーは、出荷時にはオフです。ESP32ボードでは、先に `--beep pin <GPIO>`、次に `--beep on` を設定します。T114では `--beep on` だけで済みます。T-DeckとT-Deck Plusには専用の音があります(`--mute on` で消音)。RAK4631、T-Echo、Faketecにはブザーがありません([#1386](https://github.com/icssw-org/MeshCom-Firmware/pull/1386)、[#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454))。

| コマンド | はたらき |
| --- | --- |
| `--beep dm on/off` | ダイレクトメッセージの音 |
| `--beep group on/off` | グループメッセージの音 |
| `--beep melody dm 0..3` | メロディー。`group` と `alarm` も同じように設定 |
| `--beep test 0..3` | メロディーを試しに聞く |
| `--beep alarm on` | アラームをくり返す。ダイレクトメッセージまたは緊急グループで鳴る |
| `--beep emgrp <group>` | 緊急グループ |
| `--beep time 10..3600` | アラームの長さ(秒) |

## LED

- `--board led on` は2秒ごとに点滅、`steady` は点灯したまま、`off` は消灯です([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281))。
- T-BeamとT-Beam Supreme (1Wは除く): `--charge led off` は充電LEDをずっと消します。`on` は充電に合わせて光ります([#1196](https://github.com/icssw-org/MeshCom-Firmware/pull/1196))。

## 個々のボードについて

PRによると、次の機能は実機で試していません。使った結果は[issue](https://github.com/icssw-org/MeshCom-Firmware/issues)で知らせてください。

- Heltec V4: GPSコネクター([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- Heltec V4.3: アンプの切りかえ([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- T-Deck Pro: キーボード、タッチ、衛星の配置図([#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277))
- T-ETH-Elite: Ethernetの修正([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))
- EoRa-S3-400TB: 動作します。ただし、1枚のテスト用ボードで、長いパケットが壊れて届きました([#1462](https://github.com/icssw-org/MeshCom-Firmware/pull/1462))

---

← [センサー、テレメトリー、気象](07-sensors-telemetry-weather.md) · [ユーザーマニュアル](../USER_MANUAL.md)
