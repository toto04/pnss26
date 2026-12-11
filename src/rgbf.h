// =============================================================================
//  rgbf.h - small float RGB type used by the whole render pipeline.
//
//  Everything is computed in float and quantised to 8 bits exactly once, at
//  the very end, with round-to-nearest. This keeps hue accurate at low
//  brightness (no chained 8-bit scale steps that each truncate a channel).
//  Values are LINEAR LED drive levels, 0..1 per channel.
// =============================================================================
#pragma once
#include <math.h>
#include "config.h"

struct RGBf {
  float r = 0, g = 0, b = 0;
};

inline RGBf rgbf(float r, float g, float b) { RGBf c; c.r = r; c.g = g; c.b = b; return c; }
inline RGBf toRGBf(const Rgb8& c) { return rgbf(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f); }
inline RGBf operator*(const RGBf& c, float k) { return rgbf(c.r * k, c.g * k, c.b * k); }

inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep01(float t) { t = clamp01(t); return t * t * (3 - 2 * t); }

inline RGBf lerp(const RGBf& a, const RGBf& b, float t) {
  return rgbf(lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t));
}

// Perceptual <-> linear
inline float toLinear(float perceptual) { return perceptual <= 0 ? 0 : powf(perceptual, GAMMA); }
inline float toPerceptual(float linear) { return linear <= 0 ? 0 : powf(linear, 1.0f / GAMMA); }

// Blend two linear colors in perceptual space: crossfades then look even
// instead of sagging in the middle.
inline RGBf blendPerceptual(const RGBf& a, const RGBf& b, float t) {
  return rgbf(toLinear(lerpf(toPerceptual(a.r), toPerceptual(b.r), t)),
              toLinear(lerpf(toPerceptual(a.g), toPerceptual(b.g), t)),
              toLinear(lerpf(toPerceptual(a.b), toPerceptual(b.b), t)));
}
