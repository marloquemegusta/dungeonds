#!/usr/bin/env python3
"""Recorrido perfecto de una propuesta de campana: XP, nivel, botin y tiempo andado en limpio.

Formato de entrada y salida: CONTRATO.md. Reglas de poblacion "peldano", jefe con "bloque",
"premio_entrega", "premios_fijos" y momentos de novedad: ver las funciones de abajo.
"""
import argparse
import collections
import json
import math
import random
import sys
from pathlib import Path

import datos

AQUI = Path(__file__).resolve().parent
SEMILLAS = 200
FACTOR_ANDAR = 1.15
CRUCE_PX = 40          # cruzar el hueco entre salas (o usar un atajo)
ESCUELAS = {"rayo": "Rayo", "ejecucion": "Ejecución", "pecho": "Pecho", "glifo": "Glifo"}
RAREZA_ES = ("Común", "Poco común", "Rara", "Épica", "Legendaria")
EQUIPO_CLAVES = ("rayo_dano_pct", "rayo_carga_pct", "ejec_dano_pct", "vida_extra", "mana_extra", "regen_pct")
ESPECIALES = ("PARROQUIA", "MISA", "MONJARANA", "CRIPTA")


class ErrorRuta(Exception):
    pass


# ------------------------------------------------------------------ propuesta y mapa
def cargar_propuesta(ruta):
    ruta = Path(ruta)
    try:
        p = json.loads(ruta.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise ErrorRuta(f"No he podido leer la propuesta {ruta}: {e}") from e
    if "hereda" in p:
        base = cargar_propuesta(ruta.parent / (p["hereda"] + ".json"))
        base.update({k: v for k, v in p.items() if k != "hereda"})
        p = base
    return p


def cargar_mapa(p, mundo):
    nombre = p.get("mapa") or "rom"
    if nombre == "rom":
        return {"nombre": "rom", "puertas": {str(i): s["puertas"] for i, s in enumerate(mundo.salas)}, "atajos": []}
    f = AQUI / "mapas" / (nombre + ".json")
    if not f.is_file():
        raise ErrorRuta(f"No existe el mapa {f}")
    m = json.loads(f.read_text(encoding="utf-8"))
    m.setdefault("atajos", [])
    for k, puertas in m["puertas"].items():
        for d in [{"destino": int(k)}] + puertas:
            if not 0 <= d["destino"] < len(mundo.salas):
                raise ErrorRuta(f"El mapa {nombre} nombra la sala {d['destino']} y en las fuentes hay "
                                f"{len(mundo.salas)} salas")
    return m


class Geometria:
    def __init__(self, mapa, mundo):
        self.mapa, self.mundo = mapa, mundo

    def puertas(self, i):
        return self.mapa["puertas"].get(str(i), [])

    def puerta(self, a, b):
        return next((d for d in self.puertas(a) if d["destino"] == b), None)

    def hay_puerta(self, a, b):
        return bool(self.puerta(a, b) or self.mundo.salas[a].get("bajada") == b + 1)

    def vecinas(self, a):
        return [b for b in range(len(self.mundo.salas)) if b != a and self.hay_puerta(a, b)]

    def pos_puerta(self, i, d):
        alto = self.mundo.salas[i]["bloques"] * 384
        if d["lado"] == "U":
            return (104, alto)
        return (0 if d["lado"] == "L" else 208, ((d["pantalla"] - 1) // 2 + 1) * 384 - 96 - 128)

    def extremo(self, a, b):
        """Punto de `a` por el que se pasa a/desde `b`."""
        d = self.puerta(a, b)
        if d:
            return self.pos_puerta(a, d)
        d = self.puerta(b, a)          # puerta declarada solo en la otra sala
        if d:
            if d["lado"] == "U":
                return (104, 0)
            x, y = self.pos_puerta(b, d)
            return (208 - x, min(y, self.mundo.salas[a]["bloques"] * 384))
        if self.mundo.salas[a].get("bajada") == b + 1:
            return (104, 0)
        return (104, self.mundo.salas[a]["bloques"] * 384)

    def atajo(self, a, b, abiertos):
        for t in abiertos:
            if (t["a"], t["b"]) == (a, b):
                return tuple(t["pos_a"]), tuple(t["pos_b"])
            if (t["b"], t["a"]) == (a, b):
                return tuple(t["pos_b"]), tuple(t["pos_a"])
        return None

    def paso(self, a, b, abiertos):
        """(salida en a, entrada en b, es_atajo) o None."""
        if self.hay_puerta(a, b):
            return self.extremo(a, b), self.extremo(b, a), False
        t = self.atajo(a, b, abiertos)
        return (t[0], t[1], True) if t else None

    def rincon(self, i):
        """Rincon lejano de un fondo de saco."""
        puertas = self.puertas(i)
        lado = puertas[0]["lado"] if puertas else "R"
        return (188 if lado == "L" else 20, self.mundo.salas[i]["bloques"] * 384 - 60)


def largo(puntos):
    return sum(math.dist(a, b) for a, b in zip(puntos, puntos[1:]))


# ------------------------------------------------------------------ experiencia
def coste_nivel(curva, c, nivel):
    if curva["tipo"] == "rom":
        t = c["curva_rom"]
        return t[min(nivel - 1, len(t) - 1)]
    if curva["tipo"] == "geometrica":
        return curva["primero"] * curva["factor"] ** (nivel - 1)
    raise ErrorRuta(f"Curva desconocida: {curva['tipo']}")


def nivel_de(curva, c, xp):
    nivel, resto = 1, xp + 1e-6
    while nivel < 99 and resto >= coste_nivel(curva, c, nivel):
        resto -= coste_nivel(curva, c, nivel)
        nivel += 1
    return nivel


def _rareza_idx(val):
    if isinstance(val, int):
        return max(0, min(4, val))
    s = str(val or "").strip().lower()
    mapa = {"comun": 0, "común": 0, "poco comun": 1, "poco común": 1, "rara": 2, "epica": 3, "épica": 3, "legendaria": 4}
    if s in mapa:
        return mapa[s]
    for i, nombre in enumerate(RAREZA_ES):
        if nombre.lower() == s:
            return i
    return 2


# ------------------------------------------------------------------ reliquias
AURAS = {"LANZA": "Lanza de Longinos", "LLAMA_VOTIVA": "Llama Votiva", "CIRIO_ROTO": "Cirio roto", "VIA_CRUCIS": "Vía Crucis",
         "REDIL": "Redil", "JUICIO": "Juicio", "ZARZA": "Zarza Ardiente",
         "ABSOLUCION": "Absolución", "PIRA": "Pira",
         "CILICIO": "Cilicio", "LLAGA": "Llaga Abierta", "LLAGA_ABIERTA": "Llaga Abierta",
         "AUTO_FE": "Auto de fe", "DOBLE_SELLO": "Doble sello"}

LEGENDARIAS_V2 = {"Rayo": "LANZA", "Glifo": "DOBLE_SELLO"}      # roll_legendary() y premios fijos de source/arpg_inv.c


class XorshiftC:
    """roll_u32() de source/arpg_inv.c (xorshift32)."""
    def __init__(self, semilla):
        self.x = (semilla & 0xFFFFFFFF) or 0x6D2B79F5

    def next(self):
        x = self.x
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        self.x = x
        return x


def campana(rng, rango=(-2, 2)):
    """Desplazamiento de nivel de un drop: suma de dos dados uniformes que reparten el rango [min, max].
    [-2,2] = randint(-1,1)+randint(-1,1) (triangular, igual que antes); [-1,1] = {-1,0}+{0,1}; [-2,1] = {-1,0}+{-1,1}."""
    lo, hi = int(rango[0]), int(rango[1])
    return rng.randint(lo // 2, hi // 2) + rng.randint(lo - lo // 2, hi - hi // 2)


def campana_pesos(rng, pesos):
    """Desplazamiento de nivel con pesos explicitos {"-2":p,"-1":p,"0":p,"+1":p}; usa una sola tirada."""
    items = sorted((int(k), float(v)) for k, v in pesos.items())
    total = sum(v for _, v in items)
    u = rng.random() * total
    acum = 0.0
    for d, v in items:
        acum += v
        if u < acum:
            return d
    return items[-1][0]


class Reliquias:
    def __init__(self, c, auras_reservadas=None, botin_v2=False, botin=None, pasivas_nivel_min=None):
        self.r = c["reliquia"]
        self.botin_tabla = {k: v["tabla"] for k, v in c["botin"].items()}     # tabla de rareza por tipo de enemigo (pickups.c)
        self.botin_v2 = bool(botin_v2)
        botin = botin or {}
        # parametros.json -> botin_v2.valor_legendaria: {"LANZA": X, "DOBLE_SELLO": Y} = «equivale a +X % de daño»
        # que usa nota() para la Legendaria de 0 líneas. Sin la clave: modelo antiguo (45 fijo + 1.er hueco reservado).
        self.valor_leg = botin.get("valor_legendaria")
        self.dps_equiv = bool(botin.get("dps_equivalente"))
        self.pasivas_nivel_min = dict(pasivas_nivel_min or {})
        self.auras_reservadas = set(auras_reservadas or ())
        if "LLAGA_ABIERTA" in self.auras_reservadas:
            self.auras_reservadas.add("LLAGA")

    def _bell(self, c, media_x100):
        """bell_value() de arpg_inv.c: 12 uniformes de 0..999 (sigma 1000, media 5994), cortada a +-3 sigma; sigma = 25 % de la media."""
        z = sum(c.next() % 1000 for _ in range(12)) - 5994
        z = max(-3000, min(3000, z))
        return (media_x100 * (4000 + z) + 200000) // 400000

    def _linea(self, c, escuela, nivel, usadas):
        """roll_line_for_school() + roll_line_value(): una linea que la pieza no tenga ya."""
        r = self.r
        pool = r["lineas"][escuela]
        orden = list(r["base"])
        libres = [t for t in pool if (usadas >> orden.index(t)) & 1 == 0] or list(pool)
        t = libres[c.next() % len(libres)]
        lo, hi = r.get("base_rayo", {}).get(t, r["base"][t]) if escuela == "Rayo" else r["base"][t]   # el Alcance del Rayo tiene su rango (s_rayo_range)
        v = self._bell(c, (lo + hi) * max(1, min(99, nivel)) * r["media_x100_por_nivel"] // 100)
        v = max(1, min(v, r["tope"].get(t, v)))
        return t, orden.index(t), v

    def _pasiva(self, c, escuela, nivel):
        """pick_passive(): peso y nivel minimo (el de parametros.json, si lo pisa); las reservadas cuentan como misiones sin entregar."""
        pool = [(a, p) for a, n_min, p in self.r["pasivas"].get(escuela, ())
                if nivel >= self.pasivas_nivel_min.get(a, n_min) and a not in self.auras_reservadas]
        total = sum(p for _, p in pool)
        if not total:
            return None
        x = c.next() % total
        for a, p in pool:
            if x < p:
                return a
            x -= p

    def pieza(self, c, nivel, rar, escuela=None, aura=None, tomo_glifo=True, fijo=False):
        """arpg_relic_roll_rarity(): misma secuencia de tiradas que el C (rareza ya decidida). `aura` fuerza la pasiva y `fijo` marca un premio fijo (en el C son piezas hechas a mano: la Lanza y la Ampolla sin lineas ni tiradas)."""
        r = self.r
        nivel = max(1, min(99, nivel))
        rar = 2 if rar == 1 else rar                      # Poco comun retirada: es una Rara
        if rar >= 4:
            if fijo and aura is None and escuela in LEGENDARIAS_V2:      # premio fijo: la pieza concreta (sin tiradas, sin lineas)
                aura = LEGENDARIAS_V2[escuela]
            elif fijo and aura is not None and escuela is None:
                escuela = next((e for e, a in LEGENDARIAS_V2.items() if a == aura), "Rayo")
            if not fijo or aura is None:                        # roll_legendary(): Lanza solo si su mision esta entregada, 50 %
                if "LANZA" not in self.auras_reservadas and c.next() & 1:
                    escuela, aura = "Rayo", "LANZA"
                else:
                    escuela, aura = "Glifo", "DOBLE_SELLO"
            return {"escuela": escuela, "rareza": 4, "rareza_nombre": RAREZA_ES[4], "nivel": nivel, "lineas": [], "aura": aura}
        if escuela is None:
            pesos = dict(r["escuela_pesos"])
            total = sum(p for e, p in pesos.items() if tomo_glifo or e != "Glifo")      # sin el tomo, el Glifo no sale
            x = c.next() % total
            acum = 0
            for esc in ("Rayo", "Ejecución", "Pecho", "Glifo"):
                acum += pesos[esc]
                if x < acum:
                    escuela = esc
                    break
        if aura is None and rar >= 2 and c.next() % (r["prob_pasiva"]["RARA"] if rar == 2 else r["prob_pasiva"]["EPICA"]) == 0:
            aura = self._pasiva(c, escuela, nivel)
        if aura:
            self._bell(c, 0)                              # cifra de la pasiva (no se modela): consume sus 12 tiradas como el C
            if aura == "CILICIO":
                self._bell(c, 0)                          # tamano del aro
        lineas, usadas = [], 0
        for _ in range((1 if rar <= 0 else 2 if rar <= 2 else 3) - (1 if aura else 0)):     # Comun 1, Rara 2, Epica 3; la pasiva ocupa una
            t, idx, v = self._linea(c, escuela, nivel, usadas)
            usadas |= 1 << idx
            lineas.append({"tipo": t, "valor": v})
        return {"escuela": escuela, "rareza": rar, "rareza_nombre": RAREZA_ES[rar], "nivel": nivel, "lineas": lineas, "aura": aura}

    def rareza(self, c, tabla):
        """arpg_loot_rarity(): Comun / Rara / Epica segun la tabla del tipo de enemigo (BEBE, MEDIO, GRANDE, COFRE, JEFE)."""
        w = self.r["tablas_rareza"][tabla]
        x = c.next() % 100
        return 0 if x < w[0] else (2 if x < w[0] + w[1] else 3)

    def nivel_botin(self, c, heroe, extra):
        """arpg_loot_level(): nivel del heroe + escalon + 0/+1/+2 (80/15/5 %), sin techo de sala; 1..99."""
        x = c.next() % 100
        return max(1, min(99, heroe + extra + (0 if x < 80 else 1 if x < 95 else 2)))

    def tirar(self, rng, nivel=None, minima=0, origen="cofre", escuela=None, aura=None, fija=None, kind=None, heroe=None, extra=0, tomo_glifo=False):
        """Una pieza. Con `heroe` el nivel sale como en el C (nivel del heroe + `extra` + desplazamiento); con `fija` la rareza es la dada
        (premio fijo, `nivel` explicito). `tomo_glifo` decide si el Glifo entra en el sorteo de escuela."""
        c = XorshiftC(rng.getrandbits(32))
        if heroe is not None and fija is None:
            nivel = self.nivel_botin(c, heroe, extra)
        if fija is not None:
            rar = fija
        else:
            tabla = (self.botin_tabla.get(kind, "MEDIO") if origen == "enemigo" else "COFRE")
            rar = max(self.rareza(c, tabla), 2 if minima == 1 else minima)
        rel = self.pieza(c, nivel, rar, escuela, aura, tomo_glifo=tomo_glifo, fijo=fija is not None)
        rel["origen"] = origen
        return rel

    def nota(self, rel):
        """Criterio de «lo mejor»: cuanto sube las cifras de combate; la rareza desempata."""
        pesos = {("Rayo", "DAMAGE"): 1.0, ("Ejecución", "DAMAGE"): 1.0, ("Rayo", "CHARGE"): 0.7}
        resto = {"LIFE": 0.5, "MANA": 0.4, "MANA_REGEN": 0.5}
        if not rel["lineas"] and rel["rareza"] == 4:
            if self.valor_leg is not None and rel.get("aura") in self.valor_leg:
                # Misma escala que una línea de daño (peso 1.0) + desempate por rareza: compite en cualquier hueco
                return float(self.valor_leg[rel["aura"]]) + rel["rareza"] * 3
            return 45.0  # modelo antiguo: entra en 2.º hueco frente a reliquias mediocres
        return (sum(l["valor"] * pesos.get((rel["escuela"], l["tipo"]), resto.get(l["tipo"], 0.2))
                    for l in rel["lineas"]) + rel["rareza"] * 3)

    def equipadas(self, inventario, nivel):
        out = []
        for esc, maximo in self.r["engarces_max"].items():
            huecos = min(maximo, sum(1 for n in self.r["engarces_nivel"] if nivel >= n))
            aptas = [x for x in inventario if x["escuela"] == esc and x["nivel"] <= nivel]
            if self.botin_v2 and aptas and self.valor_leg is not None:
                out += sorted(aptas, key=self.nota, reverse=True)[:huecos]
            elif self.botin_v2 and aptas:
                con_lineas = sorted([x for x in aptas if x["lineas"]], key=self.nota, reverse=True)
                sin_lineas = sorted([x for x in aptas if not x["lineas"]], key=self.nota, reverse=True)
                if huecos == 1:
                    out += (con_lineas or sin_lineas)[:1]
                else:
                    # 1.er hueco: mejor reliquia con cifras; siguientes: compiten todas (Legendaria 0 líneas incluida)
                    elegidas = con_lineas[:1]
                    resto = sorted(con_lineas[1:] + sin_lineas, key=self.nota, reverse=True)
                    elegidas += resto[:huecos - len(elegidas)]
                    out += elegidas
            else:
                out += sorted(aptas, key=self.nota, reverse=True)[:huecos]
        return out

    def equipo(self, inventario, nivel):
        e = dict.fromkeys(EQUIPO_CLAVES, 0)
        for rel in self.equipadas(inventario, nivel):
            if self.dps_equiv and not rel["lineas"] and rel["escuela"] == "Rayo" and rel.get("aura") in (self.valor_leg or {}):
                # DPS equivalente (opcional): la Lanza equipada cuenta como +X % de daño de Rayo (en el juego perfora la escolta)
                e["rayo_dano_pct"] += self.valor_leg[rel["aura"]]
            for l in rel["lineas"]:
                t, v, esc = l["tipo"], l["valor"], rel["escuela"]
                if t == "DAMAGE" and esc == "Rayo":
                    e["rayo_dano_pct"] += v
                elif t == "DAMAGE" and esc == "Ejecución":
                    e["ejec_dano_pct"] += v
                elif t == "CHARGE":
                    e["rayo_carga_pct"] += v
                elif t == "LIFE":
                    e["vida_extra"] += v
                elif t == "MANA":
                    e["mana_extra"] += v
                elif t == "MANA_REGEN":
                    e["regen_pct"] += v
        e["rayo_carga_pct"] = min(e["rayo_carga_pct"], self.r["carga_tope_equipo"])
        return e

    @staticmethod
    def texto(rel):
        nombres = {"DAMAGE": "daño %", "CHARGE": "carga más rápida %", "LIFE": "vida", "MANA": "maná", "MANA_REGEN": "recuperación de maná %", "BURN": "quemadura", "COST": "menos coste", "RADIUS": "tamaño",
                   "RANGE": "alcance", "SPEED": "velocidad", "WAIT": "menos espera", "REMATE_HEAL": "cura al rematar"}
        lineas = ", ".join(f"{nombres.get(l['tipo'], l['tipo'].lower())} +{l['valor']}" for l in rel["lineas"])
        aura = f" ({AURAS.get(rel['aura'], rel['aura'].replace('_', ' ').title())})" if rel["aura"] else ""
        return f"{rel['escuela']}: {rel['rareza_nombre'].lower()} de nivel {rel['nivel']}{aura}" + (f"; {lineas}" if lineas else "")


# ------------------------------------------------------------------ simulacion
class Simulador:
    def __init__(self, p, mundo, c, mapa, factor, botin=None):
        self.p, self.mundo, self.c, self.mapa, self.factor = p, mundo, c, mapa, factor
        botin = botin or {}
        self.campana = tuple(botin.get("campana", (-2, 2)))
        self.campana_pesos = botin.get("campana_pesos")  # opcional: sustituye al rango por pesos explicitos
        self.geo = Geometria(mapa, mundo)
        reservadas = set()
        if p.get("evitar_duplicar_auras_fijas"):
            for pf in p.get("premios_fijos", {}).values():
                if pf.get("aura"):
                    reservadas.add(pf["aura"])
            for m in p.get("misiones", []):
                pe = m.get("premio_entrega") or {}
                if pe.get("aura"):
                    reservadas.add(pe["aura"])
        self.botin_v2 = bool(p.get("botin_v2"))
        self.rel = Reliquias(c, reservadas, botin_v2=self.botin_v2, botin=botin,
                             pasivas_nivel_min=p.get("pasivas_nivel_min"))
        self.vel = c["heroe"]["velocidad_px_s"]
        self.camp = (p["campamento"]["x"], p["campamento"]["y"])
        self.sala_camp = p["campamento"]["sala"]
        self._validar()

    def _validar(self):
        n = len(self.mundo.salas)
        pob = self.p.get("poblacion", {})
        if pob.get("regla") != "peldano":
            raise ErrorRuta(f"Solo se soporta poblacion.regla = «peldano» (la propuesta trae {pob.get('regla')!r})")
        for m in self.p["misiones"]:
            for s in m["ida"] + m["vuelta"]:
                if not 0 <= s < n:
                    raise ErrorRuta(f"Misión {m['id']}: la sala {s} no existe en las fuentes ({n} salas)")
            if m.get("jefe") and m["jefe"] not in self.p["jefes"]:
                raise ErrorRuta(f"Misión {m['id']}: el jefe «{m['jefe']}» no está definido en «jefes»")
            if m["vuelta"] and m["vuelta"][-1] != self.sala_camp:
                raise ErrorRuta(f"Misión {m['id']}: la vuelta no acaba en la sala del campamento ({self.sala_camp})")
        for jid, j in self.p["jefes"].items():
            if "bloque" in j and not 0 <= j["bloque"] < self.mundo.salas[j["sala"]]["bloques"]:
                raise ErrorRuta(f"Jefe {jid}: la sala {j['sala']} no tiene el bloque {j['bloque']}")

    def nombre(self, i):
        return f"{i} ({self.mundo.salas[i]['nombre']})"

    def faltan(self, a, b, objetos):
        return [o for cer in self.p.get("cerraduras", []) if (cer["de"], cer["a"]) == (a, b)
                for o in cer["pide"] if o not in objetos]

    # ---------- poblacion
    def _aplicar_desbloqueo(self, pob, rd, entregadas):
        desbloq = self.p.get("desbloqueo_enemigos") or {}
        if not desbloq or rd["tipo"] in ESPECIALES:
            return pob
        ent = entregadas or set()
        for comp in pob.values():
            for enemigo, reg in list(desbloq.items()):
                if enemigo in comp and reg.get("tras_mision") not in ent:
                    n_sub = comp.pop(enemigo)
                    sust = reg["sustituto"]
                    comp[sust] = comp.get(sust, 0) + n_sub
        return pob

    def poblacion(self, sala, entregados, lleva, entregadas=None):
        """({bloque: {kind: n}}, peldano)."""
        rd = self.mundo.salas[sala]
        rom = self.mundo.poblacion(sala)
        cfg = self.p["poblacion"]
        fijas = cfg.get("salas", {}).get(str(sala), {})     # grupos fijados a mano por la propuesta
        if rd["tipo"] in ESPECIALES:
            out = {k: dict(v) for k, v in rom.items()}
            out.update({int(k): dict(v) for k, v in fijas.items()})
            return out, rd["nave"]
        avance = max(1, int(cfg.get("avance_peldano_cada", 1)))
        pel = min(cfg.get("tope", 5), rd["nave"] + (entregados // avance) + (1 if lleva else 0))
        lista = cfg.get("listas", {}).get(str(pel))         # grupos nuevos para ese peldaño
        if lista:
            out = {k: dict(lista[(sala + k) % len(lista)]) for k in sorted(rom)}
            out.update({int(k): dict(v) for k, v in fijas.items()})
            return self._aplicar_desbloqueo(out, rd, entregadas), pel
        if fijas:
            out = {k: dict(v) for k, v in rom.items()}
            out.update({int(k): dict(v) for k, v in fijas.items()})
            return self._aplicar_desbloqueo(out, rd, entregadas), pel
        if pel <= rd["nave"]:
            return self._aplicar_desbloqueo({k: dict(v) for k, v in rom.items()}, rd, entregadas), pel
        out = {}
        for k in sorted(rom):
            gid = self.mundo.grupo_hash(sala, k, nave=min(pel, 4))
            comp = dict(self.mundo.por_id[gid]["enemigos"])
            if pel >= 5:
                p5 = cfg["peldano5"]
                suben = [(a, b) for a, b in p5.get("ascensos_por_grupo", {}).items() if comp.get(a, 0) >= 1]
                for a, b in suben:           # primero el ascenso, despues la cantidad
                    comp[a] -= 1
                    comp[b] = comp.get(b, 0) + 1
                comp = {t: n * p5.get("cantidad", 1) for t, n in comp.items() if n}
            out[k] = comp
        return self._aplicar_desbloqueo(out, rd, entregadas), pel

    # ---------- visitas
    def visitas(self, completa):
        """Lista de misiones con sus visitas [{sala, tramo}] y los desvios opcionales intercalados."""
        pendientes = list(self.p.get("opcionales", [])) if completa else []
        objetos, abiertos, altares_vistos = set(), [], []
        out = []
        for m in self.p["misiones"]:
            vis = []
            if not m["ida"]:
                raise ErrorRuta(f"Misión {m['id']}: «ida» está vacía")
            ini = m["ida"][0]
            if ini != self.sala_camp:
                if ini not in self.p.get("altares", []) or ini not in altares_vistos:
                    raise ErrorRuta(f"Misión {m['id']}: sale de la sala {self.nombre(ini)} sin un altar ya visitado "
                                    f"(altares: {self.p.get('altares')}, visitados: {altares_vistos})")
            vistas_ida = set()

            def desvios(sala):
                if sala in vistas_ida:
                    return
                vistas_ida.add(sala)
                for o in list(pendientes):
                    if o in pendientes and self.geo.hay_puerta(sala, o) and not self.faltan(sala, o, objetos):
                        pendientes.remove(o)
                        vis.append({"sala": o, "tramo": "opcional", "objetivo": True})
                        desvios(o)
                        vis.append({"sala": sala, "tramo": "opcional"})

            for tramo, ruta in (("ida", m["ida"]), ("vuelta", m["vuelta"])):
                if tramo == "vuelta":
                    if not ruta:
                        break
                    if ruta[0] != m["ida"][-1]:
                        raise ErrorRuta(f"Misión {m['id']}: la vuelta empieza en {ruta[0]} y la ida acaba en "
                                        f"{m['ida'][-1]}")
                    objetos.update(m.get("da", []))
                    if m.get("abre_atajos"):
                        abiertos = list(self.mapa["atajos"])
                for n, sala in enumerate(ruta):
                    if n:
                        a = ruta[n - 1]
                        if self.faltan(a, sala, objetos):
                            raise ErrorRuta(f"Misión {m['id']} ({tramo}): cerradura cerrada de la sala {self.nombre(a)} "
                                            f"a la {self.nombre(sala)}: falta {', '.join(self.faltan(a, sala, objetos))}")
                        if not self.geo.paso(a, sala, abiertos):
                            cerrado = self.geo.atajo(a, sala, self.mapa["atajos"])
                            raise ErrorRuta(
                                f"Misión {m['id']} ({tramo}): no se puede ir de la sala {self.nombre(a)} a la "
                                f"{self.nombre(sala)}: " + ("el atajo todavía no está abierto (abre_atajos)" if cerrado
                                                            else "no hay puerta ni atajo en el mapa"))
                    v = {"sala": sala, "tramo": tramo,
                         "objetivo": tramo == "ida" and (n == len(ruta) - 1)}
                    vis.append(v)
                    if sala in self.p.get("altares", []):
                        altares_vistos.append(sala)
                    if tramo == "ida":
                        antes = len(vis)
                        desvios(sala)
                        if n == len(ruta) - 1 and len(vis) > antes:
                            v["objetivo"] = False
                            vis[-1]["objetivo"] = True
            objetos.update(m.get("da", []))
            if m.get("jefe") and self.p["jefes"][m["jefe"]]["sala"] not in [v["sala"] for v in vis]:
                raise ErrorRuta(f"Misión {m['id']}: nombra al jefe «{m['jefe']}» pero no pasa por su sala")
            out.append({"mision": m, "visitas": vis, "objetos": set(objetos), "abiertos": list(abiertos),
                        "altares": list(altares_vistos)})
        if pendientes:                      # sin acceso durante las misiones: al final, desde el ultimo altar
            ult = out[-1]
            inicio = ult["altares"][-1] if ult["altares"] else self.sala_camp
            for o in pendientes:
                camino = self.camino(inicio, o, ult["objetos"], ult["abiertos"])
                if camino is None:
                    raise ErrorRuta(f"La sala opcional {self.nombre(o)} no tiene acceso desde el altar {inicio}")
                for n, s in enumerate(camino):
                    ult["visitas"].append({"sala": s, "tramo": "opcional", "objetivo": s == o,
                                           "teletransporte": n == 0})
                inicio = o
        return out

    def camino(self, a, b, objetos, abiertos):
        previo, cola = {a: None}, collections.deque([a])
        while cola:
            s = cola.popleft()
            if s == b:
                out = []
                while s is not None:
                    out.append(s)
                    s = previo[s]
                return out[::-1]
            for t in range(len(self.mundo.salas)):
                if t not in previo and self.geo.paso(s, t, abiertos) and not self.faltan(s, t, objetos):
                    previo[t] = s
                    cola.append(t)
        return None

    def punto_altar(self, i):
        pos = (self.p.get("altares_pos") or {}).get(str(i))
        if pos:
            return tuple(pos)
        return (48, 68)

    def vuelta_tras_morir(self, jid, objetos, abiertos, altares, entregados, entregadas=None):
        j = self.p["jefes"][jid]
        destino = j["sala"]
        mejor = None
        for ini in [self.sala_camp] + sorted(set(altares)):
            camino = self.camino(ini, destino, objetos, abiertos)
            if camino is None:
                continue
            punto = self.camp if ini == self.sala_camp else self.punto_altar(ini)
            px = 0.0
            for n, s in enumerate(camino):
                if n + 1 < len(camino):
                    sal, ent, _ = self.geo.paso(s, camino[n + 1], abiertos)
                    px += largo([punto, sal]) * self.factor + CRUCE_PX
                    punto = ent
                else:
                    fin = ((104, j["bloque"] * 384 + 192) if "bloque" in j else
                           self.geo.rincon(s) if len(self.geo.puertas(s)) <= 1 else (104, 192))
                    px += largo([punto, fin]) * self.factor
            if mejor is None or (len(camino), px) < (len(mejor[1]), mejor[0]):    # menos salas que repetir
                mejor = (px, camino)
        if mejor is None:
            raise ErrorRuta(f"Jefe {jid}: no hay camino de vuelta desde el campamento ni desde un altar")
        grupos = []
        ini = mejor[1][0]
        rango_ini = None
        if ini != self.sala_camp and str(ini) in (self.p.get("altares_pos") or {}) and len(mejor[1]) > 1:
            sal, _, _ = self.geo.paso(ini, mejor[1][1], abiertos)
            nb = self.mundo.salas[ini]["bloques"]
            b_ini = min(nb - 1, max(0, int(self.punto_altar(ini)[1] // 384)))
            b_sal = min(nb - 1, max(0, int((sal[1] - 1) // 384)))
            rango_ini = (min(b_ini, b_sal), max(b_ini, b_sal))
        rejas_cierre = self.p.get("rejas_cierre") or {}
        bolsillos_excluidos = bool(rejas_cierre.get("activa") and rejas_cierre.get("bolsillos_excluidos"))
        bolsillos_sala = collections.defaultdict(set)
        if bolsillos_excluidos:
            for b in self.p.get("bolsillos", []):
                bolsillos_sala[b["sala"]].add(b["bloque"])
        for idx_s, s in enumerate(mejor[1]):
            pob, _ = self.poblacion(s, entregados, False, entregadas=entregadas)
            for k, comp in sorted(pob.items()):
                if idx_s == 0 and rango_ini is not None and not (rango_ini[0] <= k <= rango_ini[1]):
                    continue
                if bolsillos_excluidos and k in bolsillos_sala.get(s, ()):
                    continue
                if s == destino:
                    if "bloque" in j and k == j["bloque"]:
                        continue
                    if "bloque" not in j and (j.get("grupo") or j.get("de_la_rom")) \
                            and k == self.mundo.salas[s]["especial"]:
                        continue
                grupos.append({"sala": s, "bloque": k, "enemigos": comp})
        return {"andar_s": round(mejor[0] / self.vel, 1), "salas": mejor[1], "grupos": grupos}

    # ---------- una ruta
    def ruta(self, completa):
        c, p = self.c, self.p
        plan = self.visitas(completa)
        pasos, misiones, jefes, eventos = [], [], [], []
        xp_total, nivel, entregados = 0.0, 1, 0
        entregadas = set()
        rejas_cierre = p.get("rejas_cierre") or {}
        bolsillos_excluidos = bool(rejas_cierre.get("activa") and rejas_cierre.get("bolsillos_excluidos"))
        por_tramo_puerta = bool(rejas_cierre.get("activa") and rejas_cierre.get("regla_apertura") == "por_tramo_puerta")
        bolsillos_por_ms = collections.defaultdict(list)
        bolsillos_sala = collections.defaultdict(set)
        if completa or bolsillos_excluidos:
            for b in p.get("bolsillos", []):
                bolsillos_por_ms[(b["mision"], b["sala"])].append(b)
                bolsillos_sala[b["sala"]].add(b["bloque"])
        bolsillos_vistos = set()
        cofres, premiadas, visitadas, muertos = set(), set(), set(), set()
        rng1 = random.Random(1)
        garantizado, puesto = [], []

        def equipa(paso):
            nonlocal puesto
            ahora = self.rel.equipadas(garantizado, nivel)
            paso["equipa"] += [x for x in ahora if x not in puesto]
            puesto = ahora

        tomo = [False]

        def abre_cofre(rd):
            """El cofre de la Capilla del parroco da el tomo de Glifo (encounters_act1.c): desde ahi el Glifo entra en el botin."""
            if rd["tipo"] == "PARROQUIA" and rd["cofre"] and not tomo[0]:
                tomo[0] = True
                eventos.append(("tomo_glifo",))

        def premio(paso, spec, es_entrega=False):
            """Reliquia garantizada: se apunta para el Monte Carlo y, con la semilla 1, en el paso."""
            eventos.append(("premio", spec))
            rel = self.rel.tirar(rng1, heroe=nivel, tomo_glifo=tomo[0], **spec)
            if es_entrega:
                rel["es_entrega"] = True
                paso["entregas"].append(rel)
            garantizado.append(rel)
            paso["botin"].append(rel)
            equipa(paso)

        for bloque_plan in plan:
            m, vis = bloque_plan["mision"], bloque_plan["visitas"]
            vivos_limpios = set()            # salas ya limpiadas en esta salida
            repobladas = set()
            m_xp, m_andar, m_enemigos = 0.0, 0.0, collections.Counter()
            nivel_salida = nivel
            punto = (104, 0) if not pasos else None
            if vis[0]["sala"] != self.sala_camp:
                punto = self.punto_altar(vis[0]["sala"])
            elif punto is None:
                punto = self.camp
            abiertos = []
            lleva = False
            en_vuelta = False
            for n, v in enumerate(vis):
                sala, tramo = v["sala"], v["tramo"]
                rd = self.mundo.salas[sala]
                jid = m.get("jefe")
                sala_jefe = p["jefes"][jid]["sala"] if jid else None
                if tramo == "vuelta" and not en_vuelta:
                    en_vuelta = lleva = True
                    if m.get("abre_atajos"):
                        abiertos = list(self.mapa["atajos"])
                    if m.get("repuebla_vuelta"):
                        repobladas = {s for s in vivos_limpios if s != sala_jefe}
                        vivos_limpios -= repobladas
                elif not en_vuelta:
                    abiertos = [t for t in bloque_plan["abiertos"] if not m.get("abre_atajos")]
                m_modo = m.get("modo", "normal")
                tramo_esp = m.get("tramo_especial", "todo")
                en_tramo_esp = m_modo != "normal" and (tramo_esp == "todo" or tramo == tramo_esp)
                paso_modo = m_modo if en_tramo_esp else "normal"
                paso = {"i": len(pasos), "mision": m["id"], "tramo": tramo, "modo": paso_modo, "sala": sala,
                        "primera_vez": sala not in visitadas, "repoblada": False, "puntos": [],
                        "andar_px": 0.0, "andar_s": 0.0, "grupos": [], "enemigos": {}, "xp": 0.0,
                        "xp_acumulada": 0.0, "nivel": nivel, "nivel_pendiente": nivel,
                        "botin": [], "equipa": [], "entregas": [], "novedades": [], "jefe": None}
                visitadas.add(sala)
                if pasos and pasos[-1]["mision"] != m["id"]:
                    equipa(paso)

                # el primer paso de la vuelta es solo andar (salir del punto del objetivo)
                solo_andar = tramo == "vuelta" and n and vis[n - 1]["sala"] == sala and vis[n - 1]["tramo"] != "vuelta"
                pelea = jid if jid and sala == sala_jefe and jid not in muertos and tramo == "ida" else None
                if sala not in vivos_limpios and not solo_andar:
                    if paso_modo == "pacifista" and not pelea:
                        if sala not in cofres:
                            cofres.add(sala)
                            abre_cofre(rd)
                            fijo = p.get("premios_fijos", {}).get(str(sala))
                            if fijo and (sala, "fijo") not in premiadas:
                                premiadas.add((sala, "fijo"))
                                premio(paso, self._spec_fija(fijo, rd["nivel"]))
                                if rd["cofre"]:
                                    paso["xp"] += c["xp_cofre_base"] + rd["nivel"]
                            elif rd["cofre"]:
                                paso["xp"] += c["xp_cofre_base"] + rd["nivel"]
                                premio(paso, {"extra": 0, "origen": "cofre",
                                              "minima": rd["premio_min"] or c["premios"]["cofre_rareza_min"]})
                    else:
                        vivos_limpios.add(sala)
                        paso["repoblada"] = sala in repobladas
                        if paso_modo == "huida_terror":
                            testigos = dict(p.get("testigos_huida") or {"monja_cera": 2, "monaguillo": 2, "bebe": 2})
                            pob = {0: testigos}
                            pel = rd["nave"]
                        else:
                            pob, pel = self.poblacion(sala, entregados, lleva, entregadas=entregadas)
                        paso["peldano"] = pel
                        j = p["jefes"].get(pelea) if pelea else None
                        if j and "bloque" in j:
                            pob[j["bloque"]] = dict(j.get("escolta", {}))
                        elif j and "escolta" in j and not j.get("de_la_rom"):
                            pob[rd["especial"]] = dict(j["escolta"])
                        # los demas bloques primero; el del jefe, al final
                        bloque_jefe = None
                        if j:
                            bloque_jefe = j.get("bloque", rd["especial"])
                        orden = sorted(pob, key=lambda k: (k == bloque_jefe, k))
                        if por_tramo_puerta:
                            nb = self.mundo.salas[sala]["bloques"]
                            b_ent = min(nb - 1, max(0, int(punto[1] // 384)))
                            sig_v = vis[n + 1] if n + 1 < len(vis) else None
                            if sig_v and not sig_v.get("teletransporte") and sig_v["sala"] != sala:
                                paso_sal = self.geo.paso(sala, sig_v["sala"], abiertos)
                                b_sal = min(nb - 1, max(0, int((paso_sal[0][1] - 1) // 384))) if paso_sal else b_ent
                            elif v.get("objetivo") or pelea:
                                if j and "bloque" in j:
                                    b_sal = j["bloque"]
                                elif len(self.geo.puertas(sala)) <= 1:
                                    b_sal = min(nb - 1, max(0, int((self.geo.rincon(sala)[1] - 1) // 384)))
                                else:
                                    b_sal = b_ent
                            elif m["vuelta"] and sala == self.sala_camp:
                                b_sal = min(nb - 1, max(0, int(self.camp[1] // 384)))
                            else:
                                b_sal = b_ent
                            b_lo, b_hi = min(b_ent, b_sal), max(b_ent, b_sal)
                            orden = [k for k in orden if (b_lo <= k <= b_hi) or k == bloque_jefe]
                        if bolsillos_excluidos:
                            bloques_bolsillo = bolsillos_sala.get(sala, set())
                            if bloques_bolsillo:
                                orden = [k for k in orden if (k not in bloques_bolsillo) or k == bloque_jefe]
                        if (n == 0 and vis[0]["sala"] != self.sala_camp
                                and str(sala) in (p.get("altares_pos") or {})
                                and n + 1 < len(vis) and vis[n + 1]["sala"] != sala):
                            paso_sal = self.geo.paso(sala, vis[n + 1]["sala"], abiertos)
                            if paso_sal:
                                nb = self.mundo.salas[sala]["bloques"]
                                b_ini = min(nb - 1, max(0, int(self.punto_altar(sala)[1] // 384)))
                                b_sal = min(nb - 1, max(0, int((paso_sal[0][1] - 1) // 384)))
                                orden = [k for k in orden if min(b_ini, b_sal) <= k <= max(b_ini, b_sal)]
                        if j and bloque_jefe not in pob:
                            raise ErrorRuta(f"Jefe {pelea}: la sala {self.nombre(sala)} no tiene grupo en el bloque "
                                            f"{bloque_jefe}")
                        for k in orden:
                            if paso_modo == "pacifista" and k != bloque_jefe:
                                continue
                            comp = pob[k]
                            if j and k == bloque_jefe:
                                jefes.append(self._ficha_jefe(pelea, j, m, nivel, comp, paso["i"], bloque_plan,
                                                              entregados, garantizado, entregadas=entregadas))
                                eventos.append(("jefe", pelea))
                                paso["jefe"] = pelea
                                muertos.add(pelea)
                                if "bloque" in j or "xp" in j:
                                    paso["xp"] += j.get("xp", 0)
                            paso["grupos"].append({"bloque": k, "enemigos": comp})
                            lvl_drop = rd["nivel"]
                            eventos.append(("muertes", comp, lvl_drop))
                            paso["xp"] += sum(c["xp_enemigo"][t] * x for t, x in comp.items())
                            especial = rd["tipo"] in ("MISA", "MONJARANA") and k == rd["especial"]
                            cripta = rd["tipo"] == "CRIPTA" and k == rd["especial"]
                            if rd["tipo"] == "PARROQUIA" or especial:
                                paso["xp"] += c["xp_especial"]
                            if (sala, "premio") not in premiadas:
                                propio = j["premio"] if j and k == bloque_jefe and "premio" in j else None
                                regla = propio or (c["premios"]["especial"] if especial else
                                                   c["premios"]["jefe_cripta"] if cripta else None)
                                if regla:
                                    premiadas.add((sala, "premio"))
                                    fijo = p.get("premios_fijos", {}).get(str(sala))
                                    if fijo:
                                        premiadas.add((sala, "fijo"))
                                        premio(paso, self._spec_fija(fijo, rd["nivel"]))
                                    else:
                                        premio(paso, {"extra": regla.get("nivel_extra", 0),
                                                      "minima": regla["rareza_min"], "origen": "premio"})
                        paso["grupos"].sort(key=lambda g: g["bloque"])
                        # Bolsillos opcionales "pasada la puerta" en ruta completa
                        bols_aqui = []
                        if completa and tramo == "ida":
                            for b in bolsillos_por_ms.get((m["id"], sala), []):
                                if b["id"] not in bolsillos_vistos:
                                    bolsillos_vistos.add(b["id"])
                                    bols_aqui.append(b)
                                    bk = b["bloque"]
                                    n_gr = int(b.get("grupos", 1))
                                    if n_gr > 0 and bk in pob and paso_modo != "pacifista":
                                        comp_b = pob[bk]
                                        for _ in range(n_gr):
                                            paso["grupos"].append({"bloque": bk, "enemigos": dict(comp_b)})
                                            lvl_drop = rd["nivel"]
                                            eventos.append(("muertes", comp_b, lvl_drop))
                                            paso["xp"] += sum(c["xp_enemigo"][t] * x for t, x in comp_b.items())
                                    paso["xp"] += b.get("xp_extra", 0)
                                    premio(paso, {"extra": 0,
                                                  "minima": _rareza_idx(b.get("rareza", "Rara")),
                                                  "origen": "bolsillo",
                                                  **({"escuela": ESCUELAS[b["escuela"]]} if b.get("escuela") else {})})
                        total = collections.Counter()
                        for g in paso["grupos"]:
                            total.update(g["enemigos"])
                        paso["enemigos"] = dict(total)
                        if sala not in cofres:
                            cofres.add(sala)
                            abre_cofre(rd)
                            fijo = p.get("premios_fijos", {}).get(str(sala))
                            if fijo and (sala, "fijo") not in premiadas:
                                premiadas.add((sala, "fijo"))
                                premio(paso, self._spec_fija(fijo, rd["nivel"]))
                                if rd["cofre"]:
                                    paso["xp"] += c["xp_cofre_base"] + rd["nivel"]
                            elif rd["cofre"]:
                                paso["xp"] += c["xp_cofre_base"] + rd["nivel"]
                                premio(paso, {"extra": 0, "origen": "cofre",
                                              "minima": rd["premio_min"] or c["premios"]["cofre_rareza_min"]})
                elif paso_modo == "huida_terror" and not solo_andar:
                    testigos = dict(p.get("testigos_huida") or {"monja_cera": 2, "monaguillo": 2, "bebe": 2})
                    paso["grupos_tapones"] = [{"bloque": 0, "enemigos": testigos}]

                # geometria
                puntos = [punto]
                if not pasos:
                    puntos.append(self.camp)
                sig = vis[n + 1] if n + 1 < len(vis) else None
                if v.get("objetivo") or pelea:
                    jj = p["jefes"].get(pelea) if pelea else None
                    if jj and "bloque" in jj:
                        puntos.append((104, jj["bloque"] * 384 + 192))
                    elif len(self.geo.puertas(sala)) <= 1 and (rd["cofre"] or rd["tipo"] in ESPECIALES
                                                                or pelea or str(sala) in p.get("premios_fijos", {})
                                                                or tramo == "ida"):
                        puntos.append(self.geo.rincon(sala))
                if completa and tramo == "ida" and sala in vivos_limpios:
                    for b in bolsillos_por_ms.get((m["id"], sala), []):
                        if b["id"] in bolsillos_vistos and (b["mision"], b["sala"]) == (m["id"], sala):
                            pt_b = (104, b["bloque"] * 384 + 192)
                            if pt_b not in puntos:
                                puntos.append(pt_b)
                cruce, usa_atajo, siguiente = 0, False, None
                if sig and not sig.get("teletransporte"):
                    if sig["sala"] == sala:
                        siguiente = puntos[-1]
                    else:
                        paso_a = self.geo.paso(sala, sig["sala"], abiertos)
                        if not paso_a:
                            raise ErrorRuta(f"Misión {m['id']}: no se puede ir de {self.nombre(sala)} a "
                                            f"{self.nombre(sig['sala'])}")
                        sal, siguiente, usa_atajo = paso_a
                        puntos.append(sal)
                        cruce = CRUCE_PX
                elif sig:
                    siguiente = self.punto_altar(sig["sala"])
                elif m["vuelta"] and sala == self.sala_camp:
                    puntos.append(self.camp)
                punto = siguiente
                px = largo(puntos) * self.factor + cruce
                paso["puntos"] = [list(x) for x in puntos]
                paso["andar_px"] = round(px, 1)
                paso["andar_s"] = round(px / self.vel, 2)
                paso["_atajo"] = usa_atajo
                xp_total += paso["xp"]
                m_xp += paso["xp"]
                m_andar += px / self.vel
                m_enemigos.update(paso["enemigos"])
                paso["xp"] = round(paso["xp"], 1)
                paso["xp_acumulada"] = round(xp_total, 1)
                paso["nivel_pendiente"] = nivel_de(p["curva"], c, xp_total)
                pasos.append(paso)

            al_dormir = nivel_de(p["curva"], c, xp_total)
            if m["vuelta"]:                  # dormir en el campamento y entregar el objeto
                nivel = al_dormir
                entregados += 1 if m.get("da") else 0
                entregadas.add(m["id"])
                eventos.append(("dormir", nivel))
                ultimo = pasos[-1]
                equipa(ultimo)
                pe = m.get("premio_entrega")
                if pe:
                    premio(ultimo, self._spec_fija(pe, nivel), es_entrega=True)
            eventos.append(("fin_mision", m["id"]))
            m_info = {"id": m["id"], "nombre": m["nombre"], "color": m["color"], "modo": m.get("modo", "normal"),
                      "andar_s": round(m_andar, 1), "xp": round(m_xp, 1), "xp_acumulada": round(xp_total, 1),
                      "nivel_salida": nivel_salida, "nivel_al_dormir": al_dormir,
                      "enemigos": {k: round(x, 2) for k, x in m_enemigos.items()}}
            for k in ("tramo_especial", "limite_s", "nota_regla"):
                if k in m:
                    m_info[k] = m[k]
            misiones.append(m_info)

        mc_stats = self._equipo_montecarlo(eventos, jefes)
        self._novedades(pasos, misiones)
        for paso in pasos:
            del paso["_atajo"]
        distintas = {x["sala"] for x in pasos}
        out = {"pasos": pasos, "misiones": misiones, "jefes": jefes,
               "pantallas": {"total_mapa": 2 * sum(s["bloques"] for s in self.mundo.salas),
                             "visitadas": 2 * sum(self.mundo.salas[i]["bloques"] for i in distintas)}}
        if mc_stats is not None:
            out["botin_v2_stats"] = mc_stats
        return out

    def _spec_fija(self, d, nivel):
        if d["escuela"] not in ESCUELAS:
            raise ErrorRuta(f"Premio fijo: escuela desconocida «{d['escuela']}» (vale {', '.join(ESCUELAS)})")
        return {"nivel": nivel, "minima": d["rareza"], "fija": d["rareza"], "escuela": ESCUELAS[d["escuela"]],
                "aura": d.get("aura"), "origen": "premio"}

    def _ficha_jefe(self, jid, j, m, nivel, comp, i, bp, entregados, garantizado, entregadas=None):
        c = self.c
        if "bloque" in j:
            vida, escolta = j["vida"], dict(j.get("escolta", {}))
        elif j.get("de_la_rom"):
            vida, escolta = c["vida_enemigo"]["abanderado"], dict(c["abanderado"]["escolta"])
        else:
            escolta = dict(comp)
            vida = sum(c["vida_enemigo"][t] * n for t, n in comp.items())
        objetos = set(bp["objetos"]) - set(m.get("da", []))
        abiertos = [] if m.get("abre_atajos") else bp["abiertos"]
        previos = bp["altares"]
        ficha = {"id": jid, "nombre": j["nombre"], "sala": j["sala"], "mision": m["id"], "nivel": nivel,
                 "equipo": None, "equipo_mala_suerte": None,
                 "piezas": [self.rel.texto(x) for x in self.rel.equipadas(garantizado, nivel)],
                 "vida": vida, "escolta": escolta, "paso": i,
                 "vuelta_tras_morir": self.vuelta_tras_morir(jid, objetos, abiertos, previos, entregados,
                                                             entregadas=entregadas)}
        for k in ("estado", "suelta", "nota_produccion", "mecanica_jefe"):
            if j.get(k) is not None:
                ficha[k] = j[k]
        return ficha

    def _equipo_montecarlo(self, eventos, jefes):
        botin = self.c["botin"]
        muestras = collections.defaultdict(list)
        bloq_caer, tot_caer = 0, 0
        bloq_en_jefe = collections.defaultdict(list)
        auras_vistas = collections.Counter()
        auras_equip_final = collections.Counter()
        auras_vistas_mision = collections.defaultdict(collections.Counter)
        for semilla in range(1, SEMILLAS + 1):
            rng = random.Random(semilla * 7919)
            inventario, nivel, tomo = [], 1, False
            vistas_semilla = set()
            for ev in eventos:
                if ev[0] == "fin_mision":
                    for a in vistas_semilla:
                        auras_vistas_mision[ev[1]][a] += 1
                elif ev[0] == "dormir":
                    nivel = ev[1]
                elif ev[0] == "tomo_glifo":
                    tomo = True
                elif ev[0] == "jefe":
                    muestras[ev[1]].append(self.rel.equipo(inventario, nivel))
                    if self.botin_v2:
                        bloq_en_jefe[ev[1]].append(sum(1 for x in inventario if x["nivel"] > nivel))
                elif ev[0] == "premio":
                    rel = self.rel.tirar(rng, heroe=nivel, tomo_glifo=tomo, **ev[1])
                    inventario.append(rel)
                    if self.botin_v2:
                        tot_caer += 1
                        if rel["nivel"] > nivel:
                            bloq_caer += 1
                        if rel.get("aura"):
                            vistas_semilla.add(rel["aura"])
                else:
                    for kind, cuantos in ev[1].items():
                        b = botin.get(kind)
                        if not b:
                            continue
                        entero = int(cuantos + 1e-9)
                        frac = cuantos - entero
                        caen = sum(rng.random() < b["prob"] for _ in range(entero))
                        caen += frac > 1e-9 and rng.random() < b["prob"] * frac
                        for _ in range(caen):
                            if self.botin_v2:
                                rel = self.rel.tirar(rng, minima=b["rareza_min"], origen="enemigo", kind=kind, heroe=nivel, extra=b["nivel_extra"], tomo_glifo=tomo)
                                tot_caer += 1
                                if rel["nivel"] > nivel:
                                    bloq_caer += 1
                                if rel.get("aura"):
                                    vistas_semilla.add(rel["aura"])
                            else:
                                rel = self.rel.tirar(rng, minima=b["rareza_min"], origen="enemigo", kind=kind, heroe=nivel, extra=b["nivel_extra"], tomo_glifo=tomo)
                            inventario.append(rel)
            if self.botin_v2:
                for a in vistas_semilla:
                    auras_vistas[a] += 1
                for x in self.rel.equipadas(inventario, nivel):
                    if x.get("aura"):
                        auras_equip_final[x["aura"]] += 1
        for j in jefes:
            filas = muestras[j["id"]]
            mediana, mala = {}, {}
            for k in EQUIPO_CLAVES:
                v = sorted(f[k] for f in filas)
                mediana[k] = v[len(v) // 2]
                mala[k] = v[len(v) // 10]
            j["equipo"], j["equipo_mala_suerte"] = mediana, mala
            if self.botin_v2 and bloq_en_jefe[j["id"]]:
                j["bloqueadas_media"] = round(sum(bloq_en_jefe[j["id"]]) / len(bloq_en_jefe[j["id"]]), 2)
        if not self.botin_v2:
            return None
        return {
            "semillas": SEMILLAS,
            "piezas_totales_media": round(tot_caer / SEMILLAS, 2),
            "bloqueadas_al_caer_media": round(bloq_caer / SEMILLAS, 2),
            "pct_bloqueadas_al_caer": round(100 * bloq_caer / max(1, tot_caer), 1),
            "bloqueadas_en_bolsa_por_jefe": {jid: round(sum(v) / len(v), 2) for jid, v in bloq_en_jefe.items()},
            "auras_vistas_pct": {k: round(100 * v / SEMILLAS, 1) for k, v in sorted(auras_vistas.items())},
            "auras_vistas_por_mision_pct": {m: {k: round(100 * v / SEMILLAS, 1) for k, v in sorted(c.items())}
                                            for m, c in auras_vistas_mision.items()},
            "auras_equipadas_fin_pct": {k: round(100 * v / SEMILLAS, 1) for k, v in sorted(auras_equip_final.items())},
        }

    def _camp(self, rng):
        if self.campana_pesos:
            return campana_pesos(rng, self.campana_pesos)
        return campana(rng, self.campana)

    def _novedades(self, pasos, misiones):
        por_mision = {m["id"]: m for m in misiones}
        for nov in self.p.get("novedades", []):
            momento = nov.get("momento", "entrar")
            cand = [x for x in pasos if ("mision" not in nov or x["mision"] == nov["mision"])]
            if momento in ("entrar", "cofre", "fin"):
                cand = [x for x in cand if x["sala"] == nov["sala"]]
            elif momento == "entrega":
                if "mision" not in nov:
                    raise ErrorRuta(f"Novedad «{nov['nombre']}»: el momento «entrega» necesita «mision»")
                cand = cand[-1:]
            elif momento == "atajo":
                cand = [x for x in cand if x["_atajo"]]
            elif momento in ("jefe", "jefe_fase"):
                cand = [x for x in cand if x.get("jefe") == nov["jefe"]]
            elif momento == "regla":
                cand = [x for x in cand if x.get("modo", "normal") != "normal"]
            elif momento == "nivel":
                orden = [m["id"] for m in misiones]
                tras = next((n for n, m in enumerate(orden) if por_mision[m]["nivel_al_dormir"] >= nov["nivel"]), None)
                cand = [] if tras is None else [x for x in cand if orden.index(x["mision"]) > tras]
            else:
                raise ErrorRuta(f"Novedad «{nov['nombre']}»: momento desconocido «{momento}»")
            if cand:
                cand[0]["novedades"].append(nov["nombre"])


def simular(ruta_propuesta, ruta_parametros=None, fuentes=None):
    p = cargar_propuesta(ruta_propuesta)
    F = datos.Fuentes(fuentes or p.get("fuentes"))
    c = datos.cifras(F)
    mundo = datos.Mundo(F)
    mapa = cargar_mapa(p, mundo)
    factor = FACTOR_ANDAR
    botin = {}
    rp = Path(ruta_parametros) if ruta_parametros else AQUI / "parametros.json"
    if rp.is_file():
        par = json.loads(rp.read_text(encoding="utf-8"))
        factor = par.get("andar", {}).get("factor_trayecto", FACTOR_ANDAR)
        botin = par.get("botin_v2", {})
    elif ruta_parametros:
        raise ErrorRuta(f"No existe el archivo de parámetros {rp}")
    p["fuentes"] = str(F.raiz)
    sim = Simulador(p, mundo, c, mapa, factor, botin)
    rutas = {"principal": sim.ruta(False), "completa": sim.ruta(True)}
    salas = {str(i): {"nombre": s["nombre"], "bloques": s["bloques"], "nave": s["nave"], "nivel": s["nivel"],
                      "puertas": sim.geo.puertas(i)} for i, s in enumerate(mundo.salas)}
    res = {"propuesta": p, "mapa": mapa, "salas": salas, "rutas": rutas,
           "jefes": rutas["principal"]["jefes"], "pantallas": rutas["principal"]["pantallas"],
           "avisos": list(F.avisos)}
    return res


def resumen(res):
    for nombre, r in res["rutas"].items():
        print(f"== {res['propuesta']['id']} · ruta {nombre}: pantallas {r['pantallas']['visitadas']}/"
              f"{r['pantallas']['total_mapa']}")
        nivel_jefe = {j["mision"]: f"{j['id']} a nivel {j['nivel']}" for j in r["jefes"]}
        tx = ta = te = 0
        for m in r["misiones"]:
            n = sum(m["enemigos"].values())
            tx, ta, te = tx + m["xp"], ta + m["andar_s"], te + n
            print(f"  {m['id']}: XP {m['xp']:7.1f} (acum {tx:7.1f}) nivel {m['nivel_salida']}->"
                  f"{m['nivel_al_dormir']}  enemigos {n:6.1f}  andar {m['andar_s'] / 60:5.2f} min  "
                  f"{nivel_jefe.get(m['id'], '')}")
        print(f"  TOTAL: XP {tx:.1f}  enemigos {te:.1f}  andar {ta / 60:.2f} min")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("propuesta")
    ap.add_argument("-o", "--out", help="JSON de salida")
    ap.add_argument("--fuentes", help="raiz del repo a leer (manda sobre la clave «fuentes» de la propuesta)")
    ap.add_argument("--parametros")
    a = ap.parse_args()
    try:
        res = simular(a.propuesta, a.parametros, a.fuentes)
    except (datos.ErrorDatos, ErrorRuta) as e:
        sys.exit(f"ERROR: {e}")
    if a.out:
        Path(a.out).write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8", newline="\n")
    resumen(res)
    for av in res["avisos"]:
        print("AVISO:", av, file=sys.stderr)


if __name__ == "__main__":
    main()
