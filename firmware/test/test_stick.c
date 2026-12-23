// Tests for src/stick.c. Runs on a computer, no Pico needed:
//   gcc -I../src test_stick.c ../src/stick.c -lm -o test_stick && ./test_stick
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stick.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static const uint8_t ORG[2] = {131, 125};
static const double PI = 3.14159265358979;

static stick_cfg_t worn(void) {   // off-center stick with an uneven, slightly rotated gate
    stick_cfg_t c = {1, 0, 0, 0, 0, 0, {0}, {0}};
    const double r[8] = {92, 84, 97, 88, 104, 90, 86, 95};
    c.cx = (int16_t)(133.5 * 64); c.cy = (int16_t)(121.25 * 64);
    for (int i = 0; i < 8; i++) {
        double a = i * PI / 4 + 0.05;
        c.nx[i] = (int16_t)lround(r[i] * cos(a) * 64);
        c.ny[i] = (int16_t)lround(r[i] * sin(a) * 64);
    }
    return c;
}

static uint8_t clampb(double v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : lround(v)); }

int main(void) {
    static stick_t s;
    uint8_t out[2];
    stick_cfg_t off = {0};

    // Everything off: every raw value passes through untouched.
    CHECK(stick_configure(&s, &off), "off rejected");
    for (int x = 0; x < 256; x++) for (int y = 0; y < 256; y++) {
        uint8_t raw[2] = {(uint8_t)x, (uint8_t)y};
        stick_process(&s, raw, ORG, 0, out);
        if (memcmp(raw, out, 2)) { CHECK(0, "passthrough %d,%d -> %d,%d", x, y, out[0], out[1]); x = 256; break; }
    }

    // Calibration: center -> 128, each corner -> its ideal spot.
    stick_cfg_t c = worn();
    CHECK(stick_configure(&s, &c), "worn rejected");
    uint8_t rest[2] = {134, 121};
    stick_process(&s, rest, ORG, 0, out);
    CHECK(abs(out[0] - 128) <= 1 && abs(out[1] - 128) <= 1, "center %d,%d", out[0], out[1]);
    for (int i = 0; i < 8; i++) {
        uint8_t raw[2] = {clampb((c.cx + c.nx[i]) / 64.0), clampb((c.cy + c.ny[i]) / 64.0)};
        stick_process(&s, raw, ORG, 0, out);
        double ex = 128 + 100 * cos(i * PI / 4), ey = 128 + 100 * sin(i * PI / 4);
        CHECK(fabs(out[0] - ex) <= 1.6 && fabs(out[1] - ey) <= 1.6, "notch %d -> %d,%d want %.0f,%.0f", i, out[0], out[1], ex, ey);
    }
    // No jumps: one raw step never moves the output by more than a few steps, all the way round.
    for (int x = 20; x < 235; x++) for (int y = 20; y < 235; y++) {
        uint8_t a[2] = {(uint8_t)x, (uint8_t)y}, b[2] = {(uint8_t)(x + 1), (uint8_t)y}, o2[2];
        stick_process(&s, a, ORG, 0, out); stick_process(&s, b, ORG, 0, o2);
        if (abs(out[0] - o2[0]) > 3 || abs(out[1] - o2[1]) > 3) { CHECK(0, "jump at %d,%d", x, y); x = 999; break; }
    }

    // Dead zone: zero inside, continuous at the edge, full tilt unchanged.
    off.deadzone = 15;
    CHECK(stick_configure(&s, &off), "dz rejected");
    int prev = 0;
    for (int d = 0; d <= 110; d++) {
        uint8_t raw[2] = {(uint8_t)(ORG[0] + d), ORG[1]};
        stick_process(&s, raw, ORG, 0, out);
        int o = out[0] - ORG[0];
        if (d <= 15) CHECK(o == 0, "dz %d -> %d", d, o);
        if (d >= 100) CHECK(o == d, "dz full %d -> %d", d, o);
        CHECK(o - prev >= 0 && o - prev <= 2, "dz step at %d: %d -> %d", d, prev, o);
        prev = o;
    }

    // Snapback, at 1 ms and at 8 ms between readings, in all directions.
    for (int step = 1; step <= 8; step += 7) for (int deg = 0; deg < 360; deg += 15) {
        stick_cfg_t f = {0, 0, 35, 30};
        CHECK(stick_configure(&s, &f), "snap rejected");
        double a = deg * PI / 180, worst_raw = 0, worst_out = 0;
        for (int t = 0; t < 200; t += step) {
            double r = t < 50 ? 100 : 100 * exp(-(t - 50) / 12.0) * cos((t - 50) * PI / 14.0);
            uint8_t raw[2] = {clampb(ORG[0] + r * cos(a)), clampb(ORG[1] + r * sin(a))};
            stick_process(&s, raw, ORG, 1000u * t, out);
            double p = (out[0] - ORG[0]) * cos(a) + (out[1] - ORG[1]) * sin(a);
            if (-r > worst_raw) worst_raw = -r;
            if (-p > worst_out) worst_out = -p;
            if (t < 50) CHECK(p > 98, "held push changed");
        }
        CHECK(worst_out < 4, "snapback leak step %d deg %d: %.1f", step, deg, worst_out);
        if (step == 1) CHECK(worst_raw > 25, "test signal too weak %.1f", worst_raw);
    }

    // A real fast reversal is not held back once it is past the limit.
    stick_cfg_t f = {0, 0, 35, 30};
    stick_configure(&s, &f);
    for (int t = 0; t <= 60; t++) {
        double r = t < 20 ? 100 : t < 40 ? 100 - 10 * (t - 20) : -100;
        uint8_t raw[2] = {clampb(ORG[0] + r), ORG[1]};
        stick_process(&s, raw, ORG, 1000u * t, out);
        if (r <= -35) CHECK(out[0] == raw[0], "reversal delayed at %.0f", r);
    }
    // A slow return and small opposite tilt is never touched.
    stick_configure(&s, &f);
    for (int t = 0; t < 400; t++) {
        uint8_t raw[2] = {clampb(ORG[0] + 100 - t * 0.35), ORG[1]};
        stick_process(&s, raw, ORG, 1000u * t, out);
        CHECK(out[0] == raw[0], "slow move changed at %d", t);
    }
    // Rolling round the gate is never touched.
    stick_configure(&s, &f);
    for (int t = 0; t < 400; t++) {
        uint8_t raw[2] = {clampb(ORG[0] + 95 * cos(t * 0.2)), clampb(ORG[1] + 95 * sin(t * 0.2))};
        stick_process(&s, raw, ORG, 1000u * t, out);
        CHECK(!memcmp(raw, out, 2), "roll changed at %d", t);
    }

    // Nonsense is refused and the old settings stay.
    stick_cfg_t bad = worn(); bad.nx[2] = bad.ny[2] = 0;
    CHECK(!stick_configure(&s, &bad), "zero corner accepted");
    bad = worn(); bad.nx[1] = (int16_t)-bad.nx[1];
    CHECK(!stick_configure(&s, &bad), "swapped corner accepted");
    bad = worn(); bad.deadzone = 90;
    CHECK(!stick_configure(&s, &bad), "huge dead zone accepted");
    CHECK(s.cfg.snap_limit == 35, "bad config overwrote the good one");

    printf(fails ? "%d FAILED\n" : "all stick tests passed\n", fails);
    return fails != 0;
}
