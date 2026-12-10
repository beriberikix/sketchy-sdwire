#include "mux.h"

#include "board_pins.h"
#include "hardware/gpio.h"
#include "msc_disk.h"
#include "pico/stdlib.h"
#include "sd_card.h"

static mux_side_t s_side = MUX_OFF;
static bool s_pwr = false;
static uint32_t s_settle_ms = 250;
static uint32_t s_count = 0;
static uint32_t s_last_us = 0;

static void out_init(uint pin, bool level) {
    gpio_init(pin);
    gpio_put(pin, level);
    gpio_set_dir(pin, GPIO_OUT);
}

static void oe(bool enable) { gpio_put(PIN_MUX_OE_N, !enable); }  // /OE active low
static void card_power(bool on) {
    gpio_put(PIN_CARD_PWR_EN, PIN_CARD_PWR_ACTIVE_HIGH ? on : !on);
    s_pwr = on;
}
// Card-detect toward the DUT: open-drain-ish, drive low = card present.
static void dut_cd(bool present) {
    if (present) {
        gpio_put(PIN_DUT_CD, 0);
        gpio_set_dir(PIN_DUT_CD, GPIO_OUT);
    } else {
        gpio_set_dir(PIN_DUT_CD, GPIO_IN);  // released; DUT's own pull-up reads "no card"
    }
}

void mux_init(void) {
    out_init(PIN_MUX_OE_N, 1);  // both sides floating (board also has a pull-up on /OE)
    out_init(PIN_MUX_SEL, 0);
    out_init(PIN_CARD_PWR_EN, PIN_CARD_PWR_ACTIVE_HIGH ? 0 : 1);
    gpio_init(PIN_DUT_CD);
    gpio_set_dir(PIN_DUT_CD, GPIO_IN);
    gpio_disable_pulls(PIN_DUT_CD);
    sd_release_pins();
    s_pwr = false;
    s_side = MUX_OFF;
}

int mux_switch(mux_side_t target) {
    absolute_time_t t0 = get_absolute_time();
    int rc = 0;

    // 1. detach the current owner
    if (s_side == MUX_HOST) {
        msc_disk_set_present(false);  // host sees "medium not present"; waits for in-flight I/O
        sd_deinit();
        sd_release_pins();            // all MCU SD pins hi-Z, no pulls: nothing back-powers the card
    } else if (s_side == MUX_DUT) {
        dut_cd(false);                // tell the DUT the card is gone before it loses it
    }

    // 2. break: float both sides, 3. power-cycle the card
    oe(false);
    card_power(false);
    sleep_ms(s_settle_ms);            // >= 100 ms: VDD discharges below 0.5 V (SD spec power-cycle)
    s_side = MUX_OFF;

    if (target != MUX_OFF) {
        // 4. select, 5. power up (load switch soft-start), 6. make
        gpio_put(PIN_MUX_SEL, target == MUX_DUT ? MUX_SEL_DUT_LEVEL : !MUX_SEL_DUT_LEVEL);
        sleep_us(10);
        card_power(true);
        sleep_ms(CARD_RAMP_MS);       // ramp + >1 ms before first clock
        oe(true);
        s_side = target;

        // 7. attach the new owner
        if (target == MUX_HOST) {
            rc = sd_init();
            msc_disk_set_present(rc == 0);
        } else {
            dut_cd(true);
        }
    }
    s_count++;
    s_last_us = (uint32_t)absolute_time_diff_us(t0, get_absolute_time());
    return rc;
}

mux_side_t mux_side(void) { return s_side; }
bool mux_card_powered(void) { return s_pwr; }
void mux_set_settle_ms(uint32_t ms) { s_settle_ms = ms < 100 ? 100 : ms; }
uint32_t mux_settle_ms(void) { return s_settle_ms; }
uint32_t mux_switch_count(void) { return s_count; }
uint32_t mux_last_switch_us(void) { return s_last_us; }
