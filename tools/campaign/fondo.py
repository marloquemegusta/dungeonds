"""Regenera el fondo limpio del poster y su JSON de coordenadas (CONTRATO.md, seccion pinta.py):

    python tools/campaign/fondo.py                    # tools/campaign/fondos/mapa_c.jpg + mapa_c.json
    python tools/campaign/fondo.py --verifica v.png   # ademas una copia con esquinas de suelo y puertas marcadas
    python tools/campaign/fondo.py --solo 3,14 --salida DIR   # prueba rapida con pocas salas

Necesita los renders de ambiente en tools/poster/render_amb/ (no se versionan; tools/poster/props_ambiente.py los rehace).
Punto de suelo (x, y desde abajo) de una sala -> pixel del jpg (x0 + x*escala, y0 - y*escala)."""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
POSTER = HERE.parent / "poster"
sys.path.insert(0, str(POSTER))
import poster_arpg as P  # noqa: E402

Image.MAX_IMAGE_PIXELS = None


def verifica(jpg, meta, grafo, destino):
    """Esquinas del suelo (cruces verdes), contorno (amarillo) y puertas del grafo (circulos magenta con sala>destino)."""
    img = Image.open(jpg).convert("RGB")
    d = ImageDraw.Draw(img)
    e, f = meta["escala"], P.font(18)
    rooms = P.parse_rooms()
    for sid, s in meta["salas"].items():
        alto = s["bloques"] * P.BLOCK_H

        def px(x, y):
            return s["x0"] + x * e, s["y0"] - y * e
        d.rectangle((*px(0, alto), *px(P.FLOOR_W, 0)), outline=(230, 210, 60), width=1)
        for x, y in ((0, 0), (P.FLOOR_W, 0), (0, alto), (P.FLOOR_W, alto)):
            cx, cy = px(x, y)
            d.line((cx - 10, cy, cx + 10, cy), fill=(60, 255, 90), width=3)
            d.line((cx, cy - 10, cx, cy + 10), fill=(60, 255, 90), width=3)
        for door in grafo["puertas"][sid]:
            if door["lado"] == "U":
                cx, cy = px(P.FLOOR_W // 2, alto)
            else:
                cy_ = P.door_cy({"screen": door["pantalla"]})
                cx, cy = px(0 if door["lado"] == "L" else P.FLOOR_W, cy_)
            d.ellipse((cx - 11, cy - 11, cx + 11, cy + 11), outline=(255, 40, 230), width=3)
            tx = cx + (14 if door["lado"] == "L" else -14 if door["lado"] == "R" else 0)
            d.text((tx, cy + (22 if door["lado"] == "U" else -16)), f"{sid}>{door['destino']}", fill=(255, 160, 245), font=f,
                   anchor="lm" if door["lado"] == "L" else "rm" if door["lado"] == "R" else "mm", stroke_width=2, stroke_fill=(0, 0, 0))
        d.text(px(P.FLOOR_W // 2, alto // 2), f"sala {sid} {rooms[int(sid)]['name']}", fill=(255, 255, 255), font=f,
               anchor="mm", stroke_width=3, stroke_fill=(0, 0, 0))
    img.save(destino)
    print("verificacion ->", destino)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--grafo", type=Path, default=HERE / "mapas/mapa_c.json")
    ap.add_argument("--salida", type=Path, default=HERE / "fondos")
    ap.add_argument("--escala", type=float, default=1.0)
    ap.add_argument("--calidad", type=int, default=85)
    ap.add_argument("--solo", default="", help="ids de sala (prueba rapida)")
    ap.add_argument("--verifica", type=Path, default=None)
    a = ap.parse_args()
    grafo = json.loads(a.grafo.read_text(encoding="utf-8"))
    nombre = a.grafo.stem
    with tempfile.TemporaryDirectory() as tmp:
        rects_f = Path(tmp) / "rects.json"
        cmd = [sys.executable, str(POSTER / "poster_arpg.py"), "--v3", "--grafo", str(a.grafo.resolve()), "--sin-carteles",
               "--out", tmp, "--name", nombre]
        if a.solo:
            cmd += ["--solo", a.solo]
        subprocess.run(cmd, check=True, env={**os.environ, "POSTER_RECTS": str(rects_f)})
        rects = json.loads(rects_f.read_text())
        img = Image.open(Path(tmp) / f"{nombre}.png").convert("RGB")
    rooms = P.parse_rooms()
    e = a.escala
    if e != 1.0:
        img = img.resize((round(img.width * e), round(img.height * e)), Image.LANCZOS)
    salas = {}
    for sid in sorted(rects, key=int):
        # la caja de poster_arpg_juego empieza 152 px (muro del fondo) por encima del borde norte del suelo
        x0, ytop = rects[sid][0], rects[sid][1] + 152
        nb = rooms[int(sid)]["blocks"]
        salas[sid] = {"x0": round((x0 + P.WALL) * e), "y0": round((ytop + nb * P.BLOCK_H) * e), "bloques": nb}
    a.salida.mkdir(parents=True, exist_ok=True)
    jpg = a.salida / f"{nombre}.jpg"
    img.save(jpg, quality=a.calidad, optimize=True, subsampling=0)
    meta = {"ancho": img.width, "alto": img.height, "escala": int(e) if e == int(e) else e, "salas": salas}
    (a.salida / f"{nombre}.json").write_text(json.dumps(meta, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(f"fondo {img.width}x{img.height} {jpg.stat().st_size / 1e6:.2f} MB -> {jpg}")
    if a.verifica:
        verifica(jpg, meta, grafo, a.verifica)


if __name__ == "__main__":
    main()
