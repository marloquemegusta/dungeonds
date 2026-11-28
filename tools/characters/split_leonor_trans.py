"""Parte el puente de Sor Leonor (16 fotogramas, salida de bake_leonor_trans.py) en dos clips de 8 (PLAYER_NUM_FRAMES es 8 para todos):
exvoto_super_monja_arana_trans (fotogramas 0-7) y exvoto_super_monja_arana_trans2 (8-15). enemy_ai.c encadena el uno con el otro.
Uso: python tools/characters/split_leonor_trans.py  (lee y reescribe assets/sprites/characters/exvoto_super_monja_arana_trans/)"""
import json, re, shutil
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "assets/sprites/characters/exvoto_super_monja_arana_trans"
D2 = ROOT / "assets/sprites/characters/exvoto_super_monja_arana_trans2"
NM = "exvoto_super_monja_t"
# Solo la direccion 0 (DIR_SOUTH, de frente a la camara) lleva pixeles: enemy_ai.c fuerza esa direccion durante el puente. Las otras 7 quedan vacias
# (bounds 0x0: el .bin no les reserva nada; la memoria de la sala 14 no da para 8 direcciones).
KEEP_DIRS = 1
ZERO_MASK = ", ".join(["0x00"] * 8192)

text = (SRC / "nds_shadow_anchor.h").read_text(encoding="utf-8")
settings = json.loads((SRC / "settings.json").read_text(encoding="utf-8"))
if settings["framesPerDirection"] != 16:
    raise SystemExit("la hoja ya esta partida (framesPerDirection != 16): vuelve a hornear con SM_AR_NT=16")
sheet = Image.open(SRC / "spritesheet.png").convert("RGBA")
head = text[:text.index("// Shadow bounding boxes")]
sb = re.search(r"shadow_bounds\[8\]\[16\]\[4\] = \{([\s\S]+?)\n\};", text).group(1)
rows = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", sb)
assert len(rows) == 128
masks = re.findall(r"// Frame (\d+)\s*\{([^}]*)\}", text)
assert len(masks) == 128


def write(dst, f0):
    dst.mkdir(parents=True, exist_ok=True)
    out = head.replace("NUM_FRAMES 16", "NUM_FRAMES 8")
    out += "// Shadow bounding boxes [sx0, sy0, w, h] per direction and frame in 128x128 shadow canvas\n"
    out += f"static const uint8_t g_{NM}_shadow_bounds[8][8][4] = {{\n"
    for d in range(8):
        out += "    {\n" + "".join("        { %s, %s, %s, %s },\n" % (rows[d * 16 + f0 + f] if d < KEEP_DIRS else ("0",) * 4) for f in range(8)) + "    },\n"
    out += "};\n\n// 4-bit packed shadow coverage masks (128x128 / 2 = 8192 bytes per frame)\n"
    out += f"static const uint8_t g_{NM}_shadow_masks[8][8][8192] __attribute__((aligned(4))) = {{\n"
    for d in range(8):
        out += f"    // Direction {d}\n    {{\n"
        for f in range(8):
            out += f"        // Frame {f}\n        {{{masks[d * 16 + f0 + f][1] if d < KEEP_DIRS else ZERO_MASK}}},\n"
        out += "    },\n"
    out += "};\n\n#endif /* EXVOTO_SUPER_MONJA_T_NDS_SHADOW_ANCHOR_H */\n"
    (dst / "nds_shadow_anchor.h").write_text(out, encoding="utf-8")
    s = dict(settings, framesPerDirection=8, spritesheet=dict(settings["spritesheet"], columns=8, width=512))
    (dst / "settings.json").write_text(json.dumps(s, indent=2), encoding="utf-8")
    im = Image.new("RGBA", (512, 512))
    for d in range(KEEP_DIRS):
        im.paste(sheet.crop((f0 * 64, d * 64, (f0 + 8) * 64, d * 64 + 64)), (0, d * 64))
    im.save(dst / "spritesheet.png")


write(D2, 8)
write(SRC, 0)
print("ok: trans (0-7) y trans2 (8-15)")
