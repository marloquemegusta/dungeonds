#ifndef ARPG_INV_H
#define ARPG_INV_H

// Reliquias y tomos (DESIGN.md 3, opción B). Sustituye al árbol de habilidades:
// la bolsa son reliquias (engarces por escuela) y tomos (activan un hechizo). Todo estático.

#include <stdint.h>

#define ARPG_INV_BAG        16          // huecos de bolsa
#define ARPG_INV_STASH      16          // huecos del alijo del arcon
#define ARPG_INV_SPELLS     3           // hechizos equipados: hueco 0 = Rayo, 1..2 = tomos
#define ARPG_INV_SCHOOLS    5           // Rayo, Ejecución, Glifo, Levantar, Pecho
#define ARPG_INV_SOCKETS    3           // engarces por escuela (Pecho usa 2)

// Escuelas (= pestañas del inventario).
enum {
    ARPG_SCHOOL_RAYO = 0,
    ARPG_SCHOOL_EJECUCION,
    ARPG_SCHOOL_GLIFO,
    ARPG_SCHOOL_LEVANTAR,
    ARPG_SCHOOL_PECHO
};

// Hechizos del menú radial.
enum { ARPG_SPELL_RAYO = 0, ARPG_SPELL_GLIFO = 1, ARPG_SPELL_LEVANTAR = 2 };

// Rarezas = numero de lineas: Comun 1, Rara 2, Epica 3 (DESIGN.md 5); la Legendaria va aparte. ARPG_RAR_UNCOMMON ("Poco comun") esta RETIRADA: el id sigue
// reservado para no renumerar, las partidas viejas lo cargan como Rara y nada lo genera. [TUNABLE-PLACEHOLDER] cera que da desguazar.
enum { ARPG_RAR_COMMON = 0, ARPG_RAR_UNCOMMON, ARPG_RAR_RARE, ARPG_RAR_EPIC, ARPG_RAR_LEGENDARY, ARPG_RAR_COUNT };

// Tipos de objeto.
enum {
    ARPG_ITEM_EMPTY = 0,
    ARPG_ITEM_RELIC = 1,
    ARPG_ITEM_TOME = 2,
    ARPG_ITEM_RAYO = 3            // centinela del hueco 0 (Rayo, siempre equipado)
};

// Tipos de línea de estadística. Se aplican al equipar (ver arpg_inv_recalc).
enum {
    ARPG_LINE_DAMAGE = 0,         // Rayo: daño del rayo (%). Ejecución: daño del combo de puñetazos (%).
    ARPG_LINE_CHARGE,             // Rayo: velocidad de carga (% sobre 48 frames base)
    ARPG_LINE_RANGE,              // Rayo: alcance (% sobre 110 px base). Ejecución: alcance puñetazo/remate (%)
    ARPG_LINE_BURN,               // RETIRADA, antes "Quemadura +%" (id reservado, sin uso: no renumerar; las partidas viejas la descartan al cargar)
    ARPG_LINE_LIFE,               // Pecho: vida máxima (pts)
    ARPG_LINE_SPEED,              // Pecho: velocidad (%)
    ARPG_LINE_MANA,               // Pecho: maná máximo (pts)
    ARPG_LINE_MANA_REGEN,         // Pecho: regeneración de maná (%)
    ARPG_LINE_REMATE_HEAL,        // Ejecución: +vida (+N pts) y +maná (+N/2 pts) en orbes de remate
    ARPG_LINE_RADIUS,             // Glifo: radio (%)
    ARPG_LINE_WAIT,               // Glifo: acorta apertura+espera (%)
    ARPG_LINE_COST,               // Glifo: coste de mana (%)
    ARPG_LINE_LEV_SEQUITO,        // Levantar: s�quito (aliados a la vez)
    ARPG_LINE_LEV_RADIO,          // Levantar: RETIRADA (id reservado, sin uso: no renumerar; las partidas viejas la descartan al cargar)
    ARPG_LINE_LEV_DURACION,       // Levantar: duraci�n (%)
    ARPG_LINE_LEV_POTENCIA,       // Levantar: potencia (puntos %)
    ARPG_LINE_COUNT
};

// Mecánicas (= ids de nodos antiguos, más las de Ejecución). Solo Rayo y Ejecución están definidos:
// Glifo y Levantar tienen las mecanicas de sus reliquias (DESIGN.md 18).
#define ARPG_MECH_NONE      0xFF
#define ARPG_MECH_GLIFO     0            // nodo 0: sólo con el tomo de Glifo equipado (sin contenido)
#define ARPG_MECH_PRISA     1
#define ARPG_MECH_SED_CENIZA 2
#define ARPG_MECH_LANZA     3
#define ARPG_MECH_LLAMA_VOTIVA 4
#define ARPG_MECH_BRASA     5
#define ARPG_MECH_AUTO_FE   6
#define ARPG_MECH_ZARZA     7            // Glifo: aura Zarza Ardiente (antes Miasma, sin contenido)
#define ARPG_MECH_CILICIO   8
#define ARPG_MECH_MARTIRIO  9
#define ARPG_MECH_LEVANTAR  10           // Levantar: id sin uso (no se genera ni se lee; el tomo es el interruptor)
#define ARPG_MECH_PROCESION 11           // Levantar: legendaria Procesion (mas sequito)
#define ARPG_MECH_REVENTADO 12           // Levantar: Exvoto reventado (antes Ofrenda; mismo id)
#define ARPG_MECH_VIATICO   13           // Ejecución: robo de vida al ejecutar (RELIC_VIATICO)
#define ARPG_MECH_FLAGELADO 14           // Ejecución: Corazón Flagelado (RELIC_FLAGELADO)
#define ARPG_MECH_PIRA      15           // Ejecución: Pira (al ejecutar quemado, explota y propaga)
#define ARPG_MECH_LLAGA     16           // Pecho: Llaga Abierta (más daño cuanta menos vida tienes)
#define ARPG_MECH_REDIL     17           // Glifo: aura Redil
#define ARPG_MECH_DOBLE_SELLO 18         // Glifo legendaria (Ampolla del Santo Óleo): el sello se reabre una vez
#define ARPG_MECH_CADENA_PENITENTE 19    // Levantar
#define ARPG_MECH_VELATORIO 20           // Levantar
#define ARPG_MECH_DESACATO  21           // Levantar
#define ARPG_MECH_SACRIFICIO 22          // Ejecucion: Sacrificio (L sobre un levantado propio)
#define ARPG_MECH_ABSOLUCION 23          // Ejecución: Absolución (tras rematar, el siguiente Rayo sale cargado)
#define ARPG_MECH_VIA_CRUCIS 24          // Rayo: Vía Crucis (andas mientras cargas el Rayo)
#define ARPG_MECH_JUICIO    25           // Glifo: Juicio (al detonar, los de dentro quedan sentenciados)
#define ARPG_CILICIO_RING_BASE 29        // aro de siempre (px de suelo, en reposo); un Cilicio sin tamano guardado (name_id 0) lo conserva
#define ARPG_CILICIO_RING_MIN  14        // la mitad del aro de siempre
#define ARPG_CILICIO_RING_MAX  87        // el triple: tope
#define ARPG_SPEED_CAP_PCT 50            // tope de la linea Velocidad del Pecho (por linea y en la suma)
#define ARPG_MECH_COUNT     26

// Bit 7 de ArpgInvItem.level: premio fijo o de penitencia; no se pierde al morir. El nivel es level & MASK.
#define ARPG_ITEM_FIXED      0x80
#define ARPG_ITEM_LEVEL_MASK 0x7F

typedef struct {
    uint8_t kind;                 // ARPG_ITEM_*
    uint8_t school;               // ARPG_SCHOOL_*
    uint8_t rarity;               // ARPG_RAR_*
    uint8_t mech;                 // id de mecánica (id de nodo antiguo) o ARPG_MECH_NONE
    uint8_t nlines;               // bits 0-1: número de líneas (0..3); bits 4-7: tipo de la 3.ª línea (ver abajo)
    uint8_t line_kind[2];         // ARPG_LINE_*
    uint8_t mech_val;             // cifra propia del aura/mecánica (para comparar dos con la misma aura)
    int16_t line_val[2];          // valor entero (con signo)
    uint8_t level;                // nivel de objeto (1..99; 0 = 1) | ARPG_ITEM_FIXED (bit 7)
    uint8_t name_id;              // 0 = generico, >0 = nombre propio legendario. En un Cilicio (no legendario): tamano del aro en px de suelo (0 = el de siempre, ARPG_CILICIO_RING_BASE)
} ArpgInvItem;

// Líneas de una reliquia: 0..2 en line_kind/line_val. Una reliquia SIN pasiva (mech == NONE) puede llevar una 3.ª línea
// (épica sin pasiva elegible): su tipo va en los bits altos de nlines y su valor en mech_val (byte bajo) y name_id
// (byte alto), campos que sin pasiva ni nombre propio quedan libres; así sizeof(ArpgInvItem) y el guardado no cambian.
// Leer siempre con estas funciones, nunca con nlines directamente.
static inline int arpg_item_nlines(const ArpgInvItem *it) { return it->nlines & 3; }
static inline int arpg_item_line_kind(const ArpgInvItem *it, int i) { return i < 2 ? it->line_kind[i] : (it->nlines >> 4); }
static inline int arpg_item_line_val(const ArpgInvItem *it, int i) { return i < 2 ? (int)it->line_val[i] : (int)(it->mech_val | ((unsigned)it->name_id << 8)); }

typedef struct {
    ArpgInvItem bag[ARPG_INV_BAG];
    ArpgInvItem spell[ARPG_INV_SPELLS];                 // hueco 0 = Rayo (centinela)
    ArpgInvItem socket[ARPG_INV_SCHOOLS][ARPG_INV_SOCKETS];
    uint16_t wax;                                       // [TUNABLE-PLACEHOLDER]
} ArpgInventory;

// Resetea una estructura a vacío con el hueco 0 como Rayo.
void arpg_inv_init(ArpgInventory *inv);
// Partida nueva: bolsa con reliquias y tomos de ejemplo (fase 2).
void arpg_inv_new_game(void);
void arpg_inv_make_reward(ArpgInvItem *it, int mech);   /* reliquia fija de una penitencia entregada (ARPG_MECH_*) */
void arpg_inv_make_fixed_prize(ArpgInvItem *it, int mech); /* Cilicio / Zarza / Llaga de cofre, marcada ARPG_ITEM_FIXED (no se pierde) */
void arpg_inv_socket_discard(int school, int socket);     /* idem para una reliquia engarzada */
void arpg_inv_bag_discard(int index);                   /* vacia un hueco de bolsa sin cera (perdido al morir) */
void arpg_inv_make_tome(ArpgInvItem *it, int school);   /* tomo de hechizo (ARPG_SCHOOL_GLIFO...) */
int  arpg_inv_has_tome(int school);                     /* en la bolsa o en un hueco de hechizo */
// Variante arpg-todo: equipa todos los tomos y reparte reliquias por escuela.
void arpg_inv_unlock_all(void);

int  arpg_inv_add(const ArpgInvItem *item);            // devuelve índice de bolsa o -1
int  arpg_inv_bag_count(void);
int  arpg_inv_bag_empty(int index);
const ArpgInvItem *arpg_inv_bag_item(int index);       // NULL si vacío/fuera
int  arpg_inv_first_free_bag(void);
// Alijo del arc�n (16 huecos). Mueven la reliquia entre bolsa y alijo; devuelven 0 si no cabe.
const ArpgInvItem *arpg_inv_stash_item(int index);
int  arpg_inv_first_free_stash(void);
int  arpg_inv_stash_add(const ArpgInvItem *item);     // reliquia directa al alijo; indice o -1
int  arpg_inv_stash_store(int bag_index);      // bolsa -> primer hueco libre del alijo
int  arpg_inv_stash_take(int stash_index);     // alijo -> primer hueco libre de la bolsa
int  arpg_inv_stash_move(int bag_index, int stash_index);   // intercambia (o mueve si el destino est� vac�o)

// Engarces que se abren por nivel (DESIGN.md 10): el 1.o desde el principio, el 2.o a nivel ARPG_SOCKET2_LEVEL, el 3.o en la parte 2
// de la catedral (nivel provisional). Un engarce cerrado se dibuja con candado y no admite reliquias. arpg-todo los tiene abiertos.
#define ARPG_SOCKET2_LEVEL 5
#define ARPG_SOCKET3_LEVEL 99
int  arpg_inv_socket_unlock_level(int school, int socket);   // nivel de heroe que lo abre (1 = abierto desde el principio)
int  arpg_inv_socket_open(int school, int socket);
int  arpg_inv_socket_count(int school);                // 3 (Pecho: 2)
const ArpgInvItem *arpg_inv_socket_item(int school, int socket);  // NULL si vacío

// Mueve un objeto de la bolsa a un engarce/ hueco de hechizo. 1 si pudo.
// 1 si el objeto no esta vacio y el heroe alcanza su nivel requerido.
int  arpg_inv_can_equip(const ArpgInvItem *it);
int  arpg_inv_equip_relic(int bag_index, int school, int socket);
int  arpg_inv_equip_tome(int bag_index);               // a un hueco de hechizo libre
int  arpg_inv_swap_relic(int bag_index, int school, int socket);   // intercambio
// Devuelve a la bolsa. 1 si pudo (había hueco).
int  arpg_inv_unequip_socket(int school, int socket);
int  arpg_inv_unequip_tome(int school);
// Desguaza un objeto de la bolsa por cera. 1 si lo hizo.
int  arpg_inv_scrap(int bag_index);
int  arpg_inv_wax_value(int rarity);

int  arpg_inv_has_spell(int spell);                    // 0 = Rayo siempre; 1/2 con tomo
// Id de hechizo (ARPG_SPELL_*) equipado en el hueco `slot` (0..2), o -1 si vacío.
int  arpg_inv_equipped_spell(int slot);
// Atributo por mecánica (id de nodo antiguo) equipada en cualquier engarce.
int  arpg_inv_has_mechanic(int mech);
// Suma de una línea (ARPG_LINE_*) en los engarces de la escuela Glifo (no pasa por g_mods).
int  arpg_inv_glifo_line(int kind);
// Coste de man� por potencia: el de una reliquia de Rayo o Glifo (+N que ense�a su ficha; 0 para otras) y el del hechizo con todo lo engarzado.
int  arpg_inv_item_cost(const ArpgInvItem *it);
int  arpg_inv_ray_cost(void);
int  arpg_inv_glifo_cost(void);
// Guardados v3 -> v4: asegura el Tomo de Glifo y las reliquias Redil y Zarza (en la bolsa si faltan).
void arpg_inv_migrate_glifo(void);
void arpg_inv_migrate_levantar(void);
// Tras cargar un guardado: descarta objetos con valores fuera de rango y fija el hueco 0 como Rayo.
void arpg_inv_sanitize(void);

// Modificadores: las líneas y mecánicas equipadas se aplican a g_mods (reutiliza los Dones y
// reliquias del roguelike). arpg_inv_apply() se llama al empezar la partida (tras mods_reset y
// upgrades_reset); arpg_inv_recalc() tras equipar/desequipar y aplica solo el delta.
void arpg_inv_apply(void);
void arpg_inv_recalc(void);
void arpg_inv_ensure_applied(void);   /* si nunca se aplico el inventario (campamento tras arrancar), lo aplica */

// Vista previa de engarce para la pantalla superior: totales de cada línea en los engarces de
// `school` antes y después de poner la reliquia de la bolsa en `socket` (intercambio incluido).
// Reutiliza el mismo reparto de líneas que compute_delta()/line_add(): la suma es por tipo de línea
// (Daño de Ejecución y de Rayo se muestran juntos porque la ficha es de una sola pestaña).
typedef struct {
    int valid;                          // 1 si la reliquia encaja en esa escuela/engarce
    int before[ARPG_LINE_COUNT];
    int after[ARPG_LINE_COUNT];
} ArpgInvPreview;

int arpg_inv_preview_socket(int bag_index, int school, int socket, ArpgInvPreview *out);

// Generación de reliquias de la demo (Rayo, Ejecución, Glifo, Pecho; DESIGN.md §5). `level` es el nivel de la pieza
// (arpg_loot_level lo saca de la campana sobre el nivel del héroe, tope el peldaño). arpg_relic_roll / _school tiran la rareza en la tabla de
// cofres con `min_rarity` de suelo; arpg_relic_roll_rarity fija la rareza (school -1 = escuela al azar).
// Una legendaria es siempre Lanza de Longinos (si su misión está entregada) o Ampolla del Santo Óleo.
enum { ARPG_LOOT_BEBE = 0, ARPG_LOOT_MEDIO, ARPG_LOOT_GRANDE, ARPG_LOOT_COFRE, ARPG_LOOT_JEFE };   // tablas de rareza por tipo de enemigo
int  arpg_rarity_lines(int rarity);                                                 // Comun 1, Rara 2, Epica 3
int  arpg_loot_rarity(int table, uint32_t *rng);                                   // ARPG_RAR_COMMON..EPIC
int  arpg_loot_level(int peldano, int escalon, uint32_t *rng);                     // campana sobre el héroe (tope peldaño 1..4) + escalón
void arpg_relic_roll(ArpgInvItem *out, int level, int min_rarity, uint32_t *rng);
void arpg_relic_roll_school(ArpgInvItem *out, int school, int level, int min_rarity, uint32_t *rng);
void arpg_relic_roll_rarity(ArpgInvItem *out, int school, int level, int rarity, uint32_t *rng);

// Texto para la interfaz y valores activos.
const char *arpg_inv_rarity_name(int rarity);
const char *arpg_inv_school_name(int school);
const char *arpg_inv_mechanic_name(int mech);
const char *arpg_inv_mechanic_desc(int mech);
void        arpg_inv_mechanic_format(const ArpgInvItem *it, char *buf, int n);
int         arpg_inv_mechanic_value(int mech);
const char *arpg_inv_line_name(int kind);
int         arpg_inv_line_is_pct(int kind);
void        arpg_inv_line_format(int kind, int val, char *buf, int n);
void        arpg_inv_line_format_delta(int kind, int before, int after, char *buf, int n);
const char *arpg_inv_item_name(const ArpgInvItem *it);
// Cifra propia del aura en linea aparte (p. ej. "Dano" / "+23 %"). 0 si el aura no lleva cifra.
int         arpg_inv_mechanic_stat(const ArpgInvItem *it, char *name, int nn, char *val, int nv);
int         arpg_inv_mechanic_stat2(const ArpgInvItem *it, char *name, int nn, char *val, int nv);   // segunda cifra (solo el Cilicio: tamano del aro); 0 = no tiene
int         arpg_inv_cilicio_ring(void);            // radio (px de suelo) del aro del Cilicio equipado; el que prende y el que se dibuja
// Como arpg_inv_line_format, con el valor real entre parentesis si hay base conocida ("+14 % (+15 px)").
void        arpg_inv_line_format_real(int school, int kind, int val, char *buf, int n);
// Parte idx (0..) de lo que aporta una reliquia: primero la cifra del aura, luego sus lineas. 0 si no hay mas.

// Ficha de la escuela (pantalla superior): filas nombre/valor con la base y el resultado, calculadas con
// los mismos g_mods y constantes que el juego. group 1 = resumen de un hechizo (pestana Pecho).
typedef struct {
    uint8_t group;
    char name[16];
    char val[48];
} ArpgSheetRow;
int arpg_inv_sheet(int school, ArpgSheetRow *rows, int max);

#endif // ARPG_INV_H
