#!/bin/sh
# Tries the renderer of the animated stickers, frontends/mui/lottie.c, on the
# host: drawings whose pixels are known, damaged files, times, and a sheet of
# pictures to look at, build/lottie-sheet.png (with ffmpeg). The stickers are
# those in build/samples/*.tgs; without any, only the first part runs.
#   scripts/lottie-test.sh [how many damaged files]
set -e
cd "$(dirname "$0")/.."
B=build/lottie-test
SRC="frontends/mui/lottie.c frontends/mui/host_lottie.c"
mkdir -p $B/json
W="-std=c89 -pedantic -Wall -Wextra -Wshadow -Wconversion -Werror
    -Wno-overlength-strings -Wno-deprecated-declarations"
cc $W -g -O1 -fsanitize=address,undefined,float-cast-overflow \
    -fno-sanitize-recover=all \
    -o $B/checked $SRC -lm
cc $W -O2 -fno-tree-vectorize -o $B/fast $SRC -lm # as on a PowerPC
$B/checked test
$B/fast test
$B/fast harm
for f in build/samples/*.tgs; do
    [ -f "$f" ] || exit 0
    gunzip -c < "$f" > "$B/json/$(basename "$f" .tgs).json"
done
nice $B/checked strip $B/all.ppm 100 6 $B/json/*.json
nice $B/checked fuzz "${1:-3000}" 1 $B/json/*.json
nice $B/fast time 200 $B/json/*.json
nice $B/fast time 32 $B/json/*.json | tail -1
if command -v ffmpeg >/dev/null; then
    $B/fast strip $B/sheet.ppm 128 8 $B/json/*.json
    ffmpeg -v error -y -i $B/sheet.ppm \
        -vf "untile=1x32,tile=2x16" build/lottie-sheet.png 2>/dev/null ||
        ffmpeg -v error -y -i $B/sheet.ppm build/lottie-sheet.png
    echo "look at build/lottie-sheet.png"
fi
