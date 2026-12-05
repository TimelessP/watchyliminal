// app.cpp: see app.h for the life cycle.

#include "app/app.h"

#include <stdio.h>
#include <string.h>

#include "app/screens.h"
#include "core/battery.h"
#include "ui/menu_ui.h"

namespace liminal {

namespace {
// Full refresh after this many partial ones (about half an hour of ticks).
constexpr uint8_t kPartialsPerFull = 30;
// Weather and time are refreshed at most this often when weather is off.
constexpr int32_t kTimeOnlySyncSeconds = 24 * 3600;
}  // namespace

App::App(Platform &platform, PersistentState &state) : platform_(platform), state_(state) {}
App::~App() = default;

// ---------------------------------------------------------------------------
// Entry point

void App::onWake(WakeReason reason, Button wakeButton) {
  // If RTC memory was lost (or the layout changed), treat it as a fresh start.
  if (state_.magic != PersistentState::kMagic) reason = WakeReason::kColdBoot;
  ++state_.wakeCount;
  switch (reason) {
    case WakeReason::kColdBoot: coldBoot(); break;
    case WakeReason::kMinuteTick: minuteTick(); break;
    case WakeReason::kButton:
      housekeeping(false);
      interactive(wakeButton);
      break;
  }
}

void App::coldBoot() {
  const uint32_t wakes = state_.wakeCount;
  state_ = PersistentState{};
  state_.magic = PersistentState::kMagic;
  state_.wakeCount = wakes;
  if (!platform_.loadSettings(state_.settings)) setDefaults(state_.settings);
  sanitize(state_.settings);
  platform_.loadStepHistory(state_.stepHistory);
  state_.timeValid = platform_.utcNow() > 1735689600;  // after 2025-01-01: someone set it
  rollStepsIfNewDay();

  depth_ = 0;
  push(makeFaceScreen());
  redraw(/*forceFull=*/true);
  // With Wi-Fi known, make sure the clock is right straight away.
  if (platform_.wifiConfigured()) {
    syncNow(false);
    redraw();
  }
  pop();
}

void App::minuteTick() {
  housekeeping(true);
  depth_ = 0;
  push(makeFaceScreen());
  redraw();
  pop();
  // A button tapped while the screen was refreshing has been queued by the
  // platform (and may already be released, so it would not wake us again):
  // handle it now instead of sleeping on it.
  if (const ButtonEvent e = platform_.nextButton(0)) interactive(e.button);
}

// ---------------------------------------------------------------------------
// The interactive loop

void App::interactive(Button first) {
  depth_ = 0;
  push(makeFaceScreen());
  ButtonEvent ev;
  ev.button = first;
  bool needDraw = first == Button::kNone;

  for (;;) {
    if (ev) {
      stack_[depth_ - 1]->onButton(ev, *this);
      needDraw = true;
    }
    // Act on everything already queued before spending ~0.4 s on a refresh,
    // so the screen catches up with fast presses instead of lagging behind.
    while ((ev = platform_.nextButton(0))) {
      stack_[depth_ - 1]->onButton(ev, *this);
      needDraw = true;
    }
    if (depth_ == 0) push(makeFaceScreen());  // never leave the stack empty
    if (needDraw) {
      const bool full = leftMenus_ && stack_[depth_ - 1]->isFace();
      if (full) leftMenus_ = false;
      redraw(full);
      needDraw = false;
    }
    ev = platform_.nextButton(stack_[depth_ - 1]->idleTimeoutMs());
    if (!ev) {
      if (stack_[depth_ - 1]->isFace()) break;
      popToFace();  // menus time out back to the face
      needDraw = true;
    }
  }

  // The minute may have turned while we were waiting; never sleep on a
  // stale time.
  redrawIfMinuteChanged();
  if (settingsDirty_) {
    platform_.saveSettings(state_.settings);
    settingsDirty_ = false;
  }
  pop();
}

void App::redrawIfMinuteChanged() {
  if (shownMinute_ != platform_.utcNow() / 60) redraw();
}

// ---------------------------------------------------------------------------
// Screen stack

void App::push(std::unique_ptr<Screen> screen) {
  if (depth_ >= kMaxDepth) return;  // menus are shallow; this is a safety net
  stack_[depth_++] = std::move(screen);
}

void App::pop() {
  if (depth_ == 0) return;
  stack_[--depth_].reset();
  if (depth_ == 1 && stack_[0]->isFace()) {
    leftMenus_ = true;
    if (settingsDirty_) {
      platform_.saveSettings(state_.settings);
      settingsDirty_ = false;
    }
  }
}

void App::popToFace() {
  while (depth_ > 1) pop();
}

void App::settingsChanged() { settingsDirty_ = true; }

// ---------------------------------------------------------------------------
// Drawing

void App::redraw(bool forceFull) {
  if (depth_ == 0) return;
  canvas_.clear(theme().bg);
  stack_[depth_ - 1]->draw(canvas_, *this);
  if (stack_[depth_ - 1]->isFace()) shownMinute_ = platform_.utcNow() / 60;
  present(canvas_, forceFull);
}

void App::present(const Canvas &canvas, bool forceFull) {
  // Inverting the whole screen with a partial refresh leaves heavy ghosts,
  // so a theme change always gets a full one.
  const bool themeChanged = state_.shownDark != state_.settings.darkMode;
  const bool full = forceFull || themeChanged || state_.partialsSinceFull >= kPartialsPerFull;
  state_.shownDark = state_.settings.darkMode;
  platform_.present(canvas, full ? Refresh::kFull : Refresh::kPartial, state_.settings.darkMode);
  state_.partialsSinceFull = full ? 0 : static_cast<uint8_t>(state_.partialsSinceFull + 1);
}

const ZoneInfo &App::homeZone() const { return kZones[findZoneIndex(state_.settings.homeZone, 0)]; }

TimeZoneRule App::homeRule() const {
  TimeZoneRule rule;
  parsePosixTimeZone(homeZone().posixRule, rule);
  return rule;
}

FaceContext App::faceContext() {
  FaceContext ctx;
  ctx.settings = &state_.settings;
  ctx.theme = theme();
  ctx.utc = platform_.utcNow();
  ctx.home = &homeZone();
  ctx.homeRule = homeRule();
  ctx.local = toLocalTime(ctx.homeRule, ctx.utc);
  ctx.timeValid = state_.timeValid;
  if (batteryVolts_ <= 0) batteryVolts_ = platform_.batteryVolts();  // once per wake
  ctx.batteryVolts = batteryVolts_;
  ctx.batteryPercent = batteryPercent(batteryVolts_);
  ctx.charging = batteryVolts_ >= kBatteryChargingVolts;
  ctx.steps = platform_.stepCount();
  ctx.stepHistory = state_.stepHistory;
  ctx.weather = &state_.weather;
  ctx.wifiConfigured = platform_.wifiConfigured();
  // Page pips count only the faces in the rotation.
  ctx.pageCount = 0;
  for (int f = 0; f < static_cast<int>(Face::kCount); ++f) {
    if (!faceEnabled(state_.settings, static_cast<Face>(f))) continue;
    if (f == state_.face) ctx.pageIndex = ctx.pageCount;
    ++ctx.pageCount;
  }
  return ctx;
}

void App::stepFace(int direction) {
  const int n = static_cast<int>(Face::kCount);
  int f = state_.face;
  for (int i = 0; i < n; ++i) {
    f = (f + direction + n) % n;
    if (faceEnabled(state_.settings, static_cast<Face>(f))) break;
  }
  state_.face = static_cast<uint8_t>(f);
}

// ---------------------------------------------------------------------------
// Housekeeping

void App::housekeeping(bool isTick) {
  if (!faceEnabled(state_.settings, static_cast<Face>(state_.face))) state_.face = 0;
  rollStepsIfNewDay();
  if (!isTick) return;

  const DateTime wall = toLocalTime(homeRule(), platform_.utcNow()).wall;
  const Settings &s = state_.settings;
  if (s.hourlyChime && wall.minute == 0 && state_.timeValid) {
    const int h = wall.hour;
    const bool quiet = s.quietFrom == s.quietTo ? false
                       : s.quietFrom < s.quietTo ? (h >= s.quietFrom && h < s.quietTo)
                                                 : (h >= s.quietFrom || h < s.quietTo);
    if (!quiet) platform_.vibrate(80, 120, 2);
  }
  if (syncDue()) syncNow(false);
}

void App::rollStepsIfNewDay() {
  const LocalTime now = toLocalTime(homeRule(), platform_.utcNow());
  const DayNumber today = daysFromCivil(now.wall.year, now.wall.month, now.wall.day);
  if (state_.stepsDay == 0 || !state_.timeValid) {
    state_.stepsDay = today;
    return;
  }
  if (today <= state_.stepsDay) {  // same day, or the clock went backwards
    if (today < state_.stepsDay) state_.stepsDay = today;
    return;
  }
  // Shift history once per day that has passed. The count on the
  // accelerometer belongs to the day we last saw (stepsDay); any days after
  // it that we slept through (a flat battery, say) count as zero steps.
  //
  //   before: [yesterday, ...]            stepsDay = Dec 4, today = Dec 6
  //   after:  [Dec 5 = 0, Dec 4 = count, yesterday-of-Dec-4, ...]
  const int gap = today - state_.stepsDay;
  const uint32_t finished = platform_.stepCount();
  for (int shift = 0; shift < gap && shift < 7; ++shift) {
    for (int i = 6; i > 0; --i) state_.stepHistory[i] = state_.stepHistory[i - 1];
    state_.stepHistory[0] = shift == 0 ? finished : 0;
  }
  platform_.resetStepCount();
  state_.stepsDay = today;
  platform_.saveStepHistory(state_.stepHistory);
}

bool App::syncDue() {
  if (!platform_.wifiConfigured()) return false;
  if (batteryVolts_ <= 0) batteryVolts_ = platform_.batteryVolts();
  if (batteryVolts_ < kBatteryLowVolts) return false;  // protect a tired battery
  const int32_t interval = state_.settings.weatherEnabled ? state_.settings.syncMinutes * 60 : kTimeOnlySyncSeconds;
  // Ticks arrive on the minute but a sync finishes a few seconds after it, so
  // allow a minute of slack; otherwise "every 60 minutes" would be every 61.
  return state_.lastSyncAttempt == 0 || platform_.utcNow() - state_.lastSyncAttempt >= interval - 59;
}

const char *App::syncNow(bool interactive) {
  if (interactive) {
    canvas_.clear(theme().bg);
    const char *lines[] = {"CONNECTING TO", "WI-FI..."};
    drawMessage(canvas_, "SYNC NOW", lines, 2, nullptr, theme());
    present(canvas_);
  }
  const ZoneInfo &home = homeZone();
  const SyncResult r = platform_.sync(home.latitude, home.longitude, state_.settings.weatherEnabled);
  state_.lastSyncAttempt = platform_.utcNow();
  if (r.timeUpdated) {
    state_.timeValid = true;
    state_.lastTimeSync = state_.lastSyncAttempt;
    state_.lastClockError = r.clockErrorSeconds;
  }
  if (r.weatherUpdated) state_.weather = r.weather;

  if (!r.wifiConnected) {
    snprintf(syncSummary_, sizeof syncSummary_, "NO WI-FI CONNECTION");
  } else if (!r.timeUpdated) {
    snprintf(syncSummary_, sizeof syncSummary_, "NO TIME SERVER");
  } else if (state_.settings.weatherEnabled && !r.weatherUpdated) {
    snprintf(syncSummary_, sizeof syncSummary_, "TIME OK  NO WEATHER");
  } else {
    snprintf(syncSummary_, sizeof syncSummary_, "TIME OK (%+lds)", static_cast<long>(r.clockErrorSeconds));
  }
  return syncSummary_;
}

void App::setLocalTime(const DateTime &wall) {
  platform_.setUtc(toUtc(homeRule(), wall));
  state_.timeValid = true;
  // A hand-set date is not a real midnight: start counting from here without
  // inventing history.
  const DayNumber today = daysFromCivil(wall.year, wall.month, wall.day);
  state_.stepsDay = today;
}

}  // namespace liminal
