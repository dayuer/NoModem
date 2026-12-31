/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The crystal from a 5G cell: its frames against this board's clock tell it roughly but without doubt, its frequency tells it finely but
 * only modulo a step (the SSS's turn from the PSS's repeats every 7 or 14 kHz), and its block may lie beside the raster. Plain C. */
#ifndef NR_XTAL_H_
#define NR_XTAL_H_

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define NR_XTAL_MAX_PPB 40000	/* a board with 25 ppm was seen; the clock tells the raster point, so 4G's limit is not needed */

/* From the PSS to the SSS, seconds; an offset by their phases repeats every 1 / this. u: subcarriers / 15 kHz. */
static inline float nr_xtal_apart(int u) { return 2192.0f / (15.36e6f * (float)u); }

/* The clock's error (ppb, positive: the board's runs high) from two starts of the same block, cycles; period: the block's, on a true clock. */
static inline int32_t nr_xtal_clock(uint64_t t0, uint64_t t1, uint32_t period)
{
	const int64_t t = (int64_t)(t1 - t0), n = (t + period / 2) / period;
	return n > 0 ? (int32_t)((t - n * period) * 1000000000 / (n * period)) : INT32_MAX;
}

/* hz: a cell's offset, modulo the step, with the correction corr in force. clock: its nr_xtal_clock(). The crystal's error, and in *hz the
 * offset it means; false: the two do not fit each other. */
static inline bool nr_xtal_resolve(int32_t khz, int u, int32_t corr, int32_t clock, float *hz, int32_t *ppb)
{
	const float apart = nr_xtal_apart(u), want = (float)(corr - clock) * (float)khz * 1e-6f;
	const float turns = (want - *hz) * apart, m = roundf(turns);
	if (!(fabsf(turns - m) < 0.25f)) return false;
	*hz += m / apart;
	*ppb = corr - (int32_t)lroundf(*hz * 1e6f / (float)khz);
	return true;
}

#endif
