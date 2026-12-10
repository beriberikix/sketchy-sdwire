# Shared helpers for the hand-validation scripts. Sourced, not executed.
# Same scripts are used for the breadboard (prototype/) and the PCB (hardware/)
# so the results in results/ are directly comparable.

set -euo pipefail

OS=$(uname -s)
RESULTS_DIR=${RESULTS_DIR:-"$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/results"}
TAG=${TAG:?set TAG, e.g. TAG=bb-rp2040-25mhz or TAG=pcb-r1-rp2040-50mhz}
mkdir -p "$RESULTS_DIR"
LOG="$RESULTS_DIR/${TAG}_$(date +%Y%m%d-%H%M%S).log"

log() { echo "$*" | tee -a "$LOG"; }

# Refuse anything that is not clearly a removable/external disk.
check_dev() {
  local dev=$1
  [[ -e $dev ]] || { echo "no such device $dev"; exit 2; }
  if [[ $OS == Darwin ]]; then
    diskutil info "$dev" | grep -Eq 'Device Location: +External|Removable Media: +Removable' \
      || { echo "$dev is not external/removable, refusing"; exit 2; }
    diskutil unmountDisk "$dev" >/dev/null || true
  else
    [[ $(lsblk -dno RM "$dev" 2>/dev/null || echo 0) == 1 || $(lsblk -dno TRAN "$dev") == usb ]] \
      || { echo "$dev is not removable/usb, refusing"; exit 2; }
    for p in $(lsblk -lno NAME "$dev" | tail -n +2); do umount "/dev/$p" 2>/dev/null || true; done
  fi
  if [[ ${I_KNOW_THIS_ERASES:-} != yes ]]; then
    echo "This ERASES $dev. Re-run with I_KNOW_THIS_ERASES=yes"; exit 2
  fi
}

# raw (unbuffered) node: /dev/rdiskN on macOS is much faster than /dev/diskN
raw_dev() { if [[ $OS == Darwin ]]; then echo "${1/\/dev\/disk//dev/rdisk}"; else echo "$1"; fi; }

sha() { if command -v sha256sum >/dev/null; then sha256sum | cut -d' ' -f1; else shasum -a 256 | cut -d' ' -f1; fi; }

now() { python3 -c 'import time; print(time.monotonic())'; }
