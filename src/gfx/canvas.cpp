// canvas.cpp: drawing primitives. Simple and integer-only; the screen is tiny
// and every frame is drawn from scratch, so clarity beats cleverness here.

#include "canvas.h"

#include <stdlib.h>
#include <string.h>

namespace liminal {

namespace {
inline int imin(int a, int b) { return a < b ? a : b; }
inline int imax(int a, int b) { return a > b ? a : b; }

// Integer square root (floor), for circle spans.
int isqrt(int v) {
  if (v <= 0) return 0;
  int r = 0;
  while ((r + 1) * (r + 1) <= v) ++r;
  return r;
}

// Is pixel (x, y) part of a pattern? Anchored to screen coordinates.
bool patternHit(Pattern p, int x, int y) {
  switch (p) {
    case Pattern::kSolid: return true;
    case Pattern::kHalf: return ((x + y) & 1) == 0;
    case Pattern::kQuarter: return (x & 1) == 0 && (y & 1) == 0;
    // Even rows only, every fourth column, shifted by two on alternate rows.
    case Pattern::kEighth: return (y & 1) == 0 && (x & 3) == ((y & 2) ? 2 : 0);
    case Pattern::kHatch: return ((x + y) & 3) == 0;
  }
  return false;
}
}  // namespace

void Canvas::clear(Color c) { memset(buf_, c == Color::kBlack ? 0xFF : 0x00, sizeof buf_); }

void Canvas::setPixel(int x, int y, Color c) {
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
  uint8_t &byte = buf_[y * kStride + (x >> 3)];
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (x & 7));
  if (c == Color::kBlack) byte |= mask; else byte &= static_cast<uint8_t>(~mask);
}

Color Canvas::pixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return Color::kWhite;
  return (buf_[y * kStride + (x >> 3)] & (0x80 >> (x & 7))) ? Color::kBlack : Color::kWhite;
}

void Canvas::hLine(int x, int y, int w, Color c) {
  if (y < 0 || y >= kHeight || w <= 0) return;
  const int x0 = imax(x, 0), x1 = imin(x + w, kWidth);
  for (int i = x0; i < x1; ++i) setPixel(i, y, c);
}

void Canvas::vLine(int x, int y, int h, Color c) {
  if (x < 0 || x >= kWidth || h <= 0) return;
  const int y0 = imax(y, 0), y1 = imin(y + h, kHeight);
  for (int j = y0; j < y1; ++j) setPixel(x, j, c);
}

void Canvas::fillRect(int x, int y, int w, int h, Color c) {
  for (int j = 0; j < h; ++j) hLine(x, y + j, w, c);
}

void Canvas::strokeRect(int x, int y, int w, int h, int t, Color c) {
  fillRect(x, y, w, t, c);
  fillRect(x, y + h - t, w, t, c);
  fillRect(x, y + t, t, h - 2 * t, c);
  fillRect(x + w - t, y + t, t, h - 2 * t, c);
}

// Rounded rectangles are drawn row by row: each row is inset by however far
// the corner circle curves away from the straight edge at that height.
void Canvas::fillRoundRect(int x, int y, int w, int h, int r, Color c) {
  r = imin(r, imin(w, h) / 2);
  for (int j = 0; j < h; ++j) {
    int inset = 0;
    const int fromEdge = j < r ? r - j : (j >= h - r ? j - (h - r - 1) : 0);
    if (fromEdge > 0) {
      // Sample the circle at the pixel centre for a symmetric, smooth corner.
      const int dy2 = (2 * fromEdge - 1) * (2 * fromEdge - 1);  // (2*dy)^2
      inset = r - (isqrt(4 * r * r - dy2) + 1) / 2;
    }
    hLine(x + inset, y + j, w - 2 * inset, c);
  }
}

void Canvas::strokeRoundRect(int x, int y, int w, int h, int r, int t, Color c) {
  // Paint pixels inside the outer rounded rectangle but outside the inner
  // one; pixels in the hole are left untouched.
  const int ix = x + t, iy = y + t, iw = w - 2 * t, ih = h - 2 * t;
  const int ir = imax(r - t, 0);
  if (iw <= 0 || ih <= 0) { fillRoundRect(x, y, w, h, r, c); return; }
  for (int j = 0; j < h; ++j) {
    for (int i = 0; i < w; ++i) {
      // Test membership of the outer and inner rounded rectangles.
      auto inside = [](int px, int py, int rx, int ry, int rw, int rh, int rr) {
        if (px < rx || py < ry || px >= rx + rw || py >= ry + rh) return false;
        const int cx = px < rx + rr ? rx + rr : (px >= rx + rw - rr ? rx + rw - rr - 1 : px);
        const int cy = py < ry + rr ? ry + rr : (py >= ry + rh - rr ? ry + rh - rr - 1 : py);
        if (cx == px || cy == py) return true;
        // Compare in doubled coordinates against the pixel-centre circle.
        const int dx = 2 * (px - cx) + (px < cx ? 1 : -1), dy = 2 * (py - cy) + (py < cy ? 1 : -1);
        return dx * dx + dy * dy <= 4 * rr * rr;
      };
      const int px = x + i, py = y + j;
      if (inside(px, py, x, y, w, h, r) && !inside(px, py, ix, iy, iw, ih, ir)) setPixel(px, py, c);
    }
  }
}

void Canvas::fillCircle(int cx, int cy, int r, Color c) {
  for (int dy = -r; dy <= r; ++dy) {
    const int span = isqrt(r * r - dy * dy + r);  // +r rounds the outline nicely
    hLine(cx - span, cy + dy, 2 * span + 1, c);
  }
}

void Canvas::strokeCircle(int cx, int cy, int r, int t, Color c) {
  const int ri = r - t;
  for (int dy = -r; dy <= r; ++dy) {
    const int outer = isqrt(r * r - dy * dy + r);
    const int d2 = ri * ri - dy * dy + ri;
    if (ri < 0 || d2 < 0) {
      hLine(cx - outer, cy + dy, 2 * outer + 1, c);
      continue;
    }
    const int inner = isqrt(d2);
    hLine(cx - outer, cy + dy, outer - inner, c);
    hLine(cx + inner + 1, cy + dy, outer - inner, c);
  }
}

void Canvas::line(int x0, int y0, int x1, int y1, int t, Color c) {
  // Bresenham, stamping a t x t square at each step.
  const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  const int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  const int half = (t - 1) / 2;
  for (;;) {
    if (t <= 1) setPixel(x0, y0, c); else fillRect(x0 - half, y0 - half, t, t, c);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void Canvas::fillPattern(int x, int y, int w, int h, Pattern p, Color c) {
  for (int j = imax(y, 0); j < imin(y + h, kHeight); ++j)
    for (int i = imax(x, 0); i < imin(x + w, kWidth); ++i)
      if (patternHit(p, i, j)) setPixel(i, j, c);
}

void Canvas::drawBitmap(int x, int y, const uint8_t *bits, int w, int h, Color c, bool rowPadded) {
  const int stride = (w + 7) / 8;
  for (int j = 0; j < h; ++j) {
    for (int i = 0; i < w; ++i) {
      const int bit = rowPadded ? j * stride * 8 + i : j * w + i;
      if (bits[bit >> 3] & (0x80 >> (bit & 7))) setPixel(x + i, y + j, c);
    }
  }
}

void Canvas::invertRect(int x, int y, int w, int h) {
  for (int j = imax(y, 0); j < imin(y + h, kHeight); ++j)
    for (int i = imax(x, 0); i < imin(x + w, kWidth); ++i)
      setPixel(i, j, pixel(i, j) == Color::kBlack ? Color::kWhite : Color::kBlack);
}

}  // namespace liminal
