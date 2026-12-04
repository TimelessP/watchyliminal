// GENERATED FILE - DO NOT EDIT.
// Produced by tools/icongen/build_icons.py from assets/icons and assets/images.
#pragma once

#include "gfx/canvas.h"

namespace liminal {

struct Bitmap {
  const uint8_t *bits;  // row-padded, MSB first, set = ink
  uint8_t width;
  uint8_t height;
};

inline void drawBitmap(Canvas &c, const Bitmap &b, int x, int y, Color color) {
  c.drawBitmap(x, y, b.bits, b.width, b.height, color, true);
}

extern const Bitmap kBell;  // icon, 14x14
extern const Bitmap kMoonSmall;  // icon, 14x14
extern const Bitmap kSkyClear;  // icon, 24x24
extern const Bitmap kSkyClearNight;  // icon, 24x24
extern const Bitmap kSkyCloudy;  // icon, 24x24
extern const Bitmap kSkyDrizzle;  // icon, 24x24
extern const Bitmap kSkyFog;  // icon, 24x24
extern const Bitmap kSkyPartlyCloudy;  // icon, 24x24
extern const Bitmap kSkyRain;  // icon, 24x24
extern const Bitmap kSkySnow;  // icon, 24x24
extern const Bitmap kSkyThunder;  // icon, 24x24
extern const Bitmap kSteps;  // icon, 14x14
extern const Bitmap kSunrise;  // icon, 14x14
extern const Bitmap kSunset;  // icon, 14x14
extern const Bitmap kSync;  // icon, 14x14
extern const Bitmap kWifi;  // icon, 14x14
extern const Bitmap kLogo;  // image, 200x200

}  // namespace liminal
