// Pin map. Identical on Pico (RP2040) and Pico 2 (RP2350) so the comparison is fair.
// Keep in sync with prototype/wiring.md.
#pragma once

// SDIO, MCU side of the mux (B1 ports). D0..D3 MUST be consecutive (PIO 'in/out pins, 4').
// CLK = D0-2 also satisfies other drivers' constraints (ZuluSCSI/SdFat/carlk3 layout).
#define PIN_SD_CLK   10
#define PIN_SD_CMD   11
#define PIN_SD_D0    12   // D1=13, D2=14, D3=15

// Mux / power / card-detect
#define PIN_MUX_SEL      16   // 3257 'S': selects B1 (MCU) or B2 (DUT)
#define MUX_SEL_DUT_LEVEL 1   // S=1 -> B2 (DUT) on SN74CB3Q3257 / 74CBTLV3257
#define PIN_MUX_OE_N     17   // 3257 '/OE', both chips in parallel, 10k pull-up to 3V3 on board
#define PIN_CARD_PWR_EN  18   // load-switch EN (or P-FET gate driver)
#define PIN_CARD_PWR_ACTIVE_HIGH 1  // set 0 if driving a bare P-FET gate directly
#define PIN_DUT_CD       19   // card-detect toward the DUT: driven low = present, hi-Z = absent
#define PIN_CARD_VDD_ADC 26   // ADC0: card VDD through a 10k/10k divider (optional)
#define CARD_RAMP_MS     5    // after EN: load-switch soft-start + >1 ms for the card

// DUT console bridge: UART1 <-> second CDC interface
#define PIN_DUT_UART_TX  4
#define PIN_DUT_UART_RX  5
#define DUT_UART         uart1
#define DUT_UART_BAUD    115200

// Debug stdio on UART0 (GP0/GP1) via a probe; CDC0 is the control port.
#define PIN_LED          25
