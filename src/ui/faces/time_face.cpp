// time_face.cpp: the main face.
//
//   +----------------------------------+
//   | FRI 04 DEC             [battery] |  date and battery
//   |                                  |
//   |          2 2 : 4 7               |  the time (Hero, 66 px)
//   |                                  |
//   | [::::::::|=====|:::::::::::::::] |  today's daylight; | = now
//   |                                  |
//   | STEPS      [icon] 11°    SUNSET   |  three small readouts
//   | 7,520             CLOUDY   15:54  |
//   |              - - o - -           |  page pips
//   +----------------------------------+

#include <stdio.h>

#include "generated/icons.h"
#include "ui/faces.h"

namespace liminal {
namespace {

// 24 hours across the content width; night is dithered, daylight is clear,
// and a notch marks the current time. Daylight is absolute white in both
// themes: day should look light whatever the mode.
void drawDaylightStrip(Canvas &c, const FaceContext &ctx, int y) {
  const Theme &t = ctx.theme;
  const int x0 = kMargin, w = kContentWidth, h = 10;
  const DateTime &wall = ctx.local.wall;
  const EpochSeconds localMidnightUtc =
      static_cast<EpochSeconds>(daysFromCivil(wall.year, wall.month, wall.day)) * kSecondsPerDay - ctx.local.utcOffset;
  auto xAt = [&](EpochSeconds utc) {
    const double f = static_cast<double>(utc - localMidnightUtc) / kSecondsPerDay;
    const int px = x0 + static_cast<int>(f * w + 0.5);
    return px < x0 ? x0 : (px > x0 + w ? x0 + w : px);
  };

  c.fillPattern(x0, y, w, h, Pattern::kHalf, t.fg);  // night
  const SunTimes sun = homeSunTimes(ctx);
  if (sun.kind == SunTimes::kNormal) {
    const int a = xAt(sun.sunrise), b = xAt(sun.sunset);
    c.fillRect(a, y, b - a, h, Color::kWhite);  // daylight
  } else if (sun.kind == SunTimes::kPolarDay) {
    c.fillRect(x0, y, w, h, Color::kWhite);
  }
  c.strokeRoundRect(x0 - 2, y - 2, w + 4, h + 4, 4, 2, t.fg);
  // Six-hourly ticks under the strip: 06, 12, 18.
  for (int q = 1; q < 4; ++q) c.vLine(x0 + w * q / 4, y + h + 2, 3, t.fg);
  // Now: a solid notch that pokes out above and below the strip.
  const int nx = xAt(ctx.utc);
  c.fillRect(nx - 2, y - 5, 4, h + 10, t.bg);
  c.fillRect(nx - 1, y - 5, 2, h + 10, t.fg);
}

const Bitmap &skyIcon(const WeatherReport &w) {
  switch (w.sky) {
    case Sky::kClear: return w.isDay ? kSkyClear : kSkyClearNight;
    case Sky::kPartlyCloudy: return kSkyPartlyCloudy;
    case Sky::kCloudy: return kSkyCloudy;
    case Sky::kFog: return kSkyFog;
    case Sky::kDrizzle: return kSkyDrizzle;
    case Sky::kRain: return kSkyRain;
    case Sky::kSnow: return kSkySnow;
    case Sky::kThunder: return kSkyThunder;
    case Sky::kUnknown: break;
  }
  return kSkyCloudy;
}

}  // namespace

void drawTimeFace(Canvas &c, const FaceContext &ctx) {
  const Theme &t = ctx.theme;
  const Settings &s = *ctx.settings;
  const DateTime &wall = ctx.local.wall;
  char buf[32];

  // ---- top row: date and battery -----------------------------------------
  snprintf(buf, sizeof buf, "%s %02d %s", weekdayShort(wall.weekday), wall.day, monthShort(wall.month));
  drawText(c, kFontMedium, kMargin, 24, buf, t.fg);
  drawBattery(c, kScreen - kMargin - 26, 12, ctx.batteryPercent, ctx.charging, t);

  // ---- the time ------------------------------------------------------------
  bool pm = false;
  formatClock(buf, wall.hour, wall.minute, s.clock24h, &pm);
  drawText(c, kFontHero, kScreen / 2, 106, buf, t.fg, Align::kCenter);
  if (!s.clock24h) drawText(c, kFontSmall, kScreen - kMargin, 36, pm ? "PM" : "AM", t.fg, Align::kRight);
  if (!ctx.timeValid) {
    // Until the clock is set, say so plainly instead of showing a wrong time.
    c.fillRoundRect(30, 60, 140, 26, 6, t.fg);
    drawText(c, kFontMedium, kScreen / 2, 81, "SET THE TIME", t.bg, Align::kCenter);
  }

  // ---- daylight ------------------------------------------------------------
  drawDaylightStrip(c, ctx, 122);

  // ---- three readouts ------------------------------------------------------
  const int labelY = 158, valueY = 180;
  // Steps, with a hairline progress towards the goal underneath.
  formatThousands(buf, ctx.steps);
  drawText(c, kFontSmall, kMargin, labelY, "STEPS", t.fg);
  drawText(c, kFontMedium, kMargin, valueY, buf, t.fg);
  const float goal = static_cast<float>(ctx.steps) / (s.stepGoal ? s.stepGoal : 1);
  c.fillRect(kMargin, valueY + 4, static_cast<int>(52 * (goal > 1 ? 1 : goal)), 2, t.fg);

  // Weather in the middle, if we have any.
  const int mid = kScreen / 2;
  const WeatherReport *w = ctx.weather;
  if (w && w->valid) {
    drawBitmap(c, skyIcon(*w), mid - 26, labelY - 10, t.fg);
    snprintf(buf, sizeof buf, "%d°", displayTemperature(w->temperatureC, s.fahrenheit));
    drawText(c, kFontMedium, mid + 2, labelY + 6, buf, t.fg);
    drawTextFit(c, kFontSmall, mid, valueY, skyLabel(w->sky), t.fg, 60, Align::kCenter);
  } else {
    drawText(c, kFontSmall, mid, labelY, "WEATHER", t.fg, Align::kCenter);
    drawText(c, kFontMedium, mid, valueY, ctx.wifiConfigured ? "--" : "NO WI-FI", t.fg, Align::kCenter);
  }

  // Next sun event: sunset while the sun is up, otherwise the next sunrise.
  const SunTimes today = homeSunTimes(ctx);
  const char *label = "SUNSET";
  EpochSeconds when = today.sunset;
  if (today.kind != SunTimes::kNormal) {
    label = today.kind == SunTimes::kPolarDay ? "MIDNIGHT" : "POLAR";
    when = 0;
  } else if (ctx.utc >= today.sunset) {
    label = "SUNRISE";
    when = homeSunTimes(ctx, 1).sunrise;
  } else if (ctx.utc < today.sunrise) {
    label = "SUNRISE";
    when = today.sunrise;
  }
  if (when) {
    const DateTime at = toLocalTime(ctx.homeRule, when).wall;
    formatClock(buf, at.hour, at.minute, s.clock24h);
  } else {
    snprintf(buf, sizeof buf, today.kind == SunTimes::kPolarDay ? "SUN" : "NIGHT");
  }
  drawText(c, kFontSmall, kScreen - kMargin, labelY, label, t.fg, Align::kRight);
  drawText(c, kFontMedium, kScreen - kMargin, valueY, buf, t.fg, Align::kRight);
}

}  // namespace liminal
