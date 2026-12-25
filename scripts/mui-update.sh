#!/bin/sh
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The signed update of the MUI program, for its own "Update"
# (include/tg_update.h): the program, one catalog a language and the
# manifest that names them, in build/mui-update/<version>. $1: the program,
# build/amui/Amigram when left out. The version is that of
# include/tg_version_mui.h. Nothing is posted from here.
set -eu
cd "$(dirname "$0")/.."
BIN=${1:-build/amui/Amigram}
KEY=${KEY:-"$HOME/.config/amigram-release/update-key.pem"}
VERSION=$(sed -n 's/^#define TG_VERSION "\([0-9.]*\)".*/\1/p' \
    include/tg_version_mui.h)
[ -n "$VERSION" ] || { echo "no version in include/tg_version_mui.h" >&2; exit 1; }
[ -r "$KEY" ] || { echo "no private key at $KEY" >&2; exit 1; }
want=$(openssl rsa -in "$KEY" -noout -modulus 2>/dev/null |
    sed 's/Modulus=//' | tr 'A-F' 'a-f')
have=$(sed -n '/tg_update_release_modulus/,/};/p' include/tg_update_key.h |
    grep -o '0x[0-9a-f][0-9a-f]' | sed 's/0x//' | tr -d '\n')
[ -n "$want" ] && [ "$want" = "$have" ] || {
    echo "the key does not match include/tg_update_key.h" >&2; exit 1; }
strings "$BIN" | grep -qx 'morphos-mui' || {
    echo "$BIN is not the MUI program" >&2; exit 1; }
strings "$BIN" | grep -qF "Amigram-MUI $VERSION (" || {
    echo "$BIN is not Amigram $VERSION" >&2; exit 1; }
python3 scripts/catalog.py check > /dev/null || {
    echo "Catalogs/ out of date: python3 scripts/catalog.py all" >&2; exit 1; }
OUT=build/mui-update/$VERSION
CATALOGS=build/mui-catalogs
rm -rf "$OUT" "$CATALOGS"
python3 scripts/catalog.py mui "$CATALOGS" > /dev/null
mkdir -p "$OUT"
manifest=$OUT/Amigram-MorphOS-update-$VERSION.txt
printf 'Amigram update 1\nversion %s\n' "$VERSION" > "$manifest"
entry() { # its key, the file, its name in the channel
    cp "$2" "$OUT/$3"
    printf '%s %s %s %s\n' "$1" "$3" "$(wc -c < "$2" | tr -d ' ')" \
        "$(shasum -a 256 "$2" | cut -d' ' -f1)" >> "$manifest"
}
entry morphos-mui "$BIN" "Amigram-MorphOS-$VERSION"
for c in "$CATALOGS"/*/amigram.catalog; do
    tag=$(basename "$(dirname "$c")")
    entry "cat-$tag" "$c" "Amigram-MorphOS-$VERSION-$tag.catalog"
done
openssl dgst -sha256 -sign "$KEY" -out "$OUT/.sig" "$manifest"
printf 'signature %s\n' "$(xxd -p "$OUT/.sig" | tr -d '\n')" >> "$manifest"
rm -f "$OUT/.sig"
[ "$(wc -c < "$manifest")" -le 4095 ] || {
    echo "the manifest is too long" >&2; exit 1; }
ls -l "$OUT"
echo "Post them, the manifest last, then a post with these words, and with"
echo "\"Amigram\" and the newest version of the others (tg_version_mui.h):"
echo "Amigram for MorphOS $VERSION"
