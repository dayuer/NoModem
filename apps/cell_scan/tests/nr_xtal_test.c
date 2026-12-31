/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The 5G scan and its crystal (nr_scan.c, nr.c, pss.c as on the chip) on a made-up cell: PSS and SSS of one block every 20 ms, as a board
 * whose clock and LO are off by the same amount records them. No PBCH, so no MIB: the SSS alone tells the cell. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../main/nr_scan.c"

static struct { double hz; int u, pci, ppb; double noise; } cell;
static uint64_t now = 240000000;
static int32_t corr, lo_khz;
static uint32_t words[ESP_SDR_SAMPLES_MAX], seed = 5;
float *scan_work[2];

uint64_t sdr_cycles64(void) { return now; }
int64_t esp_timer_get_time(void) { return (int64_t)(now / 240); }
int32_t esp_sdr_get_freq_corr_ppb(void) { return corr; }
int esp_sdr_set_freq_corr_ppb(int32_t p) { return corr = p, 0; }
int32_t esp_sdr_get_lo_residual_hz(void) { return 0; }
int scan_tune(int32_t khz) { return lo_khz = khz, now += 480000, 0; }

int scan_capture(enum esp_sdr_rate rate, uint64_t at, uint32_t period_ms, int32_t ppb, struct esp_sdr_rx_burst *b, uint64_t *t0)
{
	const uint64_t period = (uint64_t)((int64_t)(period_ms * cyc_ms) * (1000000000 + ppb) / 1000000000);
	const double e = cell.ppb * 1e-9, lo = lo_khz * 1e3 * (1 + e - corr * 1e-9), scs = 15e3 * cell.u, pi2 = 6.283185307179586;
	(void)rate;
	while (at < now + 2U * cyc_ms) at += period;
	int8_t x0[127], x1[127];
	nr_mseq(x0, 4, 1), nr_mseq(x1, 1, 1);
	const int nid2 = cell.pci % 3, m0 = 15 * (cell.pci / 336) + 5 * nid2, m1 = cell.pci / 3 % 112;
	for (int k = 0; k < ESP_SDR_SAMPLES_MAX; k++) {
		const double t = (double)(at + 15U * (uint64_t)k) / (240e6 * (1 + e));	/* the cell's time */
		double re = cell.noise * cs_gauss(&seed), im = cell.noise * cs_gauss(&seed);
		for (int s = 0; s < 2 && fabs(cell.hz - lo) < 20e6; s++) {	/* the front end's filter */
			const double in = fmod(t, 0.02) - 0.004 - s * 2192 / (15.36e6 * cell.u);
			if (in < -144 / (30.72e6 * cell.u) || in >= 1 / scs) continue;
			for (int n = 0; n < 127; n++) {
				const double v = s ? x0[(n + m0) % 127] * x1[(n + m1) % 127] : nr_pss_value(nid2, n);
				const double a = pi2 * (fmod((cell.hz + (n - 64) * scs) * in, 1) - fmod(lo * t, 1));
				re += 3 * v * cos(a), im += 3 * v * sin(a);
			}
		}
		words[k] = ((uint32_t)lround(re) & 1023U) << 10 | ((uint32_t)lround(im) & 1023U);
	}
	*b = (struct esp_sdr_rx_burst){.words = words, .count = ESP_SDR_SAMPLES_MAX};
	*t0 = at, now = at + 15U * ESP_SDR_SAMPLES_MAX;
	return 0;
}

static int bad;

/* raster: where the cell's SSB belongs, kHz; beside: how far off it is, Hz. */
static void one(int32_t raster, int beside, int u, int pci, int ppb, int start, bool known, int band, double noise)
{
	cell.hz = raster * 1e3 + beside, cell.u = u, cell.pci = pci, cell.ppb = ppb, cell.noise = noise, corr = start;
	int32_t got = 0;
	const int rc = nr_scan_xtal(band, band ? 0 : raster, known, &got);
	const bool good = !rc && abs(got - ppb) < 300 && corr == got && g_n == 1 && g_found[0].c.pci == pci && g_found[0].khz == raster &&
			  fabsf(g_found[0].pss_hz - (float)beside) < 1500;
	bad += !good;
	printf("%s %d kHz %+d Hz, %d kHz tones, PCI %d, %+d ppb from %+d: %+d\n\n", good ? "ok " : "BAD", (int)raster, beside, 15 * u, pci, ppb, start, (int)got);
}

int main(void)
{
	static float mem[CS_PSS_FLOATS + 4096] __attribute__((aligned(16))), p[CS_PSS_REFS] __attribute__((aligned(16)));
	scan_work[0] = mem, scan_work[1] = mem + CS_PSS_FLOATS;
	pss_init((int16_t *)p, mem);
	/* A board's readings, some at the raster point 100 kHz beside the cell's: its clock said 25.1 ppm, and all of them fit that. */
	const struct { int32_t khz, corr; float hz; } seen[] = {{2360550, 0, -58515}, {2360450, -17000, -1104}, {2334150, 0, 40139}, {2334150, -20000, -7633}};
	for (int i = 0; i < 4; i++) {
		float hz = seen[i].hz;
		int32_t ppb = 0;
		const bool good = nr_xtal_resolve(seen[i].khz, 2, seen[i].corr, 25100, &hz, &ppb) && labs(ppb - 25100) < 700;
		bad += !good;
		printf("%s reading %d: %d\n", good ? "ok " : "BAD", i, (int)ppb);
	}
	for (int i = 0; i < 6; i++) {	/* one raster point, any crystal */
		static const int ppbs[6] = {-24000, -17000, -9000, 0, 12000, 23000};
		one(2360450, 0, 2, 1, ppbs[i], 0, false, 0, 4);
		one(2139850, 0, 1, 500 + i, ppbs[i], 0, false, 0, 4);
	}
	one(2360550, 0, 2, 1, 25200, 0, false, 40, 4);	/* the board above */
	one(2360550, 0, 2, 1, 31000, 0, false, 0, 4);
	one(2360450, 10000, 2, 1, -22500, 0, false, 0, 4);	/* beside the raster */
	one(2360450, -15000, 2, 1, -22500, -17000, true, 0, 4);
	one(2360450, 0, 2, 542, -20000, -17000, true, 0, 20);	/* weak */
	one(2360450, 0, 2, 1, -17000, 0, false, 40, 4);	/* a band: seen at 2360.55 first */
	printf("nr_xtal: %d wrong\n", bad);
	return bad != 0;
}
