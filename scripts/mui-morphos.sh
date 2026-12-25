#!/bin/sh
# The MUI client for MorphOS, build/amui/Amigram, with the cross compiler of
# docs/MORPHOS_CROSS_BUILD.md. Only what changed is compiled again (a header
# means everything). The film decoders come first, once: scripts/mui-ffmpeg.sh.
set -e
cd "$(dirname "$0")/.."
if [ ! -f build/ffm/out2/libavcodec.a ]; then
    echo "no build/ffm/out2: run scripts/mui-ffmpeg.sh first" >&2
    exit 1
fi
mkdir -p build/amui/obj
cat > build/amui/Makefile.mui <<'M'
CFLAGS := -Wall -Wextra -O2 -noixemul -Iinclude -Ifrontends/mui \
          -DTG_ENABLE_TLS=0 -DTG_ENABLE_GZIP_PUFF=1 -Ithird_party/puff \
          -Ithird_party/opus/include -Ibuild/ffm/out2/include \
          -DTG_NO_SELFTEST=1 -DTG_GUI_SEARCH_APART=1 \
          -DTG_GUI_DEVICES_APART=1
GUI_FRONTEND_SRC := core/tg_mp4.c core/tg_opus.c core/tg_proxy.c \
          $(filter-out frontends/mui/host_%,$(wildcard frontends/mui/*.c))
include Makefile.morphos-cross
B := build/amui
P := third_party/opus
OBJ := $(addprefix $(B)/obj/,$(notdir $(SRC:.c=.o)))
OPUS := $(shell cd $(P) && find . -name '*.c' | sed 's,^\./,,')
OPUS_OBJ := $(addprefix $(B)/opus/,$(OPUS:.c=.o))
vpath %.c $(sort $(dir $(SRC)))
mui: $(OBJ) $(B)/libopus.a
	@$(CC) -noixemul -o $(B)/Amigram $(OBJ) $(B)/libopus.a \
	    -Lbuild/ffm/out2 -lavcodec -lavutil -lssl_shared \
	    -lcrypto_shared $(LDLIBS) -lm
	@strings $(B)/Amigram | grep -F '$$STACK:1048576' >/dev/null
$(B)/libopus.a: $(OPUS_OBJ)
	@rm -f $@
	@$(AR) rcs $@ $(OPUS_OBJ)
$(B)/opus/%.o: $(P)/%.c
	@mkdir -p $(dir $@)
	@$(CC) -O2 -noixemul -w -DOPUS_BUILD -DVAR_ARRAYS \
	    '-DPACKAGE_VERSION="1.6.1"' -I$(P)/include -I$(P)/celt \
	    -I$(P)/silk -I$(P)/silk/float -I$(P) -c -o $@ $<
# AltiVec is asked for before this one is called
$(B)/obj/dv_film_vec.o: override CFLAGS += -maltivec
$(B)/obj/%.o: %.c $(wildcard include/*.h) $(wildcard frontends/mui/*.h)
	@$(CC) $(CFLAGS) -c -o $@ $<
M
docker run --rm -v "$PWD:/work" -w /work \
    "${MORPHOS_IMAGE:-morphos-cross:pkgsrc-2026Q1}" sh -ec '
CC=$(command -v ppc-morphos-gcc ||
     find /opt/pkg -name ppc-morphos-gcc -type f | head -1)
make -k -j8 -f build/amui/Makefile.mui mui CC="$CC" \
    AR="$(dirname "$CC")/ppc-morphos-ar"'
ls -l build/amui/Amigram
