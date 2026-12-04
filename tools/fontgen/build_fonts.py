#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["shapely==2.1.1", "pillow==11.3.0", "numpy==2.3.2"]
# ///
"""Build the Liminal Rounded pixel fonts from their skeletons.

Run:  uv run tools/fontgen/build_fonts.py

Input:   assets/fonts/liminal.glyphs   (the design; see its header)
Output:  src/generated/fonts.cpp       (bitmaps + metrics for src/gfx/font.h)
         docs/images/font-specimen.png (what it looks like, 3x zoom)

How a glyph becomes pixels
--------------------------
1. Each skeleton point is mapped into the glyph box and *snapped* so that the
   stroke's edges land exactly on pixel boundaries (for odd stroke widths the
   centreline sits on a half pixel). This is what keeps straight stems crisp.
2. Corners are rounded by replacing each corner of the centreline with a
   circular arc (a "fillet") of the size's corner radius. Stroking a filleted
   line gives an outer radius of (radius + stroke/2) and an inner one of
   (radius - stroke/2): the rounded-rectangle look.
3. Strokes are widened with square caps, merged, and clipped to the glyph
   box (so diagonals end flush), using shapely.
4. The outline is rasterised at 8x and averaged down; a pixel is inked when at
   least half of it is covered.
"""

from __future__ import annotations

import dataclasses
import math
import pathlib
import re

import numpy as np
from PIL import Image, ImageDraw
from shapely import box as shp_box
from shapely.geometry import LinearRing, LineString, MultiPolygon, Polygon
from shapely.ops import unary_union

ROOT = pathlib.Path(__file__).resolve().parents[2]
GLYPHS_FILE = ROOT / "assets/fonts/liminal.glyphs"
OUT_CPP = ROOT / "src/generated/fonts.cpp"
OUT_SPECIMEN = ROOT / "docs/images/font-specimen.png"

SUPERSAMPLE = 8
DEGREE_CODE = 127  # '°' is stored in the DEL slot; see src/gfx/text.cpp

ALL_CHARS = "".join(chr(c) for c in range(32, 127)) + "°"
DIGITS = "0123456789: -.+"


@dataclasses.dataclass
class FontSpec:
    """One pixel size of the family."""
    cpp_name: str     # C++ identifier: kFont<cpp_name>
    cap: int          # cap height in pixels (top of 'H' to baseline)
    stroke: int       # stroke thickness in pixels
    radius: float     # centreline corner radius in pixels
    tracking: int     # extra pixels between glyphs
    charset: str
    width_scale: float = 1.0  # stretch every glyph horizontally
    line_gap: int = 0         # extra leading beyond the default


SPECS = [
    # The time. Wide and heavy, readable at a glance in poor light.
    FontSpec("Hero", cap=66, stroke=11, radius=11.0, tracking=5, charset=DIGITS, width_scale=0.96),
    # Big secondary numbers (date, temperature) and screen titles.
    FontSpec("Large", cap=30, stroke=5, radius=4.5, tracking=3, charset=ALL_CHARS),
    # Body text: menu items, values, labels.
    FontSpec("Medium", cap=16, stroke=3, radius=2.5, tracking=2, charset=ALL_CHARS),
    # Dense numbers (the calendar grid): narrow, so "22 23" stays readable.
    FontSpec("Compact", cap=13, stroke=2, radius=2.0, tracking=1, charset=ALL_CHARS, width_scale=0.86),
    # Captions and units.
    FontSpec("Small", cap=10, stroke=2, radius=1.6, tracking=2, charset=ALL_CHARS),
]


# --------------------------------------------------------------------------
# Parsing the .glyphs file

@dataclasses.dataclass
class Stroke:
    points: list[tuple[float, float]]
    sharp: list[bool]
    closed: bool


@dataclasses.dataclass
class GlyphDef:
    char: str
    width: float
    strokes: list[Stroke] = dataclasses.field(default_factory=list)
    dots: list[tuple[float, float]] = dataclasses.field(default_factory=list)


def parse_glyphs(text: str) -> dict:
    glyphs: dict = {}
    current: GlyphDef | None = None
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.split("#", 1)[0].strip() if not raw.lstrip().startswith("[#]") else raw.strip()
        if not line:
            continue
        m = re.fullmatch(r"\[(.+?)\]\s+w=([\d.]+)(?:\s+when=([\w,]+))?", line)
        if m:
            name = m.group(1)
            ch = {"space": " "}.get(name, name)
            if len(ch) != 1:
                raise SyntaxError(f"line {lineno}: glyph name must be one character: {name!r}")
            current = GlyphDef(ch, float(m.group(2)))
            # A "when=" variant replaces the default glyph in the named sizes.
            key = ch if not m.group(3) else (ch, frozenset(m.group(3).lower().split(",")))
            glyphs[key] = current
            continue
        if current is None:
            raise SyntaxError(f"line {lineno}: stroke before any [glyph]")
        words = line.split()
        if words[0] == "dot":
            x, y = map(float, words[1].split(","))
            current.dots.append((x, y))
        elif words[0] == "ring":
            x0, y0 = map(float, words[1].split(","))
            x1, y1 = map(float, words[2].split(","))
            current.strokes.append(Stroke([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], [False] * 4, True))
        else:
            closed = words[-1] == "close"
            if closed:
                words = words[:-1]
            pts, sharp = [], []
            for w in words:
                sharp.append(w.endswith("!"))
                x, y = map(float, w.rstrip("!").split(","))
                pts.append((x, y))
            current.strokes.append(Stroke(pts, sharp, closed))
    return glyphs


# --------------------------------------------------------------------------
# Geometry

def fillet(points, sharp, closed, radius, steps_per_quarter=10):
    """Replace each non-sharp corner of a polyline with a circular arc."""
    n = len(points)
    out = []
    for i in range(n):
        p = np.array(points[i], dtype=float)
        is_end = not closed and (i == 0 or i == n - 1)
        if is_end or sharp[i] or radius <= 0:
            out.append(tuple(p))
            continue
        prev = np.array(points[(i - 1) % n], dtype=float)
        nxt = np.array(points[(i + 1) % n], dtype=float)
        a, b = p - prev, nxt - p
        la, lb = np.linalg.norm(a), np.linalg.norm(b)
        if la < 1e-9 or lb < 1e-9:
            out.append(tuple(p))
            continue
        u1, u2 = a / la, b / lb
        cos_turn = float(np.clip(np.dot(u1, u2), -1, 1))
        turn = math.acos(cos_turn)  # how far the direction turns
        if turn < 1e-3:
            out.append(tuple(p))
            continue
        # Tangent distance for this radius, limited so neighbouring fillets
        # never overlap (each may use half of a shared segment).
        d = radius * math.tan(turn / 2)
        d = min(d, la / 2, lb / 2)
        r = d / math.tan(turn / 2)
        t1, t2 = p - u1 * d, p + u2 * d
        cross = u1[0] * u2[1] - u1[1] * u2[0]
        normal = np.array([-u1[1], u1[0]]) * (1 if cross > 0 else -1)
        c = t1 + normal * r
        a1 = math.atan2(*(t1 - c)[::-1])
        a2 = math.atan2(*(t2 - c)[::-1])
        da = (a2 - a1 + math.pi) % (2 * math.pi) - math.pi
        steps = max(3, int(abs(da) / (math.pi / 2) * steps_per_quarter))
        for k in range(steps + 1):
            ang = a1 + da * k / steps
            out.append((c[0] + r * math.cos(ang), c[1] + r * math.sin(ang)))
    return out


def snap(v: float, stroke: int) -> float:
    """Place a centreline coordinate so the stroke edges hit pixel edges."""
    return round(v - stroke / 2) + stroke / 2


def glyph_geometry(g: GlyphDef, spec: FontSpec):
    """Shapely geometry of a glyph in pixel units, plus its box width."""
    t, cap = spec.stroke, spec.cap
    width = max(t, round(g.width * cap * spec.width_scale))

    def to_px(x, y):
        return (snap(t / 2 + x * (width - t), t), snap(t / 2 + y * (cap - t), t))

    parts = []
    for s in g.strokes:
        pts = [to_px(x, y) for x, y in s.points]
        if len(pts) == 1:
            pts = pts * 2
        line = fillet(pts, s.sharp, s.closed, spec.radius)
        geom = LinearRing(line) if s.closed else LineString(line)
        parts.append(geom.buffer(t / 2, cap_style="square", join_style="mitre", mitre_limit=1.5))
    for x, y in g.dots:
        cx, cy = to_px(x, y)
        side = t * 1.15
        rr = min(spec.radius, side / 2) * 0.5
        sq = shp_box(cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2)
        parts.append(sq.buffer(-rr).buffer(rr) if rr > 0.3 else sq)
    if not parts:
        return None, width
    shape = unary_union(parts)
    shape = shape.intersection(shp_box(0, 0, width, cap * 1.25))  # flush edges; comma may dip
    return shape, width


def rasterise(shape, width: int, height: int) -> np.ndarray:
    """Coverage-thresholded 1-bit bitmap, shape (height, width), True = ink."""
    S = SUPERSAMPLE
    img = Image.new("L", (width * S, height * S), 0)
    draw = ImageDraw.Draw(img)
    polys = shape.geoms if isinstance(shape, MultiPolygon) else [shape]
    for poly in polys:
        if not isinstance(poly, Polygon) or poly.is_empty:
            continue
        draw.polygon([(x * S, y * S) for x, y in poly.exterior.coords], fill=255)
        for hole in poly.interiors:
            draw.polygon([(x * S, y * S) for x, y in hole.coords], fill=0)
    a = np.asarray(img, dtype=np.float32).reshape(height, S, width, S).mean(axis=(1, 3))
    return a >= 127.5


# --------------------------------------------------------------------------
# Output

@dataclasses.dataclass
class RenderedGlyph:
    code: int
    bitmap: np.ndarray  # cropped, True = ink
    x_offset: int       # from pen position to bitmap's left edge
    y_offset: int       # from baseline to bitmap's top edge (negative = up)
    advance: int


def render_font(spec: FontSpec, defs: dict[str, GlyphDef]) -> list[RenderedGlyph]:
    out = []
    for ch in spec.charset:
        code = DEGREE_CODE if ch == "°" else ord(ch)
        g = next((v for k, v in defs.items()
                  if isinstance(k, tuple) and k[0] == ch and spec.cpp_name.lower() in k[1]), defs.get(ch))
        if g is None:
            continue
        shape, width = glyph_geometry(g, spec)
        advance = width + spec.tracking
        if shape is None or shape.is_empty:
            out.append(RenderedGlyph(code, np.zeros((0, 0), bool), 0, 0, advance))
            continue
        full_h = int(math.ceil(spec.cap * 1.25))
        bmp = rasterise(shape, width, full_h)
        rows, cols = np.where(bmp)
        y0, y1, x0, x1 = rows.min(), rows.max() + 1, cols.min(), cols.max() + 1
        out.append(RenderedGlyph(code, bmp[y0:y1, x0:x1], int(x0), int(y0) - spec.cap, advance))
    return out


def pack_bits(bmp: np.ndarray) -> list[int]:
    """Row-major, MSB first, continuous (no per-row padding): GFXfont style."""
    bits = bmp.flatten().tolist()
    bits += [False] * (-len(bits) % 8)
    return [sum(1 << (7 - i) for i in range(8) if bits[j + i]) for j in range(0, len(bits), 8)]


def emit_cpp(fonts: list[tuple[FontSpec, list[RenderedGlyph]]]) -> str:
    lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        "// Produced by tools/fontgen/build_fonts.py from assets/fonts/liminal.glyphs.",
        "// Liminal Rounded, a pixel font family designed for this watch.",
        "",
        '#include "gfx/font.h"',
        "",
        "namespace liminal {",
        "",
    ]
    for spec, glyphs in fonts:
        first = min(g.code for g in glyphs)
        last = max(g.code for g in glyphs)
        by_code = {g.code: g for g in glyphs}
        data: list[int] = []
        rows = []
        for code in range(first, last + 1):
            g = by_code.get(code)
            if g is None:
                rows.append("    {0, 0, 0, 0, 0, 0},  // (missing)")
                continue
            off = len(data)
            h, w = g.bitmap.shape if g.bitmap.size else (0, 0)
            data += pack_bits(g.bitmap) if g.bitmap.size else []
            label = "°" if code == DEGREE_CODE else chr(code)
            label = {"\\": "backslash"}.get(label, label)
            rows.append(f"    {{{off}, {w}, {h}, {g.x_offset}, {g.y_offset}, {g.advance}}},  // '{label}'")
        name = spec.cpp_name
        lines.append(f"// {name}: cap height {spec.cap} px, stroke {spec.stroke} px.")
        lines.append(f"static const uint8_t k{name}Bitmap[] = {{")
        for i in range(0, len(data), 16):
            lines.append("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 16]) + ",")
        lines.append("};")
        lines.append(f"static const Glyph k{name}Glyphs[] = {{")
        lines += rows
        lines.append("};")
        line_height = round(spec.cap * 1.45) + spec.line_gap
        lines.append(f"const Font kFont{name} = {{k{name}Bitmap, k{name}Glyphs, {first}, {last}, "
                     f"{spec.cap}, {line_height}, {spec.stroke}}};")
        lines.append("")
    lines += ["}  // namespace liminal", ""]
    return "\n".join(lines)


def specimen(fonts: list[tuple[FontSpec, list[RenderedGlyph]]]) -> Image.Image:
    """A proof sheet: every glyph of every size at 3x."""
    zoom, margin = 3, 12
    samples = {
        "Hero": ["12:34", "07:59", "-.+%°"],
        "Large": ["FRI 04 DEC", "11° 7,520", "0O 1I 5S 2Z 8B"],
        "Medium": ["SET TIME ZONE", "LONDON  GMT+00:00", "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ",
                   "0123456789 !?&#%*", "(.,:;-+=/'\"<>_|)°"],
        "Compact": ["1 2 3 4 5 6 7 8 9 10 11 12 13 14", "21 22 23 24 25 26 27 28 29 30 31"],
        "Small": ["SUNRISE 07:47  SUNSET 15:54", "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
                  "0123456789 .,:;-+=/!?%°() <>#*&"],
    }
    blocks = []
    for spec, glyphs in fonts:
        by_code = {g.code: g for g in glyphs}
        lh = round(spec.cap * 1.45)
        lines = samples[spec.cpp_name]
        width = max(sum(by_code.get(DEGREE_CODE if c == "°" else ord(c.upper()), by_code[32]).advance
                        for c in ln) for ln in lines)
        canvas = np.zeros((lh * len(lines) + 4, width + 4), bool)
        for li, text in enumerate(lines):
            x, base = 2, 2 + li * lh + spec.cap
            for c in text:
                g = by_code.get(DEGREE_CODE if c == "°" else ord(c.upper()))
                if g is None:
                    continue
                if g.bitmap.size:
                    h, w = g.bitmap.shape
                    y0, x0 = base + g.y_offset, x + g.x_offset
                    canvas[y0:y0 + h, x0:x0 + w] |= g.bitmap
                x += g.advance
        blocks.append((spec, canvas))
    W = max(c.shape[1] for _, c in blocks) * zoom + 2 * margin
    H = sum(c.shape[0] * zoom + 40 for _, c in blocks) + margin
    sheet = Image.new("L", (W, H), 255)
    draw = ImageDraw.Draw(sheet)
    y = margin
    for spec, c in blocks:
        draw.text((margin, y), f"{spec.cpp_name}  cap {spec.cap}px  stroke {spec.stroke}px", fill=90)
        y += 16
        img = Image.fromarray(np.where(c, 0, 255).astype(np.uint8)).resize(
            (c.shape[1] * zoom, c.shape[0] * zoom), Image.NEAREST)
        sheet.paste(img, (margin, y))
        y += c.shape[0] * zoom + 24
    return sheet


def main() -> None:
    defs = parse_glyphs(GLYPHS_FILE.read_text(encoding="utf-8"))
    fonts = [(spec, render_font(spec, defs)) for spec in SPECS]
    OUT_CPP.parent.mkdir(parents=True, exist_ok=True)
    OUT_CPP.write_text(emit_cpp(fonts))
    OUT_SPECIMEN.parent.mkdir(parents=True, exist_ok=True)
    specimen(fonts).save(OUT_SPECIMEN)
    total = sum(sum(len(pack_bits(g.bitmap)) for g in gl if g.bitmap.size) for _, gl in fonts)
    print(f"wrote {OUT_CPP.relative_to(ROOT)} ({len(fonts)} sizes, {total} bitmap bytes)")
    print(f"wrote {OUT_SPECIMEN.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
