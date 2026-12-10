#!/usr/bin/env bash
# Sustained USB-MSC throughput + data integrity via dd and sha256.
#   TAG=bb-rp2040-25mhz I_KNOW_THIS_ERASES=yes tests/10_dd_sha256.sh /dev/diskN [size_MiB=256]
# Writes size_MiB of random data at offset 0, reads it back, compares hashes.
source "$(dirname "$0")/lib.sh"
DEV=$1; SIZE=${2:-256}
check_dev "$DEV"
RAW=$(raw_dev "$DEV")
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT

head -c $((SIZE * 1024 * 1024)) /dev/urandom > "$TMP/pattern.bin"
WANT=$(sha < "$TMP/pattern.bin")

t0=$(now)
dd if="$TMP/pattern.bin" of="$RAW" bs=1048576 2>/dev/null
sync
t1=$(now)
# drop caches so the read really goes over USB
if [[ $OS == Darwin ]]; then sudo -n purge 2>/dev/null || true; else echo 3 | sudo -n tee /proc/sys/vm/drop_caches >/dev/null || true; fi
t2=$(now)
GOT=$(dd if="$RAW" bs=1048576 count="$SIZE" 2>/dev/null | sha)
t3=$(now)

W=$(python3 -c "print(f'{$SIZE/($t1-$t0):.3f}')")
R=$(python3 -c "print(f'{$SIZE/($t3-$t2):.3f}')")
log "dd_sha256 tag=$TAG size_MiB=$SIZE write_MiBps=$W read_MiBps=$R"
if [[ $WANT == "$GOT" ]]; then log "PASS sha256=$WANT"; else log "FAIL want=$WANT got=$GOT"; exit 1; fi
