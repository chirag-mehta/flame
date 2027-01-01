#!/bin/bash
# Makes build/Flame.app. It needs Apple's developer tools and Blood, and says how to get them.
set -euo pipefail
cd "$(dirname "$0")/.."
stop() { echo "$1" >&2; exit 1; }

xcrun --show-sdk-path > /dev/null 2>&1 || stop "Building Flame needs Apple's developer tools. Run: xcode-select --install"
export PATH="$PATH:$HOME/.blood/bin"
if ! command -v blood > /dev/null; then
    [[ -t 0 ]] || stop "Flame is written in Blood. Install it from https://github.com/anomalyco/blood, then run this again."
    read -rp "Flame is written in Blood, which isn't installed yet. Install it from blood-lang.org? [y/N] " answer
    [[ "$answer" == [yY]* ]] || stop "Nothing was installed."
    curl -fsSL https://blood-lang.org/install.sh | sh
fi
wanted=$(sed -n 's/^ *toolchain: "\(.*\)"$/\1/p' package.blood)
[[ "$(blood --version)" == "blood ${wanted:?} "* || -d "$HOME/.blood/toolchains/v$wanted" ]] || blood toolchain install "$wanted"

identity=${FLAME_SIGN_IDENTITY:-}
pin="$HOME/Library/Application Support/Flame/signing-identity"
if [[ -z "$identity" && -e "$pin" ]]; then
    identity=$(cat "$pin")
    [[ "$identity" =~ ^[[:xdigit:]]{40}$ ]] || stop "Expected a signing certificate fingerprint in $pin"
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
mkdir -p build/Flame.iconset "$app/Resources/Licenses"
cp LICENSE "$app/Resources/Licenses/Flame.txt"
cp resources/licenses/* "$app/Resources/Licenses/"
"$app/MacOS/Flame" --icons build/Flame.iconset
iconutil -c icns build/Flame.iconset -o "$app/Resources/Flame.icns"
codesign --force --sign "${identity:--}" build/Flame.app
codesign --verify --strict build/Flame.app
