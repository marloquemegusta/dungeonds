"""Clips de Sor Leonor, la Super Monja (Tripo 9713149f), para los videos de lore (bestiario, lab rapido). No van a la ROM.

  assets/sprites/bestiary/super_monja_rezar/   rezar de pie (exvoto_super_monja_pray_stand.fbx)
  assets/sprites/bestiary/super_monja_trans/   de pie a cuatro patas, bocarriba y arqueada (la del juego, una vez)
  assets/sprites/bestiary/super_monja_walk/    andar a cuatro patas (la arana del juego)

Las FBX de la arana (andar y transformacion) salen de tools/characters/super_monja_arana.py (rama arpg) en
assets/staging/super_monja_arana{,_trans}/fbx/; el rezo, de assets/models/characters/exvoto_super_monja/ (en el
worktree de arpg). Misma densidad de pixel que en el juego multiplicada por 4 (celda 64 -> 256), con el mismo
normScale fijo que la arana del juego; settings.json lleva "pixelCell": 160 para que render_guiones.py la escale
como el resto del bestiario.

Uso: python tools/characters/build_super_monja_video.py [--only walk|trans|rezar] [--frames N] [--dirs S,SE] [--out <dir>]
"""
import argparse, json, os, shutil, subprocess, tempfile
from PIL import Image

GROUND = (80, 137)          # ancla de suelo de exvoto_walk en su celda de 160
RES = 256                   # 4x la celda 64 de la Super Monja en el juego

FIXED_NORM = 1.8464e-4 * 1.5       # super_monja_arana.py (SM_AR_SCALE 1.5)
FITZOOM = 0.96                     # como exvoto_walk
WALK_EXTENT = 2.0391720399643707  # extent de encuadre de exvoto_walk en su celda de 160
ARPG_MODELS = 'C:/codexlocal/dungeonds/.worktrees/arpg/assets/models/characters/exvoto_super_monja'
CLIPS = {  # nombre: (fbx, anim, fotogramas, ms por fotograma, bucle, normScale fijo)
    'walk': ('assets/staging/super_monja_arana/fbx/exvoto_super_monja_walk.fbx', 'exvoto_super_monja_walk', 16, 90, True, True),
    'trans': ('assets/staging/super_monja_arana_trans/fbx/exvoto_super_monja_trans.fbx', 'exvoto_super_monja_trans', 24, 80, False, True),
    'rezar': (ARPG_MODELS + '/exvoto_super_monja_pray_stand.fbx', 'exvoto_super_monja_pray_stand', 24, 135, True, False),
}
DIR_FILES = ['0_S', '1_SW', '2_W', '3_NW', '4_N', '5_NE', '6_E', '7_SE']


def align(out, dur, loop):
    """Ancla de suelo de cada direccion a la de exvoto_walk centrada en el lienzo; solo deja dirs/ + settings.json."""
    st = json.load(open(os.path.join(out, 'settings.json'), encoding='utf-8'))
    pad = (RES - 160) // 2
    for k, d in enumerate(DIR_FILES):
        path = os.path.join(out, 'dirs', d + '.gif')
        if not os.path.exists(path):
            continue
        dx, dy = GROUND[0] + pad - st['anchor'][0], GROUND[1] + pad - st['dirGroundAnchors'][k]
        im = Image.open(path)
        frames = []
        for i in range(im.n_frames):
            im.seek(i)
            fr = im.convert('RGB')
            canvas = Image.new('RGB', fr.size, fr.getpixel((0, 0)))
            canvas.paste(fr, (dx, dy))
            frames.append(canvas.convert('P', palette=Image.ADAPTIVE, colors=256))
        frames[0].save(path, save_all=True, append_images=frames[1:], duration=dur, disposal=1, **({'loop': 0} if loop else {}))
    st['anchor'] = [GROUND[0] + pad, GROUND[1] + pad]
    st['dirGroundAnchors'] = [GROUND[1] + pad] * 8
    st['pixelCell'] = 160
    for k in ('dirBounds', 'shadowBounds'):
        st.pop(k, None)
    with open(os.path.join(out, 'settings.json'), 'w', encoding='utf-8', newline='') as f:
        json.dump(st, f, indent=2)
        f.write('\n')
    for extra in ('frames', 'shadows', 'spritesheet.png', 'shadow.png', 'collage.gif', 'nds_shadow_anchor.h', 'README.md'):
        p = os.path.join(out, extra)
        if os.path.isdir(p):
            shutil.rmtree(p)
        elif os.path.exists(p):
            os.remove(p)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.getcwd())
    ap.add_argument('--only', choices=list(CLIPS))
    ap.add_argument('--frames', type=int)
    ap.add_argument('--dirs')
    ap.add_argument('--out', help='carpeta de salida alternativa (pruebas)')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    tpl = json.load(open(os.path.join(root, 'assets/sprites/bestiary/exvoto_walk/settings.json'), encoding='utf-8'))
    for name, (fbx, anim, nframes, ms, loop, fixed) in CLIPS.items():
        if a.only and a.only != name:
            continue
        t = dict(tpl)
        t.pop('animation', None)
        tmp = os.path.join(tempfile.gettempdir(), 'super_monja_%s_tpl.json' % name)
        with open(tmp, 'w', encoding='utf-8', newline='') as f:
            json.dump(t, f)
        out = os.path.join(a.out or os.path.join(root, 'assets/sprites/bestiary'), 'super_monja_%s' % name)
        cmd = ['node', os.path.join(root, 'tools/lab/fast/export_character_fast.cjs'), os.path.join(root, fbx), out,
               '--template', tmp, '--anim', anim, '--resolution', str(RES), '--frames', str(a.frames or nframes),
               '--fitZoom', repr(FITZOOM), '--fitExtent', repr(WALK_EXTENT * RES / 160), '--legibility', 'c2', '--noCHeader']
        if fixed:
            cmd += ['--normScale', repr(FIXED_NORM)]
        if a.dirs:
            cmd += ['--dirs', a.dirs]
        r = subprocess.run(cmd, capture_output=True, text=True, cwd=root)
        print(name, [l for l in (r.stdout + r.stderr).splitlines() if l.startswith(('FIT ', 'WARNING'))])
        if r.returncode:
            raise SystemExit(r.stdout + r.stderr)
        align(out, ms, loop)


if __name__ == '__main__':
    main()
