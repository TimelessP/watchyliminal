// faces.h: the watch faces.
//
// A face is a pure function from "what is true right now" (FaceContext) to
// pixels. Faces never read hardware, never block and never change state,
// which is why the simulator can render them for any date, place or battery
// level (see tools/screenshots).

#pragma once

#include "core/astro.h"
#include "core/settings.h"
#include "core/timezone.h"
#include "core/weather.h"
#include "core/zones.h"
#include "gfx/canvas.h"
#include "ui.h"

namespace liminal {

struct FaceContext {
  const Settings *settings = nullptr;
  Theme theme = Theme::light();

  EpochSeconds utc = 0;
  const ZoneInfo *home = nullptr;  // home city
  TimeZoneRule homeRule;
  LocalTime local;                 // `utc` on the home wall clock
  bool timeValid = true;           // false until the clock has been set

  float batteryVolts = 4.0f;
  uint8_t batteryPercent = 80;
  bool charging = false;

  uint32_t steps = 0;              // since local midnight
  const uint32_t *stepHistory = nullptr;  // 7 previous days, [0] = yesterday

  const WeatherReport *weather = nullptr;
  bool wifiConfigured = false;

  // Page indicator: index of this face among the enabled ones, and how many.
  int pageIndex = 0;
  int pageCount = 1;
};

// Draws one face, including the background and page pips.
void drawFace(Face face, Canvas &canvas, const FaceContext &ctx);

// The individual faces (src/ui/faces/*.cpp).
void drawTimeFace(Canvas &c, const FaceContext &ctx);
void drawCalendarFace(Canvas &c, const FaceContext &ctx);
void drawSkyFace(Canvas &c, const FaceContext &ctx);
void drawActivityFace(Canvas &c, const FaceContext &ctx);
void drawWorldFace(Canvas &c, const FaceContext &ctx);
void drawLogoFace(Canvas &c, const FaceContext &ctx);

// Shared by several faces: sunrise/sunset for the home city on the local
// date of `ctx.local`.
SunTimes homeSunTimes(const FaceContext &ctx, int dayOffset = 0);

}  // namespace liminal
