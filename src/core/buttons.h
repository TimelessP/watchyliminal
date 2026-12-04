// buttons.h: turning raw button levels into clean press events.
//
// The Watchy's four buttons are plain switches with external pull-down
// resistors: a pressed button reads HIGH. This file is the *logic* of reading
// them (debouncing, hold-to-repeat, the button that woke us); the platform
// layer only samples pin levels and feeds them in. Being pure C++, it is
// unit-tested on the host (test/test_buttons).
//
//   +-------------------------------+
//   | BACK  (top left)     UP  (top right)   |
//   |                                        |
//   | MENU  (bottom left)  DOWN (bottom right)|
//   +-------------------------------+
//
// Design rules
//   * A press is reported once, when the button goes down (after the level
//     has been stable for kDebounceMs), so the watch reacts immediately.
//   * UP and DOWN auto-repeat while held (after kRepeatDelayMs, every
//     kRepeatIntervalMs), which makes long lists and number editors usable.
//   * The button that woke the watch from deep sleep is reported straight
//     away via `seedWakeButton`; by the time we have booted it is often
//     still held, and it must not be reported a second time.

#pragma once

#include <stdint.h>

namespace liminal {

enum class Button : uint8_t { kNone = 0, kMenu, kBack, kUp, kDown };

// Bit for each button in a "levels" mask (bit set = button held down).
constexpr uint8_t buttonBit(Button b) { return static_cast<uint8_t>(1u << static_cast<uint8_t>(b)); }

struct ButtonEvent {
  Button button = Button::kNone;
  bool repeat = false;  // true for auto-repeat events while held
  explicit operator bool() const { return button != Button::kNone; }
};

class ButtonTracker {
 public:
  static constexpr uint32_t kDebounceMs = 15;
  static constexpr uint32_t kRepeatDelayMs = 450;
  static constexpr uint32_t kRepeatIntervalMs = 110;

  // The watch was woken by `b` at time `nowMs`: report it now (see `update`)
  // and treat it as already down.
  void seedWakeButton(Button b, uint32_t nowMs);

  // Feed the current levels; returns at most one event per call. Call this
  // often (every few milliseconds) while the watch is awake.
  ButtonEvent update(uint32_t nowMs, uint8_t levels);

  // Forget everything (e.g. after a long blocking operation such as Wi-Fi).
  void reset(uint8_t levels, uint32_t nowMs);

  // Is any button currently held, as far as the tracker knows?
  bool anyHeld() const { return stable_ != 0; }

 private:
  uint8_t stable_ = 0;        // debounced levels
  uint8_t candidate_ = 0;     // levels waiting to become stable
  uint32_t candidateSince_ = 0;
  uint32_t heldSince_[5] = {};
  uint32_t lastRepeat_[5] = {};
  Button pending_ = Button::kNone;  // a seeded wake button not yet reported
};

}  // namespace liminal
