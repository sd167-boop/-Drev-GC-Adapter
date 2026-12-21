#include "gc_controller.h"

#include <string.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "joybus.pio.h"

static PIO s_pio = pio0;
static uint s_sm;
static uint s_offset;
static uint s_pin;
static uint8_t s_fail_count;

void gc_init(unsigned data_pin) {
    s_pin = data_pin;
    s_offset = pio_add_program(s_pio, &joybus_program);
    s_sm = pio_claim_unused_sm(s_pio, true);

    pio_gpio_init(s_pio, s_pin);
    gpio_pull_up(s_pin);  // helps a little; the external 1k does the real work

    pio_sm_config c = joybus_program_get_default_config(s_offset);
    sm_config_set_sideset_pins(&c, s_pin);
    sm_config_set_in_pins(&c, s_pin);
    sm_config_set_out_shift(&c, false, false, 32);  // MSB first, manual pull
    sm_config_set_in_shift(&c, false, true, 8);     // MSB first, push every byte
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / 4000000.0f);

    // Output value is always 0; only the direction is toggled (open-drain).
    pio_sm_set_pins_with_mask(s_pio, s_sm, 0, 1u << s_pin);
    pio_sm_set_pindirs_with_mask(s_pio, s_sm, 0, 1u << s_pin);

    pio_sm_init(s_pio, s_sm, s_offset, &c);
}

// Sends tx_len bytes, then reads up to rx_len bytes. Returns the number of bytes received.
static uint joybus_transfer(const uint8_t *tx, uint tx_len, uint8_t *rx, uint rx_len) {
    pio_sm_set_enabled(s_pio, s_sm, false);
    pio_sm_clear_fifos(s_pio, s_sm);
    pio_sm_restart(s_pio, s_sm);
    pio_sm_exec(s_pio, s_sm, pio_encode_jmp(s_offset + joybus_offset_send));

    uint32_t word = 0;
    for (uint i = 0; i < tx_len && i < 4; i++) {
        word |= (uint32_t)tx[i] << (24 - 8 * i);
    }
    pio_sm_put(s_pio, s_sm, tx_len * 8 - 1);
    pio_sm_put(s_pio, s_sm, word);
    pio_sm_set_enabled(s_pio, s_sm, true);

    // Each byte takes 32 us on the wire; allow generous slack.
    const uint32_t timeout_us = (tx_len + rx_len) * 32 + 150;
    const uint32_t start = time_us_32();
    uint got = 0;
    while (got < rx_len) {
        if (!pio_sm_is_rx_fifo_empty(s_pio, s_sm)) {
            rx[got++] = (uint8_t)pio_sm_get(s_pio, s_sm);
        } else if (time_us_32() - start > timeout_us) {
            break;
        }
    }
    pio_sm_set_enabled(s_pio, s_sm, false);
    pio_sm_exec(s_pio, s_sm, pio_encode_jmp(s_offset + joybus_offset_receive));  // side 0: release line
    return got;
}

static bool gc_detect(gc_state_t *st) {
    uint8_t resp[10];

    const uint8_t probe = 0x00;  // "what are you?" -> 3 bytes
    if (joybus_transfer(&probe, 1, resp, 3) < 3) return false;
    sleep_us(100);

    const uint8_t origin = 0x41;  // "send origin / calibration" -> 10 bytes
    if (joybus_transfer(&origin, 1, resp, 10) < 10) return false;
    memcpy(st->origin, &resp[2], 6);
    memcpy(st->raw, resp, 8);
    sleep_us(100);
    return true;
}

bool gc_update(gc_state_t *st, bool rumble) {
    if (!st->connected) {
        if (!gc_detect(st)) return false;
        st->connected = true;
        s_fail_count = 0;
    }

    // Poll: 0x40, 0x03 (mode 3 = full analog triggers), rumble on/off -> 8 bytes
    const uint8_t poll[3] = {0x40, 0x03, rumble ? 0x01 : 0x00};
    uint8_t resp[8];
    const uint32_t t0 = time_us_32();
    const uint got = joybus_transfer(poll, 3, resp, 8);
    st->last_poll_us = (uint16_t)(time_us_32() - t0);
    if (got == 8 && (resp[1] & 0x80)) {
        memcpy(st->raw, resp, 8);
        s_fail_count = 0;
        st->polls_ok++;
        return true;
    }

    // Tolerate an occasional bad read before declaring the controller unplugged.
    st->polls_failed++;
    if (++s_fail_count >= 5) {
        st->connected = false;
        memset(st->raw, 0, sizeof st->raw);
    }
    return false;
}
