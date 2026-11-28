// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// pproms.c -- the popeye set's files (pproms.h).
#include "pproms.h"

#include <string.h>

#include "pp.h"

arc_rom_t pp_rom_list[PP_ROMS_N] = {
    // group 0
    {"tpp2-c.7a", 0x2000, 0x9af7c821, 0},
    {"tpp2-c.7b", 0x2000, 0xc3704958, 0},
    {"tpp2-c.7c", 0x2000, 0x5882ebf9, 0},
    {"tpp2-c.7e", 0x2000, 0xef8649ca, 0},
    {"tpp2-v.5n", 0x1000, 0xcca61ddd, 0},
    {"tpp2-c.4a", 0x0020, 0x375e1602, 0},
    {"tpp2-c.3a", 0x0020, 0xe950bea1, 0},
    {"tpp2-c.5b", 0x0100, 0xc5826883, 0},
    {"tpp2-c.5a", 0x0100, 0xc576afba, 0},
    // group 1: gfx2
    {"tpp2-v.1e", 0x2000, 0x0f2cd853, 0},
    {"tpp2-v.1f", 0x2000, 0x888f3474, 0},
    {"tpp2-v.1j", 0x2000, 0x7e864668, 0},
    {"tpp2-v.1k", 0x2000, 0x49e1d170, 0},
};

static uint8_t *raw;                    // the group's files, one after another, as listed

size_t pp_roms_place(uint8_t *scratch, int group) {
    raw = scratch;
    const int i0 = group ? PP_GROUP0_N : 0, i1 = group ? PP_ROMS_N : PP_GROUP0_N;
    size_t at = 0;
    for (int i = i0; i < i1; i++) {
        pp_rom_list[i].to = scratch + at;
        at += pp_rom_list[i].size;
    }
    return at;
}

void pp_roms_finish(int group) {
    if (group) {
        pp_roms.sprites = raw;
        return;
    }
    pp_decrypt(raw);
    const uint8_t *text = raw + 0x8000, *proms = text + 0x1000, *lo = proms + 0x40, *hi = lo + 0x100;
    // ROM_LOAD of the first half, then ROM_CONTINUE over it: the second half
    memcpy(pp_roms.chars, text + 0x800, 0x800);
    memcpy(pp_roms.proms, proms, 0x40);
    // ROM_LOAD_NIB_LOW and ROM_LOAD_NIB_HIGH into one region
    for (int i = 0; i < 0x100; i++) pp_roms.sprpal[i] = (uint8_t)(((hi[i] & 15) << 4) | (lo[i] & 15));
}
