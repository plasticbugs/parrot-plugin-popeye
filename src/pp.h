// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// pp.h -- Nintendo's Popeye board (TPP2-01-CPU, TPP2-01-VIDEO, revision D),
// as MAME 0.288's popeye.cpp (tpp2_state, the "popeye" set) runs it: the
// Z80 at 4 MHz, its RAM, the AY-3-8910 at 2 MHz with the dip switches on
// its port A and the flip and switch select on port B, the protection's
// shifter at E000-E001, the NMI enabled by the Z80's I register (seen on
// the refresh cycle), the watchdog that resets the Z80 and the AY, and the
// video state the picture is made from: the text layer, the background
// bitmap, and the sprites, scroll and palette bank copied by DMA at each
// VBLANK.
//
// The CPU, scheduler and sound chip are the kit's lib/z80, lib/sched and
// lib/ay8910. The ROMs come from the user's set (main.c, or the Mac tests).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ay8910/ay8910.h"

#define PP_CLOCK      4000000u          // the Z80: 8 MHz / 2
#define PP_AY_CLOCK   2000000u          // the AY: 8 MHz / 4
// a frame: MAME's 59.94 Hz, as attoseconds (HZ_TO_ATTOSECONDS(59.94))
#define PP_FRAME_AS   16683350016683350LL

// the ROMs, decoded as MAME's regions hold them (pp_decrypt makes the program)
typedef struct {
    uint8_t prog[0x8000];               // the program, decrypted
    uint8_t chars[0x800];               // gfx1: the second half of tpp2-v.5n
    uint8_t proms[0x40];                // tpp2-c.4a (background), tpp2-c.3a (text)
    uint8_t sprpal[0x100];              // tpp2-c.5a high nibble, tpp2-c.5b low
    // gfx2 (tpp2-v.1e, 1f, 1j, 1k, 0x8000 bytes): on the cart only while
    // the picture's own copy is made from it (pproms.h), so not kept here
    const uint8_t *sprites;
} pp_roms_t;
extern pp_roms_t pp_roms;
// the four program ROMs as loaded (0x8000 bytes) into pp_roms.prog, decrypted
void pp_decrypt(const uint8_t *raw);

// What a picture is made from, as MAME's screen_update sees it at a VBLANK:
// the text layer and background as they are, and the sprites, scroll and
// palette bank as the last VBLANK's DMA left them.
typedef struct {
    uint8_t vram[0x400], cram[0x400];   // the text layer: codes and colours, 32 x 32
    uint8_t bg[0x1000];                 // the background, two 4-bit pixels a byte (pp.c, background_w)
    uint8_t spr[0x280];                 // the DMA's copy: 0-2 scroll, 3 palette bank, then sprites from 4
    uint8_t flip;                       // the AY's port B bit 0
    uint8_t field;                      // the interlace field
} pp_video_t;

// The board's state that isn't in the CPU or the AY
typedef struct {
    uint8_t ram[0x800];                 // 8800-8FFF: low RAM, the DMA source (8C00-8E7F), high RAM
    pp_video_t v;                       // the video state now
    uint8_t prot0, prot1, prot_shift;
    uint8_t dswbit;
    bool nmi_enabled, watchdog_enabled;
    uint8_t watchdog_counter;
    uint32_t frames;                    // VBLANKs since power on
    uint32_t resets;                    // watchdog resets
    // inputs, active high as MAME's ports: P1 (bit 0 right, 1 left, 2 up,
    // 3 down, 4 button), P2 the same, SYSTEM (bit 2 start 1, 3 start 2,
    // 5 coin 2, 6 service, 7 coin 1; bit 4 is the field, added on a read)
    uint8_t in_p1, in_p2, in_system;
    uint8_t dsw0, dsw1;                 // the dip switches (MAME's defaults: pp_power_on sets them)
} pp_board_t;
extern pp_board_t pp;
extern ay8910_t pp_ay;

// MAME's AY stream: the next tick it makes (lib/ay8910's README, "The
// write's tick"). The sound code makes samples up to here and no further.
extern uint64_t pp_ay_made;

// power on and the machine's reset, as MAME's (pp_roms filled first)
void pp_power_on(void);
// the board run until its time reaches `cycles` of the Z80's clock from power on
void pp_run_to_cycles(uint64_t cycles);
uint64_t pp_cycles(void);               // the board's time, in the Z80's cycles, where the scheduler has got to
uint64_t pp_now_cycles(void);           // the same, now (in a timer's callback: the timer's time)

// called at each VBLANK, before the DMA copies the sprites: the picture's
// state is pp.v (the sprites, scroll and bank there are the last copy's).
// The board's user sets it (NULL: none).
extern void (*pp_on_vblank)(void);

// the Mac tests' hooks (NULL on the cart): each AY register write, each
// write to the background, each instruction
extern void (*pp_on_ay_write)(int port, uint8_t data);
extern void (*pp_on_bg_write)(uint16_t addr, uint8_t data);
extern void (*pp_on_prot_write)(uint16_t addr, uint8_t data);
// the machine time of the current access, for the write log (seconds, attoseconds)
void pp_time(uint32_t *seconds, int64_t *attos);
