// weather.cpp: see weather.h.

#include "weather.h"

namespace liminal {

Sky skyFromWmoCode(int code) {
  if (code == 0 || code == 1) return Sky::kClear;           // clear, mainly clear
  if (code == 2) return Sky::kPartlyCloudy;
  if (code == 3) return Sky::kCloudy;                       // overcast
  if (code == 45 || code == 48) return Sky::kFog;           // fog, rime fog
  if (code >= 51 && code <= 57) return Sky::kDrizzle;       // incl. freezing drizzle
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return Sky::kRain;  // rain, showers
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Sky::kSnow;
  if (code >= 95 && code <= 99) return Sky::kThunder;
  return Sky::kUnknown;
}

const char *skyLabel(Sky sky) {
  switch (sky) {
    case Sky::kClear: return "CLEAR";
    case Sky::kPartlyCloudy: return "PART CLOUD";
    case Sky::kCloudy: return "CLOUDY";
    case Sky::kFog: return "FOG";
    case Sky::kDrizzle: return "DRIZZLE";
    case Sky::kRain: return "RAIN";
    case Sky::kSnow: return "SNOW";
    case Sky::kThunder: return "STORM";
    case Sky::kUnknown: break;
  }
  return "--";
}

int displayTemperature(float celsius, bool fahrenheit) {
  const float v = fahrenheit ? celsius * 9.0f / 5.0f + 32.0f : celsius;
  return static_cast<int>(v < 0 ? v - 0.5f : v + 0.5f);
}

}  // namespace liminal
