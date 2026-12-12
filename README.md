# Triforce desk lamp firmware

Firmware for an ESP32-C3 Super Mini driving a short WS2812B LED strip (two LEDs behind each Triforce piece) with two Cherry MX switches.
It's a PlatformIO project using the Arduino framework and FastLED.

## Wiring

| What | ESP32-C3 Super Mini pin | Notes |
|---|---|---|
| Strip DIN | GPIO 10 | through a 330 Ω series resistor, placed close to the board |
| Strip 5V | 5V | power comes from the USB-C port |
| Strip GND | GND | |
| Mode switch (left) | GPIO 3 → switch → GND | internal pull-up, active low |
| Light switch (right) | GPIO 4 → switch → GND | internal pull-up, active low |

The strip has 6 LEDs, 2 per piece. Each pair always shows the same color and acts as one light. Starting from the end wired to GPIO 10, the strip runs:

```
GPIO 10 ─[330Ω]─> LED0 LED1 ──> LED2 LED3 ──> LED4 LED5
                  LEFT/Nayru     TOP/Din       RIGHT/Farore
```

The pieces, seen from the front, are TOP = Din (red), LEFT = Nayru (blue) and RIGHT = Farore (green).
If you rewire the strip, change `STRIP_ORDER` in `config.h`. If you change how many LEDs light each piece, change `LEDS_PER_PIECE`.

## Build and flash

Install [PlatformIO](https://platformio.org/) (the VS Code extension or `pip install platformio`), then plug the board in over USB-C:

```sh
pio run -t upload        # build and flash the lamp firmware
pio device monitor       # serial log at 115200
```

The board uses its native USB (CDC). If an upload can't find the port, hold **BOOT**, tap **RESET**, release **BOOT** and upload again. Then press RESET once to start the new firmware.

All tunables are in [`include/config.h`](include/config.h): pins, timings, colors, brightness limits and animation parameters.

## First run: LED_TEST (color order and strip order)

The color order hasn't been checked on the real strip yet, so check it once. The same test also confirms the strip order:

```sh
pio run -e led_test -t upload && pio device monitor
```

The test build (`-DLED_TEST`) works on strip segments of 2 LEDs each, counted from the GPIO 10 end. It sends pure **red to segment 0**, **green to segment 1** and **blue to segment 2**. It prints which piece each segment should be behind, and logs every button press, so it also checks the switch wiring.

1. **Color order.** The default is `LED_COLOR_ORDER = GRB`, which is right for almost all WS2812B strips. If it's correct, Nayru shows red, Din green and Farore blue. If not, set `LED_COLOR_ORDER = RGB` and run the test again. The colors you then see on segments 0, 1 and 2, in that order, spell the correct setting. For example, green / red / blue means `GRB`.
2. **Strip order.** Tap either button to light one segment at a time in white, so this works even before the colors are right. The serial log says which piece should light up. If a different one does, fix `STRIP_ORDER`.
3. Flash the normal firmware with `pio run -t upload`.

## Controls

A **tap** is a press released before 450 ms. A **hold** is a press of 450 ms or longer. Taps act as soon as you release.

| Button | Action | Lamp on | Lamp off |
|---|---|---|---|
| Light (right) | Tap | Fade off (300 ms) | Fade on (300 ms) |
| Light (right) | Hold | Dim smoothly while held (2.5 s from min to max, gamma-corrected). The direction alternates each hold: from max it goes down, from min it goes up. It blinks once at the end of the range. | Turns on at minimum and ramps up |
| Mode (left) | Tap | Next scene (400 ms crossfade) | Turns on to the current scene (doesn't advance) |
| Mode (left) | Hold | Switches the current scene between still and animated, with a confirmation pulse. Remembered per scene. | Turns on |
| Both | Hold 3 s | Starts a 30-minute sleep timer (two soft blinks), then fades off over 60 s | Turns on and starts the timer |
| Any | Press | Cancels the sleep timer | |

If you press a button while the sleep fade-out is already running, the press only cancels the fade and brings the lamp back. It doesn't also toggle or change the scene.
Once both buttons are down, neither one fires its own tap or hold action until you release it.

## Scenes

| # | Scene | Still | Animated |
|---|---|---|---|
| 1 | Goddesses | Din red, Nayru blue, Farore green | Each piece breathes (4 s, gentle), 120° apart, so the glow travels clockwise |
| 2 | Golden Triforce | Warm gold | A subtle glint drifts from piece to piece |
| 3 | Sacred Flame | Warm amber (cozy or night light) | Independent candle flicker on each piece (smoothed noise) |
| 4 | Spectrum | Freezes the current hues, so you can "pick" a color | The hues, 120° apart, drift around the wheel (60 s per cycle) |

## Power-up and persistence

- At power-up the lamp always turns on. Din, Nayru and Farore light up one at a time, all three flash gold, and the lamp fades into the saved scene at the saved brightness. This takes about 2.7 s.
- These settings are saved to NVS: scene, brightness, still/animated per scene, and the Spectrum hue (so a color you picked survives unplugging).
  A save happens only when something changed, 3 s have passed since the last button press or release, and no button is held. The on/off state and the sleep timer aren't saved.

## Notes on low brightness

- Colors are computed in float and rounded to 8 bits only once, at the very end. White balance is applied in that same float step (`WHITE_BALANCE_*`), not through FastLED's 8-bit correction. FastLED dithering is off (`LED_DITHER`), so dim levels don't flicker.
- `BRI_MIN = 0.20` (perceptual) is about 7/255 PWM on a full channel. That's a dim glow that keeps a sensible hue and stays lit through the breathing and flicker dips.
  WS2812 PWM is 8-bit, so near the bottom of the range each step is coarse. Raising `BRI_MIN` gives smoother animations at the low end. For a night light, Sacred Flame **still** at minimum looks steadiest.
- FastLED's power limiter is set to 5 V / 300 mA as a safety net (`LED_MAX_MILLIAMPS`).

## Serial log

At 115200 baud the log shows button edges, taps and holds, scene and variant changes, on/off, dimming start and stop and limits, sleep timer events, and NVS saves, for example:

```
[   12.345] LIGHT down
[   12.802] LIGHT hold
[   12.802] Dimming DOWN from 0.80
[   14.100] LIGHT up
[   14.100] Dimming stopped (released) at 0.40
[   17.100] Saved to NVS: scene 1, brightness 0.40, animated mask 0xF, hue 0.000
```

## Project layout

```
platformio.ini     envs: triforce (default), led_test
include/config.h   all tunables
src/main.cpp       state machine, input handling, render pipeline, intro, LED_TEST
src/button.h       debounced button with tap/hold/suppress
src/scenes.*       the four scenes
src/rgbf.h         float color helpers, gamma
src/storage.*      NVS persistence
```
