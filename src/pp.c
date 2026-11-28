// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// pp.c -- the Popeye board (pp.h), following MAME 0.288's popeye.cpp
// (tpp2_state, the "popeye" set; BSD-3-Clause, by smf, Nicola Salmoria and
// Couriersud). The Z80 is the kit's lib/z80, the scheduler lib/sched and
// the AY lib/ay8910, all three MAME's. This file includes z80.c and
// sched.c, so the CPU's memory and I/O are inlined into it: build it with
// -O3 -fno-data-sections (CMakeLists.txt).
#include "pp.h"

#include <string.h>

#include "sched/sched.h"
#include "z80/z80.h"

// the board's handlers in RAM on the cart, with the core
#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define PP_HOT __attribute__((section(".time_critical.pp")))
#else
#define PP_HOT
#endif

pp_roms_t pp_roms;
pp_board_t pp;
ay8910_t pp_ay;
uint64_t pp_ay_made;
void (*pp_on_vblank)(void);
void (*pp_on_ay_write)(int port, uint8_t data);
void (*pp_on_bg_write)(uint16_t addr, uint8_t data);
void (*pp_on_prot_write)(uint16_t addr, uint8_t data);

// ---- the ROMs ------------------------------------------------------------------------------
// tpp2_state::decrypt_rom: the address lines and the data lines swapped
static unsigned bitswap(unsigned v, int n, const int8_t *bits) {
    unsigned r = 0;
    for (int i = 0; i < n; i++) r |= ((v >> bits[i]) & 1u) << (n - 1 - i);
    return r;
}
void pp_decrypt(const uint8_t *raw) {
    static const int8_t abits[16] = {15, 14, 13, 12, 11, 10, 8, 7, 6, 3, 9, 5, 4, 2, 1, 0};
    static const int8_t dbits[8] = {3, 4, 2, 5, 1, 6, 0, 7};
    for (unsigned i = 0; i < 0x8000; i++)
        pp_roms.prog[i] = (uint8_t)bitswap(raw[bitswap(i, 16, abits) ^ 0x3f], 8, dbits);
}

// ---- the scheduler's CPU, lines and timers -------------------------------------------------
enum { IN_NMI, IN_RESET };
static int tm_vblank, tm_sound;

static void pp_refresh(uint8_t i);
static uint8_t pp_rd(uint16_t a);
static void pp_wr(uint16_t a, uint8_t d);
static uint8_t pp_in(uint16_t port);
static void pp_out(uint16_t port, uint8_t d);

#define Z80_CPUS 1
#define Z80_RD(cpu, a) pp_rd(a)
#define Z80_WR(cpu, a, d) pp_wr(a, d)
#define Z80_IN(cpu, port) pp_in(port)
#define Z80_OUT(cpu, port, d) pp_out(port, d)
// MAME's refresh_cb: the I register is on the address bus's top half in
// each M1's refresh cycle, and the board takes the NMI's enable (bit 8)
// and the watchdog's (bit 9) from it. Only I matters here, so each opcode
// fetch looks at it, and calls pp_refresh when it has changed. (I is the
// core's register: z80.c defines it.)
static uint8_t pp_i;                    // I as last seen
#define Z80_OPCODE(cpu, a, op) do { if (I != pp_i) pp_refresh(I); } while (0)
#ifndef Z80_NO_TRACE
extern void (*pp_trace)(void);
#define Z80_TRACE(cpu) do { if (pp_trace) pp_trace(); } while (0)
#endif
#include "z80/z80.c"
#ifndef Z80_NO_TRACE
void (*pp_trace)(void);
#endif

#define SCHED_CPUS 1
#define SCHED_RUN(d, n) z80_run(0, n)
#define SCHED_ABORT(d) z80_abort(0)
#define SCHED_DONE(d) z80_done(0)
#define SCHED_RESET(d) z80_reset(0)
#define SCHED_TIMERS 8
#define SCHED_LINES 2
#include "sched/sched.c"

// ---- the AY --------------------------------------------------------------------------------
// MAME's stream comes up to date (to the sample at now, inclusive) on a
// write that changes a register, and on the sound manager's update every
// 20 ms; a write is heard from where the stream is (lib/ay8910's README).
PP_HOT static void ay_update(void) {
    const uint64_t t = sched_ticks(sched_now(), pp_ay.rate) + 1;
    if (t > pp_ay_made) pp_ay_made = t;
}

// port A: DSW0, its bit 7 the DSW1 switch picked by port B (dsw1_read)
static uint8_t ay_port_r(void *user, int port) {
    (void)user;
    if (port != 0) return 0xff;     // port B has no read callback: (an output here)
    return (uint8_t)((pp.dsw0 & 0x7f) | (((pp.dsw1 >> pp.dswbit) & 1) << 7));
}
// port B: bit 0 flips the screen, bits 1-3 pick the DSW1 bit (popeye_portB_w)
static void ay_port_w(void *user, int port, uint8_t v) {
    (void)user;
    if (port != 1) return;
    pp.v.flip = v & 1;
    pp.dswbit = (uint8_t)((v & 0x0e) >> 1);
}

// ---- the CPU's bus -------------------------------------------------------------------------
PP_HOT static void pp_refresh(uint8_t i) {
    pp_i = i;
    const bool nmi = (i & 1) != 0;
    if (nmi != pp.nmi_enabled) {
        pp.nmi_enabled = nmi;
        // the line cleared when the NMI is turned off (MAME: through
        // set_input_line; only the edge counts, so straight away is the same)
        if (!nmi) z80_set_nmi(0, 0);
    }
    pp.watchdog_enabled = (i & 2) != 0;
}

// a nibble of the background (tpp2_state::background_w): C000-DFFF, bit 6
// of the address picks the nibble, bits 12-7 the row and 5-0 the column
PP_HOT static void background_w(uint16_t offset, uint8_t data) {
    const bool lsn = (offset & 0x40) == 0;
    offset = (uint16_t)(((offset & 0x1f80) >> 1) | (offset & 0x3f));
    uint8_t *b = &pp.v.bg[offset];
    *b = lsn ? (uint8_t)((*b & 0xf0) | (data & 0x0f)) : (uint8_t)((*b & 0x0f) | (data << 4));
}

PP_HOT static uint8_t pp_rd(uint16_t a) {
    if (a == 0xe000) {                  // the protection: the last two values, shifted
        const unsigned s = pp.prot_shift;
        return (uint8_t)(((pp.prot1 << s) | (pp.prot0 >> (8 - s))) & 0xff);
    }
    return 0;                           // E001 (the game checks bit 2 clear), and unmapped
}

PP_HOT static void pp_wr(uint16_t a, uint8_t d) {
    if (a >= 0xc000 && a < 0xe000) {
        if (pp_on_bg_write) pp_on_bg_write(a, d);
        background_w((uint16_t)(a - 0xc000), d);
    } else if (a == 0xe000 || a == 0xe001) {
        if (pp_on_prot_write) pp_on_prot_write(a, d);
        if (a == 0xe000) pp.prot_shift = d & 7;
        else {
            pp.prot0 = pp.prot1;
            pp.prot1 = d;
        }
    }
}

PP_HOT static uint8_t pp_in(uint16_t port) {
    switch (port & 0xff) {
    case 0: return pp.in_p1;
    case 1: return pp.in_p2;
    case 2: return (uint8_t)((pp.in_system & ~0x10) | ((pp.v.field ^ 1) << 4));
    case 3: return ay8910_data_r(&pp_ay);
    default: return 0;
    }
}

PP_HOT static void pp_out(uint16_t port, uint8_t d) {
    switch (port & 0xff) {
    case 0:
        if (pp_on_ay_write) pp_on_ay_write(0, d);
        ay8910_address_w(&pp_ay, d);
        break;
    case 1:
        if (pp_on_ay_write) pp_on_ay_write(1, d);
        if (pp_ay.active && (pp_ay.latch == 13 || pp_ay.regs[pp_ay.latch] != d)) ay_update();
        ay8910_data_w(&pp_ay, pp_ay_made, d);
        break;
    default: break;
    }
}

// ---- the screen ----------------------------------------------------------------------------
// MAME's screen: 59.94 Hz, VBLANK at the visible area's end and no blank
// time, so screen_vblank(1) then (0) every frame, the first a frame in.
PP_HOT static void vblank(int param) {
    (void)param;
    pp.frames++;
    if (pp_on_vblank) pp_on_vblank();
    // tnx1_state::screen_vblank
    memcpy(pp.v.spr, pp.ram + 0x400, sizeof pp.v.spr);   // the DMA: 8C00-8E7F
    pp.v.field ^= 1;
    if (pp.nmi_enabled) sched_set_input(IN_NMI, SCHED_ASSERT_LINE);
    // tpp2_state::screen_vblank: the watchdog
    uint8_t wc = pp.watchdog_counter;
    if (pp.nmi_enabled || !pp.watchdog_enabled) wc = 0;
    else wc = (uint8_t)((wc + 1) & 0xf);
    if ((wc ^ pp.watchdog_counter) & 4) {
        sched_set_input(IN_RESET, (wc & 4) ? SCHED_ASSERT_LINE : SCHED_CLEAR_LINE);
        ay8910_reset(&pp_ay, pp_ay_made);
        if (wc & 4) pp.resets++;
    }
    pp.watchdog_counter = wc;
    sched_timer_adjust(tm_vblank, PP_FRAME_AS, 0, SCHED_NEVER);
}

PP_HOT static void sound_update(int param) {
    (void)param;
    ay_update();
}

PP_HOT static void nmi_line(int state) { z80_set_nmi(0, state); }

// ---- power on ------------------------------------------------------------------------------
void pp_power_on(void) {
    memset(&pp, 0, sizeof pp);
    pp_i = 0;
    pp_ay_made = 0;
    // the dip switches as MAME has them: 1 coin 1 credit, "Nintendo", bit 4
    // unused (high); 3 lives, easy, bonus at 40000, demo sounds on, upright
    pp.dsw0 = 0x0f | 0x10 | 0x40;
    pp.dsw1 = 0x01 | 0x0c | 0x30;

    for (int p = 0; p < 256; p++) z80_rd_page[0][p] = 0, z80_wr_page[0][p] = 0;
    for (int p = 0; p < 0x80; p++) z80_rd_page[0][p] = pp_roms.prog + (p << 8);
    for (int p = 0x88; p < 0x90; p++) z80_rd_page[0][p] = z80_wr_page[0][p] = pp.ram + ((p - 0x88) << 8);
    // the text layer: written only (its reads are unmapped, 0)
    for (int p = 0xa0; p < 0xa4; p++) z80_wr_page[0][p] = pp.v.vram + ((p - 0xa0) << 8);
    for (int p = 0xa4; p < 0xa8; p++) z80_wr_page[0][p] = pp.v.cram + ((p - 0xa4) << 8);

    ay8910_config_t cfg = {0};
    cfg.clock = PP_AY_CLOCK;
    cfg.type = AY8910_AY;
    cfg.flags = AY8910_RESISTOR_OUTPUT;
    cfg.res_load[0] = cfg.res_load[1] = cfg.res_load[2] = 2000;
    cfg.port_r = ay_port_r;
    cfg.port_w = ay_port_w;
    ay8910_init(&pp_ay, &cfg);

    sched_init();
    sched_cpu(0, PP_CLOCK, 1, 1);
    sched_line(IN_NMI, 0, SCHED_LINE_NORMAL, 0xff, nmi_line);
    sched_line(IN_RESET, 0, SCHED_LINE_RESET, 0, NULL);
    tm_sound = sched_timer_alloc(sound_update);
    sched_timer_adjust(tm_sound, SCHED_HZ(50), 0, SCHED_HZ(50));
    tm_vblank = sched_timer_alloc(vblank);
    sched_timer_adjust(tm_vblank, PP_FRAME_AS, 0, SCHED_NEVER);
    // the machine's reset
    z80_start(0);
    sched_reset_cpu(0);
    z80_reset(0);
}

PP_HOT void pp_run_to_cycles(uint64_t cycles) { sched_run_to(cycles, PP_CLOCK); }
uint64_t pp_cycles(void) { return sched_ticks(sched_base(), PP_CLOCK); }
uint64_t pp_now_cycles(void) { return sched_ticks(sched_now(), PP_CLOCK); }

void pp_time(uint32_t *seconds, int64_t *attos) {
    sched_time_t t = sched_now();
    int64_t s = sched_epoch();
    while (t >= SCHED_SEC) { t -= SCHED_SEC; s++; }
    while (t < 0) { t += SCHED_SEC; s--; }
    *seconds = (uint32_t)s;
    *attos = t;
}
