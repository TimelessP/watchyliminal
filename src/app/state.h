// state.h: what the watch remembers between wake-ups.
//
// The ESP32 spends almost all its life in deep sleep, where RAM is switched
// off except for 8 KB of "RTC slow memory". Anything that must survive from
// one minute to the next lives in this struct, which the ESP32 platform
// places in that memory (RTC_DATA_ATTR in src/platform/esp32/main.cpp).
//
// RTC memory does not survive a power loss or a reset, so anything the
// wearer would hate to lose (settings, step history) is also written to
// flash; see Platform::saveSettings / saveStepHistory.

#pragma once

#include <stdint.h>

#include "core/civil_time.h"
#include "core/settings.h"
#include "core/weather.h"

namespace liminal {

struct PersistentState {
  static constexpr uint32_t kMagic = 0x4C494D31;  // "LIM1": bump if the layout changes

  uint32_t magic = 0;          // equals kMagic once initialised
  Settings settings;

  // ---- display --------------------------------------------------------------
  uint8_t face = 0;            // current Face
  uint8_t partialsSinceFull = 0;  // ghosting control, see App::present
  bool shownDark = false;         // theme of the image now on the panel

  // ---- time ---------------------------------------------------------------
  bool timeValid = false;      // false until set by hand or by NTP
  EpochSeconds lastTimeSync = 0;
  int32_t lastClockError = 0;  // seconds the RTC was off at the last sync

  // ---- steps -----------------------------------------------------------------
  DayNumber stepsDay = 0;      // local date the accelerometer count belongs to
  uint32_t stepHistory[7] = {};  // [0] = yesterday ... [6] = a week ago

  // ---- network ------------------------------------------------------------
  WeatherReport weather;
  EpochSeconds lastSyncAttempt = 0;

  uint32_t wakeCount = 0;
};

}  // namespace liminal
