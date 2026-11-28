// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// pproms.h -- the files of MAME's "popeye" set the plugin needs, by size
// and CRC-32 (MAME 0.288's ROM_START( popeye )), for lib/arcade's
// arcroms.h, and their bytes put where pp.h's board wants them. The video
// timing PROM (tpp2-v.7j) isn't used, so it isn't asked for.
//
// RAM is short on the cart, so the files are read in two groups, each into
// a scratch buffer (the picture's, before its first picture) with room
// after it for the zip's pieces:
//   group 0  the program as it's on the chips, the text ROM, the PROMs
//            (37,376 bytes): pp_roms_finish(0) decrypts the program into
//            pp_roms and keeps the rest
//   group 1  the sprite ROMs (32,768 bytes): pp_roms.sprites points at
//            them until the scratch is used again
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "arcade/arcroms.h"

#define PP_ROMS_N 13
#define PP_GROUP0_N 9                   // pp_rom_list[0-8]; group 1 is [9-12]
extern arc_rom_t pp_rom_list[PP_ROMS_N];
// where group g's files go: scratch on (its 'to's set); returns the bytes they take
size_t pp_roms_place(uint8_t *scratch, int group);
// after group g's files are found
void pp_roms_finish(int group);
