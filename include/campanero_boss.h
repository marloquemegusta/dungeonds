#ifndef CAMPANERO_BOSS_H
#define CAMPANERO_BOSS_H
// El Campanero de Animas as a boss of the Subida (DESIGN.md 6.13.7). Ported from the demo-rogue build of the ARPG branch.
#include "boss.h"

#define CAMPANERO_BOSS_HP 5000     // life in the demo (ARPG: 3000); same value as DEMO_CAMPANERO_HP of the demo-rogue variant

#if ENCOUNTERS_PROTO
// Hook for the stage plan: makes the boss of the next boss stage the Campanero. Call it from enc_init / when a stage turns
// into a boss stage BEFORE boss_reset: it loads the Campanero's life into the enemy table and returns his BossDef (name,
// voices, phases 100/66/33, escort of Ojo + Cireneo), to pass to boss_reset(def, pack). The room art loader
// (room_art_prepare) reads enc_boss_campanero_active() to stream his sprite in.
const BossDef *enc_boss_campanero_setup(void);
int enc_boss_campanero_active(void);               // 1 while the current boss stage is the Campanero's
void enc_boss_campanero_spot(uint32_t h, int *x, int *y);   // where he raises an Exvoto (floor px of the boss block)
#endif
#endif
