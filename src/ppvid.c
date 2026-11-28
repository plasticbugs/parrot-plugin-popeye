// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppvid.c -- Popeye's picture as MAME draws it (ppvid.h).
#include "ppvid.h"

#include <string.h>

// ---- the colours ---------------------------------------------------------------------------
// Each PROM byte drives a resistor network through inverting outputs:
// bits 0-2 red, 3-5 green, 6-7 blue. MAME works the levels out with its
// resnet code (the background's network has bigger resistors than the
// text's and the sprites', which share one). These are MAME 0.288's
// levels for each output's three or two bits, read from its palette.
static const uint8_t bg_rg[8] = {0, 34, 62, 99, 90, 126, 152, 187};
static const uint8_t bg_b[4] = {0, 84, 120, 199};
static const uint8_t obj_rg[8] = {0, 36, 71, 102, 139, 167, 197, 225};
static const uint8_t obj_b[4] = {0, 88, 168, 238};

static uint32_t colour(uint8_t prom, const uint8_t *rg, const uint8_t *b) {
    const unsigned v = (uint8_t)~prom;
    return (uint32_t)rg[v & 7] << 16 | (uint32_t)rg[(v >> 3) & 7] << 8 | b[(v >> 6) & 3];
}

void ppv_palette(uint8_t bank, uint32_t rgb[PPV_PENS]) {
    const uint8_t *bg = pp_roms.proms + 16 * ((bank >> 3) & 1);
    const uint8_t *spr = pp_roms.sprpal + 32 * (bank & 7);
    for (int i = 0; i < 16; i++) rgb[i] = colour(bg[i], bg_rg, bg_b);
    for (int i = 0; i < 16; i++) {
        rgb[16 + 2 * i] = 0;
        rgb[16 + 2 * i + 1] = colour(pp_roms.proms[0x20 + i], obj_rg, obj_b);
    }
    for (int i = 0; i < 32; i++) rgb[48 + i] = colour(spr[i], obj_rg, obj_b);
}

// ---- the layers ----------------------------------------------------------------------------
int ppv_bg_pen(const pp_video_t *v, int x, int y) {
    int sy = y;
    if (v->flip) sy ^= 0x1ff;
    sy -= 0x200 - 2 * v->spr[1];
    if (sy < 0) return -1;
    int sx = x + 2 * v->spr[0] + 0x70;
    if (v->flip) sx ^= 0x1ff;
    sx &= 0x1ff;
    const uint8_t b = v->bg[((sx / 8) & 0x3f) + (sy / 8) * 0x40];
    return (sy & 4) ? b >> 4 : b & 0x0f;
}

void ppv_full(const pp_video_t *v, uint8_t *pens) {
    // the background
    for (int y = 0; y < PPV_H; y++)
        for (int x = 0; x < PPV_W; x++) {
            const int p = ppv_bg_pen(v, x, y + PPV_Y0);
            pens[y * PPV_W + x] = (uint8_t)(p < 0 ? v->bg[0] & 0x0f : p);
        }
    // the sprites, a line at a time. The hardware keeps a line's sprites
    // in 64 places by x (x / 8 on MAME's screen): a later sprite in the
    // same place takes it over, and the places are drawn left to right,
    // each sprite's 16 pixels whole, so its clear pixels hide what's under
    // them. Where no sprite drew, the background shows.
    for (int py = 0; py < PPV_H; py++) {
        const int y = py + PPV_Y0;
        int16_t at[64];
        for (int i = 0; i < 64; i++) at[i] = -1;
        for (int offs = 4; offs < 0x280; offs += 4) {
            const uint8_t *s = v->spr + offs;
            if (s[0] == 0) continue;
            int row = y - 2 * (256 - s[1]);
            if (v->flip) row = 511 - y - 2 * (256 - s[1]);
            if (row < 0 || row >= 16) continue;
            at[s[0] >> 2] = (int16_t)offs;
        }
        uint8_t line[PPV_W + 32];
        memset(line, 0, sizeof line);
        for (int i = 0; i < 64; i++) {
            if (at[i] < 0) continue;
            const uint8_t *s = v->spr + at[i];
            // the sprite ROMs' address lines are inverted: code 0 is the last
            const int code = 0x1ff ^ ((s[2] & 0x7f) | ((s[3] & 0x10) << 3) | ((s[3] & 0x04) << 6));
            const int colour = s[3] & 0x07;
            int flipx = (s[2] & 0x80) != 0, flipy = (s[3] & 0x08) != 0;
            int row = y - 2 * (256 - s[1]);
            if (v->flip) {
                row = 511 - y - 2 * (256 - s[1]);
                flipx = !flipx;
                flipy = !flipy;
            }
            const int sy = flipy ? 15 - row : row;
            const int sx = 2 * s[0] - 6;
            for (int x = 0; x < 16; x++) {
                const int px = sx + x;
                if (px < 0 || px >= PPV_W) continue;
                const int p = ppv_sprite_px(code, flipx ? 15 - x : x, sy);
                line[px] = p ? (uint8_t)(48 + colour * 4 + p) : 0;
            }
        }
        for (int x = 0; x < PPV_W; x++) {
            const int lx = v->flip ? PPV_W - 1 - x : x;
            if (line[lx]) pens[py * PPV_W + x] = line[lx];
        }
    }
    // the text layer: 32 x 32 characters, each 8 x 8 drawn twice the size
    for (int row = 0; row < 32; row++)
        for (int col = 0; col < 32; col++) {
            const int i = row * 32 + col;
            const int code = v->vram[i], colour = v->cram[i] & 0x0f;
            for (int y = 0; y < 16; y++) {
                const int sy = v->flip ? 511 - (row * 16 + y) : row * 16 + y;
                const int py = sy - PPV_Y0;
                if (py < 0 || py >= PPV_H) continue;
                for (int x = 0; x < 16; x++) {
                    if (!ppv_char_px(code, x / 2, y / 2)) continue;
                    const int sx = v->flip ? 511 - (col * 16 + x) : col * 16 + x;
                    pens[py * PPV_W + sx] = (uint8_t)(16 + colour * 2 + 1);
                }
            }
        }
}
