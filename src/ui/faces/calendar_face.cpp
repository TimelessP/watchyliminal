// calendar_face.cpp: this month at a glance.
//
//   DECEMBER                 2026  WK 49
//    M   T   W   T   F   S   S
//        1   2   3  [4]  5   6
//    7   8   9  10  11  12  13
//   ...
//
// Weeks start on Monday (ISO 8601) unless the wearer chooses Sunday.
// Weekend columns get a faint dither so the week's shape is easy to see.

#include <stdio.h>

#include <initializer_list>

#include "ui/faces.h"

namespace liminal {

void drawCalendarFace(Canvas &c, const FaceContext &ctx) {
  const Theme &t = ctx.theme;
  const DateTime &today = ctx.local.wall;
  const bool sundayFirst = ctx.settings->weekStartsSunday;
  char buf[24];

  // ---- header --------------------------------------------------------------
  drawText(c, kFontMedium, kMargin, 24, monthLong(today.month), t.fg);
  snprintf(buf, sizeof buf, "%d  WK %d", today.year, isoWeekNumber(today.year, today.month, today.day));
  drawText(c, kFontSmall, kScreen - kMargin, 24, buf, t.fg, Align::kRight);

  // ---- grid geometry -------------------------------------------------------
  const int colW = 27, gridX = (kScreen - 7 * colW) / 2;  // 189 px wide, centred
  const int headY = 46, firstRow = 70, rowH = 22;
  static const char *const kInitials = "MTWTFSS";

  // Column index (0..6) of a weekday (Monday = 0).
  auto column = [&](int weekdayMon0) { return sundayFirst ? (weekdayMon0 + 1) % 7 : weekdayMon0; };

  // Weekend tint behind Saturday and Sunday columns, full grid height.
  for (int wd : {5, 6}) {
    c.fillPattern(gridX + column(wd) * colW + 1, headY + 4, colW - 2, 6 * rowH + 4, Pattern::kEighth, t.fg);
  }
  for (int wd = 0; wd < 7; ++wd) {
    const char letter[2] = {kInitials[wd], '\0'};
    drawText(c, kFontSmall, gridX + column(wd) * colW + colW / 2, headY, letter, t.fg, Align::kCenter);
  }
  c.hLine(kMargin, headY + 6, kContentWidth, t.fg);

  // ---- days ----------------------------------------------------------------
  const DayNumber first = daysFromCivil(today.year, today.month, 1);
  const int startCol = column(weekdayFromDays(first));
  const int days = daysInMonth(today.year, today.month);
  for (int d = 1; d <= days; ++d) {
    const int cell = startCol + d - 1;
    const int cx = gridX + (cell % 7) * colW + colW / 2;
    const int baseline = firstRow + (cell / 7) * rowH;
    snprintf(buf, sizeof buf, "%d", d);
    if (d == today.day) {
      // Today: a solid tile with the number knocked out of it.
      c.fillRoundRect(cx - 12, baseline - 17, 25, 21, 5, t.fg);
      drawText(c, kFontCompact, cx, baseline, buf, t.bg, Align::kCenter);
    } else {
      drawText(c, kFontCompact, cx, baseline, buf, t.fg, Align::kCenter);
    }
  }
}

}  // namespace liminal
