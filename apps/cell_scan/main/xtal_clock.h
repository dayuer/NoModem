/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The crystal by a cell's clock: its frames against this board's tell the error roughly but without doubt. Its frequency tells it finely, but
 * the cell may belong to the next raster point (100 kHz: 47 ppm at 2140 MHz), and 5G's is known modulo a step only (the SSS's turn from the
 * PSS's repeats every 7 or 14 kHz; the block may lie beside the raster). Plain C. */
#ifndef XTAL_CLOCK_H_
#define XTAL_CLOCK_H_

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#define XTAL_CLOCK_MAX_PPB 40000	/* a board with 25 ppm was seen; the clock tells the raster point, so SCAN_XTAL_MAX_PPB is not needed */

/* From the PSS to the SSS, seconds; an offset by their phases repeats every 1 / this. u: subcarriers / 15 kHz. */
static inline float nr_xtal_apart(int u) { return 2192.0f / (15.36e6f * (float)u); }

/* The clock's error (ppb, positive: the board's runs high) from two starts of the same block, cycles; period: the block's, on a true clock. */
static inline int32_t xtal_clock(uint64_t t0, uint64_t t1, uint32_t period)
{
	const int64_t t = (int64_t)(t1 - t0), n = (t + period / 2) / period;
	return n > 0 ? (int32_t)((t - n * period) * 1000000000 / (n * period)) : INT32_MAX;
}

/* hz: a cell's offset, modulo the step, with the correction corr in force. clock: its xtal_clock(). The crystal's error, and in *hz the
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

/* 4G: a cell found *hz off the raster point *khz with the correction corr in force. By its clock: the point it belongs to, its offset from
 * there and the crystal's error; false: clock and frequency do not fit. */
static inline bool xtal_clock_raster(int32_t corr, int32_t clock, int32_t *khz, float *hz, int32_t *ppb)
{
	const float want = (float)(corr - clock) * (float)*khz * 1e-6f;
	const int32_t by = 100 * (int32_t)lroundf((*hz - want) / 100000.0f), to = *khz + by;
	const float off = *hz - (float)by * 1000.0f;
	const int32_t p = corr - (int32_t)lroundf(off * 1e6f / (float)to);
	if (labs(p - clock) > 8000 || labs(p) > XTAL_CLOCK_MAX_PPB) return false;
	*khz = to, *hz = off, *ppb = p;
	return true;
}

#endif
