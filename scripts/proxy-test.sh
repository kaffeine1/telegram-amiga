#!/bin/sh
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Tries the proxies on the host: SOCKS5, HTTP and Telegram's own, against
# small ones on 127.0.0.1 (scripts/proxy-test.py). Nothing else is asked.
set -e
cd "$(dirname "$0")/.."
make -s -f Makefile.host TARGET=build/proxy-test/run \
    GUI_FRONTEND_SRC="core/tg_gui_frontend_none.c core/tg_proxy.c frontends/mui/emojis.c frontends/mui/host_proxy.c" \
    CFLAGS="-Wall -Wextra -Werror -Wno-deprecated-declarations -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -DTG_GUI_DEVICES_APART=1 -Ifrontends/mui -Dmain=amigram_main"
exec python3 scripts/proxy-test.py build/proxy-test/run
