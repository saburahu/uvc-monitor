#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../dist"
arch="${1:-$(uname -m)}"
case "$arch" in
  arm64) sums=SHA256SUMS; minimum=14.0 ;;
  x86_64) cd intel; sums=SHA256SUMS-x86_64; minimum=12.0 ;;
  *) exit 2 ;;
esac
shasum -a 256 -c "$sums"
dir=$(mktemp -d "$TMPDIR/uvc-test.XXXXXX")
ditto -x -k "UVC-Monitor-$arch.zip" "$dir"
codesign --verify --deep --strict "$dir/UVC Monitor.app"
bundle="$dir/UVC Monitor.app/Contents"
test "$(lipo -archs "$bundle/MacOS/UVCMonitor")" = "$arch"
test "$(plutil -extract LSMinimumSystemVersion raw "$bundle/Info.plist")" = "$minimum"
xcrun vtool -show-build "$bundle/MacOS/UVCMonitor" | grep -F "minos $minimum"
if [[ "${2:-}" == "--verify-only" ]]; then exit 0; fi
open -n "$dir/UVC Monitor.app" --args --self-test "$dir"
for i in {1..40}; do
  if [[ -f "$dir/result" ]]; then break; fi
  sleep 1
done
cat "$dir/result"
grep -q PASS "$dir/result"
sips -g pixelWidth -g pixelHeight -g profile "$dir/pattern.png" | tee "$dir/info"
grep 'pixelWidth: 1920' "$dir/info"
grep 'pixelHeight: 1080' "$dir/info"
cp "$dir/pattern.png" pattern.png
