// =============================================================================
//  storage.h - settings persisted in NVS (Preferences).
//
//  Persisted: scene, brightness, still/animated flag per scene, and the
//  Spectrum hue (so a color "picked" in Spectrum-still survives power loss).
//  NOT persisted: on/off state, sleep timer.
// =============================================================================
#pragma once
#include <Arduino.h>

struct Settings {
  uint8_t scene = 0;
  float   brightness = 0.6f;   // perceptual
  uint8_t animatedMask = 0;    // bit n = scene n is animated
  float   spectrumHue = 0.0f;  // 0..1

  bool sameAs(const Settings& o) const;
};

// Opens NVS and loads saved settings into `s` (fields missing in NVS keep the
// values `s` already holds). Returns true if a saved record existed.
bool storageBegin(Settings& s);

// Writes only the fields that differ from `previous`.
void storageSave(const Settings& s, const Settings& previous);
