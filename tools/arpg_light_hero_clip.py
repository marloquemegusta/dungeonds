#!/usr/bin/env python3
"""Anade al paquete de luz de cada sala el clip del heroe «andar cargando» (hero_cargado_andar) sin rehacer el paquete entero.

El clip no es residente (grupo CG_HERO_CARGADO, source/chars_pool.c): su CHR1 va en el trailer LEXT del paquete (tipo 2) y sus cinco tablas
pequenas (frame_offsets, frame_bounds, run_offsets, shadow_offsets, shadow_bounds) son ranuras nuevas, asi que el paquete pasa de 165 a 170
ranuras. Por cada luz: render del clip con la luz (arpg_light_chars.py --only corazon_cargado_andar) -> generate_player_sprites_c.py con ese
directorio re-iluminado (el resto, junction al dia) -> ranuras y CHR1 nuevos -> se insertan en el paquete (cabecera, ranuras en el orden de
source/player_sprite.c, entrada del trailer). Idempotente: si el paquete ya trae el clip lo sustituye.

uso: python tools/arpg_light_hero_clip.py <luz>|all [--day-src <dir con TODOS los directorios de sprites del dia>] [--jobs N]
     (--day-src: por defecto assets/sprites/characters; hace falta uno completo si faltan directorios de derivados)
Los paquetes completos (arpg_light_pack.py --render) ya lo llevan solos: CLIP_OF_DIR y HERO conocen el clip.
Despues hay que regenerar source/player_sprite.c y source/room_light_slots.c (generate_player_sprites_c.py) con los paquetes ya parcheados.
"""
import argparse, os, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import arpg_light_chars as alc          # noqa: E402
import arpg_light_pack as alp           # noqa: E402

DIR = "corazon_cargado_andar"
CLIP = "hero_cargado_andar"
NEW_SUFFIXES = ("_frame_offsets", "_frame_bounds", "_run_offsets", "_shadow_offsets", "_shadow_bounds")


def is_new(name):
    return name.startswith(f"g_{CLIP}") and name.endswith(NEW_SUFFIXES)


def pack_layout(d):
    magic, nt, ns, nst, nsl = struct.unpack_from("<IHHII", d, 0)
    o = 16 + 512 + nt * 64 + 16 * 64 * 2 + ns * 8 + nst * 2
    slots_at = o
    slots = []
    for _ in range(nsl):
        (l,) = struct.unpack_from("<I", d, o)
        slots.append(d[o + 4:o + 4 + l]); o += 4 + l
    return slots_at, slots, o


def parse_entries(d, o):
    magic, n = struct.unpack_from("<II", d, o); o += 8
    ents = []
    for _ in range(n):
        name, kind, ln = struct.unpack_from("<24sII", d, o)
        data = d[o + 32:o + 32 + ln]
        ents.append((name, kind, ln, data))
        o += 32 + ln + (-ln % 4)
    assert o == len(d), (o, len(d))
    return ents


def build_light(light_id, day_src, names_day):
    """Devuelve ({nombre de ranura: bytes}, bytes del CHR1) del clip re-iluminado con la luz."""
    base = ROOT / "scratch/arpg_luz" / light_id
    r = subprocess.run([sys.executable, str(ROOT / "tools/arpg_light_chars.py"), light_id, "--only", DIR, "--jobs", "1"],
                       cwd=str(ROOT), capture_output=True, text=True)
    if r.returncode != 0 or "FAIL" in r.stdout:
        raise RuntimeError(f"[{light_id}] render: {r.stdout[-400:]} {r.stderr[-400:]}")
    relit = base / "chars" / DIR
    full = base / "chars_hero"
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
    alp.junction(full / DIR, relit)
    out_c = base / "player_sprite_hero.c"
    bin_dir = base / "chr_bins_hero"
    if bin_dir.exists():
        shutil.rmtree(bin_dir)
    alp.run([sys.executable, ROOT / "tools/generate_player_sprites_c.py", "--src", full, "--out-c", out_c, "--out-bin-dir", bin_dir])
    arrays = dict(alp.parse_c_arrays(out_c))
    assert [n for n in arrays] == names_day, f"[{light_id}] las ranuras del C no coinciden con el dia"
    return {n: arrays[n] for n in arrays if is_new(n)}, (bin_dir / f"{CLIP}.bin").read_bytes()


def patch_pack(light_id, new_slots, chr1, names_day):
    path = ROOT / "nitrofiles/arpg_luz" / f"{light_id}.bin"
    d = path.read_bytes()
    slots_at, slots, trailer_at = pack_layout(d)
    old_names = [n for n in names_day if not is_new(n)]
    if len(slots) == len(names_day):               # ya parcheado: se conservan las ranuras que no son del clip y se sustituyen las del clip
        have = dict(zip(names_day, slots))
    else:
        assert len(slots) == len(old_names), (light_id, len(slots), len(old_names))
        have = dict(zip(old_names, slots))
    have.update(new_slots)
    ents = [e for e in parse_entries(d, trailer_at) if e[0].rstrip(b"\0").decode() != CLIP]
    out = bytearray(d[:slots_at])
    struct.pack_into("<I", out, 12, len(names_day))
    for n in names_day:
        out += struct.pack("<I", len(have[n])) + have[n]
    ents.append((CLIP.encode().ljust(24, b"\0"), alp.K_CHR1, len(chr1), chr1))
    out += struct.pack("<II", alp.LEXT, len(ents))
    for name, kind, ln, data in ents:
        out += struct.pack("<24sII", name, kind, ln) + data + bytes(-ln % 4)
    path.write_bytes(bytes(out))
    return len(d), len(out), len(chr1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("light")
    ap.add_argument("--day-src", default=str(ROOT / "assets/sprites/characters"))
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--day-c", help="player_sprite.c del dia con el clip ya generado (para el orden de ranuras); por defecto source/player_sprite.c")
    a = ap.parse_args()
    day_src = Path(a.day_src)
    names_day = [n for n, _ in alp.parse_c_arrays(Path(a.day_c) if a.day_c else ROOT / "source/player_sprite.c")]
    assert sum(1 for n in names_day if is_new(n)) == len(NEW_SUFFIXES), "player_sprite.c del dia sin el clip hero_cargado_andar"
    lights = [l["id"] for l in alc.load_lights()["luces"]] if a.light == "all" else [a.light]

    def work(lid):
        slots, chr1 = build_light(lid, day_src, names_day)
        return lid, patch_pack(lid, slots, chr1, names_day)
    with ThreadPoolExecutor(a.jobs) as ex:
        for lid, (before, after, n) in ex.map(work, lights):
            print(f"{lid}: paquete {before} -> {after} B (CHR1 {n} B)", flush=True)


if __name__ == "__main__":
    main()
