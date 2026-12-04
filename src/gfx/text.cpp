// text.cpp: measuring and drawing strings in the Liminal fonts.

#include <string.h>

#include "font.h"

namespace liminal {
namespace {

constexpr uint8_t kDegreeCode = 127;  // where the generator stores '°'

// Decodes the next character of a UTF-8 string into a font code, advancing
// `p`. Lowercase maps to uppercase; unknown characters become '?'.
uint8_t nextCode(const char *&p) {
  const uint8_t c = static_cast<uint8_t>(*p++);
  if (c < 0x80) return (c >= 'a' && c <= 'z') ? static_cast<uint8_t>(c - 32) : c;
  if (c == 0xC2 && static_cast<uint8_t>(*p) == 0xB0) {  // U+00B0 DEGREE SIGN
    ++p;
    return kDegreeCode;
  }
  // Skip the continuation bytes of any other multi-byte sequence.
  while ((static_cast<uint8_t>(*p) & 0xC0) == 0x80) ++p;
  return '?';
}

const Glyph *glyphFor(const Font &font, uint8_t code) {
  if (code < font.first || code > font.last) return nullptr;
  const Glyph *g = &font.glyphs[code - font.first];
  // Missing glyphs are stored as all-zero rows.
  return (g->advance == 0) ? nullptr : g;
}

}  // namespace

int textWidth(const Font &font, const char *text) {
  int pen = 0, inkRight = 0;
  for (const char *p = text; *p;) {
    const Glyph *g = glyphFor(font, nextCode(p));
    if (!g) continue;
    if (g->width) inkRight = pen + g->xOffset + g->width;
    pen += g->advance;
  }
  // A trailing space still counts as width (it is there on purpose).
  return inkRight > 0 ? inkRight : pen;
}

int drawText(Canvas &canvas, const Font &font, int x, int y, const char *text, Color color, Align align) {
  if (align == Align::kCenter) x -= textWidth(font, text) / 2;
  else if (align == Align::kRight) x -= textWidth(font, text);
  for (const char *p = text; *p;) {
    const Glyph *g = glyphFor(font, nextCode(p));
    if (!g) continue;
    if (g->width) {
      canvas.drawBitmap(x + g->xOffset, y + g->yOffset, font.bitmap + g->bitmapOffset, g->width, g->height,
                        color, /*rowPadded=*/false);
    }
    x += g->advance;
  }
  return x;
}

int drawTextFit(Canvas &canvas, const Font &font, int x, int y, const char *text, Color color, int maxWidth,
                Align align) {
  if (textWidth(font, text) <= maxWidth) return drawText(canvas, font, x, y, text, color, align);
  char buf[48];
  size_t n = strlen(text);
  if (n > sizeof buf - 3) n = sizeof buf - 3;
  // Drop characters from the end until "text.." fits.
  while (n > 0) {
    memcpy(buf, text, n);
    buf[n] = '.';
    buf[n + 1] = '.';
    buf[n + 2] = '\0';
    if (textWidth(font, buf) <= maxWidth) break;
    --n;
  }
  return drawText(canvas, font, x, y, buf, color, align);
}

}  // namespace liminal
