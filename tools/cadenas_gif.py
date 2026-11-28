#!/usr/bin/env python3
"""A | B | C GIF (and one per variant) of the Levantar chain round, from the captures of scenarios/abc_cadenas.json.

  python tools/cadenas_gif.py [--run] [--sheet VARIANT]

UNUSED since the fire chain (C) was chosen (variants cadena-a/b are gone; only cadena-c remains).
--run builds nothing: it expects dungeonds-cadena-a/b/c.nds (build-project.ps1 -Variant cadena-a ...) and runs the
scenario on each. Frames are cropped on the bottom screen around the hero, 4x NEAREST, 60 ms per frame.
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
CROP = (20, 36, 162, 100)         # x, y, w, h on the bottom screen (hero feet at 128, 133)
OCC_CROP = (84, 22, 88, 126)
SCALE = 4
FRAME_MS = 60
LABEL_H = 22
TITLES = {"a": "A  eslabones finos", "b": "B  linea de hierro", "c": "C  cadena de fuego"}


def run(v, scn="abc_cadenas", out=None):
    out = out or RUNS / v
    cmd = ["powershell", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", str(SKILL), "-ProjectPath", str(ROOT),
           "-ScenarioPath", str(ROOT / "scenarios" / f"{scn}.json"), "-RomPath", str(ROOT / f"dungeonds-cadena-{v}.nds"),
           "-OutputPath", str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if "PASS" not in r.stdout:
        sys.exit(f"{v}: scenario did not pass\n{r.stdout[-800:]}")


def frames(v, pat="c*_*.png"):
    fs = [p for p in (RUNS / v).glob(pat) if re.search(r"_\d{4}\.png$", p.name)]
    fs.sort(key=lambda p: (re.sub(r"_\d{4}\.png$", "", p.name), p.name))
    return fs


def label(text, w):
    img = Image.new("RGB", (w, LABEL_H), (20, 18, 16))
    try:
        font = ImageFont.load_default(size=14)
    except TypeError:
        font = ImageFont.load_default()
    ImageDraw.Draw(img).text((8, 3), text, fill=(232, 220, 190), font=font)
    return img


def tile(path, crop=None):
    x, y, w, h = crop or CROP
    return Image.open(path).convert("RGB").crop((x, BOTTOM_Y + y, x + w, BOTTOM_Y + y + h)).resize((w * SCALE, h * SCALE), Image.NEAREST)


def save_gif(imgs, path):
    pal = Image.new("RGB", (imgs[0].width, imgs[0].height * len(imgs[::8])))
    for k, f in enumerate(imgs[::8]):
        pal.paste(f, (0, k * f.height))
    pal = pal.quantize(colors=32, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    q = [f.quantize(palette=pal, dither=Image.Dither.NONE) for f in imgs]
    plt = pal.getpalette()
    bg = q[0].getpixel((0, 0))
    alt = min((i for i in range(32) if i != bg),
              key=lambda i: sum((plt[3 * i + k] - plt[3 * bg + k]) ** 2 for k in range(3)))
    for i, f in enumerate(q):                       # keep identical neighbours from being merged (would break the 60 ms rule)
        f.putpixel((f.width - 1, 0), alt if i & 1 else bg)
    OUT.mkdir(parents=True, exist_ok=True)
    q[0].save(path, save_all=True, append_images=q[1:], duration=FRAME_MS, loop=0, optimize=True, disposal=1)
    print(path, len(q), "frames", path.stat().st_size // 1024, "KB")


def compose():
    cols = {v: frames(v) for v in "abc"}
    n = min(len(c) for c in cols.values())
    if n == 0 or len({len(c) for c in cols.values()}) != 1:
        sys.exit(f"frame counts differ: { {v: len(c) for v, c in cols.items()} }")
    tw = CROP[2] * SCALE
    th = CROP[3] * SCALE
    gap = 6
    labels = {v: label(TITLES[v], tw) for v in "abc"}
    both = []
    for i in range(n):
        canvas = Image.new("RGB", (3 * tw + 2 * gap, th + LABEL_H), (20, 18, 16))
        for c, v in enumerate("abc"):
            canvas.paste(labels[v], (c * (tw + gap), 0))
            canvas.paste(tile(cols[v][i]), (c * (tw + gap), LABEL_H))
        both.append(canvas)
    save_gif(both, OUT / "cadenas_abc.gif")
    for v in "abc":
        solo = []
        for i in range(n):
            canvas = Image.new("RGB", (tw, th + LABEL_H), (20, 18, 16))
            canvas.paste(labels[v], (0, 0))
            canvas.paste(tile(cols[v][i]), (0, LABEL_H))
            solo.append(canvas)
        save_gif(solo, OUT / f"cadena_{v}.gif")


def sheet(v, picks, cols=4):
    fs = frames(v)
    tw, th = CROP[2] * 2, CROP[3] * 2
    rows = (len(picks) + cols - 1) // cols
    im = Image.new("RGB", (cols * tw, rows * th), (20, 18, 16))
    for k, i in enumerate(picks):
        t = tile(fs[i]).resize((tw, th), Image.NEAREST)
        ImageDraw.Draw(t).text((3, 2), str(i), fill=(255, 255, 0))
        im.paste(t, ((k % cols) * tw, (k // cols) * th))
    p = RUNS / f"sheet_{v}.png"
    im.save(p)
    print(p, len(fs), "frames")


def occlusion():
    for v in "abc":
        run(v, "abc_oclusion", RUNS / f"o{v}")
        fs = [p for p in (RUNS / f"o{v}").glob("o*_*.png") if re.search(r"_\d{4}\.png$", p.name)]
        fs.sort(key=lambda p: (re.sub(r"_\d{4}\.png$", "", p.name), p.name))
        tw, th = OCC_CROP[2] * SCALE, OCC_CROP[3] * SCALE
        imgs = []
        for f in fs:
            c = Image.new("RGB", (tw, th + LABEL_H), (20, 18, 16))
            c.paste(label(TITLES[v][0] + ("  detras" if "norte" in f.name else "  delante"), tw), (0, 0))
            c.paste(tile(f, OCC_CROP), (0, LABEL_H))
            imgs.append(c)
        save_gif(imgs, OUT / f"oclusion_{v}.gif")
        n = len(imgs)
        picks = [0, n // 2 - 1, n // 2, n - 1]
        sh = Image.new("RGB", (len(picks) * tw // 2, th // 2 + LABEL_H // 2))
        for k, i in enumerate(picks):
            sh.paste(imgs[i].resize((tw // 2, (th + LABEL_H) // 2), Image.NEAREST), (k * tw // 2, 0))
        sh.save(RUNS / f"oclusion_{v}.png")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--occ", action="store_true", help="run and compose the occlusion scene")
    ap.add_argument("--sheet", help="variant letter: contact sheet of 16 spread frames")
    ap.add_argument("--picks", help="comma list of frame indexes for --sheet")
    a = ap.parse_args()
    if a.occ:
        occlusion()
        sys.exit(0)
    if a.run:
        for v in "abc":
            run(v)
    if a.sheet:
        n = len(frames(a.sheet))
        picks = [int(x) for x in a.picks.split(",")] if a.picks else [round(i * (n - 1) / 15) for i in range(32)]
        sheet(a.sheet, picks)
    else:
        compose()
