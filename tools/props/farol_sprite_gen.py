#!/usr/bin/env python3
"""Farol de Absolucion (Galeria de la Misa, M4): the render of the candelabro de pie as a static sprite inside the program.

Reads assets/environment/cathedral/props/render/candelabro_pie/color.png (the prop that already stands in the decorations), crops it to
its opaque box and writes source/farol_sprite.c + include/farol_sprite.h in the format blit_stride / lk_draw_sheared expect:
BGR555 | BIT(15) pixels with an even row pitch, and a block of opaque runs (bh + 1 row offsets in halfwords, then x | len << 8).
No NitroFS, no pool: ~1.6 KB. Run from the repo root: python tools/props/farol_sprite_gen.py
"""
import os
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "assets/environment/cathedral/props/render/candelabro_pie/color.png")
DARK_NUM, DARK_DEN = 7, 8      # the lit cathedral kit is a little dimmer than the raw render


def main():
    im = Image.open(SRC).convert("RGBA")
    w, h = im.size
    px = im.load()
    xs = [x for y in range(h) for x in range(w) if px[x, y][3] >= 128]
    ys = [y for y in range(h) for x in range(w) if px[x, y][3] >= 128]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    bw, bh = x1 - x0 + 1, y1 - y0 + 1
    pitch = (bw + 1) & ~1
    pixels, rows = [], []
    for y in range(y0, y1 + 1):
        row = []
        for x in range(x0, x0 + pitch):
            if x <= x1 and px[x, y][3] >= 128:
                r, g, b, _ = px[x, y]
                r, g, b = (c * DARK_NUM // DARK_DEN for c in (r, g, b))
                row.append((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000)
            else:
                row.append(0)
        pixels.extend(row)
        rr, x = [], 0
        while x < bw:
            if row[x] & 0x8000:
                s = x
                while x < bw and row[x] & 0x8000:
                    x += 1
                rr.append(s | ((x - s) << 8))
            else:
                x += 1
        rows.append(rr)
    block, pos = [], bh + 1
    for rr in rows:
        block.append(pos)
        pos += len(rr)
    block.append(pos)
    for rr in rows:
        block.extend(rr)
    if len(block) & 1:
        block.append(0)
    # top of each candle (x, y) in the cropped frame: where the flame sits
    tops = []
    for cx in (x0 + 5, x0 + 15, x0 + 26):
        for y in range(y0, y1 + 1):
            if any(x0 <= cx + d <= x1 and px[cx + d, y][3] >= 128 for d in (0, 1)):
                tops.append((cx - x0 + 1, y - y0))
                break

    def arr(vals):
        return ",\n".join("    " + ", ".join("0x%04X" % v for v in vals[i:i + 12]) for i in range(0, len(vals), 12))

    with open(os.path.join(ROOT, "include/farol_sprite.h"), "w", encoding="utf-8", newline="") as f:
        f.write("// GENERADO por tools/props/farol_sprite_gen.py (render del candelabro de pie). No editar.\n#pragma once\n#include <stdint.h>\n")
        f.write("#define FAROL_W %d\n#define FAROL_H %d\n#define FAROL_PITCH %d\n" % (bw, bh, pitch))
        f.write("#define FAROL_N_FLAMES %d\n" % len(tops))
        f.write("extern const int8_t g_farol_flames[FAROL_N_FLAMES][2];   // top of each candle in the frame\n")
        f.write("typedef struct { const uint16_t *pix, *runs; int w, h, pitch; } FarolFrame;\n")
        f.write("extern const FarolFrame g_farol_frame;   // read through this (another unit): constants would make the compiler clone blit_stride in ITCM\n")
        f.write("extern const uint16_t g_farol_pix[];\nextern const uint16_t g_farol_runs[];\n")
    with open(os.path.join(ROOT, "source/farol_sprite.c"), "w", encoding="utf-8", newline="") as f:
        f.write("// GENERADO por tools/props/farol_sprite_gen.py (render del candelabro de pie). No editar.\n#include \"farol_sprite.h\"\n")
        f.write("const int8_t g_farol_flames[FAROL_N_FLAMES][2] = { %s };\n" % ", ".join("{ %d, %d }" % t for t in tops))
        f.write("const uint16_t g_farol_pix[] __attribute__((aligned(4))) = {\n%s\n};\n" % arr(pixels))
        f.write("const uint16_t g_farol_runs[] __attribute__((aligned(4))) = {\n%s\n};\n" % arr(block))
        f.write("const FarolFrame g_farol_frame = { g_farol_pix, g_farol_runs, FAROL_W, FAROL_H, FAROL_PITCH };\n")
    print("farol sprite %dx%d pitch %d, %d runs words, flames %s" % (bw, bh, pitch, len(block), tops))


main()
