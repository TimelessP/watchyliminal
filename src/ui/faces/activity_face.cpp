// activity_face.cpp: steps, the last week, the battery, the year.
//
//   TODAY                              94%
//   7,520                       OF 8,000
//   [=========================------]
//    _   _       _   _   _   _   _
//   | | | | |   | | | | | | | | | | |      the last 8 days; the dotted
//   | |-|-|-|---|-|-|-|-|-|-|-|-|-|-|---   line is the goal
//    F   S   S   M   T   W   T  [F]     today highlighted
//   BATTERY 3.98V                YEAR 2026
//   78%                            DAY 338

#include <stdio.h>

#include "ui/faces.h"

namespace liminal {

void drawActivityFace(Canvas &c, const FaceContext &ctx) {
  const Theme &t = ctx.theme;
  const Settings &s = *ctx.settings;
  const DateTime &wall = ctx.local.wall;
  char buf[32], num[16];

  // ---- today ---------------------------------------------------------------
  drawText(c, kFontSmall, kMargin, 18, "STEPS TODAY", t.fg);
  formatThousands(buf, ctx.steps);
  drawText(c, kFontLarge, kMargin, 52, buf, t.fg);
  const float progress = static_cast<float>(ctx.steps) / s.stepGoal;
  snprintf(buf, sizeof buf, "%d%%", static_cast<int>(progress * 100 + 0.5f));
  drawText(c, kFontMedium, kScreen - kMargin, 32, buf, t.fg, Align::kRight);
  formatThousands(num, s.stepGoal);
  snprintf(buf, sizeof buf, "OF %s", num);
  drawText(c, kFontSmall, kScreen - kMargin, 52, buf, t.fg, Align::kRight);
  drawProgressBar(c, kMargin, 60, kContentWidth, 10, progress, t);

  // ---- the last eight days ---------------------------------------------------
  // Bars for the previous seven days (oldest left) and today (solid, right).
  const int chartTop = 82, chartBottom = 132, barW = 15, slot = 23;
  const int chartX = kMargin + (kContentWidth - 8 * slot + (slot - barW)) / 2;
  uint32_t values[8];
  uint32_t peak = s.stepGoal;
  for (int i = 0; i < 7; ++i) values[i] = ctx.stepHistory ? ctx.stepHistory[6 - i] : 0;
  values[7] = ctx.steps;
  for (uint32_t v : values) if (v > peak) peak = v;
  const int span = chartBottom - chartTop;
  for (int i = 0; i < 8; ++i) {
    const int h = static_cast<int>(static_cast<uint64_t>(values[i]) * span / peak);
    const int x = chartX + i * slot;
    if (h > 0) {
      if (i == 7) c.fillRoundRect(x, chartBottom - h, barW, h, 3, t.fg);
      else {
        c.fillPattern(x, chartBottom - h, barW, h, Pattern::kHalf, t.fg);
        c.strokeRoundRect(x, chartBottom - h, barW, h, 3, 1, t.fg);
      }
    }
    // Bar i is (7 - i) days ago, so its weekday is today's shifted by i.
    const int wd = (wall.weekday + i) % 7;
    const char letter[2] = {"MTWTFSS"[wd], '\0'};
    if (i == 7) {  // today's letter on a small solid tile
      c.fillRoundRect(x, chartBottom + 3, barW, 14, 3, t.fg);
      drawText(c, kFontSmall, x + barW / 2, chartBottom + 14, letter, t.bg, Align::kCenter);
    } else {
      drawText(c, kFontSmall, x + barW / 2, chartBottom + 14, letter, t.fg, Align::kCenter);
    }
  }
  // Goal line, dashed, across the chart.
  const int goalY = chartBottom - static_cast<int>(static_cast<uint64_t>(s.stepGoal) * span / peak);
  for (int x = kMargin; x < kScreen - kMargin; x += 6) c.hLine(x, goalY, 3, t.fg);
  c.hLine(kMargin, chartBottom, kContentWidth, t.fg);

  // ---- battery and the year --------------------------------------------------
  snprintf(buf, sizeof buf, ctx.charging ? "BATTERY %.2fV +" : "BATTERY %.2fV", static_cast<double>(ctx.batteryVolts));
  drawText(c, kFontSmall, kMargin, 166, buf, t.fg);
  snprintf(buf, sizeof buf, "%d%%", ctx.batteryPercent);
  drawText(c, kFontMedium, kMargin, 186, buf, t.fg);

  const int doy = dayOfYear(wall.year, wall.month, wall.day);
  snprintf(buf, sizeof buf, "YEAR %d", wall.year);
  drawText(c, kFontSmall, kScreen - kMargin, 166, buf, t.fg, Align::kRight);
  snprintf(buf, sizeof buf, "DAY %d", doy);
  drawText(c, kFontMedium, kScreen - kMargin, 186, buf, t.fg, Align::kRight);
}

}  // namespace liminal
