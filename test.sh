#!/bin/bash
# Everything runs at the same time. A step's output is shown only if it fails.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/logs
frameworks=(-fobjc-arc -framework Cocoa -framework Carbon -framework QuartzCore -framework Quartz -framework ApplicationServices -framework ImageIO -framework Security -lsqlite3)
names=() pids=()
run() {
    local name=$1; shift
    "$@" > "build/logs/$name" 2>&1 &
    names+=("$name") pids+=($!)
}
run blood blood test
run check blood check
run lint blood lint
clang "${frameworks[@]}" tests/host.m -o build/host-test
clang -fobjc-arc -framework Cocoa -framework Carbon tests/shortcuts.m -o build/shortcut-test
run shortcuts build/shortcut-test
for part in clipboard settings snippets windows search; do run "$part" build/host-test "$part"; done
failed=0
for i in "${!pids[@]}"; do
    if wait "${pids[$i]}"; then echo "ok     ${names[$i]}"
    else failed=1; echo "FAILED ${names[$i]}"; cat "build/logs/${names[$i]}"; fi
done
exit $failed
