#!/usr/bin/env python3
"""Compara el generador de reliquias del simulador (Reliquias.tirar) con el C real de source/arpg_inv.c.

Compila con gcc (sin NDS) el generador, extraido por tools/loot_sim.py, y lo ejecuta con la misma semilla que el port
en Python: nivel de la pieza (nivel del heroe + escalon + 0/+1/+2), rareza de la tabla del tipo de enemigo, escuela, pasiva y
lineas con sus cifras. Imprime las diferencias y «N / N» identicos.

    python comparar_c.py [--casos 400] [--semilla 5]
"""
import argparse
import random
import re
import subprocess
import sys
import tempfile
from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ = AQUI.parents[1]
sys.path.insert(0, str(RAIZ / "tools"))
sys.path.insert(0, str(AQUI))
import datos      # noqa: E402
import loot_sim   # noqa: E402
import simula     # noqa: E402

MAIN = r'''
int main(int argc, char **argv) {
    g_arpg.level = atoi(argv[1]); int escalon = atoi(argv[2]); uint32_t seed = (uint32_t)strtoul(argv[3], 0, 10);
    int table = atoi(argv[4]); int minr = atoi(argv[5]); g_tome = atoi(argv[6]); int school = atoi(argv[7]); g_open = 1;
    uint32_t rng = seed;
    ArpgInvItem it;
    int lvl = arpg_loot_level(1, escalon, &rng);
    int r = arpg_loot_rarity(table, &rng); if (r < minr) r = minr;
    arpg_relic_roll_rarity(&it, school, lvl, r, &rng);
    printf("%d %d %d %d %d", lvl, it.school, it.rarity, it.mech, arpg_item_nlines(&it));
    for (int l = 0; l < arpg_item_nlines(&it); l++) printf(" %d:%d", arpg_item_line_kind(&it, l), arpg_item_line_val(&it, l));
    printf("\n");
    return 0;
}
'''


def compilar(destino):
    cuerpo, _ = loot_sim.build_source()
    shim = loot_sim.SHIM.replace("static uint32_t s_rng", "static int g_tome = 1;\nint arpg_inv_has_tome(int s) { (void)s; return g_tome; }\n"
                                 "struct { int level; } g_arpg = { 4 };\nstatic uint32_t s_rng")
    (destino / "s.c").write_text(shim + "\n" + cuerpo + "\n" + MAIN, encoding="utf-8")
    r = subprocess.run(["gcc", "-O1", "-w", "-I", str(RAIZ / "include"), "-o", str(destino / "s.exe"), str(destino / "s.c")],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit("gcc fallo:\n" + r.stderr[:2000])
    return destino / "s.exe"


class SemillaFija:
    """Hace que Reliquias.tirar use exactamente esta semilla del xorshift (como el estado del C)."""
    def __init__(self, semilla):
        self.semilla = semilla

    def getrandbits(self, _):
        return self.semilla


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--casos", type=int, default=600)
    ap.add_argument("--semilla", type=int, default=5)
    a = ap.parse_args()
    hdr = (RAIZ / "include" / "arpg_inv.h").read_text(encoding="utf-8", errors="replace")
    mech = {int(n): m for m, n in re.findall(r"#define ARPG_MECH_(\w+)\s+(\d+)", hdr)}
    esc = {0: "Rayo", 1: "Ejecución", 2: "Glifo", 3: "Levantar", 4: "Pecho"}
    esc_c = {"Rayo": 0, "Ejecución": 1, "Glifo": 2, "Pecho": 4}
    c = datos.cifras()
    nombres = list(c["reliquia"]["base"])
    R = simula.Reliquias(c, set(), botin_v2=True, botin={})
    tablas = ["BEBE", "MEDIO", "GRANDE", "COFRE", "JEFE"]
    kinds = sorted(c["botin"])
    g = random.Random(a.semilla)
    ok = 0
    with tempfile.TemporaryDirectory() as d:
        exe = compilar(Path(d))
        for n in range(a.casos):
            heroe, escalon = g.randint(1, 30), g.randint(0, 2)
            semilla = 0 if n == 0 else g.randint(1, 10 ** 9)           # el primer caso prueba la semilla 0
            minr, tomo = g.choice([0, 0, 0, 1, 2, 3, 4]), g.randint(0, 1)
            if g.random() < .5:                                          # drop de enemigo: tabla de su tipo
                kind = g.choice(kinds)
                tabla, origen, escuela = tablas.index(c["botin"][kind]["tabla"]), "enemigo", None
            else:                                                        # cofre / bolsillo / premio: tabla de cofres, escuela a veces fija
                kind, tabla, origen = None, 3, "cofre"
                escuela = g.choice([None, None, "Rayo", "Ejecución", "Glifo", "Pecho"])
            sal = subprocess.run([str(exe), str(heroe), str(escalon), str(semilla), str(tabla), str(minr), str(tomo),
                                  str(esc_c[escuela]) if escuela else "-1"], capture_output=True, text=True).stdout.split()
            rel = R.tirar(SemillaFija(semilla), minima=minr, origen=origen, kind=kind, escuela=escuela, heroe=heroe, extra=escalon,
                          tomo_glifo=bool(tomo))
            lc = [(nombres[int(x)], int(y)) for x, y in (t.split(":") for t in sal[5:])]
            lp = [(l["tipo"], l["valor"]) for l in rel["lineas"]]
            c_ = (int(sal[0]), esc[int(sal[1])], int(sal[2]), mech.get(int(sal[3]), "NONE"), lc)
            p_ = (rel["nivel"], rel["escuela"], rel["rareza"], rel["aura"] or "NONE", lp)
            if c_ == p_:
                ok += 1
            else:
                print("DIF heroe", heroe, "esc", escalon, "origen", origen, kind, "min", minr, "tomo", tomo, "escuela", escuela,
                      "\n  C :", c_, "\n  py:", p_)
    # Premios fijos legendarios (piezas hechas a mano en el C: sin tiradas ni lineas): salen tal cual se piden, con o sin aura reservada.
    fijos = [("Glifo", "DOBLE_SELLO"), ("Rayo", "LANZA")]
    reservadas = simula.Reliquias(c, {"LANZA", "DOBLE_SELLO"}, botin_v2=True, botin={})
    for rr in (R, reservadas):
        for e, au in fijos:
            for _ in range(20):
                p = rr.tirar(random.Random(g.random()), nivel=5, minima=4, origen="premio", escuela=e, aura=au, fija=4)
                if (p["escuela"], p["aura"], p["lineas"]) != (e, au, []):
                    print("DIF premio legendario fijo", e, au, "->", p["escuela"], p["aura"], p["lineas"])
                    return 1
    print(f"{ok} / {a.casos} identicos con el C; premios legendarios fijos (con y sin auras reservadas) correctos")
    return 0 if ok == a.casos else 1


if __name__ == "__main__":
    sys.exit(main())
