#pragma once
#include <stdint.h>

typedef enum {
    MODE_SWITCH = 0,  // red LED:  acts like the official GameCube adapter (Switch, also Dolphin/Slippi)
    MODE_PC     = 1,  // blue LED: acts like a normal USB gamepad (PC, Steam; also works on Switch)
    MODE_DEV    = 2,  // both LEDs: USB serial readout for testing (not saved; entered at plug-in)
} adapter_mode_t;

extern adapter_mode_t g_mode;

// PC-mode gamepad input report (8 bytes, Switch-compatible layout)
typedef struct __attribute__((packed)) {
    uint16_t buttons;
    uint8_t hat;
    uint8_t lx, ly, rx, ry;
    uint8_t vendor;
} sw_report_t;

enum {
    SW_Y = 1 << 0, SW_B = 1 << 1, SW_A = 1 << 2, SW_X = 1 << 3,
    SW_L = 1 << 4, SW_R = 1 << 5, SW_ZL = 1 << 6, SW_ZR = 1 << 7,
    SW_MINUS = 1 << 8, SW_PLUS = 1 << 9, SW_LSTICK = 1 << 10, SW_RSTICK = 1 << 11,
    SW_HOME = 1 << 12, SW_CAPTURE = 1 << 13,
};
#define SW_HAT_NEUTRAL 8
