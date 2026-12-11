# Triforce desk lamp firmware

Firmware for an ESP32-C3 Super Mini driving three WS2812D LEDs, one behind each Triforce piece, with two Cherry MX switches.
It's a PlatformIO project using the Arduino framework and FastLED.

## Wiring

| What | ESP32-C3 Super Mini pin | Notes |
|---|---|---|
| WS2812D chain DIN | GPIO 10 | through a 330 Ω series resistor |
| WS2812D VDD | 5V | power comes from the USB-C port |
| WS2812D GND | GND | |
| Mode switch (left) | GPIO 3 → switch → GND | internal pull-up, active low |
| Light switch (right) | GPIO 4 → switch → GND | internal pull-up, active low |

The LEDs are chained DIN → DOUT. The pieces, seen from the front, are TOP = Din (red), LEFT = Nayru (blue) and RIGHT = Farore (green).

## Build and flash

Install [PlatformIO](https://platformio.org/) (the VS Code extension or `pip install platformio`), then plug the board in over USB-C:

```sh
pio run -t upload        # build and flash the lamp firmware
pio device monitor       # serial log at 115200
```

The board uses its native USB (CDC). If an upload can't find the port, hold **BOOT**, tap **RESET**, release **BOOT** and upload again. Then press RESET once to start the new firmware.

All tunables are in [`include/config.h`](include/config.h): pins, timings, colors, brightness limits and animation parameters.

## First run: LED_TEST (color order and chain order)

The color order and the chain order haven't been checked on the real hardware yet. Check them once:

```sh
pio run -e led_test -t upload && pio device monitor
```

The test build (`-DLED_TEST`) sends pure **red to LED 0**, **green to LED 1** and **blue to LED 2**. LED 0 is the first LED after GPIO 10. The test prints instructions to the serial monitor and logs every button press, so it also checks the switch wiring.

1. **Color order.** With the default `LED_COLOR_ORDER = RGB`, read the colors you actually see on LEDs 0, 1 and 2. In that order, they spell the correct setting. For example, green / red / blue means `GRB`.
   Set `LED_COLOR_ORDER` in `config.h`. When it's correct, the test shows red, green and blue in that order.
2. **Chain order.** Tap either button to step through "only LED 0", "only LED 1" and "only LED 2". Each lights white, so this works even before the colors are right. Note which piece lights up each time, then set
   `PIECE_TO_LED = { LED behind TOP/Din, LED behind LEFT/Nayru, LED behind RIGHT/Farore }`.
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
