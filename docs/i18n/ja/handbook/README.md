# ユーザーマニュアルの詳しい解説

<!-- translation-note -->

[English](../../../handbook/README.md) · [Deutsch](../../../handbuch/README.md) · [Italiano](../../it/handbook/README.md) · [Français](../../fr/handbook/README.md) · [Polski](../../pl/handbook/README.md) · [Español](../../es/handbook/README.md) · [Português](../../pt/handbook/README.md) · [Ελληνικά](../../el/handbook/README.md) · **日本語**

> この翻訳は、英語の原文からAIで作成したもので、日本語を母語とする人の確認はまだ受けていません。内容に疑問があるときは、[英語版](../../../handbook/README.md)を正としてください。

<!-- /translation-note -->

[← ユーザーマニュアル](../USER_MANUAL.md) · 2026年12月31日現在 · ファームウェア4.41a (`dev`)

ユーザーマニュアルでは、設定と普段の使い方を説明しています。ここにある文書は、マージされたプルリクエスト(PR)の内容から、さらに詳しいことを補うものです。#1453のような番号は、そのPRへのリンクです。

| 文書 | 内容 | マニュアルの章 |
| --- | --- | --- |
| [ファームウェアを最新に保つ](01-firmware-update.md) | 365日の期限、Auto Update、エラーメッセージ、更新のあとに必要な作業 | [2](../USER_MANUAL.md#2-インストール) |
| [コンソール、時刻、設定](02-console-clock-settings.md) | 再起動、時刻の取得元、プライバシー、リセット | [3](../USER_MANUAL.md#3-初期設定) |
| [メッセージ、配信、ストアノード](03-messages-and-store-node.md) | 再送、文の長さ、送信待ち、メールボックス、ping | [4](../USER_MANUAL.md#4-運用) |
| [無線、メッシュ、隣接ノード](04-radio-and-mesh.md) | 中継、ビーコン、隣接ノード、送信出力、スペクトラム | [4](../USER_MANUAL.md#4-運用) |
| [ネットワーク、ゲートウェイ、リモート管理](05-network-and-gateway.md) | サーバーの停止、ネットワークモード、Web画面、AppLink、UDP、KISS、リモート管理 | [5](../USER_MANUAL.md#5-ネットワークゲートウェイhamnet) |
| [位置、GPS、トラックモード](06-position-gps-track.md) | GPS、標高、ビーコンの内容、トラック | [4](../USER_MANUAL.md#位置情報とトラックモード) |
| [センサー、テレメトリー、気象](07-sensors-telemetry-weather.md) | 個々のセンサー、ピン、テレメトリー、APRS-IS | [6](../USER_MANUAL.md#6-センサーと追加機能) |
| [デバイス、画面、省電力](08-devices-and-power-saving.md) | 消費電力、バッテリー、T114、T-Deck、地図、ブザー、LED | [4と6](../USER_MANUAL.md#バッテリーと省電力) |

[#1464](https://github.com/icssw-org/MeshCom-Firmware/pull/1464)までの完了したPRを調べました。古いPRの多くには説明がなく、参考にできませんでした。PRどうしの内容が食い違うところでは、`dev` ブランチのコード(コミット `c009a43`)を正としています。これらの文書のために、実機で試したものはありません。
