"""Compone GIF y hoja de contacto de la prueba salida_leonor a partir de los PNG del lab rapido (frames/<d>_<DIR>/<n>.png)."""
import sys, os, glob
from PIL import Image, ImageDraw
BG = (70, 66, 60)


def load(d):
    fs = sorted(glob.glob(os.path.join(d, '*.png')), key=lambda p: int(os.path.splitext(os.path.basename(p))[0]))
    return [Image.open(f).convert('RGBA') for f in fs]


def main(src, out_prefix, scale, margin=6):
    ims = load(src)
    box = None
    for im in ims:
        b = im.getchannel('A').point(lambda v: 255 if v > 8 else 0).getbbox()
        if b:
            box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    box = (max(0, box[0] - margin), max(0, box[1] - margin), min(ims[0].width, box[2] + margin), min(ims[0].height, box[3] + margin))
    fr = []
    for im in ims:
        t = Image.new('RGBA', im.size, BG + (255,))
        t.alpha_composite(im)
        t = t.crop(box).convert('RGB')
        fr.append(t.resize((t.width * scale, t.height * scale), Image.NEAREST))
    dur = [66] * len(fr)
    dur[-1] = 500
    fr[0].save(out_prefix + '.gif', save_all=True, append_images=fr[1:], duration=dur, loop=0, optimize=False, disposal=2)
    cols = 8
    w, h = fr[0].size
    rows = (len(fr) + cols - 1) // cols
    sh = Image.new('RGB', (cols * w, rows * h), BG)
    for i, f in enumerate(fr):
        sh.paste(f, ((i % cols) * w, (i // cols) * h))
        ImageDraw.Draw(sh).text(((i % cols) * w + 3, (i // cols) * h + 3), str(i + 1), fill=(255, 255, 0))
    sh.save(out_prefix + '_sheet.png')
    print(out_prefix, 'frames', len(fr), 'crop', box, 'size', fr[0].size)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]))
