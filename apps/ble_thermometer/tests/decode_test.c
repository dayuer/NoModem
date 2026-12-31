/* cc -Wall -Wextra -I../main decode_test.c -o /tmp/decode_test && /tmp/decode_test */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "decode.h"
#include "identify.h"

#define AD(d, ...) identify(d, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))
#define SORTED(t) for (size_t i = 1; i < sizeof(t) / sizeof((t)[0]); i++) assert((t)[i - 1].id < (t)[i].id)

int main(void)
{
	reading_t r;
	/* 26.20 C, 59 %, 3.000 V */
	assert(decode_notification((const uint8_t[]){0x3C, 0x0A, 59, 0xB8, 0x0B}, 5, &r));
	assert(r.centi_c == 2620 && r.centi_rh == 5900 && r.mv == 3000);
	/* below zero: -5.25 C */
	assert(decode_notification((const uint8_t[]){0xF3, 0xFD, 40, 0xB8, 0x0B}, 5, &r) && r.centi_c == -525);
	assert(!decode_notification((const uint8_t[]){1, 2, 3, 4}, 4, &r));
	/* pvvx: -5.25 C, 45.67 %, 2.950 V */
	assert(decode_custom((const uint8_t[]){1, 2, 3, 4, 5, 6, 0xF3, 0xFD, 0xD7, 0x11, 0x86, 0x0B, 90, 1, 0}, 15, &r));
	assert(r.centi_c == -525 && r.centi_rh == 4567 && r.mv == 2950);
	/* atc1441: -5.2 C, 45 %, 2.950 V */
	assert(decode_custom((const uint8_t[]){1, 2, 3, 4, 5, 6, 0xFF, 0xCC, 45, 90, 0x0B, 0x86, 1}, 13, &r));
	assert(r.centi_c == -520 && r.centi_rh == 4500 && r.mv == 2950);
	assert(!decode_custom((const uint8_t[]){0}, 1, &r));

	SORTED(id_companies);
	SORTED(id_members);
	SORTED(id_products);
	SORTED(id_prefixes);
	ident_t d = {0};
	/* flags, then Xiaomi: LYWSD03MMC with its address and an encrypted reading */
	AD(&d, 2, 0x01, 6, 17, 0x16, 0x95, 0xFE, 0x58, 0x58, 0x5B, 0x05, 1, 6, 5, 4, 3, 2, 1, 9, 9, 9);
	assert(d.xiaomi && d.encrypted && d.product == 0x055B && !strcmp(d.model, "LYWSD03MMC") && !d.data[0]);
	/* the round thermometer in the open: 26.2 C, 59.0 % */
	d = (ident_t){0};
	AD(&d, 21, 0x16, 0x95, 0xFE, 0x50, 0x20, 0xAA, 0x01, 1, 6, 5, 4, 3, 2, 1, 0x0D, 0x10, 4, 0x06, 0x01, 0x4E, 0x02);
	assert(!strcmp(d.data, "26.2 C, 59.0 %") && !d.encrypted);
	/* the same, cut short, and a length that runs over the end */
	d = (ident_t){0};
	AD(&d, 18, 0x16, 0x95, 0xFE, 0x50, 0x20, 0xAA, 0x01, 1, 6, 5, 4, 3, 2, 1, 0x0D, 0x10, 4, 0x06);
	assert(d.xiaomi && !d.data[0]);
	d = (ident_t){0};
	AD(&d, 30, 0x16, 0x95, 0xFE);
	assert(!d.xiaomi);
	/* a camera maker's prefix from Xiaomi's family; Telink's says nothing about Xiaomi */
	identify_address(&d, (const uint8_t[]){0x94, 0xF8, 0x27});
	assert(d.xiaomi && strstr(d.vendor, "Imilab"));
	d = (ident_t){0};
	identify_address(&d, (const uint8_t[]){0xA4, 0xC1, 0x38});
	assert(!d.xiaomi && strstr(d.vendor, "Telink"));
	/* Apple; somebody's iBeacon; a mouse by its service; a name */
	d = (ident_t){0};
	AD(&d, 6, 0xFF, 0x4C, 0x00, 0x10, 1, 0);
	assert(strstr(d.vendor, "Apple") && strstr(d.kind, "iPhone") && !d.xiaomi);
	d = (ident_t){0};
	AD(&d, 5, 0xFF, 0x4C, 0x00, 0x02, 0x15);
	assert(!d.vendor && !strcmp(d.kind, "iBeacon"));
	d = (ident_t){0};
	AD(&d, 3, 0x03, 0x12, 0x18, 9, 0x09, 'M', 'I', 'B', 'F', 'S', 'x', 'y', 'z');
	assert(d.xiaomi && !strcmp(d.kind, "body composition scale") && !strcmp(d.name, "MIBFSxyz"));
	/* mesh: a message, a beacon of a new device, the two services, and Xiaomi's own flag */
	d = (ident_t){0};
	AD(&d, 4, 0x2A, 1, 2, 3);
	assert(strstr(d.mesh, "set up or") && !d.xiaomi && !d.vendor);
	AD(&d, 3, 0x03, 0x28, 0x18, 4, 0x16, 0x28, 0x18, 0);
	assert(strstr(d.mesh, "phone connections"));
	d = (ident_t){0};
	AD(&d, 20, 0x2B, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0, 0);
	assert(strstr(d.mesh, "not set up yet"));
	d = (ident_t){0};
	AD(&d, 1, 0x2B);
	assert(!d.mesh);
	AD(&d, 8, 0x16, 0x95, 0xFE, 0x80, 0x50, 0x34, 0x12, 1);
	assert(d.xiaomi && d.product == 0x1234 && !strcmp(d.mesh, "mesh device"));
	puts("decode: ok");
}
