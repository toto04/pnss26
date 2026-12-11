// =============================================================================
//  button.h - debounced active-low push button with TAP / HOLD detection.
//
//  Call update() every loop. The *edge* accessors (pressed(), released(),
//  holdStarted(), tapped(), holdEnded()) are true for exactly one update.
//
//  A button can be suppress()ed while it is down (e.g. it became part of a
//  two-button combo): it then produces no tap / hold events until the next
//  fresh press. Raw pressed()/released() edges are always reported.
// =============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"

class Button {
 public:
  void begin(uint8_t pin) {
    pin_ = pin;
    pinMode(pin_, INPUT_PULLUP);
    raw_ = stable_ = readRaw();
    rawSince_ = millis();
  }

  void update(uint32_t now) {
    pressedEdge_ = releasedEdge_ = holdEdge_ = false;

    // Debounce: accept a new level only after it has been stable DEBOUNCE_MS.
    bool r = readRaw();
    if (r != raw_) { raw_ = r; rawSince_ = now; }
    if (raw_ != stable_ && now - rawSince_ >= DEBOUNCE_MS) {
      stable_ = raw_;
      if (stable_) {
        pressedEdge_ = true;
        downSince_ = now;
        holdFired_ = false;
        suppressed_ = false;          // every fresh press starts clean
      } else {
        releasedEdge_ = true;          // holdFired_/suppressed_ kept for tapped()
      }
    }

    if (stable_ && !holdFired_ && now - downSince_ >= HOLD_MS) {
      holdFired_ = true;
      holdEdge_ = !suppressed_;
    }
  }

  void suppress() { if (stable_) suppressed_ = true; }

  bool isDown() const        { return stable_; }
  bool isSuppressed() const  { return suppressed_; }
  bool isHolding() const     { return stable_ && holdFired_ && !suppressed_; }
  uint32_t downFor(uint32_t now) const { return stable_ ? now - downSince_ : 0; }

  bool pressed() const       { return pressedEdge_; }
  bool released() const      { return releasedEdge_; }
  bool holdStarted() const   { return holdEdge_ && !suppressed_; }
  bool tapped() const        { return releasedEdge_ && !holdFired_ && !suppressed_; }
  bool holdEnded() const     { return releasedEdge_ && holdFired_ && !suppressed_; }

 private:
  bool readRaw() const { return digitalRead(pin_) == LOW; }   // active low

  uint8_t  pin_ = 0;
  bool     raw_ = false, stable_ = false;
  uint32_t rawSince_ = 0, downSince_ = 0;
  bool     holdFired_ = false, suppressed_ = false;
  bool     pressedEdge_ = false, releasedEdge_ = false, holdEdge_ = false;
};
