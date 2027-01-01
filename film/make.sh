#!/bin/bash
# Makes the README's pictures or the launch film. README.md says how.
set -euo pipefail
bloodshot=$(cd "${1:?Say where Bloodshot is}" && pwd)
what=${2:?Say pictures or film}
cd "$(dirname "$0")/.."
here=$PWD
material="$bloodshot/target/flame"

scripts/build.sh
flame=build/Flame.app/Contents/MacOS/Flame
mkdir -p "$material/film" "$material/pages" docs/images
"$flame" play film/keys.txt "$material/film"
"$flame" screenshots "$material/pages"
cp build/Flame.iconset/icon_512x512.png "$material/mark.png"

cd "$bloodshot"
for name in flame_fire flame_launch; do
    rm -rf "src/examples/flagship/$name"
    cp -R "$here/film/$name" src/examples/flagship/
    scripts/bloodshot build "$name"
done
if [[ ! -e "$material/fire.mp4" ]]; then
    target/flame_fire -o "$material/fire.mp4" --size 640x540 --scale 1 --fps 30 --crf 12 --no-verify --no-audio
fi
case "$what" in
pictures)
    for card in search folders websites answers actions menu windows snippets clipboard comparison; do
        target/flame_launch --set "card=$card" --still "$here/docs/images/$card.png"
    done ;;
film)
    target/flame_launch -o "$material/film.mp4" --fps 60 --crf 16 --no-verify
    ffmpeg -loglevel error -y -i "$material/film.mp4" -c:v libx264 -preset slow -crf 25 -pix_fmt yuv420p -c:a copy -movflags +faststart "$here/docs/flame.mp4"
    # From the fire to the third search.
    rm -rf "$material/loop"
    mkdir "$material/loop"
    ffmpeg -loglevel error -ss 1.2 -t 13 -i "$here/docs/flame.mp4" -vf "fps=15,scale=1280:-1:flags=lanczos" "$material/loop/%03d.png"
    img2webp -loop 0 -kmax 1 -lossy -q 75 -m 4 -d 67 "$material"/loop/*.png -o "$here/docs/images/flame.webp" ;;
*) echo "Say pictures or film" >&2; exit 1 ;;
esac
