#!/usr/bin/env python3
"""Combate, jefes y duraciones del simulador de campaña (ver CONTRATO.md).

Modelo de valor esperado: las cantidades de enemigos pueden ser fraccionarias.
Todos los supuestos están en parametros.json; las cifras del juego, en datos.cifras().
"""
import argparse
import copy
import json
import math
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
JEFES_EN_CIFRAS = ("abanderado",)
CLAVES_EQUIPO = ("rayo_dano_pct", "rayo_carga_pct", "ejec_dano_pct", "vida_extra", "mana_extra", "regen_pct")
NOMBRES = {"cireneo": "Cireneo", "monaguillo": "Monaguillo", "ojo": "Ojo"}


def cargar_parametros(ruta=None):
    with open(ruta or os.path.join(AQUI, "parametros.json"), encoding="utf-8") as f:
        return json.load(f)


def _frac(v):
    """Acepta 60 o 0.6."""
    return v / 100.0 if v > 1 else float(v)


def _golpe_combo(c):
    """Daño del combo de puños: datos.py lo da como lista de golpes."""
    v = c["puno"]["combo_dano"]
    return sum(v) if isinstance(v, (list, tuple)) else v


def _eq(equipo):
    return {k: float((equipo or {}).get(k, 0)) for k in CLAVES_EQUIPO}


class Modelo:
    def __init__(self, cifras, p):
        self.c = cifras
        self.p = p
        self.cm = p["combate"]
        r = cifras["remate"]
        self.p_mana = _frac(r["prob_mana"])
        self.remate_mana = r["mana"]
        self.remate_mana_pct = r.get("pct_mana")      # el remate del juego da siempre este % del maná máximo (sin sorteo)
        self.monja_cura = _frac(cifras["monja_cura_pct_s"])

    # ---------- héroe ----------
    def dano_rayo(self, eq):
        return self.c["rayo"]["dano"] * (1 + eq["rayo_dano_pct"] / 100)

    def t_rayo(self, eq):
        return self.c["rayo"]["carga_s"] / (1 + eq["rayo_carga_pct"] / 100) + self.cm["t_rayo_extra_s"]

    def dps_puno(self, eq):
        return _golpe_combo(self.c) / self.cm["t_combo_puno_s"] * (1 + eq["ejec_dano_pct"] / 100)

    def regen(self, eq):
        return self.c["heroe"]["regen_mana_por_s"] * (1 + eq["regen_pct"] / 100)

    def mana_max(self, nivel, eq):
        h = self.c["heroe"]
        return h["mana_base"] + h["mana_por_nivel"] * (nivel - 1) + eq["mana_extra"]

    def vida_max(self, nivel, eq):
        h = self.c["heroe"]
        return h["vida_base"] + h["vida_por_nivel"] * (nivel - 1) + eq["vida_extra"]

    # ---------- un enemigo ----------
    def _plan_rayo(self, vida, eq):
        """(rayos, hay_remate, segundos) contra un enemigo."""
        dano = self.dano_rayo(eq)
        if dano >= vida:
            return 1, False, self.t_rayo(eq)
        n = math.ceil(self.cm["fraccion_vida_antes_de_remate"] * vida / dano - 1e-9)
        remate = n * dano < vida
        return n, remate, n * self.t_rayo(eq) + (self.cm["t_remate_s"] if remate else 0)

    def _plan_puno(self, kind, vida, eq):
        """(hay_remate, segundos) a puñetazos."""
        golpe = _golpe_combo(self.c) * (1 + eq["ejec_dano_pct"] / 100)
        mult = self.cm["parroco_mult_puno"] if kind == "parroco" else 1
        dps = self.dps_puno(eq) * mult
        if golpe * mult >= vida:
            return False, vida / dps
        return True, self.cm["fraccion_vida_antes_de_remate"] * vida / dps + self.cm["t_remate_s"]

    # ---------- un grupo ----------
    def grupo(self, enemigos, nivel, eq, mana):
        """Mata un grupo. Devuelve (segundos de matar sin el fijo, maná al acabar, detalle)."""
        tope = self.mana_max(nivel, eq)
        coste = self.c["rayo"]["mana"]
        regen = self.regen(eq)
        planes = []
        for kind, n in enemigos.items():
            if n <= 0 or kind in JEFES_EN_CIFRAS:
                continue
            vida = self.c["vida_enemigo"][kind]
            nr, rem_r, tr = self._plan_rayo(vida, eq)
            rem_p, tp = self._plan_puno(kind, vida, eq)
            inmune = kind == "parroco" and self.cm["parroco_inmune_rayo"]
            ahorro = (tp - tr) / (nr * coste)
            planes.append((0 if kind == "monja_cera" else 1, -ahorro, kind, n, vida, nr, rem_r, tr, rem_p, tp, inmune))
        planes.sort()
        t = 0.0
        rayos = 0.0
        t_puno = 0.0
        for _, _, kind, n, vida, nr, rem_r, tr, rem_p, tp, inmune in planes:
            resto = float(n)
            while resto > 1e-9:
                u = min(1.0, resto)
                resto -= u
                necesita = u * nr * coste
                f = 0.0 if inmune else min(1.0, mana / necesita)
                dt = u * (f * tr + (1 - f) * tp)
                # Otras monjas vivas curan a la que se está matando (la primera de la cola va primero).
                if kind == "monja_cera" and resto > 0:
                    dt *= 1 + self.monja_cura * min(1.0, resto) * dt / u
                premio = self.remate_mana_pct * tope / 100 if self.remate_mana_pct else self.p_mana * self.remate_mana
                gana = u * premio * (f * rem_r + (1 - f) * rem_p)
                mana = min(tope, max(0.0, mana - f * necesita) + regen * dt + gana)
                t += dt
                rayos += u * f * nr
                t_puno += u * (1 - f) * tp
        return t, mana, {"rayos": rayos, "s_a_punos": t_puno}

    def grupos(self, lista, nivel, eq, mana, combate_x):
        """Varios grupos seguidos: (segundos con ritmo, maná al acabar)."""
        total = 0.0
        fijo = self.cm["t_fijo_grupo_s"]
        for g in lista:
            en = {k: v for k, v in g.get("enemigos", {}).items() if v > 0 and k not in JEFES_EN_CIFRAS}
            if not en:
                continue
            # Un grupo "fraccionario" de menos de un enemigo no paga el tiempo fijo entero.
            peso = min(1.0, sum(en.values()))
            mana = min(self.mana_max(nivel, eq), mana + self.regen(eq) * fijo * peso)
            t, mana, _ = self.grupo(en, nivel, eq, mana)
            total += t * combate_x + fijo * peso
        return total, mana


# ---------- jefes ----------
def _indice_grupo_del_jefe(res, paso):
    """Índice, en paso["grupos"], del grupo que ya va dentro del combate del jefe (o None).

    El simulador lo lista en el paso del jefe: el grupo especial (jefe de grupo), el jefe con su escolta
    inicial (Abanderado) o la escolta del bloque del jefe inventado (Prisionero).
    """
    ficha = res["propuesta"]["jefes"].get(paso.get("jefe"), {})
    grupos = paso.get("grupos") or []
    for i, g in enumerate(grupos):
        en = {k: v for k, v in g["enemigos"].items() if v > 0}
        if ficha.get("de_la_rom"):
            es = "abanderado" in en
        elif "bloque" in ficha:
            es = g.get("bloque") == ficha["bloque"]
        elif ficha.get("grupo"):
            # La galería del grupo especial solo tiene ese grupo; si hubiera más, el pequeño con la Súper Monja.
            es = len(grupos) == 1 or ("smonja" in en and sum(en.values()) <= 12)
        else:
            es = False
        if es:
            return i
    return None


def _grupo_de_jefe(res, p, jefe_id):
    """(nombre, composición) de un jefe que es un grupo: la "escolta" de su ficha en el resultado (lo que
    de verdad está colocado en la sala); si no viene, la de su paso y, como reserva, la de parametros."""
    nombre = res["propuesta"]["jefes"].get(jefe_id, {}).get("grupo")
    if not nombre:
        return None, None
    fichas = res.get("jefes") or []
    if isinstance(fichas, dict):
        fichas = fichas.get("principal", [])
    for ruta in res["rutas"].values():
        fichas = list(fichas) + list(ruta.get("jefes") or [])
    for j in fichas:
        if j["id"] == jefe_id and j.get("escolta"):
            return nombre, {k: v for k, v in j["escolta"].items() if v > 0}
    for ruta in res["rutas"].values():
        for paso in ruta["pasos"]:
            if paso.get("jefe") == jefe_id:
                i = _indice_grupo_del_jefe(res, paso)
                if i is not None:
                    return nombre, {k: v for k, v in paso["grupos"][i]["enemigos"].items() if v > 0}
    return nombre, p["grupos_jefe"][nombre]


def _ficha(res, jefe):
    """Vida, escolta, fases y daño de contacto de un jefe con vida propia."""
    prop = res["propuesta"]["jefes"].get(jefe["id"], {})
    return prop, bool(prop.get("de_la_rom"))


def _combate_jefe(m, res, jefe, nivel, eq, uptime=None, vida=None):
    """Duración y supervivencia de un jefe con un nivel y un equipo dados."""
    pj = m.p["jefe"]
    uptime = pj["uptime"] if uptime is None else uptime
    nombre_grupo, comp = _grupo_de_jefe(res, m.p, jefe["id"])
    prop, de_rom = _ficha(res, jefe)
    det = {"uptime": uptime}
    if comp:
        # Combate de grupo: mismo modelo que un grupo normal, depósito de maná lleno y ritmo normal.
        x = m.p["ritmos"]["normal"]["combate_x"]
        # La sensibilidad de uptime escala la parte de matar respecto al 0,5 de referencia.
        x *= pj["uptime"] / uptime
        escala = prop.get("vida_x", 1.0) if vida is None else vida / sum(m.c["vida_enemigo"][k] * n for k, n in comp.items())
        t, _, d = m.grupo(comp, nivel, eq, m.mana_max(nivel, eq))
        duracion = t * x * escala + m.cm["t_fijo_grupo_s"]
        vida_total = sum(m.c["vida_enemigo"][k] * n for k, n in comp.items()) * escala
        mezcla = dict(comp)
        dano = {k: m.c["dano_enemigo"][k] for k in mezcla}
        det.update(tipo="grupo", grupo=nombre_grupo, composicion=comp, rayos=round(d["rayos"], 1),
                   dps_medio=round(vida_total / duracion, 1))
    else:
        ab = m.c.get("abanderado", {})
        if vida is None:
            vida = (ab["vida"] if de_rom else (jefe.get("vida") or prop["vida"])) * prop.get("vida_x", 1.0)
        escolta = (ab.get("escolta") if de_rom else None) or jefe.get("escolta") or prop.get("escolta") or {}
        fases = ab.get("fases", 3) if de_rom else 1
        fases = len(fases) if isinstance(fases, (list, tuple)) else int(fases)
        dano_rayo = m.dano_rayo(eq)
        t_rayo = m.t_rayo(eq)
        ingreso = m.regen(eq) + pj["mana_neto_esbirros_por_s"]
        rayos_s = min(ingreso / m.c["rayo"]["mana"], uptime / t_rayo)
        t_puno = max(0.0, uptime - rayos_s * t_rayo)
        dps_total = rayos_s * dano_rayo + t_puno * m.dps_puno(eq)
        # La escolta del Abanderado reaparece (se lleva una parte fija del daño); la de un jefe inventado
        # es un grupo que se mata una sola vez, salvo que parametros.json diga lo contrario.
        reaparece = bool(escolta) and (de_rom or pj["escolta_inventada_reaparece"])
        frac = pj["fraccion_dps_escolta"] if reaparece else 0.0
        dps = dps_total * (1 - frac)
        vida_una_vez = 0.0 if reaparece else sum(m.c["vida_enemigo"][k] * n for k, n in escolta.items())
        pausas = (fases - 1) * pj["pausa_cambio_fase_s"]
        duracion = vida / dps + vida_una_vez / dps_total + pausas
        vida_total = vida
        mezcla = {jefe["id"]: 1}
        mezcla.update(escolta)
        if de_rom:
            contacto = ab.get("dano_contacto", m.c["dano_enemigo"].get("abanderado"))
        else:
            contacto = m.c["dano_enemigo"][prop.get("contacto_como") or pj["jefe_inventado_contacto_como"]]
        if de_rom:
            mezcla["monaguillo"] = mezcla.get("monaguillo", 0) + pj["monaguillos_vivos_medios"]
        dano = {k: m.c["dano_enemigo"].get(k, contacto) for k in mezcla}
        dano[jefe["id"]] = contacto
        det.update(tipo="jefe", dps_total=round(dps_total, 1), dps_al_jefe=round(dps, 1),
                   dps_a_escolta=round(dps_total - dps, 1), rayos_por_s=round(rayos_s, 3),
                   rayos_totales_al_jefe=round(rayos_s * (1 - frac) * vida / dps, 1),
                   fraccion_dano_de_rayo=round(rayos_s * dano_rayo / dps_total, 2),
                   ingreso_mana_s=round(ingreso, 2), pausas_fase_s=pausas, escolta=escolta,
                   escolta_reaparece=reaparece, s_en_la_escolta=round(duracion - vida / dps_total - pausas, 1))
        if reaparece:
            reap = ab.get("reaparece_s", 4.0)
            reap = reap if isinstance(reap, (int, float)) else 4.0
            vida_esc = sum(m.c["vida_enemigo"][k] * n for k, n in escolta.items())
            det["dps_para_matar_toda_la_escolta"] = round(vida_esc / reap, 1)
        # Lo que daría empezar con el depósito de maná lleno (no entra en la cifra principal).
        regalo = m.mana_max(nivel, eq) / m.c["rayo"]["mana"] * dano_rayo * (1 - frac)
        det["duracion_con_mana_inicial_s"] = round(max(0.0, vida - regalo) / dps + pausas, 1)
    golpe = sum(dano[k] * n for k, n in mezcla.items()) / sum(mezcla.values())
    vida_ef = m.vida_max(nivel, eq) + pj["curacion_por_s"] * duracion
    golpes = vida_ef / golpe
    det.update(golpe_medio=round(golpe, 1), vida_jefe=round(vida_total))
    return {"duracion_s": duracion, "vida_efectiva": vida_ef, "golpes_que_aguanta": golpes,
            "golpe_limite_s": duracion / golpes, "vida": vida_total, "detalle": det}


def _vida_para_limite(m, res, jefe, nivel, eq, limite):
    """Vida del jefe con la que el golpe límite es exactamente `limite` (bisección)."""
    base = _combate_jefe(m, res, jefe, nivel, eq)["vida"]
    lo, hi = 1.0, base * 40
    for _ in range(60):
        med = (lo + hi) / 2
        if _combate_jefe(m, res, jefe, nivel, eq, vida=med)["golpe_limite_s"] > limite:
            hi = med
        else:
            lo = med
    if lo >= base * 39 or lo <= 2:
        return None
    return lo


def _n(x, dec=0):
    return f"{x:.{dec}f}".replace(".", ",")


def _mmss(s):
    s = int(round(s))
    return f"{s // 60}:{s % 60:02d} min" if s >= 60 else f"{s} s"


def _analiza_jefe(m, res, jefe):
    pj = m.p["jefe"]
    nivel = jefe["nivel"]
    eq = _eq(jefe.get("equipo"))
    eq_mala = _eq(jefe.get("equipo_mala_suerte") or jefe.get("equipo"))
    a = _combate_jefe(m, res, jefe, nivel, eq)
    mala = _combate_jefe(m, res, jefe, nivel, eq_mala)
    t1, t2 = pj["intervalo_golpe_primer_intento_s"], pj["intervalo_golpe_aprendido_s"]
    x, xm = a["golpe_limite_s"], mala["golpe_limite_s"]
    vencible, duro = x <= t2, x > t1
    vida_dura = _vida_para_limite(m, res, jefe, nivel, eq, t1)
    vida_tope = _vida_para_limite(m, res, jefe, nivel, eq, t2)

    mas_nivel = _combate_jefe(m, res, jefe, nivel + 1, eq)
    eq_rel = dict(eq, rayo_dano_pct=eq["rayo_dano_pct"] + pj["reliquia_mejor_rayo_pct"])
    mejor_rel = _combate_jefe(m, res, jefe, nivel, eq_rel)
    menos_vida = _combate_jefe(m, res, jefe, nivel, eq, vida=a["vida"] * 0.8)
    palancas = {
        "jefe_con_20pct_menos_vida": menos_vida, "un_nivel_mas": mas_nivel, "mejor_reliquia": mejor_rel,
    }

    if not vencible:
        v = "Demasiado duro: ni aprendido se vence."
    elif duro:
        v = "Muy duro a la primera y vencible una vez aprendido (lo que se busca)."
    else:
        v = "No es muy duro: se puede ganar a la primera."
    v += (f" La pelea dura {_mmss(a['duracion_s'])}; con nivel {nivel} aguantas {_n(a['golpes_que_aguanta'], 1)} golpes,"
          f" así que ganas si te alcanzan como mucho una vez cada {_n(x, 1)} s"
          f" (sin aprenderlo te alcanzan cada {_n(t1)} s; aprendido, cada {_n(t2)} s).")
    mv = "también lo vence" if xm <= t2 else "ya no puede vencerlo"
    v += f" Con mala suerte en el botín hace falta una vez cada {_n(xm, 1)} s: {mv}."
    if vida_dura and vida_tope:
        que = "la vida total del grupo" if a["detalle"]["tipo"] == "grupo" else "la vida del jefe"
        v += (f" Lo que más pesa es {que} (hoy {_n(a['vida'])}): queda «duro pero vencible» entre"
              f" {_n(vida_dura)} y {_n(vida_tope)}.")
    v += (f" Un nivel más deja el límite en {_n(mas_nivel['golpe_limite_s'], 1)} s y una reliquia con"
          f" +{pj['reliquia_mejor_rayo_pct']} % de rayo en {_n(mejor_rel['golpe_limite_s'], 1)} s.")

    det = dict(a["detalle"])
    det["sensibilidad_uptime"] = []
    for u in pj["uptime_sensibilidad"]:
        s = _combate_jefe(m, res, jefe, nivel, eq, uptime=u)
        det["sensibilidad_uptime"].append({
            "uptime": u, "duracion_s": round(s["duracion_s"], 1), "golpe_limite_s": round(s["golpe_limite_s"], 2),
            "vencible": s["golpe_limite_s"] <= t2, "muy_duro_a_la_primera": s["golpe_limite_s"] > t1})
    det["mala_suerte_duracion_s"] = round(mala["duracion_s"], 1)
    det["vida_jefe_para_duro"] = round(vida_dura) if vida_dura else None
    det["vida_jefe_maxima_vencible"] = round(vida_tope) if vida_tope else None
    det["palancas"] = {k: {"duracion_s": round(c["duracion_s"], 1), "golpe_limite_s": round(c["golpe_limite_s"], 2)}
                       for k, c in palancas.items()}
    prop = res["propuesta"]["jefes"].get(jefe["id"], {})
    es_final = prop.get("momento") == "final"
    fallos = {r: ((c["fallos_por_jefe_duro"] if es_final else c.get("fallos_por_miniboss_duro", c["fallos_por_jefe_duro"])) if duro else 0)
              for r, c in m.p["ritmos"].items()}
    return {"id": jefe["id"], "nombre": jefe["nombre"], "nivel": nivel,
            "duracion_s": round(a["duracion_s"], 1), "vida_efectiva": round(a["vida_efectiva"]),
            "golpes_que_aguanta": round(a["golpes_que_aguanta"], 1), "golpe_limite_s": round(x, 2),
            "golpe_limite_mala_suerte_s": round(xm, 2), "intentos_fallidos": fallos,
            "vencible": vencible, "muy_duro_a_la_primera": duro, "veredicto": v, "detalle": det}


# ---------- recorrido ----------
def _equipo_por_paso(ruta, jefes):
    """Equipo (mediana) en cada paso: el del paso si viene; si no, interpolado desde cero entre los jefes."""
    anclas = [(0, _eq(None))]
    for j in sorted(jefes, key=lambda j: j["paso"]):
        anclas.append((j["paso"], _eq(j.get("equipo"))))
    salida = []
    for i, paso in enumerate(ruta["pasos"]):
        if paso.get("equipo"):
            salida.append(_eq(paso["equipo"]))
            continue
        a = max((x for x in anclas if x[0] <= i), key=lambda x: x[0])
        despues = [x for x in anclas if x[0] > i]
        if not despues:
            salida.append(a[1])
            continue
        b = min(despues, key=lambda x: x[0])
        f = (i - a[0]) / (b[0] - a[0])
        salida.append({k: a[1][k] + (b[1][k] - a[1][k]) * f for k in CLAVES_EQUIPO})
    return salida


def _grupos_del_paso(res, paso):
    """Grupos normales del paso: sin el que ya cuenta dentro del combate del jefe."""
    grupos = list(paso.get("grupos") or [])
    if not grupos and paso.get("enemigos"):
        grupos = [{"bloque": 0, "enemigos": dict(paso["enemigos"])}]
    if paso.get("jefe"):
        i = _indice_grupo_del_jefe(res, paso)
        if i is not None:
            del grupos[i]
    return grupos


def _simula_ritmo(m, res, ruta, jefes, analisis, nombre_ritmo):
    cfg = m.p["ritmos"][nombre_ritmo]
    equipos = _equipo_por_paso(ruta, jefes)
    info_jefe = {j["id"]: j for j in jefes}
    info_analisis = {a["id"]: a for a in analisis}
    misiones_def = {md["id"]: md for md in res["propuesta"].get("misiones", [])}
    tot = {k: 0.0 for k in ("andar_s", "combate_s", "jefes_s", "muertes_s", "otros_s")}
    por_mision = {}
    tramo_esp_acc = {}
    orden = []
    linea = []
    t = 0.0
    mana = None
    mision_actual = None
    huida_retardo_aplicado = set()
    pasos = ruta["pasos"]
    for i, paso in enumerate(pasos):
        mid = paso["mision"]
        md = misiones_def.get(mid, {})
        nivel, eq = paso["nivel"], equipos[i]
        if mid not in por_mision:
            por_mision[mid] = {"id": mid, "total_s": 0.0, "andar_s": 0.0, "combate_s": 0.0}
            tramo_esp_acc[mid] = 0.0
            orden.append(mid)
        if mid != mision_actual:
            mision_actual, mana = mid, m.mana_max(nivel, eq)  # se sale del campamento con el depósito lleno
        d = {k: 0.0 for k in tot}
        modo_paso = paso.get("modo", "normal")
        if modo_paso == "pacifista":
            if paso.get("jefe"):
                sala_info = (res.get("salas") or {}).get(str(paso["sala"]), {})
                n_bloques = max(1, int(sala_info.get("bloques", 1)))
                factor_esq = 1.0 + 0.20 * max(0, n_bloques - 1) / n_bloques
            else:
                factor_esq = 1.20
        else:
            factor_esq = 1.0
        d["andar_s"] = paso["andar_s"] * cfg["andar_x"] * factor_esq
        if modo_paso == "huida_terror" and mid not in huida_retardo_aplicado:
            huida_retardo_aplicado.add(mid)
            rc = (res.get("propuesta") or {}).get("rejas_cierre") or {}
            ht = rc.get("huida_terror") or {}
            if "rejas_retardo" in ht and "retardo_por_reja_s" in ht:
                retardo_s = float(ht["rejas_retardo"]) * float(ht["retardo_por_reja_s"])
            else:
                retardo_s = 12.0
            d["andar_s"] += retardo_s
        mana = min(m.mana_max(nivel, eq), mana + m.regen(eq) * d["andar_s"])
        if modo_paso == "pacifista":
            d["combate_s"] = 0.0
        elif modo_paso == "huida_terror":
            gr_huida = _grupos_del_paso(res, paso) or paso.get("grupos_tapones") or []
            d["combate_s"], mana = m.grupos(gr_huida, nivel, eq, mana, cfg["combate_x"])
            d["combate_s"] *= 0.35
        else:
            d["combate_s"], mana = m.grupos(_grupos_del_paso(res, paso), nivel, eq, mana, cfg["combate_x"])
            if modo_paso == "contrarreloj":
                d["combate_s"] *= 0.25
        d["otros_s"] = cfg["s_por_reliquia"] * len(paso.get("equipa") or [])
        jid = paso.get("jefe")
        if jid and jid in info_jefe:
            j, a = info_jefe[jid], info_analisis[jid]
            dur = a["duracion_s"]
            if a["detalle"]["tipo"] == "grupo":
                # El análisis va a ritmo normal; aquí se ajusta al ritmo pedido (el tiempo fijo no cambia).
                fijo = m.cm["t_fijo_grupo_s"]
                dur = (dur - fijo) * cfg["combate_x"] / m.p["ritmos"]["normal"]["combate_x"] + fijo
            d["jefes_s"] = dur
            fallos = a["intentos_fallidos"][nombre_ritmo]
            if fallos:
                vuelta = j.get("vuelta_tras_morir") or {}
                eq_j = _eq(j.get("equipo"))
                t_grupos, _ = m.grupos(vuelta.get("grupos") or [], j["nivel"], eq_j,
                                       m.mana_max(j["nivel"], eq_j), cfg["combate_x"])
                d["muertes_s"] = fallos * (m.p["jefe"]["fraccion_intento_fallido"] * dur
                                           + vuelta.get("andar_s", 0) * cfg["andar_x"] + t_grupos)
            mana = 0.0
        ultimo = i + 1 == len(pasos) or pasos[i + 1]["mision"] != mid
        # Una opcional hecha al final puede reabrir una misión: el campamento se cobra una sola vez.
        if ultimo and not any(q["mision"] == mid for q in pasos[i + 1:]):
            d["otros_s"] += cfg["s_campamento_por_mision"]
        for k in tot:
            tot[k] += d[k]
        paso_s = sum(d.values())
        t += paso_s
        por_mision[mid]["total_s"] += paso_s
        por_mision[mid]["andar_s"] += d["andar_s"]
        por_mision[mid]["combate_s"] += d["combate_s"]
        tramo_esp = md.get("tramo_especial", "todo")
        if md.get("modo", "normal") != "normal" and (tramo_esp == "todo" or paso["tramo"] == tramo_esp):
            tramo_esp_acc[mid] += d["andar_s"] + d["combate_s"] + d["jefes_s"]
        item_t = {"paso": paso.get("i", i), "t_s": round(t, 1)}
        if d["jefes_s"]:
            # Inicio de la pelea que cuenta (antes de reliquias y campamento) y su duracion: sirve a las novedades de fase.
            item_t["jefe_ini_s"] = round(t - d["otros_s"] - d["jefes_s"], 1)
            item_t["jefe_s"] = round(d["jefes_s"], 1)
        linea.append(item_t)
    salida = {"total_s": round(t, 1)}
    salida.update({k: round(v, 1) for k, v in tot.items()})
    lista_m = []
    for mid in orden:
        item = {k: (round(v, 1) if k != "id" else v) for k, v in por_mision[mid].items()}
        md = misiones_def.get(mid, {})
        if md.get("modo", "normal") != "normal":
            item["tramo_especial_s"] = round(tramo_esp_acc[mid], 1)
        if md.get("limite_s") is not None:
            item["limite_s"] = md["limite_s"]
            item["cumple_limite"] = tramo_esp_acc[mid] <= md["limite_s"]
        lista_m.append(item)
    salida["por_mision"] = lista_m
    salida["linea_tiempo"] = linea
    return salida


def _novedades(res, ruta, est):
    fichas = {n["nombre"]: n for n in res["propuesta"].get("novedades", [])}
    fin = {x["paso"]: x["t_s"] for x in est["linea_tiempo"]}
    peleas = {x["paso"]: x for x in est["linea_tiempo"] if "jefe_s" in x}
    lista = []
    previo = 0.0
    for i, paso in enumerate(ruta["pasos"]):
        t_fin = fin[paso.get("i", i)]
        for nov in paso.get("novedades") or []:
            nombre = nov if isinstance(nov, str) else nov["nombre"]
            f = fichas.get(nombre, {})
            t = previo if f.get("momento") == "entrar" else t_fin
            if f.get("momento") == "jefe_fase":
                # Cambio de fase del jefe: reparto uniforme de la pelea entre sus fases (de la ficha: «fases»).
                pe = peleas.get(paso.get("i", i))
                if pe:
                    t = pe["jefe_ini_s"] + pe["jefe_s"] * (f["fase"] - 1) / f["fases"]
            lista.append({"nombre": nombre, "tipo": f.get("tipo", ""), "t_s": round(t, 1), "mision": paso["mision"]})
        previo = t_fin
    lista.sort(key=lambda n: n["t_s"])
    total = est["total_s"]
    tramos = [0] * max(1, math.ceil(total / 300))
    for n in lista:
        tramos[min(len(tramos) - 1, int(n["t_s"] // 300))] += 1
    marcas = [0.0] + [n["t_s"] for n in lista] + [total]
    hueco = max(b - a for a, b in zip(marcas, marcas[1:]))
    return {"ritmo": "normal", "tramos_5min": tramos, "lista": lista, "mayor_hueco_s": round(hueco, 1)}


def _jefes_de(res, nombre_ruta):
    """Fichas de jefe de una ruta: ruta.jefes si existe; si no, resultado.jefes."""
    ruta = res["rutas"][nombre_ruta]
    lista = ruta.get("jefes")
    if lista is None:
        lista = res.get("jefes") or []
        if isinstance(lista, dict):
            lista = lista[nombre_ruta]
    salida = []
    for j in lista:
        j = dict(j)
        pasos = ruta["pasos"]
        k = j.get("paso")
        # Las fichas comunes se calculan sobre la ruta principal: en otra ruta se relocaliza el paso
        # (y el nivel con el que se llega).
        if k is None or k >= len(pasos) or pasos[k].get("jefe") != j["id"]:
            k = next((i for i, q in enumerate(pasos) if q.get("jefe") == j["id"]), None)
            if k is None:
                continue
            j["nivel"] = pasos[k]["nivel"]
        j["paso"] = k
        salida.append(j)
    return salida


def estimar(resultado, parametros=None, cifras=None):
    res = copy.deepcopy(resultado)
    if parametros is None or isinstance(parametros, str):
        parametros = cargar_parametros(parametros)
    if cifras is None:
        sys.path.insert(0, AQUI)
        import datos
        cifras = datos.cifras(res["propuesta"].get("fuentes"))
    m = Modelo(cifras, parametros)
    jefes = {r: _jefes_de(res, r) for r in res["rutas"]}
    analisis = {r: [_analiza_jefe(m, res, j) for j in jefes[r]] for r in res["rutas"]}
    res["estimacion"] = {}
    for nombre, cfg in parametros["ritmos"].items():
        r = cfg["ruta"]
        res["estimacion"][nombre] = _simula_ritmo(m, res, res["rutas"][r], jefes[r], analisis[r], nombre)
    res["jefes_analisis"] = analisis
    res["novedades"] = _novedades(res, res["rutas"]["principal"], res["estimacion"]["normal"])
    return res


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("resultado")
    ap.add_argument("-o", "--salida", required=True)
    ap.add_argument("--parametros")
    a = ap.parse_args()
    with open(a.resultado, encoding="utf-8") as f:
        res = json.load(f)
    res = estimar(res, a.parametros)
    with open(a.salida, "w", encoding="utf-8", newline="\n") as f:
        json.dump(res, f, ensure_ascii=False, indent=1)
        f.write("\n")
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    for nombre, e in res["estimacion"].items():
        print(f"{nombre:12s} total {e['total_s'] / 60:6.1f} min  andar {e['andar_s'] / 60:5.1f}  combate {e['combate_s'] / 60:5.1f}"
              f"  jefes {e['jefes_s'] / 60:5.1f}  muertes {e['muertes_s'] / 60:5.1f}  otros {e['otros_s'] / 60:5.1f}")
    for j in res["jefes_analisis"]["principal"]:
        print(f"- {j['nombre']}: {j['veredicto']}")


if __name__ == "__main__":
    main()
