/* Who made a Bluetooth device and what it is, from its advertisements alone: nothing connects to it.
 * No IDF in here: tests/decode_test.c runs it on a PC. */
#pragma once
#include <stdio.h>
#include <string.h>
#include "decode.h"
#include "id_tables.h"

typedef struct {
	const char *vendor, *kind, *model;	/* NULL: not known */
	uint8_t vendor_rank, kind_rank;		/* a better source replaces a worse one */
	bool xiaomi;				/* Xiaomi or one of its partner brands */
	bool encrypted;				/* its Xiaomi data needs a key */
	const char *mesh;			/* Bluetooth Mesh: its state or part, NULL: none seen */
	uint8_t mesh_rank;
	uint16_t product;			/* Xiaomi's product number, 0: none seen */
	char name[28];
	char data[64];				/* readings it broadcasts in the open */
} ident_t;

enum { BY_PREFIX = 1, BY_MEMBER, BY_COMPANY, BY_XIAOMI };				/* vendor */
enum { BY_APPEARANCE = 1, BY_SERVICE, BY_NAME, BY_MESSAGE, BY_PRODUCT };	/* kind */

#define ID_FIND(table, number) id_find(table, sizeof(table) / sizeof((table)[0]), sizeof((table)[0]), number)
/* Every row starts with its number. */
static inline const void *id_find(const void *table, size_t rows, size_t size, uint32_t number)
{
	size_t lo = 0, hi = rows;
	while (lo < hi) {
		size_t mid = (lo + hi) / 2;
		const void *row = (const char *)table + mid * size;
		uint32_t v = *(const uint32_t *)row;
		if (v == number) return row;
		if (v < number) lo = mid + 1; else hi = mid;
	}
	return NULL;
}

static inline void id_vendor(ident_t *d, int rank, const char *s)
{
	if (s && rank > d->vendor_rank) { d->vendor = s; d->vendor_rank = rank; }
}

static inline void id_kind(ident_t *d, int rank, const char *s)
{
	if (s && rank > d->kind_rank) { d->kind = s; d->kind_rank = rank; }
}

/* Mesh packets are encrypted and name no maker: that comes from Xiaomi's data or the address, if at all. */
static inline void id_mesh(ident_t *d, int rank, const char *s)
{
	if (rank > d->mesh_rank) { d->mesh = s; d->mesh_rank = rank; }
}

/* Only for public addresses: the others are random numbers. a: most significant byte first. */
static inline void identify_address(ident_t *d, const uint8_t a[3])
{
	const id_prefix_t *p = ID_FIND(id_prefixes, (uint32_t)a[0] << 16 | a[1] << 8 | a[2]);
	if (!p) return;
	id_vendor(d, BY_PREFIX, p->name);
	if (p->xiaomi) d->xiaomi = true;
}

static inline void id_xiaomi_data(ident_t *d, const uint8_t *s, size_t n)
{
	d->xiaomi = true;
	id_vendor(d, BY_XIAOMI, "Xiaomi / Mijia");
	if (n < 5) return;
	int control = le16(s);
	size_t i = 5;
	d->product = le16(s + 2);
	if (control & 0x80) id_mesh(d, 1, "mesh device");
	const id_product_t *p = ID_FIND(id_products, d->product);
	if (p) { id_kind(d, BY_PRODUCT, p->name); d->model = p->model; }
	if (control & 0x10) i += 6;					/* its address */
	if (control & 0x20) i += i < n && (s[i] & 0x20) ? 3 : 1;	/* what it can do */
	if (!(control & 0x40)) return;					/* no reading in this one */
	if (control & 0x08) { d->encrypted = true; return; }
	if (i + 3 > n || i + 3 + s[i + 2] > n) return;
	int type = le16(s + i), len = s[i + 2];
	const uint8_t *v = s + i + 3;
	int t = len >= 2 ? (int16_t)le16(v) : 0;
	const char *sign = t < 0 ? "-" : "";
	int a = t < 0 ? -t : t;
	if (type == 0x100D && len == 4) snprintf(d->data, sizeof(d->data), "%s%d.%d C, %d.%d %%", sign, a / 10, a % 10, le16(v + 2) / 10, le16(v + 2) % 10);
	else if (type == 0x1004 && len == 2) snprintf(d->data, sizeof(d->data), "%s%d.%d C", sign, a / 10, a % 10);
	else if (type == 0x1006 && len == 2) snprintf(d->data, sizeof(d->data), "humidity %d.%d %%", le16(v) / 10, le16(v) % 10);
	else if (type == 0x1007 && len == 3) snprintf(d->data, sizeof(d->data), "light %d lux", v[0] | v[1] << 8 | v[2] << 16);
	else if (type == 0x1008 && len == 1) snprintf(d->data, sizeof(d->data), "soil moisture %d %%", v[0]);
	else if (type == 0x1009 && len == 2) snprintf(d->data, sizeof(d->data), "soil conductivity %d uS/cm", le16(v));
	else if (type == 0x100A && len == 1) snprintf(d->data, sizeof(d->data), "battery %d %%", v[0]);
}

static inline void id_service(ident_t *d, int uuid)
{
	static const id_name_t kinds[] = {
		{0x1809, "body thermometer"}, {0x180D, "heart rate sensor"}, {0x1810, "blood pressure meter"},
		{0x1812, "keyboard, mouse or remote"}, {0x1814, "running sensor"}, {0x1816, "cycling speed / cadence sensor"},
		{0x1818, "cycling power meter"}, {0x181A, "environment sensor"}, {0x181B, "body composition scale"},
		{0x181D, "scale"}, {0x1822, "pulse oximeter"}, {0x1826, "fitness machine"}, {0x184E, "LE Audio device"},
		{0xFCD2, "sensor (BTHome)"}, {0xFD5A, "SmartTag tracker"}, {0xFE2C, "earphones or accessory (Fast Pair)"},
		{0xFEAA, "beacon or tracker (Eddystone)"}, {0xFEE0, "band or watch"}, {0xFEED, "Tile tracker"}, {0xFEF3, "Android device"},
	};
	const id_name_t *k = ID_FIND(kinds, uuid);
	if (k) id_kind(d, BY_SERVICE, k->name);
	if (uuid == 0x1827) id_mesh(d, 4, "mesh, not set up yet");
	if (uuid == 0x1828) id_mesh(d, 3, "mesh, set up, takes phone connections");
	if (uuid == 0xFE95 || uuid == 0xFDAB || uuid == 0xFEE0) d->xiaomi = true;
	/* services other makers' devices use as well: they do not tell the maker */
	if (uuid == 0xFCD2 || uuid == 0xFE2C || uuid == 0xFEAA || uuid == 0xFD6F || uuid == 0xFE59) return;
	const id_name_t *m = ID_FIND(id_members, uuid);
	if (m) id_vendor(d, BY_MEMBER, m->name);
}

static inline void id_company(ident_t *d, const uint8_t *s, size_t n)
{
	int company = le16(s);
	int type = n > 2 ? s[2] : -1;
	if (company == 0x004C && type == 0x02 && n > 3 && s[3] == 0x15) {	/* Apple's format, anybody's beacon */
		id_kind(d, BY_MESSAGE, "iBeacon");
		return;
	}
	const id_name_t *c = ID_FIND(id_companies, company);
	if (c) id_vendor(d, BY_COMPANY, c->name);
	if (company == 0x038F || company == 0x0157) d->xiaomi = true;
	if (company == 0x004C) switch (type) {		/* not published by Apple: known from research, so "probably" */
	case 0x06: id_kind(d, BY_MESSAGE, "HomeKit accessory"); break;
	case 0x07: id_kind(d, BY_MESSAGE, "AirPods / Beats"); break;
	case 0x09: id_kind(d, BY_MESSAGE, "AirPlay receiver (TV, speaker, Mac)"); break;
	case 0x0C: case 0x0F: case 0x10: id_kind(d, BY_MESSAGE, "iPhone, iPad, Mac or Watch"); break;
	case 0x12: id_kind(d, BY_MESSAGE, "Find My (AirTag or Apple device)"); break;
	}
	if (company == 0x0006 && type == 0x01) id_kind(d, BY_MESSAGE, "Windows PC");
}

static inline void id_appearance(ident_t *d, int a)
{
	static const id_name_t kinds[] = {
		{1, "phone"}, {2, "computer"}, {3, "watch"}, {4, "clock"}, {5, "display"}, {6, "remote control"}, {8, "tag"},
		{10, "media player"}, {12, "thermometer"}, {13, "heart rate sensor"}, {14, "blood pressure meter"},
		{15, "keyboard, mouse or gamepad"}, {17, "running sensor"}, {18, "cycling sensor"}, {21, "sensor"}, {22, "lamp"},
		{33, "speaker"}, {37, "earphones"}, {49, "pulse oximeter"}, {50, "scale"},
	};
	const id_name_t *k = ID_FIND(kinds, (uint32_t)a >> 6);
	if (k) id_kind(d, BY_APPEARANCE, k->name);
}

static inline void id_by_name(ident_t *d)
{
	static const struct { const char *start, *kind; } names[] = {
		{"LYWSD", "Temperature/Humidity Sensor"}, {"MHO-C", "Temperature/Humidity Sensor"}, {"MIBFS", "body composition scale"},
		{"MIBCS", "body composition scale"}, {"MI_SCALE", "scale"}, {"MI SCALE", "scale"}, {"Mi Smart Band", "band"},
		{"Mi Band", "band"}, {"Xiaomi Smart Band", "band"}, {"Flower care", "plant sensor"}, {"yeelink", "lamp"},
		{"Xiaomi", NULL}, {"Redmi", NULL}, {"Mijia", NULL}, {"MIJIA", NULL}, {"Mi ", NULL}, {"MI ", NULL}, {"lumi.", NULL},
	};
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		if (strncmp(d->name, names[i].start, strlen(names[i].start)) == 0) {
			d->xiaomi = true;
			id_kind(d, BY_NAME, names[i].kind);
			return;
		}
}

/* One advertisement or scan response: a row of (length, type, value). */
static inline void identify(ident_t *d, const uint8_t *p, size_t len)
{
	for (size_t i = 0; i + 1 < len && p[i] && i + 1 + p[i] <= len; i += 1 + p[i]) {
		const uint8_t *v = p + i + 2;
		size_t n = p[i] - 1;
		switch (p[i + 1]) {
		case 0x02: case 0x03:		/* services */
			for (size_t k = 0; k + 2 <= n; k += 2) id_service(d, le16(v + k));
			break;
		case 0x08: case 0x09:		/* name, short or whole */
			if (n == 0 || (p[i + 1] == 0x08 && d->name[0])) break;
			if (n >= sizeof(d->name)) n = sizeof(d->name) - 1;
			for (size_t k = 0; k < n; k++) d->name[k] = v[k] < 0x20 || v[k] == 0x7f ? '?' : (char)v[k];
			d->name[n] = 0;
			id_by_name(d);
			break;
		case 0x16:			/* a service's data */
			if (n < 2) break;
			id_service(d, le16(v));
			if (le16(v) == 0xFE95) id_xiaomi_data(d, v + 2, n - 2);
			break;
		case 0x19:
			if (n == 2) id_appearance(d, le16(v));
			break;
		case 0x29:			/* a mesh being set up */
		case 0x2A:			/* a mesh message, possibly passed on for another device */
			id_mesh(d, 2, "mesh, set up or being set up");
			break;
		case 0x2B:			/* a mesh beacon: 0 not set up, 1 and 2 set up */
			if (n >= 1) id_mesh(d, v[0] == 0 ? 4 : 2, v[0] == 0 ? "mesh, not set up yet" : "mesh, set up or being set up");
			break;
		case 0xFF:
			if (n >= 2) id_company(d, v, n);
			break;
		}
	}
}
