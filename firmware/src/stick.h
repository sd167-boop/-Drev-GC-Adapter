#pragma once
#include <stdbool.h>
#include <stdint.h>

// Stick correction: calibration -> snapback filter -> center dead zone.
// Plain C with no Pico SDK calls, so it can be tested on a computer (see firmware/test).

#define STICK_UNIT        64     // cfg positions are stored in 1/64 of a raw step
#define STICK_NOTCHES     8      // right, up-right, up, ... counter-clockwise
#define STICK_MAX_DZ      40
#define STICK_MAX_SNAP    60
#define STICK_MAX_SNAP_MS 60

typedef struct {
    uint8_t calibrated;             // 1 = use center and notches below
    uint8_t deadzone;               // radius, in % of full tilt (0 = off)
    uint8_t snap_limit;             // ignore overshoot smaller than this, in % of full tilt (0 = off)
    uint8_t snap_ms;                // for this long after a fast release
    int16_t cx, cy;                 // resting position (raw * STICK_UNIT)
    int16_t nx[STICK_NOTCHES];      // measured gate corners, relative to the center
    int16_t ny[STICK_NOTCHES];
} stick_cfg_t;

typedef struct {
    stick_cfg_t cfg;
    float m[STICK_NOTCHES][4];      // per 45-degree slice: measured -> ideal
    bool armed, holding;
    float dx, dy;                   // direction the stick was last pushed
    uint32_t t_out, t_hold;
} stick_t;

// Checks and applies a configuration. Returns false (and changes nothing) if it makes no sense.
bool stick_configure(stick_t *s, const stick_cfg_t *cfg);

// Turns one raw reading into the corrected one. origin = neutral reported by the controller,
// used as the center when the stick isn't calibrated. With everything off, out == raw.
void stick_process(stick_t *s, const uint8_t raw[2], const uint8_t origin[2], uint32_t now_us,
                   uint8_t out[2]);
