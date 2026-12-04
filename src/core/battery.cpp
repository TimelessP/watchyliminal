// battery.cpp: piecewise-linear LiPo discharge curve. See battery.h.

#include "battery.h"

namespace liminal {
namespace {

struct Point {
  float volts;
  uint8_t percent;
};

// Typical resting voltage of a 1S LiPo at light load, highest first.
constexpr Point kCurve[] = {
    {4.18f, 100}, {4.10f, 92}, {4.02f, 84}, {3.95f, 75}, {3.88f, 65},
    {3.82f, 55}, {3.78f, 45}, {3.75f, 35}, {3.72f, 25}, {3.68f, 15},
    {3.62f, 8},  {3.55f, 4},  {3.45f, 1},  {3.30f, 0},
};
constexpr int kPoints = sizeof(kCurve) / sizeof(kCurve[0]);

}  // namespace

uint8_t batteryPercent(float volts) {
  if (volts >= kCurve[0].volts) return 100;
  for (int i = 1; i < kPoints; ++i) {
    if (volts >= kCurve[i].volts) {
      const Point &hi = kCurve[i - 1], &lo = kCurve[i];
      const float f = (volts - lo.volts) / (hi.volts - lo.volts);
      return static_cast<uint8_t>(lo.percent + f * (hi.percent - lo.percent) + 0.5f);
    }
  }
  return 0;
}

}  // namespace liminal
