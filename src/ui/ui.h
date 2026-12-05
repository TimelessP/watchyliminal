// ui.h: shared vocabulary for everything that draws.
//
// Layout grid
// -----------
// The screen is 200 x 200 pixels. Content sits inside an 8 px margin, and
// vertical rhythm uses multiples of 4 px. Text sizes come from the Liminal
// Rounded family (gfx/font.h): Hero 66, Large 30, Medium 16, Compact 13 and
// Small 10 px cap height.
//
// Colour
// ------
// Everything is drawn in two logical colours, `fg` (ink) and `bg` (paper),
// which swap in dark mode. A few things, like the Moon's lit side, are drawn
// in absolute white/black on purpose; they say so where they do it.

#pragma once

#include <stdint.h>

#include "core/civil_time.h"
#include "gfx/canvas.h"
#include "gfx/font.h"

namespace liminal {

constexpr int kScreen = Canvas::kWidth;  // 200
constexpr int kMargin = 8;
constexpr int kContentWidth = kScreen - 2 * kMargin;  // 184

struct Theme {
  Color fg;
  Color bg;
  static Theme light() { return {Color::kBlack, Color::kWhite}; }
  static Theme dark() { return {Color::kWhite, Color::kBlack}; }
  static Theme forMode(bool darkMode) { return darkMode ? dark() : light(); }
};

// ---- text formatting (no allocation; callers own the buffers) -------------

// "07:59" (24 h) or "7:59" (12 h); `buf` needs 8 bytes. `*isPm` is set in 12-hour mode.
void formatClock(char *buf, int hour, int minute, bool clock24h, bool *isPm = nullptr);

// 7520 -> "7,520".
void formatThousands(char *buf, uint32_t value);

// 27960 s -> "7H 46M"; under an hour -> "46M".
void formatDuration(char *buf, int32_t seconds);

// Signed short duration, e.g. "+1M 12S" or "-58S", for day-length changes.
void formatSignedMinSec(char *buf, int32_t seconds);

const char *weekdayShort(int weekdayMon0);  // "MON"
const char *weekdayLong(int weekdayMon0);   // "MONDAY"
const char *monthShort(int month);          // "DEC"
const char *monthLong(int month);           // "DECEMBER"

// ---- widgets -----------------------------------------------------------

// Battery outline with a fill proportional to `percent`. 26 x 12 px.
void drawBattery(Canvas &c, int x, int y, uint8_t percent, bool charging, const Theme &t);

// Rounded progress bar; `fraction` is clamped to 0..1.
void drawProgressBar(Canvas &c, int x, int y, int w, int h, float fraction, const Theme &t);

// Page indicator: one pill per enabled face, the current one long and solid.
void drawPagePips(Canvas &c, int current, int count, const Theme &t);

// The Moon as it looks tonight: a disc of radius r whose lit part is always
// white and whose dark part is a sparse dither, in both themes (a bright
// moon on a dark sky looks right; an inverted one does not).
// `southern` mirrors it for the southern hemisphere, where the waxing moon
// is lit on the left.
void drawMoon(Canvas &c, int cx, int cy, int r, float elongation, bool southern, const Theme &t);

// A small label + value block: label in Small, value in Medium beneath it.
void drawStat(Canvas &c, int x, int labelBaseline, const char *label, const char *value, const Theme &t,
              Align align = Align::kLeft);

}  // namespace liminal
