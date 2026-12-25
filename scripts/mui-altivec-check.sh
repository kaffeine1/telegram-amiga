#!/bin/sh
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# One program for every PowerPC MorphOS runs on, with AltiVec or without: the
# functions of $1 (build/amui/Amigram when left out) that have instructions of
# it must be among those that are called only when the processor has it.
set -e
cd "$(dirname "$0")/.."
BIN=${1:-build/amui/Amigram}
mkdir -p build/amui
cp "$BIN" build/amui/checked
docker run --rm -v "$PWD/build/amui:/w:ro" \
    "${MORPHOS_IMAGE:-morphos-cross:pkgsrc-2026Q1}" sh -ec '
OBJDUMP=$(command -v ppc-morphos-objdump ||
          find /opt/pkg -name ppc-morphos-objdump -type f | head -1)
"$OBJDUMP" -d -M altivec --no-show-raw-insn /w/checked' |
awk -F '\t' '
/^[0-9a-f]+ <.*>:$/ { name = $0; sub(/^[^<]*</, "", name); sub(/>:$/, "", name)
                      n++; next }
$2 ~ /^(v[a-z]|lv[esx]|stv|mfvrsave|mtvrsave|mfvscr|mtvscr|dst|dss)/ {
    has[name]++ }
END {
    for (f in has) {
        # setjmp and longjmp of the C library look for it themselves;
        # apply_window is a part of FFmpeg'"'"'s mpegaudiodsp_altivec.c
        if (f ~ /altivec/ || f == "dv_film_vec" || f == "setjmp" ||
            f == "longjmp" || f ~ /^apply_window(\.|$)/) { good++; continue }
        print "AltiVec with nobody asking for it: " f " (" has[f] ")"; bad++
    }
    if (n < 1000 || good < 10) { print "this cannot be read"; exit 1 }
    printf "%d functions, %d with AltiVec, %d not asked for\n", n,
           good + bad, bad
    exit bad > 0
}'
