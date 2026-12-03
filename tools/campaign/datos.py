#!/usr/bin/env python3
"""Lee las cifras y las salas del ARPG desde un arbol de fuentes (por defecto este worktree).

Todo sale de los fuentes C y de tools/poster/salas de esa raiz. Si algo no se puede leer (formato cambiado) se lanza
ErrorDatos diciendo que y en que archivo: nunca se rellenan cifras por defecto. Las diferencias que no impiden
simular (campos nuevos, colocaciones distintas de las de la ROM) se guardan en avisos().

    cifras(fuentes=None)  -> dict (ver CONTRATO.md) mas las claves "botin", "reliquia" y "premios"
    salas(fuentes=None)   -> lista de salas de s_rooms[]
    Mundo(fuentes)        -> salas, grupos y poblacion por sala y bloque

CLI: python datos.py [--fuentes RAIZ]
"""
import argparse
import collections
import json
import re
import runpy
import sys
from pathlib import Path

RAIZ_PROPIA = Path(__file__).resolve().parents[2]
KINDS = ("bebe", "monaguillo", "monja_cera", "exvoto", "ojo", "cireneo", "parroco", "smonja", "abanderado")
RAREZAS = ("COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY")
ESCUELAS = {"RAYO": "Rayo", "EJECUCION": "Ejecución", "PECHO": "Pecho", "GLIFO": "Glifo"}

ENEMY_TYPE = {"bebe": "BEBE", "monaguillo": "MONAGUILLO", "monja_cera": "EXVOTO", "exvoto": "EXVOTO", "ojo": "SHOOTER",
              "cireneo": "CHARGER", "parroco": "PARROCO", "smonja": "MONJA", "abanderado": "ABANDERADO"}
RK_KIND = {"BEBE": "bebe", "MONAGUILLO": "monaguillo", "EXVOTO_PRAY": "monja_cera", "EXVOTO": "exvoto",
           "EXVOTO_GUARD": "exvoto", "OJO": "ojo", "CIRENEO": "cireneo", "PARROCO": "parroco", "MONJA": "smonja"}
# tipo de tools/poster/salas -> kind. "monja" es la de cera si reza (ENC_S_PRAY, vida propia); si no, el Exvoto de la ROM.
SALA_KIND = {"bebe": "bebe", "monaguillo": "monaguillo", "ojo": "ojo", "cireneo": "cireneo", "parroco": "parroco",
             "smonja": "smonja", "abanderado": "abanderado"}
ENC_KIND = {"BEBE": "bebe", "MONAGUILLO": "monaguillo", "OJO": "ojo", "CIRENEO": "cireneo", "PARROCO": "parroco",
            "MONJA": "smonja", "ABANDERADO": "abanderado"}
GRUPOS_FIJOS = ("PARROQUIA", "MISA", "MONJARANA")


class ErrorDatos(Exception):
    pass


M32 = 0xFFFFFFFF


def hash32(v):
    v &= M32
    v ^= v >> 16
    v = (v * 0x7FEB352D) & M32
    v ^= v >> 15
    v = (v * 0x846CA68B) & M32
    v ^= v >> 16
    return v


def room_seed(room):
    return hash32(0x53414C41 + room * 0x9E3779B9) | 1


class Fuentes:
    def __init__(self, raiz=None):
        self.raiz = Path(raiz).resolve() if raiz else RAIZ_PROPIA
        if not (self.raiz / "source").is_dir():
            raise ErrorDatos(f"--fuentes: {self.raiz} no es la raiz del repo (no tiene source/)")
        self._cache = {}
        self.avisos = []

    def aviso(self, texto):
        if texto not in self.avisos:
            self.avisos.append(texto)

    def texto(self, rel):
        if rel not in self._cache:
            f = self.raiz / rel
            if not f.is_file():
                raise ErrorDatos(f"No se encuentra {rel} en {self.raiz}")
            self._cache[rel] = f.read_text(encoding="utf-8", errors="replace")
        return self._cache[rel]

    def buscar(self, rel, patron, que, flags=re.S):
        m = re.search(patron, self.texto(rel), flags)
        if not m:
            raise ErrorDatos(f"No he podido leer {que} en {rel} (raiz {self.raiz}): ha cambiado el formato. Patron: {patron}")
        return m

    def define(self, rel, nombre):
        """#define entero; se toma la primera definicion del archivo."""
        m = self.buscar(rel, r"^\s*#define\s+" + nombre + r"\s+(-?\d+)u?\b", f"#define {nombre}", re.M)
        return int(m.group(1))

    def bloque(self, rel, inicio, que, fin="\n};"):
        t = self.texto(rel)
        i = t.find(inicio)
        if i < 0:
            raise ErrorDatos(f"No he podido leer {que}: no aparece «{inicio}» en {rel} (raiz {self.raiz})")
        j = t.find(fin, i)
        if j < 0:
            raise ErrorDatos(f"No he podido leer {que}: no encuentro el final del bloque en {rel}")
        return t[i + len(inicio):j]


def _fuentes(f):
    return f if isinstance(f, Fuentes) else Fuentes(f)


# ------------------------------------------------------------------ salas
CAMPOS_SALA = {"name", "blocks", "level", "nave", "type", "special_block", "n_doors", "doors", "altar", "chest",
               "prize_min_rar", "key_door", "drops_key", "chapel_gate", "down_exit",
               # campos de la campaña nuevos: declarados conocidos, el simulador no los interpreta
               "gate", "quest", "quest_block", "camp_exit", "locked_door", "prize_mech", "elite", "fixed_block", "fixed_group"}
TIPOS_SALA = {"NORMAL", "PARROQUIA", "MISA", "MONJARANA", "CRIPTA"}


def salas(fuentes=None):
    F = _fuentes(fuentes)
    rel = "source/encounters_act1.c"
    body = F.bloque(rel, "s_rooms[ENC_ROOM_COUNT] = {", "la tabla de salas s_rooms[]")
    body = re.sub(r"//[^\n]*", "", body)
    trozos = re.split(r"\{\s*\.name\s*=", body)[1:]
    if not trozos:
        raise ErrorDatos(f"No he podido leer s_rooms[] en {rel}: ninguna entrada empieza por «{{ .name =»")
    out = []
    for i, ch in enumerate(trozos):
        m = re.match(r'\s*"([^"]+)"', ch)
        if not m:
            raise ErrorDatos(f"s_rooms[{i}]: no he podido leer .name")
        nombre = m.group(1)
        nuevos = set(re.findall(r"\.(\w+)\s*=", ch)) - CAMPOS_SALA
        if nuevos:
            F.aviso(f"s_rooms[{i}] ({nombre}) tiene campos que el simulador no interpreta: {', '.join(sorted(nuevos))}")

        def num(key, obligatorio=False):
            m = re.search(r"\." + key + r"\s*=\s*([^,}]+)", ch)
            if not m:
                if obligatorio:
                    raise ErrorDatos(f"s_rooms[{i}] ({nombre}): falta .{key}")
                return 0
            val = m.group(1).strip()
            partes = [p.strip() for p in val.split("+")]
            if not all(p.isdigit() for p in partes):
                raise ErrorDatos(f"s_rooms[{i}] ({nombre}): .{key} = {val} no es un numero")
            return sum(int(p) for p in partes)

        t = re.search(r"\.type\s*=\s*RT_(\w+)", ch)
        if not t or t.group(1) not in TIPOS_SALA:
            raise ErrorDatos(f"s_rooms[{i}] ({nombre}): .type ausente o desconocido ({t.group(1) if t else None})")
        puertas = []
        for lado, args in re.findall(r"\bD([LRU])\(([^)]*)\)", ch):
            a = [int(x) for x in args.split(",")]
            puertas.append({"lado": lado, "pantalla": a[0] if lado != "U" else 0, "destino": a[-1]})
        nd = num("n_doors")
        if len(puertas) != nd:
            raise ErrorDatos(f"s_rooms[{i}] ({nombre}): .n_doors = {nd} pero he leido {len(puertas)} puertas DL/DR/DU")
        rar = 0
        if ".prize_min_rar" in ch:
            m = re.search(r"\.prize_min_rar\s*=\s*ARPG_RAR_(\w+)", ch)
            if not m or m.group(1) not in RAREZAS:
                raise ErrorDatos(f"s_rooms[{i}] ({nombre}): .prize_min_rar no es un ARPG_RAR_* conocido")
            rar = RAREZAS.index(m.group(1))
        out.append({"nombre": nombre, "bloques": num("blocks", True), "nivel": num("level", True),
                    "nave": num("nave", True), "tipo": t.group(1), "especial": num("special_block"), "puertas": puertas,
                    "altar": num("altar"), "cofre": num("chest"), "premio_min": rar, "da_llave": num("drops_key"),
                    "bajada": num("down_exit")})
    n = None
    for h in sorted((F.raiz / "include").glob("*.h")) + sorted((F.raiz / "source").glob("*.[ch]")):
        m = re.search(r"\bENC_ROOM_COUNT\b\s*=?\s+(\d+)", h.read_text(encoding="utf-8", errors="replace"))
        if m:
            n = int(m.group(1))
            break
    if n is None:
        F.aviso("No he podido leer ENC_ROOM_COUNT: no se comprueba el numero de salas")
    elif n != len(out):
        raise ErrorDatos(f"He leido {len(out)} salas de s_rooms[] pero ENC_ROOM_COUNT = {n}")
    return out


# ------------------------------------------------------------------ grupos y poblacion
def grupos(fuentes=None):
    F = _fuentes(fuentes)
    rel = "source/encounters_act1.c"
    body = F.bloque(rel, "s_groups[G_COUNT] = {", "la tabla de grupos s_groups[]")
    body = re.sub(r"//[^\n]*", "", body)
    out = []
    for ident, nombre, nave, n, partes in re.findall(
            r'\[G_(\w+)\]\s*=\s*\{\s*"([^"]*)",\s*(\d+),\s*(\d+),\s*\{(.*?)\}\s*\}\s*,?[ \t]*\n', body + "\n"):
        pares = re.findall(r"\{\s*RK_(\w+),\s*(\d+)\s*\}", partes + "}")
        if len(pares) != int(n):
            raise ErrorDatos(f"s_groups[G_{ident}]: declara {n} partes y he leido {len(pares)}")
        comp = collections.Counter()
        for rk, c in pares:
            if rk not in RK_KIND:
                raise ErrorDatos(f"s_groups[G_{ident}]: tipo RK_{rk} desconocido para el simulador")
            comp[RK_KIND[rk]] += int(c)
        out.append({"id": ident, "nombre": nombre, "nave": int(nave), "enemigos": dict(comp)})
    declarados = len(re.findall(r"\[G_\w+\]\s*=", body))
    if not out or len(out) != declarados:
        raise ErrorDatos(f"s_groups[]: hay {declarados} grupos y solo he podido leer {len(out)} (ha cambiado el formato)")
    return out


class Mundo:
    """Salas, grupos y poblacion de un arbol de fuentes."""

    def __init__(self, fuentes=None):
        self.F = _fuentes(fuentes)
        self.salas = salas(self.F)
        self.grupos = grupos(self.F)
        self.por_id = {g["id"]: g for g in self.grupos}
        self.dir_salas = self.F.raiz / "tools/poster/salas"
        if not self.dir_salas.is_dir():
            raise ErrorDatos(f"No existe {self.dir_salas}: no puedo leer las colocaciones de las salas")
        self._mano = {}
        self._pob = {}
        self._comprobar_rom()

    def _colocacion(self, i):
        """{bloque: Counter} de tools/poster/salas/sala_NN.py (GRUPOS) o None."""
        if i not in self._mano:
            f = self.dir_salas / f"sala_{i:02d}.py"
            gr = None
            if f.is_file():
                try:
                    gr = runpy.run_path(str(f)).get("GRUPOS")
                except Exception as e:  # el archivo es de otro arbol: decir cual falla
                    raise ErrorDatos(f"No he podido ejecutar {f}: {e!r}") from e
            res = None
            if gr is not None:
                res = collections.defaultdict(collections.Counter)
                try:
                    for g in gr:
                        for m in g["miembros"]:
                            tipo, reposo = m[0], m[3]
                            if tipo == "monja":
                                kind = "monja_cera" if reposo == "reza" else "exvoto"
                            else:
                                kind = SALA_KIND[tipo]
                            res[g["k"]][kind] += 1
                except (KeyError, IndexError, TypeError) as e:
                    raise ErrorDatos(f"{f}: formato de GRUPOS no reconocido ({e!r})") from e
                for k in res:
                    if not 0 <= k < self.salas[i]["bloques"]:
                        raise ErrorDatos(f"{f}: coloca enemigos en el bloque {k} y la sala tiene {self.salas[i]['bloques']}")
                res = {k: dict(v) for k, v in res.items()}
            self._mano[i] = res
        return self._mano[i]

    def grupo_hash(self, i, k, nave=None):
        """Grupo de la lista normal de `nave` para el bloque k (group_of_block de la ROM)."""
        nave = nave or self.salas[i]["nave"]
        lista = [g["id"] for g in self.grupos if g["nave"] == nave and g["id"] not in GRUPOS_FIJOS]
        if not lista:
            raise ErrorDatos(f"No hay grupos normales para la nave {nave} en s_groups[]")
        seed, prev = room_seed(i), None
        for b in range(k + 1):
            cand = [g for g in lista if g != prev] or lista
            prev = cand[hash32(seed ^ ((b * 0x45D9F3B) & M32) ^ 0x47525031) % len(cand)]
        return prev

    def poblacion(self, i):
        """Poblacion normal de la sala: {bloque: {kind: n}} (sin multiplicadores)."""
        if i not in self._pob:
            rd = self.salas[i]
            mano = self._colocacion(i)
            if mano is None:
                self.F.aviso(f"Sala {i} sin GRUPOS en tools/poster/salas: se usa la poblacion generica de la ROM")
                mano = {}
                if rd["tipo"] == "CRIPTA":
                    body = self.F.bloque("source/encounters_act1_tables.h", "s_boss_enemies[] = {", "s_boss_enemies[]")
                    c = collections.Counter(ENC_KIND[e] for e in re.findall(r"\{\s*ENC_E_(\w+),", body))
                    mano = {rd["especial"]: dict(c)}
                else:
                    for k in range(rd["bloques"]):
                        if rd["tipo"] in ("MISA", "MONJARANA"):
                            if k != rd["especial"]:
                                continue
                            g = rd["tipo"]
                        elif rd["tipo"] == "PARROQUIA":
                            g = "PARROQUIA"
                        else:
                            g = self.grupo_hash(i, k)
                        if g not in self.por_id:
                            raise ErrorDatos(f"Sala {i}: no existe el grupo G_{g} en s_groups[]")
                        mano[k] = dict(self.por_id[g]["enemigos"])
            self._pob[i] = mano
        return self._pob[i]

    def _comprobar_rom(self):
        """Compara tools/poster/salas con lo horneado en source/encounters_act1_salas.h y avisa si difieren."""
        f = self.F.raiz / "source/encounters_act1_salas.h"
        if not f.is_file():
            self.F.aviso("No existe source/encounters_act1_salas.h: no se compara la colocacion con la de la ROM")
            return
        t = f.read_text(encoding="utf-8", errors="replace")
        rom = collections.defaultdict(collections.Counter)
        for r, k, body in re.findall(r"s_r(\d+)_b(\d+)_m\[\] = \{(.*?)\n\};", t, re.S):
            for enc, st in re.findall(r"\{\s*ENC_E_(\w+),\s*ENC_S_(\w+),", body):
                kind = ("monja_cera" if st == "PRAY" else "exvoto") if enc == "EXVOTO" else ENC_KIND.get(enc, enc.lower())
                rom[(int(r), int(k))][kind] += 1
        if not rom:
            self.F.aviso("No he podido leer los miembros de source/encounters_act1_salas.h: sin comparacion con la ROM")
            return
        for i, rd in enumerate(self.salas):
            if rd["tipo"] == "CRIPTA" or self._colocacion(i) is None:
                continue
            for k in range(rd["bloques"]):
                a, b = self._colocacion(i).get(k, {}), dict(rom.get((i, k), {}))
                if a != b:
                    self.F.aviso(f"Sala {i} bloque {k}: tools/poster/salas dice {a} y la ROM horneada {b} (se usa poster)")


# ------------------------------------------------------------------ cifras
def _curva(F):
    rel = "source/arpg_progress.c"
    n = F.define(rel, "ARPG_XP_TABLE_LEN")
    body = F.buscar(rel, r"s_arpg_xp_needed\[ARPG_XP_TABLE_LEN\]\s*=\s*\{(.*?)\};", "la curva s_arpg_xp_needed[]").group(1)
    vals = [x.strip() for x in re.sub(r"//[^\n]*", "", body).split(",") if x.strip()]
    if len(vals) != n or not all(v.isdigit() for v in vals):
        raise ErrorDatos(f"Curva de XP: esperaba {n} enteros en s_arpg_xp_needed[] de {rel} y he leido {vals}")
    F.buscar(rel, r"return\s+s_arpg_xp_needed\[idx\];", "que arpg_xp_needed() sigue devolviendo la tabla")
    return [int(v) for v in vals]


def _reliquia(F):
    """Modelo por lineas de source/arpg_inv.c: rareza = numero de lineas (Comun 1, Rara 2, Epica 3, Legendaria sin lineas), cifras en campana
    sobre una media lineal en el nivel, tabla de rareza por tipo de enemigo y pasivas con nivel minimo y peso."""
    rel = "source/arpg_inv.c"
    A = "include/arpg_inv.h"
    filas = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\},\s*//\s*ARPG_LOOT_(\w+)",
                       F.bloque(rel, "s_loot_rarity[5][3] = {", "s_loot_rarity[]"))
    if len(filas) != 5 or any(int(a) + int(b) + int(c) != 100 for a, b, c, _ in filas):
        raise ErrorDatos(f"s_loot_rarity[]: esperaba 5 filas que sumen 100 y he leido {filas}")
    tablas = {n: [int(a), int(b), int(c)] for a, b, c, n in filas}      # [Comun, Rara, Epica] en %
    F.buscar(rel, r"if \(r < w\[0\]\) return ARPG_RAR_COMMON;\s*if \(r < w\[0\] \+ w\[1\]\) return ARPG_RAR_RARE;", "el sorteo de rareza")
    k = int(F.buscar(rel, r"\* lvl \* (\d+) / 100;", "la media de una linea por nivel").group(1))
    F.buscar(rel, r"\(int64_t\)mean_x100 \* \(4000 \+ z\) \+ 200000\) / 400000", "la campana de las cifras (sigma = media/4)")
    F.buscar(rel, r"for \(int i = 0; i < 12; i\+\+\) sum \+= \(int\)\(roll_u32\(rng\) % 1000u\);.*?z < -3000 \? -3000", "la campana de 12 uniformes")
    F.buscar(rel, r"return rarity <= ARPG_RAR_COMMON \? 1 : \(rarity <= ARPG_RAR_RARE \? 2 : 3\);", "lineas por rareza")
    mp = F.buscar(rel, r"% \(rarity == ARPG_RAR_RARE \? (\d+)u : (\d+)u\) == 0\) mech = pick_passive", "probabilidad de pasiva")
    pasiva = {"RARA": int(mp.group(1)), "EPICA": int(mp.group(2))}     # 1 de cada N
    F.buscar(rel, r"const int nlines = arpg_rarity_lines\(rarity\) - \(mech != ARPG_MECH_NONE \? 1 : 0\);", "que la pasiva ocupa una linea")
    m = F.buscar(rel, r"const unsigned total = glifo \? 100u : 80u;.*?r < (\d+)u \? ARPG_SCHOOL_RAYO : \(r < (\d+)u \? ARPG_SCHOOL_EJECUCION"
                      r" : \(r < (\d+)u \? ARPG_SCHOOL_PECHO : ARPG_SCHOOL_GLIFO\)\)", "el reparto del botin por escuela")
    a, b, c = (int(x) for x in m.groups())
    escuela_pesos = {"Rayo": a, "Ejecución": b - a, "Pecho": c - b, "Glifo": 100 - c}     # el Glifo solo cuenta con su tomo (total 80 sin el)
    pasivas = {}
    for mech, esc, nmin, peso in re.findall(r"\{ ARPG_MECH_(\w+),\s*ARPG_SCHOOL_(\w+),\s*(\d+),\s*(\d+) \}",
                                          F.bloque(rel, "s_loot_passives[] = {", "s_loot_passives[]")):
        pasivas.setdefault(ESCUELAS[esc], []).append((mech, int(nmin), int(peso)))
    F.buscar(rel, r"if \(rarity >= ARPG_RAR_LEGENDARY\) \{ roll_legendary\(out, lvl, rng\); return; \}", "que la Legendaria no lleva lineas")
    F.buscar(rel, r"ARPG_SCHOOL_RAYO, ARPG_RAR_LEGENDARY, ARPG_MECH_LANZA\);.*?ARPG_SCHOOL_GLIFO, ARPG_RAR_LEGENDARY, ARPG_MECH_DOBLE_SELLO\);",
             "las legendarias del botin")
    line_names = [n for n in re.findall(r"\bARPG_LINE_(\w+)\b",
                  re.sub(r"//[^\n]*", "", F.bloque(A, "// Tipos de línea de estadística", "enum ARPG_LINE_*"))) if n != "COUNT"]
    rangos_body = re.sub(r"//[^\n]*", "", F.bloque(rel, "s_line_range[ARPG_LINE_COUNT][2] = {", "s_line_range[]"))
    rangos = re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*\}", rangos_body)
    if not line_names or len(rangos) != len(line_names):
        raise ErrorDatos(f"s_line_range[]: esperaba {len(line_names)} pares y he leido {len(rangos)}")
    base = {n: (int(a), int(b)) for n, (a, b) in zip(line_names, rangos)}
    # El Alcance del Rayo tiene su propio rango (s_rayo_range, a un tercio); el de Ejecucion sigue en s_line_range (line_range(school, kind)).
    mr = F.buscar(rel, r"s_rayo_range\[2\] = \{\s*(\d+),\s*(\d+)\s*\};", "el rango del Alcance del Rayo")
    F.buscar(rel, r"kind == ARPG_LINE_RANGE && school == ARPG_SCHOOL_RAYO\) \? s_rayo_range : s_line_range\[kind\]", "el rango por escuela")
    base_rayo = {"RANGE": (int(mr.group(1)), int(mr.group(2)))}
    tope = {"CHARGE": int(F.buscar(rel, r"kind == ARPG_LINE_CHARGE && val > (\d+)", "tope de Carga").group(1)),
            "SPEED": F.define(A, "ARPG_SPEED_CAP_PCT")}
    F.buscar(rel, r"if \(kind == ARPG_LINE_SPEED && val > ARPG_SPEED_CAP_PCT\) val = ARPG_SPEED_CAP_PCT;", "tope de Velocidad")
    t = int(F.buscar(rel, r"kind == ARPG_LINE_WAIT \|\| kind == ARPG_LINE_COST\) && val > (\d+)", "tope de Espera/Coste").group(1))
    tope.update({"WAIT": t, "COST": t})
    lineas = {}
    for esc, var in (("RAYO", "rayo"), ("EJECUCION", "ejec"), ("PECHO", "pecho"), ("GLIFO", "glifo")):
        body = F.buscar(rel, var + r"_lines\[\]\s*=\s*\{(.*?)\};", f"lineas posibles de {esc}").group(1)
        lineas[ESCUELAS[esc]] = re.findall(r"ARPG_LINE_(\w+)", body)
        faltan = [x for x in lineas[ESCUELAS[esc]] if x not in base]
        if faltan:
            raise ErrorDatos(f"Reliquias: sin rango base para las lineas {faltan}")
    F.buscar(rel, r"return \(school == ARPG_SCHOOL_PECHO\) \? 2 : 3;", "numero de engarces por escuela")
    F.buscar(rel, r"return hero >= req;", "requisito de nivel para equipar")
    F.buscar(rel, r"socket <= 0 \? 1 : socket == 1 \? ARPG_SOCKET2_LEVEL : ARPG_SOCKET3_LEVEL", "apertura de engarces")
    return {"tablas_rareza": tablas, "media_x100_por_nivel": k, "prob_pasiva": pasiva, "escuela_pesos": escuela_pesos, "pasivas": pasivas,
            "base": base, "base_rayo": base_rayo, "tope": tope, "lineas": lineas,
            "engarces_nivel": [1, F.define(A, "ARPG_SOCKET2_LEVEL"), F.define(A, "ARPG_SOCKET3_LEVEL")],
            "engarces_max": {"Rayo": 3, "Ejecución": 3, "Glifo": 3, "Pecho": 2},
            "carga_tope_equipo": int(F.buscar(rel, r"if \(cp > (\d+)\) cp = \d+;", "tope de carga equipada").group(1))}


def _botin(F):
    """Probabilidad de soltar, tabla de rareza y nivel extra de cada tipo, de pickups_drop_enemy_loot()."""
    rel = "source/pickups.c"
    body = F.buscar(rel, r"void pickups_drop_enemy_loot\(.*?\n\}", "pickups_drop_enemy_loot()").group(0)

    def b(patron, que):
        m = re.search(patron, body, re.S)
        if not m:
            raise ErrorDatos(f"No he podido leer {que} en pickups_drop_enemy_loot() de {rel}")
        return m
    normal = int(b(r"int chance = (\d+);", "la probabilidad base de botin").group(1))
    medio = int(b(r"int lvl_bonus = (\d+);", "el nivel extra base").group(1))
    b(r"int table = ARPG_LOOT_MEDIO;", "la tabla base")
    b(r"enemy_type == ENEMY_TYPE_ABANDERADO\) return;", "que el Abanderado no suelta botin")
    bebe = b(r"enemy_type == ENEMY_TYPE_BEBE\) \{\s*table = ARPG_LOOT_BEBE;\s*lvl_bonus = (\d+);", "el botin del Bebe")
    m = b(r"\} else if \(enemy_type == ENEMY_TYPE_PARROCO(.*?)\{\s*chance = (\d+);\s*table = ARPG_LOOT_(\w+);\s*"
          r"lvl_bonus = (\d+);", "el botin de los enemigos grandes")
    grandes = ["PARROCO"] + re.findall(r"ENEMY_TYPE_(\w+)", m.group(1))
    out = {}
    for k in KINDS:
        if k == "abanderado":
            continue
        if ENEMY_TYPE[k] in grandes:
            out[k] = {"prob": int(m.group(2)) / 100, "tabla": m.group(3), "rareza_min": 0, "nivel_extra": int(m.group(4))}
        elif k == "bebe":
            out[k] = {"prob": normal / 100, "tabla": "BEBE", "rareza_min": 0, "nivel_extra": int(bebe.group(1))}
        else:
            out[k] = {"prob": normal / 100, "tabla": "MEDIO", "rareza_min": 0, "nivel_extra": medio}
    return out


def _premios(F):
    rel = "source/encounters_act1.c"
    esp = F.buscar(rel, r"if \(is_special_stage\(k\)\) \{.*?prize_relic\(room, (\d+), ARPG_RAR_(\w+),",
                   "el premio de los encuentros especiales")
    jefe = F.buscar(rel, r"RT_CRIPTA && is_boss_stage\(k\)\) \{.*?prize_relic\(room, (\d+), ARPG_RAR_(\w+),",
                    "el premio del jefe de la Cripta")
    F.buscar(rel, r"if \(\(room->type == RT_PARROQUIA \|\| is_special_stage\(k\)\) && mission_at\(k\) < 0\) arpg_add_xp\(ARPG_XP_SPECIAL\);",
             "la XP de encuentro especial")
    F.buscar(rel, r"arpg_add_xp\(ARPG_ROOM_CHEST_XP \+ room->level\);", "la XP del cofre")
    cof = F.buscar(rel, r"arpg_relic_roll\(&chest_relic, arpg_loot_level\(room->level, 0, &chest_rng\), room->prize_min_rar, &chest_rng\);",
                        "la reliquia del cofre (rareza minima de la sala; tabla de cofres)")
    F.buscar(rel, r"room->type == RT_PARROQUIA && !arpg_inv_has_tome\(ARPG_SCHOOL_GLIFO\)", "el tomo de Glifo del cofre")
    return {"especial": {"nivel_extra": int(esp.group(1)), "rareza_min": RAREZAS.index(esp.group(2))},
            "jefe_cripta": {"nivel_extra": int(jefe.group(1)), "rareza_min": RAREZAS.index(jefe.group(2))},
            "cofre_rareza_min": 0}


def cifras(fuentes=None):
    F = _fuentes(fuentes)
    A, HP, G, P, W = ("include/arpg.h", "include/encounters_act1_hp.h", "source/gameplay.c",
                      "source/arpg_progress.c", "source/weapons.c")
    E = "source/encounters_act1.c"
    tuning = F.bloque(G, "g_enemy_tuning[NUM_ENEMY_TYPES] = {", "g_enemy_tuning[]")

    def vida_tuning(tipo):
        m = re.search(r"\[ENEMY_TYPE_" + tipo + r"\] = \{\s*\.max_hp = (\d+),", tuning)
        if not m:
            raise ErrorDatos(f"No he podido leer .max_hp de ENEMY_TYPE_{tipo} en {G}")
        return int(m.group(1))
    override = {}
    for tipo, define in (("EXVOTO", "EXVOTO"), ("MONAGUILLO", "MONAGUILLO"), ("CHARGER", "CIRENEO"),
                         ("SHOOTER", "OJO"), ("ABANDERADO", "ABANDERADO")):
        F.buscar(E, r"g_enemy_tuning\[ENEMY_TYPE_" + tipo + r"\]\.max_hp = [^;]*ENC_HP_" + define, f"vida de {tipo} en enc_init")
        override[tipo] = F.define(HP, "ENC_HP_" + define)
    F.buscar(E, r"kind->guard == 2 && type == ENEMY_TYPE_EXVOTO\) e->max_hp = ARPG_MONJA_HP", "la vida de la Monja de cera")
    vida = {k: override.get(ENEMY_TYPE[k]) or vida_tuning(ENEMY_TYPE[k]) for k in KINDS}
    vida["monja_cera"] = F.define(A, "ARPG_MONJA_HP")

    xp, dano = {}, {}
    for k in KINDS:
        t = ENEMY_TYPE[k]
        if t == "ABANDERADO":
            xp[k] = F.define(A, "ARPG_XP_BOSS")
        else:
            m = F.buscar(P, r"case ENEMY_TYPE_" + t + r":\s*base = BAL_AT\(xp, enemy_type, (ARPG_XP_\w+)\);", f"XP de {t}")
            xp[k] = F.define(A, m.group(1))
        m = F.buscar(G, r"case ENEMY_TYPE_" + t + r":\s*return (ARPG_DMG_\w+);", f"daño de {t}")
        dano[k] = F.define(A, m.group(1))
    F.buscar(P, r"return base;", "que la XP por enemigo es plana")

    arma = F.bloque(W, "g_weapon_tuning[NUM_WEAPON_TYPES] = {", "g_weapon_tuning[]")

    def num_arma(campo):
        m = re.search(r"\." + campo + r" = (\d+)", arma)
        if not m:
            raise ErrorDatos(f"No he podido leer .{campo} del Rayo en {W}")
        return int(m.group(1))
    combo = [F.define("include/punch.h", "PUNCH_DAMAGE_" + s) for s in ("A", "B", "HOOK")]
    umbral = int(F.buscar(G, r"e->hp \* (\d+) <= e->max_hp", "el umbral de tambaleo").group(1))

    heal_pct, heal_per = F.define(A, "ARPG_EXVOTO_HEAL_PCT"), F.define(A, "ARPG_EXVOTO_HEAL_PERIOD")
    ficha = F.buscar(E, r"static const BossDef s_abanderado_def = \{(.*?)\n\};", "la ficha del Abanderado").group(1)
    fases = re.search(r"\.phase_pct = \{([^}]*)\}", ficha)
    if not fases:
        raise ErrorDatos("No he podido leer .phase_pct del Abanderado")
    esc_body = F.buscar(E, r"s_abanderado_escort\[\] = \{(.*?)\n\};", "la escolta del Abanderado").group(1)
    esc = re.findall(r"\{ ENEMY_TYPE_(\w+), (\d+), (\d+),", esc_body)
    if not esc:
        raise ErrorDatos("Escolta del Abanderado: formato no reconocido")
    inv = {"SHOOTER": "ojo", "CHARGER": "cireneo", "MONAGUILLO": "monaguillo", "BEBE": "bebe", "EXVOTO": "exvoto"}
    charco = F.buscar("source/enemy_ai.c", r"for \(int k = 0; k < (\d+) && live < g_abanderado_max_mona", "monaguillos por charco")
    tope = F.buscar(E, r"boss_mona_cap\(int n\) \{ return n == 0 \? (\d+)", "tope de monaguillos")

    premios = _premios(F)
    return {
        "fuentes": str(F.raiz),
        "vida_enemigo": vida, "xp_enemigo": xp, "dano_enemigo": dano,
        "xp_especial": F.define(A, "ARPG_XP_SPECIAL"), "xp_jefe": F.define(A, "ARPG_XP_BOSS"),
        "xp_cofre_base": F.define(A, "ARPG_ROOM_CHEST_XP"),
        "curva_rom": _curva(F),
        "heroe": {"vida_base": F.define(A, "ARPG_HP_BASE"), "vida_por_nivel": F.define(A, "ARPG_HP_PER_LEVEL"),
                  "mana_base": F.define(A, "ARPG_MANA_BASE"), "mana_por_nivel": F.define(A, "ARPG_MANA_PER_LEVEL"),
                  "regen_mana_por_s": 60 / F.define(A, "ARPG_MANA_REGEN_FRAMES"),
                  "velocidad_px_s": F.define("source/main.c", "PLAYER_SPEED") * 60 / 256},
        "rayo": {"dano": F.define(A, "ARPG_RAY_DAMAGE"), "mana": F.define(A, "ARPG_RAY_COST"),
                 "alcance_px": num_arma("projectile_range"), "carga_s": num_arma("aim_min_frames") / 60},
        "puno": {"combo_dano": combo},
        "remate": {"prob_vida": F.define(A, "ARPG_REMATE_HP_CHANCE") / 100, "vida": F.define(A, "ARPG_REMATE_HP"),
                   "prob_mana": F.define(A, "ARPG_REMATE_MANA_CHANCE") / 100, "mana": F.define(A, "ARPG_REMATE_MANA"),
                   "pct_vida": F.define(A, "ARPG_REMATE_HP_PCT"), "pct_mana": F.define(A, "ARPG_REMATE_MANA_PCT"),   # el remate del juego: siempre, en % del maximo
                   "umbral_tambaleo": 1 / umbral},
        "monja_cura_pct_s": heal_pct * 60 / heal_per,
        "abanderado": {"vida": vida["abanderado"], "fases": [int(x) for x in fases.group(1).split(",")],
                       "invoca_cada_s": F.define("include/gameplay.h", "ABANDERADO_SUMMON_FRAMES") / 60,
                       "monaguillos_por_charco": int(charco.group(1)), "tope_monaguillos": int(tope.group(1)),
                       "escolta": {inv[t]: int(n) for t, n, _ in esc},
                       "reaparece_s": int(esc[0][2]) / 60, "dano_contacto": dano["abanderado"]},
        "botin": _botin(F), "reliquia": _reliquia(F), "premios": premios,
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--fuentes", help="raiz del repo a leer (por defecto este worktree)")
    a = ap.parse_args()
    try:
        F = Fuentes(a.fuentes)
        c = cifras(F)
        Mundo(F)
    except ErrorDatos as e:
        sys.exit(f"ERROR (datos): {e}")
    print(json.dumps(c, ensure_ascii=False, indent=1))
    for av in F.avisos:
        print("AVISO:", av, file=sys.stderr)


if __name__ == "__main__":
    main()
