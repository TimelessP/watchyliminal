// civil_time.h: calendar arithmetic on the proleptic Gregorian calendar.
//
// Liminal keeps one notion of "now": seconds since the Unix epoch (1970-01-01
// 00:00:00 UTC), stored in the hardware RTC as UTC. Everything a human sees
// (local hour, weekday, the calendar grid) is derived from that number by
// the functions here plus a time zone (see timezone.h).
//
// This file is pure C++ with no Arduino dependency, so it is unit-tested on
// the host (test/test_civil_time).
//
// The day-count algorithms are Howard Hinnant's well-known, branch-light
// "chrono-compatible low-level date algorithms":
//   https://howardhinnant.github.io/date_algorithms.html
// They are exact for every date in the int64 range, need no tables, and are
// small enough to read in one sitting.

#pragma once

#include <stdint.h>

namespace liminal {

// Seconds since 1970-01-01T00:00:00Z. Signed 64-bit: no 2038 problem.
using EpochSeconds = int64_t;

// Day numbers count days since 1970-01-01 (day 0). Negative before 1970.
using DayNumber = int32_t;

constexpr int32_t kSecondsPerMinute = 60;
constexpr int32_t kSecondsPerHour = 3600;
constexpr int32_t kSecondsPerDay = 86400;

// Weekday numbering used everywhere in Liminal: 0 = Monday ... 6 = Sunday
// (ISO 8601 order, minus one). Converting at the edges is less error-prone
// than mixing conventions in the middle.
enum Weekday : uint8_t { kMon = 0, kTue, kWed, kThu, kFri, kSat, kSun };

// A broken-down date and time. Purely a value: it knows nothing about time
// zones, so it can hold either UTC or local wall-clock time.
struct DateTime {
  int16_t year = 1970;  // e.g. 2026
  uint8_t month = 1;    // 1..12
  uint8_t day = 1;      // 1..31
  uint8_t hour = 0;     // 0..23
  uint8_t minute = 0;   // 0..59
  uint8_t second = 0;   // 0..59
  uint8_t weekday = kThu;  // 0 = Monday (1970-01-01 was a Thursday)
};

// True for Gregorian leap years: every 4th year, except centuries, except
// every 4th century (2000 was a leap year, 2100 will not be).
constexpr bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

// Days in a month, 28..31. `month` is 1..12.
int daysInMonth(int year, int month);

// Day number (days since 1970-01-01) for a calendar date.
DayNumber daysFromCivil(int year, int month, int day);

// Inverse of daysFromCivil.
void civilFromDays(DayNumber days, int &year, int &month, int &day);

// Weekday (0 = Monday) of a day number.
Weekday weekdayFromDays(DayNumber days);

// 1-based ordinal day within the year: 1 Jan = 1, 31 Dec = 365 or 366.
int dayOfYear(int year, int month, int day);

// ISO 8601 week number (1..53). Weeks start on Monday and week 1 is the week
// containing the year's first Thursday.
int isoWeekNumber(int year, int month, int day);

// Epoch seconds <-> broken-down time, with no time zone involved.
DateTime dateTimeFromEpoch(EpochSeconds t);
EpochSeconds epochFromDateTime(const DateTime &dt);

// Floor division and modulo that round towards negative infinity, so that
// e.g. one second before the epoch is day -1 at 23:59:59, not day 0.
constexpr int64_t floorDiv(int64_t a, int64_t b) {
  return (a >= 0) ? a / b : -((-a + b - 1) / b);
}
constexpr int64_t floorMod(int64_t a, int64_t b) {
  return a - floorDiv(a, b) * b;
}

}  // namespace liminal
