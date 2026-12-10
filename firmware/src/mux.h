// Card power + bus-switch control with break-before-make sequencing.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { MUX_OFF = 0, MUX_HOST = 1, MUX_DUT = 2 } mux_side_t;

void mux_init(void);                 // boot state: switches open, card unpowered, CD deasserted
// Full sequence: detach current owner -> /OE high -> power off + settle -> select ->
// power on -> /OE low -> attach new owner. Blocks for >= settle_ms + ramp.
// Returns 0 or a negative error (e.g. card did not initialise on the host side).
int mux_switch(mux_side_t target);
mux_side_t mux_side(void);
bool mux_card_powered(void);
void mux_set_settle_ms(uint32_t ms); // clamped to >= 100 ms
uint32_t mux_settle_ms(void);
uint32_t mux_switch_count(void);
uint32_t mux_last_switch_us(void);
