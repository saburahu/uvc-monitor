# UVC Monitor

[English](README.en.md) · MIT · Apple Silicon / macOS 14+

ゲーム機などのHDMI信号をUSB UVCキャプチャー経由で表示する個人用macOSアプリ。日本語UI。M1 Proを想定した実機試験前の候補版です。ネットワーク通信、広告、課金、録画、配信、アカウント、保護映像の回避機能はありません。

## ビルドと試験

新しいXcode Command Line ToolsとmacOS SDKが必要です。依存パッケージ、ドライバ、開発者登録は不要です。

```sh
./build.sh
./Tests/run.sh
open "dist/UVC Monitor.app"
```

distにアドホック署名済みアプリ、UVC-Monitor-arm64.zip、SHA256SUMSを生成します。テストは一時フォルダに展開して別ウィンドウを開き、一時的に全画面にします。合成画像だけを使い、実機は列挙しません。検証は配布物のあるディレクトリで `shasum -a 256 -c SHA256SUMS`。公証なしのためダウンロード版はGatekeeperに拒否される場合があります。ソースからのビルドを推奨します。

## 操作

1. 起動時は停止状態です。まず「合成テスト」→「開始」で静止カラーバーを表示できます。
2. 停止して映像・形式・音声を確認し「開始」（⌘Return）。カメラ権限はUSB映像にも必要です。音声ありではマイク権限も要求します。拒否後はシステム設定の「プライバシーとセキュリティ」で許可し、必要なら再起動してください。
3. 前回の選択を優先し、未設定ならOSが同一機器として関連付けたUSB音声が一つのときだけ候補にします。関連付けがない場合は手動で選択します。出力はMacの既定です。スライダーと消音はアプリ内限定です。マイクを選ぶ場合はハウリングに注意してください。
4. 全画面はボタンまたは緑のウィンドウボタン。⌘Iまたは映像ダブルクリックでパネル切替。⌘Sは操作時点の最新フレームを保持し、保存先を選んでPNG化します。
5. 入力変更は停止後に行います。切断・競合・受信停止時は接続や他アプリを確認し「再検出」後に再選択して開始します。設定はローカルのUserDefaultsに保存されます。自動再開はしません。

## 仕様と制限

- 形式番号、寸法、FourCC、fpsは機器の列挙値から表示します。可変範囲は両端と範囲内の代表値です。表示は設定要求値で、実測は出力フレームの寸法と約1秒ごとの受信頻度です。信号源の固有fpsや遅延の測定ではありません。
- 同一AVCaptureSessionの映像プレビューと音声プレビューを使用。遅いフレームを破棄し、保存用は直近1枚のみ保持します。独自の音ズレ補正なし。USB帯域、キャプチャー、Bluetooth等により遅延・音ズレが生じ得ます。
- PNGは入力サンプルのピクセル寸法、8ビットsRGB。Core Imageで入力色情報を解釈します。画面UI、表示用黒帯、機器名や位置情報の追記はありません。HDRや元のメタデータの保持、色情報欠落時の正確な色は保証しません。
- [試験記録](WORKLOG.md)・[リリース候補](RELEASE.md)

Apple資料 [Capture setup](https://developer.apple.com/documentation/avfoundation/capture-setup) / [AVCaptureVideoPreviewLayer](https://developer.apple.com/documentation/avfoundation/avcapturevideopreviewlayer) / [AVCaptureDevice](https://developer.apple.com/documentation/avfoundation/avcapturedevice/)

## 0.1.1 設定の確認

開始すると「設定」に選択値、「機器」にAVFoundationのactiveFormatとフレーム期間から算出したfps、「実測」に受信ピクセルバッファの寸法・形式と約1秒間の受信fpsが出ます。機器の形式と最小・最大フレーム期間が要求と一致した場合のみ緑の一致表示になります。出力変換、寸法差、機器の範囲から5%を超えて外れる受信fpsは別々に表示します。USB上の転送形式やHDMI信号そのものは判定しません。
