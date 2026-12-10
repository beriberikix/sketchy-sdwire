Vendored from https://github.com/rabbitholecomputing/SDIO_RP2350
commit 7946074d017be4809a2d2695e5414e737e38f1b6 (2026-11-24), MIT license (LICENSE.md).

Only the low-level driver is used (sdio_rp2350.cpp/.pio/.h). The SdFat glue
(sdfat_sdcard_rp2350.cpp) is NOT vendored; firmware/src/sd_sdio.c re-implements
the card-init / multi-block layer in plain C, modelled on it.

Local patches (keep this list in sync, see `git log -- firmware/lib/SDIO_RP2350`):
1. RP2040 build: replace the Cortex-M33-only `scb_hw->icsr & M33_ICSR_VECTACTIVE_BITS`
   check with the portable `__get_current_exception()`.
