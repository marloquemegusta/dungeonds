#!/usr/bin/env python3
"""GIF / strip / zoom of the chain behind and in front of a pillar (scenarios/abc_oclusion_prop.json).
Needs dungeonds-cadena-c.nds (build-project.ps1 -Variant cadena-c; the sandbox variant was removed, so the pillar coordinates below may need readjusting) and its captures in
.ds-game-dev/cad/op (run-scenario.ps1 -OutputPath ...). Pillar of the sandbox arena; hero (410, y), ally (334, y):
y = 500 is north of the pillar base (chain behind it), y = 552 south of it (chain in front)."""
import glob
import os
import re
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
R = ROOT / ".ds-game-dev" / "cad" / "op"
CROP, S = (30, 20, 170, 110), 4
fs = [f for k in ("p1detras", "p2delante") for f in sorted(glob.glob(str(R / f"{k}_*.png"))) if re.search(r"_\d{4}\.png$", f)]
w, h = CROP[2] * S, CROP[3] * S
imgs = []
for f in fs:
    im = Image.open(f).convert("RGB").crop((CROP[0], 192 + CROP[1], CROP[0] + CROP[2], 192 + CROP[1] + CROP[3])).resize((w, h), Image.NEAREST)
    c = Image.new("RGB", (w, h + 22), (20, 18, 16))
    ImageDraw.Draw(c).text((8, 4), "B  cadena por " + ("DETRAS de la columna" if "detras" in f else "DELANTE de la columna"), fill=(232, 220, 190))
    c.paste(im, (0, 22))
    imgs.append(c)
pal = Image.new("RGB", (w, (h + 22) * len(imgs[::3])))
for k, f in enumerate(imgs[::3]):
    pal.paste(f, (0, k * (h + 22)))
pal = pal.quantize(colors=32, dither=Image.Dither.NONE)
q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in imgs]
bg = q[0].getpixel((0, 0))
for i, f in enumerate(q):
    f.putpixel((w - 1, 0), (bg + 1) % 32 if i & 1 else bg)
out = ROOT / "walkthroughs" / "levantar-cadenas" / "assets" / "oclusion_prop.gif"
q[0].save(out, save_all=True, append_images=q[1:], duration=60, loop=0, optimize=True, disposal=1)
print(out, len(q), os.path.getsize(out) // 1024, "KB")
n = len(imgs) // 2
strip = Image.new("RGB", (4 * w // 2, (h + 22) // 2))
for k, i in enumerate((0, n - 1, n, 2 * n - 1)):
    strip.paste(imgs[i].resize((w // 2, (h + 22) // 2), Image.NEAREST), (k * w // 2, 0))
strip.save(ROOT / ".ds-game-dev" / "cad" / "oclusion_prop.png")
