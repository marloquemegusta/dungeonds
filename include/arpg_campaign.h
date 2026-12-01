#ifndef ARPG_CAMPAIGN_H
#define ARPG_CAMPAIGN_H
// Camp side of the demo campaign (DESIGN.md 7 and the campaign notes): penance texts, rewards, what is lost
// on death or retreat, and the short notices the camp shows when the hero arrives.
#include <stdint.h>

// Destination room that enc_room_take_exit() returns when the hero walks out of the Nave 1 towards the camp.
// main.c then runs arpg_campaign_arrive_on_foot() and goes to the camp.
#define ARPG_EXIT_TO_CAMP 99

void arpg_campaign_descent_begin(void);   // leaving the camp: remember the bag and repopulate the cathedral
void arpg_campaign_on_death(int floor_extra);        // death: carried object lost, half of the loot of this descent lost, repopulate
void arpg_campaign_on_retreat(void);      // pause menu "volver al campamento": only the carried object is lost
void arpg_campaign_arrive_on_foot(void);  // back in the camp walking: delivers the carried objects and pays the rewards
// Voto de Abstencion (M3): sworn at the bonfire when it gives M3, broken by any kill of the hero outside the arena of Bartolome, fulfilled when the arena group falls.
enum { VOTO_NINGUNO = 0, VOTO_JURADO, VOTO_ROTO, VOTO_CUMPLIDO };
extern uint8_t g_voto;
void arpg_campaign_confess(void);         // confessional: queues the text of the next penance (or the closing line)

// Objective of the overlay map (SELECT): one entry (the penance in force; missions come one at a time). room = id of the room that
// holds the object, ARPG_EXIT_TO_CAMP when an object is carried (the way back), -1 when there is no place to point at. Returns the count.
typedef struct { int room; const char *line; } ArpgObjective;
int arpg_campaign_objectives(ArpgObjective *out);   // out has room for 4

// Log argument of each mission (sello, lista, clavo, llave, denuncia, abanderado), for the PICK/DELIVER/MINIBOSS events of /dungeonds_campana.log.
extern const char *const g_quest_logname[];

// Next pending camp notice (one line, fits the camp toast), or NULL. The camp loop shows one at a time.
const char *arpg_campaign_next_notice(void);
int arpg_campaign_notice_pending(void);     // how many notices wait in the queue (A skips the one on screen when > 0)
#endif
