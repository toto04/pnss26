// =============================================================================
//  config.h - every tunable of the Triforce lamp lives here.
//
//  Units: times in milliseconds, colors as 8-bit RGB as they should appear at
//  full brightness, brightness "levels" are PERCEPTUAL (0 = off, 1 = max; the
//  firmware applies the gamma curve, so 0.5 looks like half as bright).
// =============================================================================
#pragma once

#include <Arduino.h>
#include <FastLED.h>

// ---------------------------------------------------------------- hardware --
constexpr uint8_t PIN_LED_DATA    = 10;   // strip DIN (through 330 ohm)
constexpr uint8_t PIN_BTN_MODE    = 3;    // left switch, to GND
constexpr uint8_t PIN_BTN_LIGHT   = 4;    // right switch, to GND

// The three Triforce pieces, as seen from the front.
enum Piece : uint8_t {
  PIECE_DIN    = 0,   // TOP   - power
  PIECE_NAYRU  = 1,   // LEFT  - wisdom
  PIECE_FARORE = 2,   // RIGHT - courage
  PIECE_COUNT  = 3
};

// LED strip: each piece is lit by a segment of LEDS_PER_PIECE consecutive
// LEDs that always show the same color (they behave as one light).
constexpr uint8_t LEDS_PER_PIECE  = 2;

// Order of the segments along the strip, starting at the end wired to
// GPIO 10: left (Nayru) -> top (Din) -> right (Farore).
constexpr Piece STRIP_ORDER[PIECE_COUNT] = { PIECE_NAYRU, PIECE_DIN, PIECE_FARORE };

constexpr uint8_t NUM_LEDS        = LEDS_PER_PIECE * PIECE_COUNT;

// >>> NOT VERIFIED ON THE HARDWARE - run the led_test env to find out. <<<
// Wire color order of the strip LEDs. WS2812B/SMD strips are almost always GRB.
constexpr EOrder LED_COLOR_ORDER  = GRB;

// Power limiter (safety net, FastLED scales everything down if exceeded).
constexpr uint8_t  LED_VOLTS          = 5;
constexpr uint32_t LED_MAX_MILLIAMPS  = 300;

// Per-channel white balance of LED + diffuser, applied in float before the
// 8-bit conversion (FastLED's own correction would add another rounding step).
constexpr float WHITE_BALANCE_R = 1.00f;
constexpr float WHITE_BALANCE_G = 1.00f;
constexpr float WHITE_BALANCE_B = 1.00f;

// FastLED temporal dithering. Off: with few LEDs at low levels it flickers.
constexpr bool LED_DITHER         = false;

// ------------------------------------------------------------------ timing --
constexpr uint32_t FRAME_MS          = 10;     // render period (100 Hz)
constexpr uint32_t DEBOUNCE_MS       = 20;     // input must be stable this long
constexpr uint32_t HOLD_MS           = 450;    // press >= this is a HOLD
constexpr uint32_t COMBO_HOLD_MS     = 3000;   // both buttons -> sleep timer

constexpr uint32_t ON_OFF_FADE_MS    = 300;    // light tap fade in/out
constexpr uint32_t SCENE_XFADE_MS    = 400;    // mode tap crossfade
constexpr uint32_t VARIANT_XFADE_MS  = 400;    // still <-> animated crossfade
constexpr uint32_t DIM_RAMP_MS       = 2500;   // min -> max while holding

constexpr uint32_t SLEEP_TIMER_MS    = 30UL * 60UL * 1000UL;   // 30 min
constexpr uint32_t SLEEP_FADE_MS     = 60UL * 1000UL;          // final fade

constexpr uint32_t SAVE_IDLE_MS      = 3000;   // NVS write delay after input

// -------------------------------------------------------------- brightness --
constexpr float GAMMA            = 2.2f;   // perceptual -> LED PWM
constexpr float BRI_MIN          = 0.20f;  // dim glow, never off (~7/255 PWM)
constexpr float BRI_MAX          = 1.00f;
constexpr float BRI_DEFAULT      = 0.60f;  // used when NVS is empty

// Feedback effects (perceptual).
constexpr uint32_t LIMIT_BLINK_MS     = 220;   // dip when the ramp hits min/max
constexpr float    LIMIT_BLINK_DEPTH  = 0.70f; // fraction of level removed
constexpr uint32_t VARIANT_PULSE_MS   = 400;   // still/animated confirm pulse
constexpr float    VARIANT_PULSE_AMT  = 0.25f; // swell up by this much
constexpr uint32_t SLEEP_BLINK_MS     = 600;   // each of the two soft blinks
constexpr float    SLEEP_BLINK_DEPTH  = 0.55f;

// ------------------------------------------------------------------ colors --
struct Rgb8 { uint8_t r, g, b; };

// Scene 1 - Goddesses
constexpr Rgb8 COLOR_DIN          = { 255,  10,   0 };   // power, red
constexpr Rgb8 COLOR_NAYRU        = {   0,  50, 255 };   // wisdom, blue
constexpr Rgb8 COLOR_FARORE       = {  10, 200,  20 };   // courage, green
// Scene 2 - Golden Triforce
constexpr Rgb8 COLOR_GOLD         = { 255, 150,  18 };
constexpr Rgb8 COLOR_GOLD_GLINT   = { 255, 205, 110 };   // shimmer highlight
// Scene 3 - Sacred Flame
constexpr Rgb8 COLOR_FLAME        = { 255,  95,   8 };

// --------------------------------------------------------------- animation --
// Goddesses: breathing
constexpr uint32_t BREATH_PERIOD_MS   = 4000;
constexpr float    BREATH_DEPTH       = 0.30f;   // perceptual dip at the trough

// Golden: shimmer highlight travelling Din -> Farore -> Nayru (clockwise)
constexpr uint32_t SHIMMER_PERIOD_MS  = 7000;    // one lap of the triangle
constexpr float    SHIMMER_DEPTH      = 0.18f;   // brightness gain at highlight
constexpr float    SHIMMER_GLINT      = 0.35f;   // mix toward COLOR_GOLD_GLINT

// Sacred Flame: smoothed value noise, two octaves per piece
constexpr uint32_t FLAME_SLOW_MS      = 450;     // lattice spacing, slow sway
constexpr uint32_t FLAME_FAST_MS      = 110;     // lattice spacing, flicker
constexpr float    FLAME_FAST_WEIGHT  = 0.40f;
constexpr float    FLAME_DEPTH        = 0.35f;   // perceptual dip at full noise
constexpr float    FLAME_REDDEN       = 0.25f;   // green drop when dim (redder)

// Spectrum
constexpr uint32_t SPECTRUM_CYCLE_MS  = 60000;   // one trip around the wheel

// Defaults for the per-scene still/animated choice (until saved to NVS).
// Order: Goddesses, Golden, Flame, Spectrum.
constexpr bool DEFAULT_ANIMATED[4]    = { true, true, true, true };

// ------------------------------------------------------------------- intro --
constexpr uint32_t INTRO_PIECE_STEP_MS  = 450;   // Din, Nayru, Farore start
constexpr uint32_t INTRO_PIECE_FADE_MS  = 300;
constexpr uint32_t INTRO_FLASH_AT_MS    = 1500;  // all pieces go gold
constexpr uint32_t INTRO_FLASH_RISE_MS  = 150;
constexpr uint32_t INTRO_BLEND_AT_MS    = 1900;  // start fading into the scene
constexpr uint32_t INTRO_BLEND_MS       = 800;   // intro ends at 2700 ms
constexpr float    INTRO_LEVEL          = 0.60f;
constexpr float    INTRO_FLASH_LEVEL    = 0.90f;

// ------------------------------------------------------------------ led test --
constexpr uint8_t  LED_TEST_VALUE       = 160;   // channel value for R/G/B
constexpr uint32_t LED_TEST_REPRINT_MS  = 5000;
