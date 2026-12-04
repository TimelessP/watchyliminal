// civil_time.cpp: see civil_time.h for the why; this is the how.

#include "civil_time.h"

namespace liminal {

int daysInMonth(int year, int month) {
  // Index 0 is unused so that the table reads naturally with 1-based months.
  static const uint8_t kDays[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  if (month == 2 && isLeapYear(year)) return 29;
  return kDays[month];
}

// Hinnant's days_from_civil. The trick is to start the year on 1 March, so
// the awkward leap day lands at the very end of the "computational" year and
// the month lengths from March onwards follow the pattern that the
// expression (153 * m + 2) / 5 generates exactly.
DayNumber daysFromCivil(int year, int month, int day) {
  const int y = year - (month <= 2 ? 1 : 0);          // years start in March
  const int era = (y >= 0 ? y : y - 399) / 400;        // 400-year cycles
  const unsigned yoe = static_cast<unsigned>(y - era * 400);             // [0, 399]
  const unsigned mp = static_cast<unsigned>((month + 9) % 12);           // March = 0
  const unsigned doy = (153 * mp + 2) / 5 + static_cast<unsigned>(day) - 1;  // [0, 365]
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;            // [0, 146096]
  return era * 146097 + static_cast<int>(doe) - 719468;  // 719468 = days 0000-03-01 to 1970-01-01
}

// Hinnant's civil_from_days: the exact inverse of the above.
void civilFromDays(DayNumber days, int &year, int &month, int &day) {
  const int z = days + 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);                // [0, 146096]
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;  // [0, 399]
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);                // [0, 365]
  const unsigned mp = (5 * doy + 2) / 153;                                     // [0, 11]
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe) + era * 400 + (month <= 2 ? 1 : 0);
}

Weekday weekdayFromDays(DayNumber days) {
  // Day 0 (1970-01-01) was a Thursday, which is index 3 when Monday = 0.
  return static_cast<Weekday>(floorMod(static_cast<int64_t>(days) + 3, 7));
}

int dayOfYear(int year, int month, int day) {
  return daysFromCivil(year, month, day) - daysFromCivil(year, 1, 1) + 1;
}

int isoWeekNumber(int year, int month, int day) {
  // The Thursday of this date's week decides which year the week belongs to.
  const DayNumber d = daysFromCivil(year, month, day);
  const DayNumber thursday = d - weekdayFromDays(d) + kThu;
  int ty, tm, td;
  civilFromDays(thursday, ty, tm, td);
  // Week number = how many Thursdays of that year have happened so far.
  return (thursday - daysFromCivil(ty, 1, 1)) / 7 + 1;
}

DateTime dateTimeFromEpoch(EpochSeconds t) {
  const DayNumber days = static_cast<DayNumber>(floorDiv(t, kSecondsPerDay));
  const int32_t secs = static_cast<int32_t>(floorMod(t, kSecondsPerDay));
  int y, m, d;
  civilFromDays(days, y, m, d);
  DateTime dt;
  dt.year = static_cast<int16_t>(y);
  dt.month = static_cast<uint8_t>(m);
  dt.day = static_cast<uint8_t>(d);
  dt.hour = static_cast<uint8_t>(secs / kSecondsPerHour);
  dt.minute = static_cast<uint8_t>((secs / kSecondsPerMinute) % 60);
  dt.second = static_cast<uint8_t>(secs % 60);
  dt.weekday = weekdayFromDays(days);
  return dt;
}

EpochSeconds epochFromDateTime(const DateTime &dt) {
  return static_cast<EpochSeconds>(daysFromCivil(dt.year, dt.month, dt.day)) * kSecondsPerDay +
         dt.hour * kSecondsPerHour + dt.minute * kSecondsPerMinute + dt.second;
}

}  // namespace liminal
