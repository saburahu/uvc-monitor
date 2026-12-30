#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
root="$PWD"
arch="${1:-$(uname -m)}"
case "$arch" in
  arm64) dir=dist/v0.1.7; minimum=14.0; sums=SHA256SUMS ;;
  x86_64)
    dir=dist/v0.1.7/intel; minimum=12.0; sums=SHA256SUMS-x86_64
    # Some standalone Command Line Tools lack Intel Swift compatibility archives.
    if [[ -z "${DEVELOPER_DIR:-}" && -d /Applications/Xcode.app/Contents/Developer ]]; then
      export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
    fi
    ;;
  *) echo "Usage: ./build.sh [arm64|x86_64]" >&2; exit 2 ;;
esac
mkdir -p "$dir"
cd "$dir"
a="UVC Monitor.app"
mkdir -p "$a/Contents/MacOS"
cp "$root/Info.plist" "$a/Contents/"
plutil -replace LSMinimumSystemVersion -string "$minimum" "$a/Contents/Info.plist"
mkdir -p AppIcon.iconset "$a/Contents/Resources"
for size in 16 32 128 256 512; do
    base="AppIcon.iconset/icon_${size}x${size}"
    sips -z "$size" "$size" "$root/Assets/AppIcon.png" --out "$base.png" >/dev/null
    sips -z "$((size*2))" "$((size*2))" "$root/Assets/AppIcon.png" --out "$base@2x.png" >/dev/null
done
iconutil -c icns AppIcon.iconset -o "$a/Contents/Resources/AppIcon.icns"
xcrun swiftc -swift-version 5 -target "${arch}-apple-macos${minimum}" -module-cache-path "$TMPDIR/uvc-module-cache" -O -parse-as-library "$root"/Sources/*.swift -o "$a/Contents/MacOS/UVCMonitor"
codesign --force --sign - --timestamp=none "$a"
codesign --verify --strict --deep "$a"
ditto -c -k --norsrc --noextattr --noacl --keepParent "$a" "UVC-Monitor-Mac-$arch.zip"
shasum -a 256 "UVC-Monitor-Mac-$arch.zip" > "$sums"
