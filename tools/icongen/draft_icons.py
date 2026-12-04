#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["shapely==2.1.1", "pillow==11.3.0", "numpy==2.3.2"]
# ///
"""Draft the icon set as ASCII pixel art in assets/icons/.

Run:  uv run tools/icongen/draft_icons.py [--force]

The *source of truth* for icons is the .txt pixel art in assets/icons/: each
file can be opened and touched up by hand in any text editor ('#' = ink,
'.' = paper). This script only produces first drafts from simple vector
descriptions, using the same rounded stroke style as the font. It never
overwrites an existing file unless you pass --force, so hand edits are safe.

After editing icons, run tools/icongen/build_icons.py to regenerate C++.
"""

from __future__ import annotations

import math
import pathlib
import sys

import numpy as np
from PIL import Image, ImageDraw
from shapely.affinity import rotate
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "assets/icons"
SS = 8


def stroke(points, w):
    return LineString(points).buffer(w / 2, cap_style="round", join_style="round")


def ring(cx, cy, r, w):
    return Point(cx, cy).buffer(r + w / 2).difference(Point(cx, cy).buffer(r - w / 2))


def disc(cx, cy, r):
    return Point(cx, cy).buffer(r)


def raster(shape, size):
    img = Image.new("L", (size * SS, size * SS), 0)
    d = ImageDraw.Draw(img)
    polys = shape.geoms if isinstance(shape, MultiPolygon) else [shape]
    for p in polys:
        if p.is_empty or not isinstance(p, Polygon):
            continue
        d.polygon([(x * SS, y * SS) for x, y in p.exterior.coords], fill=255)
        for h in p.interiors:
            d.polygon([(x * SS, y * SS) for x, y in h.coords], fill=0)
    a = np.asarray(img, np.float32).reshape(size, SS, size, SS).mean(axis=(1, 3))
    return a >= 127.5


# ---- building blocks for weather (24 x 24) --------------------------------

def cloud(dx=0.0, dy=0.0, s=1.0, w=2.0, hollow=True):
    """A cloud outline: three bumps on a flat base."""
    parts = [disc(8 * s + dx, 14 * s + dy, 4.5 * s), disc(13.5 * s + dx, 10.5 * s + dy, 6 * s),
             disc(18.5 * s + dx, 14.5 * s + dy, 4 * s),
             box(8 * s + dx, 13 * s + dy, 18.5 * s + dx, 18.5 * s + dy)]
    outer = unary_union(parts)
    return outer.difference(outer.buffer(-w)) if hollow else outer


def sun(cx, cy, r, rays=8, ray_len=3.0, w=2.0, gap=2.0):
    shapes = [disc(cx, cy, r)]
    for k in range(rays):
        a = 2 * math.pi * k / rays
        r0, r1 = r + gap, r + gap + ray_len
        shapes.append(stroke([(cx + r0 * math.cos(a), cy + r0 * math.sin(a)),
                              (cx + r1 * math.cos(a), cy + r1 * math.sin(a))], w))
    return unary_union(shapes)


def crescent(cx, cy, r, offset):
    return disc(cx, cy, r).difference(disc(cx + offset, cy - offset * 0.6, r * 0.85))


def drops(points, w=2.0, slant=(-1.5, 3.5)):
    return unary_union([stroke([(x, y), (x + slant[0], y + slant[1])], w) for x, y in points])


ICONS = {}

def icon(name, size):
    def deco(fn):
        ICONS[name] = (size, fn)
        return fn
    return deco


@icon("sky_clear", 24)
def _():
    return sun(12, 12, 4.5, ray_len=3.2)


@icon("sky_clear_night", 24)
def _():
    return crescent(12, 12, 8.5, 5.5)


@icon("sky_partly_cloudy", 24)
def _():
    # A small sun peeking over the cloud's upper left: only the rays that
    # clear the cloud survive, which keeps the icon from looking busy.
    c_fill = cloud(dx=2.0, dy=3.0, s=0.86, hollow=False)
    s = sun(8.0, 8.5, 3.4, rays=8, ray_len=2.0, gap=1.6)
    return unary_union([s.difference(c_fill.buffer(1.6)), cloud(dx=2.0, dy=3.0, s=0.86)])


@icon("sky_cloudy", 24)
def _():
    return cloud(dx=-1, dy=1)


@icon("sky_fog", 24)
def _():
    return unary_union([stroke([(3, y), (21, y)], 2) for y in (7, 12, 17)] +
                       [stroke([(7, 22), (17, 22)], 2)]).intersection(box(0, 0, 24, 24))


@icon("sky_drizzle", 24)
def _():
    return unary_union([cloud(dy=-3), drops([(8, 19.5), (13, 19.5), (18, 19.5)], slant=(-0.7, 1.4))])


@icon("sky_rain", 24)
def _():
    return unary_union([cloud(dy=-3), drops([(9, 18), (13.5, 18), (18, 18)])])


@icon("sky_snow", 24)
def _():
    flakes = [disc(x, y, 1.4) for x, y in ((8, 19), (13, 21.5), (18, 19))]
    return unary_union([cloud(dy=-3)] + flakes)


@icon("sky_thunder", 24)
def _():
    bolt = Polygon([(14.5, 11.5), (8.5, 18.5), (12.0, 18.5), (10.0, 24.0), (17.0, 15.5), (13.2, 15.5), (15.8, 11.5)])
    c = cloud(dy=-3)
    return unary_union([c.difference(bolt.buffer(1.4)), bolt]).intersection(box(0, 0, 24, 24))


# ---- small UI icons (14 x 14) ---------------------------------------------

@icon("steps", 14)
def _():
    # Two footprints in stride: a long sole and a separate round heel each.
    from shapely.affinity import scale
    def foot(cx, cy, tilt):
        sole = scale(Point(cx, cy).buffer(1.0), 1.9, 2.6)
        heel = Point(cx + 0.3, cy + 4.3).buffer(1.6)
        return rotate(unary_union([sole, heel]), tilt, origin=(cx, cy + 2))
    return unary_union([foot(4.0, 3.6, -8), foot(10.0, 6.4, 8)]).intersection(box(0, 0, 14, 14))


@icon("sunrise", 14)
def _():
    half = disc(7, 10, 3.6).intersection(box(0, 0, 14, 10))
    rays = [stroke([(7 + 6 * math.cos(a), 10 - 6 * math.sin(a)), (7 + 7.4 * math.cos(a), 10 - 7.4 * math.sin(a))], 1.6)
            for a in (math.radians(d) for d in (20, 90, 160))]
    base = stroke([(1, 12.5), (13, 12.5)], 1.6)
    up = stroke([(7, 3.2), (7, 0.8)], 1.6)
    return unary_union([half, base] + rays[::2] + [up]).intersection(box(0, 0, 14, 14))


@icon("sunset", 14)
def _():
    half = disc(7, 10, 3.6).intersection(box(0, 0, 14, 10))
    rays = [stroke([(7 + 6 * math.cos(a), 10 - 6 * math.sin(a)), (7 + 7.4 * math.cos(a), 10 - 7.4 * math.sin(a))], 1.6)
            for a in (math.radians(d) for d in (20, 160))]
    base = stroke([(1, 12.5), (13, 12.5)], 1.6)
    return unary_union([half, base] + rays).intersection(box(0, 0, 14, 14))


@icon("moon_small", 14)
def _():
    return crescent(7, 7, 5.6, 3.6)


@icon("wifi", 14)
def _():
    arcs = []
    for r in (4.0, 8.0):
        a = Point(7, 12).buffer(r + 0.9).difference(Point(7, 12).buffer(r - 0.9))
        wedge = Polygon([(7, 12), (7 - 20, 12 - 20), (7 + 20, 12 - 20)])
        arcs.append(a.intersection(wedge))
    return unary_union(arcs + [disc(7, 11.6, 1.6)])


@icon("bell", 14)
def _():
    body = unary_union([disc(7, 6, 4.2), box(2.8, 6, 11.2, 10.5)])
    lip = stroke([(1.5, 10.8), (12.5, 10.8)], 1.6)
    return unary_union([body.difference(body.buffer(-1.6)), lip, disc(7, 12.6, 1.3), disc(7, 1.4, 0.9)])


@icon("sync", 14)
def _():
    arc_top = ring(7, 7, 4.8, 1.6).intersection(box(0, 0, 14, 6.2))
    arc_bot = ring(7, 7, 4.8, 1.6).intersection(box(0, 7.8, 14, 14))
    head1 = Polygon([(10.0, 6.8), (14.0, 6.8), (12.0, 3.6)]).buffer(0.2)
    head2 = Polygon([(0.0, 7.2), (4.0, 7.2), (2.0, 10.4)]).buffer(0.2)
    return unary_union([arc_top, arc_bot, head1, head2])


def main() -> None:
    force = "--force" in sys.argv
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (size, fn) in ICONS.items():
        path = OUT / f"{name}.txt"
        if path.exists() and not force:
            print(f"keep  {path.relative_to(ROOT)} (exists; --force to redraw)")
            continue
        bmp = raster(fn(), size)
        rows = ["".join("#" if v else "." for v in row) for row in bmp]
        path.write_text(f"# {name}: {size}x{size}. '#' = ink, '.' = paper. Edit freely.\n" + "\n".join(rows) + "\n")
        print(f"draft {path.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
