#!/bin/sh
# opus-trim.sh <libopus source> <destination>: only what a voice message
# needs (one channel or two, float, no assembler, no neural parts).
S=$1; D=$2; mkdir -p "$D" && cd "$S" || exit 1
list() { sed -n "/^$2 *=/,/[^\\\\]\$/p" $1 | tr -d '\\' | sed "s/^$2 *=//" | tr -s ' \n' '\n\n' | grep '\.c$'; }
F="$(list celt_sources.mk CELT_SOURCES) $(list silk_sources.mk SILK_SOURCES) $(list silk_sources.mk SILK_SOURCES_FLOAT)
 src/opus.c src/opus_decoder.c src/opus_encoder.c src/extensions.c src/repacketizer.c src/analysis.c src/mlp.c src/mlp_data.c"
for f in $F $(ls celt/*.h silk/*.h silk/float/*.h src/*.h include/*.h) COPYING AUTHORS; do
  mkdir -p "$D/$(dirname $f)"; cp $f "$D/$f"
done
