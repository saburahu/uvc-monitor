#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p dist
cd dist
a="UVC Monitor.app"
mkdir -p "$a/Contents/MacOS"
cp ../Info.plist "$a/Contents/"
swiftc -swift-version 5 -target arm64-apple-macos14.0 -module-cache-path "$TMPDIR/uvc-module-cache" -O -parse-as-library ../Sources/*.swift -o "$a/Contents/MacOS/UVCMonitor"
codesign --force --sign - --timestamp=none "$a"
codesign --verify --strict --deep "$a"
ditto -c -k --norsrc --noextattr --noacl --keepParent "$a" UVC-Monitor-arm64.zip
shasum -a 256 UVC-Monitor-arm64.zip > SHA256SUMS
