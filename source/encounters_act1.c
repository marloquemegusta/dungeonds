#include "campanero_boss_text.h"
#include "encounters_act1.h"
#include "allies.h"
#include "lab_tuning.h"
#include "sound_test.h"
#include "minirom.h"

// Translation unit never empty (ISO C) when ENCOUNTERS_PROTO=0.
typedef int encounters_act1_translation_unit_not_empty;

#if ENCOUNTERS_PROTO

#include <string.h>
#include "encounters.h"
#include "arpg.h"
#include "arpg_progress.h"
#include "arpg_quest.h"
#include "arpg_log.h"
#include "dialog.h"
#include "remate.h"
#include "arpg_campaign.h"
#include "boss.h"
#include "chars_pool.h"
#include "room_pool.h"
#include "glifo.h"
#include "room_kit.h"
#include "arpg_inv.h"

// Life in points (ARPG) can exceed a byte; the stats keep it clamped to 255.
#define HP_U8(v) ((uint8_t)((v) > 255 ? 255 : (v)))
#include "hwshadow.h"
#include "sfx.h"
#include "dialog.h"
#include "sfx_voice_len.h"
#include "collision.h"
#include "enemy_ai.h"
#include "groundfx.h"
#include "navfield.h"
#include "strip.h"
#include "strip_kit.h"
#include "upgrades.h"
#include "player_sprite.h"
#include "pickups.h"
#include "enc_relic_gfx.h"
#include "enc_room_gfx.h"
#include "verja_gfx.h"
#include "room_light.h"

#include "encounters_act1_tables.h"
#include "encounters_act1_hp.h"

#if ENC_BOT
volatile EncDebug g_enc_debug = { .auto_pick = 2, .seed = 1,
                                  .bot_reaction = 15, .bot_aim_err = 6, .bot_ojo_delay = 20 };   // human-like bot, cards at random, seed 1
#elif ENC_START_BOSS || ENC_START_CAMPANERO
volatile EncDebug g_enc_debug = { .start_boss = 1 };   // console test build: every act (and every retry) starts at the boss
#elif LEVANTAR_TEST
volatile EncDebug g_enc_debug = { .god = 1, .restart = 1, .start_room = 1 };   // Levantar test build: boots straight into the test room, invulnerable
#elif ENC_START_TOMAS
volatile EncDebug g_enc_debug = { .start_room = 11, .restart = 1 };   // partial ROM: boots with a restart (proper arrival), every start/retry lands in the Capilla del parroco (room id 10)
#else
volatile EncDebug g_enc_debug;
#endif
volatile EncStats g_enc_stats;
volatile EncTierDebug g_tier_debug;
volatile uint8_t g_relic_drop_debug;

// ---------------------------------------------------------------------------
// Act plan: which plant, tier and mirror each encounter has. Pure function of the seed.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Zone map (DESIGN.md 11, variant D "cuatro naves cortas"): 12 rooms of 1..3 blocks. Only the room the hero is in exists in
// the strip. Its blocks are "stages" k = 0.. counted from its foot (the hero enters from below); everything above the last
// block is black and solid. A room is always the same (seed = hash of its id).
// ---------------------------------------------------------------------------
#define ENC_STAGES 3                        // blocks of the biggest room
#include "encounters_act1_salas.h"
#define ENC_FIRST_BLOCK 3                   // strip block of block 0 of every room; the blocks below it are the entrance floor

enum { DOOR_LEFT = 0, DOOR_RIGHT, DOOR_UP };
typedef struct { uint8_t side, screen, dest; } RoomDoor;   // screen: lateral doors only, screen counted from the bottom (p1 = lowest)
enum { RT_NORMAL = 0,      // one group per block, taken from the list of groups of its nave
       RT_PARROQUIA,       // Capilla del parroco: always the Parroquia group
       RT_MISA,            // Galeria de la Misa: the fixed group of "la Misa" in special_block, nothing else
       RT_MONJARANA,       // Galeria de la monjarana: the fixed group of the Super Monja and her court in special_block
       RT_CRIPTA };        // boss Abanderado in special_block
typedef struct {
    const char *name;           // shown in the HUD
    uint8_t blocks;             // 1..3 blocks (2 screens each)
    uint8_t level;              // fixed level: life of its enemies, xp and loot level of the kills
    uint8_t nave;               // 1..4: filters the groups and sets the tier of its Ojos and Cireneos
    uint8_t type;               // RT_*
    uint8_t special_block;      // RT_MISA / RT_MONJARANA / RT_CRIPTA: block of the special group or boss
    uint8_t n_doors;
    RoomDoor doors[3];
    uint8_t altar;              // 1 = altar at the foot of the room, 2 = altar at the high end, before the reja (touching it sets where the next run enters)
    uint8_t chest;              // chest at the far end of the room
    uint8_t prize_min_rar;      // guaranteed minimum rarity of the chest / miniboss prize (ARPG_RAR_*; 0 = the normal roll)
    uint8_t prize_mech;         // 1 + ARPG_MECH_*: fixed relic of the chest / of the first fall of the special encounter (0 = the normal roll)
    uint8_t gate;               // GATE_*: a reja (across the last block, or across block 1 for the inner ones) until the mission objects it asks for are in hand
    uint8_t locked_door;        // 1 + index in `doors` of the door that stays shut until the gate has risen (one-way shortcut)
    uint8_t pocket;             // 1 + block: the group of that block is a secret pocket (DESIGN.md 7, bolsillos): asleep, wakes on entering its block or on a hit, never shuts an exit
    uint8_t fixed_group;        // 1 + G_*: the group of block fixed_block is this one (not the poster's, not drawn)
    uint8_t fixed_block;
    uint8_t camp_exit;          // 1 = walking out of the foot of the room leaves for the camp (Nave 1)
    uint8_t down_exit;          // 1 + room: walking out of the foot of the room goes down to that room (lands under its upper door)
    uint8_t passage;            // 1 = room of passage (DESIGN.md 12): extra groups (s_xg) and its normal groups come back when the hero walks in by a door
} RoomDef;
// Six gates of the key (DESIGN.md 7, "Seis rejas estrictas de llave"). The three inner ones cross block 1 of the destination room, between solid walls past
// its lateral entrance (the pattern of the Capilla con llave); the others close the back door.
enum { GATE_NONE = 0,
       GATE_HOSPITAL,   // inner, Enfermeria (from Nave 1, left door): Sello del Claustro (M1)
       GATE_NAVE2,      // back door of Nave 1: Sello del Claustro + Lista del Coro (M2)
       GATE_MISA,       // inner, Galeria de la Misa (from Nave 3, left door): Clavo de Tadeo (M3)
       GATE_CAPILLA,    // inner, Capilla con llave, in front of the chest: Llave de la Capilla (M4)
       GATE_NAVE4,      // back door of Nave 3: Llave de la Capilla (M4)
       GATE_CRIPTA };   // back door of Nave 4: Denuncia de Sor Leonor (M5)

enum { G_REBANO = 0, G_PROCESION, G_CORRILLO,                 // Nave 1 (peldaño 1)
       G_GUARDIA_MONJA, G_PUESTO, G_CARGA,                    // Nave 2 (peldaño 2)
       G_CORO, G_TIRADORES, G_CARGA_DOBLE,                    // Nave 3 (peldaño 3)
       G_GUARDIA, G_CORTEJO, G_ASALTO,                        // Nave 4 (peldaño 4)
       G_CABILDO, G_CLAUSURA, G_VIGILIA,                      // groups of the missions M3-M6 (escalon 3: Parroco, Super Monja), see s_mission_groups
       G_GUARDIA_PARROCO, G_CORTEJO_PARROCO,                  // the Parroco's own groups (M3, M4-M5); appended so no earlier index moves
       G_NORMAL_COUNT,   // the ones above are drawn by hash from the list of their peldaño
       G_PARROQUIA = G_NORMAL_COUNT, G_MISA, G_MONJARANA, G_TRIBUNAL, G_GUARDIA_SECRETO, G_BARTOLOME, G_COUNT };   // fixed groups, never drawn

#define DL(p, d) { DOOR_LEFT, (p), (d) }
#define DR(p, d) { DOOR_RIGHT, (p), (d) }
#define DU(d) { DOOR_UP, 0, (d) }
// pN = screen N counted from the bottom of the room; block = (N-1)/2, the lower screen of the block when N is odd.
// Ids: 0..3 Naves, 4 Galeria del cofre, 5 del secreto, 6 Claustro bajo, 7 Claustro alto, 8 Enfermeria, 9 Osario, 10 Capilla del parroco,
// 11 Galeria de la Misa, 12 Galeria de bajada, 13 Capilla con llave, 14 Galeria de la monjarana, 15 Cripta.
// Doors come in pairs (the arrival looks for the door that leads back). Doors that leave upwards have no pair below: the way down
// is the foot of the room (down_exit: Nave 2 -> 1, 3 -> 2, 4 -> 3, Cripta -> Nave 4, which lands under the upper door), the lateral
// doors (Enfermeria/Osario/Capilla, Claustros) or a one-way door (Capilla con llave -> Nave 1, Galeria de bajada -> Nave 3).
// Map C (DESIGN.md, campaign v5): Nave 1 branches to the Claustro bajo (right) and the Enfermeria (left, reja of the Sello inside) and climbs
// to Nave 2 behind the reja of the Sello and the choir list; Nave 2 only climbs; Nave 3 has the Misa (left, reja of the Clavo inside) and the
// Capilla con llave (right, reja of the Llave inside, shortcut to Nave 1) and climbs to Nave 4 behind the reja of the Llave; Nave 4 has the
// monjarana (right), the Galeria de bajada (left, the way back down), its high altar and the Cripta behind the reja of Sor Leonor's denunciation.
// Pockets (RoomDef.pocket): the north block of Nave 1, Claustro bajo, Claustro alto, Osario and Nave 4 (chest of guaranteed rarity).
static const RoomDef s_rooms[ENC_ROOM_COUNT] = {
    { .name = "Nave 1", .blocks = 3, .level = 1, .nave = 1, .type = RT_NORMAL, .altar = 1, .gate = GATE_NAVE2, .camp_exit = 1,
      .chest = 1, .prize_min_rar = ARPG_RAR_RARE, .pocket = 1 + 2, .passage = 1,
      .n_doors = 3, .doors = { DL(2, 8), DR(4, 6), DU(1) } },
    { .name = "Nave 2", .blocks = 3, .level = 2, .nave = 2, .type = RT_NORMAL, .down_exit = 1 + 0, .passage = 1,
      .n_doors = 1, .doors = { DU(2) } },
    { .name = "Nave 3", .blocks = 3, .level = 3, .nave = 3, .type = RT_NORMAL, .altar = 1, .gate = GATE_NAVE4, .down_exit = 1 + 1, .passage = 1,
      .n_doors = 3, .doors = { DL(4, 11), DR(4, 13), DU(3) } },
    { .name = "Nave 4", .blocks = 3, .level = 4, .nave = 4, .type = RT_NORMAL, .altar = 2, .gate = GATE_CRIPTA, .down_exit = 1 + 2,
      .chest = 1, .prize_min_rar = ARPG_RAR_EPIC, .pocket = 1 + 2, .passage = 1,
      .n_doors = 3, .doors = { DR(2, 14), DL(2, 12), DU(15) } },
    { .name = "Galería del cofre", .blocks = 1, .level = 1, .nave = 1, .type = RT_NORMAL, .chest = 1, .prize_mech = 1 + ARPG_MECH_CILICIO,
      .n_doors = 1, .doors = { DL(1, 6) } },
    { .name = "Galería del secreto", .blocks = 1, .level = 1, .nave = 1, .type = RT_NORMAL, .chest = 1,
      .prize_min_rar = ARPG_RAR_RARE,
      .n_doors = 1, .doors = { DL(1, 7) } },
    { .name = "Claustro bajo", .blocks = 3, .level = 1, .nave = 1, .type = RT_NORMAL,
      .chest = 1, .prize_min_rar = ARPG_RAR_RARE, .pocket = 1 + 2, .passage = 1,
      .n_doors = 3, .doors = { DL(1, 0), DR(2, 4), DR(4, 7) } },
    { .name = "Claustro alto", .blocks = 3, .level = 2, .nave = 2, .type = RT_NORMAL, .chest = 1,
      .prize_min_rar = ARPG_RAR_RARE, .pocket = 1 + 2, .passage = 1,
      .n_doors = 2, .doors = { DL(2, 6), DR(4, 5) } },
    { .name = "Enfermería", .blocks = 3, .level = 2, .nave = 2, .type = RT_NORMAL, .gate = GATE_HOSPITAL, .passage = 1,
      .n_doors = 2, .doors = { DR(1, 0), DL(5, 9) } },
    { .name = "Osario", .blocks = 3, .level = 3, .nave = 3, .type = RT_NORMAL, .chest = 1,
      .prize_min_rar = ARPG_RAR_EPIC, .pocket = 1 + 2, .passage = 1,
      .n_doors = 2, .doors = { DR(1, 8), DL(4, 10) } },
    { .name = "Capilla del párroco", .blocks = 1, .level = 3, .nave = 3, .type = RT_PARROQUIA, .chest = 1,
      .prize_min_rar = ARPG_RAR_RARE,
      .n_doors = 1, .doors = { DR(1, 9) } },
    { .name = "Galería de la Misa", .blocks = 2, .level = 3, .nave = 3, .type = RT_MISA, .special_block = 1,
      .prize_min_rar = ARPG_RAR_EPIC, .prize_mech = 1 + ARPG_MECH_ZARZA, .gate = GATE_MISA,
      .n_doors = 1, .doors = { DR(1, 2) } },
    { .name = "Galería de bajada", .blocks = 2, .level = 3, .nave = 3, .type = RT_NORMAL, .chest = 1, .passage = 1,
      .n_doors = 2, .doors = { DR(1, 3), DL(2, 2) } },
    { .name = "Capilla con llave", .blocks = 3, .level = 4, .nave = 4, .type = RT_NORMAL, .chest = 1,
      .prize_min_rar = ARPG_RAR_LEGENDARY, .prize_mech = 1 + ARPG_MECH_DOBLE_SELLO, .gate = GATE_CAPILLA, .locked_door = 2, .passage = 1,
      .n_doors = 2, .doors = { DL(1, 2), DR(5, 0) } },
    { .name = "Galería de la monjaraña", .blocks = 2, .level = 4, .nave = 4, .type = RT_MONJARANA, .special_block = 1,
      .prize_min_rar = ARPG_RAR_EPIC,
      .n_doors = 1, .doors = { DL(1, 3) } },
    { .name = "Cripta", .blocks = 1, .level = 5, .nave = 4, .type = RT_CRIPTA, .special_block = 0,
      .prize_min_rar = ARPG_RAR_LEGENDARY, .down_exit = 1 + 3, .n_doors = 0 },
};

#if ENC_START_CAMPANERO
static int s_room = ENC_ROOM_CRIPTA;          // test variant: the first strip is the boss room, no camp in between
#elif ENC_START_TOMAS
static int s_room = 10;                       // partial ROM: the first strip is the Capilla del parroco (room id 10)
#else
static int s_room;                            // room loaded now (enc_room_select before strip_start)
#endif
static int s_mission_now = 1;                 // mission in progress (1..6) when the room was selected; from M3 on it picks the groups (s_mission_groups)
static int s_world_bonus;                     // arpg_quest_world_tier() when the room was selected (peldaño of its groups, see tier_step)
static int s_from_room = -1;                  // room the hero came from (where he lands), -1 = from the camp
static const RoomDef *room_def(void) { return &s_rooms[s_room]; }

// ---------------------------------------------------------------------------
// Huida de Terror (M5, DESIGN.md 7): state that outlives the rooms. The escape runs from the end of Sor Leonor's bridge until the hero walks into the camp
// (success, arpg_campaign_arrive_on_foot), dies or retreats (enc_huida_cancel). Route: 14 -> 3 -> 12 -> 2 -> 13 -> 0 -> camp. The code is below the scene of Leonor.
// ---------------------------------------------------------------------------
#define HUIDA_ROUTE_N 6
static const uint8_t s_huida_route[HUIDA_ROUTE_N] = { 14, 3, 12, 2, 13, 0 };   // Galeria de la monjarana, Nave 4, Galeria de bajada, Nave 3, Capilla con llave, Nave 1
static uint8_t s_huida;                       // 1 = the escape is on (Leonor's bridge has begun)
static uint8_t s_huida_started;               // 1 = the hero has the control back (the bridge begins): the clock runs
static uint8_t s_huida_placed;                // witnesses of this room are in the pool (reset with every room)
static int s_huida_leo_t;                     // frames until Leonor comes in through the door of this room; -1 = she is here already (or none is due)
static int s_arr_x, s_arr_y;                  // where the hero landed in this room (enc_room_arrival): Leonor comes in there
typedef struct {
    uint16_t clock;        // 0  frames of the clock left (poke it to speed the scenarios up)
    uint8_t on;            // 2  the escape is on
    uint8_t started;       // 3  the clock runs (the bridge has begun)
    uint8_t spiders;       // 4  spiders of the escape alive now
    uint8_t witnesses;     // 5  witnesses standing still now
    uint8_t leo;           // 6  pool slot of Leonor + 1 in this room (0 = she is not here)
    uint8_t recycled;      // 7  spiders recycled by the cap since boot
    uint8_t turned;        // 8  witnesses turned into spiders since boot
    uint8_t peak;          // 9  most spiders alive at once since boot
    uint8_t placed;        // 10 witnesses placed in this room
    uint8_t pad;
} HuidaDbg;
volatile HuidaDbg g_huida_dbg;
static int huida_route_index(int room) {
    for (int i = 0; i < HUIDA_ROUTE_N; i++) if (s_huida_route[i] == room) return i;
    return -1;
}
static int huida_on_route(int room) { return s_huida && huida_route_index(room) >= 0; }
static int huida_here(void) { return huida_on_route(s_room); }
static int is_boss_stage(int k) {             // block k holds the boss machinery (Cripta)
    const RoomDef *r = room_def();
    return r->type == RT_CRIPTA && k == r->special_block;
}
// block k holds the fixed group of a special encounter of two blocks (la Misa, la monjarana)
static int is_special_stage(int k) {
    const RoomDef *r = room_def();
    return (r->type == RT_MISA || r->type == RT_MONJARANA) && k == r->special_block;
}
static int boss_number(int k) { (void)k; return 0; }   // life: ARPG_BOSS_HP_PCT(n); the Abanderado of the Cripta is the only one
static int tier_of_stage(int k) { (void)k; const int l = room_def()->level; return l <= 2 ? 0 : l <= 4 ? 1 : 2; }
static int boss_mona_cap(int n) { return n == 0 ? 8 : 12; }   // live Monaguillos of each boss

static int s_first_block = ENC_FIRST_BLOCK;
static int s_active_boss_k;                   // block of the boss fight of this room
static uint32_t s_seed;
static uint8_t s_plant[ENC_STAGES];           // plant (props) of each block
static uint8_t s_mirror[ENC_STAGES];
// Placement of the poster (tools/encuentros/gen_salas_rom.py): when a block has one, it replaces the hashed plant and group.
static const RoomLayout *layout_of(int k) {
    if (s_room < 0 || s_room >= ENC_ROOM_COUNT || k < 0 || k >= ENC_STAGES) return 0;
    if (g_enc_debug.force_group) return 0;               // debug: a forced group of the generic table replaces the poster's
    return s_room_layouts[s_room][k].valid ? &s_room_layouts[s_room][k].l : 0;
}
static uint8_t s_tier[ENC_STAGES];            // plant tier of each block (stats only)

// Persistence (g_arpg): what died stays dead until the hero sleeps. A boss or miniboss uses the boss bit of the room, a group
// the bit of its block.
static int block_is_dead(int k) {
    if (is_boss_stage(k) || is_special_stage(k)) return (g_arpg.boss_dead >> s_room) & 1;
    return (g_arpg.dead_groups[s_room] >> k) & 1;
}
static void block_mark_dead(int k) {
    if (is_boss_stage(k) || is_special_stage(k)) {
        g_arpg.boss_dead |= (uint16_t)(1u << s_room);
        g_arpg.boss_ever |= (uint16_t)(1u << s_room);
    } else {
        g_arpg.dead_groups[s_room] |= (uint8_t)(1u << k);
    }
}

static int s_end_demo_pending;                // the Cripta boss fell for the first time: the end-of-demo card is due after its victory

static void prize_relic(const RoomDef *room, int level_bonus, int min_rar, int px, int py) {
    uint32_t rng = (uint32_t)(s_room + 1) * 2246822519u ^ (uint32_t)(px * 73856093 ^ py * 19349663) ^ ((uint32_t)room->level * 3266489917u);
    ArpgInvItem it;
    arpg_relic_roll(&it, arpg_loot_level(room->level, level_bonus, &rng), min_rar, &rng);   // campana sobre el peldaño de la sala
    if (min_rar == ARPG_RAR_LEGENDARY) {                // the boss reward goes straight to the bag/stash: the hero leaves for the camp at once
        if (arpg_inv_add(&it) >= 0 || arpg_inv_stash_add(&it) >= 0) {
            pickups_toast("Reliquia legendaria", 180);
            arpg_progress_save();
            return;
        }
    }
    pickups_spawn_relic(TO_FIXED(px), TO_FIXED(py - 24), &it);
}

// Fixed relic of a room (RoomDef.prize_mech): goes to the floor above the hero, like any other drop.
static void prize_fixed(const RoomDef *room, int px, int py) {
    ArpgInvItem it;
    arpg_inv_make_fixed_prize(&it, room->prize_mech - 1);
    pickups_spawn_relic(TO_FIXED(px), TO_FIXED(py - 24), &it);
}

// ---------------------------------------------------------------------------
// Mission encounters (DESIGN.md 7, "Seis penitencias" v5; arpg_quest.h). One row per mission: the room and block whose group falls to hand
// over the object, and what the fall pays in xp (instead of ARPG_XP_SPECIAL; not twice). The group that stands in that block today is the
// encounter of the mission (the miniboss rooms keep theirs: Parroquia, la Misa, la monjarana; the Galeria del secreto holds the Tribunal of M1 until M1 is delivered; the Nave 3 block
// is a normal group for now). The second wave of sessions replaces each one HERE: mission_encounter_group() is the hook that picks the
// group of the encounter (-1 = keep the room's own), and mission_encounter_fell() runs when it falls. M6 pays nothing here: the xp of the boss.
// ---------------------------------------------------------------------------
typedef struct { uint8_t room, block; uint16_t xp; } MissionEncounter;
static const MissionEncounter s_mission_enc[QUEST_COUNT] = {
    [QUEST_SELLO]      = { 5, 0, 120 },    // M1 Tribunal del Claustro: Galeria del secreto
    [QUEST_LISTA]      = { 10, 0, 60 },    // M2 don Tomas: Capilla del parroco
    [QUEST_CLAVO]      = { 2, 2, 260 },    // M3 Bartolome: north block of Nave 3
    [QUEST_LLAVE]      = { 11, 1, 280 },   // M4 Anselmo: Galeria de la Misa
    [QUEST_DENUNCIA]   = { 14, 1, 380 },   // M5 Sor Leonor: Galeria de la monjarana
    [QUEST_ABANDERADO] = { 15, 0, 0 },     // M6 El Abanderado: the boss of the Cripta
};
static const char *const s_quest_names[QUEST_COUNT] = {
    "Sello del Claustro", "Lista del coro", "Clavo de Tadeo", "Llave de la capilla", "Denuncia de Sor Leonor", "Estandarte del Abanderado"
};
// Mission whose encounter lives in block k of the current room, -1 if none.
static int mission_at(int k) {
    for (int q = 0; q < QUEST_COUNT; q++)
        if (s_mission_enc[q].room == s_room && s_mission_enc[q].block == k) return q;
    return -1;
}
// Group of the encounter of mission q (G_*), or -1 to keep what the room has.
// M1: the Tribunal only until M1 is delivered; then the room draws normal groups (Ojos unlocked).
// M3: Bartolome's group while the Clavo is in force (until delivered).
static int mission_encounter_group(int q) {
    if (q == QUEST_SELLO && !arpg_quest_delivered(QUEST_SELLO)) return G_TRIBUNAL;
    if (q == QUEST_CLAVO && arpg_quest_delivered(QUEST_LISTA) && !arpg_quest_delivered(QUEST_CLAVO)) return G_BARTOLOME;
    return -1;
}
// The encounter of mission q fell (first time its object is handed over): hook for scenes or rewards of the second wave.
// M5: the false group of Sor Leonor fell, the Denuncia is in the hero's hands and the apagon (or, once seen, her bridge alone) begins (leo_group_fell).
static void voto_fulfilled(void);
static void leo_group_fell(void);
static int leo_seen(void);
static void mission_encounter_fell(int q) {
    if (q == QUEST_CLAVO) voto_fulfilled();
    if (q == QUEST_DENUNCIA) leo_group_fell();
}

// Mission objects: handed once, when the block of the encounter falls. Taking one repopulates every other room
// (the world rest of arpg_world_rest, the groups part), one peldaño harder when the hero walks back; the room of the boss stays as it is.
static void quest_revive_others(void) {
    for (int r = 0; r < ENC_ROOM_COUNT; r++) {
        if (r == s_room) continue;
        g_arpg.dead_groups[r] = 0;
        g_arpg.boss_dead &= (uint16_t)~(1u << r);
    }
}
static void quest_pick(int q) {
    if (arpg_quest_has(q)) return;                                  // never handed twice
    arpg_quest_pick(q);
    arpg_log_event(CLOG_PICK, g_quest_logname[q]);
    if (q != QUEST_ABANDERADO) {
        arpg_log_event(CLOG_MINIBOSS, g_quest_logname[q]);
        if (s_mission_enc[q].xp && !(q == QUEST_DENUNCIA && leo_seen()) && !((g_arpg.quest_xp_paid >> q) & 1)) {   // xp only the first time the object is picked (a revived boss pays nothing again)
            g_arpg.quest_xp_paid |= (uint8_t)(1u << q);
            arpg_add_xp(s_mission_enc[q].xp);
        }   // the reward of the mission, instead of the xp of a special encounter (the Huida repeated after a death pays nothing again)
        mission_encounter_fell(q);
    }
    quest_revive_others();
    sfx_play(SND_PICKUP_ORB, -1);
    pickups_toast(s_quest_names[q], 180);
    pickups_toast_next("Llévalo a la hoguera del campamento", 180);   // right after the name
}

// Pending save of the progress after a room clear: written a moment later (or when leaving the room, on the loading screen).
#define SAVE_DELAY_FRAMES 90
static int s_save_delay;

// Guaranteed rewards when a group, a miniboss or the boss of the room falls (DESIGN.md 7). The relic drops a little above the hero.
static void clear_rewards(const RoomDef *room, int k, int first_time, int px, int py) {
    // The xp of a mission encounter is handed with its object (quest_pick); a special encounter that is not a mission keeps ARPG_XP_SPECIAL.
    if ((room->type == RT_PARROQUIA || is_special_stage(k)) && mission_at(k) < 0) arpg_add_xp(ARPG_XP_SPECIAL);
    if (room->type == RT_CRIPTA && is_boss_stage(k)) arpg_log_event(CLOG_BOSS, 0);
    if (is_special_stage(k)) {
        if (room->prize_mech && first_time) prize_fixed(room, px, py);   // la Misa: Zarza, the first time
        else prize_relic(room, 1, ARPG_RAR_EPIC, px, py);
    } else if (room->type == RT_CRIPTA && is_boss_stage(k)) {
        if (first_time) {                                           // later visits give loot and xp only
            prize_relic(room, 1, ARPG_RAR_LEGENDARY, px, py);
            s_end_demo_pending = 1;
        }
    }
    if (mission_at(k) >= 0) quest_pick(mission_at(k));
    if (room->type == RT_PARROQUIA) s_save_delay = SAVE_DELAY_FRAMES;   // the SD write stalls ~4 frames: not on the frame the group falls
}

typedef struct {
    uint8_t spawned, awake, cleared, wave2_done, barrier_open, back_closed, verja_opening, verja_lift, back_lift;
    // Rooms (salas ARPG). Offsets 9 and 10 are read by scenarios/salas_captura.json (sizeof is 11).
    uint8_t chest_open, altar_touched;
} EncRuntime;
static EncRuntime s_rt[ENC_STAGES];
// Members of each block placed so far (bit = ordinal in the group): a member is placed when the hero comes close to its post,
// so a room of 35 never needs more than the 24 slots. s_member_full is the mask of the whole group, s_member_seen the ones already
// counted in EncStats.members_placed, s_slot_member the ordinal of the member living in each pool slot (0xFF: not a placed member).
static uint16_t s_member_mask[ENC_STAGES], s_member_full[ENC_STAGES], s_member_seen[ENC_STAGES];
static uint8_t s_slot_member[64];
// Rooms of passage (DESIGN.md 12). Extra groups (s_xg): one small group per listed block, its own pack XG_PACK0 + block, independent of the group of
// the block (own wake, never shuts an exit, not needed to clear the block). s_xg_mask = members placed (bit = ordinal), s_xg_awake / s_xg_skip =
// bit per block (skip: the group of the block was dead when the room was loaded, so the block stays empty). s_respawned = blocks whose group came
// back by walking in through a door: it does not shut exits (cl_tramo_live).
#define XG_PACK0 3
#define XG_MEMBERS 3
static uint8_t s_xg_mask[ENC_STAGES], s_xg_awake, s_xg_skip, s_respawned;
// [0] extra members placed this visit, [1] extra members alive now, [2] placements given up, [3] s_respawned, [4] s_xg_skip, [5] s_xg_awake, [6] times the respawn rule revived a group since boot
volatile uint8_t g_xg_dbg[8];
static void leo_reset(void);
static void ans_reset(void);
extern volatile uint8_t g_leo_dbg[8];
static int leo_room(void);
static int s_leo_slot = -1;       // pool slot of Leonor once placed (for the scenarios' mailbox)
static int s_exit_room = -1;                  // crossing requested by enc_update(), consumed by main.c
static int s_victory;                         // never set: the dungeon has no victory (enc_victory stays for the HUD)
// Reja (RoomDef.gate): cruza la sala de pared a pared en su ultimo bloque hasta que el heroe lleva lo que pide. La de la capilla
// va entre la entrada y el cofre; las de las naves 1 y 4 tapan el arco de la puerta de arriba.
#define ENC_GATE_LOCAL_Y 90         // block-local y (block 1) of the base of the reja of the capilla; the shortcut door and the chest are in block 2, beyond it
#define ENC_ALTAR_HIGH_Y 66          // block-local y of the high altar (the reja stands at 6)
#define ENC_ALTAR_ARRIVE_Y 36        // block-local y where the travel from the camp lands: in front of the reja, north of the altar and of the chest (90)
#define ENC_GATE_MISA_Y 250         // block-local y (block 1) of the base of the reja of the Galeria de la Misa: the art of the opening of block 0 (cut face from -40 of its block) starts at 344 here, so bars (194..250) and shadow (to 280) stay 64 px clear
#define ENC_GATE_HOS_Y 340          // block-local y (block 1) of the base of the reja of the Enfermeria: block 1 has no lateral opening (those of the room are in blocks 0 and 2)
#define ENC_GATE_BARS_H 90          // an inner reja keeps free of pieces the strip [base - ENC_GATE_BARS_H, base + ENC_GATE_SHADOW_H): its bars (56 px) and the shadow they cast
#define ENC_GATE_SHADOW_H 30
#define ENC_GATE_UP_LOCAL_Y 6       // block-local y of the base of a reja that closes the upper door: at the threshold, at the foot of the back wall
#define ENC_CAMP_EXIT_PX 14         // the hero leaves Nave 1 for the camp this far above the bottom edge of its first block
#define ENC_DOWN_ARRIVE_PX 128      // block-local y where the hero lands under the upper door after walking down (below the reja, out of reach of the door)
static uint8_t s_down_armed;  // the foot exit only fires once the hero has been above it (the Cripta lands a few px from the edge)
#define ENC_GATE_NEAR_PX 40         // with the key, the reja rises when the hero is this close to its line
static uint8_t s_gate_lift, s_gate_opening, s_gate_open;
static int s_pocket_prev = -1;   // block the hero stood in the previous frame (pocket wake: crossing into a block)
static uint16_t s_gate_toast_cd;

// ---------------------------------------------------------------------------
// Reja de cierre (DESIGN.md "Reja de cierre", rule by tramo): an exit is shut while a live group stands in the blocks between the entrance
// of the visit and the block of that exit (both included); the exit of the entrance is never shut. The reja is the same as the key one, in
// dull ember. Exit slots: the back door, the foot of the room (Nave 1 -> camp, Naves 2..4 -> down) and each lateral opening.
// s_cl_mask = slots whose reja is down (body barrier + gate drawn); each one rises (s_cl_opening) as soon as its own tramo is clear. Dead
// groups stay dead (g_arpg.dead_groups), so a cleared room never closes again. Secret pockets never count (RoomDef.pocket).
// ---------------------------------------------------------------------------
enum { CL_BACK = 0, CL_FOOT = 1, CL_SIDE0 = 2, CL_SLOTS = 5 };
#define CL_BACK_Y ENC_GATE_UP_LOCAL_Y   // block-local y of the base of the gate at the threshold of the back wall
#define CL_FOOT_Y (ENC_BLOCK_H - 18)    // block-local y of the base of the gate at the foot of the room
#define CL_LIFT_STEP 2                  // px per frame the vertical gates rise (ENC_VERJA_H = 56: 28 frames)
#define CL_SLIDE_STEP 9                 // px per frame a lateral gate slides back (ARPG_ROOM_HOLE_H_PX = 256: 29 frames)
static uint8_t s_cl_mask;               // bit per slot: its reja is down
static uint8_t s_cl_opening;            // bit per slot: the tramo of that exit is clear, its reja rises
static uint8_t s_cl_toast;              // "Limpia la sala" already shown in this visit
static uint8_t s_lat_t;                 // frame counter of the flames of the lateral reja (cl_update)
static uint16_t s_cl_lift[CL_SLOTS];    // 0 = down; ENC_VERJA_H (vertical) / ARPG_ROOM_HOLE_H_PX (lateral) = risen
static int cl_rect(int slot, int *blk, int *x, int *y, int *w, int *h);
static void cl_init(void);
// Voto de Abstencion (M3) and the arena of Bartolome: see the block after enc_update's hero position (voto_*, bart_*).
#define BART_MEMBER 7                   // slot of the group grid of G_BARTOLOME that is Bartolome (the first Cireneo)
static uint8_t s_bart_st;               // entrance scene of Bartolome: 0 none, 1 talking, 2 done
static uint8_t s_voto_enter;             // 1 = "Bajo el Voto" is due (first frame of the room)
static uint8_t s_seal_cd;               // frames before the "Bartolome no te recibe" toast can repeat
static int voto_vigente(void);
static int voto_ignora(int k);
static int voto_seals(int k);
static void voto_update(int py);
static int bart_wake_gate(int k);
static int bart_post(int g, int i, int *lx, int *ly);
static int group_of_block(int k);

// The inner gates (Enfermeria, Misa, Capilla con llave) cross the room beside the lateral entrance, where no opening of a door reaches; the others close the back door.
static int gate_inner(int g) { return g == GATE_HOSPITAL || g == GATE_MISA || g == GATE_CAPILLA; }
// A reja of the key must cut the room from solid wall to solid wall: never at the height of a lateral opening (the hole of a door is 96..352 of
// its block, its art starts 40 px above the block), or the hole beside the bars looks (and is) a way round.
static int gate_block(void) {
    const RoomDef *r = room_def();
    return gate_inner(r->gate) ? 1 : r->blocks - 1;
}
static int gate_local_y(void) {
    const int g = room_def()->gate;
    return g == GATE_MISA ? ENC_GATE_MISA_Y : g == GATE_HOSPITAL ? ENC_GATE_HOS_Y : gate_inner(g) ? ENC_GATE_LOCAL_Y : ENC_GATE_UP_LOCAL_Y;
}
// What the reja of this room asks for (DESIGN.md 7, "Seis rejas estrictas de llave"): carrying counts, so the hero walks through with the object in hand.
static int gate_satisfied(void) {
    if (huida_here() && !gate_inner(room_def()->gate)) return 0;   // the escape: the Cripta (and the back doors) stay shut even with the Denuncia in his hands
    switch (room_def()->gate) {
    case GATE_HOSPITAL: return arpg_quest_has(QUEST_SELLO);
    case GATE_NAVE2:    return arpg_quest_has(QUEST_SELLO) && arpg_quest_has(QUEST_LISTA);
    case GATE_MISA:     return arpg_quest_has(QUEST_CLAVO);
    case GATE_CAPILLA:
    case GATE_NAVE4:    return arpg_quest_has(QUEST_LLAVE);
    case GATE_CRIPTA:   return arpg_quest_has(QUEST_DENUNCIA);
    default:            return 1;
    }
}
static const char *gate_hint(void) {
    if (huida_here()) return "Cerrado";
    switch (room_def()->gate) {
    case GATE_HOSPITAL: return "Necesitas el Sello del Claustro";
    case GATE_NAVE2:    return arpg_quest_has(QUEST_SELLO) ? "Necesitas la Lista del Coro" : "Necesitas el Sello del Claustro";
    case GATE_MISA:     return "Necesitas el Clavo de Tadeo";
    case GATE_CAPILLA:
    case GATE_NAVE4:    return "Necesitas la Llave de la Capilla";
    default:            return "Necesitas la Denuncia de Sor Leonor";
    }
}
// What opens the reja of this room, as a mask of QUEST_* bits (the icons of the "abre la reja" notice) and its text.
static int gate_icons(void) {
    switch (room_def()->gate) {
    case GATE_HOSPITAL: return 1 << QUEST_SELLO;
    case GATE_NAVE2:    return (1 << QUEST_SELLO) | (1 << QUEST_LISTA);
    case GATE_MISA:     return 1 << QUEST_CLAVO;
    case GATE_CAPILLA:
    case GATE_NAVE4:    return 1 << QUEST_LLAVE;
    default:            return 1 << QUEST_DENUNCIA;
    }
}
static const char *gate_opens_msg(void) {
    switch (room_def()->gate) {
    case GATE_HOSPITAL: return "El Sello del Claustro abre la reja";
    case GATE_NAVE2:    return "El Sello y la Lista abren la reja";
    case GATE_MISA:     return "El Clavo de Tadeo abre la reja";
    case GATE_CAPILLA:
    case GATE_NAVE4:    return "La Llave de la Capilla abre la reja";
    default:            return "La Denuncia de Sor Leonor abre la reja";
    }
}
static uint16_t s_gate_told;                  // bit per GATE_* type: the "abre la reja" notice was already shown since power-on (RAM only)
static int s_boss_locked;                     // the bottom barrier of the boss room is closed (boss mode)
static int s_deaths;
static int s_was_dead;
static int s_fx_timer, s_fx_x, s_fx_y;        // ring on the floor (nothing sets it now: no relicarios)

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

static void boss_set_barriers(int closed);
static void boss_spawn_escort(EnemyType type, int floor_x);

// Sheet of the Abanderado (DESIGN.md 17.4.7). Floors 5 and 10 share the escort of the prototype: 2 Ojos and 1 Cireneo
// per phase, one that falls comes back from the top ~4 s later.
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
// Sheet of the Campanero de Animas (DESIGN.md 9). Posts in floor coordinates of the boss block (see s_campanero_pieces).
#define CAMP_BOSS_X 104                      // the bell hangs centre-up, in the open
#define CAMP_BOSS_Y 70
#define CAMP_OJO_X 20                        // fixed post of the Ojo, on the left side; he respawns here
#define CAMP_OJO_Y 250
#define CAMP_MONJA_X 74                      // she prays near the boss, in the open (inside ARPG_MONJA_PRAY_RADIUS of him)
#define CAMP_MONJA_Y 82
#if ENC_START_CAMPANERO
static const BossEscortDef s_campanero_escort_1[] = {
    { ENEMY_TYPE_SHOOTER, 1, 720, { CAMP_OJO_X, CAMP_OJO_X } },
    { ENEMY_TYPE_MONJA, 1, 1200, { CAMP_MONJA_X, CAMP_MONJA_X } },
};
static const BossEscortDef s_campanero_escort_2[] = {
    { ENEMY_TYPE_SHOOTER, 1, 720, { CAMP_OJO_X, CAMP_OJO_X } },
    { ENEMY_TYPE_MONJA, 1, 1200, { CAMP_MONJA_X, CAMP_MONJA_X } },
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
#endif
// Test room (variant arpg-campanero): the Cripta block gets 5 columns in staggered rows and 2 statues at the sides.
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
#if ARPG_OJO_TEST
// Test room (variant arpg-ojo): every block of every room holds the same columns, near the foot of the block where the hero
// lands, so one is always at hand to hide from the Ojo of ojo_test.c. Nominal top-left in block px (snapped to the kit phases).
static const EncPieceDef s_ojo_test_pieces[] = {
    { STRIP_PIECE_COLUMNA_ENTERA, 120, 184 },
    { STRIP_PIECE_COLUMNA_ENTERA, 24, 120 },
    { STRIP_PIECE_COLUMNA_ENTERA, 136, 72 },
};
#endif
#if ENC_START_CAMPANERO
static const EncEnemyDef s_campanero_enemies[] = {
    { ENC_E_CAMPANERO, ENC_S_AWAKE, CAMP_BOSS_X, CAMP_BOSS_Y },
    { ENC_E_OJO, ENC_S_AWAKE, CAMP_OJO_X, CAMP_OJO_Y },
    { ENC_E_MONJA, ENC_S_AWAKE, CAMP_MONJA_X, CAMP_MONJA_Y },
};
static const BossDef *boss_def_of(int n) { (void)n; (void)&s_abanderado_def; return &s_campanero_def; }   // the test room has only the Campanero
#else
static const BossDef *boss_def_of(int n) { (void)n; return &s_abanderado_def; }
#endif

static void room_art_prepare_current(void);
static void lat_cache_attach(void);

void enc_init(uint32_t seed) {
    s_seed = seed ? seed : 1u;
    const RoomDef *room = room_def();
    // Lives of the zone (DESIGN-ROGUELIKE.md 6.13.6): two beams for an Exvoto, three for the Ojo and the Cireneo.
    g_enemy_tuning[ENEMY_TYPE_EXVOTO].max_hp = ENC_HP_EXVOTO;
    g_enemy_tuning[ENEMY_TYPE_MONAGUILLO].max_hp = ENC_HP_MONAGUILLO;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].max_hp = ENC_HP_CIRENEO;
    g_enemy_tuning[ENEMY_TYPE_SHOOTER].max_hp = ENC_HP_OJO;
    g_enemy_tuning[ENEMY_TYPE_ABANDERADO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : ENC_HP_ABANDERADO;
    g_enemy_tuning[ENEMY_TYPE_CAMPANERO].max_hp = g_enc_debug.boss_hp ? g_enc_debug.boss_hp : 3000;   // DESIGN.md 9
    // The Cireneo of v2: it chases below the hero's pace so the player can break away and charge the beam,
    // telegraphs 0.75 s and then charges very fast.
    g_enemy_tuning[ENEMY_TYPE_CHARGER].speed = 105;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].telegraph_duration = 45;
    g_enemy_tuning[ENEMY_TYPE_CHARGER].charge_speed = 1000;
    // Plants (props) of each block: a hashed sequence, never the same plant twice in a row (the boss block does not count).
    int prev_plant = -1;
    for (int k = 0; k < ENC_STAGES; k++) {
        s_tier[k] = (uint8_t)tier_of_stage(k);
        s_mirror[k] = (uint8_t)(pick_hash(k, 99) & 1u);
#if ARPG_OJO_TEST
        s_mirror[k] = 0;             // arpg-ojo: the test columns always stand where ojo_test.c expects them
#endif
        if (layout_of(k)) s_mirror[k] = 0;     // the poster's placement is not mirrored
        s_plant[k] = 0;
        if (k >= room->blocks || is_boss_stage(k)) continue;
        const int range = ENC_PLANT_COUNT - (prev_plant >= 0 ? 1 : 0);
        int p = (int)(pick_hash(k, 7) % (uint32_t)range);
        if (prev_plant >= 0 && p >= prev_plant) p++;          // skips the plant of the block before
        s_plant[k] = (uint8_t)p;
        prev_plant = p;
    }
    if (g_enc_debug.force_plant > 0 && g_enc_debug.force_plant <= ENC_PLANT_COUNT) {   // debug: the first block on demand
        s_plant[0] = (uint8_t)(g_enc_debug.force_plant - 1);
        s_mirror[0] = 0;
        if (g_enc_debug.force_tier > 0 && g_enc_debug.force_tier <= 3) s_tier[0] = (uint8_t)(g_enc_debug.force_tier - 1);
    }
    memset(s_rt, 0, sizeof(s_rt));
    memset(s_member_mask, 0, sizeof(s_member_mask));
    memset(s_xg_mask, 0, sizeof(s_xg_mask));
    s_xg_awake = s_xg_skip = 0;
    g_xg_dbg[0] = g_xg_dbg[1] = g_xg_dbg[2] = 0;
    memset(s_member_full, 0, sizeof(s_member_full));
    memset(s_member_seen, 0, sizeof(s_member_seen));
    memset(s_slot_member, 0xFF, sizeof(s_slot_member));
    leo_reset();
    ans_reset();
    g_enc_stats.members_placed = 0;
    g_enc_stats.placed_ojos = g_enc_stats.placed_cireneos = g_enc_stats.placed_monjas = g_enc_stats.placed_monaguillos = 0;
    g_enc_stats.placed_orantes = g_enc_stats.orante_hp_max = g_enc_stats.orantes_guard = 0;
    g_enc_stats.orante_hp_min = 255;
    // Rooms have no gates (salas ARPG): both lifts start raised, so no rastrillo is drawn anywhere.
    for (int i = 0; i < ENC_STAGES; i++) { s_rt[i].back_lift = ENC_VERJA_H; s_rt[i].verja_lift = ENC_VERJA_H; }
    s_exit_room = -1;
    s_down_armed = 0;
    s_gate_open = room->gate ? 0 : 1;                      // closed until the hero comes close carrying what it asks for
    s_gate_opening = 0;
    s_gate_lift = room->gate ? 0 : ENC_VERJA_H;
    s_gate_toast_cd = 0;
    s_pocket_prev = -1;
    s_first_block = ENC_FIRST_BLOCK;
    // What the hero already did here (g_arpg): the dead stay dead, the chest stays open, the altar stays lit.
    for (int k = 0; k < room->blocks; k++) {
        if (!block_is_dead(k)) continue;
        s_rt[k].spawned = s_rt[k].awake = s_rt[k].cleared = s_rt[k].wave2_done = s_rt[k].barrier_open = 1;
        s_xg_skip |= (uint8_t)(1u << k);
    }
    g_xg_dbg[3] = s_respawned;
    g_xg_dbg[4] = s_xg_skip;
    if (room->chest && ((g_arpg.chests_open >> s_room) & 1)) s_rt[room->blocks - 1].chest_open = 1;
    if (room->altar && ((g_arpg.altars_lo >> s_room) & 1)) s_rt[room->altar == 2 ? room->blocks - 1 : 0].altar_touched = 1;
    cl_init();
    s_voto_enter = 1;
    g_enc_debug.start_dones = 0;       // a new room never inherits a "apply Dones now" debug request
    s_victory = 0;
    s_boss_locked = 0;
    s_active_boss_k = room->type == RT_CRIPTA ? room->special_block : 0;
    s_was_dead = 0;
    s_fx_timer = 0;
    {
        static const BossHooks hooks = { boss_spawn_escort, boss_set_barriers };
        boss_set_hooks(&hooks);
        boss_reset(boss_def_of(boss_number(0)), s_active_boss_k);
    }
    g_abanderado_max_mona = boss_mona_cap(boss_number(0));
    room_art_prepare_current();
    volatile EncStats *st = &g_enc_stats;
    uint8_t deaths = (uint8_t)s_deaths;
    memset((void *)st, 0, sizeof(EncStats));
    st->deaths = deaths;
    st->orante_hp_min = 255;                  // no praying nun placed yet
    for (int i = 0; i < ENC_STAGES; i++) st->plants[i] = s_plant[i];
    st->plant = s_plant[0];
    st->tier = s_tier[0];
    for (int i = 0; i < ENC_STAGES; i++) st->tiers[i] = s_tier[i];
    st->corridor_enemies = (uint8_t)s_room;
    st->max_hp = HP_U8(g_player_state.max_hp);
    st->hp = HP_U8(g_player_state.hp);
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
    int32_t k = s_first_block - block;          // block k of the room, counted from its foot
    if (k < 0 || k >= room_def()->blocks) return;   // the entrance floor, and the black above the last block
    out->idx = (uint8_t)k;
    if (is_boss_stage((int)k)) {
        out->kind = ENC_BLOCK_BOSS;
        return;
    }
    out->kind = ENC_BLOCK_ENCOUNTER;
    out->plant = s_plant[k];
    out->tier = s_tier[k];
    out->mirror = s_mirror[k];
}

static int door_block(const RoomDef *r, const RoomDoor *d);
static int door_hole_y(const RoomDoor *d);
int enc_block_pieces(int32_t block, EncPiecePlan *out, int max) {
    EncBlock b;
    enc_block_info(block, &b);
    const EncPieceDef *defs = 0;
    int n = 0;
    if (b.kind == ENC_BLOCK_ENCOUNTER) {
        defs = s_plants[b.plant].pieces;
        n = s_plants[b.plant].n_pieces;
        if (room_def()->gate == GATE_CAPILLA) n = 0;           // the room of the reja of the chest has a clear floor (nothing between the gate and the entrance)
        const RoomLayout *lay = layout_of(b.idx);
        if (lay) { defs = lay->pieces; n = lay->n_pieces; }
#if ARPG_OJO_TEST
        defs = s_ojo_test_pieces;
        n = (int)(sizeof(s_ojo_test_pieces) / sizeof(s_ojo_test_pieces[0]));
#endif
    } else if (b.kind == ENC_BLOCK_CORRIDOR) {
        defs = s_corridor_pieces;
        n = (int)(sizeof(s_corridor_pieces) / sizeof(s_corridor_pieces[0]));
    }
#if ENC_START_CAMPANERO
    else if (b.kind == ENC_BLOCK_BOSS) {
        defs = s_campanero_pieces;
        n = (int)(sizeof(s_campanero_pieces) / sizeof(s_campanero_pieces[0]));
    }
#else
    else if (b.kind == ENC_BLOCK_BOSS) {        // the crypt of the poster: its props (the fight itself is the boss's)
        const RoomLayout *lay = layout_of(b.idx);
        if (lay) { defs = lay->pieces; n = lay->n_pieces; }
    }
#endif
    int m = 0;
    // The upper door is not a piece: it is the central arch of the back wall (source/strip.c, apply_room_openings).
    // The lateral openings put an occlusion piece in this block: the south module of the wall hides whoever is behind it.
    {
        const RoomDef *rd = room_def();
        const int k = s_first_block - (int)block;
        for (int i = 0; i < rd->n_doors && m < max; i++) {
            const RoomDoor *d = &rd->doors[i];
            if (d->side == DOOR_UP || door_block(rd, d) != k) continue;
            out[m].piece = d->side == DOOR_LEFT ? STRIP_PIECE_HUECO_IZQ : STRIP_PIECE_HUECO_DER;
            out[m].mirror = 0;
            out[m].lx = (int16_t)(d->side == DOOR_LEFT ? ENC_CAM_X - ENC_FLOOR_X : ENC_FLOOR_W);
            out[m].ly = (int16_t)(door_hole_y(d) + 144);
            m++;
        }
    }
    if (n > max - m) n = max - m;
    for (int i = 0; i < n; i++) {
        // The strip of an inner reja (its bars and their shadow) is free of decor: the pieces that start in it are not placed (the rest of the room keeps its props and their collision).
        if (gate_inner(room_def()->gate) && b.kind == ENC_BLOCK_ENCOUNTER &&
            ((b.idx == gate_block() && defs[i].y >= gate_local_y() - ENC_GATE_BARS_H && defs[i].y < gate_local_y() + ENC_GATE_SHADOW_H) ||
             (b.idx == gate_block() + 1 && gate_local_y() < ENC_GATE_BARS_H && defs[i].y >= ENC_BLOCK_H + gate_local_y() - ENC_GATE_BARS_H))) continue;   // second term: bars that spill into the block to the north
        uint8_t piece = defs[i].piece;
        // One bench group in four is the variant with the broken bench, picked by (block, piece index). Only the
        // groups on tile row 0 of the kit phases have it baked (tile budget; tools/bake_cathedral_kit.py).
        if (piece == STRIP_PIECE_BANCO_GRUPO4 && !layout_of(b.idx) && ((((defs[i].y + 4) >> 3) & 15) == 0) &&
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
    if (b.kind == ENC_BLOCK_ENCOUNTER && !ARPG_OJO_TEST) {      // arpg-ojo: no sacos / alambre, only the test columns
        const EncPlant *pl = &s_plants[b.plant];
        const RoomLayout *lay = layout_of(b.idx);
        const EncRectDef *rdefs = lay ? lay->rects : pl->rects;
        const int nr = room_def()->gate == GATE_CAPILLA ? 0 : lay ? lay->n_rects : pl->n_rects;
        for (int i = 0; i < nr && n < max; i++) {
            const EncRectDef *r = &rdefs[i];
            out[n].kind = r->kind;
            out[n].x = (int16_t)(ENC_FLOOR_X + (b.mirror ? ENC_FLOOR_W - (r->x + r->w) : r->x));
            out[n].y = r->y;
            out[n].w = r->w;
            out[n].h = r->h;
            n++;
        }
    }
    // The reja (RoomDef.gate): a barrier line across the floor until it has risen.
    if (b.kind == ENC_BLOCK_ENCOUNTER && !s_gate_open && room_def()->gate && b.idx == gate_block() && n < max) {
        out[n].kind = ENC_R_BARRERA;
        out[n].x = ENC_FLOOR_X;
        out[n].y = gate_local_y() - ENC_BARRIER_H / 2;
        out[n].w = ENC_FLOOR_W;
        out[n].h = ENC_BARRIER_H;
        n++;
    }
    // The one-way shortcut door of a room with a reja stays walled off while the reja is down: its opening is cut in the wall
    // (the void behind it is drawn), so a body barrier at the floor edge keeps the hero from walking into it.
    if (b.kind == ENC_BLOCK_ENCOUNTER && !s_gate_open && room_def()->locked_door && n < max) {
        const RoomDef *rd = room_def();
        const RoomDoor *ld = &rd->doors[rd->locked_door - 1];
        if (ld->side != DOOR_UP && b.idx == door_block(rd, ld)) {
            out[n].kind = ENC_R_BARRERA;
            out[n].x = (int16_t)(ld->side == DOOR_RIGHT ? ENC_FLOOR_X + ENC_FLOOR_W - ENC_BARRIER_H : ENC_FLOOR_X);
            out[n].y = (int16_t)door_hole_y(ld);
            out[n].w = ENC_BARRIER_H;
            out[n].h = ARPG_ROOM_HOLE_H_PX;
            n++;
        }
    }
    // Broken Voto: the arena of Bartolome is sealed with a body barrier across the south end of its block (invisible; the toast says why).
    if (b.kind == ENC_BLOCK_ENCOUNTER && n < max && voto_seals(b.idx)) {
        out[n].kind = ENC_R_BARRERA;
        out[n].x = ENC_FLOOR_X;
        out[n].y = ENC_BLOCK_H - ENC_BARRIER_H;
        out[n].w = ENC_FLOOR_W;
        out[n].h = ENC_BARRIER_H;
        n++;
    }
    // Reja de cierre: a body barrier in every exit whose reja is down.
    if (b.kind == ENC_BLOCK_ENCOUNTER) {
        for (int s = 0; s < CL_SLOTS && n < max; s++) {
            int blk, x, y, w, h;
            if (!((s_cl_mask >> s) & 1) || !cl_rect(s, &blk, &x, &y, &w, &h) || blk != b.idx) continue;
            out[n].kind = ENC_R_BARRERA;
            out[n].x = (int16_t)x;
            out[n].y = (int16_t)y;
            out[n].w = (int16_t)w;
            out[n].h = (int16_t)h;
            n++;
        }
    }
    // Rooms have no gates (salas ARPG): no top barrier and nothing closes behind the hero. Only the
    // boss lock keeps the bottom edge of its own room closed while the fight lasts.
    if (b.kind == ENC_BLOCK_BOSS && s_boss_locked && b.idx == s_active_boss_k && n < max) {
        out[n].kind = ENC_R_BARRERA;
        out[n].x = ENC_FLOOR_X;
        out[n].y = ENC_BLOCK_H - ENC_BARRIER_H;
        out[n].w = ENC_FLOOR_W;
        out[n].h = ENC_BARRIER_H;
        n++;
    }
    // South edge of the room: the foot of the entrance block is a permanent wall for bodies and bullets (the strip keeps
    // generating floor below it, so without this the hero walks out of the map).
    if ((b.kind == ENC_BLOCK_ENCOUNTER || b.kind == ENC_BLOCK_BOSS) && b.idx == 0 && n < max) {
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
    // 0 free, 1 bodies, 2 low cover, 3 bodies and bullets: sacos are low cover (the hero crouches behind them, DESIGN-ROGUELIKE.md 6.9),
    // the alambre stops bodies, the barrier stops bullets too
    return rect_kind == ENC_R_BARRERA ? 3 : rect_kind == ENC_R_SACOS ? 2 : 1;
}

// ---------------------------------------------------------------------------
// Runtime
// ---------------------------------------------------------------------------

static int block_of_encounter(int k) { return s_first_block - k; }    // one floor per block, no corridors
static int window_top(int block) { return block * ENC_BLOCK_H + (int)strip_shift_total_px(); }

static EnemyType enemy_type_of(uint8_t t) {
    switch (t) {
    case ENC_E_CIRENEO:    return ENEMY_TYPE_CHARGER;
    case ENC_E_OJO:        return ENEMY_TYPE_SHOOTER;
    case ENC_E_ABANDERADO: return ENEMY_TYPE_ABANDERADO;
    case ENC_E_CAMPANERO:  return ENEMY_TYPE_CAMPANERO;
    case ENC_E_MONAGUILLO: return ENEMY_TYPE_MONAGUILLO;
    case ENC_E_BEBE:       return ENEMY_TYPE_BEBE;
    case ENC_E_PARROCO:    return ENEMY_TYPE_PARROCO;
    case ENC_E_MONJA:      return ENEMY_TYPE_MONJA;
    default:               return ENEMY_TYPE_EXVOTO;
    }
}

// ---------------------------------------------------------------------------
// Rooms (salas ARPG): doors, lateral openings and where the hero lands.
// ---------------------------------------------------------------------------

// Block of a door (stage k of the room) and the top of its hole inside the block.
static int door_block(const RoomDef *r, const RoomDoor *d) { return d->side == DOOR_UP ? r->blocks - 1 : (d->screen - 1) / 2; }
static int door_hole_y(const RoomDoor *d) { (void)d; return ARPG_ROOM_HOLE_Y_PX; }

static int cl_slot_of_door(const RoomDef *r, int i) { return r->doors[i].side == DOOR_UP ? CL_BACK : CL_SIDE0 + i; }

// Body barrier of an exit slot: the block of the room it lies in and its rectangle inside that block (block-local px).
static int cl_rect(int slot, int *blk, int *x, int *y, int *w, int *h) {
    const RoomDef *r = room_def();
    if (slot == CL_BACK) { *blk = r->blocks - 1; *x = ENC_FLOOR_X; *y = CL_BACK_Y - 4; *w = ENC_FLOOR_W; *h = 8; return 1; }
    if (slot == CL_FOOT) { *blk = 0; *x = ENC_FLOOR_X; *y = CL_FOOT_Y - 8; *w = ENC_FLOOR_W; *h = 8; return 1; }
    const int i = slot - CL_SIDE0;
    if (i < 0 || i >= r->n_doors || r->doors[i].side == DOOR_UP) return 0;
    const RoomDoor *d = &r->doors[i];
    *blk = door_block(r, d);
    *x = d->side == DOOR_RIGHT ? ENC_FLOOR_X + ENC_FLOOR_W - ENC_BARRIER_H : ENC_FLOOR_X;
    *y = door_hole_y(d);
    *w = ENC_BARRIER_H;
    *h = ARPG_ROOM_HOLE_H_PX;
    return 1;
}

int enc_room_openings(int32_t block, EncRoomOpening *out, int max) {
    const RoomDef *r = room_def();
    const int k = s_first_block - (int)block;
    int n = 0;
    if (k < 0 || k >= r->blocks) return 0;
    for (int i = 0; i < r->n_doors && n < max; i++) {
        const RoomDoor *d = &r->doors[i];
        if (d->side == DOOR_UP || door_block(r, d) != k) continue;
        out[n].x = (int16_t)(d->side == DOOR_RIGHT ? (ENC_FLOOR_X + ENC_FLOOR_W) : ENC_CAM_X);
        out[n].y = (int16_t)door_hole_y(d);
        out[n].w = (int16_t)ARPG_ROOM_HOLE_W_PX;
        out[n].h = (int16_t)ARPG_ROOM_HOLE_H_PX;
        n++;
    }
    return n;
}

int enc_block_has_door(int32_t block) {
    const RoomDef *r = room_def();
    if (s_first_block - (int)block != r->blocks - 1) return 0;
    for (int i = 0; i < r->n_doors; i++) if (r->doors[i].side == DOOR_UP) return 1;
    return 0;
}

int enc_room_top_block(void) { return s_first_block - (room_def()->blocks - 1); }

static void tomas_reset(void);
static int voto_vigente(void);
// Rooms of passage (DESIGN.md 12): walking in through a door brings back the normal groups the hero killed here. Not the encounters of a mission
// (mission_at: Tribunal, Tomas, Bartolome, Anselmo, Leonor), not the bosses (boss_dead is another bit), not under the Voto de Abstencion nor in the
// Huida de Terror. The camp entrance does its own world rest (arpg_world_rest). The revived groups do not shut the exits (s_respawned).
static void respawn_normal_groups(int from_room) {
    s_respawned = 0;
    if (from_room < 0 || !room_def()->passage || huida_here() || voto_vigente()) return;
    for (int k = 0; k < room_def()->blocks; k++) {
        if (mission_at(k) >= 0 || !((g_arpg.dead_groups[s_room] >> k) & 1)) continue;
        g_arpg.dead_groups[s_room] &= (uint8_t)~(1u << k);
        s_respawned |= (uint8_t)(1u << k);
        if (g_xg_dbg[6] < 255) g_xg_dbg[6]++;
    }
}
void enc_room_select(int room, int from_room) {
    pickups_bank_relics();           // a relic left on the floor must not be lost with the room
    s_room = (room >= 0 && room < ENC_ROOM_COUNT) ? room : 0;
#if MINIROM
    if (from_room < 0 && minirom_from_room() >= 0) from_room = minirom_from_room();   // mini ROM "desde": he lands by the door of that room
#endif
    s_from_room = from_room;
    respawn_normal_groups(from_room);
    if (s_save_delay > 0) { s_save_delay = 0; arpg_progress_save_quiet(); }     // loading screen: the stall is hidden
    s_world_bonus = arpg_quest_world_tier();      // the peldaño of this room's groups, fixed for the visit
    {   int done = 0;                             // mission in progress = objects delivered (M1..M5) + 1
        for (int q = QUEST_SELLO; q <= QUEST_DENUNCIA; q++) done += arpg_quest_delivered(q) ? 1 : 0;
        s_mission_now = done + 1;
    }
    tomas_reset();
    s_bart_st = 0;
    s_seal_cd = 0;
    room_light_load(s_room);       // loading screen: the room's light pack (kit, hero, enemy tables); the clips and remates read from it
    if (!((g_arpg.rooms_seen >> s_room) & 1)) {      // first visit: the overlay map reveals it (kept in the save)
        g_arpg.rooms_seen |= (uint16_t)(1u << s_room);
    }
    arpg_log_room(s_room);
    arpg_log_event(CLOG_ROOM, 0);
    arpg_log_flush();                // loading screen: no combat now, the SD may be written
    arpg_progress_save();            // every room change: xp, kills and chests of the room just left survive a power-off
}

// ---------------------------------------------------------------------------
// Overlay map: the layout is walked from Nave 1 along the doors of the ficha: an upper door stacks the next room on top;
// a lateral door puts the neighbour beside the wall, at the height that lines up both openings.
// ---------------------------------------------------------------------------
#define ENC_MAP_GAP 40
static EncMapRoom s_map[ENC_ROOM_COUNT];
static uint8_t s_map_done;
static uint16_t s_map_mask;
static int map_door_cy(const RoomDoor *d) {       // lateral door: centre of its opening, from the foot of the room
    return ((d->screen - 1) / 2 + 1) * ENC_BLOCK_H - ARPG_ROOM_HOLE_Y_PX - ARPG_ROOM_HOLE_H_PX / 2;
}
static void map_place(int room, int x, int y) {
    const RoomDef *r = &s_rooms[room];
    EncMapRoom *m = &s_map[room];
    m->x = (int16_t)x; m->y = (int16_t)y; m->w = ENC_FLOOR_W; m->h = (int16_t)(r->blocks * ENC_BLOCK_H);
    m->n_doors = r->n_doors; m->altar = r->altar; m->chest = r->chest;
    m->altar_x = (int16_t)(x + ENC_FLOOR_W / 2); m->altar_y = (int16_t)(y + ARPG_ROOM_FOOT_OFFSET_PX);
    if (r->altar == 2) { m->altar_x = (int16_t)(x + 160); m->altar_y = (int16_t)(y + r->blocks * ENC_BLOCK_H - ENC_ALTAR_HIGH_Y); }   // the high altar, by the reja of the north end
    m->chest_x = (int16_t)(x + ENC_FLOOR_W / 2); m->chest_y = (int16_t)(y + (r->blocks - 1) * ENC_BLOCK_H + ENC_BLOCK_H - 90);
    for (int i = 0; i < r->n_doors; i++) {
        const RoomDoor *d = &r->doors[i];
        EncMapDoor *o = &m->door[i];
        o->side = d->side; o->dest = d->dest;
        if (d->side == DOOR_UP) { o->cx = (int16_t)(x + ENC_FLOOR_W / 2); o->cy = (int16_t)(m->y + m->h); }
        else {
            o->cx = (int16_t)(d->side == DOOR_LEFT ? x : x + ENC_FLOOR_W);
            o->cy = (int16_t)(y + map_door_cy(d));
        }
    }
}
static void map_walk(int room, int x, int y) {
    s_map_mask |= (uint16_t)(1u << room);
    map_place(room, x, y);
    const RoomDef *r = &s_rooms[room];
    for (int i = 0; i < r->n_doors; i++) {
        const RoomDoor *d = &r->doors[i];
        if ((s_map_mask >> d->dest) & 1) continue;
        const RoomDef *c = &s_rooms[d->dest];
        if (d->side == DOOR_UP) { map_walk(d->dest, x, y + r->blocks * ENC_BLOCK_H); continue; }
        for (int j = 0; j < c->n_doors; j++) {           // the door of the neighbour that leads back here
            const RoomDoor *cd = &c->doors[j];
            if (cd->dest != room || cd->side == DOOR_UP) continue;
            const int cx = d->side == DOOR_LEFT ? x - (ENC_FLOOR_W + ENC_MAP_GAP) : x + ENC_FLOOR_W + ENC_MAP_GAP;
            map_walk(d->dest, cx, y + map_door_cy(d) - map_door_cy(cd));
            break;
        }
    }
}
void enc_map_room(int room, EncMapRoom *out) {
    if (!s_map_done) { s_map_done = 1; s_map_mask = 0; map_walk(0, 0, 0); }
    if (room < 0 || room >= ENC_ROOM_COUNT) room = 0;
    *out = s_map[room];
}
int enc_map_hero(int px, int py, int *mx, int *my) {
    EncMapRoom m;
    enc_map_room(s_room, &m);
    const int foot = window_top(block_of_encounter(0)) + ENC_BLOCK_H;
    *mx = m.x + (px - ENC_FLOOR_X);
    *my = m.y + (foot - py);
    return s_room;
}

uint32_t enc_room_seed(int room) { return hash32(0x53414c41u + (uint32_t)room * 0x9e3779b9u) | 1u; }

int g_enc_entry_from = -1;   // mini ROM ("desde"): the room the hero walks in from, so he lands at that door (-1: the usual arrival)

int enc_room_entry(void) {
#if ENC_START_TOMAS
    // partial ROM: the hero who really reaches the Capilla (DESIGN.md 7): level 2 (xp of the Nave 1 groups), only the Rayo
    // (no relic is guaranteed before the first penance), no penance delivered. Death keeps the xp, so only raise, never lower.
    if (g_arpg.level < 2) { g_arpg.level = 2; g_arpg_level = 2; }
#endif
    if (g_enc_debug.start_boss) return ENC_ROOM_CRIPTA;
    if (g_enc_debug.start_room > 0 && g_enc_debug.start_room <= ENC_ROOM_COUNT) return g_enc_debug.start_room - 1;
    return g_arpg.last_altar < ENC_ROOM_COUNT ? g_arpg.last_altar : 0;
}

int enc_room_current(void) { return s_room; }
int enc_room_floor_bottom(void) { return window_top(block_of_encounter(0)) + ENC_BLOCK_H; }
int enc_room_level(void) { return room_def()->level; }
const char *enc_room_name(void) { return room_def()->name; }

// True when a hero standing at (x, y) overlaps a blocking rect of any block of the room (margin = body half-size).
static int arrival_blocked(const RoomDef *r, int x, int y) {
    for (int k = 0; k < r->blocks; k++) {
        const int32_t blk = block_of_encounter(k);
        const int top = window_top(blk);
        EncRect rc[ENC_MAX_RECTS];
        const int n = enc_block_rects(blk, rc, ENC_MAX_RECTS);
        const int ly = y - top;
        for (int i = 0; i < n; i++)
            if (x >= rc[i].x - 8 && x < rc[i].x + rc[i].w + 8 && ly >= rc[i].y - 8 && ly < rc[i].y + rc[i].h + 8) return 1;
    }
    return 0;
}

// Any arrival (foot or lateral door): a prop (the sacos) can sit on the landing spot and the hero would never move. Take the closest
// free spot (rings of growing radius) inside the floor of the room.
static void arrival_free(const RoomDef *r, int *x, int *y) {
    if (!arrival_blocked(r, *x, *y)) return;
    const int y_min = window_top(block_of_encounter(r->blocks - 1)) + 16;
    const int y_max = window_top(block_of_encounter(0)) + ENC_BLOCK_H - 8;
    for (int rad = 4; rad <= 160; rad += 4) {
        for (int dy = -rad; dy <= rad; dy += 4) {
            const int edge_row = (dy == -rad || dy == rad);
            for (int dx = -rad; dx <= rad; dx += edge_row ? 4 : 2 * rad) {
                const int cx = *x + dx, cy = *y + dy;
                if (cx < ENC_FLOOR_X + 14 || cx > ENC_FLOOR_X + ENC_FLOOR_W - 14 || cy < y_min || cy > y_max) continue;
                if (arrival_blocked(r, cx, cy)) continue;
                *x = cx; *y = cy;
                return;
            }
        }
    }
}

static int enc_room_arrival_spot(int *out_x, int *out_y, int *out_dir);
int enc_room_arrival(int *out_x, int *out_y, int *out_dir) {
    const int r = enc_room_arrival_spot(out_x, out_y, out_dir);
    s_arr_x = *out_x;                      // the Huida de Terror: Leonor comes in through the door he used
    s_arr_y = *out_y;
    return r;
}
static int enc_room_arrival_spot(int *out_x, int *out_y, int *out_dir) {
    const RoomDef *r = room_def();
    if (s_from_room >= 0) {
        for (int i = 0; i < r->n_doors; i++) {          // by the lateral door that leads back to the room he comes from
            const RoomDoor *d = &r->doors[i];
            if (d->dest != s_from_room || d->side == DOOR_UP) continue;
            const int top = window_top(block_of_encounter(door_block(r, d)));
            const int left = d->side == DOOR_LEFT;
            *out_x = left ? ENC_FLOOR_X + 20 : ENC_FLOOR_X + ENC_FLOOR_W - 20;
            *out_y = top + door_hole_y(d) + ARPG_ROOM_HOLE_ARRIVE_PX;
            *out_dir = left ? DIR_EAST : DIR_WEST;       // facing into the room
            arrival_free(r, out_x, out_y);
            return 1;
        }
    }
    for (int i = 0; i < r->n_doors && s_from_room >= 0; i++) {   // came down: lands under the upper door that leads to the room above
        const RoomDoor *d = &r->doors[i];
        if (d->dest != s_from_room || d->side != DOOR_UP) continue;
        *out_x = ENC_FLOOR_X + ENC_FLOOR_W / 2;
        *out_y = window_top(block_of_encounter(door_block(r, d))) + ENC_DOWN_ARRIVE_PX;
        *out_dir = DIR_SOUTH;
        arrival_free(r, out_x, out_y);
        return 1;
    }
    // The high altar of Nave 4 (travelled to from the camp): the hero lands right before the reja of the Cripta, facing it.
    if (r->altar == 2 && s_from_room < 0 && g_arpg.last_altar == s_room) {
        *out_x = ENC_FLOOR_X + ENC_FLOOR_W / 2;
        *out_y = window_top(block_of_encounter(r->blocks - 1)) + ENC_ALTAR_ARRIVE_Y;
        *out_dir = DIR_NORTH;
        arrival_free(r, out_x, out_y);
        return 0;
    }
    // The foot of the room (the Cripta: a few steps from the bottom edge so the boss does not wake on arrival).
    *out_x = ENC_FLOOR_X + ENC_FLOOR_W / 2;
    *out_y = window_top(block_of_encounter(0)) + ENC_BLOCK_H - (r->type == RT_CRIPTA ? 12 : ARPG_ROOM_FOOT_OFFSET_PX);
    *out_dir = DIR_NORTH;
    arrival_free(r, out_x, out_y);
    return 0;
}

static int stage_at_py(int py) {
    int32_t block = (int32_t)(py - (int)strip_shift_total_px()) / ENC_BLOCK_H;
    return s_first_block - (int)block;
}

// Furniture of the room: the chest at the far end, the altar at the foot.
static int room_center_x(void) { return ENC_FLOOR_X + ENC_FLOOR_W / 2; }
static int room_chest_block(void) { return room_def()->blocks - 1; }
static int room_chest_y(void) { return window_top(block_of_encounter(room_chest_block())) + 90; }
// The altar at the foot of a nave, or (RoomDef.altar = 2) the high one of Nave 4 right before the reja of the Cripta.
static int room_altar_block(void) { return room_def()->altar == 2 ? room_def()->blocks - 1 : 0; }
static int room_altar_x(void) { return room_def()->altar == 2 ? ENC_FLOOR_X + 160 : ENC_FLOOR_X + 48; }
static int room_altar_y(void) { return window_top(block_of_encounter(room_altar_block())) + (room_def()->altar == 2 ? ENC_ALTAR_HIGH_Y : 316); }


// Where the Campanero raises an Exvoto: beside one of the columns of the test room or at a random floor spot of the block.
void enc_camp_spot(uint32_t r, int *x, int *y) {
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

// A crossing asked by enc_update() is consumed by main.c on the next frame, which fades to black and loads room s_exit_room.
int enc_room_take_exit(int *out_room) {
    if (s_exit_room < 0) return 0;
    *out_room = s_exit_room;
    s_exit_room = -1;
    return 1;
}

// ---------------------------------------------------------------------------
// Rest behaviours (DESIGN.md 12): a sleeping enemy (ENEMY_STATE_DORMANT, the AI skips it) wanders around its post until its
// group wakes. The post is implicit: position minus offset (ox, oy), so the world shifting under the strip needs no fixing.
// ---------------------------------------------------------------------------
typedef struct { uint8_t mode, phase, aux; int16_t timer; fixed ox, oy; } RestRec;
static RestRec s_rest[MAX_GAMEPLAY_ENEMIES];
static uint32_t s_rest_group_mask;      // blocks with at least one resting enemy: their wake is by radius or hit, not by the room margin
static uint32_t s_rest_wake_mask;       // blocks whose resting group has to wake now

// 8.8 unit vectors per direction on the 2:1 ground (screen dy is half of ground dy), indexed by DIR_*.
static const int16_t s_rest_vx[8] = { 0, -181, -256, -181, 0, 181, 256, 181 };
static const int16_t s_rest_vy[8] = { 128, 91, 0, -91, -128, -91, 0, 91 };

static void rest_assign(int slot, int mode, Enemy *e) {
    if (slot < 0 || slot >= MAX_GAMEPLAY_ENEMIES) return;
    RestRec *r = &s_rest[slot];
    memset(r, 0, sizeof(*r));
    if (mode < ENC_S_CRAWL || mode > ENC_S_PATROL) return;
    r->mode = (uint8_t)mode;
    r->aux = (uint8_t)(mode == ENC_S_SWEEP ? 0 : (slot & 1));
    r->timer = (int16_t)(slot * 7 % 24);            // desynchronise the members of a group
    if (mode == ENC_S_HIDDEN) e->home_flags |= ENEMY_HOME_HIDDEN;
}

// The rest of each role. By default (rest_mode 0) only the Bebe has one: it crawls in short loops around its post. The debug mailbox
// asks for the rest of every role (rest_mode 1) or a forced one (2 hidden, 3 patrol).
static int rest_mode_for(int enc_type, int guard) {
    const int dbg = g_enc_debug.rest_mode;
    if (guard == 2) return 0;
    if (!dbg) return enc_type == ENC_E_BEBE ? ENC_S_CRAWL : 0;
    if (dbg == 2) return ENC_S_HIDDEN;
    if (dbg == 3) return ENC_S_PATROL;
    switch (enc_type) {
        case ENC_E_BEBE: return ENC_S_CRAWL;
        case ENC_E_MONAGUILLO: return ENC_S_SWAY;
        case ENC_E_OJO: return ENC_S_SWEEP;
        case ENC_E_CIRENEO: return ENC_S_STROLL;
        default: return 0;
    }
}

static int rest_walk(Enemy *e, RestRec *r, int dir, int speed) {
    fixed vx = (s_rest_vx[dir] * speed) >> 8;
    fixed vy = (s_rest_vy[dir] * speed) >> 8;
    const fixed x0 = e->x, y0 = e->y;
    const int ok = sweep_position(&e->x, &e->y, vx, vy);
    r->ox += e->x - x0;
    r->oy += e->y - y0;
    e->dir = dir;
    return ok;
}

static void rest_anim(Enemy *e, int moving) {
    if (!moving) { e->anim_timer = 0; e->frame = 0; return; }
    int period = g_characters[e->char_id].anim_period;
    if (period <= 0) period = 4;
    if (++e->anim_timer >= period) { e->anim_timer = 0; e->frame = (e->frame + 1) % PLAYER_NUM_FRAMES; }
}

// Home direction from an offset (the rest zone is a small box around the post).
static int rest_outside(const RestRec *r) {
    const fixed ax = r->ox < 0 ? -r->ox : r->ox, ay = r->oy < 0 ? -r->oy : r->oy;
    return ax > TO_FIXED(ENC_REST_STROLL_PX) || ay > TO_FIXED(ENC_REST_STROLL_PX / 2);
}

// One frame of rest. phase 0 = moving, 1 = paused; timer = frames left in the leg; aux = heading side / leg / gaze step.
static void rest_step(Enemy *e, RestRec *r) {
    int moving = 0;
    switch (r->mode) {
    case ENC_S_CRAWL:                      // 36 frames of crawl, 28 of pause, then a turn of 135 degrees (back home when too far)
        if (r->timer > 0) {
            r->timer--;
            if (r->phase == 0) { rest_walk(e, r, e->dir, 100); moving = 1; }
        } else if (r->phase == 0) {
            r->phase = 1; r->timer = 28;
        } else {
            r->phase = 0; r->timer = 36;
            e->dir = rest_outside(r) ? enemy_dir_from_vector(-r->ox, -r->oy) : (e->dir + 3) & 7;
        }
        break;
    case ENC_S_SWAY:
    case ENC_S_STROLL: {                   // along x, to one end, pause, to the other
        const int sway = r->mode == ENC_S_SWAY;
        const fixed half = TO_FIXED(sway ? ENC_REST_SWAY_PX : ENC_REST_STROLL_PX);
        if (r->phase == 1) {
            if (--r->timer <= 0) { r->phase = 0; r->aux ^= 1; }
            break;
        }
        const int east = (r->aux & 1) == 0;
        const int ok = rest_walk(e, r, east ? DIR_EAST : DIR_WEST, sway ? 64 : 80);
        moving = 1;
        if (!ok || (east ? r->ox >= half : r->ox <= -half)) { r->phase = 1; r->timer = sway ? 24 : 60; moving = 0; }
        break;
    }
    case ENC_S_SWEEP: {                    // gaze: W, SW, S, SE, E and back, 40 frames per step
        static const uint8_t seq[8] = { DIR_WEST, DIR_SOUTHWEST, DIR_SOUTH, DIR_SOUTHEAST, DIR_EAST, DIR_SOUTHEAST, DIR_SOUTH, DIR_SOUTHWEST };
        if (--r->timer <= 0) { r->timer = 40; r->aux = (r->aux + 1) & 7; }
        e->dir = seq[r->aux & 7];
        break;
    }
    case ENC_S_PATROL: {                   // rectangle: east, south, west, north
        static const uint8_t legs[4] = { DIR_EAST, DIR_SOUTH, DIR_WEST, DIR_NORTH };
        const int leg = r->aux & 3;
        const int ok = rest_walk(e, r, legs[leg], 96);
        moving = 1;
        const int done = leg == 0 ? r->ox >= TO_FIXED(ENC_REST_PATROL_W) : leg == 1 ? r->oy >= TO_FIXED(ENC_REST_PATROL_H)
                       : leg == 2 ? r->ox <= 0 : r->oy <= 0;
        if (!ok || done) r->aux = (uint8_t)((leg + 1) & 3);
        break;
    }
    default: break;                        // HIDDEN: still
    }
    rest_anim(e, moving);
}

// Every frame, before the wake pass: moves the resting enemies and decides which resting groups wake (the hero inside the
// warning radius of any member, or any member hit). Sets s_rest_group_mask / s_rest_wake_mask by block.
static uint32_t s_near_mask;   // groups with a living member within ENC_WAKE_PX of the hero (set by rest_update)
static void rest_update(Enemy *enemies, int max_enemies, int px, int py) {
    s_rest_group_mask = s_rest_wake_mask = s_near_mask = 0;
    for (int i = 0; i < max_enemies && i < MAX_GAMEPLAY_ENEMIES; i++) {
        Enemy *e = &enemies[i];
        if (e->active && e->hp > 0 && e->pack >= 0 && e->pack < 32) {
            const int ndx = px - TO_INT(e->x), ndy = py - TO_INT(e->y);
            if (ndx * ndx + GROUND_DY2(ndy) <= ENC_WAKE_PX * ENC_WAKE_PX) s_near_mask |= 1u << e->pack;
        }
        RestRec *r = &s_rest[i];
        if (!r->mode) {
            // Members that do not rest (the Ojo, a garrison): hit or killed while asleep, they wake the group too.
            if (e->pack >= 0 && e->pack < 32 && ((e->active && e->state == ENEMY_STATE_DORMANT && (e->hp < e->max_hp || e->hit_timer > 0)) ||
                                                 (e->hp <= 0 && e->state == ENEMY_STATE_DEAD))) s_rest_wake_mask |= 1u << e->pack;
            continue;
        }
        if (!e->active || e->state != ENEMY_STATE_DORMANT) {       // woken, dead or recycled: the rest is over
            e->home_flags &= (uint8_t)~ENEMY_HOME_HIDDEN;
            r->mode = 0;
            // Killed or hurt while it slept: the group wakes (a one-hit Bebe never shows as "hurt" otherwise).
            if (e->pack >= 0 && e->pack < 32 && ((e->active && (e->hp < e->max_hp || e->hit_timer > 0)) ||
                                                 (e->hp <= 0 && e->state == ENEMY_STATE_DEAD))) s_rest_wake_mask |= 1u << e->pack;
            continue;
        }
        if (e->pack < 0 || e->pack >= 32) continue;
        s_rest_group_mask |= 1u << e->pack;
        if (e->hp > 0) rest_step(e, r);
        const int dx = px - TO_INT(e->x), dy = py - TO_INT(e->y);
        const int rad = r->mode == ENC_S_HIDDEN ? ENC_REST_HIDDEN_WAKE_PX : ENC_WAKE_PX;
        if (e->hp > 0 && dx * dx + GROUND_DY2(dy) <= rad * rad) s_rest_wake_mask |= 1u << e->pack;
        if (e->hit_timer > 0 || e->hp < e->max_hp) s_rest_wake_mask |= 1u << e->pack;
    }
}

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
    e->max_hp = g_enemy_tuning[type].max_hp * BAL_AT(hp_pct, type, 100) / 100;
    if (type == ENEMY_TYPE_ABANDERADO && g_enc_debug.boss_hp) e->max_hp = g_enc_debug.boss_hp;    // scenarios tune the boss
    // Same life in every room; the Abanderado scales by its boss number. The Campanero's 3000 is its sheet.
    if (type == ENEMY_TYPE_ABANDERADO) e->max_hp = e->max_hp * BAL(boss_hp_pct0, ARPG_BOSS_HP_PCT(boss_number(owner))) / 100;
    e->hp = e->max_hp;
    e->dir = (ordinal * 2) % 8;
    e->strafe_dir = (ordinal & 1) ? 1 : -1;
    // v2: every enemy of an encounter is there from the start and waits still (asleep, untouchable) until the hero
    // crosses the bottom edge; then all wake at once (wake_owner). Only the boss escort reinforcements walk in awake.
    e->state = awake_now ? ENEMY_INITIAL_STATE(type) : ENEMY_STATE_DORMANT;
    // Post of the Ojo (its leash) and of the garrison (DESIGN-ROGUELIKE.md 6.13.9). Set after strafe_dir: the Ojo keeps its post there.
    if (type == ENEMY_TYPE_SHOOTER || d->state == ENC_S_GUARD) {
        e->home_flags = ENEMY_HOME_SET | (d->state == ENC_S_GUARD ? ENEMY_HOME_GUARD : 0);
        *enemy_home_x(e) = x;
        *enemy_home_y(e) = y;
    }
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
        place_enemy(&enemies[slot], &defs[i], ENC_FLOOR_X + lx, top + ly, i, owner, awake_now);
        rest_assign(slot, awake_now ? 0 : defs[i].state, &enemies[slot]);      // ENC_S_CRAWL.. sleep and move around the post
        made++;
    }
    return made;
}

// ---------------------------------------------------------------------------
// Group population: each block of a room holds one group of fixed composition (max 12), taken from this list, filtered by
// the nave and never the same group in two consecutive blocks. Chosen by hash(room, block): a room is always the same.
// ---------------------------------------------------------------------------
enum { RK_BEBE = 0, RK_EXVOTO, RK_EXVOTO_GUARD, RK_EXVOTO_PRAY, RK_MONAGUILLO, RK_PARROCO, RK_MONJA, RK_OJO, RK_CIRENEO, RK_COUNT };
typedef struct {
    uint8_t enc_type;   // ENC_E_* of the kind
    uint8_t guard;      // 1 = stays at its post, watching, until released; 2 = prays at its post and heals (Monja de cera of the chapel)
} RoomKind;
static const RoomKind s_room_kinds[RK_COUNT] = {
    [RK_BEBE]         = { ENC_E_BEBE, 0 },        // swarm, dies in one hit, a bit faster
    [RK_EXVOTO]       = { ENC_E_EXVOTO, 0 },      // the base Exvoto
    [RK_EXVOTO_GUARD] = { ENC_E_EXVOTO, 1 },      // Exvoto of the garrison (DESIGN-ROGUELIKE.md 6.13.9)
    [RK_EXVOTO_PRAY]  = { ENC_E_EXVOTO, 2 },      // Monja de cera praying at the back: heals those around her until the hero is on her
    [RK_MONAGUILLO]   = { ENC_E_MONAGUILLO, 0 },  // Exvoto branch "chico", tier 2 (walks in, no puddle)
    [RK_PARROCO]      = { ENC_E_PARROCO, 0 },     // Exvoto branch "chico", tier 3: tank, shoves the hero
    [RK_MONJA]        = { ENC_E_MONJA, 1 },       // Exvoto branch "chica", tier 3: prays behind and heals
    [RK_OJO]          = { ENC_E_OJO, 0 },         // tier 1 or 2 by the nave (ENEMY_TIER2)
    [RK_CIRENEO]      = { ENC_E_CIRENEO, 0 },
};
typedef struct { uint8_t kind, count; } GroupPart;
typedef struct {
    const char *name;
    uint8_t nave;       // the nave (1..4) whose rooms draw it in M1-M2; each nave has its own list (DESIGN.md 10). The mission groups (M3+) use s_mission_groups instead
    uint8_t n_parts;
    GroupPart parts[6];
} GroupDef;
// Mixed groups. The Monja de cera (RK_EXVOTO_PRAY) comes first: she takes the back slots and prays there; the Monaguillos
// stand in front of her and the Bebes at the very front (slots fill from the back of the block).
static const GroupDef s_groups[G_COUNT] = {
    [G_REBANO]        = { "Rebaño",           1, 2, { { RK_EXVOTO_PRAY, 1 }, { RK_BEBE, 4 } } },
    [G_PROCESION]     = { "Procesión",        1, 1, { { RK_BEBE, 5 } } },
    [G_CORRILLO]      = { "Corrillo",         1, 2, { { RK_EXVOTO_PRAY, 1 }, { RK_BEBE, 3 } } },
    [G_GUARDIA_MONJA] = { "Guardia de la monja", 2, 4, { { RK_EXVOTO_PRAY, 1 }, { RK_OJO, 1 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 1 } } },
    [G_PUESTO]        = { "Puesto",           2, 3, { { RK_OJO, 1 }, { RK_MONAGUILLO, 3 }, { RK_BEBE, 1 } } },
    [G_CARGA]         = { "Carga",            2, 3, { { RK_EXVOTO_PRAY, 1 }, { RK_MONAGUILLO, 2 }, { RK_BEBE, 2 } } },
    [G_CORO]          = { "Coro",             3, 4, { { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 1 }, { RK_MONAGUILLO, 2 }, { RK_BEBE, 1 } } },
    [G_TIRADORES]     = { "Tiradores",        3, 4, { { RK_EXVOTO_PRAY, 1 }, { RK_OJO, 2 }, { RK_MONAGUILLO, 2 }, { RK_BEBE, 1 } } },
    [G_CARGA_DOBLE]   = { "Carga doble",      3, 5, { { RK_EXVOTO_PRAY, 1 }, { RK_CIRENEO, 1 }, { RK_OJO, 1 }, { RK_MONAGUILLO, 2 }, { RK_BEBE, 1 } } },
    [G_GUARDIA]       = { "Guardia",          4, 5, { { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 1 }, { RK_CIRENEO, 1 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 1 } } },
    [G_CORTEJO]       = { "Cortejo",          4, 5, { { RK_EXVOTO_PRAY, 1 }, { RK_OJO, 2 }, { RK_CIRENEO, 1 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 1 } } },
    [G_ASALTO]        = { "Asalto",           4, 5, { { RK_EXVOTO_PRAY, 1 }, { RK_OJO, 1 }, { RK_CIRENEO, 2 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 1 } } },
    // Groups of the missions M3-M6 (third tier: Parroco, Super Monja; listed per mission in s_mission_groups, `nave` is not read). The Monjas de cera
    // and the Super Monja are spread over the block by group_kinds (DESIGN.md 7). Keep one entry per line: tools/campaign/datos.py parses them.
    [G_CABILDO]       = { "Cabildo",          5, 5, { { RK_MONJA, 1 }, { RK_PARROCO, 1 }, { RK_EXVOTO_PRAY, 3 }, { RK_OJO, 2 }, { RK_BEBE, 2 } } },
    [G_CLAUSURA]      = { "Clausura",         5, 4, { { RK_MONJA, 1 }, { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 3 }, { RK_BEBE, 3 } } },
    [G_VIGILIA]       = { "Vigilia",          5, 5, { { RK_PARROCO, 1 }, { RK_EXVOTO_PRAY, 3 }, { RK_OJO, 1 }, { RK_CIRENEO, 2 }, { RK_BEBE, 2 } } },
    [G_GUARDIA_PARROCO] = { "Guardia del párroco", 5, 5, { { RK_PARROCO, 1 }, { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 1 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 2 } } },
    [G_CORTEJO_PARROCO] = { "Cortejo del párroco", 5, 5, { { RK_PARROCO, 1 }, { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 2 }, { RK_MONAGUILLO, 1 }, { RK_BEBE, 2 } } },
    // Special encounters (the nuns come first: they take the back slots; the Parroco and the Monaguillos stand in front).
    [G_PARROQUIA]  = { "Parroquia",  99, 3, { { RK_EXVOTO_PRAY, 4 }, { RK_MONAGUILLO, 4 }, { RK_PARROCO, 1 } } },   // miniboss don Tomas (DESIGN.md)
    [G_MISA]       = { "La Misa",    99, 4, { { RK_EXVOTO_PRAY, 2 }, { RK_OJO, 2 }, { RK_CIRENEO, 1 }, { RK_MONAGUILLO, 2 } } },   // the escort of each farol of Padre Anselmo (ans_populate places it; this list loads the art)
    // The false group of the Huida de Terror (M5, decided 2026-12-01): five Monjas de cera that pray standing and heal in chain with five
    // Monaguillos. Sor Leonor is not in it: she is placed by the scene (leo_swap) or, once seen, as a statue behind the middle nun.
    [G_MONJARANA]  = { "La monjaraña", 99, 2, { { RK_EXVOTO_PRAY, 5 }, { RK_MONAGUILLO, 5 } } },
    // M1 El Tribunal del Claustro (Galeria del secreto, DESIGN.md 7): the Ojos' debut. 1 Ojo + 1 Monaguillo + 1 Monja de cera in front, 1 Ojo
    // behind the tall columns (posts of tribunal_post()). Exempt from the unlock of enemies (it is not a normal group).
    [G_TRIBUNAL]  = { "El Tribunal del Claustro", 99, 3, { { RK_OJO, 2 }, { RK_MONAGUILLO, 1 }, { RK_EXVOTO_PRAY, 1 } } },
    // Guardian of the Galeria del secreto: a peldaño 2 group fixed in place, the first Ojo of the way.
    [G_GUARDIA_SECRETO]  = { "Guardia del secreto", 99, 4, { { RK_EXVOTO_PRAY, 1 }, { RK_OJO, 1 }, { RK_MONAGUILLO, 3 }, { RK_BEBE, 3 } } },
    // Miniboss Bartolome (M3, Nave 3 north): 3 praying nuns, 4 Monaguillos and 3 Cireneos, the first of them Bartolome (BART_MEMBER, double life);
    // slots fill in this order, their posts are fixed by bart_post().
    [G_BARTOLOME]  = { "Bartolomé", 99, 3, { { RK_EXVOTO_PRAY, 3 }, { RK_MONAGUILLO, 4 }, { RK_CIRENEO, 3 } } },
};

// Peldaño of the groups of M1-M2 (DESIGN.md, campaign): the nave of the room plus the objects delivered plus one while the hero carries a
// mission object, capped at 4. Taken when the room loads: what a room holds does not change while the hero is in it. With nothing delivered
// or carried it is the nave itself and the groups of the naves stand.
static int tier_step(void) { const int t = room_def()->nave + s_world_bonus; return t > 4 ? 4 : t; }

// From M3 on the groups depend on the mission in progress, not on the nave: each mission has its own fixed list of three groups
// (DESIGN.md 7, "Enemigos por parte de la catedral"), drawn with the same hash and the same rule (never the same group in two consecutive blocks).
// Index: M3 = 0, M4 and M5 = 1, M6 = 2 or 3. M6 splits by room into two families (decided 2026-12-03, room pool memory: the Super Monja with her
// poses and spiders plus the Cireneo plus the Monaguillo ask ~2.07 MB and the pool holds 1.70): a room of the Super Monja (Cabildo, Clausura;
// no Cireneo nor Monaguillo) or a room of the Cireneos (Vigilia, Asalto). The family is drawn per room from the seed. 0xFF = no third group.
static const uint8_t s_mission_groups[4][3] = {
    { G_GUARDIA_PARROCO, G_CORTEJO, G_ASALTO },
    { G_VIGILIA, G_CORTEJO_PARROCO, G_ASALTO },
    { G_CABILDO, G_CLAUSURA, 0xFF },
    { G_VIGILIA, G_ASALTO, 0xFF },
};
static int mission_list_of(int mission) {
    if (mission <= 3) return 0;
    if (mission <= 5) return 1;
    return 2 + (int)(hash32(s_seed ^ ((uint32_t)s_room * 0x2c1b3c6du) ^ 0x46414d31u) & 1u);
}
static int is_mission_group(int g) { return g == G_GUARDIA_PARROCO || g == G_CORTEJO_PARROCO || g == G_VIGILIA || g == G_CABILDO || g == G_CLAUSURA; }

// Group of block k of the current room, -1 when the block has none (boss blocks, the walk-in block of a miniboss gallery).
static int group_of_block(int k) {
    const RoomDef *r = room_def();
    if (r->type == RT_CRIPTA) return -1;
    if (huida_here()) return -1;                       // the Huida de Terror: the witnesses of huida_place_witnesses take the place of every group of the route
    if (g_enc_debug.force_group && g_enc_debug.force_group <= G_NORMAL_COUNT && r->type == RT_NORMAL) return g_enc_debug.force_group - 1;
    {   const int mq = mission_at(k);                  // the encounter of a mission, when the second wave brings it
        if (mq >= 0 && mission_encounter_group(mq) >= 0) return mission_encounter_group(mq);
    }
    if (r->fixed_group && k == r->fixed_block) return r->fixed_group - 1;
    if (r->type == RT_MISA) return k == r->special_block ? G_MISA : -1;
    if (r->type == RT_MONJARANA) return k == r->special_block ? G_MONJARANA : -1;
    if (r->type == RT_PARROQUIA) return G_PARROQUIA;
    if (r->gate == GATE_CAPILLA && k != 1) return -1;   // the antechamber of the lateral doors is empty; the group stands in front of the reja (block 1)
    const int step = tier_step();
    int prev = -1;
    for (int b = 0; b <= k; b++) {                    // chosen block by block so that no two consecutive blocks repeat
        int cand[G_NORMAL_COUNT], n = 0;
        if (s_mission_now >= 3) {
            const uint8_t *list = s_mission_groups[mission_list_of(s_mission_now)];
            for (int i = 0; i < 3; i++) if (list[i] != 0xFF && list[i] != prev) cand[n++] = list[i];
        } else {
            for (int g = 0; g < G_NORMAL_COUNT; g++) {
                if (s_groups[g].nave != step || g == prev) continue;
                cand[n++] = g;
            }
        }
        prev = cand[hash32(s_seed ^ ((uint32_t)b * 0x45d9f3bu) ^ 0x47525031u) % (uint32_t)n];
    }
    return prev;
}

// Poster population of block k: none. The poster's members were the same lists as the groups of the naves, but the campaign balance
// (DESIGN.md, campaign: fewer bodies, richer mix, peldaño by objects delivered) lives in s_groups, so groups populate every
// block; the poster keeps its props and rects (layout_of).
static const RoomLayout *poster_pop(int k) { (void)k; return 0; }

// ---------------------------------------------------------------------------
// Reja de cierre: the rule. A room is locked while any of its groups lives (those that have not come out yet included); the Cripta
// keeps its own boss lock and rooms without population (test ROMs, mini ROMs with a list) are never locked.
// ---------------------------------------------------------------------------
static int cl_population_off(void) {
    int off = 0;
#if ARPG_BOXEO || ARPG_EXVOTO_TEST || ARPG_REMATE_TEST || ARPG_OJO_TEST
    off = 1;
#endif
#if MINIROM
    if (minirom_skip_population()) off = 1;
#endif
#if SOUND_TEST
    if (sound_test_rooms_empty()) off = 1;
#endif
    return off;
}

// A secret pocket (RoomDef.pocket): the group of that block sleeps until the hero steps into the block or hits it, and never shuts an exit.
static int block_is_pocket(int k) { const RoomDef *r = room_def(); return r->pocket && r->pocket - 1 == k; }

// Exceptions of the campaign to the reja de cierre: 1 = this room shuts nothing now. Hook of the second wave of sessions:
// the Voto de Abstencion (M3) keeps the rejas of Naves 1..3 up while it lasts (not built yet), and the Huida de Terror (M5) turns the closing off in the
// rooms of its route (DESIGN.md 7, "Excepciones de campana").
static int cierre_suspendido(int room) { return huida_on_route(room); }

static int cl_entry_block;          // block of the entrance of this visit: the door's block, 0 at the foot, the last one at the high altar
static int cl_slot_block(int slot) {
    int blk, x, y, w, h;
    return cl_rect(slot, &blk, &x, &y, &w, &h) ? blk : 0;
}
// Huida de Terror: only the doors of the route stay open (the ones to the room before and after on the route; the foot of Nave 1 leads to the camp).
// Every other exit of those rooms (the Cripta even with the Denuncia in his hands, the way down, the side rooms) is shut with its reja for good.
static int huida_slot_open(const RoomDef *r, int slot) {
    const int idx = huida_route_index(s_room);
    const int prev = idx > 0 ? s_huida_route[idx - 1] : -1;
    const int next = idx >= 0 && idx < HUIDA_ROUTE_N - 1 ? s_huida_route[idx + 1] : -1;
    if (slot == CL_FOOT) return next < 0 && r->camp_exit;
    for (int i = 0; i < r->n_doors; i++)
        if (cl_slot_of_door(r, i) == slot) return r->doors[i].side != DOOR_UP && (r->doors[i].dest == prev || r->doors[i].dest == next);
    return 0;
}

// 1 while a live group (not a pocket) stands in the tramo between the entrance and the exit of the slot.
static int cl_tramo_live(int slot) {
    const RoomDef *r = room_def();
    if (huida_here()) return !huida_slot_open(r, slot);   // the escape: a shut exit of the route rooms never opens, an open one never shuts
    if (r->type == RT_CRIPTA || cl_population_off()) return 0;
    int lo = cl_entry_block, hi = cl_slot_block(slot);
    if (lo > hi) { const int t = lo; lo = hi; hi = t; }
    for (int k = lo; k <= hi && k < r->blocks; k++)
        if (!voto_ignora(k) && group_of_block(k) >= 0 && !block_is_pocket(k) && !s_rt[k].cleared && !((s_respawned >> k) & 1)) return 1;
    return 0;
}

// Room start: each exit but the one the hero came in by (the door that leads back, the foot, or none at the high altar) is shut while a group lives in its tramo.
static void cl_init(void) {
    const RoomDef *r = room_def();
    s_cl_mask = 0;
    s_cl_opening = 0;
    s_cl_toast = 0;
    memset(s_cl_lift, 0, sizeof(s_cl_lift));
    cl_entry_block = 0;
    int entrance = CL_FOOT;
    for (int i = 0; i < r->n_doors && s_from_room >= 0; i++)
        if (r->doors[i].dest == s_from_room) { entrance = cl_slot_of_door(r, i); cl_entry_block = door_block(r, &r->doors[i]); break; }
    if (r->altar == 2 && s_from_room < 0 && g_arpg.last_altar == s_room) { entrance = -1; cl_entry_block = r->blocks - 1; }   // high altar: the lower tramos stay behind
    if (cierre_suspendido(s_room)) {                       // the escape: no group closes anything, but only the doors of the route are open
        for (int i = 0; i < r->n_doors; i++) {
            const int s = cl_slot_of_door(r, i);
            if (!huida_slot_open(r, s)) s_cl_mask |= (uint8_t)(1u << s);
        }
        if ((r->camp_exit || r->down_exit) && !huida_slot_open(r, CL_FOOT)) s_cl_mask |= (uint8_t)(1u << CL_FOOT);
        return;
    }
    for (int i = 0; i < r->n_doors; i++) {
        const int s = cl_slot_of_door(r, i);
        if (s != entrance && cl_tramo_live(s)) s_cl_mask |= (uint8_t)(1u << s);
    }
    if ((r->camp_exit || r->down_exit) && entrance != CL_FOOT && cl_tramo_live(CL_FOOT)) s_cl_mask |= (uint8_t)(1u << CL_FOOT);
}

// A group fell: every reja whose tramo is now clear starts to rise.
static void cl_check_open(void) {
    int opened = 0;
    for (int s = 0; s < CL_SLOTS; s++) {
        if (!((s_cl_mask >> s) & 1) || ((s_cl_opening >> s) & 1) || cl_tramo_live(s)) continue;
        s_cl_opening |= (uint8_t)(1u << s);
        opened = 1;
    }
    if (opened) sfx_play(SND_DOOR_OPEN, -1);
}

// The reja of the key (RoomDef.gate) closes the back door (Nave 1 and 4) or the one-way shortcut door (Capilla con llave) with its own
// barrier, the same rectangle as the one of the reja de cierre of that exit: whichever rises last frees the collision.
static int cl_key_gate_shuts(int slot) {
    const RoomDef *r = room_def();
    if (s_gate_open || !r->gate) return 0;
    if (slot == CL_BACK) return !gate_inner(r->gate);
    return slot >= CL_SIDE0 && r->locked_door == slot - CL_SIDE0 + 1;
}

static int cl_pushing(int px, int py) {
    for (int s = 0; s < CL_SLOTS; s++) {
        int blk, x, y, w, h;
        if (!((s_cl_mask >> s) & 1) || ((s_cl_opening >> s) & 1) || !cl_rect(s, &blk, &x, &y, &w, &h)) continue;
        const int y0 = window_top(block_of_encounter(blk)) + y;
        if (s == CL_BACK) { if (py <= y0 + h + 14) return 1; }
        else if (s == CL_FOOT) { if (py >= y0 - 14) return 1; }
        else if (py >= y0 && py <= y0 + h) {
            if (x < ENC_CAM_X + 128 ? px <= x + w + 8 : px >= x - 8) return 1;
        }
    }
    return 0;
}

static void cl_update(int px, int py) {
    s_lat_t++;
    if (!s_cl_mask) return;
    if (!s_cl_toast && cl_pushing(px, py)) {
        pickups_toast(huida_here() ? "Cerrado" : "Limpia la sala", 150);
        s_cl_toast = 1;
    }
    int freed = 0;
    for (int s = 0; s < CL_SLOTS; s++) {
        if (!((s_cl_mask >> s) & 1) || !((s_cl_opening >> s) & 1)) continue;
        const int max = s >= CL_SIDE0 ? ARPG_ROOM_HOLE_H_PX : ENC_VERJA_H;
        const int next = s_cl_lift[s] + (s >= CL_SIDE0 ? CL_SLIDE_STEP : CL_LIFT_STEP);
        s_cl_lift[s] = (uint16_t)(next >= max ? max : next);
        if (s_cl_lift[s] < max) continue;
        int blk, x, y, w, h;         // risen: the bodies pass, unless the reja of the key still shuts the same exit
        if (cl_rect(s, &blk, &x, &y, &w, &h) && !cl_key_gate_shuts(s))
            strip_collision_fill_win(x, window_top(block_of_encounter(blk)) + y, w, h, 0);
        s_cl_mask &= (uint8_t)~(1u << s);
        s_cl_opening &= (uint8_t)~(1u << s);
        freed = 1;
    }
    if (freed) nav_refresh_begin(px, py);
}

// Unlock of enemies (DESIGN.md 7, "Desbloqueo progresivo de enemigos"): in normal groups (not in mission or fixed encounters) the Ojos come
// out once the Sello del Claustro is delivered (M1) and the Cireneos once the Clavo de Tadeo is (M3). Until then a Monja de cera (Ojo) or
// a Monaguillo (Cireneo) takes the place, one for one: the substitute is a Monja de cera that prays and heals (RK_EXVOTO_PRAY, 60 of life) or a Monaguillo, placed exactly like one put by hand.
static int kind_unlocked(int g, int kind) {
    if (g >= G_NORMAL_COUNT) return kind;
    if (kind == RK_OJO && !arpg_quest_delivered(QUEST_SELLO)) return RK_EXVOTO_PRAY;
    if (kind == RK_CIRENEO && !arpg_quest_delivered(QUEST_CLAVO)) return RK_MONAGUILLO;
    if (kind == RK_PARROCO && !arpg_quest_delivered(QUEST_LISTA)) return RK_MONAGUILLO;       // the Parroco comes out once don Tomas is beaten (M2)
    if (kind == RK_MONJA && !arpg_quest_delivered(QUEST_DENUNCIA)) return RK_MONAGUILLO;      // the Super Monja comes out in M6
    return kind;
}

// Room pool (room_pool.h): empties it and loads the enemy art this room can show: the groups of its blocks, the boss
// and its escort (the Abanderado also summons Monaguillos), the Exvoto when LEVANTAR can raise allies, and the
// Campanero. Whatever this misses is loaded on demand by chars_ready() and counted in g_pool_misses.
static void room_art_prepare_current(void) {
    uint32_t mask = 0;
    int campanero = 0;
    const RoomDef *r = room_def();
    for (int k = 0; k < r->blocks; k++) {
        const RoomLayout *lay = poster_pop(k);
        if (lay) {
            for (int i = 0; i < lay->n_members; i++)
                mask |= 1u << g_char_group[enemy_type_char_id(enemy_type_of(lay->members[i].type))];
            continue;
        }
        const int g = group_of_block(k);
        if (g < 0) continue;
        for (int p = 0; p < s_groups[g].n_parts; p++) {
            const EnemyType t = enemy_type_of(s_room_kinds[kind_unlocked(g, s_groups[g].parts[p].kind)].enc_type);
            mask |= 1u << g_char_group[enemy_type_char_id(t)];
        }
    }
    if (r->type == RT_CRIPTA) {
        const BossDef *bd = boss_def_of(boss_number(0));
        if (bd->enemy_type == ENEMY_TYPE_CAMPANERO) {
            campanero = 1;
            mask |= 1u << CG_EXVOTO;                              // it raises Exvotos from the floor
        } else {
            mask |= 1u << g_char_group[enemy_type_char_id(bd->enemy_type)];
        }
        if (bd->enemy_type == ENEMY_TYPE_ABANDERADO) mask |= 1u << CG_MONAGUILLO;
        for (int ph = 0; ph < bd->n_phases; ph++)
            for (int i = 0; i < bd->n_escort[ph]; i++)
                mask |= 1u << g_char_group[enemy_type_char_id(bd->escort[ph][i].type)];
    }
    if (huida_here()) {                                      // the Huida de Terror: only the witnesses, their spiders and Leonor's spider (no other group lives on the route)
        mask = (1u << CG_EXVOTO) | (1u << CG_MONAGUILLO) | (1u << CG_SMONJA);
        mask |= (1u << CG_ARANA_EXVOTO) | (1u << CG_ARANA_MONA);
    } else if (r->type == RT_MONJARANA) {                      // Leonor's gallery: the fake group, then her bridge and her spiders (the escape begins here)
        mask |= (1u << CG_EXVOTO) | (1u << CG_MONAGUILLO) | (1u << CG_SMONJA);
    }
    if (r->type == RT_PARROQUIA) mask |= 1u << CG_TOMAS;      // don Tomás: guard walk, smash and kneeling (miniboss of the room)
    if (arpg_inv_has_spell(ARPG_SPELL_LEVANTAR)) mask |= 1u << CG_EXVOTO;   // the tome raises Exvotos
#if ARPG_OJO_TEST
    mask |= 1u << CG_OJO;            // arpg-ojo: the only enemy is the Ojo (ojo_test.c)
#endif
#if LEVANTAR_TEST
    mask |= 1u << CG_OJO;                          // arpg-levantar-prueba: the Ojo and the Charger try the Monaguillo bodyguard (remate_test.c)
#if !LEVANTAR_SALA_B
    mask |= 1u << CG_CHARGER;
#endif
#endif
#if ARPG_EXVOTO_TEST || ARPG_REMATE_TEST
    // Test variants: the rooms are empty and the test code spawns the whole Exvoto family around the hero.
    mask |= (1u << CG_EXVOTO) | (1u << CG_MONAGUILLO);
#if !LEVANTAR_TEST || LEVANTAR_SALA_B
    mask |= (1u << CG_PARROCO) | (1u << CG_SMONJA);
#endif
#endif
#if MINIROM
    mask |= minirom_art_mask();      // mini ROM: the art of the enemies listed in its JSON
#endif
    // Implied art: the Párroco prays with the Exvoto poses; under a Súper Monja's aura the Exvotos and Monaguillos of the
    // room turn into spiders (their spider clips are only loaded in her rooms).
    if (mask & (1u << CG_PARROCO)) mask |= 1u << CG_EXVOTO;
    if (mask & (1u << CG_SMONJA)) {
        if (mask & (1u << CG_EXVOTO)) mask |= 1u << CG_ARANA_EXVOTO;
        if (mask & (1u << CG_MONAGUILLO)) mask |= 1u << CG_ARANA_MONA;
        // Her kneeling prayer and getting-up clips: Leonor (Galeria de la monjaraña) never kneels, she stands, scuttles and bridges.
        if (r->type != RT_MONJARANA && !huida_here()) mask |= 1u << CG_SMONJA_POSES;
    }
    room_art_prepare(mask, campanero);
    room_kit_load(s_room);                      // the props only this room uses (nitrofiles/rooms/sala_NN.rmk) after its enemy art
    // Via Crucis (DESIGN.md 5): the hero's walk-while-charging clip (~140 KB) goes into the pool LAST, after the enemies, the Campanero and the room's
    // props, and only if the relic is socketed as the room loads (one socketed inside a room shows it from the next one). Whatever the room has already taken
    // wins: if the clip does not fit (the Campanero's room, the Galeria de la monjarana) the load fails whole and the hero walks with the plain walk.
    {
        int want = !campanero && arpg_inv_has_mechanic(ARPG_MECH_VIA_CRUCIS);
#if MINIROM
        want |= minirom_hero_cargado();         // mini ROM: the bag holds Via Crucis and the player will socket it in the room
#endif
        if (want) chars_load_group(CG_HERO_CARGADO);
    }
    // What only speeds things up, last of all: the gate pictures (rooms with lateral gates), then the HUD pictures, then the prayer read-ahead buffer.
    // Each takes pool memory only if it fits, after everything above, and falls back to its own path (same image) when it does not.
    lat_cache_attach();
    hud_pics_pool_attach();
    glifo_pool_attach();
}

// Slot of each member in the 4 x 3 grid of the block: kinds[slot] = RK_*, -1 = empty. Ojos take spread-out slots; in the groups of the
// missions the Monjas de cera take {0, 3, 9} and the Super Monja slot 7 (out of her 96 px possession reach from all three), so one Glifo does not kill all the healers and the Super Monja's
// aura does not possess them from the start (DESIGN.md 7).
static int group_kinds(int g, int8_t *kinds) {
    static const uint8_t spread[3] = { 1, 6, 8 };
    static const uint8_t nun_spread[3] = { 0, 3, 9 };
    int total = 0;
    uint8_t left[6];
    for (int i = 0; i < 12; i++) kinds[i] = -1;
    const GroupDef *def = &s_groups[g];
    for (int p = 0; p < def->n_parts; p++) left[p] = def->parts[p].count;
    for (int p = 0; p < def->n_parts; p++) {
        if (kind_unlocked(g, def->parts[p].kind) != RK_OJO) continue;
        for (int c = 0; c < def->parts[p].count && total < 12; c++) {
            int slot = spread[c % 3];
            while (kinds[slot] >= 0) slot = (slot + 1) % 12;
            kinds[slot] = RK_OJO;
            total++;
        }
        left[p] = 0;
    }
    if (is_mission_group(g)) {
        int nuns = 0;
        for (int p = 0; p < def->n_parts; p++) {
            const int kind = kind_unlocked(g, def->parts[p].kind);
            if (kind == RK_EXVOTO_PRAY) {
                while (left[p] && nuns < 3 && kinds[nun_spread[nuns]] < 0) { kinds[nun_spread[nuns++]] = RK_EXVOTO_PRAY; left[p]--; total++; }
            } else if (kind == RK_MONJA && left[p] && kinds[7] < 0) {
                kinds[7] = RK_MONJA; left[p]--; total++;
            }
        }
    }
    for (int p = 0; p < def->n_parts; p++) {
        const int kind = kind_unlocked(g, def->parts[p].kind);
        for (int c = 0; c < left[p] && total < 12; c++) {
            int slot = 0;
            while (kinds[slot] >= 0) slot++;
            kinds[slot] = (int8_t)kind;
            total++;
        }
    }
    return total;
}

// Tier of an Ojo / Cireneo: Parte 1 of the cathedral (this demo) has no tier 2 (DESIGN.md 7); Parte 2 brings it back.
static int tier2_of(int k, int slot) { (void)k; (void)slot; return 0; }

static void room_group_slot(int k, int i, int *out_x, int *out_y) {
    const int top = window_top(block_of_encounter(k));
    const int col = i & 3, row = i >> 2;
    uint32_t h = hash32(s_seed ^ ((uint32_t)k * 0x9e3779b9u) ^ ((uint32_t)i * 0x119de1f3u) ^ 0x534c4f54u);
    int x = ENC_FLOOR_X + 28 + col * 48 + (int)(h % 9u) - 4;
    int y = top + 84 + row * 66 + (int)((h >> 8) % 9u) - 4;
    if (x < ENC_FLOOR_X + 12) x = ENC_FLOOR_X + 12;
    if (x > ENC_FLOOR_X + ENC_FLOOR_W - 12) x = ENC_FLOOR_X + ENC_FLOOR_W - 12;
    *out_x = x;
    *out_y = y;
}

static void place_room_enemy(Enemy *e, const RoomKind *kind, int x, int y, int ordinal, int owner, int hp_pct, int tier2) {
    EnemyType type = enemy_type_of(kind->enc_type);
    memset(e, 0, sizeof(*e));
    e->x = TO_FIXED(x);
    e->y = TO_FIXED(y);
    e->active = 1;
    e->type = type;
    e->pack = owner;
    e->char_id = enemy_type_char_id(type);
    if (enc_is_tomas(e)) e->char_id = CHAR_PARROCO_GUARDIA;     // don Tomás stands (and walks) with his forearms crossed
    // Same life in every room; then the tier (x2 life) and the miniboss multiplier.
    e->max_hp = g_enemy_tuning[type].max_hp * BAL_AT(hp_pct, type, 100) / 100;
    if (kind->guard == 2 && type == ENEMY_TYPE_EXVOTO) e->max_hp = ARPG_MONJA_HP * BAL_AT(hp_pct, type, 100) / 100;   // the praying nun has her own life
    if (tier2) e->max_hp = e->max_hp * BAL(tier2_hp_pct, ARPG_TIER2_HP_PCT) / 100;
    e->max_hp = e->max_hp * hp_pct / 100;
    e->hp = e->max_hp;
    e->dir = (ordinal * 2) % 8;
    e->strafe_dir = (ordinal & 1) ? 1 : -1;
    e->state = ENEMY_STATE_DORMANT;
    if (kind->guard == 2) {              // praying nun: the post is her pose, no home fields (the Exvoto dodge uses them)
        e->home_flags = ENEMY_HOME_GUARD | ENEMY_HOME_NUN;
        enemy_exvoto_start_praying(e, leo_room() ? 0 : (ordinal & 1), (ordinal * 2) % 8);   // the nuns of Sor Leonor's gallery all pray standing: the husk is the one that kneels
    } else if (type == ENEMY_TYPE_SHOOTER || kind->guard) {
        // The Ojo is never garrison (it would hold its post until the hero is within GUARD_RELEASE_DIST): it keeps only its post leash.
        e->home_flags = ENEMY_HOME_SET | (kind->guard && type != ENEMY_TYPE_SHOOTER ? ENEMY_HOME_GUARD : 0);
        *enemy_home_x(e) = x;
        *enemy_home_y(e) = y;
    }
    if (tier2) e->home_flags |= ENEMY_TIER2;
}

static int active_enemies(const Enemy *enemies, int max_enemies) {
    int n = 0;
    for (int i = 0; i < max_enemies; i++) if (enemies[i].active) n++;
    return n;
}

// Places the group of block k asleep. Respects the active cap: with no free slots it leaves the block
// unspawned so a later frame (after the group behind is recycled) can place it.
#if ARPG_BOT
// Balance loop: density of the groups (g_bal.group_pct, 0 or 100 = as designed): below 100 thins the roster out, above adds copies of it.
static void bot_group_density(int8_t *kinds) {
    if (g_bal.group_pct == 0 || g_bal.group_pct == 100) return;
    int valid = 0;
    for (int i = 0; i < 12; i++) if (kinds[i] >= 0) valid++;
    if (valid == 0) return;
    if (g_bal.group_pct < 100) {
        int keep = valid * g_bal.group_pct / 100;
        if (keep < 1) keep = 1;
        int seen = 0;
        for (int i = 0; i < 12; i++) {
            if (kinds[i] < 0) continue;
            seen++;
            if ((seen * keep) / valid == ((seen - 1) * keep) / valid) kinds[i] = -1;
        }
    } else {
        int src[12], ns = 0;
        for (int i = 0; i < 12; i++) if (kinds[i] >= 0 && kinds[i] != RK_OJO) src[ns++] = kinds[i];
        if (ns == 0) for (int i = 0; i < 12; i++) if (kinds[i] >= 0) src[ns++] = kinds[i];
        int extra = valid * (g_bal.group_pct - 100) / 100, c = 0;
        for (int i = 0; i < 12 && extra > 0; i++) {
            if (kinds[i] >= 0) continue;
            kinds[i] = (int8_t)src[c++ % ns];
            extra--;
        }
    }
}
#endif

// Group of the poster: each member at its feet, its state turned into the kind of post (REPOSO_A_ESTADO of gen_salas_rom.py).
// A member is placed when the hero is within ARPG_ROOM_SPAWN_NEAR_PX of its post and it was not placed yet (members_note).
static int member_near(int y, int py) { return y >= py - ARPG_ROOM_SPAWN_NEAR_PX && y <= py + ARPG_ROOM_SPAWN_NEAR_PX; }

static void member_note(int k, int i, int slot) {
    s_member_mask[k] |= (uint16_t)(1u << i);
    if (slot >= 0 && slot < (int)sizeof(s_slot_member)) s_slot_member[slot] = (uint8_t)i;
    if (!(s_member_seen[k] & (1u << i))) {
        s_member_seen[k] |= (uint16_t)(1u << i);
        if (g_enc_stats.members_placed < 255) g_enc_stats.members_placed++;
    }
}

// ---- Sor Leonor, miniboss of the Galeria de la monjaraña (DESIGN-ARPG.md) --------------------------------------------------------
// The one Super Monja of the group (RK_MONJA) is Leonor. Before her scene she is not placed at all (the scene brings her in the
// blackout); once the scene has been seen (ARPG_TIP_LEONOR, saved) she stands behind the nun in the middle of the praying court, who
// is a husk (cascaron). The nuns (RK_EXVOTO_PRAY) pray at fixed posts of this room; the second one is the middle one.
#define LEO_BEHIND_PX 18          // ground px between the husk and Leonor, behind it (away from the hero)
#define LEO_NUNS 5
#define LEO_STATUE_MEMBER 11      // member slot of the group that stands for Leonor's statue once she has been seen
#define LEO_MID_NUN 1             // ordinal of the middle nun among the praying ones
static const int16_t s_leo_nun_post[LEO_NUNS][2] = { { 38, 112 }, { 99, 108 }, { 158, 118 }, { 66, 142 }, { 134, 148 } };   // floor x, y local to the block
static int leo_room(void) { return room_def()->type == RT_MONJARANA; }
static int leo_seen(void) { return (g_arpg.tips & ARPG_TIP_LEONOR) != 0; }
// Member index (slot of the group grid) of the ordinal-th praying nun / of Leonor; -1 when absent.
static int leo_nun_member(const int8_t *kinds, int ordinal) {
    int n = 0;
    for (int i = 0; i < 12; i++) if (kinds[i] == RK_EXVOTO_PRAY && n++ == ordinal) return i;
    return -1;
}
// Members of the gallery group that are no fight: the husk of the middle nun and Leonor's statue (retry, once she has been seen). They have no life, so they never
// count as alive, and they must not keep the group from being "fallen" if the hero clears it from afar and they were never placed (their post was not near).
static uint16_t leo_virtual_members(int k) {
    if (!leo_room() || !leo_seen() || s_huida || k != room_def()->special_block) return 0;
    const int g = group_of_block(k);
    if (g < 0) return 0;
    int8_t kinds[12];
    group_kinds(g, kinds);
    uint16_t bits = (uint16_t)(1u << LEO_STATUE_MEMBER);
    const int nun = leo_nun_member(kinds, LEO_MID_NUN);
    if (nun >= 0) bits |= (uint16_t)(1u << nun);
    return bits;
}
// Fixed posts of this gallery (floor px local to the block) for the praying nuns and for Leonor behind the middle one; 0 = use the grid.
static int leo_post(const int8_t *kinds, int i, int *lx, int *ly) {
    if (!leo_room()) return 0;
    if (kinds[i] == RK_EXVOTO_PRAY) {
        int n = 0;
        for (int j = 0; j < i; j++) if (kinds[j] == RK_EXVOTO_PRAY) n++;
        *lx = s_leo_nun_post[n % LEO_NUNS][0];
        *ly = s_leo_nun_post[n % LEO_NUNS][1];
        return 1;
    }
    if (kinds[i] == RK_MONJA) {
        *lx = s_leo_nun_post[LEO_MID_NUN][0];
        *ly = s_leo_nun_post[LEO_MID_NUN][1] - LEO_BEHIND_PX;
        return 1;
    }
    return 0;
}
// Fixed posts of the Tribunal (floor px local to the block, Galeria del secreto): the hero walks in by the left door (about 20, 178). The vanguard
// stands between the door and the two tall columns (feet x 75..107, y 208..224 and x 131..163, y 260..276); the rear stands behind them, so from
// the door the columns cut the line of sight and the sentence of the rear Ojo.
// Per kind, in order: Ojo (front, rear), Monaguillo (front), Monja de cera (front). 0 = use the grid.
static int tribunal_post(const int8_t *kinds, int i, int *lx, int *ly) {
    static const int16_t s_ojo[2][2] = { { 76, 128 }, { 180, 262 } };
    static const int16_t s_mon[1][2] = { { 68, 158 } };
    static const int16_t s_nun[1][2] = { { 52, 110 } };
    int n = 0;
    for (int j = 0; j < i; j++) if (kinds[j] == kinds[i]) n++;
    const int16_t (*t)[2] = 0;
    if (kinds[i] == RK_OJO && n < 2) t = s_ojo;
    else if (kinds[i] == RK_MONAGUILLO && n < 1) t = s_mon;
    else if (kinds[i] == RK_EXVOTO_PRAY && n < 1) t = s_nun;
    if (!t) return 0;
    *lx = t[n][0];
    *ly = t[n][1];
    return 1;
}
// Leonor before the fight: on her feet (her own standing pose); wake_owner puts her into her spider form when the room wakes.
static void leo_stand(Enemy *e) {
    e->char_id = exvoto_pose_char(e->type, EXVOTO_POSE_PRAY_STAND);
    e->frame = 0;
    e->anim_timer = 0;
    e->dir = DIR_SOUTH;
}
// Turns a praying nun into the husk: kneeling on the last frame of the kneeling prayer, no life, no hit, no AI (state SUSPENDED is inert
// for every system; the flag keeps enemy_suspend_update from ending it).
static void leo_make_statue(Enemy *e);
static void leo_make_shell(Enemy *e) {
    e->hp = 0;
    e->state = ENEMY_STATE_SUSPENDED;
    e->home_flags = ENEMY_HOME_SHELL;
    e->kneel = 1;
    e->char_id = exvoto_pose_char(e->type, EXVOTO_POSE_PRAY_KNEEL);
    e->frame = PLAYER_NUM_FRAMES - 1;
    e->anim_timer = 0;
    e->dir = DIR_SOUTH;
    e->gesture = 0;
    e->hit_timer = e->stun_timer = 0;
    e->suspend_req = 0;
    e->suspend_timer = 0xFF;
    e->burning = 0;
}
// Leonor before her bridge: the shell's inertia (hp 0, SUSPENDED, ENEMY_HOME_SHELL: nothing aims at her, nothing finishes her) but on her feet. huida_begin wakes her.
static void leo_make_statue(Enemy *e) {
    leo_make_shell(e);
    e->kneel = 0;
    leo_stand(e);
    e->pack = ENEMY_PACK_LEONOR;
}

static int spawn_layout_group(Enemy *enemies, int max_enemies, int k, const RoomLayout *lay, int py) {
    const int top = window_top(block_of_encounter(k));
    int active = active_enemies(enemies, max_enemies);
    int made = 0;
    s_member_full[k] = (uint16_t)((1u << lay->n_members) - 1u);
    for (int i = 0; i < lay->n_members && active + made < MAX_GAMEPLAY_ENEMIES; i++) {
        const RoomMember *m = &lay->members[i];
        if ((s_member_mask[k] >> i) & 1u) continue;
        if (!member_near(top + m->y, py)) continue;
        int slot = -1;
        for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) { slot = s; break; }
        if (slot < 0) break;
        RoomKind kind = { m->type, (uint8_t)(m->state == ENC_S_PRAY ? 2 : m->state == ENC_S_GUARD ? 1 : 0) };
        if (m->state == ENC_S_PRAY && m->type != ENC_E_EXVOTO) kind.guard = 1;     // only the Exvoto has the praying pose
        int mx = m->x, my = m->y, state = m->state;
        if (m->type == ENC_E_MONAGUILLO) {                  // group with a wax nun: the acolyte rests at her side (16-24 px), not at its own post
            for (int j = 0; j < lay->n_members; j++) {
                const RoomMember *nun = &lay->members[j];
                if (nun->type != ENC_E_EXVOTO || nun->state != ENC_S_PRAY) continue;
                mx = nun->x + ((i & 1) ? -20 : 20);
                my = nun->y + 4;
                state = ENC_S_DORMANT;
                break;
            }
        }
        const int x = ENC_FLOOR_X + mx, y = top + my;
        int placed = 0;
        for (int t = 0; t < 4 && !placed; t++) {
            int tx = x + (t == 1 ? 12 : t == 2 ? -12 : 0);
            int ty = y + (t == 3 ? 12 : 0);
            if (position_is_free(TO_FIXED(tx), TO_FIXED(ty))) {
                place_room_enemy(&enemies[slot], &kind, tx, ty, i, k, 100, 0);
                rest_assign(slot, state, &enemies[slot]);          // ENC_S_CRAWL.. sleep and move around the post (0 for the others)
                placed = 1;
            }
        }
        if (placed) { made++; member_note(k, i, slot); }
    }
    return made;
}

static int spawn_room_group(Enemy *enemies, int max_enemies, int k, int py) {
    const RoomLayout *lay = poster_pop(k);
    if (lay) return spawn_layout_group(enemies, max_enemies, k, lay, py);
    const int g = group_of_block(k);
    if (g < 0) return 0;
    int8_t kinds[12];
    group_kinds(g, kinds);
#if ARPG_BOT
    bot_group_density(kinds);
#endif
    if (leo_room() && leo_seen() && !s_huida && kinds[LEO_STATUE_MEMBER] < 0) kinds[LEO_STATUE_MEMBER] = RK_MONJA;   // seen already: Leonor stands behind the husk from the start (a member, so the room waits for her)
    int active = active_enemies(enemies, max_enemies);
    int made = 0;
    s_member_full[k] = 0;
    for (int i = 0; i < 12; i++) if (kinds[i] >= 0) s_member_full[k] |= (uint16_t)(1u << i);
    for (int i = 0; i < 12 && active + made < MAX_GAMEPLAY_ENEMIES; i++) {
        if (kinds[i] < 0 || ((s_member_mask[k] >> i) & 1u)) continue;
        int slot = -1;
        for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) { slot = s; break; }
        if (slot < 0) break;
        int x, y;
        room_group_slot(k, i, &x, &y);
        {
            int lx, ly;
            if (leo_post(kinds, i, &lx, &ly) || (g == G_TRIBUNAL && tribunal_post(kinds, i, &lx, &ly)) || bart_post(g, i, &lx, &ly)) { x = ENC_FLOOR_X + lx; y = window_top(block_of_encounter(k)) + ly; }
        }
        if (!member_near(y, py)) continue;
        RoomKind leo_kind;
        const RoomKind *kind = &s_room_kinds[kinds[i]];
        if (leo_room() && kinds[i] == RK_MONJA) { leo_kind = *kind; leo_kind.guard = 0; kind = &leo_kind; }   // Leonor: no garrison post
        const int tier2 = (kinds[i] == RK_OJO || kinds[i] == RK_CIRENEO) ? tier2_of(k, i) : 0;
        int placed = 0;
        for (int t = 0; t < 4 && !placed; t++) {           // nudge around a prop before giving up on the slot
            int tx = x + (t == 1 ? 12 : t == 2 ? -12 : 0);
            int ty = y + (t == 3 ? 12 : 0);
            if (position_is_free(TO_FIXED(tx), TO_FIXED(ty))) {
                place_room_enemy(&enemies[slot], kind, tx, ty, i, k, 100, tier2);
                rest_assign(slot, block_is_pocket(k) || g == G_BARTOLOME ? 0 : rest_mode_for(kind->enc_type, kind->guard), &enemies[slot]);   // a pocket sleeps still; so does Bartolome's ring
                if (g == G_BARTOLOME && i == BART_MEMBER) { enemies[slot].max_hp = enemies[slot].max_hp * 2; enemies[slot].hp = enemies[slot].max_hp; }   // Bartolome: twice the life of a Cireneo
                if (leo_room() && kinds[i] == RK_MONJA) { leo_make_statue(&enemies[slot]); s_leo_slot = slot; g_leo_dbg[2] = (uint8_t)(slot + 1); }   // on her feet, still, until her bridge
                if (leo_room() && kinds[i] == RK_EXVOTO_PRAY && i == leo_nun_member(kinds, LEO_MID_NUN) && leo_seen()) { leo_make_shell(&enemies[slot]); g_leo_dbg[1] = (uint8_t)(slot + 1); }
                placed = 1;
            }
        }
        if (placed) {
            made++;
            if (!(s_member_seen[k] & (1u << i))) {          // first time this member comes out: the unlock of enemies is counted for the scenarios
                const int et = kind->enc_type;
                if (et == ENC_E_OJO && g_enc_stats.placed_ojos < 255) g_enc_stats.placed_ojos++;
                else if (et == ENC_E_CIRENEO && g_enc_stats.placed_cireneos < 255) g_enc_stats.placed_cireneos++;
                else if (et == ENC_E_EXVOTO && g_enc_stats.placed_monjas < 255) g_enc_stats.placed_monjas++;
                else if (et == ENC_E_MONAGUILLO && g_enc_stats.placed_monaguillos < 255) g_enc_stats.placed_monaguillos++;
                if (et == ENC_E_EXVOTO && kind->guard == 2) {      // praying nuns, whoever asked for them (the group or the Ojo's substitute)
                    const int hp = enemies[slot].max_hp > 255 ? 255 : enemies[slot].max_hp;
                    if (g_enc_stats.placed_orantes < 255) g_enc_stats.placed_orantes++;
                    if (hp < g_enc_stats.orante_hp_min) g_enc_stats.orante_hp_min = (uint8_t)hp;
                    if (hp > g_enc_stats.orante_hp_max) g_enc_stats.orante_hp_max = (uint8_t)hp;
                    if (enemies[slot].home_flags & ENEMY_HOME_GUARD) g_enc_stats.orantes_guard++;
                }
            }
            member_note(k, i, slot);
        }
    }
    return made;
}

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
        if (!e->active || e->pack != owner) continue;
        if (e->state != ENEMY_STATE_DORMANT) continue;
        e->state = (e->home_flags & ENEMY_HOME_GUARD) ? ENEMY_STATE_GUARD : ENEMY_INITIAL_STATE(e->type);
        e->state_timer = 0;
        e->home_flags &= (uint8_t)~ENEMY_HOME_HIDDEN;
    }
}

// ---------------------------------------------------------------------------
// Extra groups of the rooms of passage (DESIGN.md 12, decided 2026-12-01): small groups (3 bodies) in the gap between two groups of the room, in the
// central aisle, so the hero does not walk long without a fight. Pack XG_PACK0 + block. Only the types the room already carries are used:
// what the art pool of the room does not hold (or the Ojo before M1) falls back to a Monaguillo and then to a Bebe. Never in the encounter blocks of
// the missions, in the secret pockets, under the Voto de Abstencion or in the Huida de Terror.
// ---------------------------------------------------------------------------
typedef struct { uint8_t room, block; int16_t cx, cy; uint8_t kind[XG_MEMBERS]; } XgDef;   // cx: floor-local x of the centre, cy: block-local y
#define XG_B RK_BEBE
#define XG_M RK_MONAGUILLO
#define XG_O RK_OJO
static const XgDef s_xg[] = {
    { 0, 0, 118, 230, { XG_B, XG_B, XG_B } },     // Nave 1
    { 0, 1,  90, 300, { XG_B, XG_B, XG_B } },
    { 1, 1, 118, 300, { XG_B, XG_B, XG_M } },     // Nave 2
    { 1, 2,  90, 300, { XG_B, XG_M, XG_B } },
    { 2, 0, 118, 230, { XG_B, XG_B, XG_M } },     // Nave 3 (its north block is Bartolome)
    { 2, 1,  90, 300, { XG_B, XG_B, XG_O } },
    { 3, 0, 118, 230, { XG_M, XG_B, XG_B } },     // Nave 4
    { 3, 1,  90, 300, { XG_B, XG_B, XG_O } },
    { 6, 0, 118, 300, { XG_B, XG_B, XG_B } },     // Claustro bajo
    { 6, 1,  90, 300, { XG_B, XG_B, XG_B } },
    { 7, 0, 118, 300, { XG_B, XG_B, XG_M } },     // Claustro alto
    { 7, 1,  90, 300, { XG_B, XG_B, XG_O } },
    { 8, 0, 118, 300, { XG_B, XG_B, XG_M } },     // Enfermeria (south of the reja)
    { 8, 2,  90, 300, { XG_B, XG_M, XG_B } },
    { 9, 0, 118, 300, { XG_B, XG_B, XG_B } },     // Osario
    { 9, 1,  90, 300, { XG_B, XG_B, XG_O } },
    { 12, 1, 118, 300, { XG_B, XG_B, XG_M } },    // Galeria de bajada
    { 13, 0, 118, 300, { XG_B, XG_M, XG_B } },    // Capilla con llave (its antechamber)
};
static const int8_t s_xg_off[XG_MEMBERS][2] = { { -24, 6 }, { 24, 6 }, { 0, -16 } };

static const XgDef *xg_def(int k) {
    for (unsigned i = 0; i < sizeof(s_xg) / sizeof(s_xg[0]); i++)
        if (s_xg[i].room == s_room && s_xg[i].block == k) return &s_xg[i];
    return 0;
}
static int xg_art_loaded(int rk) {
    const int g = g_char_group[enemy_type_char_id(enemy_type_of(s_room_kinds[rk].enc_type))];
    return g < 0 || ((g_chars_loaded >> g) & 1u);
}
// The kind of body that really stands in the slot of `want`: -1 = the room carries no art for any of them.
static int xg_kind(int want) {
    int rk = want;
    if (rk == RK_OJO && (!arpg_quest_delivered(QUEST_SELLO) || !xg_art_loaded(RK_OJO))) rk = RK_MONAGUILLO;
    if (rk == RK_MONAGUILLO && !xg_art_loaded(RK_MONAGUILLO)) rk = RK_BEBE;
    return xg_art_loaded(rk) ? rk : -1;
}

// Places, asleep, the members of the extra groups of the blocks lo..hi-1 whose post is near the hero (same proximity rule and pool cap as the groups).
static void xg_place(Enemy *enemies, int max_enemies, int lo, int hi, int py) {
    if (huida_here() || voto_vigente() || cl_population_off()) return;
    for (int k = lo; k < hi; k++) {
        const XgDef *d = xg_def(k);
        if (!d || ((s_xg_skip >> k) & 1u)) continue;
        const int top = window_top(block_of_encounter(k));
        int made = 0;
        for (int i = 0; i < XG_MEMBERS; i++) {
            if ((s_xg_mask[k] >> i) & 1u) continue;
            const int y = top + d->cy + s_xg_off[i][1];
            if (!member_near(y, py) || active_enemies(enemies, max_enemies) >= MAX_GAMEPLAY_ENEMIES) continue;
            int slot = -1;
            for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) { slot = s; break; }
            if (slot < 0) break;
            const int rk = xg_kind(d->kind[i]);
            const int x = ENC_FLOOR_X + d->cx + s_xg_off[i][0];
            int placed = 0;
            for (int t = 0; t < 8 && rk >= 0 && !placed; t++) {            // nudge around a prop before giving up on the post
                static const int8_t nud[8][2] = { { 0, 0 }, { 12, 0 }, { -12, 0 }, { 0, 12 }, { 0, -12 }, { 24, 0 }, { -24, 0 }, { 0, 24 } };
                const int tx = x + nud[t][0], ty = y + nud[t][1];
                if (position_is_free(TO_FIXED(tx), TO_FIXED(ty))) {
                    place_room_enemy(&enemies[slot], &s_room_kinds[rk], tx, ty, i, XG_PACK0 + k, 100, 0);
                    rest_assign(slot, rest_mode_for(s_room_kinds[rk].enc_type, 0), &enemies[slot]);
                    s_slot_member[slot] = (uint8_t)i;
                    placed = 1;
                }
            }
            s_xg_mask[k] |= (uint8_t)(1u << i);                             // a post that cannot be filled is not retried
            if (placed) { made++; if (g_xg_dbg[0] < 255) g_xg_dbg[0]++; }
            else if (g_xg_dbg[2] < 255) g_xg_dbg[2]++;
        }
        if (made && ((s_xg_awake >> k) & 1u)) wake_owner(enemies, max_enemies, XG_PACK0 + k);   // joins a group already awake
    }
}
// After rest_update: an extra group wakes by itself, when the hero is inside the warning radius of a member (crawlers: rest_update) or hits one.
// Returns the number of extra bodies alive in blocks lo..hi-1 (stats).
static int xg_wake(Enemy *enemies, int max_enemies, int lo, int hi) {
    int alive_all = 0;
    for (int k = lo; k < hi; k++) {
        if (!s_xg_mask[k]) continue;
        const int pack = XG_PACK0 + k;
        const uint32_t b = 1u << pack;
        int hurt;
        alive_all += alive_of(enemies, max_enemies, pack, &hurt);
        if ((s_xg_awake >> k) & 1u) continue;
        if ((s_rest_group_mask & b) ? !(s_rest_wake_mask & b) : !((s_near_mask & b) || (s_rest_wake_mask & b) || hurt)) continue;
        s_xg_awake |= (uint8_t)(1u << k);
        wake_owner(enemies, max_enemies, pack);
    }
    g_xg_dbg[1] = (uint8_t)(alive_all > 255 ? 255 : alive_all);
    g_xg_dbg[5] = s_xg_awake;
    return alive_all;
}

// Miniboss don Tomas (DESIGN.md, Capilla del párroco): the Parroco of the room. The group waking is held until the entrance
// scene is closed; with him kneeling and every Monaguillo down, the lucid scene plays and he gets up reeling (the finisher kills
// him, and then the rest of the group falls). Enemy.kneel is his stage (gameplay.c tomas_takes_blow).
static const char *const s_tomas_intro[4] = { "¿Otro más que viene a por ellos?", "Me planté en mi puerta y no los entregué.", "Mis muchachos... No os los llevaréis.", "Nadie volverá a tocar a mis niños." };
static const char *const s_tomas_lucid[5] = { "Ya no rezan... Por fin descansan.", "Pedí que nada los alcanzara a través de mí.", "Y me encerré con ellos en esta cera.", "Por fin los has liberado.", "Libérame a mí también." };
static const char *const s_tomas_plea[2] = { "No puedo más... Ya no puedo protegerlos.", "Perdonadme, muchachos." };
enum { TOMAS_NONE = 0, TOMAS_TALKING, TOMAS_DONE };
static uint8_t s_tomas_intro_st, s_tomas_lucid_st, s_tomas_plea_st;
static uint8_t s_tomas_seen;       // the Parroco has been placed in this room: when he is gone he fell

extern Enemy g_enemies[];   // main.c
// An allied Parroco (Levantar) is not don Tomas, whatever the room.
int enc_is_tomas(const Enemy *e) { return e->type == ENEMY_TYPE_PARROCO && room_def()->type == RT_PARROQUIA && !allies_is_ally(e, g_enemies); }

int enc_tomas_guarding(const Enemy *e) {
    return enc_is_tomas(e) && e->kneel == 0 && e->state != ENEMY_STATE_TOMAS_ABIERTO && e->state != ENEMY_STATE_KNEEL;
}

int enc_tomas_scene_done(void) { return s_tomas_intro_st == TOMAS_DONE; }

static void tomas_reset(void) {
    s_tomas_intro_st = s_tomas_lucid_st = s_tomas_plea_st = TOMAS_NONE;
    s_tomas_seen = 0;
    dialog_cancel();
}

// Wake gate of the group (called when it is about to wake): 1 = go ahead, 0 = hold it this frame (scene in progress).
static int tomas_wake_gate(void) {
    if (room_def()->type != RT_PARROQUIA || s_tomas_intro_st == TOMAS_DONE) return 1;
    if (s_tomas_intro_st == TOMAS_NONE) {
        dialog_start("Don Tomás", s_tomas_intro, 4);
        s_tomas_intro_st = TOMAS_TALKING;
        return 0;
    }
    if (dialog_active()) return 0;
    s_tomas_intro_st = TOMAS_DONE;
    return 1;
}

// Once per frame for the group k of the Capilla: lucid scene and the fall of the group.
static void tomas_update(Enemy *enemies, int max_enemies, int k) {
    Enemy *t = 0;
    int monaguillos = 0;
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active || e->pack != k || e->hp <= 0) continue;
        if (e->type == ENEMY_TYPE_PARROCO) t = e;
        else if (e->type == ENEMY_TYPE_MONAGUILLO) monaguillos++;
    }
    if (!t) {
        if (!s_tomas_seen) return;
        s_tomas_seen = 0;                                   // he fell: his group falls with him
        for (int i = 0; i < max_enemies; i++)
            if (enemies[i].active && enemies[i].hp > 0 && enemies[i].pack == k) enemy_hit(&enemies[i], 9999, 0, 0);
        return;
    }
    s_tomas_seen = 1;
    if (s_tomas_lucid_st == TOMAS_TALKING) {
        if (dialog_active()) return;
        s_tomas_lucid_st = TOMAS_DONE;                      // the scene is over: he gets up reeling, for the finisher
        t->kneel = 2;
        t->state = ENEMY_STATE_RISE;                        // his own getting-up clip; enemy_ai.c leaves him reeling when it ends
        t->state_timer = EXVOTO_RISE_FRAMES;
        t->char_id = CHAR_PARROCO_STAND_UP;
        t->frame = 0;
        t->anim_timer = 0;
        return;
    }
    if (s_tomas_plea_st == TOMAS_TALKING && !dialog_active()) s_tomas_plea_st = TOMAS_DONE;   // Monaguillos go for the hero
    if (s_tomas_plea_st == TOMAS_NONE && t->state == ENEMY_STATE_KNEEL && monaguillos > 0) {
        dialog_start("Don Tomás", s_tomas_plea, 2);
        s_tomas_plea_st = TOMAS_TALKING;
        return;
    }
    if (s_tomas_lucid_st == TOMAS_NONE && t->state == ENEMY_STATE_KNEEL && monaguillos == 0) {
        dialog_start("Don Tomás", s_tomas_lucid, 5);
        s_tomas_lucid_st = TOMAS_TALKING;
    }
}

// ---- Padre Anselmo, miniboss of the Galeria de la Misa (M4, DESIGN.md) ----------------------------------------------------------------
// Three Faroles de Absolucion (the candelabro de pie as a prop with life, ENEMY_HOME_FAROL) stand along the gallery, each with its own escort on
// guard. While any farol burns, Anselmo (the body of an Ojo that never shoots, ENEMY_HOME_ANSELMO) is untouchable: blows rebound
// (enc_anselmo_bounces). He waits beside the lowest farol still burning; when it breaks he runs to the next one and its escort charges the hero.
// With the third broken he is cornered at the back, speaks (dialog), and then falls in a couple of blows. The encounter is the block of the Misa
// (pack = special block: Anselmo and the faroles): it ends, with the key and its xp, when he dies. The escorts are packs ANS_PACK0 + farol: they
// come out as the hero nears (the pool holds 24) and do not hold the encounter open.
#define ANS_FAROLES 3
#define ANS_ESCORT 7
#define ANS_PACK0 8                    // pack of the escort of farol f (blocks use packs 0..2)
#define ANS_FAROL_HP 40                // [TUNABLE-PLACEHOLDER] about four or five punches of the hero (6..10 each at level 4)
#define ANS_HP 24                      // [TUNABLE-PLACEHOLDER] once he has spoken: two or three punches
#define ANS_RUN_SPEED 480              // 8.8 fixed: faster than the hero (326): he runs, in plain sight (a farol to the next in ~7 s)
#define ANS_SPAWN_PX 250               // an escort is placed when the hero is this close (world y) to its farol
#define ANS_WAKE_PX 80                 // ground px from the farol: the hero this close wakes its escort (as does a hit, or the farol breaking)
#define ANS_BESIDE_DX 30                // where he stands, from the farol he waits at (in front of it)
#define ANS_BESIDE_DY 6
#define ANS_TALK_PX 190                // ground px: cornered Anselmo speaks when the hero is this close
static const int16_t s_ans_farol[ANS_FAROLES][3] = { { 88, 0, 60 }, { 104, 1, 332 }, { 104, 1, 115 } };   // floor x, block, y local to the block: the first is 150+ px in from the door; the second keeps its escort clear of the reja (bars and shadow end at world y 1048); the lane between the benches is world x 190..314
static const int16_t s_ans_corner[3] = { 104, 1, 52 };
static const struct { uint8_t kind; int8_t dx, dy; } s_ans_escort[ANS_ESCORT] = {
    { RK_OJO, -38, -22 }, { RK_OJO, 36, -28 }, { RK_CIRENEO, -6, 48 }, { RK_EXVOTO_PRAY, -38, 12 }, { RK_EXVOTO_PRAY, 36, 36 },
    { RK_MONAGUILLO, -16, -34 }, { RK_MONAGUILLO, 14, -36 },
};
static const char *const s_ans_speech[5] = {
    "¡Esperad! Yo solo confesaba...", "La Iglesia lo sabía y calló.", "Los muchachos mentían.", "El farol me examinó y no halló culpa.", "Tomad la llave. Tomadla y dejadme.",
};
enum { ANS_TALK_NONE = 0, ANS_TALK_ON, ANS_TALK_DONE };
static uint8_t s_ans_init, s_ans_seen, s_ans_talk, s_ans_woken, s_ans_open;
static uint8_t s_ans_mask[ANS_FAROLES];      // escort members already placed (a dead one is not placed again)

static int ans_room(void) { return room_def()->type == RT_MISA; }
static void ans_reset(void) {
    s_ans_init = s_ans_seen = s_ans_talk = s_ans_woken = s_ans_open = 0;
    memset(s_ans_mask, 0, sizeof(s_ans_mask));
}
int enc_anselmo_bounces(const Enemy *e) { return (e->home_flags & ENEMY_HOME_ANSELMO) && !s_ans_open; }

static void ans_pos(int f, int *x, int *y) {
    *x = ENC_FLOOR_X + s_ans_farol[f][0];
    *y = window_top(block_of_encounter(s_ans_farol[f][1])) + s_ans_farol[f][2];
}

static int ans_free_slot(Enemy *enemies, int max_enemies) {
    if (active_enemies(enemies, max_enemies) >= MAX_GAMEPLAY_ENEMIES) return -1;
    for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) return s;
    return -1;
}

static int ans_place(Enemy *enemies, int max_enemies, int kind, int x, int y, int ordinal, int pack) {
    const int slot = ans_free_slot(enemies, max_enemies);
    if (slot < 0) return -1;
    int px = x, py = y, ok = 0;
    for (int t = 0; t < 4 && !ok; t++) {               // nudge around a prop before giving up on the spot
        px = x + (t == 1 ? 12 : t == 2 ? -12 : 0);
        py = y + (t == 3 ? 12 : 0);
        ok = position_is_free(TO_FIXED(px), TO_FIXED(py));
    }
    if (!ok) return -1;
    place_room_enemy(&enemies[slot], &s_room_kinds[kind], px, py, ordinal, pack, 100, 0);
    rest_assign(slot, 0, &enemies[slot]);
    return slot;
}

static void ans_populate(Enemy *enemies, int max_enemies, int k, int py) {
    int x, y;
    if (!s_ans_init) {                                 // Anselmo and the three faroles, together, as the room loads
        if (!gate_satisfied()) return;                 // without the Clavo the reja stays shut: faroles in front of it and one behind would leave him running at the bars
        if (active_enemies(enemies, max_enemies) > MAX_GAMEPLAY_ENEMIES - 4) return;
        for (int f = 0; f < ANS_FAROLES; f++) {
            ans_pos(f, &x, &y);
            const int s = ans_place(enemies, max_enemies, RK_MONAGUILLO, x, y, f, k);
            if (s < 0) continue;
            Enemy *e = &enemies[s];
            e->home_flags = ENEMY_HOME_FAROL;
            e->max_hp = e->hp = ANS_FAROL_HP;
            e->dir = f;                                // the farol's own number
        }
        ans_pos(0, &x, &y);
        const int s = ans_place(enemies, max_enemies, RK_OJO, x + ANS_BESIDE_DX, y + ANS_BESIDE_DY, 3, k);
        if (s >= 0) {
            Enemy *e = &enemies[s];
            e->home_flags |= ENEMY_HOME_ANSELMO;
            e->max_hp = e->hp = ANS_HP;
            e->dir = DIR_WEST;
        }
        s_ans_init = 1;
        s_rt[k].spawned = s_rt[k].awake = 1;
        s_member_full[k] = s_member_mask[k] = 1;       // one virtual member: the encounter is clear when the pack of Anselmo is gone
        return;
    }
    for (int f = 0; f < ANS_FAROLES; f++) {            // the escorts come out as the hero nears (all that fit; the rest on a later frame)
        if (s_ans_mask[f] == (1u << ANS_ESCORT) - 1u) continue;
        ans_pos(f, &x, &y);
        if (y < py - ANS_SPAWN_PX || y > py + ANS_SPAWN_PX) continue;
        for (int i = 0; i < ANS_ESCORT; i++) {
            if ((s_ans_mask[f] >> i) & 1u) continue;
            const int s = ans_place(enemies, max_enemies, s_ans_escort[i].kind, x + s_ans_escort[i].dx, y + s_ans_escort[i].dy, i, ANS_PACK0 + f);
            if (s < 0) break;
            s_ans_mask[f] |= (uint8_t)(1u << i);
            if (s_ans_woken & (1u << f)) {                 // late arrivals of a farol already broken charge at once (the praying Monjas too: wake_owner leaves them outside Leonor's room)
                wake_owner(enemies, max_enemies, ANS_PACK0 + f);
                if (enemies[s].type == ENEMY_TYPE_EXVOTO && enemies[s].state == ENEMY_STATE_PRAY) enemy_exvoto_wake(&enemies[s]);
            }
        }
    }
}

// One step of Anselmo towards (tx, ty) along the 8 directions, sliding along what blocks him. 0 = he is there.
static int ans_move(Enemy *e, int tx, int ty, int speed) {
    const int dx = tx - TO_INT(e->x), dy = ty - TO_INT(e->y);
    if (dx * dx + GROUND_DY2(dy) <= 36) return 0;
    const int dir = enemy_dir_from_vector(TO_FIXED(dx), TO_FIXED(dy));
    const fixed vx = (s_rest_vx[dir] * speed) >> 8, vy = (s_rest_vy[dir] * speed) >> 8;
    e->dir = dir;
    const fixed ox = e->x, oy = e->y;
    if (!sweep_position(&e->x, &e->y, vx, vy) && !(vx && sweep_position(&e->x, &e->y, vx, 0))) { if (vy) sweep_position(&e->x, &e->y, 0, vy); }
    return e->x != ox || e->y != oy;                  // stuck against a wall: he is not running
}

static void ans_update(Enemy *enemies, int max_enemies, int k, int px, int py) {
    if (s_rt[k].cleared || cl_population_off()) return;
    ans_populate(enemies, max_enemies, k, py);
    if (!s_ans_init) return;
    Enemy *a = 0;
    int burning = 0, hit_mask = 0;
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active || e->hp <= 0 || e->pack != k) continue;
        if (e->home_flags & ENEMY_HOME_ANSELMO) a = e;
        else if (e->home_flags & ENEMY_HOME_FAROL) {
            burning |= 1 << (e->dir & 3);
            if (e->hp < e->max_hp) hit_mask |= 1 << (e->dir & 3);   // a blow on the farol wakes its escort
        }
    }
    if (!a) {
        if (!s_ans_seen) return;
        s_ans_seen = 0;                                          // he fell: his escorts fall with him
        g_death_phase = DEATH_VISUALS;                           // they break up with the usual debris, but pay no xp and drop nothing: the encounter pays
        for (int i = 0; i < max_enemies; i++)
            if (enemies[i].active && enemies[i].hp > 0 && enemies[i].pack >= ANS_PACK0) enemy_expire(&enemies[i]);
        g_death_phase = DEATH_ALL;
        return;
    }
    s_ans_seen = 1;
    for (int f = 0; f < ANS_FAROLES; f++) {                      // the escort of a farol that broke (or was hit) charges; so does one the hero walks up to
        if ((s_ans_woken >> f) & 1u) continue;
        int fx, fy;
        ans_pos(f, &fx, &fy);
        const int dx = px - fx, dy = py - fy;
        const int near = dx * dx + GROUND_DY2(dy) <= ANS_WAKE_PX * ANS_WAKE_PX;
        if (!((burning >> f) & 1) || ((hit_mask >> f) & 1) || near || ((s_rest_wake_mask >> (ANS_PACK0 + f)) & 1u)) {
            s_ans_woken |= (uint8_t)(1u << f);
            wake_owner(enemies, max_enemies, ANS_PACK0 + f);
            for (int i = 0; i < max_enemies; i++)
                if (enemies[i].active && enemies[i].pack == ANS_PACK0 + f && enemies[i].type == ENEMY_TYPE_EXVOTO && enemies[i].state == ENEMY_STATE_PRAY) enemy_exvoto_wake(&enemies[i]);
        }
    }
    // Where Anselmo stands: beside the lowest farol that still burns; with none left, in the corner at the back.
    int tx, ty, cur = -1;
    for (int f = 0; f < ANS_FAROLES && cur < 0; f++) if ((burning >> f) & 1) cur = f;
    if (cur >= 0) {
        ans_pos(cur, &tx, &ty);
        tx += ANS_BESIDE_DX; ty += ANS_BESIDE_DY;
        if (cur == 2 && !s_gate_open && !s_gate_opening && room_def()->gate && gate_satisfied()) {   // the reja of the gallery rises for the run to the back
            s_gate_opening = 1;
            sfx_play(SND_DOOR_OPEN, -1);
        }
    } else {
        tx = ENC_FLOOR_X + s_ans_corner[0];
        ty = window_top(block_of_encounter(s_ans_corner[1])) + s_ans_corner[2];
    }
    a->state = ENEMY_STATE_DORMANT;                              // he never fights: no AI of the Ojo touches him
    int moving = 0;
    if (!dialog_active()) moving = ans_move(a, tx, ty, ANS_RUN_SPEED);
    if (!moving) {
        a->dir = enemy_dir_from_vector(TO_FIXED(px - TO_INT(a->x)), TO_FIXED(py - TO_INT(a->y)));   // he watches the hero
        a->frame = 0;
        a->anim_timer = 0;
    } else {
        int period = g_characters[a->char_id].anim_period;
        if (period <= 0) period = 4;
        if (++a->anim_timer >= period / 2 + 1) { a->anim_timer = 0; a->frame = (a->frame + 1) % PLAYER_NUM_FRAMES; }   // running: the walk twice as fast
    }
    if (cur < 0 && !moving && s_ans_talk == ANS_TALK_NONE) {     // cornered: three last excuses, then he can be hit
        const int dx = px - TO_INT(a->x), dy = py - TO_INT(a->y);
        if (dx * dx + GROUND_DY2(dy) <= ANS_TALK_PX * ANS_TALK_PX) {
            dialog_start("Padre Anselmo", s_ans_speech, 5);
            s_ans_talk = ANS_TALK_ON;
        }
    }
    if (s_ans_talk == ANS_TALK_ON && !dialog_active()) { s_ans_talk = ANS_TALK_DONE; s_ans_open = 1; }
}

// Escort and phases live in boss.c (BossDef above); these are the hooks it calls. They need the enemy pool and the hero
// position the last enc_update saw.
static Enemy *s_pool;
static int s_pool_n, s_hero_px, s_hero_py;

// ---- Voto de Abstencion (M3, DESIGN.md 7) and the arena of Bartolome (Nave 3 north) ---------------------------------------------------
// g_voto (arpg_campaign.h) is RAM only. While sworn: the rejas de cierre of Naves 1..3 ignore every group but the arena's (voto_ignora),
// any death of a non-ally outside the arena group breaks the Voto (enc_voto_enemy_died: the rejas of the room fall again at once and the
// arena is sealed by an invisible body barrier across the south end of its block, voto_seals) and the passive damage leaves enemies at 1
// life (enc_voto_spares). Bartolome's group falling fulfils it.
static const char *const s_bart_intro[4] = { "¿Vienes a por el clavo de Tadeo?", "Le pedí que no le temblara el pulso.", "La cruz la pedí yo. Para no volver a huir.", "Esta vez no me voy a mover de aquí." };
// Posts (floor px local to the block) of the 10 slots: 3 praying nuns in the middle, ringed by 4 Monaguillos and 3 Cireneos in front and on the flanks (the middle one is Bartolome).
static const int16_t s_bart_posts[10][2] = {
    { 94, 112 }, { 114, 112 }, { 104, 94 },                      // nuns, ~20 px apart
    { 62, 106 }, { 146, 106 }, { 104, 66 }, { 104, 148 },        // Monaguillos: W, E, N, S of the nuns at ~40 px
    { 104, 186 }, { 44, 162 }, { 164, 162 },                     // Bartolome in front, a Cireneo on each flank (>= 60 px apart)
};
static int bart_post(int g, int i, int *lx, int *ly) {
    if (g != G_BARTOLOME || i < 0 || i >= 10) return 0;
    *lx = s_bart_posts[i][0];
    *ly = s_bart_posts[i][1];
    return 1;
}
static int voto_arena(int k) { return s_room == s_mission_enc[QUEST_CLAVO].room && k == s_mission_enc[QUEST_CLAVO].block; }
static int voto_vigente(void) { return g_voto == VOTO_JURADO && !arpg_quest_delivered(QUEST_CLAVO); }
static int voto_ignora(int k) { return voto_vigente() && s_room <= 2 && !voto_arena(k); }
static int voto_seals(int k) { return g_voto == VOTO_ROTO && voto_arena(k) && !s_rt[k].cleared && !arpg_quest_delivered(QUEST_CLAVO); }
static int voto_arena_enemy(const Enemy *e) { return voto_arena(e->pack) && group_of_block(e->pack) == G_BARTOLOME; }
int enc_voto_spares(const Enemy *e) { return voto_vigente() && !voto_arena_enemy(e); }

static void voto_reimpose(void) {
    cl_init();                                       // the rule of every other day: the rejas of the tramos with a live group
    for (int sl = 0; sl < CL_SLOTS; sl++) {
        int blk, x, y, w, h;
        if (!((s_cl_mask >> sl) & 1) || !cl_rect(sl, &blk, &x, &y, &w, &h)) continue;
        strip_collision_fill_win(x, window_top(block_of_encounter(blk)) + y, w, h, enc_collision_value(ENC_R_BARRERA));
    }
    const int ak = s_mission_enc[QUEST_CLAVO].block;
    if (voto_seals(ak)) {                            // the arena: only if the hero is still south of its barrier
        const int line = window_top(block_of_encounter(ak)) + ENC_BLOCK_H - ENC_BARRIER_H;
        if (s_hero_py > line + ENC_BARRIER_H) strip_collision_fill_win(ENC_FLOOR_X, line, ENC_FLOOR_W, ENC_BARRIER_H, enc_collision_value(ENC_R_BARRERA));
    }
    nav_refresh_begin(s_hero_px, s_hero_py);
}

// An enemy that is not an ally has died (on_enemy_death, main.c): any death caused by the hero breaks the Voto, except the arena group's.
void enc_voto_enemy_died(const Enemy *e) {
    if (!voto_vigente() || voto_arena_enemy(e)) return;
    g_voto = VOTO_ROTO;
    pickups_toast("Has roto el Voto", 150);
    pickups_toast_next("Vuelve a la hoguera a jurarlo", 150);
    if (s_room <= 2) voto_reimpose();
}

static uint8_t s_voto_done_t, s_voto_gap;            // "Voto cumplido" waits behind the toasts of the Clavo
static void voto_fulfilled(void) {
    if (g_voto == VOTO_JURADO) { g_voto = VOTO_CUMPLIDO; s_voto_done_t = 30; s_voto_gap = 0; }
    if (room_def()->altar) {                         // the Altar of Nave 3 is lit by the fall
        g_arpg.altars_lo |= (uint8_t)(1u << s_room);
        s_rt[room_altar_block()].altar_touched = 1;
    }
}

static void voto_update(int py) {
    if (s_voto_enter) {
        s_voto_enter = 0;
        if (voto_vigente() && s_room <= 2) pickups_toast("Bajo el Voto: no mates a nadie", 150);
    }
    if (s_seal_cd) s_seal_cd--;
    const int ak = s_mission_enc[QUEST_CLAVO].block;
    if (voto_seals(ak) && !s_seal_cd) {
        const int line = window_top(block_of_encounter(ak)) + ENC_BLOCK_H - ENC_BARRIER_H;
        if (py >= line && py <= line + ENC_BARRIER_H + 28) { pickups_toast("Bartolomé no te recibe", 150); s_seal_cd = 200; }
    }
    if (s_voto_done_t > 1) s_voto_done_t--;
    else if (s_voto_done_t == 1) {
        if (pickups_loot_toast()) s_voto_gap = 0;
        else if (++s_voto_gap >= 3) { pickups_toast("Voto cumplido", 150); s_voto_done_t = 0; s_voto_gap = 0; }
    }
}

// Entrance scene of Bartolome (as don Tomas's): the first time the group is about to wake, his four lines; it wakes when the dialog closes.
static int bart_wake_gate(int k) {
    if (!voto_arena(k) || group_of_block(k) != G_BARTOLOME || s_bart_st == 2) return 1;
    if (s_bart_st == 0) {
        dialog_start("Bartolomé", s_bart_intro, 4);
        s_bart_st = 1;
        return 0;
    }
    if (dialog_active()) return 0;
    s_bart_st = 2;
    return 1;
}

// Scene of Sor Leonor (M5, preliminary version decided 2026-12-01). Acto 1: the first time (ARPG_TIP_LEONOR) the false group is held asleep while the nuns
// pray aloud with the dialog box (LS_NUNS), then it wakes and the hero fights it (LS_FIGHT). When it falls (leo_group_fell, called by quest_pick: the Denuncia is
// already in his hands) comes Acto 2: the screen goes black (~1/6 s), in the dark a husk kneels where the middle nun stood and Leonor appears behind it, the
// light comes back slowly (~1/3 s) and Leonor speaks. Acto 3: she looks up, beats twice and arches into her spider form (CHAR_SMONJA_ARANA_TRANS, enemy_ai.c)
// and the escape begins (huida_begin). Once seen, a retry goes straight from the fall of the group to the look and the bridge (no dialog, no blackout).
// The hero never moves meanwhile (the game is frozen).
static const char *const s_leo_nuns[3] = { "Señor, que esta noche no me llame a mí.", "Que llame a otra. A otra, Señor.", "Leonor le dijo que no. Mira cómo acabó." };
static const char *const s_leo_speech[4] = { "Rezabais para que eligiera a otra.", "Me eligió a mí. Y le dije que no.", "Dijeron que tenía el demonio dentro.", "Ahora el demonio soy yo. No me arrodillo." };
enum { LS_IDLE = 0, LS_NUNS, LS_OUT, LS_BLACK, LS_IN, LS_LEO, LS_DONE, LS_LOOK, LS_FIGHT };   // LS_LOOK: after her last line, before the bridge (frozen); LS_FIGHT: the false group fights
#define LEO_OUT_FRAMES 10
#define LEO_BLACK_FRAMES 60
#define LEO_SWAP_FRAME 20         // in the black: the husk and Leonor appear, the bell tolls
#define LEO_IN_FRAMES 20
#define LEO_LOOK_FRAMES 64        // pause that takes the eyes up: arrow blinks 3 times below, camera slides to her, she beats twice
#define LEO_BLINK_FRAMES 20       // arrow period (12 lit, 8 dark)
#define LEO_BEAT1 24              // her two beats (14 frames each: it brightens and goes back), once the camera has mostly arrived
#define LEO_BEAT2 46
#define LEO_BEAT_FRAMES 14
static uint8_t s_leo_st;
static int s_leo_t;
static int s_leo_fade = -1;
volatile uint8_t g_leo_dbg[8];    // scenario mailbox: 0 scene state, 1 husk slot+1, 2 Leonor slot+1, 3 scene frames, 4 her char_id, 5 her frame, 6 her state

static void leo_reset(void) {
    s_leo_st = LS_IDLE;
    s_leo_t = 0;
    s_leo_fade = -1;
    s_leo_slot = -1;
    memset((void *)g_leo_dbg, 0, sizeof(g_leo_dbg));
    if (dialog_active()) dialog_cancel();
    s_huida_placed = 0;                                   // a new room: the witnesses of the escape are placed again and Leonor comes in by the door after her delay
    s_huida_leo_t = s_huida ? ARPG_HUIDA_LEO_DELAY : -1;
    g_huida_dbg.placed = 0;
}

// Wake gate of the gallery group: 1 = go ahead, 0 = hold it (the rezo is about to begin or is on).
static int leo_wake_gate(void) {
    if (!leo_room()) return 1;
    if (s_leo_st == LS_IDLE) {
        if (leo_seen()) return 1;
        dialog_start("Monja de cera", s_leo_nuns, 3);
        s_leo_st = LS_NUNS;
        return 0;
    }
    return s_leo_st != LS_NUNS;
}

static int pool_free_slot(void) {
    for (int s = 0; s < s_pool_n; s++) if (!s_pool[s].active) return s;
    return -1;
}
// The middle nun's post and the spot behind it where Leonor stands (window px).
static void leo_posts(int *nx, int *ny, int *lx, int *ly) {
    const int top = window_top(block_of_encounter(room_def()->special_block));
    *nx = ENC_FLOOR_X + s_leo_nun_post[LEO_MID_NUN][0];
    *ny = top + s_leo_nun_post[LEO_MID_NUN][1];
    *lx = *nx;
    *ly = *ny - LEO_BEHIND_PX;
}
// Leonor's statue (inert, on her feet, facing the hero). Returns her slot or -1.
static int leo_spawn_statue(int lx, int ly) {
    if (!s_pool) return -1;
    const int slot = pool_free_slot();
    if (slot < 0) return -1;
    int fx = lx, fy = ly;
    for (int t = 0; t < 4; t++) {
        const int tx = lx + (t == 1 ? 10 : t == 2 ? -10 : 0), ty = ly + (t == 3 ? 8 : 0);
        if (position_is_free(TO_FIXED(tx), TO_FIXED(ty))) { fx = tx; fy = ty; break; }
    }
    RoomKind kind = s_room_kinds[RK_MONJA];
    kind.guard = 0;
    place_room_enemy(&s_pool[slot], &kind, fx, fy, 0, ENEMY_PACK_LEONOR, 100, 0);
    leo_make_statue(&s_pool[slot]);
    s_pool[slot].dir = enemy_dir_from_vector(TO_FIXED(s_hero_px - fx), TO_FIXED(s_hero_py - fy));
    s_leo_slot = slot;
    return slot;
}

// In the dark: a husk kneels at the middle nun's post and Leonor stands behind it, facing the hero.
static void leo_swap(void) {
    if (!s_pool) return;
    const int k = room_def()->special_block;
    int nx, ny, lx, ly;
    leo_posts(&nx, &ny, &lx, &ly);
    const int a = pool_free_slot();
    if (a >= 0) {
        RoomKind nun = s_room_kinds[RK_EXVOTO_PRAY];
        place_room_enemy(&s_pool[a], &nun, nx, ny, LEO_MID_NUN, k, 100, 0);
        leo_make_shell(&s_pool[a]);
        g_leo_dbg[1] = (uint8_t)(a + 1);                 // pool slots (+1) of the husk and of Leonor, for the scenarios
    }
    const int slot = leo_spawn_statue(lx, ly);
    if (slot >= 0) g_leo_dbg[2] = (uint8_t)(slot + 1);
    arpg_tip_take(ARPG_TIP_LEONOR);                      // seen: from now on the husk and Leonor are simply there
}

// The false group fell and the Denuncia is in the hero's hands (quest_pick -> mission_encounter_fell): Acto 2, or only her bridge when she was seen already.
static void leo_group_fell(void) {
    if (!leo_room()) return;
    s_leo_t = 0;
    if (!leo_seen()) { s_leo_st = LS_OUT; return; }
    if (s_leo_slot < 0 || !s_pool || !s_pool[s_leo_slot].active) {      // never placed (the hero was not near yet): she stands behind the husk now
        int nx, ny, lx, ly;
        leo_posts(&nx, &ny, &lx, &ly);
        leo_spawn_statue(lx, ly);
    }
    s_leo_st = LS_LOOK;
}

// The bridge begins and the escape with it: Leonor wakes into her spider; the hero has the control back and the clock starts now (wherever he and she are).
static void huida_begin(void) {
    s_huida = 1;
    s_huida_started = 1;
    s_huida_placed = 0;                                   // the witnesses of the gallery go in with the next enc_update
    s_huida_leo_t = -1;                                   // Leonor is in the room already
    g_huida_dbg.clock = ARPG_HUIDA_FRAMES;
    if (s_leo_slot >= 0 && s_pool && s_pool[s_leo_slot].active) {
        Enemy *e = &s_pool[s_leo_slot];
        e->hp = e->max_hp;
        e->home_flags = 0;
        e->pack = ENEMY_PACK_LEONOR;
        e->state = ENEMY_STATE_CHASE;
        e->state_timer = 0;
        e->kneel = 0;
        e->suspend_timer = 0;
        e->char_id = CHAR_SMONJA_ARANA_TRANS;            // enemy_ai.c plays the bridge once and she stays a spider
        e->dir = DIR_SOUTH;
        e->frame = 0;
        e->anim_timer = 0;
    }
}

void enc_scene_tick(void) {
    if (s_leo_slot >= 0 && s_pool) {                       // scenario mailbox: Leonor's clip and state, wherever she sits in the pool
        g_leo_dbg[4] = (uint8_t)s_pool[s_leo_slot].char_id;
        g_leo_dbg[5] = (uint8_t)s_pool[s_leo_slot].frame;
        g_leo_dbg[6] = (uint8_t)s_pool[s_leo_slot].state;
    }
    if (s_leo_st == LS_IDLE || s_leo_st == LS_DONE) return;
    g_leo_dbg[0] = s_leo_st;
    if (s_leo_st == LS_FIGHT) return;
    if (g_leo_dbg[3] < 255) g_leo_dbg[3]++;
    switch (s_leo_st) {
    case LS_NUNS:
        if (dialog_active()) break;
        s_leo_st = LS_FIGHT;                              // the rezo is over: the group wakes (leo_wake_gate)
        break;
    case LS_OUT:
        s_leo_t++;
        s_leo_fade = s_leo_t * 16 / LEO_OUT_FRAMES;
        if (s_leo_t >= LEO_OUT_FRAMES) {
            s_leo_fade = 16;
            s_leo_st = LS_BLACK;
            s_leo_t = 0;
            sfx_play(SND_REMATE_CERA, -1);               // the wax creaks and breaks
        }
        break;
    case LS_BLACK:
        s_leo_t++;
        if (s_leo_t == LEO_SWAP_FRAME) {
            leo_swap();
            sfx_play(SND_CFX_BELL_LOW, -1);
        }
        if (s_leo_t >= LEO_BLACK_FRAMES) { s_leo_st = LS_IN; s_leo_t = 0; }
        break;
    case LS_IN:
        s_leo_t++;
        s_leo_fade = 16 - s_leo_t * 16 / LEO_IN_FRAMES;
        if (s_leo_t >= LEO_IN_FRAMES) {
            s_leo_fade = 0;
            dialog_start("Sor Leonor", s_leo_speech, 4);
            s_leo_st = LS_LEO;
        }
        break;
    case LS_LEO:
        if (dialog_active()) break;
        s_leo_fade = -1;
        s_leo_st = LS_LOOK;                               // the box closes; the eyes go up before she arches
        s_leo_t = 0;
        break;
    case LS_LOOK:
        s_leo_t++;
        if (s_leo_t >= LEO_LOOK_FRAMES) {
            s_leo_st = LS_DONE;
            g_leo_dbg[0] = LS_DONE;
            huida_begin();                                // she arches into her spider and the escape is on
        }
        break;
    default: break;
    }
}
int enc_scene_busy(void) { return s_leo_st == LS_OUT || s_leo_st == LS_BLACK || s_leo_st == LS_IN || s_leo_st == LS_LOOK; }
int enc_scene_arrow(void) { return s_leo_st == LS_LOOK && (s_leo_t % LEO_BLINK_FRAMES) < 12; }
int enc_scene_focus(int *x, int *y) {
    if (s_leo_st != LS_LOOK || s_leo_slot < 0 || !s_pool) return 0;
    *x = TO_INT(s_pool[s_leo_slot].x);
    *y = TO_INT(s_pool[s_leo_slot].y);
    return 1;
}
int enc_scene_pulse(int slot) {
    if (s_leo_st != LS_LOOK || slot != s_leo_slot) return 0;
    int p = s_leo_t - LEO_BEAT1;
    if (p < 0 || p >= LEO_BEAT_FRAMES) { p = s_leo_t - LEO_BEAT2; if (p < 0 || p >= LEO_BEAT_FRAMES) return 0; }
    return p < LEO_BEAT_FRAMES / 2 ? p : LEO_BEAT_FRAMES - 1 - p;   // triangle 0..6
}
int enc_scene_fade(void) { return s_leo_fade; }

// ---------------------------------------------------------------------------
// Huida de Terror (M5, preliminary version decided 2026-12-01). From the end of Leonor's bridge the hero has ARPG_HUIDA_FRAMES to cross the route
// 14 -> 3 -> 12 -> 2 -> 13 -> 0 -> camp. In those rooms (huida_here) no group lives and no reja de cierre shuts: witnesses (Monjas de cera and Monaguillos standing
// still) are spread along the way from the door of entry to the door of exit and turn into spiders when Sor Leonor passes close to them (at most ARPG_HUIDA_SPIDER_MAX alive).
// Leonor (ENEMY_PACK_LEONOR: invulnerable, her touch kills) comes in through the door the hero used ARPG_HUIDA_LEO_DELAY frames after him. The clock only runs
// in the rooms of the route and while the game is simulated (maps, menus, dialogs and fades pause it). At 0 she reaches him: the hero dies like in any death.
// ---------------------------------------------------------------------------
static const uint8_t s_huida_count[HUIDA_ROUTE_N] = { 6, 8, 8, 10, 8, 4 };   // witnesses of each room of the route

// Door of this room that leads to `dest` (lateral doors only): where the hero lands coming from it / leaves towards it.
static int huida_door_xy(const RoomDef *r, int dest, int *x, int *y) {
    for (int i = 0; i < r->n_doors; i++) {
        const RoomDoor *d = &r->doors[i];
        if (d->dest != dest || d->side == DOOR_UP) continue;
        *x = d->side == DOOR_LEFT ? ENC_FLOOR_X + 20 : ENC_FLOOR_X + ENC_FLOOR_W - 20;
        *y = window_top(block_of_encounter(door_block(r, d))) + door_hole_y(d) + ARPG_ROOM_HOLE_ARRIVE_PX;
        return 1;
    }
    return 0;
}

// The way of the hero through the room of the route idx: from where he lands to the door (or the foot, towards the camp) he leaves by.
static void huida_path(const RoomDef *r, int idx, int *sx, int *sy, int *ex, int *ey) {
    const int cx = ENC_FLOOR_X + ENC_FLOOR_W / 2;
    const int foot = window_top(block_of_encounter(0)) + ENC_BLOCK_H;
    const int prev = idx > 0 ? s_huida_route[idx - 1] : -1;
    const int next = idx < HUIDA_ROUTE_N - 1 ? s_huida_route[idx + 1] : -1;
    if (prev < 0) {                                   // the gallery: the escape begins in the middle of the fight block
        *sx = cx;
        *sy = window_top(block_of_encounter(r->special_block)) + 230;
    } else if (!huida_door_xy(r, prev, sx, sy)) {     // one-way arrivals (Nave 3, Nave 1): the foot of the room
        *sx = cx;
        *sy = foot - ARPG_ROOM_FOOT_OFFSET_PX;
    }
    if (next < 0 || !huida_door_xy(r, next, ex, ey)) {   // towards the camp: the foot of Nave 1
        *ex = cx;
        *ey = foot - 20;
    }
}

// Stands the witnesses of this room along the way (alternating sides, a little off the line so the way stays free).
static void huida_place_witnesses(Enemy *enemies, int max_enemies) {
    static const int8_t nudge[9][2] = { { 0, 0 }, { 14, 0 }, { -14, 0 }, { 0, 12 }, { 0, -12 }, { 28, 0 }, { -28, 0 }, { 0, 24 }, { 0, -24 } };
    const int idx = huida_route_index(s_room);
    if (idx < 0) return;
    int sx, sy, ex, ey;
    huida_path(room_def(), idx, &sx, &sy, &ex, &ey);
    const int n = s_huida_count[idx];
    const int horizontal = (ex > sx ? ex - sx : sx - ex) >= (ey > sy ? ey - sy : sy - ey);
    int placed = 0;
    for (int i = 0; i < n; i++) {
        const uint32_t h = hash32(0x57495431u + (uint32_t)s_room * 977u + (uint32_t)i * 131u);
        const int t = 40 + (i * 200) / n;               // 0..256 along the way, never right at the entrance
        int x = sx + (ex - sx) * t / 256;
        int y = sy + (ey - sy) * t / 256;
        const int side = (i & 1) ? 1 : -1;
        if (horizontal) y += side * (14 + (int)(h % 17u));
        else x += side * (24 + (int)(h % 25u));
        if (x < ENC_FLOOR_X + 16) x = ENC_FLOOR_X + 16;
        if (x > ENC_FLOOR_X + ENC_FLOOR_W - 16) x = ENC_FLOOR_X + ENC_FLOOR_W - 16;
        int slot = -1;
        for (int sl = 0; sl < max_enemies; sl++) if (!enemies[sl].active) { slot = sl; break; }
        if (slot < 0) break;
        for (int t2 = 0; t2 < 9; t2++) {
            const int tx = x + nudge[t2][0], ty = y + nudge[t2][1];
            if (!position_is_free(TO_FIXED(tx), TO_FIXED(ty))) continue;
            place_room_enemy(&enemies[slot], &s_room_kinds[(i & 1) ? RK_MONAGUILLO : RK_EXVOTO], tx, ty, (int)((h >> 8) & 3u), ENEMY_PACK_HUIDA, 100, 0);
            enemies[slot].dir = (int)((h >> 12) % 8u);   // standing, looking at nothing in particular (place_room_enemy leaves it DORMANT)
            placed++;
            break;
        }
    }
    g_huida_dbg.placed = (uint8_t)placed;
}

static Enemy *huida_find_leonor(Enemy *enemies, int max_enemies) {
    for (int i = 0; i < max_enemies; i++)
        if (enemies[i].active && enemies[i].hp > 0 && enemy_is_leonor(&enemies[i])) return &enemies[i];
    return 0;
}

// Leonor comes in through the door the hero used (the spot where he landed), as a spider already.
static Enemy *huida_spawn_leonor(Enemy *enemies, int max_enemies) {
    int slot = -1;
    for (int sl = 0; sl < max_enemies; sl++) if (!enemies[sl].active) { slot = sl; break; }
    if (slot < 0) return 0;
    RoomKind kind = s_room_kinds[RK_MONJA];
    kind.guard = 0;
    place_room_enemy(&enemies[slot], &kind, s_arr_x, s_arr_y, 0, ENEMY_PACK_LEONOR, 100, 0);
    Enemy *e = &enemies[slot];
    e->state = ENEMY_STATE_CHASE;
    e->char_id = enemy_type_char_id(ENEMY_TYPE_MONJA);   // the spider walk
    e->frame = 0;
    e->anim_timer = 0;
    e->dir = enemy_dir_from_vector(TO_FIXED(s_hero_px - s_arr_x), TO_FIXED(s_hero_py - s_arr_y));
    return e;
}

// The clock: one tick per simulated frame (enc_update does not run in menus, maps or fades). At 0 she reaches him: a death like any other (the camp,
// the Denuncia lost), forced every frame until it happens (a finisher in progress cannot hold it off).
static void huida_clock(void) {
    if (!s_huida_started) return;
    if (g_huida_dbg.clock > 0) g_huida_dbg.clock--;
    if (g_huida_dbg.clock == 0) player_force_death(&g_player_state);
}

static void huida_update(Enemy *enemies, int max_enemies, int px, int py) {
    g_possess_always = 0;
    g_huida_dbg.on = s_huida;
    g_huida_dbg.started = s_huida_started;
    if (!huida_here()) { g_huida_dbg.leo = 0; huida_clock(); return; }   // outside the route (it should not happen): the clock does not wait
    g_possess_always = 1;                                  // every awake Exvoto / Monaguillo of the route is a spider and stays one
    if (!s_huida_placed) {
        s_huida_placed = 1;
        huida_place_witnesses(enemies, max_enemies);
    }
    Enemy *leo = huida_find_leonor(enemies, max_enemies);
    if (!leo && s_huida_leo_t > 0 && --s_huida_leo_t == 0) {
        leo = huida_spawn_leonor(enemies, max_enemies);
        if (!leo) s_huida_leo_t = 1;                       // no free slot this frame: again on the next
    }
    g_huida_dbg.leo = leo ? (uint8_t)(leo - enemies + 1) : 0;

    // Witnesses -> spiders: Leonor close to one, or a hit on it. The ninth recycles the spider farthest from the hero (if it is far enough).
    int spiders = 0, witnesses = 0;
    for (int i = 0; i < max_enemies; i++) {
        const Enemy *e = &enemies[i];
        if (!e->active || e->pack != ENEMY_PACK_HUIDA || e->hp <= 0) continue;
        if (e->state == ENEMY_STATE_DORMANT) witnesses++; else spiders++;
    }
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active || e->pack != ENEMY_PACK_HUIDA || e->hp <= 0 || e->state != ENEMY_STATE_DORMANT) continue;
        int turn = e->hp < e->max_hp;
        if (!turn && leo && leo->state != ENEMY_STATE_SUSPENDED) {
            const int dx = TO_INT(e->x - leo->x), dy = TO_INT(e->y - leo->y);
            turn = dx * dx + GROUND_DY2(dy) <= ARPG_HUIDA_WITNESS_R * ARPG_HUIDA_WITNESS_R;
        }
        if (!turn) continue;
        if (spiders >= ARPG_HUIDA_SPIDER_MAX) {
            int far_i = -1, far_d = -1;
            for (int j = 0; j < max_enemies; j++) {
                const Enemy *o = &enemies[j];
                if (!o->active || o->pack != ENEMY_PACK_HUIDA || o->hp <= 0 || o->state == ENEMY_STATE_DORMANT || o->state == ENEMY_STATE_REMATE) continue;   // never the one the hero is finishing
                const int ox = px - TO_INT(o->x), oy = py - TO_INT(o->y);
                const int d = ox * ox + GROUND_DY2(oy);
                if (d > far_d) { far_d = d; far_i = j; }
            }
            if (far_i < 0 || far_d < ARPG_HUIDA_RECYCLE_MIN * ARPG_HUIDA_RECYCLE_MIN) continue;   // all of them on top of him: the new one waits its turn
            enemies[far_i].active = 0;
            spiders--;
            if (g_huida_dbg.recycled < 255) g_huida_dbg.recycled++;
        }
        enemy_huida_spiderize(e);
        spiders++;
        witnesses--;
        if (g_huida_dbg.turned < 255) g_huida_dbg.turned++;
    }
    g_huida_dbg.spiders = (uint8_t)spiders;
    g_huida_dbg.witnesses = (uint8_t)witnesses;
    if (spiders > g_huida_dbg.peak) g_huida_dbg.peak = (uint8_t)spiders;

    huida_clock();
}

void enc_huida_cancel(void) {
    s_huida = 0;
    s_huida_started = 0;
    s_huida_leo_t = -1;
    g_possess_always = 0;
    g_huida_dbg.on = 0;
    g_huida_dbg.started = 0;
}

int enc_huida_clock_sec(void) {
    if (!s_huida || !s_huida_started) return -1;
    return (int)((g_huida_dbg.clock + 59u) / 60u);
}

static void boss_spawn_escort(EnemyType type, int floor_x) {
    if (!s_pool) return;
    const uint8_t t = type == ENEMY_TYPE_SHOOTER ? ENC_E_OJO : type == ENEMY_TYPE_CHARGER ? ENC_E_CIRENEO :
                      type == ENEMY_TYPE_MONJA ? ENC_E_MONJA : ENC_E_EXVOTO;
    // Walk-in from the top for the Abanderado's escort; the Campanero's Ojo and Monja come back at their posts.
    int y = 16;
    if (boss_def_of(boss_number(s_active_boss_k))->enemy_type == ENEMY_TYPE_CAMPANERO)
        y = type == ENEMY_TYPE_SHOOTER ? CAMP_OJO_Y : type == ENEMY_TYPE_MONJA ? CAMP_MONJA_Y : 16;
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
    // The block-edge barrier overlaps the rows of the exit rejas (the back one sits 2..10 px under the top line): put back every one still down.
    for (int s = 0; s < CL_SLOTS; s++) {
        int blk, x, y, w, h;
        if (!((s_cl_mask >> s) & 1) || !cl_rect(s, &blk, &x, &y, &w, &h) || blk != k) continue;
        strip_collision_fill_win(x, top + y, w, h, enc_collision_value(ENC_R_BARRERA));
    }
    if (!s_gate_open && room_def()->gate && !gate_inner(room_def()->gate) && k == room_def()->blocks - 1)
        strip_collision_fill_win(ENC_FLOOR_X, top + gate_local_y() - ENC_BARRIER_H / 2, ENC_FLOOR_W, ENC_BARRIER_H, enc_collision_value(ENC_R_BARRERA));
    nav_refresh_begin(px, py);          // the walkable grid knew the barrier as a wall
}

static void apply_debug(void) {
    if (g_enc_debug.god) g_player_state.god_mode = 1;
    g_enc_debug.start_dones = 0;      // there are no Dones in the dungeon: the debug request is dropped
}

// No relicarios and no Altar: the floors are room after room, nothing to hit besides the enemies.
static int boss_relic_pos(int k, int *x, int *y) { (void)k; (void)x; (void)y; return 0; }
static int altar_pos(int *x, int *y) { (void)x; (void)y; return 0; }

// v3 tier capture (evidence only): place one Bebé, one Párroco and one praying Monja around the hero, all awake
// and already wounded, in the current room so the Monja's green heals show on them. Clears the request.
static void tier_debug_spawn(Enemy *enemies, int max_enemies, int px, int py) {
    static const EnemyType types[3] = { ENEMY_TYPE_BEBE, ENEMY_TYPE_PARROCO, ENEMY_TYPE_MONJA };
    if (g_tier_debug.spawn == 2) {     // bodyguard scene: a Monja 100 px north (200 ground px) and a Monaguillo 50 px west of the line, so he must run to the line
        for (int t = 0; t < 2; t++) {
            int slot = -1;
            for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) { slot = s; break; }
            if (slot < 0) break;
            g_enemy_ally[slot] = 0;
            Enemy *e = &enemies[slot];
            const EnemyType ty = t ? ENEMY_TYPE_MONJA : ENEMY_TYPE_MONAGUILLO;
            memset(e, 0, sizeof(*e));
            e->x = TO_FIXED(px + (t ? 0 : -50));
            e->y = TO_FIXED(py - (t ? 100 : 80));
            e->active = 1;
            e->type = ty;
            e->pack = stage_at_py(py);
            e->char_id = enemy_type_char_id(ty);
            e->max_hp = g_enemy_tuning[ty].max_hp;
            e->hp = e->max_hp;
            e->strafe_dir = 1;
            if (t) {
                e->state = ENEMY_STATE_PRAY;
                e->char_id = CHAR_EXVOTO_PRAY_STAND;
                *enemy_home_x(e) = TO_INT(e->x);
                *enemy_home_y(e) = TO_INT(e->y);
                e->home_flags = ENEMY_HOME_SET | ENEMY_HOME_GUARD;
            } else {
                e->state = ENEMY_INITIAL_STATE(ty);
            }
        }
        g_tier_debug.spawn = 0;
        return;
    }
    // Tight formation: the two fighters stay within the Monja's ARPG_MONJA_PRAY_RADIUS (48 ground px) so her
    // heals land, and she stands a little above the hero (just out of her own brawl range).
    static const int offs[3][2] = { { 16, -14 }, { -16, -16 }, { 0, -30 } };
    int made = 0;
    for (int t = 0; t < 3; t++) {
        int slot = -1;
        for (int s = 0; s < max_enemies; s++) if (!enemies[s].active) { slot = s; break; }
        if (slot < 0) break;
        Enemy *e = &enemies[slot];
        memset(e, 0, sizeof(*e));
        e->x = TO_FIXED(px + offs[t][0]);
        e->y = TO_FIXED(py + offs[t][1]);
        e->active = 1;
        e->type = types[t];
        e->pack = stage_at_py(py);
        e->char_id = enemy_type_char_id(types[t]);
        e->max_hp = g_enemy_tuning[types[t]].max_hp;
        e->hp = e->max_hp / 2;                       // wounded so the Monja has someone to heal
        if (e->hp < 1) e->hp = 1;
        e->dir = 0;
        e->strafe_dir = 1;
        if (types[t] == ENEMY_TYPE_MONJA) {
            e->state = ENEMY_STATE_PRAY;
            e->char_id = CHAR_EXVOTO_PRAY_STAND;
            *enemy_home_x(e) = TO_INT(e->x);
            *enemy_home_y(e) = TO_INT(e->y);
            e->home_flags = ENEMY_HOME_SET | ENEMY_HOME_GUARD;
        } else {
            e->state = ENEMY_INITIAL_STATE(types[t]);
        }
        made++;
    }
    (void)made;
    g_tier_debug.spawn = 0;
}

void enc_update(Enemy *enemies, int max_enemies, int px, int py) {
    volatile EncStats *st = &g_enc_stats;
    if (s_save_delay > 0 && --s_save_delay == 0) arpg_progress_save_quiet();
    apply_debug();
    if (g_tier_debug.spawn) tier_debug_spawn(enemies, max_enemies, px, py);
#if RELIC_SHOWCASE
    {
        static int s_showcase_done = 0;
        if (!s_showcase_done) { g_relic_drop_debug = 1; s_showcase_done = 1; }
        if (keysDown() & KEY_SELECT) g_relic_drop_debug = 1;
    }
#endif
    if (g_relic_drop_debug) {   // buzon de escenarios: 5 reliquias/tomos en fila sobre el heroe, y una reliquia epica de Levantar
        static const uint8_t kind[5] = {ARPG_ITEM_RELIC, ARPG_ITEM_RELIC, ARPG_ITEM_RELIC, ARPG_ITEM_RELIC, ARPG_ITEM_TOME};
        static const uint8_t sch[5] = {ARPG_SCHOOL_PECHO, ARPG_SCHOOL_RAYO, ARPG_SCHOOL_EJECUCION, ARPG_SCHOOL_GLIFO, ARPG_SCHOOL_GLIFO};
        static const uint8_t rar[5] = {ARPG_RAR_COMMON, ARPG_RAR_RARE, ARPG_RAR_EPIC, ARPG_RAR_LEGENDARY, ARPG_RAR_RARE};
        uint32_t rng = 7u;
        for (int i = 0; i < 5; i++) {
            ArpgInvItem it;
            arpg_relic_roll(&it, 1, rar[i], &rng);
            it.kind = kind[i];
            it.school = sch[i];
            it.rarity = rar[i];
            pickups_spawn_relic(TO_FIXED(px - 68 + i * 34), TO_FIXED(py - 30), &it);
        }
        {
            ArpgInvItem lv;
            arpg_relic_roll_school(&lv, ARPG_SCHOOL_LEVANTAR, 1, ARPG_RAR_EPIC, &rng);
            pickups_spawn_relic(TO_FIXED(px - 68 + 5 * 34), TO_FIXED(py - 30), &lv);
        }
        g_relic_drop_debug = 0;
    }
    if (g_player_state.is_dead) {
        if (s_huida) enc_huida_cancel();                // the Denuncia is lost with the death (arpg_campaign_on_death) and the escape is over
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
            if (e->active && e->hp > 0 && (e->type == ENEMY_TYPE_ABANDERADO || e->type == ENEMY_TYPE_CAMPANERO)) {
                enemy_hit(e, g_enc_debug.boss_damage, 0, 0);
                g_enc_debug.boss_damage = 0;
                break;
            }
        }
    }

    // Rooms (salas ARPG): the hero's room, not the cleared count, decides what lives. The group of a
    // room is placed when he gets close, wakes when he steps in, and enemies left two rooms below are
    // recycled so the 24-slot pool always serves the fight around him. No gate blocks the way up.
    const RoomDef *room = room_def();
    const int nblocks = room->blocks;
    int hero_k = stage_at_py(py);
    if (hero_k < 0) hero_k = 0;
    if (hero_k >= nblocks) hero_k = nblocks - 1;
    const int cur = hero_k;
    const int pocket_prev = s_pocket_prev;           // the block the hero stood in the frame before (-1 on the first frame of a visit)
    s_pocket_prev = hero_k;
    int alive_cur = 0;
    int lo = hero_k - 1; if (lo < 0) lo = 0;
    int hi = hero_k + 2; if (hi > nblocks) hi = nblocks;

    // Recycle enemies far below the hero (rooms already behind him). Only that member goes: the rest of its group
    // keeps its own life, and its post is placed again (a fresh one) if the hero comes back to it.
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active) { if (i < (int)sizeof(s_slot_member)) s_slot_member[i] = 0xFF; continue; }
        if (e->hp <= 0) continue;
        if (TO_INT(e->y) <= py + ARPG_ROOM_DESPAWN_BEHIND_PX || ans_room()) continue;   // la Misa: Anselmo, his faroles and escorts stay
        if (i < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[i]) continue;   // a raised ally follows the hero and expires by its own timer (DESIGN.md 18)
        if (enemy_is_leonor(e)) continue;                            // Sor Leonor is never recycled: she is the one chasing him
        if (e->pack == ENEMY_PACK_HUIDA) continue;                   // witnesses and spiders of the escape stay (the huida places them once per room and nothing would put them back)
        int pk = e->pack;
        e->active = 0;
        if (pk >= 0 && pk < nblocks && !is_boss_stage(pk) && !s_rt[pk].cleared) {
            if (i < (int)sizeof(s_slot_member) && s_slot_member[i] != 0xFF) s_member_mask[pk] &= (uint16_t)~(1u << s_slot_member[i]);
        } else if (pk >= XG_PACK0 && pk < XG_PACK0 + ENC_STAGES) {          // a body of an extra group: its post is placed again if the hero comes back
            if (i < (int)sizeof(s_slot_member) && s_slot_member[i] != 0xFF) s_xg_mask[pk - XG_PACK0] &= (uint8_t)~(1u << s_slot_member[i]);
        }
        if (i < (int)sizeof(s_slot_member)) s_slot_member[i] = 0xFF;
    }

    huida_update(enemies, max_enemies, px, py);      // the Huida de Terror: witnesses, Leonor's entrance, spiders, clock

    // Place the groups ahead (asleep). spawn_room_group respects the pool cap: with no slots the room
    // stays unspawned and retries on a later frame.
    for (int k = lo; k < hi; k++) {
        EncRuntime *rt = &s_rt[k];
#if ARPG_BOXEO || ARPG_EXVOTO_TEST || ARPG_REMATE_TEST || ARPG_OJO_TEST
        continue;               // boxeo: no room ever populates; the only enemy is the dummy of boxeo.c
#endif
#if MINIROM
        if (minirom_skip_population()) continue;    // mini ROM: "pruebas" or an explicit list (minirom.c places it)
#endif
#if SOUND_TEST
        if (sound_test_rooms_empty()) continue;     // prueba-sonidos: a scene (1..7) owns the enemies; scene 0 is the normal map
#endif
        if (is_boss_stage(k) ? rt->spawned : rt->cleared) continue;
        if (ans_room() && k == room->special_block) continue;      // Padre Anselmo places his own (ans_update)
        const int top = window_top(block_of_encounter(k));
        const int bottom = top + ENC_BLOCK_H;
        if (is_boss_stage(k)) {
            if (bottom < py - ARPG_ROOM_DESPAWN_BEHIND_PX) continue;      // far below: wait
            if (py > bottom + ARPG_ROOM_SPAWN_AHEAD_PX) continue;         // not close yet
        } else if (bottom < py - ARPG_ROOM_SPAWN_NEAR_PX || top > py + ARPG_ROOM_SPAWN_NEAR_PX) {
            continue;                                                     // no post of this block is near the hero
        }
        if (is_boss_stage(k)) {
            rt->spawned = 1;
            s_active_boss_k = k;
            boss_reset(boss_def_of(boss_number(k)), k);
            g_abanderado_max_mona = boss_mona_cap(boss_number(k));
#if ENC_START_CAMPANERO
            spawn_group(enemies, max_enemies, s_campanero_enemies,
                        (int)(sizeof(s_campanero_enemies) / sizeof(s_campanero_enemies[0])), 0, top, -1, k, 0);
#else
            spawn_group(enemies, max_enemies, s_boss_enemies,
                        (int)(sizeof(s_boss_enemies) / sizeof(s_boss_enemies[0])), 0, top, -1, k, 0);
#endif
        } else if (poster_pop(k) ? poster_pop(k)->n_members == 0 : group_of_block(k) < 0) {
            rt->spawned = rt->awake = rt->cleared = 1;     // a walk-in block: nothing to wake, nothing to remember
        } else if (s_member_mask[k] == s_member_full[k] && rt->spawned) {
            continue;                                      // every member of the group is already out
        } else {
            // Members come out as the hero gets close to their post (spawn_room_group). Those that join a room already awake
            // wake at once; the pool cap of 24 waits for the group behind to be recycled.
            if (spawn_room_group(enemies, max_enemies, k, py) > 0) {
                if (!rt->spawned) rt->awake = 0;
                rt->spawned = 1;
                if (rt->awake) wake_owner(enemies, max_enemies, k);
            }
        }
    }

    xg_place(enemies, max_enemies, lo, hi, py);
    rest_update(enemies, max_enemies, px, py);
    if (ans_room()) ans_update(enemies, max_enemies, room->special_block, px, py);
    // Wake the room the hero steps into, with at most ARPG_ROOM_MAX_AWAKE groups around him.
    for (int k = lo; k < hi; k++) {
        EncRuntime *rt = &s_rt[k];
        if (!rt->spawned || rt->awake) continue;
        const int top = window_top(block_of_encounter(k));
        const int bottom = top + ENC_BLOCK_H;
        int hurt;
        (void)alive_of(enemies, max_enemies, k, &hurt);
        if (block_is_pocket(k)) {
            // A secret pocket sleeps until the hero steps into its block (coming from another one: arriving inside it, as at the high altar, does not count) or a member is hit.
            if (!hurt && !((s_rest_wake_mask >> k) & 1) && !(hero_k == k && pocket_prev >= 0 && pocket_prev != k)) continue;
        } else if (s_rest_group_mask & (1u << k)) {
            if (!(s_rest_wake_mask & (1u << k))) continue;           // a resting group wakes by radius or hit, not by the room margin
        } else if (is_boss_stage(k)) {
            if (py >= bottom - ENC_BOSS_WAKE_MARGIN && !hurt) continue;   // the boss room closes behind the hero: only once he is inside
        } else if (!(s_near_mask & (1u << k)) && !hurt) continue;        // a group wakes when the hero is within ENC_WAKE_PX of any member
        if (k != hero_k) {
            int awake = 0;
            for (int j = lo; j < hi; j++) if (s_rt[j].awake && !s_rt[j].cleared) awake++;
            if (awake >= ARPG_ROOM_MAX_AWAKE) continue;               // this group waits its turn
        }
        if (k == room->special_block && !leo_wake_gate()) continue;   // the entrance scene of Sor Leonor holds the group asleep
        if (!tomas_wake_gate()) continue;                          // the entrance scene of don Tomas holds the group asleep
        if (!bart_wake_gate(k)) continue;                          // the entrance scene of Bartolome holds his group asleep
        // Behind the bars of the Enfermeria: asleep until they rise, but only while the bars stand between the group (north of them) and the hero
        // (coming back from the Osario he lands north of the bars, beside the group, and it must wake).
        if (room->gate == GATE_HOSPITAL && !s_gate_open && k == gate_block() &&
            py > window_top(block_of_encounter(gate_block())) + gate_local_y()) continue;
        rt->awake = 1;
        if (s_room + 1 > g_arpg.deepest) g_arpg.deepest = (uint16_t)(s_room + 1);   // progress: the highest room reached
        wake_owner(enemies, max_enemies, k);
        if (st->woken < k + 1) st->woken = (uint8_t)(k + 1);
        if (is_boss_stage(k)) boss_begin(enemies, max_enemies);           // close the room, intro
        if (k == cur) st->wake_frames = 0;
    }

    xg_wake(enemies, max_enemies, lo, hi);

    for (int k = lo; k < hi; k++) {
        EncRuntime *rt = &s_rt[k];
        if (!rt->spawned) continue;
        const int is_boss = is_boss_stage(k);
        int hurt;
        if (rt->awake && room->type == RT_PARROQUIA) tomas_update(enemies, max_enemies, k);
        int alive = alive_of(enemies, max_enemies, k, &hurt);
        if (rt->awake) {
            if (k == cur && st->wake_frames < 0xFFFF) st->wake_frames++;
            if (is_boss) {
                // The escort and the Monaguillos do not keep the fight alive: it ends when the Abanderado falls.
                if (!boss_combat_update(enemies, max_enemies)) {
                    for (int i = 0; i < max_enemies; i++)
                        if (enemies[i].active && enemies[i].hp > 0 && enemies[i].pack == k) enemy_hit(&enemies[i], 9999, 0, 0);
                    alive = 0;
                }
            }
            if (alive == 0 && (is_boss || (hurt == 0 && (uint16_t)(s_member_mask[k] | leo_virtual_members(k)) == s_member_full[k]))) {
                if (!rt->cleared) {
                    rt->cleared = 1;
                    const int first_time = !((g_arpg.boss_ever >> s_room) & 1);   // read before block_mark_dead sets it
                    block_mark_dead(k);                   // stays dead until the hero sleeps
                    clear_rewards(room, k, first_time, px, py);
                    if (k < ENC_COUNT) {
                        st->clear_frames[k] = st->wake_frames;
                        st->hp_end[k] = HP_U8(g_player_state.hp);
                        st->dones_at[k] = st->dones;
                    }
                    if (st->cleared < k + 1) st->cleared = (uint8_t)(k + 1);
                    rt->verja_opening = 1;
                    if (s_cl_mask) cl_check_open();              // the gates of the room rise with the last group
                    else sfx_play(SND_DOOR_OPEN, -1);
                    if (is_boss) {
                        st->boss_frames = st->wake_frames;
                        boss_victory();
                    }
                }
            }
        }
        alive_cur += alive;
    }

    // Room crossings: the upper door (top line of the last block, centred) or a lateral opening asks main.c for a fade;
    // the destination room is the one the door leads to (the ficha in s_rooms).
    if (s_exit_room < 0) {
        for (int i = 0; i < room->n_doors; i++) {
            const RoomDoor *d = &room->doors[i];
            const int top = window_top(block_of_encounter(door_block(room, d)));
            int hit;
            if (d->side == DOOR_UP) {
                const int cx = room_center_x();
                const int ax = px > cx ? px - cx : cx - px;
                hit = py < top + ARPG_ROOM_DOOR_TRIGGER_PX && py > top - 4 && ax <= ARPG_ROOM_DOOR_HALF_W_PX;
            } else {
                // The only way the hero's ground point leaves the floor is through an open hole.
                const int y0 = top + door_hole_y(d);
                hit = py >= y0 + 8 && py <= y0 + ARPG_ROOM_HOLE_H_PX - 8 &&
                      (d->side == DOOR_LEFT ? px < ENC_FLOOR_X - 4 : px > ENC_FLOOR_X + ENC_FLOOR_W + 4);
            }
            if (hit && room->locked_door == i + 1 && !s_gate_open) hit = 0;   // the one-way shortcut behind the reja
            if (hit && ((s_cl_mask >> cl_slot_of_door(room, i)) & 1)) hit = 0;   // shut by the reja de cierre
            if (hit && d->side == DOOR_UP && room->gate && !gate_inner(room->gate) && !s_gate_open) hit = 0;   // the reja of the key stands in the threshold, closer than the trigger line
            if (hit) { s_exit_room = d->dest; break; }
        }
    }

    // Nave 1 opens onto the camp at its foot: walking past the bottom edge of its first block leaves the cathedral on foot.
    if (room->camp_exit && s_exit_room < 0 && !((s_cl_mask >> CL_FOOT) & 1) &&
        py >= window_top(block_of_encounter(0)) + ENC_BLOCK_H - ENC_CAMP_EXIT_PX) s_exit_room = ARPG_EXIT_TO_CAMP;

    // Walking down: the foot of Naves 2..4 and the Cripta (not while the boss barrier is closed) leads to the room below.
    if (room->down_exit && s_exit_room < 0 && !((s_cl_mask >> CL_FOOT) & 1)) {
        const int line = window_top(block_of_encounter(0)) + ENC_BLOCK_H - ENC_CAMP_EXIT_PX;
        if (py < line - 8) s_down_armed = 1;
        else if (py >= line && s_down_armed && !s_boss_locked) s_exit_room = room->down_exit - 1;
    }

    cl_update(px, py);
    voto_update(py);

    // The reja: rises when the hero carries what it asks for and comes close; without it, a toast on touching it.
    if (room->gate && !s_gate_open) {
        const int gy = window_top(block_of_encounter(gate_block())) + gate_local_y();
        const int ok = gate_satisfied();
        if (s_gate_toast_cd) s_gate_toast_cd--;
        const int shut_by_cl = !gate_inner(room->gate) && ((s_cl_mask >> CL_BACK) & 1);   // the red reja is down in the same threshold
        if (!s_gate_opening && !shut_by_cl && py >= gy - 24 && py <= gy + ENC_GATE_NEAR_PX) {
            if (ok) {
                s_gate_opening = 1;
                sfx_play(SND_DOOR_OPEN, -1);
                if (!((s_gate_told >> room->gate) & 1)) {
                    s_gate_told |= (uint16_t)(1u << room->gate);
                    pickups_toast(gate_opens_msg(), 150);
                    pickups_toast_icons(gate_icons());
                }
            } else if (!s_gate_toast_cd) {
                pickups_toast(gate_hint(), 150);
                s_gate_toast_cd = 240;
            }
        }
        if (s_gate_opening) {
            s_gate_lift = (uint8_t)(s_gate_lift + 2 >= ENC_VERJA_H ? ENC_VERJA_H : s_gate_lift + 2);
            if (s_gate_lift >= ENC_VERJA_H) {
                s_gate_opening = 0;
                s_gate_open = 1;
                if (!((s_cl_mask >> CL_BACK) & 1) || gate_inner(room->gate))
                    strip_collision_fill_win(ENC_FLOOR_X, gy - ENC_BARRIER_H / 2, ENC_FLOOR_W, ENC_BARRIER_H, 0);
                if (room->locked_door && !((s_cl_mask >> (CL_SIDE0 + room->locked_door - 1)) & 1)) {         // the shortcut door opens with the reja
                    const RoomDoor *ld = &room->doors[room->locked_door - 1];
                    const int ly = window_top(block_of_encounter(door_block(room, ld))) + door_hole_y(ld);
                    strip_collision_fill_win(ld->side == DOOR_RIGHT ? ENC_FLOOR_X + ENC_FLOOR_W - ENC_BARRIER_H : ENC_FLOOR_X, ly,
                                             ENC_BARRIER_H, ARPG_ROOM_HOLE_H_PX, 0);
                }
                nav_refresh_begin(px, py);
            }
        }
    }

    // The chest of the room and its altar.
    if (room->chest) {
        const int ck = room_chest_block();
        const int cx = room_center_x(), cy = room_chest_y();
        const int dx = px - cx, dy = py - cy;
        if (!s_rt[ck].chest_open && dx * dx + GROUND_DY2(dy) <= ARPG_ROOM_CHEST_REACH_PX * ARPG_ROOM_CHEST_REACH_PX) {
            s_rt[ck].chest_open = 1;
            g_arpg.chests_open |= (uint16_t)(1u << s_room);     // never refilled
            sfx_play(SND_CHEST_OPEN, cx);
            const fixed fx = TO_FIXED(cx), fy = TO_FIXED(cy);
            arpg_add_xp(ARPG_ROOM_CHEST_XP + room->level);
            pickups_spawn(PICKUP_KIND_HEALTH, fx - TO_FIXED(8), fy);
            pickups_spawn(PICKUP_KIND_MANA, fx + TO_FIXED(8), fy);
            uint32_t chest_rng = (uint32_t)(s_room + 1) * 2654435761u ^ (uint32_t)(px * 73856093 ^ py * 19349663);
            ArpgInvItem chest_relic;
            if (room->prize_mech) arpg_inv_make_fixed_prize(&chest_relic, room->prize_mech - 1);       // fixed prize of the optional rooms
            else arpg_relic_roll(&chest_relic, arpg_loot_level(room->level, 0, &chest_rng), room->prize_min_rar, &chest_rng);   // tabla de cofres, campana sobre el peldaño
            pickups_spawn_relic(fx, fy + TO_FIXED(6), &chest_relic);
            if (room->type == RT_PARROQUIA && !arpg_inv_has_tome(ARPG_SCHOOL_GLIFO)) {   // Capilla del parroco: the Glifo tome
                ArpgInvItem tome;
                arpg_inv_make_tome(&tome, ARPG_SCHOOL_GLIFO);
                pickups_spawn_relic(fx + TO_FIXED(16), fy + TO_FIXED(6), &tome);
            }
        }
    }
    if (room->altar) {
        const int cx = room_altar_x(), cy = room_altar_y();
        const int dx = px - cx, dy = py - cy;
        if (dx * dx + GROUND_DY2(dy) <= ARPG_ROOM_ALTAR_REACH_PX * ARPG_ROOM_ALTAR_REACH_PX) {
            s_rt[room_altar_block()].altar_touched = 1;
            g_arpg.altars_lo |= (1u << s_room);        // bit s_room: the high altar of Nave 4 is the bit 3 (Nave 4 has no altar at its foot)
            if (g_arpg.last_altar != s_room) {          // the next run enters here; saved at once
                g_arpg.last_altar = (uint8_t)s_room;
                arpg_progress_save_quiet();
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
    st->current = (uint8_t)cur;                // the block of the room the hero is in (blocks are not gated by clearing)
    st->corridor_enemies = (uint8_t)s_room;    // and the room itself (0..11)
    if (!is_boss_stage(cur)) {
        st->plant = s_plant[cur];
        st->tier = s_tier[cur];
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
            if (e->type == ENEMY_TYPE_ABANDERADO || e->type == ENEMY_TYPE_CAMPANERO) boss_hp = e->hp;
            else if (e->type == ENEMY_TYPE_MONAGUILLO) mona++;
        }
        st->boss_hp_now = (uint16_t)boss_hp;
        st->blocked_asleep = (uint8_t)blocked;
        st->mona_alive = (uint8_t)(mona > 255 ? 255 : mona);
        if (st->mona_alive > st->mona_alive_max) st->mona_alive_max = st->mona_alive;
        if (boss_hp > 0 && s_rt[s_active_boss_k].awake && st->current == s_active_boss_k && st->wake_frames % 300 == 0 &&
            st->wake_frames / 300 < 16)
            st->boss_hp[st->wake_frames / 300] = (uint16_t)boss_hp;
    }

    st->dbg_relic_x = 0;                       // no relicarios: nothing for the bot to aim at
    st->dbg_relic_y = 0;
    if (s_fx_timer > 0) s_fx_timer--;
}

// ---------------------------------------------------------------------------
// Targets for the ray: none (no relicarios in the dungeon).
// ---------------------------------------------------------------------------

int enc_relic_target(int *x, int *y) { (void)x; (void)y; return 0; }
void enc_relic_hit(int damage) { (void)damage; }

// DESIGN-ROGUELIKE.md 6.13.6: every enemy of an encounter that has not woken takes no damage (the ray goes through it), so the
// corridor cannot hurt the next room before the hero steps in, whatever state the sleeper is in.
int enc_untouchable(const Enemy *e) {
    int k = e->pack;
    // A resting group (crawling, sweeping...) is hittable: the hit wakes it (rest_update), so the ray reaches it from afar.
    if (k >= XG_PACK0 && k < XG_PACK0 + ENC_STAGES) return !((s_xg_awake >> (k - XG_PACK0)) & 1u) && !(s_rest_group_mask & (1u << k));   // extra group
    return k >= 0 && k < ENC_STAGES && s_rt[k].spawned && !s_rt[k].awake && !(s_rest_group_mask & (1u << k));
}

void enc_note_beam_hit(const Enemy *e) {
    if (e->type == ENEMY_TYPE_ABANDERADO || e->type == ENEMY_TYPE_CAMPANERO) {
        if (g_enc_stats.boss_hits < 0xFFFF) g_enc_stats.boss_hits++;
    } else if (e->type == ENEMY_TYPE_MONAGUILLO) {
        if (g_enc_stats.mona_hits < 0xFFFF) g_enc_stats.mona_hits++;
        if (e->hp <= 0 && g_enc_stats.mona_kills < 0xFFFF) g_enc_stats.mona_kills++;
    }
}

void enc_player_hit(void) {
    int cur = g_enc_stats.current;
    if (!is_boss_stage(cur) && cur < ENC_COUNT && g_enc_stats.hits[cur] < 255) g_enc_stats.hits[cur]++;
    if (g_enc_stats.hits_total < 0xFFFF) g_enc_stats.hits_total++;
}

// ---------------------------------------------------------------------------
// Frame bookkeeping of the stats mailbox: clock, result and the capture triggers of the bot scenarios.
// Runs every frame from the main loop, also after victory or death (enc_update stops then).
// ---------------------------------------------------------------------------

#define ENC_CAP_PERIOD 600          // a capture every 600 frames
#define ENC_CAP_WAKE_DELAY 45       // and this long after an encounter wakes
#define ENC_CAP_CLEAR_DELAY 30      // and after one is cleared
#define ENC_ACT_TIMEOUT 40000       // frames after which the act counts as timed out (the base hero needs ~30000 to reach the boss)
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
    st->hp = HP_U8(g_player_state.hp);
    st->max_hp = HP_U8(g_player_state.max_hp);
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

int enc_end_demo_take(void) {
    if (!s_end_demo_pending || boss_state() != BOSS_REST) return 0;
    if (g_player_state.is_dead) { s_end_demo_pending = 0; return 0; }     // died during the victory: it counts as a death (the camp run follows)
    s_end_demo_pending = 0;
    return 1;
}

int enc_current_encounter(void) { return room_def()->level; }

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
    for (int k = 0; k < room_def()->blocks; k++) {
        const int block = block_of_encounter(k);
        const int top = window_top(block);
        if (top + ENC_BLOCK_H <= cam_y || top >= cam_y + SCREEN_H) continue;
        // Every floor has its top barrier painted here (there are no corridors, so the kit draws no rastrillo).
        EncRect rects[ENC_MAX_RECTS];
        int n = enc_block_rects(block, rects, ENC_MAX_RECTS);
        for (int i = 0; i < n; i++) {
            if (rects[i].kind != ENC_R_BARRERA) continue;
            if (rects[i].y == 0) fill_rect(buffer, cam_x, cam_y, &rects[i], top);
        }
    }
    GroundTarget g = { buffer, cam_x, cam_y };
    if (s_fx_timer > 0)
        gfx_ground_ring(&g, s_fx_x, s_fx_y, 26 - s_fx_timer, RGB15(20, 17, 12), 0);
}

static int dynamic_relic_active(int *out_x, int *out_y, int *out_is_altar) {
    static const int boss_k[3] = { 4, 9, 14 };
    for (int b = 0; b < 3; b++) {
        int rx, ry;
        if (boss_relic_pos(boss_k[b], &rx, &ry)) {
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
            // 1 = cast shadow of the lit art: halve what is already on screen (same darkening as apply_shadow_fast).
            if (c == 1) {  // the buffer is empty (0) over the floor: read the floor, like draw_shadow_mask
                const uint16_t under = row[sx] ? row[sx] : world_floor_color_at(wx0 + i, wy);
                row[sx] = (uint16_t)(((under & 0x7BDE) >> 1) | BIT(15));
            } else {
                row[sx] = c;
            }
            if (sx < min_x) min_x = sx;
            if (sx > max_x) max_x = sx;
        }
        if (max_x >= min_x) dirty_row(sy, min_x, max_x + 1);
    }
}

// ---------------------------------------------------------------------------
// Room fixtures: chests (closed and open) and travel altars, painted as dynamic sprites over the
// floor so their state can change without repainting the baked tilemap. Their art is the real props
// of assets/environment/cathedral/props/render, baked into include/enc_room_gfx.h.
// ---------------------------------------------------------------------------
#define ENC_FIXTURE_MAX 12
enum { ENC_FIX_CHEST = 0, ENC_FIX_ALTAR = 1, ENC_FIX_VERJA = 2, ENC_FIX_REJA_LAT = 3 };
static int verja_visible(int index, int cam_y, int *floor_y);
static void verja_draw(int index, uint16_t *buffer, int cam_x, int cam_y);
#define ENC_VERJA_CL_BACK (1 + 2 * ENC_STAGES)      // reja de cierre of the back door; the one of the foot follows
#define ENC_VERJA_N (ENC_VERJA_CL_BACK + 2)
// Per gate and screen: shown at all / painted in software / an actor stands in front of it / behind it.
static uint8_t s_vj_on[ENC_VERJA_N], s_vj_sw[ENC_VERJA_N], s_vj_front[ENC_VERJA_N], s_vj_back[ENC_VERJA_N];
static int16_t s_vj_fy[ENC_VERJA_N];
typedef struct { int16_t x, y; uint8_t k, kind, sprite; } EncFixture;
static EncFixture s_fixtures[ENC_FIXTURE_MAX];
static int s_fixture_n;
static void reja_lat_draw(const EncFixture *f, uint16_t *buffer, int cam_x, int cam_y);
#define LAT_W 24                    // = ARPG_ROOM_HOLE_W_PX
#define LAT_OCC_FROM 120            // rows below the top of the opening where the south module can hide the flames
#define LF_H 26                     // tallest flame tongue (about the hero's height)
#define LF_STEP 12                  // world rows between two rows of tongues
#define LF_DIE 170                  // lift at which the last flame is out (embers and smoke carry on to the end of the slide)
static int lat_ext(int slot) { return ARPG_ROOM_HOLE_H_PX - (int)s_cl_lift[slot]; }
static int lat_y0(int slot) {
    const RoomDef *r = room_def();
    const RoomDoor *d = &r->doors[slot - CL_SIDE0];
    return window_top(block_of_encounter(door_block(r, d))) + door_hole_y(d);
}

int enc_dynamic_fixture_count(int cam_x, int cam_y) {
    (void)cam_x;
    const RoomDef *room = room_def();
    // The chest blocks the hero (and the enemies) on its ground footprint, on or off screen.
    collision_extra_begin();
    if (room->chest) {
        const int cx = room_center_x(), cy = room_chest_y();
        collision_extra_add(cx - 8, cy - 4, cx + 8, cy + 2);
    }
    s_fixture_n = 0;
    if (room->chest) {
        const int ck = room_chest_block();
        const int top = window_top(block_of_encounter(ck));
        if (top + ENC_BLOCK_H > cam_y && top < cam_y + SCREEN_H && s_fixture_n < ENC_FIXTURE_MAX) {
            s_fixtures[s_fixture_n].x = (int16_t)room_center_x();
            s_fixtures[s_fixture_n].y = (int16_t)room_chest_y();
            s_fixtures[s_fixture_n].k = (uint8_t)ck;
            s_fixtures[s_fixture_n].kind = ENC_FIX_CHEST;
            // The open chest stays in the room: the loot is out, the furniture is not gone.
            s_fixtures[s_fixture_n].sprite = s_rt[ck].chest_open ? ENC_SPR_COFRE_ABIERTO : ENC_SPR_COFRE_CERRADO;
            s_fixture_n++;
        }
    }
    if (room->altar) {
        const int top = window_top(block_of_encounter(room_altar_block()));
        if (top + ENC_BLOCK_H > cam_y && top < cam_y + SCREEN_H && s_fixture_n < ENC_FIXTURE_MAX) {
            s_fixtures[s_fixture_n].x = (int16_t)room_altar_x();
            s_fixtures[s_fixture_n].y = (int16_t)room_altar_y();
            s_fixtures[s_fixture_n].k = (uint8_t)room_altar_block();
            s_fixtures[s_fixture_n].kind = ENC_FIX_ALTAR;
            s_fixtures[s_fixture_n].sprite = ENC_SPR_ALTAR;
            s_fixture_n++;
        }
    }
    // Lateral rejas de cierre: a fixture per opening whose gate is down or still sliding back (their depth is the leading frame's line).
    for (int s = CL_SIDE0; s < CL_SLOTS && s_fixture_n < ENC_FIXTURE_MAX; s++) {
        if (!((s_cl_mask >> s) & 1) || s - CL_SIDE0 >= room->n_doors || room->doors[s - CL_SIDE0].side == DOOR_UP) continue;
        const int y0 = lat_y0(s), ext = lat_ext(s);
        if (ext <= 0 || y0 + ext <= cam_y || y0 >= cam_y + SCREEN_H) continue;
        s_fixtures[s_fixture_n].x = (int16_t)(room->doors[s - CL_SIDE0].side == DOOR_RIGHT ? ENC_FLOOR_X + ENC_FLOOR_W : ENC_CAM_X);
        s_fixtures[s_fixture_n].y = (int16_t)(y0 + ext - 1);
        s_fixtures[s_fixture_n].k = (uint8_t)s;
        s_fixtures[s_fixture_n].kind = ENC_FIX_REJA_LAT;
        s_fixtures[s_fixture_n].sprite = 0;
        s_fixture_n++;
    }
    // Rastrillo gates join the list so the software path can sort them with the actors (their floor line is the depth).
    for (int i = 0; i < ENC_VERJA_N && s_fixture_n < ENC_FIXTURE_MAX; i++) {
        int fy = 0;
        if (!verja_visible(i, cam_y, &fy)) continue;
        s_fixtures[s_fixture_n].x = 0;
        s_fixtures[s_fixture_n].y = (int16_t)(fy + (i >= ENC_VERJA_CL_BACK));   // the red reja is painted after the black one of the same threshold
        s_fixtures[s_fixture_n].k = (uint8_t)i;
        s_fixtures[s_fixture_n].kind = ENC_FIX_VERJA;
        s_fixtures[s_fixture_n].sprite = 0;
        s_fixture_n++;
    }
    return s_fixture_n;
}

// Lit art of the room (nitro:/arpg_luz/<luz>_fix.bin, source/room_light.c): `meta` is 3 x {left, w, h, anchor_y}.
// Re-points the three fixture sprites at consecutive spans of the shared pixel buffer and returns it, or NULL if
// the set does not fit. The caller then reads the pixels straight into it.
uint16_t *enc_room_gfx_begin(const int16_t meta[3][4]) {
    int total = 0;
    for (int i = 0; i < 3; i++) total += (int)(uint16_t)meta[i][1] * (uint16_t)meta[i][2];
    if (total <= 0 || total > ENC_ROOM_PX_CAP) return NULL;
    int off = 0;
    for (int i = 0; i < 3; i++) {
        EncRoomSprite *sp = &s_enc_room_sprites[i];
        sp->left = meta[i][0];
        sp->w = (uint16_t)meta[i][1];
        sp->h = (uint16_t)meta[i][2];
        sp->anchor_y = (uint16_t)meta[i][3];
        sp->pixels = s_enc_room_px + off;
        off += sp->w * sp->h;
    }
    return s_enc_room_px;
}

// Top-left of a fixture sprite in world px: its ground anchor lands on the fixture's Y.
static void fixture_origin(const EncFixture *f, int *out_x, int *out_y) {
    const EncRoomSprite *s = &s_enc_room_sprites[f->sprite];
    *out_x = f->x + s->left;
    *out_y = f->y - s->anchor_y;
}

int enc_dynamic_fixture_item(int index, int cam_x, int cam_y, int *out_depth) {
    if (index < 0 || index >= s_fixture_n) return 0;
    const EncFixture *f = &s_fixtures[index];
    if (f->kind == ENC_FIX_VERJA || f->kind == ENC_FIX_REJA_LAT) { if (out_depth) *out_depth = f->y; return 1; }
    const EncRoomSprite *s = &s_enc_room_sprites[f->sprite];
    int wx0, wy0;
    fixture_origin(f, &wx0, &wy0);
    if (wx0 + s->w - cam_x <= 0 || wx0 - cam_x >= SCREEN_W ||
        wy0 + s->h - cam_y <= 0 || wy0 - cam_y >= SCREEN_H) return 0;
    if (out_depth) *out_depth = f->y;
    return 1;
}


void enc_dynamic_fixture_draw(int index, uint16_t *buffer, int cam_x, int cam_y, int depth) {
    if (index < 0 || index >= s_fixture_n) return;
    const EncFixture *f = &s_fixtures[index];
#if HW_SHADOWS
    if (g_verja_hidden && (f->kind == ENC_FIX_VERJA || f->kind == ENC_FIX_REJA_LAT)) return;   // the map covers this screen: no gate over it
#endif
    if (f->kind == ENC_FIX_VERJA) { verja_draw(f->k, buffer, cam_x, cam_y); return; }
    if (f->kind == ENC_FIX_REJA_LAT) { reja_lat_draw(f, buffer, cam_x, cam_y); return; }
    const EncRoomSprite *s = &s_enc_room_sprites[f->sprite];
    int wx0, wy0;
    fixture_origin(f, &wx0, &wy0);
    const int sx0 = wx0 - cam_x, sy0 = wy0 - cam_y;
    for (int j = 0; j < s->h; j++) {
        int sy = sy0 + j;
        if (sy < 0 || sy >= SCREEN_H) continue;
        const int wy = wy0 + j;
        uint16_t *row = buffer + sy * SCREEN_W;
        const uint16_t *srow = s->pixels + j * s->w;
        int min_x = SCREEN_W, max_x = -1;
        for (int i = 0; i < s->w; i++) {
            uint16_t c = srow[i];
            if (!c) continue;
            int sx = sx0 + i;
            if (sx < 0 || sx >= SCREEN_W) continue;
            if (world_pixel_hidden(wx0 + i, wy, depth)) continue;
            // 1 = cast shadow of the lit art: halve what is already on screen (same darkening as apply_shadow_fast).
            if (c == 1) {  // the buffer is empty (0) over the floor: read the floor, like draw_shadow_mask
                const uint16_t under = row[sx] ? row[sx] : world_floor_color_at(wx0 + i, wy);
                row[sx] = (uint16_t)(((under & 0x7BDE) >> 1) | BIT(15));
            } else {
                row[sx] = c;
            }
            if (sx < min_x) min_x = sx;
            if (sx > max_x) max_x = sx;
        }
        if (max_x >= min_x) dirty_row(sy, min_x, max_x + 1);
    }
    // Altar touched: a small muted flame above it (the cheap "it is lit" mark).
    if (f->kind == ENC_FIX_ALTAR && s_rt[f->k].altar_touched) {
        static const uint16_t flame = RGB15(22, 16, 6) | BIT(15);
        static const uint16_t tip = RGB15(28, 22, 10) | BIT(15);
        const int cx = f->x - cam_x;
        const int top = wy0 - cam_y - 2;
        for (int j = 0; j < 9; j++) {
            const int sy = top + j;
            if (sy < 0 || sy >= SCREEN_H) continue;
            const int half = (9 - j) / 3;
            uint16_t *row = buffer + sy * SCREEN_W;
            for (int i = -half; i <= half; i++) {
                const int sx = cx + i;
                if (sx < 0 || sx >= SCREEN_W) continue;
                row[sx] = j < 3 ? tip : flame;
            }
            if (cx - half < cx + half + 1) dirty_row(sy, cx - half, cx + half + 1);
        }
    }
}

// Rastrillo gates. Index 0 = key gate of the room (iron); 1 + 2k = front gate of stage k and 2 + 2k = back gate of stage k (iron, the
// boss lock of the Cripta); ENC_VERJA_CL_BACK / ENC_VERJA_CL_FOOT = reja de cierre of the back door and of the foot (ember).
// Fills the gate's floor line (world y) and lift; returns 0 when it is fully raised or absent.
static int verja_params(int index, int *floor_y, int *lift) {
    if (index == 0) {
        if (!room_def()->gate || s_gate_lift >= ENC_VERJA_H) return 0;
        *floor_y = window_top(block_of_encounter(gate_block())) + gate_local_y();
        *lift = s_gate_lift;
        return 1;
    }
    if (index >= ENC_VERJA_CL_BACK) {
        const int slot = index - ENC_VERJA_CL_BACK + CL_BACK;
        if (!((s_cl_mask >> slot) & 1)) return 0;
        *floor_y = window_top(block_of_encounter(slot == CL_BACK ? room_def()->blocks - 1 : 0)) + (slot == CL_BACK ? CL_BACK_Y : CL_FOOT_Y);
        *lift = s_cl_lift[slot];
        return *lift < ENC_VERJA_H;
    }
    const int k = (index - 1) >> 1;
    if (k >= ENC_STAGES) return 0;
    const int block_top = window_top(block_of_encounter(k));
    if ((index - 1) & 1) {
        if (s_rt[k].back_lift >= ENC_VERJA_H) return 0;
        *floor_y = block_top + ENC_BLOCK_H;
        *lift = s_rt[k].back_lift;
    } else {
        if (s_rt[k].verja_lift >= ENC_VERJA_H) return 0;
        *floor_y = block_top;
        *lift = s_rt[k].verja_lift;
    }
    return 1;
}

static int verja_visible(int index, int cam_y, int *floor_y) {
    int lift;
    if (!verja_params(index, floor_y, &lift)) return 0;
    const int bottom = *floor_y - lift - cam_y;
    return bottom > 0 && bottom - (ENC_VERJA_H - lift) < SCREEN_H;
}

// Software path (only when actors stand both in front of and behind the same gate): the same art painted into
// the page at its depth, so the bars cover what is behind and are covered by what is in front. The art is
// kept as RGB555 plus a run list per row (opaque spans), so a row costs a few copies instead of a test per pixel.
#define VERJA_RUNS_MAX 16
static uint16_t s_vj_px[VERJA_H][VERJA_W];
static uint8_t s_vj_run_n[VERJA_H];
static uint8_t s_vj_run[VERJA_H][VERJA_RUNS_MAX][2];   // {start, length}
static uint8_t s_vj_ready;
static uint16_t s_vj_ember[16];                          // the ember palette of the closing gates (BIT(15) set)
static uint8_t s_lf_h[4][LAT_W];                         // cortina de brasas: height of each column of a tongue row, 4 animation frames
// One row of tongues as a column list: the columns with a flame, tallest first (xs, hs), and how many reach above row j (cnt[j]); one entry per
// (animation frame, stagger) at full height (the gate at rest); lat_cache_fill.
typedef struct { uint8_t xs[LAT_W], hs[LAT_W], cnt[LF_H + 1], hmax; } LfRow;
static uint8_t s_lat_ready;
// The gate at rest (lift 0) as the finished picture: the whole opening (LAT_H rows) composed once per animation frame (the flames repeat every 16
// frames of s_lat_t: ((t >> 2) & 3)), the tongues of every row painted back to front as reja_lat_slow paints them, 0 = nothing painted. Per row the
// runs of painted pixels, so drawing the gate is a few copies per row (the wall test per row and the dirty rows stay per frame).
// It lives in the room pool, not in the program's own RAM (only 4 MB on the console): lat_cache_attach reserves it on the loading screen of the
// rooms that have lateral gates, after everything else the room takes; where it does not fit, or the room is not one of them, the gate at rest is
// painted by reja_lat_slow, which makes the same image. The tables the pictures are composed from (LatTables) are only needed while loading: they take
// pool memory just then and are given back (room_pool_rewind) before the next reservation.
#define LAT_H ARPG_ROOM_HOLE_H_PX
#define LAT_RUNS 5                  // the most runs a row of the picture has (the flame tables are constants: 5, counted offline and seen by the identity runs)
typedef struct {
    uint16_t img[4][LAT_H][LAT_W];                     // first: 4-byte aligned for lat_copy
    uint8_t rn[4][LAT_H];
    uint8_t run[4][LAT_H][LAT_RUNS][2];                // {start, length}
} LatCache;
typedef struct {
    uint16_t col[LF_H][LF_H + 1];                      // painted colour of the pixel j rows above the foot of a tongue hs rows tall (0 = none)
    LfRow rows[12];
} LatTables;
_Static_assert(offsetof(LatCache, img) % 4 == 0 && sizeof(LatCache) % 4 == 0, "the pool hands out words: the pictures must start on one");
static LatCache *s_lat;
static uint32_t s_lat_epoch;
static LatCache *lat_cache(void) { return s_lat && s_lat_epoch == room_pool_epoch() ? s_lat : NULL; }

// The gate art (g_verja_pixels / g_verja_palette) was overwritten with the room's light: bake the runs again.
void enc_verja_gfx_changed(void) { s_vj_ready = 0; }   // the lateral gate (lat_bake, lat_cache_fill) only uses constants

static void verja_bake_runs(void) {
    hwshadow_ember_palette(g_verja_palette, s_vj_ember);
    for (int i = 1; i < 16; i++) s_vj_ember[i] |= BIT(15);
    for (int r = 0; r < VERJA_H; r++) {
        int n = 0, i = 0;
        while (i < VERJA_W) {
            if (!g_verja_pixels[r][i]) { i++; continue; }
            const int st = i;
            while (i < VERJA_W && g_verja_pixels[r][i]) { s_vj_px[r][i] = (uint16_t)(g_verja_palette[g_verja_pixels[r][i]] | BIT(15)); i++; }
            if (n < VERJA_RUNS_MAX) { s_vj_run[r][n][0] = (uint8_t)st; s_vj_run[r][n][1] = (uint8_t)(i - st); n++; }
        }
        s_vj_run_n[r] = (uint8_t)n;
    }
    s_vj_ready = 1;
}

static void verja_draw(int index, uint16_t *buffer, int cam_x, int cam_y) {
    if (!s_vj_sw[index]) return;
    int fy, lift;
    if (!verja_params(index, &fy, &lift)) return;
    if (!s_vj_ready) verja_bake_runs();
    const int x0 = ENC_FLOOR_X - cam_x;
    const int top = fy - ENC_VERJA_H - cam_y;   // the art rises with the lift: source row `lift` lands on `top`
    int r0 = lift, r1 = ENC_VERJA_H;
    if (top + (r0 - lift) < 0) r0 = lift - top;
    if (top + (r1 - lift) > SCREEN_H) r1 = lift + SCREEN_H - top;
    int lo_x = x0 < 0 ? 0 : x0, hi_x = x0 + 2 * VERJA_W > SCREEN_W ? SCREEN_W : x0 + 2 * VERJA_W;
    for (int r = r0; r < r1; r++) {
        const int sy = top + (r - lift);
        uint16_t *row = buffer + sy * SCREEN_W;
        const uint16_t *src = s_vj_px[r];
        for (int c = 0; c < 2; c++) {
            const int xc = x0 + c * VERJA_W;
            for (int k = 0; k < s_vj_run_n[r]; k++) {
                int st = s_vj_run[r][k][0], len = s_vj_run[r][k][1];
                int dx = xc + st;
                if (dx < 0) { st -= dx; len += dx; dx = 0; }
                if (dx + len > SCREEN_W) len = SCREEN_W - dx;
                if (len <= 0) continue;
                uint16_t *dst = row + dx;
                if (index >= ENC_VERJA_CL_BACK) {         // ember: the palette of the closing gates through the art's indices
                    const uint8_t *ip = g_verja_pixels[r] + st;
                    for (int i = 0; i < len; i++) dst[i] = s_vj_ember[ip[i]];
                } else {
                    const uint16_t *sp = src + st;
                    for (int i = 0; i < len; i++) dst[i] = sp[i];
                }
            }
        }
        if (hi_x > lo_x) dirty_row(sy, lo_x, hi_x);
    }
}

// Lateral cierre, variant B "cortina de brasas": low tight flames fill the floor of the opening along the pass, about as tall as the hero,
// in a muted ramp (gold, amber, ember, crimson tip: FX_SH_* of weapons.c). Rows of tongues every LF_STEP px, painted back to front into the
// page at the depth of the south end, so the south module hides what falls behind it (one world_span_hidden per row). No art asset: each column is
// a height from a small table; the colour is computed from the height below the tip. On opening (s_cl_lift 0..256, 29 frames) the tongues
// shrink and darken until LF_DIE, then a few embers and smoke wisps fade out.
static const uint16_t k_lf_ramp[7] = {   // gold, amber, ember, crimson, deep, ash (FX_SH_*), BIT(15) = painted
    RGB15(27, 20, 11) | BIT(15), RGB15(24, 15, 7) | BIT(15), RGB15(20, 9, 5) | BIT(15), RGB15(15, 5, 4) | BIT(15),
    RGB15(9, 3, 3) | BIT(15), RGB15(10, 9, 8) | BIT(15), RGB15(6, 5, 5) | BIT(15) };
static const uint16_t k_lf_smoke[2] = { RGB15(22, 20, 18) | BIT(15), RGB15(18, 16, 14) | BIT(15) };

static void lat_bake(void) {
    static const int8_t wob[4] = { 0, 3, -2, 2 };          // per frame, height change of the tongues
    for (int f = 0; f < 4; f++)
        for (int x = 0; x < LAT_W; x++) {
            int d = x % 6 - (3 + (f & 1));                 // tongues every 6 columns, peak at 3 (at 4 on odd frames)
            if (d < 0) d = -d;
            int h = 5 + (3 - (d > 3 ? 3 : d)) * 6 + wob[(f + x / 6) & 3];   // about 5..23 px
            if (h < 4) h = 4;
            if (h > LF_H) h = LF_H;
            s_lf_h[f][x] = (uint8_t)h;
        }
    s_lat_ready = 1;
}

// Composes picture fr of the gate at rest (see LatCache): the same loops reja_lat_slow runs on the screen, into the opening's own rows.
// 0 if a row has more runs than LAT_RUNS (the cache is then not used: the gate is painted by reja_lat_slow).
static int lat_img_build(LatCache *c, const LatTables *t, int fr) {
    uint16_t (*im)[LAT_W] = c->img[fr];
    memset(im, 0, sizeof(c->img[fr]));
    for (int k = 0, base = 8; base - LF_H < LAT_H && base < LAT_H + LF_STEP; k++, base += LF_STEP) {
        const int ph = (k * 4) % 6;                          // 0, 4 or 2: the stagger of this row
        const LfRow *r = &t->rows[((fr + k * 3) & 3) * 3 + (ph >> 1)];
        for (int j = 0; j < r->hmax; j++) {
            const int wy = base - j;
            if (wy < 0) break;
            if (wy >= LAT_H) continue;
            const uint16_t *ct = t->col[j];
            const int cnt = r->cnt[j];
            for (int i = 0; i < cnt; i++) im[wy][r->xs[i]] = ct[r->hs[i]];
        }
    }
    for (int y = 0; y < LAT_H; y++) {
        int n = 0, x = 0;
        while (x < LAT_W) {
            if (!im[y][x]) { x++; continue; }
            const int st = x;
            while (x < LAT_W && im[y][x]) x++;
            if (n >= LAT_RUNS) return 0;
            c->run[fr][y][n][0] = (uint8_t)st; c->run[fr][y][n][1] = (uint8_t)(x - st); n++;
        }
        c->rn[fr][y] = (uint8_t)n;
    }
    return 1;
}

// The tables and the four pictures of the gate at rest (lift 0: scale 256, ramp shift 0): colours of each pixel of a tongue (amber base, ember,
// crimson, deep tip) and, per frame and stagger, the columns with a flame sorted tallest first.
static int lat_cache_fill(LatCache *c, LatTables *t) {
    if (!s_lat_ready) lat_bake();
    for (int j = 0; j < LF_H; j++)
        for (int hs = 0; hs <= LF_H; hs++) {
            const int ci = j >= hs ? 0 : j * 4 < hs ? 1 : j * 3 < 2 * hs ? 2 : (j >= hs - 2 ? 4 : 3);
            t->col[j][hs] = ci ? k_lf_ramp[ci] : 0;
        }
    for (int fr = 0; fr < 4; fr++)
        for (int pi = 0; pi < 3; pi++) {
            LfRow *r = &t->rows[fr * 3 + pi];
            uint8_t hsx[LAT_W];
            int hm = 0, n = 0;
            for (int x = 0; x < LAT_W; x++) {
                int idx = x + pi * 2; if (idx >= LAT_W) idx -= LAT_W;
                hsx[x] = s_lf_h[fr][idx];
                if (hsx[x] > hm) hm = hsx[x];
            }
            for (int h = hm; h > 0; h--)
                for (int x = 0; x < LAT_W; x++)
                    if (hsx[x] == h) { r->xs[n] = (uint8_t)x; r->hs[n] = (uint8_t)h; n++; }
            for (int j = 0; j <= LF_H; j++) {
                int cn = 0;
                for (int x = 0; x < LAT_W; x++) if (hsx[x] > j) cn++;
                r->cnt[j] = (uint8_t)cn;
            }
            r->hmax = (uint8_t)hm;
        }
    for (int f = 0; f < 4; f++)
        if (!lat_img_build(c, t, f)) return 0;
    return 1;
}

// Loading screen, last of all the room takes from the pool (room_art_prepare_current): the cache of the gate at rest, in rooms where a lateral gate
// closes (cl_init has just decided it). Nothing else moves if it does not fit.
static void lat_cache_attach(void) {
    s_lat = NULL;
    const RoomDef *r = room_def();
    int lateral = 0;
    for (int s = CL_SIDE0; s < CL_SLOTS; s++)
        if (((s_cl_mask >> s) & 1) && s - CL_SIDE0 < r->n_doors && r->doors[s - CL_SIDE0].side != DOOR_UP) lateral = 1;
    if (!lateral) return;
    const uint32_t mark = room_pool_mark();
    LatCache *c = (LatCache *)room_pool_alloc_spare((uint32_t)sizeof(LatCache));
    if (!c) return;
    const uint32_t mark_tables = room_pool_mark();
    LatTables *t = (LatTables *)room_pool_alloc((uint32_t)sizeof(LatTables));
    const int ok = t && lat_cache_fill(c, t);
    room_pool_rewind(mark_tables);                       // the tables were only needed to compose the pictures
    if (!ok) { room_pool_rewind(mark); return; }         // (no room for them, or a row with too many runs): nothing is kept, the gate is painted by reja_lat_slow
    s_lat = c;
    s_lat_epoch = room_pool_epoch();
}

// n halfwords of the picture to the page (VRAM takes no byte writes): by words when source and destination share their parity. The stores go through
// volatile pointers so the compiler cannot turn these loops into a memcpy call (which may store bytes).
static inline void lat_copy(uint16_t *d, const uint16_t *s, int n) {
    volatile uint16_t *dh = d;
    if ((((uintptr_t)d ^ (uintptr_t)s) & 2) == 0 && n >= 4) {
        if ((uintptr_t)d & 2) { *dh++ = *s++; n--; }
        volatile uint32_t *d32 = (volatile uint32_t *)dh;
        const uint32_t *s32 = (const uint32_t *)s;
        for (int w = n >> 1; w > 0; w--) *d32++ = *s32++;
        if (n & 1) ((volatile uint16_t *)d32)[0] = s[(n & ~1)];
        return;
    }
    for (int i = 0; i < n; i++) dh[i] = s[i];
}

// The gate while it opens or closes (smoke, embers, shrinking tongues): the general painter, outside ITCM.
__attribute__((noinline)) static void reja_lat_slow(uint16_t *buffer, int cam_y, int sx0, int y0, int yend, int wa, int wb, int xa, int xb,
                                                    int lift, int t, const uint8_t *hid) {
    const int scale = lift >= LF_DIE ? 0 : 256 * (LF_DIE - lift) / LF_DIE;   // 256 = full height
    const int shift = lift / 48;                                // the ramp darkens as it dies
    for (int k = 0, base = y0 + 8; base - LF_H < wb && base < yend + LF_STEP; k++, base += LF_STEP) {
        if (base < wa) continue;                               // its whole body is north of the visible band
        const int fr = ((t >> 2) + k * 3) & 3;
        const int ph = (k * 4) % 6;                            // stagger the tongues of neighbouring rows
        for (int x = xa; x < xb; x++) {
            uint16_t *col = buffer + (sx0 + x);
            if (scale) {
                const int hs = (s_lf_h[fr][(x + ph) % LAT_W] * scale + 255) >> 8;
                for (int j = 0; j < hs; j++) {
                    const int wy = base - j;
                    if (wy < wa) break;
                    if (wy >= wb || hid[wy - cam_y]) continue;
                    int ci = j * 4 < hs ? 1 : j * 3 < 2 * hs ? 2 : (j >= hs - 2 ? 4 : 3);   // amber base, ember, crimson, deep tip
                    ci += shift; if (ci > 6) ci = 6;
                    col[(wy - cam_y) * SCREEN_W] = k_lf_ramp[ci];
                }
            } else {                                           // flames are out: scattered embers on the floor and wisps of smoke
                const int life = (256 - lift) >> 5;            // 3..0
                if (((x * 7 + k * 5 + (t >> 3)) & 7) < life && base < wb && !hid[base - cam_y])
                    col[(base - cam_y) * SCREEN_W] = k_lf_ramp[(x + k) & 1 ? 3 : 4];
            }
            if (lift > 90 && lift < 236 && ((x * 5 + k * 3) & 7) == 0) {   // smoke rises from the dying tongues
                const int wy = base - 6 - ((lift - 90) >> 2);
                if (wy >= wa && wy < wb && !hid[wy - cam_y])
                    col[(wy - cam_y) * SCREEN_W] = k_lf_smoke[lift > 190];
            }
        }
    }
    const int x0 = sx0 < 0 ? 0 : sx0, x1 = sx0 + LAT_W > SCREEN_W ? SCREEN_W : sx0 + LAT_W;
    for (int wy = wa; wy < wb; wy++) dirty_row(wy - cam_y, x0, x1);
}

ITCM_CODE static void reja_lat_draw(const EncFixture *f, uint16_t *buffer, int cam_x, int cam_y) {
    const int slot = f->k, lift = s_cl_lift[slot];
    if (lat_ext(slot) <= 0) return;
    if (!s_lat_ready) lat_bake();
    const int sx0 = f->x - cam_x;
    if (sx0 + LAT_W <= 0 || sx0 >= SCREEN_W) return;
    const int y0 = lat_y0(slot), yend = y0 + ARPG_ROOM_HOLE_H_PX;
    const int depth = yend - 1;
    const int wa = y0 > cam_y ? y0 : cam_y, wb = yend < cam_y + SCREEN_H ? yend : cam_y + SCREEN_H;
    if (wb <= wa) return;
    static uint8_t hid[SCREEN_H];                              // per screen row: behind the south module
    for (int wy = wa; wy < wb; wy++)
        hid[wy - cam_y] = (uint8_t)(wy - y0 >= LAT_OCC_FROM && world_span_hidden(wy, f->x, f->x + LAT_W, depth));
    const int xa = sx0 < 0 ? -sx0 : 0, xb = sx0 + LAT_W > SCREEN_W ? SCREEN_W - sx0 : LAT_W;
    const int t = s_lat_t;
    const LatCache *lc = lift == 0 ? lat_cache() : NULL;
    if (lc) {   // gate at rest: the finished picture of this animation frame, row by row (the ramp shift is 0 and the scale 256 then; camera shake only moves sx0)
        const int fi = (t >> 2) & 3;
        const int fx0 = sx0 < 0 ? 0 : sx0, fx1 = sx0 + LAT_W > SCREEN_W ? SCREEN_W : sx0 + LAT_W;
        for (int wy = wa; wy < wb; wy++) {
            if (!hid[wy - cam_y]) {
                const int r = wy - y0;
                uint16_t *row = buffer + (wy - cam_y) * SCREEN_W;   // (sx0 + a is never negative: a >= xa)
                const uint16_t *src = lc->img[fi][r];
                const uint8_t (*run)[2] = lc->run[fi][r];
                for (int i = lc->rn[fi][r] - 1; i >= 0; i--) {
                    int a = run[i][0], e = a + run[i][1];
                    if (a < xa) a = xa;
                    if (e > xb) e = xb;
                    if (e > a) lat_copy(row + (sx0 + a), src + a, e - a);
                }
            }
            dirty_row(wy - cam_y, fx0, fx1);
        }
        return;
    }
    reja_lat_slow(buffer, cam_y, sx0, y0, yend, wa, wb, xa, xb, lift, t, hid);   // opening, closing, or at rest without the cache
}

// Per-screen routing. The gate is a hardware sprite (free). Its priority decides the occlusion: above the page
// (in_front) it covers everyone behind it; below the page everyone covers it. With actors on one side only, the
// right priority gives the right result; with actors on both sides it is painted in software.
// Call enc_verja_begin, enc_verja_note once per actor depth, then enc_verja_end.
#define VERJA_FRONT_REACH 80   // an actor whose feet are this far below the line (or less) can reach up over the bars
void enc_verja_begin(int sub, int cam_y) {
    for (int i = 0; i < ENC_VERJA_N; i++) {
        int fy = 0;
        s_vj_sw[i] = s_vj_front[i] = s_vj_back[i] = 0;
        s_vj_on[i] = (uint8_t)verja_visible(i, cam_y, &fy);
        s_vj_fy[i] = (int16_t)fy;
        // sub 0 is the bottom screen: the chapel and back gates would sit over the HUD band (rows from 136 down) and are not shown there.
        if (s_vj_on[i] && sub == 0 && fy - cam_y > 136 && i < ENC_VERJA_CL_BACK && (i == 0 || ((i - 1) & 1))) s_vj_on[i] = 0;
    }
}

void enc_verja_note(int depth) {
    for (int i = 0; i < ENC_VERJA_N; i++) {
        if (!s_vj_on[i]) continue;
        const int d = depth - s_vj_fy[i];
        if (d >= 0 && d < VERJA_FRONT_REACH) s_vj_front[i] = 1;
        else if (d < 0 && d > -(ENC_VERJA_H + 8)) s_vj_back[i] = 1;
    }
}

void enc_verja_end(int sub, int cam_x, int cam_y) {
#if HW_SHADOWS
    // The hardware gates share one set of tiles (one lift at a time): the red one rising over the black key reja of the same threshold
    // (Nave 1 and 4, cleared without the object) goes by software together with it, red in front.
    const int sw_pair = s_vj_on[0] && s_vj_on[ENC_VERJA_CL_BACK];
    for (int i = ENC_VERJA_N - 1; i >= 0; i--) {         // the ember gates first: lower OAM entries cover the iron one at the same threshold
        if (!s_vj_on[i]) continue;
        {   // ground shadow of the gate (light of the room), whichever way the gate itself is drawn
            int sfy, slift;
            verja_params(i, &sfy, &slift);
            hwshadow_add_verja_shadow(sub, ENC_FLOOR_X - cam_x, sfy - ENC_VERJA_H - cam_y, slift);
        }
        // Above the page would cover the HUD band of the bottom screen: there the gate stays below (old behaviour).
        const int hud_clash = sub == 0 && s_vj_fy[i] - cam_y > 136;
        if ((s_vj_front[i] && s_vj_back[i] && !hud_clash) || (sw_pair && (i == 0 || i == ENC_VERJA_CL_BACK))) { s_vj_sw[i] = 1; continue; }
        const int above = !s_vj_front[i] && !hud_clash;
        int fy, lift;
        verja_params(i, &fy, &lift);
        hwshadow_add_verja(sub, ENC_FLOOR_X - cam_x, fy - ENC_VERJA_H - cam_y, lift, above, i >= ENC_VERJA_CL_BACK);
    }
#else
    (void)sub; (void)cam_x; (void)cam_y;
    for (int i = 0; i < ENC_VERJA_N; i++) s_vj_sw[i] = s_vj_on[i];
#endif
}

#endif // ENCOUNTERS_PROTO

#if ARPG_BOT
void arpg_bot_room(ArpgBotRoom *o) {
    const RoomDef *r = room_def();
    memset(o, 0, sizeof(*o));
    o->room = s_room;
    o->level = r->level;
    o->nblocks = r->blocks;
    o->up_dest = -1;
    int hk = stage_at_py(s_hero_py);
    o->hero_block = hk < 0 ? 0 : hk >= r->blocks ? r->blocks - 1 : hk;
    for (int i = 0; i < r->n_doors; i++) {
        const RoomDoor *d = &r->doors[i];
        if (d->side != DOOR_UP) continue;
        o->has_up = 1;
        o->up_dest = d->dest;
        o->up_x = room_center_x();
        o->up_y = window_top(block_of_encounter(door_block(r, d))) + 8;
    }
    if (r->chest) {
        o->chest = 1;
        o->chest_open = s_rt[room_chest_block()].chest_open;
        o->chest_x = room_center_x();
        o->chest_y = room_chest_y();
    }
    if (r->altar == 1) {                      // the bot lights the altars at the foot only (the high altar of Nave 4 is for the travel list)
        o->altar = 1;
        o->altar_x = room_altar_x();
        o->altar_y = room_altar_y();
    }
    o->locked = s_cl_mask != 0;
    {
        int best = -1;
        for (int k = 0; k < r->blocks; k++) {       // nearest block (to the hero's) whose group has not fallen: they wake when he gets close
            if (group_of_block(k) < 0 || s_rt[k].cleared || block_is_pocket(k)) continue;
            if (best < 0 || (k > o->hero_block ? k - o->hero_block : o->hero_block - k) < (best > o->hero_block ? best - o->hero_block : o->hero_block - best)) best = k;
        }
        o->live_y = best < 0 ? 0 : window_top(block_of_encounter(best)) + 190;
    }
    o->foot_y = window_top(block_of_encounter(0)) + ENC_BLOCK_H;
    o->top_y = window_top(block_of_encounter(r->blocks - 1));
    for (int i = 0; i < r->n_doors && o->n_side < 3; i++) {
        const RoomDoor *d = &r->doors[i];
        if (d->side == DOOR_UP) continue;
        const int y0 = window_top(block_of_encounter(door_block(r, d))) + door_hole_y(d);
        const int k = o->n_side++;
        o->side_left[k] = d->side == DOOR_LEFT;
        o->side_y0[k] = y0;
        o->side_y1[k] = y0 + ARPG_ROOM_HOLE_H_PX;
        o->side_edge_x[k] = d->side == DOOR_LEFT ? ENC_FLOOR_X : ENC_FLOOR_X + ENC_FLOOR_W;     // the floor line: the door fires 4 px past it
    }
    for (int i = 0; i < r->n_doors && o->n_door < 4; i++) {
        const RoomDoor *d = &r->doors[i];
        const int k = o->n_door++;
        o->door_dest[k] = d->dest;
        if (d->side == DOOR_UP) {
            o->door_side_k[k] = -1;
            o->door_gx[k] = room_center_x();
            o->door_gy[k] = window_top(block_of_encounter(door_block(r, d))) + 8;
        } else {
            int sk = 0;
            for (int j = 0; j < i; j++) if (r->doors[j].side != DOOR_UP) sk++;
            o->door_side_k[k] = sk;
            o->door_gx[k] = d->side == DOOR_LEFT ? 140 : ENC_FLOOR_X + ENC_FLOOR_W + 12;
            o->door_gy[k] = window_top(block_of_encounter(door_block(r, d))) + door_hole_y(d) + ARPG_ROOM_HOLE_H_PX / 2;
        }
    }
}
#endif

#if MINIROM
// Mini ROM (minirom.c): room lookup by name and the public face of place_enemy() for the enemies of its JSON.
int enc_room_find(const char *name) {
    for (int i = 0; i < ENC_ROOM_COUNT; i++)
        if (strcmp(s_rooms[i].name, name) == 0) return i;
    return -1;
}

// "awake": pack -1 (no wake-up logic of the room touches it); any other state sleeps in pack 0 and wakes with the room.
int enc_minirom_place(Enemy *enemies, int max_enemies, const EncEnemyDef *d, int x, int y, int ordinal) {
    int slot = -1;
    for (int s = 0; s < max_enemies; s++) {
        if (!enemies[s].active) { slot = s; break; }
    }
    if (slot < 0) return -1;
    const int awake = d->state == ENC_S_AWAKE;
    const int nun = d->type == ENC_E_EXVOTO && d->state == ENC_S_PRAY;      // a real praying nun, as the groups of a room place her
    place_enemy(&enemies[slot], d, x, y, ordinal, awake || nun ? -1 : 0, awake);   // owner -1 = the awake pack; the rest sleep as pack 0
    if (nun) {
        Enemy *e = &enemies[slot];
        e->max_hp = ARPG_MONJA_HP * BAL_AT(hp_pct, ENEMY_TYPE_EXVOTO, 100) / 100;
        e->hp = e->max_hp;
        e->home_flags = ENEMY_HOME_GUARD | ENEMY_HOME_NUN;
        enemy_exvoto_start_praying(e, ordinal & 1, (ordinal * 2) % 8);
        return slot;
    }
    rest_assign(slot, awake ? 0 : d->state, &enemies[slot]);
    return slot;
}

void enc_minirom_progress(int quest_mask, int clean_rooms) {
    if (clean_rooms) for (int r = 0; r < ENC_ROOM_COUNT; r++) g_arpg.dead_groups[r] = 0xFF;
    for (int q = 0; q < QUEST_ABANDERADO; q++) if ((quest_mask >> q) & 1) quest_pick(q);
    if (clean_rooms) for (int r = 0; r < ENC_ROOM_COUNT; r++) g_arpg.dead_groups[r] = 0xFF;   // quest_pick revives the other rooms
}

uint32_t enc_minirom_art(const EncEnemyDef *d) { return 1u << g_char_group[enemy_type_char_id(enemy_type_of(d->type))]; }
#endif
