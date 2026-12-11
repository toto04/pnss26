// =============================================================================
//  scenes.cpp - scene rendering.
//
//  All animation phases are derived from (millis % period) or from wrapped
//  accumulators, so nothing loses float precision after days of uptime.
// =============================================================================
#include "scenes.h"

namespace {

constexpr float TWO_PI_F = 6.28318530718f;

// Position of each piece going clockwise around the Triforce, seen from the
// front: top (Din) -> right (Farore) -> left (Nayru). Animations that "travel"
// use this order.
constexpr float LAP_POS[PIECE_COUNT] = {
  0.0f,  // PIECE_DIN    (top)
  2.0f,  // PIECE_NAYRU  (left)
  1.0f,  // PIECE_FARORE (right)
};

// 0..1 phase of a repeating period.
inline float phaseOf(uint32_t nowMs, uint32_t periodMs) {
  return (float)(nowMs % periodMs) / (float)periodMs;
}

// --- smooth 1D value noise --------------------------------------------------
// Lattice of 256 hashed values, smoothstep-interpolated. Periodic over 256
// lattice cells so the input can wrap without a seam.
inline float hash01(uint32_t i, uint32_t seed) {
  uint32_t h = i * 0x9E3779B1u ^ (seed + 1) * 0x85EBCA77u;
  h ^= h >> 15; h *= 0x2C1B3C6Du;
  h ^= h >> 12; h *= 0x297A2D39u;
  h ^= h >> 15;
  return (float)(h & 0xFFFFFFu) / 16777215.0f;
}

// Noise in 0..1 that changes smoothly, one new random target every spacingMs.
float timeNoise(uint32_t nowMs, uint32_t spacingMs, uint32_t seed) {
  const uint32_t span = spacingMs * 256u;
  const float x = (float)(nowMs % span) / (float)spacingMs;   // 0..256
  const uint32_t i = (uint32_t)x;
  const float f = x - (float)i;
  const float a = hash01(i & 255u, seed);
  const float b = hash01((i + 1) & 255u, seed);
  return lerpf(a, b, smoothstep01(f));
}

// --- hue wheel --------------------------------------------------------------
// Fully saturated hue (0..1) -> linear RGB. The partial channel is gamma
// encoded so the wheel matches the familiar sRGB hue circle (a linear 50/50
// red+green mix would look yellow, not orange).
RGBf hueToRGB(float h) {
  h -= floorf(h);
  const float x = h * 6.0f;
  const int sector = (int)x % 6;
  const float f = x - floorf(x);
  const float up = toLinear(f), down = toLinear(1.0f - f);
  switch (sector) {
    case 0:  return rgbf(1, up, 0);
    case 1:  return rgbf(down, 1, 0);
    case 2:  return rgbf(0, 1, up);
    case 3:  return rgbf(0, down, 1);
    case 4:  return rgbf(up, 0, 1);
    default: return rgbf(1, 0, down);
  }
}

// --- individual scenes -------------------------------------------------------
void renderGoddesses(bool animated, uint32_t now, RGBf out[PIECE_COUNT]) {
  const RGBf base[PIECE_COUNT] = { toRGBf(COLOR_DIN), toRGBf(COLOR_NAYRU), toRGBf(COLOR_FARORE) };
  const float ph = phaseOf(now, BREATH_PERIOD_MS);
  for (uint8_t p = 0; p < PIECE_COUNT; p++) {
    float k = 1.0f;
    if (animated) {
      // Peak at phase 0, 120 deg offset per piece -> glow travels clockwise.
      const float a = TWO_PI_F * (ph - LAP_POS[p] / 3.0f);
      const float dip = 0.5f - 0.5f * cosf(a);              // 0 at peak, 1 at trough
      k = toLinear(1.0f - BREATH_DEPTH * dip);
    }
    out[p] = base[p] * k;
  }
}

void renderGolden(bool animated, uint32_t now, RGBf out[PIECE_COUNT]) {
  const RGBf gold = toRGBf(COLOR_GOLD);
  if (!animated) {
    for (uint8_t p = 0; p < PIECE_COUNT; p++) out[p] = gold;
    return;
  }
  const RGBf glint = toRGBf(COLOR_GOLD_GLINT);
  const float pos = phaseOf(now, SHIMMER_PERIOD_MS) * 3.0f;   // 0..3 around the lap
  for (uint8_t p = 0; p < PIECE_COUNT; p++) {
    float d = fabsf(pos - LAP_POS[p]);
    if (d > 1.5f) d = 3.0f - d;                                 // ring distance
    float bump = d < 1.0f ? 0.5f + 0.5f * cosf(d * 3.14159265f) : 0.0f;
    // Slow per-piece wobble so the glint is not perfectly mechanical.
    bump *= 0.7f + 0.3f * timeNoise(now, 900, 100 + p);
    const float level = (1.0f - SHIMMER_DEPTH) + SHIMMER_DEPTH * bump;
    out[p] = lerp(gold, glint, SHIMMER_GLINT * bump) * toLinear(level);
  }
}

void renderFlame(bool animated, uint32_t now, RGBf out[PIECE_COUNT]) {
  const RGBf flame = toRGBf(COLOR_FLAME);
  for (uint8_t p = 0; p < PIECE_COUNT; p++) {
    if (!animated) { out[p] = flame; continue; }
    // Two octaves of smooth noise, independent seed per piece.
    const float n = (1.0f - FLAME_FAST_WEIGHT) * timeNoise(now, FLAME_SLOW_MS, 10 + p) +
                    FLAME_FAST_WEIGHT * timeNoise(now, FLAME_FAST_MS, 20 + p);
    RGBf c = flame;
    c.g *= 1.0f - FLAME_REDDEN * n;                             // dimmer = redder
    out[p] = c * toLinear(1.0f - FLAME_DEPTH * n);
  }
}

void renderSpectrum(const SceneState& st, RGBf out[PIECE_COUNT]) {
  // Still/animated only differ in whether scenesTick() advances the hue.
  for (uint8_t p = 0; p < PIECE_COUNT; p++)
    out[p] = hueToRGB(st.spectrumHue + LAP_POS[p] / 3.0f);
}

}  // namespace

const char* sceneName(uint8_t scene) {
  switch (scene) {
    case SCENE_GODDESSES: return "Goddesses";
    case SCENE_GOLDEN:    return "Golden Triforce";
    case SCENE_FLAME:     return "Sacred Flame";
    case SCENE_SPECTRUM:  return "Spectrum";
    default:              return "?";
  }
}

const char* pieceName(uint8_t piece) {
  switch (piece) {
    case PIECE_DIN:    return "TOP/Din";
    case PIECE_NAYRU:  return "LEFT/Nayru";
    case PIECE_FARORE: return "RIGHT/Farore";
    default:           return "?";
  }
}

void scenesTick(SceneState& st, uint8_t scene, bool animated, uint32_t dtMs) {
  if (scene == SCENE_SPECTRUM && animated) {
    st.spectrumHue += (float)dtMs / (float)SPECTRUM_CYCLE_MS;
    st.spectrumHue -= floorf(st.spectrumHue);
  }
}

void renderScene(uint8_t scene, bool animated, uint32_t nowMs,
                 const SceneState& st, RGBf out[PIECE_COUNT]) {
  switch (scene) {
    case SCENE_GODDESSES: renderGoddesses(animated, nowMs, out); break;
    case SCENE_GOLDEN:    renderGolden(animated, nowMs, out);    break;
    case SCENE_FLAME:     renderFlame(animated, nowMs, out);     break;
    case SCENE_SPECTRUM:  renderSpectrum(st, out);               break;
    default:
      for (uint8_t p = 0; p < PIECE_COUNT; p++) out[p] = RGBf();
  }
}
