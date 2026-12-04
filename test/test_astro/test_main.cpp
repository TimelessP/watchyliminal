// Astronomy tests: the watch's compact formulas against PyEphem.
// Tolerances are the accuracy promised in src/core/astro.h.

#include <math.h>
#include <stdio.h>
#include <unity.h>

#include "astro_vectors.h"
#include "core/astro.h"

using namespace liminal;

void setUp() {}
void tearDown() {}

static float angleDiff(float a, float b) {
  float d = fmodf(fabsf(a - b), 360.0f);
  return d > 180.0f ? 360.0f - d : d;
}

void test_moon_illumination_and_elongation() {
  char msg[64];
  float worstIllum = 0, worstElong = 0;
  for (const auto &v : kMoonVectors) {
    MoonPhase p = moonPhase(v.utc);
    snprintf(msg, sizeof msg, "t=%lld", (long long)v.utc);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.01f, v.illumination, p.illumination, msg);
    TEST_ASSERT_TRUE_MESSAGE(angleDiff(v.elongation, p.elongation) < 1.0f, msg);
    TEST_ASSERT_EQUAL_MESSAGE(v.elongation < 180.0f, p.waxing, msg);
    worstIllum = fmaxf(worstIllum, fabsf(v.illumination - p.illumination));
    worstElong = fmaxf(worstElong, angleDiff(v.elongation, p.elongation));
  }
  printf("moon: worst illumination error %.4f, worst elongation error %.3f deg\n", worstIllum, worstElong);
}

void test_next_new_and_full_moon() {
  long long worst = 0;
  for (const auto &v : kMoonEvents) {
    const EpochSeconds nn = nextMoonElongation(v.from, 0.0f);
    const EpochSeconds nf = nextMoonElongation(v.from, 180.0f);
    TEST_ASSERT_INT64_WITHIN(3600, v.nextNew, nn);   // within an hour
    TEST_ASSERT_INT64_WITHIN(3600, v.nextFull, nf);
    TEST_ASSERT_TRUE(nn > v.from && nf > v.from);
    worst = fmaxl(worst, fmaxl(llabs(nn - v.nextNew), llabs(nf - v.nextFull)));
  }
  printf("moon events: worst error %lld s\n", worst);
}

void test_phase_names() {
  MoonPhase p;
  p.elongation = 0; TEST_ASSERT_EQUAL(MoonPhaseName::kNew, moonPhaseName(p));
  p.elongation = 45; TEST_ASSERT_EQUAL(MoonPhaseName::kWaxingCrescent, moonPhaseName(p));
  p.elongation = 92; TEST_ASSERT_EQUAL(MoonPhaseName::kFirstQuarter, moonPhaseName(p));
  p.elongation = 181; TEST_ASSERT_EQUAL(MoonPhaseName::kFull, moonPhaseName(p));
  p.elongation = 300; TEST_ASSERT_EQUAL(MoonPhaseName::kWaningCrescent, moonPhaseName(p));
  p.elongation = 355; TEST_ASSERT_EQUAL(MoonPhaseName::kNew, moonPhaseName(p));
  TEST_ASSERT_EQUAL_STRING("WANING GIBBOUS", moonPhaseLabel(MoonPhaseName::kWaningGibbous));
}

void test_sunrise_sunset() {
  char msg[96];
  long long worst = 0;
  for (const auto &v : kSunVectors) {
    SunTimes s = sunTimes(v.day, v.offset, v.lat, v.lon);
    snprintf(msg, sizeof msg, "%s day %d", v.place, (int)v.day);
    TEST_ASSERT_EQUAL_MESSAGE(v.kind, s.kind, msg);
    if (v.kind != 0) continue;
    // NOAA's method is good to about a minute; allow two for the far north.
    TEST_ASSERT_INT64_WITHIN_MESSAGE(120, v.sunrise, s.sunrise, msg);
    TEST_ASSERT_INT64_WITHIN_MESSAGE(120, v.sunset, s.sunset, msg);
    worst = fmaxl(worst, fmaxl(llabs(s.sunrise - v.sunrise), llabs(s.sunset - v.sunset)));
  }
  printf("sun: worst sunrise/sunset error %lld s\n", worst);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_moon_illumination_and_elongation);
  RUN_TEST(test_next_new_and_full_moon);
  RUN_TEST(test_phase_names);
  RUN_TEST(test_sunrise_sunset);
  return UNITY_END();
}
