// Thin abstraction over the SD transport. The rest of the firmware only sees
// this header, so the PIO-SDIO backend (sd_sdio_pio.c) can be swapped (SPI
// fallback, a different PIO driver, RP2040 vs RP2350 specifics) without
// touching USB/MSC or the mux logic.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SD_BLOCK_SIZE 512u

typedef struct {
    uint32_t crc_errors;     // data CRC16 / command CRC7 mismatches
    uint32_t timeouts;       // command/data timeouts
    uint32_t retries;        // operations retried after an error
    uint32_t init_failures;  // sd_init() failures
    uint32_t blocks_read;
    uint32_t blocks_written;
} sd_stats_t;

typedef struct {
    uint64_t blocks;        // capacity in 512-byte blocks
    uint32_t clk_hz;        // clock actually in use
    bool high_speed;        // CMD6 switch to high-speed (50 MHz) accepted
    bool sdhc;
    uint8_t bus_width;      // 1 or 4
    uint32_t cid[4];
} sd_info_t;

int  sd_init(void);                      // card must already be powered and routed to the MCU
void sd_deinit(void);                    // stop PIO/DMA, free state machines
void sd_release_pins(void);              // all SD GPIOs -> input, pulls off (hi-Z)
bool sd_ready(void);
int  sd_read_blocks(uint8_t *dst, uint32_t lba, uint32_t count);
int  sd_write_blocks(const uint8_t *src, uint32_t lba, uint32_t count);
int  sd_sync(void);                      // wait for programming to finish (CMD13 busy poll)
void sd_set_max_clock(uint32_t hz);      // applied at next sd_init(); 25 MHz default, 50 MHz needs HS
uint32_t sd_max_clock(void);
const sd_info_t *sd_info(void);
const sd_stats_t *sd_stats(void);
void sd_reset_stats(void);
// Backend self-description for the 'info' command.
const char *sd_backend_name(void);
void sd_backend_resources(uint *pio_index, uint *sm_used, uint *instr_used, uint *dma_ch_used);
