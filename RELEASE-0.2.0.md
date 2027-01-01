# UVC Monitor v0.2.0 · リリースノート草案 / Draft

実機確認待ち。公開中の [v0.1.7](RELEASE.md) は録画非対応です。

## MP4録画

- モニター開始後、Macは⌘R、WindowsはCtrl+Rで録画開始・停止。入力解像度、入力レンジ補正を反映し、表示用の黒帯や操作パネルは入りません。録画中の原寸PNG保存にも対応します。
- H.264／HEVC、画質3段階。利用できるエンコーダーと処理速度は環境に依存します。音声なし、またはAACステレオ。モニターの消音中も選択した音声は録音されます。
- 保存先と空き容量から録画可能時間を概算。制限なし、定型時間、任意1〜10080分から選べます。録画中は15分・30分の追加や時間制限解除ができます。
- 停止後は保存完了まで待ってください。ディスク切断や強制終了でMP4が破損する場合があります。

## MP4 recording

Start monitoring, then press ⌘R on Mac or Ctrl+R on Windows. Record at input resolution with the selected range, without display overlays. Save PNGs during recording. Choose H.264 or HEVC, three quality levels and optional stereo AAC. Muting playback keeps recording audio. Set a timer (1–10080 minutes), extend it by 15 or 30 minutes or remove the limit. Remaining storage time is an estimate. Wait for finalization before disconnecting the drive.

## 配布計画 / Planned packages

同一タグから3版を同時公開予定。未公開、実機検証前。Hardware tests pending.

| Target | ZIP | SHA-256 |
|---|---|---|
| macOS 14+ Apple Silicon | UVC-Monitor-Mac-arm64.zip | SHA256SUMS |
| macOS 12+ Intel | UVC-Monitor-Mac-x86_64.zip | SHA256SUMS-x86_64 |
| Windows 10/11 x64 | UVC-Monitor-Windows-x64.zip | SHA256SUMS-Windows-x64 |

Macは未公証、Windowsは未署名。Mac builds are unnotarized and Windows builds unsigned. [試験計画](Tests/Recording-0.2.0.md)
