#include "lev_auras.h"
#include <nds.h>
#include <stdint.h>
#include <string.h>
#include "allies.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "chains.h"
#include "collision.h"
#include "enemy_ai.h"
#include "groundfx.h"
#include "lev_tier3.h"
#include "upgrades.h"
#if ENCOUNTERS_PROTO
#include "encounters_act1.h"
#endif

// The three auras of Levantar (DESIGN.md 18):
//  - Cadena de penitente: the taut stretch of a chain hurts the enemy that crosses it (once per 30 frames each).
//  - Exvoto reventado: an ally that ends bursts into boiling wax (damage in an area + Quemado); touching one bursts it at will.
//  - Velatorio: an enemy near an ally goes for the nearest one instead of the hero (lev_taunt_target; the same mechanism as the
//    Parroco's shield, Desacato).
// The blast is queued and run from lev_auras_update (called from allies_update), not inside the death hook: a blast from inside
// the hook would damage other enemies while the first death is still being processed.
extern Enemy g_enemies[];   // main.c

// Muted effect colours (the FX_SH_* of weapons.c: ivory, gold, amber, ember, crimson, deep).
#define C_IVORY (RGB15(29, 25, 19) | BIT(15))
#define C_GOLD  (RGB15(27, 20, 11) | BIT(15))
#define C_AMBER (RGB15(24, 15, 7) | BIT(15))
#define C_EMBER (RGB15(20, 9, 5) | BIT(15))
#define C_CRIMS (RGB15(15, 5, 4) | BIT(15))

// ---- state per frame: the mechanics (read once) and the list of allies that are up ----
static uint8_t s_has_cad, s_has_vel;
static int s_cad_dmg;
static uint8_t s_al[LEV_MAX];
static int s_n_al;
static uint32_t s_tick;

// ---- same rules as the allies' own targeting (allies.c foe_ok): never asleep, hidden, reeling or being finished ----
static int foe_ok(const Enemy *c, int wobble_ok) {
    if (!c->active || c->hp <= 0) return 0;
    if (c->state == ENEMY_STATE_EMERGE || c->state == ENEMY_STATE_SUSPENDED || c->state == ENEMY_STATE_DEAD ||
        c->state == ENEMY_STATE_REMATE || c->state == ENEMY_STATE_DORMANT) return 0;
    if (c->state == ENEMY_STATE_WOBBLE && !wobble_ok) return 0;
    if (c->home_flags & ENEMY_HOME_HIDDEN) return 0;
#if ENCOUNTERS_PROTO
    if (enc_untouchable(c)) return 0;
#endif
    return 1;
}

// ---------------------------------------------------------------------------
// Sparks of the chain (short) and bursts of wax
// ---------------------------------------------------------------------------
#define SPARKS 6
#define SPARK_LIFE 10
typedef struct { int x, y, z, life; } Spark;
static Spark s_spark[SPARKS];

#define BURSTS 4
#define BURST_LIFE 16
#define BURST_ROWS 56                       // rows of the occlusion cache (dy + 28)
typedef struct { int x, y, life; int8_t hid[BURST_ROWS]; } Burst;
static Burst s_burst[BURSTS];

static void spark_add(int x, int y, int z) {
    int k = 0;
    for (int i = 0; i < SPARKS; i++) {
        if (s_spark[i].life <= 0) { k = i; break; }
        if (s_spark[i].life < s_spark[k].life) k = i;
    }
    s_spark[k].x = x; s_spark[k].y = y; s_spark[k].z = z; s_spark[k].life = SPARK_LIFE;
}

static void burst_add(int x, int y) {
    int k = 0;
    for (int i = 0; i < BURSTS; i++) {
        if (s_burst[i].life <= 0) { k = i; break; }
        if (s_burst[i].life < s_burst[k].life) k = i;
    }
    Burst *b = &s_burst[k];
    b->x = x; b->y = y; b->life = BURST_LIFE;
    for (int r = 0; r < BURST_ROWS; r++) b->hid[r] = -1;
}

// ---------------------------------------------------------------------------
// Exvoto reventado
// ---------------------------------------------------------------------------
#define ALLY_BLAST_QUEUE LEV_MAX            // every ally can end in the same frame
static int s_blast_x[ALLY_BLAST_QUEUE], s_blast_y[ALLY_BLAST_QUEUE];
static int s_blast_count;

static void ally_blast(int bx, int by, Enemy *enemies, int max_enemies) {
    const int r2 = ARPG_ALLY_BLAST_RADIUS * ARPG_ALLY_BLAST_RADIUS;
    int dmg = arpg_inv_mechanic_value(ARPG_MECH_REVENTADO);              // the figure of the piece, read once per blast
    if (dmg <= 0) dmg = ARPG_ALLY_BLAST_DAMAGE;
    dmg = upgrades_fire_damage(dmg);
    burst_add(bx, by);
    for (int i = 0; i < max_enemies; i++) {
        if (i < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[i]) continue;   // allies never hurt allies
        Enemy *e = &enemies[i];
        if (!foe_ok(e, 1)) continue;
        int dx = TO_INT(e->x) - bx, dy = TO_INT(e->y) - by;
        if (dx * dx + GROUND_DY2(dy) > r2) continue;
        burn_apply(e, 2);
        enemy_hit(e, dmg, 0, 0);
    }
}

// ---------------------------------------------------------------------------
// Cadena de penitente
// ---------------------------------------------------------------------------
#define CHAIN_HIT_COOLDOWN 30
#define CHAIN_HIT_HALF 7                    // ground px from the line at which an enemy crosses it
static uint8_t s_cd[MAX_GAMEPLAY_ENEMIES];

// Does the point (ex, ey) (ground metric: y doubled) lie within CHAIN_HIT_HALF of the segment (ax, ay)-(bx, by)? Division-free:
// the projection must fall inside the segment and cross^2 <= R^2 * len^2.
static int near_segment(int ax, int ay, int bx, int by, int ex, int ey) {
    const int sx = bx - ax, sy = by - ay, px = ex - ax, py = ey - ay;
    const int len2 = sx * sx + sy * sy;
    if (len2 < 16) return 0;
    const int dot = px * sx + py * sy;
    if (dot < 0 || dot > len2) return 0;
    const int64_t cr = (int64_t)px * sy - (int64_t)py * sx;                 // cr^2 overflows int32 on long diagonal chains
    return cr * cr <= (int64_t)(CHAIN_HIT_HALF * CHAIN_HIT_HALF) * len2;
}

static void chains_hurt(void) {
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) if (s_cd[i]) s_cd[i]--;
    for (int k = 0; k < LEV_MAX; k++) {
        int x0, y0, x1, y1, z0, z1;
        if (!chains_taut_segment(k, &x0, &y0, &x1, &y1, &z0, &z1)) continue;
        const int lx = (x0 < x1 ? x0 : x1) - CHAIN_HIT_HALF, hx = (x0 < x1 ? x1 : x0) + CHAIN_HIT_HALF;
        const int ly = (y0 < y1 ? y0 : y1) - CHAIN_HIT_HALF, hy = (y0 < y1 ? y1 : y0) + CHAIN_HIT_HALF;
        for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) {
            if (s_cd[i] || g_enemy_ally[i]) continue;
            Enemy *e = &g_enemies[i];
            const int ex = TO_INT(e->x), ey = TO_INT(e->y);
            if (ex < lx || ex > hx || ey < ly || ey > hy) continue;             // box first
            if (!foe_ok(e, 0)) continue;
            if (!near_segment(x0, y0 * 2, x1, y1 * 2, ex, ey * 2)) continue;
            s_cd[i] = CHAIN_HIT_COOLDOWN;
            // The spark sits on the chain, at the foot of the perpendicular (one division per hit, never per frame).
            const int sx = x1 - x0, sy = (y1 - y0) * 2, len2 = sx * sx + sy * sy;
            const int t = div32(((ex - x0) * sx + (ey * 2 - y0 * 2) * sy) * 64, len2);       // 0..64
            spark_add(x0 + ((sx * t) >> 6), y0 + (((y1 - y0) * t) >> 6), z0 + (((z1 - z0) * t) >> 6));
            enemy_hit_quiet(e, s_cad_dmg);
        }
    }
}

// ---------------------------------------------------------------------------
// Velatorio / Desacato: the target of the enemies
// ---------------------------------------------------------------------------
#define TAUNT_RADIUS 64
#define TAUNT_PERIOD 8                       // frames between recalculations of an enemy's target (each starts when it first asks)
static uint16_t s_tg_at[MAX_GAMEPLAY_ENEMIES];                 // tick of the last recalculation
static uint8_t s_tg[MAX_GAMEPLAY_ENEMIES];            // slot + 1 of the cached target, 0 = none

int lev_taunt_target(int enemy_idx, int *x, int *y) {
    if ((unsigned)enemy_idx >= MAX_GAMEPLAY_ENEMIES || s_n_al == 0) return -1;
    int t = (int)s_tg[enemy_idx] - 1;
    if (t >= 0) {                                                     // cached: still up?
        const Enemy *a = &g_enemies[t];
        if (!g_enemy_ally[t] || !a->active || a->hp <= 0 || !allies_chain_ready(t) || a->state == ENEMY_STATE_REMATE) { t = -1; s_tg[enemy_idx] = 0; }
    }
    if ((uint16_t)(s_tick - s_tg_at[enemy_idx]) >= TAUNT_PERIOD) {             // first call after a pause: recalculated at once
        s_tg_at[enemy_idx] = (uint16_t)s_tick;
        const Enemy *e = &g_enemies[enemy_idx];
        const int ex = TO_INT(e->x), ey = TO_INT(e->y);
        int best = TAUNT_RADIUS * TAUNT_RADIUS + 1;
        t = -1;
        for (int k = 0; k < s_n_al; k++) {
            const int s = s_al[k];
            const Enemy *sa = &g_enemies[s];
            if (!g_enemy_ally[s] || !sa->active || sa->hp <= 0 || !allies_chain_ready(s) || sa->state == ENEMY_STATE_REMATE) continue;
            if (!s_has_vel && !lev_tier3_is_taunter(s)) continue;
            const int dx = TO_INT(g_enemies[s].x) - ex, dy = TO_INT(g_enemies[s].y) - ey;
            const int d2 = dx * dx + GROUND_DY2(dy);
            if (d2 < best) { best = d2; t = s; }
        }
        s_tg[enemy_idx] = (uint8_t)(t + 1);
    }
    if (t < 0) return -1;
    *x = TO_INT(g_enemies[t].x);
    *y = TO_INT(g_enemies[t].y);
    return t;
}

// ---------------------------------------------------------------------------
// Frame hooks
// ---------------------------------------------------------------------------
void lev_auras_update(void) {
    s_tick++;
    for (int i = 0; i < BURSTS; i++) if (s_burst[i].life > 0) s_burst[i].life--;
    for (int i = 0; i < SPARKS; i++) if (s_spark[i].life > 0) s_spark[i].life--;
    s_has_cad = (uint8_t)arpg_inv_has_mechanic(ARPG_MECH_CADENA_PENITENTE);
    s_has_vel = (uint8_t)arpg_inv_has_mechanic(ARPG_MECH_VELATORIO);
    s_n_al = 0;
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES && s_n_al < LEV_MAX; i++) {
        if (!g_enemy_ally[i]) continue;
        const Enemy *a = &g_enemies[i];
        if (a->active && a->hp > 0 && allies_chain_ready(i) && a->state != ENEMY_STATE_REMATE) s_al[s_n_al++] = (uint8_t)i;
    }
    if (s_n_al == 0) { for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) s_tg[i] = 0; }
    if (s_has_cad && s_n_al > 0) {
        s_cad_dmg = arpg_inv_mechanic_value(ARPG_MECH_CADENA_PENITENTE);
        if (s_cad_dmg > 0) chains_hurt();
    }
    int blasts = s_blast_count;
    s_blast_count = 0;
    for (int b = 0; b < blasts; b++) ally_blast(s_blast_x[b], s_blast_y[b], g_enemies, MAX_GAMEPLAY_ENEMIES);
}

void lev_auras_reset(void) {
    memset(s_spark, 0, sizeof(s_spark));
    memset(s_burst, 0, sizeof(s_burst));
    memset(s_cd, 0, sizeof(s_cd));
    memset(s_tg, 0, sizeof(s_tg));
    memset(s_tg_at, 0, sizeof(s_tg_at));
    memset(s_al, 0, sizeof(s_al));
    memset(s_blast_x, 0, sizeof(s_blast_x));
    memset(s_blast_y, 0, sizeof(s_blast_y));
    s_blast_count = 0;
    s_n_al = 0;
    s_has_cad = s_has_vel = 0;
    s_cad_dmg = 0;
}

void lev_auras_shift_y(int dy) {
    for (int i = 0; i < SPARKS; i++) s_spark[i].y += dy;
    for (int i = 0; i < BURSTS; i++) s_burst[i].y += dy;
    for (int i = 0; i < s_blast_count; i++) s_blast_y[i] += dy;
}

void lev_auras_on_ally_end(int slot, int x, int y, int reason) {
    (void)slot;
    if (reason != LEV_END_SACRIFICE && arpg_inv_has_mechanic(ARPG_MECH_REVENTADO) && s_blast_count < ALLY_BLAST_QUEUE) {
        s_blast_x[s_blast_count] = x;
        s_blast_y[s_blast_count] = y;
        s_blast_count++;
    }
}

bool lev_auras_touch_ally(int slot) {
    if (!arpg_inv_has_mechanic(ARPG_MECH_REVENTADO)) return false;
    if ((unsigned)slot >= MAX_GAMEPLAY_ENEMIES || !g_enemy_ally[slot]) return false;
    enemy_expire(&g_enemies[slot]);                 // it ends as DIED: the hook queues the blast and leaves its puddle; no mana
    return true;
}

// ---------------------------------------------------------------------------
// Drawing: sparks and wax bursts, on top of the actors, hidden by the walls in front
// ---------------------------------------------------------------------------
static const int8_t k_cos32[32] = { 64, 63, 59, 53, 45, 36, 24, 12, 0, -12, -24, -36, -45, -53, -59, -63,
                                    -64, -63, -59, -53, -45, -36, -24, -12, 0, 12, 24, 36, 45, 53, 59, 63 };
static const uint8_t k_ring[BURST_LIFE] = { 8, 16, 23, 29, 33, 36, 38, 39, 40, 40, 40, 40, 40, 40, 40, 40 };

static void px_put(uint16_t *buf, int cam_x, int cam_y, int wx, int wy, uint16_t col) {
    const int sx = wx - cam_x, sy = wy - cam_y;
    if ((unsigned)sx >= SCREEN_W || (unsigned)sy >= SCREEN_H) return;
    buf[sy * SCREEN_W + sx] = col;
    dirty_row(sy, sx, sx + 1);
}

// A pixel of the burst at world (wx, wy), the burst's feet at row by; the row occlusion is cached per burst.
static void burst_px(Burst *b, uint16_t *buf, int cam_x, int cam_y, int wx, int wy, uint16_t col) {
    const int ri = wy - b->y + BURST_ROWS / 2;
    if ((unsigned)ri >= BURST_ROWS) return;
    int h = b->hid[ri];
    if (h < 0) { h = world_span_hidden(wy, b->x - 48, b->x + 49, b->y) ? 1 : 0; b->hid[ri] = (int8_t)h; }
    if (h && world_pixel_hidden(wx, wy, b->y)) return;
    px_put(buf, cam_x, cam_y, wx, wy, col);
}

static void burst_draw(Burst *b, uint16_t *buf, int cam_x, int cam_y) {
    const int a = BURST_LIFE - b->life;                       // 0..15
    if (b->x - cam_x < -56 || b->x - cam_x > SCREEN_W + 56 || b->y - cam_y < -56 || b->y - cam_y > SCREEN_H + 56) return;
    const int r = k_ring[a];
    // Ring of boiling wax on the floor (2:1): bright ivory/gold as it opens, then amber, ember and a fading crimson. Two ring
    // widths while young, plus an inner ring of the pool. 128 samples (the table's 32 points, 3 more between each pair).
    const uint16_t ring_col = a < 3 ? C_IVORY : a < 6 ? C_GOLD : a < 10 ? C_AMBER : a < 13 ? C_EMBER : C_CRIMS;
    const uint16_t in_col = a < 8 ? C_AMBER : C_CRIMS;
    const int ri = (r * 5) >> 3;
    for (int k = 0; k < 32; k++) {
        const int c0 = k_cos32[k], c1 = k_cos32[(k + 1) & 31];
        const int s0 = k_cos32[(k + 24) & 31], s1 = k_cos32[(k + 25) & 31];
        for (int j = 0; j < 4; j++) {
            const int c = c0 * (4 - j) + c1 * j, sn = s0 * (4 - j) + s1 * j;      // 4 x 64
            const int wx = b->x + ((c * r) >> 8), wy = b->y + (((sn * r) >> 8) >> 1);
            burst_px(b, buf, cam_x, cam_y, wx, wy, ring_col);
            if (a < 11) burst_px(b, buf, cam_x, cam_y, b->x + ((c * (r - 2)) >> 8), b->y + (((sn * (r - 2)) >> 8) >> 1), a < 5 ? C_GOLD : C_EMBER);
            if (((k + j) & 1) == 0 && r > 12) burst_px(b, buf, cam_x, cam_y, b->x + ((c * ri) >> 8), b->y + (((sn * ri) >> 8) >> 1), in_col);
        }
    }
    // Boiling: bubbles of wax that swell and pop on the pool (2x2 at their peak), fixed places, out of phase.
    if (a > 1 && a < 14) {
        for (int i = 0; i < 12; i++) {
            const int ph = (a + i * 5) & 7;
            if (ph > 3) continue;
            const int c = k_cos32[(i * 11) & 31], sn = k_cos32[((i * 11) + 24) & 31];
            const int rr = (r * (6 + ((i * 7) & 15))) >> 5;                       // inside the ring
            const int bx = b->x + ((c * rr) >> 6), by = b->y + (((sn * rr) >> 6) >> 1);
            const uint16_t col = ph == 1 || ph == 2 ? C_IVORY : C_GOLD;
            burst_px(b, buf, cam_x, cam_y, bx, by, col);
            if (ph == 2) { burst_px(b, buf, cam_x, cam_y, bx + 1, by, C_GOLD); burst_px(b, buf, cam_x, cam_y, bx, by - 1, C_AMBER); burst_px(b, buf, cam_x, cam_y, bx + 1, by - 1, C_AMBER); }
        }
    }
    // Flash at the centre in the first frames.
    if (a < 5) {
        const int fr = 11 - a * 2;
        for (int dy = -fr / 2; dy <= fr / 2; dy++) {
            const int half = fr - (dy < 0 ? -dy : dy) * 2;
            for (int dx = -half; dx <= half; dx++) burst_px(b, buf, cam_x, cam_y, b->x + dx, b->y + dy, a < 2 ? C_IVORY : C_GOLD);
        }
    }
    // Droplets of wax thrown up and out, falling back (parabola): 16 of them, different reach and speed, with a 2 px trail.
    for (int k = 0; k < 32; k += 2) {
        const int reach = 14 + ((k * 5) & 15) + (k & 3) * 4;                       // px of the landing
        const int vz = 5 + ((k * 7) & 3);                                          // launch speed
        const int t = a + 1;
        const int z = (vz * t * 4 - t * t * 3) >> 2;                               // height above the floor, px
        if (z < 0) continue;
        const int rr = (reach * (t < 12 ? t : 12)) / 12;                           // constant divisor
        const int c = k_cos32[k], sn = k_cos32[(k + 24) & 31];
        const int wx = b->x + ((c * rr) >> 6), wy = b->y + (((sn * rr) >> 6) >> 1);
        const uint16_t col = a < 5 ? C_IVORY : a < 9 ? C_GOLD : C_AMBER;
        burst_px(b, buf, cam_x, cam_y, wx, wy - z, col);
        burst_px(b, buf, cam_x, cam_y, wx + 1, wy - z, col);
        burst_px(b, buf, cam_x, cam_y, wx, wy - z - 1, a < 8 ? C_AMBER : C_EMBER);
        burst_px(b, buf, cam_x, cam_y, wx, wy - z - 2, C_EMBER);
    }
}

void lev_auras_draw(uint16_t *buf, int cam_x, int cam_y) {
    for (int i = 0; i < BURSTS; i++) {
        Burst *b = &s_burst[i];
        if (b->life <= 0) continue;
        burst_draw(b, buf, cam_x, cam_y);
    }
    for (int i = 0; i < SPARKS; i++) {
        Spark *p = &s_spark[i];
        if (p->life <= 0) continue;
        const int age = SPARK_LIFE - p->life;                                   // 0..9
        if (p->x - cam_x < -8 || p->x - cam_x > SCREEN_W + 8) continue;
        const int cy = p->y - p->z, r = 2 + age;
        const uint16_t c0 = age < 2 ? C_IVORY : age < 4 ? C_GOLD : age < 7 ? C_AMBER : C_EMBER;
        static const int8_t ray[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
        for (int q = 0; q < 8; q++) {
            const int fall = age > 3 ? (age - 3) : 0;                               // the embers drop as they cool
            for (int t = 0; t <= (age < 5); t++) {                           // a short streak while young
                const int rr = r - t * 2;
                const int wx = p->x + ray[q][0] * rr, wy = cy + ray[q][1] * ((rr + 1) >> 1) + fall;
                if (world_pixel_hidden(wx, wy, p->y)) continue;
                px_put(buf, cam_x, cam_y, wx, wy, t ? C_AMBER : (age < 3 ? C_IVORY : c0));
            }
        }
        if (age < 3) {                                                              // white-hot core
            px_put(buf, cam_x, cam_y, p->x, cy, C_IVORY); px_put(buf, cam_x, cam_y, p->x + 1, cy, C_GOLD);
            px_put(buf, cam_x, cam_y, p->x - 1, cy, C_GOLD); px_put(buf, cam_x, cam_y, p->x, cy - 1, C_GOLD);
        }
    }
}
