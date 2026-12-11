// =============================================================================
//  storage.cpp - NVS persistence. Write policy (when to save) is in main.cpp.
// =============================================================================
#include "storage.h"
#include <Preferences.h>
#include <math.h>

namespace {
Preferences prefs;
constexpr const char* NVS_NAMESPACE = "triforce";
constexpr uint8_t SCHEMA_VERSION = 1;
}  // namespace

bool Settings::sameAs(const Settings& o) const {
  return scene == o.scene && animatedMask == o.animatedMask &&
         fabsf(brightness - o.brightness) < 0.001f &&
         fabsf(spectrumHue - o.spectrumHue) < 0.0005f;
}

bool storageBegin(Settings& s) {
  prefs.begin(NVS_NAMESPACE, false);
  if (prefs.getUChar("ver", 0) != SCHEMA_VERSION) {
    // Empty or incompatible: start fresh, keep caller's defaults.
    prefs.clear();
    prefs.putUChar("ver", SCHEMA_VERSION);
    return false;
  }
  s.scene        = prefs.getUChar("scene", s.scene);
  s.brightness   = prefs.getFloat("bri", s.brightness);
  s.animatedMask = prefs.getUChar("anim", s.animatedMask);
  s.spectrumHue  = prefs.getFloat("hue", s.spectrumHue);
  return true;
}

void storageSave(const Settings& s, const Settings& previous) {
  if (s.scene != previous.scene)               prefs.putUChar("scene", s.scene);
  if (s.animatedMask != previous.animatedMask) prefs.putUChar("anim", s.animatedMask);
  if (fabsf(s.brightness - previous.brightness) >= 0.001f)
    prefs.putFloat("bri", s.brightness);
  if (fabsf(s.spectrumHue - previous.spectrumHue) >= 0.0005f)
    prefs.putFloat("hue", s.spectrumHue);
}
