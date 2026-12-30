# Windows x64 追加配布案（未公開）

## 公開文案

UVC Monitor に Windows x64 用ポータブル版を追加しました。USB HDMI キャプチャーの映像を表示し、音声を既定出力で再生できます。ZIPを展開して UVCMonitor.exe を起動してください。初回は「合成テスト」で表示を確認できます。映像・音声の録画機能はありません。

Windows 10/11 x64 向け。Media Foundation が必要です。未署名です。MiraBox 1台で40通りの形式を試験しました。機種ごとの対応形式、遅延、同期は異なります。詳細はWindows版の試験記録をご覧ください。

Windows x64 portable build. Extract UVC-Monitor-Windows-x64.zip and run UVCMonitor.exe. The interface is in Japanese. Requires Media Foundation. Unsigned. Tested with one MiraBox device across 40 modes. Delivery rate does not measure latency or A/V sync. No recording feature.

## 承認前に本人が確認すること

- 候補ZIPのハッシュを照合。通常起動で目的のHDMI映像の色、上下、黒帯、原寸PNGと保存ダイアログ、全画面からの復帰を目視確認。
- 選択したキャプチャー音声を小音量から試し、消音・音量・同期とゲーム操作時の遅延を確認。必要に応じて長時間表示と抜き差し後の再検出を確認。
- 残る制約と署名状況を踏まえて、v0.1.6同等としての配布可否と公開先を決定。

## 承認後の作業案

1. 最新mainとの差分を再確認し、承認されたWindows変更だけをレビュー経由で統合する。既存のv0.1.6タグは移動しない。
2. 公開対象のコミットを固定し、そのコミットへのソース・試験記録リンクを日英案内に明記する。タグのソースアーカイブにWindows版は含まれない。
3. 手順どおり再ビルドし、承認済みZIPとSHA256を照合する。差異があればアップロードせず確認する。
4. 既存リリースへの追加が明示的に承認された場合のみ、UVC-Monitor-Windows-x64.zip と SHA256SUMS-Windows-x64 を新規添付する。同名が存在する場合は上書きしない。Macの配布物、チェックサム、説明とIntel版ソース案内を維持する。
5. ダウンロードしたZIPを再照合し、展開後の起動を確認する。GitHub上の変更、タグ操作、配布はこのドラフトの作成時には行っていない。
