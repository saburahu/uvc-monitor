# UVC Monitor v0.1.7

MacとWindowsに入力レンジ（自動・フル・リミテッド）と黒・白の階調パターンを追加。表示中に変更でき、選択と判定根拠を確認できます。保存PNGには操作時点の補正を反映します。キャプチャー側で失われた階調は復元できません。

Mac and Windows gain automatic and manual input range controls and a grayscale test chart. Switch without reconnecting, check the decision source and save a corrected native-size PNG. Clipped detail cannot be recovered.

| Mac | ZIP | SHA-256 |
|---|---|---|
| Apple Silicon · macOS 14+ | [UVC-Monitor-Mac-arm64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-arm64.zip) | [SHA256SUMS](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS) |
| Intel · macOS 12+ | [UVC-Monitor-Mac-x86_64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-x86_64.zip) | [SHA256SUMS-x86_64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS-x86_64) |

**今回はMac版の配布です。** Windows x64のソースは同じタグに含まれ、配布物は最終試験後に別途追加予定です。Mac版はMetal必須、アドホック署名、未公証です。対応するZIPとチェックサムを同じフォルダに置き、Apple Siliconでは `shasum -a 256 -c SHA256SUMS`、Intelでは `shasum -a 256 -c SHA256SUMS-x86_64` で検証してください。

Apple Siliconの展開版で全画面・階調・PNG保存を確認し、利用者が実機で表示変化を確認しました。Intelはビルドと静的検証のみです。実機の遅延・A/V同期・全106通りの再測定は行っていません。

**Mac binaries only in this release stage.** Windows x64 source is included in the tag. Windows binaries are pending final testing. Metal required. Mac builds are ad hoc signed and unnotarized. Verify the matching checksum using the commands above. Apple Silicon passed synthetic full-screen, grayscale and PNG checks. Intel runtime, hardware latency and A/V sync remain unverified.

[日本語](https://github.com/saburahu/uvc-monitor/blob/v0.1.7/README.md) · [English](https://github.com/saburahu/uvc-monitor/blob/v0.1.7/README.en.md) · [Tests](https://github.com/saburahu/uvc-monitor/tree/v0.1.7/Tests/Results/Range-0.1.7)
