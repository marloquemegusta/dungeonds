#!/usr/bin/env python3
"""Recorta el hueco lateral (dos modulos quitados) del render de wall_gap_glb.py: hueco_izq.png, 24 x 280 px (35 filas de tiles).

uso: python wall_gap_compose.py <pkg_gap> <salida.png>
El pkg sale de export_map_package_headless.cjs con width 1560 (la escala mas cercana a 17,9 px/m con la caja de la escena
vieja; ver ghost.py: el lab cuantiza el ancho a pasos de 16 px y a 1560 el vacio mide 143 filas y el canto 366). Filas R de la
imagen, relativas a la fila G0 = 96 donde empieza el vacio en el juego: R = -40..239 (R = fila del bloque). Contiene la tapa del
modulo norte, su cara de corte hacia el sur (sintetizada, ver abajo), el vacio (144 filas) y el remate del modulo sur (cuernos del pilar y tapa) a ambos lados con la
misma fase que muro_izq_128.png. Las 24 columnas son las interiores (lado de la nave).

Las dos mitades se anclan por separado (el canto al final de la mitad norte, la tapa al arranque de la sur): asi el vacio mide
justo 144 filas aunque la escala del lab se desvie 1-2 filas. Alfa binario: el vacio es transparente de verdad (el horneador
no lo mezcla con el color del muro: tile 0 o indice 0 = negro puro).
"""
import sys
import numpy as np
from PIL import Image

G0, R0, R1, VOID = 96, -40, 240, 144
pkg, out = sys.argv[1:3]
w = np.asarray(Image.open(f"{pkg}/world.png").convert("RGB"))
m = w.astype(int).sum(2) > 40
x1 = int(np.where(m.any(0))[0].max()) + 1                      # borde interior (nave) del muro
c = m[:, x1 - 12:x1 - 2].mean(1) > 0.5                          # columnas centrales: sin cuernos ni pies
d = np.diff(np.r_[0, c.astype(int), 0]); st = np.where(d == 1)[0]; en = np.where(d == -1)[0]
(n0, n1), (s0, s1) = list(zip(st, en))[:2]
print("norte", n0, n1, "vacio", n1, s0, "sur", s0, s1, "-> vacio", s0 - n1, "filas (esperado", VOID, ")")
assert abs((s0 - n1) - VOID) <= 3, "escala del lab fuera de 17,9 px/m: ajustar width"
H = R1 - R0
img = np.zeros((H, 24, 3), np.uint8); alpha = np.zeros((H, 24), np.uint8)
x0 = x1 - 24

# Mitad norte: la fila n1 del render (primera del vacio) es la fila R = G0; hacia arriba, la cara de corte del bloque (mira al
# sur, hacia la camara) y, sobre ella, la tapa. La cara se mide en el render (salto de color tapa gris -> piedra calida).
for r in range(0, G0 - R0):
    y = n1 - (G0 - R0) + r
    img[r] = w[y, x0:x1]; alpha[r] = m[y, x0:x1] * 255
warm = np.array([(w[n1 - 1 - k, x0 + 4:x1 - 4, 0].astype(int) - w[n1 - 1 - k, x0 + 4:x1 - 4, 2]).mean() for k in range(n1 - 1)])
k = 40
while k < 200 and warm[k:k + 3].mean() > 25: k += 1
face_top = G0 - k                                           # primera fila R de la cara de corte
print("cara de corte del norte: R =", face_top, "..", G0 - 1, "(", G0 - face_top, "filas )")
# La cara se rehace como un plano de piedra liso, con otro tono que la tapa (las acanaladuras del arco del render la hacen ilegible a 24 px):
# color de la piedra, degradado de luz de arriba abajo, una pizca de la textura del render, filo oscuro en el borde del lado de la
# nave y en la base, y un filo en la union con la tapa. El lado de fuera de la ventana (columna 0) sigue fuera de pantalla.
fy0 = face_top - R0
face = img[fy0 + 6:G0 - R0 - 8, 5:19].reshape(-1, 3).astype(float)
stone = np.median(face, axis=0)
fh = G0 - face_top
for i in range(fh):
    r = fy0 + i
    t = i / max(1, fh - 1)
    gain = 0.80 - 0.14 * t                                    # la cara mira al sur, de espaldas a la luz clave: claramente mas oscura que la tapa (en el render, misma luz: 161,149,132 contra 159,150,140)
    row = img[r].astype(float)
    tex = np.clip((row - stone) * 0.45, -10, 10)
    px = np.clip(stone * gain + tex, 0, 255)
    img[r] = px.astype(np.uint8); alpha[r] = 255
for i in range(fh):                                           # filo vertical del lado de la nave (x = 23) y brillo junto a el
    r = fy0 + i
    img[r, 23] = (img[r, 23] * 0.55).astype(np.uint8)
    img[r, 22] = np.clip(img[r, 22].astype(float) * 1.10, 0, 255).astype(np.uint8)
img[G0 - R0 - 1] = (img[G0 - R0 - 1] * 0.45).astype(np.uint8)  # base del bloque
img[G0 - R0 - 2] = (img[G0 - R0 - 2] * 0.72).astype(np.uint8)
img[fy0] = (img[fy0] * 0.5).astype(np.uint8)                   # union tapa / cara
img[fy0 + 1] = np.clip(img[fy0 + 1].astype(float) * 1.12, 0, 255).astype(np.uint8)

# Mitad sur: el arranque del cuerpo (columnas centrales) es la fila R = G0 + VOID; los cuernos del pilar asoman unas filas
# por encima. Se copian tal cual (sin rellenar el hueco entre cuernos) hasta R1.
first = int(np.where(m[n1 + VOID // 2:s0 + 1, x0:x1].any(1))[0][0]) + n1 + VOID // 2   # primera fila con pixeles (cuernos)
for y in range(first, s0 + (R1 - (G0 + VOID))):
    r = (G0 + VOID - R0) + (y - s0)
    if 0 <= r < H:
        img[r] = w[y, x0:x1]; alpha[r] = m[y, x0:x1] * 255
print("cuernos del sur desde R =", G0 + VOID - (s0 - first))

Image.fromarray(np.dstack([img, alpha]).astype(np.uint8), "RGBA").save(out)
print("x1", x1, "->", out)
