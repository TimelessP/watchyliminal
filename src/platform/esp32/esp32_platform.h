// esp32_platform.h: the Platform for a real Watchy.
//
// One object owns all the hardware: the e-paper panel, the buttons, the RTC,
// the accelerometer, the vibration motor, flash storage and Wi-Fi.
// src/main.cpp creates it once per wake, hands it to the App, then puts the
// watch back to sleep.
//
// Saving power
// ------------
// The watch spends ~99% of its life in deep sleep (~0.1 mA). Awake, it
// avoids burning the CPU while waiting:
//   * during a display refresh (~0.45 s partial, ~2.6 s full) it naps in
//     5 ms light sleeps, sampling the buttons between naps, so presses made
//     while the screen is busy are queued rather than lost;
//   * while waiting for the next press it light-sleeps until a button goes
//     down or the wait times out.

#pragma once

#include "app/platform.h"
#include "core/buttons.h"
#include "pcf8563.h"

namespace liminal {

class Esp32Platform : public Platform {
 public:
  // Called once, first thing after waking. `reason` and `wakeButton` come
  // from the ESP32's wake-up cause (see main.cpp).
  void begin(WakeReason reason, Button wakeButton);

  // Arms the RTC for the next minute. False means the minute turned while
  // we were busy and needs drawing before we sleep (see Pcf8563).
  bool armMinuteAlarm() { return rtc_.armMinuteAlarm(); }

  // Powers everything down and sleeps until the next minute or a button.
  [[noreturn]] void deepSleep();

  // Detected board revision: 10, 15, 20 or 0 if unknown. Cold boot only.
  uint8_t detectRevision();

  // ---- Platform -----------------------------------------------------------
  EpochSeconds utcNow() override;
  void setUtc(EpochSeconds utc) override;
  uint32_t millis() override;
  ButtonEvent nextButton(uint32_t timeoutMs) override;
  void present(const Canvas &frame, Refresh refresh, bool darkBorder) override;
  void vibrate(uint16_t onMs, uint16_t offMs, uint8_t pulses) override;
  float batteryVolts() override;
  uint32_t stepCount() override;
  void resetStepCount() override;
  bool loadSettings(Settings &out) override;
  void saveSettings(const Settings &s) override;
  bool loadStepHistory(uint32_t (&days)[7]) override;
  void saveStepHistory(const uint32_t (&days)[7]) override;
  bool wifiConfigured() override;
  SyncResult sync(float latitude, float longitude, bool wantWeather) override;
  bool runWifiPortal(uint16_t timeoutSeconds) override;
  const char *wifiPortalName() override { return "Liminal Setup"; }
  Diagnostics diagnostics() override;

 private:
  static void busyCallback(const void *self);
  uint8_t readButtonLevels();
  void sampleButtons();  // feed the tracker, queue any event
  void configureAccelerometer();
  bool readStepCounter(uint32_t &out);
  void lookUpSavedNetwork();
  bool connectWifi(uint32_t timeoutMs);
  void wifiOff();
  bool syncTime(SyncResult &r);
  bool fetchWeather(float latitude, float longitude, WeatherReport &out);

  Pcf8563 rtc_;
  ButtonTracker buttons_;
  static constexpr int kQueueSize = 16;
  ButtonEvent queue_[kQueueSize];
  int queueHead_ = 0, queueCount_ = 0;
  bool displayReady_ = false;
  bool rtcOk_ = false;
  float volts_ = 0;  // cached: the ADC reads low while the radio is on
};

}  // namespace liminal
