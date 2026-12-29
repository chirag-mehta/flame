#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
app="$PWD/build/Flame.app/Contents/MacOS/Flame"
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
ln -s "$app" "$fixture/flame"
config="$fixture/Library/Application Support/Flame"
studio="$fixture/Documents/Orchid"
mkdir -p "$config" "$studio/Assets" "$fixture/repo/node_modules/Orchid/Assets"
for i in {1..40}; do mkdir -p "$fixture/repo/$i/Orchid/Assets"; done
touch "$studio/Assets/catalog-fixture-79223.sql"
printf '%s\n' "$fixture/repo" "$studio/Assets" "$fixture/missing" > "$config/roots.txt"
export HOME="$fixture"
"$fixture/flame" index > "$fixture/scan.json"
test "$(plutil -extract unavailable.0 raw "$fixture/scan.json")" = "$fixture/missing"
queries=('orchid assets' 'assets orchid' 'Orchid/Assets' 'orch  ass' 'orchid catalog-fixture-79223.sql')
"$fixture/flame" results "${queries[@]}" > "$fixture/results"
i=0
while IFS= read -r report; do
    expected="$studio/Assets"
    if [ "$i" = 4 ]; then expected="$expected/catalog-fixture-79223.sql"; fi
    for phase in local settled; do
        actual=$(printf '%s' "$report" | plutil -extract "$phase.0.value" raw -)
        if [ "$actual" != "$expected" ]; then
            echo "${queries[$i]} ($phase): expected $expected, got $actual" >&2
            exit 1
        fi
    done
    i=$((i+1))
done < "$fixture/results"
test "$i" = "${#queries[@]}"
echo "Passed $i searches before and after Spotlight"
