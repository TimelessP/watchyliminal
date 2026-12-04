// ui.cpp: formatting helpers and widgets shared by faces and menus.

#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace liminal {

// ---- formatting --------------------------------------------------------

void formatClock(char *buf, int hour, int minute, bool clock24h, bool *isPm) {
  if (clock24h) {
    snprintf(buf, 8, "%02d:%02d", hour % 24, minute % 60);
    if (isPm) *isPm = false;
    return;
  }
  const int h12 = (hour % 12 == 0) ? 12 : hour % 12;  // 0:30 -> 12:30 AM
  snprintf(buf, 8, "%d:%02d", h12, minute % 60);
  if (isPm) *isPm = hour >= 12;
}

void formatThousands(char *buf, uint32_t value) {
  char digits[12];
  const int n = snprintf(digits, sizeof digits, "%lu", static_cast<unsigned long>(value));
  int out = 0;
  for (int i = 0; i < n; ++i) {
    buf[out++] = digits[i];
    const int remaining = n - 1 - i;
    if (remaining > 0 && remaining % 3 == 0) buf[out++] = ',';
  }
  buf[out] = '\0';
}

void formatDuration(char *buf, int32_t seconds) {
  if (seconds < 0) seconds = 0;
  const int h = seconds / 3600, m = (seconds / 60) % 60;
  if (h > 0) snprintf(buf, 12, "%dH %02dM", h, m);
  else snprintf(buf, 12, "%dM", m);
}

void formatSignedMinSec(char *buf, int32_t seconds) {
  const char sign = seconds < 0 ? '-' : '+';
  const int32_t a = seconds < 0 ? -seconds : seconds;
  if (a >= 60) snprintf(buf, 16, "%c%ldM %02ldS", sign, static_cast<long>(a / 60), static_cast<long>(a % 60));
  else snprintf(buf, 16, "%c%ldS", sign, static_cast<long>(a));
}

const char *weekdayShort(int d) {
  static const char *const k[] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};
  return k[(d % 7 + 7) % 7];
}

const char *weekdayLong(int d) {
  static const char *const k[] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};
  return k[(d % 7 + 7) % 7];
}

const char *monthShort(int m) {
  static const char *const k[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                  "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  return (m >= 1 && m <= 12) ? k[m - 1] : "---";
}

const char *monthLong(int m) {
  static const char *const k[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
                                  "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
  return (m >= 1 && m <= 12) ? k[m - 1] : "---";
}

// ---- widgets -----------------------------------------------------------

void drawBattery(Canvas &c, int x, int y, uint8_t percent, bool charging, const Theme &t) {
  // Body 23 x 12 with a 2 px wall, plus a 3 x 6 terminal nub on the right.
  c.strokeRoundRect(x, y, 23, 12, 3, 2, t.fg);
  c.fillRect(x + 23, y + 3, 3, 6, t.fg);
  // Four segments: the ADC is only good to a few percent, so coarse steps
  // tell the truth better than a smooth bar. Any charge shows one segment.
  const int segments = percent == 0 ? 0 : 1 + (percent - 1) * 4 / 100;
  for (int i = 0; i < segments; ++i) c.fillRect(x + 4 + i * 4, y + 4, 3, 4, t.fg);
  if (charging) {
    // A tiny lightning bolt in the middle, punched out of the segments.
    static const uint8_t kBolt[] = {0x30, 0x60, 0xF0, 0x30, 0x60};  // 4 x 5 px
    c.fillRect(x + 8, y + 3, 7, 6, t.bg);
    c.drawBitmap(x + 9, y + 3, kBolt, 4, 5, t.fg);
  }
}

void drawProgressBar(Canvas &c, int x, int y, int w, int h, float fraction, const Theme &t) {
  if (fraction < 0) fraction = 0;
  if (fraction > 1) fraction = 1;
  c.strokeRoundRect(x, y, w, h, h / 2, 1, t.fg);
  const int inner = w - 4;
  const int fill = static_cast<int>(inner * fraction + 0.5f);
  if (fill > 0) c.fillRoundRect(x + 2, y + 2, fill < h - 4 ? h - 4 : fill, h - 4, (h - 4) / 2, t.fg);
}

void drawPagePips(Canvas &c, int current, int count, const Theme &t) {
  if (count <= 1) return;
  const int pip = 4, active = 12, gap = 4, y = kScreen - 5;
  const int total = (count - 1) * (pip + gap) + active;
  int x = (kScreen - total) / 2;
  for (int i = 0; i < count; ++i) {
    const int w = (i == current) ? active : pip;
    if (i == current) c.fillRoundRect(x, y, w, 3, 1, t.fg);
    else c.strokeRect(x, y, pip, 3, 1, t.fg);
    x += w + gap;
  }
}

void drawMoon(Canvas &c, int cx, int cy, int r, float elongation, bool southern, const Theme &t) {
  // The terminator (day/night line on the Moon) is half an ellipse whose
  // horizontal semi-axis is r * cos(elongation): a straight line at the
  // quarters, the full limb at new and full moon. For each row we find where
  // the lit part starts and ends and paint the rest with a sparse dither.
  const float k = cosf(elongation * 3.14159265f / 180.0f);  // +1 new, -1 full
  const bool waxing = elongation < 180.0f;
  const bool litOnRight = waxing != southern;
  for (int dy = -r; dy <= r; ++dy) {
    const float half = sqrtf(static_cast<float>(r * r - dy * dy) + 0.25f * r);
    const float term = half * k;  // terminator offset from the centre line
    for (int dx = static_cast<int>(-half); dx <= static_cast<int>(half); ++dx) {
      // Mirror so the maths can always assume "lit on the right".
      const float x = litOnRight ? dx : -dx;
      const bool lit = x >= term;
      const int px = cx + dx, py = cy + dy;
      if (lit) c.setPixel(px, py, Color::kWhite);  // absolute white, by design
      else c.setPixel(px, py, ((px + py) & 1) == 0 && (py & 1) == 0 ? Color::kWhite : Color::kBlack);
    }
  }
  // Rim in the theme colour so the disc reads against either background.
  c.strokeCircle(cx, cy, r + 1, 1, t.fg);
  if (t.bg == Color::kWhite) c.strokeCircle(cx, cy, r, 1, Color::kBlack);
}

void drawStat(Canvas &c, int x, int labelBaseline, const char *label, const char *value, const Theme &t,
              Align align) {
  drawText(c, kFontSmall, x, labelBaseline, label, t.fg, align);
  drawText(c, kFontMedium, x, labelBaseline + 22, value, t.fg, align);
}

}  // namespace liminal
