#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["ephem==4.2"]
# ///
"""Generate reference answers for test/test_astro from PyEphem.

Run:  uv run tools/testgen/gen_astro_vectors.py

PyEphem wraps the XEphem astronomy engine, which is far more precise than the
watch's compact formulas. The C++ tests then check that Liminal's answers are
within the tolerances promised in src/core/astro.h.
"""

from __future__ import annotations

import datetime as dt
import pathlib
import random

import ephem

ROOT = pathlib.Path(__file__).resolve().parents[2]
UTC = dt.timezone.utc

# name, lat, lon, utc offset used to pick "local date" (standard time is fine)
PLACES = [
    ("London", 51.5072, -0.1276, 0),
    ("Sydney", -33.8688, 151.2093, 10),
    ("Honolulu", 21.3069, -157.8583, -10),
    ("Reykjavik", 64.1466, -21.9426, 0),
    ("Quito", -0.1807, -78.4678, -5),
    ("Auckland", -36.8485, 174.7633, 12),
    ("Kiritimati", 1.87, -157.4, 14),
    ("Tromso", 69.6492, 18.9553, 1),  # polar day and polar night
]


def epoch(d: dt.datetime) -> int:
    return int(d.replace(tzinfo=UTC).timestamp()) if d.tzinfo is None else int(d.timestamp())


def ephem_epoch(e: ephem.Date) -> int:
    return epoch(e.datetime())


def main() -> None:
    rng = random.Random(20261204)
    out = [
        "// GENERATED FILE - DO NOT EDIT.",
        "// Produced by tools/testgen/gen_astro_vectors.py using PyEphem as the reference.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "struct MoonVector { int64_t utc; float illumination; float elongation; };",
        "struct MoonEventVector { int64_t from; int64_t nextNew; int64_t nextFull; };",
        "// kind: 0 normal, 1 polar day, 2 polar night (matches SunTimes::Kind)",
        "struct SunVector { const char *place; float lat, lon; int32_t offset; int32_t day;",
        "                   uint8_t kind; int64_t sunrise, sunset; };",
        "",
        "static const MoonVector kMoonVectors[] = {",
    ]
    sun = ephem.Sun()
    moon = ephem.Moon()
    start = dt.datetime(2026, 1, 1, tzinfo=UTC)
    for _ in range(120):
        t = start + dt.timedelta(seconds=rng.randrange(0, 10 * 365 * 86400))
        moon.compute(t)
        sun.compute(t)
        # Elongation measured eastward along the ecliptic, 0..360.
        el = (float(ephem.Ecliptic(moon).lon) - float(ephem.Ecliptic(sun).lon)) * 180 / ephem.pi % 360
        out.append(f"    {{{epoch(t)}LL, {moon.moon_phase:.4f}f, {el:.3f}f}},")
    out += ["};", "", "static const MoonEventVector kMoonEvents[] = {"]
    for _ in range(40):
        t = start + dt.timedelta(seconds=rng.randrange(0, 10 * 365 * 86400))
        nn = ephem_epoch(ephem.next_new_moon(t))
        nf = ephem_epoch(ephem.next_full_moon(t))
        out.append(f"    {{{epoch(t)}LL, {nn}LL, {nf}LL}},")
    out += ["};", "", "static const SunVector kSunVectors[] = {"]

    for name, lat, lon, off in PLACES:
        obs = ephem.Observer()
        obs.lat, obs.lon = str(lat), str(lon)
        obs.elevation = 0
        obs.pressure = 0          # we model refraction with the -0:34 horizon instead
        obs.horizon = "-0:34"
        for month in range(1, 13):
            for day in (1, 21):
                local_date = dt.date(2027, month, day)
                day_num = (local_date - dt.date(1970, 1, 1)).days
                local_noon_utc = dt.datetime(2027, month, day, 12, tzinfo=UTC) - dt.timedelta(hours=off)
                # Search from local midnight for that date's events.
                obs.date = ephem.Date(local_noon_utc - dt.timedelta(hours=12))
                try:
                    rise = obs.next_rising(sun, use_center=False)
                    # "Today's sunset" ends the daylight that began at today's
                    # sunrise, even when (Reykjavik in June) it is after midnight.
                    sset = obs.next_setting(sun, start=rise, use_center=False)
                    r, s = ephem_epoch(rise), ephem_epoch(sset)
                    kind = 0
                    lo = epoch(local_noon_utc) - 43200
                    if not lo <= r < lo + 86400:
                        continue
                except ephem.AlwaysUpError:
                    kind, r, s = 1, 0, 0
                except ephem.NeverUpError:
                    kind, r, s = 2, 0, 0
                out.append(f'    {{"{name}", {lat}f, {lon}f, {off * 3600}, {day_num}, {kind}, {r}LL, {s}LL}},')
    out.append("};")
    path = ROOT / "test/test_astro/astro_vectors.h"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(out) + "\n")
    print(f"wrote {path.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
