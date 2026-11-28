"""Sala 14: Galeria de la Monjarana. Composicion de props del poster v3 (la lee poster_arpg_v3.py).
AMB: juego de luz de la sala ("techo" salvo los claustros, que usan dia/noche). LUZ: tono e intensidad preliminares (no tocar:
la luz se cierra sala a sala despues). DROP: piezas de la composicion de v2 (gen_ambientes_arpg.py) que se quitan.
ADD: (pieza, k, x, y) con x, y locales del bloque k (0 = tramo de entrada); pieza «nombre~» = la misma en espejo.
EXTRA: piezas que pueden ir sobre los pasos reservados (fuentes de luz dibujadas)."""
AMB = "techo"
LUZ = dict(L=0.34, tint=(0.7, 0.92, 0.66))   # verde enfermizo
LUZ_TIPOS = ("ojo", "parroco", "bebe")   # los suelta la escena de Sor Leonor (encounters_act1.c), no estan en GRUPOS: su clip va con la luz de la sala
DROP = ['santo', 'santo_der', 'columna_entera']


# Salon de estatuas: santos en hilera regular contra los dos muros, columna entre ellos; el nido de la Monjarana al fondo (k1):
# capullos cada vez mas apretados, colgados del techo del fondo y apoyados en los muros.
def _galeria():
    out = []
    for y in (8, 72, 136, 264, 328):              # k0: hilera de santos pegada a los dos muros (la izquierda libre en la puerta)
        out += [("santo", 0, 4, y), ("santo_der", 0, 164, y)]
    out += [("santo_der", 0, 164, 200)]
    for y in (0, 238, 302):                        # k1: mismos santos de cada lado, fuera de las filas de enemigos
        if y:                                      # arriba a la izquierda esta la Super Monja (su capa pisaba el pedestal)
            out += [("santo", 1, 4, y)]
        out += [("santo_der", 1, 164, y)]
    out += [("columna_entera", 0, 56, 0), ("columna_entera", 0, 128, 0),   # la columna derecha de la pareja del fondo se corre 16 px: el carril central (donde llega el heroe) pasa de ~13 a ~29 px
            ("columna_entera", 0, 56, 264), ("columna_entera", 0, 112, 264)]
    # nido de la Monjarana: capullos apretados al fondo y mas sueltos hacia la entrada
    out += [("capullo", 1, x, 0) for x in (48, 80, 112)]
    out += [("capullo", 1, 148, 236), ("capullo", 1, 148, 300)]   # fila sur del nido: antes 5 capullos (52, 84, 116 / 68, 100) tapaban el centro y solo quedaba un paso estrecho a la derecha; ahora dos, pegados a la derecha, y el carril central (donde llega el heroe) queda libre hasta las monjas
    out += [("capullo", 1, 56, 60), ("capullo", 1, 112, 60)]
    out += [("capullo", 0, 16, 150)]   # antes (80, 150) y (56, 140): estaban en el carril central del pie y dejaban un solo paso estrecho; ahora uno, pegado al muro izquierdo
    out += [("huesos_monton", 1, 88, 180)]   # la pila de calaveras que estaba en el carril central del pie (k0, 90, 200) se quito: dejaba solo un paso estrecho al lado de la columna
    return out


ADD = _galeria()


# Monjarana (especial en k1; k0 es el pasillo de entrada, sin enemigos): G_MONJARANA = 1 Super Monja, 4 Monjas, 4 Monaguillos
# Un solo grupo: todo despierta junto.
GRUPOS = [
    {"nombre": "La monjarana", "formacion": "emboscada", "k": 1,   # la Super Monja duerme tras el capullo central del nido; pista: el capullo vibra y su sombra es de mas
     "miembros": [("smonja", 95, 44, "escondido"),                                    # tapada entera por el capullo central (x 82..109, y 4..55)
                  ("monja", 38, 112, "reza"), ("monja", 99, 108, "reza"), ("monja", 158, 118, "reza"), ("monja", 66, 142, "reza"),   # la corte poseida reza en torno al nido
                  ("monaguillo", 30, 178, "vaiven"), ("monaguillo", 152, 182, "vaiven"),
                  ("monaguillo", 71, 285, "escondido"), ("monaguillo", 137, 288, "escondido")],   # emboscada: tapados por los capullos de la fila sur; pista, un capullo se mueve
     "ruta": None},
]
