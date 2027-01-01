#!/bin/bash
# Saves a picture of every page, and of what every key does. Take a set before and after a change, and compare them:
#
#     scripts/pictures.sh /tmp/before
#     scripts/pictures.sh /tmp/after
#     diff -rq /tmp/before /tmp/after
set -euo pipefail
to=${1:?Say which folder the pictures go in}
mkdir -p "$to"
to=$(cd "$to" && pwd)
cd "$(dirname "$0")/.."
flame="$PWD/build/Flame.app/Contents/MacOS/Flame"
running=()
mkdir -p "$to/pages"
"$flame" screenshots "$to/pages" & running+=($!)
for script in tests/keys/*.txt; do
    name=$(basename "$script" .txt)
    mkdir -p "$to/$name"
    "$flame" play "$script" "$to/$name" & running+=($!)
done
for each in "${running[@]}"; do wait "$each"; done
echo "$(find "$to" -name '*.png' | wc -l | tr -d ' ') pictures in $to"
