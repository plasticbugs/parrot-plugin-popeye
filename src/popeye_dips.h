// popeye_dips.h -- made by tools/mkdips.py from MAME 0.288's popeye (Popeye (revision D)); don't edit.
// Its ports: 0 DSW1, 1 DSW0.
// Command: tools/mkdips.py popeye --title POPEYE -o src/popeye_dips.h
#pragma once
#include "dips/dips.h"

static const dips_switch_t popeye_dips_sw[] = {
    {"LIVES", 0, 0x03, 0, 4},   // DSW1 Lives
    {"DIFFICULTY", 0, 0x0c, 4, 4},   // DSW1 Difficulty
    {"BONUS LIFE", 0, 0x30, 8, 4},   // DSW1 Bonus Life
    {"DEMO SOUNDS", 0, 0x40, 12, 2},   // DSW1 Demo Sounds
    {"COINAGE", 1, 0x0f, 14, 9},   // DSW0 Coinage
};

static const dips_option_t popeye_dips_opt[] = {
    {0x03, DIPS_ALWAYS, 0, 0, "1"},
    {0x02, DIPS_ALWAYS, 0, 0, "2"},
    {0x01, DIPS_ALWAYS, 0, 0, "3"},
    {0x00, DIPS_ALWAYS, 0, 0, "4"},
    {0x0c, DIPS_ALWAYS, 0, 0, "EASY"},
    {0x08, DIPS_ALWAYS, 0, 0, "MEDIUM"},
    {0x04, DIPS_ALWAYS, 0, 0, "HARD"},
    {0x00, DIPS_ALWAYS, 0, 0, "HARDEST"},
    {0x30, DIPS_ALWAYS, 0, 0, "40000"},
    {0x20, DIPS_ALWAYS, 0, 0, "60000"},
    {0x10, DIPS_ALWAYS, 0, 0, "80000"},
    {0x00, DIPS_ALWAYS, 0, 0, "NONE"},
    {0x40, DIPS_ALWAYS, 0, 0, "OFF"},
    {0x00, DIPS_ALWAYS, 0, 0, "ON"},
    {0x08, DIPS_ALWAYS, 0, 0, "6 COINS/1 CREDIT"},
    {0x05, DIPS_ALWAYS, 0, 0, "5 COINS/1 CREDIT"},
    {0x09, DIPS_ALWAYS, 0, 0, "4 COINS/1 CREDIT"},
    {0x0a, DIPS_ALWAYS, 0, 0, "3 COINS/1 CREDIT"},
    {0x0d, DIPS_ALWAYS, 0, 0, "2 COINS/1 CREDIT"},
    {0x0f, DIPS_ALWAYS, 0, 0, "1 COIN/1 CREDIT"},
    {0x0e, DIPS_ALWAYS, 0, 0, "1 COIN/2 CREDITS"},
    {0x03, DIPS_ALWAYS, 0, 0, "1 COIN/3 CREDITS"},
    {0x00, DIPS_ALWAYS, 0, 0, "FREE PLAY"},
};

static const dips_game_t popeye_dips = {
    "POPEYE", "popeye", 2, 5, 0,
    {0x3d, 0x4f},
    {0x7f, 0x0f},
    popeye_dips_sw, popeye_dips_opt,
};
