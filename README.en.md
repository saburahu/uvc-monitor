# UVC Monitor

[日本語](README.md) · MIT · Apple Silicon, macOS 14 or later

A native Japanese-language HDMI capture monitor for USB UVC devices, targeting M1 Pro. Video reception tested on one Hagibis unit. No networking, ads, purchases, accounts, recording, streaming or copy protection bypass.

## Build and test

Use recent Xcode Command Line Tools and a macOS SDK. No packages, extra drivers or developer account required.

```sh
./build.sh
./Tests/run.sh
open "dist/UVC Monitor.app"
```

The test extracts the ZIP, opens the app in synthetic mode and briefly enters full screen. It skips device discovery. The dist folder contains the ad hoc signed app, UVC-Monitor-arm64.zip and SHA256SUMS. Verify with `shasum -a 256 -c SHA256SUMS` in that folder. Gatekeeper may reject downloaded builds without notarization. Building locally is recommended.

## Controls

Launch starts idle. Select 合成テスト for silent color bars or choose video (映像), format (形式) and audio (音声, なし for none). Check all selections before pressing 開始 (Cmd-Return). Camera permission covers USB video. Audio requires microphone permission. After denial, review Privacy & Security in System Settings and relaunch if necessary.

Selections persist locally. A unique OS-linked USB audio input is suggested for USB video when no preference exists. Select manually otherwise. Audio follows the default Mac output. Gain and mute (消音) affect this app only. Beware of feedback with microphones. Stop (停止) before switching inputs. After disconnection or contention, reconnect or close competing apps, rescan (再検出) and start again.

全画面 or the green window control toggles full screen. Cmd-I or double-click toggles controls. Cmd-S captures the latest sample before opening the save dialog. PNG uses sample dimensions and 8-bit sRGB without display borders or UI. HDR and original metadata are not preserved. Missing color tags may affect accuracy.

Formats show device-reported dimensions, FourCC and requested rates including range endpoints and common intermediate rates. Live readings measure delivered samples, not source timing. Native audio and video previews share a session. Late video frames are discarded. No custom drift compensation. USB bandwidth, hardware and wireless audio can affect latency and sync. See [test log](WORKLOG.md) and [release draft](RELEASE.md).

Version 0.1.1 shows requested settings (設定), AVFoundation device readback (機器) and observed buffer format, dimensions and delivery rate (実測). A match requires the selected format and both frame durations to agree. Output conversion, size differences and delivery rates over 5% outside the active range are reported separately.

0.1.4 sets format and frame durations directly on the selected device immediately after startup. Later checks only report mismatches. Missing sample reports for over six seconds trigger a waiting indicator. Disconnects and session errors still stop the session.

0.1.5 adds a display aspect picker (縦横比) in the controls and モニター menu. Original (default), 16:9 and 4:3 persist across launches. Forced ratios stretch the full frame without cropping. PNG dimensions are unchanged.

0.1.6 requests native sample delivery before startup for 420v, 420f, yuvs, 2vuy and BGRA. Other inputs keep the default uncompressed output. If no pixel buffer arrives within three seconds, the app switches back to default output once and reapplies the mode. Matching FourCCs describe the sample output only. USB transport, internal preview conversion and latency are not inferred. PNG export still converts to sRGB.
