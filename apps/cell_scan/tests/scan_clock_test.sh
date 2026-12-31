#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# The 4G scan's raster point and crystal by the cell's clock; stand-ins as in sync_test.sh.
set -eu
cd "$(dirname "$0")/.."
common=../../components/common; phy=$common/lte_phy; host=../../components/tower/enb/host
tmp=$(mktemp -d "${TMPDIR:-/tmp}/scan_clock.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
echo '#include <stdint.h>
int64_t esp_timer_get_time(void);' > "$tmp/esp_timer.h"
printf '#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 0\nstatic inline size_t heap_caps_get_total_size(int c) { return (void)c, 0; }\n' > "$tmp/esp_heap_caps.h"
"${CC:-cc}" -std=gnu11 -O2 -w -Dsdr_cycles64=their_clock -I"$host/stub" -I"$phy" -I"$phy/include" -I$common/esp_sdr/include \
    -I$common/sdr_os/include -c "$host/host_stubs.c" -o "$tmp/stubs.o"	# the test has a clock of its own
"${CC:-cc}" -std=gnu11 -O2 -Wall -Wno-maybe-uninitialized -fno-strict-aliasing -ffunction-sections -Wl,--gc-sections -DCS_REF_LEN=NR_PSS_LEN \
    -Imain -I"$tmp" -I"$host/stub" -I"$phy" -I"$phy/include" -I../../components/modem/lte20 -I../../components/modem/lte20/include \
    -I$common/esp_sdr/include -I$common/sdr_os/include \
    "$@" tests/scan_clock_test.c main/pss.c main/sss.c main/synth.c "$phy/dft_pruned.c" "$tmp/stubs.o" -lm -o "$tmp/scan_clock"
"$tmp/scan_clock"
