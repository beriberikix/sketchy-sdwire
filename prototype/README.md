# Phase 0: breadboard prototype

The goal is to check the architecture (PIO-SDIO + TinyUSB MSC + FET bus-switch mux + switched card VDD)
with off-the-shelf parts, on both the Pico (RP2040) and the Pico 2 (RP2350), using the same wiring and firmware.

## Shopping list (prices and stock checked 2026-12-10, US vendors)

Everything except the jumpers can come from a single DigiKey cart. Mouser pages timed out
during research, so no Mouser figures are listed.

| # | Item | Buy | Price | Stock (12-10) | Why this one |
|---|---|---|---|---|---|
| 1 | microSD breakout, real SDIO | Adafruit 4682 (DigiKey 1528-4682-ND) | $3.50 | DK 3,498 | Breaks out CLK, CMD (SI), D0 (SO), D1, DAT2, D3 (CS), DET. **No regulator**: the 3V pin is card VDD, so our load switch feeds it directly. Has 47k pull-ups on every line to card VDD (schematic), which is exactly the pull-up we want. |
| 2 | Bus switch ×2 | SN74CBTLV3257PWR (TSSOP-16) | 2 × $0.62 | DK 25,374 | Datasheet SCDS040N: rail-to-rail, Ioff partial power-down, tested to 200 MHz. SN74CB3Q3257PWR (500 MHz) is on a **26-week backorder** at DK. |
| 3 | TSSOP-16→DIP adapters (3-pack) | Adafruit 1207 (DK 1528-1067-ND) | $3.95 | DK 929 | Headers are not included; use spare male headers. |
| 4 | Alt mux, 6-ch SD switch | TS3A27518EPWR (TSSOP-24) | $1.75 | DK 12,003 | The mux SDWireC uses. One chip replaces both 3257s. **No Ioff**, so VCC must come up before the signals. Bought so the mux choice for the PCB is decided by measurement. |
| 5 | TSSOP-24→DIP adapter | Adafruit 1208 | $4.95 | Adafruit in stock | For item 4. |
| 6 | Load switch | TPS22918DBVR (SOT-23-6) | $0.59 | DK 10,606 | Active-high ON (VIH 1 V), CT soft start, quick output discharge (QOD). |
| 7 | SOT-23-6→DIP | SparkFun BOB-00717 (DK 1568-00717-ND) | $1.25 | DK 14,381 | For item 6. |
| 8 | DUT-side microSD plug-to-pins | SparkFun microSD Sniffer TOL-09419 (DK 1568-09419-ND) | $13.50 | DK 116, SparkFun "3 left" | Header breaks out DAT2, CD/DAT3, CMD, GND, VDD, CLK, DAT0, DAT1. Leave its own socket empty. |
| 9 | Jumpers | Adafruit 1957 ×2 | $3.90 | in stock | Plus any 400/830-tie breadboard you already have (Adafruit 64 is out of stock). |
| 10 | Passives (UNVERIFIED SKUs: any through-hole) | 4× 0.1 µF, 1× 1 µF, 1× 1 nF, 1× 22 Ω, 2× 10 k, 1× 4.7 k, 2× 10 k (VDD divider) | ~$2 | — | Decoupling, CT, CLK series R, /OE pull-up, ON pull-down, ADC divider. |

**Total: about $37** (items 1-10), within the ~$40 budget. Dropping the TS3A27518E path (items 4-5) brings it to about $30.

**DUT:** a Raspberry Pi 4 (already owned, so it's not in the total). Console: Pi 4 GPIO14/15 (header pins 8/10) with `enable_uart=1` in config.txt. Insert the Sniffer's microSD plug into the Pi 4's slot.

**Off-the-shelf comparison** (not needed, for context only): 3mdeb SDWire €89 (backorder until 1H 2027),
Badgerd SDWireC $95 on Tindie, Linux Automation USB-SD-Mux FAST €98.70 ex VAT.

Rejected: SparkFun BOB-00544 (SPI only: DAT1 and DAT2 are not connected) and Adafruit 4395/3688/6060 (pass-through
extenders with no pins).

## Wiring (identical for Pico and Pico 2)

The pin map lives in `firmware/src/board_pins.h`. Mux pin numbers come from TI SCDS040N/SCDS135F Table 4-1
(PW package; both '3257 parts have the same pinout). Function: /OE=L, S=L → A=B1; S=H → A=B2; /OE=H → all off.
Convention: **A = card, B1 = Pico, B2 = DUT.**

### Pico → mux (MCU side, B1)
| Signal | Pico GPIO (header pin) | Through | Mux pin |
|---|---|---|---|
| SD_CLK | GP10 (14) | **22 Ω series, at the Pico** | U1 1B1 (2) |
| SD_CMD | GP11 (15) | — | U1 2B1 (5) |
| SD_D0 | GP12 (16) | — | U1 3B1 (11) |
| SD_D1 | GP13 (17) | — | U1 4B1 (14) |
| SD_D2 | GP14 (19) | — | U2 1B1 (2) |
| SD_D3 | GP15 (20) | — | U2 2B1 (5) |
| MUX_SEL | GP16 (21) | — | U1 S (1) + U2 S (1) |
| MUX_OE_N | GP17 (22) | 10 k pull-up to 3V3 | U1 /OE (15) + U2 /OE (15) |
| CARD_PWR_EN | GP18 (24) | **4.7 k pull-down to GND** | TPS22918 ON (3) |
| DUT_CD | GP19 (25) | — | DUT card-detect input, if it has one (Pis don't) |
| CARD_VDD_SENSE | GP26/ADC0 (31) | 10 k / 10 k divider from card VDD | — |
| DUT console TX | GP4 (6) | — | DUT RX (Pi GPIO15, header pin 10) |
| DUT console RX | GP5 (7) | — | DUT TX (Pi GPIO14, header pin 8) |
| Debug UART (optional) | GP0/GP1 (1/2) | — | USB-serial adapter or Debug Probe |
| 3V3 | 3V3(OUT) (36) | — | U1/U2 VCC (16), TPS22918 VIN (1) |
| GND | any GND | — | U1/U2 GND (8), TPS22918 GND (2), 4682 GND, sniffer GND, DUT GND |

Why the ON pull-down is 4.7 k: at reset the Pico pins are inputs. On RP2350 **A2** silicon, erratum E9 lets an input
float to about 2.2 V against a weak pull-down, which is above the TPS22918 VIH of 1 V, so the card would power up at boot.
4.7 k is below the 8.2 k the errata note gives as the A2 workaround. It is harmless on A3/A4 and on RP2040.

### Mux → card (A side) → Adafruit 4682
| Mux pin | 4682 pin |
|---|---|
| U1 1A (4) | CLK |
| U1 2A (7) | SI (= CMD) |
| U1 3A (9) | SO (= D0) |
| U1 4A (12) | D1 |
| U2 1A (4) | DAT2 |
| U2 2A (7) | CS (= D3) |
| TPS22918 VOUT (6) | 3V (= card VDD; the 4682's 10 µF + 0.1 µF and its 47 k pull-ups hang off it) |

TPS22918 extras: VIN 1 µF to GND; **QOD (5) tied to VOUT (6)** so the 4682's 10 µF is actively discharged
when the card is switched off (otherwise the card may not reset within the settle time); CT (4) 1 nF to GND
(TI SLVSD76: tR ≈ 1.7 ms at VIN = 3.3 V, CL = 0.1 µF). Check with `vdd` that card VDD is below 0.5 V before power-on.

### Mux → DUT (B2) → SparkFun microSD Sniffer header
| Mux pin | Sniffer pin |
|---|---|
| U1 1B2 (3) | CLK |
| U1 2B2 (6) | CMD |
| U1 3B2 (10) | DAT0 |
| U1 4B2 (13) | DAT1 |
| U2 1B2 (3) | DAT2 |
| U2 2B2 (6) | CD/DAT3 |
| — | GND → common GND |
| — | **VDD: leave unconnected.** It is the DUT's slot supply; the card is powered only by our load switch. |

U2 channels 3 and 4 are unused: leave them open. Put 0.1 µF from VCC to GND at each mux chip.

### Alternative: TS3A27518E instead of U1+U2 (TI SCDS260F, PW pin numbers)
The function table is EN=H → all off; IN=L → COM–NC; IN=H → COM–NO. So: NC = Pico, NO = DUT, COM = card,
and `MUX_SEL_DUT_LEVEL 1` still holds.

| Signal | COM (card) | NC (Pico) | NO (DUT) |
|---|---|---|---|
| CLK | COM1 (4) | NC1 (2) | NO1 (11) |
| CMD | COM2 (6) | NC2 (1) | NO2 (13) |
| D0 | COM3 (7) | NC3 (23) | NO3 (15) |
| D1 | COM4 (9) | NC4 (21) | NO4 (17) |
| D2 | COM5 (10) | NC5 (19) | NO5 (18) |
| D3 | COM6 (12) | NC6 (22) | NO6 (16) |

IN1 (24) and IN2 (14) go to GP16; EN (20) goes to GP17 with a 10 k pull-up; VCC is pin 8 and GND is pin 5. Pin 3 is N.C.

## Breadboard layout notes
- Put the Pico, the mux adapters and the 4682 in a line, with the card's mux on the side nearest the Pico.
  Keep each SD wire under 10 cm and equal length. Run a ground jumper alongside the CLK jumper.
- Put the 22 Ω CLK resistor right at the Pico pin.
- Use the breadboard's power rails only for 3V3 and GND. Decouple each chip at its own pins.
- **Breadboards are only good for a functional test and for 25 MHz.** The 50 MHz high-speed verdict must come from
  a soldered perfboard version with short point-to-point wires and a ground plane (copper tape is fine), not from the breadboard.
  Expect CRC errors and automatic fall-back to 25 MHz on the breadboard; the firmware counts and reports them (`stats`).
- The DUT path (mux → sniffer → DUT socket) adds the sniffer's PCB plus its flex. Expect the DUT side to need default
  speed too. On a Pi, check `/sys/kernel/debug/mmc0/ios` (script `tests/90_dut_mmc_errors.sh`).
