#ifndef CHAINS_H
#define CHAINS_H

// Chains of the raised allies (DESIGN.md 18): iron chain with physics between Elias' hand and the neck of every ally.
// Red-hot chain: 1 px line with a glow wave, embers and a glowing collar.
#include "game.h"
#include "gameplay.h"
#include "allies.h"

// Frees every chain (new run / room).
void chains_reset(void);
// Once per simulated frame, after the enemies moved. hero_x / hero_y: feet, 8.8 world px.
void chains_update(Enemy *enemies, int count, fixed hero_x, fixed hero_y);
// The world moved dy_px rows (strip rebase): the chains and their embers move with it.
void chains_shift_y(int dy_px);
// 1 if the chain of the ally in `slot` is pulled tight now (the chain commands: its role does not move it).
int chains_is_pulling(int slot);   // the chain is walking this ally (taut or the slack tail): its role does not move it
// Lean of the pulled ally in slot `slot`, 8.8 px of horizontal shift per row of height above its feet (signed, 0 = upright).
int chains_lean(int slot);
// Floor pass (before the actor shadows): shadow of the lifted stretches.
void chains_render_floor(uint16_t *buffer, int cam_x, int cam_y);
// Same painter protocol as enemy_lasers_*: begin once per screen, draw_before(depth) before each sorted actor
// (paints the pieces further away than the actor), end after the last one.
void chains_begin(int cam_x, int cam_y);
void chains_draw_before(uint16_t *buffer, int depth);
void chains_end(uint16_t *buffer);

// Read-only: the taut stretch of chain k (0..LEV_MAX-1): 1 if it exists and is pulled tight. Ends in world px (y = ground row)
// and heights above the floor in px.
int chains_taut_segment(int k, int *x0, int *y0, int *x1, int *y1, int *z0, int *z1);

#endif
