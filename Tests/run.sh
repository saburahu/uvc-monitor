#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../dist"
shasum -a 256 -c SHA256SUMS
dir=$(mktemp -d "$TMPDIR/uvc-test.XXXXXX")
ditto -x -k UVC-Monitor-arm64.zip "$dir"
codesign --verify --deep --strict "$dir/UVC Monitor.app"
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
