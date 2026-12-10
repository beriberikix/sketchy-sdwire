#!/usr/bin/env bash
# Full-card integrity with f3 (https://github.com/AltraMayor/f3; macOS: brew install f3).
#   TAG=bb-rp2350-50mhz tests/20_f3.sh /Volumes/SDTEST   (a mounted, empty FAT/exFAT volume)
# f3write fills free space with known data, f3read verifies it. Slow on USB full-speed:
# ~1 MB/s means ~20 min per GB written. Use a small card (1-4 GB) or pass --end-at=N.
source "$(dirname "$0")/lib.sh"
MNT=$1; shift || true
command -v f3write >/dev/null || { echo "install f3 first"; exit 2; }
[[ -d $MNT ]] || { echo "$MNT is not a mounted volume"; exit 2; }
rm -f "$MNT"/*.h2w
log "f3write $MNT $*"
f3write "$@" "$MNT" 2>&1 | tee -a "$LOG"
# Re-mount between write and read so the verify is not served from page cache.
if [[ $OS == Darwin ]]; then
  DEVN=$(df "$MNT" | tail -1 | cut -d' ' -f1)
  diskutil unmount "$MNT" >/dev/null && diskutil mount "$DEVN" >/dev/null
fi
log "f3read $MNT"
f3read "$MNT" 2>&1 | tee -a "$LOG"
grep -Eq 'Data LOST: +0\.00 Byte' "$LOG" && log "PASS f3" || { log "FAIL f3 (see $LOG)"; exit 1; }
