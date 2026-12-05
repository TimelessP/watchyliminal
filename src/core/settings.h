// settings.h: everything the wearer can change, in one plain struct.
//
// The struct is copied byte-for-byte into the ESP32's non-volatile storage
// (NVS) and into RTC memory, so it must stay "plain old data": fixed-size
// arrays, no pointers, no std::string. If you add or reorder fields, bump
// kVersion; a stored blob with an unknown version is discarded and defaults
// are used, which is always safe. A version whose layout is unchanged can be
// upgraded in place instead (see sanitize).
//
// Versions:
//   1  1.0.0
//   2  same layout; the Picture face became part of the default rotation
//
// Build-time defaults can be overridden without touching this file: copy
// include/user_config.example.h to include/user_config.h (git-ignored).

#pragma once

#include <stdint.h>

namespace liminal {

// The watch faces, in the order UP/DOWN cycles through them.
enum class Face : uint8_t {
  kTime = 0,  // the main face: time, date, steps, weather, sunset
  kCalendar,  // the month at a glance
  kSky,       // sunrise, sunset, day length, the Moon
  kActivity,  // steps, the week's steps, battery, the year
  kWorld,     // three other cities
  kLogo,      // a full-screen picture, last in the rotation
  kCount,
};

struct Settings {
  static constexpr uint16_t kVersion = 2;
  static constexpr int kZoneIdLen = 40;
  static constexpr int kWorldClocks = 3;

  uint16_t version;
  char homeZone[kZoneIdLen];                   // IANA id, e.g. "Europe/London"
  char worldZones[kWorldClocks][kZoneIdLen];   // for the World face
  bool darkMode;         // white on black
  bool clock24h;         // 24-hour clock (else 12-hour with AM/PM)
  bool hourlyChime;      // buzz on the hour...
  uint8_t quietFrom;     // ...except from this hour (local, 0-23)
  uint8_t quietTo;       // ...until this hour
  uint16_t stepGoal;     // daily step target
  bool fahrenheit;       // temperatures in F
  bool weatherEnabled;   // fetch weather when Wi-Fi is configured
  uint8_t syncMinutes;   // how often to fetch weather (and check the time)
  bool weekStartsSunday; // calendar layout
  uint8_t enabledFaces;  // bit n set = Face n is in the UP/DOWN rotation
};

// Fills `s` with defaults (user_config.h overrides respected).
void setDefaults(Settings &s);

// Repairs anything out of range (after loading from storage). Returns true
// if `s` was already valid.
bool sanitize(Settings &s);

bool faceEnabled(const Settings &s, Face f);

}  // namespace liminal
