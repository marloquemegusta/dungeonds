#!/usr/bin/env python3
"""Mini ROM: minirom/<nombre>.json -> a ROM that boots straight into one encounter (TECHNICAL.md 3.6c).

    python tools/minirom.py minirom/abanderado.json [--solo-cabecera | --solo-compilar]

Validates the JSON, writes include/minirom_gen/<nombre>.h and scenarios/minirom_<nombre>.json, records which nitrofiles/
the scenario opens (build-partial-rom.ps1 -Record), adds extra_archivos/animaciones to that contract and verifies the
partial ROM. Never uploads: prints the command. Needs the skill with -Define/-WriteContract (DS_SKILL_DIR).
"""
import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SKILL = r"C:\codexlocal\skills\agentic-ds-dev"
DEV_SKILL = r"C:\codexlocal\skills\agentic-ds-dev-minirom"

DEFAULTS = {
    "enemigos": "como_en_el_juego",
    "desde": "",
    "heroe": {"equipo": "todo", "mecanicas": [], "nivel": 0, "mision": 0, "bolsa": [], "tomos": []},
    "botin": {"peldano": 0, "prob": 0},
    "pruebas": {"invulnerable": False, "enemigos_inmortales": False, "reaparecen": False, "vida_jefe": 0},
    "depuracion": [],
    "animaciones": "auto",
    "extra_archivos": [],
    "contrato_completo": False,
    "progreso": {"llevando": [], "salas_limpias": False},
    "mision": 0,
}

QUESTS = {"sello": 0, "lista": 1, "clavo": 2, "llave": 3, "denuncia": 4}   # bit order of QUEST_* (include/arpg_quest.h)


SCHOOLS = {"rayo": "RAYO", "ejecucion": "EJECUCION", "glifo": "GLIFO", "pecho": "PECHO"}
RARITIES = {"comun": "COMMON", "rara": "RARE", "epica": "EPIC", "legendaria": "LEGENDARY"}


def fail(msg):
    print("MINIROM=FAIL " + msg)
    sys.exit(1)


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def write(path, text):
    full = os.path.join(ROOT, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, "w", encoding="utf-8", newline="") as f:
        f.write(text)


def enum_names(prefix):
    return set(re.findall(r"\b(%s[A-Z0-9_]+)\b" % prefix, read("include/encounters_act1.h")))


def check_type(d, key, kind, where):
    if not isinstance(d.get(key), kind) or (kind is int and isinstance(d.get(key), bool)):
        fail("%s.%s debe ser %s" % (where, key, kind.__name__))


def validate(spec):
    for k in ("nombre", "sala"):
        if not isinstance(spec.get(k), str) or not spec[k]:
            fail("falta '%s' (texto)" % k)
    if not re.fullmatch(r"[a-z0-9_-]+", spec["nombre"]):
        fail("'nombre' solo admite a-z 0-9 _ -")
    unknown = set(spec) - set(DEFAULTS) - {"nombre", "sala"}
    if unknown:
        fail("campos desconocidos: " + ", ".join(sorted(unknown)))
    for k, v in DEFAULTS.items():
        spec.setdefault(k, json.loads(json.dumps(v)))
    for k in ("heroe", "pruebas", "botin"):
        if not isinstance(spec[k], dict):
            fail("'%s' debe ser un objeto" % k)
        extra = set(spec[k]) - set(DEFAULTS[k])
        if extra:
            fail("%s: campos desconocidos %s" % (k, sorted(extra)))
        for kk, vv in DEFAULTS[k].items():
            spec[k].setdefault(kk, vv)
    check_type(spec, "desde", str, "spec")
    h, p = spec["heroe"], spec["pruebas"]
    if h["equipo"] not in ("inicial", "todo"):
        fail("heroe.equipo: 'inicial' o 'todo'")
    mechs = set(re.findall(r"#define ARPG_MECH_([A-Z0-9_]+)\s+\d+", read("include/arpg_inv.h"))) - {"NONE", "COUNT"}
    if not isinstance(h["mecanicas"], list):
        fail("heroe.mecanicas debe ser una lista")
    for m in h["mecanicas"]:
        if not isinstance(m, str) or m.upper() not in mechs:
            fail("mecanica desconocida %r (validas: %s)" % (m, ", ".join(sorted(mechs))))
    check_type(h, "mision", int, "heroe")
    if not 0 <= h["mision"] <= 6:
        fail("heroe.mision: 0 (ninguna) o 1..6: arranca con el estado de inicio de esa mision (previas entregadas, nivel, equipo y XP de la ROM de campana)")
    check_type(h, "nivel", int, "heroe")
    if not 0 <= h["nivel"] <= 40:
        fail("heroe.nivel: 0 (el del equipo) o 1..40; con nivel, SELECT+L/R lo cambian en la mini ROM")
    if h["tomos"] != [] and (not isinstance(h["tomos"], list) or any(t != "glifo" for t in h["tomos"])):
        fail("heroe.tomos: lista con 'glifo' (el tomo de Glifo equipado)")
    if not isinstance(h["bolsa"], list) or len(h["bolsa"]) > 15:
        fail("heroe.bolsa: lista de hasta 15 reliquias {escuela, rareza, nivel, pasiva, lineas}")
    lines = set(re.findall(r"ARPG_LINE_([A-Z_]+)", read("include/arpg_inv.h"))) - {"COUNT"}
    for i, r in enumerate(h["bolsa"]):
        if not isinstance(r, dict) or {"escuela", "rareza", "nivel"} - set(r) or set(r) - {"escuela", "rareza", "nivel", "pasiva", "lineas", "cifra", "aro"}:
            fail("heroe.bolsa[%d]: campos escuela, rareza, nivel, pasiva, lineas, cifra y aro (los cuatro ultimos opcionales)" % i)
        if r["escuela"] not in SCHOOLS:
            fail("heroe.bolsa[%d].escuela %r (validas: %s)" % (i, r["escuela"], ", ".join(SCHOOLS)))
        if r["rareza"] not in RARITIES:
            fail("heroe.bolsa[%d].rareza %r (validas: %s)" % (i, r["rareza"], ", ".join(RARITIES)))
        if not isinstance(r["nivel"], int) or isinstance(r["nivel"], bool) or not 1 <= r["nivel"] <= 99:
            fail("heroe.bolsa[%d].nivel: entero 1..99" % i)
        if r.get("pasiva") is not None and (not isinstance(r["pasiva"], str) or r["pasiva"].upper() not in mechs):
            fail("heroe.bolsa[%d].pasiva %r (validas: %s)" % (i, r.get("pasiva"), ", ".join(sorted(m.lower() for m in mechs))))
        if r["rareza"] == "comun" and r.get("pasiva"):
            fail("heroe.bolsa[%d]: una comun no lleva pasiva (la pasiva solo sale en rara o epica)" % i)
        for opt in ("cifra", "aro"):
            if not isinstance(r.get(opt, 0), int) or isinstance(r.get(opt, 0), bool) or not 0 <= r.get(opt, 0) <= 255:
                fail("heroe.bolsa[%d].%s: entero 0..255 (0 = sorteado como el botin; cifra = cifra de la pasiva, aro = tamano del aro del Cilicio en px)" % (i, opt))
        ls = r.setdefault("lineas", [])
        if not isinstance(ls, list) or len(ls) > 2 or any(not isinstance(l, list) or len(l) != 2 or str(l[0]).upper() not in lines
                                                           or not isinstance(l[1], int) for l in ls):
            fail("heroe.bolsa[%d].lineas: hasta 2 pares [tipo, valor] (tipos: %s)" % (i, ", ".join(sorted(x.lower() for x in lines))))
    b = spec["botin"]
    for k in ("peldano", "prob"):
        check_type(b, k, int, "botin")
    if not 0 <= b["peldano"] <= 4 or not 0 <= b["prob"] <= 100:
        fail("botin.peldano 0..4 (0 = el de la sala), botin.prob 0..100 (0 = el del juego)")
    for k in ("invulnerable", "enemigos_inmortales", "reaparecen"):
        check_type(p, k, bool, "pruebas")
    check_type(p, "vida_jefe", int, "pruebas")
    if p["vida_jefe"] < 0:
        fail("pruebas.vida_jefe no puede ser negativo")
    en = spec["enemigos"]
    types, states = enum_names("ENC_E_"), enum_names("ENC_S_")
    if en != "como_en_el_juego":
        if not isinstance(en, list):
            fail("'enemigos': \"como_en_el_juego\" o una lista")
        for i, e in enumerate(en):
            if not isinstance(e, dict) or not {"tipo", "dx", "dy"} <= set(e) or set(e) - {"tipo", "dx", "dy", "estado"}:
                fail("enemigos[%d]: campos tipo, dx, dy y estado (opcional)" % i)
            if "ENC_E_" + str(e["tipo"]).upper() not in types:
                fail("enemigos[%d].tipo %r: no existe ENC_E_%s (validos: %s)" % (
                    i, e["tipo"], str(e["tipo"]).upper(), ", ".join(sorted(t[6:].lower() for t in types))))
            e.setdefault("estado", "awake")
            if "ENC_S_" + str(e["estado"]).upper() not in states:
                fail("enemigos[%d].estado %r (validos: %s)" % (i, e["estado"], ", ".join(sorted(s[6:].lower() for s in states))))
            if not all(isinstance(e[k], int) and not isinstance(e[k], bool) for k in ("dx", "dy")):
                fail("enemigos[%d]: dx/dy enteros" % i)
        if len(en) > 16:
            fail("maximo 16 enemigos en la lista")
    check_type(spec, "contrato_completo", bool, "spec")
    pg = spec["progreso"]
    if not isinstance(pg, dict) or set(pg) - set(DEFAULTS["progreso"]):
        fail("'progreso': objeto con llevando y salas_limpias")
    pg.setdefault("llevando", [])
    pg.setdefault("salas_limpias", False)
    if not isinstance(pg["llevando"], list) or any(q not in QUESTS for q in pg["llevando"]):
        fail("progreso.llevando: lista con %s (objetos de mision en la mano al empezar, con su aviso de cogerlos)" % ", ".join(QUESTS))
    check_type(pg, "salas_limpias", bool, "progreso")
    if is_camp(spec) and (pg["llevando"] or pg["salas_limpias"]):
        fail("'progreso' no vale con 'sala': 'campamento' (tiene su panel M1..M6)")
    check_type(spec, "mision", int, "spec")
    if not 0 <= spec["mision"] <= 6:
        fail("'mision': 0 (ninguna) o 1..6 (la penitencia en curso; las anteriores quedan entregadas, con el nivel y el equipo del simulador)")
    if spec["mision"] and (is_camp(spec) or spec["sala"].lower() == "pruebas" or spec["enemigos"] != "como_en_el_juego"
                           or spec["pruebas"] != DEFAULTS["pruebas"] or spec["heroe"]["equipo"] != "inicial"
                           or spec["heroe"]["mecanicas"] or spec["heroe"]["nivel"] or spec["heroe"]["bolsa"] or spec["heroe"]["tomos"]):
        fail("'mision' arranca en una sala de la catedral jugando como el juego: 'heroe' {equipo: inicial} sin mecanicas, nivel, bolsa ni tomos, sin lista de enemigos ni pruebas (el equipo lo pone la mision)")
    if is_camp(spec) and (spec["enemigos"] != "como_en_el_juego" or spec["pruebas"] != DEFAULTS["pruebas"]):
        fail("'sala': 'campamento' juega como el juego: sin lista de enemigos ni pruebas")
    for k in ("depuracion", "extra_archivos"):
        if not isinstance(spec[k], list) or not all(isinstance(x, str) for x in spec[k]):
            fail("'%s' debe ser una lista de textos" % k)
    if spec["animaciones"] != "auto" and not (isinstance(spec["animaciones"], list) and all(isinstance(x, str) for x in spec["animaciones"])):
        fail("'animaciones': \"auto\" o lista de rutas de nitrofiles/")
    for x in spec["extra_archivos"] + (spec["animaciones"] if isinstance(spec["animaciones"], list) else []):
        if not os.path.exists(os.path.join(ROOT, "nitrofiles", x.rstrip("/"))) and "*" not in x:
            fail("no existe nitrofiles/" + x)
    return spec


def is_camp(spec):
    return spec["sala"].lower() == "campamento"


def campaign(spec):
    """The ROM plays like the full game (rejas, death to the camp, chained rooms): the camp ROM, or a room with a mission."""
    return is_camp(spec) or spec["mision"] > 0


def spec_ident(name):
    return name.replace("-", "_")


def c_bool(v):
    return "1" if v else "0"


def gen_header(spec):
    h, p, en = spec["heroe"], spec["pruebas"], spec["enemigos"]
    pruebas = spec["sala"].lower() == "pruebas"
    lines = [
        "#define MR_SALA_CAMPAMENTO %s" % c_bool(is_camp(spec)),
        "#define MR_MISION %d" % spec["mision"],
        "// GENERADO por tools/minirom.py desde minirom/%s.json. No editar." % spec["nombre"],
        "#define MR_SALA_PRUEBAS %s" % c_bool(pruebas),
        '#define MR_SALA "%s"' % ("" if pruebas or is_camp(spec) else spec["sala"].replace("\\", "\\\\").replace('"', '\\"')),
        '#define MR_DESDE "%s"' % spec["desde"].replace("\\", "\\\\").replace('"', '\\"'),
        "#define MR_EQUIPO_TODO %s" % c_bool(h["equipo"] == "todo"),
        "#define MR_INVULNERABLE %s" % c_bool(p["invulnerable"]),
        "#define MR_INMORTALES %s" % c_bool(p["enemigos_inmortales"]),
        "#define MR_REAPARECEN %s" % c_bool(p["reaparecen"]),
        "#define MR_VIDA_JEFE %d" % p["vida_jefe"],
    ]
    mech = ["ARPG_MECH_" + m.upper() for m in h["mecanicas"]]
    lines.append("#define MR_NIVEL_HEROE %d" % h["nivel"])
    lines.append("#define MR_HEROE_MISION %d" % h["mision"])
    lines.append("#define MR_TOMO_GLIFO %s" % c_bool("glifo" in h["tomos"]))
    lines.append("#define MR_PELDANO %d" % spec["botin"]["peldano"])
    lines.append("#define MR_PROB_BOTIN %d" % spec["botin"]["prob"])
    bolsa = []
    for r in h["bolsa"]:
        ls = r["lineas"]
        ks = ["ARPG_LINE_" + l[0].upper() for l in ls] + ["0"] * (2 - len(ls))
        vs = [str(l[1]) for l in ls] + ["0"] * (2 - len(ls))
        bolsa.append("{ ARPG_SCHOOL_%s, ARPG_RAR_%s, %d, %s, %d, { %s }, { %s }, %d, %d }" % (
            SCHOOLS[r["escuela"]], RARITIES[r["rareza"]], r["nivel"], "ARPG_MECH_" + r["pasiva"].upper() if r.get("pasiva") else "ARPG_MECH_NONE",
            len(ls), ", ".join(ks), ", ".join(vs), r.get("cifra", 0), r.get("aro", 0)))
    lines.append("#define MR_N_BOLSA %d" % len(bolsa))
    lines.append("#define MR_BOLSA_DATOS { %s }" % ", ".join(bolsa or ["{ 0 }"]))
    lines.append("#define MR_N_MECANICAS %d" % len(mech))
    lines.append("static const uint8_t MR_MECANICAS[] = { %s };" % ", ".join(mech or ["0"]))
    items = []
    if en != "como_en_el_juego":
        items = ["{ ENC_E_%s, ENC_S_%s, %d, %d }" % (e["tipo"].upper(), e["estado"].upper(), e["dx"], e["dy"]) for e in en]
    lines.append("#define MR_LLEVANDO %d" % sum(1 << QUESTS[q] for q in spec["progreso"]["llevando"]))
    lines.append("#define MR_SALAS_LIMPIAS %s" % c_bool(spec["progreso"]["salas_limpias"]))
    lines.append("#define MR_N_ENEMIGOS %d" % len(items))
    lines.append("static const MiniromEnemy MR_ENEMIGOS[] = { %s };" % ", ".join(items or ["{ 0, 0, 0, 0 }"]))
    return "\n".join(lines) + "\n"


def gen_scenario_camp(spec):
    """Camp ROM: the panel M1..M6 opens at boot; the scenario picks M3 (DOWN, DOWN, A) and checks that M1 and M2 are delivered."""
    n = spec["nombre"]
    fields = {
        "frames": {"offset": 20, "type": "u32"}, "error": {"offset": 14, "type": "u8"},
        "quest_delivered": {"offset": 78, "type": "u8"}, "quest_carrying": {"offset": 79, "type": "u8"},
        "quest_offered": {"offset": 80, "type": "u8"}, "altar_bits": {"offset": 81, "type": "u8"},
        "camp_selector": {"offset": 82, "type": "u8"}, "in_camp": {"offset": 83, "type": "u8"},
    }
    steps = [{"wait_until": {"field": "frames", "min_value": 30, "timeout_frames": 900}, "capture": "00_selector", "state_capture": "00_selector"},
             {"button_down": "DOWN", "frames": 3}, {"button_up": "DOWN", "frames": 6},
             {"button_down": "DOWN", "frames": 3}, {"button_up": "DOWN", "frames": 6, "capture": "01_m3", "state_capture": "01_m3"},
             {"button_down": "A", "frames": 3}, {"button_up": "A", "frames": 30, "capture": "02_campamento", "state_capture": "02_campamento"}]
    return {
        "name": "minirom_" + n,
        "description": "Mini ROM %s: arranca en el campamento con el panel M1..M6, elige M3 (M1 y M2 entregadas) y queda en el campamento." % n,
        "suite": False,
        "state": {"elf": "../.ds-game-dev/build/out/dungeonds-mini-%s.elf" % n, "symbols": {"dbg": "g_minirom_dbg"}, "default_symbol": "dbg", "fields": fields},
        "steps": steps,
        "assertions": {
            "screen_changes": [{"from": "00_selector", "to": "02_campamento", "min_changed_pixels": 200}],
            "state_changes": [
                {"at": "00_selector", "field": "error", "equals": 0},
                {"at": "00_selector", "field": "in_camp", "equals": 1},
                {"at": "00_selector", "field": "camp_selector", "equals": 1},
                {"at": "00_selector", "field": "quest_delivered", "equals": 0},
                {"at": "02_campamento", "field": "camp_selector", "equals": 0},
                {"at": "02_campamento", "field": "quest_delivered", "equals": 3},
                {"at": "02_campamento", "field": "quest_offered", "equals": 2},
                {"at": "02_campamento", "field": "altar_bits", "equals": 1},
                {"at": "02_campamento", "field": "in_camp", "equals": 1},
            ],
        },
    }


def gen_scenario_mision(spec):
    """Campaign ROM that starts in a room (e.g. m5-leonor): it boots in the room of the JSON with the missions before `mision` delivered; no restart by death (it goes to the camp)."""
    n = spec["nombre"]
    fields = {
        "room": {"offset": 0, "type": "s16"}, "enemies": {"offset": 2, "type": "s16"}, "error": {"offset": 14, "type": "u8"},
        "room_ok": {"offset": 15, "type": "u8"}, "frames": {"offset": 20, "type": "u32"},
        "hero_hp": {"symbol": "gps", "offset": 0, "type": "s32"},
        "quest_delivered": {"offset": 78, "type": "u8"}, "quest_carrying": {"offset": 79, "type": "u8"},
        "in_camp": {"offset": 83, "type": "u8"}, "mision": {"offset": 84, "type": "u8"}, "level": {"offset": 85, "type": "u8"},
    }
    steps = [{"wait_until": {"field": "frames", "min_value": 12, "timeout_frames": 900}, "capture": "00a_arranque", "state_capture": "00a_arranque"},
             {"wait_until": {"field": "frames", "min_value": 150, "timeout_frames": 900}, "capture": "00_sala", "state_capture": "00_sala"}]
    return {
        "name": "minirom_" + n,
        "description": "Mini ROM %s: arranca en %s (campana: muerte al campamento, rejas) con las misiones anteriores a la %d entregadas." % (n, spec["sala"], spec["mision"]),
        "suite": False,
        "state": {"elf": "../.ds-game-dev/build/out/dungeonds-mini-%s.elf" % n, "symbols": {"dbg": "g_minirom_dbg", "gps": "g_player_state"}, "default_symbol": "dbg", "fields": fields},
        "steps": steps,
        "assertions": {
            "state_changes": [
                {"at": "00_sala", "field": "error", "equals": 0},
                {"at": "00_sala", "field": "room_ok", "equals": 1},
                {"at": "00_sala", "field": "in_camp", "equals": 0},
                {"at": "00_sala", "field": "mision", "equals": spec["mision"]},
                {"at": "00_sala", "field": "quest_delivered", "equals": (1 << (spec["mision"] - 1)) - 1},
                {"at": "00_sala", "field": "quest_carrying", "equals": 0},
                {"at": "00_sala", "field": "hero_hp", "min_value": 1},
            ],
        },
    }


def gen_scenario(spec):
    if is_camp(spec):
        return gen_scenario_camp(spec)
    if spec["mision"]:
        return gen_scenario_mision(spec)
    n, p, en = spec["nombre"], spec["pruebas"], spec["enemigos"]
    listed = en != "como_en_el_juego"
    sym = {"dbg": "g_minirom_dbg", "gps": "g_player_state", "en": "g_enemies"}
    fields = {
        "room": {"offset": 0, "type": "s16"}, "enemies": {"offset": 2, "type": "s16"},
        "enemy_hp": {"offset": 4, "type": "s32"}, "restarts": {"offset": 12, "type": "u16"},
        "error": {"offset": 14, "type": "u8"}, "room_ok": {"offset": 15, "type": "u8"},
        "frames": {"offset": 20, "type": "u32"}, "boss_hp": {"offset": 16, "type": "s32"}, "frozen": {"offset": 24, "type": "u8"},
        "hero_hp": {"symbol": "gps", "offset": 0, "type": "s32"},
        "tp_boss": {"offset": 25, "type": "u8"}, "mech_mask": {"offset": 72, "type": "u32"}, "hits": {"offset": 76, "type": "u16"}, "hero_x": {"offset": 68, "type": "s16"}, "hero_y": {"offset": 70, "type": "s16"},
    }
    # Walk towards the first listed enemy (screen dy < 0 is north); towards the north otherwise.
    for i in range(min(4, len(en)) if listed else 0):
        for k, off, t in (("x", 0, "s16"), ("y", 2, "s16"), ("alive", 5, "u8"), ("drift", 6, "s16"), ("shift", 8, "s16")):
            fields["e%d_%s" % (i, k)] = {"offset": 28 + 10 * i + off, "type": t}
    key = "UP"
    if listed and en:
        dx, dy = en[0]["dx"], en[0]["dy"]
        key = ("UP" if dy < 0 else "DOWN") if abs(dy) >= abs(dx) else ("LEFT" if dx < 0 else "RIGHT")
    steps = [{"wait_until": {"field": "frames", "min_value": 12, "timeout_frames": 900}, "capture": "00a_colocados", "state_capture": "00a_colocados"},
             {"wait_until": {"field": "frames", "min_value": 150, "timeout_frames": 900}, "capture": "00_arranque", "state_capture": "00_arranque"},
             {"button_down": key, "frames": 150 if not listed else 40, "capture": "01_andando", "state_capture": "01_andando"},
             {"frames": 5, "wait_until": {"field": "frozen", "equals": 0, "timeout_frames": 1500}},     # boss intro
             {"frames": 200 if not listed else 60, "capture": "02_cerca", "state_capture": "02_cerca"},
             {"poke": [{"field": "tp_boss", "value": 1}], "frames": 20},        # next to the boss, if the room has one
             {"button_up": key, "frames": 30, "capture": "03_junto", "state_capture": "03_junto"}]
    for i in range(14):                                               # basic attack: L
        steps.append({"button_down": "L", "frames": 2})
        steps.append({"button_up": "L", "frames": 14})
    tx, ty = {"UP": (128, 40), "DOWN": (128, 150), "LEFT": (30, 100), "RIGHT": (226, 100)}[key]
    for i in range(4):                                       # Rayo: hold the stylus towards the enemy, release to fire
        steps.append({"touch": {"x": tx, "y": ty}, "frames": 60})
        steps.append({"release": True, "frames": 20})
    if p["reaparecen"] and listed and len(en) > 0:        # kill the listed enemies by emptying their life (slots 0..n-1 after a fresh start)
        steps.append({"poke": [{"symbol": "en", "offset": 124 * i + 28, "type": "s32", "value": 0} for i in range(len(en))], "frames": 30})
    steps.append({"frames": 20, "capture": "04_golpes", "state_capture": "04_golpes"})
    if p["reaparecen"] and listed and len(en) > 0:
        steps.append({"frames": 5, "wait_until": {"field": "enemies", "equals": len(en), "timeout_frames": 1500},      # 120 game frames after each death
                      "capture": "05_reaparecen", "state_capture": "05_reaparecen"})
    steps.append({"poke": [{"field": "hero_hp", "value": 0}], "frames": 60, "capture": "06_muerte", "state_capture": "06_muerte"})
    steps.append({"frames": 5, "wait_until": {"field": "restarts", "min_value": 1, "timeout_frames": 900}})     # the room restarts by itself
    steps.append({"frames": 120, "capture": "07_reinicio", "state_capture": "07_reinicio"})
    early = []
    for i in range(min(4, len(en)) if listed else 0):
        early += [{"at": "00a_colocados", "field": "e%d_alive" % i, "equals": 1},
                  {"at": "00a_colocados", "field": "e%d_shift" % i, "max_value": 24},    # free spot near the requested one
                  {"at": "00a_colocados", "field": "e%d_drift" % i, "max_value": 24}]    # has not wandered off yet
    boss = spec["sala"].lower() == "cripta" or (listed and any(e["tipo"].lower() in ("abanderado", "campanero") for e in en))
    can_hit = boss or (listed and len(en) > 0)      # the scenario stands next to the boss / first listed enemy and hits it
    changes = early + [
        {"at": "00_arranque", "field": "error", "equals": 0},
        {"at": "00_arranque", "field": "room_ok", "equals": 1},
        {"at": "07_reinicio", "field": "room_ok", "equals": 1},
        {"at": "07_reinicio", "field": "restarts", "min_value": 1},
    ]
    if listed:
        changes.append({"at": "00_arranque", "field": "enemies", "equals": len(en)})
    elif boss:
        changes.append({"at": "00_arranque", "field": "enemies", "min_value": 1})
    if can_hit:
        # Hits landed on the enemies are always counted; their life goes down, or (inmortales) stays full.
        changes.append({"from": "00_arranque", "to": "04_golpes", "field": "hits", "min_delta": 1})
        if p["enemigos_inmortales"]:
            changes.append({"from": "00_arranque", "to": "04_golpes", "field": "enemy_hp", "min_delta": 0})
        else:
            changes.append({"from": "00_arranque", "to": "04_golpes", "field": "enemy_hp", "max_delta": -1})
    if boss:
        changes.append({"at": "00_arranque", "field": "boss_hp", "min_value": 1})
        if p["enemigos_inmortales"]:
            changes.append({"from": "00_arranque", "to": "04_golpes", "field": "boss_hp", "min_delta": 0})
        else:
            changes.append({"from": "00_arranque", "to": "04_golpes", "field": "boss_hp", "max_delta": -1})
    if spec["heroe"]["mecanicas"]:
        changes.append({"at": "00_arranque", "field": "mech_mask", "equals": (1 << len(spec["heroe"]["mecanicas"])) - 1})
    if p["reaparecen"] and listed and len(en) > 0:
        changes.append({"at": "04_golpes", "field": "enemies", "max_value": len(en) - 1})       # something died first
        changes.append({"at": "05_reaparecen", "field": "enemies", "equals": len(en)})
    return {
        "name": "minirom_" + n,
        "description": "Mini ROM %s: arranca en %s, anda hacia el enemigo, pega (L), muere (hp a 0) y reaparece en la misma sala." % (n, spec["sala"]),
        "suite": False,
        "state": {"elf": "../.ds-game-dev/build/out/dungeonds-mini-%s.elf" % n, "symbols": sym, "default_symbol": "dbg", "fields": fields},
        "steps": steps,
        "assertions": {
            "screen_changes": [{"from": "00_arranque", "to": "03_junto", "min_changed_pixels": 200}],
            "state_changes": changes,
        },
    }


def run_ps(script, args):
    skill = os.environ.get("DS_SKILL_DIR") or DEFAULT_SKILL
    path = os.path.join(skill, "scripts", script)
    if script == "build-partial-rom.ps1" and "WriteContract" not in open(path, encoding="utf-8-sig").read():
        skill = DEV_SKILL
        path = os.path.join(skill, "scripts", script)
    cmd = ["powershell", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", path, "-ProjectPath", ROOT] + args
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    out = []
    for line in proc.stdout:
        print(line, end="")
        out.append(line)
    proc.wait()
    return proc.returncode, "".join(out), skill


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("json")
    ap.add_argument("--solo-cabecera", action="store_true", help="solo valida y escribe include/minirom_gen/<nombre>.h y scenarios/minirom_<nombre>.json (sin skill, sin compilar)")
    ap.add_argument("--solo-compilar", action="store_true", help="solo cabecera, escenario y compilacion (sin grabar ni verificar)")
    a = ap.parse_args()
    with open(a.json, encoding="utf-8") as f:
        try:
            spec = json.load(f)
        except ValueError as e:
            fail("JSON invalido: %s" % e)
    spec = validate(spec)
    n = spec["nombre"]
    write("include/minirom_gen/%s.h" % spec_ident(n), gen_header(spec))
    write("scenarios/minirom_%s.json" % n, json.dumps(gen_scenario(spec), indent=2) + "\n")
    if a.solo_cabecera:
        print("MINIROM=HEADER include/minirom_gen/%s.h scenarios/minirom_%s.json" % (spec_ident(n), n))
        print("Compilar: MINIROM=1 MINIROM_SPEC=%s SKIP_TITLE=1%s" % (spec_ident(n), " MINIROM_CAMP=1" if campaign(spec) else ""))
        return
    variant = "mini-" + n
    defines = ["MINIROM=1", "MINIROM_SPEC=" + spec_ident(n), "SKIP_TITLE=1"] + (["MINIROM_CAMP=1"] if campaign(spec) else []) + [d if "=" in d else d + "=1" for d in spec["depuracion"]]
    dstr = ",".join(defines)
    rom_name = "dungeonds-mini-%s.nds" % n

    if a.solo_compilar:
        code, out, _ = run_ps("build-project.ps1", ["-Variant", variant, "-Define", dstr, "-OutputRom", rom_name])
        m = re.search(r"DS_BUILD=PASS rom=(.+?) variant", out)
        if code or not m:
            fail("la compilacion fallo")
        print("MINIROM=PASS rom=%s (solo compilar)" % m.group(1))
        return
    contract = ".ds-game-dev/partial/%s.txt" % variant
    scen = "scenarios/minirom_%s.json" % n
    code, out, skill = run_ps("build-partial-rom.ps1", ["-Variant", variant, "-Define", dstr, "-Record",
                                                        "-WriteContract", contract, "-Scenarios", scen])
    if code or "PARTIAL_RECORD_CONTRACT" not in out:
        fail("la grabacion fallo (ver arriba)")
    # The hero's punches (and the Glifo prayer) load per direction when used: a run never opens them all, a player does.
    extra = ["punch/gancho_*", "punch/punch_*", "punch/pray_*"] + list(spec["extra_archivos"]) + (spec["animaciones"] if isinstance(spec["animaciones"], list) else [])
    if extra:
        with open(os.path.join(ROOT, contract), "a", encoding="utf-8", newline="") as f:
            f.write("".join("archivo: %s\n" % x for x in extra))
    if spec["contrato_completo"] or campaign(spec):
        # The campaign ROM walks the whole cathedral: the scenario only opens the camp, so the contract adds every concept of the
        # catalog the demo can reach (all but the intro cinematic and the Campanero, which no room of the demo uses).
        with open(os.path.join(ROOT, ".ds-game-dev/partial/catalogo.json"), encoding="utf-8") as f:
            concepts = [c for c in json.load(f)["conceptos"] if c not in ("intro", "campanero")]
        with open(os.path.join(ROOT, contract), "a", encoding="utf-8", newline="") as f:
            f.write("# conceptos de la demo completa\n" + " ".join(concepts) + "\n")
    code, out, _ = run_ps("build-partial-rom.ps1", ["-Variant", variant, "-Define", dstr, "-Contract", variant,
                                                    "-Scenarios", scen, "-OutputRom", rom_name])
    m = re.search(r"PARTIAL_VERIFY=PASS .*?rom=(.+?) size_mb=([\d.,]+)", out)
    if code or not m:
        fail("la verificacion de la ROM parcial no paso")
    if "DSM_SCENARIO_RESULT=PASS" not in out:
        fail("el escenario scenarios/minirom_%s.json no paso en la ROM (ver arriba)" % n)
    rom, size = m.group(1), m.group(2).replace(",", ".")
    print("MINIROM=PASS rom=%s size_mb=%s full_mb~56" % (rom, size))
    print("Subir (solo con confirmacion): powershell -NonInteractive -ExecutionPolicy Bypass -File %s\\scripts\\upload-rom.ps1 "
          "-ProjectPath %s -RomPath %s -ConfirmUpload" % (skill, ROOT, rom))


if __name__ == "__main__":
    main()
