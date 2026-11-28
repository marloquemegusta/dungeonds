#include "lev_tier3.h"

bool lev_tier3_eligible(int enemy_type) { (void)enemy_type; return false; }
bool lev_tier3_step(int slot) { (void)slot; return false; }
int lev_tier3_speed_pct(int slot) { (void)slot; return 100; }
bool lev_tier3_is_taunter(int slot) { (void)slot; return false; }
int lev_sacrificio_pick(int x, int y, int range) { (void)x; (void)y; (void)range; return -1; }
void lev_sacrificio_do(int slot) { (void)slot; }
void lev_tier3_shift_y(int dy) { (void)dy; }
