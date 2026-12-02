// GENERADO por tools/props/farol_sprite_gen.py (render del candelabro de pie). No editar.
#pragma once
#include <stdint.h>
#define FAROL_W 32
#define FAROL_H 25
#define FAROL_PITCH 32
#define FAROL_N_FLAMES 3
extern const int8_t g_farol_flames[FAROL_N_FLAMES][2];   // top of each candle in the frame
typedef struct { const uint16_t *pix, *runs; int w, h, pitch; } FarolFrame;
extern const FarolFrame g_farol_frame;   // read through this (another unit): constants would make the compiler clone blit_stride in ITCM
extern const uint16_t g_farol_pix[];
extern const uint16_t g_farol_runs[];
