#include "game.h"
#include "player_sprite.h"
#include "arena.h"
#include "los.h"
#include "gameplay.h"
#include <stddef.h>
#include "enemy_ai.h"
#include "navfield.h"
#include "enemy_laser.h"
#include "chains.h"
#include "weapons.h"
#include "sandbox.h"
#include "encounters.h"
#include "modifiers.h"
#include "crashlog.h"
#include "perfprof.h"
#include "strip.h"
#include "strip_kit.h"
#include "horde.h"
#include "godrays.h"
#include "hwshadow.h"
#include "pickups.h"
#include "upgrades.h"
#include "exvoto_melt.h"
#include "remate.h"
#include "campanero_sprite.h"
#include "chars_pool.h"
#include "farol_sprite.h"
#include "remate_sprites.h"
#include "punch.h"
#include "levgesto.h"
#include "sfx.h"
#include "lab_tuning.h"
#include "boxeo.h"
#include "minirom.h"
#include "exvoto_test.h"
#include "remate_test.h"
#include "ojo_test.h"
#include "sound_test.h"
#include "bestiary.h"
#include "intro.h"
#include "hud_icons_gfx.h"
#include "arpg_hud_gfx.h"
#include "arpg_quest_icons.h"
#include "arpg_quest.h"
#include "dmg_numbers.h"
#include "menu.h"
#include "title_screen.h"
#include "room_pool.h"
#include "inventory.h"
#include "encounters_act1.h"
#include "boss.h"
#include "dialog.h"
#include "bestiary_font.h"
#include "arpg.h"
#include "arpg_progress.h"
#include "arpg_campaign.h"
#include "arpg_log.h"
#include "arpg_map.h"
#include "arpg_inv.h"
#include "arpg_bot.h"
#include "glifo.h"
#include "campanero_fx.h"
#include "cfxprof.h"
#include "radial.h"
#include "allies.h"
#include "lev_auras.h"
#include "lev_tier3.h"
#include "camp.h"
#include "camp_hero.h"
#include "camp_floor_light.h"
#include "placeholders_gfx.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

// ---------------------------------------------------------------------------
// DungeonDS - dimetric dungeon renderer
//
// World space is the baked FBX dungeon: world pixel coordinates are the
// projected 2:1 dimetric image (see include/arena.h). Sprites are
// pre-baked with the matching orthographic camera, so a sprite's centre is its
// ground anchor point on the floor.
//
// Hardware Background Scrolling:
// The static floor, perimeter walls, and shadows are converted into 8bpp tiles.
// The 64x32 map streams only the 33x25 tiles covering the viewport and fine-scroll
// overlap during VBlank; entities render on the bitmap BG.
// ---------------------------------------------------------------------------

#define VOID_COLOR RGB15(0, 0, 0)

// Screen-space movement speed (px/frame, 8.8 fixed) and collider radius
// Synchronized to 1.502m 3D stride (16.99 px at 11.31 px/m): 181/256 px/frame over 24 ticks (ANIM_PERIOD=3)
#define PLAYER_SPEED 181                 // ~0.71 px/frame (zero foot sliding)
#define PLAYER_COLLIDER 48               // 0.187 tile radius (~0.37m)
#define PILLAR_COLLIDE_R 40              // 0.156 tile radius (~0.31m, matches 0.65m 3D base)
#define PILLAR_MIN_DIST (PLAYER_COLLIDER + PILLAR_COLLIDE_R) // 88 units
#define ANIM_PERIOD 3                    // 24 ticks (0.40s) per 8-frame cycle

// Camera vertical anchor: where the player's feet sit on the bottom screen.
// Above centre, so the top screen is filled by the dungeon rather than the void.

// Upper bound on objects drawn per screen (walls + pillars in view).
#define MAX_DRAW_ITEMS 128
#define BG_RING_W 64
#define BG_RING_H 32
#define BG_VIEW_W (SCREEN_W / 8 + 1)
#define BG_VIEW_H (SCREEN_H / 8 + 1)

// Hardware BG IDs and pointers
static int s_bot_bg = 0;
static u16 *s_top_map_ptr = NULL;
static uint16_t *s_top_page = NULL;    // upper-screen 16 bpp actor page (single buffered)
static u16 *s_bot_map_ptr = NULL;
static int s_bot_active_page = 8;
static int s_bot_back_page = 24;
static int s_top_hw_bg = 0;            // hardware floor layers (hidden while a boss screen is frozen)
static int s_bot_hw_bg = 0;

// World tile origin currently loaded into each 64x32 hardware BG map.
static int s_top_map_tile_x = 0;
static int s_top_map_tile_y = 0;
static int s_bot_map_tile_x = 0;
static int s_bot_map_tile_y = 0;
static int s_top_map_ready = 0;
static int s_bot_map_ready = 0;

// Actors, shadows and the HUD are painted straight into the hidden VRAM page of
// the BG2 bitmap (0x0000 = transparent). Each page remembers, per row, the span
// that was painted into it so reusing it only clears what was drawn two frames ago.
#define DIRTY_VERIFY 0 // 1 = after the span clear scan the whole page and count leftovers in g_perf.dirty_leaks
static DirtySpan s_dirty[2][SCREEN_H];
static DirtySpan s_dirty_top[SCREEN_H];
DirtySpan *g_dirty_cur = s_dirty[0];

// El panel del inventario repinta la pantalla superior entera cada frame: sus marcas de "sucio"
// no deben quedar en s_dirty_top (que sólo sirve al mundo).
static DirtySpan s_dirty_inv_top[SCREEN_H];
static int s_inv_top_on = 0;

static inline uint16_t *bot_page_ptr(int page) {
    return (uint16_t *)(0x06000000 + (uintptr_t)page * 0x4000);
}

#define BG_TILE_CACHE_CAPACITY 1024     // lower screen: 64 KiB of tile slots in bank D
#define TOP_TILE_CACHE_CAPACITY 448     // upper screen: 28 KiB in bank C (the baker keeps every window within it)
#define BG_TILE_INVALID 0xFFFF
#define BG_MAX_TILES 1024               // most distinct tiles of any arena (checked by tests/test_upper_screen_contract.py)
typedef struct {
    uint16_t slot_for_tile[BG_MAX_TILES];
    uint16_t slot_refs[BG_TILE_CACHE_CAPACITY];
    uint16_t world_tile_for_cell[BG_RING_W * BG_RING_H];
    uint16_t capacity;
    uint8_t overflow;
} BgTileCache;
static BgTileCache s_top_bg_tile_cache;
static BgTileCache s_bot_bg_tile_cache;
static uint8_t *s_top_bg_tiles_vram;
static uint8_t *s_bot_bg_tiles_vram;

static Player s_player;
static int s_cam_x = 0;
static int s_cam_y = 0;
static int s_cam_base_y = 0;      // where the hero's camera wants to be; s_cam_y = this + s_scene_cam_off
static int s_scene_cam_off = 0;   // Sor Leonor's entrance scene: the camera slides to her and back (eased, so it never jumps)
#define CAM_ANCHOR_UP          132  // ~69% down: 132 px ahead, 60 px behind on bottom screen
#define CAM_ANCHOR_DOWN         64  // ~33% down: 64 px ahead, 128 px behind on bottom screen
#define CAM_LOOK_DELAY_FRAMES   22  // ~0.37 s sustained vertical move before shifting
#define CAM_LOOK_STEP_PX         2  // 2 px/frame glide so short dodges don't shift aim
static int s_cam_anchor_y = SCREEN_H / 2;
static int s_cam_anchor_target = SCREEN_H / 2;
static int s_cam_dir_intent = 0;
static int s_cam_dir_frames = 0;
#define CAM_GROUP_MIN_ANCHOR   (SCREEN_H / 4)       // hero never above 25% of the touch screen
#define CAM_GROUP_MAX_ANCHOR   (SCREEN_H * 3 / 4)   // ...nor below 75%
#define CAM_GROUP_K            320                  // proximity weight base (px)
#define CAM_GROUP_MAX_DY       384                  // enemies farther than ~2 screens vertically are ignored
#define CAM_GROUP_MAX_STEP     (3 << 8)             // 8.8 px/frame cap so the view never lurches
static int s_cam_anchor_fp = (SCREEN_H / 2) << 8;   // 8.8 anchor used while in combat
static int s_cam_in_combat = 0;
#if SANDBOX && !CATHEDRAL_PLAYGROUND
static const int s_strip_mode = 0;
#else
static const int s_strip_mode = 1;
#endif
static int s_draw_item_depth;
#if ENCOUNTERS_PROTO
#define ENC_AUTO_PICK() (g_enc_debug.auto_pick != 0)
#define ENC_STOPPED() (boss_frozen() || dialog_active() || enc_scene_busy())   // the boss intro, the victory screen and a dialog box stop the simulation
#define ENC_PICK() (g_enc_debug.auto_pick == 2 ? enc_pick_index() : 0)
#else
#define ENC_AUTO_PICK() 0
#define ENC_STOPPED() 0
#define ENC_PICK() 0
#endif
static uint32_t s_frame_index = 0;

typedef struct {
    int32_t x, y;                 // raw 8.8 world pixels
    int32_t cam_x, cam_y;         // integer world pixels
    uint32_t input, moving, blocked_moves;
    uint32_t active_enemies, active_projectiles, frame_index;
} NavigationState;
volatile NavigationState g_nav_state;
static uint32_t s_blocked_moves = 0;
static uint32_t s_keys_down_latch = 0;
static int s_run_started = 0;
static int s_menu_prev_touch = 0;

typedef struct {
    uint32_t calls, runs, pixels, ticks, frame_index;
} OcclusionStats;
volatile OcclusionStats g_occlusion_stats;

#define MAX_ENEMIES MAX_GAMEPLAY_ENEMIES

Enemy g_enemies[MAX_ENEMIES];     // not static: headless scenarios read it by symbol (the arena data also has an s_enemies)
// Headless scenarios read g_enemies / g_player_state by byte offset (scenarios/enemy_*.json); a moved field breaks the build.
// ARM EABI enums are 1 byte here (type and state are u8 in the scenarios).
_Static_assert(sizeof(Enemy) == 124 && offsetof(Enemy, hp) == 28 && offsetof(Enemy, type) == 40 &&
               offsetof(Enemy, state) == 41 && offsetof(Enemy, state_timer) == 44 && offsetof(Enemy, stun_timer) == 76,
               "Enemy layout used by the scenarios changed");
_Static_assert(sizeof(PlayerState) == 32 && offsetof(PlayerState, hp) == 0 && offsetof(PlayerState, invuln_timer) == 16 &&
               offsetof(PlayerState, mana) == 24,
               "PlayerState layout used by the scenarios changed");
#if PERF_PROFILE
volatile uint32_t g_pp_map_ticks;   // ticks of the last arpg_map_draw (scenarios read it)
#endif
volatile int32_t g_strip_debug[4]; // height px, accumulated shift, alive enemies, player hp
static int s_best_height_m;
static int s_death_screen_frames;
static int s_death_restart_armed;
static int s_death_prev_touch_down;
static int abs_int(int v);

#define MAX_DEATH_CHUNKS 48
#define DEATH_CHUNK_SIZE 4
typedef struct {
    fixed x, y;       // world tile position, 8.8 fixed
    fixed vx, vy;     // world tile velocity per frame, 8.8 fixed
    fixed z, vz;      // screen-space height/velocity in pixels, 8.8 fixed
    uint16_t pixels[DEATH_CHUNK_SIZE * DEATH_CHUNK_SIZE];
    uint8_t life;
    uint8_t active;
} DeathChunk;
static DeathChunk s_death_chunks[MAX_DEATH_CHUNKS];
static uint32_t s_death_chunk_seed;

#define REMATE_REMNANT_REF (-0x40000000)   // DrawItem ref of the wax halves a remate leaves (remate.h)
#define ENC_RELIC_SPRITE_REF (-0x40000001) // DrawItem ref of the boss golden relicario or final Altar
#define ENC_FIXTURE_REF_BASE (-0x40000002) // DrawItem ref of room fixture i: base - i (chests, travel altars)

typedef struct {
    int depth;     // ground world Y in pixels
    int ref;       // -1 = player, -2 - i = enemy i, -2 - MAX_ENEMIES - i = death chunk i,
                   // -2 - MAX_ENEMIES - MAX_DEATH_CHUNKS - i = sinking Exvoto i (exvoto_melt.h)
    int cx;        // world pixel centre X
    int cy;        // world pixel centre Y (ground point)
} DrawItem;

// ---------------------------------------------------------------------------
// Projection helpers
// ---------------------------------------------------------------------------

static inline int player_screen_x(fixed x, fixed y) {
    return (int)(x >> FIXED_SHIFT);
}

static inline int player_screen_y(fixed x, fixed y) {
    return (int)(y >> FIXED_SHIFT);
}

// ---------------------------------------------------------------------------
// Blitting
// ---------------------------------------------------------------------------

static uint8_t s_char_ground_anchor[NUM_CHARACTERS][PLAYER_NUM_DIRS];

static void init_char_sprite_data(void) {
    for (int c = 0; c < NUM_CHARACTERS; c++) {
        for (int d = 0; d < PLAYER_NUM_DIRS; d++) {
            s_char_ground_anchor[c][d] = g_character_ground_anchors[c][d];
        }
    }
}

// ---------------------------------------------------------------------------
// Hero shot clip (DESIGN.md "Carga y disparo"): charging plays the clip backwards from the
// progress; a shot plays f0 -> f7 at SHOT_FRAME_TICKS game frames per clip frame.
// ---------------------------------------------------------------------------

#define SHOT_FRAME_TICKS 3
#define SHOT_LAST_FRAME (PLAYER_NUM_FRAMES - 1)

// ---------------------------------------------------------------------------
// Crouching behind low cover (DESIGN-ROGUELIKE.md 6.13.6, "Agacharse tras coberturas bajas"): no button. Hugging a bench or
// sacks (grid value 2) and pushing the cross toward them crouches the hero (CHAR_HERO_CROUCH_WALK), who then walks
// slower. Walking along them, or standing still, keeps him up. Touching stands him up on the same frame so the shot
// is never delayed.
// ---------------------------------------------------------------------------

#define CROUCH_HUG_PX 4                  // [TUNABLE-PLACEHOLDER] "pegado": the footprint is <= 4 px from low cover
#define CROUCH_SPEED_PCT 50              // [TUNABLE-PLACEHOLDER] crouched walking speed, % of the normal one
#define CROUCH_REST_FRAME 4              // [TUNABLE-PLACEHOLDER] frame of the crouched walk shown while standing still (feet together, head low)
#define CROUCH_TRANSITION_FRAMES 6       // [TUNABLE-PLACEHOLDER] frames hugging (or not) before crouching / rising

static int s_crouched = 0;               // crouched pose in use
static int s_crouch_timer = 0;           // consecutive frames that want a different state than s_crouched
int g_hero_crouched = 0;                 // read by enemy_ai.c: a crouched hero is covered from shots across low cover

// Bench test ROM (variant "cobertura-prueba", DESIGN-ROGUELIKE.md 6.13.6): no enemies, god mode, and the hero starts just below
// the bench nearest the strip start. The rest of the game (strip, bench collision, crouch rules) is the real one.
#ifndef COBERTURA_PRUEBA
#define COBERTURA_PRUEBA 0
#endif
#if COBERTURA_PRUEBA
static void cobertura_test_start(void) {
    int x, y;
    if (low_cover_find_spot(g_arena->player_x, g_arena->player_y, CROUCH_HUG_PX, &x, &y)) {
        s_player.x = TO_FIXED(x);
        s_player.y = TO_FIXED(y);
    }
    g_player_state.god_mode = 1;
}
#endif

static int s_hero_clip_frame = -1;  // clip frame drawn and used for the muzzle; -1 = walk or rest pose
static int s_shot_active = 0;       // the recovery after a sniper shot is playing
static int s_shot_frame = 0;
static int s_shot_sub = 0;          // game frames spent on s_shot_frame

// Recovery counter, once per game frame.
static void shot_clip_step(void) {
    if (!s_shot_active) return;
    if (++s_shot_sub < SHOT_FRAME_TICKS) return;
    s_shot_sub = 0;
    if (++s_shot_frame > SHOT_LAST_FRAME) s_shot_active = 0;
}

// Charge: frame = 7 - ((prog * 7) >> 8). Progress 0 shows f7 (collapsed), READY (256) shows f0.
static int hero_charge_frame(void) {
    if (!weapons_aim_charging()) return -1;
    int prog = weapons_aim_progress();
    if (prog < 0) prog = 0;
    if (prog > 256) prog = 256;
    return SHOT_LAST_FRAME - ((prog * SHOT_LAST_FRAME) >> 8);
}

// 1 while this frame is "charging on the move" (Procesion / Via Crucis socketed and the Rayo being charged): set by player_update().
static int s_procession_walk = 0;
static int s_walk_timer_mode = 0;     // anim_timer scale of the last walked frame: 1 = 1/256 ticks (the run and the procession walk), 0 = whole ticks (crouched)

// Hero character slot that is safe to read the sprite tables of: CHAR_HERO_CARGADO_ANDAR streams from the room pool, so it only counts while its group is
// loaded (a room change, death or camp drops the group while s_player.char_id may still hold the slot until player_update() runs again).
static inline int hero_cid(void) {
    const int id = s_player.char_id;
    if (id == CHAR_HERO_CARGADO_ANDAR && !((g_chars_loaded >> CG_HERO_CARGADO) & 1u)) return CHAR_HERO;
    return id;
}

// Clip frame for this game frame, or -1 for the walk / rest pose. A charge wins over a recovery.
static int hero_clip_frame(void) {
    if (hero_cid() != CHAR_HERO || g_player_state.is_dead) {
        s_shot_active = 0;
        return -1;
    }
    int charge = hero_charge_frame();
    if (charge >= 0) {
        s_shot_active = 0;
        if (s_procession_walk && s_player.is_moving) return -1;      // Procesion / Via Crucis: walking while charging shows the walk cycle, not the charge pose
        return charge;
    }
    return s_shot_active ? s_shot_frame : -1;
}

// Hero clip for Via Crucis / Procesion: walking while charging shows his own "walk carrying the charge" clip (legs of the walk, torso and
// arms frozen in the fully charged pose). It is streamed (group CG_HERO_CARGADO), loaded with the room only when Via Crucis was socketed
// then: if it is not in the pool the hero keeps the plain walk (never loaded on the spot, no stutter).
static int hero_char_id(void) {
    if (s_crouched) return CHAR_HERO_CROUCH_WALK;
    if (s_procession_walk && s_player.is_moving && !g_player_state.is_dead && ((g_chars_loaded >> CG_HERO_CARGADO) & 1u) && weapons_aim_charging())
        return CHAR_HERO_CARGADO_ANDAR;
    return CHAR_HERO;
}

// Runs of one world row are sorted by x; find the first that may reach cam_x.
// Runs never overlap, so the one ending past cam_x starts at or before any later one.
static inline uint32_t find_first_occlusion_run_in_row(int row, int cam_x) {
    uint32_t low = g_arena->occlusion_row_start[row];
    uint32_t high = g_arena->occlusion_row_start[row + 1];
    while (low < high) {
        uint32_t mid = (low + high) >> 1;
        const DungeonOcclusionRun *run = &g_arena->occlusion_runs[mid];
        if ((int)run->x + (int)run->length <= cam_x) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}
// Occlusion queries read the static baked runs directly (sorted by y then x, never
// overlapping inside a row, pixel exact). A run hides an actor whose depth is lower.
static inline int occlusion_blocks_pixel(int x, int y, int actor_depth) {
    if ((uint32_t)y >= g_arena->world_h) return 0;
    uint32_t i = find_first_occlusion_run_in_row(y, x);
    if (i >= g_arena->occlusion_row_start[y + 1]) return 0;
    const DungeonOcclusionRun *r = &g_arena->occlusion_runs[i];
    return (int)r->x <= x && (int)r->depth > actor_depth;
}

// Used by the enemy bolts (projectiles.c) so walls hide them like they hide actors.
int world_pixel_hidden(int x, int y, int depth) {
    return occlusion_blocks_pixel(x, y, depth);
}

// First run of world row y reaching x0 whose x < x1 and depth > actor_depth.
// Returns row_end when nothing in [x0, x1) can hide the actor.
static inline uint32_t find_hiding_run(int y, int x0, int x1, int actor_depth, uint32_t *row_end) {
    uint32_t re = g_arena->occlusion_row_start[y + 1];
    *row_end = re;
    for (uint32_t k = find_first_occlusion_run_in_row(y, x0); k < re; k++) {
        const DungeonOcclusionRun *r = &g_arena->occlusion_runs[k];
        if ((int)r->x >= x1) break;
        if ((int)r->depth > actor_depth) return k;
    }
    return re;
}

// Used by the ground decals (groundfx.c): non-zero when some wall run hides any pixel of world row y
// in [x0, x1) from an object of this depth. One lookup per span instead of one per pixel.
int world_span_hidden(int y, int x0, int x1, int depth) {
    if ((uint32_t)y >= g_arena->world_h) return 0;
    uint32_t row_end;
    return find_hiding_run(y, x0, x1, depth, &row_end) < row_end;
}

// Copies src[a..b) over dst[a..b) with word stores (VRAM ignores byte writes, so never write bytes).
// Sprite rows start on a 32-bit boundary (even pitch), so the source is read by whole words too:
// straight when source and destination have the same parity, funnel-shifted when they differ.
__attribute__((target("arm"), optimize("O3"), always_inline))
static inline void copy_run(uint16_t *drow, const uint16_t *srow, int a, int b) {
    uint16_t *d = drow + a;
    const uint16_t *s = srow + a;
    int n = b - a;
    if (n <= 0) return;
    if ((uintptr_t)d & 2) { *d++ = *s++; n--; }       // destination now word aligned
    uint32_t *d32 = (uint32_t *)d;
    int w = n >> 1;                                   // whole destination words
    if (((uintptr_t)s & 2) == 0) {
        const uint32_t *s32 = (const uint32_t *)s;
        for (; w >= 4; w -= 4) {
            uint32_t w0 = s32[0], w1 = s32[1], w2 = s32[2], w3 = s32[3];
            d32[0] = w0; d32[1] = w1; d32[2] = w2; d32[3] = w3;
            d32 += 4; s32 += 4;
        }
        if (w & 2) {
            uint32_t w0 = s32[0], w1 = s32[1];
            d32[0] = w0; d32[1] = w1;
            d32 += 2; s32 += 2;
        }
        if (w & 1) { *d32++ = *s32++; }
        s = (const uint16_t *)s32;
    } else {
        // Source on an odd halfword: read the aligned words around it and shift (never past the run's
        // last pixel, only the word that holds it).
        const uint32_t *s32 = (const uint32_t *)(s - 1);
        uint32_t cur = s32[0];
        for (; w >= 2; w -= 2) {
            uint32_t n1 = s32[1], n2 = s32[2];
            d32[0] = (cur >> 16) | (n1 << 16);
            d32[1] = (n1 >> 16) | (n2 << 16);
            cur = n2;
            d32 += 2; s32 += 2;
        }
        if (w) {
            uint32_t n1 = s32[1];
            *d32++ = (cur >> 16) | (n1 << 16);
            s32++;
        }
        s = (const uint16_t *)s32 + 1;
    }
    if (n & 1) *(uint16_t *)d32 = *s;
}

// Paints the opaque runs r[0..rend) (x | len << 8) of one sprite row inside [s0, s1).
__attribute__((target("arm"), optimize("O3"), always_inline))
static inline void blit_runs_span(uint16_t *drow, const uint16_t *srow,
                                  const uint16_t *r, const uint16_t *rend, int s0, int s1) {
    for (; r < rend; r++) {
        uint32_t v = *r;
        int a = (int)(v & 0xFF);
        int b = a + (int)(v >> 8);
        if (b <= s0) continue;
        if (a >= s1) break;
        if (a < s0) a = s0;
        if (b > s1) b = s1;
        copy_run(drow, srow, a, b);
    }
}

// Sprite tint (DESIGN-ROGUELIKE.md 6.12.12): darkens and pushes the opaque pixels of a frame towards dried blood. Level 0..3 =
// lightest, light, medium, strong (burning enemies: 1, 2, 3 and 4+ layers; the strongest is the cap). Table lookups per
// channel, only the opaque runs are touched, the rest of the buffer is never read by the blit. Only tinted actors
// pay this; the untinted blit path is unchanged.
static uint16_t s_tint_buf[64 * 64] __attribute__((aligned(4)));
static uint8_t s_tint_r[4][32], s_tint_g[4][32], s_tint_b[4][32];
static int s_tint_ready = 0;
static const uint16_t *sprite_tint(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh, int level) {
    if (pitch * bh > 64 * 64) return src;
    if (!s_tint_ready) {
        static const uint8_t rm[4] = { 7, 6, 5, 4 }, ra[4] = { 1, 2, 3, 4 }, gm[4] = { 6, 4, 3, 2 }, bm[4] = { 5, 3, 2, 1 };
        for (int l = 0; l < 4; l++)
            for (int v = 0; v < 32; v++) {
                s_tint_r[l][v] = (uint8_t)((v * rm[l] >> 3) + ra[l]);
                s_tint_g[l][v] = (uint8_t)(v * gm[l] >> 3);
                s_tint_b[l][v] = (uint8_t)(v * bm[l] >> 3);
            }
        s_tint_ready = 1;
    }
    if (level > 3) level = 3;
    const uint8_t *tr = s_tint_r[level], *tg = s_tint_g[level], *tb = s_tint_b[level];
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                s_tint_buf[y * pitch + x] = (uint16_t)(tr[c & 31] | (tg[(c >> 5) & 31] << 5) | (tb[(c >> 10) & 31] << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// Llaga Abierta B (DESIGN-ROGUELIKE.md 6.12.12): the hero looks ascended, not hurt: a pull of the opaque pixels toward a pale bone grey (1/10 .. 2/5).
// Level 1..4 = hearts missing: faint to clearly ascended. Same buffer and cost as the tint; only the hero with the relic pays it.
static const uint16_t *sprite_glow(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh, int level) {
    if (pitch * bh > 64 * 64) return src;
    static const uint8_t pull[5] = { 0, 26, 51, 77, 102 };       // 1/10, 1/5, 3/10, 2/5 in 8.8 fixed point
    const int k = pull[level > 4 ? 4 : level];
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                r += ((26 - r) * k) >> 8; g += ((25 - g) * k) >> 8; b += ((22 - b) * k) >> 8;   // same pull to a pale warm grey on all channels
                s_tint_buf[y * pitch + x] = (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// Viatico (DESIGN-ROGUELIKE.md 6.12.12): the suspended victim loses its colour while the thread leaves its body. strong = second half.
static const uint16_t *sprite_fade(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh, int strong) {
    if (pitch * bh > 64 * 64) return src;
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                int gray = (r + g + b) / 3;
                if (strong) { r = (r + 3 * gray + 2) >> 2; g = (g + 3 * gray + 2) >> 2; b = (b + 3 * gray + 2) >> 2; }
                else { r = (r + gray) >> 1; g = (g + gray) >> 1; b = (b + gray) >> 1; }
                s_tint_buf[y * pitch + x] = (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// Remate (DESIGN.md 17.4.8): an Exvoto reeling after a hit pulses a warm, muted tint (ivory-gold, never pure white).
// level 0..4 = faint to strong; the pulse is a triangle wave of the wobble timer (see draw_enemy).
static const uint16_t *sprite_wax_glow(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh, int level) {
    if (pitch * bh > 64 * 64) return src;
    const int kr = 2 + level, kg = 1 + level;
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                r += ((27 - r) * kr) >> 4;           // towards a warm ivory (27, 22, 11), never to white
                g += ((22 - g) * kg) >> 4;
                b -= (b * level) >> 4;
                if (r < (int)(c & 31)) r = (int)(c & 31);          // never darker than the source
                if (g < (int)((c >> 5) & 31)) g = (int)((c >> 5) & 31);
                s_tint_buf[y * pitch + x] = (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// Parroco flash when the Ray breaks on him (DESIGN s5): the body goes wax-white (cream, 3/4 of the way to
// (30, 28, 24)), still keeping a hint of its own shading. Same buffer and limits as sprite_wax_glow.
static const uint16_t *sprite_wax_flash(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh) {
    if (pitch * bh > 64 * 64) return src;
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                r += ((30 - r) * 12) >> 4;
                g += ((28 - g) * 12) >> 4;
                b += ((24 - b) * 12) >> 4;
                s_tint_buf[y * pitch + x] = (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

static int s_blit_band0 = 0, s_blit_band1 = 0x7FFFFFFF;   // rows of the sprite blit_stride paints (default: all)

// Blit a BGR555 sprite with arbitrary pitch, clipping opaque pixels against baked depth.
// `runs` is the frame's opaque-run block (player_sprite.h): only opaque stretches are copied,
// there is no per-pixel transparency test.
__attribute__((target("arm"), optimize("O3"), noinline))
ITCM_CODE static void blit_stride(uint16_t *buffer, const uint16_t *src, const uint16_t *runs, int pitch, int sw, int sh,
                        int left, int top, int cam_x, int cam_y, int depth) {
    int ox = left - cam_x;
    int oy = top - cam_y;

    int sy0 = 0, sy1 = sh;
    if (oy < 0) sy0 = -oy;
    if (oy + sh > SCREEN_H) sy1 = SCREEN_H - oy;
    if (sy0 < s_blit_band0) sy0 = s_blit_band0;                  // lean of a pulled ally: one band of rows at a time
    if (sy1 > s_blit_band1) sy1 = s_blit_band1;
    if (sy0 >= sy1) return;

    int sx0 = 0, sx1 = sw;
    int clip_x = (ox < 0) || (ox + sw > SCREEN_W);
    if (clip_x) {
        if (ox < 0) sx0 = -ox;
        if (ox + sw > SCREEN_W) sx1 = SCREEN_W - ox;
        if (sx0 >= sx1) return;
    }

    // Broad phase: when no wall run touches any row of the sprite, skip every per-row occlusion lookup.
    int check_occ = 0;
    if (depth >= 0) {
        int wy0 = top + sy0, wy1 = top + sy1;
        if (wy0 < 0) wy0 = 0;
        if (wy1 > (int)g_arena->world_h) wy1 = (int)g_arena->world_h;
        check_occ = wy0 < wy1 && g_arena->occlusion_row_start[wy0] != g_arena->occlusion_row_start[wy1];
    }

    const uint16_t *srow = src + sy0 * pitch;
    DirtySpan *dspan = g_dirty_cur + oy + sy0;
    for (int y = sy0; y < sy1; y++, srow += pitch, dspan++) {
        const uint16_t *rr = runs + runs[y];
        const uint16_t *rend = runs + runs[y + 1];
        if (rr == rend) continue;                       // fully transparent row: nothing painted
        uint16_t *drow = &buffer[(oy + y) * SCREEN_W + ox];

        // Painted span of this row: first run start .. last run end, clipped to the screen window
        // (already inside 0..SCREEN_W, so no further clamping is needed for the dirty span).
        int first = (int)(*rr & 0xFF);
        uint32_t lv = rend[-1];
        int last = (int)(lv & 0xFF) + (int)(lv >> 8);
        if (first < sx0) first = sx0;
        if (last > sx1) last = sx1;
        if (first >= last) continue;
        if (ox + first < (int)dspan->x0) dspan->x0 = (uint16_t)(ox + first);
        if (ox + last > (int)dspan->x1) dspan->x1 = (uint16_t)(ox + last);

        if (check_occ) {
            int world_y = top + y;
            if ((uint32_t)world_y < g_arena->world_h) {
                uint32_t lo = g_arena->occlusion_row_start[world_y];
                uint32_t re = g_arena->occlusion_row_start[world_y + 1];
                if (lo != re) {
                    int world_x0 = left + sx0;
                    int world_x1 = left + sx1;
                    // First run of the row that may reach world_x0 (binary search, runs never overlap).
                    uint32_t low = lo, high = re;
                    while (low < high) {
                        uint32_t mid = (low + high) >> 1;
                        const DungeonOcclusionRun *m = &g_arena->occlusion_runs[mid];
                        if ((int)m->x + (int)m->length <= world_x0) low = mid + 1;
                        else high = mid;
                    }
                    // First of those, starting before world_x1, that hides this actor.
                    uint32_t k = low;
                    for (; k < re; k++) {
                        const DungeonOcclusionRun *r = &g_arena->occlusion_runs[k];
                        if ((int)r->x >= world_x1) { k = re; break; }
                        if ((int)r->depth > depth) break;
                    }
                    if (k < re) {
                        // Paint the stretches between hiding runs; pixels inside them stay hidden.
                        int cur = sx0;
                        for (; k < re; k++) {
                            const DungeonOcclusionRun *r = &g_arena->occlusion_runs[k];
                            int rx0 = (int)r->x - left;
                            if (rx0 >= sx1) break;
                            if ((int)r->depth <= depth) continue;
                            if (rx0 > cur) blit_runs_span(drow, srow, rr, rend, cur, rx0);
                            int rx1 = rx0 + (int)r->length;
                            if (rx1 > cur) cur = rx1;
                            if (cur >= sx1) break;
                        }
                        if (cur < sx1) blit_runs_span(drow, srow, rr, rend, cur, sx1);
                        continue;
                    }
                }
            }
        }
        blit_runs_span(drow, srow, rr, rend, sx0, sx1);
    }
}

// Shadow shape/coverage is baked from the 3D asset.
static inline uint16_t apply_shadow(uint16_t color, uint8_t coverage) {
    uint32_t keep = 255 - ((uint32_t)coverage * 160) / 255;
    uint32_t r = ((color & 0x1F) * keep) / 255;
    uint32_t g = (((color >> 5) & 0x1F) * keep) / 255;
    uint32_t b = (((color >> 10) & 0x1F) * keep) / 255;
    return (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
}

// Fast bitwise approximation: 50% shadow darkening using RGB channel masks in 1 cycle!
static inline uint16_t apply_shadow_fast(uint16_t color) {
    // (color & 0x7BDE) >> 1 darkens 15-bit RGB by exactly 50% without channel crosstalk
    return ((color & 0x7BDE) >> 1) | BIT(15);
}

static inline uint16_t world_floor_color(int x, int y) {
    if ((uint32_t)x >= g_arena->world_w || (uint32_t)y >= g_arena->world_h) return VOID_COLOR | BIT(15);
    uint16_t entry = g_arena->map[(y >> 3) * g_arena->map_w + (x >> 3)];
    uint16_t tile_id = entry & 0x03ffu;
    if (tile_id >= g_arena->num_tiles) return VOID_COLOR | BIT(15);
    int px = (entry & 0x0400u) ? 7 - (x & 7) : (x & 7);
    int py = (entry & 0x0800u) ? 7 - (y & 7) : (y & 7);
    uint8_t palette_index = g_arena->tiles[tile_id][py * 8 + px];
    if (palette_index == 0) return VOID_COLOR | BIT(15);
    return g_arena->palette[palette_index];
}

uint16_t world_floor_color_at(int x, int y) { return world_floor_color(x, y); }

__attribute__((target("arm"), noinline))
ITCM_CODE static void draw_shadow_mask(uint16_t *buffer, const uint8_t *mask,
                             const uint8_t *bounds, int left, int top,
                             int cam_x, int cam_y, int depth) {
    int ox = left - cam_x;
    int oy = top - cam_y;
    int bx = bounds[0];
    int by = bounds[1];
    int bw = bounds[2];
    int bh = bounds[3];
    int sx0 = bx;
    int sy0 = by;
    int sx1 = bx + bw;
    int sy1 = by + bh;
    if (ox + sx0 < 0) sx0 = -ox;
    if (oy + sy0 < 0) sy0 = -oy;
    if (ox + sx1 > SCREEN_W) sx1 = SCREEN_W - ox;
    if (oy + sy1 > SCREEN_H) sy1 = SCREEN_H - oy;
    if (sx0 >= sx1 || sy0 >= sy1) return;

    for (int y = sy0; y < sy1; y++) {
        uint16_t *dst_row = &buffer[(oy + y) * SCREEN_W + ox];
        int row_offset = (y - by) * bw;
        int world_y = top + y;
        dirty_row(oy + y, ox + sx0, ox + sx1);
        // rn walks the runs of this row left to right; null when nothing can hide the shadow.
        const DungeonOcclusionRun *rn = NULL, *rend = NULL;
        if ((uint32_t)world_y < g_arena->world_h) {
            uint32_t re;
            if (find_hiding_run(world_y, left + sx0, left + sx1, depth, &re) < re) {
                rn = &g_arena->occlusion_runs[find_first_occlusion_run_in_row(world_y, left + sx0)];
                rend = &g_arena->occlusion_runs[re];
            }
        }
        for (int x = sx0; x < sx1; x++) {
            int pixel = row_offset + (x - bx);
            if ((mask[pixel >> 3] >> (pixel & 7)) & 1) {
                int world_x = left + x;
                if (world_x < 0 || world_x >= g_arena->world_w || world_y < 0 || world_y >= g_arena->world_h) continue;
                if (rn) {
                    while (rn < rend && (int)rn->x + (int)rn->length <= world_x) rn++;
                    if (rn < rend && (int)rn->x <= world_x && (int)rn->depth > depth) continue;
                }
                uint16_t c = dst_row[x] ? dst_row[x] : world_floor_color(world_x, world_y);
                if (c != (VOID_COLOR | BIT(15))) {
                    dst_row[x] = apply_shadow_fast(c);
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Hardware Background Tilemap Streaming
// ---------------------------------------------------------------------------

// Stream only newly exposed edges into the 64x32 BG ring map. This function
// runs in VBlank, so neither scanout nor fine-scroll sampling sees a half-updated map.
static int bg_ring_index(int tile, int size) {
    int index = tile % size;
    return index < 0 ? index + size : index;
}

// 512x256 text maps are two 32x32 screen blocks, not a linear 64-column array.
static int bg_map_index(int col, int row) {
    return (col >> 5) * 1024 + row * 32 + (col & 31);
}

static u16 bg_world_tile(int col, int row) {
    if (col < 0 || col >= g_arena->map_w || row < 0 || row >= g_arena->map_h) return 0;
    return g_arena->map[row * g_arena->map_w + col];
}

static void init_bg_tile_cache(BgTileCache *cache, uint16_t capacity, uint8_t *tile_vram) {
    cache->capacity = capacity;
    memset(tile_vram, 0, 64);              // slot 0 is the blank tile
    for (uint32_t i = 0; i < BG_MAX_TILES; i++) cache->slot_for_tile[i] = BG_TILE_INVALID;
    for (uint32_t i = 0; i < BG_RING_W * BG_RING_H; i++) cache->world_tile_for_cell[i] = BG_TILE_INVALID;
    memset(cache->slot_refs, 0, sizeof(cache->slot_refs));
    cache->slot_for_tile[0] = 0;
    cache->slot_refs[0] = BG_TILE_INVALID;
    cache->overflow = 0;
}

static uint16_t acquire_bg_tile(BgTileCache *cache, uint16_t tile_id, uint8_t *tile_vram) {
    if (tile_id == 0) return 0;
    if (tile_id >= g_arena->num_tiles) {
        cache->overflow = 1;
        return 0;
    }
    uint16_t slot = cache->slot_for_tile[tile_id];
    if (slot != BG_TILE_INVALID) {
        cache->slot_refs[slot]++;
        return slot;
    }
    for (slot = 1; slot < cache->capacity; slot++) {
        if (cache->slot_refs[slot] == 0) break;
    }
    if (slot == cache->capacity) {
        cache->overflow = 1;
        return 0;
    }
    memcpy(tile_vram + (uint32_t)slot * 64, g_arena->tiles[tile_id], 64);
    cache->slot_for_tile[tile_id] = slot;
    cache->slot_refs[slot] = 1;
    return slot;
}

static void release_bg_tile(BgTileCache *cache, uint16_t tile_id) {
    if (tile_id == BG_TILE_INVALID) return;
    tile_id &= 0x03ffu;
    if (tile_id == 0 || tile_id == BG_TILE_INVALID || tile_id >= BG_MAX_TILES) return;
    uint16_t slot = cache->slot_for_tile[tile_id];
    if (slot == BG_TILE_INVALID || slot == 0) return;
    if (--cache->slot_refs[slot] == 0) cache->slot_for_tile[tile_id] = BG_TILE_INVALID;
}

// Palette of the active arena into both engines (each arena has its own 255 colours).
static void apply_arena_palette(void) {
    dmaCopyWords(3, g_arena->palette, BG_PALETTE, 256 * 2);
    dmaCopyWords(3, g_arena->palette, BG_PALETTE_SUB, 256 * 2);
}

static void update_screen_hardware_bg(int is_sub, u16 *map_ptr, int cam_x, int cam_y) {
    int rel_x = cam_x;
    int rel_y = cam_y;
    int tile_x = rel_x >> 3;
    int tile_y = rel_y >> 3;
    int ring_x = bg_ring_index(tile_x, BG_RING_W);
    int ring_y = bg_ring_index(tile_y, BG_RING_H);
    int fine_x = rel_x & 7;
    int fine_y = rel_y & 7;
    BgTileCache *cache = is_sub ? &s_top_bg_tile_cache : &s_bot_bg_tile_cache;
    uint8_t *tile_vram = is_sub ? s_top_bg_tiles_vram : s_bot_bg_tiles_vram;
    int *prev_x = is_sub ? &s_top_map_tile_x : &s_bot_map_tile_x;
    int *prev_y = is_sub ? &s_top_map_tile_y : &s_bot_map_tile_y;
    int *ready = is_sub ? &s_top_map_ready : &s_bot_map_ready;

    if (!*ready || tile_x != *prev_x || tile_y != *prev_y) {
        for (int my = 0; my < BG_RING_H; my++) {
            int rel_y = bg_ring_index(my - ring_y, BG_RING_H);
            int world_y = tile_y + rel_y;
            for (int mx = 0; mx < BG_RING_W; mx++) {
                int rel_x = bg_ring_index(mx - ring_x, BG_RING_W);
                int world_x = tile_x + rel_x;
                uint32_t cell = my * BG_RING_W + mx;
                uint16_t tile_entry = 0;
                if (rel_x < BG_VIEW_W && rel_y < BG_VIEW_H) {
                    tile_entry = bg_world_tile(world_x, world_y);
                }
                if (cache->world_tile_for_cell[cell] != tile_entry) {
                    release_bg_tile(cache, cache->world_tile_for_cell[cell]);
                    uint16_t tile_id = tile_entry & 0x03ffu;
                    uint16_t slot = acquire_bg_tile(cache, tile_id, tile_vram);
                    cache->world_tile_for_cell[cell] = tile_entry;
                    map_ptr[bg_map_index(mx, my)] = slot | (tile_entry & 0x0c00u);
                }
            }
        }
        *prev_x = tile_x;
        *prev_y = tile_y;
        *ready = 1;
    }

    if (is_sub) {
        REG_BG0HOFS_SUB = (ring_x * 8 + fine_x) & 511;
        REG_BG0VOFS_SUB = (ring_y * 8 + fine_y) & 255;
    } else {
        REG_BG1HOFS = (ring_x * 8 + fine_x) & 511;
        REG_BG1VOFS = (ring_y * 8 + fine_y) & 255;
    }
}


// ---------------------------------------------------------------------------
// Composition
// ---------------------------------------------------------------------------

// Remate cell (remate_sprites.h): frame `f` of direction `d` (0..7) with the anchor (hero feet) at (ax, ay).
// The pixels/runs live in the NitroFS buffer loaded by remate_start(). The cell is two actors: layer 0 (hero and enemy in the
// grip) and layer 1 (loose debris), each occluded by props at its own `depth`.
static void draw_remate_layer(uint16_t *buffer, int kind, int d, int f, int layer, int ax, int ay, int cam_x, int cam_y, int depth) {
    if (kind < 0 || kind >= REMATE_NUM_KINDS || d < 0 || d >= REMATE_NUM_DIRS) return;
    const RemateDirInfo *dnfo = &g_remate_dir_info[kind][d];
    const uint8_t *b = remate_layer_bounds(layer, f);
    int bw = b[2], bh = b[3];
    if (bw == 0 || bh == 0) return;
    int pitch = sprite_pitch(bw);
    const uint16_t *pix = remate_layer_pixels(layer);
    const uint16_t *runs = remate_layer_runs(layer);
    blit_stride(buffer, pix, runs, pitch, bw, bh,
                ax - dnfo->anchor_x + b[0], ay - dnfo->anchor_y + b[1],
                cam_x, cam_y, depth);
}

// Depth of a layer of the running remate cell: the hero's final feet row plus the baked offset (remate_sprites.h).
static int remate_layer_depth(int ay, int layer) {
    return ay + g_remate_depth[remate_kind()][remate_dir()][remate_frame()][layer];
}

// Combo de puñetazos (punch.h): el fotograma del golpe en curso, anclado a los pies como el andar. La celda del
// lab es 48x48 y la fila de pies de cada golpe/dirección está en g_punch_ground_anchor.
//
// Andando, el clip del golpe se compone con el del andar: por encima de la cintura (PUNCH_WALK_SPLIT_V px sobre
// los pies) manda el golpe, por debajo manda el paseo en la dirección actual. Las dos celdas se alinean por el
// centro (x) y por su fila de pies, así que el corte es recto y los pies siguen el ritmo real del avance.
// Se recompone solo cuando cambia el fotograma de golpe o el de andar (no cada frame).
#define PUNCH_COMP_RUNS_HALFWORDS (PUNCH_CELL + 1 + PUNCH_CELL * ((PUNCH_CELL + 1) / 2) + 1)
static uint16_t s_comp_pix[PUNCH_CELL * PUNCH_CELL] __attribute__((aligned(4)));
static uint16_t s_comp_runs[PUNCH_COMP_RUNS_HALFWORDS] __attribute__((aligned(4)));
static int s_ck_move = -1, s_ck_pdir = -1, s_ck_pframe = -1;
static int s_ck_char = -1, s_ck_wdir = -1, s_ck_wframe = -1, s_ck_split = -1;

// Compone `pp`/`pb` (fotograma de la parte alta, celda 48x48 con la fila de pies en `anchor`) con el andar actual.
// `move`/`pdir`/`pframe` identifican el fotograma de la parte alta para la cache (el rezo usa move = -2).
static void compose_walk_upper(int move, int pdir, int pframe, const uint16_t *pp, const uint8_t *pb, int anchor) {
    const int char_id = hero_cid(), wdir = s_player.dir, wframe = s_player.frame;
    if (move == s_ck_move && pdir == s_ck_pdir && pframe == s_ck_pframe &&
        char_id == s_ck_char && wdir == s_ck_wdir && wframe == s_ck_wframe && PUNCH_WALK_SPLIT_V == s_ck_split) return;
    s_ck_move = move; s_ck_pdir = pdir; s_ck_pframe = pframe;
    s_ck_char = char_id; s_ck_wdir = wdir; s_ck_wframe = wframe; s_ck_split = PUNCH_WALK_SPLIT_V;
    if (!pb || !pp) return;
    const uint8_t *wb = g_character_frame_bounds[char_id][wdir][wframe];
    const uint16_t *wp = character_frame_ptr(char_id, wdir, wframe);
    const int ppitch = sprite_pitch(pb[2]);
    const int wpitch = sprite_pitch(wb[2]);
    const int ws = g_characters[char_id].sprite_w;
    const int xoff = (PUNCH_CELL - ws) / 2;                 // la celda del andar es mas estrecha: centrada
    const int yoff = anchor - s_char_ground_anchor[char_id][wdir];
    const int split_y = anchor - PUNCH_WALK_SPLIT_V;

    for (int i = 0; i < PUNCH_CELL * PUNCH_CELL; i++) s_comp_pix[i] = 0;
    // Tren superior: fotograma del golpe, tal cual (la celda del golpe ya es 48x48 y su anchor es el de la fila de pies).
    for (int y = 0; y < split_y; y++) {
        if (y < pb[1] || y >= pb[1] + pb[3]) continue;
        const uint16_t *srow = pp + (y - pb[1]) * ppitch;
        for (int x = 0; x < PUNCH_CELL; x++) {
            if (x < pb[0] || x >= pb[0] + pb[2]) continue;
            const uint16_t c = srow[x - pb[0]];
            if (c) s_comp_pix[y * PUNCH_CELL + x] = c;
        }
    }
    // Tren inferior: fotograma del andar, desplazado para que su fila de pies caiga en la del golpe.
    for (int y = split_y; y < PUNCH_CELL; y++) {
        const int wy = y - yoff;
        if (wy < wb[1] || wy >= wb[1] + wb[3]) continue;
        const uint16_t *srow = wp + (wy - wb[1]) * wpitch;
        for (int x = 0; x < PUNCH_CELL; x++) {
            const int wx = x - xoff;
            if (wx < wb[0] || wx >= wb[0] + wb[2]) continue;
            const uint16_t c = srow[wx - wb[0]];
            if (c) s_comp_pix[y * PUNCH_CELL + x] = c;
        }
    }
    // Tramos opacos por fila (formato de blit_stride): (bh + 1) offsets y luego x | (longitud << 8).
    uint16_t *dst = s_comp_runs + PUNCH_CELL + 1;
    for (int y = 0; y < PUNCH_CELL; y++) {
        s_comp_runs[y] = (uint16_t)(dst - s_comp_runs);
        const uint16_t *row = s_comp_pix + y * PUNCH_CELL;
        int x = 0;
        while (x < PUNCH_CELL) {
            while (x < PUNCH_CELL && row[x] == 0) x++;
            if (x >= PUNCH_CELL) break;
            const int start = x;
            while (x < PUNCH_CELL && row[x] != 0) x++;
            *dst++ = (uint16_t)(start | ((x - start) << 8));
        }
    }
    s_comp_runs[PUNCH_CELL] = (uint16_t)(dst - s_comp_runs);
    if ((dst - s_comp_runs) & 1) *dst = 0;
}

static void punch_compose_walk(void) {
    compose_walk_upper(punch_move(), punch_dir(), punch_frame(), punch_pixels(), punch_bounds(), punch_ground_anchor());
}

static void draw_punch(uint16_t *buffer, int cam_x, int cam_y) {
    const uint16_t *pix = punch_pixels();
    const uint8_t *b = punch_bounds();
    if (!pix || !b) return;
    const int px = player_screen_x(s_player.x, s_player.y);
    const int py = player_screen_y(s_player.x, s_player.y);
    if (s_player.is_moving) {
        punch_compose_walk();
        blit_stride(buffer, s_comp_pix, s_comp_runs, PUNCH_CELL, PUNCH_CELL, PUNCH_CELL,
                    px - PUNCH_CELL / 2, py - punch_ground_anchor(),
                    cam_x, cam_y, s_draw_item_depth);
        return;
    }
    const int bw = b[2], bh = b[3];
    if (bw == 0 || bh == 0) return;
    blit_stride(buffer, pix, punch_runs(), sprite_pitch(bw), bw, bh,
                px - PUNCH_CELL / 2 + b[0], py - punch_ground_anchor() + b[1],
                cam_x, cam_y, s_draw_item_depth);
}

// Rezo del Glifo: el clip corazon_pray entero si el heroe esta parado; andando, la parte alta del rezo sobre las piernas
// del andar (la misma composicion que los punetazos).
static void draw_pray(uint16_t *buffer, int cam_x, int cam_y) {
    const uint16_t *pix = glifo_pray_pixels();
    const uint8_t *b = glifo_pray_bounds();
    if (!pix || !b || b[2] == 0 || b[3] == 0) return;
    const int px = player_screen_x(s_player.x, s_player.y);
    const int py = player_screen_y(s_player.x, s_player.y);
    if (s_player.is_moving) {
        compose_walk_upper(-2, glifo_pray_dir(), glifo_pray_frame(), pix, b, glifo_pray_anchor());
        blit_stride(buffer, s_comp_pix, s_comp_runs, PUNCH_CELL, PUNCH_CELL, PUNCH_CELL,
                    px - PUNCH_CELL / 2, py - glifo_pray_anchor(), cam_x, cam_y, s_draw_item_depth);
        return;
    }
    blit_stride(buffer, pix, glifo_pray_runs(), sprite_pitch(b[2]), b[2], b[3],
                px - PUNCH_CELL / 2 + b[0], py - glifo_pray_anchor() + b[1],
                cam_x, cam_y, s_draw_item_depth);
}

// Gesto de Elias al encadenar (levgesto.c): el clip entero, siempre parado (en cuanto anda se corta). Fuera de ITCM, una sola llamada
// desde draw_player. Devuelve 1 si ha dibujado al heroe.
__attribute__((noinline)) static int draw_levgesto(uint16_t *buffer, int cam_x, int cam_y) {
    const uint16_t *pix = levgesto_pixels();
    const uint8_t *b = levgesto_bounds();
    if (!pix || !b) return 0;
    if (b[2] == 0 || b[3] == 0) return 1;
    const int px = player_screen_x(s_player.x, s_player.y);
    const int py = player_screen_y(s_player.x, s_player.y);
    blit_stride(buffer, pix, levgesto_runs(), sprite_pitch(b[2]), b[2], b[3],
                px - PUNCH_CELL / 2 + b[0], py - levgesto_ground_anchor() + b[1],
                cam_x, cam_y, s_draw_item_depth);
    return 1;
}

static void draw_player(uint16_t *buffer, int cam_x, int cam_y) {
    if (remate_active()) {
        int ax, ay;
        remate_origin(&ax, &ay);
        const int k = remate_kind(), d = remate_dir(), f = remate_frame();
        const int dep0 = remate_layer_depth(ay, 0), dep1 = remate_layer_depth(ay, 1);
        if (dep1 < dep0) draw_remate_layer(buffer, k, d, f, 1, ax, ay, cam_x, cam_y, dep1);   // debris behind the pair: first
        draw_remate_layer(buffer, k, d, f, 0, ax, ay, cam_x, cam_y, dep0);
        if (dep1 >= dep0) draw_remate_layer(buffer, k, d, f, 1, ax, ay, cam_x, cam_y, dep1);  // debris nearer: over the pair
        return;
    }
    if (glifo_busy() && glifo_pray_pixels()) { draw_pray(buffer, cam_x, cam_y); return; }
    if (levgesto_active() && draw_levgesto(buffer, cam_x, cam_y)) return;
    if (punch_active()) { draw_punch(buffer, cam_x, cam_y); return; }
    int px = player_screen_x(s_player.x, s_player.y);
    int py = player_screen_y(s_player.x, s_player.y);

    const int clip = s_hero_clip_frame;
    const uint8_t *b = clip >= 0 ? g_player_shot_frame_bounds[s_player.dir][clip]
                                 : g_character_frame_bounds[hero_cid()][s_player.dir][s_player.frame];
    int bw = b[2];
    int bh = b[3];
    if (bw == 0 || bh == 0) return;
    int min_x = b[0];
    int min_y = b[1];

    int sw = clip >= 0 ? HERO_SHOT_SPRITE_W : g_characters[hero_cid()].sprite_w;
    // The shot clip has its own cell and feet row (same world scale as the walk), so the feet stay put when switching clips.
    int anchor = clip >= 0 ? g_player_shot_ground_anchors[s_player.dir]
                           : s_char_ground_anchor[hero_cid()][s_player.dir];
    const uint16_t *frame = clip >= 0
        ? &g_player_shot_frames[g_player_shot_frame_offsets[s_player.dir][clip]]
        : character_frame_ptr(hero_cid(), s_player.dir, s_player.frame);
    const uint16_t *runs = clip >= 0
        ? &g_player_shot_runs[g_player_shot_run_offsets[s_player.dir][clip]]
        : character_runs_ptr(hero_cid(), s_player.dir, s_player.frame);
#if CAMP_SCENE
    if (camp_active() && clip < 0 && hero_cid() == CHAR_HERO) {
        // The camp walk lit by the bonfire (8 baked variants in NitroFS); same cell, scale and feet row as the dungeon walk.
        const CampHeroFrame *chf = camp_hero_frame(TO_INT(s_player.x), TO_INT(s_player.y), s_player.dir, s_player.frame);
        if (chf) {
            b = chf->bounds;
            bw = b[2]; bh = b[3];
            if (bw == 0 || bh == 0) return;
            min_x = b[0]; min_y = b[1];
            anchor = chf->anchor;
            frame = chf->pix;
            runs = chf->runs;
        }
    }
#endif
    int pitch = sprite_pitch(bw);
    if (g_player_state.invuln_timer > 0 && ((g_player_state.invuln_timer >> 2) & 1) && !remate_approaching()) {
        // Hit feedback: red flash while the i-frames run (not during the remate dash).
        static uint16_t s_tint[HERO_SHOT_SPRITE_W * HERO_SHOT_SPRITE_H] __attribute__((aligned(4)));   // largest hero cell
        for (int y = 0; y < bh; y++) {
            for (int x = 0; x < bw; x++) {
                uint16_t c = frame[y * pitch + x];
                if (c & BIT(15)) {
                    int red = (c & 31) + 14, green = ((c >> 5) & 31) >> 1, blue = ((c >> 10) & 31) >> 1;
                    if (red > 31) red = 31;
                    c = (uint16_t)(red | (green << 5) | (blue << 10) | BIT(15));
                }
                s_tint[y * pitch + x] = c;
            }
        }
        frame = s_tint;
    } else if (remate_invuln() > 0 && ((remate_invuln() >> 2) & 1)) {
        // Post-remate invulnerability: soft warm ivory pulse (distinct from red hit flash).
        frame = sprite_wax_glow(frame, runs, pitch, bw, bh, 2);
    } else {
        const int lt = weapons_llaga_tint();                // Llaga Abierta B: the hero pales toward bone as the fifths drop
        if (lt > 0) frame = sprite_glow(frame, runs, pitch, bw, bh, lt);
    }
    blit_stride(buffer, frame, runs, pitch, bw, bh,
                px - sw / 2 + min_x, py - anchor + min_y,
                cam_x, cam_y, s_draw_item_depth);
}

static void draw_hit_spark(uint16_t *buffer, int x, int y, int cam_x, int cam_y, int phase) {
    uint16_t cyan = RGB15(9, 25, 31) | BIT(15);
    uint16_t ivory = RGB15(31, 28, 20) | BIT(15);
    for (int d = -3; d <= 3; d++) {
        int bx = x + d - cam_x, by = y - cam_y;
        if (bx >= 0 && bx < SCREEN_W && by >= 0 && by < SCREEN_H &&
            !occlusion_blocks_pixel(x + d, y, s_draw_item_depth))
        { buffer[by * SCREEN_W + bx] = ((d + phase) & 1) ? cyan : ivory; dirty_row(by, bx, bx + 1); }
        bx = x - cam_x; by = y + d - cam_y;
        if (bx >= 0 && bx < SCREEN_W && by >= 0 && by < SCREEN_H &&
            !occlusion_blocks_pixel(x, y + d, s_draw_item_depth))
        { buffer[by * SCREEN_W + bx] = ((d + phase) & 1) ? ivory : cyan; dirty_row(by, bx, bx + 1); }
    }
}

// A blow that rebounds (Padre Anselmo untouchable, a farol): a bigger spark than a hit, an X with a cross, ivory and amber, fading over
// the hit timer. No damage number: the body is not hurt.
__attribute__((noinline)) static void draw_bounce_spark(uint16_t *buffer, int x, int y, int cam_x, int cam_y, int phase) {
    const uint16_t ivory = RGB15(31, 29, 21) | BIT(15), amber = RGB15(28, 20, 8) | BIT(15);
    const int r = 2 + phase;                                     // opens as the timer runs out (hit_timer counts down 8..1)
    const int span = r > 8 ? 8 : r;
    for (int d = -span; d <= span; d++) {
        for (int k = 0; k < 4; k++) {
            const int wx = x + (k == 0 ? d : k == 1 ? 0 : k == 2 ? d : -d), wy = y + (k == 0 ? 0 : k == 1 ? d : d);
            const int sx = wx - cam_x, sy = wy - cam_y;
            if ((unsigned)sy >= SCREEN_H || (unsigned)sx >= SCREEN_W || occlusion_blocks_pixel(wx, wy, s_draw_item_depth)) continue;
            buffer[sy * SCREEN_W + sx] = ((d + k) & 1) ? ivory : amber;
            dirty_row(sy, sx, sx + 1);
        }
    }
}

// Wall jam of the Cireneo (DESIGN.md, "Atasco en tres tiempos", impact): a few wood splinters (3x2) and dust puffs (3x3)
// leave the contact point (the cross tip, ahead of the body along the locked charge direction), fly back from the wall
// and drop to the ground in about 10 frames. Pure function of the age, no state. Muted umber / ash colours (FX_SH_* family).
static void draw_jam_debris(uint16_t *buffer, int cx, int cy, int age, int aim_x, int aim_y, int cam_x, int cam_y) {
    // per piece: sideways speed (1/8 px per frame), launch speed (1/8 px per frame, up positive), size (3 splinter, 2 dust)
    static const int8_t part[6][3] = {
        { -14, 20, 3 }, { 10, 26, 3 }, { -22, 14, 3 }, { 18, 16, 3 }, { -6, 10, 2 }, { 8, 8, 2 }
    };
    if (age < 0 || age > 13) return;
    for (int i = 0; i < 6; i++) {
        int px = cx + ((part[i][0] * age) >> 3) - ((aim_x * age) >> 6);
        int py = cy - ((part[i][1] * age) >> 3) + ((age * age) >> 2) - ((aim_y * age) >> 6);
        if (py > cy + 8) py = cy + 8;                          // lands and rests until it fades
        int w = part[i][2];
        int h = w == 3 ? 2 : 2;
        uint16_t col = (w == 3 ? (age < 8 ? RGB15(24, 15, 7) : RGB15(15, 8, 5)) : (age < 8 ? RGB15(22, 20, 18) : RGB15(17, 15, 13))) | BIT(15);
        for (int yy = 0; yy < h; yy++) {
            for (int xx = 0; xx < w; xx++) {
                int sx = px + xx - cam_x;
                int sy = py + yy - cam_y;
                if (sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H) {
                    buffer[sy * SCREEN_W + sx] = col;
                    dirty_row(sy, sx, sx + 1);
                }
            }
        }
    }
}

// Single sober ember pulse behind the Cireneo cross when locking the charge direction (DESIGN-ROGUELIKE.md 6.9.1).
static void draw_telegraph_pulse(uint16_t *buffer, int cx, int cy, int state_timer, int cam_x, int cam_y) {
    if (state_timer < 10 || state_timer > 24) return;
    static const int8_t dirs[8][2] = {
        { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 },
        { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 }
    };
    int age = 24 - state_timer;               // 0..14
    int r_start = 6 + (age >> 1);             // 6..13 px
    uint16_t col = (age < 7) ? RGB15(20, 11, 6) : RGB15(13, 6, 3);
    for (int d = 0; d < 8; d++) {
        int dx = dirs[d][0];
        int dy = dirs[d][1];
        // Diagonal rays use ~7/10 scale so the ring reads circular.
        int scale = (dx != 0 && dy != 0) ? 7 : 10;
        for (int step = 0; step < 3; step++) {
            int r = r_start + step;
            int px = cx + (dx * r * scale) / 10;
            int py = cy + (dy * r * scale) / 10;
            int sx = px - cam_x;
            int sy = py - cam_y;
            if (sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H &&
                !occlusion_blocks_pixel(px, py, s_draw_item_depth)) {
                buffer[sy * SCREEN_W + sx] = col;
                dirty_row(sy, sx, sx + 1);
            }
        }
    }
}

// ---- Levantar: how a raised ally is told apart from a live enemy (DESIGN.md 18, option A: dead wax) ----
// A · dead wax: the body goes to cold, dirty wax, an ash green-grey darker than the living one (shading kept through the luma).
// dark: under the aura of a raised Super Monja the Monja de cera (no spider art) goes darker still (lev_tier3.c).
static const uint16_t *sprite_wax_dead(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh, int dark) {
    if (pitch * bh > 64 * 64) return src;
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int l = ((int)(c & 31) + 2 * (int)((c >> 5) & 31) + (int)((c >> 10) & 31)) >> 2;
                if (dark) l = (l * 11) >> 4;
                s_tint_buf[y * pitch + x] = (uint16_t)(((l * 17) >> 5) | (((l * 21) >> 5) << 5) | (((l * 17) >> 5) << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// What draw_enemy needs of an enemy's Levantar state, gathered in one call outside ITCM (one veneer, not four).
typedef struct { int hidden, lean, dark; unsigned char dead_wax, is_ally; } LkEnemyView;
__attribute__((noinline)) static void lk_enemy_view(const Enemy *e, int bh, LkEnemyView *v) {
    const int slot = (int)(e - g_enemies);
    v->dead_wax = slot < MAX_ENEMIES && g_enemy_ally[slot];
    v->dark = lev_tier3_dark(slot);
    v->hidden = allies_hidden_rows(slot, bh);
    v->is_ally = (unsigned char)allies_is_ally(e, g_enemies);
    v->lean = chains_lean(slot);
}

// End of the actors' pass: chains and auras in one call outside ITCM.
__attribute__((noinline)) static void lk_render_end(uint16_t *buffer, int cam_x, int cam_y) {
    chains_end(buffer);
    lev_auras_draw(buffer, cam_x, cam_y);
}

// Paints a body (or its outline ring) with the lean of a chained ally: rows of 3 sheared, head ahead, feet in place.
// bh: rows of the picture; lean_h: rows of the body (the shear is measured on it); rowoff: picture row minus body row.
__attribute__((noinline)) static void lk_draw_sheared(uint16_t *buffer, const uint16_t *frame, const uint16_t *runs, int pitch, int bw, int bh,
                            int left, int top, int lean, int lean_h, int rowoff, int cam_x, int cam_y) {
    if (lean) {
        for (int r0 = 0; r0 < bh; r0 += 3) {
            const int r1 = r0 + 3 < bh ? r0 + 3 : bh;
            s_blit_band0 = r0; s_blit_band1 = r1;
            const int shift = (lean * (lean_h - 1 - (((r0 + r1) >> 1) - rowoff))) / 256;
            blit_stride(buffer, frame, runs, pitch, bw, bh, left + shift, top, cam_x, cam_y, s_draw_item_depth);
        }
        s_blit_band0 = 0; s_blit_band1 = 0x7FFFFFFF;
    } else
        blit_stride(buffer, frame, runs, pitch, bw, bh, left, top, cam_x, cam_y, s_draw_item_depth);
}

// Padre Anselmo (M4, DESIGN.md): the body of the Ojo in another tone, a pale desaturated ivory (never a primary). Same buffer and limits as sprite_tint.
__attribute__((noinline)) static const uint16_t *sprite_hue(const uint16_t *src, const uint16_t *runs, int pitch, int bw, int bh) {
    if (pitch * bh > 64 * 64) return src;
    for (int y = 0; y < bh; y++) {
        const uint16_t *rr = runs + runs[y], *rend = runs + runs[y + 1];
        for (; rr < rend; rr++) {
            int a = *rr & 0xFF, n = *rr >> 8;
            for (int x = a; x < a + n; x++) {
                uint32_t c = src[y * pitch + x];
                int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
                const int gray = (r + g + b) / 3;
                r = gray + (gray >> 1) + 5;               // pale bone-ivory alb (the Ojo is dark brown-red): reads at a glance against the floor, never neon
                g = gray + (gray >> 2) + 4;
                b = gray - (gray >> 3) + 3;
                if (r > 31) r = 31;
                if (g > 31) g = 31;
                if (b > 31) b = 31;
                s_tint_buf[y * pitch + x] = (uint16_t)(r | (g << 5) | (b << 10) | BIT(15));
            }
        }
    }
    return s_tint_buf;
}

// Farol de Absolucion (Padre Anselmo, M4): the candelabro de pie of the decorations as a still prop with life (farol_sprite.h). Its feet are
// the ground point; three small muted flames flicker above the candles while it stands. A blow that lands leaves the hit spark.
__attribute__((noinline)) static void draw_farol(uint16_t *buffer, const Enemy *e, int cam_x, int cam_y) {
    const int px = player_screen_x(e->x, e->y), py = player_screen_y(e->x, e->y);
    const int left = px - FAROL_W / 2, top = py - FAROL_H + 3;
    blit_stride(buffer, g_farol_frame.pix, g_farol_frame.runs, g_farol_frame.pitch, g_farol_frame.w, g_farol_frame.h, left, top, cam_x, cam_y, s_draw_item_depth);   // values from another unit: constants would make the compiler clone blit_stride in ITCM (+3.7 KB)
    static const uint16_t c_flame = RGB15(24, 17, 6) | BIT(15), c_tip = RGB15(29, 24, 12) | BIT(15);
    for (int i = 0; i < FAROL_N_FLAMES; i++) {
        const int ph = (int)(s_frame_index >> 2) + i * 5 + (int)(e - g_enemies);
        const int hgt = 3 + ((ph & 3) == 0 ? 1 : 0) - ((ph % 7) == 0 ? 1 : 0);
        for (int j = 0; j < hgt; j++) {
            const int wy = top + g_farol_flames[i][1] - 1 - j, wx = left + g_farol_flames[i][0];
            const int sy = wy - cam_y, sx = wx - cam_x;
            if ((unsigned)sy >= SCREEN_H || (unsigned)sx >= SCREEN_W || occlusion_blocks_pixel(wx, wy, s_draw_item_depth)) continue;
            buffer[sy * SCREEN_W + sx] = j == hgt - 1 ? c_tip : c_flame;
            dirty_row(sy, sx, sx + 1);
        }
    }
    if (e->hit_timer > 0) { draw_hit_spark(buffer, px, py - 14, cam_x, cam_y, e->hit_timer); draw_bounce_spark(buffer, px, py - 14, cam_x, cam_y, 9 - e->hit_timer); }
}

static void draw_enemy(uint16_t *buffer, const Enemy *e, int cam_x, int cam_y) {
    if (e->home_flags & ENEMY_HOME_FAROL) { draw_farol(buffer, e, cam_x, cam_y); return; }
    if (e->state == ENEMY_STATE_REMATE && remate_active()) return;   // the remate cell draws it (with the hero); during the dash it stands here
    if (!chars_ready(e->char_id)) return;                            // art not in the room pool and it did not fit: skip it
    int px = player_screen_x(e->x, e->y);
    int py = player_screen_y(e->x, e->y);

    int is_telegraph = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_TELEGRAPH);
    int is_charge = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_CHARGE);
    int is_jam = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_STUNNED && e->charge_hit == CHARGER_JAMMED);
    if (is_jam) {
        int jam_age = CHARGER_STUN_WALL_FRAMES - e->state_timer;
        // contact point: ~22 px ahead of the body along the charge, at cross height (aim_dir is 8.8 in ground metric)
        draw_jam_debris(buffer, px + ((e->aim_dir_x * 16) >> 8), py - 12 + ((e->aim_dir_y * 16) >> 8), jam_age, e->aim_dir_x, e->aim_dir_y, cam_x, cam_y);
    }
    if (is_telegraph) {
        draw_telegraph_pulse(buffer, px, py - 18, e->state_timer, cam_x, cam_y);
        if (e->state_timer <= 10 && (e->state_timer & 2)) px += 1;
    }

    int tf = (e->frame == 1);
    // Wall jam frames come from clips already in the pool: impact = charge lunge, struggle = braced telegraph / charge shake,
    // release = walk steps (cross back on the shoulder). source 0 charge, 1 telegraph, 2 walk.
    static const uint8_t jam_map[7][2] = { {0,3}, {0,2}, {1,0}, {0,1}, {1,0}, {2,2}, {2,4} };
    int jsrc = is_jam ? jam_map[e->frame < 7 ? e->frame : 6][0] : 0;
    int jidx = is_jam ? jam_map[e->frame < 7 ? e->frame : 6][1] : 0;
    int cf = e->frame & (CHARGER_CHARGE_NUM_FRAMES - 1);
    int oc = ojo_clip(e);                                  // Ojo: walk (CHAR_OJO slot), look loop or sentence gesture
    int of = ojo_clip_frame(e, oc);
    int ac = abanderado_clip(e);
    int af = abanderado_clip_frame(e, ac);
    const uint8_t *b = oc == CLIP_OJO_SENTENCE ? g_ojo_sentence_frame_bounds[e->dir][of]
                     : oc == CLIP_OJO_LOOK     ? g_ojo_look_frame_bounds[e->dir][of]
                     : ac == CLIP_ABANDERADO_POINT ? g_abanderado_point_frame_bounds[e->dir][af]
                     : is_jam                         ? (jsrc == 0 ? g_charger_charge_frame_bounds[e->dir][jidx] : jsrc == 1 ? g_charger_telegraph_frame_bounds[e->dir][0] : g_character_frame_bounds[CHAR_CHARGER][e->dir][jidx])
                     : (is_telegraph && e->frame == 0) ? g_character_frame_bounds[CHAR_CHARGER][e->dir][0]
                     : (is_telegraph && tf)           ? g_charger_telegraph_frame_bounds[e->dir][0]
                     : (is_telegraph || is_charge)    ? g_charger_charge_frame_bounds[e->dir][is_telegraph ? 0 : cf]
                                                      : g_character_frame_bounds[e->char_id][e->dir][e->frame];
    CampSprite cs;
    const int is_camp = (e->type == ENEMY_TYPE_CAMPANERO) && campanero_sprite_get(e->kneel, e->dir, e->frame & 7, &cs);
    if (is_camp) b = cs.bounds;
    int bw = b[2];
    int bh = b[3];
    if (bw == 0 || bh == 0) return;
    int min_x = b[0];
    int min_y = b[1];

    int sw = g_characters[e->char_id].sprite_w;
    int sh = g_characters[e->char_id].sprite_h;
    const uint16_t *frame = is_camp ? cs.pix : oc == CLIP_OJO_SENTENCE ? &g_ojo_sentence_frames[g_ojo_sentence_frame_offsets[e->dir][of]]
        : oc == CLIP_OJO_LOOK ? &g_ojo_look_frames[g_ojo_look_frame_offsets[e->dir][of]]
        : ac == CLIP_ABANDERADO_POINT ? &g_abanderado_point_frames[g_abanderado_point_frame_offsets[e->dir][af]]
        : is_jam ? (jsrc == 0 ? &g_charger_charge_frames[g_charger_charge_frame_offsets[e->dir][jidx]] : jsrc == 1 ? &g_charger_telegraph_frames[g_charger_telegraph_frame_offsets[e->dir][0]] : character_frame_ptr(CHAR_CHARGER, e->dir, jidx))
        : (is_telegraph && e->frame == 0)
        ? character_frame_ptr(CHAR_CHARGER, e->dir, 0)
        : (is_telegraph && tf)
        ? &g_charger_telegraph_frames[g_charger_telegraph_frame_offsets[e->dir][0]]
        : (is_telegraph || is_charge)
        ? &g_charger_charge_frames[g_charger_charge_frame_offsets[e->dir][is_telegraph ? 0 : cf]]
        : character_frame_ptr(e->char_id, e->dir, e->frame);
    const uint16_t *runs = is_camp ? cs.runs : oc == CLIP_OJO_SENTENCE ? &g_ojo_sentence_runs[g_ojo_sentence_run_offsets[e->dir][of]]
        : oc == CLIP_OJO_LOOK ? &g_ojo_look_runs[g_ojo_look_run_offsets[e->dir][of]]
        : ac == CLIP_ABANDERADO_POINT ? &g_abanderado_point_runs[g_abanderado_point_run_offsets[e->dir][af]]
        : is_jam ? (jsrc == 0 ? &g_charger_charge_runs[g_charger_charge_run_offsets[e->dir][jidx]] : jsrc == 1 ? &g_charger_telegraph_runs[g_charger_telegraph_run_offsets[e->dir][0]] : character_runs_ptr(CHAR_CHARGER, e->dir, jidx))
        : (is_telegraph && e->frame == 0)
        ? character_runs_ptr(CHAR_CHARGER, e->dir, 0)
        : (is_telegraph && tf)
        ? &g_charger_telegraph_runs[g_charger_telegraph_run_offsets[e->dir][0]]
        : (is_telegraph || is_charge)
        ? &g_charger_charge_runs[g_charger_charge_run_offsets[e->dir][is_telegraph ? 0 : cf]]
        : character_runs_ptr(e->char_id, e->dir, e->frame);

    int leo_pulse = 0;
    LkEnemyView lv;
    lk_enemy_view(e, bh, &lv);
    if (e->type == ENEMY_TYPE_PARROCO && e->gesture > 0 && sprite_pitch(bw) * bh <= 64 * 64) {   // the Ray broke on it: wax-white flash
        frame = sprite_wax_flash(frame, runs, sprite_pitch(bw), bw, bh);
    } else if (e->home_flags & ENEMY_HOME_ANSELMO) {      // Padre Anselmo: the Ojo's body in his own tone
        frame = sprite_hue(frame, runs, sprite_pitch(bw), bw, bh);
    } else if (e->state == ENEMY_STATE_SUSPENDED && !(e->home_flags & ENEMY_HOME_SHELL)) {   // Viatico: drained, it loses colour
        frame = sprite_fade(frame, runs, sprite_pitch(bw), bw, bh, e->suspend_timer <= SUSPEND_FRAMES / 2);
    } else if (e->state == ENEMY_STATE_WOBBLE || (leo_pulse = enc_scene_pulse((int)(e - g_enemies)))) {   // reeling (or Sor Leonor's heartbeat before her bridge): warm pulse, never white
        int ph = (e->state_timer >> 1) & 7;
        frame = sprite_wax_glow(frame, runs, sprite_pitch(bw), bw, bh, leo_pulse ? leo_pulse : ph < 4 ? ph + 1 : 8 - ph);   // period 16 frames, triangle 0..4
    }
    else if (lv.dead_wax) {   // Levantar A: dead wax
        frame = sprite_wax_dead(frame, runs, sprite_pitch(bw), bw, bh, lv.dark);
    }
    else if (e->burning) {                               // burning: darkened, dried-blood red
        frame = sprite_tint(frame, runs, sprite_pitch(bw), bw, bh, 0);
    } else {
        const int ct = weapons_consume_tint((int)(e - g_enemies));   // Auto de Fe: the tint fades as the burn is consumed
        if (ct > 0) frame = sprite_tint(frame, runs, sprite_pitch(bw), bw, bh, ct - 1);
    }
    int draw_bh = bh;
    int draw_y_off = 0;
    {   // Levantar: an ally comes up out of its puddle when raised and sinks into the floor in its last seconds
        const int hidden = lv.hidden;
        if (hidden >= bh) return;
        if (hidden > 0) { draw_bh = bh - hidden; draw_y_off = hidden; }
    }
    if (e->type == ENEMY_TYPE_MONAGUILLO && e->state == ENEMY_STATE_EMERGE && !lv.is_ally) {
        int emerged = (bh * (MONAGUILLO_EMERGE_FRAMES - e->state_timer)) / MONAGUILLO_EMERGE_FRAMES;
        if (emerged <= 0) return;
        if (emerged < bh) {
            draw_bh = emerged;
            draw_y_off = bh - emerged;
        }
    }
    const int lean = lv.lean;
    const int body_left = px - sw / 2 + min_x;
    const int body_top = py - s_char_ground_anchor[e->char_id][e->dir] + min_y + draw_y_off;
    lk_draw_sheared(buffer, frame, runs, sprite_pitch(bw), bw, draw_bh, body_left, body_top, lean, draw_bh, 0, cam_x, cam_y);
    if (e->char_id == CHAR_OJO)
        enemy_ojo_mouth_glow_render(buffer, e, (int)(e - g_enemies), cam_x, cam_y, s_draw_item_depth);
#if !ENCOUNTERS_PROTO                     // the encuentros variant shows the boss mode bar instead (boss.c)
    if (e->type == ENEMY_TYPE_ABANDERADO && e->max_hp > 0) {
        const int bar_w = 28;
        const int bar_h = 3;
        int bx0 = px - bar_w / 2 - cam_x;
        int by0 = py - 56 - cam_y;
        int fill_w = (e->hp * bar_w) / e->max_hp;
        if (e->hp > 0 && fill_w < 1) fill_w = 1;
        if (fill_w > bar_w) fill_w = bar_w;
        const uint16_t c_border = RGB15(2, 2, 2) | BIT(15);
        const uint16_t c_bg = RGB15(5, 3, 3) | BIT(15);
        const uint16_t c_fill = RGB15(20, 4, 4) | BIT(15);
        for (int ry = -1; ry <= bar_h; ry++) {
            int sy = by0 + ry;
            if ((unsigned)sy >= SCREEN_H) continue;
            int x_start = bx0 - 1 < 0 ? 0 : bx0 - 1;
            int x_end = bx0 + bar_w + 1 > SCREEN_W ? SCREEN_W : bx0 + bar_w + 1;
            if (x_start < x_end) dirty_row(sy, x_start, x_end);
            for (int rx = -1; rx <= bar_w; rx++) {
                int sx = bx0 + rx;
                if ((unsigned)sx >= SCREEN_W) continue;
                if (occlusion_blocks_pixel(sx + cam_x, sy + cam_y, s_draw_item_depth)) continue;
                uint16_t col = (ry < 0 || ry >= bar_h || rx < 0 || rx >= bar_w) ? c_border
                             : (rx < fill_w) ? c_fill : c_bg;
                buffer[sy * SCREEN_W + sx] = col;
            }
        }
    }
#endif
    if (e->hit_timer > 0) {
        draw_hit_spark(buffer, px, py - ((e->type == ENEMY_TYPE_CAMPANERO ? 60 : sh) * 3) / 5, cam_x, cam_y, e->hit_timer);
        if (enc_anselmo_bounces(e)) draw_bounce_spark(buffer, px, py - (sh * 3) / 5, cam_x, cam_y, 9 - e->hit_timer);   // the rebound of the untouchable Padre Anselmo
    }
}

// A dying Exvoto (DESIGN.md 17.2): the sprite it died with sinks into the floor, feet first. The lowest
// rows are cut as it goes down and the rest moves down with them, so it ends flush with the puddle.
static void draw_melt(uint16_t *buffer, const ExvotoMelt *m, int cam_x, int cam_y) {
    if (!chars_ready(m->char_id)) return;
    int px = player_screen_x(m->x, m->y);
    int py = player_screen_y(m->x, m->y);
    const uint8_t *b = g_character_frame_bounds[m->char_id][m->dir][m->frame];
    int bw = b[2];
    int bh = b[3];
    if (bw == 0 || bh == 0) return;
    int hidden = exvoto_melt_hidden_rows(m, bh);
    int visible = bh - hidden;
    if (visible <= 0) return;
    int sw = g_characters[m->char_id].sprite_w;
    const uint16_t *mframe = character_frame_ptr(m->char_id, m->dir, m->frame);
    const uint16_t *mruns = character_runs_ptr(m->char_id, m->dir, m->frame);
    if (m->corpse) mframe = sprite_wax_dead(mframe, mruns, sprite_pitch(bw), bw, bh, 0);   // a raised ally melts as the dead wax it was
    blit_stride(buffer, mframe, mruns,
                sprite_pitch(bw), bw, visible,
                px - sw / 2 + b[0], py - s_char_ground_anchor[m->char_id][m->dir] + b[1] + hidden,
                cam_x, cam_y, s_draw_item_depth);
}

// The two wax halves the finisher leaves on the floor (last frame of the cell without the hero), blinking out.
static void draw_remate_remnant(uint16_t *buffer, int cam_x, int cam_y) {
    int kind, ax, ay, d, visible;
    if (!remate_remnant(&kind, &ax, &ay, &d, &visible) || !visible) return;
    const RemateKindInfo *nfo = &g_remate_kind_info[kind];
    if (!nfo->has_remnant) return;
    draw_remate_layer(buffer, kind, d, nfo->remnant_frame, 0, ax, ay, cam_x, cam_y, s_draw_item_depth);
}

static void bone_effect_pixel(uint16_t *buffer, int x, int y, int cam_x, int cam_y, uint16_t color) {
    int sx = x - cam_x, sy = y - cam_y;
    if (sx >= 0 && sx < SCREEN_W && sy >= 0 && sy < SCREEN_H &&
        !occlusion_blocks_pixel(x, y, s_draw_item_depth))
        { buffer[sy * SCREEN_W + sx] = color; dirty_row(sy, sx, sx + 1); }
}

static void draw_death_chunk(uint16_t *buffer, const DeathChunk *chunk, int cam_x, int cam_y) {
    int cx = player_screen_x(chunk->x, chunk->y);
    int ground_y = player_screen_y(chunk->x, chunk->y);
    bone_effect_pixel(buffer, cx, ground_y + 2, cam_x, cam_y, RGB15(2, 2, 2) | BIT(15));
    int cy = ground_y - (chunk->z >> FIXED_SHIFT);
    int left = cx - DEATH_CHUNK_SIZE / 2 - cam_x;
    int top = cy - DEATH_CHUNK_SIZE / 2 - cam_y;
    if (left >= SCREEN_W || left + DEATH_CHUNK_SIZE <= 0 ||
        top >= SCREEN_H || top + DEATH_CHUNK_SIZE <= 0) return;

    for (int y = 0; y < DEATH_CHUNK_SIZE; y++) {
        int sy = top + y;
        if (sy < 0 || sy >= SCREEN_H) continue;
        for (int x = 0; x < DEATH_CHUNK_SIZE; x++) {
            int sx = left + x;
            uint16_t color = chunk->pixels[y * DEATH_CHUNK_SIZE + x];
            if (sx >= 0 && sx < SCREEN_W && (color & BIT(15)) &&
                !occlusion_blocks_pixel(cx - DEATH_CHUNK_SIZE / 2 + x,
                                        cy - DEATH_CHUNK_SIZE / 2 + y,
                                        s_draw_item_depth))
                { buffer[sy * SCREEN_W + sx] = color; dirty_row(sy, sx, sx + 1); }
        }
    }
}
// Zero n 32-bit words at p (4-byte aligned) with ARM STMIA bursts of 8 words; the tail (< 8 words)
// is written with single volatile word stores. Only 32-bit stores: VRAM ignores 8-bit writes.
__attribute__((target("arm"), optimize("O3"), noinline))
ITCM_CODE static void zero_words_burst(uint32_t *p, int n) {
    int bursts = n >> 3;
    if (bursts > 0) {
        uint32_t *q = p;
        int b = bursts;
        __asm__ __volatile__(
            "mov r2, #0\n\t"
            "mov r3, #0\n\t"
            "mov r4, #0\n\t"
            "mov r5, #0\n\t"
            "mov r6, #0\n\t"
            "mov r7, #0\n\t"
            "mov r8, #0\n\t"
            "mov r12, #0\n\t"
            "1:\n\t"
            "stmia %[q]!, {r2-r8, r12}\n\t"
            "subs %[b], %[b], #1\n\t"
            "bne 1b"
            : [q] "+r"(q), [b] "+r"(b)
            :
            : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r12", "memory", "cc");
        p = q;
        n &= 7;
    }
    volatile uint32_t *t = (volatile uint32_t *)p;
    while (n-- > 0) *t++ = 0;
}

// Zero the rows' painted spans (32-bit stores: VRAM ignores 8-bit writes) and forget them.
// Spans widen to even pixels; pixels outside a span are already zero.
__attribute__((target("arm"), optimize("O3,no-tree-loop-distribute-patterns"), noinline))
ITCM_CODE static void clear_dirty_spans(uint16_t *page, DirtySpan *spans) {
    for (int y = 0; y < SCREEN_H; y++) {
        int x0 = spans[y].x0, x1 = spans[y].x1;
        if (x0 >= x1) continue;
        spans[y].x0 = SCREEN_W;
        spans[y].x1 = 0;
        x0 &= ~1;
        x1 = (x1 + 1) & ~1;
        zero_words_burst((uint32_t *)&page[y * SCREEN_W + x0], (x1 - x0) >> 1);
    }
#if DIRTY_VERIFY
    const uint32_t *w = (const uint32_t *)page;
    uint32_t leaks = 0;
    for (int i = 0; i < SCREEN_W * SCREEN_H / 2; i++) {
        uint32_t v = w[i];
        leaks += ((v & 0xFFFFu) != 0) + ((v >> 16) != 0);
    }
    g_perf.dirty_leaks += leaks;
#endif
}

// Which shadow mask an actor shows this frame (hero shot clip, charger telegraph/charge frames
// included) and where its canvas sits in world space. Shared by the software and hardware paths.
typedef struct {
    const uint8_t *mask;
    const uint8_t *bounds;   // {x, y, w, h} of the cropped mask inside the canvas
    int left, top;           // world position of the canvas
} ShadowSel;

static int shadow_select(const DrawItem *it, ShadowSel *sel) {
    if (it->ref == -1 && remate_active()) {                   // baked shadow of the remate cell
        const int kind = remate_kind(), d = remate_dir(), f = remate_frame();
        const RemateDirInfo *dnfo = &g_remate_dir_info[kind][d];
        sel->mask = remate_shadow_mask();
        sel->bounds = remate_shadow_bounds(f);
        sel->left = it->cx + dnfo->shadow_ox - REMATE_SHADOW_CANVAS / 2;
        sel->top = it->cy + dnfo->shadow_oy - REMATE_SHADOW_CANVAS / 2;
        return 1;
    }
    if (it->ref == -1) {
        const int clip = s_hero_clip_frame;
        int shw = clip >= 0 ? PLAYER_SHADOW_W : g_characters[hero_cid()].shadow_w;
        int shh = clip >= 0 ? PLAYER_SHADOW_H : g_characters[hero_cid()].shadow_h;
        sel->mask = clip >= 0
            ? &g_player_shot_shadow_masks[g_player_shot_shadow_offsets[s_player.dir][clip]]
            : character_shadow_mask_ptr(hero_cid(), s_player.dir, s_player.frame);
        sel->bounds = clip >= 0 ? g_player_shot_shadow_bounds[s_player.dir][clip]
            : g_character_shadow_bounds[hero_cid()][s_player.dir][s_player.frame];
        sel->left = it->cx - shw / 2;
        sel->top = it->cy - shh / 2;
        return 1;
    }
    if (it->ref <= -2 && it->ref > -2 - MAX_ENEMIES) {
        const Enemy *e = &g_enemies[-2 - it->ref];
        if (e->state == ENEMY_STATE_REMATE && remate_active()) return 0;   // its shadow is baked in the remate cell
        if (e->home_flags & ENEMY_HOME_FAROL) return 0;                    // the farol is a prop: no actor shadow
        if (!chars_ready(e->char_id)) return 0;
        int shw = g_characters[e->char_id].shadow_w;
        int shh = g_characters[e->char_id].shadow_h;
        int is_telegraph = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_TELEGRAPH);
        int is_charge = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_CHARGE);
        int is_jam = (e->char_id == CHAR_CHARGER && e->state == ENEMY_STATE_STUNNED && e->charge_hit == CHARGER_JAMMED);   // wall jam: shadow of the charge[0] keyframe, like the telegraph
        is_telegraph |= is_jam;
        int cf = e->frame & (CHARGER_CHARGE_NUM_FRAMES - 1);
        int oc = ojo_clip(e);
        int of = ojo_clip_frame(e, oc);
        if (oc != CLIP_OJO_WALK) {
            sel->mask = oc == CLIP_OJO_SENTENCE ? &g_ojo_sentence_shadow_masks[g_ojo_sentence_shadow_offsets[e->dir][of]]
                                                : &g_ojo_look_shadow_masks[g_ojo_look_shadow_offsets[e->dir][of]];
            sel->bounds = oc == CLIP_OJO_SENTENCE ? g_ojo_sentence_shadow_bounds[e->dir][of]
                                                  : g_ojo_look_shadow_bounds[e->dir][of];
            sel->left = it->cx - shw / 2;
            sel->top = it->cy - shh / 2;
            return 1;
        }
        if (e->type == ENEMY_TYPE_CAMPANERO) {
            CampSprite cs;
            if (campanero_sprite_get(e->kneel, e->dir, e->frame & 7, &cs)) {
                sel->mask = cs.mask;
                sel->bounds = cs.sbounds;
                sel->left = it->cx - shw / 2;
                sel->top = it->cy - shh / 2;
                return 1;
            }
        }
        int ac = abanderado_clip(e);
        int af = abanderado_clip_frame(e, ac);
        if (ac == CLIP_ABANDERADO_POINT) {
            sel->mask = &g_abanderado_point_shadow_masks[g_abanderado_point_shadow_offsets[e->dir][af]];
            sel->bounds = g_abanderado_point_shadow_bounds[e->dir][af];
            sel->left = it->cx - shw / 2;
            sel->top = it->cy - shh / 2;
            return 1;
        }
        sel->mask = (is_telegraph && !is_jam && e->frame == 0) ? character_shadow_mask_ptr(CHAR_CHARGER, e->dir, 0)
                  : (is_telegraph || is_charge)     ? &g_charger_charge_shadow_masks[g_charger_charge_shadow_offsets[e->dir][is_telegraph ? 0 : cf]]
                                                    : character_shadow_mask_ptr(e->char_id, e->dir, e->frame);
        sel->bounds = (is_telegraph && !is_jam && e->frame == 0) ? g_character_shadow_bounds[CHAR_CHARGER][e->dir][0]
                    : (is_telegraph || is_charge)     ? g_charger_charge_shadow_bounds[e->dir][is_telegraph ? 0 : cf]
                                                      : g_character_shadow_bounds[e->char_id][e->dir][e->frame];
        sel->left = it->cx - shw / 2;
        sel->top = it->cy - shh / 2;
        return 1;
    }
    return 0;                // death chunks keep their own 1-pixel ground dot
}

// The camp scene (DESIGN.md: the claustro as its own room): the hero, the props and the bonfire glow,
// depth sorted by ground Y, with software shadows. No enemies, no weapons. It reuses render_screen's
// page/dirty machinery but none of the dungeon systems.
#if CAMP_SCENE
static void render_camp_screen(uint16_t *buffer, DirtySpan *spans, int cam_x, int cam_y, int sub_screen,
                               uint32_t *out_floor, uint32_t *out_shadow, uint32_t *out_blit) {
    camp_clear_page(buffer, spans, cam_x, cam_y);   // keeps the static wall frame on the page
    g_dirty_cur = spans;
    if (out_floor) *out_floor = 0;
    if (out_shadow) *out_shadow = 0;
    if (out_blit) *out_blit = 0;

    camp_render_floor(buffer, cam_x, cam_y);        // warm pool under the bonfire, under everything

    // Prop ground shadows (baked, 1 bpp) on the floor, before any actor: the same 50 %
    // darkening (apply_shadow_fast) as the actors and as the cathedral kit.
    {
        int nprops = camp_items_count(cam_x, cam_y);
        for (int i = 0; i < nprops; i++) {
            const uint8_t *mask;
            uint8_t bounds[4];
            int left, top;
            if (!camp_item_shadow(i, &mask, bounds, &left, &top)) continue;
            draw_shadow_mask(buffer, mask, bounds, left, top, cam_x, cam_y, camp_item_depth(i));
        }
    }

    int psx = player_screen_x(s_player.x, s_player.y);
    int psy = player_screen_y(s_player.x, s_player.y);

    // Player shadow (the walk sprite's baked mask): hardware OBJ windows when enabled, else software.
    // Walking in the camp the hero and his shadow come from the variant lit by the bonfire (camp_hero.c): the shadow always
    // goes by software, because its mask changes with the light and the hardware cache assumes one fixed mask per frame.
    {
        const CampHeroFrame *chf = (hero_cid() == CHAR_HERO && s_hero_clip_frame < 0)
            ? camp_hero_frame(TO_INT(s_player.x), TO_INT(s_player.y), s_player.dir, s_player.frame) : NULL;
        const uint8_t *mask = chf ? chf->mask : character_shadow_mask_ptr(hero_cid(), s_player.dir, s_player.frame);
        const uint8_t *bounds = chf ? chf->sbounds : g_character_shadow_bounds[hero_cid()][s_player.dir][s_player.frame];
        int shw = g_characters[hero_cid()].shadow_w;
        int shh = g_characters[hero_cid()].shadow_h;
#if HW_SHADOWS
        hwshadow_begin(sub_screen);
        if (g_hw_shadows_on && !chf) {
            hwshadow_add(sub_screen, mask, bounds, psx - shw / 2 - cam_x, psy - shh / 2 - cam_y);
        } else {
            draw_shadow_mask(buffer, mask, bounds, psx - shw / 2, psy - shh / 2, cam_x, cam_y, psy);
        }
#else
        (void)sub_screen;
        draw_shadow_mask(buffer, mask, bounds, psx - shw / 2, psy - shh / 2, cam_x, cam_y, psy);
#endif
    }

    typedef struct { int depth, ref; } CampItem;
    CampItem items[8];
    int n = 0;
    int np = camp_items_count(cam_x, cam_y);
    for (int i = 0; i < np; i++) { items[n].depth = camp_item_depth(i); items[n].ref = i; n++; }
    items[n].depth = psy; items[n].ref = -1; n++;   // the hero, ref -1
    for (int i = 1; i < n; i++) {
        CampItem key = items[i];
        int j = i - 1;
        while (j >= 0 && items[j].depth > key.depth) { items[j + 1] = items[j]; j--; }
        items[j + 1] = key;
    }
    for (int i = 0; i < n; i++) {
        if (items[i].ref == -1) {
            s_draw_item_depth = items[i].depth;
            draw_player(buffer, cam_x, cam_y);
        } else {
            s_draw_item_depth = items[i].depth;
            camp_item_draw(items[i].ref, buffer, cam_x, cam_y, items[i].depth);
        }
    }
    camp_render_overlay(buffer, cam_x, cam_y);
}
#endif

#if ENCOUNTERS_PROTO
// Tells the rastrillo gates which actors are near (they switch from hardware sprite to depth-sorted software).
static void gates_route(const DrawItem *items, int count, int sub_screen, int cam_x, int cam_y) {
    enc_verja_begin(sub_screen, cam_y);
    for (int i = 0; i < count; i++) {
        const int r = items[i].ref;
        if (r <= ENC_FIXTURE_REF_BASE && r > ENC_FIXTURE_REF_BASE - 16) continue;   // furniture and gates themselves
        enc_verja_note(items[i].depth);
    }
    enc_verja_end(sub_screen, cam_x, cam_y);
}
#endif

ITCM_CODE static void render_screen(uint16_t *buffer, DirtySpan *spans, int cam_x, int cam_y, int sub_screen,
                          uint32_t *out_floor, uint32_t *out_shadow, uint32_t *out_blit) {
#if CAMP_SCENE
    if (camp_active()) { render_camp_screen(buffer, spans, cam_x, cam_y, sub_screen, out_floor, out_shadow, out_blit); return; }
#endif
#if !HW_SHADOWS
    (void)sub_screen;
#endif
    DrawItem items[MAX_DRAW_ITEMS + MAX_ENEMIES + MAX_DEATH_CHUNKS + EXVOTO_MELT_MAX + HEAL_PICKUP_MAX_ACTIVE + 2 + 16];
    const int pk_base = -(2 + MAX_ENEMIES + MAX_DEATH_CHUNKS + EXVOTO_MELT_MAX);  // heart i: pk_base - 1 - i
    int count = 0;

    // The static floor is in BG1; this buffer contains only dynamic layers.

    // Add player only if visible on this screen
    int psx = player_screen_x(s_player.x, s_player.y);
    int psy = player_screen_y(s_player.x, s_player.y);
    int pl_depth = 0;                                      // sort/occlusion depth of the hero item (feet row; remate: its nearer layer)
    int pl_half_w = 40, pl_up = 64;                        // cull margins around the feet
    if (remate_active()) {
        remate_origin(&psx, &psy);                         // the remate cell is anchored at the hero's final feet
        pl_depth = remate_layer_depth(psy, 0);
        pl_half_w = 76;                                    // remate cells are up to 120 px wide and 120 tall around the anchor
        pl_up = 110;
    } else {
        pl_depth = psy;
    }
    int pl_left = psx - pl_half_w - cam_x;                 // the biggest hero cell bounds all
    // Cull on the feet row: the exported ground anchor varies per character
    // and direction, so the sprite top lies within one canvas height above it.
    int pl_feet = psy - cam_y;
    if (pl_left < SCREEN_W && pl_left + 2 * pl_half_w > 0 &&
        pl_feet - pl_up < SCREEN_H && pl_feet + 64 > 0) {
        if (count < MAX_DRAW_ITEMS) {
            items[count].depth = pl_depth;
            items[count].ref = -1;
            items[count].cx = psx;
            items[count].cy = psy;
            count++;
        }
    }

    // Add enemies only if visible on this screen
    for (int e_idx = 0; e_idx < MAX_ENEMIES; e_idx++) {
        if (!g_enemies[e_idx].active) continue;
        int sw = g_characters[g_enemies[e_idx].char_id].sprite_w;
        int sh = g_characters[g_enemies[e_idx].char_id].sprite_h;
        int esx = player_screen_x(g_enemies[e_idx].x, g_enemies[e_idx].y);
        int esy = player_screen_y(g_enemies[e_idx].x, g_enemies[e_idx].y);
        int e_left = esx - sw / 2 - cam_x;
        int e_feet = esy - cam_y;
        if (e_left < SCREEN_W && e_left + sw > 0 &&
            e_feet - sh < SCREEN_H && e_feet + sh > 0) {
            if (count < MAX_DRAW_ITEMS) {
                items[count].depth = esy;
                items[count].ref = -2 - e_idx;
                items[count].cx = esx;
                items[count].cy = esy;
                count++;
            }
        }
    }

    for (int i = 0; i < MAX_DEATH_CHUNKS; i++) {
        DeathChunk *chunk = &s_death_chunks[i];
        if (!chunk->active) continue;
        int px = player_screen_x(chunk->x, chunk->y);
        int py = player_screen_y(chunk->x, chunk->y) - (chunk->z >> FIXED_SHIFT);
        if (px + DEATH_CHUNK_SIZE < cam_x || px - DEATH_CHUNK_SIZE > cam_x + SCREEN_W ||
            py + DEATH_CHUNK_SIZE < cam_y || py - DEATH_CHUNK_SIZE > cam_y + SCREEN_H) continue;
        if (count < MAX_DRAW_ITEMS + MAX_ENEMIES + MAX_DEATH_CHUNKS) {
            items[count].depth = player_screen_y(chunk->x, chunk->y);
            items[count].ref = -2 - MAX_ENEMIES - i;
            items[count].cx = px;
            items[count].cy = py;
            count++;
        }
    }

    {
        int rk, rx, ry, rm, rv;
        if (remate_remnant(&rk, &rx, &ry, &rm, &rv) && rv &&
            rx + 40 > cam_x && rx - 40 < cam_x + SCREEN_W && ry + 40 > cam_y && ry - 64 < cam_y + SCREEN_H) {
            items[count].depth = ry - 6;                   // flat on the floor: any actor standing there (or nearer) covers them, walls hide them
            items[count].ref = REMATE_REMNANT_REF;
            items[count].cx = rx;
            items[count].cy = ry;
            count++;
        }
    }

    for (int i = 0; i < EXVOTO_MELT_MAX; i++) {
        const ExvotoMelt *m = exvoto_melt_sinking(i);
        if (!m) continue;
        int mx = player_screen_x(m->x, m->y);
        int my = player_screen_y(m->x, m->y);
        if (mx + PLAYER_SPRITE_W / 2 < cam_x || mx - PLAYER_SPRITE_W / 2 > cam_x + SCREEN_W ||
            my < cam_y || my - PLAYER_SPRITE_H > cam_y + SCREEN_H) continue;
        if (count < MAX_DRAW_ITEMS + MAX_ENEMIES + MAX_DEATH_CHUNKS + EXVOTO_MELT_MAX) {
            items[count].depth = my;
            items[count].ref = -2 - MAX_ENEMIES - MAX_DEATH_CHUNKS - i;
            items[count].cx = mx;
            items[count].cy = my;
            count++;
        }
    }

    // Heart pickups sort with the actors: walls hide them (per pixel), characters nearer the camera cover them.
    if (s_run_started && s_strip_mode) {
        int d;
        for (int i = 0; i < HEAL_PICKUP_MAX_ACTIVE; i++)
            if (pickups_item(i, cam_x, cam_y, &d)) {
                items[count].depth = d; items[count].ref = pk_base - 1 - i; items[count].cx = 0; items[count].cy = d; count++;
            }
    }
#if ENCOUNTERS_PROTO
    if (s_run_started && s_strip_mode) {
        int d;
        if (enc_dynamic_relic_item(cam_x, cam_y, &d)) {
            items[count].depth = d; items[count].ref = ENC_RELIC_SPRITE_REF; items[count].cx = 0; items[count].cy = d; count++;
        }
        // Room fixtures (chests and travel altars) of this screen, sorted with the actors.
        int nf = enc_dynamic_fixture_count(cam_x, cam_y);
        for (int i = 0; i < nf; i++) {
            if (!enc_dynamic_fixture_item(i, cam_x, cam_y, &d)) continue;
            items[count].depth = d; items[count].ref = ENC_FIXTURE_REF_BASE - i;
            items[count].cx = 0; items[count].cy = d; count++;
        }
    }
#endif

    // The static FBX bake is now a hardware BG; keep this bitmap layer transparent
    // (0x0000 = transparent in 16-bit direct bitmap mode) and render only dynamic
    // actors, shadows, particles, and the HUD into it.
    PP_T0(pp_clear);
    uint32_t floor_start_ticks = cpuGetTiming();
    clear_dirty_spans(buffer, spans);
    g_dirty_cur = spans;
    if (out_floor) *out_floor = cpuGetTiming() - floor_start_ticks;
    PP_ADD(PP_CLEAR, pp_clear);

    if (!s_run_started) {
#if HW_SHADOWS
        hwshadow_begin(sub_screen);
#endif
        if (out_shadow) *out_shadow = 0;
        if (out_blit) *out_blit = 0;
        return;
    }

    // 0) Ground decals of the weapons, Exvoto wax puddles, and boss puddles: under everything.
    PP_T0(pp_occ);
    { CP_BEGIN(CP_OCC_WEAP);
    weapons_render_floor(buffer, cam_x, cam_y);
    chains_render_floor(buffer, cam_x, cam_y);
    CP_END(CP_OCC_WEAP); }
    { CP_BEGIN(CP_OCC_GLIFO);
    glifo_render_floor(buffer, cam_x, cam_y);       // ARPG: Glifo runes and the aim ring
    CP_END(CP_OCC_GLIFO); }
    PP_T0(pp_cfx);
    cfx_render_floor(buffer, cam_x, cam_y);         // Campanero: bell rings on the floor
    PP_ADD(PP_PCOPY, pp_cfx);                        // pcopy slot (unused) = rings alone
    { CP_BEGIN(CP_OCC_PUD);
    enemy_puddles_render(buffer, cam_x, cam_y);
    CP_END(CP_OCC_PUD); }
    {
        CP_BEGIN(CP_OCC_MELT);
        GroundTarget melt_ground = { buffer, cam_x, cam_y };
        exvoto_melt_render_floor(&melt_ground);       // wax puddles of the dead Exvotos
        CP_END(CP_OCC_MELT);
    }

#if ENCOUNTERS_PROTO
    { CP_BEGIN(CP_OCC_ENC);
    enc_draw_ground(buffer, cam_x, cam_y);          // provisional obstacles and barriers, flat on the floor
    CP_END(CP_OCC_ENC); }
#endif
    PP_ADD(PP_OCCL, pp_occ);

    // 1) Actor shadows (player & enemies, animated per frame). Hardware: one OBJ-window list per
    // screen, darkened by the engine (hwshadow.c). Software: darken the page pixel by pixel.
    uint32_t t_sh0 = cpuGetTiming();
    PP_T0(pp_shadow);
#if HW_SHADOWS
    hwshadow_begin(sub_screen);
#if ENCOUNTERS_PROTO
    if (s_strip_mode) gates_route(items, count, sub_screen, cam_x, cam_y);
#endif
    const int hw_shadows = g_hw_shadows_on;
#endif
    for (int i = 0; i < count; i++) {
        ShadowSel sel;
        if (!shadow_select(&items[i], &sel)) continue;
#if HW_SHADOWS
        if (hw_shadows) {
            // A shadow whose actor is behind a wall is hidden whole (DESIGN.md 15): test the foot point.
            if (!occlusion_blocks_pixel(items[i].cx, items[i].cy, items[i].depth))
                hwshadow_add(sub_screen, sel.mask, sel.bounds, sel.left - cam_x, sel.top - cam_y);
            continue;
        }
#endif
        draw_shadow_mask(buffer, sel.mask, sel.bounds, sel.left, sel.top, cam_x, cam_y, items[i].depth);
    }
    PP_ADD(PP_SHADOW, pp_shadow);
    uint32_t shadow_ticks = cpuGetTiming() - t_sh0;

    // 2) Sprites back-to-front (painter's algorithm)
    PP_T0(pp_sort);
    for (int i = 1; i < count; i++) {
        DrawItem key = items[i];
        int j = i - 1;
        while (j >= 0 && items[j].depth > key.depth) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = key;
    }

    PP_ADD(PP_SORT, pp_sort);
    uint32_t t_bl0 = cpuGetTiming();
    PP_T0(pp_blit);
    // Gaze bands and sentence beams are interleaved with the actors by ground depth: the steps further away than an actor
    // are painted before it (it covers them), the nearer ones after it (they cover it).
    enemy_lasers_begin(g_enemies, MAX_ENEMIES, cam_x, cam_y);
    chains_begin(cam_x, cam_y);
    for (int i = 0; i < count; i++) {
        enemy_lasers_draw_before(buffer, items[i].depth);
        chains_draw_before(buffer, items[i].depth);
        s_draw_item_depth = items[i].depth;
        int sp = items[i].ref;
        CRASH_MARK(CL_DRAW_ITEM, sp, items[i].depth);
        if (sp == -1) {
            draw_player(buffer, cam_x, cam_y);
        } else if (sp == REMATE_REMNANT_REF) {
            draw_remate_remnant(buffer, cam_x, cam_y);
#if ENCOUNTERS_PROTO
        } else if (sp == ENC_RELIC_SPRITE_REF) {
            enc_dynamic_relic_draw(buffer, cam_x, cam_y, s_draw_item_depth);
        } else if (sp <= ENC_FIXTURE_REF_BASE && sp > ENC_FIXTURE_REF_BASE - 16) {
            enc_dynamic_fixture_draw(ENC_FIXTURE_REF_BASE - sp, buffer, cam_x, cam_y, s_draw_item_depth);
#endif
        } else if (sp <= pk_base - 1) {
            pickups_draw(buffer, pk_base - 1 - sp, cam_x, cam_y);
        } else if (sp <= -2 - MAX_ENEMIES - MAX_DEATH_CHUNKS) {
            const ExvotoMelt *melt = exvoto_melt_sinking(-2 - MAX_ENEMIES - MAX_DEATH_CHUNKS - sp);
            if (melt) draw_melt(buffer, melt, cam_x, cam_y);
        } else if (sp <= -2 - MAX_ENEMIES) {
            int chunk_idx = -2 - MAX_ENEMIES - sp;
            draw_death_chunk(buffer, &s_death_chunks[chunk_idx], cam_x, cam_y);
        } else if (!(g_enemies[-2 - sp].home_flags & ENEMY_HOME_HIDDEN)) {      // ambush at rest: only its shadow shows on the floor
            draw_enemy(buffer, &g_enemies[-2 - sp], cam_x, cam_y);
        }
    }
    enemy_lasers_end(buffer);
    lk_render_end(buffer, cam_x, cam_y);
    PP_ADD(PP_BLIT, pp_blit);
    weapons_render_light(buffer, cam_x, cam_y);     // beams light the sprites drawn above
    PP_T0(pp_proj);
    weapons_render(buffer, cam_x, cam_y);
    if (!sub_screen) weapons_render_overlay(buffer);
    mods_render(buffer, cam_x, cam_y);
#if ENCOUNTERS_PROTO
    boss_draw_world(buffer, cam_x, cam_y);          // phase numeral over the boss
#endif
    pickups_fx_draw(buffer, cam_x, cam_y);
    dmg_numbers_draw(buffer, cam_x, cam_y);
    PP_ADD(PP_PROJ, pp_proj);
    uint32_t blit_ticks = cpuGetTiming() - t_bl0;

    if (out_shadow) *out_shadow = shadow_ticks;
    if (out_blit) *out_blit = blit_ticks;
}

static const char s_fps_chars[] = " FPS:CBL0123456789HARMDEWNITOGUVY.ZJ";
static const uint8_t s_fps_font[][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // space
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
    {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, // :
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // 2
    {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}, // 3
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
    {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E}, // 5
    {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E}, // 6
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
    {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E}, // 9
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
    {0x11,0x1B,0x15,0x11,0x11,0x11,0x11}, // M
    {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}, // D
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // W
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // N
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F}, // I
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // G
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, // .
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // Z
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}  // J
};

#define HUD_LINES 4 // PERF_PROFILE reuses lines 1-2 (top stages) to keep the HUD as cheap as the original

static void draw_fps_hud(uint16_t *buffer) {
    char labels[HUD_LINES][32];
    unsigned long cpu_ms = (unsigned long)(g_perf.cpu_ticks / 33514u);
    unsigned long present_ms = (unsigned long)(g_perf.present_ticks / 33514u);
    unsigned long floor_ms = (unsigned long)(g_perf.floor_ticks / 33514u);
    unsigned long shadow_ms = (unsigned long)(g_perf.shadow_ticks / 33514u);
    unsigned long blit_ms = (unsigned long)(g_perf.blit_ticks / 33514u);
    unsigned long logic_ms = (unsigned long)(g_perf.logic_ticks / 33514u);
    if (cpu_ms > 99) cpu_ms = 99;
    if (present_ms > 99) present_ms = 99;
    if (floor_ms > 99) floor_ms = 99;
    if (shadow_ms > 99) shadow_ms = 99;
    if (blit_ms > 99) blit_ms = 99;
    if (logic_ms > 99) logic_ms = 99;
#if PERF_PROFILE
    snprintf(labels[0], sizeof(labels[0]), "FPS:%lu.%lu C:%02lu P:%02lu",
             (unsigned long)(perfprof_fps10() / 10), (unsigned long)(perfprof_fps10() % 10), cpu_ms, present_ms);
    perfprof_hud_line(0, labels[1], sizeof(labels[1]));
#else
    snprintf(labels[0], sizeof(labels[0]), "FPS:%2lu C:%02lu P:%02lu",
             (unsigned long)g_perf.fps, cpu_ms, present_ms);
#endif
#if PERF_PROFILE
    (void)floor_ms; (void)shadow_ms; (void)blit_ms; (void)logic_ms;
#else
    snprintf(labels[1], sizeof(labels[1]), "F:%02lu S:%02lu B:%02lu L:%02lu",
             floor_ms, shadow_ms, blit_ms, logic_ms);
#endif
    if (g_player_state.is_dead) {
        snprintf(labels[2], sizeof(labels[2]), "HP:DEAD");
    } else {
        snprintf(labels[2], sizeof(labels[2]), "HP:%d",
                 g_player_state.hp);
    }
#if STRESS_TEST && HW_SHADOWS
    // Stress build: which shadow path is running (L+R+A toggles).
    {
        size_t n = strlen(labels[2]);
        snprintf(labels[2] + n, sizeof(labels[2]) - n, " SH %s", g_hw_shadows_on ? "HW" : "SW");
    }
#endif
    snprintf(labels[3], sizeof(labels[3]), "WPN:%s FX:%c%c",
             weapons_get_name(g_player_state.current_weapon), weapons_fx_style_letter(),
             weapons_aura_style_letter());

    const int left = 4, top = 4, pad = 2, char_w = 6, glyph_w = 5, glyph_h = 7, line_gap = 2;
    int first_w = (int)strlen(labels[0]) * char_w - 1;
    int second_w = (int)strlen(labels[1]) * char_w - 1;
    int third_w = (int)strlen(labels[2]) * char_w - 1;
    int fourth_w = (int)strlen(labels[3]) * char_w - 1;
    int text_w = first_w > second_w ? first_w : second_w;
    if (third_w > text_w) text_w = third_w;
    if (fourth_w > text_w) text_w = fourth_w;
    int box_w = text_w + pad * 2;
    int box_h = glyph_h * HUD_LINES + line_gap * (HUD_LINES - 1) + pad * 2;
    uint16_t panel = RGB15(1, 2, 1) | BIT(15);
    uint16_t border = RGB15(0, 16, 0) | BIT(15);
    uint16_t ink = RGB15(18, 31, 18) | BIT(15);

    for (int y = 0; y < box_h; y++) {
        dirty_row(top + y, left, left + box_w);
        for (int x = 0; x < box_w; x++) {
            int edge = x == 0 || y == 0 || x == box_w - 1 || y == box_h - 1;
            buffer[(top + y) * SCREEN_W + left + x] = edge ? border : panel;
        }
    }

    for (int line = 0; line < HUD_LINES; line++) {
        for (int i = 0; labels[line][i]; i++) {
            int glyph = 0;
            while (s_fps_chars[glyph] && s_fps_chars[glyph] != labels[line][i]) glyph++;
            if (!s_fps_chars[glyph]) continue;
            const uint8_t *rows = s_fps_font[glyph];
            int line_y = top + pad + line * (glyph_h + line_gap);
            for (int y = 0; y < glyph_h; y++) {
                for (int x = 0; x < glyph_w; x++) {
                    if (rows[y] & (1u << (glyph_w - 1 - x)))
                        buffer[(line_y + y) * SCREEN_W + left + pad + i * char_w + x] = ink;
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Run HUD (DESIGN.md 5): always on, bottom screen only. Hit points, modifiers taken, packs
// cleared, the name of the modifier under the player and the "dungeon completed" banner.
// ---------------------------------------------------------------------------

static int hud_text_width(const char *s) { return bestiary_font_measure_utf8(s); }

static void hud_px(uint16_t *buffer, int x, int y, uint16_t c) {
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
    buffer[y * SCREEN_W + x] = c;
}

// w = hud_text_width(s), when the caller has measured it already (to centre the text).
static void hud_text_w(uint16_t *buffer, int x, int y, const char *s, uint16_t ink, int w) {
    const uint16_t shadow = RGB15(1, 1, 2) | BIT(15);
    int rows = bestiary_font_line_height() + 1;
    for (int row = 0; row < rows; row++) dirty_row(y + row, x, x + w + 2);
    bestiary_font_draw_utf8(buffer, x + 1, y + 1, s, shadow);
    bestiary_font_draw_utf8(buffer, x, y, s, ink);
}
static void hud_text(uint16_t *buffer, int x, int y, const char *s, uint16_t ink) {
    hud_text_w(buffer, x, y, s, ink, hud_text_width(s));
}

static void hud_square(uint16_t *buffer, int x, int y, int size, uint16_t fill, uint16_t edge) {
    for (int dy = 0; dy < size; dy++) {
        dirty_row(y + dy, x, x + size);
        for (int dx = 0; dx < size; dx++)
            hud_px(buffer, x + dx, y + dy, (dx == 0 || dy == 0 || dx == size - 1 || dy == size - 1) ? edge : fill);
    }
}

// Level / xp HUD (DESIGN-ROGUELIKE.md 6.12.8), three looks selected by g_design_variant.
static void draw_hud_sprite(uint16_t *buffer, int x0, int y0, int w, int h, const uint16_t *sprite);
// Mission-object icon (16 px, bit order of QUEST_*), optionally ringed in amber (1 px, corners cut).
static void draw_quest_icon(uint16_t *buffer, int x, int y, int q, int ring) {
    draw_hud_sprite(buffer, x, y, QUEST_ICON_PX, QUEST_ICON_PX, g_quest_icons[q]);
    if (!ring) return;
    const uint16_t amber = RGB15(26, 18, 7) | BIT(15);
    const int x0 = x - 2, y0 = y - 2, x1 = x + QUEST_ICON_PX + 1, y1 = y + QUEST_ICON_PX + 1;
    for (int i = x0 + 1; i < x1; i++) { hud_px(buffer, i, y0, amber); hud_px(buffer, i, y1, amber); }
    for (int j = y0 + 1; j < y1; j++) { hud_px(buffer, x0, j, amber); hud_px(buffer, x1, j, amber); }
    dirty_row(y0, x0, x1 + 1);
    dirty_row(y1, x0, x1 + 1);
    for (int j = y0 + 1; j < y1; j++) dirty_row(j, x0, x1 + 1);
}

#if !ENCOUNTERS_PROTO
static void hud_rect(uint16_t *buffer, int x, int y, int w, int h, uint16_t c) {
    for (int row = 0; row < h; row++) {
        dirty_row(y + row, x, x + w);
        for (int col = 0; col < w; col++) hud_px(buffer, x + col, y + row, c);
    }
}

// Roman numeral glyphs (the HUD font has no X): 5x7 bitmaps for I, V, X.
static void hud_roman(uint16_t *buffer, int x, int y, int n, uint16_t ink) {
    static const uint8_t glyph[3][7] = {
        { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },     // I
        { 0x11, 0x11, 0x11, 0x11, 0x0A, 0x0A, 0x04 },     // V
        { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },     // X
    };
    char seq[8];
    int len = 0;
    while (n >= 10 && len < 7) { seq[len++] = 2; n -= 10; }
    if (n >= 9) { seq[len++] = 0; seq[len++] = 2; n = 0; }
    if (n >= 5) { seq[len++] = 1; n -= 5; }
    if (n == 4) { seq[len++] = 0; seq[len++] = 1; n = 0; }
    while (n > 0 && len < 7) { seq[len++] = 0; n--; }
    const uint16_t shadow = RGB15(1, 1, 2) | BIT(15);
    for (int i = 0; i < len; i++)
        for (int gy = 0; gy < 7; gy++)
            for (int gx = 0; gx < 5; gx++)
                if (glyph[(int)seq[i]][gy] & (1u << (4 - gx))) {
                    hud_px(buffer, x + i * 6 + gx + 1, y + gy + 1, shadow);
                    hud_px(buffer, x + i * 6 + gx, y + gy, ink);
                }
    for (int row = 0; row < 9; row++) dirty_row(y + row, x, x + len * 6 + 2);
}

static void hud_level(uint16_t *buffer) {
    const uint16_t gold = RGB15(27, 20, 11) | BIT(15);
    const uint16_t gold_dim = RGB15(18, 13, 6) | BIT(15);
    const uint16_t back = RGB15(3, 2, 3) | BIT(15);
    char line[16];
    int need = upgrades_xp_needed();
    int xp = upgrades_xp();
    int level = upgrades_level();
    if (g_design_variant == 1) {
        // B: a candle. Wax in bone, the xp as a band of gold rising from the foot, the level number on the wax,
        // a small flame that flickers on top.
        const uint16_t bone = RGB15(22, 19, 14) | BIT(15);
        const uint16_t bone_hi = RGB15(26, 23, 17) | BIT(15);
        const uint16_t wax_edge = RGB15(10, 8, 6) | BIT(15);
        const uint16_t ink = RGB15(3, 2, 2) | BIT(15);
        const int cx0 = 6, cw = 15, top = 18, ch = 27;
        hud_rect(buffer, cx0, top, cw, ch, wax_edge);
        hud_rect(buffer, cx0 + 1, top + 1, cw - 2, ch - 2, bone);
        hud_rect(buffer, cx0 + 1, top + 1, 1, ch - 2, bone_hi);
        int band = xp * (ch - 2) / need;
        if (band > 0) hud_rect(buffer, cx0 + 1, top + ch - 1 - band, cw - 2, band, gold);
        snprintf(line, sizeof(line), "%d", level);
        hud_text(buffer, cx0 + (cw - hud_text_width(line)) / 2, top + 10, line, ink);
        hud_px(buffer, cx0 + 7, top - 1, wax_edge);                       // wick
        {
            const uint16_t fa = RGB15(24, 15, 7) | BIT(15), fg = RGB15(27, 20, 11) | BIT(15);
            const uint16_t fe = RGB15(20, 9, 5) | BIT(15), fc = RGB15(15, 5, 4) | BIT(15);
            int fx = cx0 + 7, fl = (int)(s_frame_index >> 2) & 3;
            int sway = fl == 1 ? 1 : fl == 3 ? -1 : 0;
            hud_px(buffer, fx - 1, top - 2, fa); hud_px(buffer, fx, top - 2, fg); hud_px(buffer, fx + 1, top - 2, fa);
            hud_px(buffer, fx - 1, top - 3, fa); hud_px(buffer, fx, top - 3, fg); hud_px(buffer, fx + 1, top - 3, fa);
            hud_px(buffer, fx, top - 4, fg);
            hud_px(buffer, fx + sway, top - 5, fa);
            hud_px(buffer, fx + sway, top - 6, fe);
            if (fl != 2) hud_px(buffer, fx + sway, top - 7, fc);
            for (int row = 0; row < 8; row++) dirty_row(top - 7 + row, fx - 2, fx + 3);
        }
        return;
    }
    if (g_design_variant == 2) {
        // C: ten rosary beads that light up with the xp; the level is a roman numeral (arabic past 39).
        if (level < 40) hud_roman(buffer, 6, 6, level, gold);
        else { snprintf(line, sizeof(line), "%d", level); hud_text(buffer, 6, 6, line, gold); }
        const uint16_t wood = RGB15(9, 6, 4) | BIT(15);
        const uint16_t thread = RGB15(5, 4, 3) | BIT(15);
        const uint16_t spark = RGB15(29, 25, 19) | BIT(15);
        int lit = xp * 10 / need;
        for (int i = 0; i < 10; i++) {
            int bx = 6 + i * 6, by = 19;
            uint16_t c = i < lit ? gold : (i == lit ? gold_dim : wood);
            if (i > 0) hud_rect(buffer, bx - 2, by + 1, 2, 1, thread);
            hud_rect(buffer, bx + 1, by, 2, 4, c);
            hud_rect(buffer, bx, by + 1, 4, 2, c);
            if (i < lit) hud_px(buffer, bx + 1, by + 1, spark);
            else hud_px(buffer, bx + 2, by + 3, thread);
        }
        return;
    }
    const int bar_w = 60, bar_h = 4, bar_x = 6, bar_y = 18;
    snprintf(line, sizeof(line), "Nv. %d", level);
    hud_text(buffer, 6, 6, line, gold);
    int fill = xp * (bar_w - 2) / need;   // per HUD draw, not per entity
    for (int y = 0; y < bar_h; y++) {
        dirty_row(bar_y + y, bar_x, bar_x + bar_w);
        for (int x = 0; x < bar_w; x++) {
            int edge = (x == 0 || y == 0 || x == bar_w - 1 || y == bar_h - 1);
            hud_px(buffer, bar_x + x, bar_y + y, edge ? gold_dim : (x - 1 < fill ? gold : back));
        }
    }
}
#endif

#if ENCOUNTERS_PROTO
#define MANA_FLASH_FRAMES 32          // Levantar without mana: the reliquary blinks (4 phases of 8 frames, ~0.5 s)
static int s_mana_flash = 0;
#endif
// A HUD picture composed once and blitted by its runs of painted pixels (0 = transparent, nothing is written there). The vessels (their liquid
// level) and the xp chain (its lit links) only change when their fill does, so the picture is composed again then and each frame copies the runs, as
// the actor blit does. The pictures sit wholly on the screen (fixed corners of the HUD). Their memory (pixels, runs) comes from the room pool
// (hud_pics_pool_attach, loading screen), not from the program's own RAM; without it (the pool does not have the room, or it was emptied since) the same
// paint functions write straight onto the page every frame, which makes the same image.
typedef struct { uint16_t *px; uint16_t *runs; uint16_t *row_start; int w, h, key, cap; } HudPic;   // cap: entries of runs
static HudPic s_pic_caliz = { NULL, NULL, NULL, HUD_CALIZ_W, HUD_CALIZ_H, -1, 96 };       // most runs any liquid level makes (offline): 89
static HudPic s_pic_ampolla = { NULL, NULL, NULL, HUD_AMPOLLA_W, HUD_AMPOLLA_H, -1, 96 };  // 91
static HudPic s_pic_cadena = { NULL, NULL, NULL, HUD_CADENA_W, HUD_CADENA_H, -1, 64 };     // 50
static uint32_t s_hud_pool_epoch;
static int s_hud_pool_ok;

// Every sub-block (pixels, runs, row starts) takes a whole number of 32-bit words, so each picture's pixels start word-aligned (the pool is word-aligned)
// and the run blit (copy_run) takes its straight word path, as it does for the sprites.
static int hud_even(int halfwords) { return (halfwords + 1) & ~1; }
static uint32_t hudpic_bytes(const HudPic *p) { return (uint32_t)(hud_even(p->w * p->h) + hud_even(p->cap) + hud_even(p->h + 1)) * 2u; }

void hud_pics_pool_attach(void) {
    HudPic *const pics[3] = { &s_pic_caliz, &s_pic_ampolla, &s_pic_cadena };
    s_hud_pool_ok = 0;
    uint32_t total = 0;
    for (int i = 0; i < 3; i++) total += hudpic_bytes(pics[i]);
    uint16_t *mem = (uint16_t *)room_pool_alloc_spare(total);
    if (!mem) return;
    for (int i = 0; i < 3; i++) {
        HudPic *p = pics[i];
        p->px = mem;        mem += hud_even(p->w * p->h);
        p->runs = mem;      mem += hud_even(p->cap);
        p->row_start = mem; mem += hud_even(p->h + 1);
        p->key = -1;
    }
    s_hud_pool_epoch = room_pool_epoch();
    s_hud_pool_ok = 1;
}
static int hud_pics_ready(void) { return s_hud_pool_ok && s_hud_pool_epoch == room_pool_epoch(); }

// The runs of the composed picture; 0 if they do not fit their list (the picture is then painted straight onto the page).
static int hudpic_runs(HudPic *p) {
    int n = 0;
    for (int y = 0; y < p->h; y++) {
        p->row_start[y] = (uint16_t)n;
        const uint16_t *row = p->px + y * p->w;
        int x = 0;
        while (x < p->w) {
            if (!row[x]) { x++; continue; }
            const int st = x;
            while (x < p->w && row[x]) x++;
            if (n >= p->cap) return 0;
            p->runs[n++] = (uint16_t)(st | ((x - st) << 8));
        }
    }
    p->row_start[p->h] = (uint16_t)n;
    return 1;
}

static void hudpic_blit(const HudPic *p, uint16_t *buffer, int x0, int y0) {
    for (int y = 0; y < p->h; y++) {
        const int sy = y0 + y;
        if (sy < 0 || sy >= SCREEN_H) continue;
        dirty_row(sy, x0, x0 + p->w);
        blit_runs_span(buffer + sy * SCREEN_W + x0, p->px + y * p->w, p->runs + p->row_start[y], p->runs + p->row_start[y + 1], 0, p->w);
    }
}

// Row y of a vessel: writes only the painted pixels (the sprite's and the liquid's) into out[0..w); the other pixels stay as they are.
static void hud_vessel_row(uint16_t *out, int y, int w, const uint16_t *sprite, const int8_t *xl_tab, const int8_t *xr_tab,
                           int bowl_top, int bowl_bot, int fill_y, int is_mana) {
    int xl = xl_tab[y], xr = xr_tab[y];
    int has_liq = (xl >= 0 && xr > xl && y >= fill_y && y >= bowl_top && y <= bowl_bot);
    int cx2 = xl + xr;
    int half_w = (xr - xl) > 1 ? (xr - xl) >> 1 : 1;
    const uint16_t *row = &sprite[y * w];
    for (int x = 0; x < w; x++) {
        uint16_t c = row[x];
        if (c != 0) {
            out[x] = c;
        } else if (has_liq && x > xl && x < xr) {
            if (y == fill_y) {
                out[x] = is_mana
                    ? (uint16_t)(RGB15(9, 13, 23) | BIT(15))
                    : (uint16_t)(RGB15(22, 7, 7) | BIT(15));
            } else {
                // Integer cylindrical shading across x (0..100 scale)
                int dx_abs = (x * 2) - cx2;
                if (dx_abs < 0) dx_abs = -dx_abs;
                int nx8 = (dx_abs * 4) / half_w; // 0..8
                int shade = 16 - ((nx8 * nx8) >> 3);
                if (shade < 6) shade = 6;
                if (is_mana) {
                    int r = (4 * shade) >> 4;
                    int g = (7 * shade) >> 4;
                    int b = (17 * shade) >> 4;
                    out[x] = (uint16_t)(RGB15(r, g, b) | BIT(15));
                } else {
                    int r = (17 * shade) >> 4;
                    int g = (3 * shade) >> 4;
                    int b = (3 * shade) >> 4;
                    out[x] = (uint16_t)(RGB15(r, g, b) | BIT(15));
                }
            }
        }
    }
}

// Draws a pre-rendered 3D vessel (Chalice or Reliquary) with procedural liquid inside its hollow bowl. The picture depends on the liquid level only.
static void draw_hud_vessel(uint16_t *buffer, int x0, int y0, HudPic *pic, const uint16_t *sprite, const int8_t *xl_tab, const int8_t *xr_tab,
                            int bowl_top, int bowl_bot, int value, int max, int is_mana) {
    const int w = pic->w, h = pic->h;
    if (value < 0) value = 0;
    if (value > max) value = max;
    int span_h = bowl_bot - bowl_top + 1;
    int filled = (max > 0 && span_h > 0) ? (value * span_h) / max : 0;
    int fill_y = bowl_bot + 1 - filled;

    if (hud_pics_ready() && pic->px) {
        if (pic->key != fill_y) {
            pic->key = fill_y;
            memset(pic->px, 0, (size_t)w * (size_t)h * sizeof(uint16_t));
            for (int y = 0; y < h; y++) hud_vessel_row(pic->px + y * w, y, w, sprite, xl_tab, xr_tab, bowl_top, bowl_bot, fill_y, is_mana);
            if (!hudpic_runs(pic)) { pic->key = -1; s_hud_pool_ok = 0; }   // (cannot happen: the lists hold the most any level makes) paint straight from now on
        }
        if (s_hud_pool_ok) { hudpic_blit(pic, buffer, x0, y0); return; }
    }
    for (int y = 0; y < h; y++) {
        const int sy = y0 + y;
        if (sy < 0 || sy >= SCREEN_H) continue;
        dirty_row(sy, x0, x0 + w);
        hud_vessel_row(buffer + sy * SCREEN_W + x0, y, w, sprite, xl_tab, xr_tab, bowl_top, bowl_bot, fill_y, is_mana);
    }
}

static void draw_hud_sprite(uint16_t *buffer, int x0, int y0, int w, int h, const uint16_t *sprite) {
    for (int y = 0; y < h; y++) {
        int sy = y0 + y;
        if (sy < 0 || sy >= SCREEN_H) continue;
        int d0 = x0 < 0 ? 0 : x0;
        int d1 = (x0 + w) > SCREEN_W ? SCREEN_W : (x0 + w);
        if (d0 < d1) dirty_row(sy, d0, d1);
        const uint16_t *row = &sprite[y * w];
        for (int x = 0; x < w; x++) {
            int sx = x0 + x;
            if (sx >= 0 && sx < SCREEN_W && row[x] != 0) buffer[sy * SCREEN_W + sx] = row[x];
        }
    }
}

// Row y of the xp chain: the sprite's painted pixels into out[0..w), the links from fill_x on dimmed.
static void hud_chain_row(uint16_t *out, int y, int w, const uint16_t *sprite, int fill_x) {
    const uint16_t *row = &sprite[y * w];
    for (int x = 0; x < w; x++) {
        uint16_t c = row[x];
        if (c == 0) continue;
        if (x >= fill_x) {
            int r = ((c & 31) * 5) >> 4;
            int g = (((c >> 5) & 31) * 5) >> 4;
            int b = (((c >> 10) & 31) * 5) >> 4;
            c = (uint16_t)(RGB15(r, g, b) | BIT(15));
        }
        out[x] = c;
    }
}

static void draw_hud_chain(uint16_t *buffer, int x0, int y0, HudPic *pic, const uint16_t *sprite, int fill_x) {
    const int w = pic->w, h = pic->h;
    if (hud_pics_ready() && pic->px) {
        if (pic->key != fill_x) {
            pic->key = fill_x;
            memset(pic->px, 0, (size_t)w * (size_t)h * sizeof(uint16_t));
            for (int y = 0; y < h; y++) hud_chain_row(pic->px + y * w, y, w, sprite, fill_x);
            if (!hudpic_runs(pic)) { pic->key = -1; s_hud_pool_ok = 0; }
        }
        if (s_hud_pool_ok) { hudpic_blit(pic, buffer, x0, y0); return; }
    }
    for (int y = 0; y < h; y++) {
        const int sy = y0 + y;
        if (sy < 0 || sy >= SCREEN_H) continue;
        dirty_row(sy, x0, x0 + w);
        hud_chain_row(buffer + sy * SCREEN_W + x0, y, w, sprite, fill_x);
    }
}

#if ENCOUNTERS_PROTO
// Dialog box (dialog.h): the name of who speaks and one line of text, at the foot of the touch screen (the hero and the speaker
// stand above it); a small arrow blinks when
// the line is whole and A goes on.
// Sor Leonor, after her last line: where the box was, an arrow points up (look at the top screen). Blinks (enc_scene_arrow).
static void draw_look_arrow(uint16_t *buffer) {
    const int lh = bestiary_font_line_height();
    const int y1 = SCREEN_H - 6, y0 = y1 - (2 * lh + 16), cx = SCREEN_W / 2;
    const int h = 18, top = (y0 + y1 - h) / 2;
    const uint16_t ink = RGB15(27, 20, 11) | BIT(15);
    for (int r = 0; r < h; r++) {
        const int hw = r < 12 ? r + 1 : 5;                // tip, widening head (12 rows), then a short shaft
        const int x0 = r < 12 ? cx - hw : cx - 3, x1 = r < 12 ? cx + hw : cx + 3;
        dirty_row(top + r, x0, x1 + 1);
        for (int x = x0; x <= x1; x++) hud_px(buffer, x, top + r, ink);
    }
}

static void draw_dialog_box(uint16_t *buffer) {
    const int lh = bestiary_font_line_height();
    const int x1 = SCREEN_W - 6, x0 = 6, y1 = SCREEN_H - 6, y0 = y1 - (2 * lh + 16);
    const uint16_t fill = RGB15(3, 2, 3) | BIT(15), edge = RGB15(25, 19, 10) | BIT(15);
    for (int y = y0; y <= y1; y++) {
        dirty_row(y, x0, x1 + 1);
        for (int x = x0; x <= x1; x++)
            hud_px(buffer, x, y, (x == x0 || x == x1 || y == y0 || y == y1) ? edge : fill);
    }
    hud_text(buffer, x0 + 8, y0 + 5, dialog_name(), RGB15(27, 20, 11) | BIT(15));
    hud_text(buffer, x0 + 8, y0 + 9 + lh, dialog_text(), RGB15(30, 29, 26) | BIT(15));
    if (dialog_line_done() && ((s_frame_index >> 4) & 1)) {
        const uint16_t ink = RGB15(27, 20, 11) | BIT(15);
        for (int r = 0; r < 3; r++)
            for (int x = x1 - 12 + r; x <= x1 - 6 - r; x++) hud_px(buffer, x, y1 - 7 + r, ink);
    }
}
#endif

static void draw_run_hud(uint16_t *buffer) {
    const uint16_t ink = RGB15(31, 31, 31) | BIT(15);
    const uint16_t dark = RGB15(5, 1, 1) | BIT(15);
    const uint16_t red = RGB15(31, 5, 6) | BIT(15);
    const uint16_t edge = RGB15(31, 24, 24) | BIT(15);

    if (s_strip_mode) {
        char line[40];     // fits the longest room name (Galería de la monjaraña)
#if !ENCOUNTERS_PROTO
        uint32_t seconds = horde_run_frames() / 60u;
#endif
        if (g_player_state.is_dead) {
#if ENCOUNTERS_PROTO
            // Death in the dungeon: the experience is kept, and the camp is the way back.
            const uint16_t warm = RGB15(27, 20, 11) | BIT(15);
            const uint16_t soft = RGB15(24, 22, 18) | BIT(15);
            const char *head = "Has caído";
            const char *keep = "Conservas la experiencia";
            const char *back = "Toca para volver al campamento";
            hud_text(buffer, (SCREEN_W - hud_text_width(head)) / 2, 70, head, warm);
            hud_text(buffer, (SCREEN_W - hud_text_width(keep)) / 2, 92, keep, soft);
            hud_text(buffer, (SCREEN_W - hud_text_width(back)) / 2, 114, back, soft);
#else
            snprintf(line, sizeof(line), "Altura %d m", strip_height_m(TO_INT(s_player.y)));
            hud_text(buffer, (SCREEN_W - hud_text_width(line)) / 2, 70, line, ink);
            snprintf(line, sizeof(line), "Tiempo %lu:%02lu", (unsigned long)(seconds / 60u), (unsigned long)(seconds % 60u));
            hud_text(buffer, (SCREEN_W - hud_text_width(line)) / 2, 92, line, ink);
            snprintf(line, sizeof(line), "Mejor %d m", s_best_height_m);
            hud_text(buffer, (SCREEN_W - hud_text_width(line)) / 2, 114, line, ink);
#endif
            return;
        }
#if ENCOUNTERS_PROTO
        if (!s_run_started) return;     // camp or title menu: no run HUD (floor label, orbs, spell, xp, boss bar)
#endif
#if !ENCOUNTERS_PROTO
        // The ARPG build puts the life and mana orbs in these bottom corners, so the height and time lines go.
        snprintf(line, sizeof(line), "Altura %d m", strip_height_m(TO_INT(s_player.y)));
        hud_text(buffer, 6, SCREEN_H - 32, line, ink);
        snprintf(line, sizeof(line), "Tiempo %lu:%02lu", (unsigned long)(seconds / 60u), (unsigned long)(seconds % 60u));
        hud_text(buffer, 6, SCREEN_H - 16, line, ink);
#endif

        // Level and xp, top left (DESIGN-ROGUELIKE.md 6.12.8). A: "NV n" + bar. B: a candle. C: rosary beads + roman numeral.
#if ENCOUNTERS_PROTO
        {   // The zone is 12 rooms: the label is the name of the room the hero is in.
            if (!boss_hud_active() && !boss_frozen()) {      // while the boss mode runs, its life bar takes this corner
                snprintf(line, sizeof(line), "%s", enc_room_name());
                hud_text(buffer, 6, 6, line, RGB15(27, 20, 11) | BIT(15));
            }
        }
        {   // Huida de Terror (Sor Leonor, DESIGN.md 7): the clock of the escape, m:ss, small and at the top right, opposite the room name (red in the last 30 s)
            const int secs = enc_huida_clock_sec();
            if (secs >= 0) {
                char clock[16];
                snprintf(clock, sizeof(clock), "%d:%02d", secs / 60, secs % 60);
                hud_text(buffer, SCREEN_W - hud_text_width(clock) - 6, 6, clock, secs < 30 ? red : (RGB15(26, 23, 17) | BIT(15)));
            }
        }
#else
        // Intro capture ROMs (cathedral-sandbox, remate-sandbox): no "Nv. N" or xp bar in the clips.
#if SANDBOX && (CATHEDRAL_AI == 1 || REMATE_SANDBOX)
        (void)hud_level;
#else
        hud_level(buffer);
#endif
#endif

        // ARPG 3D vessels (DESIGN.md 2): Chalice (life) bottom-left, Reliquary (mana) bottom-right, numbers above.
        {
            const uint16_t num_ink = RGB15(27, 24, 18) | BIT(15);
            const int cal_x = 4, cal_y = SCREEN_H - HUD_CALIZ_H;
            const int amp_x = SCREEN_W - HUD_AMPOLLA_W - 6, amp_y = SCREEN_H - HUD_AMPOLLA_H;
            draw_hud_vessel(buffer, cal_x, cal_y, &s_pic_caliz, g_hud_caliz,
                            g_hud_caliz_xl, g_hud_caliz_xr, HUD_CALIZ_BOWL_TOP, HUD_CALIZ_BOWL_BOT,
                            g_player_state.hp, g_player_state.max_hp, 0);
#if ENCOUNTERS_PROTO
            const int mana_blink_off = s_mana_flash > 0 && ((s_mana_flash >> 3) & 1) == 0;   // Levantar "no": the reliquary blinks
#else
            const int mana_blink_off = 0;
#endif
            if (!mana_blink_off)
                draw_hud_vessel(buffer, amp_x, amp_y, &s_pic_ampolla, g_hud_ampolla,
                                g_hud_ampolla_xl, g_hud_ampolla_xr, HUD_AMPOLLA_BOWL_TOP, HUD_AMPOLLA_BOWL_BOT,
                                g_player_state.mana, g_player_state.max_mana, 1);

            snprintf(line, sizeof(line), "%d", g_player_state.hp);
            const int lw = hud_text_width(line);
            int lx = cal_x + (HUD_CALIZ_W - lw) / 2;
            hud_text_w(buffer, lx, cal_y - 12, line, num_ink, lw);

            snprintf(line, sizeof(line), "%d", g_player_state.mana);
            const int rw = hud_text_width(line);
            int rx = amp_x + (HUD_AMPOLLA_W - rw) / 2;
            hud_text_w(buffer, rx, amp_y - 12, line, mana_blink_off ? (uint16_t)(RGB15(27, 8, 6) | BIT(15)) : num_ink, rw);
        }
#if ENCOUNTERS_PROTO
        {   // The mission object in hand, right of the Chalice (gone on delivery).
            const int held = g_quest.carrying & 0x1F;
            if (held) {
                int q = 0;
                while (!((held >> q) & 1)) q++;
                draw_quest_icon(buffer, 55, 166, q, 1);
            }
        }
#endif
#if ENCOUNTERS_PROTO
        {   // Active spell Viril Solar to the left of the Reliquary.
            const uint16_t *viril = (g_arpg.spell == 1) ? g_hud_viril_glifo : g_hud_viril_rayo;
            draw_hud_sprite(buffer, 203 - (HUD_VIRIL_RAYO_W / 2), SCREEN_H - HUD_VIRIL_RAYO_H,
                            HUD_VIRIL_RAYO_W, HUD_VIRIL_RAYO_H, viril);
        }
#endif
#if ENCOUNTERS_PROTO
        {   // ARPG: 3D liturgical chain for XP at bottom-center + compact "Nv N" above it.
            const int xp_needed = arpg_xp_needed(g_arpg.level);
            const int ready = g_player_state.god_mode ? 0 : (g_arpg.xp >= (uint32_t)xp_needed);
            const uint16_t lvl_ink = ready ? (RGB15(31, 27, 16) | BIT(15)) : (RGB15(27, 20, 11) | BIT(15));
            int fill_x = ready ? HUD_CADENA_W : (xp_needed > 0 ? (int)((g_arpg.xp * (uint32_t)HUD_CADENA_W) / (uint32_t)xp_needed) : 0);
            if (fill_x > HUD_CADENA_W) fill_x = HUD_CADENA_W;
            const int cx = (SCREEN_W - HUD_CADENA_W) / 2;
            const int cy = SCREEN_H - HUD_CADENA_H;
            draw_hud_chain(buffer, cx, cy, &s_pic_cadena, g_hud_cadena, fill_x);

            char nv_txt[24];
            if (ready) snprintf(nv_txt, sizeof(nv_txt), "Nv %d · Duerme", g_arpg.level);
            else snprintf(nv_txt, sizeof(nv_txt), "Nv %d", g_arpg.level);
            const int nw = hud_text_width(nv_txt);
            int nx = (SCREEN_W - nw) / 2;
            hud_text_w(buffer, nx, cy - 12, nv_txt, lvl_ink, nw);
        }
#endif
#if ENCOUNTERS_PROTO
        {   // Short notices (first-time tips, key, relic picked up, full bag), centred near the top of the touch screen: clear of the hero, the orbs and their numbers.
            const char *toast = pickups_loot_toast();
            if (toast && !dialog_active()) {
                const int icons = pickups_loot_toast_icons() & 0x1F;
                int n = 0;
                for (int q = 0; q < 5; q++) n += (icons >> q) & 1;
                const int iw = n ? n * (QUEST_ICON_PX + 2) + 2 : 0;      // icons + a gap before the text
                int x = (SCREEN_W - (iw + hud_text_width(toast))) / 2;
                for (int q = 0; q < 5; q++) {
                    if (!((icons >> q) & 1)) continue;
                    draw_quest_icon(buffer, x, 26, q, 0);
                    x += QUEST_ICON_PX + 2;
                }
                if (n) x += 2;
                hud_text(buffer, x, 30, toast, RGB15(27, 24, 18) | BIT(15));
            }
        }
        if (dialog_active()) draw_dialog_box(buffer);
        else if (enc_scene_arrow()) draw_look_arrow(buffer);
        if (boss_hud_active()) boss_draw_hud(buffer, SCREEN_W - 6, hud_text);      // thin bar from the right edge, above the orbs
        radial_render(buffer);                                                      // spell radial while L is held; no-op closed
#endif
        return;
    }

    // Hit points, right-aligned at the top.
    int max_hp = g_player_state.max_hp;
    int x0 = SCREEN_W - 6 - max_hp * 8;
    for (int i = 0; i < max_hp; i++)
        hud_square(buffer, x0 + i * 8, 6, 7, i < g_player_state.hp ? red : dark, edge);

    // Modifiers taken, one coloured square each, under the hit points.
    int mask = mods_owned_mask(), n = 0;
    for (int id = 0; id < MOD_COUNT; id++) {
        if (!(mask & (1 << id))) continue;
        hud_square(buffer, SCREEN_W - 6 - 6 - n * 8, 17, 6, mods_color(id), RGB15(2, 2, 3) | BIT(15));
        n++;
    }

    // Packs cleared, bottom left.
    char line[24];
    snprintf(line, sizeof(line), "Manadas %d de %d", g_encounter_mgr.packs_cleared, g_encounter_mgr.packs_total);
    hud_text(buffer, 6, SCREEN_H - 14, line, ink);

    // Modifier name: the pedestal the player is near, or the one just taken.
    const char *name = mods_hud_text();
    if (name) hud_text(buffer, (SCREEN_W - hud_text_width(name)) / 2, SCREEN_H - 32, name, RGB15(31, 28, 8) | BIT(15));
    const char *loot = pickups_loot_toast();
    if (!name && loot) hud_text(buffer, (SCREEN_W - hud_text_width(loot)) / 2, SCREEN_H - 32, loot, RGB15(26, 22, 12) | BIT(15));

    if (g_encounter_mgr.state == ENCOUNTER_STATE_CLEARED) {
        const char *msg = "Mazmorra completada";
        hud_text(buffer, (SCREEN_W - hud_text_width(msg)) / 2, 84, msg, RGB15(31, 28, 8) | BIT(15));
    }
}

// ---------------------------------------------------------------------------
// Presentation
// ---------------------------------------------------------------------------

static void present_vblank_begin(void) {
    PP_T0(pp_vw);
    swiWaitForVBlank();
#if defined(GODRAYS_PROTO) && GODRAYS_PROTO
    godrays_present();
#endif
    PP_ADD(PP_VWAIT, pp_vw);
    bgSetMapBase(s_bot_bg, s_bot_back_page);
    int old_page = s_bot_active_page;
    s_bot_active_page = s_bot_back_page;
    s_bot_back_page = old_page;
#if HW_SHADOWS
    // Bottom shadows go live in the same VBlank as the page they were built for.
    PP_T0(pp_hs);
    hwshadow_commit(0);
    PP_ADD(PP_SHADOW, pp_hs);
#endif
}

// Window/blend setup of both engines, once per frame inside VBlank.
static void present_screen_effects(void) {
    if (menu_is_open()) {
#if HW_SHADOWS
        if (g_hw_shadows_on) {
            hwshadow_screen_regs(1);
            hwshadow_screen_regs(0);
        } else {
            hwshadow_regs_off();
            REG_BLDCNT_SUB = 0;
            REG_DISPCNT_SUB &= ~DISPLAY_WIN0_ON;
        }
#else
        REG_BLDCNT_SUB = 0;
        REG_DISPCNT_SUB &= ~DISPLAY_WIN0_ON;
#endif
        REG_DISPCNT &= ~(DISPLAY_WIN0_ON | DISPLAY_SPR_WIN_ON);
        REG_BLDCNT = BIT(1) | (3 << 6);
        REG_BLDY = 9;
        return;
    }
#if HW_SHADOWS
    if (g_hw_shadows_on) {
        hwshadow_screen_regs(1);
        hwshadow_screen_regs(0);
        return;
    }
    hwshadow_regs_off();
#endif
    REG_BLDCNT = 0;
    REG_BLDY = 0;
}

static void present_hardware_bgs(int top_cam_x, int top_cam_y,
                                 int bot_cam_x, int bot_cam_y) {
    PP_T0(pp_bs);
    update_screen_hardware_bg(1, s_top_map_ptr, top_cam_x, top_cam_y);
    PP_ADD(PP_BGSUB, pp_bs);
    PP_T0(pp_bb);
    update_screen_hardware_bg(0, s_bot_map_ptr, bot_cam_x, bot_cam_y);
    PP_ADD(PP_BGBOT, pp_bb);
}

#if ENCOUNTERS_PROTO
// ---------------------------------------------------------------------------
// Boss screens (boss.c): the simulation stops, both views are frozen into RAM and drawn opaque on the actor pages.
// ---------------------------------------------------------------------------

static int s_boss_frozen_on;

static void boss_freeze_begin(void) {
#if HW_SHADOWS
    hwshadow_regs_off();
#endif
    REG_BLDCNT = 0;
    REG_BLDY = 0;
    REG_BLDCNT_SUB = 0;
    REG_BLDY_SUB = 0;
    bgHide(s_top_hw_bg);
    bgHide(s_bot_hw_bg);
    oamDisable(&oamMain);
    oamDisable(&oamSub);
    s_boss_frozen_on = 1;
}

static void boss_freeze_end(void) {
    uint32_t zero = 0;
    swiFastCopy(&zero, s_top_page, COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
    swiFastCopy(&zero, bot_page_ptr(8), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
    swiFastCopy(&zero, bot_page_ptr(24), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
    bgShow(s_top_hw_bg);
    bgShow(s_bot_hw_bg);
#if HW_SHADOWS || (defined(GODRAYS_PROTO) && GODRAYS_PROTO)
    oamEnable(&oamMain);
    oamEnable(&oamSub);
#endif
    s_top_map_ready = 0;
    s_bot_map_ready = 0;
    memset(s_dirty, 0, sizeof(s_dirty));
    memset(s_dirty_top, 0, sizeof(s_dirty_top));
    update_screen_hardware_bg(1, s_top_map_ptr, s_cam_x, s_cam_y - SCREEN_H);
    update_screen_hardware_bg(0, s_bot_map_ptr, s_cam_x, s_cam_y);
    s_boss_frozen_on = 0;
}

// One view as the player sees it, floor included (the hardware layers are not readable): actors with software shadows
// on a scratch page, then the floor under every transparent pixel.
static void boss_snapshot_screen(uint16_t *dst, int sub, int cam_x, int cam_y) {
    static DirtySpan spans[SCREEN_H];
    memset(spans, 0, sizeof(spans));
    memset(dst, 0, SCREEN_W * SCREEN_H * 2);
#if HW_SHADOWS
    const int hw = g_hw_shadows_on;
    g_hw_shadows_on = 0;
    render_screen(dst, spans, cam_x, cam_y, sub, NULL, NULL, NULL);
    g_hw_shadows_on = hw;
#else
    render_screen(dst, spans, cam_x, cam_y, sub, NULL, NULL, NULL);
#endif
    for (int y = 0; y < SCREEN_H; y++) {
        uint16_t *row = dst + y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; x++)
            if (!row[x]) row[x] = world_floor_color(cam_x + x, cam_y + y);
    }
}

// Both frozen views. The victory one shows the boss in its last pose (it is already gone from the pool) and none of the
// death debris, so it can fade with everything else.
static void boss_snapshot_all(void) {
    int slot = -1;
    if (boss_state() == BOSS_VICTORY) {
        memset(s_death_chunks, 0, sizeof(s_death_chunks));
        const Enemy *pose = boss_last_pose();
        for (int i = 0; pose && i < MAX_ENEMIES; i++)
            if (!g_enemies[i].active) { slot = i; break; }
        if (slot >= 0) {
            g_enemies[slot] = *pose;
            g_enemies[slot].active = 1;
            g_enemies[slot].hp = 1;
            g_enemies[slot].hit_timer = 0;
        }
    }
    uint16_t *top = boss_snapshot_buffer(1);
    uint16_t *bot = boss_snapshot_buffer(0);
    if (!top || !bot) { if (slot >= 0) g_enemies[slot].active = 0; return; }
    boss_snapshot_screen(top, 1, s_cam_x, boss_focus_view_y());   // boss in the middle
    boss_snapshot_screen(bot, 0, s_cam_x, s_cam_y);
    if (slot >= 0) g_enemies[slot].active = 0;
    boss_snapshot_commit(s_cam_x);
}
#endif

// ---------------------------------------------------------------------------
// Enemies
// ---------------------------------------------------------------------------

static void enemies_init(void) {
    encounters_init(&g_encounter_mgr);
    memset(g_enemies, 0, sizeof(g_enemies));
    if (!s_strip_mode) encounters_spawn(&g_encounter_mgr, g_enemies, MAX_ENEMIES);
}

static int abs_int(int v) { return v < 0 ? -v : v; }

static int aim_dir_from_screen(int dx, int dy);
// Same sectors with a margin: the facing is kept while the aim stays inside its sector widened by ~20 %, so it does not flicker on a boundary.
static int aim_dir_sticky(int dx, int dy, int cur) {
    const int ax = abs_int(dx), ay = abs_int(dy);
    int keep = 0;
    if (cur == 0 || cur == 4) keep = (cur == 0 ? dy > 0 : dy < 0) && ax * 10 < ay * 6;
    else if (cur == 2 || cur == 6) keep = (cur == 2 ? dx < 0 : dx > 0) && ay * 10 < ax * 6;
    else keep = ax * 10 >= ay * 4 && ay * 10 >= ax * 4 && (dx < 0) == (cur == 1 || cur == 3) && (dy < 0) == (cur == 3 || cur == 5);
    return keep ? cur : aim_dir_from_screen(dx, dy);
}

static int aim_dir_from_screen(int dx, int dy) {
    int ax = abs_int(dx), ay = abs_int(dy);
    if (ax * 2 < ay) dx = 0;
    else if (ay * 2 < ax) dy = 0;
    else {
        dx = dx < 0 ? -1 : 1;
        dy = dy < 0 ? -1 : 1;
    }
    if (dx == 0) return dy >= 0 ? 0 : 4;
    if (dy == 0) return dx < 0 ? 2 : 6;
    if (dx < 0) return dy > 0 ? 1 : 3;
    return dy < 0 ? 5 : 7;
}

// What a death needs to cut its chunks out of the sprite: queued when a frame has many deaths.
typedef struct {
    fixed x, y;
    fixed hit_vx, hit_vy;
    int char_id, dir, frame, clip;
} DeathSpawn;

static void death_chunks_spawn(const DeathSpawn *e) {
    const fixed hit_vx = e->hit_vx, hit_vy = e->hit_vy;
    CampSprite cs;
    const int is_farol = e->char_id < 0;                    // the Farol de Absolucion breaks into chunks of its own sprite
    const int is_camp = !is_farol && (e->char_id == CHAR_CAMPANERO) && campanero_sprite_get(e->clip, e->dir, e->frame & 7, &cs);
    if (!is_camp && !is_farol && !chars_ready(e->char_id)) return;
    static const uint8_t farol_bounds[4] = { 0, 0, FAROL_W, FAROL_H };
    const uint8_t *bounds = is_farol ? farol_bounds : is_camp ? cs.bounds : g_character_frame_bounds[e->char_id][e->dir][e->frame];
    int min_x = bounds[0], min_y = bounds[1];
    int width = bounds[2], height = bounds[3];
    if (width == 0 || height == 0) return;
    int sw = is_farol ? FAROL_W : g_characters[e->char_id].sprite_w;
    const int anchor = is_farol ? FAROL_H - 3 : s_char_ground_anchor[e->char_id][e->dir];
    const uint16_t *frame = is_farol ? g_farol_pix : is_camp ? cs.pix : character_frame_ptr(e->char_id, e->dir, e->frame);

    for (int piece = 0; piece < 6; piece++) {
        int column = piece & 1;
        int row = piece >> 1;
        int lx = ((2 * column + 1) * width) / 4 - DEATH_CHUNK_SIZE / 2;
        int ly = ((row + 1) * height) / 4 - DEATH_CHUNK_SIZE / 2;
        int max_lx = width - DEATH_CHUNK_SIZE;
        int max_ly = height - DEATH_CHUNK_SIZE;
        if (max_lx < 0) max_lx = 0;
        if (max_ly < 0) max_ly = 0;
        if (lx < 0) lx = 0;
        if (ly < 0) ly = 0;
        if (lx > max_lx) lx = max_lx;
        if (ly > max_ly) ly = max_ly;
        int sx = min_x + lx;
        int sy = min_y + ly;

        uint32_t seed = s_death_chunk_seed++;
        DeathChunk *chunk = &s_death_chunks[seed % MAX_DEATH_CHUNKS];
        int opaque = 0;
        for (int y = 0; y < DEATH_CHUNK_SIZE; y++) {
            for (int x = 0; x < DEATH_CHUNK_SIZE; x++) {
                uint16_t color = (lx + x < width && ly + y < height)
                    ? frame[(ly + y) * sprite_pitch(width) + lx + x] : 0;
                chunk->pixels[y * DEATH_CHUNK_SIZE + x] = color;
                opaque |= (color & BIT(15)) != 0;
            }
        }
        if (!opaque) {
            chunk->active = 0;
            continue;
        }

        uint32_t hash = seed * 0x45d9f3bu + (uint32_t)piece * 0x27d4eb2du;
        hash ^= hash >> 16;
        int offset_x = sx + DEATH_CHUNK_SIZE / 2 - sw / 2;
        int offset_y = sy + DEATH_CHUNK_SIZE / 2 - anchor;
        fixed screen_x = offset_x * (1 << FIXED_SHIFT);
        fixed screen_y = offset_y * (1 << FIXED_SHIFT);
        chunk->x = e->x + screen_x;
        chunk->y = e->y + screen_y;

        fixed impulse_x = hit_vx / 16 + (int)(hash & 0x3ffu) - 512;
        fixed impulse_y = hit_vy / 16 + (int)((hash >> 10) & 0x3ffu) - 512;
        chunk->vx = impulse_x;
        chunk->vy = impulse_y;
        chunk->z = (fixed)(1 + ((hash >> 20) & 3u)) << FIXED_SHIFT;
        chunk->vz = (fixed)(512 + ((hash >> 18) & 255u));
        chunk->life = (uint8_t)(28 + ((hash >> 24) & 7u));
        chunk->active = 1;
    }
}

// Registered with enemy_set_death_hook(); enemy_hit() (gameplay.c) calls it on a kill.
// Cutting the six chunks of a death out of its sprite is the costliest part of a kill (it copies
// sprite pixels), so a frame cuts at most DEATH_SPAWNS_PER_FRAME deaths and queues the rest for the
// following frames (death_chunks_frame_begin). Normal play kills one or two enemies per frame and
// never sees the cap; a mass kill spreads its debris over a few frames instead of one long frame.
#define DEATH_SPAWNS_PER_FRAME 2
#define MAX_PENDING_DEATHS 16
static DeathSpawn s_pending_deaths[MAX_PENDING_DEATHS];
static int s_pending_head, s_pending_count;
static int s_death_spawn_budget = DEATH_SPAWNS_PER_FRAME;

// Start of a simulated frame: refill the budget and cut the queued deaths first, oldest first.
static void death_chunks_frame_begin(void) {
    s_death_spawn_budget = DEATH_SPAWNS_PER_FRAME;
    while (s_pending_count > 0 && s_death_spawn_budget > 0) {
        death_chunks_spawn(&s_pending_deaths[s_pending_head]);
        s_pending_head = (s_pending_head + 1) & (MAX_PENDING_DEATHS - 1);
        s_pending_count--;
        s_death_spawn_budget--;
    }
}

static void on_enemy_death(const Enemy *e, fixed hit_vx, fixed hit_vy) {
    CRASH_MARK(CL_DEATH_CHUNKS, e->char_id, e->dir);
    DeathSpawn spawn = { e->x, e->y, hit_vx, hit_vy, e->char_id, e->dir, e->frame, e->kneel };
    if (e->home_flags & ENEMY_HOME_FAROL) {                  // a farol breaks: chunks of its sprite, no loot, no xp (the encounter pays)
        spawn.char_id = -1;
        if (g_death_phase == DEATH_BOOKKEEPING) return;
        if (s_death_spawn_budget > 0) { s_death_spawn_budget--; death_chunks_spawn(&spawn); }
        else if (s_pending_count < MAX_PENDING_DEATHS) {
            s_pending_deaths[(s_pending_head + s_pending_count) & (MAX_PENDING_DEATHS - 1)] = spawn;
            s_pending_count++;
        }
        return;
    }
    const int dead_slot = (e >= g_enemies && e < g_enemies + MAX_ENEMIES) ? (int)(e - g_enemies) : -1;
    const int dead_was_ally = dead_slot >= 0 && dead_slot < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[dead_slot];
    if (g_death_phase == DEATH_BOOKKEEPING) {
        // Viatico: the victim is held suspended; the death animation comes later (DEATH_VISUALS), the counts are due now.
    } else if (dead_was_ally) {
        // Levantar: a raised ally lies down again as a corpse (allies.c), no melt and no chunks.
    } else if (remate_killing()) {
        // Remate: no melt and no chunks, the two halves of the finisher stay on the floor (remate.c); with the Levantar tome
        // the Exvoto also leaves its body, which allies.c puts on the floor when the cell ends.
    } else if (e->type == ENEMY_TYPE_EXVOTO) {
        exvoto_melt_spawn(e);                 // wax: it melts instead of breaking into chunks
    } else if (s_death_spawn_budget > 0) {
        s_death_spawn_budget--;
        death_chunks_spawn(&spawn);
    } else if (s_pending_count < MAX_PENDING_DEATHS) {
        s_pending_deaths[(s_pending_head + s_pending_count) & (MAX_PENDING_DEATHS - 1)] = spawn;
        s_pending_count++;
    }
    if (g_death_phase == DEATH_VISUALS) { CRASH_MARK(CL_DEATH_HOOK_DONE, 0, 0); return; }
#if ENCOUNTERS_PROTO
    // ARPG: the hook gets a const pointer into g_enemies. An ally drops no loot; its corpse and the finished Exvotos' (allies.c).
    allies_on_enemy_death(e, g_enemies, MAX_ENEMIES);
    if (!dead_was_ally) enc_voto_enemy_died(e);         // M3: a kill of the hero breaks the Voto de Abstencion
    {   // ARPG: experiencia directa al matar (sin runas en el suelo) y caída de reliquias.
        int floor = enc_current_encounter();        // fixed level of the room the hero is in
        int xp = (dead_was_ally || (e->home_flags & ENEMY_HOME_ANSELMO)) ? 0 : arpg_enemy_xp(e->type, floor);   // Anselmo pays through the encounter (280 xp + the key), not as an Ojo
        if (xp > 0) arpg_add_xp(xp);
        if (!dead_was_ally && !(e->home_flags & ENEMY_HOME_ANSELMO)) pickups_drop_enemy_loot(e->type, floor, e->x, e->y);
    }
#endif
    weapons_enemy_died(e);                    // Martirio Contagioso (needs the burn layers, still intact here)
#if !ENCOUNTERS_PROTO
    if (s_strip_mode) {
        pickups_enemy_killed(e);
    }
#endif
    CRASH_MARK(CL_DEATH_HOOK_DONE, 0, 0);
}

static void death_chunks_update(void) {
    for (int i = 0; i < MAX_DEATH_CHUNKS; i++) {
        DeathChunk *chunk = &s_death_chunks[i];
        if (!chunk->active) continue;
        chunk->x += chunk->vx;
        chunk->y += chunk->vy;
        if (chunk->z > 0 || chunk->vz > 0) {
            chunk->z += chunk->vz;
            chunk->vz -= 48;
            if (chunk->z <= 0) {
                chunk->z = 0;
                chunk->vz = 0;
            }
        } else {
            chunk->vx = (chunk->vx * 3) / 4;
            chunk->vy = (chunk->vy * 3) / 4;
        }
        if (--chunk->life == 0) chunk->active = 0;
    }
}

static void weapons_and_effects_update(void) {
    weapons_set_hero_pos(TO_INT(s_player.x), TO_INT(s_player.y));
    weapons_update(g_enemies, MAX_ENEMIES);
    glifo_update(g_enemies, MAX_ENEMIES);
    cfx_update();
    death_chunks_update();
    exvoto_melt_update();
}

static void strip_shift_world_y(int dy_px) {
    fixed shift = TO_FIXED(dy_px);
    s_player.y += shift;
    for (int i = 0; i < MAX_ENEMIES; i++)
        if (g_enemies[i].active) {
            g_enemies[i].y += shift;
            if (g_enemies[i].home_flags & ENEMY_HOME_SET) *enemy_home_y(&g_enemies[i]) += dy_px;   // the post moves with the world
        }
    for (int i = 0; i < MAX_DEATH_CHUNKS; i++)
        if (s_death_chunks[i].active) s_death_chunks[i].y += shift;
    for (int i = 0; i < s_pending_count; i++)
        s_pending_deaths[(s_pending_head + i) & (MAX_PENDING_DEATHS - 1)].y += shift;
    exvoto_melt_shift_y(dy_px);
    chains_shift_y(dy_px);
    lev_auras_shift_y(dy_px);
    lev_tier3_shift_y(dy_px);
    remate_shift_y(dy_px);
#if SOUND_TEST
    sound_test_shift_y(dy_px);
#endif
    s_cam_y += dy_px;
    weapons_shift_y(dy_px);
    glifo_shift_y(dy_px);
    cfx_shift_y(dy_px);
    pickups_shift_y(dy_px);
    enemy_puddles_shift_y(dy_px);

    // The rebase moves the world and the camera by the same rows, so what is on screen does not
    // change and the BG tile caches stay valid. Shifting the streaming reference by those rows
    // keeps the map ring in place: a shift that is a multiple of BG_RING_H rows (96 % 32 == 0)
    // rewrites nothing. Any other shift falls back to a full reset of the caches.
    int tile_shift = dy_px >> 3;
    if ((dy_px & 7) == 0 && tile_shift % BG_RING_H == 0) {
        s_top_map_tile_y += tile_shift;
        s_bot_map_tile_y += tile_shift;
    } else {
        init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
        init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
        s_top_map_ready = 0;
        s_bot_map_ready = 0;
    }
    // Dirty spans are screen-space and remain valid because the camera and every
    // world-space effect move by the same amount; the next pass clears them.
}

// Rebase preparation, nav side: the walkable flags of the top rows of the next window are computed
// in slices while the window is being prepared, so the shift frame only copies them.
#define NAV_STAGE_NODES_PER_FRAME 96    // 1536 nodes of a rebase: 16 frames
static void strip_nav_stage_step(void) {
    if (strip_stage_enter()) {
        nav_stage_step(STRIP_SHIFT_PX / NAV_NODE_PX, NAV_STAGE_NODES_PER_FRAME, strip_stage_id());
        strip_stage_leave();
    }
}

#define NAV_BUDGET_PER_FRAME 300   // BFS node expansions per frame (a full field takes ~10 frames; measure with PERF_PROFILE)

static void enemies_update(void) {
    CP_BEGIN(CP_EN_ALL);
    CP_BEGIN(CP_EN_NAV);
    nav_set_goal(TO_INT(s_player.x), TO_INT(s_player.y));
    nav_update(NAV_BUDGET_PER_FRAME);
    CP_END(CP_EN_NAV);
    enemy_ai_set_view(s_cam_x, s_cam_y - SCREEN_H, s_cam_y + SCREEN_H);
    CP_BEGIN(CP_EN_AI);
    enemy_ai_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
    CP_END(CP_EN_AI);
    CP_BEGIN(CP_EN_ENC);
    encounters_update(&g_encounter_mgr, g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
    CP_END(CP_EN_ENC);
    CP_BEGIN(CP_EN_MODS);
    mods_update(s_player.x, s_player.y);
    CP_END(CP_EN_MODS);
    CP_END(CP_EN_ALL);
}

#if ENCOUNTERS_PROTO
static void arpg_tips_tick(void);
#endif
// Strip mode (DESIGN-ROGUELIKE.md 6.0): the horde from above replaces the v0.2 packs and modifiers.
// Runs in the enemies slot of the frame so PERF_PROFILE charges it to `en`.
static void strip_enemies_update(void) {
#if CATHEDRAL_PLAYGROUND && CATHEDRAL_AI == 0
    // Fixed sandbox dummies replace the procedural horde in the review ROM.
    return;
#endif
#if COBERTURA_PRUEBA
    return;                 // bench test ROM: no enemies at all
#endif
    CP_BEGIN(CP_EN_ALL);
    CP_BEGIN(CP_EN_NAV);
    nav_set_goal(TO_INT(s_player.x), TO_INT(s_player.y));
    nav_update(NAV_BUDGET_PER_FRAME);
    CP_END(CP_EN_NAV);
#if ENCOUNTERS_PROTO
    // Encounters and corridors replace the horde, the tide, the gems and the hearts (DESIGN-ROGUELIKE.md 6.13.6).
    enemy_ai_set_view(s_cam_x, s_cam_y - SCREEN_H, s_cam_y + SCREEN_H);
    CP_BEGIN(CP_EN_AI);
    enemy_ai_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
    CP_END(CP_EN_AI);
    CP_BEGIN(CP_EN_ENC);
    // Resurreccion (allies.c) desenganchada: Levantar queda fuera de la protodemo (DESIGN.md §5).
    enc_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
    CP_END(CP_EN_ENC);
#if ARPG_BOXEO
    boxeo_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
#endif
#if ARPG_EXVOTO_TEST
    exvoto_test_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
#endif
#if ARPG_OJO_TEST
    ojo_test_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
#endif
#if ARPG_REMATE_TEST
    remate_test_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
#endif
#if SOUND_TEST
    sound_test_update(g_enemies, MAX_ENEMIES, TO_INT(s_player.x), TO_INT(s_player.y));
#endif
    CP_BEGIN(CP_EN_MODS);
    pickups_update(s_player.x, s_player.y, &g_player_state);     // ARPG: remate orbs (health, mana)
    arpg_tips_tick();
    dmg_numbers_set_player_pos(s_player.x, s_player.y);
    dmg_numbers_update();
    CP_END(CP_EN_MODS);
    CP_END(CP_EN_ALL);
    return;
#endif
#if !CATHEDRAL_PLAYGROUND || CATHEDRAL_AI == 2
    horde_update(g_enemies, MAX_ENEMIES, s_player.y, s_cam_y - SCREEN_H);
#endif
    enemy_ai_set_view(s_cam_x, s_cam_y - SCREEN_H, s_cam_y + SCREEN_H);
    enemy_ai_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
    pickups_update(s_player.x, s_player.y, &g_player_state);
    dmg_numbers_set_player_pos(s_player.x, s_player.y);
    dmg_numbers_update();
}

#if ENCOUNTERS_PROTO
// Avisos de primera vez (DESIGN 7): rotulo corto en la pantalla tactil, una sola vez por partida.
// A reeling enemy at the reach of L that Levantar could chain (same eligibility as allies.c: Exvoto, Bebe, Monaguillo; Parroco / Monja
// with Desacato; never don Tomas). Same reach as the finisher (remate.c).
static __attribute__((noinline)) int tip_chainable_in_reach(void) {
    const int range = REMATE_RANGE * (100 + g_mods.remate_range_bonus) / 100;
    const int hx = TO_INT(s_player.x), hy = TO_INT(s_player.y);
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const Enemy *e = &g_enemies[i];
        if (g_enemy_ally[i] || !e->active || e->hp <= 0 || e->state != ENEMY_STATE_WOBBLE) continue;
        if (e->type != ENEMY_TYPE_EXVOTO && e->type != ENEMY_TYPE_BEBE && e->type != ENEMY_TYPE_MONAGUILLO &&
            !lev_tier3_eligible(e->type)) continue;
        if (enc_is_tomas(e)) continue;
        const int dx = TO_INT(e->x) - hx, dy = TO_INT(e->y) - hy;
        if (dx * dx + GROUND_DY2(dy) <= range * range) return 1;
    }
    return 0;
}

static void arpg_tips_tick(void) {
    if (s_mana_flash > 0) s_mana_flash--;
    if (!(g_arpg.tips & ARPG_TIP_LEVANTAR) && arpg_inv_has_spell(ARPG_SPELL_LEVANTAR) && tip_chainable_in_reach()) {
        // The first reeling Exvoto with the tome of Levantar on: the warning names both choices (DESIGN.md 18)
        arpg_tip_take(ARPG_TIP_LEVANTAR);
        arpg_tip_take(ARPG_TIP_REMATE);
        pickups_toast("L: rematar · Lápiz: encadenar", 180);
    } else if (!(g_arpg.tips & ARPG_TIP_REMATE) && remate_target_in_reach(g_enemies, MAX_ENEMIES, s_player.x, s_player.y)) {
        arpg_tip_take(ARPG_TIP_REMATE);
        pickups_toast("L: rematar", 180);
    } else if (!(g_arpg.tips & ARPG_TIP_GLIFO) && arpg_inv_has_spell(ARPG_SPELL_GLIFO)) {
        arpg_tip_take(ARPG_TIP_GLIFO);
        pickups_toast("Mantén L y toca el Glifo", 180);
    }
}
#endif

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------

static void player_init(void) {
    dmg_numbers_reset();
    s_player.x = TO_FIXED(g_arena->player_x);
    s_player.y = TO_FIXED(g_arena->player_y);
    s_player.dir = DIR_SOUTH;
#if ARPG_OJO_TEST && ENCOUNTERS_PROTO
    {   // arpg-ojo: the run starts in the room (where the real game lands the hero), not on the strip's default spot
        int ax = g_arena->player_x, ay = g_arena->player_y, adir = DIR_NORTH;
        enc_room_arrival(&ax, &ay, &adir);
        s_player.x = TO_FIXED(ax);
        s_player.y = TO_FIXED(ay);
        s_player.dir = adir;
    }
#endif
    s_player.frame = 0;
    s_player.is_moving = 0;
    s_player.anim_timer = 0;
    s_player.char_id = CHAR_HERO;
    s_crouched = 0;
    s_crouch_timer = 0;
    g_hero_crouched = 0;

    mods_reset();
    upgrades_reset((uint32_t)cpuGetTiming() ^ s_frame_index ^ 0x55504752u);   // DESIGN-ROGUELIKE.md 6.12: after mods_reset
    player_state_init(&g_player_state);
    weapons_init();

    enemies_init();
}

// Stylus edges are tracked every presented frame (hitstop included) and latched
// until the simulation consumes them, so a short tap is never lost.
static int s_prev_touch_down = 0;
static int s_latch_pressed = 0;
static int s_latch_released = 0;
static int s_last_touch_x = 0;
static int s_last_touch_y = 0;
static int glifo_is_spell(void) {   // the Glifo is the active spell: the stylus casts it and never roots the hero
#if ENCOUNTERS_PROTO
    return g_arpg.spell == 1 && arpg_inv_has_spell(ARPG_SPELL_GLIFO);
#else
    return 0;
#endif
}
static int s_lev_stroke = 0;      // this stylus stroke started on a Levantar target (tome equipped)
static int s_rooted = 0;          // the sniper is aiming: the player stands still

// Paso de Procesion / Via Crucis walk speed (% of normal) while the Rayo is being charged; 0 when neither applies. With both, the higher one.
static int procession_pct_now(void) {
    int pct = s_rooted && upgrades_has_relic(RELIC_PROCESION) ? 35 : 0;
    if (s_rooted && arpg_inv_has_mechanic(ARPG_MECH_VIA_CRUCIS)) {
        const int via = arpg_inv_mechanic_value(ARPG_MECH_VIA_CRUCIS);
        if (via > pct) pct = via;
    }
    return pct;
}

#define AIM_CHEST_H 16            // height used to pick the facing direction from the stylus

static void touch_track(int touch_down, int touch_x, int touch_y) {
    if (touch_down && !s_prev_touch_down) s_latch_pressed = 1;
    if (!touch_down && s_prev_touch_down) s_latch_released = 1;
    s_prev_touch_down = touch_down;
    if (touch_down) {
        s_last_touch_x = touch_x;
        s_last_touch_y = touch_y;
    }
}

// Muzzle of the weapon for the current direction and frame: the lab exports it as
// an offset from the ground anchor plus a height above the ground.
static void player_muzzle(fixed *mx, fixed *my, int *mh) {
    const int8_t *m = s_hero_clip_frame >= 0
        ? g_hero_shot_muzzle[s_player.dir][s_hero_clip_frame]
        : g_character_muzzle[hero_cid()][s_player.dir][s_player.frame];
    *mx = s_player.x + TO_FIXED(m[0]);
    *my = s_player.y + TO_FIXED(m[1]);
    *mh = m[2];
}

// Awake, living enemies count as "in combat"; dormant, praying (asleep), dead, suspended and
// remate-held ones do not.
static int cam_enemy_in_combat(const Enemy *e) {
    if (!e->active || e->hp <= 0) return 0;
    if (allies_is_ally(e, g_enemies)) return 0;   // one's own chained ones are not a threat: the camera ignores them
    switch (e->state) {
        case ENEMY_STATE_DEAD:
        case ENEMY_STATE_DORMANT:
        case ENEMY_STATE_PRAY:
        case ENEMY_STATE_SUSPENDED:
        case ENEMY_STATE_REMATE:
            return 0;
        default:
            return 1;
    }
}

// Group camera (DESIGN-ROGUELIKE.md 6.3): aim between the hero and the proximity-weighted centroid of the
// awake enemies. Returns 1 while it drives the anchor, 0 when there is no combat.
static int update_camera_group(void) {
    int hx = player_screen_x(s_player.x, s_player.y);
    int hy = player_screen_y(s_player.x, s_player.y);
    int32_t sum_w = 0, sum_wdy = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const Enemy *e = &g_enemies[i];
        if (!cam_enemy_in_combat(e)) continue;
        int dy = hy - player_screen_y(e->x, e->y);       // > 0: enemy above the hero
        int dx = hx - player_screen_x(e->x, e->y);
        int ady = dy < 0 ? -dy : dy;
        int adx = dx < 0 ? -dx : dx;
        if (ady > CAM_GROUP_MAX_DY) continue;
        int w = CAM_GROUP_K - ady - (adx >> 1);
        if (w < 1) w = 1;
        sum_w += w;
        sum_wdy += w * dy;
    }
    if (sum_w == 0) {
        s_cam_in_combat = 0;
        return 0;
    }
    if (!s_cam_in_combat) {
        // Combat starts: ease from the current anchor, no jump.
        s_cam_in_combat = 1;
        s_cam_anchor_fp = s_cam_anchor_y << 8;
    }
    int mean_dy = (int)div32(sum_wdy, sum_w);
    int target = (SCREEN_H / 2 + (mean_dy >> 1)) << 8;
    int lo = CAM_GROUP_MIN_ANCHOR << 8, hi = CAM_GROUP_MAX_ANCHOR << 8;
    if (target < lo) target = lo;
    if (target > hi) target = hi;
    int diff = target - s_cam_anchor_fp;
    int step = diff >> 4;                                 // exponential ease: fast when far, slow on arrival
    if (step == 0 && diff != 0) step = diff > 0 ? 64 : -64;
    if (step > CAM_GROUP_MAX_STEP) step = CAM_GROUP_MAX_STEP;
    if (step < -CAM_GROUP_MAX_STEP) step = -CAM_GROUP_MAX_STEP;
    if ((diff > 0 && step > diff) || (diff < 0 && step < diff)) step = diff;
    s_cam_anchor_fp += step;
    // Keep the hero inside the band even if the anchor was outside it when combat began.
    if (s_cam_anchor_fp < lo) s_cam_anchor_fp = lo;
    if (s_cam_anchor_fp > hi) s_cam_anchor_fp = hi;
    s_cam_anchor_y = s_cam_anchor_fp >> 8;
    s_cam_anchor_target = s_cam_anchor_y;                 // look-ahead resumes from here without a jump
    s_cam_dir_intent = 0;
    s_cam_dir_frames = 0;
    return 1;
}

static void update_camera_lookahead(int sdy, int moved) {
    if (sdy != 0 && moved) {
        int dir = (sdy < 0) ? -1 : 1;
        if (dir == s_cam_dir_intent) {
            if (s_cam_dir_frames < CAM_LOOK_DELAY_FRAMES) s_cam_dir_frames++;
        } else {
            s_cam_dir_intent = dir;
            s_cam_dir_frames = 1;
        }
        if (s_cam_dir_frames >= CAM_LOOK_DELAY_FRAMES) {
            s_cam_anchor_target = (dir < 0) ? CAM_ANCHOR_UP : CAM_ANCHOR_DOWN;
        }
    } else {
        s_cam_dir_intent = 0;
        s_cam_dir_frames = 0;
        // Freeze the look-ahead target on stop/strafe so the ground stays still under the stylus.
        s_cam_anchor_target = s_cam_anchor_y;
    }

    if (s_cam_anchor_y < s_cam_anchor_target) {
        s_cam_anchor_y += CAM_LOOK_STEP_PX;
        if (s_cam_anchor_y > s_cam_anchor_target) s_cam_anchor_y = s_cam_anchor_target;
    } else if (s_cam_anchor_y > s_cam_anchor_target) {
        s_cam_anchor_y -= CAM_LOOK_STEP_PX;
        if (s_cam_anchor_y < s_cam_anchor_target) s_cam_anchor_y = s_cam_anchor_target;
    }
}

// The camera follows the player but stays inside the arena: horizontally the view never leaves
// the floor image, and vertically the player stays on the touch screen (the upper screen shows
// the strip above it) with at most half a screen of void beyond the arena edge.
static void update_camera(void) {
    int x = player_screen_x(s_player.x, s_player.y) - SCREEN_W / 2;
    int y = player_screen_y(s_player.x, s_player.y) - s_cam_anchor_y;
    int max_x = g_arena->world_w - SCREEN_W;
    if (max_x <= 0) x = max_x / 2;
    else if (x < 0) x = 0;
    else if (x > max_x) x = max_x;
    int min_y = SCREEN_H / 2;
    int max_y = g_arena->world_h - SCREEN_H / 2;
    if (y < min_y) y = min_y;
    if (y > max_y) y = max_y;
#if ENCOUNTERS_PROTO
    x = ENC_CAM_X;                    // one screen wide: the view never scrolls sideways (DESIGN-ROGUELIKE.md 6.13.6)
    y -= g_enc_debug.cam_up;          // debug (the plant guide): look further up
    if (!camp_active()) {              // the room ends at its south edge (barrier): the view never shows floor beyond it
        const int max_south = enc_room_floor_bottom() - SCREEN_H;
        if (y > max_south) y = max_south;
    }
#endif
    s_cam_x = x;
    s_cam_base_y = y;
    s_cam_y = y + s_scene_cam_off;
}

#if ENCOUNTERS_PROTO
// Once per frame, also while the game is frozen: eases the scene's camera offset towards Leonor (centred on the upper screen) or back to 0.
static void scene_cam_step(void) {
    int lx, ly, want = 0;
    if (enc_scene_focus(&lx, &ly)) {
        int ty = player_screen_y(TO_FIXED(lx), TO_FIXED(ly)) - 24 + SCREEN_H / 2;   // her chest in the middle of the upper screen
        const int min_y = SCREEN_H / 2, max_south = enc_room_floor_bottom() - SCREEN_H;
        if (ty > max_south) ty = max_south;
        if (ty < min_y) ty = min_y;
        want = ty - s_cam_base_y;
    }
    int d = want - s_scene_cam_off;
    if (d != 0) {
        int step = d / 6;
        if (step == 0) step = d > 0 ? 1 : -1;
        s_scene_cam_off += step;
    }
    s_cam_y = s_cam_base_y + s_scene_cam_off;
}
#endif

static void camera_init(void) {
    s_cam_anchor_y = s_strip_mode ? CAM_ANCHOR_UP : (SCREEN_H / 2);
    s_cam_anchor_target = s_cam_anchor_y;
    s_cam_dir_intent = 0;
    s_cam_dir_frames = 0;
    s_cam_in_combat = 0;
    s_cam_anchor_fp = s_cam_anchor_y << 8;
    update_camera();
}

// ARPG combo de punetazos (DESIGN.md 2, punch.h): L corto. Durante el golpe o en su ventana de encadenado
// saca el siguiente; si no, empieza por el directo. Andando no hay soft-lock: el golpe va en la direccion de
// movimiento (y solo alcanza el cono frontal), para no girarse hacia un enemigo que queda detras.
static void arpg_punch(Enemy *enemies, int max_enemies) {
    if (glifo_busy()) return;                      // rezando: el heroe no pega
    const int soft_lock = !s_player.is_moving;
    if (punch_try_chain(enemies, max_enemies, s_player.x, s_player.y, s_player.dir, soft_lock)) return;
    punch_start(enemies, max_enemies, s_player.x, s_player.y, s_player.dir, PUNCH_MOVE_A, soft_lock);
}

// ARPG L tap/hold state (see player_update).
static int s_l_frames = 0;
static int s_l_tracking = 0;
static int s_l_consumed = 0;   // this L press already fired (hold, remate or punch); cleared only when L is released

// Early-return paths skip the L input code: drop the tracking so it cannot get stuck.
static void l_tracking_abort(uint32_t keys) {
    s_l_tracking = 0;
    if (!(keys & KEY_L)) s_l_consumed = 0;
}

#define WALK_STRIDE_PCT 61   // stance foot travel of the hero's walk sheet, % of the advance per frame step (tools measure, see evidence via_crucis_andar2)
static void player_update(uint32_t keys, uint32_t keys_down) {
    // The streamed charge-walk slot is only valid while its group is loaded and is re-chosen below; every early return (death, remate,
    // Levantar) leaves the normal hero.
    s_player.char_id = s_crouched ? CHAR_HERO_CROUCH_WALK : CHAR_HERO;
    s_procession_walk = 0;
    if (g_player_state.invuln_timer > 0) g_player_state.invuln_timer--;
    // The spell radial lives only while L is held; releasing it on any code path closes it.
    if (!(keys & KEY_L)) radial_close();

    if (g_player_state.is_dead) {
        l_tracking_abort(keys);
        remate_reset();
        punch_reset();
        levgesto_cancel();
        s_player.is_moving = 0;
        s_player.frame = 0;
        s_shot_active = 0;
        s_hero_clip_frame = -1;
        s_crouched = 0;
        s_crouch_timer = 0;
        g_hero_crouched = 0;
        s_player.char_id = CHAR_HERO;
        return;
    }
    // Remate (DESIGN.md 17.4.8): the finisher owns the hero (invulnerable, no move, no shot) until it ends.
    {
        int dir = s_player.dir;
        remate_update(g_enemies, MAX_ENEMIES, &s_player.x, &s_player.y, &dir);
        if (dir != s_player.dir) { s_player.dir = dir; s_rooted = 0; s_shot_active = 0; }
    }
    if (remate_approaching()) {
        // Remate dash: the hero runs to the cell's start point with the normal walk cycle (no input, no shot).
        s_rooted = 0;
        s_player.is_moving = 1;
        s_shot_active = 0;
        s_hero_clip_frame = -1;
        s_latch_pressed = s_latch_released = 0;
        // The dash is faster than the walk (REMATE_DASH_SPEED px per frame): the run cycle goes at the pace of that advance.
        s_player.anim_timer += (256 * 256 * REMATE_DASH_SPEED) / (g_characters[CHAR_HERO].speed * HERO_WALK_SPEED_MULT);
        while (s_player.anim_timer >= HERO_RUN_STEP_256) {
            s_player.anim_timer -= HERO_RUN_STEP_256;
            s_player.frame = hero_run_next(s_player.frame);
        }
        l_tracking_abort(keys);
        update_camera();
        return;
    }
    if (remate_active()) {
        s_rooted = 0;
        s_player.is_moving = 0;
        s_player.frame = 0;
        s_player.anim_timer = 0;
        s_shot_active = 0;
        s_hero_clip_frame = -1;
        s_latch_pressed = s_latch_released = 0;
        l_tracking_abort(keys);
        update_camera();
        return;
    }
    punch_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y, s_player.dir, !s_player.is_moving);   // combo de puñetazos: avanza el golpe, su ventana de encadenado y el golpe guardado
    if (punch_active()) {
        // Pegando se puede andar (mas lento): el clip del golpe se compone sobre el andar en draw_punch. El
        // andar sigue leyendo la cruceta mas abajo; aqui solo se corta el clip del disparo y la carga.
        s_rooted = 0;
        s_shot_active = 0;
        s_hero_clip_frame = -1;
    }
    shot_clip_step();
    // Gesto de Levantar: avanza y se corta con el pad, el dano o cualquier otra accion (Rayo, Glifo, golpe). Nunca bloquea controles.
    levgesto_tick((keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) != 0,
                  s_rooted || s_shot_active || punch_active() || glifo_busy(), g_player_state.hp);

#if STRESS_TEST && HW_SHADOWS
    // Stress build: hold L+R and press A to switch between hardware and software shadows.
    if ((keys & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (keys_down & KEY_A)) {
        g_hw_shadows_on = !g_hw_shadows_on;
    }
#endif
    // Debug god mode for headless walk scenarios: hold L+R and press B.
    if ((keys & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (keys_down & KEY_B)) {
        g_player_state.god_mode = !g_player_state.god_mode;
    }

    // Debug for headless scenarios: hold L+R and press X to kill the pack nearest to the player
    // (through enemy_hit, so death effects, the pack reward and the run end all run for real).
    if ((keys & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (keys_down & KEY_X)) {
        int best = -1, best_d2 = 0x7fffffff;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (g_enemy_ally[i] || !g_enemies[i].active || g_enemies[i].hp <= 0) continue;
            int dx = TO_INT(g_enemies[i].x - s_player.x), dy = TO_INT(g_enemies[i].y - s_player.y);
            int d2 = dx * dx + GROUND_DY2(dy);
            if (d2 < best_d2) { best_d2 = d2; best = i; }
        }
        if (best >= 0) {
            int pack = g_enemies[best].pack;
            for (int i = 0; i < MAX_ENEMIES; i++)
                if (g_enemies[i].active && g_enemies[i].hp > 0 && g_enemies[i].pack == pack && !g_enemy_ally[i])
                    enemy_hit(&g_enemies[i], 9999, 0, 0);
        }
    }

    // L: finishes the nearest reeling enemy (Exvoto or Cireneo) within reach (remate.h). Free in the demo ROM; in the test variants it
    // still cycles weapons when there is nothing to finish.
    int l_fresh_press = (keys_down & KEY_L) || ((keys & KEY_L) && !s_l_tracking && !s_l_consumed);
    if (l_fresh_press && !(keys & KEY_R) && remate_start(g_enemies, MAX_ENEMIES, s_player.x, s_player.y, s_player.dir)) {
        s_rooted = 0;
        levgesto_cancel();
        s_shot_active = 0;
        s_hero_clip_frame = -1;
        s_latch_pressed = s_latch_released = 0;
        s_l_tracking = 0;
        s_l_consumed = 1;      // the remate owns this press: no punch, no hold switch
        return;
    }
    // ARPG: L held past ARPG_L_HOLD_FRAMES is a hold (arpg_on_l_hold); L released before that is a tap = punch.
    // Level-based start: a press whose edge was missed (hitstop, skipped frames) still starts tracking while L is held.
    // Holding R with L (debug combos) never starts a hold and never punches.
    if (keys & KEY_L) {
        if (!s_l_tracking && !s_l_consumed && !(keys & KEY_R)) {
            s_l_tracking = 1;
            s_l_frames = 1;
#if ENCOUNTERS_PROTO
            // Todo toque de L pega al instante (flanco de pulsacion); si L sigue pulsada se abre ademas el radial.
            arpg_punch(g_enemies, MAX_ENEMIES);
#endif
        } else if (s_l_tracking && ++s_l_frames >= ARPG_L_HOLD_FRAMES) {
            s_l_tracking = 0;
            s_l_consumed = 1;
#if ENCOUNTERS_PROTO
            // L held: open the spell radial out of the HUD icon instead of toggling. Nothing to pick
            // with a single spell, so in that case the hold does nothing.
            if (radial_begin()) {
                weapons_cancel_aim();
                glifo_cancel_aim();
            }
#else
            arpg_on_l_hold();
#endif
        }
    } else {
        s_l_consumed = 0;
        // Tap: tracked press released before the threshold, or a press edge seen only on release.
#if ENCOUNTERS_PROTO
        // El golpe ya salio en la pulsacion; solo falta el flanco visto unicamente al soltar (pulsar y soltar en el mismo frame).
        const int l_tap = !s_l_tracking && (keys_down & KEY_L);
#else
        const int l_tap = s_l_tracking || (keys_down & KEY_L);
#endif
        s_l_tracking = 0;
        if (l_tap) {
            if (!(keys & KEY_R)) {
                if (remate_start(g_enemies, MAX_ENEMIES, s_player.x, s_player.y, s_player.dir)) {
                    levgesto_cancel();
                    s_rooted = 0;
                    s_shot_active = 0;
                    s_hero_clip_frame = -1;
                    s_latch_pressed = s_latch_released = 0;
                    return;
                }
                // Sin espera entre toques: un toque corto tras el hitstop se perdia contra ella, y el golpe
                // guardado (punch_try_chain) ya impide que un toque salte un golpe. Los flancos de L que caen
                // dentro del hitstop se conservan en s_keys_down_latch hasta el primer frame simulado.
                arpg_punch(g_enemies, MAX_ENEMIES);
            }
        }
    }
    // Playground ROM: R puts the parked dummies back (no-op in every other build).
    if (keys_down & KEY_R) sandbox_respawn();
    // Debug: SELECT cycles the upgrade design variant and g_fx_style.
    if (keys_down & KEY_SELECT) {
#if ENCOUNTERS_PROTO
        if (s_strip_mode && (s_run_started || camp_active())) arpg_map_toggle();   // overlay map on the upper screen
#else
        upgrades_cycle_design_variant();   // also advances g_fx_style
#endif
    }
    upgrades_debug_update();
#if !ENCOUNTERS_PROTO
    // DEBUG (playtest v0.4): X queues one level-up at once (DESIGN-ROGUELIKE.md 6.12.10). Not in the encounters run:
    // there an offer only comes from a broken relicario or a beaten boss, never from a key with no cause.
    if ((keys_down & KEY_X) && !g_player_state.is_dead) upgrades_queue_levelup();
#endif

    int pressed = s_latch_pressed;
    int released = s_latch_released;
    int touch_down = s_prev_touch_down;
    s_latch_pressed = 0;
    if (pressed && released) {
        // Tap shorter than the hitstop: deliver the press now and the release next frame.
        released = 0;
        touch_down = 1;
    } else {
        s_latch_released = 0;
    }

    // Spell radial open (L held): the stylus only picks an entry. The touch is consumed here and
    // never reaches the weapons or the Glifo, and a touch outside the entries does nothing.
    if (radial_is_open()) {
        if (pressed) {
            int pick = radial_touch(s_last_touch_x, s_last_touch_y);
            if (pick >= 0 && pick != (int)g_arpg.spell) {
                g_arpg.spell = (uint16_t)pick;
                weapons_cancel_aim();
                glifo_cancel_aim();
                sfx_play(SND_UI_CLICK, -1);
            }
        }
        touch_down = 0;
        pressed = 0;
        released = 0;
    }

    // Crouch state (see CROUCH_*): decided from where the hero stands before this frame's movement.
    if (touch_down || pressed || s_rooted || s_shot_active) {
        s_crouched = 0;                // the stylus (or the recovery of a shot) always keeps him standing
        s_crouch_timer = 0;
    } else {
        // Crouch only while the cross pushes toward the cover (DESIGN-ROGUELIKE.md 6.13.6): hugging it and walking along it stands.
        const int push_x = ((keys & KEY_RIGHT) ? 1 : 0) - ((keys & KEY_LEFT) ? 1 : 0);
        const int push_y = ((keys & KEY_DOWN) ? 1 : 0) - ((keys & KEY_UP) ? 1 : 0);
        const int want = (push_x != 0 || push_y != 0) &&
            low_cover_near(TO_INT(s_player.x), TO_INT(s_player.y), CROUCH_HUG_PX) &&
            low_cover_toward(TO_INT(s_player.x), TO_INT(s_player.y), CROUCH_HUG_PX, push_x, push_y);
        if (want == s_crouched) {
            s_crouch_timer = 0;
        } else if (++s_crouch_timer >= CROUCH_TRANSITION_FRAMES) {
            s_crouched = want;
            s_crouch_timer = 0;
        }
    }
    g_hero_crouched = s_crouched;
    const int cur_char = CHAR_HERO;
    fixed current_speed = g_characters[cur_char].speed * HERO_WALK_SPEED_MULT * g_mods.speed_pct / 100;
    if (s_crouched) current_speed = current_speed * CROUCH_SPEED_PCT / 100;
    // Paso de Procesion (DESIGN-ROGUELIKE.md 6.12.10): while charging the hero walks at 35 % of that speed. Via Crucis (ARPG, DESIGN.md 5)
    // is the same walk with the figure of its relic (30 % at Nv.4, +3 per level, can pass 100 %); with both, the higher one.
    const int procession_pct = procession_pct_now();
    const int procession = procession_pct > 0;
    s_procession_walk = procession;
    if (procession) current_speed = current_speed * procession_pct / 100;
    // Pegando andando el heroe avanza al PUNCH_WALK_SPEED_PCT %; la cadencia del andar se alarga en la misma
    // proporcion para que la zancada siga cuadrando con el avance y los pies no deslicen.
    if (punch_active()) current_speed = current_speed * PUNCH_WALK_PCT_V / 100;      // 0 = pies plantados
    int current_period = HERO_WALK_PERIOD(g_characters[s_crouched ? CHAR_HERO_CROUCH_WALK : cur_char].anim_period);
    if (punch_active() && PUNCH_WALK_PCT_V > 0)
        current_period = (current_period * 100 + PUNCH_WALK_PCT_V / 2) / PUNCH_WALK_PCT_V;

#if ENCOUNTERS_PROTO
    // Levantar (DESIGN.md 18): with the tome on, a stroke that starts on a reeling Exvoto or a puddle is Levantar's, whatever
    // the active spell: it raises (or fails for lack of mana) and never fires, marks or roots. Anywhere else the stylus does its usual.
    // The decision is taken only on the press, and before the hero moves: a stroke that starts on bare floor never raises what the
    // stylus later crosses, and a Levantar touch does not root him even for one frame.
    if (pressed) {
        int cast = 0;
        int lev_sx, lev_sy;
        weapons_shake_offset(&lev_sx, &lev_sy);
        const int lev_x = s_last_touch_x + s_cam_x + lev_sx, lev_y = s_last_touch_y + s_cam_y + lev_sy;   // what is on screen (the camera of the last frame)
        if (arpg_inv_has_spell(ARPG_SPELL_LEVANTAR)) {
            cast = allies_cast(&g_player_state, g_enemies, MAX_ENEMIES, lev_x, lev_y);   // chaining goes first: a reeling one or a puddle under the stylus
            if (cast == 0) {
                const int ally_slot = allies_slot_at(g_enemies, MAX_ENEMIES, lev_x, lev_y);   // only then: a touch inside the body of one's own ally the aura consumes
                if (ally_slot >= 0 && lev_auras_touch_ally(ally_slot)) cast = 3;   // Levantar's stroke, no blink
            }
        }
        if (cast == 1) levgesto_start(aim_dir_from_screen(lev_x - player_screen_x(s_player.x, s_player.y),
                                                          lev_y - (player_screen_y(s_player.x, s_player.y) - AIM_CHEST_H)));   // the chain took: the hero gestures towards the one touched (a new one restarts it)
        else levgesto_cancel();                         // any other press is another action
        s_lev_stroke = cast != 0;                       // 3 (no room / sprites) is still Levantar's stroke: no shot, no blink
        if (cast == 2) {   // a target but no mana: the reliquary blinks and a short "no" sounds
            s_mana_flash = MANA_FLASH_FRAMES;
            sfx_play(SND_CFX_GLASS_A, -1);
        }
    }
#endif

    // A press held through the post-shot cooldown starts the charge as soon as the weapon is
    // ready (weapons_input buffers it), so root the hero on that same frame too.
    if ((pressed || touch_down) && !glifo_is_spell() && !s_lev_stroke && weapons_can_start_aim(&g_player_state)) s_rooted = 1;

    int sdx = 0, sdy = 0; // screen-space input axes
    if (!s_rooted || procession) {
        if (keys & KEY_UP) sdy -= 1;
        if (keys & KEY_DOWN) sdy += 1;
        if (keys & KEY_LEFT) sdx -= 1;
        if (keys & KEY_RIGHT) sdx += 1;
    }

    int back_walk = 0;
    if (procession && (sdx != 0 || sdy != 0)) {      // dot of the movement with where the hero faces (screen axes)
        static const int8_t face[8][2] = { {0,1}, {-1,1}, {-1,0}, {-1,-1}, {0,-1}, {1,-1}, {1,0}, {1,1} };
        back_walk = sdx * face[s_player.dir][0] + sdy * face[s_player.dir][1] < 0;
    }
    if (sdx != 0 || sdy != 0) {
        // While the stylus aims, the character faces the target and strafes.
        if (!touch_down) {
            if (sdy > 0 && sdx == 0) s_player.dir = DIR_SOUTH;
            else if (sdy > 0 && sdx < 0) s_player.dir = DIR_SOUTHWEST;
            else if (sdy == 0 && sdx < 0) s_player.dir = DIR_WEST;
            else if (sdy < 0 && sdx < 0) s_player.dir = DIR_NORTHWEST;
            else if (sdy < 0 && sdx == 0) s_player.dir = DIR_NORTH;
            else if (sdy < 0 && sdx > 0) s_player.dir = DIR_NORTHEAST;
            else if (sdy == 0 && sdx > 0) s_player.dir = DIR_EAST;
            else s_player.dir = DIR_SOUTHEAST;
        }

        fixed vx = sdx * current_speed;
        fixed vy = sdy * current_speed;
        if (sdx != 0 && sdy != 0) { // normalise diagonals on the ground plane
            vx = (vx * 181) >> 8;
            vy = (vy * 181) >> 8;
        }
        vy >>= GROUND_Y_SHIFT; // equal ground speed on both axes under 2:1

        int moved = 0;
        fixed next_x = s_player.x, next_y = s_player.y;
        if (sweep_position(&next_x, &next_y, vx, vy)) {
            moved = next_x != s_player.x || next_y != s_player.y;
        } else {
            next_x = s_player.x;
            next_y = s_player.y;
            if (sweep_position(&next_x, &next_y, vx, 0)) {
                moved = next_x != s_player.x;
            } else {
                next_x = s_player.x;
                next_y = s_player.y;
                if (sweep_position(&next_x, &next_y, 0, vy))
                    moved = next_y != s_player.y;
            }
        }
        if (moved) {
            s_player.x = next_x;
            s_player.y = next_y;
        }
        s_player.is_moving = moved;
        if (!moved) s_blocked_moves++;
        if (moved) {
            s_shot_active = 0;      // walking during the recovery cuts the shot clip
            // The timer is in 1/256 ticks on the run and the procession walk and in whole ticks on the crouched one: changing mode restarts the cycle.
            // The procession formula is for the clips that were measured with it (the charge-walk clip, the crouched walk); with the plain hero (CHAR_HERO = the run)
            // the cadence follows the advance whatever slowed it (charging, punching, a speed modifier).
            const int proc_clip = procession && (s_crouched || ((g_chars_loaded >> CG_HERO_CARGADO) & 1u));
            const int fine = procession || !s_crouched;
            if (fine != s_walk_timer_mode) s_player.anim_timer = 0;
            s_walk_timer_mode = fine;
            if (procession && !proc_clip) {
                const fixed full_speed = g_characters[cur_char].speed * HERO_WALK_SPEED_MULT;
                if (s_player.frame == 0) s_player.frame = 1;
                s_player.anim_timer += (256 * current_speed + full_speed / 2) / full_speed;
                while (s_player.anim_timer >= HERO_RUN_STEP_256) {
                    s_player.anim_timer -= HERO_RUN_STEP_256;
                    s_player.frame = back_walk ? hero_run_prev(s_player.frame) : hero_run_next(s_player.frame);
                }
            } else if (proc_clip) {
                // Charging on the move: the walk cycle plays at the pace of the advance so the planted foot stays put. The timer counts
                // in 1/256 ticks and gains 256 * pct / WALK_STRIDE_PCT per frame: the sheet's stance foot travels WALK_STRIDE_PCT % of
                // what the hero advances per frame step (measured on the sprite), so the cadence is that fraction of the speed.
                s_player.anim_timer += (256 * procession_pct * HERO_WALK_SPEED_MULT + WALK_STRIDE_PCT / 2) / WALK_STRIDE_PCT;
                while (s_player.anim_timer >= current_period * 256) {
                    s_player.anim_timer -= current_period * 256;
                    // Moving away from where the stylus points: the cycle runs backwards. Sideways (dot 0) runs forwards.
                    s_player.frame = back_walk ? (s_player.frame + PLAYER_NUM_FRAMES - 1) % PLAYER_NUM_FRAMES
                                               : (s_player.frame + 1) % PLAYER_NUM_FRAMES;
                }
            } else if (!s_crouched) {
                // The run: the cycle plays at the pace of the advance so the stance foot stays put. Frame 0 is the standing pose: the first step leaves it at once.
                if (s_player.frame == 0) s_player.frame = 1;
                const fixed full_speed = g_characters[cur_char].speed * HERO_WALK_SPEED_MULT;
                s_player.anim_timer += (256 * current_speed + full_speed / 2) / full_speed;
                while (s_player.anim_timer >= HERO_RUN_STEP_256) {
                    s_player.anim_timer -= HERO_RUN_STEP_256;
                    s_player.frame = hero_run_next(s_player.frame);
                }
            } else {
                s_player.anim_timer++;
                if (s_player.anim_timer >= current_period) {
                    s_player.anim_timer = 0;
                    s_player.frame = (s_player.frame + 1) % PLAYER_NUM_FRAMES;
                }
            }
        } else {
            s_player.frame = 0;
            s_player.anim_timer = 0;
        }
    } else {
        s_player.is_moving = 0;
        s_player.frame = 0;
        s_player.anim_timer = 0;
    }

    // Párroco tier shove (v3): while a shove lasts, the hero is pushed along the blow, sliding on collisions.
    fixed push_vx, push_vy;
    if (player_push_step(&push_vx, &push_vy)) {
        fixed px2 = s_player.x, py2 = s_player.y;
        if (!sweep_position(&px2, &py2, push_vx, push_vy)) {
            px2 = s_player.x; py2 = s_player.y;
            if (!sweep_position(&px2, &py2, push_vx, 0)) {
                px2 = s_player.x; py2 = s_player.y;
                if (!sweep_position(&px2, &py2, 0, push_vy)) { px2 = s_player.x; py2 = s_player.y; }
            }
        }
        s_player.x = px2;
        s_player.y = py2;
    }

    s_player.char_id = hero_char_id();
    if (s_crouched && !s_player.is_moving) s_player.frame = CROUCH_REST_FRAME;

    if (!update_camera_group()) update_camera_lookahead(sdy, s_player.is_moving);
    update_camera();

    // Stylus: aim and fire. The character turns towards the touched point first so the
    // muzzle used for the shot belongs to the direction it is facing.
    WeaponInput in;
    in.touch_down = touch_down;
    in.touch_pressed = pressed;
    in.touch_released = released;
    // The frame on screen is drawn shifted by the shake: map the touch onto what is shown.
    int shake_x, shake_y;
    weapons_shake_offset(&shake_x, &shake_y);
    in.touch_x = s_last_touch_x + s_cam_x + shake_x;
    in.touch_y = s_last_touch_y + s_cam_y + shake_y;
    in.player_x = s_player.x;
    in.player_y = s_player.y;
    if (touch_down) {
        const int adx = in.touch_x - player_screen_x(s_player.x, s_player.y);
        const int ady = in.touch_y - (player_screen_y(s_player.x, s_player.y) - AIM_CHEST_H);
        s_player.dir = procession ? aim_dir_sticky(adx, ady, s_player.dir) : aim_dir_from_screen(adx, ady);   // charging on the move: the hero turns with the stylus
    }
    // Releasing the stylus cuts the hero clip at once: an unfinished charge and the post-shot
    // recovery both return to the walk / rest pose immediately, never waiting for the clip.
    if (!touch_down) s_shot_active = 0;
    s_hero_clip_frame = hero_clip_frame();
    player_muzzle(&in.muzzle_x, &in.muzzle_y, &in.muzzle_h);

#if ENCOUNTERS_PROTO
    if (!touch_down) s_lev_stroke = 0;   // (the press itself was decided before the hero moved)
#endif
    int result;
#if ENCOUNTERS_PROTO
    if (s_lev_stroke) {
        result = 0;
    } else if (g_arpg.spell == 1 && arpg_inv_has_spell(ARPG_SPELL_GLIFO)) {
        // Glifo (DESIGN.md 4): the stylus marks the target and the release casts it; the hero never stands still for it.
        glifo_input(&g_player_state, touch_down, pressed, in.touch_x, in.touch_y, s_player.x, s_player.y, s_player.dir);
        result = 0;
    } else
#endif
    result = weapons_input(&g_player_state, &in, g_enemies, MAX_ENEMIES);
    s_rooted = (result & WEAPON_RESULT_ROOTED) != 0;
    s_procession_walk = procession_pct_now() > 0;
    s_player.char_id = hero_char_id();       // the charge may have started or ended in this input
    // Recompute after the input so a release or a body-radius cancel drops the charge pose on
    // this same frame instead of leaving the previous one on screen for one more frame.
    if (!(result & WEAPON_RESULT_FIRED)) {
        s_hero_clip_frame = hero_clip_frame();
    }
    if ((result & WEAPON_RESULT_FIRED) && g_player_state.current_weapon == WEAPON_SNIPER) {
        // The shot: the recovery plays the clip from f0 (arms crossed) to f7 (collapsed).
        s_shot_active = 1;
        s_shot_frame = 0;
        s_shot_sub = 0;
        s_hero_clip_frame = 0;
    }
    if (result & WEAPON_RESULT_FIRED) {
        // Recoil: a short kick opposite to the shot.
        fixed dir_x, dir_y;
        weapons_last_shot_dir(&dir_x, &dir_y);
        const WeaponTuning *tuning = &g_weapon_tuning[g_player_state.current_weapon];
        fixed recoil = tuning->recoil * g_mods.recoil_pct / 100;
        fixed kx = s_player.x - ((dir_x * recoil) >> 8);
        fixed ky = s_player.y - ((dir_y * recoil) >> 8);
        if (position_is_free(kx, ky)) {
            s_player.x = kx;
            s_player.y = ky;
        }
    }
}

// Death restarts the current arena at once: full health, the wave respawned.
static void arena_restart(void) {
    levgesto_cancel();
    int god = g_player_state.god_mode;
    int spawn_x = g_arena->player_x, spawn_y = g_arena->player_y, spawn_dir = DIR_SOUTH;
    if (s_strip_mode) {
#if ENCOUNTERS_PROTO
        // A run starts in the room of the last altar touched (Nave 1 without one); every room is always the same.
        enc_room_select(enc_room_entry(), g_enc_entry_from);
        uint32_t seed = enc_room_seed(enc_room_current());
#else
        uint32_t seed = s_frame_index ^ (uint32_t)cpuGetTiming() ^ (uint32_t)strip_shift_total_px();
#endif
        strip_start(seed);
#if ENCOUNTERS_PROTO
        spawn_x = g_arena->player_x; spawn_y = g_arena->player_y;
        enc_room_arrival(&spawn_x, &spawn_y, &spawn_dir);
#endif
        horde_init(seed ^ 0x684f5244u);
        pickups_init(seed ^ 0x5049434bu);
        enemy_puddles_init();
        apply_arena_palette();
        init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
        init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
        s_top_map_ready = 0;
        s_bot_map_ready = 0;
        nav_refresh_begin(spawn_x, spawn_y);
    }
    s_player.x = TO_FIXED(spawn_x);
    s_player.y = TO_FIXED(spawn_y);
    if (s_strip_mode) {
        s_death_screen_frames = 0;
        s_death_restart_armed = 0;
        s_death_prev_touch_down = 0;
    }
    s_player.dir = spawn_dir;
    s_player.frame = 0;
    s_player.is_moving = 0;
    s_player.anim_timer = 0;
    mods_reset();                    // a new run: modifiers are lost (DESIGN.md 5)
    upgrades_reset((uint32_t)cpuGetTiming() ^ s_frame_index ^ 0x55504752u);   // xp, level, Dones and relics too
#if ENCOUNTERS_PROTO
    arpg_inv_apply();               // inventory stat lines and mechanics of the equipped relics (DESIGN.md 3)
#endif
    player_state_init(&g_player_state);
    g_player_state.god_mode = god;
    weapons_init();
    glifo_reset();
    cfx_reset();
    allies_reset();
    chains_reset();
    nav_set_goal(spawn_x, spawn_y);
    if (!s_strip_mode) nav_rebuild_now();
    s_rooted = 0;
    s_crouched = 0;
    s_crouch_timer = 0;
    g_hero_crouched = 0;
    s_player.char_id = CHAR_HERO;
    s_latch_pressed = 0;
    s_latch_released = 0;
    s_keys_down_latch = 0;
    camera_init();                   // the fade-in shows the new arena before the player moves
    g_hitstop_frames = 0;
    memset(s_death_chunks, 0, sizeof(s_death_chunks));
    exvoto_melt_reset();
    remate_reset();
    punch_reset();
#if ARPG_BOXEO
    boxeo_reset();
#endif
#if ARPG_EXVOTO_TEST
    exvoto_test_reset();
#endif
#if ARPG_OJO_TEST
    ojo_test_reset();
#endif
#if ARPG_REMATE_TEST
    remate_test_reset();
#endif
#if SOUND_TEST
    sound_test_reset();
#endif
#if MINIROM
    minirom_on_restart();
#endif
    radial_close();
    s_pending_head = s_pending_count = 0;
    if (s_strip_mode) memset(g_enemies, 0, sizeof(g_enemies));
    else encounters_spawn(&g_encounter_mgr, g_enemies, MAX_ENEMIES);
}

// Switches to another arena: its palette, floor tiles and navigation field, then starts it.
static void arena_enter(int index) {
    arena_select(index);
    g_encounter_mgr.arena = ((index % g_num_arenas) + g_num_arenas) % g_num_arenas;
    apply_arena_palette();
    init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
    init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
    s_top_map_ready = 0;
    s_bot_map_ready = 0;
    nav_init();
    arena_restart();
}

// Fade to black, load the next arena at full black, fade back in (the simulation is frozen).
enum { TRANSITION_NONE = 0, TRANSITION_OUT, TRANSITION_IN };
#define FADE_STEP 2                     // brightness levels per frame (16 = black): 8 frames each way
static int s_transition = TRANSITION_NONE;
static int s_fade_level = 0;

#if ENCOUNTERS_PROTO
// Room crossing (salas ARPG): fade to black, load the room the door leads to (room_reload_light), fade back in.
static int s_room_dest = -1;

// Light reload (no run reset): builds the destination room, which enc_room_select() already chose, and lands the hero on its
// arrival point. Life, mana, xp, level and inventory are untouched (arena_restart is the "new run" and resets them).
static void room_reload_light(void) {
    levgesto_cancel();
    uint32_t seed = enc_room_seed(enc_room_current());
    strip_start(seed);
    horde_init(seed ^ 0x684f5244u);
    pickups_init(seed ^ 0x5049434bu);
    enemy_puddles_init();
    apply_arena_palette();
    init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
    init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
    s_top_map_ready = 0;
    s_bot_map_ready = 0;
    int x = g_arena->player_x, y = g_arena->player_y, dir = DIR_NORTH;
    enc_room_arrival(&x, &y, &dir);
    s_player.x = TO_FIXED(x);
    s_player.y = TO_FIXED(y);
    s_player.dir = dir;
    s_player.frame = 0;
    s_player.is_moving = 0;
    s_player.anim_timer = 0;
    weapons_cancel_aim();
    weapons_absol_clear();
    glifo_reset();
    cfx_reset();
    allies_reset();
    chains_reset();
    s_rooted = 0;
    s_crouched = 0;
    s_crouch_timer = 0;
    g_hero_crouched = 0;
    s_latch_pressed = 0;
    s_latch_released = 0;
    s_keys_down_latch = 0;
    nav_set_goal(x, y);
    nav_refresh_begin(x, y);      // the walkable grid is read from the new spot
    camera_init();
    g_hitstop_frames = 0;
    memset(s_death_chunks, 0, sizeof(s_death_chunks));
    exvoto_melt_reset();
    remate_reset();
    punch_reset();
    radial_close();
    s_pending_head = s_pending_count = 0;
    memset(g_enemies, 0, sizeof(g_enemies));
}

static void run_to_camp(void);

static void room_transition_update(void) {
    if (s_transition == TRANSITION_NONE) {
        int k;
        if (enc_room_take_exit(&k)) {
            s_room_dest = k;
            s_transition = TRANSITION_OUT;
            s_fade_level = 0;
        }
        return;
    }
    if (s_transition == TRANSITION_OUT) {
        s_fade_level += FADE_STEP;
        if (s_fade_level >= 16) {
            s_fade_level = 16;
            setBrightness(3, -16);                 // fully black before the teleport
            if (s_room_dest == ARPG_EXIT_TO_CAMP) {     // walked out of the Nave 1 to the camp: the objects are delivered
                s_room_dest = -1;
                arpg_log_room(-1);                  // DELIVER is logged from the camp (sala=-1)
                arpg_campaign_arrive_on_foot();
                arpg_log_event(CLOG_CAMP_IN, "pie");
                run_to_camp();
                return;
            }
            if (s_room_dest >= 0) {
                enc_room_select(s_room_dest, enc_room_current());
                room_reload_light();
            }
            s_room_dest = -1;
            s_transition = TRANSITION_IN;
        }
    } else {
        s_fade_level -= FADE_STEP;
        if (s_fade_level <= 0) {
            s_fade_level = 0;
            s_transition = TRANSITION_NONE;
        }
    }
    setBrightness(3, -s_fade_level);
}
#endif

static void transition_update(void) {
#if ENCOUNTERS_PROTO
    if (s_strip_mode) { room_transition_update(); return; }
#endif
    if (s_strip_mode) return;
    if (s_transition == TRANSITION_NONE) {
        if (g_encounter_mgr.advance) s_transition = TRANSITION_OUT;
        return;
    }
    if (s_transition == TRANSITION_OUT) {
        s_fade_level += FADE_STEP;
        if (s_fade_level >= 16) {
            s_fade_level = 16;
            setBrightness(3, -16);           // fully black before the palette and tiles change
            arena_enter(encounters_next_arena(&g_encounter_mgr));
            s_transition = TRANSITION_IN;
        }
    } else {
        s_fade_level -= FADE_STEP;
        if (s_fade_level <= 0) {
            s_fade_level = 0;
            s_transition = TRANSITION_NONE;
        }
    }
    setBrightness(3, -s_fade_level);
}

volatile PerfStats g_perf = {
    .magic = 0x50455246,
    .frame_index = 0,
    .cpu_ticks = 0,
    .cpu_budget = 560190, // 33513982 Hz / 59.8261 Hz
    .cpu_percent = 0,
    .vcount_done = 0,
    .vblanks_elapsed = 1,
    .fps = 60,
    .logic_ticks = 0,
    .top_render_ticks = 0,
    .bot_render_ticks = 0,
    .present_ticks = 0,
    .show_hud = (PLAYGROUND && !REMATE_SANDBOX) || STRESS_TEST, // the playground ROM shows the weapon / style label; the remate sandbox looks like the game
    .dirty_leaks = 0
};

static volatile uint32_t s_vblank_count = 0;
#if ARPG_BOT
#define BOT_FAST() (g_arpg_bot_debug.fast)     // the bot's fast mode skips the drawing of the scene (emulation runs faster)
#else
#define BOT_FAST() 0
#endif

static void on_vblank_irq(void) {
    s_vblank_count++;
}

#if ENCOUNTERS_PROTO
// The camp is its own playable room (camp.c): one screen wide and two tall, shown whole across both
// screens. Entering it swaps g_arena to the camp, places the hero by the bonfire and stops the run.
static void enter_camp_scene(void) {
#if ENCOUNTERS_PROTO
    enc_huida_cancel();             // whatever brings the hero to the camp (death, retreat, end of the demo, new game, continue) ends the Huida de Terror
#endif
    camp_set_active(1);
    g_arena = camp_arena();
    apply_arena_palette();
    camp_floor_light_reset();
    init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
    init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
    s_top_map_ready = 0;
    s_bot_map_ready = 0;
    s_run_started = 0;
    swiWaitForVBlank();
    setBrightness(3, 0);
    // Wipe both actor pages (run HUD, effects) and start fresh in the camp.
    {
        uint32_t zero = 0;
        swiFastCopy(&zero, bot_page_ptr(8), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
        swiFastCopy(&zero, bot_page_ptr(24), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
        swiFastCopy(&zero, s_top_page, COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
        memset(s_dirty, 0, sizeof(s_dirty));
        memset(s_dirty_top, 0, sizeof(s_dirty_top));
    }
    s_player.x = TO_FIXED(CAMP_START_X);
    s_player.y = TO_FIXED(CAMP_START_Y);
    s_player.dir = DIR_NORTH;
    s_player.frame = 0;
    s_player.is_moving = 0;
    s_player.anim_timer = 0;
    s_player.char_id = CHAR_HERO;
    camp_hero_reset();
    g_player_state.is_dead = 0;
    g_player_state.invuln_timer = 0;
    weapons_cancel_aim();
    weapons_absol_clear();
    glifo_reset();
    cfx_reset();
    remate_reset();
    punch_reset();
    radial_close();
    memset(g_enemies, 0, sizeof(g_enemies));
    allies_reset();
    chains_reset();
    levgesto_cancel();
    memset(s_death_chunks, 0, sizeof(s_death_chunks));
    exvoto_melt_reset();
    s_rooted = 0;
    s_crouched = 0;
    g_hero_crouched = 0;
    s_transition = TRANSITION_NONE;
    s_fade_level = 0;
    // Fixed camera: top screen shows rows 0..192, bottom 192..384 (the whole room).
    s_cam_x = 0;
    s_cam_y = CAMP_CAM_Y;
    s_keys_down_latch = 0;
    touch_track(0, 0, 0);
    update_screen_hardware_bg(1, s_top_map_ptr, s_cam_x, s_cam_y - SCREEN_H);
    update_screen_hardware_bg(0, s_bot_map_ptr, s_cam_x, s_cam_y);
}

// Leaves the camp for the cathedral: restore the strip arena and start the run.
static void leave_camp_to_dungeon(void) {
    camp_set_active(0);
    camp_hero_release();
    camp_unload_gfx();
    g_arena = strip_arena();
    arpg_log_event(CLOG_CAMP_OUT, 0);
    arpg_campaign_descent_begin();      // remembers the bag (what is lost on death) and repopulates the cathedral
    arpg_progress_save();
    s_run_started = 1;
    arena_restart();
    sfx_start_bgm();
    s_keys_down_latch = 0;
    touch_track(0, 0, 0);
}

// Leaves the dungeon for the camp (death or pause menu): saves the progress, stops the run.
static void run_to_camp(void) {
    arpg_log_room(-1);
    pickups_bank_relics();
    arpg_progress_save();
    sfx_stop_bgm();
    enter_camp_scene();
}

// Death (campaign): the xp stays, the carried object and half of the loot of this descent are lost, the cathedral refills.
__attribute__((unused)) static void run_to_camp_after_death(void) {   // unused in a mini ROM
    const int floor_extra = pickups_bank_relics_death();    // what lay on the floor enters the bag first, so it counts as loot of this descent
    arpg_campaign_on_death(floor_extra);
    arpg_log_room(-1);
    arpg_log_event(CLOG_CAMP_IN, "muerte");
    run_to_camp();
}

// Retreat from the pause menu: everything is kept except the carried object.
static void run_to_camp_retreat(void) {
    arpg_campaign_on_retreat();
    arpg_log_room(-1);
    arpg_log_event(CLOG_CAMP_IN, "retirada");
    run_to_camp();
}

// End of the demo (DESIGN.md 7): the full-screen card after the Cripta boss falls for the first time, then the camp.
__attribute__((unused)) static void end_demo_card_then_camp(void) {   // unused in a mini ROM
#if HW_SHADOWS
    hwshadow_regs_off();
#endif
    REG_BLDCNT = 0;
    REG_BLDY = 0;
    REG_BLDCNT_SUB = 0;
    REG_BLDY_SUB = 0;
    bgHide(s_top_hw_bg);
    bgHide(s_bot_hw_bg);
    oamDisable(&oamMain);
    oamDisable(&oamSub);
    intro_end_demo_run(s_top_page, bot_page_ptr(8), bot_page_ptr(24), &s_bot_active_page, present_vblank_begin);
    bgShow(s_top_hw_bg);
    bgShow(s_bot_hw_bg);
#if HW_SHADOWS || (defined(GODRAYS_PROTO) && GODRAYS_PROTO)
    oamEnable(&oamMain);
    oamEnable(&oamSub);
#endif
    s_top_map_ready = 0;
    s_bot_map_ready = 0;
    memset(s_dirty, 0, sizeof(s_dirty));
    memset(s_dirty_top, 0, sizeof(s_dirty_top));
    arpg_log_room(-1);
    arpg_campaign_arrive_on_foot();     // the Abanderado's standard is delivered with the demo; boss_tier goes to 0 (delivered counts now)
    arpg_log_event(CLOG_CAMP_IN, "demo");
    run_to_camp();
    s_keys_down_latch = 0;
    touch_track(0, 0, 0);
}
#endif

#if LASER_LOOK_TEST
static int s_laser_name_frames = 240;   // the first name (Saeta) shows at boot
static void draw_laser_name(uint16_t *buffer) {
    static const char *const names[4] = { "", "SAETA", "GRIETA", "GLORIA" };
    if (s_laser_name_frames <= 0 || g_laser_look < 1 || g_laser_look > 3) return;
    const char *n = names[g_laser_look];
    hud_text(buffer, (SCREEN_W - hud_text_width(n)) / 2, 24, n, RGB15(31, 27, 14) | BIT(15));
}
#endif

#if ARPG_LAB
#define LAB_PAUSED() lab_tuning_is_open()
#else
#define LAB_PAUSED() 0
#endif

int main(void) {
#if ARPG_LAB
    lab_tuning_init();
#endif
    arpg_progress_reset();      // once per boot: the banked xp survives every restart (arena_restart never touches g_arpg)
    irqSet(IRQ_VBLANK, on_vblank_irq);
    irqEnable(IRQ_VBLANK);
    cpuStartTiming(0);

    lcdMainOnBottom();

    // Main engine: streamed FBX 8bpp floor in D, dynamic 16bpp actors in A.
    videoSetMode(MODE_5_2D);
    vramSetBankD(VRAM_D_MAIN_BG_0x06000000);
    vramSetBankA(VRAM_A_MAIN_BG_0x06020000);
    vramSetBankB(VRAM_B_MAIN_BG_0x06060000);

    // Load Background Palette to Main and Sub engines
    // First run: the DS real-time clock varies between boots (the frame counter and the
    // timer right after cpuStartTiming do not), so the first map is not always the same.
#if !ENCOUNTERS_PROTO
    room_art_prepare((1u << CG_COUNT) - 1u, 0);   // no rooms in this variant: every enemy group fits the pool at once
#endif
    if (s_strip_mode) {
        uint32_t seed = (uint32_t)time(NULL) * 0x9e3779b9u ^ (uint32_t)cpuGetTiming();
#if CATHEDRAL_PLAYGROUND
        seed = 0xC0DE1234u; // stable review layout for repeatable prop collision/occlusion checks
#endif
#if ENCOUNTERS_PROTO
        seed = 0xE1C0DE01u; // stable act: the same plants every boot (a death restarts with a new seed)
#endif
        strip_start(seed);
    } else arena_select(0);
    apply_arena_palette();

    // BG1 map lives at 0x06000000; 1024 streamed tile slots start at +64 KiB.
    int bot_hw_bg = bgInit(1, BgType_Text8bpp, BgSize_T_512x256, 0, 4);
    bgSetPriority(bot_hw_bg, 3); // Lowest priority (drawn behind entities)
    s_bot_hw_bg = bot_hw_bg;
    bgShow(bot_hw_bg);
    BG_PALETTE[0] = RGB15(0, 0, 0);
    s_bot_map_ptr = bgGetMapPtr(bot_hw_bg);
    s_bot_bg_tiles_vram = (uint8_t *)bgGetGfxPtr(bot_hw_bg);

    // Initialize Main BG2 (16-bit Bitmap for Entities & dynamic shadows at mapBase 8 = 0x06020000)
    {
        uint32_t zero = 0;
        swiFastCopy(&zero, bot_page_ptr(8), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
        swiFastCopy(&zero, bot_page_ptr(24), COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
    }
    s_bot_bg = bgInit(2, BgType_Bmp16, BgSize_B16_256x256, 8, 0);
    bgSetPriority(s_bot_bg, 0); // High priority (drawn on top of BG1)

    // Sub engine: same layers as the main one (floor tiles + a 16 bpp actor bitmap), so both
    // screens draw the same things. Bank C (128 KiB): tile slots 0-28 KiB, floor map 28-32 KiB,
    // actor page 32-128 KiB (256x192 at 16 bpp = 96 KiB).
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000); // 128 KB for the upper floor tiles and map

    int top_hw_bg = bgInitSub(0, BgType_Text8bpp, BgSize_T_512x256, 14, 0);
    s_top_hw_bg = top_hw_bg;
    bgSetPriority(top_hw_bg, 1);
    bgShow(top_hw_bg);
    s_top_map_ptr = bgGetMapPtr(top_hw_bg);
    s_top_bg_tiles_vram = (uint8_t *)bgGetGfxPtr(top_hw_bg);

    int top_bmp_bg = bgInitSub(2, BgType_Bmp16, BgSize_B16_256x256, 2, 0);
    bgSetPriority(top_bmp_bg, 0);
    s_top_page = (uint16_t *)bgGetGfxPtr(top_bmp_bg);
    {
        uint32_t zero = 0;
        swiFastCopy(&zero, s_top_page, COPY_MODE_FILL | (SCREEN_W * SCREEN_H * 2 / 4));
    }

#if defined(GODRAYS_PROTO) && GODRAYS_PROTO
    godrays_init();
#endif
#if HW_SHADOWS
    hwshadow_init();
#endif

    init_char_sprite_data();
    exvoto_melt_reset();
    remate_reset();
    punch_reset();
    sfx_init();
    CRASH_INIT();
    PP_INIT();
    PP_NOTE("boot nitro=%d", room_pool_fs_ready());
    enemy_set_death_hook(on_enemy_death);
    enemy_ai_set_strip_mode(s_strip_mode && !ENCOUNTERS_PROTO);
    nav_init();
    nav_set_goal(g_arena->player_x, g_arena->player_y);
    nav_rebuild_now();                  // at boot a full search costs nothing visible
    player_init();
#if COBERTURA_PRUEBA
    cobertura_test_start();
#endif
#if STRESS_TEST
    g_player_state.god_mode = 1;      // measurement build: the horde cannot kill the player
#endif
    if (s_strip_mode) {
        uint32_t seed = (uint32_t)time(NULL) ^ (uint32_t)cpuGetTiming() ^ 0xa5a5a5a5u;
        horde_init(seed ^ 0x684f5244u);
        pickups_init(seed ^ 0x5049434bu);
        enemy_puddles_init();
    }

    // Initialise camera position to match player spawn
    camera_init();

    init_bg_tile_cache(&s_top_bg_tile_cache, TOP_TILE_CACHE_CAPACITY, s_top_bg_tiles_vram);
    init_bg_tile_cache(&s_bot_bg_tile_cache, BG_TILE_CACHE_CAPACITY, s_bot_bg_tiles_vram);
    update_screen_hardware_bg(1, s_top_map_ptr, s_cam_x, s_cam_y - SCREEN_H);

#if !(SANDBOX || STRESS_TEST || SKIP_TITLE)
    menu_open_title();
    sfx_stop_bgm();
#else
    s_run_started = 1;
#if MINIROM
    // Mini ROM: straight into the room of the JSON (normal load, light and arrival; no camp, title or map).
    if (!minirom_boot()) {
        hud_text(s_top_page, 8, 8, "MINIROM: la sala del JSON no existe", 0xFFFF);
        while (1) swiWaitForVBlank();
    }
#if MINIROM_CAMP
    if (minirom_camp_start()) {         // the campaign ROM: into the camp, with the panel M1..M6 to pick the progress
        enter_camp_scene();
        camp_minirom_selector_open();
    } else
#endif
    {
        arena_restart();
    }
    minirom_boot_done();
#elif ENCOUNTERS_PROTO
    arena_restart();    // lab / test ROMs (SKIP_TITLE without a mini ROM): straight into the run, as before the camp existed (never in the shipping ROM: it keeps the title)
#endif
#endif

    render_screen(s_top_page, s_dirty_top, s_cam_x, s_cam_y - SCREEN_H, 1, NULL, NULL, NULL);
    render_screen(bot_page_ptr(s_bot_active_page), s_dirty[s_bot_active_page == 24], s_cam_x, s_cam_y, 0, NULL, NULL, NULL);
    if (s_run_started) draw_run_hud(bot_page_ptr(s_bot_active_page));
#if LASER_LOOK_TEST
    draw_laser_name(bot_page_ptr(s_bot_active_page));
#endif
    if (menu_is_open()) menu_render_bottom(bot_page_ptr(s_bot_active_page));
    if (g_perf.show_hud != 0) draw_fps_hud(bot_page_ptr(s_bot_active_page));
    update_screen_hardware_bg(0, s_bot_map_ptr, s_cam_x, s_cam_y);

    while (1) {
#if ENCOUNTERS_PROTO
        if (g_enc_debug.restart) {              // scenarios: a new act (the plant of the first encounter may be forced)
            g_enc_debug.restart = 0;
            arena_restart();
        }
#endif
#if MINIROM
        minirom_tick();
#endif
        uint32_t frame_start_ticks = cpuGetTiming();
        uint32_t start_vblank = s_vblank_count;
        arpg_log_frame(s_vblank_count);
        s_frame_index++;

        scanKeys();
        uint32_t keys_held = keysHeld();
        uint32_t keys_down = keysDown();
        touchPosition touch;
        touchRead(&touch);
#if MINIROM
        if (minirom_level_chord(keys_down, keys_held)) {      // SELECT + L/R change the hero level: the game does not see L/R then
            keys_down &= ~(uint32_t)(KEY_L | KEY_R);
            keys_held &= ~(uint32_t)(KEY_L | KEY_R);
        }
        if (minirom_owns_select()) keys_down &= ~(uint32_t)KEY_SELECT;      // and the map does not open on SELECT
#endif
#if LASER_LOOK_TEST
        // Variant rayos-test: SELECT cycles the three laser shots (Saeta, Grieta, Gloria) and shows the name for ~1.5 s.
        if (keys_down & KEY_SELECT) {
            g_laser_look = g_laser_look >= 3 ? 1 : (uint8_t)(g_laser_look + 1);
            s_laser_name_frames = 90;
            keys_down &= ~(uint32_t)KEY_SELECT;
        }
        if (s_laser_name_frames > 0) s_laser_name_frames--;
#endif
#if ARPG_LAB
        // Lab build: SELECT opens the tuning menu; while it is open the game neither simulates nor sees the keys.
        if (lab_tuning_update(keys_down, keys_held)) {
            keys_down = 0;
            keys_held = 0;
        }
        g_player_state.god_mode = g_lab_god;
#endif
#if ENC_BOT
        {
            // Autopilot of the variant "encuentros-bot": what the buttons and the stylus would say is replaced here.
            EncBotView bv;
            bv.hx = TO_INT(s_player.x);
            bv.hy = TO_INT(s_player.y);
            bv.cam_x = s_cam_x;
            bv.cam_y = s_cam_y;
            fixed bmx, bmy;
            int bmh;
            player_muzzle(&bmx, &bmy, &bmh);
            bv.muzzle_x = TO_INT(bmx);
            bv.muzzle_y = TO_INT(bmy);
            bv.muzzle_h = bmh;
            weapons_shake_offset(&bv.shake_x, &bv.shake_y);
            EncBotInput bi;
            enc_bot_step(&bv, g_enemies, MAX_ENEMIES, &bi);
            keys_held = bi.keys | (bi.touch_down ? KEY_TOUCH : 0);
            keys_down = 0;
            touch.px = (uint16_t)bi.touch_x;
            touch.py = (uint16_t)bi.touch_y;
        }
#endif
#if ARPG_BOT
        {
            // Autopilot of the variant "arpg-bot": what the buttons and the stylus would say is replaced here.
            ArpgBotView bv;
            bv.hx = TO_INT(s_player.x);
            bv.hy = TO_INT(s_player.y);
            bv.cam_x = s_cam_x;
            bv.cam_y = s_cam_y;
            fixed bmx, bmy;
            int bmh;
            player_muzzle(&bmx, &bmy, &bmh);
            bv.muzzle_x = TO_INT(bmx);
            bv.muzzle_y = TO_INT(bmy);
            bv.muzzle_h = bmh;
            weapons_shake_offset(&bv.shake_x, &bv.shake_y);
            ArpgBotInput bi;
            arpg_bot_step(&bv, g_enemies, MAX_ENEMIES, &bi);
            static uint32_t s_bot_prev_keys = 0;
            keys_held = bi.keys | (bi.touch_down ? KEY_TOUCH : 0);
            keys_down = keys_held & ~s_bot_prev_keys;      // edges like the console: they survive a hitstop through the latch
            s_bot_prev_keys = keys_held;
            touch.px = (uint16_t)bi.touch_x;
            touch.py = (uint16_t)bi.touch_y;
        }
#endif
#if ENCOUNTERS_PROTO
        enc_stats_frame();
        {   // Boss mode clock (vblanks); START skips the intro and the victory screen instead of pausing.
            static uint32_t s_boss_last_vb = 0;
            int bdt = (int)(s_vblank_count - s_boss_last_vb);
            s_boss_last_vb = s_vblank_count;
            if (bdt > 8) bdt = 8;
            const int was_frozen = boss_frozen();
            if (!menu_is_open()) boss_tick(bdt, keys_down);
            if (was_frozen) keys_down &= ~KEY_START;
        }
        if (dialog_active()) {      // dialog box (dialog.h): A advances it; no other key reaches the frozen game meanwhile
            if (!menu_is_open()) {
                dialog_update((keys_down & KEY_A) != 0);
                keys_down &= KEY_START;
            }
        }
        if (!menu_is_open()) {      // entrance scene of Sor Leonor (blackout between her two dialogs): runs while the game is frozen
            enc_scene_tick();
            scene_cam_step();
            const int scene_fade = enc_scene_fade();
            if (scene_fade >= 0 && s_transition == TRANSITION_NONE) setBrightness(3, -scene_fade);
        }
#endif
        int touch_down = (keys_held & KEY_TOUCH) && touch.px < SCREEN_W && touch.py < SCREEN_H;
        int menu_touch_pressed = touch_down && !s_menu_prev_touch;
        s_menu_prev_touch = touch_down;
        static int s_menu_ignore_held_touch = 0;

#if defined(BESTIARY_START) && BESTIARY_START
        static int s_bestiary_boot_triggered = 0;
        if (!s_bestiary_boot_triggered) {
            s_bestiary_boot_triggered = 1;
            g_bestiary_debug.trigger = 1;
        }
#endif
        int open_bestiary = (g_bestiary_debug.trigger != 0) ||
            (((keys_held & (KEY_L | KEY_R)) == (KEY_L | KEY_R)) && (keys_down & KEY_SELECT));
        if (open_bestiary) {
#if HW_SHADOWS
            hwshadow_regs_off();
#endif
            REG_BLDCNT = 0;
            REG_BLDY = 0;
            REG_BLDCNT_SUB = 0;
            REG_BLDY_SUB = 0;
            bgHide(top_hw_bg);
            bgHide(bot_hw_bg);
            oamDisable(&oamMain);
            oamDisable(&oamSub);
            bestiary_run(s_top_page, bot_page_ptr(8), bot_page_ptr(24), &s_bot_active_page, present_vblank_begin);
            bgShow(top_hw_bg);
            bgShow(bot_hw_bg);
#if HW_SHADOWS || (defined(GODRAYS_PROTO) && GODRAYS_PROTO)
            oamEnable(&oamMain);
            oamEnable(&oamSub);
#endif
            camp_invalidate_pages();
            s_top_map_ready = 0;
            s_bot_map_ready = 0;
            memset(s_dirty, 0, sizeof(s_dirty));
            memset(s_dirty_top, 0, sizeof(s_dirty_top));
            update_screen_hardware_bg(1, s_top_map_ptr, s_cam_x, s_cam_y - SCREEN_H);
            update_screen_hardware_bg(0, s_bot_map_ptr, s_cam_x, s_cam_y);
            continue;
        }

        uint32_t t0 = cpuGetTiming();
        sfx_frame_begin(s_cam_x);
        if (menu_is_open()) {
            if (menu_state() == MENU_INVENTORY) {
                inventory_set_touch_held(touch_down, touch.px, touch.py);
            }
            MenuAction act = menu_update(keys_down, menu_touch_pressed, touch.px, touch.py);
            if (menu_state() == MENU_BESTIARY) {
#if HW_SHADOWS
                hwshadow_regs_off();
#endif
                REG_BLDCNT = 0;
                REG_BLDY = 0;
                REG_BLDCNT_SUB = 0;
                REG_BLDY_SUB = 0;
                bgHide(top_hw_bg);
                bgHide(bot_hw_bg);
                oamDisable(&oamMain);
                oamDisable(&oamSub);
                bestiary_run(s_top_page, bot_page_ptr(8), bot_page_ptr(24), &s_bot_active_page, present_vblank_begin);
                bgShow(top_hw_bg);
                bgShow(bot_hw_bg);
#if HW_SHADOWS || (defined(GODRAYS_PROTO) && GODRAYS_PROTO)
                oamEnable(&oamMain);
                oamEnable(&oamSub);
#endif
                camp_invalidate_pages();
                menu_update(KEY_B, 0, 0, 0);
                s_top_map_ready = 0;
                s_bot_map_ready = 0;
                memset(s_dirty, 0, sizeof(s_dirty));
                memset(s_dirty_top, 0, sizeof(s_dirty_top));
                update_screen_hardware_bg(1, s_top_map_ptr, s_cam_x, s_cam_y - SCREEN_H);
                update_screen_hardware_bg(0, s_bot_map_ptr, s_cam_x, s_cam_y);
                s_keys_down_latch = 0;
                s_menu_ignore_held_touch = touch_down;
                touch_track(0, 0, 0);
                continue;
            }
#if ENCOUNTERS_PROTO
            if (act == MENU_ACT_START_INTRO) {
                arpg_progress_reset();      // a new game: the save file is overwritten with the empty one
                arpg_progress_save();
                arpg_log_event(CLOG_START, 0);
            }
#endif
            if (act == MENU_ACT_START_INTRO) {
#if HW_SHADOWS
                hwshadow_regs_off();
#endif
                REG_BLDCNT = 0;
                REG_BLDY = 0;
                REG_BLDCNT_SUB = 0;
                REG_BLDY_SUB = 0;
                bgHide(top_hw_bg);
                bgHide(bot_hw_bg);
                oamDisable(&oamMain);
                oamDisable(&oamSub);
                intro_run(s_top_page, bot_page_ptr(8), bot_page_ptr(24), &s_bot_active_page, present_vblank_begin);
                bgShow(top_hw_bg);
                bgShow(bot_hw_bg);
#if HW_SHADOWS || (defined(GODRAYS_PROTO) && GODRAYS_PROTO)
                oamEnable(&oamMain);
                oamEnable(&oamSub);
#endif
                s_top_map_ready = 0;
                s_bot_map_ready = 0;
                memset(s_dirty, 0, sizeof(s_dirty));
                memset(s_dirty_top, 0, sizeof(s_dirty_top));
            }
            if (act == MENU_ACT_START_NEW || (!ENCOUNTERS_PROTO && act == MENU_ACT_START_INTRO)) {
                menu_close();
                s_run_started = 1;
                arena_restart();
                sfx_start_bgm();
                s_keys_down_latch = 0;
                s_menu_ignore_held_touch = touch_down;
                touch_track(0, 0, 0);
            } else if (act == MENU_ACT_RESUME) {
                menu_close();
                sfx_set_bgm_paused(0);
                s_keys_down_latch = 0;
                s_menu_ignore_held_touch = touch_down;
                touch_track(0, 0, 0);
            } else if (act == MENU_ACT_LEVELUP_PICK) {
                // DESIGN-ROGUELIKE.md 6.12.8: apply the card, resume; the next pending level opens on a following frame.
                upgrades_choose(menu_levelup_pick());
                menu_close();
                s_keys_down_latch = 0;
                s_menu_ignore_held_touch = touch_down;
                touch_track(0, 0, 0);
            }
#if ENCOUNTERS_PROTO
            else if (act == MENU_ACT_START_INTRO) {
                menu_close();
                enter_camp_scene();         // the intro is over: the camp scene, not the dungeon
            } else if (act == MENU_ACT_CONTINUE) {
                if (!arpg_progress_load()) arpg_progress_reset();
                arpg_log_event(CLOG_START, 0);
                menu_close();
                enter_camp_scene();
            } else if (act == MENU_ACT_TO_CAMP) {
                menu_close();
                run_to_camp_retreat();
            }
            if (act == MENU_ACT_CONTINUE || act == MENU_ACT_TO_CAMP || act == MENU_ACT_START_INTRO) {
                s_keys_down_latch = 0;
                s_menu_ignore_held_touch = touch_down;
                touch_track(0, 0, 0);
            }
#endif
        } else if (!CAMP_SCENE || !camp_active()) {
            if (!touch_down) s_menu_ignore_held_touch = 0;
            touch_track(s_menu_ignore_held_touch ? 0 : touch_down, touch.px, touch.py);
            s_keys_down_latch |= keys_down;
            if ((keys_down & KEY_START) && !g_player_state.is_dead && s_transition == TRANSITION_NONE) {
                menu_open_pause(0);
                sfx_set_bgm_paused(1);
                s_keys_down_latch = 0;
                touch_track(0, 0, 0);
            } else if (s_run_started && upgrades_pending() > 0 && !g_player_state.is_dead &&
                       s_transition == TRANSITION_NONE && g_hitstop_frames <= 0 &&
                       ENC_AUTO_PICK()) {
                upgrades_begin_offer();            // scenarios: the first card (or a random one) at once, no menu
                upgrades_choose(ENC_PICK());
            } else if (!ENCOUNTERS_PROTO && s_run_started && upgrades_pending() > 0 && !g_player_state.is_dead &&
                       s_transition == TRANSITION_NONE && g_hitstop_frames <= 0) {
                // Level-up screen: drop any charge, then the menu freezes the simulation like the pause.
                weapons_cancel_aim();
                upgrades_begin_offer();
                menu_open_levelup();
                s_keys_down_latch = 0;
                touch_track(0, 0, 0);
                s_menu_ignore_held_touch = touch_down;
            }
        }
#if CAMP_SCENE
        else {
            // In the camp: START opens the pause menu (Continuar / Códice / Controles). There is no
            // "Volver al campamento" here, since we are already in the camp.
            if ((keys_down & KEY_START) && !camp_altar_list_open()) {
                menu_open_pause(1);
                s_keys_down_latch = 0;
            } else {
                s_keys_down_latch |= keys_down;
            }
        }
#endif
#if ENCOUNTERS_PROTO
        if (!menu_is_open() && s_strip_mode && !camp_active() && enc_end_demo_take()) {
#if MINIROM && !MINIROM_CAMP
            arena_restart();                // the boss fell: the same room starts again (no demo, no camp)
#else
            end_demo_card_then_camp();
#endif
            s_menu_ignore_held_touch = touch_down;
        }
        if (boss_frozen() && !menu_is_open()) {
            glifo_release_io();                       // the boss intro / victory screen freezes the game: no clip file left open
            if (boss_snapshot_pending()) {            // first, while the floor is still on screen (it takes a few frames)
                boss_snapshot_all();
            }
            boss_frozen_bottom(bot_page_ptr(s_bot_back_page));
            present_vblank_begin();
            boss_frozen_top(s_top_page);
#if MINIROM
            g_minirom_dbg.frozen = 1;           // the scenarios wait for the boss intro to end
#endif
            if (!s_boss_frozen_on) boss_freeze_begin();         // the floor layers go off once the new pages are in
            continue;
        }
        if (s_boss_frozen_on) boss_freeze_end();
#endif
        int simulate = 0;
#if CAMP_SCENE
#if LASER_LOOK_TEST
        {   // rayos-test: straight from the boot camp into the room with the targets (once; dying later goes to the camp as usual)
            static int s_left_camp = 0;
            if (camp_active() && !s_left_camp) { s_left_camp = 1; leave_camp_to_dungeon(); }
        }
#endif
        if (camp_active()) {
            // The camp: walk, focus a prop, interact. The dungeon systems stay off.
            glifo_release_io();                       // the camp runs none of the dungeon systems
            camp_floor_light_tick((int)s_vblank_count);
            if (!(g_arpg.tips & ARPG_TIP_DORMIR) && g_arpg.xp >= (uint32_t)arpg_xp_needed(g_arpg.level)) {
                arpg_tip_take(ARPG_TIP_DORMIR);
                camp_toast("Duerme para subir de nivel");
            }
            // Arrival, death and confessional notices, one after another: each stays long enough to read and A passes to the next while the hero is at the bonfire (elsewhere A keeps its use).
            if (camp_toast_busy() && arpg_campaign_notice_pending() && camp_focus_act() == CAMP_ACT_CONFESS && (s_keys_down_latch & KEY_A) && !menu_is_open()) {
                camp_toast_skip();
                s_keys_down_latch &= ~(uint32_t)KEY_A;
            }
            if (!camp_toast_busy()) {
                const char *notice = arpg_campaign_next_notice();
                if (notice) camp_toast_for(notice, 210);
            }
            if (!menu_is_open() && (s_keys_down_latch & KEY_SELECT) && s_strip_mode) arpg_map_toggle();   // the map also opens in the camp
            if (!menu_is_open()) {
                int act = camp_update(&s_player, keys_held, s_keys_down_latch,
                                      menu_touch_pressed && !s_menu_ignore_held_touch, touch.px, touch.py);
                s_keys_down_latch = 0;
                if (act == CAMP_ACT_SLEEP) {
                    int gained = arpg_sleep();
                    if (gained > 0) { char lv[8]; snprintf(lv, sizeof(lv), "%d", g_arpg.level); arpg_log_event(CLOG_LEVEL, lv); }
                    arpg_progress_save();
                    char msg[48];
                    if (gained > 0) {
                        snprintf(msg, sizeof(msg), "Has subido %d nivel(es)", gained);
                        sfx_play(SND_LEVEL_UP, -1);
                    } else {
                        unsigned long missing = (unsigned long)(arpg_xp_needed(g_arpg.level) - (int)g_arpg.xp);
                        snprintf(msg, sizeof(msg), "Necesitas %lu exp más", missing);
                    }
                    camp_toast(msg);
                } else if (act == CAMP_ACT_INVENTORY) {
                    menu_open_inventory(INV_MODE_ARCON);
                } else if (act == CAMP_ACT_CRISOL) {
                    menu_open_inventory(INV_MODE_CRISOL);
                } else if (act == CAMP_ACT_CONFESS) {
                    arpg_campaign_confess();
                    arpg_progress_save();
                } else if (act == CAMP_ACT_CODEX) {
                    menu_open_codex();
                } else if (act == CAMP_ACT_DOOR) {
                    sfx_play(SND_DOOR_OPEN, -1);
                    leave_camp_to_dungeon();
                }
            }
            s_cam_x = 0;
            s_cam_y = CAMP_CAM_Y;
        } else
#endif
        {
            transition_update();
            int entered_camp = 0;
#if CAMP_SCENE
            // Walking out of the Nave 1 enters the camp from inside this very frame (run_to_camp): the rest of the frame
            // is the camp's, not the cathedral's (no dungeon step with the camp arena, and the fixed camp camera). With the
            // cathedral camera the first render primed the pages with the wall frame at the wrong scroll, and the frame
            // stayed that way (camp_clear_page only repaints dirty spans afterwards).
            if (camp_active()) { entered_camp = 1; s_cam_x = 0; s_cam_y = CAMP_CAM_Y; }
#endif
            const int hit_stopped = g_hitstop_frames > 0;   // (a hit freeze is a few frames: the clip read-ahead goes on through it)
            simulate = g_hitstop_frames <= 0 && s_transition == TRANSITION_NONE &&
                       !menu_is_open() && !ENC_STOPPED() && !LAB_PAUSED() &&
                       (!s_strip_mode || !g_player_state.is_dead) && !entered_camp;
            if (!menu_is_open() && !simulate) g_hitstop_frames--;
            // Every freeze but the hit freeze (menus, dialogs, boss intro and victory, scene of Leonor, screen transitions, pause, camp arrival) leaves no clip file open.
            if (menu_is_open() || (!simulate && !hit_stopped)) glifo_release_io();
            if (simulate) {
                death_chunks_frame_begin();
                sandbox_update(g_enemies, MAX_ENEMIES, &s_player.x, &s_player.y);
                player_update(keys_held, s_keys_down_latch);
                player_regen_mana(&g_player_state);
                if (s_strip_mode) {
                    strip_prepare_step(TO_INT(s_player.y));
                    strip_nav_stage_step();
                    int shifted = strip_rebase_if_needed(TO_INT(s_player.y));
                    if (shifted) {
                        strip_shift_world_y(shifted);
                        nav_shift_down(STRIP_SHIFT_PX / NAV_NODE_PX,
                                       TO_INT(s_player.x), TO_INT(s_player.y), strip_stage_id());
                    }
                }
                s_keys_down_latch = 0;
            }
        }
        PP_ADD(PP_PLAYER, t0);
        CRASH_FRAME(s_frame_index);
        CRASH_MARK(CL_FRAME_START, s_frame_index, 0);
        CRASH_POLL();
        CRASH_MARK(CL_OCCLUSION_DONE, 0, 0);
        PP_T0(pp_en);
        if (simulate) {
            if (s_strip_mode) strip_enemies_update();
            else enemies_update();
            allies_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
            chains_update(g_enemies, MAX_ENEMIES, s_player.x, s_player.y);
        }
        PP_ADD(PP_ENEMIES, pp_en);
        CRASH_MARK(CL_ENEMIES_DONE, 0, 0);
        PP_T0(pp_wp);
        if (simulate) weapons_and_effects_update();
        if (g_player_state.is_dead && !s_strip_mode) arena_restart();
#if MINIROM
        if (minirom_frame(TO_INT(s_player.x), TO_INT(s_player.y), g_enemies, MAX_ENEMIES)) arena_restart();
        {
            int tx, ty;
            if (minirom_teleport(&tx, &ty)) { s_player.x = TO_FIXED(tx); s_player.y = TO_FIXED(ty); }   // scenarios: stand next to the boss
        }
#endif
        PP_ADD(PP_WEAPONS, pp_wp);
        CRASH_MARK(CL_WEAPONS_DONE, 0, 0);
        uint32_t logic_ticks = cpuGetTiming() - t0;

        uint32_t top_floor = 0, top_sh = 0, top_bl = 0;
        uint32_t bot_floor = 0, bot_sh = 0, bot_bl = 0;

        int shake_x, shake_y;
        weapons_shake_offset(&shake_x, &shake_y);
        int view_x = s_cam_x + shake_x;
        int view_y = s_cam_y + shake_y;
        int top_cam_x = view_x;
        int top_cam_y = view_y - SCREEN_H;

        // The lower screen is double buffered, so render it first during active display.
        uint32_t t2 = cpuGetTiming();
        CRASH_MARK(CL_RENDER_START, 0, 0);
        if (!BOT_FAST()) render_screen(bot_page_ptr(s_bot_back_page), s_dirty[s_bot_back_page == 24], view_x, view_y, 0, &bot_floor, &bot_sh, &bot_bl);
        CRASH_MARK(CL_RENDER_DONE, 0, 0);
        PP_T0(pp_hud);
        if (s_run_started && !BOT_FAST()) {
            draw_run_hud(bot_page_ptr(s_bot_back_page));
        }
        if (menu_is_open()) {
            menu_render_bottom(bot_page_ptr(s_bot_back_page));
        }
#if ARPG_LAB
        lab_tuning_render(bot_page_ptr(s_bot_back_page));
#endif
        if (g_perf.show_hud != 0) {
            draw_fps_hud(bot_page_ptr(s_bot_back_page));
        }
#if LASER_LOOK_TEST
        draw_laser_name(bot_page_ptr(s_bot_back_page));
#endif
        PP_ADD(PP_HUD, pp_hud);
        uint32_t bot_ticks = cpuGetTiming() - t2;

#if defined(GODRAYS_PROTO) && GODRAYS_PROTO
        if (!menu_is_open()) godrays_update(view_x, top_cam_y, view_y);
#endif
        uint32_t pre_vwait_cpu = cpuGetTiming() - frame_start_ticks;
        int vcount_done = REG_VCOUNT;

        // Wait for VBlank, then immediately flip the bottom page and draw the single-buffered
        // upper page at the very start of VBlank so it finishes before active scanout.
        uint32_t t3 = cpuGetTiming();
        present_vblank_begin();
        uint32_t post_vwait_start = cpuGetTiming();
        present_screen_effects();
#if ENCOUNTERS_PROTO
        if (arpg_map_is_open() && s_strip_mode && (s_run_started || camp_active()) && menu_state() != MENU_INVENTORY) {
            // Overlay map: dim the floor/walls of the upper screen (BG0 only; the map and actors live on BG2). Set here, before
            // the top render, so the fade covers every scanline; the shadows' sprite window is off meanwhile.
            REG_DISPCNT_SUB &= ~DISPLAY_SPR_WIN_ON;
            REG_BLDCNT_SUB = BIT(0) | (3 << 6);
            REG_BLDY_SUB = 9;
        }
#endif
        uint32_t t_top = cpuGetTiming();
        int title_top = (menu_state() == MENU_TITLE);
        int inv_top = (menu_state() == MENU_INVENTORY);
        if (title_top) {
            title_top_render(s_top_page, (uint32_t)s_frame_index, !s_inv_top_on);
        } else if (inv_top) {
            // El panel tapa el mundo entero: no se renderiza la escena y solo se repinta cuando
            // cambia su contenido (la pantalla superior es de un solo buffer; repintarla cada
            // frame se pasa del VBlank y rasga la imagen).
            if (!s_inv_top_on || inventory_top_redraw_pending()) {
                DirtySpan *saved = g_dirty_cur;
                memset(s_dirty_inv_top, 0, sizeof(s_dirty_inv_top));
                g_dirty_cur = s_dirty_inv_top;
                inventory_render_top(s_top_page);
                g_dirty_cur = saved;
            }
#if HW_SHADOWS
            hwshadow_begin(1);      // the world is not rendered: drop last frame's OBJ (gates, shadows) so they do not stay over the panel
#endif
        } else {
            if (s_inv_top_on) {
                // Al cerrar el inventario la pantalla superior está tapada por el panel:
                // forzar el repintado completo del mundo.
                for (int y = 0; y < SCREEN_H; y++) { s_dirty_top[y].x0 = 0; s_dirty_top[y].x1 = SCREEN_W; }
            }
#if ENCOUNTERS_PROTO && HW_SHADOWS
            // The map covers the whole upper screen: no gate (nor its shadow) as OBJ on top of it.
            g_verja_hidden = (uint8_t)(arpg_map_is_open() && s_strip_mode && (s_run_started || camp_active()));
#endif
            if (!BOT_FAST()) render_screen(s_top_page, s_dirty_top, view_x, view_y - SCREEN_H, 1, &top_floor, &top_sh, &top_bl);
#if ENCOUNTERS_PROTO && HW_SHADOWS
            g_verja_hidden = 0;
#endif
#if ENCOUNTERS_PROTO
            if (arpg_map_is_open() && s_strip_mode && (s_run_started || camp_active())) {
                g_dirty_cur = s_dirty_top;      // the next render_screen of this page clears the lines
#if PERF_PROFILE
                uint32_t pp_map0 = cpuGetTiming();
#endif
                arpg_map_draw(s_top_page, TO_INT(s_player.x), TO_INT(s_player.y), (int)s_frame_index, camp_active());
#if PERF_PROFILE
                g_pp_map_ticks = cpuGetTiming() - pp_map0;
#endif
            }
#endif
        }
        s_inv_top_on = inv_top || title_top;
#if HW_SHADOWS
        // The top page is single buffered and was just redrawn: its shadows go live now.
        PP_T0(pp_hs2);
        hwshadow_commit(1);
        PP_ADD(PP_SHADOW, pp_hs2);
#endif
        uint32_t top_ticks = cpuGetTiming() - t_top;
        present_hardware_bgs(top_cam_x, top_cam_y, view_x, view_y);
        uint32_t post_vwait_cpu = cpuGetTiming() - post_vwait_start;
        uint32_t present_ticks = cpuGetTiming() - t3;
        uint32_t cpu_ticks = pre_vwait_cpu + post_vwait_cpu;
        PP_SET(PP_CPU, cpu_ticks);

        uint32_t vblanks_elapsed = s_vblank_count - start_vblank;
        if (vblanks_elapsed == 0) vblanks_elapsed = 1;
#if PERF_PROFILE
        PP_SET(PP_FRAME, cpuGetTiming() - frame_start_ticks);
        perfprof_frame_end(s_frame_index, vblanks_elapsed);
#endif

        g_perf.frame_index++;
        uint32_t total_cpu_ticks = cpu_ticks;
        g_perf.cpu_ticks = total_cpu_ticks;
        g_perf.cpu_percent = (total_cpu_ticks * 100) / g_perf.cpu_budget;
        g_perf.vcount_done = vcount_done;
        g_perf.vblanks_elapsed = vblanks_elapsed;
        g_perf.fps = 60 / vblanks_elapsed;
        g_perf.logic_ticks = logic_ticks;
        g_perf.top_render_ticks = top_ticks;
        g_perf.bot_render_ticks = bot_ticks;
        g_perf.present_ticks = present_ticks;
        g_perf.floor_ticks = top_floor + bot_floor;
        g_perf.shadow_ticks = top_sh + bot_sh;
        g_perf.blit_ticks = top_bl + bot_bl;

        uint32_t enemies = 0, projectiles = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) enemies += g_enemies[i].active != 0;
        g_nav_state.x = s_player.x;
        g_nav_state.y = s_player.y;
        g_nav_state.cam_x = s_cam_x;
        g_nav_state.cam_y = s_cam_y;
        g_nav_state.input = keys_held & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
        g_nav_state.moving = s_player.is_moving;
        g_nav_state.blocked_moves = s_blocked_moves;
        g_nav_state.active_enemies = enemies;
        g_nav_state.active_projectiles = projectiles;
        g_nav_state.frame_index = g_perf.frame_index;
        if (s_strip_mode && !camp_active()) {
            int height_px = strip_start_y() + strip_shift_total_px() - TO_INT(s_player.y);
            g_strip_debug[0] = height_px > 0 ? height_px : 0;
            g_strip_debug[1] = strip_shift_total_px();
            g_strip_debug[2] = (int32_t)enemies;
            g_strip_debug[3] = g_player_state.hp;
            if (!g_player_state.is_dead) {
                int height_m = strip_height_m(TO_INT(s_player.y));
                if (height_m > s_best_height_m) s_best_height_m = height_m;
            } else {
                if (s_death_screen_frames < STRIP_DEATH_SCREEN_FRAMES) s_death_screen_frames++;
                const uint32_t restart_keys = KEY_A | KEY_B | KEY_START | KEY_X | KEY_Y | KEY_L | KEY_R |
                                              KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
                int touch_pressed = touch_down && !s_death_prev_touch_down;
                if (!(keys_held & restart_keys) && !touch_down) s_death_restart_armed = 1;
                if (s_death_screen_frames >= STRIP_DEATH_SCREEN_FRAMES && s_death_restart_armed &&
                    ((keys_down & restart_keys) || touch_pressed)) {
#if ENCOUNTERS_PROTO && (!MINIROM || MINIROM_CAMP)
                    run_to_camp_after_death();      // the death screen ends at the camp; the banked xp is kept
#else
                    arena_restart();
#endif
                }
                s_death_prev_touch_down = touch_down;
            }
        }
#ifdef DEBUG
        if ((g_perf.frame_index % 15) == 0) {
            char nav_buf[120];
            snprintf(nav_buf, sizeof(nav_buf), "NAV frame=%lu x=%ld y=%ld cam=%lu,%lu in=%lu move=%lu blocked=%lu enemies=%lu projectiles=%lu\\n",
                     (unsigned long)g_nav_state.frame_index, (long)g_nav_state.x, (long)g_nav_state.y,
                     (unsigned long)g_nav_state.cam_x, (unsigned long)g_nav_state.cam_y,
                     (unsigned long)g_nav_state.input, (unsigned long)g_nav_state.moving,
                     (unsigned long)g_nav_state.blocked_moves, (unsigned long)g_nav_state.active_enemies,
                     (unsigned long)g_nav_state.active_projectiles);
            nocashMessage(nav_buf);
        }

        if (g_perf.frame_index % 30 == 0) {
            char log_buf[110];
            snprintf(log_buf, sizeof(log_buf),
                     "FRAME %lu: FPS=%lu VBlanks=%lu CPU=%lu%% (ticks=%lu/%lu, VCount=%d)\n",
                     (unsigned long)g_perf.frame_index, (unsigned long)g_perf.fps,
                     (unsigned long)g_perf.vblanks_elapsed, (unsigned long)g_perf.cpu_percent,
                     (unsigned long)g_perf.cpu_ticks, (unsigned long)g_perf.cpu_budget,
                     vcount_done);
            nocashMessage(log_buf);
        }
#endif
    }

    return 0;
}
