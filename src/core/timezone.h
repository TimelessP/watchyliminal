// timezone.h: local time from UTC, with automatic daylight saving.
//
// Why this exists
// ---------------
// The watch keeps UTC in its RTC. To show local time it needs the zone's
// offset *and* its daylight-saving rule: in the UK the clocks go forward at
// 01:00 UTC on the last Sunday of March and back at 01:00 UTC on the last
// Sunday of October. Earlier firmware stored a fixed hour offset that had to
// be changed by hand twice a year. This file removes that chore.
//
// How rules are described
// -----------------------
// We use POSIX TZ strings, the same compact format that ends every compiled
// tz-database file (see tools/zonegen). London's rule is:
//
//     GMT0BST,M3.5.0/1,M10.5.0
//     ^^^ ^^^ ^^^^^^^^ ^^^^^^^^
//      |   |   |        `-- DST ends: month 10, last (5th) week, Sunday (0),
//      |   |   |            at 02:00 (the default) local *summer* time
//      |   |   `-- DST starts: month 3, last week, Sunday, at 01:00 local
//      |   |       *standard* time
//      |   `-- name of summer time (offset defaults to standard + 1 h)
//      `-- standard-time name and offset. Careful: POSIX offsets are
//          "hours WEST of Greenwich", so New York is EST5EDT, which is
//          UTC-5. We flip the sign once when parsing and use
//          seconds EAST of UTC everywhere else.
//
// Supported syntax (all that the tz database emits, including its
// extensions to POSIX):
//   std offset [dst [offset] [,rule,rule]]
//   names: 3+ letters (GMT) or quoted in angle brackets (<+0530>)
//   offset: [+|-]hh[:mm[:ss]]
//   rule date: Mm.w.d (month, week 1-5 where 5 = last, weekday 0 = Sunday),
//              Jn (Julian day 1-365, Feb 29 never counted), or n (0-365)
//   rule time: /[+|-]hhh[:mm[:ss]], may be negative or past 24 h
//
// Tested against Python's zoneinfo for every bundled city in
// test/test_timezone.

#pragma once

#include <stdint.h>

#include "civil_time.h"

namespace liminal {

// One end of a daylight-saving period ("the last Sunday of March at 01:00").
struct TzTransitionRule {
  enum Kind : uint8_t {
    kMonthWeekDay,  // Mm.w.d
    kJulianNoLeap,  // Jn: 1..365, February 29 is never counted
    kZeroBasedDay,  // n:  0..365, February 29 counts in leap years
  };
  Kind kind = kMonthWeekDay;
  uint8_t month = 0;    // 1..12 (Mm.w.d only)
  uint8_t week = 0;     // 1..5, 5 = "last" (Mm.w.d only)
  uint8_t weekday = 0;  // 0 = Sunday (POSIX convention, Mm.w.d only)
  uint16_t day = 0;     // Jn / n day number
  int32_t timeOfDay = 2 * kSecondsPerHour;  // local wall time, default 02:00
};

// A parsed time zone rule.
struct TimeZoneRule {
  int32_t standardOffset = 0;  // seconds EAST of UTC (UK: 0, New York: -18000)
  int32_t daylightOffset = 0;  // seconds east of UTC during DST
  bool hasDaylightSaving = false;
  TzTransitionRule dstStart;   // in local standard time
  TzTransitionRule dstEnd;     // in local daylight time
  char standardName[8] = "UTC";
  char daylightName[8] = "";
};

// What a moment in time looks like on the local wall clock.
struct LocalTime {
  DateTime wall;           // local calendar date and time
  int32_t utcOffset = 0;   // seconds east of UTC in effect at that moment
  bool isDaylightSaving = false;
  const char *abbreviation = "UTC";  // points into the TimeZoneRule
};

// Parses a POSIX TZ string. Returns false (leaving `out` as UTC) if the
// string is malformed, so a bad setting can never crash the watch.
bool parsePosixTimeZone(const char *posix, TimeZoneRule &out);

// UTC -> local wall-clock time.
LocalTime toLocalTime(const TimeZoneRule &zone, EpochSeconds utc);

// Local wall-clock time -> UTC, used when the wearer sets the time by hand.
// Wall times that occur twice (the repeated hour in autumn) resolve to the
// first occurrence, i.e. still in summer time; wall times that never occur
// (the skipped hour in spring) are pushed forward by the length of the gap,
// so 01:30 on the morning the UK clocks go forward becomes 02:30 BST.
EpochSeconds toUtc(const TimeZoneRule &zone, const DateTime &wall);

// The UTC instant at which DST starts (or ends) in a given calendar year.
// Exposed for the tests and for the "clocks change on ..." hint.
EpochSeconds dstStartUtc(const TimeZoneRule &zone, int year);
EpochSeconds dstEndUtc(const TimeZoneRule &zone, int year);

// The next DST transition strictly after `utc`, or 0 if the zone has none.
EpochSeconds nextTransitionUtc(const TimeZoneRule &zone, EpochSeconds utc);

// Formats an offset as "+01:00", "-03:30", "+05:45". `buf` needs 7 bytes.
void formatUtcOffset(int32_t offsetSeconds, char *buf);

}  // namespace liminal
