// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// test/pp/bench.c -- the plugin's work for each list, for the kit's
// tools/armcount (test/pp/armcount.sh builds and runs it): main.c's loop
// without the console, the card or USB. bench_data is the user's
// popeye.zip, which armcount.py loads (--load bench_data=popeye.zip); the
// inputs are a fixed game: a coin, a start, then the stick and the punch.
#include <stdint.h>
#include <string.h>

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "pp.h"
#include "ppcv.h"
#include "pproms.h"
#include "ppsnd.h"

uint8_t bench_data[0x10000];            // the zip; its end is found from its directory's end

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static pp_video_t keep[2];
static uint8_t list[16384];
static int16_t samples[ARC_PCM_N];
static uint32_t lists;

static bool zip_read(void *ctx, uint32_t pos, uint8_t *dst, uint32_t n) {
    (void)ctx;
    if (pos + n > sizeof bench_data) return false;
    memcpy(dst, bench_data + pos, n);
    return true;
}

static void on_vblank(void) { keep[arc_run_vblank(&run, pp_now_cycles())] = pp.v; }

// a game a list at a time: a coin at list 60, a start at 180, then 2 s
// moves left and right, up and down, with a punch every 40 lists
static void inputs(uint32_t k) {
    pp.in_system = (uint8_t)((k >= 60 && k < 66 ? 0x80 : 0) | (k >= 180 && k < 186 ? 0x04 : 0));
    if (k < 400) {
        pp.in_p1 = 0;
        return;
    }
    static const uint8_t ways[] = {0x02, 0x01, 0x04, 0x02, 0x08, 0x01, 0x01, 0x02};
    pp.in_p1 = (uint8_t)(ways[(k / 120) % 8] | (k % 40 < 4 ? 0x10 : 0));
}

static void bench_list(void) {
    inputs(lists++);
    pp_run_to_cycles(arc_run_next(&run));
    const int k = arc_run_picture(&run, screen.dirty);
    if (k >= 0) {
#ifdef BENCH_WHOLE
        ppcv_invalidate();              // every picture made whole: the worst case
#endif
        ppcv_draw(&screen, &keep[k]);
    }
    ppsnd_cart(samples, ARC_PCM_N);
    arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, samples, ARC_PCM_N));
}

void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }

int main(void) {
    // the zip's size: up to its end of central directory record
    uint32_t size = sizeof bench_data;
    for (uint32_t i = sizeof bench_data - 22; i > 0; i--)
        if (bench_data[i] == 'P' && bench_data[i + 1] == 'K' && bench_data[i + 2] == 5 && bench_data[i + 3] == 6) {
            size = i + 22 + (uint32_t)(bench_data[i + 20] | bench_data[i + 21] << 8);
            break;
        }
    size_t room;
    uint8_t *scratch = ppcv_scratch(&room);
    size_t used = pp_roms_place(scratch, 0);
    arc_roms_take(zip_read, 0, size, pp_rom_list, PP_GROUP0_N, 0, scratch + used, (uint32_t)(room - used));
    pp_roms_finish(0);
    used = pp_roms_place(scratch, 1);
    arc_roms_take(zip_read, 0, size, pp_rom_list + PP_GROUP0_N, PP_ROMS_N - PP_GROUP0_N, 0, scratch + used,
                  (uint32_t)(room - used));
    pp_roms_finish(1);
    ppcv_init();
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    pp_power_on();
    pp_on_vblank = on_vblank;
    ppsnd_cart_init();
    arc_run_start(&run, pp_cycles(), ARC_CYCLES_Q16(PP_CLOCK), 2600, 4);
    for (;;) {
        bench_list();
        bench_mark();
    }
}

extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) { __asm volatile("ldr sp, =__stack_top\n bl main\n b ."); }
void *_sbrk(int n) {
    (void)n;
    return (void *)-1;
}
