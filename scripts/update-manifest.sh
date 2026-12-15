#!/bin/sh
# Builds the signed update of a release, for Amigram's own update
# (include/tg_update.h): one program per platform and the manifest that
# names them, signed with the release key.
#
#   sh scripts/update-manifest.sh <version> [private-key.pem]
#
# The key defaults to ~/.config/amigram-release/update-key.pem and must be
# the one whose public half is in include/tg_update_key.h. Output goes to
# build/human-releases/update-<version>/: post the programs in the update
# channel first and the manifest last, then the "Amigram <version>"
# announcement. The binaries are the ones the packaging takes (same
# variables to point elsewhere); the window updates with Update, the text
# client (the 68000 one too) with /update yes. The catalogs of the
# translations go with them.
set -eu
cd "$(dirname "$0")/.." || exit 1
VERSION=${1:?usage: sh scripts/update-manifest.sh <version> [key.pem]}
KEY=${2:-"$HOME/.config/amigram-release/update-key.pem"}
OUT=build/human-releases/update-$VERSION

case "$VERSION" in
    *[!0-9.]*|.*|"") echo "bad version: $VERSION" >&2; exit 1 ;;
esac
[ -r "$KEY" ] || { echo "no private key at $KEY" >&2; exit 1; }

# The key that signs must be the one the clients check.
want=$(openssl rsa -in "$KEY" -noout -modulus 2>/dev/null | sed 's/Modulus=//' | tr 'A-F' 'a-f')
have=$(sed -n '/tg_update_release_modulus/,/};/p' include/tg_update_key.h | grep -o '0x[0-9a-f][0-9a-f]' | sed 's/0x//' | tr -d '\n')
[ -n "$want" ] && [ "$want" = "$have" ] || {
    echo "the key does not match include/tg_update_key.h" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$OUT"
manifest="$OUT/Amigram-update-$VERSION.txt"
printf 'Amigram update 1\nversion %s\n' "$VERSION" > "$manifest.part"

lane() { # $1 lane, $2 binary
    bin=$2
    [ -f "$bin" ] || { echo "missing $bin" >&2; exit 1; }
    # A lane longer than 15 letters makes every client refuse the whole
    # manifest (TG_UPDATE_LANE_MAX in include/tg_update.h).
    [ "${#1}" -le 15 ] || { echo "lane $1: 15 letters at most" >&2; exit 1; }
    # The two ARM programs look alike to everything but the name of the
    # lane each asks for (tg_update_lane): the one built on the AROS
    # headers of 2026-11-24 or later carries "aros-arm64-new".
    case "$1" in
    aros-aarch64)
        if strings "$bin" | grep -qx "aros-arm64-new"; then
            echo "$bin is built for the new ARM systems, not for aros-aarch64" >&2; exit 1
        fi ;;
    aros-arm64-new)
        strings "$bin" | grep -qx "aros-arm64-new" || {
            echo "$bin is not built on the new ARM headers" >&2; exit 1; } ;;
    # The same for x86_64: the ABIv1 program carries "aros-x86_64-v1".
    aros-x86_64)
        if strings "$bin" | grep -qx "aros-x86_64-v1"; then
            echo "$bin is built for x86_64 ABIv1, not for aros-x86_64 (ABIv11)" >&2; exit 1
        fi ;;
    aros-x86_64-v1)
        strings "$bin" | grep -qx "aros-x86_64-v1" || {
            echo "$bin is not built on the x86_64 ABIv1 headers" >&2; exit 1; } ;;
    esac
    strings "$bin" | grep -q "Amigram $VERSION" || {
        echo "$bin does not say Amigram $VERSION" >&2; exit 1; }
    name="Amigram-$VERSION-$1"
    cp -p "$bin" "$OUT/$name"
    size=$(wc -c < "$OUT/$name" | tr -d ' ')
    sum=$(shasum -a 256 "$OUT/$name" | cut -d' ' -f1)
    printf '%s %s %s %s\n' "$1" "$name" "$size" "$sum" >> "$manifest.part"
}
lane os3 "${AMIGAOS3_BINARY:-build/amigaos3-clib2/Amigram}"
lane os3-68000 "${AMIGAOS3_68000_BINARY:-build/amigaos3-68000-lowmem/Amigram}"
lane os4 "${AMIGAOS4_BINARY:-build/amigaos4/Amigram}"
lane morphos "${MORPHOS_BINARY:-build/morphos-cross/Amigram}"
lane aros-i386 "${AROS_I386_BINARY:-build/aros-i386-abiv0/Amigram}"
lane aros-x86_64 "${AROS_X86_64_BINARY:-build/aros-x86_64/Amigram}"
lane aros-aarch64 "${AROS_AARCH64_BINARY:-build/aros-aarch64/Amigram}"
lane aros-arm64-new "${AROS_ARM64_NEW_BINARY:-build/aros-arm64-new/Amigram}"
lane aros-x86_64-v1 "${AROS_X86_64_V1_BINARY:-build/aros-x86_64-v1/Amigram}"

# The translations: for each language its catalog (cat-<name>, for the
# packages with the window) and the smaller one of the 68000 text client
# (catt-<name>). <name> is the translation's file name and only tells the
# lines apart; the client reads the language from the catalog itself.
python3 scripts/catalog.py check >/dev/null || {
    echo "Catalogs/ out of date: python3 scripts/catalog.py all" >&2; exit 1; }
python3 scripts/catalog.py text-client "$OUT/.text" >/dev/null
catalog() { # $1 line's key, $2 catalog file, $3 name in the channel
    [ -f "$2" ] || { echo "missing $2" >&2; exit 1; }
    cp -p "$2" "$OUT/$3"
    size=$(wc -c < "$OUT/$3" | tr -d ' ')
    sum=$(shasum -a 256 "$OUT/$3" | cut -d' ' -f1)
    printf '%s %s %s %s\n' "$1" "$3" "$size" "$sum" >> "$manifest.part"
}
for ct in locale/*.ct; do
    [ -f "$ct" ] || continue
    tag=$(basename "$ct" .ct)
    case "$tag" in
        *[!a-z0-9]*|""|???????????*)
            echo "$ct: name it with up to ten letters a-z, 0-9" >&2; exit 1 ;;
    esac
    language=$(sed -n 's/^## language //p' "$ct" | head -1)
    # The client matches the line to the Locale preferences by the
    # language's name without accents (tg_locale_fold): the file is named so.
    folded=$(printf '%s' "$language" | python3 -c '
import sys, unicodedata
raw = sys.stdin.buffer.read()
try:
    s = raw.decode("utf-8")
except UnicodeDecodeError:
    s = raw.decode("latin-1")
s = s.lower().translate(str.maketrans("\u00f8\u00e6\u00df\u00f0\u00fe", "oasdt"))
s = unicodedata.normalize("NFKD", s)
print("".join(c for c in s if c.isascii() and c.isalnum()))')
    [ "$folded" = "$tag" ] || {
        echo "$ct: name it $folded.ct, its language without accents" >&2; exit 1; }
    catalog "cat-$tag" "Catalogs/$tag/amigram.catalog" \
        "Amigram-$VERSION-$tag.catalog"
    catalog "catt-$tag" "$OUT/.text/$tag/amigram.catalog" \
        "Amigram-$VERSION-$tag-text.catalog"
done
rm -rf "$OUT/.text"

# The 0.7 clients read a manifest of 32 lines and 4095 bytes at most: a
# longer one would leave them unable to update at all. Nine programs and
# two catalogs a language: eleven languages at most, until the catalogs
# move to a manifest of their own.
lines=$(wc -l < "$manifest.part" | tr -d ' ')
bytes=$(wc -c < "$manifest.part" | tr -d ' ')
if [ "$lines" -gt 34 ] || [ "$bytes" -gt 3560 ]; then
    echo "manifest too long for the 0.7 clients: $lines lines, $bytes bytes" >&2
    echo "(32 programs and catalogs at most, 3560 bytes before the signature)" >&2
    exit 1
fi
openssl dgst -sha256 -sign "$KEY" -out "$OUT/.sig" "$manifest.part"
openssl rsa -in "$KEY" -pubout -out "$OUT/.pub" 2>/dev/null
openssl dgst -sha256 -verify "$OUT/.pub" -signature "$OUT/.sig" "$manifest.part" >/dev/null
{ cat "$manifest.part"; printf 'signature %s\n' "$(xxd -p "$OUT/.sig" | tr -d '\n')"; } > "$manifest"
rm -f "$manifest.part" "$OUT/.sig" "$OUT/.pub"

echo "Signed update $VERSION in $OUT. Post in the update channel, in this order:"
ls "$OUT" | grep -v "^Amigram-update-" | sed 's/^/  /'
echo "  Amigram-update-$VERSION.txt   (last)"
echo "then the announcement \"Amigram $VERSION\"."
