#ifndef DEMO_ROGUE_H
#define DEMO_ROGUE_H
// Variant "demo-rogue": the Subida of the roguelike as a demo of 50 screens, bosses on 25 and 50.
// The plan below (kinds per screen, tier, life scale) is read by encounters_act1.c; see "DR2" there for the two integration points.
#include <stdint.h>

#define DEMO_STAGES 50
#define DEMO_BOSS_1 25                       // Campanero de Animas (hook demo_boss_for_stage in encounters_act1.c)
#define DEMO_BOSS_2 50                       // Abanderado: beating it ends the demo
#define DEMO_ABANDERADO_HP_PCT 150           // life of the Abanderado in % of ENC_HP_ABANDERADO
#define DEMO_HEAL_HEARTS 2                   // hearts recovered on clearing a screen (full life after a boss)

// Members of a screen by kind, from the plan of the ARPG demo. Only the kinds that do not exist yet in the plants
// (smonja, cera, parroco, bebe) replace Exvotos of the plant's population; cireneo/ojo/exvoto are listed for reference.
typedef struct {
    uint8_t smonja, cera, parroco, cireneo, exvoto, bebe, ojo;
    uint8_t hp_pct;                          // life of the regular members, in %
} DemoPlan;

void demo_stage_plan(int stage, DemoPlan *out);   // stage 1..50 (a boss stage gets the last row)
int demo_stage_tier(int stage);                   // 0 ligera, 1 media, 2 dura: grows along the demo; breathers are ligera
int demo_stage_is_breather(int stage);
int demo_stage_has_relic(int stage);              // the corridor after this screen offers cards (every 2 screens; after a boss the gold relic does)

#endif
