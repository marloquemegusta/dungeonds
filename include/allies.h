#ifndef ALLIES_H
#define ALLIES_H

// Levantar (DESIGN-ARPG.md 13): a reeling Exvoto (or a puddle left by a fallen ally) is touched with the stylus and rises as an ally chained to
// the hero (chains.c). An ally lives in g_enemies like any enemy (same slot, same drawing), but its flag lives here, indexed
// by slot, so struct Enemy keeps its layout. enemy_ai skips the flagged slots: allies_update drives them.
#include <stdint.h>
#include "gameplay.h"

// ---- Levantar numbers (one place; the relic lines of the school raise them later: Potencia, Séquito, Duración, Radio) ----
#define LEV_POTENCIA_BASE_PCT 20        // [TUNABLE-PLACEHOLDER] % of the original's life, damage and heal
#define LEV_SEQUITO_BASE 3              // [TUNABLE-PLACEHOLDER] raised allies at once
#define LEV_DURACION_BASE_FRAMES 1200   // [TUNABLE-PLACEHOLDER] ~20 s
#define LEV_RADIO_BASE_PX 0             // [TUNABLE-PLACEHOLDER] 0 = only the touched corpse rises
#define LEV_MANA_COST 15                // [TUNABLE-PLACEHOLDER]
#define LEV_MAX 8                       // DS cap of raised allies at once (to measure on the console; no line goes past it)
#define LEV_CORPSE_FRAMES 240           // [TUNABLE-PLACEHOLDER] 4 s on the floor (the last second blinks)
#define LEV_TOUCH_TOL 12                // [TUNABLE-PLACEHOLDER] px of tolerance of the stylus around the body
#define LEV_RISE_FRAMES 24              // [TUNABLE-PLACEHOLDER] the body comes up out of its puddle
#define LEV_SINK_FRAMES 120             // [TUNABLE-PLACEHOLDER] the last 2 s: it sinks back into the floor (it ends as a corpse)
#define LEV_HIDE_PCT 35                 // share of the body under the puddle when lying (exvoto_melt.c); the rise and the sink go to it

// The values the lines of the school will change (Potencia: + points; Séquito: + allies; Duración: + %; Radio: + px).
static inline int lev_potencia_pct(void) { return LEV_POTENCIA_BASE_PCT; }
static inline int lev_sequito(void) { return LEV_SEQUITO_BASE < LEV_MAX ? LEV_SEQUITO_BASE : LEV_MAX; }
static inline int lev_duracion_frames(void) { return LEV_DURACION_BASE_FRAMES; }
static inline int lev_radio_px(void) { return LEV_RADIO_BASE_PX; }

extern uint8_t g_enemy_ally[MAX_GAMEPLAY_ENEMIES];   // 1 = this slot is an ally
extern uint16_t g_ally_timer[MAX_GAMEPLAY_ENEMIES];  // frames left before it sinks and dies (0xFFFF = never: scenario stand-in)

void allies_reset(void);                                        // clears every ally (new run / arena restart)
int allies_is_ally(const Enemy *e, const Enemy *base);           // 1 if e points at an ally slot of base[]
// Called from the death hook (main.c). `dead` is still active here. A dead ally leaves its corpse again (the perpetual slave).
void allies_on_enemy_death(const Enemy *dead, Enemy *enemies, int max_enemies);
// Once per simulated frame, after enemy_ai_update: every ally plays its role (hero_x / hero_y: his feet).
void allies_update(Enemy *enemies, int max_enemies, fixed hero_x, fixed hero_y);
// The stylus touched (world px). 0 = nothing of Levantar's under it (a reeling eligible Exvoto or a puddle of a fallen ally): the stroke is not Levantar's.
// Otherwise the stroke is Levantar's: 1 = cast (spends the mana, raises it; a reeling Exvoto changes sides in place), 2 = target but no mana / room / chars: nothing happens.
int allies_cast(PlayerState *player, Enemy *enemies, int max_enemies, int touch_x, int touch_y);
// 1 if the slot is an ally that is up and chained (not rising from its puddle).
int allies_chain_ready(int slot);
// Rows of the sprite (height bh) still under the puddle: it comes up when raised and sinks again at the end of its time.
int allies_hidden_rows(int slot, int bh);
// Melee of an enemy: the nearest ally within `range` ground px of `e` and closer than the hero (hero_d2: squared, ground metric), else NULL.
Enemy *allies_melee_victim(const Enemy *e, int range, int hero_d2);
// Sentence of an Ojo on its line (true-ground: origin mx, my, unit ux, uy 8.8, length len, half width): hurts the allies on it.
// Returns the distance along the line of the first Monaguillo hit (it shields what is behind), or 0x7fffffff if none.
int allies_beam(int mx, int my, int ux, int uy, int len, int half_width, int damage);

#endif
