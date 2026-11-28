#!/usr/bin/env python3
"""GIFs and stills of the 'levantado look' round (tools/levantado_scene.py), one per variant A / B / C.

  python tools/levantado_gif.py [--run]

--run runs scenarios/abc_levantado.json on dungeonds-levantado-a.nds first (build-project.ps1 -Variant levantado-a ...).
Output in walkthroughs/levantar-cadenas/assets/: levantado_look_<v>.gif (4x NEAREST, 60 ms), levantado_look_<v>_1x.png
(the bottom screen as it is) and levantado_look_<v>_zoom.png (4x of the scene, live enemies above, raised below).
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
RUNS = ROOT / ".ds-game-dev" / "cad"
OUT = ROOT / "walkthroughs" / "levantar-cadenas" / "assets"
SKILL = Path(r"C:\codexlocal\skills\agentic-ds-dev\scripts\run-scenario.ps1")
BOTTOM_Y = 192
CROP = (50, 6, 150, 122)
SCALE = 4
FRAME_MS = 60
LABEL_H = 22
TITLES = {"a": "A  cera muerta"}
STILL = "c2sur_0008.png"


def run(v):
    r = subprocess.run(["powershell", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", str(SKILL), "-ProjectPath", str(ROOT),
                        "-ScenarioPath", str(ROOT / "scenarios" / "abc_levantado.json"), "-RomPath", str(ROOT / f"dungeonds-levantado-{v}.nds"),
                        "-OutputPath", str(RUNS / f"lv_{v}")], capture_output=True, text=True)
    if "PASS" not in r.stdout:
        sys.exit(f"{v}: scenario did not pass\n{r.stdout[-800:]}")


def frames(v):
    fs = [p for p in (RUNS / f"lv_{v}").glob("c*_*.png") if re.search(r"_\d{4}\.png$", p.name)]
    fs.sort(key=lambda p: (re.sub(r"_\d{4}\.png$", "", p.name), p.name))
    return fs


def tile(path):
    x, y, w, h = CROP
    return Image.open(path).convert("RGB").crop((x, BOTTOM_Y + y, x + w, BOTTOM_Y + y + h)).resize((w * SCALE, h * SCALE), Image.NEAREST)


def label(text, w):
    img = Image.new("RGB", (w, LABEL_H), (20, 18, 16))
    try:
        font = ImageFont.load_default(size=14)
    except TypeError:
        font = ImageFont.load_default()
    ImageDraw.Draw(img).text((8, 3), text, fill=(232, 220, 190), font=font)
    return img


def save_gif(imgs, path):
    pal = Image.new("RGB", (imgs[0].width, imgs[0].height * len(imgs[::6])))
    for k, f in enumerate(imgs[::6]):
        pal.paste(f, (0, k * f.height))
    pal = pal.quantize(colors=48, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in imgs]
    plt = pal.getpalette()
    bg = q[0].getpixel((0, 0))
    alt = min((i for i in range(48) if i != bg), key=lambda i: sum((plt[3 * i + k] - plt[3 * bg + k]) ** 2 for k in range(3)))
    for i, f in enumerate(q):                       # keep identical neighbours from being merged (would break the 60 ms rule)
        f.putpixel((f.width - 1, 0), alt if i & 1 else bg)
    OUT.mkdir(parents=True, exist_ok=True)
    q[0].save(path, save_all=True, append_images=q[1:], duration=FRAME_MS, loop=0, optimize=True, disposal=1)
    print(path.name, len(q), "frames", path.stat().st_size // 1024, "KB")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", action="store_true")
    a = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    for v in "a":
        if a.run:
            run(v)
        fs = frames(v)
        tw, th = CROP[2] * SCALE, CROP[3] * SCALE
        lab = label(TITLES[v], tw)
        imgs = []
        for f in fs:
            c = Image.new("RGB", (tw, th + LABEL_H), (20, 18, 16))
            c.paste(lab, (0, 0))
            c.paste(tile(f), (0, LABEL_H))
            imgs.append(c)
        save_gif(imgs, OUT / f"levantado_look_{v}.gif")
        still = RUNS / f"lv_{v}" / STILL
        Image.open(still).convert("RGB").crop((0, BOTTOM_Y, 256, BOTTOM_Y + 192)).save(OUT / f"levantado_look_{v}_1x.png")
        tile(still).save(OUT / f"levantado_look_{v}_zoom.png")


if __name__ == "__main__":
    main()
