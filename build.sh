#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
identity=${FLAME_SIGN_IDENTITY:-}
pin="$HOME/Library/Application Support/Flame/signing-identity"
if [[ -z "$identity" && -e "$pin" ]]; then
    identity=$(cat "$pin")
    if [[ ! "$identity" =~ ^[[:xdigit:]]{40}$ ]]; then
        echo "Expected a signing certificate fingerprint in $pin" >&2
        exit 1
    fi
fi
app=build/Flame.app/Contents
mkdir -p "$app/MacOS"
blood build flame.main -o "$app/MacOS/Flame"
cp Mac/Info.plist "$app/"
mkdir -p build/Flame.iconset "$app/Resources"
clang -fobjc-arc -framework Cocoa Mac/Icon.m -o build/icon
build/icon
iconutil -c icns build/Flame.iconset -o "$app/Resources/Flame.icns"
codesign --force --sign "${identity:--}" build/Flame.app
codesign --verify --strict build/Flame.app
