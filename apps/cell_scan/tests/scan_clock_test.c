/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The 4G scan and its crystal (scan.c, pss.c, sss.c as on the chip) on made-up FDD cells, as a board whose clock and LO are off by the same
 * amount records them. Only PSS and SSS are made; the MIB's decoder is a stand-in that always reads 5 MHz, so SIB1 is left out. */
#include <stdint.h>
#include <stdio.h>

void sdr_sleep_ms(uint32_t ms);
void sdr_sleep_us(uint32_t us);
int sdr_console_getc(void);
#include "../main/scan.c"

static struct { int32_t khz; int pci; float amp; } air[3];
static int cells_n, board_ppb;
static uint64_t now = 240000000;
static int32_t corr, lo_khz;
static uint32_t words[ESP_SDR_SAMPLES_MAX], seed = 5;
int32_t esp_sdr_fofs_khz;

uint64_t sdr_cycles64(void) { return now; }
int64_t esp_timer_get_time(void) { return (int64_t)(now / 240); }
void sdr_sleep_us(uint32_t us) { now += 240ULL * us; }
void sdr_sleep_ms(uint32_t ms) { now += 240000ULL * ms + (seed = seed * 1664525U + 1013904223U) % 1200000U; }	/* never in step with the cell */
int sdr_console_getc(void) { return -1; }
int32_t esp_sdr_get_freq_corr_ppb(void) { return corr; }
int esp_sdr_set_freq_corr_ppb(int32_t p) { return corr = p, 0; }
int esp_sdr_set_freq(uint32_t mhz) { return lo_khz = (int32_t)mhz * 1000 + esp_sdr_fofs_khz, 0; }
int esp_sdr_rx_capture_at(enum esp_sdr_rate rate, size_t n, struct esp_sdr_rx_burst *b, uint64_t at, uint32_t wait, uint64_t *t0)
{
	const double e = board_ppb * 1e-9, fs = rate == ESP_SDR_RATE_40MSPS ? 40e6 : 16e6;
	(void)wait;
	bool any = false;
	for (int i = 0; i < cells_n; i++) {
		const double hz = air[i].khz * 1e3 - lo_khz * 1e3 * (1 + e - corr * 1e-9);
		if (fabs(hz) > 1e6 || any) continue;
		/* The next PSS (its useful part) after the capture's start, on the cell's clock; samples come at fs. */
		const double t = (double)at / (240e6 * (1 + e)), half = floor((t - 0.0004333) / 0.005) + 1, in = half * 0.005 + 0.0004333 - t;
		const int pos = (int)lround(in * 16e6);
		if (pos < 2300 || pos > (int)n - 1080) continue;
		if (fs > 20e6) {	/* the look at 40 MS/s: the PSS alone counts, from the same samples drawn out */
			static uint32_t w[ESP_SDR_SAMPLES_MAX];
			cs_synth_words(w, (int)n, pos, air[i].pci, (int64_t)half % 2 ? 5 : 0, (float)hz, air[i].amp, 40, &seed);
			for (size_t k = 0; k < n; k++) words[k] = w[k * 2 / 5];
		} else cs_synth_words(words, (int)n, pos, air[i].pci, (int64_t)half % 2 ? 5 : 0, (float)hz, air[i].amp, 40, &seed);
		any = true;
	}
	if (!any) cs_synth_words(words, (int)n, 0, 0, 0, 0, 0, 40, &seed);
	*b = (struct esp_sdr_rx_burst){.words = words, .count = n};
	if (t0) *t0 = at;
	now = at + (uint64_t)((double)n * 240e6 / fs);
	return 0;
}

/* The decoders' stand-ins. */
int esp_sdr_dl_sync(const uint32_t *w, int n, int *s, int *sf, float *c, int *q) { (void)w, (void)n, (void)s, (void)sf, (void)c, (void)q; return -1; }
int esp_sdr_dl_refine_cp_status(const uint32_t *w, int n, int start, int r, bool x, bool *y) { (void)w, (void)n, (void)r, (void)x, (void)y; return start; }
int esp_sdr_mib_decode(const uint32_t *w, int n, int s, struct esp_sdr_mib *m) { (void)w, (void)n, (void)s; m->nprb = 25, m->ports = 4, m->sfn = 0; return 1; }
void esp_sdr_dl_set_cfo(float f) { (void)f; }
float esp_sdr_dl_get_cfo(void) { return 0; }
void esp_sdr_dl_set_pci(int p) { (void)p; }
void esp_sdr_dl_set_ports(int p) { (void)p; }

static int bad;

/* want: 0: the PSS alone gives it, -1: nothing is to be learned. */
static void one(const char *what, int32_t lo, int32_t hi, int ppb, int start, bool known)
{
	static struct cell c[SCAN_CELLS_MAX];
	const int32_t r[1][2] = {{lo, hi}};
	board_ppb = ppb, corr = start;
	const int n = scan_run(r, 1, 100, known ? 3 : CS_SHIFTS_WIDE, c, SCAN_CELLS_MAX);
	int32_t got = 0;
	int which;
	const int rc = scan_xtal_measure(c, n, &got, &which);
	bool good = n == cells_n && rc == 0 && labs(got - ppb) < 1000;
	for (int i = 0; i < n && (!known || labs(start - ppb) < 5000); i++) good &= i < cells_n && c[i].khz == air[i].khz && c[i].pci == air[i].pci;
	bad += !good;
	printf("%s %s: %+d ppb, from %+d: %+d;", good ? "ok " : "BAD", what, ppb, start, (int)got);
	for (int i = 0; i < n; i++) printf(" %d (PCI %d, %+.0f Hz)", (int)c[i].khz, c[i].pci, (double)c[i].cfo_hz);
	printf("\n\n");
}

int main(void)
{
	scan_clock = true;
	(void)scan_init(NULL);	/* no second core here */
	if (!scan_work[0] || !scan_work[1]) return 2;
	/* The readings of a board at 2142.4 and 2159.9 MHz with no correction, its clock at 25.3 ppm. */
	const struct { int32_t khz; float hz; } seen[] = {{2142400, 45453}, {2159900, 44855}};
	for (int i = 0; i < 2; i++) {
		int32_t khz = seen[i].khz, ppb = 0;
		float hz = seen[i].hz;
		const bool good = xtal_clock_raster(0, 25300, &khz, &hz, &ppb) && khz == seen[i].khz + 100 && labs(ppb - 25300) < 500;
		bad += !good, printf("%s reading %d: %d kHz, %d ppb\n", good ? "ok " : "BAD", i, (int)khz, (int)ppb);
	}
	air[0].khz = 2142500, air[0].pci = 388, air[0].amp = 150, cells_n = 1;
	static const int ppbs[] = {-38000, -25300, -10000, 0, 10000, 22000, 25300, 38000};
	for (size_t i = 0; i < sizeof(ppbs) / sizeof(ppbs[0]); i++) one("one cell", 2142000, 2143000, ppbs[i], 0, false);
	one("known", 2142000, 2143000, 25300, 25000, true);
	one("a wrong value stored", 2142000, 2143000, 25300, -21300, true);
	air[1].khz = 2144000, air[1].pci = 91, air[1].amp = 80, cells_n = 2;
	one("two cells", 2142000, 2144500, 25300, 0, false);
	one("two cells", 2142000, 2144500, -25300, 0, false);
	printf("scan_clock: %d wrong\n", bad);
	return bad != 0;
}
