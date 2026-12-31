# UVC Monitor v0.1.7

**ゲーム機などのHDMI映像を、Mac・Windowsの画面で楽しもう。**

USBキャプチャー機器をつなぐだけで、映像と音声を手元のPCに表示できる無料・広告なしのモニターアプリです。全画面表示、音量調整、入力原寸のPNG保存に対応し、キャプチャー機器の設定や実際の受信形式・fpsも確認できます。

## v0.1.7でできるようになったこと

- **入力レンジ調整**：「自動」「フル（0–255）」「リミテッド（16–235）」を表示中に切替。黒浮きや暗部・白の階調を調整できます。
- **黒・白の階調テスト**：キャプチャー機器をつながなくても、合成テストで見え方を比較できます。
- **原寸PNGにも反映**：保存時点の入力レンジ補正を静止画にも適用します。元の映像やデコーダーで失われた階調は復元できません。
- **Windows版のアイコン改善**：Macと同じデザインを実行ファイル、ウィンドウ、タスクバーに採用。バージョン・機能は変更していません。

## ダウンロード / Download

| OS | ダウンロード / Download | SHA-256 |
|---|---|---|
| macOS 14+ · Apple Silicon | [UVC-Monitor-Mac-arm64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-arm64.zip) | [SHA256SUMS](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS) |
| macOS 12+ · Intel | [UVC-Monitor-Mac-x86_64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-x86_64.zip) | [SHA256SUMS-x86_64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS-x86_64) |
| Windows 10/11 · x64 | [UVC-Monitor-Windows-x64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Windows-x64.zip) | [SHA256SUMS-Windows-x64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS-Windows-x64) |

ZIPをすべて展開し、Macは「UVC Monitor.app」、Windowsは「UVCMonitor.exe」を起動してください。MacはMetal対応GPUが必要（アドホック署名・未公証）、WindowsはMedia Foundationが必要（未署名）です。合成テストなら機器なしでも試せます。MacのSHA-256は `shasum -a 256 -c SHA256SUMS`（Apple Silicon）または `shasum -a 256 -c SHA256SUMS-x86_64`（Intel）、Windowsは `Get-FileHash UVC-Monitor-Windows-x64.zip -Algorithm SHA256` でダウンロードしたチェックサム一覧と照合できます。

**Macの初回起動：** 公式リリースから取得したZIPのSHA-256が一致し、入手元を信頼できる場合は、一度アプリを起動して警告を閉じ、システム設定 → プライバシーとセキュリティ → 「このまま開く」でこのアプリだけを許可できます。再ビルドやシステム全体の保護設定の変更は不要です。破損・マルウェア検出・照合不一致の場合は起動せず再確認してください。管理対象Macでは利用できない場合があります。[Apple公式の案内](https://support.apple.com/ja-jp/102445)。

## English

**Turn your Mac or Windows PC into a monitor for game consoles and other HDMI sources.** Connect a USB capture device for full-screen video, live audio and native-resolution PNG screenshots. Free, no ads, no account required.

Version 0.1.7 adds live automatic/full/limited input-range switching, a grayscale test chart and corrected native-resolution PNG export. These controls do not recover detail clipped by the source or decoder. The Windows executable, window and taskbar now use the shared app icon; features and version remain unchanged.

Extract the complete ZIP for your OS and open UVC Monitor.app (Mac) or UVCMonitor.exe (Windows). A Metal-capable GPU is required on Mac; builds are ad hoc signed and unnotarized. Windows requires Media Foundation and is unsigned. You can try the synthetic test without capture hardware. The interface is in Japanese. This release is for monitoring and still screenshots, not video recording or streaming.

**First launch on Mac:** If you trust the official download and its SHA-256 matches, try opening the app, dismiss the warning, then use System Settings → Privacy & Security → Open Anyway and confirm only for this app. No rebuilding or system-wide protection changes are needed. Do not proceed on damage/malware warnings or checksum mismatches; managed Macs may restrict this option. [Apple's guide](https://support.apple.com/en-us/102445).

## 検証範囲 / Verification and build provenance

Apple Siliconの展開版で全画面・階調・原寸PNGの合成試験と、利用者による実機での表示変化確認を実施。Windowsも入力レンジ・PNG回帰、配布物起動、アイコンの表示を確認しました。Intelはビルドと静的検証のみ。実機の表示遅延・A/V同期・全106通りの再測定は行っていません。

Apple Silicon passed synthetic fullscreen, grayscale and PNG checks, with the input-range display change confirmed on hardware by the user. Windows passed input-range and native PNG regression checks, packaged launch and icon verification. Intel runtime, hardware latency, A/V sync and repeat testing of all 106 hardware modes remain unverified.

Windowsのアイコン修正版は、タグ作成後の [a585980](https://github.com/saburahu/uvc-monitor/tree/a585980f2f2ac579cae04f5d9c93677c653a7c6d) からビルドしています。再ビルドにはこのソースをご利用ください。v0.1.7タグとMac版配布物は変更していません。

The revised Windows package was built from the post-tag [a585980 commit](https://github.com/saburahu/uvc-monitor/tree/a585980f2f2ac579cae04f5d9c93677c653a7c6d). Use that source for reproducibility. The v0.1.7 tag and Mac assets remain unchanged.

[日本語の使い方](https://github.com/saburahu/uvc-monitor/blob/main/README.md) · [English guide](https://github.com/saburahu/uvc-monitor/blob/main/README.en.md) · [Test results](https://github.com/saburahu/uvc-monitor/tree/v0.1.7/Tests/Results/Range-0.1.7)
