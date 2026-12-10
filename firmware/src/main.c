// sketchy-sdwire: SD mux with PIO-SDIO + TinyUSB MSC. Builds for RP2040 (pico) and RP2350 (pico2).
#include <stdio.h>

#include "board_pins.h"
#include "cli.h"
#include "hardware/uart.h"
#include "mux.h"
#include "pico/stdlib.h"
#include "tusb.h"

#ifndef DEFAULT_SIDE
#define DEFAULT_SIDE MUX_HOST
#endif

// CDC1 <-> UART1 bridge for the DUT console.
static void dut_console_task(void) {
    uint8_t buf[64];
    if (tud_cdc_n_connected(1)) {
        uint32_t n = tud_cdc_n_read(1, buf, sizeof(buf));
        if (n) uart_write_blocking(DUT_UART, buf, n);
    }
    uint32_t n = 0;
    while (n < sizeof(buf) && uart_is_readable(DUT_UART)) buf[n++] = (uint8_t)uart_getc(DUT_UART);
    if (n && tud_cdc_n_connected(1)) {
        tud_cdc_n_write(1, buf, n);
        tud_cdc_n_write_flush(1);
    }
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *coding) {
    if (itf == 1) uart_set_baudrate(DUT_UART, coding->bit_rate);  // host picks the DUT baud rate
}

int main(void) {
    stdio_uart_init_full(uart0, 115200, 0, 1);  // debug log on GP0/GP1
    gpio_init(PIN_LED);
    gpio_set_dir(PIN_LED, GPIO_OUT);

    uart_init(DUT_UART, DUT_UART_BAUD);
    gpio_set_function(PIN_DUT_UART_TX, GPIO_FUNC_UART);
    gpio_set_function(PIN_DUT_UART_RX, GPIO_FUNC_UART);

    mux_init();
    cli_init();
    tud_init(0);

    printf("sketchy-sdwire boot\n");
    int rc = mux_switch(DEFAULT_SIDE);
    printf("initial mux -> %d rc=%d\n", DEFAULT_SIDE, rc);

    for (;;) {
        tud_task();
        cli_task();
        dut_console_task();
        gpio_put(PIN_LED, mux_side() == MUX_HOST);
    }
}
