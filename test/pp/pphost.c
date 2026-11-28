// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// test/pp/pphost.c -- the Popeye board (src/pp.c) on the Mac, writing what
// the kit's tools/mame-compare/dump.lua writes in MAME (test/pp/popeye.desc):
// a record each frame, the picture every Nth, and the write log, with the
// input script applied as dump.lua applies it. test/pp/compare.sh runs both.
//
//   pphost -roms popeye.zip -frames N [-dump F] [-pix F] [-pixevery N]
//          [-taps F] [-script F] [-lag N]
//
// The ROMs are read from the user's zip (never from the repository).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../tools/mame-compare/mame_compare.h"
#include "arcade/arcroms.h"
#include "pp.h"
#include "pproms.h"
#include "ppcv.h"
#include "ppsnd.h"
#include "tms9918_rgb.h"
#include "ppvid.h"
#include "z80/z80.h"

static FILE *dump, *pix, *taps, *snd;     // snd: the output node's volts, 48,000 floats a second
static FILE *cartsnd;                    // the cart's samples (int16, 64 to a DAC level), ARC_PCM_RATE_Q8 / 256 a second
static uint32_t frames = 600, pixevery = 0;
static int lag = 1;
static mc_script_t script;
static uint8_t pens[PPV_W * PPV_H];
static uint32_t rgb[PPV_W * PPV_H];
#define KEEP 4
static pp_video_t kept[KEEP];
static FILE *against, *cvpix;          // cvpix: the console's picture (-cv)
static arc_screen_t cvscreen;
static uint8_t cvpx[ARC_W * ARC_H];
static uint32_t cvrgb[ARC_W * ARC_H];
static uint32_t hist[256][PPV_PENS];     // -hist: each palette bank's pens, by pixels at half size
static bool want_hist, cv_whole;         // cv_whole: every picture made whole (-cvwhole 1)                   // -analyse: MAME's pictures, for the sprites' priority
static uint8_t mpix[PPV_W * PPV_H * 4];
static uint32_t shown[16][2];           // by the background's pen: sprite pixels MAME shows, hides

static void analyse(uint32_t n, const pp_video_t *v, const uint32_t *pal) {
    uint32_t hdr[2];
    for (;;) {
        if (fread(hdr, 1, 8, against) != 8) { fclose(against); against = NULL; return; }
        if (fread(mpix, 1, sizeof mpix, against) != sizeof mpix) { fclose(against); against = NULL; return; }
        if (hdr[0] == n) break;
        if (hdr[0] > n) return;
    }
    // the sprites alone, then each sprite pixel against MAME's
    static uint8_t spr[PPV_W * PPV_H], bg[PPV_W * PPV_H];
    pp_video_t t = *v;
    memset(t.vram, 0, sizeof t.vram);
    ppv_full(&t, spr);
    t.spr[0] = t.spr[1] = 0;
    for (int o = 4; o < 0x280; o++) t.spr[o] = 0;
    ppv_full(&t, bg);
    for (int i = 0; i < PPV_W * PPV_H; i++) {
        if (spr[i] < 48 || spr[i] == bg[i]) continue;
        const uint32_t m = (uint32_t)mpix[i * 4 + 2] << 16 | mpix[i * 4 + 1] << 8 | mpix[i * 4];
        if (pal[spr[i]] == pal[bg[i]]) continue;
        if (m == pal[spr[i]]) shown[bg[i] & 15][0]++;
        else if (m == pal[bg[i]]) shown[bg[i] & 15][1]++;
    }
}

static bool zip_read(void *ctx, uint32_t pos, uint8_t *dst, uint32_t n) {
    FILE *f = ctx;
    return fseek(f, (long)pos, SEEK_SET) == 0 && fread(dst, 1, n, f) == n;
}

static void tap(const char *name, unsigned addr, unsigned data) {
    if (!taps) return;
    uint32_t s;
    int64_t a;
    pp_time(&s, &a);
    mc_tap(taps, name, pp.frames, addr, data, s, a);
}
static void on_ay(int port, uint8_t d) { tap("ay", (unsigned)port, d); }
static void on_bg(uint16_t a, uint8_t d) { tap("bg", a, d); }
static void on_prot(uint16_t a, uint8_t d) { tap("prot", a, d); }

static void on_vblank(void) {
    const uint32_t n = pp.frames;
    // the picture this VBLANK draws (MAME draws it before the DMA)
    if ((pix || cvpix || want_hist) && pixevery) {
        kept[n % KEEP] = pp.v;
        const bool due = n % pixevery == 0 && n > (uint32_t)lag;
        const pp_video_t *v = &kept[(n - (uint32_t)lag) % KEEP];
        // the console's picture every frame, as the cart makes it (only what
        // changed), or whole each time (-cvwhole 1): the two must agree
        if (cvpix && n > (uint32_t)lag) {
            if (cv_whole) ppcv_invalidate();
            ppcv_draw(&cvscreen, v);
            if (due) {
                arc_screen_wanted(&cvscreen, cvpx);
                for (int i = 0; i < ARC_W * ARC_H; i++)
                    cvrgb[i] = (uint32_t)tms9918_rgb[cvpx[i]][0] << 16 | (uint32_t)tms9918_rgb[cvpx[i]][1] << 8 | tms9918_rgb[cvpx[i]][2];
                mc_pix(cvpix, n, ARC_W, ARC_H, cvrgb);
            }
        }
        if (due && (pix || against || want_hist)) {
            uint32_t pal[PPV_PENS];
            ppv_palette(v->spr[3], pal);
            ppv_full(v, pens);
            for (int i = 0; i < PPV_W * PPV_H; i++) rgb[i] = pal[pens[i]];
            if (pix) mc_pix(pix, n, PPV_W, PPV_H, rgb);
            if (against) analyse(n, v, pal);
            if (want_hist) {
                static uint8_t lo[PPCV_W * PPCV_H];
                ppcv_compose(v, lo);
                for (int i = 0; i < PPCV_W * PPCV_H; i++) hist[v->spr[3]][lo[i]]++;
            }
        }
    }
    if (dump) {
        mc_begin(dump, "PPFR", n);
        mc_bytes(dump, pp.ram, 0x400);
        mc_bytes(dump, pp.ram + 0x400, 0x280);
        mc_bytes(dump, pp.ram + 0x680, 0x180);
        mc_bytes(dump, pp.v.vram, 0x400);
        mc_bytes(dump, pp.v.cram, 0x400);
        z80_regs_t r;
        z80_regs(0, &r);
        mc_u16(dump, r.pc); mc_u16(dump, r.sp); mc_u16(dump, r.af); mc_u16(dump, r.bc);
        mc_u16(dump, r.de); mc_u16(dump, r.hl); mc_u16(dump, r.ix); mc_u16(dump, r.iy);
        mc_u8(dump, r.i);
    }
    // this frame's events: the game sees them from the next frame on
    for (int i = 0; i < script.n; i++) {
        const mc_event_t *e = &script.ev[i];
        if (e->frame != n) continue;
        if (!strcmp(e->name, "coin")) pp.in_system = (uint8_t)mc_apply(pp.in_system, 0x80, e->value);
        else if (!strcmp(e->name, "start")) pp.in_system = (uint8_t)mc_apply(pp.in_system, 0x0c, e->value);
        else if (!strcmp(e->name, "p1")) pp.in_p1 = (uint8_t)mc_apply(pp.in_p1, 0x1f, e->value);
        else fprintf(stderr, "pphost: what input is %s?\n", e->name);
    }
}

int main(int argc, char **argv) {
    const char *zip = NULL, *scriptname = NULL;
    for (int i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (!strcmp(k, "-roms")) zip = v;
        else if (!strcmp(k, "-frames")) frames = (uint32_t)atoi(v);
        else if (!strcmp(k, "-dump")) dump = fopen(v, "wb");
        else if (!strcmp(k, "-pix")) pix = fopen(v, "wb");
        else if (!strcmp(k, "-pixevery")) pixevery = (uint32_t)atoi(v);
        else if (!strcmp(k, "-taps")) taps = fopen(v, "w");
        else if (!strcmp(k, "-script")) scriptname = v;
        else if (!strcmp(k, "-lag")) lag = atoi(v);
        else if (!strcmp(k, "-analyse")) against = fopen(v, "rb");
        else if (!strcmp(k, "-snd")) snd = fopen(v, "wb");
        else if (!strcmp(k, "-cartsnd")) cartsnd = fopen(v, "wb");
        else if (!strcmp(k, "-cv")) cvpix = fopen(v, "wb");
        else if (!strcmp(k, "-hist")) want_hist = atoi(v) != 0;
        else if (!strcmp(k, "-cvwhole")) cv_whole = atoi(v) != 0;
        else { fprintf(stderr, "pphost: what is %s?\n", k); return 2; }
    }
    if (!zip) { fprintf(stderr, "pphost: -roms popeye.zip\n"); return 2; }
    FILE *z = fopen(zip, "rb");
    if (!z) { perror(zip); return 2; }
    fseek(z, 0, SEEK_END);
    const uint32_t size = (uint32_t)ftell(z);
    static uint8_t buf[0x10000], scratch0[0x10000], scratch1[0x10000];
    pp_roms_place(scratch0, 0);
    uint32_t found = arc_roms_take(zip_read, z, size, pp_rom_list, PP_GROUP0_N, 0, buf, sizeof buf);
    if (found == ARC_ROMS_ALL(PP_GROUP0_N)) pp_roms_finish(0);
    pp_roms_place(scratch1, 1);
    found |= arc_roms_take(zip_read, z, size, pp_rom_list + PP_GROUP0_N, PP_ROMS_N - PP_GROUP0_N, 0, buf, sizeof buf)
             << PP_GROUP0_N;
    fclose(z);
    if (found != ARC_ROMS_ALL(PP_ROMS_N)) {
        const char *first;
        fprintf(stderr, "pphost: %d ROMs missing, the first %s\n", arc_roms_missing(pp_rom_list, PP_ROMS_N, found, &first), first);
        return 1;
    }
    pp_roms_finish(1);
    ppcv_init();
    arc_screen_init(&cvscreen);
    if (mc_script_load(scriptname, &script)) { fprintf(stderr, "pphost: no script %s\n", scriptname); return 2; }
    pp_power_on();
    pp_on_vblank = on_vblank;
    pp_on_ay_write = on_ay;
    pp_on_bg_write = on_bg;
    pp_on_prot_write = on_prot;
    if (cartsnd) ppsnd_cart_init();
    else ppsnd_init(pp_ay.rate, 48000, 48000.0);
    uint64_t bins = 0;
    while (pp.frames < frames) {
        pp_run_to_cycles(pp_cycles() + 4000);
        // the sound up to where the AY's stream has been made
        if (cartsnd) {
            while (ppsnd_made() + 100 < pp_ay_made) {
                int16_t v;
                ppsnd_cart(&v, 1);
                fwrite(&v, sizeof v, 1, cartsnd);
            }
            continue;
        }
        const uint64_t upto = pp_ay_made * 48000 / pp_ay.rate;
        for (; bins < upto; bins++) {
            const float v = ppsnd_bin();
            if (snd) fwrite(&v, sizeof v, 1, snd);
        }
    }
    if (cartsnd) fclose(cartsnd);
    if (snd) fclose(snd);
    if (dump) fclose(dump);
    if (pix) fclose(pix);
    if (cvpix) fclose(cvpix);
    if (taps) fclose(taps);
    printf("pphost: %u frames, %u watchdog resets\n", pp.frames, pp.resets);
    if (want_hist)
        for (int b = 0; b < 256; b++)
            for (int p = 0; p < PPV_PENS; p++)
                if (hist[b][p]) {
                    uint32_t pal[PPV_PENS];
                    ppv_palette((uint8_t)b, pal);
                    printf("  bank %02x pen %2d %06x -> %2d: %u\n", b, p, pal[p], ppcv_colour((uint8_t)b, p), hist[b][p]);
                }
    for (int i = 0; i < 16; i++)
        if (shown[i][0] || shown[i][1]) printf("  background pen %2d: sprites shown %u, hidden %u\n", i, shown[i][0], shown[i][1]);
    return 0;
}
