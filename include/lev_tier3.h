#ifndef LEV_TIER3_H
#define LEV_TIER3_H

// Levantar: aliados de tercer nivel (esqueleto de fase 2: todo en blanco) y Sacrificio.
#include <stdbool.h>

bool lev_tier3_eligible(int enemy_type);                // can this enemy type be raised as a tier-3 ally?
bool lev_tier3_step(int slot);                          // true = this ally's frame was handled here; the normal per-type step is skipped
int lev_tier3_speed_pct(int slot);                      // % of the normal speed of this ally (100 = unchanged)
bool lev_tier3_is_taunter(int slot);                    // this ally draws the enemies' attacks (Desacato)
int lev_sacrificio_pick(int x, int y, int range);       // ally slot to sacrifice near (x, y) world px, or -1
void lev_sacrificio_do(int slot);                       // sacrifices that ally (it ends with LEV_END_SACRIFICE)
void lev_tier3_shift_y(int dy);                         // the world scrolled dy px vertically

#endif
