// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 Parrot Cart
//
// ppsnd.h -- Popeye's sound: the AY's three outputs through the board's
// resistor network (MAME 0.288's nl_popeye.cpp), made a bin at a time, and
// the cart's samples from the bins.
//
// Each AY output is a resistance R from 5 V into 2k to ground and 2k on to
// the output's node; seen from that node it is a current I = 5 / (2R + 2k)
// in parallel with a conductance (1 + 400 I) / 4000, both straight lines
// in I, so a bin's mean of I gives the network exactly what the ticks
// would. Output A's node has 47 nF on it (a low-pass near 1 kHz); B's and
// C's have 330 pF, too small to hear. The three meet through 20k, 30k and
// 30k at the output node (120k to ground, and the AC load of the output
// stage), whose voltage is what MAME's stream takes, less its resting level.
#pragma once
#include <stdint.h>

// after pp_power_on: bins of num/den AY ticks each (ticks a second over bins a second)
void ppsnd_init(uint64_t num, uint64_t den, double bin_hz);
// the next bin: the output node's voltage, its mean over the bin
float ppsnd_bin(void);
// the AY ticks made so far
uint64_t ppsnd_made(void);

// ---- the cart's samples --------------------------------------------------------------------
#define PPSND_OVER 2                    // bins a sample
// for ARC_PCM_N samples a list of ARC_PCM_PERIOD_T console cycles
void ppsnd_cart_init(void);
// n samples, 64 to a DAC level (arc_dac_samples), the resting level taken off
void ppsnd_cart(int16_t *out, int n);
