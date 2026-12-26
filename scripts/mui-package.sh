#!/bin/sh
# The MUI client as a drawer, an .lha and a .zip, in build/mui-package. $1: the
# program, build/amui/Amigram when left out (scripts/mui-morphos.sh makes it).
# Nothing is published from here. The archive, the drawer, the program and
# its $VER tag have the same name, as MorphOS-Storage asks, and not that of
# the Intuition program, or unpacking it would go over that one.
set -e
cd "$(dirname "$0")/.."
BIN=${1:-build/amui/Amigram}
LHA_BIN=${LHA_BIN:-"$HOME/amiga-dev/tools/lha-src/src/lha"}
OUT=build/mui-package
NAME=Amigram-MUI
D=$OUT/$NAME
BETA=$(sed -n 's/^#define TG_VERSION "\([0-9.]*\)".*/\1/p' \
    include/tg_version_mui.h)
[ -n "$BETA" ] || { echo "no version in include/tg_version_mui.h" >&2; exit 1; }
LHA=${NAME}_$BETA.lha
file "$BIN" | grep -q 'ELF 32-bit MSB.*PowerPC' || {
    echo "$BIN is no MorphOS program" >&2
    exit 1
}
sh scripts/mui-altivec-check.sh "$BIN"
rm -rf "$OUT"
mkdir -p "$D/Licences"
cp "$BIN" "$D/$NAME"
cp assets/icons/mui/Amigram.info "$D/$NAME.info"
cp assets/icons/mui/drawer.info "$D.info"
python3 scripts/catalog.py mui "$D/Catalogs" > /dev/null
cp docs/mui/README.txt docs/mui/$NAME.readme LICENSE "$D"
grep -q "^Version: *$BETA\$" "$D/$NAME.readme" || {
    echo "docs/mui/$NAME.readme is of another version" >&2
    exit 1
}
strings "$BIN" | grep -qF "VER: $NAME $BETA (" || {
    echo "$BIN is not $NAME $BETA" >&2
    exit 1
}
# the one beside the archive, for Aminet, which has no Homepage field and
# wants the name of the archive that this one takes the place of
sed -e '/^Homepage:/d' \
    -e "s,^Type: .*,&\\
Replaces:     comm/tcp/$NAME.lha," "$D/$NAME.readme" > "$OUT/$NAME.readme"
python3 scripts/mui-manual.py "$D/Manual"
cp third_party/ffmpeg/COPYING.LGPLv2.1 "$D/Licences/FFmpeg-LGPL-2.1.txt"
cp third_party/ffmpeg/README.amigram "$D/Licences/FFmpeg-README.txt"
cp third_party/opus/COPYING "$D/Licences/Opus.txt"
cp third_party/noto-emoji/NOTICE.txt "$D/Licences/Noto-Emoji.txt"
cp third_party/noto-emoji/LICENSE-Apache-2.0.txt "$D/Licences/Apache-2.0.txt"
cp third_party/noto-emoji/LICENSE-OFL-1.1.txt "$D/Licences/OFL-1.1.txt"
find "$D" -name '.*' -type f -delete
# FFS keeps thirty characters of a name
long=$(find "$D" | sed 's,.*/,,' | awk 'length($0) > 30')
[ -z "$long" ] || { echo "name too long: $long" >&2; exit 1; }
# files only: an entry for a drawer stops some archivers
(cd "$OUT" && find "$NAME" "$NAME.info" -type f | LC_ALL=C sort |
    tr '\n' '\0' | xargs -0 "$LHA_BIN" a "$LHA" > /dev/null)
"$LHA_BIN" t "$OUT/$LHA" > /dev/null
if "$LHA_BIN" v "$OUT/$LHA" |
    grep -qiE -e '-lhd-|telegram-|phone-code-hash'; then
    echo "a drawer entry or somebody's data in the archive" >&2
    exit 1
fi
# the same drawer for who has no LhA at hand
ZIP=${NAME}_$BETA.zip
(cd "$OUT" && find "$NAME" "$NAME.info" -type f | LC_ALL=C sort |
    zip -q -X -9 "$ZIP" -@)
unzip -tq "$OUT/$ZIP" > /dev/null
ls -l "$OUT/$LHA" "$OUT/$ZIP"
