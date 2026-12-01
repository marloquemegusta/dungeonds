"""Sala 5: Galeria del secreto. Composicion de props del poster v3 (la lee poster_arpg_v3.py).
AMB: juego de luz de la sala ("techo" salvo los claustros, que usan dia/noche). LUZ: tono e intensidad preliminares (no tocar:
la luz se cierra sala a sala despues). DROP: piezas de la composicion de v2 (gen_ambientes_arpg.py) que se quitan.
ADD: (pieza, k, x, y) con x, y locales del bloque k (0 = tramo de entrada); pieza «nombre~» = la misma en espejo.
EXTRA: piezas que pueden ir sobre los pasos reservados (fuentes de luz dibujadas)."""
AMB = "techo"
LUZ = dict(L=0.42, tint=(0.92, 0.88, 0.8))   # polvo
DROP = ['santo_der', 'columna_entera', 'santo', 'columna', 'alambre', 'sacos', 'sacos_b', 'banco_roto']
ADD = [
    ('capullo', 0, 4, 248),
    ('capullo', 0, 44, 248),
    ('sacos', 0, 0, 308),
    ('sacos_b', 0, 64, 312),
    ('cepo', 0, 164, 290),
    ('capullo', 0, 0, 0),
    ('sacos_remate', 0, 144, 352),
    ('sacos_b', 0, 0, 352),
    ('columna_entera', 0, 72, 104),
    ('columna_entera', 0, 128, 160),
]


# La puerta (izquierda) es la entrada: el heroe llega en (20, 178); el cofre esta al fondo (x 90..125, y 66..89), reservado x 72..136, y 44..100.
# M1 El Tribunal del Claustro (DESIGN.md 7): el juego lo coloca desde encounters_act1.c (G_TRIBUNAL, tribunal_post()), no desde aqui; esta lista
# solo lo documenta con los mismos puestos. Vanguardia entre la puerta y las columnas; retaguardia tras ellas (pies x 75..107, y 208..224 y
# x 131..163, y 260..276), de modo que desde la puerta las columnas cortan la linea de vision y la sentencia de los 2 Ojos traseros.
GRUPOS = [
    {"nombre": "El Tribunal del Claustro", "formacion": "escalonada", "k": 0,
     "miembros": [("ojo", 76, 128, "barre"), ("monaguillo", 68, 158, "vaiven"), ("monaguillo", 70, 196, "vaiven"), ("monja", 52, 110, "reza"),
                  ("ojo", 180, 262, "barre"), ("ojo", 184, 294, "barre"), ("monja", 196, 258, "reza")],
     "ruta": None},
]
