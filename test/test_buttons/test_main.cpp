// Button logic tests: debouncing, hold-to-repeat and the wake button.
//
// The old firmware lost UP presses. Part of that was hardware (the wrong pin,
// see docs/HARDWARE.md), but these tests pin down the software half: every
// press is reported exactly once, whichever button woke the watch.

#include <unity.h>

#include "core/buttons.h"

using namespace liminal;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint8_t kUpBit = buttonBit(Button::kUp);
constexpr uint8_t kDownBit = buttonBit(Button::kDown);
constexpr uint8_t kMenuBit = buttonBit(Button::kMenu);

// Feed `levels` from `from` to `to` ms (1 ms steps); count the events.
struct Run {
  int presses = 0, repeats = 0;
  Button last = Button::kNone;
};
Run feed(ButtonTracker &t, uint32_t from, uint32_t to, uint8_t levels) {
  Run r;
  for (uint32_t ms = from; ms < to; ++ms) {
    const ButtonEvent e = t.update(ms, levels);
    if (!e) continue;
    (e.repeat ? r.repeats : r.presses)++;
    r.last = e.button;
  }
  return r;
}
}  // namespace

void test_press_reported_once_after_debounce() {
  ButtonTracker t;
  t.reset(0, 0);
  TEST_ASSERT_FALSE(t.update(100, kUpBit));  // too soon to trust
  Run r = feed(t, 101, 400, kUpBit);         // held 300 ms: below the repeat delay
  TEST_ASSERT_EQUAL(1, r.presses);
  TEST_ASSERT_EQUAL(0, r.repeats);
  TEST_ASSERT_EQUAL(Button::kUp, r.last);
  r = feed(t, 400, 500, 0);  // release: no event
  TEST_ASSERT_EQUAL(0, r.presses);
}

void test_contact_bounce_is_ignored() {
  ButtonTracker t;
  t.reset(0, 0);
  // A switch chattering for 10 ms, each state shorter than the debounce time.
  int events = 0;
  for (uint32_t ms = 0; ms < 10; ++ms) events += t.update(ms, (ms & 1) ? kDownBit : 0) ? 1 : 0;
  events += feed(t, 10, 100, kDownBit).presses;
  TEST_ASSERT_EQUAL(1, events);
}

void test_quick_double_tap_gives_two_presses() {
  ButtonTracker t;
  t.reset(0, 0);
  int presses = feed(t, 0, 60, kUpBit).presses;
  presses += feed(t, 60, 120, 0).presses;
  presses += feed(t, 120, 180, kUpBit).presses;
  TEST_ASSERT_EQUAL(2, presses);
}

void test_up_and_down_repeat_while_held() {
  ButtonTracker t;
  t.reset(0, 0);
  const Run r = feed(t, 0, 1000, kUpBit);
  TEST_ASSERT_EQUAL(1, r.presses);
  // First repeat at ~465 ms (debounce + delay), then every 110 ms until 1000.
  TEST_ASSERT_EQUAL(5, r.repeats);
}

void test_menu_does_not_repeat() {
  ButtonTracker t;
  t.reset(0, 0);
  const Run r = feed(t, 0, 2000, kMenuBit);
  TEST_ASSERT_EQUAL(1, r.presses);
  TEST_ASSERT_EQUAL(0, r.repeats);
}

void test_wake_button_reported_immediately_and_only_once() {
  // UP woke the watch and is still held when the app starts reading levels.
  ButtonTracker t;
  t.seedWakeButton(Button::kUp, 0);
  const ButtonEvent first = t.update(0, kUpBit);
  TEST_ASSERT_EQUAL(Button::kUp, first.button);
  TEST_ASSERT_FALSE(first.repeat);
  const Run r = feed(t, 1, 300, kUpBit);  // still held: not a second press
  TEST_ASSERT_EQUAL(0, r.presses);
}

void test_wake_button_already_released() {
  // A short tap: by the time we have booted the button is up again. The tap
  // must still count, and must not count twice.
  ButtonTracker t;
  t.seedWakeButton(Button::kUp, 0);
  TEST_ASSERT_EQUAL(Button::kUp, t.update(0, 0).button);
  TEST_ASSERT_EQUAL(0, feed(t, 1, 200, 0).presses);
  // ...and the next real tap works.
  TEST_ASSERT_EQUAL(1, feed(t, 200, 260, kUpBit).presses);
}

void test_wake_button_held_starts_repeating() {
  ButtonTracker t;
  t.seedWakeButton(Button::kDown, 0);
  t.update(0, kDownBit);
  const Run r = feed(t, 1, 700, kDownBit);
  TEST_ASSERT_EQUAL(0, r.presses);
  TEST_ASSERT_TRUE(r.repeats >= 2);
}

void test_second_button_while_first_held() {
  ButtonTracker t;
  t.reset(0, 0);
  feed(t, 0, 50, kUpBit);
  const Run r = feed(t, 50, 120, kUpBit | kDownBit);
  TEST_ASSERT_EQUAL(1, r.presses);
  TEST_ASSERT_EQUAL(Button::kDown, r.last);
}

void test_reset_swallows_held_buttons() {
  // After a long blocking job (Wi-Fi) a button that is still held must not
  // fire as a fresh press.
  ButtonTracker t;
  t.reset(kMenuBit, 0);
  TEST_ASSERT_EQUAL(0, feed(t, 0, 100, kMenuBit).presses);
  TEST_ASSERT_TRUE(t.anyHeld());
}

void test_millis_wraparound() {
  ButtonTracker t;
  const uint32_t start = 0xFFFFFFFFu - 20;
  t.reset(0, start);
  int presses = 0;
  for (uint32_t i = 0; i < 100; ++i) presses += t.update(start + i, kUpBit) ? 1 : 0;
  TEST_ASSERT_EQUAL(1, presses);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_press_reported_once_after_debounce);
  RUN_TEST(test_contact_bounce_is_ignored);
  RUN_TEST(test_quick_double_tap_gives_two_presses);
  RUN_TEST(test_up_and_down_repeat_while_held);
  RUN_TEST(test_menu_does_not_repeat);
  RUN_TEST(test_wake_button_reported_immediately_and_only_once);
  RUN_TEST(test_wake_button_already_released);
  RUN_TEST(test_wake_button_held_starts_repeating);
  RUN_TEST(test_second_button_while_first_held);
  RUN_TEST(test_reset_swallows_held_buttons);
  RUN_TEST(test_millis_wraparound);
  return UNITY_END();
}
