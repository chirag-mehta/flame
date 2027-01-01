#!/bin/bash
# Makes what people download, in build/release: a disk image, a zip for install.sh, and their checksums.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/build.sh
out=build/release
mount=build/disk
if [[ -d "$mount" ]]; then hdiutil detach -quiet "$mount" 2> /dev/null || true; fi
rm -rf "$out"
mkdir -p "$out" "$mount"
ditto -c -k --keepParent build/Flame.app "$out/Flame.zip"

hdiutil create -quiet -size 24m -fs HFS+ -volname Flame "$out/open.dmg"
hdiutil attach -quiet -nobrowse -noautoopen -mountpoint "$mount" "$out/open.dmg"
ditto build/Flame.app "$mount/Flame.app"
ln -s /Applications "$mount/Applications"
build/Flame.app/Contents/MacOS/Flame --disk-image "$mount" Flame
# The image gets the app's icon. The flag in the middle says that it has one of its own.
cp build/Flame.app/Contents/Resources/Flame.icns "$mount/.VolumeIcon.icns"
xattr -wx com.apple.FinderInfo "0000000000000000040000000000000000000000000000000000000000000000" "$mount"
rm -rf "$mount/.fseventsd"
hdiutil detach -quiet "$mount"
hdiutil convert -quiet "$out/open.dmg" -format ULFO -o "$out/Flame.dmg"
rm "$out/open.dmg"
identity=$(codesign -dvv build/Flame.app 2>&1 | sed -n 's/^Authority=//p' | head -1)
if [[ -n "$identity" ]]; then codesign --sign "$identity" "$out/Flame.dmg"; fi
(cd "$out" && shasum -a 256 Flame.dmg Flame.zip > SHA256SUMS.txt && cat SHA256SUMS.txt && ls -l)
