#ifndef ARPG_H
#define ARPG_H

// Pre-demo ARPG prototype (DESIGN.md section 7). Every number here is a [TUNABLE-PLACEHOLDER].

#include "gameplay.h"
#include "arpg_balance.h"   // BAL(): the balance loop's overrides (arpg-bot variant only; a plain constant otherwise)

// Hero life is in points (not hearts): base plus per level.
#define ARPG_HP_BASE 100            // [TUNABLE-PLACEHOLDER] life at level 1
#define ARPG_HP_PER_LEVEL 40        // [TUNABLE-PLACEHOLDER] life gained per level
// Mana: spent by spells, regenerated slowly.
#define ARPG_MANA_BASE 60           // [TUNABLE-PLACEHOLDER] mana at level 1
#define ARPG_MANA_PER_LEVEL 10       // [TUNABLE-PLACEHOLDER] mana gained per level
#define ARPG_MANA_REGEN_FRAMES 30   // [TUNABLE-PLACEHOLDER] 1 mana every N frames (slow on purpose: mana comes from executions, DESIGN.md)

// Damage the hero takes per hit, by enemy type.
#define ARPG_DMG_EXVOTO 16          // [TUNABLE-PLACEHOLDER]
#define ARPG_DMG_MONAGUILLO 16      // [TUNABLE-PLACEHOLDER]
#define ARPG_DMG_BEBE 8             // [TUNABLE-PLACEHOLDER] swarm tier: weak individually, dangerous in numbers
#define ARPG_DMG_PARROCO 70         // [TUNABLE-PLACEHOLDER] tank tier: hits harder than the Exvoto (15)
#define ARPG_GUARD_DIST 70          // [TUNABLE-PLACEHOLDER] ground px from the hero where a bodyguard (Monaguillo, PÃ¡rroco) stands in the line of fire
#define ARPG_GUARD_SPEED_X 6        // [TUNABLE-PLACEHOLDER] a bodyguard runs to the line at this multiple of its walking speed
#define ARPG_GUARD_BODY_HALF 12    // [TUNABLE-PLACEHOLDER] ground px: half a body; the escorting Monaguillo stops two of these in front of his ally and queues a pair apart
#define ARPG_ESCORT_SIDE_PCT 150   // [TUNABLE-PLACEHOLDER] % of his pace at which an escorting Monaguillo steps sideways back onto the line hero -> ally
#define ARPG_MONAGUILLO_STUN_FRAMES 30 // [TUNABLE-PLACEHOLDER] frames a hero's blow stuns a Monaguillo (no bite, no walk, no escort)
#define ARPG_MONAGUILLO_SHOVE_PX 18    // [TUNABLE-PLACEHOLDER] ground px the blow shoves him sideways over those frames, away from his ally
#define ARPG_GUARD_LINE_TOL 6       // [TUNABLE-PLACEHOLDER] ground px of sideways slack that count as "on the line" for the advancing Monaguillo
#define ARPG_PARROCO_FLASH_FRAMES 5 // [TUNABLE-PLACEHOLDER] frames the PÃ¡rroco's body flashes wax-white when the ray breaks on it
#define ARPG_SMONJA_GLIFO_SPEED 768 // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame of the SÃºper Monja's dash out of a glifo (3 px/frame)
#define ARPG_SMONJA_GLIFO_REACT 10  // [TUNABLE-PLACEHOLDER] frames she stays still after the glifo lands, before dashing out
#define ARPG_SMONJA_GLIFO_MARGIN 14 // [TUNABLE-PLACEHOLDER] ground px past the glifo's edge she keeps running to
#define ARPG_DMG_MONJA 10           // [TUNABLE-PLACEHOLDER] support tier: her blow is weak when cornered
#define ARPG_DMG_CIRENEO 36         // [TUNABLE-PLACEHOLDER] ENEMY_TYPE_CHARGER
#define ARPG_DMG_OJO 30             // [TUNABLE-PLACEHOLDER] ENEMY_TYPE_SHOOTER (difficulty pass 2026-12-01: back to 30; i-frames are now 30)
#define ARPG_OJO_SENTENCE_PCT 20    // % of the hero's max life one Ojo sentence takes (DESIGN.md 10; ARPG_DMG_OJO stays only as the damage to raised allies)
#define ARPG_DMG_ABANDERADO 25      // [TUNABLE-PLACEHOLDER]
#define ARPG_DMG_CAMPANERO 25       // [TUNABLE-PLACEHOLDER] contact damage of the Campanero (DESIGN.md 9)
#define ARPG_DMG_CAMPANERO_TOQUE 30 // [TUNABLE-PLACEHOLDER] the major toll's ring on the hero
#define ARPG_DMG_DEFAULT 20         // [TUNABLE-PLACEHOLDER] any other source

// Exvoto tiers (v3, walkthroughs/arpg-predemo Â§10).
#define ARPG_BEBE_SPEED_BONUS_PCT 23    // [TUNABLE-PLACEHOLDER] % faster than the Exvoto (130 -> ~160 in 8.8)
#define ARPG_PARROCO_PUNCH_MULT 5       // [TUNABLE-PLACEHOLDER] punch damage x this against the Parroco only (immune to the Ray; DESIGN.md)
// Don Tomás (miniboss of the Capilla del párroco, DESIGN.md «Don Tomás en guardia», «Mazazo y ventana»): in guard the punches bounce
// (0 damage), contact hurts a lot; at ARPG_TOMAS_AVISO_DIST he stops and raises both arms (AVISO), swings (MAZAZO) and stays open (ABIERTO).
#define ARPG_TOMAS_CONTACT_DMG 45       // [TUNABLE-PLACEHOLDER] his contact in guard (the other Párrocos: ARPG_DMG_PARROCO)
#define ARPG_TOMAS_MAZAZO_DMG 70        // [TUNABLE-PLACEHOLDER] the smash, one hit
#define ARPG_TOMAS_AVISO_DIST 40        // [TUNABLE-PLACEHOLDER] ground px: from here (and beyond contact range) he stops and warns
#define ARPG_TOMAS_AVISO_FRAMES 36      // [TUNABLE-PLACEHOLDER] still, arms rising and trembling (0.6 s); a punch does not cancel it
#define ARPG_TOMAS_MAZAZO_FRAMES 12     // [TUNABLE-PLACEHOLDER] the smash state: ARPG_TOMAS_SWING_FRAMES of swing, then the blow lands, then holds
#define ARPG_TOMAS_SWING_FRAMES 5       // [TUNABLE-PLACEHOLDER] frames before the blow lands (pose 4); the damage is dealt on the first frame of pose 5
#define ARPG_TOMAS_MAZAZO_REACH 30      // [TUNABLE-PLACEHOLDER] ground px: the blow reaches this far (contact range is 20)
#define ARPG_TOMAS_ABIERTO_FRAMES 60    // [TUNABLE-PLACEHOLDER] open window after the smash (1 s): the punches land (x ARPG_PARROCO_PUNCH_MULT)
#define ARPG_TOMAS_HIDE_Y 268           // [TUNABLE-PLACEHOLDER] ground px above the south edge of the Capilla: the row where the Monaguillos shelter, in front of the altar
#define ARPG_TOMAS_HIDE_GAP 40          // [TUNABLE-PLACEHOLDER] ground px between sheltering Monaguillos
#define ARPG_PARROCO_HP_X 4             // [TUNABLE-PLACEHOLDER] life multiplier over the Exvoto base
#define ARPG_MONJA_HP_X 2               // [TUNABLE-PLACEHOLDER] life multiplier over the Exvoto base
// Super Monja (ENEMY_TYPE_MONJA): stays behind her group praying; while she prays the Exvoto family around her
// (not herself) recovers life and walks faster.
#define ARPG_MONJA_PRAY_RADIUS 64       // [TUNABLE-PLACEHOLDER] ground px: allies inside this circle are healed and hasted
#define ARPG_MONJA_HEAL_PCT 5           // [TUNABLE-PLACEHOLDER] % of the target's max life restored per second
#define ARPG_MONJA_HEAL_PERIOD 60       // [TUNABLE-PLACEHOLDER] frames between heals (60 = once a second at 60 FPS)
#define ARPG_MONJA_HASTE_PCT 50         // [TUNABLE-PLACEHOLDER] % faster walking for allies in the radius (attacks unchanged); also the possessed spiders
// Possession (DESIGN s5, "Aura de posesiÃ³n"): the Exvoto and the Monaguillo inside a living SÃºper Monja's radius turn
// into spiders (transition, then the scuttling walk, hasted) and get up again (transition played backwards) when they leave.
#define ARPG_SMONJA_POSSESS_RADIUS 96   // [TUNABLE-PLACEHOLDER] ground px (dy counts double): they are possessed inside this circle
#define ARPG_SMONJA_POSSESS_HYST 16     // [TUNABLE-PLACEHOLDER] ground px: they are released only beyond RADIUS + this (no flicker at the edge)
// Huida de Terror (M5, DESIGN.md 7: Sor Leonor): tuning of the escape. All of it is read by encounters_act1.c (witnesses, clock) and enemy_ai.c (Leonor).
#define ARPG_HUIDA_FRAMES 9000          // [TUNABLE-PLACEHOLDER] the clock: 2:30 at 60 FPS, paused while the game is (maps, menus, scenes)
#define ARPG_HUIDA_LEO_DELAY 60         // [TUNABLE-PLACEHOLDER] frames after the hero lands in a room until Leonor comes through the same door (1 s)
#define ARPG_HUIDA_WITNESS_R 48         // [TUNABLE-PLACEHOLDER] ground px (dy counts double): a witness turns into a spider when Leonor passes this close
#define ARPG_HUIDA_SPIDER_MAX 8         // [TUNABLE-PLACEHOLDER] spiders alive at once; a ninth recycles the one farthest from the hero
#define ARPG_HUIDA_RECYCLE_MIN 96       // [TUNABLE-PLACEHOLDER] ground px: only a spider this far from the hero is recycled (otherwise the new one waits)
#define ARPG_LEONOR_HUIDA_SPEED 576     // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame of Leonor chasing (2.25 px/frame; the hero walks 652 = 2.55)
#define ARPG_LEONOR_CONTACT_R 48        // [TUNABLE-PLACEHOLDER] ground px (dy counts double; the hero body keeps her 30-42 away): her touch kills the hero
#define ARPG_BITE_WARN_FRAMES 14        // [TUNABLE-PLACEHOLDER] frames a melee enemy trembles before biting; a hit cancels the bite
#define ARPG_MONJA_KEEP_FLEE 60         // [TUNABLE-PLACEHOLDER] ground px: hero closer than this makes her walk away
#define ARPG_MONJA_KEEP_FLEE_STOP 90    // [TUNABLE-PLACEHOLDER] ground px: she stops fleeing (and prays) from this distance
#define ARPG_MONJA_KEEP_FAR 115         // [TUNABLE-PLACEHOLDER] ground px: hero farther than this makes her walk closer
#define ARPG_MONJA_KEEP_FAR_STOP 100    // [TUNABLE-PLACEHOLDER] ground px: she stops approaching (and prays) from this distance
#define ARPG_EXVOTO_HEAL_PCT 5          // [TUNABLE-PLACEHOLDER] Monja de cera praying at a post (Capilla del parroco): % of max life healed per pulse (ARPG_EXVOTO_HEAL_PERIOD) to the Exvoto family around her
#define ARPG_MONJA_HP 60                // [TUNABLE-PLACEHOLDER] praying wax nun (Monja curandera) life; the plain Exvoto keeps ENC_HP_EXVOTO
#define ARPG_EXVOTO_HEAL_RADIUS 160     // [TUNABLE-PLACEHOLDER] ground px of that heal (dy counts double; was 80)
#define ARPG_EXVOTO_HEAL_PERIOD 20      // [TUNABLE-PLACEHOLDER] frames between her heals (3 a second; was 60)
#define ARPG_EXVOTO_FOLLOW_PCT 80       // [TUNABLE-PLACEHOLDER] % of the Exvoto's speed at which she walks after her pack while praying
#define ARPG_EXVOTO_FOLLOW_START 48     // [TUNABLE-PLACEHOLDER] ground px from the pack centre beyond which she starts following
#define ARPG_EXVOTO_FOLLOW_STOP 24      // [TUNABLE-PLACEHOLDER] ground px from the pack centre at which she stops
#define ARPG_MONJA_PRAYS 0              // 1 = the old prayer (heal + haste + placement); 0 = Super Monja: circles, kites and charges (ARPG_SMONJA_*)
// Super Monja (DESIGN s5): circles at mid distance, kites at punching range, charges now and then.
#define ARPG_SMONJA_RING_NEAR 80        // [TUNABLE-PLACEHOLDER] ground px: closer than this (but outside KITE) she backs off
#define ARPG_SMONJA_RING_FAR 120        // [TUNABLE-PLACEHOLDER] ground px: farther than this she closes in; between, she orbits
#define ARPG_SMONJA_KITE_DIST 40        // [TUNABLE-PLACEHOLDER] ground px: punching range, she backs off at once (until RING_NEAR)
#define ARPG_SMONJA_KITE_SPEED 512      // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame of the backward retreat (2 px/frame; the hero walks ~0.7)
#define ARPG_SMONJA_CHARGE_CD_MIN 120   // [TUNABLE-PLACEHOLDER] frames between charges (min, 2 s)
#define ARPG_SMONJA_CHARGE_CD_MAX 180   // [TUNABLE-PLACEHOLDER] frames between charges (max, 3 s)
#define ARPG_SMONJA_CHARGE_MAX_DIST 200 // [TUNABLE-PLACEHOLDER] ground px: she only warns when the hero is within this
#define ARPG_SMONJA_WARN_FRAMES 30      // [TUNABLE-PLACEHOLDER] still and trembling before the charge (0.5 s)
#define ARPG_SMONJA_CHARGE_SPEED 768    // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame of the charge (3 px/frame)
#define ARPG_SMONJA_CHARGE_FRAMES 48    // [TUNABLE-PLACEHOLDER] max frames of the charge (~144 ground px) if it touches nothing
#define ARPG_SMONJA_HIT_RADIUS 16       // [TUNABLE-PLACEHOLDER] ground px: the headbutt lands (and the charge stops) inside this
#define ARPG_SMONJA_CHARGE_LOCK_DIST 90 // [TUNABLE-PLACEHOLDER] ground px: the charge steers after the hero until this close, then locks its heading
#define ARPG_SMONJA_CHARGE_STEER 2      // [TUNABLE-PLACEHOLDER] steering sharpness: heading = (heading * (2^N - 1) + toward hero) / 2^N each frame
#define ARPG_SMONJA_CHARGE_DAMAGE 30    // [TUNABLE-PLACEHOLDER] damage of the charge
#define ARPG_SMONJA_RECOVER_FRAMES 9    // [TUNABLE-PLACEHOLDER] still after the headbutt / end of the charge: her weak moment
#define ARPG_SMONJA_BOUNCE_SPEED 640    // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame of the bounce back (2.5 px/frame)
#define ARPG_SMONJA_BOUNCE_DIST 90      // [TUNABLE-PLACEHOLDER] ground px from the hero where the bounce ends (ring distance)
#define ARPG_SMONJA_BOUNCE_FRAMES 40    // [TUNABLE-PLACEHOLDER] max frames of the bounce (wall or far hero cut it)
// Monjarana scuttle (her walk when she repositions): fast bursts and dead stops, zigzag.
#define ARPG_MONJA_BURST_MIN 6          // [TUNABLE-PLACEHOLDER] game frames of one burst (min)
#define ARPG_MONJA_BURST_MAX 12         // [TUNABLE-PLACEHOLDER] game frames of one burst (max)
#define ARPG_MONJA_BURST_SPEED 384      // [TUNABLE-PLACEHOLDER] 8.8 ground px/frame during a burst (384 = 1.5 px/frame)
#define ARPG_MONJA_PAUSE_MIN 4          // [TUNABLE-PLACEHOLDER] frames standing still between bursts (min)
#define ARPG_MONJA_PAUSE_MAX 14         // [TUNABLE-PLACEHOLDER] frames standing still between bursts (max)
#define ARPG_MONJA_BACKSTEP_ONE_IN 5    // [TUNABLE-PLACEHOLDER] 1 burst in N is a small sideways step back

// Life restored by one heal pickup (what an old one-heart heal now gives).
#define ARPG_HEAL_PICKUP 20         // [TUNABLE-PLACEHOLDER]

// Sacred ray: mana per shot and damage per hit (was 150).
#define ARPG_RAY_COST 15            // [TUNABLE-PLACEHOLDER] base mana per shot; the equipped Ray relics add their power (arpg_inv_ray_cost)
#define ARPG_RAY_COST_MIN 8         // floor of the cost with the "Coste" line
#define ARPG_COST_PER_POWER 20      // points of % of a relic's lines (Damage, Charge, Range, Radius, Wait) per +1 mana of cost
#define ARPG_RAY_DAMAGE 100         // [TUNABLE-PLACEHOLDER] damage per ray hit

// Punch: short tap of L when there is no reeling enemy to finish.
#define ARPG_PUNCH_RANGE 28         // [TUNABLE-PLACEHOLDER] ground px
#define ARPG_PUNCH_COOLDOWN 24      // [TUNABLE-PLACEHOLDER] frames between punches
#define ARPG_L_HOLD_FRAMES 5        // [TUNABLE-PLACEHOLDER] an L press held this long is a hold, not a tap (opens the radial)

// Remate drops: chance in percent and amount restored by each orb.
#define ARPG_REMATE_HP_CHANCE 60    // [TUNABLE-PLACEHOLDER] %
#define ARPG_REMATE_HP 20           // [TUNABLE-PLACEHOLDER] life per health orb
#define ARPG_REMATE_MANA_CHANCE 75  // [TUNABLE-PLACEHOLDER] %
#define ARPG_REMATE_MANA 25         // [TUNABLE-PLACEHOLDER] mana per mana orb
// The finisher always restores (DESIGN.md 2): a % of the max life and of the max mana, no roll. The orbs of chests keep ARPG_REMATE_HP / MANA above.
#define ARPG_REMATE_HP_PCT 12       // % of max life per finisher
#define ARPG_REMATE_MANA_PCT 25     // % of max mana per finisher
#define ARPG_PICKUP_MAGNET 36       // [TUNABLE-PLACEHOLDER] ground px: orbs this close fly to the hero

// Experience (DESIGN.md Â§1): what a death is worth, granted directly on the kill.
#define ARPG_XP_BEBE 1              // [TUNABLE-PLACEHOLDER] xp per threat (DESIGN.md 7),
#define ARPG_XP_MONAGUILLO 2
#define ARPG_XP_EXVOTO 3            // the wax nun
#define ARPG_XP_PARROCO 8
#define ARPG_XP_OJO 8               // Ojo del Tribunal (ENEMY_TYPE_SHOOTER)
#define ARPG_XP_CIRENEO 10          // ENEMY_TYPE_CHARGER
#define ARPG_XP_MONJA 12            // Super Monja (ENEMY_TYPE_MONJA while ARPG_MONJA_PRAYS is 0)
#define ARPG_XP_BOSS 250            // Abanderado of the Cripta (room level 5)
#define ARPG_XP_SPECIAL 60          // extra xp when a special encounter (Capilla del parroco, Misa, monjarana) has fallen whole

// Glifo (DESIGN.md 4-6): hechizo de suelo lanzado al punto del lapiz. Ciclo: apertura (la grieta se abre, sin efecto),
// espera (actuan las auras) y detonacion (un golpe a todo el que este dentro), luego cierre. Auras componibles
// (bits de GlifoAura en include/glifo.h): Redil arrastra al centro y Zarza quema.
#define ARPG_GLIFO_COST 30          // [TUNABLE-PLACEHOLDER] mana per throw
#define ARPG_GLIFO_COST_MIN 10      // [TUNABLE-PLACEHOLDER] floor of the cost with the "Coste" line
#define ARPG_GLIFO_RADIUS 40        // [TUNABLE-PLACEHOLDER] ground px of the zone
#define ARPG_GLIFO_RADIUS_MAX 80    // [TUNABLE-PLACEHOLDER] cap with the Radio line (2x: the baked rune scales up to here)
#define ARPG_GLIFO_OPEN_FRAMES 30   // [TUNABLE-PLACEHOLDER] apertura: the crack opens, no effect (0,5 s)
#define ARPG_GLIFO_WAIT_FRAMES 90   // [TUNABLE-PLACEHOLDER] espera: the auras act (1,5 s)
#define ARPG_GLIFO_CLOSE_FRAMES 30  // [TUNABLE-PLACEHOLDER] cierre: the crack closes, outside-in (0,5 s)
#define ARPG_GLIFO_WAIT_MIN_PCT 40  // [TUNABLE-PLACEHOLDER] apertura+espera never go below this % of base
#define ARPG_GLIFO_DAMAGE 80        // [TUNABLE-PLACEHOLDER] single detonation hit
#define ARPG_GLIFO_REDIL_SPEED 120  // [TUNABLE-PLACEHOLDER] pull toward the centre, 8.8 px/frame (~28 px/s)
#define ARPG_GLIFO_ZARZA_TICK 30    // [TUNABLE-PLACEHOLDER] frames between Quemado ignitions during the wait
#define ARPG_GLIFO_MAX 3            // [TUNABLE-PLACEHOLDER] glifos (flying or lying) at once

// Levantar (DESIGN.md 18): the numbers of the raised ally are in allies.h (LEV_*). Aura Exvoto reventado (lev_auras.c; numbers still tunable):
#define ARPG_ALLY_BLAST_DAMAGE 120  // [TUNABLE-PLACEHOLDER] fire damage of the blast when an ally dies (node 12)
#define ARPG_ALLY_BLAST_RADIUS 40   // [TUNABLE-PLACEHOLDER] ground px of that blast

// Enemies have the same numbers in every room (DESIGN.md: difficulty comes from count, composition and tier).
// Bosses and minibosses scale by their number n (0 = Cripta).
#define ARPG_BOSS_HP_PCT(n) ((n) == 0 ? 100 : (n) == 1 ? 160 : 220 + 40 * ((n) - 2))   // [TUNABLE-PLACEHOLDER] % of life by boss number

// Rooms (salas ARPG): doors, lateral openings, chests and altars, and the group population.
#define ARPG_ROOM_DOOR_TRIGGER_PX 22      // [TUNABLE-PLACEHOLDER] hero this close to a room's top line, centred, crosses the door
#define ARPG_ROOM_DOOR_HALF_W_PX 13       // [TUNABLE-PLACEHOLDER] half width of the through arch of the back wall (mouth of 26 px), ground px
#define ARPG_ROOM_FOOT_OFFSET_PX 40       // [TUNABLE-PLACEHOLDER] where the hero lands above the foot of the next room
#define ARPG_ROOM_HOLE_W_PX 24            // [TUNABLE-PLACEHOLDER] lateral opening width (3 tiles)
#define ARPG_ROOM_HOLE_H_PX 256           // [TUNABLE-PLACEHOLDER] lateral opening height: two modules of the wall (128 px each), on the ground
#define ARPG_ROOM_HOLE_Y_PX 96            // [TUNABLE-PLACEHOLDER] top of a lateral opening, from the block top (a module joint of the wall art)
#define ARPG_ROOM_HOLE_ARRIVE_PX 80       // [TUNABLE-PLACEHOLDER] where the hero lands, from the top of the opening (inside its visible part)
#define ARPG_ROOM_SPAWN_AHEAD_PX 640      // [TUNABLE-PLACEHOLDER] boss rooms: the group is placed this far before the hero reaches it
#define ARPG_ROOM_DESPAWN_BEHIND_PX 400   // [TUNABLE-PLACEHOLDER] enemies this far below the hero are recycled (their post is placed again if he comes back)
#define ARPG_ROOM_SPAWN_NEAR_PX 288       // [TUNABLE-PLACEHOLDER] each member of a room is placed when the hero is this close in Y (1.5 screens); the cap of 24 never grows
#define ARPG_ROOM_GROUP_MIN 4             // [TUNABLE-PLACEHOLDER] smallest group of a room
#define ARPG_ROOM_GROUP_MAX 12            // [TUNABLE-PLACEHOLDER] largest group of a room
#define ARPG_ROOM_MAX_AWAKE 2             // [TUNABLE-PLACEHOLDER] groups awake at once around the hero
// Difficulty ramp of the opening rooms (rooms are 1-based, thresholds are the 0-based room index).
#define ARPG_MINION_MIN_ROOM 2            // [TUNABLE-PLACEHOLDER] room index from which an Ojo/Cireneo may appear at all (room 3)
#define ARPG_MINION_ROOM_FREQ 3           // [TUNABLE-PLACEHOLDER] 1 in this many rooms carries a single Ojo/Cireneo (until the full mix)
#define ARPG_MINION_MAX_PER_GROUP 2       // [TUNABLE-PLACEHOLDER] cap of Ojos/Cireneos per group from the full-mix room on
#define ARPG_TIER_MIN_ROOM 4              // [TUNABLE-PLACEHOLDER] room index from which PÃ¡rroco and Monja join the mix (room 5)
#define ARPG_TIER_CAP_PER_GROUP 1         // [TUNABLE-PLACEHOLDER] max of each (PÃ¡rroco, Monja) per group until the full mix
#define ARPG_FULL_MIX_ROOM 7              // [TUNABLE-PLACEHOLDER] room index of the full mix and the Ojo/Cireneo cap (room 8)
// Tier 2 of the Ojo and the Cireneo (same enemy type; no visual or mechanical change yet, only life and damage).
#define ARPG_TIER2_HP_PCT 200             // [TUNABLE-PLACEHOLDER] % of the life of tier 1
#define ARPG_TIER2_DAMAGE_PCT 150         // [TUNABLE-PLACEHOLDER] % of the damage of tier 1
#define ARPG_ROOM_CHEST_REACH_PX 24       // [TUNABLE-PLACEHOLDER] chest opens when the hero is this close
#define ARPG_ROOM_ALTAR_REACH_PX 28       // [TUNABLE-PLACEHOLDER] altar is touched when the hero is this close
#define ARPG_ROOM_CHEST_XP 6              // [TUNABLE-PLACEHOLDER] xp of a chest at room 1; grows a little per room

// Hero level (starts at 1; later phases change it).
extern int g_arpg_level;

// Damage the hero takes from one hit by an enemy of this EnemyType.
int arpg_enemy_damage(int enemy_type);
// Same for a live enemy: adds the damage of its tier (ENEMY_TIER2).
int arpg_enemy_damage_of(const Enemy *e);

// L held past ARPG_L_HOLD_FRAMES: switches Rayo <-> Glifo once the Glifo tome is equipped.
void arpg_on_l_hold(void);

// Adds mana back slowly (one point every ARPG_MANA_REGEN_FRAMES). Call once per simulated frame.
void player_regen_mana(PlayerState *player);

#endif
