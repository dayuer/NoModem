/* ble_thermometer: lists the Bluetooth devices around with their maker and kind (identify.h), Xiaomi's apart, and reads
 * Xiaomi LYWSD03MMC thermometers: temperature, humidity and battery. It connects to those thermometers only.
 * Original firmware: its advertisements are encrypted, so the board connects and waits for one notification (no key, no
 * pairing). Community firmware (pvvx, atc1441): read straight from the advertisement. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "decode.h"
#include "identify.h"

enum { SCAN_MS = 20000, CONNECT_MS = 10000, READ_MS = 30000, READ_EVERY_S = 180, MAX_SEEN = 128,
	MIN_DBM = -88 /* weaker thermometers are not connected to: at -95 dBm no reading came through */ };

typedef struct {
	ble_addr_t addr;
	ident_t id;
	int8_t rssi;
	bool thermometer;	/* original firmware: connect to read it */
	uint16_t shown;		/* what the list said about it, see known() */
	uint8_t raw[31], raw_len;	/* its longest advertisement: listed when a Xiaomi device does not say what it is */
	bool read;		/* already read from this scan's advertisements */
	bool here;		/* heard in this scan */
} device_t;

/* The Bluetooth host's task fills these during a scan or a connection; the main task reads them after `done`. */
static device_t seen[MAX_SEEN];
static int n_seen;
static SemaphoreHandle_t ready, done;
static uint8_t own_addr_type;
static device_t *target;
static uint16_t conn = BLE_HS_CONN_HANDLE_NONE, value_handle, cccd_handle;
static bool got;

/* ebe0ccc1-7a0a-4b0c-8a1a-6ff2997da3a6 */
static const ble_uuid128_t reading_uuid = BLE_UUID128_INIT(0xa6, 0xa3, 0x7d, 0x99, 0xf2, 0x6f, 0x1a, 0x8a,
	0x0c, 0x4b, 0x0a, 0x7a, 0xc1, 0xcc, 0xe0, 0xeb);

static const char *addr_str(const ble_addr_t *a)
{
	static char s[2][18];
	static int i;
	i ^= 1;
	snprintf(s[i], sizeof(s[i]), "%02X:%02X:%02X:%02X:%02X:%02X", a->val[5], a->val[4], a->val[3], a->val[2], a->val[1], a->val[0]);
	return s[i];
}

static void print_reading(const device_t *d, const reading_t *r)
{
	printf("[%6lld s] %s  %s%d.%02d C  %d.%02d %%  battery %d.%03d V  signal %d dBm\n", esp_timer_get_time() / 1000000,
		addr_str(&d->addr), r->centi_c < 0 ? "-" : "", abs(r->centi_c) / 100, abs(r->centi_c) % 100,
		r->centi_rh / 100, r->centi_rh % 100, r->mv / 1000, r->mv % 1000, d->rssi);
}

/* ---- scan ---- */

static device_t *device(const ble_addr_t *a)
{
	for (int i = 0; i < n_seen; i++)
		if (ble_addr_cmp(&seen[i].addr, a) == 0) return &seen[i];
	device_t *d = NULL;
	if (n_seen < MAX_SEEN) d = &seen[n_seen++];
	else	/* full: phones change their address all the time, so reuse one that is gone */
		for (int i = 0; i < MAX_SEEN && !d; i++)
			if (!seen[i].here && !seen[i].id.xiaomi) d = &seen[i];
	if (d) {
		memset(d, 0, sizeof(*d));
		d->addr = *a;
		if (a->type == BLE_ADDR_PUBLIC) identify_address(&d->id, (const uint8_t[]){a->val[5], a->val[4], a->val[3]});
	}
	return d;
}

static void on_advertisement(const struct ble_gap_disc_desc *a)
{
	struct ble_hs_adv_fields f;
	device_t *d = device(&a->addr);
	if (!d) return;
	d->here = true;
	d->rssi = a->rssi;
	identify(&d->id, a->data, a->length_data);
	if (a->length_data > d->raw_len && a->length_data <= sizeof(d->raw)) {
		memcpy(d->raw, a->data, a->length_data);
		d->raw_len = a->length_data;
	}
	if (d->id.product == 0x055B || strcmp(d->id.name, "LYWSD03MMC") == 0) d->thermometer = true;
	if (ble_hs_adv_parse_fields(&f, a->data, a->length_data) != 0) return;
	if (f.svc_data_uuid16_len >= 2) {
		const uint8_t *s = f.svc_data_uuid16 + 2;
		size_t n = f.svc_data_uuid16_len - 2;
		int uuid = le16(f.svc_data_uuid16);
		reading_t r;
		if (uuid == 0x181A && !d->read && decode_custom(s, n, &r)) {
			d->read = true;
			print_reading(d, &r);
		}
	}
}

static int on_scan(struct ble_gap_event *e, void *arg)
{
	(void)arg;
	if (e->type == BLE_GAP_EVENT_DISC) on_advertisement(&e->disc);
	else if (e->type == BLE_GAP_EVENT_DISC_COMPLETE) xSemaphoreGive(done);
	return 0;
}

static bool scan(void)
{
	/* active: some devices give their name only when asked */
	const struct ble_gap_disc_params p = {.itvl = 160, .window = 160 /* 100 ms of 100 ms: listen all the time */, .passive = 0, .filter_duplicates = 0};
	for (int i = 0; i < n_seen; i++) seen[i].here = seen[i].read = false;
	xSemaphoreTake(done, 0);
	int rc = ble_gap_disc(own_addr_type, SCAN_MS, &p, on_scan, NULL);
	if (rc != 0) {
		printf("scan did not start (error %d)\n", rc);
		return false;
	}
	xSemaphoreTake(done, portMAX_DELAY);
	return true;
}

/* ---- one reading over a connection: find the characteristic, switch its notifications on, take the first ---- */

static void give_up(const char *what, int status)
{
	if (status == BLE_HS_ENOTCONN) return;	/* the link ended meanwhile: said elsewhere */
	printf("%s: %s (error %d)\n", addr_str(&target->addr), what, status);
	ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
}

static int on_subscribed(uint16_t c, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg)
{
	(void)c; (void)attr; (void)arg;
	if (err->status != 0) give_up("does not send its readings", err->status);
	return 0;
}

static int on_descriptor(uint16_t c, const struct ble_gatt_error *err, uint16_t chr, const struct ble_gatt_dsc *dsc, void *arg)
{
	(void)chr; (void)arg;
	if (err->status == 0) {		/* the first one after the value is ours; later ones belong to the next characteristic */
		if (!cccd_handle && ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) cccd_handle = dsc->handle;
		return 0;
	}
	if (err->status != BLE_HS_EDONE || !cccd_handle) {
		give_up("no switch for its readings", err->status);
		return 0;
	}
	static const uint8_t on[2] = {1, 0};
	int rc = ble_gattc_write_flat(c, cccd_handle, on, sizeof(on), on_subscribed, NULL);
	if (rc != 0) give_up("write failed", rc);
	return 0;
}

static int on_characteristic(uint16_t c, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr, void *arg)
{
	(void)arg;
	if (err->status == 0) {
		value_handle = chr->val_handle;
		return 0;
	}
	if (err->status != BLE_HS_EDONE || !value_handle) {
		give_up("no temperature characteristic", err->status);
		return 0;
	}
	int rc = ble_gattc_disc_all_dscs(c, value_handle, value_handle + 4, on_descriptor, NULL);
	if (rc != 0) give_up("search failed", rc);
	return 0;
}

static int on_connection(struct ble_gap_event *e, void *arg)
{
	(void)arg;
	switch (e->type) {
	case BLE_GAP_EVENT_CONNECT:
		if (e->connect.status != 0) {
			printf("%s: no connection (error %d)\n", addr_str(&target->addr), e->connect.status);
			xSemaphoreGive(done);
			break;
		}
		conn = e->connect.conn_handle;
		int rc = ble_gattc_disc_chrs_by_uuid(conn, 1, 0xffff, &reading_uuid.u, on_characteristic, NULL);
		if (rc != 0) give_up("search failed", rc);
		break;
	case BLE_GAP_EVENT_NOTIFY_RX: {
		uint8_t b[8];
		uint16_t n = 0;
		reading_t r;
		if (!got && e->notify_rx.attr_handle == value_handle && ble_hs_mbuf_to_flat(e->notify_rx.om, b, sizeof(b), &n) == 0 &&
		    decode_notification(b, n, &r)) {
			got = true;
			print_reading(target, &r);
			ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
		}
		break;
	}
	case BLE_GAP_EVENT_DISCONNECT:
		if (!got) printf("%s: the connection ended without a reading (reason %d)\n", addr_str(&target->addr), e->disconnect.reason);
		conn = BLE_HS_CONN_HANDLE_NONE;
		xSemaphoreGive(done);
		break;
	default:
		break;
	}
	return 0;
}

static void read_thermometer(device_t *d)
{
	target = d;
	value_handle = cccd_handle = 0;
	got = false;
	xSemaphoreTake(done, 0);
	int rc = ble_gap_connect(own_addr_type, &d->addr, CONNECT_MS, NULL, on_connection, NULL);
	if (rc != 0) {
		printf("%s: connecting did not start (error %d)\n", addr_str(&d->addr), rc);
		return;
	}
	if (xSemaphoreTake(done, pdMS_TO_TICKS(READ_MS)) == pdTRUE) return;
	ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
	xSemaphoreTake(done, portMAX_DELAY);	/* a dead link ends by its supervision timeout at the latest */
}

/* ---- the list ---- */

/* What is known about a device; when it grows, the device is listed again. */
static uint16_t known(const device_t *d)
{
	return 1 | d->id.vendor_rank << 1 | d->id.kind_rank << 4 | (d->id.name[0] ? 0x80 : 0) | d->id.mesh_rank << 8 | (d->id.product ? 0x800 : 0) |
		(d->id.data[0] ? 0x1000 : 0);
}

static const char *addr_kind(const ble_addr_t *a)
{
	if (a->type == BLE_ADDR_PUBLIC) return "fixed";
	return a->val[5] >> 6 == 3 ? "random, stays" : "random, changes";
}

static void print_device(const device_t *d)
{
	printf("  %s %4d dBm  %s | %s", addr_str(&d->addr), d->rssi, d->id.vendor ? d->id.vendor : "maker unknown",
		d->id.kind ? d->id.kind : "kind unknown");
	if (d->id.model) printf(" %s", d->id.model);
	if (d->id.name[0]) printf(" | \"%s\"", d->id.name);
	if (d->id.product) printf(" | product 0x%04X", d->id.product);
	if (d->id.data[0]) printf(" | %s", d->id.data);
	if (d->id.encrypted) printf(" | data encrypted");
	if (d->id.mesh) printf(" | %s", d->id.mesh);
	printf(" | address %s\n", addr_kind(&d->addr));
	if (d->id.xiaomi && !d->id.kind) {
		printf("      raw");
		for (int i = 0; i < d->raw_len; i++) printf(" %02X", d->raw[i]);
		printf("\n");
	}
}

static void print_list(void)
{
	int xiaomi = 0, others = 0, mesh = 0;
	bool news = false;
	for (int i = 0; i < n_seen; i++) {
		if (seen[i].here && seen[i].id.mesh) mesh++;
		if (seen[i].id.xiaomi) {
			xiaomi++;
			if (seen[i].shown != known(&seen[i])) news = true;
		} else if (seen[i].here && seen[i].shown != known(&seen[i])) others++;
	}
	if (others) printf("\n--- other devices, new or better known: %d ---\n", others);
	for (int i = 0; i < n_seen; i++)
		if (!seen[i].id.xiaomi && seen[i].here && seen[i].shown != known(&seen[i])) {
			seen[i].shown = known(&seen[i]);
			print_device(&seen[i]);
		}
	if (news) printf("\n=== Xiaomi and partner brands, all so far: %d ===\n", xiaomi);
	for (int i = 0; news && i < n_seen; i++)
		if (seen[i].id.xiaomi) {
			seen[i].shown = known(&seen[i]);
			print_device(&seen[i]);
		}
	printf("[%6lld s] listening. Xiaomi and partner brands so far: %d, mesh senders this round: %d\n", esp_timer_get_time() / 1000000, xiaomi, mesh);
}

/* ---- */

static void on_sync(void)
{
	ESP_ERROR_CHECK(ble_hs_util_ensure_addr(0));
	ESP_ERROR_CHECK(ble_hs_id_infer_auto(0, &own_addr_type));
	xSemaphoreGive(ready);
}

static void host_task(void *arg)
{
	(void)arg;
	nimble_port_run();
	nimble_port_freertos_deinit();
}

void app_main(void)
{
	esp_err_t err = nvs_flash_init();
	if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
		ESP_ERROR_CHECK(nvs_flash_erase());
		err = nvs_flash_init();
	}
	ESP_ERROR_CHECK(err);
	ready = xSemaphoreCreateBinary();
	done = xSemaphoreCreateBinary();
	ESP_ERROR_CHECK(nimble_port_init());
	ble_hs_cfg.sync_cb = on_sync;
	nimble_port_freertos_init(host_task);
	xSemaphoreTake(ready, portMAX_DELAY);

	printf("\nble_thermometer: listening for 20 seconds\n");
	int64_t next_read = 0;
	for (;;) {
		if (scan()) {
			print_list();
			/* rarely: while it reads, a door sensor that sends for a few seconds goes unheard */
			if (esp_timer_get_time() < next_read) continue;
			next_read = esp_timer_get_time() + READ_EVERY_S * 1000000LL;
			for (int i = 0; i < n_seen; i++) {
				device_t *d = &seen[i];
				if (!d->here || !d->thermometer || d->read) continue;
				if (d->rssi >= MIN_DBM) read_thermometer(d);
				else printf("%s: thermometer too far away to read (%d dBm)\n", addr_str(&d->addr), d->rssi);
			}
		}
		else vTaskDelay(pdMS_TO_TICKS(1000));
	}
}
