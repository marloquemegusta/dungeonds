#include "arpg_quest.h"
#include "arpg_inv.h"

ArpgQuest g_quest;

void arpg_quest_reset(void) { g_quest.delivered = 0; g_quest.carrying = 0; g_quest.boss_tier = 0; g_quest.offered = 0; }
int  arpg_quest_delivered(int q) { return (g_quest.delivered >> q) & 1; }
int  arpg_quest_carrying(int q) { return (g_quest.carrying >> q) & 1; }
int  arpg_quest_has(int q) { return ((g_quest.delivered | g_quest.carrying) >> q) & 1; }
void arpg_quest_pick(int q) { g_quest.carrying |= (uint8_t)(1u << q); g_quest.boss_tier = 1; }
void arpg_quest_drop_carried(void) { g_quest.carrying = 0; g_quest.boss_tier = 0; }
int  arpg_quest_deliver_all(void) {
    int now = g_quest.carrying & ~g_quest.delivered;
    g_quest.delivered |= g_quest.carrying;
    g_quest.carrying = 0;
    g_quest.boss_tier = 0;
    return now;
}
int  arpg_quest_world_tier(void) {
    int n = 0;
    for (int q = 0; q < QUEST_COUNT; q++) n += (g_quest.delivered >> q) & 1;
    return n + g_quest.boss_tier;
}

// Tabla única pasiva de premio -> misión que la entrega (M1..M5 de la campaña v5).
// TODO-tanda2: las misiones v5 aún no existen; cada una cuenta como «no entregada» (QUEST_V5_PENDING). Al crearlas, poner aquí su id real.
#define QUEST_V5_PENDING 0xFF
static const struct { uint8_t mech, quest; } s_prize_quest[] = {
    { ARPG_MECH_ABSOLUCION, QUEST_V5_PENDING },   // M1
    { ARPG_MECH_REDIL,      QUEST_V5_PENDING },   // M2
    { ARPG_MECH_VIA_CRUCIS, QUEST_V5_PENDING },   // M3
    { ARPG_MECH_JUICIO,     QUEST_V5_PENDING },   // M4
    { ARPG_MECH_LANZA,      QUEST_V5_PENDING },   // M5
};
int arpg_quest_prize_open(int mech) {
    for (unsigned i = 0; i < sizeof(s_prize_quest) / sizeof(s_prize_quest[0]); i++)
        if (s_prize_quest[i].mech == mech)
            return s_prize_quest[i].quest != QUEST_V5_PENDING && arpg_quest_delivered(s_prize_quest[i].quest);
    return 1;
}
