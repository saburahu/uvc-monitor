# UVC Monitor 0.1.6 — release candidate

Local draft. One Hagibis unit tested. ローカル候補版です。

- Apple Silicon / macOS 14+ / Japanese UI
- UVC video, optional audio monitoring through the default output, native-size PNG snapshots, synthetic color bars
- Ad hoc signed, no notarization. Build from source if Gatekeeper blocks launch.
- No latency measurements or guarantees for other units. See WORKLOG.md.

Upload only UVC-Monitor-arm64.zip and SHA256SUMS from dist after testing. Regenerate checksums and retest after any rebuild.
- Added requested vs active format verification and independent sample delivery diagnostics.
- Added the color-bar monitor app icon for standard and Retina displays.
- Set mode directly at startup and keep preview running on readback mismatch.
- Added persistent original, 16:9 and 4:3 display options.
- Prefer native sample delivery for common uncompressed pixel formats, with a default-output fallback.
