#!/bin/bash
# Builds Flame, puts it in /Applications, adds the flame command and opens it. Run it again to update.
set -euo pipefail
cd "$(dirname "$0")"
stop() { echo "$1" >&2; exit 1; }

[[ "$(uname -sm)" == "Darwin arm64" ]] || stop "Flame needs a Mac with Apple silicon."
[[ "$(sw_vers -productVersion | cut -d. -f1)" -ge 15 ]] || stop "Flame needs macOS 15 or later."
xcrun --show-sdk-path > /dev/null 2>&1 || stop "Flame needs Apple's developer tools. Run: xcode-select --install"
export PATH="$PATH:$HOME/.blood/bin"
if ! command -v blood > /dev/null; then
    [[ -t 0 ]] || stop "Flame is written in Blood. Install it from https://github.com/anomalyco/blood, then run this again."
    read -rp "Flame is written in Blood, which isn't installed yet. Install it from blood-lang.org? [y/N] " answer
    [[ "$answer" == [yY]* ]] || stop "Nothing was installed."
    curl -fsSL https://blood-lang.org/install.sh | sh
fi
wanted=$(sed -n 's/^ *toolchain: "\(.*\)"$/\1/p' package.blood)
[[ -d "$HOME/.blood/toolchains/v${wanted:?}" ]] || blood toolchain install "$wanted"

scripts/build.sh

# Copy and check the new app before touching the old one.
app=/Applications/Flame.app
flame="$app/Contents/MacOS/Flame"
rm -rf "$app.new" "$app.old"
ditto build/Flame.app "$app.new"
codesign --verify --strict "$app.new"
# A normal quit lets Flame return a borrowed clipboard first.
running() { pgrep -f "^$flame" > /dev/null; }
osascript -l JavaScript -e 'ObjC.import("AppKit"); var all = $.NSRunningApplication.runningApplicationsWithBundleIdentifier("local.chirag.Flame"); for (var i = 0; i < all.count; i++) all.objectAtIndex(i).terminate' > /dev/null
for _ in {1..50}; do running || break; sleep .1; done
if running; then stop "Flame didn't quit, so it was not replaced."; fi
if [[ -e "$app" ]]; then mv "$app" "$app.old"; fi
mv "$app.new" "$app"

mkdir -p "$HOME/.local/bin"
if [[ ! -e "$HOME/.local/bin/flame" || -L "$HOME/.local/bin/flame" ]]; then ln -sfn "$flame" "$HOME/.local/bin/flame"; fi

if [[ -d "$app.old" ]]; then open -g "$app" --args --background; else open "$app"; fi
for _ in {1..50}; do
    if "$flame" doctor > build/doctor; then
        cat build/doctor
        rm -rf "$app.old"
        printf '\nFlame is installed. Press Command Space to open it.\n'
        exit 0
    fi
    sleep .2
done
if [[ -d "$app.old" ]]; then stop "The new Flame didn't answer. The last one is at $app.old"; fi
stop "Flame is installed in /Applications but didn't answer. Try opening it from there."
