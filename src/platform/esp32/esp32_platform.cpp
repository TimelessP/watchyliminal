// esp32_platform.cpp: see esp32_platform.h.

#include "esp32_platform.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <Wire.h>
#include <esp_sleep.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <sys/time.h>

#include <ArduinoJson.h>

// From the Watchy library: the panel driver and the accelerometer driver.
#include <Display.h>
#include <bma.h>

#include "pins.h"
#include "version.h"

namespace liminal {

namespace {

// ---- state that must survive deep sleep (RTC slow memory) --------------------
RTC_DATA_ATTR uint32_t gStepBaseline = 0;   // accelerometer count at local midnight
RTC_DATA_ATTR char gSsid[33] = "";          // saved Wi-Fi network, "" if none
RTC_DATA_ATTR uint8_t gDetectedRevision = 0;
RTC_DATA_ATTR bool gRtcLostPower = false;
RTC_DATA_ATTR bool gAccelerometerOk = false;

// The panel. GxEPD2's driver keeps its own state, so one global instance.
WatchyDisplay gEpd;

constexpr uint8_t kAccelAddress = 0x18;
constexpr uint8_t kAccelChipIdReg = 0x00;  // reads 0x13 on a BMA423
constexpr uint8_t kAccelStepCountReg = 0x1E;  // 4 bytes, little-endian

// Plain I2C helpers in the shape the BMA423 driver wants.
uint16_t i2cRead(uint8_t address, uint8_t reg, uint8_t *data, uint16_t len) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 1;
  if (Wire.requestFrom(address, static_cast<uint8_t>(len)) != len) return 1;
  for (uint16_t i = 0; i < len; ++i) data[i] = static_cast<uint8_t>(Wire.read());
  return 0;
}
uint16_t i2cWrite(uint8_t address, uint8_t reg, uint8_t *data, uint16_t len) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(data, len);
  return Wire.endTransmission() == 0 ? 0 : 1;
}
void delayMs(uint32_t ms) { delay(ms); }

// A short light sleep: the CPU stops, timers and RAM keep going.
void nap(uint32_t us) {
  esp_sleep_enable_timer_wakeup(us);
  esp_light_sleep_start();
}

}  // namespace

// ---------------------------------------------------------------------------
// Wake-up

void Esp32Platform::begin(WakeReason reason, Button wakeButton) {
  Wire.begin(pins::kI2cSda, pins::kI2cScl);
  for (uint8_t pin : {pins::kMenu, pins::kBack, pins::kUp, pins::kDown}) pinMode(pin, INPUT);  // external pull-downs

  // The button that woke us counts as pressed even if it is already up.
  buttons_.reset(readButtonLevels(), ::millis());
  buttons_.seedWakeButton(wakeButton, ::millis());

  rtcOk_ = rtc_.present();
  if (reason != WakeReason::kColdBoot) return;

  // ---- cold boot only ----
  EpochSeconds now = 0;
  bool lowVoltage = false;
  if (rtcOk_ && rtc_.read(now, lowVoltage) && lowVoltage) {
    // The RTC lost power, so its time is meaningless. Park it at 2000-01-01,
    // which the app recognises as "time not set".
    gRtcLostPower = true;
    rtc_.write(946684800);
  }
  configureAccelerometer();
  lookUpSavedNetwork();
}

uint8_t Esp32Platform::detectRevision() {
  // v1.0 has a DS3231 RTC at 0x68; v1.5 and v2.0 a PCF8563 at 0x51.
  Wire.beginTransmission(0x68);
  if (Wire.endTransmission() == 0) return gDetectedRevision = 10;
  if (!rtc_.present()) return gDetectedRevision = 0;
  // v1.5 and v2.0 differ on GPIO35: battery voltage through a 1:2 divider
  // on v1.5 (1.6-2.1 V), the UP button with a pull-down on v2.0 (0 V, or
  // 3.3 V while pressed). Measuring volts, rather than reading a digital
  // level as the Watchy library does, tells these apart reliably.
  analogSetPinAttenuation(35, ADC_11db);
  uint32_t mv = 0;
  for (int i = 0; i < 4; ++i) mv += analogReadMilliVolts(35);
  mv /= 4;
  pinMode(35, INPUT);
  return gDetectedRevision = (mv > 1200 && mv < 2600) ? 15 : 20;
}

// ---------------------------------------------------------------------------
// Time

EpochSeconds Esp32Platform::utcNow() {
  EpochSeconds t = 0;
  bool lowVoltage = false;
  if (!rtcOk_ || !rtc_.read(t, lowVoltage)) return 0;
  return t;
}

void Esp32Platform::setUtc(EpochSeconds utc) {
  rtc_.write(utc);
  gRtcLostPower = false;
}

uint32_t Esp32Platform::millis() { return ::millis(); }

// ---------------------------------------------------------------------------
// Buttons

uint8_t Esp32Platform::readButtonLevels() {
  uint8_t levels = 0;
  if (digitalRead(pins::kMenu)) levels |= buttonBit(Button::kMenu);
  if (digitalRead(pins::kBack)) levels |= buttonBit(Button::kBack);
  if (digitalRead(pins::kUp)) levels |= buttonBit(Button::kUp);
  if (digitalRead(pins::kDown)) levels |= buttonBit(Button::kDown);
  return levels;
}

void Esp32Platform::sampleButtons() {
  const ButtonEvent e = buttons_.update(::millis(), readButtonLevels());
  if (!e) return;
  if (queueCount_ == kQueueSize) return;  // a full queue drops the newest press
  queue_[(queueHead_ + queueCount_) % kQueueSize] = e;
  ++queueCount_;
}

ButtonEvent Esp32Platform::nextButton(uint32_t timeoutMs) {
  const uint32_t start = ::millis();
  for (;;) {
    sampleButtons();
    if (queueCount_ > 0) {
      const ButtonEvent e = queue_[queueHead_];
      queueHead_ = (queueHead_ + 1) % kQueueSize;
      --queueCount_;
      static const char *const kNames[] = {"-", "MENU", "BACK", "UP", "DOWN"};
      Serial.printf("button: %s%s at %lu ms\n", kNames[static_cast<int>(e.button)], e.repeat ? " (held)" : "",
                    static_cast<unsigned long>(::millis()));
      return e;
    }
    const uint32_t waited = ::millis() - start;
    if (waited >= timeoutMs) return {};
    const uint32_t left = timeoutMs - waited;

    if (readButtonLevels() != 0 || buttons_.anyHeld()) {
      // A button is down (or just released): watch it closely for
      // debouncing and auto-repeat.
      nap(left < 5 ? left * 1000 : 5000);
      continue;
    }
    // All buttons up: sleep until one goes down, or the time runs out.
    for (uint8_t pin : {pins::kMenu, pins::kBack, pins::kUp, pins::kDown}) {
      gpio_wakeup_enable(static_cast<gpio_num_t>(pin), GPIO_INTR_HIGH_LEVEL);
    }
    esp_sleep_enable_gpio_wakeup();
    Serial.flush();
    nap(left * 1000ULL);
    for (uint8_t pin : {pins::kMenu, pins::kBack, pins::kUp, pins::kDown}) {
      gpio_wakeup_disable(static_cast<gpio_num_t>(pin));
    }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  }
}

// ---------------------------------------------------------------------------
// Display

// GxEPD2 calls this over and over while the panel is busy refreshing. The
// Watchy library's version light-sleeps until the refresh ends, which means
// a button tapped during a refresh is never seen: one reason the old
// firmware "missed" presses. Ours naps in 5 ms steps and samples the
// buttons in between, so the press is queued and handled next.
void Esp32Platform::busyCallback(const void *self) {
  auto *p = const_cast<Esp32Platform *>(static_cast<const Esp32Platform *>(self));
  p->sampleButtons();
  gpio_wakeup_enable(static_cast<gpio_num_t>(pins::kDisplayBusy), GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  nap(5000);
  p->sampleButtons();
}

void Esp32Platform::present(const Canvas &frame, Refresh refresh, bool darkBorder) {
  if (!displayReady_) {
    gEpd.initWatchy();  // after deep sleep the panel keeps its image; no clearing needed
    gEpd.setBusyCallback(busyCallback, this);
    displayReady_ = true;
  }
  Serial.flush();  // light sleep garbles serial output in flight
  gEpd.setDarkBorder(darkBorder);
  // GxEPD2 wants 1 = white; our canvas has 1 = black, hence invert = true.
  const uint8_t *bits = frame.data();
  const bool partial = refresh == Refresh::kPartial;
  if (partial) {
    gEpd.writeImage(bits, 0, 0, Canvas::kWidth, Canvas::kHeight, true, false, false);
  } else {
    gEpd.writeImageForFullRefresh(bits, 0, 0, Canvas::kWidth, Canvas::kHeight, true, false, false);
  }
  gEpd.refresh(partial);
  // The controller compares new and old images for partial refreshes; make
  // "old" match what is now on screen.
  gEpd.writeImageAgain(bits, 0, 0, Canvas::kWidth, Canvas::kHeight, true, false, false);
  gpio_wakeup_disable(static_cast<gpio_num_t>(pins::kDisplayBusy));
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
}

void Esp32Platform::vibrate(uint16_t onMs, uint16_t offMs, uint8_t pulses) {
  pinMode(pins::kVibration, OUTPUT);
  for (uint8_t i = 0; i < pulses; ++i) {
    digitalWrite(pins::kVibration, HIGH);
    delay(onMs);
    digitalWrite(pins::kVibration, LOW);
    delay(offMs);
  }
}

// ---------------------------------------------------------------------------
// Sensors

float Esp32Platform::batteryVolts() {
  if (volts_ > 0) return volts_;
  // The battery is wired through a 1:2 divider. analogReadMilliVolts applies
  // the chip's factory ADC calibration; averaging smooths the noise.
  analogReadResolution(12);
  analogSetPinAttenuation(pins::kBatteryAdc, ADC_11db);
  uint32_t mv = 0;
  for (int i = 0; i < 8; ++i) mv += analogReadMilliVolts(pins::kBatteryAdc);
  volts_ = static_cast<float>(mv) / 8.0f * 2.0f / 1000.0f;
  return volts_;
}

void Esp32Platform::configureAccelerometer() {
  // Adapted from Watchy::_bmaConfig() in the Watchy library (MIT licence,
  // SQFMI): 100 Hz, +/-2 g, continuous mode, axes remapped to the watch's
  // orientation, step counter on. begin() resets the chip and uploads its
  // feature firmware, so this happens on cold boot only.
  static BMA423 bma;
  gAccelerometerOk = false;
  gStepBaseline = 0;
  if (!bma.begin(i2cRead, i2cWrite, delayMs, kAccelAddress)) return;
  Acfg cfg;
  cfg.odr = BMA4_OUTPUT_DATA_RATE_100HZ;
  cfg.range = BMA4_ACCEL_RANGE_2G;
  cfg.bandwidth = BMA4_ACCEL_NORMAL_AVG4;
  cfg.perf_mode = BMA4_CONTINUOUS_MODE;
  bma.setAccelConfig(cfg);
  bma.enableAccel();
  struct bma423_axes_remap remap;
  remap.x_axis = 1;
  remap.x_axis_sign = 0xFF;
  remap.y_axis = 0;
  remap.y_axis_sign = 0xFF;
  remap.z_axis = 2;
  remap.z_axis_sign = 0xFF;
  bma.setRemapAxes(&remap);
  bma.enableFeature(BMA423_STEP_CNTR, true);
  bma.resetStepCounter();
  uint8_t id = 0;
  gAccelerometerOk = i2cRead(kAccelAddress, kAccelChipIdReg, &id, 1) == 0 && id == 0x13;
}

bool Esp32Platform::readStepCounter(uint32_t &out) {
  uint8_t b[4];
  if (i2cRead(kAccelAddress, kAccelStepCountReg, b, 4) != 0) return false;
  out = b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24);
  return true;
}

// The accelerometer counts steps forever; "today" is the count since the
// last local midnight. Keeping a baseline (instead of resetting the chip's
// counter) needs no driver state, so a plain register read is enough.
uint32_t Esp32Platform::stepCount() {
  uint32_t raw = 0;
  if (!readStepCounter(raw)) return 0;
  if (raw < gStepBaseline) gStepBaseline = 0;  // the chip was reset behind our back
  return raw - gStepBaseline;
}

void Esp32Platform::resetStepCount() {
  uint32_t raw = 0;
  if (readStepCounter(raw)) gStepBaseline = raw;
}

// ---------------------------------------------------------------------------
// Flash storage (NVS), written only when something changes

namespace {
constexpr const char *kNamespace = "liminal";
}

bool Esp32Platform::loadSettings(Settings &out) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return false;
  const bool ok = prefs.getBytesLength("settings") == sizeof(Settings) &&
                  prefs.getBytes("settings", &out, sizeof(Settings)) == sizeof(Settings);
  prefs.end();
  return ok;  // the app sanitizes whatever it gets
}

void Esp32Platform::saveSettings(const Settings &s) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putBytes("settings", &s, sizeof s);
  prefs.end();
}

bool Esp32Platform::loadStepHistory(uint32_t (&days)[7]) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return false;
  const bool ok = prefs.getBytes("steps", days, sizeof days) == sizeof days;
  prefs.end();
  if (!ok) memset(days, 0, sizeof days);
  return ok;
}

void Esp32Platform::saveStepHistory(const uint32_t (&days)[7]) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putBytes("steps", days, sizeof days);
  prefs.end();
}

// ---------------------------------------------------------------------------
// Wi-Fi
//
// Credentials live where the ESP32 Wi-Fi stack keeps them (its own flash
// area), saved there by the setup portal. A network set up with other
// Watchy firmware is found and used as well.

void Esp32Platform::lookUpSavedNetwork() {
  WiFi.mode(WIFI_STA);
  wifi_config_t conf = {};
  gSsid[0] = '\0';
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) {
    memcpy(gSsid, conf.sta.ssid, 32);
    gSsid[32] = '\0';
  }
  wifiOff();
}

bool Esp32Platform::wifiConfigured() { return gSsid[0] != '\0'; }

bool Esp32Platform::connectWifi(uint32_t timeoutMs) {
  WiFi.mode(WIFI_STA);
  WiFi.begin();  // the saved network
  const uint32_t start = ::millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (::millis() - start > timeoutMs) return false;
    delay(50);
  }
  return true;
}

void Esp32Platform::wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

bool Esp32Platform::syncTime(SyncResult &r) {
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com", "time.google.com");
  const uint32_t start = ::millis();
  while (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) {
    if (::millis() - start > 10000) return false;
    delay(20);
  }
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  const EpochSeconds rtcBefore = utcNow();
  r.clockErrorSeconds = static_cast<int32_t>(rtcBefore - tv.tv_sec);
  gettimeofday(&tv, nullptr);
  if (!rtc_.writeAligned(tv.tv_sec, static_cast<uint32_t>(tv.tv_usec))) return false;
  gRtcLostPower = false;
  return true;
}

bool Esp32Platform::fetchWeather(float latitude, float longitude, WeatherReport &out) {
  // Open-Meteo: free, no API key, no account. Plain HTTP keeps it fast and
  // small; the request carries only the home city's coordinates.
  char url[320];
  snprintf(url, sizeof url,
           "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=1",
           latitude, longitude);
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(6000);
  if (!http.begin(url)) return false;
  const int code = http.GET();
  if (code != 200) {
    // Negative codes are connection errors (see HTTPClient.h), e.g. -1
    // "connection refused", -11 "read timeout".
    Serial.printf("weather: HTTP %d %s\n", code, code < 0 ? HTTPClient::errorToString(code).c_str() : "");
    http.end();
    return false;
  }
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err) {
    Serial.printf("weather: bad JSON (%s)\n", err.c_str());
    return false;
  }
  JsonObject current = doc["current"];
  if (current.isNull() || current["temperature_2m"].isNull()) return false;
  out.temperatureC = current["temperature_2m"].as<float>();
  out.sky = skyFromWmoCode(current["weather_code"] | -1);
  out.isDay = (current["is_day"] | 1) == 1;
  out.highC = doc["daily"]["temperature_2m_max"][0] | out.temperatureC;
  out.lowC = doc["daily"]["temperature_2m_min"][0] | out.temperatureC;
  out.fetchedAt = utcNow();
  out.valid = true;
  return true;
}

SyncResult Esp32Platform::sync(float latitude, float longitude, bool wantWeather) {
  SyncResult r;
  batteryVolts();  // measure before the radio's current draw skews the reading
  if (!wifiConfigured()) return r;
  if (connectWifi(12000)) {
    r.wifiConnected = true;
    r.timeUpdated = syncTime(r);
    if (wantWeather) {
      // One retry: a fresh connection sometimes fails its first request
      // (DNS or TCP hiccups), and a second try costs well under a second.
      r.weatherUpdated = fetchWeather(latitude, longitude, r.weather);
      if (!r.weatherUpdated) {
        delay(500);
        r.weatherUpdated = fetchWeather(latitude, longitude, r.weather);
      }
    }
  }
  wifiOff();
  buttons_.reset(readButtonLevels(), ::millis());
  Serial.printf("sync: wifi %s, time %s (rtc was %+ld s off), weather %s\n", r.wifiConnected ? "ok" : "FAILED",
                r.timeUpdated ? "ok" : "FAILED", static_cast<long>(r.clockErrorSeconds),
                !wantWeather ? "off" : r.weatherUpdated ? "ok" : "FAILED");
  return r;
}

bool Esp32Platform::runWifiPortal(uint16_t timeoutSeconds) {
  // WiFiManager's captive portal: the watch becomes an access point; joining
  // it on a phone opens a page listing nearby networks. BACK cancels.
  WiFiManager wm;
  wm.setTitle("Liminal");
  wm.setConfigPortalBlocking(false);
  wm.setBreakAfterConfig(true);
  wm.startConfigPortal(wifiPortalName());
  bool saved = false;
  const uint32_t start = ::millis();
  while (::millis() - start < timeoutSeconds * 1000UL) {
    if (wm.process()) {
      saved = true;
      break;
    }
    if (digitalRead(pins::kBack)) break;
    delay(10);
  }
  wm.stopConfigPortal();
  wifiOff();
  lookUpSavedNetwork();
  buttons_.reset(readButtonLevels(), ::millis());
  return saved && wifiConfigured();
}

// ---------------------------------------------------------------------------
// About screen facts

Diagnostics Esp32Platform::diagnostics() {
  Diagnostics d;
  d.builtForRevision = LIMINAL_BOARD_REVISION;
  d.detectedRevision = gDetectedRevision;
  d.rtcOk = rtcOk_;
  d.rtcLostPower = gRtcLostPower;
  d.accelerometerOk = gAccelerometerOk;
  d.batteryVolts = batteryVolts();
  d.freeHeapBytes = ESP.getFreeHeap();
  snprintf(d.wifiSsid, sizeof d.wifiSsid, "%s", gSsid);
  snprintf(d.firmwareVersion, sizeof d.firmwareVersion, "%s", LIMINAL_VERSION);
  return d;
}

// ---------------------------------------------------------------------------
// Sleep

void Esp32Platform::deepSleep() {
  if (displayReady_) gEpd.hibernate();  // the panel keeps its image unpowered
  // Pins left as outputs can leak current in deep sleep, so make everything
  // an input, except pins the chip needs (flash, UART). Same list as the
  // Watchy library's deepSleep().
  constexpr uint64_t kKeep = 0b11110001000000110000100111000010ULL;
  for (int pin = 0; pin < GPIO_NUM_MAX; ++pin) {
    if (!((kKeep >> pin) & 1)) pinMode(pin, INPUT);
  }
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);  // drop naps' timer/GPIO wakes
  esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(pins::kRtcInterrupt), 0);  // RTC alarm pulls low
  esp_sleep_enable_ext1_wakeup(pins::kButtonMask, ESP_EXT1_WAKEUP_ANY_HIGH);    // any button
  Serial.flush();
  esp_deep_sleep_start();
}

}  // namespace liminal
