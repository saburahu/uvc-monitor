# UVC Monitor

[日本語](README.md) · Apple Silicon · macOS 14 or later · [MIT](LICENSE)

Use a Mac as a display for a console or other HDMI source connected through a USB capture device. Choose video and audio inputs independently, play in full screen, and capture native-size PNGs. The interface is in Japanese.

![Synthetic color bars and the Japanese control panel](Assets/SyntheticPreview.png)

## Install

Use an Apple Silicon Mac and a macOS-compatible UVC capture device. The synthetic test works without hardware. No additional drivers, packages or developer membership are required by the app.

**Build from source** with recent Xcode Command Line Tools and a macOS SDK. From the project root, run

```sh
./build.sh
open "dist/UVC Monitor.app"
```

**For a packaged release**, put `UVC-Monitor-arm64.zip` and `SHA256SUMS` from the same release in one folder. Run `shasum -a 256 -c SHA256SUMS` there. After an OK result, extract the archive and move the app to Applications. Builds are ad hoc signed and unnotarized. If macOS blocks a downloaded copy, build from source.

## First run

1. Capture starts idle. Choose 合成テスト under 映像 (video) and press 開始 (start) to display silent color bars.
2. Stop (停止) before selecting a device. Check 映像 (video), 形式 (format) and 音声 (audio) before starting. Camera permission covers USB video. Audio requires microphone permission. Select なし for no audio.
3. Sound plays through the default Mac output. The slider and 消音 (mute) affect this app only. Beware of feedback with microphones.
4. Previous choices take priority. With no saved audio choice, the app suggests a USB audio input only when macOS links exactly one to the selected USB video device.

| Action | Control |
| --- | --- |
| Start or stop | Cmd-Return |
| Hide or show controls | Cmd-I or double-click the picture |
| Full screen | 全画面 or the green window control |
| Aspect ratio | 縦横比 in the panel or モニター menu. Choose original, 16:9 or 4:3 |
| Capture PNG | Cmd-S or PNG保存 grabs the latest frame before opening the save dialog |

Forced ratios stretch the entire image without cropping. PNGs use the received frame dimensions without display stretching, padding or controls. Export converts to 8-bit sRGB and does not preserve HDR or original metadata.

## Reading the monitor

| Label | Meaning |
| --- | --- |
| 設定 | Selected format number, dimensions, pixel format and frame rate |
| 機器 | Active format and frame duration read back from AVFoundation |
| 実測 | Sample dimensions, pixel format and delivery rate over roughly one second |

The picker uses device-reported modes, including endpoints and common rates within variable ranges. For 420v, 420f, yuvs, 2vuy and BGRA, the app requests native samples and falls back once to default output if no pixel buffer arrives within three seconds. A mismatch or delivery rate more than 5% outside the active range triggers a warning while preview continues.

On one Hagibis unit, all 106 combinations matched the selected device settings, dimensions and sample format. After retesting, 105 were within 1% of the requested rate. At 1080p60, 420v delivered 59.997 fps and yuvs delivered 57.093 fps. See [measurements, interruption and retests](Tests/Results/Hagibis-0.1.6/README.md).

Delivery rate does not measure unique HDMI frames or end-to-end latency. USB bandwidth and audio routing can affect latency and sync. There is no custom drift compensation. The deployment target is macOS 14. Runtime testing used macOS 27.3.1.

## Troubleshooting

- After permission denial, review Camera and Microphone in System Settings → Privacy & Security and relaunch.
- If the source stalls, disconnects or is busy, check the signal and close competing apps. Stop, rescan (再検出), select the device and start again.
- For bug reports, include app and macOS versions, capture model and the three readings above. Omit serial numbers and private video.

## Privacy and testing

Preferences and device identifiers stay on the Mac. PNGs are saved where you choose. No network access, ads, purchases, accounts, recording, streaming or copy protection bypass.

After building, run `./Tests/run.sh` in a logged-in graphical session. It verifies and extracts the archive, opens a synthetic window, briefly enters full screen and tests native-size PNG export. Device discovery is skipped.

[Release notes](RELEASE.md) · [Development and test log](WORKLOG.md)
