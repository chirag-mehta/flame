#!/bin/bash
# Makes build/Flame.app.
set -euo pipefail
cd "$(dirname "$0")/.."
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
cp resources/Info.plist "$app/"
# The version is in package.blood. The build number is how many commits it holds, so it goes up with every one.
version=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
plutil -replace CFBundleShortVersionString -string "${version:?}" "$app/Info.plist"
if commit=$(git rev-parse --short HEAD 2>/dev/null); then
    if [[ -n "$(git status --porcelain)" ]]; then commit="$commit with uncommitted changes"; fi
    plutil -replace CFBundleVersion -string "$(git rev-list --count HEAD)" "$app/Info.plist"
    plutil -insert FlameCommit -string "$commit" "$app/Info.plist"
fi
mkdir -p build/Flame.iconset "$app/Resources"
"$app/MacOS/Flame" --icons build/Flame.iconset
iconutil -c icns build/Flame.iconset -o "$app/Resources/Flame.icns"
codesign --force --sign "${identity:--}" build/Flame.app
codesign --verify --strict build/Flame.app
