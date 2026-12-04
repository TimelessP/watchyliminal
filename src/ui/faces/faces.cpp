// faces.cpp: the dispatcher plus helpers shared between faces.

#include "ui/faces.h"

namespace liminal {

SunTimes homeSunTimes(const FaceContext &ctx, int dayOffset) {
  const DayNumber day = daysFromCivil(ctx.local.wall.year, ctx.local.wall.month, ctx.local.wall.day) + dayOffset;
  return sunTimes(day, ctx.local.utcOffset, ctx.home->latitude, ctx.home->longitude);
}

void drawFace(Face face, Canvas &canvas, const FaceContext &ctx) {
  canvas.clear(ctx.theme.bg);
  switch (face) {
    case Face::kTime: drawTimeFace(canvas, ctx); break;
    case Face::kCalendar: drawCalendarFace(canvas, ctx); break;
    case Face::kSky: drawSkyFace(canvas, ctx); break;
    case Face::kActivity: drawActivityFace(canvas, ctx); break;
    case Face::kWorld: drawWorldFace(canvas, ctx); break;
    case Face::kLogo: drawLogoFace(canvas, ctx); return;  // full-bleed: no pips
    case Face::kCount: break;
  }
  drawPagePips(canvas, ctx.pageIndex, ctx.pageCount, ctx.theme);
}

}  // namespace liminal
