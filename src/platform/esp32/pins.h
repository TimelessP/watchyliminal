// pins.h: what is wired to what, for each Watchy board revision.
//
// Verified on a real Watchy v2.0 with tools/hardware-probe (log in
// docs/evidence/). The buttons are plain switches to 3.3 V with external
// pull-down resistors, so a pressed button reads HIGH and no internal pull
// resistors are needed (the old firmware's pull-up/down "fixes" only fought
// the board's own resistors).
//
//          BACK (25) ┌──────────┐ UP (35 on v2.0, 32 on v1.0/v1.5)
//                    │  200x200 │
//                    │  e-paper │
//          MENU (26) └──────────┘ DOWN (4)

#pragma once

#include <stdint.h>

#ifndef LIMINAL_BOARD_REVISION
#error "Set LIMINAL_BOARD_REVISION (15 or 20) in platformio.ini"
#endif

namespace liminal {
namespace pins {

constexpr uint8_t kMenu = 26;
constexpr uint8_t kBack = 25;
constexpr uint8_t kDown = 4;
#if LIMINAL_BOARD_REVISION == 20
constexpr uint8_t kUp = 35;
constexpr uint8_t kBatteryAdc = 34;  // through a 1:2 divider
#elif LIMINAL_BOARD_REVISION == 15
constexpr uint8_t kUp = 32;
constexpr uint8_t kBatteryAdc = 35;
#else
#error "Unsupported LIMINAL_BOARD_REVISION"
#endif

constexpr uint8_t kRtcInterrupt = 27;  // PCF8563 INT, open drain, low = alarm
constexpr uint8_t kVibration = 13;     // motor driver, HIGH = buzz
constexpr uint8_t kI2cSda = 21;        // RTC 0x51, accelerometer 0x18
constexpr uint8_t kI2cScl = 22;
// The display (SPI: CS 5, DC 10, RESET 9, BUSY 19) is set up by the
// WatchyDisplay driver from the Watchy library.
constexpr uint8_t kDisplayBusy = 19;

constexpr uint64_t maskOf(uint8_t pin) { return 1ULL << pin; }
constexpr uint64_t kButtonMask = maskOf(kMenu) | maskOf(kBack) | maskOf(kUp) | maskOf(kDown);

}  // namespace pins
}  // namespace liminal
