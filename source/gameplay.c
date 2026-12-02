#include "gameplay.h"
#include "dmg_numbers.h"
#include "crashlog.h"
#include "encounters.h"
#include "boss.h"
#include "collision.h"
#include "modifiers.h"
#include "upgrades.h"
#include "sfx.h"
#include "lab_tuning.h"
#include "remate.h"
#include "arpg.h"
#include "arpg_inv.h"
#include "arpg_progress.h"
#include "weapons.h"
#include "glifo.h"
#include "allies.h"
#include <string.h>
#if ENCOUNTERS_PROTO
#include "encounters_act1.h"
#endif

// ---------------------------------------------------------------------------
// 1. Fixed-Point 8.8 Tuning Tables
// ---------------------------------------------------------------------------

ENEMY_TUNING_CONST EnemyTuning g_enemy_tuning[NUM_ENEMY_TYPES] = {
    [ENEMY_TYPE_NONE] = { 0 },
    [ENEMY_TYPE_CHARGER] = {
        .max_hp = 300,            // [TUNABLE-PLACEHOLDER] scale 100 = 1.0 (was 60): 2 sniper hits (150 each)
        .speed = 105,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: ~58% of the hero (181), so the player can break away and charge the beam
        .telegraph_duration = 45, // [TUNABLE-PLACEHOLDER] 0.75 s standing still and blinking before the lunge
        .charge_speed = 650,      // [TUNABLE-PLACEHOLDER] 8.8 fixed: ~2 x the hero (326), straight line
    },
    [ENEMY_TYPE_SHOOTER] = {
        .max_hp = 300,            // [TUNABLE-PLACEHOLDER] Ojo del Tribunal (DESIGN.md 17.2), scale 100 = 1.0: two sniper hits (150 each)
        .speed = 110,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: about a third of the hero's 326
        .attack_cooldown = 90,    // [TUNABLE-PLACEHOLDER] frames of cooldown after the sentence, then it closes in again
    },
    [ENEMY_TYPE_EXVOTO] = {
        .max_hp = 100,            // [TUNABLE-PLACEHOLDER] scale 100 = 1.0: dies to one sniper hit
        .speed = 130,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: ~40% of the hero's 326
        .attack_cooldown = 30,    // [TUNABLE-PLACEHOLDER] frames between bites
        .preferred_dist_max = 16, // [TUNABLE-PLACEHOLDER] melee range (ground px)
    },
    [ENEMY_TYPE_ABANDERADO] = {
        .max_hp = 1200,           // [TUNABLE-PLACEHOLDER] 8 charged sniper shots (150 each)
        .speed = 75,              // [TUNABLE-PLACEHOLDER] 8.8 fixed: slow patrol
        .attack_cooldown = ABANDERADO_SUMMON_FRAMES,
    },
    [ENEMY_TYPE_CAMPANERO] = {
        .max_hp = 3000,           // [TUNABLE-PLACEHOLDER] DESIGN.md 9: ~30 base rays
        .speed = 130,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: the Exvoto's pace (phase III drags the bell)
        .attack_cooldown = 60,    // [TUNABLE-PLACEHOLDER] frames between minor tolls
    },
    [ENEMY_TYPE_MONAGUILLO] = {
        .max_hp = 250,            // [TUNABLE-PLACEHOLDER] same rules as Exvoto: dies in one hit
        .speed = 130,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: slow prayer-walk
        .attack_cooldown = 30,    // [TUNABLE-PLACEHOLDER] frames between bites
        .preferred_dist_max = 16, // [TUNABLE-PLACEHOLDER] melee range (ground px)
    },
    // ---- Exvoto tiers (v3, walkthroughs/arpg-predemo §10) -----------------------------------------
    // Lives come from the rooms table (encounters_act1.c enc_init): Bebé x1 base, Párroco x4 base, Monja x2.
    [ENEMY_TYPE_BEBE] = {
        .max_hp = 50,             // [TUNABLE-PLACEHOLDER] swarm: dies in one hit (the ray does ARPG_RAY_DAMAGE)
        .speed = 160,             // [TUNABLE-PLACEHOLDER] a bit faster than the Exvoto's 130
        .attack_cooldown = 30,    // [TUNABLE-PLACEHOLDER] frames between bites
        .preferred_dist_max = 14, // [TUNABLE-PLACEHOLDER] melee range (ground px)
    },
    [ENEMY_TYPE_PARROCO] = {
        .max_hp = 1000,           // [TUNABLE-PLACEHOLDER] tank: a wall at level 1 (DESIGN.md 10)
        .speed = 105,             // [TUNABLE-PLACEHOLDER] heavier, below the Exvoto
        .attack_cooldown = 45,    // [TUNABLE-PLACEHOLDER] frames between blows (slower, harder hits)
        .preferred_dist_max = 20, // [TUNABLE-PLACEHOLDER] melee range (ground px), long arms
    },
    [ENEMY_TYPE_MONJA] = {
        .max_hp = 600,            // [TUNABLE-PLACEHOLDER] Super Monja: a wall at level 1 (DESIGN.md 10)
        .speed = 105,             // [TUNABLE-PLACEHOLDER] 8.8 fixed: she walks only when the group closes in
        .attack_cooldown = 40,    // [TUNABLE-PLACEHOLDER] frames between bites when forced to fight
        .preferred_dist_max = 16, // [TUNABLE-PLACEHOLDER] melee range (ground px)
    },
};

// ---------------------------------------------------------------------------
// 2. Deterministic Integer RNG (LCG)
// ---------------------------------------------------------------------------

static uint32_t s_rng_state = 123456789;

void rng_seed(uint32_t seed) {
    s_rng_state = seed ? seed : 1;
}

uint32_t rng_next(void) {
    s_rng_state = s_rng_state * 1664525u + 1013904223u;
    return s_rng_state;
}

int rng_range(int min, int max) {
    if (min >= max) return min;
    uint32_t r = rng_next();
    return min + (int)(r % (uint32_t)(max - min + 1));
}

// ---------------------------------------------------------------------------
// 3. Player State & Damage
// ---------------------------------------------------------------------------

PlayerState g_player_state;
int g_hitstop_frames = 0;
int g_arpg_level = 1;

static int s_mana_regen_timer = 0;

// L held past ARPG_L_HOLD_FRAMES: toggles the active spell (Rayo <-> Glifo) once the Glifo tome is equipped.
void arpg_on_l_hold(void) {
    if (!arpg_inv_has_spell(ARPG_SPELL_GLIFO)) return;
    g_arpg.spell = g_arpg.spell ? 0 : 1;
    weapons_cancel_aim();
    glifo_cancel_aim();
    sfx_play(SND_HEART_CHARGE, -1);
}

static int enemy_damage_base(int enemy_type) {
    switch (enemy_type) {
    case ENEMY_TYPE_EXVOTO:     return ARPG_DMG_EXVOTO;
    case ENEMY_TYPE_MONAGUILLO: return ARPG_DMG_MONAGUILLO;
    case ENEMY_TYPE_BEBE:       return ARPG_DMG_BEBE;
    case ENEMY_TYPE_PARROCO:    return ARPG_DMG_PARROCO;
    case ENEMY_TYPE_MONJA:      return ARPG_DMG_MONJA;
    case ENEMY_TYPE_CHARGER:    return ARPG_DMG_CIRENEO;
    case ENEMY_TYPE_SHOOTER:    return ARPG_DMG_OJO;
    case ENEMY_TYPE_ABANDERADO: return ARPG_DMG_ABANDERADO;
    case ENEMY_TYPE_CAMPANERO:  return ARPG_DMG_CAMPANERO;
    default:                    return ARPG_DMG_DEFAULT;
    }
}

int arpg_enemy_damage(int enemy_type) {
    return BAL_AT(dmg, enemy_type, enemy_damage_base(enemy_type));
}

int arpg_enemy_damage_of(const Enemy *e) {
    int d = arpg_enemy_damage(e->type);
#if ENCOUNTERS_PROTO
    if (enc_is_tomas(e)) return ARPG_TOMAS_CONTACT_DMG;       // don Tomás: his contact hurts a lot (DESIGN.md)
#endif
    if (e->home_flags & ENEMY_TIER2) d = d * BAL(tier2_dmg_pct, ARPG_TIER2_DAMAGE_PCT) / 100;
    return d;
}

void player_regen_mana(PlayerState *player) {
    if (!player || player->is_dead) return;
    if (player->mana >= player->max_mana) {
        s_mana_regen_timer = 0;
        return;
    }
    int denom = 100 + g_mods.mana_regen_pct;
    if (denom < 25) denom = 25;
    int period = (BAL(mana_regen_frames, ARPG_MANA_REGEN_FRAMES) * 100) / denom;
    if (period < 6) period = 6;
    if (++s_mana_regen_timer >= period) {
        s_mana_regen_timer = 0;
        player->mana++;
    }
}

void player_state_init(PlayerState *player) {
    if (!player) return;
    // g_mods.max_hp is already in life points (Vida and Bone Plate add 20 per heart).
    int full_hp = BAL(hero_hp_base, ARPG_HP_BASE) + (g_arpg_level - 1) * BAL(hero_hp_level, ARPG_HP_PER_LEVEL) + g_mods.max_hp;
    player->max_hp = upgrades_has_relic(RELIC_LLAGA) ? (full_hp + 1) / 2 : full_hp;
    if (player->max_hp < 1) player->max_hp = 1;
    player->hp = player->max_hp;
    player->max_mana = BAL(hero_mana_base, ARPG_MANA_BASE) + (g_arpg_level - 1) * BAL(hero_mana_level, ARPG_MANA_PER_LEVEL) + g_mods.max_mana;
    if (player->max_mana < 10) player->max_mana = 10;
    player->mana = player->max_mana;
    s_mana_regen_timer = 0;
    player->current_weapon = WEAPON_SNIPER;  // the sacred ray is the hero's only weapon (DESIGN-ROGUELIKE.md 6.9.1c)
    player->is_dead = 0;
    player->invuln_timer = 0;
}

int player_take_damage(PlayerState *player, int damage) {
#if SOUND_TEST
    // prueba-sonidos: the hero is invulnerable but the hurt sound still has to be heard (with the normal i-frames).
    if (player && !player->is_dead && player->god_mode && player->invuln_timer <= 0 && remate_invuln() <= 0) {
        player->invuln_timer = PLAYER_IFRAMES;
        sfx_play(SND_PLAYER_HURT, -1);
        return 0;
    }
#endif
    if (!player || player->is_dead || player->god_mode || player->invuln_timer > 0 || remate_invuln() > 0) return 0;
    player->hp -= damage;
    dmg_numbers_spawn_player(damage, DMG_NUM_PLAYER);
    player->invuln_timer = PLAYER_IFRAMES + g_mods.iframes;
    if (player->hp <= 0) {
        player->hp = 0;
        player->is_dead = 1;
        sfx_stop_charge();
    }
    weapons_player_hit();           // Corazon Flagelado (ignores a hit that kills)
#if ENCOUNTERS_PROTO
    enc_player_hit();
#endif
    sfx_play(SND_PLAYER_HURT, -1);
    return 1;
}

// Death that no invulnerability (i-frames, finisher, god mode) can stop: the Huida de Terror (Sor Leonor's touch, the clock at 0). 1 = it killed.
int player_force_death(PlayerState *player) {
    if (!player || player->is_dead) return 0;
    player->hp = 0;
    player->is_dead = 1;
    player->invuln_timer = 0;
    dmg_numbers_spawn_player(1, DMG_NUM_PLAYER);
    sfx_stop_charge();
    sfx_play(SND_PLAYER_HURT, -1);
    return 1;
}

int player_take_hit(PlayerState *player) {
    return player_take_damage(player, ARPG_DMG_DEFAULT);
}

// Párroco tier shove (v3): the hero is nudged back along the blow. The state lives here (not in PlayerState,
// whose layout the scenarios pin by offset) and is applied over a few frames by the main loop, sliding on walls.
static fixed s_push_vx, s_push_vy;
static int s_push_frames;

void player_apply_push(fixed vx, fixed vy, int frames) {
    if (frames <= 0) return;
    s_push_vx = vx;
    s_push_vy = vy;
    s_push_frames = frames;
}

int player_push_step(fixed *out_vx, fixed *out_vy) {
    if (s_push_frames <= 0) return 0;
    s_push_frames--;
    *out_vx = s_push_vx;
    *out_vy = s_push_vy;
    s_push_vx = (s_push_vx * 200) >> 8;      // ease out: it reads as a shove, not a slide
    s_push_vy = (s_push_vy * 200) >> 8;
    if (s_push_frames == 0) { s_push_vx = 0; s_push_vy = 0; }
    return 1;
}

// ---------------------------------------------------------------------------
// 4. Enemy Damage & Death
// ---------------------------------------------------------------------------

static EnemyDeathHook s_enemy_death_hook = NULL;
int g_death_phase = DEATH_ALL;

void enemy_set_death_hook(EnemyDeathHook hook) {
    s_enemy_death_hook = hook;
}

// Aviso de tambaleo diferido (~10 frames) para que el golpe que lo provoca se oiga antes. Sin asignaciones.
#define WOBBLE_CUE_DELAY 10
#define WOBBLE_CUE_SLOTS 8
static Enemy *s_wobble_cue_e[WOBBLE_CUE_SLOTS];
static int s_wobble_cue_t[WOBBLE_CUE_SLOTS];
int g_enemy_hit_silent = 0;      // 1 mientras se aplica un golpe del rayo: sin SND_ENEMY_HIT (lo tapa el disparo)

static void wobble_cue_schedule(Enemy *e) {
    for (int i = 0; i < WOBBLE_CUE_SLOTS; i++)
        if (s_wobble_cue_t[i] <= 0) { s_wobble_cue_e[i] = e; s_wobble_cue_t[i] = WOBBLE_CUE_DELAY; return; }
    sfx_play(SND_WOBBLE_CUE, TO_INT(e->x));
}

static void wobble_cue_update(void) {
    for (int i = 0; i < WOBBLE_CUE_SLOTS; i++) {
        if (s_wobble_cue_t[i] <= 0 || --s_wobble_cue_t[i] > 0) continue;
        Enemy *e = s_wobble_cue_e[i];
        if (e->active && e->hp > 0 && e->state == ENEMY_STATE_WOBBLE) sfx_play(SND_WOBBLE_CUE, TO_INT(e->x));
    }
}

extern Enemy g_enemies[];   // main.c

// Sentencia (Juicio, DESIGN.md 5): un sentenciado se tambalea con vida <= su umbral (REEL_PCT_DEFAULT % si no lo esta). Por casilla de
// g_enemies (sizeof(Enemy) no puede crecer: los escenarios leen la tabla por offset); caduca sola a los 10 s.
#define REEL_PCT_DEFAULT 25
#define SENTENCE_FRAMES 600
uint16_t g_enemy_sentence_t[MAX_GAMEPLAY_ENEMIES];     // frames left (0 = not sentenced); not static: scenarios read it by symbol
uint8_t g_enemy_burn_dps[MAX_GAMEPLAY_ENEMIES];        // damage per second of the fire a relic lit (0 = base); not static: scenarios read it by symbol
static uint8_t s_enemy_burn_carry[MAX_GAMEPLAY_ENEMIES];   // quarter points left over between fire ticks, so a second adds up to the exact figure
uint8_t g_enemy_sentence_pct[MAX_GAMEPLAY_ENEMIES];    // reel threshold while sentenced (% of max life)

void enemy_sentence(Enemy *e, int pct) {
    const int slot = (int)(e - g_enemies);
    if (slot < 0 || slot >= MAX_GAMEPLAY_ENEMIES || pct <= REEL_PCT_DEFAULT || enemy_is_leonor(e)) return;   // Sor Leonor in the escape: nothing sentences her
    g_enemy_sentence_t[slot] = SENTENCE_FRAMES;
    if (pct > 100) pct = 100;
    if (pct > g_enemy_sentence_pct[slot]) g_enemy_sentence_pct[slot] = (uint8_t)pct;
}

void enemy_sentence_update(const Enemy *enemies, int max_enemies) {
    const int n = max_enemies < MAX_GAMEPLAY_ENEMIES ? max_enemies : MAX_GAMEPLAY_ENEMIES;
    for (int i = 0; i < n; i++) {
        if (!g_enemy_sentence_t[i]) continue;
        if (!enemies[i].active || enemies[i].hp <= 0 || --g_enemy_sentence_t[i] == 0) { g_enemy_sentence_t[i] = 0; g_enemy_sentence_pct[i] = 0; }
    }
}

void enemy_sentence_clear(void) {   // room reset: also the per-enemy burn figure
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) g_enemy_burn_dps[i] = 0;
    for (int i = 0; i < MAX_GAMEPLAY_ENEMIES; i++) { g_enemy_sentence_t[i] = 0; g_enemy_sentence_pct[i] = 0; }
}

static int reel_pct(int slot) {
    return (slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && g_enemy_sentence_t[slot]) ? (int)g_enemy_sentence_pct[slot] : REEL_PCT_DEFAULT;
}
#if ENCOUNTERS_PROTO
// Don Tomas (the Parroco of the Capilla del parroco). Enemy.kneel is his stage: 0 fighting, 1 kneeling, 2 got up after the lucid
// scene (then he is a normal reeling enemy and the finisher kills him). Returns 1 when the blow is swallowed here.
static int tomas_takes_blow(Enemy *e, int damage) {
    if (!enc_is_tomas(e) || e->kneel >= 2) return 0;
    if (e->state == ENEMY_STATE_KNEEL) return 1;                // kneeling: no blow lands, no damage, no hit sound
    if (remate_killing() || (e->hp - damage) * 4 > e->max_hp) return 0;
    // This blow takes him to the reel threshold (or to zero): he does not die, he kneels at a quarter of his life.
    dmg_numbers_spawn(e->x, e->y - TO_FIXED(16), damage, DMG_NUM_NORMAL);
    if (e->hp * 4 > e->max_hp) e->hp = e->max_hp / 4 > 0 ? e->max_hp / 4 : 1;
    e->kneel = 1;
    e->state = ENEMY_STATE_KNEEL;
    e->state_timer = 0;
    e->char_id = CHAR_PARROCO_KNEEL;                    // his own kneeling pose (exvoto_parroco_pray_kneel)
    e->frame = 0;
    e->anim_timer = 0;
    e->hit_timer = 0;
    e->aim_px = e->aim_py = 0;
    sfx_play(SND_WOBBLE_CUE, TO_INT(e->x));
    return 1;
}
#endif

#ifdef DAMAGE_TRACE
// Debug build only (build-project.ps1 -Define DAMAGE_TRACE=1): who hurts whom. [0] = calls; then 16 callers of 4 words {return address of the
// enemy_hit / enemy_hit_quiet call, hits on foes, hits on allies, bit per victim type (BEBE = bit 6)}; decode the address with addr2line on the ELF.
volatile uint32_t g_dmg_trace[1 + 16 * 4];
volatile uint32_t g_ign_trace[2];   // last caller of burn_ignite_src and how many times it was called
static uint32_t s_dmg_caller;
#endif
static void enemy_damage(Enemy *e, int damage, fixed hit_vx, fixed hit_vy, int quiet) {
    if (!e || !e->active || e->hp <= 0 || e->state == ENEMY_STATE_EMERGE || e->state == ENEMY_STATE_REMATE) return;
#ifdef DAMAGE_TRACE
    {
        const int sl = (int)(e - g_enemies);
        const uint32_t ra = s_dmg_caller;
        const int ally = sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[sl];
        g_dmg_trace[0]++;
        for (int k = 0; k < 16; k++) {
            volatile uint32_t *r = &g_dmg_trace[1 + k * 4];
            if (r[0] == 0) r[0] = ra;
            if (r[0] != ra) continue;
            r[ally ? 2 : 1]++;
            r[3] |= 1u << (uint32_t)e->type;
            break;
        }
    }
#endif
#if ENCOUNTERS_PROTO
    if (enemy_is_leonor(e)) return;              // Sor Leonor of the Huida de Terror: nothing hurts her (rays, punches, Glifo, fire, blasts)
    if (enc_anselmo_bounces(e)) {                // Padre Anselmo while a farol burns: the blow rebounds (spark and hit sound, no damage, no number)
        if (!quiet) { e->hit_timer = 8; if (!g_enemy_hit_silent) sfx_play(SND_ENEMY_HIT, TO_INT(e->x)); }
        return;
    }
    if (boss_blocks_damage(e)) return;           // the invulnerable second of a phase change (DESIGN.md 17.4.7)
    if (tomas_takes_blow(e, damage)) return;     // don Tomas never dies in combat: he kneels at the reel threshold (DESIGN.md)
    if (quiet && enc_voto_spares(e) && e->hp - damage < 1) { damage = e->hp - 1; if (damage <= 0) return; }   // Voto de Abstencion: burns and Cilicio do not kill
#endif
    e->hp -= damage;
    dmg_numbers_spawn(e->x, e->y - TO_FIXED(16), damage, quiet ? DMG_NUM_DOT : DMG_NUM_NORMAL);
    if (!quiet) {
        e->hit_timer = e->type == ENEMY_TYPE_MONAGUILLO ? ARPG_MONAGUILLO_STUN_FRAMES : 8;
        int hitstop = e->hp <= 0 ? 4 : 3;
        if (g_hitstop_frames < hitstop) g_hitstop_frames = hitstop;
    }
    CRASH_MARK(e->hp <= 0 ? CL_ENEMY_KILL : CL_ENEMY_HIT, e->type, e->hp <= 0 ? e->char_id : e->hp);
    if (e->hp <= 0) {
        { const int sl = (int)(e - g_enemies); if (sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES) { g_enemy_sentence_t[sl] = 0; g_enemy_sentence_pct[sl] = 0; g_enemy_burn_dps[sl] = 0; } }   // a new enemy in this slot must not inherit the sentence
        // A finisher kill has its own sound (remate.c cues): no generic death sound on top.
        if (!quiet && !remate_killing()) sfx_play(SND_ENEMY_DEATH, TO_INT(e->x));
        if (e->suspend_req) {
            // Viatico: counts as dead now (pack), but stays inert and in place for SUSPEND_FRAMES; the death
            // animation plays when enemy_suspend_update ends it. hp <= 0 keeps every weapon from hitting it again.
            e->suspend_req = 0;
            g_death_phase = DEATH_BOOKKEEPING;
            if (s_enemy_death_hook) s_enemy_death_hook(e, hit_vx, hit_vy);
            g_death_phase = DEATH_ALL;
            e->state = ENEMY_STATE_SUSPENDED;
            e->suspend_timer = SUSPEND_FRAMES;
            e->knock_vx = hit_vx;
            e->knock_vy = hit_vy;
            e->stun_timer = 0;
            e->hit_timer = 0;
            encounters_record_kill(&g_encounter_mgr, e->pack, e->x, e->y);
            return;
        }
        if (s_enemy_death_hook) s_enemy_death_hook(e, hit_vx, hit_vy);
        e->active = 0;
        e->state = ENEMY_STATE_DEAD;
        encounters_record_kill(&g_encounter_mgr, e->pack, e->x, e->y);
#ifdef DEBUG
        char msg[64];
        snprintf(msg, sizeof(msg), "ENEMY_KILL type=%d hp=0", e->type);
        nocashMessage(msg);
#endif
    } else {
        // The praying nun (Monja de cera) is frail: any hit cuts the prayer and the heal and makes her reel (DESIGN.md).
        // Whatever her pack does (praying awake, asleep, or fighting alone as the last one) the first hit reels her; a plain Exvoto does not.
        const int nun = e->type == ENEMY_TYPE_EXVOTO && ((e->home_flags & ENEMY_HOME_NUN) || (e->state == ENEMY_STATE_PRAY && e->beam_len == 2));
        const int nun_praying = !quiet && nun && (e->state == ENEMY_STATE_PRAY || e->state == ENEMY_STATE_RISE || e->state == ENEMY_STATE_CHASE || e->state == ENEMY_STATE_ATTACK);
        // Burn ticks, blasts and bites (quiet) also leave it reeling; an ally never reels (it is not a finisher target).
        const int slot = (int)(e - g_enemies);
        const int ally = slot >= 0 && slot < MAX_GAMEPLAY_ENEMIES && g_enemy_ally[slot];
        // Tambaleo solo por vida baja (DESIGN.md 2): ningun golpe lo provoca por si solo; el enemigo se
        // tambalea al quedarle un 25 % de vida o menos (o el umbral de su Sentencia), le de lo que le de (rayo, punetazo, zona/quemadura).
        const int reel = reel_pct(slot);
        if ((e->type == ENEMY_TYPE_EXVOTO || e->type == ENEMY_TYPE_CHARGER || e->type == ENEMY_TYPE_SHOOTER ||
             e->type == ENEMY_TYPE_BEBE || e->type == ENEMY_TYPE_PARROCO ||
             e->type == ENEMY_TYPE_MONJA || e->type == ENEMY_TYPE_MONAGUILLO) &&
            !ally && ((e->hp * 100 <= e->max_hp * reel && (!quiet || (e->hp + damage) * 100 > e->max_hp * reel)) || nun_praying) &&   // silent damage reels only on crossing the threshold: no re-reel loop
            (e->state == ENEMY_STATE_CHASE || e->state == ENEMY_STATE_ATTACK ||
             e->state == ENEMY_STATE_TELEGRAPH || e->state == ENEMY_STATE_CHARGE ||
             e->state == ENEMY_STATE_RECOVER || e->state == ENEMY_STATE_STUNNED ||
             e->state == ENEMY_STATE_TRACK || e->state == ENEMY_STATE_LOCK || e->state == ENEMY_STATE_SENTENCE ||
             e->state == ENEMY_STATE_COOLDOWN || e->state == ENEMY_STATE_POSITION ||
             e->state == ENEMY_STATE_WOBBLE ||
             (nun && (e->state == ENEMY_STATE_PRAY || e->state == ENEMY_STATE_RISE)))) {   // the nun reels too, praying (any state of her pack) or rising
            if (e->state == ENEMY_STATE_PRAY || e->state == ENEMY_STATE_RISE) {   // the praying (or rising) nun gets up reeling: no prayer, no heal, walk sheet
                e->char_id = enemy_type_char_id(e->type);
                e->gesture = 0;
                e->strafe_dir = 0;
                e->frame = 0;
                e->anim_timer = 0;
            }
            if (e->state != ENEMY_STATE_WOBBLE) {
                e->state_timer = REMATE_WOBBLE_FRAMES;   // low life: it reels
                e->gesture = 0;
                wobble_cue_schedule(e);
            }
            e->state = ENEMY_STATE_WOBBLE;
            e->home_flags &= (uint8_t)~ENEMY_HOME_NUN;           // only her first hit reels her at any life; afterwards the usual threshold
            e->aim_px = e->aim_py = 0;                          // a dodge or charge in progress is cancelled
        }
        if (!quiet) {
            if (!g_enemy_hit_silent) sfx_play(SND_ENEMY_HIT, TO_INT(e->x));
#ifdef DEBUG
            char msg[64];
            snprintf(msg, sizeof(msg), "ENEMY_HIT type=%d hp=%d", e->type, e->hp);
            nocashMessage(msg);
#endif
        }
    }
}

// Once a frame: ends the suspended deaths (Viatico): the death animation plays now, the bookkeeping already ran.
void enemy_suspend_update(Enemy *enemies, int max_enemies) {
    wobble_cue_update();
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->active || e->state != ENEMY_STATE_SUSPENDED || (e->home_flags & ENEMY_HOME_SHELL)) continue;
        if (e->suspend_timer > 0) e->suspend_timer--;
        if (e->suspend_timer > 0) continue;
        g_death_phase = DEATH_VISUALS;
        if (s_enemy_death_hook) s_enemy_death_hook(e, e->knock_vx, e->knock_vy);
        g_death_phase = DEATH_ALL;
        e->active = 0;
        e->state = ENEMY_STATE_DEAD;
    }
}

void enemy_hit(Enemy *e, int damage, fixed hit_vx, fixed hit_vy) {
#ifdef DAMAGE_TRACE
    s_dmg_caller = (uint32_t)__builtin_return_address(0);
#endif
    enemy_damage(e, damage, hit_vx, hit_vy, 0);
}

void enemy_hit_quiet(Enemy *e, int damage) {
#ifdef DAMAGE_TRACE
    s_dmg_caller = (uint32_t)__builtin_return_address(0);
#endif
    enemy_damage(e, damage, 0, 0, 1);
}

void enemy_expire(Enemy *e) {
    if (!e || !e->active || e->hp <= 0) return;
    e->hp = 0;
    { const int sl = (int)(e - g_enemies); if (sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES) { g_enemy_burn_dps[sl] = 0; g_enemy_sentence_t[sl] = 0; g_enemy_sentence_pct[sl] = 0; } }
    if (s_enemy_death_hook) s_enemy_death_hook(e, 0, 0);
    e->active = 0;
    e->state = ENEMY_STATE_DEAD;
}

// ---------------------------------------------------------------------------
// Quemado (DESIGN-ROGUELIKE.md 6.12.2, 6.12.10)
// ---------------------------------------------------------------------------

// Llama Votiva / Cilicio: the figure of the relic (pts/s) is the damage of the fire THEY light, per enemy, in a side array
// (sizeof(Enemy) is fixed). Other burns (Quemadura lines, Pira...) keep BURN_BASE_DPS.
void burn_ignite_src(Enemy *e, int dps) {
#ifdef DAMAGE_TRACE
    g_ign_trace[0] = (uint32_t)__builtin_return_address(0);
    g_ign_trace[1]++;
#endif
    burn_ignite(e);
    const int slot = (int)(e - g_enemies);
    if (!e->burning || slot < 0 || slot >= MAX_GAMEPLAY_ENEMIES || dps <= 0) return;
    if (dps > 255) dps = 255;
    if (dps > g_enemy_burn_dps[slot]) g_enemy_burn_dps[slot] = (uint8_t)dps;
}

void burn_ignite(Enemy *e) {
    if (!e || !e->active || e->hp <= 0 || e->state == ENEMY_STATE_EMERGE || enemy_is_leonor(e)) return;   // Sor Leonor does not burn
#if ENCOUNTERS_PROTO
    if (enc_anselmo_bounces(e)) return;           // the fire does not take on an untouchable Anselmo
#endif
    if (!e->burning) {
        e->burn_tick = 0;
        const int sl = (int)(e - g_enemies);
        if (sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES) s_enemy_burn_carry[sl] = 0;
    }
    e->burning = 1;
    e->burn_timer = (uint16_t)(BURN_BASE_FRAMES + g_mods.burn_dur_bonus);   // every ignition renews it
}

void burn_clear(Enemy *e) {
    { const int sl = (int)(e - g_enemies); if (sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES) g_enemy_burn_dps[sl] = 0; }
    e->burning = 0;
    e->burn_timer = 0;
    e->burn_tick = 0;
}

// Once a frame, outside the AI (the off-screen LOD runs the AI every other frame). Kills by fire go
// through the quiet path, so the death hook (Martirio) still runs without hit stop or sounds.
void burn_update(Enemy *enemies, int max_enemies) {
    for (int i = 0; i < max_enemies; i++) {
        Enemy *e = &enemies[i];
        if (!e->burning) continue;
        if (!e->active || e->hp <= 0) { burn_clear(e); continue; }
        if (e->burn_timer > 0) e->burn_timer--;
        if (e->burn_timer == 0) { burn_clear(e); continue; }
        if (++e->burn_tick >= BURN_TICK_FRAMES) {
            e->burn_tick = 0;
            int pts = BURN_BASE_DPS;                  // 4 ticks per second (BURN_TICK_FRAMES 15)
            const int sl = (int)(e - g_enemies);
            const int tracked = sl >= 0 && sl < MAX_GAMEPLAY_ENEMIES;
            if (tracked && g_enemy_burn_dps[sl] > pts) pts = g_enemy_burn_dps[sl];
            pts = upgrades_fire_damage(pts);          // bonuses on the per-second figure: on a quarter tick the decimals ate them
            if (tracked) {
                pts += s_enemy_burn_carry[sl];
                s_enemy_burn_carry[sl] = (uint8_t)(pts & 3);
            }
            if (pts >> 2) enemy_hit_quiet(e, pts >> 2);
        }
    }
}
