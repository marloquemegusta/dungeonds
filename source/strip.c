#include "strip.h"
#include "strip_kit.h"
#if defined(ENCOUNTERS_PROTO) && ENCOUNTERS_PROTO
#include "encounters_act1.h"
#include "arpg.h"
#endif

#include <string.h>
#include <stdlib.h>

#define STRIP_MAP_H_TILES (STRIP_WIN_H_PX / 8)
#define STRIP_COLLISION_W (STRIP_W_CELLS)
#define STRIP_COLLISION_H (STRIP_WIN_H_PX / COLLISION_SCALE)
#define STRIP_BAND_TILES (STRIP_BAND_PX / 8)
#define STRIP_BAND_CELLS (STRIP_BAND_PX / COLLISION_SCALE)
#define STRIP_MAP_SHIFT_ROWS (STRIP_SHIFT_PX / 8)
#define STRIP_COLLISION_SHIFT_ROWS (STRIP_SHIFT_PX / COLLISION_SCALE)
#define STRIP_MAP_ROW_BYTES (STRIP_W_TILES * sizeof(uint16_t))
#define STRIP_COLLISION_ROW_BYTES (STRIP_COLLISION_W / 4)
#define STRIP_WALL_TILES 6
#define STRIP_WALL_CELLS (STRIP_WALL_TILES * 2)
#if ENCOUNTERS_PROTO
// Variant "encuentros": the floor is one screen wide (DESIGN-ROGUELIKE.md 6.13.6); everything outside it is wall.
#define STRIP_WALL_L_CELLS (ENC_FLOOR_X / COLLISION_SCALE)
#define STRIP_WALL_R_FROM ((ENC_FLOOR_X + ENC_FLOOR_W) / COLLISION_SCALE)
#else
#define STRIP_WALL_L_CELLS STRIP_WALL_CELLS
#define STRIP_WALL_R_FROM (STRIP_COLLISION_W - STRIP_WALL_CELLS)
#endif
#if ENCOUNTERS_PROTO
// ARPG rooms: the strip never advances (strip_prepare_step) and a room always fits its first window. The busiest of the 16 rooms
// has 7738 runs (measured at the end of strip_start), so 16384 is 2.1x the worst case; the two 8-byte arrays (live and
// sort scratch / reserve) go from 512 KB to 256 KB of .bss, and that 256 KB is heap (it holds the sound effects and fopen).
#define STRIP_OCCLUSION_CAPACITY 16384
#else
#define STRIP_OCCLUSION_CAPACITY 32768
#endif
#define STRIP_START_CLEAR_BANDS 4
// Compositor v2 (DESIGN-ARCHIVE.md 6.9.1b): block = 2 screens of 24 tile rows = 3 bands of 16 rows.
#define STRIP_BLOCK_TILES 48
#define STRIP_SCREEN_TILES 24
#define STRIP_BLOCK_MAX_PIECES 48
#define STRIP_PLAN_NONE 0x7fffffff
// Piece categories, in emission order (keep in sync with _emit_order() in tools/bake_cathedral_kit.py).
#define PLAN_CAT_LAP 0
#define PLAN_CAT_STRUCT 1
#define PLAN_CAT_VEL 2
// Deterministic cathedral composer salts (keep in sync with tools/bake_cathedral_kit.py).
#define S_SCREEN_TYPE 0x243F6A88u
#define S_BENCH_LX 0x85A308D3u
#define S_BENCH_LY 0x13198A2Eu
#define S_BENCH_RY 0x03707344u
#define S_VELA_N 0xA4093822u
#define S_VELA_PICK 0x299F31D0u
#define S_REL_VN 0x082EFA98u
#define S_REL_PICK 0xEC4E6C89u
#define S_LAP_N 0x452821E6u
#define S_LAP_POS 0x38D01377u
#define S_LAP_VAR 0xBE5466CFu
#define S_LAP_GRP 0x34E90C6Cu
#define S_LAP_GLEN 0xC0AC29B7u
#define S_LAP_GPOS 0xC97C50DDu
#define S_LAP_GVAR 0x3F84D5B5u
// Incremental rebase (strip_prepare_step). A rebase shifts STRIP_SHIFT_PX and builds 6 bands;
// runs of the active window with y below STRIP_KEEP_MAX_Y survive the shift.
#define STRIP_PREP_STAGE_BANDS (STRIP_SHIFT_PX / STRIP_BAND_PX)
#define STRIP_KEEP_MAX_Y (STRIP_WIN_H_PX - STRIP_SHIFT_PX)
#define STRIP_STAGE_RUNS_MAX 8192      // new runs of one rebase (about 5500 measured): 64 KB
#define STRIP_PREP_CHUNK_RUNS 512      // runs per count / scatter call
#define STRIP_PREP_INSERT_RUNS 256     // runs per insertion-sort call (the costliest per run)
#define STRIP_PREP_PIECES 3            // stamps placed per band call
#define STRIP_PREP_COPY_RUNS 2048      // surviving runs copied per call
#define STRIP_FLOOR_MAP_SLICES 6       // slices of the surviving map rows (about 4.3 KB each)
#define STRIP_FLOOR_COL_SLICES 4       // slices of the surviving collision rows (about 3.8 KB each)

typedef struct {
    const StripStamp *stamp;
    int x, y;          // block tiles (y is the block row, 0..47)
    uint8_t piece_id;
    uint8_t cat;       // PLAN_CAT_*
} PlanItem;

// Where a band is written: the live window, or the preparation stage. Both use the window's row
// numbering, so a stage is the top rows of the window (map rows 0..95, collision rows 0..191).
typedef struct {
    uint16_t *map;                 // row 0 of the destination tilemap
    uint8_t *collision;            // row 0 of the destination collision (packed, 4 cells per byte)
    DungeonOcclusionRun *runs;     // destination occlusion runs
    uint32_t *run_count;
    uint32_t run_limit;            // runs beyond this are dropped (the STRIP_OCCLUSION_CAPACITY rule)
    uint32_t *run_dropped;         // drops are counted here; NULL for the live window
    StripDevout *devout;           // devout pieces placed through this sink (window coordinates)
    uint32_t *devout_count;
} BandSink;

// Devout pieces (santo, vela, relicario) of the live window and of the window being prepared, kept so
// the horde can seat Exvotos in front of one without replanning blocks (strip_devout_in_band()).
// Same window coordinates as the occlusion runs: a rebase shifts them with the window.
#define STRIP_DEVOUT_MAX 96
static StripDevout s_devout_active[STRIP_DEVOUT_MAX];
static uint32_t s_devout_active_n;
static StripDevout s_devout_stage[STRIP_DEVOUT_MAX];
static uint32_t s_devout_stage_n;

static int piece_is_devout(uint8_t piece_id) {
    return piece_id == STRIP_PIECE_SANTO || piece_id == STRIP_PIECE_VELA || piece_id == STRIP_PIECE_RELICARIO;
}

// Active window (what the Arena exposes) and its reserve. strip_prepare_step() fills the reserve;
// the commit swaps the pointers, so a reader never sees a half-built index.
// Window floor data has an active and a reserve copy, like the runs: the reserve receives the next window (new
// bands on top, the surviving rows shifted down) in slices before the rebase, the commit swaps.
static uint16_t s_map_a[STRIP_W_TILES * STRIP_MAP_H_TILES];
static uint8_t s_collision_a[(STRIP_COLLISION_W * STRIP_COLLISION_H) / 4];
static uint16_t s_map_b[STRIP_W_TILES * STRIP_MAP_H_TILES];
static uint8_t s_collision_b[(STRIP_COLLISION_W * STRIP_COLLISION_H) / 4];
static uint16_t *s_map = s_map_a;                  // active
static uint8_t *s_collision = s_collision_a;
static uint16_t *s_map_res = s_map_b;              // reserve
static uint8_t *s_collision_res = s_collision_b;
static uint32_t s_occlusion_row_start[STRIP_WIN_H_PX + 1];
static DungeonOcclusionRun s_occlusion_runs[STRIP_OCCLUSION_CAPACITY];
static uint32_t s_occlusion_count;
// Scratch of the row bucket sort, and the reserve run array of the next window: 32768 * 8 B = 256 KB.
static DungeonOcclusionRun s_occlusion_scratch[STRIP_OCCLUSION_CAPACITY];
static DungeonOcclusionRun *s_runs_active = s_occlusion_runs;
static DungeonOcclusionRun *s_runs_reserve = s_occlusion_scratch;
static uint32_t *s_row_active = s_occlusion_row_start;
static uint32_t s_stage_row_start[STRIP_WIN_H_PX + 1];                    // reserve row index
static uint32_t *s_row_reserve = s_stage_row_start;
static DungeonOcclusionRun s_stage_new_runs[STRIP_STAGE_RUNS_MAX];        // new runs, emission order
static uint32_t s_stage_new_count;
static uint32_t s_stage_dropped;                                          // must stay 0 (host checks it)
static uint32_t s_stage_peak;                                             // largest new-run count seen
static BandSink s_stage_sink;
static const uint16_t s_fallback_palette[256];
static const uint8_t s_fallback_tile[1][64];
static int32_t s_next_band;
static int32_t s_shift_total_px;
static uint32_t s_seed;
static int s_kit_valid;
static int32_t s_plan_block = STRIP_PLAN_NONE;   // block whose plan sits in s_plan
static PlanItem s_plan[STRIP_BLOCK_MAX_PIECES];
static int s_plan_n;
#define STRIP_INITIAL_BANDS (STRIP_MAP_H_TILES / STRIP_BAND_TILES)
enum {
    PREP_IDLE, PREP_BANDS, PREP_PLAN, PREP_COUNT, PREP_PREFIX, PREP_PLACE, PREP_INSERT,
    PREP_COPY, PREP_INDEX, PREP_FLOOR, PREP_READY
};
static int s_prep_phase = PREP_IDLE;
static uint32_t s_prep_cursor;         // next band / run / kept run of the current phase
static uint32_t s_prep_kept;           // surviving runs of the active window
static uint32_t s_prep_new;            // new runs (placed first in the reserve)
static uint32_t s_prep_steps;          // units run by the current preparation
static uint32_t s_stage_id;            // changes whenever a preparation begins (nav staging key)
static uint32_t s_prep_steps_last;     // units of the last commit (host measurement)
static int32_t s_prep_plan_block;      // block whose plan is being built (PREP_PLAN)
static uint32_t s_prep_plan_unit;      // next plan_unit() part of that block
static int s_prep_plan_n;              // pieces accepted so far for that block
static int s_prep_band_step;           // 0: floor rows of the band next, 1: stamps
static int s_prep_cat, s_prep_idx;     // stamp cursor inside the band

#if STRIP_LAYOUT_DUMP
// Host-only parity hook (tests/test_strip_layout_parity.py): called for every planned piece, in
// emission order. strip_layout_dump_blocks() walks blocks without touching the arena.
void (*g_strip_layout_dump)(int32_t block, int piece_id, int phase_col, int phase_row,
                            int x_tile, int y_block);
#endif

static Arena s_arena = {
    .name = "vertical strip",
    .world_w = STRIP_W_PX,
    .world_h = STRIP_WIN_H_PX,
    .collision_w = STRIP_COLLISION_W,
    .collision_h = STRIP_COLLISION_H,
    .map_w = STRIP_W_TILES,
    .map_h = STRIP_MAP_H_TILES,
    .num_tiles = 0,
    .player_x = STRIP_W_PX / 2,
    .player_y = STRIP_WIN_H_PX - 256,
    .num_enemies = 0,
    .collision = s_collision_a,
    .palette = 0,
    .tiles = 0,
    .map = s_map_a,
    .occlusion_runs = s_occlusion_runs,
    .occlusion_row_start = s_occlusion_row_start,
    .enemies = 0
};

static uint32_t hash32(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

static uint32_t band_hash(int32_t band, uint32_t salt) {
    return hash32(s_seed ^ ((uint32_t)band * 0x9e3779b9u) ^ salt);
}

#if !ENCOUNTERS_PROTO
// Hash of (screen index, salt, sub): the same bits as _pick() in tools/bake_cathedral_kit.py.
static uint32_t plan_pick(int32_t sidx, uint32_t salt, uint32_t sub) {
    return band_hash(sidx, salt ^ (sub * 0x85ebca6bu));
}
#endif

// Hash-selected anchor points every four bands are linearly interpolated. Their
// x range is only 32 px, so neighboring lane centers differ by at most 8 px;
// the 64 px-wide reserved corridor therefore overlaps safely across every seam.
int strip_lane_center_px(int32_t band) {
    int32_t anchor = band >> 2;
    int step = (int)(band & 3);
    int a = (int)(band_hash(anchor, 0x51ed270bu) & 7u) - 3;
    int b = (int)(band_hash(anchor + 1, 0x51ed270bu) & 7u) - 3;
    int delta = b - a;
    int interpolated = a + (delta * step) / 4;
    return (STRIP_W_PX / 2) + interpolated * 4;
}

static void packed_collision_set(uint8_t *data, unsigned index, unsigned value) {
    unsigned shift = (index & 3u) << 1;
    uint8_t mask = (uint8_t)(3u << shift);
    data[index >> 2] = (uint8_t)((data[index >> 2] & (uint8_t)~mask) | ((value & 3u) << shift));
}

// Overlap test on the tiles a stamp actually writes (tile != 0), exactly like the Python plan:
// empty shadow-canvas margins stay free and may overlap a neighbour. Rows below the block are
// dropped on both sides (a columna's last shadow row belongs to the next block and is clipped).
static int stamp_tiles_overlap(const StripStamp *a, int ax, int ay,
                               const StripStamp *b, int bx, int by) {
    int x0 = ax > bx ? ax : bx;
    int y0 = ay > by ? ay : by;
    int ax1 = ax + (int)a->w_tiles, bx1 = bx + (int)b->w_tiles;
    int ay1 = ay + (int)a->h_tiles, by1 = by + (int)b->h_tiles;
    int x1 = ax1 < bx1 ? ax1 : bx1;
    int y1 = ay1 < by1 ? ay1 : by1;
    if (y1 > STRIP_BLOCK_TILES) y1 = STRIP_BLOCK_TILES;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            uint16_t ta = a->tiles[(y - ay) * (int)a->w_tiles + (x - ax)];
            uint16_t tb = b->tiles[(y - by) * (int)b->w_tiles + (x - bx)];
            if ((ta & 0x3ffu) != 0u && (tb & 0x3ffu) != 0u) return 1;
        }
    }
    return 0;
}

// Stamps of the room that is loaded (nitrofiles/rooms/sala_NN.rmk, source/room_kit.c) come after the kit's own in one index space.
static const StripStamp *s_room_stamps;
static int s_room_stamp_n;
static int s_room_extra_tiles;

void strip_set_room_stamps(const StripStamp *stamps, int n, int extra_tiles) {
    s_room_stamps = n > 0 ? stamps : 0;
    s_room_stamp_n = s_room_stamps ? n : 0;
    s_room_extra_tiles = s_room_stamps ? extra_tiles : 0;
}

static inline int stamp_total(void) { return (int)g_strip_kit.num_stamps + s_room_stamp_n; }
static inline const StripStamp *stamp_at(int i) {
    return i < (int)g_strip_kit.num_stamps ? &g_strip_kit.stamps[i] : &s_room_stamps[i - (int)g_strip_kit.num_stamps];
}

#if !ENCOUNTERS_PROTO
static int piece_is_lapida(uint8_t piece_id) {
    return piece_id >= STRIP_PIECE_LAPIDA_3X2_CRUZ && piece_id <= STRIP_PIECE_LAPIDA_2X1_CAB;
}

// The composer asks for a (piece, phase_col, phase_row) triple derived from its tile position,
// never for a raw index, so the kit can be rebaked without renumbering anything here.
// A lapida is baked at two phases, (0, 2) and (2, 3) (the damero inverted). Its stamp at (pc, pr)
// fits tile (x, y) when (x - pc) is a multiple of 4 and (y - pr) of 2: the joints of the floor
// then follow the damero rule (DESIGN-ARCHIVE.md 6.9.1b). A position no phase fits gets no stamp.
// `& 3` and `& 1` give the positive residue for negative differences too (two's complement).
static const StripStamp *stamp_for_lapida(uint8_t piece_id, int x_tile, int y_tile) {
    for (int i = 0; i < stamp_total(); i++) {
        const StripStamp *stamp = stamp_at(i);
        if (stamp->piece_id != piece_id) continue;
        if (((x_tile - (int)stamp->phase_col) & 3) == 0 && ((y_tile - (int)stamp->phase_row) & 1) == 0)
            return stamp;
    }
    return 0;
}

static const StripStamp *find_stamp(uint8_t piece_id, int x_tile, int y_tile) {
    if (piece_is_lapida(piece_id)) return stamp_for_lapida(piece_id, x_tile, y_tile);
    uint8_t pc = (uint8_t)(x_tile & 15);
    uint8_t pr = (uint8_t)(y_tile & 15);
    for (int i = 0; i < stamp_total(); i++) {
        const StripStamp *stamp = stamp_at(i);
        if (stamp->piece_id != piece_id) continue;
        if (stamp->phase_col == pc && stamp->phase_row == pr) return stamp;
    }
    return 0;
}

// Accept a piece on the block when it fits the walls, the rows and the tiles of what is already
// accepted (same rule as _try_place() in the baker). `clip`: rows below the block may be dropped.
static int plan_try(PlanItem *acc, int *n, uint8_t cat, uint8_t piece_id,
                    int x_tile, int y_tile, int row_lo, int row_hi, int clip) {
    const StripStamp *stamp = find_stamp(piece_id, x_tile, y_tile);
    if (!stamp) return 0;
    if (x_tile < STRIP_WALL_TILES ||
        x_tile + (int)stamp->w_tiles > STRIP_W_TILES - STRIP_WALL_TILES) return 0;
    if (y_tile < row_lo || y_tile >= row_hi) return 0;
    if (y_tile + (int)stamp->h_tiles > row_hi && !clip) return 0;
    for (int i = 0; i < *n; i++) {
        if (stamp_tiles_overlap(stamp, x_tile, y_tile, acc[i].stamp, acc[i].x, acc[i].y)) return 0;
    }
    if (*n >= STRIP_BLOCK_MAX_PIECES) return 0;
    acc[*n].stamp = stamp;
    acc[*n].x = x_tile;
    acc[*n].y = y_tile;
    acc[*n].piece_id = piece_id;
    acc[*n].cat = cat;
    (*n)++;
    return 1;
}

// Vela candidates of one screen (y outer, x inner) whose baked phase exists.
static int vela_cands(int *cx, int *cy, int x_lo, int x_hi, int top) {
    int count = 0;
    for (int y = top; y <= top + STRIP_SCREEN_TILES - 4; y++) {
        for (int x = x_lo; x <= x_hi; x++) {
            if (x < STRIP_WALL_TILES || x + 4 > STRIP_W_TILES - STRIP_WALL_TILES) continue;
            if (!find_stamp(STRIP_PIECE_VELA, x, y)) continue;
            cx[count] = x;
            cy[count] = y;
            count++;
        }
    }
    return count;
}

static void pick_velas(PlanItem *acc, int *n, int32_t sidx, uint32_t salt, uint32_t sub0,
                       const int *cx, const int *cy, int ncand, int want, int row_lo, int row_hi) {
    if (ncand == 0) return;
    int placed = 0;
    for (int a = 0; a < 4 * want; a++) {
        if (placed == want) break;
        uint32_t pick = plan_pick(sidx, salt, sub0 + (uint32_t)a) % (uint32_t)ncand;
        if (plan_try(acc, n, PLAN_CAT_VEL, STRIP_PIECE_VELA, cx[pick], cy[pick],
                     row_lo, row_hi, 0)) placed++;
    }
}

#endif

// One part of the plan of a block, in the computation order of plan_block(). The parts are
// PLAN_UNITS calls: 0..1 structure of each screen (two columns, then a relicario or two benches),
// 2..3 lapidas of each screen (checked against the structure, so they never sit under a bench or
// a relicario), 4..9 velas of each screen (side 0, side 1, then the relicario's velas). The
// preparation runs the parts over several calls; plan_block() runs them all. Mirrors _block_records()
// in the baker.
#define PLAN_UNITS 10
#if ENCOUNTERS_PROTO
// Variant "encuentros": the compositor does not scatter its own pieces; a block holds only the pieces of
// its plant (encounter) or of the corridor. Each piece goes to the legal phase nearest to the design spot
// (the kit only bakes a few phases per piece, so a spot can move by up to half a floor period).
static const StripStamp *first_stamp_of(uint8_t piece_id) {
    for (int i = 0; i < stamp_total(); i++)
        if (stamp_at(i)->piece_id == piece_id) return stamp_at(i);
    return 0;
}

static int plan_fits(const PlanItem *acc, int n, const StripStamp *stamp, int x, int y) {
    if (x < ENC_FLOOR_X / 8 || x + (int)stamp->w_tiles > (ENC_FLOOR_X + ENC_FLOOR_W) / 8) return 0;
    if (y < 0 || y + (int)stamp->h_tiles > STRIP_BLOCK_TILES) return 0;
    for (int i = 0; i < n; i++)
        if (stamp_tiles_overlap(stamp, x, y, acc[i].stamp, acc[i].x, acc[i].y)) return 0;
    return 1;
}

#if STRIP_LAYOUT_DUMP
int g_enc_last_place[STRIP_BLOCK_MAX_PIECES][4];   // host harness: piece, x_tile, y_tile, nominal x_tile (-1 = dropped)
#endif

// The upper door is baked with its own art (STRIP_PIECE_PUERTA, tools/bake_cathedral_kit.py). The
// chests and the travel altar never go through the compositor: source/encounters_act1.c draws them as
// software fixtures (their state changes at run time), so these mappings survive only as a fallback
// should a plant ever list them.
static uint8_t resolve_room_placeholder(uint8_t piece) {
    switch (piece) {
    case STRIP_PIECE_COFRE_CERRADO:  return STRIP_PIECE_RELICARIO;
    case STRIP_PIECE_COFRE_ABIERTO:  return STRIP_PIECE_RELICARIO;
    case STRIP_PIECE_ALTAR:          return STRIP_PIECE_SANTO;
    default:                         return piece;
    }
}

// Central aisle of a room with an exit upwards: the door line the hero walks between rooms. A blocking prop whose
// footprint would stand there is not placed, so the room can be crossed straight from its bottom to its upper door
// (the door placeholder itself is exempt: its collision is cleared separately). Rooms without an upper door
// (chapels, galleries, the Cripta) have no such line: their props may stand on the axis (altar, relicario, big sarcophagus).
static int stamp_blocks_aisle(const StripStamp *st, int x_tile) {
    if (st->foot_value == 0 || !st->num_foot_runs) return 0;
    int lo = 0x7fffffff, hi = -0x7fffffff;
    for (unsigned i = 0; i < st->num_foot_runs; i++) {
        const StripFootprintRun *run = &st->foot_runs[i];
        const int a = x_tile * 8 + (int)run->x_cell * 4;
        const int b = a + (int)run->length_cells * 4;
        if (a < lo) lo = a;
        if (b > hi) hi = b;
    }
    const int c0 = ENC_FLOOR_X + ENC_FLOOR_W / 2 - 16;
    const int c1 = ENC_FLOOR_X + ENC_FLOOR_W / 2 + 16;
    return hi > c0 && lo < c1;
}

static void enc_place_piece(PlanItem *acc, int *n, const EncPiecePlan *p) {
    if (p->piece == STRIP_PIECE_HUECO_IZQ || p->piece == STRIP_PIECE_HUECO_DER) {
        // Occlusion of the south module of a lateral opening: a stamp of depth runs without tiles, over the wall columns
        // (outside the floor, so it skips plan_fits), at the row the plan gives.
        if (!g_strip_kit.hole_occ || *n >= STRIP_BLOCK_MAX_PIECES) return;
        const int left = p->piece == STRIP_PIECE_HUECO_IZQ;
        acc[*n].stamp = &g_strip_kit.hole_occ[left ? 0 : 1];
        acc[*n].x = (left ? ENC_CAM_X : ENC_FLOOR_X + ENC_FLOOR_W) / 8;
        acc[*n].y = p->ly / 8;
        acc[*n].piece_id = p->piece;
        acc[*n].cat = PLAN_CAT_STRUCT;
        (*n)++;
        return;
    }
    const int s_aisle_rule = enc_block_has_door(enc_room_top_block());
    uint8_t piece = resolve_room_placeholder(p->piece);
    const StripStamp *any = first_stamp_of(piece);
    if (!any || *n >= STRIP_BLOCK_MAX_PIECES) return;
    int w_px = (int)any->w_tiles * 8;
    int nominal_px = p->mirror ? ENC_FLOOR_X + ENC_FLOOR_W - (p->lx + w_px) : ENC_FLOOR_X + p->lx;
    int tx = (nominal_px + 4) / 8;
    int ty = (p->ly + 4) / 8;
    const StripStamp *best = 0;
    int bx = 0, by = 0, best_cost = 0x7fffffff;
    for (int i = 0; i < stamp_total(); i++) {
        const StripStamp *stamp = stamp_at(i);
        if (stamp->piece_id != piece) continue;
        int x_lo = tx - ((tx - (int)stamp->phase_col) & 15);
        int y_lo = ty - ((ty - (int)stamp->phase_row) & 15);
        for (int ix = 0; ix < 2; ix++) {
            for (int iy = 0; iy < 2; iy++) {
                int x = x_lo + 16 * ix, y = y_lo + 16 * iy;
                if (p->piece != STRIP_PIECE_PUERTA && s_aisle_rule && stamp_blocks_aisle(stamp, x)) continue;
                if (!plan_fits(acc, *n, stamp, x, y)) continue;
                int cost = (x - tx) * (x - tx) + (y - ty) * (y - ty);
                if (cost < best_cost) { best_cost = cost; best = stamp; bx = x; by = y; }
            }
        }
    }
#if STRIP_LAYOUT_DUMP
    {
        static int slot;
        if (*n == 0) slot = 0;
        if (slot < STRIP_BLOCK_MAX_PIECES) {
            g_enc_last_place[slot][0] = p->piece;
            g_enc_last_place[slot][1] = best ? bx : -1;
            g_enc_last_place[slot][2] = best ? by : -1;
            g_enc_last_place[slot][3] = tx;
            slot++;
        }
    }
#endif
    if (!best) return;
    acc[*n].stamp = best;
    acc[*n].x = bx;
    acc[*n].y = by;
    acc[*n].piece_id = piece;
    acc[*n].cat = p->piece == STRIP_PIECE_VELA ? PLAN_CAT_VEL : PLAN_CAT_STRUCT;
    (*n)++;
}

// Lápidas of the encounter rooms. A lápida is a flat floor stamp (no footprint, no occlusion): the hero
// and the horde walk over it. The plants only list physical props, so the composer scatters a couple of
// tombs per encounter block on free floor, hashed from (seed, block) like the rest of the plan: the same
// block always gets the same tombs and the incremental preparation may plan it ahead. Corridors keep
// only their relicario and velas, and the boss room stays clear for the fight.
// Encounters-only salts (the encounter composer has no Python twin).
#define S_ENC_LAP_N 0x6c617031u
#define S_ENC_LAP_SCREEN 0x6c617032u
#define S_ENC_LAP_PIECE 0x6c617033u
#define S_ENC_LAP_POS 0x6c617034u
#define S_ENC_LAP_CANDS 64

static void enc_place_lapidas(PlanItem *acc, int *n_io, int32_t block) {
    static const uint8_t ids[4] = {
        STRIP_PIECE_LAPIDA_3X2_CRUZ, STRIP_PIECE_LAPIDA_3X2_CAB,
        STRIP_PIECE_LAPIDA_2X1_CRUZ, STRIP_PIECE_LAPIDA_2X1_CAB
    };
    static const StripStamp *cand_stamp[S_ENC_LAP_CANDS];
    static int cand_x[S_ENC_LAP_CANDS], cand_y[S_ENC_LAP_CANDS];
    const int x_lo = ENC_FLOOR_X / 8, x_hi = (ENC_FLOOR_X + ENC_FLOOR_W) / 8;
    int n = *n_io;
    int count = 1 + (int)(band_hash(block, S_ENC_LAP_N) % 2u);
    int screen0 = (int)(band_hash(block, S_ENC_LAP_SCREEN) & 1u);
    for (int i = 0; i < count; i++) {
        int top = ((screen0 + i) & 1) * STRIP_SCREEN_TILES;    // one tomb per screen half at most
        uint8_t piece = ids[band_hash(block, S_ENC_LAP_PIECE + (uint32_t)i) % 4u];
        int ncand = 0;
        for (int s = 0; s < stamp_total(); s++) {
            const StripStamp *stamp = stamp_at(s);
            if (stamp->piece_id != piece) continue;
            // The kit bakes each lápida at the phases that follow the damero rule: (x - phase_col) % 4
            // and (y - phase_row) % 2 have to be 0 or the joints of the floor break (DESIGN-ARCHIVE.md 6.9.1b).
            for (int x = x_lo; x + (int)stamp->w_tiles <= x_hi && ncand < S_ENC_LAP_CANDS; x++) {
                if (((x - (int)stamp->phase_col) & 3) != 0) continue;
                int y_end = top + STRIP_SCREEN_TILES - (int)stamp->h_tiles;
                for (int y = top + 2; y <= y_end && ncand < S_ENC_LAP_CANDS; y++) {
                    if (((y - (int)stamp->phase_row) & 1) != 0) continue;
                    if (!plan_fits(acc, n, stamp, x, y)) continue;    // floor bounds and no prop underneath
                    cand_stamp[ncand] = stamp;
                    cand_x[ncand] = x;
                    cand_y[ncand] = y;
                    ncand++;
                }
            }
        }
        if (ncand == 0 || n >= STRIP_BLOCK_MAX_PIECES) continue;
        int pick = (int)(band_hash(block, S_ENC_LAP_POS + (uint32_t)i) % (uint32_t)ncand);
        acc[n].stamp = cand_stamp[pick];
        acc[n].x = cand_x[pick];
        acc[n].y = cand_y[pick];
        acc[n].piece_id = piece;
        acc[n].cat = PLAN_CAT_LAP;
        n++;
    }
    *n_io = n;
}

static void plan_unit(int32_t block, PlanItem *acc, int *n_io, int unit) {
    if (unit != 0) return;
    EncPiecePlan pieces[ENC_MAX_PIECES];
    int count = enc_block_pieces(block, pieces, ENC_MAX_PIECES);
    int n = *n_io;
    for (int i = 0; i < count; i++) enc_place_piece(acc, &n, &pieces[i]);
    EncBlock info;
    enc_block_info(block, &info);
    if (info.kind == ENC_BLOCK_ENCOUNTER) enc_place_lapidas(acc, &n, block);
    *n_io = n;
}
#else
static void plan_unit(int32_t block, PlanItem *acc, int *n_io, int unit) {
    int n = *n_io;
    int kinds[2];
    static int cx[160], cy[160];
    for (int s = 0; s < 2; s++) kinds[s] = (int)(plan_pick(2 * block + s, S_SCREEN_TYPE, 0) & 1u);
    if (unit < 2) {
        int s = unit;
        int32_t sidx = 2 * block + s;
        int top = s * STRIP_SCREEN_TILES;
        plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_COLUMNA_ENTERA, 7, top + 9, 0, STRIP_BLOCK_TILES, 1);
        plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_COLUMNA_ENTERA, 51, top + 9, 0, STRIP_BLOCK_TILES, 1);
        if (kinds[s]) {
            plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_RELICARIO, 28, top + 9, 0, STRIP_BLOCK_TILES, 0);
            plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_SANTO, 16, top + 9, 0, STRIP_BLOCK_TILES, 0);
            plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_SANTO, 40, top + 9, 0, STRIP_BLOCK_TILES, 0);
        } else {
            int lx = (plan_pick(sidx, S_BENCH_LX, 0) & 1u) ? 16 : 19;
            int ly = top + ((plan_pick(sidx, S_BENCH_LY, 0) & 1u) ? 8 : 0);
            int ry = top + ((plan_pick(sidx, S_BENCH_RY, 0) & 1u) ? 8 : 0);
            plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_BANCO_GRUPO4, lx, ly, 0, STRIP_BLOCK_TILES, 0);
            plan_try(acc, &n, PLAN_CAT_STRUCT, STRIP_PIECE_BANCO_GRUPO4, 35, ry, 0, STRIP_BLOCK_TILES, 0);
        }
    } else if (unit < 4) {
        int s = unit - 2;
        int32_t sidx = 2 * block + s;
        int top = s * STRIP_SCREEN_TILES;
        int row_hi = top + STRIP_SCREEN_TILES;
        static const uint8_t lapida_ids[4] = { STRIP_PIECE_LAPIDA_3X2_CRUZ, STRIP_PIECE_LAPIDA_3X2_CAB,
                                               STRIP_PIECE_LAPIDA_2X1_CRUZ, STRIP_PIECE_LAPIDA_2X1_CAB };
        int nsingle = (int)(plan_pick(sidx, S_LAP_N, 0) % 3u);
        for (int i = 0; i < nsingle; i++) {
            int y = top + (int)(plan_pick(sidx, S_LAP_POS, (uint32_t)i) % 13u);
            int x0 = 7 + ((((2 * y) & 3) + 1) & 3);
            int n_pos = (41 - x0) / 4 + 1;
            int x = x0 + 4 * (int)(plan_pick(sidx, S_LAP_POS, 16u + (uint32_t)i) % (uint32_t)n_pos);
            plan_try(acc, &n, PLAN_CAT_LAP, lapida_ids[plan_pick(sidx, S_LAP_VAR, (uint32_t)i) % 4u],
                     x, y, top, row_hi, 0);
        }
        if (plan_pick(sidx, S_LAP_GRP, 0) % 100u < 20u) {
            int len = 4 + (int)(plan_pick(sidx, S_LAP_GLEN, 0) % 5u);
            int y0 = top + (len - 1) + (int)(plan_pick(sidx, S_LAP_GPOS, 0) % (uint32_t)(14 - len));
            int x0b = 7 + ((((2 * y0) & 3) + 1) & 3);
            int x_last_max = 41 - 2 * (len - 1);
            if (x0b <= x_last_max) {
                int n_pos = (x_last_max - x0b) / 4 + 1;
                int x0 = x0b + 4 * (int)(plan_pick(sidx, S_LAP_GPOS, 32u) % (uint32_t)n_pos);
                uint8_t id = (plan_pick(sidx, S_LAP_GVAR, 0) % 2u) ? STRIP_PIECE_LAPIDA_2X1_CAB
                                                                   : STRIP_PIECE_LAPIDA_2X1_CRUZ;
                for (int i = 0; i < len; i++)
                    plan_try(acc, &n, PLAN_CAT_LAP, id, x0 + 2 * i, y0 - i, top, row_hi, 0);
            }
        }
    } else {
        int s = (unit - 4) / 3;
        int part = (unit - 4) % 3;
        int32_t sidx = 2 * block + s;
        int top = s * STRIP_SCREEN_TILES;
        int row_hi = top + STRIP_SCREEN_TILES;
        if (part < 2) {
            int cx0 = part ? 51 : 7;
            int want = 1 + (int)(plan_pick(sidx, S_VELA_N, (uint32_t)part) % 2u);
            int ncand = vela_cands(cx, cy, cx0 - 3, cx0 + 3, top);
            pick_velas(acc, &n, sidx, S_VELA_PICK, (uint32_t)part * 16u, cx, cy, ncand, want, top, row_hi);
        } else if (kinds[s]) {
            int want = 3 + (int)(plan_pick(sidx, S_REL_VN, 0) % 3u);
            int ncand = vela_cands(cx, cy, 28 - 5, 28 + 5, top);
            pick_velas(acc, &n, sidx, S_REL_PICK, 0, cx, cy, ncand, want, top, row_hi);
        }
    }
    *n_io = n;
}
#endif

// Accepted pieces of one block: all parts of plan_unit() in order.
static int plan_block(int32_t block, PlanItem *acc) {
    int n = 0;
    for (int unit = 0; unit < PLAN_UNITS; unit++) plan_unit(block, acc, &n, unit);
    return n;
}

// Band -> block and row offset of the band inside the block. Same map as band_block() in the baker.
static void band_to_block(int32_t band, int32_t *block, int32_t *off) {
    if (band < 16) {
        *block = band / 3;
        *off = (band % 3) * STRIP_BAND_TILES;
        return;
    }
    int32_t b = band - 16;
    int32_t g = b / 6;
    int32_t k = b % 6;
    *block = -2 * (g + 1) + k / 3;
    *off = (k % 3) * STRIP_BAND_TILES;
}

static void packed_set_cell(uint8_t *collision, unsigned cell_y, unsigned cell_x, unsigned value) {
    if (cell_x > 0 && cell_x < STRIP_COLLISION_W - 1u)
        packed_collision_set(collision, cell_y * STRIP_COLLISION_W + cell_x, value);
}

// Write the part of a planned piece that falls inside the band whose first block row is `off`:
// its tiles, its footprint cells and its occlusion runs. Rows outside the band are dropped.
static void stamp_place_band(const BandSink *sink, const PlanItem *it, int32_t off,
                             int map_row, int collision_row) {
    const StripStamp *stamp = it->stamp;
    int rel = it->y - (int)off;                       // piece top row, band-local
    if (rel >= 0 && rel < STRIP_BAND_TILES && piece_is_devout(it->piece_id) &&
        sink->devout && *sink->devout_count < STRIP_DEVOUT_MAX) {
        // Once per piece, in the band that holds its top row: footprint rectangle in window px.
        int x0 = it->x * 8, x1 = x0 + (int)stamp->w_tiles * 8;
        int y0 = (map_row + rel) * 8, y1 = y0 + (int)stamp->h_tiles * 8;
        if (stamp->num_foot_runs) {
            int fx0 = 255, fx1 = 0, fy0 = 255, fy1 = 0;
            for (unsigned ri = 0; ri < stamp->num_foot_runs; ri++) {
                const StripFootprintRun *run = &stamp->foot_runs[ri];
                if (run->x_cell < fx0) fx0 = run->x_cell;
                if (run->x_cell + run->length_cells > fx1) fx1 = run->x_cell + run->length_cells;
                if (run->y_cell < fy0) fy0 = run->y_cell;
                if (run->y_cell + 1 > fy1) fy1 = run->y_cell + 1;
            }
            x1 = it->x * 8 + fx1 * 4;
            x0 = it->x * 8 + fx0 * 4;
            y1 = (map_row + rel) * 8 + fy1 * 4;
            y0 = (map_row + rel) * 8 + fy0 * 4;
        }
        StripDevout *d = &sink->devout[(*sink->devout_count)++];
        d->x = (int16_t)((x0 + x1) / 2);
        d->y = (int16_t)((y0 + y1) / 2);
        d->hw = (int16_t)((x1 - x0) / 2);
        d->hh = (int16_t)((y1 - y0) / 2);
        d->kind = it->piece_id;
    }
    for (unsigned sy = 0; sy < stamp->h_tiles; sy++) {
        int ly = rel + (int)sy;
        if (ly < 0 || ly >= STRIP_BAND_TILES) continue;
        unsigned dst = (unsigned)(map_row + ly) * STRIP_W_TILES + (unsigned)it->x;
        unsigned src = sy * stamp->w_tiles;
        for (unsigned sx = 0; sx < stamp->w_tiles; sx++) {
            uint16_t tile = stamp->tiles[src + sx];
            if (tile != 0) sink->map[dst + sx] = tile;
        }
    }
    for (unsigned ri = 0; ri < stamp->num_foot_runs; ri++) {
        const StripFootprintRun *run = &stamp->foot_runs[ri];
        int cell_local = rel * 2 + (int)run->y_cell;  // cell row inside the band
        if (cell_local < 0 || cell_local >= STRIP_BAND_CELLS) continue;
        unsigned cell_y = (unsigned)collision_row + (unsigned)cell_local;
        if (cell_y >= STRIP_COLLISION_H - 1u) continue;
        unsigned first_cell = (unsigned)it->x * 2u + run->x_cell;
        for (unsigned cx = 0; cx < run->length_cells; cx++)
            packed_set_cell(sink->collision, cell_y, first_cell + cx, stamp->foot_value);
    }
    for (unsigned ri = 0; ri < stamp->num_depth_runs; ri++) {
        const StripDepthRun *run = &stamp->depth_runs[ri];
        int row_local = rel * 8 + (int)run->y_px;      // window pixel row inside the band
        if (row_local < 0 || row_local >= STRIP_BAND_TILES * 8 || !run->length) continue;
        unsigned rx = (unsigned)(it->x * 8 + run->x_px);
        if (rx >= STRIP_W_PX) continue;
        if (*sink->run_count >= sink->run_limit) {
            if (sink->run_dropped) (*sink->run_dropped)++;
            continue;
        }
        int base_px = map_row * 8 + rel * 8;
        DungeonOcclusionRun *dst = &sink->runs[(*sink->run_count)++];
        dst->x = (uint16_t)rx;
        dst->y = (uint16_t)(map_row * 8 + row_local);
        dst->length = (uint16_t)((rx + run->length > STRIP_W_PX) ? STRIP_W_PX - rx : run->length);
        dst->depth = (int16_t)(base_px + stamp->foot_anchor_y_px + run->depth_delta);
    }
}

// Sink for the parity harness: every planned piece of a block, in emission order.
#if STRIP_LAYOUT_DUMP
static void dump_block_plan(int32_t block, const PlanItem *acc, int n) {
    for (int cat = 0; cat < 3; cat++) {
        for (int i = 0; i < n; i++) {
            if (acc[i].cat != cat || !g_strip_layout_dump) continue;
            g_strip_layout_dump(block, acc[i].piece_id, acc[i].stamp->phase_col,
                                acc[i].stamp->phase_row, acc[i].x, acc[i].y);
        }
    }
}
#endif

#if ENCOUNTERS_PROTO
// Obstacles and the closed barrier of the block that owns this band, written into the collision rows
// (4 px cells). The barrier asks the encounter state, so a band built after it opened leaves it free.
static void band_apply_rects(const BandSink *sink, int32_t band, int collision_row) {
    int32_t block, off;
    band_to_block(band, &block, &off);
    EncRect rects[ENC_MAX_RECTS];
    int n = enc_block_rects(block, rects, ENC_MAX_RECTS);
    const int y0 = (int)off * 8, y1 = y0 + STRIP_BAND_PX;
    for (int i = 0; i < n; i++) {
        int ry0 = rects[i].y > y0 ? rects[i].y : y0;
        int ry1 = rects[i].y + rects[i].h < y1 ? rects[i].y + rects[i].h : y1;
        if (ry0 >= ry1) continue;
        unsigned value = (unsigned)enc_collision_value(rects[i].kind);
        for (int py = ry0; py < ry1; py += COLLISION_SCALE) {
            unsigned cell_y = (unsigned)(collision_row + (py - y0) / COLLISION_SCALE);
            for (int px = rects[i].x; px < rects[i].x + rects[i].w; px += COLLISION_SCALE)
                packed_set_cell(sink->collision, cell_y, (unsigned)(px / COLLISION_SCALE), value);
        }
    }
}

// Lateral openings of every room that reaches the window: their wall tiles go black and their
// collision cells are freed. It runs after enforce_hard_edges()/enforce_edges_in(), which is what
// re-imposes the side walls on every commit and would otherwise close them again. Deterministic per
// block, so the same call after a rebase (with the new shift) reproduces them.
static void apply_room_openings(uint16_t *map, uint8_t *collision, int32_t shift) {
    // Everything above the last block of the room is black and solid (bodies and bullets).
    {
        const int top_px = enc_room_top_block() * ENC_BLOCK_H + (int)shift;
        for (int py = 0; py < top_px && py < STRIP_WIN_H_PX; py += 8)
            memset(map + (unsigned)(py / 8) * STRIP_W_TILES, 0, STRIP_MAP_ROW_BYTES);        // blank tiles: the void
        for (int py = 0; py < top_px && py < STRIP_COLLISION_H * COLLISION_SCALE - COLLISION_SCALE; py += COLLISION_SCALE)
            for (int px = 0; px < STRIP_W_TILES * 8; px += COLLISION_SCALE)
                packed_set_cell(collision, (unsigned)(py / COLLISION_SCALE), (unsigned)(px / COLLISION_SCALE), 3);
    }
    // The back wall of the room: a row of arches facing the camera, its base on the top line and the rest of the
    // 32-tile-wide piece going up; the lateral columns of the piece continue the side walls up to where they end. The
    // arch in the middle goes through (black behind: the void) when the room has an exit upwards; its crossing is the
    // threshold of the trigger in source/encounters_act1.c, so the wall is solid except for that gap.
    if (g_strip_kit.end_h_tiles != 0) {
        const int variant = enc_block_has_door(enc_room_top_block()) ? 1 : 0;
        const int top_px = enc_room_top_block() * ENC_BLOCK_H + (int)shift;
        const uint16_t *end = g_strip_kit.end_map[variant];
        for (int r = 0; r < g_strip_kit.end_h_tiles; r++) {
            const int py = top_px - (g_strip_kit.end_h_tiles - r) * 8;
            if (py < 0 || py >= STRIP_WIN_H_PX) continue;
            uint16_t *row = map + (unsigned)(py / 8) * STRIP_W_TILES;
            for (int c = 0; c < g_strip_kit.end_w_tiles; c++) row[ENC_CAM_X / 8 + c] = end[r * g_strip_kit.end_w_tiles + c];
        }
        if (variant) {      // the gap of the through arch is walkable (its mouth is 26 px wide, centred on the nave axis)
            for (int py = top_px - 3 * COLLISION_SCALE * 2; py < top_px; py += COLLISION_SCALE) {
                if (py < 0 || py >= STRIP_COLLISION_H * COLLISION_SCALE - COLLISION_SCALE) continue;
                for (int px = ENC_FLOOR_X + ENC_FLOOR_W / 2 - ARPG_ROOM_DOOR_HALF_W_PX; px < ENC_FLOOR_X + ENC_FLOOR_W / 2 + ARPG_ROOM_DOOR_HALF_W_PX; px += COLLISION_SCALE)
                    packed_set_cell(collision, (unsigned)(py / COLLISION_SCALE), (unsigned)(px / COLLISION_SCALE), 0);
            }
        }
    }
    // The room is at most 3 blocks (-128..8 is a safe sweep); enc_room_openings() drops the blocks that are not its own.
    for (int block = -8; block <= 8; block++) {
        const int top = block * ENC_BLOCK_H + shift;
        if (top + ENC_BLOCK_H <= 0 || top >= STRIP_WIN_H_PX) continue;
        EncRoomOpening ops[2];
        const int n_ops = enc_room_openings(block, ops, 2);
        for (int oi = 0; oi < n_ops; oi++) {
            const EncRoomOpening op = ops[oi];
            const int y0 = top + op.y;
            const int tx0 = op.x / 8, tx1 = (op.x + op.w) / 8;
            // Two modules of the wall are missing here (the hole is op.h = 256 px of nave): the floor is cut in a straight line at
            // the inner face of the wall and the void lies beyond it. The kit paints, from 24 px above the hole, the cut face
            // (canto) of the module to the north with its real height, the void and the first rows of the module to the south; the
            // rest of that module is the wall as it was, which hides the hero through the occlusion stamp of the plan.
            const int right = op.x > ENC_CAM_X;
            for (int r = 0; r < g_strip_kit.hole_h_tiles; r++) {
                const int py = top - 24 + r * 8;          // the art window is block-relative: its rows -24..240 (the ground of the hole is 96..352)
                if (py < 0 || py >= STRIP_WIN_H_PX - COLLISION_SCALE) continue;
                uint16_t *row = map + (unsigned)(py / 8) * STRIP_W_TILES;
                for (int tx = tx0; tx < tx1; tx++) {
                    if (tx < 0 || tx >= STRIP_W_TILES) continue;
                    const int i = tx - tx0;
                    row[tx] = right ? (uint16_t)(g_strip_kit.hole_map[r * 3 + (tx1 - 1 - tx)] ^ 0x400) : g_strip_kit.hole_map[r * 3 + i];
                }
            }
            for (int py = y0; py < y0 + op.h; py += COLLISION_SCALE) {
                if (py < 0 || py >= STRIP_COLLISION_H * COLLISION_SCALE - COLLISION_SCALE) continue;
                for (int px = op.x; px < op.x + op.w; px += COLLISION_SCALE)
                    packed_set_cell(collision, (unsigned)(py / COLLISION_SCALE),
                                    (unsigned)(px / COLLISION_SCALE), 0);
            }
        }
    }
}
#endif

// False when the band takes no stamps (showcase build, the cleared bands at the start, no kit data).
static int stamp_band_enabled(int32_t band) {
#if defined(PROPS_SHOWCASE) && PROPS_SHOWCASE
    // Showcase build: strip_start() places one fixed exemplar of each physical prop instead.
    (void)band;
    return 0;
#else
    return !((band >= STRIP_INITIAL_BANDS - STRIP_START_CLEAR_BANDS && band < STRIP_INITIAL_BANDS) ||
             g_strip_kit.num_stamps == 0 ||
             g_strip_kit.stamps == 0 || g_strip_kit.floor_h_tiles == 0);
#endif
}

// The plan of a block is computed once, when the first of its three bands asks: the cache key is the
// block, and the plan is a pure function of (seed, block), so the preparation may fill it for the
// bands it builds ahead.
static void stamp_band_plan(int32_t band, int32_t *off) {
    int32_t block;
    band_to_block(band, &block, off);
    if (block != s_plan_block) {
        s_plan_n = plan_block(block, s_plan);
        s_plan_block = block;
    }
}

// Stamps of a band, in (category, plan index) order, at most `max_pieces` per call (0 = all). The
// cursor (cat, idx) lives with the caller; returns 1 when the band is complete. The order of the
// stamps is the one of the single call, so sliced and whole bands are identical.
static int stamp_band_slice(const BandSink *sink, int32_t off, int map_row, int collision_row,
                            int *cat_io, int *idx_io, int max_pieces) {
    int cat = *cat_io, i = *idx_io, placed = 0;
    for (; cat < 3; cat++, i = 0) {
        for (; i < s_plan_n; i++) {
            if (s_plan[i].cat != cat) continue;
            if (max_pieces && placed == max_pieces) {
                *cat_io = cat;
                *idx_io = i;
                return 0;
            }
            stamp_place_band(sink, &s_plan[i], off, map_row, collision_row);
            placed++;
        }
    }
    *cat_io = 3;
    *idx_io = 0;
    return 1;
}

static void stamp_band(const BandSink *sink, int32_t band, int map_row, int collision_row) {
    if (!stamp_band_enabled(band)) return;
    int32_t off;
    stamp_band_plan(band, &off);
    int cat = 0, idx = 0;
    stamp_band_slice(sink, off, map_row, collision_row, &cat, &idx, 0);
#if ENCOUNTERS_PROTO
    band_apply_rects(sink, band, collision_row);
#endif
}

#if STRIP_LAYOUT_DUMP
// Host-only parity harness hook: the plan of `num_blocks` blocks from `first_block`, dumped in
// emission order. Pure function of (seed, block): no arena, no band state.
void strip_layout_dump_blocks(uint32_t seed, int32_t first_block, int num_blocks) {
    s_seed = seed;
#if ENCOUNTERS_PROTO
    enc_init(seed);
#endif
    for (int i = 0; i < num_blocks; i++) {
        PlanItem acc[STRIP_BLOCK_MAX_PIECES];
        int n = plan_block(first_block + i, acc);
        dump_block_plan(first_block + i, acc, n);
    }
    s_plan_block = STRIP_PLAN_NONE;
}

const uint16_t *strip_layout_map(void) { return s_map; }
const uint8_t *strip_layout_collision(void) { return s_collision; }
const DungeonOcclusionRun *strip_layout_occlusion(uint32_t *count) {
    *count = s_occlusion_count;
    return s_runs_active;
}
const uint32_t *strip_layout_occlusion_row_start(void) { return s_row_active; }
#endif

// Floor rows of one band (the tiles and collision cells it repeats from the kit), into `sink`.
static void band_floor(const BandSink *sink, int32_t band, int map_row, int collision_row) {
    const unsigned map_period = g_strip_kit.map_h_tiles;
    const unsigned collision_period = (unsigned)g_strip_kit.floor_h_tiles * 2u;
    unsigned map_phase = (unsigned)((uint32_t)band * STRIP_BAND_TILES) % map_period;
    unsigned collision_phase = (unsigned)((uint32_t)band * STRIP_BAND_CELLS) % collision_period;

    for (unsigned row = 0; row < STRIP_BAND_TILES; row++) {
        const uint16_t *src = g_strip_kit.floor_map + map_phase * STRIP_W_TILES;
        uint16_t *dst = sink->map + (unsigned)(map_row + (int)row) * STRIP_W_TILES;
        memcpy(dst, src, STRIP_MAP_ROW_BYTES);
#if ENCOUNTERS_PROTO
        // The 24 px of wall left on each side of the 256 px view: the inner columns of the baked wall.
        for (int c = 0; c < 3; c++) {
            dst[ENC_CAM_X / 8 + c] = src[STRIP_WALL_TILES - 3 + c];
            dst[(ENC_FLOOR_X + ENC_FLOOR_W) / 8 + c] = src[STRIP_W_TILES - STRIP_WALL_TILES + c];
        }
#endif
        map_phase++;
        if (map_phase == map_period) map_phase = 0;
    }
    for (unsigned row = 0; row < STRIP_BAND_CELLS; row++) {
        const uint8_t *src = g_strip_kit.floor_collision + collision_phase * STRIP_COLLISION_ROW_BYTES;
        uint8_t *dst = sink->collision + (unsigned)(collision_row + (int)row) * STRIP_COLLISION_ROW_BYTES;
        memcpy(dst, src, STRIP_COLLISION_ROW_BYTES);
        collision_phase++;
        if (collision_phase == collision_period) collision_phase = 0;
    }
}

// One band: the floor copy of its rows plus its stamps, written into `sink` (window row numbering).
static void generate_band(const BandSink *sink, int32_t band, int map_row, int collision_row) {
    band_floor(sink, band, map_row, collision_row);
    stamp_band(sink, band, map_row, collision_row);
}

// Hard edges (DESIGN-ARCHIVE.md 6.9.1b): the wall columns of collision rows [0, row_end) and the whole
// bottom row. A commit passes only the rows it rewrote: the others already carry their walls.
static void enforce_edges_in(uint8_t *collision, unsigned row_start, unsigned row_end) {
    for (unsigned row = row_start; row < row_end; row++) {
        unsigned base = row * STRIP_COLLISION_W;
        for (unsigned x = 0; x < STRIP_WALL_L_CELLS; x++) packed_collision_set(collision, base + x, 3);
        for (unsigned x = STRIP_WALL_R_FROM; x < STRIP_COLLISION_W; x++) packed_collision_set(collision, base + x, 3);
    }
}

static void enforce_bottom_in(uint8_t *collision) {
    unsigned bottom = (STRIP_COLLISION_H - 1u) * STRIP_COLLISION_W;
    for (unsigned x = 0; x < STRIP_COLLISION_W; x++)
        packed_collision_set(collision, bottom + x, 3);
}

static void enforce_hard_edges(unsigned row_end) {
    enforce_edges_in(s_collision, 0, row_end);
    enforce_bottom_in(s_collision);
}

// Row of a run, clamped to the tail bucket STRIP_WIN_H_PX (runs outside the window never occur).
#if ENCOUNTERS_PROTO
// The wall that stood where a lateral opening is cut is gone: its occlusion runs (the original wall of those rows) must not hide
// anyone there, because the map no longer holds that wall. The runs of the module to the south (from the end of the void down)
// stay: they are the ones that hide the hero behind it.
static void drop_opening_runs(void) {
    uint32_t keep = 0;
    for (uint32_t i = 0; i < s_occlusion_count; i++) {
        const DungeonOcclusionRun r = s_occlusion_runs[i];
        int drop = 0;
        for (int block = -8; block <= 8 && !drop; block++) {
            EncRoomOpening ops[2];
            const int n_ops = enc_room_openings(block, ops, 2);
            const int top = block * ENC_BLOCK_H;
            for (int oi = 0; oi < n_ops; oi++) {
                const int y0 = top + ops[oi].y;
                if ((int)r.y >= top - 24 && (int)r.y < y0 + ops[oi].h - 112 &&
                    (int)r.x < ops[oi].x + ops[oi].w && (int)r.x + (int)r.length > ops[oi].x) drop = 1;
            }
        }
        if (!drop) s_occlusion_runs[keep++] = r;
    }
    s_occlusion_count = keep;
}
#endif

static uint32_t occlusion_bucket(uint16_t y) {
    return y < STRIP_WIN_H_PX ? y : STRIP_WIN_H_PX;
}

// Stable (y, x) order: true when `a` must come after `b`.
static int occlusion_after(const DungeonOcclusionRun *a, const DungeonOcclusionRun *b) {
    return a->y > b->y || (a->y == b->y && a->x > b->x);
}

// Orders s_occlusion_runs by (y, x) in O(n + rows) for the bucket pass plus an insertion sort
// per row, stable for equal (y, x). s_occlusion_row_start[y] ends as the first index of row y.
// Used by strip_start() only: a rebase never sorts everything, it merges (see prep_* below).
static void rebuild_occlusion_index(void) {
    uint32_t *start = s_occlusion_row_start;
    const uint32_t n = s_occlusion_count;
    memset(start, 0, sizeof(s_occlusion_row_start));
    // Count per row into start[row + 1]; the tail bucket is not counted, it fills the rest.
    for (uint32_t i = 0; i < n; i++) {
        uint32_t b = occlusion_bucket(s_occlusion_runs[i].y);
        if (b < STRIP_WIN_H_PX) start[b + 1]++;
    }
    // Prefix sums: start[y] = number of runs in rows < y. Tail starts at start[STRIP_WIN_H_PX].
    for (uint32_t y = 1; y <= STRIP_WIN_H_PX; y++) start[y] += start[y - 1];
    // Place in input order (stable), using start[row] as the cursor of each row.
    for (uint32_t i = 0; i < n; i++) {
        uint32_t b = occlusion_bucket(s_occlusion_runs[i].y);
        s_occlusion_scratch[start[b]++] = s_occlusion_runs[i];
    }
    // The cursors now hold the end of each row: shift them back one slot to get the row starts.
    for (uint32_t y = STRIP_WIN_H_PX; y > 0; y--) start[y] = start[y - 1];
    start[0] = 0;
    // Insertion sort by x inside each row. Rows hold a handful of runs, and the input is already
    // nearly ordered, so each run moves only a few places. Strict '>' keeps equal keys in order.
    for (uint32_t i = 1; i < n; i++) {
        DungeonOcclusionRun cur = s_occlusion_scratch[i];
        uint32_t lo = start[occlusion_bucket(cur.y)];
        uint32_t j = i;
        while (j > lo && occlusion_after(&s_occlusion_scratch[j - 1], &cur)) {
            s_occlusion_scratch[j] = s_occlusion_scratch[j - 1];
            j--;
        }
        s_occlusion_scratch[j] = cur;
    }
    for (uint32_t i = 0; i < n; i++) s_occlusion_runs[i] = s_occlusion_scratch[i];
}

// ---- Incremental preparation of the next rebase (strip_prepare_step) ----------------------------
//
// A rebase depends only on the current window, s_seed and s_next_band, so the window it will
// produce can be built ahead in the reserve buffers, one bounded unit of work per call:
//   BANDS   ~6 calls per band: floor rows, then the stamps STRIP_PREP_PIECES at a time; generate band b into the top rows of the reserve map / collision (window rows
//                     0..95 and 0..191; the wall columns are enforced there at the end) and its runs, in emission order, into s_stage_new_runs.
//   PLAN    10 calls  per block, before its first band (two blocks per rebase): plan_unit() parts.
//   COUNT   chunks    per-row counts of the new runs (STRIP_PREP_CHUNK_RUNS per call).
//   PREFIX  1 call    prefix sums over the 768 new rows.
//   PLACE   chunks    stable scatter of the new runs into the reserve array; then the cursors
//                     are shifted back into row starts.
//   INSERT  chunks    insertion sort by x inside each row (the loop of rebuild_occlusion_index).
//   COPY    chunks    the surviving runs (a prefix of the active array, sorted by y) shifted by
//                     +768 in y and depth, after the new ones (STRIP_PREP_COPY_RUNS per call).
//   INDEX   1 call    row starts of the reserve: rows 0..767 from the scatter, rows 768..2048 are
//                     nn + the active row starts of y - 768.
//   FLOOR   10 calls  the surviving map / collision rows copied (shifted down) into the reserve below
//                     the new bands, then the bottom wall row: the reserve is the complete next window.
//   READY             the commit is pointer swaps (commit_prepared); nothing moves in that frame.
// The active window does not change until the commit, so the preparation never needs to be
// redone. strip_start() drops it (phase IDLE). A rebase that finds the preparation unfinished runs
// the remaining units in the same call: the same result, with the full cost in one frame.

static void prep_begin(void) {
    s_prep_kept = s_row_active[STRIP_KEEP_MAX_Y];      // runs of the active window that survive
    uint32_t room = STRIP_OCCLUSION_CAPACITY - s_prep_kept;
    s_stage_new_count = 0;
    s_stage_id++;
    s_stage_sink.map = s_map_res;
    s_stage_sink.collision = s_collision_res;
    s_stage_sink.runs = s_stage_new_runs;
    s_stage_sink.run_count = &s_stage_new_count;
    s_stage_sink.run_limit = room < STRIP_STAGE_RUNS_MAX ? room : STRIP_STAGE_RUNS_MAX;
    s_stage_sink.run_dropped = &s_stage_dropped;
    s_stage_sink.devout = s_devout_stage;
    s_stage_sink.devout_count = &s_devout_stage_n;
    s_devout_stage_n = 0;
    memset(s_row_reserve, 0, (STRIP_SHIFT_PX + 1u) * sizeof(uint32_t));
    s_prep_new = 0;
    s_prep_cursor = 0;
    s_prep_band_step = 0;
    s_prep_steps = 0;
    s_prep_phase = PREP_BANDS;
}

// The plan of a block is built by PLAN_UNITS calls of plan_unit() before the first band that needs
// it, so no call computes a whole plan (about 8 us on the host).
static void prep_plan(void) {
    plan_unit(s_prep_plan_block, s_plan, &s_prep_plan_n, (int)s_prep_plan_unit);
    if (++s_prep_plan_unit == PLAN_UNITS) {
        s_plan_n = s_prep_plan_n;
        s_plan_block = s_prep_plan_block;   // the cache now holds this block's plan
        s_prep_phase = PREP_BANDS;
    }
}

// One band takes 1 call for its floor rows plus ceil(pieces / STRIP_PREP_PIECES) calls for its stamps.
static void prep_band(void) {
    uint32_t b = s_prep_cursor;
    const int32_t band = s_next_band + (int32_t)b;
    int32_t block, off;
    band_to_block(band, &block, &off);
    if (block != s_plan_block) {
        s_prep_plan_block = block;
        s_prep_plan_unit = 0;
        s_prep_plan_n = 0;
        s_prep_phase = PREP_PLAN;
        return;
    }
    const int map_row = (int)(b * STRIP_BAND_TILES), collision_row = (int)(b * STRIP_BAND_CELLS);
    int done;
    if (s_prep_band_step == 0) {
        band_floor(&s_stage_sink, band, map_row, collision_row);
        s_prep_band_step = 1;
        s_prep_cat = 0;
        s_prep_idx = 0;
        done = !stamp_band_enabled(band);
    } else {
        done = stamp_band_slice(&s_stage_sink, off, map_row, collision_row,
                                &s_prep_cat, &s_prep_idx, STRIP_PREP_PIECES);
    }
    if (!done) return;
#if ENCOUNTERS_PROTO
    band_apply_rects(&s_stage_sink, band, collision_row);
#endif
    // The wall columns of this band's rows, so the reserve rows are final once the six bands exist.
    enforce_edges_in(s_collision_res, (unsigned)collision_row, (unsigned)collision_row + STRIP_BAND_CELLS);
    s_prep_band_step = 0;
    if (++s_prep_cursor == STRIP_PREP_STAGE_BANDS) {
        s_prep_cursor = 0;
        s_prep_phase = PREP_COUNT;
    }
}

static void prep_count(void) {
    uint32_t end = s_prep_cursor + STRIP_PREP_CHUNK_RUNS;
    if (end > s_stage_new_count) end = s_stage_new_count;
    for (uint32_t i = s_prep_cursor; i < end; i++) s_row_reserve[s_stage_new_runs[i].y + 1u]++;
    s_prep_cursor = end;
    if (end == s_stage_new_count) {
        s_prep_cursor = 0;
        s_prep_phase = PREP_PREFIX;
    }
}

static void prep_prefix(void) {
    for (uint32_t y = 1; y <= STRIP_SHIFT_PX; y++) s_row_reserve[y] += s_row_reserve[y - 1];
    if (s_stage_new_count > s_stage_peak) s_stage_peak = s_stage_new_count;
    s_prep_phase = PREP_PLACE;
}

static void prep_place(void) {
    uint32_t end = s_prep_cursor + STRIP_PREP_CHUNK_RUNS;
    if (end > s_stage_new_count) end = s_stage_new_count;
    for (uint32_t i = s_prep_cursor; i < end; i++) {
        const DungeonOcclusionRun *run = &s_stage_new_runs[i];
        s_runs_reserve[s_row_reserve[run->y]++] = *run;
    }
    s_prep_cursor = end;
    if (end == s_stage_new_count) {
        // The cursors now hold the end of each row: shift them back one slot to get the row starts.
        for (uint32_t y = STRIP_SHIFT_PX; y > 0; y--) s_row_reserve[y] = s_row_reserve[y - 1];
        s_row_reserve[0] = 0;
        s_prep_new = s_stage_new_count;
        s_prep_cursor = 0;
        s_prep_phase = PREP_INSERT;
    }
}

static void prep_insert(void) {
    const uint32_t n = s_prep_new;
    uint32_t i = s_prep_cursor < 1u ? 1u : s_prep_cursor;
    uint32_t end = i + STRIP_PREP_INSERT_RUNS;
    if (end > n) end = n;
    DungeonOcclusionRun *a = s_runs_reserve;
    for (; i < end; i++) {
        DungeonOcclusionRun cur = a[i];
        uint32_t lo = s_row_reserve[occlusion_bucket(cur.y)];
        uint32_t j = i;
        while (j > lo && occlusion_after(&a[j - 1], &cur)) {
            a[j] = a[j - 1];
            j--;
        }
        a[j] = cur;
    }
    s_prep_cursor = end;
    if (end >= n) {
        s_prep_cursor = 0;
        s_prep_phase = PREP_COPY;
    }
}

static void prep_copy(void) {
    uint32_t end = s_prep_cursor + STRIP_PREP_COPY_RUNS;
    if (end > s_prep_kept) end = s_prep_kept;
    const DungeonOcclusionRun *src = s_runs_active;
    DungeonOcclusionRun *dst = s_runs_reserve + s_prep_new;
    for (uint32_t k = s_prep_cursor; k < end; k++) {
        DungeonOcclusionRun run = src[k];
        run.y = (uint16_t)(run.y + STRIP_SHIFT_PX);
        run.depth += STRIP_SHIFT_PX;
        dst[k] = run;
    }
    s_prep_cursor = end;
    if (end == s_prep_kept) {
        s_prep_cursor = 0;
        s_prep_phase = PREP_INDEX;
    }
}

static void prep_index(void) {
    for (uint32_t y = STRIP_SHIFT_PX; y <= STRIP_WIN_H_PX; y++)
        s_row_reserve[y] = s_prep_new + s_row_active[y - STRIP_SHIFT_PX];
    s_prep_cursor = 0;
    s_prep_phase = PREP_FLOOR;
}

// Surviving rows of the active window into the reserve, shifted down by the rebase: the map in
// STRIP_FLOOR_MAP_SLICES slices, then the collision in STRIP_FLOOR_COL_SLICES (about 4-5 KB each).
static void prep_floor(void) {
    uint32_t u = s_prep_cursor;
    if (u < STRIP_FLOOR_MAP_SLICES) {
        const unsigned keep = (STRIP_MAP_H_TILES - STRIP_MAP_SHIFT_ROWS) * STRIP_MAP_ROW_BYTES;
        const unsigned chunk = keep / STRIP_FLOOR_MAP_SLICES;
        const unsigned off = u * chunk;
        const unsigned len = (u == STRIP_FLOOR_MAP_SLICES - 1u) ? keep - off : chunk;
        memcpy((uint8_t *)s_map_res + STRIP_MAP_SHIFT_ROWS * STRIP_MAP_ROW_BYTES + off,
               (const uint8_t *)s_map + off, len);
    } else {
        const unsigned keep = (STRIP_COLLISION_H - STRIP_COLLISION_SHIFT_ROWS) * STRIP_COLLISION_ROW_BYTES;
        const unsigned chunk = keep / STRIP_FLOOR_COL_SLICES;
        const unsigned off = (u - STRIP_FLOOR_MAP_SLICES) * chunk;
        const unsigned len = (u == STRIP_FLOOR_MAP_SLICES + STRIP_FLOOR_COL_SLICES - 1u) ? keep - off : chunk;
        memcpy(s_collision_res + STRIP_COLLISION_SHIFT_ROWS * STRIP_COLLISION_ROW_BYTES + off,
               s_collision + off, len);
    }
    if (++s_prep_cursor == STRIP_FLOOR_MAP_SLICES + STRIP_FLOOR_COL_SLICES) {
        enforce_bottom_in(s_collision_res);
        s_prep_cursor = 0;
        s_prep_phase = PREP_READY;
    }
}

// One unit of preparation work (the IDLE unit only starts the preparation).
static void prep_unit(void) {
    s_prep_steps++;
    switch (s_prep_phase) {
    case PREP_IDLE:   prep_begin(); break;
    case PREP_BANDS:  prep_band(); break;
    case PREP_PLAN:   prep_plan(); break;
    case PREP_COUNT:  prep_count(); break;
    case PREP_PREFIX: prep_prefix(); break;
    case PREP_PLACE:  prep_place(); break;
    case PREP_INSERT: prep_insert(); break;
    case PREP_COPY:   prep_copy(); break;
    case PREP_INDEX:  prep_index(); break;
    case PREP_FLOOR:  prep_floor(); break;
    default:          break;
    }
}

// Commit of a READY preparation: the window moves up by STRIP_SHIFT_PX. The reserve already holds
// the complete next window, so the floor arrays, the run arrays and the row indexes only swap
// roles; the Arena reads the new window from its next call on.
static int commit_prepared(void) {
    uint16_t *map = s_map;
    s_map = s_map_res;
    s_map_res = map;
    uint8_t *col = s_collision;
    s_collision = s_collision_res;
    s_collision_res = col;
    s_arena.map = s_map;
    s_arena.collision = s_collision;

    DungeonOcclusionRun *runs = s_runs_active;
    s_runs_active = s_runs_reserve;
    s_runs_reserve = runs;
    uint32_t *rows = s_row_active;
    s_row_active = s_row_reserve;
    s_row_reserve = rows;
    s_occlusion_count = s_prep_new + s_prep_kept;
    s_arena.occlusion_runs = s_runs_active;
    s_arena.occlusion_row_start = s_row_active;

    // Devout pieces: the survivors move down with the window, the new ones (already in window rows
    // 0..767) join them.
    uint32_t kept = 0;
    for (uint32_t i = 0; i < s_devout_active_n; i++) {
        StripDevout d = s_devout_active[i];
        d.y = (int16_t)(d.y + STRIP_SHIFT_PX);
        if (d.y - d.hh >= STRIP_WIN_H_PX) continue;
        s_devout_active[kept++] = d;
    }
    for (uint32_t i = 0; i < s_devout_stage_n && kept < STRIP_DEVOUT_MAX; i++)
        s_devout_active[kept++] = s_devout_stage[i];
    s_devout_active_n = kept;
    s_devout_stage_n = 0;

    s_next_band += STRIP_PREP_STAGE_BANDS;
    s_shift_total_px += STRIP_SHIFT_PX;
#if ENCOUNTERS_PROTO
    apply_room_openings(s_map, s_collision, s_shift_total_px);   // the walls of the fresh window do not re-close the openings
#endif
    s_prep_steps_last = s_prep_steps;
    s_prep_phase = PREP_IDLE;
    return STRIP_SHIFT_PX;
}

// Live window: where strip_start() writes its bands.
static BandSink live_sink(void) {
    BandSink sink = { s_map, s_collision, s_occlusion_runs, &s_occlusion_count,
                      STRIP_OCCLUSION_CAPACITY, 0, s_devout_active, &s_devout_active_n };
    return sink;
}

void strip_start(uint32_t seed) {
    s_seed = seed;
#if ENCOUNTERS_PROTO
    enc_init(seed);
    s_arena.player_y = STRIP_WIN_H_PX - 256;          // main.c moves the hero to the arrival point of the room (enc_room_arrival)
#endif
    s_next_band = 0;
    s_devout_active_n = 0;
    s_devout_stage_n = 0;
    s_shift_total_px = 0;
    s_occlusion_count = 0;
    s_plan_block = STRIP_PLAN_NONE;
    s_prep_phase = PREP_IDLE;
    s_stage_id++;
    s_map = s_map_a;
    s_collision = s_collision_a;
    s_map_res = s_map_b;
    s_collision_res = s_collision_b;
    s_arena.map = s_map;
    s_arena.collision = s_collision;
    s_runs_active = s_occlusion_runs;
    s_runs_reserve = s_occlusion_scratch;
    s_row_active = s_occlusion_row_start;
    s_row_reserve = s_stage_row_start;
    s_arena.occlusion_runs = s_occlusion_runs;
    s_arena.occlusion_row_start = s_occlusion_row_start;
    g_arena = &s_arena;
    s_kit_valid = 0;
    if (g_strip_kit.map_h_tiles == 0 || g_strip_kit.map_h_tiles > STRIP_MAP_H_TILES ||
        ((STRIP_BAND_TILES % g_strip_kit.map_h_tiles) != 0 &&
         (g_strip_kit.map_h_tiles % STRIP_BAND_TILES) != 0) ||
        g_strip_kit.floor_h_tiles == 0 || g_strip_kit.floor_h_tiles > STRIP_BAND_TILES ||
        !g_strip_kit.floor_map || !g_strip_kit.floor_collision || !g_strip_kit.palette ||
        !g_strip_kit.tiles) {
        memset(s_map, 0, sizeof(s_map_a));
        memset(s_collision, 0, sizeof(s_collision_a));
        memset(s_occlusion_row_start, 0, sizeof(s_occlusion_row_start));
        s_arena.occlusion_runs = 0;
        s_arena.num_tiles = 1;
        s_arena.palette = s_fallback_palette;
        s_arena.tiles = s_fallback_tile;
        enforce_hard_edges(STRIP_COLLISION_H);
        return;
    }
    s_kit_valid = 1;

    BandSink sink = live_sink();
    for (int band = 0; band < STRIP_MAP_H_TILES / STRIP_BAND_TILES; band++) {
        generate_band(&sink, band, band * STRIP_BAND_TILES, band * STRIP_BAND_CELLS);
        s_next_band = band + 1;
    }
#if ENCOUNTERS_PROTO
    drop_opening_runs();
#endif
    rebuild_occlusion_index();
    enforce_hard_edges(STRIP_COLLISION_H);
#if ENCOUNTERS_PROTO
    apply_room_openings(s_map, s_collision, 0);
#endif
    s_arena.num_tiles = g_strip_kit.num_tiles + s_room_extra_tiles;
    s_arena.palette = g_strip_kit.palette;
    s_arena.tiles = g_strip_kit.tiles;
}

void strip_prepare_step(int player_y_px) {
#if ENCOUNTERS_PROTO
    (void)player_y_px;
    return;                      // a room always fits the first window: the strip never advances
#endif
    if (g_arena != &s_arena || !s_kit_valid || s_prep_phase == PREP_READY) return;
    if (player_y_px >= STRIP_REBASE_TOP_PX + STRIP_PREPARE_MARGIN_PX) return;
    prep_unit();
}

int strip_rebase_if_needed(int player_y_px) {
#if ENCOUNTERS_PROTO
    (void)player_y_px;
    return 0;                    // a room always fits the first window: the strip never advances
#endif
    if (g_arena != &s_arena || !s_kit_valid || player_y_px >= STRIP_REBASE_TOP_PX) return 0;
    // Units the preparation has not reached yet run now: same result, the full cost in this call.
    while (s_prep_phase != PREP_READY) prep_unit();
    return commit_prepared();
}

// Nav staging (main.c -> nav_stage_step): once the six new bands exist, the reserve rows 0..191 are
// final, so the walkability of the nodes of the next window can be computed ahead. The Arena is
// pointed at those rows for the duration of the call and restored by strip_stage_leave().
static const uint8_t *s_saved_collision;
static uint16_t s_saved_collision_h;

uint32_t strip_stage_id(void) { return s_stage_id; }

int strip_stage_enter(void) {
    if (g_arena != &s_arena || !s_kit_valid || s_prep_phase < PREP_COUNT) return 0;
    s_saved_collision = s_arena.collision;
    s_saved_collision_h = s_arena.collision_h;
    s_arena.collision = s_collision_res;
    s_arena.collision_h = STRIP_COLLISION_SHIFT_ROWS;
    return 1;
}

void strip_stage_leave(void) {
    s_arena.collision = s_saved_collision;
    s_arena.collision_h = s_saved_collision_h;
}

int32_t strip_shift_total_px(void) { return s_shift_total_px; }

int strip_devout_in_band(int y_lo, int y_hi, StripDevout *out, int max) {
    if (g_arena != &s_arena || !s_kit_valid) return 0;
    int n = 0;
    for (uint32_t i = 0; i < s_devout_active_n && n < max; i++) {
        const StripDevout *d = &s_devout_active[i];
        if (d->y >= y_lo && d->y <= y_hi) out[n++] = *d;
    }
    return n;
}
int strip_start_x(void) { return STRIP_W_PX / 2; }
int strip_start_y(void) { return STRIP_WIN_H_PX - 256; }
int strip_height_m(int player_y_px) {
    int32_t height_px = strip_start_y() + strip_shift_total_px() - player_y_px;
    if (height_px <= 0) return 0;
    return (int)(((height_px / STRIP_PIXELS_PER_METER_100X) * 100) +
                 ((height_px % STRIP_PIXELS_PER_METER_100X) * 100) / STRIP_PIXELS_PER_METER_100X);
}
const Arena *strip_arena(void) { return &s_arena; }

#if ENCOUNTERS_PROTO
// Rewrites a rectangle of the live collision (window px) and, when a rebase is being prepared, the same rows
// of the reserve window (shifted down by the rebase), so an opened barrier survives the commit.
static void fill_collision_in(uint8_t *collision, int x, int y, int w, int h, unsigned value) {
    for (int py = y; py < y + h; py += COLLISION_SCALE) {
        if (py < 0 || py >= STRIP_WIN_H_PX - COLLISION_SCALE) continue;
        for (int px = x; px < x + w; px += COLLISION_SCALE)
            packed_set_cell(collision, (unsigned)(py / COLLISION_SCALE), (unsigned)(px / COLLISION_SCALE), value);
    }
}

void strip_collision_fill_win(int x, int y, int w, int h, int value) {
    if (g_arena != &s_arena || !s_kit_valid) return;
    fill_collision_in(s_collision, x, y, w, h, (unsigned)value);
    if (s_prep_phase != PREP_IDLE) fill_collision_in(s_collision_res, x, y + STRIP_SHIFT_PX, w, h, (unsigned)value);
}
#endif
