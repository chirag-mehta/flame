#!/bin/bash
# Test, build, replace the installed Flame and ask it how it is doing.
set -euo pipefail
cd "$(dirname "$0")"
installed=/Applications/Flame.app
./test.sh
./build.sh
# Copy and check the new app before touching the old one.
rm -rf "$installed.new" "$installed.old"
ditto build/Flame.app "$installed.new"
codesign --verify --strict "$installed.new"
running() { pgrep -f "^$installed/Contents/MacOS/Flame" > /dev/null; }
# A normal quit lets Flame return a borrowed clipboard first.
osascript -l JavaScript -e 'ObjC.import("AppKit"); var all = $.NSRunningApplication.runningApplicationsWithBundleIdentifier("local.chirag.Flame"); for (var i = 0; i < all.count; i++) all.objectAtIndex(i).terminate' > /dev/null
for _ in {1..50}; do running || break; sleep .1; done
if running; then echo "Flame didn't quit, so it was not replaced." >&2; exit 1; fi
if [[ -e "$installed" ]]; then mv "$installed" "$installed.old"; fi
mv "$installed.new" "$installed"
open -g "$installed" --args --background
for _ in {1..50}; do
    if "$installed/Contents/MacOS/Flame" doctor > build/doctor; then cat build/doctor; rm -rf "$installed.old"; exit 0; fi
    sleep .2
done
echo "The new Flame didn't answer. The last one is at $installed.old" >&2
exit 1
