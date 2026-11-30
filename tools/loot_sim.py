#!/usr/bin/env python3
"""Simulacion del botin (DESIGN.md 5) con el codigo C real, compilado en el PC.

    python tools/loot_sim.py [--drops 10000] [--peldano 3] [--heroe 4] [--premios abiertos|cerrados]

Extrae de source/arpg_inv.c y source/pickups.c las funciones del generador (campana de nivel, tabla de rareza, pasivas,
lineas) y de pickups_drop_enemy_loot(), las compila con gcc con unos pocos sustitutos (la cola de reliquias del suelo y la
tabla pasiva->mision) y tira `--drops` piezas por tipo de enemigo y por cofre. Informa de: % de piezas por encima del nivel
del heroe, distribucion de niveles, de rarezas y de pasivas, y de que las pasivas de premio no salen mientras su mision
no este entregada. No es un test del juego: es una herramienta para ajustar tablas.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8", errors="surrogateescape") as f:
        return f.read()


def cut(text, start, end, what):
    a = text.index(start)
    b = text.index(end, a)
    if a < 0 or b < 0:
        sys.exit("no encuentro " + what)
    return text[a:b]


def build_source():
    inv = read("source/arpg_inv.c")
    pk = read("source/pickups.c")
    parts = [
        cut(inv, "static void item_clear(", "// ARPG_LINE_LEV_RADIO and ARPG_LINE_BURN are retired", "item_clear..item_line"),
        cut(inv, "static uint32_t roll_u32(", "// Rango base de cada", "roll_u32/roll_range"),
        cut(inv, "// Rango base de cada", "// ---------------------------------------------------------------------------\n// Levantar: lecturas", "generador"),
    ]
    m = re.search(r"void pickups_drop_enemy_loot\(.*?\n\}\n", pk, re.S)
    if not m:
        sys.exit("no encuentro pickups_drop_enemy_loot")
    return "\n".join(parts), m.group(0)


SHIM = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "arpg_inv.h"
#define MINIROM 0
#define TABLE_LEN(t) ((int)(sizeof(t) / sizeof((t)[0])))
typedef enum { ENEMY_TYPE_NONE = 0, ENEMY_TYPE_CHARGER, ENEMY_TYPE_SHOOTER, ENEMY_TYPE_EXVOTO, ENEMY_TYPE_ABANDERADO,
               ENEMY_TYPE_MONAGUILLO, ENEMY_TYPE_BEBE, ENEMY_TYPE_PARROCO, ENEMY_TYPE_MONJA, ENEMY_TYPE_CAMPANERO } EnemyType;
typedef int fixed;
static int g_open = 0;                                  /* 1 = las misiones de premio estan entregadas */
int arpg_quest_prize_open(int mech) {
    if (mech == ARPG_MECH_ABSOLUCION || mech == ARPG_MECH_REDIL || mech == ARPG_MECH_VIA_CRUCIS || mech == ARPG_MECH_JUICIO || mech == ARPG_MECH_LANZA)
        return g_open;
    return 1;
}
static uint32_t s_rng = 12345u;
static ArpgInvItem g_last; static int g_dropped;
static void pickups_spawn_relic(fixed x, fixed y, const ArpgInvItem *item) { (void)x; (void)y; g_last = *item; g_dropped = 1; }
"""

MAIN = r"""
static const char *rname[] = { "comun", "(retirada)", "rara", "epica", "legendaria" };
static const struct { int type; const char *name; } kinds[] = {
    { ENEMY_TYPE_BEBE, "Bebe" }, { ENEMY_TYPE_MONAGUILLO, "Monaguillo" }, { ENEMY_TYPE_EXVOTO, "Monja de cera" },
    { ENEMY_TYPE_PARROCO, "Parroco" }, { ENEMY_TYPE_MONJA, "Super Monja" }, { ENEMY_TYPE_SHOOTER, "Ojo" },
    { ENEMY_TYPE_CHARGER, "Cireneo" }, { ENEMY_TYPE_CAMPANERO, "Campanero (jefe)" }, { -1, "Cofre aleatorio" },
};
static void mech_name(int m, char *out) {
    static const char *n[] = { 0 };
    (void)n;
    switch (m) {
    case ARPG_MECH_NONE: strcpy(out, "(sin pasiva)"); break;
    case ARPG_MECH_LLAMA_VOTIVA: strcpy(out, "Llama Votiva"); break;
    case ARPG_MECH_VIA_CRUCIS: strcpy(out, "Via Crucis"); break;
    case ARPG_MECH_REDIL: strcpy(out, "Redil"); break;
    case ARPG_MECH_JUICIO: strcpy(out, "Juicio"); break;
    case ARPG_MECH_ABSOLUCION: strcpy(out, "Absolucion"); break;
    case ARPG_MECH_PIRA: strcpy(out, "Pira"); break;
    case ARPG_MECH_CILICIO: strcpy(out, "Cilicio"); break;
    case ARPG_MECH_LLAGA: strcpy(out, "Llaga Abierta"); break;
    case ARPG_MECH_LANZA: strcpy(out, "Lanza (leg.)"); break;
    case ARPG_MECH_DOBLE_SELLO: strcpy(out, "Ampolla/Doble Sello (leg.)"); break;
    default: sprintf(out, "mech %d", m); break;
    }
}
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
/* Cifras (DESIGN.md 5, "Rarezas y cifras"): por nivel y rareza, media y cola alta (percentil 98) de cada cifra, para comprobar que la rareza no la toca. */
static void cifras(int n) {
    static const char *lname[] = { "Dano", "Carga", "Alcance", "(retirada)", "Vida max.", "Velocidad", "Mana max.", "Regen. mana", "Cura remate", "Radio", "Espera", "Coste" };
    static const int lvls[] = { 1, 3, 5, 10, 20, 30 };
    static const int rars[] = { ARPG_RAR_COMMON, ARPG_RAR_RARE, ARPG_RAR_EPIC };
    static const int schools[] = { ARPG_SCHOOL_RAYO, ARPG_SCHOOL_EJECUCION, ARPG_SCHOOL_GLIFO, ARPG_SCHOOL_PECHO };
    static const int mechs[] = { ARPG_MECH_ABSOLUCION, ARPG_MECH_VIA_CRUCIS, ARPG_MECH_JUICIO, ARPG_MECH_REDIL, ARPG_MECH_LLAMA_VOTIVA, ARPG_MECH_CILICIO, ARPG_MECH_PIRA, ARPG_MECH_LLAGA };
    static const char *mname[] = { "Absolucion %", "Via Crucis %", "Juicio %", "Redil %", "Llama Votiva pts/s", "Cilicio pts/s", "Pira pts", "Llaga %" };
    g_open = 1;      /* pasivas de premio abiertas durante toda la estadistica */
    int *buf = malloc(sizeof(int) * (size_t)n * 8);
    printf("\n##### CIFRAS POR NIVEL Y RAREZA (media / p98 sobre %d piezas por rareza y escuela; pasivas 'abiertas') #####\n", n);
    for (int li = 0; li < 6; li++) {
        const int lvl = lvls[li];
        printf("\n--- Nv.%d: lineas (media Comun / Rara / Epica ; p98 Comun / Rara / Epica ; max) ---\n", lvl);
        for (int kind = 0; kind < 12; kind++) {
            if (kind == ARPG_LINE_BURN) continue;
            double mean[3]; int p98[3], mx = 0, any = 0;
            for (int ri = 0; ri < 3; ri++) {
                int cnt = 0; double sum = 0; uint32_t rng = 0x1234567u + (uint32_t)(lvl * 31 + ri * 7 + kind);
                for (int si = 0; si < 4; si++) {
                    for (int i = 0; i < n; i++) {
                        ArpgInvItem it; arpg_relic_roll_rarity(&it, schools[si], lvl, rars[ri], &rng);
                        for (int l = 0; l < arpg_item_nlines(&it); l++)
                            if (arpg_item_line_kind(&it, l) == kind && cnt < n * 8) { int v = arpg_item_line_val(&it, l); buf[cnt++] = v; sum += v; if (v > mx) mx = v; }
                    }
                }
                if (cnt) { qsort(buf, cnt, sizeof(int), cmp_int); mean[ri] = sum / cnt; p98[ri] = buf[(int)(cnt * 0.98)]; any = 1; } else { mean[ri] = 0; p98[ri] = 0; }
            }
            if (any) printf("  %-12s %7.2f %7.2f %7.2f ; %5d %5d %5d ; max %d  (p98/media Comun %.2f)\n", lname[kind], mean[0], mean[1], mean[2], p98[0], p98[1], p98[2], mx, mean[0] > 0 ? p98[0] / mean[0] : 0.0);
        }
        printf("--- Nv.%d: pasivas (media Rara / Epica ; p98 Rara / Epica ; min..max) ---\n", lvl);
        for (int mi = 0; mi < 8; mi++) {
            double mean[2] = {0, 0}; int p98[2] = {0, 0}, mn = 999, mx = 0, any = 0;
            for (int ri = 1; ri < 3; ri++) {
                int cnt = 0; double sum = 0; uint32_t rng = 0xBEEF123u + (uint32_t)(lvl * 17 + ri + mi * 101);
                for (int tries = 0; tries < n * 40 && cnt < n; tries++) {
                    ArpgInvItem it; arpg_relic_roll_rarity(&it, mechs[mi] == ARPG_MECH_ABSOLUCION || mechs[mi] == ARPG_MECH_PIRA ? ARPG_SCHOOL_EJECUCION :
                        (mechs[mi] == ARPG_MECH_VIA_CRUCIS || mechs[mi] == ARPG_MECH_LLAMA_VOTIVA ? ARPG_SCHOOL_RAYO :
                        (mechs[mi] == ARPG_MECH_JUICIO || mechs[mi] == ARPG_MECH_REDIL ? ARPG_SCHOOL_GLIFO : ARPG_SCHOOL_PECHO)), lvl, rars[ri], &rng);
                    if (it.mech != mechs[mi]) continue;
                    int v = it.mech_val; buf[cnt++] = v; sum += v; if (v < mn) mn = v; if (v > mx) mx = v;
                }
                if (cnt) { qsort(buf, cnt, sizeof(int), cmp_int); mean[ri - 1] = sum / cnt; p98[ri - 1] = buf[(int)(cnt * 0.98)]; any = 1; }
            }
            if (any) printf("  %-20s %7.2f %7.2f ; %5d %5d ; %d..%d\n", mname[mi], mean[0], mean[1], p98[0], p98[1], mn, mx);
        }
        for (int ri = 1; ri < 3; ri++) {   /* aro del Cilicio en Rara y en Epica */
            int cnt = 0; double sum = 0; int mn = 999, mx = 0; uint32_t rng = 0xC111C10u + (uint32_t)(lvl * 5 + ri);
            for (int tries = 0; tries < n * 40 && cnt < n; tries++) {
                ArpgInvItem it; arpg_relic_roll_rarity(&it, ARPG_SCHOOL_PECHO, lvl, rars[ri], &rng);
                if (it.mech != ARPG_MECH_CILICIO) continue;
                int v = it.name_id; buf[cnt++] = v; sum += v; if (v < mn) mn = v; if (v > mx) mx = v;
            }
            if (cnt) { qsort(buf, cnt, sizeof(int), cmp_int); printf("  Cilicio aro %-6s media %.2f px ; p98 %d ; %d..%d px (piezas %d)\n", rname[rars[ri]], sum / cnt, buf[(int)(cnt * 0.98)], mn, mx, cnt); }
        }
    }
    /* Rarezas, lineas y frecuencia de pasivas */
    printf("\n##### LINEAS Y PASIVAS POR RAREZA (escuelas de botin, Nv.5, pasivas abiertas, %d piezas) #####\n", n * 4);
    for (int ri = 0; ri < 3; ri++) {
        int withp = 0, tot = 0, lines[5] = {0}; uint32_t rng = 0xFACE0001u + (uint32_t)ri;
        for (int i = 0; i < n * 4; i++) {
            ArpgInvItem it; arpg_relic_roll_rarity(&it, -1, 5, rars[ri], &rng);
            int total_lines = arpg_item_nlines(&it) + (it.mech != ARPG_MECH_NONE ? 1 : 0);
            tot++; if (it.mech != ARPG_MECH_NONE) withp++; lines[total_lines > 4 ? 4 : total_lines]++;
        }
        printf("  %-6s: con pasiva %.1f %%; lineas totales (pasiva incluida): 1=%d 2=%d 3=%d otras=%d\n", rname[rars[ri]], 100.0 * withp / tot, lines[1], lines[2], lines[3], lines[0] + lines[4]);
    }
    printf("\n##### TABLA DE RAREZA POR TIPO (%d tiradas de arpg_loot_rarity; Comun / Rara / Epica) #####\n", n * 4);
    {
        static const char *tn[] = { "normal (Bebe)", "normal (medio)", "elite", "cofre (= elite)", "JEFE (20/50/30)" };
        for (int t = 0; t <= ARPG_LOOT_JEFE; t++) {
            int c[5] = {0}; uint32_t rng = 0x7AB1E000u + (uint32_t)t;
            for (int i = 0; i < n * 4; i++) c[arpg_loot_rarity(t, &rng)]++;
            printf("  %-16s %.1f / %.1f / %.1f %%\n", tn[t], 100.0 * c[ARPG_RAR_COMMON] / (n * 4), 100.0 * c[ARPG_RAR_RARE] / (n * 4), 100.0 * c[ARPG_RAR_EPIC] / (n * 4));
        }
    }
    free(buf);
}
int main(int argc, char **argv) {
    const int drops = atoi(argv[1]), peldano = atoi(argv[2]), hero = atoi(argv[3]);
    g_open = atoi(argv[4]);
    if (argc > 5) { cifras(atoi(argv[5])); return 0; }
    for (int k = 0; k < (int)(sizeof(kinds) / sizeof(kinds[0])); k++) {
        int lvl_hist[41], rar[5], mech[64], above = 0, n = 0, kills = 0, lines3 = 0, bad_prize = 0;
        memset(lvl_hist, 0, sizeof(lvl_hist)); memset(rar, 0, sizeof(rar)); memset(mech, 0, sizeof(mech));
        double lvl_sum = 0;
        uint32_t crng = 0xABCD1234u + (uint32_t)k * 7919u;
        while (n < drops) {
            ArpgInvItem it;
            if (kinds[k].type < 0) {
                it = (ArpgInvItem){0};
                arpg_relic_roll(&it, arpg_loot_level(peldano, 0, &crng), 0, &crng);
                kills++;
            } else {
                g_dropped = 0;
                kills++;
                pickups_drop_enemy_loot(kinds[k].type, peldano, 0, 0);
                if (!g_dropped) continue;
                it = g_last;
            }
            n++;
            const int lv = it.level & ARPG_ITEM_LEVEL_MASK;
            lvl_hist[lv > 40 ? 40 : lv]++; lvl_sum += lv; rar[it.rarity]++;
            if (lv > hero) above++;
            mech[it.mech == ARPG_MECH_NONE ? 63 : it.mech]++;
            if (arpg_item_nlines(&it) == 3) lines3++;
            if (!g_open && (it.mech == ARPG_MECH_ABSOLUCION || it.mech == ARPG_MECH_REDIL || it.mech == ARPG_MECH_VIA_CRUCIS ||
                            it.mech == ARPG_MECH_JUICIO || it.mech == ARPG_MECH_LANZA)) bad_prize++;
        }
        printf("\n== %s: %d piezas (%d muertes/aperturas, %.1f %% sueltan)\n", kinds[k].name, n, kills, 100.0 * n / kills);
        printf("   nivel medio %.2f; por encima del nivel del heroe (Nv.%d): %.1f %%; epicas sin pasiva (3 stats): %d\n", lvl_sum / n, hero, 100.0 * above / n, lines3);
        printf("   rareza:");
        for (int r = 0; r < 5; r++) printf(" %s %.1f %%", rname[r], 100.0 * rar[r] / n);
        printf("\n   niveles:");
        for (int l = 1; l <= 40; l++) if (lvl_hist[l]) printf(" %d:%.1f", l, 100.0 * lvl_hist[l] / n);
        printf("\n   pasivas:");
        for (int m = 0; m < 64; m++) if (mech[m]) { char nm[40]; mech_name(m == 63 ? ARPG_MECH_NONE : m, nm); printf(" %s %.1f %%;", nm, 100.0 * mech[m] / n); }
        printf("\n   pasivas de premio que han salido estando cerradas: %d\n", bad_prize);
    }
    return 0;
}
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--drops", type=int, default=10000)
    ap.add_argument("--peldano", type=int, default=3)
    ap.add_argument("--heroe", type=int, default=4)
    ap.add_argument("--premios", choices=("cerrados", "abiertos"), default="cerrados")
    ap.add_argument("--cifras", type=int, default=0, metavar="N", help="en vez del botin, estadistica de cada cifra por nivel y rareza con N piezas por casilla")
    a = ap.parse_args()
    gen, drop = build_source()
    tmp = tempfile.mkdtemp(prefix="lootsim_")
    try:
        src = os.path.join(tmp, "sim.c")
        with open(src, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(SHIM + "\nstatic int roll_range(uint32_t *rng, int lo, int hi);\n" + gen + "\n" + drop + "\n" + MAIN)
        exe = os.path.join(tmp, "sim.exe")
        gcc = shutil.which("gcc") or "gcc"
        p = subprocess.run([gcc, "-O1", "-w", "-I", os.path.join(ROOT, "include"), src, "-o", exe], capture_output=True, text=True)
        if p.returncode:
            sys.exit("gcc fallo:\n" + p.stderr[-3000:])
        r = subprocess.run([exe, str(a.drops), str(a.peldano), str(a.heroe), "1" if a.premios == "abiertos" else "0"] + ([str(a.cifras)] if a.cifras else []),
                           capture_output=True, text=True)
        sys.stdout.write("Peldano %d, heroe Nv.%d, premios %s\n" % (a.peldano, a.heroe, a.premios) + r.stdout)
        if r.returncode:
            sys.exit(r.returncode)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
