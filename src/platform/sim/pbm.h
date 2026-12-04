// pbm.h: write a Canvas as a PBM image (the simplest 1-bit image format).
// tools/screenshots/render.py turns these into PNGs.

#pragma once

#include <stdio.h>

#include "gfx/canvas.h"

namespace liminal {

// Binary PBM ("P4"): a short text header, then rows of packed bits where a
// set bit is black. That is exactly the Canvas memory layout.
inline bool writePbm(const Canvas &c, const char *path) {
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  fprintf(f, "P4\n%d %d\n", Canvas::kWidth, Canvas::kHeight);
  const bool ok = fwrite(c.data(), 1, Canvas::kBytes, f) == static_cast<size_t>(Canvas::kBytes);
  fclose(f);
  return ok;
}

}  // namespace liminal
