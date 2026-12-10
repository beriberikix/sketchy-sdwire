# Decision gate: RP2040 vs RP2350 vs a dedicated card-reader IC

Status: **PRELIMINARY, from datasheets and source code only.** None of the numbers below were measured on hardware.
The measured columns get filled from `results/` after the breadboard runs. The final recommendation waits for them.

## What the paper analysis already shows

1. **USB Full-Speed is the bottleneck, not SDIO.** Both chips are USB 1.1 Full-Speed only (12 Mbit/s). TinyUSB's own
   test assumes about 830 kB/s. 4-bit SDIO at 25 MHz is about 12.5 MB/s raw, more than 10× faster.
   So 50 MHz high-speed on the MCU side **cannot speed up the host**. On either chip, expect roughly 0.8-1.0 MB/s, which means
   about **70-85 minutes to write a 4 GB OS image**.
2. **The DUT-side speed does not depend on the MCU at all.** When the DUT owns the card, the signal path is
   DUT → bus switch → card. The 50 MHz stretch goal is decided by the mux part and the PCB layout, not by RP2040 vs RP2350.
3. **The RP2040 can reach the exact SD clocks, given the right sys clock.** With the SDIO_RP2350 PIO programs, standard mode
   divides by at least 6 and high-speed mode by at least 2:
   - 125 MHz (default): 25 MHz is impossible; the best standard rate is 20.8 MHz.
   - 150 MHz: 25 MHz exactly and 50 MHz HS (/3).
   - 200 MHz (spec'd at 1.15 V core in the current RP2040 datasheet): 25 MHz (/8) and 50 MHz (/4).
   - The RP2350 at its default 150 MHz gives 25 and 50 MHz.
4. **SDIO driver on RP2040 is UNVERIFIED.** Upstream SDIO_RP2350 is only tested on RP2350. Our build for RP2040 compiles
   (one patch), and its PIO programs use only RP2040 instructions. Its high-speed timing relies on the RP2350's
   lower GPIO delay. This is the main thing the breadboard has to prove.
5. **Resources are not a differentiator.**
   - The SDIO driver uses 1 SM, ≤ 25 of 32 instructions in one PIO, and 2 DMA channels.
   - Static RAM is about 73 KB with a 32 KB MSC buffer, out of 264 KB (RP2040) or 520 KB (RP2350).
   - The CPU busy-waits during transfers but is otherwise idle.
6. **RP2350 errata:**
   - E9 (A2 only) affects pull-downs, not the pulled-up SD lines. The board needs a ≤ 8.2 k pull-down on the load-switch
     ON pin (already in the wiring).
   - E5/E8 (DMA) are worked around in the driver.
   - E12 (USB) needs clk_sys ≥ 52.8 MHz, which holds.
   - The stepping is read by the `info` command.

## Cost (JLC data 2026-12-10, see research/lcsc-parts.md)
| Option | Core silicon | JLC class | Notes |
|---|---|---|---|
| RP2040 + W25Q16JVUXIQ + 12 MHz xtal | $0.91 + $1.36 + $0.10 = **$2.37** | 2 Extended + 1 Basic | RP2040 stock 71k. The flash shows **no JLC stock** (NOR shortage), so it must be re-checked. |
| RP2350A + flash + xtal + SMPS inductor | ~$2.70 + inductor (UNVERIFIED) | 3 Extended | stock 7.7k |
| RP2354A (2 MB flash in package) + xtal + inductor | $1.25 + $0.10 + inductor | 2 Extended | **Cheapest MCU route** and one fewer part, but "Global Sourcing" at JLC (5.7k). |
| GL823K reader + CH334P hub + CH552E (mux/UART control) | $0.40 + $0.37 + $0.43 = **$1.20** | 3 Extended | **USB 2.0 High-Speed**: roughly 20-30× faster than either MCU. GL823K is not in JLC stock (LCSC has ~89k), its datasheet is not public from Genesys, and the firmware is closed. |

## The reader-IC question
**A dedicated reader beats both MCUs on the metric users feel most: image-flash time.** SDWire and USB-SD-Mux
both use one (USB2640 and USB2642). Their parts cost $4.70-8.90 and JLC has 0-12 in stock, but the GL823K + CH334P
hub + tiny MCU combination fits the $6 budget. The costs are:
- three Extended parts (+$9.21/order in fees);
- no control over the card's clock or init, so no `stats`;
- the reader holds the card through its own VDD switch, so our power sequencing must be done by
  the mux MCU with the reader's PMOS output left unused (UNVERIFIED that it tolerates this);
- the GL823K sourcing risk.

## Measured (fill from results/*.json and results/*.log)
| Metric | RP2040 (Pico) | RP2350 (Pico 2) |
|---|---|---|
| Stepping (`info`) | B2? | A2/A3/A4? |
| Max reliable SD clock, breadboard | TBD | TBD |
| sys clock / PIO divider needed for 25 MHz | 150 MHz / 6 or 200 / 8 (predicted) | 150 / 6 (predicted) |
| sys clock / PIO divider needed for 50 MHz (perfboard) | 150 / 3 or 200 / 4 (predicted) | 150 / 3 (predicted) |
| `bench read` KiB/s @25 MHz | TBD | TBD |
| USB MSC read MiB/s (`10_dd_sha256.sh`) | TBD | TBD |
| USB MSC write MiB/s | TBD | TBD |
| `msc_busy_pct` during dd | TBD | TBD |
| RAM free for buffering (`info` heap_total) | TBD | TBD |
| PIO SMs / instructions used (`info`) | TBD | TBD |
| CRC errors / retries / init failures over the run | TBD | TBD |
| Enumeration issues | TBD | TBD |
| 1000-cycle switch stress (`30_switch_stress.py`) | TBD | TBD |
| f3write/f3read | TBD | TBD |
