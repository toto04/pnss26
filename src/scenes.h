// =============================================================================
//  scenes.h - the four lighting scenes, each with a STILL and ANIMATED variant.
//
//  A scene renders one color per Triforce piece, at full brightness (the
//  user brightness, fades and effects are applied later in main.cpp).
// =============================================================================
#pragma once
#include "rgbf.h"

// Pieces (Piece / PIECE_COUNT) are defined in config.h.

enum SceneId : uint8_t {
  SCENE_GODDESSES = 0,
  SCENE_GOLDEN,
  SCENE_FLAME,
  SCENE_SPECTRUM,
  SCENE_COUNT
};

const char* sceneName(uint8_t scene);
const char* pieceName(uint8_t piece);

// State that scenes carry between frames.
struct SceneState {
  float spectrumHue = 0.0f;   // 0..1, hue of Din in the Spectrum scene
};

// Advance time-integrated state (spectrum drift) by dtMs.
void scenesTick(SceneState& st, uint8_t scene, bool animated, uint32_t dtMs);

// Render `scene` into out[PIECE_COUNT] (linear, pre-brightness).
void renderScene(uint8_t scene, bool animated, uint32_t nowMs,
                 const SceneState& st, RGBf out[PIECE_COUNT]);
