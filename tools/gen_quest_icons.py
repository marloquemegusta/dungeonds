#!/usr/bin/env python3
"""Draws the five 16x16 mission-object icons (HUD and toasts) and bakes them into C.

Outputs:
  assets/sprites/hud/quest_<name>.png   (editable originals)
  include/arpg_quest_icons.h
  source/arpg_quest_icons.c             (BGR555, 0 = transparent)
Order = bit order of QUEST_SELLO, LISTA, CLAVO, LLAVE, DENUNCIA.
"""
from pathlib import Path
import math
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT_PNG = ROOT / "assets" / "sprites" / "hud"
N = 16


def hexc(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5)) + (255,)


class Canvas:
    def __init__(self):
        self.p = [[None] * N for _ in range(N)]

    def put(self, x, y, c):
        if 0 <= x < N and 0 <= y < N:
            self.p[y][x] = hexc(c) if isinstance(c, str) else c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.put(x, y, c)

    def line(self, x0, y0, x1, y1, c):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            self.put(round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n), c)

    def outline(self, c):
        """1 px outline around opaque pixels (in the free cells only)."""
        add = []
        for y in range(N):
            for x in range(N):
                if self.p[y][x] is None:
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        xx, yy = x + dx, y + dy
                        if 0 <= xx < N and 0 <= yy < N and self.p[yy][xx] is not None:
                            add.append((x, y))
                            break
        for x, y in add:
            self.put(x, y, c)


def seal(wax_dark, wax_mid, wax_hi, cut, cx, cy, r, cross):
    """Round wax seal with a ragged edge, light from the top-left, optional cross cut into it."""
    c = Canvas()
    for y in range(N):
        for x in range(N):
            dx, dy = x - cx, y - cy
            ang = math.atan2(dy, dx)
            rr = r + 0.45 * math.sin(ang * 5 + 1.0)
            d = math.hypot(dx, dy)
            if d <= rr:
                shade = (dx + dy) / max(rr, 1)
                col = wax_hi if shade < -0.55 else wax_mid if shade < 0.35 else wax_dark
                c.put(x, y, col)
    # inner ring
    for y in range(N):
        for x in range(N):
            d = math.hypot(x - cx, y - cy)
            if r - 3.0 <= d <= r - 2.0 and c.p[y][x] is not None:
                c.put(x, y, wax_dark if (x + y) % 2 == 0 else wax_mid)
    if cross:
        ix, iy = round(cx), round(cy)
        c.rect(ix - 1, iy - 3, ix, iy + 2, cut)
        c.rect(ix - 3, iy - 1, ix + 2, iy, cut)
    return c


def icon_sello():
    c = seal("#6b2a28", "#8f3b36", "#b05a50", "#4a1a1a", 7.5, 7.5, 7.0, True)
    c.outline("#2e1414")
    return c


def parchment_lines(c, x0, x1, ys, ink):
    for y in ys:
        c.rect(x0, y, x1, y, ink)


def icon_lista():
    c = Canvas()
    par, par_hi, par_lo, ink, edge = "#c9b88a", "#dccda0", "#a8966a", "#5b4630", "#3a2c1c"
    c.rect(3, 4, 12, 11, par)
    c.rect(3, 4, 12, 4, par_hi)
    c.rect(3, 11, 12, 11, par_lo)
    parchment_lines(c, 5, 10, (6, 8), ink)
    # rolled ends
    for x0, x1 in ((1, 4), (11, 14)):
        c.rect(x0, 3, x1, 12, par_lo)
        c.rect(x0 + 1, 3, x1 - 1, 12, par)
        c.rect(x0 + 1, 4, x0 + 1, 11, par_hi)
        c.rect(x0 + 1, 7, x1 - 1, 8, par_lo)
    c.outline(edge)
    return c


def icon_clavo():
    c = Canvas()
    iron, hi, lo, edge = "#7d8085", "#a9acb0", "#4e5156", "#23252a"
    # shaft along the diagonal, 2 px thick, from the head (top-left) to the tip (bottom-right)
    for i in range(0, 11):
        x, y = 4 + i, 4 + i
        c.put(x, y, iron)
        c.put(x + 1, y, lo)
        c.put(x, y + 1, hi if i < 9 else iron)
    c.put(14, 14, iron)
    # square head
    c.rect(1, 1, 5, 5, iron)
    c.rect(1, 1, 5, 1, hi)
    c.rect(1, 1, 1, 5, hi)
    c.rect(5, 2, 5, 5, lo)
    c.rect(2, 5, 5, 5, lo)
    c.outline(edge)
    return c


def icon_llave():
    c = Canvas()
    br, hi, lo, edge = "#a98a4a", "#cdb06c", "#6e5628", "#2e2210"
    # bow (ring) top-left
    for y in range(N):
        for x in range(N):
            d = math.hypot(x - 4.5, y - 4.5)
            if 2.0 <= d <= 4.3:
                c.put(x, y, hi if (x + y) < 8 else br)
    # shaft
    c.line(7, 7, 14, 14, br)
    c.line(8, 7, 14, 13, lo)
    c.line(7, 8, 13, 14, hi)
    # teeth
    c.rect(11, 12, 12, 14, br)
    c.put(13, 10, br); c.put(14, 10, br); c.put(14, 11, br)
    c.put(10, 14, lo); c.put(10, 13, lo)
    c.outline(edge)
    return c


def icon_denuncia():
    c = Canvas()
    par, par_hi, par_lo, ink, edge = "#c9b88a", "#dccda0", "#a8966a", "#5b4630", "#3a2c1c"
    c.rect(3, 1, 12, 14, par)
    c.rect(3, 1, 12, 1, par_hi)
    c.rect(3, 14, 12, 14, par_lo)
    c.rect(12, 1, 12, 14, par_lo)
    parchment_lines(c, 5, 10, (3, 5, 7), ink)
    s = seal("#15151a", "#2a2a32", "#4a4a55", "#0a0a0c", 8.0, 11.0, 3.4, False)
    for y in range(N):
        for x in range(N):
            if s.p[y][x] is not None:
                c.p[y][x] = s.p[y][x]
    c.outline(edge)
    return c


ICONS = [("sello", icon_sello), ("lista", icon_lista), ("clavo", icon_clavo),
         ("llave", icon_llave), ("denuncia", icon_denuncia)]


def to_bgr555(rgb):
    r, g, b = rgb[:3]
    return 0x8000 | min(31, (r * 31 + 127) // 255) | (min(31, (g * 31 + 127) // 255) << 5) | (min(31, (b * 31 + 127) // 255) << 10)


def write_lf(path, text):
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text)


def main():
    hdr = ["// GENERATED by tools/gen_quest_icons.py. Do not edit.", "#ifndef ARPG_QUEST_ICONS_H", "#define ARPG_QUEST_ICONS_H", "",
           "#include <stdint.h>", "", "#define QUEST_ICON_PX 16",
           "// One 16x16 BGR555 icon per mission object, indexed by QUEST_* (0 = transparent).",
           f"extern const uint16_t g_quest_icons[{len(ICONS)}][{N * N}];", "", "#endif", ""]
    src = ["// GENERATED by tools/gen_quest_icons.py. Do not edit.", '#include "arpg_quest_icons.h"', "",
           f"const uint16_t g_quest_icons[{len(ICONS)}][{N * N}] = {{"]
    for name, fn in ICONS:
        c = fn()
        im = Image.new("RGBA", (N, N), (0, 0, 0, 0))
        words = []
        for y in range(N):
            for x in range(N):
                v = c.p[y][x]
                if v:
                    im.putpixel((x, y), v)
                words.append(to_bgr555(v) if v else 0)
        im.save(OUT_PNG / f"quest_{name}.png")
        src.append(f"    {{  // {name}")
        for y in range(N):
            src.append("        " + ", ".join(f"0x{w:04X}" for w in words[y * N:(y + 1) * N]) + ",")
        src.append("    },")
    src += ["};", ""]
    write_lf(ROOT / "include" / "arpg_quest_icons.h", "\n".join(hdr))
    write_lf(ROOT / "source" / "arpg_quest_icons.c", "\n".join(src))


if __name__ == "__main__":
    main()
