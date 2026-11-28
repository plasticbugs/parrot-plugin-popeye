// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppsnd.c -- Popeye's sound (ppsnd.h).
#include "ppsnd.h"

#include <math.h>

#include "arcade/arclist.h"
#include "pp.h"

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define PPSND_HOT __attribute__((section(".time_critical.ppsnd")))
#else
#define PPSND_HOT
#endif

#define G_OA (1.0f / 20000.0f)          // R51
#define G_OB (1.0f / 30000.0f)          // R57
#define G_OC (1.0f / 30000.0f)          // R60
// R61, and the output stage's bias (R62 and R64, 510k each) through C7
#define G_OUT (1.0f / 120000.0f + 1.0f / 255000.0f)
#define C4 0.047e-6f

static uint64_t num, den, rem, made;
static float dt_c, va;

void ppsnd_init(uint64_t n, uint64_t d, double bin_hz) {
    num = n;
    den = d;
    rem = 0;
    made = 0;
    va = 0;
    dt_c = (float)(1.0 / bin_hz / C4);
    // each level's resistance (the lib's resistor output) to the current it puts into the network
    for (int c = 0; c < 3; c++) {
        for (int l = 0; l < 16; l++) pp_ay.vol[c][l] = 5.0f / (2.0f * pp_ay.vol[c][l] + 2000.0f);
        for (int l = 0; l < 32; l++) pp_ay.env[c][l] = 5.0f / (2.0f * pp_ay.env[c][l] + 2000.0f);
    }
}

uint64_t ppsnd_made(void) { return made; }

PPSND_HOT float ppsnd_bin(void) {
    int n = (int)(num / den);
    rem += num % den;
    if (rem >= den) {
        rem -= den;
        n++;
    }
    float s[3] = {0, 0, 0};
    ay8910_run(&pp_ay, n, s);
    made += (uint64_t)n;
    const float inv = 1.0f / (float)n;
    const float ia = s[0] * inv, ib = s[1] * inv, ic = s[2] * inv;
    // B and C's nodes settle at once: each is its current and the output
    // node's voltage through the two conductances
    const float kb = G_OB / (2.5e-4f + 0.1f * ib + G_OB);
    const float kc = G_OC / (2.5e-4f + 0.1f * ic + G_OC);
    const float d = 1.0f / (G_OA + G_OB + G_OC + G_OUT - kb * G_OB - kc * G_OC);
    const float p = (kb * ib + kc * ic) * d;           // the output node, less A's part
    // A's node: its capacitor charged towards where the rest would hold it
    const float g = 2.5e-4f + 0.1f * ia + G_OA - G_OA * G_OA * d;
    const float target = (ia + G_OA * p) / g;
    const float a = g * dt_c;
    va += (target - va) * (1.0f - expf(-a));
    return G_OA * va * d + p;
}

// ---- the cart's samples --------------------------------------------------------------------
// MAME's output for Popeye peaks near 1.0 (and clips there); this many DAC
// levels for 1 volt at the output node puts it where tools/loudness.sh wants
#define LEVELS 1300.0f

static float hp_a, hp_x, hp_y;

void ppsnd_cart_init(void) {
    const double sample_hz = (double)ARC_PCM_N * ARC_CONSOLE_HZ / ARC_PCM_PERIOD_T;
    ppsnd_init((uint64_t)pp_ay.rate * ARC_PCM_PERIOD_T, (uint64_t)ARC_PCM_N * ARC_CONSOLE_HZ * PPSND_OVER,
               sample_hz * PPSND_OVER);
    hp_a = expf(-2.0f * 3.14159265f * 15.0f / (float)sample_hz);   // a pole at 15 Hz
    hp_x = hp_y = 0;
}

PPSND_HOT void ppsnd_cart(int16_t *out, int count) {
    for (int k = 0; k < count; k++) {
        float x = 0;
        for (int b = 0; b < PPSND_OVER; b++) x += ppsnd_bin();
        x *= 1.0f / PPSND_OVER;
        hp_y = hp_a * (hp_y + x - hp_x);
        hp_x = x;
        float v = hp_y * LEVELS * 64.0f;
        if (v > 32767.0f) v = 32767.0f;
        if (v < -32767.0f) v = -32767.0f;
        out[k] = (int16_t)lrintf(v);
    }
}
