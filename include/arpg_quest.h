#ifndef ARPG_QUEST_H
#define ARPG_QUEST_H
// Campaign penances (DESIGN.md 7, "Seis penitencias" v5): six missions in strict order, the voice offers the next undelivered one.
// Contract shared by encounters and camp/progress.
#include <stdint.h>

enum {
    QUEST_SELLO      = 0,   // M1: Sello del Claustro (Galeria del secreto, room 5)
    QUEST_LISTA      = 1,   // M2: Lista del Coro, from don Tomas (Capilla del parroco, room 10)
    QUEST_CLAVO      = 2,   // M3: Clavo de Tadeo (Nave 3, north block)
    QUEST_LLAVE      = 3,   // M4: Llave de la Capilla (Galeria de la Misa, room 11)
    QUEST_DENUNCIA   = 4,   // M5: Denuncia de Sor Leonor (Galeria de la monjarana, room 14)
    QUEST_ABANDERADO = 5,   // M6: El Abanderado (Cripta, room 15): no object, the end of the demo
    QUEST_COUNT      = 6
};

typedef struct {
    uint8_t delivered;  // bit per quest, permanent (saved)
    uint8_t carrying;   // bit per quest, picked up this run and not delivered yet
    uint8_t boss_tier;  // 1 while carrying an object, else 0
    uint8_t offered;    // penances the voice has named so far (0..QUEST_COUNT); the penance in force is the first undelivered one
} ArpgQuest;

extern ArpgQuest g_quest;

void arpg_quest_reset(void);
int  arpg_quest_delivered(int q);
int  arpg_quest_carrying(int q);
int  arpg_quest_has(int q);          // delivered or carrying
void arpg_quest_pick(int q);         // carrying |= bit; boss_tier = 1
void arpg_quest_drop_carried(void);  // death or retreat: carrying = 0; boss_tier = 0
int  arpg_quest_deliver_all(void);   // arrival on foot: carrying -> delivered; returns mask delivered now
int  arpg_quest_world_tier(void);    // popcount(delivered) + boss_tier
// Pasiva de premio (DESIGN.md 5): una pasiva que es premio fijo de una misión no cae en el botín ni en los cofres hasta que esa misión
// está entregada. Devuelve 1 si la pasiva `mech` (ARPG_MECH_*) puede caer ahora; las que no son premio siempre.
int  arpg_quest_prize_open(int mech);
#endif
