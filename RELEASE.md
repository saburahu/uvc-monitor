# UVC Monitor v0.1.7 · Draft / 公開前

MacとWindowsに入力レンジ（自動・フル・リミテッド）と黒・白の階調パターンを追加。表示中に変更でき、選択と判定根拠を確認できます。保存PNGには操作時点の補正を反映します。キャプチャー側で失われた階調は復元できません。

Mac and Windows gain automatic and manual input range controls and a grayscale test chart. Switch without reconnecting, check the decision source and save a corrected native-size PNG. Clipped detail cannot be recovered.

| 対象 / Target | ZIP | SHA-256 file |
|---|---|---|
| Apple Silicon macOS 14+ | UVC-Monitor-Mac-arm64.zip | SHA256SUMS |
| Intel macOS 12+ | UVC-Monitor-Mac-x86_64.zip | SHA256SUMS-x86_64 |
| Windows 10/11 x64 | UVC-Monitor-Windows-x64.zip | SHA256SUMS-Windows-x64 |

Mac requires Metal. Ad hoc signed, not notarized. Windows requires Media Foundation and is unsigned. Verify the corresponding file with shasum -a 256 -c on Mac or Get-FileHash -Algorithm SHA256 on Windows.

公開前にWindows最終ビルドと差分回帰、Mac全画面と利用可能な実機での確認、本人の公開指示が必要です。3環境のソースを同一コミットで確定してから共通タグを作成してください。既存リリースは変更しません。
