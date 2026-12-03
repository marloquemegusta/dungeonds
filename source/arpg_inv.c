#include "arpg_inv.h"
#include "allies.h"
#include "arpg.h"
#include "lab_tuning.h"
#include "arpg_progress.h"
#include "gameplay.h"
#include "modifiers.h"
#include "upgrades.h"
#include "remate.h"
#include "punch.h"
#include "arpg_quest.h"
#include <stdio.h>
#include <string.h>

// Todo el estado vive en g_arpg.inv para que el guardado lo escriba de un bloque (arpg_progress.c).
// LÍMITE decidido: solo Rayo, Ejecución y Pecho tienen contenido en la protodemo; Glifo y Levantar
// existen como pestañas selladas pero no se generan reliquias ni tomos suyos.

static const char *const s_rarity_name[] = { "Común", "(retirada)", "Rara", "Épica", "Legendaria" };
static const char *const s_school_name[] = { "Rayo", "Ejecución", "Glifo", "Levantar", "Pecho" };
// Índice = id de mecánica (ARPG_MECH_*).
static const char *const s_mech_name[] = {
    "Glifo", "Prisa", "Sed de Ceniza", "Lanza de Longinos", "Llama Votiva", "Brasa", "Auto de Fe",
    "Zarza Ardiente", "Aura de Cilicio", "Martirio Contagioso", "Levantar", "Procesión", "Exvoto reventado",
    "Viático", "Corazón Flagelado", "Pira", "Llaga Abierta", "Redil", "Doble Sello",
    "Cadena de penitente", "Velatorio", "Desacato", "Sacrificio",
    "Absolución", "Vía Crucis", "Juicio"      // ids nuevos siempre al final: los guardados guardan el id
};
static const char *const s_mech_desc[] = {
    "Sello arcano: se abre, espera y detona.",
    "Abrevia la plegaria de carga del Rayo.",
    "Abatir aviva la siguiente carga; errar la pesa.",
    "Atraviesa a todos los enemigos",
    "Mantén la mira en un enemigo y arde",
    "Aviva el ardor de las llamas",
    "Consume el fuego del enemigo",
    "Prende Quemado al esperar y detonar",
    "Quien aguanta en tu aro de brasas arde",
    "Todo ardiente estalla al morir",
    "Los caídos en cera se alzan a tu lado.",
    "Duplica el séquito de levantados.",
    "Al morir o fundirse, revienta en cera hirviendo que quema. Tócalo para reventarlo.",
    "Al abatir de cerca, restituye vida",
    "Al sufrir daño: onda y Rayo cargado",
    "Rematar a un ardiente lo hace estallar",
    "Media vida máx.; más daño por quinto herido",
    "Arrastra a todos hacia el centro",
    "Tras detonar, el sello se reabre una vez gratis.",
    "La cadena tensa quema a quien la cruza.",
    "Los enemigos cercanos atacan al levantado.",
    "Permite levantar Párrocos y Súper Monjas.",
    "L sobre un levantado: lo despedaza y remata (x1,5).",
    "Tras rematar, el siguiente Rayo empieza cargado",
    "Puedes andar mientras cargas el Rayo",
    "Los de dentro del glifo quedan sentenciados: se tambalean antes"
};
// Cifra propia del aura, en línea aparte: nombre de la línea y formato (%d = mech_val). NULL = sin cifra.
static const char *const s_mech_stat_name[] = {
    0, 0, 0, 0, "Quemadura", "Daño", "Daño", 0, "Quemadura", "Explosión", 0, 0, "Explosión",
    "Vida", "Onda", "Explosión", "Daño", "Fuerza", 0, "Daño", 0, 0, 0,
    "Carga devuelta", "Vel. al cargar", "Tambaleo"
};
static const char *const s_mech_stat_fmt[] = {
    0, 0, 0, "+%d %%", "%d pts/s", "+%d %%", "+%d %%", 0, "%d pts/s", "%d pts", 0, 0, "%d pts",
    "+%d pts", "%d pts", "%d pts", "+%d %% por quinto", "%d %%", 0, "%d pts", 0, 0, 0,
    "%d %%", "%d %%", "%d %%"
};
static const char *const s_line_name[ARPG_LINE_COUNT] = {
    "Daño", "Carga", "Alcance", "Quemadura", "Vida máx.", "Velocidad", "Maná máx.", "Regen. maná", "Cura remate", "Radio", "Espera", "Coste",
    "Séquito", "Radio", "Duración", "Potencia"
};
static const char *const s_legendary_name[] = {
    "",
    "Sello del Corazón Abierto",
    "Brasero de Pira",
    "Astilla del Estandarte",
    "Ampolla del Santo Óleo",
    "Cirio de la Procesión",
    "Sello del Desacato",
    "Lanza de Longinos"
};
// [TUNABLE-PLACEHOLDER] cera que da desguazar, por rareza.
static const uint16_t s_wax_value[ARPG_RAR_COUNT] = { 2, 4, 8, 16, 32 };

#define MECH_COUNT ((int)(sizeof(s_mech_name) / sizeof(s_mech_name[0])))
#define TABLE_LEN(t) ((int)(sizeof(t) / sizeof((t)[0])))
_Static_assert(TABLE_LEN(s_mech_name) == ARPG_MECH_COUNT, "s_mech_name must have ARPG_MECH_COUNT entries");
_Static_assert(TABLE_LEN(s_mech_desc) == ARPG_MECH_COUNT, "s_mech_desc must have ARPG_MECH_COUNT entries");
_Static_assert(TABLE_LEN(s_mech_stat_name) == ARPG_MECH_COUNT, "s_mech_stat_name must have ARPG_MECH_COUNT entries");
_Static_assert(TABLE_LEN(s_mech_stat_fmt) == ARPG_MECH_COUNT, "s_mech_stat_fmt must have ARPG_MECH_COUNT entries");
_Static_assert(TABLE_LEN(s_line_name) == ARPG_LINE_COUNT, "s_line_name must have ARPG_LINE_COUNT entries");

// Delta de g_mods que aportan las líneas del equipo actual. Se guarda para aplicar solo el cambio
// al equipar/desequipar en vivo; arpg_inv_apply() lo reconstruye desde cero tras mods_reset.
typedef struct {
    int damage_rayo;     // sniper_damage_pct (%)
    int damage_ejec;     // punch_damage_pct (%)
    int charge_pct;      // % de reducción sobre 48 frames base (tope 75 %)
    int range_rayo_pct;  // % de alcance extra sobre 110 px base
    int charge;          // sniper_aim (frames recortados, negativo = más rápido)
    int range_rayo;      // sniper_range (px)
    int range_ejec;      // remate_range_bonus (%)
    int life;            // max_hp (pts)
    int speed;           // speed_pct (%)
    int max_mana;        // max_mana (pts)
    int mana_regen;      // mana_regen_pct (%)
    int remate_heal;     // remate_heal_bonus (pts)
    uint16_t relic_bits; // bit = RELIC_* que una mecánica equipada activa
} InvModDelta;

static InvModDelta s_last;
static int s_have_last = 0;

static void item_clear(ArpgInvItem *it) {
    memset(it, 0, sizeof(*it));
    it->kind = ARPG_ITEM_EMPTY;
    it->mech = ARPG_MECH_NONE;
}

static void item_make(ArpgInvItem *it, uint8_t kind, uint8_t school, uint8_t rarity, uint8_t mech) {
    item_clear(it);
    it->kind = kind;
    it->school = school;
    it->rarity = rarity;
    it->mech = mech;
    it->level = 1;
    it->name_id = 0;
}

static void item_line(ArpgInvItem *it, uint8_t kind, int16_t val) {
    const int n = arpg_item_nlines(it);
    if (n >= 3 || (n == 2 && it->mech != ARPG_MECH_NONE)) return;
    if (n < 2) {
        it->line_kind[n] = kind;
        it->line_val[n] = val;
        it->nlines = (uint8_t)((it->nlines & 0xF0) | (n + 1));
    } else {                                              // 3.ª línea (solo sin pasiva): ver arpg_inv.h
        const unsigned v = (unsigned)(val < 0 ? 0 : val);
        it->nlines = (uint8_t)(3 | (kind << 4));
        it->mech_val = (uint8_t)(v & 0xFF);
        it->name_id = (uint8_t)(v >> 8);
    }
}

// ARPG_LINE_LEV_RADIO and ARPG_LINE_BURN are retired ids (kept so saves keep loading): a piece that carries one loses that line;
// a plain relic left without lines is dropped.
static int line_retired(int kind) { return kind == ARPG_LINE_LEV_RADIO || kind == ARPG_LINE_BURN; }
static int strip_retired_lines(ArpgInvItem *it) {
    const int n = arpg_item_nlines(it);
    if (n > 3) return 0;
    uint8_t kind[3];
    int16_t val[3];
    int j = 0;
    for (int l = 0; l < n; l++) {
        if (line_retired(arpg_item_line_kind(it, l))) continue;
        kind[j] = (uint8_t)arpg_item_line_kind(it, l);
        val[j] = (int16_t)arpg_item_line_val(it, l);
        j++;
    }
    if (j == n) return 0;
    if (n == 3) { it->mech_val = 0; it->name_id = 0; }    // they held the third line
    it->nlines = 0;
    for (int l = 0; l < j; l++) item_line(it, kind[l], val[l]);
    return j == 0 && it->mech == ARPG_MECH_NONE && it->kind == ARPG_ITEM_RELIC;
}

static int rarity_ok(uint8_t r) { return r < ARPG_RAR_COUNT; }

// "Poco común" is retired (rarities are now 1 / 2 / 3 lines): an old piece of that rarity had 2 lines, which is exactly a Rara.
static void retire_uncommon(ArpgInvItem *it) { if (it->rarity == ARPG_RAR_UNCOMMON) it->rarity = ARPG_RAR_RARE; }

// Saneado de una pieza guardada (bolsa, engarce, hechizo o arcón): descarta lo corrupto, quita líneas retiradas, Poco común -> Rara, Lanza sin cifra.
static void sanitize_item(ArpgInvItem *it) {
    if (it->kind == ARPG_ITEM_EMPTY) return;
    int bad = (it->kind != ARPG_ITEM_RELIC && it->kind != ARPG_ITEM_TOME) || it->school >= ARPG_INV_SCHOOLS ||
              it->rarity >= ARPG_RAR_COUNT || (it->nlines & 0x0C) != 0 || (arpg_item_nlines(it) == 3 && it->mech != ARPG_MECH_NONE) || (it->mech >= MECH_COUNT && it->mech != ARPG_MECH_NONE);
    for (int l = 0; !bad && l < arpg_item_nlines(it); l++)
        if (arpg_item_line_kind(it, l) >= ARPG_LINE_COUNT) bad = 1;
    if (!bad && strip_retired_lines(it)) bad = 1;
    if (bad) { item_clear(it); return; }
    retire_uncommon(it);
    if (it->mech == ARPG_MECH_LANZA) it->mech_val = 0;      // inherited Lanza: no hidden damage any more
}

// El hechizo activo (g_arpg.spell) vuelve a Rayo si su tomo ya no está puesto.
static void fix_active_spell(void) {
    int sp = (int)g_arpg.spell;
    if (sp == ARPG_SPELL_LEVANTAR || (sp != ARPG_SPELL_RAYO && !arpg_inv_has_spell(sp))) g_arpg.spell = ARPG_SPELL_RAYO;   // Levantar no se elige en el radial
}

void arpg_inv_init(ArpgInventory *inv) {
    memset(inv, 0, sizeof(*inv));
    for (int i = 0; i < ARPG_INV_BAG; i++) item_clear(&inv->bag[i]);
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) item_clear(&inv->socket[s][k]);
    for (int i = 0; i < ARPG_INV_SPELLS; i++) item_clear(&inv->spell[i]);
    for (int i = 0; i < ARPG_INV_STASH; i++) sanitize_item(&g_arpg.stash[i]);      // el alijo solo guarda reliquias validas
    item_make(&inv->spell[0], ARPG_ITEM_RAYO, ARPG_SCHOOL_RAYO, ARPG_RAR_COMMON, ARPG_MECH_NONE);
    inv->wax = 0;
}

static int add_item(ArpgInventory *inv, const ArpgInvItem *item) {
    for (int i = 0; i < ARPG_INV_BAG; i++) {
        if (inv->bag[i].kind == ARPG_ITEM_EMPTY) {
            inv->bag[i] = *item;
            return i;
        }
    }
    return -1;
}

// Partida nueva (DESIGN.md §3): el Rayo equipado y, de momento, solo el tomo de Levantar en la bolsa; el tomo de
// Glifo se gana en la Capilla del párroco (encounters_act1.c).
void arpg_inv_new_game(void) {
    arpg_inv_init(&g_arpg.inv);
    // De momento (DESIGN.md §18) el tomo de Levantar está en la bolsa desde el principio, sin equipar.
    ArpgInvItem it;
    item_make(&it, ARPG_ITEM_TOME, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_NONE);
    add_item(&g_arpg.inv, &it);
}

void arpg_inv_make_tome(ArpgInvItem *it, int school) {
    item_make(it, ARPG_ITEM_TOME, (uint8_t)school, ARPG_RAR_RARE, ARPG_MECH_NONE);
}

// Fixed relic a delivered penance pays (arpg_campaign.c): Absolución, Redil, Vía Crucis, Juicio, Lanza de Longinos (also Llama Votiva, Pira).
// Same recipes as the sample bag below. Anything else leaves `it` empty.
void arpg_inv_make_reward(ArpgInvItem *it, int mech) {
    item_clear(it);
    if (mech == ARPG_MECH_LLAMA_VOTIVA) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_RARE, ARPG_MECH_LLAMA_VOTIVA);
        it->mech_val = 24;
        item_line(it, ARPG_LINE_DAMAGE, 12);
    } else if (mech == ARPG_MECH_REDIL) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_REDIL);
        item_line(it, ARPG_LINE_RADIUS, 12);
    } else if (mech == ARPG_MECH_LANZA) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_LEGENDARY, ARPG_MECH_LANZA);   // Lanza de Longinos: legendaria, sin líneas ni cifra
        it->name_id = 7;
    } else if (mech == ARPG_MECH_PIRA) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_RARE, ARPG_MECH_PIRA);
        it->mech_val = 75;
        item_line(it, ARPG_LINE_DAMAGE, 14);
    } else if (mech == ARPG_MECH_ABSOLUCION) {                                                  // M1: la cifra de Nv.1 (60 %)
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_RARE, ARPG_MECH_ABSOLUCION);
        it->mech_val = 60;
    } else if (mech == ARPG_MECH_VIA_CRUCIS) {                                                  // M3: la cifra base (30 %)
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_RARE, ARPG_MECH_VIA_CRUCIS);
        it->mech_val = 30;
    } else if (mech == ARPG_MECH_JUICIO) {                                                      // M4: la cifra base (30 %)
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_JUICIO);
        it->mech_val = 30;
    }
    if (it->kind != ARPG_ITEM_EMPTY) it->level |= ARPG_ITEM_FIXED;   // never lost on death
}

// Fixed chest prize of the act I (Cilicio, Zarza Ardiente, Llaga Abierta): same recipes as the sample bag,
// marked ARPG_ITEM_FIXED so dying never takes it. Any other mech leaves `it` empty.
void arpg_inv_make_fixed_prize(ArpgInvItem *it, int mech) {
    item_clear(it);
    if (mech == ARPG_MECH_CILICIO) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_EPIC, ARPG_MECH_CILICIO);
        it->mech_val = 10;
        item_line(it, ARPG_LINE_LIFE, 25);
        item_line(it, ARPG_LINE_SPEED, 6);
    } else if (mech == ARPG_MECH_ZARZA) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_ZARZA);
        item_line(it, ARPG_LINE_DAMAGE, 15);
    } else if (mech == ARPG_MECH_LLAGA) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_RARE, ARPG_MECH_LLAGA);
        it->mech_val = 20;
        item_line(it, ARPG_LINE_MANA, 18);
    } else if (mech == ARPG_MECH_REDIL) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_REDIL);
        item_line(it, ARPG_LINE_RADIUS, 12);
    } else if (mech == ARPG_MECH_DOBLE_SELLO) {
        item_make(it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_LEGENDARY, ARPG_MECH_DOBLE_SELLO);   // Ampolla del Santo Óleo: legendaria, sin líneas
        it->name_id = 4;
    }
    if (it->kind != ARPG_ITEM_EMPTY) it->level |= ARPG_ITEM_FIXED;
}

// Death: the bag slot is emptied (no wax; the object is simply lost).
void arpg_inv_bag_discard(int index) {
    if ((unsigned)index < ARPG_INV_BAG) item_clear(&g_arpg.inv.bag[index]);
}

// Death: a socketed relic of this descent is lost too.
void arpg_inv_socket_discard(int school, int socket) {
    if ((unsigned)school < ARPG_INV_SCHOOLS && (unsigned)socket < ARPG_INV_SOCKETS) item_clear(&g_arpg.inv.socket[school][socket]);
}

#if ARPG_ALL_UNLOCKED || MINIROM   // solo las variantes de prueba lo usan: fuera del juego por defecto (cada KB de código resta heap libre)
// Bolsa de ejemplo de la variante arpg-todo (16 huecos): las reliquias de Rayo, Ejecución y Pecho que no están ya
// engarzadas por arpg_inv_unlock_all y, sin engarzar para equiparlas a mano, todo lo de Levantar: una reliquia por
// línea, una por aura, Procesión, Desacato y Sacrificio (Ejecución). Con el tomo de Levantar de la partida nueva son 16.
static void add_sample_bag(void) {
    ArpgInventory *inv = &g_arpg.inv;
    ArpgInvItem it;

    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_LEGENDARY, ARPG_MECH_AUTO_FE);
    it.mech_val = 120;
    it.name_id = 1;
    item_line(&it, ARPG_LINE_DAMAGE, 22);
    item_line(&it, ARPG_LINE_CHARGE, 18);
    add_item(inv, &it);

    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_RARE, ARPG_MECH_PIRA);
    it.mech_val = 75;
    item_line(&it, ARPG_LINE_DAMAGE, 14);
    add_item(inv, &it);

    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_LEGENDARY, ARPG_MECH_PIRA);
    it.mech_val = 115;
    it.name_id = 2;
    item_line(&it, ARPG_LINE_DAMAGE, 20);
    item_line(&it, ARPG_LINE_RANGE, 18);
    add_item(inv, &it);

    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_EPIC, ARPG_MECH_CILICIO);
    it.mech_val = 26;
    item_line(&it, ARPG_LINE_LIFE, 25);
    item_line(&it, ARPG_LINE_SPEED, 6);
    add_item(inv, &it);

    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_RARE, ARPG_MECH_LLAGA);
    it.mech_val = 20;
    item_line(&it, ARPG_LINE_MANA, 18);
    add_item(inv, &it);

    // Ejecución: Sacrificio (Rara).
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_RARE, ARPG_MECH_SACRIFICIO);
    item_line(&it, ARPG_LINE_REMATE_HEAL, 8);
    add_item(inv, &it);

    // Levantar: una reliquia por línea.
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_NONE);
    item_line(&it, ARPG_LINE_LEV_SEQUITO, 1);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_NONE);
    item_line(&it, ARPG_LINE_LEV_DURACION, 25);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_NONE);
    item_line(&it, ARPG_LINE_LEV_POTENCIA, 15);
    add_item(inv, &it);

    // Levantar: las auras (Cadena de penitente y Velatorio Raras, Exvoto reventado Épica) y las legendarias.
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_CADENA_PENITENTE);
    it.mech_val = 20;
    item_line(&it, ARPG_LINE_LEV_POTENCIA, 8);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_VELATORIO);
    item_line(&it, ARPG_LINE_LEV_DURACION, 12);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_EPIC, ARPG_MECH_REVENTADO);
    it.mech_val = 120;
    item_line(&it, ARPG_LINE_LEV_POTENCIA, 10);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_LEGENDARY, ARPG_MECH_PROCESION);
    it.name_id = 5;
    item_line(&it, ARPG_LINE_LEV_SEQUITO, 1);
    item_line(&it, ARPG_LINE_LEV_DURACION, 20);
    add_item(inv, &it);
    item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_LEGENDARY, ARPG_MECH_DESACATO);
    it.name_id = 6;
    item_line(&it, ARPG_LINE_LEV_POTENCIA, 15);
    add_item(inv, &it);
}

// Variante arpg-todo: equipa un conjunto de ejemplo de reliquias de Rayo/Ejecución/Pecho y deja
// solo el Rayo equipado (sin tomos), así el radial no abre con un único hechizo.
void arpg_inv_unlock_all(void) {
    ArpgInventory *inv = &g_arpg.inv;
    arpg_inv_new_game();
    add_sample_bag();

    item_make(&inv->spell[0], ARPG_ITEM_RAYO, ARPG_SCHOOL_RAYO, ARPG_RAR_COMMON, ARPG_MECH_NONE);
    item_make(&inv->spell[1], ARPG_ITEM_TOME, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_NONE);
    item_clear(&inv->spell[2]);
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) item_clear(&inv->socket[s][k]);

    item_make(&inv->socket[ARPG_SCHOOL_RAYO][0], ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_EPIC, ARPG_MECH_LANZA);
    inv->socket[ARPG_SCHOOL_RAYO][0].mech_val = 30;
    item_line(&inv->socket[ARPG_SCHOOL_RAYO][0], ARPG_LINE_CHARGE, 12);
    item_line(&inv->socket[ARPG_SCHOOL_RAYO][0], ARPG_LINE_RANGE, 15);
    item_make(&inv->socket[ARPG_SCHOOL_RAYO][1], ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_RARE, ARPG_MECH_LLAMA_VOTIVA);
    inv->socket[ARPG_SCHOOL_RAYO][1].mech_val = 28;
    item_line(&inv->socket[ARPG_SCHOOL_RAYO][1], ARPG_LINE_DAMAGE, 14);
    item_make(&inv->socket[ARPG_SCHOOL_RAYO][2], ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_LEGENDARY, ARPG_MECH_AUTO_FE);
    inv->socket[ARPG_SCHOOL_RAYO][2].mech_val = 125;
    inv->socket[ARPG_SCHOOL_RAYO][2].name_id = 1;
    item_line(&inv->socket[ARPG_SCHOOL_RAYO][2], ARPG_LINE_DAMAGE, 24);
    item_line(&inv->socket[ARPG_SCHOOL_RAYO][2], ARPG_LINE_CHARGE, 18);

    item_make(&inv->socket[ARPG_SCHOOL_GLIFO][0], ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_REDIL);
    item_make(&inv->socket[ARPG_SCHOOL_GLIFO][1], ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_ZARZA);

    item_make(&inv->socket[ARPG_SCHOOL_EJECUCION][0], ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_RARE, ARPG_MECH_PIRA);
    inv->socket[ARPG_SCHOOL_EJECUCION][0].mech_val = 80;
    item_line(&inv->socket[ARPG_SCHOOL_EJECUCION][0], ARPG_LINE_DAMAGE, 16);
    item_make(&inv->socket[ARPG_SCHOOL_EJECUCION][1], ARPG_ITEM_RELIC, ARPG_SCHOOL_EJECUCION, ARPG_RAR_LEGENDARY, ARPG_MECH_PIRA);
    inv->socket[ARPG_SCHOOL_EJECUCION][1].mech_val = 120;
    inv->socket[ARPG_SCHOOL_EJECUCION][1].name_id = 2;
    item_line(&inv->socket[ARPG_SCHOOL_EJECUCION][1], ARPG_LINE_DAMAGE, 22);
    item_line(&inv->socket[ARPG_SCHOOL_EJECUCION][1], ARPG_LINE_REMATE_HEAL, 10);

    item_make(&inv->socket[ARPG_SCHOOL_PECHO][0], ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_EPIC, ARPG_MECH_CILICIO);
    inv->socket[ARPG_SCHOOL_PECHO][0].mech_val = 28;
    item_line(&inv->socket[ARPG_SCHOOL_PECHO][0], ARPG_LINE_LIFE, 30);
    item_line(&inv->socket[ARPG_SCHOOL_PECHO][0], ARPG_LINE_SPEED, 8);
    item_make(&inv->socket[ARPG_SCHOOL_PECHO][1], ARPG_ITEM_RELIC, ARPG_SCHOOL_PECHO, ARPG_RAR_LEGENDARY, ARPG_MECH_LLAGA);
    inv->socket[ARPG_SCHOOL_PECHO][1].mech_val = 28;
    inv->socket[ARPG_SCHOOL_PECHO][1].name_id = 3;
    item_line(&inv->socket[ARPG_SCHOOL_PECHO][1], ARPG_LINE_LIFE, 40);
    item_line(&inv->socket[ARPG_SCHOOL_PECHO][1], ARPG_LINE_MANA, 30);
}
#else
void arpg_inv_unlock_all(void) {}
#endif

int arpg_inv_add(const ArpgInvItem *item) {
    if (!item || item->kind == ARPG_ITEM_EMPTY) return -1;
    return add_item(&g_arpg.inv, item);
}

int arpg_inv_stash_add(const ArpgInvItem *item) {
    if (!item || item->kind == ARPG_ITEM_EMPTY) return -1;
    int s = arpg_inv_first_free_stash();
    if (s < 0) return -1;
    g_arpg.stash[s] = *item;
    return s;
}

int arpg_inv_bag_count(void) {
    int n = 0;
    for (int i = 0; i < ARPG_INV_BAG; i++)
        if (g_arpg.inv.bag[i].kind != ARPG_ITEM_EMPTY) n++;
    return n;
}

int arpg_inv_bag_empty(int index) {
    if ((unsigned)index >= ARPG_INV_BAG) return 1;
    return g_arpg.inv.bag[index].kind == ARPG_ITEM_EMPTY;
}

const ArpgInvItem *arpg_inv_bag_item(int index) {
    if ((unsigned)index >= ARPG_INV_BAG) return 0;
    if (g_arpg.inv.bag[index].kind == ARPG_ITEM_EMPTY) return 0;
    return &g_arpg.inv.bag[index];
}

int arpg_inv_first_free_bag(void) {
    for (int i = 0; i < ARPG_INV_BAG; i++)
        if (g_arpg.inv.bag[i].kind == ARPG_ITEM_EMPTY) return i;
    return -1;
}

const ArpgInvItem *arpg_inv_stash_item(int index) {
    if ((unsigned)index >= ARPG_INV_STASH) return 0;
    if (g_arpg.stash[index].kind == ARPG_ITEM_EMPTY) return 0;
    return &g_arpg.stash[index];
}

int arpg_inv_first_free_stash(void) {
    for (int i = 0; i < ARPG_INV_STASH; i++)
        if (g_arpg.stash[i].kind == ARPG_ITEM_EMPTY) return i;
    return -1;
}

int arpg_inv_stash_store(int bag_index) {
    if ((unsigned)bag_index >= ARPG_INV_BAG || g_arpg.inv.bag[bag_index].kind != ARPG_ITEM_RELIC) return 0;
    int s = arpg_inv_first_free_stash();
    if (s < 0) return 0;
    g_arpg.stash[s] = g_arpg.inv.bag[bag_index];
    item_clear(&g_arpg.inv.bag[bag_index]);
    return 1;
}

int arpg_inv_stash_take(int stash_index) {
    if ((unsigned)stash_index >= ARPG_INV_STASH || g_arpg.stash[stash_index].kind == ARPG_ITEM_EMPTY) return 0;
    int b = arpg_inv_first_free_bag();
    if (b < 0) return 0;
    g_arpg.inv.bag[b] = g_arpg.stash[stash_index];
    item_clear(&g_arpg.stash[stash_index]);
    return 1;
}

int arpg_inv_stash_move(int bag_index, int stash_index) {
    if ((unsigned)bag_index >= ARPG_INV_BAG || (unsigned)stash_index >= ARPG_INV_STASH) return 0;
    ArpgInvItem *b = &g_arpg.inv.bag[bag_index], *s = &g_arpg.stash[stash_index];
    if (b->kind != ARPG_ITEM_EMPTY && b->kind != ARPG_ITEM_RELIC) return 0;   // al alijo solo van reliquias
    if (b->kind == ARPG_ITEM_EMPTY && s->kind == ARPG_ITEM_EMPTY) return 0;
    ArpgInvItem t = *b; *b = *s; *s = t;
    return 1;
}

int arpg_inv_socket_count(int school) {
    if ((unsigned)school >= ARPG_INV_SCHOOLS) return 0;
    return (school == ARPG_SCHOOL_PECHO) ? 2 : 3;
}

int arpg_inv_socket_unlock_level(int school, int socket) {
    (void)school;
    return socket <= 0 ? 1 : socket == 1 ? ARPG_SOCKET2_LEVEL : ARPG_SOCKET3_LEVEL;
}

int arpg_inv_socket_open(int school, int socket) {
    if ((unsigned)school >= ARPG_INV_SCHOOLS || (unsigned)socket >= (unsigned)arpg_inv_socket_count(school)) return 0;
#if ARPG_ALL_UNLOCKED
    return 1;
#else
    return (g_arpg.level ? (int)g_arpg.level : 1) >= arpg_inv_socket_unlock_level(school, socket);
#endif
}

// Las reliquias de un engarce cerrado (guardado viejo, nivel que baja) vuelven a la bolsa o, si esta esta llena, al alijo.
static void expel_from_locked_sockets(void) {
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
            ArpgInvItem *it = &g_arpg.inv.socket[s][k];
            if (it->kind == ARPG_ITEM_EMPTY || arpg_inv_socket_open(s, k)) continue;
            int b = arpg_inv_first_free_bag();
            if (b >= 0) { g_arpg.inv.bag[b] = *it; item_clear(it); continue; }
            int t = arpg_inv_first_free_stash();
            if (t >= 0) { g_arpg.stash[t] = *it; item_clear(it); }
        }
}

const ArpgInvItem *arpg_inv_socket_item(int school, int socket) {
    if ((unsigned)school >= ARPG_INV_SCHOOLS) return 0;
    if ((unsigned)socket >= (unsigned)arpg_inv_socket_count(school)) return 0;
    if (g_arpg.inv.socket[school][socket].kind == ARPG_ITEM_EMPTY) return 0;
    return &g_arpg.inv.socket[school][socket];
}

// Un engarce solo admite reliquias de su escuela.
static int socket_accepts(const ArpgInvItem *item, int school) {
    if (!item || item->kind != ARPG_ITEM_RELIC) return 0;
    return (int)item->school == school;
}

int arpg_inv_can_equip(const ArpgInvItem *it) {
    if (!it || it->kind == ARPG_ITEM_EMPTY) return 0;
    int req = (it->level & ARPG_ITEM_LEVEL_MASK) ? (int)(it->level & ARPG_ITEM_LEVEL_MASK) : 1;
    int hero = g_arpg.level ? (int)g_arpg.level : 1;
    return hero >= req;
}

int arpg_inv_equip_relic(int bag_index, int school, int socket) {
    if ((unsigned)bag_index >= ARPG_INV_BAG) return 0;
    if ((unsigned)socket >= (unsigned)arpg_inv_socket_count(school) || !arpg_inv_socket_open(school, socket)) return 0;
    ArpgInvItem *b = &g_arpg.inv.bag[bag_index];
    if (!socket_accepts(b, school)) return 0;
    if (!arpg_inv_can_equip(b)) return 0;
    if (g_arpg.inv.socket[school][socket].kind != ARPG_ITEM_EMPTY) return 0;
    g_arpg.inv.socket[school][socket] = *b;
    item_clear(b);
    return 1;
}

int arpg_inv_swap_relic(int bag_index, int school, int socket) {
    if ((unsigned)bag_index >= ARPG_INV_BAG) return 0;
    if ((unsigned)socket >= (unsigned)arpg_inv_socket_count(school) || !arpg_inv_socket_open(school, socket)) return 0;
    ArpgInvItem *b = &g_arpg.inv.bag[bag_index];
    if (!socket_accepts(b, school)) return 0;
    if (!arpg_inv_can_equip(b)) return 0;
    ArpgInvItem tmp = g_arpg.inv.socket[school][socket];
    g_arpg.inv.socket[school][socket] = *b;
    *b = tmp;
    return 1;
}

int arpg_inv_unequip_socket(int school, int socket) {
    if ((unsigned)socket >= (unsigned)arpg_inv_socket_count(school)) return 0;
    ArpgInvItem *s = &g_arpg.inv.socket[school][socket];
    if (s->kind == ARPG_ITEM_EMPTY) return 0;
    int slot = arpg_inv_first_free_bag();
    if (slot < 0) return 0;
    g_arpg.inv.bag[slot] = *s;
    item_clear(s);
    return 1;
}

// Un tomo entra en un hueco de hechizo libre (el 0 siempre es Rayo). Si los huecos 1..2 están llenos,
// sustituye al último y el tomo desplazado vuelve a la bolsa (en el hueco que deja el nuevo).
int arpg_inv_equip_tome(int bag_index) {
    if ((unsigned)bag_index >= ARPG_INV_BAG) return 0;
    ArpgInvItem *b = &g_arpg.inv.bag[bag_index];
    if (b->kind != ARPG_ITEM_TOME) return 0;
    if (!arpg_inv_can_equip(b)) return 0;
    for (int i = 1; i < ARPG_INV_SPELLS; i++) {
        if (g_arpg.inv.spell[i].kind == ARPG_ITEM_EMPTY) {
            g_arpg.inv.spell[i] = *b;
            item_clear(b);
            return 1;
        }
    }
    ArpgInvItem tmp = g_arpg.inv.spell[ARPG_INV_SPELLS - 1];
    g_arpg.inv.spell[ARPG_INV_SPELLS - 1] = *b;
    *b = tmp;
    fix_active_spell();
    return 1;
}

// Migración de guardados anteriores a la v4: el Tomo y las reliquias de Redil y Zarza de la partida nueva
// pueden faltar. Los añade a la bolsa si no están en ningún sitio (bolsa, engarces o hechizos).
static int inv_has_item(int kind, int school, int mech) {
    const ArpgInventory *inv = &g_arpg.inv;
    for (int i = 0; i < ARPG_INV_BAG; i++)
        if (inv->bag[i].kind == kind && inv->bag[i].school == school && inv->bag[i].mech == mech) return 1;
    for (int i = 0; i < ARPG_INV_SPELLS; i++)
        if (inv->spell[i].kind == kind && inv->spell[i].school == school) return 1;
    for (int k = 0; k < ARPG_INV_SOCKETS; k++)
        if (inv->socket[school][k].kind == kind && inv->socket[school][k].mech == mech) return 1;
    return 0;
}

int arpg_inv_has_tome(int school) { return inv_has_item(ARPG_ITEM_TOME, school, ARPG_MECH_NONE); }

// Guardado dañado o de otra versión: cualquier objeto con valores fuera de rango se descarta
// (la interfaz indexa tablas por rareza, escuela y línea) y el hueco 0 vuelve a ser Rayo.
void arpg_inv_sanitize(void) {
    ArpgInventory *inv = &g_arpg.inv;
    ArpgInvItem *all[ARPG_INV_BAG + ARPG_INV_SPELLS + ARPG_INV_SCHOOLS * ARPG_INV_SOCKETS];
    int n = 0;
    for (int i = 0; i < ARPG_INV_BAG; i++) all[n++] = &inv->bag[i];
    for (int i = 1; i < ARPG_INV_SPELLS; i++) all[n++] = &inv->spell[i];
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) all[n++] = &inv->socket[s][k];
    for (int i = 0; i < n; i++) sanitize_item(all[i]);
    for (int i = 0; i < ARPG_INV_STASH; i++) sanitize_item(&g_arpg.stash[i]);
    // Un engarce o un hueco de hechizo solo admite lo suyo.
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
            ArpgInvItem *it = &inv->socket[s][k];
            if (it->kind != ARPG_ITEM_EMPTY && (it->kind != ARPG_ITEM_RELIC || it->school != s || k >= arpg_inv_socket_count(s)))
                item_clear(it);
        }
    for (int i = 1; i < ARPG_INV_SPELLS; i++)
        if (inv->spell[i].kind != ARPG_ITEM_EMPTY && inv->spell[i].kind != ARPG_ITEM_TOME) item_clear(&inv->spell[i]);
    item_make(&inv->spell[0], ARPG_ITEM_RAYO, ARPG_SCHOOL_RAYO, ARPG_RAR_COMMON, ARPG_MECH_NONE);
    fix_active_spell();
    expel_from_locked_sockets();
}

void arpg_inv_migrate_glifo(void) {
    ArpgInventory *inv = &g_arpg.inv;
    ArpgInvItem it;
    if (!inv_has_item(ARPG_ITEM_TOME, ARPG_SCHOOL_GLIFO, ARPG_MECH_NONE)) {
        item_make(&it, ARPG_ITEM_TOME, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_NONE);
        add_item(inv, &it);
    }
    if (!inv_has_item(ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_MECH_REDIL)) {
        item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_REDIL);
        item_line(&it, ARPG_LINE_RADIUS, 12);
        add_item(inv, &it);
    }
    if (!inv_has_item(ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_MECH_ZARZA)) {
        item_make(&it, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_RARE, ARPG_MECH_ZARZA);
        item_line(&it, ARPG_LINE_DAMAGE, 15);
        add_item(inv, &it);
    }
}

// Guardados anteriores al tomo de Levantar: se añade a la bolsa si no está en ningún sitio.
void arpg_inv_migrate_levantar(void) {
    ArpgInvItem it;
    if (inv_has_item(ARPG_ITEM_TOME, ARPG_SCHOOL_LEVANTAR, ARPG_MECH_NONE)) return;
    for (int i = 0; i < ARPG_INV_STASH; i++)       // ya esta en el arcon
        if (g_arpg.stash[i].kind == ARPG_ITEM_TOME && g_arpg.stash[i].school == ARPG_SCHOOL_LEVANTAR) return;
    item_make(&it, ARPG_ITEM_TOME, ARPG_SCHOOL_LEVANTAR, ARPG_RAR_RARE, ARPG_MECH_NONE);
    if (add_item(&g_arpg.inv, &it) < 0) arpg_inv_stash_add(&it);   // bolsa llena: el tomo va al arcon, no se pierde
}

int arpg_inv_unequip_tome(int school) {
    if ((unsigned)school >= ARPG_INV_SPELLS) return 0;
    ArpgInvItem *s = &g_arpg.inv.spell[school];
    if (s->kind != ARPG_ITEM_TOME) return 0;
    int slot = arpg_inv_first_free_bag();
    if (slot < 0) return 0;
    g_arpg.inv.bag[slot] = *s;
    item_clear(s);
    fix_active_spell();
    return 1;
}

int arpg_inv_wax_value(int rarity) {
    if (!rarity_ok((uint8_t)rarity)) return 0;
    return (int)s_wax_value[rarity];
}

int arpg_inv_scrap(int bag_index) {
    if ((unsigned)bag_index >= ARPG_INV_BAG) return 0;
    ArpgInvItem *b = &g_arpg.inv.bag[bag_index];
    if (b->kind == ARPG_ITEM_EMPTY) return 0;
    { unsigned w = (unsigned)g_arpg.inv.wax + s_wax_value[rarity_ok(b->rarity) ? b->rarity : 0]; g_arpg.inv.wax = (uint16_t)(w > 65535u ? 65535u : w); }
    item_clear(b);
    return 1;
}

int arpg_inv_has_spell(int spell) {
    if (spell == ARPG_SPELL_RAYO) return 1;
    if (spell == ARPG_SPELL_GLIFO)
        for (int i = 0; i < ARPG_INV_SPELLS; i++)
            if (g_arpg.inv.spell[i].kind == ARPG_ITEM_TOME && g_arpg.inv.spell[i].school == ARPG_SCHOOL_GLIFO)
                return 1;
    if (spell == ARPG_SPELL_LEVANTAR)
        for (int i = 0; i < ARPG_INV_SPELLS; i++)
            if (g_arpg.inv.spell[i].kind == ARPG_ITEM_TOME && g_arpg.inv.spell[i].school == ARPG_SCHOOL_LEVANTAR)
                return 1;
    return 0;
}

int arpg_inv_equipped_spell(int slot) {
    if ((unsigned)slot >= ARPG_INV_SPELLS) return -1;
    const ArpgInvItem *it = &g_arpg.inv.spell[slot];
    if (it->kind == ARPG_ITEM_RAYO) return ARPG_SPELL_RAYO;
    if (it->kind == ARPG_ITEM_TOME && it->school == ARPG_SCHOOL_GLIFO) return ARPG_SPELL_GLIFO;
    if (it->kind == ARPG_ITEM_TOME && it->school == ARPG_SCHOOL_LEVANTAR) return ARPG_SPELL_LEVANTAR;
    return -1;
}

int arpg_inv_has_mechanic(int mech) {
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++)
        for (int k = 0; k < arpg_inv_socket_count(s); k++)
            if (g_arpg.inv.socket[s][k].kind != ARPG_ITEM_EMPTY && g_arpg.inv.socket[s][k].mech == mech)
                return 1;
    return 0;
}

static int school_line(int school, int kind) {
    int sum = 0;
    for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
        const ArpgInvItem *it = &g_arpg.inv.socket[school][k];
        if (it->kind == ARPG_ITEM_EMPTY) continue;
        for (int i = 0; i < arpg_item_nlines(it); i++)
            if (arpg_item_line_kind(it, i) == kind) sum += arpg_item_line_val(it, i);
    }
    return sum;
}

int arpg_inv_glifo_line(int kind) { return school_line(ARPG_SCHOOL_GLIFO, kind); }

// Coste de maná por potencia (DESIGN.md 5): cada reliquia de Rayo o Glifo suma 1 de maná por cada ARPG_COST_PER_POWER puntos de % que sumen
// sus líneas de Daño, Carga, Alcance, Radio y Espera (la línea Coste no cuenta: ella lo baja). División entera por reliquia.
int arpg_inv_item_cost(const ArpgInvItem *it) {
    if (!it || it->kind == ARPG_ITEM_EMPTY) return 0;
    if (it->school != ARPG_SCHOOL_RAYO && it->school != ARPG_SCHOOL_GLIFO) return 0;
    int pct = 0;
    for (int i = 0; i < arpg_item_nlines(it); i++) {
        const int k = arpg_item_line_kind(it, i);
        if (k == ARPG_LINE_DAMAGE || k == ARPG_LINE_CHARGE || k == ARPG_LINE_RANGE || k == ARPG_LINE_RADIUS || k == ARPG_LINE_WAIT)
            pct += arpg_item_line_val(it, i);
    }
    return pct / ARPG_COST_PER_POWER;
}

// Coste del hechizo = (base + coste de cada reliquia engarzada en su escuela) x (100 - suma de líneas Coste) / 100, con su mínimo.
// Una sola cuenta para el cobro, la comprobación, la ficha de la escuela y el bot.
static int spell_cost(int school, int base, int min_cost) {
    int sum = base;
    for (int k = 0; k < ARPG_INV_SOCKETS; k++) sum += arpg_inv_item_cost(&g_arpg.inv.socket[school][k]);
    int off = school_line(school, ARPG_LINE_COST);
    if (off > 90) off = 90;
    sum = sum * (100 - off) / 100;
    return sum < min_cost ? min_cost : sum;
}
int arpg_inv_ray_cost(void)   { return spell_cost(ARPG_SCHOOL_RAYO, BAL(ray_cost, ARPG_RAY_COST), ARPG_RAY_COST_MIN); }
int arpg_inv_glifo_cost(void) { return spell_cost(ARPG_SCHOOL_GLIFO, ARPG_GLIFO_COST, ARPG_GLIFO_COST_MIN); }

// ---------------------------------------------------------------------------
// Modificadores: las líneas equipadas se suman a g_mods (reutiliza los Dones del roguelike).
// ---------------------------------------------------------------------------

static void line_add(InvModDelta *d, const ArpgInvItem *it, int kind, int val) {
    if (it->school == ARPG_SCHOOL_GLIFO || it->school == ARPG_SCHOOL_LEVANTAR) return;   // se leen con arpg_inv_glifo_line() / lev_*()
    switch (kind) {
    case ARPG_LINE_DAMAGE:
        if (it->school == ARPG_SCHOOL_EJECUCION) d->damage_ejec += val;
        else d->damage_rayo += val;
        break;
    case ARPG_LINE_CHARGE:      d->charge_pct += val; break;
    case ARPG_LINE_RANGE:
        if (it->school == ARPG_SCHOOL_EJECUCION) d->range_ejec += val;
        else d->range_rayo_pct += val;
        break;
    case ARPG_LINE_LIFE:        d->life += val; break;
    case ARPG_LINE_SPEED:       d->speed += val; break;
    case ARPG_LINE_MANA:        d->max_mana += val; break;
    case ARPG_LINE_MANA_REGEN:  d->mana_regen += val; break;
    case ARPG_LINE_REMATE_HEAL: d->remate_heal += val; break;
    default: break;
    }
}

// Reliquia del roguelike que corresponde a una mecánica equipada (-1 si no hay ninguna).
// Prisa y Brasa no tienen reliquia propia y no se tiran en el botín (Prisa es una línea de stat; Brasa se
// descartó, DESIGN.md §5), así que aquí solo cuentan sus líneas.
static int mech_relic_bit(int mech) {
    switch (mech) {
    case ARPG_MECH_SED_CENIZA:   return RELIC_SED_CENIZA;
    case ARPG_MECH_LANZA:        return RELIC_LANZA;
    case ARPG_MECH_LLAMA_VOTIVA: return RELIC_LLAMA_VOTIVA;
    case ARPG_MECH_AUTO_FE:      return RELIC_AUTO_FE;
    case ARPG_MECH_CILICIO:      return RELIC_CILICIO;
    case ARPG_MECH_MARTIRIO:     return RELIC_MARTIRIO;
    case ARPG_MECH_VIATICO:      return RELIC_VIATICO;
    case ARPG_MECH_FLAGELADO:    return RELIC_FLAGELADO;
    case ARPG_MECH_LLAGA:        return RELIC_LLAGA;
    default:                     return -1;
    }
}

static int calc_max_hp(void) {
    int full_hp = BAL(hero_hp_base, ARPG_HP_BASE) + (g_arpg_level - 1) * BAL(hero_hp_level, ARPG_HP_PER_LEVEL) + g_mods.max_hp;
    int hp = upgrades_has_relic(RELIC_LLAGA) ? (full_hp + 1) / 2 : full_hp;
    return hp < 1 ? 1 : hp;
}

static int calc_max_mana(void) {
    int m = BAL(hero_mana_base, ARPG_MANA_BASE) + (g_arpg_level - 1) * BAL(hero_mana_level, ARPG_MANA_PER_LEVEL) + g_mods.max_mana;
    return m < 10 ? 10 : m;
}

static void compute_delta(InvModDelta *d) {
    memset(d, 0, sizeof(*d));
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++) {
        for (int k = 0; k < arpg_inv_socket_count(s); k++) {
            const ArpgInvItem *it = arpg_inv_socket_item(s, k);
            if (!it) continue;
            for (int i = 0; i < arpg_item_nlines(it); i++)
                line_add(d, it, arpg_item_line_kind(it, i), arpg_item_line_val(it, i));
            int bit = mech_relic_bit(it->mech);
            if (bit >= 0) d->relic_bits |= (uint16_t)(1u << bit);
        }
    }
    if (d->speed > ARPG_SPEED_CAP_PCT) d->speed = ARPG_SPEED_CAP_PCT;           // Velocidad del Pecho: +50 % en total
    int cp = d->charge_pct;
    if (cp > 75) cp = 75;
    if (cp < 0) cp = 0;
    d->charge = -(48 * cp + 50) / 100;
    d->range_rayo = (110 * d->range_rayo_pct + 50) / 100;
}

static void apply_delta(const InvModDelta *d) {
    g_mods.sniper_damage_pct += d->damage_rayo;
    g_mods.punch_damage_pct += d->damage_ejec;
    g_mods.sniper_aim += d->charge;
    g_mods.sniper_range += d->range_rayo;
    g_mods.remate_range_bonus += d->range_ejec;
    g_mods.max_hp += d->life;
    g_mods.speed_pct += d->speed;
    g_mods.max_mana += d->max_mana;
    g_mods.mana_regen_pct += d->mana_regen;
    g_mods.remate_heal_bonus += d->remate_heal;
}

void arpg_inv_apply(void) {
    fix_active_spell();
    InvModDelta d;
    compute_delta(&d);
    apply_delta(&d);
    for (int id = 0; id < UPG_RELIC_COUNT; id++)
        if (d.relic_bits & (1u << id)) upgrades_grant_relic(id);
    s_last = d;
    s_have_last = 1;
}

void arpg_inv_ensure_applied(void) {
    if (!s_have_last) arpg_inv_recalc();
}

// En vivo: aplica solo la diferencia de líneas, actualiza reliquias por mecánica y recalcula
// Vida máx. y Maná máx. de g_player_state al instante.
void arpg_inv_recalc(void) {
    expel_from_locked_sockets();
    InvModDelta d;
    compute_delta(&d);
    if (!s_have_last) {
        memset(&s_last, 0, sizeof(s_last));
        s_have_last = 1;
    }
    InvModDelta diff;
    diff.damage_rayo = d.damage_rayo - s_last.damage_rayo;
    diff.damage_ejec = d.damage_ejec - s_last.damage_ejec;
    diff.charge_pct = 0;
    diff.range_rayo_pct = 0;
    diff.charge = d.charge - s_last.charge;
    diff.range_rayo = d.range_rayo - s_last.range_rayo;
    diff.range_ejec = d.range_ejec - s_last.range_ejec;
    diff.life = d.life - s_last.life;
    diff.speed = d.speed - s_last.speed;
    diff.max_mana = d.max_mana - s_last.max_mana;
    diff.mana_regen = d.mana_regen - s_last.mana_regen;
    diff.remate_heal = d.remate_heal - s_last.remate_heal;
    diff.relic_bits = 0;
    apply_delta(&diff);
    for (int id = 0; id < UPG_RELIC_COUNT; id++) {
        int was = (s_last.relic_bits >> id) & 1, now = (d.relic_bits >> id) & 1;
        if (was && !now) upgrades_revoke_relic(id);
        else if (!was && now) upgrades_grant_relic(id);
    }
    if (g_player_state.max_hp > 0) {
        int new_max_hp = calc_max_hp();
        g_player_state.max_hp = new_max_hp;
        if (g_player_state.hp > new_max_hp) g_player_state.hp = new_max_hp;
        if (g_player_state.hp < 1 && !g_player_state.is_dead) g_player_state.hp = 1;

        int new_max_mana = calc_max_mana();
        g_player_state.max_mana = new_max_mana;
        if (g_player_state.mana > new_max_mana) g_player_state.mana = new_max_mana;
    }
    s_last = d;
}

int arpg_inv_preview_socket(int bag_index, int school, int socket, ArpgInvPreview *out) {
    if (!out) return 0;
    for (int i = 0; i < ARPG_LINE_COUNT; i++) { out->before[i] = 0; out->after[i] = 0; }
    out->valid = 0;
    if ((unsigned)bag_index >= ARPG_INV_BAG) return 0;
    if ((unsigned)socket >= (unsigned)arpg_inv_socket_count(school)) return 0;
    const ArpgInvItem *item = arpg_inv_bag_item(bag_index);
    if (!socket_accepts(item, school)) return 0;

    // Mismo recorrido que compute_delta(): solo los engarces de esa escuela y sus líneas.
    for (int k = 0; k < arpg_inv_socket_count(school); k++) {
        const ArpgInvItem *cur = arpg_inv_socket_item(school, k);
        const ArpgInvItem *use = (k == socket) ? item : cur;
        if (cur)
            for (int i = 0; i < arpg_item_nlines(cur); i++)
                out->before[arpg_item_line_kind(cur, i)] += arpg_item_line_val(cur, i);
        if (use)
            for (int i = 0; i < arpg_item_nlines(use); i++)
                out->after[arpg_item_line_kind(use, i)] += arpg_item_line_val(use, i);
    }
    out->valid = 1;
    return 1;
}

const char *arpg_inv_rarity_name(int rarity) {
    return rarity_ok((uint8_t)rarity) ? s_rarity_name[rarity] : "";
}

const char *arpg_inv_school_name(int school) {
    return ((unsigned)school < ARPG_INV_SCHOOLS) ? s_school_name[school] : "";
}

const char *arpg_inv_mechanic_name(int mech) {
    return ((unsigned)mech < (unsigned)MECH_COUNT) ? s_mech_name[mech] : "";
}

const char *arpg_inv_mechanic_desc(int mech) {
    return ((unsigned)mech < (unsigned)MECH_COUNT) ? s_mech_desc[mech] : "";
}

static int default_mech_val(int mech) {
    switch (mech) {
    case ARPG_MECH_LANZA:        return 0;        // legendaria sin cifra: atraviesa y nada más
    case ARPG_MECH_LLAMA_VOTIVA: return 24;
    case ARPG_MECH_ABSOLUCION:   return 60;
    case ARPG_MECH_REDIL:        return 100;
    case ARPG_MECH_VIA_CRUCIS:   return 30;
    case ARPG_MECH_JUICIO:       return 30;
    case ARPG_MECH_AUTO_FE:      return 100;
    case ARPG_MECH_CILICIO:      return 20;
    case ARPG_MECH_PIRA:         return 75;
    case ARPG_MECH_LLAGA:        return 20;
    case ARPG_MECH_MARTIRIO:     return 60;
    case ARPG_MECH_FLAGELADO:    return 100;
    case ARPG_MECH_VIATICO:      return 20;
    case ARPG_MECH_CADENA_PENITENTE: return 20;
    case ARPG_MECH_REVENTADO:    return 120;
    case ARPG_MECH_PROCESION:
    case ARPG_MECH_VELATORIO:
    case ARPG_MECH_DESACATO:
    case ARPG_MECH_SACRIFICIO:   return 0;       // sin cifra propia: ninguna ficha la muestra
    default:                     return 10;
    }
}

int arpg_inv_mechanic_value(int mech) {
    int best = 0;
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++) {
        for (int k = 0; k < arpg_inv_socket_count(s); k++) {
            const ArpgInvItem *it = arpg_inv_socket_item(s, k);
            if (!it || it->mech != mech) continue;
            int v = it->mech_val > 0 ? (int)it->mech_val : default_mech_val(mech);
            if (v > best) best = v;
        }
    }
    return best;
}

static int cilicio_ring_of(const ArpgInvItem *it) {
    const int r = it && it->name_id ? (int)it->name_id : ARPG_CILICIO_RING_BASE;      // sin tamaño guardado (partida vieja): el aro de siempre
    return r < ARPG_CILICIO_RING_MIN ? ARPG_CILICIO_RING_MIN : (r > ARPG_CILICIO_RING_MAX ? ARPG_CILICIO_RING_MAX : r);
}

// Aro del Cilicio equipado (px de suelo). Con dos equipados, la mayor de las dos cifras (cada cifra por separado, como arpg_inv_mechanic_value).
// Una legendaria no cuenta: su name_id es un nombre propio, no un tamaño.
int arpg_inv_cilicio_ring(void) {
    int best = 0;
    for (int s = 0; s < ARPG_INV_SCHOOLS; s++) {
        for (int k = 0; k < arpg_inv_socket_count(s); k++) {
            const ArpgInvItem *it = arpg_inv_socket_item(s, k);
            if (!it || it->mech != ARPG_MECH_CILICIO || it->rarity == ARPG_RAR_LEGENDARY) continue;
            const int r = cilicio_ring_of(it);
            if (r > best) best = r;
        }
    }
    return best ? best : ARPG_CILICIO_RING_BASE;
}

int arpg_inv_mechanic_stat2(const ArpgInvItem *it, char *name, int nn, char *val, int nv) {
    if (!it || it->mech != ARPG_MECH_CILICIO || it->rarity == ARPG_RAR_LEGENDARY) return 0;
    snprintf(name, (size_t)nn, "Tamaño del aro");
    snprintf(val, (size_t)nv, "%d px", cilicio_ring_of(it));
    return 1;
}

void arpg_inv_mechanic_format(const ArpgInvItem *it, char *buf, int n) {
    if (!buf || n <= 0) return;
    buf[0] = 0;
    if (!it || it->mech == ARPG_MECH_NONE) return;
    snprintf(buf, (size_t)n, "%s", arpg_inv_mechanic_desc(it->mech));
}

int arpg_inv_mechanic_stat(const ArpgInvItem *it, char *name, int nn, char *val, int nv) {
    if (!it || (unsigned)it->mech >= (unsigned)MECH_COUNT || !s_mech_stat_name[it->mech]) return 0;
    if (it->rarity == ARPG_RAR_LEGENDARY) return 0;      // una legendaria muestra solo su efecto, sin cifras
    int v = it->mech_val > 0 ? (int)it->mech_val : default_mech_val(it->mech);
    snprintf(name, (size_t)nn, "%s", s_mech_stat_name[it->mech]);
    snprintf(val, (size_t)nv, s_mech_stat_fmt[it->mech], v);
    return 1;
}

const char *arpg_inv_line_name(int kind) {
    return ((unsigned)kind < ARPG_LINE_COUNT) ? s_line_name[kind] : "";
}

int arpg_inv_line_is_pct(int kind) {
    switch (kind) {
    case ARPG_LINE_DAMAGE:
    case ARPG_LINE_CHARGE:
    case ARPG_LINE_RANGE:
    case ARPG_LINE_BURN:
    case ARPG_LINE_SPEED:
    case ARPG_LINE_MANA_REGEN:
    case ARPG_LINE_RADIUS:
    case ARPG_LINE_WAIT:
    case ARPG_LINE_COST:
    case ARPG_LINE_LEV_DURACION:
        return 1;
    default:
        return 0;
    }
}

// Sufijo de una línea: [0] tras el valor con signo, [1] tras el "antes->después".
static int line_suffix(int kind) {
    if (arpg_inv_line_is_pct(kind)) return 0;
    return kind == ARPG_LINE_LEV_SEQUITO ? 1 : 3;
}
static const char *const s_suffix_val[4] = { " %", "", " px", " pts" };
static const char *const s_suffix_delta[4] = { "%", "", " px", " pts" };

void arpg_inv_line_format(int kind, int val, char *buf, int n) {
    if (!buf || n <= 0) return;
    snprintf(buf, (size_t)n, "%+d%s", val, s_suffix_val[line_suffix(kind)]);
}

void arpg_inv_line_format_delta(int kind, int before, int after, char *buf, int n) {
    if (!buf || n <= 0) return;
    snprintf(buf, (size_t)n, "%d->%d%s", before, after, s_suffix_delta[line_suffix(kind)]);
}

// Base real de una línea porcentual en esa escuela (px, pts o décimas de segundo) para dar el valor real
// entre paréntesis. unit: 1 = px, 2 = pts, 3 = décimas de segundo (negativo = más rápido). 0 = sin base.
static int line_real(int school, int kind, int val, int *unit) {
    *unit = 0;
    if (school == ARPG_SCHOOL_RAYO) {
        if (kind == ARPG_LINE_RANGE) { *unit = 1; return (110 * val + (val < 0 ? -50 : 50)) / 100; }
        if (kind == ARPG_LINE_CHARGE) {
            int cp = val > 75 ? 75 : val;
            *unit = 3;
            return -(((48 * cp + 50) / 100) * 10 + 30) / 60;
        }
    } else if (school == ARPG_SCHOOL_EJECUCION) {
        if (kind == ARPG_LINE_RANGE) { *unit = 1; return (REMATE_RANGE * val + 50) / 100; }
        if (kind == ARPG_LINE_DAMAGE) { *unit = 2; return punch_combo_damage(100 + val) - punch_combo_damage(100); }
    } else if (school == ARPG_SCHOOL_GLIFO) {
        if (kind == ARPG_LINE_RADIUS) { *unit = 1; return (ARPG_GLIFO_RADIUS * val + 50) / 100; }
        if (kind == ARPG_LINE_DAMAGE) { *unit = 2; return (ARPG_GLIFO_DAMAGE * val + 50) / 100; }
    } else if (school == ARPG_SCHOOL_LEVANTAR) {
        if (kind == ARPG_LINE_LEV_DURACION) { *unit = 3; return 2 * val; }   // décimas de segundo sobre los 20 s de base
    }
    return 0;
}

static void fmt_tenths(char *buf, int n, int t) {      // décimas de segundo con signo -> "0,8" / "-0,1"
    int neg = t < 0;
    if (neg) t = -t;
    if (t > 999) t = 999;
    snprintf(buf, (size_t)n, "%s%d,%d", neg ? "-" : "", t / 10, t % 10);
}

void arpg_inv_line_format_real(int school, int kind, int val, char *buf, int n) {
    if (!buf || n <= 0) return;
    arpg_inv_line_format(kind, val, buf, n);
    int unit;
    int real = line_real(school, kind, val, &unit);
    if (!unit || real == 0) return;
    size_t len = strlen(buf);
    if (len + 2 >= (size_t)n) return;
    char *p = buf + len;
    int left = n - (int)len;
    if (unit == 1) snprintf(p, (size_t)left, " (%+d px)", real);
    else if (unit == 2) snprintf(p, (size_t)left, " (%+d)", real);
    else {
        char t[12];
        fmt_tenths(t, sizeof(t), real);
        if (real > 0) snprintf(p, (size_t)left, " (+%s s)", t);
        else snprintf(p, (size_t)left, " (%s s)", t);
    }
}

// ---------------------------------------------------------------------------
// Ficha de la escuela: totales reales con la base. Lee g_mods (lo que ya aplica arpg_inv_apply) y las
// mismas constantes que usan weapons.c, punch.c, remate.c, glifo.c y gameplay.c.
// ---------------------------------------------------------------------------

static ArpgSheetRow *sheet_next(ArpgSheetRow *rows, int *n, int max, int group, const char *name) {
    if (*n >= max) return 0;
    ArpgSheetRow *r = &rows[(*n)++];
    r->group = (uint8_t)group;
    snprintf(r->name, sizeof(r->name), "%s", name);
    r->val[0] = 0;
    return r;
}

// base -> total con unidad; si no cambia, solo el total.
static void put_arrow(ArpgSheetRow *rows, int *n, int max, const char *name, int base, int total, const char *unit) {
    ArpgSheetRow *r = sheet_next(rows, n, max, 0, name);
    if (!r) return;
    if (unit[0] == '%') {                   // porcentaje: la unidad en los dos extremos ("20 % -> 35 %")
        if (base == total) snprintf(r->val, sizeof(r->val), "%d %%", total);
        else snprintf(r->val, sizeof(r->val), "%d %% -> %d %%", base, total);
    } else if (base == total) snprintf(r->val, sizeof(r->val), "%d%s%s", total, unit[0] ? " " : "", unit);
    else snprintf(r->val, sizeof(r->val), "%d -> %d%s%s", base, total, unit[0] ? " " : "", unit);
}

static void put_secs(ArpgSheetRow *rows, int *n, int max, const char *name, int base_t, int total_t) {
    ArpgSheetRow *r = sheet_next(rows, n, max, 0, name);
    if (!r) return;
    char a[10], b[10];
    fmt_tenths(a, sizeof(a), base_t);
    fmt_tenths(b, sizeof(b), total_t);
    if (base_t == total_t) snprintf(r->val, sizeof(r->val), "%s s", a);
    else snprintf(r->val, sizeof(r->val), "%s -> %s s", a, b);
}

static int rayo_damage_total(void) {
    int pct = g_mods.sniper_damage_pct;
    return ARPG_RAY_DAMAGE * pct / 100;
}
static int rayo_range_total(void) { return 110 + g_mods.sniper_range; }
static int rayo_charge_frames(void) { return 48 + g_mods.sniper_aim; }
static int ejec_damage_total(void) { return punch_combo_damage(g_mods.punch_damage_pct); }
static int ejec_range_total(void) { return REMATE_RANGE * (100 + g_mods.remate_range_bonus) / 100; }
static int glifo_damage_total(void) { return ARPG_GLIFO_DAMAGE * (100 + arpg_inv_glifo_line(ARPG_LINE_DAMAGE)) / 100; }
static int glifo_radius_total(void) { return ARPG_GLIFO_RADIUS * (100 + arpg_inv_glifo_line(ARPG_LINE_RADIUS)) / 100; }
static int glifo_wait_k(void) {
    int k = 100 - arpg_inv_glifo_line(ARPG_LINE_WAIT);
    return k < ARPG_GLIFO_WAIT_MIN_PCT ? ARPG_GLIFO_WAIT_MIN_PCT : k;
}
static int tenths_of_frames(int frames) { return (frames * 10 + 30) / 60; }

int arpg_inv_sheet(int school, ArpgSheetRow *rows, int max) {
    int n = 0;
    ArpgSheetRow *r;
    if (!rows || max <= 0) return 0;
    switch (school) {
    case ARPG_SCHOOL_RAYO:
        put_arrow(rows, &n, max, "Daño", ARPG_RAY_DAMAGE, rayo_damage_total(), "");
        put_arrow(rows, &n, max, "Alcance", 110, rayo_range_total(), "px");
        put_secs(rows, &n, max, "Carga", tenths_of_frames(48), tenths_of_frames(rayo_charge_frames()));
        put_arrow(rows, &n, max, "Maná", ARPG_RAY_COST, arpg_inv_ray_cost(), "");
        if (g_mods.fire_dmg_pct != 100) put_arrow(rows, &n, max, "Quemadura", 100, g_mods.fire_dmg_pct, "%");
        break;
    case ARPG_SCHOOL_EJECUCION:
        put_arrow(rows, &n, max, "Daño", punch_combo_damage(100), ejec_damage_total(), "");
        put_arrow(rows, &n, max, "Alcance", REMATE_RANGE, ejec_range_total(), "px");
        if (g_mods.remate_heal_bonus > 0 && (r = sheet_next(rows, &n, max, 0, "Cura remate")) != 0)
            snprintf(r->val, sizeof(r->val), "+%d pts", g_mods.remate_heal_bonus);
        break;
    case ARPG_SCHOOL_GLIFO:
        put_arrow(rows, &n, max, "Daño", ARPG_GLIFO_DAMAGE, glifo_damage_total(), "");
        put_arrow(rows, &n, max, "Radio", ARPG_GLIFO_RADIUS, glifo_radius_total(), "px");
        put_secs(rows, &n, max, "Espera",
                 tenths_of_frames(ARPG_GLIFO_OPEN_FRAMES + ARPG_GLIFO_WAIT_FRAMES),
                 tenths_of_frames((ARPG_GLIFO_OPEN_FRAMES + ARPG_GLIFO_WAIT_FRAMES) * glifo_wait_k() / 100));
        put_arrow(rows, &n, max, "Maná", ARPG_GLIFO_COST, arpg_inv_glifo_cost(), "");
        break;
    case ARPG_SCHOOL_LEVANTAR:
        put_arrow(rows, &n, max, "Maná", LEV_MANA_COST, LEV_MANA_COST, "");
        put_arrow(rows, &n, max, "Séquito", LEV_SEQUITO_BASE, lev_sequito(), "");
        put_secs(rows, &n, max, "Duración", tenths_of_frames(LEV_DURACION_BASE_FRAMES), tenths_of_frames(lev_duracion_frames()));
        put_arrow(rows, &n, max, "Potencia", LEV_POTENCIA_BASE_PCT, lev_potencia_pct(), "%");
        break;
    case ARPG_SCHOOL_PECHO: {
        int denom = 100 + g_mods.mana_regen_pct;
        if (denom < 25) denom = 25;                                              // same clamps as player_regen_mana()
        int period = (BAL(mana_regen_frames, ARPG_MANA_REGEN_FRAMES) * 100) / denom;
        if (period < 6) period = 6;
        char t[10];
        put_arrow(rows, &n, max, "Nivel", g_arpg_level, g_arpg_level, "");
        put_arrow(rows, &n, max, "Vida", calc_max_hp(), calc_max_hp(), "");
        put_arrow(rows, &n, max, "Maná", calc_max_mana(), calc_max_mana(), "");
        fmt_tenths(t, sizeof(t), tenths_of_frames(period));
        if ((r = sheet_next(rows, &n, max, 0, "Regen. maná")) != 0) snprintf(r->val, sizeof(r->val), "1 pt / %s s", t);
        put_arrow(rows, &n, max, "Velocidad", g_mods.speed_pct, g_mods.speed_pct, "%");
        break;
    }
    default: break;
    }
    return n;
}

const char *arpg_inv_item_name(const ArpgInvItem *it) {
    if (!it || it->kind == ARPG_ITEM_EMPTY) return "";
    if (it->kind == ARPG_ITEM_TOME) {
        if (it->school == ARPG_SCHOOL_GLIFO) return "Tomo de Glifo";
        if (it->school == ARPG_SCHOOL_LEVANTAR) return "Tomo de Levantar";
        return "Tomo de Rayo";
    }
    if (it->kind == ARPG_ITEM_RAYO) return "Rayo";
    if (it->rarity == ARPG_RAR_LEGENDARY && it->name_id > 0 && it->name_id < (uint8_t)(sizeof(s_legendary_name) / sizeof(s_legendary_name[0])))
        return s_legendary_name[it->name_id];
    if (it->mech != ARPG_MECH_NONE) return arpg_inv_mechanic_name(it->mech);
    switch (it->school) {
    case ARPG_SCHOOL_RAYO:      return "Punta de Lanza";
    case ARPG_SCHOOL_EJECUCION: return "Nudillera Votiva";
    case ARPG_SCHOOL_GLIFO:     return "Hostia de Glifo";
    case ARPG_SCHOOL_LEVANTAR:  return "Cráneo Votivo";
    case ARPG_SCHOOL_PECHO:     return "Sagrado Corazón";
    default:                    return "Reliquia";
    }
}

// ---------------------------------------------------------------------------
// Generador de reliquias de la protodemo (Rayo, Ejecución, Pecho)
// ---------------------------------------------------------------------------

static uint32_t roll_u32(uint32_t *rng) {
    uint32_t x = *rng;
    if (!x) x = 0x6D2B79F5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *rng = x;
    return x;
}

static int roll_range(uint32_t *rng, int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + (int)(roll_u32(rng) % (uint32_t)(hi - lo + 1));
}

// Rango base de cada línea (ARPG_LINE_*): su media (lo+hi)/2 es la del sistema anterior y de ella sale la media por nivel (line_mean_x100).
// Las de Levantar (últimas cuatro; la de Radio está retirada) no escalan con el nivel y su máximo es el tope del diseño (DESIGN.md 18).
static const uint8_t s_line_range[ARPG_LINE_COUNT][2] = {
    {6, 12}, {6, 12}, {8, 16}, {6, 14}, {10, 20}, {3, 6}, {8, 16}, {3, 8}, {4, 10}, {2, 4}, {4, 9}, {4, 9},
    {1, 2}, {16, 40}, {10, 40}, {5, 20}
};
// Tamaño y regeneración a un tercio (DESIGN.md 5, decidido 2026-12-03): Radio del Glifo, Alcance del Rayo y Regen. maná del Pecho tienen su rango
// en la tabla de arriba o aquí; el Alcance de Ejecución (puñetazo y remate) sigue en {8, 16}, así que el rango del Alcance depende de la escuela.
static const uint8_t s_rayo_range[2] = {2, 4};
static const uint8_t *line_range(int school, int kind) {
    return (kind == ARPG_LINE_RANGE && school == ARPG_SCHOOL_RAYO) ? s_rayo_range : s_line_range[kind];
}

// Campana de Gauss en enteros (DESIGN.md §5, «Rarezas y cifras»): suma de 12 uniformes de 0..999, que ya tiene desviación 1000 (milésimas de σ)
// y media 5994 (12 × 499,5). Devuelve la desviación z en milésimas de σ, cortada a ±3σ.
static int bell_z(uint32_t *rng) {
    int sum = 0;
    for (int i = 0; i < 12; i++) sum += (int)(roll_u32(rng) % 1000u);
    const int z = sum - 5994;
    return z < -3000 ? -3000 : (z > 3000 ? 3000 : z);
}

// Cifra sorteada en la campana: media (×100) con desviación del 25 % de la media (σ = media/4), cortada a ±3σ; sin el tope ni el mínimo de cada cifra.
static int bell_value(int mean_x100, uint32_t *rng) {
    const int z = bell_z(rng);
    return (int)(((int64_t)mean_x100 * (4000 + z) + 200000) / 400000);
}

// Media (×100) de una línea de stat a ese nivel: la media del sistema anterior para una pieza de enemigo normal. Antes: base × nivel × (100 + rareza×8) / 100
// con la base reescalada ×10/9 (Daño del Rayo común de Nv.1 = +10 %, Nv.30 = +300 %) y la rareza media de la tabla vieja del enemigo normal (0,35 -> x1,028):
// (lo+hi)/2 × nivel × 10/9 × 1,028 × 100 = (lo+hi) × nivel × 57,11. Lineal en el nivel; la rareza ya no cambia nada.
static int line_mean_x100(int school, int kind, int lvl) {
    const uint8_t *r = line_range(school, kind);
    return ((int)r[0] + (int)r[1]) * lvl * 5711 / 100;
}

// Valor de una línea de stat: campana alrededor de su media por nivel (cada línea se sortea por separado), nunca bajo 1 ni sobre su tope.
// Topes de siempre: Carga 60, Espera y Coste 45, Velocidad ARPG_SPEED_CAP_PCT. Las de Levantar: Séquito absoluto; Duración y Potencia, campana sobre
// la media de su rango con el máximo del rango como tope del diseño.
static int16_t roll_line_value(int school, int kind, int level, uint32_t *rng) {
    if (kind >= ARPG_LINE_LEV_SEQUITO) {
        if (kind == ARPG_LINE_LEV_SEQUITO) return (int16_t)roll_range(rng, s_line_range[kind][0], s_line_range[kind][1]);   // absoluto
        const int v = bell_value(((int)s_line_range[kind][0] + (int)s_line_range[kind][1]) * 50 * 1028 / 1000, rng);
        return (int16_t)(v > s_line_range[kind][1] ? s_line_range[kind][1] : (v < 1 ? 1 : v));
    }
    const int lvl = level < 1 ? 1 : (level > 99 ? 99 : level);
    int val = bell_value(line_mean_x100(school, kind, lvl), rng);
    if (kind == ARPG_LINE_CHARGE && val > 60) val = 60;
    if ((kind == ARPG_LINE_WAIT || kind == ARPG_LINE_COST) && val > 45) val = 45;
    if (kind == ARPG_LINE_SPEED && val > ARPG_SPEED_CAP_PCT) val = ARPG_SPEED_CAP_PCT;   // tope por linea
    if (val < 1) val = 1;
    return (int16_t)val;
}

// Elige una línea de la escuela que no esté ya en `used` (máscara de ARPG_LINE_*): una reliquia no repite línea.
static void roll_line_for_school(int school, int level, unsigned used, uint32_t *rng, uint8_t *out_kind, int16_t *out_val) {
    static const uint8_t rayo_lines[]  = { ARPG_LINE_DAMAGE, ARPG_LINE_CHARGE, ARPG_LINE_RANGE, ARPG_LINE_COST };
    static const uint8_t ejec_lines[]  = { ARPG_LINE_DAMAGE, ARPG_LINE_RANGE, ARPG_LINE_REMATE_HEAL };
    static const uint8_t pecho_lines[] = { ARPG_LINE_LIFE, ARPG_LINE_MANA, ARPG_LINE_MANA_REGEN, ARPG_LINE_SPEED };
    static const uint8_t glifo_lines[] = { ARPG_LINE_DAMAGE, ARPG_LINE_RADIUS, ARPG_LINE_WAIT, ARPG_LINE_COST };
    static const uint8_t lev_lines[]   = { ARPG_LINE_LEV_SEQUITO, ARPG_LINE_LEV_DURACION, ARPG_LINE_LEV_POTENCIA };

    const uint8_t *pool = rayo_lines;
    int count = 4;
    if (school == ARPG_SCHOOL_EJECUCION) pool = ejec_lines;
    else if (school == ARPG_SCHOOL_PECHO) { pool = pecho_lines; count = 4; }
    else if (school == ARPG_SCHOOL_GLIFO) { pool = glifo_lines; count = 4; }
    else if (school == ARPG_SCHOOL_LEVANTAR) { pool = lev_lines; count = 3; }

    uint8_t avail[4];
    int na = 0;
    for (int i = 0; i < count; i++) if (!(used & (1u << pool[i]))) avail[na++] = pool[i];
    if (na == 0) for (int i = 0; i < count; i++) avail[na++] = pool[i];
    const uint8_t kind = avail[roll_u32(rng) % (uint32_t)na];
    *out_kind = kind;
    *out_val = roll_line_value(school, kind, level, rng);
}

// Pasivas de la demo que pueden caer en el botín (DESIGN.md §5). min_lvl = nivel de reliquia desde el que sale;
// weight = peso frente a las demás de su escuela. Las del banco (Auto de Fe, Zarza, Sed de Ceniza, Prisa, Brasa, Martirio, Viático,
// Corazón Flagelado, Sacrificio, Exvoto reventado...) y toda Levantar quedan fuera. Las legendarias van aparte (roll_legendary).
typedef struct { uint8_t mech, school, min_lvl, weight; } LootPassive;
static const LootPassive s_loot_passives[] = {
    { ARPG_MECH_LLAMA_VOTIVA, ARPG_SCHOOL_RAYO,      1, 1 },
    { ARPG_MECH_VIA_CRUCIS,   ARPG_SCHOOL_RAYO,      4, 1 },
    { ARPG_MECH_REDIL,        ARPG_SCHOOL_GLIFO,     1, 1 },
    { ARPG_MECH_JUICIO,       ARPG_SCHOOL_GLIFO,     4, 1 },
    { ARPG_MECH_ABSOLUCION,   ARPG_SCHOOL_EJECUCION, 1, 2 },
    { ARPG_MECH_PIRA,         ARPG_SCHOOL_EJECUCION, 3, 1 },
    { ARPG_MECH_CILICIO,      ARPG_SCHOOL_PECHO,     1, 1 },
    { ARPG_MECH_LLAGA,        ARPG_SCHOOL_PECHO,     4, 1 },
};

static int loot_passive_min_lvl(int mech) {
    for (int i = 0; i < TABLE_LEN(s_loot_passives); i++) if (s_loot_passives[i].mech == mech) return s_loot_passives[i].min_lvl;
    return 1;
}

// Pasiva elegible de la escuela para una pieza de ese nivel (peso, nivel mínimo, pasiva de premio ya entregada), o ARPG_MECH_NONE.
static int pick_passive(int school, int level, uint32_t *rng) {
    int total = 0;
    for (int i = 0; i < TABLE_LEN(s_loot_passives); i++) {
        const LootPassive *p = &s_loot_passives[i];
        if (p->school == school && p->min_lvl <= level && arpg_quest_prize_open(p->mech)) total += p->weight;
    }
    if (total == 0) return ARPG_MECH_NONE;
    int r = (int)(roll_u32(rng) % (uint32_t)total);
    for (int i = 0; i < TABLE_LEN(s_loot_passives); i++) {
        const LootPassive *p = &s_loot_passives[i];
        if (p->school != school || p->min_lvl > level || !arpg_quest_prize_open(p->mech)) continue;
        if (r < p->weight) return p->mech;
        r -= p->weight;
    }
    return ARPG_MECH_NONE;
}

// Cifra de una pasiva (mech_val): campana alrededor de la media de su nivel (DESIGN.md §5), nunca bajo su mínimo útil ni sobre su tope. La media es el valor
// esperado del sistema anterior para una pieza de enemigo normal con esa pasiva (la tabla vieja del normal solo daba pasiva en la Rara, rareza 2):
// base × (100 + (nivel - nivel_mín)×10 + 20) / 100; Absolución, Vía Crucis y Juicio tenían su curva propia, sin rareza.
typedef struct { int mean_x100, lo, hi; } PassiveFig;
static PassiveFig passive_fig(int mech, int lvl) {
    const int rel = lvl - loot_passive_min_lvl(mech);
    const int up = (rel > 0 ? rel : 0) * 10 + 120;           // x100: 100 + nivel×10 + rareza 2 × 10
    PassiveFig f = { 1000, 5, 250 };
    switch (mech) {
    case ARPG_MECH_ABSOLUCION: f.mean_x100 = (60 + (lvl - 1) * 10) * 100; f.lo = 20; f.hi = 100; break;                       // 60 % a Nv.1; tope 100 %
    case ARPG_MECH_VIA_CRUCIS: f.mean_x100 = (30 + (lvl > 4 ? lvl - 4 : 0) * 3) * 100; f.lo = 10; f.hi = 250; break;         // 30 % a Nv.4, +3 por nivel
    case ARPG_MECH_JUICIO:     f.mean_x100 = 3000 + ((lvl > 4 ? lvl - 4 : 0) * 2000) / 26; f.lo = 15; f.hi = 50; break;      // 30 % a Nv.4 -> 50 % a Nv.30
    case ARPG_MECH_REDIL:      f.mean_x100 = 100 * (120 + (lvl > 1 ? lvl - 1 : 0) * 10) * 100 / 120; f.lo = 20; f.hi = 250; break;   // fuerza del tiron; tope 250 %: nunca pasa del centro
    case ARPG_MECH_LLAMA_VOTIVA: f.mean_x100 = 25 * up; f.lo = 12; f.hi = 150; break;                                          // daño/s, base 18..32
    case ARPG_MECH_CILICIO:      f.mean_x100 = 8 * up; f.lo = 4; f.hi = 50; break;                                              // daño/s, media ~10 a Nv.1
    case ARPG_MECH_PIRA:         f.mean_x100 = 70 * up; f.lo = 40; f.hi = 220; break;                                          // base 55..85
    case ARPG_MECH_LLAGA:        f.mean_x100 = 37 * up / 2; f.lo = 12; f.hi = 45; break;                                       // base 15..22
    default: f.mean_x100 = 10 * up; break;
    }
    return f;
}

static uint8_t passive_value(int mech, int lvl, uint32_t *rng) {
    const PassiveFig f = passive_fig(mech, lvl);
    int v = bell_value(f.mean_x100, rng);
    if (v < f.lo) v = f.lo;
    if (v > f.hi) v = f.hi;
    return (uint8_t)v;
}

// Tamaño del aro del Cilicio (px de suelo, el radio que prende y que se dibuja): media por nivel desde el aro de siempre (ARPG_CILICIO_RING_BASE a Nv.1)
// con +2 px por nivel (el triple se alcanza de media en Nv.30, como las demás cifras); rango total de la mitad al triple del aro de siempre, el triple como tope. Se guarda en name_id (libre en una pieza con pasiva).
static uint8_t cilicio_ring_roll(int lvl, uint32_t *rng) {
    int v = bell_value((ARPG_CILICIO_RING_BASE + (lvl - 1) * 2) * 100, rng);
    if (v < ARPG_CILICIO_RING_MIN) v = ARPG_CILICIO_RING_MIN;
    if (v > ARPG_CILICIO_RING_MAX) v = ARPG_CILICIO_RING_MAX;
    return (uint8_t)v;
}

// Pesos de rareza por tipo de enemigo (Común / Rara / Épica, suman 100): normal 70/25/5, élite 45/40/15, jefe 20/50/30 (DESIGN.md §5). El cofre usa la del élite.
static const uint8_t s_loot_rarity[5][3] = {
    { 70, 25,  5 },    // ARPG_LOOT_BEBE: enemigo normal
    { 70, 25,  5 },    // ARPG_LOOT_MEDIO: Monaguillo, Monja de cera (normales)
    { 45, 40, 15 },    // ARPG_LOOT_GRANDE: élites: Párroco, Súper Monja, Ojo, Cireneo
    { 45, 40, 15 },    // ARPG_LOOT_COFRE
    { 20, 50, 30 },    // ARPG_LOOT_JEFE
};

int arpg_loot_rarity(int table, uint32_t *rng) {
    if (table < 0 || table > ARPG_LOOT_JEFE) table = ARPG_LOOT_COFRE;
    const uint8_t *w = s_loot_rarity[table];
    const int r = (int)(roll_u32(rng) % 100u);
    if (r < w[0]) return ARPG_RAR_COMMON;
    if (r < w[0] + w[1]) return ARPG_RAR_RARE;
    return ARPG_RAR_EPIC;
}

// Nivel de lo que cae: campana sobre el nivel del héroe + escalón del enemigo.
// Centro = nivel del héroe + escalón (sin techo de sala). Desviación: 0 80 %, +1 15 %, +2 5 % (sin cola). Mínimo Nv.1, máximo Nv.99.
int arpg_loot_level(int peldano, int escalon, uint32_t *rng) {
    static const uint8_t peldano_nivel[5] = { 2, 2, 3, 4, 6 };
    if (peldano < 1) peldano = 1;
    if (peldano > 4) peldano = 4;
    const int hero = g_arpg.level ? (int)g_arpg.level : 1;
    const int base = hero;   // sin techo de sala (decidido por el usuario 2026-12-01)
    (void)peldano_nivel;
    const int r = (int)(roll_u32(rng) % 100u);
    int d;
    if (r < 80) d = 0;
    else if (r < 95) d = 1;
    else d = 2;
    int lvl = base + escalon + d;
    if (lvl < 1) lvl = 1;
    if (lvl > 99) lvl = 99;
    return lvl;
}

// Legendaria del botín: Lanza de Longinos (Rayo, solo si su misión está entregada) o Ampolla del Santo Óleo (Glifo). Sin líneas.
static void roll_legendary(ArpgInvItem *out, int lvl, uint32_t *rng) {
    const int lanza = arpg_quest_prize_open(ARPG_MECH_LANZA);
    const int pick_lanza = lanza && (roll_u32(rng) & 1u);
    if (pick_lanza) {
        item_make(out, ARPG_ITEM_RELIC, ARPG_SCHOOL_RAYO, ARPG_RAR_LEGENDARY, ARPG_MECH_LANZA);
        out->name_id = 7;
    } else {
        item_make(out, ARPG_ITEM_RELIC, ARPG_SCHOOL_GLIFO, ARPG_RAR_LEGENDARY, ARPG_MECH_DOBLE_SELLO);
        out->name_id = 4;
    }
    out->level = (uint8_t)lvl;
}

// Líneas por rareza: Común 1, Rara 2, Épica 3 (la rareza no toca ninguna cifra). La pasiva ocupa una de ellas y solo puede salir en Rara (1 de cada 3)
// o Épica (1 de cada 2), por sorteo; ninguna Común lleva pasiva. Sin pasiva (sorteo o ninguna elegible) todas las líneas son de stat.
int arpg_rarity_lines(int rarity) { return rarity <= ARPG_RAR_COMMON ? 1 : (rarity <= ARPG_RAR_RARE ? 2 : 3); }

void arpg_relic_roll_rarity(ArpgInvItem *out, int school, int level, int rarity, uint32_t *rng) {
    if (!out) return;
    const int lvl = level < 1 ? 1 : (level > 99 ? 99 : level);
    if (rarity < ARPG_RAR_COMMON) rarity = ARPG_RAR_COMMON;
    if (rarity == ARPG_RAR_UNCOMMON) rarity = ARPG_RAR_RARE;      // retired rarity
    if (rarity >= ARPG_RAR_LEGENDARY) { roll_legendary(out, lvl, rng); return; }
    if (school != ARPG_SCHOOL_RAYO && school != ARPG_SCHOOL_EJECUCION && school != ARPG_SCHOOL_PECHO &&
        school != ARPG_SCHOOL_GLIFO && school != ARPG_SCHOOL_LEVANTAR) {
        // Escuela del botín: Rayo 35, Ejecución 25, Pecho 20, Glifo 20 (Glifo solo con su tomo); Levantar nunca.
        const int glifo = arpg_inv_has_tome(ARPG_SCHOOL_GLIFO);
        const unsigned total = glifo ? 100u : 80u;
        const unsigned r = roll_u32(rng) % total;
        school = r < 35u ? ARPG_SCHOOL_RAYO : (r < 60u ? ARPG_SCHOOL_EJECUCION : (r < 80u ? ARPG_SCHOOL_PECHO : ARPG_SCHOOL_GLIFO));
    }
    int mech = ARPG_MECH_NONE;
    if (rarity >= ARPG_RAR_RARE && roll_u32(rng) % (rarity == ARPG_RAR_RARE ? 3u : 2u) == 0) mech = pick_passive(school, lvl, rng);

    item_make(out, ARPG_ITEM_RELIC, (uint8_t)school, (uint8_t)rarity, (uint8_t)mech);
    out->level = (uint8_t)lvl;
    if (mech != ARPG_MECH_NONE) {
        out->mech_val = passive_value(mech, lvl, rng);
        if (mech == ARPG_MECH_CILICIO) out->name_id = cilicio_ring_roll(lvl, rng);
    }

    const int nlines = arpg_rarity_lines(rarity) - (mech != ARPG_MECH_NONE ? 1 : 0);
    unsigned used = 0;
    for (int i = 0; i < nlines; i++) {
        uint8_t k = 0;
        int16_t v = 0;
        roll_line_for_school(school, lvl, used, rng, &k, &v);
        used |= 1u << k;
        item_line(out, k, v);
    }
}

void arpg_relic_roll_school(ArpgInvItem *out, int school, int level, int min_rarity, uint32_t *rng) {
    int rarity = arpg_loot_rarity(ARPG_LOOT_COFRE, rng);
    if (rarity < min_rarity) rarity = min_rarity;
    arpg_relic_roll_rarity(out, school, level, rarity, rng);
}

void arpg_relic_roll(ArpgInvItem *out, int level, int min_rarity, uint32_t *rng) {
    arpg_relic_roll_school(out, -1, level, min_rarity, rng);
}

// ---------------------------------------------------------------------------
// Levantar: lecturas de líneas
// ---------------------------------------------------------------------------

// Solo cuentan las reliquias engarzadas en el tomo de Levantar (como arpg_inv_glifo_line con Glifo).
static int lev_line(int kind) {
    int sum = 0;
    for (int k = 0; k < ARPG_INV_SOCKETS; k++) {
        const ArpgInvItem *it = &g_arpg.inv.socket[ARPG_SCHOOL_LEVANTAR][k];
        if (it->kind == ARPG_ITEM_EMPTY) continue;
        for (int i = 0; i < arpg_item_nlines(it); i++)
            if (arpg_item_line_kind(it, i) == kind) sum += arpg_item_line_val(it, i);
    }
    return sum;
}

int lev_potencia_pct(void) {
    int v = LEV_POTENCIA_BASE_PCT + lev_line(ARPG_LINE_LEV_POTENCIA);
    return v > 100 ? 100 : v;
}
int lev_sequito(void) {
    int v = LEV_SEQUITO_BASE + lev_line(ARPG_LINE_LEV_SEQUITO);
    if (arpg_inv_has_mechanic(ARPG_MECH_PROCESION)) v *= 2;
    return v > LEV_MAX ? LEV_MAX : v;
}
int lev_duracion_frames(void) { return LEV_DURACION_BASE_FRAMES * (100 + lev_line(ARPG_LINE_LEV_DURACION)) / 100; }
#if MINIROM
#include "minirom.h"
// Mini ROM ("mecanicas" of the JSON): a relic of that mechanic goes to the first free socket of its school (the known
// recipes when there is one, a plain Rare otherwise) and the tome of Glifo / Levantar is equipped so the school is usable.
void arpg_inv_minirom_equip(int mech) {
    int school;
    switch (mech) {
    case ARPG_MECH_PRISA: case ARPG_MECH_SED_CENIZA: case ARPG_MECH_LANZA: case ARPG_MECH_LLAMA_VOTIVA:
    case ARPG_MECH_BRASA: case ARPG_MECH_AUTO_FE: case ARPG_MECH_VIA_CRUCIS: school = ARPG_SCHOOL_RAYO; break;
    case ARPG_MECH_GLIFO: case ARPG_MECH_ZARZA: case ARPG_MECH_REDIL: case ARPG_MECH_DOBLE_SELLO: case ARPG_MECH_JUICIO: school = ARPG_SCHOOL_GLIFO; break;
    case ARPG_MECH_LEVANTAR: case ARPG_MECH_PROCESION: case ARPG_MECH_REVENTADO: case ARPG_MECH_CADENA_PENITENTE:
    case ARPG_MECH_VELATORIO: case ARPG_MECH_DESACATO: school = ARPG_SCHOOL_LEVANTAR; break;
    case ARPG_MECH_VIATICO: case ARPG_MECH_FLAGELADO: case ARPG_MECH_PIRA: case ARPG_MECH_SACRIFICIO: case ARPG_MECH_ABSOLUCION: school = ARPG_SCHOOL_EJECUCION; break;
    case ARPG_MECH_CILICIO: case ARPG_MECH_MARTIRIO: case ARPG_MECH_LLAGA: school = ARPG_SCHOOL_PECHO; break;
    default: return;
    }
    ArpgInventory *inv = &g_arpg.inv;
    for (int k = 0; k < ARPG_INV_SOCKETS; k++)
        if (inv->socket[school][k].kind == ARPG_ITEM_RELIC && inv->socket[school][k].mech == mech) return;   // already there
    int k = 0;
    while (k < ARPG_INV_SOCKETS && inv->socket[school][k].kind != ARPG_ITEM_EMPTY) k++;
    if (k >= arpg_inv_socket_count(school)) return;
    ArpgInvItem *it = &inv->socket[school][k];
    arpg_inv_make_reward(it, mech);
    if (it->kind == ARPG_ITEM_EMPTY) arpg_inv_make_fixed_prize(it, mech);
    if (it->kind == ARPG_ITEM_EMPTY) { item_make(it, ARPG_ITEM_RELIC, (uint8_t)school, ARPG_RAR_RARE, (uint8_t)mech); { uint32_t r = 0x5EEDu + (uint32_t)mech; const int lv = it->level & ARPG_ITEM_LEVEL_MASK; it->mech_val = passive_value(mech, lv ? lv : 1, &r); } }   // the real figure of that passive at the piece's level
    it->level &= (uint8_t)ARPG_ITEM_LEVEL_MASK;
    if (school == ARPG_SCHOOL_GLIFO || school == ARPG_SCHOOL_LEVANTAR) {
        int have = 0, free_slot = -1;
        for (int s = 1; s < ARPG_INV_SPELLS; s++) {
            if (inv->spell[s].kind == ARPG_ITEM_TOME && inv->spell[s].school == school) have = 1;
            else if (inv->spell[s].kind == ARPG_ITEM_EMPTY && free_slot < 0) free_slot = s;
        }
        if (!have && free_slot > 0) arpg_inv_make_tome(&inv->spell[free_slot], school);
    }
}

// Mini ROM: a relic of "heroe.bolsa" (school, rarity, level, passive, lines) goes to the bag without equipping. Its passive figure and its lines
// follow the same formulas as the loot; lines not given are rolled with a fixed seed.
int arpg_inv_minirom_bag(const MiniromRelic *r) {
    ArpgInvItem it;
    uint32_t rng = 0x5EED0000u + (uint32_t)r->nivel * 977u + r->mech;
    item_make(&it, ARPG_ITEM_RELIC, r->escuela, r->rareza, r->mech);
    it.level = r->nivel < 1 ? 1 : r->nivel;
    if (r->rareza == ARPG_RAR_LEGENDARY) {
        it.name_id = r->mech == ARPG_MECH_LANZA ? 7 : 4;                       // Lanza de Longinos / Ampolla del Santo Oleo
    } else {
        if (r->mech != ARPG_MECH_NONE) {
            it.mech_val = r->cifra ? r->cifra : passive_value(r->mech, it.level, &rng);
            if (r->mech == ARPG_MECH_CILICIO) it.name_id = r->aro ? r->aro : cilicio_ring_roll(it.level, &rng);
        }
        int want = r->nl;
        if (want == 0) want = arpg_rarity_lines(r->rareza) - (r->mech != ARPG_MECH_NONE ? 1 : 0);
        unsigned used = 0;
        for (int i = 0; i < want; i++) {
            uint8_t k;
            int16_t v;
            if (i < r->nl) { k = r->kind[i]; v = r->val[i]; }
            else roll_line_for_school(r->escuela, it.level, used, &rng, &k, &v);
            used |= 1u << k;
            item_line(&it, k, v);
        }
    }
    return add_item(&g_arpg.inv, &it);
}

// Campaign mini ROM: the fixed prize of a mission (as the quest pays it, marked FIXED) goes to the bag; returns the slot or -1.
int arpg_inv_minirom_prize(int mech) {
    ArpgInvItem it;
    arpg_inv_make_reward(&it, mech);
    if (it.kind == ARPG_ITEM_EMPTY) arpg_inv_make_fixed_prize(&it, mech);
    if (it.kind == ARPG_ITEM_EMPTY) return -1;
    return add_item(&g_arpg.inv, &it);
}

// Campaign mini ROM: moves the bag slot to the given socket of its school (what the player does from the inventory).
void arpg_inv_minirom_wear(int slot, int socket) {
    ArpgInventory *inv = &g_arpg.inv;
    if ((unsigned)slot >= ARPG_INV_BAG || inv->bag[slot].kind != ARPG_ITEM_RELIC) return;
    const int school = inv->bag[slot].school;
    if (socket >= arpg_inv_socket_count(school) || inv->socket[school][socket].kind != ARPG_ITEM_EMPTY) return;
    inv->socket[school][socket] = inv->bag[slot];
    item_clear(&inv->bag[slot]);
}

void arpg_inv_minirom_glifo(void) {
    ArpgInventory *inv = &g_arpg.inv;
    for (int s = 1; s < ARPG_INV_SPELLS; s++) {
        if (inv->spell[s].kind == ARPG_ITEM_TOME && inv->spell[s].school == ARPG_SCHOOL_GLIFO) return;
        if (inv->spell[s].kind == ARPG_ITEM_EMPTY) { arpg_inv_make_tome(&inv->spell[s], ARPG_SCHOOL_GLIFO); return; }
    }
}
#endif
