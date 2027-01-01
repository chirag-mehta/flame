#!/bin/bash
# Makes the README's pictures or the launch film. README.md says how.
set -euo pipefail
bloodshot=$(cd "${1:?Say where Bloodshot is}" && pwd)
what=${2:?Say pictures or film}
cd "$(dirname "$0")/.."
here=$PWD
material="$bloodshot/target/flame"

scripts/build.sh
mkdir -p "$material/pages" docs/images
build/Flame.app/Contents/MacOS/Flame screenshots "$material/pages"
cp build/Flame.iconset/icon_512x512.png "$material/mark.png"

cd "$bloodshot"
for name in flame_fire flame_keys flame_launch; do
    rm -rf "src/examples/flagship/$name"
    cp -R "$here/film/$name" src/examples/flagship/
    scripts/bloodshot build "$name"
done
if [[ ! -e "$material/fire.mp4" ]]; then
    target/flame_fire -o "$material/fire.mp4" --size 640x540 --scale 1 --fps 30 --crf 12 --no-verify --no-audio
fi
case "$what" in
pictures)
    for card in search folders websites answers actions menu windows snippets clipboard speed comparison; do
        target/flame_launch --set "card=$card" --still "$here/docs/images/$card.png"
    done ;;
film)
    if [[ ! -e "$material/keys.mp4" ]]; then
        BLOODSHOT_SPP=64 target/flame_keys -o "$material/keys.mp4" --size 1920x1080 --scale 1 --fps 60 --crf 10 --no-verify --no-audio
    fi
    target/flame_launch -o "$material/film.mp4" --fps 60 --crf 14 --no-verify
    # GitHub takes at most 10 MB.
    ffmpeg -loglevel error -y -i "$material/film.mp4" -c:v libx264 -preset slower -crf 25 -x264-params aq-mode=3:aq-strength=0.9 -pix_fmt yuv420p -c:a aac -b:a 160k -movflags +faststart "$here/docs/flame.mp4"
    # From the name to the thermometer.
    rm -rf "$material/loop"
    mkdir "$material/loop"
    ffmpeg -loglevel error -ss 8 -t 16 -i "$material/film.mp4" -vf "fps=15,scale=1120:-1:flags=lanczos" "$material/loop/%03d.png"
    img2webp -loop 0 -kmax 1 -lossy -q 70 -m 4 -d 67 "$material"/loop/*.png -o "$here/docs/images/flame.webp" ;;
*) echo "Say pictures or film" >&2; exit 1 ;;
esac
