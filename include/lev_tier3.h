#ifndef LEV_TIER3_H
#define LEV_TIER3_H

// Levantar: aliados de tercer nivel (Desacato: Parroco y Super Monja) y Sacrificio.
#include <stdbool.h>
#include "gameplay.h"

bool lev_tier3_eligible(int enemy_type);                // can this enemy type be raised as a tier-3 ally?
bool lev_tier3_step(int slot);                          // true = this ally's frame was handled here; the normal per-type step is skipped
int lev_tier3_speed_pct(int slot);                      // % of the normal speed of this ally (100 = unchanged)
bool lev_tier3_is_taunter(int slot);                    // this ally draws the enemies' attacks (Desacato)
int lev_sacrificio_pick(int x, int y, int range);       // ally slot to sacrifice near (x, y) world px, or -1
void lev_sacrificio_do(int slot);                       // sacrifices that ally (it ends with LEV_END_SACRIFICE)
void lev_tier3_begin(Enemy *enemies, int max_enemies, int hero_x, int hero_y);   // once per frame, before the allies step: the Super Monja's aura
bool lev_tier3_dark(int slot);                          // draw this ally in the darker wax of the aura (the Monja de cera has no spider art)
void lev_tier3_reset(void);                             // new run / room: clears the per-slot state
void lev_tier3_clear_slot(int slot);                    // an ally of this slot ended or was raised: no rush, shake, prey or haste inherited
void lev_tier3_cancel(int slot);                        // the Super Monja's warning / rush of this slot is dropped (the chain is taut)
void lev_tier3_shift_y(int dy);                         // the world scrolled dy px vertically

#endif
