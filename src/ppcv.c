// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppcv.c -- Popeye's picture on the console (ppcv.h).
#include "ppcv.h"

#include <string.h>

#include "ppvid.h"
#include "scalen/scalen.h"

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define PPCV_HOT __attribute__((section(".time_critical.ppcv")))
#else
#define PPCV_HOT
#endif

// ---- the sprites at half size --------------------------------------------------------------
// Each 2 x 2 of a sprite's pixels becomes one: clear unless two or more of
// the four are drawn, then the pen most of them have (the first of a tie).
// A stroke one pixel wide is two of the four, so it stays. A row of 8 is
// 16 bits, pixel x at bits 2x and 2x + 1 (8 KB for all 512).
static uint16_t spr8[512][8];
static uint8_t blank_char[256];         // a character with no pixels: nothing to draw

static int halve(int p0, int p1, int p2, int p3) {
    const int p[4] = {p0, p1, p2, p3};
    int n[4] = {0, 0, 0, 0}, drawn = 0;
    for (int i = 0; i < 4; i++) {
        n[p[i]]++;
        drawn += p[i] != 0;
    }
    if (drawn < 2) return 0;
    int best = 0;
    for (int i = 0; i < 4; i++)
        if (p[i] && (!best || n[p[i]] > n[best])) best = p[i];
    return best;
}

void ppcv_init(void) {
    for (int c = 0; c < 512; c++)
        for (int y = 0; y < 8; y++) {
            unsigned row = 0;
            for (int x = 0; x < 8; x++)
                row |= (unsigned)halve(ppv_sprite_px(c, 2 * x, 2 * y), ppv_sprite_px(c, 2 * x + 1, 2 * y),
                                       ppv_sprite_px(c, 2 * x, 2 * y + 1), ppv_sprite_px(c, 2 * x + 1, 2 * y + 1))
                       << (2 * x);
            spr8[c][y] = (uint16_t)row;
        }
    for (int c = 0; c < 256; c++) {
        uint8_t any = 0;
        for (int r = 0; r < 8; r++) any |= pp_roms.chars[c * 8 + r];
        blank_char[c] = !any;
    }
}

// ---- the board's picture at half size, a line at a time -----------------------------------
// The sprites on each line, in their order (for the hardware's places, below)
static uint16_t line_first[PPCV_H + 1];
static uint8_t line_spr[160 * 8];

PPCV_HOT static void sprite_lines(const pp_video_t *v) {
    uint16_t count[PPCV_H];
    memset(count, 0, sizeof count);
    for (int i = 1; i < 0xa0; i++) {
        const uint8_t *s = v->spr + 4 * i;
        if (!s[0]) continue;
        const int top = 240 - s[1];
        for (int y = top < 0 ? 0 : top; y < top + 8 && y < PPCV_H; y++) count[y]++;
    }
    int at = 0;
    for (int y = 0; y < PPCV_H; y++) {
        line_first[y] = (uint16_t)at;
        at += count[y];
        count[y] = line_first[y];
    }
    line_first[PPCV_H] = (uint16_t)at;
    for (int i = 1; i < 0xa0; i++) {
        const uint8_t *s = v->spr + 4 * i;
        if (!s[0]) continue;
        const int top = 240 - s[1];
        for (int y = top < 0 ? 0 : top; y < top + 8 && y < PPCV_H; y++) line_spr[count[y]++] = (uint8_t)i;
    }
}

// line y (sprite_lines done for v): the background, the sprites over it, the text over both
PPCV_HOT static void compose_line(const pp_video_t *v, int y, uint8_t *d) {
    // the background: blocks of 4 pixels (the first may be cut), a word stored for each
    const int sy = 32 + 2 * y - 0x200 + 2 * v->spr[1];
    if (sy < 0) {
        memset(d, v->bg[0] & 0x0f, PPCV_W);
    } else {
        const uint8_t *row = v->bg + (sy >> 3) * 0x40;
        const int shift = sy & 4;
        const int sx0 = 2 * v->spr[0] + 0x70;
        int x = 0;
        while (x < PPCV_W - 3) {
            const int sx = (2 * x + sx0) & 0x1ff;
            const uint32_t w = ((row[(sx >> 3) & 0x3f] >> shift) & 0x0fu) * 0x01010101u;
            memcpy(d + x, &w, 4);               // (the next block's pixels after it are made next)
            x += 4 - ((sx >> 1) & 3);
        }
        for (; x < PPCV_W; x++) {
            const int sx = (2 * x + sx0) & 0x1ff;
            d[x] = (uint8_t)((row[(sx >> 3) & 0x3f] >> shift) & 0x0f);
        }
    }
    // the sprites: the hardware's 64 places by x (ppvid.c), the later sprite
    // in a place taking it over, drawn left to right with their clear pixels
    if (line_first[y] != line_first[y + 1]) {
        uint8_t place[64];
        memset(place, 0, sizeof place);
        for (int k = line_first[y]; k < line_first[y + 1]; k++) place[v->spr[4 * line_spr[k]] >> 2] = line_spr[k];
        uint8_t buf[8 + PPCV_W + 8];
        memset(buf, 0, sizeof buf);
        int x_lo = PPCV_W, x_hi = 0;
        for (int p = 0; p < 64; p++) {
            if (!place[p]) continue;
            const uint8_t *s = v->spr + 4 * place[p];
            // the sprite ROMs' address lines are inverted: code 0 is the last
            const int code = 0x1ff ^ ((s[2] & 0x7f) | ((s[3] & 0x10) << 3) | ((s[3] & 0x04) << 6));
            const uint8_t base = (uint8_t)(48 + (s[3] & 7) * 4);
            const int row = y - (240 - s[1]);
            const unsigned src = spr8[code][(s[3] & 0x08) ? 7 - row : row];
            const int x0 = s[0] - 3;            // MAME's 2 * s[0] - 6, at half size
            uint8_t *b = buf + 8 + x0;
            if (s[2] & 0x80)
                for (int i = 0; i < 8; i++) {
                    const unsigned pen = src >> (14 - 2 * i) & 3;
                    b[i] = pen ? (uint8_t)(base + pen) : 0;
                }
            else
                for (int i = 0; i < 8; i++) {
                    const unsigned pen = src >> (2 * i) & 3;
                    b[i] = pen ? (uint8_t)(base + pen) : 0;
                }
            if (x0 < x_lo) x_lo = x0;
            if (x0 + 8 > x_hi) x_hi = x0 + 8;
        }
        if (x_lo < 0) x_lo = 0;
        if (x_hi > PPCV_W) x_hi = PPCV_W;
        for (int x = x_lo; x < x_hi; x++)
            if (buf[8 + x]) d[x] = buf[8 + x];
    }
    // the text: row 2 + y / 8
    const int tr = 2 + y / 8, r = y & 7;
    const uint8_t *codes = v->vram + tr * 32, *colours = v->cram + tr * 32;
    for (int col = 0; col < 32; col++) {
        const unsigned bits = pp_roms.chars[codes[col] * 8 + r];
        if (!bits) continue;
        const uint8_t pen = (uint8_t)(16 + 2 * (colours[col] & 0x0f) + 1);
        uint8_t *c = d + col * 8;
        for (int i = 0; i < 8; i++)
            if (bits >> i & 1) c[i] = pen;
    }
}

void ppcv_compose(const pp_video_t *v, uint8_t *lo) {
    sprite_lines(v);
    static uint8_t line[PPCV_W];
    for (int y = 0; y < PPCV_H; y++) {
        compose_line(v, y, line);
        memcpy(lo + y * PPCV_W, line, PPCV_W);
    }
}

// ---- on the console's screen ---------------------------------------------------------------
// the score line's columns: 1UP and its score, TOP, the high score, 2UP
// and its score, each gap between them 4 pixels instead of 8
static int16_t hud_src[PPCV_W];
static scalen_map_t rows;
static bool maps_made;

static void make_maps(void) {
    for (int x = 0; x < PPCV_W; x++) hud_src[x] = -1;
    static const struct { int col, n; } groups[] = {{1, 9}, {11, 3}, {15, 6}, {22, 9}};
    int x = 14;
    for (unsigned g = 0; g < 4; g++) {
        for (int i = 0; i < groups[g].n * 8; i++) hud_src[x + i] = (int16_t)(groups[g].col * 8 + i);
        x += groups[g].n * 8 + 4;
    }
    scalen_map(&rows, PPCV_H - 8, ARC_H - 8);
    maps_made = true;
}

// output line r (0-191) of the console's picture, in pens
PPCV_HOT static void out_line(const uint8_t *lo, int r, uint8_t *line) {
    if (r < 8) {
        const uint8_t *s = lo + r * PPCV_W;
        for (int x = 0; x < PPCV_W; x++) line[x] = hud_src[x] < 0 ? 0 : s[hud_src[x]];
        return;
    }
    scalen_row(lo + 8 * PPCV_W, PPCV_W, PPCV_W, PPCV_H - 8, &rows, r - 8, line);
}

void ppcv_scaled(const uint8_t *lo, uint8_t *out) {
    if (!maps_made) make_maps();
    for (int r = 0; r < ARC_H; r++) out_line(lo, r, out + r * PPCV_W);
}

// ---- the colours ---------------------------------------------------------------------------
// The nearest TMS9918 colour in OKLab (arc_nearest), but for these, picked
// by eye against MAME's picture: the reds are the console's medium red, not
// its dark one; skin is light red, not grey; Popeye's white is white; the
// platforms' blue-grey is grey; the browns of the stairs and Olive's skirt
// would be black or red, and are dark red and dark yellow; Bluto's purple
// is magenta, not dark blue.
static const struct { uint32_t rgb; uint8_t tms; } picks[] = {
    {0xe10000, 8},  {0xe1a7a8, 9},  {0xe1e1ee, 15}, {0x636378, 14}, {0x472400, 6},
    {0xbb9878, 10}, {0x987e78, 6},  {0x8b00a8, 13},
};

static uint8_t nearest(uint32_t rgb) {
    if (rgb == 0) return ARC_BLACK;
    for (unsigned i = 0; i < sizeof picks / sizeof picks[0]; i++)
        if (picks[i].rgb == rgb) return picks[i].tms;
    return arc_nearest(rgb, 0);
}

uint8_t ppcv_colour(uint8_t bank, int pen) {
    uint32_t rgb[PPV_PENS];
    ppv_palette(bank, rgb);
    return nearest(rgb[pen]);
}

static uint8_t tms[PPV_PENS + 1];
static int tms_bank = -1;

static void set_bank(uint8_t bank) {
    if (bank == tms_bank) return;
    uint32_t rgb[PPV_PENS];
    ppv_palette(bank, rgb);
    for (int p = 0; p < PPV_PENS; p++) tms[p] = nearest(rgb[p]);
    tms_bank = bank;
}

static uint8_t lo_buf[PPCV_H * PPCV_W];

uint8_t *ppcv_scratch(size_t *size) {
    *size = sizeof lo_buf;
    return lo_buf;
}

// What changed since the last picture: the lines to make again, and the
// bands of the console's screen to send again because of them.
static pp_video_t last;
static bool have_last;
static uint8_t dirty[PPCV_H];

static void mark(int y0, int y1) {      // lines y0 to y1, as far as they are on the screen
    if (y0 < 0) y0 = 0;
    if (y1 > PPCV_H - 1) y1 = PPCV_H - 1;
    for (int y = y0; y <= y1; y++) dirty[y] = 1;
}

static inline uint32_t ld32(const uint8_t *p) {
    uint32_t w;
    memcpy(&w, p, 4);
    return w;
}

static void mark_sprite(const uint8_t *s) {
    if (s[0]) mark(240 - s[1], 247 - s[1]);
}

PPCV_HOT static bool find_changes(const pp_video_t *v) {
    if (!have_last || v->spr[0] != last.spr[0] || v->spr[1] != last.spr[1] || v->bg[0] != last.bg[0]) {
        memset(dirty, 1, sizeof dirty);
        return true;
    }
    memset(dirty, 0, sizeof dirty);
    bool any = false;
    // the background: a 4-byte word is in one row of the bitmap, 8 of its lines, 4 of ours
    for (int i = 0; i < 0x1000; i += 4)
        if (ld32(v->bg + i) != ld32(last.bg + i)) {
            const int sy = (i >> 6) * 8, y = (sy + 0x200 - 32 - 2 * v->spr[1]) / 2;
            mark(y, y + 3);
            any = true;
        }
    // the text: a word is 4 places in one row
    for (int i = 2 * 32; i < 30 * 32; i += 4)
        if (ld32(v->vram + i) != ld32(last.vram + i) || ld32(v->cram + i) != ld32(last.cram + i)) {
            const int tr = i / 32;
            mark((tr - 2) * 8, (tr - 2) * 8 + 7);
            any = true;
        }
    // the sprites: where each one that changed was, and where it is
    for (int i = 1; i < 0xa0; i++)
        if (ld32(v->spr + 4 * i) != ld32(last.spr + 4 * i)) {
            mark_sprite(v->spr + 4 * i);
            mark_sprite(last.spr + 4 * i);
            any = true;
        }
    return any;
}

void ppcv_invalidate(void) { have_last = false; }

static uint32_t pictures_drawn;
static uint16_t band_lo[ARC_H / 8], band_hi[ARC_H / 8];   // the lines each band is made from

PPCV_HOT void ppcv_draw(arc_screen_t *s, const pp_video_t *v) {
    if (!maps_made) make_maps();
    if (!pictures_drawn++) {
        // each band's source lines: the lines its output lines are made
        // of, and their neighbours (scalen's stroke rule looks at them)
        band_lo[0] = 0;
        band_hi[0] = 7;
        for (int band = 1; band < ARC_H / 8; band++) {
            const int r0 = band * 8 - 8, r1 = r0 + 7;
            band_lo[band] = (uint16_t)(8 + rows.pos[r0] - 1);
            band_hi[band] = (uint16_t)(8 + rows.pos[r1] + rows.pair[r1] + 1);
            if (band_hi[band] > PPCV_H - 1) band_hi[band] = PPCV_H - 1;
        }
    }
    const int bank = v->spr[3];
    bool all = bank != tms_bank;
    set_bank((uint8_t)bank);
    if (!find_changes(v) && !all) {
        arc_screen_done(s);
        return;
    }
    if (all) memset(dirty, 1, sizeof dirty);
    sprite_lines(v);
    for (int y = 0; y < PPCV_H; y++)
        if (dirty[y]) compose_line(v, y, lo_buf + y * PPCV_W);
    for (int band = 0; band < ARC_H / 8; band++) {
        bool changed = false;
        for (int y = band_lo[band]; y <= band_hi[band] && !changed; y++) changed = dirty[y];
        if (!changed) continue;
        for (int y = 0; y < 8; y++) {
            uint8_t px[PPCV_W];
            out_line(lo_buf, band * 8 + y, px);
            for (int x = 0; x < PPCV_W; x++) px[x] = tms[px[x]];
            for (int cx = 0; cx < 32; cx++) arc_screen_span(s, (unsigned)(band * 256 + cx * 8 + y), &px[cx * 8]);
        }
        arc_screen_band(s, (unsigned)band);
    }
    last = *v;
    have_last = true;
    arc_screen_done(s);
}
