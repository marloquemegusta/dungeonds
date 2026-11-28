#include "allies.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "chains.h"
#include "collision.h"
#include "enemy_ai.h"
#include "player_sprite.h"
#include "chars_pool.h"
#include "dmg_numbers.h"
#include "exvoto_melt.h"
#include "lev_auras.h"
#include "lev_tier3.h"
#include "remate.h"
#include "sfx.h"
#include "upgrades.h"
#if ENCOUNTERS_PROTO
#include "encounters_act1.h"
#endif
#include <nds.h>
#include <string.h>

// Levantar (DESIGN.md 18). Every ally does what it did as an enemy, in favour of the hero:
//   Bebé: bites the nearest enemy; Monaguillo: bites too and stands in the line of an Ojo or a Charger that aims at the hero;
//   Monja de cera (ENEMY_TYPE_EXVOTO): walks behind the hero praying and heals him and the other allies, never attacks.
// While the chain is taut (chains.c) the chain commands; with slack, the role below. Life, damage and heal are a percentage
// of the original's (lev_potencia_pct).

uint8_t g_enemy_ally[MAX_GAMEPLAY_ENEMIES];
uint16_t g_ally_timer[MAX_GAMEPLAY_ENEMIES];

static uint8_t s_rise[MAX_GAMEPLAY_ENEMIES];        // frames of the rise out of the puddle left
static int16_t s_orig_hp[MAX_GAMEPLAY_ENEMIES];     // life of the enemy it was (the corpse it leaves carries it)
static uint8_t s_inv[MAX_GAMEPLAY_ENEMIES];         // frames of immunity to the sentence beam (it hurts every frame)
static uint8_t s_heal_t[MAX_GAMEPLAY_ENEMIES];      // Monja: frames to her next heal pulse
static Enemy *s_en;                                  // the enemy array of the last update (for the enemy hooks)
static int s_n_allies;                               // live allies at the last update: 0 makes the enemy hooks free

// Why the ally that is being expired ends (read by the death hook; a real death is LEV_END_DIED).
static int s_end_reason = LEV_END_DIED;

void allies_reset(void) {
    memset(g_enemy_ally, 0, sizeof(g_enemy_ally));
    memset(g_ally_timer, 0, sizeof(g_ally_timer));
    memset(s_rise, 0, sizeof(s_rise));
    memset(s_inv, 0, sizeof(s_inv));
    memset(s_heal_t, 0, sizeof(s_heal_t));
    s_n_allies = 0;
    lev_auras_reset();
    lev_tier3_reset();
}

int allies_is_ally(const Enemy *e, const Enemy *base) {
    int slot = (int)(e - base);
    return slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[slot] != 0;
}

int allies_chain_ready(int slot) {
    return slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[slot] && s_rise[slot] == 0;
}

int allies_hidden_rows(int slot, int bh) {
    if (slot < 0 || slot >= MAX_GAMEPLAY_ENEMIES || !g_enemy_ally[slot]) return 0;
    if (s_rise[slot]) return (bh * s_rise[slot]) / LEV_RISE_FRAMES;      // the whole body comes up out of the puddle
    return 0;                                                          // the end is the full melt (exvoto_melt.c), not a sink here
}

static int eligible_corpse(int type) {
    if (type == ENEMY_TYPE_EXVOTO || type == ENEMY_TYPE_BEBE || type == ENEMY_TYPE_MONAGUILLO) return 1;
    return lev_tier3_eligible(type);
}

void allies_on_enemy_death(const Enemy *dead, Enemy *enemies, int max_enemies) {
    const int slot = (int)(dead - enemies);
    if (slot < 0 || slot >= max_enemies || slot >= MAX_GAMEPLAY_ENEMIES) return;

    if (g_enemy_ally[slot]) {                                // an ally died (or its time ran out): it lies down again
        g_enemy_ally[slot] = 0;
        g_ally_timer[slot] = 0;
        s_rise[slot] = 0;
        lev_tier3_clear_slot(slot);
        if (s_end_reason != LEV_END_SACRIFICE && eligible_corpse(dead->type))     // a sacrificed ally leaves no puddle
            exvoto_corpse_spawn(dead->type, s_orig_hp[slot] > 0 ? s_orig_hp[slot] : dead->max_hp, dead->char_id, dead->dir,
                                dead->frame, dead->x, dead->y, LEV_CORPSE_FRAMES);
        lev_auras_on_ally_end(slot, TO_INT(dead->x), TO_INT(dead->y), s_end_reason);
        if (s_orig_hp[slot] > 0) enemies[slot].max_hp = s_orig_hp[slot];   // the slot goes back to the original's life: the next raise scales from it, not from the scaled one
        return;
    }
}

// ---------------------------------------------------------------------------
// Raising
// ---------------------------------------------------------------------------

static int ally_char(int type) {
    return type == ENEMY_TYPE_EXVOTO ? exvoto_pose_char(ENEMY_TYPE_EXVOTO, EXVOTO_POSE_PRAY_STAND) : enemy_type_char_id((EnemyType)type);
}

// Makes room for one more: past the cap the oldest ally (least time left) melts entirely into its puddle now.
static void make_room(Enemy *en, int max) {
    for (;;) {
        int n = 0, oldest = -1, oldest_t = 0x10000;
        for (int i = 0; i < max; i++) {
            if (!g_enemy_ally[i] || !en[i].active || en[i].hp <= 0) continue;
            n++;
            const int t = g_ally_timer[i];
            if (t != 0xFFFF && t < oldest_t) { oldest_t = t; oldest = i; }
        }
        if (n < lev_sequito() || oldest < 0) return;
        s_end_reason = LEV_END_RELIEVED;
        enemy_expire(&en[oldest]);
        s_end_reason = LEV_END_DIED;
    }
}

// don Tomás (the Párroco miniboss of the Parroquia) is never chained (DESIGN.md 18).
static inline int is_tomas(const Enemy *e) {
#if ENCOUNTERS_PROTO
    return enc_is_tomas(e);
#else
    (void)e;
    return 0;
#endif
}

// A reeling (WOBBLE) eligible enemy under the stylus: -1 if none.
static int wobbling_pick(Enemy *en, int max, int tx, int ty) {
    int best = -1, best_d2 = 0x7FFFFFFF;
    for (int i = 0; i < max; i++) {
        const Enemy *e = &en[i];
        if (g_enemy_ally[i] || !e->active || e->hp <= 0 || e->state != ENEMY_STATE_WOBBLE || !eligible_corpse(e->type) || is_tomas(e)) continue;
        const int dx = tx - TO_INT(e->x), dy = ty - TO_INT(e->y);   // dy: from the feet, the body goes ~40 px up
        if (dx < -LEV_TOUCH_TOL || dx > LEV_TOUCH_TOL || dy > LEV_TOUCH_TOL || dy < -40) continue;   // the body: wide at the feet, tall upward
        const int d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    return best;
}

// Raised allies up now (the cap the séquito line and Procesión move).
static int ally_count(const Enemy *en, int max) {
    int n = 0;
    for (int i = 0; i < max; i++)
        if (g_enemy_ally[i] && en[i].active && en[i].hp > 0) n++;
    return n;
}

// The nearest reeling eligible Exvoto inside r2 (squared px) of the touch, measured to the middle of the body: -1 if none. d2 out.
static int wobbling_near(Enemy *en, int max, int tx, int ty, int r2, int *d2_out) {
    int best = -1, best_d2 = r2 + 1;
    for (int i = 0; i < max; i++) {
        const Enemy *e = &en[i];
        if (g_enemy_ally[i] || !e->active || e->hp <= 0 || e->state != ENEMY_STATE_WOBBLE || !eligible_corpse(e->type) || is_tomas(e)) continue;
        const int dx = tx - TO_INT(e->x), dy = ty - (TO_INT(e->y) - 8);
        const int d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    *d2_out = best_d2;
    return best;
}

// Raises one: wi >= 0 = the reeling Exvoto at that slot, else the puddle ci (with the data exvoto_corpse_pick gave). relieve: the touched one
// melts the oldest when the séquito is full; the ones the Radio line adds never do. Returns what allies_cast returns.
static int cast_one(PlayerState *player, Enemy *en, int max, int wi, int ci, int type, int orig_hp, int cid, int dir, fixed x, fixed y, int relieve) {
    int slot = -1;
    (void)cid;
    if (player->mana < LEV_MANA_COST) return 2;
    const int char_id = ally_char(type);
    if (!chars_ready(char_id)) return 3;
    if (wi < 0) {
        if (relieve) {                                      // past the cap the oldest ally melts first and may free its slot
            // The puddle touched is consumed BEFORE the relieved one melts (its own puddle must not take the same slot).
            // Room is guaranteed first: a free slot now, or an ally that will leave one (the relieved).
            int free_now = 0, can_relieve = 0;
            for (int s = 0; s < max; s++) {
                if (!en[s].active) free_now = 1;
                else if (g_enemy_ally[s] && en[s].hp > 0 && g_ally_timer[s] != 0xFFFF) can_relieve = 1;
            }
            if (!free_now && !(can_relieve && ally_count(en, max) >= lev_sequito())) return 3;
            exvoto_corpse_take(ci);
            ci = -1;
            make_room(en, max);
        }
        for (int s = max - 1; s >= 0; s--) if (!en[s].active) { slot = s; break; }   // the top of the pool: the rooms fill it from the bottom
        if (slot < 0) return 3;
    }

    player->mana -= LEV_MANA_COST;
    if (wi >= 0 && relieve) make_room(en, max);             // (the puddle path did it above)

    int hp = (orig_hp * lev_potencia_pct()) / 100;
    if (hp < 1) hp = 1;
    if (wi >= 0) {
        slot = wi;
        Enemy *a = &en[slot];
        x = a->x;
        a->char_id = char_id;
        a->max_hp = a->hp = hp;
        a->strafe_dir = 1;
        a->state = ENEMY_STATE_CHASE;                        // out of the reel straight into the ally AI
        a->state_timer = 0;
        a->hit_timer = 0;
        a->anim_timer = 0;
        a->frame = 0;
        a->pack = -1;                                        // no encounter: never counted for a room, never blocks one
        if (a->burn_layers) burn_clear(a);
        s_rise[slot] = 0;
    } else {
        if (ci >= 0) exvoto_corpse_take(ci);
        Enemy *a = &en[slot];
        memset(a, 0, sizeof(*a));
        a->x = x;
        a->y = y;
        a->active = 1;
        a->type = (EnemyType)type;
        a->char_id = char_id;
        a->max_hp = a->hp = hp;
        a->dir = dir;
        a->strafe_dir = 1;
        a->state = ENEMY_STATE_EMERGE;                       // invulnerable while it comes up out of the puddle
        a->pack = -1;
        s_rise[slot] = LEV_RISE_FRAMES;
    }
    g_enemy_ally[slot] = 1;
    s_n_allies++;
    g_ally_timer[slot] = (uint16_t)lev_duracion_frames();
    s_orig_hp[slot] = (int16_t)orig_hp;
    s_inv[slot] = 0;
    s_heal_t[slot] = 0;
    lev_tier3_clear_slot(slot);                             // a reused slot inherits no rush, shake or prey
    sfx_play(SND_HEART_CHARGE, TO_INT(x));
    return 1;
}

int allies_cast(PlayerState *player, Enemy *en, int max, int tx, int ty) {
    if (max > MAX_GAMEPLAY_ENEMIES) max = MAX_GAMEPLAY_ENEMIES;
    s_en = en;
    int type, orig_hp, cid = 0, dir = 0, ci = -1;
    fixed x = 0, y = 0;
    const int wi = wobbling_pick(en, max, tx, ty);
    if (wi >= 0) {                                          // a reeling Exvoto: it changes sides in place
        type = en[wi].type;
        orig_hp = en[wi].max_hp;
    } else {                                                // else a puddle left by a fallen ally: the perpetual slave
        ci = exvoto_corpse_pick(tx, ty, LEV_TOUCH_TOL, 1, &type, &orig_hp, &cid, &dir, &x, &y);
        if (ci < 0) return 0;                               // nothing under the stylus: nothing happens, nothing is spent
        if (!eligible_corpse(type)) return 0;               // a Párroco / Súper Monja puddle without Desacato: lo de siempre
    }
    const int r = cast_one(player, en, max, wi, ci, type, orig_hp, cid, dir, x, y, 1);
    if (r != 1) return r;

    // Radio line: the touched one went first (and is the only one that relieves the oldest); now the reeling Exvotos and the puddles inside
    // the circle, nearest first, 15 mana each, until the mana or the séquito runs out. Squared distances: no root, no division.
    const int rad = lev_radio_px();
    if (rad > 0) {
        const int r2 = rad * rad;
        for (;;) {
            if (player->mana < LEV_MANA_COST || ally_count(en, max) >= lev_sequito()) break;
            int dw;
            const int w2 = wobbling_near(en, max, tx, ty, r2, &dw);
            int ci2 = exvoto_corpse_pick(tx, ty, rad, lev_tier3_eligible(ENEMY_TYPE_PARROCO), &type, &orig_hp, &cid, &dir, &x, &y);
            int dp = r2 + 1;
            if (ci2 >= 0) {
                const int dx = tx - TO_INT(x), dy = ty - (TO_INT(y) - 8);
                dp = dx * dx + dy * dy;
                if (dp > r2 || !eligible_corpse(type)) ci2 = -1;   // (a puddle of the escalón 3 without Desacato is not raised)
            }
            if (w2 >= 0 && (ci2 < 0 || dw <= dp)) {
                if (cast_one(player, en, max, w2, -1, en[w2].type, en[w2].max_hp, 0, 0, 0, 0, 0) != 1) break;
            } else if (ci2 >= 0) {
                if (cast_one(player, en, max, -1, ci2, type, orig_hp, cid, dir, x, y, 0) != 1) break;
            } else {
                break;
            }
        }
    }
    return 1;
}

// ---------------------------------------------------------------------------
// Movement and roles
// ---------------------------------------------------------------------------

int allies_move(fixed *x, fixed *y, fixed vx, fixed vy) {
    int moved = 0;
    fixed nx = *x, ny = *y;
    if (vx && sweep_position(&nx, &ny, vx, 0)) moved = 1;
    if (vy && sweep_position(&nx, &ny, 0, vy)) moved = 1;
    *x = nx;
    *y = ny;
    return moved;
}

// Walk animation at `rate` (8.8, 256 = the sheet's own pace): the timer counts in 1/256 ticks so a faster mover plays its steps faster.
void allies_animate_rate(Enemy *a, int moved, int rate) {
    int anim_period = g_characters[a->char_id].anim_period;
    if (anim_period <= 0) anim_period = 4;
    if (moved) {
        a->anim_timer += rate;
        if (a->anim_timer >= anim_period * 256) {
            a->anim_timer = 0;
            a->frame = (a->frame + 1) % PLAYER_NUM_FRAMES;
        }
    } else {
        a->anim_timer = 0;
        a->frame = 0;
    }
}

void allies_animate(Enemy *a, int moved) { allies_animate_rate(a, moved, 256); }

// Same, for an ally walking at `speed` (8.8): the pace follows what it advances (haste, run to the line), never slower than the sheet's own.
void allies_animate_speed(Enemy *a, int moved, fixed speed) {
    const int tun = (int)g_enemy_tuning[a->type].speed;
    int rate = tun > 0 ? div32((int)speed * 256, tun) : 256;
    if (rate < 256) rate = 256; else if (rate > 768) rate = 768;
    allies_animate_rate(a, moved, rate);
}

// Walks `a` toward the world point (tx, ty) at `speed` (8.8). Returns 1 if it moved.
int allies_walk_to(Enemy *a, int tx, int ty, fixed speed) {
    const int dx = tx - TO_INT(a->x), dy = ty - TO_INT(a->y);
    const int d2 = dx * dx + GROUND_DY2(dy);
    if (d2 < 1) return 0;
    const int dist = (int)sqrt32(d2);
    const fixed vx = (fixed)div32(dx * (int32_t)speed, (int32_t)dist);
    const fixed vy = (fixed)div32(dy * (int32_t)speed, (int32_t)dist);
    const int moved = allies_move(&a->x, &a->y, vx, vy);
    a->dir = enemy_dir_from_vector(TO_FIXED(dx), TO_FIXED(dy));
    return moved;
}

void allies_face(Enemy *a, int tx, int ty) {
    a->dir = enemy_dir_from_vector(TO_FIXED(tx - TO_INT(a->x)), TO_FIXED(ty - TO_INT(a->y)));
}

static int foe_ok(const Enemy *c) {
    if (!c->active || c->hp <= 0) return 0;
    if (c->state == ENEMY_STATE_EMERGE || c->state == ENEMY_STATE_SUSPENDED || c->state == ENEMY_STATE_DEAD ||
        c->state == ENEMY_STATE_REMATE) return 0;
    if (c->state == ENEMY_STATE_DORMANT) return 0;           // allies never wake a sleeping group
    if (c->home_flags & ENEMY_HOME_HIDDEN) return 0;         // nor attack an ambush that is not visible
    if (c->state == ENEMY_STATE_WOBBLE) return 0;            // allies never attack a reeling Exvoto: finishing it (L) or chaining it (stylus) is always the hero's choice
#if ENCOUNTERS_PROTO
    if (enc_untouchable(c)) return 0;                        // an encounter that sleeps is left alone
#endif
    return 1;
}

int allies_foe_ok(const Enemy *c) { return foe_ok(c); }     // for lev_tier3.c: is this enemy still a valid prey?

// Nearest living enemy (not an ally) within max_d2 (ground metric) of the point (cx, cy).
Enemy *allies_nearest_foe(Enemy *en, int max, int cx, int cy, int max_d2, int *out_d2) {
    Enemy *t = NULL;
    int best = max_d2;
    for (int j = 0; j < max; j++) {
        if (g_enemy_ally[j]) continue;
        Enemy *c = &en[j];
        if (!foe_ok(c)) continue;
        const int dx = TO_INT(c->x) - cx, dy = TO_INT(c->y) - cy;
        const int d2 = dx * dx + GROUND_DY2(dy);
        if (d2 < best) { best = d2; t = c; }
    }
    if (t && out_d2) *out_d2 = best;
    return t;
}

// The same, but only among the enemies within leash_d2 (ground metric) of the point (hx, hy): the nearest INSIDE the leash.
Enemy *allies_nearest_foe_leashed(Enemy *en, int max, int cx, int cy, int max_d2, int hx, int hy, int leash_d2, int *out_d2) {
    Enemy *t = NULL;
    int best = max_d2;
    for (int j = 0; j < max; j++) {
        if (g_enemy_ally[j]) continue;
        Enemy *c = &en[j];
        if (!foe_ok(c)) continue;
        const int lx = TO_INT(c->x) - hx, ly = TO_INT(c->y) - hy;
        if (lx * lx + GROUND_DY2(ly) > leash_d2) continue;
        const int dx = TO_INT(c->x) - cx, dy = TO_INT(c->y) - cy;
        const int d2 = dx * dx + GROUND_DY2(dy);
        if (d2 < best) { best = d2; t = c; }
    }
    if (t && out_d2) *out_d2 = best;
    return t;
}

#define ALLY_SIGHT 150          // ground px: an enemy this close to the ally (and to the hero) is worth fighting
#define ALLY_LEASH 190          // ground px from the hero past which an ally does not run after an enemy
#define ALLY_FOLLOW_FAR 52      // ground px: farther than this from the hero, a fighter without prey walks to him
#define ALLY_SHIELD_PX 24       // ground px in front of the hero, on the line toward the Ojo, where the Monaguillo stands
#define ALLY_SHIELD_RANGE 420   // ground px: Ojos this near the hero are watched

static inline fixed with_haste(int slot, fixed speed) {   // the Súper Monja's aura (lev_tier3.c)
    const int p = lev_tier3_speed_pct(slot);
    return p == 100 ? speed : (fixed)((speed * p) / 100);
}

static int bite_damage(int type) {
    int d = (arpg_enemy_damage(type) * lev_potencia_pct()) / 100;
    return d < 1 ? 1 : d;
}

// Monaguillo bodyguard (DESIGN.md 18): an Ojo that aims at the hero (TRACK / LOCK / SENTENCE) or a Charger that warns or
// charges at him (TELEGRAPH / CHARGE) -> it stands on the line between them: the beam is cut there (allies_beam) and the
// charge hits it instead of the hero (update_charger, allies_melee_victim).
int allies_shield_step(Enemy *a, Enemy *en, int max, int hx, int hy, fixed speed) {
    const Enemy *ojo = NULL;
    int best = ALLY_SHIELD_RANGE * ALLY_SHIELD_RANGE;
    for (int j = 0; j < max; j++) {
        const Enemy *o = &en[j];
        if (g_enemy_ally[j] || !o->active || o->hp <= 0) continue;
        if (o->type == ENEMY_TYPE_SHOOTER) {
            if (o->state != ENEMY_STATE_TRACK && o->state != ENEMY_STATE_LOCK && o->state != ENEMY_STATE_SENTENCE) continue;
        } else if (o->type == ENEMY_TYPE_CHARGER) {
            if (o->state != ENEMY_STATE_TELEGRAPH && o->state != ENEMY_STATE_CHARGE) continue;
        } else continue;
        const int dx = TO_INT(o->x) - hx, dy = TO_INT(o->y) - hy;
        const int d2 = dx * dx + GROUND_DY2(dy);
        if (d2 < best) { best = d2; ojo = o; }
    }
    if (!ojo) return 0;
    const int dx = TO_INT(ojo->x) - hx, dy2 = 2 * (TO_INT(ojo->y) - hy);
    const int L = (int)sqrt32(dx * dx + dy2 * dy2);
    if (L < 1) return 0;
    const int px = hx + div32(dx * ALLY_SHIELD_PX, L), py = hy + div32(dy2 * ALLY_SHIELD_PX, L) / 2;
    const int ex = px - TO_INT(a->x), ey = py - TO_INT(a->y);
    if (ex * ex + GROUND_DY2(ey) <= 9) { allies_face(a, TO_INT(ojo->x), TO_INT(ojo->y)); allies_animate(a, 0); return 1; }
    allies_animate_speed(a, allies_walk_to(a, px, py, speed * 2), speed * 2);          // it runs to the line
    return 1;
}

static void fighter_step(Enemy *a, int i, Enemy *en, int max, int hx, int hy) {
    const EnemyTuning *tn = &g_enemy_tuning[a->type];
    const fixed speed = with_haste(i, tn->speed);
    if (a->state_timer > 0) a->state_timer--;                // bite cooldown
    if (a->type == ENEMY_TYPE_MONAGUILLO && allies_shield_step(a, en, max, hx, hy, speed)) return;

    int d2 = 0;
    Enemy *t = allies_nearest_foe(en, max, TO_INT(a->x), TO_INT(a->y), ALLY_SIGHT * ALLY_SIGHT, &d2);
    if (t) {                                                  // not past the leash: it stays within reach of the hero
        const int lx = TO_INT(t->x) - hx, ly = TO_INT(t->y) - hy;
        if (lx * lx + GROUND_DY2(ly) > ALLY_LEASH * ALLY_LEASH) t = NULL;
    }
    if (t) {
        const int range = tn->preferred_dist_max + 4;
        if (d2 > range * range) {
            allies_animate_speed(a, allies_walk_to(a, TO_INT(t->x), TO_INT(t->y), speed), speed);
        } else {
            allies_face(a, TO_INT(t->x), TO_INT(t->y));
            allies_animate(a, 0);
            if (a->state_timer == 0) {
                a->state_timer = tn->attack_cooldown;
                enemy_hit_quiet(t, bite_damage(a->type));
            }
        }
        return;
    }
    const int dx = hx - TO_INT(a->x), dy = hy - TO_INT(a->y);
    if (dx * dx + GROUND_DY2(dy) > ALLY_FOLLOW_FAR * ALLY_FOLLOW_FAR) allies_animate_speed(a, allies_walk_to(a, hx, hy, speed), speed);
    else { allies_face(a, hx, hy); allies_animate(a, 0); }
    (void)i;
}

// Monja de cera: walks behind the hero praying (the praying walk) and heals him and the allies around her.
static void monja_step(Enemy *a, int i, Enemy *en, int max, fixed hero_x, fixed hero_y) {
    const int hx = TO_INT(hero_x), hy = TO_INT(hero_y);
    const int dx = hx - TO_INT(a->x), dy = hy - TO_INT(a->y);
    const int d2 = dx * dx + GROUND_DY2(dy);
    const fixed speed = with_haste(i, (g_enemy_tuning[ENEMY_TYPE_EXVOTO].speed * ARPG_EXVOTO_FOLLOW_PCT) / 100);
    if (d2 > ARPG_MONJA_KEEP_FAR * ARPG_MONJA_KEEP_FAR) {
        // far: she walks after him praying, the walk playing forward
        const int moved = allies_walk_to(a, hx, hy, speed);
        allies_face(a, hx, hy);                                      // she never turns her back on him
        allies_animate_speed(a, moved, speed);
    } else if (d2 < ARPG_MONJA_KEEP_FLEE * ARPG_MONJA_KEEP_FLEE) {
        // too close: she steps back (the walk plays in reverse), staying behind
        const int ax = TO_INT(a->x) * 2 - hx, ay = TO_INT(a->y) * 2 - hy;
        const int moved = allies_walk_to(a, ax, ay, speed);
        allies_face(a, hx, hy);
        if (moved) {
            int fp = g_characters[a->char_id].anim_period;
            if (fp <= 0) fp = 4;
            a->anim_timer += 256;
            if (a->anim_timer >= fp * 256) {                 // the walk plays backward: a counter steps the frame every fp ticks
                a->anim_timer = 0;
                a->frame = a->frame > 0 ? a->frame - 1 : PLAYER_NUM_FRAMES - 1;
            }
        } else allies_animate(a, 0);
    } else {
        allies_face(a, hx, hy);
        allies_animate(a, 0);                                   // praying still
    }

    if (s_heal_t[i] > 0) { s_heal_t[i]--; return; }
    s_heal_t[i] = ARPG_EXVOTO_HEAL_PERIOD;
    const int r2 = ARPG_EXVOTO_HEAL_RADIUS * ARPG_EXVOTO_HEAL_RADIUS;
    const int pot = lev_potencia_pct();
    int healed = 0;
    if (g_player_state.hp < g_player_state.max_hp && !g_player_state.is_dead && d2 <= r2) {
        int h = (g_player_state.max_hp * ARPG_EXVOTO_HEAL_PCT * pot) / 10000;
        if (h < 1) h = 1;
        g_player_state.hp += h;
        if (g_player_state.hp > g_player_state.max_hp) g_player_state.hp = g_player_state.max_hp;
        dmg_numbers_spawn(hero_x, hero_y - TO_FIXED(18), h, DMG_NUM_HEAL);
        healed = 1;
    }
    for (int j = 0; j < max; j++) {
        Enemy *o = &en[j];
        if (j == i || !g_enemy_ally[j] || !o->active || o->hp <= 0 || o->hp >= o->max_hp || s_rise[j]) continue;
        const int ox = TO_INT(o->x - a->x), oy = TO_INT(o->y - a->y);
        if (ox * ox + GROUND_DY2(oy) > r2) continue;
        int h = (o->max_hp * ARPG_EXVOTO_HEAL_PCT * pot) / 10000;
        if (h < 1) h = 1;
        o->hp += h;
        if (o->hp > o->max_hp) o->hp = o->max_hp;
        dmg_numbers_spawn(o->x, o->y - TO_FIXED(16), h, DMG_NUM_HEAL);
        healed = 1;
    }
    if (healed) sfx_play(SND_MONJA_HEAL, TO_INT(a->x));
}

void allies_update(Enemy *enemies, int max_enemies, fixed hero_x, fixed hero_y) {
    s_en = enemies;
    if (max_enemies > MAX_GAMEPLAY_ENEMIES) max_enemies = MAX_GAMEPLAY_ENEMIES;

    lev_auras_update();


    const int hx = TO_INT(hero_x), hy = TO_INT(hero_y);
    lev_tier3_begin(enemies, max_enemies, hx, hy);
    s_n_allies = 0;
    for (int i = 0; i < max_enemies; i++) {
        if (!g_enemy_ally[i]) continue;
        Enemy *a = &enemies[i];
        if (!a->active || a->hp <= 0) { g_enemy_ally[i] = 0; g_ally_timer[i] = 0; s_rise[i] = 0; continue; }

        if (a->state == ENEMY_STATE_REMATE) { s_n_allies++; continue; }      // Sacrificio: the finisher cell holds it (remate.c)

        if (g_ally_timer[i] != 0xFFFF) {
            if (g_ally_timer[i] > 0) g_ally_timer[i]--;
            if (g_ally_timer[i] == 0) { s_end_reason = LEV_END_MELT; enemy_expire(a); s_end_reason = LEV_END_DIED; continue; }       // time is up: it lies down as a corpse again
        }
        s_n_allies++;
        if (s_inv[i] > 0) s_inv[i]--;
        if (a->hit_timer > 0) a->hit_timer--;
        if (a->burn_layers) burn_clear(a);

        if (s_rise[i] > 0) {                                  // coming up out of the puddle: still and invulnerable
            if (--s_rise[i] == 0) { a->state = ENEMY_STATE_CHASE; a->state_timer = 0; }
            continue;
        }
        a->state = ENEMY_STATE_CHASE;                         // a hit that would make it reel does not (it only has the role)
        a->stun_timer = 0;
        a->gesture = 0;

        // The chain pulling commands: the role does not move it (it keeps biting / healing in place); slack, the role walks it.
        const int taut = chains_is_pulling(i);
        if (taut && a->type == ENEMY_TYPE_MONJA) { lev_tier3_cancel(i); continue; }   // Super Monja: the warning / rush is cancelled, the chain walks her
        const fixed ox = a->x, oy = a->y;
        const int ofr = a->frame, oat = a->anim_timer, och = a->char_id;
        if (!lev_tier3_step(i)) {
            if (a->type == ENEMY_TYPE_EXVOTO) monja_step(a, i, enemies, max_enemies, hero_x, hero_y);
            else fighter_step(a, i, enemies, max_enemies, hx, hy);
        }
        if (taut) {                                           // undo the role's displacement (the chain walks it and plays the walk)
            a->x = ox; a->y = oy;
            if (a->char_id == och && och != CHAR_MONAGUILLO_ARANA_TRANS) { a->frame = ofr; a->anim_timer = oat; }   // (the spider clip finishes: it is not the chain's)
        }
    }
}

// ---------------------------------------------------------------------------
// Enemies against allies
// ---------------------------------------------------------------------------

int allies_slot_at(const Enemy *en, int max, int tx, int ty) {
    if (max > MAX_GAMEPLAY_ENEMIES) max = MAX_GAMEPLAY_ENEMIES;
    int best = -1, best_d2 = 0x7FFFFFFF;
    for (int i = 0; i < max; i++) {
        const Enemy *e = &en[i];
        if (!g_enemy_ally[i] || !e->active || e->hp <= 0) continue;
        const int dx = tx - TO_INT(e->x), dy = ty - TO_INT(e->y);
        if (dx < -LEV_TOUCH_TOL || dx > LEV_TOUCH_TOL || dy > LEV_TOUCH_TOL || dy < -40) continue;   // the body: wide at the feet, tall upward
        const int d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    return best;
}

Enemy *allies_melee_victim(const Enemy *e, int range, int hero_d2) {
    if (!s_en || s_n_allies == 0) return NULL;
    Enemy *best = NULL;
    int best_d = hero_d2;
    const int r2 = range * range;
    for (int j = 0; j < MAX_GAMEPLAY_ENEMIES; j++) {
        if (!g_enemy_ally[j] || s_rise[j]) continue;
        Enemy *o = &s_en[j];
        if (!o->active || o->hp <= 0 || o->state == ENEMY_STATE_REMATE) continue;   // nobody kills it mid-sacrifice
        const int dx = TO_INT(o->x - e->x), dy = TO_INT(o->y - e->y);
        const int d2 = dx * dx + GROUND_DY2(dy);
        if (d2 <= r2 && d2 < best_d) { best_d = d2; best = o; }
    }
    return best;
}

// The first Monaguillo on the line shields: it and the allies in front of it are hurt, never those behind it.
int allies_beam(int mx, int my, int ux, int uy, int len, int half_width, int damage) {
    int shield = 0x7fffffff;
    if (!s_en || s_n_allies == 0) return shield;
    int along_of[MAX_GAMEPLAY_ENEMIES];
    for (int j = 0; j < MAX_GAMEPLAY_ENEMIES; j++) {
        along_of[j] = -1;
        if (!g_enemy_ally[j] || s_rise[j]) continue;
        const Enemy *o = &s_en[j];
        if (!o->active || o->hp <= 0 || o->state == ENEMY_STATE_REMATE) continue;
        const int rx = TO_INT(o->x) - mx, ry2 = 2 * (TO_INT(o->y) - my);
        const int along = (rx * ux + ry2 * uy) >> 8;
        int cross = (rx * uy - ry2 * ux) >> 8;
        if (cross < 0) cross = -cross;
        if (along < 0 || along > len || cross > half_width) continue;
        along_of[j] = along;
        if ((o->type == ENEMY_TYPE_MONAGUILLO || lev_tier3_is_taunter(j)) && along < shield) shield = along;
    }
    for (int j = 0; j < MAX_GAMEPLAY_ENEMIES; j++) {
        if (along_of[j] < 0 || along_of[j] > shield || s_inv[j] != 0) continue;
        s_inv[j] = 30;
        enemy_hit_quiet(&s_en[j], damage);
    }
    return shield;
}

// ---------------------------------------------------------------------------
// For lev_tier3.c and remate.c
// ---------------------------------------------------------------------------

Enemy *allies_enemy(int slot) { return (s_en && slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES) ? &s_en[slot] : NULL; }

// Sacrificio: the ally ends here (LEV_END_SACRIFICE), no puddle.
void allies_sacrifice_expire(int slot) {
    Enemy *a = allies_enemy(slot);
    if (!a) return;
    s_end_reason = LEV_END_SACRIFICE;
    enemy_expire(a);
    s_end_reason = LEV_END_DIED;
}
