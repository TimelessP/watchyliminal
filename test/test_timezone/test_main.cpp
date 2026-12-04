// Time zone engine tests.
//
// Most assertions come from tz_vectors.h, which tools/zonegen/gen_zones.py
// generates using Python's zoneinfo as the reference: for every bundled city
// and every DST transition from 2025 to 2040, the offset one second before
// and at the transition, plus how a wall time in the skipped or repeated
// hour converts back to UTC. The hand-written cases document the rules.

#include <stdio.h>
#include <unity.h>

#include "core/timezone.h"
#include "core/zones.h"
#include "tz_vectors.h"

using namespace liminal;

void setUp() {}
void tearDown() {}

static TimeZoneRule zone(const char *posix) {
  TimeZoneRule z;
  TEST_ASSERT_TRUE_MESSAGE(parsePosixTimeZone(posix, z), posix);
  return z;
}

static EpochSeconds utc(int y, int mo, int d, int h, int mi, int s = 0) {
  DateTime dt;
  dt.year = y; dt.month = mo; dt.day = d; dt.hour = h; dt.minute = mi; dt.second = s;
  return epochFromDateTime(dt);
}

void test_parse_london() {
  TimeZoneRule z = zone("GMT0BST,M3.5.0/1,M10.5.0");
  TEST_ASSERT_EQUAL_INT32(0, z.standardOffset);
  TEST_ASSERT_EQUAL_INT32(3600, z.daylightOffset);
  TEST_ASSERT_TRUE(z.hasDaylightSaving);
  TEST_ASSERT_EQUAL_STRING("GMT", z.standardName);
  TEST_ASSERT_EQUAL_STRING("BST", z.daylightName);
  TEST_ASSERT_EQUAL_UINT8(3, z.dstStart.month);
  TEST_ASSERT_EQUAL_UINT8(5, z.dstStart.week);
  TEST_ASSERT_EQUAL_INT32(3600, z.dstStart.timeOfDay);
  TEST_ASSERT_EQUAL_INT32(7200, z.dstEnd.timeOfDay);  // default 02:00
}

void test_posix_sign_is_flipped() {
  // POSIX "EST5" means five hours WEST, i.e. UTC-5.
  TEST_ASSERT_EQUAL_INT32(-5 * 3600, zone("EST5EDT,M3.2.0,M11.1.0").standardOffset);
  TEST_ASSERT_EQUAL_INT32(5 * 3600 + 45 * 60, zone("<+0545>-5:45").standardOffset);
}

void test_bst_2026_transitions() {
  // 2026: BST from 29 March 01:00 UTC to 25 October 01:00 UTC.
  TimeZoneRule z = zone("GMT0BST,M3.5.0/1,M10.5.0");
  TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 29, 1, 0), dstStartUtc(z, 2026));
  TEST_ASSERT_EQUAL_INT64(utc(2026, 10, 25, 1, 0), dstEndUtc(z, 2026));
  TEST_ASSERT_FALSE(toLocalTime(z, utc(2026, 3, 29, 0, 59, 59)).isDaylightSaving);
  TEST_ASSERT_TRUE(toLocalTime(z, utc(2026, 3, 29, 1, 0)).isDaylightSaving);
  LocalTime summer = toLocalTime(z, utc(2026, 7, 1, 12, 0));
  TEST_ASSERT_EQUAL_UINT8(13, summer.wall.hour);
  TEST_ASSERT_EQUAL_STRING("BST", summer.abbreviation);
  TEST_ASSERT_EQUAL_INT64(utc(2027, 3, 28, 1, 0), nextTransitionUtc(z, utc(2026, 12, 4, 12, 0)));
}

void test_southern_hemisphere() {
  // Sydney: DST from the first Sunday of October to the first Sunday of April.
  TimeZoneRule z = zone("AEST-10AEDT,M10.1.0,M4.1.0/3");
  TEST_ASSERT_TRUE(toLocalTime(z, utc(2026, 1, 15, 0, 0)).isDaylightSaving);
  TEST_ASSERT_FALSE(toLocalTime(z, utc(2026, 7, 15, 0, 0)).isDaylightSaving);
}

void test_wall_time_gap_and_overlap() {
  TimeZoneRule z = zone("GMT0BST,M3.5.0/1,M10.5.0");
  DateTime w;
  // 01:30 on 29 March 2026 never happens in London; it becomes 02:30 BST.
  w.year = 2026; w.month = 3; w.day = 29; w.hour = 1; w.minute = 30;
  TEST_ASSERT_EQUAL_INT64(utc(2026, 3, 29, 1, 30), toUtc(z, w));
  // 01:30 on 25 October 2026 happens twice; we pick the first (BST).
  w.month = 10; w.day = 25;
  TEST_ASSERT_EQUAL_INT64(utc(2026, 10, 25, 0, 30), toUtc(z, w));
}

void test_malformed_strings_fall_back_to_utc() {
  const char *bad[] = {"", "GM0", "GMT", "GMT0BST,M13.1.0,M10.5.0", "GMT0BST,M3.5.0", "GMT0junk!", nullptr};
  for (int i = 0; bad[i]; ++i) {
    TimeZoneRule z;
    z.standardOffset = 123;
    TEST_ASSERT_FALSE_MESSAGE(parsePosixTimeZone(bad[i], z), bad[i]);
    TEST_ASSERT_EQUAL_INT32(0, z.standardOffset);
  }
  TimeZoneRule z;
  TEST_ASSERT_FALSE(parsePosixTimeZone(nullptr, z));
}

void test_every_bundled_zone_parses() {
  for (uint16_t i = 0; i < kZoneCount; ++i) {
    TimeZoneRule z;
    TEST_ASSERT_TRUE_MESSAGE(parsePosixTimeZone(kZones[i].posixRule, z), kZones[i].ianaId);
  }
  TEST_ASSERT_EQUAL_UINT16(0, findZoneIndex("Etc/UTC", 99));
  TEST_ASSERT_EQUAL_UINT16(99, findZoneIndex("Mars/Olympus_Mons", 99));
}

void test_offsets_match_python_zoneinfo() {
  char msg[96];
  for (const auto &v : kOffsetVectors) {
    TimeZoneRule z = zone(kZones[v.zone].posixRule);
    snprintf(msg, sizeof msg, "%s at %lld", kZones[v.zone].ianaId, (long long)v.utc);
    TEST_ASSERT_EQUAL_INT32_MESSAGE(v.offset, toLocalTime(z, v.utc).utcOffset, msg);
  }
}

void test_wall_times_match_python_zoneinfo() {
  char msg[96];
  for (const auto &v : kWallVectors) {
    TimeZoneRule z = zone(kZones[v.zone].posixRule);
    DateTime w;
    w.year = v.y; w.month = v.mo; w.day = v.d; w.hour = v.h; w.minute = v.mi;
    snprintf(msg, sizeof msg, "%s wall %04d-%02d-%02d %02d:%02d", kZones[v.zone].ianaId, v.y, v.mo, v.d, v.h, v.mi);
    TEST_ASSERT_EQUAL_INT64_MESSAGE(v.utc, toUtc(z, w), msg);
  }
}

void test_format_offset() {
  char buf[8];
  formatUtcOffset(0, buf);            TEST_ASSERT_EQUAL_STRING("+00:00", buf);
  formatUtcOffset(-12600, buf);       TEST_ASSERT_EQUAL_STRING("-03:30", buf);
  formatUtcOffset(5 * 3600 + 2700, buf); TEST_ASSERT_EQUAL_STRING("+05:45", buf);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_parse_london);
  RUN_TEST(test_posix_sign_is_flipped);
  RUN_TEST(test_bst_2026_transitions);
  RUN_TEST(test_southern_hemisphere);
  RUN_TEST(test_wall_time_gap_and_overlap);
  RUN_TEST(test_malformed_strings_fall_back_to_utc);
  RUN_TEST(test_every_bundled_zone_parses);
  RUN_TEST(test_offsets_match_python_zoneinfo);
  RUN_TEST(test_wall_times_match_python_zoneinfo);
  RUN_TEST(test_format_offset);
  return UNITY_END();
}
