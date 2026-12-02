#include "glifo.h"
#include "glifo_rune_data.h"
#include "groundfx.h"
#include "collision.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "allies.h"
#include "punch.h"
#include "sfx.h"
#include "room_pool.h"
#include "upgrades.h"
#include <nds/arm9/math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

// Glifo look and arc (DESIGN.md 4-6). Colours are BGR555 without the alpha bit (put adds it).
// Desaturated palette, same values as FX_SH_* in weapons.c (tests/test_guardrails.py watches this file).
#define GL_IVORY   RGB15(29, 25, 19)
#define GL_GOLD    RGB15(27, 20, 11)
#define GL_AMBER   RGB15(24, 15, 7)
#define GL_EMBER   RGB15(20, 9, 5)
#define GL_DEEP    RGB15(9, 3, 3)
#define GL_ASH_B   RGB15(10, 9, 8)
#define GL_ASH_C   RGB15(6, 5, 5)
#define GL_SMOKE_M RGB15(18, 16, 14)
// Silenced glyph: the light turns to the enemy green ramp (bone-phosphor, verdigris, moss, smoke), same values as the bell rings.
#define GL_SL_BONE  RGB15(23, 26, 19)
#define GL_SL_VERD  RGB15(14, 21, 15)
#define GL_SL_MOSS  RGB15(9, 14, 10)
#define GL_SL_SMOKE RGB15(7, 9, 8)

// Aim preview colours: the overlay layer has no floor to read, so the faint mix is baked: ~3/8 ivory over the mean floor tone
// (90, 86, 78) of the cathedral = (143, 129, 106) -> RGB15(18, 16, 13); the branch pixels a step dimmer, like in the seal.
#define GL_PV_LINE RGB15(18, 16, 13)
#define GL_PV_DIM  RGB15(16, 14, 11)

#define GLIFO_FLASH_FRAMES 12   // [TUNABLE-PLACEHOLDER] detonation flash before the crack closes
#define GLIFO_TONGUES 6         // Zarza: flame tongues alive at once
#define GLIFO_TONGUE_PERIOD 20  // Zarza: frames of one tongue
#define GLIFO_SIL_FRAMES 24     // silencing: green sweep 0..10, extinction sweep 4..14, motes and ash until 24
#define GLIFO_BASE_R 40         // ground radius the baked rune was made for

// The hero's prayer (DESIGN.md 6): the clip is nitrofiles/punch/pray_d<dir>.bin (same format as the punch clips). The
// seal appears at the touched point on the frame the hands close.
#define GLIFO_PRAY_FRAMES 8     // frames of the clip (corazon_pray)
#define GLIFO_PRAY_TICKS 4      // [TUNABLE-PLACEHOLDER] game frames per clip frame: the hands close at tick 5*4 = 20 (0,33 s)
#define GLIFO_PRAY_CLOSE 5      // clip frame in which the hands close (tools/characters/build_corazon.py PRAY_CLOSE_FRAME)
#define GLIFO_PRAY_BIN_BYTES 8192   // the largest pray_d<dir>.bin is 8092 B; a longer one would fail pray_check and the seal would appear without the clip

typedef struct {
    int active;
    int cx, cy;             // centre (world px)
    int radius;             // ground radius (Radio line applied)
    int sc;                 // radius / base radius, 8.8: scales the baked rune
    int t;                  // frames since the cycle began
    int t_open, t_det, t_end;   // apertura ends, detonation, cycle ends
    int tick;               // frames until the next Zarza layer
    uint8_t aura;           // GLIFO_AURA_* bits
    uint8_t redil_pct;      // Redil: strength of the pull, % of ARPG_GLIFO_REDIL_SPEED (read once at cast)
    uint8_t reopen;         // Doble Sello: reopens once, free, when this cycle ends
    uint8_t seed;
    uint8_t det_sound;          // 0 = the detonation sound has not played, 2 = it plays on the next frame, 1 = it played (Doble Sello: once per glifo)
    int xh;                     // half-width (px) of the rows the rune can touch
    int npx;                    // pixels of this zone's scaled mask (s_px[zone])
    int sil_t;                  // silencing: frames since it began (-1 = not silenced)
    int sil_ux, sil_uy;         // silencing: unit ground vector (8.8) from the centre toward the wave
    int sil_p;                  // silencing: opening progress frozen at the moment it began (255 = fully open)
} GlifoZone;   // scenarios read active/aura at fixed offsets (tools/glifo_rune/gen_scenarios.py): new fields go last

static GlifoZone s_zones[ARPG_GLIFO_MAX];
static uint8_t s_baked[ARPG_GLIFO_MAX];     // the zone's pixels carry their baked floor test (zone_bake_step); 0 after glifo_shift_y
static int s_bake_n[ARPG_GLIFO_MAX];        // how many of them, from the first (opening order)
static int16_t s_box[ARPG_GLIFO_MAX][4];    // box (dx0, dx1, dy0, dy1, inclusive) of every crack pixel that can be painted, relative to the centre
// Prayer in progress.
static int s_pray_active = 0, s_pray_frame = 0, s_pray_t = 0, s_pray_dir = 0;
static int s_pray_tx = 0, s_pray_ty = 0;                 // where the seal will appear (world px)
// Two clip buffers: one is the program's own (the console has only 4 MB of RAM, and the room pool lends the other one for free), the other comes from the
// room pool (glifo_pool_attach, loading screen) and is gone when the pool is emptied. s_pray_buf is the clip being shown, s_pre_buf the one read ahead
// (see pray_prefetch); the two swap, so either may be the pool's. Without the pool buffer (s_pre_buf NULL) there is no read-ahead: every clip is read
// at once into s_pray_buf, as it always was.
static uint8_t s_pray_mem[GLIFO_PRAY_BIN_BYTES] __attribute__((aligned(4)));
static uint8_t *s_pray_pool;                     // the pool's buffer (NULL = none); valid while s_pray_epoch == room_pool_epoch()
static uint32_t s_pray_epoch;
static uint8_t *s_pray_buf = s_pray_mem;         // the clip being shown
static uint8_t *s_pre_buf = NULL;                // the clip read ahead
static int s_pray_loaded_dir = -1;
static int s_pre_dir = -1;                       // direction held complete in s_pre_buf (-1 = none)
static int s_aiming = 0;
static int s_aim_x = 0, s_aim_y = 0;     // clamped target while the stylus aims (world px)
static uint8_t s_next_aura = 0;

static int glifo_count(void) {
    int n = 0;
    for (int i = 0; i < ARPG_GLIFO_MAX; i++)
        if (s_zones[i].active) n++;
    return n + (s_pray_active ? 1 : 0);
}

// Ground metric: a point is inside a circle of ground radius r around (cx, cy).
static int ground_inside(int dx, int dy, int r) {
    return dx * dx + GROUND_DY2(dy) <= r * r;
}

static inline int scl(int v, int sc) { return (v * sc + (v < 0 ? -128 : 128)) / 256; }

static int throw_cost(void) {
    int c = ARPG_GLIFO_COST * (100 - arpg_inv_glifo_line(ARPG_LINE_COST)) / 100;
    return c < ARPG_GLIFO_COST_MIN ? ARPG_GLIFO_COST_MIN : c;
}

static int pray_check(const uint8_t *buf, size_t n) {
    if (n < sizeof(PunchBinHeader)) return 0;
    const PunchBinHeader *h = (const PunchBinHeader *)buf;
    return h->magic == PUNCH_BIN_MAGIC && sizeof(PunchBinHeader) + h->pix_bytes + h->runs_bytes <= n;
}

// Read-ahead of the clip of the hero's facing. Reading a 8 KB clip from the card takes several ms on the DS, so releasing the stylus
// (or turning while praying) used to stall that frame. The clip is read into the spare buffer, a chunk per frame, and a later
// pray_load_bin of that direction only swaps the two buffers; any other direction is still read at once, as before. With the stylus down
// the hero faces the touched point, so the read starts at once and takes 2 KB a frame (opening + 4 frames); otherwise it waits until the
// facing has held PF_STEADY frames and takes 1 KB a frame.
#define PF_CHUNK 1024
#define PF_CHUNK_AIM 2048
#define PF_STEADY 3
static int s_input_seen;                         // glifo_input ran since the last glifo_update
static FILE *s_pf_file;
static int s_pf_dir = -1, s_pf_n, s_pf_seen = -1, s_pf_steady, s_pf_fail = -1;

static void pray_pf_abort(void) {
    if (s_pf_file) { fclose(s_pf_file); s_pf_file = NULL; }
    s_pf_dir = -1;
}

// The pool was emptied (a new room): its buffer is gone, with the clip in it if that was the one on show.
static void pray_pool_check(void) {
    if (!s_pray_pool || s_pray_epoch == room_pool_epoch()) return;
    pray_pf_abort();
    if (s_pray_buf == s_pray_pool) s_pray_loaded_dir = -1;
    s_pray_buf = s_pray_mem;
    s_pre_buf = NULL;
    s_pre_dir = -1;
    s_pray_pool = NULL;
}

void glifo_pool_attach(void) {
    pray_pool_check();
    if (s_pray_pool) return;
    s_pray_pool = (uint8_t *)room_pool_alloc_spare(GLIFO_PRAY_BIN_BYTES);
    if (!s_pray_pool) return;
    s_pray_epoch = room_pool_epoch();
    s_pre_buf = s_pray_pool;                     // (s_pray_buf is the program's own buffer here)
    s_pre_dir = -1;
}

static void pray_prefetch(int want, int aiming) {
    pray_pool_check();
    if (!s_pre_buf) return;                      // no spare buffer: no read-ahead
    if (want != s_pf_seen) { s_pf_seen = want; s_pf_steady = 0; }
    else if (s_pf_steady < 255) s_pf_steady++;
    if (want == s_pray_loaded_dir || want == s_pre_dir || want == s_pf_fail) { pray_pf_abort(); return; }
    if (s_pf_file && s_pf_dir != want) pray_pf_abort();
    if (!s_pf_file) {
        if (!aiming && s_pf_steady < PF_STEADY) return;
        char path[40];
        snprintf(path, sizeof(path), "nitro:/punch/pray_d%d.bin", want);
        s_pf_file = fopen(path, "rb");
        if (!s_pf_file) { s_pf_fail = want; return; }
        s_pf_dir = want;
        s_pf_n = 0;
        s_pre_dir = -1;                          // the spare buffer is being overwritten
        return;                                  // opening the file is this frame's share
    }
    size_t ask = aiming ? PF_CHUNK_AIM : PF_CHUNK;
    if (s_pf_n + (int)ask > GLIFO_PRAY_BIN_BYTES) ask = (size_t)(GLIFO_PRAY_BIN_BYTES - s_pf_n);
    const size_t n = fread(s_pre_buf + s_pf_n, 1, ask, s_pf_file);
    s_pf_n += (int)n;
    if (n < ask || s_pf_n >= GLIFO_PRAY_BIN_BYTES) {          // end of the file: the clip is complete
        const int ok = pray_check(s_pre_buf, (size_t)s_pf_n);
        pray_pf_abort();
        if (ok) s_pre_dir = want; else s_pf_fail = want;
    }
}

static int pray_load_bin(int dir) {   // recursive once (tail read -> swap)
    pray_pool_check();
    if (s_pray_loaded_dir == dir) return 1;
    if (s_pre_dir == dir) {                      // read ahead: swap, the clip on show stays valid in the spare buffer
        uint8_t *t = s_pray_buf;
        s_pray_buf = s_pre_buf;
        s_pre_buf = t;
        s_pre_dir = s_pray_loaded_dir;
        s_pray_loaded_dir = dir;
        return 1;
    }
    if (s_pf_file && s_pf_dir == dir) {          // the read-ahead of this very clip is under way: read only what is missing, then swap
        const size_t n = fread(s_pre_buf + s_pf_n, 1, (size_t)(GLIFO_PRAY_BIN_BYTES - s_pf_n), s_pf_file);
        const int total = s_pf_n + (int)n;
        pray_pf_abort();
        if (pray_check(s_pre_buf, (size_t)total)) {
            s_pre_dir = dir;
            return pray_load_bin(dir);           // now complete in the spare buffer: swap
        }
        s_pf_fail = dir;
        return 0;                                // a bad clip: do not read it over the one on show
    }
    pray_pf_abort();
    char path[40];
    snprintf(path, sizeof(path), "nitro:/punch/pray_d%d.bin", dir);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(s_pray_buf, 1, GLIFO_PRAY_BIN_BYTES, f);
    fclose(f);
    s_pray_loaded_dir = -1;
    if (!pray_check(s_pray_buf, n)) return 0;
    s_pray_loaded_dir = dir;
    return 1;
}

void glifo_reset(void) {
    for (int i = 0; i < ARPG_GLIFO_MAX; i++) { s_zones[i].active = 0; s_zones[i].sil_t = -1; }
    s_aiming = 0;
    s_pray_active = 0;
    pray_pf_abort();
    s_pf_fail = -1;
    enemy_sentence_clear();
}

void glifo_cancel_aim(void) { s_aiming = 0; pray_pf_abort(); }

// The read-ahead holds a file open between frames: whoever stops the simulation (pause, menus) or stops calling glifo_input (remate,
// death, spell change) must not leave it open. Menus call this every frame they are open; glifo_update calls it when no glifo_input came.
void glifo_release_io(void) { pray_pf_abort(); }

void glifo_shift_y(int dy_px) {
    for (int i = 0; i < ARPG_GLIFO_MAX; i++)
        if (s_zones[i].active) { s_zones[i].cy += dy_px; s_baked[i] = 0; }
    if (s_aiming) s_aim_y += dy_px;
    if (s_pray_active) s_pray_ty += dy_px;
}

int glifo_busy(void) { return s_pray_active; }

int glifo_input(PlayerState *player, int touch_down, int touch_pressed, int touch_x, int touch_y, fixed hero_x, fixed hero_y, int hero_dir) {
    (void)hero_x; (void)hero_y;
    (void)touch_pressed;
    pray_pool_check();                                    // the pool may have been emptied without glifo_reset (any reload): the clip on show may be gone
    s_input_seen = 1;
    // No read-ahead while praying (a facing change is answered by pray_load_bin at once) nor on the release frame (pray_load_bin finishes
    // the read under way instead of the two reading the same clip).
    if (!s_pray_active && (touch_down || !s_aiming)) pray_prefetch(hero_dir & 7, touch_down);
    if (s_pray_active) {                                  // praying: the hero walks freely and the clip follows his facing
        s_aiming = 0;
        const int d = hero_dir & 7;
        if (d != s_pray_dir && pray_load_bin(d)) s_pray_dir = d;
        return 0;
    }

    if (touch_down) {
        // Target = exactly the touched world point (no range limit).
        s_aim_x = touch_x;
        s_aim_y = touch_y;
        s_aiming = 1;
        return 1;
    }

    if (!s_aiming) return 0;
    s_aiming = 0;

    // Solo suelo: on a wall, pillar or obstacle nothing happens (no prayer, no mana).
    if (!ground_point_is_free(s_aim_x, s_aim_y)) return 0;

    // Release: the hero prays if there is mana and a free slot; the mana is paid now (the prayer is a commitment).
    const int cost = throw_cost();
    if (player->mana < cost || glifo_count() >= ARPG_GLIFO_MAX) return 0;
    player->mana -= cost;
    s_pray_tx = s_aim_x;
    s_pray_ty = s_aim_y;
    s_pray_dir = hero_dir & 7;
    s_pray_frame = 0;
    s_pray_t = 0;
    s_pray_active = 1;
    if (!pray_load_bin(s_pray_dir)) s_pray_frame = GLIFO_PRAY_CLOSE;   // no clip (should not happen): the seal appears at once
    return 1;
}

const uint16_t *glifo_pray_pixels(void) {
    pray_pool_check();
    if (!s_pray_active || s_pray_loaded_dir != s_pray_dir) return NULL;
    const PunchBinHeader *h = (const PunchBinHeader *)s_pray_buf;
    return (const uint16_t *)(s_pray_buf + sizeof(PunchBinHeader)) + h->pix_off[s_pray_frame];
}

const uint16_t *glifo_pray_runs(void) {
    pray_pool_check();
    if (!s_pray_active || s_pray_loaded_dir != s_pray_dir) return NULL;
    const PunchBinHeader *h = (const PunchBinHeader *)s_pray_buf;
    return (const uint16_t *)(s_pray_buf + sizeof(PunchBinHeader) + h->pix_bytes) + h->run_off[s_pray_frame];
}

const uint8_t *glifo_pray_bounds(void) {
    pray_pool_check();
    if (!s_pray_active || s_pray_loaded_dir != s_pray_dir) return NULL;
    return ((const PunchBinHeader *)s_pray_buf)->bounds[s_pray_frame];
}

int glifo_pray_dir(void) { return s_pray_dir; }
int glifo_pray_frame(void) { return s_pray_frame; }
int glifo_pray_anchor(void) { return g_pray_ground_anchor[s_pray_dir]; }

// ---------------------------------------------------------------------------------------------------------------
// Simulation
// ---------------------------------------------------------------------------------------------------------------

// Cycle timings: the Espera line shortens apertura + espera (never below ARPG_GLIFO_WAIT_MIN_PCT).
static void zone_start(GlifoZone *z) {
    int k = 100 - arpg_inv_glifo_line(ARPG_LINE_WAIT);
    if (k < ARPG_GLIFO_WAIT_MIN_PCT) k = ARPG_GLIFO_WAIT_MIN_PCT;
    int open = ARPG_GLIFO_OPEN_FRAMES * k / 100;
    int wait = ARPG_GLIFO_WAIT_FRAMES * k / 100;
    if (open < 1) open = 1;
    if (wait < 1) wait = 1;
    z->t = 0;
    z->t_open = open;
    z->t_det = open + wait;
    z->t_end = z->t_det + GLIFO_FLASH_FRAMES + ARPG_GLIFO_CLOSE_FRAMES;
    z->tick = 0;
}

static int enemy_in_zone(const Enemy *en, int e, const GlifoZone *z) {
    if (g_enemy_ally[e] || !en->active || en->hp <= 0 || enemy_is_leonor(en)) return 0;   // Sor Leonor (Huida) is out of every zone: no Redil pull, no Zarza fire, no Juicio
    return ground_inside(TO_INT(en->x) - z->cx, TO_INT(en->y) - z->cy, z->radius);
}

// Redil: a fixed pull toward the centre, added to the enemy's own movement, that never overshoots the centre and
// respects the walls (slides X, then Y).
static void redil_pull(Enemy *en, const GlifoZone *z) {
    switch (en->state) {
    case ENEMY_STATE_EMERGE: case ENEMY_STATE_REMATE: case ENEMY_STATE_SUSPENDED:
    case ENEMY_STATE_DEAD: case ENEMY_STATE_DORMANT:
        return;
    default: break;
    }
    const int dxf = TO_FIXED(z->cx) - en->x;
    const int dyf = TO_FIXED(z->cy) - en->y;
    const int dist = (int)sqrt32((unsigned)(dxf * dxf + 4 * dyf * dyf));   // ground distance, 8.8
    int vx, vy;
    const int spd = ARPG_GLIFO_REDIL_SPEED * (z->redil_pct ? z->redil_pct : 100) / 100;   // never overshoots: it snaps to the centre when closer than one step
    if (dist <= spd) {
        vx = dxf;
        vy = dyf;
    } else {
        vx = div32(dxf * spd, dist);
        vy = div32(dyf * spd, dist);
    }
    if (vx) sweep_position(&en->x, &en->y, vx, 0);
    if (vy) sweep_position(&en->x, &en->y, 0, vy);
}

static void zone_detonate(GlifoZone *z, Enemy *enemies, int max_enemies) {
    const int dmg = upgrades_glifo_damage(ARPG_GLIFO_DAMAGE * (100 + arpg_inv_glifo_line(ARPG_LINE_DAMAGE)) / 100);   // Llaga Abierta: "a todo"
    const int juicio = arpg_inv_has_mechanic(ARPG_MECH_JUICIO) ? arpg_inv_mechanic_value(ARPG_MECH_JUICIO) : 0;   // reel threshold of the sentence, %
    for (int e = 0; e < max_enemies; e++) {
        Enemy *en = &enemies[e];
        if (!enemy_in_zone(en, e, z)) continue;
        if (juicio) enemy_sentence(en, juicio);         // before the hit: the same blow already reels at the sentence's threshold
        if (z->aura & GLIFO_AURA_ZARZA) burn_ignite(en);   // before the hit: Martirio sees the fire
        enemy_hit(en, dmg, 0, 0);
    }
}

// Mask scaled to the zone's real radius (computed once when the seal appears). The baked rune is a list of 1 px
// crack pixels for radius 40; scaled by sc (8.8, 1.0..2.0) each pixel covers a w x h footprint of destination pixels.
// Drawing the footprint's centre alone would leave holes, so the pixel gets an L: its row across the footprint and its
// column. That keeps the crack 1 px thin and continuous (its length grows with the radius, its width does not).
// Extra pixels inherit the opening order and the closing order, brightness and branch bit of their source pixel.
#define GL_PX_MAX 2400          // 788 source pixels x up to 3 (centre + two arms); duplicates are removed
#define GL_EX 96                // dedupe bitmap: dx in [-96, 96), dy in [-64, 64)
#define GL_EY 64
#define PV_ZONE ARPG_GLIFO_MAX       // scratch slot of s_px / s_floor for the aim preview
#define ROWS 128                // rows kept in the occlusion cache (dy + 64): the rune reaches 42 px at radius 80 plus flames
#define ROW_OFF 64
// The floor test of a crack pixel (and of its stone chip pixels) never changes after the seal appears, so it is decided once, in
// the pixel's flags: GL_OK_C = the pixel itself is on walkable floor, GL_OK_S1 / GL_OK_S2 = the chip pixels (dx + 1, dy) / (dx, dy - 1).
// glifo_shift_y moves the centre without moving the floor mask: from then on the zone is drawn the long way (s_baked = 0).
#define GL_OK_C  32
#define GL_OK_S1 64
#define GL_OK_S2 128
static GlifoPx s_px[ARPG_GLIFO_MAX + 1][GL_PX_MAX];
// Aim preview state (preview_draw): s_px[PV_ZONE] holds the scaled mask of (s_pv_sc, s_pv_aura); zone_spawn reuses it when it matches.
static int s_pv_valid = 0, s_pv_cellx, s_pv_celly, s_pv_sc = -1, s_pv_aura = -1, s_pv_ex, s_pv_ey;
static GlifoZone s_pv;
// Floor mask of each zone (the rune is only drawn on walkable floor): one byte per 4 px collision cell, filled
// once when the seal appears. Cells cover dx in [-96, 96] and dy in [-64, 64) around the centre.
#define FL_W 50
#define FL_H 34
static uint8_t s_floor[ARPG_GLIFO_MAX + 1][FL_W * FL_H];
static int s_fl_bx[ARPG_GLIFO_MAX + 1], s_fl_by[ARPG_GLIFO_MAX + 1];
static const uint8_t *r_floor;
static int r_flx, r_fly;
// Everything the zone can paint lies in this box (px from the centre), tabulated for every radius the game can give (40..80; the rune,
// the whirl, the motes, the tongues, the ring and the silenced jumps were measured on the baked tables at each radius): |dx| <= xh,
// -(5 r / 8 + 10) <= dy <= r / 2 + 6. The 4 px floor cells outside it are never read (put_rel, px_floor_ok), so they are not queried.
// A radius outside 40..80 keeps the whole window. glifo_shift_y moves the centre by 768 px = 192 cells, far beyond the 34 rows of the
// window, so after a shift every lookup is outside it either way.
static void zone_build_floor(int zi, const GlifoZone *z) {
    const int bx = (z->cx - 96) >> 2, by = (z->cy - 64) >> 2;
    s_fl_bx[zi] = bx; s_fl_by[zi] = by;
    int i0 = 0, i1 = FL_W - 1, j0 = 0, j1 = FL_H - 1;
    const int r = z->radius;
    if (r >= 40 && r <= 80 && z->xh <= 96) {
        i0 = ((z->cx - z->xh) >> 2) - bx;
        i1 = ((z->cx + z->xh) >> 2) - bx;
        j0 = ((z->cy - (r * 5 / 8 + 10)) >> 2) - by;
        j1 = ((z->cy + r / 2 + 6) >> 2) - by;
        if (i0 < 0) i0 = 0;
        if (i1 > FL_W - 1) i1 = FL_W - 1;
        if (j0 < 0) j0 = 0;
        if (j1 > FL_H - 1) j1 = FL_H - 1;
    }
    memset(s_floor[zi], 0, sizeof(s_floor[zi]));
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++)
            s_floor[zi][j * FL_W + i] = (uint8_t)ground_point_is_free((bx + i) * 4 + 2, (by + j) * 4 + 2);
}
static int px_floor_ok(int zi, int cx, int cy, int dx, int dy) {   // same test as put_rel (row range, then the floor cell)
    if ((unsigned)(dy + ROW_OFF) >= ROWS) return 0;
    const unsigned fi = (unsigned)(((cx + dx) >> 2) - s_fl_bx[zi]), fj = (unsigned)(((cy + dy) >> 2) - s_fl_by[zi]);
    return fi < FL_W && fj < FL_H && s_floor[zi][fj * FL_W + fi];
}
// The bake is spread over the first frames of the zone (BAKE_CHUNK pixels a frame, in opening order): s_bake_n pixels carry their flags and
// s_box covers them. draw_zone takes the baked road only while its loop stops before the first unbaked pixel (the opening reveals the mask in
// order, so the bake stays ahead of it); otherwise it draws the long way, which gives the same pixels.
#define BAKE_CHUNK 160
static void zone_bake_start(int zi) {
    s_box[zi][0] = 1000; s_box[zi][1] = -1000; s_box[zi][2] = 1000; s_box[zi][3] = -1000;
    s_bake_n[zi] = 0;
    s_baked[zi] = 1;
}
static void zone_bake_step(int zi, const GlifoZone *z) {
    if (!s_baked[zi] || s_bake_n[zi] >= z->npx) return;
    GlifoPx *m = s_px[zi];
    int x0 = s_box[zi][0], x1 = s_box[zi][1], y0 = s_box[zi][2], y1 = s_box[zi][3];
#define BOX(px, py) do { if ((px) < x0) x0 = (px); if ((px) > x1) x1 = (px); if ((py) < y0) y0 = (py); if ((py) > y1) y1 = (py); } while (0)
    const int end = s_bake_n[zi] + BAKE_CHUNK < z->npx ? s_bake_n[zi] + BAKE_CHUNK : z->npx;
    for (int i = s_bake_n[zi]; i < end; i++) {
        uint8_t fl = (uint8_t)(m[i].flags & 31);
        const int dx = m[i].dx, dy = m[i].dy;
        if (px_floor_ok(zi, z->cx, z->cy, dx, dy)) { fl |= GL_OK_C; BOX(dx, dy); }
        if (fl & GLIFO_FL_SHARD) {
            if (px_floor_ok(zi, z->cx, z->cy, dx + 1, dy)) { fl |= GL_OK_S1; BOX(dx + 1, dy); }
            if (px_floor_ok(zi, z->cx, z->cy, dx, dy - 1)) { fl |= GL_OK_S2; BOX(dx, dy - 1); }
        }
        m[i].flags = fl;
    }
#undef BOX
    s_bake_n[zi] = end;
    s_box[zi][0] = (int16_t)x0; s_box[zi][1] = (int16_t)x1; s_box[zi][2] = (int16_t)y0; s_box[zi][3] = (int16_t)y1;
}
static uint8_t s_seen[(2 * GL_EX) * (2 * GL_EY) / 8];

static inline int fx(int v, int sc) { return ((2 * v - 1) * sc + 256) >> 9; }    // first destination column of cell v
static inline int seen_bit(int x, int y) {
    if ((unsigned)(x + GL_EX) >= (unsigned)(2 * GL_EX) || (unsigned)(y + GL_EY) >= (unsigned)(2 * GL_EY)) return -1;
    return (y + GL_EY) * (2 * GL_EX) + (x + GL_EX);
}
static int seen_test_set(int x, int y) {          // 1 if it was already set (or out of range); sets it otherwise
    const int b = seen_bit(x, y);
    if (b < 0) return 1;
    const uint8_t m = (uint8_t)(1u << (b & 7));
    if (s_seen[b >> 3] & m) return 1;
    s_seen[b >> 3] |= m;
    return 0;
}

static void zone_build_mask(int zi, GlifoZone *z) {
    const int redil = (z->aura & GLIFO_AURA_REDIL) != 0;
    const GlifoPx *src = redil ? g_glifo_twist : g_glifo_base;
    const int n = redil ? GLIFO_TWIST_N : GLIFO_BASE_N;
    const int sc = z->sc;
    GlifoPx *out = s_px[zi];
    int m = 0;
    if (sc == 256) {                               // identity scale: every footprint is its own pixel, no extra ones
        m = n < GL_PX_MAX ? n : GL_PX_MAX;
        memcpy(out, src, (size_t)m * sizeof(GlifoPx));
        z->npx = m;
        return;
    }
    memset(s_seen, 0, sizeof(s_seen));
    for (int i = 0; i < n; i++) (void)seen_test_set(scl(src[i].dx, sc), scl(src[i].dy, sc));   // the centres are never displaced
    for (int i = 0; i < n && m < GL_PX_MAX; i++) {
        const GlifoPx *q = &src[i];
        const int cx = scl(q->dx, sc), cy = scl(q->dy, sc);
        out[m++] = (GlifoPx){ (int8_t)cx, (int8_t)cy, q->order, q->close, q->flags };
        const int x0 = fx(q->dx, sc), x1 = fx(q->dx + 1, sc) - 1;
        const int y0 = fx(q->dy, sc), y1 = fx(q->dy + 1, sc) - 1;
        const uint8_t fl = (uint8_t)(q->flags & ~(GLIFO_FL_SHARD | GLIFO_FL_FLARE));
        for (int x = x0; x <= x1 && m < GL_PX_MAX; x++)
            if (x != cx && !seen_test_set(x, cy)) out[m++] = (GlifoPx){ (int8_t)x, (int8_t)cy, q->order, q->close, fl };
        for (int y = y0; y <= y1 && m < GL_PX_MAX; y++)
            if (y != cy && !seen_test_set(cx, y)) out[m++] = (GlifoPx){ (int8_t)cx, (int8_t)y, q->order, q->close, fl };
    }
    z->npx = m;
}

// The seal appears at the prayer's point with the auras equipped at that moment.
static void zone_spawn(int tx, int ty) {
    for (int zi = 0; zi < ARPG_GLIFO_MAX; zi++) {
        GlifoZone *z = &s_zones[zi];
        if (z->active) continue;
        z->active = 1;
        z->cx = tx;
        z->cy = ty;
        int r = ARPG_GLIFO_RADIUS * (100 + arpg_inv_glifo_line(ARPG_LINE_RADIUS)) / 100;
        if (r > ARPG_GLIFO_RADIUS_MAX) r = ARPG_GLIFO_RADIUS_MAX;
        z->radius = r;
        z->sc = r * 256 / GLIFO_BASE_R;
        z->xh = ((44 * z->sc) >> 8) + 3;
        z->aura = (uint8_t)((arpg_inv_has_mechanic(ARPG_MECH_REDIL) ? GLIFO_AURA_REDIL : 0) |
                            (arpg_inv_has_mechanic(ARPG_MECH_ZARZA) ? GLIFO_AURA_ZARZA : 0));
        z->redil_pct = (uint8_t)(arpg_inv_has_mechanic(ARPG_MECH_REDIL) ? arpg_inv_mechanic_value(ARPG_MECH_REDIL) : 0);
        z->reopen = (uint8_t)(arpg_inv_has_mechanic(ARPG_MECH_DOBLE_SELLO) ? 1 : 0);
        z->det_sound = 0;
        z->sil_t = -1;
        z->seed = (uint8_t)(s_next_aura++ * 37u + 11u);
        if (s_pv_sc == z->sc && s_pv_aura == (int)(z->aura & GLIFO_AURA_REDIL)) {   // the aim preview already scaled this very mask
            memcpy(s_px[zi], s_px[PV_ZONE], (size_t)s_pv.npx * sizeof(GlifoPx));
            z->npx = s_pv.npx;
        } else {
            zone_build_mask(zi, z);
        }
        zone_build_floor(zi, z);
        zone_bake_start(zi);
        zone_start(z);
        sfx_play(SND_GLIFO_CRACK, z->cx);
        break;
    }
}

void glifo_update(Enemy *enemies, int max_enemies) {
    if (!s_input_seen) pray_pf_abort();          // a simulated frame without glifo_input (dead, remate, other spell): no file stays open
    s_input_seen = 0;
    enemy_sentence_update(enemies, max_enemies);       // Juicio: the 10 s of every sentence run here
    // Prayer: the hands close on frame GLIFO_PRAY_CLOSE and the seal appears at the touched point.
    if (s_pray_active) {
        if (s_pray_t == 0 && s_pray_frame == GLIFO_PRAY_CLOSE) zone_spawn(s_pray_tx, s_pray_ty);
        if (++s_pray_t >= GLIFO_PRAY_TICKS) {
            s_pray_t = 0;
            if (++s_pray_frame >= GLIFO_PRAY_FRAMES) s_pray_active = 0;
        }
    }

    for (int i = 0; i < ARPG_GLIFO_MAX; i++) {
        GlifoZone *z = &s_zones[i];
        if (!z->active) continue;
        if (z->det_sound == 2) {                   // the detonation sound, one frame after the hits: two sounds started in one frame make the second wait for the first
            z->det_sound = 1;
            sfx_play(SND_GLIFO_DETONATE, z->cx);
        }
        if (z->sil_t >= 0) {                       // silenced: only the animation runs (no auras, no detonation)
            if (++z->sil_t >= GLIFO_SIL_FRAMES) z->active = 0;
            continue;
        }
        if (z->t > 0) zone_bake_step(i, z);        // the spawn frame itself does not bake; a silenced zone never finishes its bake (draw_zone then takes the long path, same pixels)
        const int t = z->t;
        if (t >= z->t_open && t < z->t_det) {
            if ((z->aura & GLIFO_AURA_REDIL) || (z->aura & GLIFO_AURA_ZARZA)) {
                const int zarza_tick = (z->aura & GLIFO_AURA_ZARZA) && z->tick <= 0;
                for (int e = 0; e < max_enemies; e++) {
                    Enemy *en = &enemies[e];
                    if (!enemy_in_zone(en, e, z)) continue;
                    if (zarza_tick) burn_ignite(en);
                    if (z->aura & GLIFO_AURA_REDIL) redil_pull(en, z);
                }
                if (zarza_tick) z->tick = ARPG_GLIFO_ZARZA_TICK;
                z->tick--;
            }
        } else if (t == z->t_det) {
            zone_detonate(z, enemies, max_enemies);
            if (!z->det_sound) z->det_sound = 2;   // once per glifo, even with Doble Sello; it sounds on the next frame (top of this loop)
        }
        if (++z->t >= z->t_end) {
            if (z->reopen) {            // Doble Sello: once, free, same spot and same auras
                z->reopen = 0;
                zone_start(z);
            } else {
                z->active = 0;
            }
        }
    }
}

int glifo_flee_dir(int x, int y, int margin, int side, int *ux, int *uy) {
    for (int i = 0; i < ARPG_GLIFO_MAX; i++) {
        const GlifoZone *z = &s_zones[i];
        if (!z->active || z->t >= z->t_det) continue;               // only until it detonates
        const int dx = x - z->cx, dy = y - z->cy;
        if (!ground_inside(dx, dy, z->radius + margin)) continue;
        if (z->t < ARPG_SMONJA_GLIFO_REACT) { *ux = 0; *uy = 0; return 2; }   // reaction delay: she is still
        int gx = dx, gy = 2 * dy;                                   // true ground vector
        int len = (int)sqrt32((unsigned)(gx * gx + gy * gy));
        if (len < 1) { gx = 256; gy = 0; len = 256; }
        const int ox = div32(gx * 256, len), oy = div32(gy * 256, len);   // unit, 256 = 1
        const int fx = (ox * 205 - side * oy * 154) >> 8;           // 0.8 outwards + 0.6 sideways (swerve)
        const int fy = (oy * 205 + side * ox * 154) >> 8;
        *ux = fx;
        *uy = fy / 2;                                               // back to world y
        return 1;
    }
    return 0;
}

int glifo_point_in_zone(int x, int y) {
    for (int i = 0; i < ARPG_GLIFO_MAX; i++) {
        const GlifoZone *z = &s_zones[i];
        if (z->active && z->sil_t < 0 && ground_inside(x - z->cx, y - z->cy, z->radius)) return 1;
    }
    return 0;
}

int glifo_zone_count(void) { return ARPG_GLIFO_MAX; }

int glifo_silenceable(int zone, int *cx, int *cy, int *radius) {
    if ((unsigned)zone >= ARPG_GLIFO_MAX) return 0;
    const GlifoZone *z = &s_zones[zone];
    if (!z->active || z->sil_t >= 0 || z->t >= z->t_det) return 0;     // a glyph that already detonates is left alone
    *cx = z->cx; *cy = z->cy; *radius = z->radius;
    return 1;
}

void glifo_silence(int zone, int from_x, int from_y) {
    int cx, cy, rad;
    if (!glifo_silenceable(zone, &cx, &cy, &rad)) return;
    GlifoZone *z = &s_zones[zone];
    const int dx = from_x - z->cx, dy2 = (from_y - z->cy) * 2;
    const int d = (int)sqrt32((unsigned)(dx * dx + dy2 * dy2));
    if (d > 0) { z->sil_ux = div32(dx * 256, d); z->sil_uy = div32(dy2 * 256, d); }
    else { z->sil_ux = 256; z->sil_uy = 0; }
    z->sil_p = z->t < z->t_open ? div32(z->t * 255, z->t_open) : 255;
    z->sil_t = 0;
    static uint8_t s_alt;
    sfx_play((s_alt++ & 1) ? SND_CFX_GLASS_B : SND_CFX_GLASS_A, z->cx);
}

// ---------------------------------------------------------------------------------------------------------------
// Render (DESIGN.md 6, variant A). Layers: [Redil: vortex under] -> crack (base or twisted mask) -> [Zarza tongues].
// ---------------------------------------------------------------------------------------------------------------

#ifndef GLEXP
#define GLEXP 0
#endif

static uint16_t *r_buf;
static int r_cx, r_cy, r_xh;     // r_xh: half-width queried for the occlusion of a row
static int r_bsx, r_bsy;                         // screen position of the rune centre (centre - camera)
static int8_t r_hid[ROWS];      // per row: -1 unknown, 0 clear, 1 a wall may hide something

static void put_rel(int dx, int dy, uint16_t col) {
    const int sy = r_bsy + dy, sx = r_bsx + dx;
    if ((unsigned)sy >= SCREEN_H || (unsigned)sx >= SCREEN_W) return;
    const int ri = dy + ROW_OFF;
    if ((unsigned)ri >= ROWS) return;
    const int wy = r_cy + dy, wx = r_cx + dx;
    {   // only on walkable floor (cell mask of the zone)
        const unsigned fi = (unsigned)((wx >> 2) - r_flx), fj = (unsigned)((wy >> 2) - r_fly);
        if (fi >= FL_W || fj >= FL_H || !r_floor[fj * FL_W + fi]) return;
    }
    int h = r_hid[ri];
    if (h < 0) {
        h = world_span_hidden(wy, r_cx - r_xh, r_cx + r_xh + 1, wy) ? 1 : 0;
        r_hid[ri] = (int8_t)h;
    }
    if (h && world_pixel_hidden(wx, wy, wy)) return;
    r_buf[sy * SCREEN_W + sx] = (uint16_t)(col | BIT(15));
}

static uint16_t core_color(int v) {
    return v >= 200 ? GL_IVORY : v >= 140 ? GL_GOLD : v >= 90 ? GL_AMBER : GL_EMBER;
}

static const uint8_t k_breath[16] = { 18, 25, 31, 35, 36, 35, 31, 25, 18, 11, 5, 1, 0, 1, 5, 11 };
static const int k_bright[3] = { 128, 256, 287 };     // brightness classes of the baked pixels

static uint32_t hash2(uint32_t a, uint32_t b) {
    uint32_t v = a * 73856093u ^ b * 19349663u;
    v = (v ^ (v >> 13)) * 1274126177u;
    return v ^ (v >> 16);
}

// A flame tongue rising from (dx, dy): gold at the foot, amber, ember at the tip, a wisp of smoke above.
static void draw_tongue(int dx, int dy, int h, int hot) {
    for (int i = 0; i < h; i++) {
        const uint16_t c = (i * 3 < h) ? (hot ? GL_IVORY : GL_GOLD) : (i * 3 < h * 2) ? GL_AMBER : GL_EMBER;
        put_rel(dx, dy - 1 - i, c);
    }
    if (h >= 3) put_rel(dx, dy - 1 - h, GL_SMOKE_M);
}

// The well and its arms scale with the rune: each baked pixel fills its whole footprint (nearest-neighbour upscale).
static void put_cell(int dx, int dy, int sc, uint16_t col) {
    if (sc == 256) { put_rel(dx, dy, col); return; }
    const int x0 = fx(dx, sc), x1 = fx(dx + 1, sc), y0 = fx(dy, sc), y1 = fx(dy + 1, sc);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) put_rel(x, y, col);
}

// Box of the baked well (every cell of the base and of the eight arm frames). At scale 1.0 a cell is one pixel at (dx, dy), so a screen
// the box does not reach has nothing to paint; scaled wells are not tested.
static int vortex_on_screen(int sc) {
    static int bx0, bx1, by0, by1, ready;
    if (sc != 256) return 1;
    if (!ready) {
        bx0 = by0 = 1000; bx1 = by1 = -1000;
#define VBOX(p) do { if ((p)->dx < bx0) bx0 = (p)->dx; if ((p)->dx > bx1) bx1 = (p)->dx; if ((p)->dy < by0) by0 = (p)->dy; if ((p)->dy > by1) by1 = (p)->dy; } while (0)
        for (int i = 0; i < GLIFO_VX_BASE_N; i++) VBOX(&g_glifo_vx_base[i]);
        for (int f = 0; f < GLIFO_VX_FRAMES; f++)
            for (int i = 0; i < GLIFO_VX_ARM_N; i++) VBOX(&g_glifo_vx_arm[f][i]);
#undef VBOX
        ready = 1;
    }
    return r_bsx + bx1 >= 0 && r_bsx + bx0 < SCREEN_W && r_bsy + by1 >= 0 && r_bsy + by0 < SCREEN_H;
}

// put_rel with the working values in registers, for a loop that makes many calls: the same tests in the same order; a row whose wall test is
// not known to be clear goes through put_rel itself (it computes and stores the wall test of the row).
#define PREL(ddx, ddy, ccol) do {         const int sy_ = bsy + (ddy), sx_ = bsx + (ddx), ri_ = (ddy) + ROW_OFF;         if ((unsigned)sy_ < SCREEN_H && (unsigned)sx_ < SCREEN_W && (unsigned)ri_ < ROWS) {             const unsigned fi_ = (unsigned)(((cx + (ddx)) >> 2) - flx), fj_ = (unsigned)(((cy + (ddy)) >> 2) - fly);             if (fi_ < FL_W && fj_ < FL_H && flmap[fj_ * FL_W + fi_]) {                 if (hid[ri_] == 0) buf[sy_ * SCREEN_W + sx_] = (uint16_t)((ccol) | BIT(15));                 else put_rel((ddx), (ddy), (ccol));             }         }     } while (0)

// The well at scale 1.0 (each baked cell is one pixel): draw_vortex below for the rest.
static __attribute__((noinline, target("arm"))) void draw_vortex_1(int T, int lim) {
    uint16_t *const buf = r_buf;
    const int bsx = r_bsx, bsy = r_bsy, cx = r_cx, cy = r_cy, flx = r_flx, fly = r_fly;
    const uint8_t *const flmap = r_floor;
    const int8_t *const hid = r_hid;
    const int fr = (T >> 1) & 7;
    for (int i = 0; i < GLIFO_VX_BASE_N; i++) {
        const GlifoVx *p = &g_glifo_vx_base[i];
        if (p->rr > lim) break;
        const int dx = p->dx, dy = p->dy;
        const uint16_t col = p->col == 0 ? GL_DEEP : p->col == 1 ? GL_ASH_C : GL_ASH_B;
        PREL(dx, dy, col);
    }
    for (int i = 0; i < GLIFO_VX_ARM_N; i++) {
        const GlifoVx *p = &g_glifo_vx_arm[fr][i];
        if (p->rr > lim || p->rr == 255) continue;
        const int dx = p->dx, dy = p->dy;
        const uint16_t col = p->col == 3 ? GL_IVORY : p->col == 4 ? GL_GOLD : GL_AMBER;
        PREL(dx, dy, col);
    }
}

static void draw_vortex(int T, const GlifoZone *z, int lim) {
    const int fr = (T >> 1) & 7;
    const int sc = z->sc;
    if (sc == 256) { draw_vortex_1(T, lim); return; }
    for (int i = 0; i < GLIFO_VX_BASE_N; i++) {
        const GlifoVx *p = &g_glifo_vx_base[i];
        if (p->rr > lim) break;
        put_cell(p->dx, p->dy, sc, p->col == 0 ? GL_DEEP : p->col == 1 ? GL_ASH_C : GL_ASH_B);
    }
    for (int i = 0; i < GLIFO_VX_ARM_N; i++) {
        const GlifoVx *p = &g_glifo_vx_arm[fr][i];
        if (p->rr > lim || p->rr == 255) continue;
        put_cell(p->dx, p->dy, sc, p->col == 3 ? GL_IVORY : p->col == 4 ? GL_GOLD : GL_AMBER);
    }
}

// The crack of a zone whose pixels carry their baked floor test (zone_bake_step): only the screen, the wall and the store remain per pixel.
// r_hid already holds the wall test of every on-screen row the crack can touch (draw_zone fills it first): clear = 1 when no row is hidden,
// so the loop has no wall check at all. A loop of its own keeps the working values in registers (the hot loop of the whole effect).
static inline __attribute__((always_inline)) void crack_loop(const GlifoPx *mask, int n, int p, int cprog, int edge,
                                                             const uint16_t *ctab, const uint16_t *etab, const int clear) {
    uint16_t *const buf = r_buf;
    const int bsx = r_bsx, bsy = r_bsy, cx = r_cx, cy = r_cy;
    const int8_t *const hid = r_hid;
#define CPUT(ddx, ddy, ccol) do {         const int sy_ = bsy + (ddy), sx_ = bsx + (ddx);         if ((unsigned)sy_ < SCREEN_H && (unsigned)sx_ < SCREEN_W && (clear || !hid[(ddy) + ROW_OFF] || !world_pixel_hidden(cx + (ddx), cy + (ddy), cy + (ddy))))             buf[sy_ * SCREEN_W + sx_] = (uint16_t)((ccol) | BIT(15));     } while (0)
    for (int i = 0; i < n; i++) {
        const GlifoPx *q = &mask[i];
        if (q->order > p) break;
        if (cprog >= 0 && q->close <= cprog) continue;           // closes outside-in
        const int fl = q->flags, dx = q->dx, dy = q->dy;
        if (fl & GLIFO_FL_SHARD) {                               // a raised stone chip beside the crack
            if (fl & GL_OK_S1) CPUT(dx + 1, dy, GL_ASH_C);
            if (fl & GL_OK_S2) CPUT(dx, dy - 1, GL_SMOKE_M);
        }
        if (fl & GL_OK_C) CPUT(dx, dy, (edge && q->order + 14 > p) ? etab[fl & 7] : ctab[fl & 7]);
    }
#undef CPUT
}
// The crack of a zone that lies wholly on screen over clear floor: no per-pixel test at all, the pixels go to base + offset.
static __attribute__((noinline, target("arm"))) void crack_fast(const GlifoPx *mask, int n, int p, int cprog, int edge,
                                                                const uint16_t *ctab, const uint16_t *etab, const int boff) {
    uint16_t *const buf = r_buf;                                 // boff = screen offset of the rune centre (an integer: the centre itself may lie off screen)
    for (int i = 0; i < n; i++) {
        const GlifoPx *q = &mask[i];
        if (q->order > p) break;
        if (cprog >= 0 && q->close <= cprog) continue;           // closes outside-in
        const int fl = q->flags, o = q->dy * SCREEN_W + q->dx;
        if (fl & GLIFO_FL_SHARD) {                               // a raised stone chip beside the crack
            if (fl & GL_OK_S1) buf[boff + o + 1] = (uint16_t)(GL_ASH_C | BIT(15));
            if (fl & GL_OK_S2) buf[boff + o - SCREEN_W] = (uint16_t)(GL_SMOKE_M | BIT(15));
        }
        if (fl & GL_OK_C) buf[boff + o] = (uint16_t)(((edge && q->order + 14 > p) ? etab[fl & 7] : ctab[fl & 7]) | BIT(15));
    }
}
static __attribute__((noinline, target("arm"))) void crack_clear(const GlifoPx *mask, int n, int p, int cprog, int edge, const uint16_t *ctab, const uint16_t *etab) {
    crack_loop(mask, n, p, cprog, edge, ctab, etab, 1);
}
static __attribute__((noinline, target("arm"))) void crack_walls(const GlifoPx *mask, int n, int p, int cprog, int edge, const uint16_t *ctab, const uint16_t *etab) {
    crack_loop(mask, n, p, cprog, edge, ctab, etab, 0);
}

static void draw_zone(const GlifoZone *z, int zi) {
    const int T = z->t;
    const int sc = z->sc;
    const int redil = (z->aura & GLIFO_AURA_REDIL) != 0;
    const GlifoPx *mask = s_px[zi];           // the rune already scaled to this zone's radius
    const int n = z->npx;
    const int phase_close = T >= z->t_det + GLIFO_FLASH_FRAMES;
    const int flash = T >= z->t_det && !phase_close;
    int p = 255, cprog = -1, f = 256;           // reveal progress, close progress, fade
    if (T < z->t_open) {
        p = div32(T * 255, z->t_open);
        f = 160 + ((p * 96) >> 8);
    } else if (T < z->t_det) {
        f = 220 + k_breath[(T >> 2) & 15];
    } else if (flash) {
        f = 300;
    } else {
        cprog = ((T - z->t_det - GLIFO_FLASH_FRAMES) * 17) >> 1;   // 0..255 over ARPG_GLIFO_CLOSE_FRAMES = 30
        if (cprog > 255) cprog = 255;
        f = 256 - (cprog >> 1);
    }

    // Layer 1 (Redil transformation): the light well under the whirl.
    if (redil && T >= z->t_open) {
        int lim = 255;
        if (T < z->t_open + 10) lim = (T - z->t_open + 1) * 26;
        if (phase_close) lim = 255 - cprog;
        if (lim > 0 && vortex_on_screen(sc)) draw_vortex(T, z, lim);
    }

    // Layer 0: the crack (sorted by opening order: stop at the first pixel not yet opened).
    if (s_baked[zi] && (s_bake_n[zi] >= n || mask[s_bake_n[zi]].order > p)) {
        // Same pixels and colours as the loop below, with the colour of each brightness / branch class worked out once per frame.
        // A screen the crack's box does not reach has nothing to paint.
        const int on_screen = r_bsx + s_box[zi][1] >= 0 && r_bsx + s_box[zi][0] < SCREEN_W && r_bsy + s_box[zi][3] >= 0 && r_bsy + s_box[zi][2] < SCREEN_H;
        uint16_t ctab[8], etab[8];
        const int edge = T < z->t_open;                          // the leading edge of the opening is bright
        for (int c = 0; on_screen && c < 8; c++) {
            int v = (k_bright[(c & 3) == 3 ? 2 : (c & 3)] * f) >> 8;
            int ve = 256;
            if (flash) v = ve = 300;
            if (c & GLIFO_FL_BRANCH) { v = (v * 3) >> 2; ve = (ve * 3) >> 2; }
            ctab[c] = core_color(v);
            etab[c] = core_color(ve);
        }
        if (on_screen) {
            // The wall test of each on-screen row of the crack's box, the one put_rel would make (same span, same depth).
            int clear = 1;
            for (int dy = s_box[zi][2] < -ROW_OFF ? -ROW_OFF : s_box[zi][2]; dy <= s_box[zi][3] && dy < ROWS - ROW_OFF; dy++) {
                if ((unsigned)(r_bsy + dy) >= SCREEN_H) continue;
                int h = r_hid[dy + ROW_OFF];
                if (h < 0) {
                    h = world_span_hidden(r_cy + dy, r_cx - r_xh, r_cx + r_xh + 1, r_cy + dy) ? 1 : 0;
                    r_hid[dy + ROW_OFF] = (int8_t)h;
                }
                if (h) clear = 0;
            }
            const int inside = r_bsx + s_box[zi][0] >= 0 && r_bsx + s_box[zi][1] < SCREEN_W && r_bsy + s_box[zi][2] >= 0 && r_bsy + s_box[zi][3] < SCREEN_H;
            if (clear && inside) crack_fast(mask, n, p, cprog, edge, ctab, etab, r_bsy * SCREEN_W + r_bsx);
            else if (clear) crack_clear(mask, n, p, cprog, edge, ctab, etab);
            else crack_walls(mask, n, p, cprog, edge, ctab, etab);
        }
    } else
    for (int i = 0; i < n; i++) {
        const GlifoPx *q = &mask[i];
        if (q->order > p) break;
        if (cprog >= 0 && q->close <= cprog) continue;          // closes outside-in
        int v = (k_bright[q->flags & 3] * f) >> 8;
        if (T < z->t_open && q->order + 14 > p) v = 256;         // the leading edge of the opening is bright
        if (flash) v = 300;
        if (q->flags & GLIFO_FL_BRANCH) v = (v * 3) >> 2;
        const int dx = q->dx, dy = q->dy;
        if (q->flags & GLIFO_FL_SHARD) {                         // a raised stone chip beside the crack
            put_rel(dx + 1, dy, GL_ASH_C);
            put_rel(dx, dy - 1, GL_SMOKE_M);
        }
        put_rel(dx, dy, core_color(v));
    }

    // Redil motes: sparks that spiral inward along the whirl during the wait.
    if (redil && T >= z->t_open && T < z->t_det) {
        for (int a = 0; a < 3; a++) {
            for (int m = 0; m < 2; m++) {
                int idx = ((T >> 1) + m * 12 + a * 5) % 24;
                put_rel(scl(g_glifo_spiral[a][idx][0], sc), scl(g_glifo_spiral[a][idx][1], sc), GL_GOLD);
                if (idx > 0)
                    put_rel(scl(g_glifo_spiral[a][idx - 1][0], sc), scl(g_glifo_spiral[a][idx - 1][1], sc), GL_AMBER);
            }
        }
    }

    // Layer 2 (Zarza, additive over the active mask): tongues born on the crack, and a blaze along it on detonation.
    if (z->aura & GLIFO_AURA_ZARZA) {
        const int8_t (*emit)[2] = redil ? g_glifo_emit_twist : g_glifo_emit_base;
        if (T >= z->t_open && T < z->t_det) {
            for (int s = 0; s < GLIFO_TONGUES; s++) {
                const int tt = T + s * 3;
                const int cyc = tt / GLIFO_TONGUE_PERIOD;
                const int age = tt - cyc * GLIFO_TONGUE_PERIOD;
                const int pt = (int)(hash2((uint32_t)cyc * 8u + (uint32_t)s, z->seed) % GLIFO_EMIT_N);
                draw_tongue(scl(emit[pt][0], sc), scl(emit[pt][1], sc), g_glifo_flame_h[(age * 16) / GLIFO_TONGUE_PERIOD], 0);
            }
        } else if (flash) {
            const int age = T - z->t_det;
            const int h = g_glifo_flame_h[(age * 43) >> 5] + 2;
            for (int i = 0; i < n; i++) {
                const GlifoPx *q = &mask[i];
                if (q->flags & GLIFO_FL_FLARE) draw_tongue(q->dx, q->dy, h, 1);
            }
        }
    }

    // Detonation: a ring of light leaves the centre.
    if (flash) {
        const int age = T - z->t_det;
        const int rr = z->radius * (4 + age) / (4 + GLIFO_FLASH_FRAMES);
        const uint16_t rc = age < 6 ? GL_IVORY : GL_GOLD;
        // One-pixel ellipse (half-width rr, half-height rr/2), clipped to the floor by put_rel.
        for (int x = -rr; x <= rr; x++) {
            const int y = sqrt32(rr * rr - x * x) >> 1;
            put_rel(x, y, rc);
            if (y) put_rel(x, -y, rc);
        }
        for (int y = -(rr >> 1); y <= (rr >> 1); y++) {
            const int x = sqrt32(rr * rr - 4 * y * y);
            put_rel(x, y, rc);
            if (x) put_rel(-x, y, rc);
        }
    }
}

// Silenced glyph (Campanero de Animas). Stateless from the zone and sil_t. Each crack pixel has a "depth" q = distance from the side
// the wave enters; the light turns green when the green front (q < sil_t * L / 10) reaches it, the rune goes out when the second
// sweep does (4 frames later: it flickers first); a fifth of the pixels (and every stone chip) then jump as motes and fall as ash,
// the rest leave a dark ash speck that fades. No flash, no detonation.
static void draw_zone_silenced(const GlifoZone *z, int zi) {
    const int T = z->sil_t;
    const GlifoPx *mask = s_px[zi];
    const int n = z->npx;
    const int L = 2 * z->xh + 4;                        // sweep length (ground px)
    const int inv = (10 * 256) / L;                     // q -> frames, 8.8
    const int redil = (z->aura & GLIFO_AURA_REDIL) != 0;
    const int p = z->sil_p;
    if (redil && z->t >= z->t_open) {                   // the whirl under the rune fades with the first sweep
        const int lim = 255 - T * 26;
        if (lim > 0) draw_vortex(z->t, z, lim);
    }
    for (int i = 0; i < n; i++) {
        const GlifoPx *q = &mask[i];
        if (q->order > p) break;
        const int dx = q->dx, dy = q->dy;
        const int proj = (dx * z->sil_ux + dy * 2 * z->sil_uy) >> 8;           // ground px toward the wave
        int qd = z->xh + 2 - proj;
        if (qd < 0) qd = 0;
        const int tg = (qd * inv) >> 8;                 // frame the green front reaches this pixel
        const int te = tg + 4;                          // frame it goes out
        const uint32_t h = hash2((uint32_t)i, z->seed);
        int v = (k_bright[q->flags & 3] * 256) >> 8;
        if (q->flags & GLIFO_FL_BRANCH) v = (v * 3) >> 2;
        if (T < tg) {                                   // still gold; the first frames flicker
            if (T < 3 && ((T + (int)(h >> 5)) & 1)) v = (v * 5) >> 3;
            put_rel(dx, dy, core_color(v));
        } else if (T < te) {                            // green
            const int ag = T - tg;
            if (ag >= 2 && T >= te - 2 && (((T + (int)(h >> 7)) & 1) == 0)) continue;   // flickers out
            put_rel(dx, dy, ag < 2 ? GL_SL_BONE : v >= 200 ? GL_SL_BONE : v >= 140 ? GL_SL_VERD : v >= 90 ? GL_SL_MOSS : GL_SL_SMOKE);
        } else {                                        // out: mote that jumps and falls, or an ash speck
            const int a = T - te;
            if ((h % 5u) == 0u || (q->flags & GLIFO_FL_SHARD)) {
                const int v0 = 2 + (int)((h >> 8) % 3u);                   // 2..4: jump height ~ v0 * v0 / 2
                const int drift = (int)((h >> 12) % 3u) - 1;
                const int land = 2 * v0;
                if (a < land) {
                    const int hgt = v0 * a - ((a * a) >> 1);
                    put_rel(dx + ((drift * a) >> 1), dy - hgt, a < 2 ? GL_SL_BONE : a < 5 ? GL_SL_VERD : GL_SL_MOSS);
                    if (a < 5) put_rel(dx + ((drift * (a - 1)) >> 1), dy - (hgt > 0 ? hgt - 1 : 0) + 1, GL_SL_SMOKE);   // trail of the jump
                } else if (a < 10) {
                    put_rel(dx + drift * v0, dy, a < 7 ? GL_ASH_B : GL_ASH_C);   // fell as ash
                }
            } else if (a < 5) {
                put_rel(dx, dy, a < 2 ? GL_ASH_B : GL_ASH_C);
            }
        }
    }
}

// Aim preview (DESIGN.md 7 Glifo): the whole rune, static and faint, at the touched point. The scaled mask is rebuilt only
// when the radius or the auras change (not while the stylus moves); the floor cells it touches are re-queried only when the
// aim point enters another 4 px cell (about 250 lookups, not the full window).

// The preview's pixels: put_rel of each one (PREL: the same tests with the working values in registers).
static __attribute__((noinline, target("arm"))) void preview_pixels(const GlifoPx *mask, int n) {
    uint16_t *const buf = r_buf;
    const int bsx = r_bsx, bsy = r_bsy, cx = r_cx, cy = r_cy, flx = r_flx, fly = r_fly;
    const uint8_t *const flmap = r_floor;
    const int8_t *const hid = r_hid;
    for (int i = 0; i < n; i++) {
        const GlifoPx *q = &mask[i];
        const int dx = q->dx, dy = q->dy;
        const uint16_t col = (q->flags & GLIFO_FL_BRANCH) ? GL_PV_DIM : GL_PV_LINE;
        PREL(dx, dy, col);
    }
}

static void preview_draw(int cam_x, int cam_y) {
    if (!ground_point_is_free(s_aim_x, s_aim_y)) return;
    int r = ARPG_GLIFO_RADIUS * (100 + arpg_inv_glifo_line(ARPG_LINE_RADIUS)) / 100;
    if (r > ARPG_GLIFO_RADIUS_MAX) r = ARPG_GLIFO_RADIUS_MAX;
    const int aura = (arpg_inv_has_mechanic(ARPG_MECH_REDIL) ? GLIFO_AURA_REDIL : 0);
    const int sc = r * 256 / GLIFO_BASE_R;
    if (sc != s_pv_sc || aura != s_pv_aura) {
        s_pv.sc = sc; s_pv.aura = (uint8_t)aura; s_pv.radius = r;
        zone_build_mask(PV_ZONE, &s_pv);
        s_pv.xh = ((44 * sc) >> 8) + 3;
        int ex = 0, ey = 0;
        for (int i = 0; i < s_pv.npx; i++) {
            const int ax = s_px[PV_ZONE][i].dx < 0 ? -s_px[PV_ZONE][i].dx : s_px[PV_ZONE][i].dx;
            const int ay = s_px[PV_ZONE][i].dy < 0 ? -s_px[PV_ZONE][i].dy : s_px[PV_ZONE][i].dy;
            if (ax > ex) ex = ax;
            if (ay > ey) ey = ay;
        }
        s_pv_ex = ex; s_pv_ey = ey;
        s_pv_sc = sc; s_pv_aura = aura; s_pv_valid = 0;
    }
    s_pv.cx = s_aim_x; s_pv.cy = s_aim_y;
    if (s_pv.xh < 0 || s_pv.xh > 96) return;
    const int cellx = s_aim_x >> 2, celly = s_aim_y >> 2;
    if (!s_pv_valid || cellx != s_pv_cellx || celly != s_pv_celly) {
        const int bx = (s_aim_x - 96) >> 2, by = (s_aim_y - 64) >> 2;
        s_fl_bx[PV_ZONE] = bx; s_fl_by[PV_ZONE] = by;
        const int i0 = ((s_aim_x - s_pv_ex) >> 2) - bx, i1 = ((s_aim_x + s_pv_ex) >> 2) - bx;
        const int j0 = ((s_aim_y - s_pv_ey) >> 2) - by, j1 = ((s_aim_y + s_pv_ey) >> 2) - by;
        for (int j = j0; j <= j1 && j < FL_H; j++)
            for (int i = i0; i <= i1 && i < FL_W; i++)
                if (i >= 0 && j >= 0) s_floor[PV_ZONE][j * FL_W + i] = (uint8_t)ground_point_is_free((bx + i) * 4 + 2, (by + j) * 4 + 2);
        s_pv_cellx = cellx; s_pv_celly = celly; s_pv_valid = 1;
    }
    r_cx = s_pv.cx; r_cy = s_pv.cy; r_xh = s_pv.xh; r_bsx = r_cx - cam_x; r_bsy = r_cy - cam_y;
    r_floor = s_floor[PV_ZONE]; r_flx = s_fl_bx[PV_ZONE]; r_fly = s_fl_by[PV_ZONE];
    for (int k = 0; k < ROWS; k++) r_hid[k] = -1;
    const int sx = r_cx - cam_x;
    for (int dy = -ROW_OFF; dy < ROWS - ROW_OFF; dy++) {
        const int row = r_cy + dy - cam_y;
        if ((unsigned)row < SCREEN_H) dirty_row(row, sx - s_pv.xh, sx + s_pv.xh + 1);
    }
    preview_pixels(s_px[PV_ZONE], s_pv.npx);
}

void glifo_render_floor(uint16_t *buffer, int cam_x, int cam_y) {
    if (!buffer) return;
    r_buf = buffer;
    if (s_aiming) preview_draw(cam_x, cam_y);
    else s_pv_valid = 0;
    for (int i = 0; i < ARPG_GLIFO_MAX; i++) {
        const GlifoZone *z = &s_zones[i];
        if (!z->active) continue;
        // Skip a rune that lies wholly off screen (its widest reach is the radius plus the flames and the well).
        const int sx = z->cx - cam_x, sy = z->cy - cam_y;
        if (sx + z->xh < 0 || sx - z->xh >= SCREEN_W || sy + ROW_OFF < 0 || sy - ROW_OFF >= SCREEN_H) continue;
        r_cx = z->cx; r_cy = z->cy; r_xh = z->xh; r_bsx = sx; r_bsy = sy;
        r_floor = s_floor[i]; r_flx = s_fl_bx[i]; r_fly = s_fl_by[i];
        for (int r = 0; r < ROWS; r++) r_hid[r] = -1;
        for (int dy = -ROW_OFF; dy < ROWS - ROW_OFF; dy++) {
            const int row = r_cy + dy - cam_y;
#if GLEXP != 2
            if ((unsigned)row < SCREEN_H) dirty_row(row, sx - z->xh, sx + z->xh + 1);
#endif
        }
#if GLEXP != 1
        if (z->sil_t >= 0) draw_zone_silenced(z, i);
        else draw_zone(z, i);
#endif
    }
}
