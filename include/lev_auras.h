#ifndef LEV_AURAS_H
#define LEV_AURAS_H

// Levantar: auras y efectos de línea sobre los aliados (esqueleto de fase 2; los ganchos aún no hacen nada salvo
// el estallido de Exvoto reventado).
#include <stdbool.h>
#include <stdint.h>

void lev_auras_update(void);                                         // once per frame (called from allies_update)
void lev_auras_draw(uint16_t *buf, int cam_x, int cam_y);            // after the actors: sparks of the chains, wax bursts
void lev_auras_reset(void);                                          // new run / room: clears queued blasts, sparks, bursts, cooldowns and the taunt cache
void lev_auras_shift_y(int dy);                                      // the world scrolled dy px vertically
void lev_auras_on_ally_end(int slot, int x, int y, int reason);      // reason: LEV_END_* (allies.h); x, y in world px
bool lev_auras_touch_ally(int slot);                                 // true = the stylus press on this ally is consumed
int lev_taunt_target(int enemy_idx, int *x, int *y);                 // Desacato: slot of the taunter this enemy attacks, or -1

#endif
