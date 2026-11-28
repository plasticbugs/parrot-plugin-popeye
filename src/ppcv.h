// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppcv.h -- Popeye's picture on the console. MAME's screen is 512 x 448,
// every layer drawn twice the size of its pixels (the sprites' and the
// background's place and the text are all on even pixels), so it is the
// board's 256 x 224 at half size, with the sprites' 16 x 16 pixels made
// 8 x 8 (ppcv.c says how). On the console's 256 x 192:
//
//   lines 0-7     the score line (the text's row 2) at the arcade's size,
//                 its gaps narrowed so it sits 14 pixels in from each edge
//   lines 8-191   the rest (rows 3-29, 216 lines) scaled to 184 lines
//                 (lib/scalen: 32 pairs of lines made one, spread evenly),
//                 every column kept
//
// The pens map to the TMS9918's colours by the palette bank the game sets.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "arcade/arcscreen.h"
#include "pp.h"

#define PPCV_W 256
#define PPCV_H 224                      // the board's picture at half size: rows 2-29

// once the ROMs are in
void ppcv_init(void);
// the picture of v on the console (the bands that changed)
void ppcv_draw(arc_screen_t *s, const pp_video_t *v);
// the next picture made whole, not only what changed (the tests check the two agree)
void ppcv_invalidate(void);
// the board's picture at half size, pens (ppvid.h's), for the tests
void ppcv_compose(const pp_video_t *v, uint8_t *lo);
// the console's picture in pens, before the colours, for the tests (256 x 192)
void ppcv_scaled(const uint8_t *lo, uint8_t *out);
// the picture's working buffer, for loading the ROMs before the first picture
uint8_t *ppcv_scratch(size_t *size);
// a pen's TMS9918 colour under palette bank `bank`
uint8_t ppcv_colour(uint8_t bank, int pen);
