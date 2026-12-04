// gallery.cpp: render every face for a few fixed situations.
//
//   .pio/build/sim/program gallery OUT_DIR
//
// Writes OUT_DIR/<face>-<scenario>-<theme>.pbm. Used for design work and for
// the README screenshots (tools/screenshots/render.py).

#include <stdio.h>
#include <string.h>

#include "pbm.h"
#include "sim.h"
#include "ui/faces.h"

namespace liminal {

namespace {

struct Scenario {
  const char *name;
  const char *zone;
  int y, mo, d, h, mi;  // local wall time in that zone
  uint32_t steps;
  float volts;
  bool weather;
  float tempC;
  Sky sky;
};

const Scenario kScenarios[] = {
    {"london-winter-evening", "Europe/London", 2026, 12, 4, 22, 47, 7520, 3.98f, true, 8.4f, Sky::kCloudy},
    {"london-summer-morning", "Europe/London", 2027, 6, 21, 7, 5, 1204, 4.12f, true, 17.6f, Sky::kPartlyCloudy},
    {"sydney-afternoon", "Australia/Sydney", 2027, 1, 15, 15, 30, 11840, 3.71f, true, 29.2f, Sky::kClear},
    {"tromso-polar-night", "Europe/Oslo", 2026, 12, 21, 12, 0, 300, 3.60f, false, 0, Sky::kUnknown},
};

const char *faceName(Face f) {
  static const char *const k[] = {"time", "calendar", "sky", "activity", "world", "logo"};
  return k[static_cast<int>(f)];
}

}  // namespace

int runGallery(const char *outDir) {
  int written = 0;
  for (const Scenario &sc : kScenarios) {
    Settings settings;
    setDefaults(settings);
    strncpy(settings.homeZone, sc.zone, sizeof settings.homeZone - 1);
    settings.enabledFaces = 0xFF;  // include the logo face in the gallery

    const ZoneInfo &home = kZones[findZoneIndex(sc.zone, 0)];
    TimeZoneRule rule;
    parsePosixTimeZone(home.posixRule, rule);
    DateTime wall;
    wall.year = static_cast<int16_t>(sc.y); wall.month = static_cast<uint8_t>(sc.mo);
    wall.day = static_cast<uint8_t>(sc.d); wall.hour = static_cast<uint8_t>(sc.h);
    wall.minute = static_cast<uint8_t>(sc.mi);
    const EpochSeconds utc = toUtc(rule, wall);

    static uint32_t history[7] = {9120, 6480, 10350, 4210, 8800, 12040, 7310};
    WeatherReport weather;
    weather.valid = sc.weather;
    weather.temperatureC = sc.tempC;
    weather.highC = sc.tempC + 3;
    weather.lowC = sc.tempC - 4;
    weather.sky = sc.sky;
    weather.isDay = sc.h >= 7 && sc.h < 17;
    weather.fetchedAt = utc - 1200;

    for (int dark = 0; dark <= 1; ++dark) {
      settings.darkMode = dark;
      FaceContext ctx;
      ctx.settings = &settings;
      ctx.theme = Theme::forMode(dark);
      ctx.utc = utc;
      ctx.home = &home;
      ctx.homeRule = rule;
      ctx.local = toLocalTime(rule, utc);
      ctx.batteryVolts = sc.volts;
      ctx.batteryPercent = batteryPercent(sc.volts);
      ctx.steps = sc.steps;
      ctx.stepHistory = history;
      ctx.weather = &weather;
      ctx.wifiConfigured = sc.weather;
      ctx.pageCount = static_cast<int>(Face::kCount) - 1;
      for (int f = 0; f < static_cast<int>(Face::kCount); ++f) {
        ctx.pageIndex = f;
        Canvas canvas;
        drawFace(static_cast<Face>(f), canvas, ctx);
        char path[512];
        snprintf(path, sizeof path, "%s/%s-%s-%s.pbm", outDir, faceName(static_cast<Face>(f)), sc.name,
                 dark ? "dark" : "light");
        if (writePbm(canvas, path)) ++written;
      }
    }
  }
  printf("gallery: wrote %d frames to %s\n", written, outDir);
  return written > 0 ? 0 : 1;
}

}  // namespace liminal
