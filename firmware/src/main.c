// GameCube controller -> USB adapter for RP2040-Zero.
//
// Works like the Mayflash PC / Wii U switch, but with a push button:
//   Switch mode (red LED)  : acts like the official GameCube adapter -> Switch, also Dolphin/Slippi
//   PC mode     (blue LED) : acts like a normal USB gamepad          -> PC games, Steam
//   Dev mode    (both LEDs): USB serial readout for testing the wiring
//
// Button:
//   press                         -> swap Switch <-> PC (saved, adapter restarts)
//   hold 2 s (or while plugging in) -> dev mode
//   in dev mode: press            -> leave dev mode
//   in dev mode: hold 1.5 s       -> firmware update drive (RPI-RP2)
//
// LEDs: solid = controller connected, red/blue alternating = no controller.
// See HAVE_BLUE_LED for the red-only patterns.

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "tusb.h"

#include "adapter.h"
#include "gc_controller.h"

// ---- Pins (RP2040-Zero GPIO numbers) --------------------------------
#define PIN_GC_DATA   0   // GameCube data (red wire) + 1k pull-up to 3.3 V
#define PIN_BUTTON    1   // button to GND
#define PIN_LED_RED   2   // Switch mode
#define PIN_LED_BLUE  3   // PC mode

// Set to 1 once the blue LED is replaced. With 0, the red LED alone shows every state:
//   solid = Switch, double blink = PC, on with a short dip = dev, even blink = no controller.
#define HAVE_BLUE_LED     0

#define LONG_PRESS_MS     1500  // dev mode: hold this long for the firmware update drive
#define DEV_HOLD_MS       2000  // Switch/PC mode: hold this long to enter dev mode
#define DEV_MODE_MAGIC    0xDE7C0DE5u
#define TRIGGER_THRESHOLD 85    // analog trigger travel that counts as ZL/ZR in PC mode

adapter_mode_t g_mode = MODE_SWITCH;

static gc_state_t s_pad;
static bool s_rumble;

// ---- Mode storage in the last flash sector ---------------------------
#define SETTINGS_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define SETTINGS_MAGIC  0x47434144u  // "GCAD"

typedef struct {
    uint32_t magic;
    uint32_t mode;
} settings_t;

static adapter_mode_t settings_load(void) {
    const settings_t *s = (const settings_t *)(XIP_BASE + SETTINGS_OFFSET);
    if (s->magic == SETTINGS_MAGIC && s->mode <= MODE_PC) return (adapter_mode_t)s->mode;
    return MODE_SWITCH;
}

static void settings_save(adapter_mode_t mode) {
    static uint8_t page[FLASH_PAGE_SIZE];
    memset(page, 0xFF, sizeof page);
    settings_t s = {SETTINGS_MAGIC, (uint32_t)mode};
    memcpy(page, &s, sizeof s);
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET, page, FLASH_PAGE_SIZE);
    restore_interrupts(ints);
}

static inline uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

// ---- Switch mode: official-adapter style report ----------------------
static void send_switch_report(void) {
    uint8_t r[36];  // 4 ports x 9 bytes (report ID 0x21 is prepended by TinyUSB)
    memset(r, 0, sizeof r);
    for (int port = 0; port < 4; port++) r[port * 9] = 0x04;  // "no controller, 5 V present"

    if (s_pad.connected) {
        const uint8_t *g = s_pad.raw;
        r[0] = 0x14;                                            // wired controller + 5 V for rumble
        r[1] = (g[0] & 0x0F) | ((g[1] & 0x0F) << 4);            // A B X Y, Left Right Down Up
        r[2] = ((g[0] >> 4) & 0x01) | ((g[1] >> 3) & 0x0E);   // Start, Z, R, L
        memcpy(&r[3], &g[2], 6);                                // sticks + triggers
    }
    tud_hid_report(0x21, r, sizeof r);
}

// ---- PC mode: gamepad report -----------------------------------------
static uint8_t scale_axis(uint8_t raw, uint8_t origin, bool invert) {
    int v = ((int)raw - (int)origin) * 127 / 100;  // GC sticks reach roughly +/-100
    if (invert) v = -v;
    v += 128;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    return (uint8_t)v;
}

static uint8_t make_hat(bool up, bool down, bool left, bool right) {
    if (up && right) return 1;
    if (down && right) return 3;
    if (down && left) return 5;
    if (up && left) return 7;
    if (up) return 0;
    if (right) return 2;
    if (down) return 4;
    if (left) return 6;
    return SW_HAT_NEUTRAL;
}

static void send_pc_report(void) {
    sw_report_t r = {0, SW_HAT_NEUTRAL, 128, 128, 128, 128, 0};

    if (s_pad.connected) {
        const uint8_t *g = s_pad.raw;
        const uint8_t *o = s_pad.origin;
        bool a = g[0] & 0x01, b = g[0] & 0x02, x = g[0] & 0x04, y = g[0] & 0x08, start = g[0] & 0x10;
        bool dl = g[1] & 0x01, dr = g[1] & 0x02, dd = g[1] & 0x04, du = g[1] & 0x08;
        bool z = g[1] & 0x10, rd = g[1] & 0x20, ld = g[1] & 0x40;
        bool l = ld || ((int)g[6] - o[4] > TRIGGER_THRESHOLD);
        bool rr = rd || ((int)g[7] - o[5] > TRIGGER_THRESHOLD);

        if (a) r.buttons |= SW_A;
        if (b) r.buttons |= SW_B;
        if (x) r.buttons |= SW_X;
        if (y) r.buttons |= SW_Y;
        if (z) r.buttons |= SW_R;
        if (l) r.buttons |= SW_ZL;
        if (rr) r.buttons |= SW_ZR;

        // Start + D-pad combos for buttons a GameCube pad doesn't have.
        if (start && (du || dd || dl || dr)) {
            if (du) r.buttons |= SW_HOME;
            if (dd) r.buttons |= SW_MINUS;
            if (dl) r.buttons |= SW_CAPTURE;
            if (dr) r.buttons |= SW_L;
        } else {
            if (start) r.buttons |= SW_PLUS;
            r.hat = make_hat(du, dd, dl, dr);
        }

        r.lx = scale_axis(g[2], o[0], false);
        r.ly = scale_axis(g[3], o[1], true);   // GameCube: up = bigger, USB: up = smaller
        r.rx = scale_axis(g[4], o[2], false);
        r.ry = scale_axis(g[5], o[3], true);
    }
    tud_hid_report(0, &r, sizeof r);
}

// ---- TinyUSB HID callbacks -------------------------------------------
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen) {
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize) {
    (void)instance; (void)report_type;
    if (g_mode != MODE_SWITCH) return;

    // Depending on the TinyUSB version the report ID is passed separately or as buffer[0].
    uint8_t id = report_id;
    if (id == 0 && bufsize > 0) {
        id = buffer[0];
        buffer++;
        bufsize--;
    }
    if (id == 0x11 && bufsize >= 1) {
        s_rumble = buffer[0] & 0x01;  // port 1 rumble on/off
    }
}

void tud_umount_cb(void) { s_rumble = false; }
void tud_suspend_cb(bool remote_wakeup_en) { (void)remote_wakeup_en; s_rumble = false; }

// ---- Dev mode: text readout over USB serial --------------------------
// Two output formats:
//   data lines (default, 50 per second) for the dev page:
//     @{"c":1,"raw":"<8 bytes hex>","o":"<6 bytes hex>","rb":0,"ok":123,"fail":0,"us":330,"m":"switch"}
//   text lines (10 per second) for a plain serial terminal; toggle with 't'.
// Commands (single characters):
//   r toggle rumble, 1 rumble on, 0 rumble off, t text/data output,
//   w save Switch mode, p save PC mode, x leave dev mode, b firmware update drive
static void reboot(void);

static void dev_task(void) {
    static uint32_t last_print = 0;
    static bool text_mode = false;
    static adapter_mode_t saved_mode = MODE_SWITCH;
    static bool saved_loaded = false;
    if (!saved_loaded) {
        saved_mode = settings_load();
        saved_loaded = true;
    }

    while (tud_cdc_available()) {
        int c = tud_cdc_read_char();
        switch (c) {
            case 'r': case 'R': s_rumble = !s_rumble; break;
            case '1': s_rumble = true; break;
            case '0': s_rumble = false; break;
            case 't': case 'T': text_mode = !text_mode; break;
            case 'w': case 'W': saved_mode = MODE_SWITCH; settings_save(saved_mode); break;
            case 'p': case 'P': saved_mode = MODE_PC; settings_save(saved_mode); break;
            case 'x': case 'X': reboot(); break;
            case 'b': case 'B':
                gpio_put(PIN_LED_RED, 1);
                gpio_put(PIN_LED_BLUE, 1);
                reset_usb_boot(0, 0);
                break;
            default: break;
        }
    }

    const uint32_t t = now_ms();
    if (t - last_print < (text_mode ? 100u : 20u) || !tud_cdc_connected() ||
        tud_cdc_write_available() < 200) {
        return;
    }
    last_print = t;

    char line[200];
    if (!text_mode) {
        const uint8_t *g = s_pad.raw;
        const uint8_t *o = s_pad.origin;
        snprintf(line, sizeof line,
                 "@{\"c\":%d,\"raw\":\"%02x%02x%02x%02x%02x%02x%02x%02x\","
                 "\"o\":\"%02x%02x%02x%02x%02x%02x\",\"rb\":%d,\"ok\":%lu,\"fail\":%lu,"
                 "\"us\":%u,\"m\":\"%s\"}\r\n",
                 s_pad.connected ? 1 : 0, g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7],
                 o[0], o[1], o[2], o[3], o[4], o[5], s_rumble ? 1 : 0,
                 (unsigned long)s_pad.polls_ok, (unsigned long)s_pad.polls_failed,
                 s_pad.last_poll_us, saved_mode == MODE_PC ? "pc" : "switch");
    } else if (!s_pad.connected) {
        snprintf(line, sizeof line,
                 "NO CONTROLLER - check the red data wire, the 1k pull-up and 3.3 V\r\n");
    } else {
        const uint8_t *g = s_pad.raw;
        snprintf(line, sizeof line,
                 "%s%s%s%s%s%s%s%s%s%s%s%s | stick %3u,%3u  C %3u,%3u  L %3u  R %3u | rumble %s"
                 "  (r rumble, b update, t data)\r\n",
                 (g[0] & 0x01) ? "A " : ". ", (g[0] & 0x02) ? "B " : ". ",
                 (g[0] & 0x04) ? "X " : ". ", (g[0] & 0x08) ? "Y " : ". ",
                 (g[0] & 0x10) ? "St " : ".  ", (g[1] & 0x10) ? "Z " : ". ",
                 (g[1] & 0x40) ? "L " : ". ", (g[1] & 0x20) ? "R " : ". ",
                 (g[1] & 0x08) ? "^" : ".", (g[1] & 0x04) ? "v" : ".",
                 (g[1] & 0x01) ? "<" : ".", (g[1] & 0x02) ? ">" : ".",
                 g[2], g[3], g[4], g[5], g[6], g[7], s_rumble ? "ON" : "off");
    }
    tud_cdc_write_str(line);
    tud_cdc_write_flush();
}

// ---- Button + LEDs ---------------------------------------------------
static void set_leds(bool red, bool blue) {
    gpio_put(PIN_LED_RED, red);
    gpio_put(PIN_LED_BLUE, blue);
}

static void reboot(void) {
    watchdog_reboot(0, 0, 0);
    while (true) tight_loop_contents();
}

static void swap_mode(void) {
    adapter_mode_t next = (g_mode == MODE_SWITCH) ? MODE_PC : MODE_SWITCH;
    settings_save(next);
#if HAVE_BLUE_LED
    for (int i = 0; i < 3; i++) {  // flash the new mode's LED
        set_leds(next == MODE_SWITCH, next == MODE_PC);
        sleep_ms(150);
        set_leds(false, false);
        sleep_ms(150);
    }
#else
    // Red only: one long flash = Switch, two short flashes = PC
    set_leds(false, false);
    sleep_ms(250);
    if (next == MODE_SWITCH) {
        set_leds(true, false); sleep_ms(700);
    } else {
        for (int i = 0; i < 2; i++) { set_leds(true, false); sleep_ms(150); set_leds(false, false); sleep_ms(150); }
    }
    set_leds(false, false);
    sleep_ms(250);
#endif
    reboot();
}

static void enter_dev_mode(void) {
    for (int i = 0; i < 6; i++) {  // quick flicker = going into dev mode
        set_leds(i % 2 == 0, i % 2 == 0);
        sleep_ms(80);
    }
    watchdog_hw->scratch[0] = DEV_MODE_MAGIC;  // survives the restart, tells main() to start in dev mode
    reboot();
}

static void button_task(void) {
    static bool armed = false, down = false, long_done = false;
    static uint32_t t_down = 0, t_change = 0;
    const uint32_t t = now_ms();
    const bool pressed = !gpio_get(PIN_BUTTON);

    // Ignore the button until it has been released once (it is held to enter dev mode).
    if (!armed) {
        if (!pressed) {
            armed = true;
            t_change = t;
        }
        return;
    }

    if (pressed != down && t - t_change > 25) {  // debounce
        t_change = t;
        down = pressed;
        if (down) {
            t_down = t;
            long_done = false;
        } else if (!long_done) {
            if (g_mode == MODE_DEV) reboot();  // short press in dev mode: back to Switch/PC mode
            else swap_mode();                  // short press: swap Switch <-> PC
        }
    }

    if (down && !long_done) {
        if (g_mode == MODE_DEV && t - t_down >= LONG_PRESS_MS) {
            long_done = true;
            set_leds(true, true);
            reset_usb_boot(0, 0);  // shows up as the RPI-RP2 drive for a firmware update
        } else if (g_mode != MODE_DEV && t - t_down >= DEV_HOLD_MS) {
            long_done = true;
            enter_dev_mode();
        }
    }
}

// Red-LED blink patterns (they work even without the blue LED)
static bool blink_even(uint32_t t)   { return (t / 300) % 2; }                       // no controller
static bool blink_double(uint32_t t) { uint32_t p = t % 1200; return p < 120 || (p >= 240 && p < 360); }
static bool blink_dip(uint32_t t)    { return (t % 1000) < 850; }                     // on, short dip

static void led_task(void) {
    const uint32_t t = now_ms();
    if (!s_pad.connected) {
        bool phase = blink_even(t);  // red/blue alternating = no controller
        set_leds(phase, !phase);
        return;
    }
#if HAVE_BLUE_LED
    set_leds(g_mode == MODE_SWITCH || g_mode == MODE_DEV,
             g_mode == MODE_PC || g_mode == MODE_DEV);
#else
    switch (g_mode) {
        case MODE_SWITCH: set_leds(true, false); break;              // solid
        case MODE_PC:     set_leds(blink_double(t), true); break;    // double blink
        default:          set_leds(blink_dip(t), true); break;       // on with a short dip
    }
#endif
}

// ---- Main ------------------------------------------------------------
int main(void) {
    gpio_init(PIN_LED_RED);
    gpio_set_dir(PIN_LED_RED, GPIO_OUT);
    gpio_init(PIN_LED_BLUE);
    gpio_set_dir(PIN_LED_BLUE, GPIO_OUT);
    gpio_init(PIN_BUTTON);
    gpio_set_dir(PIN_BUTTON, GPIO_IN);
    gpio_pull_up(PIN_BUTTON);
    sleep_ms(20);

    const bool dev_requested = watchdog_hw->scratch[0] == DEV_MODE_MAGIC;
    watchdog_hw->scratch[0] = 0;
    g_mode = (dev_requested || !gpio_get(PIN_BUTTON)) ? MODE_DEV : settings_load();

    gc_init(PIN_GC_DATA);
    tusb_init();

    uint32_t last_poll_us = 0;
    while (true) {
        tud_task();

        const uint32_t now = time_us_32();
        bool due;
        if (g_mode == MODE_DEV) {
            due = (now - last_poll_us >= 5000);  // 200 Hz is plenty for a readout
        } else if (tud_mounted() && !tud_suspended()) {
            due = tud_hid_ready() && (now - last_poll_us >= 900);  // ~1000 Hz
        } else {
            due = (now - last_poll_us >= 10000);  // no host yet: just watch the controller
        }

        if (due) {
            last_poll_us = now;
            gc_update(&s_pad, s_rumble && g_mode != MODE_PC);
            if (g_mode != MODE_DEV && tud_hid_ready()) {
                if (g_mode == MODE_SWITCH) send_switch_report();
                else send_pc_report();
            }
        }

        if (g_mode == MODE_DEV) dev_task();
        button_task();
        led_task();
    }
}
