// =============================================================================
//  Triforce desk lamp - ESP32-C3 Super Mini, WS2812B strip (2 LEDs per piece),
//  2 MX switches.
//
//  main.cpp: LED output, lamp state machine, input handling, intro, sleep
//  timer, save policy, and the LED_TEST hardware check.
//
//  Everything is non-blocking: loop() polls the buttons on every pass and
//  renders a frame every FRAME_MS (100 Hz). There is no delay() anywhere.
//
//  Render pipeline (all float, quantised once at the end):
//    scene colors (linear, full brightness)
//      -> crossfade between scenes / variants (perceptual blend)
//      -> x toLinear( brightness  [+ feedback effect] x onLevel x sleepLevel )
//      -> intro overlay (power-up only)
//      -> white balance -> round to 8 bit -> FastLED (no dither, no scaling)
// =============================================================================
#include <Arduino.h>
#include <FastLED.h>
#include <stdarg.h>

#include "config.h"
#include "rgbf.h"
#include "button.h"
#include "scenes.h"
#include "storage.h"

static_assert(STRIP_ORDER[0] != STRIP_ORDER[1] && STRIP_ORDER[0] != STRIP_ORDER[2] &&
              STRIP_ORDER[1] != STRIP_ORDER[2],
              "STRIP_ORDER must list each piece exactly once");
static_assert(LEDS_PER_PIECE >= 1, "LEDS_PER_PIECE must be at least 1");
static_assert(BRI_MIN > 0.0f && BRI_MIN < BRI_MAX && BRI_MAX <= 1.0f, "bad brightness limits");

// ============================================================= shared bits ===
static CRGB leds[NUM_LEDS];
static Button btnMode;    // left
static Button btnLight;   // right

// Paint every LED of strip segment `seg` with the same color.
static void fillSegment(uint8_t seg, const CRGB& c) {
  for (uint8_t k = 0; k < LEDS_PER_PIECE; k++) leds[seg * LEDS_PER_PIECE + k] = c;
}

// Timestamped log line: "[  12.345] message"
static void logMsg(const char* fmt, ...) {
  char buf[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  const uint32_t ms = millis();
  Serial.printf("[%5lu.%03lu] %s\n", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000), buf);
}

static void beginSerial() {
  Serial.begin(115200);
  // USB CDC: never block the render loop when no host is reading
  // (e.g. powered from a phone charger).
  Serial.setTxTimeoutMs(0);
}

static void beginLeds() {
  FastLED.addLeds<WS2812, PIN_LED_DATA, LED_COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(LED_VOLTS, LED_MAX_MILLIAMPS);
  FastLED.setBrightness(255);   // brightness is handled in float upstream
  FastLED.setDither(LED_DITHER ? BINARY_DITHER : DISABLE_DITHER);
  FastLED.clear(true);
}

static const char* colorOrderName(EOrder o) {
  switch (o) {
    case RGB: return "RGB"; case RBG: return "RBG"; case GRB: return "GRB";
    case GBR: return "GBR"; case BRG: return "BRG"; case BGR: return "BGR";
    default:  return "?";
  }
}

// =============================================================== LED TEST ===
#ifdef LED_TEST
//
// Works on strip SEGMENTS (LEDS_PER_PIECE LEDs each, counted from the GPIO 10
// end), not on pieces, so it checks the wiring rather than trusting config.
// Default view: pure red on segment 0, green on segment 1, blue on segment 2.
// A tap on either button steps through "only segment n lit (white)" views to
// check the strip order independently of the color order.
// Button events are logged too, to check the switch wiring.
//
static uint8_t testView = 0;   // 0 = RGB pattern, 1..3 = only segment (n-1), white

static void testShow() {
  FastLED.clear();
  if (testView == 0) {
    fillSegment(0, CRGB(LED_TEST_VALUE, 0, 0));
    fillSegment(1, CRGB(0, LED_TEST_VALUE, 0));
    fillSegment(2, CRGB(0, 0, LED_TEST_VALUE));
  } else {
    fillSegment(testView - 1, CRGB(LED_TEST_VALUE, LED_TEST_VALUE, LED_TEST_VALUE));
  }
  FastLED.show();
}

static void testPrint() {
  static const char* COLOR[PIECE_COUNT] = { "RED", "GREEN", "BLUE" };
  Serial.println();
  Serial.printf("=== LED TEST  (LED_COLOR_ORDER = %s, %u LEDs per piece) ===\n",
                colorOrderName(LED_COLOR_ORDER), LEDS_PER_PIECE);
  if (testView == 0) {
    for (uint8_t s = 0; s < PIECE_COUNT; s++)
      Serial.printf("Segment %u (LEDs %u-%u) = %-5s  -> should be behind %s\n", s,
                    s * LEDS_PER_PIECE, s * LEDS_PER_PIECE + LEDS_PER_PIECE - 1, COLOR[s],
                    pieceName(STRIP_ORDER[s]));
    Serial.println("Color order: if the pieces don't show red/green/blue as listed, set");
    Serial.println("  LED_COLOR_ORDER = RGB and re-run: the colors you then SEE on");
    Serial.println("  segments 0, 1, 2 spell the correct order (green, red, blue -> GRB).");
  } else {
    const uint8_t s = testView - 1;
    Serial.printf("Only segment %u (LEDs %u-%u) is lit white -> should be behind %s\n", s,
                  s * LEDS_PER_PIECE, s * LEDS_PER_PIECE + LEDS_PER_PIECE - 1,
                  pieceName(STRIP_ORDER[s]));
  }
  Serial.println("Strip order: tap a button to light one segment at a time; if a");
  Serial.println("  different piece lights up, fix STRIP_ORDER in config.h.");
  Serial.printf("Buttons: presses are logged below (MODE = GPIO %u, LIGHT = GPIO %u).\n", PIN_BTN_MODE, PIN_BTN_LIGHT);
}

void setup() {
  beginSerial();
  beginLeds();
  btnMode.begin(PIN_BTN_MODE);
  btnLight.begin(PIN_BTN_LIGHT);
  testShow();
  testPrint();
}

void loop() {
  static uint32_t lastPrint = 0, lastShow = 0;
  const uint32_t now = millis();
  btnMode.update(now);
  btnLight.update(now);

  Button* btns[2] = { &btnMode, &btnLight };
  const char* names[2] = { "MODE", "LIGHT" };
  for (int i = 0; i < 2; i++) {
    Button& b = *btns[i];
    if (b.pressed())     logMsg("%s down", names[i]);
    if (b.holdStarted()) logMsg("%s HOLD (>= %lu ms)", names[i], (unsigned long)HOLD_MS);
    if (b.released())    logMsg("%s up", names[i]);
    if (b.tapped()) {
      logMsg("%s TAP", names[i]);
      testView = (testView + 1) % 4;
      testShow();
      testPrint();
      lastPrint = now;
    }
  }
  if (now - lastShow >= 100) { lastShow = now; FastLED.show(); }
  if (now - lastPrint >= LED_TEST_REPRINT_MS) { lastPrint = now; testPrint(); }
}

#else  // ============================================== normal lamp firmware ===

// ------------------------------------------------------------- lamp state ---
static bool       lampOn      = true;        // logical on/off (target of the fade)
static float      onLevel     = 1.0f;        // 0..1, fades toward lampOn
static uint8_t    scene       = SCENE_GODDESSES;
static bool       animated[SCENE_COUNT];
static float      brightness  = BRI_DEFAULT; // perceptual, BRI_MIN..BRI_MAX
static SceneState sceneState;

// Dimming (light HOLD)
static bool   ramping       = false;
static int8_t rampDir       = +1;
static int8_t lastRampDir   = -1;
static bool   rampAtLimit   = false;          // limit blink already given

// Crossfade between scenes / still-animated variants
static bool     xfadeActive = false;
static uint32_t xfadeStart  = 0, xfadeMs = 0;
static RGBf     xfadeFrom[PIECE_COUNT];
static RGBf     lastSceneFrame[PIECE_COUNT];  // last rendered pre-brightness frame

// Brightness feedback effect (blink / pulse), applied on top of brightness
enum EffectKind : uint8_t { FX_NONE, FX_DIP, FX_SWELL };
struct Effect {
  EffectKind kind = FX_NONE;
  uint32_t start = 0, durMs = 0;
  uint8_t count = 0;
  float amount = 0;
};
static Effect fx;

// Sleep timer
enum SleepState : uint8_t { SLEEP_IDLE, SLEEP_COUNTDOWN, SLEEP_FADING };
static SleepState sleepState = SLEEP_IDLE;
static uint32_t   sleepStart = 0;              // countdown start, then fade start
static float      sleepLevel = 1.0f;           // 0..1 multiplier

// Two-button combo
static bool     comboArmed = false, comboFired = false;
static uint32_t comboSince = 0;

// Power-up intro
static bool     introActive = true;
static uint32_t introStart  = 0;

// Persistence
static Settings savedSettings;                 // what NVS holds
static uint32_t lastInputMs = 0;               // last press/release edge

// --------------------------------------------------------------- helpers ---
static void startEffect(EffectKind kind, uint32_t durMs, uint8_t count, float amount, uint32_t now) {
  fx.kind = kind; fx.durMs = durMs; fx.count = count; fx.amount = amount; fx.start = now;
}

// Returns brightness with the current feedback effect applied (perceptual).
static float effectLevel(float level, uint32_t now) {
  if (fx.kind == FX_NONE) return level;
  const uint32_t el = now - fx.start;
  if (el >= fx.durMs * fx.count) { fx.kind = FX_NONE; return level; }
  const float ph = (float)(el % fx.durMs) / (float)fx.durMs;
  const float s = sinf(PI * ph);                 // 0 -> 1 -> 0 per blink
  if (fx.kind == FX_DIP) return level * (1.0f - fx.amount * s);
  return fminf(1.0f, level + fx.amount * s);      // FX_SWELL
}

// Brief confirmation pulse: swell up if there is headroom, else dip.
static void startConfirmPulse(uint32_t now) {
  const float room = 1.0f - brightness;
  if (room >= VARIANT_PULSE_AMT * 0.6f)
    startEffect(FX_SWELL, VARIANT_PULSE_MS, 1, fminf(room, VARIANT_PULSE_AMT), now);
  else
    startEffect(FX_DIP, VARIANT_PULSE_MS, 1, 0.35f, now);
}

static void beginCrossfade(uint32_t now, uint32_t ms) {
  for (uint8_t p = 0; p < PIECE_COUNT; p++) xfadeFrom[p] = lastSceneFrame[p];
  xfadeActive = true;
  xfadeStart = now;
  xfadeMs = ms;
}

static uint8_t animatedMask() {
  uint8_t m = 0;
  for (uint8_t s = 0; s < SCENE_COUNT; s++) if (animated[s]) m |= 1u << s;
  return m;
}

static const char* variantName(uint8_t s) { return animated[s] ? "ANIMATED" : "STILL"; }

// ------------------------------------------------------------ lamp actions ---
static void cancelSleepTimer(const char* why) {
  if (sleepState == SLEEP_IDLE) return;
  sleepState = SLEEP_IDLE;          // sleepLevel eases back to 1 in updateState()
  logMsg("Sleep timer cancelled (%s)", why);
}

static void turnOn(const char* why) {
  if (lampOn) return;
  lampOn = true;
  logMsg("Lamp ON (%s) - %s/%s, brightness %.2f", why, sceneName(scene), variantName(scene), brightness);
}

static void turnOff(const char* why) {
  if (!lampOn) return;
  lampOn = false;
  ramping = false;
  cancelSleepTimer("lamp turned off");
  logMsg("Lamp OFF (%s)", why);
}

static void nextScene(uint32_t now) {
  beginCrossfade(now, SCENE_XFADE_MS);
  scene = (scene + 1) % SCENE_COUNT;
  logMsg("Scene -> %u %s (%s)", scene + 1, sceneName(scene), variantName(scene));
}

static void toggleVariant(uint32_t now) {
  beginCrossfade(now, VARIANT_XFADE_MS);
  animated[scene] = !animated[scene];
  startConfirmPulse(now);
  logMsg("%s -> %s", sceneName(scene), variantName(scene));
}

static void startDimming(uint32_t now) {
  if (!lampOn) {
    turnOn("light hold");
    brightness = BRI_MIN;
    rampDir = +1;
  } else if (brightness >= BRI_MAX - 0.001f) {
    rampDir = -1;
  } else if (brightness <= BRI_MIN + 0.001f) {
    rampDir = +1;
  } else {
    rampDir = -lastRampDir;            // alternate on every new hold
  }
  lastRampDir = rampDir;
  ramping = true;
  rampAtLimit = false;
  logMsg("Dimming %s from %.2f", rampDir > 0 ? "UP" : "DOWN", brightness);
}

static void stopDimming(const char* why) {
  if (!ramping) return;
  ramping = false;
  logMsg("Dimming stopped (%s) at %.2f", why, brightness);
}

static void startSleepTimer(uint32_t now) {
  turnOn("sleep timer");
  sleepState = SLEEP_COUNTDOWN;
  sleepStart = now;
  startEffect(FX_DIP, SLEEP_BLINK_MS, 2, SLEEP_BLINK_DEPTH, now);
  logMsg("Sleep timer STARTED: off in %lu min (+%lu s fade)",
       (unsigned long)(SLEEP_TIMER_MS / 60000UL), (unsigned long)(SLEEP_FADE_MS / 1000UL));
}

// ------------------------------------------------------------------ input ---
static void handleInput(uint32_t now) {
  btnMode.update(now);
  btnLight.update(now);

  // Raw edges: logging, activity tracking, sleep-timer cancel.
  Button* btns[2] = { &btnMode, &btnLight };
  const char* names[2] = { "MODE", "LIGHT" };
  for (int i = 0; i < 2; i++) {
    Button& b = *btns[i];
    if (b.released()) {
      lastInputMs = now;
      logMsg("%s up", names[i]);
    }
    if (b.pressed()) {
      lastInputMs = now;
      logMsg("%s down", names[i]);
      if (sleepState == SLEEP_FADING) {
        // Lamp is already fading out: this press only rescues it.
        cancelSleepTimer("button pressed during fade-out");
        b.suppress();
      } else {
        cancelSleepTimer("button pressed");
      }
    }
  }

  // Both buttons down: combo. Suppress the individual tap/hold actions.
  if (btnMode.isDown() && btnLight.isDown()) {
    if (!comboArmed) {
      comboArmed = true;
      comboFired = false;
      comboSince = now;
      btnMode.suppress();
      btnLight.suppress();
      stopDimming("both buttons");
      logMsg("BOTH down - hold %lu s for sleep timer", (unsigned long)(COMBO_HOLD_MS / 1000));
    }
    if (!comboFired && now - comboSince >= COMBO_HOLD_MS) {
      comboFired = true;
      logMsg("BOTH held -> sleep timer");
      startSleepTimer(now);
    }
  } else {
    comboArmed = false;
  }

  // Light button (right)
  if (btnLight.tapped()) {
    logMsg("LIGHT tap");
    if (lampOn) turnOff("light tap"); else turnOn("light tap");
  }
  if (btnLight.holdStarted()) {
    logMsg("LIGHT hold");
    startDimming(now);
  }
  if (btnLight.holdEnded()) stopDimming("released");
  if (ramping && !btnLight.isHolding()) stopDimming("released");

  // Mode button (left)
  if (btnMode.tapped()) {
    logMsg("MODE tap");
    if (lampOn) nextScene(now); else turnOn("mode tap");
  }
  if (btnMode.holdStarted()) {
    logMsg("MODE hold");
    if (lampOn) toggleVariant(now); else turnOn("mode hold");
  }
}

// ----------------------------------------------------------- state update ---
static void updateState(uint32_t now, uint32_t dt) {
  const float fadeStep = (float)dt / (float)ON_OFF_FADE_MS;

  // On/off fade
  if (lampOn) onLevel = fminf(1.0f, onLevel + fadeStep);
  else        onLevel = fmaxf(0.0f, onLevel - fadeStep);

  // Dimming ramp (perceptual units -> visually even)
  if (ramping) {
    brightness += rampDir * (BRI_MAX - BRI_MIN) * (float)dt / (float)DIM_RAMP_MS;
    const bool hitMax = brightness >= BRI_MAX, hitMin = brightness <= BRI_MIN;
    brightness = constrain(brightness, BRI_MIN, BRI_MAX);
    if ((hitMax || hitMin) && !rampAtLimit) {
      rampAtLimit = true;
      startEffect(FX_DIP, LIMIT_BLINK_MS, 1, LIMIT_BLINK_DEPTH, now);
      logMsg("Dimming reached %s (%.2f) - let go", hitMax ? "MAX" : "MIN", brightness);
    }
  }

  // Sleep timer
  if (sleepState == SLEEP_COUNTDOWN && now - sleepStart >= SLEEP_TIMER_MS) {
    sleepState = SLEEP_FADING;
    sleepStart = now;
    logMsg("Sleep timer elapsed - fading out over %lu s", (unsigned long)(SLEEP_FADE_MS / 1000UL));
  }
  if (sleepState == SLEEP_FADING) {
    sleepLevel = 1.0f - (float)(now - sleepStart) / (float)SLEEP_FADE_MS;
    if (sleepLevel <= 0.0f) {
      sleepState = SLEEP_IDLE;
      lampOn = false;
      onLevel = 0.0f;
      sleepLevel = 1.0f;               // ready for the next turn-on
      logMsg("Sleep fade done - Lamp OFF");
    }
  } else if (sleepLevel < 1.0f) {
    sleepLevel = fminf(1.0f, sleepLevel + fadeStep);   // rescued: fade back up
  }

  // Scene state (spectrum drift) - only while it is the shown scene
  scenesTick(sceneState, scene, animated[scene], dt);
}

// --------------------------------------------------------------- rendering ---
// One color per piece -> every LED of that piece's strip segment.
static void outputPieces(const RGBf px[PIECE_COUNT]) {
  auto to8 = [](float x) -> uint8_t { return (uint8_t)(clamp01(x) * 255.0f + 0.5f); };
  for (uint8_t seg = 0; seg < PIECE_COUNT; seg++) {
    const RGBf& c = px[STRIP_ORDER[seg]];
    fillSegment(seg, CRGB(to8(c.r * WHITE_BALANCE_R),
                          to8(c.g * WHITE_BALANCE_G),
                          to8(c.b * WHITE_BALANCE_B)));
  }
  FastLED.show();
}

// Current scene (with crossfade), linear, full brightness.
static void renderView(uint32_t now, RGBf out[PIECE_COUNT]) {
  renderScene(scene, animated[scene], now, sceneState, out);
  if (xfadeActive) {
    const float t = (float)(now - xfadeStart) / (float)xfadeMs;
    if (t >= 1.0f) {
      xfadeActive = false;
    } else {
      const float s = smoothstep01(t);
      for (uint8_t p = 0; p < PIECE_COUNT; p++) out[p] = blendPerceptual(xfadeFrom[p], out[p], s);
    }
  }
  for (uint8_t p = 0; p < PIECE_COUNT; p++) lastSceneFrame[p] = out[p];
}

// Power-up intro frame at time t (linear, brightness included).
// Din, then Nayru, then Farore light up in their own colors; then all flash gold.
static void renderIntro(uint32_t t, RGBf out[PIECE_COUNT]) {
  static const uint8_t ORDER[PIECE_COUNT] = { PIECE_DIN, PIECE_NAYRU, PIECE_FARORE };
  const RGBf colors[PIECE_COUNT] = { toRGBf(COLOR_DIN), toRGBf(COLOR_NAYRU), toRGBf(COLOR_FARORE) };
  const RGBf gold = toRGBf(COLOR_GOLD) * toLinear(INTRO_FLASH_LEVEL);
  const float flash = t < INTRO_FLASH_AT_MS ? 0.0f
                    : clamp01((float)(t - INTRO_FLASH_AT_MS) / (float)INTRO_FLASH_RISE_MS);
  for (uint8_t k = 0; k < PIECE_COUNT; k++) {
    const uint8_t p = ORDER[k];
    const uint32_t start = k * INTRO_PIECE_STEP_MS;
    const float a = t < start ? 0.0f : smoothstep01((float)(t - start) / (float)INTRO_PIECE_FADE_MS);
    out[p] = colors[p] * toLinear(INTRO_LEVEL * a);
    if (flash > 0) out[p] = blendPerceptual(out[p], gold, flash);
  }
}

static void renderFrame(uint32_t now) {
  RGBf px[PIECE_COUNT];
  renderView(now, px);

  const float level = clamp01(effectLevel(brightness, now) * onLevel * sleepLevel);
  const float lin = toLinear(level);
  for (uint8_t p = 0; p < PIECE_COUNT; p++) px[p] = px[p] * lin;

  if (introActive) {
    const uint32_t t = now - introStart;
    if (t >= INTRO_BLEND_AT_MS + INTRO_BLEND_MS) {
      introActive = false;
      logMsg("Intro done");
    } else {
      RGBf intro[PIECE_COUNT];
      renderIntro(t, intro);
      const float s = t < INTRO_BLEND_AT_MS ? 0.0f
                    : smoothstep01((float)(t - INTRO_BLEND_AT_MS) / (float)INTRO_BLEND_MS);
      for (uint8_t p = 0; p < PIECE_COUNT; p++) px[p] = blendPerceptual(intro[p], px[p], s);
    }
  }

  outputPieces(px);
}

// ------------------------------------------------------------- persistence ---
static Settings currentSettings() {
  Settings s;
  s.scene = scene;
  s.brightness = brightness;
  s.animatedMask = animatedMask();
  // The hue is only worth saving when it is frozen (Spectrum STILL); while it
  // drifts it would otherwise change constantly and wear the flash.
  s.spectrumHue = animated[SCENE_SPECTRUM] ? savedSettings.spectrumHue : sceneState.spectrumHue;
  return s;
}

static void serviceStorage(uint32_t now) {
  if (btnMode.isDown() || btnLight.isDown()) return;
  if (now - lastInputMs < SAVE_IDLE_MS) return;
  const Settings cur = currentSettings();
  if (cur.sameAs(savedSettings)) return;
  storageSave(cur, savedSettings);
  savedSettings = cur;
  logMsg("Saved to NVS: scene %u, brightness %.2f, animated mask 0x%X, hue %.3f",
       cur.scene + 1, cur.brightness, cur.animatedMask, cur.spectrumHue);
}

static void loadSettings() {
  Settings s;
  s.scene = SCENE_GODDESSES;
  s.brightness = BRI_DEFAULT;
  s.animatedMask = 0;
  for (uint8_t i = 0; i < SCENE_COUNT; i++) if (DEFAULT_ANIMATED[i]) s.animatedMask |= 1u << i;
  s.spectrumHue = 0.0f;

  const bool found = storageBegin(s);

  // Validate whatever came out of flash.
  if (s.scene >= SCENE_COUNT) s.scene = SCENE_GODDESSES;
  if (isnan(s.brightness)) s.brightness = BRI_DEFAULT;
  s.brightness = constrain(s.brightness, BRI_MIN, BRI_MAX);
  if (isnan(s.spectrumHue)) s.spectrumHue = 0.0f;
  s.spectrumHue -= floorf(s.spectrumHue);

  scene = s.scene;
  brightness = s.brightness;
  for (uint8_t i = 0; i < SCENE_COUNT; i++) animated[i] = s.animatedMask & (1u << i);
  sceneState.spectrumHue = s.spectrumHue;
  savedSettings = s;

  logMsg("%s: scene %u %s (%s), brightness %.2f, hue %.3f",
       found ? "Loaded settings" : "No saved settings, using defaults",
       scene + 1, sceneName(scene), variantName(scene), brightness, s.spectrumHue);
}

// ------------------------------------------------------------ setup / loop ---
void setup() {
  beginSerial();
  beginLeds();
  btnMode.begin(PIN_BTN_MODE);
  btnLight.begin(PIN_BTN_LIGHT);

  logMsg("Triforce lamp booting (color order %s, %u LEDs, strip: %s -> %s -> %s)",
       colorOrderName(LED_COLOR_ORDER), NUM_LEDS, pieceName(STRIP_ORDER[0]),
       pieceName(STRIP_ORDER[1]), pieceName(STRIP_ORDER[2]));
  loadSettings();

  // First hold heads toward the far end of the range.
  lastRampDir = brightness < 0.5f * (BRI_MIN + BRI_MAX) ? -1 : +1;

  // Always on at power-up; the intro fades into the saved scene.
  lampOn = true;
  onLevel = 1.0f;
  introActive = true;
  introStart = millis();
  lastInputMs = introStart;
  renderView(introStart, lastSceneFrame);
  logMsg("Intro");
}

void loop() {
  static uint32_t lastFrame = millis();
  const uint32_t now = millis();

  handleInput(now);   // every pass: debounce needs fast polling

  if (now - lastFrame >= FRAME_MS) {
    uint32_t dt = now - lastFrame;
    lastFrame = now;
    if (dt > 100) dt = 100;   // clamp after any hiccup
    updateState(now, dt);
    renderFrame(now);
  }

  serviceStorage(now);
}

#endif  // LED_TEST
