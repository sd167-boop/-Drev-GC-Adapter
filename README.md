# drev-gc-adapter

A DIY GameCube controller adapter for **Nintendo Switch** and **PC**, built on a **Waveshare RP2040-Zero**.

It works like a Mayflash adapter, but a single button swaps the modes instead of a slide switch.

| Mode | LED | Acts like | Use it for |
|---|---|---|---|
| **Switch** | 🔴 Red | The official GameCube adapter | Smash Ultimate on Switch, Dolphin / Slippi on PC (with rumble) |
| **PC** | 🔵 Blue | A standard USB gamepad | PC games, Steam (also any Switch game, without rumble) |
| **Dev** | 🔴 + 🔵 | A USB serial port | Live testing with the [dev page](#dev-page) |

---

## Hardware

- 1 × Waveshare RP2040-Zero
- 1 × female GameCube controller port
- 1 × 1 kΩ resistor (data pull-up)
- 1 × 10 µF capacitor (5 V rumble supply)
- 1 × push button
- 1 × red LED and 1 × blue LED, each with a resistor
- Perfboard and wire

### Wiring

```
GameCube port            RP2040-Zero
─────────────            ───────────
White   5 V (rumble) ─── 5V
Green   3.3 V        ─── 3V3
Black   GND          ─┬─ GND
Blue    GND          ─┘
Red     Data         ─┬─ GP0
                      └─ 1 kΩ ── 3V3

10 µF capacitor   5V ── GND   (stripe / – side to GND)
Button            GP1 ── button ── GND
Red LED           GP2 ── resistor ── LED ── GND
Blue LED          GP3 ── resistor ── LED ── GND
```

> ⚠️ Wire colours vary between cables, so check each pin with a multimeter. Never let 5 V reach the Data line.

---

## Flashing

1. Download [`release/gc_adapter.uf2`](release/gc_adapter.uf2).
2. Hold **BOOT** on the RP2040-Zero and plug it into your computer. A drive called `RPI-RP2` appears.
3. Drag the `.uf2` file onto that drive. The adapter restarts in Switch mode.

---

## Usage

### Button

| Action | Result |
|---|---|
| Press | Swap Switch ↔ PC (saved; the adapter restarts) |
| Hold 2 s | Enter dev mode |
| Press (in dev mode) | Leave dev mode |
| Hold 1.5 s (in dev mode) | Firmware update drive (`RPI-RP2`) |

### LEDs

| Two LEDs (`HAVE_BLUE_LED 1`) | Red only (`HAVE_BLUE_LED 0`) | Meaning |
|---|---|---|
| Red | Solid | Switch mode |
| Blue | Double blink | PC mode |
| Red + blue | On with a short dip | Dev mode |
| Red ↔ blue alternating | Even blink | No controller detected |

The current release is built for **red only**. Set `HAVE_BLUE_LED` in [`firmware/src/main.c`](firmware/src/main.c) to `1` and rebuild once the blue LED is fitted.

### Switch mode

- **Switch:** plug into the dock. Smash Ultimate detects a GameCube controller on port 1.
- **Dolphin / Slippi:** install the WinUSB driver once. Run [Zadig](https://zadig.akeo.ie/), choose *Options → List All Devices*, select `057E 0337`, and install WinUSB. Then set *Controllers → Port 1 → GameCube Adapter for Wii U*.

### PC mode

| GameCube | Gamepad |
|---|---|
| A / B / X / Y | A / B / X / Y |
| Z | R |
| L / R (full press) | ZL / ZR |
| Start | + |
| Start + D-pad ↑ / ↓ / ← / → | Home / − / Capture / L |
| Control stick / C-stick | Left stick / right stick |

---

## Stick calibrator

[`calibrator/index.html`](calibrator/index.html) fixes off-center sticks, uneven range and snapback. The corrections run on the adapter itself, so they work on the Switch, in Dolphin and in PC games.

1. Open the page in **Chrome or Edge**, put the adapter in dev mode (hold the button for 2 s), and click **Connect adapter**.
2. Click **Calibrate** and follow the three steps: let go, roll around the rim, then flick and release.
3. Fine-tune the dead zone and snapback filter if you like, then click **Save to adapter**.

- **Center and range:** the resting position becomes the exact center, and all eight gate corners reach full tilt.
- **Center dead zone:** movement inside the circle counts as centered. Tilt ramps up from zero at its edge, so there is no jump.
- **Snapback filter:** after a fast release, small movement past the center is held at zero for a few milliseconds. A real push the other way passes the limit and goes straight through.

The settings belong to one controller. Recalibrate, or click **Reset stick**, when you plug in a different one. **Try the demo** runs the page without an adapter.

---

## Dev page

[`devpage/index.html`](devpage/index.html) is a single-file test console. Open it in **Chrome or Edge**, put the adapter in dev mode (hold the button for 2 s), then click **Connect adapter**.

It shows:

- **Live view:** the buttons, sticks and analog triggers as they move.
- **Stick plots:** an 8-direction range test.
- **Signal health:** good and failed reads, poll time and update rate.
- **Tests:** rumble, choosing which mode to boot into, and firmware update mode.
- **Checklist:** every input, ticked off once it has worked.
- **Raw data:** the bytes the controller sends, bit by bit.

A **Demo** button runs the page on simulated data, so you can try it without the adapter.

---

## Latency test

[`latency-test/index.html`](latency-test/index.html) compares this adapter with another one, such as a Mayflash, and produces a report you can screenshot.

1. Put both adapters in **PC mode** and open the page in **Chrome or Edge**.
2. For each adapter: click **Connect & test**, pick the adapter, and spin the control stick in circles for 10 seconds.
3. Click **Screenshot mode** for a clean report.

The page measures how often each adapter delivers **fresh** controller data. It reports the average added delay, the worst-case gap, the update rate and jitter, with charts and a plain-English verdict. Results are saved in the browser, and **Export results** downloads them as JSON.

---

## Building

Install VS Code with the **Raspberry Pi Pico** extension. Choose *Import Project* on the `firmware` folder (SDK 2.1.1 or newer), then click *Compile*.

Or, with the Pico SDK installed:

```sh
cd firmware
cmake -S . -B build -G Ninja
cmake --build build
```

## Project layout

```
firmware/
  src/main.c             modes, button, LEDs, report mapping, dev mode
  src/gc_controller.c    GameCube controller polling
  src/stick.c            stick calibration, dead zone, snapback filter
  test/test_stick.c      tests for stick.c, run on a computer
  src/joybus.pio         GameCube protocol timing (RP2040 PIO)
  src/usb_descriptors.c  USB identity for each mode
calibrator/index.html    stick calibration, dead zones and snapback
devpage/index.html       browser test console
latency-test/index.html  adapter latency comparison report
release/gc_adapter.uf2   ready-to-flash firmware
```

## Limits

- Wired controllers only. WaveBird wireless controllers aren't supported.
- Sticks you haven't calibrated take their center from the moment the controller is plugged in, so don't touch them while plugging it in.
