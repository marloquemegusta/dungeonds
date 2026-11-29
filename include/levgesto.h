#ifndef LEVGESTO_H
#define LEVGESTO_H

// Gesto de Elias al encadenar (DESIGN.md 18, Levantar): el clip entero de Mixamo (corazon_levantar, LEVANTAR_NUM_FRAMES fotos,
// LEVANTAR_TICKS_PER_FRAME ticks por foto = 1,4 s) en 8 direcciones. Cada direccion vive en nitrofiles/punch/levantar_d<dir>.bin
// (formato LVNT, tools/generate_punch_sprites.py build_levantar) y se lee de NitroFS al empezar el gesto, a un unico buffer
// reservado la primera vez. No bloquea nada: parado, el gesto se ve entero; en cuanto hay otra cosa (pad, dano, otra accion) se corta.
#include <stdint.h>
#include "punch.h"

void levgesto_start(int dir);        // empieza (o reinicia) el gesto mirando a `dir` (0..7, el orden de los bins)
void levgesto_cancel(void);
// Una vez por frame simulado, antes de leer el pad: avanza el gesto y lo corta si el jugador se mueve, `busy` (otra accion en
// curso) o la vida ha bajado desde el frame anterior.
void levgesto_tick(int moving, int busy, int hp);
int levgesto_active(void);
int levgesto_frame(void);
int levgesto_dir(void);
int levgesto_ground_anchor(void);
// Fotograma en curso: pixeles BGR555, tramos opacos por fila y bounds {x, y, w, h} en la celda PUNCH_CELL. NULL sin gesto.
const uint16_t *levgesto_pixels(void);
const uint16_t *levgesto_runs(void);
const uint8_t *levgesto_bounds(void);
int levgesto_reserve(void);          // reserva el buffer (una sola vez); 1 si esta listo
#include "lab_tuning.h"
#if LEVANTAR_TEST
extern volatile int g_levgesto_starts;   // cuantos gestos han empezado (lo leen los escenarios)
#endif

#endif
