// SD card layer over the vendored SDIO_RP2350 low-level PIO driver (MIT).
// Card init / multi-block logic modelled on SDIO_RP2350's sdfat_sdcard_rp2350.cpp (MIT),
// rewritten in plain C without SdFat. Builds for RP2040 and RP2350.
//
// Differences from upstream glue that matter for a mux:
//  * the init-time communication check is READ-ONLY (upstream rewrites sector 0, which
//    could corrupt the MBR if the card loses power mid-switch);
//  * no read prefetch / open-ended transfers: every request ends with CMD12 + busy wait,
//    so the card is always idle when the mux may switch away.
#include <stdio.h>
#include <string.h>

#include "board_pins.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pico/stdlib.h"
#include "sd_card.h"
#include "sdio_rp2350.h"

#define R1_ERR_MASK 0xFFF80000u   // OUT_OF_RANGE .. CSD_OVERWRITE etc.
#define R1_STATE(r) (((r) >> 9) & 0xF)
#define STATE_TRAN 4
#define BUSY_TIMEOUT_US (500 * 1000)
#define MAX_RETRIES 2

static sd_info_t s_info;
static sd_stats_t s_stats;
static uint32_t s_rca;
static bool s_ready;
static uint32_t s_max_hz = 25000000;
static rp2350_sdio_crc_errors_t s_crc_base;
static uint32_t __attribute__((aligned(4))) s_tmp[SD_BLOCK_SIZE / 4];

void sdio_log(const char *txt, uint32_t a1, uint32_t a2) {
    printf("[sdio] %s %lu %lu\n", txt, (unsigned long)a1, (unsigned long)a2);
}

// ---- helpers ------------------------------------------------------------------------

// Extract bits [hi:lo] from a 128-bit register stored MSB-first (byte 0 = bits 127..120).
static uint32_t reg_bits(const uint8_t *r, int hi, int lo) {
    uint32_t v = 0;
    for (int b = hi; b >= lo; b--) v = (v << 1) | ((r[15 - b / 8] >> (b % 8)) & 1);
    return v;
}

static uint64_t csd_blocks(const uint8_t *csd) {
    if (reg_bits(csd, 127, 126) == 1) {  // CSD v2 (SDHC/SDXC)
        return ((uint64_t)reg_bits(csd, 69, 48) + 1) * 1024;
    }
    uint32_t c_size = reg_bits(csd, 73, 62), mult = reg_bits(csd, 49, 47), bl = reg_bits(csd, 83, 80);
    return ((uint64_t)(c_size + 1) << (mult + 2)) << bl >> 9;
}

static inline uint32_t addr_of(uint32_t lba) { return s_info.sdhc ? lba : lba * SD_BLOCK_SIZE; }

static bool wait_not_busy(void) {
    absolute_time_t t0 = get_absolute_time();
    while (absolute_time_diff_us(t0, get_absolute_time()) < BUSY_TIMEOUT_US) {
        if (!gpio_get(PIN_SD_D0)) continue;  // card holds D0 low while programming
        uint32_t st;
        if (rp2350_sdio_command_u32(13, s_rca, &st, 0) == SDIO_OK && R1_STATE(st) == STATE_TRAN) return true;
    }
    s_stats.timeouts++;
    return false;
}

static void stop_transmission(void) {
    uint32_t r;
    rp2350_sdio_command_u32(12, 0, &r, SDIO_FLAG_NO_LOGMSG);  // no response if nothing open: fine
    wait_not_busy();
}

static void count_error(sdio_status_t e) {
    if (e == SDIO_ERR_RESPONSE_TIMEOUT || e == SDIO_ERR_DATA_TIMEOUT || e == SDIO_ERR_STOP_TIMEOUT)
        s_stats.timeouts++;
}

// Read-only bus check: checksum of block 0 must match the reference taken at a slow clock.
static bool read_block_raw(uint32_t lba, uint8_t *dst, uint32_t nblocks, uint32_t blksz, uint8_t cmd) {
    uint32_t r;
    sdio_status_t e = rp2350_sdio_command_u32(cmd, cmd == 6 ? lba : addr_of(lba), &r, SDIO_FLAG_STOP_CLK);
    if (e == SDIO_OK && cmd != 6 && (r & R1_ERR_MASK)) e = SDIO_ERR_RESPONSE_CODE;
    if (e == SDIO_OK) e = rp2350_sdio_rx_start(dst, nblocks, blksz);
    while (e == SDIO_OK && (e = rp2350_sdio_rx_poll(NULL)) == SDIO_BUSY) {
    }
    rp2350_sdio_stop();
    if (cmd == 18) stop_transmission();
    if (e != SDIO_OK) count_error(e);
    return e == SDIO_OK;
}

static uint32_t block_checksum(const uint32_t *w) {
    uint32_t c = 1;
    for (unsigned i = 0; i < SD_BLOCK_SIZE / 4; i++) {
        c ^= c << 13; c ^= c >> 17; c ^= c << 5; c += w[i];
    }
    return c;
}

static rp2350_sdio_timing_t timing_for_hz(uint32_t hz, rp2350_sdio_mode_t *mode_out) {
    rp2350_sdio_mode_t m = hz >= 75000000 ? SDIO_HIGHSPEED_OVERCLOCK
                         : hz >= 50000000 ? SDIO_HIGHSPEED
                         : hz >= 25000000 ? SDIO_STANDARD
                         : SDIO_MMC;
    *mode_out = m;
    rp2350_sdio_timing_t t = rp2350_sdio_get_timing(m);
    if (hz < 20000000) {  // arbitrary slow clock for experiments
        int div = (clock_get_hz(clk_sys) + hz - 1) / hz;
        if (div < (int)SDIO_MIN_DATA_CLK_DIVIDER) div = SDIO_MIN_DATA_CLK_DIVIDER;
        t.cmd_clk_divider = t.data_clk_divider = div;
    }
    return t;
}

// ---- public API ----------------------------------------------------------------------

void sd_release_pins(void) {
    const uint pins[] = {PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D0 + 1, PIN_SD_D0 + 2, PIN_SD_D0 + 3};
    for (unsigned i = 0; i < count_of(pins); i++) {
        gpio_init(pins[i]);           // SIO function, input, output disabled
        gpio_disable_pulls(pins[i]);  // external pull-ups live on the card side of the mux
    }
}

void sd_deinit(void) {
    if (s_ready) stop_transmission();
    rp2350_sdio_stop();
    pio_sm_set_enabled(SDIO_PIO, SDIO_SM, false);
    s_ready = false;
}

int sd_init(void) {
    uint32_t r = 0;
    sdio_status_t e = SDIO_OK;
    uint8_t __attribute__((aligned(4))) reg[16];
    memset(&s_info, 0, sizeof(s_info));
    s_ready = false;

    rp2350_sdio_init(rp2350_sdio_get_timing(SDIO_INITIALIZE));
    sleep_us(1000);  // >= 74 clocks at 300 kHz

    for (int i = 0; i < 5; i++) {
        sleep_us(1000);
        rp2350_sdio_command(0, 0, NULL, 0, SDIO_FLAG_NO_LOGMSG);  // GO_IDLE
        sleep_us(1000);
        e = rp2350_sdio_command_u32(8, 0x1AA, &r, SDIO_FLAG_NO_LOGMSG);  // SEND_IF_COND
        if (e == SDIO_OK && (r & 0xFFF) == 0x1AA) break;
    }
    bool v2 = (e == SDIO_OK && (r & 0xFFF) == 0x1AA);  // v1 cards do not answer CMD8

    uint32_t ocr = 0, arg = SDIO_CARD_OCR_MODE & (v2 ? ~0u : ~(1u << 30));
    absolute_time_t t0 = get_absolute_time();
    do {
        if (rp2350_sdio_command_u32(55, 0, &r, 0) != SDIO_OK ||
            rp2350_sdio_command_u32(41, arg, &ocr, SDIO_FLAG_NO_CRC | SDIO_FLAG_NO_CMD_TAG) != SDIO_OK)
            goto fail;
        if (absolute_time_diff_us(t0, get_absolute_time()) > 1000000) goto fail;
    } while (!(ocr & (1u << 31)));
    s_info.sdhc = (ocr >> 30) & 1;

    if (rp2350_sdio_command(2, 0, reg, 16, SDIO_FLAG_NO_CRC | SDIO_FLAG_NO_CMD_TAG) != SDIO_OK) goto fail;
    memcpy(s_info.cid, reg, 16);
    if (rp2350_sdio_command_u32(3, 0, &s_rca, 0) != SDIO_OK) goto fail;
    s_rca &= 0xFFFF0000u;
    if (rp2350_sdio_command(9, s_rca, reg, 16, SDIO_FLAG_NO_CRC | SDIO_FLAG_NO_CMD_TAG) != SDIO_OK) goto fail;
    s_info.blocks = csd_blocks(reg);
    if (rp2350_sdio_command_u32(7, s_rca, &r, 0) != SDIO_OK) goto fail;             // select
    if (rp2350_sdio_command_u32(55, s_rca, &r, 0) != SDIO_OK ||
        rp2350_sdio_command_u32(6, 2, &r, 0) != SDIO_OK) goto fail;                // ACMD6: 4-bit
    s_info.bus_width = 4;
    if (!s_info.sdhc && rp2350_sdio_command_u32(16, SD_BLOCK_SIZE, &r, 0) != SDIO_OK) goto fail;

    // Reference checksum of block 0 at a conservative clock.
    rp2350_sdio_mode_t mode;
    rp2350_sdio_timing_t setup = timing_for_hz(12500000, &mode);
    rp2350_sdio_init(setup);
    if (!read_block_raw(0, (uint8_t *)s_tmp, 1, SD_BLOCK_SIZE, 17)) goto fail;
    uint32_t ref = block_checksum(s_tmp);

    rp2350_sdio_timing_t t = timing_for_hz(s_max_hz, &mode);
    for (;;) {
        bool hs = t.use_high_speed;
        if (mode >= SDIO_STANDARD) {
            // CMD6 mode 1 (switch): group 1 = 1 (SDR25/high-speed) or 0 (default).
            // 64-byte status; byte 16 low nibble = function now selected in group 1.
            uint8_t *st = (uint8_t *)s_tmp;
            bool ok = read_block_raw(hs ? 0x80FFFF01 : 0x80FFFF00, st, 1, 64, 6);
            sleep_us(1000);
            if (hs && (!ok || (st[16] & 0xF) != 1)) {  // card refused high-speed
                t = timing_for_hz(25000000, &mode);
                continue;
            }
        }
        rp2350_sdio_init(t);
        if (read_block_raw(0, (uint8_t *)s_tmp, 1, SD_BLOCK_SIZE, 17) && block_checksum(s_tmp) == ref) break;
        s_stats.retries++;
        if (mode <= SDIO_MMC) goto fail;
        t = timing_for_hz(mode == SDIO_STANDARD ? 20000000 : 25000000, &mode);  // step down
        rp2350_sdio_init(setup);
    }
    s_info.high_speed = t.use_high_speed;
    s_info.clk_hz = clock_get_hz(clk_sys) / t.data_clk_divider;
    rp2350_sdio_get_crc_errors(&s_crc_base);
    s_ready = true;
    return 0;

fail:
    s_stats.init_failures++;
    rp2350_sdio_stop();
    return -1;
}

static int do_read(uint8_t *dst, uint32_t lba, uint32_t n) {
    if (n == 1) return read_block_raw(lba, dst, 1, SD_BLOCK_SIZE, 17) ? 0 : -1;
    return read_block_raw(lba, dst, n, SD_BLOCK_SIZE, 18) ? 0 : -1;
}

static int do_write(const uint8_t *src, uint32_t lba, uint32_t n) {
    uint32_t r;
    sdio_status_t e = rp2350_sdio_command_u32(n == 1 ? 24 : 25, addr_of(lba), &r, SDIO_FLAG_STOP_CLK);
    if (e == SDIO_OK && (r & R1_ERR_MASK)) e = SDIO_ERR_RESPONSE_CODE;
    if (e == SDIO_OK) e = rp2350_sdio_tx_start(src, n, SD_BLOCK_SIZE);
    while (e == SDIO_OK && (e = rp2350_sdio_tx_poll(NULL)) == SDIO_BUSY) {
    }
    rp2350_sdio_stop();
    if (n > 1) stop_transmission(); else wait_not_busy();
    if (e != SDIO_OK) count_error(e);
    return e == SDIO_OK ? 0 : -1;
}

// Unaligned buffers go block by block through s_tmp (DMA needs word alignment).
int sd_read_blocks(uint8_t *dst, uint32_t lba, uint32_t count) {
    if (!s_ready) return -1;
    if (lba + count > s_info.blocks) return -2;
    for (uint32_t done = 0; done < count;) {
        uint32_t n = count - done;
        if (n > SDIO_MAX_BLOCKS_PER_REQ) n = SDIO_MAX_BLOCKS_PER_REQ;
        bool aligned = ((uintptr_t)dst & 3) == 0;
        if (!aligned) n = 1;
        int rc = -1;
        for (int a = 0; a <= MAX_RETRIES && rc; a++) {
            if (a) s_stats.retries++;
            rc = aligned ? do_read(dst + done * SD_BLOCK_SIZE, lba + done, n) : do_read((uint8_t *)s_tmp, lba + done, 1);
        }
        if (rc) return rc;
        if (!aligned) memcpy(dst + done * SD_BLOCK_SIZE, s_tmp, SD_BLOCK_SIZE);
        done += n;
        s_stats.blocks_read += n;
    }
    return 0;
}

int sd_write_blocks(const uint8_t *src, uint32_t lba, uint32_t count) {
    if (!s_ready) return -1;
    if (lba + count > s_info.blocks) return -2;
    for (uint32_t done = 0; done < count;) {
        uint32_t n = count - done;
        if (n > SDIO_MAX_BLOCKS_PER_REQ) n = SDIO_MAX_BLOCKS_PER_REQ;
        const uint8_t *p = src + done * SD_BLOCK_SIZE;
        if ((uintptr_t)p & 3) {
            memcpy(s_tmp, p, SD_BLOCK_SIZE);
            p = (const uint8_t *)s_tmp;
            n = 1;
        }
        int rc = -1;
        for (int a = 0; a <= MAX_RETRIES && rc; a++) {
            if (a) s_stats.retries++;
            rc = do_write(p, lba + done, n);
        }
        if (rc) return rc;
        done += n;
        s_stats.blocks_written += n;
    }
    return 0;
}

int sd_sync(void) { return (s_ready && wait_not_busy()) ? 0 : -1; }
bool sd_ready(void) { return s_ready; }
void sd_set_max_clock(uint32_t hz) { s_max_hz = hz; }
uint32_t sd_max_clock(void) { return s_max_hz; }
const sd_info_t *sd_info(void) { return &s_info; }

const sd_stats_t *sd_stats(void) {
    rp2350_sdio_crc_errors_t c;
    rp2350_sdio_get_crc_errors(&c);
    s_stats.crc_errors = (c.read_errors - s_crc_base.read_errors) + (c.write_errors - s_crc_base.write_errors) +
                         (c.response_errors - s_crc_base.response_errors);
    return &s_stats;
}

void sd_reset_stats(void) {
    memset(&s_stats, 0, sizeof(s_stats));
    rp2350_sdio_get_crc_errors(&s_crc_base);
}

const char *sd_backend_name(void) { return "SDIO_RP2350-pio (MIT, vendored)"; }

void sd_backend_resources(uint *pio_index, uint *sm_used, uint *instr_used, uint *dma_ch_used) {
    *pio_index = pio_get_index(SDIO_PIO);
    *sm_used = 1;
    *instr_used = 0;  // programs are swapped per transfer; cli.c probes actual occupancy
    *dma_ch_used = 2;
}
