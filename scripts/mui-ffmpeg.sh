#!/bin/sh
# libavcodec and libavutil for the MUI client on MorphOS: H.264, HEVC, VP9,
# WebP, AAC, MP3, Vorbis and FLAC decoders alone, into build/ffm/out2. $1: the unpacked FFmpeg 8.0.1
# sources (LGPL 2.1 or later), which are not part of this repository.
set -e
cd "$(dirname "$0")/.."
SRC=$(cd "$1" && pwd)
mkdir -p build/ffm
docker run --rm -v "$PWD:/work" -v "$SRC:/src:ro" -w /work \
    "${MORPHOS_IMAGE:-morphos-cross:pkgsrc-2026Q1}" sh -ec '
CC=$(command -v ppc-morphos-gcc ||
     find /opt/pkg -name ppc-morphos-gcc -type f | head -1)
OUT=/work/build/ffm/out2
cp -r /src /tmp/f
mkdir -p /tmp/b
cd /tmp/b
/tmp/f/configure --enable-cross-compile --arch=ppc --target-os=none \
    --cross-prefix="$(dirname "$CC")/ppc-morphos-" --cc="$CC" \
    --disable-everything --disable-programs --disable-doc --disable-network \
    --disable-autodetect --disable-iconv --disable-pthreads \
    --disable-avdevice --disable-avfilter --disable-swscale \
    --disable-swresample --disable-avformat --disable-debug \
    --enable-decoder=h264,hevc,vp9,webp,aac,mp3,vorbis,flac --enable-parser=h264,hevc,aac \
    --optflags="-O2 -fno-tree-vectorize" \
    --enable-altivec --disable-vsx --disable-power8 --disable-ppc4xx \
    --extra-cflags="-noixemul -w -Wno-error=incompatible-pointer-types -Dstatic_assert=_Static_assert" \
    --extra-ldflags="-noixemul"
# configure asks for AltiVec in every file, and the compiler then uses it
# where nobody looks for one first: only those of ppc/, which are called when
# the processor has it, are compiled so. The rest runs on any PowerPC.
sed -i "/^CFLAGS=/s/ -maltivec//g" ffbuild/config.mak
! grep -q "^CFLAGS=.*-maltivec" ffbuild/config.mak
echo "libavcodec/ppc/%.o libavutil/ppc/%.o: CFLAGS += -maltivec" \
    >> ffbuild/config.mak
make -j4 > /work/build/ffm/make.log 2>&1
rm -rf "$OUT"
mkdir -p "$OUT/include/libavcodec" "$OUT/include/libavutil"
cp libavcodec/libavcodec.a libavutil/libavutil.a "$OUT"
cp /tmp/f/libavcodec/*.h "$OUT/include/libavcodec"
cp /tmp/f/libavutil/*.h libavutil/avconfig.h "$OUT/include/libavutil"
'
ls -l build/ffm/out2/*.a
