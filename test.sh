#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
blood test
blood check
blood lint
clang -fobjc-arc -framework Cocoa -framework Carbon -framework QuartzCore -framework Quartz -framework ApplicationServices -framework ImageIO -framework Security -lsqlite3 tests/host.m -o build/host-test
build/host-test
clang -fobjc-arc -framework Cocoa -framework Carbon tests/shortcuts.m -o build/shortcut-test
build/shortcut-test
