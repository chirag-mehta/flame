#!/bin/bash
# Installs Flame, or updates it: gets the latest release, checks it, puts it in /Applications and opens it.
#
#     curl -fsSL https://raw.githubusercontent.com/chirag-mehta/flame/main/install.sh | bash
#
# In a copy of the repository, ./install.sh --build makes the app from the code there instead.
set -euo pipefail
stop() { echo "$1" >&2; exit 1; }

# Everything is in one function, so a download that breaks off halfway runs nothing.
install_flame() {
    [[ "$(uname -sm)" == "Darwin arm64" ]] || stop "Flame needs a Mac with Apple silicon."
    [[ "$(sw_vers -productVersion | cut -d. -f1)" -ge 15 ]] || stop "Flame needs macOS 15 or later."
    [[ -w /Applications ]] || stop "This account can't add apps to /Applications. Ask whoever looks after this Mac."

    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    if [[ "${1:-}" == "--build" ]]; then
        cd "$(dirname "${BASH_SOURCE[0]}")"
        scripts/build.sh
        new=build/Flame.app
    else
        local from=${FLAME_RELEASE:-https://github.com/chirag-mehta/flame/releases/latest/download}
        echo "Downloading Flame"
        curl -fsSL --retry 2 -o "$work/Flame.zip" "$from/Flame.zip" || stop "The download didn't work. Try again in a moment."
        curl -fsSL --retry 2 -o "$work/SHA256SUMS.txt" "$from/SHA256SUMS.txt" || stop "The download didn't work. Try again in a moment."
        (cd "$work" && grep ' Flame.zip$' SHA256SUMS.txt | shasum -a 256 --check --status) || stop "The download doesn't match its checksum, so it was not installed."
        ditto -x -k "$work/Flame.zip" "$work"
        new="$work/Flame.app"
    fi

    # Copy and check the new app before touching the old one.
    app=/Applications/Flame.app
    flame="$app/Contents/MacOS/Flame"
    rm -rf "$app.new" "$app.old"
    ditto "$new" "$app.new"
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
        if "$flame" doctor > "$work/doctor"; then
            cat "$work/doctor"
            if [[ -d "$app.old" ]]; then rm -rf "$app.old"; printf '\nFlame is up to date.\n'; else printf '\nFlame is open, and shows you around.\n'; fi
            return
        fi
        sleep .2
    done
    if [[ -d "$app.old" ]]; then stop "The new Flame didn't answer. The last one is at $app.old"; fi
    stop "Flame is installed in /Applications but didn't answer. Try opening it from there."
}

install_flame "$@"
