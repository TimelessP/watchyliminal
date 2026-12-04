#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow==11.3.0", "numpy==2.3.2"]
# ///
"""Compile icons and images into C++.

Run:  uv run tools/icongen/build_icons.py

Inputs
  assets/icons/*.txt    ASCII pixel art ('#' ink, '.' paper; lines starting
                        with '#' followed by a space are comments)
  assets/images/*.png   full pictures; converted to 1-bit (dark = ink,
                        transparent = paper). Pre-dither photos yourself:
                        this script only thresholds.
Outputs
  src/generated/icons.cpp, src/generated/icons.h
  docs/images/icon-sheet.png   (preview of every icon at 4x)
"""

from __future__ import annotations

import pathlib

import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parents[2]
ICON_DIR = ROOT / "assets/icons"
IMAGE_DIR = ROOT / "assets/images"
OUT_CPP = ROOT / "src/generated/icons.cpp"
OUT_H = ROOT / "src/generated/icons.h"
OUT_SHEET = ROOT / "docs/images/icon-sheet.png"


def load_txt(path: pathlib.Path) -> np.ndarray:
    rows = [ln.rstrip("\n") for ln in path.read_text().splitlines()
            if ln and not ln.startswith("# ")]
    width = max(len(r) for r in rows)
    if any(len(r) != width for r in rows):
        raise SystemExit(f"{path}: rows have different lengths")
    bad = {c for r in rows for c in r} - {"#", "."}
    if bad:
        raise SystemExit(f"{path}: unexpected characters {bad}")
    return np.array([[c == "#" for c in r] for r in rows], bool)


def load_png(path: pathlib.Path) -> np.ndarray:
    im = Image.open(path).convert("RGBA")
    a = np.asarray(im, np.float32)
    lum = a[..., :3].mean(axis=2) / 255.0
    alpha = a[..., 3] / 255.0
    return (alpha > 0.5) & (lum < 0.5)


def pack_rows(bmp: np.ndarray) -> list[int]:
    """Row-padded, MSB first (Canvas::drawBitmap with rowPadded = true)."""
    out = []
    for row in bmp:
        bits = list(row) + [False] * (-len(row) % 8)
        out += [sum(1 << (7 - i) for i in range(8) if bits[j + i]) for j in range(0, len(bits), 8)]
    return out


def ident(name: str) -> str:
    return "k" + "".join(p.capitalize() for p in name.replace("-", "_").split("_"))


def main() -> None:
    items = [(p.stem, load_txt(p), "icon") for p in sorted(ICON_DIR.glob("*.txt"))]
    items += [(p.stem, load_png(p), "image") for p in sorted(IMAGE_DIR.glob("*.png"))]

    h = ["// GENERATED FILE - DO NOT EDIT.",
         "// Produced by tools/icongen/build_icons.py from assets/icons and assets/images.",
         "#pragma once", "", '#include "gfx/canvas.h"', "", "namespace liminal {", "",
         "struct Bitmap {", "  const uint8_t *bits;  // row-padded, MSB first, set = ink",
         "  uint8_t width;", "  uint8_t height;", "};", "",
         "inline void drawBitmap(Canvas &c, const Bitmap &b, int x, int y, Color color) {",
         "  c.drawBitmap(x, y, b.bits, b.width, b.height, color, true);", "}", ""]
    cpp = ["// GENERATED FILE - DO NOT EDIT.",
           "// Produced by tools/icongen/build_icons.py from assets/icons and assets/images.",
           "", '#include "generated/icons.h"', "", "namespace liminal {", ""]
    for name, bmp, kind in items:
        data = pack_rows(bmp)
        nm = ident(name)
        cpp.append(f"// {kind} '{name}', {bmp.shape[1]}x{bmp.shape[0]}")
        cpp.append(f"static const uint8_t {nm}Bits[] = {{")
        for i in range(0, len(data), 16):
            cpp.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 16]) + ",")
        cpp.append("};")
        cpp.append(f"const Bitmap {nm} = {{{nm}Bits, {bmp.shape[1]}, {bmp.shape[0]}}};")
        cpp.append("")
        h.append(f"extern const Bitmap {nm};  // {kind}, {bmp.shape[1]}x{bmp.shape[0]}")
    h += ["", "}  // namespace liminal", ""]
    cpp += ["}  // namespace liminal", ""]
    OUT_H.write_text("\n".join(h))
    OUT_CPP.write_text("\n".join(cpp))

    # Preview sheet: icons only, 4x, on a grid.
    icons = [(n, b) for n, b, k in items if k == "icon"]
    zoom, cell = 4, 34 * 4
    sheet = Image.new("L", (cell * 6, cell * ((len(icons) + 5) // 6)), 255)
    for i, (n, b) in enumerate(icons):
        im = Image.fromarray(np.where(b, 0, 255).astype(np.uint8))
        im = im.resize((b.shape[1] * zoom, b.shape[0] * zoom), Image.NEAREST)
        sheet.paste(im, ((i % 6) * cell + 4, (i // 6) * cell + 4))
    OUT_SHEET.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(OUT_SHEET)
    print(f"wrote {OUT_CPP.relative_to(ROOT)} ({len(items)} bitmaps) and {OUT_SHEET.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
