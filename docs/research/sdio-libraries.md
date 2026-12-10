# PIO SDIO libraries, licences, RP2350 errata (researched 2026-12-10)

Verified by reading each repo at its Dec-2026 HEAD and the RP2040/RP2350 datasheets.

| Project | Licence | Notes |
|---|---|---|
| rabbitholecomputing/SDIO_RP2350 (v1.2.0, commit 7946074) | **MIT** | 1 SM, programs swapped per transfer, 2 DMA ch. Standard 25 MHz, HS 50 MHz via CMD6, 75 MHz "overclock". Software CRC16. CLK any pin (side-set), D0-D3 consecutive. Upstream says RP2350-only; RP2040 is **UNVERIFIED** (we patched one M33-only line, see firmware/lib/SDIO_RP2350/VENDORED.md). **Chosen.** |
| carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico | repo says Apache-2.0, but README says the SDIO driver is derived from ZuluSCSI (GPL-3.0) | Licence clarification issue #121 open, unanswered. **Avoid.** |
| ZuluSCSI-firmware, BlueSCSI-v2 | GPL-3.0 | Avoid copying. |
| greiman/SdFat PioSdio | MIT | Fallback. CPU-polled FIFOs, Arduino-dependent. |
| pico-extras pico_sd_card | BSD-3 | Self-described "prototyping level only". |

Pin rule common to all of them: D0..D3 consecutive. We use CLK=GP10, CMD=GP11, D0-D3=GP12-15
(the ZuluSCSI/SdFat Pico layout, which also satisfies carlk3's CLK=D0-2).

Clocks with SDIO_RP2350 (standard mode minimum divider is 6; HS minimum divider is 2):
- RP2040 @125 MHz: standard -> 125/6 = **20.8 MHz** (25 MHz is impossible at 125 MHz). HS -> 125/3 = 41.7 MHz.
- RP2040 @150 MHz: standard 25 MHz, HS 50 MHz (150/3). This is an overclock above 133 MHz at the default core voltage.
- RP2350 @150 MHz (its default): standard 25 MHz, HS 50 MHz.

RP2350 errata:
- E9 (input leakage with pull-downs): A2 only, fixed in A3/A4. Pull-ups still work, so the SD lines are unaffected. Do not rely on pull-downs.
- E5/E8: DMA abort/chain issues, present on all steppings; the driver works around E5.
- E12: USB needs clk_sys at least 10% faster than 48 MHz. Not an issue here.
- There are no PIO errata.

How to read the stepping:
- Package marking: ...A2/A3/A4.
- `rp2350_chip_version()` returns 2 or 3; `rp2350_rom_version()` returns 2, 3 or 4.
- `picotool info -a` in BOOTSEL mode.
- The firmware `info` command prints it.

USB: both chips are Full-Speed only (12 Mbit/s). TinyUSB's HIL test assumes about 830 kB/s.
No published TinyUSB MSC throughput measurement was found on RP2040 (UNVERIFIED). Expect about 0.8-1.0 MB/s.
