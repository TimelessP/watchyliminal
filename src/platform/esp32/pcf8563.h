// pcf8563.h: the NXP PCF8563 real-time clock on Watchy v1.5 and v2.0.
//
// A small register-level driver, written from the datasheet
// (https://www.nxp.com/docs/en/data-sheet/PCF8563.pdf) instead of using a
// library, because the watch needs three things done exactly right:
//
//   1. Time is kept in UTC. Local time (and BST) is worked out in software,
//      so the clock never needs touching when the clocks go forward or back.
//   2. A once-a-minute alarm wakes the ESP32 (INT pin -> GPIO27), and arming
//      it must not race the minute rolling over (see armMinuteAlarm).
//   3. Setting the clock from NTP lands on the second boundary (see write).
//
// Register map (all BCD):
//   0x00 control 1   bit 5 STOP
//   0x01 control 2   bit 3 AF (alarm flag), bit 1 AIE (alarm interrupt enable)
//   0x02 seconds     bit 7 VL: the clock lost power; time is not reliable
//   0x03 minutes  0x04 hours  0x05 day  0x06 weekday  0x07 month  0x08 year
//   0x09 minute alarm  0x0A hour alarm  0x0B day alarm  0x0C weekday alarm
//                    bit 7 of each alarm register: 1 = ignore this field

#pragma once

#include <stdint.h>

#include "core/civil_time.h"

namespace liminal {

class Pcf8563 {
 public:
  static constexpr uint8_t kAddress = 0x51;

  // Does the chip answer on the I2C bus?
  bool present();

  // Reads the time. `lowVoltage` reports the VL flag. False on bus errors.
  bool read(EpochSeconds &utc, bool &lowVoltage);

  // Sets the time to `utc`, to the nearest second.
  bool write(EpochSeconds utc);

  // Precise set: call when the true time is `utc` plus `fractionUs`
  // microseconds; waits as needed so the RTC ticks in step with true time.
  bool writeAligned(EpochSeconds utc, uint32_t fractionUs);

  // Arms the alarm for the start of the next minute and clears any pending
  // alarm. Returns false if the minute changed while arming, in which case
  // the alarm for *this* minute has been missed and the caller should do the
  // minute's work now (then call again).
  bool armMinuteAlarm();

 private:
  bool readRegs(uint8_t reg, uint8_t *out, uint8_t n);
  bool writeRegs(uint8_t reg, const uint8_t *data, uint8_t n);
};

}  // namespace liminal
