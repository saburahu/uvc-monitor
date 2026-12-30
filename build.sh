#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p dist
cd dist
a="UVC Monitor.app"
mkdir -p "$a/Contents/MacOS"
cp ../Info.plist "$a/Contents/"
mkdir -p AppIcon.iconset "$a/Contents/Resources"
for size in 16 32 128 256 512; do
    base="AppIcon.iconset/icon_${size}x${size}"
    sips -z "$size" "$size" ../Assets/AppIcon.png --out "$base.png" >/dev/null
    sips -z "$((size*2))" "$((size*2))" ../Assets/AppIcon.png --out "$base@2x.png" >/dev/null
done
iconutil -c icns AppIcon.iconset -o "$a/Contents/Resources/AppIcon.icns"
swiftc -swift-version 5 -target arm64-apple-macos14.0 -module-cache-path "$TMPDIR/uvc-module-cache" -O -parse-as-library ../Sources/*.swift -o "$a/Contents/MacOS/UVCMonitor"
codesign --force --sign - --timestamp=none "$a"
codesign --verify --strict --deep "$a"
ditto -c -k --norsrc --noextattr --noacl --keepParent "$a" UVC-Monitor-arm64.zip
shasum -a 256 UVC-Monitor-arm64.zip > SHA256SUMS
