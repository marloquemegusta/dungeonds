#include "lev_tier3.h"
#include "allies.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "chars_pool.h"
#include "collision.h"
#include "enemy_ai.h"
#include "pickups.h"
#include "player_sprite.h"
#include <nds.h>

// Levantar, tier 3 (DESIGN.md 18, Legendarias): with Desacato a reeling Parroco or Super Monja can be chained.
//   Parroco: the shield. Stands on the line of the Ojo's beam and the Charger's charge (allies.c, as the Monaguillo), the beam stops
//     at him (allies_beam) and the enemies' attacks are drawn to him (lev_tier3_is_taunter).
//   Super Monja: charges the nearest enemy (fast straight rush, a hit on arrival, a rest between) and her aura (64 px) speeds the
//     Monjas de cera and the Monaguillos up 50 %: the Monaguillo takes his spider form (art of the Super Monja's rooms), the Monja
//     de cera, who has none, is drawn in darker wax.
// Sacrificio (aura of Ejecucion): L on an ally in reach plays the finisher on it (remate.c) and lev_sacrificio_do pays it.

#define SMONJA_AURA_R 64            // ground px (dy counts double): allies this close to a raised Super Monja are hasted
#define SMONJA_AURA_HYST 8          // ground px: they stay hasted until this much farther (no flicker at the edge)
#define SMONJA_SIGHT 150            // ground px: an enemy this close to her is worth a charge
#define SMONJA_LEASH 100            // ground px from the hero past which she does not rush (the chain is 80 px: it would drag her back)
#define SMONJA_FOLLOW_FAR 52        // ground px: farther than this from the hero, with nothing to charge, she walks to him
#define SMONJA_REST_FRAMES 90       // [TUNABLE] frames between two charges (1.5 s)
#define SACRIFICE_PCT 150           // a remate x1.5: amounts and relic bonus of pickups_remate_drops

static Enemy *s_en;                                  // the enemy array of the last begin
static int s_hx, s_hy;                               // hero feet of the last begin (world px)
static uint8_t s_l3_fast[MAX_GAMEPLAY_ENEMIES];         // inside the aura of a raised Super Monja (Monja de cera and Monaguillo)
static uint8_t s_l3_rest[MAX_GAMEPLAY_ENEMIES];         // Super Monja: frames to her next charge
static uint8_t s_l3_rush[MAX_GAMEPLAY_ENEMIES];         // Super Monja: frames of the charge left (0 = not charging)
static uint8_t s_l3_prey[MAX_GAMEPLAY_ENEMIES];         // Super Monja: slot of the enemy she charges
static uint8_t s_l3_warn[MAX_GAMEPLAY_ENEMIES];         // Super Monja: frames of trembling left before the rush (0 = not warning)
static int8_t s_l3_shk[MAX_GAMEPLAY_ENEMIES];           // Super Monja: px of shake applied to her x this frame (undone on the next)
static int16_t s_vx[MAX_GAMEPLAY_ENEMIES], s_vy[MAX_GAMEPLAY_ENEMIES];   // Super Monja: heading of the rush (8.8 px/frame)
static int16_t s_l3_stride[MAX_GAMEPLAY_ENEMIES];       // Super Monja: ground px (8.8) walked towards her next scuttle frame

static int has_desacato(void) { return arpg_inv_has_mechanic(ARPG_MECH_DESACATO); }

bool lev_tier3_eligible(int enemy_type) {
    return (enemy_type == ENEMY_TYPE_PARROCO || enemy_type == ENEMY_TYPE_MONJA) && has_desacato();
}

bool lev_tier3_is_taunter(int slot) {
    return slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[slot] && s_en && s_en[slot].type == ENEMY_TYPE_PARROCO;
}

int lev_tier3_speed_pct(int slot) { return s_l3_fast[slot] ? 100 + ARPG_MONJA_HASTE_PCT : 100; }

bool lev_tier3_dark(int slot) {
    return slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && s_l3_fast[slot] && s_en && s_en[slot].type == ENEMY_TYPE_EXVOTO;
}

void lev_tier3_clear_slot(int slot) {
    if ((unsigned)slot >= MAX_GAMEPLAY_ENEMIES) return;
    if (s_l3_shk[slot] && s_en) s_en[slot].x -= TO_FIXED(s_l3_shk[slot]);
    s_l3_fast[slot] = 0; s_l3_rest[slot] = 0; s_l3_rush[slot] = 0; s_l3_prey[slot] = 0; s_l3_warn[slot] = 0; s_l3_shk[slot] = 0;
    s_vx[slot] = 0; s_vy[slot] = 0; s_l3_stride[slot] = 0;
}

void lev_tier3_reset(void) {
    s_en = 0;
    s_hx = s_hy = 0;
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) {
        s_l3_fast[i] = 0; s_l3_rest[i] = 0; s_l3_rush[i] = 0; s_l3_prey[i] = 0; s_l3_warn[i] = 0; s_l3_shk[i] = 0;
        s_vx[i] = 0; s_vy[i] = 0; s_l3_stride[i] = 0;
    }
}

void lev_tier3_cancel(int slot) {
    if ((unsigned)slot >= MAX_GAMEPLAY_ENEMIES) return;
    if (s_l3_shk[slot] && s_en) s_en[slot].x -= TO_FIXED(s_l3_shk[slot]);
    s_l3_shk[slot] = 0; s_l3_warn[slot] = 0; s_l3_rush[slot] = 0; s_l3_stride[slot] = 0;
}

void lev_tier3_begin(Enemy *en, int max, int hx, int hy) {
    s_en = en;
    s_hx = hx;
    s_hy = hy;
    if (max > MAX_GAMEPLAY_ENEMIES) max = MAX_GAMEPLAY_ENEMIES;
    uint8_t mon[MAX_GAMEPLAY_ENEMIES];
    int nm = 0;
    for (int i = 0; i < max; i++) {
        if (!g_enemy_ally[i]) { s_l3_fast[i] = 0; s_l3_rush[i] = 0; s_l3_rest[i] = 0; s_l3_warn[i] = 0; s_l3_shk[i] = 0; s_l3_stride[i] = 0; continue; }
        const Enemy *m = &en[i];
        if (m->type == ENEMY_TYPE_MONJA && m->active && m->hp > 0 && m->state != ENEMY_STATE_EMERGE) mon[nm++] = (uint8_t)i;
    }
    for (int i = 0; i < max; i++) {
        if (!g_enemy_ally[i]) continue;
        const Enemy *e = &en[i];
        int fast = 0;
        if (nm && (e->type == ENEMY_TYPE_EXVOTO || e->type == ENEMY_TYPE_MONAGUILLO)) {
            const int r = SMONJA_AURA_R + (s_l3_fast[i] ? SMONJA_AURA_HYST : 0);
            for (int k = 0; k < nm && !fast; k++) {
                const int dx = TO_INT(e->x - en[mon[k]].x), dy = TO_INT(e->y - en[mon[k]].y);
                fast = dx * dx + GROUND_DY2(dy) <= r * r;
            }
        }
        s_l3_fast[i] = (uint8_t)fast;
    }
}

// ---- Parroco ----

static bool parroco_step(Enemy *a, int slot) {
    const fixed speed = (g_enemy_tuning[ENEMY_TYPE_PARROCO].speed * lev_tier3_speed_pct(slot)) / 100;
    return allies_shield_step(a, s_en, MAX_GAMEPLAY_ENEMIES, s_hx, s_hy, speed);    // false (no Ojo or Charger on him): he fights as a fighter
}

// ---- Monaguillo: spider form under the aura (the possession of enemy_ai.c, played for an ally) ----

static bool monaguillo_step(Enemy *a, int slot) {
    if (!((g_chars_loaded >> CG_ARANA_MONA) & 1u)) return false;       // no spider art in this room: only the speed
    const int walk = CHAR_MONAGUILLO_ARANA_WALK, trans = CHAR_MONAGUILLO_ARANA_TRANS;
    const int in = s_l3_fast[slot];
    if (a->char_id == walk) {
        if (in) return false;                                           // scuttling: the fighter step walks it
        a->char_id = trans; a->frame = PLAYER_NUM_FRAMES - 1; a->anim_timer = 0; a->kneel = 1;      // getting up: the clip backwards
    } else if (a->char_id != trans) {
        if (!in) return false;
        a->char_id = trans; a->frame = 0; a->anim_timer = 0; a->kneel = 0;                           // lying down
    } else {
        a->kneel = in ? 0 : 1;                                          // change of mind mid-clip: same frame, other way
    }
    int period = g_characters[trans].anim_period;
    if (period <= 0) period = 3;
    if (++a->anim_timer >= period) {
        a->anim_timer = 0;
        if (a->kneel) {
            if (a->frame > 0) a->frame--;
            else { a->char_id = enemy_type_char_id(ENEMY_TYPE_MONAGUILLO); a->frame = 0; a->kneel = 0; }
        } else if (a->frame < PLAYER_NUM_FRAMES - 1) {
            a->frame++;
        } else {
            a->char_id = walk; a->frame = 0;
        }
    }
    return true;                                                        // still while the clip plays
}

// ---- Super Monja ----

static int smonja_damage(void) {
    const int d = (ARPG_SMONJA_CHARGE_DAMAGE * lev_potencia_pct()) / 100;
    return d < 1 ? 1 : d;
}

// Her scuttle, as the enemy one: the frames 0-5 of the sheet, one per 3 ground px walked (the charge, 3 px/frame, is a frame per tick);
// still, frame 0. Frames 6-7 are only the warning.
static void smonja_animate(Enemy *a, int slot, int moved, fixed speed) {
    a->anim_timer = 0;
    if (!moved) { a->frame = 0; s_l3_stride[slot] = 0; return; }
    int acc = s_l3_stride[slot] + (int)speed;
    while (acc >= 768) { acc -= 768; a->frame = (a->frame + 1) % 6; }
    if (a->frame > 5) a->frame = 0;
    s_l3_stride[slot] = (int16_t)acc;
}

static bool smonja_step(Enemy *a, int slot) {
    const int ax = TO_INT(a->x), ay = TO_INT(a->y);
    if (s_l3_rest[slot] > 0) s_l3_rest[slot]--;
    if (s_l3_shk[slot]) { a->x -= TO_FIXED(s_l3_shk[slot]); s_l3_shk[slot] = 0; }   // undo last frame's shake

    if (s_l3_warn[slot] > 0) {                                             // the warning, as the enemy one: still, kneeling pose, 1 px shake every 2 frames
        const Enemy *t = &s_en[s_l3_prey[slot]];
        if (g_enemy_ally[s_l3_prey[slot]] || !allies_foe_ok(t)) {         // the prey reels, is being finished, sleeps or is gone: she drops it
            s_l3_warn[slot] = 0;
            return smonja_step(a, slot);                                    // (the shake was undone above; the normal branch picks a new one)
        }
        allies_face(a, TO_INT(t->x), TO_INT(t->y));
        a->frame = 6; a->anim_timer = 0;
        const int n = ARPG_SMONJA_WARN_FRAMES - s_l3_warn[slot];
        if ((n & 1) == 0) { s_l3_shk[slot] = (int8_t)((n & 2) ? -1 : 1); a->x += TO_FIXED(s_l3_shk[slot]); }
        if (--s_l3_warn[slot] == 0) {
            s_l3_rush[slot] = ARPG_SMONJA_CHARGE_FRAMES;
            s_vx[slot] = s_vy[slot] = 0;
        }
        return true;
    }

    if (s_l3_rush[slot] > 0) {                                             // the rush: straight at the prey, heading re-aimed until it is close
        Enemy *t = &s_en[s_l3_prey[slot]];
        int moved = 0, done = 0;
        if (g_enemy_ally[s_l3_prey[slot]] || !allies_foe_ok(t)) done = 1;       // reeling / being finished / asleep / hidden: not hit
        else {
            const int dx = TO_INT(t->x) - ax, dy = TO_INT(t->y) - ay;
            const int d2 = dx * dx + GROUND_DY2(dy);
            if (d2 <= ARPG_SMONJA_HIT_RADIUS * ARPG_SMONJA_HIT_RADIUS) {
                enemy_hit_quiet(t, smonja_damage());
                done = 1;
            } else {
                if (d2 > ARPG_SMONJA_CHARGE_LOCK_DIST * ARPG_SMONJA_CHARGE_LOCK_DIST || (s_vx[slot] == 0 && s_vy[slot] == 0)) {
                    const int dist = (int)sqrt32(d2);
                    s_vx[slot] = (int16_t)div32(dx * ARPG_SMONJA_CHARGE_SPEED, dist);
                    s_vy[slot] = (int16_t)div32(dy * ARPG_SMONJA_CHARGE_SPEED, dist);
                }
                moved = allies_move(&a->x, &a->y, (fixed)s_vx[slot], (fixed)s_vy[slot]);
                a->dir = enemy_dir_from_vector(TO_FIXED(dx), TO_FIXED(dy));
                if (!moved || --s_l3_rush[slot] == 0) done = 1;
            }
        }
        smonja_animate(a, slot, moved, ARPG_SMONJA_CHARGE_SPEED);
        if (done) { s_l3_rush[slot] = 0; s_l3_rest[slot] = SMONJA_REST_FRAMES; }
        return true;
    }

    int d2 = 0;
    // The nearest enemy INSIDE the leash (she stays within reach of the hero): one that is nearer but outside it does not hide the rest.
    Enemy *t = allies_nearest_foe_leashed(s_en, MAX_GAMEPLAY_ENEMIES, ax, ay, SMONJA_SIGHT * SMONJA_SIGHT, s_hx, s_hy, SMONJA_LEASH * SMONJA_LEASH, &d2);
    if (t && s_l3_rest[slot] == 0) {                                       // she starts the rush
        s_l3_prey[slot] = (uint8_t)(t - s_en);
        s_l3_warn[slot] = ARPG_SMONJA_WARN_FRAMES;                         // trembles first
        allies_face(a, TO_INT(t->x), TO_INT(t->y));
        a->frame = 6; a->anim_timer = 0;
        return true;
    }
    const fixed speed = g_enemy_tuning[ENEMY_TYPE_MONJA].speed;        // resting or nothing to charge: she keeps near the hero
    const int dx = s_hx - ax, dy = s_hy - ay;
    if (dx * dx + GROUND_DY2(dy) > SMONJA_FOLLOW_FAR * SMONJA_FOLLOW_FAR) smonja_animate(a, slot, allies_walk_to(a, s_hx, s_hy, speed), speed);
    else { if (t) allies_face(a, TO_INT(t->x), TO_INT(t->y)); else allies_face(a, s_hx, s_hy); allies_animate(a, 0); }
    return true;
}

bool lev_tier3_step(int slot) {
    Enemy *a = &s_en[slot];
    switch (a->type) {
        case ENEMY_TYPE_PARROCO: return parroco_step(a, slot);
        case ENEMY_TYPE_MONJA: return smonja_step(a, slot);
        case ENEMY_TYPE_MONAGUILLO: return monaguillo_step(a, slot);
        default: return false;
    }
}

// ---- Sacrificio ----

int lev_sacrificio_pick(int x, int y, int range) {
    if (!s_en || !arpg_inv_has_mechanic(ARPG_MECH_SACRIFICIO)) return -1;
    int best = -1, best_d2 = range * range + 1;
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) {
        const Enemy *e = &s_en[i];
        if (!g_enemy_ally[i] || !e->active || e->hp <= 0 || !allies_chain_ready(i)) continue;
        if (e->state == ENEMY_STATE_REMATE) continue;
        const int dx = TO_INT(e->x) - x, dy = TO_INT(e->y) - y;
        const int d2 = dx * dx + GROUND_DY2(dy);
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    return best;
}

void lev_sacrificio_do(int slot) {
    Enemy *e = allies_enemy(slot);
    if (!e) return;
    const fixed x = e->x, y = e->y;
    allies_sacrifice_expire(slot);                 // no puddle
    pickups_remate_drops_scaled(x, y, SACRIFICE_PCT);
}

void lev_tier3_shift_y(int dy) { (void)dy; }       // no world position is kept here
