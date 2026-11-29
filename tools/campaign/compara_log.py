#!/usr/bin/env python3
"""Compara un registro real de partida de la DS con la estimacion del simulador de campana.

Uso:
  python compara_log.py <registro.log> <resultado_<id>.json> [--out <carpeta>]

El registro lo escribe el juego: una linea por evento,
  t=<seg> ev=<EVENTO> sala=<n, -1 campamento> [arg=<v>]
Eventos: START, CAMP_OUT, CAMP_IN (arg=pie|muerte|retirada), ROOM, PICK y DELIVER
(arg=sello|lista|clavo|llave|denuncia|abanderado; el abanderado se entrega con BOSS), DEATH, LEVEL (arg=nivel), MINIBOSS (arg=la misión cuyo encuentro cae: sello|lista|clavo|llave|denuncia), BOSS.
Solo biblioteca estandar. El resultado_<id>.json debe llevar `estimacion` (lo anade campana.py).
"""
import argparse
import html
import json
import os
import re
import sys

# objeto que da cada mision del simulador (campo `da`) -> argumento de PICK/DELIVER del juego
DA_A_ARG = {"sello_claustro": "sello", "lista_coro": "lista", "clavo_tadeo": "clavo", "llave_capilla": "llave",
            "denuncia": "denuncia", "estandarte": "abanderado"}
NOMBRE_ARG = {"sello": "Sello del claustro", "lista": "Lista del coro (Don Tomás)", "clavo": "Clavo de Tadeo",
              "llave": "Llave de la capilla (Misa)", "denuncia": "Denuncia (Sor Leonor)", "abanderado": "Estandarte (Abanderado)"}
# encuentro de cada mision (arg de MINIBOSS) -> id del jefe de la propuesta
JEFE_DE_ARG = {"sello": "tribunal", "lista": "tomas", "clavo": "bartolome", "llave": "misa", "denuncia": "leonor"}
RITMOS = ["rapido", "normal", "completista"]


def mmss(s):
    if s is None:
        return "-"
    s = int(round(s))
    return f"{s // 60}:{s % 60:02d}"


def lee_log(ruta):
    ev = []
    with open(ruta, encoding="utf-8", errors="replace") as f:
        for n, linea in enumerate(f, 1):
            linea = linea.strip()
            if not linea or linea.startswith("#"):
                continue
            d = dict(re.findall(r"(\w+)=(\S+)", linea))
            if "t" not in d or "ev" not in d:
                print(f"aviso: línea {n} del registro ignorada: {linea!r}", file=sys.stderr)
                continue
            try:
                t = float(d["t"])
            except ValueError:
                print(f"aviso: línea {n} con t no numérico", file=sys.stderr)
                continue
            ev.append({"t": t, "ev": d["ev"], "sala": int(d.get("sala", -1)), "arg": d.get("arg")})
    if not ev:
        sys.exit("El registro no tiene ningún evento legible.")
    ev.sort(key=lambda e: e["t"])
    return ev


def misiones_reales(ev):
    """Cada misión va del CAMP_OUT tras el último DELIVER (o START) a su DELIVER; la última, a BOSS."""
    t0 = next((e["t"] for e in ev if e["ev"] == "START"), ev[0]["t"])
    out, ini = [], t0
    for e in ev:
        if e["ev"] == "DELIVER":
            fin, arg = e["t"], e["arg"]
        elif e["ev"] == "BOSS":
            fin, arg = e["t"], "BOSS"
        else:
            continue
        salida = next((x["t"] for x in ev if x["ev"] == "CAMP_OUT" and ini <= x["t"] <= fin), ini)
        out.append({"arg": arg, "ini": salida, "fin": fin,
                    "muertes": sum(1 for x in ev if x["ev"] == "DEATH" and salida <= x["t"] <= fin)})
        ini = fin
        if e["ev"] == "BOSS":
            break
    return t0, out


def nivel_en(ev, t):
    n = None
    for e in ev:
        if e["ev"] == "LEVEL" and e["t"] <= t:
            try:
                n = int(e["arg"])
            except (TypeError, ValueError):
                pass
    return n


def sim_normal(res):
    est = res["estimacion"]
    pasos = res["rutas"]["principal"]["pasos"]
    lt = {x["paso"]: x["t_s"] for x in est["normal"]["linea_tiempo"]}
    misiones = res["propuesta"]["misiones"]
    fin_m, pick_m, jefe_t = {}, {}, {}
    for m in misiones:
        ps = [p for p in pasos if p["mision"] == m["id"]]
        fin_m[m["id"]] = max(lt[p["i"]] for p in ps)
        jp = [p for p in ps if p.get("jefe")]
        idas = [p for p in ps if p["tramo"] == "ida"]
        if jp:
            jefe_t[jp[0]["jefe"]] = lt[jp[0]["i"]]
            pick_m[m["id"]] = lt[jp[0]["i"]]
        else:
            pick_m[m["id"]] = lt[idas[-1]["i"]]
    return misiones, fin_m, pick_m, jefe_t


def construye(ev, res):
    est = res["estimacion"]
    t0, reales = misiones_reales(ev)
    misiones, fin_m, pick_m, jefe_t = sim_normal(res)
    fallos = {r: {j["id"]: j["intentos_fallidos"][r] for j in res["jefes_analisis"]["principal"]} for r in RITMOS}
    niv_sim = {j["id"]: j["nivel"] for j in res["jefes"]}
    mision_de_arg = {}
    for m in misiones:
        for d in m.get("da", []):
            if d in DA_A_ARG:
                mision_de_arg[DA_A_ARG[d]] = m
    ultima = misiones[-1]
    jefe_final = ultima.get("jefe")

    boss = next((e["t"] for e in ev if e["ev"] == "BOSS"), None)
    real_total = (boss if boss is not None else ev[-1]["t"]) - t0
    tot = {r: est[r]["total_s"] for r in RITMOS}
    cerca = min(RITMOS, key=lambda r: abs(tot[r] - real_total))
    if real_total < tot["rapido"] * 0.9:
        ritmo = f"más rápido que el ritmo rápido del simulador (real {mmss(real_total)}, rápido {mmss(tot['rapido'])})"
    elif real_total > tot["completista"] * 1.1:
        ritmo = f"más lento que el ritmo completista del simulador (real {mmss(real_total)}, completista {mmss(tot['completista'])})"
    else:
        ritmo = f"cerca del ritmo {cerca} (real {mmss(real_total)}, simulado {mmss(tot[cerca])})"

    por_id = {r: {p["id"]: p for p in est[r]["por_mision"]} for r in RITMOS}
    filas_m = []
    for r in reales:
        sm = ultima if r["arg"] == "BOSS" else mision_de_arg.get(r["arg"])
        if sm:
            jf = sm.get("jefe")
            filas_m.append({"nombre": sm["nombre"], "real": r["fin"] - r["ini"],
                            "sim": {k: por_id[k][sm["id"]]["total_s"] for k in RITMOS},
                            "muertes_real": r["muertes"], "muertes_sim": fallos["normal"].get(jf, 0) if jf else 0})
        else:
            filas_m.append({"nombre": NOMBRE_ARG.get(r["arg"], r["arg"]) + " (sin equivalente en la propuesta)",
                            "real": r["fin"] - r["ini"], "sim": None, "muertes_real": r["muertes"], "muertes_sim": None})

    hitos = []
    for e in ev:
        if e["ev"] in ("PICK", "DELIVER"):
            sm = mision_de_arg.get(e["arg"])
            s = None
            if sm:
                s = pick_m[sm["id"]] if e["ev"] == "PICK" else fin_m[sm["id"]]
            verbo = "Coger" if e["ev"] == "PICK" else "Entregar"
            hitos.append((f"{verbo} {NOMBRE_ARG.get(e['arg'], e['arg'])}", e["t"] - t0, s))
        elif e["ev"] == "MINIBOSS":
            hitos.append((f"Miniboss {e['arg']}", e["t"] - t0, jefe_t.get(JEFE_DE_ARG.get(e["arg"], e["arg"]))))
        elif e["ev"] == "BOSS":
            hitos.append(("Jefe final", e["t"] - t0, fin_m[ultima["id"]]))

    niveles = []
    for e in ev:
        if e["ev"] in ("MINIBOSS", "BOSS"):
            jid = jefe_final if e["ev"] == "BOSS" else JEFE_DE_ARG.get(e["arg"], e["arg"])
            niveles.append(("Jefe final" if e["ev"] == "BOSS" else f"Miniboss {e['arg']}",
                            nivel_en(ev, e["t"]), niv_sim.get(jid)))

    return {"completa": boss is not None, "real_total": real_total, "tot": tot, "ritmo": ritmo, "misiones": filas_m,
            "hitos": hitos, "niveles": niveles,
            "muertes_real": sum(1 for e in ev if e["ev"] == "DEATH"),
            "muertes_sim": {r: sum(fallos[r].values()) for r in RITMOS},
            "id": res["propuesta"].get("id", "?"), "nombre": res["propuesta"].get("nombre", "")}


def diff(real, sim):
    if real is None or sim is None:
        return "-"
    d = int(round(real - sim))
    if d == 0:
        return "0:00"
    return ("+" if d > 0 else "-") + mmss(abs(d))


def tablas(c):
    T = {}
    sufijo = "" if c["completa"] else " (partida sin terminar)"
    T["Duración total"] = (["", "Real", "Rápido", "Normal", "Completista"],
                           [["Duración", mmss(c["real_total"]) + sufijo] + [mmss(c["tot"][r]) for r in RITMOS]])
    T["Por misión (min:seg)"] = (["Misión", "Real", "Rápido", "Normal", "Completista", "Real-Normal"],
                                 [[m["nombre"], mmss(m["real"])] +
                                  ([mmss(m["sim"][r]) for r in RITMOS] + [diff(m["real"], m["sim"]["normal"])]
                                   if m["sim"] else ["-"] * 4) for m in c["misiones"]])
    T["Hitos: minuto real contra simulado (ritmo normal)"] = (
        ["Hito", "Real", "Simulado", "Diferencia"], [[h, mmss(r), mmss(s), diff(r, s)] for h, r, s in c["hitos"]])
    T["Nivel al llegar"] = (["Jefe", "Real", "Simulado"],
                            [[n, "-" if a is None else str(a), "-" if b is None else str(b)] for n, a, b in c["niveles"]])
    ms = c["muertes_sim"]
    T["Muertes"] = (["", "Real", "Rápido", "Normal", "Completista"],
                    [["Muertes totales", str(c["muertes_real"]), str(ms["rapido"]), str(ms["normal"]), str(ms["completista"])]] +
                    [["  " + m["nombre"], str(m["muertes_real"]), "",
                      "-" if m["muertes_sim"] is None else str(m["muertes_sim"]), ""] for m in c["misiones"]])
    return T


def texto(c):
    out = [f"Comparación con la propuesta {c['id']} {c['nombre']}".strip(), f"Ritmo del jugador: {c['ritmo']}", ""]
    for tit, (cab, filas) in tablas(c).items():
        out.append(tit)
        rows = [cab] + filas
        w = [max(len(str(r[i])) for r in rows) for i in range(len(cab))]
        for k, r in enumerate(rows):
            out.append("  " + "  ".join(str(x).ljust(w[i]) for i, x in enumerate(r)).rstrip())
            if k == 0:
                out.append("  " + "  ".join("-" * x for x in w))
        out.append("")
    return "\n".join(out)


def pagina(c, titulo):
    e = html.escape
    h = ["<!doctype html><html lang=es><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>",
         f"<title>{e(titulo)}</title><style>body{{font:15px system-ui,sans-serif;max-width:760px;margin:1em auto;padding:0 .8em;color:#222}}"
         "table{border-collapse:collapse;width:100%;margin:.4em 0 1.2em}td,th{border-bottom:1px solid #ddd;padding:.3em .5em;text-align:right}"
         "td:first-child,th:first-child{text-align:left}th{background:#f3efe6}.r{background:#fff6dc;padding:.6em .8em;border-left:4px solid #d9a441}</style>",
         f"<h1>{e(titulo)}</h1>", f"<p>Propuesta simulada: <b>{e(c['id'])}</b> {e(c['nombre'])}</p>",
         f"<p class=r>Ritmo del jugador: <b>{e(c['ritmo'])}</b></p>"]
    for tit, (cab, filas) in tablas(c).items():
        h.append(f"<h2>{e(tit)}</h2><table><tr>" + "".join(f"<th>{e(x)}</th>" for x in cab) + "</tr>")
        for f in filas:
            h.append("<tr>" + "".join(f"<td>{e(str(x))}</td>" for x in f) + "</tr>")
        h.append("</table>")
    return "".join(h)


def main():
    ap = argparse.ArgumentParser(description="Compara un registro real de la DS con la estimación del simulador.")
    ap.add_argument("log")
    ap.add_argument("resultado")
    ap.add_argument("--out", help="carpeta donde escribir comparacion.html y comparacion.txt")
    a = ap.parse_args()
    with open(a.resultado, encoding="utf-8") as f:
        res = json.load(f)
    if "estimacion" not in res:
        sys.exit("El resultado no trae `estimacion`: genera el JSON con campana.py.")
    c = construye(lee_log(a.log), res)
    t = texto(c)
    sys.stdout.reconfigure(encoding="utf-8")
    print(t)
    if a.out:
        os.makedirs(a.out, exist_ok=True)
        with open(os.path.join(a.out, "comparacion.html"), "w", encoding="utf-8", newline="\n") as f:
            f.write(pagina(c, "Partida real contra simulación"))
        with open(os.path.join(a.out, "comparacion.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(t + "\n")
        print(f"HTML: {os.path.abspath(os.path.join(a.out, 'comparacion.html'))}")


if __name__ == "__main__":
    main()
