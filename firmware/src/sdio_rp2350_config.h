// Configuration for the vendored SDIO_RP2350 low-level driver (both RP2040 and RP2350).
#pragma once
#include "board_pins.h"
#include <hardware/gpio.h>
#include <hardware/pio.h>

#ifdef __cplusplus
extern "C" {
#endif
void sdio_log(const char *txt, uint32_t arg1, uint32_t arg2);
#ifdef __cplusplus
}
#endif
#define SDIO_CRITMSG(txt, a1, a2) sdio_log(txt, a1, a2)
#define SDIO_ERRMSG(txt, a1, a2) sdio_log(txt, a1, a2)

#define SDIO_USE_SDFAT 0
#define SDIO_MAX_BLOCKS_PER_REQ 64      // matches the MSC transfer buffer (32 KiB)
#define SDIO_CMD_TIMEOUT_US 2000

#define SDIO_PIO pio1
#define SDIO_SM 0
#define SDIO_GPIO_FUNC GPIO_FUNC_PIO1
#define SDIO_GPIO_SLEW GPIO_SLEW_RATE_FAST
#define SDIO_GPIO_DRIVE GPIO_DRIVE_STRENGTH_8MA

#define SDIO_DMACH_A 0
#define SDIO_DMACH_B 1
#define SDIO_DMAIRQ_IDX 1
#define SDIO_DMAIRQ DMA_IRQ_1

#define SDIO_CLK PIN_SD_CLK
#define SDIO_CMD PIN_SD_CMD
#define SDIO_D0 PIN_SD_D0
#define SDIO_D1 (PIN_SD_D0 + 1)
#define SDIO_D2 (PIN_SD_D0 + 2)
#define SDIO_D3 (PIN_SD_D0 + 3)
