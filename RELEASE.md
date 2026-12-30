# UVC Monitor v0.1.6

Apple Silicon · macOS 14+ · 日本語UI / Japanese interface · MIT

## 日本語

USBキャプチャーを使い、ゲーム機などのHDMI映像と音声をMacでモニターできます。

- 映像と音声を個別に選択。Macの既定出力で再生し、アプリ内で音量調整・消音が可能です。
- 機器の設定と受信fpsを表示。対応する非圧縮形式ではネイティブ受信を優先します。
- 全画面と3種類の表示比率に対応。⌘Sで受信フレームを原寸のPNGに保存します。

Hagibis 1台で106通りの受信形式と寸法が一致しました。1080p60の実測は420vで59.997fps、yuvsで57.093fpsです。他機種の動作や遅延は保証していません。

ZIPとSHA256SUMSを同じフォルダに置き、下記コマンドで確認後に展開してください。アドホック署名・未公証です。起動できない場合はREADMEの手順でソースからビルドしてください。

## English

Monitor HDMI video and audio on a Mac through a USB capture device.

- Select video and audio separately. Listen through the Mac’s default output with app-local volume and mute.
- Compare active settings with delivered fps. Native samples are preferred for supported uncompressed formats.
- Choose full screen and three display ratios. Cmd-S saves a PNG at the received frame size.

One Hagibis unit matched requested sample format and dimensions across 106 modes. At 1080p60, 420v delivered 59.997 fps and yuvs delivered 57.093 fps. Other devices and end-to-end latency are unverified.

Place the ZIP and SHA256SUMS in the same folder. Run the command below before extracting. The app is ad hoc signed and unnotarized. If macOS blocks launch, follow the README to build from source.

## SHA-256

```sh
shasum -a 256 -c SHA256SUMS
```

```text
5bf43f4fb0cecec08068565db45120065469917c24e5d1934fcd38ad5a72fe9d  UVC-Monitor-arm64.zip
```
