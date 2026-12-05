// App behaviour tests: the real app driven on the simulated watch.
//
// Each "wake" builds a fresh App over the same PersistentState, exactly as the
// ESP32 does after deep sleep, so these tests also catch state that is
// accidentally kept in the App object instead of in RTC memory.

#include <string.h>
#include <unity.h>

#include "app/app.h"
#include "platform/sim/sim_platform.h"

using namespace liminal;

namespace {

EpochSeconds utcFor(int y, int mo, int d, int h, int mi, int s = 0) {
  DateTime dt;
  dt.year = static_cast<int16_t>(y);
  dt.month = static_cast<uint8_t>(mo);
  dt.day = static_cast<uint8_t>(d);
  dt.hour = static_cast<uint8_t>(h);
  dt.minute = static_cast<uint8_t>(mi);
  dt.second = static_cast<uint8_t>(s);
  return epochFromDateTime(dt);
}

uint8_t face(Face f) { return static_cast<uint8_t>(f); }

// A watch on a wrist: the simulated hardware plus its RTC memory.
struct Watch {
  SimPlatform sim;
  PersistentState state;

  explicit Watch(EpochSeconds utc = utcFor(2026, 12, 4, 14, 20, 10)) {
    sim.bootUtc = utc;
    sim.clockDriftSeconds = 0;
    wake(WakeReason::kColdBoot);
  }
  void wake(WakeReason reason, Button b = Button::kNone) {
    App app(sim, state);
    app.onWake(reason, b);
  }
  // Wake on a button with more presses queued behind it.
  void tap(Button b) { wake(WakeReason::kButton, b); }
  void tick() {
    sim.sleepUntilNextMinute();
    wake(WakeReason::kMinuteTick);
  }
  void ticks(int n) {
    for (int i = 0; i < n; ++i) tick();
  }
};

}  // namespace

void setUp() {}
void tearDown() {}

// ---- start-up -----------------------------------------------------------------

void test_cold_boot_draws_cleanly_and_syncs() {
  Watch w;
  TEST_ASSERT_TRUE(w.sim.frames >= 1);
  TEST_ASSERT_TRUE(w.sim.fullRefreshes >= 1);
  TEST_ASSERT_EQUAL(1, w.sim.syncs);
  TEST_ASSERT_TRUE(w.state.timeValid);
  TEST_ASSERT_TRUE(w.state.weather.valid);
  TEST_ASSERT_EQUAL_STRING("Europe/London", w.state.settings.homeZone);
}

void test_cold_boot_keeps_saved_settings() {
  SimPlatform sim;
  setDefaults(sim.savedSettings);
  sim.savedSettings.darkMode = true;
  sim.hasSavedSettings = true;
  PersistentState state;
  App(sim, state).onWake(WakeReason::kColdBoot, Button::kNone);
  TEST_ASSERT_TRUE(state.settings.darkMode);
}

void test_lost_rtc_memory_is_a_cold_boot() {
  Watch w;
  w.state.magic = 0;  // e.g. a brown-out wiped RTC memory
  const int syncs = w.sim.syncs;
  w.tick();
  TEST_ASSERT_EQUAL(PersistentState::kMagic, w.state.magic);
  TEST_ASSERT_EQUAL(syncs + 1, w.sim.syncs);
}

// ---- faces and buttons ----------------------------------------------------------

// The bug that started this project: UP from the main face must go to the
// previous face, every time, on the first press.
void test_up_from_home_goes_to_previous_face() {
  Watch w;
  w.tap(Button::kUp);
  TEST_ASSERT_EQUAL(face(Face::kWorld), w.state.face);  // wraps; the logo face is off by default
  w.tap(Button::kUp);
  TEST_ASSERT_EQUAL(face(Face::kActivity), w.state.face);
  w.tap(Button::kDown);
  TEST_ASSERT_EQUAL(face(Face::kWorld), w.state.face);
  w.tap(Button::kDown);
  TEST_ASSERT_EQUAL(face(Face::kTime), w.state.face);
}

void test_presses_within_one_wake() {
  Watch w;
  w.sim.press(Button::kDown);
  w.sim.press(Button::kDown);
  w.sim.press(Button::kUp);
  w.tap(Button::kDown);
  TEST_ASSERT_EQUAL(face(Face::kSky), w.state.face);
}

void test_presses_during_a_refresh_are_not_lost() {
  // With fast fingers every queued press is waiting before the first refresh
  // ends; the app must apply them all, then draw once.
  Watch w;
  w.sim.fastFingers = true;
  w.sim.press(Button::kDown);
  w.sim.press(Button::kDown);
  const int frames = w.sim.frames;
  w.tap(Button::kDown);
  TEST_ASSERT_EQUAL(face(Face::kActivity), w.state.face);
  TEST_ASSERT_EQUAL(frames + 1, w.sim.frames);
}

void test_press_during_a_tick_refresh_is_handled() {
  Watch w;
  w.sim.fastFingers = true;  // the press is already queued when the tick's refresh ends
  w.sim.press(Button::kDown);
  w.tick();
  TEST_ASSERT_EQUAL(face(Face::kCalendar), w.state.face);
}

void test_disabled_faces_are_skipped() {
  Watch w;
  w.state.settings.enabledFaces &= static_cast<uint8_t>(~(1u << face(Face::kSky)));
  w.tap(Button::kDown);
  w.tap(Button::kDown);
  TEST_ASSERT_EQUAL(face(Face::kActivity), w.state.face);
}

void test_back_goes_home_then_toggles_dark_mode() {
  Watch w;
  w.tap(Button::kDown);
  w.tap(Button::kBack);
  TEST_ASSERT_EQUAL(face(Face::kTime), w.state.face);
  TEST_ASSERT_FALSE(w.state.settings.darkMode);

  const int full = w.sim.fullRefreshes;
  w.tap(Button::kBack);
  TEST_ASSERT_TRUE(w.state.settings.darkMode);
  TEST_ASSERT_EQUAL(full + 1, w.sim.fullRefreshes);  // inverting needs a clean refresh
  TEST_ASSERT_TRUE(w.sim.hasSavedSettings);
  TEST_ASSERT_TRUE(w.sim.savedSettings.darkMode);    // survives a power loss
}

// ---- menus --------------------------------------------------------------------

void test_menu_times_out_back_to_the_face() {
  Watch w;
  const int full = w.sim.fullRefreshes;
  w.tap(Button::kMenu);  // open settings, then walk away
  TEST_ASSERT_EQUAL(0, strcmp(w.sim.lastInput, "timeout"));
  TEST_ASSERT_EQUAL(full + 1, w.sim.fullRefreshes);  // back on the face, wiped clean
}

void test_edit_step_goal() {
  Watch w;
  for (int i = 0; i < 7; ++i) w.sim.press(Button::kDown);  // to STEP GOAL
  w.sim.press(Button::kMenu);                               // open the editor
  w.sim.press(Button::kUp);
  w.sim.press(Button::kUp);
  w.sim.press(Button::kMenu);  // save
  w.sim.press(Button::kBack);  // leave the menu
  w.tap(Button::kMenu);
  TEST_ASSERT_EQUAL(9000, w.state.settings.stepGoal);
  TEST_ASSERT_EQUAL(9000, w.sim.savedSettings.stepGoal);
}

void test_cancelled_edit_changes_nothing() {
  Watch w;
  for (int i = 0; i < 7; ++i) w.sim.press(Button::kDown);
  w.sim.press(Button::kMenu);
  w.sim.press(Button::kUp);
  w.sim.press(Button::kBack);  // cancel
  w.tap(Button::kMenu);
  TEST_ASSERT_EQUAL(8000, w.state.settings.stepGoal);
}

void test_set_time_in_summer_is_bst() {
  // Setting 12:00 on a July day in London means 11:00 UTC.
  Watch w;
  DateTime wall;
  wall.year = 2027; wall.month = 7; wall.day = 1; wall.hour = 12;
  App app(w.sim, w.state);
  app.setLocalTime(wall);
  TEST_ASSERT_EQUAL_INT64(utcFor(2027, 7, 1, 11, 0), w.sim.utcNow());
}

// ---- the minute tick ------------------------------------------------------------

void test_ticks_refresh_partially_with_a_regular_full_refresh() {
  Watch w;
  const int full = w.sim.fullRefreshes, frames = w.sim.frames;
  w.ticks(62);
  TEST_ASSERT_EQUAL(frames + 62, w.sim.frames);
  TEST_ASSERT_EQUAL(full + 2, w.sim.fullRefreshes);  // 30 partials, then a full one
}

void test_midnight_rolls_the_step_history() {
  Watch w(utcFor(2026, 12, 4, 23, 58, 30));
  w.sim.steps = 5000;
  w.ticks(2);  // 23:59, 00:00
  TEST_ASSERT_EQUAL_UINT32(5000, w.state.stepHistory[0]);
  TEST_ASSERT_EQUAL_UINT32(0, w.sim.steps);
  TEST_ASSERT_EQUAL_UINT32(5000, w.sim.savedHistory[0]);
}

void test_midnight_uses_local_time_in_summer() {
  // In BST, local midnight is 23:00 UTC.
  Watch w(utcFor(2027, 7, 1, 22, 59, 30));
  w.sim.steps = 1234;
  w.tick();  // 23:00 UTC = 00:00 BST
  TEST_ASSERT_EQUAL_UINT32(1234, w.state.stepHistory[0]);
}

void test_days_asleep_leave_gaps_in_history() {
  Watch w(utcFor(2026, 12, 4, 12, 0, 30));
  w.state.stepHistory[0] = 111;
  w.sim.steps = 4000;
  w.sim.sleepSeconds(2 * 86400);  // e.g. the battery ran flat for two days
  w.tick();
  // Today is Dec 6: yesterday (Dec 5) had no ticks, Dec 4 had 4000.
  TEST_ASSERT_EQUAL_UINT32(0, w.state.stepHistory[0]);
  TEST_ASSERT_EQUAL_UINT32(4000, w.state.stepHistory[1]);
  TEST_ASSERT_EQUAL_UINT32(111, w.state.stepHistory[2]);
}

void test_hourly_chime_and_quiet_hours() {
  Watch w(utcFor(2026, 12, 4, 13, 58, 30));
  w.state.settings.hourlyChime = true;  // quiet 22:00-08:00 by default
  w.ticks(2);                           // 13:59, 14:00
  TEST_ASSERT_EQUAL(1, w.sim.vibrations);

  Watch night(utcFor(2026, 12, 4, 22, 59, 30));
  night.state.settings.hourlyChime = true;
  night.ticks(1);  // 23:00, quiet
  TEST_ASSERT_EQUAL(0, night.sim.vibrations);
}

void test_scheduled_sync_and_battery_care() {
  Watch w;
  const int syncs = w.sim.syncs;
  w.ticks(59);
  TEST_ASSERT_EQUAL(syncs, w.sim.syncs);
  w.ticks(1);
  TEST_ASSERT_EQUAL(syncs + 1, w.sim.syncs);

  w.sim.volts = 3.50f;  // low: Wi-Fi would only drain it faster
  w.ticks(120);
  TEST_ASSERT_EQUAL(syncs + 1, w.sim.syncs);
}

void test_no_wifi_no_sync_attempts() {
  SimPlatform sim;
  sim.wifi = false;
  PersistentState state;
  App(sim, state).onWake(WakeReason::kColdBoot, Button::kNone);
  for (int i = 0; i < 90; ++i) {
    sim.sleepUntilNextMinute();
    App(sim, state).onWake(WakeReason::kMinuteTick, Button::kNone);
  }
  TEST_ASSERT_EQUAL(0, sim.syncs);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_cold_boot_draws_cleanly_and_syncs);
  RUN_TEST(test_cold_boot_keeps_saved_settings);
  RUN_TEST(test_lost_rtc_memory_is_a_cold_boot);
  RUN_TEST(test_up_from_home_goes_to_previous_face);
  RUN_TEST(test_presses_within_one_wake);
  RUN_TEST(test_presses_during_a_refresh_are_not_lost);
  RUN_TEST(test_press_during_a_tick_refresh_is_handled);
  RUN_TEST(test_disabled_faces_are_skipped);
  RUN_TEST(test_back_goes_home_then_toggles_dark_mode);
  RUN_TEST(test_menu_times_out_back_to_the_face);
  RUN_TEST(test_edit_step_goal);
  RUN_TEST(test_cancelled_edit_changes_nothing);
  RUN_TEST(test_set_time_in_summer_is_bst);
  RUN_TEST(test_ticks_refresh_partially_with_a_regular_full_refresh);
  RUN_TEST(test_midnight_rolls_the_step_history);
  RUN_TEST(test_midnight_uses_local_time_in_summer);
  RUN_TEST(test_days_asleep_leave_gaps_in_history);
  RUN_TEST(test_hourly_chime_and_quiet_hours);
  RUN_TEST(test_scheduled_sync_and_battery_care);
  RUN_TEST(test_no_wifi_no_sync_attempts);
  return UNITY_END();
}
