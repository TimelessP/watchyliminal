// Small pure functions: battery gauge, settings validation, weather codes.

#include <string.h>
#include <unity.h>

#include "core/battery.h"
#include "core/settings.h"
#include "core/timezone.h"
#include "core/weather.h"
#include "core/zones.h"

using namespace liminal;

void setUp() {}
void tearDown() {}

// ---- battery ------------------------------------------------------------------

void test_battery_bounds() {
  TEST_ASSERT_EQUAL(100, batteryPercent(4.30f));
  TEST_ASSERT_EQUAL(100, batteryPercent(4.18f));
  TEST_ASSERT_EQUAL(0, batteryPercent(3.30f));
  TEST_ASSERT_EQUAL(0, batteryPercent(0.28f));  // the old wrong-pin reading
}

void test_battery_is_monotonic() {
  int last = -1;
  for (float v = 3.0f; v <= 4.3f; v += 0.005f) {
    const int p = batteryPercent(v);
    TEST_ASSERT_TRUE(p >= last);
    last = p;
  }
}

void test_battery_midpoints() {
  TEST_ASSERT_INT_WITHIN(2, 75, batteryPercent(3.95f));
  TEST_ASSERT_INT_WITHIN(3, 50, batteryPercent(3.80f));
  TEST_ASSERT_TRUE(batteryPercent(kBatteryLowVolts) <= 5);
}

// ---- settings -----------------------------------------------------------------

void test_defaults_are_sane() {
  Settings s;
  setDefaults(s);
  TEST_ASSERT_TRUE(sanitize(s));  // defaults need no fixing
  TEST_ASSERT_EQUAL_STRING("Europe/London", s.homeZone);
  TEST_ASSERT_TRUE(faceEnabled(s, Face::kTime));
  TEST_ASSERT_TRUE(faceEnabled(s, Face::kLogo));
}

void test_sanitize_repairs_garbage() {
  Settings s;
  memset(&s, 0xA5, sizeof s);  // what blank or corrupt storage might hold
  TEST_ASSERT_FALSE(sanitize(s));
  TEST_ASSERT_TRUE(findZoneIndex(s.homeZone, 0xFFFF) != 0xFFFF);
  for (auto &z : s.worldZones) TEST_ASSERT_TRUE(findZoneIndex(z, 0xFFFF) != 0xFFFF);
  TEST_ASSERT_TRUE(s.quietFrom < 24 && s.quietTo < 24);
  TEST_ASSERT_TRUE(s.syncMinutes >= 15);
  TEST_ASSERT_TRUE(faceEnabled(s, Face::kTime));  // the time face can never be hidden
  TEST_ASSERT_TRUE(sanitize(s));                  // and the result is stable
}

void test_version_1_settings_gain_the_picture_face() {
  Settings s;
  setDefaults(s);
  s.version = 1;
  s.enabledFaces = 0x1F;  // 1.0.0 defaults: every face but the picture
  s.darkMode = true;      // a choice the wearer made
  TEST_ASSERT_FALSE(sanitize(s));
  TEST_ASSERT_EQUAL(Settings::kVersion, s.version);
  TEST_ASSERT_TRUE(faceEnabled(s, Face::kLogo));
  TEST_ASSERT_TRUE(s.darkMode);  // kept, not reset to defaults
  TEST_ASSERT_TRUE(sanitize(s));
}

void test_sanitize_unknown_zone() {
  Settings s;
  setDefaults(s);
  strcpy(s.homeZone, "Mars/Olympus_Mons");
  TEST_ASSERT_FALSE(sanitize(s));
  TEST_ASSERT_EQUAL_STRING("Europe/London", s.homeZone);
}

void test_every_zone_parses() {
  for (int i = 0; i < kZoneCount; ++i) {
    TimeZoneRule r;
    TEST_ASSERT_TRUE_MESSAGE(parsePosixTimeZone(kZones[i].posixRule, r), kZones[i].ianaId);
    TEST_ASSERT_TRUE(kZones[i].latitude >= -90 && kZones[i].latitude <= 90);
    TEST_ASSERT_TRUE(kZones[i].longitude >= -180 && kZones[i].longitude <= 180);
  }
}

// ---- weather ------------------------------------------------------------------

void test_wmo_codes() {
  TEST_ASSERT_EQUAL(Sky::kClear, skyFromWmoCode(0));
  TEST_ASSERT_EQUAL(Sky::kPartlyCloudy, skyFromWmoCode(2));
  TEST_ASSERT_EQUAL(Sky::kCloudy, skyFromWmoCode(3));
  TEST_ASSERT_EQUAL(Sky::kFog, skyFromWmoCode(45));
  TEST_ASSERT_EQUAL(Sky::kDrizzle, skyFromWmoCode(53));
  TEST_ASSERT_EQUAL(Sky::kRain, skyFromWmoCode(81));
  TEST_ASSERT_EQUAL(Sky::kSnow, skyFromWmoCode(86));
  TEST_ASSERT_EQUAL(Sky::kThunder, skyFromWmoCode(99));
  TEST_ASSERT_EQUAL(Sky::kUnknown, skyFromWmoCode(4));
  TEST_ASSERT_EQUAL_STRING("--", skyLabel(Sky::kUnknown));
}

void test_temperatures() {
  TEST_ASSERT_EQUAL(8, displayTemperature(8.4f, false));
  TEST_ASSERT_EQUAL(9, displayTemperature(8.5f, false));
  TEST_ASSERT_EQUAL(-3, displayTemperature(-2.5f, false));  // half away from zero
  TEST_ASSERT_EQUAL(32, displayTemperature(0, true));
  TEST_ASSERT_EQUAL(-40, displayTemperature(-40, true));
  TEST_ASSERT_EQUAL(99, displayTemperature(37.2f, true));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_battery_bounds);
  RUN_TEST(test_battery_is_monotonic);
  RUN_TEST(test_battery_midpoints);
  RUN_TEST(test_defaults_are_sane);
  RUN_TEST(test_sanitize_repairs_garbage);
  RUN_TEST(test_version_1_settings_gain_the_picture_face);
  RUN_TEST(test_sanitize_unknown_zone);
  RUN_TEST(test_every_zone_parses);
  RUN_TEST(test_wmo_codes);
  RUN_TEST(test_temperatures);
  return UNITY_END();
}
