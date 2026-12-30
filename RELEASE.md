# UVC Monitor 0.1.3 — release candidate

Local draft. Hold publication until hardware validation. 実機確認前のローカル候補版です。

- Apple Silicon / macOS 14+ / Japanese UI
- UVC video, optional audio monitoring through the default output, native-size PNG snapshots, synthetic color bars
- Ad hoc signed, no notarization. Build from source if Gatekeeper blocks launch.
- No verified device compatibility, resolution, frame rate or latency claims. See WORKLOG.md.

Upload only UVC-Monitor-arm64.zip and SHA256SUMS from dist after testing. Regenerate checksums and retest after any rebuild.
- Added requested vs active format verification and independent sample delivery diagnostics.
- Added the color-bar monitor app icon for standard and Retina displays.
- Apply capture mode after graph setup and retry on device readback mismatch.
