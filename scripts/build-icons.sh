#!/bin/sh
# Regenerates the launcher icons of every lane from Carlo Spadoni's versions
# of our icon in assets/icons/carlo-spadoni/. The result is committed, so this only runs
# when the artwork or the icon scripts change. The OS3 step needs Pillow:
# PYTHON=/path/to/python-with-pillow scripts/build-icons.sh
#
# Every lane gets Amigram.info (the program, a PROJECT icon whose
# DefaultTool is the binary and whose stack is 1 MB, less on the 68k),
# Amigram-TUI.info
# (the SAME bytes: the file name alone picks the console client) and
# drawer.info, which the packaging places next to the drawer under the
# drawer's own name.
set -e
cd "$(dirname "$0")/.."
PY=${PYTHON:-python3}
SRC=assets/icons/carlo-spadoni
OUT=assets/icons

mkdir -p "$OUT/amigaos4" "$OUT/amigaos3" "$OUT/amigaos3-68000" "$OUT/morphos" "$OUT/aros"

# AmigaOS 4: classic + ARGB, as drawn; only the launcher fields change.
"$PY" scripts/make_gui_icon.py "$SRC/OS4/OS4-1.info" "$OUT/amigaos4/Amigram.info" --project
"$PY" scripts/make_gui_icon.py "$SRC/OS4/OS4-2.info" "$OUT/amigaos4/drawer.info" --drawer

# AmigaOS 3.x: an OS3.5 colour icon (256 colours, rim matted over the
# Workbench grey, the drawing with its alpha in ARGB chunks too) with a planar
# fallback for 3.1. The program icon is the 64 pixel AmigaOS 4 drawing shrunk
# to 44 pixels on a 46 pixel frame, the size of Carlo's 3.x drawings: at 64 it
# was too big on a Vampire's Workbench, and his 46 pixel program drawing
# showed a dark, broken outline there that the shrunk one does not have. The
# 68000 build asks for 384 KB of stack, not 1 MB: a 2 MB machine cannot
# spare the megabyte and the binary's cookie says so. The 68020+ build asks
# for 512 KB: the GUI's deepest use measured on a stock A1200 was 24 KB, and
# the megabyte no longer fitted beside the binary on an 8 MB machine.
"$PY" scripts/make_os35_icon.py "$SRC/OS4/OS4-1.info" "$OUT/amigaos3/Amigram.info" --project --frameless --colors 256 --size 44 --canvas 46 --stack 524288
# The drawer keeps the cabinet Carlo drew for 3.x (46 pixels, his call). Its
# four-pen image (3.0/3.1, four-colour Workbenches) is drawn with --planar
# ordered: dithered by error diffusion, the shaded cabinet was a cloud of
# stray pixels on a stock A1200.
"$PY" scripts/make_os35_icon.py "$SRC/OS3/OS3-2.info" "$OUT/amigaos3/drawer.info" --drawer --frameless --colors 256 --stack 524288 --planar ordered
"$PY" scripts/make_os35_icon.py "$SRC/OS4/OS4-1.info" "$OUT/amigaos3-68000/Amigram.info" --project --frameless --colors 256 --size 44 --canvas 46 --stack 393216
"$PY" scripts/make_os35_icon.py "$SRC/OS3/OS3-2.info" "$OUT/amigaos3-68000/drawer.info" --drawer --frameless --colors 256 --stack 393216 --planar ordered

# MorphOS and AROS: PNG icons, the icOn chunk rewritten.
# In the MorphOS set Carlo drew the DRAWER as Mos1 and the program badge as
# Mos2, the other way round from his other sets: the first 0.0.94 build shipped
# them swapped and the program showed up as a folder on a real MorphOS box.
"$PY" scripts/make_png_icon.py "$SRC/MOS/Mos2.info" "$OUT/morphos/Amigram.info" --project
"$PY" scripts/make_png_icon.py "$SRC/MOS/Mos1.info" "$OUT/morphos/drawer.info" --drawer
"$PY" scripts/make_png_icon.py "$SRC/AROS/AROS-1.info" "$OUT/aros/Amigram.info" --project
"$PY" scripts/make_png_icon.py "$SRC/AROS/AROS-2.info" "$OUT/aros/drawer.info" --drawer

# The TUI icon is the GUI icon under another name (byte-identical, by rule).
for lane in amigaos4 amigaos3 amigaos3-68000 morphos aros; do
    cp "$OUT/$lane/Amigram.info" "$OUT/$lane/Amigram-TUI.info"
done
echo "icons rebuilt in $OUT/{amigaos4,amigaos3,amigaos3-68000,morphos,aros}"
