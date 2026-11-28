#!/usr/bin/env python3
"""Sheet of the collar: crops each raised ally of the collar_<tipo> scenarios (tools/collar_scene.py), 6x NEAREST.
Rows: tipo x (flojo, tenso); columns: the 8 directions. Usage: collar_sheet.py out.png [tipo ...]"""
import json
import sys
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
S = 6
CW, CH_UP, CH_DN = 48, 46, 12          # crop around the feet: px wide, up, down
NAMES = ["S", "SW", "W", "NW", "N", "NE", "E", "SE"]


def latest(tipo):
    d = sorted((ROOT / "artifacts" / "scenarios").glob(f"collar_{tipo}-*"))
    return d[-1]


def feet(dd):
    """name -> screen px (bottom screen) of the feet of the ally, from the state captures: the camera keeps the hero at (128, 123)."""
    out = {}
    for line in (dd / "events.jsonl").read_text().splitlines():
        e = json.loads(line)
        if e.get("action") == "state_capture":
            st = e["state"]
            out[e["name"]] = (128 + (st["a0_x"] >> 8) - (st["px"] >> 8), 123 + (st["a0_y"] >> 8) - (st["py"] >> 8))
    return out


def main():
    out = sys.argv[1]
    tipos = sys.argv[2:] or ["monja", "monaguillo", "bebe"]
    cw, ch = CW * S, (CH_UP + CH_DN) * S
    sheet = Image.new("RGB", (8 * cw, len(tipos) * 2 * ch), (20, 20, 20))
    d = ImageDraw.Draw(sheet)
    for r, t in enumerate(tipos):
        dd = latest(t)
        pos = feet(dd)
        for k, pre in enumerate(("f", "t")):
            for i in range(8):
                img = Image.open(next(dd.glob(f"{pre}{i}*.png"))).convert("RGB").crop((0, 192, 256, 384))
                x, fy = pos[f"{pre}{i}"]
                sheet.paste(img.crop((x - CW // 2, fy - CH_UP, x + CW // 2, fy + CH_DN)).resize((cw, ch), Image.NEAREST), (i * cw, (r * 2 + k) * ch))
                d.text((i * cw + 4, (r * 2 + k) * ch + 2), f"{t} {NAMES[i]} {'flojo' if k == 0 else 'tenso'}", fill=(255, 255, 0))
    sheet.save(out)


main()

