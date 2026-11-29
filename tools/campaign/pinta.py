"""Pinta el recorrido de la campaña sobre el fondo limpio del póster (CONTRATO.md, sección pinta.py).

    python tools/campaign/pinta.py resultado.json --out DIR [--ruta completa] [--fondos DIR]

pintar(resultado, ruta="principal", fondo_dir) -> {"completo": Image, "misiones": {id: Image}}

Cómo se lee: un color y un número por misión; ida = línea continua, vuelta = línea a rayas, desvío opcional = puntos
(las flechas dan el sentido). Cada misión tiene su carril: el trazado entero se desplaza en diagonal, así que se
separa tanto en los tramos verticales como en los horizontales. Todo lo de una sala va en una sola ficha, que se
coloca en el hueco libre más cercano y se une a su sala con una línea guía.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFont

AQUI = Path(__file__).resolve().parent
BLOQUE = 384
SUELO_W = 208
MURO = 24
MURO_FONDO = 152
SS = 2  # sobremuestreo de las líneas

FONDO = (16, 12, 20)
CAJA = (12, 10, 18, 236)
BLANCO = (245, 242, 232)
GRIS = (150, 146, 140)
ORO = (240, 205, 110)
ROJO = (232, 78, 72)
RAREZA = [(178, 178, 178), (112, 196, 112), (104, 156, 236), (186, 124, 236), (244, 164, 60)]
ESCUELAS = {"rayo": "Rayo", "glifo": "Glifo", "ejecucion": "Ejecución", "pecho": "Pecho"}
AURAS = {"LLAMA_VOTIVA": "Llama Votiva", "CIRIO_ROTO": "Cirio roto", "VIA_CRUCIS": "Vía Crucis", "REDIL": "Redil", "JUICIO": "Juicio",
         "LANZA": "Lanza de Longinos", "ABSOLUCION": "Absolución", "PIRA": "Pira",
         "ZARZA": "Zarza Ardiente", "CILICIO": "Cilicio", "LLAGA": "Llaga Abierta", "LLAGA_ABIERTA": "Llaga Abierta",
         "AUTO_DE_FE": "Auto de Fe", "AUTO_FE": "Auto de Fe", "DOBLE_SELLO": "Doble sello"}


# ------------------------------------------------------------------ utilidades
_fuentes = {}


def fuente(tam, negrita=True):
    clave = (tam, negrita)
    if clave not in _fuentes:
        nombres = (["segoeuib.ttf", "arialbd.ttf", "DejaVuSans-Bold.ttf"] if negrita
                   else ["segoeui.ttf", "arial.ttf", "DejaVuSans.ttf"])
        for n in nombres:
            for ruta in (Path("C:/Windows/Fonts") / n, Path(n)):
                try:
                    _fuentes[clave] = ImageFont.truetype(str(ruta), tam)
                    break
                except OSError:
                    continue
            if clave in _fuentes:
                break
        if clave not in _fuentes:
            _fuentes[clave] = ImageFont.load_default(size=tam)
    return _fuentes[clave]


def rgb(hexa):
    h = hexa.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def tinta_sobre(color):
    lum = 0.299 * color[0] + 0.587 * color[1] + 0.114 * color[2]
    return (18, 14, 20) if lum > 135 else (255, 255, 255)


def ancho_texto(texto, f):
    return int(math.ceil(f.getlength(texto)))


def partir(texto, f, maximo):
    lineas, actual = [], ""
    for palabra in texto.split():
        prueba = (actual + " " + palabra).strip()
        if actual and ancho_texto(prueba, f) > maximo:
            lineas.append(actual)
            actual = palabra
        else:
            actual = prueba
    return lineas + [actual] if actual else lineas


def nombre_aura(a):
    if not a:
        return ""
    return AURAS.get(a, a.replace("_", " ").capitalize() if a.isupper() else a)


# ------------------------------------------------------------------ iconos (dibujados: no dependen de la fuente)
def icono_numero(d, cx, cy, r, color, texto, borde=BLANCO):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=color, outline=borde, width=max(2, r // 8))
    d.text((cx, cy), str(texto), font=fuente(int(r * 1.35)), fill=tinta_sobre(color), anchor="mm")


def icono_rombo(d, cx, cy, r, texto):
    d.polygon([(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)], fill=(255, 238, 150), outline=(20, 14, 8))
    d.text((cx, cy), str(texto), font=fuente(int(r * (0.95 if len(str(texto)) < 2 else 0.82))), fill=(20, 14, 8), anchor="mm")


def icono_repoblar(d, cx, cy, r, color):
    g = max(3, r // 3)
    d.arc((cx - r, cy - r, cx + r, cy + r), 30, 320, fill=color, width=g)
    a = math.radians(320)
    px, py = cx + (r - g / 2) * math.cos(a), cy + (r - g / 2) * math.sin(a)
    d.polygon([(px + r * 0.62, py + r * 0.10), (px - r * 0.18, py - r * 0.52), (px - r * 0.12, py + r * 0.55)], fill=color)


def icono_candado(d, cx, cy, r, color=ORO):
    d.arc((cx - r * 0.55, cy - r, cx + r * 0.55, cy + r * 0.25), 180, 360, fill=color, width=max(4, int(r * 0.24)))
    d.line((cx - r * 0.5, cy - r * 0.4, cx - r * 0.5, cy), fill=color, width=max(4, int(r * 0.22)))
    d.line((cx + r * 0.5, cy - r * 0.4, cx + r * 0.5, cy), fill=color, width=max(4, int(r * 0.22)))
    d.rounded_rectangle((cx - r * 0.8, cy - r * 0.15, cx + r * 0.8, cy + r), radius=int(r * 0.2), fill=color,
                        outline=(30, 20, 5), width=2)
    d.ellipse((cx - r * 0.18, cy + r * 0.18, cx + r * 0.18, cy + r * 0.54), fill=(30, 20, 5))
    d.line((cx, cy + r * 0.45, cx, cy + r * 0.78), fill=(30, 20, 5), width=max(2, int(r * 0.14)))


def icono_calavera(d, cx, cy, r):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(120, 20, 24), outline=(255, 214, 190), width=max(3, r // 9))
    d.ellipse((cx - r * 0.58, cy - r * 0.64, cx + r * 0.58, cy + r * 0.36), fill=BLANCO)
    d.rectangle((cx - r * 0.34, cy + r * 0.12, cx + r * 0.34, cy + r * 0.62), fill=BLANCO)
    for s in (-1, 1):
        d.ellipse((cx + s * r * 0.27 - r * 0.17, cy - r * 0.24, cx + s * r * 0.27 + r * 0.17, cy + r * 0.10), fill=(70, 8, 12))
    for s in (-0.12, 0.12):
        d.line((cx + s * r, cy + r * 0.36, cx + s * r, cy + r * 0.62), fill=(70, 8, 12), width=max(2, r // 12))


def icono_estrella(d, cx, cy, r, fill=ORO, outline=(20, 14, 8)):
    pts = []
    for i in range(10):
        ang = math.radians(-90 + i * 36)
        rad = r if i % 2 == 0 else r * 0.44
        pts.append((cx + rad * math.cos(ang), cy + rad * math.sin(ang)))
    d.polygon(pts, fill=fill, outline=outline)
    d.line(pts + pts[:1], fill=outline, width=max(2, int(r * 0.14)), joint="curve")


# ------------------------------------------------------------------ fichas: filas de piezas que se miden y se dibujan
class Pieza:
    def __init__(self, w, h, pinta):
        self.w, self.h, self.pinta = w, h, pinta   # pinta(d, x, y_centro)


def p_texto(texto, tam, color=BLANCO, negrita=True):
    f = fuente(tam, negrita)
    return Pieza(ancho_texto(texto, f), int(tam * 1.22),
                 lambda d, x, y: d.text((x, y), texto, font=f, fill=color, anchor="lm"))


def p_pildora(mision, color, cuenta, repoblados=False, tam=40):
    """Enemigos que mueren: píldora rellena = población normal; hueca con flecha circular = repoblados."""
    f = fuente(tam)
    h = int(tam * 1.32)
    txt = str(cuenta)
    extra = int(h * 0.78) if repoblados else 0
    w = h + extra + ancho_texto(txt, f) + 18

    def pinta(d, x, y):
        caja = (x, y - h / 2, x + w, y + h / 2)
        if repoblados:
            d.rounded_rectangle(caja, radius=h // 2, fill=(34, 28, 40), outline=color, width=5)
        else:
            d.rounded_rectangle(caja, radius=h // 2, fill=color)
        icono_numero(d, x + h // 2, y, h // 2 - 4, color, mision)
        tx = x + h + 4
        tinta = BLANCO if repoblados else tinta_sobre(color)
        if repoblados:
            icono_repoblar(d, tx + extra // 2 - 3, y, int(h * 0.25), tinta)
        d.text((tx + extra, y), txt, font=f, fill=tinta, anchor="lm")
    return Pieza(w, h, pinta)


def p_chapa(texto, color, tam=32):
    """Chapita de modo de misión (VOTO PACIFISTA, CONTRARRELOJ)."""
    f = fuente(tam)
    h = int(tam * 1.45)
    w = ancho_texto(texto, f) + int(tam * 1.2)

    def pinta(d, x, y):
        caja = (x, y - h / 2, x + w, y + h / 2)
        d.rounded_rectangle(caja, radius=h // 2, fill=(32, 28, 38), outline=color, width=4)
        d.text((x + w / 2, y), texto, font=f, fill=color, anchor="mm")
    return Pieza(w, h, pinta)


def _etiqueta_modo(info):
    modo = info.get("modo", "normal")
    if modo == "pacifista":
        return "VOTO DE ABSTENCIÓN", (130, 225, 175)
    if modo == "asedio_misa":
        return "ASEDIO: APAGA LOS 3 FAROLES", (235, 165, 95)
    if modo == "huida_terror":
        lim = info.get("limite_s")
        if lim is not None:
            txt_lim = f"{int(lim // 60)}:{int(lim % 60):02d}"
            return f"HUIDA DE TERROR < {txt_lim} (LUZ MONJARAÑA)", (255, 130, 130)
        return "HUIDA DE TERROR (LUZ MONJARAÑA)", (255, 130, 130)
    if modo == "contrarreloj":
        lim = info.get("limite_s")
        if lim is not None:
            if lim % 60 == 0:
                txt = f"CONTRARRELOJ < {int(lim // 60)} min"
            else:
                txt = f"CONTRARRELOJ < {int(lim // 60)}:{int(lim % 60):02d}"
        else:
            txt = "CONTRARRELOJ"
        return txt, (255, 175, 110)
    return None, None


def p_numero(n, color, r=24):
    return Pieza(2 * r, 2 * r, lambda d, x, y: icono_numero(d, x + r, y, r, color, n))


def p_rombo(n, r=29):
    return Pieza(2 * r, 2 * r, lambda d, x, y: icono_rombo(d, x + r, y, r, n))


def p_gema(color, r=17):
    return Pieza(2 * r, 2 * r, lambda d, x, y: d.polygon(
        [(x + r, y - r), (x + 2 * r, y - r * 0.25), (x + r, y + r), (x, y - r * 0.25)], fill=color, outline=(255, 255, 255)))


def p_repoblar(color=BLANCO, r=16):
    return Pieza(2 * r + 4, 2 * r + 4, lambda d, x, y: icono_repoblar(d, x + r, y, r, color))


def p_candado(r=24):
    return Pieza(int(1.7 * r), 2 * r + 4, lambda d, x, y: icono_candado(d, x + 0.85 * r, y, r))


def p_calavera(r=44):
    return Pieza(2 * r, 2 * r, lambda d, x, y: icono_calavera(d, x + r, y, r))


def p_estrella(r=18, color=ORO):
    return Pieza(2 * r, 2 * r, lambda d, x, y: icono_estrella(d, x + r, y, r, fill=color))


class Ficha:
    SEP_X, SEP_Y, PAD = 10, 6, 14

    def __init__(self, filas, borde=(110, 100, 125), grosor=3, relleno=CAJA):
        self.filas = [f for f in filas if f]
        self.borde, self.grosor, self.relleno = borde, grosor, relleno
        self.anchos = [sum(p.w for p in f) + self.SEP_X * (len(f) - 1) for f in self.filas]
        self.altos = [max(p.h for p in f) for f in self.filas]
        self.w = max(self.anchos) + 2 * self.PAD
        self.h = sum(self.altos) + self.SEP_Y * (len(self.filas) - 1) + 2 * self.PAD - 4

    def pinta(self, d, x, y):
        d.rounded_rectangle((x, y, x + self.w, y + self.h), radius=14, fill=self.relleno, outline=self.borde, width=self.grosor)
        yy = y + self.PAD - 2
        for fila, alto in zip(self.filas, self.altos):
            xx = x + self.PAD
            for p in fila:
                p.pinta(d, xx, yy + alto / 2)
                xx += p.w + self.SEP_X
            yy += alto + self.SEP_Y


def en_filas(piezas, maximo):
    filas, fila, w = [], [], 0
    for p in piezas:
        if fila and w + p.w > maximo:
            filas.append(fila)
            fila, w = [], 0
        fila.append(p)
        w += p.w + Ficha.SEP_X
    return filas + ([fila] if fila else [])


# ------------------------------------------------------------------ colocación de etiquetas
class Colocador:
    """Busca para cada ficha el hueco más barato cerca de su ancla: prohibido pisar otra ficha; pisar líneas cuesta
    mucho y tapar suelo de salas, algo. Rejilla de PASO px con tablas de sumas."""
    PASO = 8

    def __init__(self, w, h):
        self.w, self.h = w, h
        gw, gh = w // self.PASO + 1, h // self.PASO + 1
        self.rutas = np.zeros((gh, gw), np.int64)
        self.salas = np.zeros((gh, gw), np.int64)
        self.ocupado = []   # cajas ya puestas
        self.guias = []     # segmentos de líneas guía
        self.cajas_sala = {}  # sala -> caja en el lienzo: la ficha de una sala no debe caer sobre otra
        self._sumas = None

    def marca(self, capa, x0, y0, x1, y1):
        p = self.PASO
        capa[max(0, int(y0 // p)):max(0, int(y1 // p) + 1), max(0, int(x0 // p)):max(0, int(x1 // p) + 1)] = 1
        self._sumas = None

    def reserva(self, caja):
        self.ocupado.append(caja)

    def _suma(self):
        if self._sumas is None:
            self._sumas = [np.pad(c.cumsum(0).cumsum(1), ((1, 0), (1, 0))) for c in (self.rutas, self.salas)]
        return self._sumas

    def coloca(self, ancla, w, h, propia=None):
        ax, ay = ancla
        paso = 16
        m = 8
        xs = np.arange(m, max(m + 1, self.w - w - m), paso)
        ys = np.arange(max(m, int(ancla[1] - 1100)), min(self.h - h - m, int(ancla[1] + 1100)) + 1, paso)
        if len(ys) == 0:
            ys = np.array([max(m, min(self.h - h - m, int(ancla[1] - h / 2)))])
        X, Y = np.meshgrid(xs, ys)
        if propia is not None:
            # la guía sale del punto de la sala más cercano a la ficha, no de un ancla fija
            sx0, sy0, sx1, sy1 = self.cajas_sala[propia]
            zx, zy = min(70, (sx1 - sx0) / 3), min(110, (sy1 - sy0) / 3)
            zona = (sx0 + zx, sy0 + zy, sx1 - zx, sy1 - zy)
            ax = np.clip(X + w / 2, zona[0], zona[2])
            ay = np.clip(Y + h / 2, zona[1], zona[3])
        # distancia del ancla al borde más cercano de la caja
        dx = np.maximum(np.maximum(X - ax, ax - (X + w)), 0)
        dy = np.maximum(np.maximum(Y - ay, ay - (Y + h)), 0)
        dist = np.hypot(dx, dy)
        coste = dist * 1.0 + np.abs(Y + h / 2 - ay) * 0.35 + np.where(dist < 30, 25, 0)
        if propia is not None:  # a igualdad, hacia la parte alta de la sala (donde va el rótulo)
            coste = coste + np.abs(Y + h / 2 - (zona[1] + 60)) * 0.08
        p = self.PASO
        for s, peso in zip(self._suma(), (3.2, 0.85)):
            gx0 = np.clip(X // p, 0, s.shape[1] - 1)
            gy0 = np.clip(Y // p, 0, s.shape[0] - 1)
            gx1 = np.clip((X + w) // p + 1, 0, s.shape[1] - 1)
            gy1 = np.clip((Y + h) // p + 1, 0, s.shape[0] - 1)
            coste = coste + peso * (s[gy1, gx1] - s[gy0, gx1] - s[gy1, gx0] + s[gy0, gx0])
        if propia is not None:
            for sala, (ox0, oy0, ox1, oy1) in self.cajas_sala.items():
                if sala != propia:
                    sx = np.clip(np.minimum(X + w, ox1) - np.maximum(X, ox0), 0, None)
                    sy = np.clip(np.minimum(Y + h, oy1) - np.maximum(Y, oy0), 0, None)
                    coste = coste + sx * sy * 0.006
        for ox0, oy0, ox1, oy1 in self.ocupado:
            sx = np.minimum(X + w, ox1 + 14) - np.maximum(X, ox0 - 14)
            sy = np.minimum(Y + h, oy1 + 14) - np.maximum(Y, oy0 - 14)
            pisa = (sx > 0) & (sy > 0)
            coste = coste + np.where(pisa, 1e7 + sx * sy, 0)
        # líneas guía ajenas que quedarían tapadas
        for (x0, y0), (x1, y1) in self.guias:
            for t in np.linspace(0, 1, 12):
                gx, gy = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
                coste = coste + np.where((X < gx) & (X + w > gx) & (Y < gy) & (Y + h > gy), 90, 0)
        # entre los mejores, el que menos cruce fichas con su guía
        plano = coste.ravel()
        n = min(250, plano.size)
        mejores = np.argpartition(plano, n - 1)[:n]
        anclas_x, anclas_y = np.broadcast_to(ax, X.shape).ravel(), np.broadcast_to(ay, Y.shape).ravel()
        elegido, valor = None, None
        for i in mejores[np.argsort(plano[mejores])]:
            x, y = int(X.ravel()[i]), int(Y.ravel()[i])
            ax, ay = float(anclas_x[i]), float(anclas_y[i])
            fin = (min(max(ax, x), x + w), min(max(ay, y), y + h))
            cruces = 0
            for t in np.linspace(0, 1, 24):
                gx, gy = ax + (fin[0] - ax) * t, ay + (fin[1] - ay) * t
                cruces += sum(1 for a0, b0, a1, b1 in self.ocupado if a0 < gx < a1 and b0 < gy < b1)
            v = plano[i] + cruces * 70
            if valor is None or v < valor:
                elegido, valor = (x, y, ax, ay), v
        x, y, ax, ay = elegido
        self.ocupado.append((x, y, x + w, y + h))
        fin = (min(max(ax, x), x + w), min(max(ay, y), y + h))
        self.guias.append(((ax, ay), fin))
        return (x, y), (ax, ay), fin


# ------------------------------------------------------------------ geometría de líneas
def largo(pts):
    return sum(math.dist(a, b) for a, b in zip(pts, pts[1:]))


def punto_en(pts, s):
    for a, b in zip(pts, pts[1:]):
        t = math.dist(a, b)
        if t > 0 and s <= t:
            u = s / t
            return (a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u), ((b[0] - a[0]) / t, (b[1] - a[1]) / t)
        s -= t
    a, b = pts[-2], pts[-1]
    t = math.dist(a, b) or 1
    return b, ((b[0] - a[0]) / t, (b[1] - a[1]) / t)


def trozo(pts, s0, s1):
    out = [punto_en(pts, s0)[0]]
    s = 0
    for a, b in zip(pts, pts[1:]):
        s += math.dist(a, b)
        if s0 < s < s1:
            out.append(b)
    out.append(punto_en(pts, s1)[0])
    return out


def limpia(pts):
    out = []
    for p in pts:
        if not out or math.dist(out[-1], p) > 0.5:
            out.append((float(p[0]), float(p[1])))
    return out


def por_pasillo(pts):
    """Trazado legible: los puntos interiores se arriman al pasillo central (para que ningún carril se salga de la
    sala) y las diagonales desde o hacia una puerta lateral se doblan en codo."""
    pts = [(x if x in (0, SUELO_W) else max(64, min(SUELO_W - 64, x)), y) for x, y in pts]
    out = []
    for i, b in enumerate(pts):
        if i:
            a = pts[i - 1]
            if abs(a[0] - b[0]) > 40 and abs(a[1] - b[1]) > 40:
                if a[0] in (0, SUELO_W):
                    out.append((SUELO_W / 2, a[1]))
                if b[0] in (0, SUELO_W):
                    out.append((SUELO_W / 2, b[1]))
        out.append(b)
    return out


def bezier(a, c1, c2, b, n=60):
    out = []
    for i in range(n + 1):
        t = i / n
        k = ((1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3)
        out.append(tuple(sum(w * p[j] for w, p in zip(k, (a, c1, c2, b))) for j in (0, 1)))
    return out


def trazo(d, pts, color, ancho):
    p = [(x * SS, y * SS) for x, y in pts]
    if len(p) < 2:
        return
    d.line(p, fill=color, width=int(ancho * SS), joint="curve")
    r = ancho * SS / 2
    for x, y in (p[0], p[-1]):
        d.ellipse((x - r, y - r, x + r, y + r), fill=color)


def dibuja_linea(d, pts, color, estilo, ancho):
    """estilo: ida (continua) | vuelta (rayas con alma blanca) | opcional (puntos)."""
    n = largo(pts)
    if n < 1:
        return
    borde = (8, 5, 10, 255)
    if estilo == "ida":
        trazo(d, pts, borde, ancho + 6)
        trazo(d, pts, color + (255,), ancho)
    elif estilo == "vuelta":
        raya, hueco = ancho * 2.0, ancho * 1.35
        s = 0.0
        while s < n:
            t = trozo(pts, s, min(n, s + raya))
            trazo(d, t, borde, ancho + 6)
            trazo(d, t, color + (255,), ancho)
            trazo(d, t, (255, 255, 255, 255), ancho * 0.24)
            s += raya + hueco
    else:
        s = 0.0
        while s <= n:
            (x, y), _ = punto_en(pts, s)
            for r, c in ((ancho / 2 + 3, borde), (ancho / 2, color + (255,))):
                d.ellipse(((x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS), fill=c)
            s += ancho * 1.7


def flecha(d, p, u, color, tam):
    x, y = p
    nx, ny = -u[1], u[0]
    pts = [(x + u[0] * tam, y + u[1] * tam),
           (x - u[0] * tam * 0.75 + nx * tam * 0.9, y - u[1] * tam * 0.75 + ny * tam * 0.9),
           (x - u[0] * tam * 0.2, y - u[1] * tam * 0.2),
           (x - u[0] * tam * 0.75 - nx * tam * 0.9, y - u[1] * tam * 0.75 - ny * tam * 0.9)]
    q = [(a * SS, b * SS) for a, b in pts]
    d.polygon(q, fill=(255, 255, 255, 255))
    d.line(q + q[:1], fill=(8, 5, 10, 255), width=3 * SS, joint="curve")


# ------------------------------------------------------------------ modelo
class Campana:
    def __init__(self, resultado, ruta, fondo_dir):
        if ruta not in resultado["rutas"]:
            raise ValueError(f"el resultado no tiene la ruta '{ruta}' (hay: {', '.join(resultado['rutas'])})")
        self.res = resultado
        self.ruta_id = ruta
        self.ruta = resultado["rutas"][ruta]
        self.prop = resultado["propuesta"]
        self.pasos = self.ruta["pasos"]
        self.salas = {int(k): v for k, v in resultado["salas"].items()}
        mapa_id = self.prop.get("mapa", "mapa_c")
        fondo_dir = Path(fondo_dir)
        self.meta = json.loads((fondo_dir / f"{mapa_id}.json").read_text(encoding="utf-8"))
        self.pos = {int(k): v for k, v in self.meta["salas"].items()}
        self.escala = float(self.meta.get("escala", 1))
        img = Image.open(fondo_dir / f"{mapa_id}.jpg").convert("RGB")
        if self.escala != 1:  # se trabaja siempre a escala 1
            img = img.resize((round(img.width / self.escala), round(img.height / self.escala)), Image.LANCZOS)
            for s in self.pos.values():
                s["x0"], s["y0"] = round(s["x0"] / self.escala), round(s["y0"] / self.escala)
        gris = ImageEnhance.Color(img).enhance(0.45)
        atenuado = ImageEnhance.Brightness(gris).enhance(0.82)
        # el hueco entre salas conserva el color liso del fondo
        a = np.array(atenuado)
        liso = np.abs(np.array(img).astype(np.int16) - np.array(img.getpixel((2, 2)), np.int16)).max(2) < 7
        a[liso] = FONDO
        self.fondo = Image.fromarray(a)

        self.misiones = {m["id"]: dict(m) for m in self.prop["misiones"]}
        for m in self.ruta.get("misiones", []):
            self.misiones.setdefault(m["id"], {}).update(m)
        self.orden = [m["id"] for m in self.prop["misiones"] if any(p["mision"] == m["id"] for p in self.pasos)]
        for p in self.pasos:
            if p["mision"] not in self.orden:
                self.orden.append(p["mision"])
        self.num = {m: i + 1 for i, m in enumerate(self.orden)}
        self.color = {m: rgb(self.misiones[m].get("color", "#cccccc")) for m in self.orden}
        self.jefes = self.ruta.get("jefes", [])

        grafo = resultado.get("mapa") or {}
        self.puerta_cfg = {(int(a), d["destino"]): d for a, lista in grafo.get("puertas", {}).items() for d in lista}
        self.puertas = {k: d["lado"] for k, d in self.puerta_cfg.items()}
        self.atajos = grafo.get("atajos", [])

        self.novedades = []  # (n, nombre, mision, sala)
        vistas = set()
        for p in self.pasos:
            for nombre in p.get("novedades") or []:
                if nombre not in vistas:
                    vistas.add(nombre)
                    self.novedades.append((len(self.novedades) + 1, nombre, p["mision"], p["sala"]))

    def px(self, sala, x, y):
        s = self.pos[sala]
        return (s["x0"] + x, s["y0"] - y)

    def caja_sala(self, sala):
        s = self.pos[sala]
        alto = s["bloques"] * BLOQUE
        return (s["x0"] - MURO, s["y0"] - alto - MURO_FONDO, s["x0"] + SUELO_W + MURO, s["y0"])

    def nombre(self, sala):
        return self.salas[sala]["nombre"]

    def atajo_entre(self, a, b):
        for t in self.atajos:
            if {t["a"], t["b"]} == {a, b}:
                return t
        return None

    def union(self, prev, cur):
        """Polilínea en píxeles que une el final de un paso con el principio del siguiente (o None si es un salto)."""
        a, b = prev["sala"], cur["sala"]
        if a == b or not prev.get("puntos") or not cur.get("puntos"):
            return None, None
        p = self.px(a, *prev["puntos"][-1])
        q = self.px(b, *cur["puntos"][0])
        lado = self.puertas.get((a, b))
        atajo = self.atajo_entre(a, b)
        if lado is None and (b, a) not in self.puertas:
            if atajo is None:
                return None, None
            # el atajo salta una sala entera: arco por el lado derecho para no confundirse con el pasillo
            panza = SUELO_W * 0.95
            return bezier(p, (p[0] + panza, p[1] + (q[1] - p[1]) * 0.12), (q[0] + panza, q[1] - (q[1] - p[1]) * 0.12), q), "atajo"
        vertical = lado == "U" or self.puertas.get((b, a)) == "U"
        # Atajo unidireccional largo entre naves distintas (p.ej. 13->0): codo limpio por el borde lateral derecho
        if lado is not None and (b, a) not in self.puertas and not vertical and abs(self.salas[a]["nave"] - self.salas[b]["nave"]) >= 2:
            xm = max(s["x0"] for s in self.pos.values()) + SUELO_W + 40
            yb = self.pos[b]["y0"] + 32
            return [p, (xm, p[1]), (xm, yb), (q[0] - 32, yb), (q[0] - 32, q[1]), q], "puerta"
        if not vertical and abs(p[1] - q[1]) > 24:  # puertas desalineadas (9-11): codo en el hueco entre salas
            izq, der = (a, b) if self.pos[a]["x0"] < self.pos[b]["x0"] else (b, a)
            xm = (self.pos[izq]["x0"] + SUELO_W + self.pos[der]["x0"]) / 2
            return [p, (xm, p[1]), (xm, q[1]), q], "puerta"
        return [p, q], "puerta"

    def tiras(self, mision):
        """Cadenas continuas (estilo, polilínea, es_atajo) de una misión, en el orden en que se andan."""
        out = []
        prev = None
        actual = None
        for paso in self.pasos:
            if paso["mision"] != mision:
                prev = None
                continue
            estilo = paso["tramo"] if paso["tramo"] in ("vuelta", "opcional") else "ida"
            pts = [self.px(paso["sala"], *q) for q in por_pasillo(paso.get("puntos") or [])]
            union, tipo = self.union(prev, paso) if prev else (None, None)
            salto = prev is None or (union is None and prev["sala"] != paso["sala"])
            if salto or actual is None or actual[0] != estilo:
                if actual:
                    out.append(actual)
                actual = [estilo, [], []]
            if union:
                actual[1] += union
                if tipo == "atajo":
                    actual[2].append(union)
            actual[1] += pts
            prev = paso
        if actual:
            out.append(actual)
        return [(e, limpia(p), t) for e, p, t in out if len(limpia(p)) > 1]

    def cuentas(self, sala, misiones):
        """{mision: [enemigos normales, repoblados]} de lo que muere en la sala."""
        out = {}
        for p in self.pasos:
            if p["sala"] != sala or p["mision"] not in misiones:
                continue
            n = sum((p.get("enemigos") or {}).values())
            c = out.setdefault(p["mision"], [0.0, 0.0])
            c[1 if p.get("repoblada") else 0] += n
        return out

    def equipo_en(self, sala, misiones):
        """Lo que se pone en la sala, sin repetir entradas iguales (excluye entregas de campamento)."""
        out = {}
        for p in self.pasos:
            if p["sala"] == sala and p["mision"] in misiones:
                for r in p.get("equipa") or []:
                    if not r.get("es_entrega"):
                        out.setdefault((p["mision"],) + texto_reliquia(r), (p["mision"], r))
        return list(out.values())

    def entregas(self, misiones):
        """Premios de entrega al volver al campamento."""
        out = {}
        for p in self.pasos:
            if p["mision"] in misiones:
                for r in p.get("entregas") or []:
                    out.setdefault((p["mision"],) + texto_reliquia(r), (p["mision"], r))
        return list(out.values())


# ------------------------------------------------------------------ render
def texto_reliquia(r):
    escuela = ESCUELAS.get(r.get("escuela"), str(r.get("escuela", "")).capitalize())
    rareza = str(r.get("rareza_nombre") or "").lower()
    return f"{escuela} {rareza}".strip(), nombre_aura(r.get("aura"))


def carriles(c, misiones):
    """{(mision, estilo): desplazamiento}. El trazado se traslada (off, off): separa verticales y horizontales."""
    if len(misiones) == 1:
        m = misiones[0]
        return {(m, "ida"): -34, (m, "vuelta"): 34, (m, "opcional"): 74}, 18
    n = len(misiones)
    banda = min(40, 190 / n)
    out = {}
    for i, m in enumerate(misiones):
        centro = (i - (n - 1) / 2) * banda
        out[(m, "ida")] = centro - banda * 0.24
        out[(m, "vuelta")] = centro + banda * 0.24
        out[(m, "opcional")] = centro
    return out, 12


def dibuja_rutas(c, lienzo, misiones, origen, col):
    ox, oy = origen
    capa = Image.new("RGBA", (lienzo.width * SS, lienzo.height * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(capa)
    offs, ancho = carriles(c, misiones)
    lineas, atajos = [], []
    for m in misiones:
        for estilo, pts, saltos in c.tiras(m):
            o = offs[(m, estilo)]
            q = [(x + o + ox, y + o + oy) for x, y in pts]
            lineas.append((m, estilo, q))
            atajos += [(m, [(x + o + ox, y + o + oy) for x, y in s]) for s in saltos]
    # primero las idas y encima las vueltas y los desvíos, para que ninguna quede enterrada
    for m, estilo, pts in sorted(lineas, key=lambda t: {"ida": 0, "vuelta": 1, "opcional": 2}[t[1]]):
        dibuja_linea(d, pts, c.color[m], estilo, ancho)
        col_marca(col, pts, ancho)
    for m, estilo, pts in lineas:
        n = largo(pts)
        s = 150 + (c.num[m] * 67) % 190 + (110 if estilo == "vuelta" else 0)
        while s < n - 40:
            p, u = punto_en(pts, s)
            flecha(d, p, u, c.color[m], ancho * 1.25)
            s += 330
    capa = capa.resize(lienzo.size, Image.LANCZOS)
    lienzo.paste(capa, (0, 0), capa)

    # números de misión sobre sus líneas (evitando calaveras de jefes)
    dib = ImageDraw.Draw(lienzo, "RGBA")
    r = 27 if len(misiones) > 1 else 32
    puestos = []
    calaveras = [(ancla_jefe(c, j)[0] + ox, ancla_jefe(c, j)[1] + oy) for _, j in jefes_de(c, misiones)]
    for m, estilo, pts in lineas:
        n = largo(pts)
        cuantos = max(1, int(n // 900))
        for k in range(cuantos):
            base = n * (k + 0.5) / cuantos + (c.num[m] - 3) * 75 + (130 if estilo == "vuelta" else -40)
            for desvio in (0, 70, -70, 140, -140, 210, -210, 280, -280, 360, -360):
                s = base + desvio
                if not 20 <= s <= n - 20:
                    continue
                p, _ = punto_en(pts, s)
                if (all(math.dist(p, q) > 2 * r + 12 for q in puestos)
                        and all(math.dist(p, q) > r + 66 for q in calaveras)):
                    icono_numero(dib, p[0], p[1], r, c.color[m], c.num[m])
                    puestos.append(p)
                    col.reserva((p[0] - r, p[1] - r, p[0] + r, p[1] + r))
                    break
    return atajos


def col_marca(col, pts, ancho):
    n = largo(pts)
    s = 0.0
    while s <= n:
        (x, y), _ = punto_en(pts, s)
        col.marca(col.rutas, x - ancho / 2, y - ancho / 2, x + ancho / 2, y + ancho / 2)
        s += 6


def ficha_sala(c, sala, misiones, una_sola):
    cuentas = c.cuentas(sala, misiones)
    visitada = any(p["sala"] == sala and p["mision"] in misiones for p in c.pasos)
    if not visitada:
        opcional = sala in c.prop.get("opcionales", [])
        filas = [[p_texto(t, 36, GRIS)] for t in partir(c.nombre(sala), fuente(36), 300)]
        filas.append([p_texto("opcional" if opcional else "fuera de la ruta", 32, GRIS, False)])
        return Ficha(filas, borde=(70, 66, 76), grosor=2, relleno=(12, 10, 18, 190))
    filas = [[p_texto(t, 46)] for t in partir(c.nombre(sala), fuente(46), 340)]
    pildoras = []
    for m in misiones:
        normal, repo = cuentas.get(m, (0, 0))
        if round(normal) > 0:
            pildoras.append(p_pildora(c.num[m], c.color[m], round(normal)))
        if round(repo) > 0:
            pildoras.append(p_pildora(c.num[m], c.color[m], round(repo), repoblados=True))
    filas += en_filas(pildoras, 360)
    nuevas = [p_rombo(n) for n, _, m, s in c.novedades if s == sala and m in misiones]
    filas += en_filas(nuevas, 360)
    for m, r in c.equipo_en(sala, misiones):
        titulo, aura = texto_reliquia(r)
        color = RAREZA[max(0, min(4, int(r.get("rareza", 0))))]
        fila = [p_gema(color), p_texto(titulo, 34, color)]
        if not una_sola:
            fila.insert(0, p_numero(c.num[m], c.color[m], 20))
        filas.append(fila)
        if aura:
            filas.append([p_texto("   " + aura, 31, (214, 208, 198), False)])
    if sala == 12:
        for m in misiones:
            if c.misiones[m].get("modo") == "huida_terror" and any(
                    p["sala"] == sala and p["mision"] == m for p in c.pasos):
                et_modo, col_modo = _etiqueta_modo(c.misiones[m])
                if et_modo:
                    filas.append([p_chapa(et_modo, col_modo, 22)])
                    break
    return Ficha(filas)


def jefes_de(c, misiones):
    out = []
    for j in c.jefes:
        mision = j.get("mision")
        i = j.get("paso")
        if mision is None and i is not None:
            mision = next((p["mision"] for p in c.pasos if p["i"] == i), None)
        if mision in misiones:
            out.append((mision, j))
    return out


def ancla_jefe(c, j):
    sala = j["sala"]
    cfg = c.prop.get("jefes", {}).get(j["id"], {})
    nb = c.pos[sala]["bloques"]
    bloque = cfg.get("bloque")
    y = bloque * BLOQUE + 250 if bloque is not None else nb * BLOQUE - 110
    return c.px(sala, SUELO_W / 2, y)


def cerraduras_de(c, misiones):
    """Puertas con llave que toca (o ve) la vista: (de, a, [misiones que dan las llaves], [objetos sin misión])."""
    salas = {p["sala"] for p in c.pasos if p["mision"] in misiones}
    out = []
    for k in c.prop.get("cerraduras", []):
        a, b = k["de"], k["a"]
        if a not in c.pos or b not in c.pos:
            continue
        if len(misiones) == 1 and not (a in salas and b in salas):
            continue
        dan, sueltos = [], []
        for objeto in k.get("pide", []):
            quien = next((m for m in c.orden if objeto in c.misiones[m].get("da", [])), None)
            if quien:
                dan.append(quien)
            else:
                sueltos.append(objeto.replace("_", " "))
        out.append((a, b, dan, sueltos))
    return out


def punto_puerta(c, a, b):
    sa, sb = c.pos[a], c.pos[b]
    if c.puertas.get((a, b)) == "U":
        arriba_a = sa["y0"] - sa["bloques"] * BLOQUE
        return (sa["x0"] + SUELO_W / 2, (arriba_a + sb["y0"]) / 2)
    pantalla = c.puerta_cfg.get((a, b), {}).get("pantalla", 1)
    cy = ((pantalla - 1) // 2 + 1) * BLOQUE - 96 - 128
    x = sa["x0"] + (SUELO_W + 20 if sb["x0"] > sa["x0"] else -20)
    return (x, sa["y0"] - cy)


def coloca_y_pinta(col, dib, pendientes):
    """pendientes: [(ancla, ficha, color_guia[, sala])] ya en coordenadas del lienzo. Guías primero, fichas encima."""
    puestas = []
    for ancla, ficha, guia, *sala in pendientes:
        (x, y), ancla, fin = col.coloca(ancla, ficha.w, ficha.h, sala[0] if sala else None)
        puestas.append((ancla, fin, ficha, guia, x, y))
    for ancla, fin, ficha, guia, x, y in puestas:
        if math.dist(ancla, fin) > 14:
            dib.line((ancla, fin), fill=(0, 0, 0, 220), width=9)
            dib.line((ancla, fin), fill=guia, width=4)
        if math.dist(ancla, fin) > 14:
            dib.ellipse((ancla[0] - 9, ancla[1] - 9, ancla[0] + 9, ancla[1] + 9), fill=guia, outline=(0, 0, 0), width=3)
    for ancla, fin, ficha, guia, x, y in puestas:
        ficha.pinta(dib, x, y)


def pinta_mapa(c, misiones, vista, salas_ficha, margen):
    """vista = (x0, y0, x1, y1) en píxeles del fondo (puede salirse); margen = relleno extra a los lados."""
    x0, y0, x1, y1 = vista
    x0, x1 = x0 - margen, x1 + margen
    w, h = int(x1 - x0), int(y1 - y0)
    lienzo = Image.new("RGB", (w, h), FONDO)
    lienzo.paste(c.fondo, (int(-x0), int(-y0)))
    origen = (-x0, -y0)
    col = Colocador(w, h)

    def L(p):
        return (p[0] + origen[0], p[1] + origen[1])

    for s in c.pos:
        bx0, by0, bx1, by1 = c.caja_sala(s)
        (ax, ay), (bx, by) = L((bx0, by0)), L((bx1, by1))
        col.marca(col.salas, ax, ay, bx, by)
        col.cajas_sala[s] = (ax, ay, bx, by)

    atajos = dibuja_rutas(c, lienzo, misiones, origen, col)
    dib = ImageDraw.Draw(lienzo, "RGBA")
    una = len(misiones) == 1

    # candados sobre la propia puerta, con los números de las misiones que dan las llaves
    for a, b, dan, sueltos in cerraduras_de(c, misiones):
        cx, cy = L(punto_puerta(c, a, b))
        piezas = [p_candado()] + [p_numero(c.num[m], c.color[m], 22) for m in dan]
        piezas += [p_texto(t, 30, ORO) for t in sueltos]
        ficha = Ficha([piezas], borde=ORO, grosor=4)
        fx, fy = int(cx - ficha.w / 2), int(cy - ficha.h / 2)
        fx = max(4, min(w - ficha.w - 4, fx))
        for dy in (0, -50, 50, -100, 100, -160, 160, -220, 220):
            caja = (fx, fy + dy, fx + ficha.w, fy + dy + ficha.h)
            if not any(caja[0] < o[2] and caja[2] > o[0] and caja[1] < o[3] and caja[3] > o[1] for o in col.ocupado):
                fy += dy
                break
        ficha.pinta(dib, fx, fy)
        col.reserva((fx, fy, fx + ficha.w, fy + ficha.h))

    # bolsillos opcionales "pasada la puerta": estrella dorada + micro-etiqueta en el bloque
    for b in c.prop.get("bolsillos", []):
        if b.get("mision") not in misiones or b.get("sala") not in c.pos:
            continue
        p = L(c.px(b["sala"], SUELO_W / 2, b["bloque"] * BLOQUE + 192))
        r_star = 24
        dib.ellipse((p[0] - r_star - 6, p[1] - r_star - 6, p[0] + r_star + 6, p[1] + r_star + 6),
                    fill=(18, 14, 24, 210), outline=ORO, width=3)
        icono_estrella(dib, p[0], p[1], r_star, fill=ORO)
        col.reserva((p[0] - r_star - 6, p[1] - r_star - 6, p[0] + r_star + 6, p[1] + r_star + 6))
        rar_txt = str(b.get("rareza", "RARA")).upper()
        rar_col = RAREZA[3] if "ÉPIC" in rar_txt or "EPIC" in rar_txt else RAREZA[2]
        et_ficha = Ficha([[p_estrella(11, ORO), p_texto(rar_txt, 22, rar_col)]],
                         borde=ORO, grosor=2, relleno=(12, 10, 18, 225))
        ex = int(max(4, min(w - et_ficha.w - 4, p[0] - et_ficha.w / 2)))
        ey = int(p[1] + r_star + 8)
        for dy in (0, -r_star * 2 - et_ficha.h - 16, 40, -100):
            caja = (ex, ey + dy, ex + et_ficha.w, ey + dy + et_ficha.h)
            if not any(caja[0] < o[2] and caja[2] > o[0] and caja[1] < o[3] and caja[3] > o[1] for o in col.ocupado):
                ey += dy
                break
        et_ficha.pinta(dib, ex, ey)
        col.reserva((ex, ey, ex + et_ficha.w, ey + et_ficha.h))

    pendientes = []
    offs, _ = carriles(c, misiones)
    # jefes: calavera grande en su sitio y ficha propia
    jefes = jefes_de(c, misiones)
    for m, j in jefes:
        p = L(ancla_jefe(c, j))
        r = 52
        dib.ellipse((p[0] - r - 8, p[1] - r - 8, p[0] + r + 8, p[1] + r + 8), outline=c.color[m], width=10)
        icono_calavera(dib, p[0], p[1], r)
        col.reserva((p[0] - r - 8, p[1] - r - 8, p[0] + r + 8, p[1] + r + 8))
    for m, j in jefes:
        p = L(ancla_jefe(c, j))
        filas = [[p_numero(c.num[m], c.color[m], 24), p_texto("JEFE", 40, ROJO)]]
        filas += [[p_texto(t, 50)] for t in partir(j.get("nombre", j["id"]), fuente(50), 420)]
        filas.append([p_texto(f"llegas a nivel {j.get('nivel', '?')}", 42, ORO)])
        if j.get("estado"):
            est = j["estado"]
            col_est = (140, 235, 160) if "ROM" in est else ((255, 210, 110) if "RAMA" in est else (255, 145, 145))
            filas.append([p_texto(f"[{est}]", 32, col_est)])
        if j.get("suelta"):
            filas.append([p_texto(f"suelta: {j['suelta']}", 32, (210, 230, 255), False)])
        pendientes.append(((p[0] + (52 if p[0] < w / 2 else -52), p[1]), Ficha(filas, borde=ROJO, grosor=7), ROJO))

    # campamento: dónde se duerme y con qué nivel se queda el héroe
    camp = c.prop.get("campamento", {"sala": 0, "x": SUELO_W / 2, "y": 24})
    # sin vuelta no se llega a dormir (la campaña acaba en la sala del jefe)
    dormir = [m for m in c.ruta.get("misiones", []) if m["id"] in misiones and m.get("nivel_al_dormir") is not None
              and c.misiones[m["id"]].get("vuelta") != []]
    if dormir and any(p["sala"] == camp["sala"] and p["mision"] in misiones for p in c.pasos):
        p = L(c.px(camp["sala"], camp["x"], camp["y"]))
        filas = [[p_texto("CAMPAMENTO", 40, ORO)], [p_texto("al dormir, nivel:", 34, BLANCO, False)]]
        piezas = []
        for m in dormir:
            n = p_texto(str(m["nivel_al_dormir"]), 44)
            num = p_numero(c.num[m["id"]], c.color[m["id"]], 22)
            par = Pieza(num.w + 8 + n.w + 14, max(num.h, n.h),
                        lambda d, x, y, a=num, b=n: (a.pinta(d, x, y), b.pinta(d, x + a.w + 8, y)))
            piezas.append(par)
        filas += en_filas(piezas, 340)
        for m_id, r in c.entregas(misiones):
            titulo, aura = texto_reliquia(r)
            col_r = RAREZA[max(0, min(4, int(r.get("rareza", 0))))]
            nom_aura = aura.replace("aura: ", "") if aura else titulo
            filas.append([p_numero(c.num[m_id], c.color[m_id], 18), p_gema(col_r, 14),
                          p_texto(nom_aura, 28, col_r)])
        pendientes.append((p, Ficha(filas, borde=ORO, grosor=5), ORO))
        dib.polygon([(p[0], p[1] - 46), (p[0] + 44, p[1] + 20), (p[0] - 44, p[1] + 20)], fill=ORO, outline=(20, 10, 0))
        dib.polygon([(p[0], p[1] - 8), (p[0] + 15, p[1] + 20), (p[0] - 15, p[1] + 20)], fill=(40, 22, 8))
        col.reserva((p[0] - 46, p[1] - 48, p[0] + 46, p[1] + 22))

    # salidas por altar (la misión no empieza en la sala del campamento)
    altares = {}
    for m in misiones:
        primero = next((p for p in c.pasos if p["mision"] == m), None)
        if primero and primero["sala"] != camp["sala"] and primero.get("puntos"):
            altares.setdefault(primero["sala"], []).append(m)
    for sala, lista in altares.items():
        primero = next(p for p in c.pasos if p["mision"] == lista[0])
        p = L(c.px(sala, *primero["puntos"][0]))
        o = offs[(lista[0], "ida")]
        filas = [[p_texto("SALIDA POR ALTAR", 32, (170, 225, 255))],
                 [p_numero(c.num[m], c.color[m], 22) for m in lista]]
        pendientes.append(((p[0] + o, p[1] + o), Ficha(filas, borde=(170, 225, 255), grosor=4), (170, 225, 255)))

    # altares configurados (p. ej. Altar Nave 4 junto a la Cripta para reintentos de M6)
    for sala_str, pos in (c.prop.get("altares_pos") or {}).items():
        sala_alt = int(sala_str)
        if (sala_alt in c.pos and sala_alt not in altares
                and any(p["sala"] == sala_alt and p["mision"] in misiones for p in c.pasos)):
            p = L(c.px(sala_alt, pos[0], pos[1]))
            dib.ellipse((p[0] - 12, p[1] - 12, p[0] + 12, p[1] + 12),
                        fill=(170, 225, 255), outline=(12, 10, 18), width=3)
            col.reserva((p[0] - 14, p[1] - 14, p[0] + 14, p[1] + 14))
            filas = [[p_texto("ALTAR NAVE 4", 28, (170, 225, 255))],
                     [p_texto("(reintento M6)", 24, BLANCO, False)]]
            pendientes.append((p, Ficha(filas, borde=(170, 225, 255), grosor=3), (170, 225, 255)))

    # atajo
    vistos = set()
    for m, arco in atajos:
        if "atajo" in vistos:
            break
        vistos.add("atajo")
        p = punto_en(arco, largo(arco) * 0.5)[0]
        filas = [[p_texto("ATAJO", 38, (150, 240, 170))],
                 [p_texto("se abre en la", 30, BLANCO, False), p_numero(c.num[abre_atajo(c, m)], c.color[abre_atajo(c, m)], 20)]]
        pendientes.append((p, Ficha(filas, borde=(150, 240, 170), grosor=4), (150, 240, 170)))

    for sala in salas_ficha:
        bx0, by0, bx1, by1 = c.caja_sala(sala)
        visitada = any(p["sala"] == sala and p["mision"] in misiones for p in c.pasos)
        ancla = L(((bx0 + bx1) / 2, (by0 + by1) / 2))
        guia = (225, 220, 205) if visitada else (110, 105, 112)
        pendientes.append((ancla, ficha_sala(c, sala, misiones, una), guia, sala))
    coloca_y_pinta(col, dib, pendientes)
    return lienzo


def abre_atajo(c, defecto):
    return next((m for m in c.orden if c.misiones[m].get("abre_atajos")), defecto)


# ------------------------------------------------------------------ cabecera y pie
def muestra_linea(estilo, color, w=150, ancho=14):
    def pinta(d, x, y):
        capa = Image.new("RGBA", ((w + 20) * SS, 60 * SS), (0, 0, 0, 0))
        dc = ImageDraw.Draw(capa)
        dibuja_linea(dc, [(10, 30), (10 + w, 30)], color, estilo, ancho)
        if estilo != "opcional":
            flecha(dc, (10 + w * 0.68, 30), (1, 0), color, ancho * 1.25)
        capa = capa.resize((w + 20, 60), Image.LANCZOS)
        d._image.paste(capa, (int(x - 10), int(y - 30)), capa)
    return Pieza(w, 44, pinta)


def bloque_texto(ancho, filas, pad=30, sep=14):
    """filas: lista de listas de Pieza, o None = separador. Devuelve la imagen del bloque."""
    altos = [18 if f is None else max(p.h for p in f) for f in filas]
    img = Image.new("RGB", (ancho, sum(altos) + sep * (len(filas) - 1) + 2 * pad), (24, 19, 30))
    d = ImageDraw.Draw(img, "RGBA")
    y = pad
    for f, alto in zip(filas, altos):
        if f is None:
            d.line((pad, y + 9, ancho - pad, y + 9), fill=(90, 80, 100), width=3)
        else:
            x = pad
            for p in f:
                p.pinta(d, x, y + alto / 2)
                x += p.w + 16
        y += alto + sep
    return img


def leyenda(c, misiones, ancho, k):
    """k = tamaño base de letra."""
    ejemplo = c.color[misiones[0]] if len(misiones) == 1 else (200, 196, 188)
    items = [
        [muestra_linea("ida", ejemplo), p_texto("ida", k)],
        [muestra_linea("vuelta", ejemplo), p_texto("vuelta", k)],
    ]
    if any(p["tramo"] == "opcional" and p["mision"] in misiones for p in c.pasos):
        items.append([muestra_linea("opcional", ejemplo), p_texto("desvío opcional", k)])
    mu = misiones[0]
    suyos = [p for p in c.pasos if p["mision"] in misiones]
    items.append([p_pildora(c.num[mu], c.color[mu], 20, tam=k - 4), p_texto("enemigos que matas", k)])
    if any(p.get("repoblada") and p.get("enemigos") for p in suyos):
        items.append([p_pildora(c.num[mu], c.color[mu], 20, True, tam=k - 4), p_texto("repoblados: matas otra vez", k)])
    if any(m in misiones for _, _, m, _ in c.novedades):
        items.append([p_rombo(1), p_texto("novedad (lista abajo)", k)])
    if any(p.get("equipa") for p in suyos):
        items.append([p_gema(RAREZA[2]), p_texto("botín que te pones", k)])
    if jefes_de(c, misiones):
        items.append([p_calavera(30), p_texto("jefe", k)])
    if cerraduras_de(c, misiones):
        items.append([p_candado(), p_texto("puerta cerrada: la abren", k)])
    if any(b.get("mision") in misiones for b in c.prop.get("bolsillos", [])):
        txt_b = ("bolsillo opcional (no cierra salida)"
                 if (c.prop.get("rejas_cierre") or {}).get("bolsillos_excluidos")
                 else "bolsillo opcional (pasada la puerta)")
        items.append([p_estrella(16), p_texto(txt_b, k)])
    # dos columnas si caben
    filas = []
    mitad = ancho // 2
    i = 0
    while i < len(items):
        a = items[i]
        wa = sum(p.w for p in a) + 16 * (len(a) - 1)
        if i + 1 < len(items):
            b = items[i + 1]
            wb = sum(p.w for p in b) + 16 * (len(b) - 1)
            if wa <= mitad - 50 and wb <= ancho - mitad - 30:
                filas.append(a + [Pieza(max(0, mitad - 30 - wa - 32), 1, lambda *x: None)] + b)
                i += 2
                continue
        filas.append(a)
        i += 1
    if any(dan_llaves for _, _, dan_llaves, _ in cerraduras_de(c, misiones)):
        filas.append([p_texto("junto al candado van las misiones que dan las llaves", k - 6, GRIS, False)])
    return filas


def lista_novedades(c, misiones, ancho, k):
    entradas = []
    for n, nombre, m, sala in c.novedades:
        if m not in misiones:
            continue
        entradas.append([p_rombo(n), p_numero(c.num[m], c.color[m], 22), p_texto(nombre, k)])
    if not entradas:
        return []
    columnas = 2 if all(sum(p.w for p in e) + 32 < ancho // 2 - 40 for e in entradas) else 1
    filas = [[p_texto("NOVEDADES (rombo · misión en que llega)", k, ORO)]]
    if columnas == 1:
        return filas + entradas
    alto = (len(entradas) + 1) // 2
    for i in range(alto):
        a = entradas[i]
        fila = list(a)
        if i + alto < len(entradas):
            wa = sum(p.w for p in a) + 16 * (len(a) - 1)
            fila.append(Pieza(max(0, ancho // 2 - 30 - wa - 32), 1, lambda *x: None))
            fila += entradas[i + alto]
        filas.append(fila)
    return filas


def apila(imagenes):
    w = max(i.width for i in imagenes)
    out = Image.new("RGB", (w, sum(i.height for i in imagenes)), FONDO)
    y = 0
    for i in imagenes:
        out.paste(i, (0, y))
        y += i.height
    return out


def completo(c):
    margen = 190
    cuerpo = pinta_mapa(c, c.orden, (0, -110, c.fondo.width, c.fondo.height + 110), sorted(c.pos), margen)
    w = cuerpo.width
    k = 46
    titulo = "Recorrido completo (con opcionales)" if c.ruta_id == "completa" else "Recorrido obligatorio"
    filas = [[p_texto(titulo, 70, ORO)]]
    filas += [[p_texto(t, 44, GRIS, False)] for t in partir(c.prop.get("nombre", ""), fuente(44, False), w - 60)]
    for m in c.orden:
        fila_m = [p_numero(c.num[m], c.color[m], 32), p_texto(c.misiones[m].get("nombre", m), 54, c.color[m])]
        et_modo, col_modo = _etiqueta_modo(c.misiones[m])
        if et_modo:
            fila_m.append(p_chapa(et_modo, col_modo, 30))
        filas.append(fila_m)
    filas.append(None)
    filas += leyenda(c, c.orden, w - 60, k)
    partes = [bloque_texto(w, filas), cuerpo]
    nov = lista_novedades(c, c.orden, w - 60, k)
    if nov:
        partes.append(bloque_texto(w, nov))
    return apila(partes)


def de_mision(c, m):
    salas = sorted({p["sala"] for p in c.pasos if p["mision"] == m})
    cajas = [c.caja_sala(s) for s in salas]
    x0, y0 = min(b[0] for b in cajas), min(b[1] for b in cajas)
    x1, y1 = max(b[2] for b in cajas), max(b[3] for b in cajas)
    # sitio a los lados para las fichas
    minimo = 1120
    falta = max(0, minimo - (x1 - x0 + 2 * 250))
    x1_vista = max(x1 + 250 + falta / 2, max(max(q[0] for q in pts) + 64 for _, pts, _ in c.tiras(m)) if c.tiras(m) else x1)
    vista = (x0 - 250 - falta / 2, y0 - 90, x1_vista, y1 + 90)
    cuerpo = pinta_mapa(c, [m], vista, salas, 0)
    w = cuerpo.width
    info = c.misiones[m]
    fila_cab = [p_numero(c.num[m], c.color[m], 38), p_texto(info.get("nombre", m), 62, c.color[m])]
    et_modo, col_modo = _etiqueta_modo(info)
    filas = [fila_cab]
    if et_modo:
        filas.append([p_chapa(et_modo, col_modo, 34)])
    datos = []
    if info.get("nivel_al_dormir") is not None and info.get("vuelta") != []:
        datos.append(f"al dormir: nivel {info['nivel_al_dormir']}")
    total = sum(sum((p.get("enemigos") or {}).values()) for p in c.pasos if p["mision"] == m)
    datos.append(f"{round(total)} enemigos")
    filas.append([p_texto(" · ".join(datos), 42)])
    filas.append(None)
    filas += leyenda(c, [m], w - 60, 38)
    partes = [bloque_texto(w, filas, sep=10), cuerpo]
    nov = lista_novedades(c, [m], w - 60, 40)
    if nov:
        partes.append(bloque_texto(w, nov))
    return apila(partes)


def pintar(resultado, ruta="principal", fondo_dir=AQUI / "fondos"):
    c = Campana(resultado, ruta, fondo_dir)
    return {"completo": completo(c), "misiones": {m: de_mision(c, m) for m in c.orden}}


def main():
    ap = argparse.ArgumentParser(description="Pinta el recorrido de la campaña sobre el póster del mapa.")
    ap.add_argument("resultado", type=Path)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--ruta", default="principal", choices=("principal", "completa"))
    ap.add_argument("--fondos", type=Path, default=AQUI / "fondos")
    a = ap.parse_args()
    res = json.loads(a.resultado.read_text(encoding="utf-8"))
    imgs = pintar(res, a.ruta, a.fondos)
    a.out.mkdir(parents=True, exist_ok=True)
    salidas = [(f"mapa_{a.ruta}.png", imgs["completo"])]
    salidas += [(f"mapa_{a.ruta}_{m}.png", i) for m, i in imgs["misiones"].items()]
    for nombre, img in salidas:
        img.save(a.out / nombre)
        print(f"{img.width}x{img.height} -> {(a.out / nombre).resolve()}")


if __name__ == "__main__":
    main()
