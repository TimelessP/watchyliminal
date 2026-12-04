// world_face.cpp: home plus three other cities.
//
//   LONDON  HOME                 FRI
//   22:47
//   NEW YORK                -5H  FRI
//   17:47
//   ...
//
// Each city has its own daylight-saving rule, so offsets are always right,
// including in the weeks when Europe and America change clocks on different
// dates.

#include <stdio.h>

#include "ui/faces.h"

namespace liminal {
namespace {

void drawRow(Canvas &c, const FaceContext &ctx, int top, const ZoneInfo &zone, bool isHome) {
  const Theme &t = ctx.theme;
  TimeZoneRule rule;
  parsePosixTimeZone(zone.posixRule, rule);
  const LocalTime there = toLocalTime(rule, ctx.utc);
  char buf[24];

  drawText(c, kFontSmall, kMargin, top + 11, zone.city, t.fg);
  formatClock(buf, there.wall.hour, there.wall.minute, ctx.settings->clock24h);
  drawText(c, kFontLarge, kMargin, top + 43, buf, t.fg);

  // Right side: offset from home (or "HOME") and the weekday there.
  if (isHome) {
    snprintf(buf, sizeof buf, "HOME");
  } else {
    const int32_t diff = there.utcOffset - ctx.local.utcOffset;
    const int32_t m = (diff < 0 ? -diff : diff) / 60;
    if (m % 60) snprintf(buf, sizeof buf, "%c%ld:%02ldH", diff < 0 ? '-' : '+', (long)(m / 60), (long)(m % 60));
    else snprintf(buf, sizeof buf, "%c%ldH", diff < 0 ? '-' : '+', (long)(m / 60));
  }
  drawText(c, kFontSmall, kScreen - kMargin, top + 27, buf, t.fg, Align::kRight);
  drawText(c, kFontMedium, kScreen - kMargin, top + 43, weekdayShort(there.wall.weekday), t.fg, Align::kRight);
}

}  // namespace

void drawWorldFace(Canvas &c, const FaceContext &ctx) {
  const int rowH = 47;
  drawRow(c, ctx, 2, *ctx.home, true);
  for (int i = 0; i < Settings::kWorldClocks; ++i) {
    c.hLine(kMargin, 2 + rowH * (i + 1) - 1, kContentWidth, ctx.theme.fg);
    const uint16_t idx = findZoneIndex(ctx.settings->worldZones[i], 0);
    drawRow(c, ctx, 2 + rowH * (i + 1), kZones[idx], false);
  }
}

}  // namespace liminal
