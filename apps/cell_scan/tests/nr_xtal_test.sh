#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# The 5G scan's crystal on a made-up cell; stand-ins as in sync_test.sh.
set -eu
cd "$(dirname "$0")/.."
common=../../components/common; phy=$common/lte_phy; nr=$common/nr; host=../../components/tower/enb/host
tmp=$(mktemp -d "${TMPDIR:-/tmp}/nr_xtal.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
echo '#include <stdint.h>
int64_t esp_timer_get_time(void);' > "$tmp/esp_timer.h"
"${CC:-cc}" -std=gnu11 -O2 -w -Dsdr_cycles64=their_clock -I"$host/stub" -I"$phy" -I"$phy/include" -I$common/esp_sdr/include \
    -I$common/sdr_os/include -c "$host/host_stubs.c" -o "$tmp/stubs.o"	# the test has a clock of its own
"${CC:-cc}" -std=gnu11 -O2 -Wall -fno-strict-aliasing -ffunction-sections -Wl,--gc-sections -DCS_REF_LEN=NR_PSS_LEN \
    -include $common/sdr_os/include/sdr_builtins.h -Imain -I"$tmp" -I"$host/stub" -I"$phy" -I"$phy/include" -I"$nr" -I"$nr/include" \
    -I$common/esp_sdr/include -I$common/sdr_os/include \
    "$@" tests/nr_xtal_test.c main/nr.c main/pss.c main/synth.c "$nr/nr_code.c" "$phy/sequence.c" "$phy/crc.c" "$phy/dft_pruned.c" \
    "$tmp/stubs.o" -lm -o "$tmp/nr_xtal"
"$tmp/nr_xtal"
