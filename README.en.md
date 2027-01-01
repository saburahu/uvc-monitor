# UVC Monitor

[日本語](README.md) · Apple Silicon · Intel Mac · Windows x64 · [MIT](LICENSE)

**Turn your Mac or Windows PC into a monitor for your game console or other HDMI device.**

UVC Monitor is a free, straightforward viewer for USB capture devices. Play a console on your computer display, check an HDMI camera feed, or see what your capture device is actually delivering, without configuring a full recording suite.

- **Live video and audio:** choose independent inputs, view in full screen and adjust or mute audio.
- **Save a screenshot at the input resolution:** PNG output excludes the window's scaling, black bars and controls.
- **Get the picture looking right:** automatic, full and limited input-range options, a grayscale test chart, and live format and frame-rate readings.
- **Free, no ads:** no accounts or network access. No extra drivers are needed for devices already supported by the operating system.

![Synthetic color bars and controls on macOS](Assets/SyntheticPreview.png)

## Download v0.1.7

| OS | Download | SHA-256 |
|---|---|---|
| macOS 14+ · Apple Silicon | [UVC-Monitor-Mac-arm64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-arm64.zip) | [SHA256SUMS](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS) |
| macOS 12+ · Intel | [UVC-Monitor-Mac-x86_64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Mac-x86_64.zip) | [SHA256SUMS-x86_64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS-x86_64) |
| Windows 10/11 · x64 | [UVC-Monitor-Windows-x64.zip](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/UVC-Monitor-Windows-x64.zip) | [SHA256SUMS-Windows-x64](https://github.com/saburahu/uvc-monitor/releases/download/v0.1.7/SHA256SUMS-Windows-x64) |

[Latest release and changes](https://github.com/saburahu/uvc-monitor/releases/tag/v0.1.7) · [Test results](Tests/Results/Range-0.1.7/README.md) · [Release notes](RELEASE.md)

### Get started

1. Connect a USB capture device to your computer and connect your console or other source over HDMI.
2. Extract the ZIP for your OS and open the app. Choose video, format and audio. On Windows, click 形式取得 (query formats) first.
3. Click 開始 (start). Without capture hardware, try 合成テスト (synthetic test) to explore display, grayscale and screenshots.

The macOS app requires a Metal-capable GPU and is unnotarized. Windows requires Media Foundation; the executable is unsigned. The UI is in Japanese. The current stable release is for monitoring and still screenshots, not video recording or streaming. Supported modes and latency depend on the capture device, input format and USB setup.

## v0.2.0 recording preview for Mac and Windows

The downloads above are stable v0.1.7. Build this branch to test recording. [Draft notes](RELEASE-0.2.0.md) · [Comparison and hardware checklist in Japanese](Tests/Recording-0.2.0.md)

Both platforms record MP4 (H.264 or HEVC) with standard quality and no time limit by default. Mac initially selects HEVC when available and Windows selects H.264. Set the input range before recording. A selected audio source is recorded even when monitoring is muted. Disconnecting the destination can leave an unplayable MP4.

### Recording on Mac

Reselect any destination saved by an earlier preview. Mac checks both volume and folder identity. Volumes without a UUID require reselection after relaunch.

Start monitoring, choose a destination (Movies by default), codec, quality and duration, then start recording. ⌘R starts or stops. Recording follows input resolution and timing independently of window size and overlays. Select no audio input for silent video. Monitor volume and mute do not affect AAC recording.

Choose unlimited, 15/30/60/120/180 minutes or a custom 1–10080 minutes. Add 15 or 30 minutes repeatedly or remove the limit during recording. Adding time to an unlimited recording sets the remaining time from now. Extensions apply to this recording only.

At 1080p60, high/standard/long target 15/8/4 Mbps for HEVC and 24/12/6 Mbps for H.264. Actual size varies. HEVC requires hardware support. Intel hardware is untested. Reduce input resolution or frame rate if frames drop.

## v0.1.7 · Input range

Select 合成テスト → 形式 → 黒・白の階調 → 開始 for the grayscale chart. Color bars remain available. Switch 入力レンジ during playback. The selection persists across devices and launches. PNG export fixes both frame and range when invoked.

- 自動 (Auto, default) uses format information (形式情報) first. 420v is limited and 420f full. With no reliable indication, YUV defaults to limited and decoded RGB to full (推定). Scene brightness never changes this choice.
- フル (Full, manual) preserves codes 0–255. Try it for crushed shadows or highlights.
- リミテッド (Limited, manual) expands 16–235 to black and white. Try it for raised blacks. Clipped source detail cannot be recovered.

The top row contains 0, 8, 15, 16, 17, 24, 32, 64, 128, 192, 224, 234, 235, 236, 247, 255. The lower ramp spans 0–255. Limited maps 16 to 0, 128 to 130 and 235 to 255.

## Windows x64

Windows v0.2.0 recording preview. Start monitoring, then use Ctrl+R to start or stop MP4 recording. The default folder is Videos. [Stable v0.1.7](https://github.com/saburahu/uvc-monitor/releases/tag/v0.1.7)

[Controls and build instructions](windows/README.md) · [Windows test results](windows/TESTS.md)

For Windows 10/11 x64. Requires Media Foundation. Unsigned. Extract the ZIP and run UVCMonitor.exe. Start (開始) the synthetic test, or select a video device and press 形式取得 to query its modes. Confirm the format and audio before starting. Use Ctrl+Enter to start or stop, Ctrl+I to toggle controls, Ctrl+S for a native-size PNG and F11 for full screen.

## macOS

Use a Mac as a display for a console or other HDMI source connected through a USB capture device. Choose video and audio inputs independently, play in full screen, and capture native-size PNGs. The interface is in Japanese.

Apple Silicon targets macOS 14+, Intel macOS 12+. A Metal-capable GPU is required.

## Install

Use a Mac and a macOS-compatible UVC capture device. The synthetic test works without hardware. No additional drivers, packages or developer membership are required by the app.

**Build from source** with recent Xcode Command Line Tools and a macOS SDK. From the project root, run

```sh
./build.sh
# Apple Silicon
open "dist/v0.2.0/UVC Monitor.app"
# On Intel use open "dist/v0.2.0/intel/UVC Monitor.app" instead
```

For Intel builds use Xcode with Intel Swift compatibility libraries. To cross-compile on Apple Silicon, run `./build.sh x86_64` then `./Tests/run.sh x86_64 --verify-only`.

**For a packaged release**, put the ZIP and checksum for your Mac from the [release list](RELEASE.md) in one folder. Run `shasum -a 256 -c SHA256SUMS` for Apple Silicon or `shasum -a 256 -c SHA256SUMS-x86_64` for Intel. After an OK result, extract the archive and move the app to Applications. The builds are ad hoc signed and not notarized by Apple. You do not normally need to rebuild the app from source.

### Opening the app for the first time on Mac

Only proceed if you downloaded the archive from the official GitHub release, its SHA-256 matches, and you trust the source.

1. Try launching the app, then dismiss the unidentified-developer or notarization warning.
2. In System Settings, go to Privacy & Security and select **Open Anyway** in the Security section.
3. Review the second prompt and approve this app only if you trust it.

macOS remembers the exception for this app. There is no need to turn off system-wide protection. Stop if the file is damaged, malware is detected, or the checksum does not match. Managed Macs may not permit this option. See [Apple's instructions](https://support.apple.com/en-us/102445).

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

In v0.1.6 on one Hagibis unit, all 106 combinations matched the selected device settings, dimensions and sample format. After retesting, 105 were within 1% of the requested rate. At 1080p60, 420v delivered 59.997 fps and yuvs delivered 57.093 fps. See [measurements, interruption and retests](Tests/Results/Hagibis-0.1.6/README.md).

Delivery rate does not measure unique HDMI frames or end-to-end latency. USB bandwidth and audio routing can affect latency and sync. There is no custom drift compensation. Hardware testing used Apple Silicon on macOS 27.3.1.

## Troubleshooting

- After permission denial, review Camera and Microphone in System Settings → Privacy & Security and relaunch.
- If the source stalls, disconnects or is busy, check the signal and close competing apps. Stop, rescan (再検出), select the device and start again.
- For bug reports, include app and macOS versions, capture model and the three readings above. Omit serial numbers and private video.

## Privacy and testing

Preferences and device identifiers stay on your computer. PNGs and MP4s are saved where you choose. No network access, ads, purchases, accounts, streaming or copy protection bypass.

After building, run `./Tests/run.sh` in a logged-in graphical session. It verifies and extracts the archive, opens a synthetic window, briefly enters full screen and tests native-size PNG export. Device discovery is skipped.

[Release notes](RELEASE.md) · [Development and test log](WORKLOG.md)
