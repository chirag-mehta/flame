#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
app=build/Flame.app/Contents
mkdir -p "$app/MacOS"
blood build flame.main -o "$app/MacOS/Flame"
cp Mac/Info.plist "$app/"
mkdir -p build/Flame.iconset "$app/Resources"
clang -fobjc-arc -framework Cocoa Mac/Icon.m -o build/icon
build/icon
iconutil -c icns build/Flame.iconset -o "$app/Resources/Flame.icns"
codesign --force --sign "${FLAME_SIGN_IDENTITY:--}" build/Flame.app
codesign --verify --strict build/Flame.app
