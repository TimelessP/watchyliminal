// canvas.h: a 200 x 200, one-bit-per-pixel drawing surface.
//
// Every screen in Liminal draws into a Canvas; only at the very end does the
// platform layer copy it to the e-paper panel (src/platform/esp32/display.cpp)
// or to a PNG (the host simulator). Keeping drawing independent of the panel
// driver is what lets the whole UI be rendered, screenshotted and tested on a
// computer.
//
// Memory layout matches the panel and Adafruit-GFX bitmaps: rows top to
// bottom, 25 bytes per row, most significant bit = leftmost pixel. A set bit
// is a black pixel.
//
// Coordinates outside the canvas are clipped silently, so callers can draw
// shapes that hang off the edge without bounds checks.

#pragma once

#include <stdint.h>

namespace liminal {

enum class Color : uint8_t { kWhite = 0, kBlack = 1 };

// Ordered-dither fills, for "grey" areas on a black-and-white screen.
enum class Pattern : uint8_t {
  kSolid,     // every pixel
  kHalf,      // checkerboard, 50 %
  kQuarter,   // one pixel in four, 25 %
  kEighth,    // one pixel in eight, 12.5 %
  kHatch,     // diagonal lines
};

class Canvas {
 public:
  static constexpr int kWidth = 200;
  static constexpr int kHeight = 200;
  static constexpr int kStride = kWidth / 8;  // bytes per row
  static constexpr int kBytes = kStride * kHeight;

  // Fills the whole canvas.
  void clear(Color c);

  // Single pixels.
  void setPixel(int x, int y, Color c);
  Color pixel(int x, int y) const;

  // Axis-aligned lines and rectangles. w/h are sizes in pixels.
  void hLine(int x, int y, int w, Color c);
  void vLine(int x, int y, int h, Color c);
  void fillRect(int x, int y, int w, int h, Color c);
  void strokeRect(int x, int y, int w, int h, int thickness, Color c);

  // Rectangles with rounded corners of radius r.
  void fillRoundRect(int x, int y, int w, int h, int r, Color c);
  void strokeRoundRect(int x, int y, int w, int h, int r, int thickness, Color c);

  // Circles centred on (cx, cy).
  void fillCircle(int cx, int cy, int r, Color c);
  void strokeCircle(int cx, int cy, int r, int thickness, Color c);

  // Any-angle line, `thickness` pixels wide (square brush).
  void line(int x0, int y0, int x1, int y1, int thickness, Color c);

  // Fills a rectangle with a dither pattern. Pattern pixels get colour `c`;
  // the rest are left untouched. Patterns are anchored to the screen, not the
  // rectangle, so adjacent fills line up seamlessly.
  void fillPattern(int x, int y, int w, int h, Pattern p, Color c);

  // Draws a 1-bit bitmap whose set bits are painted with `c`.
  //   rowPadded = true:  each row starts on a new byte (icons, images)
  //   rowPadded = false: bits run on continuously (font glyphs)
  void drawBitmap(int x, int y, const uint8_t *bits, int w, int h, Color c, bool rowPadded = true);

  // Inverts every pixel inside a rectangle (used for highlights).
  void invertRect(int x, int y, int w, int h);

  // Raw access for the display driver, the simulator and tests.
  const uint8_t *data() const { return buf_; }
  uint8_t *data() { return buf_; }

 private:
  uint8_t buf_[kBytes];
};

}  // namespace liminal
