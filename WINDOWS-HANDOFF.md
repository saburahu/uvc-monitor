# Windows Codexへの引き継ぎ · v0.1.7

https://github.com/saburahu/uvc-monitor の 正式タグ v0.1.7 を取得してください。ローカル変更を保護し、連絡された引き継ぎSHAと照合してから、そのコミットを基点とする別の作業ブランチで進めてください。

先行版 670fc58913e3b798c1575ae98bee1f77a6c7fc3c は統合済み。windows/main.cpp は変更なし。本人が実機で表示変化を確認済みです。今回のWindows差分は説明書とパッケージ名です。Macの試験結果は Tests/Results/Range-0.1.7/README.md を参照。

Windows 10/11 x64、PowerShell 7、LLVM-MinGWで次を実施してください。出力先は新規の空ディレクトリを使用。

~~~powershell
git diff 670fc58913e3b798c1575ae98bee1f77a6c7fc3c HEAD -- windows
./windows/build.ps1 -WithProbe
$zip = ./windows/package.ps1 -Destination ./windows/dist/v0.1.7
./windows/test.ps1 -Zip $zip
Get-FileHash -Algorithm SHA256 $zip
~~~

1. UVC-Monitor-Windows-x64.zip、SHA256SUMS-Windows-x64 の名前とハッシュ、同梱ファイルを照合。個人設定・識別子を含めない。
2. ZIPから起動し、黒・白の階調、切替、設定復元、原寸PNG、NV12/YUY2/UYVY/RGB32の既存合成試験を回帰確認。既存実機試験は差分による必要がない限り繰り返さない。
3. SHA、環境、結果、未確認事項、配布物の場所を報告。必要な変更は差分だけ。既存Mac版・v0.1.6を保護し、無断push、main統合、タグ作成、Release公開、費用発生は禁止。タグは既に3環境共通。付け替え禁止。本人の公開指示後に限り既存のv0.1.7へWindowsの2ファイルのみ追加する。ソースの変更が必要なら既存タグでの配布を止めて報告する。
