// sky_face.cpp: the Sun and the Moon over the home city.
//
//   [sunrise] 07:49            15:54 [sunset]
//            DAYLIGHT 7H 46M
//          -1M 12S VS YESTERDAY
//   ------------------------------------------
//     ,--.     WAXING
//    (    )    CRESCENT
//     `--'     34%
//              FULL 12 DEC
//
// Everything is computed on the watch from the city's coordinates
// (src/core/astro.cpp): no network needed.

#include <stdio.h>

#include "generated/icons.h"
#include "ui/faces.h"

namespace liminal {

void drawSkyFace(Canvas &c, const FaceContext &ctx) {
  const Theme &t = ctx.theme;
  const Settings &s = *ctx.settings;
  char buf[32];

  // ---- the Sun ---------------------------------------------------------------
  const SunTimes today = homeSunTimes(ctx);
  const SunTimes yesterday = homeSunTimes(ctx, -1);
  if (today.kind == SunTimes::kNormal) {
    DateTime rise = toLocalTime(ctx.homeRule, today.sunrise).wall;
    DateTime set = toLocalTime(ctx.homeRule, today.sunset).wall;
    drawBitmap(c, kSunrise, kMargin, 8, t.fg);
    drawText(c, kFontSmall, kMargin + 18, 18, "SUNRISE", t.fg);
    formatClock(buf, rise.hour, rise.minute, s.clock24h);
    drawText(c, kFontMedium, kMargin, 42, buf, t.fg);
    drawBitmap(c, kSunset, kScreen - kMargin - 14, 8, t.fg);
    drawText(c, kFontSmall, kScreen - kMargin - 18, 18, "SUNSET", t.fg, Align::kRight);
    formatClock(buf, set.hour, set.minute, s.clock24h);
    drawText(c, kFontMedium, kScreen - kMargin, 42, buf, t.fg, Align::kRight);

    const int32_t length = static_cast<int32_t>(today.sunset - today.sunrise);
    char dur[16];
    formatDuration(dur, length);
    snprintf(buf, sizeof buf, "DAY %s", dur);
    drawText(c, kFontMedium, kScreen / 2, 70, buf, t.fg, Align::kCenter);
    if (yesterday.kind == SunTimes::kNormal) {
      char delta[16];
      formatSignedMinSec(delta, length - static_cast<int32_t>(yesterday.sunset - yesterday.sunrise));
      snprintf(buf, sizeof buf, "%s VS YESTERDAY", delta);
      drawText(c, kFontSmall, kScreen / 2, 88, buf, t.fg, Align::kCenter);
    }
  } else {
    drawText(c, kFontMedium, kScreen / 2, 42, today.kind == SunTimes::kPolarDay ? "MIDNIGHT SUN" : "POLAR NIGHT",
             t.fg, Align::kCenter);
    drawText(c, kFontSmall, kScreen / 2, 66, today.kind == SunTimes::kPolarDay ? "THE SUN DOES NOT SET TODAY"
                                                                               : "THE SUN DOES NOT RISE TODAY",
             t.fg, Align::kCenter);
  }
  c.hLine(kMargin, 100, kContentWidth, t.fg);

  // ---- the Moon --------------------------------------------------------------
  const MoonPhase moon = moonPhase(ctx.utc);
  const bool southern = ctx.home->latitude < 0;
  drawMoon(c, 52, 146, 36, moon.elongation, southern, t);

  const int tx = 102;
  const char *label = moonPhaseLabel(moonPhaseName(moon));
  // Two-word names go on two lines ("WAXING" / "CRESCENT").
  const char *space = nullptr;
  for (const char *p = label; *p; ++p) if (*p == ' ') space = p;
  if (space) {
    snprintf(buf, sizeof buf, "%.*s", static_cast<int>(space - label), label);
    drawText(c, kFontSmall, tx, 120, buf, t.fg);
    drawText(c, kFontSmall, tx, 134, space + 1, t.fg);
  } else {
    drawText(c, kFontSmall, tx, 134, label, t.fg);
  }
  snprintf(buf, sizeof buf, "%d%%", static_cast<int>(moon.illumination * 100 + 0.5f));
  drawText(c, kFontLarge, tx, 168, buf, t.fg);

  // Whichever of new / full moon comes next.
  const EpochSeconds nextFull = nextMoonElongation(ctx.utc, 180.0f);
  const EpochSeconds nextNew = nextMoonElongation(ctx.utc, 0.0f);
  const bool fullFirst = nextFull < nextNew;
  const DateTime when = toLocalTime(ctx.homeRule, fullFirst ? nextFull : nextNew).wall;
  snprintf(buf, sizeof buf, "%s %d %s", fullFirst ? "FULL" : "NEW", when.day, monthShort(when.month));
  drawText(c, kFontSmall, tx, 186, buf, t.fg);
}

}  // namespace liminal
