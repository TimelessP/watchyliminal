// sim_platform.h: a pretend watch for the computer.
//
// SimPlatform implements Platform with no hardware at all:
//
//   * Time is fake. It starts wherever you set it and only moves when the
//     app "spends" time: a refresh takes as long as the real panel would, and
//     waiting for a button that never comes advances the clock by the whole
//     timeout. Runs are therefore instant and perfectly repeatable.
//   * Button presses come from a queue the caller fills (see `press`).
//   * Every frame the app presents is handed to `onFrame`, so the caller can
//     save it as an image (the script runner) or inspect it (unit tests).
//   * Wi-Fi "works" when `wifi` is true and returns canned weather.
//
// It is header-only so the host unit tests (test/test_app) can use it too.

#pragma once

#include <stdio.h>
#include <string.h>

#include <deque>
#include <functional>

#include "app/platform.h"

namespace liminal {

class SimPlatform : public Platform {
 public:
  // ---- knobs for the caller ---------------------------------------------------
  EpochSeconds bootUtc = 1796424420;  // 2026-12-04 22:47 UTC
  float volts = 3.98f;
  uint32_t steps = 7520;
  bool wifi = true;
  bool fastFingers = false;  // see nextButton
  int32_t clockDriftSeconds = 3;  // what a sync "finds" the RTC was off by
  WeatherReport cannedWeather = defaultWeather();

  // Called for every frame the app presents.
  std::function<void(const Canvas &, Refresh)> onFrame;

  // Queue a press. While the queue holds a press, nextButton returns it at
  // once; when the queue is empty (or its front is a pause), nextButton
  // times out after the full timeout, as if the wearer walked away.
  void press(Button b, bool repeat = false) { queue_.push_back({b, repeat}); }
  void pause() { queue_.push_back({Button::kNone, false}); }  // one timeout
  bool queueEmpty() const { return queue_.empty(); }
  // Consume a leading pause (the runner does this between wakes).
  bool takePause() {
    if (queue_.empty() || queue_.front().button != Button::kNone) return false;
    queue_.pop_front();
    return true;
  }
  // The button that will wake the watch next (removes it from the queue).
  Button takeWakeButton() {
    if (queue_.empty() || queue_.front().button == Button::kNone) return Button::kNone;
    const ButtonEvent e = queue_.front();
    queue_.pop_front();
    lastInput = label(e);
    return e.button;
  }

  static const char *label(const ButtonEvent &e) {
    switch (e.button) {
      case Button::kMenu: return "MENU";
      case Button::kBack: return "BACK";
      case Button::kUp: return e.repeat ? "UP-held" : "UP";
      case Button::kDown: return e.repeat ? "DOWN-held" : "DOWN";
      default: return "none";
    }
  }

  // Jump the clock forward, e.g. to the next minute while "asleep".
  void sleepSeconds(int64_t s) { elapsedMs_ += static_cast<uint64_t>(s) * 1000; }
  void sleepUntilNextMinute() {
    const EpochSeconds now = utcNow();
    sleepSeconds(60 - floorMod(now, 60));
  }

  // The last input the app received ("M", "U", "timeout", "tick"...), so
  // the script runner can name frames after what caused them.
  const char *lastInput = "boot";

  // What happened, for tests.
  int frames = 0, fullRefreshes = 0, vibrations = 0, syncs = 0, settingsSaves = 0;
  Settings savedSettings{};
  bool hasSavedSettings = false;
  uint32_t savedHistory[7] = {};

  // ---- Platform -----------------------------------------------------------------
  EpochSeconds utcNow() override { return bootUtc + clockOffset_ + static_cast<EpochSeconds>(elapsedMs_ / 1000); }
  void setUtc(EpochSeconds utc) override { clockOffset_ = utc - bootUtc - static_cast<EpochSeconds>(elapsedMs_ / 1000); }
  uint32_t millis() override { return static_cast<uint32_t>(elapsedMs_); }

  ButtonEvent nextButton(uint32_t timeoutMs) override {
    // A scripted wearer presses at a human pace, after the screen has caught
    // up, so a mere poll (timeout 0) never finds anything waiting. Set
    // `fastFingers` to have every queued press already waiting instead.
    if (timeoutMs == 0 && !fastFingers) return {};
    if (!queue_.empty() && queue_.front().button != Button::kNone) {
      const ButtonEvent e = queue_.front();
      queue_.pop_front();
      elapsedMs_ += 150;  // a human between presses
      lastInput = label(e);
      return e;
    }
    if (timeoutMs == 0) return {};  // just polling: nothing waiting
    if (!queue_.empty()) queue_.pop_front();  // a pause is used up by one timeout
    elapsedMs_ += timeoutMs;
    lastInput = "timeout";
    return {};
  }

  void present(const Canvas &frame, Refresh refresh, bool) override {
    ++frames;
    if (refresh == Refresh::kFull) ++fullRefreshes;
    elapsedMs_ += refresh == Refresh::kFull ? 2600 : 450;  // like the real panel
    if (onFrame) onFrame(frame, refresh);
  }
  void vibrate(uint16_t onMs, uint16_t offMs, uint8_t pulses) override {
    ++vibrations;
    elapsedMs_ += static_cast<uint64_t>(onMs + offMs) * pulses;
  }

  float batteryVolts() override { return volts; }
  uint32_t stepCount() override { return steps; }
  void resetStepCount() override { steps = 0; }

  bool loadSettings(Settings &out) override {
    if (!hasSavedSettings) return false;
    out = savedSettings;
    return true;
  }
  void saveSettings(const Settings &s) override {
    savedSettings = s;
    hasSavedSettings = true;
    ++settingsSaves;
  }
  bool loadStepHistory(uint32_t (&days)[7]) override {
    memcpy(days, savedHistory, sizeof days);
    return true;
  }
  void saveStepHistory(const uint32_t (&days)[7]) override { memcpy(savedHistory, days, sizeof savedHistory); }

  bool wifiConfigured() override { return wifi; }
  SyncResult sync(float, float, bool wantWeather) override {
    ++syncs;
    elapsedMs_ += 4000;  // connecting takes a while
    SyncResult r;
    if (!wifi) return r;
    r.wifiConnected = true;
    r.timeUpdated = true;
    r.clockErrorSeconds = clockDriftSeconds;
    clockOffset_ -= clockDriftSeconds;
    if (wantWeather) {
      r.weatherUpdated = true;
      r.weather = cannedWeather;
      r.weather.fetchedAt = utcNow();
    }
    return r;
  }
  bool runWifiPortal(uint16_t) override {
    elapsedMs_ += 20000;
    wifi = true;
    return true;
  }
  const char *wifiPortalName() override { return "Liminal Setup"; }

  Diagnostics diagnostics() override {
    Diagnostics d;
    d.builtForRevision = 20;
    d.detectedRevision = 20;
    d.rtcOk = true;
    d.accelerometerOk = true;
    d.batteryVolts = volts;
    d.freeHeapBytes = 214000;
    d.wakeCount = 1234;
    snprintf(d.wifiSsid, sizeof d.wifiSsid, "%s", wifi ? "HomeNetwork" : "");
    snprintf(d.firmwareVersion, sizeof d.firmwareVersion, "sim");
    return d;
  }

 private:
  static WeatherReport defaultWeather() {
    WeatherReport w;
    w.valid = true;
    w.temperatureC = 8.4f;
    w.highC = 10.1f;
    w.lowC = 4.2f;
    w.sky = Sky::kCloudy;
    w.isDay = false;
    return w;
  }

  std::deque<ButtonEvent> queue_;
  uint64_t elapsedMs_ = 0;
  EpochSeconds clockOffset_ = 0;  // set by setUtc and by syncs
};

}  // namespace liminal
