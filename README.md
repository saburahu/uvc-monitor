# UVC Monitor

[English](README.en.md) · Apple Silicon · Intel x86_64 · Windows x64 · [MIT](LICENSE)

## Windows x64 · v0.1.6

[操作・ビルド手順](windows/README.md) · [Windows 試験記録](windows/TESTS.md)

[UVC-Monitor-Windows-x64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/UVC-Monitor-Windows-x64.zip) · [SHA256SUMS-Windows-x64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/SHA256SUMS-Windows-x64)

Windows 10/11 x64 向け。Media Foundation が必要です。未署名です。ZIP を展開し UVCMonitor.exe を起動します。合成テストは「開始」、実機は映像を選び「形式取得」後に形式と音声を確認して「開始」を押します。Ctrl+Enter で開始・停止、Ctrl+I でパネル切替、Ctrl+S で原寸 PNG、F11 で全画面です。

## macOS 版

ゲーム機などのHDMI映像を、USBキャプチャー経由でMacに表示するモニターアプリです。映像と音声を個別に選べて、全画面でのプレイ中にも原寸のPNGを保存できます。操作画面は日本語です。

![合成テストモードのカラーバーと操作パネル](Assets/SyntheticPreview.png)

## ダウンロード · [v0.1.6](https://github.com/saburahu/uvc-monitor/releases/tag/v0.1.6)

| Mac | 対象OS | ZIP | SHA-256 |
| --- | --- | --- | --- |
| Apple Silicon | macOS 14以降 | [arm64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/UVC-Monitor-arm64.zip) | [SHA256SUMS](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/SHA256SUMS) |
| Intel | macOS 12 Monterey以降 | [x86_64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/UVC-Monitor-x86_64.zip) | [SHA256SUMS-x86_64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.6/SHA256SUMS-x86_64) |

Intel版は同じ0.1.6に後から追加した互換ビルドです。署名・アーキテクチャ・最低OSを確認済みです。Intel実機およびmacOS 12での起動とキャプチャーは未確認です。既存のタグはApple Silicon版公開時のままです。Intel版のソースはリリース本文のリンクを参照してください。

## インストール

Macと、macOSが認識するUSB映像入力（UVC）が必要です。合成テストは機器なしで使えます。アプリに追加ドライバ、外部パッケージ、開発者登録は不要です。

**ソースからビルドする場合**は、新しいXcode Command Line ToolsとmacOS SDKを用意し、ソースのルートで次を実行します。

```sh
./build.sh
# Apple Silicon
open "dist/UVC Monitor.app"
# Intelでは代わりに open "dist/intel/UVC Monitor.app"
```

Intel向けはIntel用Swift互換ライブラリを含むXcodeを推奨します。Apple Siliconからも `./build.sh x86_64` で作成し、`./Tests/run.sh x86_64 --verify-only` で起動せず検証できます。

**配布版を使う場合**は表の同じ行の2点を同じフォルダに置き、Apple Siliconなら `shasum -a 256 -c SHA256SUMS`、Intelなら `shasum -a 256 -c SHA256SUMS-x86_64` を実行します。OKを確認後にZIPを展開し、アプリを「アプリケーション」に移動します。アドホック署名で未公証のため、ダウンロード版の起動がブロックされる場合はソースからビルドしてください。

## 最初の使い方

1. 起動時は停止状態です。「映像」で「合成テスト」を選んで「開始」を押すと、無音のカラーバーが表示されます。
2. 実機では、停止中に「映像」「形式」「音声」を確認して「開始」を押します。USB映像にはカメラ、音声にはマイクの許可が必要です。音声が不要なら「なし」を選びます。
3. 音声はMacの既定出力に流れます。スライダーと消音はアプリ内だけに作用します。マイクを選ぶ場合はハウリングに注意してください。
4. 入力を変更するときは停止します。前回の選択を優先し、音声が未設定なら、macOSが同一機器に関連付けたUSB音声が1件のときだけ候補にします。

| 操作 | 方法 |
| --- | --- |
| 開始・停止 | ⌘Return |
| 操作パネルを隠す・戻す | ⌘I または映像をダブルクリック |
| 全画面 | 「全画面」またはウィンドウ左上の緑のボタン |
| 縦横比 | パネルか「モニター」メニューで入力のまま・16:9・4:3を選択 |
| PNG保存 | ⌘S または「PNG保存」。押した時点の最新フレームを確保 |

縦横比の指定は映像全体を伸縮し、余白を黒で表示します。PNGには表示上の伸縮・余白・操作パネルは含まれません。受信サンプルの寸法で8ビットsRGBに変換します。HDRや元のメタデータは保持しません。

## 設定と実測の見方

| 表示 | 意味 |
| --- | --- |
| 設定 | 選択した形式番号、解像度、ピクセル形式、fps |
| 機器 | 開始後にAVFoundationから読み戻した形式とフレーム期間 |
| 実測 | PNG・計測用に届いたフレームの寸法、形式、約1秒間の受信fps |

形式は機器が申告した候補から選びます。可変範囲は両端と代表値を表示します。420v・420f・yuvs・2vuy・BGRAではネイティブ形式を優先し、3秒後もフレームを取得できない場合は標準出力に一度戻します。設定の不一致や受信fpsの5%を超える差は警告し、映像表示は継続します。

**実機試験**ではHagibis 1台の全106通りで機器設定・受信形式・寸法が一致しました。再測定後、105通りが目標fpsの±1%以内でした。1080p60では420vが59.997fps、yuvsが57.093fpsでした。[全測定値と中断・再試験の記録](Tests/Results/Hagibis-0.1.6/README.md)

受信fpsはHDMI信号の固有フレーム数や表示遅延を表しません。USB帯域や音声出力経路により遅延や音ズレが生じることがあります。独自の音ズレ補正はありません。実機試験はApple SiliconのmacOS 27.3.1で行いました。

## 映像や音声が出ないとき

- 許可を拒否した場合は「システム設定」→「プライバシーとセキュリティ」でカメラ・マイクを確認し、アプリを再起動してください。
- 受信待ち・切断・使用中の場合は入力信号と他アプリの使用状況を確認し、停止後に「再検出」から選び直してください。自動で別の入力には切り替わりません。
- 機器固有の問題を報告する場合は、アプリとOSのバージョン、機種、設定・機器・実測の3行を添えてください。シリアル番号や私的な映像は不要です。

## プライバシーと開発

設定と機器識別子はMac内に保存し、PNGは指定した場所に保存します。ネットワーク通信、広告、課金、アカウント、録画、配信、保護映像の回避機能はありません。

ビルド後に `./Tests/run.sh` を実行すると、ZIPの検証、展開、合成テスト用ウィンドウの起動、全画面切替、原寸PNG保存を試験します。GUIにログインした状態で実行してください。実機は列挙しません。

[リリースノート](RELEASE.md) · [開発・試験記録](WORKLOG.md)
