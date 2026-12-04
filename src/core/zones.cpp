// zones.cpp: lookup helpers for the generated table in src/generated/zones.cpp.

#include "zones.h"

#include <string.h>

namespace liminal {

uint16_t findZoneIndex(const char *ianaId, uint16_t fallback) {
  if (ianaId == nullptr) return fallback;
  for (uint16_t i = 0; i < kZoneCount; ++i) {
    if (strcmp(kZones[i].ianaId, ianaId) == 0) return i;
  }
  return fallback;
}

}  // namespace liminal
