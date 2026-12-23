#include "stick.h"

#include <math.h>

#define FULL_TILT   100.0f   // what a healthy GameCube stick reaches from center to gate
#define ARM_RADIUS  40.0f    // the stick must have been pushed at least this far...
#define FAST_US     30000u   // ...and be back at the center within this time to count as "let go"
#define MIN_NOTCH   30.0f

static const float k_ideal[STICK_NOTCHES][2] = {
    {1, 0}, {0.70710678f, 0.70710678f}, {0, 1}, {-0.70710678f, 0.70710678f},
    {-1, 0}, {-0.70710678f, -0.70710678f}, {0, -1}, {0.70710678f, -0.70710678f},
};

bool stick_configure(stick_t *s, const stick_cfg_t *cfg) {
    if (cfg->calibrated > 1 || cfg->deadzone > STICK_MAX_DZ || cfg->snap_limit > STICK_MAX_SNAP ||
        cfg->snap_ms > STICK_MAX_SNAP_MS) {
        return false;
    }

    float m[STICK_NOTCHES][4] = {{0}};
    if (cfg->calibrated) {
        if (cfg->cx < 64 * STICK_UNIT || cfg->cx > 192 * STICK_UNIT ||
            cfg->cy < 64 * STICK_UNIT || cfg->cy > 192 * STICK_UNIT) {
            return false;
        }
        for (int i = 0; i < STICK_NOTCHES; i++) {
            const int j = (i + 1) % STICK_NOTCHES;
            const float ax = (float)cfg->nx[i] / STICK_UNIT, ay = (float)cfg->ny[i] / STICK_UNIT;
            const float bx = (float)cfg->nx[j] / STICK_UNIT, by = (float)cfg->ny[j] / STICK_UNIT;
            const float len = sqrtf(ax * ax + ay * ay);
            // Every corner must be far enough out and within 22.5 degrees of where it belongs.
            if (len < MIN_NOTCH) return false;
            if (ax * k_ideal[i][0] + ay * k_ideal[i][1] < 0.9239f * len) return false;
            const float det = ax * by - ay * bx;
            if (det < 100.0f) return false;

            // out = M * v, where M maps corner i and corner i+1 onto their ideal positions
            const float ux = k_ideal[i][0] * FULL_TILT, uy = k_ideal[i][1] * FULL_TILT;
            const float wx = k_ideal[j][0] * FULL_TILT, wy = k_ideal[j][1] * FULL_TILT;
            m[i][0] = (ux * by - wx * ay) / det;
            m[i][1] = (wx * ax - ux * bx) / det;
            m[i][2] = (uy * by - wy * ay) / det;
            m[i][3] = (wy * ax - uy * bx) / det;
        }
    }

    s->cfg = *cfg;
    for (int i = 0; i < STICK_NOTCHES; i++) {
        for (int k = 0; k < 4; k++) s->m[i][k] = m[i][k];
    }
    s->armed = s->holding = false;
    return true;
}

static uint8_t to_byte(float v) {
    if (v <= 0.0f) return 0;
    if (v >= 254.5f) return 255;
    return (uint8_t)(v + 0.5f);
}

// After a fast release the spring carries the stick past the center, and games read that as a push
// the other way. Hold the output at the center while the overshoot is small. A real push the other
// way leaves the small zone at once and passes straight through.
static bool snapback_hold(stick_t *s, float x, float y, float mag2, uint32_t now) {
    const float limit = (float)s->cfg.snap_limit;
    if (s->cfg.snap_limit == 0 || s->cfg.snap_ms == 0) return false;

    if (!s->holding) {
        if (mag2 >= ARM_RADIUS * ARM_RADIUS) {
            const float mag = sqrtf(mag2);
            s->dx = x / mag;
            s->dy = y / mag;
            s->t_out = now;
            s->armed = true;
        } else if (s->armed) {
            if (now - s->t_out > FAST_US) {
                s->armed = false;                         // slow return: nothing to filter
            } else if (x * s->dx + y * s->dy <= 0.0f) {   // crossed the center
                s->armed = false;
                s->holding = true;
                s->t_hold = now;
            }
        }
    }
    if (s->holding && (mag2 >= limit * limit || now - s->t_hold >= s->cfg.snap_ms * 1000u)) {
        s->holding = false;
    }
    return s->holding;
}

void stick_process(stick_t *s, const uint8_t raw[2], const uint8_t origin[2], uint32_t now_us,
                   uint8_t out[2]) {
    const stick_cfg_t *c = &s->cfg;
    float x, y, base_x, base_y;

    if (c->calibrated) {
        const float vx = raw[0] - (float)c->cx / STICK_UNIT;
        const float vy = raw[1] - (float)c->cy / STICK_UNIT;
        int i = 0;
        for (; i < STICK_NOTCHES - 1; i++) {   // find the slice between two corners holding this point
            const int j = i + 1;
            if (c->nx[i] * vy - c->ny[i] * vx >= 0.0f && c->nx[j] * vy - c->ny[j] * vx < 0.0f) break;
        }
        x = s->m[i][0] * vx + s->m[i][1] * vy;
        y = s->m[i][2] * vx + s->m[i][3] * vy;
        base_x = base_y = 128.0f;
    } else {
        x = (float)raw[0] - origin[0];
        y = (float)raw[1] - origin[1];
        base_x = origin[0];
        base_y = origin[1];
    }

    const float mag2 = x * x + y * y;
    const float dz = c->deadzone;
    if (snapback_hold(s, x, y, mag2, now_us) || mag2 <= dz * dz) {
        x = y = 0.0f;
    } else if (c->deadzone && mag2 < FULL_TILT * FULL_TILT) {
        // Start from zero at the edge of the dead zone so there is no jump; full tilt is unchanged.
        const float mag = sqrtf(mag2);
        const float k = (mag - dz) * FULL_TILT / ((FULL_TILT - dz) * mag);
        x *= k;
        y *= k;
    }
    out[0] = to_byte(base_x + x);
    out[1] = to_byte(base_y + y);
}
