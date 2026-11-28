#include "lev_auras.h"
#include "allies.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "enemy_ai.h"
#include "upgrades.h"

// Exvoto reventado: an ally that ends bursts. The blast is queued and run from lev_auras_update (called from
// allies_update), not inside the death hook: a blast from inside the hook would damage other enemies while the first
// death is still being processed.
extern Enemy g_enemies[];   // main.c

#define ALLY_BLAST_QUEUE 4
static int s_blast_x[ALLY_BLAST_QUEUE], s_blast_y[ALLY_BLAST_QUEUE];
static int s_blast_count;

static void ally_blast(int bx, int by, Enemy *enemies, int max_enemies) {
    const int r2 = ARPG_ALLY_BLAST_RADIUS * ARPG_ALLY_BLAST_RADIUS;
    for (int i = 0; i < max_enemies; i++) {
        if (i < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[i]) continue;   // allies never hurt allies
        Enemy *e = &enemies[i];
        if (!e->active || e->hp <= 0 || e->state == ENEMY_STATE_EMERGE) continue;
        int dx = TO_INT(e->x) - bx, dy = TO_INT(e->y) - by;
        if (dx * dx + GROUND_DY2(dy) > r2) continue;
        burn_apply(e, 2);
        enemy_hit(e, upgrades_fire_damage(ARPG_ALLY_BLAST_DAMAGE), 0, 0);
    }
}

void lev_auras_update(void) {
    int blasts = s_blast_count;
    s_blast_count = 0;
    for (int b = 0; b < blasts; b++) ally_blast(s_blast_x[b], s_blast_y[b], g_enemies, MAX_GAMEPLAY_ENEMIES);
}

void lev_auras_draw(void) {}

void lev_auras_shift_y(int dy) { (void)dy; }

void lev_auras_on_ally_end(int slot, int x, int y, int reason) {
    (void)slot; (void)reason;
    if (arpg_inv_has_mechanic(ARPG_MECH_REVENTADO) && s_blast_count < ALLY_BLAST_QUEUE) {
        s_blast_x[s_blast_count] = x;
        s_blast_y[s_blast_count] = y;
        s_blast_count++;
    }
}

bool lev_auras_touch_ally(int slot) { (void)slot; return false; }

int lev_taunt_target(int enemy_idx, int *x, int *y) { (void)enemy_idx; (void)x; (void)y; return -1; }
