#!/usr/bin/env python3
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
"""The icon of the MUI program as "About" shows it: a PNG in a C array.

usage: python3 scripts/make-mui-crest.py > frontends/mui/crest.c   (needs Pillow)
"""
import io
import os
import sys

from PIL import Image

SIDE = 84
FROM = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                    "assets", "icons", "mui", "original.png")

drawn = Image.open(FROM).convert("RGBA")
drawn = drawn.crop(drawn.getbbox())
side = max(drawn.size)
square = Image.new("RGBA", (side, side))
square.paste(drawn, ((side - drawn.width) // 2, (side - drawn.height) // 2))
out = io.BytesIO()
square.resize((SIDE, SIDE), Image.LANCZOS).save(out, "PNG", optimize=True)
data = out.getvalue()
print("""/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The program's icon, %d pixels square, as a PNG: "About" shows it. Made by
 * scripts/make-mui-crest.py from assets/icons/mui/original.png; not to be
 * edited.
 */

#include "dv.h"

const unsigned long dv_crest_size = %dUL;
const unsigned char dv_crest[%d] = {""" % (SIDE, len(data), len(data)))
for i in range(0, len(data), 15):
    print("    " + ",".join("%d" % b for b in data[i:i + 15]) +
          ("," if i + 15 < len(data) else "};"))
