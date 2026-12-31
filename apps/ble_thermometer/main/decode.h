/* The thermometers' data formats. No IDF in here: tests/decode_test.c runs it on a PC. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
	int centi_c;	/* 0.01 degrees C */
	int centi_rh;	/* 0.01 % relative humidity */
	int mv;		/* battery */
} reading_t;

static inline int le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static inline int be16(const uint8_t *p) { return p[0] << 8 | p[1]; }

/* LYWSD03MMC, original firmware: the notification of characteristic ebe0ccc1-7a0a-4b0c-8a1a-6ff2997da3a6. */
static inline bool decode_notification(const uint8_t *d, size_t n, reading_t *r)
{
	if (n != 5) return false;
	r->centi_c = (int16_t)le16(d);
	r->centi_rh = d[2] * 100;
	r->mv = le16(d + 3);
	return true;
}

/* The same thermometer with community firmware: service data of 0x181A in the advertisement, after the UUID. */
static inline bool decode_custom(const uint8_t *d, size_t n, reading_t *r)
{
	if (n == 15) {		/* pvvx: address, then little endian, hundredths */
		r->centi_c = (int16_t)le16(d + 6);
		r->centi_rh = le16(d + 8);
		r->mv = le16(d + 10);
		return true;
	}
	if (n == 13) {		/* atc1441: address, then big endian, tenths of a degree, whole % */
		r->centi_c = (int16_t)be16(d + 6) * 10;
		r->centi_rh = d[8] * 100;
		r->mv = be16(d + 10);
		return true;
	}
	return false;
}

/* Xiaomi's own service data (0xFE95), after the UUID: frame control, then the product number. */
static inline bool is_lywsd03mmc(const uint8_t *d, size_t n) { return n >= 4 && le16(d + 2) == 0x055B; }
