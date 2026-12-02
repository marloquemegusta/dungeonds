#include "remate_test.h"

#if ARPG_REMATE_TEST

#include <string.h>
#include "collision.h"
#include "arpg_inv.h"
#include "allies.h"
#include "arpg.h"
#include "arpg_progress.h"
#include "levgesto.h"

#if LEVANTAR_TEST
#define RT_COUNT 15
#define RT_WALKER(k) ((k) == 9 || (k) == 10)
// Two boots of the same room (the art of everything together does not fit): A has the Charger and no Parroco / Super Monja, B the reverse.
#define RT_SKIP(k) (((k) == 6 && LEVANTAR_SALA_B) || (((k) == 7 || (k) == 8) && !LEVANTAR_SALA_B))
#else
#define RT_COUNT 8
#endif
#define RT_DELAY_FRAMES 120     // ~2 s tras caer antes de reaparecer en su sitio
#define RT_PACK (-1)            // pack -1: ni el despertar de encounters ni enc_untouchable() los toca
#define RT_MAX_HP 400           // con hp = 101 cualquier punetazo (1..100) lo deja en <= 25 %: tambalea sin morir
#define RT_HP 101

#if LEVANTAR_TEST
// Levantar room (offsets from the hero's start, north = negative y). Slots 0-6 keep their order (the old scenarios read them):
//  0 Monja de cera (-56,-50), 1 Monaguillo (0,-50), 2 Bebe (56,-50): rematable (RT_HP), the three to raise next to the hero
//  (a pew blocks (56,-50): the Bebe lands at (28,-25); pews fill x >= +36 at y = -86..-72, -44..-30 and -2; lanes y = -58 and -16 stay free).
//  3, 4 sparring Bebes (-30,-190), (34,-190); 5 Ojo (80,-120); 6 Charger (-80,-140): lots of life.
//  7 Parroco (-110,-50), 8 Super Monja (-100,-80): rematable, for the tier-3 chain (Desacato / Sacrificio).
//  11-14 four more rematable Bebes on the north band y = -100 (x -90, -60, -30, 0): extra bodies to raise (Procesion, tope).
//  9, 10 crossers (Bebes, pack RT_PACK_WALK), parked at (60,-100) and (84,-100) until Cadena de penitente is equipped; then they walk the free lanes y = -16 (slot 9) and y = -58 (slot 10), between the pews between x = -40 and x = +85, there and back, through the
//  chains between the hero and his raised row (chain_penitente: the chain hurts what crosses it).
static const EnemyType s_types[RT_COUNT] = { ENEMY_TYPE_EXVOTO, ENEMY_TYPE_MONAGUILLO, ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE,
                                             ENEMY_TYPE_SHOOTER, ENEMY_TYPE_CHARGER, ENEMY_TYPE_PARROCO, ENEMY_TYPE_MONJA,
                                             ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE,
                                             ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE, ENEMY_TYPE_BEBE };
static const int16_t s_off[RT_COUNT][2] = { {-56, -50}, {0, -50}, {56, -50}, {-30, -190}, {34, -190}, {80, -120}, {-80, -140},
                                            {-110, -50}, {-100, -80}, {60, -100}, {84, -100},
                                            {-90, -100}, {-60, -100}, {-30, -100}, {0, -100} };
static const int16_t s_hp[RT_COUNT] = { RT_HP, RT_HP, RT_HP, 900, 900, 900, 900, RT_HP, RT_HP, 900, 900, RT_HP, RT_HP, RT_HP, RT_HP };
// Crossers' two waypoints (x offsets from the start; y is the one of s_off).
static const int16_t s_walk_dx[RT_COUNT][2] = { {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {-40, 85}, {85, -40}, {0, 0}, {0, 0}, {0, 0}, {0, 0} };
#else
#define RT_SKIP(k) 0
static const EnemyType s_types[RT_COUNT] = {
    // Fila (de oeste a este): la Super Monja queda a 120 px de la Monja de cera y del Monaguillo (> radio de posesion + histeresis)
    ENEMY_TYPE_EXVOTO, ENEMY_TYPE_MONAGUILLO, ENEMY_TYPE_BEBE, ENEMY_TYPE_PARROCO, ENEMY_TYPE_MONJA,
    // Grupo aparte, al norte: Super Monja con una Monja de cera y un Monaguillo pegados (poseidos, en arana)
    ENEMY_TYPE_MONJA, ENEMY_TYPE_EXVOTO, ENEMY_TYPE_MONAGUILLO,
};
// Desplazamientos respecto al heroe (norte = y negativo).
static const int16_t s_off[RT_COUNT][2] = {
    {-80, -60}, {-40, -60}, {0, -60}, {40, -60}, {80, -60},
    {0, -190}, {-26, -176}, {26, -176},
};
static const int16_t s_hp[RT_COUNT] = { RT_HP, RT_HP, RT_HP, RT_HP, RT_HP, RT_HP, RT_HP, RT_HP };
#endif

static int16_t s_pos[RT_COUNT][2];   // posicion absoluta de cada uno (fijada la primera vez)
static int s_slot[RT_COUNT];         // indice en enemies[] (-1 = ninguno)
static int s_dead[RT_COUNT];         // frames desde que cayo
static int s_ready;
static int16_t s_hero0[2];            // hero's start (the offsets hang from it)
static uint8_t s_leg[RT_COUNT];       // crossers: 0 = heading to waypoint 1, 1 = back

#if LEVANTAR_TEST
static void rt_state_update(Enemy *en, int max_enemies, int hero_x, int hero_y);
static void rt_cmd_update(void);
static int s_walk_force;            // cmd 7: the crossers walk even without the relic (sala capture)
static void rt_inv_state_update(void);
#endif

void remate_test_reset(void) {
    s_ready = 0;
    for (int k = 0; k < RT_COUNT; k++) { s_slot[k] = -1; s_dead[k] = 0; }
}

// Mismos campos que place_enemy() de encounters_act1.c: despierto (CHASE) y con la vida justa para tambalear al primer golpe.
static void rt_place(Enemy *e, EnemyType type, int x, int y, int ordinal, int hp) {
    memset(e, 0, sizeof(*e));
    e->x = TO_FIXED(x);
    e->y = TO_FIXED(y);
    e->active = 1;
    e->type = type;
    e->pack = (RT_COUNT > 9 && RT_WALKER(ordinal)) ? RT_PACK_WALK : RT_PACK;
    e->char_id = enemy_type_char_id(type);
    e->max_hp = hp > RT_MAX_HP ? hp : RT_MAX_HP;
    e->hp = hp;
    e->dir = 4;
    e->strafe_dir = (ordinal & 1) ? 1 : -1;
    e->state = ENEMY_STATE_CHASE;
    if (type == ENEMY_TYPE_SHOOTER) {                  // the Ojo holds its post (as in ojo_test.c)
        e->home_flags = ENEMY_HOME_SET;
        *enemy_home_x(e) = x;
        *enemy_home_y(e) = y;
    }
}

void remate_test_update(Enemy *enemies, int max_enemies, int hero_x, int hero_y) {
    if (!s_ready) {
#if LEVANTAR_TEST
        for (int b = 0; b < ARPG_INV_BAG; b++) {       // the tome of Levantar goes on at once (the spell is picked in the radial)
            const ArpgInvItem *it = arpg_inv_bag_item(b);
            if (it && it->kind == ARPG_ITEM_TOME && it->school == ARPG_SCHOOL_LEVANTAR) { arpg_inv_equip_tome(b); break; }
        }
#endif
        for (int k = 0; k < RT_COUNT; k++) {
            int x = hero_x + s_off[k][0], y = hero_y + s_off[k][1];
            for (int t = 0; t < 6 && !position_is_free(TO_FIXED(x), TO_FIXED(y)); t++) {
                x = hero_x + s_off[k][0] * (5 - t) / 6;
                y = hero_y + s_off[k][1] * (5 - t) / 6;
            }
            s_pos[k][0] = (int16_t)x;
            s_pos[k][1] = (int16_t)y;
            s_slot[k] = -1;
            s_dead[k] = RT_DELAY_FRAMES;     // aparecen ya
        }
        s_hero0[0] = (int16_t)hero_x;
        s_hero0[1] = (int16_t)hero_y;
        s_ready = 1;
    }
    for (int k = 0; k < RT_COUNT; k++) {
        int i = s_slot[k];
        if (i >= 0 && enemies[i].active && enemies[i].hp > 0 && !g_enemy_ally[i] && enemies[i].pack == (RT_COUNT > 9 && RT_WALKER(k) ? RT_PACK_WALK : RT_PACK) && enemies[i].type == s_types[k]) {
            s_dead[k] = 0;
            continue;
        }
        s_slot[k] = -1;
        if (s_dead[k] < RT_DELAY_FRAMES) { s_dead[k]++; continue; }
        if (RT_SKIP(k)) continue;
        for (int t = 0; t < max_enemies; t++) {
            const int j = t == 0 ? k : (t <= k ? t - 1 : t);        // its own slot first (the scenarios address e<k>), then the first free one
            if (j >= max_enemies || enemies[j].active) continue;
            rt_place(&enemies[j], s_types[k], s_pos[k][0], s_pos[k][1], k, s_hp[k]);
            s_slot[k] = j;
            s_dead[k] = 0;
            break;
        }
    }
#if LEVANTAR_TEST
    rt_cmd_update();
    rt_state_update(enemies, max_enemies, hero_x, hero_y);
    rt_inv_state_update();
#endif
}

#if LEVANTAR_TEST
#define RT_MECH_SLOTS 24      // the scenarios address g_lev_state by byte offset: the arrays keep their 24-slot width; mechanics beyond it go to the *_hi arrays at the end
#define RT_MECH_HI (ARPG_MECH_COUNT - RT_MECH_SLOTS)
_Static_assert(ARPG_MECH_COUNT > RT_MECH_SLOTS, "g_lev_state: the *_hi arrays would have size 0 (ARPG_MECH_COUNT must exceed RT_MECH_SLOTS)");
// State read by the levantar2_* scenarios (symbol g_lev_state). Everything comes from public reads (allies.h, arpg.h, enemies[]).
typedef struct {
    int32_t allies;          // 0   raised allies alive (g_enemy_ally && active && hp > 0)
    int32_t latest_slot;     // 4   the most recently raised (the one with most frames left), -1 if none
    int32_t latest_hp;       // 8   its life
    int32_t latest_dmg;      // 12  its bite: damage of its type * Potencia %
    int32_t latest_frames;   // 16  frames left before it melts (0xFFFF = never)
    int32_t charger_target;  // 20  while the Charger (slot 6) telegraphs or charges: -1 = the hero, n >= 0 = the ally slot it aims at; -2 = not aiming
    int32_t crossers_hp;     // 24  life of the two crossers (slots 9 + 10): they lose it on the chains
    int32_t parroco_ally;    // 28  slot 7 is an ally (1/0)
    int32_t smonja_ally;     // 32  slot 8 is an ally (1/0)
    int32_t charger_seen;    // 36  latched: last charger_target seen while aiming (-2 until the first; reset with cmd 9)
    int32_t allies_max;      // 40  latched: most allies alive at once (reset with cmd 9)
    int32_t bag_count;       // 44  pieces in the bag
    int32_t wax;             // 48  wax (what melting gives)
    uint8_t bag_mech[RT_MECH_SLOTS];   // 52  relics in the bag per mechanic id (ARPG_MECH_*)
    uint8_t bag_line[ARPG_LINE_COUNT];   // 76  relics in the bag per line kind (ARPG_LINE_*)
    uint8_t eq_mech[RT_MECH_SLOTS];    // 92  relics in sockets per mechanic id
    uint8_t eq_line[ARPG_LINE_COUNT];    // 116 relics in sockets per line kind
    int32_t cmd_res;         // 132 result of the last cmd (bag slot used, or -1)
    int32_t crossers_hp0;    // 136 crossers_hp when cmd 9 last ran
    int32_t crossers_rem;    // 140 (hp0 - crossers_hp) modulo the value of Cadena de penitente: 0 when every loss is a whole number of hits
    int32_t gesto_active;    // 144 Elias's chaining gesture is playing (1/0)
    int32_t gesto_frame;     // 148 its photo (0..27)
    int32_t gesto_dir;       // 152 its direction (0..7)
    int32_t gesto_starts;    // 156 gestures started since boot
    int32_t sbrk_free;       // 160 bytes the heap can still grow (getHeapLimit - getHeapEnd)
    uint8_t bag_mech_hi[RT_MECH_HI];     // 164 relics in the bag of mechanic ids RT_MECH_SLOTS.. (Via Crucis, Juicio)
    uint8_t eq_mech_hi[RT_MECH_HI];      // 164 + RT_MECH_HI: the same in sockets
} LevState;
volatile LevState g_lev_state = { 0, -1, 0, 0, 0, -2, 0, 0, 0, -2, 0, 0, 0, {0}, {0}, {0}, {0}, -1, 0, 0, 0, 0, 0, 0, 0, {0}, {0} };

// Mailbox the scenarios poke (symbol g_lev_cmd): they equip and arrange pieces by state, whatever order the bag has.
//  cmd 1 arg = mech: equips the first bag relic with that mechanic into a free socket of its own school.
//  cmd 2 arg = line kind: equips the first Levantar bag relic whose lines include it.
//  cmd 3: empties the Levantar and Ejecucion sockets, discarding the relics (the bag of ARPG_ALL_UNLOCKED has no room to take them back).
//  cmd 4: empties the sockets of EVERY school (no aura of any school left that could do damage), discarding the relics.
//  cmd 5 arg = n: sets to n the value of every equipped Sequito line (to push the total past the cap of 8).
//  cmd 6 arg = mech (-1 = any Levantar relic): moves that bag piece to slot 0 (and bag slot 0 to its place).
//  cmd 7 arg = 0/1: the crossers walk even without Cadena de penitente equipped (room demo).
//  cmd 8 arg = 1/0: pins every live ally at the place it stands now (rewritten each frame, so a chain pulled taut stays taut); 0 frees them.
//  cmd 9: resets the latches (allies_max, charger_seen, crossers_hp0).
typedef struct { int32_t cmd; int32_t arg; } LevCmd;
volatile LevCmd g_lev_cmd;
extern Enemy g_enemies[];   // main.c
static int s_pin_on;
static fixed s_pin_x[MAX_GAMEPLAY_ENEMIES], s_pin_y[MAX_GAMEPLAY_ENEMIES];

static int rt_equip_bag(int b) {
    const ArpgInvItem *it = arpg_inv_bag_item(b);
    if (!it || it->kind != ARPG_ITEM_RELIC) return 0;
    const int school = it->school;
    for (int k = 0; k < arpg_inv_socket_count(school); k++)
        if (!arpg_inv_socket_item(school, k) && arpg_inv_equip_relic(b, school, k)) { arpg_inv_recalc(); return 1; }
    for (int k = arpg_inv_socket_count(school) - 1; k >= 0; k--)       // every socket taken (arpg-todo fills them): swap the last open one
        if (arpg_inv_socket_open(school, k) && arpg_inv_swap_relic(b, school, k)) { arpg_inv_recalc(); return 1; }
    return 0;
}

static int rt_has_line(const ArpgInvItem *it, int line) {
    for (int i = 0; i < it->nlines && i < 2; i++) if (it->line_kind[i] == line) return 1;
    return 0;
}

static void rt_cmd_update(void) {
    const int c = g_lev_cmd.cmd;
    if (!c) return;
    const int a = g_lev_cmd.arg;
    int res = -1;
    g_lev_cmd.cmd = 0;
    if (c == 1 || c == 2) {
        for (int b = 0; b < ARPG_INV_BAG && res < 0; b++) {
            const ArpgInvItem *it = arpg_inv_bag_item(b);
            if (!it || it->kind != ARPG_ITEM_RELIC) continue;
            if (c == 1 ? it->mech != a : (it->school != ARPG_SCHOOL_LEVANTAR || !rt_has_line(it, a))) continue;
            if (rt_equip_bag(b)) res = b;
        }
    } else if (c == 3) {
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) {             // discarded, not returned: the bag of ARPG_ALL_UNLOCKED is full (16 of 16)
            ArpgInvItem *lv = &g_arpg.inv.socket[ARPG_SCHOOL_LEVANTAR][k], *ej = &g_arpg.inv.socket[ARPG_SCHOOL_EJECUCION][k];
            memset(lv, 0, sizeof(*lv)); lv->mech = ARPG_MECH_NONE;   // (ARPG_ITEM_EMPTY is 0)
            memset(ej, 0, sizeof(*ej)); ej->mech = ARPG_MECH_NONE;
        }
        arpg_inv_recalc();
        res = 0;
    } else if (c == 4) {
        for (int sc = 0; sc < ARPG_INV_SCHOOLS; sc++)
            for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
                ArpgInvItem *w = &g_arpg.inv.socket[sc][k];
                memset(w, 0, sizeof(*w)); w->mech = ARPG_MECH_NONE;
            }
        arpg_inv_recalc();
        res = 0;
    } else if (c == 8) {
        s_pin_on = a;
        if (a) for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) { s_pin_x[i] = g_enemies[i].x; s_pin_y[i] = g_enemies[i].y; }
        res = 0;
    } else if (c == 5) {
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
            const ArpgInvItem *it = arpg_inv_socket_item(ARPG_SCHOOL_LEVANTAR, k);
            if (!it) continue;
            ArpgInvItem *w = &g_arpg.inv.socket[ARPG_SCHOOL_LEVANTAR][k];
            for (int i = 0; i < it->nlines && i < 2; i++) if (it->line_kind[i] == ARPG_LINE_LEV_SEQUITO) { w->line_val[i] = (int16_t)a; res = k; }
        }
        arpg_inv_recalc();
    } else if (c == 6) {
        for (int b = 0; b < ARPG_INV_BAG && res < 0; b++) {
            const ArpgInvItem *it = arpg_inv_bag_item(b);
            if (!it || it->kind != ARPG_ITEM_RELIC) continue;
            if (a < 0 ? (it->school != ARPG_SCHOOL_LEVANTAR) : (it->mech != a)) continue;
            res = b;
        }
        if (res > 0) { ArpgInvItem t = g_arpg.inv.bag[0]; g_arpg.inv.bag[0] = g_arpg.inv.bag[res]; g_arpg.inv.bag[res] = t; res = 0; }   // res: where the piece now is (always slot 0)
    } else if (c == 7) {
        s_walk_force = a;
        res = 0;
    } else if (c == 9) {
        g_lev_state.allies_max = 0;
        g_lev_state.charger_seen = -2;
        g_lev_state.crossers_hp0 = g_lev_state.crossers_hp;
        res = 0;
    }
    g_lev_state.cmd_res = res;
}

static void rt_inv_state_update(void) {
    g_lev_state.bag_count = arpg_inv_bag_count();
    g_lev_state.wax = g_arpg.inv.wax;
    for (int i = 0; i < RT_MECH_SLOTS; i++) { g_lev_state.bag_mech[i] = 0; g_lev_state.eq_mech[i] = 0; }
    for (int i = 0; i < RT_MECH_HI; i++) { g_lev_state.bag_mech_hi[i] = 0; g_lev_state.eq_mech_hi[i] = 0; }
    for (int i = 0; i < ARPG_LINE_COUNT; i++) { g_lev_state.bag_line[i] = 0; g_lev_state.eq_line[i] = 0; }
    for (int b = 0; b < ARPG_INV_BAG; b++) {
        const ArpgInvItem *it = arpg_inv_bag_item(b);
        if (!it || it->kind != ARPG_ITEM_RELIC) continue;
        if (it->mech < RT_MECH_SLOTS) g_lev_state.bag_mech[it->mech]++;
        else if (it->mech < ARPG_MECH_COUNT) g_lev_state.bag_mech_hi[it->mech - RT_MECH_SLOTS]++;
        for (int i = 0; i < it->nlines && i < 2; i++) if (it->line_kind[i] < ARPG_LINE_COUNT) g_lev_state.bag_line[it->line_kind[i]]++;
    }
    for (int sc = 0; sc < ARPG_INV_SCHOOLS; sc++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
            const ArpgInvItem *it = arpg_inv_socket_item(sc, k);
            if (!it || it->kind != ARPG_ITEM_RELIC) continue;
            if (it->mech < RT_MECH_SLOTS) g_lev_state.eq_mech[it->mech]++;
            else if (it->mech < ARPG_MECH_COUNT) g_lev_state.eq_mech_hi[it->mech - RT_MECH_SLOTS]++;
            for (int i = 0; i < it->nlines && i < 2; i++) if (it->line_kind[i] < ARPG_LINE_COUNT) g_lev_state.eq_line[it->line_kind[i]]++;
        }
}

static void rt_state_update(Enemy *en, int max_enemies, int hero_x, int hero_y) {
    int n = 0, best = -1, best_t = -1;
    for (int i = 0; i < max_enemies && i < MAX_GAMEPLAY_ENEMIES; i++) {
        if (!g_enemy_ally[i] || !en[i].active || en[i].hp <= 0) continue;
        n++;
        if ((int)g_ally_timer[i] > best_t) { best_t = g_ally_timer[i]; best = i; }
    }
    g_lev_state.allies = n;
    g_lev_state.gesto_active = levgesto_active();
    g_lev_state.gesto_frame = levgesto_frame();
    g_lev_state.gesto_dir = levgesto_dir();
    g_lev_state.gesto_starts = g_levgesto_starts;
    {
        extern unsigned char *getHeapEnd(void);
        extern unsigned char *getHeapLimit(void);
        g_lev_state.sbrk_free = (int32_t)(getHeapLimit() - getHeapEnd());
    }
    if (n > g_lev_state.allies_max) g_lev_state.allies_max = n;
    g_lev_state.latest_slot = best;
    g_lev_state.latest_hp = best >= 0 ? en[best].hp : 0;
    g_lev_state.latest_dmg = best >= 0 ? (arpg_enemy_damage(en[best].type) * lev_potencia_pct()) / 100 : 0;
    g_lev_state.latest_frames = best >= 0 ? best_t : 0;
    g_lev_state.crossers_hp = (en[9].active ? en[9].hp : 0) + (en[10].active ? en[10].hp : 0);
    {   // the loss since cmd 9, as a remainder of the piece's value (a loop: no division by a variable)
        int loss = g_lev_state.crossers_hp0 - g_lev_state.crossers_hp;
        const int v = arpg_inv_mechanic_value(ARPG_MECH_CADENA_PENITENTE);
        if (v > 0) while (loss >= v) loss -= v;
        g_lev_state.crossers_rem = loss;
    }
    if (s_pin_on)
        for (int i = 0; i < max_enemies && i < MAX_GAMEPLAY_ENEMIES; i++)
            if (g_enemy_ally[i] && en[i].active && en[i].hp > 0) { en[i].x = s_pin_x[i]; en[i].y = s_pin_y[i]; }
    g_lev_state.parroco_ally = 0; g_lev_state.smonja_ally = 0;      // a live raised Parroco / Super Monja (by type, wherever it landed)
    for (int i = 0; i < max_enemies && i < MAX_GAMEPLAY_ENEMIES; i++) {
        if (!g_enemy_ally[i] || !en[i].active || en[i].hp <= 0) continue;
        if (en[i].type == ENEMY_TYPE_PARROCO) g_lev_state.parroco_ally = 1;
        else if (en[i].type == ENEMY_TYPE_MONJA) g_lev_state.smonja_ally = 1;
    }
    const int c = 6;      // the Charger is slot 6 (as the scenarios read it)
    if (en[c].active && (en[c].state == ENEMY_STATE_TELEGRAPH || en[c].state == ENEMY_STATE_CHARGE)) {
        // the aim is a unit vector in ground metric (y doubled): the candidate whose direction is closest to it (smallest cross, dot > 0)
        int bt = -1, bc = 0x7fffffff;
        for (int t = -1; t < max_enemies && t < MAX_GAMEPLAY_ENEMIES; t++) {
            int dx, dy;
            if (t < 0) { dx = hero_x - TO_INT(en[c].x); dy = hero_y - TO_INT(en[c].y); }
            else if (g_enemy_ally[t] && en[t].active && en[t].hp > 0) { dx = TO_INT(en[t].x - en[c].x); dy = TO_INT(en[t].y - en[c].y); }
            else continue;
            dy *= 2;
            const int dot = en[c].aim_dir_x * dx + en[c].aim_dir_y * dy;
            int cross = en[c].aim_dir_x * dy - en[c].aim_dir_y * dx;
            if (cross < 0) cross = -cross;
            if (dot > 0 && cross < bc) { bc = cross; bt = t; }
        }
        g_lev_state.charger_target = bt;
        g_lev_state.charger_seen = bt;
    } else {
        g_lev_state.charger_target = -2;
    }
}

// Target of a crosser this frame (world px, fixed): the waypoint it is walking to; it turns at 8 px. Returns 0 if `e` is not one.
int remate_test_walk_target(const Enemy *e, const Enemy *enemies, fixed *tx, fixed *ty) {
    int k = -1;
    const int idx = (int)(e - enemies);   // the crossers are slots 9 and 10 (the scenarios may park and re-place them by poke)
    if (idx == 9 || idx == 10) k = idx;
    if (k >= 0 && !s_walk_force && !arpg_inv_has_mechanic(ARPG_MECH_CADENA_PENITENTE)) return 0;   // parked until the relic is on: nothing else in the room is about the chains
    if (k < 0) return 0;
    const int wx = s_hero0[0] + s_walk_dx[k][s_leg[k]];
    const int wy = s_hero0[1] - (k == 9 ? 16 : 58);      // two free lanes between the pews (y = -16 and -58), so the two never meet head on
    const int dx = TO_INT(e->x) - wx;
    if (dx < 8 && dx > -8) s_leg[k] ^= 1;
    *tx = TO_FIXED(wx);
    *ty = TO_FIXED(wy);
    return 1;
}
#endif

#else
typedef int remate_test_disabled_translation_unit;
#endif
