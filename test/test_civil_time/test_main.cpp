// Calendar arithmetic tests: known dates, round trips over ~550 years, and
// the edge cases that trip up hand-rolled calendar code (century leap years,
// ISO week 53, times before 1970).

#include <unity.h>

#include "core/civil_time.h"

using namespace liminal;

void setUp() {}
void tearDown() {}

void test_leap_years() {
  TEST_ASSERT_TRUE(isLeapYear(2000));   // divisible by 400
  TEST_ASSERT_FALSE(isLeapYear(2100));  // century, not by 400
  TEST_ASSERT_TRUE(isLeapYear(2028));
  TEST_ASSERT_FALSE(isLeapYear(2026));
  TEST_ASSERT_EQUAL(29, daysInMonth(2028, 2));
  TEST_ASSERT_EQUAL(28, daysInMonth(2100, 2));
  TEST_ASSERT_EQUAL(0, daysInMonth(2026, 13));
}

void test_known_days() {
  TEST_ASSERT_EQUAL_INT32(0, daysFromCivil(1970, 1, 1));
  TEST_ASSERT_EQUAL_INT32(10957, daysFromCivil(2000, 1, 1));
  TEST_ASSERT_EQUAL_INT32(-1, daysFromCivil(1969, 12, 31));
  TEST_ASSERT_EQUAL(kThu, weekdayFromDays(0));
  TEST_ASSERT_EQUAL(kFri, weekdayFromDays(daysFromCivil(2026, 12, 4)));  // today, as written
  TEST_ASSERT_EQUAL(kSat, weekdayFromDays(daysFromCivil(2000, 1, 1)));
}

void test_round_trip_every_day() {
  // Every day from 1800 to 2350 converts there and back.
  int expectY = 1800, expectM = 1, expectD = 1;
  for (DayNumber d = daysFromCivil(1800, 1, 1); d <= daysFromCivil(2350, 12, 31); ++d) {
    int y, m, dd;
    civilFromDays(d, y, m, dd);
    TEST_ASSERT_EQUAL(expectY, y);
    TEST_ASSERT_EQUAL(expectM, m);
    TEST_ASSERT_EQUAL(expectD, dd);
    TEST_ASSERT_EQUAL_INT32(d, daysFromCivil(y, m, dd));
    if (++expectD > daysInMonth(expectY, expectM)) {
      expectD = 1;
      if (++expectM > 12) { expectM = 1; ++expectY; }
    }
  }
}

void test_day_of_year_and_iso_week() {
  TEST_ASSERT_EQUAL(1, dayOfYear(2026, 1, 1));
  TEST_ASSERT_EQUAL(365, dayOfYear(2026, 12, 31));
  TEST_ASSERT_EQUAL(366, dayOfYear(2028, 12, 31));
  TEST_ASSERT_EQUAL(53, isoWeekNumber(2026, 12, 31));  // 2026 has 53 ISO weeks
  TEST_ASSERT_EQUAL(53, isoWeekNumber(2027, 1, 1));    // ...and 1 Jan 2027 is in it
  TEST_ASSERT_EQUAL(1, isoWeekNumber(2025, 12, 29));   // belongs to 2026-W01
  TEST_ASSERT_EQUAL(49, isoWeekNumber(2026, 12, 4));
}

void test_epoch_conversion() {
  DateTime dt = dateTimeFromEpoch(1796342400LL);  // 2026-12-04 00:00:00Z
  TEST_ASSERT_EQUAL(2026, dt.year);
  TEST_ASSERT_EQUAL(12, dt.month);
  TEST_ASSERT_EQUAL(4, dt.day);
  TEST_ASSERT_EQUAL(kFri, dt.weekday);
  dt = dateTimeFromEpoch(-1);
  TEST_ASSERT_EQUAL(1969, dt.year);
  TEST_ASSERT_EQUAL(23, dt.hour);
  TEST_ASSERT_EQUAL(59, dt.second);
  for (EpochSeconds t = -100000; t < 5000000000LL; t += 987654) {
    TEST_ASSERT_EQUAL_INT64(t, epochFromDateTime(dateTimeFromEpoch(t)));
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_leap_years);
  RUN_TEST(test_known_days);
  RUN_TEST(test_round_trip_every_day);
  RUN_TEST(test_day_of_year_and_iso_week);
  RUN_TEST(test_epoch_conversion);
  return UNITY_END();
}
