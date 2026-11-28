#include "levgesto.h"
#include "lab_tuning.h"
#include <stdio.h>
#include <stdlib.h>

#define LEVGESTO_MAGIC 0x544E564Cu   // 'LVNT'
#define LEVGESTO_BUF_BYTES 47104     // el bin mas grande (direccion W) mide 46208 B
#define LEVGESTO_HEAD_BYTES 16

static uint8_t *s_buf;               // reservado una sola vez (levgesto_reserve)
static int s_loaded_dir = -1;
static int s_active, s_dir, s_frame, s_t, s_hp_prev;
#if LEVANTAR_TEST
volatile int g_levgesto_starts;   // only the Levantar test builds read it (remate_test.c)
#endif

// Cabecera LVNT: magic, n_frames, pix_bytes, runs_bytes; luego n x {x,y,w,h}, n x u32 (offset de pixeles en u16), n x u32 (de tramos).
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

int levgesto_reserve(void) {
    if (!s_buf) s_buf = (uint8_t *)malloc(LEVGESTO_BUF_BYTES);
    return s_buf != NULL;
}

static int load_dir(int dir) {
    if (s_loaded_dir == dir) return 1;
    s_loaded_dir = -1;
    if (!levgesto_reserve()) return 0;
    char path[40];
    snprintf(path, sizeof(path), "nitro:/punch/levantar_d%d.bin", dir);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    const size_t n = fread(s_buf, 1, LEVGESTO_BUF_BYTES, f);
    fclose(f);
    if (n < LEVGESTO_HEAD_BYTES) return 0;
    const uint32_t nf = rd32(s_buf + 4), pixb = rd32(s_buf + 8), runb = rd32(s_buf + 12);
    if (rd32(s_buf) != LEVGESTO_MAGIC || nf != LEVANTAR_NUM_FRAMES) return 0;
    if (LEVGESTO_HEAD_BYTES + 12 * nf + pixb + runb > n) return 0;
    s_loaded_dir = dir;
    return 1;
}

void levgesto_start(int dir) {
    dir &= 7;
    s_active = 0;
    if (!load_dir(dir)) return;
    s_dir = dir;
    s_frame = 0;
    s_t = 0;
    s_active = 1;
#if LEVANTAR_TEST
    g_levgesto_starts++;
#endif
}

void levgesto_cancel(void) { s_active = 0; }

void levgesto_tick(int moving, int busy, int hp) {
    const int dropped = hp < s_hp_prev;
    s_hp_prev = hp;
    if (!s_active) return;
    if (moving || busy || dropped) { s_active = 0; return; }
    if (++s_t >= LEVANTAR_TICKS_PER_FRAME) {
        s_t = 0;
        if (++s_frame >= LEVANTAR_NUM_FRAMES) s_active = 0;
    }
}

int levgesto_active(void) { return s_active; }
int levgesto_frame(void) { return s_frame; }
int levgesto_dir(void) { return s_dir; }
int levgesto_ground_anchor(void) { return g_levantar_ground_anchor[s_dir & 7]; }

const uint16_t *levgesto_pixels(void) {
    if (!s_active || s_loaded_dir != s_dir) return NULL;
    const uint32_t *poff = (const uint32_t *)(s_buf + LEVGESTO_HEAD_BYTES + 4 * LEVANTAR_NUM_FRAMES);
    return (const uint16_t *)(s_buf + LEVGESTO_HEAD_BYTES + 12 * LEVANTAR_NUM_FRAMES) + poff[s_frame];
}

const uint16_t *levgesto_runs(void) {
    if (!s_active || s_loaded_dir != s_dir) return NULL;
    const uint32_t *roff = (const uint32_t *)(s_buf + LEVGESTO_HEAD_BYTES + 8 * LEVANTAR_NUM_FRAMES);
    return (const uint16_t *)(s_buf + LEVGESTO_HEAD_BYTES + 12 * LEVANTAR_NUM_FRAMES + rd32(s_buf + 8)) + roff[s_frame];
}

const uint8_t *levgesto_bounds(void) {
    if (!s_active || s_loaded_dir != s_dir) return NULL;
    return s_buf + LEVGESTO_HEAD_BYTES + 4 * s_frame;
}
