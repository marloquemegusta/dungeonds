#include "minirom.h"

#if MINIROM

#include <string.h>
#include <stdlib.h>
#include "collision.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "arpg_progress.h"
#include "arpg_quest.h"
#include "arpg_campaign.h"
#include "camp.h"

#define MINIROM_STR2(x) #x
#define MINIROM_STR(x) MINIROM_STR2(x)
#ifndef MINIROM_SPEC
#error "MINIROM needs -DMINIROM_SPEC=<nombre> (tools/minirom.py sets it)"
#endif
#include MINIROM_STR(minirom_gen/MINIROM_SPEC.h)
#include "pickups.h"
#include <nds.h>

#ifndef MR_MISION                 // headers generated before "mision" existed
#define MR_MISION 0
#endif
// Measurement build (minirom/perf-glifo-ds.json): the user plays it by hand on the DS with the perf log. The hero stands between the lateral gates
// once the room has settled, mana is always full and the Glifo spell is selected. Inert in every other variant.
#ifndef PERF_GLIFO_DS
#define PERF_GLIFO_DS 0
#endif

#ifndef MR_NIVEL_HEROE            // headers generated before "heroe.nivel" / "bolsa" / "botin" existed
#define MR_NIVEL_HEROE 0
#define MR_N_BOLSA 0
#define MR_BOLSA_DATOS { 0 }
#define MR_TOMO_GLIFO 0
#define MR_PELDANO 0
#define MR_PROB_BOTIN 0
#endif
#ifndef MR_HEROE_MISION        // headers generated before "heroe.mision" existed
#define MR_HEROE_MISION 0
#endif

#ifndef MR_LLEVANDO               // headers generated before "progreso" existed
#define MR_LLEVANDO 0
#define MR_SALAS_LIMPIAS 0
#endif

#ifndef MR_DESDE                 // headers generated before "desde" existed
#define MR_DESDE ""
#endif

#define MR_RESPAWN_FRAMES 120      // a dead enemy of the list comes back this many frames later (reaparecen)
#define MR_DEATH_FRAMES 90         // dead hero: the room restarts after this
#define MR_MAX_LIST 16

volatile MiniromDbg g_minirom_dbg;

static int s_spawned;                          // the list has been placed in this run of the room
static int8_t s_slot[MR_MAX_LIST];             // slot of each listed enemy, -1 = none
static uint8_t s_type[MR_MAX_LIST];            // its EnemyType, to tell it from a later tenant of the slot
static int16_t s_px[MR_MAX_LIST], s_py[MR_MAX_LIST];   // where it was placed (respawn goes back there)
static uint16_t s_dead_for[MR_MAX_LIST];
static int16_t s_shift[MR_MAX_LIST];           // requested spot -> placed spot
static int16_t s_prev_hp[64];                  // life of each slot last frame, to count hits
static int s_dead_frames;
static int s_booted;
static int s_prog_t;                           // frames since the room restarted, to hand the "progreso" objects once the room is on screen

// 16 directions (x4 so the ring is round enough): the unit of each step is r/4 px.
static const int8_t s_ring_x[16] = { 4, 4, 0, -4, -4, -4, 0, 4, 4, 3, 2, 0, -3, -4, -2, 2 };
static const int8_t s_ring_y[16] = { 0, 4, 4, 4, 0, -4, -4, -4, 2, 3, 4, 3, 4, -2, -3, -4 };
static int list_n(void) { return MR_N_ENEMIGOS < MR_MAX_LIST ? MR_N_ENEMIGOS : MR_MAX_LIST; }

int minirom_camp_start(void) { return MR_SALA_CAMPAMENTO; }

// Every pass of the main loop (camp included): the mailbox of the campaign state for the scenarios.
void minirom_tick(void) {
    g_minirom_dbg.quest_delivered = g_quest.delivered;
    g_minirom_dbg.quest_carrying = g_quest.carrying;
    g_minirom_dbg.quest_offered = g_quest.offered;
    g_minirom_dbg.altar_bits = (uint8_t)(g_arpg.altars_lo & 0xFFu);
    g_minirom_dbg.in_camp = (uint8_t)camp_active();
    g_minirom_dbg.mision = (uint8_t)MR_MISION;
    g_minirom_dbg.level = (uint8_t)g_arpg.level;
    g_minirom_dbg.camp_selector = (uint8_t)camp_altar_list_open();
    if (MR_SALA_CAMPAMENTO && camp_active()) g_minirom_dbg.frames++;
}

// Gear of the start of each mission (DESIGN.md 5 and 7): the prizes already paid, the optional Cilicio of M1, and loot of the relic level the
// campaign bell gives up to there (rarity by enemy table: mostly Common / Uncommon, one Rare, the Epic of the Osario pocket from M3 on, a piece
// +1 above the hero's level that is still locked). The best piece of each school is worn in the sockets the level allows (1st; 2nd from Nv5).
typedef struct { uint8_t prize, school, rarity, level, mech, socket; } MrGear;   // prize != 0xFF: fixed prize of that mech; socket 0xFF: bag
#define NOMECH ARPG_MECH_NONE
#define PRZ(mech, sock) { (mech), 0, 0, 0, 0, (sock) }
#define LOOT(sc, ra, lv, me, sock) { 0xFF, (sc), (ra), (lv), (me), (sock) }
#define BAG 0xFF
#define RAYO ARPG_SCHOOL_RAYO
#define EJEC ARPG_SCHOOL_EJECUCION
#define GLIF ARPG_SCHOOL_GLIFO
#define PECH ARPG_SCHOOL_PECHO
#define COM ARPG_RAR_COMMON
#define UNC ARPG_RAR_UNCOMMON
#define RAR ARPG_RAR_RARE
#define EPI ARPG_RAR_EPIC
static const MrGear s_gear_m2[] = {   // Nv3, M1 delivered + Cilicio of the detour
    PRZ(ARPG_MECH_ABSOLUCION, 0), PRZ(ARPG_MECH_CILICIO, 0),
    LOOT(RAYO, COM, 2, NOMECH, 0),
    LOOT(EJEC, UNC, 3, NOMECH, BAG), LOOT(PECH, COM, 2, NOMECH, BAG), LOOT(RAYO, RAR, 4, ARPG_MECH_LLAMA_VOTIVA, BAG),
};
static const MrGear s_gear_m3[] = {   // Nv4, + Tomo del Glifo and Redil, + the Epic of the Osario
    PRZ(ARPG_MECH_ABSOLUCION, 0), PRZ(ARPG_MECH_REDIL, 0), PRZ(ARPG_MECH_CILICIO, 0),
    LOOT(RAYO, UNC, 3, NOMECH, 0),
    LOOT(RAYO, RAR, 4, ARPG_MECH_LLAMA_VOTIVA, BAG), LOOT(EJEC, EPI, 3, ARPG_MECH_PIRA, BAG), LOOT(GLIF, COM, 3, NOMECH, BAG), LOOT(PECH, UNC, 3, NOMECH, BAG),
};
static const MrGear s_gear_m4[] = {   // Nv4 (780 XP), + Via Crucis
    PRZ(ARPG_MECH_ABSOLUCION, 0), PRZ(ARPG_MECH_REDIL, 0), PRZ(ARPG_MECH_VIA_CRUCIS, 0), PRZ(ARPG_MECH_CILICIO, 0),
    LOOT(RAYO, UNC, 3, NOMECH, BAG), LOOT(EJEC, EPI, 4, ARPG_MECH_PIRA, BAG), LOOT(GLIF, UNC, 3, NOMECH, BAG), LOOT(PECH, COM, 4, NOMECH, BAG),
    LOOT(RAYO, RAR, 5, ARPG_MECH_LLAMA_VOTIVA, BAG),
};
static const MrGear s_gear_m5[] = {   // Nv5, + Juicio and the Ampolla; 2nd socket open
    PRZ(ARPG_MECH_ABSOLUCION, 0), PRZ(ARPG_MECH_REDIL, 0), PRZ(ARPG_MECH_VIA_CRUCIS, 0), PRZ(ARPG_MECH_CILICIO, 0), PRZ(ARPG_MECH_JUICIO, 1), PRZ(ARPG_MECH_DOBLE_SELLO, BAG),
    LOOT(RAYO, RAR, 5, ARPG_MECH_LLAMA_VOTIVA, 1), LOOT(EJEC, EPI, 4, ARPG_MECH_PIRA, 1), LOOT(PECH, UNC, 4, NOMECH, 1),
    LOOT(RAYO, UNC, 4, NOMECH, BAG), LOOT(GLIF, UNC, 5, NOMECH, BAG), LOOT(EJEC, UNC, 5, NOMECH, BAG), LOOT(PECH, RAR, 5, ARPG_MECH_LLAGA, BAG), LOOT(RAYO, UNC, 6, NOMECH, BAG),
};
static const MrGear s_gear_m6[] = {   // Nv6, + Lanza de Longinos (in the bag, to be tried)
    PRZ(ARPG_MECH_ABSOLUCION, 0), PRZ(ARPG_MECH_REDIL, 0), PRZ(ARPG_MECH_VIA_CRUCIS, 0), PRZ(ARPG_MECH_CILICIO, 0), PRZ(ARPG_MECH_JUICIO, 1),
    PRZ(ARPG_MECH_LANZA, BAG), PRZ(ARPG_MECH_DOBLE_SELLO, BAG),
    LOOT(RAYO, RAR, 5, ARPG_MECH_LLAMA_VOTIVA, 1), LOOT(EJEC, EPI, 5, ARPG_MECH_PIRA, 1), LOOT(PECH, RAR, 5, ARPG_MECH_LLAGA, 1),
    LOOT(RAYO, UNC, 5, NOMECH, BAG), LOOT(EJEC, UNC, 5, NOMECH, BAG), LOOT(GLIF, UNC, 6, NOMECH, BAG), LOOT(PECH, UNC, 5, NOMECH, BAG),
};
static void apply_gear(const MrGear *g, int n) {
    for (int i = 0; i < n; i++) {
        int slot;
        if (g[i].prize != 0xFF) {
            slot = arpg_inv_minirom_prize(g[i].prize);
        } else {
            MiniromRelic r = { g[i].school, g[i].rarity, g[i].level, g[i].mech, 0, { 0, 0 }, { 0, 0 } };
            slot = arpg_inv_minirom_bag(&r);
        }
        if (slot >= 0 && g[i].socket != BAG) arpg_inv_minirom_wear(slot, g[i].socket);
    }
}

// Campaign ROM (DESIGN.md 7, "Seis penitencias"): the hero level of the start of each mission (the simulator of tools/campaign: 1, 3, 4, 4, 5, 6).
int minirom_room_forced(void) { return MR_MISION > 0; }

void minirom_apply_mission(int m) {
    static const uint8_t level[6] = { 1, 3, 4, 4, 5, 6 };
    static const uint16_t xp[6] = { 0, 42, 76, 360, 379, 51 };
    if (m < 0) m = 0;
    if (m > 5) m = 5;
    g_quest.delivered = (uint8_t)((1u << m) - 1u);     // M1..Mm delivered
    g_quest.carrying = 0;
    g_quest.boss_tier = 0;
    g_quest.offered = (uint8_t)m;                       // the voice has named the delivered ones; the next one is for the bonfire
    g_arpg.quest_delivered = g_quest.delivered;
    g_arpg.quest_offered = g_quest.offered;
    g_voto = (m == 2) ? VOTO_JURADO : VOTO_NINGUNO;      // M3 starts sworn (the bonfire swears it again)
    g_arpg.altars_lo |= 1u;                             // the altar of Nave 1
    g_arpg.last_altar = 0;
    if (m >= 3) { g_arpg.altars_lo |= 1u << 2; g_arpg.last_altar = 2; }   // M3 delivered: the altar of Nave 3 is lit
    g_arpg.level = level[m];
    g_arpg.xp = xp[m];                                  // the rest over the level, as arpg_sleep keeps it (cumulative 0, 222, 496, 780, 1279, 1911)
    g_arpg_level = g_arpg.level;
    if (m >= 2) { arpg_inv_minirom_glifo(); g_arpg.tips |= ARPG_TIP_GLIFO; }   // the Tomo del Glifo of M2's chest; its tip was already shown then
    switch (m) {
    case 1: apply_gear(s_gear_m2, (int)(sizeof(s_gear_m2) / sizeof(s_gear_m2[0]))); break;
    case 2: apply_gear(s_gear_m3, (int)(sizeof(s_gear_m3) / sizeof(s_gear_m3[0]))); break;
    case 3: apply_gear(s_gear_m4, (int)(sizeof(s_gear_m4) / sizeof(s_gear_m4[0]))); break;
    case 4: apply_gear(s_gear_m5, (int)(sizeof(s_gear_m5) / sizeof(s_gear_m5[0]))); break;
    case 5: apply_gear(s_gear_m6, (int)(sizeof(s_gear_m6) / sizeof(s_gear_m6[0]))); break;
    default: break;
    }
}

int minirom_boot(void) {
    int room = 0;                              // "pruebas" = the first room (Nave 1) with no population
    if (MR_SALA_CAMPAMENTO) {                  // the camp: the entry room is the one of the last altar, as in the game
        arpg_inv_new_game();
        g_arpg.level = 1;
        g_arpg_level = 1;
        return 1;
    }
    if (!MR_SALA_PRUEBAS) {
        room = enc_room_find(MR_SALA);
        if (room < 0) { g_minirom_dbg.error = 1; return 0; }
    }
    g_enc_debug.start_room = (uint8_t)(room + 1);
    if (MR_DESDE[0]) {
        g_enc_entry_from = enc_room_find(MR_DESDE);
        if (g_enc_entry_from < 0) { g_minirom_dbg.error = 1; return 0; }
    }
    g_enc_debug.god = MR_INVULNERABLE;
    g_enc_debug.boss_hp = MR_VIDA_JEFE;
#if MR_HEROE_MISION > 0
    arpg_inv_new_game();                       // the start of that mission of the campaign: previous ones delivered, its level, gear and xp
    minirom_apply_mission(MR_HEROE_MISION - 1);
#elif MR_EQUIPO_TODO
    g_arpg.level = 10;
    g_arpg.points = 0;
    arpg_inv_unlock_all();
    g_arpg_level = g_arpg.level;
#else
    arpg_inv_new_game();
#endif
    if (MR_NIVEL_HEROE > 0) { g_arpg.level = MR_NIVEL_HEROE; g_arpg_level = g_arpg.level; }
#if MR_N_BOLSA > 0
    {
        static const MiniromRelic bolsa[] = MR_BOLSA_DATOS;
        for (int i = 0; i < MR_N_BOLSA; i++) arpg_inv_minirom_bag(&bolsa[i]);
    }
#endif
    if (MR_TOMO_GLIFO) arpg_inv_minirom_glifo();
    if (MR_MISION > 0) minirom_apply_mission(MR_MISION - 1);   // "mision": the missions before it delivered, the level and the gear of the simulator (as the panel of the camp ROM does)
    if (MR_N_MECANICAS > 0) {
        if (g_arpg.level < 10) { g_arpg.level = 10; g_arpg_level = g_arpg.level; }   // its sockets are open
        for (int i = 0; i < MR_N_MECANICAS; i++) arpg_inv_minirom_equip(MR_MECANICAS[i]);
    }
    if (MR_SALAS_LIMPIAS) enc_minirom_progress(0, 1);       // every group of the cathedral already dead: nothing shuts a reja, nobody stands in the way
#if PERF_GLIFO_DS
    g_arpg.spell = 1;      // the Glifo tome is the active spell from the start
#endif
    return 1;
}

void minirom_boot_done(void) {
    s_booted = 1;
    g_minirom_dbg.restarts = 0;
}

void minirom_on_restart(void) {
    s_spawned = 0;
    s_dead_frames = 0;
    s_prog_t = 0;
    for (int i = 0; i < MR_MAX_LIST; i++) { s_slot[i] = -1; s_dead_for[i] = 0; }
    memset(s_prev_hp, 0, sizeof(s_prev_hp));
    if (s_booted) g_minirom_dbg.restarts++;
}

// Room the hero is said to come from (JSON "desde"): he lands by that door, as in the game. -1 = as at boot (the foot of the room).
int minirom_from_room(void) { return MR_DESDE[0] ? enc_room_find(MR_DESDE) : -1; }

int minirom_loot_floor(void) { return MR_PELDANO; }
int minirom_loot_chance(void) { return MR_PROB_BOTIN; }
int minirom_owns_select(void) { return MR_NIVEL_HEROE > 0; }

// SELECT held + L / R: the hero level -1 / +1 (held 0,4 s it repeats). Only in this mini ROM, to try pieces of every "Req. Nv.".
int minirom_level_chord(uint32_t keys_down, uint32_t keys_held) {
    static int s_hold;
    if (MR_NIVEL_HEROE <= 0 || !(keys_held & KEY_SELECT)) { s_hold = 0; return 0; }
    int d = 0;
    if (keys_down & KEY_L) d = -1;
    else if (keys_down & KEY_R) d = 1;
    if (keys_held & (KEY_L | KEY_R)) {
        if (++s_hold > 24 && (s_hold & 3) == 0) d = (keys_held & KEY_L) ? -1 : 1;
    } else {
        s_hold = 0;
    }
    if (d) {
        int lv = (int)g_arpg.level + d;
        if (lv < 1) lv = 1;
        if (lv > 40) lv = 40;
        g_arpg.level = (uint16_t)lv;
        g_arpg_level = g_arpg.level;
        arpg_inv_recalc();
        char msg[24];
        snprintf(msg, sizeof(msg), "Nv. héroe %d", lv);
        pickups_toast(msg, 90);
    }
    return 1;
}

int minirom_skip_population(void) { return MR_SALA_PRUEBAS || MR_N_ENEMIGOS > 0; }

uint32_t minirom_art_mask(void) {
    uint32_t mask = 0;
    for (int i = 0; i < list_n(); i++) {
        const EncEnemyDef d = { MR_ENEMIGOS[i].tipo, MR_ENEMIGOS[i].estado, 0, 0 };
        mask |= enc_minirom_art(&d);
    }
    return mask;
}

// The bag holds Via Crucis: the player will socket it in the room, so the hero's walking clip is loaded with the room from the start.
int minirom_hero_cargado(void) {
#if MR_N_BOLSA > 0
    static const MiniromRelic bolsa[] = MR_BOLSA_DATOS;
    for (int i = 0; i < MR_N_BOLSA; i++) if (bolsa[i].mech == ARPG_MECH_VIA_CRUCIS) return 1;
#endif
    return 0;
}

static void place_at(Enemy *enemies, int max_enemies, int i, int x, int y) {
    const EncEnemyDef d = { MR_ENEMIGOS[i].tipo, MR_ENEMIGOS[i].estado, 0, 0 };
    const int slot = enc_minirom_place(enemies, max_enemies, &d, x, y, i);
    s_slot[i] = (int8_t)slot;
    s_type[i] = slot >= 0 ? (uint8_t)enemies[slot].type : 0;
    s_dead_for[i] = 0;
}

static int s_boss_x, s_boss_y, s_boss_seen;   // target of tp_boss: the boss, else the first listed enemy, else any enemy

#if PERF_GLIFO_DS
static int s_pgd_frames, s_pgd_tp;
#endif

int minirom_teleport(int *x, int *y) {
#if PERF_GLIFO_DS
    if (s_pgd_tp) { s_pgd_tp = 0; *x = 256; *y = 1070; return 1; }   // between the two lateral gates (holes about y 872..1128): the encierro closes
#endif
    if (!g_minirom_dbg.tp_boss) return 0;
    g_minirom_dbg.tp_boss = 0;
    if (!s_boss_seen) return 0;
    *x = s_boss_x;
    *y = s_boss_y + 22;
    return 1;
}

int minirom_frame(int hero_x, int hero_y, Enemy *enemies, int max_enemies) {
    // "progreso.llevando": the objects arrive as when a mission group falls (name, "Llévalo a la hoguera", icon), a moment after the room shows.
    if (MR_LLEVANDO && s_prog_t <= 45 && ++s_prog_t == 45) enc_minirom_progress(MR_LLEVANDO, MR_SALAS_LIMPIAS);
#if PERF_GLIFO_DS
    if (s_pgd_frames < 1000 && ++s_pgd_frames == 60) s_pgd_tp = 1;      // once the room has settled
    if (g_player_state.max_mana > 0) g_player_state.mana = g_player_state.max_mana;
#endif
    // Listed enemies: placed once per run of the room (dx/dy from the hero, falling back towards him in steps when the
    // spot is a wall, as exvoto_test.c does) and, with "reaparecen", again 120 frames after each death at the same spot.
    if (list_n() > 0) {
        if (!s_spawned) {
            for (int i = 0; i < list_n(); i++) {
                const int rx = hero_x + MR_ENEMIGOS[i].dx, ry = hero_y + MR_ENEMIGOS[i].dy;
                int x = rx, y = ry;
                // A wall or a bench there: the nearest free spot around the requested point, in rings of 4 px.
                for (int r = 4; r <= 64 && !position_is_free(TO_FIXED(x), TO_FIXED(y)); r += 4) {
                    for (int k = 0; k < 16; k++) {
                        const int cx = rx + (s_ring_x[k] * r) / 4, cy = ry + (s_ring_y[k] * r) / 4;
                        if (position_is_free(TO_FIXED(cx), TO_FIXED(cy))) { x = cx; y = cy; break; }
                    }
                }
                s_px[i] = (int16_t)x;
                s_py[i] = (int16_t)y;
                s_shift[i] = (int16_t)(abs(x - rx) > abs(y - ry) ? abs(x - rx) : abs(y - ry));
                place_at(enemies, max_enemies, i, x, y);
            }
            s_spawned = 1;
        } else if (MR_REAPARECEN) {
            for (int i = 0; i < list_n(); i++) {
                const int s = s_slot[i];
                const Enemy *e = s >= 0 ? &enemies[s] : 0;
                if (e && e->active && e->hp > 0 && e->type == s_type[i]) { s_dead_for[i] = 0; continue; }
                if (++s_dead_for[i] >= MR_RESPAWN_FRAMES) place_at(enemies, max_enemies, i, s_px[i], s_py[i]);
            }
        }
    }

    int alive = 0, boss = 0;
    s_boss_seen = 0;
    int any_x = 0, any_y = 0, any_seen = 0;
    int32_t hp_sum = 0;
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active) { if (i < 64) s_prev_hp[i] = 0; continue; }
        if (i < 64) {
            if (s_prev_hp[i] > 0 && e->hp < s_prev_hp[i] && g_minirom_dbg.hits < 0xFFFF) g_minirom_dbg.hits++;
            s_prev_hp[i] = (int16_t)(MR_INMORTALES && e->hp > 0 ? e->max_hp : e->hp);
        }
        if (MR_INMORTALES && e->hp > 0) e->hp = e->max_hp;
        if (e->hp <= 0) continue;
        alive++;
        if (!any_seen && e->hp > 0) { any_x = TO_INT(e->x); any_y = TO_INT(e->y); any_seen = 1; }
        hp_sum += e->hp;
        if (!boss && (e->type == ENEMY_TYPE_ABANDERADO || e->type == ENEMY_TYPE_CAMPANERO)) {
            boss = e->hp;
            s_boss_x = TO_INT(e->x);
            s_boss_y = TO_INT(e->y);
            s_boss_seen = 1;
        }
    }
    g_minirom_dbg.room = (int16_t)enc_room_current();
    g_minirom_dbg.room_ok = (uint8_t)(MR_SALA_PRUEBAS ? enc_room_current() == 0 : strcmp(enc_room_name(), MR_SALA) == 0);
    g_minirom_dbg.enemies = (int16_t)alive;
    g_minirom_dbg.enemy_hp = hp_sum;
    g_minirom_dbg.boss_hp = boss;
    g_minirom_dbg.hero_hp = g_player_state.hp;
    if (!s_boss_seen) {
        const int s0 = list_n() > 0 ? s_slot[0] : -1;
        if (s0 >= 0 && enemies[s0].active && enemies[s0].hp > 0) { s_boss_x = TO_INT(enemies[s0].x); s_boss_y = TO_INT(enemies[s0].y); s_boss_seen = 1; }
        else if (any_seen) { s_boss_x = any_x; s_boss_y = any_y; s_boss_seen = 1; }
    }
    {
        uint32_t mm = 0;
        for (int k = 0; k < MR_N_MECANICAS && k < 32; k++) if (arpg_inv_has_mechanic(MR_MECANICAS[k])) mm |= 1u << k;
        g_minirom_dbg.mech_mask = mm;
    }
    g_minirom_dbg.hero_x = (int16_t)hero_x;
    g_minirom_dbg.hero_y = (int16_t)hero_y;
    for (int i = 0; i < 4 && i < list_n(); i++) {
        const int s = s_slot[i];
        const Enemy *e = s >= 0 ? &enemies[s] : 0;
        const int ok = e && e->active && e->type == s_type[i];
        g_minirom_dbg.list[i].alive = (uint8_t)(ok && e->hp > 0);
        if (!ok) continue;
        const int ex = TO_INT(e->x), ey = TO_INT(e->y);
        g_minirom_dbg.list[i].x = (int16_t)ex;
        g_minirom_dbg.list[i].y = (int16_t)ey;
        g_minirom_dbg.list[i].type = (uint8_t)e->type;
        g_minirom_dbg.list[i].drift = (int16_t)(abs(ex - s_px[i]) > abs(ey - s_py[i]) ? abs(ex - s_px[i]) : abs(ey - s_py[i]));
        g_minirom_dbg.list[i].shift = s_shift[i];
    }
    g_minirom_dbg.frames++;
    g_minirom_dbg.frozen = 0;
    if (MR_SALA_CAMPAMENTO || MR_MISION > 0) return 0;      // the campaign ROM (camp or "mision") plays like the game: death and the end of the demo go to the camp (main.c)

    if (g_player_state.is_dead || g_player_state.hp <= 0) {
        if (++s_dead_frames >= MR_DEATH_FRAMES) return 1;
    } else {
        s_dead_frames = 0;
    }
    return 0;
}

#else
typedef int minirom_disabled_translation_unit;
#endif
