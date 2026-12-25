#!/bin/sh
# The self-tests of what only the MUI client has, on the host: the Opus
# decoder and encoder (third_party/opus), the MP4 and the WebM reader. The
# objects stay in build/mui-tests, so the next time is quick.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/mui-tests
cat > build/mui-tests/run.c <<'C'
#include <stdio.h>
#include "tg_mp4.h"
#include "tg_opus.h"
#include "webm.h"
int main(void)
{
    int opus = tg_opus_self_test();
    int mp4 = tg_mp4_self_test();
    int film = webm_self_test();

    printf("opus: %d, mp4: %d, webm: %d\n", opus, mp4, film);
    return opus != 0 || mp4 != 0 || film != 0;
}
C
cat > build/mui-tests/Makefile <<'M'
P := third_party/opus
B := build/mui-tests
SRC := $(shell cd $(P) && find . -name '*.c' | sed 's,^\./,,')
OBJ := $(addprefix $(B)/opus/,$(SRC:.c=.o))
I := -I$(P)/include -I$(P)/celt -I$(P)/silk -I$(P)/silk/float -I$(P)
$(B)/run: $(OBJ) $(B)/run.c core/tg_opus.c core/tg_mp4.c include/tg_opus.h include/tg_mp4.h frontends/mui/webm.c frontends/mui/webm.h
	$(CC) -g -O1 -fsanitize=address,undefined -Wall -Wextra -Werror -Iinclude -Ifrontends/mui -I$(P)/include -o $@ $(B)/run.c core/tg_opus.c core/tg_mp4.c frontends/mui/webm.c $(OBJ) -lm
$(B)/opus/%.o: $(P)/%.c
	@mkdir -p $(dir $@)
	@$(CC) -O2 -w -DOPUS_BUILD -DVAR_ARRAYS '-DPACKAGE_VERSION="1.6.1"' $(I) -c -o $@ $<
M
make -s -j8 -f build/mui-tests/Makefile build/mui-tests/run
./build/mui-tests/run
