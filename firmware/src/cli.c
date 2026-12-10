// Line-based control protocol on CDC0. Every command answers exactly one line
// starting with "OK" or "ERR" (informational lines start with "#"). See docs/cdc-protocol.md.
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_pins.h"
#include "cli.h"
#include "hardware/adc.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/vreg.h"
#include "msc_disk.h"
#include "mux.h"
#include "pico/stdlib.h"
#include "sd_card.h"
#include "tusb.h"

#define CDC_CTRL 0
static char s_line[128];
static size_t s_len;
static uint64_t s_loop_t0, s_busy_us_base;

static void reply(const char *fmt, ...) {
    char buf[384];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 3) n = sizeof(buf) - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    for (int off = 0; off < n;) {
        uint32_t w = tud_cdc_n_write(CDC_CTRL, buf + off, n - off);
        off += w;
        tud_cdc_n_write_flush(CDC_CTRL);
        if (!w) tud_task();
    }
}

static const char *side_name(mux_side_t s) { return s == MUX_HOST ? "host" : s == MUX_DUT ? "dut" : "off"; }

static void chip_desc(char *out, size_t n) {
#if PICO_RP2040
    snprintf(out, n, "chip=RP2040 rev=B%u rom=%u", rp2040_chip_version() == 2 ? 2 : 1, rp2040_rom_version());
#else
    // CHIP_ID.REVISION is 2 on A2 and 3 on A3/A4; the bootrom version byte at 0x13 separates A3 from A4
    // (RP2350 datasheet). E9 (pull-down leakage) affects A2 only.
    GCC_Pragma("GCC diagnostic push") GCC_Pragma("GCC diagnostic ignored \"-Warray-bounds\"")
    uint8_t rom = *(volatile uint8_t *)0x13;
    GCC_Pragma("GCC diagnostic pop")
    unsigned step = rp2350_chip_version() == 2 ? 2 : (rom >= 4 ? 4 : 3);
    snprintf(out, n, "chip=RP2350 stepping=A%u rom=%u e9_affected=%u", step, rom, step == 2);
#endif
}

// Count PIO instruction slots in use by probing each slot with a 1-instruction program.
static unsigned pio_slots_used(PIO pio) {
    static const uint16_t nop = 0xa042;  // mov y, y
    unsigned used = 0;
    for (int i = 0; i < 32; i++) {
        pio_program_t p = {.instructions = &nop, .length = 1, .origin = (int8_t)i};
        if (!pio_can_add_program(pio, &p)) used++;
    }
    return used;
}

static void cmd_info(void) {
    char chip[96];
    chip_desc(chip, sizeof(chip));
    extern char __StackLimit, __bss_end__, __data_start__;
    struct mallinfo mi = mallinfo();
    uint32_t heap_total = (uint32_t)(&__StackLimit - &__bss_end__);
    uint pio_i, sms, instr, dma;
    sd_backend_resources(&pio_i, &sms, &instr, &dma);
    unsigned sm_claimed = 0, sm_total = 0, ins_used = 0, ins_total = 0;
    for (unsigned p = 0; p < NUM_PIOS; p++) {
        PIO pio = pio_get_instance(p);
        for (unsigned s = 0; s < NUM_PIO_STATE_MACHINES; s++, sm_total++) sm_claimed += pio_sm_is_claimed(pio, s);
        ins_used += pio_slots_used(pio);
        ins_total += 32;
    }
    reply("OK %s sys_mhz=%lu static_ram=%lu heap_total=%lu heap_used=%u msc_buf=%u "
          "pio_sm=%u/%u pio_instr=%u/%u sdio_pio=%u sdio_instr_now=%u dma_ch=%u/%u backend=\"%s\"",
          chip, (unsigned long)(clock_get_hz(clk_sys) / 1000000),
          (unsigned long)(&__bss_end__ - &__data_start__), (unsigned long)heap_total, mi.uordblks,
          (unsigned)CFG_TUD_MSC_EP_BUFSIZE, sm_claimed, sm_total, ins_used, ins_total, pio_i,
          pio_slots_used(pio_get_instance(pio_i)), dma, (unsigned)NUM_DMA_CHANNELS, sd_backend_name());
}

static void cmd_status(void) {
    const sd_info_t *i = sd_info();
    reply("OK side=%s pwr=%d ready=%d clk_hz=%lu max_clk_hz=%lu hs=%d sdhc=%d blocks=%llu switches=%lu "
          "last_switch_ms=%lu settle_ms=%lu",
          side_name(mux_side()), mux_card_powered(), sd_ready(), (unsigned long)i->clk_hz,
          (unsigned long)sd_max_clock(), i->high_speed, i->sdhc, (unsigned long long)i->blocks,
          (unsigned long)mux_switch_count(), (unsigned long)(mux_last_switch_us() / 1000),
          (unsigned long)mux_settle_ms());
}

static void cmd_stats(void) {
    const sd_stats_t *s = sd_stats();
    const msc_stats_t *m = msc_stats();
    uint64_t wall = time_us_64() - s_loop_t0;
    uint64_t busy = m->rd_us + m->wr_us - s_busy_us_base;
    reply("OK crc=%lu timeouts=%lu retries=%lu init_fail=%lu rd_blocks=%lu wr_blocks=%lu usb_rd_bytes=%llu "
          "usb_wr_bytes=%llu usb_rd_us=%llu usb_wr_us=%llu msc_io_err=%lu msc_busy_pct=%u",
          (unsigned long)s->crc_errors, (unsigned long)s->timeouts, (unsigned long)s->retries,
          (unsigned long)s->init_failures, (unsigned long)s->blocks_read, (unsigned long)s->blocks_written,
          m->rd_bytes, m->wr_bytes, m->rd_us, m->wr_us, (unsigned long)m->io_errors,
          wall ? (unsigned)(busy * 100 / wall) : 0);
}

// Internal SDIO throughput, no USB involved. Write mode is destructive and needs an explicit LBA.
static void cmd_bench(char *mode, char *a1, char *a2) {
    static uint32_t __attribute__((aligned(4))) buf[CFG_TUD_MSC_EP_BUFSIZE / 4];
    const uint32_t nblk = sizeof(buf) / SD_BLOCK_SIZE;
    if (mux_side() != MUX_HOST || !sd_ready()) return reply("ERR card not on host side");
    bool wr = mode && !strcmp(mode, "write");
    uint32_t lba = wr ? strtoul(a1 ? a1 : "", NULL, 0) : 0;
    uint32_t mib = strtoul((wr ? a2 : a1) ? (wr ? a2 : a1) : "8", NULL, 0);
    if (wr && (!a1 || !a2)) return reply("ERR usage: bench write <lba> <MiB>  (DESTROYS that range)");
    uint32_t total = mib * 2048, done = 0;
    for (uint32_t k = 0; k < nblk * 128; k++) ((uint8_t *)buf)[k % sizeof(buf)] = (uint8_t)(k * 131);
    uint64_t t0 = time_us_64();
    while (done < total) {
        uint32_t n = total - done < nblk ? total - done : nblk;
        int rc = wr ? sd_write_blocks((uint8_t *)buf, lba + done, n) : sd_read_blocks((uint8_t *)buf, lba + done, n);
        if (rc) return reply("ERR io rc=%d at block %lu", rc, (unsigned long)(lba + done));
        done += n;
        tud_task();  // keep USB alive
    }
    uint64_t us = time_us_64() - t0;
    reply("OK bench_%s MiB=%lu us=%llu KiBps=%llu clk_hz=%lu", wr ? "write" : "read", (unsigned long)mib, us,
          (unsigned long long)mib * 1024 * 1000000 / (us ? us : 1), (unsigned long)sd_info()->clk_hz);
}

static void cmd_sysclk(const char *arg) {
    uint32_t mhz = arg ? strtoul(arg, NULL, 0) : 0;
    if (mhz < 50 || mhz > 300) return reply("ERR usage: sysclk <50..300 MHz>");
    mux_side_t prev = mux_side();
    if (prev == MUX_HOST) mux_switch(MUX_OFF);
#if PICO_RP2040
    vreg_set_voltage(mhz > 133 ? VREG_VOLTAGE_1_15 : VREG_VOLTAGE_DEFAULT);  // 200 MHz is spec'd at 1.15 V
    sleep_ms(2);
#endif
    if (!set_sys_clock_khz(mhz * 1000, false)) {
        if (prev == MUX_HOST) mux_switch(MUX_HOST);
        return reply("ERR %lu MHz not reachable with the PLL", (unsigned long)mhz);
    }
    uart_set_baudrate(DUT_UART, DUT_UART_BAUD);  // clk_peri follows clk_sys
    stdio_uart_init_full(uart0, 115200, 0, 1);
    int rc = prev == MUX_HOST ? mux_switch(MUX_HOST) : 0;
    reply("%s sys_mhz=%lu", rc ? "ERR card re-init failed" : "OK", (unsigned long)(clock_get_hz(clk_sys) / 1000000));
}

static void dispatch(char *line) {
    char *argv[5] = {0};
    int argc = 0;
    for (char *t = strtok(line, " \t"); t && argc < 5; t = strtok(NULL, " \t")) argv[argc++] = t;
    if (!argc) return;
    const char *c = argv[0];

    if (!strcmp(c, "mux")) {
        int t = !argv[1] ? -1 : !strcmp(argv[1], "host") ? MUX_HOST
              : !strcmp(argv[1], "dut") ? MUX_DUT : !strcmp(argv[1], "off") ? MUX_OFF : -1;
        if (t < 0) return reply("ERR usage: mux host|dut|off");
        int rc = mux_switch(t);
        if (rc) return reply("ERR side=%s card init failed rc=%d", side_name(t), rc);
        return reply("OK side=%s switch_ms=%lu clk_hz=%lu", side_name(t),
                     (unsigned long)(mux_last_switch_us() / 1000), (unsigned long)sd_info()->clk_hz);
    }
    if (!strcmp(c, "status")) return cmd_status();
    if (!strcmp(c, "info")) return cmd_info();
    if (!strcmp(c, "stats")) return cmd_stats();
    if (!strcmp(c, "reset_stats")) {
        sd_reset_stats();
        msc_reset_stats();
        s_loop_t0 = time_us_64();
        s_busy_us_base = 0;
        return reply("OK");
    }
    if (!strcmp(c, "settle")) {
        if (argv[1]) mux_set_settle_ms(strtoul(argv[1], NULL, 0));
        return reply("OK settle_ms=%lu", (unsigned long)mux_settle_ms());
    }
    if (!strcmp(c, "clk")) {
        if (argv[1]) sd_set_max_clock(strtoul(argv[1], NULL, 0));
        int rc = mux_side() == MUX_HOST ? mux_switch(MUX_HOST) : 0;  // re-init with power cycle
        return reply("%s max_clk_hz=%lu clk_hz=%lu hs=%d", rc ? "ERR re-init failed" : "OK",
                     (unsigned long)sd_max_clock(), (unsigned long)sd_info()->clk_hz, sd_info()->high_speed);
    }
    if (!strcmp(c, "sysclk")) return cmd_sysclk(argv[1]);
    if (!strcmp(c, "bench")) return cmd_bench(argv[1], argv[2], argv[3]);
    if (!strcmp(c, "vdd")) {
        adc_select_input(PIN_CARD_VDD_ADC - 26);
        uint32_t mv = adc_read() * 3300u * 2 / 4095;  // 10k/10k divider
        return reply("OK card_vdd_mv=%lu", (unsigned long)mv);
    }
    if (!strcmp(c, "help")) {
        return reply("OK cmds: mux host|dut|off, status, info, stats, reset_stats, settle <ms>, clk <hz>, "
                     "sysclk <mhz>, bench read <MiB>, bench write <lba> <MiB>, vdd");
    }
    reply("ERR unknown command '%s' (try help)", c);
}

void cli_init(void) {
    adc_init();
    adc_gpio_init(PIN_CARD_VDD_ADC);
    s_loop_t0 = time_us_64();
}

void cli_task(void) {
    while (tud_cdc_n_available(CDC_CTRL)) {
        int ch = tud_cdc_n_read_char(CDC_CTRL);
        if (ch == '\r' || ch == '\n') {
            if (s_len) {
                s_line[s_len] = 0;
                s_len = 0;
                dispatch(s_line);
            }
        } else if (s_len < sizeof(s_line) - 1) {
            s_line[s_len++] = (char)ch;
        }
    }
}
