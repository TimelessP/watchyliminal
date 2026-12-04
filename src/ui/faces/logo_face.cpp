// logo_face.cpp: a full-screen picture.
//
// The picture is assets/images/logo.png (200 x 200), compiled into C++ by
// tools/icongen/build_icons.py. Replace that file with your own art to make
// this face yours. It is off by default; enable it under DISPLAY > FACES.

#include "generated/icons.h"
#include "ui/faces.h"

namespace liminal {

void drawLogoFace(Canvas &c, const FaceContext &ctx) {
  drawBitmap(c, kLogo, (kScreen - kLogo.width) / 2, (kScreen - kLogo.height) / 2, ctx.theme.fg);
}

}  // namespace liminal
