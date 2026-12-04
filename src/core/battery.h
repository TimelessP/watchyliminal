// battery.h: what the battery voltage means.
//
// The Watchy v2.0 measures its LiPo cell through a 1:2 resistor divider on
// GPIO34 (verified on real hardware: docs/HARDWARE.md). The platform layer
// turns that into volts; this file turns volts into a percentage a human
// cares about.
//
// LiPo voltage is not linear in remaining charge: it falls quickly from
// 4.2 V, sits on a long plateau around 3.7-3.8 V, then drops off a cliff
// below ~3.6 V. The table below is a typical light-load discharge curve for a
// small single-cell LiPo. It is only an estimate (the ESP32 ADC is good to
// roughly +/- 20 mV after calibration), so the UI shows it in coarse steps.

#pragma once

#include <stdint.h>

namespace liminal {

// Percentage 0..100 for a cell voltage, interpolated along the curve.
uint8_t batteryPercent(float volts);

// Below this the watch stops optional work (Wi-Fi sync) to protect the cell.
constexpr float kBatteryLowVolts = 3.55f;

// Above this the cell is almost certainly on the charger (USB connected).
constexpr float kBatteryChargingVolts = 4.25f;

}  // namespace liminal
