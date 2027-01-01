#!/bin/bash
# Opens Flame for the first time and takes a picture of every step. Only for a Mac that nobody uses: it installs Flame,
# presses keys and changes settings. GitHub runs it on a fresh one, see .github/workflows/checks.yml.
set -uo pipefail
cd "$(dirname "$0")/.."
[[ -n "${CI:-}" ]] || { echo "This changes the Mac it runs on, so it only runs on GitHub's." >&2; exit 1; }
folder=${1:?Say where the pictures go}
mkdir -p "$folder"
number=0
picture() { number=$((number + 1)); screencapture -x "$folder/$(printf %02d $number)-$1.png"; echo "$1"; }
press() { osascript -e "tell application \"System Events\" to key code $1 ${2:-}" > /dev/null; }
failed=0
expect() { if eval "$2"; then echo "ok: $1"; else echo "NOT ok: $1"; failed=1; fi; }

sw_vers; csrutil status
picture before
open build/release/Flame.dmg; sleep 5; picture disk-image
open /Volumes/Flame/Flame.app; sleep 4; picture opened-from-the-image
press 36; sleep 3; picture sent-to-the-image
expect "a copy on the disk image quits" '! pgrep -x Flame > /dev/null'
osascript -e 'tell application "Finder" to close every window'
hdiutil detach -quiet /Volumes/Flame

FLAME_RELEASE="file://$PWD/build/release" bash install.sh; sleep 1; picture hello
expect "Flame is in Applications" '[[ -d /Applications/Flame.app ]]'
press 36; sleep 2; picture keys
press 36; sleep .35; picture keys-pressed; sleep 2; picture access
expect "Spotlight let go of its keys" 'defaults read com.apple.symbolichotkeys AppleSymbolicHotKeys | grep -A1 "^ *64 " | grep -q "enabled = 0"'
press 36; sleep 5; picture accessibility-settings
sudo sqlite3 "/Library/Application Support/com.apple.TCC/TCC.db" "update access set auth_value = 2, auth_reason = 4 where client = 'local.chirag.Flame' and service = 'kTCCServiceAccessibility'; select client, service, auth_value from access where client like '%Flame%';"
sudo killall tccd; sleep .5; notifyutil -p com.apple.tcc.access.changed; sleep 1.2; picture access-granted; sleep 2.5; picture try
log show --last 12s --info --debug --predicate 'process == "tccd"' | grep -i "flame" | tail -30 | cut -c1-600
expect "Flame noticed Accessibility" '"$HOME/.local/bin/flame" doctor | grep -q "^access *on"'
press 49 "using command down"; sleep .25; picture pressed; sleep 1.5; picture things-to-try
press 125; press 36; sleep 1; picture first-answer
"$HOME/.local/bin/flame" doctor
expect "⌘ Space opened the launcher" '"$HOME/.local/bin/flame" doctor | grep -q "^keys *⌘Space for search.*, used"'
press 53; press 53; sleep 1; picture closed
press 49 "using command down"; sleep 3; picture opened-again
exit $failed
