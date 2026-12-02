#!/usr/bin/env python3
"""Bake the cathedral floor, wall, lapidas, columns, benches, candles and reliquary into the strip kit."""
import argparse
import json
import os
import struct
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PROP_DIR = ROOT / "assets/environment/cathedral/props/render"
LAPIDA_DIR = ROOT / "assets/environment/cathedral/lapidas"
WALL_PNG = ROOT / "assets/environment/cathedral/muros/muro_izq_128.png"
END_PNGS = (ROOT / "assets/environment/cathedral/muros/muro_fondo_ciego.png",
            ROOT / "assets/environment/cathedral/muros/muro_fondo_pasante.png")   # 256x152 px: tiles 32x19, base del muro en la ultima fila
END_W_TILES, END_H_TILES = 32, 19
HOLE_PNG = ROOT / "assets/environment/cathedral/muros/hueco_izq.png"   # 24x280 px: hueco lateral de dos modulos (tapa y cara de corte del modulo norte, vacio, cuernos del sur), filas -40..239 del bloque
HOLE_H_TILES = 35
HOLE_TOP_PX = 40                    # la ventana empieza 40 px por encima de la fila del bloque donde empieza el vacio menos 96 (R = -40)
HOLE_FACE_PX = 112                  # alto del muro en pantalla: la fila R del arte es el suelo R + 112 (profundidad de oclusion)
HOLE_OCC_FROM, HOLE_OCC_TILES = 240, 14   # el modulo sur se pinta desde la fila 240 de la ventana del hueco (G0 + 144); 14 filas de tiles de oclusion
PROP_PALETTE = ROOT / "assets/environment/cathedral/palette/palette.json"
OUTPUT = ROOT / "source/strip_kit.c"
DEFAULT_PROPS = ("columna_entera", "banco_entero", "relicario", "vela",
                 "lapida_3x2_cruz", "lapida_3x2_cab", "lapida_2x1_cruz", "lapida_2x1_cab",
                 "banco_grupo4", "santo", "sacos", "verja", "columna", "banco_grupo4_roto",
                 "sacos_b", "sacos_remate", "sacos_remate_der", "alambre", "santo_der",
                 # piezas tematicas de las salas del poster (tools/encuentros/gen_salas_rom.py)
                 "banco_roto", "banco_volcado", "capullo", "cepo", "lapida_pie", "candelabro_pie", "calaveras_pila",
                 "huesos_monton", "reclinatorio", "catre", "biombo", "palangana", "osario_estante", "osario_lado",
                 "sarcofago", "brasero", "sarcofago_lado", "altar_pie")
# Room furniture of the encounter rooms (salas ARPG). Only the upper door is placed by the
# compositor: it never changes, so baking it gives the real art plus its occlusion. The chests and
# the travel altar keep the software-fixture path (source/encounters_act1.c) because their state
# changes at run time and a baked tile could not be replaced; they take their art from
# include/enc_room_gfx.h, generated from the same renders by tools/props/gen_room_sprites.py.
ROOM_PROPS = ()   # la puerta superior ya no es una pieza: es el arco central del muro del fondo (END_PNGS)
ROOM_PIECE_IDS = {"puerta": 200, "cofre_cerrado": 201, "cofre_abierto": 202, "altar": 203}
# Only phase each room piece is baked at. (12, 0) makes the door art land centred on the nave axis
# when enc_place_piece() snaps it to the nearest legal tile (see ROOM_DOOR_PHASE below).
ROOM_PHASES = {"puerta": [(12, 0)]}
# Piece ids emitted in StripStamp.piece_id; must match enum STRIP_PIECE_* in include/strip_kit.h.
PIECE_IDS = {
    "columna_entera": 1, "banco_entero": 2, "relicario": 3, "vela": 4,
    "lapida_3x2_cruz": 5, "lapida_3x2_cab": 6, "lapida_2x1_cruz": 7, "lapida_2x1_cab": 8,
    "banco_grupo4": 9, "santo": 10,
    "sacos": 11, "verja": 12, "columna": 13, "banco_grupo4_roto": 14,
    "sacos_b": 15, "sacos_remate": 16, "sacos_remate_der": 17, "alambre": 18,
    "santo_der": 19,
    "banco_roto": 20, "banco_volcado": 21, "capullo": 22, "cepo": 23, "lapida_pie": 24, "candelabro_pie": 25,
    "calaveras_pila": 26, "huesos_monton": 27, "reclinatorio": 28, "catre": 29, "biombo": 30, "palangana": 31,
    "osario_estante": 32, "osario_lado": 33, "sarcofago": 34, "brasero": 35, "sarcofago_lado": 36, "altar_pie": 37,
    "puerta": 200, "cofre_cerrado": 201, "cofre_abierto": 202, "altar": 203,
}
LAPIDA_NAMES = ("lapida_3x2_cruz", "lapida_3x2_cab", "lapida_2x1_cruz", "lapida_2x1_cab")
# Decorado con rectangulo de colision propio (planta de la sala): la estampa no escribe colision, para
# que el rect de enc_block_rects() siga siendo el unico que bloquea. Ese rect es la huella de apoyo de
# la pieza en el render (la franja donde apoya), no la caja del sprite: si el arte cambia, se recalcula.
DECOR_PIECES = ("sacos", "sacos_b", "sacos_remate", "sacos_remate_der", "alambre", "verja")
# Piezas sin carpeta propia: se componen en el baker a partir de otras.
COMPOSITE_NAMES = ("banco_grupo4", "banco_grupo4_roto")
# Bancos de cada grupo, de arriba abajo (banco_roto como alternativa dentro del grupo).
BENCH_GROUPS = {"banco_grupo4": ("banco_entero",) * 4,
                "banco_grupo4_roto": ("banco_entero", "banco_roto", "banco_entero", "banco_entero")}
WALL_BACKDROP_RGB = (0x1c, 0x19, 0x20)
WALL_TILE_COLS = 6            # 48 px por lado
WALL_MAX_NEW_COLORS = 32
# Las lapidas v5 son el propio suelo: floor_origin_px [0, 16] -> fase (pc=0, pr=2) es el origen del arte.
LAPIDA_PHASE = (0, 2)
# Fases horneadas de cada lapida: la del arte y la del damero invertido (2 tiles a la derecha, 1 abajo).
# Una estampa (pc, pr) vale en (x, y) si (x - pc) % 4 == 0 y (y - pr) % 2 == 0 (DESIGN-ARCHIVE.md 6.9.1b).
LAPIDA_PHASES = ((0, 2), (2, 3))
GROUP_STEP_PX = 24            # paso vertical de banco_grupo4 (3 tiles)
GROUP_BANKS = 4
# Fases de vela: x_tile & 15 en {0,2,4,6,9,11,13,15} con pr en {1,9}; una fase por x.
VELA_PHASES = ((0, 1), (4, 1), (9, 1), (13, 1), (2, 9), (6, 9), (11, 9), (15, 9))
OCCLUSION_CAPACITY = 32768


def color_value(v):
    return (int(v, 16) if isinstance(v, str) else int(v)) | 0x8000


def rgb555(c):
    return np.array([(c & 31) * 255 // 31,
                     ((c >> 5) & 31) * 255 // 31,
                     ((c >> 10) & 31) * 255 // 31], dtype=np.uint8)


def lab(rgb):
    v = np.asarray(rgb, dtype=np.float64) / 255.0
    v = np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)
    xyz = v @ np.array([[.4124564, .3575761, .1804375],
                        [.2126729, .7151522, .0721750],
                        [.0193339, .1191920, .9503041]])
    xyz /= np.array([.95047, 1.0, 1.08883])
    d = 6 / 29
    f = np.where(xyz > d ** 3, np.cbrt(xyz), xyz / (3 * d * d) + 4 / 29)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]),
                     200 * (f[..., 1] - f[..., 2])], axis=-1)


def flip_bytes(data, h, v):
    a = np.frombuffer(data, dtype=np.uint8).reshape(8, 8)
    if h: a = a[:, ::-1]
    if v: a = a[::-1, :]
    return a.tobytes()


class Tiles:
    def __init__(self):
        self.data = [bytes(64)]
        self.index = {self.data[0]: 0}

    def add(self, data):
        options = [(flip_bytes(data, h, v), h, v) for v in (0, 1) for h in (0, 1)]
        canonical, h, v = min(options, key=lambda x: x[0])
        idx = self.index.get(canonical)
        # El indice puede quedar desalineado con self.data tras reordenar/remplazar tiles:
        # si la entrada cacheada no guarda esos bytes, hay que añadir el tile de verdad.
        if idx is not None and self.data[idx] != canonical:
            idx = None
        if idx is None:
            idx = len(self.data)
            self.index[canonical] = idx
            self.data.append(canonical)
        return idx | (0x4000 if h else 0) | (0x8000 if v else 0)


_ACTIVE_LIGHT_TINT = None      # (r, g, b) por canal: luz de sala del ARPG (tools/arpg_light_rooms.json); solo suelo, muros y lapidas


def _tint_bgr555(c, tint):
    r = min(31, max(0, int(round((c & 31) * tint[0]))))
    g = min(31, max(0, int(round(((c >> 5) & 31) * tint[1]))))
    b = min(31, max(0, int(round(((c >> 10) & 31) * tint[2]))))
    return (b << 10) | (g << 5) | r


def _tint_rgba(arr):
    """Tinta el RGB de un PNG (muros, lapidas) con la luz activa; el alfa no cambia."""
    if _ACTIVE_LIGHT_TINT is None:
        return arr
    f = arr.astype(np.float32)
    for k in range(3):
        f[..., k] = np.clip(f[..., k] * _ACTIVE_LIGHT_TINT[k], 0, 255)
    return f.astype(np.uint8)


def read_floor(directory):
    src = json.loads((directory / "floor.json").read_text(encoding="utf-8"))
    if src.get("period_tiles") != [16, 16]:
        raise ValueError("period_tiles must be [16, 16]")
    colors = [color_value(c) for c in src["palette"]]
    if _ACTIVE_LIGHT_TINT is not None:
        colors = [_tint_bgr555(c, _ACTIVE_LIGHT_TINT) for c in colors]
    raw = src["tiles"]
    if not raw or any(len(t) != 64 for t in raw):
        raise ValueError("floor tiles must each contain 64 indices")
    if any(not isinstance(i, int) or i < 0 or i >= len(colors) for t in raw for i in t):
        raise ValueError("floor tile has an invalid palette index")
    grid = src["floor_map"]
    if len(grid) != 16 or any(len(r) != 16 for r in grid):
        raise ValueError("floor_map must be 16x16")
    for row in grid:
        for c in row:
            if not all(k in c for k in ("t", "h", "v")) or c["t"] not in range(len(raw)) or c["h"] not in (0, 1) or c["v"] not in (0, 1):
                raise ValueError("invalid floor_map entry")
    return colors, raw, grid


def reduce_floor_variants(grid, keep=2):
    """Tile-budget measure (2026-11-20): keep at most `keep` slab variants per checkerboard cell
    class and map every other slab of that class to the most frequent one.

    The cathedral floor repeats a 16x16 tile period built from five Tripo slabs, each rendered with
    its own wear (losa_grieta, losa_rota, losa_cera, losa_sangre) and photographed at four different
    texture offsets, so most of the 92 floor tiles are one-off noise of the same stone. A cell's class
    is (x % 4, y % 2, (x // 2 + y) & 1): the rombo family and the A/B stone of the damero. Collapsing
    a class to its most frequent variants keeps the damero and the special slabs that repeat while
    dropping the one-off offsets; with keep=2 the floor goes from 92 to 16 tiles, and the kit fits
    the four real props and still leaves room for the lapidas.
    """
    classes = {}
    for y in range(len(grid)):
        for x in range(len(grid[y])):
            c = grid[y][x]
            k = (x % 4, y % 2, ((x // 2) + y) & 1)
            classes.setdefault(k, Counter())[(c["t"], c["h"], c["v"])] += 1
    kept = {k: [v for v, _ in cnt.most_common(keep)] for k, cnt in classes.items()}
    out = []
    for y in range(len(grid)):
        row = []
        for x in range(len(grid[y])):
            c = grid[y][x]
            k = (x % 4, y % 2, ((x // 2) + y) & 1)
            v = (c["t"], c["h"], c["v"])
            if v not in kept[k]:
                v = kept[k][0]
            row.append({"t": v[0], "h": v[1], "v": v[2]})
        out.append(row)
    return out


def make_floor_tiles(colors, raw, grid, tiles):
    palette = [0]
    remap = {}
    for c in colors:
        if c not in remap:
            remap[c] = len(palette)
            palette.append(c)
    raw_to_map = []
    pixel_tiles = []
    for tile in raw:
        pixels = np.array([remap[colors[i]] for i in tile], dtype=np.uint8)
        pixel_tiles.append(pixels)
        raw_to_map.append(tiles.add(pixels.tobytes()))
    floor_map = []
    for row in grid:
        expanded = []
        for cell in row:
            encoded = raw_to_map[cell["t"]]
            requested = (0x4000 if cell["h"] else 0) | (0x8000 if cell["v"] else 0)
            encoded = (encoded & 0x3fff) | ((encoded ^ requested) & 0xc000)
            expanded.append(encoded)
        # The 16-tile period repeats across the 64-tile lane: repeat the whole row, not each tile.
        floor_map.append(expanded * 4)
    return palette, pixel_tiles, floor_map


def floor_color(pixel_tiles, colors, grid, x, y):
    # x, y are pixels; the 16x16 period grid is indexed in tiles.
    cell = grid[(y >> 3) % 16][(x >> 3) % 16]
    px = x % 8
    py = y % 8
    if cell["h"]: px = 7 - px
    if cell["v"]: py = 7 - py
    pidx = int(pixel_tiles[cell["t"]][py * 8 + px])
    return pidx


def read_prop_palette():
    colors = [color_value(c) for c in json.loads(PROP_PALETTE.read_text(encoding="utf-8"))["bgr555_hex"]["props"]]
    rgbs = np.stack([rgb555(c) for c in colors])
    return colors, lab(rgbs)


def quantize_props(im, prop_lab):
    rgb = np.asarray(im.convert("RGBA"))[:, :, :3]
    points = lab(rgb.reshape(-1, 3))
    result = np.empty(len(points), dtype=np.uint8)
    for i in range(0, len(points), 4096):
        block = points[i:i + 4096]
        dist = ((block[:, None] - prop_lab[None]) ** 2).sum(axis=2)
        result[i:i + len(block)] = np.argmin(dist, axis=1)
    return result.reshape(rgb.shape[:2])


def piece_depth_runs(depth, rgba, foot_anchor_y_px):
    """depth.png holds, per surface pixel, the sprite-local Y of the ground under it (the same
    contract as a map's occlusion_depth.png, in this sprite's pixels). Runs store it relative to
    the footprint anchor, which strip.c adds back to the stamp's world Y."""
    d = np.asarray(depth.convert("RGB"), dtype=np.int32)
    alpha = np.asarray(rgba)[:, :, 3] >= 128
    valid = (d[:, :, 2] >= 128) & alpha
    value = d[:, :, 0] * 256 + d[:, :, 1]
    if not valid.any(): raise ValueError("depth.png has no valid depth")
    if value[valid].min() < 0 or value[valid].max() > len(valid):
        raise ValueError("depth.png values are not sprite-local Y; re-run tools/props/prerender_props.py")
    baseline = foot_anchor_y_px
    runs = []
    for y in range(len(valid)):
        x = 0
        while x < valid.shape[1]:
            if not valid[y, x]:
                x += 1
                continue
            x0, dv = x, int(value[y, x])
            x += 1
            while x < valid.shape[1] and valid[y, x] and abs(int(value[y, x]) - dv) <= 1:
                x += 1
            runs.append((x0, y, x - x0, dv - baseline))
    return runs


def footprint_runs(im):
    """Read white as solid, at 4x4 floor cells. An empty mask is an error, never a full rectangle."""
    a = np.asarray(im.convert("L"))
    grid_h, grid_w = a.shape[0] // 4, a.shape[1] // 4
    cells = np.zeros((grid_h, grid_w), dtype=bool)
    for cy in range(grid_h):
        for cx in range(grid_w):
            cell = a[cy * 4:cy * 4 + 4, cx * 4:cx * 4 + 4]
            cells[cy, cx] = np.mean(cell >= 128) > .40
    if not cells.any():
        raise ValueError("footprint.png has no solid cell; re-run tools/props/prerender_props.py")
    return cells_to_runs(cells)


def cells_to_runs(cells):
    runs = []
    for cy, row in enumerate(cells):
        cx = 0
        while cx < cells.shape[1]:
            if not row[cx]:
                cx += 1
                continue
            x0 = cx
            while cx < cells.shape[1] and row[cx]:
                cx += 1
            runs.append((x0, cy, cx - x0))
    return runs


def shadow_color(c):
    # mismo oscurecimiento al 50 % que apply_shadow_fast (source/main.c)
    return ((c & 0x7BDE) >> 1) | 0x8000


def piece_layout(name):
    folder = PROP_DIR / name
    color = Image.open(folder / "color.png").convert("RGBA")
    depth = Image.open(folder / "depth.png")
    foot = Image.open(folder / "footprint.png")
    w, h = color.size
    meta = json.loads((folder / "meta.json").read_text(encoding="utf-8"))
    if w % 8 or h % 8: raise ValueError(f"{name}: dimensions must be multiples of 8")
    if meta.get("piece") != name or meta.get("size_px") != [w, h]:
        raise ValueError(f"{name}: meta.json identity or size does not match color.png")
    if depth.size != color.size or foot.size != color.size:
        raise ValueError(f"{name}: color, depth and footprint dimensions must match")
    rgba = np.asarray(color)
    if not np.isin(rgba[:, :, 3], [0, 255]).all(): raise ValueError(f"{name}: alpha must be binary")
    # 0 libre, 1 cuerpos, 2 cobertura baja (cuerpos; los disparos pasan por encima), 3 cuerpos y disparos
    value = (3 if name in ("columna_entera", "santo", "santo_der", "columna", "osario_lado", "osario_estante") else
             0 if name in DECOR_PIECES else 2 if name.startswith("banco") else 1)
    try:
        foot_runs = footprint_runs(foot)
    except ValueError as e:
        raise ValueError(f"{name}: {e}") from None
    foot_anchor_y_px = max((y * 4 + 4 for _, y, _ in foot_runs), default=0)
    depth_runs = piece_depth_runs(depth, rgba, foot_anchor_y_px)
    layout = {"name": name, "value": value, "foot_runs": foot_runs,
              "foot_anchor_y_px": foot_anchor_y_px, "depth_runs": depth_runs,
              "rgba": rgba, "shadow": None, "ox": 0, "oy": 0, "w": w, "h": h}
    shadow_path = folder / "shadow.png"
    if shadow_path.exists():
        dx, dy = meta.get("shadow_offset_px", [0, 0])
        sw, sh = meta.get("shadow_canvas_px", [0, 0])
        if dx > 0 or dy > 0 or dx % 8 or dy % 8 or sw % 8 or sh % 8:
            raise ValueError(f"{name}: shadow_offset_px must be <= 0 and multiples of 8; canvas multiples of 8")
        ox, oy = -dx, -dy
        if ox + w > sw or oy + h > sh: raise ValueError(f"{name}: color.png does not fit in shadow canvas")
        shadow_img = np.asarray(Image.open(shadow_path).convert("L")) > 127
        if shadow_img.shape != (sh, sw): raise ValueError(f"{name}: shadow.png size does not match shadow_canvas_px")
        full = np.zeros((sh, sw, 4), np.uint8)
        full[oy:oy + h, ox:ox + w] = rgba
        layout.update(rgba=full, shadow=shadow_img & (full[:, :, 3] < 128), ox=ox, oy=oy, w=sw, h=sh)
        # los datos de colision y profundidad se calculan en el encuadre de color.png y se desplazan
        layout["foot_runs"] = [(x + ox // 4, y + oy // 4, n) for x, y, n in foot_runs]
        layout["foot_anchor_y_px"] += oy
        layout["depth_runs"] = [(x + ox, y + oy, n, d) for x, y, n, d in depth_runs]
    return layout


def lapida_layout(name):
    """Lapida v5: a flat stamp (no footprint, no occlusion) whose pixels are the stone where
    alpha >= 128 and the floor of its phase elsewhere; the baker fills the floor part."""
    meta = json.loads((LAPIDA_DIR / "lapidas_meta.json").read_text(encoding="utf-8"))[name]
    rgba = _tint_rgba(np.asarray(Image.open(LAPIDA_DIR / f"{name}.png").convert("RGBA")))
    h, w = rgba.shape[:2]
    if [w, h] != meta["size_px"]: raise ValueError(f"{name}: png size does not match lapidas_meta.json")
    if w % 8 or h % 8: raise ValueError(f"{name}: dimensions must be multiples of 8")
    if list(meta["floor_origin_px"]) != [LAPIDA_PHASE[0] * 8, LAPIDA_PHASE[1] * 8]:
        raise ValueError(f"{name}: floor_origin_px must match LAPIDA_PHASE")
    if not np.isin(rgba[:, :, 3], [0, 255]).all(): raise ValueError(f"{name}: alpha must be binary")
    return {"name": name, "value": 0, "foot_runs": [], "foot_anchor_y_px": 0, "depth_runs": [],
            "rgba": rgba, "shadow": None, "ox": 0, "oy": 0, "w": w, "h": h}


def crop_bench_canvas(lay, target_h_px=None):
    """Clamp a bench stamp to a 32 px (4-tile) canvas anchored at the footprint base so two
    benches 32 px apart never share a tile row. banco_entero only loses its empty bottom row."""
    if target_h_px is None:
        target_h_px = BENCH_CANVAS_H_PX
    sh = lay["h"]
    if sh <= target_h_px:
        return lay
    anchor = lay["foot_anchor_y_px"]
    y0 = max(0, min(sh - target_h_px, anchor - target_h_px))
    y1 = y0 + target_h_px
    new = dict(lay)
    new["rgba"] = lay["rgba"][y0:y1, :]
    new["shadow"] = lay["shadow"][y0:y1, :] if lay["shadow"] is not None else None
    new["oy"] = lay["oy"] - y0
    new["h"] = y1 - y0
    new["foot_runs"] = [(x, y - y0 // 4, n) for x, y, n in lay["foot_runs"]]
    new["foot_anchor_y_px"] = anchor - y0
    new["depth_runs"] = [(x, y - y0, n, d) for x, y, n, d in lay["depth_runs"]]
    return new


def compose_bench_group(name="banco_grupo4"):
    """banco_grupo4: four banco_entero stacked GROUP_STEP_PX apart (3 tiles), painted in order of y
    so each lower bank, body and shadow, covers the one above. The footprint is the union of the
    four. Each depth run keeps the ground of its own bank (rebased to the group's footprint anchor)
    and is kept only where its bank is the visible one."""
    banks = [crop_bench_canvas(piece_layout(b)) for b in BENCH_GROUPS[name]]
    bank = banks[0]
    bh, bw = bank["h"], bank["w"]
    if any((b["h"], b["w"]) != (bh, bw) for b in banks):
        raise ValueError(f"{name}: all benches of a group need the same canvas")
    H = GROUP_STEP_PX * (GROUP_BANKS - 1) + bh
    def src(b):
        op = b["rgba"][:, :, 3] >= 128
        sh = (b["shadow"] if b["shadow"] is not None else np.zeros((bh, bw), bool)) & ~op
        return b["rgba"], op, sh, op | sh
    rgba = np.zeros((H, bw, 4), np.uint8)
    shadow = np.zeros((H, bw), bool)
    owner = np.full((H, bw), -1, np.int16)
    cells = set()
    for i in range(GROUP_BANKS):
        dy = i * GROUP_STEP_PX
        bank = banks[i]
        src_rgba, src_op, src_sh, touched = src(bank)
        r = rgba[dy:dy + bh]
        s = shadow[dy:dy + bh]
        o = owner[dy:dy + bh]
        r[touched] = 0
        r[src_op, :3] = src_rgba[src_op, :3]
        r[src_op, 3] = 255
        s[touched] = src_sh[touched]
        o[touched] = i
        for x, y, n in bank["foot_runs"]:
            for cx in range(x, x + n):
                cells.add((cx, y + dy // 4))
    grid = np.zeros((H // 4, bw // 4), bool)
    for cx, cy in cells:
        grid[cy, cx] = True
    foot_runs = cells_to_runs(grid)
    anchor_g = max(y * 4 + 4 for _, y, _ in foot_runs)
    depth_runs = []
    for i in range(GROUP_BANKS):
        dy = i * GROUP_STEP_PX
        bank = banks[i]
        d_shift = dy + bank["foot_anchor_y_px"] - anchor_g
        for x, y, n, d in bank["depth_runs"]:
            yy = y + dy
            px = x
            while px < x + n:
                if owner[yy, px] != i:
                    px += 1
                    continue
                x0 = px
                while px < x + n and owner[yy, px] == i:
                    px += 1
                depth_runs.append((x0, yy, px - x0, d + d_shift))
    return {"name": name, "value": 2, "foot_runs": foot_runs,       # los bancos son cobertura baja
            "foot_anchor_y_px": anchor_g, "depth_runs": depth_runs,
            "rgba": rgba, "shadow": shadow & (rgba[:, :, 3] < 128), "ox": 0, "oy": 0, "w": bw, "h": H}


def source_layout(name):
    if name in LAPIDA_NAMES: return lapida_layout(name)
    if name in COMPOSITE_NAMES: return compose_bench_group(name)
    return piece_layout(name)


def has_art(name):
    if name in COMPOSITE_NAMES: return True
    if name in LAPIDA_NAMES: return (LAPIDA_DIR / f"{name}.png").is_file()
    return (PROP_DIR / name / "color.png").is_file()


def shadow_colors_for_all_floor(floor_palette):
    """Cualquier pixel de suelo puede quedar bajo una sombra segun la fase donde se estampe la pieza: las salas con piezas
    propias (tools/encuentros/gen_salas_rom.py) hornean sus estampas en fases arbitrarias, asi que el kit base reserva el
    oscurecido de TODOS los colores de suelo."""
    out = []
    for c in list(floor_palette[1:]):
        sc = shadow_color(c)
        if sc not in floor_palette and sc not in out: out.append(sc)
    return out


def bake_stamp_tiles(lay, q, pc, pr, floor_pixels, floor_palette, floor_grid, floor_count, final_idx, tiles):
    """Tilemap (h/8 x w/8, entradas internas de Tiles.add) de la pieza `lay` estampada con su esquina en la fase (pc, pr) del suelo."""
    w, h, rgba, shadow = lay["w"], lay["h"], lay["rgba"], lay["shadow"]
    stamp_tiles = np.zeros((h // 8, w // 8), dtype=np.uint16)
    for ty in range(h // 8):
        for tx in range(w // 8):
            sl = rgba[ty*8:ty*8+8, tx*8:tx*8+8]
            opaque = sl[:, :, 3] >= 128
            shade = shadow[ty*8:ty*8+8, tx*8:tx*8+8] if shadow is not None else np.zeros((8, 8), bool)
            if not opaque.any() and not shade.any(): continue
            pix = np.empty((8, 8), dtype=np.uint8)
            for py in range(8):
                for px in range(8):
                    if opaque[py, px]:
                        qi = int(q[ty*8+py, tx*8+px])
                        pix[py, px] = floor_count + 1 + qi if final_idx is None else final_idx[qi]
                    else:
                        fi = floor_color(floor_pixels, floor_palette, floor_grid,
                                         pc * 8 + tx*8 + px, pr * 8 + ty*8 + py)
                        if shade[py, px]:
                            pix[py, px] = floor_palette.index(shadow_color(floor_palette[fi]))
                        else:
                            pix[py, px] = fi
            stamp_tiles[ty, tx] = tiles.add(pix.tobytes())
    return stamp_tiles


def load_pieces(names, phases, floor_pixels, floor_grid, floor_palette, prop_lab, tiles, phase_map=None, props=None,
                shadows_for_all_floor=False):
    layouts = [source_layout(name) for name in names]

    def phases_for(name):
        if phase_map and name in phase_map: return phase_map[name]
        if name in LAPIDA_NAMES: return [LAPIDA_PHASE]
        return phases

    # Entradas nuevas de paleta: suelo oscurecido bajo la sombra de cada pieza, en sus fases usadas.
    shadow_colors = []
    for lay in layouts:
        if lay["shadow"] is None: continue
        ys, xs = np.nonzero(lay["shadow"])
        for pc, pr in phases_for(lay["name"]):
            for y, x in zip(ys, xs):
                c = shadow_color(floor_palette[floor_color(floor_pixels, floor_palette, floor_grid, pc * 8 + int(x), pr * 8 + int(y))])
                if c not in floor_palette and c not in shadow_colors: shadow_colors.append(c)
    if shadows_for_all_floor:
        for c in shadow_colors_for_all_floor(floor_palette):
            if c not in shadow_colors: shadow_colors.append(c)
    floor_palette.extend(shadow_colors)
    floor_count = len(floor_palette) - 1
    # Con `props`, los pixeles de pieza se escriben ya con su indice FINAL de paleta (los colores de
    # props se anaden despues del suelo y las sombras, en orden): los tiles se deduplican al crearlos y
    # el tope de 1024 se mide sobre tiles reales, no sobre tiles que solo difieren en un indice temporal.
    final_idx = None
    if props is not None:
        pal_final = list(floor_palette)
        final_idx = []
        for c in props:
            if c not in pal_final: pal_final.append(c)
            final_idx.append(pal_final.index(c))
    result = []
    for lay in layouts:
        name = lay["name"]
        q = quantize_props(Image.fromarray(lay["rgba"]), prop_lab)
        for pc, pr in phases_for(name):
            stamp_tiles = bake_stamp_tiles(lay, q, pc, pr, floor_pixels, floor_palette, floor_grid, floor_count,
                                           final_idx, tiles)
            result.append({"name": name, "piece_id": PIECE_IDS.get(name, 0), "w": lay["w"]//8, "h": lay["h"]//8,
                           "phase_col": pc, "phase_row": pr,
                           "foot_runs": lay["foot_runs"],
                           "foot_anchor_y_px": lay["foot_anchor_y_px"],
                           "foot_value": lay["value"], "tiles": stamp_tiles,
                           "depth_runs": lay["depth_runs"]})
    return result, shadow_colors


def hash32(v):
    v ^= v >> 16; v = (v * 0x7feb352d) & 0xffffffff
    v ^= v >> 15; v = (v * 0x846ca68b) & 0xffffffff
    return (v ^ (v >> 16)) & 0xffffffff


def band_hash(seed, band, salt):
    return hash32(seed ^ ((band & 0xffffffff) * 0x9e3779b9 & 0xffffffff) ^ salt)


def placements(stamps, seed, band, occupied):
    wanted = (band_hash(seed, band, 0x68bc21eb) & 3) + 1
    anchor = band >> 2
    step = band & 3
    a = (band_hash(seed, anchor, 0x51ed270b) & 7) - 3
    b = (band_hash(seed, anchor + 1, 0x51ed270b) & 7) - 3
    delta = b - a
    lane = 256 + (a + int(delta * step / 4)) * 4
    for n in range(wanted):
        rh = band_hash(seed, band, (0x02e5be93 + n * 0x9e3779b9) & 0xffffffff)
        idx = rh % len(stamps); s = stamps[idx]
        first_x = s["phase_col"]
        while first_x < 12: first_x += 16
        xs = (64 - 6 - s["w"] - first_x) // 16 + 1
        ys = (16 - s["h"] - s["phase_row"]) // 16 + 1
        if xs <= 0 or ys <= 0 or s["phase_row"] + s["h"] > 16:
            continue
        for attempt in range(16):
            p = hash32((rh + attempt * 0x85ebca6b) & 0xffffffff)
            x, y = first_x + (p % xs) * 16, s["phase_row"] + ((p >> 16) % ys) * 16
            if x * 8 < lane + 32 and lane - 32 < (x + s["w"]) * 8: continue
            if any(x < ox+ow and ox < x+s["w"] and y < oy+oh and oy < y+s["h"] for ox, oy, ow, oh in occupied): continue
            occupied.append((x, y, s["w"], s["h"]))
            yield idx, x, y
            break


# Compositor v2 (DESIGN-ARCHIVE.md 6.9.1b, "Compositor v2: la pantalla como unidad").
# Bloque = 384 px = 48 filas de tiles = 2 pantallas de 24 filas (A = filas 0..23, B = 24..47) = 3 bandas.
# Mapa banda -> bloque (identico en source/strip.c, band_block()):
#   bandas iniciales b < 16:  bloque b // 3,                  desplazamiento (b % 3) * 16
#   bandas de rebase b >= 16: g = (b - 16) // 6, k = (b - 16) % 6,
#                             bloque -2 * (g + 1) + k // 3,   desplazamiento (k % 3) * 16
# Los bloques consecutivos quedan contiguos en el espacio y dentro de un bloque la fila 0 es la de arriba.
# El bloque mayor esta mas abajo (el jugador sube desde y=1792). Por eso el jugador entra antes por la
# mitad B (filas 24..47) que por la A; el numero de pantalla (2 * bloque + s) crece hacia abajo.
BLOCK_TILES = 48
SCREEN_TILES = 24
BAND_TILES = 16
# Bloques 4 y 5 (bandas 12..15) vacios al inicio: el jugador empieza en la banda 14.
STRIP_START_CLEAR_BANDS = 4
CATEDRAL_CLEAR_BANDS = range(16 - STRIP_START_CLEAR_BANDS, 16)
# Posiciones de tile fijas; la fila va relativa a la pantalla.
COLUMN_X = (7, 51)          # columna_entera izquierda / derecha (fases pc 7 y 3)
COLUMN_DY = 9               # base del sprite (fila 15 de 16) en la fila 23 (A) o 47 (B)
RIGHT_BENCH_X = 35          # banco_grupo4 derecho (pc 3)
LEFT_BENCH_X = (19, 16)     # banco_grupo4 izquierdo: pc 3 o pc 0, por hash; pasillo 64 o 88 px
BENCH_DY = (0, 8)           # fila de inicio del banco dentro de la pantalla (pr 0 u 8)
RELIC_X = 28                # relicario en el eje (pc 12); fila 9 (A, pr 9) o 33 (B, pr 1)
RELIC_DY = 9
SANTO_X = (16, 40)          # santo izquierdo / derecho en el crucero/relicario (fases pc 0 y 8)
SANTO_DY = 9                # misma fila que relicario y columna (pr 9 en pantalla A, pr 1 en B)
TOMB_X_MIN, TOMB_X_MAX = 7, 41   # lapida: x de la estampa dentro de 56..456 px
VELA_REACH = 3              # velas junto a columna: +-3 tiles (+-24 px)
RELIC_VELA_REACH = 5        # velas junto a relicario: +-5 tiles (+-40 px)
BLOCK_MAX_PIECES = 48       # tope de piezas por bloque (strip.c reserva el mismo array)
STRIP_AXIS_PX = 256         # eje de la nave
# Salts nuevos y compartidos con source/strip.c (los de la version 1 se han retirado).
S_SCREEN_TYPE = 0x243F6A88
S_BENCH_LX = 0x85A308D3
S_BENCH_LY = 0x13198A2E
S_BENCH_RY = 0x03707344
S_VELA_N = 0xA4093822
S_VELA_PICK = 0x299F31D0
S_REL_VN = 0x082EFA98
S_REL_PICK = 0xEC4E6C89
S_LAP_N = 0x452821E6
S_LAP_POS = 0x38D01377
S_LAP_VAR = 0xBE5466CF
S_LAP_GRP = 0x34E90C6C
S_LAP_GLEN = 0xC0AC29B7
S_LAP_GPOS = 0xC97C50DD
S_LAP_GVAR = 0x3F84D5B5
FLOOR_LEFT_PX, FLOOR_RIGHT_PX = 48, 464
# Inner faces of the two columna_entera rows (sprite x=64 -> px 112 inside, x=416 -> px 392).
CENTRAL_LEFT_PX, CENTRAL_RIGHT_PX = 112, 392
BENCH_CANVAS_H_PX = 32       # alto del lienzo de un banco: caben 4 filas sin solapar tiles


LAPIDAS_EN_KIT = True
# Variantes de losa que se conservan por clase de celda del damero (ver reduce_floor_variants).
# Con 2 el suelo pasa de 92 a 16 tiles y el kit cabe con las cuatro piezas de sala.
FLOOR_VARIANTS_KEPT = 2
ENC_FLOOR_X, ENC_FLOOR_W = 152, 208       # suelo util de las salas (include/encounters_act1.h)
ENC_BLOCK_H = 384
ENC_PLAN = ROOT / "tools/encuentros/acto1_v2.json"
# Colocacion del poster por sala (la escribe tools/encuentros/gen_salas_rom.py con las posiciones ya legales). Si existe, manda
# sobre las plantas: las salas del ARPG toman de ahi sus piezas y el kit solo hornea las fases que usan.
SALAS_ROM = ROOT / "tools/encuentros/salas_rom_piezas.json"
ROOMS_DIR = ROOT / "nitrofiles/rooms"      # un archivo por sala (RMK1): sus piezas propias, cargadas en la pantalla de carga
# Los archivos que lleva la ROM son los de la LUZ de cada sala (tools/arpg_light_pack.py pasa --rooms y --rooms-dir con --out-kit-npz):
# sus tiles y colores salen del kit iluminado de esa luz, y base_tiles es el numero de tiles de ESE kit. El horneado del kit de dia
# solo comprueba el presupuesto y deja sus archivos en scratch/ (no se empaquetan: pisarian a los de la luz).
ROOMS_DIR_DAY = ROOT / "scratch/rooms_dia"
PIECE_MIRROR = 0x40                         # bit de piece_id de una estampa horneada en espejo (STRIP_PIECE_MIRROR en strip_kit.h)
TILE_SLOTS = 1024                           # tiles del BG1 de la pantalla inferior (banco D)
# El kit no tiene piezas espejadas: con la planta espejada el remate cambia de id (igual que enc_block_pieces).
MIRROR_SWAP = {
    "sacos_remate": "sacos_remate_der", "sacos_remate_der": "sacos_remate",
    "santo": "santo_der", "santo_der": "santo",
}


def encounter_piece_uses():
    """Every (piece, lx, ly, mirror) the encounter rooms can ask enc_place_piece() for: the pieces of
    the six plants and of the corridor, with and without mirror. (verja is drawn with OBJ sprites)."""
    d = json.loads(ENC_PLAN.read_text(encoding="utf-8"))
    uses = []
    if SALAS_ROM.is_file():
        # Las piezas propias de cada sala NO van al kit base: se hornean en un archivo por sala (bake_room_packs). El kit
        # solo lleva las del pasillo, que son comunes a todas las salas.
        for pc in d["pasillo"]["pieces"]:
            uses.append((pc["piece"], pc["x"], pc["y"], 0))
        return uses
    groups = [pl["pieces"] for pl in d["plantas"].values()] + [d["pasillo"]["pieces"]]
    for pieces in groups:
        for pc in pieces:
            for mirror in (0, 1):
                name = MIRROR_SWAP.get(pc["piece"], pc["piece"]) if mirror else pc["piece"]
                uses.append((name, pc["x"], pc["y"], mirror))
                # Una de cada cuatro agrupaciones sale con el banco roto, pero solo en la fase de fila 0 (las
                # agrupaciones de fila 8 nunca): presupuesto de tiles, igual que enc_block_pieces.
                if name == "banco_grupo4" and ((pc["y"] + 4) // 8) & 15 == 0:
                    uses.append(("banco_grupo4_roto", pc["x"], pc["y"], mirror))
    return uses


def encounter_phase_map():
    """piece -> [(phase_col, phase_row)] as enc_place_piece() (source/strip.c) derives it:
    tx = (nominal_px + 4) / 8, ty = (ly + 4) / 8, phase = (tx & 15, ty & 15), with
    nominal_px = FLOOR_X + FLOOR_W - (lx + w_px) when mirrored. w_px is the canvas width of the stamp."""
    phases = {}
    widths = {}
    for name, lx, ly, mirror in encounter_piece_uses():
        if name not in widths: widths[name] = source_layout(name)["w"]
        w_px = widths[name]
        nominal = ENC_FLOOR_X + ENC_FLOOR_W - (lx + w_px) if mirror else ENC_FLOOR_X + lx
        ph = (((nominal + 4) // 8) & 15, ((ly + 4) // 8) & 15)
        lst = phases.setdefault(name, [])
        if ph not in lst: lst.append(ph)
    return phases


def catedral_phase_map():
    """(piece -> list of (phase_col, phase_row)) that the kit bakes. Since 2026-11-17 the kit serves
    only the encounter rooms, the corridors and the lapidas (DESIGN-ROGUELIKE.md 6.13.6): the phases are derived
    from what the rooms place, so the kit fits the 1024 tiles. banco_entero is not listed: it is only
    the source of banco_grupo4 / banco_grupo4_roto, which are the benches the rooms place."""
    phases = encounter_phase_map()
    phases.update({name: list(p) for name, p in ROOM_PHASES.items() if name in ROOM_PROPS})
    # Lapidas: fuera del kit de las salas (presupuesto de 1024 tiles: con las piezas nuevas no caben ni
    # con una sola fase). enc_place_lapidas() no encuentra estampa y no coloca ninguna. Poner a True para
    # volver a hornearlas (LAPIDA_PHASES) cuando el presupuesto lo permita.
    if LAPIDAS_EN_KIT:
        phases.update({name: list(LAPIDA_PHASES) for name in LAPIDA_NAMES})
    return phases


def _stamp_for(stamps, name, x, y):
    """Return the stamp index whose baked floor phase matches world tile (x, y)."""
    pc, pr = x & 15, y & 15
    for i, s in enumerate(stamps):
        if s["name"] == name and s["phase_col"] == pc and s["phase_row"] == pr:
            return i
    return None


def _masks_overlap(ax, ay, am, bx, by, bm):
    x0, y0 = max(ax, bx), max(ay, by)
    x1 = min(ax + am.shape[1], bx + bm.shape[1])
    y1 = min(ay + am.shape[0], by + bm.shape[0])
    if x0 >= x1 or y0 >= y1:
        return False
    return bool(np.any(am[y0 - ay:y1 - ay, x0 - ax:x1 - ax] & bm[y0 - by:y1 - by, x0 - bx:x1 - bx]))


def _stamp_nz(stamp):
    """Tiles the stamp actually writes (tile != 0). Empty shadow-canvas margins stay free."""
    tiles = stamp.get("tiles")
    if tiles is None:
        return np.ones((stamp["h"], stamp["w"]), dtype=bool)
    return np.array([[int(v) & 0x3ff != 0 for v in row] for row in tiles], dtype=bool)


def band_block(band):
    """Band -> (block, row offset of the band inside its block, in tiles). Same map as strip.c."""
    if band < 16:
        return band // 3, (band % 3) * BAND_TILES
    b = band - 16
    g, k = b // 6, b % 6
    return -2 * (g + 1) + k // 3, (k % 3) * BAND_TILES


def _pick(seed, sidx, salt, sub=0):
    """Hash of (seed, screen index, salt, sub). Same bits as pick_hash() in source/strip.c."""
    return band_hash(seed, sidx, salt ^ ((sub * 0x85EBCA6B) & 0xFFFFFFFF))


def _lapida_phase_fits(pc, pr, x, y):
    """A lapida stamp baked at (pc, pr) fits tile (x, y) when x - pc is a multiple of 4 and y - pr of 2.
    Python % is already positive. Same rule as stamp_for_lapida() in source/strip.c."""
    return (x - pc) % 4 == 0 and (y - pr) % 2 == 0


def _stamp_lookup(stamps, name, x, y):
    """Index of the stamp for piece `name` at block tile (x, y). Lapidas: the stamp whose phase fits
    (x, y) by the damero rule; None when no baked phase fits, and then the piece is not placed."""
    if name in LAPIDA_NAMES:
        for i, s in enumerate(stamps):
            if s["name"] == name and _lapida_phase_fits(s["phase_col"], s["phase_row"], x, y):
                return i
        return None
    return _stamp_for(stamps, name, x, y)


def _try_place(stamps, acc, cat, name, x, y, rows, clip=False):
    """Accept the piece at block tiles (x, y) when it fits the walls, the rows and the non-empty tiles
    of everything already accepted in the block. `clip`: rows below the block's last row are dropped
    (only structure may do it: a columna's last shadow row is the next block's first row). The same
    rule runs in strip.c."""
    idx = _stamp_lookup(stamps, name, x, y)
    if idx is None:
        return False
    s = stamps[idx]
    lo, hi = rows
    if x < 6 or x + s["w"] > 58 or y < lo or y >= hi:
        return False
    if y + s["h"] > hi and not clip:
        return False
    nz = _stamp_nz(s)[:hi - y]
    for r in acc:
        if _masks_overlap(x, y, nz, r["x"], r["y"], r["nz"]):
            return False
    acc.append({"cat": cat, "name": name, "idx": idx, "x": x, "y": y, "nz": nz})
    return True


def _tomb_x0(y):
    """Smallest lapida x >= TOMB_X_MIN with x == 2 * y (mod 4), the damero joint rule of DESIGN-ARCHIVE.md 6.9.1b."""
    return TOMB_X_MIN + ((((2 * y) & 3) + 1) & 3)


def _vela_cands(stamps, xs, top):
    """Vela positions of one screen (y outer, x inner) whose baked phase exists."""
    out = []
    for y in range(top, top + SCREEN_TILES - 4 + 1):
        for x in xs:
            if x < 6 or x + 4 > 58:
                continue
            if _stamp_lookup(stamps, "vela", x, y) is None:
                continue
            out.append((x, y))
    return out


def _pick_velas(stamps, acc, seed, sidx, salt, sub0, cands, n, rows):
    if not cands:
        return
    placed = 0
    for a in range(4 * n):
        if placed == n:
            break
        x, y = cands[_pick(seed, sidx, salt, sub0 + a) % len(cands)]
        if _try_place(stamps, acc, "vel", "vela", x, y, rows):
            placed += 1


def _block_records(stamps, seed, block):
    """Accepted pieces of one block. Computation order: structure (per screen: two columns, then a
    relicario or two benches), lapidas (checked against the structure, so they never sit under a bench
    or a relicario) and velas last. Emission order is lapidas, structure, velas (_emit_order)."""
    acc = []
    kinds = [_pick(seed, 2 * block + s, S_SCREEN_TYPE) & 1 for s in (0, 1)]   # 1: relicario
    for s in (0, 1):
        sidx = 2 * block + s
        top = s * SCREEN_TILES
        for x in COLUMN_X:
            _try_place(stamps, acc, "struct", "columna_entera", x, top + COLUMN_DY, (0, BLOCK_TILES), clip=True)
        if kinds[s]:
            _try_place(stamps, acc, "struct", "relicario", RELIC_X, top + RELIC_DY, (0, BLOCK_TILES))
            for x in SANTO_X:
                _try_place(stamps, acc, "struct", "santo", x, top + SANTO_DY, (0, BLOCK_TILES))
        else:
            lx = LEFT_BENCH_X[_pick(seed, sidx, S_BENCH_LX) & 1]
            ly = top + BENCH_DY[_pick(seed, sidx, S_BENCH_LY) & 1]
            ry = top + BENCH_DY[_pick(seed, sidx, S_BENCH_RY) & 1]
            _try_place(stamps, acc, "struct", "banco_grupo4", lx, ly, (0, BLOCK_TILES))
            _try_place(stamps, acc, "struct", "banco_grupo4", RIGHT_BENCH_X, ry, (0, BLOCK_TILES))
    for s in (0, 1):
        sidx = 2 * block + s
        top = s * SCREEN_TILES
        rows = (top, top + SCREEN_TILES)
        for i in range(_pick(seed, sidx, S_LAP_N) % 3):
            y = top + _pick(seed, sidx, S_LAP_POS, i) % 13
            x0 = _tomb_x0(y)
            n_pos = (TOMB_X_MAX - x0) // 4 + 1
            x = x0 + 4 * (_pick(seed, sidx, S_LAP_POS, 16 + i) % n_pos)
            _try_place(stamps, acc, "lap", LAPIDA_NAMES[_pick(seed, sidx, S_LAP_VAR, i) % 4], x, y, rows)
        if _pick(seed, sidx, S_LAP_GRP) % 100 < 20:
            n = 4 + _pick(seed, sidx, S_LAP_GLEN) % 5
            y0 = top + (n - 1) + _pick(seed, sidx, S_LAP_GPOS) % (14 - n)
            x0b = _tomb_x0(y0)
            x_last_max = TOMB_X_MAX - 2 * (n - 1)
            if x0b <= x_last_max:
                n_pos = (x_last_max - x0b) // 4 + 1
                x0 = x0b + 4 * (_pick(seed, sidx, S_LAP_GPOS, 32) % n_pos)
                name = LAPIDA_NAMES[2 + _pick(seed, sidx, S_LAP_GVAR) % 2]
                for i in range(n):
                    _try_place(stamps, acc, "lap", name, x0 + 2 * i, y0 - i, rows)
    for s in (0, 1):
        sidx = 2 * block + s
        top = s * SCREEN_TILES
        rows = (top, top + SCREEN_TILES)
        for side, cx in enumerate(COLUMN_X):
            n = 1 + _pick(seed, sidx, S_VELA_N, side) % 2
            cands = _vela_cands(stamps, range(cx - VELA_REACH, cx + VELA_REACH + 1), top)
            _pick_velas(stamps, acc, seed, sidx, S_VELA_PICK, side * 16, cands, n, rows)
        if kinds[s]:
            n = 3 + _pick(seed, sidx, S_REL_VN) % 3
            cands = _vela_cands(stamps, range(RELIC_X - RELIC_VELA_REACH, RELIC_X + RELIC_VELA_REACH + 1), top)
            _pick_velas(stamps, acc, seed, sidx, S_REL_PICK, 0, cands, n, rows)
    return acc


def _emit_order(acc):
    return [r for cat in ("lap", "struct", "vel") for r in acc if r["cat"] == cat]


def catedral_block_plan(stamps, seed, block):
    """Pieces of one block as (piece_id, pc, pr, x_tile, y_block), in the order strip.c emits them."""
    recs = _emit_order(_block_records(stamps, seed, block))
    if len(recs) > BLOCK_MAX_PIECES:
        raise ValueError(f"block {block} has {len(recs)} pieces; cap is {BLOCK_MAX_PIECES}")
    out = []
    for r in recs:
        s = stamps[r["idx"]]
        out.append((s["piece_id"], s["phase_col"], s["phase_row"], r["x"], r["y"]))
    return out


def catedral_blocks_for_bands(n_bands):
    """Blocks that bands 0..n_bands-1 use, leaving out the cleared initial blocks 4 and 5."""
    blocks = {band_block(b)[0] for b in range(n_bands) if b not in CATEDRAL_CLEAR_BANDS}
    return sorted(b for b in blocks if b not in (4, 5))


def catedral_plan(stamps, seed=0xC0DE1234, n_bands=64):
    """Entries of every block that bands 0..n_bands-1 use, in ascending block order. Each entry keeps
    the stamp index (metrics) and the fields the parity test compares."""
    entries = []
    for block in catedral_blocks_for_bands(n_bands):
        for r in _emit_order(_block_records(stamps, seed, block)):
            s = stamps[r["idx"]]
            entries.append({"block": block, "cat": r["cat"], "name": r["name"], "idx": r["idx"],
                            "piece_id": s["piece_id"], "phase_col": s["phase_col"],
                            "phase_row": s["phase_row"], "x": r["x"], "y": r["y"]})
    return entries


def _screen_central_min(entries, stamps, block, s):
    """Narrowest free run that contains the nave axis over the rows of one screen that carry bench
    footprint. Returns px, or None when the screen has no bench."""
    top = s * SCREEN_TILES
    occ = {}
    for e in entries:
        if e["block"] != block or e["name"] != "banco_grupo4" or not (top <= e["y"] < top + SCREEN_TILES):
            continue
        for fx, fy, n in stamps[e["idx"]]["foot_runs"]:
            row = e["y"] * 2 + fy
            for cx in range(e["x"] * 2 + fx, e["x"] * 2 + fx + n):
                occ.setdefault(row, set()).add(cx)
    axis = STRIP_AXIS_PX // 4
    best = None
    for cells in occ.values():
        left = [c for c in cells if c < axis]
        right = [c for c in cells if c >= axis]
        lo = (max(left) + 1) * 4 if left else FLOOR_LEFT_PX
        hi = min(right) * 4 if right else FLOOR_RIGHT_PX
        width = hi - lo
        best = width if best is None else min(best, width)
    return best


def catedral_metrics_v2(entries, stamps, window=4):
    """Per window of `window` blocks (8 screens = 1536 px): footprint share of the usable floor and the
    narrowest central corridor over its bancada screens."""
    if not entries:
        return []
    blocks = sorted({e["block"] for e in entries})
    rows = []
    for w0 in range(blocks[0], blocks[-1] + 1, window):
        in_w = [b for b in blocks if w0 <= b < w0 + window]
        if not in_w:
            continue
        area = sum(n * 16 for e in entries if w0 <= e["block"] < w0 + window
                   for _, _, n in stamps[e["idx"]]["foot_runs"])
        floor_px = (FLOOR_RIGHT_PX - FLOOR_LEFT_PX) * BLOCK_TILES * 8 * len(in_w)
        central = [c for b in in_w for s in (0, 1)
                   for c in [_screen_central_min(entries, stamps, b, s)] if c is not None]
        rows.append({"window": f"bloques {w0}..{w0 + window - 1}",
                     "footprint_pct": 100.0 * area / floor_px,
                     "central": min(central) if central else None, "bancadas": len(central)})
    return rows


CATEDRAL_BLOCK_MIN, CATEDRAL_BLOCK_MAX = -16, 5   # bloques que cubren las 64 bandas (4 y 5 vacios)


def _catedral_worst_occlusion(plan, stamps):
    """Worst 16-band window of occlusion runs, clipped to each band as strip.c does (a run belongs to
    the band that holds its row)."""
    per_band = [0] * 64
    for b in range(64):
        if b in CATEDRAL_CLEAR_BANDS:
            continue
        block, off = band_block(b)
        for e in plan:
            if e["block"] != block:
                continue
            for x, y, n, d in stamps[e["idx"]]["depth_runs"]:
                local = e["y"] * 8 + y - off * 8
                if 0 <= local < BAND_TILES * 8:
                    per_band[b] += 1
    return max(sum(per_band[start:start + 16]) for start in range(49))


def format_metrics_v2(plan, stamps, worst=0, worst_occlusion=0):
    rows = catedral_metrics_v2(plan, stamps, window=4)
    lines = ["| modo | bloques (4 = 8 pantallas) | huella % suelo util | pasillo central min | pantallas con bancos |",
             "| :--- | :--- | ---: | :---: | :---: |"]
    for r in rows:
        central = f"{r['central']} px" if r["central"] is not None else "-"
        lines.append(f"| catedral | {r['window']} | {r['footprint_pct']:.2f} | {central} | {r['bancadas']} |")
    names = Counter(e["name"] for e in plan)
    total_foot = sum(n * 16 for e in plan for _, _, n in stamps[e["idx"]]["foot_runs"])
    floor_blocks = len({e["block"] for e in plan})
    lines += ["",
              f"- Huella total ({floor_blocks} bloques con piezas): {100.0 * total_foot / (416 * 384 * floor_blocks):.2f} % del suelo util.",
              f"- Peor ventana de 33x25 tiles: **{worst}** (< 440).",
              f"- Peor oclusion de 16 bandas: **{worst_occlusion}** runs (< {OCCLUSION_CAPACITY}).",
              "- Piezas por tipo: " + ", ".join(f"{k}={v}" for k, v in sorted(names.items())) + "."]
    return "\n".join(lines)


def _band_corridors(entries, stamps, band):
    """`central`: widest free run inside the colonnade; `lateral`: widest free opening that is
    not the axis aisle (run containing px 256). Both at the worst cell row of the band."""
    width_cells = (FLOOR_RIGHT_PX - FLOOR_LEFT_PX) // 4
    mask = [[False] * width_cells for _ in range(128 // 4)]
    for e in entries:
        if e["band"] != band or e["idx"] is None:
            continue
        for fx, fy, n in stamps[e["idx"]]["foot_runs"]:
            x0 = (e["x"] * 8 + fx * 4 - FLOOR_LEFT_PX) // 4
            y0 = (e["y"] * 8 + fy * 4 - band * 128) // 4
            if 0 <= y0 < len(mask):
                for xx in range(max(0, x0), min(width_cells, x0 + n)):
                    mask[y0][xx] = True
    central_cols = range((CENTRAL_LEFT_PX - FLOOR_LEFT_PX) // 4,
                         (CENTRAL_RIGHT_PX - FLOOR_LEFT_PX) // 4)
    axis = (256 - FLOOR_LEFT_PX) // 4
    worst_central, worst_lateral = 10 ** 9, 10 ** 9
    for row in mask:
        best = run = 0
        for c in central_cols:
            if row[c]:
                best, run = max(best, run), 0
            else:
                run += 1
        worst_central = min(worst_central, max(best, run) * 4)
        runs, start = [], None
        for c in range(width_cells):
            if not row[c]:
                if start is None:
                    start = c
            elif start is not None:
                runs.append((start, c)); start = None
        if start is not None:
            runs.append((start, width_cells))
        axis_run = next(((a, b) for a, b in runs if a <= axis < b), None)
        if axis_run and (axis_run[1] - axis_run[0]) * 4 >= 96:
            # Wide open hall: the axis run itself is a valid passage.
            lateral = max(((b - a) * 4 for a, b in runs), default=0)
        else:
            lateral = max(((b - a) * 4 for a, b in runs if (a, b) != axis_run), default=0)
        worst_lateral = min(worst_lateral, lateral)
    return {"central": worst_central, "lateral": worst_lateral}


def catedral_metrics(entries, stamps, bands=64, window=12):
    """Footprint share and corridor minimums per 12-band (1536 px = 8 screens of 192 px) window."""
    rows = []
    for b0 in range(0, bands, window):
        b1 = min(bands, b0 + window)
        area = sum(n * 16 for e in entries if b0 <= e["band"] < b1 and e["idx"] is not None
                   for _, _, n in stamps[e["idx"]]["foot_runs"])
        pct = 100.0 * area / (416 * (b1 - b0) * 128) if b1 > b0 else 0.0
        worst_central, worst_lateral = (10 ** 9, None), (10 ** 9, None)
        for b in range(b0, b1):
            cor = _band_corridors(entries, stamps, b)
            if cor["central"] < worst_central[0]:
                worst_central = (cor["central"], b)
            lateral = cor["lateral"]
            if lateral < worst_lateral[0]:
                worst_lateral = (lateral, b)
        rows.append({"window": f"bandas {b0}-{b1 - 1} ({b1 - b0})", "footprint_pct": pct,
                     "central": worst_central[0], "central_band": worst_central[1],
                     "lateral": worst_lateral[0], "lateral_band": worst_lateral[1]})
    return rows


def preview_and_budget(floor_map, stamps, tiles, seed=0xC0DE1234, mode="actual"):
    tile_pixels = [np.frombuffer(t, np.uint8).reshape(8, 8) for t in tiles.data]
    tilemap = np.tile(np.asarray(floor_map, dtype=np.uint16), (max(1, 1024 // len(floor_map)), 1))
    chosen, plan = [], None
    if mode == "catedral":
        # Mundo de bloques: el bloque b ocupa las filas (b - CATEDRAL_BLOCK_MIN) * 48 .. +47.
        n_blocks = CATEDRAL_BLOCK_MAX - CATEDRAL_BLOCK_MIN + 1
        tilemap = np.tile(np.asarray(floor_map, dtype=np.uint16), (n_blocks * BLOCK_TILES // 16, 1))
        plan = catedral_plan(stamps, seed, 64)
        chosen = [(e["block"], e["idx"], e["x"], e["y"]) for e in plan]
        for block, idx, x, y in chosen:
            s = stamps[idx]
            base = (block - CATEDRAL_BLOCK_MIN) * BLOCK_TILES + y
            for sy in range(min(s["h"], BLOCK_TILES - y)):
                for sx in range(s["w"]):
                    e = int(s["tiles"][sy, sx])
                    if e:
                        tilemap[base + sy, x + sx] = e
    else:
        for band in range(64):
            occupied = []
            if band in CATEDRAL_CLEAR_BANDS:
                continue
            for idx, x, y in placements(stamps, seed, band, occupied):
                s = stamps[idx]; chosen.append((band, idx, x, y))
                for sy in range(s["h"]):
                    for sx in range(s["w"]):
                        e = int(s["tiles"][sy, sx])
                        if not e: continue
                        tilemap[band*16+y+sy, x+sx] = e
    worst = 0
    for y in range(tilemap.shape[0] - 24):
        for x in range(64 - 32):
            count = np.unique(tilemap[y:y+25, x:x+33] & 0x3ff).size
            worst = max(worst, int(count))
    if mode == "catedral":
        worst_occlusion = _catedral_worst_occlusion(plan, stamps)
    else:
        worst_occlusion = max(
            sum(len(stamps[i]["depth_runs"]) for band, i, _x, _y in chosen if start <= band < start + 16)
            for start in range(49)
        )
    world = np.zeros((tilemap.shape[0] * 8, 512), dtype=np.uint8)
    for y in range(tilemap.shape[0]):
        for x in range(64):
            e = int(tilemap[y, x]); t = tile_pixels[e & 0x3ff]
            if e & 0x400: t = t[:, ::-1]
            if e & 0x800: t = t[::-1, :]
            world[y*8:y*8+8, x*8:x*8+8] = t
    return worst, worst_occlusion, world, chosen, plan


def make_wall_map(floor_map, tiles, palette, props, prop_lab):
    """Left wall (muro_izq_128.png over the #1c1920 backdrop) in tile columns 0..5, its mirror with
    the H flip in 58..63, and the floor in the centre. The wall repeats every 128 px = 16 tile rows,
    so the map has 16 rows. Wall colours are quantised to the prop palette, like the pieces."""
    src = _tint_rgba(np.asarray(Image.open(WALL_PNG).convert("RGBA")))
    if src.shape != (128, WALL_TILE_COLS * 8, 4):
        raise ValueError(f"muro_izq_128.png must be 48x128, got {src.shape[1]}x{src.shape[0]}")
    if len(floor_map) != 16:
        raise ValueError("the map period must be 16 tile rows")
    opaque = src[:, :, 3] >= 128
    rgb = np.where(opaque[:, :, None], src[:, :, :3], np.array(WALL_BACKDROP_RGB, np.uint8))
    comp = np.dstack([rgb, np.full(opaque.shape, 255, np.uint8)])
    q = quantize_props(Image.fromarray(comp), prop_lab)
    before = len(palette)
    table = np.zeros(256, np.uint8)
    for i in np.unique(q):
        c = props[int(i)]
        if c not in palette:
            palette.append(c)
        table[int(i)] = palette.index(c)
    new_colors = len(palette) - before
    if new_colors > WALL_MAX_NEW_COLORS:
        raise ValueError(f"wall adds {new_colors} palette colors; limit is {WALL_MAX_NEW_COLORS}")
    if len(palette) > 256:
        raise ValueError(f"shared palette requires {len(palette)} entries including transparent")
    pal_idx = table[q]
    out = []
    for ty in range(16):
        row = [int(v) for v in floor_map[ty]]
        for tx in range(WALL_TILE_COLS):
            entry = tiles.add(np.ascontiguousarray(pal_idx[ty*8:ty*8+8, tx*8:tx*8+8]).tobytes())
            row[tx] = entry
            row[63 - tx] = entry ^ 0x4000
        out.append(row)
    return out, new_colors


def make_end_maps(tiles, palette, props, prop_lab, floor_map):
    """Muro del fondo de cada sala (cerrado y con arco central pasante) y hueco lateral, en el orden de END_PNGS + HOLE_PNG. Los
    pixeles transparentes son el indice 0 (negro puro, como el vacio de los bordes de la sala): nada se mezcla con el color del
    muro lateral. Un tile entero transparente es el tile 0.

    El hueco lateral (HOLE_PNG) sale con 6 columnas por fila: las 3 del lado izquierdo (tiles 16..18 de la tira) y las 3 del
    derecho (45..47), cada una ya en su orientacion final. Su vacio no es negro: el suelo de la catedral sigue por dentro de la
    franja de un muro de ancho, asi que cada tile del arte se compone sobre el tile de suelo de esa celda (el suelo se repite cada
    16 filas de tiles y la ventana empieza HOLE_TOP_PX sobre el borde del bloque, que cae en multiplo de 16 filas); un tile sin
    arte es directamente el tile de suelo."""
    out, new_total = [], 0
    for path in END_PNGS + (HOLE_PNG,):
        src = _tint_rgba(np.asarray(Image.open(path).convert("RGBA")))
        want = (HOLE_H_TILES * 8, 24, 4) if path == HOLE_PNG else (END_H_TILES * 8, END_W_TILES * 8, 4)
        if src.shape != want:
            raise ValueError(f"{path.name} must be {want[1]}x{want[0]}, got {src.shape[1]}x{src.shape[0]}")
        opaque = src[:, :, 3] >= 128
        q = quantize_props(Image.fromarray(np.dstack([src[:, :, :3], np.full(opaque.shape, 255, np.uint8)])), prop_lab)
        before = len(palette)
        table = np.zeros(256, np.uint8)
        for i in np.unique(q[opaque]):
            c = props[int(i)]
            if c not in palette: palette.append(c)
            table[int(i)] = palette.index(c)
        new_total += len(palette) - before
        pal_idx = np.where(opaque, table[q], 0).astype(np.uint8)
        if path == HOLE_PNG:
            def floor_px(e):
                return np.frombuffer(flip_bytes(tiles.data[e & 0x3fff], bool(e & 0x4000), bool(e & 0x8000)), np.uint8).reshape(8, 8)
            rows = []
            for ty in range(want[0] // 8):
                fr = (ty - HOLE_TOP_PX // 8) % 16
                row = []
                for side_art, side_op, col0 in ((pal_idx, opaque, 16), (pal_idx[:, ::-1], opaque[:, ::-1], 45)):
                    for tx in range(3):
                        e = int(floor_map[fr][col0 + tx])
                        blk = (slice(ty*8, ty*8+8), slice(tx*8, tx*8+8))
                        if not side_op[blk].any():
                            row.append(e)
                        else:
                            comp = np.where(side_op[blk], side_art[blk], floor_px(e))
                            row.append(tiles.add(np.ascontiguousarray(comp, dtype=np.uint8).tobytes()))
                rows.append(row)
            out.append(rows)
            continue
        rows = []
        for ty in range(want[0] // 8):
            row = []
            for tx in range(want[1] // 8):
                blk = (slice(ty*8, ty*8+8), slice(tx*8, tx*8+8))
                row.append(0 if not opaque[blk].any() else tiles.add(np.ascontiguousarray(pal_idx[blk]).tobytes()))
            rows.append(row)
        out.append(rows)
    return out, new_total


def hole_occluder_c():
    """Estampas de oclusion del modulo sur de un hueco lateral (izquierda y derecha): sin tiles (el arte es el del muro), solo
    las pasadas de profundidad de las filas de arte desde HOLE_OCC_FROM, tomadas del alfa de muro_izq_128.png: el actor cuyos
    pies estan por encima de la fila R + HOLE_FACE_PX queda oculto."""
    png = np.asarray(Image.open(WALL_PNG).convert("RGBA"))
    inner = png[:, 24:48, 3] >= 128
    out = [f"static const uint16_t s_hole_occ_tiles[{3 * HOLE_OCC_TILES}] = {{ 0 }};\n"]
    for side in (0, 1):
        runs = []
        for y in range(HOLE_OCC_TILES * 8):
            row = inner[(HOLE_OCC_FROM + y) % 128]
            if side: row = row[::-1]
            x = 0
            while x < 24:
                if row[x]:
                    x1 = x
                    while x1 < 24 and row[x1]: x1 += 1
                    runs.append((x, y, x1 - x, y + HOLE_FACE_PX))
                    x = x1
                else:
                    x += 1
        out.append(f"static const StripDepthRun s_hole_occ_{side}_runs[{len(runs)}] = {{\n")
        for r in runs: out.append(f"    {{ {r[0]}, {r[1]}, {r[2]}, {r[3]} }},\n")
        out.append("};\n")
    out.append("static const StripStamp s_hole_occ[2] = {\n")
    for side in (0, 1):
        out.append(f"    {{ 3, {HOLE_OCC_TILES}, 0, 0, 0, 0, 0, s_hole_occ_tiles, 0, 0, (uint16_t)(sizeof(s_hole_occ_{side}_runs) / sizeof(s_hole_occ_{side}_runs[0])), s_hole_occ_{side}_runs }},\n")
    out.append("};\n\n")
    return out


# ---------------------------------------------------------------------------------------------------------------------------
# Archivos de sala (RMK1). Las piezas que solo usa una sala no caben en el kit unico de 1024 tiles: cada sala lleva las suyas en
# nitrofiles/rooms/sala_NN.rmk, que la pantalla de carga copia a los huecos libres [base, base + n) de la VRAM / RAM.
#
# Formato (little endian; cada bloque alineado a 4 bytes; lo lee source/room_kit.c):
#   cabecera 24 B : "RMK1", u16 version (1), u16 flags, u16 base_tiles, u16 n_tiles, u16 n_stamps, u16 n_map, u16 n_foot,
#                   u16 n_depth, u16 n_pal, u16 reservado
#                   flags bit0: hay bloque de paleta propia de la sala (n_pal x u16 BGR555 tras la cabecera). El juego la
#                   aplicara a la sala entera (luz por sala); el baker aun no la emite.
#   [paleta]      : n_pal x u16
#   tiles         : n_tiles x 64 B (8 bpp, indices de la paleta compartida); ids globales base_tiles .. base_tiles + n_tiles - 1
#   estampas      : n_stamps x 20 B = w, h, phase_col, phase_row, foot_anchor_y, foot_value, piece_id, 0 (u8 cada uno),
#                   u16 map_off (entradas), foot_off, num_foot, depth_off, num_depth, 0
#   tilemap       : n_map x u16 (ids globales con bits de volteo DS 10 / 11)
#   huella        : n_foot x 3 B (x_cell, y_cell, length_cells)
#   profundidad   : n_depth x 6 B (x, y, length, 0, i16 depth_delta)
# ---------------------------------------------------------------------------------------------------------------------------
RMK_HEADER_BYTES = 24


class RoomTiles(Tiles):
    """Tiles del kit base (ids fijos) mas los propios de la sala, con el mismo dedupe bajo volteo que Tiles."""
    def __init__(self, base):
        self.data = list(base)
        self.index = {}
        self.base_flip = {}
        for i, b in enumerate(base):
            canonical = min(flip_bytes(b, h, v) for v in (0, 1) for h in (0, 1))
            self.base_flip.setdefault(canonical, (i, b == canonical))
        self.base_n = len(base)

    def add(self, data):
        options = [(flip_bytes(data, h, v), h, v) for v in (0, 1) for h in (0, 1)]
        canonical, h, v = min(options, key=lambda x: x[0])
        hit = self.base_flip.get(canonical)
        if hit is not None:
            # el tile base i es `canonical` volteado como lo indique su propia entrada: lo recuperamos probando los 4 volteos
            i = hit[0]
            base = self.data[i]
            for bv in (0, 1):
                for bh in (0, 1):
                    if flip_bytes(base, bh, bv) == canonical:
                        return i | (0x4000 if h ^ bh else 0) | (0x8000 if v ^ bv else 0)
        idx = self.index.get(canonical)
        if idx is None:
            idx = len(self.data)
            self.index[canonical] = idx
            self.data.append(canonical)
        return idx | (0x4000 if h else 0) | (0x8000 if v else 0)


def mirror_shadow(shadow, foot_runs, w):
    """La luz de la sala no se espeja con la pieza: la sombra conserva su direccion y solo acompana a la huella, que cambia de sitio
    (centro de la huella x -> w - x). Sin huella se deja sin mover."""
    n = sum(r[2] for r in foot_runs)
    if n == 0: return shadow.copy()
    cx4 = sum((x * 2 + m) * m for x, _, m in foot_runs)      # sum((2x + n) * n): centro de cada tramo ponderado
    shift = w - (cx4 * 4) // n                               # w - 2 * centro (px): desplazamiento de la huella al espejar
    out = np.zeros_like(shadow)
    if shift >= 0: out[:, shift:] = shadow[:, :shadow.shape[1] - shift]
    else: out[:, :shift] = shadow[:, -shift:]
    return out


def mirror_layout(lay):
    """La misma pieza en espejo (lienzo entero, como `pieza~` del poster): pixeles, sombra, huella y profundidad."""
    w = lay["w"]
    out = dict(lay)
    out["rgba"] = lay["rgba"][:, ::-1].copy()
    out["shadow"] = None if lay["shadow"] is None else mirror_shadow(lay["shadow"], lay["foot_runs"], w)
    out["foot_runs"] = [(w // 4 - (x + n), y, n) for x, y, n in lay["foot_runs"]]
    out["depth_runs"] = [(w - (x + n), y, n, d) for x, y, n, d in lay["depth_runs"]]
    return out


def trim_layout(lay):
    """Recorta el lienzo a los tiles con pixeles de pieza, sombra, huella o profundidad: una estampa de sala no ocupa (ni exige
    suelo para) los margenes vacios del lienzo. Devuelve la pieza recortada con `tx0`, `ty0` (tiles quitados por la izquierda / arriba)."""
    W, H = lay["w"], lay["h"]
    occ = lay["rgba"][:, :, 3] >= 128
    if lay["shadow"] is not None: occ = occ | lay["shadow"]
    occ = occ.reshape(H // 8, 8, W // 8, 8).any(axis=(1, 3))
    for x, y, n in lay["foot_runs"]:
        occ[y // 2, x // 2:(x + n - 1) // 2 + 1] = True
    for x, y, n, _ in lay["depth_runs"]:
        occ[y // 8, x // 8:(x + n - 1) // 8 + 1] = True
    ys, xs = np.nonzero(occ)
    ty0, ty1, tx0, tx1 = int(ys.min()), int(ys.max()) + 1, int(xs.min()), int(xs.max()) + 1
    out = dict(lay)
    out["rgba"] = lay["rgba"][ty0 * 8:ty1 * 8, tx0 * 8:tx1 * 8].copy()
    out["shadow"] = None if lay["shadow"] is None else lay["shadow"][ty0 * 8:ty1 * 8, tx0 * 8:tx1 * 8].copy()
    out["w"], out["h"] = (tx1 - tx0) * 8, (ty1 - ty0) * 8
    out["foot_runs"] = [(x - tx0 * 2, y - ty0 * 2, n) for x, y, n in lay["foot_runs"]]
    out["foot_anchor_y_px"] = lay["foot_anchor_y_px"] - ty0 * 8
    out["depth_runs"] = [(x - tx0 * 8, y - ty0 * 8, n, d) for x, y, n, d in lay["depth_runs"]]
    out["ox"], out["oy"] = lay["ox"] - tx0 * 8, lay["oy"] - ty0 * 8
    out["tx0"], out["ty0"] = tx0, ty0
    return out


def room_layout(name, mirror=0, shadow=True):
    """La pieza tal como la hornea una sala: lienzo del baker, en espejo si hace falta, recortado a sus tiles ocupados.
    Con shadow=False la pieza va sin su sombra proyectada (presupuesto de tiles de la sala, ver bake_room_packs)."""
    lay = source_layout(name)
    if not shadow and lay["shadow"] is not None: lay = dict(lay, shadow=None)
    if mirror: lay = mirror_layout(lay)
    return trim_layout(lay)


def room_stamp_key(item):
    """(pieza, espejo, fase de suelo) de una pieza colocada: la fase sale de su esquina en tiles, como enc_place_piece()."""
    tx = (ENC_FLOOR_X + item["lx"] + 4) // 8
    ty = (item["ly"] + 4) // 8
    return (item["piece"], int(item.get("mirror", 0)), tx & 15, ty & 15)


def bake_room_pack(items, base_tiles, palette, floor_pixels, grid, props, prop_lab, cache, no_shadow=frozenset()):
    """Estampas y tiles propios de una sala. `palette` ya es la final del kit (suelo + sombras + props).
    `no_shadow`: piezas que esta sala hornea sin sombra proyectada."""
    final_idx = [palette.index(c) for c in props]
    rt = RoomTiles(base_tiles)
    keys = sorted({room_stamp_key(it) for it in items})
    stamps = []
    for name, mirror, pc, pr in keys:
        ck = (name, mirror, name in no_shadow)
        if ck not in cache:
            lay = room_layout(name, mirror, name not in no_shadow)
            cache[ck] = (lay, quantize_props(Image.fromarray(lay["rgba"]), prop_lab))
        lay, q = cache[ck]
        tl = bake_stamp_tiles(lay, q, pc, pr, floor_pixels, palette, grid, len(palette) - 1, final_idx, rt)
        stamps.append({"name": name, "piece_id": PIECE_IDS[name] | (PIECE_MIRROR if mirror else 0),
                       "w": lay["w"] // 8, "h": lay["h"] // 8, "phase_col": pc, "phase_row": pr,
                       "foot_runs": lay["foot_runs"], "foot_anchor_y_px": lay["foot_anchor_y_px"],
                       "foot_value": lay["value"], "tiles": tl, "depth_runs": lay["depth_runs"]})
    new_tiles = rt.data[len(base_tiles):]
    conv = lambda v: 0 if not int(v) else (int(v) & 0x3fff) | ((int(v) & 0xc000) >> 4)
    for st in stamps:
        st["tiles"] = np.vectorize(conv, otypes=[np.uint16])(st["tiles"])
    return stamps, new_tiles


def rmk_bytes(stamps, new_tiles, base_n, palette=None):
    def pad4(b): return bytes(b) + bytes((-len(b)) % 4)
    tmap, foot, depth, recs = bytearray(), bytearray(), bytearray(), bytearray()
    for st in stamps:
        m_off, f_off, d_off = len(tmap) // 2, len(foot) // 3, len(depth) // 6
        for v in st["tiles"].reshape(-1): tmap += struct.pack("<H", int(v))
        for x, y, n in st["foot_runs"]: foot += struct.pack("<BBB", x, y, n)
        for x, y, n, d in st["depth_runs"]: depth += struct.pack("<BBBBh", x, y, n, 0, d)
        recs += struct.pack("<8B6H", st["w"], st["h"], st["phase_col"], st["phase_row"], st["foot_anchor_y_px"],
                            st["foot_value"], st["piece_id"], 0, m_off, f_off, len(st["foot_runs"]), d_off,
                            len(st["depth_runs"]), 0)
    n_pal = len(palette) if palette else 0
    head = struct.pack("<4s10H", b"RMK1", 1, 1 if n_pal else 0, base_n, len(new_tiles), len(stamps),
                       len(tmap) // 2, len(foot) // 3, len(depth) // 6, n_pal, 0)
    assert len(head) == RMK_HEADER_BYTES, len(head)
    out = head
    if n_pal: out += pad4(b"".join(struct.pack("<H", c) for c in palette))
    out += pad4(b"".join(new_tiles)) + pad4(recs) + pad4(tmap) + pad4(foot) + pad4(depth)
    return out


def load_salas_rom():
    """[[{piece, k, lx, ly, mirror}] por sala] de tools/encuentros/salas_rom_piezas.json, o None."""
    if not SALAS_ROM.is_file(): return None
    d = json.loads(SALAS_ROM.read_text(encoding="utf-8"))
    return [d["salas"].get(str(n), []) for n in range(16)]


def bake_room_packs(salas, base_tiles, palette, floor_pixels, grid, props, prop_lab, only=None, out_dir=None):
    """Hornea los archivos de sala (todas, o las de `only`); devuelve (max de tiles propios de una sala, informe por sala)."""
    out_dir = out_dir or ROOMS_DIR
    out_dir.mkdir(parents=True, exist_ok=True)
    cache, report, worst = {}, [], 0
    for n, items in enumerate(salas):
        if only is not None and n not in only: continue
        # Piezas sin sombra proyectada: las que declara la colocacion (`sin_sombra` en salas_rom_piezas.json, SIN_SOMBRA de
        # tools/encuentros/gen_salas_rom.py). Con luz de sala las sombras son mas anchas que las del dia y una sala puede no caber en
        # los tiles que deja el kit; quitar la sombra cambia el lienzo de la estampa, asi que lo decide la colocacion, no el baker.
        dropped = frozenset(it["piece"] for it in items if it.get("sin_sombra"))
        stamps, new_tiles = bake_room_pack(items, base_tiles, palette, floor_pixels, grid, props, prop_lab, cache, dropped)
        room_cap = TILE_SLOTS - len(base_tiles)
        if len(new_tiles) > room_cap:
            cands = sorted({it["piece"] for it in items} - dropped)
            tries = sorted((len(bake_room_pack(items, base_tiles, palette, floor_pixels, grid, props, prop_lab, cache,
                                               dropped | {c})[1]), c) for c in cands)
            raise ValueError(f"sala {n}: {len(new_tiles)} tiles propios > {room_cap} libres tras el kit base ({len(base_tiles)}). "
                             f"Anade una pieza a SIN_SOMBRA[{n}] en tools/encuentros/gen_salas_rom.py y regenera "
                             f"(tiles que quedarian sin la sombra de cada una: {tries[:4]})")
        if dropped: print(f"sala {n:02d}: sin sombra proyectada en {', '.join(sorted(dropped))} ({len(new_tiles)} tiles propios, libres {room_cap})")
        data = rmk_bytes(stamps, new_tiles, len(base_tiles))
        (out_dir / f"sala_{n:02d}.rmk").write_bytes(data)
        report.append((n, len(items), len(stamps), len(new_tiles), len(data), room_prop_window(items, stamps)))
        worst = max(worst, len(new_tiles))
    return worst, report


def room_prop_window(items, stamps):
    """Peor ventana de 33x25 tiles de una sala por tiles DISTINTOS de las estampas colocadas (sin el suelo: se suma aparte)."""
    by_key = dict(zip(sorted({room_stamp_key(it) for it in items}), stamps))
    worst = 0
    for k in sorted({it["k"] for it in items}):
        grid = {}
        for it in items:
            if it["k"] != k: continue
            st = by_key[room_stamp_key(it)]
            tx, ty = (ENC_FLOOR_X + it["lx"] + 4) // 8, (it["ly"] + 4) // 8
            for (y, x), v in np.ndenumerate(st["tiles"]):
                if v: grid[(tx + x, ty + y)] = int(v) & 0x3ff
        if not grid: continue
        xs, ys = [c[0] for c in grid], [c[1] for c in grid]
        for wy in range(min(ys) - 24, max(ys) + 1):
            for wx in range(min(xs) - 32, max(xs) + 1):
                n = len({v for (x, y), v in grid.items() if wx <= x < wx + 33 and wy <= y < wy + 25})
                worst = max(worst, n)
    return worst


def emit(output, palette, tiles, floor_map, end_maps, stamps, packed, floor_source, worst,
         worst_occlusion, floor_n, props_n, mode="actual", room_slots=0):
    floor_path = str(floor_source).replace("\\", "/")
    out = [f"// Generated by tools/bake_cathedral_kit.py from floor {floor_path}, assets/environment/cathedral/props/render and assets/environment/cathedral/lapidas; floor={floor_n}, props={props_n}, shared={len(palette)}, tiles={len(tiles.data)}, worst_window={worst}, worst_occlusion_window={worst_occlusion}. Do not edit.\n",
           '#include "strip_kit.h"\n\n', '// cathedral wall (muro_izq_128) on the floor, lapidas v5 and composed props\n',
           f"static const uint16_t s_palette[256] __attribute__((aligned(4))) = {{\n"]
    palette = palette + [0] * (256-len(palette))
    for i in range(0, 256, 16): out.append("    " + ", ".join(f"0x{c:04X}" for c in palette[i:i+16]) + ",\n")
    # El kit de dia es de solo lectura y no deja huecos: las piezas de cada sala (.rmk) se hornean contra el kit de SU luz
    # (nitrofiles/arpg_luz/*.bin, tiles escribibles en source/room_light.c), no contra este. Un almacen escribible de dia
    # costaba ~27 KB del monton, que con la luz cargada queda en ~0 (fopen falla con ENOMEM).
    store = f"{len(tiles.data)}"
    out += ["};\n\n", f"static const uint8_t s_tiles[{store}][64] __attribute__((aligned(4))) = {{\n"]
    for t in tiles.data: out.append("    { " + ", ".join(map(str, t)) + " },\n")
    out += ["};\n\n", f"static const uint16_t s_floor_map[{len(floor_map)*64}] __attribute__((aligned(4))) = {{\n"]
    for r in floor_map: out.append("    " + ", ".join(map(str, r)) + ",\n")
    out.append("};\n\n")
    for k, rows in enumerate(end_maps):
        out.append(f"static const uint16_t s_end_map_{k}[{len(rows)*len(rows[0])}] = {{\n")
        for r in rows: out.append("    " + ", ".join(map(str, r)) + ",\n")
        out.append("};\n\n")
    out += [f"static const uint8_t s_floor_collision[{len(packed)}] = {{\n"]
    for i in range(0, len(packed), 32): out.append("    " + ", ".join(f"0x{c:02X}" for c in packed[i:i+32]) + ",\n")
    out.append("};\n\n")
    for i, s in enumerate(stamps):
        flat = s["tiles"].reshape(-1)
        out.append(f"static const uint16_t s_stamp_{i}_tiles[{len(flat)}] = {{\n")
        for j in range(0, len(flat), 16): out.append("    " + ", ".join(str(int(x)) for x in flat[j:j+16]) + ",\n")
        out.append("};\n")
        if s["foot_runs"]:
            out.append(f"static const StripFootprintRun s_stamp_{i}_foot[{len(s['foot_runs'])}] = {{\n")
            for x, y, n in s["foot_runs"]: out.append(f"    {{ {x}, {y}, {n} }},\n")
            out.append("};\n")
        if s["depth_runs"]:
            out.append(f"static const StripDepthRun s_stamp_{i}_depth[{len(s['depth_runs'])}] = {{\n")
            for x, y, n, d in s["depth_runs"]: out.append(f"    {{ {x}, {y}, {n}, {d} }},\n")
            out.append("};\n")
    out.append("\nstatic const StripStamp s_stamps[] = {\n")
    for i, s in enumerate(stamps):
        fr = f"{len(s['foot_runs'])}, s_stamp_{i}_foot" if s["foot_runs"] else "0, 0"
        dr = f"{len(s['depth_runs'])}, s_stamp_{i}_depth" if s["depth_runs"] else "0, 0"
        pid = s["piece_id"] if mode == "catedral" else 0
        out.append(f"    {{ {s['w']}, {s['h']}, {s['phase_col']}, {s['phase_row']}, {s['foot_anchor_y_px']}, {s['foot_value']}, {pid}, s_stamp_{i}_tiles, {fr}, {dr} }}, // {s['name']}\n")
    out += ["};\n\n"] + hole_occluder_c() + ["StripKit g_strip_kit = {\n", "    .palette = s_palette,\n", "    .tiles = s_tiles,\n",
            f"    .num_tiles = {len(tiles.data)},\n", f"    .max_tiles = {len(tiles.data)},\n", f"    .map_h_tiles = {len(floor_map)},\n",
            "    .floor_h_tiles = 16,\n", "    .floor_map = s_floor_map,\n",
            "    .floor_collision = s_floor_collision,\n",
            f"    .end_w_tiles = {END_W_TILES},\n", f"    .end_h_tiles = {END_H_TILES},\n",
            f"    .hole_h_tiles = {HOLE_H_TILES},\n", f"    .hole_top_px = {HOLE_TOP_PX},\n", "    .hole_map = s_end_map_2,\n", "    .hole_occ = s_hole_occ,\n", "    .end_map = { s_end_map_0, s_end_map_1 },\n", f"    .num_stamps = {len(stamps)},\n", "    .stamps = s_stamps,\n", "};\n"]
    with output.open("w", encoding="utf-8", newline="") as f: f.write("".join(out))


def format_metrics(entries, stamps, label="catedral", bands=64, worst=0, worst_occlusion=0):
    rows = catedral_metrics(entries, stamps, bands)
    lines = ["| modo | ventana (bandas) | huella % suelo util | pasillo central min | paso lateral min |",
             "| :--- | :--- | ---: | :---: | :---: |"]
    for r in rows:
        lines.append(f"| {label} | {r['window']} | {r['footprint_pct']:.2f} | "
                     f"{r['central']} px (banda {r['central_band']}) | "
                     f"{r['lateral']} px (banda {r['lateral_band']}) |")
    names = Counter(e["name"] for e in entries if e["idx"] is not None)
    total_foot = sum(n * 16 for e in entries if e["idx"] is not None
                     for _, _, n in stamps[e["idx"]]["foot_runs"])
    lines += ["",
              f"- Huella total ({bands} bandas): {100.0 * total_foot / (416 * bands * 128):.2f} % del suelo util.",
              f"- Peor ventana de 33x25 tiles: **{worst}** (< 440).",
              f"- Peor oclusion de 16 bandas: **{worst_occlusion}** runs (< {OCCLUSION_CAPACITY}).",
              "- Piezas por tipo: " + ", ".join(f"{k}={v}" for k, v in sorted(names.items())) + "."]
    return "\n".join(lines)


def build(floor_dir, phases=4, output=OUTPUT, preview=None, prop_names=None,
          mode="actual", metrics=None, dump_plan=None, out_kit_npz=None, rooms=None, rooms_dir=None):
    if phases != 4: raise ValueError("--phases supports the four specified offsets: 4")
    if prop_names is None:
        prop_names = DEFAULT_PROPS + ROOM_PROPS
    if isinstance(prop_names, str):
        prop_names = tuple(part.strip() for part in prop_names.split(",") if part.strip())
    else:
        prop_names = tuple(prop_names)
    if not prop_names or len(set(prop_names)) != len(prop_names):
        raise ValueError("--props must be a nonempty comma-separated list without duplicates")
    if any("_v2_" in name for name in prop_names):
        raise ValueError("_v2_ prop variants are not included in this kit")
    missing = [name for name in prop_names if not has_art(name)]
    for name in missing:
        print(f"warning: piece {name!r} has no source art; skipped")
    prop_names = tuple(name for name in prop_names if name not in missing)
    if not prop_names: raise ValueError("no piece has source art")
    all_phases = [(0, 0), (8, 0), (0, 8), (8, 8)]
    if mode == "catedral":
        # Bake only (piece, phase) pairs the deterministic composer can use, and only the
        # pieces it places. `actual` keeps the full 4-phase kit and its old behaviour.
        phase_map = catedral_phase_map()
        prop_names = tuple(name for name in prop_names if name in phase_map)
        print(f"catedral kit: {len(prop_names)} pieces, {sum(len(v) for v in phase_map.values())} (piece, phase) stamps")
    else:
        phase_map = None
    floor_colors, raw_floor, grid = read_floor(floor_dir)
    if mode == "catedral":
        grid = reduce_floor_variants(grid, FLOOR_VARIANTS_KEPT)
    tiles = Tiles()
    palette, floor_pixels, floor_map = make_floor_tiles(floor_colors, raw_floor, grid, tiles)
    props, prop_lab = read_prop_palette()
    stamps, shadow_colors = load_pieces(prop_names, all_phases, floor_pixels, grid, palette,
                                        prop_lab, tiles, phase_map=phase_map, props=props,
                                        shadows_for_all_floor=(mode == "catedral" and SALAS_ROM.is_file()))
    prop_remap = {}
    prop_temp_base = len(palette)
    for i, c in enumerate(props):
        if c not in palette:
            palette.append(c)
        prop_remap[prop_temp_base + i] = palette.index(c)
    remap_lut = np.arange(256, dtype=np.uint8)
    # (load_pieces ya escribio los indices finales: la LUT queda como identidad)
    # Remapear los bytes de paleta de TODOS los tiles una sola vez (los indices temporales
    # floor_count+1+q pasan a indices finales). Se hace por tile, sin depender del dedupe,
    # para que ningun tile referenciado quede con indices temporales.
    for tid in range(len(tiles.data)):
        tiles.data[tid] = remap_lut[np.frombuffer(tiles.data[tid], dtype=np.uint8)].tobytes()
    tiles.index = {t: i for i, t in enumerate(tiles.data)}
    # Fusionar los tiles que han quedado identicos (tambien bajo flip) y reescribir las
    # referencias; sin esto el remapeo en sitio deja duplicados y agota el tope de 1024.
    uniq = Tiles()
    merge = [0] * len(tiles.data)
    for tid in range(len(tiles.data)):
        merge[tid] = uniq.add(tiles.data[tid])
    tiles.data, tiles.index = uniq.data, uniq.index

    def remap_entry(e):
        e = int(e)
        if not e:
            return 0
        ne = merge[e & 0x3fff]
        return (ne & 0x3fff) | ((e ^ ne) & 0xc000)

    floor_map = [[remap_entry(v) for v in row] for row in floor_map]
    for st in stamps:
        st["tiles"] = np.vectorize(remap_entry, otypes=[np.uint16])(st["tiles"])
    map_map, wall_new = make_wall_map(floor_map, tiles, palette, props, prop_lab)
    end_maps, end_new = make_end_maps(tiles, palette, props, prop_lab, floor_map)
    wall_new += end_new
    if len(palette) > 256: raise ValueError(f"shared palette requires {len(palette)} entries including transparent")
    collision = np.zeros((32, 128), np.uint8)
    collision[:, :12] = 3; collision[:, 116:] = 3
    flat = collision.reshape(-1)
    packed = (flat[0::4] | (flat[1::4] << 2) | (flat[2::4] << 4) | (flat[3::4] << 6)).astype(np.uint8)
    # Compactar: tras el remapeo de colores los tiles previos de las piezas quedan sin referencia; no se emiten.
    used = {0}
    for row in map_map: used |= {int(v) & 0x3fff for v in row}
    for rows in end_maps:
        for row in rows: used |= {int(v) & 0x3fff for v in row}
    for st in stamps: used |= {int(v) & 0x3fff for v in st["tiles"].flat if int(v)}
    order = sorted(used); new_id = {o: n for n, o in enumerate(order)}
    if len(order) > 1024:
        raise ValueError(f"tile budget exceeded: {len(order)} referenced unique tiles > 1024 "
                         f"(mode={mode}); free tiles before baking")
    def renum(v):
        v = int(v); return v if not v else (new_id[v & 0x3fff] | ((v & 0xc000) >> 4))
    map_map = [[renum(v) if int(v) else 0 for v in row] for row in map_map]
    end_maps = [[[renum(v) if int(v) else 0 for v in row] for row in rows] for rows in end_maps]
    for st in stamps: st["tiles"] = np.vectorize(renum, otypes=[np.uint16])(st["tiles"])
    tiles.data = [tiles.data[o] for o in order]
    tiles.index = {t: i for i, t in enumerate(tiles.data)}
    if len(tiles.data) > 1024: raise ValueError(f"total tile count {len(tiles.data)} exceeds 1024")
    worst, worst_occlusion, sample, chosen, plan = preview_and_budget(
        map_map, stamps, tiles, mode=mode)
    if worst >= 440: raise ValueError(f"worst 33x25 window has {worst} tiles; must be < 440")
    if worst_occlusion >= OCCLUSION_CAPACITY:
        raise ValueError(f"worst 16-band occlusion window has {worst_occlusion} runs; capacity is {OCCLUSION_CAPACITY}")
    if preview:
        rgb_palette = [0] * 768
        for i, c in enumerate(palette): rgb_palette[i*3:i*3+3] = list(rgb555(c))
        im = Image.fromarray(sample, "P"); im.putpalette(rgb_palette)
        preview.parent.mkdir(parents=True, exist_ok=True); im.convert("RGB").save(preview)
    floor_n = len(set(floor_colors)); props_n = len(set(props))
    room_slots = 0
    if mode == "catedral" and SALAS_ROM.is_file():
        salas = load_salas_rom()
        light_mode = out_kit_npz is not None
        room_slots, room_report = bake_room_packs(salas, tiles.data, palette, floor_pixels, grid, props, prop_lab,
                                                  only=rooms if light_mode else None,
                                                  out_dir=(rooms_dir or ROOMS_DIR) if light_mode else (rooms_dir or ROOMS_DIR_DAY))
        if len(tiles.data) + room_slots > TILE_SLOTS:
            raise ValueError(f"base kit {len(tiles.data)} tiles + {room_slots} of the largest room > {TILE_SLOTS}")
        for n, n_items, n_stamps, n_tiles, n_bytes, n_win in room_report:
            print(f"sala {n:02d}: {n_items} piezas, {n_stamps} estampas, {n_tiles} tiles propios, {n_bytes} B, ventana de piezas {n_win} (+ suelo {worst})")
            if n_win + worst >= 440:       # cota superior: el suelo y las piezas no comparten tiles
                raise ValueError(f"sala {n}: ventana de 33x25 con hasta {n_win + worst} tiles distintos (limite 440)")
        print(f"tiles: base {len(tiles.data)} + sala mas grande {room_slots} = {len(tiles.data) + room_slots}/{TILE_SLOTS}")
    if out_kit_npz is not None:
        out_kit_npz.parent.mkdir(parents=True, exist_ok=True)
        np.savez_compressed(
            out_kit_npz,
            palette=np.array(palette + [0] * (256 - len(palette)), dtype=np.uint16),
            tiles=np.array([np.frombuffer(t, dtype=np.uint8) for t in tiles.data], dtype=np.uint8),
            floor_map=np.array(map_map, dtype=np.uint16),
            end_map_0=np.array(end_maps[0], dtype=np.uint16),
            end_map_1=np.array(end_maps[1], dtype=np.uint16),
            hole_map=np.array(end_maps[2], dtype=np.uint16),
            stamp_meta=np.array([[s["piece_id"], s["phase_col"], s["phase_row"], s["w"], s["h"], 0, s["foot_anchor_y_px"]] for s in stamps], dtype=np.int32),
            stamp_tiles=np.concatenate([s["tiles"].astype(np.uint16).reshape(-1) for s in stamps]),
        )
        print(f"wrote kit npz: {out_kit_npz} ({len(tiles.data)} tiles)")
    else:
        emit(output, palette, tiles, map_map, end_maps, stamps, packed, floor_dir, worst, worst_occlusion, floor_n, props_n, mode, room_slots)
    if dump_plan is not None and mode == "catedral":
        dumped = [{"block": e["block"], "piece_id": stamps[e["idx"]]["piece_id"],
                   "phase_col": stamps[e["idx"]]["phase_col"],
                   "phase_row": stamps[e["idx"]]["phase_row"],
                   "x": e["x"], "y": e["y"]} for e in plan]
        dump_plan.parent.mkdir(parents=True, exist_ok=True)
        dump_plan.write_text(json.dumps(dumped), encoding="utf-8")
        print(f"plan: {dump_plan} ({len(dumped)} stamps)")
    print(f"palette entries: floor={len(set(floor_colors))}, props={len(set(props))}, shadow={len(shadow_colors)} new, wall={wall_new} new, shared={len(palette)}/256")
    print(f"tiles: {len(tiles.data)}/1024; worst window: {worst}/<440; selected pieces in 64 bands: {len(chosen)}")
    print(f"worst 16-band occlusion runs: {worst_occlusion}/{OCCLUSION_CAPACITY}")
    if mode == "catedral" or metrics:
        if mode == "catedral":
            text = format_metrics_v2(plan, stamps, worst=worst, worst_occlusion=worst_occlusion)
        else:
            entries = [{"kind": "piece", "name": stamps[i]["name"], "idx": i, "x": x,
                        "y": band * 16 + y, "band": band} for band, i, x, y in chosen]
            text = format_metrics(entries, stamps, "actual", worst=worst,
                                  worst_occlusion=worst_occlusion)
        print(text)
        if metrics:
            metrics.parent.mkdir(parents=True, exist_ok=True)
            metrics.write_text("# Metricas de distribucion (vista previa Python)\n\n" + text + "\n",
                               encoding="utf-8")
            print(f"metrics: {metrics}")
    if preview: print(f"preview: {preview}")
    return len(tiles.data), worst


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--floor", required=True, type=Path)
    p.add_argument("--phases", type=int, default=4)
    p.add_argument("--props", default=None,
                   help="comma-separated pieces (default: " + ",".join(DEFAULT_PROPS + ROOM_PROPS) + ")")
    p.add_argument("--output", type=Path, default=OUTPUT)
    p.add_argument("--preview", type=Path, default=Path(os.environ.get("TEMP", "/tmp")) / "cathedral_strip_preview.png")
    p.add_argument("--mode", choices=("actual", "catedral"), default="actual",
                   help="actual: random 1-4 pieces per band (default); catedral: deterministic composer")
    p.add_argument("--metrics", type=Path, default=None,
                   help="write the catedral metrics Markdown table here")
    p.add_argument("--dump-plan", type=Path, default=None,
                   help="write the deterministic cathedral plan as JSON (parity test)")
    p.add_argument("--prop-dir", type=Path, default=None, help="render de props alternativo (luz de sala)")
    p.add_argument("--prop-palette", type=Path, default=None, help="palette.json alternativo (luz de sala)")
    p.add_argument("--tint", default=None, help="r,g,b: tinte de suelo, muros y lapidas (luz de sala)")
    p.add_argument("--out-kit-npz", type=Path, default=None, help="escribe el kit en un npz en vez de source/strip_kit.c")
    p.add_argument("--rooms", default=None, help="salas (0..15, separadas por comas) cuyo .rmk se hornea con este kit (luz de sala)")
    p.add_argument("--rooms-dir", type=Path, default=None, help="carpeta de salida de los .rmk (luz: nitrofiles/rooms; dia: scratch/rooms_dia)")
    a = p.parse_args()
    global PROP_DIR, PROP_PALETTE, _ACTIVE_LIGHT_TINT
    if a.prop_dir is not None: PROP_DIR = a.prop_dir
    if a.prop_palette is not None: PROP_PALETTE = a.prop_palette
    if a.tint is not None: _ACTIVE_LIGHT_TINT = [float(v) for v in a.tint.split(",")]
    rooms = None if a.rooms is None else {int(v) for v in a.rooms.split(",") if v.strip()}
    build(a.floor, a.phases, a.output, a.preview, a.props, a.mode, a.metrics, a.dump_plan, a.out_kit_npz, rooms, a.rooms_dir)


if __name__ == "__main__": main()
