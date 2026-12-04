// platform.h: everything the app needs from the outside world.
//
// The app (src/app) decides *what* to do; a Platform knows *how* on a given
// machine. There are two implementations:
//
//   src/platform/esp32/  the real watch: e-paper, buttons, RTC, Wi-Fi...
//   src/platform/sim/    a host simulator: frames become PNGs, button
//                        presses come from a script, time is fake.
//
// Keeping this interface small and free of Arduino types is what makes the
// app testable on a computer.

#pragma once

#include <stdint.h>

#include "core/buttons.h"
#include "core/civil_time.h"
#include "core/settings.h"
#include "core/weather.h"
#include "gfx/canvas.h"

namespace liminal {

enum class WakeReason : uint8_t {
  kColdBoot,    // power-on, reset or fresh firmware
  kMinuteTick,  // the RTC's once-a-minute alarm
  kButton,      // a button press woke us from deep sleep
};

enum class Refresh : uint8_t {
  kPartial,  // fast (~0.4 s), no flashing, may leave faint ghosting
  kFull,     // slow (~2.5 s), flashes black/white, perfectly clean
};

// Outcome of a Wi-Fi round trip (see Platform::sync).
struct SyncResult {
  bool wifiConnected = false;
  bool timeUpdated = false;
  int32_t clockErrorSeconds = 0;  // how far off the RTC was (+ = RTC was fast)
  bool weatherUpdated = false;
  WeatherReport weather;
};

// Facts for the About screen.
struct Diagnostics {
  uint8_t builtForRevision = 0;   // from the build environment
  uint8_t detectedRevision = 0;   // probed at boot (0 = unknown)
  bool rtcOk = false;
  bool rtcLostPower = false;      // the RTC reported a low-voltage reset
  bool accelerometerOk = false;
  float batteryVolts = 0;
  uint32_t freeHeapBytes = 0;
  uint32_t wakeCount = 0;
  char wifiSsid[33] = "";
  char firmwareVersion[16] = "";
};

class Platform {
 public:
  virtual ~Platform() = default;

  // ---- time --------------------------------------------------------------
  virtual EpochSeconds utcNow() = 0;
  virtual void setUtc(EpochSeconds utc) = 0;
  virtual uint32_t millis() = 0;  // monotonic, since boot

  // ---- input -------------------------------------------------------------
  // Waits up to `timeoutMs` for a button event (0 = just poll). Presses that
  // happen while the display is refreshing are queued, never lost.
  virtual ButtonEvent nextButton(uint32_t timeoutMs) = 0;

  // ---- output ------------------------------------------------------------
  virtual void present(const Canvas &frame, Refresh refresh, bool darkBorder) = 0;
  virtual void vibrate(uint16_t onMs, uint16_t offMs, uint8_t pulses) = 0;

  // ---- sensors -----------------------------------------------------------
  virtual float batteryVolts() = 0;
  virtual uint32_t stepCount() = 0;
  virtual void resetStepCount() = 0;

  // ---- persistent storage (survives power loss) ---------------------------
  virtual bool loadSettings(Settings &out) = 0;
  virtual void saveSettings(const Settings &s) = 0;
  virtual bool loadStepHistory(uint32_t (&days)[7]) = 0;
  virtual void saveStepHistory(const uint32_t (&days)[7]) = 0;

  // ---- network (slow: seconds) -------------------------------------------
  virtual bool wifiConfigured() = 0;
  // Connects to the saved network, sets the RTC from NTP and, if asked,
  // fetches the weather for a location. Always disconnects before returning.
  virtual SyncResult sync(float latitude, float longitude, bool wantWeather) = 0;
  // Starts the "Liminal Setup" access point and captive portal so a phone can
  // enter Wi-Fi credentials. Blocks until saved or `timeoutSeconds` pass.
  virtual bool runWifiPortal(uint16_t timeoutSeconds) = 0;
  virtual const char *wifiPortalName() = 0;

  virtual Diagnostics diagnostics() = 0;
};

}  // namespace liminal
