"""Puente de Sor Leonor (la Super Monja del miniboss de la Galeria de la monjarana): de pie -> puente -> arana, 16 fotogramas (se parten en dos clips de 8 con split_leonor_trans.py), celda 64 como su andar.
Uso: python tools/characters/bake_leonor_trans.py        Salida: assets/sprites/characters/exvoto_super_monja_arana_trans/ (+ staging en assets/staging/super_monja_arana_trans/)

1. Blender + lab rapido con tools/characters/super_monja_arana.py en modo `trans` (misma escala que su andar araña: SM_FIXED_NORM = 1.8464e-4 * 1.5, celda 64,
   fitZoom 0.93). SM_AR_STAND_SCALE = 1/1.5: la pose de pie sale a la escala de su PRAY_STAND y crece hasta la de la araña sin salto de tamano.
2. El clip solo se usa en la sala 14 (Leonor), fuera de las ranuras de luz (tools/room_light_slots.py), asi que se hornea ya con la luz de esa sala: el mismo tinte
   que arpg_light_pack.py aplica a los clips de la Super Monja (cociente medio del heroe re-iluminado con `monjarana` / heroe de dia).
"""
import os, shutil, subprocess, sys
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
BLENDER = r"C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
PERS = "exvoto_super_monja"
CLIP = "exvoto_super_monja_arana_trans"
LIGHT = "monjarana"
STAGE = ROOT / "assets/staging/super_monja_arana_trans"
DEST = ROOT / "assets/sprites/characters" / CLIP
NT = os.environ.get("SM_AR_NT", "16")


def mean_rgb(png):
    a = np.asarray(Image.open(png).convert("RGBA")).reshape(-1, 4)
    return a[a[:, 3] > 200][:, :3].astype(np.float64).mean(axis=0)


env = dict(os.environ, SM_MODEL_ROOT=str(ROOT), SM_AR_MODE="trans", SM_AR_CLIP="trans", SM_AR_TV="A", SM_STRETCH="1", SM_AR_NT=NT, SM_AR_STAND_SCALE=str(1 / 1.5),
           SM_AR_STAND=str(ROOT / f"assets/models/characters/{PERS}/{PERS}_pray_stand.fbx"),
           SM_FBX_DIR=str(STAGE / "fbx"), SM_OUTBASE=str(STAGE / "trans"), SM_CHAR=PERS, SM_CLIP="trans", SM_RES="64",
           SM_FIXED_NORM=str(1.8464e-4 * 1.5), SM_FITZOOM="0.93", SM_FRAMES=NT, SM_ONLY_WALK="1",
           SM_TEMPLATE=str(ROOT / f"assets/sprites/characters/{PERS}/settings.json"))
subprocess.run([BLENDER, "-b", "-P", str(ROOT / "tools/characters/super_monja_arana.py"), "--", str(ROOT), PERS], env=env, check=True, capture_output=True)
subprocess.run([sys.executable, str(ROOT / "tools/characters/bake_exvoto_super_monja.py")], env=env, check=True, capture_output=True)

lit_hero = ROOT / "scratch/arpg_luz" / LIGHT / "chars/corazon/spritesheet.png"
if not lit_hero.exists():
    subprocess.run([sys.executable, str(ROOT / "tools/arpg_light_chars.py"), LIGHT, "--only", "corazon"], check=True)
ratio = mean_rgb(lit_hero) / mean_rgb(ROOT / "assets/sprites/characters/corazon/spritesheet.png")

DEST.mkdir(parents=True, exist_ok=True)
src = STAGE / "trans" / PERS
for f in ("settings.json", "nds_shadow_anchor.h"):
    shutil.copy2(src / f, DEST / f)
a = np.asarray(Image.open(src / "spritesheet.png").convert("RGBA")).astype(np.float32)
for k in range(3):
    a[..., k] = np.clip(a[..., k] * ratio[k], 0, 255)
Image.fromarray(a.astype(np.uint8)).save(DEST / "spritesheet.png")
print("ok", CLIP, "tinte", [round(float(v), 3) for v in ratio])
if NT == "16":
    subprocess.run([sys.executable, str(ROOT / "tools/characters/split_leonor_trans.py")], check=True)
