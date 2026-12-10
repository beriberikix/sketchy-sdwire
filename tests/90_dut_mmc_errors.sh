#!/usr/bin/env bash
# Run ON THE DUT (e.g. a Pi booted from the muxed card) after a test session.
# Counts mmc/sdhci error lines in the kernel log. Non-zero exit if any were found.
#   ssh pi@dut 'bash -s' < tests/90_dut_mmc_errors.sh
set -u
PAT='mmc[0-9]+:.*(error|timeout|CRC|retry|reset)|blk_update_request|I/O error, dev mmcblk|sdhci.*(error|timeout)'
N=$(dmesg 2>/dev/null | grep -Eic "$PAT" || true)
echo "dut_mmc_errors count=$N kernel=$(uname -r)"
dmesg | grep -Ei "$PAT" | tail -20
# Bus timing the DUT negotiated (shows whether high-speed / 50 MHz was used)
for f in /sys/kernel/debug/mmc*/ios; do [[ -r $f ]] && { echo "== $f"; cat "$f"; }; done 2>/dev/null
[[ $N -eq 0 ]]
