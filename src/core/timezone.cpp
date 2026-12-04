// timezone.cpp: POSIX TZ parsing and UTC <-> local conversion.
// The format and the conventions are explained in timezone.h.

#include "timezone.h"

#include <stddef.h>

#include <initializer_list>

namespace liminal {
namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isAlpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

// Reads a zone abbreviation: either 3+ letters ("BST") or anything between
// angle brackets ("<+0530>"). Advances `p` past it. Copies at most 7 chars.
bool parseName(const char *&p, char *out) {
  size_t n = 0;
  if (*p == '<') {
    ++p;
    while (*p && *p != '>') {
      if (n < 7) out[n++] = *p;
      ++p;
    }
    if (*p != '>') return false;
    ++p;
  } else {
    while (isAlpha(*p)) {
      if (n < 7) out[n++] = *p;
      ++p;
    }
    if (n < 3) return false;
  }
  out[n] = '\0';
  return n > 0;
}

// Reads up to `maxDigits` decimal digits as an int. Fails on zero digits.
bool parseNumber(const char *&p, int maxDigits, int &out) {
  if (!isDigit(*p)) return false;
  out = 0;
  for (int i = 0; i < maxDigits && isDigit(*p); ++i) out = out * 10 + (*p++ - '0');
  return true;
}

// Reads [+|-]hhh[:mm[:ss]] as seconds. Hours may be up to 167 because the
// tz database uses times like "/-1" or "/25" in rules.
bool parseHms(const char *&p, int32_t &seconds) {
  int sign = 1;
  if (*p == '+' || *p == '-') sign = (*p++ == '-') ? -1 : 1;
  int h = 0, m = 0, s = 0;
  if (!parseNumber(p, 3, h)) return false;
  if (*p == ':') {
    ++p;
    if (!parseNumber(p, 2, m)) return false;
    if (*p == ':') {
      ++p;
      if (!parseNumber(p, 2, s)) return false;
    }
  }
  seconds = sign * (h * kSecondsPerHour + m * kSecondsPerMinute + s);
  return true;
}

// Reads one ",date[/time]" transition rule (the comma already consumed).
bool parseRule(const char *&p, TzTransitionRule &r) {
  int v = 0;
  if (*p == 'M') {
    ++p;
    int month, week, wday;
    if (!parseNumber(p, 2, month) || *p++ != '.') return false;
    if (!parseNumber(p, 1, week) || *p++ != '.') return false;
    if (!parseNumber(p, 1, wday)) return false;
    if (month < 1 || month > 12 || week < 1 || week > 5 || wday > 6) return false;
    r.kind = TzTransitionRule::kMonthWeekDay;
    r.month = static_cast<uint8_t>(month);
    r.week = static_cast<uint8_t>(week);
    r.weekday = static_cast<uint8_t>(wday);
  } else if (*p == 'J') {
    ++p;
    if (!parseNumber(p, 3, v) || v < 1 || v > 365) return false;
    r.kind = TzTransitionRule::kJulianNoLeap;
    r.day = static_cast<uint16_t>(v);
  } else {
    if (!parseNumber(p, 3, v) || v > 365) return false;
    r.kind = TzTransitionRule::kZeroBasedDay;
    r.day = static_cast<uint16_t>(v);
  }
  r.timeOfDay = 2 * kSecondsPerHour;  // POSIX default: 02:00
  if (*p == '/') {
    ++p;
    if (!parseHms(p, r.timeOfDay)) return false;
  }
  return true;
}

// The calendar day (as a day number) on which a rule fires in `year`.
DayNumber ruleDay(const TzTransitionRule &r, int year) {
  switch (r.kind) {
    case TzTransitionRule::kJulianNoLeap: {
      // J60 is always 1 March, so skip February 29 in leap years.
      const int extra = (isLeapYear(year) && r.day >= 60) ? 1 : 0;
      return daysFromCivil(year, 1, 1) + r.day - 1 + extra;
    }
    case TzTransitionRule::kZeroBasedDay:
      return daysFromCivil(year, 1, 1) + r.day;
    case TzTransitionRule::kMonthWeekDay:
    default: {
      const DayNumber first = daysFromCivil(year, r.month, 1);
      // Our weekdays are Monday = 0; POSIX rules use Sunday = 0.
      const int firstWeekdaySun0 = (weekdayFromDays(first) + 1) % 7;
      DayNumber d = first + (r.weekday - firstWeekdaySun0 + 7) % 7;  // 1st such weekday
      d += 7 * (r.week - 1);
      // Week 5 means "the last one", which may be the 4th.
      const DayNumber monthEnd = first + daysInMonth(year, r.month) - 1;
      while (d > monthEnd) d -= 7;
      return d;
    }
  }
}

// Is daylight saving in effect at this instant?
bool isDaylightSaving(const TimeZoneRule &z, EpochSeconds utc) {
  if (!z.hasDaylightSaving) return false;
  // Pick the year by local *standard* time; transitions never sit close
  // enough to New Year for the choice to matter.
  const int year = dateTimeFromEpoch(utc + z.standardOffset).year;
  const EpochSeconds start = dstStartUtc(z, year);
  const EpochSeconds end = dstEndUtc(z, year);
  if (start < end) return utc >= start && utc < end;  // northern hemisphere
  return !(utc >= end && utc < start);                // southern: DST spans New Year
}

}  // namespace

bool parsePosixTimeZone(const char *posix, TimeZoneRule &out) {
  out = TimeZoneRule{};  // UTC until proven otherwise
  if (posix == nullptr) return false;
  TimeZoneRule z;
  const char *p = posix;
  int32_t westOffset = 0;
  if (!parseName(p, z.standardName) || !parseHms(p, westOffset)) return false;
  z.standardOffset = -westOffset;  // POSIX counts west; we count east
  z.daylightOffset = z.standardOffset;

  if (*p != '\0') {
    if (!parseName(p, z.daylightName)) return false;
    z.hasDaylightSaving = true;
    z.daylightOffset = z.standardOffset + kSecondsPerHour;  // default: +1 h
    if (*p == '+' || *p == '-' || isDigit(*p)) {
      if (!parseHms(p, westOffset)) return false;
      z.daylightOffset = -westOffset;
    }
    if (*p == ',') {
      ++p;
      if (!parseRule(p, z.dstStart) || *p++ != ',' || !parseRule(p, z.dstEnd)) return false;
    } else {
      // No rules given: POSIX leaves this implementation-defined; glibc and
      // newlib fall back to the current US rules, and so do we.
      parsePosixTimeZone("X0Y,M3.2.0,M11.1.0", out);
      z.dstStart = out.dstStart;
      z.dstEnd = out.dstEnd;
    }
  }
  if (*p != '\0') return false;  // trailing junk: reject the whole string
  out = z;
  return true;
}

EpochSeconds dstStartUtc(const TimeZoneRule &z, int year) {
  // The start time is written in local *standard* time.
  return static_cast<EpochSeconds>(ruleDay(z.dstStart, year)) * kSecondsPerDay +
         z.dstStart.timeOfDay - z.standardOffset;
}

EpochSeconds dstEndUtc(const TimeZoneRule &z, int year) {
  // The end time is written in local *daylight* time.
  return static_cast<EpochSeconds>(ruleDay(z.dstEnd, year)) * kSecondsPerDay +
         z.dstEnd.timeOfDay - z.daylightOffset;
}

LocalTime toLocalTime(const TimeZoneRule &zone, EpochSeconds utc) {
  LocalTime lt;
  lt.isDaylightSaving = isDaylightSaving(zone, utc);
  lt.utcOffset = lt.isDaylightSaving ? zone.daylightOffset : zone.standardOffset;
  lt.abbreviation = lt.isDaylightSaving ? zone.daylightName : zone.standardName;
  lt.wall = dateTimeFromEpoch(utc + lt.utcOffset);
  return lt;
}

EpochSeconds toUtc(const TimeZoneRule &zone, const DateTime &wall) {
  const EpochSeconds local = epochFromDateTime(wall);
  if (!zone.hasDaylightSaving) return local - zone.standardOffset;

  // Try both offsets and keep the interpretations that round-trip.
  const int32_t hi = zone.daylightOffset > zone.standardOffset ? zone.daylightOffset : zone.standardOffset;
  const int32_t lo = zone.daylightOffset > zone.standardOffset ? zone.standardOffset : zone.daylightOffset;
  const EpochSeconds early = local - hi;  // the earlier UTC instant
  const EpochSeconds late = local - lo;
  if (toLocalTime(zone, early).utcOffset == hi) return early;  // valid (and first if ambiguous)
  if (toLocalTime(zone, late).utcOffset == lo) return late;
  // Neither round-trips: the wall time falls in the spring-forward gap.
  // Reading it with the pre-transition (smaller) offset lands just after the
  // transition, which is the "push forward" behaviour documented above.
  return late;
}

EpochSeconds nextTransitionUtc(const TimeZoneRule &zone, EpochSeconds utc) {
  if (!zone.hasDaylightSaving) return 0;
  const int year = dateTimeFromEpoch(utc).year;
  EpochSeconds best = 0;
  for (int y = year - 1; y <= year + 1; ++y) {
    for (EpochSeconds t : {dstStartUtc(zone, y), dstEndUtc(zone, y)}) {
      if (t > utc && (best == 0 || t < best)) best = t;
    }
  }
  return best;
}

void formatUtcOffset(int32_t offsetSeconds, char *buf) {
  const char sign = offsetSeconds < 0 ? '-' : '+';
  if (offsetSeconds < 0) offsetSeconds = -offsetSeconds;
  const int h = offsetSeconds / kSecondsPerHour;
  const int m = (offsetSeconds / kSecondsPerMinute) % 60;
  buf[0] = sign;
  buf[1] = static_cast<char>('0' + h / 10);
  buf[2] = static_cast<char>('0' + h % 10);
  buf[3] = ':';
  buf[4] = static_cast<char>('0' + m / 10);
  buf[5] = static_cast<char>('0' + m % 10);
  buf[6] = '\0';
}

}  // namespace liminal
