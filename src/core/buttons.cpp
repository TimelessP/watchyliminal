// buttons.cpp: see buttons.h.

#include "buttons.h"

#include <initializer_list>

namespace liminal {

void ButtonTracker::seedWakeButton(Button b, uint32_t nowMs) {
  if (b == Button::kNone) return;
  stable_ = candidate_ = buttonBit(b);
  candidateSince_ = nowMs;
  heldSince_[static_cast<uint8_t>(b)] = nowMs;
  lastRepeat_[static_cast<uint8_t>(b)] = nowMs;
  pending_ = b;
}

void ButtonTracker::reset(uint8_t levels, uint32_t nowMs) {
  stable_ = candidate_ = levels;
  candidateSince_ = nowMs;
  pending_ = Button::kNone;
  for (int i = 0; i < 5; ++i) heldSince_[i] = lastRepeat_[i] = nowMs;
}

ButtonEvent ButtonTracker::update(uint32_t nowMs, uint8_t levels) {
  ButtonEvent ev;
  if (pending_ != Button::kNone) {  // the wake button goes first
    ev.button = pending_;
    pending_ = Button::kNone;
    return ev;
  }

  // Debounce: a new level pattern must hold still for kDebounceMs.
  if (levels != candidate_) {
    candidate_ = levels;
    candidateSince_ = nowMs;
  } else if (candidate_ != stable_ && nowMs - candidateSince_ >= kDebounceMs) {
    const uint8_t pressed = static_cast<uint8_t>(candidate_ & ~stable_);
    stable_ = candidate_;
    // If two buttons land in the same instant, report the first by order of
    // the enum; the other is simply treated as held.
    for (uint8_t i = 1; i <= 4; ++i) {
      if (pressed & (1u << i)) {
        heldSince_[i] = lastRepeat_[i] = nowMs;
        if (!ev) ev.button = static_cast<Button>(i);
      }
    }
    if (ev) return ev;
  }

  // Auto-repeat for UP and DOWN.
  for (Button b : {Button::kUp, Button::kDown}) {
    const uint8_t i = static_cast<uint8_t>(b);
    if (!(stable_ & buttonBit(b))) continue;
    if (nowMs - heldSince_[i] >= kRepeatDelayMs && nowMs - lastRepeat_[i] >= kRepeatIntervalMs) {
      lastRepeat_[i] = nowMs;
      ev.button = b;
      ev.repeat = true;
      return ev;
    }
  }
  return ev;
}

}  // namespace liminal
