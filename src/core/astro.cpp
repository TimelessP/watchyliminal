// astro.cpp: low-precision solar and lunar positions. See astro.h.
//
// All angles are in degrees unless a name says otherwise. Doubles are used
// throughout: the mean lunar elongation grows by ~445,000 degrees per
// century, and float would lose the fraction that matters.

#include "astro.h"

#include <math.h>

namespace liminal {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSynodicMonthDays = 29.530588853;  // mean new moon to new moon
constexpr double kMeanElongationRate = 360.0 / kSynodicMonthDays;  // ~12.19 deg/day

double rad(double deg) { return deg * kPi / 180.0; }
double deg(double radians) { return radians * 180.0 / kPi; }
double sind(double d) { return sin(rad(d)); }
double cosd(double d) { return cos(rad(d)); }

// Wraps an angle into [0, 360).
double norm360(double a) {
  a = fmod(a, 360.0);
  return a < 0 ? a + 360.0 : a;
}

// Wraps an angle into (-180, 180].
double norm180(double a) {
  a = norm360(a);
  return a > 180.0 ? a - 360.0 : a;
}

// Julian centuries since J2000.0 (2000-01-01 12:00 TT). The ~70 s between
// TT and UTC is far below this code's precision, so we ignore it.
double julianCenturies(EpochSeconds utc) {
  const double julianDay = static_cast<double>(utc) / kSecondsPerDay + 2440587.5;
  return (julianDay - 2451545.0) / 36525.0;
}

// ---- Sun (NOAA solar calculator equations) ------------------------------

struct SolarPosition {
  double declination;     // degrees
  double equationOfTime;  // minutes: sundial time minus clock (mean) time
};

SolarPosition solarPosition(EpochSeconds utc) {
  const double t = julianCenturies(utc);
  const double meanLong = norm360(280.46646 + t * (36000.76983 + t * 0.0003032));
  const double meanAnom = 357.52911 + t * (35999.05029 - 0.0001537 * t);
  const double ecc = 0.016708634 - t * (0.000042037 + 0.0000001267 * t);
  const double center = sind(meanAnom) * (1.914602 - t * (0.004817 + 0.000014 * t)) +
                        sind(2 * meanAnom) * (0.019993 - 0.000101 * t) +
                        sind(3 * meanAnom) * 0.000289;
  const double omega = 125.04 - 1934.136 * t;  // Moon's node: drives nutation
  const double apparentLong = meanLong + center - 0.00569 - 0.00478 * sind(omega);
  const double meanObliquity = 23.0 + (26.0 + (21.448 - t * (46.815 + t * (0.00059 - t * 0.001813))) / 60.0) / 60.0;
  const double obliquity = meanObliquity + 0.00256 * cosd(omega);

  SolarPosition p;
  p.declination = deg(asin(sind(obliquity) * sind(apparentLong)));
  const double y = tan(rad(obliquity / 2)) * tan(rad(obliquity / 2));
  p.equationOfTime = 4.0 * deg(y * sind(2 * meanLong) - 2 * ecc * sind(meanAnom) +
                               4 * ecc * y * sind(meanAnom) * cosd(2 * meanLong) -
                               0.5 * y * y * sind(4 * meanLong) -
                               1.25 * ecc * ecc * sind(2 * meanAnom));
  return p;
}

// Solar noon (UTC) for the UTC day that starts at `utcMidnight`.
EpochSeconds solarNoonFor(EpochSeconds utcMidnight, double longitude, const SolarPosition &p) {
  const double minutes = 720.0 - 4.0 * longitude - p.equationOfTime;
  return utcMidnight + static_cast<EpochSeconds>(llround(minutes * 60.0));
}

// Hour angle (degrees) of sunrise/sunset, or NAN with `polar` set.
// 90.833 deg = 90 deg + 34' of atmospheric refraction + 16' for the Sun's
// upper limb: "sunrise" is when the top edge of the Sun appears.
double sunriseHourAngle(double latitude, double declination, SunTimes::Kind &polar) {
  const double cosHa = cosd(90.833) / (cosd(latitude) * cosd(declination)) -
                       tan(rad(latitude)) * tan(rad(declination));
  if (cosHa > 1.0) { polar = SunTimes::kPolarNight; return NAN; }
  if (cosHa < -1.0) { polar = SunTimes::kPolarDay; return NAN; }
  polar = SunTimes::kNormal;
  return deg(acos(cosHa));
}

// ---- Moon (Meeus, chapters 47 and 48) -----------------------------------

double moonElongation(EpochSeconds utc) {
  const double t = julianCenturies(utc);
  // Mean elongation of the Moon, mean anomaly of the Sun, mean anomaly of
  // the Moon (Meeus 47.2, 47.3, 47.4).
  const double d = norm360(297.8501921 + 445267.1114034 * t - 0.0018819 * t * t);
  const double m = norm360(357.5291092 + 35999.0502909 * t - 0.0001536 * t * t);
  const double mp = norm360(134.9633964 + 477198.8675055 * t + 0.0087414 * t * t);
  // Phase angle i (Meeus 48.4): the Sun-Moon angle seen from the Moon.
  const double i = 180.0 - d - 6.289 * sind(mp) + 2.100 * sind(m) - 1.274 * sind(2 * d - mp) -
                   0.658 * sind(2 * d) - 0.214 * sind(2 * mp) - 0.110 * sind(d);
  // Elongation as seen from Earth is (to this precision) 180 - i.
  return norm360(180.0 - i);
}

}  // namespace

SunTimes sunTimes(DayNumber localDay, int32_t utcOffsetSeconds, float latitude, float longitude) {
  SunTimes out;
  // Local noon, expressed in UTC: the event we want is the solar noon
  // closest to it. Start from the UTC midnight of the same calendar date
  // and move a day either way if the date line puts us on the wrong side.
  const EpochSeconds localNoonUtc = static_cast<EpochSeconds>(localDay) * kSecondsPerDay + 43200 - utcOffsetSeconds;
  EpochSeconds midnight = static_cast<EpochSeconds>(localDay) * kSecondsPerDay;
  EpochSeconds noon = solarNoonFor(midnight, longitude, solarPosition(localNoonUtc));
  if (noon - localNoonUtc > 43200) midnight -= kSecondsPerDay;
  if (localNoonUtc - noon > 43200) midnight += kSecondsPerDay;
  noon = solarNoonFor(midnight, longitude, solarPosition(noon));
  out.solarNoon = noon;

  SunTimes::Kind polar;
  double ha = sunriseHourAngle(latitude, solarPosition(noon).declination, polar);
  if (polar != SunTimes::kNormal) {
    out.kind = polar;
    return out;
  }
  // Refine each event once using the Sun's position at that event's time.
  auto refine = [&](double sign) {
    EpochSeconds t = noon + static_cast<EpochSeconds>(sign * ha * 240.0);  // 4 min per degree
    for (int iter = 0; iter < 2; ++iter) {
      const SolarPosition p = solarPosition(t);
      SunTimes::Kind k;
      const double h = sunriseHourAngle(latitude, p.declination, k);
      if (k != SunTimes::kNormal) break;  // keep the previous estimate
      t = solarNoonFor(midnight, longitude, p) + static_cast<EpochSeconds>(sign * h * 240.0);
    }
    return t;
  };
  out.sunrise = refine(-1.0);
  out.sunset = refine(+1.0);
  return out;
}

MoonPhase moonPhase(EpochSeconds utc) {
  MoonPhase p;
  p.elongation = static_cast<float>(moonElongation(utc));
  // Illuminated fraction k = (1 + cos i) / 2 with i = 180 - elongation.
  p.illumination = static_cast<float>((1.0 - cosd(p.elongation)) / 2.0);
  p.waxing = p.elongation < 180.0f;
  p.ageDays = static_cast<float>(p.elongation / kMeanElongationRate);
  return p;
}

MoonPhaseName moonPhaseName(const MoonPhase &phase) {
  // Principal phases are instants, so give each a +/- 1 day window
  // (~12 degrees of elongation) to be nameable on a watch face.
  const float e = phase.elongation;
  const float w = 12.2f;
  if (e < w || e >= 360.0f - w) return MoonPhaseName::kNew;
  if (e < 90.0f - w) return MoonPhaseName::kWaxingCrescent;
  if (e < 90.0f + w) return MoonPhaseName::kFirstQuarter;
  if (e < 180.0f - w) return MoonPhaseName::kWaxingGibbous;
  if (e < 180.0f + w) return MoonPhaseName::kFull;
  if (e < 270.0f - w) return MoonPhaseName::kWaningGibbous;
  if (e < 270.0f + w) return MoonPhaseName::kLastQuarter;
  return MoonPhaseName::kWaningCrescent;
}

const char *moonPhaseLabel(MoonPhaseName name) {
  static const char *const kLabels[] = {
      "NEW MOON", "WAXING CRESCENT", "FIRST QUARTER", "WAXING GIBBOUS",
      "FULL MOON", "WANING GIBBOUS", "LAST QUARTER", "WANING CRESCENT",
  };
  return kLabels[static_cast<uint8_t>(name)];
}

EpochSeconds nextMoonElongation(EpochSeconds utc, float targetDegrees) {
  // Jump ahead by the mean rate, then correct with a few Newton-style steps.
  // The true rate varies by about +/- 20 %, so four steps converge to seconds.
  double ahead = norm360(targetDegrees - moonElongation(utc));
  if (ahead < 1e-3) ahead = 360.0;  // "next", not "now"
  double t = static_cast<double>(utc) + ahead / kMeanElongationRate * kSecondsPerDay;
  for (int i = 0; i < 6; ++i) {
    const double diff = norm180(targetDegrees - moonElongation(static_cast<EpochSeconds>(t)));
    t += diff / kMeanElongationRate * kSecondsPerDay;
  }
  return static_cast<EpochSeconds>(llround(t));
}

}  // namespace liminal
