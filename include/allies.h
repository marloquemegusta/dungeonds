#ifndef ALLIES_H
#define ALLIES_H

// Levantar (DESIGN.md 18): a reeling Exvoto (or a puddle left by a fallen ally) is touched with the stylus and rises as an ally chained to
// the hero (chains.c). An ally lives in g_enemies like any enemy (same slot, same drawing), but its flag lives here, indexed
// by slot, so struct Enemy keeps its layout. enemy_ai skips the flagged slots: allies_update drives them.
#include <stdint.h>
#include "gameplay.h"

// ---- Levantar numbers (one place; the relic lines of the school raise them later: Potencia, Séquito, Duración, Radio) ----
#define LEV_POTENCIA_BASE_PCT 20        // % of the original's life, damage and heal (decided, DESIGN.md 18)
#define LEV_SEQUITO_BASE 3              // raised allies at once (decided, DESIGN.md 18)
#define LEV_DURACION_BASE_FRAMES 1200   // ~20 s (decided, DESIGN.md 18)
#define LEV_RADIO_BASE_PX 0             // 0 = only the touched corpse rises (decided: base touches one; the line adds radius)
#define LEV_MANA_COST 15                // decided, DESIGN.md 18
#define LEV_MAX 8                       // DS cap of raised allies at once (to measure on the console; no line goes past it)
#define LEV_CORPSE_FRAMES 240           // [TUNABLE] frames the puddle waits for the stylus (it fades after)
#define LEV_TOUCH_TOL 12                // [TUNABLE] px of tolerance of the stylus around the body
#define LEV_RISE_FRAMES 24              // [TUNABLE] the body comes up out of its puddle

// The values the lines of the school will change (Potencia: + points; Séquito: + allies; Duración: + %; Radio: + px).
// Defined at the end of arpg_inv.c ("Levantar: lecturas de líneas").
int lev_potencia_pct(void);
int lev_sequito(void);
int lev_duracion_frames(void);
int lev_radio_px(void);

// Why an ally stops being one (lev_auras_on_ally_end).
enum { LEV_END_MELT = 0, LEV_END_DIED, LEV_END_RELIEVED, LEV_END_SACRIFICE };
// The ally slot (g_enemy_ally) whose body is under (touch_x, touch_y) world px, or -1.
int allies_slot_at(const Enemy *enemies, int max_enemies, int touch_x, int touch_y);

extern uint8_t g_enemy_ally[MAX_GAMEPLAY_ENEMIES];   // 1 = this slot is an ally
extern uint16_t g_ally_timer[MAX_GAMEPLAY_ENEMIES];  // frames left before it melts and dies (0xFFFF = never: scenario stand-in)

void allies_reset(void);                                        // clears every ally (new run / arena restart)
int allies_is_ally(const Enemy *e, const Enemy *base);           // 1 if e points at an ally slot of base[]
// Called from the death hook (main.c). `dead` is still active here. A dead ally leaves its corpse again (the perpetual slave).
void allies_on_enemy_death(const Enemy *dead, Enemy *enemies, int max_enemies);
// Once per simulated frame, after enemy_ai_update: every ally plays its role (hero_x / hero_y: his feet).
void allies_update(Enemy *enemies, int max_enemies, fixed hero_x, fixed hero_y);
// The stylus touched (world px). 0 = nothing of Levantar's under it (a reeling eligible Exvoto or a puddle of a fallen ally): the stroke is not Levantar's.
// Otherwise the stroke is Levantar's: 1 = cast (spends the mana, raises it; a reeling Exvoto changes sides in place),
// 2 = target but no mana (the reliquary blinks), 3 = target but no free slot or sprites not loaded: nothing happens, no blink.
int allies_cast(PlayerState *player, Enemy *enemies, int max_enemies, int touch_x, int touch_y);
// 1 if the slot is an ally that is up and chained (not rising from its puddle).
int allies_chain_ready(int slot);
// Rows of the sprite (height bh) still under the puddle while it comes up out of it when raised (the end is a full melt: exvoto_melt.c).
int allies_hidden_rows(int slot, int bh);
// Melee of an enemy: the nearest ally within `range` ground px of `e` and closer than the hero (hero_d2: squared, ground metric), else NULL.
Enemy *allies_melee_victim(const Enemy *e, int range, int hero_d2);
// Sentence of an Ojo on its line (true-ground: origin mx, my, unit ux, uy 8.8, length len, half width): hurts the allies on it.
// Returns the distance along the line of the first Monaguillo hit (it shields what is behind), or 0x7fffffff if none.
int allies_beam(int mx, int my, int ux, int uy, int len, int half_width, int damage);

// ---- For lev_tier3.c (the tier-3 allies reuse the motion of allies.c) and remate.c ----
int allies_move(fixed *x, fixed *y, fixed vx, fixed vy);                 // sweeps with collision; 1 if it moved
void allies_animate(Enemy *a, int moved);
void allies_animate_rate(Enemy *a, int moved, int rate);   // rate 8.8, 256 = the sheet's pace
void allies_animate_speed(Enemy *a, int moved, fixed speed);   // pace follows the ally's walking speed (8.8)
int allies_walk_to(Enemy *a, int tx, int ty, fixed speed);              // toward a world point, facing it; 1 if it moved
void allies_face(Enemy *a, int tx, int ty);
Enemy *allies_nearest_foe_leashed(Enemy *en, int max, int cx, int cy, int max_d2, int hx, int hy, int leash_d2, int *out_d2);   // same, only among the enemies within leash_d2 of (hx, hy)
int allies_foe_ok(const Enemy *c);                       // an enemy the allies may attack (awake, visible, not reeling / being finished)
Enemy *allies_nearest_foe(Enemy *en, int max, int cx, int cy, int max_d2, int *out_d2);   // nearest living enemy (never an ally)
int allies_shield_step(Enemy *a, Enemy *en, int max, int hx, int hy, fixed speed);       // stands on the line Ojo/Charger -> hero; 1 = it did
Enemy *allies_enemy(int slot);                                           // g_enemies[slot] of the last update
void allies_sacrifice_expire(int slot);                                  // ends that ally with LEV_END_SACRIFICE, no puddle

#endif
