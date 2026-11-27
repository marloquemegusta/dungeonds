// Variant "demo-rogue": plan of the 50 screens of the Subida (include/demo_rogue.h).
#include "demo_rogue.h"
#include "game.h"

#if DEMO_ROGUE
// { smonja, cera, parroco, cireneo, exvoto, bebe, ojo }, row = screen - 1; screens 25 and 50 are bosses (row unused).
static const uint8_t k_rows[DEMO_STAGES - 1][7] = {
    {0,0,0,0,2,3,0}, {0,0,0,0,3,3,0}, {0,0,0,1,2,3,0}, {0,0,0,0,3,4,0},   //  1- 4
    {0,0,0,0,2,2,0},                                                       //  5 breather
    {0,0,0,0,3,3,1}, {0,0,0,1,3,3,0}, {0,0,0,0,2,4,1}, {0,0,0,2,3,3,0},   //  6- 9
    {0,1,0,0,3,3,0},                                                       // 10 + Monja de cera
    {0,0,0,0,2,3,0},                                                       // 11 breather
    {0,1,0,1,3,3,1}, {0,1,0,0,2,4,1}, {0,1,0,2,3,3,0}, {0,1,0,1,3,3,0},   // 12-15
    {0,0,1,0,3,3,0},                                                       // 16 + Parroco
    {0,0,0,1,2,3,0},                                                       // 17 breather
    {0,1,1,0,2,3,0}, {0,1,0,1,2,3,1}, {0,1,0,0,3,3,1}, {0,1,1,1,2,2,0},   // 18-21
    {0,1,0,1,3,2,1},                                                       // 22
    {0,0,0,0,3,3,0},                                                       // 23 breather
    {0,1,1,1,3,3,1},                                                       // 24
    {0,0,0,0,0,0,0},                                                       // 25 boss
    {1,0,0,0,3,3,0}, {0,1,0,1,3,3,0}, {1,0,0,1,3,3,0},                     // 26-28 + Super Monja
    {0,0,0,1,2,3,0},                                                       // 29 breather
    {0,0,1,0,3,3,1}, {1,1,0,0,3,3,0}, {0,1,0,1,3,3,1}, {1,0,1,0,2,3,1},   // 30-33
    {0,1,1,0,3,3,1},                                                       // 34
    {0,0,0,0,3,3,0},                                                       // 35 breather
    {1,1,0,1,3,3,0}, {0,1,1,1,3,3,0}, {1,0,0,2,3,3,0}, {0,0,0,0,3,3,0},   // 36-39
    {1,1,0,2,3,3,0},                                                       // 40
    {0,0,0,1,3,3,0},                                                       // 41 breather
    {0,0,1,1,3,3,0}, {1,1,0,1,2,3,0}, {0,1,1,1,3,3,0}, {1,1,0,2,3,3,0},   // 42-45
    {0,1,0,1,3,3,2},                                                       // 46
    {0,0,0,0,2,3,0},                                                       // 47 breather
    {1,1,0,2,3,3,0}, {0,1,0,2,3,3,2},                                      // 48-49
};

int demo_stage_is_breather(int stage) { return stage >= 5 && stage <= 47 && (stage % 6) == 5; }   // 5, 11, 17, 23, 29, 35, 41, 47

void demo_stage_plan(int stage, DemoPlan *out) {
    if (stage < 1) stage = 1;
    if (stage > DEMO_STAGES - 1) stage = DEMO_STAGES - 1;
    const uint8_t *r = k_rows[stage - 1];
    out->smonja = r[0]; out->cera = r[1]; out->parroco = r[2]; out->cireneo = r[3];
    out->exvoto = r[4]; out->bebe = r[5]; out->ojo = r[6];
    out->hp_pct = (uint8_t)(100 + (stage - 1) * 50 / (DEMO_STAGES - 2));    // 100 % on screen 1, 150 % on screen 49
}

int demo_stage_tier(int stage) {
    if (demo_stage_is_breather(stage)) return 0;
    return stage < 15 ? 0 : stage < 33 ? 1 : 2;
}

int demo_stage_has_relic(int stage) { return (stage % 2) == 0 && stage != DEMO_BOSS_2; }
#else
int demo_stage_is_breather(int stage) { (void)stage; return 0; }
void demo_stage_plan(int stage, DemoPlan *out) { (void)stage; (void)out; }
int demo_stage_tier(int stage) { (void)stage; return 0; }
int demo_stage_has_relic(int stage) { (void)stage; return 1; }
#endif
