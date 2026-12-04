// menu_ui.cpp: see menu_ui.h.

#include "menu_ui.h"

namespace liminal {

void drawTitle(Canvas &c, const char *title, const Theme &t) {
  drawTextFit(c, kFontMedium, kMargin, 21, title, t.fg, kContentWidth);
  c.fillRect(kMargin, 26, kContentWidth, 2, t.fg);
}

void drawList(Canvas &c, int count, int selected, RowFn row, void *user, const Theme &t) {
  // Keep the selection in view, a little away from the edges when possible.
  int top = selected - kVisibleRows / 2;
  if (top > count - kVisibleRows) top = count - kVisibleRows;
  if (top < 0) top = 0;
  const bool scrolls = count > kVisibleRows;
  const int right = kScreen - kMargin - (scrolls ? 6 : 0);

  for (int i = top; i < count && i < top + kVisibleRows; ++i) {
    char value[24] = "";
    const ListRow r = row(i, user, value, sizeof value);
    const int y = kListTop + (i - top) * kRowHeight;
    const bool sel = i == selected;
    const Color ink = sel ? t.bg : t.fg;
    if (sel) c.fillRoundRect(kMargin - 4, y + 1, right - kMargin + 8, kRowHeight - 2, 6, t.fg);
    int valueW = 0;
    if (r.value && r.value[0]) {
      valueW = textWidth(kFontSmall, r.value) + 8;
      drawText(c, kFontSmall, right, y + 17, r.value, ink, Align::kRight);
    }
    drawTextFit(c, kFontMedium, kMargin, y + 19, r.label, ink, right - kMargin - valueW);
  }

  if (scrolls) {
    // A thin track with a thumb proportional to the visible fraction.
    const int trackY = kListTop + 2, trackH = kVisibleRows * kRowHeight - 4, x = kScreen - kMargin - 2;
    c.vLine(x, trackY, trackH, t.fg);
    const int thumbH = trackH * kVisibleRows / count < 8 ? 8 : trackH * kVisibleRows / count;
    const int thumbY = trackY + (trackH - thumbH) * top / (count - kVisibleRows);
    c.fillRoundRect(x - 1, thumbY, 3, thumbH, 1, t.fg);
  }
}

void drawHint(Canvas &c, const char *hint, const Theme &t) {
  drawTextFit(c, kFontSmall, kScreen / 2, kScreen - 6, hint, t.fg, kContentWidth, Align::kCenter);
}

namespace {
// One "[KEY] ACTION" hint; returns its width. Measures only when !draw.
int keyHint(Canvas &c, int x, int baseline, const char *key, const char *action, const Theme &t, bool draw) {
  const int pad = 3;
  const int keyW = textWidth(kFontSmall, key) + 2 * pad;
  const int w = keyW + 4 + textWidth(kFontSmall, action);
  if (!draw) return w;
  const int h = kFontSmall.capHeight + 2 * pad;
  c.fillRoundRect(x, baseline - kFontSmall.capHeight - pad, keyW, h, 3, t.fg);
  drawText(c, kFontSmall, x + pad, baseline, key, t.bg);
  drawText(c, kFontSmall, x + keyW + 4, baseline, action, t.fg);
  return w;
}
}  // namespace

void drawKeyHints(Canvas &c, const char *leftKey, const char *leftAction, const char *rightKey,
                  const char *rightAction, const Theme &t) {
  const int baseline = kScreen - 6;
  if (leftKey) keyHint(c, kMargin, baseline, leftKey, leftAction, t, true);
  if (rightKey) {
    const int w = keyHint(c, 0, baseline, rightKey, rightAction, t, false);
    keyHint(c, kScreen - kMargin - w, baseline, rightKey, rightAction, t, true);
  }
}

void drawMessage(Canvas &c, const char *title, const char *const *lines, int lineCount, const char *hint,
                 const Theme &t) {
  drawTitle(c, title, t);
  int y = 56;
  for (int i = 0; i < lineCount; ++i, y += 24) {
    drawTextFit(c, kFontMedium, kScreen / 2, y, lines[i], t.fg, kContentWidth, Align::kCenter);
  }
  if (hint) drawHint(c, hint, t);
}

}  // namespace liminal
