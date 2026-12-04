// zones.h: the built-in list of cities the wearer can pick as "home".
//
// The table itself (src/generated/zones.cpp) is generated from the tz
// database by tools/zonegen/gen_zones.py; never edit it by hand.
//
// A city bundles three settings in one choice: the daylight-saving rule, a
// default location for sunrise/sunset and weather, and a readable name.

#pragma once

#include <stdint.h>

namespace liminal {

struct ZoneInfo {
  const char *city;       // display name, upper case, <= 12 chars ("LONDON")
  const char *ianaId;     // "Europe/London": stored in settings, stable
  const char *posixRule;  // "GMT0BST,M3.5.0/1,M10.5.0" (see timezone.h)
  float latitude;         // degrees, north positive
  float longitude;        // degrees, east positive
};

extern const ZoneInfo kZones[];
extern const uint16_t kZoneCount;
extern const char *const kTzdataVersion;  // e.g. "2026f"

// Index of the zone with this IANA id, or `fallback` if not found. Settings
// store the IANA id rather than an index so that reordering or extending the
// table in a future release never silently moves someone to another city.
uint16_t findZoneIndex(const char *ianaId, uint16_t fallback);

}  // namespace liminal
