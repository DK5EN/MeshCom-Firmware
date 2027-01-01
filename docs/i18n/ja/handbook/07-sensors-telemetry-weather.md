# センサー、テレメトリー、気象

[← ユーザーマニュアル](../USER_MANUAL.md) · [詳しい解説の一覧](README.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

[6章「センサーと追加機能」](../USER_MANUAL.md#6-センサーと追加機能)の詳しい解説です。

## センサーの接続

I²Cセンサーは、ボードのSDAとSCLのピンにつなぎます。さらにGNDと3.3 Vもつなぎます(センサーモジュールの電圧を確認してください)。

| ボード | SDA | SCL | ファームウェアにないもの |
| --- | --- | --- | --- |
| Heltec V3、Wireless Stick V3 | 41 | 42 | |
| Heltec V4 | 4 | 3 | INA226 |
| Heltec V2 (画面と同じピン) | 4 | 15 | |
| Heltec Wireless Tracker | 7 | 6 | |
| Wireless Paper | 41 | 42 | BME280、BMP280、BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| Vision Master E213 | 39 | 38 | BME280、BMP280、BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| Vision Master E290 | 39 | 38 | CCS811 |
| T-Beam (SX1278、SX1262、SX1268)、LoRa32 V2.1 | 21 | 22 | |
| T-Beam Supreme | 17 | 18 | |
| T-Beam 1W | 8 | 9 | |
| T3 S3 V1.3 | 18 | 17 | |
| T-Connect Pro | - | - | すべてのI²Cセンサー: このボードでは、ファームウェアがセンサーのバスを起動しません(2026年12月現在) |
| T-ETH-Elite | 17 | 18 | BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| T-Deck、T-Deck Plus | 18 | 8 | BMP390、AHT20、SHT21、INA226、CCS811 |
| T-Deck Pro | 13 | 14 | BME280、BMP280、BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| E22とESP32-S3 | 8 | 9 | |
| E22とESP32、ESP32 LoRa-APRS | 21 | 22 | |
| EoRa-S3-400TB | 38 | 39 | |
| RAK4631 (WisBlock I²C) | 13 | 14 | SHT21 |
| Faketec V4 | 36 (P1.04) | 11 (P0.11) | SHT21 |
| T-Echo | 26 | 27 | BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| T5 E-Paper | - | - | BME280、BMP280、BME680、BMP390、AHT20、SHT21、INA226、CCS811 |
| Heltec T114 | - | - | BME280、BMP280、BME680、BMP390、AHT20、SHT21、INA226、CCS811 |

RAK4631、Faketec、T-Echoでは、これはファームウェアでのピン番号です。ボードの印刷と同じとは限りません。0〜31はP0.00〜P0.31で、32からはP1.00以降です。

## センサーが見つからない

1. `--showi2c` で、センサーがバスで応答しているかどうかがわかります。応答がなければ、電源、SDA、SCLを確認します。
2. センサーをオンにします。コマンドは[ユーザーマニュアル](../USER_MANUAL.md#センサー)にあります。
3. `--wx` を入力すると、センサーの後ろに `found` か `error` が出ます。INA226だけは `on` か `off` です。オンにした直後の `off` は、見つからなかったという意味です。

| センサー | I²Cアドレス |
| --- | --- |
| BME280 | 0x76、`--bme on` のとき(T-Echoは0x77) |
| BMP280 | 0x77、`--bmp on` のとき |
| BME680 | 0x76または0x77 |
| BMP390 | 0x77 |
| AHT20 | 0x38 |
| INA226 | 0x40 |

- BME280かBMP280が、`--showi2c` には出るのに `error` になるときは、もう一方のアドレスにあります。その場合は、もう一方のコマンドを使ってください。`--bme on` は0x76を、`--bmp on` は0x77を探します(T-Echoではどちらも0x77)。センサーの種類はノードが自分で見分けます。
- BME680は、BME280やBMP280といっしょには使えません。先に `--bmx off`、次に `--680 on` を入力します。`--bmx off` はBMP390もオフにするので、あとで `--390 on` でオンに戻してください。
- BME680を使うときは、アドレス0x76と0x77のうち、応答するものが1つだけになるようにしてください。

## 測定値の見方

- センサーが故障すると、最後の正しい温度があと3分間は有効です。そのあと、画面、Web画面、`--weather` には、温度の代わりに `--` と出ます([#1440](https://github.com/icssw-org/MeshCom-Firmware/pull/1440))。湿度と気圧は、最後の値か0を表示し続けます。BMP280、BME280、BMP390、BME680がまったく応答しなくなったときは、古い温度も残り、送信され続けます。何時間も値が変わらないときは、センサーとケーブルを確認してください。
- 0.0 °Cは普通の測定値なので、そのまま送信されます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。
- `--tempoff in` はメインのセンサーを、`--tempoff out` は2つ目のセンサーを補正します。コンソールでは、小数点にピリオドを使ってください([#1201](https://github.com/icssw-org/MeshCom-Firmware/pull/1201))。

## 室内と屋外

メインのセンサー(BME280、DHT、AHT20など)は、室内の温度として扱われます。2つ目のセンサーは屋外の温度です。DS18B20またはSHT21がこれに当たります。SHT21だけをつないでいると、画面とWeb画面の温度は `--` になります。値は `--weather` の `TOUT` に出ます。メインのセンサーが屋外にあるときは、`--tempswap on` で位置ビーコンの2つの欄を入れかえられます([#1401](https://github.com/icssw-org/MeshCom-Firmware/pull/1401))。画面とテレメトリーは、これでは変わりません。

## 個々のセンサー

### DHT11とDHT22

```
--dht 22
--onewire gpio <Pin>
--onewire on
```

DHTとDS18B20は、T-Beam 1W、T3 S3、T-Connect Pro、T-Deck Pro、T114、T-Echo、Faketecでは使えません。

`--weather` の `ONEWIRE` の行で、`found`、`read error`、`probing`、`not found` の状態がわかります([#1316](https://github.com/icssw-org/MeshCom-Firmware/pull/1316))。[#1277](https://github.com/icssw-org/MeshCom-Firmware/pull/1277)によると、DHT22は実機では試していません。

**Heltec V3: 更新のあと、センサーが認識されなくなったときは?** v4.41aからv4.42a.01.01までのバージョンは、GPIO 19を拒否し、保存されていた19を0に戻します。新しいバージョンでは再び使えますが、ピンをもう一度入力する必要があります。それまでは次のようにします。

1. ノードの電源を切り、データ線をGPIO 4、5、6のいずれかに移します。
2. `--onewire gpio 4`、次に `--onewire on` を入力します。
3. 約1分後に `--weather` で確認します。DS18B20なら値が `TOUT` の行に、DHTなら `TEMP` と `HUM` に出ます。`DS18 (found)` だけでは、センサーがつながっている証明にはなりません。

DS18B20には3.3 Vを供給し、データ線と3.3 Vの間に4.7 kOhmの抵抗を入れてください。

### INA226

- Heltec V3、Wireless Stick、Wireless Trackerでは、[#1272](https://github.com/icssw-org/MeshCom-Firmware/pull/1272)から使えます。
- **アドレス:** v4.42a.01.01までのバージョンは、0x40しか調べません。モジュールが0x44などの別のアドレスにあるときは、アドレスピンA0とA1をGNDにつないでください。多くのモジュールには、そのためのはんだ付け用のパッドがあります。新しいバージョンは0x40〜0x4Fを検索します。
- `--showI2C` が知っているのはアドレスだけで、チップは知りません。0x44のモジュールは `SHT21` と表示されることがあります。
- `--shunt` と `--imax` は、互いに合っている必要があります。シャント抵抗×最大電流が81.9 mV以下になるようにします。`--imax` が大きすぎると拒否されます([#1328](https://github.com/icssw-org/MeshCom-Firmware/pull/1328))。
- 値が位置情報に入るのは、`--ina226 tx on` のときだけです([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。

### UVインデックスと風速計 (ESP32)

Vision Master E290とE213、Wireless Paper、T-Deck Pro、nRF52ボード(RAK4631、T114、T-Echo、Faketec)では使えません。

```
--uv on
--windpin <Pin>
--windcal 2.4
--wind on
```

LTR390はI²Cバスにつなぎます。風速計には、空きピンにつないだリードスイッチが必要です。`--windcal` は、1秒に1パルスのときの速度(km/h)です。どちらの機能も、追加された時点では実物のセンサーで試していません。使った結果を知らせてもらえると助かります([#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251))。

## ピンを安全に割り当てる

`--onewire gpio`、`--button gpio`、`--analog gpio`、`--windpin` は、ボードがすでに使っているピンを拒否します([#1281](https://github.com/icssw-org/MeshCom-Firmware/pull/1281))。ESP32の空きピンは、オン/オフできます。

```
--gpiocontrol on
--gpio list
--gpio 13 on
--gpio 13 release
```

## LoRaでのテレメトリー

5つまでの値を、APRSテレメトリーとして送れます。名前、単位、値は、同じ順番で対応します。3つの一覧がすべて設定されるまで、何も送信されません。`none` で一覧が消えます。

```
--parm Temp,Humidity,Batt
--unit degC,%,V
--values temp,hum,batt
--ptime 15
```

- 使える値: `press`、`hum`、`temp`、`onewire`、`gasres`、`co2`、`batt`、`proz`、`vbus`、`vcurrent`、`qnh`、`uvindex`、`wind`、`gust`。`uvindex`、`wind`、`gust` は、UVと風に対応したボードだけにあります(上を参照)。
- `--ptime` は5〜120分を受け付けます。
- ESP32ボードでは、最初の値が届くのは約4回分の間隔のあとです。`--ptime 15` なら約1時間後になります。それまでに、ノードは名前、単位、換算式を送ります。これは、値を20回送るたびにくり返されます。
- ゲートウェイは、テレメトリーをLoRaではなくサーバーに送ります。サーバーが応答しないときだけ、LoRaで送ります。v4.41a.12.24では、自分のネットワーク接続があるゲートウェイは、LoRaではまったく送りません。
- 3つの一覧とプレビューは、Web画面の「Telemetry over LoRa」でも使えます([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。
- `--parm` を設定すると、位置情報には測定値が入らなくなります。バッテリー、標高、隣接ノードの数、気象、INA226の値が省かれます。`--posparmkeep on` にすると、バッテリー、標高、隣接ノードの数は残ります([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。`--posvalues` で位置情報の値を自分で選んでいれば、この影響はありません。
- [#1251](https://github.com/icssw-org/MeshCom-Firmware/pull/1251)より前は、多くのノードが、設定したテレメトリーをまったく送っていませんでした。更新のあとは、その分の送信時間を使います。間隔を短くしすぎないでください。

## APRS-ISへの気象レポート (ESP32)

基本の設定は[ユーザーマニュアル](../USER_MANUAL.md#aprs-isの気象局-esp32)にあります。さらに、次のことができます。

- `--aprswxfields` で値を選びます。標準は `wind,gust,t:main,hum,b:qnh` です。`t:second` は2つ目のセンサー、`b:station` は現地気圧を使います。
- `--aprswxint` は5〜1440分を受け付けます。
- `--sendaprswx` はすぐに送信し、`--aprswx` は状態を表示します。
- 気象用のコールサイン(`--aprswxcall`。ノードのものとは別)、パスコード、WiFiのどれかがないとき、または測定値が1つも選ばれていないときは、ノードが理由を示して、オンにすることを拒否します([#1417](https://github.com/icssw-org/MeshCom-Firmware/pull/1417))。
- 詳細: [aprs_is_wx.md](../../../aprs_is_wx.md)

APRS-ISは公開のネットワークです。レポートの位置は世界中から見えます。`--posprec` で位置を丸められます。

## aprs.fiに値が出ない

aprs.fiにテレメトリーは出るのに気象が出ないときは、[APRS-ISへの気象レポート](#aprs-isへの気象レポート-esp32)が設定されていません。気象局として気象の値を報告するのは、`--aprswx on` だけです。

- いくつもの局で同時にテレメトリーが出ないときは、自分のノードが原因ではありません。履歴の抜けはそのまま残ります(2026年12月現在)。
- 自分の局だけ出ないとき: `--tel` はテレメトリーの設定(名前、単位、値、間隔)を表示します。測定値は表示しません。INA226の値が位置情報に入るのは、`--ina226 tx on` のときだけです。
- ほかの気象計の値は、[外部UDP](05-network-and-gateway.md#外部udp)で入力できます。

---

← [位置、GPS、トラックモード](06-position-gps-track.md) · [ユーザーマニュアル](../USER_MANUAL.md) · [デバイス、画面、省電力](08-devices-and-power-saving.md) →
