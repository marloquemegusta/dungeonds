#!/usr/bin/env python3
"""Sustituye en el paquete de luz de cada sala el andar del heroe (CHAR_HERO, ranuras g_player_*) por el re-iluminado actual de assets/sprites/characters/corazon,
sin rehacer el paquete entero (el resto de ranuras y el trailer LEXT quedan intactos).

Por cada luz: render de `corazon` con la luz (arpg_light_chars.py --only corazon) -> generate_player_sprites_c.py con un directorio de sprites en que solo
`corazon` es el re-iluminado (el resto, junction al dia) -> las 8 ranuras g_player_* nuevas -> se escriben en el paquete (el numero de ranuras no cambia).

uso: python tools/arpg_light_hero_walk.py <luz>|all --day-src <dir con TODOS los directorios de sprites del dia> [--jobs N]
     (--day-src: obligatorio si a assets/sprites/characters le faltan derivados no versionados, p. ej. exvoto_super_monja_arana_trans*)
Despues hay que regenerar source/player_sprite.c y source/room_light_slots.c (generate_player_sprites_c.py --src <dia>) con los paquetes ya parcheados:
los arrays del heroe se dimensionan al mayor de los 12 paquetes.
"""
import argparse, os, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import arpg_light_chars as alc          # noqa: E402
import arpg_light_pack as alp           # noqa: E402
import arpg_light_hero_clip as hc       # noqa: E402  (pack_layout)

DIR = "corazon"


WALK_SLOTS = {"g_player_" + s for s in ("frames", "frame_offsets", "frame_bounds", "runs", "run_offsets", "shadow_masks", "shadow_offsets", "shadow_bounds")}


def is_walk(name):
    return name in WALK_SLOTS      # no g_player_shot_*: el clip de disparo conserva su re-iluminado


def build_light(light_id, day_src, names_day):
    base = ROOT / "scratch/arpg_luz" / light_id
    r = subprocess.run([sys.executable, str(ROOT / "tools/arpg_light_chars.py"), light_id, "--only", DIR, "--jobs", "1"],
                       cwd=str(ROOT), capture_output=True, text=True)
    if r.returncode != 0 or "FAIL" in r.stdout:
        raise RuntimeError(f"[{light_id}] render: {r.stdout[-400:]} {r.stderr[-400:]}")
    full = base / "chars_hero_walk"
    if full.exists():
        for p in full.iterdir():
            if os.path.isjunction(str(p)):
                os.rmdir(p)
            elif p.is_dir():
                shutil.rmtree(p)
            else:
                p.unlink()
    full.mkdir(parents=True, exist_ok=True)
    for p in sorted(day_src.iterdir()):
        if p.is_dir() and p.name != DIR:
            alp.junction(full / p.name, p)
        elif p.is_file():
            shutil.copy2(p, full / p.name)
    alp.junction(full / DIR, base / "chars" / DIR)
    out_c = base / "player_sprite_hero_walk.c"
    bin_dir = base / "chr_bins_hero_walk"
    if bin_dir.exists():
        shutil.rmtree(bin_dir)
    alp.run([sys.executable, ROOT / "tools/generate_player_sprites_c.py", "--src", full, "--out-c", out_c, "--out-bin-dir", bin_dir])
    arrays = dict(alp.parse_c_arrays(out_c))
    assert list(arrays) == names_day, f"[{light_id}] las ranuras del C no coinciden con las del programa"
    return {n: arrays[n] for n in arrays if is_walk(n)}


def patch_pack(light_id, new_slots, names_day):
    path = ROOT / "nitrofiles/arpg_luz" / f"{light_id}.bin"
    d = path.read_bytes()
    slots_at, slots, trailer_at = hc.pack_layout(d)
    assert len(slots) == len(names_day), (light_id, len(slots), len(names_day))
    out = bytearray(d[:slots_at])
    for n, s in zip(names_day, slots):
        s = new_slots.get(n, s)
        out += struct.pack("<I", len(s)) + s
    out += d[trailer_at:]
    path.write_bytes(bytes(out))
    return len(d), len(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("light")
    ap.add_argument("--day-src", default=str(ROOT / "assets/sprites/characters"))
    ap.add_argument("--jobs", type=int, default=3)
    a = ap.parse_args()
    day_src = Path(a.day_src)
    names_day = [n for n, _ in alp.parse_c_arrays(ROOT / "source/player_sprite.c")]
    lights = [l["id"] for l in alc.load_lights()["luces"]] if a.light == "all" else [a.light]

    def work(lid):
        return lid, patch_pack(lid, build_light(lid, day_src, names_day), names_day)
    with ThreadPoolExecutor(a.jobs) as ex:
        for lid, (before, after) in ex.map(work, lights):
            print(f"{lid}: paquete {before} -> {after} B", flush=True)


if __name__ == "__main__":
    main()
