/* GERADO por tools/gen_gfx.py - nao edite */
#ifndef CARDGFX_H
#define CARDGFX_H
#include <snes.h>

#define TILE_FONT 2   /* ASCII 32..95 -> TILE_FONT + (c-32) */
#define TILE_TEX  1
#define CARD_TW 4
#define CARD_TH 5
#define PAL_SELECTED 1

/* idx da carta = naipe*13 + (valor-1); naipe 0=paus 1=ouros 2=copas 3=espadas */
extern const u16 card_map[52][20];
extern const u16 back_map[20];
extern const u16 slot_map[20];
extern const u16 pal_selected[16];

#endif
