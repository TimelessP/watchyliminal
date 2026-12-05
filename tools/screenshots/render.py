#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["pillow==11.3.0"]
# ///
"""Render the watch's screens on your computer.

Run:  uv run tools/screenshots/render.py            (gallery of every face)
      uv run tools/screenshots/render.py --tour     (also: the scripted tour)

Builds the host simulator (`pio run -e sim`), runs it, and turns its 1-bit
PBM frames into PNGs that look like the real e-paper: a warm off-white paper
tone and soft black ink, shown at 2x.

Outputs go to build/screens/ (scratch), and the curated README images are
copied to docs/screenshots/.
"""

from __future__ import annotations

import argparse
import pathlib
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/screens"
PAPER = (234, 231, 222)
INK = (28, 28, 30)
ZOOM = 2

# Frames worth showing in the README, in order.
README_FRAMES = [
    "time-london-winter-evening-light",
    "time-london-winter-evening-dark",
    "calendar-london-winter-evening-light",
    "sky-london-winter-evening-light",
    "activity-london-winter-evening-light",
    "world-london-winter-evening-dark",
    "logo-london-winter-evening-light",
]


def pio() -> str:
    for cand in (shutil.which("pio"), str(pathlib.Path.home() / ".local/bin/pio"),
                 str(pathlib.Path.home() / ".platformio/penv/bin/pio")):
        if cand and pathlib.Path(cand).exists():
            return cand
    sys.exit("PlatformIO's `pio` command was not found; see README > Building.")


def to_png(pbm: pathlib.Path, png: pathlib.Path) -> Image.Image:
    im = Image.open(pbm).convert("L")
    rgb = Image.new("RGB", im.size, PAPER)
    rgb.paste(Image.new("RGB", im.size, INK), mask=Image.eval(im, lambda v: 255 - v))
    rgb = rgb.resize((im.width * ZOOM, im.height * ZOOM), Image.NEAREST)
    rgb.save(png)
    return rgb


def run_script(program: pathlib.Path, outdir: pathlib.Path, keys: str) -> pathlib.Path | None:
    """Run a key script; return the last frame drawn before the watch timed out."""
    outdir.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(program), "script", str(outdir), keys], check=True, stdout=subprocess.DEVNULL)
    frames = [p for p in sorted(outdir.glob("*.pbm")) if "timeout" not in p.stem]
    return frames[-1] if frames else None


def hero_strip(images: list[Image.Image], path: pathlib.Path) -> None:
    """Faces side by side with a little air between them."""
    if not images:
        return
    w, h = images[0].size
    gap = 24
    strip = Image.new("RGB", (len(images) * (w + gap) - gap, h), (255, 255, 255))
    for i, im in enumerate(images):
        strip.paste(im, (i * (w + gap), 0))
    strip.save(path)


def contact_sheet(images: list[tuple[str, Image.Image]], path: pathlib.Path, cols: int = 4) -> None:
    w, h = images[0][1].size
    pad, label = 16, 18
    rows = (len(images) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + pad) + pad, rows * (h + pad + label) + pad), (250, 250, 250))
    d = ImageDraw.Draw(sheet)
    for i, (name, im) in enumerate(images):
        x, y = pad + (i % cols) * (w + pad), pad + (i // cols) * (h + pad + label)
        d.text((x, y), name, fill=(80, 80, 80))
        sheet.paste(im, (x, y + label))
    sheet.save(path)


# Screens reached by pressing buttons, for the README: name -> keys pressed
# after boot (see src/platform/sim/script.cpp). The last frame before the
# watch times out is kept.
README_MENUS = {
    "menu-settings": "MD",
    "menu-time-zone": "MM",
    "menu-set-time": "MDM",
    "menu-display": "MDDDDDM",
}

# The strip at the top of the README.
HERO_FRAMES = [
    "time-london-winter-evening-light",
    "calendar-london-winter-evening-light",
    "sky-london-winter-evening-dark",
    "world-london-winter-evening-light",
]

# A walk through everything: each face, then every menu and editor.
DEFAULT_TOUR = "DDDDD UUUUU B MDMDBB DD MBMB DDDMB DDDDMDMBB DDDDDMB DDDDDDMDDDMB DDDDDDDDDMB B . w"


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument(
        "--tour",
        nargs="?",
        const=DEFAULT_TOUR,
        metavar="KEYS",
        help="also run a scripted button tour (keys as in src/platform/sim/script.cpp)",
    )
    ap.add_argument("--no-build", action="store_true", help="reuse the last simulator build")
    args = ap.parse_args()

    if not args.no_build:
        subprocess.run([pio(), "run", "-e", "sim", "-s"], cwd=ROOT, check=True)
    program = ROOT / ".pio/build/sim/program"
    shutil.rmtree(BUILD, ignore_errors=True)
    (BUILD / "gallery").mkdir(parents=True)
    subprocess.run([str(program), "gallery", str(BUILD / "gallery")], check=True)

    images = []
    for pbm in sorted((BUILD / "gallery").glob("*.pbm")):
        images.append((pbm.stem, to_png(pbm, pbm.with_suffix(".png"))))
    by_name = dict(images)
    # One contact sheet per scenario: every face, light row then dark row.
    scenarios = sorted({n.split("-", 1)[1].rsplit("-", 1)[0] for n, _ in images})
    for sc in scenarios:
        frames = [(n, im) for n, im in images if n.split("-", 1)[1].rsplit("-", 1)[0] == sc]
        frames.sort(key=lambda p: (p[0].endswith("dark"), p[0]))
        contact_sheet(frames, BUILD / f"sheet-{sc}.png", cols=6)

    if args.tour:
        tour = BUILD / "tour"
        tour.mkdir()
        subprocess.run([str(program), "script", str(tour), args.tour], check=True)
        frames = [(p.stem, to_png(p, p.with_suffix(".png"))) for p in sorted(tour.glob("*.pbm"))]
        if frames:
            contact_sheet(frames, BUILD / "sheet-tour.png", cols=6)

    out = ROOT / "docs/screenshots"
    out.mkdir(parents=True, exist_ok=True)
    for name in README_FRAMES:
        if name in by_name:
            by_name[name].save(out / f"{name}.png")
    for name, keys in README_MENUS.items():
        frame = run_script(program, BUILD / "menus" / name, keys)
        if frame:
            to_png(frame, out / f"{name}.png")
    hero_strip([by_name[n] for n in HERO_FRAMES if n in by_name], out / "hero.png")
    print(f"rendered {len(images)} frames into {BUILD.relative_to(ROOT)}; README images in docs/screenshots")


if __name__ == "__main__":
    main()
