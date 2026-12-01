"""Plano del aura de Sor Leonor para el video de lore 09 (lote 02). No va a la ROM.

  assets/sprites/bestiary/leonor_aura/dirs/0_S.gif

Leonor (super_monja_walk) anda en el sitio en el centro; a su alrededor dos Monjas de cera (detras, a los lados) y dos
Monaguillos (delante) empiezan de pie y, uno tras otro, el aura los posee (<pers>_arana_trans, la del juego) y echan a
andar en forma arana con ella (<pers>_arana_walk). Se compone a partir de los clips del bestiario (antes:
build_super_monja_video.py y build_arana_poseidos_video.py --puente A). Lienzo cuadrado con "pixelCell": 160 (misma
densidad de pixel que el resto); en el guion va con `cerca · entero`.

Uso: python tools/characters/build_leonor_aura_video.py [--segundos 20] [--out <dir>]
"""
import argparse, json, os
from PIL import Image

TICK = 60          # ms por fotograma del plano
SIZE = 448
LEONOR = ('super_monja_walk', 256, (224, 250))      # clip, celda, ancla de suelo en el plano
# (clip trans, clip walk, ancla de suelo, segundo en que el aura lo alcanza); se dibujan de atras hacia delante
POSEIDOS = [
    ('exvoto_arana_trans', 'exvoto_arana_walk', (150, 196), 1.6),
    ('exvoto_arana_trans', 'exvoto_arana_walk', (298, 196), 2.6),
    ('monaguillo_arana_trans', 'monaguillo_arana_walk', (134, 330), 3.6),
    ('monaguillo_arana_trans', 'monaguillo_arana_walk', (314, 330), 4.6),
]


def load(root, clip):
    """Fotogramas RGBA (fondo transparente), duraciones y ancla de suelo del clip en su celda."""
    d = os.path.join(root, 'assets/sprites/bestiary', clip)
    st = json.load(open(os.path.join(d, 'settings.json'), encoding='utf-8'))
    im = Image.open(os.path.join(d, 'dirs/0_S.gif'))
    frames, durs = [], []
    for i in range(im.n_frames):
        im.seek(i)
        fr = im.convert('RGB')
        bg = fr.getpixel((0, 0))
        px, mk = fr.load(), Image.new('L', fr.size, 255)
        m = mk.load()
        for y in range(fr.height):
            for x in range(fr.width):
                if px[x, y] == bg:
                    m[x, y] = 0
        rgba = fr.convert('RGBA')
        rgba.putalpha(mk)
        frames.append(rgba)
        durs.append(im.info.get('duration', 90) or 90)
    return frames, durs, st['anchor'], bg


def frame_at(frames, durs, t_ms, loop=True):
    total = sum(durs)
    if loop:
        t_ms %= total
    elif t_ms >= total:
        return frames[-1]
    acc = 0
    for f, d in zip(frames, durs):
        acc += d
        if t_ms < acc:
            return f
    return frames[-1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.getcwd())
    ap.add_argument('--segundos', type=float, default=20.0)
    ap.add_argument('--out')
    a = ap.parse_args()
    root = os.path.abspath(a.root)
    clips = {}
    for c in {LEONOR[0]} | {p[0] for p in POSEIDOS} | {p[1] for p in POSEIDOS}:
        clips[c] = load(root, c)
    bg = clips[LEONOR[0]][3]
    out = os.path.join(a.out or os.path.join(root, 'assets/sprites/bestiary'), 'leonor_aura')
    os.makedirs(os.path.join(out, 'dirs'), exist_ok=True)
    frames = []
    for k in range(int(a.segundos * 1000 / TICK)):
        t = k * TICK
        canvas = Image.new('RGBA', (SIZE, SIZE), bg + (255,))
        layers = []
        for i, (tr, wk, g, t0) in enumerate(POSEIDOS):
            ftr, dtr, anc, _ = clips[tr]
            t_in = t - t0 * 1000
            if t_in < 0:
                img = ftr[0]
            elif t_in < sum(dtr):
                img = frame_at(ftr, dtr, t_in, loop=False)
            else:
                fw, dw, anc, _ = clips[wk]
                img = frame_at(fw, dw, t_in - sum(dtr) + i * 137)
            layers.append((g[1], img, anc, g))
        fl, dl, al, _ = clips[LEONOR[0]]
        layers.append((LEONOR[2][1], frame_at(fl, dl, t), al, LEONOR[2]))
        for _, img, anc, g in sorted(layers, key=lambda l: l[0]):
            canvas.alpha_composite(img, (g[0] - anc[0], g[1] - anc[1]))
        frames.append(canvas.convert('RGB').convert('P', palette=Image.ADAPTIVE, colors=256))
    gif = os.path.join(out, 'dirs/0_S.gif')
    frames[0].save(gif, save_all=True, append_images=frames[1:], duration=TICK, disposal=1)  # sin bucle: se queda al final
    st = {'name': 'leonor_aura', 'frameSize': '%dx%d' % (SIZE, SIZE), 'directions': ['S'], 'dirsRendered': ['S'],
          'framesPerDirection': len(frames), 'anchor': [LEONOR[2][0], LEONOR[2][1]], 'dirGroundAnchors': [LEONOR[2][1]] * 8,
          'pixelCell': 160}
    with open(os.path.join(out, 'settings.json'), 'w', encoding='utf-8', newline='') as f:
        json.dump(st, f, indent=2)
        f.write('\n')
    print(gif, len(frames), 'fotogramas')


if __name__ == '__main__':
    main()
