#ifndef CHAINS_H
#define CHAINS_H

// Chains of the raised allies (DESIGN-ARPG.md 13): iron chain with physics between Elias' hand and the neck of every ally.
// Red-hot chain: 1 px line with a glow wave, embers and a glowing collar.
// LEVANTAR_SCENE=1 (variants cadena-*): the abc_cadenas scenarios, where the first live Exvoto / Monaguillo of g_enemies is the stand-in ally.
#include "game.h"
#include "gameplay.h"
#include "allies.h"

#ifndef LEVANTAR_SCENE
#define LEVANTAR_SCENE 0
#endif

// Frees every chain (new run / room).
void chains_reset(void);
// Once per simulated frame, after the enemies moved. hero_x / hero_y: feet, 8.8 world px.
void chains_update(Enemy *enemies, int count, fixed hero_x, fixed hero_y);
// Lean of the pulled ally in slot `slot`, 8.8 px of horizontal shift per row of height above its feet (signed, 0 = upright).
int chains_lean(int slot);
// Floor pass (before the actor shadows): shadow of the lifted stretches.
void chains_render_floor(uint16_t *buffer, int cam_x, int cam_y);
// Same painter protocol as enemy_lasers_*: begin once per screen, draw_before(depth) before each sorted actor
// (paints the pieces further away than the actor), end after the last one.
void chains_begin(int cam_x, int cam_y);
void chains_draw_before(uint16_t *buffer, int depth);
void chains_end(uint16_t *buffer);

#endif
