#include "chains.h"

#include <nds.h>
#include "allies.h"
#include "collision.h"
#include "groundfx.h"
#include "enemy_ai.h"
#include "player_sprite.h"

// Chains of the raised allies (DESIGN.md 18). Verlet in fixed point, no float. Units: 1/32 px ("U").
// One chain per raised ally (up to LEV_MAX). Nodes live in true-ground metric: X, Y = 2 * screen y (the floor is 2:1), Z = height
// above the floor. Screen point of a node: (X, Y / 2 - Z). Gravity pulls Z; the floor (Z = 0) rubs hard; the distance constraints
// (max and a soft min, so a slack chain bunches up) run a few times per frame with both ends pinned: the hand of Elias and the
// collar of the ally.
// When the ends are a chain-length apart the ally walks after the hero, leaning (the chain commands); once the pull stops it
// keeps walking a little, which is the slack that lets the chain hang and fall, and then its role (allies.c) takes over.
// Palette: the muted effect colours of weapons.c (FX_BLACK, FX_SH_ASH_A, FX_SH_SMOKE_L/M).
#define U 32
#define LTOT_PX 80                 // chain length, ground px
#define HAND_H 20                  // px above the hero feet
#define LEAN_MAX 54                // shear of the pulled ally: 8.8 px of lean per row of height (~12 degrees)
#define SLACK16 (8 * 16)           // once pulled, the ally keeps walking until the chain has this much slack (1/16 px), then its role
#define HAND_OUT 6                 // px the hand sticks out of the hero toward the ally
#define MAX_N 12
#define MAX_PRIMS (LEV_MAX * (MAX_N + 2) + 8)
#define MAX_PUFFS 4

#define N_NODES 12
#define ITERS 6
#define GRAV 10
#define DAMP 250
#define FRIC 90
#define BOUNCE 64

// Red-hot iron: FX_SH_DEEP, CRIMSON, EMBER, AMBER, GOLD (muted ember ramp of weapons.c).
static const uint16_t k_heat[5] = { RGB15(9, 3, 3) | BIT(15), RGB15(15, 5, 4) | BIT(15), RGB15(20, 9, 5) | BIT(15),
                                    RGB15(24, 15, 7) | BIT(15), RGB15(27, 20, 11) | BIT(15) };
static int s_tick = 0;
static int s_ember = 0;                                  // frames since the last ember (an ember every 24)
static uint32_t s_rng = 12345;
typedef struct { int x, y, z, vx, vz, life; } Puff;     // x, y ground px in U (y = screen ground), z in U
static Puff s_puff[MAX_PUFFS];
static int rnd(void) { s_rng = s_rng * 1664525u + 1013904223u; return (int)(s_rng >> 20) & 255; }

typedef struct {
    int slot;                      // enemy slot + 1 this chain is tied to, 0 = free (zeroed statics start free)
    int X[MAX_N], Y[MAX_N], Z[MAX_N];
    int PX[MAX_N], PY[MAX_N], PZ[MAX_N];
    int cx, cy;                    // neck centre (U): x, screen ground y; the collar is drawn around it
    int taut;
    int walk;                      // the ally is walking after the hero (latched until the chain has slack)
    int prev_walk;
    int acc;                       // walk animation accumulator (8.8 ticks)
    int lean_amt;                  // 0..256 how bent forward it is
    int lean_dir;                  // +1 / -1: the hero is to its right / left on screen
    int lean;                      // signed lean in 8.8 px per row, 0 when upright
    int ch;                        // px above the ally feet of its collar (neck table, by type and facing)
    int cdy;                       // px of screen shift of the collar (front of the neck), see k_neck
    int heat[MAX_N];               // frames of floor glow left under each node
} Chain;

static Chain s_ch[LEV_MAX];

// Collar: the chain hooks on the front of the neck. Measured on the 40 px frames of assets/sprites/characters/<type>/frames/<dir>
// (centre of the scarf / collar band, averaged over the walk frames): {height above the feet (the ground anchor row), screen dx
// from the feet column, screen dy} per direction (DIR_SOUTH, SW, W, NW, N, NE, E, SE). The Bebe crawls: its neck is 5..7 px up, just behind the head, so its dx is 3..4 px toward the head on W / E.
typedef struct { int8_t h, dx, dy; } Neck;
static const Neck k_neck_exvoto[8]     = { {16, 0, 1}, {16, -2, 1}, {17, -2, 0}, {17, -2, -1}, {17, 0, -1}, {17, 2, -1}, {17, 2, 0}, {16, 2, 1} };
static const Neck k_neck_monaguillo[8] = { {20, 0, 1}, {20, -2, 1}, {19, -2, 0}, {20, -2, -1}, {20, 0, -1}, {20, 1, -1}, {20, 2, 0}, {20, 2, 1} };
static const Neck k_neck_bebe[8]       = { {5, -1, 2}, {5, -3, 1}, {5, -4, 0}, {7, -3, 0}, {7, 0, -1}, {7, 3, 0}, {6, 4, 0}, {5, 2, 1} };
static const Neck k_neck_parroco[8]    = { {21, 0, 1}, {20, -2, 1}, {19, -3, 0}, {20, 0, -1}, {20, 0, -1}, {20, 2, -1}, {20, 3, 0}, {21, 2, 1} };
static const Neck k_neck_smonja[8]     = { {24, 0, 1}, {25, -12, 1}, {28, -15, 0}, {30, -9, -1}, {31, 0, -1}, {29, 9, -1}, {28, 15, 0}, {24, 12, 1} };

// The Monaguillo in spider form (Super Monja's aura): ~24 px tall, the collar low on the front of the body.
static const Neck k_neck_arana[8]      = { {10, 0, 1}, {10, -2, 1}, {9, -3, 0}, {10, -2, -1}, {9, 0, -1}, {10, 2, -1}, {9, 3, 0}, {10, 2, 1} };

static const Neck *neck_of(const Enemy *e) {
    const Neck *t;
    switch (e->type) {
        case ENEMY_TYPE_MONAGUILLO: t = (e->char_id == CHAR_MONAGUILLO_ARANA_WALK || e->char_id == CHAR_MONAGUILLO_ARANA_TRANS) ? k_neck_arana : k_neck_monaguillo; break;
        case ENEMY_TYPE_BEBE: t = k_neck_bebe; break;
        case ENEMY_TYPE_PARROCO: t = k_neck_parroco; break;
        case ENEMY_TYPE_MONJA: t = k_neck_smonja; break;
        default: t = k_neck_exvoto; break;
    }
    return &t[e->dir & 7];
}

static void anchors(Chain *c, const Enemy *lev, fixed hx, fixed hy, int *hX, int *hY, int *kX, int *kY) {
    const int hxu = hx >> 3, hyu = (hy >> 3) * 2, kxu = lev->x >> 3, kyu = (lev->y >> 3) * 2;
    int dx = kxu - hxu, dy = kyu - hyu;
    if (dx > 12000) dx = 12000; else if (dx < -12000) dx = -12000;
    if (dy > 12000) dy = 12000; else if (dy < -12000) dy = -12000;
    const int d = sqrt32(dx * dx + dy * dy);
    *hX = hxu; *hY = hyu;
    if (d > 0) { *hX += div32(dx * HAND_OUT * U, d); *hY += div32(dy * HAND_OUT * U, d); }
    const Neck *n = neck_of(lev);
    c->ch = n->h; c->cdy = n->dy;
    c->cx = (lev->x >> 3) + ((c->lean * n->h) >> 8) * U + n->dx * U;     // the neck leans with the body
    c->cy = lev->y >> 3;
    *kX = c->cx; *kY = kyu + n->dy * 2 * U;
}

// Lays the chain on the floor between the two ends, in a zigzag whose length is the chain length (a heap).
static void chain_init(Chain *c, int hX, int hY, int kX, int kY) {
    const int L = LTOT_PX * U, seg = L / (N_NODES - 1);
    int dx = kX - hX, dy = kY - hY;
    if (dx > 12000) dx = 12000; else if (dx < -12000) dx = -12000;
    if (dy > 12000) dy = 12000; else if (dy < -12000) dy = -12000;
    const int gd = sqrt32(dx * dx + dy * dy);
    const int step = gd / (N_NODES - 1);
    int a = 0;
    if (seg > step) a = sqrt32(seg * seg - step * step) / 2;
    int px = 0, py = 256;                                  // unit perpendicular, 8.8
    if (gd > 64) { px = div32(-dy * 256, gd); py = div32(dx * 256, gd); }
    for (int i = 0; i < N_NODES; i++) {
        const int r = div32(i * 256, N_NODES - 1);
        const int off = (i == 0 || i == N_NODES - 1) ? 0 : ((i & 1) ? a : -a);
        c->X[i] = hX + ((dx * r) >> 8) + ((px * off) >> 8);
        c->Y[i] = hY + ((dy * r) >> 8) + ((py * off) >> 8);
        c->Z[i] = 0;
        c->PX[i] = c->X[i]; c->PY[i] = c->Y[i]; c->PZ[i] = 0;
    }
    c->walk = 0; c->prev_walk = 0; c->acc = 0; c->lean_amt = 0; c->lean = 0; c->taut = 0; c->lean_dir = 1;
    for (int i = 0; i < MAX_N; i++) c->heat[i] = 0;
}

static void relax(Chain *c, int a, int b, int seg, int segmin) {
    const int dx = c->X[b] - c->X[a], dy = c->Y[b] - c->Y[a], dz = c->Z[b] - c->Z[a];
    if (dx > 12000 || dx < -12000 || dy > 12000 || dy < -12000 || dz > 12000 || dz < -12000) return;   // absurd segment: dx*dx would overflow int32
    const int d2 = dx * dx + dy * dy + dz * dz;
    if (d2 == 0) return;
    const int d = sqrt32(d2);
    int diff;
    if (d > seg) diff = d - seg; else if (d < segmin) diff = d - segmin; else return;
    const int f = div32(diff * 256, d);
    int cx = (dx * f) >> 8, cy = (dy * f) >> 8, cz = (dz * f) >> 8;
    const int wa = a != 0, wb = b != N_NODES - 1;              // the ends are pinned
    if (!wa && !wb) return;
    if (wa && wb) { cx >>= 1; cy >>= 1; cz >>= 1; }
    if (wa) { c->X[a] += cx; c->Y[a] += cy; c->Z[a] += cz; }
    if (wb) { c->X[b] -= cx; c->Y[b] -= cy; c->Z[b] -= cz; }
}

static int ally_move(Enemy *e, fixed vx, fixed vy) {
    fixed nx = e->x, ny = e->y;
    int moved = 0;
    if (vx && sweep_position(&nx, &ny, vx, 0)) moved = 1;
    if (vy && sweep_position(&nx, &ny, 0, vy)) moved = 1;
    e->x = nx; e->y = ny;
    return moved;
}

static Chain *chain_of(int slot) {
    for (int k = 0; k < LEV_MAX; k++) if (s_ch[k].slot == slot + 1) return &s_ch[k];
    return 0;
}

int chains_is_pulling(int slot) {                              // the chain walks it: taut, or the slack tail of the pull
    const Chain *c = chain_of(slot);
    return c && (c->taut || c->walk);
}

int chains_lean(int slot) {
    const Chain *c = chain_of(slot);
    return c ? c->lean : 0;
}

static void chain_update(Chain *c, Enemy *lev, fixed hero_x, fixed hero_y) {
    int hX, hY, kX, kY;
    anchors(c, lev, hero_x, hero_y, &hX, &hY, &kX, &kY);

    // The ally walks after the hero while the chain pulls (it does not slide): it faces him, plays its walk faster the
    // harder it is pulled, and keeps walking a little after he stops, which is the slack the chain then hangs with.
    {
        fixed dxf = hero_x - lev->x, dyf = hero_y - lev->y;
        const fixed lim = 6000 * 16;
        if (dxf > lim) dxf = lim; else if (dxf < -lim) dxf = -lim;
        if (dyf > lim) dyf = lim; else if (dyf < -lim) dyf = -lim;
        const int dxs = dxf >> 4, dys = (dyf >> 4) * 2;                // 1/16 px, true ground
        const int D = sqrt32(dxs * dxs + dys * dys);
        // Taut when hand-to-anchor is a chain length: ground reach = sqrt(L^2 - height difference^2).
        int ax = kX - hX, ay = kY - hY;
        if (ax > 12000) ax = 12000; else if (ax < -12000) ax = -12000;
        if (ay > 12000) ay = 12000; else if (ay < -12000) ay = -12000;
        const int dzu = (HAND_H - c->ch) * U;
        const int reach = sqrt32(LTOT_PX * U * LTOT_PX * U - dzu * dzu);     // U
        const int E = sqrt32(ax * ax + ay * ay) / 2 - reach / 2;             // 1/16 px
        const int rem = lev->state == ENEMY_STATE_REMATE;                    // Sacrificio: the chain does not pull it nor hurt with it
        const int taut = !rem && E > 0 && D > 0;
        if (taut) c->walk = 1; else if (rem || (c->walk && E <= -SLACK16)) c->walk = 0;
        int moved = 0, v16 = 0;
        if (c->walk && D > 0) {
            v16 = 16 + (taut ? E >> 2 : 0);                      // 1 px / frame, plus a quarter px per px of pull
            if (v16 > 40) v16 = 40;
            moved = ally_move(lev, div32(dxf * v16, D), div32(dyf * v16, D));
        }
        if (moved) {
            lev->dir = enemy_dir_from_vector(dxf, dyf);
            if (lev->char_id == CHAR_MONAGUILLO_ARANA_TRANS) {         // lying down / getting up: the transition (lev_tier3.c) plays its own clip
                c->acc = 0;
            } else if (lev->type == ENEMY_TYPE_MONJA) {                // Super Monja: the scuttle frames 0-5, one per 3 px walked (6-7 are her stops)
                c->acc += v16 * 16;
                while (c->acc >= 768) { c->acc -= 768; lev->frame = (lev->frame + 1) % 6; }
                if (lev->frame > 5) lev->frame = 0;
            } else {
                int tun = (int)g_enemy_tuning[lev->type].speed;
                int rate = tun > 0 ? div32(v16 * 16 * 256, tun) : 256;     // walk animation rate, 256 = normal
                if (rate < 256) rate = 256; else if (rate > 512) rate = 512;
                int period = g_characters[lev->char_id].anim_period;
                if (period <= 0) period = 4;
                c->acc += rate;
                while (c->acc >= period * 256) { c->acc -= period * 256; lev->frame = (lev->frame + 1) % PLAYER_NUM_FRAMES; }
            }
        } else {
            if (c->prev_walk && lev->char_id != CHAR_MONAGUILLO_ARANA_TRANS) lev->frame = 0;                     // it stops: its role (allies.c) takes over from here
            if (lev->type == ENEMY_TYPE_MONJA && lev->frame > 5) lev->frame = 0;                                 // from pose 6 the next walk cycle starts at 0
            c->acc = 0;
        }
        c->prev_walk = c->walk;
        // Lean forward while pulled, upright again in a few frames.
        if (dxs > 32 || dxs < -32) c->lean_dir = dxs > 0 ? 1 : -1;
        if (taut) { c->lean_amt += 64; if (c->lean_amt > 256) c->lean_amt = 256; }
        else { c->lean_amt -= 32; if (c->lean_amt < 0) c->lean_amt = 0; }
        c->lean = c->lean_dir * ((c->lean_amt * LEAN_MAX) >> 8);
        c->taut = taut;
        (void)dys;
    }

    // Verlet step of the free nodes.
    anchors(c, lev, hero_x, hero_y, &hX, &hY, &kX, &kY);
    for (int i = 1; i < N_NODES - 1; i++) {
        int vx = ((c->X[i] - c->PX[i]) * DAMP) >> 8, vy = ((c->Y[i] - c->PY[i]) * DAMP) >> 8;
        int vz = ((c->Z[i] - c->PZ[i]) * DAMP) >> 8;
        if (c->Z[i] <= U) { vx = (vx * FRIC) >> 8; vy = (vy * FRIC) >> 8; }
        if (vx > 192) vx = 192; else if (vx < -192) vx = -192;
        if (vy > 192) vy = 192; else if (vy < -192) vy = -192;
        if (vz > 192) vz = 192; else if (vz < -192) vz = -192;
        vz -= GRAV;
        c->PX[i] = c->X[i]; c->PY[i] = c->Y[i]; c->PZ[i] = c->Z[i];
        c->X[i] += vx; c->Y[i] += vy; c->Z[i] += vz;
        if (c->Z[i] < 0) {
            c->PZ[i] = -(((-vz) * BOUNCE) >> 8);                   // previous height = minus the bounce velocity
            c->Z[i] = 0;
        }
    }
    c->X[0] = hX; c->Y[0] = hY; c->Z[0] = HAND_H * U;
    c->X[N_NODES - 1] = kX; c->Y[N_NODES - 1] = kY; c->Z[N_NODES - 1] = c->ch * U;

    const int L = LTOT_PX * U, seg = L / (N_NODES - 1), segmin = seg * 5 / 8;
    for (int it = 0; it < ITERS; it++) {
        if (it & 1) for (int k = N_NODES - 2; k >= 0; k--) relax(c, k, k + 1, seg, segmin);
        else for (int k = 0; k < N_NODES - 1; k++) relax(c, k, k + 1, seg, segmin);
        for (int i = 1; i < N_NODES - 1; i++) if (c->Z[i] < 0) c->Z[i] = 0;
    }

    // Pulled tight: a straight line from the hand to the collar.
    {
        const int dx = c->X[N_NODES - 1] - c->X[0], dy = c->Y[N_NODES - 1] - c->Y[0], dz = c->Z[N_NODES - 1] - c->Z[0];
        if (dx > -12000 && dx < 12000 && dy > -12000 && dy < 12000) {
            const int d = sqrt32(dx * dx + dy * dy + dz * dz);
            if (d >= L - 2 * U) {
                for (int i = 1; i < N_NODES - 1; i++) {
                    const int r = div32(i * 256, N_NODES - 1);
                    c->X[i] = c->X[0] + ((dx * r) >> 8);
                    c->Y[i] = c->Y[0] + ((dy * r) >> 8);
                    c->Z[i] = c->Z[0] + ((dz * r) >> 8);
                    c->PX[i] = c->X[i]; c->PY[i] = c->Y[i]; c->PZ[i] = c->Z[i];
                }
            }
        }
    }
    for (int i = 0; i < N_NODES; i++) {                          // floor glow where the chain touches, out in ~0.5 s
        if (c->Z[i] <= U) c->heat[i] = 30; else if (c->heat[i] > 0) c->heat[i]--;
    }
}

void chains_update(Enemy *en, int count, fixed hero_x, fixed hero_y) {
    const int n = count < MAX_GAMEPLAY_ENEMIES ? count : MAX_GAMEPLAY_ENEMIES;
    for (int k = 0; k < LEV_MAX; k++) {                         // release the chains whose ally is gone
        Chain *c = &s_ch[k];
        const int sl = c->slot - 1;
        if (c->slot > 0 && !(sl < n && g_enemy_ally[sl] && en[sl].active && en[sl].hp > 0 && allies_chain_ready(sl))) c->slot = 0;   // a reused slot (an ally that melted and a new one) gets a fresh chain
    }
    for (int i = 0; i < n; i++) {                               // a new ally gets a chain heaped on the floor
        if (!g_enemy_ally[i] || !en[i].active || en[i].hp <= 0 || !allies_chain_ready(i) || chain_of(i)) continue;
        for (int k = 0; k < LEV_MAX; k++) {
            if (s_ch[k].slot > 0) continue;
            int hX, hY, kX, kY;
            s_ch[k].slot = i + 1;
            s_ch[k].lean = 0;
            anchors(&s_ch[k], &en[i], hero_x, hero_y, &hX, &hY, &kX, &kY);
            chain_init(&s_ch[k], hX, hY, kX, kY);
            break;
        }
    }
    for (int k = 0; k < LEV_MAX; k++)
        if (s_ch[k].slot > 0) chain_update(&s_ch[k], &en[s_ch[k].slot - 1], hero_x, hero_y);
    s_tick++;
    if (++s_ember >= 24) {
        s_ember = 0;                                      // an ember comes off a link (few: cost)
        const Chain *c = &s_ch[rnd() % LEV_MAX];
        if (c->slot > 0) {
            const int i = 1 + rnd() % (N_NODES - 2);
            for (int q = 0; q < MAX_PUFFS; q++) {
                Puff *p = &s_puff[q];
                if (p->life > 0) continue;
                p->x = c->X[i]; p->y = c->Y[i] >> 1; p->z = c->Z[i] + 2 * U; p->vx = 0; p->vz = 0; p->life = 60;
                break;
            }
        }
    }
    for (int q = 0; q < MAX_PUFFS; q++) {
        Puff *p = &s_puff[q];
        if (p->life <= 0) continue;
        if (p->vx == 0) {                                        // falling
            p->vz -= 6; p->z += p->vz;
            if (p->z <= 0) { p->z = 0; p->vx = 1; p->life = 14; }
        } else p->life--;
    }
}

void chains_reset(void) {
    for (int k = 0; k < LEV_MAX; k++) s_ch[k].slot = 0;
    for (int q = 0; q < MAX_PUFFS; q++) s_puff[q].life = 0;
}

// The world moved dy_px rows (strip rebase, main.c): the chains move with it. Y = 2 * screen y in U, cy and the puffs: screen y in U.
void chains_shift_y(int dy_px) {
    for (int k = 0; k < LEV_MAX; k++) {
        Chain *c = &s_ch[k];
        if (c->slot <= 0) continue;
        for (int i = 0; i < N_NODES; i++) { c->Y[i] += dy_px * 2 * U; c->PY[i] += dy_px * 2 * U; }
        c->cy += dy_px * U;
    }
    for (int q = 0; q < MAX_PUFFS; q++)
        if (s_puff[q].life > 0) s_puff[q].y += dy_px * U;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
enum { PR_SEG, PR_PUFF, PR_COLLAR_B, PR_COLLAR_F };
typedef struct { int kind, depth, x0, y0, x1, y1, life, done; } Prim;
static Prim s_prim[MAX_PRIMS];
static int s_nprim = 0;
static int s_chain_cam_x, s_chain_cam_y;

static inline void put(uint16_t *buffer, int sx, int sy, uint16_t col, int depth) {
    if ((unsigned)sx >= SCREEN_W || (unsigned)sy >= SCREEN_H) return;
    if (world_pixel_hidden(sx + s_chain_cam_x, sy + s_chain_cam_y, depth)) return;
    buffer[(sy << 8) + sx] = col;
    dirty_row(sy, sx, sx + 1);
}

// One pixel of red-hot iron; a glow wave runs along the line.
static void draw_seg(uint16_t *buffer, const Prim *p) {
    int x = p->x0, y = p->y0;
    const int dx = p->x1 > x ? p->x1 - x : x - p->x1, dy = p->y1 > y ? p->y1 - y : y - p->y1;
    const int sx = p->x1 > x ? 1 : -1, sy = p->y1 > y ? 1 : -1;
    int err = dx - dy, n3 = 0, w = p->life * 8 / 3, wr = (p->life * 8) % 3;   // wave phase = (life * 8 + n) / 3, stepped by a 0..2 counter
    n3 = wr;
    for (;;) {
        int hv = ((s_tick >> 1) - w) & 7;                            // a glow wave runs along the line
        if (hv > 4) hv = 8 - hv;
        put(buffer, x, y, k_heat[hv], p->depth);
        if (x == p->x1 && y == p->y1) break;
        const int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx) { err += dx; y += sy; }
        if (++n3 >= 3) { n3 = 0; w++; }
    }
}

// Collar: a 7x3 iron ring round the neck. Back arc (painted before the body, which covers it) and front arc (over it).
static void draw_collar(uint16_t *buffer, const Prim *p) {
    const int x = p->x0, y = p->y0, d = p->depth;
    int hv = (s_tick >> 1) & 7;
    if (hv > 4) hv = 8 - hv;
    const uint16_t c = k_heat[hv], g = k_heat[hv + 1 > 4 ? 4 : hv + 1];
    if (p->kind == PR_COLLAR_B) {
        for (int i = -2; i <= 2; i++) put(buffer, x + i, y - 1, c, d);
    } else {
        put(buffer, x - 3, y, c, d); put(buffer, x + 3, y, c, d);
        put(buffer, x - 2, y + 1, c, d); put(buffer, x + 2, y + 1, c, d);
        put(buffer, x - 1, y + 1, c, d); put(buffer, x + 1, y + 1, c, d);
        put(buffer, x, y + 1, g, d);
    }
}

static void draw_puff(uint16_t *buffer, const Prim *p) {
    if (p->life > 14) { put(buffer, p->x0, p->y0, k_heat[3], p->depth); put(buffer, p->x0, p->y0 + 1, k_heat[1], p->depth); }
    else put(buffer, p->x0, p->y0, k_heat[p->life > 7 ? 2 : (p->life > 3 ? 1 : 0)], p->depth);
}

static void draw_prim(uint16_t *buffer, const Prim *p) {
    switch (p->kind) {
        case PR_SEG: draw_seg(buffer, p); break;
        case PR_PUFF: draw_puff(buffer, p); break;
        case PR_COLLAR_B: case PR_COLLAR_F: draw_collar(buffer, p); break;
        default: break;
    }
}

static void add_prim(int kind, int depth, int x0, int y0, int x1, int y1, int life) {
    if (s_nprim >= MAX_PRIMS) return;
    Prim *p = &s_prim[s_nprim++];
    p->kind = kind; p->depth = depth; p->x0 = x0; p->y0 = y0; p->x1 = x1; p->y1 = y1; p->life = life; p->done = 0;
}

void chains_begin(int cam_x, int cam_y) {
    s_nprim = 0; s_chain_cam_x = cam_x; s_chain_cam_y = cam_y;
    for (int q = 0; q < LEV_MAX; q++) {
        const Chain *c = &s_ch[q];
        if (c->slot <= 0) continue;
        int sx[MAX_N], sy[MAX_N], gy[MAX_N];                        // screen px of each node and its ground row
        for (int i = 0; i < N_NODES; i++) {
            sx[i] = (c->X[i] >> 5) - cam_x;
            sy[i] = (((c->Y[i] >> 1) - c->Z[i]) >> 5) - cam_y;
            gy[i] = (c->Y[i] >> 6);
        }
        int minx = sx[0], maxx = sx[0], miny = sy[0], maxy = sy[0];
        for (int i = 1; i < N_NODES; i++) {                          // off screen: no primitives
            if (sx[i] < minx) minx = sx[i];
            if (sx[i] > maxx) maxx = sx[i];
            if (sy[i] < miny) miny = sy[i];
            if (sy[i] > maxy) maxy = sy[i];
        }
        if (maxx < -8 || minx > SCREEN_W + 8 || maxy < -8 || miny > SCREEN_H + 8) continue;
        for (int k = 0; k < N_NODES - 1; k++) {
            add_prim(PR_SEG, (gy[k] + gy[k + 1]) >> 1, sx[k], sy[k], sx[k + 1], sy[k + 1], k);
        }
        {   // the collar round the neck of the ally
            const int cx = (c->cx >> 5) - cam_x, cy = ((c->cy + (c->cdy - c->ch) * U) >> 5) - cam_y, cd = c->cy >> 5;
            add_prim(PR_COLLAR_B, cd - 1, cx, cy, 0, 0, 0);
            add_prim(PR_COLLAR_F, cd + 1, cx, cy, 0, 0, 0);
        }
    }
    for (int i = 0; i < MAX_PUFFS; i++) {
        const Puff *p = &s_puff[i];
        if (p->life <= 0) continue;
        add_prim(PR_PUFF, p->y >> 5, (p->x >> 5) - cam_x, ((p->y - p->z) >> 5) - cam_y, 0, 0, p->life);
    }
}

void chains_draw_before(uint16_t *buffer, int depth) {
    for (int i = 0; i < s_nprim; i++) {
        if (s_prim[i].done) continue;
        if (s_prim[i].depth < depth) { draw_prim(buffer, &s_prim[i]); s_prim[i].done = 1; }
    }
}

void chains_end(uint16_t *buffer) {
    for (int i = 0; i < s_nprim; i++)
        if (!s_prim[i].done) draw_prim(buffer, &s_prim[i]);
    s_nprim = 0;
}

// Shadow of the lifted stretches: the floor under them, darkened a quarter.
static inline void shade(uint16_t *buffer, int sx, int sy, int cam_x, int cam_y) {
    if ((unsigned)sx >= SCREEN_W || (unsigned)sy >= SCREEN_H) return;
    const int wx = sx + cam_x, wy = sy + cam_y;
    if (world_pixel_hidden(wx, wy, wy)) return;
    const uint16_t px = buffer[(sy << 8) + sx];
    const uint16_t under = px ? px : world_floor_color_at(wx, wy);
    buffer[(sy << 8) + sx] = (uint16_t)((under - ((under >> 2) & 0x1CE7)) | BIT(15));
    dirty_row(sy, sx, sx + 1);
}

static inline void glow(uint16_t *buffer, int sx, int sy, uint16_t col, int cam_x, int cam_y) {
    if ((unsigned)sx >= SCREEN_W || (unsigned)sy >= SCREEN_H) return;
    if (world_pixel_hidden(sx + cam_x, sy + cam_y, sy + cam_y)) return;
    buffer[(sy << 8) + sx] = col;
    dirty_row(sy, sx, sx + 1);
}

void chains_render_floor(uint16_t *buffer, int cam_x, int cam_y) {
    for (int q = 0; q < LEV_MAX; q++) {
        const Chain *c = &s_ch[q];
        if (c->slot <= 0) continue;
        for (int i = 0; i < N_NODES; i++) {                          // embers on the floor, dim, fading with the heat
            if (c->heat[i] <= 0) continue;
            const int gx = (c->X[i] >> 5) - cam_x, gy = (c->Y[i] >> 6) - cam_y;
            const uint16_t col = c->heat[i] > 22 ? k_heat[1] : k_heat[0];
            glow(buffer, gx, gy + 1, col, cam_x, cam_y);
            if (c->heat[i] > 10) glow(buffer, gx + 1, gy + 1, k_heat[0], cam_x, cam_y);
        }
        for (int k = 0; k < N_NODES - 1; k++) {
            if (c->Z[k] + c->Z[k + 1] < 4 * U) continue;             // on the floor: no gap to shade
            int x = (c->X[k] >> 5) - cam_x, y = (c->Y[k] >> 6) - cam_y;
            const int x1 = (c->X[k + 1] >> 5) - cam_x, y1 = (c->Y[k + 1] >> 6) - cam_y;
            if ((x < -8 && x1 < -8) || (x > SCREEN_W + 8 && x1 > SCREEN_W + 8)) continue;
            const int dx = x1 > x ? x1 - x : x - x1, dy = y1 > y ? y1 - y : y - y1;
            const int sx = x1 > x ? 1 : -1, sy = y1 > y ? 1 : -1;
            int err = dx - dy, n = 0;
            for (;;) {
                shade(buffer, x, y, cam_x, cam_y);
                if (x == x1 && y == y1) break;
                const int e2 = 2 * err;
                if (e2 > -dy) { err -= dy; x += sx; }
                if (e2 < dx) { err += dx; y += sy; }
                n++;
                (void)n;
            }
        }
    }
}


// Read-only: the taut stretch of chain k (0..LEV_MAX-1), for the Cadena de penitente aura (lev_auras.c). 1 if that chain exists and is
// pulled tight; the ends in world px (x, y; y = the ground row, not doubled) and their heights above the floor (px).
int chains_taut_segment(int k, int *x0, int *y0, int *x1, int *y1, int *z0, int *z1) {
    if ((unsigned)k >= LEV_MAX) return 0;
    const Chain *c = &s_ch[k];
    if (c->slot <= 0 || !c->taut) return 0;
    *x0 = c->X[0] >> 5;            *y0 = c->Y[0] >> 6;
    *x1 = c->X[N_NODES - 1] >> 5;  *y1 = c->Y[N_NODES - 1] >> 6;
    *z0 = c->Z[0] >> 5;            *z1 = c->Z[N_NODES - 1] >> 5;
    return 1;
}
