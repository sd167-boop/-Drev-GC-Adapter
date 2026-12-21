#pragma once
#include <stdbool.h>
#include <stdint.h>

// Raw GameCube controller state, exactly as the controller reports it.
//   raw[0]: bit0 A, bit1 B, bit2 X, bit3 Y, bit4 Start
//   raw[1]: bit0 D-Left, bit1 D-Right, bit2 D-Down, bit3 D-Up, bit4 Z, bit5 R, bit6 L, bit7 always 1
//   raw[2..7]: stick X, stick Y, C-stick X, C-stick Y, L analog, R analog
typedef struct {
    bool connected;
    uint8_t raw[8];
    uint8_t origin[6];   // neutral stick / trigger values read when the controller was plugged in
    uint32_t polls_ok;       // statistics, shown on the dev page
    uint32_t polls_failed;
    uint16_t last_poll_us;   // how long the last poll took on the wire
} gc_state_t;

void gc_init(unsigned data_pin);

// Talks to the controller once (detects it if needed, then polls it).
// Returns true if fresh data was read.
bool gc_update(gc_state_t *st, bool rumble);
