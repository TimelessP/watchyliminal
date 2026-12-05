// pcf8563.cpp: see pcf8563.h for the register map.

#include "pcf8563.h"

#include <Arduino.h>
#include <Wire.h>

namespace liminal {

namespace {

constexpr uint8_t kControl1 = 0x00;
constexpr uint8_t kControl2 = 0x01;
constexpr uint8_t kSeconds = 0x02;
constexpr uint8_t kMinuteAlarm = 0x09;

constexpr uint8_t kStop = 1 << 5;     // control 1
constexpr uint8_t kAlarmIntEnable = 1 << 1;  // control 2 (AIE); AF (bit 3) written as 0 = cleared
constexpr uint8_t kLowVoltage = 1 << 7;      // seconds register
constexpr uint8_t kAlarmDisabled = 1 << 7;   // in each alarm register

uint8_t toBcd(int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
int fromBcd(uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); }

// The 7 time registers (0x02..0x08) for a UTC instant. The chip's century
// bit is left at 0: years are 2000-2099.
void encode(EpochSeconds utc, uint8_t (&r)[7]) {
  const DateTime t = dateTimeFromEpoch(utc);
  r[0] = toBcd(t.second);
  r[1] = toBcd(t.minute);
  r[2] = toBcd(t.hour);
  r[3] = toBcd(t.day);
  r[4] = static_cast<uint8_t>((t.weekday + 1) % 7);  // chip: 0 = Sunday; ours: 0 = Monday
  r[5] = toBcd(t.month);
  r[6] = toBcd(t.year % 100);
}

}  // namespace

bool Pcf8563::readRegs(uint8_t reg, uint8_t *out, uint8_t n) {
  Wire.beginTransmission(kAddress);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(kAddress, n) != n) return false;
  for (uint8_t i = 0; i < n; ++i) out[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

bool Pcf8563::writeRegs(uint8_t reg, const uint8_t *data, uint8_t n) {
  Wire.beginTransmission(kAddress);
  Wire.write(reg);
  Wire.write(data, n);
  return Wire.endTransmission() == 0;
}

bool Pcf8563::present() {
  Wire.beginTransmission(kAddress);
  return Wire.endTransmission() == 0;
}

bool Pcf8563::read(EpochSeconds &utc, bool &lowVoltage) {
  // One burst read: the chip freezes the registers during a transfer, so the
  // fields are consistent with each other.
  uint8_t r[7];
  if (!readRegs(kSeconds, r, 7)) return false;
  lowVoltage = (r[0] & kLowVoltage) != 0;
  DateTime t;
  t.second = static_cast<uint8_t>(fromBcd(r[0] & 0x7F));
  t.minute = static_cast<uint8_t>(fromBcd(r[1] & 0x7F));
  t.hour = static_cast<uint8_t>(fromBcd(r[2] & 0x3F));
  t.day = static_cast<uint8_t>(fromBcd(r[3] & 0x3F));
  t.month = static_cast<uint8_t>(fromBcd(r[5] & 0x1F));
  t.year = static_cast<int16_t>(2000 + fromBcd(r[6]));
  // Garbage (e.g. a chip that never had its time set) would wrap around in
  // the arithmetic; report it as "lost power" instead.
  if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > daysInMonth(t.year, t.month) || t.hour > 23 ||
      t.minute > 59 || t.second > 59) {
    lowVoltage = true;
    t = DateTime{};
    t.year = 2000;
  }
  utc = epochFromDateTime(t);
  return true;
}

bool Pcf8563::write(EpochSeconds utc) {
  uint8_t r[7];
  encode(utc, r);  // writing the seconds register also clears VL
  return writeRegs(kSeconds, r, 7);
}

// Setting the clock to the millisecond
// -------------------------------------
// Writing the time registers does not restart the chip's internal
// fraction-of-a-second divider, so a plain write is up to a second off.
// Instead: set STOP (which clears the divider), write the time, and release
// STOP at just the right moment. The datasheet gives the first tick as
// about 0.508 s after STOP is released, so we release it 0.492 s into the
// second we wrote, and the next tick lands on the true second boundary.
bool Pcf8563::writeAligned(EpochSeconds utc, uint32_t fractionUs) {
  const uint32_t start = micros();
  constexpr uint32_t kReleaseAfterUs = 492000;
  // If we are already past the release point of this second, use the next.
  const EpochSeconds target = fractionUs + 5000 < kReleaseAfterUs ? utc : utc + 1;
  const uint32_t waitUs = static_cast<uint32_t>((target - utc) * 1000000 + kReleaseAfterUs - fractionUs);

  uint8_t c1 = kStop;
  if (!writeRegs(kControl1, &c1, 1)) return false;
  if (!write(target)) {
    c1 = 0;
    writeRegs(kControl1, &c1, 1);
    return false;
  }
  while (micros() - start < waitUs) {
  }
  c1 = 0;
  return writeRegs(kControl1, &c1, 1);
}

bool Pcf8563::armMinuteAlarm() {
  uint8_t before;
  if (!readRegs(kSeconds + 1, &before, 1)) return false;
  const int next = (fromBcd(before & 0x7F) + 1) % 60;
  // Alarm on the minute only: hour, day and weekday fields disabled.
  const uint8_t alarm[4] = {toBcd(next), kAlarmDisabled, kAlarmDisabled, kAlarmDisabled};
  if (!writeRegs(kMinuteAlarm, alarm, 4)) return false;
  const uint8_t c2 = kAlarmIntEnable;  // AF = 0: clears a pending alarm, releasing INT
  if (!writeRegs(kControl2, &c2, 1)) return false;
  // If the minute turned while we were busy, the alarm we just set is an
  // hour away. Tell the caller, who will redraw and arm again.
  uint8_t after;
  if (!readRegs(kSeconds + 1, &after, 1)) return false;
  return (after & 0x7F) == (before & 0x7F);
}

}  // namespace liminal
