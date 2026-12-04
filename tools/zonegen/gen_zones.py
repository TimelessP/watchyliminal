#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = []
# ///
"""Generate Liminal's city / time zone table from the system tz database.

Run:  uv run tools/zonegen/gen_zones.py      (or plain python3)

Writes:
  src/generated/zones.cpp          the table the firmware uses
  test/test_timezone/tz_vectors.h  expected answers, computed by Python's
                                   zoneinfo, that the C++ engine must match

Why generate instead of hand-typing?
------------------------------------
Every compiled tz-database file (/usr/share/zoneinfo/Europe/London, ...) ends
with a POSIX TZ string describing the zone's *current* rule, e.g.
"GMT0BST,M3.5.0/1,M10.5.0". We copy that string verbatim, so the watch's
daylight-saving rules are exactly the ones your computer uses. When a country
changes its rules, re-running this script with updated tzdata fixes the watch.

Coordinates come from zone1970.tab / zone.tab (ISO 6709). They give each
city a default location for sunrise/sunset and weather, so choosing "London"
configures everything at once.

The city list is curated by hand below (CITIES): one or two well-known places
per offset, short names that fit the watch's font. Zones whose rules cannot
be expressed as a fixed yearly rule (Morocco's Ramadan changes) are left out
on purpose.
"""

from __future__ import annotations

import datetime as dt
import pathlib
import re
import sys
from zoneinfo import ZoneInfo

ROOT = pathlib.Path(__file__).resolve().parents[2]
ZONEINFO = pathlib.Path("/usr/share/zoneinfo")

# (display name, IANA zone). Display names: upper case, at most 12 chars.
# Ordered west to east (by standard offset) so the picker scrolls sensibly.
CITIES: list[tuple[str, str]] = [
    ("UTC", "Etc/UTC"),
    ("HONOLULU", "Pacific/Honolulu"),
    ("ANCHORAGE", "America/Anchorage"),
    ("LOS ANGELES", "America/Los_Angeles"),
    ("VANCOUVER", "America/Vancouver"),
    ("DENVER", "America/Denver"),
    ("PHOENIX", "America/Phoenix"),
    ("CHICAGO", "America/Chicago"),
    ("MEXICO CITY", "America/Mexico_City"),
    ("NEW YORK", "America/New_York"),
    ("TORONTO", "America/Toronto"),
    ("BOGOTA", "America/Bogota"),
    ("LIMA", "America/Lima"),
    ("HALIFAX", "America/Halifax"),
    ("SANTIAGO", "America/Santiago"),
    ("CARACAS", "America/Caracas"),
    ("ST JOHNS", "America/St_Johns"),
    ("SAO PAULO", "America/Sao_Paulo"),
    ("BUENOS AIRES", "America/Argentina/Buenos_Aires"),
    ("NUUK", "America/Nuuk"),
    ("AZORES", "Atlantic/Azores"),
    ("REYKJAVIK", "Atlantic/Reykjavik"),
    ("LONDON", "Europe/London"),
    ("DUBLIN", "Europe/Dublin"),
    ("LISBON", "Europe/Lisbon"),
    ("LAGOS", "Africa/Lagos"),
    ("MADRID", "Europe/Madrid"),
    ("PARIS", "Europe/Paris"),
    ("BRUSSELS", "Europe/Brussels"),
    ("AMSTERDAM", "Europe/Amsterdam"),
    ("BERLIN", "Europe/Berlin"),
    ("ZURICH", "Europe/Zurich"),
    ("ROME", "Europe/Rome"),
    ("OSLO", "Europe/Oslo"),
    ("STOCKHOLM", "Europe/Stockholm"),
    ("COPENHAGEN", "Europe/Copenhagen"),
    ("PRAGUE", "Europe/Prague"),
    ("VIENNA", "Europe/Vienna"),
    ("WARSAW", "Europe/Warsaw"),
    ("JOHANNESBURG", "Africa/Johannesburg"),
    ("CAIRO", "Africa/Cairo"),
    ("ATHENS", "Europe/Athens"),
    ("HELSINKI", "Europe/Helsinki"),
    ("KYIV", "Europe/Kyiv"),
    ("JERUSALEM", "Asia/Jerusalem"),
    ("ISTANBUL", "Europe/Istanbul"),
    ("MOSCOW", "Europe/Moscow"),
    ("NAIROBI", "Africa/Nairobi"),
    ("RIYADH", "Asia/Riyadh"),
    ("TEHRAN", "Asia/Tehran"),
    ("DUBAI", "Asia/Dubai"),
    ("KABUL", "Asia/Kabul"),
    ("KARACHI", "Asia/Karachi"),
    ("DELHI", "Asia/Kolkata"),
    ("KATHMANDU", "Asia/Kathmandu"),
    ("DHAKA", "Asia/Dhaka"),
    ("YANGON", "Asia/Yangon"),
    ("BANGKOK", "Asia/Bangkok"),
    ("JAKARTA", "Asia/Jakarta"),
    ("SINGAPORE", "Asia/Singapore"),
    ("HONG KONG", "Asia/Hong_Kong"),
    ("BEIJING", "Asia/Shanghai"),
    ("TAIPEI", "Asia/Taipei"),
    ("MANILA", "Asia/Manila"),
    ("PERTH", "Australia/Perth"),
    ("SEOUL", "Asia/Seoul"),
    ("TOKYO", "Asia/Tokyo"),
    ("DARWIN", "Australia/Darwin"),
    ("ADELAIDE", "Australia/Adelaide"),
    ("BRISBANE", "Australia/Brisbane"),
    ("SYDNEY", "Australia/Sydney"),
    ("MELBOURNE", "Australia/Melbourne"),
    ("HOBART", "Australia/Hobart"),
    ("LORD HOWE", "Australia/Lord_Howe"),
    ("NOUMEA", "Pacific/Noumea"),
    ("AUCKLAND", "Pacific/Auckland"),
    ("FIJI", "Pacific/Fiji"),
    ("CHATHAM", "Pacific/Chatham"),
    ("TONGA", "Pacific/Tongatapu"),
    ("KIRITIMATI", "Pacific/Kiritimati"),
]

# Where the sun rises for "UTC": the Royal Observatory, Greenwich.
FALLBACK_COORDS = {"Etc/UTC": (51.4769, -0.0005)}

MAX_NAME = 12


def posix_footer(zone: str) -> str:
    """The POSIX TZ string stored on the last line of a TZif v2+ file."""
    data = (ZONEINFO / zone).read_bytes()
    if not data.startswith(b"TZif") or data[4:5] < b"2":
        sys.exit(f"{zone}: not a TZif v2+ file; cannot read its POSIX footer")
    footer = data.rstrip(b"\n").rsplit(b"\n", 1)[-1].decode("ascii")
    if not footer:
        sys.exit(f"{zone}: empty POSIX footer (rules not expressible); remove it from CITIES")
    return footer


def iso6709(s: str) -> tuple[float, float]:
    """'+513030-0000731' -> (51.508, -0.125)."""
    m = re.fullmatch(r"([+-])(\d{2})(\d{2})(\d{2})?([+-])(\d{3})(\d{2})(\d{2})?", s)
    if not m:
        raise ValueError(s)
    def part(sign, d, mi, se):
        v = int(d) + int(mi) / 60 + int(se or 0) / 3600
        return -v if sign == "-" else v
    return part(*m.group(1, 2, 3, 4)), part(*m.group(5, 6, 7, 8))


def load_coords() -> dict[str, tuple[float, float]]:
    coords: dict[str, tuple[float, float]] = {}
    for tab in ("zone.tab", "zone1970.tab"):  # zone1970 wins where both list a zone
        for line in (ZONEINFO / tab).read_text().splitlines():
            if line.startswith("#") or not line.strip():
                continue
            cols = line.split("\t")
            coords[cols[2]] = iso6709(cols[1])
    return coords


def tzdata_version() -> str:
    first = (ZONEINFO / "tzdata.zi").read_text().splitlines()[0]
    return first.removeprefix("# version ").strip()


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def transitions(zone: ZoneInfo, year_from: int, year_to: int) -> list[int]:
    """UTC instants where the zone's offset changes, found by scanning hours
    and then bisecting to the exact second."""
    def off(t: int) -> dt.timedelta:
        return dt.datetime.fromtimestamp(t, zone).utcoffset()
    start = int(dt.datetime(year_from, 1, 1, tzinfo=dt.timezone.utc).timestamp())
    end = int(dt.datetime(year_to + 1, 1, 1, tzinfo=dt.timezone.utc).timestamp())
    found = []
    t, prev = start, off(start)
    while t < end:
        nxt = t + 3600
        o = off(nxt)
        if o != prev:
            lo, hi = t, nxt  # off(lo) == prev, off(hi) == o
            while hi - lo > 1:
                mid = (lo + hi) // 2
                lo, hi = (mid, hi) if off(mid) == prev else (lo, mid)
            found.append(hi)
            prev = o
        t = nxt
    return found


def main() -> None:
    coords = load_coords()
    version = tzdata_version()
    rows = []
    for name, iana in CITIES:
        assert len(name) <= MAX_NAME, f"{name!r} is longer than {MAX_NAME} chars"
        lat, lon = FALLBACK_COORDS.get(iana) or coords[iana]
        rows.append((name, iana, posix_footer(iana), lat, lon))

    # ---- src/generated/zones.cpp -------------------------------------------
    out = ROOT / "src/generated/zones.cpp"
    lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        f"// Produced by tools/zonegen/gen_zones.py from tzdata {version}.",
        "// Each row: display name, IANA id, POSIX rule, latitude, longitude.",
        "// To add a city, edit CITIES in the script and re-run it.",
        "",
        '#include "core/zones.h"',
        "",
        "namespace liminal {",
        "",
        "const ZoneInfo kZones[] = {",
    ]
    for name, iana, posix, lat, lon in rows:
        lines.append(f"    {{{c_str(name)}, {c_str(iana)}, {c_str(posix)}, {lat:.4f}f, {lon:.4f}f}},")
    lines += [
        "};",
        "",
        "const uint16_t kZoneCount = sizeof(kZones) / sizeof(kZones[0]);",
        f'const char *const kTzdataVersion = "{version}";',
        "",
        "}  // namespace liminal",
        "",
    ]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines))
    print(f"wrote {out.relative_to(ROOT)} ({len(rows)} zones, tzdata {version})")

    # ---- test vectors ------------------------------------------------------
    # The POSIX footer is a zone's *current* rule; it does not describe the
    # past (British Columbia, for example, stopped changing clocks in late
    # 2026). A watch only shows the present, so vectors start in 2027.
    # For every zone and every transition in 2027..2040 we record the offset
    # one second before and exactly at the transition, plus the UTC answer
    # for local wall times that fall in the skipped / repeated hour.
    vec_lines = [
        "// GENERATED FILE - DO NOT EDIT.",
        f"// Produced by tools/zonegen/gen_zones.py from tzdata {version} using",
        "// Python's zoneinfo as the reference implementation.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "struct OffsetVector { uint16_t zone; int64_t utc; int32_t offset; };",
        "struct WallVector { uint16_t zone; int16_t y; uint8_t mo, d, h, mi; int64_t utc; };",
        "",
        "static const OffsetVector kOffsetVectors[] = {",
    ]
    wall_lines = ["static const WallVector kWallVectors[] = {"]
    n_off = n_wall = 0
    for idx, (_, iana, _, _, _) in enumerate(rows):
        zone = ZoneInfo(iana)
        samples = {int(dt.datetime(y, m, 15, 12, tzinfo=dt.timezone.utc).timestamp())
                   for y in (2027, 2033) for m in (1, 4, 7, 10)}
        for t in transitions(zone, 2027, 2040):
            samples.update({t - 1, t})
            before = dt.datetime.fromtimestamp(t - 1, zone)
            after = dt.datetime.fromtimestamp(t, zone)
            # A wall time inside the gap (spring) or the overlap (autumn):
            # halfway between the two readings of the clock.
            wall = (before.replace(tzinfo=None) + dt.timedelta(seconds=1)) if after.utcoffset() > before.utcoffset() \
                else after.replace(tzinfo=None)
            wall = wall + abs(after.utcoffset() - before.utcoffset()) / 2
            wall = wall.replace(second=0, microsecond=0)
            utc = int(wall.replace(tzinfo=zone, fold=0).timestamp())
            wall_lines.append(f"    {{{idx}, {wall.year}, {wall.month}, {wall.day}, {wall.hour}, {wall.minute}, {utc}LL}},")
            n_wall += 1
        for t in sorted(samples):
            off = int(dt.datetime.fromtimestamp(t, zone).utcoffset().total_seconds())
            vec_lines.append(f"    {{{idx}, {t}LL, {off}}},")
            n_off += 1
    vec_lines.append("};")
    wall_lines.append("};")
    vec_path = ROOT / "test/test_timezone/tz_vectors.h"
    vec_path.parent.mkdir(parents=True, exist_ok=True)
    vec_path.write_text("\n".join(vec_lines + [""] + wall_lines + [""]))
    print(f"wrote {vec_path.relative_to(ROOT)} ({n_off} offset + {n_wall} wall-time vectors)")


if __name__ == "__main__":
    main()
