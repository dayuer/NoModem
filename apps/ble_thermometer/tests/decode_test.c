/* cc -Wall -Wextra -I../main decode_test.c -o /tmp/decode_test && /tmp/decode_test */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "decode.h"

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
	assert(is_lywsd03mmc((const uint8_t[]){0x30, 0x58, 0x5B, 0x05, 1}, 5));
	assert(!is_lywsd03mmc((const uint8_t[]){0x30, 0x58, 0x5B}, 3));
	puts("decode: ok");
}
