#!/bin/bash
# Test and build at the same time, then replace the installed Flame and ask it how it is doing.
set -euo pipefail
cd "$(dirname "$0")"
installed=/Applications/Flame.app
mkdir -p build/logs
./build.sh > build/logs/build 2>&1 & build=$!
./test.sh
wait $build || { cat build/logs/build; exit 1; }
running() { pgrep -f "^$installed/Contents/MacOS/Flame" > /dev/null; }
# A normal quit lets Flame return a borrowed clipboard first.
osascript -l JavaScript -e 'ObjC.import("AppKit"); var all = $.NSRunningApplication.runningApplicationsWithBundleIdentifier("local.chirag.Flame"); for (var i = 0; i < all.count; i++) all.objectAtIndex(i).terminate' > /dev/null
for _ in {1..50}; do running || break; sleep .1; done
if running; then echo "Flame didn't quit, so it was not replaced." >&2; exit 1; fi
rsync -a --delete build/Flame.app/ "$installed/"
codesign --verify --strict "$installed"
open -g "$installed" --args --background
for _ in {1..50}; do "$installed/Contents/MacOS/Flame" doctor > build/logs/doctor && break; sleep .2; done
cat build/logs/doctor
