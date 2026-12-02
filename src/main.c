// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// Popeye: Nintendo's 1982 arcade game, played from the user's own MAME set
// ("popeye": NEEDS /ARCADE/popeye.zip, wherever the menu found it, or under
// an older menu /ARCADE, then /POPEYE). The board (pp.c) is MAME 0.288's driver, its Z80,
// scheduler and AY the kit's lib/; its picture goes to the console 8 pixels
// at a time (ppcv.c) and its sound as samples through the console's DAC
// (ppsnd.c), in lists that run back to back (lib/arcade).
//
// The controls are every arcade plugin's (README.md):
//   stick, or a pad's d-pad or left stick      move (4 ways: the last pressed wins)
//   either fire button, or a pad's face buttons punch
//   keypad * or #, or a pad's minus            coin
//   keypad 1, or a pad's plus                  one-player start
//   keypad 2                                   two-player start
//   keypad 3, or a pad's Home                  the settings page
//
// The settings page (lib/dips, src/popeye_dips.h) shows the board's DIP
// switches by MAME's names, and keeps them in popeye.dip next to the set.
// The game stops while it's up. Popeye reads its switches when it starts,
// so a change starts the board again.
//
// The note on the menu after RESET: "POPEYE 60/s 0 late 9.1ms": pictures
// a second over the last second, lists the console ran again because the
// next wasn't ready (since the start), and the cart's average time to make
// a list over the last second (16.86 ms is all there is).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "cvdiag.h"
#include "cvframes.h"
#include "cvinput.h"
#include "cvsd.h"
#include "cvusb.h"
#include "dips/dipsarc.h"
#include "dips/dipscard.h"
#include "font8.h"
#include "gbkernel.h"
#include "handoff.h"
#include "pp.h"
#include "ppcv.h"
#include "pproms.h"
#include "ppsnd.h"
#include "popeye_dips.h"

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static arc_coin_t coin;
static uint8_t list[CVF_LIST_MAX];
static fs_t fs;
static pp_video_t keep[2];              // the picture's state at the VBLANK for each slot (arcrun.h)
static dips_t dips;                     // the settings page, and the board's switches
static char dips_dir[FS_LNAME];
static const char *dips_where;          // the set's folder: popeye.dip goes there
static uint8_t sector[512];

// ---- the console ---------------------------------------------------------------------------
static void tick(void) {
    cvf_task(time_us_32());
    cvusb_task();
}

static uint32_t published;

static void send(size_t n) {
    while (!cvf_publish(list, n)) tick();
    published++;
    tick();
}

// ---- the screen with no game: what's missing -----------------------------------------------
static uint8_t *px;                     // the picture's buffer, free until the game starts

static void text(int col, int row, const char *s, uint8_t colour) {
    for (; *s; s++, col++)
        for (int r = 0; r < 8; r++) {
            const int c = *s >= 32 && *s < 96 ? *s : '?';
            for (int i = 0; i < 8; i++)
                px[(row * 8 + r) * ARC_W + col * 8 + i] = (font8[c - 32][r] >> (7 - i) & 1) ? colour : ARC_BLACK;
        }
}

// l1, l2: what's wrong; h1, h2: what to do
static void __attribute__((noreturn)) stop(const char *l1, const char *l2, const char *h1, const char *h2,
                                           const char *note) {
    size_t room;
    px = ppcv_scratch(&room);
    memset(px, ARC_BLACK, ARC_W * ARC_H);
    text(3, 3, "POPEYE", 11);
    text(3, 6, l1, 15);
    text(3, 7, l2, 15);
    text(3, 10, h1, 14);
    text(3, 11, h2, 14);
    text(3, 20, "RESET: BACK TO THE MENU", 14);
    arc_screen_canvas(&screen, px);
    cvf_note(note);
    uint8_t psg[10];
    const int np = arc_dac_silence(&dac, psg);
    for (;;) send(arc_screen_plain_list(&screen, list, psg, np));
}

static void load_roms(void) {
    if (!cvsd_card_in() || !(cvsd_resume() || cvsd_init()) || fs_mount(&fs, cvsd_read) != FS_OK)
        stop("NO CARD.", "", "PUT MAME'S POPEYE.ZIP", "IN /ARCADE ON THE CARD", "POPEYE: no card");
    // into the picture's buffer, in two groups (pproms.h), the zip's pieces
    // after them: each from the set the menu found and the rest of its
    // folder, or under an older menu /ARCADE, then /POPEYE and /POPEYE.ZIP
    size_t room;
    uint8_t *scratch = ppcv_scratch(&room);
    size_t used = pp_roms_place(scratch, 0);
    bool menu;
    uint32_t found = arc_roms_need(&fs, 0, CVPLUGIN_NEED0, "/POPEYE", "/POPEYE.ZIP", pp_rom_list, PP_GROUP0_N,
                                   scratch + used, (uint32_t)(room - used), tick, &menu);
    if (found == ARC_ROMS_ALL(PP_GROUP0_N)) pp_roms_finish(0);
    used = pp_roms_place(scratch, 1);
    found |= arc_roms_need(&fs, 0, CVPLUGIN_NEED0, "/POPEYE", "/POPEYE.ZIP", pp_rom_list + PP_GROUP0_N,
                           PP_ROMS_N - PP_GROUP0_N, scratch + used, (uint32_t)(room - used), tick, NULL)
             << PP_GROUP0_N;
    if (found != ARC_ROMS_ALL(PP_ROMS_N)) {
        const char *first;
        const int missing = arc_roms_missing(pp_rom_list, PP_ROMS_N, found, &first);
        static char l1[40], l2[40], note[48];
        snprintf(l1, sizeof l1, "%d OF %d ROMS MISSING,", missing, PP_ROMS_N);
        snprintf(l2, sizeof l2, "THE FIRST %s", first);
        for (char *c = l2; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
        snprintf(note, sizeof note, "POPEYE: %d missing: %s", missing, first);   // (32 characters at most)
        if (menu) {                     // the set the menu gave: it asks for another next time
            cvsd_need_bad(0);
            stop(l1, l2, "THAT ISN'T POPEYE'S SET", "PICK IT AGAIN NEXT TIME", note);
        }
        stop(l1, l2, "PUT MAME'S POPEYE.ZIP", "IN /ARCADE ON THE CARD", note);
    }
    pp_roms_finish(1);
    ppcv_init();                        // the sprites at half size, from the scratch
}

// ---- the controls --------------------------------------------------------------------------
// The arcade's stick has 4 ways: of the ways held, the one pressed last.
static uint8_t way_held, way;

static uint8_t four_way(uint8_t held) {
    const uint8_t pressed = held & (uint8_t)~way_held;
    way_held = held;
    if (pressed) way = pressed & (uint8_t)-pressed;        // (two at once: the first)
    else if (!(held & way)) way = held & (uint8_t)-held;
    return held ? way : 0;
}

typedef struct {
    uint8_t held;                       // the board's bits: right 1, left 2, up 4, down 8
    bool punch, coin, start1, start2;
    unsigned page;                      // the settings page's keys (dips_keys)
} controls_t;

static void controls(controls_t *c) {
    uint8_t joy, fire, lines;
    cvf_input(&joy, &fire, &lines);                     // low = pressed
    const int key = cvin_decode_key(lines);
    uint32_t dirs = 0, buttons = 0;
    gamepad_t p;
    if (cvusb_pad(0, &p)) {
        dirs = cvusb_pad_dirs(&p);
        buttons = p.buttons;
    }
    uint8_t held = 0;
    if (!(joy & 2) || (dirs & GP_RIGHT)) held |= 0x01;
    if (!(joy & 8) || (dirs & GP_LEFT)) held |= 0x02;
    if (!(joy & 1) || (dirs & GP_UP)) held |= 0x04;
    if (!(joy & 4) || (dirs & GP_DOWN)) held |= 0x08;
    c->held = held;
    c->punch = (fire & 3) != 3 || (buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH));
    c->coin = key == CVIN_STAR || key == CVIN_HASH || (buttons & GP_MINUS);
    c->start1 = key == 1 || (buttons & GP_PLUS);
    c->start2 = key == 2;
    c->page = dips_keys(held & 0x04, held & 0x08, held & 0x02, held & 0x01, c->punch, key, -1, buttons & GP_HOME);
}

// the controls to the board, a list the game runs
static void to_board(const controls_t *c) {
    pp.in_p1 = (uint8_t)(four_way(c->held) | (c->punch ? 0x10 : 0));
    pp.in_system = (uint8_t)((arc_coin(&coin, c->coin) ? 0x80 : 0) | (c->start1 ? 0x04 : 0) | (c->start2 ? 0x08 : 0));
}

// ---- the board's VBLANK --------------------------------------------------------------------
static void on_vblank(void) { keep[arc_run_vblank(&run, pp_now_cycles())] = pp.v; }

// the board at power on, with the page's switches
static void board_start(void) {
    pp_power_on();
    pp.dsw0 = dips_port(&dips, 1, pp.dsw0);
    pp.dsw1 = dips_port(&dips, 0, pp.dsw1);
    pp_on_vblank = on_vblank;
    ppsnd_cart_init();
    arc_run_start(&run, pp_cycles(), ARC_CYCLES_Q16(PP_CLOCK), 2600, 4);
    coin = (arc_coin_t){0};
}

// ---- the settings page (lib/dips) ------------------------------------------------------------
// While it's up the board waits where it is, and the lists are plain ones:
// the page and silence.
static bool page_closed;                // the late count starts again

static void page_open(void *ctx) {
    (void)ctx;
    dips_arc_open(&screen);
}

static void page_list(void *ctx) {
    (void)ctx;
    uint8_t psg[10];
    const int np = arc_dac_silence(&dac, psg);
    send(dips_arc_list(&dips, &screen, list, psg, np));
}

// the page closed: a change is kept (dips_frame saved it) and the board
// starts again; either way the whole picture is drawn again
static void page_back(void *ctx, bool changed) {
    (void)ctx;
    if (changed) {
        if (!dips.saved) cvf_note("POPEYE: settings not saved");
        board_start();
    }
    ppcv_invalidate();
    page_closed = true;
}

static const dips_calls_t page = {page_open, page_list, page_back};

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvf_note("POPEYE");
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    cvusb_start();
    load_roms();
    // the settings: popeye.dip next to the set, if it's there
    fs_set_writer(&fs, cvsd_write);
    dips_init(&dips, &popeye_dips);
    dips_where = dips_folder(&fs, "/POPEYE", dips_dir);
    dips_load(&dips, &fs, dips_where, sector);
    board_start();

    uint32_t frames0 = cvf_frames(), published0 = published;
    uint32_t t_note = time_us_32(), busy = 0, lists = 0, pictures = 0;
    static int16_t samples[ARC_PCM_N];
    for (;;) {
        const uint32_t t0 = time_us_32();
        controls_t c;
        controls(&c);
        if (!dips_frame(&dips, c.page, &fs, dips_where, sector, &page, NULL)) {
            if (page_closed) {          // lists the page's card write held up aren't the game's
                page_closed = false;
                frames0 = cvf_frames();
                published0 = published;
                pictures = run.pictures;
                busy = lists = 0;
                t_note = time_us_32();
            }
            continue;
        }
        to_board(&c);
        pp_run_to_cycles(arc_run_next(&run));
        const int k = arc_run_picture(&run, screen.dirty);
        if (k >= 0) ppcv_draw(&screen, &keep[k]);
        ppsnd_cart(samples, ARC_PCM_N);
        const size_t n = arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, samples, ARC_PCM_N));
        busy += time_us_32() - t0;
        lists++;
        send(n);
        if (time_us_32() - t_note >= 1000000) {
            // lists the console ran again: its frames less the lists it was given
            const uint32_t ran = cvf_frames() - frames0, given = published - published0;
            const uint32_t late = ran > given + 1 ? ran - given - 1 : 0;
            const uint32_t avg10 = lists ? busy / lists / 100 : 0;  // tenths of a millisecond
            static char note[40];
            // (the menu shows 32 characters of the note. GCC sees that huge numbers would
            // cut it short: they don't come here)
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif
            snprintf(note, sizeof note, "POPEYE %lu/s %lu late %lu.%lums", (unsigned long)(run.pictures - pictures),
                     (unsigned long)late, (unsigned long)(avg10 / 10), (unsigned long)(avg10 % 10));
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
            cvf_note(note);
            pictures = run.pictures;
            busy = lists = 0;
            t_note += 1000000;
        }
    }
}
