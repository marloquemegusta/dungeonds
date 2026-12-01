"""Monja de cera y Monaguillo poseidos por el aura de Sor Leonor (forma arana) para los videos de lore. No van a la ROM.

  assets/sprites/bestiary/<pers>_arana_trans/   de pie a arana (una vez)
  assets/sprites/bestiary/<pers>_arana_walk/    andar arana

FBX de tools/characters/arana_exvotos.py (rama arpg) en assets/staging/arana_exvotos[_puente/<v>]/<pers>/fbx/. Escala:
la del juego (normScale, fitExtent y fitZoom de arana_exvotos.py) llevada a la densidad del bestiario (la de exvoto_walk:
fitZoom 0.96 en celda 160 frente a 0.86 en celda 40). Lienzo 192 con "pixelCell": 160.

Uso: python tools/characters/build_arana_poseidos_video.py [--pers exvoto,monaguillo] [--clips trans,walk] [--puente A|B]
     [--frames N] [--dirs S] [--out <dir>]
"""
import argparse, os, subprocess, tempfile, json
from build_super_monja_video import align
import build_super_monja_video as sm

CFG = {  # pers: (normScale, fitExtent a 40 px, fitZoom del juego)
    'exvoto': (1.862710668667068e-4, 2.0391720414700383, 0.86),
    'monaguillo': (1.885375751417045e-4, 2.049601262247646, 1.0),
}
VIDEO_ZOOM = 0.96 / 0.86
RES = 192
CLIPS = {'trans': (24, 70, False), 'walk': (16, 90, True)}   # fotogramas, ms, bucle


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.getcwd())
    ap.add_argument('--pers', default='exvoto,monaguillo')
    ap.add_argument('--clips', default='trans,walk')
    ap.add_argument('--puente', help='variante de assets/staging/arana_exvotos_puente (solo trans)')
    ap.add_argument('--frames', type=int)
    ap.add_argument('--dirs')
    ap.add_argument('--out')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    sm.RES = RES
    tpl = json.load(open(os.path.join(root, 'assets/sprites/bestiary/exvoto_walk/settings.json'), encoding='utf-8'))
    tpl.pop('animation', None)
    tmp = os.path.join(tempfile.gettempdir(), 'arana_poseidos_tpl.json')
    with open(tmp, 'w', encoding='utf-8', newline='') as f:
        json.dump(tpl, f)
    for pers in a.pers.split(','):
        norm, ext, zoom = CFG[pers]
        for clip in a.clips.split(','):
            nframes, ms, loop = CLIPS[clip]
            base = 'assets/staging/arana_exvotos'
            if a.puente and clip == 'trans':
                fbx = '%s_puente/%s/%s/fbx/%s_trans.fbx' % (base, pers, a.puente, pers)
            else:
                fbx = '%s/%s/fbx/%s_%s.fbx' % (base, pers, pers, clip)
            out = os.path.join(a.out or os.path.join(root, 'assets/sprites/bestiary'), '%s_arana_%s' % (pers, clip))
            cmd = ['node', os.path.join(root, 'tools/lab/fast/export_character_fast.cjs'), os.path.join(root, fbx), out,
                   '--template', tmp, '--resolution', str(RES), '--frames', str(a.frames or nframes),
                   '--fitZoom', repr(zoom * VIDEO_ZOOM), '--fitExtent', repr(ext * RES / 160), '--normScale', repr(norm),
                   '--legibility', 'c2', '--noCHeader']
            if a.dirs:
                cmd += ['--dirs', a.dirs]
            r = subprocess.run(cmd, capture_output=True, text=True, cwd=root)
            print(pers, clip, [l for l in (r.stdout + r.stderr).splitlines() if l.startswith(('FIT ', 'WARNING'))])
            if r.returncode:
                raise SystemExit(r.stdout + r.stderr)
            align(out, ms, loop)


if __name__ == '__main__':
    main()
