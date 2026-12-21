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
  src/joybus.pio         GameCube protocol timing (RP2040 PIO)
  src/usb_descriptors.c  USB identity for each mode
devpage/index.html       browser test console
release/gc_adapter.uf2   ready-to-flash firmware
```

## Limits

- Wired controllers only. WaveBird wireless controllers aren't supported.
- The sticks calibrate when the controller is plugged in, so don't touch them while plugging it in.
