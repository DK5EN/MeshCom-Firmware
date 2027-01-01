# ファームウェアを最新に保つ

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[2章「インストール」](../USER_MANUAL.md#2-インストール)の詳しい解説です。

## ファームウェアは365日で期限が切れます

> ⚠️ ビルド日から365日たつと、ノードは送信も受信もしなくなります。更新すると、この期間は最初から数え直しになります。

期限の30日前から、画面、Web画面、`--info` でお知らせが出ます。これは、忘れられたノードが古いファームウェアのまま、無人で電波を出し続けないようにするためです([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440))。無人のノードは、年に一度の更新を予定に入れておいてください。

## どの方法を選びますか?

| 方法 | ボード | 使うとき |
| --- | --- | --- |
| USBでWebフラッシャー | ESP32 | 最初のインストール、新しいブートローダーや新しいSafebootが必要なとき |
| Auto Update | インターネットにつながるESP32 | 離れた場所からの普通の更新 |
| OTAページ (Safeboot) | ESP32 | 自分で用意したファームウェアファイル、インターネットのないネットワーク |
| USBでUF2ファイル | RAK4631、T114、T-Echo、Faketec | すべての更新 |

RAK4631、T114、T-Echo、Faketecは、設置場所でしか更新できません。USBか、Nordic DFUアプリを使ってBluetoothで行います。メッシュ経由ではできません。

## 消去せずに更新する

**Webフラッシャーで更新するときは、消去(Erase)をしないでください。消去しなければ設定が残ります。** Auto UpdateとOTAページは何も消去しません。

消去が必要なのは、前に別のファームウェアがボードに入っていたとき、Safebootのないとても古いメモリー配置のままのとき、設定が使えなくなったときだけです。そのあと、ノードをもう一度設定してください。

## 前のバージョンに戻す

前のバージョンに戻せます。[リリースページ](https://github.com/icssw-org/MeshCom-Firmware/releases)の古いファイルを、Webフラッシャー、OTAページ、またはUF2ファイルでインストールしてください。Auto Updateで選べるのは、新しいバージョンだけです。古いバージョンは設定を引き継げないことがあるので、先に[設定を保存](02-console-clock-settings.md#設定の保存と移行)してください。

## 書き込みのあと、画面が暗いまま、または反応がない

たいていは、正しいファイルでもう一度書き込めば直ります。次の順に確認してください。

1. **ESP32では、数分待ちます。** ノードがSafebootにいるのかもしれません。ファームウェアが壊れていなければ、アップロードがないまま3分たつと、元のファームウェアがまた起動します。だめなら、[OTAページ](../USER_MANUAL.md#ネットワーク経由の更新-esp32)でもう一度アップロードします。
2. **USBで書き込んだあと**は、リセットボタンを1回押します。BOOTボタンは押さないでください。
3. **ファイルを確認します:** ボードと無線チップは合っていますか? T-Beamでは、SX1278、SX1262、SX1268でファイルが別々です。E290では、[2種類の画面](../USER_MANUAL.md#対応ハードウェア)でファイルが違います。確認したら、USBでWebフラッシャーを使い、Eraseなしでもう一度書き込みます。
4. **T-Beam 1W** で、更新のあとに更新用のアクセスポイントしか出ないとき(名前はコールサイン、コールサインがなければ `MeshCom-OTA`)は、一度Webフラッシャーで書き込みます。[エラーメッセージ](#エラーメッセージ)の `bootloader_dio` を見てください。
5. **RAK4631:** モジュールのボタンを2回続けて押し、[UF2ファイルをもう一度コピー](../USER_MANUAL.md#rak4631t114t-echofaketec-uf2ファイル)します。

それでも直らないときは、USBコンソール(115200ボー)のログをテキストファイルに保存して、[不具合を報告](../USER_MANUAL.md#8-トラブルシューティング)してください。

## Auto Update (ESP32)

ノードは1日に1回ほど、GitHubの最新リリースを調べて知らせます。インストールは、指示したときだけ行います([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238))。Infoページのボタンで、確認、ダウンロード、再起動まで順に進められます。コンソールのコマンドは[ユーザーマニュアル](../USER_MANUAL.md#リリースチャンネルからの更新-esp32)にあります。

- イメージは、インストールの前にSHA-256とCRCで検査されます。
- `--autoupdate auto` はロックされています。コマンド `--autoupdate delay`、`day`、`time` は予定を保存しますが、`notify` モードでは何も起こりません。
- 更新の間、多くのボードではBluetoothが止まります。アプリはそのあとで接続し直します([#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403))。

### エラーメッセージ

| メッセージ | 原因 | 対処 |
| --- | --- | --- |
| `No connection to GitHub [tls -9984]` | GitHubが2026年12月26日に認証局を変えました。[#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)より前のファームウェアは、新しい認証局を知りません | 一度WebフラッシャーかOTAページを使います。再起動では直りません |
| `Not enough free memory` | 内部メモリーが足りません。おもに、音を使うT-Deckと、PSRAMのないESP32で起こります | [#1403](https://github.com/icssw-org/MeshCom-Firmware/pull/1403)を含むファームウェアをインストールします |
| `safeboot_too_old` | フラッシュのSafebootが古すぎます | Webフラッシャー |
| `bootloader_dio` | 古いブートローダーのESP32-S3です | Webフラッシャー |

最初のメッセージが出るのは、おもにPSRAMのないボード、たとえばHeltec V3とT-Beamです。リリース `v4.41a.12.24` には、この修正はまだ入っていません。

## SafebootのOTAページ (ESP32)

Safebootは、更新を受け付けるだけの小さなファームウェアです。

- チップが違うファイルは拒否され、ノードはSafebootのまま待ちます([#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349))。チップが同じでボードが違うときは、この検査ではわかりません。ファイル名は自分で確認してください。
- Safebootは、`.bin` のほかに、リリースにある圧縮された `.autoupdate` ファイルも受け付けます([#1238](https://github.com/icssw-org/MeshCom-Firmware/pull/1238))。
- 電子ペーパーボードは、[#1405](https://github.com/icssw-org/MeshCom-Firmware/pull/1405)から、また更新画面に入れるようになりました。それより前は、ノードが普通のファームウェアに戻って起動してしまいます。その場合はWebフラッシャーしか使えません。
- これらの機能はSafeboot自身のものです。ネットワーク経由の更新で新しくなるのはファームウェアだけで、Safebootは変わりません。新しいSafebootは、Webフラッシャーか `esptool` でしかノードに入れられません。

`--id` でボード名とビルド名がわかります。これで、合うファイルもわかります。

## ボードごとのブートローダーとパーティションテーブル

[#1442](https://github.com/icssw-org/MeshCom-Firmware/pull/1442)から、T-Deck、T-Deck Plus、T-Deck Pro、T-Connect Pro、T-ETH-Eliteには、専用のブートローダーとパーティションテーブルがあります。`bootloader-s3-16.bin` と `partitions-16MB.bin` です。`esptool` ですべてを書き込むときは、共通のファイルの代わりにこれらを使ってください。アドレスは同じです(ブートローダーは `0x0000`、パーティションテーブルは `0x8000`)。LilyGo T3 S3 V1.3とEoRa-S3-400TBには、`bootloader-s3-4.bin` と共通の `partitions.bin` が必要です。そのほかのESP32-S3ボードは、フラッシュがもっと大きくても、`bootloader-s3.bin` と `partitions.bin` を使います。Webフラッシャーのあと、T-Deckの最初の起動にはかなり時間がかかります。

## 更新のあとに設定し直すもの

ここに挙げたどのバージョンでも、設定は残ります。ただし、前のバージョンによっては次の例外があります。

| 対象 | 更新のあとにすること | 理由 |
| --- | --- | --- |
| SX127xのT-BeamとLoRa32 V2.1で、2026年12月25日の `v4.41a.12.24` の最初のビルドを動かしたもの(このリリースは、同じ日に同じ番号で作り直されました) | 必要なら `--txpower 20` ([送信出力](04-radio-and-mesh.md)を参照) | このビルドは出力を17 dBmに制限し、その値を保存しました。現在のビルドでは、また20 dBmが使えます([#1454](https://github.com/icssw-org/MeshCom-Firmware/pull/1454)) |
| INA226を意図してオフにしている | `--ina226 off` をもう一度設定 | 今回の更新から、この設定が再起動のあとも残るようになりました([#1460](https://github.com/icssw-org/MeshCom-Firmware/pull/1460)) |
| 位置情報に入れるINA226の値 | `--ina226 tx on` | 標準がオフになりました([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| 海抜0メートルにあるGPSなしの局 | `--setalt 0` | 保存されている0は「未設定」と見なされます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417)) |
| `--lowpower on` のHeltec V3とRAK4631 | 必要ならWiFi、GPS、画面を1つずつオフにする | `--lowpower` は、もうこれらをいっしょにオフにしません([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)) |
| 補正値を設定したDHT11、DHT22、LPS22 | `--tempoff in` を確認 | 保存されている補正値が有効になりました([#1419](https://github.com/icssw-org/MeshCom-Firmware/pull/1419)) |

大きな更新の前には、[設定を保存](02-console-clock-settings.md#設定の保存と移行)してください。

---

[ユーザーマニュアル](../USER_MANUAL.md) · [コンソール、時刻、設定](02-console-clock-settings.md) →
