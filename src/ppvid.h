// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppvid.h -- Popeye's picture as MAME 0.288 draws it (popeye_v.cpp, for
// the tpp2 board): the background bitmap, the sprites over it and the text
// layer over both, 512 x 448 pens, and the 80 pens' colours. The Mac tests
// compare this with MAME's own picture, pixel for pixel; the plugin's
// picture for the console (ppcv.c) is made from the same layers.
#pragma once
#include <stdint.h>

#include "pp.h"

#define PPV_W 512
#define PPV_H 448                       // MAME's visible lines, 32 to 479
#define PPV_Y0 32
#define PPV_PENS 80                     // 16 background, 16 x 2 text, 8 x 4 sprites

// the pens' colours for a palette bank (the DMA's byte 3), 0xRRGGBB as MAME has them
void ppv_palette(uint8_t bank, uint32_t rgb[PPV_PENS]);
// the background's pen (0-15) at MAME's x 0-511 and y 0-511, or -1 above the bitmap
int ppv_bg_pen(const pp_video_t *v, int x, int y);
// the whole picture, MAME's visible area: PPV_W x PPV_H pens
void ppv_full(const pp_video_t *v, uint8_t *pens);
// a sprite's pixel: its pen 0-3 (0 clear) at x, y (0-15) of sprite code (0-511)
static inline int ppv_sprite_px(int code, int x, int y) {
    const int i = code * 16 + (15 - y) + (x < 8 ? 0x2000 : 0);
    const int b = x & 7;
    return (((pp_roms.sprites[i] >> b) & 1) << 1) | ((pp_roms.sprites[i + 0x4000] >> b) & 1);
}
// a character's pixel: 0 or 1 at x, y (0-7) of code
static inline int ppv_char_px(int code, int x, int y) { return (pp_roms.chars[code * 8 + y] >> x) & 1; }
