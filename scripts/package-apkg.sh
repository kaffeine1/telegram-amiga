#!/bin/sh
# Makes the APKG packages (arospkg, the package manager of AROS and its
# PkgManager) of an Amigram release, from the AROS zips already published
# on GitHub, so the bytes inside are the ones users get everywhere else.
#
#   sh scripts/package-apkg.sh 1.0
#   sh scripts/package-apkg.sh 0.9 beta   (the word only for the betas)
#
# Needs: gh (signed in), python3 >= 3.11, unzip, and apkg-pack.pyz in
# $APKG_PACK (default ~/amiga-dev/tools/apkg-pack/apkg-pack.pyz; see
# https://github.com/tomaszstaniak/arospkg/blob/main/docs/guide/authoring.md).
# Output in build/apkg-<version>/: one Amigram-<version>-<lane>-apkg.zip per
# AROS lane, to be uploaded unchanged to its GitHub release and then
# submitted with "apkg-pack submit <url> --pr".
#
# A catalogue variant is (id, arch, abi), so there is one package per CPU
# and ABI: i386 v0, x86_64 v11 (AROS One), x86_64 v1 and aarch64 v1, the
# last two built for AROS of 2026-11-24 or later. The older ARM package
# (AROS before 2026-11-24) has no place in the catalogue.
#
# Two changes against the GitHub zip, both outside the program:
# - the drawer is called Amigram (apkg installs it as SYS:Packages/amigram);
# - Amigram.info is a TOOL icon instead of a PROJECT one: apkg starts a
#   Workbench program from its own icon and refuses a project icon. On AROS
#   there is no TUI icon, so nothing else depends on the project type.
set -eu

VERSION=${1:?version, e.g. 0.9}
# The word in the release tags: "beta" up to 0.9, none from 1.0.
case $VERSION in
    0.*) CHANNEL=${2-beta} ;;
    *)   CHANNEL=${2-} ;;
esac
REVISION=${REVISION:-1}
APKG_PACK=${APKG_PACK:-$HOME/amiga-dev/tools/apkg-pack/apkg-pack.pyz}
REPO=kaffeine1/telegram-amiga
cd "$(dirname "$0")/.."
OUT=build/apkg-$VERSION
PY=python3

[ -f "$APKG_PACK" ] || { echo "ERROR: apkg-pack.pyz not found at $APKG_PACK" >&2; exit 1; }
rm -rf "$OUT"; mkdir -p "$OUT"

# lane  release-tag-prefix  arch  abi  C runtime libraries the program opens
LANES='aros-i386 aros-i386 i386 v0 crt.library,stdlib.library
aros-x86_64 aros-x86_64 x86_64 v11 crt.library,stdlib.library
aros-x86_64-v1 aros-x86_64-v1 x86_64 v1 posixc.library,stdc.library,stdcio.library
aros-arm64-new aros-arm64-new aarch64 v1 posixc.library,stdc.library,stdcio.library'

# Set the Workbench type of a PNG icon (icOn chunk, tag 0x8000100f) and
# recompute the chunk's CRC. 3 = WBTOOL.
icon_to_tool() {
  $PY -I - "$1" <<'EOF'
import struct, sys, zlib
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
if d[:8] != b'\x89PNG\r\n\x1a\n':
    sys.exit('not a PNG icon: ' + p)
i, done = 8, False
while i + 8 <= len(d):
    n = int.from_bytes(d[i:i+4], 'big'); tag = bytes(d[i+4:i+8])
    if tag == b'icOn':
        j, end = i + 8, i + 8 + n
        while j + 8 <= end:
            attr = int.from_bytes(d[j:j+4], 'big')
            if attr in (0x80001008, 0x8000100a, 0x8000100b):
                j = d.index(0, j + 4) + 1; continue
            if attr == 0x8000100f:
                d[j+4:j+8] = (3).to_bytes(4, 'big'); done = True
            j += 8
        crc = zlib.crc32(bytes(d[i+4:end])) & 0xffffffff
        d[end:end+4] = crc.to_bytes(4, 'big')
        break
    i += 12 + n
if not done:
    sys.exit('no TYPE in the icOn chunk of ' + p)
open(p, 'wb').write(d)
EOF
}

echo "$LANES" | while read -r lane tagp arch abi libs; do
  tag=$tagp-${CHANNEL:+$CHANNEL-}$VERSION
  work=$OUT/work-$lane
  mkdir -p "$work/dl" "$work/pkg"
  gh release download "$tag" -R $REPO -p "Amigram-$lane-*.zip" -D "$work/dl"
  zip=$(ls "$work/dl"/*.zip)
  unzip -q "$zip" -d "$work/dl/x"
  top=$(cd "$work/dl/x" && ls -d Amigram-*/ | tr -d /)
  mv "$work/dl/x/$top" "$work/pkg/Amigram"
  mv "$work/dl/x/$top.info" "$work/pkg/Amigram.info"
  icon_to_tool "$work/pkg/Amigram/Amigram.info"

  req=""
  if [ "$libs" != "-" ]; then
    for l in $(echo "$libs" | tr , ' '); do
      req="$req
[[requires_system]]
type = \"library\"
id   = \"$l\"
"
    done
  fi
  case "$lane" in
    aros-x86_64-v1|aros-arm64-new) when='"Needs an AROS built on 2026-11-24 or later (current nightlies, AROS.games).",' ;;
    aros-x86_64) when='"For AROS One x86_64 and other ABIv11 systems.",' ;;
    *) when='' ;;
  esac
  cat > "$work/pkg/Amigram.arospkg.toml" <<EOF
id              = "amigram"
version         = "$VERSION"
revision        = $REVISION
summary         = "Telegram client with a native Intuition interface"
category        = "network/chat"
license         = "GPL-3.0-or-later; Noto Emoji glyphs Apache-2.0"
kind            = "app"
arch            = "$arch"
abi             = "$abi"
subdir          = "Amigram"
icon            = "Amigram.info"
depends         = []
depends_checked = true
post_install_notes = [
  $when
  "Start the network (AROSTCP) before Amigram, then sign in with the QR code or your phone number.",
  "Update Amigram with PkgManager. The manuals are in its drawer, as text and as AmigaGuide (Help in the Amigram menu opens them).",
]
$req
[source]
repository = "https://github.com/$REPO"
revision   = "$tag"

[launch]
executable = "Amigram"
mode       = "workbench"
EOF
  $PY "$APKG_PACK" check "$work/pkg/Amigram"
  out=$OUT/Amigram-$VERSION-$lane-apkg.zip
  SOURCE_DATE_EPOCH=$(git log -1 --format=%ct "$tag^{commit}" 2>/dev/null || date +%s) \
    $PY "$APKG_PACK" build "$work/pkg/Amigram" --output "$out"
  $PY "$APKG_PACK" check "$out"
  echo "ok $out"
done
( cd "$OUT" && shasum -a 256 *.zip > SHA256SUMS-apkg.txt && cat SHA256SUMS-apkg.txt )
