# コンソール、時刻、設定

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[3章「初期設定」](../USER_MANUAL.md#3-初期設定)の詳しい解説です。

## コンソールの動作

- **自動の再起動:** `--setcall`、`--setctry`、`--setnet` のあと、ノードは5〜15秒後に自分で再起動します。`--setssid` と `--setpwd` のあとに再起動するのは、ネットワーク名とパスワードの両方が設定されているか、両方とも空のときだけです。暗号化なしのWiFiでは `--reboot` を入力してください。`--setcall` と `--setnet` では、再起動の予告は出ません。T-DeckとT-Deck Plusは自分では再起動しないので、`--reboot` を入力してください。`--info` には `REBOOT pending in N s` と出ます。何行も続けて貼り付けると、何度か再起動することがありますが、再起動をくり返す故障ではありません([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399))。
- **失われたコマンド:** ノードがちょうどLoRaで送信しているとき、USBコンソールからのコマンドは失われます。メッセージは `command dropped while LoRa was transmitting` です。このときは、コマンドをもう一度入力してください([#1399](https://github.com/icssw-org/MeshCom-Firmware/pull/1399))。
- **正しくない値**は、理由を示して拒否されます。アプリでも同じです。前の値はそのまま残ります([#1404](https://github.com/icssw-org/MeshCom-Firmware/pull/1404)、[#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))。
- **長い横線になった `--`:** スマートフォンのキーボードは、2つのハイフンを1本の長い横線に変えることがよくあります。行の先頭なら、ファームウェアが見分けます([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。
- **USBコンソールを開くと**、ボードによっては再起動します。たとえばHeltec V3です。
- **自分からの送信:** `--sendpos`、`--sendtele`、`--sendtrack`、`--sendhey` で送信できるのは、30秒に1回までです([#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))。

## コールサイン

- コールサインは、入力したとおりに保存されます。SSIDの先頭のゼロは取り除かれます。`-01` は `-1` になり、`-0` は完全に取り除かれます([#1149](https://github.com/icssw-org/MeshCom-Firmware/pull/1149))。ノードごとに別のSSIDが必要です。例: `-1`
- 同じコールサインをもう一度設定しても、再起動はしません([#1165](https://github.com/icssw-org/MeshCom-Firmware/pull/1165))。
- `SV/OE0XXX` のように、前に国のプリフィックスが付いたコールサインは拒否されます([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。

## 国

- [#1349](https://github.com/icssw-org/MeshCom-Firmware/pull/1349)から、`EU` は `EU8` として扱われます。そのため、プリアンブルの長さは32シンボルではなく8シンボルになります。周波数、帯域幅、拡散率、コーディングレートは変わりません。
- `868` と `MAN` では、ファームウェアがバンドの端までの間隔を検査します。値を拒否するときは、その間隔も表示します([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。

## 時刻

ノードはいくつかの取得元から時刻を得ます。より正確なものが優先されます。

1. 有効な位置が得られているGPS
2. ネットワーク経由のNTP
3. アプリ、リアルタイムクロックのチップ
4. 無線で届く、ほかのノードの時刻ビーコン `{CET}`

- **時刻ビーコン**では、ゲートウェイの間で時刻が少し違っていても、時刻が後ろに戻ることはなくなりました。10分を超えて先に進むには、一致するビーコンが2つ必要です([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316)、[#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453))。
- **自分のNTPサーバー:** `--setownntp <IP>` で設定します。たとえばHAMNETで使います。
- **タイムゾーン:** `--settz` は夏時間と冬時間を自動で切りかえます。`--utcoff` は固定の時差を設定し、この切りかえルールを消します([#1207](https://github.com/icssw-org/MeshCom-Firmware/pull/1207))。アプリによっては、時刻を合わせるときに `--utcoff` を送ります。夏や冬に時刻が1時間ずれたら、まずここを確認してください。

## パスワードとプライバシー

- `--info` と `--dumpsettings` では、パスワードは伏せ字で表示されます([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。Web画面で書き出した設定ファイルには、平文で入ります。
- `--posprec 0.01`、`0.1`、`1`、`10` は、自分の位置をその角度(分)の単位に丸めます。ビーコン、トラック、APRS-ISの気象に適用されます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。角度の1分は、南北方向で約1.9 kmです。

## 設定の保存と移行

**Web画面で、ほとんどの設定をファイルに保存し、また読み込めます。** ESP32ボードと、Ethernet付きのRAK4631で使えます。

1. 「Setup」ページで、カード「Config backup / restore」を開きます。
2. 保存: 「download」を押すと、ファイル `meshcom-<callsign>.json` がダウンロードされます。
3. 復元: ファイルを選び、「restore」を押して確定します。ノードはファイルを検査し、自分の設定を置きかえて再起動します。

- このファイルには、WiFi、Web画面、ノードのパスワードと、Bluetoothコードが平文で入っています。大切に保管し、人に渡さないでください。
- **ファイルに入らないもの**があります。消去したあとは設定し直してください。ストアノード(`--store…`)、ブロックの一覧、ブザー(`--beep…`)、DHTの種類、UVセンサーと風速センサー、APRS-ISの気象局とそのパスコード、`--gpiocontrol`、`--lowbattsleep`、`--lowpower`、`--wifi`、`--ble`、T-Deckの画面と音です。これらの値は先にメモしておいてください。
- **2台目のノードに移すとき:** ファイルには、コールサイン、名前、位置、固定IPアドレスも入っています。2台目に専用のコールサイン(`--setcall`)と、必要なら専用のアドレスを設定するまで、1台目の電源は切っておいてください。そのあと、名前、位置、`--setudpcall` で設定したコールサイン(サーバーに対して使うもの)も直してください。
- 同じボードで同じファームウェアどうしの移行がいちばん確実です。ファイルの構造がファームウェアと合わないとき、または値がボードに合わないときは、ノードが拒否します。
- T114、T-Echo、Faketec、EthernetなしのRAK4631にはWeb画面がありません。設定をメモしておいてください。

## すべてを消去する

[#1453](https://github.com/icssw-org/MeshCom-Firmware/pull/1453)から、`--cleanflash` は、WiFiの情報とパスワードも含めて、本当にすべての設定を消します。残るのはメッセージのカウンターだけです。そのあとは、[3章](../USER_MANUAL.md#基本設定)から設定をやり直します。

---

← [ファームウェアを最新に保つ](01-firmware-update.md) · [ユーザーマニュアル](../USER_MANUAL.md) · [メッセージ、配信、ストアノード](03-messages-and-store-node.md) →
