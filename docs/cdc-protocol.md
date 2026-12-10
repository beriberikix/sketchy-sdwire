# Control protocol (USB CDC interface 0)

There are two CDC ports. Interface 0 is "sdmux control". Interface 1 is "DUT console": a raw bridge to UART1
(GP4/GP5), and the baud rate you set on the host is applied to the UART.

Send one ASCII command per line, terminated by `\n` or `\r`. Each command gets exactly one reply line,
starting with `OK` or `ERR`, followed by `key=value` pairs. Lines starting with `#` are informational.
`tools/sdmux.py` wraps all of this.

| Command | Effect |
|---|---|
| `mux host` / `mux dut` / `mux off` | Break-before-make switch (see below). On `host` it also initialises the card and presents it over MSC. |
| `status` | side, power, ready, clk_hz, max_clk_hz, hs, sdhc, blocks, switches, last_switch_ms, settle_ms |
| `info` | chip and stepping (RP2350: A2/A3/A4 and whether E9 applies), sys clock, RAM (static, heap), MSC buffer, PIO SMs/instructions in use, DMA channels |
| `stats` / `reset_stats` | CRC errors, timeouts, retries, init failures, blocks read/written, USB bytes and time inside MSC callbacks, `msc_busy_pct` |
| `settle <ms>` | Card power-off time during a switch (minimum 100, default 250) |
| `clk <hz>` | Maximum SD clock. 50000000 or more enables a CMD6 high-speed attempt. Re-initialises the card (power-cycling it) if it is on the host side. |
| `sysclk <mhz>` | Re-clocks clk_sys (RP2040 above 133 MHz switches the core to 1.15 V). |
| `bench read <MiB>` | Internal SDIO read throughput, no USB involved |
| `bench write <lba> <MiB>` | Internal write throughput. **Destroys that range.** |
| `vdd` | Card VDD in mV, from ADC0 through a 10k/10k divider |

## Switch sequence (`firmware/src/mux.c`)
1. Detach the current owner:
   - host side: MSC reports "medium not present"; the SDIO PIO/DMA is stopped (always idle between commands); all six MCU SD pins go to hi-Z with no pulls.
   - DUT side: card-detect is released.
2. Bus switch /OE goes high, so both sides float.
3. Card power goes off, then wait `settle_ms` (≥100 ms). QOD discharges VDD.
4. Set S.
5. Card power goes on, then wait 5 ms (soft start + >1 ms).
6. /OE goes low.
7. Attach the new owner:
   - host side: SD init; MSC reports UNIT ATTENTION "medium may have changed".
   - DUT side: card-detect is asserted.

Data safety is the host's job: unmount or `sync` before `mux dut`. The firmware has no write cache.
Every MSC write has finished programming (CMD13 back in `tran` state) before its USB status is returned.
