#include "encounters_act1.h"

// Translation unit never empty (ISO C) when ENCOUNTERS_PROTO=0.
typedef int encounters_act1_translation_unit_not_empty;

#if ENCOUNTERS_PROTO

#include <string.h>
#include "encounters.h"
#include "boss.h"
#include "campanero_boss.h"
#include "campanero_boss_text.h"
#include "campanero_sprite.h"
#include "hwshadow.h"
#include "sfx_voice_len.h"
#include "collision.h"
#include "enemy_ai.h"
#include "groundfx.h"
#include "navfield.h"
#include "strip.h"
#include "strip_kit.h"
#include "upgrades.h"
#include "player_sprite.h"
#include "chars_pool.h"
#include "enc_relic_gfx.h"
#include "demo_rogue.h"
#include "dmg_numbers.h"

#include "encounters_act1_tables.h"
#include "encounters_act1_hp.h"

#if ENC_BOT
volatile EncDebug g_enc_debug = { .auto_pick = 2, .seed = 1,
                                  .bot_reaction = 15, .bot_aim_err = 6, .bot_ojo_delay = 20,
#if DEMO_ROGUE
                                  .god = 1,        // demo-rogue bot: invulnerable, so it can walk the 50 screens
#endif
                                };   // human-like bot, cards at random, seed 1
#elif ENC_START_BOSS
volatile EncDebug g_enc_debug = { .start_boss = 1 };   // console test build: every act (and every retry) starts at the boss
#else
volatile EncDebug g_enc_debug;
#endif
volatile EncStats g_enc_stats;

// ---------------------------------------------------------------------------
// Act plan: which plant, tier and mirror each encounter has. Pure function of the seed.
// ---------------------------------------------------------------------------

#if DEMO_ROGUE
#define ENC_STAGES DEMO_STAGES              // demo: 50 screens, bosses on 25 and 50
#define ENC_FIRST_BOSS (DEMO_BOSS_1 - 1)    // stage 25 (0-based index 24)
#else
#define ENC_STAGES 15                       // 3 acts x 5 stages (4 encounters + 1 boss each)
#define ENC_FIRST_BOSS 4                    // stage 5 (0-based index 4)
#endif
#define ENC_BOSS (ENC_STAGES - 1)           // final boss stage (0-based index 14, demo 49)
#define ENC_FIRST_BLOCK 3                   // block of the first encounter; blocks above 3 are the cleared start
#define ENC_BOSS_HP_MARK 1

#if DEMO_ROGUE
static const int8_t s_boss_ks[3] = { DEMO_BOSS_1 - 1, DEMO_BOSS_2 - 1, -1 };
static int is_boss_stage(int k) { return k == DEMO_BOSS_1 - 1 || k == DEMO_BOSS_2 - 1; }
static int boss_slot_of_stage(int k) { return k == DEMO_BOSS_1 - 1 ? 0 : k == DEMO_BOSS_2 - 1 ? 1 : -1; }
static int enc_idx_of_stage(int k) { return k < DEMO_BOSS_1 - 1 ? k : k - 1; }
#else
static const int8_t s_boss_ks[3] = { 4, 9, 14 };
static int is_boss_stage(int k) { return k == 4 || k == 9 || k == 14; }
static int boss_slot_of_stage(int k) { return k == 4 ? 0 : k == 9 ? 1 : k == 14 ? 2 : -1; }
static int enc_idx_of_stage(int k) {
    if (k < 4) return k;
    if (k < 9) return k - 1;
    return k - 2;
}
#endif

static int s_first_block = ENC_FIRST_BLOCK;   // moves down the strip with start_boss so the boss room is the first block
static int s_active_boss_k = ENC_FIRST_BOSS;  // stage index (4, 9, or 13) of the active boss fight
static uint32_t s_seed;
static uint8_t s_plant[ENC_PLAN_N];
static uint8_t s_mirror[ENC_PLAN_N];
static uint8_t s_tier[ENC_PLAN_N];           // tier of each encounter (s_tier_of, with the debug force applied)

typedef struct {
    uint8_t spawned, awake, cleared, wave2_done, barrier_open, back_closed, verja_opening, verja_lift, back_lift;
} EncRuntime;
static EncRuntime s_rt[ENC_STAGES];
enum { RELIC_KIND_NONE = 0, RELIC_KIND_CORRIDOR, RELIC_KIND_BOSS_GOLD, RELIC_KIND_ALTAR };
static uint8_t s_relic_broken[ENC_STAGES];
static int16_t s_relic_damage[ENC_STAGES];
static uint8_t s_boss_relic_broken[3];
static int16_t s_boss_relic_damage[3];
static uint8_t s_relic_kind;                // RELIC_KIND_* of the target in front of the hero
static int s_relic_k = -1;                  // stage/corridor index of the target, -1 none
static int s_relic_x, s_relic_y;
static int s_relicarios;
static int s_victory;
static int s_boss_locked;                   // the bottom barrier of the boss room is closed (boss mode)
static int s_deaths;
static int s_was_dead;
static int s_fx_timer, s_fx_x, s_fx_y;      // little ring where a relicario broke

static uint32_t hash32(uint32_t v) {
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

static uint32_t pick_hash(int slot, int salt) {
    return hash32(s_seed ^ ((uint32_t)slot * 0x9e3779b9u) ^ ((uint32_t)salt * 0x85ebca6bu) ^ 0x454e4331u);
}

#if !DEMO_ROGUE
// Plant of each encounter: never the same twice in a row, at most twice per act, and a plant that comes
// back does so in another tier. Depth-first search with a hashed candidate order (12 slots, 6 plants).
static int assign_plants(int slot, uint8_t *count, uint8_t *first_tier) {
    if (slot == ENC_PLAN_N) return 1;
    const int tier = s_tier[slot];
    int order[ENC_PLANT_COUNT];
    for (int i = 0; i < ENC_PLANT_COUNT; i++) order[i] = i;
    for (int i = ENC_PLANT_COUNT - 1; i > 0; i--) {            // hashed shuffle
        int j = (int)(pick_hash(slot, i) % (uint32_t)(i + 1));
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int i = 0; i < ENC_PLANT_COUNT; i++) {
        int p = order[i];
        if (slot > 0 && s_plant[slot - 1] == p) continue;
        if (count[p] >= 2) continue;
        if (count[p] == 1 && first_tier[p] == tier) continue;
        s_plant[slot] = (uint8_t)p;
        if (count[p] == 0) first_tier[p] = (uint8_t)tier;
        count[p]++;
        if (assign_plants(slot + 1, count, first_tier)) return 1;
        count[p]--;
    }
    return 0;
}
#endif

#if DEMO_ROGUE
// Demo plan: a plant per screen (never the same twice in a row, hashed) and the tier of demo_stage_tier().
static void demo_assign_plants(void) {
    for (int e = 0; e < ENC_PLAN_N; e++) {
        const int stage = (e < DEMO_BOSS_1 - 1 ? e : e + 1) + 1;                    // screen number 1..50 of this encounter
        s_tier[e] = (uint8_t)demo_stage_tier(stage);
        int p = (int)(pick_hash(e, 7) % ENC_PLANT_COUNT);
        if (e > 0 && p == s_plant[e - 1]) p = (p + 1 + (int)(pick_hash(e, 8) % (ENC_PLANT_COUNT - 1))) % ENC_PLANT_COUNT;
        s_plant[e] = (uint8_t)p;
    }
}
#endif

static void boss_set_barriers(int closed);
static void boss_spawn_escort(EnemyType type, int floor_x);

// Sheet of the Abanderado (DESIGN.md 6.13.7). The three phases share the escort of the prototype: 2 Ojos and 1 Cireneo,
// one that falls comes back from the top ~4 s later.
static const BossEscortDef s_abanderado_escort[] = {
    { ENEMY_TYPE_SHOOTER, 2, 240, { 40, 168 } },
    { ENEMY_TYPE_CHARGER, 1, 240, { 104, 104 } },
};
static const BossDef s_abanderado_def = {
    .enemy_type = ENEMY_TYPE_ABANDERADO,
    .name = "EL ABANDERADO",
    .title = "Capitán Íñigo Albar",
    .line_intro = "«Mientras el asta siga en pie,\nnadie se retira.»",
    .line_defeat = "«El asta ha caído.»",
    .sfx_intro = SND_ABANDERADO_INTRO,
    .sfx_defeat = SND_ABANDERADO_DEFEAT,
    .voice_intro_frames = SFX_VOICE_VBLANKS_ABANDERADO_INTRO,
    .voice_defeat_frames = SFX_VOICE_VBLANKS_ABANDERADO_DEFEAT,
    .n_phases = 3,
    .phase_pct = { 100, 66, 33 },
    .n_escort = { 2, 2, 2 },
    .escort = { s_abanderado_escort, s_abanderado_escort, s_abanderado_escort },
};

// Sheet of the Campanero de Animas (DESIGN-ARPG.md 9, ported from the demo-rogue build). Posts in floor coordinates of the boss
// block (see s_campanero_pieces). The demo escort has no healer: Ojo + Cireneo, then two Ojos + Cireneo.
#define CAMP_BOSS_X 104                      // the bell hangs centre-up, in the open
#define CAMP_BOSS_Y 70
#define CAMP_OJO_X 20                        // fixed post of the Ojo, on the left side; he respawns here
#define CAMP_OJO_Y 250
static const BossEscortDef s_campanero_escort_1[] = {
    { ENEMY_TYPE_SHOOTER, 1, 720, { CAMP_OJO_X, CAMP_OJO_X } },
    { ENEMY_TYPE_CHARGER, 1, 900, { 104, 104 } },
};
static const BossEscortDef s_campanero_escort_2[] = {
    { ENEMY_TYPE_SHOOTER, 1, 720, { CAMP_OJO_X, CAMP_OJO_X } },
    { ENEMY_TYPE_SHOOTER, 1, 720, { 168, 168 } },
    { ENEMY_TYPE_CHARGER, 1, 900, { 104, 104 } },
};
static const BossDef s_campanero_def = {
    .enemy_type = ENEMY_TYPE_CAMPANERO,
    .name = CAMPANERO_BOSS_NAME,
    .title = CAMPANERO_BOSS_TITLE,
    .line_intro = CAMPANERO_BOSS_LINE_INTRO,
    .line_defeat = CAMPANERO_BOSS_LINE_DEFEAT,
    .sfx_intro = CAMPANERO_BOSS_SFX_INTRO,
    .sfx_defeat = CAMPANERO_BOSS_SFX_DEFEAT,
    .voice_intro_frames = CAMPANERO_BOSS_VOICE_INTRO_FRAMES,
    .voice_defeat_frames = CAMPANERO_BOSS_VOICE_DEFEAT_FRAMES,
    .n_phases = 3,
    .phase_pct = { 100, 66, 33 },
    .n_escort = { 2, 3, 3 },
    .escort = { s_campanero_escort_1, s_campanero_escort_2, s_campanero_escort_2 },
};
// His room: 5 columns in staggered rows and 2 statues at the sides (they stop the tolls' rings and shelter the hero).
// Nominal top-left of each piece in block px (the compositor snaps them to the nearest legal phase of the kit).
static const EncPieceDef s_campanero_pieces[] = {
    { STRIP_PIECE_COLUMNA_ENTERA, 32, 140 },
    { STRIP_PIECE_COLUMNA_ENTERA, 144, 140 },
    { STRIP_PIECE_COLUMNA_ENTERA, 88, 208 },
    { STRIP_PIECE_COLUMNA_ENTERA, 32, 276 },
    { STRIP_PIECE_COLUMNA_ENTERA, 144, 276 },
    { STRIP_PIECE_SANTO, 0, 196 },
    { STRIP_PIECE_SANTO_DER, 160, 196 },
};
static const EncEnemyDef s_campanero_enemies[] = {
    { ENC_E_CAMPANERO, ENC_S_AWAKE, CAMP_BOSS_X, CAMP_BOSS_Y },
    { ENC_E_OJO, ENC_S_AWAKE, CAMP_OJO_X, CAMP_OJO_Y },
    { ENC_E_CIRENEO, ENC_S_AWAKE, 104, 150 },
};

// Which boss the boss stages bring: the Abanderado unless the stage plan asked for the Campanero (enc_boss_campanero_setup).
static const BossDef *s_boss_def = &s_abanderado_def;
static const EncEnemyDef *s_boss_roster = s_boss_enemies;
static int s_boss_roster_n = (int)(sizeof(s_boss_enemies) / sizeof(s_boss_enemies[0]));
static int s_campanero_boss;

static int is_boss_type(int t) { return t == ENEMY_TYPE_ABANDERADO || t == ENEMY_TYPE_CAMPANERO; }

#if DEMO_ROGUE
// Boss of the boss stage `stage` (1..50): the Campanero on DEMO_BOSS_1, the Abanderado on DEMO_BOSS_2. Selecting him
// also sets the enemy roster and his life; the room art is prepared by demo_art_prepare_stage().
static const BossDef *demo_boss_for_stage(int stage) {
    if (stage == DEMO_BOSS_1) {
        s_campanero_boss = 1;
        s_boss_def = &s_campanero_def;
        s_boss_roster = s_campanero_enemies;
        s_boss_roster_n = (int)(sizeof(s_campanero_enemies) / sizeof(s_campanero_enemies[0]));
        g_enemy_tuning[ENEMY_TYPE_CAMPANERO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : CAMPANERO_BOSS_HP;
    } else {
        s_campanero_boss = 0;
        s_boss_def = &s_abanderado_def;
        s_boss_roster = s_boss_enemies;
        s_boss_roster_n = (int)(sizeof(s_boss_enemies) / sizeof(s_boss_enemies[0]));
    }
    return s_boss_def;
}
#endif

static void room_art_prepare_act(void);
#if DEMO_ROGUE
static void demo_art_prepare_stage(int k);
#endif

static int s_start_k;   // screens (0-based) already won at the start: start_boss = up to the first boss; demo: DEMO_START_STAGE - 1

int enc_start_up_px(void) { return s_start_k > 0 ? 156 : 4 * g_enc_debug.start_up4; }   // hero ~100 px under the boss room's bottom edge

void enc_init(uint32_t seed) {
    s_seed = seed ? seed : 1u;
    for (int i = 0; i < ENC_COUNT; i++) s_tier[i] = s_tier_of[i];
#if DEMO_ROGUE
    s_start_k = g_enc_debug.start_boss ? ENC_FIRST_BOSS : DEMO_START_STAGE - 1;
#else
    s_start_k = g_enc_debug.start_boss ? ENC_FIRST_BOSS : 0;
#endif
    // Lives of the act (DESIGN.md 6.13.6): two beams for an Exvoto, three for the Ojo and the Cireneo.
    g_enemy_tuning[ENEMY_TYPE_EXVOTO].max_hp = ENC_HP_EXVOTO;
    g_enemy_tuning[ENEMY_TYPE_MONAGUILLO].max_hp = ENC_HP_MONAGUILLO;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].max_hp = ENC_HP_CIRENEO;
    g_enemy_tuning[ENEMY_TYPE_SHOOTER].max_hp = ENC_HP_OJO;
#if DEMO_ROGUE
    g_enemy_tuning[ENEMY_TYPE_ABANDERADO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : ENC_HP_ABANDERADO * DEMO_ABANDERADO_HP_PCT / 100;
#else
    g_enemy_tuning[ENEMY_TYPE_ABANDERADO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : ENC_HP_ABANDERADO;
#endif
    // The Cireneo of v2: it chases below the hero's pace so the player can break away and charge the beam,
    // telegraphs 0.75 s and then charges very fast.
    g_enemy_tuning[ENEMY_TYPE_CHARGER].speed = 105;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].telegraph_duration = 45;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].charge_speed = 1000;
#if DEMO_ROGUE
    demo_assign_plants();
#else
    uint8_t count[ENC_PLANT_COUNT] = {0};
    uint8_t first_tier[ENC_PLANT_COUNT] = {0};
    if (!assign_plants(0, count, first_tier)) {                 // cannot happen with 6 plants; keep the game playable
        for (int i = 0; i < ENC_COUNT; i++) s_plant[i] = (uint8_t)(i % ENC_PLANT_COUNT);
    }
#endif
    for (int i = 0; i < ENC_PLAN_N; i++) s_mirror[i] = (uint8_t)(pick_hash(i, 99) & 1u);
    if (g_enc_debug.force_plant > 0 && g_enc_debug.force_plant <= ENC_PLANT_COUNT) {   // debug: the first encounter on demand
        s_plant[0] = (uint8_t)(g_enc_debug.force_plant - 1);
        s_mirror[0] = 0;
        if (g_enc_debug.force_tier > 0 && g_enc_debug.force_tier <= 3) s_tier[0] = (uint8_t)(g_enc_debug.force_tier - 1);
    }
    s_boss_def = &s_abanderado_def;               // the plan may swap it with enc_boss_campanero_setup()
    s_boss_roster = s_boss_enemies;
    s_boss_roster_n = (int)(sizeof(s_boss_enemies) / sizeof(s_boss_enemies[0]));
    s_campanero_boss = 0;
    memset(s_rt, 0, sizeof(s_rt));
    for (int i = 0; i < ENC_STAGES; i++) s_rt[i].back_lift = ENC_VERJA_H;
    s_first_block = ENC_FIRST_BLOCK;
    if (s_start_k > 0) {              // debug: the act starts at screen s_start_k + 1 (start_boss: the first boss), the earlier ones already won
        s_first_block += 2 * s_start_k;
        for (int i = 0; i < s_start_k; i++) {
            s_rt[i].spawned = s_rt[i].awake = s_rt[i].cleared = s_rt[i].wave2_done = s_rt[i].barrier_open = 1;
            s_rt[i].verja_lift = ENC_VERJA_H;
        }
    }
    memset(s_relic_broken, 0, sizeof(s_relic_broken));
    memset(s_relic_damage, 0, sizeof(s_relic_damage));
    memset(s_boss_relic_broken, 0, sizeof(s_boss_relic_broken));
    memset(s_boss_relic_damage, 0, sizeof(s_boss_relic_damage));
    s_relic_kind = RELIC_KIND_NONE;
    s_relic_k = -1;
    s_relicarios = 0;
    g_enc_debug.start_dones = 0;       // a new act never inherits a "apply Dones now" debug request
    s_victory = 0;
    s_boss_locked = 0;
    s_active_boss_k = ENC_FIRST_BOSS;
    s_was_dead = 0;
    s_fx_timer = 0;
    {
        static const BossHooks hooks = { boss_spawn_escort, boss_set_barriers };
        boss_set_hooks(&hooks);
#if DEMO_ROGUE
        demo_boss_for_stage(DEMO_BOSS_1);
#elif ENC_BOSS_CAMPANERO                          // test variant: the first boss is the Campanero
        enc_boss_campanero_setup();
#endif
        boss_reset(s_boss_def, ENC_FIRST_BOSS);
    }
#if DEMO_ROGUE
    demo_art_prepare_stage(s_start_k);                  // the art of the screen the demo starts on; the next ones load as they spawn
#else
    if (!s_campanero_boss) room_art_prepare_act();      // (enc_boss_campanero_setup already did it for his room)
#endif
    volatile EncStats *st = &g_enc_stats;
    uint8_t deaths = (uint8_t)s_deaths;
    memset((void *)st, 0, sizeof(EncStats));
    st->deaths = deaths;
    if (s_start_k > 0) st->cleared = (uint8_t)s_start_k;
    for (int i = 0; i < ENC_COUNT; i++) st->plants[i] = s_plant[i];
    st->plant = s_plant[0];
    st->tier = s_tier[0];
    for (int i = 0; i < ENC_COUNT; i++) st->tiers[i] = s_tier[i];
    st->max_hp = (uint8_t)g_player_state.max_hp;
    st->hp = (uint8_t)g_player_state.hp;
}

static uint32_t s_pick_count;

int enc_pick_index(void) {
    return (int)(hash32(((uint32_t)g_enc_debug.seed << 8) ^ (s_pick_count++ * 0x9e3779b9u) ^ 0x50494b31u) % 3u);
}

// ---------------------------------------------------------------------------
// Block descriptions for the compositor (strip.c) and the painter.
// ---------------------------------------------------------------------------

void enc_block_info(int32_t block, EncBlock *out) {
    memset(out, 0, sizeof(*out));
    out->kind = ENC_BLOCK_CLEAR;
    int32_t k = s_first_block - block;
    if (k < 0) return;
    if (k & 1) {
        int idx = (int)((k - 1) >> 1);
        if (idx < ENC_STAGES) {
            out->kind = ENC_BLOCK_CORRIDOR;
            out->idx = (uint8_t)idx;
            out->mirror = (uint8_t)(idx & 1);
        }
        return;
    }
    int idx = (int)(k >> 1);
    if (idx < ENC_STAGES) {
        if (is_boss_stage(idx)) {
            out->kind = ENC_BLOCK_BOSS;
            out->idx = (uint8_t)idx;
        } else {
            int e = enc_idx_of_stage(idx);
            out->kind = ENC_BLOCK_ENCOUNTER;
            out->idx = (uint8_t)idx;
            out->plant = s_plant[e];
            out->tier = s_tier[e];
            out->mirror = s_mirror[e];
        }
    }
}

int enc_block_pieces(int32_t block, EncPiecePlan *out, int max) {
    EncBlock b;
    enc_block_info(block, &b);
    const EncPieceDef *defs = 0;
    int n = 0;
    if (b.kind == ENC_BLOCK_ENCOUNTER) {
        defs = s_plants[b.plant].pieces;
        n = s_plants[b.plant].n_pieces;
    } else if (b.kind == ENC_BLOCK_CORRIDOR) {
        defs = s_corridor_pieces;
        n = (int)(sizeof(s_corridor_pieces) / sizeof(s_corridor_pieces[0]));
    } else if (b.kind == ENC_BLOCK_BOSS && s_campanero_boss && b.idx == s_active_boss_k) {
        defs = s_campanero_pieces;                    // the Campanero's room: columns and statues
        n = (int)(sizeof(s_campanero_pieces) / sizeof(s_campanero_pieces[0]));
    }
    if (n > max) n = max;
    int m = 0;
    for (int i = 0; i < n; i++) {
        uint8_t piece = defs[i].piece;
        if (b.kind == ENC_BLOCK_CORRIDOR && b.idx == ENC_BOSS && piece == STRIP_PIECE_RELICARIO) continue;
#if DEMO_ROGUE
        // Cards every 2 screens: only the corridors after an even screen carry a relicario (after a boss the gold relic offers).
        if (b.kind == ENC_BLOCK_CORRIDOR && piece == STRIP_PIECE_RELICARIO && !demo_stage_has_relic(b.idx + 1)) continue;
#endif
        // One bench group in four is the variant with the broken bench, picked by (block, piece index). Only the
        // groups on tile row 0 of the kit phases have it baked (tile budget; tools/bake_cathedral_kit.py).
        if (piece == STRIP_PIECE_BANCO_GRUPO4 && ((((defs[i].y + 4) >> 3) & 15) == 0) &&
            (hash32(((uint32_t)block * 0x9e3779b9u) ^ ((uint32_t)i * 0x85ebca6bu) ^ 0x42524b4eu) & 3u) == 0)
            piece = STRIP_PIECE_BANCO_GRUPO4_ROTO;
        // The kit has no mirrored piece: the barricade end that opens to the right is the other id when the plan is mirrored.
        if (b.mirror) {
            if (piece == STRIP_PIECE_SACOS_REMATE_DER) piece = STRIP_PIECE_SACOS_REMATE;
            else if (piece == STRIP_PIECE_SACOS_REMATE) piece = STRIP_PIECE_SACOS_REMATE_DER;
            else if (piece == STRIP_PIECE_SANTO) piece = STRIP_PIECE_SANTO_DER;
            else if (piece == STRIP_PIECE_SANTO_DER) piece = STRIP_PIECE_SANTO;
        }
        out[m].piece = piece;
        out[m].mirror = b.mirror;
        out[m].lx = defs[i].x;
        out[m].ly = defs[i].y;
        m++;
    }
    return m;
}

int enc_block_rects(int32_t block, EncRect *out, int max) {
    EncBlock b;
    enc_block_info(block, &b);
    int n = 0;
    if (b.kind == ENC_BLOCK_ENCOUNTER) {
        const EncPlant *pl = &s_plants[b.plant];
        for (int i = 0; i < pl->n_rects && n < max; i++) {
            const EncRectDef *r = &pl->rects[i];
            out[n].kind = r->kind;
            out[n].x = (int16_t)(ENC_FLOOR_X + (b.mirror ? ENC_FLOOR_W - (r->x + r->w) : r->x));
            out[n].y = r->y;
            out[n].w = r->w;
            out[n].h = r->h;
            n++;
        }
    }
    if ((b.kind == ENC_BLOCK_ENCOUNTER || b.kind == ENC_BLOCK_BOSS) && !s_rt[b.idx].barrier_open) {
        if (n < max) {
            out[n].kind = ENC_R_BARRERA;
            out[n].x = ENC_FLOOR_X;
            out[n].y = 0;
            out[n].w = ENC_FLOOR_W;
            out[n].h = ENC_BARRIER_H;
            n++;
        }
    }
    if (b.kind == ENC_BLOCK_BOSS && s_boss_locked && b.idx == s_active_boss_k && n < max) {      // boss mode: the same barrier closes the bottom edge
        out[n].kind = ENC_R_BARRERA;
        out[n].x = ENC_FLOOR_X;
        out[n].y = ENC_BLOCK_H - ENC_BARRIER_H;
        out[n].w = ENC_FLOOR_W;
        out[n].h = ENC_BARRIER_H;
        n++;
    }
    if (b.kind == ENC_BLOCK_ENCOUNTER && s_rt[b.idx].back_closed && !s_rt[b.idx].cleared && n < max) {   // rear barrier closes behind the hero once the room wakes
        out[n].kind = ENC_R_BARRERA;
        out[n].x = ENC_FLOOR_X;
        out[n].y = ENC_BLOCK_H - ENC_BARRIER_H;
        out[n].w = ENC_FLOOR_W;
        out[n].h = ENC_BARRIER_H;
        n++;
    }
    return n;
}

int enc_collision_value(uint8_t rect_kind) {
    // 0 free, 1 bodies, 2 low cover, 3 bodies and bullets: sacos are low cover (the hero crouches behind them, DESIGN.md 6.9),
    // the alambre stops bodies, the barrier stops bullets too
    return rect_kind == ENC_R_BARRERA ? 3 : rect_kind == ENC_R_SACOS ? 2 : 1;
}

// ---------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------

static int block_of_encounter(int k) { return s_first_block - 2 * k; }       // k = 12 is the boss
static int block_of_corridor(int k) { return s_first_block - 1 - 2 * k; }
static int window_top(int block) { return block * ENC_BLOCK_H + (int)strip_shift_total_px(); }

static EnemyType enemy_type_of(uint8_t t) {
    switch (t) {
    case ENC_E_CIRENEO:    return ENEMY_TYPE_CHARGER;
    case ENC_E_OJO:        return ENEMY_TYPE_SHOOTER;
    case ENC_E_ABANDERADO: return ENEMY_TYPE_ABANDERADO;
    case ENC_E_MONAGUILLO: return ENEMY_TYPE_MONAGUILLO;
    case ENC_E_SMONJA:     return ENEMY_TYPE_MONJA;
    case ENC_E_PARROCO:    return ENEMY_TYPE_PARROCO;
    case ENC_E_BEBE:       return ENEMY_TYPE_BEBE;
    // ENC_E_CERA (Monja de cera): an Exvoto that prays and heals (the plan sets its state) -> default
    case ENC_E_CAMPANERO:  return ENEMY_TYPE_CAMPANERO;
    default:               return ENEMY_TYPE_EXVOTO;
    }
}

#if DEMO_ROGUE
// Demo: the group being spawned takes its life scale and swaps some Exvotos for the kinds of the screen's plan
// (smonja, cera, parroco, bebe, in that order). Set by spawn_screen_group(), neutral otherwise.
static int s_sg_pct = 100;
static uint8_t s_sg_swap[4];
static uint8_t s_sg_conv = 255;    // enemy type (ENC_E_*) the screen's art rule turns into Exvotos (255 = none)
static uint8_t s_sg_tier2;         // 1 on a tier-dura screen: its Ojos and Cireneos get enc_enemy_make_tier2
static const uint8_t s_sg_swap_type[4] = { ENC_E_SMONJA, ENC_E_CERA, ENC_E_PARROCO, ENC_E_BEBE };
#endif

// Same field setup as encounters_spawn() / sandbox_place(); the owner encounter goes in `pack`.
static void place_enemy(Enemy *e, const EncEnemyDef *d, int x, int y, int ordinal, int owner, int awake_now) {
    EnemyType type = enemy_type_of(d->type);
    memset(e, 0, sizeof(*e));
    e->x = TO_FIXED(x);
    e->y = TO_FIXED(y);
    e->active = 1;
    e->type = type;
    e->pack = owner;
    e->char_id = enemy_type_char_id(type);
    e->max_hp = g_enemy_tuning[type].max_hp;
#if DEMO_ROGUE
    if (s_sg_pct != 100 && type != ENEMY_TYPE_ABANDERADO && type != ENEMY_TYPE_MONAGUILLO && type != ENEMY_TYPE_CAMPANERO) e->max_hp = e->max_hp * s_sg_pct / 100;
#endif
    if (is_boss_type(type) && g_enc_debug.boss_hp) e->max_hp = g_enc_debug.boss_hp;    // scenarios tune the boss
    e->hp = e->max_hp;
    e->dir = (ordinal * 2) % 8;
    e->strafe_dir = (ordinal & 1) ? 1 : -1;
    // v2: every enemy of an encounter is there from the start and waits still (asleep, untouchable) until the hero
    // crosses the bottom edge; then all wake at once (wake_owner). Only the boss escort reinforcements walk in awake.
    e->state = awake_now ? ENEMY_INITIAL_STATE(type) : ENEMY_STATE_DORMANT;
    if (d->state == ENC_S_PRAY && type == ENEMY_TYPE_EXVOTO) {
        // Monja de cera: prays at her post (the pose is her post, no home fields: the Exvoto dodge uses them), heals her pack
        // from the moment it wakes (enemy_ai.c) and has her own life. She is in PRAY from the start (the AI reads her pack).
        e->max_hp = ENC_HP_MONJA_CERA;
        e->hp = e->max_hp;
        e->home_flags = ENEMY_HOME_GUARD;
        enemy_exvoto_start_praying(e, ordinal & 1, (ordinal * 2) % 8);
    } else
    // Post of the Ojo (its leash) and of the garrison (DESIGN.md 6.13.9). Set after strafe_dir: the Ojo keeps its post there.
    if (type == ENEMY_TYPE_SHOOTER || d->state == ENC_S_GUARD) {
        e->home_flags = ENEMY_HOME_SET | (d->state == ENC_S_GUARD ? ENEMY_HOME_GUARD : 0);
        *enemy_home_x(e) = x;
        *enemy_home_y(e) = y;
    }
}

void enc_enemy_make_tier2(Enemy *e) {
    e->max_hp *= 2;
    e->hp = e->max_hp;
    e->home_flags |= ENEMY_TIER2;
}

static int spawn_group(Enemy *enemies, int max_enemies, const EncEnemyDef *defs, int n, int mirror,
                       int top, int y_override, int owner, int awake_now) {
    int made = 0;
    for (int i = 0; i < n; i++) {
        int slot = -1;
        for (int s = 0; s < max_enemies; s++) {
            if (!enemies[s].active) { slot = s; break; }
        }
        if (slot < 0) break;
        int lx = mirror ? ENC_FLOOR_W - defs[i].x : defs[i].x;
        int ly = y_override >= 0 ? y_override : defs[i].y;
#if DEMO_ROGUE
        EncEnemyDef swapped = defs[i];
        if (swapped.type == ENC_E_EXVOTO && swapped.state != ENC_S_GUARD) {
            for (int w = 0; w < 4; w++)
                if (s_sg_swap[w]) { s_sg_swap[w]--; swapped.type = s_sg_swap_type[w]; break; }
        }
        if (swapped.type == s_sg_conv) swapped.type = ENC_E_EXVOTO;
        if (swapped.type == ENC_E_CERA) swapped.state = ENC_S_PRAY;       // the Monja de cera prays at her post
        place_enemy(&enemies[slot], &swapped, ENC_FLOOR_X + lx, top + ly, i, owner, awake_now);
        if (s_sg_tier2 && (enemies[slot].type == ENEMY_TYPE_SHOOTER || enemies[slot].type == ENEMY_TYPE_CHARGER))
            enc_enemy_make_tier2(&enemies[slot]);
#else
        place_enemy(&enemies[slot], &defs[i], ENC_FLOOR_X + lx, top + ly, i, owner, awake_now);
#endif
        made++;
    }
    return made;
}

#ifndef DR2_TEST
#define DR2_TEST 0           // test variants dr2-enemigos-test (1: Parroco + Monja de cera + Bebes) and dr2-smonja-test (2: Super Monja)
#endif
#if DR2_TEST
static const EncEnemyDef s_dr2_test_defs[] = {
#if DR2_TEST == 1
    { ENC_E_PARROCO, ENC_S_AWAKE, 104, 250 },
    { ENC_E_EXVOTO,  ENC_S_PRAY,  104, 190 },
    { ENC_E_BEBE,    ENC_S_AWAKE, 40, 230 },
    { ENC_E_BEBE,    ENC_S_AWAKE, 170, 230 },
#else
    { ENC_E_MONJA,   ENC_S_AWAKE, 104, 220 },
#endif
};
static const EncPopulation s_dr2_test_pop = { s_dr2_test_defs, (uint8_t)(sizeof(s_dr2_test_defs) / sizeof(s_dr2_test_defs[0])), 0, 0 };
#endif

static const EncPopulation *population_of(int k) {
#if DR2_TEST
    if (k == 0) return &s_dr2_test_pop;
#endif
    return &s_plants[s_plant[k]].pop[s_tier[k]];
}

// Room pool (room_pool.h): the act is one strip with one loading point (enc_init). Empties the pool and loads the enemy
// art the act can show: the types of its 12 encounters (both waves), the Abanderado, his escort and the Monaguillos he
// summons. Whatever this misses is loaded on demand by chars_ready() and counted in g_pool_misses.
static void room_art_prepare_act(void) {
    uint32_t mask = 0;
    // With the Campanero the pool holds his boss room only (his 935 kB sprite takes what the enemy groups leave).
    for (int e = 0; e < ENC_PLAN_N && !s_campanero_boss; e++) {
        const EncPopulation *pop = population_of(e);
        for (int i = 0; i < pop->n; i++)
            mask |= 1u << g_char_group[enemy_type_char_id(enemy_type_of(pop->enemies[i].type))];
        for (int i = 0; i < pop->n2; i++)
            mask |= 1u << g_char_group[enemy_type_char_id(enemy_type_of(pop->wave2[i].type))];
    }
    const BossDef *bd = s_boss_def;
    if (s_campanero_boss) {
        mask |= 1u << CG_EXVOTO;                       // he raises Exvotos from the floor
    } else {
        mask |= 1u << g_char_group[enemy_type_char_id(bd->enemy_type)];
        mask |= 1u << CG_MONAGUILLO;                   // the Abanderado summons them
    }
    for (int ph = 0; ph < bd->n_phases; ph++)
        for (int i = 0; i < bd->n_escort[ph]; i++)
            mask |= 1u << g_char_group[enemy_type_char_id(bd->escort[ph][i].type)];
    // Pool fit (room_pool.h): the Super Monja sheet is the biggest. Next to the Exvoto family and the Monaguillos only Ojo + Parroco,
    // or the Cireneo alone, fit with her. The groups that do not fit are dropped (their enemies are not drawn): a room that
    // wants her must not mix more (the plan of rooms keeps that apart).
    if (mask & (1u << CG_SMONJA)) {
        mask &= ~(1u << CG_ABANDERADO);
        if (mask & (1u << CG_CHARGER)) mask &= ~((1u << CG_OJO) | (1u << CG_PARROCO));
    }
    room_art_prepare(mask);
    if (s_campanero_boss) campanero_sprite_load();     // after the enemy groups: it takes what is left (whole file or streamed)
}

#if DEMO_ROGUE
// Demo screens: the plan of the screen (kinds that replace Exvotos, life scale) plus the art rule. With the Super Monja the
// room pool only fits the Cireneo alone or Ojo + Parroco next to the Exvoto family, so a plant that brings the Cireneo
// along turns its Ojo (or, when the screen has a Parroco, its Cireneo) into Exvotos. s_sg_conv holds the type to turn.
typedef struct { DemoPlan dp; uint8_t conv; uint8_t tier2; } DemoScreen;
static void demo_screen_setup(int k, DemoScreen *ds) {
    const int e = enc_idx_of_stage(k);
    const EncPopulation *pop = population_of(e);
    demo_stage_plan(k + 1, &ds->dp);
    ds->conv = 255;
    ds->tier2 = s_tier[e] >= 2;
    if (ds->dp.smonja) {
        int cireneo = 0;
        for (int i = 0; i < pop->n; i++) if (pop->enemies[i].type == ENC_E_CIRENEO) cireneo = 1;
        for (int i = 0; i < pop->n2; i++) if (pop->wave2[i].type == ENC_E_CIRENEO) cireneo = 1;
        if (cireneo) ds->conv = ds->dp.parroco ? ENC_E_CIRENEO : ENC_E_OJO;
    }
}

// Empties the pool and loads the art of one screen (the boss room on boss stages). Skipped when the pool already holds it.
static void demo_art_prepare_stage(int k) {
    uint32_t mask = 0;
    int need_camp = 0;
    if (is_boss_stage(k)) {
        const BossDef *bd = demo_boss_for_stage(k + 1);
        if (s_campanero_boss) {
            mask |= 1u << CG_EXVOTO;                       // he raises Exvotos from the floor
            need_camp = 1;
        } else {
            mask |= 1u << g_char_group[enemy_type_char_id(bd->enemy_type)];
            mask |= 1u << CG_MONAGUILLO;
        }
        for (int ph = 0; ph < bd->n_phases; ph++)
            for (int i = 0; i < bd->n_escort[ph]; i++)
                mask |= 1u << g_char_group[enemy_type_char_id(bd->escort[ph][i].type)];
    } else {
        const int e = enc_idx_of_stage(k);
        const EncPopulation *pop = population_of(e);
        DemoScreen ds;
        demo_screen_setup(k, &ds);
        int free_ex = 0;
        for (int w = 0; w < 2; w++) {
            const EncEnemyDef *d = w ? pop->wave2 : pop->enemies;
            const int n = w ? pop->n2 : pop->n;
            for (int i = 0; i < n; i++) {
                uint8_t t = d[i].type;
                if (t == ds.conv) t = ENC_E_EXVOTO;
                if (w == 0 && t == ENC_E_EXVOTO && d[i].state != ENC_S_GUARD) free_ex++;
                mask |= 1u << g_char_group[enemy_type_char_id(enemy_type_of(t))];
            }
        }
        const uint8_t sw[4] = { ds.dp.smonja, ds.dp.cera, ds.dp.parroco, ds.dp.bebe };
        for (int w = 0; w < 4 && free_ex > 0; w++) {
            const int c = sw[w] < free_ex ? sw[w] : free_ex;
            if (c > 0) mask |= 1u << g_char_group[enemy_type_char_id(enemy_type_of(s_sg_swap_type[w]))];
            free_ex -= c;
        }
        if (mask & (1u << CG_PARROCO)) mask |= 1u << CG_EXVOTO;     // implied art: the Parroco prays and rises with the Exvoto poses
    }
    if (!need_camp && (mask & ~g_chars_loaded) == 0) return;        // the pool already holds everything this screen draws
    campanero_sprite_unload();                                      // its blob lives in the pool that is about to be emptied
    room_art_prepare(mask);
    if (need_camp) campanero_sprite_load();
}
#endif

static int alive_of(const Enemy *enemies, int max_enemies, int owner, int *hurt) {
    int n = 0;
    *hurt = 0;
    for (int i = 0; i < max_enemies; i++) {
        const Enemy *e = &enemies[i];
        if (!e->active || e->pack != owner || e->hp <= 0) continue;
        n++;
        if (e->hp < e->max_hp) *hurt = 1;
    }
    return n;
}

static void wake_owner(Enemy *enemies, int max_enemies, int owner) {
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active || e->pack != owner || e->state != ENEMY_STATE_DORMANT) continue;
        e->state = (e->home_flags & ENEMY_HOME_GUARD) ? ENEMY_STATE_GUARD : ENEMY_INITIAL_STATE(e->type);
        e->state_timer = 0;
    }
}

// Escort and phases live in boss.c (BossDef above); these are the hooks it calls. They need the enemy pool and the hero
// position the last enc_update saw.
static Enemy *s_pool;
static int s_pool_n, s_hero_px, s_hero_py;

static void boss_spawn_escort(EnemyType type, int floor_x) {
    if (!s_pool) return;
    const uint8_t t = type == ENEMY_TYPE_SHOOTER ? ENC_E_OJO : type == ENEMY_TYPE_CHARGER ? ENC_E_CIRENEO : ENC_E_EXVOTO;
    int y = 16;                                       // the Abanderado's escort walks in from the top; the Campanero's Ojo returns to his post
    if (s_campanero_boss && type == ENEMY_TYPE_SHOOTER) y = CAMP_OJO_Y;
    EncEnemyDef def = { t, ENC_S_AWAKE, (int16_t)floor_x, (int16_t)y };
    spawn_group(s_pool, s_pool_n, &def, 1, 0, window_top(block_of_encounter(s_active_boss_k)), y, s_active_boss_k, 1);
}

static void boss_set_barriers(int closed) {
    const int k = s_active_boss_k;
    const int top = window_top(block_of_encounter(k));
    s_boss_locked = closed;
    if (closed) {
        s_rt[k].back_closed = 1;
        strip_collision_fill_win(ENC_FLOOR_X, top + ENC_BLOCK_H - ENC_BARRIER_H, ENC_FLOOR_W, ENC_BARRIER_H, enc_collision_value(ENC_R_BARRERA));
    } else {
        s_rt[k].back_closed = 0;
        strip_collision_fill_win(ENC_FLOOR_X, top + ENC_BLOCK_H - ENC_BARRIER_H, ENC_FLOOR_W, ENC_BARRIER_H, 0);
        s_rt[k].verja_opening = 1;
    }
    nav_refresh_begin(s_hero_px, s_hero_py);      // the walkable grid knew the barrier as a wall (or not)
}

static void open_barrier(int k, int px, int py) {
    s_rt[k].barrier_open = 1;
    s_rt[k].back_closed = 0;
    const int top = window_top(block_of_encounter(k));
    strip_collision_fill_win(ENC_FLOOR_X, top, ENC_FLOOR_W, ENC_BARRIER_H, 0);
    strip_collision_fill_win(ENC_FLOOR_X, top + ENC_BLOCK_H - ENC_BARRIER_H, ENC_FLOOR_W, ENC_BARRIER_H, 0);
    nav_refresh_begin(px, py);          // the walkable grid knew the barrier as a wall
}

#if DEMO_ROGUE
// Recovery of the demo: `hearts` hearts (never above the maximum), with the +N number over the hero.
static void demo_heal(int hearts, int px, int py) {
    PlayerState *ps = &g_player_state;
    const int before = ps->hp;
    ps->hp += hearts;
    if (ps->hp > ps->max_hp) ps->hp = ps->max_hp;
    if (ps->hp > before) dmg_numbers_spawn(TO_FIXED(px), TO_FIXED(py - 24), ps->hp - before, DMG_NUM_HEAL);
}
#endif

static void apply_debug(void) {
    if (g_enc_debug.god) g_player_state.god_mode = 1;
    int n = g_enc_debug.start_dones;
    if (n > 0) {
        g_enc_debug.start_dones = 0;
        for (int i = 0; i < n; i++) {
            upgrades_queue_levelup();
            upgrades_begin_offer();
            upgrades_choose(g_enc_debug.auto_pick == 2 ? enc_pick_index() : 0);
            g_enc_stats.dones++;
        }
    }
}

static int boss_relic_pos(int k, int *x, int *y) {
    int slot = boss_slot_of_stage(k);
    if (slot < 0 || !s_rt[k].cleared || s_boss_relic_broken[slot]) return 0;
#if DEMO_ROGUE
    if (k == ENC_BOSS) return 0;                // the demo ends when the last boss falls: no relic
#endif
    if (k == s_active_boss_k && boss_state() == BOSS_VICTORY) return 0;
    int top = window_top(block_of_encounter(k));
    if (top < 0) return 0;
    *x = ENC_FLOOR_X + ENC_FLOOR_W / 2;
    *y = top + ENC_BLOCK_H / 2 - 20;
    return 1;
}

static int altar_pos(int *x, int *y) {
#if DEMO_ROGUE
    (void)x; (void)y;
    return 0;                                   // no altar: the last boss ends the demo
#endif
    if (!s_rt[ENC_BOSS].cleared || s_relic_broken[ENC_BOSS]) return 0;
    if (s_active_boss_k == ENC_BOSS && boss_state() == BOSS_VICTORY) return 0;
    int top = window_top(block_of_corridor(ENC_BOSS));
    if (top < 0) return 0;
    *x = ENC_FLOOR_X + ENC_FLOOR_W / 2;
    *y = top + 200;
    return 1;
}

static void update_relic_target(int py) {
    s_relic_kind = RELIC_KIND_NONE;
    s_relic_k = -1;
    int best = 0x7fffffff;
    for (int k = 0; k < ENC_STAGES - 1; k++) {
        if (s_relic_broken[k]) continue;
        int top = window_top(block_of_corridor(k));
        if (top < 0 || top > py + 400 || top + ENC_BLOCK_H < py - 400) continue;
        StripDevout d[4];
        int n = strip_devout_in_band(top, top + ENC_BLOCK_H - 1, d, 4);
        for (int i = 0; i < n; i++) {
            if (d[i].kind != STRIP_PIECE_RELICARIO) continue;
            int dy = d[i].y - py;
            if (dy < 0) dy = -dy;
            if (dy < best) {
                best = dy;
                s_relic_kind = RELIC_KIND_CORRIDOR;
                s_relic_k = k;
                s_relic_x = d[i].x;
                s_relic_y = d[i].y;
            }
        }
    }
    for (int b = 0; b < 3; b++) {
        int rx, ry;
        const int bk = s_boss_ks[b];
        if (bk < 0 || !boss_relic_pos(bk, &rx, &ry)) continue;
        int dy = ry - py;
        if (dy < 0) dy = -dy;
        if (dy < 400 && dy < best) {
            best = dy;
            s_relic_kind = RELIC_KIND_BOSS_GOLD;
            s_relic_k = bk;
            s_relic_x = rx;
            s_relic_y = ry;
        }
    }
    int ax, ay;
    if (altar_pos(&ax, &ay)) {
        int dy = ay - py;
        if (dy < 0) dy = -dy;
        if (dy < 400 && dy < best) {
            best = dy;
            s_relic_kind = RELIC_KIND_ALTAR;
            s_relic_k = ENC_BOSS;
            s_relic_x = ax;
            s_relic_y = ay;
        }
    }
}

void enc_update(Enemy *enemies, int max_enemies, int px, int py) {
    volatile EncStats *st = &g_enc_stats;
    apply_debug();
    if (g_player_state.is_dead) {
        if (!s_was_dead) {
            s_was_dead = 1;
            s_deaths++;
            st->deaths = (uint8_t)s_deaths;
        }
        st->state = ENC_STATE_DEAD;
        return;
    }
    s_was_dead = 0;
    s_pool = enemies;
    s_pool_n = max_enemies;
    s_hero_px = px;
    s_hero_py = py;
    if (s_victory) return;
    st->state = ENC_STATE_PLAYING;
    if (g_enc_debug.boss_damage > 0) {          // debug: one shot of this damage at the boss, once it is there
        for (int i = 0; i < max_enemies; i++) {
            Enemy *e = &enemies[i];
            if (e->active && e->hp > 0 && is_boss_type(e->type)) {
                enemy_hit(e, g_enc_debug.boss_damage, 0, 0);
                g_enc_debug.boss_damage = 0;
                break;
            }
        }
    }

#if DEMO_ROGUE
    // The demo ends when the last boss has fallen and its victory screen has run its course.
    if (s_rt[ENC_BOSS].cleared && boss_state() == BOSS_REST) {
        s_victory = 1;
        st->state = ENC_STATE_VICTORY;
        return;
    }
#endif
    int cur = ENC_BOSS;                       // the encounter the hero faces next
    for (int k = 0; k < ENC_STAGES; k++) {
        if (!s_rt[k].cleared) { cur = k; break; }
    }
    int alive_cur = 0;

    for (int k = 0; k < ENC_STAGES; k++) {
        EncRuntime *rt = &s_rt[k];
        if (rt->cleared) continue;
        const int top = window_top(block_of_encounter(k));
        const int bottom = top + ENC_BLOCK_H;
        const int is_boss = is_boss_stage(k);

        if (!rt->spawned) {
            if ((k == 0 || s_rt[k - 1].cleared) && top >= 0 && py <= bottom + ENC_SPAWN_AHEAD) {
                rt->spawned = 1;
                if (is_boss) {
                    s_active_boss_k = k;
#if DEMO_ROGUE
                    demo_art_prepare_stage(k);                        // selects the boss of this stage and loads his room's art
#endif
                    boss_reset(s_boss_def, k);
                    spawn_group(enemies, max_enemies, s_boss_roster, s_boss_roster_n, 0, top, -1, k, 0);
                } else {
                    int e = enc_idx_of_stage(k);
                    const EncPopulation *pop = population_of(e);
#if DEMO_ROGUE
                    {
                        DemoScreen ds;
                        demo_art_prepare_stage(k);
                        demo_screen_setup(k, &ds);
                        s_sg_pct = ds.dp.hp_pct;
                        s_sg_conv = ds.conv;
                        s_sg_tier2 = ds.tier2;
                        s_sg_swap[0] = ds.dp.smonja; s_sg_swap[1] = ds.dp.cera; s_sg_swap[2] = ds.dp.parroco; s_sg_swap[3] = ds.dp.bebe;
                    }
#endif
                    spawn_group(enemies, max_enemies, pop->enemies, pop->n, s_mirror[e], top, -1, k, 0);
#if DEMO_ROGUE
                    memset(s_sg_swap, 0, sizeof(s_sg_swap));
                    s_sg_pct = 100;
                    s_sg_conv = 255;
                    s_sg_tier2 = 0;
#endif
                }
            }
            continue;
        }

        int hurt;
        int alive = alive_of(enemies, max_enemies, k, &hurt);
        if (!rt->awake) {
            if (py < bottom - ENC_WAKE_MARGIN || hurt) {
                rt->awake = 1;
                wake_owner(enemies, max_enemies, k);
                if (st->woken < k + 1) st->woken = (uint8_t)(k + 1);
                if (is_boss) {
                    boss_begin(enemies, max_enemies);                 // the hero is in the room: close it, intro
                } else {                                              // normal room: close the rear barrier behind the hero
                    strip_collision_fill_win(ENC_FLOOR_X, bottom - ENC_BARRIER_H, ENC_FLOOR_W, ENC_BARRIER_H,
                                             enc_collision_value(ENC_R_BARRERA));
                    rt->back_closed = 1;
                    nav_refresh_begin(px, py);
                }
                if (k == cur) st->wake_frames = 0;
            }
            continue;
        }
        if (k == cur && st->wake_frames < 0xFFFF) st->wake_frames++;

        if (!is_boss && !rt->wave2_done) {
            int e = enc_idx_of_stage(k);
            const EncPopulation *pop = population_of(e);
            if (pop->n2 > 0 && alive <= 1) {
                rt->wave2_done = 1;
#if DEMO_ROGUE
                {
                    DemoScreen ds;
                    demo_screen_setup(k, &ds);
                    s_sg_pct = ds.dp.hp_pct;
                    s_sg_conv = ds.conv;
                    s_sg_tier2 = ds.tier2;
                }
#endif
                spawn_group(enemies, max_enemies, pop->wave2, pop->n2, s_mirror[e], top, 16, k, 1);
#if DEMO_ROGUE
                s_sg_pct = 100;
                s_sg_conv = 255;
                s_sg_tier2 = 0;
#endif
                alive = alive_of(enemies, max_enemies, k, &hurt);
            } else if (pop->n2 == 0) {
                rt->wave2_done = 1;
            }
        }
        if (is_boss) {
            // The escort and the Monaguillos do not keep the fight alive: it ends when the Abanderado falls.
            // boss.c runs the phases and the escort while it lives.
            if (!boss_combat_update(enemies, max_enemies)) {
                for (int i = 0; i < max_enemies; i++)
                    if (enemies[i].active && enemies[i].hp > 0 && enemies[i].pack == k) enemy_hit(&enemies[i], 9999, 0, 0);
                alive = 0;
            }
        }
        if (k == cur) alive_cur = alive;

        if (alive == 0 && (is_boss || rt->wave2_done)) {
            rt->cleared = 1;
            if (!is_boss) {
                int e = enc_idx_of_stage(k);
                if (e < ENC_COUNT) {
                    st->clear_frames[e] = st->wake_frames;
                    st->hp_end[e] = (uint8_t)g_player_state.hp;
                    st->dones_at[e] = st->dones;
                }
                st->cleared = (uint8_t)(k + 1);
                rt->verja_opening = 1;
#if DEMO_ROGUE
                demo_heal(DEMO_HEAL_HEARTS, px, py);
#endif
            } else {
                st->cleared = (uint8_t)(k + 1);
                if (k == ENC_BOSS) st->boss_frames = st->wake_frames;
                boss_victory();
#if DEMO_ROGUE
                demo_heal(g_player_state.max_hp, px, py);           // full life after every boss
#endif
            }
        }
    }

    // Stats for the scenarios.
    for (int k = 0; k < ENC_STAGES; k++) {
        if (s_rt[k].verja_opening && !s_rt[k].barrier_open) {
            if (s_rt[k].verja_lift < ENC_VERJA_H) s_rt[k].verja_lift++;
            if (s_rt[k].verja_lift >= ENC_VERJA_H) {
                s_rt[k].verja_opening = 0;
                open_barrier(k, px, py);
            }
        }
        if (s_rt[k].back_closed && !s_rt[k].cleared) {
            if (s_rt[k].back_lift > 4) s_rt[k].back_lift -= 4;
            else s_rt[k].back_lift = 0;
        } else if (s_rt[k].back_lift < ENC_VERJA_H) {
            s_rt[k].back_lift++;
        }
    }
    cur = ENC_BOSS;
    for (int k = 0; k < ENC_STAGES; k++) {
        if (!s_rt[k].cleared) { cur = k; break; }
    }
    st->current = (uint8_t)cur;
    if (!is_boss_stage(cur)) {
        int e = enc_idx_of_stage(cur);
        st->plant = s_plant[e];
        st->tier = s_tier[e];
    } else {
        st->plant = 0xFF;
        st->tier = 3;
    }
    st->alive = (uint8_t)(alive_cur > 255 ? 255 : alive_cur);
    int hurt_dummy;
    st->boss_alive = (uint8_t)(s_rt[s_active_boss_k].spawned && !s_rt[s_active_boss_k].cleared &&
                               alive_of(enemies, max_enemies, s_active_boss_k, &hurt_dummy) > 0);

    {   // boss diagnostics
        int boss_hp = 0, mona = 0, blocked = 0;
        for (int i = 0; i < max_enemies; i++) {
            const Enemy *e = &enemies[i];
            if (!e->active || e->hp <= 0) continue;
            if (e->state == ENEMY_STATE_DORMANT && !position_is_free(e->x, e->y)) blocked++;
            if (is_boss_type(e->type)) boss_hp = e->hp;
            else if (e->type == ENEMY_TYPE_MONAGUILLO) mona++;
        }
        st->boss_hp_now = (uint16_t)boss_hp;
        st->blocked_asleep = (uint8_t)blocked;
        st->mona_alive = (uint8_t)(mona > 255 ? 255 : mona);
        if (st->mona_alive > st->mona_alive_max) st->mona_alive_max = st->mona_alive;
        if (boss_hp > 0 && s_rt[ENC_BOSS].awake && st->current == ENC_BOSS && st->wake_frames % 300 == 0 &&
            st->wake_frames / 300 < 16)
            st->boss_hp[st->wake_frames / 300] = (uint16_t)boss_hp;
    }

    update_relic_target(py);
    st->dbg_relic_x = (int16_t)(s_relic_k >= 0 ? s_relic_x : 0);   // debug for scenarios: the relicario in front of the hero (also without the bot)
    st->dbg_relic_y = (int16_t)(s_relic_k >= 0 ? s_relic_y : 0);
    if (s_fx_timer > 0) s_fx_timer--;
}

// ---------------------------------------------------------------------------
// Relicario: a target on the floor of each corridor.
// ---------------------------------------------------------------------------

int enc_relic_target(int *x, int *y) {
    if (s_relic_k < 0) return 0;
    *x = s_relic_x;
    *y = s_relic_y;
    return 1;
}

void enc_relic_hit(int damage) {
    int k = s_relic_k;
    if (k < 0 || s_relic_kind == RELIC_KIND_NONE) return;
    if (s_relic_kind == RELIC_KIND_BOSS_GOLD) {
        int slot = boss_slot_of_stage(k);
        if (slot < 0 || s_boss_relic_broken[slot]) return;
        int total = s_boss_relic_damage[slot] + damage;
        s_boss_relic_damage[slot] = (int16_t)(total > 30000 ? 30000 : total);
        if (total < ENC_RELIC_HP) return;
        s_boss_relic_broken[slot] = 1;
        s_relicarios++;
        g_enc_stats.relicarios = (uint16_t)s_relicarios;
        s_fx_timer = 24;
        s_fx_x = s_relic_x;
        s_fx_y = s_relic_y;
        if (!g_enc_debug.no_dones) {
            g_enc_stats.dones++;
#if DEMO_ROGUE
            upgrades_demo_queue(k + 1, 1);                 // after a boss: three Reliquias / strong effects
#else
            upgrades_queue_relic();
#endif
        }
        s_relic_kind = RELIC_KIND_NONE;
        s_relic_k = -1;
        return;
    }
    if (k >= ENC_STAGES || s_relic_broken[k]) return;
    int total = s_relic_damage[k] + damage;
    s_relic_damage[k] = (int16_t)(total > 30000 ? 30000 : total);
    if (total < ENC_RELIC_HP) return;
    s_relic_broken[k] = 1;
    s_fx_timer = 24;
    s_fx_x = s_relic_x;
    s_fx_y = s_relic_y;
    if (s_relic_kind == RELIC_KIND_ALTAR) {
        s_victory = 1;
        g_enc_stats.state = ENC_STATE_VICTORY;
    } else {
        s_relicarios++;
        g_enc_stats.relicarios = (uint16_t)s_relicarios;
        if (k < 16) g_enc_stats.relic_mask |= (uint16_t)(1u << k);
        if (!g_enc_debug.no_dones) {
            g_enc_stats.dones++;
#if DEMO_ROGUE
            upgrades_demo_queue(k + 1, 0);                 // Dones + ARPG passives (+ a Reliquia now and then)
#else
            upgrades_queue_levelup();
#endif
        }
    }
    s_relic_kind = RELIC_KIND_NONE;
    s_relic_k = -1;
}

// DESIGN.md 6.13.6: every enemy of an encounter that has not woken takes no damage (the ray goes through it), so the
// corridor cannot hurt the next room before the hero steps in, whatever state the sleeper is in.
int enc_untouchable(const Enemy *e) {
    int k = e->pack;
    return k >= 0 && k <= ENC_BOSS && s_rt[k].spawned && !s_rt[k].awake;
}

void enc_note_beam_hit(const Enemy *e) {
    if (is_boss_type(e->type)) {
        if (g_enc_stats.boss_hits < 0xFFFF) g_enc_stats.boss_hits++;
    } else if (e->type == ENEMY_TYPE_MONAGUILLO) {
        if (g_enc_stats.mona_hits < 0xFFFF) g_enc_stats.mona_hits++;
        if (e->hp <= 0 && g_enc_stats.mona_kills < 0xFFFF) g_enc_stats.mona_kills++;
    }
}

void enc_player_hit(void) {
    int cur = g_enc_stats.current;
    if (!is_boss_stage(cur)) {
        int e = enc_idx_of_stage(cur);
        if (e < ENC_COUNT && g_enc_stats.hits[e] < 255) g_enc_stats.hits[e]++;
    }
    if (g_enc_stats.hits_total < 0xFFFF) g_enc_stats.hits_total++;
}

// ---------------------------------------------------------------------------
// Frame bookkeeping of the stats mailbox: clock, result and the capture triggers of the bot scenarios.
// Runs every frame from the main loop, also after victory or death (enc_update stops then).
// ---------------------------------------------------------------------------

#define ENC_CAP_PERIOD 600          // a capture every 600 frames
#define ENC_CAP_WAKE_DELAY 45       // and this long after an encounter wakes
#define ENC_CAP_CLEAR_DELAY 30      // and after one is cleared
#if DEMO_ROGUE
#define ENC_ACT_TIMEOUT 400000      // 50 screens
#else
#define ENC_ACT_TIMEOUT 40000       // frames after which the act counts as timed out (the base hero needs ~30000 to reach the boss)
#endif
#define ENC_CAP_QUEUE 6

static uint32_t s_cap_due[ENC_CAP_QUEUE];
static uint8_t s_cap_n;
static uint8_t s_seen_woken, s_seen_cleared;
static uint32_t s_end_clock;

static void cap_later(uint32_t clock, int delay) {
    if (s_cap_n < ENC_CAP_QUEUE) s_cap_due[s_cap_n++] = clock + (uint32_t)delay;
}

static void cap_bump(void) {
    if (g_enc_stats.cap_seq < 255) g_enc_stats.cap_seq++;
}

void enc_stats_frame(void) {
    volatile EncStats *st = &g_enc_stats;
    st->clock++;
    st->boss_state = (uint8_t)boss_state();
    st->boss_phase = (uint8_t)boss_phase();
    st->hp = (uint8_t)g_player_state.hp;
    st->max_hp = (uint8_t)g_player_state.max_hp;
    if (st->hp_min == 0 || (st->hp < st->hp_min && st->result == 0)) st->hp_min = st->hp ? st->hp : st->hp_min;
    if (st->result == 0) {
        if (st->state == ENC_STATE_VICTORY) st->result = 1;
        else if (st->state == ENC_STATE_DEAD || g_player_state.is_dead) { st->result = 2; st->death_enc = st->current; }
        else if (st->act_frames >= ENC_ACT_TIMEOUT) st->result = 3;
        else st->act_frames++;
        if (st->result != 0) s_end_clock = st->clock;
    }
    if (st->woken != s_seen_woken) { s_seen_woken = st->woken; cap_later(st->clock, ENC_CAP_WAKE_DELAY); }
    if (st->cleared != s_seen_cleared) { s_seen_cleared = st->cleared; cap_later(st->clock, ENC_CAP_CLEAR_DELAY); }
    if (st->result == 0 && (st->clock % ENC_CAP_PERIOD) == 0) cap_bump();
    for (int i = 0; i < s_cap_n; ) {
        if (st->clock >= s_cap_due[i]) {
            cap_bump();
            s_cap_due[i] = s_cap_due[--s_cap_n];
        } else {
            i++;
        }
    }
    if (st->result != 0) {
        if (st->clock - s_end_clock == 60) cap_bump();         // the end of the act
        if (st->clock - s_end_clock > 90) st->cap_seq = 255;   // the scenario's remaining steps pass at once
    }
}

int enc_victory(void) { return s_victory; }

int enc_current_encounter(void) {
    int cur = g_enc_stats.current;
    return cur >= ENC_STAGES ? ENC_STAGES : cur + 1;
}

// ---------------------------------------------------------------------------
// Painter: flat provisional obstacles, drawn on the floor under the actors.
// ---------------------------------------------------------------------------

#define COL_SACOS     (RGB15(14, 10, 6) | BIT(15))     // muted brown
#define COL_SACOS_DK  (RGB15(8, 6, 4) | BIT(15))
#define COL_ALAMBRE   (RGB15(6, 6, 7) | BIT(15))       // dark grey (opaque, like the sacos)
#define COL_ALAMBRE_LT (RGB15(15, 14, 13) | BIT(15))   // lighter barbs and top strand
#define COL_BARRERA   (RGB15(13, 5, 6) | BIT(15))      // desaturated garnet
#define COL_BARRERA_DK (RGB15(7, 3, 4) | BIT(15))
#define COL_GOLD      (RGB15(22, 18, 8) | BIT(15))

static void fill_rect(uint16_t *buffer, int cam_x, int cam_y, const EncRect *r, int top) {
    int x0 = r->x - cam_x, x1 = x0 + r->w;
    int y0 = top + r->y - cam_y, y1 = y0 + r->h;
    uint16_t base, dark;
    if (r->kind == ENC_R_SACOS) { base = COL_SACOS; dark = COL_SACOS_DK; }
    else if (r->kind == ENC_R_ALAMBRE) { base = COL_ALAMBRE; dark = COL_ALAMBRE; }
    else { base = COL_BARRERA; dark = COL_BARRERA_DK; }
    if (y1 <= 0 || y0 >= SCREEN_H || x1 <= 0 || x0 >= SCREEN_W) return;
    int cx0 = x0 < 0 ? 0 : x0, cx1 = x1 > SCREEN_W ? SCREEN_W : x1;
    for (int y = y0; y < y1; y++) {
        if (y < 0 || y >= SCREEN_H) continue;
        uint16_t *row = buffer + y * SCREEN_W;
        const int edge = (y >= y1 - 2);
        if (r->kind == ENC_R_ALAMBRE) {
            // Barbed wire, opaque: a dark band with a light strand on top and light barbs every 8 px.
            const int ry = y - y0;
            for (int x = cx0; x < cx1; x++) {
                const int wx = x + cam_x;
                uint16_t c = base;
                if (ry == 0 || ry == 1) c = COL_ALAMBRE_LT;                       // top strand
                else if (((wx + ry * 2) & 7) < 2) c = COL_ALAMBRE_LT;   // barbs, leaning
                else if (edge) c = dark;
                row[x] = c;
            }
        } else {
            uint16_t c = edge ? dark : base;
            for (int x = cx0; x < cx1; x++) row[x] = c;
        }
        dirty_row(y, cx0, cx1);
    }
}

void enc_draw_ground(uint16_t *buffer, int cam_x, int cam_y) {
    // Encounter and boss blocks that reach this screen.
    for (int k = 0; k <= ENC_BOSS; k++) {
        const int block = block_of_encounter(k);
        const int top = window_top(block);
        if (top + ENC_BLOCK_H <= cam_y || top >= cam_y + SCREEN_H) continue;
        // The top barrier is the rastrillo drawn by the kit when the corridor above bakes one; the final
        // boss is the only room with no corridor over it, so its top keeps the strip.
        EncBlock above;
        enc_block_info(block - 1, &above);
        const int top_is_rastrillo = above.kind == ENC_BLOCK_CORRIDOR;
        EncRect rects[ENC_MAX_RECTS];
        int n = enc_block_rects(block, rects, ENC_MAX_RECTS);
        for (int i = 0; i < n; i++) {
            if (rects[i].kind != ENC_R_BARRERA) continue;
            if (rects[i].y == 0 && !top_is_rastrillo) fill_rect(buffer, cam_x, cam_y, &rects[i], top);
        }
    }
    GroundTarget g = { buffer, cam_x, cam_y };
    if (s_fx_timer > 0)
        gfx_ground_ring(&g, s_fx_x, s_fx_y, 26 - s_fx_timer, RGB15(20, 17, 12), 0);
}

static int dynamic_relic_active(int *out_x, int *out_y, int *out_is_altar) {
    for (int b = 0; b < 3; b++) {
        int rx, ry;
        if (s_boss_ks[b] >= 0 && boss_relic_pos(s_boss_ks[b], &rx, &ry)) {
            *out_x = rx; *out_y = ry; *out_is_altar = 0;
            return 1;
        }
    }
    int ax, ay;
    if (altar_pos(&ax, &ay)) {
        *out_x = ax; *out_y = ay; *out_is_altar = 1;
        return 1;
    }
    return 0;
}

int enc_dynamic_relic_item(int cam_x, int cam_y, int *out_depth) {
    int rx, ry, is_altar;
    if (!dynamic_relic_active(&rx, &ry, &is_altar)) return 0;
    int sx = rx - cam_x - ENC_RELIC_SPR_W / 2;
    int sy = ry - cam_y - ENC_RELIC_SPR_H + 6;
    if (sx + ENC_RELIC_SPR_W <= 0 || sx >= SCREEN_W || sy + ENC_RELIC_SPR_H <= 0 || sy >= SCREEN_H) return 0;
    if (out_depth) *out_depth = ry;
    return 1;
}

void enc_dynamic_relic_draw(uint16_t *buffer, int cam_x, int cam_y, int depth) {
    int rx, ry, is_altar;
    if (!dynamic_relic_active(&rx, &ry, &is_altar)) return;
    const uint16_t *src = is_altar ? s_altar_px : s_golden_relic_px;
    int wx0 = rx - ENC_RELIC_SPR_W / 2;
    int wy0 = ry - ENC_RELIC_SPR_H + 6;
    int sx0 = wx0 - cam_x;
    int sy0 = wy0 - cam_y;
    for (int j = 0; j < ENC_RELIC_SPR_H; j++) {
        int sy = sy0 + j;
        if (sy < 0 || sy >= SCREEN_H) continue;
        int wy = wy0 + j;
        uint16_t *row = buffer + sy * SCREEN_W;
        const uint16_t *srow = src + j * ENC_RELIC_SPR_W;
        int min_x = SCREEN_W, max_x = -1;
        for (int i = 0; i < ENC_RELIC_SPR_W; i++) {
            uint16_t c = srow[i];
            if (!c) continue;
            int sx = sx0 + i;
            if (sx < 0 || sx >= SCREEN_W) continue;
            if (world_pixel_hidden(wx0 + i, wy, depth)) continue;
            row[sx] = c;
            if (sx < min_x) min_x = sx;
            if (sx > max_x) max_x = sx;
        }
        if (max_x >= min_x) dirty_row(sy, min_x, max_x + 1);
    }
}

void enc_verja_draw(int sub, int cam_x, int cam_y) {
#if HW_SHADOWS
    for (int k = 0; k < ENC_STAGES; k++) {
        const int block_top = window_top(block_of_encounter(k));
        if (s_rt[k].verja_lift < ENC_VERJA_H) {
            const int sy = block_top - ENC_VERJA_H - cam_y;
            if (sy + ENC_VERJA_H > 0 && sy < 192)
                hwshadow_add_verja(sub, ENC_FLOOR_X - cam_x, sy, s_rt[k].verja_lift, 0);
        }
        if (s_rt[k].back_lift < ENC_VERJA_H) {
            const int sy = block_top + ENC_BLOCK_H - ENC_VERJA_H - cam_y;
            if (sy + ENC_VERJA_H > 0 && sy < 192)
                hwshadow_add_verja(sub, ENC_FLOOR_X - cam_x, sy, s_rt[k].back_lift, 1);
        }
    }
#else
    (void)sub; (void)cam_x; (void)cam_y;
#endif
}

// ---------------------------------------------------------------------------
// Campanero de Animas as the boss of a stage (hook for the stage plan, include/campanero_boss.h).
// ---------------------------------------------------------------------------
const BossDef *enc_boss_campanero_setup(void) {
    s_campanero_boss = 1;
    s_boss_def = &s_campanero_def;
    s_boss_roster = s_campanero_enemies;
    s_boss_roster_n = (int)(sizeof(s_campanero_enemies) / sizeof(s_campanero_enemies[0]));
    g_enemy_tuning[ENEMY_TYPE_CAMPANERO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : CAMPANERO_BOSS_HP;
    room_art_prepare_act();                           // empties the pool and loads his room's art (sprite included)
    return &s_campanero_def;
}

int enc_boss_campanero_active(void) { return s_campanero_boss; }

// Where the Campanero raises an Exvoto: beside one of the columns of his room or at a random floor spot of the block.
void enc_boss_campanero_spot(uint32_t r, int *x, int *y) {
    const int top = window_top(block_of_encounter(s_active_boss_k));
    const uint32_t h = hash32(r ^ 0x43414d50u);
    if (h & 1u) {
        int cols[8], n = 0;
        for (int i = 0; i < (int)(sizeof(s_campanero_pieces) / sizeof(s_campanero_pieces[0])) && n < 8; i++)
            if (s_campanero_pieces[i].piece == STRIP_PIECE_COLUMNA_ENTERA) cols[n++] = i;
        const EncPieceDef *c = &s_campanero_pieces[cols[(h >> 1) % (uint32_t)n]];
        *x = ENC_FLOOR_X + c->x + 8 + (((h >> 9) & 1u) ? 20 : -20);
        *y = top + c->y + 64;
    } else {
        *x = ENC_FLOOR_X + 20 + (int)((h >> 1) % 168u);
        *y = top + 120 + (int)((h >> 12) % 200u);
    }
}

#endif // ENCOUNTERS_PROTO
