#!/usr/bin/env python3
"""Draw the drawer icon of the MUI version, from nothing but shapes and our
own drawing (assets/icons/mui/original.png): a blue folder, and the same one
open for the selected state. Needs Pillow.

usage: make-mui-drawer.py OUT.png   (two PNGs in a row, for make_png_icon.py)
"""
import io
import os
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 8            # drawn eight times as large
N = 64 * S


def shape(points=None, box=None, r=0):
    m = Image.new("L", (N, N), 0)
    d = ImageDraw.Draw(m)
    if box:
        d.rounded_rectangle([v * S for v in box], r * S, fill=255)
    else:
        d.polygon([(x * S, y * S) for x, y in points], fill=255)
        # round the corners
        m = m.filter(ImageFilter.GaussianBlur(1.6 * S)).point(
            lambda v: 255 if v > 127 else 0)
    return m


def fill(img, mask, top, foot, y0, y1):
    grad = Image.new("RGBA", (1, N))
    for y in range(N):
        t = min(1.0, max(0.0, (y / S - y0) / (y1 - y0)))
        grad.putpixel((0, y), tuple(
            int(a + (b - a) * t) for a, b in zip(top, foot)) + (255,))
    img.paste(grad.resize((N, N)), (0, 0), mask)


def edge(img, mask, colour, dx=0, dy=1):
    """A line of light along the edges that look up."""
    moved = ImageChops.offset(mask, dx * S, dy * S)
    line = ImageChops.subtract(mask, moved)
    img.paste(Image.new("RGBA", (N, N), colour), (0, 0),
              line.point(lambda v: v * colour[3] // 255))


def folder(opened):
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    back = ImageChops.lighter(shape(box=(4, 9, 29, 30), r=4),
                              shape(box=(4, 15, 60, 55), r=4))
    sheet = shape(box=(9, 11 if opened else 17, 55, 50), r=2)
    if opened:
        front = shape([(1, 29), (63, 29), (57, 57), (7, 57)])
    else:
        front = shape(box=(3, 22, 61, 57), r=4)
    whole = ImageChops.lighter(back, front)
    shade = Image.new("RGBA", (N, N), (0, 10, 40, 0))
    shade.putalpha(ImageChops.offset(whole, 0, 2 * S).filter(
        ImageFilter.GaussianBlur(1.5 * S)).point(lambda v: v * 110 // 255))
    img.alpha_composite(shade)
    fill(img, back, (30, 92, 190), (12, 48, 128), 9, 55)
    edge(img, back, (150, 205, 255, 170))
    fill(img, sheet, (255, 255, 255), (206, 224, 244), 11, 40)
    fill(img, front, (92, 184, 255), (22, 98, 214), 22, 57)
    edge(img, front, (225, 245, 255, 220))
    edge(img, front, (8, 44, 120, 130), 0, -1)
    art = Image.open(os.path.join(ROOT, "assets/icons/mui/original.png"))
    art = art.convert("RGBA")
    art = art.crop(art.getchannel("A").point(
        lambda v: 255 if v > 24 else 0).getbbox())
    size = (24 if opened else 30) * S
    art.thumbnail((size, size), Image.LANCZOS)
    middle = (43 if opened else 39.5) * S
    img.alpha_composite(art, ((N - art.width) // 2,
                              int(middle - art.height / 2)))
    return img.resize((64, 64), Image.LANCZOS)


def main():
    out = b""
    for opened in (False, True):
        one = io.BytesIO()
        folder(opened).save(one, "PNG", optimize=True)
        out += one.getvalue()
    open(sys.argv[1], "wb").write(out)


if len(sys.argv) != 2:
    sys.exit(__doc__)
main()
