// font.h: bitmap fonts and text drawing.
//
// The fonts themselves (Liminal Rounded, in four sizes) are generated from
// skeleton drawings by tools/fontgen/build_fonts.py into
// src/generated/fonts.cpp. The layout is deliberately the same idea as
// Adafruit-GFX's GFXfont: one packed bitmap per glyph plus metrics.
//
//         xOffset
//        |<->|          advance
//  pen ->+   +-------+ <- yOffset (negative: above the baseline)
//        |   | glyph |
//        |   |bitmap |
//  ------+---+-------+------ baseline
//        |<------------->|

#pragma once

#include <stdint.h>

#include "canvas.h"

namespace liminal {

struct Glyph {
  uint32_t bitmapOffset;  // index of the glyph's first byte in Font::bitmap
  uint8_t width;          // bitmap size in pixels (0 for a space)
  uint8_t height;
  int8_t xOffset;         // pen position -> bitmap's left edge
  int8_t yOffset;         // baseline -> bitmap's top edge (negative = up)
  uint8_t advance;        // pen movement after this glyph
};

struct Font {
  const uint8_t *bitmap;
  const Glyph *glyphs;    // glyphs for codes first..last, in order
  uint8_t first;
  uint8_t last;
  uint8_t capHeight;      // height of capitals and digits
  uint8_t lineHeight;     // suggested baseline-to-baseline distance
  uint8_t stroke;         // stroke thickness, handy for matching rules/icons
};

// The Liminal Rounded family (src/generated/fonts.cpp).
extern const Font kFontHero;    // 66 px digits only: the time
extern const Font kFontLarge;   // 30 px
extern const Font kFontMedium;  // 16 px
extern const Font kFontCompact; // 13 px, narrow: dense numbers
extern const Font kFontSmall;   // 10 px

enum class Align : uint8_t { kLeft, kCenter, kRight };

// Width in pixels of `text` from the first glyph's ink to the last glyph's
// ink: what you need for centring or right-aligning. UTF-8 is accepted; "°"
// is the only non-ASCII character the fonts contain, and lowercase letters
// are drawn as capitals.
int textWidth(const Font &font, const char *text);

// Draws text with its baseline at y. `x` is the left edge, centre or right
// edge depending on `align`. Returns the x just after the drawn text.
int drawText(Canvas &canvas, const Font &font, int x, int y, const char *text, Color color,
             Align align = Align::kLeft);

// Like drawText, but if the text is wider than `maxWidth` it is shortened
// and ends in "..".
int drawTextFit(Canvas &canvas, const Font &font, int x, int y, const char *text, Color color,
                int maxWidth, Align align = Align::kLeft);

}  // namespace liminal
