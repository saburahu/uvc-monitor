# UVC Monitor for Windows x64

Windows 10/11 x64 のデスクトップ向け v0.2.0 録画確認版。Media Foundation が必要です。Windows N などで標準メディア機能がない環境は未検証です。署名はありません。

## MP4録画の試し方

1. 「合成テスト」で「開始」すると、1920×1080の静止画を60fpsで録画できます。音声は入りません。実機では映像入力を選び「形式取得」後に形式・音声を確認して「開始」します。
2. 保存先を確認します。初期値はWindowsの「ビデオ」です。「保存先を選択」で変更でき、「ビデオに戻す」で初期値に戻せます。外付けドライブを選んだときは同じドライブの再接続を待ちます。別のディスクを使う場合は明示的に選択してください。
3. H.264またはHEVC、画質、時間を選択します。「任意 (分)」は1～10080分。入力レンジは開始前に決めてください。録画中は固定されます。
4. 「録画開始」または Ctrl+R で録画します。録画中は経過時間・残り時間・処理落ち枚数を表示します。ハードウェアの利用を確認できた場合は「ハードウェア」と表示します。「MF」は方式未確定です。HEVCが使えない場合はH.264を選んで再試行してください。追加購入は不要です。
5. ＋15分と＋30分は繰り返し追加できます。制限なしのときは操作時点を起点に残り時間を設定します。「制限解除」で無制限に戻せます。これらは今回の録画だけに適用されます。
6. 「録画停止」または Ctrl+R でMP4を確定します。時間到達時はプレビューを継続します。モニター停止・入力中断・通常のアプリ終了時も録画を終了します。「確定中」は完了を待ってください。ファイル名は UVC-年月日-時分秒.mp4 で重複時は連番です。

| 1080p60の目標映像レート | 高画質 | 標準（初期値） | 長時間 |
| --- | ---: | ---: | ---: |
| H.264 | 24 Mbps | 12 Mbps | 6 Mbps |
| HEVC | 15 Mbps | 8 Mbps | 4 Mbps |

解像度とfpsに応じてMac版と同じ表から補間します。容量・空き時間は目安で、静止画や映像内容によって実際のビットレートは変動します。保存先の切断や空き容量不足では警告して停止します。切断や強制終了で未確定のMP4が再生できなくなる場合があります。再接続後も自動録画しません。

映像は表示用の黒帯・UI・縦横比補正を含めず、入力寸法と時刻に基づいて記録します。対応範囲は8ビットSDR、偶数幅・高さ、エンコーダーが受理する形式です。音声入力ありではAACステレオ48kHz、目標192kbps。アプリ内の音量や消音は再生のみに作用します。音声を残したくない場合は事前に「なし」を選びます。再生環境にHEVCデコーダーがない場合はH.264をお試しください。

### 保存先と停止結果

- 初回はビデオフォルダーを使用します。以前の設定にフォルダー識別情報がない場合は「保存先を選択」または「ビデオに戻す」で一度確認し直してください。同じドライブ文字・同じパスでも別の対象には自動で切り替えません。
- Windowsが返すボリュームGUID・シリアル番号とフォルダーのファイルID・作成時刻を照合します。NTFSとReFS以外では識別値を次回起動に持ち越しません。必要な情報が取れない保存先は録画できません。元のフォルダーが戻ると再確認しますが、録画は自動再開しません。
- 「保存完了」は通常停止と時間到達を区別します。「部分保存」は異常停止後にMP4確定に成功した場合です。音声指定時の未受信は停止理由に併記されます。「録画失敗」「録画停止・破損の可能性あり」はファイルが正常とは限りません。
- 録画時間の起点は先頭の有効映像です。期限を超える映像・音声は除外し、境界の映像表示時間とPCMを短縮します。AACの符号化単位により音声トラック末尾に短い余白が生じることがあります。

## 入力レンジ

操作パネルの「入力レンジ」は表示中でも変更できます。初期値は「自動」。選択はすべての映像入力に共通で、次回も保持します。実測欄に適用値と根拠を表示します。

- 自動は受信メディア型の形式情報を優先します。情報が不明ならYUVはリミテッド、RGBはフルと推定します。映像の明暗に合わせて切り替える処理はありません。
- フルは0を黒、255を白として扱います。リミテッドは16を黒、235を白に広げます。黒浮きが気になる場合はリミテッド、暗部や白の階調がつぶれる場合はフルを試してください。
- HDMI機器の出力設定は変わりません。MJPG等ではデコード後のRGBを調整します。機器やデコーダーですでに失われた階調は復元できません。PNGには確保したフレームの適用結果が反映されます。
- 「合成テスト」→「形式」→「黒・白の階調」→「開始」で比較できます。上段の入力値は左から 0, 8, 15, 16, 17, 24, 32, 64, 128, 192, 224, 234, 235, 236, 247, 255。下段は連続階調です。

## 起動と操作

1. ZIP を展開し UVCMonitor.exe を起動します。初回は「合成テスト」を選んで「開始」を押すと1920×1080の静止画が出ます。自動で映像や音声の取り込みは開始しません。
2. 実機では停止中に映像を選び「形式取得」を押します。この操作で選んだカメラに一時アクセスします。形式はWindowsが返す解像度、ピクセル形式、fpsの組み合わせから選びます。
3. 音声を確認します。手動選択がないときは、USB映像と同じ機器コンテナーの入力が1件の場合のみ候補になります。不要なら「なし」を選びます。マイク入力の権限が必要な場合があります。音声は開始時の既定出力へ送ります。出力を変えたら停止して再開します。
4. 「開始」で表示し「停止」で解放します。Ctrl+Enter でも切り替わります。F11で全画面、Escで復帰、Ctrl+I または映像ダブルクリックで操作パネルを切り替えます。縦横比は表示だけに反映されます。
5. Ctrl+S または「PNG保存」で直近の処理済み入力を確保し、保存先を選びます。8ビットRGB、sRGB指定で、黒帯や操作画面は入りません。録画中も使用できます。
6. 抜き差し、権限拒否、他アプリとの競合時は停止し、接続・Windowsのカメラ／マイク権限・利用中のアプリを確認後「再検出」→「形式取得」→「開始」。音声だけの失敗時は映像を継続します。設定は %LOCALAPPDATA%\UVCMonitor.ini に保存します。

展開先に設定を置く場合は書き込み可能なフォルダーで UVCMonitor.exe --portable を実行します。実行ファイルと同じ場所の UVCMonitor.ini に機器識別子などが入ります。配布時は個人の設定ファイルを含めないでください。

## 表示の読み方

「設定」は選択値、「機器」は開始後の Media Foundation ネイティブ形式の読み戻し、「実測」は出力メディア型と有効サンプルの到着頻度です。USB信号自体の解析はしません。NV12、YUY2、UYVY、RGB32、ARGB32 は直接受信を優先します。圧縮形式等ではWindowsのRGB32変換を使います。3秒の無受信時は互換出力で一度再試行します。変換やfpsの差だけでは停止しません。

「計測」は開始後0.75秒を除いた約3.15秒間の集計です。誤差1%超、時間不足、機器設定・寸法・直接受信形式の不一致では同じセッションで再度0.75秒を除外し約8.15秒間測ります。期待されるMJPGのデコードは再測定理由に含めません。fpsは（有効枚数−1）÷（最終到着時刻−初回到着時刻）。表示遅延や固有フレーム数は判定できません。

描画はDirect2Dで最新画像のみを参照します。YUVはCPUでRGBに変換し、範囲とBT.601/709を参照します。行列不明時は720行以上で709、未満で601を仮定します。HDRや厳密な色校正には対応していません。WASAPI共有モードでバッファの蓄積を抑えます。独自の長時間同期補正はありません。

## Build and test

Use PowerShell 7 and the [LLVM-MinGW 20250114 UCRT toolchain](https://github.com/mstorsjo/llvm-mingw/releases/tag/20250114). From the repository root, with its bin directory on PATH, run the following commands.

~~~powershell
./windows/build.ps1 -WithProbe
$bin = 'windows/dist/x86_64'
$zip = ./windows/package.ps1 -Destination ./windows/dist/candidate
./windows/test.ps1 -Zip $zip
./windows/test-recording.ps1 -Zip $zip
./windows/test-safety.ps1 -Zip $zip
~~~

Use an empty destination. The script writes the ZIP and SHA256SUMS-Windows-x64. It normalizes text and ZIP timestamps. Use the same toolchain and PowerShell runtime for byte comparisons. Use -Compiler with the full path to clang++.exe if needed. The optional -Arch aarch64 target is experimental. The x64 app uses Windows system libraries and statically linked C++ support. The test extracts the archive and uses synthetic data only.

The recording test creates synthetic movies under windows/dist. Installed ffmpeg and ffprobe enable additional decode and sync checks. They are not runtime dependencies. No device is activated by either test.

For a hardware test, obtain permission first. Replace the example name with the exact video device name. The first command opens it to enumerate modes. The second tests all reported modes without audio. Use a fresh working directory for each log. To limit the range, replace 1 and 0 with inclusive one-based indices. Append --muted only for authorized audio testing of a uniquely associated input whose name contains the video name. The probe stops on an empty run.

~~~powershell
& "$bin/Probe.exe" 'MiraBox Video Capture'
& "$bin/Probe.exe" 'MiraBox Video Capture' 1 0
~~~

The UTF-8 measurements.tsv columns are index, requested mode, device readback, latest short-window reading, measurement, warning, audio status. No media is written by the probe.
