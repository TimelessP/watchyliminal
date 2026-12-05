// settings.cpp: defaults and validation. See settings.h.

#include "settings.h"

#include <string.h>

#include "zones.h"

// Optional personal overrides; see include/user_config.example.h.
#if defined(__has_include)
#if __has_include("user_config.h")
#include "user_config.h"
#endif
#endif

#ifndef LIMINAL_DEFAULT_ZONE
#define LIMINAL_DEFAULT_ZONE "Europe/London"
#endif
#ifndef LIMINAL_DEFAULT_WORLD_1
#define LIMINAL_DEFAULT_WORLD_1 "America/New_York"
#endif
#ifndef LIMINAL_DEFAULT_WORLD_2
#define LIMINAL_DEFAULT_WORLD_2 "Asia/Tokyo"
#endif
#ifndef LIMINAL_DEFAULT_WORLD_3
#define LIMINAL_DEFAULT_WORLD_3 "Australia/Sydney"
#endif
#ifndef LIMINAL_DEFAULT_24H
#define LIMINAL_DEFAULT_24H true
#endif
#ifndef LIMINAL_DEFAULT_FAHRENHEIT
#define LIMINAL_DEFAULT_FAHRENHEIT false
#endif
#ifndef LIMINAL_DEFAULT_STEP_GOAL
#define LIMINAL_DEFAULT_STEP_GOAL 8000
#endif
#ifndef LIMINAL_DEFAULT_LOGO_FACE
#define LIMINAL_DEFAULT_LOGO_FACE true
#endif

namespace liminal {
namespace {

void copyZone(char *dst, const char *src) {
  strncpy(dst, src, Settings::kZoneIdLen - 1);
  dst[Settings::kZoneIdLen - 1] = '\0';
}

// A zone id is valid if it names a city in the built-in table.
bool zoneValid(const char *id) {
  return memchr(id, '\0', Settings::kZoneIdLen) != nullptr && findZoneIndex(id, 0xFFFF) != 0xFFFF;
}

}  // namespace

void setDefaults(Settings &s) {
  memset(&s, 0, sizeof s);
  s.version = Settings::kVersion;
  copyZone(s.homeZone, LIMINAL_DEFAULT_ZONE);
  copyZone(s.worldZones[0], LIMINAL_DEFAULT_WORLD_1);
  copyZone(s.worldZones[1], LIMINAL_DEFAULT_WORLD_2);
  copyZone(s.worldZones[2], LIMINAL_DEFAULT_WORLD_3);
  s.darkMode = false;
  s.clock24h = LIMINAL_DEFAULT_24H;
  s.hourlyChime = false;
  s.quietFrom = 22;
  s.quietTo = 8;
  s.stepGoal = LIMINAL_DEFAULT_STEP_GOAL;
  s.fahrenheit = LIMINAL_DEFAULT_FAHRENHEIT;
  s.weatherEnabled = true;
  s.syncMinutes = 60;
  s.weekStartsSunday = false;
  s.enabledFaces = 0;
  for (int f = 0; f < static_cast<int>(Face::kCount); ++f) s.enabledFaces |= static_cast<uint8_t>(1u << f);
  if (!LIMINAL_DEFAULT_LOGO_FACE) s.enabledFaces &= static_cast<uint8_t>(~(1u << static_cast<int>(Face::kLogo)));
}

bool sanitize(Settings &s) {
  bool ok = true;
  auto fix = [&ok](bool condition) {
    if (!condition) ok = false;
    return !condition;
  };
  // Version 1 has the same layout as 2; it only lacked the Picture face in
  // the rotation, which 2 turns on (it can be switched off again under
  // Display > Faces).
  if (s.version == 1) {
    s.enabledFaces |= static_cast<uint8_t>(1u << static_cast<int>(Face::kLogo));
    s.version = 2;
    ok = false;
  }
  if (fix(s.version == Settings::kVersion)) {
    setDefaults(s);
    return false;
  }
  // A city this firmware does not know (say, settings saved by a newer
  // version) falls back to the build's default home.
  if (fix(zoneValid(s.homeZone))) copyZone(s.homeZone, LIMINAL_DEFAULT_ZONE);
  for (auto &z : s.worldZones)
    if (fix(zoneValid(z))) copyZone(z, "Etc/UTC");
  if (fix(s.quietFrom < 24)) s.quietFrom = 22;
  if (fix(s.quietTo < 24)) s.quietTo = 8;
  if (fix(s.stepGoal >= 1000 && s.stepGoal <= 50000)) s.stepGoal = 8000;
  if (fix(s.syncMinutes == 30 || s.syncMinutes == 60 || s.syncMinutes == 120 || s.syncMinutes == 240))
    s.syncMinutes = 60;
  // The time face can never be switched off: it is home.
  if (fix(s.enabledFaces & 1u)) s.enabledFaces |= 1u;
  return ok;
}

bool faceEnabled(const Settings &s, Face f) { return (s.enabledFaces >> static_cast<int>(f)) & 1u; }

}  // namespace liminal
