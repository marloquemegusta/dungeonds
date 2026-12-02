#ifndef PLAYER_SPRITE_INCLUDED
#define PLAYER_SPRITE_INCLUDED

#include <nds.h>

#define PLAYER_SPRITE_W 40
#define PLAYER_SPRITE_H 40
// Hero shot clip (charge / shoot, arms spread in a cross): its own, bigger cell at the same world scale as the
// walk. Drawn centred on the feet like every sprite (x - W / 2); its ground row is g_player_shot_ground_anchors.
#define HERO_SHOT_SPRITE_W 48
#define HERO_SHOT_SPRITE_H 48
#define PLAYER_SHADOW_W 80
#define PLAYER_SHADOW_H 80
#define CHARGER_SPRITE_W 60
#define CHARGER_SPRITE_H 60
#define CHARGER_SHADOW_W 80
#define CHARGER_SHADOW_H 80
#define CHARGER_CHARGE_NUM_FRAMES 4
#define CHARGER_TELEGRAPH_NUM_FRAMES 1
#define OJO_LOOK_NUM_FRAMES 4       // breathing loop of the gaze (LOOK / CONDEMNED)
#define OJO_SENTENCE_NUM_FRAMES 6   // head-raising gesture when the beam is released
#define ABANDERADO_POINT_NUM_FRAMES 8 // head raised + staff tilted forward
#define PLAYER_NUM_DIRS 8
#define PLAYER_NUM_FRAMES 8

// The ground origin row varies per character/direction: see g_character_ground_anchors.
#define PLAYER_ANCHOR_X 20

#define NUM_CHARACTERS 28

// Velocidad de andar del heroe (cruceta) = la de la hoja de sprites (326 = 1,27 px/frame) x este factor; la cadencia de fotogramas
// de andar se divide por el mismo factor para que los pies no patinen. DESIGN.md "Movimiento del heroe": el doble (decidido por el usuario).
#define HERO_WALK_SPEED_MULT 2
// Periodo de fotogramas (ticks por frame) de un clip de andar del heroe al ritmo actual; nunca menos de 1 tick.
#define HERO_WALK_PERIOD(p) (((p) + HERO_WALK_SPEED_MULT / 2) / HERO_WALK_SPEED_MULT < 1 ? 1 : ((p) + HERO_WALK_SPEED_MULT / 2) / HERO_WALK_SPEED_MULT)
// CHAR_HERO es la carrera (DESIGN.md 2): el fotograma 0 es la pose de reposo (la del andar antiguo; parado se muestra siempre) y el ciclo de carrera son los
// fotogramas 1..7 (7 poses). Su cadencia no sale de anim_period sino del avance. El pie de apoyo recorre ~6,06 px de la hoja por pose (medido sobre la hoja y sobre
// los huesos del modelo: ~42,4 px por zancada) y el heroe avanza speed * HERO_WALK_SPEED_MULT / 256 = 2,55 px por tick: una pose dura HERO_RUN_STEP_256 / 256 ticks a
// velocidad plena. El temporizador anim_timer (1/256 de tick) sube 256 * velocidad / velocidad plena por tick.
#define HERO_RUN_STEP_256 606
static inline int hero_run_next(int frame) { return frame >= 7 ? 1 : frame + 1; }      // siguiente pose del ciclo (el 0, reposo, no entra)
static inline int hero_run_prev(int frame) { return frame <= 1 ? 7 : frame - 1; }

enum {
    CHAR_HERO = 0,
    CHAR_CHARGER = 1,
    CHAR_OJO = 2,               // El Ojo del Tribunal (ENEMY_TYPE_SHOOTER); the old necron assets are kept on disk but unused
    CHAR_EXVOTO = 3,            // wax nun walking (the horde mass; replaces the skeleton, DESIGN.md 17.2)
    // Exvoto clips: one slot each, the enemy swaps char_id with its pose (same 40x40 cell as the walk).
    CHAR_EXVOTO_PRAY_STAND = 4, // praying on her feet (loop)
    CHAR_EXVOTO_PRAY_KNEEL = 5, // praying on her knees (loop)
    CHAR_EXVOTO_STAND_UP = 6,   // kneeling -> standing, ends where the walk starts
    CHAR_ABANDERADO = 7,
    CHAR_MONAGUILLO = 8,
    // Hero crouched (cobertura baja, DESIGN-ROGUELIKE.md 6.9): the player swaps char_id between CHAR_HERO and this slot.
    CHAR_HERO_CROUCH_WALK = 9,  // crouched walking, 8 frames, 40x40 cell; the still pose is one fixed frame of it
    // Exvoto tiers (v3, walkthroughs/arpg-predemo §10): the Bebé, the Párroco running and the Súper Monja have their own
    // sheets (room pool, groups CG_EXVOTO / CG_PARROCO / CG_SMONJA); the praying/rising poses of the Párroco borrow
    // CHAR_EXVOTO_PRAY_STAND and friends.
    CHAR_EXVOTO_BEBE = 10,      // Exvoto Bebé walking (swarm tier), 8 frames, 40x40 cell
    // El Campanero de Ánimas (jefe ARPG): slot sin píxeles en la EWRAM; sus 5 clips (80x80) se leen de NitroFS
    // (source/campanero_sprite.c) y el clip actual va en Enemy.kneel.
    CHAR_CAMPANERO = 11,
    // Párroco running (Mixamo Running on exvoto_parroco), 8 frames, 48x48 cell. Enemy clip of the room pool (group CG_PARROCO).
    CHAR_EXVOTO_PARROCO_RUN = 12,
    // Súper Monja (ENEMY_TYPE_MONJA, Tripo 9713149f), 56x56 cell, her own four clips (group CG_SMONJA).
    CHAR_SMONJA_WALK = 13,
    CHAR_SMONJA_PRAY_STAND = 14,
    CHAR_SMONJA_PRAY_KNEEL = 15,
    CHAR_SMONJA_STAND_UP = 16,
    // Spider form of the Exvoto and the Monaguillo under the Súper Monja's aura (groups CG_ARANA_EXVOTO / CG_ARANA_MONA): walk (burst + pause) and the
    // lying-down transition (played backwards to get up). Cells 40x40 (Exvoto) and 48x48 (Monaguillo).
    CHAR_EXVOTO_ARANA_WALK = 17,
    CHAR_EXVOTO_ARANA_TRANS = 18,
    CHAR_MONAGUILLO_ARANA_WALK = 19,
    CHAR_MONAGUILLO_ARANA_TRANS = 20,
    // Don Tomás (the Párroco of the Capilla del párroco, DESIGN.md), 48x48 cell, group CG_TOMAS: walking with the forearms
    // crossed in front of the face, the smash (frames 0-3 warning, 4-5 blow, 6-7 open and panting) and his own kneeling pose.
    CHAR_PARROCO_GUARDIA = 21,
    CHAR_PARROCO_MAZAZO = 22,
    CHAR_PARROCO_KNEEL = 23,
    CHAR_PARROCO_STAND_UP = 24,  // getting up after the lucid scene (exvoto_parroco_stand_up), then he reels with the running sprite
    // Sor Leonor (the Súper Monja of the Galería de la monjaraña, group CG_SMONJA, 64x64 cell like her walk): standing -> spider bridge, once, at the end of her
    // entrance scene. Her walk (CHAR_SMONJA_WALK) already is the spider.
    CHAR_SMONJA_ARANA_TRANS = 25,
    CHAR_SMONJA_ARANA_TRANS2 = 26,  // second half (frames 8-15) of the same bridge: PLAYER_NUM_FRAMES is 8, so it is two clips in a row
    // Hero walking while fully charged (Via Crucis, DESIGN.md 5): 48x48 cell, 8 frames; NOT resident (group CG_HERO_CARGADO, loaded with the room
    // only if Via Crucis is socketed: while its pointers are NULL the hero keeps the normal walk).
    CHAR_HERO_CARGADO_ANDAR = 27
};

typedef struct {
    const char *name;
    int speed;        // 8.8 fixed point speed (px/frame)
    int anim_period;  // ticks per frame
    uint8_t sprite_w;
    uint8_t sprite_h;
    uint8_t shadow_w;
    uint8_t shadow_h;
} CharacterConfig;

extern const CharacterConfig g_characters[NUM_CHARACTERS];
extern const uint8_t g_character_ground_anchors[NUM_CHARACTERS][PLAYER_NUM_DIRS];
// Weapon muzzle per [character][direction][frame] = { gx, gy, h }: sprite pixels relative to the
// ground anchor; a shot is drawn at feet + (gx, gy - h). All zeros for characters without weapon.
extern const int8_t g_character_muzzle[NUM_CHARACTERS][PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][3];

// Hero frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped to bounds)
extern uint16_t g_player_frames[];
extern uint32_t g_player_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_player_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern uint8_t g_player_shadow_masks[];
extern uint32_t g_player_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_player_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Hero shot clip (CHAR_HERO only, DESIGN.md "Carga y disparo"): 8 dirs x 8 frames, f0 arms crossed,
// f7 collapsed. Drawn while the sniper charges (frame from the progress, backwards) and after a shot.
extern uint16_t g_player_shot_frames[];
extern uint32_t g_player_shot_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_player_shot_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
// Ground anchor (feet row inside the HERO_SHOT_SPRITE cell) per direction; the walk's is g_character_ground_anchors.
extern const uint8_t g_player_shot_ground_anchors[PLAYER_NUM_DIRS];
extern uint8_t g_player_shot_shadow_masks[];
extern uint32_t g_player_shot_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_player_shot_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
// Muzzle of the hero shot clip per [direction][frame] = { gx, gy, h }, same meaning as g_character_muzzle.
extern const int8_t g_hero_shot_muzzle[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][3];

// Charger enemy frames & animated crisp 3D shadows (8 dirs x 8 frames, 60x60, shadow 80x80, cropped)
extern const uint16_t *g_charger_frames;
extern uint32_t g_charger_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_charger_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_charger_shadow_masks;
extern uint32_t g_charger_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_charger_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Charger charge clip (Cireneo bent nearly parallel to the ground): 8 dirs x 4 frames at 60x60, cropped
extern const uint16_t *g_charger_charge_frames;
extern uint32_t g_charger_charge_frame_offsets[PLAYER_NUM_DIRS][CHARGER_CHARGE_NUM_FRAMES];
extern uint8_t g_charger_charge_frame_bounds[PLAYER_NUM_DIRS][CHARGER_CHARGE_NUM_FRAMES][4];
extern const uint8_t *g_charger_charge_shadow_masks;
extern uint32_t g_charger_charge_shadow_offsets[PLAYER_NUM_DIRS][CHARGER_CHARGE_NUM_FRAMES];
extern uint8_t g_charger_charge_shadow_bounds[PLAYER_NUM_DIRS][CHARGER_CHARGE_NUM_FRAMES][4];

// Charger telegraph keyframe (Cireneo crouched with feet planted, bridging walk[0] -> charge[0]): 8 dirs x 1 frame at 60x60, cropped
extern const uint16_t *g_charger_telegraph_frames;
extern uint32_t g_charger_telegraph_frame_offsets[PLAYER_NUM_DIRS][CHARGER_TELEGRAPH_NUM_FRAMES];
extern uint8_t g_charger_telegraph_frame_bounds[PLAYER_NUM_DIRS][CHARGER_TELEGRAPH_NUM_FRAMES][4];

// Ojo del Tribunal frames & animated crisp 3D shadows (walk clip, 8 dirs x 8 frames, 40x40, cropped)
extern const uint16_t *g_ojo_frames;
extern uint32_t g_ojo_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_ojo_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_ojo_shadow_masks;
extern uint32_t g_ojo_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_ojo_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Ojo look clip (4-frame breathing loop) and sentence clip (6-frame gesture): 8 dirs, 40x40, cropped.
// Their muzzles ({ gx, gy, h } like g_character_muzzle) follow the raised hand.
extern const uint16_t *g_ojo_look_frames;
extern uint32_t g_ojo_look_frame_offsets[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES];
extern uint8_t g_ojo_look_frame_bounds[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES][4];
extern const uint8_t *g_ojo_look_shadow_masks;
extern uint32_t g_ojo_look_shadow_offsets[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES];
extern uint8_t g_ojo_look_shadow_bounds[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES][4];
extern const int8_t g_ojo_look_muzzle[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES][3];
extern const uint16_t *g_ojo_sentence_frames;
extern uint32_t g_ojo_sentence_frame_offsets[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES];
extern uint8_t g_ojo_sentence_frame_bounds[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES][4];
extern const uint8_t *g_ojo_sentence_shadow_masks;
extern uint32_t g_ojo_sentence_shadow_offsets[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES];
extern uint8_t g_ojo_sentence_shadow_bounds[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES][4];
extern const int8_t g_ojo_sentence_muzzle[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES][3];

// Exvoto walk (andar rezando) frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped)
extern const uint16_t *g_exvoto_frames;
extern uint32_t g_exvoto_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_exvoto_shadow_masks;
extern uint32_t g_exvoto_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Exvoto praying standing frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped)
extern const uint16_t *g_exvoto_pray_stand_frames;
extern uint32_t g_exvoto_pray_stand_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_pray_stand_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_exvoto_pray_stand_shadow_masks;
extern uint32_t g_exvoto_pray_stand_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_pray_stand_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Exvoto praying kneeling frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped)
extern const uint16_t *g_exvoto_pray_kneel_frames;
extern uint32_t g_exvoto_pray_kneel_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_pray_kneel_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_exvoto_pray_kneel_shadow_masks;
extern uint32_t g_exvoto_pray_kneel_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_pray_kneel_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Exvoto standing up frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped)
extern const uint16_t *g_exvoto_stand_up_frames;
extern uint32_t g_exvoto_stand_up_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_stand_up_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_exvoto_stand_up_shadow_masks;
extern uint32_t g_exvoto_stand_up_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_stand_up_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Exvoto Bebé walk (swarm tier) frames & animated crisp 3D shadows (8 dirs x 8 frames, cropped)
extern const uint16_t *g_exvoto_bebe_frames;
extern uint32_t g_exvoto_bebe_frame_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_bebe_frame_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_exvoto_bebe_shadow_masks;
extern uint32_t g_exvoto_bebe_shadow_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint8_t g_exvoto_bebe_shadow_bounds[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES][4];

// Abanderado point clip (CHAR_ABANDERADO, 60x60, 8 dirs x 8 frames, cropped)
extern const uint16_t *g_abanderado_point_frames;
extern uint32_t g_abanderado_point_frame_offsets[PLAYER_NUM_DIRS][ABANDERADO_POINT_NUM_FRAMES];
extern uint8_t g_abanderado_point_frame_bounds[PLAYER_NUM_DIRS][ABANDERADO_POINT_NUM_FRAMES][4];
extern const uint8_t *g_abanderado_point_shadow_masks;
extern uint32_t g_abanderado_point_shadow_offsets[PLAYER_NUM_DIRS][ABANDERADO_POINT_NUM_FRAMES];
extern uint8_t g_abanderado_point_shadow_bounds[PLAYER_NUM_DIRS][ABANDERADO_POINT_NUM_FRAMES][4];

// Enemy art lives in NitroFS (nitrofiles/chars/<clip>.bin) and is loaded into the room pool (room_pool.h,
// chars_pool.h): the big arrays of every enemy clip (frames, runs, shadow masks) are pointers that stay NULL until
// the group is loaded. The small tables (offsets, bounds, muzzles) and the hero clips stay resident in C.
enum { CG_EXVOTO = 0, CG_OJO, CG_CHARGER, CG_ABANDERADO, CG_MONAGUILLO, CG_PARROCO, CG_SMONJA, CG_ARANA_EXVOTO, CG_ARANA_MONA, CG_TOMAS, CG_SMONJA_POSES, CG_HERO_CARGADO, CG_COUNT };   // CG_SMONJA_POSES: her kneeling prayer and getting-up clips (not loaded in the Galeria de la monjaraña)
typedef struct {
    const char *file;               // path under nitro:/ (written by tools/generate_player_sprites_c.py)
    const uint16_t **frames;
    const uint16_t **runs;
    const uint8_t **masks;
    int8_t char_id;                 // slot of the g_character_* tables this clip feeds, -1 = extra clip used by name
    uint8_t group;                  // CG_*
} CharClipDef;
extern const CharClipDef g_char_clips[];
extern const int g_char_clip_count;

// Frame pixels are stored row by row with this pitch (the cropped width rounded up to even), so
// every row starts on a 32-bit boundary and the blit can read whole words.
static inline int sprite_pitch(int bw) { return (bw + 1) & ~1; }

// Opaque runs per sprite row (blit_stride). Each frame is a block of uint16: (bh + 1) row offsets in
// halfwords from the block start, then one run per entry = x | (len << 8) (x relative to the cropped
// frame). Row y owns the entries [rows[y], rows[y + 1]). Offsets index the *_runs array in halfwords.
extern uint16_t g_player_runs[];
extern uint32_t g_player_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern uint16_t g_player_shot_runs[];
extern uint32_t g_player_shot_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_charger_runs;
extern uint32_t g_charger_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_charger_charge_runs;
extern uint32_t g_charger_charge_run_offsets[PLAYER_NUM_DIRS][CHARGER_CHARGE_NUM_FRAMES];
extern const uint16_t *g_charger_telegraph_runs;
extern uint32_t g_charger_telegraph_run_offsets[PLAYER_NUM_DIRS][CHARGER_TELEGRAPH_NUM_FRAMES];
extern const uint16_t *g_ojo_runs;
extern uint32_t g_ojo_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_ojo_look_runs;
extern uint32_t g_ojo_look_run_offsets[PLAYER_NUM_DIRS][OJO_LOOK_NUM_FRAMES];
extern const uint16_t *g_ojo_sentence_runs;
extern uint32_t g_ojo_sentence_run_offsets[PLAYER_NUM_DIRS][OJO_SENTENCE_NUM_FRAMES];
extern const uint16_t *g_exvoto_runs;
extern uint32_t g_exvoto_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_exvoto_pray_stand_runs;
extern uint32_t g_exvoto_pray_stand_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_exvoto_pray_kneel_runs;
extern uint32_t g_exvoto_pray_kneel_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_exvoto_stand_up_runs;
extern uint32_t g_exvoto_stand_up_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_exvoto_bebe_runs;
extern uint32_t g_exvoto_bebe_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_abanderado_runs;
extern uint32_t g_abanderado_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];
extern const uint16_t *g_abanderado_point_runs;
extern uint32_t g_abanderado_point_run_offsets[PLAYER_NUM_DIRS][ABANDERADO_POINT_NUM_FRAMES];
extern const uint16_t *g_monaguillo_runs;
extern uint32_t g_monaguillo_run_offsets[PLAYER_NUM_DIRS][PLAYER_NUM_FRAMES];

// Fast indexed lookups:
extern const uint16_t *g_character_frames[NUM_CHARACTERS];
extern const uint32_t (* const g_character_frame_offsets[NUM_CHARACTERS])[PLAYER_NUM_FRAMES];
extern const uint8_t (* const g_character_frame_bounds[NUM_CHARACTERS])[PLAYER_NUM_FRAMES][4];
extern const uint8_t *g_character_shadow_masks[NUM_CHARACTERS];
extern const uint32_t (* const g_character_shadow_offsets[NUM_CHARACTERS])[PLAYER_NUM_FRAMES];
extern const uint8_t (* const g_character_shadow_bounds[NUM_CHARACTERS])[PLAYER_NUM_FRAMES][4];

static inline const uint16_t *character_frame_ptr(int char_id, int dir, int frame) {
    return g_character_frames[char_id] + g_character_frame_offsets[char_id][dir][frame];
}

extern const uint16_t *g_character_runs[NUM_CHARACTERS];
extern const uint32_t (* const g_character_run_offsets[NUM_CHARACTERS])[PLAYER_NUM_FRAMES];

static inline const uint16_t *character_runs_ptr(int char_id, int dir, int frame) {
    return g_character_runs[char_id] + g_character_run_offsets[char_id][dir][frame];
}

static inline const uint8_t *character_shadow_mask_ptr(int char_id, int dir, int frame) {
    return g_character_shadow_masks[char_id] + g_character_shadow_offsets[char_id][dir][frame];
}

#endif // PLAYER_SPRITE_INCLUDED
