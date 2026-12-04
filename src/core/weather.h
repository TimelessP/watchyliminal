// weather.h: the little weather report the watch keeps.
//
// Weather comes from Open-Meteo (https://open-meteo.com), which is free and
// needs no API key, so it works out of the box for anyone. The firmware asks
// for the current temperature and WMO weather code at the home city's
// coordinates (see src/platform/esp32/network.cpp).

#pragma once

#include <stdint.h>

#include "civil_time.h"

namespace liminal {

// What we can draw. Many WMO codes collapse into each icon.
enum class Sky : uint8_t {
  kUnknown, kClear, kPartlyCloudy, kCloudy, kFog, kDrizzle, kRain, kSnow, kThunder,
};

struct WeatherReport {
  bool valid = false;
  EpochSeconds fetchedAt = 0;  // UTC
  float temperatureC = 0;
  float highC = 0;
  float lowC = 0;
  Sky sky = Sky::kUnknown;
  bool isDay = true;
};

// WMO 4677 "present weather" codes as used by Open-Meteo:
// https://open-meteo.com/en/docs (section "WMO Weather interpretation codes").
Sky skyFromWmoCode(int code);

// Short label for the sky, e.g. "CLOUDY".
const char *skyLabel(Sky sky);

// Celsius to whole degrees in the wearer's unit, rounded half away from zero.
int displayTemperature(float celsius, bool fahrenheit);

}  // namespace liminal
